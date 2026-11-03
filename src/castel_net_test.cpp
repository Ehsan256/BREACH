#include "game.h"
#include "wooden_palace.h"
#include <cmath>
#include <memory>
#include <string>

int runCastelNetTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[castelnet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;bool observerJoined=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const int map=woodenPalaceMapId();check("Wooden Palace exists for real LAN fixture",map>=0);
    if(map<0){cleanup();return fail;}
    for(auto* g:{&h,&c,&o}) {
        g->mapIndex=map;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();
    }
    h.playerName="CASTEL_DEFENDER";c.playerName="CASTEL_RUNNER";o.playerName="CASTEL_OBSERVER";
    h.net.setPreferredTeam(0);c.net.setPreferredTeam(1);o.net.setPreferredTeam(0);
    constexpr int port=25978;
    check("host binds real UDP session",h.net.host(port,false,map,h.playerName.c_str()));
    if(!h.net.active()){cleanup();return fail;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());
    DWORD end=GetTickCount()+700;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);
    check("real handshake preserves opposing chosen teams",c.net.status()==NET_READY&&h.net.myTeam()==0&&c.net.myTeam()==1);
    if(c.net.status()!=NET_READY){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId();
    check("host starts Castel through ordinary PvP lifecycle",h.pvpStart(PVP_CASTEL));
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(observerJoined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(130);};
    auto place=[&](Game& g,const Vec3& feet){g.player.pos=feet;g.player.vel={};g.player.onGround=true;g.clearGameplayInput();g.netPushLocal();drain(300);};
    drain(650);
    check("client adopts host epoch mode and home spawn",c.castelOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.pvpAppliedLife>0&&h.pvpm.rules->castleHome(1,c.player.pos)&&h.pvpm.rules->castleHome(0,h.player.pos));
    if(!c.castelOn()||c.pvpAppliedLife<=0){cleanup();return fail;}
    const Vec3 blue=h.pvpm.rules->castleFlag[0],red=h.pvpm.rules->castleFlag[1];
    place(c,red);check("own flag cannot be picked up over actual UDP movement",h.pvpm.castleCarrier[1]<0&&c.pvpm.castleCarrier[1]<0);
    place(c,blue-Vec3(0,5,0));check("remote player on wrong floor cannot steal",h.pvpm.castleCarrier[0]<0&&c.pvpm.castleCarrier[0]<0);
    place(c,blue);check("remote physical pickup replicates carrier without premature victory",h.pvpm.castleCarrier[0]==cid&&c.pvpm.castleCarrier[0]==cid&&!h.pvpm.over&&!c.pvpm.over);
    // A client cannot overwrite the authoritative flag or winner with a forged PV.
    auto forged=c.pvpm.snapshot();forged.epoch=h.pvpm.epoch;forged.seq=100000;forged.map=map;forged.over=true;forged.winnerTeam=1;forged.teamScore[1]=1;
    c.net.sendPvp(pvpEncodeState(forged),true);drain(200);
    check("client-authored victory snapshot is rejected by host routing",!h.pvpm.over&&h.pvpm.castleCarrier[0]==cid&&h.pvpm.teamScore[1]==0);
    observerJoined=true;o.net.beginJoin(port,"127.0.0.1",o.playerName.c_str());drain(850);advance(.3f);
    check("late joining observer adopts active carrier and correct home spawn",o.net.status()==NET_READY&&o.castelOn()&&o.pvpm.castleCarrier[0]==cid&&o.pvpm.epoch==h.pvpm.epoch&&h.pvpm.rules->castleHome(0,o.player.pos));
    // Host damage path kills the remote carrier, then its ordinary two-second
    // respawn grant must restore only its body, never the stolen flag.
    advance(2.2f);h.pvpm.find(cid)->protectUntil=0;
    check("host can damage the vulnerable flag runner",h.pvpDamage(hid,cid,150,false,h.player.pos,0));
    drain(350);
    check("carrier death resets the flag on host client and late observer",!h.pvpm.find(cid)->alive&&c.state==ST_DEAD&&h.pvpm.castleCarrier[0]<0&&c.pvpm.castleCarrier[0]<0&&o.pvpm.castleCarrier[0]<0);
    const int oldLife=c.pvpAppliedLife;advance(1.7f);
    check("remote carrier death does not bypass respawn delay",c.state==ST_DEAD&&c.pvpAppliedLife==oldLife);
    advance(.5f);
    if(const auto* peer=h.net.findById(cid))logLine("[castelnet] respawn state=%d life=%d previous=%d local=(%.2f,%.2f,%.2f) host=(%.2f,%.2f,%.2f) ownerLife=%d flag=%d",(int)c.state,c.pvpAppliedLife,oldLife,c.player.pos.x,c.player.pos.y,c.player.pos.z,h.pvpm.find(cid)->pos.x,h.pvpm.find(cid)->pos.y,h.pvpm.find(cid)->pos.z,peer->ownerLife,h.pvpm.castleCarrier[0]);
    check("remote respawn remains in own castle with flag reset",c.state==ST_PLAY&&c.pvpAppliedLife>oldLife&&h.pvpm.rules->castleHome(1,c.player.pos)&&h.pvpm.castleCarrier[0]<0);
    place(c,blue);check("new life must physically collect the flag again",h.pvpm.castleCarrier[0]==cid&&c.pvpm.castleCarrier[0]==cid);
    place(c,red-Vec3(0,5,0));check("remote delivery on wrong floor does not win",!h.pvpm.over&&!c.pvpm.over);
    place(c,red);drain(350);
    check("home fourth-floor delivery synchronizes the same team winner to every peer",h.pvpm.over&&c.pvpm.over&&o.pvpm.over&&h.pvpm.winnerTeam==1&&c.pvpm.winnerTeam==1&&o.pvpm.winnerTeam==1&&h.pvpm.winnerPlayer==cid&&c.pvpm.winnerPlayer==cid);
    auto restartTrace=[&](const char* stage){
        for(const auto* peer:{&c,&o}) {
            const auto* p=h.pvpm.find(peer->net.myId());const auto* np=h.net.findById(peer->net.myId());
            logLine("[castelnet] restart %s peer=%d epoch=%d/%d throwEpoch=%d/%d state=%d applied/grant/host/ownerLife=%d/%d/%d/%d pos=(%.2f,%.2f,%.2f) hostPos=(%.2f,%.2f,%.2f) queuedPV=%u flag=%d",
                stage,peer->net.myId(),h.pvpm.epoch,peer->pvpm.epoch,h.throwEpoch,peer->throwEpoch,(int)peer->state,peer->pvpAppliedLife,peer->pvpGrantLife,p?p->life:-1,np?np->ownerLife:-1,peer->player.pos.x,peer->player.pos.y,peer->player.pos.z,p?p->pos.x:0,p?p->pos.y:0,p?p->pos.z:0,(unsigned)peer->net.evPvp.size(),h.pvpm.castleCarrier[0]);
        }
    };
    const int oldEpoch=h.pvpm.epoch;h.pvpStart(PVP_CASTEL);drain(700);
    check("network rematch advances epoch and resets flags and score everywhere",h.pvpm.epoch>oldEpoch&&c.pvpm.epoch==h.pvpm.epoch&&o.pvpm.epoch==h.pvpm.epoch&&!h.pvpm.over&&!c.pvpm.over&&!o.pvpm.over&&h.pvpm.castleCarrier[0]<0&&c.pvpm.castleCarrier[0]<0&&o.pvpm.castleCarrier[0]<0&&h.pvpm.teamScore[1]==0&&c.pvpm.teamScore[1]==0);
    // The two Palace rebuilds may consume the initial wall-time drain in one
    // update. Wait for actual PS application and the returning P life stamp;
    // moving earlier would correctly be undone by the still-pending spawn.
    auto spawned=[&](){
        for(const auto* peer:{&c,&o}) {
            const auto* p=h.pvpm.find(peer->net.myId());const auto* np=h.net.findById(peer->net.myId());
            if(!p||!np||!p->alive||p->life<=0||peer->state!=ST_PLAY||peer->pvpm.epoch!=h.pvpm.epoch||peer->throwEpoch!=h.throwEpoch||peer->pvpAppliedLife!=p->life||np->ownerLife!=p->life||!h.pvpm.rules->castleHome(p->team,peer->player.pos))return false;
        }
        return true;
    };
    const DWORD spawnDeadline=GetTickCount()+5000;
    while(!spawned()&&(int)(spawnDeadline-GetTickCount())>0)step(0);
    const bool rematchReady=spawned();if(!rematchReady)restartTrace("spawn-timeout");
    check("rematch spawn grants reach both clients and are acknowledged by the host",rematchReady);
    place(c,blue);if(h.pvpm.castleCarrier[0]!=cid)restartTrace("flag-pickup-failed");
    check("restarted remote player can begin a fresh flag run",h.pvpm.castleCarrier[0]==cid);
    c.pvpStop();c.net.leave();drain(500);advance(.3f);
    check("disconnect returns carried flag for remaining host and observer",!h.pvpm.find(cid)&&h.pvpm.castleCarrier[0]<0&&o.pvpm.castleCarrier[0]<0&&!h.pvpm.over);
    cleanup();logLine("[castelnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
