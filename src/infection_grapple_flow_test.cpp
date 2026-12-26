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

int runInfectionGrappleFlowTests(Game&) {
    int pass=0,fail=0;
    auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[grapple-flow] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();
    Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* foundry=mapDefByKey("foundry");const auto* elm=mapDefByKey("nuketown");
    if(!foundry||!elm){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=foundry->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,foundry->id,"GRAPPLE_FLOW"));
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
        h.infectionGrapplePredict=0;h.infectionGrappleApplied=h.infectionGrappleReleased=0;
    };
    auto fire=[&](Vec3 at){const Vec3 d=at-h.player.pos-Vec3(0,1.5f,0);h.player.yaw=std::atan2(-d.x,-d.z);h.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));h.infectionGrappleInput();return h.infectionGrappleActive(hid);};
    auto physics=[&](float dt,Vec3 wish=Vec3()){h.pvpm.t+=dt;h.gameTime+=dt;h.frameTime=dt;h.infectionGrappleMove(dt,wish);h.netPushLocal();h.infectionGrappleUpdate();};
    clear();reset({0,0,28});
    for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-27.2f},{4,30,-27}});g->buildCollisionGrid();}
    check("wall attaches for a measured long pull",fire({0,8,-27}));
    const auto first=h.pvpm.find(hid)->infection.grapple;
    check("attachment deadline doubles to 16.8 seconds",std::fabs(first.until-first.at-16.8f)<.001f);
    h.pvpm.t=first.at+8.5f;h.infectionGrappleUpdate();
    check("a valid attached rope survives the old 8.4-second deadline",h.infectionGrappleActive(hid));
    h.pvpm.t=first.until;h.infectionGrappleUpdate();check("attachment still expires at its finite deadline",!h.infectionGrappleActive(hid));
    reset({0,0,28});fire({0,8,-27});h.player.vel={18,0,0};
    float peak=0,seconds=0;bool safe=true;int backwards=0;float previous=h.player.pos.z;
    while(h.infectionGrappleActive(hid)&&seconds<3){physics(1.f/120);seconds+=1.f/120;peak=std::max(peak,length(h.player.vel));safe&=!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.02f,.35f,1.77f,0);backwards+=h.player.pos.z>previous+.01f;previous=h.player.pos.z;}
    logLine("[grapple-flow] wall speed %.2f seconds %.2f end %.2f %.2f %.2f reversals %d",peak,seconds,h.player.pos.x,h.player.pos.y,h.player.pos.z,backwards);
    check("world pull reaches the 3.5x cruise speed",peak>48&&peak<64);
    check("inherited sideways velocity converges without orbiting",seconds<2&&std::fabs(h.player.pos.x)<.3f&&h.player.pos.z< -25.9f&&backwards==0);
    check("high-speed world movement respects the solid wall",safe);

    clear();reset({0,0,28});place(c,{0,0,-27});drain(180);
    check("long human hook is accepted",fire(c.player.pos+Vec3(0,1,0))&&h.pvpm.find(hid)->infection.grapple.target==cid);
    peak=0;seconds=0;
    while(h.infectionGrappleActive(hid)&&seconds<2){physics(.02f);seconds+=.02f;peak=std::max(peak,length(h.player.vel));}
    check("human chase reaches 3.5x speed and brakes outside the body",peak>68&&peak<78&&seconds<1.4f&&length(h.player.pos-c.player.pos)>.72f&&length(h.player.pos-c.player.pos)<1.4f);
    check("fast grapple never deals automatic contact damage",h.pvpm.find(cid)->health==100);

    clear();reset({0,0,28});for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-27.2f},{4,30,-27}});g->buildCollisionGrid();}
    fire({0,8,-27});for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-6,0,-.04f},{6,20,.04f}});g->buildCollisionGrid();}
    h.player.pos={0,2,1};h.player.vel={0,0,-63};physics(.2f);
    check("slow-frame sweep cannot tunnel through a thin intervening wall",h.player.pos.z>=.39f);
    check("intervening solid cover releases the rope",!h.infectionGrappleActive(hid));

    NetMotion fast;fast.maximumSpeed=80;NetMotion ordinary;
    fast.push({1,1,1,{0,0,0}});fast.push({5,1.2,1.2,{14,0,0}});fast.render(1.2);const float start=fast.pos.x;fast.render(1.32);
    check("missed fast-motion snapshots interpolate without teleport resets",fast.resets==0&&fast.samples.size()==2&&start>5&&start<14&&fast.pos.x>14);
    check("remote extrapolation preserves fast travel instead of capping at 24",fast.pos.x>14.5f&&fast.pos.x<22);
    ordinary.push({1,1,1,{0,0,0}});ordinary.push({5,1.2,1.2,{14,0,0}});
    check("ordinary teleports retain their original snap handling",ordinary.resets==1&&ordinary.samples.size()==1);

    // Exercise every real blue pane, not a simplified test room. Ordinary
    // actors must still collide; only the selected grapple route can slip it.
    for(auto* g:{&h,&c,&o}){g->mapIndex=elm->id;g->buildLevel();g->enemies.clear();}
    std::vector<int> panes;for(int i=0;i<int(h.colliders.size());++i){const auto& b=h.colliders[i];if(b.mat==MAT_WHITE&&(b.flags&(CF_NO_VISION|CF_NO_BULLET))==(CF_NO_VISION|CF_NO_BULLET))panes.push_back(i);}
    check("actual Elm Court contains twenty authored blue panes",panes.size()==20);
    InfectionGrapple example;Vec3 exampleStart,exampleAim;
    for(int index:panes){
        const auto pane=h.colliders[index];Vec3 mid=(pane.mn+pane.mx)*.5f,size=pane.mx-pane.mn,normal;
        if(size.x<size.z)normal.x=std::fabs(mid.x)>15?(mid.x>0?1.f:-1.f):(mid.x>0?-1.f:1.f);else normal.z=mid.z>0?1.f:-1.f;
        Vec3 outside=mid+normal*1.6f;outside.y=h.groundHeightAt(outside.x,outside.z,.36f,0,.03f);
        reset(outside);const bool attached=fire(mid);const auto route=h.pvpm.find(hid)->infection.grapple;
        const bool found=attached&&route.window&&h.infectionGrappleWindowPane(route)==index;
        char label[160];std::snprintf(label,sizeof(label),"Elm Court pane %d (%.1f, %.1f, %.1f) creates its own window route",index,mid.x,mid.y,mid.z);check(label,found);
        if(!found){
            logLine("[grapple-flow] rejected pane %d start %.2f %.2f %.2f ledge=%d anchor %.2f %.2f %.2f",index,outside.x,outside.y,outside.z,route.ledge,route.anchor.x,route.anchor.y,route.anchor.z);
            InfectionGrapple probe;probe.window=true;probe.normal=normal;Vec3 sill=mid;sill.y=pane.mn.y+.12f;probe.entry=sill+normal*.95f;probe.exit=sill-normal*1.f;
            probe.landing=probe.exit;probe.landing.y=h.groundHeightAt(probe.exit.x,probe.exit.z,.36f,sill.y+.03f,.03f)+.03f;
            logLine("[grapple-flow] diagnostic pane=%d ceiling=%.3f entry=%.3f landing=%.3f blocked=%d clear=%d",h.infectionGrappleWindowPane(probe),h.ceilingHeightAt(mid.x,mid.z,.30f,sill.y+.02f),sill.y,probe.landing.y,h.circleBlocked(probe.landing.x,probe.landing.z,probe.landing.y,.36f,1.25f,0),h.infectionGrappleWindowClear(probe));
            for(int step=0;step<=10;++step){const Vec3 at=lerp(probe.entry,probe.exit,step*.1f);if(h.circleBlocked(at.x,at.z,at.y,.30f,1.15f,0,index))logLine("[grapple-flow] blocked path at %.2f %.2f %.2f",at.x,at.y,at.z);}
            for(float up:{.25f,.65f,1.05f})for(float side:{-.24f,0.f,.24f}){float hit;Vec3 n;Vec3 at=probe.entry+Vec3(0,up,0)+cross(normal,Vec3(0,1,0))*side;if(h.rayBallistic(at,-normal,1.95f,hit,n))logLine("[grapple-flow] blocked mesh ray at %.2f %.2f %.2f",(at-normal*hit).x,(at-normal*hit).y,(at-normal*hit).z);}
            continue;
        }
        if(!example.window){example=route;exampleStart=outside;exampleAim=mid;}
        check("pane still blocks ordinary actors",h.circleBlocked(mid.x,mid.z,pane.mn.y+.12f,.3f,1.15f,0));
        safe=true;seconds=0;
        const float dt=index%3==0?1.f/120:index%3==1?.02f:.10f;
        while(h.infectionGrappleActive(hid)&&seconds<3){physics(dt);seconds+=dt;const bool tuck=h.player.crouched;safe&=!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.02f,tuck?.29f:.35f,tuck?1.13f:1.77f,0,index);}
        const float inside=dot(h.player.pos-mid,normal);
        logLine("[grapple-flow] pane %d end %.2f %.2f %.2f inside %.2f phase %d seconds %.2f",index,h.player.pos.x,h.player.pos.y,h.player.pos.z,inside,h.infectionGrappleWindowPhase,seconds);
        std::snprintf(label,sizeof(label),"Elm Court pane %d completes safely at varied frame rates",index);check(label,safe&&inside<-.5f&&seconds<2.5f&&h.infectionGrappleWindowPhase==2&&length(h.player.pos-route.landing)<.3f);
        for(int tick=0;tick<15;++tick)h.updatePlayer(.02f);
        check("normal movement settles inside with valid crouched or standing headroom",!h.circleBlocked(h.player.pos.x,h.player.pos.z,h.player.pos.y+.02f,.35f,h.player.crouched?1.23f:1.78f,0));
    }
    // The landing marker against real flights: random shots from the real spawns of real maps.
    int shots=0,refused=0,offArrival=0,offLanding=0,aimed=0,offCrosshair=0,windows=0,roofs=0,frames=0,updates=0;double cost=0,worst=0;
    for(const char* key:{"nuketown","street","oldquarter","highrise"}) {
        const auto* def=mapDefByKey(key);if(!def){check("marker map exists",false);continue;}
        h.mapIndex=def->id;h.buildLevel();h.enemies.clear();
        for(int i=0;i<24;++i) {
            const Vec3 at=def->ffaSpawns[i%def->ffaSpawns.size()];
            reset(at);place(c,def->ffaSpawns[(i+5)%def->ffaSpawns.size()]);place(o,def->ffaSpawns[(i+7)%def->ffaSpawns.size()]);drain(60);
            h.player.pos=at;h.player.vel={};h.player.yaw=std::remainder(i*2.399963f,2*PI);h.player.pitch=-.12f+.11f*(i%7);
            h.infectionFrameControl={};h.infectionFrameUpdate();
            LARGE_INTEGER from,to,rate;QueryPerformanceFrequency(&rate);QueryPerformanceCounter(&from);
            h.infectionHookPreview.scanAt=-10;h.infectionHookPreviewUpdate();
            QueryPerformanceCounter(&to);const double ms=1000.*double(to.QuadPart-from.QuadPart)/double(rate.QuadPart);cost+=ms;worst=std::max(worst,ms);++updates;
            const bool dash=i%3==2&&h.infectionHookPreview.frame.valid;
            const auto mark=dash?h.infectionHookPreview.frame:h.infectionHookPreview.hook;
            const Vec3 eye=h.infectionGrappleEye(hid,at),dir(-std::sin(h.player.yaw)*std::cos(h.player.pitch),std::sin(h.player.pitch),-std::cos(h.player.yaw)*std::cos(h.player.pitch));
            if(dash)h.infectionGrappleRequest(true);else h.infectionGrappleInput();
            if(h.infectionGrappleActive(hid)!=mark.valid){++refused;logLine("[grapple-flow] %s shot %d: marker %d, hook %d",key,i,mark.valid,h.infectionGrappleActive(hid));continue;}
            if(!mark.valid)continue;
            const auto rope=h.pvpm.find(hid)->infection.grapple;++shots;windows+=rope.window&&!rope.frame;roofs+=rope.ledge;frames+=rope.frame;
            if(!rope.window&&!rope.ledge){++aimed;const Vec3 to=rope.anchor-rope.normal*.1f-eye;offCrosshair+=length(to-dir*dot(to,dir))>.05f+.0015f*length(to);}
            for(float t=0;t<5&&h.infectionGrappleActive(hid);t+=1/60.f)physics(1/60.f);
            const Vec3 speed=h.player.vel;const float miss=length(h.player.pos-mark.arrival);
            if(miss>.35f){++offArrival;logLine("[grapple-flow] %s shot %d: marker %.2f %.2f %.2f, arrived %.2f %.2f %.2f (window %d roof %d dash %d cut %d)",key,i,mark.arrival.x,mark.arrival.y,mark.arrival.z,h.player.pos.x,h.player.pos.y,h.player.pos.z,rope.window,rope.ledge,rope.frame,mark.cut);continue;}
            for(int n=0;n<150&&(n<10||!h.player.onGround);++n)h.updatePlayer(.02f);
            const float off=length(h.player.pos-mark.land);
            if(off>.5f){++offLanding;logLine("[grapple-flow] %s shot %d: marker %.2f %.2f %.2f, stands at %.2f %.2f %.2f (cut %d, window %d roof %d dash %d person %d, left the rope at %.1f %.1f %.1f)",key,i,mark.land.x,mark.land.y,mark.land.z,h.player.pos.x,h.player.pos.y,h.player.pos.z,mark.cut,rope.window,rope.ledge,rope.frame,mark.person,speed.x,speed.y,speed.z);}
        }
    }
    logLine("[grapple-flow] marker: %d shots (%d windows, %d roofs, %d dashes), %d disagreements, %d other arrivals, %d other landings, %d of %d beside the crosshair, %.2f ms on average, %.2f ms at most",shots,windows,roofs,frames,refused,offArrival,offLanding,offCrosshair,aimed,cost/std::max(1,updates),worst);
    check("the marker appears exactly when the hook would hold",shots>50&&refused==0);
    check("every flight ends where the marker stood",offArrival==0);
    check("the body comes to rest on the marker",offLanding==0);
    check("a hook lands on the crosshair",aimed>20&&offCrosshair==0);
    check("the marker is cheap enough for every frame rate",cost/std::max(1,updates)<3);
    h.mapIndex=elm->id;h.buildLevel();h.enemies.clear();
    // The remote owner takes the same authored window path over real UDP.
    if(example.window){
        c.infectionPreference=INFECTION_KNIGHTMARE;h.pvpStart(PVP_INFECTION);drain(450);h.pvpm.infectionStarters={hid,oid};advance(10.5f);
        place(h,{0,0,15});place(o,{2,0,15});place(c,exampleStart);drain(200);for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o})g->spawnShield=0;
        const Vec3 d=exampleAim-c.player.pos-Vec3(0,1.5f,0);c.player.yaw=std::atan2(-d.x,-d.z);c.player.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
        for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.12f,.20f,907+g->net.myId());
        c.infectionGrappleInput();drain(800);check("remote glass route survives packet loss and duplication",h.pvpm.find(cid)->infection.grapple.window&&c.infectionGrappleActive(cid)&&o.infectionGrappleActive(cid));
        advance(2);for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);drain(400);
        check("owner enters the actual house and all peers converge",dot(c.player.pos-exampleAim,example.normal)<-.5f&&length(h.pvpm.find(cid)->pos-c.player.pos)<.2f&&length(Vec3(o.net.findById(cid)->rx,o.net.findById(cid)->ry,o.net.findById(cid)->rz)-c.player.pos)<.3f&&!h.infectionGrappleActive(cid));
    }
    for(auto* g:{&h,&c,&o})g->mapIndex=foundry->id;clear();reset({0,0,28});
    auto& runner=*h.pvpm.find(hid);runner.team=INFECTION_INFECTED;runner.infection.kind=INFECTION_RUNNER;runner.infection.grapple.until=0;h.infectionPreference=INFECTION_RUNNER;
    h.player.stamina=1;h.curWeapon=W_M4;h.weapons[W_M4].reloading=false;h.meleeTimer=0;h.keys[g_set.key[ACT_FORWARD]]=h.keys[g_set.key[ACT_SPRINT]]=true;
    for(int i=0;i<40;++i)h.updatePlayer(.02f);const float runSpeed=length(Vec3(h.player.vel.x,0,h.player.vel.z));
    logLine("[grapple-flow] runner measured speed %.3f",runSpeed);
    check("Runner reaches 30 percent slower running speed through real movement",runSpeed>13.65f&&runSpeed<15.75f);
    h.keys[g_set.key[ACT_JUMP]]=h.pressed[g_set.key[ACT_JUMP]]=true;h.updatePlayer(.02f);h.keys[g_set.key[ACT_JUMP]]=h.pressed[g_set.key[ACT_JUMP]]=false;h.updatePlayer(.02f);
    check("Runner jump preserves speed instead of the old air cap",!h.player.onGround&&length(Vec3(h.player.vel.x,0,h.player.vel.z))>runSpeed*.95f);
    h.player.vel.x=25;h.player.vel.z=0;h.updatePlayer(.02f);
    check("Runner airborne speed cannot recover the old boosted speed",length(Vec3(h.player.vel.x,0,h.player.vel.z))<=16.11f);
    check("Harper retains its existing movement and melee balance",infectionClassDef(INFECTION_HARPY).damage==42);
    cleanup();logLine("[grapple-flow] summary %d passed %d failed",pass,fail);return fail;
}
