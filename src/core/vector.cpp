#include "shiny/vector.h"
#include <tesselator.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace {
using Point=ScVec2;
using Contour=std::vector<Point>;
Point add(Point a,Point b) { return {a.x+b.x,a.y+b.y}; }
Point sub(Point a,Point b) { return {a.x-b.x,a.y-b.y}; }
Point mul(Point a,float s) { return {a.x*s,a.y*s}; }
float dot(Point a,Point b) { return a.x*b.x+a.y*b.y; }
float cross(Point a,Point b) { return a.x*b.y-a.y*b.x; }
float length(Point a) { return std::hypot(a.x,a.y); }
Point normal(Point a,Point b) {
    auto d=sub(b,a); const float n=length(d);
    return n>0?Point{d.y/n,-d.x/n}:Point{};
}
Point midpoint(Point a,Point b) { return mul(add(a,b),.5f); }
void append(Contour& out,Point p) {
    if(out.empty()||out.back().x!=p.x||out.back().y!=p.y) out.push_back(p);
}
float distance_to_segment(Point p,Point a,Point b) {
    const auto d=sub(b,a); const float t=dot(d,d);
    return length(sub(p,add(a,mul(d,t>0?std::clamp(dot(sub(p,a),d)/t,0.f,1.f):0.f))));
}
void cubic(Contour& out,Point a,Point b,Point c,Point d,float tolerance,int depth=0) {
    if(depth==14||std::max(distance_to_segment(b,a,d),distance_to_segment(c,a,d))<=tolerance) {
        append(out,d); return;
    }
    auto ab=midpoint(a,b),bc=midpoint(b,c),cd=midpoint(c,d);
    auto u=midpoint(ab,bc),v=midpoint(bc,cd),m=midpoint(u,v);
    cubic(out,a,ab,u,m,tolerance,depth+1);
    cubic(out,m,v,cd,d,tolerance,depth+1);
}
class Tessellation {
    std::unique_ptr<TESStesselator,decltype(&tessDeleteTess)> tess_{tessNewTess(nullptr),tessDeleteTess};
    bool populated_{};
public:
    Tessellation() { if(!tess_) throw std::bad_alloc(); }
    void contour(std::span<const Point> points) {
        if(points.size()<3) return;
        tessAddContour(tess_.get(),2,points.data(),sizeof(Point),static_cast<int>(points.size()));
        populated_=true;
    }
    ScVectorMesh finish(bool odd);
};
void stroke(Tessellation& tess,const Contour& line,bool closed,ScVectorStyle style,float tolerance) {
    if(line.size()<2) return;
    const float r=style.width*.5f;
    const int sides=std::clamp(static_cast<int>(std::ceil(std::numbers::pi_v<float>/
        std::acos(std::clamp(1.-double(tolerance)/r,-1.,1.-1e-9)))),6,512);
    const auto segments=closed?line.size():line.size()-1;
    Contour disk; disk.reserve(static_cast<std::size_t>(sides));
    for(std::size_t i=0;i<line.size();++i) {
        Point p=line[i],q=line[(i+1)%line.size()];
        const auto next=mul(normal(p,q),r);
        if(i<segments) {
            const Point quad[]={add(p,next),add(q,next),sub(q,next),sub(p,next)};
            tess.contour(quad);
        }
        const bool end=!closed&&(i==0||i+1==line.size());
        if(end&&!style.round_cap) continue;
        if(end||style.round_join) {
            disk.clear();
            for(int k=0;k<sides;++k) {
                const float a=2*std::numbers::pi_v<float>*float(k)/float(sides);
                disk.push_back({p.x+r*std::cos(a),p.y+r*std::sin(a)});
            }
            tess.contour(disk);
        } else {
            const auto prev=mul(normal(line[(i+line.size()-1)%line.size()],p),r);
            Point a=prev,b=next;
            if(cross(a,b)<0) { a=mul(next,-1); b=mul(prev,-1); }
            const Point wedge[]={p,add(p,a),add(p,b)};
            tess.contour(wedge);
        }
    }
}
ScVectorMesh Tessellation::finish(bool odd) {
    ScVectorMesh mesh;
    if(!populated_) return mesh;
    const TESSreal axis[]={0,0,1};
    if(!tessTesselate(tess_.get(),odd?TESS_WINDING_ODD:TESS_WINDING_NONZERO,TESS_CONNECTED_POLYGONS,3,2,axis))
        throw std::runtime_error("vector path tessellation failed");
    const auto* vertices=tessGetVertices(tess_.get());
    const auto* elements=tessGetElements(tess_.get());
    const auto count=tessGetElementCount(tess_.get());
    auto point=[&](int i) { return Point{vertices[2*i],vertices[2*i+1]}; };
    mesh.triangles.reserve(static_cast<std::size_t>(count)*3);
    // Walk adjacent triangles to find the next exterior edge of this same contour.
    auto next_boundary=[&](int face,int edge) {
        int next=(edge+1)%3;
        while(elements[face*6+3+next]!=TESS_UNDEF) {
            const int last=face; face=elements[face*6+3+next];
            const auto* neighbours=elements+face*6+3;
            next=(static_cast<int>(std::find(neighbours,neighbours+3,last)-neighbours)+1)%3;
        }
        return face*3+next;
    };
    std::vector<bool> seen(static_cast<std::size_t>(count)*3);
    for(int f=0;f<count;++f) {
        const auto* tri=elements+f*6;
        for(int k:{0,2,1}) mesh.triangles.push_back({point(tri[k]),{}});
        for(int k=0;k<3;++k) {
            int first=f*3+k;
            if(tri[3+k]!=TESS_UNDEF||seen[static_cast<std::size_t>(first)]) continue;
            Contour loop;
            int edge=first;
            do {
                seen[static_cast<std::size_t>(edge)]=true;
                loop.push_back(point(elements[edge/3*6+edge%3]));
                edge=next_boundary(edge/3,edge%3);
            } while(edge!=first);
            std::vector<Point> offsets(loop.size());
            for(std::size_t i=0;i<loop.size();++i) {
                Point a=normal(loop[(i+loop.size()-1)%loop.size()],loop[i]);
                Point b=normal(loop[i],loop[(i+1)%loop.size()]);
                offsets[i]=mul(add(a,b),1/std::max(.25f,1+dot(a,b)));
            }
            for(std::size_t i=0;i<loop.size();++i) {
                const auto j=(i+1)%loop.size();
                ScVectorVertex a{loop[i],{}},b{loop[j],{}},c{loop[j],offsets[j],0xffffff00},d{loop[i],offsets[i],0xffffff00};
                mesh.fringe.insert(mesh.fringe.end(),{a,b,c,a,c,d});
            }
        }
    }
    return mesh;
}
}
ScVectorMesh sc_vector_mesh(std::span<const ScVectorOp> ops,ScVectorStyle style,float scale) {
    Tessellation tess;
    const float tolerance=.25f/std::max(scale,.001f);
    Contour line;
    auto finish=[&](bool closed) {
        if((closed||style.width==0)&&line.size()>1&&line.front().x==line.back().x&&line.front().y==line.back().y) line.pop_back();
        if(style.width>0) stroke(tess,line,closed,style,tolerance);
        else tess.contour(line);
        line.clear();
    };
    for(const auto& op:ops) {
        const auto& p=op.points;
        if(op.kind=='M') { finish(false); line.push_back(p[0]); continue; }
        if(line.empty()) throw std::runtime_error("vector contour must start with M");
        const auto a=line.back();
        switch(op.kind) {
        case 'L': append(line,p[0]); break;
        case 'Q': cubic(line,a,add(a,mul(sub(p[0],a),2.f/3)),add(p[1],mul(sub(p[0],p[1]),2.f/3)),p[1],tolerance); break;
        case 'C': cubic(line,a,p[0],p[1],p[2],tolerance); break;
        case 'Z': finish(true); break;
        default: throw std::runtime_error("unknown vector command");
        }
    }
    finish(false);
    return tess.finish(style.width==0&&style.even_odd);
}
bool ScVectorPath::prepare(float requested_scale) {
    if(requested_scale<=scale) return false;
    const float bucket=std::exp2(std::ceil(std::log2(requested_scale)));
    mesh=sc_vector_mesh(commands,style,bucket);
    if(!mesh.triangles.empty()) {
        left=right=mesh.triangles.front().point.x; top=bottom=mesh.triangles.front().point.y;
        for(const auto& v:mesh.triangles) {
            left=std::min(left,v.point.x); right=std::max(right,v.point.x);
            top=std::min(top,v.point.y); bottom=std::max(bottom,v.point.y);
        }
    }
    scale=bucket;
    return true;
}
