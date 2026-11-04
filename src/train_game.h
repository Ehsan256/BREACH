#pragma once
#include "train_mode.h"
#include <map>
#include <string>
class Game;
struct TrainLease { int request=0,life=0; float until=0; bool held=false; };
struct TrainRuntime {
    std::map<int,TrainLease> leases;
    int request=0,sequence=0,seen=-1;
    float sendT=0,syncT=0,resultAge=0,audioTick=0;
    double visualClock=0;
    bool ready=false;
    std::string pending;
};
void trainNativeProbe(Game&,float);
int runTrainGameTests(Game&);
int runTrainMapTests(Game&);
int runTrainNetTests(Game&);
