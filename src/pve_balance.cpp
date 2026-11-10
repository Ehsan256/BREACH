#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace pve {
namespace {float bounded(float x,float lo,float hi){return std::max(lo,std::min(hi,x));}}
Plan plan(int wave,bool zombie,int humans,int bots,float previousPressure,const Result* previous) {
    Plan p;p.humans=std::max(1,std::min(8,humans));p.bots=std::max(0,std::min(12,bots));
    if(previous&&previous->seconds>0&&previous->budget>0) {
        const float crew=std::max(1,previous->humans);
        const float expected=25.f+previous->budget*2.f/crew;
        const float pace=bounded(expected/std::max(1.f,previous->seconds),.5f,1.5f)-1.f;
        const float attrition=bounded(previous->damage/(100.f*crew),0,2);
        const float downs=bounded(previous->downs/crew,0,2);
        const float target=bounded(1.04f+.18f*pace-.14f*attrition-.18f*downs,.72f,1.12f);
        p.pressure=bounded(previousPressure+bounded((target-previousPressure)*.5f,-.08f,.06f),.72f,1.12f);
    }
    p.hpMul=bounded(1.f+(p.pressure-1.f)*.5f,.86f,1.04f);
    p.damageMul=1.f+std::max(0.f,1.f-p.pressure)*.5f;
    p.countMul=std::min(3.6f,1.f+.5f*(p.humans-1)+.15f*std::min(p.bots,4))*p.pressure;
    const int w=std::max(1,std::min(1000,wave));
    const int base=zombie?std::min(48,8+(int)std::floor((w-1)*1.8f)+(w-1)/3):std::min(30,3+w*2);
    const int limit=zombie?std::min(96,48+12*(p.humans-1)+4*std::min(p.bots,4)):std::min(72,30+6*(p.humans-1)+2*std::min(p.bots,4));
    p.total=std::max(zombie?8:5,std::min(limit,(int)std::lround(base*p.countMul)));
    const float parallel=(zombie?8+std::min(w,16):std::min(4+w,10))*(1.f+.3f*(p.humans-1)+.1f*std::min(p.bots,4))*p.pressure;
    p.aliveCap=std::max(zombie?8:4,std::min(zombie?60:24,(int)std::lround(parallel)));
    return p;
}
std::string encode(int map,int mode,const State& s) {
    std::ostringstream out;out<<"XBA "<<map<<' '<<mode<<' '<<s.wave<<' '<<s.seq<<' '<<s.pressure<<' '<<s.hpMul<<' '<<s.damageMul<<' '<<s.countMul<<' '<<s.humans<<' '<<s.bots<<' '<<s.total<<' '<<s.aliveCap;return out.str();
}
bool decode(const std::string& line,int& map,int& mode,State& out) {
    std::istringstream in(line);std::string tag,extra;State s;int m,k;
    if(!(in>>tag>>m>>k>>s.wave>>s.seq>>s.pressure>>s.hpMul>>s.damageMul>>s.countMul>>s.humans>>s.bots>>s.total>>s.aliveCap)||tag!="XBA"||in>>extra)return false;
    for(float f:{s.pressure,s.hpMul,s.damageMul,s.countMul})if(!std::isfinite(f))return false;
    if(m<0||m>=mapDefCount()||(k!=MODE_ZOMBIE&&k!=MODE_SURVIVAL)||s.wave<1||s.wave>100000||s.seq<1||s.pressure<.719f||s.pressure>1.121f||s.hpMul<.859f||s.hpMul>1.041f||s.damageMul<1||s.damageMul>1.141f||s.countMul<.7f||s.countMul>4.1f||s.humans<1||s.humans>8||s.bots<0||s.bots>12||s.total<1||s.total>96||s.aliveCap<1||s.aliveCap>60)return false;
    s.mode=k;map=m;mode=k;out=s;return true;
}
}

bool Game::pveAdaptiveOn() const {
    return waveScaling&&!pvpOn()&&(gameMode==MODE_ZOMBIE||gameMode==MODE_SURVIVAL);
}
void Game::pveWaveStart() {
    if(!pveAdaptiveOn()||(net.active()&&!net.isHost()))return;
    int humans=0;
    if(net.active()){for(const auto& peer:net.players())if(peer.alive&&!peer.disconnected)humans++;}
    else humans=player.health>0?1:0;
    const bool prior=pveBalance.mode==gameMode&&pveBalance.wave==wave-1;
    const auto next=pve::plan(wave,gameMode==MODE_ZOMBIE,humans,msBotCount(),pveBalance.pressure,prior?&pveBalance.result:nullptr);
    static_cast<pve::Plan&>(pveBalance)=next;
    pveBalance.wave=wave;pveBalance.mode=gameMode;pveBalance.result={};
    pveBalance.result.budget=next.total;pveBalance.result.humans=next.humans;
    pveBalance.lastHealth.clear();pveBalance.lastAlive.clear();pveBalance.sync=0;
    if(wave>1)addFeed(pveBalance.pressure<.92f?"SQUAD RECOVERY / LIGHTER NEXT WAVE":"WEAPONS CALIBRATED / U TO UPGRADE",{.5f,.9f,.75f});
}
float Game::pveHealthMul(bool boss) const {
    if(!pveAdaptiveOn()||pveBalance.wave!=wave||pveBalance.mode!=gameMode)return 1;
    return pveBalance.hpMul*(boss?1.f+.25f*(pveBalance.humans-1):1.f);
}
float Game::pveDamageMul() const {
    return pveAdaptiveOn()&&pveBalance.wave==wave&&pveBalance.mode==gameMode?pveBalance.damageMul:1;
}
void Game::pveUpdate(float dt) {
    if(!pveAdaptiveOn()||(net.active()&&!net.isHost())||pveBalance.wave!=wave||pveBalance.mode!=gameMode)return;
    if(state!=ST_PLAY&&state!=ST_DEAD&&!(state==ST_PAUSE&&net.active()))return;
    if(!waveClear) {
        pveBalance.result.seconds+=clampf(dt,0,.25f);
        auto sample=[&](int id,float hp,bool alive) {
            auto old=pveBalance.lastHealth.find(id);
            if(old!=pveBalance.lastHealth.end())pveBalance.result.damage+=std::max(0.f,old->second-hp);
            auto previous=pveBalance.lastAlive.find(id);
            if(previous!=pveBalance.lastAlive.end()&&previous->second&&!alive)pveBalance.result.downs++;
            pveBalance.lastHealth[id]=hp;pveBalance.lastAlive[id]=alive;
        };
        if(net.active())for(const auto& peer:net.players())sample(peer.id,peer.local?player.health:peer.health,peer.local?player.health>0:peer.alive);
        else sample(1,player.health,player.health>0);
    }
    pveBalance.sync-=std::max(0.f,dt);
    if(net.isHost()&&pveBalance.sync<=0){++pveBalance.seq;net.sendExtraction(pve::encode(mapIndex,gameMode,pveBalance),true);pveBalance.sync=2;}
}
void Game::pveNetPump() {
    if(!net.active()||net.isHost())return;
    for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();) {
        if(it->rfind("XBA ",0)!=0){++it;continue;}
        int map,mode;pve::State incoming;
        if(pve::decode(*it,map,mode,incoming)&&map==mapIndex&&mode==gameMode&&incoming.seq>pveBalance.seen&&incoming.wave>=wave) {
            incoming.seen=incoming.seq;pveBalance=incoming;
        }
        it=net.evExtraction.erase(it);
    }
}
