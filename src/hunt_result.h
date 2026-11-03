#pragma once
#include "hunt.h"

// Display-only rigs. Positions are authored stage coordinates, never players'
// last known or current battlefield positions.
struct HuntResultActor {
    int id=0,weapon=0;
    bool hunter=false,downed=false,defeated=false;
    Vec3 pos;
    float yaw=0;
};
std::vector<HuntResultActor> huntResultActors(const HuntState&,float age);
