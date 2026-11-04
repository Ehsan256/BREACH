#pragma once
#include "math.h"
#include <map>
#include <string>
#include <vector>

enum PalaceStructureKind { PS_DOOR, PS_COVER, PS_WALL, PS_ROOF };
struct PalaceStructureDef {
    Vec3 center,size;
    int kind=PS_COVER,team=-1;
    float health=100;
    Vec3 tint={.48f,.31f,.17f};
};
const std::vector<PalaceStructureDef>& palaceStructureLayout();
constexpr int PALACE_STRUCTURE_LIMIT=768;
struct PalaceStructurePiece {
    float health=0,hitFlash=0;
    int stage=0,seq=0,collider=-1; // 0 intact, 1 damaged, 2 breached
    bool dirty=false;
};
struct PalaceStructureShooter {
    int life=0,request=0;
    float firedAt=-10000;
};
struct PalaceStructures {
    std::vector<PalaceStructurePiece> items;
    std::map<int,PalaceStructureShooter> shooters;
    int map=-1,epoch=0,request=0;
    unsigned generation=0,visualRevision=0;
    float sync=0,baseline=0,navDelay=0,soundTime=-100;
    bool navDirty=false;
};
class Game;
int runPalaceStructureTests(Game&);
int runPalaceStructureNetTests(Game&);
void palaceStructureNativeProbe(Game&,float);
