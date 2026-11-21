#include "materials.h"
#include "shader.h"
#include "hdr_surface.h"
#include "shiny/core.h"
#include "external/glad.h"
#include <rlgl.h>
#include <raymath.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace {
GLenum uniform_type(ScUniformType type) {
    constexpr GLenum types[]={GL_FLOAT,GL_FLOAT_VEC2,GL_FLOAT_VEC3,GL_FLOAT_VEC4,GL_INT,GL_BOOL,GL_SAMPLER_2D};
    return types[static_cast<size_t>(type)];
}
}
struct ScGpuMaterials::Program {
    Program()=default;
    Program(const Program&)=delete;
    Program& operator=(const Program&)=delete;
    ScGpuShader gpu;
    ScMaterialId material{};
    bool postprocess{};
    int scene_location{-1},resolution_location{-1};
    std::array<int,32> uniforms{};
    std::array<ScUniform,32> values{};
    size_t count{};
    int sun_location{-1},points_location{-1},colors_location{-1},count_location{-1};
    std::uint64_t light_revision{};
    void compile(const ScMaterial& source,bool hdr) {
        const auto code=source.postprocess?source.source:sc_surface_source(source.source,hdr);
        gpu.compile(code.c_str()); const auto id=gpu.get().id;
        uniforms.fill(-1);
        GLint active=0; glGetProgramiv(id,GL_ACTIVE_UNIFORMS,&active);
        for(GLint i=0;i<active;++i) {
            char name[256]{}; GLsizei length=0; GLint size=0; GLenum type=0;
            glGetActiveUniform(id,static_cast<GLuint>(i),sizeof name,&length,&size,&type,name);
            if(!std::strcmp(name,"mvp")) continue;
            if(hdr&&!source.postprocess) {
                auto loc=gpu.uniform(name);
                if(!std::strcmp(name,"scSun")) { sun_location=loc; continue; }
                if(!std::strcmp(name,"scPointCount")) { count_location=loc; continue; }
                if(!std::strcmp(name,"scPointPosition[0]")) { points_location=loc; continue; }
                if(!std::strcmp(name,"scPointColor[0]")) { colors_location=loc; continue; }
            }
            if(!std::strcmp(name,"texture0")&&type==GL_SAMPLER_2D&&size==1) continue;
            if(!std::strcmp(name,"colDiffuse")&&type==GL_FLOAT_VEC4&&size==1) continue;
            if((source.postprocess||source.scene_read)&&size==1) {
                if(!std::strcmp(name,"sc_scene")&&type==GL_SAMPLER_2D) { scene_location=glGetUniformLocation(id,name); continue; }
                if(!std::strcmp(name,"sc_resolution")&&type==GL_FLOAT_VEC2) { resolution_location=glGetUniformLocation(id,name); continue; }
            }
            size_t at=0; while(at<source.uniform_count&&std::strcmp(source.uniforms[at].name,name)) ++at;
            if(at==source.uniform_count||size!=1||type!=uniform_type(source.uniforms[at].type))
                throw std::runtime_error(std::string("undeclared or mismatched shader uniform: ")+name);
            uniforms[at]=glGetUniformLocation(id,name);
        }
        for(size_t i=0;i<source.uniform_count;++i)
            if(uniforms[i]<0) throw std::runtime_error(std::string("uniform missing or optimized out: ")+source.uniforms[i].name);
        material=source.id; count=source.uniform_count; postprocess=source.postprocess;
    }
};
ScGpuMaterials::ScGpuMaterials()=default;
ScGpuMaterials::~ScGpuMaterials()=default;
ScGpuMaterials::ScGpuMaterials(ScGpuMaterials&&) noexcept=default;
ScGpuMaterials& ScGpuMaterials::operator=(ScGpuMaterials&&) noexcept=default;
void ScGpuMaterials::clear() noexcept {
    default_surface_.reset(); hdr_=false;
    for(auto& program:programs_) program.reset();
    attempted_ids_.fill(0); attempted_revisions_.fill(0);
}
ScResult<void> ScGpuMaterials::sync(ScMaterials* materials,bool require_all,bool hdr) {
    if(hdr_!=hdr) {
        clear();
        if(hdr) {
            auto surface=std::make_unique<Program>();
            ScMaterial definition; definition.source=sc_default_surface;
            try { surface->compile(definition,true); }
            catch(const std::exception& error) { return std::unexpected(error.what()); }
            default_surface_=std::move(surface);
        }
        hdr_=hdr;
    }
    if(!materials) return {};
    size_t slot=0;
    for(auto& material:materials->entries()) {
        auto& program=programs_[slot];
        if(!material.id) { program.reset(); attempted_ids_[slot]=attempted_revisions_[slot]=0; ++slot; continue; }
        if(attempted_ids_[slot]!=material.id||attempted_revisions_[slot]!=material.revision) {
            if(program&&program->material!=material.id) program.reset();
            attempted_ids_[slot]=material.id; attempted_revisions_[slot]=material.revision;
            material.attempted_revision=material.revision;
            try {
                auto candidate=std::make_unique<Program>(); candidate->compile(material,hdr);
                program=std::move(candidate); material.compiled_revision=material.revision; material.error.clear();
            } catch(const std::exception& error) {
                material.error=material.shader+": "+error.what();
                if(require_all) return std::unexpected(material.error);
                std::fprintf(stderr,"[shiny] material: %s\n",material.error.c_str());
            }
        }
        if(program) program->values=material.uniforms;
        else if(require_all) return std::unexpected(material.error);
        ++slot;
    }
    return {};
}
void ScGpuMaterials::lights(const ScLighting& lighting,const ScWorld& world,float alpha) {
    sun_=lighting.sun; point_count_=0; ++light_revision_;
    ScLightFrame visible;
    if(!sc_collect_lights(world,lighting,visible,alpha)) return;
    for(size_t i=0;i<visible.count&&point_count_<8;i++) {
        const auto& p=visible.lights[i];
        if(p.beam[1]>0) continue; // Projected sources use the shadowed, aperture-clipped normal target.
        positions_[point_count_]={p.x,p.y,p.height,p.radius};
        const float strength=p.intensity*static_cast<float>(p.color&255)/65025.f;
        colors_[point_count_++]={static_cast<float>((p.color>>24)&255)*strength,
            static_cast<float>((p.color>>16)&255)*strength,static_cast<float>((p.color>>8)&255)*strength,0};
    }
}
namespace {
void direct_vector_program(Shader shader) {
    glUseProgram(shader.id);
    const auto mvp=MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection());
    SetShaderValueMatrix(shader,shader.locs[SHADER_LOC_MATRIX_MVP],mvp);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,rlGetTextureIdDefault());
}
}
bool ScGpuMaterials::default_surface(bool direct) {
    if(!default_surface_) return false;
    if(direct) direct_vector_program(default_surface_->gpu.get()); else BeginShaderMode(default_surface_->gpu.get());
    return true;
}
bool ScGpuMaterials::ready(ScMaterialId id) const noexcept {
    const auto slot=id&65535;
    return slot<programs_.size()&&programs_[slot]&&programs_[slot]->material==id;
}
bool ScGpuMaterials::begin(ScMaterialId id,Texture2D* (*texture)(const char*),Texture2D scene,bool direct,Vector2 viewport) {
    if(!ready(id)) return false;
    const auto slot=id&65535;
    auto& program=*programs_[slot]; Shader shader=program.gpu.get();
    if((program.postprocess||program.scene_location>=0)&&!scene.id) return false;
    if(direct) direct_vector_program(shader); else BeginShaderMode(shader);
    int unit=1;
    auto sampler=[&](int location,Texture2D image) {
        if(!direct) { SetShaderValueTexture(shader,location,image); return; }
        glActiveTexture(GL_TEXTURE0+static_cast<GLenum>(unit));
        glBindTexture(GL_TEXTURE_2D,image.id); glUniform1i(location,unit++);
    };
    if(program.sun_location>=0&&program.light_revision!=light_revision_) {
        program.light_revision=light_revision_;
        SetShaderValue(shader,program.sun_location,sun_.data(),SHADER_UNIFORM_VEC4);
        SetShaderValue(shader,program.count_location,&point_count_,SHADER_UNIFORM_INT);
        if(point_count_) {
            SetShaderValueV(shader,program.points_location,positions_[0].data(),SHADER_UNIFORM_VEC4,point_count_);
            SetShaderValueV(shader,program.colors_location,colors_[0].data(),SHADER_UNIFORM_VEC4,point_count_);
        }
    }
    for(size_t i=0;i<program.count;++i) {
        const auto& value=program.values[i];
        switch(value.type) {
        case ScUniformType::texture:
            if(auto* asset=texture(value.texture)) sampler(program.uniforms[i],*asset);
            else { EndShaderMode(); return false; }
            break;
        case ScUniformType::integer: case ScUniformType::boolean:
            SetShaderValue(shader,program.uniforms[i],&value.integer,SHADER_UNIFORM_INT); break;
        default: SetShaderValue(shader,program.uniforms[i],value.values.data(),static_cast<int>(value.type)); break;
        }
    }
    if(program.scene_location>=0) sampler(program.scene_location,scene);
    if(direct) glActiveTexture(GL_TEXTURE0);
    if(program.resolution_location>=0) {
        const float size[]={viewport.x>0?viewport.x:static_cast<float>(scene.width),
                            viewport.y>0?viewport.y:static_cast<float>(scene.height)};
        SetShaderValue(shader,program.resolution_location,size,SHADER_UNIFORM_VEC2);
    }
    return true;
}
