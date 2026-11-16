#pragma once
#include "math.h"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Game;
struct Enemy;
constexpr float EVO_DECOY_SECONDS=6.f;
constexpr float EVO_DECOY_SPEED=5.3f;
constexpr float EVO_DECOY_DISSOLVE=.65f;

// Independent presentation entities: never inserted in the damageable player
// roster, collision tree, kill feed or weapon-progression machinery.
struct EvoDecoyOwner {
    int owner=0,life=0,revision=0,request=0,charges=1;
    int serial=0,skin=0,weapon=0,brokenBy=0;
    float started=0,until=0,ended=0,yaw=0,nextStep=0;
    Vec3 origin,pos,previous,visualPos;
    bool active=false,visualInit=false;
    int shotRequest=0,shotWeapon=-1;
    std::uint32_t shotPellets=0;
    float shotAt=-100;
    int launchHeard=0,breakHeard=0;
    std::shared_ptr<Enemy> actor;
};
struct EvoDecoyState {
    int epoch=0,request=0,pending=0,pendingLife=0,sequence=0,localLife=0;
    float launchT=0,bannerUntil=0,disruptedUntil=0,nextSnapshot=0,nextSync=0;
    std::map<int,EvoDecoyOwner> owners;
    std::vector<std::string> deferred;
};
std::string evoDecoyEncode(int epoch,const EvoDecoyOwner&);
bool evoDecoyDecode(const char*,int& epoch,EvoDecoyOwner&);
bool evoDecoyRay(const EvoDecoyOwner&,const Vec3& origin,const Vec3& dir,float maxDistance,float& hit,float expansion=0);
int runEvolutionDecoyTests(Game&);
int runEvolutionDecoyNetTests(Game&);
void evolutionDecoyNativeProbe(Game&,float);
