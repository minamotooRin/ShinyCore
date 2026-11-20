#pragma once
#include "materials.h"
struct ScColorTarget;
class ScPostProcess final {
    std::array<std::unique_ptr<ScColorTarget>,3> targets_;
    bool hdr_{},failed_hdr_{};
    std::uint64_t failed_revision_{};
    int failed_width_{},failed_height_{};
    std::string allocation_error_;
    void report(ScPostChain&) const noexcept;
public:
    ScPostProcess();
    ~ScPostProcess();
    ScPostProcess(ScPostProcess&&) noexcept;
    ScPostProcess& operator=(ScPostProcess&&) noexcept;
    void clear() noexcept;
    ScResult<void> prepare(ScPostChain&,int width,int height,bool hdr);
    Texture2D apply(Texture2D scene,ScMaterials*,ScGpuMaterials&,Texture2D* (*texture)(const char*));
};
