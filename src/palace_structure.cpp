#include "game.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
bool finitePoint(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<100000000;}
AABB boundsOf(const PalaceStructureDef& d){return {d.center-d.size*.5f,d.center+d.size*.5f};}
constexpr unsigned char breachedFlags=CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV;
}

void Game::structureBuild() {
    christmasStructureBuild();
    if(mapIndex==christmasMapId()){palaceStructures=PalaceStructures();return;}
    unsigned generation=palaceStructures.generation+1;palaceStructures=PalaceStructures();
    palaceStructures.generation=generation;palaceStructures.map=mapIndex;palaceStructures.epoch=throwEpoch;
    if(!palaceOn())return;
    for(const auto& def:palaceStructureLayout()) {
        PalaceStructurePiece piece;piece.health=def.health;piece.collider=(int)colliders.size();
        AABB box=boundsOf(def);box.mat=MAT_WOOD;colliders.push_back(box);palaceStructures.items.push_back(piece);
    }
}
void Game::structureReset() {
    if(mapIndex==christmasMapId()){
        // A delayed throwable epoch update may follow an already committed
        // Christmas role/cover snapshot. Only the role generation can restore
        // its buildings; transport housekeeping must not repair live holes.
        if(christmasStructures.epoch!=christmas.epoch||christmasStructures.turn!=christmas.turn)christmasStructureReset();
        return;
    }
    if(!palaceOn()){palaceStructures.items.clear();palaceStructures.map=mapIndex;return;}
    if(palaceStructures.map!=mapIndex||palaceStructures.items.size()!=palaceStructureLayout().size())return;
    palaceStructures.epoch=throwEpoch;palaceStructures.shooters.clear();palaceStructures.request=0;
    palaceStructures.generation++;palaceStructures.visualRevision++;
    palaceStructures.sync=palaceStructures.baseline=0;
    const auto& defs=palaceStructureLayout();
    for(size_t i=0;i<defs.size();i++) {
        auto& piece=palaceStructures.items[i];palaceStructures.navDirty|=piece.stage==2;
        const int index=piece.collider;piece=PalaceStructurePiece();piece.collider=index;piece.health=defs[i].health;
        if(index>=0&&index<(int)colliders.size()&&length2(colliders[index].center()-defs[i].center)<.001f)colliders[index].flags=0;
    }
    palaceStructures.navDelay=0;
}
int Game::structureRay(const Vec3& origin,const Vec3& direction,float range,float& distance) const {
    if(mapIndex==christmasMapId())return christmasStructureRay(origin,direction,range,distance);
    distance=range;if(!palaceOn()||!finitePoint(origin)||!finitePoint(direction)||!std::isfinite(range)||range<=0)return -1;
    int found=-1;const auto& defs=palaceStructureLayout();
    for(size_t i=0;i<palaceStructures.items.size()&&i<defs.size();i++) {
        if(palaceStructures.items[i].stage==2)continue;
        float enter,leave;
        if(rayAABB(origin,direction,boundsOf(defs[i]),enter,leave)&&enter>.001f&&enter<=distance){distance=enter;found=(int)i;}
    }
    return found;
}
void Game::structureApply(int index,float health,int sequence,bool effects) {
    if(mapIndex==christmasMapId()){if(sequence>0)christmasStructureApply(index,health,(unsigned)sequence,effects);return;}
    if(!palaceOn()||index<0||index>=(int)palaceStructures.items.size()||!std::isfinite(health))return;
    auto& piece=palaceStructures.items[index];const auto& def=palaceStructureLayout()[index];
    if(sequence<=piece.seq||health>piece.health+.01f||health<0||health>def.health)return;
    const int oldStage=piece.stage;piece.health=health;piece.seq=sequence;piece.dirty=true;
    piece.stage=health<=0?2:health<=def.health*.55f?1:0;piece.hitFlash=.12f;
    if(piece.stage==oldStage)return;
    palaceStructures.visualRevision++;
    if(piece.stage==2&&piece.collider>=0&&piece.collider<(int)colliders.size()) {
        // Bounds never move, so the spatial grid remains valid. Every collision
        // consumer observes these flags immediately, including vision and roofs.
        colliders[piece.collider].flags=breachedFlags;
        // The roof has no authored walking access; removing it changes aerial
        // shelter, not any floor route. Avoid rebuilding navigation for every
        // bomb unless an actor has actually reached that height.
        palaceStructures.navDirty|=def.kind!=PS_ROOF||std::any_of(enemies.begin(),enemies.end(),[](const Enemy& e){return e.alive&&e.pos.y>=19.5f;});
    }
    if(!effects||length2(def.center-cameraPos())>180.f*180.f)return;
    if(gameTime-palaceStructures.soundTime>.08f) {
        palaceStructures.soundTime=gameTime;
        audio.playAt(piece.stage==2?SND_AIR_DEBRIS:SND_IMPACT_WOOD,def.center,cameraPos(),cameraRight(),piece.stage==2?.55f:.32f,.85f);
    }
    const int count=piece.stage==2?18:6;
    for(int j=0;j<count&&fxRoom(8);j++) {
        float a=(index*13+j*7)*2.39996f;Particle p;
        p.pos=def.center+Vec3(std::sin(a)*def.size.x*.37f,std::sin(a*.71f)*def.size.y*.35f,std::cos(a)*def.size.z*.37f);
        p.vel={std::sin(a)*2.f,.4f+(j%4)*.4f,std::cos(a)*2.f};
        p.color=j%3?Vec3(.43f,.32f,.23f):Vec3(.64f,.54f,.42f);
        p.life=p.maxLife=.65f+(j%4)*.14f;p.size0=j%3?.08f:.5f;p.size1=j%3?.035f:1.7f;
        p.alpha=j%3?.9f:.20f;p.additive=0;p.texKind=j%3?0:3;p.drag=.8f;p.gravity=j%3?7.f:0;p.streak=j%3?.18f:0;p.bounce=j%3?1:0;fx.ps.push_back(p);
    }
}
bool Game::structureDamage(int index,float damage,const Vec3& source) {
    if(mapIndex==christmasMapId())return christmasStructureDamage(index,damage,source);
    if(!palaceOn()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||!finitePoint(source)||
       !std::isfinite(damage)||damage<=0||damage>25000||index<0||index>=(int)palaceStructures.items.size())return false;
    auto& piece=palaceStructures.items[index];if(piece.stage==2)return false;
    structureApply(index,std::max(0.f,piece.health-damage),piece.seq+1,true);return true;
}
bool Game::structureShot(int owner,int life,int request,int index,int weapon,const Vec3& origin,const Vec3& direction) {
    if(mapIndex==christmasMapId())return christmasStructureShot(owner,life,request,index,weapon,origin,direction);
    if(!palaceOn()||(net.active()&&!net.isHost())||state==ST_MENU||(pvpOn()&&pvpm.over)||
       weapon<0||weapon>=WEAPON_COUNT||WEAPONS[weapon].kind!=0||index<0||index>=(int)palaceStructures.items.size()||
       life<=0||life!=airLife(owner)||request<=0||request>10000000||!finitePoint(origin)||!finitePoint(direction)||
       length(direction)<.98f||length(direction)>1.02f||palaceStructures.items[index].stage==2)return false;
    Vec3 eye,forward;int held;
    if(net.active()) {
        auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0||gunshipOperator(owner)||antiAirOperator(owner))return false;
        eye={p->x,p->y+1.6f,p->z};held=p->weapon;
        forward={-std::sin(p->yaw)*std::cos(p->pitch),std::sin(p->pitch),-std::cos(p->yaw)*std::cos(p->pitch)};
    }else {
        if(owner!=gunshipLocalId()||player.health<=0||state!=ST_PLAY||gunshipActive()||antiAirHandsBusy())return false;
        eye=cameraPos();forward=cameraForward(false);held=curWeapon;
    }
    if(held!=weapon||length(origin-eye)>2.5f||dot(normalize(direction),forward)<.92f)return false;
    if(pvpOn()) {
        const auto* p=pvpm.find(owner);if(!p||!p->alive||!p->present||
            (pvpEvolutionOn()&&pvpm.evolutionWeapon(p->evolutionStage)!=weapon)||
            (worldWarOn()&&!worldWarCanUseWeapon(weapon,p->team)))return false;
    }
    const auto& def=WEAPONS[weapon];auto& shot=palaceStructures.shooters[owner];
    if(shot.life==life&&(request<=shot.request||gameTime-shot.firedAt<60.f/std::max(60.f,def.rpm)*.7f))return false;
    const Vec3 dir=normalize(direction);float distance=0,world=def.range;Vec3 normal;
    rayBallistic(origin,dir,def.range,world,normal);
    if(structureRay(origin,dir,world+.003f,distance)!=index||distance>def.range)return false;
    if(pvpOn())for(const auto& p:pvpm.pl)if(p.id!=owner&&p.present&&p.alive) {
        float enter,leave;if(rayAABB(origin,dir,{p.pos+Vec3(-.38f,0,-.38f),p.pos+Vec3(.38f,1.9f,.38f)},enter,leave)&&enter>.001f&&enter<distance)return false;
    }
    shot.life=life;shot.request=request;shot.firedAt=gameTime;
    const auto& part=palaceStructureLayout()[index];const bool shotgun=def.pellets>1;
    float damage=std::min(100.f,def.damage)*chargeShotMul(owner,weapon)*weaponFalloff(def,distance);
    if(shotgun)damage*=std::min(12,def.pellets)*(distance<12.f?1.5f:.55f);
    else if(part.kind==PS_WALL)damage*=.55f;else if(part.kind==PS_ROOF)damage*=.35f;
    if(pvpOn())pvpm.noteFire(owner,false,false);
    bool changed=structureDamage(index,damage,origin);if(changed)structureSync(true);return changed;
}
bool Game::structureShoot(int index,int weapon,const Vec3& origin,const Vec3& direction) {
    if(mapIndex==christmasMapId())return christmasStructureShoot(index,weapon,origin,direction);
    if(!palaceOn())return false;const int request=++palaceStructures.request,owner=gunshipLocalId();
    if(net.active()&&!net.isHost()) {
        std::ostringstream out;out<<std::fixed<<std::setprecision(5)<<"DR "<<throwEpoch<<' '<<airLife(owner)<<' '<<request<<' '<<index<<' '<<weapon<<' '
            <<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;
        net.sendThrowable(out.str(),true);return true;
    }
    return structureShot(owner,airLife(owner),request,index,weapon,origin,direction);
}
void Game::structureBlast(const Vec3& pos,float radius,float damage,int owner,int weapon) {
    if(mapIndex==christmasMapId()){christmasStructureBlast(pos,radius,damage,owner,weapon);return;}
    if(!palaceOn()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||!finitePoint(pos)||
       !std::isfinite(radius+damage)||radius<=0||radius>40||damage<=0||damage>10000)return;
    const float multiplier=weapon==AIR_WEAPON?10.f:weapon==GUNSHIP_WEAPON?4.f:2.1f;
    std::vector<std::pair<int,float>> hits;const auto& defs=palaceStructureLayout();
    for(size_t i=0;i<palaceStructures.items.size();i++)if(palaceStructures.items[i].stage<2) {
        const AABB box=boundsOf(defs[i]);Vec3 point{clampf(pos.x,box.mn.x,box.mx.x),clampf(pos.y,box.mn.y,box.mx.y),clampf(pos.z,box.mn.z,box.mx.z)};
        Vec3 delta=point-pos;float distance=length(delta),hit;Vec3 normal;
        if(distance>radius)continue;
        if(distance>.08f&&rayWorld(pos,delta/distance,distance-.04f,hit,normal))continue;
        hits.push_back({(int)i,damage*multiplier*(1.f-.65f*distance/radius)});
    }
    // Test all cover against the pre-blast scene, then remove it. One explosion
    // cannot tunnel through successive intact rooms in the same simulation step.
    for(auto hit:hits)structureDamage(hit.first,std::min(25000.f,hit.second),pos);
    if(!hits.empty())structureSync(true);
    (void)owner;
}
void Game::structureUpdate(float dt) {
    if(mapIndex==christmasMapId()){christmasStructureUpdate(dt);return;}
    if(!palaceOn()||!std::isfinite(dt)||dt<0)return;
    dt=std::min(dt,.1f);palaceStructures.sync+=dt;palaceStructures.baseline+=dt;
    for(auto& p:palaceStructures.items)p.hitFlash=std::max(0.f,p.hitFlash-dt);
    if(net.active())for(auto it=palaceStructures.shooters.begin();it!=palaceStructures.shooters.end();)
        if(!net.findById(it->first))it=palaceStructures.shooters.erase(it);else ++it;
    palaceStructures.navDelay=std::max(0.f,palaceStructures.navDelay-dt);
    if(palaceStructures.navDirty&&palaceStructures.navDelay<=0&&(!net.active()||net.isHost())&&
       std::any_of(enemies.begin(),enemies.end(),[](const Enemy& e){return e.alive;})) {
        buildNavGrid();palaceStructures.navDirty=false;palaceStructures.navDelay=2.f;
        for(auto& e:enemies)e.repathT=0;
    }
    if(net.isHost())structureSync(false,palaceStructures.baseline>=2.f);
}
void Game::structureSync(bool reliable,bool full) {
    if(mapIndex==christmasMapId()){christmasStructureSync(reliable,full);return;}
    if(!palaceOn()||!net.active()||!net.isHost()||(!reliable&&!full&&palaceStructures.sync<.1f))return;
    palaceStructures.sync=0;if(full)palaceStructures.baseline=0;
    std::vector<int> pending;for(size_t i=0;i<palaceStructures.items.size();i++) {
        auto& p=palaceStructures.items[i];if(p.dirty||(full&&p.seq>0))pending.push_back((int)i);
    }
    for(size_t start=0;start<pending.size();start+=24) {
        const size_t count=std::min<size_t>(24,pending.size()-start);std::ostringstream out;
        out<<std::fixed<<std::setprecision(2)<<"DS "<<throwEpoch<<' '<<palaceStructures.items.size()<<' '<<count;
        for(size_t k=0;k<count;k++){int index=pending[start+k];auto& p=palaceStructures.items[index];out<<' '<<index<<' '<<p.seq<<' '<<p.health;p.dirty=false;}
        net.sendThrowable(out.str(),reliable);
    }
}
bool Game::structureRead(int sender,const std::string& line) {
    if(mapIndex==christmasMapId())return christmasStructureRead(sender,line);
    if(!palaceOn()||!net.active()||line.size()>700)return false;
    std::istringstream in(line);std::string tag,extra;int epoch;
    if(!(in>>tag>>epoch)||epoch!=throwEpoch)return false;
    if(tag=="DR"&&net.isHost()) {
        int life,request,index,weapon;Vec3 origin,dir;
        if(!(in>>life>>request>>index>>weapon>>origin.x>>origin.y>>origin.z>>dir.x>>dir.y>>dir.z)||in>>extra)return false;
        return structureShot(sender,life,request,index,weapon,origin,dir);
    }
    if(tag!="DS"||net.isHost()||sender!=0)return false;
    int total,count;if(!(in>>total>>count)||total!=(int)palaceStructures.items.size()||total>PALACE_STRUCTURE_LIMIT||count<1||count>24)return false;
    struct Change{int index,seq;float health;};std::vector<Change> incoming(count);std::set<int> unique;
    for(auto& c:incoming)if(!(in>>c.index>>c.seq>>c.health)||c.index<0||c.index>=total||c.seq<1||c.seq>1000000||
        !std::isfinite(c.health)||c.health<0||c.health>palaceStructureLayout()[c.index].health||!unique.insert(c.index).second)return false;
    if(in>>extra)return false;
    for(const auto& c:incoming)structureApply(c.index,c.health,c.seq,palaceStructures.baseline>1.f);
    return true;
}
