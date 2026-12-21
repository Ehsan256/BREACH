// Complete weapon ladder through the real Game attack, projectile and UDP paths.
#include "game.h"
#include "mapdef.h"
#include "classic_dust2.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>

int runPvpEvolutionNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const std::string& label,bool ok){(ok?passed:failed)++;logLine("[evolutionnet] %s %s",ok?"PASS":"FAIL",label.c_str());};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;g_set.autoReload=true;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;bool observerJoined=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;};
    const char* arena=std::getenv("MW4_PVP_TEST_MAP");
    const auto* map=mapDefByKey(arena&&*arena?arena:"foundry");check("real authored arena is registered",map&&pvpRulesForMap(map->id));
    if(!map){cleanup();return failed;}
    for(auto* g:{&h,&c,&o}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();
        g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();
        g->net.setPreferredTeam(0);
    }
    h.playerName="EVOLUTION_HOST";c.playerName="EVOLUTION_CHALLENGER";o.playerName="EVOLUTION_OBSERVER";
    constexpr int port=25975;
    if(!h.net.host(port,false,map->id,h.playerName.c_str())){check("bind real Evolution UDP session",false);cleanup();return failed;}
    c.net.beginJoin(port,"127.0.0.1",c.playerName.c_str());
    DWORD handshakeEnd=GetTickCount()+700;
    do{h.net.update(0);c.net.update(0);Sleep(2);}while((int)(handshakeEnd-GetTickCount())>0);
    check("actual LAN handshake joins the requested same-color team",c.net.status()==NET_READY&&h.net.peerCount()==2&&h.net.myTeam()==c.net.myTeam());
    if(c.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId();
    check("host begins Evolution",h.pvpStart(PVP_EVOLUTION));
    auto step=[&](float dt){for(auto* g:{&h,&c}){g->frameTime=dt;g->update(dt);}if(observerJoined){o.frameTime=dt;o.update(dt);}Sleep(2);};
    auto drain=[&](int milliseconds){DWORD end=GetTickCount()+milliseconds;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){int n=(int)std::ceil(seconds/.02f);for(int i=0;i<n;i++)step(.02f);drain(100);};
    auto respawnAfterDelay=[&](Game& peer){
        if(peer.state!=ST_DEAD)return peer.state==ST_PLAY;
        const int life=peer.pvpAppliedLife;const float delay=peer.pvpm.rules?peer.pvpm.rules->respawnDelay:2.f;
        const float remaining=delay-peer.player.deathTimer;
        if(remaining>.06f){advance(remaining-.04f);check("Evolution victim stays dead before the two-second cooldown",peer.state==ST_DEAD);}
        advance(std::max(.06f,delay-peer.player.deathTimer+.04f));
        const bool awaitingInput=peer.state==ST_DEAD;
        peer.inputKey(VK_SPACE,true,false);step(.02f);peer.inputKey(VK_SPACE,false,false);peer.pressed[VK_SPACE]=false;
        for(int frame=0;frame<150&&peer.state==ST_DEAD;frame++)step(.02f);
        drain(150);
        const auto* authoritative=h.pvpm.find(peer.pvpLocalId());
        const bool granted=awaitingInput&&peer.state==ST_PLAY&&peer.pvpAppliedLife==life+1&&authoritative&&authoritative->alive&&authoritative->life==peer.pvpAppliedLife;
        check("Space after the cooldown receives exactly one authoritative Evolution respawn",granted);
        return granted;
    };
    drain(600);
    check("client adopts host mode and starting weapon without local match authority",c.pvpEvolutionOn()&&c.curWeapon==h.pvpm.evolutionWeapon(0)&&c.pvpAppliedLife>0&&c.net.ffa()&&h.net.ffa());
    if(!c.pvpEvolutionOn()||!c.pvpAppliedLife){cleanup();return failed;}
    Vec3 lane;bool found=false;
    // Imported maps need their actual floors, rather than a synthetic y=0
    // plane. Check the entire lane so katana spacing, the launcher bot and all
    // intermediate respawn lineups stand on the same dry, unobstructed floor.
    for(float z=std::ceil(map->bounds.minZ+8);z<=map->bounds.maxZ-2&&!found;z+=2)
        for(float x=std::ceil(map->bounds.minX+2);x<=map->bounds.maxX-2&&!found;x+=2) {
            std::vector<float> floors;
            if(dust2Active())dust2Floors(x,z,floors);
            else floors.push_back(h.groundHeightAt(x,z,.4f,0,0));
            for(float floor:floors) {
                const Vec3 from(x,floor,z),target=from+Vec3(0,0,-6);
                bool clear=true;
                for(float distance=0;distance<=6.5f&&clear;distance+=.5f) {
                    const Vec3 at=from+Vec3(0,0,-distance);
                    clear=!h.trav.waterAt(at)&&!h.circleBlocked(at.x,at.z,at.y,.4f,1.9f,0)&&
                        std::fabs(h.groundHeightAt(at.x,at.z,.4f,at.y,0)-floor)<.05f;
                }
                for(float height:{1.15f,1.72f}) {
                    const Vec3 delta=target+Vec3(0,height,0)-(from+Vec3(0,1.66f,0));float hit=0;Vec3 normal;
                    if(h.rayBallistic(from+Vec3(0,1.66f,0),normalize(delta),length(delta),hit,normal))clear=false;
                }
                if(clear&&h.lineOfSight(from+Vec3(0,1.6f,0),target+Vec3(0,1.4f,0))) {lane=from;found=true;break;}
            }
        }
    check("fixture finds an unobstructed actual-map shooting lane",found);
    if(!found){cleanup();return failed;}
    auto lineUp=[&](float distance){
        c.player.pos=lane;h.player.pos=lane+Vec3(0,0,-distance);
        c.player.yaw=0;h.player.yaw=PI;c.player.pitch=h.player.pitch=0;
        for(auto* g:{&h,&c}){g->player.vel={};g->player.onGround=true;g->clearGameplayInput();g->netPushLocal();}
        drain(220);
    };
    advance(2.1f);lineUp(6);
    const int epoch=h.pvpm.epoch;
    const unsigned seed=h.pvpm.evolutionSeed;
    auto sameOrder=[&](const Game& peer){bool same=peer.pvpm.evolutionSeed==h.pvpm.evolutionSeed;for(int s=0;s<PVP_EVOLUTION_STAGES;s++)same&=peer.pvpm.evolutionWeapon(s)==h.pvpm.evolutionWeapon(s);return same;};
    auto marked=[&](const Game& peer,int who){const auto* p=peer.pvpm.find(who);return p&&pvpEvolutionKatanaMarked(peer.pvpm,*p);};
    check("real UDP adopts the exact shared randomized weapon order",seed>0&&sameOrder(c));
    bool completed=true,rewardsAgree=true;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++) {
        const int wi=h.pvpm.evolutionWeapon(stage);
        if(stage){respawnAfterDelay(h);advance(2.1f);lineUp(wi==W_KATANA?2.f:6.f);}
        check("stage "+std::to_string(stage+1)+" equips "+WEAPONS[wi].name+" on the remote player",
              c.curWeapon==wi&&h.pvpm.find(cid)&&h.pvpm.find(cid)->evolutionStage==stage&&c.pvpm.find(cid)->evolutionStage==stage);
        if(stage==PVP_EVOLUTION_STAGES-1)
            check("naturally earned Katana marks the challenger on host client and observer before the winning swing",
                  marked(h,cid)&&marked(c,cid)&&observerJoined&&marked(o,cid)&&!h.pvpm.over);
        else if(stage==PVP_EVOLUTION_STAGES-2)
            check("penultimate weapon is never prematurely marked on either peer",!marked(h,cid)&&!marked(c,cid)&&(!observerJoined||!marked(o,cid)));
        if(wi==W_M320) {
            const float health=h.player.health;
            c.net.hitPlayer(hid,1000,false,false,6);drain(180);
            check("forged launcher hitscan cannot bypass host projectile simulation",h.player.health==health&&h.pvpm.find(cid)->evolutionStage==stage);
            // Real input, ordinary reloads and authenticated TR requests. Aiming
            // down hits the nearby floor inside the existing 3m arming distance,
            // producing harmless duds without resetting ammo or advancing stage.
            const float shooterHealth=c.player.health;bool accepted=true,chamber=true;
            const int rounds=WEAPONS[wi].startReserve+WEAPONS[wi].magSize+2;
            for(int shot=0;shot<rounds;shot++) {
                for(int frame=0;frame<300&&(c.weapons[wi].mag<=0||c.weapons[wi].reloading||c.weapons[wi].cooldown>0||c.weapons[wi].switchTimer>0);frame++)step(.02f);
                c.player.yaw=0;c.player.pitch=-1.25f;c.player.vel={};c.netPushLocal();drain(100);
                const int next=h.throwNext,loaded=c.weapons[wi].mag;
                c.mouseDown[0]=c.mousePressed[0]=true;step(.02f);c.mouseDown[0]=c.mousePressed[0]=false;
                chamber&=loaded>0&&c.weapons[wi].mag==loaded-1&&c.weapons[wi].cooldown>0;
                drain(140);accepted&=h.throwNext==next+1;
                advance(WEAPONS[wi].reloadTime+.9f);
            }
            check("remote launcher produces accepted projectiles beyond its original ammunition budget",accepted&&chamber&&c.weapons[wi].mag>0&&c.weapons[wi].reserve>0);
            check("extra launcher shots retain arming distance and do not advance the ladder",h.player.health==health&&c.player.health==shooterHealth&&h.pvpm.find(cid)->evolutionStage==stage&&c.pvpm.find(cid)->evolutionStage==stage);

        }
        int attacks=0;
        for(;attacks<18&&!h.pvpm.over&&h.pvpm.find(cid)->score==stage;attacks++) {
            c.player.yaw=0;c.player.pitch=.035f;c.player.vel={};c.aiming=true;c.adsT=1;c.bloom=0;
            c.netPushLocal();drain(70);
            if(wi==W_KATANA){c.meleeTimer=0;c.melee();}
            else {c.weapons[wi].switchTimer=0;c.weapons[wi].cooldown=0;c.tryFire();}
            advance(wi==W_KATANA?.65f:wi==W_M320?.65f:std::max(.20f,60.f/WEAPONS[wi].rpm+.05f));
            if(h.pvpm.find(cid)->score==stage&&c.weapons[wi].mag==0&&wi!=W_KATANA){c.startReload();advance(WEAPONS[wi].reloadTime+1);}
        }
        bool credited=h.pvpm.find(cid)->score==stage+1&&c.pvpm.find(cid)&&c.pvpm.find(cid)->score==stage+1;
        if(credited)rewardsAgree&=h.pvpm.find(cid)->evolution.event==stage+1&&c.pvpm.find(cid)->evolution.event==stage+1&&
            h.pvpm.find(cid)->evolution.combo==c.pvpm.find(cid)->evolution.combo&&h.pvpm.find(cid)->evolution.flags==c.pvpm.find(cid)->evolution.flags;
        logLine("[evolutionnet] stage=%d weapon=%d attacks=%d hostscore=%d clientscore=%d hosthealth=%.1f localhealth=%.1f",stage,wi,attacks,h.pvpm.find(cid)->score,c.pvpm.find(cid)?c.pvpm.find(cid)->score:-1,h.player.health,c.player.health);
        check(std::string("real ")+(wi==W_KATANA?"katana melee":wi==W_M320?"launcher projectile":"firearm")+" kill advances both peers exactly once: "+WEAPONS[wi].name,credited);
        if(!credited){completed=false;break;}
        if(stage+1<PVP_EVOLUTION_STAGES)check("promotion keeps the normal two-second victim respawn delay",h.state==ST_DEAD&&h.pvpm.find(hid)->respawnAt>=h.pvpm.t);
        if(stage==3) {
            observerJoined=true;o.net.beginJoin(port,"127.0.0.1",o.playerName.c_str());drain(850);
            const DWORD deadline=GetTickCount()+4000;
            while((!o.pvpEvolutionOn()||!o.pvpAppliedLife)&&(int)(deadline-GetTickCount())>0)step(0);
            const auto* remote=o.pvpm.find(cid);
            check("late joiner receives the current remix stage and reward event",o.net.status()==NET_READY&&o.pvpEvolutionOn()&&sameOrder(o)&&remote&&remote->evolutionStage==4&&remote->evolution.event==4);
            if(o.pvpEvolutionOn()&&o.pvpAppliedLife) {
                const auto* rules=pvpRulesForMap(map->id);Vec3 distant=o.player.pos;float furthestDistance=0;
                if(rules)for(const auto& spawn:rules->ffa){const float distance=length(spawn.pos-lane);if(distance>furthestDistance){furthestDistance=distance;distant=spawn.pos;}}
                o.player.pos=distant;o.player.vel={};o.netPushLocal();drain(150);
            }
        }
    }
    check("all authoritative promotion reward events and combo states agree on the shooting client",rewardsAgree&&completed);
    check("only the final katana kill ends the complete synchronized match",completed&&h.pvpm.over&&c.pvpm.over&&h.pvpm.winnerPlayer==cid&&c.pvpm.winnerPlayer==cid&&h.pvpm.find(cid)->kills==PVP_EVOLUTION_STAGES);
    check("winning state removes the automatic warning simultaneously on every connected peer",completed&&!marked(h,cid)&&!marked(c,cid)&&(!observerJoined||!marked(o,cid)));
    auto previousRound=h.pvpm.snapshot();previousRound.seq=99999;
    const DWORD rematchStarted=GetTickCount();
    h.pvpStart(PVP_EVOLUTION);drain(450);
    auto traceRematch=[&](const char* phase) {
        logLine("[evolutionnet] rematch %s elapsed=%lums epoch=%d/%d/%d seed=%u/%u/%u snapshot=%d/%d queued=%zu/%zu",
            phase,(unsigned long)(GetTickCount()-rematchStarted),h.pvpm.epoch,c.pvpm.epoch,o.pvpm.epoch,
            h.pvpm.evolutionSeed,c.pvpm.evolutionSeed,o.pvpm.evolutionSeed,c.pvpSeenSnapshot,o.pvpSeenSnapshot,c.net.evPvp.size(),o.net.evPvp.size());
    };
    traceRematch("after-map-rebuild");
    // Map rebuilds are synchronous and may consume the whole wall-clock drain
    // in one update. That transition deliberately retains PV for the NEXT
    // frame; wait for its application, not for a particular loading duration.
    auto adoptedRematch=[&](const Game& peer) {
        return peer.pvpm.epoch==h.pvpm.epoch&&peer.pvpSeenSnapshot>=0&&peer.pvpm.evolutionSeed!=0;
    };
    const DWORD rematchDeadline=GetTickCount()+2500;
    while((!adoptedRematch(c)||(observerJoined&&!adoptedRematch(o)))&&(int)(rematchDeadline-GetTickCount())>0)step(0);
    traceRematch("after-snapshot-application");
    const auto* hs=h.pvpm.find(cid);const auto* cs=c.pvpm.find(cid);
    check("real rematch adopts a new epoch and clears both peers' previous kills and weapon stage",h.pvpm.epoch>epoch&&c.pvpm.epoch==h.pvpm.epoch&&hs&&cs&&hs->kills==0&&cs->kills==0&&hs->evolutionStage==0&&cs->evolutionStage==0&&c.netKills==0&&c.curWeapon==h.pvpm.evolutionWeapon(0));
    check("rematch changes the shared ladder and resets combo comeback and reward events",h.pvpm.evolutionSeed!=seed&&sameOrder(c)&&(!observerJoined||sameOrder(o))&&
          hs&&cs&&hs->evolution.event==0&&cs->evolution.event==0&&hs->evolution.combo==0&&cs->evolution.deathsAtStage==0);
    check("rematch has no stale finalist drone on host client or observer",!marked(h,cid)&&!marked(c,cid)&&(!observerJoined||!marked(o,cid)));

    // A host-owned leader defeat rewards the remote shooter through the normal
    // health packets. A third peer observes the same health and reward state.
    advance(2.3f);lineUp(6);
    h.pvpm.find(hid)->evolutionStage=3;h.pvpm.find(hid)->score=3;h.pvpm.find(hid)->protectUntil=0;
    h.pvpm.find(cid)->health=40;h.pvpm.find(cid)->armor=0;h.pvpm.find(cid)->lastDamage=0;h.pvpm.find(cid)->protectUntil=0;
    h.pvpSyncVitals(cid,false,{});h.pvpSyncT=0;drain(200);
    const bool leaderReady=h.pvpm.evolutionLeader()==hid;
    const bool bountyKill=h.pvpDamage(cid,hid,1000,false,c.player.pos,h.pvpm.evolutionWeapon(0));drain(250);
    const auto* rewarded=h.pvpm.find(cid);const auto* clientReward=c.pvpm.find(cid);
    check("leader bounty health stage and reward flag synchronize through real UDP",
          leaderReady&&bountyKill&&rewarded&&clientReward&&rewarded->health==90&&c.player.health==90&&rewarded->evolutionStage==1&&clientReward->evolutionStage==1&&
          rewarded->evolution.heal==50&&clientReward->evolution.heal==50&&(clientReward->evolution.flags&PVP_EVO_BOUNTY)&&
          (!observerJoined||(o.pvpm.find(cid)&&o.pvpm.find(cid)->health==90&&o.pvpm.find(cid)->evolution.event==1)));
    const int bountyEvent=rewarded?rewarded->evolution.event:-1;
    c.net.hitPlayer(hid,1000,false,false,0);drain(150);
    check("duplicate previous-weapon hit cannot heal again advance again or repeat the bounty",
          h.pvpm.find(cid)->health==90&&c.player.health==90&&h.pvpm.find(cid)->evolutionStage==1&&h.pvpm.find(cid)->evolution.event==bountyEvent);
    auto forged=c.pvpm.snapshot();forged.seq+=100000;forged.evolutionSeed=h.pvpm.evolutionSeed==1?2:1;
    c.net.sendPvp(pvpEncodeState(forged),true);drain(150);
    check("client-authored remix snapshot cannot overwrite host rules or reward state",h.pvpm.evolutionSeed!=forged.evolutionSeed&&sameOrder(c)&&h.pvpm.find(cid)->evolution.event==bountyEvent&&c.player.health==90);
    h.net.sendPvp(pvpEncodeState(previousRound),true);drain(150);
    check("previous-round state cannot restore the old ladder final stage or reward event",c.pvpm.epoch==h.pvpm.epoch&&sameOrder(c)&&c.pvpm.find(cid)->evolutionStage==1&&c.pvpm.find(cid)->evolution.event==bountyEvent);
    check("a client cannot apply its own authoritative promotion damage or health reward",!c.pvpDamage(cid,hid,1000,false,c.player.pos,c.curWeapon)&&c.player.health==90);

    respawnAfterDelay(h);advance(2.1f);bool comebackSync=true;
    for(int loss=1;loss<=3;loss++) {
        h.pvpm.find(cid)->protectUntil=0;h.pvpm.find(hid)->protectUntil=0;
        const int weapon=h.pvpm.evolutionWeapon(h.pvpm.find(hid)->evolutionStage);
        comebackSync&=h.pvpDamage(hid,cid,1000,false,h.player.pos,weapon);drain(180);
        comebackSync&=c.state==ST_DEAD&&h.pvpm.find(cid)->evolution.deathsAtStage==loss&&c.pvpm.find(cid)->evolution.deathsAtStage==loss;
        comebackSync&=respawnAfterDelay(c);
        comebackSync&=c.state==ST_PLAY&&c.pvpm.find(cid)->evolutionStage==1&&
            std::fabs(c.modesReloadMul()-(loss==3?1.25f:1.f))<.001f;
    }
    check("three authoritative deaths replicate comeback assistance across normal respawns",comebackSync&&h.pvpm.evolutionReloadScale(cid)==.8f&&c.pvpm.evolutionReloadScale(cid)==.8f);
    // The real input loop must finish the three-round burst after a tap, and
    // all three reliable hit reports must survive host cadence validation.
    advance(2.1f);lineUp(6);
    auto assignRemote=[&](int weapon){
        // Shaped rotations never open with a hard gun (the Coach shotgun), so
        // hard fixtures locate their assigning stage; easy guns keep stage 0.
        unsigned seed=1;int stage=0;
        if(!pvpEvolutionHardStage(weapon)){while(pvpEvolutionWeapon(0,seed,h.pvpm.evolutionGunsPerRotation)!=weapon)++seed;}
        else for(;;++seed){for(stage=0;stage<pvpEvolutionStageCount(h.pvpm.evolutionGunsPerRotation)-1;stage++)
            if(pvpEvolutionWeapon(stage,seed,h.pvpm.evolutionGunsPerRotation)==weapon)break;
            if(stage<pvpEvolutionStageCount(h.pvpm.evolutionGunsPerRotation)-1)break;}
        h.pvpStart(PVP_EVOLUTION);h.pvpm.evolutionSeed=seed;h.pvpSyncT=0;
        drain(600);advance(2.1f);lineUp(6);
        h.pvpm.find(cid)->evolutionStage=stage;h.pvpSyncT=0;drain(250);advance(.5f);
        h.pvpm.find(hid)->health=100;h.pvpm.find(hid)->armor=100;h.pvpm.find(hid)->protectUntil=0;
        h.pvpm.find(cid)->protectUntil=0;h.pvpSyncVitals(hid,false,{});drain(150);
        c.player.yaw=0;c.player.pitch=-.055f;c.player.recoilPitch=c.player.recoilYaw=0;c.player.vel={};
        c.aiming=true;c.adsT=1;c.bloom=0;c.weapons[weapon].switchTimer=0;c.weapons[weapon].cooldown=0;
        c.mouseDown[1]=true;c.netPushLocal();drain(150);
    };
    assignRemote(W_TRIDENT);const int burstBefore=c.hfx.stats.shotsFired;
    c.mouseDown[0]=c.mousePressed[0]=true;step(.02f);c.mouseDown[0]=c.mousePressed[0]=false;advance(.32f);
    const auto* burstVictim=h.pvpm.find(hid);
    check("real remote Trident tap completes three shots and host validates their combined damage",
          c.hfx.stats.shotsFired-burstBefore==3&&burstVictim->health<90&&burstVictim->health>0&&
          std::fabs(h.player.health-burstVictim->health)<.01f&&std::fabs(c.pvpm.find(hid)->health-burstVictim->health)<.02f);
    c.clearGameplayInput();assignRemote(W_COACH);h.pvpm.find(hid)->armor=0;h.pvpSyncVitals(hid,false,{});drain(100);
    c.net.hitPlayer(hid,5,false,false,W_COACH);drain(180);
    check("remote raw Coach pellet receives its five-times multiplier exactly once on host and clients",
          std::fabs(h.player.health-75)<.1f&&std::fabs(c.pvpm.find(hid)->health-75)<.1f&&
          (!observerJoined||std::fabs(o.pvpm.find(hid)->health-75)<.1f));
    c.clearGameplayInput();
    for(int weapon=W_EXP_HARRIER;weapon<=W_EXP_FUSEBOX;weapon++){
        assignRemote(weapon);h.pvpm.find(hid)->armor=0;h.pvpSyncVitals(hid,false,{});drain(120);
        for(int shot=0;shot<30&&h.state!=ST_DEAD;shot++){
            c.player.yaw=0;c.player.pitch=.035f;c.player.recoilPitch=c.player.recoilYaw=0;
            c.aiming=true;c.adsT=1;c.bloom=0;c.weapons[weapon].switchTimer=0;
            c.netPushLocal();drain(70);c.tryFire();
            advance(std::max(.25f,60.f/WEAPONS[weapon].rpm+.05f));
            if(h.state!=ST_DEAD&&c.weapons[weapon].mag==0){c.startReload();advance(WEAPONS[weapon].reloadTime+1);}
        }
        check("expansion real UDP shot, death and promotion: "+std::string(WEAPONS[weapon].name),
              h.state==ST_DEAD&&h.pvpm.find(cid)->evolutionStage==1&&c.pvpm.find(cid)->evolutionStage==1&&
              h.pvpm.find(hid)->health==0&&c.pvpm.find(hid)->health==0&&(!observerJoined||o.pvpm.find(hid)->health==0));
    }
    assignRemote(6);c.clearGameplayInput();
    // A real host-created launcher bot must own its replicated projectile and
    // receive the impact credit even while the host holds a different gun.
    h.pvpBotCount=1;h.startPvpBots();
    bool botOwner=false,botImpact=false,botOnce=false;
    if(!h.enemies.empty()) {
        auto& body=h.enemies.back();const int botId=body.pvpBotId;
        auto* racer=h.pvpm.find(botId);const int launcherStage=0;
        racer->evolutionStage=launcherStage;racer->protectUntil=0;
        body.operatorWeapon=W_M320;body.pos=lane+Vec3(0,0,-5);body.reaction=0;racer->pos=body.pos;
        auto& ammo=h.pvpBotWeapons[botId];ammo=WeaponState();ammo.mag=4;ammo.reserve=32;
        h.pvpm.find(hid)->health=100;h.pvpm.find(hid)->armor=0;h.pvpm.find(hid)->protectUntil=0;
        const size_t before=h.grenadesList.size();h.updatePvpBots(0);
        if(h.grenadesList.size()==before+1) {
            Grenade shot=h.grenadesList.back();h.grenadesList.pop_back();
            botOwner=shot.throwOwner==botId&&shot.throwId>0;
            // Stop AI after the actual launch, keeping its match identity for credit.
            h.enemies.erase(std::remove_if(h.enemies.begin(),h.enemies.end(),[&](const Enemy& e){return e.pvpBotId==botId;}),h.enemies.end());
            drain(150);bool replicated=false;for(const auto& projectile:c.grenadesList)replicated|=projectile.throwId==shot.throwId&&projectile.throwOwner==botId;
            botOwner&=replicated;
            shot.pos=h.player.pos+Vec3(0,0,-.25f);const int killsBefore=h.pvpm.find(botId)->kills;
            h.throwDetonate(shot,false);drain(180);
            botImpact=h.state==ST_DEAD&&h.pvpm.find(botId)->kills==killsBefore+1&&h.pvpm.find(botId)->evolutionStage==launcherStage+1&&c.pvpm.find(botId)&&c.pvpm.find(botId)->kills==killsBefore+1;
            h.throwDetonate(shot,false);drain(100);
            botOnce=h.pvpm.find(botId)->kills==killsBefore+1;
        }
        h.pvpm.removePlayer(botId);h.pvpBotWeapons.erase(botId);
        h.enemies.erase(std::remove_if(h.enemies.begin(),h.enemies.end(),[&](const Enemy& e){return e.pvpBotId==botId;}),h.enemies.end());
    }
    h.pvpBotCount=0;h.botRoster.clear();h.pvpSyncT=0;
    check("actual host bot launcher is replicated with the bot owner",botOwner);
    check("host bot launcher impact earns exactly one synchronized kill and stage",botImpact&&botOnce);
    respawnAfterDelay(h);advance(2.1f);
    if(observerJoined){const int departed=o.net.myId();o.pvpStop();o.net.leave();observerJoined=false;drain(500);advance(.35f);check("observer disconnect preserves the active remix and never leaves a ghost bounty target",sameOrder(c)&&h.pvpm.evolutionLeader()!=departed&&!h.pvpm.find(departed));}
    // Existing authoritative stage/life snapshots also cover tied finalists and
    // a genuinely new connection arriving after the final weapon was earned.
    for(int who:{hid,cid}) {
        auto* p=h.pvpm.find(who);p->evolutionStage=PVP_EVOLUTION_STAGES-1;p->score=p->kills=PVP_EVOLUTION_STAGES-1;
        p->evolution.event=PVP_EVOLUTION_STAGES-1;p->protectUntil=h.pvpm.t+2;
    }
    h.pvpSyncT=0;drain(250);
    check("two protected tied finalists receive persistent marks on both real UDP peers",
          h.pvpm.evolutionLeader()==-1&&marked(h,hid)&&marked(h,cid)&&marked(c,hid)&&marked(c,cid));
    o.resetGame();o.state=ST_PLAY;o.clearGameplayInput();observerJoined=true;
    o.net.beginJoin(port,"127.0.0.1",o.playerName.c_str());drain(850);
    const DWORD finalJoinDeadline=GetTickCount()+4000;
    while((!o.pvpEvolutionOn()||!o.pvpAppliedLife)&&(int)(finalJoinDeadline-GetTickCount())>0)step(0);
    check("late join after Katana receives every existing finalist without a separate beacon packet",
          o.net.status()==NET_READY&&sameOrder(o)&&marked(o,hid)&&marked(o,cid));
    c.pvpStop();c.net.leave();drain(100);
    auto traceDeparture=[&](const char* phase) {
        logLine("[evolutionnet] finalist departure %s hostNet=%d observerNet=%d hostRoster=%d observerRoster=%d hostMarked=%d observerMarked=%d survivingHost=%d survivingObserver=%d syncIn=%.3f hostTime=%.2f observerTime=%.2f",
            phase,h.net.findById(cid)?1:0,o.net.findById(cid)?1:0,h.pvpm.find(cid)?1:0,o.pvpm.find(cid)?1:0,
            marked(h,cid)?1:0,marked(o,cid)?1:0,marked(h,hid)?1:0,marked(o,hid)?1:0,h.pvpSyncT,h.pvpm.t,o.pvpm.t);
    };
    traceDeparture("transport-drained");
    // BYE/PX immediately remove the transport peer; authoritative roster PV is
    // published every .25 simulation seconds. A zero-dt socket drain freezes
    // that timer and cannot verify the normal gameplay replication deadline.
    advance(.35f);traceDeparture("after-authoritative-snapshot");
    check("disconnect of a marked finalist removes their drone on host and remaining client",
          !h.pvpm.find(cid)&&!o.pvpm.find(cid)&&!marked(h,cid)&&!marked(o,cid)&&marked(h,hid)&&marked(o,hid));
    cleanup();logLine("[evolutionnet] ---- %d pass, %d fail ----",passed,failed);return failed;
}
