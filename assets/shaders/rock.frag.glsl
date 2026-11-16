#version 330 core
in vec3 vWorld,vNormal,vTint;
in vec2 vUV;
in vec4 vTangent;
flat in vec4 vParams;
flat in float vSeed;
uniform sampler2D uTex,uNormalMap,uOrmMap,uDustColor,uDustNormal,uDustOrm;
uniform sampler2DShadow uShadowMap;
uniform int uCutout,uNormalRG,uDustNormalRG,uTonemap,uThermal,uSurfaceTier;
uniform vec3 uViewPos,uLightDir,uLightColor,uAmbient,uFogColor,uBaseColorFactor;
uniform float uFogDensity,uNormalDist,uRepeatMeters,uDustRepeatMeters;
uniform int uShadowOn,uShadowTaps;
uniform float uShadowTexel,uShadowSpan,uShadowFit;
uniform vec2 uShadowLod;
uniform mat4 uShadowVP;
out vec4 frag;
#include "foliage_alpha.glsl"
#include "surface_sampling.glsl"
#include "foliage_brdf.glsl"
#include "ibl.glsl"
#include "local_lights.glsl"
float ign(vec2 p){return foliageNoise(p);}
#include "foliage_shadow_filter.glsl"
vec3 rockTonemap(vec3 c){return clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.0,1.0);}
void main() {
    foliageCoverage(1.0);
    vec3 ng=normalize(vNormal),viewVector=uViewPos-vWorld;float distanceToCamera=length(viewVector);
    vec3 V=viewVector/max(distanceToCamera,.001);bool normalOn=distanceToCamera<uNormalDist;
    SurfaceData surface=surfaceSample(uTex,uNormalMap,uOrmMap,ng,uRepeatMeters,uNormalRG==1,uSurfaceTier>0,normalOn,0);
    float dust=smoothstep(.42,.91,ng.y)*(.12+.12*sin(dot(vWorld,vec3(.8,.13,.6))));
    if(uSurfaceTier>=2) {
        SurfaceData sand=surfaceSample(uDustColor,uDustNormal,uDustOrm,ng,uDustRepeatMeters,uDustNormalRG==1,false,normalOn,0);
        surface.color=mix(surface.color,sand.color,dust);surface.orm=mix(surface.orm,sand.orm,dust);
        surface.normal=normalize(mix(surface.normal,sand.normal,dust));
    } else {
        vec2 uv=vec2(vWorld.x,-vWorld.z)/uDustRepeatMeters;
        surface.color=mix(surface.color,texture(uDustColor,uv).rgb,dust);surface.orm.g=mix(surface.orm.g,.95,dust);
    }
    vec3 base=surface.color*vTint*uBaseColorFactor,N=surface.normal;
    if(uThermal==1) {
        vec3 cold=base*.08+vec3(.025,.04,.055);
        frag=vec4(uTonemap==1?pow(rockTonemap(cold*1.15),vec3(.4545)):cold,1);return;
    }
    float rough=clamp(surface.orm.g,.65,1.0),metal=clamp(surface.orm.b,0.0,1.0);
    vec3 f0=mix(vec3(.04),base,metal),F=pbrFresnel(f0,max(dot(N,V),0.0));
    vec3 ambient=uAmbient*mix(.55,1.10,N.y*.5+.5);
    vec3 color=(base*(1.0-metal)*(1.0-F)*ambient+ambient*F*(1.0-rough*.65))*surface.orm.r;
    if(uIblOn==1)color=(base*(1.0-metal)*(1.0-F)*iblDiffuse(N)+iblSpecular(N,V,f0,rough))*surface.orm.r;
    color+=pbrBrdf(base,metal,rough,N,V,uLightDir)*uLightColor*PBR_PI*shadowCalc(vWorld,ng,distanceToCamera)*smoothstep(0.0,.12,dot(ng,uLightDir));
#ifdef F_LIGHTS
    color+=localPbrLights(base,metal,rough,N,V,vWorld);
#endif
    float fd=distanceToCamera*uFogDensity*.60,scatter=pow(max(dot(-V,uLightDir),0.0),5.0);
    color=mix(color,uFogColor+uLightColor*.10*scatter,clamp(1.0-exp(-fd*fd),0.0,.88));
    if(uTonemap==1)color=pow(rockTonemap(color*1.15),vec3(.4545));
    frag=vec4(max(color,vec3(0)),1.0);
}
