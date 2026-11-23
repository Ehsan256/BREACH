// Actual localhost UDP host and two Game clients. This exercises production
// transport and simulation; it does not claim separate-computer LAN testing.
#include "game.h"
#include "mapdef.h"
#include "level_rocket_riot.h"
#include "rocket_riot_game.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>

int runRocketRiotNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[riotnet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(Game* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("rocket_riot");
    if(!map){check("authored Blast Foundry exists",false);cleanup();return failed;}
    for(Game* g:{&h,&c,&o}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;
        g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();g->curWeapon=RIOT_WEAPON;
    }
    constexpr int port=25997;
    if(!h.net.host(port,false,map->id,"RIOT_HOST")){check("bind localhost host",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1","RIOT_CLIENT");
    DWORD until=GetTickCount()+700;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("challenger joins the real UDP lobby",c.net.status()==NET_READY&&h.net.peerCount()==2);
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_ROCKET_RIOT,1,0,false,h.matchApplied);
    until=GetTickCount()+250;do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0);
    check("lobby replicates appended Rocket Riot mode and arena",c.net.sessionFresh&&c.net.sessionPvp==PVP_ROCKET_RIOT&&c.net.sessionMode==MODE_DEATHMATCH);
    h.playerName="RIOT_HOST";c.playerName="RIOT_CLIENT";o.playerName="RIOT_LATE";
    const int hid=h.net.myId(),cid=c.net.myId();int oid=-1;
    bool observerJoined=false,clientLeft=false;std::string actualImpulse;
    auto step=[&](float dt) {
        h.frameTime=dt;h.update(dt);
        if(!clientLeft) {
            c.net.update(c.gameTime);
            for(const auto& ev:c.net.evThrowable)if(ev.line.rfind("RI ",0)==0)actualImpulse=ev.line;
            c.frameTime=dt;c.update(dt);
        }
        if(observerJoined){o.frameTime=dt;o.update(dt);}Sleep(2);
    };
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.025f);i++)step(.025f);drain(180);};
    check("host starts Rocket Riot",h.pvpStart(PVP_ROCKET_RIOT));drain(850);
    check("client adopts running epoch and initial RPG-7 life",RIOT_WEAPON==W_RPG&&c.rocketRiotOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.state==ST_PLAY&&c.pvpAppliedLife>0&&h.curWeapon==RIOT_WEAPON&&c.curWeapon==RIOT_WEAPON);
    if(!h.pvpm.find(cid)||!c.pvpm.find(cid)){check("both peers have authoritative player rows",false);cleanup();return failed;}
    // Isolate base-radius combat here; the separate event UDP suite exercises timed modifiers.
    h.riotEvents.enabled=false;
    bool onlyLauncher=true;
    for(Game* g:{&h,&c})for(int w=0;w<WEAPON_COUNT;w++)onlyLauncher&=g->pvpEvolutionAllowedWeapon(w)==(w==RIOT_WEAPON);
    check("both peers restrict the full weapon registry to RPG-7",onlyLauncher);
    check("launcher starts with one live chamber and plentiful reserve",h.weapons[RIOT_WEAPON].mag==1&&c.weapons[RIOT_WEAPON].mag==1&&h.weapons[RIOT_WEAPON].reserve>=30&&c.weapons[RIOT_WEAPON].reserve>=30);
    bool noGadgets=true;for(Game* g:{&h,&c})for(int type=0;type<GT_COUNT;type++)noGadgets&=g->grenadeCount(type)==0;
    check("both peers cannot deploy additional damaging gadgets",noGadgets);
    auto place=[&](Vec3 hp,Vec3 cp,Vec3 op=Vec3(22,0,24)) {
        h.player.pos=hp;c.player.pos=cp;if(observerJoined)o.player.pos=op;
        for(Game* g:{&h,&c,&o})if(g!=&o||observerJoined) {
            g->player.vel={};g->player.onGround=true;g->player.pitch=g->player.yaw=0;g->spawnShield=0;g->clearGameplayInput();g->netPushLocal();
        }
        drain(250);for(auto& p:h.pvpm.pl)p.protectUntil=0;
    };
    advance(1.5f);place({0,0,0},{0,0,18});
    h.pvpm.riotProgress=0;const int startScore=h.pvpm.find(hid)->score;advance(2.30f);
    check("standing in a former zone grants no score on either UDP peer",h.pvpm.find(hid)->score==startScore&&c.pvpm.find(hid)->score==startScore&&c.pvpm.riotOccupant==-1);
    place({-1,0,0},{1,0,0});const int contestedScore=h.pvpm.find(hid)->score;advance(1.3f);
    check("nearby players keep a consistent kill leaderboard without capture state",h.pvpm.find(hid)->score==contestedScore&&!h.pvpm.riotContested&&!c.pvpm.riotContested);
    h.pvpm.riotZoneLeft=.2f;advance(.65f);
    check("obsolete capture timers cannot rotate a scoring objective",h.pvpm.riotZone==0&&c.pvpm.riotZone==0&&h.pvpm.riotEvent==0&&c.pvpm.riotEvent==0);
    place({0,0,0},{0,0,-22});
    const float protectedHp=h.player.health;
    c.net.hitPlayer(hid,20,false,false,0);c.net.hitPlayer(hid,20,false,false,6);c.net.hitPlayer(hid,20,false,false,RIOT_WEAPON);drain(300);
    check("client raw rifle and launcher HIT reports cannot bypass blast authority",h.player.health==protectedHp);
    auto fireAt=[&](Game& shooter,const Vec3& target) {
        Vec3 delta=target-shooter.cameraPos();delta=normalize(delta);
        shooter.player.yaw=std::atan2(-delta.x,-delta.z);shooter.player.pitch=std::asin(clampf(delta.y,-1,1));
        shooter.player.recoilYaw=shooter.player.recoilPitch=0;shooter.curWeapon=RIOT_WEAPON;shooter.bloom=0;shooter.aiming=false;
        auto& w=shooter.weapons[RIOT_WEAPON];reloadCancel(w);w.mag=1;w.reloading=false;w.switchTimer=w.cooldown=0;
        shooter.meleeTimer=shooter.throwTimer=0;shooter.netPushLocal();drain(200);shooter.tryFire();
    };
    const int hostLaunches=h.riot.launches,hostBlasts=h.riot.blasts;
    fireAt(c,{0,0,-6.3f});advance(1.25f);
    check("remote actual launcher round is simulated and detonated on host",h.riot.blasts==hostBlasts+1&&c.throwDetonations>0);
    check("remote blast lowers host health with consistent replicated vitals",h.player.health>0&&h.player.health<protectedHp&&std::fabs(c.pvpm.find(hid)->health-h.player.health)<.05f&&h.player.damageFlash>=0);
    check("remote blast physically launches host away from the impact",h.riot.launches==hostLaunches+1&&length(h.player.pos-Vec3(0,0,0))>.15f);
    advance(2);place({0,0,-22},{0,0,0});
    // Restore health through the authoritative health channel for the next
    // independent real projectile check; no damage function is bypassed.
    for(int id:{hid,cid}){auto* p=h.pvpm.find(id);p->health=100;p->armor=0;p->protectUntil=0;h.pvpSyncVitals(id);}drain(180);
    const int clientLaunches=c.riot.launches;actualImpulse.clear();
    fireAt(h,{0,0,-6.3f});advance(1.25f);
    check("host projectile damages remote client and both see same health",c.player.health>0&&c.player.health<100&&std::fabs(h.pvpm.find(cid)->health-c.player.health)<.05f);
    check("host impulse reaches remote client exactly once over reliable transport",!actualImpulse.empty()&&c.riot.launches==clientLaunches+1&&length(c.player.pos)>.15f);
    logLine("[riotnet] impulse diagnostics before=%d after=%d position=(%.4f,%.4f,%.4f) hp=%.3f packet=%s",clientLaunches,c.riot.launches,c.player.pos.x,c.player.pos.y,c.player.pos.z,c.player.health,actualImpulse.c_str());
    const int afterImpulse=c.riot.launches;const std::string replayImpulse=actualImpulse;
    if(!replayImpulse.empty())for(int n=0;n<3;n++)h.net.sendThrowable(replayImpulse,true,cid);
    drain(300);
    check("duplicate impulse packets do not launch the victim again",!replayImpulse.empty()&&c.riot.launches==afterImpulse);
    auto impulseLine=[&](int projectile,int life) {
        std::ostringstream out;out<<"RI "<<h.pvpm.epoch<<' '<<h.throwEpoch<<' '<<projectile<<' '<<cid<<' '<<life<<' '<<++h.riot.serial<<" 2 4 0";
        return out.str();
    };
    auto transportOnly=[&](int milliseconds) {
        DWORD end=GetTickCount()+milliseconds;
        do{h.net.update(h.gameTime);c.net.update(c.gameTime);c.throwPump();Sleep(2);}while((int)(end-GetTickCount())>0);
    };
    // Explicit packet-order fixture: authenticated host messages use real UDP,
    // while the receiver's initial TY dependency is deliberately withheld.
    const int beforeTy=c.riot.launches;const std::string pendingTy=impulseLine(1000001,c.pvpAppliedLife);
    c.throwEpoch=0;h.net.sendThrowable(pendingTy,true,cid);transportOnly(180);
    const bool tyQueued=std::any_of(c.net.evThrowable.begin(),c.net.evThrowable.end(),[](const Net::ThrowableEvent& event){return event.line.rfind("RI ",0)==0;});
    check("authenticated impulse arriving before throwable epoch is retained without applying",c.riot.launches==beforeTy&&tyQueued);
    h.net.sendThrowable("TY "+std::to_string(h.throwEpoch),true,cid);transportOnly(200);
    check("delayed TY releases pending impulse exactly once",c.throwEpoch==h.throwEpoch&&c.riot.launches==beforeTy+1);
    h.net.sendThrowable(pendingTy,true,cid);transportOnly(160);
    check("retransmission after dependency resolution cannot duplicate impulse",c.riot.launches==beforeTy+1);
    // Exercise two actual shots with the native reload between them. Only the
    // first shot is initialized by the fixture; the second retains its real
    // chamber, cooldown and authenticated host cadence state.
    for(Game* shooter:{&h,&c}) {
        advance(2);place({0,0,-22},{0,0,22});
        const int shooterId=shooter->pvpLocalId();
        const auto shotCount=[&](){int count=0;for(const auto& rocket:h.grenadesList)if(rocket.throwOwner==shooterId&&rocket.rocket&&rocket.alive)count++;return count;};
        const int before=shotCount();
        fireAt(*shooter,shooter->cameraPos()+Vec3(0,40,0));advance(.05f);
        shooter->startReload();float elapsed=.05f;
        while(shooter->weapons[RIOT_WEAPON].reloading&&elapsed<2){step(.01f);elapsed+=.01f;}
        const bool loaded=shooter->weapons[RIOT_WEAPON].mag==1;
        shooter->tryFire();advance(.05f);
        check(shooter==&h?"host can launch two RPG rockets through a real accelerated reload":"client consecutive RPG rockets survive host cadence enforcement",loaded&&elapsed<1.3f&&shotCount()==before+2&&shooter->weapons[RIOT_WEAPON].mag==0);
    }
    advance(2);place({0,0,-22},{0,0,22});
    auto forgedRequest=[&](bool rocket) {
        const Vec3 origin=c.player.pos+Vec3(0,1.6f,0);const int request=++c.throwRequest;
        std::ostringstream line;line<<"TR "<<c.throwEpoch<<" 0 "<<cid<<" 0 "<<GT_FRAG<<' '<<(rocket?2:1)<<" 0 "<<request<<' '
            <<origin.x<<' '<<origin.y<<' '<<origin.z<<" 0 "<<(rocket?22:58)<<" 0 4 1 1 1 0 "<<c.pvpAppliedLife;
        c.net.sendThrowable(line.str(),true);return request;
    };
    const int beforeRejected=h.throwNext;forgedRequest(false);drain(250);
    check("host rejects the former M320 projectile while RPG is equipped",h.throwNext==beforeRejected);
    const int forged=forgedRequest(true);drain(250);
    const auto accepted=std::find_if(h.grenadesList.begin(),h.grenadesList.end(),[&](const Grenade& rocket){return rocket.throwOwner==cid&&rocket.requestId==forged;});
    check("host replaces forged RPG radius and damage with fixed Riot tuning",accepted!=h.grenadesList.end()&&accepted->rocket&&std::fabs(accepted->radius-9.f)<.001f&&accepted->dmg==260&&accepted->selfDmg==12);
    const auto mirrored=std::find_if(c.grenadesList.begin(),c.grenadesList.end(),[&](const Grenade& rocket){return rocket.throwOwner==cid&&rocket.requestId==forged;});
    check("authoritative nine-metre rocket snapshot reaches the client intact",mirrored!=c.grenadesList.end()&&mirrored->rocket&&std::fabs(mirrored->radius-9.f)<.001f&&mirrored->dmg==260);
    const int beforeSpam=h.throwNext;forgedRequest(true);drain(250);
    check("host still rejects another rocket before the accelerated reload interval",h.throwNext==beforeSpam);
    // Event combat uses real remote trigger calls and production UDP requests.
    // Only event boundaries are advanced by the fixture; subsequent chambers,
    // cooldowns, host cadence checks and rocket snapshots are left intact.
    advance(2);place({0,0,-22},{0,0,22});
    const bool savedAutoReload=g_set.autoReload;g_set.autoReload=false;
    auto eventBegin=[&](int kind) {
        auto& e=h.riotEvents;e.enabled=true;e.waiting=false;e.epoch=h.pvpm.epoch;
        e.serial++;e.kind=kind;e.clock=std::max(16.f,e.clock+4);
        e.warningAt=e.clock-3;e.beginsAt=e.clock;e.endsAt=e.clock+18;e.nextAt=e.endsAt+6;e.rain.clear();
        h.net.sendPvp(rocketRiotEventsEncode(e),true);drain(250);
    };
    auto eventEnd=[&]() {
        h.riotEvents.clock=h.riotEvents.endsAt+.01f;
        h.net.sendPvp(rocketRiotEventsEncode(h.riotEvents),true);drain(250);
    };
    auto radiusFor=[&](Game& game,int request,float radius) {
        return std::any_of(game.grenadesList.begin(),game.grenadesList.end(),[&](const Grenade& rocket){
            return rocket.alive&&rocket.rocket&&rocket.throwOwner==cid&&rocket.requestId==request&&
                std::fabs(rocket.radius-radius)<.001f&&rocket.dmg==RIOT_ENEMY_DAMAGE&&rocket.selfDmg==RIOT_SELF_DAMAGE;
        });
    };
    auto nativeClientReload=[&]() {
        c.startReload();float elapsed=0;
        while(c.weapons[RIOT_WEAPON].reloading&&elapsed<2){step(.01f);elapsed+=.01f;}
        return elapsed;
    };
    eventBegin(RIOT_EVENT_DOUBLE_EXPLOSIONS);
    check("double-explosion event is active on host and remote shooter",h.rocketRiotEventActive(RIOT_EVENT_DOUBLE_EXPLOSIONS)&&c.rocketRiotEventActive(RIOT_EVENT_DOUBLE_EXPLOSIONS));
    fireAt(c,c.cameraPos()+Vec3(0,40,0));const int doubledRequest=c.throwRequest;advance(.05f);
    check("actual remote RPG receives an authoritative eighteen-metre radius",radiusFor(h,doubledRequest,18));
    check("eighteen-metre projectile snapshot mirrors unchanged damage to shooter",radiusFor(c,doubledRequest,18));
    eventEnd();
    check("event expiry restores normal radius while launched rockets retain their own radius",h.rocketRiotBlastRadius()==9&&c.rocketRiotBlastRadius()==9&&radiusFor(h,doubledRequest,18));
    const float ordinaryReload=nativeClientReload();const int beforeNormal=h.throwNext;
    c.tryFire();const int normalRequest=c.throwRequest;advance(.05f);
    check("remote native reload and next projectile return to normal rules after doubled event",ordinaryReload>1&&ordinaryReload<1.3f&&h.throwNext==beforeNormal+1&&radiusFor(h,normalRequest,9)&&radiusFor(c,normalRequest,9));

    eventBegin(RIOT_EVENT_INSTANT_RELOAD);advance(.25f);
    check("instant reload chambers the real remote launcher without a reload request",c.rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)&&c.weapons[RIOT_WEAPON].mag==1&&!c.weapons[RIOT_WEAPON].reloading);
    const int beforeInstant=h.throwNext;c.tryFire();const int instantFirst=c.throwRequest;
    c.tryFire();const bool localDuplicateBlocked=c.throwRequest==instantFirst;
    forgedRequest(true);drain(250);
    check("instant event accepts one shot and rejects same-frame local and forged remote spam",localDuplicateBlocked&&h.throwNext==beforeInstant+1&&radiusFor(h,instantFirst,9));
    advance(.25f);const int beforeInstantSecond=h.throwNext;c.tryFire();const int instantSecond=c.throwRequest;advance(.05f);
    check("second actual remote instant shot passes host cadence after a quarter second",instantSecond>instantFirst&&h.throwNext==beforeInstantSecond+1&&radiusFor(h,instantSecond,9)&&radiusFor(c,instantSecond,9));
    eventEnd();advance(.25f);
    check("ending instant reload restores normal cadence on both peers",h.rocketRiotReloadTime()==RIOT_RELOAD_TIME&&c.rocketRiotReloadTime()==RIOT_RELOAD_TIME&&c.rocketRiotFireInterval()==RIOT_RELOAD_TIME);
    const int beforeRestored=h.throwNext;c.tryFire();const int restoredRequest=c.throwRequest;advance(.05f);
    const bool chamberEmpty=c.weapons[RIOT_WEAPON].mag==0;
    const float restoredReload=nativeClientReload();
    check("post-event shot uses normal radius and requires the full accelerated RPG reload",h.throwNext==beforeRestored+1&&radiusFor(h,restoredRequest,9)&&chamberEmpty&&restoredReload>1&&restoredReload<1.3f&&c.weapons[RIOT_WEAPON].mag==1);
    h.riotEvents.enabled=false;c.riotEvents.enabled=false;g_set.autoReload=savedAutoReload;
    // Start a fresh cover fixture after earlier large blasts. Both peers reset
    // the same authored pieces before testing a new real impact and baseline.
    advance(7);h.riotCoverReset();c.riotCoverReset();place({-6.8f,0,-13},{12,0,20});
    const bool coverIntact=h.riotCover.items.size()==16&&h.riotCover.items[0].stage==0;
    fireAt(h,{-6.8f,1.05f,-7});advance(1.1f);
    check("actual RPG impact destroys intact authored wooden cover",coverIntact&&h.riotCover.items.size()==16&&h.riotCover.items[0].stage==2);
    check("cover health and collision removal replicate to connected client",h.riotCover.items[0].seq>0&&c.riotCover.items[0].stage==2&&c.riotCover.items[0].seq==h.riotCover.items[0].seq&&
          (c.colliders[c.riotCover.items[0].collider].flags&CF_NO_PLAYER));
    const auto beforeMalformed=c.riotCover.items[1];
    h.net.sendThrowable("RCV 1 "+std::to_string(h.throwEpoch-1)+" 16 1 1 1 0",true,cid);
    h.net.sendThrowable("RCV 1 "+std::to_string(h.throwEpoch)+" 16 2 1 1 0 1 2 0",true,cid);
    h.net.sendThrowable("RCV 1 "+std::to_string(h.throwEpoch)+" 16 1 1 1 0 trailing",true,cid);drain(220);
    check("stale epoch and malformed duplicate cover batches apply no partial changes",c.riotCover.items[1].health==beforeMalformed.health&&c.riotCover.items[1].seq==beforeMalformed.seq);
    const int epoch=h.pvpm.epoch;const float clockBeforeJoin=h.pvpm.timeLeft;
    observerJoined=true;o.net.beginJoin(port,"127.0.0.1","RIOT_LATE");drain(1100);oid=o.net.myId();
    check("late third player joins running match without resetting clock",o.net.status()==NET_READY&&h.net.peerCount()==3&&o.rocketRiotOn()&&o.pvpm.epoch==epoch&&std::fabs(h.pvpm.timeLeft-clockBeforeJoin)<.01f);
    if(oid<=0||!h.pvpm.find(oid)){check("late peer receives an authoritative roster row",false);cleanup();return failed;}
    advance(2.25f);
    check("late join recovers already-destroyed cover through periodic host baseline",o.riotCover.items.size()==16&&o.riotCover.items[0].stage==2&&o.riotCover.items[0].seq==h.riotCover.items[0].seq&&
          (o.colliders[o.riotCover.items[0].collider].flags&CF_NO_PLAYER));
    check("late join uses launcher only with ammo and the same kill leaderboard",o.curWeapon==RIOT_WEAPON&&o.weapons[RIOT_WEAPON].reserve>=30&&o.pvpm.find(hid)&&o.pvpm.find(hid)->kills==h.pvpm.find(hid)->kills);
    // A real lethal projectile checks automatic respawn and stale-life impulse
    // rejection. Kill count and displayed kill score advance together.
    place({0,0,-10},{0,0,0},{12,0,20});
    auto* victim=h.pvpm.find(cid);victim->health=100;victim->armor=0;victim->protectUntil=0;h.pvpSyncVitals(cid);drain(160);
    const int victimLife=c.pvpAppliedLife,killsBefore=h.pvpm.find(hid)->kills,scoreBefore=h.pvpm.find(hid)->score;
    fireAt(h,{0,0,-2.3f});advance(.55f);
    check("nearby actual RPG splash credits exactly one kill and point",c.state==ST_DEAD&&h.pvpm.find(hid)->kills==killsBefore+1&&h.pvpm.find(hid)->score==scoreBefore+1);
    advance(1.10f);
    check("client remains dead before two-second respawn delay",c.state==ST_DEAD&&c.pvpAppliedLife==victimLife);
    // Advance the authority until its real respawn, holding the client's Game
    // update so its received PS/PH are not yet consumed. RI can cross that gap.
    for(int frame=0;frame<30;frame++){h.frameTime=.025f;h.update(.025f);c.net.update(c.gameTime);if(observerJoined){o.frameTime=.025f;o.update(.025f);}Sleep(2);}
    const auto* hostRespawn=h.pvpm.find(cid);const int nextLife=hostRespawn?hostRespawn->life:0;
    const int beforePs=c.riot.launches;const std::string pendingPs=impulseLine(1000002,nextLife);
    h.net.sendThrowable(pendingPs,true,cid);transportOnly(180);
    const bool psQueued=std::any_of(c.net.evThrowable.begin(),c.net.evThrowable.end(),[](const Net::ThrowableEvent& event){return event.line.rfind("RI ",0)==0;});
    check("future-life impulse waits for the actual delayed respawn assignment",nextLife==victimLife+1&&c.pvpAppliedLife==victimLife&&c.riot.launches==beforePs&&psQueued);
    advance(.65f);
    check("automatic respawn restores launcher and one hundred health",c.state==ST_PLAY&&c.pvpAppliedLife==victimLife+1&&c.player.health==100&&c.curWeapon==RIOT_WEAPON&&c.weapons[RIOT_WEAPON].mag==1&&c.weapons[RIOT_WEAPON].reserve>=30);
    check("received respawn assignment releases future-life impulse once",c.riot.launches==beforePs+1);
    if(c.riot.launches!=beforePs+1)logLine("[riotnet] reorder diagnostics launches=%d before=%d life=%d applied=%d grant=%d state=%d health=%.1f rowhp=%.1f queue=%u seen=%d",c.riot.launches,beforePs,c.riot.life,c.pvpAppliedLife,c.pvpGrantLife,(int)c.state,c.player.health,c.pvpm.find(cid)->health,(unsigned)c.net.evThrowable.size(),(int)c.riot.impulseSeen.count(1000002));
    h.net.sendThrowable(pendingPs,true,cid);drain(180);
    check("future-life impulse remains deduplicated after respawn",c.riot.launches==beforePs+1);
    const int respawnLaunches=c.riot.launches;if(!replayImpulse.empty())h.net.sendThrowable(replayImpulse,true,cid);drain(200);
    check("previous-life impulse cannot launch a respawned player",!replayImpulse.empty()&&c.riot.launches==respawnLaunches);
    h.pvpm.riotZone=0;h.pvpm.riotZoneLeft=20;h.pvpm.riotProgress=0;h.pvpm.riotEvent++;
    place({0,0,18},{0,0,0},{18,0,22});
    advance(.35f);const int disconnectedScore=h.pvpm.find(cid)->score;
    c.net.leave();clientLeft=true;drain(1000);advance(1.25f);
    check("disconnect removes the player without leaving a scoring ghost",!h.pvpm.find(cid)&&!h.net.findById(cid)&&h.pvpm.riotOccupant!=cid&&o.pvpm.riotOccupant!=cid);
    (void)disconnectedScore;
    h.pvpm.find(hid)->kills=h.pvpm.find(hid)->score=31;h.pvpm.find(oid)->kills=h.pvpm.find(oid)->score=44;h.pvpm.timeLeft=.7f;advance(1);drain(300);
    check("timer chooses most kills and synchronizes the winner",h.pvpm.over&&o.pvpm.over&&h.pvpm.winnerPlayer==oid&&o.pvpm.winnerPlayer==oid);
    const int oldEpoch=h.pvpm.epoch;h.pvpStart(PVP_ROCKET_RIOT);drain(700);
    bool resetScores=true;for(const auto& p:h.pvpm.pl)if(p.present)resetScores&=p.score==0&&p.kills==0;
    check("rematch resets kills and legacy zone state on a fresh replicated epoch",h.pvpm.epoch>oldEpoch&&o.pvpm.epoch==h.pvpm.epoch&&resetScores&&h.pvpm.riotZone==0&&o.pvpm.riotZone==0);
    bool rebuilt=h.riotCover.items.size()==16&&o.riotCover.items.size()==16;
    for(Game* g:{&h,&o})for(const auto& p:g->riotCover.items)rebuilt&=p.stage==0&&p.seq==0&&g->colliders[p.collider].flags==0;
    check("rematch restores all cover and collision consistently on host and observer",rebuilt);
    cleanup();logLine("[riotnet] ---- %d pass, %d fail ----",passed,failed);return failed;
}
