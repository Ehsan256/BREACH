#version 330 core
in vec3 vWorld;
uniform sampler2D uTex;
uniform sampler2DShadow uShadowMap;
uniform vec3 uViewPos,uLightDir,uLightColor,uAmbient,uFogColor,uWind,uCentre;
uniform float uTime,uFogDensity,uBedRepeat,uRadius,uDepth;
uniform int uTonemap,uThermal,uShadowOn,uShadowTaps;
uniform float uShadowTexel,uShadowSpan,uShadowFit;
uniform vec2 uShadowLod;
uniform mat4 uShadowVP;
out vec4 frag;
#include "foliage_brdf.glsl"
#include "ibl.glsl"
#include "local_lights.glsl"
float ign(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
#include "foliage_shadow_filter.glsl"
vec3 waterTonemap(vec3 c){return clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.0,1.0);}
void main() {
    vec3 delta=uViewPos-vWorld;float distanceToCamera=length(delta);vec3 V=delta/max(distanceToCamera,.001);
    float edge=clamp(1.0-length(vWorld.xz-uCentre.xz)/uRadius,0.0,1.0);
    float depth=uDepth*smoothstep(0.0,.65,edge);
    // Analytic derivatives of bounded travelling ripples avoid extra texture
    // bandwidth. Geometry stays at the unchanged native pond surface height.
    float windStrength=clamp(length(uWind.xz),0.0,1.6);
    float time=uTime*windStrength;
    vec2 d=vec2(.012)*cos(dot(vWorld.xz,vec2(1.7,1.2))-time*1.1)*vec2(1.7,1.2);
#if WATER_TIER > 0
    d+=.004*cos(dot(vWorld.xz,vec2(-3.1,2.2))+time*1.7)*vec2(-3.1,2.2);
#endif
#if WATER_TIER >= 2
    d+=.0015*cos(dot(vWorld.xz,vec2(6.2,4.1))-time*2.3)*vec2(6.2,4.1);
#endif
    vec3 N=normalize(vec3(-d.x,1.0,-d.y));float nv=max(dot(N,V),0.0);
    float fresnel=.02037+.97963*pow(1.0-nv,5.0);
    vec3 transmittance=exp(-vec3(.85,.24,.13)*depth/max(nv,.15));
    vec2 bedUv=vec2(vWorld.x,-vWorld.z)/uBedRepeat+N.xz*.05*depth;
    vec3 bedColor=texture(uTex,bedUv).rgb;
    float shadow=shadowCalc(vWorld,vec3(0,1,0),distanceToCamera);
    vec3 irradiance=uAmbient;
    if(uIblOn==1)irradiance=iblDiffuse(vec3(0,1,0));
    vec3 bottom=bedColor*(irradiance+uLightColor*max(uLightDir.y,0.0)*shadow);
    // Sky/IBL is the reflection fallback on every tier. Dynamic scene reflection
    // belongs to the later ULTRA SSR pass; no scene-copy full-screen pass here.
    vec3 reflection=uAmbient*1.8;
    if(uIblOn==1&&uIblSpecular==1)reflection=textureLod(uIblCube,reflect(-V,N),.08*uIblMaxLod).rgb*uIblGain;
    vec3 scatter=vec3(.035,.13,.115)*(irradiance+uLightColor*.35)*(vec3(1)-transmittance);
    vec3 color=(bottom*transmittance+scatter)*(1.0-fresnel)+reflection*fresnel;
    color+=pbrBrdf(vec3(0),0.0,.12,N,V,uLightDir)*uLightColor*PBR_PI*shadow*.51;
#ifdef F_LIGHTS
    color+=localPbrLights(vec3(0),0.0,.12,N,V,vWorld)*.51;
#endif
    if(uThermal==1)color=bedColor*.035+vec3(.018,.035,.045);
    float fogDistance=distanceToCamera*uFogDensity*.60;
    color=mix(color,uFogColor,clamp(1.0-exp(-fogDistance*fogDistance),0.0,.88));
    if(uTonemap==1)color=pow(waterTonemap(color*1.15),vec3(.4545));
    frag=vec4(max(color,vec3(0)),1);
}
