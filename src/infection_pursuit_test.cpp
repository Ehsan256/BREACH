#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"

int runInfectionPursuitTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[pursuit] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    g_set.sprintToggle=g_set.crouchToggle=false;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,map->id,"PURSUIT_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","PURSUIT_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","PURSUIT_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three independent peers handshake",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto tick=[&](float dt=.02f){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i)tick();drain(100);};
    h.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={cid,oid};advance(10.5f);
    auto place=[&](Game& g,Vec3 at){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.player.stamina=1;g.netPushLocal();};
    auto arena=[&](bool frame=false,float z=-12.f,float sill=0.f){for(auto* g:{&h,&c,&o}){
        g->infectionWorldStop();g->setMapBounds(-110,110,-110,110);g->colliders={{{-110,-2,-110},{110,0,110}}};g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();
        if(frame){g->colliders.push_back({{-4,sill+1.65f,z-.4f},{4,15,z}});g->colliders.push_back({{-4,0,z-.4f},{-1.2f,sill+1.65f,z}});g->colliders.push_back({{1.2f,0,z-.4f},{4,sill+1.65f,z}});if(sill>0)g->colliders.push_back({{-4,0,z-.4f},{4,sill,z}});}
        else {g->colliders.push_back({{-6,0,-30.4f},{6,60,-30}});g->colliders.push_back({{25,0,-15},{25.4f,60,15}});}
        g->buildCollisionGrid();
    }};
    auto reset=[&](){
        h.infectionGrappleEnd(*h.pvpm.find(hid),false);place(h,{});place(c,{10,0,5});place(o,{12,0,5});drain(80);
        h.pvpm.infection.first=-1;h.pvpm.infection.event=INFECTION_NO_EVENT;
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
        auto& p=*h.pvpm.find(hid);p.infection.grapple={};p.infection.ambushUntil=0;p.infection.nextStrike=0;
        h.infectionFrameControl={};h.infectionGrapplePredict=0;h.infectionGrappleApplied=h.infectionGrappleReleased=0;h.infectionGrappleEpoch=h.pvpm.epoch;
        h.meleeTimer=h.infectionAttackAt=0;h.sprintLatch=h.crouchLatch=false;h.msUi.open=h.wpnMenuOpen=h.showScores=false;h.state=ST_PLAY;
    };
    auto aim=[&](Game& g,Vec3 at){const Vec3 d=at-g.player.pos-Vec3(0,1.5f,0);g.player.yaw=std::atan2(-d.x,-d.z);g.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));};
    auto tap=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    auto step=[&](float dt){h.gameTime+=dt;h.pvpm.t+=dt;h.frameTime=dt;h.updatePlayer(dt);h.meleeTimer=std::max(0.f,h.meleeTimer-dt);h.netPushLocal();h.infectionGrappleUpdate();};
    auto clock=[&](float dt){h.gameTime+=dt;h.pvpm.t+=dt;h.meleeTimer=std::max(0.f,h.meleeTimer-dt);h.infectionFrameUpdate();};

    // 1. Complete actual routes with real movement input at varied frame times.
    for(float dt:{1.f/120,1.f/60,.033f,.1f})for(bool sprint:{false,true}){
        arena(true,-18);reset();aim(h,{0,.8f,-18.2f});tap(h);clock(.08f);tap(h);
        check("double-tap starts the arrival movement case",h.infectionGrappleActive(hid));
        h.keys[g_set.key[ACT_FORWARD]]=true;h.keys[g_set.key[ACT_SPRINT]]=sprint;
        float elapsed=0;while(h.infectionGrappleActive(hid)&&elapsed<2){step(dt);elapsed+=dt;}
        const float speed=length(Vec3(h.player.vel.x,0,h.player.vel.z));
        check("frame exit carries intended running speed without a launch boost",!h.infectionGrappleActive(hid)&&h.player.pos.z< -18.8f&&speed>(sprint?7.5f:5.f)&&speed<(sprint?8.6f:5.8f));
        const float yaw=h.player.yaw,pitch=h.player.pitch,at=h.player.pos.z;step(.02f);
        check("next movement frame continues forward with steady camera aim",h.player.pos.z<at-.07f&&h.player.yaw==yaw&&h.player.pitch==pitch&&!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.02f,.35f,h.player.crouched?1.23f:1.78f,0));
    }
    arena(true,-18);reset();aim(h,{0,.8f,-18.2f});tap(h);clock(.08f);tap(h);
    for(int i=0;i<120&&h.infectionGrappleActive(hid);++i)step(.02f);
    check("no movement input retains controlled braking",length(h.player.vel)<=2.501f);
    arena();reset();aim(h,{0,8,-30});tap(h);h.keys[g_set.key[ACT_RIGHT]]=true;
    for(int i=0;i<160&&h.infectionGrappleActive(hid);++i)step(.02f);
    check("ordinary world grapple exits in the held strafe direction",h.player.vel.x>5&&std::fabs(h.player.vel.z)<.1f&&!h.infectionGrappleActive(hid));
    arena();reset();h.colliders[1].mx.y=4;h.colliders[1].mn.z=-34;h.buildCollisionGrid();aim(h,{0,3,-30});tap(h);
    check("low roof creates a ledge route",h.pvpm.find(hid)->infection.grapple.ledge);
    h.keys[g_set.key[ACT_FORWARD]]=true;
    for(int i=0;i<180&&h.infectionGrappleActive(hid);++i)step(.02f);
    check("roof crest also preserves running momentum",!h.infectionGrappleActive(hid)&&h.player.pos.y>=4&&h.player.vel.z< -5);
    // Arrival must respect low ceilings and deliberately held crouch.
    reset();h.player.pos={0,0,-5};h.colliders.push_back({{-2,1.4f,-7},{2,2,-3}});h.buildCollisionGrid();h.player.vel={0,-2,-190};h.infectionGrappleArrive({0,0,-1});
    check("low headroom retains crouch and its legal speed",h.player.crouched&&h.player.vel.z< -2.5f&&h.player.vel.z> -3&&h.player.vel.y==-2);
    arena();reset();h.keys[g_set.key[ACT_CROUCH]]=true;h.infectionGrappleArrive({0,0,-1});
    check("held crouch is honored on arrival",h.player.crouched&&h.player.vel.z> -3);
    h.clearGameplayInput();h.infectionGrappleArrive({0,0,-.5f});
    check("analog half input produces half running speed",h.player.vel.z< -2.5f&&h.player.vel.z> -2.9f);

    // 2. G buffers once, uses current aim, and dies with its input context.
    arena();reset();aim(h,{0,8,-30});h.pvpm.find(hid)->infection.grapple.ready=h.pvpm.t+.18f;tap(h);
    const float queued=h.infectionFrameControl.queuedUntil;
    check("G during the last 200 ms queues without firing early",queued>h.gameTime&&h.pvpm.find(hid)->infection.grapple.serial==0);
    clock(.06f);tap(h);check("repeated G does not extend or multiply the queued press",h.infectionFrameControl.queuedUntil==queued);
    aim(h,{25,8,0});clock(.13f);
    check("buffer releases once toward current aim when recharge ends",h.infectionGrappleActive(hid)&&h.pvpm.find(hid)->infection.grapple.serial==1&&h.pvpm.find(hid)->infection.grapple.anchor.x>24&&h.infectionFrameControl.queuedUntil==0);
    clock(.3f);check("consumed buffer cannot launch a second rope",h.pvpm.find(hid)->infection.grapple.serial==1);
    reset();aim(h,{0,8,-30});h.pvpm.find(hid)->infection.grapple.ready=h.pvpm.t+.201f;tap(h);clock(.22f);
    check("presses earlier than the buffer window do not auto-fire later",h.pvpm.find(hid)->infection.grapple.serial==0&&h.infectionFrameControl.queuedUntil==0);
    reset();aim(h,{0,8,-30});h.meleeTimer=.18f;tap(h);clock(.17f);
    check("claw recovery queues G without interrupting the claw",h.infectionFrameControl.queuedUntil>0&&h.pvpm.find(hid)->infection.grapple.serial==0);
    clock(.02f);check("G fires immediately after claw recovery",h.pvpm.find(hid)->infection.grapple.serial==1);
    reset();aim(h,{0,8,-30});h.meleeTimer=.18f;h.pvpm.find(hid)->infection.grapple.ready=h.pvpm.t+.12f;tap(h);clock(.13f);
    check("queue waits for both recharge and claw recovery",h.pvpm.find(hid)->infection.grapple.serial==0);
    clock(.06f);check("combined recovery consumes one action",h.pvpm.find(hid)->infection.grapple.serial==1);
    for(int cancel=0;cancel<8;++cancel){
        reset();aim(h,{0,8,-30});h.meleeTimer=.15f;tap(h);
        auto& p=*h.pvpm.find(hid);const int life=p.life,epoch=h.pvpm.epoch,kind=p.infection.kind;
        if(cancel==0)h.msUi.open=true;if(cancel==1)h.wpnMenuOpen=true;if(cancel==2)h.showScores=true;
        if(cancel==3)p.alive=false;if(cancel==4)++p.life;if(cancel==5)++h.pvpm.epoch;
        if(cancel==6)p.infection.kind=INFECTION_RUNNER;if(cancel==7)h.pressed[g_set.key[ACT_JUMP]]=true;
        h.infectionFrameUpdate();
        check("UI, death, life, epoch, class and Space changes cancel buffered input",h.infectionFrameControl.queuedUntil==0&&p.infection.grapple.serial==0);
        p.alive=true;p.life=life;h.pvpm.epoch=epoch;p.infection.kind=kind;h.clearGameplayInput();
    }
    arena(true,-18);reset();aim(h,{0,.8f,-18.2f});h.meleeTimer=.18f;tap(h);clock(.05f);tap(h);
    check("early double-tap buffers the frame gesture",h.infectionFrameControl.queuedFrame&&h.infectionFrameControl.queuedUntil>0&&h.pvpm.find(hid)->infection.grapple.serial==0);
    clock(.14f);check("queued frame stays a frame breach after recovery",h.infectionGrappleActive(hid)&&h.pvpm.find(hid)->infection.grapple.frame);

    // 3. A brief edge slip retains the marked frame, never its cover exemption.
    arena(true,-30);reset();aim(h,{0,.8f,-30.2f});h.infectionFrameUpdate();
    const Vec3 locked=h.infectionFrameControl.lockPoint;
    check("real opening acquires the frame marker",h.infectionFrameControl.locked);
    aim(h,{2,.8f,-30.2f});clock(.05f);
    check("small aim slip retains the selected frame",h.infectionFrameControl.locked&&length2(h.infectionFrameControl.lockPoint-locked)<.001f);
    clock(.11f);check("unrefreshed frame lock expires after 150 ms",!h.infectionFrameControl.locked);
    reset();aim(h,{0,.8f,-30.2f});tap(h);clock(.04f);aim(h,{2,.8f,-30.2f});tap(h);
    check("double-tap uses the retained frame while mouse aim remains untouched",h.infectionGrappleActive(hid)&&h.pvpm.find(hid)->infection.grapple.frame&&std::fabs(h.player.yaw)>.05f);
    reset();aim(h,{0,.8f,-30.2f});h.infectionFrameUpdate();h.player.yaw+=.35f;clock(.01f);
    check("deliberate turn clears the old lock immediately",!h.infectionFrameControl.locked);
    for(int block=0;block<3;++block){
        arena(true,-30);reset();aim(h,{0,.8f,-30.2f});tap(h);aim(h,{2,.8f,-30.2f});
        if(block==0)h.colliders.push_back({{-4,0,-15},{4,8,-14.9f}});
        if(block==1)h.colliders.push_back({{-1.2f,0,-30.4f},{1.2f,2,-30}});
        if(block==2)h.colliders.push_back({{-2,0,-32},{2,5,-30.5f}});
        h.buildCollisionGrid();clock(.02f);tap(h);
        check("new cover, sealed frames and blocked landings invalidate retention",!h.infectionFrameControl.locked&&!h.infectionGrappleActive(hid));
    }
    arena(true,-30);reset();aim(h,{0,.8f,-30.2f});h.infectionFrameUpdate();h.player.pos.z=55;clock(.01f);
    check("retention cannot extend the eighty-metre range",!h.infectionFrameControl.locked);

    // 5. Earn an ambush through real travel, then connect an animated claw.
    arena();reset();place(c,{0,0,-8});drain(120);aim(h,c.player.pos+Vec3(0,1,0));tap(h);
    check("human-target grapple starts the combat case",h.infectionGrappleActive(hid)&&h.pvpm.find(hid)->infection.grapple.target==cid);
    for(int i=0;i<100&&h.infectionGrappleActive(hid);++i)step(.02f);
    auto& predator=h.pvpm.find(hid)->infection;
    check("actual travel earns an ambush window",predator.ambushUntil>h.pvpm.t&&predator.grapple.travel>=1.5f);
    const float ready=predator.grapple.ready;
    const float ambush=predator.ambushUntil;
    const float barrier=(h.player.pos.z+c.player.pos.z)*.5f;
    h.colliders.push_back({{-2,0,barrier-.025f},{2,4,barrier+.025f}});h.buildCollisionGrid();
    check("a wall-blocked claw cannot refund recharge",!h.pvpDamage(hid,cid,55,false,h.player.pos,-2)&&predator.grapple.ready==ready&&predator.ambushUntil==ambush);
    h.colliders.pop_back();h.buildCollisionGrid();
    h.pvpm.find(cid)->protectUntil=h.pvpm.t+1;
    check("protected human cannot award a refund",!h.pvpDamage(hid,cid,55,false,h.player.pos,-2)&&predator.grapple.ready==ready&&predator.ambushUntil==ambush);
    h.pvpm.find(cid)->protectUntil=0;
    h.player.yaw=PI;h.netPushLocal();h.melee();advance(.7f);
    check("animated miss preserves both ambush and recharge",predator.grapple.ready==ready&&predator.ambushUntil==ambush&&h.pvpm.find(cid)->health==100);
    advance(.35f);h.player.yaw=0;h.netPushLocal();drain(80);h.melee();advance(.48f);
    const float saved=ready-predator.grapple.ready;
    check("first connected animated claw consumes its ambush",h.pvpm.find(cid)->health==40&&predator.ambushUntil==0);
    check("connected ambush refunds up to one second without a negative cooldown",saved>.01f&&saved<=1.001f&&predator.grapple.ready>=predator.grapple.at+INFECTION_GRAPPLE_RECHARGE-INFECTION_AMBUSH_REFUND-.001f);
    check("refunded deadline and human health reach owner and observer",std::fabs(c.pvpm.find(hid)->infection.grapple.ready-predator.grapple.ready)<.06f&&std::fabs(o.pvpm.find(hid)->infection.grapple.ready-predator.grapple.ready)<.06f&&c.player.health==40&&o.pvpm.find(cid)->health==40);
    const float after=predator.grapple.ready;
    check("duplicate damage callback cannot award another refund",!h.pvpDamage(hid,cid,55,false,h.player.pos,-2)&&predator.grapple.ready==after);
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("refunded grapple snapshot decodes",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    for(auto& p:snapshot.pl)if(p.id==hid)p.infection.grapple.ready=p.infection.grapple.at+INFECTION_GRAPPLE_RECHARGE-INFECTION_AMBUSH_REFUND-.4f;
    check("snapshot still rejects an excessive cooldown refund",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    advance(.7f);h.melee();advance(.5f);
    check("second claw cannot spend the same ambush twice",predator.grapple.ready==after&&predator.ambushUntil==0);
    check("no landing armor was added",!h.infectionGrappleArmor(hid));

    // A remote owner uses the same buffered input, landing and host-only refund.
    c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={hid,oid};advance(10.5f);arena(true,-25);
    place(c,{});place(h,{10,0,-15});place(o,{12,0,-15});drain(180);
    h.pvpm.infection.first=-1;h.pvpm.infection.event=INFECTION_NO_EVENT;
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
    h.infectionBroadcastState();drain(120);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,6103+g->net.myId());
    aim(c,{0,.8f,-25.2f});c.meleeTimer=.18f;tap(c);advance(.04f);tap(c);
    check("remote owner buffers a double-tap during claw recovery",c.infectionFrameControl.queuedUntil>0&&c.infectionFrameControl.queuedFrame);
    c.keys[g_set.key[ACT_FORWARD]]=true;
    bool moving=false,arrived=false;float exitSpeed=0;
    for(int i=0;i<140&&!arrived;++i){
        tick();moving|=c.infectionGrappleActive(cid);
        if(moving&&(c.infectionGrappleReleased==c.pvpm.find(cid)->infection.grapple.serial||!c.infectionGrappleActive(cid))){arrived=true;exitSpeed=length(Vec3(c.player.vel.x,0,c.player.vel.z));}
    }
    c.clearGameplayInput();drain(500);
    check("buffered remote breach arrives despite loss and duplicate packets",arrived&&c.player.pos.z< -25.8f&&h.pvpm.find(cid)->infection.grapple.serial==1&&h.pvpm.find(cid)->infection.grapple.frame);
    check("remote owner receives the same running exit speed",exitSpeed>5&&exitSpeed<5.8f);
    check("host and observer agree on remote arrival",length(h.pvpm.find(cid)->pos-c.player.pos)<.25f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-c.player.pos)<.35f);
    check("remote cable release earns one host-confirmed ambush",h.pvpm.find(cid)->infection.ambushUntil>h.pvpm.t&&!h.infectionGrappleActive(cid));
    place(h,c.player.pos+Vec3(0,0,-1.5f));c.player.yaw=0;c.netPushLocal();drain(180);
    const float remoteReady=h.pvpm.find(cid)->infection.grapple.ready;
    c.melee();advance(.5f);drain(500);
    logLine("[pursuit] remote refund before=%.3f after=%.3f now=%.3f hp=%.1f owner=%.1f observer=%.1f",remoteReady,h.pvpm.find(cid)->infection.grapple.ready,h.pvpm.t,h.player.health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health);
    check("remote animated claw deals 60 consistently on all peers",h.player.health==40&&c.pvpm.find(hid)->health==40&&o.pvpm.find(hid)->health==40);
    check("remote connected ambush refunds exactly one second on host",std::fabs(remoteReady-h.pvpm.find(cid)->infection.grapple.ready-1.f)<.001f);
    check("refunded remote cooldown converges under packet loss",std::fabs(c.pvpm.find(cid)->infection.grapple.ready-h.pvpm.find(cid)->infection.grapple.ready)<.06f&&std::fabs(o.pvpm.find(cid)->infection.grapple.ready-h.pvpm.find(cid)->infection.grapple.ready)<.06f);
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(cid)->life,serial=h.pvpm.find(cid)->infection.grapple.serial;
    check("duplicate old frame requests cannot create another rope",!h.infectionFieldAction(cid,epoch,life,'Z',0,0,serial-1));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    h.pvpDamage(hid,cid,1000,false,h.player.pos,W_M4);advance(3);
    check("death and respawn clear rewards and pending input",h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->life>life&&h.pvpm.find(cid)->infection.ambushUntil==0&&c.infectionFrameControl.queuedUntil==0&&c.infectionFrameControl.tapUntil==0);
    check("old-life requests cannot fire after respawn",!h.infectionFieldAction(cid,epoch,life,'Z',0,0,serial));
    arena(true,-25);place(c,{});place(h,{10,0,-15});place(o,{12,0,-15});drain(120);
    for(auto& p:h.pvpm.pl)p.protectUntil=0;for(auto* g:{&h,&c,&o})g->spawnShield=0;h.infectionBroadcastState();drain(100);
    aim(c,{0,.8f,-25.2f});tap(c);advance(.08f);tap(c);advance(1.2f);
    check("first grapple after respawn traverses and releases normally",c.player.pos.z< -25.8f&&!h.infectionGrappleActive(cid));
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{25,0,-60},{25.4f,60,-15}});g->buildCollisionGrid();}
    for(int i=0;i<300&&c.pvpm.find(cid)->infection.grapple.ready-c.pvpm.t>.16f;++i)tick(.01f);
    aim(c,{25,8,c.player.pos.z});const int previousSerial=h.pvpm.find(cid)->infection.grapple.serial;
    const float serverDeadline=h.pvpm.find(cid)->infection.grapple.ready;
    tap(c);check("remote G buffers during the final recharge interval",c.infectionFrameControl.queuedUntil>0);
    for(int i=0;i<100&&h.pvpm.find(cid)->infection.grapple.serial==previousSerial;++i)tick(.01f);
    drain(180);
    logLine("[pursuit] recharge host deadline=%.3f fired=%.3f serial=%d/%d clientRemaining=%.3f",serverDeadline,h.pvpm.find(cid)->infection.grapple.at,previousSerial,h.pvpm.find(cid)->infection.grapple.serial,c.infectionGrappleRemaining());
    check("remote recharge buffer fires once after the authoritative deadline",h.pvpm.find(cid)->infection.grapple.serial==previousSerial+1&&h.pvpm.find(cid)->infection.grapple.at+.0001f>=serverDeadline);
    check("remote buffered aim selects the newly aimed wall",h.pvpm.find(cid)->infection.grapple.anchor.x>24&&!h.pvpm.find(cid)->infection.grapple.frame);
    h.pvpStart(PVP_INFECTION);drain(400);
    check("rematch clears the local lock queue and reward",h.pvpm.epoch!=epoch&&h.pvpm.find(cid)->infection.ambushUntil==0&&c.infectionFrameControl.queuedUntil==0&&!c.infectionFrameControl.locked);
    for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}
    // Measure the added per-frame validation on real dense map geometry.
    for(const char* key:{"nuketown","wooden_palace"}){
        const auto* real=mapDefByKey(key);if(!real){check("real lock benchmark map exists",false);continue;}
        h.mapIndex=real->id;h.buildLevel();h.infectionFrameControl={};
        const bool elm=std::string(key)=="nuketown";
        h.player.pos=elm?Vec3(-5.5f,0,-3.7f):Vec3(38,5.9f,0);
        aim(h,elm?Vec3(-9,1.75f,-3.7f):Vec3(44,7.4f,0));
        const bool acquired=h.infectionFrameSelect(true);
        LARGE_INTEGER frequency,start,end;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);
        bool stable=acquired;for(int i=0;i<240;++i){h.gameTime+=1.f/120;stable&=h.infectionFrameSelect();}
        QueryPerformanceCounter(&end);
        logLine("[pursuit] %s retained-frame validation %.4f ms/update",key,(end.QuadPart-start.QuadPart)*1000.0/double(frequency.QuadPart)/240);
        check("real-map frame lock remains valid through 240 target updates",stable);
    }
    cleanup();logLine("[pursuit] summary %d passed %d failed",pass,fail);return fail;
}
