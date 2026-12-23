// Regression checks for the second circuit, the
// sandstorm, the shootable traps and the race stats.
#include "game.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>

void testDeathRaceAdditions(const circuit::Check& check){
    const std::vector<DeathRaceActor> crews={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
    const std::array<DeathRaceInput,DeathRaceState::MAX_CARS> idle={};
    const float winterLength=deathRaceTrackLength();
    const Vec3 winterGate=deathRaceGate(10);
    circuit::Scope canyon(circuit::CANYON);
    const float length=deathRaceTrackLength(),leg=length/DEATH_RACE_GATES;
    logLine("[death-race] lap lengths winter %.1f canyon %.1f gate10 %.1f %.1f / %.1f %.1f",winterLength,length,winterGate.x,winterGate.z,deathRaceGate(10).x,deathRaceGate(10).z);
    check("the canyon is its own lap",std::fabs(length-winterLength)>5&&::length(deathRaceGate(10)-winterGate)>10);
    bool inside=true;
    for(float d=0;d<length;d+=4)inside&=std::fabs(deathRaceTrackAt(d).pos.x)<150&&std::fabs(deathRaceTrackAt(d).pos.z)<500;
    for(int i=0;i<circuit::routeCount;++i){const auto& r=circuit::routes()[i];
        for(float d=r.begin;d<r.end;d+=4)inside&=std::fabs(circuit::branch(i,d).pos.x)<163;}
    check("canyon road and branches stay inside network and wall bounds",inside);

    DeathRaceState s;
    auto start=[&](){s.reset(20);s.roster(crews);s.phase=DR_RACING;s.time=30;
        for(int t=0;t<2;++t){s.cars[t].protect=0;s.cars[t].passed=DEATH_RACE_WEAPONS_GATE;}};
    auto place=[&](int t,float distance,float speed){const auto road=deathRaceTrackAt(distance);auto& c=s.cars[t];
        c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);c.speed=speed;c.vel=road.tangent*speed;};
    start();s.time=2;
    check("traps cannot be sprung before weapons are live",!s.triggerTrap(0,1));
    start();
    const auto zone=hazard::zone(0);
    float hit=0;const Vec3 eye=zone.pos+Vec3(0,2,0),aim=normalize(hazard::trigger(0)-eye);
    check("the red target is hittable by a ray and only there",hazard::ray(s,eye,aim,200,hit)==0&&hit>0&&hazard::ray(s,eye,-aim,200,hit)<0);
    check("a live crew springs an armed trap once",s.triggerTrap(0,1)&&!s.triggerTrap(0,3)&&hazard::ray(s,eye,aim,200,hit)<0);
    DeathRaceState copy;
    check("trap state reaches clients",deathRaceDecode(deathRaceEncode(s),copy)&&std::fabs(copy.trapAt[0]-30)<.002f&&copy.trapAt[1]<0);
    place(1,zone.distance,20);const float hull=s.cars[1].health;
    s.hazardTick(.02f);check("the warning second does no damage",s.cars[1].health==hull);
    s.time=30+hazard::warnSeconds+.1f;s.hazardTick(.02f);
    check("the rockslide damages and slows a car under it",s.cars[1].health<hull&&s.cars[1].speed<10);
    const float after=s.cars[1].health;s.hazardTick(.02f);check("one activation hits a car only once",s.cars[1].health==after);
    s.time=30+hazard::warnSeconds+hazard::activeSeconds+.1f;s.hazardTick(.02f);
    check("a spent trap stays spent for the lap",s.trapAt[0]<0&&s.trapSpent[0]&&!s.triggerTrap(0,1)&&
        deathRaceDecode(deathRaceEncode(s),copy)&&copy.trapSpent[0]);
    s.cars[0].passed=DEATH_RACE_GATES;s.hazardTick(.02f);check("the next lap re-arms it",!s.trapSpent[0]&&s.triggerTrap(0,1));

    start();s.time=40;const float head=hazard::stormHead(40);
    place(0,head-50,25);place(1,head+120,25);s.cars[0].nitro=s.cars[1].nitro=10;
    s.hazardTick(1);
    check("only a car inside the sandstorm charges extra nitro",s.cars[0].nitro>16&&s.cars[1].nitro==10);

    start();s.cars[0].passed=s.cars[1].passed=3;place(0,3*leg,20);place(1,3*leg+14,20);
    s.damage(1,100,1,DR_BODY,DR_DMG_BULLET);
    check("damage and hits are credited to the shooter",s.cars[0].stats.damage>40&&s.cars[0].stats.hits==1&&s.cars[1].stats.hits==0);
    s.tick(.02f,crews,idle);place(0,3*leg+30,20);s.tick(.02f,crews,idle);
    check("a clean pass counts one overtake",s.cars[0].stats.overtakes==1&&s.cars[0].stats.topSpeed>15);
    s.time=100;s.cars[0].passed=DEATH_RACE_GATES-1;place(0,length-1,30);s.tick(.05f,crews,idle);s.tick(.05f,crews,idle);
    check("finishing a lap records its time",s.cars[0].passed==DEATH_RACE_GATES&&s.cars[0].stats.bestLap>90);
    check("race stats reach clients",deathRaceDecode(deathRaceEncode(s),copy)&&copy.cars[0].stats.hits==1&&copy.cars[0].stats.overtakes==1&&
        std::fabs(copy.cars[0].stats.bestLap-s.cars[0].stats.bestLap)<.002f&&std::fabs(copy.cars[0].stats.damage-s.cars[0].stats.damage)<=.5f);
}
