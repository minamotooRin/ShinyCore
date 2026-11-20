#pragma once
#include "shiny/core.h"
#include <filesystem>
#include <map>

// A room's manifest owns one entry per physical file and type. Candidate rooms
// borrow immutable revisions from the previous manifest until their own commit.
class ScResourceFiles {
    struct Entry {
        std::filesystem::file_time_type modified;
        std::uintmax_t size;
        bool streamed;
        std::shared_ptr<const ScAssetFile> file;
    };
    using Key=std::pair<std::filesystem::path,std::string>;
    std::map<Key,Entry> entries_;
public:
    unsigned font_reads{},audio_reads{};
    void resolve(ScResource&,const std::string& root,const ScResourceFiles* previous);
};
