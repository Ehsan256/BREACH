#include "game.h"
#include "mapdef.h"
#include "hud_layout.h"
#include <cmath>
#include <cstdio>
#include <sstream>

namespace {
bool living(const PvpPlayer* p) { return p&&p->present&&p->connected&&p->alive&&p->health>0; }
}

const PvpPlayer* Game::infectionMindSource(int human) const {
    if(!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||pvpm.infectionBellOn())return nullptr;
    const auto* target=pvpm.find(human);
    if(!living(target)||target->team!=INFECTION_SURVIVOR)return nullptr;
    for(const auto& p:pvpm.pl) {
        const auto& m=p.infection.mind;
        if(living(&p)&&p.team==INFECTION_INFECTED&&p.infection.kind==INFECTION_MIND_CONTROLLER&&
           m.serial>0&&m.life==p.life&&m.target==human&&m.targetLife==target->life&&
           pvpm.t>=m.at&&pvpm.t<m.until)return &p;
    }
    return nullptr;
}
bool Game::infectionMindControlled(int human) const { return infectionMindSource(human)!=nullptr; }
bool Game::infectionMindVision() const {
    const auto* p=pvpm.find(pvpLocalId());
    return (state==ST_PLAY||state==ST_PAUSE)&&p&&p->life==pvpAppliedLife&&infectionMindControlled(p->id);
}
bool Game::infectionVisionActive() const { return infectionMindVision()||infectionNightVisionActive(); }
float Game::infectionMindSight() const {
    const auto& b=mapDef(mapIndex).bounds;
    return std::max(128.f,length(Vec3(b.maxX-b.minX,100,b.maxZ-b.minZ))+32.f);
}

int Game::infectionMindTarget(int id,float yaw,float pitch) const {
    const auto* actor=pvpm.find(id);const auto* peer=net.findById(id);
    if(!living(actor)||(!peer&&!infectionBotActor(id))||actor->team!=INFECTION_INFECTED||actor->infection.kind!=INFECTION_MIND_CONTROLLER)return 0;
    const Vec3 eye=(id==pvpLocalId()?player.pos:actor->pos)+Vec3(0,1.5f,0);
    const Vec3 aim(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    int best=0;float score=1e10f;
    // No range cap. Trace a narrow angular cone against accepted human bodies;
    // walls still block acquisition, and a nearer body wins overlapping sights.
    for(const auto& p:pvpm.pl)if(living(&p)&&p.team==INFECTION_SURVIVOR) {
        if(!peer&&p.id>=matchset::BOT_ID_BASE)continue;   // a bot spends its power on people
        const Vec3 feet=p.id==pvpLocalId()?player.pos:p.pos;
        const auto* owner=net.findById(p.id);
        const float top=owner&&(owner->presentation.flags&WP_CROUCH)?1.15f:1.65f;
        for(float y:{.45f,(top+.45f)*.5f,top}) {
            const Vec3 chest=feet+Vec3(0,y,0),delta=chest-eye;
            const float distance=length(delta),along=dot(delta,aim);
            if(along<=.15f||distance<.01f)continue;
            const float miss=length(delta-aim*along),radius=.40f+along*.004f;
            if(miss>radius)continue;
            float hit=0;Vec3 normal;
            if(rayBallistic(eye,delta/distance,std::max(0.f,distance-.12f),hit,normal))continue;
            const float candidate=miss/radius+distance*.00001f;
            if(candidate<score){score=candidate;best=p.id;}
        }
    }
    if(const int decoy=peer?infectionAimedDecoy(eye,aim,infectionMindSight(),score):0)best=decoy;
    return best;
}

bool Game::infectionMindAction(int id,int epoch,int life,int yaw,int pitch,int request) {
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||
       epoch!=pvpm.epoch||request<1||request>1000000||yaw< -3142||yaw>3142||pitch< -1520||pitch>1520)return false;
    auto* actor=pvpm.find(id);const auto* owner=net.findById(id);
    if(!living(actor)||(!owner&&!infectionBotActor(id))||actor->life!=life||actor->team!=INFECTION_INFECTED||actor->infection.kind!=INFECTION_MIND_CONTROLLER)return false;
    auto& m=actor->infection.mind;
    if(request<=m.request)return false;
    m.request=request;
    auto finish=[&](int result){m.result=result;infectionBroadcastState();return result==IM_LOCKED;};
    if(pvpm.t<m.ready)return finish(IM_RECHARGING);
    if(pvpm.isProtected(id))return finish(IM_PROTECTED);
    // Aim travels with the ability request, so an earlier UDP pose cannot make
    // a deliberate flick miss. The host chooses the target and performs LOS.
    const int targetId=infectionMindTarget(id,yaw*.001f,pitch*.001f);
    if(infectionHeartActor(targetId)){ // there is no mind in there: the trap springs
        m.ready=pvpm.t+INFECTION_MIND_RECHARGE;infectionHeartStruck(targetId-INFECTION_HEART_ID,id,false);return finish(IM_NO_TARGET);
    }
    auto* target=pvpm.find(targetId);
    if(!living(target))return finish(IM_NO_TARGET);
    if(pvpm.isProtected(targetId))return finish(IM_PROTECTED);
    if(infectionMindControlled(targetId))return finish(IM_BUSY);
    const auto* targetPeer=net.findById(targetId);if(!targetPeer)return finish(IM_UNAVAILABLE);
    ++m.serial;m.life=life;m.target=targetId;m.targetLife=target->life;
    m.at=pvpm.t;m.until=m.at+INFECTION_MIND_SECONDS;m.ready=m.at+INFECTION_MIND_RECHARGE;
    m.anchor=targetId==pvpLocalId()?player.pos:target->pos;
    m.lift=-1;m.liftHeight=0;
    if(nightCityOn())for(int l=0;l<NC_LIFTS;++l){
        const float height=nightCityLiftHeight(nightCity.lifts[l],nightCity.clock);
        const auto offset=m.anchor-nightCityLiftOrigin(l);
        const bool roof=std::fabs(offset.x)<1.6f&&std::fabs(offset.z)<1.6f&&std::fabs(offset.y-height-2.93f)<.16f;
        if(nightCityInCab(m.anchor,l,height,.08f)||roof){m.lift=l;m.liftHeight=height;break;}
    }
    m.yaw=targetId==pvpLocalId()?player.yaw:targetPeer->yaw;
    m.pitch=targetId==pvpLocalId()?player.pitch:targetPeer->pitch;
    m.yaw=std::remainder(m.yaw,2*PI);m.pitch=clampf(m.pitch,-1.52f,1.52f);
    target->pos=m.anchor;
    net.relocatePlayer(targetId,m.anchor,m.yaw);
    if(targetId==pvpLocalId())infectionMindMove();
    return finish(IM_LOCKED);
}

void Game::infectionMindInput() {
    const auto* p=pvpm.find(pvpLocalId());
    if(!living(p)||!infectionCanFight()||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open||p->infection.kind!=INFECTION_MIND_CONTROLLER)return;
    auto& f=infectionMindControl;
    if(f.epoch!=pvpm.epoch||f.life!=p->life){f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if(f.waiting&&gameTime-f.sentAt<1.2f)return;
    if(gameTime-f.sentAt<.2f)return;
    f.request=std::max(f.request,p->infection.mind.request)+1;f.waiting=true;f.sentAt=gameTime;f.feedbackUntil=gameTime+1.8f;
    const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(clampf(player.pitch,-1.52f,1.52f)*1000));
    if(net.isHost())infectionMindAction(p->id,pvpm.epoch,p->life,yaw,pitch,f.request);
    else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" Q "+std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(f.request));
}

Vec3 Game::infectionMindPosition(const InfectionMind& m) const {
    // Paralysis blocks voluntary input, not the platform supporting the body.
    // Reuse the replicated lift trajectory, so no 5 Hz vertical snapping or
    // suspended victims are left behind in a moving shaft.
    Vec3 result=m.anchor;
    if(nightCityOn()&&m.lift>=0&&m.lift<NC_LIFTS)
        result.y+=nightCityLiftHeight(nightCity.lifts[m.lift],nightCity.clock)-m.liftHeight;
    return result;
}
bool Game::infectionMindMove() {
    const auto* source=infectionMindSource(pvpLocalId());
    const auto* local=pvpm.find(pvpLocalId());
    if(!source||!local||local->life!=pvpAppliedLife)return false;
    const auto& m=source->infection.mind;
    player.pos=infectionMindPosition(m);player.vel={};player.yaw=m.yaw;player.pitch=m.pitch;
    player.walking=player.sprinting=false;player.mantleT=player.slideT=player.rootT=0;
    player.camBob=player.camRoll=player.bobAmt=0;mouseDX=mouseDY=0;
    aiming=adsLatch=false;adsT=scopeFade=0;meleeTimer=0;katanaDashT=0;infectionAttackCharge=0;
    // Cancel an already-started traversal rather than resuming it after release.
    nightCity.vaultTime=0;
    return true;
}

void Game::infectionMindUpdate() {
    if(!infectionOn()){infectionMindControl={};return;}
    if(net.isHost()) {
        bool changed=false;
        for(auto& p:pvpm.pl){auto& m=p.infection.mind;
            if(m.until<=0)continue;
            if(infectionMindSource(m.target)!=&p){m.until=0;changed=true;}
            else if(auto* target=pvpm.find(m.target)){
                target->pos=infectionMindPosition(m);
                if(const auto* peer=net.findById(target->id))
                    if(length2(Vec3(peer->x,peer->y,peer->z)-target->pos)>.000001f)net.relocatePlayer(target->id,target->pos,m.yaw);
            }
        }
        if(changed)infectionBroadcastState();
    }
    auto& f=infectionMindControl;const auto* local=pvpm.find(pvpLocalId());
    if(!local||f.epoch!=pvpm.epoch||f.life!=local->life){f={};f.epoch=pvpm.epoch;f.life=local?local->life:0;}
    if(local&&f.waiting&&local->infection.mind.request>=f.request)f.waiting=false;
    if(living(local)&&local->infection.kind==INFECTION_MIND_CONTROLLER&&local->infection.mind.serial>0&&
       local->infection.mind.until>pvpm.t&&f.heardSerial!=local->infection.mind.serial){
        f.heardOwner=local->id;f.heardSerial=local->infection.mind.serial;audio.play(SND_ENERGY,.45f,0,.82f);
    }
    const auto* source=infectionMindSource(pvpLocalId());
    if(source) {
        if(f.heardOwner!=source->id||f.heardSerial!=source->infection.mind.serial){
            f.heardOwner=source->id;f.heardSerial=source->infection.mind.serial;
            audio.play(SND_ENERGY,.6f,0,.55f);audio.play(SND_HEARTBEAT,.5f,0,.7f);
        }
        infectionMindMove();
    }
    if(local&&local->infection.kind==INFECTION_MIND_CONTROLLER&&gameTime>=f.scanAt){
        f.scanAt=gameTime+.08f;f.preview=infectionMindTarget(local->id,player.yaw,player.pitch);
    }
}

void Game::infectionMindHud() {
    const auto* local=pvpm.find(pvpLocalId());if(!infectionOn()||!living(local)||pvpm.over)return;
    const float u=hud720(float(width),float(height)),x=width*.5f,y=height*.73f;
    if(const auto* source=infectionMindSource(local->id)) {
        const float left=std::max(0.f,source->infection.mind.until-pvpm.t);
        char label[96];std::snprintf(label,sizeof(label),"MIND CONTROL / RELEASE IN %.1fs",left);
        hud.rect(x-185*u,y-12*u,370*u,63*u,{.07f,0,.01f,.85f});
        hud.centered(fontSmall,x,y,.50f*u,{1,.24f,.27f,1},label);
        const auto* peer=net.findById(source->id);
        hud.centered(fontSmall,x,y+24*u,.32f*u,{1,.7f,.7f,1},std::string("CONTROLLED BY ")+(peer?peer->name:"MIND CONTROLLER"));
        hud.rect(x-180*u,y+45*u,360*u*(left/INFECTION_MIND_SECONDS),3*u,{1,.04f,.12f,1});
        // Slow edge pulse and scan lines leave the centre readable and avoid
        // rapid flashing. The actual red vision is rendered by the NV pass.
        const float pulse=.025f+.015f*std::sin(gameTime*3.f);
        for(int i=0;i<5;++i){const float w=(5-i)*12*u;const Vec4 red(.65f,0,.045f,pulse);
            hud.rect(0,0,w,float(height),red);hud.rect(width-w,0,w,float(height),red);}
        for(float yy=0;yy<height;yy+=5*u)hud.rect(0,yy,float(width),u,{.14f,0,.01f,.08f});
        return;
    }
    if(local->team!=INFECTION_INFECTED||local->infection.kind!=INFECTION_MIND_CONTROLLER)return;
    const auto& m=local->infection.mind;const auto& f=infectionMindControl;
    const bool locked=m.target&&infectionMindSource(m.target)==local;
    const float remaining=std::max(0.f,m.ready-pvpm.t),progress=1-clampf(remaining/INFECTION_MIND_RECHARGE,0,1);
    std::string label;
    if(locked)label="HUMAN LOCKED / "+std::to_string(int(std::ceil(m.until-pvpm.t)))+"s";
    else if(f.waiting)label=gameTime-f.sentAt<1.2f?"ACQUIRING...":"CONNECTION DELAY / PRESS G TO RETRY";
    else if(gameTime<f.feedbackUntil&&m.result!=IM_LOCKED&&m.result!=IM_READY){
        const char* labels[]={"READY","LOCKED","AIM AT A VISIBLE HUMAN","RECHARGING","SPAWN PROTECTED","TARGET ALREADY CONTROLLED","UNAVAILABLE"};label=labels[clampInt(m.result,0,IM_UNAVAILABLE)];
    } else if(remaining>0)label="MIND CONTROL / RECHARGING "+std::to_string(int(std::ceil(remaining)))+"s";
    else label=keyName(g_set.key[ACT_GRENADE])+std::string(f.preview?" / LOCK HUMAN / READY":" / MIND CONTROL / AIM AT HUMAN");
    hud.centered(fontSmall,x,y,.36f*u,{1,.32f,.38f,1},label);
    hud.rect(x-90*u,y-9*u,180*u,3*u,{.22f,.04f,.07f,.9f});hud.rect(x-90*u,y-9*u,180*u*progress,3*u,{1,.08f,.18f,1});
    if(f.preview&&!locked&&remaining<=0) {
        const bool fake=infectionHeartActor(f.preview);const auto* target=pvpm.find(f.preview);float sx,sy;bool visible;
        if(target||fake){projectToScreen(sceneFrame.vp,(fake?infectionSeenBody(f.preview):target->pos)+Vec3(0,1.1f,0),sx,sy,visible);
            if(visible)for(int sign:{-1,1}){const float xx=sx+sign*14*u;
                hud.line(xx,sy-12*u,xx,sy+12*u,2*u,{1,.12f,.24f,.9f});
                hud.line(xx,sy-12*u,xx-sign*6*u,sy-12*u,2*u,{1,.12f,.24f,.9f});
                hud.line(xx,sy+12*u,xx-sign*6*u,sy+12*u,2*u,{1,.12f,.24f,.9f});}
        }
    }
}
