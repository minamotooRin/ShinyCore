#include "postprocess.h"
#include "color_target.h"
#include <rlgl.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>

ScPostProcess::ScPostProcess()=default;
ScPostProcess::~ScPostProcess()=default;
ScPostProcess::ScPostProcess(ScPostProcess&&) noexcept=default;
ScPostProcess& ScPostProcess::operator=(ScPostProcess&&) noexcept=default;
void ScPostProcess::clear() noexcept {
    for(auto& target:targets_) target.reset();
    hdr_=false; failed_revision_=0; allocation_error_.clear();
}
void ScPostProcess::report(ScPostChain& post) const noexcept {
    post.active_hdr=hdr_; post.target_count=0; post.allocated_bytes=0;
    for(const auto& target:targets_) if(target) {
        const auto& t=target->value.texture;
        post.allocated_bytes+=std::uint64_t(t.width)*std::uint64_t(t.height)*(hdr_?8u:4u);
        ++post.target_count;
    }
}
ScResult<void> ScPostProcess::prepare(ScPostChain& post,int width,int height,bool hdr) {
    if(!post.count) { clear(); report(post); return {}; }
    if(failed_revision_==post.revision&&width==failed_width_&&height==failed_height_&&hdr==failed_hdr_) { report(post); return std::unexpected(allocation_error_); }
    try {
        if(width<1||height<1||width>8192||height>8192) throw std::runtime_error("postprocess dimensions must be 1..8192");
        const auto layout=sc_post_layout(post.count,width,height,hdr,post.full_size);
        post.required_bytes=layout.bytes;
        if(layout.bytes>post.budget_bytes) throw std::runtime_error("postprocess target budget exceeded");
        std::array<std::unique_ptr<ScColorTarget>,3> candidates;
        for(size_t i=0;i<layout.targets;++i) {
            const auto dims=layout.sizes[i];
            if(targets_[i]&&hdr_==hdr&&targets_[i]->value.texture.width==dims.width&&targets_[i]->value.texture.height==dims.height) continue;
            candidates[i]=std::make_unique<ScColorTarget>(); candidates[i]->open(dims.width,dims.height,hdr,hdr);
        }
        for(size_t i=0;i<layout.targets;++i) if(candidates[i]) targets_[i]=std::move(candidates[i]);
        for(size_t i=layout.targets;i<targets_.size();++i) targets_[i].reset();
        hdr_=hdr; failed_revision_=0; allocation_error_.clear(); report(post); return {};
    } catch(const std::exception& error) {
        failed_revision_=post.revision; failed_width_=width; failed_height_=height; failed_hdr_=hdr; allocation_error_=error.what(); report(post);
        return std::unexpected(allocation_error_);
    }
}
Texture2D ScPostProcess::apply(Texture2D scene,ScMaterials* materials,ScGpuMaterials& programs,Texture2D* (*texture)(const char*)) {
    if(!materials) { clear(); return scene; }
    auto& post=materials->post;
    auto fail=[&](const std::string& error) {
        if(post.error!=error) std::fprintf(stderr,"[shiny] postprocess: %s\n",error.c_str());
        post.error=error; post.presented=false; return scene;
    };
    const bool hdr=scene.format==PIXELFORMAT_UNCOMPRESSED_R16G16B16A16;
    auto prepared=prepare(post,scene.width,scene.height,hdr);
    if(!prepared) return fail(prepared.error());
    if(!post.count) return scene;
    for(size_t i=0;i<post.count;++i)
        if(!programs.ready(post.passes[i])) return fail("postprocess pass "+std::to_string(i+1)+" has no valid GPU program");
    Texture2D input=scene;
    const auto layout=sc_post_layout(post.count,scene.width,scene.height,hdr,post.full_size);
    for(size_t i=0;i<post.count;++i) {
        auto& target=targets_[layout.slots[i]]->value;
        BeginTextureMode(target); ClearBackground(BLANK);
        rlSetBlendFactors(RL_ONE,RL_ZERO,RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
        if(!programs.begin(post.passes[i],texture,scene)) {
            EndBlendMode(); EndTextureMode(); return fail("postprocess pass could not bind its resources");
        }
        DrawTexturePro(input,{0,0,static_cast<float>(input.width),-static_cast<float>(input.height)},
            {0,0,static_cast<float>(target.texture.width),static_cast<float>(target.texture.height)},{0,0},0,WHITE);
        EndBlendMode(); EndShaderMode(); EndTextureMode();
        input=target.texture;
    }
    post.presented=true; post.error.clear(); return input;
}
