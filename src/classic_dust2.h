#pragma once
#include "render.h"
#include <vector>

// Only active while the classic map is loaded. Uses its original compiled
// collision hulls; other maps retain the existing AABB/ramp architecture.
bool dust2Active();
bool dust2Load(Mesh* meshes);
void dust2Clear();
Texture dust2Atlas(int page);
Texture dust2Sky();
Texture dust2Radar();
bool dust2Ray(const Vec3& origin,const Vec3& direction,float limit,float& distance,Vec3& normal);
bool dust2Blocked(float x,float z,float feet,float height,float step);
float dust2Ground(float x,float z,float feet,float step);
float dust2Ceiling(float x,float z,float feet);
void dust2Move(Vec3& pos,const Vec3& delta,float height,float step);
void dust2Floors(float x,float z,std::vector<float>& heights);
Vec3 dust2Point(float x,float y,float z); // original GoldSource coordinates
int dust2NodeCount();
