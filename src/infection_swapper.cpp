#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// The Swapper trades places with a random human, anywhere on the map, after a one
// second wind-up. Only a human with company can be taken. Host decides; both
// bodies move through infectionWarp.
namespace {
bool living(const PvpPlayer* p){return p&&p->present&&p->connected&&p->alive&&p->health>0;}
constexpr float SWAPPED_SHOWN=1.2f;
}

bool Game::infectionSwapEligible(int id) const {
    const auto* target=pvpm.find(id);
    if(!living(target)||target->team!=INFECTION_SURVIVOR||pvpm.isProtected(id)||
       infectionMindControlled(id)||!infectionWarpPoseAllowed(id))return false;
    const Vec3 at=infectionHostBody(id);
    for(const auto& p:pvpm.pl)if(p.id!=id&&living(&p)&&p.team==INFECTION_SURVIVOR&&
        length2(infectionHostBody(p.id)-at)<INFECTION_SWAP_GROUP*INFECTION_SWAP_GROUP)return true;
    return false;
}

bool Game::infectionSwapAction(int id,int epoch,int life,int request){
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||
       epoch!=pvpm.epoch||request<1||request>1000000)return false;
    auto* actor=pvpm.find(id); // bots have no network peer
    if(!living(actor)||actor->life!=life||actor->team!=INFECTION_INFECTED||actor->infection.kind!=INFECTION_SWAPPER||
       pvpm.infectionStunned(id))return false;
    auto& s=actor->infection.swap;
    if(request<=s.request)return false;
    s.request=request;
    if(s.life!=life){s.life=life;s.used=0;s.until=0;}
    if(s.until>0){infectionBroadcastState();return false;}
    auto finish=[&](int result){s.result=result;s.doneAt=pvpm.t;infectionBroadcastState();return false;};
    if(s.used>=INFECTION_SWAP_CHARGES)return finish(ISW_SPENT);
    if(pvpm.t<s.ready)return finish(ISW_WAIT);
    if(pvpm.isProtected(id))return finish(ISW_PROTECTED);
    std::vector<int> open;
    for(const auto& p:pvpm.pl)if(infectionSwapEligible(p.id))open.push_back(p.id);
    if(open.empty())return finish(ISW_NO_TARGET);
    const int targetId=open[std::min(open.size()-1,size_t(rndRange(0,1)*open.size()))];
    const auto* target=pvpm.find(targetId);
    ++s.serial;s.target=targetId;s.targetLife=target->life;s.result=ISW_WINDUP;
    s.at=pvpm.t;s.until=pvpm.t+INFECTION_SWAP_WINDUP;s.doneAt=0;
    s.from=infectionHostBody(id);s.to=infectionHostBody(targetId);
    infectionBroadcastState();return true;
}

void Game::infectionSwapUpdate(){
    if(!net.isHost()||!infectionOn())return;
    const bool active=!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE;
    for(auto& actor:pvpm.pl){
        auto& s=actor.infection.swap;
        if(s.until<=0)continue;
        // A cancelled wind-up keeps its charge and only costs the short reuse delay.
        auto cancel=[&](int result){s.until=0;s.ready=pvpm.t+INFECTION_SWAP_REUSE;s.result=result;s.doneAt=pvpm.t;infectionBroadcastState();};
        if(!active||!living(&actor)||actor.life!=s.life||actor.team!=INFECTION_INFECTED||actor.infection.kind!=INFECTION_SWAPPER||
           pvpm.infectionStunned(actor.id)||pvpm.infectionSilenced(actor.id)){cancel(ISW_UNAVAILABLE);continue;}
        auto* target=pvpm.find(s.target);
        if(!living(target)||target->life!=s.targetLife||target->team!=INFECTION_SURVIVOR){cancel(ISW_TARGET_LOST);continue;}
        if(pvpm.isProtected(target->id)){cancel(ISW_PROTECTED);continue;}
        if(infectionMindControlled(target->id)||!infectionWarpPoseAllowed(target->id)){cancel(ISW_UNAVAILABLE);continue;}
        if(!infectionSwapEligible(target->id)){cancel(ISW_NO_TARGET);continue;} // left alone during the wind-up
        const Vec3 a=infectionHostBody(actor.id),b=infectionHostBody(target->id);
        s.from=a;s.to=b;
        if(pvpm.t<s.until)continue;
        // Both ends must hold a standing body: never swap into a wall or a fall.
        Vec3 toHuman=b,toSwapper=a;
        if(!infectionStandingRoom(a,toHuman,true)||!infectionStandingRoom(b,toSwapper,true)){cancel(ISW_BLOCKED);continue;}
        if(infectionCarrying(target->id))infectionBoxCarry(target->id,target->life,0); // it stays where it was lifted to
        ++s.used;s.until=0;s.ready=pvpm.t+INFECTION_SWAP_REUSE;s.result=ISW_SWAPPED;s.doneAt=pvpm.t;
        infectionWarp(actor,toHuman);
        infectionWarp(*target,toSwapper);
        target->protectUntil=std::max(target->protectUntil,pvpm.t+INFECTION_SWAP_SHIELD);
        pvpm.noteFire(actor.id,false,false);
        pvpSyncT=0;
        infectionBroadcastState();
    }
}

void Game::infectionSwapPresent(){
    if(!infectionOn()||pvpm.over)return;
    const Vec3 eye=cameraPos(),right=cameraRight();
    auto burst=[&](const Vec3& center,int seed,int count,float life,float rise){
        if(length2(eye-center)>70.f*70.f)return;
        LightFx light;light.pos=center+Vec3(0,1,0);light.color={.2f,.85f,.8f};light.radius=5;light.t=light.maxT=life;lightFx.push_back(light);
        if(!fxRoom(count))return;
        for(int j=0;j<count;++j){
            const float a=j*2*PI/count,r=hashf(unsigned(seed+j));
            Particle mote;mote.pos=center+Vec3(std::sin(a)*(.45f+r*.25f),.1f+r*1.5f,std::cos(a)*(.45f+r*.25f));
            mote.vel={std::sin(a)*.15f,rise+r*.5f,std::cos(a)*.15f};mote.color={.25f,.95f,.85f};
            mote.life=mote.maxLife=life;mote.size0=.14f;mote.size1=.04f;mote.alpha=.8f;mote.texKind=2;mote.additive=1;mote.drag=.4f;
            fx.ps.push_back(mote);
        }
    };
    for(const auto& p:pvpm.pl){
        const auto& s=p.infection.swap;
        if(s.serial<=0)continue;
        // Even = wind-up shown, odd = trade shown, so each plays exactly once.
        int& seen=infectionExtrasSeen[p.id].swap;
        if(s.until>pvpm.t){
            if(seen>=s.serial*2)continue;
            seen=s.serial*2;
            for(int id:{p.id,s.target}){
                const Vec3 at=infectionSeenBody(id);
                burst(at,p.id*97+id*13+s.serial,18,INFECTION_SWAP_WINDUP,.6f);
                audio.playAt(SND_ENERGY,at+Vec3(0,1,0),eye,right,.7f,.6f);
            }
        }else if(s.result==ISW_SWAPPED&&seen<s.serial*2+1){
            seen=s.serial*2+1;
            if(pvpm.t-s.doneAt>1.f)continue;
            for(const Vec3& at:{s.from,s.to}){
                burst(at,p.id*131+s.serial,26,.55f,1.6f);
                audio.playAt(SND_ENERGY,at+Vec3(0,1,0),eye,right,.9f,1.5f);
            }
            if(s.target==pvpLocalId()||p.id==pvpLocalId())audio.play(SND_ENERGY,.6f,0,1.2f);
        }
    }
}

void Game::infectionSwapHud(){
    const auto* local=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!living(local)||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE)return;
    const float u=hud720(float(width),float(height)),x=width*.5f,y=height*.73f;
    for(const auto& p:pvpm.pl){
        const auto& s=p.infection.swap;
        const bool mine=p.id==local->id,onMe=s.target==local->id&&s.targetLife==local->life;
        if((mine||onMe)&&s.result==ISW_SWAPPED&&s.until<=0&&s.doneAt>0&&pvpm.t>=s.doneAt-.11f&&pvpm.t<s.doneAt+SWAPPED_SHOWN){
            const float fade=clampf(1-(pvpm.t-s.doneAt)/SWAPPED_SHOWN,0,1);
            hud.rect(0,0,float(width),float(height),{.15f,.9f,.8f,.22f*fade*fade*g_set.fxScale});
            hud.centered(fontSmall,x,height*.4f,.8f*u,{.6f,1,.93f,fade},"SWAPPED");
        }
        if(!onMe||s.until<=pvpm.t||!living(&p))continue;
        const float left=clampf((s.until-pvpm.t)/INFECTION_SWAP_WINDUP,0,1);
        char count[16];std::snprintf(count,sizeof(count),"%.1fs",std::max(0.f,s.until-pvpm.t));
        hud.rect(x-190*u,height*.61f-14*u,380*u,62*u,{0,.07f,.07f,.85f});
        hud.centered(fontSmall,x,height*.61f,.52f*u,{.45f,1,.9f,1},"SWAPPER / YOU ARE BEING PULLED AWAY");
        hud.centered(fontSmall,x,height*.61f+24*u,.34f*u,{.8f,1,.96f,1},count);
        hud.rect(x-180*u,height*.61f+43*u,360*u*left,3*u,{.2f,1,.85f,1});
    }
    if(local->team!=INFECTION_INFECTED||local->infection.kind!=INFECTION_SWAPPER)return;
    const auto& s=local->infection.swap;const auto& f=infectionCast;
    const int used=s.life==local->life?s.used:0;
    const float wait=std::max(0.f,s.ready-pvpm.t);
    std::string label;
    if(s.until>pvpm.t&&s.life==local->life)label="SWAPPING WITH A RANDOM HUMAN";
    else if(f.waiting)label="SWAP...";
    else if(s.life==local->life&&s.doneAt>0&&pvpm.t<s.doneAt+1.6f&&s.result!=ISW_READY&&s.result!=ISW_WINDUP){
        static const char* labels[]={"READY","SWAPPING","SWAPPED","NO HUMANS TOGETHER WITHIN 20 M / NO CHARGE SPENT","TARGET LOST / NO CHARGE SPENT",
            "NO ROOM TO STAND / NO CHARGE SPENT","RECHARGING","SWAPS SPENT / REFILLS NEXT LIFE","SPAWN PROTECTED","TARGET UNAVAILABLE"};
        label=labels[clampInt(s.result,0,ISW_UNAVAILABLE)];
    }else label=infectionCastLabel(*local);
    hud.centered(fontSmall,x,y,.36f*u,{.45f,1,.9f,1},label);
    const float progress=used<INFECTION_SWAP_CHARGES?1-clampf(wait/INFECTION_SWAP_REUSE,0,1):0;
    hud.rect(x-90*u,y-9*u,180*u,3*u,{.04f,.18f,.17f,.9f});hud.rect(x-90*u,y-9*u,180*u*progress,3*u,{.2f,1,.85f,1});
}
