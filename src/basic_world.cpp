#include "basic_world.h"
#include "material_ids.h"
#include <map>

void logLine(const char*,...);
namespace {
Shader shader;
std::map<int,MatMaps> textures;
const char* vertex=R"BASIC(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
uniform mat4 uVP,uShadowVP;
out vec3 vWorld,vNormal;
out vec4 vShadow;
invariant gl_Position;
void main(){vWorld=aPos;vNormal=aNormal;vShadow=uShadowVP*vec4(aPos,1);gl_Position=uVP*vec4(aPos,1);}
)BASIC";
const char* fragment=R"BASIC(#version 330 core
in vec3 vWorld,vNormal;
in vec4 vShadow;
uniform sampler2D uColor;
uniform sampler2DShadow uShadow;
uniform vec3 uTint,uCamera,uLightDir,uLightColor,uAmbient,uFogColor;
uniform float uRepeat,uFogDensity;
uniform int uUseTex,uSun,uShadowOn,uTonemap;
out vec4 fragColor;
void main(){
 vec3 base=uTint;
 if(uUseTex!=0)base*=texture(uColor,vWorld.xz/max(uRepeat,.1)).rgb;
 float visibility=1.;
 vec3 q=vShadow.xyz/vShadow.w*.5+.5;
 if(uShadowOn!=0&&q.z>0.&&q.z<1.&&all(greaterThanEqual(q.xy,vec2(0)))&&all(lessThanEqual(q.xy,vec2(1))))
  visibility=texture(uShadow,vec3(q.xy,q.z-.0015));
 vec3 light=max(uAmbient,vec3(.12));
 if(uSun!=0)light+=uLightColor*max(dot(normalize(vNormal),normalize(uLightDir)),0.)*visibility;
 vec3 color=base*light;
 float fog=1.-exp(-uFogDensity*length(vWorld-uCamera));
 color=mix(color,uFogColor,clamp(fog,0.,1.));
 if(uTonemap!=0)color=pow(max(color/(color+vec3(1)),vec3(0)),vec3(1./2.2));
 fragColor=vec4(color,1);
}
)BASIC";
}

bool basicWorldPrepare() {
    if(shader.prog)return true;
    std::string error;
    if(!shader.compile(vertex,fragment,error)){logLine("[very-low] basic material failed: %s",error.c_str());return false;}
    logLine("[very-low] basic world material ready (albedo, one shadow tap; no normal/ORM/IBL)");
    return true;
}

bool basicWorldBegin(const VegetationFrame& frame) {
    if(!basicWorldPrepare())return false;
    shader.use();shader.setMat4("uVP",frame.vp);shader.setMat4("uShadowVP",frame.shadowVP);
    shader.set3f("uCamera",frame.camera);shader.set3f("uLightDir",frame.lightDir);shader.set3f("uLightColor",frame.lightColor);
    shader.set3f("uAmbient",frame.ambient);shader.set3f("uFogColor",frame.fogColor);shader.set1f("uFogDensity",frame.fogDensity);
    shader.set1i("uSun",frame.sun?1:0);shader.set1i("uShadowOn",frame.sun&&frame.shadowTexture?1:0);shader.set1i("uTonemap",frame.tonemap?1:0);
    shader.set1i("uShadow",1);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,frame.shadowTexture);
    shader.set1i("uColor",0);glActiveTexture(GL_TEXTURE0);
    return true;
}

void basicWorldMaterial(const Vec3& tint,int kind,float repeatMeters) {
    shader.set3f("uTint",tint);shader.set1f("uRepeat",repeatMeters);shader.set1i("uUseTex",kind>=0?1:0);
    if(kind>=0) {
        auto& maps=textures[kind];
        if(!maps.albedo.id) {
            maps=genMaterialMaps(kind,128);
            if(maps.normal.id)glDeleteTextures(1,&maps.normal.id);
            if(maps.rough.id)glDeleteTextures(1,&maps.rough.id);
            maps.normal=Texture();maps.rough=Texture();
        }
        glBindTexture(GL_TEXTURE_2D,maps.albedo.id);
    }
}

void basicWorldRelease() {
    for(auto& item:textures)item.second.destroy();textures.clear();shader.destroy();
}
