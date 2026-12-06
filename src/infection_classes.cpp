#include "game.h"
#include "train_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cstdlib>

float Game::infectionDrawDistance() const {
    return demo&&std::getenv("MW4_INFECTION_FULL_DRAW")?400.f:(infectionNightVisionActive()?64.f:infectionCullDistance(infectionInfected(pvpLocalId())));
}

const InfectionClassDef& Game::infectionLocalClass() const {
    const auto* p=pvpm.find(pvpLocalId());return infectionClassDef(p?p->infection.kind:INFECTION_RUNNER);
}
bool Game::infectionEndlessStamina() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    return p&&p->team==INFECTION_INFECTED&&(p->infection.kind==INFECTION_RUNNER||p->infection.kind==INFECTION_HARPY);
}
bool Game::infectionChooseClass(int id,int epoch,int life,int kind){
    if(!net.isHost()||!infectionOn()||pvpm.over||epoch!=pvpm.epoch||kind<0||kind>=INFECTION_CLASS_COUNT)return false;
    auto* p=pvpm.find(id);if(!p||!p->connected||p->life!=life)return false;
    if(p->infection.selected==kind)return true;
    p->infection.selected=kind;pvpSyncT=0;
    // The host retires this life; spawnNow applies the new form and grants a
    // fresh life stamp. No kill, score, ticket or death statistic is generated.
    // An already dead/exhausted zombie cannot obtain a life by changing class.
    if(p->alive && p->team==INFECTION_INFECTED && pvpm.infection.phase==INFECTION_ACTIVE && p->infection.kind!=kind) {
        p->infection.redeploy=true;infectionGrappleEnd(*p,false);p->infection.ambushUntil=0;
        p->infection.reinforcement=true;p->infection.entrance=0;
        p->alive=false;p->health=p->armor=0;p->protectUntil=0;
        p->impactSeq=p->impactLife=0;p->impactDamage=0;
        p->respawnAt=pvpm.t+infectionConfig().infectedRespawn;p->respawnRequested=true;
        infectionBroadcastState();pvpSyncVitals(id);
    }
    return true;
}
bool Game::infectionLaunchSpit(int id,int epoch,int life,int request){
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch||request<1||request>10000000)return false;
    auto* p=pvpm.find(id);const auto* peer=net.findById(id);
    if(!p||!peer||!p->connected||!p->alive||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SPITTER||request<=p->infection.spitRequest)return false;
    p->infection.spitRequest=request;
    if(pvpm.t<p->infection.nextSpit||pvpm.isProtected(id)||pvpm.infection.spit.size()>=8)return false;
    const float yaw=id==pvpLocalId()?player.yaw:peer->yaw,pitch=id==pvpLocalId()?player.pitch:peer->pitch;
    const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    const Vec3 eye=p->pos+Vec3(0,1.45f,0),origin=eye+forward*.32f;
    if(!lineOfSight(eye,origin))return false;
    InfectionSpit shot;shot.id=++pvpm.infection.spitSerial;shot.owner=id;shot.life=life;shot.pos=origin;shot.velocity=forward*18.f;shot.born=pvpm.t+INFECTION_SPIT_WINDUP;
    pvpm.infection.spit.push_back(shot);p->infection.nextSpit=pvpm.t+INFECTION_SPIT_RECHARGE;p->infection.spitAt=pvpm.t;pvpSyncT=0;
    pvpm.noteFire(id,false,false);infectionBroadcastState();return true;
}
void Game::infectionClassInput(){
    if(!infectionOn()||pvpm.over||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open)return;
    if(!infectionInfected(pvpLocalId())||infectionLocalClass().creature!=XC_SPITTER||!infectionCanFight()||gameTime<infectionSpitPredict)return;
    const auto* p=pvpm.find(pvpLocalId());if(!p||pvpm.t<p->infection.nextSpit||meleeTimer>0)return;
    if(actPressed(ACT_GRENADE)){
        const int request=++infectionSpitRequest;infectionSpitPredict=gameTime+.6f;
        if(net.isHost())infectionLaunchSpit(p->id,pvpm.epoch,p->life,request);
        else net.sendModeInput("MI IS "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(request));
        infectionVoiceSpit(p->id,player.pos);player.shake=std::max(player.shake,.12f);
    }
}
void Game::infectionClassUpdate(float dt){
    if(!infectionOn())return;
    if(infectionClassEpoch!=pvpm.epoch){infectionClassEpoch=pvpm.epoch;infectionSpitRequest=0;infectionClassRetry=0;infectionSpitPredict=0;}
    const auto* local=pvpm.find(pvpLocalId());
    if(local&&local->life>0&&gameTime>=infectionClassRetry){
        infectionClassRetry=gameTime+.5f;
        if(local->infection.selected!=infectionPreference){
            if(net.isHost())infectionChooseClass(local->id,pvpm.epoch,local->life,infectionPreference);
            else net.sendModeInput("MI IC "+std::to_string(pvpm.epoch)+" "+std::to_string(local->life)+" "+std::to_string(infectionPreference));
        }
    }
    infectionTeleportUpdate();
    infectionGrappleUpdate();
    if(!net.isHost())return;
    for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){
        const bool form=it->line.rfind("MI IC ",0)==0,spit=it->line.rfind("MI IS ",0)==0;
        if(!form&&!spit){++it;continue;}
        std::istringstream in(it->line.substr(6));int epoch,life,value;std::string extra;
        if(in>>epoch>>life>>value&&!(in>>extra)){
            if(form)infectionChooseClass(it->player,epoch,life,value);else infectionLaunchSpit(it->player,epoch,life,value);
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
    const float step=clampf(dt,0,.1f);
    for(auto& shot:shots){
        const auto* owner=pvpm.find(shot.owner);
        if(!owner||!owner->connected||!owner->alive||owner->life!=shot.life){shot.born=-100;shot.impact=-1;continue;}
        if(pvpm.t<shot.born)continue; // The authored wind-up precedes release.
        if(shot.impact<0){
            const int count=std::max(1,int(std::ceil(step/.015f)));
            for(int i=0;i<count&&shot.impact<0;i++){
                const float sub=step/count;shot.velocity.y-=3.5f*sub;
                const Vec3 delta=shot.velocity*sub;const float span=length(delta);if(span<.00001f)break;
                const Vec3 direction=delta/span;float nearest=span;Vec3 normal;float wall;bool hit=rayBallistic(shot.pos,direction,span,wall,normal);if(hit)nearest=wall;
                int victim=-1;
                for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR){
                    float enter,exit;AABB body{p.pos+Vec3(-.38f,0,-.38f),p.pos+Vec3(.38f,1.9f,.38f)};
                    if(rayAABB(shot.pos,direction,body,enter,exit)&&exit>0&&enter<nearest){nearest=std::max(0.f,enter);victim=p.id;hit=true;}
                }
                shot.pos+=direction*nearest;
                if(hit){
                    shot.impact=pvpm.t;shot.velocity={};shot.nextTick=pvpm.t+.5f;
                    if(victim>0){infectionApplyingPoison=true;pvpDamage(shot.owner,victim,30,false,shot.pos,INFECTION_POISON_WEAPON);infectionApplyingPoison=false;}
                    shot.pos-=direction*.07f;shot.pos.y=groundHeightAt(shot.pos.x,shot.pos.z,.05f,shot.pos.y,.2f)+.06f;pvpSyncT=0;
                }
            }
        }else if(pvpm.t>=shot.nextTick&&pvpm.t<shot.impact+3){
            shot.nextTick=pvpm.t+.5f;
            std::vector<int> touched;
            for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR&&std::fabs(p.pos.y-shot.pos.y)<.8f&&length2(p.pos-shot.pos)<2.3f*2.3f&&lineOfSight(shot.pos+Vec3(0,.2f,0),p.pos+Vec3(0,.8f,0)))touched.push_back(p.id);
            infectionApplyingPoison=true;for(int id:touched)pvpDamage(shot.owner,id,6,false,shot.pos,INFECTION_POISON_WEAPON);infectionApplyingPoison=false;
        }
    }
    shots.erase(std::remove_if(shots.begin(),shots.end(),[&](const auto& p){return (p.impact<0&&pvpm.t-p.born>2.5f)||(p.impact>=0&&pvpm.t-p.impact>=3);}),shots.end());
}
void Game::infectionDrawSpit(){
    if(!infectionOn()||pvpm.over)return;
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uEmissive",.7f);
    for(const auto& shot:pvpm.infection.spit){
        const float age=shot.impact<0?0:pvpm.t-shot.impact;if(age>=3 || pvpm.t<shot.born)continue;
        Vec3 at=shot.pos;
        if(!net.isHost()&&shot.impact<0)at+=shot.velocity*clampf(pvpm.t-pvpm.infection.snapshotClock,0,.1f);
        sceneShader.set1f("uEmissive",2.3f+.6f*std::sin(pvpm.t*14+shot.id));
        sceneShader.set3f("uBaseColor",.24f,.88f,.035f);
        const float radius=shot.impact<0?.14f:2.3f*smoothstepf(0,.16f,age);
        sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling({radius,shot.impact<0?.14f:.025f,radius}));sphereMesh.draw();
        if(shot.impact<0) {
            const Vec3 dir=normalize(shot.velocity);
            for(int i=1;i<=7;i++) {
                const float trail=i/7.f;
                Vec3 p=at-dir*(i*.12f)+Vec3(std::sin(pvpm.t*25+i)*.035f,std::cos(pvpm.t*19+i)*.035f,0);
                sceneShader.set3f("uBaseColor",.12f,.58f*(1-trail*.6f),.025f);
                sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::scaling(Vec3(.11f*(1-trail*.85f))));sphereMesh.draw();
            }
            sceneShader.set3f("uBaseColor",.65f,1,.18f);sceneShader.set1f("uEmissive",4.f);
            sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling(Vec3(.085f)));sphereMesh.draw();
        }
        if(shot.impact>=0)for(int i=0;i<10;i++){
            float angle=i*PI/5.f+shot.id+pvpm.t*.22f;float rise=std::fmod(gameTime*.7f+i*.15f,1.f);Vec3 bubble=at+Vec3(std::sin(angle)*radius*.63f,rise*.55f,std::cos(angle)*radius*.63f);
            sceneShader.setMat4("uModel",Mat4::translation(bubble)*Mat4::scaling(Vec3(.05f*(1-rise))));sphereMesh.draw();
        }
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}
