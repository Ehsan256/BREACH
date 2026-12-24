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
#include "melee_contact.h"
#include "mapdef.h"

int runMeleeRegressionTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[melee-regression] %s %s",ok?"PASS":"FAIL",name);};
    Vec3 contact;const Vec3 eye(0,1.65f,0),forward(0,0,-1);
    bool jumps=true;
    for(float y:{0.f,.25f,.6f,.9f,1.2f,1.5f})for(float height:{1.25f,1.8f})
        jumps&=meleeCapsuleContact(eye,forward,{0,y,-2},height,2.7f,std::cos(deg2rad(44.f)),contact);
    check("capsule contact covers standing crouched and every normal jump height",jumps);
    check("capsule contact rejects another storey, excessive reach and behind the attacker",
        !meleeCapsuleContact(eye,forward,{0,5,-2},1.8f,2.7f,.72f,contact)&&
        !meleeCapsuleContact(eye,forward,{0,0,-5},1.8f,2.7f,.72f,contact)&&
        !meleeCapsuleContact(eye,forward,{0,0,2},1.8f,2.7f,.72f,contact));

    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}) {
        g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();
        g->state=ST_PLAY;g->hostilesEnabled=false;g->demo=false;g->clearGameplayInput();
    }
    bool bound=h.net.host(0,false,map->id,"MELEE_HOST");check("real UDP host binds",bound);
    if(!bound){cleanup();return failed;}
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","MELEE_CLIENT");drain(450);
    o.net.beginJoin(h.net.hostPort(),"127.0.0.1","MELEE_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("two clients complete the real handshake",joined);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(140);};
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->buildCollisionGrid();}};
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.eye=1.7f;g.clearGameplayInput();g.netPushLocal();};
    auto unprotect=[&](){for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;};
    auto swing=[&](Game& g,float dt=.02f){
        g.melee();
        for(int i=0;i<int(std::ceil(.65f/dt));++i){
            g.gameTime+=dt;h.pvpm.t+=dt;g.updateWeapons(dt);g.netPushLocal();drain(3);
        }
        drain(200);
    };
    auto agree=[&](int id,float expected){for(auto* g:{&h,&c,&o}){const auto* p=g->pvpm.find(id);if(!p||std::fabs(p->health-expected)>.05f)return false;}return true;};

    h.pvpStart(PVP_EVOLUTION);drain(550);advance(2.2f);emptyLane();
    const int final=h.pvpm.evolutionStageCount()-1;
    h.pvpm.find(cid)->evolutionStage=final;h.pvpm.find(cid)->score=final;h.pvpSyncT=0;drain(300);
    place(c,{});place(h,{0,0,-2},PI);place(o,{12,0,-12});drain(220);unprotect();
    h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);drain(120);
    check("remote finalist actually equips the current named katana",c.curWeapon==W_KATANA&&W_KATANA!=W_SPAS);
    c.weapons[W_KATANA].switchTimer=0;c.pvpDroneLaunchT=0;
    swing(c);
    check("one remote Evolution katana hit leaves a healthy player at 40 on all three peers",agree(hid,40));
    swing(c);
    check("real final katana kill finishes Evolution on host shooter and observer",
        h.pvpm.over&&c.pvpm.over&&o.pvpm.over&&h.pvpm.winnerPlayer==cid&&c.pvpm.winnerPlayer==cid&&o.pvpm.winnerPlayer==cid);
    check("winning melee advances the finalist once",h.pvpm.find(cid)->score==final+1);

    // Fresh round: actual input, animation contact, HP transport and health
    // replication. Bodies are held at specific jump phases to make each contact
    // repeatable instead of occasionally landing just before the swing.
    c.infectionPreference=INFECTION_SPITTER;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);emptyLane();
    check("remote infected is active with the selected class",c.infectionCanFight()&&c.infectionInfected(cid));
    auto setupClaw=[&](Vec3 target){
        for(auto* g:{&h,&c,&o}){g->meleeTimer=0;g->infectionAttackAt=0;g->infectionAttackCharge=0;g->infectionLunge=false;}
        auto* actor=h.pvpm.find(cid);actor->infection.kind=actor->infection.selected=INFECTION_SPITTER;actor->infection.nextStrike=0;
        place(c,{});place(h,target,PI);place(o,{12,0,-12});unprotect();
        auto* victim=h.pvpm.find(hid);victim->health=100;victim->armor=0;h.pvpSyncVitals(hid);h.pvpSyncT=0;drain(220);
    };
    bool airborne=true,single=true;
    for(float y:{0.f,.4f,.8f,1.2f,1.5f}) {
        setupClaw({0,y,-2});swing(c);airborne&=agree(hid,55);
        drain(120);single&=agree(hid,55);
    }
    check("remote claws damage a human at every jump phase and update all peers",airborne);
    check("one swing cannot apply damage twice",single);
    setupClaw({1.55f,.9f,-1.65f});swing(c);
    check("lateral airborne contact inside the claw arc is not a firearm aim miss",agree(hid,55));
    bool frames=true;for(float dt:{1.f/30,1.f/60,1.f/144}){setupClaw({0,1.1f,-2});swing(c,dt);frames&=agree(hid,55);}
    check("claw contact is consistent at 30 60 and 144 FPS",frames);
    setupClaw({0,0,-2});
    h.inputKey(g_set.key[ACT_JUMP],true,false);advance(.12f);
    const bool jumped=h.player.pos.y>.1f;
    h.inputKey(g_set.key[ACT_JUMP],false,false);h.pressed[g_set.key[ACT_JUMP]]=false;
    c.melee();advance(.65f);
    check("a real human jump through the movement loop does not grant melee immunity",jumped&&agree(hid,55));
    setupClaw({0,0,-4});c.infectionLunge=true;c.melee();advance(.65f);
    logLine("[melee-regression] lunge local z=%.3f host z=%.3f hp=%.1f/%.1f/%.1f",c.player.pos.z,h.net.findById(cid)->z,h.pvpm.find(hid)->health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health);
    check("remote lunge movement and its animation contact produce one authoritative hit",c.player.pos.z<-.9f&&agree(hid,55));
    setupClaw({0,0,-4});
    const bool oldPoseMisses=!h.meleePlayerContact(cid,hid,0,0);
    place(c,{0,0,-1.5f});c.meleeStrike();drain(250);
    check("contact publishes the new melee body before damage even between movement ticks",oldPoseMisses&&agree(hid,55));
    setupClaw({0,1,-2});
    const bool firstHit=h.pvpDamage(cid,hid,55,false,{},-2);
    const float due=h.pvpm.find(cid)->infection.nextStrike;
    const bool repeat=h.pvpDamage(cid,hid,55,false,{},-2);
    h.pvpm.t=due-.04f;
    const bool jitterHit=h.pvpDamage(cid,hid,55,false,{},-2);
    const bool anchored=std::fabs(h.pvpm.find(cid)->infection.nextStrike-(due+1.f))<.001f;
    check("claw cooldown rejects repeats but tolerates bounded arrival jitter without faster cadence",firstHit&&!repeat&&jitterHit&&anchored);
    setupClaw({0,0,-6});swing(c);check("claws cannot damage distant players",agree(hid,100));
    setupClaw({0,0,2});swing(c);check("claws cannot hit a player behind the attacker",agree(hid,100));
    setupClaw({0,5,-2});swing(c);check("claws cannot hit a different storey",agree(hid,100));
    setupClaw({0,.9f,-2});
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,-1,-1.2f},{4,6,-1.1f}});g->buildCollisionGrid();}
    swing(c);check("solid walls block local and authoritative claw contact",agree(hid,100));emptyLane();
    setupClaw({0,.9f,-2});
    MeshBuilder meshes[MAT_COUNT];meshes[MAT_CONCRETE].addBox({0,2,-1.2f},{8,6,.1f},{1,1,1});
    h.buildBallisticWorld(meshes,MAT_COUNT); // Client still sees an open lane: host must refuse.
    swing(c);check("host rendered-wall validation rejects a client's unobstructed claim",agree(hid,100));emptyLane();

    setupClaw({0,0,-3.7f});
    auto& history=h.net.m_hist[hid];history.clear();history.push(100,0,1,-2.4f);history.push(100.1f,0,0,-3.7f);
    check("bounded host history accepts a recently visible jumping target",h.meleePlayerContact(cid,hid,0,0));
    history.clear();history.push(99,0,1,-2.4f);history.push(99.7f,0,0,-3.7f);history.push(100,0,0,-3.7f);
    check("a stale contact outside the rewind window is rejected",!h.meleePlayerContact(cid,hid,0,0));
    setupClaw({0,1,-2});
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,711+g->net.myId());
    swing(c);drain(900);
    check("loss and duplicate UDP delivery preserve exactly one claw hit",agree(hid,55));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    setupClaw({0,0,-2});h.pvpm.find(cid)->infection.kind=INFECTION_RUNNER;
    h.infectionBroadcastState();drain(250);swing(c);
    check("Runner claws deal thirty percent less damage on all peers",infectionClassDef(INFECTION_RUNNER).damage==70&&agree(hid,30)&&h.player.health==30);
    // Host-local zombie exercises the same authority, with a client victim.
    h.infectionPreference=INFECTION_SPITTER;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid,oid};advance(10.5f);emptyLane();
    check("next round makes the actual host Patient Zero",h.infectionCanFight()&&h.infectionInfected(hid)&&!c.infectionInfected(cid));
    place(h,{});place(c,{0,1.1f,-2});drain(220);unprotect();
    h.pvpm.find(cid)->health=100;h.pvpm.find(cid)->armor=0;h.pvpSyncVitals(cid);drain(150);
    swing(h);check("host-local claws damage an airborne client consistently",agree(cid,55));
    h.pvpm.find(hid)->infection.nextStrike=0;h.infectionAttackAt=0;h.meleeTimer=0;
    h.pvpm.find(cid)->health=20;h.pvpSyncVitals(cid);drain(120);swing(h);advance(2.3f);drain(300);
    logLine("[melee-regression] conversion host team=%d alive=%d life=%d client team=%d alive=%d life=%d clock=%.2f due=%.2f",h.pvpm.find(cid)->team,h.pvpm.find(cid)->alive,h.pvpm.find(cid)->life,c.pvpm.find(cid)->team,c.pvpm.find(cid)->alive,c.pvpm.find(cid)->life,h.pvpm.t,h.pvpm.find(cid)->respawnAt);
    check("lethal claw converts and respawns the victim across LAN",
        h.pvpm.find(cid)->team==INFECTION_INFECTED&&c.pvpm.find(cid)->team==INFECTION_INFECTED&&
        h.pvpm.find(cid)->alive&&c.pvpm.find(cid)->alive&&h.pvpm.find(cid)->life==c.pvpm.find(cid)->life);

    // Gun bash: quick melee with a gun in hand, over the same LAN path. The offline mixer records which cues play.
    h.pvpStart(PVP_FFA);drain(550);advance(4.f);emptyLane();
    place(c,{});place(h,{0,0,-2},PI);place(o,{12,0,-12});drain(220);unprotect();
    h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);drain(150);
    c.audio.initOffline(false,false);c.meleeTimer=0;
    check("a gun in hand makes quick melee a gun bash",c.curWeapon!=W_KATANA&&c.gunBashWeapon());
    c.melee();
    for(int i=0;i<8;++i){c.gameTime+=.02f;h.pvpm.t+=.02f;c.updateWeapons(.02f);c.netPushLocal();drain(8);}
    drain(60);
    const auto* seen=o.net.findById(cid);
    check("the third peer sees the bash on the attacker",seen&&(seen->presentation.flags&WP_MELEE));
    for(int i=0;i<30;++i){c.gameTime+=.02f;h.pvpm.t+=.02f;c.updateWeapons(.02f);c.netPushLocal();drain(3);}
    drain(250);
    check("gun bash applies 55 damage on all three peers",agree(hid,45));
    check("gun bash plays its swing and impact, not the knife",c.audio.lastVariation(SND_BASH_SWING)>=0&&
        c.audio.lastVariation(SND_BASH_HIT)>=0&&c.audio.lastVariation(SND_KNIFE)<0);

    {   // another soldier's movement cues follow the replicated movement state
        Enemy other;other.pos=c.player.pos+Vec3(0,0,-4);other.alive=true;other.body.init=true;
        auto step=[&](Loco state,float vy){other.body.loco.state=state;other.body.loco.vel.y=vy;c.operatorMoveSounds(other,1.f);};
        step(Loco::Sprint,0);
        const bool quiet=c.audio.lastVariation(SND_BODY_SLIDE)<0;
        step(Loco::Slide,0);step(Loco::Idle,0);step(Loco::Mantle,0);step(Loco::Idle,0);
        step(Loco::Air,5);step(Loco::Air,-7);step(Loco::Land,0);
        check("slide, mantle, jump and landing of another player are audible",quiet&&c.audio.lastVariation(SND_BODY_SLIDE)>=0&&
            c.audio.lastVariation(SND_MANTLE)>=0&&c.audio.lastVariation(SND_JUMP)>=0&&c.audio.lastVariation(SND_LAND)>=0);
    }
    c.audio.shutdown();
    cleanup();logLine("[melee-regression] summary %d passed %d failed",passed,failed);return failed;
}
