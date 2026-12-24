#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
constexpr float H=INFECTION_STALKER_HEIGHT,R=INFECTION_STALKER_RADIUS;
Vec3 direction(int yaw,int pitch){const float y=yaw*.001f,p=pitch*.001f;return {-std::sin(y)*std::cos(p),std::sin(p),-std::cos(y)*std::cos(p)};}
bool live(const PvpPlayer& p){return p.present&&p.connected&&p.alive&&p.team==INFECTION_INFECTED&&p.infection.kind==INFECTION_STALKER;}
}

bool Game::infectionStalker(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;return p&&live(*p);
}
bool Game::infectionStalkerActive(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    return p&&live(*p)&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE&&p->infection.stalker.life==p->life&&p->infection.stalker.phase!=IS_GROUND;
}
int Game::infectionStalkerPane(const InfectionStalker& s) const {
    if(!s.frame||s.count<2)return -1;
    InfectionGrapple g;g.frame=g.window=true;g.entry=s.route[0];g.exit=s.route[1];g.normal=normalize(g.entry-g.exit);
    return infectionGrappleWindowPane(g);
}
bool Game::infectionStalkerClear(const Vec3& from,const Vec3& to,int pane) const {
    const float distance=length(to-from);if(distance>80)return false;
    // Swept player collision hull, including imported BSP and all solids except the
    // one transparent pane in an already validated opening.
    const int steps=std::max(1,int(std::ceil(distance/.09f)));
    for(int i=1;i<=steps;++i){
        const Vec3 p=lerp(from,to,float(i)/steps);Vec3 bounded=p;clampToWorld(bounded);
        if(length2(bounded-p)>.001f||circleBlocked(p.x,p.z,p.y+.015f,R,H-.03f,0,pane)||trav.deepAt(p.x,p.z,p.y))return false;
        for(const auto& kill:trav.kills)if(kill.box.contains(p+Vec3(0,H*.5f,0)))return false;
    }
    return true;
}
bool Game::infectionStalkerPlan(const Vec3& feet,const Vec3& aim,InfectionStalker& plan) const {
    const Vec3 eye=feet+Vec3(0,INFECTION_STALKER_EYE,0);
    InfectionGrapple frame;
    bool opening=infectionFrameRoute(eye,aim,frame);
    // A low crawling eye can be behind porch furniture while the intended
    // upstairs pane is reachable by climbing above it. Discover that opening
    // from a raised view, then validate the *entire* exterior body route below.
    // This grants no collision exemption to the cover or surrounding walls.
    if(!opening)for(const auto& pane:colliders){
        const Vec3 size=pane.size();
        if(!(pane.flags&CF_NO_VISION)||(pane.flags&CF_NO_PLAYER)||std::min(size.x,size.z)>.16f||size.y<1.2f)continue;
        const Vec3 delta=pane.center()-eye;const float along=dot(delta,aim);
        if(along<1||along>INFECTION_STALKER_RANGE||length(delta-aim*along)>1.15f)continue;
        for(float lift:{1.2f,2.5f,4.f}){const Vec3 raised=eye+Vec3(0,lift,0);
            if(infectionFrameRoute(raised,normalize(pane.center()-raised),frame)){opening=true;break;}}
        if(opening)break;
    }
    if(opening&&length(frame.entry-feet)<=INFECTION_STALKER_RANGE){
        // Reach through a real opening, clear its header, then climb directly
        // to the underside of the interior ceiling. Never teleport through it.
        const int pane=infectionGrappleWindowPane(frame);
        Vec3 approach=feet;bool exterior=infectionStalkerClear(feet,frame.entry,pane);
        if(!exterior)for(float setback:{0.f,.5f,1.f,1.75f,2.5f}){
            // Upper windows above a porch need an exterior ascent before the
            // crossing. Find a swept clear bend around the overhang, not a
            // straight pull through its roof or lower wall.
            Vec3 via=feet+frame.normal*setback;via.y=frame.entry.y;
            if(infectionStalkerClear(feet,via)&&infectionStalkerClear(via,frame.entry,pane)){approach=via;exterior=true;break;}
        }
        if(!exterior)return false;
        for(float depth:{.2f,.7f,1.3f,2.f}){
            Vec3 inside=frame.exit-frame.normal*depth;
            float roof;Vec3 n;
            if(!infectionStalkerSurfaceRay(inside+Vec3(0,H+.04f,0),{0,1,0},10.f,roof,n)||n.y>-.5f)continue;
            const Vec3 top=infectionStalkerFeet(inside+Vec3(0,H+.04f+roof,0),n);
            if(!infectionStalkerClear(frame.entry,frame.exit,pane)||
               !infectionStalkerClear(frame.exit,inside)||!infectionStalkerClear(inside,top))continue;
            plan={};plan.frame=true;plan.normal=n;plan.from=approach;plan.count=4;
            plan.route={frame.entry,frame.exit,inside,top};return true;
        }
    }
    float hit;Vec3 n;
    if(!infectionStalkerSurfaceRay(eye,aim,INFECTION_STALKER_RANGE,hit,n)||hit<.3f)return false;
    const Vec3 destination=infectionStalkerFeet(eye+aim*hit,n);
    if(!infectionStalkerClear(feet,destination))return false;
    plan={};plan.from=feet;plan.normal=n;plan.count=1;plan.route[0]=destination;return true;
}
bool Game::infectionStalkerSupport(const Vec3& feet,const Vec3& old,Vec3& normal,Vec3& adjusted) const {
    auto probe=[&](const Vec3& outward,Vec3& n,Vec3& at){
        const Vec3 start=feet+outward*.10f;float hit;
        if(!infectionStalkerHullRay(start,-outward,.26f,hit,n))return false;
        at=start-outward*hit;
        return length(at-feet)<.17f&&infectionStalkerClear(feet,at);
    };
    const bool prior=probe(normalize(old),normal,adjusted);
    if(prior&&length2(adjusted-feet)<.000625f)return true;
    // At an outer lip the last face ends before the next one begins. Probe
    // the surrounding body-sized solid, including down/slopes/diagonals, and
    // choose the nearest valid contact. This never bridges a sizeable gap.
    bool found=prior;float best=prior?length2(adjusted-feet)+.001f*(1-dot(normal,old)):1e9f;
    for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z){
        if(!x&&!y&&!z)continue;Vec3 n,at;
        if(!probe(normalize(Vec3(float(x),float(y),float(z))),n,at))continue;
        // Once that face has ended, do not snap backwards onto it from a
        // diagonal probe. Select the adjoining face and keep going around it.
        if(!prior&&dot(n,old)>.995f)continue;
        const float score=length2(at-feet)+.001f*(1-dot(n,old));
        if(score<best){best=score;normal=n;adjusted=at;found=true;}
    }
    return found;
}
void Game::infectionStalkerEnd(PvpPlayer& p,bool recovery){
    auto& s=p.infection.stalker;
    s.phase=recovery?IS_RECOVERY:IS_GROUND;s.until=recovery?pvpm.t+(s.hit?.28f:.7f):0;
    s.normal={0,1,0};s.frame=false;s.count=0;s.previousAt=0;pvpSyncT=0;
}
bool Game::infectionStalkerAction(int id,int epoch,int life,int request,char action,int yaw,int pitch){
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch||
       request<=0||request>1000000||std::abs(yaw)>3142||std::abs(pitch)>1521)return false;
    auto* p=pvpm.find(id);const auto* peer=net.findById(id);
    if(!p||!peer||!live(*p)||p->life!=life||peer->ownerLife!=life||pvpm.infectionStunned(id)||pvpm.infectionSilenced(id))return false;
    auto& s=p->infection.stalker;if(request<=s.request)return false;
    s.request=request;s.result=IS_UNAVAILABLE;
    const Vec3 feet=id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
    const Vec3 aim=direction(yaw,pitch);
    bool accepted=false;
    if(action=='D'){
        if(s.phase==IS_POUNCE)infectionStalkerContact(*p,feet);
        if(s.phase!=IS_GROUND&&s.phase!=IS_RECOVERY)infectionStalkerEnd(*p,s.phase==IS_POUNCE||s.phase==IS_WINDUP);
        accepted=true; // Cancelling an in-flight G may arrive before that G.
    } else if(action=='G'&&s.phase!=IS_WINDUP&&s.phase!=IS_POUNCE&&s.phase!=IS_RECOVERY&&!pvpm.isProtected(id)){
        InfectionStalker plan;
        if(!infectionStalkerPlan(feet,aim,plan))s.result=IS_NO_SURFACE;
        else {
            plan.serial=s.serial+1;plan.life=life;plan.request=request;plan.pounce=s.pounce;plan.ready=s.ready;
            plan.phase=IS_APPROACH;plan.at=pvpm.t;plan.previous=feet;plan.previousAt=pvpm.t;
            float path=length(plan.from-feet);Vec3 from=plan.from;for(int i=0;i<plan.count;++i){path+=length(plan.route[i]-from);from=plan.route[i];}
            plan.until=pvpm.t+path/INFECTION_STALKER_TRAVEL+2.f;s=plan;accepted=true;pvpm.noteFire(id,false,false);
        }
    } else if(action=='P'&&s.phase==IS_SURFACE&&!pvpm.isProtected(id)){
        if(pvpm.t<s.ready)s.result=IS_RECHARGING;
        else {
            Vec3 n,adjusted;
            if(!infectionStalkerSupport(feet,s.normal,n,adjusted))s.result=IS_BLOCKED;
            else {
                ++s.serial;++s.pounce;s.life=life;s.phase=IS_WINDUP;s.at=pvpm.t;
                s.ready=pvpm.t+INFECTION_STALKER_RECHARGE;s.until=pvpm.t+INFECTION_STALKER_WARN+1.15f;
                s.from=feet;s.velocity=aim*18.f;s.velocity.y=std::min(-2.f,s.velocity.y);
                s.previous=feet;s.previousAt=pvpm.t;s.hit=false;s.frame=false;s.count=0;accepted=true;
                pvpm.noteFire(id,false,false);
            }
        }
    }
    if(accepted)s.result=IS_OK;
    infectionBroadcastState();return accepted;
}
void Game::infectionStalkerInput(char action){
    auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!live(*p)||!infectionCanFight()||state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores)return;
    auto& c=infectionStalkerControl;
    if(c.waiting&&gameTime-c.sentAt<.35f&&action!='D')return;
    if(action=='D')c.ended=p->infection.stalker.serial+(c.waiting&&p->infection.stalker.phase==IS_GROUND?1:0);
    else if(action=='G')c.ended=0;
    c.request=std::max(c.request,p->infection.stalker.request)+1;c.waiting=true;c.sentAt=gameTime;
    const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(clampf(player.pitch,-1.52f,1.52f)*1000));
    if(net.isHost())infectionStalkerAction(p->id,pvpm.epoch,p->life,c.request,action,yaw,pitch);
    else {netPushLocal();net.sendModeInput("MI ISC "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(c.request)+" "+action+" "+std::to_string(yaw)+" "+std::to_string(pitch));}
}
bool Game::infectionStalkerAttackInput(){
    if(!infectionStalkerActive(pvpLocalId()))return false;
    const auto& s=pvpm.find(pvpLocalId())->infection.stalker;
    if(s.phase==IS_SURFACE&&mousePressed[0])infectionStalkerInput('P');
    return true;
}
void Game::infectionStalkerContact(PvpPlayer& p,const Vec3& at){
    auto& s=p.infection.stalker;if(s.phase!=IS_POUNCE||s.hit)return;
    if(s.previousAt<=0){s.previous=at;s.previousAt=pvpm.t;return;}
    const Vec3 delta=at-s.previous;const float distance=length(delta);
    if(distance<.0001f)return;
    const float elapsed=std::max(.02f,pvpm.t-s.previousAt);
    if(distance>38.f*elapsed+1.f||!infectionStalkerClear(s.previous,at)){s.previous=at;s.previousAt=pvpm.t;return;}
    float best=distance+1;int victim=0;
    for(const auto& human:pvpm.pl)if(human.present&&human.connected&&human.alive&&human.team==INFECTION_SURVIVOR&&!pvpm.isProtected(human.id)){
        const auto* peer=net.findById(human.id);if(!peer||peer->ownerLife!=human.life)continue;
        const Vec3 feet=human.id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
        const float h=(peer->presentation.flags&WP_CROUCH)?1.25f:1.8f;
        const AABB box{feet+Vec3(-.63f,-H+.12f,-.63f),feet+Vec3(.63f,h-.08f,.63f)};
        float enter,leave;
        if(rayAABB(s.previous,delta/distance,box,enter,leave)&&enter<=distance&&enter<best){
            const Vec3 contact=s.previous+(delta/distance)*std::max(0.f,enter)+Vec3(0,H*.5f,0);
            if(!lineOfSight(contact,feet+Vec3(0,clampf(contact.y-feet.y,.25f,h-.2f),0)))continue;
            best=enter;victim=human.id;
        }
    }
    int decoy=0;
    for(const auto& owner:pvpm.pl)if(owner.infection.heart.human(pvpm.t)){
        float heading,enter,leave;const Vec3 feet=infectionHeartFeet(owner.infection.heart,heading);
        const AABB box{feet+Vec3(-.63f,-H+.12f,-.63f),feet+Vec3(.63f,1.72f,.63f)};
        if(rayAABB(s.previous,delta/distance,box,enter,leave)&&enter<=distance&&enter<best){best=enter;decoy=owner.id;}
    }
    s.previous=at;s.previousAt=pvpm.t;
    if(decoy){s.hit=true;infectionHeartStruck(decoy,p.id,false);return;}
    if(victim){infectionApplyingPounce=true;const bool hit=pvpDamage(p.id,victim,INFECTION_STALKER_POUNCE,false,at,INFECTION_POUNCE_WEAPON);infectionApplyingPounce=false;
        if(hit){s.hit=true;infectionStalkerEnd(p,true);infectionBroadcastState();}}
}
void Game::infectionStalkerUpdate(){
    if(!infectionOn())return;
    auto& c=infectionStalkerControl;const auto* me=pvpm.find(pvpLocalId());
    if(c.epoch!=pvpm.epoch){c={};c.epoch=pvpm.epoch;infectionCampers.clear();infectionStalkerHeard.clear();}
    if(me&&c.life!=me->life){c={};c.epoch=pvpm.epoch;c.life=me->life;}
    if(net.isHost())for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){
        if(it->line.rfind("MI ISC ",0)!=0){++it;continue;}
        std::istringstream in(it->line.substr(7));int epoch,life,request,yaw,pitch;char action;std::string extra;
        if(in>>epoch>>life>>request>>action>>yaw>>pitch&&!(in>>extra))infectionStalkerAction(it->player,epoch,life,request,action,yaw,pitch);
        it=net.evModeIn.erase(it);
    }
    for(auto& p:pvpm.pl){
        const auto* peer=net.findById(p.id);
        if(net.isHost()){
            auto& watch=infectionCampers[p.id];
            const Vec3 feet=p.id==pvpLocalId()?player.pos:peer?Vec3(peer->x,peer->y,peer->z):p.pos;
            const bool human=p.present&&p.connected&&p.alive&&p.team==INFECTION_SURVIVOR&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE;
            if(!human||watch.life!=p.life||length2(feet-watch.anchor)>1.25f*1.25f){watch={};watch.life=p.life;watch.anchor=feet;watch.since=pvpm.t;}
            const bool settled=human&&pvpm.t-watch.since>=5.f;
            if(settled!=p.infection.camping){p.infection.camping=settled;pvpSyncT=0;}
        }
        auto& s=p.infection.stalker;
        if(!live(p)||!peer||pvpm.over||s.life!=p.life||pvpm.infection.phase!=INFECTION_ACTIVE){if(net.isHost()&&s.phase!=IS_GROUND)infectionStalkerEnd(p);continue;}
        if(!s.pounce)infectionStalkerHeard[p.id]=0;
        if(s.pounce>infectionStalkerHeard[p.id]){
            infectionStalkerHeard[p.id]=s.pounce;
            if(pvpm.t-s.at<.65f)audio.playAt(SND_STALKER_INHALE,p.pos,cameraPos(),cameraRight(),.85f,1);
        }
        if(!net.isHost())continue;
        const Vec3 feet=p.id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
        if(s.phase==IS_APPROACH){
            if(s.count>0&&length(feet-s.route[s.count-1])<.035f){s.phase=IS_SURFACE;s.frame=false;pvpSyncT=0;}
            else if(pvpm.t>=s.until)infectionStalkerEnd(p);
        } else if(s.phase==IS_SURFACE){
            Vec3 n,adjusted;if(!infectionStalkerSupport(feet,s.normal,n,adjusted))infectionStalkerEnd(p);
            else if(length2(n-s.normal)>.01f){s.normal=n;pvpSyncT=0;}
        } else if(s.phase==IS_WINDUP&&pvpm.t>=s.at+INFECTION_STALKER_WARN){s.phase=IS_POUNCE;s.normal={0,1,0};s.previous=feet;s.previousAt=pvpm.t;pvpSyncT=0;}
        if(s.phase==IS_POUNCE){infectionStalkerContact(p,feet);if(pvpm.t>=s.until)infectionStalkerEnd(p,true);}
        else if(s.phase==IS_RECOVERY&&pvpm.t>=s.until)infectionStalkerEnd(p);
    }
    // Audible contact on all clients, positioned at the moving body.
    if(gameTime>=c.scratchAt){c.scratchAt=gameTime+.65f;for(const auto& p:pvpm.pl)if(live(p)&&p.infection.stalker.phase==IS_SURFACE){
        const auto* peer=net.findById(p.id);if(!peer)continue;const Vec3 at=p.id==pvpLocalId()?player.pos:Vec3(peer->rx,peer->ry,peer->rz);
        if(length(at-cameraPos())<18)audio.playAt(SND_STALKER_SCRATCH,at,cameraPos(),cameraRight(),.22f,1);
    }}
    if(!me||!live(*me))return;
    if(c.waiting&&me->infection.stalker.request>=c.request){c.waiting=false;if(me->infection.stalker.result!=IS_OK)c.feedbackUntil=gameTime+1.2f;}
    if(c.waiting&&gameTime-c.sentAt>1.5f){c.waiting=false;c.feedbackUntil=gameTime+1.2f;}
    if((infectionStalkerActive(me->id)||c.waiting)&&actPressed(ACT_JUMP))infectionStalkerInput('D');
    if(state==ST_PLAY&&!msUi.open&&!wpnMenuOpen&&!showScores&&gameTime>=c.scanAt){
        c.scanAt=gameTime+.10f;const Vec3 aim=direction(int(std::lround(player.yaw*1000)),int(std::lround(player.pitch*1000)));
        c.locked=infectionStalkerPlan(player.pos,aim,c.preview);
    }

}
