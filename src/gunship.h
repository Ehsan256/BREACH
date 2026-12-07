#pragma once
#include "math.h"
#include <map>
#include <set>
#include <string>

constexpr int GUNSHIP_WEAPON=-4;
constexpr int GUNSHIP_SORTIES=2;
constexpr int GUNSHIP_STRIKES=2;
constexpr float GUNSHIP_DAMAGE_SCALE=5.f;
constexpr float GUNSHIP_HEALTH=100.f;
constexpr float GUNSHIP_DURATION=75.f;
constexpr float GUNSHIP_LINK_TIME=1.25f;
constexpr float GUNSHIP_SHOT_DELAY=1.0f;
struct GunshipFlight {
    int owner=0,life=0,id=0,team=-1,shots=GUNSHIP_STRIKES,seq=0,request=0,remaining=GUNSHIP_SORTIES-1;
    bool active=true,destroyed=false;
    int colorSlot=0,lockCount=0,incoming=0;
    float health=GUNSHIP_HEALTH,damageFlash=0;
    float age=0,depart=0,cooldown=0,bodyYaw=0,altitude=80;
    Vec3 body,center;
    std::string name;
};
struct GunshipLifeUse {
    int life=0,used=0;
};
struct GunshipState {
    int charges=GUNSHIP_SORTIES,request=0,localLife=0,pending=0;
    float pendingT=0,syncT=0,yaw=0,pitch=-1.05f,zoom=0,link=0;
    bool fireHeld=false,blockFire=false,exitPending=false,wasNetwork=false;
    std::map<int,GunshipFlight> flights;
    std::map<int,GunshipLifeUse> usage;
    std::map<int,int> lastRequest,colors;
    std::map<int,int> streakSpent;   // co-op: kill-earned sorties already used, per owner
    std::set<int> disabled;
    float warningT=0;
};
int gunshipRemaining(const GunshipState&,int owner,int life);
class Game;
class MeshBuilder;
Vec3 gunshipPlanePosition(const GunshipFlight&);
float gunshipPlaneYaw(const GunshipFlight&);
Mat4 gunshipPlaneTransform(const GunshipFlight&);
Vec3 gunshipPlaneVelocity(const GunshipFlight&);
Vec3 gunshipBombRelease(const GunshipFlight&,int bombIndex);
Vec3 gunshipColor(int slot);
void buildGunshipPlane(MeshBuilder&);
void buildGunshipController(MeshBuilder&);
int runGunshipTests(Game&);
int runGunshipNetTests(Game&);
