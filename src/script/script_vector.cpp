#include "script_vector.h"
#include "script_api.h"
#include "script_fields.h"
#include "shiny/script_data.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace {
ScScript& script(lua_State* L) { return **static_cast<ScScript**>(lua_getextraspace(L)); }
ScVectors& vectors(ScWorld& w) {
    if(!w.vectors) w.vectors=std::make_unique<ScVectors>();
    return *w.vectors;
}
void mutable_phase(lua_State* L) {
    if(script(L).phase>=2) luaL_error(L,"vector paths require load, init or update");
}
float coordinate(double n) {
    if(!std::isfinite(n)||std::abs(n)>1e6) throw std::invalid_argument("invalid vector coordinate");
    return static_cast<float>(n);
}
bool choice(lua_State* L,const char* key,const char* first,const char* second) {
    lua_getfield(L,2,key);
    bool selected=false;
    if(!lua_isnil(L,-1)) {
        const std::string_view value=luaL_checkstring(L,-1);
        if(value!=first&&value!=second) luaL_error(L,"invalid vector style %s",key);
        selected=value==second;
    }
    lua_pop(L,1); return selected;
}
int create(lua_State* L) {
    mutable_phase(L);
    ScVectorStyle style;
    if(lua_gettop(L)>2) return luaL_error(L,"create(commands,style?)");
    if(!lua_isnoneornil(L,2)) {
        static const char* keys[]={"rule","width","join","cap",nullptr};
        strict_keys(L,2,keys,"vector style");
        style.even_odd=choice(L,"rule","nonzero","evenodd");
        style.round_join=choice(L,"join","bevel","round");
        style.round_cap=choice(L,"cap","butt","round");
        float_field(L,2,"width",&style.width,0,4096);
    }
    auto& w=*script(L).world; auto& store=vectors(w);
    if(store.serial==UINT32_MAX) return luaL_error(L,"vector path handles exhausted");
    const auto id=(std::uint64_t(w.epoch)<<32)|(store.serial+1);
    {
        auto value=sc_lua_read(L,1);
        if(!value) throw std::invalid_argument(value.error());
        const auto* ops=std::get_if<ScValue::Array>(&value->data);
        if(!ops||ops->empty()) throw std::invalid_argument("path requires an array of commands");
        ScVectorPath path; path.style=style;
        for(const auto& item:*ops) {
            const auto* args=std::get_if<ScValue::Array>(&item.data);
            if(!args||args->empty()) throw std::invalid_argument("empty path command");
            const auto verb=args->front().text();
            if(verb.size()!=1||std::string_view("MLQCZ").find(verb[0])==std::string_view::npos)
                throw std::invalid_argument("expected M, L, Q, C or Z");
            const std::size_t n=verb=="Z"?0:verb=="C"?3:verb=="Q"?2:1;
            if(args->size()!=1+2*n) throw std::invalid_argument("wrong coordinate count for "+verb);
            ScVectorOp op; op.kind=verb[0];
            for(std::size_t i=0;i<n;++i)
                op.points[i]={coordinate((*args)[1+2*i].number(NAN)),coordinate((*args)[2+2*i].number(NAN))};
            path.commands.push_back(op);
        }
        path.prepare(1);
        store.paths.emplace(id,std::move(path)); ++store.serial;
    }
    lua_pushinteger(L,static_cast<lua_Integer>(id)); return 1;
}
int release(lua_State* L) {
    mutable_phase(L);
    if(lua_gettop(L)!=1) return luaL_error(L,"release(path)");
    auto& store=vectors(*script(L).world);
    if(!store.paths.erase(static_cast<std::uint64_t>(luaL_checkinteger(L,1)))) return luaL_error(L,"stale vector path");
    return 0;
}
ScDraw paint(lua_State* L,ScVectorDraw& item) {
    auto& s=script(L);
    if(s.phase!=2||lua_gettop(L)>2) luaL_error(L,"vector drawing requires draw() and optional paint");
    if(s.world->draw_count>=static_cast<int>(s.world->draws.size())) luaL_error(L,"draw queue capacity exhausted");
    ScDraw d; d.kind=SC_DRAW_VECTOR; d.color=0xffffffff;
    if(lua_isnoneornil(L,2)) return d;
    static const char* keys[]={"x","y","scale","angle","layer","color","material","stage","emission","feather","unlit","variant",nullptr};
    strict_keys(L,2,keys,"vector paint");
    float_field(L,2,"x",&d.x,-1e6,1e6); float_field(L,2,"y",&d.y,-1e6,1e6);
    float_field(L,2,"scale",&item.scale,.001,4096);
    float_field(L,2,"angle",&d.angle,-1e6,1e6);
    color_field(L,2,"color",&d.color);
    float_field(L,2,"emission",&d.emission,0,16);
    float_field(L,2,"feather",&item.feather,1,6);
    int_field(L,2,"variant",&item.variant,0,7);
    lua_getfield(L,2,"unlit");
    if(!lua_isnil(L,-1)) {
        luaL_checktype(L,-1,LUA_TBOOLEAN);
        d.unlit=lua_toboolean(L,-1)!=0;
    }
    lua_pop(L,1);
    lua_getfield(L,2,"stage");
    if(!lua_isnil(L,-1)) {
        const std::string_view stage=luaL_checkstring(L,-1);
        if(stage!="world"&&stage!="after_post") luaL_error(L,"vector stage must be world or after_post");
        d.after_post=stage=="after_post";
    }
    lua_pop(L,1);
    lua_getfield(L,2,"layer"); d.layered=!lua_isnil(L,-1); lua_pop(L,1);
    int_field(L,2,"layer",&d.layer,-32768,32767);
    lua_getfield(L,2,"material");
    if(!lua_isnil(L,-1)) {
        d.material=static_cast<std::uint64_t>(luaL_checkinteger(L,-1));
#ifdef SC_HAS_ADVANCED_RENDER
        auto* material=s.materials?s.materials->find(d.material):nullptr;
        if(material&&d.after_post&&material->scene_read) luaL_error(L,"after_post vector material cannot read the world snapshot");
        if(!material||material->postprocess) luaL_error(L,"vector paint requires a live surface material");
#else
        luaL_error(L,"vector material requires advanced rendering");
#endif
    }
    lua_pop(L,1); return d;
}
void enqueue(ScWorld& w,ScDraw& d,ScVectorDraw item) {
    d.vector_index=w.vectors->draws.size();
    w.vectors->draws.push_back(item);
    w.vectors->has_foreground|=d.after_post;
    w.draws[static_cast<std::size_t>(w.draw_count++)]=d;
}
int draw(lua_State* L) {
    ScVectorDraw item; auto d=paint(L,item);
    auto& w=*script(L).world; auto& store=vectors(w);
    item.path=static_cast<std::uint64_t>(luaL_checkinteger(L,1));
    auto it=store.paths.find(item.path);
    if(it==store.paths.end()) return luaL_error(L,"stale vector path");
    auto& path=it->second;
    if(path.prepare(item.scale*w.camera.zoom)) ++store.rebuilds;
    item.left=path.left; item.top=path.top; item.right=path.right; item.bottom=path.bottom;
    enqueue(w,d,item); return 0;
}
float component(lua_State* L,int row,int i) {
    lua_rawgeti(L,row,i);
    if(lua_type(L,-1)!=LUA_TNUMBER) luaL_error(L,"strip coordinates must be numbers");
    const auto n=coordinate(lua_tonumber(L,-1)); lua_pop(L,1); return n;
}
int strip(lua_State* L) {
    ScVectorDraw item; auto d=paint(L,item);
    auto& w=*script(L).world; auto& store=vectors(w);
    item.count=array_length(L,1,65536,"strip edges");
    if(item.count<2) return luaL_error(L,"strip requires at least two pairs");
    item.first=store.edge_used;
    store.edges.resize(item.first+item.count);
    for(std::size_t i=0;i<item.count;++i) {
        lua_rawgeti(L,1,static_cast<lua_Integer>(i+1));
        const int row=lua_gettop(L); const auto n=array_length(L,row,6,"strip pair");
        if(n<4) return luaL_error(L,"strip pair needs four coordinates");
        ScVectorEdge e{{component(L,row,1),component(L,row,2)},{component(L,row,3),component(L,row,4)}};
        if(n>=5) { lua_rawgeti(L,row,5); e.ca=color_at(L,-1); lua_pop(L,1); e.cb=e.ca; }
        if(n==6) { lua_rawgeti(L,row,6); e.cb=color_at(L,-1); lua_pop(L,1); }
        if(i==0) { item.left=item.right=e.a.x; item.top=item.bottom=e.a.y; }
        for(auto p:{e.a,e.b}) {
            item.left=std::min(item.left,p.x); item.right=std::max(item.right,p.x);
            item.top=std::min(item.top,p.y); item.bottom=std::max(item.bottom,p.y);
        }
        store.edges[item.first+i]=e; lua_pop(L,1);
    }
    enqueue(w,d,item); store.edge_used+=item.count; return 0;
}
constexpr ScLuaParameter create_args[]={{"commands","table[]"},{"style","ScVectorStyle",false}};
constexpr ScLuaParameter draw_args[]={{"path","integer"},{"paint","ScVectorPaint",false}};
constexpr ScLuaParameter strip_args[]={{"edges","table[]"},{"paint","ScVectorPaint",false}};
constexpr ScLuaParameter release_args[]={{"path","integer"}};
constexpr ScLuaContract creation{create_args,"integer",ScLuaPhases::mutate},drawing{draw_args,nullptr,ScLuaPhases::draw},
    strips{strip_args,nullptr,ScLuaPhases::draw},deletion{release_args,nullptr,ScLuaPhases::mutate};
const ScLuaApi api[]={
    {"create",sc_lua_guard<create>,"create(commands,style?)","Compile a room-owned path from M/L/Q/C/Z command arrays.",&creation},
    {"draw",sc_lua_guard<draw>,"draw(path,paint?)","Draw a cached path in world coordinates.",&drawing},
    {"strip",sc_lua_guard<strip>,"strip(edges,paint?)","Draw ordered pairs {ax,ay,bx,by,colorA?,colorB?} as a continuous ribbon.",&strips},
    {"release",sc_lua_guard<release>,"release(path)","Release a path before the end of its room.",&deletion},
    {nullptr,nullptr,nullptr,nullptr}
};
}
void sc_script_vector_register(lua_State* L) { lua_newtable(L); sc_api_register(L,api); lua_setfield(L,-2,"vector"); }
void sc_script_vector_describe() { sc_api_describe(api,"sc.vector."); }
ScValue sc_script_vector_contracts() {
    using V=ScValue;
    auto field=[](const char* name,const char* type,const char* description) {
        return V{V::Object{{"name",V{std::string(name)}},{"type",V{std::string(type)}},
            {"description",V{std::string(description)}},{"required",V{false}}}};
    };
    auto record=[](V::Array fields) { return V{V::Object{{"fields",V{std::move(fields)}},{"constraints",V{V::Array{}}}}}; };
    return V{V::Object{
        {"ScVectorStyle",record({field("rule","'nonzero'|'evenodd'","Compound fill rule, default nonzero."),
            field("width","number","Zero fills, positive width strokes in local units."),
            field("cap","'butt'|'round'","Open stroke end, default butt."),
            field("join","'bevel'|'round'","Stroke corner, default bevel.")})},
        {"ScVectorPaint",record({field("x","number","World origin X."),field("y","number","World origin Y."),
            field("scale","number","Uniform local scale, default one."),field("angle","number","Rotation in radians."),
            field("layer","integer","World layer; omitted draws after layered geometry."),
            field("variant","integer","Per-instance shader choice 0..7 (scSurfaceVariant)."),
            field("unlit","boolean","Keep the authored surface independent of room and point lighting in HDR worlds."),
            field("feather","number","Native-resolution contour fringe width in output pixels, 1..6."),
            field("emission","number","Linear added radiance scale 0..16 in HDR worlds."),
            field("stage","'world'|'after_post'","World pass or display-space foreground using the world camera."),
            field("color","ScColor","Multiplicative RGBA tint."),field("material","integer","Surface material from the advanced build.")})}
    }};
}
