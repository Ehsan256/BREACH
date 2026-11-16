#pragma once
#include "render.h"
#include "weapon_roster.h"
inline int arsenalWeaponSpec(int weapon){return weapon-PRE_ARSENAL_WEAPON_COUNT+1;}
bool arsenalPartIsAction(int number,const std::string& name);
void buildArsenalWeapon(int weapon,MeshBuilder* slots,int lod=0);
void buildArsenalMagazine(MeshBuilder& mesh,int weapon,int lod=0);
void buildArsenalAction(MeshBuilder& mesh,int weapon,int lod=0);
void buildArsenalComplete(int weapon,MeshBuilder* slots,int lod=0);

void buildArsenalLoader(MeshBuilder& mesh,int weapon);

void buildArsenalCrane(MeshBuilder& mesh,int weapon,int lod=0);
