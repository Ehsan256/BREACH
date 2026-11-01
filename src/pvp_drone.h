#pragma once
#include "math.h"
#include <string>
#include <vector>

constexpr int PVP_DRONE_CHARGES=3;
constexpr float PVP_DRONE_SECONDS=4.f;
constexpr float PVP_DRONE_LAUNCH_SECONDS=.8f;
constexpr float PVP_FRAG_DAMAGE_MULTIPLIER=2.5f;
struct PvpDroneTarget { int id=0,life=0; };
struct PvpDroneEvent {
    int epoch=0,event=0,owner=0,life=0,request=0,charges=0;
    float started=0,until=0,yaw=0;
    Vec3 origin;
    std::string name;
    std::vector<PvpDroneTarget> targets;
};
std::string pvpEncodeDrone(const PvpDroneEvent& event);
bool pvpDecodeDrone(const char* line,PvpDroneEvent& event);
class Game;
int runPvpDroneTests(Game&);
int runPvpDroneNetTests(Game&);
