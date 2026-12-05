#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <sstream>
#include <vector>
#define private public
#include "game.h"
#undef private

int runPveBalanceTests(Game&) {
    int failures=0;
    auto check=[&](bool ok,const char* name){logLine("[pvebalance] %s %s",ok?"PASS":"FAIL",name);failures+=!ok;};
    bool ratios=true,smooth=true,finite=true;
    const float hp[]={.8f,1,1.3f,1.45f},gun[]={1.1f,1,.95f,.9f};
    for(int d=0;d<4;d++)for(int w=1;w<=1000;w++) {
        const float scale=zbal::gunWaveScale(w),health=200*zbal::enemyHpScale(w)*hp[d];
        const float stock=health/(WEAPONS[W_M4].damage*scale*gun[d]);
        const float upgraded=health/(WEAPONS[W_M4].damage*scale*gun[d]*upgEffect(5,0).damage);
        ratios&=stock<=16.1f&&upgraded<stock*.51f&&stock>=1;
        finite&=std::isfinite(health)&&std::isfinite(scale);
        smooth&=zbal::gunWaveScale(w+1)/scale<=1.151f&&zbal::gunWaveScale(w+1)>=scale;
    }
    check(ratios,"stock rifle ammunition cost stays bounded through wave1000 and maximum upgrades halve it");
    check(smooth&&finite,"damage follows every wave without five-wave cliffs or nonfinite stats");
    pve::Result struggle;struggle.seconds=240;struggle.damage=250;struggle.downs=2;struggle.budget=48;
    float pressure=1;
    bool gradual=true;
    for(int i=0;i<12;i++){auto p=pve::plan(30,true,1,0,pressure,&struggle);gradual&=std::fabs(p.pressure-pressure)<=.0801f;pressure=p.pressure;}
    check(gradual,"difficulty changes gradually at the wave boundary");
    const auto relief=pve::plan(30,true,1,0,pressure,&struggle),normal=pve::plan(30,true,1,0,1,nullptr),team=pve::plan(30,true,8,8,1,nullptr);
    check(relief.pressure>=.72f&&relief.pressure<.8f&&relief.hpMul<1&&relief.damageMul>1&&relief.total<normal.total,"repeated losses reduce horde and durability while supporting weapon damage");
    check(normal.total<=48&&normal.aliveCap<=24&&team.total<=96&&team.aliveCap<=60&&team.total>normal.total,"solo and eight-human budgets stay bounded without multiplying each enemy's health");
    pve::Result strong;strong.seconds=20;strong.budget=48;pressure=1;
    for(int i=0;i<12;i++)pressure=pve::plan(30,true,1,0,pressure,&strong).pressure;
    check(pressure<=1.12f&&pressure>1&&pve::plan(1000,true,1,0,pressure,&strong).total<=48,"strong squads receive bounded additional pressure without exceeding the solo horde budget");
    pve::State state;static_cast<pve::Plan&>(state)=team;state.wave=30;state.seq=3;int map,mode;pve::State decoded;
    const auto wire=pve::encode(MAP_STREET,MODE_ZOMBIE,state);
    check(pve::decode(wire,map,mode,decoded)&&decoded.humans==8&&decoded.aliveCap==team.aliveCap,"frozen squad plan survives its strict snapshot codec");
    check(!pve::decode(wire+" garbage",map,mode,decoded)&&!pve::decode("XBA 0 3 1 1 nan 1 1 1 1 0 8 9",map,mode,decoded),"invalid or trailing snapshot data is rejected atomically");
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.mute=true;g.gameMode=MODE_ZOMBIE;g.state=ST_PLAY;g.wave=29;g.player.health=100;g.waveScaling=true;
    g.startWave();const float frozen=g.pveHealthMul();
    g.player.health=20;g.pveUpdate(.1f);
    check(g.pveBalance.wave==30&&g.toSpawn<=96&&g.pveHealthMul()==frozen,"real startWave freezes stats before spawning; damage during the wave cannot buff existing enemies");
    g.curWeapon=W_M4;const UpgLevels saved=g_upgLocal;g_upgLocal=UpgLevels();const float stock=g.gunDamageMul();g_upgLocal.lvl[W_M4]=5;const float upgraded=g.gunDamageMul();g_upgLocal=saved;
    check(std::fabs(upgraded/stock-2)<.001f,"actual gunDamageMul applies the doubled maximum purchased upgrade once");
    const Enemy tank=g.makeZombie(ZK_TANK,{0,0,0}),shambler=g.makeZombie(ZK_SHAMBLER,{0,0,0});
    check(tank.health/shambler.health<3.21f&&tank.armorMul>=.45f,"tank identity keeps its head weakpoint without multiplying stock rifle cost twentyfold");
    g.enemies.clear();g.pendingSpawns.clear();g.pveBalance.aliveCap=9;
    for(int i=0;i<40;i++)g.queueZombie(ZK_CRAWLER,{float(i),0,-10},0);
    g.flushPendingSpawns(.1f);check(g.aliveEnemies()<=17,"summoned enemies respect the same bounded squad pressure budget");
    g.wave=1000;g.difficultyDamage=1;
    check(g.zombieDmgMul()<=2.201f,"late standard zombie damage cannot grow into unavoidable one-hit kills");
    g.gameMode=MODE_PRACTICE;check(!g.pveAdaptiveOn()&&g.pveHealthMul()==1&&g.pveDamageMul()==1,"competitive and Practice modes cannot inherit adaptive PvE scaling");
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& h=*host;Game& c=*client;
    for(Game* peer:{&h,&c}){peer->gameMode=MODE_ZOMBIE;peer->wave=10;peer->waveScaling=true;peer->state=ST_PLAY;peer->player.health=100;}
    if(h.net.host(25986,true,h.mapIndex,"BALANCE_HOST")) {
        c.net.beginJoin(25986,"127.0.0.1","BALANCE_CLIENT");
        auto pump=[&](int ms){auto end=GetTickCount64()+ms;do{h.net.update(0);c.net.update(0);c.pveNetPump();Sleep(2);}while(GetTickCount64()<end);};
        pump(450);h.pveWaveStart();h.pveUpdate(.1f);pump(250);
        check(c.net.status()==NET_READY&&c.pveBalance.humans==2&&c.pveBalance.wave==10&&c.pveBalance.total==h.pveBalance.total,"actual UDP client receives the host's human count and frozen difficulty");
        const auto before=c.pveBalance;h.net.sendExtraction(pve::encode(h.mapIndex,MODE_ZOMBIE,h.pveBalance),true);pump(100);
        check(c.pveBalance.seen==before.seen&&c.pveBalance.damageMul==before.damageMul,"duplicate difficulty snapshots cannot change the active plan");
        h.net.leave();c.net.leave();
    } else check(false,"bind real UDP adaptive-balance fixture");
    logLine("[pvebalance] end: %d failures",failures);return failures;
}
