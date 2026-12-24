#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runRocketRiotMovementTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[riotmovement] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    settingsDefaultKeys();g_set.sprintToggle=g_set.crouchToggle=false;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("rocket_riot");
    if(!map){check("Riot map exists",false);cleanup();return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;
    g.hostilesEnabled=false;g.enemies.clear();g.pvpBotCount=0;g.botRosterCustom=false;
    check("real Riot match starts",g.pvpStart(PVP_ROCKET_RIOT));g.rocketRiotLoadout();
    g.ballisticWorld.clear();g.colliders.clear();g.ramps.clear();g.colliders.push_back({{-100,-2,-100},{100,0,100}});g.buildCollisionGrid();g.riotCover.items.clear();
    const int local=g.pvpLocalId();
    for(int id:{local,70}){auto& p=g.pvpm.addPlayer(id,0,id==70?"CHALLENGER":"LOCAL");p.life=std::max(1,p.life);p.alive=p.present=p.connected=true;p.health=100;p.armor=0;p.protectUntil=0;p.pos={0,0,float(id==70?-24:0)};}
    auto force=[&](int kind){g.riotEvents=RiotEventState();auto& s=g.riotEvents;s.epoch=g.pvpm.epoch;s.serial=kind+1;s.kind=kind;s.enabled=true;s.waiting=false;s.warningAt=0;s.beginsAt=3;s.clock=4;s.endsAt=21;s.nextAt=27;g.riotMovement=RiotMovementState();};
    auto place=[&](){g.clearGameplayInput();g.player=PlayerState();g.player.pos={};g.player.vel={};g.player.onGround=true;g.player.health=100;g.player.stamina=1;g.player.yaw=g.player.pitch=0;g.state=ST_PLAY;g.aiming=false;g.spawnShield=0;auto* p=g.pvpm.find(local);p->alive=true;p->health=100;p->pos={};};
    auto step=[&](int n){for(int i=0;i<n;i++){g.updatePlayer(.01f);g.riotEvents.clock+=.01f;g.pvpm.t+=.01f;}};
    auto jump=[&](){place();g.keys[g_set.key[ACT_JUMP]]=true;float apex=0;for(int i=0;i<400;i++){step(1);g.keys[g_set.key[ACT_JUMP]]=false;apex=std::max(apex,g.player.pos.y);if(i>3&&g.player.onGround)break;}return apex;};
    force(RIOT_EVENT_NONE);const float normal=jump();
    force(RIOT_EVENT_LOW_GRAVITY);const float moon=jump();
    check("low gravity raises a real jump above four metres then lands safely",normal>1.1f&&normal<1.3f&&moon>4.3f&&moon<4.7f&&g.player.onGround&&g.player.health==100);
    g.riotEvents.clock=g.riotEvents.endsAt;const float restored=jump();
    check("event expiry restores ordinary jump physics",std::fabs(restored-normal)<.02f&&g.rocketRiotGravityScale()==1);
    force(RIOT_EVENT_LOW_GRAVITY);place();g.player.pos.y=20;g.player.onGround=false;step(190);
    check("low-gravity falling speed is capped while airborne",!g.player.onGround&&g.player.vel.y>=-8.501f&&g.player.pos.y>5);
    g.colliders.push_back({{-3,2.25f,-3},{3,2.6f,3}});g.buildCollisionGrid();force(RIOT_EVENT_LOW_GRAVITY);
    check("high jumps retain the real ceiling collision",jump()<.46f&&g.player.onGround);
    g.colliders.resize(1);g.buildCollisionGrid();
    auto run=[&](int kind){force(kind);place();g.keys[g_set.key[ACT_FORWARD]]=true;step(90);return -g.player.pos.z;};
    const float walk=run(RIOT_EVENT_NONE),fast=run(RIOT_EVENT_SPEED_DEMON),slow=run(RIOT_EVENT_SLOW_MOTION);
    check("actual ground movement doubles and halves under the matching events",fast>walk*1.9f&&fast<walk*2.1f&&slow>walk*.45f&&slow<walk*.55f);
    const float reverse=run(RIOT_EVENT_REVERSE_CONTROLS);
    check("reverse controls invert walking without changing aim",reverse<-walk*.95f&&g.player.yaw==0&&g.player.pitch==0);
    force(RIOT_EVENT_SPEED_DEMON);place();g.colliders.push_back({{1.4f,0,-4},{1.8f,8,4}});g.buildCollisionGrid();g.keys[g_set.key[ACT_RIGHT]]=true;step(90);
    check("doubled movement still sweeps against walls",g.player.pos.x<1.1f&&g.player.pos.x>.5f);
    g.colliders.resize(1);g.buildCollisionGrid();
    force(RIOT_EVENT_BOUNCY_WORLD);place();step(1);const int life=g.pvpm.find(local)->life;
    check("a grounded living player automatically bounces",!g.player.onGround&&g.player.vel.y>8&&g.player.pos.y>0);
    check("same landing cannot be bounced twice or in midair",g.rocketRiotBounceImpulse(local,life,{},true)==0&&g.rocketRiotBounceImpulse(local,life,{},false)==0);
    int hops=1;float previous=g.player.vel.y;for(int i=0;i<300;i++){step(1);if(previous<=0&&g.player.vel.y>8)hops++;previous=g.player.vel.y;}
    check("bounces repeat only after genuine landings",hops>=3&&hops<=5&&g.player.health==100);
    g.player.health=0;check("dead players cannot bounce",g.rocketRiotBounceImpulse(local,life,{},true)==0);g.player.health=100;
    check("a stale player life cannot trigger a bounce",g.rocketRiotBounceImpulse(local,life+1,{},true)==0);
    force(RIOT_EVENT_BOUNCY_WORLD);place();g.colliders.push_back({{-3,2,-3},{3,2.4f,3}});g.buildCollisionGrid();step(90);
    check("low roofs suppress auto-bounce rather than jittering against the ceiling",g.player.onGround&&std::fabs(g.player.pos.y)<.001f);
    g.colliders.resize(1);g.buildCollisionGrid();force(RIOT_EVENT_EARTHQUAKE);place();float displacement=0,roll=0;
    for(int i=0;i<1000;i++){step(1);displacement=std::max(displacement,length(g.player.pos));roll=std::max(roll,std::fabs(g.rocketRiotQuakeRoll()));}
    check("earthquake moves the real body and keeps shake bounded",displacement>.02f&&displacement<.6f&&roll>.005f&&roll<.018f);
    g.riotEvents.clock=g.riotEvents.endsAt;const Vec3 before=g.player.pos;step(100);
    check("earthquake expiry leaves no artificial sliding velocity",length(g.player.pos-before)<.001f&&length(g.player.vel)<.001f&&g.rocketRiotQuakeRoll()==0);

    g.spawnPvpBot({70,0,1});
    if(g.enemies.empty())check("Riot bot body spawned",false);
    else {
        auto botReady=[&](int kind){force(kind);place();auto* p=g.pvpm.find(70);p->alive=true;p->health=100;p->pos={0,0,-36};auto& e=g.enemies.back();e.alive=true;e.health=100;e.pos=p->pos;e.vel={};e.pvpBotLife=p->life;e.path.clear();e.pathIdx=0;e.reaction=100;botAimReady(e,g.pvpm.find(local)->pos,local);e.mind.strafeT=1e6f;e.mind.strafeDir=0;auto& w=g.pvpBotWeapons[70];w.cooldown=100;w.mag=1;w.reloading=false;};
        auto botStep=[&](int n){for(int i=0;i<n;i++){g.updatePvpBots(.01f);g.riotEvents.clock+=.01f;g.pvpm.t+=.01f;}};
        // 36 m: the bot runs at its target for the whole measurement; nearer than 25 m it would sidestep instead.
        botReady(RIOT_EVENT_NONE);botStep(80);const float regular=g.enemies.back().vel.z;
        botReady(RIOT_EVENT_SPEED_DEMON);botStep(80);const float boosted=g.enemies.back().vel.z;
        botReady(RIOT_EVENT_SLOW_MOTION);botStep(80);const float slowed=g.enemies.back().vel.z;
        logLine("[riotmovement] bot speed regular %.2f, boosted %.2f, slowed %.2f",regular,boosted,slowed);check("host bots receive the same movement multipliers",regular>3&&boosted>regular*1.9f&&slowed<regular*.55f&&slowed>regular*.45f);
        botReady(RIOT_EVENT_REVERSE_CONTROLS);botStep(20);
        check("host bot direction also reverses",g.enemies.back().vel.z<-.5f&&g.enemies.back().pos.z<-36);
        botReady(RIOT_EVENT_BOUNCY_WORLD);botStep(1);
        check("host bot launches using the shared bounce lease",g.enemies.back().vel.y>8&&g.enemies.back().pos.y>0);
        botReady(RIOT_EVENT_LOW_GRAVITY);g.enemies.back().pos.y=20;g.enemies.back().vel.y=-1;botStep(160);
        check("host bot slow fall matches the player cap",g.enemies.back().vel.y>=-8.501f&&g.enemies.back().pos.y>5);
        botReady(RIOT_EVENT_INSTANT_RELOAD);auto& w=g.pvpBotWeapons[70];w.mag=0;reloadStart(w,RIOT_WEAPON);botStep(1);
        check("instant reload refills a bot already midway through reload",w.mag==1&&!w.reloading&&w.cooldown<=RIOT_INSTANT_FIRE_INTERVAL);
        g.enemies.back().reaction=0;botAimReady(g.enemies.back(),g.pvpm.find(local)->pos,local);w.cooldown=0;g.grenadesList.clear();botStep(1);
        check("instant reload bot fires a real rocket and keeps one round",g.grenadesList.size()==1&&g.grenadesList[0].rocket&&w.mag==1&&w.cooldown>0&&w.cooldown<=RIOT_INSTANT_FIRE_INTERVAL);
    }
    NetMotion ordinary,boosted;
    for(auto* motion:{&ordinary,&boosted}){motion->push({1,1,1,{0,0,0},0,0,true});motion->push({2,1.05,1.05,{1,0,0},0,0,true});}
    boosted.maximumSpeed=24;ordinary.render(1.2);boosted.render(1.2);
    check("remote presentation permits doubled sprint while retaining normal cap",boosted.pos.x>ordinary.pos.x+.2f&&boosted.pos.x<3.01f&&ordinary.maximumSpeed==15);
    g.pvpStop();g.pvpStart(PVP_TDM);force(RIOT_EVENT_SPEED_DEMON);
    check("stale event state cannot alter other modes",g.rocketRiotMoveScale()==1&&g.rocketRiotGravityScale()==1&&g.rocketRiotBounceImpulse(local,life,{},true)==0);
    cleanup();logLine("[riotmovement] ---- %d pass, %d fail ----",passed,failed);return failed;
}
