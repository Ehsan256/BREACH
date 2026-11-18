#include "weather_dust.h"
#include "instance_batch.h"
#include "material_loader.h"
#include "mapdef.h"
#include "weather_dust_vertex_embedded.h"
#include "weather_dust_fragment_embedded.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

void logLine(const char*,...);
namespace {
Shader dustShader;Mesh dustQuad;InstanceBatch dustBatch;
bool tried=false,ready=false;
Vec3 direction(int map) {
    if(!std::strcmp(mapDef(map).key,"desert"))return normalize(Vec3(.92f,0,.35f));
    float angle=.35f+map*.37f;return {std::cos(angle),0,std::sin(angle)};
}
bool noWind(){static const bool value=getenv("MW4_NOWIND")!=nullptr;return value;}
float positiveWrap(double value) {double r=std::fmod(value,16.);return float(r<0?r+16:r);}
float edgeFade(float value){return clampf(std::min(value,16-value),0,1);}
}

Vec3 weatherWind(int mapIdx,float time) {
    if(noWind()||!std::isfinite(time))return {};
    float speed=.90f+.12f*std::sin(time*.17f+.4f)+.06f*std::sin(time*.53f+1.1f);
    return direction(mapIdx)*speed;
}
Vec3 weatherWindTravel(int mapIdx,float time) {
    if(noWind()||!std::isfinite(time))return {};
    double t=time;
    double travel=.90*t-(.12/.17)*(std::cos(t*.17+.4)-std::cos(.4))-(.06/.53)*(std::cos(t*.53+1.1)-std::cos(1.1));
    return direction(mapIdx)*float(travel);
}

std::vector<WeatherMote> weatherDustMotes(int mapIdx,int quality,float time,const Vec3& camera,float amount) {
    std::vector<WeatherMote> result;
    if(quality<=0||amount<=0||!std::isfinite(amount)||!std::isfinite(time)||!std::isfinite(camera.x)||!std::isfinite(camera.y)||!std::isfinite(camera.z)||
        std::fabs(camera.x)>1000000||std::fabs(camera.z)>1000000)return result;
    quality=clampInt(quality,0,3);static const int density[]={0,12,22,36};
    int cx=int(std::floor(camera.x/16)),cz=int(std::floor(camera.z/16));Vec3 travel=weatherWindTravel(mapIdx,time);
    for(int z=cz-1;z<=cz+1;z++)for(int x=cx-1;x<=cx+1;x++)for(int i=0;i<density[quality];i++) {
        unsigned seed=hashU(unsigned(x)*0x8da6b343u^unsigned(z)*0xd8163841u^unsigned(i)*0xcb1ab31fu);
        float px=positiveWrap(hashf(seed)*16+double(travel.x)*1.5),pz=positiveWrap(hashf(seed+1)*16+double(travel.z)*1.5);
        WeatherMote mote;mote.position={x*16+px,.35f+hashf(seed+2)*7+.20f*std::sin(time*.31f+hashf(seed+3)*2*PI),z*16+pz};
        float distance=length(mote.position-camera);
        // The 14 m visible radius is smaller than a cell, so adding/removing a
        // distant cell while walking cannot pop a visible particle into view.
        if(distance<.6f||distance>14)continue;
        float nearFade=clampf((distance-.6f)/1.8f,0,1),farFade=1-smoothstepf(10,14,distance);
        mote.radius=.009f+.018f*hashf(seed+4);
        mote.opacity=clampf(amount,0,1)*(.05f+.09f*hashf(seed+5))*nearFade*farFade*edgeFade(px)*edgeFade(pz);
        if(mote.opacity>.002f)result.push_back(mote);
    }
    return result;
}

bool weatherDustPrepare() {
    static const bool disabled=getenv("MW4_OLDWEATHER")||getenv("MW4_NOINSTANCING");
    if(disabled||!glGenVertexArrays||!glDrawElementsInstanced||!glVertexAttribDivisor)return false;
    if(tried)return ready;
    tried=true;
    try {
        std::string vs=graphicsAssetPath("shaders/weather_dust.vert.glsl").empty()?WORLD_DUST_VS:loadGraphicsShader("shaders/weather_dust.vert.glsl");
        std::string fs=graphicsAssetPath("shaders/weather_dust.frag.glsl").empty()?WORLD_DUST_FS:loadGraphicsShader("shaders/weather_dust.frag.glsl"),error;
        if(!dustShader.compile(vs.c_str(),fs.c_str(),error)){logLine("[weather] dust shader fallback: %s",error.c_str());return false;}
        MeshBuilder quad;quad.addQuad({-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0},{0,0,1},{0,0},{1,0},{1,1},{0,1},{1,1,1});dustQuad=quad.build();
        ready=dustQuad.vao!=0;logLine("[weather] Desert world-space dust %s; shared gusts, depth occlusion and bounded tier density",ready?"ready":"unavailable");
    } catch(const std::exception& error){logLine("[weather] dust source fallback: %s",error.what());}
    return ready;
}

bool weatherDustDraw(int mapIdx,int quality,float time,float amount,const Vec3& tint,const WeatherView& view) {
    if(!weatherDustPrepare())return false;
    auto motes=weatherDustMotes(mapIdx,quality,time,view.camera,amount);std::vector<InstanceData> instances;
    for(const auto& mote:motes) {
        Vec3 r(mote.radius);
        if(!instanceBoundsVisible(view.vp,mote.position-r,mote.position+r))continue;
        InstanceData data;data.model=Mat4::zero();
        for(int axis=0;axis<3;axis++){data.model.m[axis]=(&view.right.x)[axis]*mote.radius;data.model.m[4+axis]=(&view.up.x)[axis]*mote.radius;}
        data.model.m[10]=mote.radius;data.model.m[12]=mote.position.x;data.model.m[13]=mote.position.y;data.model.m[14]=mote.position.z;data.model.m[15]=1;
        data.params={mote.opacity,0,0,0};instances.push_back(data);
    }
    if(instances.empty())return true;
    dustShader.use();dustShader.setMat4("uVP",view.vp);dustShader.set3f("uTint",tint);dustShader.set1i("uTonemap",view.tonemap?1:0);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    dustBatch.upload(instances);dustBatch.draw(dustQuad,dustShader);
    glDepthMask(GL_TRUE);glEnable(GL_CULL_FACE);glActiveTexture(GL_TEXTURE0);glBindVertexArray(0);
    return true;
}

void weatherDustRelease() {
    dustBatch.destroy();dustQuad.destroy();dustShader.destroy();tried=ready=false;
}
