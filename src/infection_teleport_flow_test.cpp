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

int runInfectionTeleportFlowTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[teleport-flow] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,map->id,"FLOW_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","FLOW_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","FLOW_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;check("three independent peers join",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto tick=[&](int sleep=2){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(sleep);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i)tick();drain(120);};
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto arena=[&](){for(auto* g:{&h,&c,&o}){g->colliders={{{-100,-2,-100},{100,0,100}}};g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->buildCollisionGrid();}};
    c.infectionPreference=INFECTION_TELEPORTER;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);arena();
    auto setup=[&](Vec3 human=Vec3(0,0,-4),float humanYaw=0){
        arena();place(c,{});place(h,human,humanYaw);place(o,{22,0,-22});drain(160);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
        auto& t=h.pvpm.find(cid)->infection;t.teleportUsed=0;t.teleportAt=h.pvpm.t-2;t.teleportRequest=0;t.teleportResult=IT_READY;t.nextStrike=0;
        h.infectionTeleportPending.clear();h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);h.infectionBroadcastState();
        c.infectionTeleportControl={};c.infectionAttackAt=c.meleeTimer=c.infectionAttackCharge=0;c.infectionLunge=false;c.actQueue={};drain(160);
    };
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    auto click=[&](Game& g){g.mousePressed[0]=true;g.mouseDown[0]=false;g.updateWeapons(.001f);g.mousePressed[0]=false;};
    auto sameHealth=[&](float hp){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(hid)->health-hp)>.05f)return false;return true;};
    auto sameBody=[&](){const auto* peer=o.net.findById(cid);return length(c.player.pos-h.pvpm.find(cid)->pos)<.15f&&length(c.player.pos-Vec3(peer->rx,peer->ry,peer->rz))<.2f;};
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(cid)->life;

    setup({0,0,-4},PI);c.player.vel={0,0,-6};c.player.pitch=.43f;c.keys[g_set.key[ACT_FORWARD]]=true;pressG(c);drain(220);
    check("remote running velocity rotates into the arrival facing",c.player.vel.z>5.99f&&std::fabs(c.player.vel.x)<.02f&&std::fabs(length(c.player.vel)-6)<.02f);
    check("vertical aim and held forward survive arrival",std::fabs(c.player.pitch-.43f)<.001f&&c.keys[g_set.key[ACT_FORWARD]]);
    const Vec3 arrived=c.player.pos;advance(.08f);
    check("running continues through the next movement frames",length(c.player.pos-arrived)>.3f&&length(c.player.vel)>4.5f&&sameBody());
    check("teleporting and running never inflict automatic damage",sameHealth(100));
    const float oldYaw=c.player.yaw,oldPitch=c.player.pitch;c.mouseDX=18;c.mouseDY=-9;c.updatePlayer(.01f);
    check("mouse input stays responsive during the blink",std::fabs(c.player.yaw-oldYaw)>.001f&&std::fabs(c.player.pitch-oldPitch)>.001f);
    for(float yaw:{-PI+.01f,-PI*.5f,0.f,PI*.5f,PI-.01f}){
        setup({0,0,-4},yaw);c.player.yaw=.6f;c.player.pitch=-.7f;
        c.player.vel=Vec3(-std::sin(.6f),0,-std::cos(.6f))*4+Vec3(std::cos(.6f),0,-std::sin(.6f))*2;
        pressG(c);drain(180);
        const Vec3 fw(-std::sin(c.player.yaw),0,-std::cos(c.player.yaw)),right(std::cos(c.player.yaw),0,-std::sin(c.player.yaw));
        check("turns and yaw wrapping preserve forward and strafe components",std::fabs(dot(c.player.vel,fw)-4)<.02f&&std::fabs(dot(c.player.vel,right)-2)<.02f&&std::fabs(c.player.pitch+.7f)<.001f);
    }
    setup();pressG(c);drain(180);check("stationary teleport does not invent momentum",length(c.player.vel)<.001f);
    const float clock=c.gameTime,blinkAt=c.infectionTeleportControl.arrivedAt;
    c.gameTime=blinkAt;check("blink starts at zero opacity",c.infectionTeleportBlink()==0);
    c.gameTime=blinkAt+.075f;check("blink reaches its subtle edge-pulse peak halfway through",c.infectionTeleportBlink()>.999f);
    c.gameTime=blinkAt+.151f;check("blink ends after 150 milliseconds",c.infectionTeleportBlink()==0);c.gameTime=clock;
    setup();c.player.vel={0,80,-60};pressG(c);drain(180);
    check("arrival cancels vertical impulses and caps excessive horizontal speed",c.player.onGround&&c.player.vel.y==0&&length(c.player.vel)<13);

    setup();pressG(c);click(c);
    check("click made while waiting is buffered without swinging at the old body",c.infectionTeleportControl.clickUntil>c.gameTime&&c.meleeTimer==0);
    drain(220);check("arrival starts exactly one ordinary buffered claw",c.meleeTimer>0&&!c.infectionLunge&&c.infectionTeleportControl.clickUntil==0);
    advance(.7f);check("buffered stationary claw still needs the short approach",sameHealth(100));
    setup();c.player.vel={0,0,-5.3f};c.keys[g_set.key[ACT_FORWARD]]=true;pressG(c);click(c);drain(220);advance(.5f);c.keys[g_set.key[ACT_FORWARD]]=false;
    logLine("[teleport-flow] running buffered hit hp %.1f/%.1f/%.1f body %.2f %.2f %.2f",h.pvpm.find(hid)->health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health,c.player.pos.x,c.player.pos.y,c.player.pos.z);
    check("running buffered claw connects through the real melee pipeline",sameHealth(15));
    const int request=c.infectionTeleportControl.request,serial=h.pvpm.find(cid)->infection.teleportSerial;
    h.infectionTeleportRequest(cid,epoch,life,request);drain(220);advance(.8f);
    check("duplicate request cannot spend a second charge or repeat the claw",h.pvpm.find(cid)->infection.teleportUsed==1&&h.pvpm.find(cid)->infection.teleportSerial==serial&&sameHealth(15));
    setup();pressG(c);click(c);c.gameTime+=.16f;drain(220);
    check("a click older than 150 milliseconds expires before a delayed arrival",c.meleeTimer==0&&c.infectionTeleportControl.clickUntil==0);
    click(c);check("a fresh arrival click remains immediately usable",c.meleeTimer>0&&!c.infectionLunge);
    setup();pressG(c);click(c);c.state=ST_PAUSE;drain(220);c.state=ST_PLAY;advance(.2f);
    check("opening a menu cancels the queued attack",c.meleeTimer==0&&sameHealth(100));

    setup();check("open ground prefers a direct rear landing",h.infectionTeleportPlan(cid).result==IT_READY&&std::fabs(h.infectionTeleportPlan(cid).destination.x)<.001f);
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-.65f,0,-1.67f},{.65f,3,-1.5f}});g->buildCollisionGrid();}
    const auto roomy=h.infectionTeleportPlan(cid);
    check("an open diagonal outranks a cramped but valid rear landing",roomy.result==IT_READY&&std::fabs(roomy.destination.x)>.4f&&std::fabs(length(roomy.destination-roomy.human)-INFECTION_TELEPORT_LANDING)<.02f);
    pressG(c);drain(200);check("the host-selected comfortable landing reaches all peers",length(c.player.pos-roomy.destination)<.03f&&sameBody());
    setup();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-.22f,0,-2.95f},{.22f,.8f,-2.75f}});g->buildCollisionGrid();}
    const auto approach=h.infectionTeleportPlan(cid);Vec3 next=approach.destination;
    const Vec3 forward=normalize(Vec3(approach.human.x-next.x,0,approach.human.z-next.z));h.moveCircle(next,.4f,forward*.12f,1.8f,STEP_HEIGHT);
    check("landing ranking avoids a blocked approach and preserves a clear first step",approach.result==IT_READY&&std::fabs(approach.destination.x)>.4f&&length(Vec3(next.x-approach.destination.x,0,next.z-approach.destination.z))>.11f);
    setup();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-.6f,0,-2.7f},{.6f,.25f,-2.45f}});g->buildCollisionGrid();}
    const auto flat=h.infectionTeleportPlan(cid);check("flat open ground outranks an awkward rear step",flat.result==IT_READY&&std::fabs(flat.destination.y)<.02f&&std::fabs(flat.destination.x)>.4f);

    setup();check("visible nearest human is selected for the purple marker",c.infectionTeleportVisibleTarget()==hid);
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-3,0,-2.5f},{3,4,-2}});g->buildCollisionGrid();}
    check("target marker never reveals a human through a wall",c.infectionTeleportVisibleTarget()==0);
    setup({0,0,4});check("target marker is hidden outside the view cone",c.infectionTeleportVisibleTarget()==0);
    setup({0,0,-INFECTION_TELEPORT_RANGE-.01f});pressG(c);drain(220);
    check("out-of-range failure is returned to the remote owner without spending a charge",c.infectionTeleportControl.feedback==IT_OUT_OF_RANGE&&c.infectionTeleportControl.feedbackUntil>c.gameTime&&!h.pvpm.find(cid)->infection.teleportUsed&&!c.infectionTeleportControl.waiting);
    // Enclose rear and sides without embedding the host's human in a solid.
    // An enclosing solid moves that human out of range during updatePlayer(0).
    setup();h.colliders.push_back({{-7,0,-3.5f},{7,6,3}});
    h.colliders.push_back({{-7,0,-8},{-.5f,6,-3.5f}});h.colliders.push_back({{.5f,0,-8},{7,6,-3.5f}});
    h.buildCollisionGrid();pressG(c);drain(220);
    check("blocked-landing fixture leaves the human at the target position",length(h.player.pos-Vec3(0,0,-4))<.01f);
    check("blocked host geometry produces LANDING BLOCKED on the owner",c.infectionTeleportControl.feedback==IT_BLOCKED&&!h.pvpm.find(cid)->infection.teleportUsed);arena();
    setup();pressG(c);drain(220);pressG(c);drain(220);
    check("recharge rejection is explicit and preserves the remaining charge",c.infectionTeleportControl.feedback==IT_COOLDOWN&&h.pvpm.find(cid)->infection.teleportUsed==1);
    advance(1.3f);pressG(c);drain(220);pressG(c);drain(220);
    check("exhausted charges produce NO CHARGES on the remote owner",c.infectionTeleportControl.feedback==IT_NO_CHARGES&&h.pvpm.find(cid)->infection.teleportUsed==2);
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("request and result round-trip for duplicate protection after host transfer",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded)&&decoded.pl[1].infection.teleportRequest==h.pvpm.find(cid)->infection.teleportRequest&&decoded.pl[1].infection.teleportResult==IT_NO_CHARGES);
    snapshot.pl[1].infection.teleportResult=IT_CONNECTION_DELAY;check("client-only connection status cannot enter an authoritative snapshot",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    const int feedback=c.infectionTeleportControl.feedback;
    c.infectionTeleportRead("IX "+std::to_string(epoch-1)+" T "+std::to_string(cid)+" "+std::to_string(life)+" "+std::to_string(c.infectionTeleportControl.request)+" 7 999");
    check("a stale result cannot overwrite current feedback",c.infectionTeleportControl.feedback==feedback);
    check("stale-life requests cannot spend a teleport",!h.infectionTeleportRequest(cid,epoch,life-1,999));

    setup();for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,1770+g->net.myId());
    const int beforeSerial=h.pvpm.find(cid)->infection.teleportSerial;pressG(c);
    bool arrivedWithLoss=false;for(int i=0;i<200;++i){tick(20);if(c.pvpm.find(cid)->infection.teleportSerial>beforeSerial&&!c.infectionTeleportControl.waiting){arrivedWithLoss=true;break;}}
    c.keys[g_set.key[ACT_FORWARD]]=true;click(c);for(int i=0;i<45;++i)tick(20);c.keys[g_set.key[ACT_FORWARD]]=false;drain(600);
    check("impaired UDP delivers one teleport and one immediate arrival claw",arrivedWithLoss&&h.pvpm.find(cid)->infection.teleportUsed==1&&sameHealth(15));
    check("moving owner host and observer agree after the impaired teleport",sameBody()&&h.infectionTeleportPoseAllowed(cid));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    h.pvpDamage(hid,cid,1000,false,h.player.pos,W_M4);advance(3);
    check("death and respawn clear buffered input and result state",h.pvpm.find(cid)->life>life&&h.pvpm.find(cid)->infection.teleportRequest==0&&!c.infectionTeleportControl.waiting&&c.infectionTeleportControl.clickUntil==0);

    h.infectionPreference=INFECTION_TELEPORTER;h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={cid,oid};advance(10.5f);arena();
    place(h,{});place(c,{0,0,-4},PI);place(o,{22,0,-22});drain(180);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    h.player.vel={0,0,-5};h.player.pitch=.5f;pressG(h);
    check("host-local teleport preserves momentum and pitch immediately",h.player.vel.z>4.99f&&std::fabs(h.player.pitch-.5f)<.001f);
    click(h);check("host-local first click starts the normal claw immediately",h.meleeTimer>0&&!h.infectionLunge);
    h.pvpStart(PVP_INFECTION);drain(350);
    check("new round clears transient blink input and failure feedback",h.infectionTeleportControl.clickUntil==0&&!h.infectionTeleportControl.waiting&&h.infectionTeleportBlink()==0);
    cleanup();logLine("[teleport-flow] summary %d passed %d failed",pass,fail);return fail;
}
