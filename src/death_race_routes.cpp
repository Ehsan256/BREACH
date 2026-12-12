#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

namespace circuit {
const std::array<Route,routeCount>& routes(){
    static const auto lanes=[](){
        const float n=deathRaceTrackLength();
        return std::array<Route,routeCount>{{
            {"FROZEN LAKE",.067f*n,.168f*n,-1,14.5f,4.8f},
            {"TIMBER RUN",.276f*n,.393f*n,-1,15,4.2f},
            {"RIDGE PASS",.411f*n,.544f*n,1,17,3.8f},
            {"ROOFTOPS",.562f*n,.697f*n,-1,15,4.4f},
            {"UNDERWORKS",.752f*n,.902f*n,-1,15,4.4f}
        }};
    }();
    return lanes;
}
float spread(int id,float d){
    const auto& lane=routes()[id];
    return smoothstepf(0,58,std::min(d-lane.begin,lane.end-d));
}
float routeHeight(int id,float d){
    const auto& lane=routes()[id];
    const float u=d-lane.begin,v=lane.end-d;
    if(id==pass)return 5.5f*smoothstepf(14,77,std::min(u,v));
    if(id==roof){
        const float jump=u-(lane.end-lane.begin)*.5f;
        // A kicker and a lower landing roof. At low speed the service deck
        // beneath the jump still carries the car to the exit.
        const float deck=4.4f*smoothstepf(14,67,std::min(u,v));
        return deck+2.1f*clampf((jump+15)/15,0,1)*clampf(1-jump/12,0,1);
    }
    return 0;
}
DeathRaceTrackPoint branch(int id,float d){
    const auto& lane=routes()[id];
    auto p=deathRaceTrackAt(d);
    const float u=spread(id,d);
    const auto tangent=deathRaceTrackAt(d+4).pos-deathRaceTrackAt(d-4).pos;
    p.tangent=normalize(Vec3(tangent.x,0,tangent.z));
    p.pos+=Vec3(-p.tangent.z,0,p.tangent.x)*(lane.side*lerpf(6.4f,lane.offset,u));
    p.pos.y=routeHeight(id,d);
    p.halfWidth=lerpf(2.75f,lane.halfWidth,u);
    return p;
}
bool opening(float d,int side){
    for(const auto& r:routes())if(side==r.side&&d>=r.begin-43&&d<=r.end+43&&std::min(d-r.begin,r.end-d)<39)return true;
    return false;
}
void routeDrive(DeathRaceCar& c,const DeathRaceTrackPoint& road,float before,float& side,float& edge){
    auto& id=c.rush.route;
    const float d=road.distance;
    if(id<0&&d>before&&d-before<2&&c.speed>4&&c.grounded){
        for(int i=0;i<routeCount;++i){
            const auto& lane=routes()[i];
            if(before<=lane.begin&&d>lane.begin&&side*lane.side>5.45f&&
               c.passed%DEATH_RACE_GATES==int(d*DEATH_RACE_GATES/deathRaceTrackLength())){
                id=i;break;
            }
        }
    }
    if(id<0){
        // A flared turnout lets players commit outside the ordinary passing
        // lane. Keeping to the main straight never selects a branch.
        for(const auto& r:routes())if(side*r.side>0){
            const float away=std::max(r.begin-d,d-r.end);
            if(away>=0&&away<43)edge=lerpf(edge,7.55f,1-smoothstepf(0,43,away));
        }
        return;
    }
    const auto& lane=routes()[id];
    if(d<lane.begin||d>=lane.end){
        id=-1;edge=7.55f;
        return;
    }
    const float u=spread(id,d);
    side-=lane.side*lerpf(6.4f,lane.offset,u);
    edge=lerpf(2.75f,lane.halfWidth,u)-1.55f;
}

// Two level crossings at the crests of shallow embankments. The alternate
// roads stay at valley level and pass underneath the trains.
static float fraction(int crossing){return crossing?.817f:.328f;}
float railHeight(float d,float n){
    const float nearest=std::min(std::fabs(d-n*fraction(0)),std::fabs(d-n*fraction(1)));
    return 5.4f*(1-smoothstepf(12,79,nearest));
}
Train train(int crossing,float time){
    Train t;
    t.rail=deathRaceTrackAt(deathRaceTrackLength()*fraction(crossing));
    // Move an entire train through the crossing before restarting outside
    // the valley. The visible leading and trailing ends operate the barrier.
    const float period=crossing?27.f:23.f;
    const float elapsed=std::fmod(time+(crossing?18.f:0.f),period)-9.f;
    t.nose=elapsed*trainSpeed-12.f;
    t.approach=elapsed>=-5.5f&&elapsed<0;
    t.blocked=elapsed>=0&&t.nose<trainLength+12.f;
    t.until=t.blocked?(trainLength+12-t.nose)/trainSpeed:elapsed<0?-elapsed:period-elapsed;
    return t;
}
}
