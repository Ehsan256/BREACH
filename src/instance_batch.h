#pragma once
#include "render.h"

struct InstanceData {
    Mat4 model;
    Vec4 tintSeed={1,1,1,0};
    Vec4 params={1,0,0,0}; // coverage, transition side, wind strength, reserved
};
static_assert(sizeof(InstanceData)==96,"Instance attribute stride");

// Common static-mesh instancing for plants, rocks and decorative props.
// Shader contract: locations 8..11 matrix, 12 tint/seed, 13 parameters.
struct InstanceBatch {
    GLuint buffer=0;
    size_t capacity=0;
    std::vector<InstanceData> instances;
    void upload(const std::vector<InstanceData>& data);
    void draw(const Mesh& mesh,Shader& shader) const;
    void destroy();
};
bool instanceBoundsVisible(const Mat4& viewProjection,const Vec3& low,const Vec3& high);
