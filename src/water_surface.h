#pragma once
#include "vegetation.h"

struct WaterOptics {float fresnel=0;Vec3 transmittance={1,1,1};};
WaterOptics waterOptics(float depth,float viewCosine);
MeshBuilder buildWaterDisk(const Vec3& centre,float radius,int sides=80);
void waterSurfaceBeginMap(int map,int quality);
void waterSurfaceSetQuality(int quality);
bool waterSurfaceUseReplacement();
void waterSurfaceAddDisk(const Vec3& centre,float radius,float visualDepth);
void waterSurfaceDrawDepth(const VegetationFrame& frame,Shader& depth);
void waterSurfaceDraw(const VegetationFrame& frame);
void waterSurfaceRelease();
