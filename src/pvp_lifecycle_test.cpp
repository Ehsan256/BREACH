// Snapshot ordering and source ownership, independent of the sustained combat fixture.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#define private public
#include "game.h"
#undef private

int runPvpLifecycleTests(Game&) {
    struct ProfileRestore {
        prog::Profile profile=prog::g_prof;
        bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
        ~ProfileRestore(){prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;}
    } restoreProfile;
    prog::g_prof=prog::Profile();prog::g_profReadOnly=true;
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[pvplifecycle] %s %s",ok?"PASS":"FAIL",name);};
    auto fixture=std::make_unique<Game>();Game& c=*fixture;Net host;
    SOCKET stranger=INVALID_SOCKET;
    auto cleanup=[&](){if(stranger!=INVALID_SOCKET)closesocket(stranger);c.pvpStop();c.net.leave();host.leave();};
    const bool hosted=host.host(0,false,0,"LIFECYCLE_HOST");
    sockaddr_in hostAddress{};int addressSize=sizeof(hostAddress);
    bool address=hosted&&getsockname(host.m_sock,(sockaddr*)&hostAddress,&addressSize)==0;
    check("ordering fixture opens a real ephemeral LAN host",address&&ntohs(hostAddress.sin_port)>0);
    if(!address){cleanup();return failed;}
    c.net.beginJoin(ntohs(hostAddress.sin_port),"127.0.0.1","LIFECYCLE_CLIENT");
    auto pump=[&](int ms){DWORD end=GetTickCount()+ms;do{host.update(0);c.net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);};
    pump(450);
    check("ordering fixture completes the actual UDP handshake",c.net.status()==NET_READY&&host.peerCount()==2);
    if(c.net.status()!=NET_READY||host.peerCount()!=2){cleanup();return failed;}
    const int remote=host.myId(),local=c.net.myId();
    PvpRules rules;PvpSnapshot state;state.epoch=73;state.seq=1;state.mode=PVP_TDM;state.t=10;
    PvpSnapshot::Pl a;a.id=remote;a.team=0;a.life=1;
    PvpSnapshot::Pl b;b.id=local;b.team=1;b.life=1;state.pl={a,b};
    const std::string valid=pvpEncodeState(state);
    c.net.evPvp.clear();
    stranger=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    NetPlayer* recipient=host.findById(local);
    const std::vector<std::string> forged={valid,"PS 2 0 0 0 0 20 73 1","PK 73 1 1 2 0 1","PH 73 2 1 1 0 0 0 0","PF 73 2 1 1 1 0 0","PG 73 1 1 1 1 2 10000 14000 0 0 0 0 1 2 1 \"HOST\"","PA 73 2 1 1 2 1 14000","PM 0","PE 0 0 0"};
    bool sent=stranger!=INVALID_SOCKET&&recipient;
    if(sent)for(const auto& line:forged)sent&=sendto(stranger,line.c_str(),(int)line.size(),0,(const sockaddr*)&recipient->addr,sizeof(recipient->addr))==(int)line.size();
    pump(80);
    check("all nine PvP packet families reject an unrelated UDP sender",sent&&c.net.evPvp.empty());
    c.net.evPvp.clear();host.sendPvp(valid,false);pump(80);
    check("the same snapshot is accepted from the connected authoritative host",std::find(c.net.evPvp.begin(),c.net.evPvp.end(),valid)!=c.net.evPvp.end());

    // Drive the real client consumer with deliberately reordered already-received
    // messages. No transport or game-time sleeps hide life-state mistakes here.
    c.state=ST_PLAY;c.gameMode=MODE_PRACTICE;c.player.health=100;
    c.pvpm.active=true;c.pvpm.rules=&rules;c.pvpm.mode=PVP_TDM;c.pvpm.epoch=73;
    c.pvpm.addPlayer(remote,0,"HOST");c.pvpm.addPlayer(local,1,"LOCAL");
    c.pvpAppliedLife=1;c.pvpSeenSnapshot=-1;c.net.pvpHealth=true;c.net.pvpEpoch=73;
    c.net.evPvp={valid};c.pvpUpdate(0);
    auto* peer=c.net.findById(remote);
    check("the newest snapshot prepass immediately advances remote network life",peer&&peer->pvpLife==1&&peer->alive&&c.pvpSeenSnapshot==1);
    if(peer){peer->shots=12;peer->hits=7;peer->headshots=2;peer->kills=999;}
    c.pvpUpdate(0);
    const auto* stats=c.pvpm.find(remote);
    check("client scoreboard retains current accuracy and headshots while kills stay match-owned",stats&&stats->shots==12&&stats->hits==7&&stats->headshots==2&&stats->kills==0);
    state.seq=2;state.pl[0].alive=false;state.pl[0].respawn=2;
    c.net.evPvp={pvpEncodeState(state)};c.pvpUpdate(0);
    check("snapshot-only death immediately hides the remote network actor",peer&&!peer->alive&&c.pvpm.find(remote)&&!c.pvpm.find(remote)->alive);
    state.seq=3;state.pl[0].alive=true;
    c.net.evPvp={pvpEncodeState(state)};c.pvpUpdate(0);
    check("a late alive snapshot cannot revive the same defeated life",peer&&!peer->alive&&!c.pvpm.find(remote)->alive);

    c.pvpm.find(remote)->health=0;c.pvpm.find(remote)->vitalSeq=4;
    state.seq=4;state.pl[0].life=2;state.pl[0].respawn=-1;
    std::ostringstream health;health<<"PH 73 "<<remote<<" 2 5 100 0 0 0";
    c.net.evPvp={health.str(),pvpEncodeState(state)};c.pvpUpdate(0);
    check("new-life vitals arriving before their snapshot restore the correct remote life",peer&&peer->alive&&peer->health==100&&peer->pvpLife==2&&c.pvpm.find(remote)->alive&&c.pvpm.find(remote)->health==100);
    auto older=state;older.seq=2;older.pl[0].alive=false;older.pl[0].life=1;
    c.net.evPvp={pvpEncodeState(older),"PH 73 "+std::to_string(remote)+" 1 99 0 0 0 0"};c.pvpUpdate(0);
    check("old snapshot and old-life death vitals cannot kill the respawned remote actor",peer&&peer->alive&&peer->health==100&&peer->pvpLife==2&&c.pvpSeenSnapshot==4);

    // Several snapshots in one receive batch must resolve to the newest state,
    // regardless of their order in that batch.
    auto newest=state;newest.seq=6;newest.pl[0].alive=false;
    auto middle=state;middle.seq=5;
    c.net.evPvp={pvpEncodeState(newest),pvpEncodeState(middle)};c.pvpUpdate(0);
    check("batched older live state cannot overwrite a newer death",peer&&!peer->alive&&!c.pvpm.find(remote)->alive&&c.pvpSeenSnapshot==6);

    c.pvpSeenKills.clear();c.pvpKillSeq=0;c.hfx.pvpKill.reset();
    for(int event=1;event<=130;event++)if(event!=129) {
        c.net.evPvp={pvpEncodeKill(local,remote,false,73,event,true)};c.pvpUpdate(0);
    }
    const long earnedXp=prog::g_prof.xp;const int earnedKills=prog::g_prof.kills;
    c.net.evPvp={pvpEncodeKill(local,remote,false,73,1,true),pvpEncodeKill(local,remote,false,73,130,true)};c.pvpUpdate(0);
    check("kill replays beyond the bounded history cannot repeat XP or profile kill credit",c.pvpSeenKills.size()==128&&c.pvpKillSeq==130&&prog::g_prof.xp==earnedXp&&prog::g_prof.kills==earnedKills&&std::find(c.pvpSeenKills.begin(),c.pvpSeenKills.end(),1)==c.pvpSeenKills.end());
    c.net.evPvp={pvpEncodeKill(local,remote,false,73,129,true)};c.pvpUpdate(0);
    check("an unseen reordered kill inside the retained window is still credited once",prog::g_prof.kills==earnedKills+1&&std::find(c.pvpSeenKills.begin(),c.pvpSeenKills.end(),129)!=c.pvpSeenKills.end());
    const long reorderedXp=prog::g_prof.xp;c.net.evPvp={pvpEncodeKill(local,remote,false,73,129,true)};c.pvpUpdate(0);
    check("replaying the reordered kill cannot award it twice",prog::g_prof.xp==reorderedXp&&prog::g_prof.kills==earnedKills+1);

    // A reliable spawn grant can be ACKed before the new match's unreliable
    // snapshot arrives. The active previous match must retain that grant.
    PvpSpawn restartSpawn;restartSpawn.pos={3,0,7};restartSpawn.yaw=.55f;
    const auto futureSpawn=pvpEncodeSpawn(local,restartSpawn,2,74,1);
    const auto futureKill=pvpEncodeKill(local,remote,false,74,1,true);
    c.net.evPvp={futureSpawn,futureKill};c.pvpUpdate(0);
    check("future match spawn and kill survive a frame before their epoch snapshot",c.pvpm.epoch==73&&c.pvpAppliedLife==1&&c.net.evPvp.size()==2);
    auto restart=state;restart.epoch=74;restart.seq=1;restart.mode=PVP_FFA;
    for(auto& player:restart.pl){player.life=1;player.alive=true;player.respawn=-1;player.protect=2;}
    c.net.evPvp.push_back(pvpEncodeState(restart));c.pvpUpdate(0);
    check("the later restart snapshot consumes the retained first-life grant",c.pvpm.epoch==74&&c.pvpm.mode==PVP_FFA&&c.state==ST_PLAY&&c.pvpAppliedLife==1&&!c.pvpGrant&&c.player.health==100&&length(c.player.pos-restartSpawn.pos)<.001f&&std::fabs(c.player.yaw-restartSpawn.yaw)<.001f);
    check("future kill confirmation is delivered once after adopting the new match",c.net.evPvp.empty()&&c.pvpSeenKills.size()==1&&c.pvpSeenKills[0]==1&&c.hfx.pvpKill.newest==1);
    c.net.evPvp={pvpEncodeState(restart),futureSpawn};
    c.net.hitGate=[](int,int,float,bool,int){return false;};
    c.net.killHook=[](int,int,bool){};
    c.net.damageAuthority=[](int,float,float,float){return true;};
    c.net.pvpHealth=true;c.net.pvpEpoch=74;
    c.net.leave();
    check("leaving the session clears stale PvP messages and every authority callback",c.net.evPvp.empty()&&!c.net.hitGate&&!c.net.killHook&&!c.net.damageAuthority&&!c.net.pvpHealth&&c.net.pvpEpoch==0&&!c.net.active());
    cleanup();

    // Legacy maps keep their authored LAN locations, but a human-only match
    // must still use the same authority and respawn lifecycle as PvP arenas.
    auto legacyFixture=std::make_unique<Game>();Game& legacy=*legacyFixture;
    legacy.mapIndex=0;legacy.gameMode=MODE_PRACTICE;legacy.state=ST_PLAY;
    legacy.buildLevel();
    check("the real legacy map has no globally registered PvP manifest",pvpRulesForMap(0)==nullptr);
    const bool legacyHost=legacy.net.host(0,false,0,"LEGACY_HUMAN_HOST");
    const bool started=legacyHost&&legacy.pvpStart(PVP_TDM);
    check("human LAN on a legacy map starts the managed team match",started&&legacy.pvpOn()&&legacy.pvpm.mode==PVP_TDM&&legacy.net.pvpHealth);
    if(started) {
        const auto& fallback=*legacy.pvpm.rules;std::string reason;
        check("legacy fallback validates and uses the two-second respawn rules",pvpValidateRules(fallback,reason)&&std::fabs(fallback.respawnDelay-2.f)<.001f&&std::fabs(fallback.protectTime-2.f)<.001f);
        bool usable=fallback.ffa.size()==9&&fallback.fallback.size()==9;
        for(const auto& spawn:fallback.ffa) {
            bool authored=false;for(const auto& position:legacy.spawnPoints)authored|=length(position-spawn.pos)<.001f;
            std::vector<Vec3> route;
            usable&=authored&&!legacy.circleBlocked(spawn.pos.x,spawn.pos.z,spawn.pos.y,.34f,1.8f,.5f)&&
                legacy.nav.findPath(legacy.playerSpawn,spawn.pos,route)&&!legacy.nav.lastPathPartial();
        }
        check("all fallback spawns are authored reachable positions clear of real map collision",usable);
        const auto* player=legacy.pvpm.find(legacy.net.myId());
        bool assigned=false;for(const auto& spawn:fallback.team[legacy.net.myTeam()])assigned|=length(legacy.player.pos-spawn.pos)<.001f;
        check("legacy deployment applies a healthy protected authoritative first life",assigned&&player&&player->alive&&player->health==100&&player->armor==0&&player->life==1&&legacy.pvpAppliedLife==1&&legacy.pvpm.isProtected(player->id));
        legacy.pvpStop();
        const bool ffa=legacy.pvpStart(PVP_FFA);
        check("legacy human LAN also supports managed free-for-all",ffa&&legacy.pvpm.mode==PVP_FFA&&legacy.net.ffa());
    }
    legacy.pvpStop();legacy.net.leave();
    check("ending legacy PvP removes hooks without registering global map rules",!legacy.pvpOn()&&!legacy.net.pvpHealth&&!legacy.net.hitGate&&!legacy.net.damageAuthority&&pvpRulesForMap(0)==nullptr);
    const bool coopHost=legacy.net.host(0,true,0,"LEGACY_COOP_HOST");
    check("the same legacy map cannot acquire fallback PvP during LAN co-op",coopHost&&!legacy.pvpStart(PVP_TDM)&&!legacy.pvpOn()&&!legacy.net.pvpHealth&&pvpRulesForMap(0)==nullptr);
    legacy.pvpStop();legacy.net.leave();
    check("the same legacy map keeps its ordinary offline behavior",!legacy.pvpStart(PVP_TDM)&&!legacy.pvpOn()&&pvpRulesForMap(0)==nullptr);
    logLine("[pvplifecycle] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
