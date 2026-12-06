#include "game.h"
#include "train_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

bool Game::infectionTeleportPoseAllowed(int id) const {
    if(!infectionOn())return true;
    const auto* p=pvpm.find(id);const auto i=infectionTeleportPending.find(id);
    return !p||!p->alive||p->infection.teleportLife!=p->life||i==infectionTeleportPending.end()||i->second!=p->infection.teleportSerial;
}

bool Game::infectionTeleport(int id,int epoch,int life) {
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch)return false;
    infectionTeleportUpdate(false); // Establish this epoch before adding a pending relocation.
    auto* actor=pvpm.find(id);auto* owner=net.findById(id);
    if(!actor||!owner||!actor->connected||!actor->alive||actor->life!=life||owner->ownerLife!=life||
       actor->team!=INFECTION_INFECTED||actor->infection.kind!=INFECTION_TELEPORTER||actor->infection.teleportUsed>=INFECTION_TELEPORT_CHARGES||pvpm.isProtected(id))return false;
    if(actor->infection.teleportLife==life&&pvpm.t<actor->infection.teleportAt+INFECTION_TELEPORT_REUSE)return false;
    auto body=[&](const PvpPlayer& p){const auto* n=net.findById(p.id);return p.id==pvpLocalId()?player.pos:n?Vec3(n->x,n->y,n->z):p.pos;};
    const Vec3 origin=body(*actor);const PvpPlayer* nearest=nullptr;float best=INFECTION_TELEPORT_RANGE*INFECTION_TELEPORT_RANGE+.0001f;
    for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR) {
        const auto* n=net.findById(p.id);if(!n||n->ownerLife!=p.life)continue;
        const float d=length2(body(p)-origin);
        if(d<best){best=d;nearest=&p;}
    }
    if(!nearest)return false;
    const Vec3 human=body(*nearest);const auto* humanPeer=net.findById(nearest->id);
    const float yaw=nearest->id==pvpLocalId()?player.yaw:humanPeer->yaw;
    const float humanFloor=groundHeightAt(human.x,human.z,.36f,human.y,.1f);
    Vec3 destination;bool found=false;
    // Prefer the rear, then either side when a wall protects the human's back.
    // Keep the same short approach gap on every angle, without a delayed strike.
    // A blocked nearest human does not silently target a different player.
    for(float distance:{INFECTION_TELEPORT_LANDING}) {
        for(float angle:{0.f,-.26f,.26f,-.52f,.52f,-.78f,.78f,-1.05f,1.05f,-1.30f,1.30f,-PI*.5f,PI*.5f}) {
            Vec3 at=human+Vec3(std::sin(yaw+angle),0,std::cos(yaw+angle))*distance;
            at.y=groundHeightAt(at.x,at.z,.4f,humanFloor+.15f,.45f);
            Vec3 bounded=at;clampToWorld(bounded);
            if(length2(bounded-at)>.0001f||std::fabs(at.y-humanFloor)>.65f||circleBlocked(at.x,at.z,at.y,.4f,1.8f,0)||
               ceilingHeightAt(at.x,at.z,.4f,at.y+.05f)-at.y<1.82f||trav.deepAt(at.x,at.z,at.y))continue;
            bool unsafe=false;for(const auto& kill:trav.kills)unsafe|=kill.box.contains(at+Vec3(0,.05f,0));
            if(mapIndex==trainMapId())unsafe|=at.y<1.1f||std::fabs(at.x)>7.6f||at.z<TrainLayout::front||at.z>TrainLayout::rear;
            for(const auto& p:pvpm.pl)if(p.id!=id&&p.present&&p.connected&&p.alive)unsafe|=length2(body(p)-at)<.95f*.95f;
            const Vec3 ray=at-human;const float span=length(ray);float hit;Vec3 normal;
            if(unsafe||rayBallistic(human+Vec3(0,1.15f,0),ray/span,span,hit,normal))continue;
            destination=at;found=true;break;
        }
        if(found)break;
    }
    if(!found)return false;
    auto& t=actor->infection;++t.teleportUsed;++t.teleportSerial;t.teleportLife=life;t.teleportTarget=nearest->id;
    t.teleportAt=pvpm.t;t.teleportPos=destination;t.teleportWarn=human;
    const Vec3 facing=human-destination;t.teleportYaw=std::atan2(-facing.x,-facing.z);
    t.nextStrike=pvpm.t;
    actor->pos=destination;net.relocatePlayer(id,destination,t.teleportYaw);
    if(id!=pvpLocalId())infectionTeleportPending[id]=t.teleportSerial;
    pvpm.noteFire(id,false,false);
    infectionTeleportUpdate(false);infectionBroadcastState();return true;
}

bool Game::infectionTeleportAck(int id,int epoch,int life,int serial,uint32_t sequence) {
    if(!net.isHost()||!infectionOn()||epoch!=pvpm.epoch)return false;
    auto* p=pvpm.find(id);auto* peer=net.findById(id);
    if(!p||!peer||!p->connected||!p->alive||p->life!=life||p->infection.teleportLife!=life||serial<=0||serial!=p->infection.teleportSerial)return false;
    const auto pending=infectionTeleportPending.find(id);
    if(pending==infectionTeleportPending.end()||pending->second!=serial)return false;
    // All pre-teleport owner poses have a sequence at or below this barrier.
    if(int32_t(sequence-peer->moveSeq)<0)return false;
    peer->moveSeq=sequence;infectionTeleportPending.erase(pending);return true;
}

void Game::infectionTeleportUpdate(bool inputs) {
    if(!infectionOn())return;
    if(infectionTeleportEpoch!=pvpm.epoch) {
        infectionTeleportEpoch=pvpm.epoch;infectionTeleportApplied.clear();infectionTeleportSeen.clear();infectionTeleportPending.clear();
    }
    if(net.isHost()&&inputs)for(auto i=net.evModeIn.begin();i!=net.evModeIn.end();) {
        if(i->line.rfind("MI ITA ",0)!=0){++i;continue;}
        std::istringstream in(i->line.substr(7));int epoch,life,serial;uint32_t sequence;std::string extra;
        if(in>>epoch>>life>>serial>>sequence&&!(in>>extra))infectionTeleportAck(i->player,epoch,life,serial,sequence);
        i=net.evModeIn.erase(i);
    }
    for(auto& p:pvpm.pl) {
        const auto& t=p.infection;
        if(t.teleportSerial<=infectionTeleportApplied[p.id]||t.teleportLife!=p.life||!p.alive)continue;
        if(p.id==pvpLocalId()) {
            if(pvpAppliedLife!=p.life)continue; // Never acknowledge an unapplied respawn grant.
            player.pos=t.teleportPos;player.yaw=t.teleportYaw;player.pitch=0;player.vel={};player.onGround=true;
            player.mantleT=player.slideT=0;trav.onLadder=-1;
            // Preserve held movement. Cancel the old swing, but let a new click
            // start immediately using its ordinary contact animation timing.
            meleeTimer=infectionAttackCharge=0;infectionLunge=false;
            lungeLeft=lungeT=0;infectionAttackAt=gameTime;
            p.pos=player.pos;net.relocatePlayer(p.id,player.pos,player.yaw);netPushLocal();
            if(!net.isHost())net.sendModeInput("MI ITA "+std::to_string(pvpm.epoch)+" "+std::to_string(p.life)+" "+std::to_string(t.teleportSerial)+" "+std::to_string(net.localMoveSequence()));
        } else if(!net.isHost())net.relocatePlayer(p.id,p.pos,t.teleportYaw);
        infectionTeleportApplied[p.id]=t.teleportSerial;
    }
}

void Game::infectionTeleportEffects() {
    if(!infectionOn()||pvpm.over)return;
    for(const auto& p:pvpm.pl) {
        const auto& t=p.infection;
        if(t.teleportSerial<=infectionTeleportSeen[p.id])continue;
        infectionTeleportSeen[p.id]=t.teleportSerial;
        const float age=pvpm.t-t.teleportAt;
        if(age<-.11f||age>2.5f)continue;
        if(length2(cameraPos()-t.teleportWarn)<32.f*32.f) {
            // Reuse the recorded horror scream with a lower pitch and a short
            // energy sting. Positional audio points the victim toward the rear.
            audio.playAt(SND_INFECTION_SCREAM,t.teleportPos+Vec3(0,1.4f,0),cameraPos(),cameraRight(),.85f,.78f);
            audio.playAt(SND_ENERGY,t.teleportWarn+Vec3(0,1,0),cameraPos(),cameraRight(),.42f,.62f);
        }
        for(const Vec3 center:{t.teleportWarn,t.teleportPos}) {
            if(length2(cameraPos()-center)>60.f*60.f||!fxRoom(32))continue;
            for(int j=0;j<20;++j) {
                const float a=j*2*PI/20,seed=hashf(unsigned(p.id*313+t.teleportSerial*29+j));
                Particle smoke;smoke.pos=center+Vec3(std::sin(a)*(1.0f+seed*.4f),.2f+seed*.7f,std::cos(a)*(1.0f+seed*.4f));
                smoke.vel={std::sin(a)*.65f,.6f+seed*.6f,std::cos(a)*.65f};smoke.color={.48f,.07f,.72f};
                smoke.life=smoke.maxLife=2.2f;smoke.size0=.45f;smoke.size1=1.5f;smoke.alpha=.36f;smoke.texKind=3;smoke.drag=.45f;smoke.additive=0;smoke.rot=seed*2*PI;smoke.rotVel=(seed-.5f)*.8f;fx.ps.push_back(smoke);
            }
            LightFx light;light.pos=center+Vec3(0,.9f,0);light.color={.55f,.08f,.8f};light.radius=4;light.t=light.maxT=.55f;lightFx.push_back(light);
        }
    }
}

void Game::infectionTeleportHud() {
    const auto* local=pvpm.find(pvpLocalId());if(!infectionOn()||pvpm.over||!local||!local->alive)return;
    const float u=std::min(width/1280.f,height/720.f);
    for(const auto& p:pvpm.pl) {
        const auto& t=p.infection;const float age=pvpm.t-t.teleportAt;
        if(t.teleportSerial<=0||age<0||age>2.4f||t.teleportTarget!=local->id)continue;
        const float fade=clampf((2.4f-age)/.4f,0,1),pulse=.65f+.35f*std::sin(age*15);
        hud.centered(fontSmall,width*.5f,height*.68f,.6f*u,{.86f,.45f,1,fade},"TELEPORTER NEARBY");
        hud.centered(fontSmall,width*.5f,height*.725f,.33f*u,{.8f,.66f,.92f,fade},"CHECK YOUR SIDES AND BACK");
        hud.rect(0,0,10*u,float(height),{.6f,.07f,.85f,fade*pulse*.55f});
        hud.rect(width-10*u,0,10*u,float(height),{.6f,.07f,.85f,fade*pulse*.55f});
    }
}
