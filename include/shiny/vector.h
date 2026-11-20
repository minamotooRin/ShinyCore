#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

struct ScVec2 { float x{}, y{}; };
struct ScVectorOp {
    char kind{}; // M, L, Q, C or Z
    std::array<ScVec2,3> points{};
};
struct ScVectorStyle {
    bool even_odd{}, round_join{}, round_cap{};
    float width{}; // Zero fills the path; positive width strokes its centerline.
};
struct ScVectorVertex {
    ScVec2 point, fringe; // Fringe is an extrusion in output pixels.
    std::uint32_t color{0xffffffffu};
};
struct ScVectorMesh {
    std::vector<ScVectorVertex> triangles, fringe;
};
ScVectorMesh sc_vector_mesh(std::span<const ScVectorOp>,ScVectorStyle,float scale);

struct ScVectorPath {
    std::vector<ScVectorOp> commands;
    ScVectorStyle style;
    ScVectorMesh mesh;
    float scale{},left{},top{},right{},bottom{};
    bool prepare(float requested_scale);
};
struct ScVectorEdge { ScVec2 a,b; std::uint32_t ca{0xffffffffu},cb{0xffffffffu}; };
struct ScVectorDraw {
    std::uint64_t path{};
    std::size_t first{}, count{};
    float scale{1},feather{1};
    int variant{};
    float left{},top{},right{},bottom{}; // Local bounds including stroke.
};
struct ScVectors {
    std::map<std::uint64_t,ScVectorPath> paths;
    std::vector<ScVectorDraw> draws;
    std::vector<ScVectorEdge> edges;
    std::uint32_t serial{};
    std::size_t edge_used{};
    unsigned rebuilds{};
    bool has_foreground{};
    void begin_frame() { draws.clear(); edges.clear(); edge_used=0; rebuilds=0; has_foreground=false; }
};
