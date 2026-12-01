#pragma once
#include "math.h"
#include <map>
#include <string>
#include <vector>
#include <cstdint>

constexpr int EVO_DOG_CHARGES=3;
constexpr float EVO_DOG_HEALTH=100.f,EVO_DOG_REVEAL=3.f,EVO_DOG_LIFETIME=30.f,EVO_DOG_SPEED=8.5f;
enum EvoDogPhase { DOG_CHASING, DOG_REVEALING, DOG_DOWN, DOG_EXPIRED };
struct EvoDog {
    int serial=0,target=0,targetLife=0,phase=DOG_CHASING;
    float health=EVO_DOG_HEALTH,started=0,reached=0,ended=0,yaw=0,gait=0;
    Vec3 pos,visual;
    float nextPath=0,stepSound=0;size_t waypoint=0;std::vector<Vec3> path;
};
struct EvoDogOwner {
    int owner=0,life=0,revision=0,request=0,charges=EVO_DOG_CHARGES;
    int shotRequest=0,shotWeapon=-1;std::uint32_t pellets=0;float shotAt=-100;
    std::vector<EvoDog> dogs;
};
struct EvoDogState {
    int epoch=0,request=0,pending=0,localLife=0;float nextSync=0,queryAt=0,launchT=0;
    std::map<int,EvoDogOwner> owners;std::vector<std::string> deferred;
};
std::string evoDogsEncode(int epoch,const EvoDogOwner&);
bool evoDogsDecode(const char*,int& epoch,EvoDogOwner&);
bool evoDogRay(const EvoDog&,Vec3 origin,Vec3 direction,float range,float& distance,float padding=0);
class Game;
int runEvolutionDogTests(Game&);
int runEvolutionDogNetTests(Game&);
void evolutionDogProbe(Game&,float);
