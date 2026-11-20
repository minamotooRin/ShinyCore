#pragma once
#include "shiny/core.h"
#include "shiny/profile.h"

// One consecutive run of vector commands in scene order. Ordinary draws end the run.
class ScVectorBatch {
    bool (*bind_)(std::uint64_t);
    bool active_{}, custom_{};
    std::uint64_t material_{};
    ScRenderProfile* profile_;
public:
    ScVectorBatch(bool (*bind)(std::uint64_t),ScRenderProfile* profile):bind_(bind),profile_(profile) {}
    ~ScVectorBatch() { finish(); }
    void finish();
    void draw(const ScWorld&,const ScDraw&,ScCameraRect visible,float pixels_per_unit,bool normals,bool hdr=false);
};
