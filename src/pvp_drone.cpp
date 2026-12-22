#include "game.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace {
std::string displayName(const std::string& input) {
    std::string name;
    for(unsigned char c:input)if(c>=32&&c<127){name+=(char)c;if(name.size()==24)break;}
    return name.empty()?"PLAYER":name;
}
bool activeDrone(const PvpMatch& match,const PvpPlayer& owner) {
    return match.active&&!match.over&&owner.present&&owner.alive&&owner.health>0&&
        owner.droneLife==owner.life&&owner.droneEvent>0&&owner.droneStarted<=match.t&&owner.droneUntil>match.t;
}
bool targetOf(const PvpMatch& match,const PvpPlayer& owner,const PvpPlayer& target) {
    if(!target.present||!target.alive||target.health<=0||match.sameSide(owner,target))return false;
    for(const auto& t:owner.droneTargets)if(t.id==target.id&&t.life==target.life)return true;
    return false;
}
}

std::string pvpEncodeDrone(const PvpDroneEvent& e) {
    std::ostringstream out;out.setf(std::ios::fixed);out.precision(3);
    const int start=(int)std::floor(e.started*1000.f);
    const int end=start+(int)std::lround((e.until-e.started)*1000.f);
    out<<"PG "<<e.epoch<<' '<<e.event<<' '<<e.owner<<' '<<e.life<<' '<<e.request<<' '<<e.charges<<' '
       <<start<<' '<<end<<' '
       <<e.origin.x<<' '<<e.origin.y<<' '<<e.origin.z<<' '<<e.yaw<<' '<<e.targets.size();
    for(const auto& target:e.targets)out<<' '<<target.id<<' '<<target.life;
    out<<' '<<std::quoted(displayName(e.name));return out.str();
}
bool pvpDecodeDrone(const char* line,PvpDroneEvent& out) {
    if(!line||std::strncmp(line,"PG ",3)||std::strlen(line)>900)return false;
    std::istringstream in(line+3);PvpDroneEvent e;int start,end,count;std::string extra;
    if(!(in>>e.epoch>>e.event>>e.owner>>e.life>>e.request>>e.charges>>start>>end>>e.origin.x>>e.origin.y>>e.origin.z>>e.yaw>>count))return false;
    if(e.epoch<=0||e.event<=0||e.owner<=0||e.life<1||e.request<=0||e.request>10000000||e.charges<0||e.charges>=PVP_DRONE_CHARGES||
       start<0||end<start||end-start!=(int)(PVP_DRONE_SECONDS*1000)||end>100000000||
       count<0||count>=PVP_MAX_PLAYERS||!std::isfinite(e.origin.x+e.origin.y+e.origin.z+e.yaw)||length(e.origin)>100000||std::fabs(e.yaw)>10000)return false;
    e.started=start/1000.f;e.until=end/1000.f;
    for(int i=0;i<count;i++) {
        PvpDroneTarget target;if(!(in>>target.id>>target.life)||target.id<=0||target.life<1||target.id==e.owner)return false;
        for(const auto& t:e.targets)if(t.id==target.id)return false;
        e.targets.push_back(target);
    }
    if(!(in>>std::quoted(e.name))||in>>extra||e.name.empty()||e.name.size()>24||displayName(e.name)!=e.name)return false;
    out=e;return true;
}

void Game::pvpDroneReset() {
    pvpDroneCharges=0;pvpDroneRequest=pvpDronePending=pvpDroneEventSeq=pvpDroneScanEvent=0;
    pvpDroneLaunchT=pvpDroneScanUntil=pvpDroneExposedUntil=0;pvpDroneExposedBy.clear();pvpDroneDeferred.clear();
    if(grenadeType==GT_DRONE){grenadeType=GT_FRAG;cooking=false;cookT=0;}
}
bool Game::pvpDroneScanning() const {
    if(evoDogsOn()){const auto* me=pvpm.find(pvpLocalId());if(!me||me->life!=pvpAppliedLife||(state!=ST_PLAY&&state!=ST_PAUSE))return false;for(const auto& p:pvpm.pl)if(evoDogsReveal(pvpLocalId(),p.id))return true;return false;}
    const auto* owner=pvpm.find(pvpLocalId());
    return pvpOn()&&owner&&activeDrone(pvpm,*owner)&&(state==ST_PLAY||state==ST_PAUSE)&&owner->life==pvpAppliedLife;
}
bool Game::pvpDroneCanReveal(int targetId) const {
    if(evoDogsOn())return pvpDroneScanning()&&evoDogsReveal(pvpLocalId(),targetId);
    if(!pvpDroneScanning())return false;
    const auto* owner=pvpm.find(pvpLocalId());const auto* target=pvpm.find(targetId);
    return target&&targetOf(pvpm,*owner,*target);
}
void Game::pvpDroneRelease() {
    if(evoDogsOn()){evoDogsRelease();return;}
    cooking=false;cookT=0;
    const auto* owner=pvpm.find(pvpLocalId());
    if(huntOn()||worldWarOn()||!pvpOn()||!pvpDronesInMode(pvpm.mode)||pvpm.over||state!=ST_PLAY||!owner||!owner->alive||owner->life!=pvpAppliedLife||pvpDroneCharges<=0||pvpDronePending||activeDrone(pvpm,*owner))return;
    cancelReload();aiming=false;adsLatch=false;adsT=scopeFade=0;
    --pvpDroneCharges;pvpDroneScanUntil=0;pvpDroneLaunchT=PVP_DRONE_LAUNCH_SECONDS;throwTimer=.62f;
    const int request=++pvpDroneRequest;
    audio.play(SND_SLIDE,.35f,0,1.25f);
    if(net.active()&&!net.isHost()) {
        pvpDronePending=request;
        net.sendModeInput("MI D "+std::to_string(pvpm.epoch)+" "+std::to_string(pvpAppliedLife)+" "+std::to_string(request));
    } else if(!pvpDroneActivate(pvpLocalId(),pvpAppliedLife,request)) {
        pvpDroneCharges=owner->droneCharges;pvpDroneLaunchT=0;
    }
}
bool Game::pvpDroneActivate(int ownerId,int life,int request) {
    if(evoDogsOn())return false;
    if(huntOn()||worldWarOn()||!pvpOn()||!pvpDronesInMode(pvpm.mode)||pvpm.over||(net.active()&&!net.isHost())||request<=0||request>10000000)return false;
    auto* owner=pvpm.find(ownerId);
    if(!owner||!owner->present||!owner->alive||owner->health<=0||owner->life!=life||request<=owner->droneRequest)return false;
    // Reject an overlapping launch once, even if its reliable request is replayed
    // after the active scan expires. Each activation spends exactly one charge.
    owner->droneRequest=request;
    if(owner->droneCharges<=0||activeDrone(pvpm,*owner))return false;
    owner->droneAcceptedRequest=request;--owner->droneCharges;
    PvpDroneEvent event;event.epoch=pvpm.epoch;event.event=++pvpDroneEventSeq;
    event.owner=ownerId;event.life=life;event.request=request;event.charges=owner->droneCharges;
    event.started=pvpm.t;event.until=pvpm.t+PVP_DRONE_SECONDS;event.name=owner->name;
    if(ownerId==pvpLocalId()){event.origin=cameraPos()+cameraForward()*.68f-cameraRight()*.12f-Vec3(0,.08f,0);event.yaw=player.yaw;}
    else {
        const auto* peer=net.findById(ownerId);event.yaw=peer?peer->yaw:0;
        const float pitch=peer?peer->pitch:0,cp=std::cos(pitch);
        Vec3 forward(-std::sin(event.yaw)*cp,std::sin(pitch),-std::cos(event.yaw)*cp),right(std::cos(event.yaw),0,-std::sin(event.yaw));
        event.origin=owner->pos+Vec3(0,1.62f,0)+forward*.68f-right*.12f;
    }
    for(const auto& target:pvpm.pl)if(target.present&&target.alive&&target.health>0&&target.life>0&&!pvpm.sameSide(*owner,target))event.targets.push_back({target.id,target.life});
    const std::string packet=pvpEncodeDrone(event);
    pvpDroneRead(packet.c_str());
    if(net.isHost())net.sendPvp(packet,true);
    return true;
}
void Game::pvpDroneResupplied(int id) {
    if(evoDogsOn())return;
    // Authority only: PvpMatch::kill already added the drone to the killer's authoritative stock.
    auto* owner=pvpm.find(id);
    if(!pvpOn()||!owner||!pvpDronesInMode(pvpm.mode)||(net.active()&&!net.isHost()))return;
    if(id==pvpLocalId()) {
        if(owner->life!=pvpAppliedLife)return;
        pvpDroneCharges=owner->droneCharges;
        addFeed("RECON DRONE RESUPPLIED",{.55f,.9f,.75f});audio.play(SND_UI_CLICK,.5f);
    } else if(net.active())
        net.sendToPlayer(id,"PR "+std::to_string(pvpm.epoch)+" "+std::to_string(id)+" "+std::to_string(owner->life)+" "+std::to_string(owner->droneCharges)+" "+std::to_string(owner->droneGrant));
}
bool Game::pvpDroneRead(const char* line) {
    if(!pvpOn()||!line||evoDogsOn())return false;
    if(!std::strncmp(line,"PR ",3)) {
        // Host -> killer: a kill with an empty stock earned a drone. `charges` is the host's absolute stock and `grant` its per-life
        // counter, so a replayed packet can never refund a drone that was already launched. The reliable channel keeps PA/PG/PR ordered.
        std::istringstream in(line+3);int epoch,id,life,charges,grant;std::string extra;
        if(!(in>>epoch>>id>>life>>charges>>grant)||in>>extra||epoch!=pvpm.epoch||!pvpDronesInMode(pvpm.mode)||id!=pvpLocalId()||life!=pvpAppliedLife||charges<1||charges>=PVP_DRONE_CHARGES||grant<1||grant>10000000)return false;
        auto* owner=pvpm.find(id);if(!owner||owner->life!=life||grant<=owner->droneGrant)return false;
        owner->droneGrant=grant;owner->droneCharges=charges;
        // A launch the host has not processed yet is still deducted from the displayed stock (same rule as a scan event).
        pvpDroneCharges=std::max(0,charges-(pvpDronePending>owner->droneRequest?1:0));
        addFeed("RECON DRONE RESUPPLIED",{.55f,.9f,.75f});audio.play(SND_UI_CLICK,.5f);
        return true;
    }
    if(!std::strncmp(line,"PA ",3)) {
        std::istringstream in(line+3);int epoch,id,life,request,charges,accepted,end;std::string extra;
        if(!(in>>epoch>>id>>life>>request>>charges>>accepted>>end)||in>>extra||epoch!=pvpm.epoch||id!=pvpLocalId()||life!=pvpAppliedLife||request!=pvpDronePending||request<=0||charges<0||charges>PVP_DRONE_CHARGES||accepted<0||accepted>1||(accepted&&(charges==PVP_DRONE_CHARGES||end<=0))||(!accepted&&end!=0)||end>100000000)return false;
        auto* owner=pvpm.find(id);if(!owner||owner->life!=life)return false;
        if(request>=owner->droneRequest){owner->droneRequest=request;owner->droneCharges=charges;}
        pvpDroneCharges=owner->droneCharges;
        // A successful acknowledgement may beat its scan event. Keep the
        // request pending until PG or the authoritative expiry. The latter
        // releases the remaining stock even if transport retries exhaust PG.
        if(!accepted||owner->droneAcceptedRequest==request)pvpDronePending=0;
        else pvpDroneScanUntil=end/1000.f; // Wait deadline only; PA grants no reveal.
        if(!accepted)pvpDroneLaunchT=0;
        return true;
    }
    PvpDroneEvent event;if(!pvpDecodeDrone(line,event)||event.epoch!=pvpm.epoch)return false;
    auto* owner=pvpm.find(event.owner);
    if(!owner||owner->life!=event.life||event.event<=owner->droneEvent)return false;
    owner->droneEvent=event.event;owner->droneLife=event.life;
    owner->droneAcceptedRequest=std::max(owner->droneAcceptedRequest,event.request);
    if(event.request>=owner->droneRequest){owner->droneRequest=event.request;owner->droneCharges=event.charges;}
    owner->droneStarted=event.started;owner->droneUntil=event.until;owner->droneOrigin=event.origin;owner->droneYaw=event.yaw;owner->droneTargets=event.targets;
    if(event.owner==pvpLocalId()&&event.life==pvpAppliedLife){
        if(pvpDronePending==event.request)pvpDronePending=0;
        pvpDroneCharges=std::max(0,owner->droneCharges-(pvpDronePending>owner->droneRequest?1:0));
        pvpDroneScanEvent=event.event;
        if(!pvpDronePending||event.request>=pvpDronePending)pvpDroneScanUntil=event.until;
    }
    // Names arrive from the host's roster, never from a launch request.
    owner->name=event.name;
    if(event.until>pvpm.t)audio.playAt(SND_UI_CLICK,event.origin,cameraPos(),cameraRight(),.32f,1.6f);
    return true;
}
void Game::pvpDroneUpdate(float dt) {
    if(!pvpOn())return;
    if(evoDogsOn()){
        pvpDroneCharges=0;pvpDroneLaunchT=pvpDroneScanUntil=pvpDroneExposedUntil=0;pvpDroneExposedBy.clear();
        for(const auto& pair:evoDogs.owners)for(const auto& d:pair.second.dogs){
            if(d.phase!=DOG_REVEALING||d.health<=0||pvpm.t<d.reached||pvpm.t>=d.reached+EVO_DOG_REVEAL||!evoDogsReveal(pair.first,d.target))continue;
            if(pair.first==pvpLocalId())pvpDroneScanUntil=std::max(pvpDroneScanUntil,d.reached+EVO_DOG_REVEAL);
            if(d.target==pvpLocalId()&&d.reached+EVO_DOG_REVEAL>pvpDroneExposedUntil){pvpDroneExposedUntil=d.reached+EVO_DOG_REVEAL;const auto* p=pvpm.find(pair.first);pvpDroneExposedBy=p?p->name:"TRACKER";}
        }
        return;
    }
    pvpDroneLaunchT=std::max(0.f,pvpDroneLaunchT-std::max(0.f,dt));
    const bool authority=!net.active()||net.isHost();
    if(authority) {
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
            if(it->line.rfind("MI D ",0)!=0){++it;continue;}
            std::istringstream in(it->line.substr(5));int epoch,life,request;std::string extra;
            if((in>>epoch>>life>>request)&&!(in>>extra)&&epoch==pvpm.epoch&&request>0&&request<=10000000) {
                pvpDroneActivate(it->player,life,request);
                if(const auto* owner=pvpm.find(it->player))if(owner->life==life)
                    net.sendToPlayer(it->player,"PA "+std::to_string(epoch)+" "+std::to_string(it->player)+" "+std::to_string(life)+" "+std::to_string(request)+" "+std::to_string(owner->droneCharges)+" "+std::to_string(owner->droneAcceptedRequest==request?1:0)+" "+std::to_string(owner->droneAcceptedRequest==request?(int)std::lround(owner->droneUntil*1000.f):0));
            }
            it=net.evModeIn.erase(it);
        }
    }
    const auto* me=pvpm.find(pvpLocalId());
    if(pvpDronePending&&pvpDroneScanUntil>0&&pvpm.t>=pvpDroneScanUntil)pvpDronePending=0;
    if(!pvpDronePending)pvpDroneScanUntil=pvpDroneScanning()?me->droneUntil:0;
    pvpDroneExposedUntil=0;pvpDroneExposedBy.clear();int newest=0;
    if(me&&me->alive&&me->life==pvpAppliedLife)for(const auto& owner:pvpm.pl)
        if(activeDrone(pvpm,owner)&&targetOf(pvpm,owner,*me)&&owner.droneEvent>newest){newest=owner.droneEvent;pvpDroneExposedUntil=owner.droneUntil;pvpDroneExposedBy=displayName(owner.name);}
    if(!me||!me->alive||pvpm.over){pvpDroneLaunchT=0;pvpDroneScanUntil=pvpDroneExposedUntil=0;pvpDroneExposedBy.clear();}
}
