#version 330 core
in vec3 vWorld,vNormal,vTint;
in vec2 vUV;
in vec4 vTangent;
flat in vec4 vParams;
flat in float vSeed;
uniform sampler2D uTex,uNormalMap,uOrmMap;
uniform sampler2DShadow uShadowMap;
uniform int uCutout,uNormalRG,uTonemap,uThermal;
uniform vec3 uViewPos,uLightDir,uLightColor,uAmbient,uFogColor;
uniform vec3 uBaseColorFactor;
uniform float uFogDensity,uNormalDist,uRoughnessFloor;
uniform int uShadowOn,uShadowTaps;
uniform float uShadowTexel,uShadowSpan,uShadowFit;
uniform vec2 uShadowLod;
uniform mat4 uShadowVP;
out vec4 frag;
#include "foliage_alpha.glsl"
#include "foliage_brdf.glsl"
#include "ibl.glsl"
#include "local_lights.glsl"
float ign(vec2 p){return foliageNoise(p);}
#include "foliage_shadow_filter.glsl"
vec3 foliageTonemap(vec3 c){return clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.0,1.0);}
void main() {
    vec4 textureColor=texture(uTex,vUV);
    foliageCoverage(textureColor.a);
    vec3 base=min(textureColor.rgb*vTint*uBaseColorFactor,vec3(.85));
    vec3 orm=texture(uOrmMap,vUV).rgb;
    vec3 viewVector=uViewPos-vWorld;
    float distanceToCamera=length(viewVector);
    vec3 V=viewVector/max(distanceToCamera,.001);
    vec3 geometric=normalize(vNormal);
    if(!gl_FrontFacing)geometric=-geometric;
    vec3 N=geometric;
    if(distanceToCamera<uNormalDist && abs(vTangent.w)>.5) {
        vec3 nm=texture(uNormalMap,vUV).xyz*2.0-1.0;
        if(uNormalRG==1)nm.z=sqrt(max(1.0-dot(nm.xy,nm.xy),.001));
        vec3 T=normalize(vTangent.xyz-N*dot(N,vTangent.xyz));
        N=normalize(mat3(T,cross(N,T)*vTangent.w,N)*nm);
    }
    if(uThermal==1){
        vec3 cold=base*.08+vec3(.025,.04,.055);
        if(uTonemap==1)cold=pow(foliageTonemap(cold*1.15),vec3(.4545));
        frag=vec4(cold,1.0);return;
    }
    float rough=clamp(orm.g,uRoughnessFloor,1.0);
    vec3 lightFacing=dot(geometric,uLightDir)>=0.0?geometric:-geometric;
    float shadow=shadowCalc(vWorld,lightFacing,distanceToCamera);
    vec3 color=base*uAmbient*mix(.55,1.10,N.y*.5+.5)*orm.r;
    if(uIblOn==1)color=(base*.96*iblDiffuse(N)+iblSpecular(N,V,vec3(.04),rough))*orm.r;
    color+=pbrBrdf(base,0.0,rough,N,V,uLightDir)*uLightColor*PBR_PI*shadow;
#ifdef F_LIGHTS
    color+=localPbrLights(base,0.0,rough,N,V,vWorld);
#endif
    if(uCutout==1) {
        float transmission=pow(max(dot(-V,uLightDir),0.0),3.0)*max(dot(-N,uLightDir),0.0);
        color+=base*uLightColor*transmission*.38*shadow;
    }
    float fogDistance=distanceToCamera*uFogDensity*.60;
    float fog=clamp(1.0-exp(-fogDistance*fogDistance),0.0,.88);
    color=mix(color,uFogColor,fog);
    if(uTonemap==1)color=pow(foliageTonemap(color*1.15),vec3(.4545));
    frag=vec4(max(color,vec3(0)),1.0);
}
