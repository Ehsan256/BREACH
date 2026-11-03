#pragma once
#include "math.h"
#include <map>
#include <string>

constexpr int GUNSHIP_WEAPON=-4;
constexpr int GUNSHIP_STRIKES=3;
constexpr float GUNSHIP_DURATION=75.f;
constexpr float GUNSHIP_LINK_TIME=1.25f;
constexpr float GUNSHIP_SHOT_DELAY=1.0f;
struct GunshipFlight {
    int owner=0,life=0,id=0,team=-1,shots=GUNSHIP_STRIKES,seq=0,request=0;
    bool active=true;
    float age=0,depart=0,cooldown=0,bodyYaw=0,altitude=80;
    Vec3 body,center;
    std::string name;
};
struct GunshipState {
    int charges=1,request=0,localLife=0,pending=0;
    float pendingT=0,syncT=0,yaw=0,pitch=-1.05f,zoom=0,link=0;
    bool fireHeld=false,blockFire=false,exitPending=false,wasNetwork=false;
    std::map<int,GunshipFlight> flights;
    std::map<int,int> spentLife,lastRequest;
};
class Game;
class MeshBuilder;
Vec3 gunshipPlanePosition(const GunshipFlight&);
float gunshipPlaneYaw(const GunshipFlight&);
void buildGunshipPlane(MeshBuilder&);
void buildGunshipController(MeshBuilder&);
int runGunshipTests(Game&);
int runGunshipNetTests(Game&);
