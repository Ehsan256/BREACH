#include "death_race_hazards.h"
#include "death_race_arcade.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

namespace hazard {
namespace {
float wrap(float d,float len){d=std::fmod(d,len);return d<0?d+len:d;}
}
const Trap& trap(int index){
    // Main-road stretches clear of ramps, crossings, forks and boost pads.
    static const Trap traps[DeathRaceState::TRAPS]={
        {.225f,1,ROCKSLIDE,"ROCKSLIDE"},{.50f,-1,WATER_TOWER,"WATER TOWER"},{.935f,1,DYNAMITE,"DYNAMITE"}};
    return traps[std::max(0,std::min(DeathRaceState::TRAPS-1,index))];
}
bool enabled(const DeathRaceState&){return circuit::def().hazards;}
DeathRaceTrackPoint zone(int index){return deathRaceTrackAt(deathRaceTrackLength()*trap(index).fraction);}
Vec3 trigger(int index){
    const auto road=zone(index);
    return road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(trap(index).side*(road.halfWidth+3.6f))+Vec3(0,3.2f,0);
}
bool armed(const DeathRaceState& s,int i){return enabled(s)&&i>=0&&i<DeathRaceState::TRAPS&&s.trapAt[i]<0&&!s.trapSpent[i];}
bool active(const DeathRaceState& s,int i){
    if(!enabled(s)||s.trapAt[i]<0)return false;
    const float age=s.time-s.trapAt[i];return age>=warnSeconds&&age<warnSeconds+activeSeconds;
}
Vec3 boulder(int i,int j){
    const auto road=zone(i);
    const Vec3 right(-road.tangent.z,0,road.tangent.x);
    // Staggered against the two edges; the middle of the road stays open.
    return road.pos+road.tangent*((j-2.5f)*4.7f)+right*((j%2?1.f:-1.f)*road.halfWidth*.62f)+Vec3(0,.45f,0);
}
bool collapsed(const DeathRaceState& s){return s.finalAt>=0&&s.time>=s.finalAt+collapseDelay;}
int debris(const DeathRaceState& s,std::array<Vec3,DEBRIS_MAX>& out){
    int n=0;
    for(int i=0;i<DeathRaceState::TRAPS;++i)
        if(active(s,i)&&trap(i).kind==ROCKSLIDE)for(int j=0;j<BOULDERS;++j)out[n++]=boulder(i,j);
    if(!collapsed(s))return n;
    const float length=deathRaceTrackLength();
    int k=0;
    for(float u:{.205f,.46f,.90f}){
        for(int side:{-1,1}){
            const auto road=deathRaceTrackAt(length*u+side*4.f);
            out[n++]=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*(side*(road.halfWidth-1.4f))+Vec3(0,.45f,0);
        }
        ++k;
    }
    const auto& lane=circuit::routes()[circuit::timber];
    const auto mouth=circuit::branch(circuit::timber,lane.begin+24);
    for(int j=-1;j<=1;++j)out[n++]=mouth.pos+Vec3(-mouth.tangent.z,0,mouth.tangent.x)*(j*1.9f)+Vec3(0,.45f,0);
    return n;
}
bool debrisHit(const DeathRaceState& s,const Vec3& p,float radius){
    std::array<Vec3,DEBRIS_MAX> rocks;
    const int n=debris(s,rocks);const float reach=(radius+debrisRadius)*(radius+debrisRadius);
    for(int i=0;i<n;++i){const float x=p.x-rocks[i].x,z=p.z-rocks[i].z;
        if(std::fabs(p.y-rocks[i].y)<1.8f&&x*x+z*z<reach)return true;}
    return false;
}
int ray(const DeathRaceState& s,const Vec3& origin,const Vec3& dir,float maxT,float& hit){
    int best=-1;float near=maxT;
    for(int i=0;i<DeathRaceState::TRAPS;++i){
        if(!armed(s,i))continue;
        const Vec3 to=trigger(i)-origin;const float along=dot(to,dir);
        const float miss=length2(to)-along*along;
        if(along<=0||miss>triggerRadius*triggerRadius)continue;
        const float t=std::max(0.f,along-std::sqrt(std::max(0.f,triggerRadius*triggerRadius-miss)));
        if(t<near){near=t;best=i;}
    }
    if(best>=0)hit=near;
    return best;
}
float stormHead(float time){const float n=deathRaceTrackLength();return wrap(n*.5f+time*stormSpeed,n);}
bool inStorm(float time,float lapDistance){
    return wrap(stormHead(time)-lapDistance,deathRaceTrackLength())<stormLength;
}
}

bool DeathRaceState::triggerTrap(int index,int actor){
    const int team=teamOf(actor);
    if(phase!=DR_RACING||!weaponsLive(team)||!hazard::armed(*this,index))return false;
    trapAt[index]=time;trapHits[index]=0;
    int lead=0;for(int t=0;t<carCount;++t)lead=std::max(lead,cars[t].passed);
    trapLap[index]=lead/DEATH_RACE_GATES;
    ++event;return true;
}

void DeathRaceState::hazardTick(float dt){
    if(!hazard::enabled(*this))return;
    int lead=0;for(int t=0;t<carCount;++t)lead=std::max(lead,cars[t].passed);
    const int leaderLap=lead/DEATH_RACE_GATES;
    for(int t=0;t<carCount;++t){auto& c=cars[t];
        if(raceArcade::running(c)&&hazard::inStorm(time,deathRaceProject(c.pos).distance))
            c.nitro=std::min(config.nitroCapacity,c.nitro+hazard::stormCharge*dt);
    }
    for(int i=0;i<TRAPS;++i){
        if(trapAt[i]<0){
            if(trapSpent[i]&&leaderLap>trapLap[i]){trapSpent[i]=false;++event;}   // re-armed for the new lap
            continue;
        }
        const float age=time-trapAt[i];
        if(age>=hazard::warnSeconds+hazard::activeSeconds){trapAt[i]=-1;trapSpent[i]=true;++event;continue;}
        if(age<hazard::warnSeconds)continue;
        const auto zone=hazard::zone(i);
        for(int t=0;t<carCount;++t){
            auto& c=cars[t];
            if((trapHits[i]&(1<<t))||!raceArcade::running(c)||c.protect>0||c.rush.route>=0)continue;
            const Vec3 offset=c.pos-zone.pos;
            const float along=dot(offset,zone.tangent),side=dot(offset,Vec3(-zone.tangent.z,0,zone.tangent.x));
            if(std::fabs(along)>hazard::zoneHalf||std::fabs(side)>zone.halfWidth+2)continue;
            trapHits[i]|=1<<t;++event;
            const auto kind=hazard::trap(i).kind;
            float keep=.45f;
            if(kind==hazard::ROCKSLIDE)damage(t,config.health*.14f,0);
            else if(kind==hazard::WATER_TOWER){c.rush.skid=side<0?-1.45f:1.45f;keep=.9f;}
            else{damage(t,config.health*.10f,0);c.arcade.burst=0;c.arcade.jam=std::max(c.arcade.jam,2.f);keep=.7f;}
            c.speed*=keep;c.vel.x*=keep;c.vel.z*=keep;
        }
    }
}
