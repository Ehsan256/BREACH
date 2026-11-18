#pragma once
#include "render.h"
#include <vector>

// Generated heightmaps use metres, +Y up. The Desert compound remains exactly
// flat; relief starts outside its existing walls and navigation bounds.
struct TerrainDefinition {
    unsigned seed=0xDE5E27u;
    int resolution=385;
    float spacing=1,flatHalfExtent=36;
};
struct TerrainHeightfield {
    int resolution=0;
    float spacing=1;
    float flatHalfExtent=-1;
    Vec2 origin;
    std::vector<float> heights;
    bool valid() const;
    float heightAt(float x,float z) const;
    Vec3 normalAt(float x,float z) const;
};
struct TerrainPatchData {
    MeshBuilder mesh;
    Vec3 low,high;
};
TerrainHeightfield generateTerrainHeightfield(const TerrainDefinition& definition);
Vec4 terrainLayerWeights(const TerrainHeightfield& field,float x,float z);
float terrainGroundCover(float x,float z);
TerrainPatchData buildTerrainPatch(const TerrainHeightfield& field,int patchX,int patchZ,int step,int patchCells=32,float skirt=2);
bool rayTerrainHeightfield(const TerrainHeightfield& field,const Vec3& origin,const Vec3& direction,float maxT,float& distance,Vec3& normal,float surfaceOffset=0);
bool terrainEnabledForMap(int map);
void terrainSetRuntimeFallback(bool failed);
const TerrainHeightfield& desertTerrainHeightfield();
float terrainHeightForMap(int map,float x,float z);
float terrainSupportHeight(int map,float x,float z,float radius);
bool terrainWalkBlocked(int map,float x,float z,float feetY,float radius,float stepHeight);
float terrainContactOcclusion(const Vec3& position,const std::vector<AABB>& occluders);
bool terrainRayForMap(int map,const Vec3& origin,const Vec3& direction,float maxT,float& distance,Vec3& normal,float surfaceOffset=0);
