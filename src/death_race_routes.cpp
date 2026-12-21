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
namespace {
// Branch auto-clear needs a per-car timer, but it is host/prediction-local
// state (the route itself is what travels on the wire), so it lives here
// keyed by car identity instead of widening the snapshot. A distance jump
// (reset, teleport, lap wrap, address reuse in tests) restarts the timer;
// the worst case is a branch clearing up to a second early.
struct MainRoadTimer { const DeathRaceCar* car=nullptr;int route=-1;float time=0,distance=0; };
float& mainRoadTime(DeathRaceCar& c,int route,float d){
    static std::array<MainRoadTimer,8> timers;
    MainRoadTimer* slot=nullptr;
    for(auto& t:timers)if(t.car==&c){slot=&t;break;}
    if(!slot)for(auto& t:timers)if(!t.car){slot=&t;break;}
    if(!slot)slot=&timers[0];
    if(slot->car!=&c||slot->route!=route||std::fabs(d-slot->distance)>10){
        *slot={&c,route,0,d};
    }
    slot->distance=d;
    return slot->time;
}
// Snow shoulder drag, scaled by depth past the paved edge. Setting surface 2
// also engages the deep-snow drag/notice already in the drive and effects.
void shoulderDrag(DeathRaceCar& c,float depth,float dt){
    if(depth<=0||!c.grounded)return;
    c.surface=2;
    const float factor=std::exp(-dt*(.30f+.35f*std::min(depth,shoulderWidth)/shoulderWidth));
    c.speed*=factor;c.vel.x*=factor;c.vel.z*=factor;
}
bool pavedTurnout(float d,float side){
    // The flared entry/exit aprons are paved; do not snow-drag cars on them.
    for(const auto& r:routes())
        if(side*r.side>0&&((d>=r.begin-43&&d<=r.begin+branchEntryMeters)||
                           (d>=r.end-branchEntryMeters&&d<=r.end+43)))return true;
    return false;
}
}

void routeDrive(DeathRaceCar& c,const DeathRaceTrackPoint& road,float before,float& side,float& edge,float dt){
    (void)before;
    auto& id=c.rush.route;
    const float d=road.distance;
    const float mainSide=side;
    const float pavedEdge=road.halfWidth-1.55f;
    const bool forward=dot(c.vel,road.tangent)>2;
    if(id<0&&c.speed>4&&forward){
        // Forgiving entry: anywhere in the first 30 m past the mouth with the
        // car committed to the branch side (airborne counts), or anywhere
        // later while physically inside the branch corridor, so a car that
        // rejoins the branch road is never fought by the main-road clamp.
        // No exact gate-index test: a missed gate must not lock the branch.
        for(int i=0;i<routeCount;++i){
            const auto& lane=routes()[i];
            const float center=lane.side*lerpf(6.4f,lane.offset,spread(i,d));
            const bool mouth=d>=lane.begin&&d<=lane.begin+branchEntryMeters&&
                             side*lane.side>branchEntrySide;
            const bool corridor=d>lane.begin&&d<lane.end&&
                                std::fabs(side)>pavedEdge&&
                                std::fabs(side-center)<lane.halfWidth-.5f;
            if(mouth||corridor){id=i;break;}
        }
    }
    // Main-road limit: paved edge, then a 2.5 m soft shoulder, then clamp.
    // Near a branch mouth/exit the turnout apron widens the limit further so
    // committing or merging is never a sideways teleport.
    auto mainLimit=[&](){
        float limit=pavedEdge+shoulderWidth;
        for(const auto& r:routes())if(mainSide*r.side>0){
            const float away=std::max(r.begin-d,d-r.end);
            if(away>=0&&away<43)
                limit=std::max(limit,lerpf(9.4f,limit,smoothstepf(0,43,away)));
        }
        return limit;
    };
    if(id<0){
        edge=mainLimit();
        if(!pavedTurnout(d,mainSide))shoulderDrag(c,std::fabs(mainSide)-pavedEdge,dt);
        return;
    }
    const auto& lane=routes()[id];
    if(d<lane.begin||d>=lane.end){
        id=-1;edge=mainLimit();
        return;
    }
    const float u=spread(id,d);
    const float center=lane.side*lerpf(6.4f,lane.offset,u);
    const float relative=side-center;
    const float branchEdge=lerpf(2.75f,lane.halfWidth,u)-1.55f;
    // Ground branches get a narrow shoulder; elevated decks keep their clamp
    // so a car cannot float beside the roof/ridge. The entry/exit aprons are
    // at road height, so they keep a small shoulder for the merge.
    const float shoulder=routeHeight(id,d)>.4f?0.f:(id==roof||id==pass?.6f:1.f);
    edge=branchEdge+shoulder;
    if(relative*lane.side<0){
        if(routeHeight(id,d)<=.4f){
            // At road height there is no inner clamp: merging early crosses
            // the snow gap under drag and auto-clear ends the branch, rather
            // than an invisible wall sliding the car along the branch edge.
            edge=std::max(edge,std::fabs(relative));
        }else{
            // Elevated decks keep a guardrail, but it only pushes a car back
            // to the main shoulder, never all the way to the branch line.
            const float excess=std::max(0.f,std::fabs(mainSide)-(pavedEdge+shoulderWidth));
            edge=std::max(edge,std::fabs(relative)-excess);
        }
    }
    side=relative;
    // Drag only in the snow between/beside the roads: on either paved
    // surface (main road or branch) there is no shoulder penalty.
    if(std::fabs(relative)>branchEdge&&std::fabs(mainSide)>pavedEdge&&
       !pavedTurnout(d,mainSide))
        shoulderDrag(c,std::min(std::fabs(relative)-branchEdge,
                                std::fabs(mainSide)-pavedEdge),dt);
    // Back on the main road (inside the entry commit line) for over a second
    // ends the branch: main-road driving earns gate credit again instead of
    // stranding progress on a checkpoint the car will never cross.
    float& onMain=mainRoadTime(c,id,d);
    onMain=std::fabs(mainSide)<branchEntrySide?onMain+dt:0.f;
    if(onMain>1){
        id=-1;onMain=0;side=mainSide;edge=mainLimit();
    }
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
