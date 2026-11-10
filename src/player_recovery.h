#pragma once
#include "math.h"
#include <deque>
#include <map>
struct RecoverySpot { Vec3 pos;float at=0; };
struct RecoveryActor {
    int epoch=0,life=0,request=0;
    float blocked=0,cooldown=0,lastRequest=-10;
    std::deque<RecoverySpot> safe;
};
struct PlayerRecovery {
    int map=-1,mode=-1,sequence=0,seen=0,request=0;
    float clock=0,sample=0,requestT=0;
    std::map<int,RecoveryActor> actors;
};
