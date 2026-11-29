#include "water_surface.h"
#include "basic_world.h"
#include "settings.h"
#include "material_loader.h"
#include "material_ids.h"
#include "environment_probe.h"
#include "depth_mesh.h"
#include "frame_constants.h"
#include "cascaded_shadow.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>

void logLine(const char*,...);
namespace {
struct Surface {Vec3 centre;float radius=0,depth=0;Mesh mesh;};
std::vector<Surface> surfaces;
std::array<Shader,4> shaders;
MatMaps bed;
bool active=false;int preparedTier=-1;
}

WaterOptics waterOptics(float depth,float viewCosine) {
    if(!std::isfinite(depth))depth=0;if(!std::isfinite(viewCosine))viewCosine=1;
    float cosine=clampf(viewCosine,0,1),path=clampf(depth,0,100)/std::max(cosine,.15f);
    WaterOptics result;result.fresnel=.02037f+.97963f*std::pow(1-cosine,5.f);
    result.transmittance={std::exp(-.85f*path),std::exp(-.24f*path),std::exp(-.13f*path)};return result;
}

MeshBuilder buildWaterDisk(const Vec3& centre,float radius,int sides) {
    if(!std::isfinite(centre.x)||!std::isfinite(centre.y)||!std::isfinite(centre.z)||
       !std::isfinite(radius)||radius<=0||radius>512||sides<8||sides>512)throw std::invalid_argument("Invalid water disk");
    MeshBuilder result;result.vertices.push_back({centre,{0,1,0},{.5f,.5f},{1,1,1}});
    for(int side=0;side<sides;side++) {
        float a=side*2*PI/sides,x=std::cos(a),z=std::sin(a);
        result.vertices.push_back({centre+Vec3(x*radius,0,z*radius),{0,1,0},{x*.5f+.5f,z*.5f+.5f},{1,1,1}});
        result.indices.insert(result.indices.end(),{0u,unsigned((side+1)%sides+1),unsigned(side+1)});
    }
    return result;
}

void waterSurfaceSetQuality(int quality) {
    if(!active||!glGenVertexArrays)return;
    quality=clampInt(quality,0,3);
    try {
        if(graphicsVeryLow()) {
            if(!basicWorldPrepare())throw std::runtime_error("Basic water material unavailable");
            bed.destroy();preparedTier=0;return;
        }
        if(!shaders[quality].prog) {
            std::string vertex=loadGraphicsShader("shaders/water.vert.glsl"),fragment=loadGraphicsShader("shaders/water.frag.glsl"),error;
            fragment.insert(fragment.find('\n')+1,"#define F_LIGHTS\n#define WATER_TIER "+std::to_string(quality)+"\n");
            Shader next;if(!next.compile(vertex.c_str(),fragment.c_str(),error)){next.destroy();throw std::runtime_error(error);}
            shaders[quality]=std::move(next);
        }
        if((preparedTier!=quality||!bed.albedo.id)&&!loadScannedMaterial(MAT_DRY_SOIL,quality,bed))throw std::runtime_error("Water bed material unavailable");
        preparedTier=quality;
    } catch(const std::exception& error) {
        if(preparedTier>=0&&shaders[preparedTier].prog&&bed.albedo.id) {
            logLine("[water-surface] retaining valid previous resources after quality reload failure: %s",error.what());return;
        }
        active=false;logLine("[water-surface] native geometry fallback: %s",error.what());
    }
}

void waterSurfaceBeginMap(int map,int quality) {
    for(auto& surface:surfaces)surface.mesh.destroy();surfaces.clear();
    static const bool disabled=getenv("MW4_NOWATER")||getenv("MW4_OLDWATER")||getenv("MW4_OLDMATERIALS")||getenv("MW4_OLDPBR")||getenv("MW4_NOPBR")||getenv("MW4_MATERIALCHECK")||getenv("MW4_TREECHECK");
    active=map==2&&!disabled;
    if(!active){waterSurfaceRelease();return;}
    waterSurfaceSetQuality(quality);
}

bool waterSurfaceUseReplacement(){return active;}

void waterSurfaceAddDisk(const Vec3& centre,float radius,float visualDepth) {
    if(!active)return;
    if(surfaces.size()>=64||!std::isfinite(visualDepth)||visualDepth<=0||visualDepth>100)throw std::invalid_argument("Invalid water surface depth/count");
    auto source=buildWaterDisk(centre,radius);
    Surface surface;surface.centre=centre;surface.radius=radius;surface.depth=visualDepth;
    if(glGenVertexArrays){DepthMeshCapture capture;surface.mesh=source.build();}
    surfaces.push_back(std::move(surface));
    logLine("[water-surface] disk %.2f %.3f %.2f radius %.2f, visual basin %.2fm; native traversal/ballistics retained",centre.x,centre.y,centre.z,radius,visualDepth);
}

void waterSurfaceDrawDepth(const VegetationFrame& frame,Shader& depth) {
    if(!active||surfaces.empty())return;
    depth.use();depth.setMat4("uVP",frame.vp);depth.setMat4("uModel",Mat4());
    for(const auto& surface:surfaces)drawMeshDepth(surface.mesh);
}

void waterSurfaceDraw(const VegetationFrame& frame) {
    if(!active||surfaces.empty()||preparedTier<0)return;
    if(graphicsVeryLow()) {
        glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);
        if(basicWorldBegin(frame)) {
            basicWorldMaterial({.13f,.40f,.43f});
            for(const auto& surface:surfaces)surface.mesh.draw();
        }
        glEnable(GL_CULL_FACE);return;
    }
    int tier=clampInt(frame.quality,0,3);Shader& shader=shaders[shaders[tier].prog?tier:preparedTier];
    shader.use();shader.setMat4("uVP",frame.vp);shader.setMat4("uModel",Mat4());
    bool sharedFrame=frameConstantsBound(shader.prog);
    if(!sharedFrame){
        shader.set3f("uViewPos",frame.camera);shader.set3f("uLightDir",normalize(frame.lightDir));shader.set3f("uLightColor",frame.lightColor);
        shader.set3f("uAmbient",frame.ambient);shader.set3f("uFogColor",frame.fogColor);shader.set1f("uFogDensity",frame.fogDensity);
        shader.set1i("uThermal",frame.thermal?1:0);shader.set1i("uTonemap",frame.tonemap?1:0);shader.set1f("uTime",frame.time);
    }
    shader.set3f("uWind",getenv("MW4_NOWIND")?Vec3():frame.wind);
    if(!sharedFrame){
        shader.setMat4("uShadowVP",frame.shadowVP);shader.set1i("uShadowOn",frame.sun&&frame.shadowTexture?1:0);
        shader.set1f("uShadowTexel",1.f/std::max(frame.shadowSize,1));shader.set1f("uShadowSpan",frame.shadowSpan);
        shader.set1f("uShadowFit",frame.shadowFit);shader.set1i("uShadowTaps",frame.shadowTaps);
    }
    shader.set2f("uShadowLod",28,55);
    cascadedShadowUniforms(shader,frame.cascades);
    shader.set1i("uShadowMap",1);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,frame.shadowTexture);
    bindEnvironmentProbe(shader,frame.ambient);shader.set1i("uTex",0);shader.set1f("uBedRepeat",materialDesc(MAT_DRY_SOIL).repeatMeters);
    if(!sharedFrame){
        int count=frame.pointPositions&&frame.pointColors?clampInt(frame.pointCount,0,12):0;shader.set1i("uPointCount",count);
        if(count){glUniform4fv(shader.u("uPointPos"),count,frame.pointPositions);glUniform3fv(shader.u("uPointColor"),count,frame.pointColors);}
        shader.set3f("uSpotPos",frame.spotPosition);shader.set3f("uSpotDir",frame.spotDirection);shader.set1f("uSpotI",frame.spotIntensity);shader.set1f("uSpotRange",frame.spotRange);
    }
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,bed.albedo.id);
    glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glDisable(GL_BLEND);
    for(const auto& surface:surfaces) {
        shader.set3f("uCentre",surface.centre);shader.set1f("uRadius",surface.radius);shader.set1f("uDepth",surface.depth);surface.mesh.draw();
    }
}

void waterSurfaceRelease() {
    for(auto& surface:surfaces)surface.mesh.destroy();surfaces.clear();
    for(auto& shader:shaders)shader.destroy();bed.destroy();active=false;preparedTier=-1;
}
