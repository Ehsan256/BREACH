#pragma once
#include "death_race.h"
#include <iosfwd>

// Distances are measured on the original lap. Branches cross the same ordered
// gate planes and rejoin before the next ramp, even when they're above a road.
namespace circuit {
constexpr float hookRange=90,hookRecharge=25,hookSeconds=4,oilSeconds=14,oilWait=2.5f;
constexpr float hotSeconds=12,revengeTime=8;
// Road recovery: a soft snow shoulder past the paved edge, then the clamp.
constexpr float shoulderWidth=2.5f,branchEntryMeters=30,branchEntrySide=4.5f;
constexpr float resetHold=.8f,resetCooldown=10,resetRollingSpeed=12,resetProtect=2.5f;
constexpr int lake=0,timber=1,pass=2,roof=3,tunnel=4,routeCount=5;
struct Route { const char* name;float begin,end,side,offset,halfWidth; };
const std::array<Route,routeCount>& routes();
float spread(int id,float d);
float routeHeight(int id,float d);
DeathRaceTrackPoint branch(int id,float d);
bool opening(float d,int side);
// dt is the drive substep; the default matches deathRaceDrive's 120 Hz steps
// so existing callers keep working until they pass their exact substep.
void routeDrive(DeathRaceCar&,const DeathRaceTrackPoint&,float before,float& side,float& edge,float dt=1.f/120);
float railHeight(float distance,float length);
struct Train {
    DeathRaceTrackPoint rail;
    float nose=0,until=0;
    bool approach=false,blocked=false;
};
constexpr float trainLength=72,trainSpeed=19;
Train train(int crossing,float time);
// Next-gate guidance shared by the 3D beacon, HUD notices and HUD glue.
struct Guidance {
    int gate=0;
    Vec3 gatePos;
    float distance=0;   // signed metres to the gate plane along the track
    float heading=0;    // radians from car yaw to the gate, + = gate left
    float cooldown=0;   // fair-reset cooldown remaining
    bool wrongWay=false,missed=false,canReset=false;
};
Guidance guidance(const DeathRaceState&,int team);
// Fair manual reset: never gains progress, rolling start, brief protection,
// ten-second cooldown. Returns false when not allowed / cooling down.
bool fairReset(DeathRaceState&,int team);
float resetCooldownLeft(const DeathRaceState&,int team);
// Main-road boost pads (opposite the branch side, so the main road pays too).
struct BoostPad { float distance,side; };
const std::array<BoostPad,4>& boostPads();
bool hookTarget(const DeathRaceState&,int team);
bool deploy(DeathRaceState&,int team,int actor,int action);
void hazards(DeathRaceState&,int team,Vec3 previous);
DeathRaceWindow window(const DeathRaceState&);
void encode(const DeathRaceState&,std::ostream&);
bool decode(DeathRaceState&,std::istream&);
using Check=std::function<void(const char*,bool)>;
void testRush(const Check&);
void testBranches(const Check&,const DeathRaceObstacle&);
}
