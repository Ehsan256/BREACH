#version 330 core
#include "screen_ao.glsl"
#define F_ARRAY_MATERIALS
#ifndef TERRAIN_TIER
#define TERRAIN_TIER 1
#endif
in vec3 vWorld,vNormal;
in vec4 vWeights;
#include "frame_constants.glsl"
out vec4 frag;
uniform sampler2DArray uColorLayers,uNormalLayers,uOrmLayers;
uniform vec4 uRepeat;
uniform int uNormalMask,uFullTerrainBlend;
uniform float uNormalDist;
uniform sampler2D uContactAO;
uniform int uContactOn;
uniform sampler2DShadow uShadowMap;
uniform vec2 uShadowLod;
#include "surface_sampling.glsl"
#include "foliage_brdf.glsl"
#include "ibl.glsl"
float ign(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
#include "foliage_shadow_filter.glsl"
SurfaceData materialSample(int layer,vec3 ng,bool tri,bool normalOn,vec3 worldDx,vec3 worldDy) {
    bool rg=(uNormalMask&(1<<layer))!=0;
    return surfaceSample(uColorLayers,uNormalLayers,uOrmLayers,ng,uRepeat[layer],rg,tri,normalOn,layer,worldDx,worldDy);
}
vec3 terrainTonemap(vec3 c){return clamp((c*(2.51*c+.03))/(c*(2.43*c+.59)+.14),0.0,1.0);}
void main() {
    vec3 worldDx=dFdx(vWorld),worldDy=dFdy(vWorld);
    vec3 ng=normalize(vNormal),viewVector=uViewPos-vWorld;
#ifdef F_TERRAIN_FLAT
    ng=vec3(0,1,0);
#endif
    float camDist=length(viewVector);vec3 V=viewVector/max(camDist,.001);
    vec4 weights=max(vWeights,vec4(0));weights/=max(dot(weights,vec4(1)),.001);
    bool tri=TERRAIN_TIER>0&&ng.y<.98,normalOn=camDist<uNormalDist;
#ifdef F_TERRAIN_FLAT
    tri=false;
#endif
    // MEDIUM/HIGH sample their two strongest splat layers. ULTRA adds remaining
    // layers when they contribute; LOW samples one and keeps mips/shadow fading.
    int first=0;float strongest=weights.x;
    for(int i=1;i<4;i++)if(weights[i]>strongest){first=i;strongest=weights[i];}
    SurfaceData a=materialSample(first,ng,tri,normalOn,worldDx,worldDy),mixed=a;
    if(TERRAIN_TIER>0) {
        vec3 color=vec3(0),n=vec3(0),orm=vec3(0);float total=0;
        int second=first==0?1:0;float secondWeight=weights[second];
        for(int i=0;i<4;i++)if(i!=first&&weights[i]>secondWeight){second=i;secondWeight=weights[i];}
        // AO lies in [0,1]. If even its largest possible height cannot
        // enter the 0.20 blend band, the second layer has exactly zero weight.
        // Explicit gradients above keep sampling valid across this varying branch.
        if(uFullTerrainBlend==1||TERRAIN_TIER>=3||secondWeight+.38>weights[first]+a.orm.r*.18) {
        SurfaceData b=materialSample(second,ng,tri,normalOn,worldDx,worldDy);
        // AO is the available scanned height proxy: expose high portions across
        // transitions instead of uniformly interpolating through their cavities.
        float ha=weights[first]+a.orm.r*.18,hb=weights[second]+b.orm.r*.18,top=max(ha,hb)-.20;
        float wa=max(ha-top,0.0),wb=max(hb-top,0.0);
        color=a.color*wa+b.color*wb;n=a.normal*wa+b.normal*wb;orm=a.orm*wa+b.orm*wb;total=wa+wb;
        if(TERRAIN_TIER>=3&&!tri)for(int i=0;i<4;i++)if(i!=first&&i!=second&&weights[i]>.035) {
            SurfaceData other=materialSample(i,ng,false,normalOn,worldDx,worldDy);float w=weights[i]*.35;
            color+=other.color*w;n+=other.normal*w;orm+=other.orm*w;total+=w;
        }
        mixed.color=color/max(total,.001);mixed.normal=normalize(n);mixed.orm=orm/max(total,.001);
        }
    }
    vec3 base=mixed.color,N=mixed.normal;float rough=clamp(mixed.orm.g,.55,1.0),metal=clamp(mixed.orm.b,0.0,1.0);
    if(uThermal==1) {
        vec3 cold=base*.08+vec3(.025,.04,.055);
        frag=vec4(uTonemap==1?pow(terrainTonemap(cold*1.15),vec3(.4545)):cold,1);return;
    }
    vec3 f0=mix(vec3(.04),base,metal),F=pbrFresnel(f0,max(dot(N,V),0.0));
    vec3 ambient=uAmbient*mix(.55,1.10,N.y*.5+.5);
    float contactAO=uContactOn==1?texture(uContactAO,(vWorld.xz+40.0)/80.0).r:1.0;
    float ao=mixed.orm.r*screenCombineBakedAO(contactAO,screenAmbientOcclusion());
    vec3 color=(base*(1.0-metal)*(1.0-F)*ambient+ambient*F*(1.0-rough*.65))*ao;
    if(uIblOn==1)color=(base*(1.0-metal)*(1.0-F)*iblDiffuse(N)+iblSpecular(N,V,f0,rough))*ao;
    float shadow=shadowCalc(vWorld,ng,camDist);
    color+=pbrBrdf(base,metal,rough,N,V,uLightDir)*uLightColor*PBR_PI*shadow*smoothstep(0.0,.12,dot(ng,uLightDir));
#ifdef F_LIGHTS
    for(int i=0;i<uPointCount;i++) {
        vec3 delta=uPointPos[i].xyz-vWorld;float distanceToLight=length(delta);
        float attenuation=clamp(1.0-distanceToLight/uPointPos[i].w,0.0,1.0);
#ifdef F_FRAME_UBO
        vec3 lightColor=framePointColors[i].xyz;
#else
        vec3 lightColor=uPointColor[i];
#endif
        color+=pbrBrdf(base,metal,rough,N,V,delta/max(distanceToLight,.001))*lightColor*(PBR_PI*1.5*attenuation*attenuation);
    }
    if(uSpotI>0.0) {
        vec3 delta=uSpotPos-vWorld;float distanceToLight=length(delta);vec3 L=delta/max(distanceToLight,.001);
        float cd=dot(-L,uSpotDir);
        float cone=uSpotRange>0.0 ? smoothstep(uSpotRange<6.0?.88:.966,uSpotRange<6.0?.96:.994,cd) : smoothstep(.84,.955,cd);
        float attenuation=clamp(1.6-distanceToLight/28.0,0.0,1.0)/(1.0+.045*distanceToLight*distanceToLight);
        if(uSpotRange>0.0) attenuation *= 1.0-smoothstep(uSpotRange*.68,uSpotRange,distanceToLight);
        color+=pbrBrdf(base,metal,rough,N,V,L)*vec3(1,.93,.78)*(PBR_PI*4.2*cone*attenuation*uSpotI);
    }
#endif
    float fd=camDist*uFogDensity*.60,scatter=pow(max(dot(-V,uLightDir),0.0),5.0);
    color=mix(color,uFogColor+uLightColor*.10*scatter,clamp(1.0-exp(-fd*fd),0.0,.96));
    if(uTonemap==1)color=pow(terrainTonemap(color*1.15),vec3(.4545));
    frag=vec4(max(color,vec3(0)),1.0);
}
