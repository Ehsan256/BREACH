#pragma once
#include "math.h"
#include <string>
#include <vector>

constexpr float PVP_DRONE_SECONDS=3.f;
constexpr float PVP_DRONE_LAUNCH_SECONDS=.8f;
constexpr float PVP_FRAG_DAMAGE_MULTIPLIER=2.5f;
struct PvpDroneTarget { int id=0,life=0; };
struct PvpDroneEvent {
    int epoch=0,event=0,owner=0,life=0;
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
