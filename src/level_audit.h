#pragma once
#include "render.h"
#include <cstddef>

struct LevelMaterialAudit {
    size_t vertices=0,triangles=0,invalid=0,degenerate=0,reversed=0,unmapped=0;
    double area=0;
};
struct LevelMeshAudit { LevelMaterialAudit material[7]; };
// Opt-in diagnostics: no per-vertex audit cost during ordinary level loads.
extern LevelMeshAudit* g_levelMeshAudit;
void auditLevelMeshes(const MeshBuilder* meshes,int count);
