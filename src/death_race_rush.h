#pragma once
#include "death_race.h"
#include <iosfwd>

// Distances are measured on the original lap. Branches cross the same ordered
// gate planes and rejoin before the next ramp, even when they're above a road.
namespace circuit {
constexpr float hookRange=90,hookRecharge=25,hookSeconds=4,oilSeconds=14,oilWait=2.5f;
constexpr float hotSeconds=12,revengeTime=8;
constexpr int lake=0,timber=1,pass=2,roof=3,tunnel=4,routeCount=5;
struct Route { const char* name;float begin,end,side,offset,halfWidth; };
const std::array<Route,routeCount>& routes();
float spread(int id,float d);
float routeHeight(int id,float d);
DeathRaceTrackPoint branch(int id,float d);
bool opening(float d,int side);
void routeDrive(DeathRaceCar&,const DeathRaceTrackPoint&,float before,float& side,float& edge);
float railHeight(float distance,float length);
struct Train {
    DeathRaceTrackPoint rail;
    float nose=0,until=0;
    bool approach=false,blocked=false;
};
constexpr float trainLength=72,trainSpeed=19;
Train train(int crossing,float time);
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
