#include "vector_batch.h"
#include <raylib.h>
#include <rlgl.h>
#include <algorithm>
#include <cmath>

namespace {
struct VectorTransform {
    float x,y,c,s,pixel;
    std::uint32_t tint;
    ScVec2 point(ScVectorVertex v) const {
        const float px=v.point.x+v.fringe.x*pixel,py=v.point.y+v.fringe.y*pixel;
        return {x+c*px-s*py,y+s*px+c*py};
    }
    void vertex(ScVec2 p,ScVectorVertex v) const {
        auto channel=[&](int shift) { return static_cast<unsigned char>(((v.color>>shift)&255)*((tint>>shift)&255)/255); };
        rlColor4ub(channel(24),channel(16),channel(8),channel(0));
        rlTexCoord2f(v.point.x,v.point.y); rlVertex2f(p.x,p.y);
    }
    void triangle(ScVectorVertex a,ScVectorVertex b,ScVectorVertex c0) const {
        const auto p=point(a),q=point(b),r=point(c0);
        vertex(p,a);
        if((q.x-p.x)*(r.y-p.y)>(q.y-p.y)*(r.x-p.x)) { vertex(r,c0); vertex(q,b); }
        else { vertex(q,b); vertex(r,c0); }
    }
};
}
void ScVectorBatch::finish() {
    if(active_&&custom_) EndShaderMode();
    if(active_) rlNormal3f(0,1,0);
    active_=false;
}
void ScVectorBatch::draw(const ScWorld& w,const ScDraw& d,ScCameraRect view,float pixels_per_unit,bool normals,bool hdr) {
    auto& store=*w.vectors;
    const auto& item=store.draws[d.vector_index];
    const auto scale=item.scale*pixels_per_unit;
    const VectorTransform transform{d.x,d.y,item.scale*std::cos(d.angle),item.scale*std::sin(d.angle),item.feather/scale,d.color};
    const auto center=transform.point({{(item.left+item.right)*.5f,(item.top+item.bottom)*.5f},{}});
    const float half_w=(item.right-item.left)*.5f,half_h=(item.bottom-item.top)*.5f;
    const float rx=std::abs(transform.c)*half_w+std::abs(transform.s)*half_h+item.feather/pixels_per_unit;
    const float ry=std::abs(transform.s)*half_w+std::abs(transform.c)*half_h+item.feather/pixels_per_unit;
    if(center.x+rx<view.x||center.x-rx>view.x+view.w||center.y+ry<view.y||center.y-ry>view.y+view.h) return;

    const auto material=normals?0:d.material;
    if(!active_||material_!=material) {
        finish();
        rlBegin(RL_TRIANGLES); rlEnd(); rlSetTexture(rlGetTextureIdDefault());
        custom_=!normals&&(material||hdr);
        if(custom_&&!bind_(material)) return;
        active_=true; material_=material;
        if(profile_) ++profile_->vector_batches;
    }
    if(hdr) rlNormal3f(d.after_post?-1.f:(d.unlit?33.f:1.f)+d.emission,transform.c/item.scale,transform.s/item.scale);
    int room=0;
    bool emitting=false;
    auto emit=[&](ScVectorVertex a,ScVectorVertex b,ScVectorVertex c) {
        if(!room) {
            if(emitting) rlEnd();
            constexpr int chunk=192;
            if(rlCheckRenderBatchLimit(chunk)) {
                if(custom_) bind_(material);
                if(profile_) ++profile_->vector_batches;
            }
            rlBegin(RL_TRIANGLES); rlSetTexture(rlGetTextureIdDefault()); room=chunk; emitting=true;
        }
        transform.triangle(a,b,c); room-=3;
    };
    if(item.path) {
        auto& path=store.paths.at(item.path);
        if(path.prepare(scale)&&profile_) ++profile_->path_rebuilds;
        auto submit=[&](const auto& triangles) {
            for(std::size_t i=0;i<triangles.size();i+=3) emit(triangles[i],triangles[i+1],triangles[i+2]);
        };
        submit(path.mesh.triangles);
        if(w.native_resolution) submit(path.mesh.fringe);
    } else {
        for(std::size_t i=1;i<item.count;++i) {
            const auto& p=store.edges[item.first+i-1]; const auto& q=store.edges[item.first+i];
            ScVectorVertex a{p.a,{},p.ca},b{p.b,{},p.cb},c{q.a,{},q.ca},d1{q.b,{},q.cb};
            emit(a,b,c); emit(b,d1,c);
            if(!w.native_resolution) continue;
            auto edge=[&](ScVectorVertex u,ScVectorVertex v,ScVec2 inside) {
                const float dx=v.point.x-u.point.x,dy=v.point.y-u.point.y,n=std::hypot(dx,dy);
                if(n==0) return;
                const float sign=dy*(inside.x-u.point.x)-dx*(inside.y-u.point.y)>0?-1.f:1.f;
                const ScVec2 offset{sign*dy/n,-sign*dx/n};
                auto outer_u=u,outer_v=v;
                outer_u.fringe=outer_v.fringe=offset; outer_u.color&=0xffffff00; outer_v.color&=0xffffff00;
                emit(u,v,outer_v); emit(u,outer_v,outer_u);
            };
            edge(a,c,b.point); edge(b,d1,a.point);
            if(i==1) edge(a,b,c.point);
            if(i+1==item.count) edge(c,d1,a.point);
        }
    }
    if(emitting) rlEnd();
}
