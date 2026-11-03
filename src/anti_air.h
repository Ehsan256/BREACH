#pragma once
#include "math.h"
#include <map>
#include <vector>

constexpr int ANTIAIR_AMMO=3;
constexpr float ANTIAIR_LOCK_TIME=1.25f;
constexpr float ANTIAIR_DAMAGE=60.f;
constexpr float ANTIAIR_RANGE=500.f;
constexpr float ANTIAIR_COOLDOWN=1.6f;
constexpr float ANTIAIR_MISSILE_LIFETIME=8.f;
struct AntiAirUnit {
    int owner=0,life=0,seq=0,request=0,aimSeq=0,ammo=ANTIAIR_AMMO,target=0,targetFlight=0;
    bool equipped=false,aiming=false;
    float lock=0,cooldown=0,lease=0;
};
struct AntiAirMissile {
    int id=0,owner=0,target=0,flight=0,seq=0;
    Vec3 pos,previous,vel;
    float age=0,ended=0;
    bool active=true,hit=false;
};
struct AntiAirState {
    std::map<int,AntiAirUnit> units;
    std::vector<AntiAirMissile> missiles;
    int request=0,pending=0;
    float pendingT=0,sendT=0,syncT=0,equipBlend=0,aimBlend=0,recoil=0,toneT=0;
    bool fireHeld=false,equipPending=false,blockFire=false;
};
class Game;
class MeshBuilder;
int runAntiAirTests(Game&);
int runAntiAirNetTests(Game&);
void buildAntiAirLauncher(MeshBuilder&);
