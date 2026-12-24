#include "pvp_visibility.h"
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace squad {
namespace {
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool valid(int kind){return kind>=0&&kind<KIND_COUNT;}
}
const char* name(int kind){static const char* n[]={"RALLY / OBJECTIVE","ENEMY","SUPPLIES","NEED HELP","NEED AMMO"};return valid(kind)?n[kind]:"PING";}
bool decodeRequest(const std::string& text,Request& out) {
    if(text.size()>180)return false;
    std::istringstream in(text);std::string tag,kind,extra;Request q;
    if(!(in>>tag>>kind>>q.epoch>>q.life>>q.sequence>>q.kind>>q.pos.x>>q.pos.y>>q.pos.z)||tag!="MI"||kind!="PING"||(in>>extra))return false;
    if(q.epoch<=0||q.life<0||q.sequence<=0||!valid(q.kind)||!finite(q.pos))return false;
    out=q;return true;
}
bool decodePing(const std::string& text,int& epoch,int& map,int& mode,Ping& out) {
    if(text.size()>200)return false;
    std::istringstream in(text);std::string tag,extra;Ping q;int ep,m,md;
    if(!(in>>tag>>ep>>m>>md>>q.owner>>q.sequence>>q.kind>>q.pos.x>>q.pos.y>>q.pos.z)||tag!="SQP"||(in>>extra))return false;
    if(ep<=0||m<0||md<0||md>=MODE_COUNT||q.owner<0||q.owner>=CAP||q.sequence<0||!valid(q.kind)||!finite(q.pos))return false;
    if(q.owner!=0&&q.sequence==0)return false;
    epoch=ep;map=m;mode=md;out=q;return true;
}
std::string encodePing(int epoch,int map,int mode,const Ping& p) {
    std::ostringstream out;out.precision(7);out<<"SQP "<<epoch<<' '<<map<<' '<<mode<<' '<<p.owner<<' '<<p.sequence<<' '<<p.kind<<' '<<p.pos.x<<' '<<p.pos.y<<' '<<p.pos.z;return out.str();
}
bool accept(State& s,int sender,const Request& q,int life,const Vec3& origin,bool active,bool downed,float minX,float maxX,float minZ,float maxZ) {
    if(sender<=0||sender>=CAP||q.epoch!=s.epoch||q.life!=life||q.sequence<=s.seen[sender]||q.sequence<=0||!valid(q.kind)||!finite(q.pos)||!finite(origin))return false;
    if(!active&&!(downed&&q.kind==HELP))return false;
    if(s.clock<s.next[sender]||q.pos.x<minX-2||q.pos.x>maxX+2||q.pos.z<minZ-2||q.pos.z>maxZ+2||q.pos.y< -20||q.pos.y>120||length2(q.pos-origin)>92*92)return false;
    if((q.kind==HELP||q.kind==AMMO)&&length2(q.pos-origin)>4*4)return false;
    return true; // Commit sequence/cooldown only after the world's LOS/context validation.
}
bool receive(State& s,int epoch,const Ping& p) {
    if(epoch<=0||epoch<s.epoch||p.owner<0||p.owner>=CAP||!valid(p.kind)||!finite(p.pos))return false;
    if(p.owner==0) {
        if(epoch>s.epoch){const float clock=s.clock;const int generation=s.generation;s=State();s.clock=clock;s.generation=generation;s.epoch=epoch;}
        return true;
    }
    if(epoch!=s.epoch||p.sequence<=s.seen[p.owner])return false;
    s.seen[p.owner]=p.sequence;
    s.pings.erase(std::remove_if(s.pings.begin(),s.pings.end(),[&](const Ping& old){return old.owner==p.owner;}),s.pings.end());
    Ping copy=p;copy.expires=s.clock+(p.kind==ENEMY?8.f:p.kind==HELP?15.f:12.f);s.pings.push_back(copy);return true;
}
void expire(State& s,float dt) {
    if(std::isfinite(dt)&&dt>0)s.clock+=std::min(dt,.25f);
    s.pings.erase(std::remove_if(s.pings.begin(),s.pings.end(),[&](const Ping& p){return p.expires<=s.clock;}),s.pings.end());
}
int threatSound(int kind) {
    if(kind==ZK_SPITTER)return SND_SPITTER;
    if(kind==ZK_BRUTE||kind==ZK_TANK)return SND_BOSS_ROAR;
    if(kind==ZK_EXPLODER||kind==ZK_VOLATILE)return SND_EX_TOXIC_LAUNCH;
    if(kind==ZK_ANCHOR||kind==ZK_HOST||kind==ZK_TELEPORTER)return SND_EX_CHOIR;
    return -1;
}
}

bool Game::squadEnabled() const {
    // Death Race: the ping binding is hold-look-back while seated.
    return state!=ST_MENU&&!huntOn()&&!deathRaceOn()&&!(pvpOn()&&(!pvpm.teamMode()||pvpm.over))&&!(net.active()&&!net.coop()&&net.ffa());
}
bool Game::squadFriendly(int id) const {
    if(id==(net.active()?net.myId():1))return true;
    const auto* peer=net.findById(id);if(!peer)return false;
    if(gameMode==MODE_EXTRACTION||net.coop())return true;
    const auto* p=pvpm.find(id);const auto* me=pvpm.find(pvpLocalId());
    return pvpOn()?p&&me&&p->present&&p->team==me->team:peer->team==net.myTeam();
}
int Game::squadPingKind(const squad::Ping& ping) const {
    if(ping.kind!=squad::ENEMY||!infectionOn())return ping.kind;
    if(infectionParanoia())return squad::OBJECTIVE;   // a red pin would say which body is a real monster
    // Pins mark a fixed world location, not a tracked player. If a body at
    // that marker changes disguise after publication, do not leave a red pin
    // above its human nameplate. Retain the location as an ordinary blue ping.
    const PvpPlayer* nearest=nullptr;float best=.75f*.75f;
    for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive){
        const float d=length2(p.pos+Vec3(0,1.8f,0)-ping.pos);
        if(d<best){best=d;nearest=&p;}
    }
    return nearest&&infectionShapeDeceives(ping.owner,nearest->id)?squad::OBJECTIVE:ping.kind;
}
void Game::squadReset() {
    static int epoch=1;
    squadState=squad::State();
    if(!net.active()||net.isHost())squadState.epoch=++epoch;
    squadState.generation=net.generation;
}
bool Game::squadInput(int sender,const std::string& text) {
    if(!squadEnabled()||(net.active()&&!net.isHost()))return false;
    squad::Request q;if(!squad::decodeRequest(text,q))return false;
    const int local=net.active()?net.myId():1;
    const auto* peer=net.findById(sender);
    if(sender!=local&&!peer)return false;
    Vec3 origin=sender==local?player.pos:Vec3(peer->x,peer->y,peer->z);
    int life=peer?peer->pvpLife:0;bool active=sender==local?player.health>0:peer->alive;
    bool down=sender>0&&sender<REVIVE_SLOTS&&revive[sender].downed;
    if(pvpOn()){const auto* p=pvpm.find(sender);if(!p||!p->present)return false;life=p->life;active=p->alive;origin=p->pos;}
    if(gameMode==MODE_EXTRACTION){if(sender<=0||sender>=32||!exLife.slots[sender].present)return false;const auto& p=exLife.slots[sender];life=p.life;active=p.status==XL_ACTIVE;down=p.status==XL_DOWN;origin=p.pos;}
    if(!squad::accept(squadState,sender,q,life,origin,active,down,bounds.minX,bounds.maxX,bounds.minZ,bounds.maxZ))return false;
    squad::Ping ping;ping.owner=sender;ping.sequence=q.sequence;ping.kind=q.kind;ping.pos=q.pos;
    if(q.kind==squad::HELP||q.kind==squad::AMMO)ping.pos=origin+Vec3(0,1,0);
    else {
        const Vec3 eye=origin+Vec3(0,1.6f,0);
        if(!lineOfSight(eye,q.pos+Vec3(0,.15f,0)))return false;
        ping.kind=squad::OBJECTIVE;
        // The host derives the label from visible world objects; client labels cannot fabricate contacts.
        for(const auto& e:enemies)if(e.alive&&!e.coopBotId&&length2(e.pos+Vec3(0,1,0)-q.pos)<16&&lineOfSight(eye,e.pos+Vec3(0,1,0))) {
            if(e.pvpBotId&&pvpOn()){const auto* enemy=pvpm.find(e.pvpBotId);const auto* me=pvpm.find(sender);if(!enemy||!me||enemy->team==me->team||infectionShapeDeceives(sender,enemy->id))continue;}
            ping.kind=squad::ENEMY;ping.pos=e.pos+Vec3(0,1.8f,0);break;
        }
        if(pvpOn())for(const auto& enemy:pvpm.pl)if(enemy.present&&enemy.alive) {
            const auto* me=pvpm.find(sender);if(me&&enemy.team!=me->team&&!infectionShapeDeceives(sender,enemy.id)&&length2(enemy.pos+Vec3(0,1,0)-q.pos)<16&&lineOfSight(eye,enemy.pos+Vec3(0,1,0))){ping.kind=squad::ENEMY;ping.pos=enemy.pos+Vec3(0,1.8f,0);break;}
        }
        if(ping.kind!=squad::ENEMY)for(const auto& pickup:pickups)if(pickup.life>0&&!pickup.granted&&length2(pickup.pos-q.pos)<16&&lineOfSight(eye,pickup.pos+Vec3(0,.4f,0))) {
            ping.kind=squad::SUPPLY;ping.pos=pickup.pos+Vec3(0,.6f,0);break;
        }
        if(gameMode==MODE_EXTRACTION&&length2(ex.objective()-q.pos)<36){ping.kind=squad::OBJECTIVE;ping.pos=ex.objective()+Vec3(0,1,0);}
    }
    if(!squad::receive(squadState,q.epoch,ping))return false;
    squadState.next[sender]=squadState.clock+.85f;
    int team=peer?peer->team:net.myTeam();if(pvpOn())if(const auto* p=pvpm.find(sender))team=p->team;
    if(net.active())net.sendSquad(squad::encodePing(squadState.epoch,mapIndex,gameMode,ping),team,true);
    if(squadFriendly(sender)&&audio.ready())audio.play(SND_UI_HOVER,.22f,0,ping.kind==squad::ENEMY?.8f:1.3f);
    return true;
}

void Game::squadNetPump() {
    if(!net.active())return;
    if(net.isHost()) {
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
            if(it->line.rfind("MI PING ",0)!=0){++it;continue;}
            squadInput(it->player,it->line);it=net.evModeIn.erase(it);
        }
    } else for(auto it=net.evPvp.begin();it!=net.evPvp.end();) {
        if(it->rfind("SQP ",0)!=0){++it;continue;}
        int epoch,map,mode;squad::Ping ping;
        if(std::getenv("MW4_SQUAD_TRACE"))logLine("[squad-trace] peer=%d local=%d/%d packet=%s",net.myId(),int(mapIndex),int(gameMode),it->c_str());
        if(squad::decodePing(*it,epoch,map,mode,ping)&&map==mapIndex&&mode==gameMode&&(ping.owner==0||squadFriendly(ping.owner))) {
            if(squad::receive(squadState,epoch,ping)&&ping.owner&&audio.ready())audio.play(SND_UI_HOVER,.22f,0,ping.kind==squad::ENEMY?.8f:1.3f);
        }
        it=net.evPvp.erase(it);
    }
}

void Game::squadUpdate(float dt) {
    // Joining/rehosting replaces transport ownership. A client's old offline
    // epoch must not reject the new host's markers as stale.
    if(squadState.generation!=net.generation)squadReset();
    squad::expire(squadState,dt);
    if(!squadEnabled()){squadState.held=false;return;}
    if(squadState.epoch==0&&(!net.active()||net.isHost()))squadReset();
    if(net.active()&&net.isHost()&&(squadState.heartbeat-=dt)<=0) {
        squadState.heartbeat=1.f;squad::Ping hello;
        net.sendSquad(squad::encodePing(squadState.epoch,mapIndex,gameMode,hello),0,true);
        net.sendSquad(squad::encodePing(squadState.epoch,mapIndex,gameMode,hello),1,true);
    }
    const bool allowed=(state==ST_PLAY||state==ST_DEAD)&&!wpnMenuOpen&&!upg.open&&!gadgetPickOpen&&!prt.kc.active&&(state==ST_DEAD||!prt.camOn);
    const bool down=allowed&&actDown(ACT_PING);
    if(allowed&&actPressed(ACT_PING)){squadState.held=true;squadState.hold=0;squadState.holdSent=false;}
    if(squadState.held&&down)squadState.hold+=std::max(0.f,dt);
    const bool longPress=squadState.held&&!squadState.holdSent&&squadState.hold>=.6f;
    const bool release=squadState.held&&!down;
    if(allowed&&(longPress||(release&&!squadState.holdSent))&&squadState.clock>=squadState.localNext&&squadState.epoch>0) {
        const int id=net.active()?net.myId():1;const auto* peer=net.findById(id);
        squad::Request q;q.epoch=squadState.epoch;q.life=peer?peer->pvpLife:0;q.sequence=++squadState.request;
        if(pvpOn())if(const auto* me=pvpm.find(id))q.life=me->life;
        if(gameMode==MODE_EXTRACTION&&id>0&&id<32)q.life=exLife.slots[id].life;
        const bool needsHelp=player.health<=0||(id>0&&id<REVIVE_SLOTS&&revive[id].downed);
        q.kind=needsHelp?squad::HELP:longPress?squad::AMMO:squad::OBJECTIVE;q.pos=player.pos+Vec3(0,1,0);
        if(q.kind==squad::OBJECTIVE) {
            const Vec3 eye=cameraPos(),dir=cameraForward();float hit=65;Vec3 normal;float t;
            if(rayWorld(eye,dir,65,t,normal))hit=std::max(.3f,t-.2f);
            int enemy=-1;float mult=1;if(rayEnemy(eye,dir,hit,t,enemy,mult))hit=t;
            q.pos=eye+dir*hit;
            q.pos.x=clampf(q.pos.x,bounds.minX,bounds.maxX);q.pos.z=clampf(q.pos.z,bounds.minZ,bounds.maxZ);
            if(q.pos.y<0){const float ground=groundHeightAt(q.pos.x,q.pos.z,.2f,player.pos.y);q.pos.y=ground+.2f;}
        }
        std::ostringstream out;out<<"MI PING "<<q.epoch<<' '<<q.life<<' '<<q.sequence<<' '<<q.kind<<' '<<q.pos.x<<' '<<q.pos.y<<' '<<q.pos.z;
        if(net.active()&&!net.isHost())net.sendModeInput(out.str());else squadInput(id,out.str());
        squadState.localNext=squadState.clock+.85f;squadState.holdSent=true;
    }
    if(release||!allowed){squadState.held=false;squadState.hold=0;}
    if(state==ST_PLAY&&audio.ready()&&squadState.clock>=squadState.audioNext) {
        const Enemy* threat=nullptr;float nearest=24*24;
        for(const auto& e:enemies)if(e.alive&&e.zombie&&squad::threatSound(e.zKind)>=0) {
            const float distance=length2(e.pos-player.pos);if(distance<nearest){nearest=distance;threat=&e;}
        }
        squadState.audioNext=squadState.clock+(threat?4.5f:.4f);
        if(threat){const bool blocked=!lineOfSight(cameraPos(),threat->pos+Vec3(0,1,0));audio.playAt((SoundId)squad::threatSound(threat->zKind),threat->pos+Vec3(0,1,0),cameraPos(),cameraRight(),.55f,threat->zKind==ZK_TANK?.65f:1.1f,blocked?.65f:0);}
        // A short spatial motor cue makes an approaching rocket distinct from gunfire.
        for(const auto& rocket:grenadesList)if(rocket.alive&&rocket.rocket&&rocket.rocketAge>.15f&&length2(rocket.pos-player.pos)<20*20&&dot(rocket.vel,player.pos-rocket.pos)>0) {
            audio.playAt(SND_AIR_INCOMING,rocket.pos,cameraPos(),cameraRight(),.38f,1.65f);squadState.audioNext=squadState.clock+1.2f;break;
        }
    }
}

namespace {
Vec4 pingColor(int kind){return kind==squad::ENEMY?Vec4(1,.3f,.2f,1):kind==squad::HELP?Vec4(1,.7f,.22f,1):kind==squad::AMMO?Vec4(.9f,.83f,.4f,1):Vec4(.35f,.9f,1,1);}
void pingIcon(HUD& hud,float x,float y,float r,int kind,const Vec4& c) {
    if(kind==squad::HELP){hud.rect(x-r,y-r*.25f,2*r,r*.5f,c);hud.rect(x-r*.25f,y-r,r*.5f,2*r,c);return;}
    if(kind==squad::AMMO){for(int i=-1;i<=1;i++)hud.rect(x+i*r*.7f-r*.2f,y-r,r*.4f,r*2,c);return;}
    hud.line(x-r,y,x,y-r,1.4f,c);hud.line(x,y-r,x+r,y,1.4f,c);hud.line(x+r,y,x,y+r,1.4f,c);hud.line(x,y+r,x-r,y,1.4f,c);
    if(kind==squad::ENEMY)hud.rect(x-1,y-2,2,4,c);
    if(kind==squad::SUPPLY)hud.rect(x-r*.3f,y-r*.3f,r*.6f,r*.6f,c);
}
}
void Game::squadDraw(const Mat4& vp) {
    if(!squadEnabled()||wpnMenuOpen||scopeFade>.5f)return;
    const HudLayout layout=hudLayout((float)width,(float)height);const auto& box=layout[HE_TEAMMATES];const float u=layout.ui;
    const float panelWidth=210*u,rowHeight=42*u;
    int row=0;
    auto drawMate=[&](int id,const std::string& name,const Vec3& pos,float hp,bool alive,bool down,float progress) {
        if(row>=4)return;
        const float y=box.y+21*u+row*rowHeight;const Vec4 c=down?Vec4(1,.65f,.2f,1):alive?Vec4(.4f,.85f,1,1):Vec4(.6f,.65f,.65f,1);
        hud.rect(box.x,y,panelWidth,rowHeight-2*u,{.018f,.035f,.035f,.90f});hud.rect(box.x,y,2*u,rowHeight-2*u,c);
        std::string label=name;
        if(fontSmall.measure(label,.55f*u)>panelWidth-16*u){
            while(!label.empty()&&fontSmall.measure(label+"..",.55f*u)>panelWidth-16*u)label.pop_back();
            label+="..";
        }
        hud.text(fontSmall,box.x+7*u,y+2*u,.55f*u,c,label);
        const int distance=(int)std::round(length(pos-player.pos));std::string status=down?"DOWN / "+std::to_string(distance)+" M":alive?std::to_string((int)hp)+" HP / "+std::to_string(distance)+" M":"DEAD";
        for(const auto& ping:squadState.pings)if(ping.owner==id&&ping.kind==squad::AMMO)status="NEEDS AMMO / "+std::to_string(distance)+" M";
        const float statusScale=hudFit(.45f*u,fontSmall.measure(status,.45f*u),panelWidth-16*u);
        hud.text(fontSmall,box.x+7*u,y+21*u,statusScale,down?Vec4(1,.8f,.5f,1):Vec4(.8f,.86f,.84f,1),status);
        const float bar=down?progress:clampf(hp/100.f,0,1);
        hud.rect(box.x+7*u,y+36*u,panelWidth-14*u,3*u,{0,0,0,.6f});hud.rect(box.x+7*u,y+36*u,(panelWidth-14*u)*bar,3*u,c);row++;
    };
    const bool modeCard=knockoutOn()||christmasOn();
    const bool paranoid=infectionParanoia();   // names, distances and calls would tell friend from monster
    if(!modeCard&&!paranoid)for(const auto& peer:net.players())if(!peer.local&&squadFriendly(peer.id)) {
        bool alive=peer.alive,down=peer.id>0&&peer.id<REVIVE_SLOTS&&revive[peer.id].downed;float hp=peer.health,progress=down?revive[peer.id].progress:0;Vec3 pos(peer.x,peer.y,peer.z);
        if(pvpOn())if(const auto* p=pvpm.find(peer.id)){alive=p->alive;hp=p->health;pos=p->pos;}
        if(gameMode==MODE_EXTRACTION&&peer.id>0&&peer.id<32){const auto& p=exLife.slots[peer.id];if(!p.present)continue;alive=p.status==XL_ACTIVE;down=p.status==XL_DOWN;hp=p.health;pos=p.pos;progress=p.progress;}
        drawMate(peer.id,peer.name,pos,hp,alive,down,progress);
    }
    // Respawning companions leave corpses behind. Show one roster entry per
    // identity, preferring its newest living body over any older tombstone.
    std::map<int,const Enemy*> companions;
    for(const auto& e:enemies)if(e.coopBotId) {
        auto found=companions.find(e.coopBotId);
        if(found==companions.end()||e.alive||!found->second->alive)companions[e.coopBotId]=&e;
    }
    if(!modeCard)for(const auto& entry:companions){const auto& e=*entry.second;drawMate(e.coopBotId,"BOT "+std::to_string(e.coopBotId),e.pos,e.health,e.alive,false,0);}
    if(row)hud.text(fontSmall,box.x,box.y,.43f*u,{.78f,.85f,.83f,1},"SQUAD");
    if(!modeCard){const std::string help=keyName(g_set.key[ACT_PING])+" PING / HOLD: AMMO";hud.text(fontSmall,box.x,box.y+21*u+row*rowHeight+3*u,hudFit(.38f*u,fontSmall.measure(help,.38f*u),panelWidth),{.72f,.82f,.8f,1},help);}
    for(const auto& ping:squadState.pings)if(squadFriendly(ping.owner)&&(!paranoid||ping.owner==(net.active()?net.myId():1))) {
        const int kind=squadPingKind(ping);
        hudw::Waypoint w;w.pos=ping.pos;w.label=squad::name(kind);w.color=pingColor(kind);
        w.icon=kind==squad::ENEMY?ICON_PING_ENEMY:kind==squad::HELP?ICON_HEALTH:kind==squad::AMMO?ICON_AMMO:kind==squad::SUPPLY?ICON_PING_ITEM:ICON_PING_MOVE;
        hudWaypoint(vp,w);
    }
}
void Game::squadMinimap(const PvpMapTransform& view) {
    if(!squadEnabled())return;
    const float u=hudUi((float)width,(float)height);
    for(const auto& ping:squadState.pings)if(squadFriendly(ping.owner)) {
        const Vec2 p=view.project(ping.pos,true,6*u);
        const int kind=squadPingKind(ping);
        pingIcon(hud,p.x,p.y,4*u,kind,pingColor(kind));
    }
}
