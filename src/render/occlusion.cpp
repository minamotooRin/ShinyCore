#include "occlusion.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace {
constexpr double tau=2*std::numbers::pi;
bool overlaps(ScLightBounds a,ScLightBounds b) {
    return a.x<=b.x+b.w&&b.x<=a.x+a.w&&a.y<=b.y+b.h&&b.y<=a.y+a.h;
}
bool valid(ScLightBounds b) {
    return std::isfinite(b.x)&&std::isfinite(b.y)&&std::isfinite(b.w)&&std::isfinite(b.h)&&b.w>=0&&b.h>=0;
}
double cross(double x,double y,double dx,double dy) { return x*dy-y*dx; }
}
ScOcclusion::ScOcclusion(std::size_t capacity) {
    if(capacity>16384) throw std::invalid_argument("occluder capacity must be 0..16384");
    polygons_.resize(capacity);
    angles_.resize(radial_rays+capacity*18*3);
    outline_.resize(angles_.size()+1);
    light_edges_.reserve(capacity*18);
}
ScOcclusion::Polygon ScOcclusion::shape(float x,float y,float w,float h,int kind,const float* vertices,int count) {
    Polygon p;
    if(kind==3) {
        if(count<3||count>8) throw std::invalid_argument("occluder polygon requires 3..8 vertices");
        p.count=static_cast<std::size_t>(count);
        for(std::size_t i=0;i<p.count;++i) p.points[i]={x+vertices[2*i],y+vertices[2*i+1]};
    } else if(kind==1||kind==2) {
        const float r=std::min(w,h)*.5f,cx=x+w*.5f,cy=y+h*.5f;
        const float half=kind==2?(std::max(w,h)*.5f-r):0;
        if(half>0) {
            p.count=18;
            for(std::size_t i=0;i<18;++i) {
                const bool first=i<9;
                const double angle=(first?-.5:.5)*std::numbers::pi+double(i%9)*std::numbers::pi/8;
                const float u=(first?half:-half)+r*static_cast<float>(std::cos(angle));
                const float v=r*static_cast<float>(std::sin(angle));
                p.points[i]=w>h?Point{cx+u,cy+v}:Point{cx-v,cy+u};
            }
        } else {
            p.count=curve_vertices;
            for(std::size_t i=0;i<p.count;++i) {
                const double angle=double(i)*tau/double(p.count);
                p.points[i]={cx+r*static_cast<float>(std::cos(angle)),cy+r*static_cast<float>(std::sin(angle))};
            }
        }
    } else {
        p.count=4; p.points[0]={x,y}; p.points[1]={x+w,y}; p.points[2]={x+w,y+h}; p.points[3]={x,y+h};
    }
    return p;
}
void ScOcclusion::append(Polygon p,ScLightBounds region) {
    float x=p.points[0].x,y=p.points[0].y,right=x,bottom=y;
    for(std::size_t i=1;i<p.count;++i) {
        x=std::min(x,p.points[i].x); y=std::min(y,p.points[i].y);
        right=std::max(right,p.points[i].x); bottom=std::max(bottom,p.points[i].y);
    }
    p.bounds={x,y,right-x,bottom-y};
    if(!overlaps(p.bounds,region)) return;
    ++required_;
    if(count_<polygons_.size()) polygons_[count_++]=p;
}
std::expected<void,const char*> ScOcclusion::collect(const ScWorld& world,ScLightBounds region,std::span<const ScOccluderOverride> modes,float alpha,bool ledges) {
    count_=required_=0;
    if(!valid(region)) return std::unexpected("invalid occluder collection region");
    const float tile=static_cast<float>(world.map.tile_size);
    const auto first=[](float lo,float step,int limit) {
        return static_cast<int>(std::clamp(std::ceil(lo/step)-1.f,0.f,static_cast<float>(limit)));
    };
    const auto past=[](float hi,float step,int limit) {
        return static_cast<int>(std::clamp(std::floor(hi/step)+1.f,0.f,static_cast<float>(limit)));
    };
    const int left=first(region.x,tile,world.map.width),right=past(region.x+region.w,tile,world.map.width);
    const int top=first(region.y,tile,world.map.height),bottom=past(region.y+region.h,tile,world.map.height);
    for(int y=top;y<bottom;++y) for(int x=left;x<right;) {
        if(sc_tile(&world,x,y)!='#') { ++x; continue; }
        if(x==left) while(x>0&&sc_tile(&world,x-1,y)=='#') --x;
        int end=x+1;
        while(end<world.map.width&&sc_tile(&world,end,y)=='#') ++end;
        append(shape(static_cast<float>(x)*tile,static_cast<float>(y)*tile,static_cast<float>(end-x)*tile,tile,0,nullptr,0),region);
        x=end;
    }
    for(const auto& t:world.terrain_shapes) if(!t.one_way||ledges) {
        auto p=shape(t.x,t.y,t.w,t.h,t.vertex_count?3:0,t.vertices.data(),t.vertex_count);
        p.ledge=t.one_way; append(p,region);
    }
    for(const auto& e:world.entities) {
        if(!e.alive) continue;
        const auto mode=sc_occluder_mode(modes,e.id);
        if(mode==ScOccluderMode::none) continue;
        if(mode==ScOccluderMode::body&&(!e.solid||e.sensor||e.one_way||(!e.body_type&&!e.dynamic))) continue;
        const auto pose=sc_display_pose(world,e,alpha);
        const float cosine=std::cos(pose.angle),sine=std::sin(pose.angle),cx=pose.x+e.w*.5f,cy=pose.y+e.h*.5f;
        auto add=[&](Polygon p) {
            p.entity=e.id;
            for(std::size_t i=0;i<p.count;++i) {
                const float x=p.points[i].x-e.w*.5f,y=p.points[i].y-e.h*.5f;
                p.points[i]={cx+x*cosine-y*sine,cy+x*sine+y*cosine};
            }
            append(p,region);
        };
        if(mode==ScOccluderMode::bounds) add(shape(0,0,e.w,e.h,0,nullptr,0));
        else if(e.shape_count) for(int i=0;i<e.shape_count;++i) {
            const auto& s=e.shapes[static_cast<std::size_t>(i)];
            add(shape(s.x,s.y,s.w,s.h,s.kind,s.vertices.data(),s.vertex_count));
        } else add(shape(0,0,e.w,e.h,e.shape,e.vertices.data(),e.vertex_count));
    }
    if(required_>polygons_.size()) { count_=0; return std::unexpected("visible occluder capacity exceeded"); }
    return {};
}
ScOcclusion::Edge ScOcclusion::relative_edge(Point a,Point b,float x,float y) {
    const double ax=double(a.x)-x,ay=double(a.y)-y,ex=double(b.x)-a.x,ey=double(b.y)-a.y;
    return {ax,ay,ex,ey,cross(ax,ay,ex,ey)};
}
double ScOcclusion::Edge::hit(double vx,double vy,double nearest) const {
    const double divisor=cross(vx,vy,ex,ey);
    if(std::abs(divisor)<1e-12) return nearest;
    const double t=winding/divisor;
    if(t<0||t>=nearest) return nearest;
    const double u=cross(ax,ay,vx,vy)/divisor;
    return u>=0&&u<=1?t:nearest;
}
float ScOcclusion::distance(float x,float y,float dx,float dy,float radius,ScEntityId ignore) const {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(radius)||radius<0)
        throw std::invalid_argument("invalid light ray");
    const double magnitude=std::hypot(double(dx),double(dy));
    if(magnitude==0) throw std::invalid_argument("light ray requires a nonzero direction");
    const double vx=dx/magnitude,vy=dy/magnitude;
    double nearest=radius;
    const ScLightBounds bounds{x-radius,y-radius,2*radius,2*radius};
    for(std::size_t i=0;i<count_;++i) {
        const auto& p=polygons_[i];
        if(p.ledge||(ignore&&p.entity==ignore)||!overlaps(bounds,p.bounds)) continue;
        bool positive=false,negative=false;
        for(std::size_t j=0;j<p.count;++j) {
            const auto e=relative_edge(p.points[j],p.points[(j+1)%p.count],x,y);
            positive|=e.winding>1e-7; negative|=e.winding< -1e-7;
            nearest=e.hit(vx,vy,nearest);
        }
        if(!(positive&&negative)) return 0; // Inside or touching this closed convex occluder.
    }
    return static_cast<float>(nearest);
}
std::span<const ScLightPoint> ScOcclusion::outline(float x,float y,float radius,ScEntityId ignore,bool shadows,const std::array<float,4>& beam) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(radius)||radius<=0)
        throw std::invalid_argument("invalid light outline");
    std::size_t count=0;
    auto angle=[&](double a) { a=std::fmod(a+tau,tau); angles_[count++]=a; };
    const bool projected=beam[1]>0;
    const float near_width=beam[2];
    const float left_slope=projected?(beam[0]-beam[3]+near_width)/beam[1]:0;
    const float right_slope=projected?(beam[0]+beam[3]-near_width)/beam[1]:0;
    ScLightBounds bounds{x-radius,y-radius,2*radius,2*radius};
    if(projected) {
        const float left=std::min(-near_width,beam[0]-beam[3]),right=std::max(near_width,beam[0]+beam[3]);
        bounds={x+left,y,right-left,beam[1]};
        angle(0); angle(tau*.5);
        angle(std::atan2(beam[1],beam[0]-beam[3])); angle(std::atan2(beam[1],beam[0]+beam[3]));
        // A few interior rays keep the existing radial attenuation smooth across the footprint.
        for(int i=1;i<16;++i) angle(std::atan2(beam[1],beam[0]+beam[3]*float(i-8)/8.f));
    } else for(std::size_t i=0;i<radial_rays;++i) angle(double(i)*tau/double(radial_rays));
    light_edges_.clear();
    bool inside=false;
    for(std::size_t i=0;shadows&&i<count_;++i) {
        const auto& p=polygons_[i];
        if((p.ledge&&(!projected||y>p.bounds.y))||(ignore&&p.entity==ignore)||!overlaps(bounds,p.bounds)) continue;
        if(projected) {
            const float y0=std::max(0.f,p.bounds.y-y),y1=std::min(beam[1],p.bounds.y+p.bounds.h-y);
            const float lo=x-near_width+std::min(left_slope*y0,left_slope*y1);
            const float hi=x+near_width+std::max(right_slope*y0,right_slope*y1);
            if(p.bounds.x>hi||p.bounds.x+p.bounds.w<lo) continue;
        }
        bool positive=false,negative=false;
        for(std::size_t j=0;j<p.count;++j) {
            const auto e=relative_edge(p.points[j],p.points[(j+1)%p.count],x,y);
            light_edges_.push_back(e);
            positive|=e.winding>1e-7; negative|=e.winding< -1e-7;
            if(!projected||e.ay>=0.) {
                const double a=std::atan2(e.ay,e.ax);
                angle(a-1e-5); angle(a); angle(a+1e-5);
            }
        }
        inside|=!(positive&&negative);
    }
    std::sort(angles_.begin(),angles_.begin()+static_cast<std::ptrdiff_t>(count));
    for(std::size_t i=0;i<count;++i) {
        const double dx=std::cos(angles_[i]),dy=std::sin(angles_[i]);
        double nearest=inside?0:radius;
        if(projected&&nearest>0.) {
            if(dy<0.) nearest=0.;
            else {
                if(dy>1e-10) nearest=std::min(nearest,beam[1]/dy);
                const double right=dx-right_slope*dy,left=left_slope*dy-dx;
                if(right>1e-10) nearest=std::min(nearest,near_width/right);
                if(left>1e-10) nearest=std::min(nearest,near_width/left);
            }
        }
        if(nearest>0.) for(const auto& edge:light_edges_) nearest=edge.hit(dx,dy,nearest);
        const auto d=static_cast<float>(nearest);
        outline_[i]={x+static_cast<float>(dx)*d,y+static_cast<float>(dy)*d,d};
    }
    outline_[count]=outline_[0]; return {outline_.data(),count+1};
}
