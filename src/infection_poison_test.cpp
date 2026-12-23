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
#include "swept_sphere.h"

int runInfectionPoisonTests(Game&) {
    int passed=0,failed=0;auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-poison] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),observer=std::make_unique<Game>();Game& h=*host;Game& c=*client;Game& o=*observer;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");if(!map){cleanup();return 1;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("real UDP host starts",h.net.host(0,false,map->id,"POISON_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","POISON_OWNER");drain(450);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","POISON_OBSERVER");drain(450);
    check("owner host and observer connect",c.net.status()==NET_READY&&o.net.status()==NET_READY&&h.net.peerCount()==3);
    if(c.net.status()!=NET_READY||o.net.status()!=NET_READY){cleanup();return failed;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto tick=[&](float dt=.02f,int pause=2){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(pause);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));++i)tick();drain(130);};
    auto place=[&](Game& g,Vec3 at,float yaw=0){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.yaw=yaw;g.player.pitch=0;g.player.onGround=at.y==0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto arena=[&](){for(auto* g:{&h,&c,&o}){g->colliders={{{-100,-2,-100},{100,0,100}}};g->ballisticWorld.clear();g->ramps.clear();g->trav.clear();g->enemies.clear();g->buildCollisionGrid();}};
    c.infectionPreference=INFECTION_SPITTER;h.pvpStart(PVP_INFECTION);drain(400);h.pvpm.infectionStarters={hid,oid};advance(10.5f);
    auto setup=[&](Vec3 human=Vec3(0,0,-6)){
        arena();place(c,{});place(h,human);place(o,{22,0,-22});drain(160);
        for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}for(auto* g:{&h,&c,&o}){g->spawnShield=0;g->infectionSpitVisuals.clear();}
        auto& s=h.pvpm.find(cid)->infection;s.nextSpit=0;s.spitAt=-10;s.spitRequest=0;s.spitResult=IP_READY;s.spitHitSerial=0;
        h.pvpm.infection.spit.clear();h.infectionPoisonExposure.clear();h.infectionPoisonClock=h.pvpm.t;
        for(int id:{hid,oid}){h.pvpm.find(id)->health=100;h.pvpSyncVitals(id);}h.infectionBroadcastState();
        c.meleeTimer=c.infectionAttackAt=c.infectionAttackCharge=0;c.actQueue={};drain(160);
        // This fixture resets counters within one life. Initialize local input
        // only after the reset snapshot arrives, never from the previous trial.
        c.infectionSpitControl={};c.infectionSpitFlowUpdate();
    };
    auto pressG=[&](Game& g){g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionClassInput();g.pressed[g_set.key[ACT_GRENADE]]=false;};
    // A wall behind the victim gives a level throw something to aim at, so the arc stays at body height.
    auto backstop=[&](){for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-4,0,-10.2f},{4,4,-10}});g->buildCollisionGrid();}c.player.pitch=std::atan((1.f-c.player.eye)/10.f);};
    auto sameHealth=[&](float hp){for(auto* g:{&h,&c,&o})if(std::fabs(g->pvpm.find(hid)->health-hp)>.04f)return false;return true;};
    auto simulate=[&](float seconds,float frame=.02f){float left=seconds;while(left>.00001f){const float dt=std::min(left,frame);h.pvpm.t+=dt;h.infectionSpitUpdate(dt);left-=dt;}h.infectionBroadcastState();drain(180);};
    auto projectile=[&](Vec3 pos,Vec3 velocity){InfectionSpit shot;shot.id=++h.pvpm.infection.spitSerial;shot.owner=cid;shot.life=h.pvpm.find(cid)->life;shot.pos=pos;shot.velocity=velocity;shot.born=shot.simulated=h.pvpm.t;h.pvpm.infection.spit.push_back(shot);return shot.id;};
    auto pool=[&](Vec3 pos,float age=0){const int id=projectile(pos,{});auto& shot=h.pvpm.infection.spit.back();shot.impact=shot.born=h.pvpm.t-age;return id;};
    const int epoch=h.pvpm.epoch,life=h.pvpm.find(cid)->life;

    setup();pressG(c);
    check("G starts the local animation before the host receives its request",c.infectionSpitPoseAge()>=0&&c.infectionSpitPoseAge()<.001f&&c.infectionSpitControl.waiting&&h.pvpm.infection.spit.empty());
    drain(180);check("host reserves one pending projectile during wind-up",h.pvpm.infection.spit.size()==1&&!h.pvpm.infection.spit[0].released);
    c.keys[g_set.key[ACT_FORWARD]]=true;c.player.vel={0,0,-5};for(int i=0;i<6;++i)tick(.02f,20);drain(130);
    check("running continues during the wind-up",c.player.pos.z<-.3f&&!h.pvpm.infection.spit[0].released);
    c.player.yaw=-PI*.5f;c.player.pitch=.2f;c.netPushLocal();drain(140);for(int i=0;i<5;++i)tick(.02f,20);drain(130);
    const auto moving=h.pvpm.infection.spit.front();const Vec3 direction(0,0,-1);
    check("release keeps the G-press aim after the owner turns",moving.released&&normalize(Vec3(moving.velocity.x,0,moving.velocity.z)).z<-.98f);
    check("release follows the moving owner's current body",length(moving.pos-(c.player.pos+Vec3(0,1.45f,0)+direction*.32f))<.45f&&moving.pos.z<-.3f);
    check("throw preserves held movement and vertical aim",c.keys[g_set.key[ACT_FORWARD]]&&std::fabs(c.player.pitch-.2f)<.001f&&length(c.player.vel)>2);
    c.keys[g_set.key[ACT_FORWARD]]=false;
    check("each peer sees the same released projectile identity",c.pvpm.infection.spit.size()==1&&o.pvpm.infection.spit.size()==1&&c.pvpm.infection.spit[0].id==moving.id&&o.pvpm.infection.spit[0].released);
    const auto request=c.infectionSpitControl.request;
    check("replayed request cannot create a second projectile",!h.infectionLaunchSpit(cid,epoch,life,request)&&h.pvpm.infection.spit.size()==1);
    check("old epoch and life cannot spend a throw",!h.infectionLaunchSpit(cid,epoch-1,life,request+1)&&!h.infectionLaunchSpit(cid,epoch,life-1,request+1));
    check("untrusted poison damage remains rejected",!h.pvpDamage(cid,hid,100,false,{},INFECTION_POISON_WEAPON));
    setup();h.net.findById(cid)->ownerLife=life-1;
    check("an unapplied spawn returns feedback without using its previous body",!h.infectionLaunchSpit(cid,epoch,life,1)&&h.pvpm.find(cid)->infection.spitResult==IP_UNAVAILABLE&&h.pvpm.infection.spit.empty()&&h.pvpm.find(cid)->infection.nextSpit==0);
    h.net.findById(cid)->ownerLife=life;

    setup();auto& stats=h.pvpm.find(cid)->infection;stats.nextSpit=h.pvpm.t+.15f;h.infectionBroadcastState();drain(150);pressG(c);
    logLine("[infection-poison] buffer clock %.4f/%.4f remaining %.4f queue %.4f now %.4f feedback %d",h.pvpm.t,c.pvpm.t,c.infectionSpitRemaining(),c.infectionSpitControl.queuedUntil,c.gameTime,c.infectionSpitControl.feedback);
    check("last 200ms of recharge stores exactly one G press",c.infectionSpitControl.queuedUntil>c.gameTime&&h.pvpm.infection.spit.empty());
    advance(.18f);check("buffered throw starts as recharge finishes",h.pvpm.infection.spit.size()==1&&h.pvpm.find(cid)->infection.spitRequest==1);
    advance(.3f);check("buffered input does not repeat itself",h.pvpm.infection.spit.size()==1&&c.infectionSpitControl.queuedUntil==0);
    setup();c.melee();advance(.46f);pressG(c);
    check("G during final claw recovery is queued",c.meleeTimer>0&&c.meleeTimer<.2f&&c.infectionSpitControl.queuedUntil>c.gameTime);
    advance(.16f);check("claw recovery flows into one throwing animation",h.pvpm.infection.spit.size()==1&&c.meleeTimer==0&&c.infectionSpitPoseAge()<.15f);
    c.mousePressed[0]=c.mouseDown[0]=true;c.updateWeapons(.01f);c.mousePressed[0]=c.mouseDown[0]=false;
    check("claws cannot overlap the poison release wind-up",c.meleeTimer==0&&c.infectionAttackCharge==0);
    setup();h.pvpm.find(cid)->infection.nextSpit=h.pvpm.t+.5f;h.infectionBroadcastState();drain(150);pressG(c);advance(.6f);
    check("pressing too early gives recharge feedback without a delayed surprise throw",h.pvpm.infection.spit.empty()&&c.infectionSpitControl.queuedUntil==0&&c.infectionSpitControl.feedback==IP_RECHARGING);
    setup();h.pvpm.find(cid)->infection.nextSpit=h.pvpm.t+.15f;h.infectionBroadcastState();drain(150);pressG(c);c.state=ST_PAUSE;advance(.4f);c.state=ST_PLAY;
    check("pause discards a buffered throw",h.pvpm.infection.spit.empty()&&c.infectionSpitControl.queuedUntil==0);
    setup();h.colliders.push_back({{-2,0,-.4f},{2,3,-.2f}});h.buildCollisionGrid();pressG(c);drain(220);
    check("host obstruction returns THROW BLOCKED without spending recharge",c.infectionSpitControl.feedback==IP_BLOCKED&&h.pvpm.infection.spit.empty()&&h.pvpm.find(cid)->infection.nextSpit==0);
    advance(.15f);check("rejected throw animation blends out",c.infectionSpitPoseWeight()<.01f&&!c.infectionSpitControl.waiting);
    setup();pressG(c);drain(180);h.colliders.push_back({{-2,0,-.4f},{2,3,-.2f}});h.buildCollisionGrid();advance(.24f);
    check("cover appearing during wind-up cancels release and refunds cooldown",h.pvpm.infection.spit.empty()&&c.infectionSpitControl.feedback==IP_BLOCKED&&c.infectionSpitRemaining()==0);

    setup({.48f,0,-6});backstop();pressG(c);drain(150);advance(.72f);
    check("visible edge of the poison blob hits a grazing human for 30",sameHealth(70));
    check("only a confirmed hit reaches the owner's green hit marker",c.infectionSpitControl.hitSeen==1&&c.infectionSpitControl.hitAt>0&&o.infectionSpitControl.hitSeen==0);
    const float hitAt=c.infectionSpitControl.hitAt;
    const std::string hit="IX "+std::to_string(epoch)+" Q "+std::to_string(cid)+" "+std::to_string(life)+" 1";c.infectionSpitRead(hit);c.infectionSpitRead(hit);
    check("duplicate hit receipts cannot replay the hit effect",c.infectionSpitControl.hitSeen==1&&c.infectionSpitControl.hitAt==hitAt);
    setup({20,0,-6});place(o,{0,0,-6});drain(160);backstop();pressG(c);drain(150);advance(.72f);
    bool remoteHit=true;for(auto* g:{&h,&c,&o})remoteHit&=std::fabs(g->pvpm.find(oid)->health-70)<.04f;
    check("a remote human receives the same direct damage and local health update",remoteHit&&std::fabs(o.player.health-70)<.04f);
    advance(.5f);bool remotePool=true;for(auto* g:{&h,&c,&o})remotePool&=std::fabs(g->pvpm.find(oid)->health-65)<.04f;
    check("a remote human receives host-confirmed pool ticks",remotePool&&std::fabs(o.player.health-65)<.04f);
    setup({.55f,0,-6});backstop();pressG(c);drain(150);advance(.72f);
    logLine("[infection-poison] miss health %.2f/%.2f/%.2f hit serial %d/%d",h.pvpm.find(hid)->health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health,h.pvpm.find(cid)->infection.spitHitSerial,c.infectionSpitControl.hitSeen);
    check("a near miss outside the visible radius does not confirm damage",sameHealth(100)&&c.infectionSpitControl.hitSeen==0);
    setup({0,0,-3});projectile({0,1.65f,0},{0,0,-18});simulate(.2f);check("standing upper body receives projectile contact",sameHealth(70));
    setup({0,0,-3});h.player.crouched=true;projectile({0,1.65f,0},{0,0,-18});simulate(.2f);check("crouching removes the unused standing head volume",sameHealth(100));
    setup({0,1.2f,-3});projectile({0,1.65f,0},{0,0,-18});simulate(.2f);check("jumping humans retain valid projectile collision",sameHealth(70));
    setup();for(auto* g:{&h,&c,&o}){g->colliders.push_back({{-3,0,-3.1f},{3,4,-2.9f}});g->buildCollisionGrid();}
    pressG(c);drain(160);advance(1);
    logLine("[infection-poison] wall health %.2f/%.2f/%.2f hit serial %d/%d",h.pvpm.find(hid)->health,c.pvpm.find(hid)->health,o.pvpm.find(hid)->health,h.pvpm.find(cid)->infection.spitHitSerial,c.infectionSpitControl.hitSeen);
    check("a wall wins over a human behind it",sameHealth(100)&&c.infectionSpitControl.hitSeen==0);
    setup();MeshBuilder mesh[MAT_COUNT];mesh[MAT_CONCRETE].addBox({0,1.4f,-3},{.1f,2,.12f},{1,1,1});h.buildBallisticWorld(mesh,MAT_COUNT);
    float wall;Vec3 normal;check("exact mesh sphere sweep catches a grazing wall missed by its center ray",h.infectionSpitWorld({.18f,1.4f,0},{0,0,-1},6,wall,normal)&&wall<3.1f&&!h.rayBallistic({.18f,1.4f,0},{0,0,-1},6,wall,normal));
    check("mesh sphere sweep detects an initially overlapping muzzle",h.infectionSpitWorld({.1f,1.4f,-3},{0,0,-1},.32f,wall,normal)&&wall==0);

    // Precise aim: the glob must touch the point under the crosshair, for the host and a remote client.
    // Returns the glob centre at the last step before impact (within 4 cm of the contact).
    auto land=[&](Vec3& last){for(int i=0;i<2000&&!h.pvpm.infection.spit.empty()&&h.pvpm.infection.spit[0].impact<0;++i){
            const auto& s=h.pvpm.infection.spit[0];if(s.released)last=s.pos;h.pvpm.t+=.002f;h.infectionSpitUpdate(.002f);}
        return !h.pvpm.infection.spit.empty()&&h.pvpm.infection.spit[0].impact>=0;};
    struct Shot { const char* name; Vec3 at,normal; bool crouch; };
    const Shot shots[]={{"floor near",{0,0,-3},{0,1,0},false},{"floor mid",{2,0,-12},{0,1,0},false},{"floor far",{0,0,-27},{0,1,0},false},
        {"wall level",{0,1.5f,-15},{0,0,1},false},{"wall high",{1,6,-12},{0,0,1},false},{"wall low",{0,.4f,-8},{0,0,1},false},
        {"ledge top below the eye",{0,.8f,-9},{0,1,0},false},{"crouched floor",{0,0,-7},{0,1,0},true},{"crouched wall high",{0,4,-10},{0,0,1},true}};
    for(Game* g:{&h,&c}){
        const int shooter=g==&h?hid:cid;
        if(g==&h){h.infectionPreference=INFECTION_SPITTER;h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={cid,oid};advance(10.5f);} // starters are the humans
        else{h.infectionPreference=INFECTION_RUNNER;h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={hid,oid};advance(10.5f);}
        for(const auto& t:shots){
            arena();place(h,{22,0,22});place(c,{-22,0,22});place(o,{22,0,-22});place(*g,{});
            // wall targets get a wall face there; the ledge is a block whose top is the target
            if(t.normal.z>0)for(auto* v:{&h,&c,&o})v->colliders.push_back({{-5,0,t.at.z-.3f},{5,10,t.at.z}});
            else if(t.at.y>0)for(auto* v:{&h,&c,&o})v->colliders.push_back({{-2,0,t.at.z-1},{2,t.at.y,t.at.z+1}});
            for(auto* v:{&h,&c,&o})v->buildCollisionGrid();
            h.pvpm.infection.spit.clear();auto& s=h.pvpm.find(shooter)->infection;s.nextSpit=0;s.spitRequest=0;s.spitResult=IP_READY;h.pvpm.find(shooter)->protectUntil=0;h.infectionBroadcastState();
            g->keys[g_set.key[ACT_CROUCH]]=t.crouch;for(int i=0;i<30;++i)tick();drain(130);g->netPushLocal();
            const Vec3 look=normalize(t.at-g->cameraPos());g->player.yaw=std::atan2(-look.x,-look.z);g->player.pitch=std::asin(look.y);
            g->infectionSpitControl={};g->infectionSpitControl.epoch=g->pvpm.epoch;g->infectionSpitControl.life=g->pvpm.find(shooter)->life;g->meleeTimer=0;
            pressG(*g);
            for(int i=0;i<100&&h.pvpm.infection.spit.empty();++i){h.frameTime=0;h.update(0);Sleep(2);}
            Vec3 last;const bool landed=land(last);const float miss=landed?length(last-t.normal*INFECTION_SPIT_RADIUS-t.at):999.f;
            logLine("[infection-poison] aim %s %s miss %.3f",g==&h?"host":"client",t.name,miss);
            g->keys[g_set.key[ACT_CROUCH]]=false;
            check((std::string(g==&h?"host ":"remote client ")+"poison lands on the aimed point: "+t.name).c_str(),miss<.2f);
        }
    }
    setup({20,0,-6});h.colliders.push_back({{-5,0,-40.3f},{5,10,-40}});h.buildCollisionGrid();pressG(c);drain(220);
    check("a surface beyond range reports OUT OF RANGE without spending recharge",c.infectionSpitControl.feedback==IP_OUT_OF_RANGE&&h.pvpm.infection.spit.empty()&&h.pvpm.find(cid)->infection.nextSpit==0);
    setup();c.player.pitch=1.2f;pressG(c);drain(180);advance(.3f);
    check("aiming at open sky still throws",h.pvpm.infection.spit.size()==1&&h.pvpm.infection.spit[0].released&&h.pvpm.infection.spit[0].velocity.y>0);

    for(float frame:{.01f,.02f,.033f,.1f}){
        setup();pool({0,.06f,-6});simulate(1,frame);
        check("standing in poison loses exactly 10 HP in one second at varied tick rates",sameHealth(90));
        simulate(2,frame);check("a full three-second pool deals exactly 30 HP",sameHealth(70));
        simulate(.02f,frame);check("expired pools stop damage and are removed",sameHealth(70)&&h.pvpm.infection.spit.empty());
    }
    setup();pool({0,.06f,-6});pool({.3f,.06f,-6});simulate(1);check("overlapping pools share the same 10 DPS limit",sameHealth(90));
    setup();pool({0,.06f,-6});simulate(.23f);h.player.pos={10,0,-6};h.netPushLocal();simulate(.02f);
    check("leaving a pool flushes only the earned fractional damage",sameHealth(97.7f));simulate(.6f);check("poison stops damaging after leaving",sameHealth(97.7f));
    setup();pool({0,.06f,-6});h.player.pos.y=1.2f;simulate(1);check("feet above the poison do not take ground-pool damage",sameHealth(100));
    setup();pool({0,.06f,-4});h.colliders.push_back({{-2,0,-5.1f},{2,3,-4.9f}});h.buildCollisionGrid();simulate(1);
    check("puddles cannot damage through walls",sameHealth(100));
    setup();h.pvpm.find(hid)->health=5;h.pvpSyncVitals(hid);pool({0,.06f,-6});simulate(.6f);
    check("lethal poison converts a human using the normal infected respawn rules",h.pvpm.find(hid)->team==INFECTION_INFECTED&&!h.pvpm.find(hid)->alive&&h.pvpm.find(hid)->respawnAt>h.pvpm.t);
    // Restore a human for subsequent tests without resurrecting a combat life.
    h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={hid,oid};advance(10.5f);setup();
    check("pool fade stays strong initially and visibly weakens before expiry",infectionPoisonFade(.5f)==1&&infectionPoisonFade(2.7f)>.01f&&infectionPoisonFade(2.7f)<.4f&&infectionPoisonFade(3)==0);
    pressG(c);drain(180);auto snap=h.pvpm.snapshot();PvpSnapshot decoded;
    check("infection snapshots preserve the sub-frame match clock",pvpDecodeState(pvpEncodeState(snap).c_str(),decoded)&&std::fabs(decoded.t-snap.t)<.001f);
    check("pending release and millisecond wind-up survive snapshots",pvpDecodeState(pvpEncodeState(snap).c_str(),decoded)&&!decoded.infection.spit[0].released&&std::fabs(decoded.infection.spit[0].born-snap.infection.spit[0].born)<.002f);
    snap.infection.spit[0].velocity={0,0,18};check("a pending projectile cannot carry flight velocity",!pvpDecodeState(pvpEncodeState(snap).c_str(),decoded));
    advance(.24f);snap=h.pvpm.snapshot();check("release state and position timestamp survive snapshots",pvpDecodeState(pvpEncodeState(snap).c_str(),decoded)&&decoded.infection.spit[0].released&&std::fabs(decoded.infection.spit[0].simulated-snap.infection.spit[0].simulated)<.002f);
    setup();projectile({0,1.45f,0},{0,0,-18});h.infectionBroadcastState();drain(150);
    auto& rendered=c.pvpm.infection.spit[0];c.infectionSpitVisualUpdate(0);const Vec3 before=c.infectionSpitDrawPosition(rendered);
    rendered.pos.x+=.3f;c.infectionSpitVisualUpdate(.016f);const Vec3 after=c.infectionSpitDrawPosition(rendered);
    logLine("[infection-poison] visual before %.3f %.3f after %.3f %.3f target %.3f %.3f born %.4f clock %.4f",before.x,before.z,after.x,after.z,rendered.pos.x,rendered.pos.z,rendered.born,c.pvpm.t);
    check("LAN position correction blends instead of snapping sideways",after.x>before.x&&after.x<rendered.pos.x-.02f);
    const Vec3 prior=after;c.pvpm.t+=.016f;c.infectionSpitVisualUpdate(.016f);check("flight keeps moving between network snapshots",length(c.infectionSpitDrawPosition(rendered)-prior)>.1f);
    setup();pressG(c);drain(180);h.pvpDamage(hid,cid,1000,false,h.player.pos,W_M4);advance(3);
    check("death cancels pending poison and respawn resets input and request history",h.pvpm.infection.spit.empty()&&h.pvpm.find(cid)->infection.spitRequest==0&&!c.infectionSpitControl.waiting&&c.infectionSpitControl.queuedUntil==0);
    setup();for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.15f,.25f,430+g->net.myId());pressG(c);
    for(int i=0;i<55;++i)tick(.02f,20);drain(800);
    check("loss and duplication still produce one release and one direct hit",h.pvpm.find(cid)->infection.spitRequest==1&&h.pvpm.find(cid)->infection.spitHitSerial>=1&&h.pvpm.find(hid)->health<=70&&h.pvpm.find(hid)->health>=60);
    check("impaired UDP converges on identical victim health",sameHealth(h.pvpm.find(hid)->health));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    setup();h.audio.initOffline(false,false);h.audio.setMasterVolume(1);h.audio.setSfxVolume(1);h.audio.resetVoices();h.audio.play(SND_EX_TOXIC_SPLASH,.45f);
    std::vector<short> pcm(44100*2);h.audio.renderOffline(pcm.data(),44100);int peak=0,clipped=0;for(short sample:pcm){peak=std::max(peak,std::abs(int(sample)));clipped+=std::abs(int(sample))>=32760;}
    check("wet impact sound renders audible non-clipping audio",peak>500&&clipped<100);h.audio.shutdown();
    h.infectionPreference=INFECTION_SPITTER;h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={cid,oid};advance(10.5f);arena();place(h,{});place(c,{0,0,-6});place(o,{22,0,-22});drain(180);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}pressG(h);
    check("host-local G starts immediate wind-up",h.infectionSpitPoseAge()==0&&h.pvpm.infection.spit.size()==1&&!h.pvpm.infection.spit[0].released);
    advance(.24f);check("host-local throw completes the same release pipeline",h.pvpm.infection.spit.size()==1&&h.pvpm.infection.spit[0].released&&!h.infectionSpitControl.waiting);
    h.pvpStart(PVP_INFECTION);drain(350);check("new round clears poison projectiles input effects and damage exposure",h.pvpm.infection.spit.empty()&&h.infectionSpitControl.queuedUntil==0&&h.infectionSpitControl.animationAt<0&&h.infectionPoisonExposure.empty());
    cleanup();logLine("[infection-poison] summary %d passed %d failed",passed,failed);return failed;
}
