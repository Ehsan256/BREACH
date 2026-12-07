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
#include "level_kit.h"
#include "level_christmas.h"
#include "level_christmas_structures.h"
#include "christmas_structure.h"
#include "extraction_assets.h"
#include "net_pvp_snapshot.h"
#include <memory>
#include <cmath>

int runInfectionWindowTests(Game&) {
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[infection-window] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("host binds a real UDP socket",h.net.host(0,false,map->id,"WINDOW_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","WINDOW_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","WINDOW_OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;check("three independent peers join",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(160);};
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionFieldInput();g.clearGameplayInput();if(g.infectionFrameControl.tapUntil>0){g.gameTime=g.infectionFrameControl.tapUntil+.001f;g.infectionFrameUpdate();}};
    auto room=[&](bool glass=false,float lintel=2.8f){for(auto* g:{&h,&c,&o}){
        g->colliders.clear();g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();
        g->colliders={{{-110,-2,-110},{110,0,110}},{{-4,0,-8.4f},{4,1.2f,-8}},{{-4,lintel,-8.4f},{4,8,-8}},
            {{-4,1.2f,-8.4f},{-1.2f,lintel,-8}},{{1.2f,1.2f,-8.4f},{4,lintel,-8}},{{-4,0,-15},{4,8,-14.6f}},{{-4,7.8f,-15},{4,8,-8}}};
        if(glass)g->colliders.push_back({{-1.2f,1.2f,-8.3f},{1.2f,lintel,-8.1f}});
        g->buildCollisionGrid();
    }};
    c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);room();
    place(c,{});place(h,{20,0,-20});place(o,{22,0,-20});drain(250);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(cid)->life;
    c.player.pitch=.06f;pressG(c);drain(400);
    const auto route=h.pvpm.find(cid)->infection.grapple;
    check("aiming into a real window creates an entry route",route.window&&route.serial==1&&route.entry.z> -8&&route.exit.z< -8.4f);
    check("window path survives LAN snapshot on owner and observer",c.pvpm.find(cid)->infection.grapple.window&&o.pvpm.find(cid)->infection.grapple.window&&length(c.pvpm.find(cid)->infection.grapple.exit-route.exit)<.03f);
    auto crowded=h.pvpm.snapshot();PvpSnapshot decoded;
    while(crowded.pl.size()<8){auto player=crowded.pl[1];player.id=int(crowded.pl.size())+1;crowded.pl.push_back(player);}
    crowded.infection.playersAtStart=8;
    for(auto& player:crowded.pl){
        auto& f=player.infection;f.grapple=route;f.grapple.life=player.life;
        f.teleportSerial=1;f.teleportLife=player.life;f.teleportTarget=player.id==1?2:1;f.teleportAt=crowded.t;
        f.teleportPos={-123.45f,12.34f,987.65f};f.teleportWarn={-120,12,987};f.flaresUsed=3;
        for(auto& flare:f.flares){flare.born=crowded.t-1;flare.flight=.7f;flare.arc=1;flare.start={-123.45f,12.34f,987.65f};flare.end={-120,12,987};}
    }
    const auto wire=pvpEncodeState(crowded);const auto packets=netPvpPackets(wire);NetPvpAssembly assembly;std::string rebuilt;
    for(auto i=packets.rbegin();i!=packets.rend();++i)assembly.push(i->c_str(),1,rebuilt);
    check("eight window routes plus teleport and flare history fit and reassemble",wire.size()<=7200&&!packets.empty()&&rebuilt==wire&&pvpDecodeState(wire.c_str(),decoded));
    bool safe=true,tucked=false;for(int i=0;i<220;++i){advance(.02f);const bool tuck=c.infectionGrappleTucked(cid);tucked|=tuck;safe&=!c.circleBlocked(c.player.pos.x,c.player.pos.z,c.player.pos.y+.02f,tuck?.29f:.35f,tuck?1.13f:c.player.crouched?1.23f:1.78f,0);}
    logLine("[infection-window] vault end %.3f %.3f %.3f phase=%d",c.player.pos.x,c.player.pos.y,c.player.pos.z,c.infectionGrappleWindowPhase);
    check("real owner enters the room and lands beyond the sill",c.player.pos.z< -8.8f&&c.player.pos.z> -13&&c.player.onGround);
    check("window movement uses a tucked hull without crossing solid walls",safe&&tucked);
    check("owner position converges on host and observer",length(h.pvpm.find(cid)->pos-c.player.pos)<.2f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-c.player.pos)<.3f);
    check("traversal ends its rope",!h.infectionGrappleActive(cid));
    InfectionGrapple candidate;const Vec3 eye(0,1.5f,0),dir=normalize(Vec3(0,.06f,-1));
    room(true);check("solid glass rejects window entry",!h.infectionGrappleWindow(eye,dir,96,candidate));
    room(false,2.25f);check("too-small opening cannot squeeze a body through",!h.infectionGrappleWindow(eye,dir,96,candidate));
    room();check("reopened geometry is immediately usable",h.infectionGrappleWindow(eye,dir,96,candidate));
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-1,0,-10},{1,4,-8.45f}});g->buildCollisionGrid();}
    check("blocked interior refuses the route",!h.infectionGrappleWindow(eye,dir,96,candidate));
    room();advance(5);place(c,{});drain(200);c.player.pitch=.06f;pressG(c);drain(250);
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-1.2f,1.2f,-8.3f},{1.2f,2.8f,-8.1f}});g->buildCollisionGrid();}
    advance(.1f);check("closing an opening cancels the active vault on all peers",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    // Long range, tree-to-human retargeting and live damage. Cylindrical trunks
    // use the same narrow AABB collision contract as the authored map trees.
    for(auto* g:{&h,&c,&o}){g->colliders={{{-110,-2,-110},{110,0,110}},{{-.3f,0,-72.3f},{.3f,24,-71.7f}}};g->buildCollisionGrid();}
    advance(4);place(c,{});place(h,{4,0,-12});place(o,{20,0,-20});c.player.pitch=.13f;drain(250);pressG(c);drain(400);
    check("a tree trunk beyond the former range can anchor at 72 metres",h.infectionGrappleActive(cid)&&!h.pvpm.find(cid)->infection.grapple.target&&h.pvpm.find(cid)->infection.grapple.anchor.z< -70);
    advance(3);const Vec3 aim=h.player.pos+Vec3(0,.9f,0)-(c.player.pos+Vec3(0,1.5f,0));c.player.yaw=std::atan2(-aim.x,-aim.z);c.player.pitch=std::atan2(aim.y,std::sqrt(aim.x*aim.x+aim.z*aim.z));
    const int serial=h.pvpm.find(cid)->infection.grapple.serial;pressG(c);drain(400);
    check("G re-hooks a human mid-swing after cooldown",h.pvpm.find(cid)->infection.grapple.serial==serial+1&&h.pvpm.find(cid)->infection.grapple.target==hid&&c.infectionGrappleActive(cid));
    check("duplicate old re-hook request cannot replace the new rope",!h.infectionFieldAction(cid,epoch,life,'K',0,0,serial));
    const float hp=h.pvpm.find(cid)->health;
    const Vec3 shot=c.player.pos+Vec3(0,1.f,0)-h.cameraPos();h.player.yaw=std::atan2(-shot.x,-shot.z);h.player.pitch=std::atan2(shot.y,std::sqrt(shot.x*shot.x+shot.z*shot.z));
    h.curWeapon=W_M4;h.adsT=1;h.bloom=0;h.weapons[W_M4].mag=30;h.weapons[W_M4].cooldown=0;h.weapons[W_M4].reloading=false;h.netPushLocal();h.tryFire();drain(400);
    const float afterShot=h.pvpm.find(cid)->health;
    check("an actual human rifle shot hits during the active pull",afterShot<hp&&afterShot>0);
    bool same=true;for(auto* g:{&h,&c,&o})same&=std::fabs(g->pvpm.find(cid)->health-afterShot)<.01f;
    check("damage during swing converges on every health replica",same&&std::fabs(c.player.health-afterShot)<.01f);
    check("lethal human shot stops the swinging infected",h.pvpDamage(hid,cid,2000,false,h.player.pos,W_M4));drain(450);
    check("death cancels cable on owner and observer",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    advance(4);for(auto& p:h.pvpm.pl)p.protectUntil=0;
    const auto before=*h.pvpm.find(cid);const int tickets=h.pvpm.infection.ticketsUsed,localDeaths=c.netDeaths;
    h.pvpm.infection.respawnLimit=before.infection.respawnsUsed; // The living zombie has no combat respawns left.
    c.infectionPreference=INFECTION_SCREAMER;advance(.6f);drain(300);
    const auto* retiring=h.pvpm.find(cid);const float deadline=retiring->respawnAt;
    check("settings change retires the old body without a kill",!retiring->alive&&retiring->infection.redeploy&&retiring->deaths==before.deaths&&h.pvpm.find(hid)->kills==1);
    check("free redeploy works on the final life without a ticket or local death",retiring->infection.respawnsUsed==before.infection.respawnsUsed&&h.pvpm.infection.ticketsUsed==tickets&&c.netDeaths==localDeaths);
    check("duplicate class choice cannot extend the redeploy",h.infectionChooseClass(cid,epoch,before.life,INFECTION_SCREAMER)&&h.pvpm.find(cid)->respawnAt==deadline);
    check("pending lone infected counts as a participant",h.pvpm.infectionCount(INFECTION_INFECTED)==1&&!h.pvpm.over);
    advance(3);bool form=true;for(auto* g:{&h,&c,&o}){const auto* p=g->pvpm.find(cid);form&=p->alive&&p->life>before.life&&p->infection.kind==INFECTION_SCREAMER&&!p->infection.redeploy&&p->infection.screamUsed==0;}
    check("new life and class converge with fresh abilities",form);
    check("old-life selection cannot kill the new body",!h.infectionChooseClass(cid,epoch,before.life,INFECTION_RUNNER));
    const int newLife=h.pvpm.find(cid)->life;h.pvpm.infection.respawnLimit=h.pvpm.find(cid)->infection.respawnsUsed;h.pvpm.find(cid)->alive=false;h.pvpm.find(cid)->respawnAt=-1;
    check("class selection cannot revive an already exhausted zombie",h.infectionChooseClass(cid,epoch,newLife,INFECTION_RUNNER)&&!h.pvpm.find(cid)->alive&&h.pvpm.find(cid)->respawnAt<0);
    Enemy actor;actor.creature=XC_HUNTER;actor.knightmareForm=true;actor.alive=true;actor.windowPose=1;std::vector<Vertex> vertices;
    bool mesh=extractionSampleImported(actor,0,vertices);float top=0;for(auto& v:vertices)top=std::max(top,v.pos.y);
    logLine("[infection-window] vault mesh height %.3f",top);
    check("authored vault animation folds the entire model below the window header",mesh&&vertices.size()>10000&&top<1.25f);
    for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();}
    const auto* snow=mapDefByKey("frostlight_infected");check("snow is a distinct infection map without changing old ids",snow&&snow->id==33&&std::string(mapDef(30).key)=="christmas_valley"&&std::string(mapDef(31).key)=="cookie_land"&&std::string(mapDef(32).key)=="mp_shipment");
    if(snow) {
        h.mapIndex=snow->id;h.buildLevel();h.resetGame();h.state=ST_PLAY;
        check("standalone snow has real static buildings and no campaign gate",h.colliders.size()>300&&christmasPortalColliders().empty());
        bool spawns=true;for(const auto& p:snow->ffaSpawns){bool clear=!h.circleBlocked(p.x,p.z,p.y+.03f,.36f,1.8f,0);if(!clear)logLine("[infection-window] blocked snow spawn %.2f %.2f %.2f",p.x,p.y,p.z);spawns&=clear;}
        check("every authored snowy spawn has clear standing space",spawns&&snow->ffaSpawns.size()>=20);
        const Vec3 outside(20,3.5f,christmasZ(426));InfectionGrapple window;
        check("actual snowy house side window supports entry",h.infectionGrappleWindow(outside,{-1,0,0},96,window)&&window.window&&window.exit.x<12);
        check("new snow map supports infection and excludes Christmas campaign rules",infectionMapSupported(snow->id)&&pvpRulesForMap(snow->id)->supports(PVP_INFECTION)&&!pvpRulesForMap(snow->id)->supports(PVP_CHRISTMAS));
        h.mapIndex=christmasMapId();h.buildLevel();
        check("returning to Christmas restores its campaign gate",!christmasPortalColliders().empty());
    }
    cleanup();logLine("[infection-window] summary %d passed %d failed",pass,fail);return fail;
}
