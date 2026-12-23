#include "death_race_rush.h"
#include "death_race_arcade.h"
#include <algorithm>
#include <cmath>

namespace circuit {
DeathRaceWindow window(const DeathRaceState& s){
    if(s.finalAt<0)return deathRaceWindow(s.epoch,s.time);
    // Change the speed of the quiet part of the clock without interrupting
    // the event already on screen when the first car starts its last lap.
    constexpr float quiet=raceArcade::quietTime,active=raceArcade::eventTime;
    constexpr float cycle=quiet+active,fast=quiet*.5f+active;
    const int period=int(s.finalAt/cycle);
    const float elapsed=s.finalAt-period*cycle;
    const float scaled=elapsed-std::min(quiet,elapsed)*.5f+s.time-s.finalAt;
    const int n=int(scaled/fast);
    const float phase=scaled-n*fast;
    const float clock=(period+n)*cycle+phase+std::min(quiet*.5f,phase);
    auto w=deathRaceWindow(s.epoch,clock);
    if(w.active==DR_NORMAL)w.seconds*=.5f;
    return w;
}
namespace {
bool hookable(const DeathRaceState& s,int team,int rival){
    const auto& c=s.cars[team];const auto& other=s.cars[rival];
    const auto delta=other.pos-c.pos;
    const float gap=deathRaceProgress(other)-deathRaceProgress(c);
    if(!raceArcade::running(c)||!raceArcade::running(other)||other.shield>0||other.protect>0||
       c.rush.route!=other.rush.route||gap<6||gap>hookRange+5||length2(delta)>hookRange*hookRange||
       dot(delta,Vec3(-std::sin(c.yaw),0,-std::cos(c.yaw)))<5)return false;
    if(c.rush.route<0)for(int i=0;i<def().crossings;++i){
        const auto tr=train(i,s.time);
        if(tr.blocked&&dot(c.pos-tr.rail.pos,tr.rail.tangent)<0&&dot(other.pos-tr.rail.pos,tr.rail.tangent)>0)return false;
    }
    return true;
}
}
int hookRival(const DeathRaceState& s,int team){
    int best=-1;
    for(int u=0;u<s.carCount;++u)if(u!=team&&hookable(s,team,u)&&
        (best<0||deathRaceProgress(s.cars[u])<deathRaceProgress(s.cars[best])))best=u;
    return best;
}
bool hookTarget(const DeathRaceState& s,int team){return hookRival(s,team)>=0;}
bool deploy(DeathRaceState& s,int team,int actor,int action){
    auto& c=s.cars[team];auto& r=c.rush;
    if(action==DR_GRAPPLE){
        if((c.gunner&&c.gunner!=actor)||r.hookCooldown>0||!hookTarget(s,team))return false;
        r.hook=hookSeconds;r.hookCooldown=hookRecharge;
    }else if(action==DR_OIL){
        if(r.oils<=0||r.oilCooldown>0||!c.grounded||c.speed<6)return false;
        auto& slot=r.slicks[r.slicks[0].life<=r.slicks[1].life?0:1];
        slot.pos=c.pos+Vec3(std::sin(c.yaw),0,std::cos(c.yaw))*3.3f;
        const auto road=deathRaceProject(slot.pos);
        slot.pos.y=r.route<0?road.pos.y:routeHeight(r.route,road.distance);
        slot.life=oilSeconds;
        --r.oils;r.oilCooldown=oilWait;
    }else return false;
    ++s.event;
    return true;
}


namespace {
float wrapDelta(float delta,float length){
    delta=std::fmod(delta,length);
    if(delta<-length*.5f)delta+=length;
    if(delta>length*.5f)delta-=length;
    return delta;
}
Vec3 flat(Vec3 v){v.y=0;return v;}
}
float resetCooldownLeft(const DeathRaceState& s,int team){
    if(team<0||team>=s.carCount)return 0;
    return std::max(0.f,s.cars[team].rush.resetCd);
}

Guidance guidance(const DeathRaceState& s,int team){
    Guidance g;
    if(team<0||team>=s.carCount)return g;
    const auto& c=s.cars[team];
    const float length=deathRaceTrackLength(),leg=length/DEATH_RACE_GATES;
    const auto road=deathRaceProject(c.pos);
    int gate=(c.passed+1)%DEATH_RACE_GATES;
    float distance=wrapDelta(gate*leg-road.distance,length);
    g.missed=distance<-10;
    // Stranded past a gate plane: point at the following gate, which
    // the tick auto-credits, instead of back at the missed plane.
    if(distance<-leg*.5f){gate=(gate+1)%DEATH_RACE_GATES;distance+=leg;}
    const auto point=deathRaceTrackAt(gate*leg);
    g.gate=gate;g.distance=distance;
    g.gatePos=c.rush.route>=0?branch(c.rush.route,point.distance).pos:point.pos;
    const Vec3 to=flat(g.gatePos-c.pos);
    g.heading=length2(to)>.01f?std::remainder(std::atan2(-to.x,-to.z)-c.yaw,2*PI):0.f;
    g.wrongWay=s.phase==DR_RACING&&c.respawn<=0&&std::fabs(c.speed)>4&&
               dot(flat(c.vel),road.tangent)<-3.5f;
    g.cooldown=resetCooldownLeft(s,team);
    g.canReset=s.phase==DR_RACING&&c.driverAlive&&c.respawn<=0&&c.finishAt<0&&
               g.cooldown<=0&&std::fabs(c.speed)<8;
    return g;
}


bool fairReset(DeathRaceState& s,int team){
    auto& c=s.cars[team];
    if(s.phase!=DR_RACING||!c.driverAlive||c.respawn>0||c.finishAt>=0)return false;
    if(std::fabs(c.speed)>=8)return false;
    if(c.rush.resetCd>0){c.recover=0;return false;}
    c.rush.resetCd=resetCooldown;
    const float length=deathRaceTrackLength(),leg=length/DEATH_RACE_GATES;
    // Placed at min(progress, next gate - 15 m): a reset can recover the road
    // but can never gain progress or skip the gate it was stuck before.
    const float place=std::min(deathRaceProgress(c),(c.passed+1)*leg-15.f);
    const auto road=deathRaceTrackAt(std::max(c.passed*leg,place));
    c.pos=road.pos+Vec3(-road.tangent.z,0,road.tangent.x)*s.laneOffset(team);
    c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
    c.speed=resetRollingSpeed;c.vel=road.tangent*resetRollingSpeed;
    c.steer=c.pitch=c.roll=0;c.grounded=true;
    c.recover=0;c.boosting=c.drifting=c.braking=false;
    c.airTime=c.airDistance=c.landing=0;
    c.acceleratorPedal=c.brakePedal=0;
    c.arcade.draft=c.arcade.burst=c.arcade.pursuit=c.driftTime=0;
    c.rush.route=-1;c.rush.hook=c.rush.skid=0;c.rush.trainStop=false;
    c.protect=std::max(c.protect,resetProtect);
    ++c.event;++s.event;
    return true;
}

const std::array<BoostPad,4>& boostPads(){
    static std::array<BoostPad,4> sets[circuitCount];
    static bool ready[circuitCount]={};
    const int id=active();auto& pads=sets[id];
    if(!ready[id]){
        // Main-road pads opposite the branch side at each stretch, clear of
        // gates, forks, ramps, rail crossings and pickups.
        pads=def().pads;
        for(auto& pad:pads)pad.distance*=deathRaceTrackLength();
        ready[id]=true;
    }
    return pads;
}

void hazards(DeathRaceState& s,int team,Vec3 previous){
    auto& car=s.cars[team];auto& r=car.rush;
    if(!raceArcade::running(car))return;
    if(r.route<0&&car.grounded&&car.speed>8&&car.arcade.burst<=0&&car.arcade.jam<=0){
        // Boost pads reuse the split-gate burst (same cue, notice and wire
        // timer): crossing the pad plane in its lane grants the burst once.
        float side=0;
        const float now=deathRaceProject(car.pos,&side).distance;
        const float length=deathRaceTrackLength();
        const float was=deathRaceProject(previous).distance;
        const float advance=wrapDelta(now-was,length);
        if(advance>0)for(const auto& pad:boostPads()){
            float toPad=std::fmod(pad.distance-was,length);
            if(toPad<0)toPad+=length;
            if(toPad>0&&toPad<=advance&&std::fabs(side-pad.side)<1.7f){
                car.arcade.burst=1.25f;car.arcade.cue=DR_FAST_LANE;
                ++car.arcade.serial;++s.event;
                break;
            }
        }
    }
    if(r.route==timber){
        const float d=deathRaceProject(car.pos).distance;
        for(int i=0;i<3;++i){
            const int bit=1<<i;
            if((r.planks&bit)||d<routes()[timber].begin+68+i*58)continue;
            r.planks|=bit;
            for(int u=0;u<s.carCount;++u)if(u!=team&&s.cars[u].passed/DEATH_RACE_GATES==car.passed/DEATH_RACE_GATES)s.cars[u].rush.planks|=bit;
            car.speed*=.965f;++s.event;
        }
    }
    if(r.route<0)for(int i=0;i<def().crossings;++i){
        const auto tr=train(i,s.time);
        if(!tr.blocked||length2(car.pos-tr.rail.pos)>25*25)continue;
        const auto dir=tr.rail.tangent;
        const float old=dot(previous-tr.rail.pos,dir),now=dot(car.pos-tr.rail.pos,dir);
        if((old<=0&&now> -6)||(old>0&&now<6)){
            // The barrier closes just before the nose reaches the road. A
            // car already on the rails is cleared onto the nearest side.
            car.pos+=dir*((old<=0?-6.f:6.f)-now);
            car.vel={};car.speed=0;car.boosting=false;car.braking=true;
            if(!r.trainStop)++s.event;
            r.trainStop=true;
        }
    }
    if(!car.grounded||car.protect>0||car.shield>0||r.skid!=0)return;
    const auto step=car.pos-previous;
    for(int u=0;u<s.carCount;++u)if(u!=team)for(auto& slick:s.cars[u].rush.slicks)if(slick.life>0){
        const float u=clampf(dot(slick.pos-previous,step)/std::max(.001f,length2(step)),0,1);
        const Vec3 delta=lerp(previous,car.pos,u)-slick.pos;
        if(std::fabs(delta.y)>1.1f||delta.x*delta.x+delta.z*delta.z>2.55f*2.55f)continue;
        const float side=dot(delta,Vec3(std::cos(car.yaw),0,-std::sin(car.yaw)));
        r.skid=side<0?-1.45f:1.45f;
        slick.life=0;car.speed*=.92f;car.driftTime=0;++s.event;
        break;
    }
}

static float nextPotato(const DeathRaceState& s){
    unsigned seed=unsigned(s.epoch)*2654435761u+unsigned(s.potato.blasts+1)*2246822519u;
    seed^=seed>>16;
    return s.time+(s.finalAt<0?20.f:12.f)+float(seed%1000)*.009f;
}
}

void DeathRaceState::rushGate(int team){
    auto& c=cars[team];
    if(c.passed%DEATH_RACE_GATES==0&&c.finishAt<0){
        c.rush.oils=2;c.rush.planks=0;
    }
    if(finalAt<0&&c.passed>=(config.laps-1)*DEATH_RACE_GATES){
        finalAt=time;
        for(auto& car:cars)car.rush.finalLap=true;
        if(potato.next>time+16)potato.next=time+16;
        ++event;
    }
}

void DeathRaceState::rushTick(float dt){
    if(config.laps==1&&finalAt<0)rushGate(0);
    for(int t=0;t<carCount;++t){
        auto& c=cars[t];auto& r=c.rush;
        const float recharge=dt*(r.finalLap?2:1);
        r.hookCooldown=std::max(0.f,r.hookCooldown-recharge);
        r.oilCooldown=std::max(0.f,r.oilCooldown-recharge);
        r.revenge=std::max(0.f,r.revenge-dt);
        r.resetCd=std::max(0.f,r.resetCd-dt);
        for(auto& slot:r.slicks)slot.life=std::max(0.f,slot.life-dt);
        if(r.hook>0){
            const int hooked=circuit::hookRival(*this,t);
            const auto& rival=cars[hooked>=0?hooked:rivalOf(t)];
            const bool dodged=std::fabs(rival.steer)>.77f&&rival.speed>12;
            r.hook=std::max(0.f,r.hook-dt);
            if(dodged||hooked<0)r.hook=0;
            if(r.hook>0){
                const Vec3 right(std::cos(c.yaw),0,-std::sin(c.yaw));
                // Pull laterally toward the moving target without rotating
                // the driver's camera or overriding their steering input.
                c.vel+=right*(clampf(dot(rival.pos-c.pos,right)*1.6f,-8,8)*dt);
            }
            if(r.hook==0)++event;
        }
        if(r.trainStop){
            bool closed=false;
            for(int i=0;i<circuit::def().crossings;++i){
                const auto tr=circuit::train(i,time);
                closed|=tr.blocked&&length2(c.pos-tr.rail.pos)<12*12;
            }
            if(!closed)r.trainStop=false;
        }
    }
}

void DeathRaceState::rushContact(float dt,bool contact){
    auto& p=potato;
    const bool enter=contact&&!p.touching;
    p.touching=contact;
    if(p.carrier<0){
        if(p.next==0)p.next=circuit::nextPotato(*this);
        if(time<p.next)return;
        int first=-1,second=-1;
        for(int t=0;t<carCount;++t){
            if(!raceArcade::running(cars[t])||cars[t].protect>0){if(carCount==2)return;continue;}
            const float value=deathRaceProgress(cars[t]);
            if(first<0||value>deathRaceProgress(cars[first])){second=first;first=t;}
            else if(second<0||value>deathRaceProgress(cars[second]))second=t;
        }
        if(second<0||deathRaceProgress(cars[first])-deathRaceProgress(cars[second])<1)return;
        p.carrier=first;p.fuse=circuit::hotSeconds;p.health=DEATH_RACE_POTATO_HEALTH;p.lock=0;++event;
        return;
    }
    if(cars[p.carrier].respawn>0||!cars[p.carrier].driver){
        p.carrier=-1;p.fuse=p.lock=0;p.next=circuit::nextPotato(*this);++event;
        return;
    }
    p.lock=std::max(0.f,p.lock-dt);
    p.fuse=std::max(0.f,p.fuse-dt);
    const int next=carCount==2?1-p.carrier:contactCar;
    if(next>=0&&p.fuse>0&&enter&&p.lock<=0&&cars[next].protect<=0&&cars[next].respawn<=0&&cars[next].driver){
        p.carrier=next;p.lock=1;++event;
    }
    if(p.fuse<=0){
        const int team=p.carrier;
        auto& c=cars[team];
        c.nitro=0;c.boosting=false;c.arcade.burst=0;
        damage(team,config.health*.18f,0,DR_BODY,DR_DMG_POTATO);
        p.lastBlast=team;++p.blasts;p.carrier=-1;p.lock=0;p.next=circuit::nextPotato(*this);++event;
    }
}

bool DeathRaceState::rayPotato(int actor,const DeathRaceCar& car,const Vec3& origin,const Vec3& dir,float maximum,float& hit)const{
    const int team=teamOf(actor);
    if(phase!=DR_RACING||team<0||potato.carrier!=team||car.respawn>0)return false;
    const Vec3 to=deathRaceTransform(car).transformPoint(deathRacePotatoLocal())-origin;
    const float along=dot(to,dir),miss=length2(to)-along*along,radius=DEATH_RACE_POTATO_RADIUS*DEATH_RACE_POTATO_RADIUS;
    if(along<=0||miss>radius)return false;
    const float at=std::max(0.f,along-std::sqrt(std::max(0.f,radius-miss)));
    if(at>=maximum)return false;
    hit=at;return true;
}
bool DeathRaceState::shootPotato(int actor,float amount){
    const int team=teamOf(actor);
    if(phase!=DR_RACING||!weaponsLive(team)||potato.carrier!=team||cars[team].respawn>0||!std::isfinite(amount)||amount<=0)return false;
    potato.health=std::max(0.f,potato.health-amount);
    if(potato.health==0){potato.carrier=-1;potato.fuse=potato.lock=0;potato.next=circuit::nextPotato(*this);++event;}
    return true;
}
