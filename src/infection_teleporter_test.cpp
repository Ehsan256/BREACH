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
#include "net_pvp_snapshot.h"

int runInfectionTeleporterTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-teleporter] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real host binds",h.net.host(0,false,map->id,"WARP_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","WARP_CLIENT");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","WARP_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three peers handshake",joined);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(180);};
    c.infectionPreference=INFECTION_TELEPORTER;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->colliders.push_back({{-100,-2,-100},{100,0,100}});g->buildCollisionGrid();}};emptyLane();
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto setup=[&](Vec3 human=Vec3(0,0,-4),Vec3 zombie=Vec3()){
        place(c,zombie);place(h,human);place(o,{22,0,-22});drain(230);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
        h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);auto& t=h.pvpm.find(cid)->infection;t.teleportUsed=0;t.teleportAt=h.pvpm.t-2;t.nextStrike=0;t.teleportRequest=0;t.teleportResult=IT_READY;
        h.infectionTeleportPending.clear();c.infectionAttackAt=c.meleeTimer=0;h.infectionBroadcastState();drain(200);
    };
    auto healthSame=[&](int id,float hp){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(id)->health-hp)>.05f)return false;return true;};
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    setup();
    check("settings preference spawns the sixth form on all peers",h.pvpm.find(cid)->infection.kind==INFECTION_TELEPORTER&&c.pvpm.find(cid)->infection.kind==INFECTION_TELEPORTER&&o.pvpm.find(cid)->infection.kind==INFECTION_TELEPORTER);
    g_set.infectedClass=INFECTION_TELEPORTER;settingsSaveTo("teleporter-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("teleporter-settings-test.cfg");std::remove("teleporter-settings-test.cfg");
    check("sixth form survives settings reload",g_set.infectedClass==INFECTION_TELEPORTER);
    auto* actor=h.pvpm.find(cid);const int life=actor->life,epoch=h.pvpm.epoch;const float hp=actor->health;
    check("human, stale epoch and stale life cannot teleport",!h.infectionTeleport(hid,epoch,h.pvpm.find(hid)->life)&&!h.infectionTeleport(cid,epoch-1,life)&&!h.infectionTeleport(cid,epoch,life-1));
    c.keys[g_set.key[ACT_FORWARD]]=true;pressG(c);drain(650);
    check("teleport preserves held movement and permits immediate attack input",c.keys[g_set.key[ACT_FORWARD]]&&c.infectionCanFight()&&c.infectionAttackAt<=c.gameTime);
    c.keys[g_set.key[ACT_FORWARD]]=false;
    const auto first=h.pvpm.find(cid)->infection;const Vec3 expected=first.teleportPos;
    check("G lands 50 percent closer behind the nearest human",first.teleportUsed==1&&first.teleportTarget==hid&&std::fabs(expected.z-h.player.pos.z-1.9f)<.02f&&length(expected-h.player.pos)<1.92f);
    check("owner host and observer agree on relocated body without respawn",length(c.player.pos-expected)<.03f&&length(h.pvpm.find(cid)->pos-expected)<.03f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-expected)<.1f&&actor->life==life&&std::fabs(actor->health-hp)<.01f);
    check("teleport deals no automatic damage",healthSame(hid,100));
    check("owner acknowledgement releases the pinned host body",h.infectionTeleportPoseAllowed(cid)&&h.infectionTeleportPending.empty());
    check("G reuse interval prevents accidentally spending the second charge",!h.infectionTeleport(cid,epoch,life)&&actor->infection.teleportSerial==first.teleportSerial);
    check("host contact rejects an arrival without any approach",!h.meleePlayerContact(cid,hid,0,0)&&!h.pvpDamage(cid,hid,85,false,expected,-2));
    c.melee();advance(.65f);
    check("stationary arrival swing animates but stays just outside melee reach",healthSame(hid,100));
    setup();pressG(c);drain(350);const float arrivedAt=h.pvpm.t;
    place(c,c.player.pos+Vec3(0,0,-.08f));drain(160);c.melee();advance(.65f);
    check("eight-centimetre approach permits animated damage before the old recovery expires",healthSame(hid,15)&&h.pvpm.t-arrivedAt<1.2f);
    check("duplicate immediate claw reports cannot repeat damage",!h.pvpDamage(cid,hid,85,false,c.player.pos,-2)&&healthSame(hid,15));
    setup();advance(1.3f);pressG(c);drain(400);advance(1.3f);
    pressG(c);drain(400);bool two=true;for(auto* peer:{&h,&c,&o})two&=peer->pvpm.find(cid)->infection.teleportUsed==2;
    check("both G charges replicate within one life",two&&actor->life==life);
    advance(1.3f);check("third teleport is rejected after recovery",!h.infectionTeleport(cid,epoch,life));
    Enemy form;form.creature=XC_CHOIR;form.teleportForm=true;form.alive=true;
    std::vector<Vertex> headIdle,headStrike;std::vector<uint32_t> topology;
    bool sculpt=extractionSampleImported(form,1,headIdle,&topology);form.atkKind=1;form.tele=.75f;sculpt&=extractionSampleImported(form,1,headStrike);
    check("replacement sculpted head retains animated geometry",sculpt&&headIdle.size()>5000&&topology.size()>25000&&headIdle.size()==headStrike.size());
    setup({0,0,-INFECTION_TELEPORT_RANGE-.01f});check("outside 8.125 metres is rejected without spending a charge",!h.infectionTeleport(cid,epoch,life)&&!actor->infection.teleportUsed);
    setup({0,0,-INFECTION_TELEPORT_RANGE});check("exactly 8.125 metres is accepted",h.infectionTeleport(cid,epoch,life));
    check("host holds the destination until its owner acknowledges",!h.infectionTeleportPoseAllowed(cid));drain(500);
    setup({0,1.2f,-4});check("a jumping human can still be targeted with a safe grounded destination",h.infectionTeleport(cid,epoch,life)&&std::fabs(actor->infection.teleportPos.y)<.02f);drain(350);
    setup();h.colliders.push_back({{-7,0,-7.5f},{7,6,3}});h.buildCollisionGrid();
    check("blocked rear space rejects safely and preserves charge",!h.infectionTeleport(cid,epoch,life)&&!actor->infection.teleportUsed);emptyLane();
    setup();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-3.6f},{4,4,-3.4f}});g->buildCollisionGrid();}
    const bool sided=h.infectionTeleport(cid,epoch,life);const Vec3 side=actor->infection.teleportPos;
    check("a wall protecting the rear selects a clear side at the same short distance",sided&&std::fabs(side.x-h.player.pos.x)>1.8f&&std::fabs(side.z-h.player.pos.z)<.15f&&std::fabs(length(side-h.player.pos)-1.9f)<.02f);drain(350);emptyLane();
    setup();MeshBuilder meshes[MAT_COUNT];
    meshes[MAT_CONCRETE].addBox({0,2,-3.5f},{8,5,.15f},{1,1,1});
    meshes[MAT_CONCRETE].addBox({-.6f,2,-4},{.15f,5,3},{1,1,1});
    meshes[MAT_CONCRETE].addBox({.6f,2,-4},{.15f,5,3},{1,1,1});h.buildBallisticWorld(meshes,MAT_COUNT);
    check("rendered walls cannot separate any destination from the human",!h.infectionTeleport(cid,epoch,life));emptyLane();
    setup();h.colliders.push_back({{-7,1.5f,-7.5f},{7,1.7f,3}});h.buildCollisionGrid();
    check("low ceilings reject all unsafe rear candidates",!h.infectionTeleport(cid,epoch,life));emptyLane();
    setup();h.trav.addSafetyFloor(-7,-7.5f,7,3,.2f);
    check("kill volumes cannot be selected as a destination",!h.infectionTeleport(cid,epoch,life));emptyLane();
    setup();advance(1.3f);for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,180+g->net.myId());
    pressG(c);drain(1800);const Vec3 lossDestination=actor->infection.teleportPos;advance(.5f);
    check("packet loss duplication and old moving poses do not undo a teleport",actor->infection.teleportUsed==1&&h.infectionTeleportPoseAllowed(cid)&&length(c.player.pos-lossDestination)<.04f&&length(h.pvpm.find(cid)->pos-lossDestination)<.04f);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("teleport destination warning target and time round-trip",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded)&&decoded.pl[1].infection.teleportSerial==actor->infection.teleportSerial&&length(decoded.pl[1].infection.teleportPos-lossDestination)<.03f);
    auto saturated=snapshot;saturated.infection.playersAtStart=8;
    while(saturated.pl.size()<8){auto p=snapshot.pl[1];p.id=int(saturated.pl.size())+1;saturated.pl.push_back(p);}
    for(auto& p:saturated.pl){p.infection.teleportSerial=actor->infection.teleportSerial;p.infection.teleportLife=p.life;p.infection.teleportTarget=hid;p.infection.teleportAt=saturated.t;p.infection.teleportPos={-123.45f,12.34f,987.65f};p.infection.teleportWarn={-120,12,987};p.infection.flaresUsed=3;for(auto& flare:p.infection.flares){flare.born=saturated.t-1;flare.flight=.7f;flare.arc=1;flare.start={-123.45f,12.34f,987.65f};flare.end={-120,12,987};}}
    const auto crowded=pvpEncodeState(saturated);const auto packets=netPvpPackets(crowded);NetPvpAssembly assembly;std::string reassembled;
    for(auto i=packets.rbegin();i!=packets.rend();++i)assembly.push(i->c_str(),1,reassembled);
    check("eight players with teleport history and all flares fit and reassemble",crowded.size()<=7200&&!packets.empty()&&reassembled==crowded&&pvpDecodeState(crowded.c_str(),decoded));
    snapshot.pl[1].infection.teleportLife=snapshot.pl[1].life+1;
    check("future-life teleport snapshots are rejected",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    check("stale teleport acknowledgements cannot release a new life",!h.infectionTeleportAck(cid,epoch-1,life,actor->infection.teleportSerial,c.net.localMoveSequence())&&!h.infectionTeleportAck(cid,epoch,life-1,actor->infection.teleportSerial,c.net.localMoveSequence()));
    h.audio.initOffline(false,false);h.audio.setMasterVolume(1);h.audio.setSfxVolume(1);h.audio.setVoiceVolume(1);h.audio.resetVoices();
    h.infectionTeleportSeen.clear();const auto particles=h.fx.ps.size();h.infectionTeleportEffects();const auto once=h.fx.ps.size();h.infectionTeleportEffects();
    check("warning smoke spawns around the human and arrival once only",once>=particles+40&&h.fx.ps.size()==once);
    std::vector<short> pcm(44100*3*2);h.audio.renderOffline(pcm.data(),44100*3);int peak=0,clipped=0;for(short s:pcm){peak=std::max(peak,std::abs(int(s)));clipped+=std::abs(int(s))>=32760;}
    check("recorded positional horror cue renders audible non-clipping audio",h.audio.isSampled(SND_INFECTION_SCREAM)&&peak>500&&clipped<100);h.audio.shutdown();
    // Recharge uses the host's match clock; no client claim grants a second use.
    auto& vision=h.pvpm.find(hid)->infection;vision.visionUsed=0;vision.visionUntil=vision.gearReady=0;vision.gearRequest=0;
    const float usedAt=h.pvpm.t;
    check("night vision activates for three seconds",h.infectionUseGear(hid,h.pvpm.find(hid)->life,'N',1)&&h.infectionNightVisionActive()&&std::fabs(infectionVisionCooldown(vision,h.pvpm.t)-30)<.01f);
    h.pvpm.t=usedAt+3;check("night vision ends after three seconds with twenty-seven seconds to recharge",!h.infectionNightVisionActive()&&std::fabs(infectionVisionCooldown(vision,h.pvpm.t)-27)<.01f);
    h.pvpm.t=usedAt+29.99f;check("early recharge request is rejected",!h.infectionUseGear(hid,h.pvpm.find(hid)->life,'N',2));
    h.pvpm.t=usedAt+30;check("night vision reactivates at thirty seconds",h.infectionUseGear(hid,h.pvpm.find(hid)->life,'N',3)&&std::fabs(vision.visionUntil-h.pvpm.t-3)<.01f);
    check("duplicate activation cannot extend vision",!h.infectionUseGear(hid,h.pvpm.find(hid)->life,'N',3));
    h.infectionBroadcastState();drain(300);
    check("charge deadline is identical on every peer",std::fabs(c.pvpm.find(hid)->infection.visionUntil-vision.visionUntil)<.11f&&std::fabs(o.pvpm.find(hid)->infection.visionUntil-vision.visionUntil)<.11f);
    o.infectionGear=1;pressG(o);drain(400);
    check("remote human G receives host-authorized rechargeable vision",o.infectionNightVisionActive()&&h.pvpm.find(oid)->infection.visionUsed==1);
    check("human can kill the teleported zombie",h.pvpDamage(hid,cid,500,false,h.player.pos,W_M4)&&!h.pvpm.find(cid)->alive);advance(3.f);actor=h.pvpm.find(cid);
    check("infected respawn restores two teleports with a new life",actor->alive&&actor->life>life&&actor->infection.kind==INFECTION_TELEPORTER&&actor->infection.teleportUsed==0&&h.infectionTeleportPoseAllowed(cid));
    h.infectionPreference=INFECTION_TELEPORTER;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid,oid};advance(10.5f);emptyLane();
    place(h,{});place(c,{0,0,-4});place(o,{22,0,-22});drain(230);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    const int hostLife=h.pvpm.find(hid)->life;pressG(h);drain(450);
    const auto& teleport=h.pvpm.find(hid)->infection;
    check("host-local G teleports without respawning and replicates to clients",teleport.teleportUsed==1&&h.pvpm.find(hid)->life==hostLife&&length(h.player.pos-teleport.teleportPos)<.03f&&c.pvpm.find(hid)->infection.teleportSerial==teleport.teleportSerial);
    h.pvpStart(PVP_INFECTION);drain(400);advance(.1f);bool fresh=true;
    for(const auto& p:h.pvpm.pl)fresh&=p.infection.teleportUsed==0&&p.infection.teleportSerial==0&&p.infection.visionUsed==0;
    check("new round resets teleport charges cues and vision recharge",fresh&&h.infectionTeleportPending.empty());
    cleanup();logLine("[infection-teleporter] summary %d passed %d failed",passed,failed);return failed;
}
