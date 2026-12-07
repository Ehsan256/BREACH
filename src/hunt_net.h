#pragma once
#include "weapon_roster.h"
#include "math.h"
#include "weapon_logic.h"
#include <array>
#include <map>
#include <string>
#include <vector>

// Hunt uses the existing UDP transport; these are host-side ledgers, never client claims.
struct HuntAmmo {
    int mag=0,reserve=0;
    bool reloading=false;
    ReloadState reload;
};
struct HuntShooter {
    std::array<HuntAmmo,WEAPON_COUNT> ammo;
    int life=0,selected=0,shotSeq=0,weaponSeq=0,ammoSeq=0,seenAmmo=0,rotateSeq=0;
    float fireAt=0,equipUntil=0,lastMove=0,moveBudget=.15f,airSince=-1,airBase=0,moveCarry=0;
    Vec3 accepted;
    bool positioned=false;
    int grenades[3]={0,0,0};
    float meleeAt=0;
};
struct HuntPropTurn {
    int epoch=-1,life=-1,kind=-1;
    float form=0,yaw=0,sentYaw=0,sendIn=0,pendingFor=0;
    bool held=false,pending=false;
};
struct HuntNetRuntime {
    HuntPropTurn propTurn;
    std::map<int,HuntShooter> shooters;
    int shotRequest=0,weaponRequest=0,worldRequest=0,seenAmmo=0;
    float sync=0,noise=0,lease=0,deviceUntil=0;
    unsigned random=0x8f5ac71u;
    std::vector<std::pair<int,int>> pendingShots;
};
class Game;
int runHuntNetTests(Game&);
void huntNativeProbe(Game&,float);
