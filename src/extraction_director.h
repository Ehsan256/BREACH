#pragma once
#include "math.h"
#include <vector>
struct ExtractParticipant;
struct Game;
struct ExDirectorState {
    int stage=-1,waves=0,spawned=0,rejected=0,quietWindows=0;
    unsigned visited=0,lootSeen=0,seed=1;
    float quiet=0,idle=0,pressure=0;
    void reset(){*this=ExDirectorState();}
};
int extractionActiveCap(int stage,int participants);
int runExtractionDirectorTests(Game& game);
