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

int runInfectionKnightmareTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-knightmare] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;
    const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real host binds",h.net.host(0,false,map->id,"KNIGHT_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","KNIGHT_CLIENT");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","KNIGHT_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three peers handshake",joined);if(!joined){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(180);};
    c.infectionPreference=INFECTION_KNIGHTMARE;
    h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);
    auto emptyLane=[&](){for(auto* g:{&h,&c,&o}){g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->colliders.push_back({{-100,-2,-100},{100,0,100}});g->buildCollisionGrid();}};emptyLane();
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};

    auto tower=[&](){emptyLane();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-3,0,-12},{3,12,-8}});g->buildCollisionGrid();}};tower();
    auto setup=[&](){place(c,{});c.player.pitch=.815f;place(h,{0,12,-10});place(o,{22,0,-22});drain(230);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;};
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.clearGameplayInput();};
    auto agree=[&](float hp){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(hid)->health-hp)>.05f)return false;return true;};
    setup();const int life=h.pvpm.find(cid)->life,epoch=h.pvpm.epoch;
    check("seventh class preference reaches every peer",h.pvpm.find(cid)->infection.kind==INFECTION_KNIGHTMARE&&c.pvpm.find(cid)->infection.kind==INFECTION_KNIGHTMARE&&o.pvpm.find(cid)->infection.kind==INFECTION_KNIGHTMARE);
    g_set.infectedClass=INFECTION_KNIGHTMARE;settingsSaveTo("knightmare-settings-test.cfg");g_set.infectedClass=0;settingsLoadFrom("knightmare-settings-test.cfg");std::remove("knightmare-settings-test.cfg");check("Knightmare preference persists in settings",g_set.infectedClass==INFECTION_KNIGHTMARE);
    check("humans and stale life or epoch cannot fire a grapple",!h.infectionGrappleAction(hid,epoch,h.pvpm.find(hid)->life,0,815)&&!h.infectionGrappleAction(cid,epoch-1,life,0,815)&&!h.infectionGrappleAction(cid,epoch,life-1,0,815));
    check("empty sky does not spend cooldown",!h.infectionGrappleAction(cid,epoch,life,0,1500)&&h.pvpm.find(cid)->infection.grapple.serial==0);
    pressG(c);drain(500);const auto first=h.pvpm.find(cid)->infection.grapple;
    check("G attaches to the tower and identifies a clear roof edge",first.serial==1&&first.ledge&&std::fabs(first.landing.y-12.04f)<.05f&&h.infectionGrappleActive(cid));
    check("host owner and observer agree on tether and 80 percent faster recharge",c.infectionGrappleActive(cid)&&o.infectionGrappleActive(cid)&&length(c.pvpm.find(cid)->infection.grapple.anchor-first.anchor)<.03f&&std::fabs(first.ready-first.at-INFECTION_GRAPPLE_RECHARGE)<.01f);
    check("repeat activation cannot spam ropes",!h.infectionGrappleAction(cid,epoch,life,0,815)&&h.pvpm.find(cid)->infection.grapple.serial==1);
    float apex=0;bool clear=true;
    // Sample the faster arrival before the unchanged three-second ambush expires.
    for(int i=0;i<60;++i){advance(.02f);apex=std::max(apex,c.player.pos.y);clear&=!c.circleBlocked(c.player.pos.x,c.player.pos.z,c.player.pos.y+.02f,.35f,1.76f,0);}
    advance(.1f);
    logLine("[infection-knightmare] roof position %.3f %.3f %.3f apex %.3f active=%d",c.player.pos.x,c.player.pos.y,c.player.pos.z,apex,c.infectionGrappleActive(cid));
    check("real owner movement reaches the twelve-metre roof",c.player.pos.y>11.95f&&c.player.pos.z< -8.35f&&c.player.pos.z> -12&&c.player.onGround);
    check("every swept hull step stays outside the tower walls",clear&&apex<15.f);
    check("rope movement never applies automatic melee damage",agree(100));
    check("moving body agrees across host and observer",length(h.pvpm.find(cid)->pos-c.player.pos)<.15f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-c.player.pos)<.25f);
    c.player.yaw=c.player.pitch=0;c.melee();advance(.7f);check("animated roof ambush deals 60 damage on all peers",agree(40));
    advance(1);setup();h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);
    pressG(c);drain(450);check("recharge permits another use without ammo charges",h.pvpm.find(cid)->infection.grapple.serial==2&&c.infectionGrappleActive(cid));
    check("a delayed release cannot cancel a newer rope",!h.infectionFieldAction(cid,epoch,life,'U',0,0,1)&&h.infectionGrappleActive(cid));
    c.keys[g_set.key[ACT_RIGHT]]=true;advance(.24f);c.keys[g_set.key[ACT_RIGHT]]=false;
    check("lateral input steers the swinging body",c.player.pos.x>.45f&&c.player.pos.y>1);
    c.pressed[g_set.key[ACT_JUMP]]=true;c.updatePlayer(.02f);c.clearGameplayInput();drain(350);
    check("Space releases the rope on every peer without resetting cooldown",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid)&&c.pvpm.find(cid)->infection.grapple.until==0&&!h.infectionGrappleAction(cid,epoch,life,0,815));
    advance(5);setup();for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,808+g->net.myId());
    pressG(c);drain(1400);advance(.2f);
    check("loss and duplicate packets preserve one tether activation",h.pvpm.find(cid)->infection.grapple.serial==3&&c.infectionGrappleActive(cid)&&o.infectionGrappleActive(cid)&&c.player.pos.y>1);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    emptyLane();place(h,{15,0,-15});advance(.2f);check("destroying the attached roof releases the rope",!h.infectionGrappleActive(cid));
    advance(5);tower();setup();
    // A ceiling anchor is allowed, but the capsule must stop below its underside.
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,4,-7},{4,4.25f,2}});g->buildCollisionGrid();}
    c.player.pitch=1.25f;pressG(c);drain(400);float ceilingApex=0;
    for(int i=0;i<110;++i){advance(.02f);ceilingApex=std::max(ceilingApex,c.player.pos.y);}
    check("ceiling grapples cannot drive the head through solid geometry",ceilingApex<=2.22f);
    advance(5);emptyLane();place(c,{});drain(250);
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-3,0,-104},{3,40,-100}});g->buildCollisionGrid();}
    check("surfaces beyond ninety-six metres cannot attach",!h.infectionGrappleAction(cid,epoch,life,0,300));
    auto snapshot=h.pvpm.snapshot();PvpSnapshot decoded;
    check("rope anchor life cooldown and landing round-trip",pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded)&&decoded.pl[1].infection.grapple.serial==h.pvpm.find(cid)->infection.grapple.serial);
    auto saturated=snapshot;saturated.infection.playersAtStart=8;
    while(saturated.pl.size()<8){auto p=snapshot.pl[1];p.id=int(saturated.pl.size())+1;saturated.pl.push_back(p);}
    for(auto& p:saturated.pl){
        auto& stats=p.infection;stats.grapple=h.pvpm.find(cid)->infection.grapple;stats.grapple.life=p.life;
        stats.teleportSerial=1;stats.teleportLife=p.life;stats.teleportTarget=hid;stats.teleportAt=saturated.t;
        stats.teleportPos={-123.45f,12.34f,987.65f};stats.teleportWarn={-120,12,987};stats.flaresUsed=3;
        for(auto& flare:stats.flares){flare.born=saturated.t-1;flare.flight=.7f;flare.arc=1;flare.start={-123.45f,12.34f,987.65f};flare.end={-120,12,987};}
    }
    const auto crowded=pvpEncodeState(saturated);const auto packets=netPvpPackets(crowded);NetPvpAssembly assembly;std::string reassembled;
    for(auto i=packets.rbegin();i!=packets.rend();++i)assembly.push(i->c_str(),1,reassembled);
    check("eight players with ropes teleport history and all flares fit and reassemble",crowded.size()<=7200&&!packets.empty()&&reassembled==crowded&&pvpDecodeState(crowded.c_str(),decoded));
    snapshot.pl[1].infection.grapple.life=life+1;check("future-life rope snapshots are rejected",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    snapshot=h.pvpm.snapshot();snapshot.pl[1].infection.grapple.normal={};check("invalid rope normals are rejected",!pvpDecodeState(pvpEncodeState(snapshot).c_str(),decoded));
    Enemy actor;actor.creature=XC_HUNTER;actor.knightmareForm=true;actor.alive=true;actor.seed=171;
    std::vector<Vertex> idle,swing,dead;std::vector<uint32_t> indices;
    bool mesh=extractionSampleImported(actor,1,idle,&indices);actor.flightPose=1;mesh&=extractionSampleImported(actor,1,swing);actor.alive=false;actor.deathTime=1.5f;mesh&=extractionSampleImported(actor,1,dead);
    int glow=0,cloth=0;bool finite=true;float deformation=0;
    for(size_t i=0;i<idle.size();++i){glow+=idle[i].uv.x>.75f&&idle[i].uv.y>.90f;cloth+=idle[i].uv.x<.5f&&idle[i].uv.y>.68f;finite&=std::isfinite(length2(swing[i].pos))&&std::isfinite(length2(dead[i].normal));deformation=std::max(deformation,length(idle[i].pos-swing[i].pos));}
    check("real black hood cape eyes and grin retain animated meshes",mesh&&indices.size()>20000&&glow>300&&cloth>900&&finite&&deformation>.05f);
    check("red face is visible at fifty metres and dark beyond",infectionKnightmareGlow(2)==1&&infectionKnightmareGlow(35)>.35f&&infectionKnightmareGlow(50)>.3f&&infectionKnightmareGlow(50.01f)==0&&infectionKnightmareGlow(100)==0);
    emptyLane();place(h,{20,0,-20});place(c,{0,40,0});place(o,{22,0,-22});drain(200);
    const float beforeFall=c.player.health;advance(4.f);
    check("Knightmare survives a forty-metre fall without any recent grapple",c.player.onGround&&std::fabs(c.player.health-beforeFall)<.01f&&h.pvpm.find(cid)->alive);
    check("falling produces no splash or landing damage",agree(100));
    place(h,{});place(c,{0,1.9f,0});c.player.pitch=-1.52f;drain(200);c.melee();
    for(int i=0;i<35;++i){c.gameTime+=.02f;h.pvpm.t+=.02f;c.updateWeapons(.02f);c.netPushLocal();drain(3);}drain(200);
    check("Knightmare downward clicked claws deal exactly 55 damage",agree(45));
    emptyLane();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-3,0,-16},{3,32,-12}});g->buildCollisionGrid();}
    place(h,{20,0,-20});place(o,{22,0,-22});place(c,{});c.player.pitch=1.1f;drain(250);
    pressG(c);advance(4.8f);
    check("extended grapple reaches and lands on a thirty-two-metre building",c.player.onGround&&c.player.pos.y>31.95f&&c.player.pos.z< -12.35f);
    h.pvpDamage(hid,cid,1000,false,h.player.pos,W_M4);advance(3);check("death ends rope and respawn preserves Knightmare preference",h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->life>life&&h.pvpm.find(cid)->infection.kind==INFECTION_KNIGHTMARE&&!c.infectionGrappleActive(cid));
    check("old-life release cannot alter respawned player",!h.infectionGrappleAction(cid,epoch,life,0,0,true));
    // Exercise moving anchors through actual G input, owner movement, reliable
    // mode requests, and three independent UDP replicas.
    auto readyForHook=[&](Vec3 human=Vec3(0,0,-14)) {
        if(h.infectionGrappleActive(cid))h.infectionGrappleAction(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,0,0,true);
        advance(3.f);emptyLane();place(c,{});place(h,human);place(o,{22,0,-22});drain(250);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
        h.pvpm.find(hid)->health=100;h.pvpSyncVitals(hid);c.player.pitch=-.02f;
    };
    readyForHook();pressG(c);drain(450);
    const int humanSerial=h.pvpm.find(cid)->infection.grapple.serial;
    bool humanReplicas=true;
    for(auto* g:{&h,&c,&o}){const auto& hook=g->pvpm.find(cid)->infection.grapple;humanReplicas&=g->infectionGrappleActive(cid)&&hook.target==hid&&hook.targetLife==h.pvpm.find(hid)->life;}
    check("remote G hooks the aimed human body and replicates its identity and life",humanReplicas);
    auto humanState=h.pvpm.snapshot();
    check("moving human anchors round-trip with a bounded body height",pvpDecodeState(pvpEncodeState(humanState).c_str(),decoded)&&decoded.pl[1].infection.grapple.target==hid&&decoded.pl[1].infection.grapple.targetHeight>=.36f);
    humanState.pl[1].infection.grapple.target=cid;
    check("self-targeted grapple snapshots are rejected",!pvpDecodeState(pvpEncodeState(humanState).c_str(),decoded));
    humanState=h.pvpm.snapshot();humanState.pl[1].infection.grapple.targetHeight=5;
    check("invalid body attachment offsets are rejected",!pvpDecodeState(pvpEncodeState(humanState).c_str(),decoded));
    h.keys[g_set.key[ACT_RIGHT]]=true;advance(.2f);h.keys[g_set.key[ACT_RIGHT]]=false;drain(250);
    Vec3 hostAnchor,ownerAnchor,observerAnchor;
    const bool follows=h.infectionGrappleAnchor(h.pvpm.find(cid)->infection.grapple,hostAnchor)&&
        c.infectionGrappleAnchor(c.pvpm.find(cid)->infection.grapple,ownerAnchor,true)&&
        o.infectionGrappleAnchor(o.pvpm.find(cid)->infection.grapple,observerAnchor,true);
    check("the rope follows the moving human on host owner and observer",follows&&h.player.pos.x>.5f&&std::fabs(hostAnchor.x-h.player.pos.x)<.02f&&length(ownerAnchor-hostAnchor)<.25f&&length(observerAnchor-hostAnchor)<.25f&&c.player.pos.z< -1);
    for(int tick=0;tick<65;++tick) {
        for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);
        if(tick%10==0)logLine("[infection-knightmare] reel tick=%d time=%.2f/%.2f active=%d/%d serial=%d/%d released=%d body=(%.2f %.2f %.2f) target=(%.2f %.2f %.2f) rendered=(%.2f %.2f %.2f) vel=(%.2f %.2f %.2f)",tick,h.pvpm.t,c.pvpm.t,h.infectionGrappleActive(cid),c.infectionGrappleActive(cid),h.pvpm.find(cid)->infection.grapple.serial,c.pvpm.find(cid)->infection.grapple.serial,c.infectionGrappleReleased,c.player.pos.x,c.player.pos.y,c.player.pos.z,h.player.pos.x,h.player.pos.y,h.player.pos.z,c.net.findById(hid)->rx,c.net.findById(hid)->ry,c.net.findById(hid)->rz,c.player.vel.x,c.player.vel.y,c.player.vel.z);
    }
    drain(180);const float close=length(c.player.pos-h.player.pos);
    logLine("[infection-knightmare] human reel distance=%.3f travel=%.3f ambush=%.3f body=(%.2f %.2f %.2f) target=(%.2f %.2f %.2f)",close,h.pvpm.find(cid)->infection.grapple.travel,h.pvpm.find(cid)->infection.ambushUntil-h.pvpm.t,c.player.pos.x,c.player.pos.y,c.player.pos.z,h.player.pos.x,h.player.pos.y,h.player.pos.z);
    check("the moving-body winch closes fourteen metres rapidly without overlap or automatic damage",close>.72f&&close<1.65f&&agree(100)&&h.pvpm.find(cid)->infection.grapple.serial==humanSerial);
    check("batched movement packets still earn an ambush after a human grapple",h.pvpm.find(cid)->infection.grapple.travel>=1.5f&&h.pvpm.find(cid)->infection.ambushUntil>h.pvpm.t);
    Vec3 aim=h.player.pos-c.player.pos;c.player.yaw=std::atan2(-aim.x,-aim.z);c.player.pitch=0;c.melee();advance(.65f);
    logLine("[infection-knightmare] hook melee kind=%d hp=%.1f/%.1f/%.1f time=%.2f next=%.2f timer=%.2f struck=%d hostBody=(%.2f %.2f %.2f) ownerBody=(%.2f %.2f %.2f)",h.pvpm.find(cid)->infection.kind,h.pvpm.find(hid)->health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health,h.pvpm.t,h.pvpm.find(cid)->infection.nextStrike,c.meleeTimer,c.meleeStruck,h.pvpm.find(cid)->pos.x,h.pvpm.find(cid)->pos.y,h.pvpm.find(cid)->pos.z,c.player.pos.x,c.player.pos.y,c.player.pos.z);
    check("clicked ambush claws after the reel deal 60 damage on all peers",agree(40));
    readyForHook();
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-8},{4,5,-7}});g->buildCollisionGrid();}
    pressG(c);drain(350);
    check("a wall in front of a human wins the hook ray",h.infectionGrappleActive(cid)&&h.pvpm.find(cid)->infection.grapple.target==0);
    readyForHook();pressG(c);drain(350);
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-8},{4,5,-7}});g->buildCollisionGrid();}
    advance(.1f);check("new solid cover breaks a human tether on every peer",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    readyForHook();c.player.pitch=-.4f;pressG(c);drain(350);
    check("ground surfaces are valid hooks instead of silently failing",h.infectionGrappleActive(cid)&&h.pvpm.find(cid)->infection.grapple.target==0&&h.pvpm.find(cid)->infection.grapple.normal.y>.65f);
    advance(.65f);check("ground hooks keep the collision capsule above the floor",c.player.pos.y>=0&&!c.circleBlocked(c.player.pos.x,c.player.pos.z,c.player.pos.y+.02f,.35f,1.76f,0));
    readyForHook({20,0,-20});
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-1,0,-6},{1,.8f,-4}});g->buildCollisionGrid();}
    c.player.pitch=-.2f;pressG(c);drain(350);
    check("low map props accept hooks below the old wall-height restriction",h.infectionGrappleActive(cid)&&h.pvpm.find(cid)->infection.grapple.anchor.y<1.2f);
    readyForHook();for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,900+g->net.myId());
    const int beforeHuman=h.pvpm.find(cid)->infection.grapple.serial;pressG(c);drain(1500);
    check("loss and duplicate delivery create one human tether",h.pvpm.find(cid)->infection.grapple.serial==beforeHuman+1&&c.pvpm.find(cid)->infection.grapple.target==hid&&o.pvpm.find(cid)->infection.grapple.target==hid);
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    const float hookAt=h.pvpm.find(cid)->infection.grapple.at;
    h.infectionGrappleAction(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,0,0,true);drain(200);
    h.pvpm.t=hookAt+INFECTION_GRAPPLE_RECHARGE-.01f;
    const bool early=!h.infectionGrappleAction(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,0,-20);
    h.pvpm.t=hookAt+INFECTION_GRAPPLE_RECHARGE;
    check("a new hook is rejected before but accepted exactly at the faster recharge",early&&h.infectionGrappleAction(cid,h.pvpm.epoch,h.pvpm.find(cid)->life,0,-20));drain(250);
    auto* human=h.pvpm.find(hid);const int humanLife=human->life;human->life++;
    h.infectionGrappleUpdate();check("a new target life cannot inherit an old body tether",!h.infectionGrappleActive(cid));human->life=humanLife;
    readyForHook();pressG(c);drain(350);human=h.pvpm.find(hid);human->connected=false;h.infectionGrappleUpdate();
    check("target disconnection releases the hook",!h.infectionGrappleActive(cid));human->connected=true;
    readyForHook();pressG(c);drain(350);human=h.pvpm.find(hid);human->alive=false;h.infectionGrappleUpdate();
    check("a dead human cannot remain a tether anchor",!h.infectionGrappleActive(cid));human->alive=true;
    readyForHook();pressG(c);drain(350);human=h.pvpm.find(hid);human->team=INFECTION_INFECTED;h.infectionGrappleUpdate();
    check("conversion immediately detaches the formerly human target",!h.infectionGrappleActive(cid));human->team=INFECTION_SURVIVOR;
    h.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={cid,oid};advance(10.5f);tower();
    place(h,{});h.player.pitch=.815f;place(c,{0,12,-10});place(o,{22,0,-22});drain(250);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    pressG(h);advance(.2f);check("host-local grapple lifts and replicates to both clients",h.infectionGrappleActive(hid)&&h.player.pos.y>3&&c.infectionGrappleActive(hid)&&o.infectionGrappleActive(hid));
    h.infectionGrappleInput(true);drain(300);check("Space releases a host-local tether",!h.infectionGrappleActive(hid)&&!c.infectionGrappleActive(hid));
    advance(3);emptyLane();place(h,{});place(c,{0,0,-12});place(o,{22,0,-22});drain(250);h.player.pitch=-.02f;
    pressG(h);advance(.2f);check("host-local G hooks a remote human and starts the same fast reel",h.pvpm.find(hid)->infection.grapple.target==cid&&h.player.pos.z< -1&&c.infectionGrappleActive(hid)&&o.infectionGrappleActive(hid));
    h.pvpStart(PVP_INFECTION);drain(400);advance(.1f);bool reset=true;for(const auto& p:h.pvpm.pl)reset&=p.infection.grapple.serial==0&&p.infection.grapple.ready==0;
    check("new round clears all rope state and cooldowns",reset&&h.infectionGrappleHeard.empty());
    cleanup();logLine("[infection-knightmare] summary %d passed %d failed",passed,failed);return failed;
}
