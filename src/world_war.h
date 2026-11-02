#pragma once
#include "weapon_roster.h"
class Game;
struct MapDef;
struct MeshBuilder;
struct EnemyLook;
// Model-space sight line and camera distance are shared by the mesh and ADS pose.
struct WorldWarSight { float height, rearZ, frontZ, eyeRelief; bool aperture; };
WorldWarSight worldWarSight(int weapon);
int worldWarMapId();
void worldWarDefine(MapDef&);
void buildWorldWarWeapon(int weapon, MeshBuilder* b);
void buildWorldWarMagazine(MeshBuilder& b, int weapon);
void buildWorldWarAction(MeshBuilder& b, int weapon);
void buildWorldWarBody(MeshBuilder* b, int part);
void buildWorldWarHead(MeshBuilder* b, int team);
void worldWarLook(EnemyLook& look, int team);
int runWorldWarTests(Game&);
int runWorldWarNetTests(Game&);
