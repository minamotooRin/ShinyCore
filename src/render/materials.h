#pragma once
#include "shiny/material.h"
#include "shiny/lighting.h"
#include <raylib.h>
#include <memory>
class ScGpuMaterials final {
    struct Program;
    std::unique_ptr<Program> default_surface_;
    std::array<float,4> sun_{};
    std::array<std::array<float,4>,8> positions_{},colors_{};
    int point_count_{};
    std::uint64_t light_revision_{};
    bool hdr_{};
    std::array<std::unique_ptr<Program>,64> programs_;
    std::array<ScMaterialId,64> attempted_ids_{};
    std::array<std::uint64_t,64> attempted_revisions_{};
public:
    ScGpuMaterials();
    ~ScGpuMaterials();
    ScGpuMaterials(ScGpuMaterials&&) noexcept;
    ScGpuMaterials& operator=(ScGpuMaterials&&) noexcept;
    void clear() noexcept;
    ScResult<void> sync(ScMaterials*,bool require_all,bool hdr=false);
    void lights(const ScLighting&,const ScWorld&,float alpha);
    bool default_surface(bool direct=false);
    bool ready(ScMaterialId) const noexcept;
    bool begin(ScMaterialId,Texture2D* (*texture)(const char*),Texture2D scene={},bool direct=false,Vector2 viewport={});
};
