#pragma once
#include "death_race.h"
#include <deque>
#include <map>
#include <memory>
class Game;
struct MapDef;
struct Vec4;
struct Shader;
struct Vec3;
struct LevelKit;
constexpr float DEATH_RACE_PHOTO_MARGIN=.5f,DEATH_RACE_PHOTO_TAPE=1.8f,DEATH_RACE_PHOTO_SPEED=.35f;
struct DeathRaceLease { DeathRaceInput input;int life=0,revision=0,action=0,shot=0,shotLife=0;unsigned pellets=0;float until=0,shotAt=-100,shotBudget=0; };
struct DeathRaceBotCrew;
struct DeathRaceRuntime {
    std::shared_ptr<DeathRaceBotCrew> bots;   // host only (death_race_bots.cpp)
    std::map<int,DeathRaceLease> leases;
    std::array<DeathRaceCar,DeathRaceState::MAX_CARS> visual;
    DeathRaceInput input;
    // A three-car snapshot exceeds one datagram and arrives in two halves.
    std::string part[2];int partEpoch=0,partSequence=-1;
    int request=0,action=0,seen=-1,announced=-1,events[2]={-1,-1},wrecks[DeathRaceState::MAX_CARS]={};
    float send=0,sync=0,age=0,sound=0;
    int horns[DeathRaceState::MAX_CARS]={},taunts[DeathRaceState::MAX_CARS]={};
    bool collapsed=false;
    // Photo finish: the last moments are recorded and played back slowly.
    struct Frame { float at;std::array<DeathRaceCar,DeathRaceState::MAX_CARS> cars; };
    std::deque<Frame> tape;
    float clock=0,photo=0,margin=0;bool judged=false;
    bool ready=false;
    std::string pending;
    float fxClock=0,viewFov=0,viewRoll=0,noticeTime=0;
    float warnAt=-9,stuckSince=-1; // road-recovery notices
    float storm=0;                 // camera inside the sandstorm, 0..1
    bool trapWasActive[DeathRaceState::TRAPS]={};
    Vec3 viewOffset;
    std::string notice;
    float engineClock[DeathRaceState::MAX_CARS]={},rpm[DeathRaceState::MAX_CARS]={};
    DeathRaceCar effects[DeathRaceState::MAX_CARS];bool effectsReady=false;
    int lastTrackEvent=DR_NORMAL,leader=-1;
    float passBanner=0;
    int lastCarrier=-1,lastBlasts=0,trainPhase[2]={-1,-1};
    float beep=0,finalBanner=0,revengeBanner=0,trainSound[2]={},cableSound[DeathRaceState::MAX_CARS]={};
};
const char* deathRaceCarName(int car);
Vec4 deathRaceCarColor(int car);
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
