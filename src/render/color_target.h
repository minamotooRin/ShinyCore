#pragma once
#include <raylib.h>

// Color-only clamped render target. Normal maps stay RGBA8; scene and bloom may use half-floats.
struct ScColorTarget final {
    RenderTexture2D value{};
    ScColorTarget()=default;
    ~ScColorTarget();
    ScColorTarget(const ScColorTarget&)=delete;
    ScColorTarget& operator=(const ScColorTarget&)=delete;
    void open(int width,int height,bool hdr=false,bool smooth=false); // Called once on a fresh owner; failure cleans up through RAII.
};
