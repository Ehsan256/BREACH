#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length(p)<100000;}
Vec3 center(const PalaceHazard& h){return h.pos+Vec3(0,h.kind?.16f:.65f,0);}
float blastRadius(const PalaceHazard& h){return h.kind?4.2f:6.5f;}
}

bool Game::palaceOn() const {return mapIndex==woodenPalaceMapId();}
bool Game::palaceAirTarget(const Vec3& p) const {return !palaceOn()||(p.x>WoodenPalace::minX+1&&p.x<WoodenPalace::maxX-1&&p.z>WoodenPalace::minZ+1&&p.z<WoodenPalace::maxZ-1);}
void Game::palaceReset() {
    structureReset();
    palaceHazards=PalaceHazards();palaceHazards.map=mapIndex;
    if(!palaceOn())return;
    for(const auto& a:WoodenPalace::hazards()) {
        PalaceHazard h;h.pos=a.pos;h.kind=a.kind;h.health=a.kind?18.f:45.f;
        palaceHazards.items.push_back(h);
    }
}
int Game::palaceRay(const Vec3& origin,const Vec3& dir,float range,float& distance) const {
    if(!palaceOn()||!finite(origin)||!finite(dir)||range<=0)return -1;
    int found=-1;distance=range;
    for(size_t i=0;i<palaceHazards.items.size();i++) {
        const auto& h=palaceHazards.items[i];if(h.spent)continue;
        const Vec3 size=h.kind?Vec3(.58f,.11f,.58f):Vec3(.44f,.62f,.44f);
        const Vec3 at=center(h);float entry=0,exitDistance=0;
        if(rayAABB(origin,dir,{at-size,at+size},entry,exitDistance)&&entry>.02f&&entry<distance){distance=entry;found=(int)i;}
    }
    return found;
}
bool Game::palaceShot(int owner,int life,int request,int hazard,int weapon,const Vec3& origin,const Vec3& direction) {
    if(!palaceOn()||(net.active()&&!net.isHost())||state==ST_MENU||(pvpOn()&&pvpm.over)||!finite(origin)||!finite(direction)||
       request<=0||request>10000000||weapon<0||weapon>=WEAPON_COUNT||WEAPONS[weapon].kind!=0||hazard<0||hazard>=(int)palaceHazards.items.size()||
       life!=airLife(owner)||request<=palaceHazards.requests[owner])return false;
    Vec3 eye,forward;int held=weapon;
    if(net.active()) {
        const auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0||gunshipOperator(owner)||antiAirOperator(owner))return false;
        eye={p->x,p->y+1.6f,p->z};held=p->weapon;
        forward={-std::sin(p->yaw)*std::cos(p->pitch),std::sin(p->pitch),-std::cos(p->yaw)*std::cos(p->pitch)};
    } else {
        if(owner!=gunshipLocalId()||player.health<=0||state!=ST_PLAY||gunshipActive()||antiAirHandsBusy())return false;
        eye=cameraPos();forward=cameraForward(false);held=curWeapon;
    }
    if(held!=weapon||length(origin-eye)>2.5f||length(direction)<.95f||length(direction)>1.05f||dot(normalize(direction),forward)<.92f)return false;
    if(pvpOn()){const auto* p=pvpm.find(owner);if(!p||!p->present||!p->alive||p->health<=0||
        (pvpEvolutionOn()&&pvpm.evolutionWeapon(p->evolutionStage)!=weapon)||
        (worldWarOn()&&!worldWarCanUseWeapon(weapon,p->team)))return false;}
    const auto& def=WEAPONS[weapon];
    const auto previous=palaceHazards.shotTime.find(owner);
    // A shotgun is one trigger pull, not nine independent barrel hits.
    if(previous!=palaceHazards.shotTime.end()&&gameTime-previous->second<60.f/std::max(60.f,def.rpm)*.7f)return false;
    const Vec3 dir=normalize(direction);float hit=def.range;Vec3 normal;
    rayBallistic(origin,dir,def.range,hit,normal);
    float propDistance=0;
    if(palaceRay(origin,dir,hit,propDistance)!=hazard)return false;
    if(pvpOn())for(const auto& p:pvpm.pl)if(p.id!=owner&&p.present&&p.alive){
        float entry=0,exitDistance=0;
        if(rayAABB(origin,dir,{p.pos+Vec3(-.38f,0,-.38f),p.pos+Vec3(.38f,1.9f,.38f)},entry,exitDistance)&&entry>0&&entry<propDistance)return false;
    }
    palaceHazards.requests[owner]=request;palaceHazards.shotTime[owner]=gameTime;
    if(pvpOn())pvpm.noteFire(owner,false,false);
    auto& h=palaceHazards.items[hazard];
    h.health=std::max(0.f,h.health-def.damage*chargeShotMul(owner,weapon)*weaponFalloff(def,propDistance));
    if(h.health<=0&&h.fuse<0){h.fuse=h.kind?.65f:.85f;h.seq++;}
    if(net.active())palaceSync(true);
    return true;
}
void Game::palaceShoot(int hazard,int weapon,const Vec3& origin,const Vec3& dir) {
    const int request=++palaceHazards.request,owner=gunshipLocalId();
    if(net.active()&&!net.isHost()) {
        std::ostringstream out;out<<std::fixed<<std::setprecision(5)<<"WR "<<throwEpoch<<' '<<airLife(owner)<<' '<<request<<' '<<hazard<<' '<<weapon<<' '
           <<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<dir.x<<' '<<dir.y<<' '<<dir.z;
        net.sendThrowable(out.str(),true);
    } else palaceShot(owner,airLife(owner),request,hazard,weapon,origin,dir);
}
void Game::palaceBlast(const Vec3& pos,float radius) {
    if(!palaceOn()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||!finite(pos)||!std::isfinite(radius)||radius<=0)return;
    for(auto& h:palaceHazards.items)if(!h.spent&&h.fuse<0) {
        const Vec3 delta=center(h)-pos;const float distance=length(delta);float t;Vec3 normal;
        if(distance>radius||std::fabs(delta.y)>2.2f)continue;
        if(distance>.1f&&rayWorld(pos,normalize(delta),distance-.08f,t,normal))continue;
        h.health=0;h.fuse=.45f;h.seq++;
    }
}
void Game::palaceDetonate(int index) {
    if(!palaceOn()||index<0||index>=(int)palaceHazards.items.size()||(net.active()&&!net.isHost()))return;
    auto& h=palaceHazards.items[index];if(h.spent)return;
    h.spent=true;h.presented=true;h.health=0;h.fuse=0;h.seq++;
    const Vec3 at=center(h);const float radius=blastRadius(h),damage=h.kind?115.f:175.f;
    explodeFx(at,radius);audio.playAt(SND_EXPLOSION,at,cameraPos(),cameraRight(),.8f,.85f);
    auto amount=[&](const Vec3& feet){
        const Vec3 target=feet+Vec3(0,.9f,0),delta=target-at;const float d=length(delta);float t;Vec3 normal;
        if(d>=radius||std::fabs(feet.y-h.pos.y)>2.2f||
           (d>.1f&&rayWorld(at,normalize(delta),d-.08f,t,normal)))return 0.f;
        return damage*clampf(1-d/radius,0,1);
    };
    if(pvpOn()) {
        // Neutral environmental damage affects either team without advancing Gun Game.
        for(auto& p:pvpm.pl)if(p.present&&p.alive){float d=amount(p.pos);if(d>0)pvpDamage(-1,p.id,d,false,at,-1);}
    } else {
        bool saved=creditKill;creditKill=false;
        for(auto& e:enemies)if(e.alive){float d=amount(e.pos);if(d>0)damageEnemy(e,d,false,e.pos+Vec3(0,1,0),false,-2);}
        creditKill=saved;
        if(net.active())for(auto& p:net.players())if(p.alive){float d=amount(p.local?player.pos:Vec3(p.x,p.y,p.z));if(d>0)net.damageClient(p.id,d,at.x,at.z);}
        if(!net.active()&&player.health>0){float d=amount(player.pos);if(d>0)damagePlayer(d,at);}
    }
    structureBlast(at,radius,damage,-1,-2);
    if(net.active()){
        net.sendThrowable("WX "+std::to_string(throwEpoch)+" "+std::to_string(index)+" "+std::to_string(h.seq),true);
        palaceSync(true);
    }
}
void Game::palaceUpdate(float dt) {
    if(!palaceOn()||state==ST_MENU||!std::isfinite(dt)||dt<0||(pvpOn()&&pvpm.over))return;
    if(palaceHazards.map!=mapIndex)palaceReset();
    dt=std::min(dt,.1f);palaceHazards.sync+=dt;
    const bool authority=!net.active()||net.isHost();
    for(size_t i=0;i<palaceHazards.items.size();i++) {
        auto& h=palaceHazards.items[i];if(h.spent)continue;
        if(h.fuse>=0) {h.fuse=std::max(0.f,h.fuse-dt);if(authority&&h.fuse<=0)palaceDetonate((int)i);continue;}
        if(!authority||!h.kind)continue;
        auto entry=[&](const Vec3& p){Vec3 d=p-h.pos;return std::fabs(d.y)<.55f&&d.x*d.x+d.z*d.z<.85f*.85f;};
        bool pressed=false;
        if(pvpOn()){for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.health>0&&!pvpm.isProtected(p.id)&&entry(p.pos)){pressed=true;break;}}
        else {
            if(net.active()){for(const auto& p:net.players())if(p.alive&&entry(p.local?player.pos:Vec3(p.x,p.y,p.z))){pressed=true;break;}}
            else pressed=player.health>0&&entry(player.pos);
            if(!pressed)for(const auto& e:enemies)if(e.alive&&entry(e.pos)){pressed=true;break;}
        }
        if(pressed){h.fuse=1.25f;h.seq++;audio.playAt(SND_UI_HOVER,center(h),cameraPos(),cameraRight(),.65f,.75f);if(net.active())palaceSync(true);}
    }
    if(authority&&net.active())palaceSync(false);
}
void Game::palaceSync(bool reliable) {
    if(!palaceOn()||!net.active()||!net.isHost()||(!reliable&&palaceHazards.sync<.5f))return;
    palaceHazards.sync=0;
    // Static authored positions are shared. One bounded snapshot handles late joins.
    std::ostringstream out;out<<"WS "<<throwEpoch<<' '<<palaceHazards.items.size();
    for(const auto& h:palaceHazards.items)out<<' '<<h.seq<<' '<<(h.spent?1:0)<<' '<<(h.fuse<0?-1:(int)std::ceil(h.fuse*1000));
    net.sendThrowable(out.str(),reliable);
}
bool Game::palaceRead(int sender,const std::string& line) {
    if(!palaceOn()||!net.active()||line.size()>700)return false;
    if(palaceHazards.map!=mapIndex)palaceReset();
    std::istringstream in(line);std::string tag,extra;int epoch;
    if(!(in>>tag>>epoch)||epoch!=throwEpoch)return false;
    if(tag=="WR"&&net.isHost()) {
        int life,request,index,weapon;Vec3 origin,dir;
        if(!(in>>life>>request>>index>>weapon>>origin.x>>origin.y>>origin.z>>dir.x>>dir.y>>dir.z)||in>>extra)return false;
        return palaceShot(sender,life,request,index,weapon,origin,dir);
    }
    if(net.isHost()||sender!=0)return false;
    if(tag=="WX") {
        int index,seq;if(!(in>>index>>seq)||in>>extra||index<0||index>=(int)palaceHazards.items.size()||seq<1||seq>100000)return false;
        auto& h=palaceHazards.items[index];if(seq<h.seq||h.presented)return false;
        h.spent=h.presented=true;h.seq=seq;h.health=0;h.fuse=0;
        explodeFx(center(h),blastRadius(h));audio.playAt(SND_EXPLOSION,center(h),cameraPos(),cameraRight(),.8f,.85f);return true;
    }
    if(tag!="WS")return false;
    size_t count;if(!(in>>count)||count!=palaceHazards.items.size())return false;
    struct State{int seq,spent,fuse;};std::vector<State> incoming(count);
    for(auto& s:incoming)if(!(in>>s.seq>>s.spent>>s.fuse)||s.seq<0||s.seq>100000||(s.spent!=0&&s.spent!=1)||s.fuse< -1||s.fuse>1500)return false;
    if(in>>extra)return false;
    for(size_t i=0;i<count;i++) {
        auto& h=palaceHazards.items[i];auto s=incoming[i];if(s.seq<h.seq||h.spent)continue;
        // A late join adopts spent props without replaying old explosions.
        if(s.spent){h.spent=true;h.health=0;h.fuse=0;}
        else if(s.fuse>=0){float fuse=s.fuse/1000.f;h.fuse=h.seq==s.seq&&h.fuse>=0?std::min(h.fuse,fuse):fuse;h.health=0;}
        h.seq=s.seq;
    }
    return true;
}
