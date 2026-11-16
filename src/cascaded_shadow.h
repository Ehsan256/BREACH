#pragma once
#include "cascaded_shadow_math.h"
struct Shader;
// A failed allocation/fit selects the existing single-map path for the frame.
unsigned cascadedShadowPrepare(int map,int quality,bool sun,const Vec3& camera,const Vec3& forward,const Vec3& up,
                               float tanHalfX,float tanHalfY,const Vec3& light,CascadedShadowFrame& frame);
void cascadedShadowBegin();
void cascadedShadowTile(int index);
void cascadedShadowEnd(int width,int height);
void cascadedShadowUniforms(Shader& shader,const CascadedShadowFrame& frame);
void cascadedShadowRelease();
