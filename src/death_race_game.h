#pragma once
#include "death_race.h"
#include <map>
class Game;
struct MapDef;
struct Shader;
struct Vec3;
// Draw the exact Death Race car model (death_race_render.cpp model())
// at a pose/scale -- CONVOY escort cars reuse it verbatim instead of
// inventing a second vehicle. damage 0..1 darkens panels + shows scars.
void drawDeathRaceCarModel(Shader& shader, const Vec3& pos, float yaw, int team,
                           float scale, float wheelSpin, float damage);
struct LevelKit;
struct DeathRaceLease { DeathRaceInput input;int life=0,revision=0,action=0,shot=0,shotLife=0;unsigned pellets=0;float until=0,shotAt=-100; };
struct DeathRaceRuntime {
    std::map<int,DeathRaceLease> leases;
    std::array<DeathRaceCar,DeathRaceState::MAX_CARS> visual;
    DeathRaceInput input;
    int request=0,action=0,seen=-1,announced=-1,events[2]={-1,-1},wrecks[DeathRaceState::MAX_CARS]={};
    float send=0,sync=0,age=0,sound=0;
    bool ready=false;
    std::string pending;
    float fxClock=0,viewFov=0,viewRoll=0,noticeTime=0;
    float warnAt=-9,stuckSince=-1; // road-recovery notices
    float storm=0;                 // camera inside the sandstorm, 0..1
    bool trapWasActive[DeathRaceState::TRAPS]={};
    Vec3 viewOffset;
    std::string notice;
    float engineClock[2]={0,0},rpm[2]={0,0};
    DeathRaceCar effects[DeathRaceState::MAX_CARS];bool effectsReady=false;
    int lastTrackEvent=DR_NORMAL,leader=-1;
    float passBanner=0;
    int lastCarrier=-1,lastBlasts=0,trainPhase[2]={-1,-1};
    float beep=0,finalBanner=0,revengeBanner=0,trainSound[2]={},cableSound[2]={};
};
void deathRaceDefine(MapDef&);
void deathRaceCanyonDefine(MapDef&);
int deathRaceCanyonMapId();
bool isDeathRaceMap(int map);
inline int deathRaceCircuitForMap(int map){return map>=0&&map==deathRaceCanyonMapId()?circuit::CANYON:circuit::CHRISTMAS;}
void buildDeathRaceLevel(Game&);
void buildDeathRaceLayout(LevelKit&);
void deathRaceNativeProbe(Game&,float);
int runDeathRaceGameTests(Game&);
int runDeathRaceNetTests(Game&);
