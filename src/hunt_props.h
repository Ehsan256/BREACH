#pragma once
#include "hunt_maps.h"
#include "render.h"

struct HuntWorld;
std::vector<int> huntPropKinds(int map);
bool huntPropValid(int map,int kind);
const char* huntPropName(int kind);
float huntPropHeight(int kind);
float huntPropRadius(int kind);   // movement footprint: half the prop's horizontal diagonal, clamped
int huntAimedPropKind(int map,const Vec3& eye,const Vec3& dir,float maxDist);   // fixture kind under the crosshair within copy range, else -1 (caller caps maxDist at the first wall)
AABB huntPropBounds(int kind,const Vec3& pos,float yaw);
const MeshBuilder& huntPropGeometry(int kind); // CPU geometry shared by fixtures, players and validation.
bool huntPlayerDisguised(const HuntState& state,int id);
Mesh& huntFixtureMesh(int kind);
void huntDrawGeneratorLight(Shader& shader,const Mat4& pose,bool powered);
void huntDrawProp(Shader& shader,const HuntPlayer& player,const Vec3& renderedPos,float clock,bool shadow=false);
void huntDrawFixtureShadows(Shader& shader,int map,const HuntWorld& world);
