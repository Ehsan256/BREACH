#include "game.h"
#include "level_rocket_riot.h"
#include "rocket_riot_cover.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace {
bool finitePoint(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<1000000;}
AABB boundsOf(const RocketRiotCoverDef& d){return {d.center-d.size*.5f,d.center+d.size*.5f};}
constexpr unsigned char destroyedFlags=CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV;
}
const std::vector<RocketRiotCoverDef>& rocketRiotCoverLayout() {
    static const std::vector<RocketRiotCoverDef> defs=[] {
        std::vector<RocketRiotCoverDef> out;
        for(int x:{-1,1})for(int z:{-1,1}) {
            out.push_back({{x*6.8f,1.05f,z*7.f},{3.4f,2.1f,1.2f},180,{.56f,.40f,.23f}});
            out.push_back({{x*9,1.05f,z*16.f},{1.2f,2.1f,4},180,{.48f,.35f,.22f}});
            out.push_back({{x*20,4.3f,z*5.8f},{3.8f,1.6f,1.1f},150,{.62f,.44f,.24f}});
            out.push_back({{x*3,1.05f,z*12.f},{2.6f,2.1f,1.2f},180,{.56f,.40f,.23f}});
        }
        return out;
    }();return defs;
}
void Game::riotCoverBuild() {
    const unsigned generation=riotCover.generation+1;riotCover=RocketRiotCover();
    riotCover.generation=generation;riotCover.map=mapIndex;riotCover.epoch=throwEpoch;
    if(mapIndex!=rocketRiotMapId())return;
    for(const auto& def:rocketRiotCoverLayout()) {
        RocketRiotCoverPiece piece;piece.health=def.health;piece.collider=(int)colliders.size();
        auto box=boundsOf(def);box.mat=MAT_WOOD;colliders.push_back(box);riotCover.items.push_back(piece);
    }
}
void Game::riotCoverReset() {
    if(mapIndex!=rocketRiotMapId()){riotCover.items.clear();riotCover.map=mapIndex;return;}
    if(riotCover.map!=mapIndex||riotCover.items.size()!=rocketRiotCoverLayout().size())return;
    riotCover.epoch=throwEpoch;riotCover.generation++;riotCover.revision++;riotCover.sync=riotCover.baseline=0;
    const auto& defs=rocketRiotCoverLayout();
    for(size_t i=0;i<defs.size();i++) {
        auto& piece=riotCover.items[i];riotCover.navDirty|=piece.stage==2;
        const int index=piece.collider;piece=RocketRiotCoverPiece();piece.collider=index;piece.health=defs[i].health;
        if(index>=0&&index<(int)colliders.size()&&length2(colliders[index].center()-defs[i].center)<.001f)colliders[index].flags=0;
    }
    riotCover.navDelay=0;
}
void Game::riotCoverApply(int index,float health,int sequence,bool effects) {
    if(mapIndex!=rocketRiotMapId()||index<0||index>=(int)riotCover.items.size()||!std::isfinite(health))return;
    auto& piece=riotCover.items[index];const auto& def=rocketRiotCoverLayout()[index];
    if(sequence<=piece.seq||sequence>1000000||health>piece.health+.01f||health<0||health>def.health)return;
    const int oldStage=piece.stage;piece.health=health;piece.seq=sequence;piece.dirty=true;
    piece.stage=health<=0?2:health<=def.health*.55f?1:0;
    if(piece.stage==oldStage)return;
    riotCover.revision++;
    if(piece.stage==2&&piece.collider>=0&&piece.collider<(int)colliders.size()) {
        colliders[piece.collider].flags=destroyedFlags;riotCover.navDirty=true;
    }
    if(!effects||length2(def.center-cameraPos())>95.f*95.f)return;
    if(gameTime-riotCover.soundTime>.08f) {
        riotCover.soundTime=gameTime;
        audio.playAt(piece.stage==2?SND_AIR_DEBRIS:SND_IMPACT_WOOD,def.center,cameraPos(),cameraRight(),piece.stage==2?.58f:.32f,.95f);
    }
    for(int j=0;j<(piece.stage==2?22:7)&&fxRoom(8);j++) {
        const float a=(index*13+j*7)*2.39996f;Particle p;
        p.pos=def.center+Vec3(std::sin(a)*def.size.x*.35f,std::sin(a*.71f)*def.size.y*.35f,std::cos(a)*def.size.z*.35f);
        p.vel={std::sin(a)*3.3f,.8f+(j%4)*.6f,std::cos(a)*3.3f};
        p.color=j%4?def.tint:Vec3(.67f,.58f,.45f);
        p.life=p.maxLife=.6f+(j%4)*.15f;p.size0=j%4?.09f:.65f;p.size1=j%4?.04f:2.1f;
        p.alpha=j%4?.95f:.19f;p.additive=0;p.texKind=j%4?0:3;p.drag=.9f;p.gravity=j%4?8.f:0;
        p.streak=j%4?.23f:0;p.bounce=j%4?1:0;fx.ps.push_back(p);
    }
}
void Game::riotCoverBlast(const Vec3& pos,float radius,float damage,int owner) {
    if(mapIndex!=rocketRiotMapId()||(net.active()&&!net.isHost())||(pvpOn()&&pvpm.over)||!finitePoint(pos)||
       !std::isfinite(radius)||!std::isfinite(damage)||radius<=0||radius>RIOT_BLAST_RADIUS*2||damage<=0||damage>2000)return;
    std::vector<std::pair<int,float>> hits;const auto& defs=rocketRiotCoverLayout();
    // Resolve occlusion before breaking anything. A single round cannot tunnel
    // through a surviving wall or successive layers of previously solid cover.
    for(size_t i=0;i<riotCover.items.size();i++)if(riotCover.items[i].stage<2) {
        const auto box=boundsOf(defs[i]);
        const Vec3 point{clampf(pos.x,box.mn.x,box.mx.x),clampf(pos.y,box.mn.y,box.mx.y),clampf(pos.z,box.mn.z,box.mx.z)};
        const Vec3 delta=point-pos;const float distance=length(delta);float hit;Vec3 normal;
        if(distance>radius)continue;
        if(distance>.08f&&rayWorld(pos,delta/distance,distance-.04f,hit,normal))continue;
        hits.push_back({(int)i,damage*1.8f*(1.f-.65f*distance/radius)});
    }
    for(auto hit:hits){auto& p=riotCover.items[hit.first];riotCoverApply(hit.first,std::max(0.f,p.health-hit.second),p.seq+1,true);}
    if(!hits.empty())riotCoverSync(true);
    (void)owner;
}
void Game::riotCoverUpdate(float dt) {
    if(mapIndex!=rocketRiotMapId()||!std::isfinite(dt)||dt<0)return;
    dt=std::min(dt,.1f);riotCover.sync+=dt;riotCover.baseline+=dt;riotCover.navDelay=std::max(0.f,riotCover.navDelay-dt);
    if(riotCover.navDirty&&riotCover.navDelay<=0&&(!net.active()||net.isHost())&&
       std::any_of(enemies.begin(),enemies.end(),[](const Enemy& e){return e.alive;})) {
        buildNavGrid();riotCover.navDirty=false;riotCover.navDelay=1.5f;
        for(auto& e:enemies)e.repathT=0;
    }
    if(net.isHost())riotCoverSync(false,riotCover.baseline>=2.f);
}
void Game::riotCoverSync(bool reliable,bool full) {
    if(mapIndex!=rocketRiotMapId()||!net.isHost()||(!reliable&&!full&&riotCover.sync<.1f))return;
    riotCover.sync=0;if(full)riotCover.baseline=0;
    std::vector<int> pending;for(size_t i=0;i<riotCover.items.size();i++)if(riotCover.items[i].dirty||(full&&riotCover.items[i].seq>0))pending.push_back((int)i);
    if(pending.empty())return;
    std::ostringstream out;out<<std::fixed<<std::setprecision(2)<<"RCV 1 "<<throwEpoch<<' '<<riotCover.items.size()<<' '<<pending.size();
    for(int index:pending){auto& p=riotCover.items[index];out<<' '<<index<<' '<<p.seq<<' '<<p.health;p.dirty=false;}
    net.sendThrowable(out.str(),reliable);
}
bool Game::riotCoverRead(int sender,const std::string& line) {
    if(mapIndex!=rocketRiotMapId()||!net.active()||net.isHost()||sender!=0||line.size()>700)return false;
    std::istringstream in(line);std::string tag,extra;int version,epoch,total,count;
    if(!(in>>tag>>version>>epoch>>total>>count)||tag!="RCV"||version!=1||epoch!=throwEpoch||total!=(int)riotCover.items.size()||
       total!=(int)rocketRiotCoverLayout().size()||count<1||count>total)return false;
    struct Change{int index,seq;float health;};std::vector<Change> incoming(count);std::set<int> unique;
    for(auto& c:incoming)if(!(in>>c.index>>c.seq>>c.health)||c.index<0||c.index>=total||c.seq<1||c.seq>1000000||
       !std::isfinite(c.health)||c.health<0||c.health>rocketRiotCoverLayout()[c.index].health||!unique.insert(c.index).second)return false;
    if(in>>extra)return false;
    for(const auto& c:incoming)riotCoverApply(c.index,c.health,c.seq,riotCover.baseline>1);
    return true;
}
