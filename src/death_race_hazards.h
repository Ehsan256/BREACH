#pragma once
#include "death_race.h"

// Living sandstorm and shootable track traps (circuits with Def::hazards).
// The storm is a pure function of the race clock, so it needs no network data.
// Trap trigger times are host-owned and replicated in the circuit suffix.
namespace hazard {
enum Kind { ROCKSLIDE,WATER_TOWER,DYNAMITE };
constexpr float warnSeconds=1,activeSeconds=6,zoneHalf=14,triggerRadius=1.4f;
constexpr float stormSpeed=14,stormLength=320,stormCharge=7;
struct Trap { float fraction,side;Kind kind;const char* name; };
const Trap& trap(int index);
bool enabled(const DeathRaceState&);
DeathRaceTrackPoint zone(int index);   // road point at the middle of the hazard
Vec3 trigger(int index);               // the red target beside the road
bool armed(const DeathRaceState&,int index);
bool active(const DeathRaceState&,int index);
// Nearest armed trigger hit by a ray within maxT, or -1.
int ray(const DeathRaceState&,const Vec3& origin,const Vec3& dir,float maxT,float& hit);
float stormHead(float time);           // lap distance of the storm front
bool inStorm(float time,float lapDistance);
}
