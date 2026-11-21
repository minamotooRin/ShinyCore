#pragma once
#include "shader.h"

// The material texture shares all source UVs with albedo. RGB is linear tangent data, alpha is emissive coverage.
struct ScAtlasSurface {
    ScGpuShader gpu;
    int mode{},mapped{},material{},gain{},sun{},sun_color{},unlit{};
    ScAtlasSurface() {
        gpu.compile(R"(#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
flat in vec3 scAtlasBasis;
uniform sampler2D texture0,materialMap;
uniform int imagePass,hasMap,unlit;
uniform float emissionGain;
uniform vec4 sun;
uniform vec3 sunColor;
out vec4 finalColor;
out vec4 scEmissionOut;
vec3 linear(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),greaterThan(c,vec3(.04045)));}
void main(){
    vec4 c=texture(texture0,fragTexCoord)*fragColor;
    if(c.a<=0.)discard;
    scEmissionOut=vec4(0.,0.,0.,c.a);
    if(imagePass==2){finalColor=c;return;}
    vec4 m=hasMap!=0?texture(materialMap,fragTexCoord):vec4(.5,.5,1.,0.);
    vec3 n=m.rgb*2.-1.;
    vec2 axis=normalize(scAtlasBasis.xy);
    n.xy=mat2(axis.x,axis.y,-axis.y*sign(scAtlasBasis.z),axis.x*sign(scAtlasBasis.z))*n.xy;
    n=normalize(n+vec3(0.,0.,1.e-8));
    if(imagePass==1){finalColor=vec4(hasMap!=0&&unlit==0?n*.5+.5:vec3(.5),c.a);return;}
    vec3 base=linear(c.rgb);
    float diffuse=max(0.,dot(n,normalize(sun.xyz)));
    vec3 key=vec3(1.-sun.w)+sun.w*(.4+diffuse)*sunColor;
    vec3 lit=hasMap!=0&&unlit==0?base*key:base;
    if(imagePass==3) {
        lit=max(lit,vec3(0.));
        finalColor=vec4(mix(12.92*lit,1.055*pow(lit,vec3(1./2.4))-.055,greaterThan(lit,vec3(.0031308))),c.a);
        return;
    }
    finalColor=vec4(unlit!=0?vec3(0.):lit,c.a);
    scEmissionOut=vec4(base*(m.a*emissionGain+(unlit!=0?1.:0.)),c.a);
})");
        mode=gpu.uniform("imagePass");mapped=gpu.uniform("hasMap");material=gpu.uniform("materialMap");
        gain=gpu.uniform("emissionGain");sun=gpu.uniform("sun");sun_color=gpu.uniform("sunColor");unlit=gpu.uniform("unlit");
    }
};
