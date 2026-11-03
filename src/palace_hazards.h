#pragma once
#include "math.h"
#include <map>
#include <vector>

struct PalaceHazard {
    Vec3 pos;
    int kind=0; // 0: shootable powder keg; 1: pressure-charge trap
    int seq=0;
    float fuse=-1,health=45;
    bool spent=false,presented=false;
};
struct PalaceHazards {
    std::vector<PalaceHazard> items;
    std::map<int,int> requests;
    std::map<int,float> shotTime;
    float sync=0;
    int request=0,map=-1;
};
class Game;
int runPalaceHazardTests(Game&);
int runPalaceHazardNetTests(Game&);
void palaceNativeProbe(Game&,float);
