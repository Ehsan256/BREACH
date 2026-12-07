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

int runInfectionFrameTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[frame] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* foundry=mapDefByKey("foundry");const auto* elm=mapDefByKey("nuketown");
    if(!foundry||!elm){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=foundry->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,foundry->id,"FRAME_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","PREY");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","OBSERVER");drain(450);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3;
    check("three independent peers handshake",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i){for(auto* g:{&h,&c,&o}){g->frameTime=.02f;g->update(.02f);}Sleep(2);}drain(120);};
    h.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={cid,oid};advance(10.5f);
    auto place=[&](Game& g,Vec3 at){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto clear=[&](){for(auto* g:{&h,&c,&o}){g->colliders={{{-110,-2,-110},{110,0,110}}};g->ramps.clear();g->trav.clear();g->ballisticWorld.clear();g->enemies.clear();g->buildCollisionGrid();}};
    auto reset=[&](Vec3 at){
        h.infectionGrappleEnd(*h.pvpm.find(hid),false);place(h,at);place(c,{25,0,15});place(o,{27,0,15});drain(100);
        h.pvpm.infection.first=-1;h.pvpm.infection.event=INFECTION_NO_EVENT;
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
        auto& p=*h.pvpm.find(hid);p.infection.grapple={};p.infection.ambushUntil=0;p.infection.kind=INFECTION_KNIGHTMARE;
        h.infectionFrameControl={};h.infectionGrapplePredict=0;h.infectionGrappleApplied=h.infectionGrappleReleased=0;
    };
    auto fire=[&](Vec3 at){const Vec3 d=at-h.player.pos-Vec3(0,1.5f,0);h.player.yaw=std::atan2(-d.x,-d.z);h.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));h.infectionGrappleInput();return h.infectionGrappleActive(hid);};
    auto physics=[&](float dt,Vec3 wish=Vec3()){h.pvpm.t+=dt;h.gameTime+=dt;h.frameTime=dt;h.infectionGrappleMove(dt,wish);h.netPushLocal();h.infectionGrappleUpdate();};
    auto room=[&](float z,float bottom,int glass=0,float width=2.4f){for(auto* game:{&h,&c,&o}){
        game->infectionWorldStop();game->setMapBounds(-110,110,-110,110);game->ballisticWorld.clear();game->ramps.clear();game->trav.clear();game->enemies.clear();
        game->colliders={{{-110,-2,-110},{110,0,110}},{{-4,bottom+1.65f,z-.4f},{4,8,z}},
            {{-4,0,z-.4f},{-width*.5f,bottom+1.65f,z}},{{width*.5f,0,z-.4f},{4,bottom+1.65f,z}}};
        if(bottom>0)game->colliders.push_back({{-4,0,z-.4f},{4,bottom,z}});
        if(glass)game->colliders.push_back({{-width*.5f,bottom,z-.25f},{width*.5f,bottom+1.65f,z-.15f},glass==1?MAT_WHITE:MAT_METAL,(unsigned char)(glass==1?CFP_GLASS_SHOOT:CFP_GLASS_SOLID)});
        game->buildCollisionGrid();
    }};
    auto aim=[&](Game& game,Vec3 target){const Vec3 d=target-game.player.pos-Vec3(0,1.5f,0);game.player.yaw=std::atan2(-d.x,-d.z);game.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));};
    auto breach=[&](Vec3 target){aim(h,target);return h.infectionGrappleAction(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,int(h.player.yaw*1000),int(h.player.pitch*1000),false,true);};
    auto tap=[&](Game& game){game.pressed[g_set.key[ACT_GRENADE]]=true;game.infectionFieldInput();game.clearGameplayInput();};
    InfectionGrapple route;
    for(float bottom:{0.f,1.2f})for(int glass:{0,1,2}){
        room(-12,bottom,glass);reset({0,0,0});
        const Vec3 eye(0,1.5f,0),dir=normalize(Vec3(0,bottom+.8f,-12.2f)-eye);
        check("open, coloured shoot-through and solid-glass frames lock",h.infectionFrameRoute(eye,dir,route)&&route.frame&&route.window);
        check("host accepts a validated frame breach",breach({0,bottom+.8f,-12.2f}));
        float elapsed=0;bool safe=true;
        while(h.infectionGrappleActive(hid)&&elapsed<2){physics(.02f);elapsed+=.02f;safe&=!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.02f,.29f,h.player.crouched?1.13f:1.77f,0,h.infectionGrappleWindowPane(h.pvpm.find(hid)->infection.grapple));}
        logLine("[frame] shape bottom=%.1f glass=%d end=%.2f %.2f %.2f phase=%d seconds=%.2f",bottom,glass,h.player.pos.x,h.player.pos.y,h.player.pos.z,h.infectionGrappleWindowPhase,elapsed);
        check("fast traversal reaches the other side without embedding",safe&&h.player.pos.z< -12.8f&&elapsed<1.5f&&!h.infectionGrappleActive(hid));
        if(glass)check("glass still blocks ordinary movement",h.circleBlocked(0,-12.2f,bottom+.1f,.3f,1.15f,0));
    }
    room(-76,0);reset({0,0,0});check("long doorway accepts a breach",breach({0,.8f,-76.2f}));
    float peak=0,elapsed=0;
    while(h.infectionGrappleActive(hid)&&elapsed<2){physics(.02f);elapsed+=.02f;peak=std::max(peak,length(h.player.vel));}
    logLine("[frame] long traversal speed=%.2f duration=%.2f end=%.2f",peak,elapsed,h.player.pos.z);
    check("frame cruise reaches four times normal 49m/s and completes",peak>190&&peak<200&&elapsed<1.1f&&h.player.pos.z< -76.8f);
    check("breach does not inflict automatic human contact damage",h.pvpm.find(cid)->health==100);
    room(-79,0);check("frame within eighty metres locks",h.infectionFrameRoute({0,1.5f,0},{0,0,-1},route));
    room(-80.2f,0);check("frame beyond eighty metres is rejected",!h.infectionFrameRoute({0,1.5f,0},{0,0,-1},route));
    room(-12,1.2f,0,.55f);check("too narrow for the body is rejected",!h.infectionFrameRoute({0,1.5f,0},normalize(Vec3(0,.5f,-12)),route));
    room(-12,0);for(auto* game:{&h,&c,&o}){game->colliders.push_back({{-2,0,-14},{2,5,-12.5f}});game->buildCollisionGrid();}
    check("blocked landing is rejected",!h.infectionFrameRoute({0,1.5f,0},{0,0,-1},route));
    room(-12,0);for(auto* game:{&h,&c,&o}){game->colliders.push_back({{-4,0,-6},{4,8,-5.9f}});game->buildCollisionGrid();}
    check("intervening wall cannot be locked through",!h.infectionFrameRoute({0,1.5f,0},{0,0,-1},route));
    room(-12,0);reset({0,0,0});breach({0,.8f,-12.2f});
    for(auto* game:{&h,&c,&o}){game->colliders.push_back({{-4,0,-6},{4,8,-5.96f}});game->buildCollisionGrid();}
    physics(.2f);check("slow-frame breach cannot tunnel through newly placed cover",h.player.pos.z> -5.7f);
    room(-12,0);reset({0,0,0});breach({0,.8f,-12.2f});
    h.colliders.push_back({{-1.2f,0,-12.4f},{1.2f,2,-12}});h.buildCollisionGrid();h.infectionGrappleUpdate();
    check("closing the frame terminates its route",!h.infectionGrappleActive(hid));

    room(-30,0);reset({0,0,0});aim(h,{0,.8f,-30.2f});tap(h);
    check("first G arms the double-tap without spending the rope",h.infectionFrameControl.tapUntil>h.gameTime&&h.pvpm.find(hid)->infection.grapple.serial==0);
    advance(.10f);tap(h);
    check("second G launches one autonomous frame breach",h.infectionGrappleActive(hid)&&h.pvpm.find(hid)->infection.grapple.frame&&h.pvpm.find(hid)->infection.grapple.serial==1);
    const int life=h.pvpm.find(hid)->life,serial=h.pvpm.find(hid)->infection.grapple.serial;
    check("duplicate requests and old lives cannot create another breach",!h.infectionFieldAction(hid,h.pvpm.epoch,life,'Z',0,0,serial-1)&&!h.infectionGrappleAction(hid,h.pvpm.epoch,life-1,0,0,false,true));
    check("holding G cannot turn the breach into a cling",!h.infectionGrappleHold(hid,h.pvpm.epoch,life,1,999,serial));
    advance(1);check("releasing G does not cancel autonomous arrival",h.player.pos.z< -30.8f&&!h.infectionGrappleActive(hid));
    check("successful rush keeps the ordinary grapple recharge",h.pvpm.find(hid)->infection.grapple.ready>h.pvpm.t&&!h.infectionGrappleAction(hid,h.pvpm.epoch,life,0,0,false,true));
    room(-30,1.2f);reset({0,0,0});aim(h,{0,2,-30.2f});tap(h);advance(.30f);
    check("a single tap still starts the regular window grapple",h.infectionGrappleActive(hid)&&!h.pvpm.find(hid)->infection.grapple.frame);
    reset({0,0,0});aim(h,{0,2,-30.2f});tap(h);h.showScores=true;h.infectionFrameUpdate();h.showScores=false;advance(.30f);
    check("opening UI cancels a pending tap",!h.infectionGrappleActive(hid)&&h.infectionFrameControl.tapUntil==0);
    reset({0,0,0});aim(h,{0,2,-30.2f});tap(h);h.pvpm.find(hid)->alive=false;h.infectionFrameUpdate();h.pvpm.find(hid)->alive=true;
    check("death clears queued double-tap input",h.infectionFrameControl.tapUntil==0);

    // Remote owner, host and observer use the same route and serial under loss.
    c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpm.infectionStarters={hid,oid};advance(10.5f);room(-55,1.2f,2);
    place(h,{25,0,-20});place(o,{27,0,-20});place(c,{0,0,0});drain(200);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
    logLine("[frame] remote before tap state=%d kind=%d pref=%d team=%d alive=%d hp=%.1f phase=%d epoch=%d/%d life=%d/%d",c.state,c.pvpm.find(cid)->infection.kind,c.infectionPreference,c.pvpm.find(cid)->team,c.pvpm.find(cid)->alive,c.player.health,c.pvpm.infection.phase,c.pvpm.epoch,h.pvpm.epoch,c.pvpm.find(cid)->life,h.pvpm.find(cid)->life);
    check("host and client retain identical glass collision flags",h.colliders[5].flags==c.colliders[5].flags&&h.colliders[5].flags==CFP_GLASS_SOLID);
    aim(c,{0,2,-55.2f});tap(c);logLine("[frame] armed=%.3f now=%.3f ready=%.3f locked=%d",c.infectionFrameControl.tapUntil,c.gameTime,c.pvpm.find(cid)->infection.grapple.ready,c.infectionFrameControl.locked);advance(.10f);
    {const auto* peer=h.net.findById(cid);const auto* player=h.pvpm.find(cid);InfectionGrapple planned;
    const Vec3 dir(-std::sin(c.player.yaw)*std::cos(c.player.pitch),std::sin(c.player.pitch),-std::cos(c.player.yaw)*std::cos(c.player.pitch));
    logLine("[frame] pre-send pending=%.3f now=%.3f fight=%d melee=%.3f menu=%d/%d/%d hoststate=%d over=%d protect=%.3f hostt=%.3f ownerLife=%d life=%d hostPlan=%d pos %.2f %.2f %.2f",c.infectionFrameControl.tapUntil,c.gameTime,c.infectionCanFight(),c.meleeTimer,c.msUi.open,c.wpnMenuOpen,c.showScores,h.state,h.pvpm.over,player->protectUntil,h.pvpm.t,peer->ownerLife,player->life,h.infectionFrameRoute(Vec3(peer->x,peer->y+1.5f,peer->z),dir,planned),peer->x,peer->y,peer->z);}
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,1503+g->net.myId());
    tap(c);logLine("[frame] second pending=%.3f predict=%.3f now=%.3f",c.infectionFrameControl.tapUntil,c.infectionGrapplePredict,c.gameTime);drain(900);
    logLine("[frame] remote after tap state=%d kind=%d alive=%d hp=%.1f serial=%d/%d frame=%d feedback=%.3f pos %.2f %.2f %.2f",c.state,c.pvpm.find(cid)->infection.kind,c.pvpm.find(cid)->alive,c.player.health,c.pvpm.find(cid)->infection.grapple.serial,h.pvpm.find(cid)->infection.grapple.serial,c.pvpm.find(cid)->infection.grapple.frame,c.infectionFrameControl.feedbackUntil,c.player.pos.x,c.player.pos.y,c.player.pos.z);
    check("remote double-tap is host-authorized despite loss and duplication",h.pvpm.find(cid)->infection.grapple.frame&&h.pvpm.find(cid)->infection.grapple.serial==1&&c.infectionGrappleActive(cid)&&o.infectionGrappleActive(cid));
    const auto wire=pvpEncodeState(h.pvpm.snapshot());PvpSnapshot decoded;
    check("IF18 round trips the fast frame route",pvpDecodeState(wire.c_str(),decoded)&&decoded.pl.size()==3&&decoded.pl[1].infection.grapple.frame);
    advance(2);for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);drain(400);
    check("three peers agree on the final body location",c.player.pos.z< -55.8f&&length(h.pvpm.find(cid)->pos-c.player.pos)<.25f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-c.player.pos)<.3f);
    check("automatic arrival releases the cable on every peer",!h.infectionGrappleActive(cid)&&!c.infectionGrappleActive(cid)&&!o.infectionGrappleActive(cid));
    check("frame traversal cannot grant invulnerability or change health",h.pvpm.find(cid)->health==c.player.health&&h.pvpm.find(cid)->health>0);
    NetMotion fast;fast.maximumSpeed=311;fast.push({1,1,1,{0,0,0}});fast.push({5,1.2,1.2,{39.2f,0,0}});fast.render(1.2);fast.render(1.6);
    check("fast snapshots interpolate without teleport resets or huge prediction",fast.resets==0&&fast.pos.x>=39.2f&&fast.pos.x<45.f&&fast.extrapolated<=.0251f);

    for(auto* game:{&h,&c,&o}){game->pvpStop();game->net.leave();}
    // Every actual Elm Court pane must also be usable by the new ability.
    h.mapIndex=elm->id;h.buildLevel();int panes=0,accepted=0;
    for(const auto& b:h.colliders)if(b.mat==MAT_WHITE&&b.flags==CFP_GLASS_SHOOT){
        ++panes;const Vec3 mid=b.center(),size=b.size();Vec3 normal;
        if(size.x<size.z)normal.x=std::fabs(mid.x)>15?(mid.x>0?1.f:-1.f):(mid.x>0?-1.f:1.f);else normal.z=mid.z>0?1.f:-1.f;
        Vec3 outside=mid+normal*2;outside.y=h.groundHeightAt(outside.x,outside.z,.36f,0,.03f)+1.5f;
        const bool ok=h.infectionFrameRoute(outside,normalize(mid-outside),route);accepted+=ok;
        if(!ok)logLine("[frame] rejected Elm pane %.2f %.2f %.2f",mid.x,mid.y,mid.z);
    }
    check("all twenty real Elm Court glass windows support the frame breach",panes==20&&accepted==20);
    logLine("[frame] Elm Court %d/%d frames",accepted,panes);
    for(const char* key:{"wooden_palace","frostlight_infected","the_train"}){
        const auto* map=mapDefByKey(key);if(!map){check("required real map exists",false);continue;}
        h.mapIndex=map->id;h.buildLevel();int routes=0,scans=0;const DWORD started=GetTickCount();
        if(std::string(key)=="wooden_palace")for(float sign:{-1.f,1.f})for(int floor=1;floor<=3;++floor)for(float z:{-36.f,-24.f,-12.f,0.f,12.f,24.f,36.f}){
            const Vec3 eye(sign*38,5.f*floor+2.4f,z);const bool ok=h.infectionFrameRoute(eye,{sign,0,0},route);
            char label[100];std::snprintf(label,sizeof(label),"castle floor %d side %.0f window %.0f supports a breach",floor,sign,z);check(label,ok);
        }
        for(const auto& box:h.colliders){
            const Vec3 size=box.size();const int axis=size.x<size.z?0:2;const float depth=(&size.x)[axis],width=axis==0?size.z:size.x;
            if(depth<.06f||depth>2.5f||width<.85f||box.mn.y<1.5f||box.flags&CF_NO_PLAYER)continue;
            for(float sign:{-1.f,1.f}){
                Vec3 n;(&n.x)[axis]=sign;Vec3 target=box.center();target.y=box.mn.y-.7f;const Vec3 eye=target+n*(depth*.5f+2);
                if(h.circleBlocked(eye.x,eye.z,eye.y-.6f,.3f,1.15f,0))continue;
                ++scans;if(h.infectionFrameRoute(eye,-n,route)){++routes;if(routes<=2)logLine("[frame] %s route entry %.2f %.2f %.2f exit %.2f %.2f %.2f",key,route.entry.x,route.entry.y,route.entry.z,route.exit.x,route.exit.y,route.exit.z);}
            }
            if(routes>=8||scans>=500)break;
        }
        logLine("[frame] %s accepted=%d probes=%d ms=%lu",key,routes,scans,(unsigned long)(GetTickCount()-started));
        check("real castle, snowy village and train contain usable frame routes",routes>=2);
    }
    cleanup();logLine("[frame] summary %d passed %d failed",pass,fail);return fail;
}
