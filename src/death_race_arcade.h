#pragma once
#include "death_race.h"

// The host, packet validator and both seats' HUDs share these limits.
namespace raceArcade {
constexpr float launchWindow=.55f,driftThreshold=.38f,maxBurst=2;
constexpr float pulseRange=45,escapeRange=55,warningTime=1.3f,jamTime=2.5f;
constexpr float pulseRecharge=18,guardTime=2.4f,guardRecharge=14;
constexpr float quietTime=16,eventTime=10;

inline bool running(const DeathRaceCar& c){
    return c.driverAlive&&c.health>0&&c.respawn<=0&&c.rollover<=0;
}
inline bool pulseTarget(const DeathRaceCar& source,const DeathRaceCar& target){
    return running(target)&&target.protect<=0&&target.arcade.warning<=0&&
           length2(source.pos-target.pos)<=pulseRange*pulseRange;
}
}
