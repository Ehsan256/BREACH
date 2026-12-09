#pragma once
#include "math.h"
#include <array>
#include <functional>
#include <string>
#include <vector>

// The vehicle simulation, seats and checkpoint rules share one coordinate
// system. Rendering never owns progress, health, roles or the finish result.
struct DeathRaceConfig {
    int laps=2;
    float countdown=5,seconds=480,health=1400,respawn=6,protection=1.5f;
    float topSpeed=30,reverseSpeed=8,acceleration=11,braking=24,grip=9,gravity=18;
    float inputLease=.35f,swapSeconds=.4f,recoveryHold=2;
    float nitroCapacity=100,nitroDrain=26,driveCharge=1.4f,driftCharge=8,nitroCooldown=1.2f,nitroSpeed=1.35f,nitroAcceleration=1.9f;
    float driftGrip=2.8f,driftMinimumSpeed=12,jumpReward=6,nearMissReward=3,ramReward=8,tireReward=6,wreckReward=22;
    float tireHealth=120,tireDamageMultiplier=.75f,zoneHealth=380,collisionDamage=1.2f,collisionThreshold=8,rollThreshold=24,rollRecovery=2.5f;
    float pickupSeconds=22,pickupNitro=45,repairHealth=280,shieldSeconds=5,shieldReduction=.65f,airControl=.5f,landingDamage=2;
};
struct DeathRaceTuning { const char* name;float DeathRaceConfig::* value;float minimum,maximum; };
const std::vector<DeathRaceTuning>& deathRaceTuning();
bool deathRaceParseConfig(const std::string&,DeathRaceConfig&,std::string* error=nullptr);
DeathRaceConfig deathRaceLoadConfig();
constexpr int DEATH_RACE_GATES=20;
enum DeathRacePhase { DR_WAITING,DR_COUNTDOWN,DR_RACING,DR_FINISHED };
enum DeathRaceRole { DR_NO_SEAT=-1,DR_DRIVER=0,DR_GUNNER=1 };
struct DeathRaceTrackPoint { Vec3 pos,tangent;float distance=0,halfWidth=7; };
const std::vector<DeathRaceTrackPoint>& deathRaceTrack();
float deathRaceTrackLength();
DeathRaceTrackPoint deathRaceTrackAt(float distance);
DeathRaceTrackPoint deathRaceProject(const Vec3& pos,float* lateral=nullptr);
bool deathRaceNearTrack(const Vec3& pos,float margin=0);
float deathRaceRoadHeight(float distance);
Vec3 deathRaceGate(int gate);
int deathRaceMapId();

struct DeathRaceInput { float throttle=0,steer=0;bool brake=false,recover=false,nitro=false;int sequence=0; };
struct DeathRaceActor { int id=0,team=-1,life=0;bool alive=false,connected=false; };
struct DeathRaceCar {
    Vec3 pos,vel;
    float yaw=0,pitch=0,roll=0,speed=0,steer=0,wheels=0,health=1400;
    float respawn=0,protect=0,recover=0,swap=0,checkpointAt=0,finishAt=-1;
    int driver=0,gunner=0,revision=1,passed=0,destructions=0,event=0,lastDamager=0;
    bool grounded=true,driverAlive=false,gunnerAlive=false;
    float nitro=60,boostCooldown=0,driftTime=0,slip=0,acceleration=0,nearMissCooldown=0;
    bool boosting=false,drifting=false,braking=false;
    float acceleratorPedal=0,brakePedal=0;
    std::array<float,4> tires={{120,120,120,120}},zones={{380,380,380,380}};
    float shield=0,collisionCooldown=0,impact=0,rollover=0,rollDirection=1,airTime=0,airDistance=0,landing=0;
    int hitEvent=0,lastHitPart=-1,impactEvent=0,pickupEvent=0,lastPickup=-1,landingEvent=0;
    float pendingImpact=0;int pendingPart=0,jumpRewardGate=-1,surface=0;
};
enum DeathRacePart { DR_FRONT,DR_REAR,DR_LEFT,DR_RIGHT,DR_TIRE_FL,DR_TIRE_FR,DR_TIRE_RL,DR_TIRE_RR,DR_BODY };
enum DeathRacePickupKind { DR_NITRO,DR_REPAIR,DR_SHIELD };
constexpr int DEATH_RACE_PICKUPS=9;
struct DeathRacePickup { Vec3 pos;int kind=0; };
const std::array<DeathRacePickup,DEATH_RACE_PICKUPS>& deathRacePickups();
Vec3 deathRaceWheel(int index);
Mat4 deathRaceTransform(const DeathRaceCar&);
int deathRaceSurface(const Vec3&);
using DeathRaceObstacle=std::function<bool(const Vec3&,float)>;
void deathRaceDrive(DeathRaceCar&,const DeathRaceInput&,float dt,const DeathRaceConfig&,const DeathRaceObstacle& blocked={});
Vec3 deathRaceSeat(const DeathRaceCar&,int role);
float deathRaceProgress(const DeathRaceCar&);
struct DeathRaceState {
    int epoch=0,sequence=0,phase=DR_WAITING,winner=-1,event=0;
    float time=0,left=480,countdown=5,missing[2]={0,0};
    DeathRaceConfig config;
    std::array<DeathRaceCar,2> cars;
    std::array<float,DEATH_RACE_PICKUPS> pickupTimers={};
    void reset(int epoch,const DeathRaceConfig& config=DeathRaceConfig());
    void roster(const std::vector<DeathRaceActor>&);
    int teamOf(int id)const;
    int roleOf(int id)const;
    bool solo(int team)const;
    bool swap(int actor);
    bool damage(int team,float amount,int attacker,int part=DR_BODY);
    bool collect(int team,int pickup);
    void recover(int team,bool wreck);
    void tick(float dt,const std::vector<DeathRaceActor>&,const std::array<DeathRaceInput,2>&,const DeathRaceObstacle& blocked={});
};
std::string deathRaceEncode(const DeathRaceState&);
bool deathRaceDecode(const std::string&,DeathRaceState&);
int runDeathRaceTests();
