#pragma once
#include "render.h"

enum VegetationKind {VEG_SHRUB,VEG_DRY_SHRUB,VEG_GRASS,VEG_TALL_GRASS,VEG_PALM};
struct VegetationFrame {
    Mat4 vp,shadowVP;
    Vec3 camera,lightDir,lightColor,ambient,fogColor,wind={.92f,0,.35f};
    float time=0,fogDensity=0,shadowSpan=116,shadowFit=0;
    int quality=1,shadowSize=1024,shadowTaps=4;
    GLuint shadowTexture=0;
    bool sun=true,tonemap=false,thermal=false;
};
void vegetationBeginMap(bool desert);
bool vegetationUseInstances();
void vegetationAdd(VegetationKind kind,const Vec3& base,float size,unsigned seed);
void vegetationAddPalm(const Vec3& base,float height,float lean,float yaw,unsigned seed);
void vegetationPhysicsProxy(const MeshBuilder& proxy);
bool vegetationPrepare(int quality);
void vegetationDraw(const VegetationFrame& frame,Shader& fallback);
void vegetationDrawShadow(const VegetationFrame& frame,Shader& fallback);
void vegetationRelease();
size_t vegetationCount();
