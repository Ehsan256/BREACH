#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <iomanip>

namespace {
float flat(const Vec3&a,const Vec3&b){Vec3 d=a-b;return std::sqrt(d.x*d.x+d.z*d.z);}
const char* orderName(int k){return k==1?"DEFEND POINT":k==2?"FOCUS TARGET":k==3?"COVER REVIVE":"REGROUP";}
}
void Game::coopTacticsReset(){bool geometry=false;for(const auto&b:coopTactics.builds)if(b.kind==0)geometry=true;coopTactics=tactics::State();if(geometry&&nav.ready())buildNavGrid();}
void Game::coopTacticsSend(int action,const Vec3& point,int target,float yaw) {
    auto& s=coopTactics;const int id=net.active()?net.myId():0;const auto* p=net.active()?net.findById(id):nullptr;
    std::ostringstream out;out<<"MI CT "<<s.epoch<<' '<<(p?p->pvpLife:0)<<' '<<++s.request<<' '<<action<<' '<<point.x<<' '<<point.y<<' '<<point.z<<' '<<target<<' '<<yaw;
    if(net.active()&&!net.isHost()){net.sendModeInput(out.str());waveSupport.message="SQUAD REQUEST SENT";}
    else waveSupport.message=coopTacticsRequest(id,out.str())?"SQUAD ACTION CONFIRMED":"DENIED / CHECK POINTS, RANGE OR CLEARANCE";
    waveSupport.messageTime=2.5f;
}
bool Game::coopTacticsRequest(int id,const std::string& line) {
    if(!waveSupportActive()||(net.active()&&!net.isHost()))return false;
    auto& s=coopTactics;int epoch,life,seq,action,target;Vec3 point;float yaw;char extra;
    if(sscanf(line.c_str(),"MI CT %d %d %d %d %f %f %f %d %f %c",&epoch,&life,&seq,&action,&point.x,&point.y,&point.z,&target,&yaw,&extra)!=9||epoch!=s.epoch||seq<=s.requests[id]||seq>10000000||action<0||action>8)return false;
    for(float f:{point.x,point.y,point.z,yaw})if(!std::isfinite(f)||std::fabs(f)>100000)return false;
    Vec3 feet=player.pos;float facing=player.yaw;int weapon=curWeapon;bool alive=player.health>0&&state==ST_PLAY;
    if(net.active()) {
        const auto* peer=net.findById(id);if(!peer||life!=peer->pvpLife||peer->disconnected)return false;
        if(id!=net.myId()){feet={peer->x,peer->y,peer->z};facing=peer->yaw;weapon=peer->weapon;alive=peer->alive;}
    } else if(id!=0)return false;
    s.requests[id]=seq;if(!alive)return false;
    if(action==8) {
        if(weapon<0||weapon>=WEAPON_COUNT||WEAPONS[weapon].kind==1||length(point)<.9f||length(point)>1.1f||s.clock<s.rate[id])return false;
        Vec3 origin=feet+Vec3(0,1.5f,0);float hit=0,wall=0;Vec3 normal;
        int item=coopBuildRay(origin,point,std::min(100.f,WEAPONS[weapon].range),hit);
        if(item!=target||item<0||!rayWorld(origin,point,hit+.05f,wall,normal)||wall<hit-.05f)return false;
        float actorHit,mult;int actor;if(rayEnemy(origin,point,hit-.02f,actorHit,actor,mult))return false;
        auto it=std::find_if(s.builds.begin(),s.builds.end(),[&](const tactics::Build& b){return b.id==item&&b.kind==2;});
        if(it==s.builds.end())return false;
        s.rate[id]=s.clock+std::max(.08f,60.f/WEAPONS[weapon].rpm);
        it->hp=std::max(0.f,it->hp-WEAPONS[weapon].damage*chargeShotMul(id,weapon)*std::max(1,WEAPONS[weapon].pellets)*(waveScaling?zbal::gunWaveScale(wave):1.f)*pveDamageMul());
        coopTacticsSync(true);return true;
    }
    if(s.clock<s.rate[id])return false;s.rate[id]=s.clock+.65f;
    if(action<4) {
        if(msBotCount()==0)return false;
        if(action==tactics::REGROUP)point=feet;
        if(action==tactics::COVER) {
            target=-1;float best=35;
            for(int slot=0;slot<REVIVE_SLOTS;slot++)if(revive[slot].downed&&flat(feet,revivePos[slot])<best){best=flat(feet,revivePos[slot]);target=slot;point=revivePos[slot];}
            if(target<0)return false;
        }
        if(action==tactics::FOCUS) {
            auto enemy=std::find_if(enemies.begin(),enemies.end(),[&](const Enemy&e){return e.netId==target&&e.alive&&!e.coopBotId;});
            if(enemy==enemies.end()||flat(feet,enemy->pos)>45||!lineOfSight(feet+Vec3(0,1.5f,0),enemy->pos+Vec3(0,1,0)))return false;point=enemy->pos;
        }
        if(flat(feet,point)>40||std::fabs(feet.y-point.y)>8||!lineOfSight(feet+Vec3(0,1.4f,0),point+Vec3(0,1.4f,0)))return false;
        s.order=action;s.owner=id;s.target=target;s.destination=point;s.orderUntil=s.clock+30;
        addFeed(std::string("SQUAD ORDER / ")+orderName(action),{.45f,1,.75f});coopTacticsSync(true);return true;
    }
    if(s.clock<s.ready)return false;
    if(action==6||action==7) {
        auto it=std::find_if(s.builds.begin(),s.builds.end(),[&](const tactics::Build&b){return b.id==target&&b.kind<2;});
        if(it==s.builds.end()||flat(feet,it->pos)>3.5f||std::fabs(feet.y-it->pos.y)>1||!lineOfSight(feet+Vec3(0,1.5f,0),it->pos+Vec3(0,1.4f,0)))return false;
        if(action==6){if(it->hp<=0||it->hp>=it->maximum||score<tactics::cost(action))return false;score-=tactics::cost(action);it->hp=it->maximum;}
        else it->hp=0;
    } else {
        if(s.builds.size()>=6||score<tactics::cost(action))return false;
        // Server chooses the placement from the authenticated owner's feet and
        // facing. A client cannot submit a remote wall or build inside a body.
        Vec3 forward(-std::sin(facing),0,-std::cos(facing));point=feet+forward*2.5f;
        point.y=groundHeightAt(point.x,point.z,.4f,feet.y,STEP_HEIGHT);
        if(circleBlocked(point.x,point.z,point.y,1.4f,1.5f,0)||std::fabs(point.y-feet.y)>.6f||(!trav.waters.empty()&&trav.deepAt(point.x,point.z,point.y)))return false;
        for(const auto& peer:net.players())if(peer.alive&&flat(point,{peer.x,peer.y,peer.z})<1.5f)return false;
        for(const auto& enemy:enemies)if(enemy.alive&&flat(enemy.pos,point)<1.5f)return false;
        tactics::Build b;b.id=s.nextId++;b.kind=action==4?0:1;b.owner=id;b.pos=point;b.yaw=std::fabs(forward.x)>.7f?PI*.5f:0;b.hp=b.maximum=b.kind==0?220.f:120.f;b.expires=s.clock+90;s.builds.push_back(b);score-=tactics::cost(action);
    }
    s.ready=s.clock+1;buildNavGrid();coopTacticsSync(true);return true;
}

std::string Game::coopTacticsEncode() const {
    const auto&s=coopTactics;std::ostringstream out;out<<std::setprecision(5)<<"XCT "<<s.epoch<<' '<<s.sequence<<' '<<s.clock<<' '<<s.order<<' '<<s.owner<<' '<<s.target<<' '<<s.orderUntil<<' '<<s.destination.x<<' '<<s.destination.y<<' '<<s.destination.z<<' '<<s.nextId<<' '<<s.builds.size();
    for(const auto&b:s.builds)out<<' '<<b.id<<' '<<b.kind<<' '<<b.owner<<' '<<b.boss<<' '<<b.pos.x<<' '<<b.pos.y<<' '<<b.pos.z<<' '<<b.hp<<' '<<b.maximum<<' '<<b.yaw<<' '<<b.expires;
    out<<' '<<s.bosses.size();for(const auto&entry:s.bosses){const auto&b=entry.second;out<<' '<<b.id<<' '<<b.phase<<' '<<b.source<<' '<<b.armor<<' '<<b.interrupt<<' '<<b.stagger;}
    return out.str();
}
bool Game::coopTacticsDecode(const std::string&line,bool trustedRestore) {
    if(!waveSupportActive()||(!trustedRestore&&(!net.active()||net.isHost())))return false;
    tactics::State incoming;std::istringstream in(line);std::string tag,extra;int count,bosses;
    if(!(in>>tag>>incoming.epoch>>incoming.sequence>>incoming.clock>>incoming.order>>incoming.owner>>incoming.target>>incoming.orderUntil>>incoming.destination.x>>incoming.destination.y>>incoming.destination.z>>incoming.nextId>>count)||tag!="XCT"||count<0||count>8||incoming.epoch<1||incoming.sequence<0||incoming.order<0||incoming.order>3)return false;
    auto finite=[](float f){return std::isfinite(f)&&std::fabs(f)<100000000;};
    for(float f:{incoming.clock,incoming.orderUntil,incoming.destination.x,incoming.destination.y,incoming.destination.z})if(!finite(f))return false;
    for(int i=0;i<count;i++){tactics::Build b;if(!(in>>b.id>>b.kind>>b.owner>>b.boss>>b.pos.x>>b.pos.y>>b.pos.z>>b.hp>>b.maximum>>b.yaw>>b.expires)||b.id<1||b.kind<0||b.kind>2||b.hp<0||b.maximum<=0||b.hp>b.maximum)return false;for(float f:{b.pos.x,b.pos.y,b.pos.z,b.hp,b.maximum,b.yaw,b.expires})if(!finite(f))return false;for(const auto&o:incoming.builds)if(o.id==b.id)return false;incoming.builds.push_back(b);}
    if(!(in>>bosses)||bosses<0||bosses>4)return false;
    for(int i=0;i<bosses;i++){tactics::Boss b;if(!(in>>b.id>>b.phase>>b.source>>b.armor>>b.interrupt>>b.stagger)||b.id<1||b.phase<0||b.phase>2||!finite(b.armor)||b.armor<0||b.armor>1||!finite(b.interrupt)||!finite(b.stagger))return false;incoming.bosses[b.id]=b;}
    if(in>>extra)return false;
    auto&s=coopTactics;if(!trustedRestore&&s.received&&(incoming.epoch<s.epoch||(incoming.epoch==s.epoch&&incoming.sequence<=s.seen)))return false;
    if(incoming.nextId<1)return false;for(const auto&b:incoming.builds)if(b.id>=incoming.nextId)return false;
    std::vector<AABB> previous,updated;for(const auto&b:s.builds)if(b.kind==0&&b.hp>0)previous.push_back(tactics::bounds(b));for(const auto&b:incoming.builds)if(b.kind==0&&b.hp>0&&b.expires>incoming.clock)updated.push_back(tactics::bounds(b));
    bool geometry=previous.size()!=updated.size();if(!geometry)for(size_t i=0;i<previous.size();i++)if(length2(previous[i].mn-updated[i].mn)+length2(previous[i].mx-updated[i].mx)>.001f){geometry=true;break;}
    incoming.seen=incoming.sequence;incoming.received=true;incoming.request=s.request;incoming.selected=s.selected;incoming.page=s.page;
    s=incoming;if(geometry)buildNavGrid();return true;
}
void Game::coopTacticsSync(bool reliable){if(!waveSupportActive()||!net.isHost())return;++coopTactics.sequence;net.sendExtraction(coopTacticsEncode(),reliable);}

bool Game::coopBuildBlocked(const Vec3&point,float radius,float height,float step) const {
    if(!waveSupportActive())return false;
    for(const auto&b:coopTactics.builds)if(b.kind==0&&b.hp>0&&b.expires>coopTactics.clock){auto box=tactics::bounds(b);if(box.mx.y<=point.y+step||box.mn.y>=point.y+height)continue;float dx=point.x-clampf(point.x,box.mn.x,box.mx.x),dz=point.z-clampf(point.z,box.mn.z,box.mx.z);if(dx*dx+dz*dz<radius*radius)return true;}
    return false;
}
Vec3 Game::coopBuildDelta(const Vec3&position,const Vec3&delta,float radius,float height,float step) const {
    if(!waveSupportActive()||coopTactics.builds.empty())return delta;
    Vec3 end=position;const int n=std::max(1,std::min(256,(int)std::ceil(length(delta)/std::max(.05f,radius*.4f))));const Vec3 part=delta/(float)n;
    for(int i=0;i<n;i++){Vec3 x=end+Vec3(part.x,0,0);if(!coopBuildBlocked(x,radius,height,step))end.x=x.x;Vec3 z=end+Vec3(0,0,part.z);if(!coopBuildBlocked(z,radius,height,step))end.z=z.z;end.y+=part.y;}
    return end-position;
}
int Game::coopBuildRay(const Vec3&origin,const Vec3&direction,float limit,float&hit) const {
    if(!waveSupportActive())return -1;int found=-1;float best=limit;
    for(const auto&b:coopTactics.builds)if(b.hp>0&&b.expires>coopTactics.clock&&(b.kind==0||b.kind==2)){float entry,exitT;if(rayAABB(origin,direction,tactics::bounds(b),entry,exitT)&&entry>.001f&&entry<best){best=entry;found=b.id;}}
    if(found>=0)hit=best;return found;
}
void Game::coopBuildNav(std::vector<AABB>& boxes) const {if(waveSupportActive())for(const auto&b:coopTactics.builds)if(b.kind==0&&b.hp>0&&b.expires>coopTactics.clock)boxes.push_back(tactics::bounds(b));}
void Game::coopBuildShoot(int id,const Vec3&direction){coopTacticsSend(8,direction,id);}

void Game::coopTacticsInput() {
    auto&s=coopTactics;const bool allowed=waveSupportActive()&&state==ST_PLAY&&player.health>0&&!wpnMenuOpen&&!upg.open&&!gadgetPickOpen&&!msUi.open&&!waveSupport.open;
    const bool held=allowed&&actDown(ACT_COOP_COMMAND);
    if(held){s.wheel=true;if(pressed[VK_UP])s.selected=0;if(pressed[VK_RIGHT])s.selected=1;if(pressed[VK_DOWN])s.selected=2;if(pressed[VK_LEFT])s.selected=3;}
    else if(s.wheel){s.wheel=false;if(allowed){Vec3 forward=cameraForward();float distance=30;Vec3 normal;if(rayWorld(cameraPos(),forward,30,distance,normal))distance=std::max(1.f,distance-.2f);Vec3 point=cameraPos()+forward*distance;point.y=groundHeightAt(point.x,point.z,.3f,player.pos.y,STEP_HEIGHT);int target=0;float hit,mult;int idx;if(s.selected==2&&rayEnemy(cameraPos(),forward,45,hit,idx,mult))target=enemies[idx].netId;coopTacticsSend(s.selected,point,target);}}
}

void Game::coopTacticsUpdate(float dt) {
    if(!waveSupportActive())return;auto&s=coopTactics;if(!s.epoch&&(!net.active()||net.isHost()))s.epoch=waveSupport.epoch;
    if(!s.captured&&!shotPath.empty())if(const char* capture=getenv("MW4_COOP_TACTICS_SHOT")) {
        s.captured=true;score=4000;bannerTimer=0;experience.help=false;upg.open=wpnMenuOpen=false;
        if(std::string(capture)=="fieldwork"){waveSupport.open=true;s.page=1;waveSupport.selected=0;}
        else if(std::string(capture)=="wheel"){waveSupport.open=false;keys[g_set.key[ACT_COOP_COMMAND]]=true;s.wheel=true;s.selected=tactics::DEFEND;if(msBotCount()==0)msAddBot(0,1);}
        else if(std::string(capture)=="boss"){waveSupport.open=false;spawnZombieBoss();for(auto&e:enemies)if(e.type==ET_BOSS&&!e.zombie){e.health=e.maxHealth*.45f;s.bosses[e.netId].armor=0;coopBossSource(e);break;}}
        logLine("[coop-tactics-probe] mode=%s capture=1",capture);
    }
    s.clock+=clampf(dt,0,.1f);coopTacticsInput();
    if(net.isHost())for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){if(it->line.rfind("MI CT ",0)!=0){++it;continue;}const bool ok=coopTacticsRequest(it->player,it->line);net.sendToPlayer(it->player,"XCD "+std::to_string(s.epoch)+" "+std::to_string(ok?1:0));it=net.evModeIn.erase(it);}
    else if(net.active())for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();){if(it->rfind("XCD ",0)==0){int epoch,ok;if(sscanf(it->c_str(),"XCD %d %d",&epoch,&ok)==2&&epoch==s.epoch){waveSupport.message=ok?"SQUAD ACTION CONFIRMED":"DENIED / CHECK POINTS, RANGE OR CLEARANCE";waveSupport.messageTime=2.5f;}it=net.evExtraction.erase(it);continue;}if(it->rfind("XCT ",0)!=0){++it;continue;}coopTacticsDecode(*it);it=net.evExtraction.erase(it);}
    if(net.active()&&!net.isHost())return;
    bool changed=false;
    for(auto it=s.bosses.begin();it!=s.bosses.end();){bool present=false;for(const auto&e:enemies)if(e.netId==it->first&&e.alive)present=true;if(!present){for(auto&b:s.builds)if(b.boss==it->first)b.hp=0;it=s.bosses.erase(it);changed=true;}else ++it;}
    for(auto&b:s.builds)if(b.hp>0&&b.expires>s.clock) {
        b.pulse-=dt;
        if(b.kind==2){if(b.pulse<=0){b.pulse=8;if(aliveEnemies()<MAX_ZOMBIES_ALIVE-2){queueZombie(ZK_CRAWLER,ringPoint(b.pos,2,4),0);queueZombie(ZK_CRAWLER,ringPoint(b.pos,2,4),.3f);}}continue;}
        for(auto&e:enemies)if(e.alive&&!e.coopBotId&&flat(e.pos,b.pos)<(b.kind==0?2.2f:3.f)&&std::fabs(e.pos.y-b.pos.y)<1.4f) {
            if(b.kind==0)b.hp=std::max(0.f,b.hp-22*dt);
            else if(b.pulse<=0){e.legHitT=std::max(e.legHitT,2.5f);b.pulse=1.4f;b.hp=std::max(0.f,b.hp-15);const bool old=creditKill;creditKill=false;damageEnemy(e,45*(waveScaling?zbal::gunWaveScale(wave):1.f)*pveDamageMul(),false,e.pos+Vec3(0,.8f,0));creditKill=old;}
        }
    }
    for(auto it=s.builds.begin();it!=s.builds.end();)if(it->hp<=0||it->expires<=s.clock){changed=true;it=s.builds.erase(it);}else ++it;
    if(changed)buildNavGrid();
    s.sync-=dt;const int joined=net.active()?net.peerCount():1;if(changed||s.sync<=0||s.joined!=joined){bool reliable=changed||s.joined!=joined;s.joined=joined;s.sync=.5f;coopTacticsSync(reliable);}
}

void Game::coopTacticsDrawWorld() {
    if(!waveSupportActive())return;sceneShader.set1i("uUseTex",0);
    for(const auto&b:coopTactics.builds)if(b.hp>0&&b.expires>coopTactics.clock){const auto bounds=tactics::bounds(b);sceneShader.setMat4("uModel",Mat4::translation(bounds.center())*Mat4::scaling(bounds.size()));sceneShader.set3f("uBaseColor",b.kind==0?Vec3(.35f,.24f,.13f):b.kind==1?Vec3(.15f,.55f,.65f):Vec3(.8f,.17f,.08f));cubeMesh.draw();}
}
void Game::coopTacticsHud(const Mat4&vp) {
    if(!waveSupportActive()||state!=ST_PLAY)return;const float u=hudUi((float)width,(float)height),cx=width*.5f,cy=height*.5f;
    const auto&s=coopTactics;
    if(s.wheel){hud.rect(cx-190*u,cy-135*u,380*u,270*u,{.01f,.025f,.035f,.94f});hud.centered(fontSmall,cx,cy-118*u,.55f*u,{.5f,1,.75f,1},"COMPANION ORDERS");const Vec2 at[]={{0,-60},{115,0},{0,60},{-115,0}};for(int i=0;i<4;i++){const float x=cx+at[i].x*u,y=cy+at[i].y*u;hud.centered(fontSmall,x,y,.4f*u,i==s.selected?Vec4(1,.8f,.4f,1):Vec4(.8f,.9f,.9f,1),orderName(i));}hud.centered(fontSmall,cx,cy+112*u,.35f*u,{.7f,.8f,.8f,1},"ARROWS CHOOSE / RELEASE "+keyName(g_set.key[ACT_COOP_COMMAND]));}
    for(const auto&b:s.builds)if(b.hp>0&&flat(player.pos,b.pos)<28&&lineOfSight(cameraPos(),b.pos+Vec3(0,2,0))){float x,y;bool visible;projectToScreen(vp,b.pos+Vec3(0,2,0),x,y,visible);if(visible&&y>220*u)hud.centered(fontSmall,x,y,.36f*u,b.kind==2?Vec4(1,.65f,.3f,1):Vec4(.5f,1,.75f,1),(b.kind==0?"BARRICADE ":b.kind==1?"ARC TRAP ":"SUMMON SOURCE ")+std::to_string((int)(100*b.hp/b.maximum))+"%");}
    for(const auto&entry:s.bosses){const auto&b=entry.second;auto enemy=std::find_if(enemies.begin(),enemies.end(),[&](const Enemy&e){return e.netId==b.id&&e.alive;});if(enemy==enemies.end())continue;const std::string counter=b.stagger>0?"INTERRUPTED / ATTACK NOW":b.source?"DESTROY THE SUMMON SOURCE":b.armor>0?"PLATES "+std::to_string((int)(b.armor*100))+"% / HEADSHOTS BYPASS":"EXPOSED / HEADSHOTS INTERRUPT WINDUP";hud.centered(fontSmall,cx,212*u,.38f*u,{1,.75f,.4f,1},counter);}
}
