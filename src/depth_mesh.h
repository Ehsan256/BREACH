#pragma once
#include "render.h"
#include "cascaded_shadow_math.h"

// Position-only streams for immutable world meshes. Animated meshes keep their
// regular vertex stream. The position bytes are identical, preserving depth invariance.
struct DepthMeshCapture {
    bool previous=false;
    DepthMeshCapture();
    ~DepthMeshCapture();
    DepthMeshCapture(const DepthMeshCapture&)=delete;
    DepthMeshCapture& operator=(const DepthMeshCapture&)=delete;
};
void depthMeshUploaded(const Mesh& mesh,const std::vector<Vertex>& vertices);
void depthMeshReleased(GLuint colorVao);
void drawMeshDepth(const Mesh& mesh);

struct ShadowDepthBatch {Vec3 low,high;std::vector<Vec3> triangles;};
std::vector<ShadowDepthBatch> buildShadowDepthBatches(const MeshBuilder* meshes,int count);
void uploadShadowDepthBatches(const MeshBuilder* meshes,int count);
bool drawShadowDepthBatches(const Mat4& vp,const CascadedShadowFrame& cascades,int cascade,const Vec3& camera,const Vec3& light);
void releaseShadowDepthBatches();
