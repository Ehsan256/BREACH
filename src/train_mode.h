#pragma once
#include "math.h"
#include <array>
#include <vector>

// Train-relative simulation: all objective locations remain attached to the
// carriages. World travel is derived from this same authoritative match clock.
constexpr float TRAIN_ROUND_SECONDS=600.f;
constexpr float TRAIN_BRAKE_SECONDS=10.f;
constexpr float TRAIN_ARM_SECONDS=3.f;
constexpr float TRAIN_RESET_SECONDS=5.f;
constexpr float TRAIN_INPUT_LEASE=.45f;
constexpr float TRAIN_SPEED=24.f;
constexpr float TRAIN_CONTROL_RADIUS=2.2f;
constexpr float TRAIN_CONTEST_RADIUS=3.2f;
constexpr float TRAIN_DISCONNECT_GRACE=15.f;
inline Vec3 trainControlPosition(){return {0,2.2f,-110};}

enum TrainSection { TRAIN_OPEN,TRAIN_STATION,TRAIN_TUNNEL,TRAIN_BRIDGE };
enum TrainOutcome { TRAIN_NO_RESULT,TRAIN_BRAKED,TRAIN_CRASHED,TRAIN_DIVERTED,TRAIN_FORFEIT,TRAIN_ABORTED };
TrainSection trainSectionAt(double seconds);
const char* trainSectionName(int section);
const char* trainOutcomeName(int outcome);

struct TrainActor {
    int id=0,team=-1,life=0,holdLife=0;
    Vec3 pos;
    bool alive=false,present=false,holding=false,protectedSpawn=false,clearControlSight=false;
    float holdUntil=0;
};

struct TrainMatch {
    int epoch=0,operatorId=-1,winner=-1,outcome=TRAIN_NO_RESULT;
    double clock=0;
    float brake=0,latched=0,routeProgress=0,resetProgress=0;
    bool started=false,routeArmed=false,contested=false;
    // Authority-only timing; never inferred from local visual animation.
    float unattended=0;
    std::array<float,2> missingTeam{};

    void reset(int newEpoch);
    void tick(float dt,const std::vector<TrainActor>& actors);
    void finish(int team,int result);
    bool finished()const{return outcome!=TRAIN_NO_RESULT;}
    float remaining()const{return float(std::max(0.0,double(TRAIN_ROUND_SECONDS)-clock));}
    float distance()const{return float(clock*TRAIN_SPEED);}
    float speed()const{return started&&!finished()?TRAIN_SPEED:0.f;}
    TrainSection section()const{return trainSectionAt(clock);}
    float nextTunnel()const;
};

int runTrainModeTests();
