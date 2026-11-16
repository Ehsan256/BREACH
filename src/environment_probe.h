#pragma once
#include "math.h"
#include <array>
#include <vector>

struct Shader;
using EnvironmentSH=std::array<Vec3,9>;
struct EnvironmentProbeFrame {
    EnvironmentSH coefficients{};
    float gain=0,maxLod=0;
    bool available=false,specular=false;
};
EnvironmentProbeFrame environmentProbeFrame(const Vec3& ambient);
struct EnvironmentCube {
    int size=0;
    std::array<std::vector<Vec3>,6> faces;
};
Vec3 environmentDirection(int face,float u,float v);
Vec3 environmentSample(const EnvironmentCube& cube,const Vec3& direction);
EnvironmentSH environmentProject(const EnvironmentCube& cube);
Vec3 environmentDiffuse(const EnvironmentSH& sh,const Vec3& normal);
EnvironmentCube environmentPrefilter(const EnvironmentCube& cube,int size,float roughness,int samples=64);
void prepareEnvironmentProbe(int map,int quality,Shader& sky,const Vec3& sun,float night,const Vec3& ambient);
void bindEnvironmentProbe(Shader& shader,const Vec3& ambient,int textureUnit=4);
void releaseEnvironmentProbe();
