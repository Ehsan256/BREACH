#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

void Game::infectionBroadcastState() {
    pvpSyncT=0;
    if(!net.isHost() || !infectionOn())return;
    auto snapshot=pvpm.snapshot();snapshot.seq=++pvpSnapshotSeq;snapshot.map=mapIndex;
    net.sendPvp(pvpEncodeState(snapshot),true);
}

bool Game::infectionScream(int id,int epoch,int life) {
    if(pvpm.infectionScreamerLocked())return false;
    if(!net.isHost() || !infectionOn() || pvpm.over || epoch!=pvpm.epoch ||
        pvpm.infection.phase!=INFECTION_ACTIVE)return false;
    auto* p=pvpm.find(id);
    if(!p || (!net.findById(id) && !infectionBotActor(id)) || !p->present || !p->connected || !p->alive || p->life!=life ||
        p->team!=INFECTION_INFECTED || p->infection.kind!=INFECTION_SCREAMER ||
        p->infection.screamUsed>=INFECTION_SCREAM_CHARGES ||
        (p->infection.screamUsed>0 && pvpm.t<p->infection.screamAt+INFECTION_SCREAM_SECONDS) || pvpm.isProtected(id))return false;
    ++p->infection.screamUsed;++p->infection.screamSerial;p->infection.screamAt=pvpm.t;
    pvpm.noteFire(id,false,false);
    // Reliable state carries the timestamp and monotonic cue to every peer,
    // including humans. Duplicate/reordered packets cannot replay the scream.
    infectionBroadcastState();return true;
}

float Game::infectionScreamRemaining() const {
    if(pvpm.infectionScreamerLocked()||pvpm.infectionBellOn())return 0;
    if(!infectionOn() || pvpm.over || pvpm.infection.phase!=INFECTION_ACTIVE)return 0;
    float until=0;
    for(const auto& p:pvpm.pl)if(p.infection.screamSerial>0)
        until=std::max(until,p.infection.screamAt+INFECTION_SCREAM_SECONDS);
    return clampf(until-pvpm.t,0,INFECTION_SCREAM_SECONDS);
}

bool Game::infectionScreamReveals(int id) const {
    const auto* me=pvpm.find(pvpLocalId());const auto* target=pvpm.find(id);
    return infectionScreamRemaining()>0 && me && me->connected && me->alive &&
        me->team==INFECTION_INFECTED && target && target->present && target->connected &&
        target->alive && target->team==INFECTION_SURVIVOR;
}

bool Game::infectionTakeScreamCue(const PvpPlayer& p) {
    if(infectionScreamEpoch!=pvpm.epoch){infectionScreamEpoch=pvpm.epoch;infectionHeardScreams.clear();}
    if(!infectionOn() || pvpm.over || pvpm.infection.phase!=INFECTION_ACTIVE ||
        p.infection.screamSerial<=infectionHeardScreams[p.id])return false;
    infectionHeardScreams[p.id]=p.infection.screamSerial;
    const float age=pvpm.t-p.infection.screamAt;
    return !pvpm.infectionScreamerLocked()&&age>=-.11f && age<INFECTION_SCREAM_SECONDS;
}

void Game::infectionScreamHud() {
    const float remaining=infectionScreamRemaining();if(remaining<=0)return;
    const auto* me=pvpm.find(pvpLocalId());if(!me || !me->alive || state!=ST_PLAY)return;
    const float u=hud720((float)width,(float)height),fade=clampf(remaining/.22f,0,1);
    const Vec4 red(1,.20f,.30f,fade);
    const bool infected=me->team==INFECTION_INFECTED;
    char title[96];std::snprintf(title,sizeof title,infected?"SCREAM / HUMAN SIGNALS  %.1fs":"SCREAMER HAS EXPOSED YOU  %.1fs",remaining);
    hud.centered(fontSmall,width*.5f,height*.73f,.39f*u,red,title);
    hud.rect(width*.5f-130*u,height*.765f,260*u*remaining/INFECTION_SCREAM_SECONDS,2*u,red);
    if(!infected)return; // Humans receive the warning and sound, never enemy coordinates.
    const float cx=90*u,cy=100*u,r=53*u;
    hud.rect(14*u,18*u,152*u,154*u,{.025f,.012f,.02f,.92f*fade});
    hud.centered(fontSmall,cx,27*u,.25f*u,red,"SCREAM ECHO / NORTH UP");
    auto ring=[&](float radius,Vec4 color){for(int i=0;i<48;i++){float a=i*2*PI/48,b=(i+1)*2*PI/48;
        hud.line(cx+std::sin(a)*radius,cy+std::cos(a)*radius,cx+std::sin(b)*radius,cy+std::cos(b)*radius,u,color);}};
    ring(r,{.65f,.18f,.25f,.55f*fade});ring(r*.5f,{.65f,.18f,.25f,.25f*fade});
    ring(r*std::fmod((INFECTION_SCREAM_SECONDS-remaining)*1.3f,1.f),{1,.3f,.4f,.6f*fade});
    hud.line(cx-r,cy,cx+r,cy,u,{.4f,.12f,.18f,.4f*fade});hud.line(cx,cy-r,cx,cy+r,u,{.4f,.12f,.18f,.4f*fade});
    float range=25;
    for(const auto& p:pvpm.pl)if(infectionScreamReveals(p.id))range=std::max(range,length(p.pos-player.pos)*1.12f);
    std::vector<Vec3> bodies; // the scream cannot tell a decoy from a human
    for(const auto& p:pvpm.pl){
        if(infectionScreamReveals(p.id)){
            Vec3 at=p.pos;if(const auto* peer=net.findById(p.id))at={peer->rx,peer->ry,peer->rz};
            bodies.push_back(at);
        }
        if(infectionHeartActor(INFECTION_HEART_ID+p.id)){bodies.push_back(infectionSeenBody(INFECTION_HEART_ID+p.id));range=std::max(range,length(bodies.back()-player.pos)*1.12f);}
    }
    hud.rect(cx-3*u,cy-3*u,6*u,6*u,{.7f,1,.8f,fade});
    hud.line(cx,cy,cx-std::sin(player.yaw)*12*u,cy-std::cos(player.yaw)*12*u,2*u,{.7f,1,.8f,fade});
    for(const Vec3& at:bodies) {
        const Vec3 delta=at-player.pos;
        hud.rect(cx+delta.x/range*r-3*u,cy+delta.z/range*r-3*u,6*u,6*u,red);
        float x,y;bool visible;projectToScreen(sceneFrame.vp,at+Vec3(0,1.1f,0),x,y,visible);
        if(!visible || x<15*u || y<15*u || x>width-15*u || y>height-60*u)continue;
        float hx,hy;bool head;projectToScreen(sceneFrame.vp,at+Vec3(0,2.f,0),hx,hy,head);
        const float h=clampf(std::fabs(y-hy),12*u,150*u),w=h*.43f;
        for(int side:{-1,1})for(int end:{-1,1}){
            float px=x+side*w,py=y+end*h;
            hud.line(px,py,px-side*8*u,py,2*u,red);hud.line(px,py,px,py-end*8*u,2*u,red);
        }
        char distance[32];std::snprintf(distance,sizeof distance,"HUMAN / %.0fm",length(delta));
        hud.centered(fontSmall,x,y+h+4*u,.28f*u,red,distance);
    }
    char scale[32];std::snprintf(scale,sizeof scale,"RANGE %.0fm / LIVE",range);
    hud.centered(fontSmall,cx,160*u,.25f*u,red,scale);
}
