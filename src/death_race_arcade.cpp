#include "death_race_arcade.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

namespace {
using raceArcade::running;
Vec3 rightOf(const DeathRaceTrackPoint& road){return {-road.tangent.z,0,road.tangent.x};}
void cue(DeathRaceCar& c,int kind){
    c.arcade.cue=kind;
    ++c.arcade.serial;
}
void burst(DeathRaceCar& c,int kind,float seconds){
    if(c.arcade.jam>0)return;
    c.arcade.burst=std::max(c.arcade.burst,seconds);
    cue(c,kind);
}
float crossing(const DeathRaceTrackPoint& road,Vec3 from,Vec3 to){
    const float a=dot(from-road.pos,road.tangent),b=dot(to-road.pos,road.tangent);
    return a<=0 && b>0 ? -a/(b-a) : -1.f;
}
}

// Host and HUD use the same race clock. No dependency on local wall time or RNG.
DeathRaceWindow deathRaceWindow(int epoch,float time){
    constexpr float cycle=raceArcade::quietTime+raceArcade::eventTime;
    const int period=int(time/cycle);
    const float elapsed=time-cycle*period;
    const int current=(epoch%3+period)%3;
    if(elapsed<raceArcade::quietTime)return {DR_NORMAL,DR_FRENZY+current,raceArcade::quietTime-elapsed};
    return {DR_FRENZY+current,DR_FRENZY+(current+1)%3,cycle-elapsed};
}

bool deathRaceFork(int gate){return gate>=0 && gate%5==2;}
DeathRaceTrackPoint deathRaceHoop(int ramp){
    auto road=deathRaceTrackAt(deathRaceTrackLength()*(ramp?.71f:.18f)+34.f);
    road.pos.y+=1.85f;
    return road;
}

// Both seats spend the same car's charge. The host checks the seat and the
// target again on receipt so a swap, wreck or lost opponent cannot spend it.
bool DeathRaceState::use(int id,int action){
    if(action==DR_EXCHANGE)return swap(id);
    const int t=teamOf(id);
    if(action==DR_HORN||action==DR_TAUNT){
        if(t<0||phase==DR_WAITING||cars[t].shout>0)return false;
        auto& car=cars[t];car.shout=action==DR_HORN?.6f:2.5f;
        if(action==DR_HORN)car.horns=(car.horns+1)&63;else{car.taunts=(car.taunts+1)&63;car.tauntBy=id;}
        ++event;return true;
    }
    if(t<0 || phase!=DR_RACING)return false;
    auto& c=cars[t];
    auto& a=c.arcade;
    if(!running(c) || c.swap>0 || (id==c.gunner && !c.gunnerAlive))return false;
    if(action==DR_GRAPPLE||action==DR_OIL)return circuit::deploy(*this,t,id,action);
    if(action==DR_PULSE){
        int target=-1;
        for(int u=0;u<carCount;++u)if(u!=t&&(carCount==2||cars[u].driver)&&raceArcade::pulseTarget(c,cars[u])&&
            (target<0||length2(cars[u].pos-c.pos)<length2(cars[target].pos-c.pos)))target=u;
        if(a.pulseCooldown>0 || target<0)return false;
        a.pulseCooldown=raceArcade::pulseRecharge;
        cars[target].arcade.warning=raceArcade::warningTime;cars[target].arcade.pulseFrom=int(&c-&cars[0]);
        cue(c,DR_PULSE_SENT);
    }else if(action==DR_GUARD){
        if(a.guardCooldown>0 || c.shield>0)return false;
        a.guardCooldown=raceArcade::guardRecharge;
        for(int u=0;u<carCount;++u)if(u!=t&&(carCount==2||(cars[u].rush.hook>0&&circuit::hookRival(*this,u)==t)))cars[u].rush.hook=0;
        c.shield=raceArcade::guardTime;
        cue(c,DR_GUARDED);
    }else return false;
    ++event;
    return true;
}

void DeathRaceState::arcadeTick(float dt,const std::array<DeathRaceInput,MAX_CARS>& inputs){
    // Sample both cars before moving either. Checkpoint progress accounts for
    // laps and prevents a shortcut or the start line from reversing the gap.
    std::array<float,MAX_CARS> progress={};std::array<int,MAX_CARS> ahead={};
    for(int t=0;t<carCount;++t){progress[t]=deathRaceProgress(cars[t]);ahead[t]=rivalOf(t);}
    const auto window=circuit::window(*this);
    for(int t=0;t<carCount;++t){
        auto& c=cars[t];
        auto& a=c.arcade;
        const auto& other=cars[ahead[t]];
        const auto& in=inputs[t];
        a.trackEvent=window.active;
        const float recharge=dt*(c.rush.finalLap?2:1);
        a.pulseCooldown=std::max(0.f,a.pulseCooldown-recharge);
        a.guardCooldown=std::max(0.f,a.guardCooldown-recharge);
        for(float* clock:{&a.burst,&a.draftLock,&a.jam})
            *clock=std::max(0.f,*clock-dt);
        if(!running(c)){
            a.burst=a.draft=a.warning=a.pursuit=0;
            c.driftTime=0;
            continue;
        }
        if(a.warning>0){
            a.warning=std::max(0.f,a.warning-dt);
            if(a.warning==0){
                bool close=false;
                for(int u=0;u<carCount;++u)close|=u!=t&&(a.pulseFrom<0||u==a.pulseFrom)&&running(cars[u])&&length2(cars[u].pos-c.pos)<=raceArcade::escapeRange*raceArcade::escapeRange;
                if(!close)cue(c,DR_ESCAPED);
                else if(c.shield>0 || c.protect>0)burst(c,DR_COUNTER,1.35f);
                else{
                    a.jam=raceArcade::jamTime;
                    a.burst=0;
                    cue(c,DR_JAMMED);
                }
                ++event;
            }
        }

        const float gap=progress[ahead[t]]-progress[t];
        const auto road=deathRaceProject(c.pos);
        const bool chasing=other.driver && gap>0 && in.throttle>.1f && !in.brake &&
            dot(road.tangent,Vec3(-std::sin(c.yaw),0,-std::cos(c.yaw)))>.45f;
        // A small gap should already feel recoverable. Long gaps still need
        // actual driving. Never slow the leader or change a car's position.
        a.pursuit=chasing ? .32f*smoothstepf(0,12,gap)+.68f*smoothstepf(12,125,gap) : 0;
        const Vec3 delta=other.pos-c.pos;
        const float along=dot(delta,road.tangent);
        const bool drafting=chasing && running(other) && a.draftLock<=0 && a.jam<=0 &&
            gap<36 && along>5 && along<36 && std::fabs(dot(delta,rightOf(road)))<2.6f &&
            dot(c.vel,road.tangent)>10 && dot(other.vel,road.tangent)>10;
        a.draft=clampf(a.draft+(drafting?dt:-dt*1.8f)/config.draftSeconds,0,1);
        if(a.draft>=1){
            a.draft=0;
            a.draftLock=5;
            burst(c,DR_SLINGSHOT,1.9f);
        }
        if(c.drifting && !in.brake && in.throttle>.1f && c.grounded && c.driftTime>=raceArcade::driftThreshold){
            burst(c,DR_DRIFT_EXIT,std::min(raceArcade::maxBurst,.8f+c.driftTime));
            c.driftTime=0;
        }
    }
}

void DeathRaceState::arcadeCross(int team,Vec3 old,int gate){
    auto& c=cars[team];
    if(!running(c))return;
    auto& a=c.arcade;
    if(gate==0)a.ringMask=0;
    if(c.rush.route>=0)return;
    if(deathRaceFork(gate)){
        const auto road=deathRaceTrackAt(gate*deathRaceTrackLength()/DEATH_RACE_GATES);
        const float u=crossing(road,old,c.pos);
        if(u>=0){
            const float side=dot(lerp(old,c.pos,u)-road.pos,rightOf(road));
            if(side<0)burst(c,DR_FAST_LANE,1.85f);
            else{
                c.health=std::min(config.health,c.health+config.repairHealth*.5f);
                *std::min_element(c.tires.begin(),c.tires.end())=config.tireHealth;
                cue(c,DR_SERVICE);
            }
        }
    }
    if(gate>=0 && a.trackEvent==DR_MOON && c.grounded && c.speed>8 && c.finishAt<0){
        c.grounded=false;
        c.vel.y=5.8f;
    }
    if(c.grounded)return;
    // Sweep the centre of the body through the hoop plane. The host checks
    // checkpoint order, direction and a per-lap bit even after manual recovery.
    for(int i=0;i<2;++i){
        if(a.ringMask&(1<<i))continue;
        const auto hoop=deathRaceHoop(i);
        if(c.passed%DEATH_RACE_GATES!=int(hoop.distance*DEATH_RACE_GATES/deathRaceTrackLength()))continue;
        const float u=crossing(hoop,old,c.pos);
        if(u<0)continue;
        const Vec3 offset=lerp(old,c.pos,u)+Vec3(0,1.15f,0)-hoop.pos;
        const float x=dot(offset,rightOf(hoop));
        if(x*x+offset.y*offset.y>1.95f*1.95f)continue;
        a.ringMask|=1<<i;
        c.nitro=std::min(config.nitroCapacity,c.nitro+15.f);
        burst(c,DR_RING,1.6f);
        ++event;
    }
}
