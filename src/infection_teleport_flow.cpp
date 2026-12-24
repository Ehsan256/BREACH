#include "game.h"
#include "hud_layout.h"
#include "train_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

InfectionTeleportPlan Game::infectionTeleportPlan(int id,bool landing) const {
    InfectionTeleportPlan plan;
    const auto* actor=pvpm.find(id);const auto* owner=net.findById(id);
    const bool bot=infectionBotActor(id);   // it has no peer, and may also land behind a survivor bot
    if(!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||!actor||(!owner&&!bot)||!actor->connected||!actor->alive||
       (owner&&owner->ownerLife!=actor->life)||actor->team!=INFECTION_INFECTED||actor->infection.kind!=INFECTION_TELEPORTER)return plan;
    if(actor->infection.teleportUsed>=INFECTION_TELEPORT_CHARGES){plan.result=IT_NO_CHARGES;return plan;}
    if(pvpm.isProtected(id)){plan.result=IT_PROTECTED;return plan;}
    if(actor->infection.teleportLife==actor->life&&pvpm.t<actor->infection.teleportAt+INFECTION_TELEPORT_REUSE){plan.result=IT_COOLDOWN;return plan;}
    auto body=[&](const PvpPlayer& p){const auto* n=net.findById(p.id);return p.id==pvpLocalId()?player.pos:n?Vec3(n->x,n->y,n->z):p.pos;};
    const Vec3 origin=body(*actor);const PvpPlayer* nearest=nullptr;float best=INFECTION_TELEPORT_RANGE*INFECTION_TELEPORT_RANGE+.0001f;
    for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR){
        const auto* n=net.findById(p.id);if(n?n->ownerLife!=p.life:!(bot&&infectionBotActor(p.id)))continue;
        const float d=length2(body(p)-origin);
        if(d<best-.00001f||(nearest&&std::fabs(d-best)<.00001f&&p.id<nearest->id)){best=d;nearest=&p;}
    }
    PvpPlayer fake;float fakeYaw=0; // a decoy pulls the blink like a person
    for(const auto& p:pvpm.pl)if(p.infection.heart.human(pvpm.t)){
        float heading;const Vec3 at=infectionHeartFeet(p.infection.heart,heading);const float d=length2(at-origin);
        if(d<best){best=d;fake.id=INFECTION_HEART_ID+p.id;fake.pos=at;fakeYaw=heading;nearest=&fake;}
    }
    if(!nearest){plan.result=IT_OUT_OF_RANGE;return plan;}
    plan.target=nearest->id;plan.human=body(*nearest);plan.result=IT_READY;
    if(!landing)return plan; // HUD selection never runs the landing search every frame.
    float yaw=player.yaw;
    if(nearest==&fake)yaw=fakeYaw;
    else if(const auto* n=net.findById(nearest->id);n&&nearest->id!=pvpLocalId())yaw=n->yaw;
    else if(!n)for(const auto& e:enemies)if(e.pvpBotId==nearest->id&&e.alive)yaw=e.yaw;
    const float humanFloor=groundHeightAt(plan.human.x,plan.human.z,.36f,plan.human.y,.1f);
    auto unsafe=[&](const Vec3& at){
        Vec3 bounded=at;clampToWorld(bounded);
        if(length2(bounded-at)>.0001f||trav.deepAt(at.x,at.z,at.y))return true;
        for(const auto& kill:trav.kills)if(kill.box.contains(at+Vec3(0,.05f,0)))return true;
        if(mapIndex==trainMapId()&&(at.y<1.1f||std::fabs(at.x)>7.6f||at.z<TrainLayout::front||at.z>TrainLayout::rear))return true;
        return false;
    };
    plan.result=IT_BLOCKED;float bestScore=1e9f;
    // Rear wins equally open choices. Corners, steps and a blocked approach
    // have larger penalties than angle, so a usable side beats a cramped rear.
    for(float angle:{0.f,-.26f,.26f,-.52f,.52f,-.78f,.78f,-1.05f,1.05f,-1.30f,1.30f,-PI*.5f,PI*.5f}){
        Vec3 at=plan.human+Vec3(std::sin(yaw+angle),0,std::cos(yaw+angle))*INFECTION_TELEPORT_LANDING;
        at.y=groundHeightAt(at.x,at.z,.4f,humanFloor+.15f,.45f);
        if(unsafe(at)||std::fabs(at.y-humanFloor)>.65f||circleBlocked(at.x,at.z,at.y,.4f,1.8f,0)||
           ceilingHeightAt(at.x,at.z,.4f,at.y+.05f)-at.y<1.82f)continue;
        bool occupied=false;for(const auto& p:pvpm.pl)if(p.id!=id&&p.present&&p.connected&&p.alive)occupied|=length2(body(p)-at)<.95f*.95f;
        const Vec3 ray=at-plan.human;const float span=length(ray);float hit;Vec3 normal;
        if(occupied||rayBallistic(plan.human+Vec3(0,1.15f,0),ray/span,span,hit,normal))continue;
        const Vec3 approach=normalize(Vec3(plan.human.x-at.x,0,plan.human.z-at.z));
        float score=std::fabs(angle)*.35f+std::fabs(at.y-humanFloor)*2.f;
        Vec3 walk=at;bool blocked=false;
        for(int step=0;step<4;++step){
            const Vec3 previous=walk,expected=previous+approach*.12f;
            moveCircle(walk,.4f,approach*.12f,1.8f,STEP_HEIGHT);
            walk.y=groundHeightAt(walk.x,walk.z,.4f,previous.y+.05f,STEP_HEIGHT);
            const float flatError=length(Vec3(walk.x-expected.x,0,walk.z-expected.z));
            if(flatError>.025f||std::fabs(walk.y-previous.y)>STEP_HEIGHT+.02f||unsafe(walk)||circleBlocked(walk.x,walk.z,walk.y,.4f,1.8f,0)){
                if(step==0)blocked=true;else score+=5.f;break;
            }
            score+=std::fabs(walk.y-previous.y)*4.f;
        }
        if(blocked)continue;
        for(Vec3 side:{Vec3(.18f,0,0),Vec3(-.18f,0,0),Vec3(0,0,.18f),Vec3(0,0,-.18f)}){
            const Vec3 margin=at+side;
            if(circleBlocked(margin.x,margin.z,margin.y,.4f,1.8f,0))score+=.8f;
        }
        if(score<bestScore-.0001f){
            bestScore=score;plan.result=IT_READY;plan.destination=at;plan.score=score;
            const Vec3 facing=plan.human-at;plan.yaw=std::atan2(-facing.x,-facing.z);
        }
    }
    return plan;
}

bool Game::infectionTeleportRequest(int id,int epoch,int life,int request){
    if(!net.isHost()||!infectionOn()||epoch!=pvpm.epoch||request<1||request>1000000)return false;
    auto* p=pvpm.find(id);
    if(!p||!p->alive||!p->connected||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER)return false;
    auto& t=p->infection;
    if(request<t.teleportRequest)return false;
    if(request>t.teleportRequest){
        t.teleportRequest=request;t.teleportResult=IT_READY;
        int result=IT_UNAVAILABLE;infectionTeleport(id,epoch,life,&result);t.teleportResult=result;
        pvpSyncT=0;
    }
    const std::string reply="IX "+std::to_string(epoch)+" T "+std::to_string(id)+" "+std::to_string(life)+" "+
        std::to_string(request)+" "+std::to_string(t.teleportResult)+" "+std::to_string(t.teleportSerial);
    if(id==pvpLocalId())infectionTeleportRead(reply);else net.sendToPlayer(id,reply);
    return t.teleportResult==IT_SUCCESS;
}

void Game::infectionTeleportFlowUpdate(){
    auto& f=infectionTeleportControl;const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    const int life=p?p->life:0;
    if(f.epoch!=pvpm.epoch||f.life!=life){f={};f.epoch=pvpm.epoch;f.life=life;}
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER||pvpm.over){f.waiting=false;f.clickUntil=0;f.arrivedAt=-10;f.feedbackUntil=0;return;}
    if(state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores)f.clickUntil=0;
    if(f.waiting&&gameTime-f.sentAt>5.f){f.waiting=false;f.clickUntil=0;f.feedback=IT_CONNECTION_DELAY;f.feedbackUntil=gameTime+1.4f;}
    // Reliable snapshots can resolve a result even if its small receipt is delayed.
    if(f.waiting&&p->infection.teleportRequest==f.request&&p->infection.teleportResult>IT_READY){
        infectionTeleportRead("IX "+std::to_string(pvpm.epoch)+" T "+std::to_string(p->id)+" "+std::to_string(life)+" "+
            std::to_string(f.request)+" "+std::to_string(p->infection.teleportResult)+" "+std::to_string(p->infection.teleportSerial));
    }
}

void Game::infectionTeleportInput(){
    infectionTeleportFlowUpdate();const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;auto& f=infectionTeleportControl;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER||state!=ST_PLAY||f.waiting)return;
    f.request=std::max(f.request,p->infection.teleportRequest)+1;f.baseSerial=p->infection.teleportSerial;
    f.waiting=true;f.sentAt=gameTime;f.feedbackUntil=0;f.clickUntil=0;
    if(net.isHost())infectionTeleportRequest(p->id,pvpm.epoch,p->life,f.request);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" T "+std::to_string(f.request)+" 0 0");
}

void Game::infectionTeleportRead(const std::string& line){
    std::istringstream in(line);std::string tag,extra;char kind;int epoch,id,life,request,result,serial;
    if(!(in>>tag>>epoch>>kind>>id>>life>>request>>result>>serial)||in>>extra||tag!="IX"||kind!='T'||epoch!=pvpm.epoch||
       id!=pvpLocalId()||life!=pvpAppliedLife||result<=IT_READY||result>IT_SUCCESS||serial<0||serial>100000)return;
    const auto* p=infectionOn()?pvpm.find(id):nullptr;auto& f=infectionTeleportControl;
    if(!p||!p->alive||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER||
       f.epoch!=epoch||f.life!=life||request!=f.request||request<=f.reply)return;
    if(result==IT_SUCCESS&&serial<=f.baseSerial)return;
    f.reply=request;f.feedback=result;
    if(result==IT_SUCCESS){f.waiting=infectionTeleportApplied[id]<serial;return;}
    f.waiting=false;f.feedbackUntil=gameTime+1.3f;
    audio.play(SND_UI_CLICK,.22f,0,.7f);
}

bool Game::infectionTeleportAttackInput(){
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;auto& f=infectionTeleportControl;
    if(!p||p->infection.kind!=INFECTION_TELEPORTER||p->team!=INFECTION_INFECTED||!p->alive||
       state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores||f.epoch!=pvpm.epoch||f.life!=p->life)return false;
    const bool click=mousePressed[0]||actPressed(ACT_KNIFE);
    const bool captured=click&&(f.waiting||gameTime<f.arrivedAt+INFECTION_TELEPORT_BUFFER);
    if(captured)f.clickUntil=gameTime+INFECTION_TELEPORT_BUFFER;
    if(f.waiting)return true;
    if(f.clickUntil<=0)return false;
    const bool fresh=gameTime<=f.clickUntil;f.clickUntil=0;
    if(fresh&&gameTime>=infectionAttackAt&&meleeTimer<=0&&infectionCanFight()){
        infectionAttackCharge=0;infectionLunge=false;melee();return true;
    }
    return captured; // An unrelated fresh click keeps its ordinary attack behavior.
}

int Game::infectionTeleportVisibleTarget() const {
    const auto plan=infectionTeleportPlan(pvpLocalId(),false);
    if(plan.result!=IT_READY||!plan.target)return 0;
    if(!net.findById(plan.target)&&!infectionHeartActor(plan.target))return 0;
    const Vec3 at=infectionSeenBody(plan.target)+Vec3(0,1.05f,0);
    const Vec3 delta=at-cameraPos();const float distance=length(delta);float hit;Vec3 normal;
    if(distance<.01f||dot(normalize(delta),cameraForward(false))<.45f||
       rayBallistic(cameraPos(),delta/distance,std::max(0.f,distance-.1f),hit,normal))return 0;
    return plan.target;
}

float Game::infectionTeleportBlink() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER)return 0;
    const float age=gameTime-infectionTeleportControl.arrivedAt;
    return age>=0&&age<INFECTION_TELEPORT_BLINK?std::sin(PI*age/INFECTION_TELEPORT_BLINK):0.f;
}

void Game::infectionTeleportFlowHud(){
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_TELEPORTER||pvpm.over)return;
    const float u=hud720((float)width,(float)height),blink=infectionTeleportBlink()*g_set.fxScale;
    for(int i=0;i<6&&blink>0;++i){
        const float edge=(6-i)*9*u,alpha=blink*(.018f+.006f*i);
        const Vec4 purple(.57f,.13f,.82f,alpha);
        hud.rect(0,0,edge,float(height),purple);hud.rect(width-edge,0,edge,float(height),purple);
        hud.rect(edge,0,width-2*edge,edge*.65f,purple);hud.rect(edge,height-edge*.65f,width-2*edge,edge*.65f,purple);
    }
    const auto& f=infectionTeleportControl;
    const int status=gameTime<f.feedbackUntil?f.feedback:infectionTeleportPlan(p->id,false).result;
    const char* labels[]={"BLINK READY","NO CHARGES","OUT OF RANGE","LANDING BLOCKED","RECHARGING","SPAWN PROTECTED","NOT READY","BLINK READY","CONNECTION DELAY"};
    const float x=width*.5f,y=height*.77f;
    const Vec4 color=gameTime<f.feedbackUntil?Vec4(1,.48f,.62f,1):Vec4(.78f,.55f,1,.9f);
    hud.centered(fontSmall,x,y,.32f*u,color,f.waiting?"TELEPORTING...":labels[clampInt(status,0,IT_CONNECTION_DELAY)]);
    const float left=std::max(0.f,p->infection.teleportAt+INFECTION_TELEPORT_REUSE-pvpm.t);
    const float ready=p->infection.teleportUsed<INFECTION_TELEPORT_CHARGES?1-clampf(left/INFECTION_TELEPORT_REUSE,0,1):0;
    hud.rect(x-70*u,y-8*u,140*u,3*u,{.16f,.08f,.22f,.8f});hud.rect(x-70*u,y-8*u,140*u*ready,3*u,{.65f,.3f,1,.9f});
    if(f.waiting)return;
    if(const int target=infectionTeleportVisibleTarget()){
        float sx,sy;bool visible;projectToScreen(sceneFrame.vp,infectionSeenBody(target)+Vec3(0,1.05f,0),sx,sy,visible);
        if(visible&&sx>14*u&&sy>14*u&&sx<width-14*u&&sy<height-30*u){
            const Vec4 purple(.8f,.45f,1,.75f);
            for(int sign:{-1,1}){
                const float px=sx+sign*10*u;
                hud.line(px,sy-8*u,px,sy+8*u,1.5f*u,purple);
                hud.line(px,sy-8*u,px-sign*4*u,sy-8*u,1.5f*u,purple);
                hud.line(px,sy+8*u,px-sign*4*u,sy+8*u,1.5f*u,purple);
            }
        }
    }
}
