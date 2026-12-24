#include "game.h"
#include "train_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cstdlib>

float Game::infectionDrawDistance() const {
    if(infectionMindVision())return infectionMindSight();
    if(nightCityOn())return 90.f;
    return demo&&std::getenv("MW4_INFECTION_FULL_DRAW")?400.f:(infectionNightVisionActive()?64.f:infectionCullDistance(infectionInfected(pvpLocalId())));
}

const InfectionClassDef& Game::infectionLocalClass() const {
    const auto* p=pvpm.find(pvpLocalId());return infectionClassDef(p?p->infection.kind:INFECTION_RUNNER);
}
bool Game::infectionEndlessStamina() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    return p&&((p->team==INFECTION_INFECTED&&(p->infection.kind==INFECTION_RUNNER||p->infection.kind==INFECTION_HARPY))||pvpm.infectionBoosted(p->id));
}
bool Game::infectionChooseClass(int id,int epoch,int life,int kind){
    if(!net.isHost()||!infectionOn()||pvpm.over||epoch!=pvpm.epoch||kind<0||kind>=INFECTION_CLASS_COUNT)return false;
    auto* p=pvpm.find(id);if(!p||!p->connected||p->life!=life)return false;
    if(pvpm.infectionFormLocked(kind))return false;
    if(p->infection.selected==kind&&(!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind==kind))return true;
    p->infection.selected=kind;pvpSyncT=0;
    // The host retires this life; spawnNow applies the new form and grants a
    // fresh life stamp. No kill, score, ticket or death statistic is generated.
    // An already dead/exhausted zombie cannot obtain a life by changing class.
    if(p->alive && p->team==INFECTION_INFECTED && pvpm.infection.phase==INFECTION_ACTIVE && p->infection.kind!=kind && !pvpm.infectionStunned(id) && !pvpm.infectionLit(id)) { // no escaping a stun, the light or Hunter's Hour by changing form
        p->infection.redeploy=true;infectionGrappleEnd(*p,false);infectionStalkerEnd(*p);p->infection.ambushUntil=0;
        p->infection.reinforcement=true;p->infection.entrance=0;
        p->alive=false;p->health=p->armor=0;p->protectUntil=0;
        p->infection.shape={};
        p->impactSeq=p->impactLife=0;p->impactDamage=0;
        p->respawnAt=pvpm.t+infectionConfig().infectedRespawn;p->respawnRequested=true;
        infectionBroadcastState();pvpSyncVitals(id);
    }
    return true;
}
void Game::infectionClassUpdate(float dt){
    if(!infectionOn())return;
    const bool locked=pvpm.infectionScreamerLocked();
    if(locked!=infectionScreamerWasLocked){
        infectionScreamerWasLocked=locked;
        addFeed(locked?"SCREAMER LOCKED / INFECTED OUTNUMBER HUMANS":"SCREAMER AVAILABLE / TEAMS BALANCED",{.85f,.58f,.7f});
    }
    if(net.isHost()&&locked){
        bool changed=false;
        for(auto& p:pvpm.pl)if(p.present&&p.connected&&p.team==INFECTION_INFECTED){
            if(p.infection.screamSerial&&p.infection.screamAt+INFECTION_SCREAM_SECONDS>pvpm.t){p.infection.screamAt=std::max(0.f,pvpm.t-INFECTION_SCREAM_SECONDS-.1f);changed=true;}
            if(p.infection.kind!=INFECTION_SCREAMER)continue;
            p.infection.kind=INFECTION_RUNNER;p.health=std::min(p.health,pvpm.infectionHealth(p.id));
            // Preserve the life, score, respawn budget and requested form. No
            // free heal or redeploy; the preference can be used after unlock.
            if(p.alive)pvpSyncVitals(p.id);changed=true;
        }
        if(changed)infectionBroadcastState();
    }
    const bool mindLocked=pvpm.infectionMindLocked();
    if(mindLocked!=infectionMindWasLocked){
        infectionMindWasLocked=mindLocked;
        if(mindLocked)addFeed("MIND CONTROLLER LOCKED / ONE HUMAN LEFT",{.85f,.58f,.7f});
    }
    if(net.isHost()&&mindLocked){
        bool changed=false;
        for(auto& p:pvpm.pl)if(p.present&&p.team==INFECTION_INFECTED&&p.infection.kind==INFECTION_MIND_CONTROLLER){
            p.infection.kind=INFECTION_RUNNER;p.infection.mind.until=0;p.health=std::min(p.health,pvpm.infectionHealth(p.id));
            if(p.alive)pvpSyncVitals(p.id);changed=true;
        }
        if(changed)infectionBroadcastState();
    }
    if(infectionClassEpoch!=pvpm.epoch){infectionClassEpoch=pvpm.epoch;infectionClassRetry=0;}
    const auto* local=pvpm.find(pvpLocalId());
    if(local&&local->life>0&&gameTime>=infectionClassRetry){
        infectionClassRetry=gameTime+.5f;
        if(local->infection.selected!=infectionPreference){
            if(net.isHost())infectionChooseClass(local->id,pvpm.epoch,local->life,infectionPreference);
            else net.sendModeInput("MI IC "+std::to_string(pvpm.epoch)+" "+std::to_string(local->life)+" "+std::to_string(infectionPreference));
        }
    }
    infectionShapeUpdate();
    infectionMindUpdate();
    infectionExtrasUpdate(dt);
    infectionTeleportUpdate();
    infectionGrappleUpdate();
    infectionSpitFlowUpdate();
    infectionStalkerUpdate();
    if(!net.isHost()){infectionSpitVisualUpdate(dt);return;}
    for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){
        const bool form=it->line.rfind("MI IC ",0)==0,spit=it->line.rfind("MI IS ",0)==0;
        if(!form&&!spit){++it;continue;}
        std::istringstream in(it->line.substr(6));int epoch,life,value;std::string extra;
        if(form){if(in>>epoch>>life>>value&&!(in>>extra))infectionChooseClass(it->player,epoch,life,value);}
        else{
            float yaw,pitch;Vec3 from;
            if(in>>epoch>>life>>value>>yaw>>pitch>>from.x>>from.y>>from.z&&!(in>>extra)&&std::isfinite(yaw)&&std::isfinite(pitch)&&std::fabs(pitch)<=1.58f
               &&std::isfinite(from.x)&&std::isfinite(from.y)&&std::isfinite(from.z)){
                const Vec3 look=from+Vec3(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
                infectionLaunchSpit(it->player,epoch,life,value,&look,&from);
            }
        }
        it=net.evModeIn.erase(it);
    }
    auto& shots=pvpm.infection.spit;
    if(pvpm.over){shots.clear();return;}
    // Collision and health changes run on the host, including moving-train falls.
    if(mapIndex==trainMapId()){
        std::vector<int> fallen;for(const auto& p:pvpm.pl)if(p.present&&p.alive&&(p.pos.y<1.1f||std::fabs(p.pos.x)>8.f||p.pos.z<TrainLayout::front-2||p.pos.z>TrainLayout::rear+2))fallen.push_back(p.id);
        for(int id:fallen)pvpDamage(-1,id,2000,false,pvpm.find(id)->pos);
    }
    infectionSpitUpdate(dt);
    infectionSpitVisualUpdate(dt);
}
