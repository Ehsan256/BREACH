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
#include "net_pvp_snapshot.h"

int runInfectionPredatorTests(Game&) {
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[infection-predator] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("host binds real UDP socket",h.net.host(0,false,map->id,"PREDATOR_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","PREDATOR_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","PREDATOR_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;check("three independent peers join",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    // Armor uses transport timestamps, so keep this fixture at real-time pace.
    auto tick=[&](){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(20);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i)tick();drain(120);};
    auto place=[&](Game& g,Vec3 at,float yaw=0,float pitch=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=pitch;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto arena=[&](){for(auto* g:{&h,&c,&o}){
        g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();
        g->colliders={{{-110,-2,-110},{110,0,110}},{{-6,0,-8.5f},{6,50,-8}},{{12,0,-12},{13,50,12}}};g->buildCollisionGrid();
    }};
    c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);arena();
    auto clearProtection=[&](){for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;};
    auto hp=[&](int id,float expected){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(id)->health-expected)>.05f)return false;return true;};
    auto reset=[&](){
        c.clearGameplayInput();h.infectionGrappleEnd(*h.pvpm.find(cid),false);h.pvpm.find(cid)->infection.ambushUntil=0;
        advance(3);arena();place(c,{},0,.38f);place(h,{20,0,0});place(o,{22,0,2});drain(180);clearProtection();
        h.pvpm.find(cid)->health=160;h.pvpSyncVitals(cid);h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);drain(100);
    };
    auto hold=[&](){c.keys[g_set.key[ACT_GRENADE]]=true;c.pressed[g_set.key[ACT_GRENADE]]=true;c.infectionFieldInput();c.pressed[g_set.key[ACT_GRENADE]]=false;drain(180);};
    auto reachWall=[&](){for(int i=0;i<200&&!h.pvpm.find(cid)->infection.grapple.clinging;++i)tick();drain(200);return h.pvpm.find(cid)->infection.grapple.clinging;};
    reset();
    check("grounded Knightmare accepts a human rifle hit",h.pvpDamage(hid,cid,20,false,h.player.pos,W_M4));drain(120);
    check("grounded human damage is reduced by fifteen percent on all peers",hp(cid,143));
    check("human headshot damage uses the same passive reduction",h.pvpDamage(hid,cid,20,true,h.player.pos,W_M4));drain(120);
    check("reduced headshot health reaches owner and observer",hp(cid,126));
    place(h,{0,0,1.5f});drain(120);
    check("a connected human melee also receives the reduction",h.pvpDamage(hid,cid,30,false,h.player.pos,-2));drain(120);
    check("thirty human melee damage becomes twenty five point five",hp(cid,100.5f));
    h.pvpDamage(-1,cid,10,false,c.player.pos);drain(120);
    check("passive durability leaves environmental damage unchanged",hp(cid,90.5f));
    h.pvpm.find(cid)->infection.kind=INFECTION_RUNNER;
    check("other infected still accept normal human damage",h.pvpDamage(hid,cid,20,false,h.player.pos,W_M4));drain(120);
    check("Runner does not inherit Knightmare resistance",hp(cid,70.5f));
    h.pvpm.find(cid)->infection.kind=INFECTION_KNIGHTMARE;h.infectionBroadcastState();
    reset();hold();
    check("hook launch on ground grants no extra swing armor",!h.infectionGrappleArmor(cid));
    bool moving=false;for(int i=0;i<60&&!moving;++i){tick();moving=h.infectionGrappleArmor(cid);}
    check("accepted airborne owner movement enables swing armor",moving);
    const float armoredHp=h.pvpm.find(cid)->health;
    check("host accepts rifle hit on the moving Knightmare",h.pvpDamage(hid,cid,100,false,h.player.pos,W_M4));drain(150);
    check("100 rifle damage becomes 59.5 while swinging on every peer",hp(cid,armoredHp-59.5f));
    check("holding G catches an actual wall",reachWall());
    auto& rope=h.pvpm.find(cid)->infection.grapple;const int epoch=h.pvpm.epoch,life=h.pvpm.find(cid)->life,serial=rope.serial;
    const Vec3 cling=rope.clingPos;const float clingAt=rope.clingAt,deadline=rope.until;
    check("cling deadline is exactly eight seconds",std::fabs(deadline-clingAt-8.f)<.001f);
    check("owner and observer receive the same wall grip",c.pvpm.find(cid)->infection.grapple.clinging&&o.pvpm.find(cid)->infection.grapple.clinging&&length(c.player.pos-cling)<.05f);
    check("clinging immediately removes swing armor",!h.infectionGrappleArmor(cid)&&!rope.armored);
    c.player.yaw=1.2f;c.player.pitch=.55f;advance(.3f);
    check("looking around does not move the hanging body",length(c.player.pos-cling)<.05f&&std::fabs(c.player.yaw-1.2f)<.01f);
    const float exposedHp=rope.clinging?h.pvpm.find(cid)->health:-1;
    h.pvpDamage(hid,cid,20,false,h.player.pos,W_M4);drain(120);
    check("hanging Knightmare retains only fifteen percent resistance",hp(cid,exposedHp-17));
    h.pvpDamage(-1,cid,10,false,cling);drain(120);
    check("environmental damage never uses either resistance",hp(cid,exposedHp-27));
    check("stale hold request cannot renew the grip",!h.infectionGrappleHold(cid,epoch,life,1,rope.holdRequest,serial));
    check("wrong-life and wrong-rope holds are rejected",!h.infectionGrappleHold(cid,epoch,life-1,1,999,serial)&&!h.infectionGrappleHold(cid,epoch,life,1,999,serial-1));
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("cling stance anchor and timer round trip",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded)&&decoded.pl[1].infection.grapple.clinging&&length(decoded.pl[1].infection.grapple.clingPos-cling)<.02f);
    check("accepted travel and a bounded input lease survive a host snapshot",decoded.pl[1].infection.grapple.travel>=1.5f&&decoded.pl[1].infection.grapple.previousAt==0&&decoded.pl[1].infection.grapple.holdUntil>decoded.t&&decoded.pl[1].infection.grapple.holdUntil<=decoded.t+.81f);
    snapshot.pl[1].infection.grapple.until+=1;
    check("overlong wall grip is rejected by the decoder",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    snapshot=h.pvpm.snapshot();snapshot.pl[1].infection.grapple.armored=true;
    check("armored cling is rejected by the decoder",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    advance(std::max(0.f,deadline-h.pvpm.t-.25f));
    check("continued holding keeps grip close to its eight-second limit",h.infectionGrappleActive(cid)&&std::fabs(rope.until-deadline)<.001f);
    advance(.4f);
    check("holding G cannot extend the eight-second maximum",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    check("completing a travelled grapple grants a three-second ambush window",h.pvpm.find(cid)->infection.ambushUntil>h.pvpm.t+2.5f);
    place(c,{0,0,1.5f},PI);place(h,{});drain(150);
    c.melee();advance(.7f);
    check("a missed melee preserves ambush and human health",hp(hid,100)&&h.pvpm.find(cid)->infection.ambushUntil>h.pvpm.t);
    advance(.4f);c.player.yaw=0;c.netPushLocal();drain(120);c.melee();advance(.7f);
    check("first connected animated melee after grapple deals 60 on all peers",hp(hid,40));
    check("the first connected strike consumes the ambush",h.pvpm.find(cid)->infection.ambushUntil==0&&c.pvpm.find(cid)->infection.ambushUntil==0);
    h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);advance(.4f);c.melee();advance(.7f);
    check("subsequent connected claw returns to 55 damage",hp(hid,45));

    reset();hold();check("second swing can cling again",reachWall());advance(3);
    // Releasing G aims at another world surface, retaining normal cooldowns.
    const int second=h.pvpm.find(cid)->infection.grapple.serial;c.player.yaw=-PI*.5f;c.player.pitch=0;c.keys[g_set.key[ACT_GRENADE]]=false;advance(.15f);
    check("releasing G fires a new rope toward the aimed wall",h.pvpm.find(cid)->infection.grapple.serial==second+1&&h.infectionGrappleActive(cid)&&!h.pvpm.find(cid)->infection.grapple.clinging);
    check("delayed release cannot cancel a newer rope",!h.infectionFieldAction(cid,epoch,life,'U',0,0,second)&&h.infectionGrappleActive(cid));
    advance(.35f);c.pressed[g_set.key[ACT_JUMP]]=true;c.updatePlayer(.02f);c.pressed[g_set.key[ACT_JUMP]]=false;drain(250);
    check("Space cancels the cable and armor on all peers",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid)&&!h.infectionGrappleArmor(cid));
    advance(3.2f);place(c,{0,0,1.5f});place(h,{});drain(150);h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);c.melee();advance(.7f);
    check("expired ambush cannot enhance a later melee",hp(hid,45));

    reset();hold();check("human-target retarget starts from a wall cling",reachWall());advance(3);
    const Vec3 at=c.player.pos;place(h,{at.x+6,0,at.z});drain(180);const Vec3 delta=h.player.pos+Vec3(0,1,0)-(c.player.pos+Vec3(0,1.5f,0));
    c.player.yaw=std::atan2(-delta.x,-delta.z);c.player.pitch=std::atan2(delta.y,std::sqrt(delta.x*delta.x+delta.z*delta.z));c.keys[g_set.key[ACT_GRENADE]]=false;advance(.12f);
    check("releasing a wall cling can hook a human body",h.pvpm.find(cid)->infection.grapple.target==hid&&h.infectionGrappleActive(cid));
    reset();hold();check("destruction case reaches the wall",reachWall());
    for(auto* g:{&h,&c,&o}){g->colliders.resize(1);g->buildCollisionGrid();}advance(.1f);
    check("destroying a gripped wall releases every peer",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    reset();hold();check("pause case reaches the wall",reachWall());const float pauseHeight=c.player.pos.y;c.state=ST_PAUSE;advance(.5f);
    check("opening pause drops and falls without firing another grapple",!h.infectionGrappleActive(cid)&&c.player.pos.y<pauseHeight-.2f);c.state=ST_PLAY;
    reset();for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,914+g->net.myId());hold();drain(600);
    check("loss and duplicate packets still allow wall cling",reachWall());
    const int lossSerial=h.pvpm.find(cid)->infection.grapple.serial;advance(1);
    check("duplicated holds neither relaunch nor extend the timer",h.pvpm.find(cid)->infection.grapple.serial==lossSerial&&std::fabs(h.pvpm.find(cid)->infection.grapple.until-h.pvpm.find(cid)->infection.grapple.clingAt-8)<.001f);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    h.pvpDamage(hid,cid,1000,false,h.player.pos,W_M4);advance(3);clearProtection();
    check("death and respawn clear armor cling and ambush",h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->life>life&&!h.infectionGrappleActive(cid)&&h.pvpm.find(cid)->infection.ambushUntil==0);
    check("old-life cling input cannot affect respawn",!h.infectionGrappleHold(cid,epoch,life,1,99999,lossSerial));

    // Host-local movement follows the same rules, without trusting a client flag.
    h.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid,oid};advance(10.5f);arena();
    place(h,{},0,.38f);place(c,{20,0,0});place(o,{22,0,2});drain(180);clearProtection();
    h.keys[g_set.key[ACT_GRENADE]]=true;h.pressed[g_set.key[ACT_GRENADE]]=true;h.infectionFieldInput();h.pressed[g_set.key[ACT_GRENADE]]=false;
    bool hostMoving=false;for(int i=0;i<80&&!hostMoving;++i){tick();hostMoving=h.infectionGrappleArmor(hid);}
    check("host-local moving swing receives armor",hostMoving);
    const float before=h.pvpm.find(hid)->health;h.pvpDamage(cid,hid,20,false,c.player.pos,W_M4);drain(120);
    check("host-local rifle damage is reduced to 59.5 percent on every peer",hp(hid,before-11.9f));
    for(int i=0;i<200&&!h.pvpm.find(hid)->infection.grapple.clinging;++i)tick();drain(180);
    check("host-local held G catches the same real wall",h.pvpm.find(hid)->infection.grapple.clinging&&c.pvpm.find(hid)->infection.grapple.clinging);
    h.pressed[g_set.key[ACT_JUMP]]=true;h.updatePlayer(.02f);h.clearGameplayInput();drain(180);
    check("host-local Space drops wall cling immediately",!h.infectionGrappleActive(hid)&&!c.infectionGrappleActive(hid));
    check("Harpy uses 40 damage while Knightmare base damage is 55",infectionClassDef(INFECTION_HARPY).damage==40&&infectionClassDef(INFECTION_KNIGHTMARE).damage==55);
    cleanup();logLine("[infection-predator] summary %d passed %d failed",pass,fail);return fail;
}
