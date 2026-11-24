// Production Game instances and real localhost UDP sockets. Fixtures position
// players and the ball; shots, authority, snapshots and scoring use real paths.
#include "game.h"
#include "mapdef.h"
#include "knockout.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runKnockoutNetTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[knockoutnet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*late;
    auto cleanup=[&](){for(Game* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("knockout_stadium");
    if(!map){check("stadium map is registered",false);cleanup();return failed;}
    for(Game* g:{&h,&c,&o}){
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->pvpBotCount=0;g->botRosterCustom=false;g->clearGameplayInput();g->curWeapon=W_RPG;
        // Build lazy viewmodel/update assets before the real-time socket
        // leases begin. The fixture's three Games otherwise share one thread,
        // so a cold asset load can prevent every peer from servicing UDP.
        g->frameTime=0;g->update(0);
    }
    constexpr int port=25995;
    if(!h.net.host(port,false,map->id,"KO_BLUE")){check("bind real UDP host socket",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","KO_RED");
    DWORD until=GetTickCount()+800;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("opposing player joins over real UDP",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId();int oid=-1;
    h.net.setAssignedTeam(hid,0);h.net.setAssignedTeam(cid,1);
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_KNOCKOUT,1,0,false,h.matchApplied);
    until=GetTickCount()+250;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("lobby transmits the new team stadium mode",c.net.sessionFresh&&c.net.sessionPvp==PVP_KNOCKOUT&&c.net.sessionMode==MODE_DEATHMATCH);
    h.playerName="KO_BLUE";c.playerName="KO_RED";o.playerName="KO_LATE";
    bool lateJoined=false,clientLeft=false;
    auto step=[&](float dt){h.frameTime=dt;h.update(dt);if(!clientLeft){c.frameTime=dt;c.update(dt);}if(lateJoined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.025f);i++)step(.025f);drain(180);};
    check("host starts team Knockout",h.pvpStart(PVP_KNOCKOUT));drain(850);
    check("client receives ball epoch and initial kickoff",c.knockoutOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.knockout.epoch==h.pvpm.epoch&&c.knockout.kickoff>2.99f&&c.knockout.seq>0);
    if(!h.pvpm.find(cid)||!h.pvpm.find(hid)||!c.pvpm.find(cid)){check("authoritative roster contains both players",false);cleanup();return failed;}
    check("team assignments put opponents in opposite home halves",h.pvpm.find(hid)->team==0&&h.pvpm.find(cid)->team==1&&h.player.pos.z<0&&c.player.pos.z>0);
    h.riotEvents.enabled=false;
    auto place=[&](Vec3 hp,Vec3 cp,Vec3 op=Vec3(17,0,-24)){
        h.player.pos=hp;c.player.pos=cp;if(lateJoined)o.player.pos=op;
        for(Game* g:{&h,&c,&o})if((g!=&c||!clientLeft)&&(g!=&o||lateJoined)){
            g->player.vel={};g->player.onGround=true;g->player.pitch=g->player.yaw=0;g->spawnShield=0;g->clearGameplayInput();g->netPushLocal();
        }
        drain(250);for(auto& p:h.pvpm.pl)p.protectUntil=0;
    };
    auto fireAt=[&](Game& shooter,const Vec3& target){
        shooter.curWeapon=W_RPG;shooter.bloom=0;shooter.aiming=false;
        auto& w=shooter.weapons[W_RPG];reloadCancel(w);w.mag=1;w.reloading=false;w.switchTimer=w.cooldown=0;
        shooter.meleeTimer=shooter.throwTimer=0;shooter.netPushLocal();drain(180);
        const int id=shooter.pvpLocalId();
        auto ready=[&](){
            const auto* body=h.pvpm.find(id);const auto* peer=h.net.findById(id);
            if(!body||!peer||!body->connected||!body->alive||body->life<=0||shooter.state!=ST_PLAY||
               (!shooter.net.isHost()&&shooter.net.status()!=NET_READY)||shooter.net.reconnectPending||peer->disconnected||
               shooter.pvpm.epoch!=h.pvpm.epoch||shooter.pvpAppliedLife!=body->life||
               shooter.throwEpoch<=0||shooter.throwEpoch!=h.throwEpoch||h.knockoutWaiting()||shooter.knockoutWaiting())return false;
            if(length(body->pos-shooter.player.pos)>.05f)return false;
            return shooter.net.isHost()||(peer->ownerLife==body->life&&peer->weapon==W_RPG&&length(Vec3(peer->x,peer->y,peer->z)-shooter.player.pos)<.05f);
        };
        // This waits only for transport/setup dependencies. It never retries a
        // shot or advances projectile/respawn simulation to rescue an assertion.
        const DWORD limit=GetTickCount()+2500;int stable=0;
        do{shooter.netPushLocal();step(0);stable=ready()?stable+1:0;if(stable>=2)break;}while((int)(limit-GetTickCount())>0);
        if(stable<2){
            const auto* body=h.pvpm.find(id);const auto* peer=h.net.findById(id);
            logLine("[knockoutnet] shot not ready id=%d status=%d reconnect=%d epoch=%d/%d throw=%d/%d life=%d/%d ownerLife=%d waiting=%d/%d pos=(%.3f,%.3f,%.3f) host=(%.3f,%.3f,%.3f)",
                id,(int)shooter.net.status(),int(shooter.net.reconnectPending),shooter.pvpm.epoch,h.pvpm.epoch,shooter.throwEpoch,h.throwEpoch,
                shooter.pvpAppliedLife,body?body->life:-1,peer?peer->ownerLife:-1,int(shooter.knockoutWaiting()),int(h.knockoutWaiting()),
                shooter.player.pos.x,shooter.player.pos.y,shooter.player.pos.z,body?body->pos.x:0,body?body->pos.y:0,body?body->pos.z:0);
            return false;
        }
        // Reconnect applies an authoritative position/yaw correction inside
        // the drain above. Aim from the final confirmed body, never before it.
        const Vec3 delta=normalize(target-shooter.cameraPos());shooter.player.yaw=std::atan2(-delta.x,-delta.z);shooter.player.pitch=std::asin(clampf(delta.y,-1,1));
        shooter.player.recoilYaw=shooter.player.recoilPitch=0;shooter.netPushLocal();
        const int launchBefore=shooter.net.isHost()?h.throwNext:shooter.throwRequest;
        shooter.tryFire();const int launchAfter=shooter.net.isHost()?h.throwNext:shooter.throwRequest;
        if(launchAfter!=launchBefore+1)logLine("[knockoutnet] local shot rejected id=%d counter=%d/%d state=%d mag=%d reload=%d cooldown=%.3f waiting=%d",
            id,launchBefore,launchAfter,int(shooter.state),w.mag,int(w.reloading),w.cooldown,int(shooter.knockoutWaiting()));
        return launchAfter==launchBefore+1;
    };
    advance(3.1f);place({18,0,-18},{0,0,-8});
    check("kickoff finishes on host and client",!h.knockoutWaiting()&&!c.knockoutWaiting());
    const int dets=h.throwDetonations,projectiles=h.throwNext;const bool ballShot=fireAt(c,h.knockout.pos);advance(.4f);
    const bool ballImpact=ballShot&&h.throwDetonations>dets&&h.knockout.lastTouch==cid&&h.knockout.vel.z>2&&h.knockout.blasts.size()==1;
    if(!ballImpact)logLine("[knockoutnet] ball shot diagnostic launched=%d request=%d hostProjectiles=%d/%d detonations=%d/%d touch=%d receipts=%u status=%d ball=(%.3f,%.3f,%.3f) velocity=(%.3f,%.3f,%.3f)",
        int(ballShot),c.throwRequest,projectiles,h.throwNext,dets,h.throwDetonations,h.knockout.lastTouch,(unsigned)h.knockout.blasts.size(),int(c.net.status()),
        h.knockout.pos.x,h.knockout.pos.y,h.knockout.pos.z,h.knockout.vel.x,h.knockout.vel.y,h.knockout.vel.z);
    check("a real remote RPG reaches the ball and detonates on authority",ballImpact);
    advance(.2f);
    check("client receives moving ball with bounded interpolation error",length(h.knockout.vel)>2&&c.knockout.seq>0&&length(c.knockout.renderPos-h.knockout.pos)<3.f&&length(c.knockout.pos-h.knockout.pos)<1.5f);
    const Vec3 hostBall=h.knockout.pos;const int hostSeq=h.knockout.seq;
    KnockoutState forged=h.knockout;forged.seq+=500;forged.pos={20,1,20};c.net.sendModeInput(knockoutEncode(forged));drain(250);
    check("client cannot author ball snapshots or teleport the host ball",length(h.knockout.pos-hostBall)<.001f&&h.knockout.seq==hostSeq);
    const int clientSeq=c.knockout.seq;const Vec3 clientBall=c.knockout.pos;
    forged=h.knockout;forged.seq+=100;forged.vel={100,0,0};h.net.sendPvp(knockoutEncode(forged),true);drain(250);
    check("malformed authenticated host snapshot is rejected without partial state",c.knockout.seq==clientSeq&&length(c.knockout.pos-clientBall)<.001f);
    h.net.sendPvp(h.knockoutSnapshot(),true);drain(180);
    check("retransmitted ball snapshot is idempotent",c.knockout.seq==clientSeq);
    place({18,0,-18},{-18,0,18});
    auto goalFixture=[&](int team,int toucher){h.knockout.kickoff=0;h.knockout.waiting=false;h.pvpm.riotWaiting=false;h.knockout.pos={0,.85f,team==0?32.7f:-32.7f};h.knockout.vel={0,0,team==0?12.f:-12.f};h.knockout.lastTouch=toucher;h.knockout.lastTouchTeam=h.pvpm.find(toucher)->team;h.knockout.touchAge=0;h.knockout.sendTimer=0;};
    goalFixture(0,hid);advance(.2f);
    check("goal crossing awards one goal and five team points on both peers",h.knockout.goals[0]==1&&c.knockout.goals[0]==1&&h.pvpm.teamScore[0]==5&&c.pvpm.teamScore[0]==5&&h.knockout.goalSerial==c.knockout.goalSerial);
    check("scorer statistics survive the real player-state snapshot",h.pvpm.find(hid)->score==5&&c.pvpm.find(hid)->score==5&&h.pvpm.find(hid)->objective==1&&c.pvpm.find(hid)->objective==1);
    check("goal reset is immediate and safe on both peers",h.knockout.kickoff>2.8f&&c.knockout.kickoff>2.8f&&length(h.knockout.pos-Vec3(0,.85f,0))<.001f&&length(c.knockout.renderPos-h.knockout.pos)<.001f);
    const auto goalPacket=h.knockoutSnapshot();const int serial=c.knockout.goalSerial;h.net.sendPvp(goalPacket,true);h.net.sendPvp(goalPacket,true);drain(250);
    check("reliable goal retransmission cannot duplicate team score",c.knockout.goalSerial==serial&&c.knockout.goals[0]==1&&c.pvpm.teamScore[0]==5);
    const int epoch=h.pvpm.epoch;const float timeBefore=h.pvpm.timeLeft;
    lateJoined=true;o.net.beginJoin(port,"127.0.0.1","KO_LATE");drain(1100);oid=o.net.myId();
    check("late join receives current goal score and midfield reset without restarting round",o.net.status()==NET_READY&&o.knockoutOn()&&o.knockout.epoch==epoch&&o.knockout.goals[0]==1&&o.pvpm.teamScore[0]==5&&h.pvpm.epoch==epoch&&std::fabs(h.pvpm.timeLeft-timeBefore)<.01f);
    if(!h.pvpm.find(oid)){check("late player has a roster row",false);cleanup();return failed;}
    // Keep the late player on Blue so the original Red departure removes the
    // entire opposing team rather than just one participant from a full match.
    h.net.setAssignedTeam(oid,0);h.pvpm.find(oid)->team=0;h.pvpSyncT=0;drain(250);
    advance(3.1f);place({18,0,-18},{-18,0,18});
    h.knockout.pos={0,.85f,0};h.knockout.vel={4,0,0};h.knockout.sendTimer=0;advance(.1f);
    c.net.leave();clientLeft=true;drain(1000);const float pausedClock=h.pvpm.timeLeft;const Vec3 pausedBall=h.knockout.pos;advance(.7f);
    check("last opposing player disconnect pauses ball and round instead of awarding free points",!h.pvpm.find(cid)&&h.pvpm.riotWaiting&&o.pvpm.riotWaiting&&h.knockout.waiting&&o.knockout.waiting&&std::fabs(h.pvpm.timeLeft-pausedClock)<.001f&&length(h.knockout.pos-pausedBall)<.001f);
    h.net.setAssignedTeam(oid,1);h.pvpm.find(oid)->team=1;h.pvpSyncT=0;advance(.2f);
    check("opposing team returning resumes clock and physics",!h.pvpm.riotWaiting&&!o.pvpm.riotWaiting&&h.pvpm.timeLeft<pausedClock-.1f&&length(h.knockout.pos-pausedBall)>.1f);
    h.pvpm.timeLeft=.3f;advance(.5f);
    check("five-minute scoring rules replicate the winning team and freeze the ball",h.pvpm.over&&o.pvpm.over&&h.pvpm.winnerTeam==0&&o.pvpm.winnerTeam==0&&h.knockout.waiting&&o.knockoutWaiting());
    const auto oldPacket=h.knockoutSnapshot();const int oldEpoch=h.pvpm.epoch;h.pvpStart(PVP_KNOCKOUT);drain(850);
    check("rematch starts a fresh epoch with no inherited goals or team points",h.pvpm.epoch>oldEpoch&&o.pvpm.epoch==h.pvpm.epoch&&h.knockout.epoch==o.knockout.epoch&&h.knockout.goals[0]==0&&o.knockout.goals[0]==0&&h.pvpm.teamScore[0]==0&&o.pvpm.teamScore[0]==0&&o.knockout.kickoff==3);
    h.net.sendPvp(oldPacket,true);drain(200);
    check("previous-round UDP ball packet cannot resurrect a goal in the rematch",o.knockout.epoch==h.pvpm.epoch&&o.knockout.goalSerial==0&&o.knockout.goals[0]==0);

    advance(3.1f);h.riotEvents.enabled=false;place({-12,0,-15},{18,0,18},{-12,0,0});
    const int remoteLife=o.pvpAppliedLife,killBefore=h.pvpm.find(hid)->kills;
    for(int id:{hid,oid}){auto* p=h.pvpm.find(id);p->health=100;p->armor=0;p->protectUntil=0;h.pvpSyncVitals(id);}drain(180);
    const bool lethalShot=fireAt(h,{-12,0,-1.8f});advance(.55f);
    check("actual RPG kills the remote opponent and awards exactly one team point",lethalShot&&o.state==ST_DEAD&&o.player.health<=0&&!h.pvpm.find(oid)->alive&&h.pvpm.find(oid)->health<=0&&h.pvpm.find(hid)->kills==killBefore+1&&h.pvpm.teamScore[0]==1&&o.pvpm.teamScore[0]==1);
    advance(1.1f);
    check("remote death remains in place before the two-second respawn delay",o.state==ST_DEAD&&o.pvpAppliedLife==remoteLife);
    advance(.75f);
    check("real automatic respawn restores matching health and RPG life on both peers",o.state==ST_PLAY&&o.pvpAppliedLife==remoteLife+1&&o.player.health==100&&h.pvpm.find(oid)->health==100&&o.curWeapon==W_RPG&&o.weapons[W_RPG].mag==1&&h.pvpm.find(oid)->life==o.pvpAppliedLife);

    // Each warning, active phase and expiry crosses the real KO transport.
    // Event clocks are moved to boundaries; the native combat suite separately
    // exercises their movement, reload, blackout and explosion mechanics.
    for(int kind=1;kind<RIOT_EVENT_COUNT;kind++){
        auto& e=h.riotEvents;e.enabled=true;e.waiting=false;e.epoch=h.pvpm.epoch;e.serial++;
        e.kind=kind;e.clock=std::max(8.f,e.clock+7);e.warningAt=e.clock-2;e.beginsAt=e.clock+1;
        e.endsAt=e.beginsAt+RIOT_EVENT_DURATION;e.nextAt=e.endsAt+RIOT_EVENT_BREAK;e.nextRainAt=e.endsAt;e.rain.clear();
        h.net.sendPvp(rocketRiotEventsEncode(e),true);drain(120);
        const bool warning=e.phase()==1&&o.riotEvents.phase()==1&&o.riotEvents.kind==kind&&o.riotEvents.serial==e.serial;
        e.clock=e.beginsAt+.8f;h.net.sendPvp(rocketRiotEventsEncode(e),true);drain(120);
        const bool active=h.rocketRiotEventActive(kind)&&o.rocketRiotEventActive(kind)&&std::fabs(e.clock-o.riotEvents.clock)<.01f;
        bool tuning=true;
        if(kind==RIOT_EVENT_BLACKOUT)tuning=h.rocketRiotBlackoutBlend()>.99f&&o.rocketRiotBlackoutBlend()>.99f;
        if(kind==RIOT_EVENT_LOW_GRAVITY)tuning=h.rocketRiotGravityScale()==.5f&&o.rocketRiotGravityScale()==.5f;
        if(kind==RIOT_EVENT_DOUBLE_EXPLOSIONS)tuning=h.rocketRiotBlastRadius()==9&&o.rocketRiotBlastRadius()==9;
        if(kind==RIOT_EVENT_INSTANT_RELOAD)tuning=h.rocketRiotReloadTime()==0&&o.rocketRiotReloadTime()==0&&o.weapons[W_RPG].mag==1;
        e.clock=e.endsAt+.01f;h.net.sendPvp(rocketRiotEventsEncode(e),true);drain(120);
        const bool ended=!h.rocketRiotEventActive(kind)&&!o.rocketRiotEventActive(kind)&&o.riotEvents.phase()==0;
        const std::string label=std::string("UDP Knockout warning, effect and expiry: ")+rocketRiotEventName(kind);
        check(label.c_str(),warning&&active&&tuning&&ended);
    }
    check("expired events restore normal Knockout blast radius and reload",h.rocketRiotBlastRadius()==4.5f&&o.rocketRiotBlastRadius()==4.5f&&h.rocketRiotReloadTime()>1&&o.rocketRiotGravityScale()==1);
    cleanup();logLine("[knockoutnet] ---- %d pass, %d fail ----",passed,failed);return failed;
}
