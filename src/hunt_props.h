#pragma once
#include "hunt_maps.h"
#include "render.h"

struct HuntWorld;
std::vector<int> huntPropKinds(int map);
bool huntPropValid(int map,int kind);
const char* huntPropName(int kind);
float huntPropHeight(int kind);
AABB huntPropBounds(int kind,const Vec3& pos,float yaw);
const MeshBuilder& huntPropGeometry(int kind); // CPU geometry shared by fixtures, players and validation.
bool huntPlayerDisguised(const HuntState& state,int id);
Mesh& huntFixtureMesh(int kind);
void huntDrawGeneratorLight(Shader& shader,const Mat4& pose,bool powered);
void huntDrawProp(Shader& shader,const HuntPlayer& player,const Vec3& renderedPos,float clock,bool shadow=false);
void huntDrawFixtureShadows(Shader& shader,int map,const HuntWorld& world);
