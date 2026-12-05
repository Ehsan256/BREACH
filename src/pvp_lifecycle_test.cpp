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

int runReconnectTests(Game&);
int runPvpLifecycleTests(Game& game) {
    struct ProfileRestore {
        prog::Profile profile=prog::g_prof;
        bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
        ~ProfileRestore(){prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;}
    } restoreProfile;
    prog::g_prof=prog::Profile();prog::g_profReadOnly=true;
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[pvplifecycle] %s %s",ok?"PASS":"FAIL",name);};
    {
        int killer=0,victim=0,epoch=0,event=0,weapon=0;bool head=false,credited=false;
        bool roundtrip=true;
        for(int w=PVP_DSHK_WEAPON;w<WEAPON_COUNT;w++) {
            const auto line=pvpEncodeKill(2,1,true,73,5,true,w);
            roundtrip&=pvpDecodeKill(line.c_str(),killer,victim,head,&epoch,&event,&credited,&weapon)&&
                killer==2&&victim==1&&head&&epoch==73&&event==5&&credited&&weapon==w;
        }
        check("PK preserves every weapon and non-weapon identity",roundtrip);
        bool rejected=true;
        for(const auto& line:std::vector<std::string>{"PK 2 1 0 73 5 1","PK 2 1 0 73 5 1 "+std::to_string(PVP_DSHK_WEAPON-1),
                "PK 2 1 0 73 5 1 "+std::to_string(WEAPON_COUNT),"PK 2 1 0 73 5 1 4294967302","PK 2 1 0 73 5 1 6 extra"})
            rejected&=!pvpDecodeKill(line.c_str(),killer,victim,head,&epoch,&event,&credited,&weapon);
        check("PK rejects missing out-of-range overflowing and trailing weapon data",rejected);
    }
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
    const std::vector<std::string> forged={valid,"PS 2 0 0 0 0 20 73 1",pvpEncodeKill(local,remote,false,73,1,true,6),"PH 73 2 1 1 0 0 0 0","PF 73 2 1 1 1 0 0","PG 73 1 1 1 1 2 10000 14000 0 0 0 0 1 2 1 \"HOST\"","PA 73 2 1 1 2 1 14000","PM 0","PE 0 0 0"};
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

    // The host can publish the assigned new-life body before its owner sends
    // a new movement sequence. A nearby spawn must snap even when neither the
    // distance nor the alive bit would trigger the generic teleport detector.
    if(peer) {
        const NetPlayer saved=*peer;
        auto pose=[&](int sequence,int life,float x){
            std::ostringstream line;line<<"P "<<remote<<" 0 "<<x<<" 0 0 0 0 100 1 0 0 0 HOST 0 "
                <<sequence<<' '<<sequence*.05<<" 73 "<<life<<" 0 0 0 0 0 0 0 "<<netArmoryEncode(armory::WeaponConfig());
            c.net.addPlayerLine(line.str(),10.f,nullptr);
        };
        peer->motion=NetMotion();peer->ownerLife=peer->pvpLife=2;
        pose(100,2,0);pose(101,2,1);
        const bool moving=peer->motion.samples.size()==2;
        pose(101,3,3);peer->motion.render(10.f);
        check("new-life spawn replaces old interpolation even with unchanged owner sequence",
            moving&&peer->pvpLife==3&&peer->ownerLife==3&&length(peer->motion.pos-Vec3(3,0,0))<.001f);
        pose(102,2,-5);peer->motion.render(10.1f);
        check("delayed old-life movement cannot pull a respawn back toward its corpse",
            peer->pvpLife==3&&peer->ownerLife==3&&length(peer->motion.pos-Vec3(3,0,0))<.001f);
        *peer=saved;
    }

    // Several snapshots in one receive batch must resolve to the newest state,
    // regardless of their order in that batch.
    auto newest=state;newest.seq=6;newest.pl[0].alive=false;
    auto middle=state;middle.seq=5;
    c.net.evPvp={pvpEncodeState(newest),pvpEncodeState(middle)};c.pvpUpdate(0);
    check("batched older live state cannot overwrite a newer death",peer&&!peer->alive&&!c.pvpm.find(remote)->alive&&c.pvpSeenSnapshot==6);

    const auto beforeLauncher=prog::g_prof;
    c.curWeapon=W_M320;
    const auto launcherKill=pvpEncodeKill(local,remote,false,73,1,true,W_M320);
    c.curWeapon=W_DEAGLE;host.sendPvp(launcherKill,true);pump(80);c.pvpUpdate(0);
    check("delayed host PK credits the launcher after the client switches weapons",
        prog::g_prof.kills==beforeLauncher.kills+1&&prog::g_prof.wxp[W_M320]==beforeLauncher.wxp[W_M320]+prog::weaponXpValue(prog::XPE_PVP_KILL)&&
        prog::g_prof.wxp[W_DEAGLE]==beforeLauncher.wxp[W_DEAGLE]);
    check("LAN kill feed retains actual launcher after shooter switches weapon",!c.hfx.killFeed.empty()&&c.hfx.killFeed.front().weapon=="M320");
    const auto afterLauncher=prog::g_prof;
    host.sendPvp(launcherKill,true);pump(80);c.pvpUpdate(0);
    check("replayed launcher PK cannot repeat player or weapon XP",prog::g_prof.xp==afterLauncher.xp&&
        prog::g_prof.kills==afterLauncher.kills&&prog::g_prof.wxp[W_M320]==afterLauncher.wxp[W_M320]);
    for(int w:{-2,AIR_WEAPON,-1,PVP_FRAG_WEAPON})host.sendPvp(pvpEncodeKill(local,remote,true,73,2-w,true,w),true);
    pump(80);c.pvpUpdate(0);
    check("client melee frag air-support and non-weapon kills award player XP without weapon XP",
        prog::g_prof.kills==afterLauncher.kills+4&&prog::g_prof.xp>afterLauncher.xp&&
        std::equal(std::begin(prog::g_prof.wxp),std::end(prog::g_prof.wxp),std::begin(afterLauncher.wxp)));
    bool methods=true;
    for(const char* label:{"MELEE","FRAG","AIRSTRIKE","WORLD"}) {
        bool present=false;for(const auto& row:c.hfx.killFeed)present|=row.weapon==label&&row.head;
        methods&=present;
    }
    check("LAN feed distinguishes melee frag airstrike and world methods with headshot flag",methods);
    const auto afterNonWeapon=prog::g_prof;
    host.sendPvp(pvpEncodeKill(local,remote,false,73,6,false,W_M320),true);
    host.sendPvp(pvpEncodeKill(remote,local,false,73,7,true,W_M320),true);pump(80);c.pvpUpdate(0);
    check("uncredited and other-player PK cannot award local progression",prog::g_prof.xp==afterNonWeapon.xp&&
        prog::g_prof.kills==afterNonWeapon.kills&&prog::g_prof.wxp[W_M320]==afterNonWeapon.wxp[W_M320]);

    c.pvpSeenKills.clear();c.pvpKillSeq=0;c.hfx.pvpKill.reset();
    for(int event=1;event<=130;event++)if(event!=129) {
        c.net.evPvp={pvpEncodeKill(local,remote,false,73,event,true,W_M4)};c.pvpUpdate(0);
    }
    const long earnedXp=prog::g_prof.xp,earnedWeaponXp=prog::g_prof.wxp[W_M4];const int earnedKills=prog::g_prof.kills;
    c.net.evPvp={pvpEncodeKill(local,remote,false,73,1,true,W_M4),pvpEncodeKill(local,remote,false,73,130,true,W_M4)};c.pvpUpdate(0);
    check("kill replays beyond the bounded history cannot repeat XP or profile kill credit",c.pvpSeenKills.size()==128&&c.pvpKillSeq==130&&prog::g_prof.xp==earnedXp&&prog::g_prof.kills==earnedKills&&prog::g_prof.wxp[W_M4]==earnedWeaponXp&&std::find(c.pvpSeenKills.begin(),c.pvpSeenKills.end(),1)==c.pvpSeenKills.end());
    c.net.evPvp={pvpEncodeKill(local,remote,false,73,129,true,W_M4)};c.pvpUpdate(0);
    check("an unseen reordered kill inside the retained window is still credited once",prog::g_prof.kills==earnedKills+1&&prog::g_prof.wxp[W_M4]==earnedWeaponXp+prog::weaponXpValue(prog::XPE_PVP_KILL)&&std::find(c.pvpSeenKills.begin(),c.pvpSeenKills.end(),129)!=c.pvpSeenKills.end());
    const long reorderedXp=prog::g_prof.xp;c.net.evPvp={pvpEncodeKill(local,remote,false,73,129,true,W_M4)};c.pvpUpdate(0);
    check("replaying the reordered kill cannot award it twice",prog::g_prof.xp==reorderedXp&&prog::g_prof.kills==earnedKills+1&&prog::g_prof.wxp[W_M4]==earnedWeaponXp+prog::weaponXpValue(prog::XPE_PVP_KILL));

    // A reliable spawn grant can be ACKed before the new match's unreliable
    // snapshot arrives. The active previous match must retain that grant.
    PvpSpawn restartSpawn;restartSpawn.pos={3,0,7};restartSpawn.yaw=.55f;
    const auto futureSpawn=pvpEncodeSpawn(local,restartSpawn,2,74,1);
    const auto futureKill=pvpEncodeKill(local,remote,false,74,1,true,0);
    c.net.evPvp={futureSpawn,futureKill};c.pvpUpdate(0);
    check("future match spawn and kill survive a frame before their epoch snapshot",c.pvpm.epoch==73&&c.pvpAppliedLife==1&&c.net.evPvp.size()==2);
    auto restart=state;restart.epoch=74;restart.seq=1;restart.mode=PVP_FFA;
    for(auto& player:restart.pl){player.life=1;player.alive=true;player.respawn=-1;player.protect=2;}
    c.net.evPvp.push_back(pvpEncodeState(restart));c.pvpUpdate(0);
    check("the later restart snapshot consumes the retained first-life grant",c.pvpm.epoch==74&&c.pvpm.mode==PVP_FFA&&c.state==ST_PLAY&&c.pvpAppliedLife==1&&!c.pvpGrant&&c.player.health==100&&length(c.player.pos-restartSpawn.pos)<.001f&&std::fabs(c.player.yaw-restartSpawn.yaw)<.001f);
    check("future kill confirmation is delivered once after adopting the new match",c.net.evPvp.empty()&&c.pvpSeenKills.size()==1&&c.pvpSeenKills[0]==1&&c.hfx.pvpKill.newest==1);
    // PH can be lost or refer to an unapplied life. Death is persistent host state, so
    // a repeated snapshot for the same life must still put the owner on the
    // death screen instead of leaving it controlling a host-side corpse.
    auto deadOwnLife=restart;deadOwnLife.seq=2;deadOwnLife.pl[1].alive=false;deadOwnLife.pl[1].life=1;
    const int deathsBeforeSnapshot=c.netDeaths;
    deadOwnLife.pl[1].deaths=deathsBeforeSnapshot+1;
    c.net.evPvp={pvpEncodeState(deadOwnLife)};c.pvpUpdate(0);
    check("a same-life snapshot-only death still enters the local death state",
        c.state==ST_DEAD&&c.player.health==0&&c.netDeaths==deathsBeforeSnapshot+1&&
        c.pvpm.find(local)&&!c.pvpm.find(local)->alive&&!c.pvpm.find(local)->respawnRequested);
    auto staleLive=deadOwnLife;staleLive.seq=3;staleLive.pl[1].alive=true;
    c.net.evPvp={pvpEncodeState(staleLive),futureSpawn};c.pvpUpdate(0);
    check("repeated death and stale live snapshot cannot recount death or revive its life",
        c.state==ST_DEAD&&c.player.health==0&&c.netDeaths==deathsBeforeSnapshot+1&&!c.pvpGrant);
    auto nextLife=staleLive;nextLife.seq=4;nextLife.pl[1].life=2;
    c.net.evPvp={pvpEncodeState(nextLife)};c.pvpUpdate(0);
    check("a next-life snapshot without PS cannot acknowledge an unapplied local spawn",
        c.state==ST_DEAD&&c.pvpAppliedLife==1&&c.net.findById(local)->pvpLife==1);
    const auto nextSpawn=pvpEncodeSpawn(local,restartSpawn,2,74,2);
    c.player.deathTimer=0;c.net.evPvp={nextSpawn};c.pvpUpdate(0);
    check("a grant ahead of the local cooldown remains pending and marks its new match life alive",
        c.state==ST_DEAD&&c.pvpGrant&&c.pvpGrantLife==2&&c.pvpm.find(local)->alive);
    nextLife.seq=5;nextLife.pl[1].alive=false;
    c.net.evPvp={pvpEncodeState(nextLife),nextSpawn};c.pvpUpdate(0);
    c.player.deathTimer=3;c.pvpUpdate(0);
    check("a newer snapshot death cancels its pending grant and rejects a replayed dead-life PS",
        c.state==ST_DEAD&&!c.pvpGrant&&c.pvpAppliedLife==1&&c.netDeaths==deathsBeforeSnapshot+1);
    nextLife.seq=6;nextLife.pl[1].life=3;
    c.net.evPvp={pvpEncodeState(nextLife),pvpEncodeSpawn(local,restartSpawn,2,74,3)};c.pvpUpdate(0);
    check("an unapplied dead life cannot be revived by a delayed spawn assignment",
        c.state==ST_DEAD&&!c.pvpGrant&&c.pvpAppliedLife==1&&c.pvpm.find(local)->life==3);
    host.evModeIn.clear();c.pressed[VK_SPACE]=true;c.pvpUpdate(0);c.pressed[VK_SPACE]=false;pump(80);
    bool requestedLatest=false;
    for(const auto& input:host.evModeIn)requestedLatest|=input.player==local&&input.line=="MI RESP 74 3";
    check("respawn intent targets the authoritative dead life even when the applied spawn trails it",requestedLatest);
    // Reclaim packets authenticate a connection, not a new PvP deployment.
    auto liveReconnect=nextLife;liveReconnect.seq=7;liveReconnect.pl[1].life=4;liveReconnect.pl[1].alive=true;
    c.net.evPvp={pvpEncodeState(liveReconnect)};c.pvpUpdate(0);
    host.pvpHealth=true;host.pvpEpoch=74;
    auto* reclaimed=host.findById(local);reclaimed->pvpLife=4;reclaimed->alive=true;reclaimed->health=100;
    host.sendReconnectState(*reclaimed);pump(120);c.netReconnectApply();
    check("RCN for a not-yet-applied PvP life does not acknowledge its missing spawn",
        c.net.status()==NET_READY&&c.state==ST_DEAD&&c.player.health==0&&
        c.pvpAppliedLife==1&&c.net.findById(local)->pvpLife==1&&host.findById(local)->ownerLife<4);
    c.net.evPvp={pvpEncodeSpawn(local,restartSpawn,2,74,4)};c.pvpUpdate(0);
    c.curWeapon=W_M4;c.weapons[W_M4].mag=7;c.weapons[W_M4].reserve=11;c.grenades=1;
    reclaimed=host.findById(local);reclaimed->health=43;reclaimed->x=4;reclaimed->y=0;reclaimed->z=-2;
    host.sendReconnectState(*reclaimed);pump(80);c.netReconnectApply();
    check("same-life PvP reclaim restores the damaged body without refilling equipment",
        c.state==ST_PLAY&&c.player.health==43&&length(c.player.pos-Vec3(4,0,-2))<.01f&&
        c.weapons[W_M4].mag==7&&c.weapons[W_M4].reserve==11&&c.grenades==1);
    host.pvpEpoch=73;reclaimed=host.findById(local);reclaimed->health=100;reclaimed->x=20;
    host.sendReconnectState(*reclaimed);pump(80);c.netReconnectApply();
    check("old-epoch RCN cannot heal or teleport a current PvP life",
        c.state==ST_PLAY&&c.player.health==43&&length(c.player.pos-Vec3(4,0,-2))<.01f&&c.pvpAppliedLife==4);
    host.pvpEpoch=74;reclaimed=host.findById(local);reclaimed->pvpLife=3;
    host.sendReconnectState(*reclaimed);pump(80);c.netReconnectApply();
    check("old-life RCN cannot roll back the applied spawn or restore stale health",
        c.player.health==43&&c.pvpAppliedLife==4&&c.net.findById(local)->pvpLife==4&&
        length(c.player.pos-Vec3(4,0,-2))<.01f);
    auto confirmedDead=liveReconnect;confirmedDead.seq=8;confirmedDead.pl[1].alive=false;
    c.net.evPvp={pvpEncodeState(confirmedDead)};c.pvpUpdate(0);
    const Vec3 corpse=c.player.pos;
    reclaimed=host.findById(local);reclaimed->pvpLife=4;reclaimed->alive=true;reclaimed->health=100;reclaimed->x=20;
    host.sendReconnectState(*reclaimed);pump(80);c.netReconnectApply();
    check("a delayed same-life alive reclaim cannot heal or relocate a confirmed corpse",
        c.state==ST_DEAD&&c.player.health==0&&!c.net.findById(local)->alive&&
        c.pvpAppliedLife==4&&length(c.player.pos-corpse)<.001f);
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
        legacy.pvpm.addPlayer(99,1-legacy.net.myTeam(),"FEED_TARGET");
        legacy.pvpHandleKill(legacy.net.myId(),99,true,W_RPG);
        check("host feed publishes actual RPG and headshot method",!legacy.hfx.killFeed.empty()&&legacy.hfx.killFeed.front().weapon=="RPG-7"&&legacy.hfx.killFeed.front().head);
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

    // Keep the projectile alive across a weapon switch, then use real blast damage.
    legacy.colliders.clear();legacy.buildCollisionGrid();legacy.enemies.clear();
    legacy.player.pos={30,0,0};legacy.player.health=100;legacy.state=ST_PLAY;
    auto projectile=[&](bool launcher) {
        legacy.curWeapon=launcher?W_M320:W_M4;
        Grenade g;g.impact=launcher;g.type=GT_FRAG;g.pos={0,0,0};g.dmg=launcher?252.f:165.f;g.selfDmg=58;
        legacy.throwSubmit(g);legacy.curWeapon=W_DEAGLE;return g;
    };
    for(bool networked:{false,true}) {
        if(networked&&!legacy.net.host(0,false,0,"XP_HOST")){check("XP host binds",false);continue;}
        legacy.pvpm.pl.clear();legacy.pvpm.start(rules,PVP_TDM);legacy.pvpm.epoch=80;
        const int owner=legacy.pvpLocalId();legacy.pvpm.addPlayer(owner,0,"OWNER");legacy.pvpm.find(owner)->pos=legacy.player.pos;
        const int target=99;
        if(networked){NetPlayer p;p.id=target;p.team=1;p.alive=true;legacy.net.m_players.push_back(p);}
        for(bool launcher:{true,false}) {
            legacy.pvpm.addPlayer(target,1,"TARGET");auto* victim=legacy.pvpm.find(target);
            victim->alive=true;victim->health=40;victim->armor=0;victim->protectUntil=0;victim->pos={0,0,0};
            if(auto* peer=legacy.net.findById(target)){peer->alive=true;peer->health=40;peer->x=peer->y=peer->z=0;}
            const auto before=prog::g_prof;auto g=projectile(launcher);legacy.throwDetonate(g);
            const long gain=launcher?prog::weaponXpValue(prog::XPE_PVP_KILL):0;
            check(networked?(launcher?"host launcher blast credits firing weapon after switch":"host frag blast gives no weapon XP"):
                (launcher?"offline launcher blast credits firing weapon after switch":"offline frag blast gives no weapon XP"),
                !victim->alive&&prog::g_prof.kills==before.kills+1&&prog::g_prof.xp>before.xp&&
                prog::g_prof.wxp[W_M320]==before.wxp[W_M320]+gain&&prog::g_prof.wxp[W_DEAGLE]==before.wxp[W_DEAGLE]);
        }
        legacy.pvpStop();legacy.net.leave();
    }
    if(legacy.net.host(0,true,0,"COOP_XP_HOST")) {
        for(bool mine:{true,false})for(bool launcher:{true,false}) {
            legacy.enemies.clear();Enemy e;e.alive=true;e.health=e.maxHealth=40;e.armorMul=1;e.pos={0,0,0};legacy.enemies.push_back(e);
            const auto before=prog::g_prof;const int killsBefore=legacy.kills;
            auto g=projectile(launcher);if(!mine)g.throwOwner=99;
            legacy.throwDetonate(g);
            const long gain=mine&&launcher?prog::weaponXpValue(prog::XPE_KILL):0;
            check(mine?(launcher?"co-op host launcher kill retains its firing weapon":"co-op host frag kill gives no weapon XP"):
                (launcher?"remote co-op launcher cannot award host XP":"remote co-op frag cannot award host XP"),
                !legacy.enemies[0].alive&&legacy.creditKill&&legacy.kills==killsBefore+(mine?1:0)&&
                prog::g_prof.kills==before.kills+(mine?1:0)&&prog::g_prof.wxp[W_M320]==before.wxp[W_M320]+gain&&
                prog::g_prof.wxp[W_DEAGLE]==before.wxp[W_DEAGLE]&&(mine?prog::g_prof.xp>before.xp:prog::g_prof.xp==before.xp));
        }
        legacy.net.leave();
    } else check("co-op XP host binds",false);
    logLine("[pvplifecycle] ---- %d pass, %d fail ----",passed,failed);
    return failed+runReconnectTests(game);
}
