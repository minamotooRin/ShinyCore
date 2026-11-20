#include "resource_files.h"
#include "shiny/text.h"
#ifdef SC_HAS_ADVANCED_RENDER
#include "shiny/material.h"
#endif
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace {
float audio_duration(const std::string& path,bool music) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    auto length=input.tellg(); if(length<12||length>128*1024*1024) throw std::runtime_error("invalid audio file size: "+path);
    std::vector<unsigned char> bytes(static_cast<size_t>(length)); input.seekg(0);
    if(!input.read(reinterpret_cast<char*>(bytes.data()),length)) throw std::runtime_error("cannot read audio: "+path);
    auto u32=[&](size_t offset) { if(offset+4>bytes.size()) throw std::runtime_error("truncated audio header"); return static_cast<uint32_t>(bytes[offset])|(static_cast<uint32_t>(bytes[offset+1])<<8)|(static_cast<uint32_t>(bytes[offset+2])<<16)|(static_cast<uint32_t>(bytes[offset+3])<<24); };
    if(!music) {
        if(std::memcmp(bytes.data(),"RIFF",4)||std::memcmp(bytes.data()+8,"WAVE",4)) throw std::runtime_error("sound requires WAV: "+path);
        uint32_t rate=0,data=0;
        for(size_t at=12;at+8<=bytes.size();) {
            uint32_t size=u32(at+4); if(size>bytes.size()-at-8) throw std::runtime_error("truncated WAV chunk");
            if(!std::memcmp(bytes.data()+at,"fmt ",4)) {
                if(size<16) throw std::runtime_error("invalid WAV format");
                unsigned format=bytes[at+8]|(static_cast<unsigned>(bytes[at+9])<<8);
                unsigned channels=bytes[at+10]|(static_cast<unsigned>(bytes[at+11])<<8);
                unsigned bits=bytes[at+22]|(static_cast<unsigned>(bytes[at+23])<<8);
                uint32_t samples=u32(at+12); rate=u32(at+16);
                if(channels<1||channels>2||samples<8000||samples>192000||
                    (format!=1&&format!=3)||(format==3&&bits!=32)||
                    (bits!=8&&bits!=16&&bits!=24&&bits!=32)||rate!=samples*channels*(bits/8))
                    throw std::runtime_error("WAV requires mono/stereo PCM8/16/24/32 or float32, 8..192 kHz");
            }
            if(!std::memcmp(bytes.data()+at,"data",4)) data=size;
            at+=8+static_cast<size_t>(size)+(size&1);
        }
        if(!rate||!data) throw std::runtime_error("WAV needs format and sample data");
        return static_cast<float>(data)/static_cast<float>(rate);
    }
    uint32_t rate=0; uint64_t granule=0;
    for(size_t at=0;at<bytes.size();) {
        if(at+27>bytes.size()||std::memcmp(bytes.data()+at,"OggS",4)||bytes[at+4]!=0) throw std::runtime_error("music requires Ogg Vorbis pages");
        uint64_t time=static_cast<uint64_t>(u32(at+6))|(static_cast<uint64_t>(u32(at+10))<<32);
        if(time!=UINT64_MAX) granule=std::max(granule,time);
        size_t count=bytes[at+26],size=0;
        if(at+27+count>bytes.size()) throw std::runtime_error("truncated Ogg page");
        for(size_t j=0;j<count;++j) size+=bytes[at+27+j];
        size_t start=at+27+count;
        if(start+size>bytes.size()) throw std::runtime_error("truncated Ogg payload");
        if(!rate&&size>=16&&bytes[start]==1&&!std::memcmp(bytes.data()+start+1,"vorbis",6)) rate=u32(start+12);
        at=start+size;
    }
    if(!rate||!granule) throw std::runtime_error("missing Ogg Vorbis duration");
    return static_cast<float>(static_cast<double>(granule)/rate);
}
void image_header(ScAssetFile& asset,const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    unsigned char header[24]{}; input.read(reinterpret_cast<char*>(header),sizeof header);
    if(input.gcount()>=8&&std::memcmp(header,"\x89PNG\r\n\x1a\n",8)==0) {
        auto word=[&](int i) { return (uint32_t(header[i])<<24)|(uint32_t(header[i+1])<<16)|(uint32_t(header[i+2])<<8)|header[i+3]; };
        if(input.gcount()!=24||word(8)!=13||std::memcmp(header+12,"IHDR",4)||word(16)==0||word(20)==0||word(16)>8192||word(20)>8192)
            throw std::runtime_error("invalid bounded PNG header: "+path.string());
        asset.width=static_cast<int>(word(16)); asset.height=static_cast<int>(word(20));
    }
}
}
void ScResourceFiles::resolve(ScResource& r,const std::string& root,const ScResourceFiles* previous) {
    const Key key{std::filesystem::path(root)/r.path,r.type};
    auto it=entries_.find(key);
    if(it==entries_.end()) {
        const auto& path=key.first;
        if(!std::filesystem::is_regular_file(path)) throw std::runtime_error("resource missing: "+r.path);
        Entry entry{std::filesystem::last_write_time(path),std::filesystem::file_size(path),r.streamed,{}};
        if(previous) {
            const auto old=previous->entries_.find(key);
            if(old!=previous->entries_.end()&&old->second.modified==entry.modified&&old->second.size==entry.size)
                entry.file=old->second.file;
        }
        if(!entry.file) {
            auto asset=std::make_shared<ScAssetFile>();
            if(r.type=="font") {
                auto data=sc_read_font(path.string());
                if(!data) throw std::runtime_error(data.error());
                asset->font_bytes=std::move(*data); ++font_reads;
            } else if(r.type=="sound"||r.type=="music") {
                asset->duration=audio_duration(path.string(),r.type=="music"); ++audio_reads;
            } else if(r.type=="image") image_header(*asset,path);
            else if(r.type=="shader") {
#ifdef SC_HAS_ADVANCED_RENDER
                sc_shader_source(root,r.path);
#else
                throw std::runtime_error("shader resources require SHINY_ADVANCED_RENDER=ON");
#endif
            }
            entry.file=std::move(asset);
        }
        it=entries_.emplace(key,std::move(entry)).first;
    } else if(it->second.streamed!=r.streamed) throw std::runtime_error("image aliases must use the same stream setting: "+r.path);
    r.file=it->second.file;
    r.image_width=r.file->width; r.image_height=r.file->height; r.duration=r.file->duration;
    if(r.streamed&&!r.image_width) throw std::runtime_error("streamed image must be PNG: "+r.path);
}
