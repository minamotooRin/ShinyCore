#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include "shiny/vector.h"

struct ScStreamVertex {
    float x,y,u,v;
    std::array<unsigned char,4> color;
    float gain,cosine,sine;
};

// One orphaned GPU arena per display frame. Consecutive draws use disjoint spans.
class ScVectorStream final {
    struct Mesh {
        unsigned vao{},vbo{};
        int fill{},total{};
        float scale{};
    };
    std::unordered_map<std::uint64_t,Mesh> meshes_;
    unsigned vao_{},vbo_{};
    bool cull_{},cached_{true};
    std::size_t capacity_{},cursor_{};
public:
    std::size_t submitted{},cached_vertices{};
    std::vector<ScStreamVertex> vertices;
    ~ScVectorStream();
    void clear() noexcept;
    void begin_frame();
    bool cached() const { return cached_; }
    void release_meshes() noexcept;
    void prune(const ScVectors& paths);
    void start_draw();
    void end_draw();
    void submit();
    void draw_path(std::uint64_t id,const ScVectorPath& path,bool fringe,float x,float y,
                   float c,float s,float pixel,float gain,float cosine,float sine,std::uint32_t tint);
};
