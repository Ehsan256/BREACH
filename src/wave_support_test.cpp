#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runWaveSupportTests(Game&) {
    int failures=0;auto check=[&](bool ok,const char* name){logLine("[wave-support] %s %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.gameMode=MODE_ZOMBIE;g.demo=false;g.state=ST_PLAY;g.waveScaling=false;g.wave=6;g.player.health=100;g.playerSpawn={0,0,0};
    g.bounds={-35,35,-35,35};g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();g.buildNavGrid();
    g.waveSupportReset();g.waveSupport.seed=12345;g.waveSupportStart();g.player.pos=g.waveSupport.station;g.score=4000;
    for(auto& weapon:g.weapons)weapon.reserve=0;
    const int epoch=g.waveSupport.epoch;
    check(g.waveSupportBuy(0,epoch,0,1,WSA_AMMO)&&g.score==3400&&g.weapons[W_M4].reserve>0,"paid team ammo spends the shared pool and grants reserve ammunition");
    int ammo=g.weapons[W_M4].reserve;
    check(!g.waveSupportBuy(0,epoch,0,1,WSA_AMMO)&&g.score==3400&&g.weapons[W_M4].reserve==ammo,"duplicate request cannot double spend or double grant");
    g.waveSupport.clock+=3;
    check(!g.waveSupportBuy(0,epoch,0,2,WSA_AMMO)&&g.score==3400,"team ammo enforces its independent 45 second cooldown");
    check(g.waveSupportBuy(0,epoch,0,3,WSA_DEFENSE)&&g.score==2400&&g.waveSupport.defense.hp==150,"team defense is a paid temporary sentry");
    const float expiry=g.waveSupport.defense.expire;g.waveSupport.defense.hp=40;g.waveSupport.clock+=3;
    check(g.waveSupportBuy(0,epoch,0,4,WSA_REPAIR)&&g.score==2100&&g.waveSupport.defense.hp==150&&g.waveSupport.defense.expire==expiry,"repair spends points and restores health without extending sentry lifetime");
    g.waveSupport.clock+=3;
    check(!g.waveSupportBuy(0,epoch,0,5,WSA_REPAIR)&&g.score==2100,"full health sentry refuses wasteful repair");
    g.player.pos=g.waveSupport.station+Vec3(20,0,0);
    check(!g.waveSupportBuy(0,epoch,0,6,WSA_AMMO)&&g.score==2100,"distant requests cannot spend team points");
    g.player.pos=g.waveSupport.station;g.player.health=0;
    check(!g.waveSupportBuy(0,epoch,0,7,WSA_AMMO)&&g.score==2100,"dead players cannot buy support");
    g.player.health=100;
    check(!g.waveSupportBuy(0,epoch-1,0,8,WSA_AMMO)&&!g.waveSupportBuy(0,epoch,0,4,WSA_AMMO),"old deployment and replayed sequences are rejected");
    Enemy hostile=g.makeZombie(ZK_SHAMBLER,g.waveSupport.station+Vec3(0,0,-8));hostile.health=hostile.maxHealth=1000;g.enemies.push_back(hostile);
    g.waveSupport.defense.yaw=-PI*.5f;g.waveSupport.defense.fireCd=0;g.waveSupportUpdate(.1f); // The motor must face its target before firing.
    check(g.enemies[0].health<1000&&g.score==2100,"temporary defense fights hostiles without awarding owner progression or free score");
    g.enemies[0].pos=g.waveSupport.station+Vec3(1,0,0);float hp=g.waveSupport.defense.hp;g.waveSupportUpdate(.1f);
    check(g.waveSupport.defense.hp<hp,"nearby hostile pressure damages the support sentry");
    g.waveSupport.clock=expiry+1;float enemyHp=g.enemies[0].health;g.waveSupportUpdate(.1f);
    check(g.enemies[0].health==enemyHp,"expired defense stops firing");
    bool seeded=true,nonBoss=true;int encountered=0;
    for(int w=3;w<=30;w++) {
        g.wave=w;g.toSpawn=27;g.waveSupportStart();int original=g.waveSupport.modifier;
        g.waveSupportStart();seeded&=g.waveSupport.modifier==original&&g.toSpawn==27;encountered|=1<<original;
        if(w%5==0)nonBoss&=g.waveSupport.modifier==0&&!g.waveSupport.elitePending;
    }
    check(seeded&&encountered==15&&nonBoss,"seeded encounters vary reproducibly without changing spawn budgets or overlapping boss rounds");
    g.wave=6;g.waveSupport.wave=6;g.waveSupport.modifier=1;g.waveSupport.elitePending=false;
    bool plated=false;
    for(int i=0;i<50&&!plated;i++) {
        Enemy e=g.makeZombie(ZK_SHAMBLER,{0,0,-10});const float base=e.health;g.waveEncounterSpawn(e);
        if(e.zVariant==2)plated=e.health==base&&g.enemyIncomingDamage(e,100,false)<40&&g.enemyIncomingDamage(e,100,true)==100;
    }
    check(plated,"armored encounter changes body protection while keeping full head weakness and base health");
    g.waveSupport.elitePending=true;g.waveSupport.eliteAt=0;g.waveSupport.eliteKind=ZK_TANK;
    Enemy elite=g.makeZombie(ZK_SHAMBLER,{0,0,-10});g.toSpawn=10;g.waveEncounterSpawn(elite);
    check(elite.zKind==ZK_TANK&&elite.zVariant==3&&!g.waveSupport.elitePending&&g.toSpawn==10,"warned elite replaces one ordinary spawn and keeps the existing Tank attack system");
    g.waveSupport.modifier=3;float fog=g.waveEncounterFog();g.gameMode=MODE_EXTRACTION;
    check(fog>=.026f&&g.waveEncounterFog()==g.fogDensity&&!g.waveSupportBuy(0,epoch,0,9,WSA_AMMO),"Zombie support and atmosphere cannot affect Extraction");
    g.gameMode=MODE_DEATHMATCH;check(g.waveEncounterLight()==1&&!g.waveSupportActive(),"competitive modes retain their lighting and economy");

    // Real UDP owner requests and two clients exercise the anti-replay grant
    // serial, shared cost, late join baseline and authenticated snapshot path.
    auto host=std::make_unique<Game>(),first=std::make_unique<Game>(),late=std::make_unique<Game>();Game& h=*host;Game& c=*first;Game& l=*late;
    for(Game* peer:{&h,&c,&l}){peer->gameMode=MODE_ZOMBIE;peer->state=ST_PLAY;peer->demo=false;peer->wave=6;peer->player.health=100;peer->playerSpawn={0,0,0};peer->player.pos={2,0,0};peer->bounds={-35,35,-35,35};peer->buildCollisionGrid();peer->waveSupportReset();for(auto& w:peer->weapons)w.reserve=0;}
    bool bound=false;int port=26021;for(;port<26031&&!bound;port++)bound=h.net.host(port,true,0,"SUPPORT_HOST");port--;
    check(bound,"real UDP support host binds");
    if(bound) {
        h.waveSupportStart();h.score=5000;c.net.beginJoin(port,"127.0.0.1","SUPPORT_ONE");
        auto pump=[&](int ms){const ULONGLONG end=GetTickCount64()+ms;do{Sleep(2);for(Game* peer:{&h,&c,&l})if(peer->net.active()){peer->frameTime=.002f;peer->netPushLocal();peer->net.update(0);peer->waveSupportNet();}h.waveSupportUpdate(.002f);}while(GetTickCount64()<end);};
        pump(500);check(c.net.status()==NET_READY&&c.waveSupport.epoch==h.waveSupport.epoch&&c.waveSupport.received,"client receives the authenticated support station and encounter state");
        if(c.net.status()==NET_READY) {
            const auto* owner=h.net.findById(c.net.myId());const int life=owner?owner->pvpLife:0;
            auto request=[&](int seq,int action,int useLife){return "MI ZS "+std::to_string(h.waveSupport.epoch)+" "+std::to_string(useLife)+" "+std::to_string(seq)+" "+std::to_string(action);};
            c.net.sendModeInput(request(1,WSA_AMMO,life));pump(500);
            check(h.score==4400&&h.waveSupport.supply==1&&c.waveSupport.appliedSupply==1&&c.weapons[W_M4].reserve>0,"actual client request spends once on the host and delivers paid ammo to the owner");
            const int carried=c.weapons[W_M4].reserve;c.net.sendModeInput(request(1,WSA_AMMO,life));pump(250);
            check(h.score==4400&&c.weapons[W_M4].reserve==carried,"duplicate reliable request and repeated snapshots never grant free ammo");
            l.net.beginJoin(port,"127.0.0.1","SUPPORT_LATE");pump(550);
            check(l.net.status()==NET_READY&&l.waveSupport.appliedSupply==1&&l.weapons[W_M4].reserve==0,"joining later reconstructs purchases without receiving historical free ammunition");
            h.waveSupport.clock+=50;const int before=h.score;c.net.sendModeInput(request(2,WSA_AMMO,life+1));pump(250);
            check(h.score==before&&h.waveSupport.supply==1,"stale or fabricated player life cannot purchase shared support");
            c.net.sendModeInput(request(3,WSA_AMMO,life));pump(500);
            check(h.score==3800&&l.weapons[W_M4].reserve>0&&c.weapons[W_M4].reserve>carried&&l.waveSupport.appliedSupply==2,"next legitimate team purchase reaches both connected owners exactly once");
        }
        for(Game* peer:{&h,&c,&l})peer->net.leave();
    }
    return failures;
}
