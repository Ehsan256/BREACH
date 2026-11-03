#pragma once
#include "math.h"
#include <map>
#include <set>
#include <string>
#include <vector>

constexpr float AIR_RADIUS=10.f;
constexpr float AIR_WARNING=4.f;
constexpr float AIR_BARRAGE=2.4f;
constexpr float AIR_LIFETIME=8.f;
constexpr int AIR_WEAPON=-3; // Trusted area damage only; HP packets reject this ID.
struct AirStrike {
    int id=0,owner=0,team=-1,life=0;
    float age=0,puff=0;
    Vec3 pos;
    bool ww2=false,flyby=false,gunship=false;
    int impacts=0;
    std::string name;
    // A life can be hit once during this barrage, regardless of visual bombs.
    std::set<std::pair<int,int>> hit;
};
struct AirSupport {
    int charges=1;
    float syncT=0;
    std::map<int,int> spentLife;
    std::set<int> creditedEnemies;
    std::vector<AirStrike> strikes;
};
class Game;
class MeshBuilder;
void buildAirMarker(MeshBuilder&);
void buildAirAircraft(MeshBuilder&,bool ww2);
void buildAirBomb(MeshBuilder&,bool missile);
int runAirSupportTests(Game&);
int runAirSupportNetTests(Game&);
