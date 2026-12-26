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
#include "extraction_assets.h"

int runInfectionHarpyTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-harpy] %s %s",ok?"PASS":"FAIL",name);};
    const auto saved=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    settingsDefaultKeys();g_set.sprintToggle=g_set.crouchToggle=false;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}g_set=saved;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,map->id,"HARPY_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","HARPY_CLIENT");drain(450);
    o.net.beginJoin(h.net.hostPort(),"127.0.0.1","HARPY_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("all peers handshake using the new protocol",joined);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(120);};
    c.infectionPreference=INFECTION_HARPY;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->colliders.push_back({{-100,-2,-100},{100,0,100}});g->buildCollisionGrid();}};emptyLane();
    check("fifth class selection and spawn agree across three peers",h.pvpm.find(cid)->infection.kind==INFECTION_HARPY&&c.infectionFlying(cid)&&o.pvpm.find(cid)->infection.kind==INFECTION_HARPY);
    auto place=[&](Game& g,Vec3 at,float pitch=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=0;g.player.pitch=pitch;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto setup=[&](Vec3 human=Vec3(0,0,-8)){
        place(c,{});place(h,human);place(o,{18,0,-18});drain(200);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
        h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);h.pvpm.find(cid)->infection.nextStrike=0;
        c.infectionAttackAt=c.meleeTimer=0;drain(100);
    };
    auto agree=[&](float health){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(hid)->health-health)>.05f)return false;return true;};
    setup();
    g_set.infectedClass=INFECTION_HARPY;settingsSaveTo("harpy-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("harpy-settings-test.cfg");std::remove("harpy-settings-test.cfg");
    check("Harpy preference survives save and load",g_set.infectedClass==INFECTION_HARPY);
    auto snap=h.pvpm.snapshot();PvpSnapshot decoded;bool forms=true;
    for(int a=0;a<INFECTION_CLASS_COUNT;++a)for(int b=0;b<INFECTION_CLASS_COUNT;++b){snap.pl[0].infection.kind=a;snap.pl[0].infection.selected=b;forms&=pvpDecodeState(pvpEncodeState(snap).c_str(),decoded)&&decoded.pl[0].infection.kind==a&&decoded.pl[0].infection.selected==b;}
    check("all current and preferred class pairs round-trip",forms);
    snap.pl[0].infection.kind=INFECTION_CLASS_COUNT;check("unknown class in a snapshot is rejected",!pvpDecodeState(pvpEncodeState(snap).c_str(),decoded));
    auto wire=pvpEncodeState(h.pvpm.snapshot());const auto version=wire.find(" IF 23 ");if(version!=std::string::npos)wire.replace(version,7," IF 9 ");
    check("older infected snapshots cannot silently corrupt the match",!pvpDecodeState(wire.c_str(),decoded));
    Enemy e;e.creature=XC_HUNTER;e.flightForm=true;e.alive=true;e.seed=123;
    std::vector<Vertex> ground,air,attack;std::vector<uint32_t> indices;
    bool asset=extractionSampleImported(e,1,ground,&indices);e.flightPose=1;asset&=extractionSampleImported(e,1,air);e.atkKind=1;e.tele=.75f;asset&=extractionSampleImported(e,1,attack);
    float moved=0;bool finite=true;for(size_t i=0;i<air.size();++i){finite&=std::isfinite(length2(air[i].pos))&&std::isfinite(length2(air[i].normal));if(i<ground.size())moved=std::max(moved,length(air[i].pos-ground[i].pos));}
    check("distinct ribbed wing mesh has finite airborne and attack poses",asset&&indices.size()>10000&&finite&&moved>.10f&&air.size()==ground.size()&&attack.size()==air.size());
    // Exercise real firearm reports against the lower silhouette, including
    // an aimed miss at the former standing head. All peers must agree.
    setup({0,0,4});
    auto shootAt=[&](Vec3 point){
        h.curWeapon=W_M4;h.weapons[W_M4]=WeaponState();h.weapons[W_M4].mag=30;
        h.weapons[W_M4].cooldown=h.weapons[W_M4].switchTimer=0;h.player.sprinting=false;
        h.player.eye=1.7f;const Vec3 d=point-h.cameraPos();
        h.player.yaw=std::atan2(-d.x,-d.z);h.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
        h.tryFire();h.netPushLocal();drain(220);
    };
    const float initialHealth=h.pvpm.find(cid)->health;
    shootAt({0,1.7f,0});
    check("real LAN hitscan misses the removed standing Harpy head",h.pvpm.find(cid)->health==initialHealth);
    shootAt({0,.62f,0});
    const float bodyHealth=h.pvpm.find(cid)->health;
    check("real LAN bullets damage the visible crawling body on all peers",bodyHealth<initialHealth&&bodyHealth>0&&std::fabs(c.player.health-bodyHealth)<.01f&&std::fabs(o.pvpm.find(cid)->health-bodyHealth)<.01f);
    shootAt({0,1.02f,-.36f});
    const float faceHealth=h.pvpm.find(cid)->health;
    check("real LAN bullets hit the low Harpy face consistently",faceHealth<bodyHealth&&std::fabs(c.player.health-faceHealth)<.01f&&std::fabs(o.pvpm.find(cid)->health-faceHealth)<.01f);
    h.pvpm.find(cid)->health=infectionClassDef(INFECTION_HARPY).health;h.pvpSyncVitals(cid);drain(100);setup();
    c.keys[g_set.key[ACT_FORWARD]]=true;advance(1);
    check("forward movement runs automatically without Shift or stamina drain",c.player.sprinting&&c.player.stamina>.99f&&length(Vec3(c.player.vel.x,0,c.player.vel.z))>7);
    setup();const float beforeLeapHealth=c.player.health;float apex=0;bool repeatedJump=false;
    c.keys[g_set.key[ACT_JUMP]]=true;
    for(int i=0;i<185;++i){advance(.02f);apex=std::max(apex,c.player.pos.y);if(i==0)c.keys[g_set.key[ACT_JUMP]]=false;if(i==35){c.keys[g_set.key[ACT_JUMP]]=true;const float before=c.player.vel.y;advance(.02f);repeatedJump=c.player.vel.y<=before+.001f;c.keys[g_set.key[ACT_JUMP]]=false;}}
    logLine("[infection-harpy] leap apex=%.3f landed=%d hp=%.1f",apex,c.player.onGround,c.player.health);
    check("Space makes a 13 metre leap and lands safely",apex>12.8f&&apex<13.7f&&c.player.onGround&&std::fabs(c.player.health-beforeLeapHealth)<.01f);
    check("Space in midair cannot stack extra jumps",repeatedJump);
    setup();c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;c.keys[g_set.key[ACT_RIGHT]]=true;advance(.7f);
    check("air movement can steer toward a target",c.player.pos.x>1&&c.player.pos.y>5);
    check("remote peers receive airborne presentation and position",(o.net.findById(cid)->presentation.flags&WP_HARPY_AIR)&&o.net.findById(cid)->y>5);
    setup();c.colliders.push_back({{-4,2.4f,-4},{4,2.6f,4}});c.buildCollisionGrid();c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;float lowApex=0;
    for(int i=0;i<35;++i){advance(.02f);lowApex=std::max(lowApex,c.player.pos.y);}
    check("high leap still collides with a low ceiling",lowApex<=.61f&&c.player.onGround);c.colliders.resize(1);c.buildCollisionGrid();
    setup({0,0,0});advance(.8f);c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;advance(3.3f);
    check("real remote leap lands on a human without automatic damage",agree(100));advance(.5f);
    check("standing at the landing site cannot damage a human",agree(100));
    setup({1.4f,0,0});c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;advance(3.3f);
    check("landing nearby is not an area damage attack",agree(100));
    setup({0,0,0});place(c,{0,1.9f,0},-1.52f);drain(200);c.melee();
    for(int i=0;i<35;i++){c.gameTime+=.02f;h.pvpm.t+=.02f;c.updateWeapons(.02f);c.netPushLocal();drain(3);}drain(200);
    check("downward aimed claws deal exactly 42 damage on every peer",agree(58));
    setup({0,0,0});place(c,{0,8,0},-1.52f);drain(180);c.melee();
    for(int i=0;i<35;i++){c.gameTime+=.02f;h.pvpm.t+=.02f;c.updateWeapons(.02f);c.netPushLocal();drain(3);}drain(200);
    check("airborne claws cannot hit a human far below",agree(100));
    // Host-owned collision and replay guards, with deliberately invalid client poses.
    auto raw=[&](Vec3 at){auto* peer=h.net.findById(cid);peer->x=at.x;peer->y=at.y;peer->z=at.z;h.pvpm.find(cid)->pos=at;h.pvpm.t+=.1f;};
    setup({0,0,0});raw({0,1,0});raw({0,3,0});
    h.ballisticWorld.clear();MeshBuilder meshes[MAT_COUNT];meshes[MAT_CONCRETE].addBox({0,2.4f,0},{5,.15f,5},{1,1,1});h.buildBallisticWorld(meshes,MAT_COUNT);raw({0,1.7f,0});
    check("host rejects a landing sweep passing through a solid roof",h.pvpm.find(hid)->health==100);h.ballisticWorld.clear();
    setup({0,0,0});raw({0,1,0});raw({0,3,0});h.pvpm.t+=1;raw({0,1.7f,0});
    check("stale movement cannot create delayed pounce damage",h.pvpm.find(hid)->health==100);
    setup({0,0,0});for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,711+g->net.myId());
    c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;advance(3.5f);drain(600);
    check("loss and duplicate packets cannot turn a landing into damage",agree(100));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    setup({0,0,0});h.pvpm.find(hid)->health=70;h.pvpSyncVitals(hid);drain(100);
    c.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);c.keys[g_set.key[ACT_JUMP]]=false;advance(5.7f);
    check("even a weakened human survives a landing without a claw input",h.pvpm.find(hid)->team==INFECTION_SURVIVOR&&agree(70));
    h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);
    place(c,{0,0,1.5f});drain(200);
    for(int hit=1;hit<=2;++hit){c.melee();advance(1.1f);check("each deliberate Harpy claw removes 42 HP without an early conversion",agree(100-42.f*hit)&&h.pvpm.find(hid)->team==INFECTION_SURVIVOR);}
    c.melee();advance(3);
    check("four Harpy claws down a 100 HP human and three never do; the 150 HP last survivor takes five",infectionClassDef(INFECTION_HARPY).damage*4>=100&&infectionClassDef(INFECTION_HARPY).damage*3<100&&infectionClassDef(INFECTION_HARPY).damage*4<infectionConfig().lastHealth&&infectionClassDef(INFECTION_HARPY).damage*5>=infectionConfig().lastHealth);
    check("the third Harpy claw converts a full-health human on every peer",h.pvpm.find(hid)->team==INFECTION_INFECTED&&c.pvpm.find(hid)->team==INFECTION_INFECTED&&o.pvpm.find(hid)->alive);
    h.infectionPreference=INFECTION_HARPY;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid,oid};advance(10.5f);emptyLane();
    place(h,{});place(c,{});place(o,{18,0,-18});drain(200);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    h.pvpm.find(cid)->health=100;h.pvpSyncVitals(cid);
    h.keys[g_set.key[ACT_JUMP]]=true;advance(.02f);h.keys[g_set.key[ACT_JUMP]]=false;advance(3.4f);
    bool hostHit=true;for(auto* g:{&h,&c,&o})hostHit&=std::fabs(g->pvpm.find(cid)->health-100)<.05f;
    logLine("[infection-harpy] host leap form=%d active=%d victim hp=%.1f/%.1f/%.1f",h.pvpm.find(hid)->infection.kind,h.infectionFlying(hid),h.pvpm.find(cid)->health,c.pvpm.find(cid)->health,o.pvpm.find(cid)->health);
    check("host-local Harpy leap leaves a remote human unharmed",h.infectionFlying(hid)&&hostHit);
    h.pvpStart(PVP_INFECTION);drain(400);advance(.1f);
    check("new round cannot retain an automatic landing attack",h.pvpm.infection.phase!=INFECTION_ACTIVE);
    cleanup();logLine("[infection-harpy] summary %d passed %d failed",passed,failed);return failed;
}
