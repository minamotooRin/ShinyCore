#pragma once
#include <string>
#include <string_view>

// Artist shaders use display-sRGB. World compositing and the post chain use linear light.
inline std::string sc_surface_source(std::string source,bool hdr) {
    const bool normals=source.find("scSurfaceNormal(")!=std::string::npos;
    const auto version=source.find("#version");
    const auto line=version==std::string::npos?0:source.find('\n',version)+1;
    if(!hdr) {
        if(source.find("scSurfaceVariant")!=std::string::npos) source.insert(line,"flat in float scSurfaceVariant;\n");
        if(source.find("scSceneColor(")!=std::string::npos)
            source.insert(line,"vec3 scSceneColor(vec3 c){return c;}\n");
        return source;
    }
    std::string header=R"(
out vec4 scEmissionOut;
flat in vec3 scPaint;
flat in float scSurfaceVariant;
in vec2 scLocalCoord;
in vec2 scWorldCoord;
vec3 scSceneColor(vec3 c) {
    c=max(c,vec3(0));
    return mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,greaterThan(c,vec3(.0031308)));
}
vec3 scLinearColor(vec3 c) {
    c=max(c,vec3(0));
    return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),greaterThan(c,vec3(.04045)));
}
#define main scArtistMain
)";
    if(normals) header+=R"(
uniform vec4 scSun;
uniform int scPointCount;
uniform vec4 scPointPosition[8],scPointColor[8];
)";
    source.insert(line,header);
    source+="\n#undef main\nvoid main(){scArtistMain(); scEmissionOut=vec4(0.,0.,0.,finalColor.a); if(scPaint.x<0.)return;\nvec3 albedo=scLinearColor(finalColor.rgb); float gain=scPaint.x;\nif(gain>=32.){scEmissionOut.rgb=albedo*(gain-32.);finalColor.rgb=vec3(0.);return;}\nvec3 light=vec3(1.);\n";
    if(normals) source+=R"(
    vec3 n=normalize(scSurfaceNormal(scLocalCoord,scWorldCoord));
    vec2 basis=scPaint.yz;
    n.xy=mat2(basis.x,basis.y,-basis.y,basis.x)*n.xy;
    vec3 sun=normalize(scSun.xyz);
    light+=scSun.w*(max(0.,dot(n,sun))-max(0.,sun.z));
    for(int i=0;i<scPointCount;i++){
        vec4 p=scPointPosition[i];
        vec2 delta=p.xy-scWorldCoord;
        float falloff=max(0.,1.-length(delta)/p.w);
        vec3 direction=normalize(vec3(delta,p.z));
        light+=scPointColor[i].rgb*falloff*(max(0.,dot(n,direction))-direction.z);
    }
)";
    source+="scEmissionOut.rgb=albedo*max(0.,gain-1.); finalColor.rgb=albedo*max(light,vec3(.15));}\n";
    return source;
}

inline constexpr const char* sc_default_surface=R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main(){ finalColor=fragColor*texture(texture0,fragTexCoord); }
)";

// A hue-preserving exponential shoulder rolls bright highlights towards display white.
inline constexpr const char* sc_display_shader=R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    vec4 scene=texture(texture0,fragTexCoord);
    vec3 c=max(vec3(0.),scene.rgb);
    float peak=max(c.r,max(c.g,c.b));
    if(peak>.8) c*= (.8+.2*(1.-exp(-5.*(peak-.8))))/peak;
    vec3 srgb=mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,greaterThan(c,vec3(.0031308)));
    finalColor=vec4(srgb,scene.a);
})";

inline constexpr const char* sc_light_composite=R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0,scIlluminance,scEmission;
uniform int scLighting;
out vec4 finalColor;
void main(){
    vec4 base=texture(texture0,fragTexCoord);
    vec3 illuminance=scLighting!=0?texture(scIlluminance,fragTexCoord).rgb:vec3(1.);
    finalColor=vec4(base.rgb*illuminance+texture(scEmission,fragTexCoord).rgb,base.a);
})";
