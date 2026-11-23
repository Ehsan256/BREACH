#pragma once
#include "math.h"
#include <map>

struct RiotBounceLease { int life=0; float next=0; };
struct RiotMovementState {
    int epoch=0,serial=0;
    std::map<int,RiotBounceLease> bounce;
};

class Game;
int runRocketRiotMovementTests(Game&);
