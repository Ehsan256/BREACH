#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

struct RecoveryRules {
static int epochOf(const Game& g){return g.gameMode==MODE_EXTRACTION?g.ex.epoch:g.pvpOn()?g.pvpm.epoch:g.wave;}
static int lifeOf(const Game& g,int id){if(g.gameMode==MODE_EXTRACTION)return id>0&&id<32?g.exLife.slots[id].life:0;auto* p=g.pvpm.find(id);return g.pvpOn()&&p?p->life:0;}
static bool sameBounds(const Game& g,const Vec3& p){return p.x>=g.bounds.minX+1.1f&&p.x<=g.bounds.maxX-1.1f&&p.z>=g.bounds.minZ+1.1f&&p.z<=g.bounds.maxZ-1.1f;}
static bool safeSpot(const Game& g,const Vec3& p,float height) {
    if(!sameBounds(g,p)||g.circleBlocked(p.x,p.z,p.y,.34f,height,0)||g.trav.deepAt(p.x,p.z,p.y))return false;
    for(const auto& hazard:g.trav.kills)if(p.x>=hazard.box.mn.x&&p.x<=hazard.box.mx.x&&p.z>=hazard.box.mn.z&&p.z<=hazard.box.mx.z&&p.y>=hazard.box.mn.y&&p.y<=hazard.box.mx.y)return false;
    return std::fabs(g.groundHeightAt(p.x,p.z,.34f,p.y,0)-p.y)<.08f;
}
static bool localPath(const Game& g,const Vec3& from,const Vec3& to,float height) {
    if(length(to-from)>1.6f||std::fabs(to.y-from.y)>.55f)return false;
    for(float y:{.3f,std::max(.3f,height-.2f)}) {
        Vec3 delta=to-from;const float distance=length(delta);if(distance<.001f)return false;
        float hit=0;Vec3 normal;
        if(g.rayWorld(from+Vec3(0,y,0),delta/distance,distance,hit,normal)&&hit<distance-.12f)return false;
    }
    return true;
}
};

bool Game::playerRecoveryTry(int id,Vec3& pos,float height) {
    if((net.active()&&!net.isHost())||huntOn())return false;
    auto it=playerRecovery.actors.find(id);if(it==playerRecovery.actors.end())return false;
    auto& actor=it->second;
    if(actor.cooldown>0||actor.blocked<.75f||actor.epoch!=RecoveryRules::epochOf(*this)||actor.life!=RecoveryRules::lifeOf(*this,id)||!circleBlocked(pos.x,pos.z,pos.y,.34f,height,0))return false;
    for(auto spot=actor.safe.rbegin();spot!=actor.safe.rend();++spot) {
        if(playerRecovery.clock-spot->at>8||!RecoveryRules::safeSpot(*this,spot->pos,height)||!RecoveryRules::localPath(*this,spot->pos,pos,height))continue;
        pos=spot->pos;actor.cooldown=8;actor.blocked=0;actor.safe.clear();
        if(id==(net.active()?net.myId():1)){player.pos=pos;player.vel={};player.mantleT=0;player.launch=rpg::Launch();addFeed("POSITION RECOVERED / EQUIPMENT PRESERVED",{.6f,.9f,.75f});}
        if(auto* peer=net.findById(id)){peer->x=peer->rx=pos.x;peer->y=peer->ry=pos.y;peer->z=peer->rz=pos.z;}
        if(auto* p=pvpm.find(id))p->pos=pos;
        if(gameMode==MODE_EXTRACTION&&id>0&&id<32){exLife.slots[id].pos=pos;exLife.dirty=true;}
        if(net.isHost()) {
            std::ostringstream out;out<<"XUR "<<id<<' '<<mapIndex<<' '<<gameMode<<' '<<RecoveryRules::epochOf(*this)<<' '<<RecoveryRules::lifeOf(*this,id)<<' '<<++playerRecovery.sequence<<' '<<pos.x<<' '<<pos.y<<' '<<pos.z;
            net.sendExtraction(out.str(),true);
        }
        return true;
    }
    return false;
}
void Game::playerRecoveryUpdate(float dt) {
    if(playerRecovery.map!=mapIndex||playerRecovery.mode!=gameMode){playerRecovery=PlayerRecovery();playerRecovery.map=mapIndex;playerRecovery.mode=gameMode;}
    if(state==ST_MENU||state==ST_PAUSE&&!net.active()||huntOn())return;
    dt=clampf(dt,0,.1f);playerRecovery.clock+=dt;playerRecovery.sample-=dt;playerRecovery.requestT-=dt;
    if(playerRecovery.sample>0)return;
    playerRecovery.sample=.1f;
    if(net.active()&&!net.isHost()) {
        if(state==ST_PLAY&&player.health>0&&playerRecovery.requestT<=0&&!player.launch.active&&player.mantleT<=0&&circleBlocked(player.pos.x,player.pos.z,player.pos.y,.34f,player.crouched?1.1f:1.8f,0)) {
            std::ostringstream out;out<<"MI UR "<<mapIndex<<' '<<gameMode<<' '<<RecoveryRules::epochOf(*this)<<' '<<RecoveryRules::lifeOf(*this,net.myId())<<' '<<++playerRecovery.request;net.sendModeInput(out.str());playerRecovery.requestT=1;
        }
        return;
    }
    auto sample=[&](int id,Vec3 pos,float height,bool alive) {
        auto& actor=playerRecovery.actors[id];
        const int epoch=RecoveryRules::epochOf(*this),life=RecoveryRules::lifeOf(*this,id);
        if(actor.epoch!=epoch||actor.life!=life||!alive){actor=RecoveryActor();actor.epoch=epoch;actor.life=life;}
        if(!alive)return;
        actor.cooldown=std::max(0.f,actor.cooldown-.1f);
        if(RecoveryRules::safeSpot(*this,pos,height)) {
            actor.blocked=0;
            if(actor.safe.empty()||length(pos-actor.safe.back().pos)>.08f)actor.safe.push_back({pos,playerRecovery.clock});
            else actor.safe.back().at=playerRecovery.clock;
            while(actor.safe.size()>24)actor.safe.pop_front();
        } else if(circleBlocked(pos.x,pos.z,pos.y,.34f,height,0)){actor.blocked+=.1f;playerRecoveryTry(id,pos,height);}
        else actor.blocked=0;
    };
    if(net.active())for(const auto& peer:net.players()) {
        if(peer.local){if(!player.launch.active&&player.mantleT<=0&&!gunshipOperator(peer.id)&&!antiAirOperator(peer.id))sample(peer.id,player.pos,player.crouched?1.1f:1.8f,player.health>0&&state==ST_PLAY);}
        else sample(peer.id,{peer.x,peer.y,peer.z},peer.presentation.flags&WP_CROUCH?1.1f:1.8f,peer.alive);
    }
    else if(!player.launch.active&&player.mantleT<=0&&!gunshipOperator(1)&&!antiAirOperator(1))sample(1,player.pos,player.crouched?1.1f:1.8f,player.health>0&&state==ST_PLAY);
}
void Game::playerRecoveryNetPump() {
    if(!net.active())return;
    if(net.isHost())for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(it->line.rfind("MI UR ",0)!=0){++it;continue;}
        std::istringstream in(it->line);std::string mi,tag,extra;int map,mode,epoch,life,request;
        auto* peer=net.findById(it->player);
        if(in>>mi>>tag>>map>>mode>>epoch>>life>>request&&!(in>>extra)&&peer&&peer->alive&&map==mapIndex&&mode==gameMode&&epoch==RecoveryRules::epochOf(*this)&&life==RecoveryRules::lifeOf(*this,peer->id)&&request>0&&request<10000000) {
            auto& actor=playerRecovery.actors[peer->id];
            if(request>actor.request&&playerRecovery.clock-actor.lastRequest>.75f){actor.request=request;actor.lastRequest=playerRecovery.clock;Vec3 pos(peer->x,peer->y,peer->z);playerRecoveryTry(peer->id,pos,peer->presentation.flags&WP_CROUCH?1.1f:1.8f);}
        }
        it=net.evModeIn.erase(it);
    }
    else for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();) {
        if(it->rfind("XUR ",0)!=0){++it;continue;}
        std::istringstream in(*it);std::string tag,extra;int id,map,mode,epoch,life,seq;Vec3 pos;
        if(in>>tag>>id>>map>>mode>>epoch>>life>>seq>>pos.x>>pos.y>>pos.z&&!(in>>extra)&&id==net.myId()&&map==mapIndex&&mode==gameMode&&epoch==RecoveryRules::epochOf(*this)&&life==RecoveryRules::lifeOf(*this,id)&&seq>playerRecovery.seen&&std::isfinite(pos.x+pos.y+pos.z)&&state==ST_PLAY&&player.health>0&&length(pos-player.pos)<=1.65f&&RecoveryRules::safeSpot(*this,pos,player.crouched?1.1f:1.8f)) {
            playerRecovery.seen=seq;player.pos=pos;player.vel={};player.mantleT=0;player.launch=rpg::Launch();addFeed("POSITION RECOVERED / EQUIPMENT PRESERVED",{.6f,.9f,.75f});
        }
        it=net.evExtraction.erase(it);
    }
}
