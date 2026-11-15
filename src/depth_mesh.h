#pragma once
#include "render.h"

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
