#include "train_mode.h"
#include <algorithm>
#include <cmath>

namespace {
bool rosterMember(const TrainActor& a){return a.present&&a.id>0&&a.team>=0&&a.team<=1;}
bool nearControls(const TrainActor& a,float radius,float vertical){
    if(!rosterMember(a)||!a.alive||a.life<=0||a.protectedSpawn||!a.clearControlSight||
       !std::isfinite(a.pos.x)||!std::isfinite(a.pos.y)||!std::isfinite(a.pos.z))return false;
    const Vec3 d=a.pos-trainControlPosition();
    return std::fabs(d.y)<=vertical&&d.x*d.x+d.z*d.z<=radius*radius;
}
bool inputCurrent(const TrainActor& a,double clock){
    return a.holding&&a.holdLife==a.life&&std::isfinite(a.holdUntil)&&
        a.holdUntil>clock&&a.holdUntil-clock<=TRAIN_INPUT_LEASE+.051f;
}
}

TrainSection trainSectionAt(double seconds){
    if(!std::isfinite(seconds)||seconds<0)return TRAIN_OPEN;
    const double phase=std::fmod(seconds,120.0);
    if(phase>=16&&phase<38)return TRAIN_STATION;
    if(phase>=58&&phase<82)return TRAIN_TUNNEL;
    if(phase>=100&&phase<116)return TRAIN_BRIDGE;
    return TRAIN_OPEN;
}
const char* trainSectionName(int section){
    switch(section){case TRAIN_STATION:return "STATION PASS";case TRAIN_TUNNEL:return "TUNNEL";case TRAIN_BRIDGE:return "VIADUCT";default:return "OPEN COUNTRY";}
}
const char* trainOutcomeName(int result){
    switch(result){case TRAIN_BRAKED:return "EMERGENCY BRAKES ENGAGED";case TRAIN_CRASHED:return "DEAD-END IMPACT";
        case TRAIN_DIVERTED:return "SAFE ROUTE REACHED";case TRAIN_FORFEIT:return "OPPOSING TEAM DISCONNECTED";
        case TRAIN_ABORTED:return "MATCH ABORTED";default:return "TRAIN IN MOTION";}
}
void TrainMatch::reset(int newEpoch){*this=TrainMatch();epoch=std::max(0,newEpoch);}
void TrainMatch::finish(int team,int result){
    if(finished()||result<=TRAIN_NO_RESULT||result>TRAIN_ABORTED||team< -1||team>1||
       (result==TRAIN_ABORTED?team!=-1:team<0))return;
    winner=team;outcome=result;operatorId=-1;contested=false;resetProgress=0;
}
float TrainMatch::nextTunnel()const{
    const double phase=std::fmod(std::max(0.0,clock),120.0);
    return phase>=58&&phase<82?0.f:float(phase<58?58-phase:178-phase);
}
void TrainMatch::tick(float dt,const std::vector<TrainActor>& actors){
    if(finished()||!std::isfinite(dt)||dt<=0)return;
    bool roster[2]={false,false};
    for(const auto& a:actors)if(rosterMember(a))roster[a.team]=true;
    if(!started){
        if(!roster[0]||!roster[1])return;
        started=true;
    }
    // Bound the amount of work, and never let a stalled frame award interaction
    // time after the ten-minute deadline or after an input lease expires.
    double left=std::min(double(dt),double(TRAIN_ROUND_SECONDS));
    while(left>1e-7&&!finished()){
        const double remaining=double(TRAIN_ROUND_SECONDS)-clock;
        if(remaining<=1e-7){clock=TRAIN_ROUND_SECONDS;finish(routeArmed?1:0,routeArmed?TRAIN_CRASHED:TRAIN_DIVERTED);break;}
        double step=std::min({left,.05,remaining});
        const TrainActor* candidate[2]={nullptr,nullptr};bool nearby[2]={false,false};
        for(const auto& a:actors){
            if(nearControls(a,TRAIN_CONTEST_RADIUS,1.2f))nearby[a.team]=true;
            if(!nearControls(a,TRAIN_CONTROL_RADIUS,.8f)||!inputCurrent(a,clock))continue;
            auto*& chosen=candidate[a.team];
            if(!chosen||a.id==operatorId||(chosen->id!=operatorId&&a.id<chosen->id))chosen=&a;
        }
        contested=nearby[0]&&nearby[1];
        const TrainActor* active=contested?nullptr:candidate[0]?candidate[0]:candidate[1];
        if(active)step=std::min(step,std::max(0.0,double(active->holdUntil)-clock));
        if(step<1e-7){
            // Expiry exactly at a tick boundary must not create a zero-step
            // loop, nor continue the old interaction for one extra substep.
            active=nullptr;step=std::min({left,.05,remaining});
        }
        const float seconds=float(step);operatorId=active?active->id:-1;
        for(int team=0;team<2;team++)missingTeam[team]=roster[team]?0:missingTeam[team]+seconds;
        if(!roster[0]&&!roster[1]&&std::min(missingTeam[0],missingTeam[1])>=TRAIN_DISCONNECT_GRACE){finish(-1,TRAIN_ABORTED);break;}
        if(missingTeam[0]>=TRAIN_DISCONNECT_GRACE&&roster[1]){finish(1,TRAIN_FORFEIT);break;}
        if(missingTeam[1]>=TRAIN_DISCONNECT_GRACE&&roster[0]){finish(0,TRAIN_FORFEIT);break;}

        if(active&&active->team==0){
            unattended=0;resetProgress=0;
            brake=std::min(1.f,brake+seconds/TRAIN_BRAKE_SECONDS);
            const float milestone=std::floor((brake+.000001f)*4.f)*.25f;
            latched=std::max(latched,std::min(1.f,milestone));
            brake=std::max(brake,latched);
            if(!routeArmed)routeProgress=0;
        }else{
            unattended+=seconds;
            // Losing contact costs only unlatched work. A five-second active
            // Red reset is faster than passive pressure loss after two seconds.
            if(unattended>2.f)brake=std::max(latched,brake-seconds*.025f);
            if(active&&active->team==1){
                if(!routeArmed){
                    routeProgress=std::min(1.f,routeProgress+seconds/TRAIN_ARM_SECONDS);
                    if(routeProgress>=1.f-.000001f){routeProgress=1;routeArmed=true;}
                    resetProgress=0;
                }else if(brake>latched+.00001f){
                    resetProgress=std::min(1.f,resetProgress+seconds/TRAIN_RESET_SECONDS);
                    if(resetProgress>=1.f-.000001f){brake=latched;resetProgress=0;}
                }else resetProgress=0;
            }else{resetProgress=0;if(!routeArmed)routeProgress=0;}
        }
        clock=std::min(double(TRAIN_ROUND_SECONDS),clock+step);left-=step;
        // A completed brake application at exactly 600 s beats the crash. Any
        // unfinished application loses; there is no undocumented overtime.
        if(brake>=1.f-.000001f){brake=latched=1;finish(0,TRAIN_BRAKED);}
        else if(clock>=TRAIN_ROUND_SECONDS-1e-7){clock=TRAIN_ROUND_SECONDS;finish(routeArmed?1:0,routeArmed?TRAIN_CRASHED:TRAIN_DIVERTED);}
    }
}
