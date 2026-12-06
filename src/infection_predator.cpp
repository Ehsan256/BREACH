#include "game.h"
#include <algorithm>
#include <cmath>

bool Game::infectionGrappleArmor(int id) const {
    if(!infectionGrappleActive(id))return false;
    const auto* p=pvpm.find(id);const auto& g=p->infection.grapple;
    if(g.clinging||pvpm.t<g.at+INFECTION_GRAPPLE_LAUNCH)return false;
    const auto* peer=net.findById(id);if(!peer||peer->ownerLife!=p->life)return false;
    const Vec3 at=id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
    if(at.y-groundHeightAt(at.x,at.z,.35f,at.y,.03f)<.12f)return false;
    if(id==pvpLocalId())return !player.onGround&&length2(player.vel)>1.f;
    const auto& samples=peer->motion.samples;
    if(samples.size()<2||netSnapshotAge(float(samples.back().arrival))>.20f)return false;
    const auto& end=samples.back();const auto& before=samples[samples.size()-2];
    const float dt=float(end.time-before.time),distance=length(end.pos-before.pos);
    return dt>.001f&&dt<=.25f&&distance>dt&&distance<=(infectionRopeSpeedLimit(g)+3.f)*dt+.15f;
}

void Game::infectionGrappleEnd(PvpPlayer& p,bool reward) {
    auto& g=p.infection.grapple;
    if(g.until<=0)return;
    if(reward&&g.travel>=1.5f&&p.alive&&p.connected&&g.life==p.life&&p.team==INFECTION_INFECTED&&
       p.infection.kind==INFECTION_KNIGHTMARE&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE)
        p.infection.ambushUntil=pvpm.t+INFECTION_AMBUSH_SECONDS;
    g.until=0;g.clinging=g.armored=false;g.holdUntil=0;pvpSyncT=0;
}

bool Game::infectionGrappleClingPoint(const InfectionGrapple& g,const Vec3& feet,Vec3& contact) const {
    if(g.target||g.window||std::fabs(g.normal.y)>.35f)return false;
    if(feet.y-groundHeightAt(feet.x,feet.z,.36f,feet.y,.03f)<.25f||circleBlocked(feet.x,feet.z,feet.y+.02f,.35f,1.76f,0))return false;
    float hit;Vec3 normal;const Vec3 chest=feet+Vec3(0,1.25f,0);
    if(!rayBallistic(chest,g.normal*-1.f,.86f,hit,normal)||hit<.28f||std::fabs(normal.y)>.35f||dot(normal,g.normal)<.65f)return false;
    contact=chest-g.normal*hit+normal*.10f;return true;
}

bool Game::infectionGrappleHold(int id,int epoch,int life,int held,int request,int serial) {
    if(!net.isHost()||epoch!=pvpm.epoch||held<0||held>1||request<1||request>10000000||!infectionGrappleActive(id))return false;
    auto* p=pvpm.find(id);auto& g=p->infection.grapple;
    if(life!=p->life||g.serial!=serial||request<=g.holdRequest||g.frame)return false;
    g.holdRequest=request;g.holdUntil=held?pvpm.t+.8f:0;
    return true;
}

bool Game::infectionGrappleRetarget(int id,int epoch,int life,int yaw,int pitch,int serial) {
    auto* p=pvpm.find(id);
    if(!net.isHost()||!infectionOn()||epoch!=pvpm.epoch||!p||p->life!=life||p->infection.grapple.serial!=serial)return false;
    if(!p->infection.grapple.clinging&&p->infection.grapple.clingAt<=0){
        const auto* peer=net.findById(id);Vec3 contact;
        const Vec3 at=id==pvpLocalId()?player.pos:peer?Vec3(peer->x,peer->y,peer->z):p->pos;
        if(!infectionGrappleActive(id))return false;
        if(!infectionGrappleClingPoint(p->infection.grapple,at,contact)){
            infectionGrappleEnd(*p);infectionBroadcastState();return false;
        }
    }
    if(infectionGrappleAction(id,epoch,life,yaw,pitch))return true;
    infectionGrappleEnd(*p);infectionBroadcastState();return false;
}

void Game::infectionGrappleControls() {
    const auto* p=pvpm.find(pvpLocalId());
    const bool active=p&&infectionGrappleActive(p->id)&&infectionGrappleReleased!=p->infection.grapple.serial;
    if(!active||(p&&p->infection.grapple.frame)){infectionGrappleHeld=false;infectionGrappleClingPreview=0;return;}
    const auto& g=p->infection.grapple;
    const bool playing=state==ST_PLAY&&!msUi.open&&!wpnMenuOpen&&!showScores;
    const bool held=playing&&actDown(ACT_GRENADE);
    if(infectionGrappleHoldSerial!=g.serial){infectionGrappleHoldSerial=g.serial;infectionGrappleHeld=false;infectionGrappleHoldSend=0;infectionGrappleClingPreview=0;}
    if(infectionGrappleHeld&&!held&&(g.clinging||infectionGrappleClingPreview==g.serial)){
        // Release-to-launch is one atomic request: a delayed release must never
        // cancel the next cable. Opening a menu drops instead of firing blind.
        infectionGrappleReleased=g.serial;infectionGrappleHeld=false;
        const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(player.pitch*1000));
        if(net.isHost()){
            if(playing)infectionGrappleRetarget(p->id,pvpm.epoch,p->life,yaw,pitch,g.serial);
            else infectionGrappleAction(p->id,pvpm.epoch,p->life,0,0,true);
        }else{
            netPushLocal();net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+(playing?" V ":" U ")+std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(g.serial));
        }
        return;
    }
    if(held!=infectionGrappleHeld||(held&&gameTime>=infectionGrappleHoldSend)){
        infectionGrappleHeld=held;infectionGrappleHoldSend=gameTime+.2f;
        const int request=++infectionGrappleHoldRequest;
        if(net.isHost())infectionGrappleHold(p->id,pvpm.epoch,p->life,held,request,g.serial);
        else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" C "+std::to_string(int(held))+" "+std::to_string(request)+" "+std::to_string(g.serial));
    }
}
