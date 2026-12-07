#pragma once
#include "math.h"
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

constexpr float AIR_RADIUS=10.f;
constexpr float AIR_WARNING=4.f;
constexpr float AIR_BARRAGE=2.4f;
constexpr float AIR_LIFETIME=8.f;
constexpr int AIR_WEAPON=-3; // Trusted area damage only; HP packets reject this ID.
constexpr int AIR_BOMB_COUNT=3;
constexpr float AIR_BOMB_RADIUS=8.f;
constexpr float AIR_CLUSTER_SPREAD=2.f;
constexpr float AIR_BOMB_GRAVITY=9.81f;
constexpr float AIR_RELEASE_DELAY=.85f;
constexpr float AIR_RELEASE_SPACING=.30f;
constexpr float AIR_IMMINENT=.8f;
enum AirWarningStage { AIR_ACQUIRED, AIR_INCOMING, AIR_IMMINENT_STAGE, AIR_IMPACTED };
struct AirBomb {
    Vec3 release,velocity,target,impact,normal={0,1,0};
    float releaseAt=0,flightTime=0,impactAt=0,radius=AIR_BOMB_RADIUS;
    bool valid=false;
    int revision=0;
};
struct AirStrike {
    int id=0,owner=0,team=-1,life=0;
    float age=0,puff=0;
    Vec3 pos;
    bool ww2=false,flyby=false,gunship=false;
    int impacts=0;
    std::string name;
    int flight=0,seq=0,receivedMask=0,impactMask=0,cancelMask=0,releaseMask=0,incomingMask=0,presentedMask=0;
    float flightAge=0;
    bool planned=false,fresh=false;
    std::array<AirBomb,AIR_BOMB_COUNT> bombs;
    std::array<int,AIR_BOMB_COUNT> requiredRevisions{};
    bool plansDirty=false;
    // A life can be hit once during this barrage, regardless of visual bombs.
    std::set<std::pair<int,int>> hit;
};
Vec3 airBombPosition(const AirBomb&,float strikeAge);
Vec3 airBombVelocity(const AirBomb&,float strikeAge);
Mat4 airBombTransform(const AirBomb&,float strikeAge);
int airWarningStage(const AirStrike&,int bombIndex);
float airNextImpact(const AirStrike&);
float airStrikeEnd(const AirStrike&);
float airStrikeRadius(const AirStrike&);
struct AirSupport {
    int charges=1;
    float syncT=0;
    std::map<int,int> spentLife;
    std::map<int,int> streakSpent;   // co-op: kill-earned markers already used, per owner
    std::set<int> creditedEnemies;
    std::vector<AirStrike> strikes;
};
class Game;
class MeshBuilder;
void buildAirMarker(MeshBuilder&);
void buildAirAircraft(MeshBuilder&,bool ww2);
void buildAirBomb(MeshBuilder&,bool missile);
int runAirSupportTests(Game&);
int runAirSupportNetTests(Game&);
