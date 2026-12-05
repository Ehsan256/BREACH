#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>
#define private public
#include "game.h"
#undef private

int runPlayerRecoveryTests(Game&) {
    int failures=0;auto check=[&](bool ok,const char* name){logLine("[recoverytest] %s %s",ok?"PASS":"FAIL",name);failures+=!ok;};
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.gameMode=MODE_SURVIVAL;g.wave=1;g.state=ST_PLAY;g.player.health=80;g.player.armor=25;g.player.pos={-.6f,0,0};
    g.colliders={{{0,0,-4},{1,4,4}}};g.ramps.clear();g.buildCollisionGrid();g.weapons[W_M4].mag=7;g.weapons[W_M4].reserve=12;
    g.playerRecoveryUpdate(.1f);const Vec3 safe=g.player.pos;
    g.player.pos={-.25f,0,0};for(int i=0;i<10;i++)g.playerRecoveryUpdate(.1f);
    check(length(g.player.pos-safe)<.01f&&g.playerRecovery.actors[1].cooldown>0,"an embedded hull returns to a recent nearby clear position automatically");
    check(g.player.health==80&&g.player.armor==25&&g.weapons[W_M4].mag==7&&g.weapons[W_M4].reserve==12,"recovery never changes life, health, armor or ammunition");
    g.player.pos={-.25f,0,0};for(int i=0;i<10;i++)g.playerRecoveryUpdate(.1f);
    check(g.player.pos.x>-.3f,"cooldown prevents repeated recovery abuse");
    g.playerRecovery=PlayerRecovery();g.player.pos={-.6f,0,0};g.playerRecoveryUpdate(.1f);
    g.player.pos={1.25f,0,0};for(int i=0;i<12;i++)g.playerRecoveryUpdate(.1f);
    check(g.player.pos.x>1,"recovery cannot cross the intervening solid wall");
    g.playerRecovery=PlayerRecovery();g.player.pos={-.6f,0,0};g.playerRecoveryUpdate(.1f);g.wave=2;
    g.player.pos={-.25f,0,0};for(int i=0;i<12;i++)g.playerRecoveryUpdate(.1f);
    check(g.player.pos.x>-.3f,"history from an older wave or life cannot authorize recovery");
    g.playerRecovery=PlayerRecovery();g.player.pos={-.6f,0,0};g.wave=1;g.playerRecoveryUpdate(.1f);
    g.player.pos={-.25f,0,0};g.state=ST_DEAD;g.player.health=0;for(int i=0;i<12;i++)g.playerRecoveryUpdate(.1f);
    check(g.player.pos.x>-.3f&&g.player.health==0,"dead players never recover or resurrect through unstuck");
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& h=*host;Game& c=*client;
    for(Game* peer:{&h,&c}){peer->gameMode=MODE_SURVIVAL;peer->wave=1;peer->state=ST_PLAY;peer->player.health=80;peer->player.pos={-.6f,0,0};peer->colliders={{{0,0,-4},{1,4,4}}};peer->buildCollisionGrid();peer->weapons[W_M4].mag=7;peer->weapons[W_M4].reserve=12;}
    h.player.pos={-3,0,0};
    if(h.net.host(25987,true,h.mapIndex,"RECOVERY_HOST")) {
        c.net.beginJoin(25987,"127.0.0.1","RECOVERY_CLIENT");
        auto step=[&](bool sample){h.net.update(0);c.net.update(0);h.playerRecoveryNetPump();c.playerRecoveryNetPump();if(sample)h.playerRecoveryUpdate(.1f);c.netPushLocal();Sleep(10);};
        auto pump=[&](int ms,bool sample){auto end=GetTickCount64()+ms;do{step(sample);}while(GetTickCount64()<end);};
        // UDP poses use real time, but recovery advances by simulation samples. A
        // short wall-clock sleep can finish after one sample on a loaded PC.
        auto waitFor=[&](auto ready,bool sample,int minimumSteps=0){
            const auto deadline=GetTickCount64()+2500;int steps=0;
            do{step(sample);++steps;}while((steps<minimumSteps||!ready())&&GetTickCount64()<deadline);
            return steps;
        };
        auto trace=[&](const char* phase,int steps){
            const auto* peer=h.net.findById(c.net.myId());
            const auto actor=h.playerRecovery.actors.find(c.net.myId());
            const auto* a=actor==h.playerRecovery.actors.end()?nullptr:&actor->second;
            logLine("[recoverytest] %s steps=%d status=%d clientX=%.3f hostX=%.3f safe=%d blocked=%.2f cooldown=%.2f sent=%d seen=%d health=%.1f armor=%.1f mag=%d reserve=%d",
                phase,steps,(int)c.net.status(),c.player.pos.x,peer?peer->x:999.f,a?(int)a->safe.size():0,a?a->blocked:0,a?a->cooldown:0,h.playerRecovery.sequence,c.playerRecovery.seen,c.player.health,c.player.armor,c.weapons[W_M4].mag,c.weapons[W_M4].reserve);
        };
        waitFor([&]{return c.net.status()==NET_READY&&h.net.findById(c.net.myId());},false);
        c.netPushLocal();
        const int safeSteps=waitFor([&]{
            const auto* peer=h.net.findById(c.net.myId());
            const auto actor=h.playerRecovery.actors.find(c.net.myId());
            return peer&&std::fabs(peer->x+.6f)<.01f&&actor!=h.playerRecovery.actors.end()&&!actor->second.safe.empty();
        },true);
        trace("before embedded pose",safeSteps);
        c.player.pos={-.25f,0,0};c.netPushLocal();
        const int recoverySteps=waitFor([&]{return c.player.pos.x<-.5f&&c.playerRecovery.seen>0;},true,10);
        trace("after authoritative recovery",recoverySteps);
        check(c.net.status()==NET_READY&&c.player.pos.x<-.5f&&c.weapons[W_M4].mag==7&&c.weapons[W_M4].reserve==12&&c.player.health==80,"actual host history recovers a remote embedded player without healing or refilling");
        const int serial=h.playerRecovery.sequence;c.netPushLocal();
        waitFor([&]{const auto* peer=h.net.findById(c.net.myId());return peer&&peer->x<-.5f;},true);
        c.net.sendModeInput("MI UR "+std::to_string(h.mapIndex)+" "+std::to_string(MODE_SURVIVAL)+" 1 0 999");pump(100,false);
        check(h.playerRecovery.sequence==serial,"forged unstuck requests from a valid clear position grant no teleport");
        h.net.leave();c.net.leave();
    } else check(false,"bind real UDP recovery fixture");
    logLine("[recoverytest] end: %d failures",failures);return failures;
}
