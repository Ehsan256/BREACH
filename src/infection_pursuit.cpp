#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
Vec3 framePoint(const InfectionGrapple& route,const Vec3& eye,const Vec3& aim) {
    const Vec3 middle=(route.entry+route.exit)*.5f;
    const float denom=dot(aim,route.normal);
    const float along=std::fabs(denom)>.001f?dot(middle-eye,route.normal)/denom:0;
    return middle+Vec3(0,clampf(eye.y+aim.y*along-middle.y,.4f,std::max(.4f,route.anchor.y-middle.y-.18f)),0);
}
}

bool Game::infectionFrameSelect(bool force) {
    auto& f=infectionFrameControl;
    f.eye=infectionGrappleEye(pvpLocalId(),player.pos);
    f.aim={-std::sin(player.yaw)*std::cos(player.pitch),std::sin(player.pitch),-std::cos(player.yaw)*std::cos(player.pitch)};
    if(f.locked) {
        // Recheck cover and the landing every frame, even inside the grace
        // interval. Retention never permits a newly closed/blocked passage.
        const Vec3 to=f.lockPoint-f.eye;
        const float along=dot(to,f.aim),off=length(to-f.aim*along);
        const bool visible=infectionFrameClear(f.route,f.eye,f.lockPoint);
        if(visible&&along>.6f&&off<=1.25f) {
            f.lockUntil=gameTime+INFECTION_FRAME_GRACE;f.lockAim=f.aim;
        } else if(!visible||gameTime>=f.lockUntil||dot(f.aim,f.lockAim)<.994522f) {
            f.locked=false;f.lockUntil=0;f.scanAt=-10;
        }
    }
    if(!force&&gameTime<f.scanAt)return f.locked;
    f.scanAt=gameTime+.12f;
    InfectionGrapple candidate;
    if(infectionFrameRoute(f.eye,f.aim,candidate)) {
        // Keep the same opening steady while aiming across its interior.
        // A deliberate aim at another valid frame takes priority immediately.
        const bool same=f.locked&&dot(f.route.normal,candidate.normal)>.98f&&
            length2(f.route.entry-candidate.entry)<.75f*.75f&&length2(f.route.exit-candidate.exit)<.75f*.75f;
        if(!same){f.route=candidate;f.lockPoint=framePoint(candidate,f.eye,f.aim);}
        f.locked=true;f.lockUntil=gameTime+INFECTION_FRAME_GRACE;f.lockAim=f.aim;
    }
    return f.locked;
}

float Game::infectionGrappleRemaining() const {
    const auto* p=pvpm.find(pvpLocalId());
    return p?std::max({0.f,p->infection.grapple.ready-pvpm.t,meleeTimer,infectionGrapplePredict-gameTime}):0.f;
}

void Game::infectionGrappleRequest(bool frame) {
    auto& f=infectionFrameControl;const auto* p=pvpm.find(pvpLocalId());
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||
       !infectionCanFight()||state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores)return;
    const float remaining=infectionGrappleRemaining();
    if(remaining>.0001f) {
        if(remaining<=INFECTION_GRAPPLE_BUFFER+.0001f&&f.queuedUntil<=0) {
            f.queuedUntil=gameTime+INFECTION_GRAPPLE_BUFFER;
            f.queuedFrame=frame;f.queuedSerial=p->infection.grapple.serial;
        } else if(remaining>INFECTION_GRAPPLE_BUFFER+.0001f) {
            audio.play(SND_UI_CLICK,.22f,0,.65f);
            addFeed(meleeTimer>p->infection.grapple.ready-pvpm.t?"CLAWS RECOVERING":"GRAPPLE RECHARGING",Vec3(.8f,.35f,.3f));
        }
        return;
    }
    f.queuedUntil=0;
    if(!frame){infectionGrappleInput();return;}
    // Retained locks send a direction to the selected frame, not a trusted
    // destination. The host constructs and validates the route independently.
    if(!infectionFrameSelect(true)){f.feedbackUntil=gameTime+1.f;return;}
    const Vec3 dir=normalize(f.lockPoint-f.eye);
    const int yaw=int(std::lround(std::atan2(-dir.x,-dir.z)*1000));
    const int pitch=int(std::lround(std::atan2(dir.y,std::sqrt(dir.x*dir.x+dir.z*dir.z))*1000));
    if(net.isHost()) {
        if(!infectionGrappleAction(p->id,pvpm.epoch,p->life,yaw,pitch,false,true))f.feedbackUntil=gameTime+1.f;
    } else {
        netPushLocal();
        net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" Z "+std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(p->infection.grapple.serial));
    }
    infectionGrapplePredict=gameTime+.3f;f.scanAt=-10;
}

void Game::infectionFrameTap() {
    auto& f=infectionFrameControl;const auto* p=pvpm.find(pvpLocalId());
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE)return;
    if(f.epoch!=pvpm.epoch||f.life!=p->life){f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if(f.queuedUntil>0)return; // One queued action; repeated taps cannot extend it.
    if(f.tapUntil>gameTime) {
        f.tapUntil=0;infectionGrappleRequest(true);return;
    }
    if(infectionGrappleRemaining()<=INFECTION_GRAPPLE_BUFFER+.0001f&&infectionFrameSelect(true)) {
        f.tapUntil=gameTime+INFECTION_FRAME_TAP;
        audio.play(SND_UI_CLICK,.25f,0,1.3f);
    } else infectionGrappleRequest();
}

void Game::infectionFrameUpdate() {
    auto& f=infectionFrameControl;const auto* p=pvpm.find(pvpLocalId());
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE||pvpm.over||
       state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores||actPressed(ACT_JUMP)||pvpm.infection.phase!=INFECTION_ACTIVE){f={};return;}
    if(f.epoch!=pvpm.epoch||f.life!=p->life){f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if(f.queuedUntil>0) {
        if(gameTime>f.queuedUntil+.0001f||f.queuedSerial!=p->infection.grapple.serial)f.queuedUntil=0;
        else if(infectionGrappleRemaining()<=.0001f)infectionGrappleRequest(f.queuedFrame);
    }
    if(f.tapUntil>0&&gameTime>=f.tapUntil){f.tapUntil=0;infectionGrappleRequest();}
    if(infectionGrappleActive(p->id)){f.locked=false;return;}
    infectionFrameSelect();
}

void Game::infectionGrappleArrive(const Vec3& wish) {
    Vec3 direction(wish.x,0,wish.z);const float input=std::min(1.f,length(direction));
    // Without a movement key the body stays on the spot the marker showed.
    if(input<=.001f){player.vel={0,clampf(player.vel.y,-2.5f,0.f),0};return;}
    direction=normalize(direction);
    // Exit at ordinary running speed in the player's current input direction,
    // never at the 49-196 m/s cable speed. Normal collision owns the next step.
    const bool crouch=(g_set.crouchToggle?crouchLatch:actDown(ACT_CROUCH))||
        circleBlocked(player.pos.x,player.pos.z,player.pos.y+.02f,.36f,1.8f,0)||
        ceilingHeightAt(player.pos.x,player.pos.z,.36f,player.pos.y+.05f)-player.pos.y<1.83f;
    const Vec3 forward(-std::sin(player.yaw),0,-std::cos(player.yaw));
    const bool sprint=(g_set.sprintToggle?sprintLatch:actDown(ACT_SPRINT))&&dot(direction,forward)>.1f&&player.stamina>.04f&&!crouch;
    const bool walk=(keys[VK_MENU]||(actDown(ACT_SPRINT)&&dot(direction,forward)<=.1f))&&!crouch&&!sprint;
    float speed=crouch?2.6f:sprint?7.9f*modesSprintMul():walk?2.9f:5.3f;
    speed*=weaponMovementMul(weapons[curWeapon],curWeapon)*pvpm.infectionSpeed(pvpLocalId())*trav.speedMul;
    if(meleeTimer>0)speed*=infectionLunge?(meleeStruck?.50f:.57f):(meleeStruck?.84f:.68f);
    player.vel=direction*(speed*input)+Vec3(0,clampf(player.vel.y,-4.f,0.f),0);
    player.crouched=crouch;
}
