#pragma once
#include "render.h"
#include "weapon_roster.h"
// Catalog/model number of an arsenal weapon. Numbers are the authored catalog numbers (1..ARSENAL_SPEC_COUNT);
// the deleted HG-01..06 (37..42) and RV-02 (44) leave gaps so every remaining gun keeps its own model.
inline int arsenalWeaponSpec(int weapon){if(isNewWeapon(weapon))return 71+weapon-W_VIPER9;int n=weapon-PRE_ARSENAL_WEAPON_COUNT+1;if(n>=37)n+=6;if(n>=44)n+=1;return n;}
bool arsenalPartIsAction(int number,const std::string& name);
void buildArsenalWeapon(int weapon,MeshBuilder* slots,int lod=0);
void buildArsenalMagazine(MeshBuilder& mesh,int weapon,int lod=0);
void buildArsenalAction(MeshBuilder& mesh,int weapon,int lod=0);
void buildArsenalComplete(int weapon,MeshBuilder* slots,int lod=0);

void buildArsenalLoader(MeshBuilder& mesh,int weapon);

void buildArsenalCrane(MeshBuilder& mesh,int weapon,int lod=0);
