#include "vector_stream.h"
#include "external/glad.h"
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>

ScVectorStream::~ScVectorStream() { clear(); }
void ScVectorStream::release_meshes() noexcept {
    for(auto& [id,mesh]:meshes_) {
        glDeleteBuffers(1,&mesh.vbo); glDeleteVertexArrays(1,&mesh.vao);
    }
    meshes_.clear();
}
void ScVectorStream::prune(const ScVectors& store) {
    for(auto it=meshes_.begin();it!=meshes_.end();) {
        if(store.paths.contains(it->first)) { ++it; continue; }
        glDeleteBuffers(1,&it->second.vbo); glDeleteVertexArrays(1,&it->second.vao);
        it=meshes_.erase(it);
    }
}
void ScVectorStream::clear() noexcept {
    release_meshes();
    if(vbo_) glDeleteBuffers(1,&vbo_);
    if(vao_) glDeleteVertexArrays(1,&vao_);
    vao_=vbo_=0; cursor_=capacity_=0;
    std::vector<ScStreamVertex>{}.swap(vertices);
}
void ScVectorStream::begin_frame() {
    submitted=cached_vertices=0;
    if(!vao_) {
#ifdef SC_HAS_DEVTOOLS
        const char* mode=std::getenv("SHINY_VECTOR_BACKEND");
        cached_=!mode||std::strcmp(mode,"stream")!=0;
#endif
        glGenVertexArrays(1,&vao_); glBindVertexArray(vao_);
        glGenBuffers(1,&vbo_); glBindBuffer(GL_ARRAY_BUFFER,vbo_);
        auto attribute=[](GLuint location,int size,GLenum type,GLboolean normalize,std::size_t offset) {
            glEnableVertexAttribArray(location);
            glVertexAttribPointer(location,size,type,normalize,sizeof(ScStreamVertex),reinterpret_cast<const void*>(offset));
        };
        attribute(0,2,GL_FLOAT,GL_FALSE,offsetof(ScStreamVertex,x));
        attribute(1,2,GL_FLOAT,GL_FALSE,offsetof(ScStreamVertex,u));
        attribute(2,3,GL_FLOAT,GL_FALSE,offsetof(ScStreamVertex,gain));
        attribute(3,4,GL_UNSIGNED_BYTE,GL_TRUE,offsetof(ScStreamVertex,color));
        glBindVertexArray(0);
        capacity_=16384;
        vertices.reserve(8192);
    }
    glBindBuffer(GL_ARRAY_BUFFER,vbo_);
    glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(capacity_*sizeof(ScStreamVertex)),nullptr,GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    cursor_=0;
}
void ScVectorStream::start_draw() {
    // Tessellated contours and AA fringes may each use either winding.
    cull_=glIsEnabled(GL_CULL_FACE)!=0;
    if(cull_) glDisable(GL_CULL_FACE);
}
void ScVectorStream::end_draw() {
    glVertexAttrib1f(5,0);
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER,0); glUseProgram(0);
    if(cull_) glEnable(GL_CULL_FACE);
}
void ScVectorStream::submit() {
    if(vertices.empty()) return;
    glBindVertexArray(vao_); glBindBuffer(GL_ARRAY_BUFFER,vbo_);
    if(cursor_+vertices.size()>capacity_) {
        capacity_=std::max(capacity_,vertices.size());
        glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(capacity_*sizeof(ScStreamVertex)),nullptr,GL_STREAM_DRAW);
        cursor_=0;
    }
    glBufferSubData(GL_ARRAY_BUFFER,static_cast<GLintptr>(cursor_*sizeof(ScStreamVertex)),static_cast<GLsizeiptr>(vertices.size()*sizeof(ScStreamVertex)),vertices.data());
    glVertexAttrib1f(5,0);
    glDrawArrays(GL_TRIANGLES,static_cast<GLint>(cursor_),static_cast<GLsizei>(vertices.size()));
    submitted+=vertices.size(); cursor_+=vertices.size(); vertices.clear();
}

void ScVectorStream::draw_path(std::uint64_t id,const ScVectorPath& path,bool fringe,float x,float y,
        float c,float s,float pixel,float gain,float cosine,float sine,std::uint32_t tint) {
    auto& gpu=meshes_[id];
    if(gpu.scale!=path.scale) {
        if(!gpu.vao) {
            glGenVertexArrays(1,&gpu.vao); glGenBuffers(1,&gpu.vbo);
        }
        glBindVertexArray(gpu.vao); glBindBuffer(GL_ARRAY_BUFFER,gpu.vbo);
        struct Vertex { float x,y,fx,fy,coverage; };
        std::vector<Vertex> data;
        data.reserve(path.mesh.triangles.size()+path.mesh.fringe.size());
        auto append=[&](const auto& triangles){
            for(const auto& v:triangles) data.push_back({v.point.x,v.point.y,v.fringe.x,v.fringe.y,float(v.color&255)/255.f});
        };
        append(path.mesh.triangles); gpu.fill=static_cast<int>(data.size());
        append(path.mesh.fringe); gpu.total=static_cast<int>(data.size());
        glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(data.size()*sizeof(Vertex)),data.data(),GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),nullptr);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<const void*>(offsetof(Vertex,fx)));
        glEnableVertexAttribArray(6); glVertexAttribPointer(6,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<const void*>(offsetof(Vertex,coverage)));
        gpu.scale=path.scale;
    } else glBindVertexArray(gpu.vao);
    glVertexAttrib4f(4,x,y,c,s);
    glVertexAttrib1f(5,pixel);
    glVertexAttrib3f(2,gain,cosine,sine);
    glVertexAttrib4Nub(3,static_cast<unsigned char>(tint>>24),static_cast<unsigned char>(tint>>16),
        static_cast<unsigned char>(tint>>8),static_cast<unsigned char>(tint));
    const int count=fringe?gpu.total:gpu.fill;
    glDrawArrays(GL_TRIANGLES,0,count);
    submitted+=static_cast<std::size_t>(count); cached_vertices+=static_cast<std::size_t>(count);
}
