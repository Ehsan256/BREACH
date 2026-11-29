#include "terrain_render.h"
#include "basic_world.h"
#include "settings.h"
#include "screen_ao.h"
#include "terrain.h"
#include "material_ids.h"
#include "material_loader.h"
#include "material_array.h"
#include "instance_batch.h"
#include "depth_mesh.h"
#include "environment_probe.h"
#include "frame_constants.h"
#include "cascaded_shadow.h"
#include "terrain_vertex_embedded.h"
#include "terrain_fragment_embedded.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <stdexcept>
#include <string>

void logLine(const char*,...);
namespace {
struct Patch {std::array<Mesh,3> mesh;Vec3 low,high;bool flat=false;};
std::vector<Patch> patches;
MaterialArray material;
std::array<std::array<std::array<Shader,2>,2>,4> shaders;
bool active=false;int preparedTier=-1;
GLuint contactTexture=0;int contactResolution=0;uint64_t contactHash=0;
const std::vector<int> layers={MAT_DESERT_SAND,MAT_GRAVEL,MAT_DRY_SOIL,MAT_SANDSTONE};

int lodFor(const Patch& patch,const TerrainFrame& frame,bool sunPass) {
    Vec3 center=(patch.low+patch.high)*.5f;
    float dx=std::max(std::fabs(center.x-frame.camera.x)-16.f,0.f),dz=std::max(std::fabs(center.z-frame.camera.z)-16.f,0.f);
    float distance=std::sqrt(dx*dx+dz*dz);
    static const float first[]={0,24,44,70},second[]={45,75,110,150};
    int quality=clampInt(frame.quality,0,3),lod=distance<first[quality]?0:distance<second[quality]?1:2;
    if(sunPass&&quality==0)lod=std::max(lod,1);
    return lod;
}
void bindFrame(Shader& shader,const TerrainFrame& frame) {
    shader.use();shader.setMat4("uVP",frame.vp);shader.setMat4("uModel",Mat4());
    bool sharedFrame=frameConstantsBound(shader.prog);
    if(!sharedFrame){
        shader.set3f("uViewPos",frame.camera);shader.set3f("uLightDir",normalize(frame.lightDir));
        shader.set3f("uLightColor",frame.lightColor);shader.set3f("uAmbient",frame.ambient);
        shader.set3f("uFogColor",frame.fogColor);shader.set1f("uFogDensity",frame.fogDensity);
        shader.set1i("uThermal",frame.thermal?1:0);shader.set1i("uTonemap",frame.tonemap?1:0);
    }
    static const float normalDistances[]={12,24,40,55};shader.set1f("uNormalDist",normalDistances[clampInt(frame.quality,0,3)]);
    static const bool noTiling=getenv("MW4_NOTILING")!=nullptr;
    shader.set1i("uAntiTile",frame.quality>0&&!noTiling?1:0);
    static const bool fullBlend=getenv("MW4_FULLTERRAINBLEND")!=nullptr;
    shader.set1i("uFullTerrainBlend",fullBlend?1:0);
    if(!sharedFrame){
        shader.setMat4("uShadowVP",frame.shadowVP);shader.set1i("uShadowOn",frame.sun&&frame.shadowTexture?1:0);
        shader.set1f("uShadowTexel",1.f/std::max(frame.shadowSize,1));shader.set1f("uShadowSpan",frame.shadowSpan);
        shader.set1f("uShadowFit",frame.shadowFit);shader.set1i("uShadowTaps",frame.shadowTaps);
    }
    shader.set2f("uShadowLod",frame.quality>=2?28.f:22.f,frame.quality>=2?55.f:45.f);
    cascadedShadowUniforms(shader,frame.cascades);
    shader.set1i("uShadowMap",1);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,frame.shadowTexture);
    bindEnvironmentProbe(shader,frame.ambient);
    screenAoBind(shader);
    shader.set1i("uContactOn",contactTexture?1:0);shader.set1i("uContactAO",6);
    glActiveTexture(GL_TEXTURE0+6);glBindTexture(GL_TEXTURE_2D,contactTexture);
    if(!sharedFrame){
        int count=frame.pointPositions&&frame.pointColors?clampInt(frame.pointCount,0,12):0;
        shader.set1i("uPointCount",count);
        if(count){glUniform4fv(shader.u("uPointPos"),count,frame.pointPositions);glUniform3fv(shader.u("uPointColor"),count,frame.pointColors);}
        shader.set3f("uSpotPos",frame.spotPosition);shader.set3f("uSpotDir",frame.spotDirection);shader.set1f("uSpotI",frame.spotIntensity);shader.set1f("uSpotRange",frame.spotRange);
    }
    shader.set1i("uColorLayers",0);shader.set1i("uNormalLayers",2);shader.set1i("uOrmLayers",3);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,material.color);
    glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D_ARRAY,material.normal);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D_ARRAY,material.orm);
    shader.set4f("uRepeat",materialDesc(layers[0]).repeatMeters,materialDesc(layers[1]).repeatMeters,materialDesc(layers[2]).repeatMeters,materialDesc(layers[3]).repeatMeters);
    shader.set1i("uNormalMask",int(material.normalMask));glActiveTexture(GL_TEXTURE0);
}
}

void terrainBeginMap(int map,int quality) {
    terrainSetRuntimeFallback(false);
    if(!terrainEnabledForMap(map)){terrainRelease();return;}
    active=true;const auto& field=desertTerrainHeightfield();
    if(!glGenVertexArrays)return;
    quality=clampInt(quality,0,3);
    try {
        if(graphicsVeryLow()) {
            if(!basicWorldPrepare())throw std::runtime_error("Basic terrain material unavailable");
            material.destroy();
        } else {
        for(int surface=0;surface<2;surface++)if(!shaders[quality][surface][0].prog||!shaders[quality][surface][1].prog) {
            std::string vertex=graphicsAssetPath("shaders/terrain.vert.glsl").empty()?TERRAIN_VS:loadGraphicsShader("shaders/terrain.vert.glsl");
            std::string fragment=graphicsAssetPath("shaders/terrain.frag.glsl").empty()?TERRAIN_FS:loadGraphicsShader("shaders/terrain.frag.glsl"),error;
            fragment.insert(fragment.find('\n')+1,"#define TERRAIN_TIER "+std::to_string(quality)+"\n");
            if(surface==0)fragment.insert(fragment.find('\n')+1,"#define F_TERRAIN_FLAT\n");
            Shader nextUnlit,nextLit;
            if(!nextUnlit.compile(vertex.c_str(),fragment.c_str(),error))throw std::runtime_error(error);
            fragment.insert(fragment.find('\n')+1,"#define F_LIGHTS\n");
            if(!nextLit.compile(vertex.c_str(),fragment.c_str(),error)){nextUnlit.destroy();nextLit.destroy();throw std::runtime_error(error);}
            shaders[quality][surface][0].destroy();shaders[quality][surface][1].destroy();
            shaders[quality][surface][0]=std::move(nextUnlit);shaders[quality][surface][1]=std::move(nextLit);
        }
        if((preparedTier!=quality||!material.color)&&!loadMaterialArray(layers,quality,material))throw std::runtime_error("Terrain material array unavailable");
        }
        if(patches.empty()) {
            DepthMeshCapture positions;
            int side=(field.resolution-1)/32;
            for(int z=0;z<side;z++)for(int x=0;x<side;x++) {
                Patch patch;
                for(int lod=0;lod<3;lod++) {
                    auto source=buildTerrainPatch(field,x,z,1<<lod);
                    if(lod==0){patch.low=source.low;patch.high=source.high;patch.flat=source.high.y==0&&source.low.y==-2;}
                    patch.mesh[lod]=source.mesh.build();
                }
                patches.push_back(std::move(patch));
            }
        }
        preparedTier=quality;
        logLine("[terrain] %dx%d heightmap, %zu 32m chunks, 3 LODs/skirts, %s, tier %d; compound flat to 36m",field.resolution,field.resolution,patches.size(),graphicsVeryLow()?"basic material":"four scanned layers",quality);
    } catch(const std::exception& error) {
        if(preparedTier>=0) {
            logLine("[terrain] retaining valid previous terrain resources after quality reload failure: %s",error.what());
            return;
        }
        terrainRelease();terrainSetRuntimeFallback(true);
        logLine("[terrain] native geometry fallback: %s",error.what());
    }
}

bool terrainUseReplacement(){return active;}

void terrainBakeContactAO(int quality,const std::vector<AABB>& occluders) {
    if(graphicsVeryLow()) {
        if(contactTexture)glDeleteTextures(1,&contactTexture);
        contactTexture=0;contactResolution=0;contactHash=0;return;
    }
    static const bool disabled=getenv("MW4_NOTERRAINAO")!=nullptr;
    if(!active||!glGenVertexArrays||disabled)return;
    std::vector<AABB> sources=occluders;auto rocks=vegetationRockContacts();sources.insert(sources.end(),rocks.begin(),rocks.end());
    static const int resolutions[]={128,256,512,512};int resolution=resolutions[clampInt(quality,0,3)];
    uint64_t hash=1469598103934665603ull;
    for(const auto& box:sources)for(float value:{box.mn.x,box.mn.y,box.mn.z,box.mx.x,box.mx.y,box.mx.z}) {
        unsigned bits=0;std::memcpy(&bits,&value,sizeof bits);hash^=bits;hash*=1099511628211ull;
    }
    if(contactTexture&&contactResolution==resolution&&contactHash==hash)return;
    std::vector<unsigned char> image(size_t(resolution)*resolution);
    for(int y=0;y<resolution;y++)for(int x=0;x<resolution;x++) {
        float wx=-40+(x+.5f)*80/resolution,wz=-40+(y+.5f)*80/resolution;
        float ao=terrainContactOcclusion({wx,desertTerrainHeightfield().heightAt(wx,wz),wz},sources);
        image[size_t(y)*resolution+x]=static_cast<unsigned char>(ao*255+.5f);
    }
    GLuint next=0;glGenTextures(1,&next);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,next);
    while(glGetError()!=GL_NO_ERROR){}
    glTexImage2D(GL_TEXTURE_2D,0,0x8229,resolution,resolution,0,GL_RED,GL_UNSIGNED_BYTE,image.data());
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&next);logLine("[terrain] contact AO allocation unavailable; retaining previous ambient policy");return;}
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,0);
    if(contactTexture)glDeleteTextures(1,&contactTexture);contactTexture=next;
    gfxTextureBytes+=image.size();contactResolution=resolution;contactHash=hash;
    logLine("[terrain] contact AO %dx%d R8, %.1f KiB, %zu static/visual occluders; indirect lighting only",resolution,resolution,image.size()/1024.,sources.size());
}

void terrainDrawDepth(const TerrainFrame& frame,Shader& depthShader,bool sunPass) {
    if(!active||patches.empty())return;
    depthShader.use();depthShader.setMat4("uVP",sunPass?frame.shadowVP:frame.vp);depthShader.setMat4("uModel",Mat4());
    for(const auto& patch:patches)if(instanceBoundsVisible(sunPass?frame.shadowVP:frame.vp,patch.low,patch.high)&&
        (!sunPass||cascadedShadowCasterVisible(frame.cascades,frame.shadowCascade,frame.camera,frame.lightDir,patch.low,patch.high,-2.f)))
        drawMeshDepth(patch.mesh[lodFor(patch,frame,sunPass)]);
}

void terrainDraw(const TerrainFrame& frame) {
    if(!active||patches.empty())return;
    if(graphicsVeryLow()) {
        glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);
        if(!basicWorldBegin(frame))return;
        basicWorldMaterial({1.f,.87f,.66f},MAT_GROUND,2.f);
        for(const auto& patch:patches)if(instanceBoundsVisible(frame.vp,patch.low,patch.high))patch.mesh[lodFor(patch,frame,false)].draw();
        return;
    }
    int tier=clampInt(frame.quality,0,3),lit=(frame.pointCount>0||frame.spotIntensity>.001f)?1:0;
    glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);
    for(int surface=0;surface<2;surface++) {
        int programTier=shaders[tier][surface][lit].prog?tier:preparedTier;
        Shader& shader=shaders[programTier][surface][lit];bindFrame(shader,frame);
        for(const auto& patch:patches)if(patch.flat==(surface==0)&&instanceBoundsVisible(frame.vp,patch.low,patch.high))
            patch.mesh[lodFor(patch,frame,false)].draw();
    }
    // Restore the common active unit; arrays coexist with the scene's 2D maps.
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,frame.shadowTexture);glActiveTexture(GL_TEXTURE0);
}

void terrainRelease() {
    for(auto& patch:patches)for(auto& mesh:patch.mesh)mesh.destroy();patches.clear();
    material.destroy();for(auto& tier:shaders)for(auto& surface:tier)for(auto& shader:surface)shader.destroy();active=false;preparedTier=-1;
    if(contactTexture)glDeleteTextures(1,&contactTexture);contactTexture=0;contactResolution=0;contactHash=0;
}
