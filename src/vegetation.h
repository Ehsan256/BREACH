#pragma once
#include "render.h"
#include "cascaded_shadow_math.h"

enum VegetationKind {VEG_SHRUB,VEG_DRY_SHRUB,VEG_GRASS,VEG_TALL_GRASS,VEG_DRY_GRASS,VEG_PALM,VEG_ROCK,VEG_CLIFF,VEG_CACTUS,VEG_TREE,VEG_DEAD_TREE,VEG_BROADLEAF};
struct VegetationFrame {
    Mat4 vp,shadowVP;
    CascadedShadowFrame cascades;
    int shadowCascade=-1;
    Vec3 camera,lightDir,lightColor,ambient,fogColor,wind={.92f,0,.35f};
    float time=0,fogDensity=0,shadowSpan=116,shadowFit=0;
    int quality=1,shadowSize=1024,shadowTaps=4;
    GLuint shadowTexture=0;
    bool sun=true,tonemap=false,thermal=false;
    const float* pointPositions=nullptr;
    const float* pointColors=nullptr;
    int pointCount=0;
    Vec3 spotPosition,spotDirection;
    float spotIntensity=0,spotRange=0;
};
void vegetationBeginMap(bool desert,bool port=false);
bool vegetationUseInstances();
void vegetationAdd(VegetationKind kind,const Vec3& base,float size,unsigned seed);
void vegetationAddPalm(const Vec3& base,float height,float lean,float yaw,unsigned seed);
bool vegetationUseRocks();
bool vegetationUseCacti();
void vegetationAddCactus(const Vec3& base,float height);
void vegetationAddRock(const Vec3& pivot,const Vec3& fullSize,float yaw,const Vec3& tint,unsigned seed,bool cliff=false);
std::vector<AABB> vegetationRockContacts();
void vegetationPhysicsProxy(const MeshBuilder& proxy);
bool vegetationPrepare(int quality);
void vegetationDraw(const VegetationFrame& frame,Shader& fallback);
void vegetationDrawShadow(const VegetationFrame& frame,Shader& fallback);
void vegetationRelease();
size_t vegetationCount();
