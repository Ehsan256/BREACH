#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "extraction_assets.h"

int runInfectionStalkerTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[stalker] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();g_set.sprintToggle=g_set.crouchToggle=false;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("UDP host starts",h.net.host(0,false,map->id,"STALKER_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","STALKER_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","STALKER_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three peers complete compatible protocol handshake",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto tick=[&](float dt=.02f){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i)tick();drain(120);};
    h.infectionPreference=INFECTION_STALKER;h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={cid,oid};advance(10.5f);
    auto place=[&](Game& g,Vec3 at){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.player.stamina=1;g.netPushLocal();};
    auto arena=[&](bool sealed=false){for(auto* g:{&h,&c,&o}){
        g->infectionWorldStop();g->setMapBounds(-60,60,-60,60);g->colliders={{{-60,-2,-60},{60,0,60}},{{-8,4,-27},{8,4.4f,-12}},{{-8,2.25f,-12.4f},{8,4,-12}},{{-8,0,-12.4f},{-1.2f,2.25f,-12}},{{1.2f,0,-12.4f},{8,2.25f,-12}},{{-8,0,-27},{-7.6f,4,-12}},{{7.6f,0,-27},{8,4,-12}}};
        if(sealed)g->colliders.push_back({{-1.2f,0,-12.4f},{1.2f,2.25f,-12}});
        g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->buildCollisionGrid();
    }};
    auto reset=[&](){
        auto& p=*h.pvpm.find(hid);p.team=INFECTION_INFECTED;p.infection.kind=p.infection.selected=INFECTION_STALKER;p.infection.stalker={};p.infection.nextStrike=0;p.health=120;p.alive=true;
        h.net.applyPvpTeam(hid,p.team);h.infectionStalkerControl={};h.infectionPreference=INFECTION_STALKER;
        h.pvpm.infection.first=-1;h.pvpm.infection.event=INFECTION_NO_EVENT;h.meleeTimer=h.infectionAttackAt=0;
        h.msUi.open=h.wpnMenuOpen=h.showScores=false;h.state=ST_PLAY;h.sprintLatch=h.crouchLatch=false;
        place(h,{});place(c,{3,0,-19});place(o,{5,0,-21});drain(80);
        for(auto& actor:h.pvpm.pl){actor.protectUntil=0;actor.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
    };
    auto aim=[&](Game& g,Vec3 target){const Vec3 d=target-g.player.pos-Vec3(0,INFECTION_STALKER_EYE,0);g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=clampf(std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z)),-1.52f,1.52f);};
    auto tap=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    auto step=[&](float dt){h.gameTime+=dt;h.pvpm.t+=dt;h.frameTime=dt;h.updatePlayer(dt);h.netPushLocal();h.infectionStalkerUpdate();};
    auto attach=[&](float dt){aim(h,{0,1.2f,-12.2f});tap(h);for(int i=0;i<int(2.5f/dt)&&h.pvpm.find(hid)->infection.stalker.phase==IS_APPROACH;++i)step(dt);};

    check("Stalker has 120 HP, 40 claws and 40 pounce",infectionClassDef(INFECTION_STALKER).health==120&&infectionClassDef(INFECTION_STALKER).damage==40&&INFECTION_STALKER_POUNCE==40);
    for(float dt:{1.f/120,1.f/60,1.f/30,.10f}){
        arena();reset();attach(dt);auto& s=h.pvpm.find(hid)->infection.stalker;
        check("one G enters a defended doorway and reaches its real ceiling",s.phase==IS_SURFACE&&h.player.pos.z< -12.8f&&h.player.pos.y>2.7f&&h.player.pos.y<2.9f);
        check("entry finishes with a collision-free compact body",!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.01f,.36f,1.13f,0));
        const Vec3 from=h.player.pos;const float yaw=h.player.yaw,pitch=h.player.pitch;h.keys[g_set.key[ACT_FORWARD]]=true;
        for(int i=0;i<int(.4f/dt);++i)step(dt);h.clearGameplayInput();
        check("ceiling crawl advances smoothly at varied frame rates",h.player.pos.z<from.z-2&&std::fabs(h.player.pos.y-from.y)<.05f&&s.phase==IS_SURFACE);
        check("surface movement preserves mouse yaw and pitch",h.player.yaw==yaw&&h.player.pitch==pitch);
        h.pressed[g_set.key[ACT_JUMP]]=true;h.infectionStalkerUpdate();h.clearGameplayInput();step(dt);
        check("Space releases immediately without a fall damage penalty",s.phase==IS_GROUND&&h.infectionNoFallDamage());
    }
    arena();reset();InfectionStalker route;
    check("Stalker cannot invoke another class's howl",!h.infectionFieldAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,'H'));
    check("blank sky rejects attachment",!h.infectionStalkerPlan(h.player.pos,{0,1,0},route));
    check("out of range ceiling rejects attachment",!h.infectionStalkerPlan({0,0,45},normalize(Vec3(0,3,-65)),route));
    arena(true);reset();check("sealed doorway cannot become a ceiling route",!h.infectionStalkerPlan(h.player.pos,normalize(Vec3(0,.4f,-12)),route)||!route.frame);
    check("full wall blocks the swept hull",!h.infectionStalkerClear({0,0,-10},{0,0,-15}));
    arena();reset();place(h,{6.8f,0,-18});aim(h,{7.6f,2.4f,-18});tap(h);
    for(int i=0;i<100&&h.pvpm.find(hid)->infection.stalker.phase==IS_APPROACH;++i)step(.02f);
    check("direct visible wall grip works",h.pvpm.find(hid)->infection.stalker.phase==IS_SURFACE);
    h.keys[g_set.key[ACT_FORWARD]]=true;for(int i=0;i<80;++i)step(.02f);h.clearGameplayInput();
    check("wall crawl transitions to ceiling without detaching",h.pvpm.find(hid)->infection.stalker.phase==IS_SURFACE&&h.pvpm.find(hid)->infection.stalker.normal.y<-.5f);

    // Run the real owner controller and host support validator on every solid
    // face. Keep the camera upright while input follows inside/outside corners.
    auto surfaces=[&](){for(auto* g:{&h,&c,&o}){
        g->infectionWorldStop();g->setMapBounds(-60,60,-60,60);g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();
        g->colliders={{{-60,-2,-60},{60,0,60}},{{-2,0,-8},{2,4,-4}}};g->buildCollisionGrid();
    }};
    auto grip=[&](Vec3 feet,Vec3 n){
        reset();place(h,feet);auto& s=h.pvpm.find(hid)->infection.stalker;
        s={};s.serial=s.request=1;s.life=h.pvpm.find(hid)->life;s.phase=IS_SURFACE;s.normal=n;s.at=h.pvpm.t;
        h.infectionStalkerControl={};
    };
    auto drive=[&](float seconds,float dt){
        bool clear=true;h.keys[g_set.key[ACT_FORWARD]]=true;
        for(float elapsed=0;elapsed<seconds-.00001f;elapsed+=dt){step(std::min(dt,seconds-elapsed));clear&=h.infectionStalkerClear(h.player.pos,h.player.pos);}
        h.clearGameplayInput();if(!clear||h.pvpm.find(hid)->infection.stalker.phase!=IS_SURFACE)
            logLine("[stalker-surface] at %.3f %.3f %.3f phase %d",h.player.pos.x,h.player.pos.y,h.player.pos.z,h.pvpm.find(hid)->infection.stalker.phase);
        return clear&&h.pvpm.find(hid)->infection.stalker.phase==IS_SURFACE;
    };
    for(float dt:{1.f/120,1.f/60,1.f/30,.10f}){
        surfaces();grip({0,.055f,0},{0,1,0});
        bool clear=drive(.85f,dt);
        check("floor running turns up a solid wall without detaching",clear&&h.player.pos.y>2&&h.pvpm.find(hid)->infection.stalker.normal.z>.9f);
        clear&=drive(.55f,dt);
        check("held forward wraps over a convex roof lip",clear&&h.player.pos.y>4&&h.pvpm.find(hid)->infection.stalker.normal.y>.9f);
        clear&=drive(.5f,dt);
        logLine("[stalker-surface] descent dt=%.4f pos=%.3f %.3f %.3f normal=%.2f %.2f %.2f",dt,h.player.pos.x,h.player.pos.y,h.player.pos.z,h.pvpm.find(hid)->infection.stalker.normal.x,h.pvpm.find(hid)->infection.stalker.normal.y,h.pvpm.find(hid)->infection.stalker.normal.z);
        check("held forward descends the opposite wall without reversing",clear&&h.player.pos.z< -8&&h.pvpm.find(hid)->infection.stalker.normal.z<-.9f);
        clear&=drive(.65f,dt);
        check("wall descent continues onto the floor at the same frame rate",clear&&h.player.pos.y<.1f&&h.player.pos.z< -9);
    }
    for(int side=0;side<4;++side){
        surfaces();const Vec3 n=side==0?Vec3(1,0,0):side==1?Vec3(-1,0,0):side==2?Vec3(0,0,1):Vec3(0,0,-1);
        const Vec3 contact=Vec3(0,1.5f,-6)+n*2.f;
        grip(infectionStalkerFeet(contact,n),n);h.player.yaw=std::atan2(n.x,n.z);
        check("all four wall orientations climb into a walkable roof",drive(.65f,.02f)&&h.pvpm.find(hid)->infection.stalker.normal.y>.9f);
    }
    for(int dir=0;dir<4;++dir){
        surfaces();for(auto* g:{&h,&c,&o}){g->colliders.resize(1);g->ramps.push_back({{0,0,0},{8,0,8},dir,4});g->buildCollisionGrid();}
        const Vec3 ascent=dir==0?Vec3(1,0,0):dir==1?Vec3(-1,0,0):dir==2?Vec3(0,0,1):Vec3(0,0,-1);
        grip(-ascent*6+Vec3(0,.055f,0),{0,1,0});h.player.yaw=std::atan2(-ascent.x,-ascent.z);
        check("surface running follows the real slope in every ramp orientation",drive(.85f,.02f)&&h.player.pos.y>1.5f&&h.player.pos.y<3.5f&&h.pvpm.find(hid)->infection.stalker.normal.y>.7f);
    }
    surfaces();reset();
    check("G can deliberately attach to the ground",h.infectionStalkerPlan({0,1,0},normalize(Vec3(0,-1,-1)),route)&&route.normal.y>.9f);
    for(auto* g:{&h,&c,&o}){g->colliders[1].flags=CF_NO_BULLET|CF_NO_VISION;g->buildCollisionGrid();}
    check("player-solid glass remains grippable even when bullets pass through",h.infectionStalkerPlan({0,0,0},normalize(Vec3(0,1,-4)),route)&&route.normal.z>.9f);
    for(auto* g:{&h,&c,&o}){g->colliders[1].flags=CF_NO_PLAYER;g->buildCollisionGrid();}
    check("non-solid decoration cannot support an attachment",!h.infectionStalkerPlan({0,0,0},normalize(Vec3(0,1,-4)),route));
    surfaces();grip(infectionStalkerFeet({0,2,-4},{0,0,1}),{0,0,1});
    for(auto* g:{&h,&c,&o}){g->colliders.resize(1);g->buildCollisionGrid();}step(.02f);
    check("destroying a supporting wall drops the Stalker instead of leaving a floating grip",h.pvpm.find(hid)->infection.stalker.phase==IS_GROUND);
    surfaces();grip({0,.055f,0},{0,1,0});
    const float surfaceYaw=h.player.yaw,surfacePitch=h.player.pitch;drive(.6f,.02f);
    check("surface corner traversal never forces camera yaw or pitch",h.player.yaw==surfaceYaw&&h.player.pitch==surfacePitch);
    h.player.yaw+=PI*.5f;const Vec3 beforeSteer=h.player.pos;drive(.2f,.02f);
    check("mouse yaw steers the surface tangent without detaching",std::fabs(h.player.pos.x-beforeSteer.x)>1.f);

    arena();reset();place(c,{0,0,-17});place(o,{5,0,-22});drain(150);
    auto setAttached=[&](Game& g,int id,Vec3 pos){place(g,pos);auto& s=h.pvpm.find(id)->infection.stalker;s={};s.request=s.serial=1;s.life=h.pvpm.find(id)->life;s.phase=IS_SURFACE;s.normal={0,-1,0};s.at=h.pvpm.t;s.from=pos;h.infectionBroadcastState();};
    // A falling attack must still respect cover and deliberate misses.
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-2,2.f,-19},{2,2.12f,-15}});g->buildCollisionGrid();}
    setAttached(h,hid,{0,2.805f,-17});h.infectionStalkerControl={};aim(h,c.player.pos+Vec3(0,1,0));h.infectionStalkerInput('P');
    bool recovered=false;for(int i=0;i<65;++i){step(.02f);recovered|=h.pvpm.find(hid)->infection.stalker.phase==IS_RECOVERY;}
    check("solid overhead cover blocks pounce damage",h.pvpm.find(cid)->health==100&&!h.pvpm.find(hid)->infection.stalker.hit);
    check("a blocked pounce enters vulnerable recovery",recovered);
    auto& recovering=h.pvpm.find(hid)->infection.stalker;recovering.phase=IS_RECOVERY;recovering.until=h.pvpm.t+.5f;
    h.infectionStalkerInput('D');
    check("Space cannot cancel vulnerable miss recovery",recovering.phase==IS_RECOVERY&&recovering.until>h.pvpm.t);
    auto& missed=h.pvpm.find(hid)->infection.stalker;missed.phase=IS_SURFACE;
    check("misses cannot bypass the seven second cooldown",!h.infectionStalkerAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,missed.request+1,'P',0,-1500)&&missed.result==IS_RECHARGING);
    for(auto* g:{&h,&c,&o}){g->colliders.pop_back();g->buildCollisionGrid();}
    setAttached(h,hid,{0,2.805f,-17});h.infectionStalkerControl={};h.pvpm.find(hid)->protectUntil=h.pvpm.t+1;
    check("spawn protection does not permit an offensive pounce",!h.infectionStalkerAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,2,'P',0,-1500));h.pvpm.find(hid)->protectUntil=0;
    AABB hangingBody,hangingHead;infectionStalkerBoxes(h.player.pos,0,{0,-1,0},hangingBody,hangingHead);
    const Vec3 shotOrigin=h.player.pos+Vec3(3,-1.5f,0),shotTarget=hangingHead.center();
    check("a human ray can hit the actual ceiling body",h.rayPlayer(shotOrigin,normalize(shotTarget-shotOrigin),10).hit);
    setAttached(h,hid,{0,2.805f,-17});h.infectionStalkerControl={};aim(h,c.player.pos+Vec3(0,1,0));
    h.mousePressed[0]=true;h.infectionStalkerAttackInput();h.mousePressed[0]=false;
    check("left click starts an explicit warned pounce",h.pvpm.find(hid)->infection.stalker.phase==IS_WINDUP);
    const int request=h.pvpm.find(hid)->infection.stalker.request;
    check("duplicate and stale-life pounce packets are rejected",!h.infectionStalkerAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,request,'P',0,-1500)&&!h.infectionStalkerAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life+1,request+1,'P',0,-1500));
    check("client cannot claim raw pounce damage",!h.pvpDamage(hid,cid,65,false,h.player.pos,INFECTION_POUNCE_WEAPON));
    for(int i=0;i<10;++i)step(.02f);
    check("inhaling warning does not damage or launch early",h.pvpm.find(cid)->health==100&&h.pvpm.find(hid)->infection.stalker.phase==IS_WINDUP);
    for(int i=0;i<35;++i)step(.02f);drain(350);
    check("actual airborne pounce hits a human once for 40",h.pvpm.find(cid)->health==60);
    check("host victim and observer receive the same health",c.player.health==60&&o.pvpm.find(cid)->health==60);
    const Vec3 separated=h.player.pos-c.player.pos;
    check("a downward pounce recovers beside the human rather than inside their body",separated.x*separated.x+separated.z*separated.z>.6f*.6f);
    check("pounce has a seven second recharge",h.pvpm.find(hid)->infection.stalker.ready>h.pvpm.t+5);
    h.infectionStalkerContact(*h.pvpm.find(hid),c.player.pos);check("repeated collision cannot duplicate damage",h.pvpm.find(cid)->health==60);
    place(h,{0,0,-15.7f});h.pvpm.find(hid)->infection.stalker.phase=IS_GROUND;aim(h,c.player.pos+Vec3(0,.8f,0));h.pvpm.find(cid)->health=40;h.pvpSyncVitals(cid);h.netPushLocal();drain(100);h.melee();advance(.65f);
    check("animated 40 damage ground claw finishes the victim and converts them",h.pvpm.find(cid)->team==INFECTION_INFECTED&&!h.pvpm.find(cid)->alive);
    advance(2.3f);check("converted victim respawns through existing rules",h.pvpm.find(cid)->alive);

    // Separate remote owner, host victim and observer, using the real input,
    // snapshots, pose packets, movement and authoritative health path.
    c.infectionPreference=INFECTION_STALKER;h.infectionPreference=INFECTION_RUNNER;
    h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={hid,oid};advance(10.5f);arena();h.pvpm.infection.first=-1;
    auto& ch=*h.pvpm.find(cid);auto& hh=*h.pvpm.find(hid);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
    ch.health=120;hh.health=100;h.pvpSyncVitals(hid);h.pvpSyncVitals(cid);h.infectionBroadcastState();drain(250);
    place(h,{0,0,-17});place(c,{});place(o,{5,0,-22});drain(150);c.infectionStalkerControl={};aim(c,{0,1.2f,-12.2f});
    c.infectionStalkerUpdate();tap(c);c.pressed[g_set.key[ACT_JUMP]]=true;c.infectionStalkerUpdate();c.clearGameplayInput();drain(300);
    check("Space cancels a remote G still waiting for its host acknowledgement",ch.infection.stalker.phase==IS_GROUND&&ch.infection.stalker.request==2);
    tap(c);advance(1.7f);
    check("remote G traverses the doorway and attaches on the host",ch.infection.stalker.phase==IS_SURFACE&&c.player.pos.y>2.7f&&c.player.pos.z< -12.8f);
    check("observer receives remote surface and normal",o.pvpm.find(cid)->infection.stalker.phase==IS_SURFACE&&o.pvpm.find(cid)->infection.stalker.normal.y<-.5f);
    c.keys[g_set.key[ACT_FORWARD]]=true;advance(.35f);c.clearGameplayInput();
    place(h,{c.player.pos.x,0,c.player.pos.z});drain(180);aim(c,h.player.pos+Vec3(0,1,0));c.mousePressed[0]=true;c.infectionStalkerAttackInput();c.mousePressed[0]=false;advance(.85f);
    check("remote pounce damages host victim for exactly 40",hh.health==60&&h.player.health==60);
    check("remote owner and observer see host-confirmed damage",c.pvpm.find(hid)->health==60&&o.pvpm.find(hid)->health==60);

    // Exercise new surface directions through actual owner packets, including
    // a stale normal at a corner and unreliable pose delivery.
    surfaces();place(c,{0,.055f,0});place(h,{15,0,-18});place(o,{16,0,-18});
    h.infectionStalkerEnd(ch);h.infectionBroadcastState();drain(250);c.infectionStalkerControl={};
    aim(c,{0,0,-.1f});tap(c);advance(.45f);c.player.yaw=0;
    check("remote G attaches to an upward-facing floor on all peers",ch.infection.stalker.phase==IS_SURFACE&&c.pvpm.find(cid)->infection.stalker.normal.y>.9f&&o.pvpm.find(cid)->infection.stalker.normal.y>.9f);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,851+g->net.myId());
    c.keys[g_set.key[ACT_FORWARD]]=true;advance(1.35f);c.clearGameplayInput();drain(300);
    logLine("[stalker-surface] remote roof pos=%.3f %.3f %.3f host phase=%d normal=%.2f %.2f %.2f owner phase=%d",c.player.pos.x,c.player.pos.y,c.player.pos.z,ch.infection.stalker.phase,ch.infection.stalker.normal.x,ch.infection.stalker.normal.y,ch.infection.stalker.normal.z,c.pvpm.find(cid)->infection.stalker.phase);
    check("remote owner climbs a wall and crosses its outer roof edge with packet loss",ch.infection.stalker.phase==IS_SURFACE&&c.player.pos.y>4&&c.player.pos.z< -4.2f&&ch.infection.stalker.normal.y>.9f);
    check("host and observer agree on the moving rooftop body",length(ch.pos-c.player.pos)<.2f&&length(o.pvpm.find(cid)->pos-c.player.pos)<.25f&&o.pvpm.find(cid)->infection.stalker.normal.y>.9f);
    c.keys[g_set.key[ACT_FORWARD]]=true;advance(1.3f);c.clearGameplayInput();
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);drain(350);
    check("remote roof descent returns to the floor without a host-forced drop",ch.infection.stalker.phase==IS_SURFACE&&c.player.pos.y<.1f&&c.player.pos.z< -9&&length(ch.pos-c.player.pos)<.2f);
    arena();place(c,{5,0,-20});h.infectionStalkerEnd(ch);h.infectionBroadcastState();drain(150);

    // Host-owned camping classification stops on relocation and never marks
    // zombies, dead players or a previous life.
    place(h,{1,0,-18});drain(150);advance(5.3f);
    check("five seconds in one small area creates a heartbeat candidate",hh.infection.camping);
    place(h,{4,0,-18});advance(.12f);check("moving out of the area clears the passive sense",!hh.infection.camping);
    check("infected never create human heartbeat targets",!ch.infection.camping);
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("Stalker state round-trips through the actual snapshot codec",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    for(auto& p:snapshot.pl)if(p.id==cid){p.infection.stalker.request=99;p.infection.stalker.phase=IS_APPROACH;p.infection.stalker.serial=1;p.infection.stalker.life=p.life;p.infection.stalker.count=1;p.infection.stalker.normal={0,0,0};}
    check("malformed surface normals are rejected",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    h.infectionChooseClass(cid,h.pvpm.epoch,ch.life,INFECTION_RUNNER);check("class change cancels movement without consuming a death",ch.infection.stalker.phase==IS_GROUND&&ch.infection.redeploy);

    // Rematch and impaired transport: actions, damage and conversion remain
    // authoritative despite dropped and duplicated datagrams.
    c.infectionPreference=INFECTION_STALKER;h.infectionPreference=INFECTION_RUNNER;
    h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={hid,oid};advance(10.5f);arena();h.pvpm.infection.first=-1;
    place(c,{});place(h,{0,0,-17});place(o,{5,0,-22});drain(180);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o}){g->spawnShield=0;g->net.setTestImpairment(.12f,.20f,731+g->net.myId());}
    aim(c,{0,1.2f,-12.2f});tap(c);advance(3.5f);drain(500);
    check("remote ceiling entry survives 12 percent loss and 20 percent duplication",h.pvpm.find(cid)->infection.stalker.phase==IS_SURFACE&&c.player.pos.y>2.7f);
    const auto action=h.pvpm.find(cid)->infection.stalker;
    c.net.sendModeInput("MI ISC "+std::to_string(h.pvpm.epoch)+" "+std::to_string(h.pvpm.find(cid)->life)+" "+std::to_string(action.request)+" G 0 0");drain(250);
    check("duplicated reliable G cannot relaunch the same entry",h.pvpm.find(cid)->infection.stalker.serial==action.serial);
    h.curWeapon=h.infectionGuns[0]=W_M4;h.weapons[W_M4].mag=30;h.weapons[W_M4].cooldown=0;h.weapons[W_M4].reloading=false;
    const Vec3 bullet=c.player.pos+Vec3(0,.6f,0)-h.cameraPos();h.player.yaw=std::atan2(-bullet.x,-bullet.z);h.player.pitch=std::atan2(bullet.y,std::sqrt(bullet.x*bullet.x+bullet.z*bullet.z));
    const float beforeBullet=h.pvpm.find(cid)->health;h.tryFire();drain(500);
    check("actual human rifle ray damages a ceiling-crawling remote player",h.pvpm.find(cid)->health<beforeBullet&&h.pvpm.find(cid)->health>0);
    check("rifle damage agrees on owner and observer",std::fabs(c.player.health-h.pvpm.find(cid)->health)<.1f&&std::fabs(o.pvpm.find(cid)->health-h.pvpm.find(cid)->health)<.1f);
    h.pvpm.find(hid)->health=60;h.pvpSyncVitals(hid);place(h,{c.player.pos.x,0,c.player.pos.z});drain(300);aim(c,h.player.pos+Vec3(0,1,0));
    c.mousePressed[0]=true;c.infectionStalkerAttackInput();c.mousePressed[0]=false;advance(1.5f);drain(500);
    check("a lethal remote pounce converts the host through normal death rules",h.pvpm.find(hid)->team==INFECTION_INFECTED&&h.pvpm.find(hid)->deaths==1);
    check("packet duplication cannot award extra pounce kills",h.pvpm.find(cid)->kills==1&&h.pvpm.find(cid)->infection.infections==1);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);advance(2.5f);
    check("pounce victim respawns and all peers retain the conversion",h.pvpm.find(hid)->alive&&c.pvpm.find(hid)->team==INFECTION_INFECTED&&o.pvpm.find(hid)->team==INFECTION_INFECTED);
    auto full=h.pvpm.snapshot();full.pl.clear();full.infection.playersAtStart=8;full.infection.first=full.infection.last=-1;
    for(int i=1;i<=8;++i){PvpSnapshot::Pl p;p.id=i;p.team=1;p.alive=p.connected=true;p.life=1;p.infection.kind=p.infection.selected=INFECTION_STALKER;
        auto& st=p.infection.stalker;st.request=st.serial=st.life=1;st.phase=IS_APPROACH;st.count=4;st.frame=true;st.at=full.t;st.until=full.t+4;st.normal={0,-1,0};st.from={0,0,0};st.route={Vec3(0,.12f,-11),Vec3(0,.12f,-13),Vec3(0,.12f,-14),Vec3(0,2.8f,-14)};full.pl.push_back(p);}
    const auto fullWire=pvpEncodeState(full);check("eight active routes fit and decode within the existing snapshot budget",fullWire.size()<=7200&&pvpDecodeState(fullWire.c_str(),decoded));
    logLine("[stalker] eight-player snapshot bytes=%d",int(fullWire.size()));
    auto& disconnect=*h.pvpm.find(cid);disconnect.infection.stalker.phase=IS_SURFACE;disconnect.connected=false;h.infectionStalkerUpdate();
    check("disconnect cancels surface movement",disconnect.infection.stalker.phase==IS_GROUND);disconnect.connected=true;

    // Actual authored geometry, normals and animation, not a marker or sprite.
    Enemy e;e.creature=XC_HUNTER;e.stalkerForm=true;e.alive=true;e.seed=13;
    std::vector<Vertex> idle,moving,attack;std::vector<uint32_t> indices;
    check("new full 3D body imports",extractionSampleImported(e,1,idle,&indices)&&idle.size()>4000&&indices.size()>20000);
    e.animReach=1;e.animSpd=1;e.walkPhase=PI*.3f;extractionSampleImported(e,1,moving);
    float motion=0;if(moving.size()==idle.size())for(size_t i=0;i<idle.size();++i)motion=std::max(motion,length(moving[i].pos-idle[i].pos));
    check("authored crawl moves the continuous skinned mesh",motion>.1f&&motion<1);
    e.stalkerPhase=IS_POUNCE;e.stalkerAge=.55f;extractionSampleImported(e,1,attack);
    check("separate pounce clip evaluates",attack.size()==idle.size()&&!attack.empty());
    bool normals=true;for(const auto& v:attack)normals&=std::isfinite(v.pos.x)&&std::fabs(length(v.normal)-1)<.02f;
    check("all sampled pounce vertices and normals are valid",normals);
    e.stalkerPhase=IS_RECOVERY;e.stalkerAge=.3f;std::vector<Vertex> recovery;extractionSampleImported(e,1,recovery);
    float recoverMotion=0;for(size_t i=0;i<std::min(attack.size(),recovery.size());++i)recoverMotion=std::max(recoverMotion,length(attack[i].pos-recovery[i].pos));
    check("landing uses a distinct authored recovery clip",recovery.size()==attack.size()&&recoverMotion>.03f);
    AABB body,head;infectionStalkerBoxes({0,2.805f,0},0,{0,-1,0},body,head);
    check("ceiling hitboxes move with the inverted body, never stay on the floor",body.mn.y>2.7f&&head.mn.y>2.7f&&body.mx.y<4.1f&&head.mx.y<4.1f);
    h.audio.initOffline(false,false);
    for(auto sound:{SND_STALKER_INHALE,SND_STALKER_SCRATCH,SND_STALKER_HEART}){
        check("original warning Foley loads as a real audio sample",h.audio.isSampled(sound)&&!h.audio.variationData(sound,0).empty());
        h.audio.resetVoices();h.audio.play(sound,.8f);std::vector<short> pcm(44100*2);h.audio.renderOffline(pcm.data(),44100);int peak=0;for(short x:pcm)peak=std::max(peak,std::abs(int(x)));
        check("warning audio renders audibly without clipping",peak>100&&peak<32760);
    }

    const auto* elm=mapDefByKey("nuketown");h.mapIndex=elm->id;h.buildLevel();int panes=0,accepted=0,arrivals=0;
    for(const auto& box:h.colliders)if(box.mat==MAT_WHITE&&box.flags==CFP_GLASS_SHOOT){
        ++panes;const Vec3 mid=box.center(),size=box.size();Vec3 n;
        if(size.x<size.z)n.x=std::fabs(mid.x)>15?(mid.x>0?1.f:-1.f):(mid.x>0?-1.f:1.f);else n.z=mid.z>0?1.f:-1.f;
        Vec3 outside;
        for(float distance:{2.f,3.f,4.f,5.f}){outside=mid+n*distance;outside.y=h.groundHeightAt(outside.x,outside.z,.36f,0,.03f);
            if(!h.circleBlocked(outside.x,outside.z,outside.y+.02f,.36f,INFECTION_STALKER_HEIGHT-.03f,0))break;}

        const bool ok=h.infectionStalkerPlan(outside,normalize(mid-outside-Vec3(0,INFECTION_STALKER_EYE,0)),route)&&route.frame;
        if(ok){
            auto& local=*h.pvpm.find(hid);local.team=INFECTION_INFECTED;local.infection.kind=local.infection.selected=INFECTION_STALKER;local.infection.stalker={};local.alive=true;local.health=120;local.protectUntil=0;
            h.net.applyPvpTeam(hid,1);h.infectionPreference=INFECTION_STALKER;h.infectionStalkerControl={};h.meleeTimer=0;place(h,outside);h.player.eye=INFECTION_STALKER_EYE;aim(h,mid);tap(h);
            for(int i=0;i<240&&local.infection.stalker.phase==IS_APPROACH;++i)step(1.f/60);
            const bool arrived=local.infection.stalker.phase==IS_SURFACE&&length(h.player.pos-route.route[route.count-1])<.10f;arrivals+=arrived;
            if(!arrived)logLine("[stalker-debug] Elm movement failed %.2f %.2f %.2f phase=%d",mid.x,mid.y,mid.z,local.infection.stalker.phase);
        }
        accepted+=ok;if(!ok){logLine("[stalker] Elm rejected window %.2f %.2f %.2f",mid.x,mid.y,mid.z);
            InfectionGrapple f;const bool found=h.infectionFrameRoute(outside+Vec3(0,INFECTION_STALKER_EYE,0),normalize(mid-outside-Vec3(0,INFECTION_STALKER_EYE,0)),f);
            logLine("[stalker-debug] frame=%d feet %.2f %.2f %.2f entry %.2f %.2f %.2f exit %.2f %.2f %.2f",found,outside.x,outside.y,outside.z,f.entry.x,f.entry.y,f.entry.z,f.exit.x,f.exit.y,f.exit.z);
            if(found){
                logLine("[stalker-debug] start blocked=%d highfloor=%.2f",h.circleBlocked(outside.x,outside.z,outside.y,.36f,1.15f,0),h.groundHeightAt(outside.x,outside.z,.36f,2,.03f));
                for(float setback:{0.f,.5f,1.f,1.75f,2.5f,4.f}){Vec3 via=outside+f.normal*setback;via.y=f.entry.y;logLine("[stalker-debug] setback=%.2f up=%d entry=%d",setback,h.infectionStalkerClear(outside,via),h.infectionStalkerClear(via,f.entry,h.infectionGrappleWindowPane(f)));}
                const int pane=h.infectionGrappleWindowPane(f);logLine("[stalker-debug] approach=%d crossing=%d pane=%d",h.infectionStalkerClear(outside,f.entry,pane),h.infectionStalkerClear(f.entry,f.exit,pane),pane);
                for(float depth:{.2f,.7f,1.3f,2.f}){Vec3 inside=f.exit-f.normal*depth,n;float roof=0;const bool ceil=h.rayBallistic(inside+Vec3(0,INFECTION_STALKER_HEIGHT+.04f,0),{0,1,0},10,roof,n);
                    const Vec3 top=inside+Vec3(0,roof-.005f,0);logLine("[stalker-debug] depth %.1f ceil=%d ny=%.2f roof=%.2f approach=%d climb=%d",depth,ceil,n.y,roof,h.infectionStalkerClear(f.exit,inside),h.infectionStalkerClear(inside,top));}
            }}
    }
    logLine("[stalker] actual Elm Court ceiling routes %d/%d",accepted,panes);
    check("outside attachment finds ceilings through every Elm Court glass opening",panes==20&&accepted==20);
    check("actual G movement reaches all twenty real Elm ceilings",arrivals==20);
    for(const char* key:{"frostlight_infected"}){
        const auto* level=mapDefByKey(key);h.mapIndex=level->id;h.buildLevel();int moved=0,scans=0;
        for(const auto& box:h.colliders){
            const Vec3 size=box.size();const int axis=size.x<size.z?0:2;const float depth=(&size.x)[axis],width=axis==0?size.z:size.x;
            if(depth<.06f||depth>2.5f||width<.85f||box.mn.y<1.5f||box.flags&CF_NO_PLAYER)continue;
            for(float sign:{-1.f,1.f}){
                Vec3 n;(&n.x)[axis]=sign;Vec3 target=box.center();target.y=box.mn.y-.7f;Vec3 outside=target+n*(depth*.5f+2);outside.y-=INFECTION_STALKER_EYE;
                if(h.circleBlocked(outside.x,outside.z,outside.y,.36f,INFECTION_STALKER_HEIGHT,0))continue;
                ++scans;if(!h.infectionStalkerPlan(outside,normalize(target-outside-Vec3(0,INFECTION_STALKER_EYE,0)),route)||!route.frame)continue;
                auto& local=*h.pvpm.find(hid);local.team=1;local.infection.kind=local.infection.selected=INFECTION_STALKER;local.infection.stalker={};local.alive=true;local.health=120;local.protectUntil=0;
                h.infectionStalkerControl={};h.infectionPreference=INFECTION_STALKER;h.meleeTimer=0;place(h,outside);aim(h,target);tap(h);
                for(int i=0;i<300&&local.infection.stalker.phase==IS_APPROACH;++i)step(1.f/60);
                moved+=local.infection.stalker.phase==IS_SURFACE;
                if(moved>=2)break;
            }
            if(moved>=2||scans>=250)break;
        }
        logLine("[stalker] real %s ceiling arrivals=%d probes=%d",key,moved,scans);
        check("castle, snowy village and train support actual outside-to-ceiling movement",moved>=2);
    }
    cleanup();logLine("[stalker] summary %d passed %d failed",pass,fail);return fail;
}
