#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"

int runNightCityTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[night-city] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;settingsDefaultKeys();
    auto hp=std::make_unique<Game>(),cp=std::make_unique<Game>(),op=std::make_unique<Game>();auto& h=*hp;auto& c=*cp;auto& o=*op;
    auto cleanup=[&](){for(auto* g:{&h,&c,&o}){g->pvpStop();g->net.leave();g->audio.shutdown();}g_set=settings;prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("night_city");check("Night City is registered",map!=nullptr);if(!map){cleanup();return fail;}
    for(auto* g:{&h,&c,&o}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    check("medium 76 by 68 metre arena",map->bounds.maxX-map->bounds.minX==76&&map->bounds.maxZ-map->bounds.minZ==68);
    check("two lifts have bounded moving hulls and window frames",h.colGrid.dynamic.size()==NC_LIFTS*NC_PARTS);
    const auto* rules=pvpRulesForMap(map->id);std::string rulesError;
    check("Night City permits only Infected combat",rules&&rules->modeMask==(1u<<PVP_INFECTION)&&pvpValidateRules(*rules,rulesError));
    check("static geometry budget stays bounded",h.colliders.size()<4500);
    for(const auto& p:map->ffaSpawns){const bool clear=!h.circleBlocked(p.x,p.z,p.y+.02f,.34f,1.8f,0);if(!clear)logLine("[night-city] blocked spawn %.2f %.2f %.2f",p.x,p.y,p.z);check("spawn is clear of solid geometry",clear);}
    check("local UDP host starts",h.net.host(0,false,map->id,"NIGHT_HOST"));
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{for(auto* g:{&h,&c,&o}){g->frameTime=0;g->update(0);}Sleep(2);}while(int(end-GetTickCount())>0);};
    c.net.beginJoin(h.net.hostPort(),"127.0.0.1","NIGHT_OWNER");drain(400);o.net.beginJoin(h.net.hostPort(),"127.0.0.1","NIGHT_OBSERVER");drain(400);
    const bool joined=c.net.status()==NET_READY&&o.net.status()==NET_READY;check("three peers join with matching protocol",joined);if(!joined){cleanup();return fail;}
    const int hid=h.net.myId(),cid=c.net.myId(),oid=o.net.myId();
    auto tick=[&](float dt=.02f){for(auto* g:{&h,&c,&o}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto advance=[&](float sec){for(int i=0;i<int(std::ceil(sec/.02f));++i)tick();drain(100);};
    h.pvpStart(PVP_INFECTION);drain(350);h.pvpm.infectionStarters={cid,oid};advance(10.5f);
    auto place=[&](Game& g,Vec3 at){g.clearGameplayInput();g.player.pos=at;g.player.vel={};g.player.onGround=true;g.player.yaw=g.player.pitch=0;g.player.crouched=false;g.player.rootT=g.player.mantleT=g.player.slideT=0;g.netPushLocal();};
    auto roles=[&](bool majority){
        for(auto& p:h.pvpm.pl){p.alive=true;p.connected=true;p.health=100;p.armor=0;p.protectUntil=0;p.infection.nextStrike=0;p.respawnAt=0;p.respawnRequested=false;
            p.team=p.id==hid||(!majority&&p.id==oid)?INFECTION_SURVIVOR:INFECTION_INFECTED;p.infection.kind=p.infection.selected=INFECTION_RUNNER;h.net.applyPvpTeam(p.id,p.team);}
        h.pvpm.over=false;h.pvpm.infection.phase=INFECTION_ACTIVE;h.pvpm.infection.first=-1;
        h.infectionBroadcastState();drain(200);for(auto* g:{&h,&c,&o}){g->spawnShield=0;g->infectionPreference=INFECTION_RUNNER;g->state=ST_PLAY;}
    };
    roles(false);place(h,{0,0,25});place(c,nightCityLiftOrigin(0));place(o,{5,0,25});drain(180);
    auto call=[&](Game& g,int l,int f,int serial){const auto* p=g.pvpm.find(g.pvpLocalId());g.net.sendModeInput("MI NL "+std::to_string(g.pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(serial)+" "+std::to_string(l)+" "+std::to_string(f));};
    call(c,0,3,1);drain(180);check("remote cabin request reaches host queue",(h.nightCity.lifts[0].queue&8)!=0);
    call(c,0,2,1);drain(100);check("duplicate serial cannot add another stop",(h.nightCity.lifts[0].queue&4)==0);
    bool clear=true;for(int i=0;i<450;++i){tick();clear&=!c.circleBlocked(c.player.pos.x,c.player.pos.z,c.player.pos.y+.03f,.34f,1.7f,0);}
    check("owner rides a real moving floor twelve metres to roof",std::fabs(c.player.pos.y-12)<.12f&&nightCityInCab(c.player.pos,0,12));
    check("rider stays outside lift collision hulls",clear);
    check("host and observer see the same completed journey",h.nightCity.lifts[0].floor==3&&o.nightCity.lifts[0].floor==3&&c.nightCity.lifts[0].phase==NC_OPEN);
    const auto* remote=h.net.findById(cid);check("accepted owner pose follows elevator height",remote&&std::fabs(remote->ry-12)<.25f);
    float hit;Vec3 normal;
    check("closed landing door blocks bullets while car is elsewhere",h.rayBallistic(nightCityLanding(0,0)+Vec3(0,1.2f,0),{0,0,1},3,hit,normal)&&hit<2);
    check("open roof landing admits movement and bullets",!h.rayWorld(nightCityLanding(0,3)+Vec3(0,1.2f,0),{0,0,1},3,hit,normal));
    check("moving cabin floor is present in ballistic geometry",h.rayBallistic(nightCityLiftOrigin(0)+Vec3(0,13.5f,0),{0,-1,0},2,hit,normal)&&std::fabs(hit-1.5f)<.02f);
    place(o,nightCityLiftOrigin(1));drain(180);call(o,1,2,1);drain(120);
    check("second cabin request is authenticated independently",h.nightCity.lifts[1].target==2&&(h.nightCity.lifts[1].queue&4)!=0);
    for(int f:{2,1,0}){call(c,0,f,5-f);advance(6);check("each intermediate floor is reachable and docked",h.nightCity.lifts[0].floor==f&&std::fabs(c.player.pos.y-f*4.f)<.12f);}
    logLine("[night-city] azure rider %.3f %.3f %.3f floor=%d trip=%d",o.player.pos.x,o.player.pos.y,o.player.pos.z,h.nightCity.lifts[1].floor,h.nightCity.lifts[1].trip);
    check("second lift carries another player independently",h.nightCity.lifts[1].floor==2&&std::fabs(o.player.pos.y-8)<.12f&&h.nightCity.lifts[1].trip==1);
    // Doors must hold for a real body at the threshold, then depart once clear.
    place(c,nightCityLiftOrigin(0));call(c,0,1,10);place(h,nightCityLiftOrigin(0)+Vec3(0,0,-1.65f));drain(100);advance(3);
    logLine("[night-city] sensor feet %.3f %.3f %.3f alive=%d phase=%d floor=%d queue=%d",h.player.pos.x,h.player.pos.y,h.player.pos.z,h.pvpm.find(hid)->alive,h.nightCity.lifts[0].phase,h.nightCity.lifts[0].floor,h.nightCity.lifts[0].queue);
    check("door sensor prevents closing on doorway occupant",h.nightCity.lifts[0].phase==NC_OPEN&&h.nightCity.lifts[0].floor==0);
    place(h,{0,0,25});advance(6);check("blocked lift resumes when threshold clears",h.nightCity.lifts[0].floor==1&&std::fabs(c.player.pos.y-4)<.12f);
    check("distant floor-call requests are rejected",!h.nightCityRequest(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,100,1,3));
    check("old-life requests are rejected",!h.nightCityRequest(cid,h.pvpm.epoch,h.pvpm.find(cid)->life-1,100,0,3));
    const auto packet=h.nightCitySnapshot();check("duplicate lift snapshots are ignored",!c.nightCityRead(packet));
    check("malformed lift state is rejected atomically",!c.nightCityRead("NC 1 999 nan")&&!c.nightCityRead(packet+" garbage"));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.10f,.15f);
    call(c,0,3,20);advance(2);check("observer can reconnect while a lift is in service",o.net.reconnectTransport());advance(7);for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    // Recovery needs live simulation ticks to emit the next complete snapshot.
    // A zero-dt drain alone freezes its publication timer.
    advance(.6f);drain(400);
    logLine("[night-city] loss journey floors %d %d %d phases %d %d %d clocks %.3f %.3f %.3f owner-y %.3f trips %d %d %d",h.nightCity.lifts[0].floor,c.nightCity.lifts[0].floor,o.nightCity.lifts[0].floor,h.nightCity.lifts[0].phase,c.nightCity.lifts[0].phase,o.nightCity.lifts[0].phase,h.nightCity.clock,c.nightCity.clock,o.nightCity.clock,c.player.pos.y,h.nightCity.lifts[0].trip,c.nightCity.lifts[0].trip,o.nightCity.lifts[0].trip);
    check("loss and duplication converge without duplicated trips",h.nightCity.lifts[0].floor==3&&c.nightCity.lifts[0].floor==3&&o.nightCity.lifts[0].floor==3&&std::fabs(c.player.pos.y-12)<.2f);
    // Walk the switchback stairs with normal player physics, not teleporting.
    place(h,{-27.8f,0,-5.7f});h.player.yaw=PI;
    auto walk=[&](Vec3 goal,float limit){const float dt=.02f;for(float t=0;t<limit;t+=dt){Vec3 d=goal-h.player.pos;d.y=0;if(length(d)<.18f)return true;h.player.yaw=std::atan2(-d.x,-d.z);h.keys[g_set.key[ACT_FORWARD]]=true;h.frameTime=dt;h.updatePlayer(dt);}h.clearGameplayInput();return false;};
    bool stairs=true;for(int f=0;f<3;++f){stairs&=walk({-27.8f,float(f*4+2),-.95f},3);stairs&=walk({-25.6f,float(f*4+2),-.95f},2);stairs&=walk({-25.6f,float((f+1)*4),-5.7f},3);if(f<2)stairs&=walk({-27.8f,float((f+1)*4),-5.7f},2);}
    h.clearGameplayInput();logLine("[night-city] stair endpoint %.3f %.3f %.3f",h.player.pos.x,h.player.pos.y,h.player.pos.z);
    check("normal human movement reaches roof by all three stair flights",stairs&&std::fabs(h.player.pos.y-12)<.15f);
    place(h,map->ffaSpawns[0]);bool street=walk({-27,0,6},3)&&walk({-27,0,13},4);h.clearGameplayInput();
    check("ground spawn can walk through doorway onto street",street&&h.player.pos.z>12);
    place(h,{-17,8,4});bool bridge=walk({-11,8,4},3)&&walk({0,8,4},4)&&walk({17,8,4},5);h.clearGameplayInput();
    logLine("[night-city] central link endpoint %.3f %.3f %.3f",h.player.pos.x,h.player.pos.y,h.player.pos.z);
    check("central bridge connects both towers through the light gallery",bridge&&std::fabs(h.player.pos.y-8)<.1f);
    for(float sign:{-1.f,1.f}){const float y=sign<0?4.f:8.f;place(h,{sign*22,y,-6});bool linked=walk({sign*22,y,-18},5)&&walk({sign*6,y,-18},6);h.clearGameplayInput();
        logLine("[night-city] north link %.0f endpoint %.3f %.3f %.3f",sign,h.player.pos.x,h.player.pos.y,h.player.pos.z);
        check("north tower is reachable through a complete elevated route",linked&&std::fabs(h.player.pos.y-y)<.15f);}
    roles(false);place(h,{0,0,25});place(c,{-18,4,6});place(o,{5,0,25});
    h.nightCity.roomStarted.fill(-1);h.nightCity.sync=0;drain(150);
    check("infected entry does not start the room timer",h.nightCity.roomStarted[0]<0);
    h.pvpm.find(hid)->alive=false;h.pvpm.find(hid)->respawnAt=-1;place(h,{-18,4,6});drain(100);
    check("dead human does not start the room timer",h.nightCity.roomStarted[0]<0);
    h.pvpm.find(hid)->alive=true;h.infectionBroadcastState();drain(100);
    const float start=h.nightCity.roomStarted[0];
    check("first living human starts a five second lit phase",start>=0&&nightCityRoomPowered(start,h.nightCity.clock)&&nightCityRoomRemaining(start,h.nightCity.clock)>4.9f);
    check("room clocks replicate to both peers",std::fabs(c.nightCity.roomStarted[0]-start)<.001f&&std::fabs(o.nightCity.roomStarted[0]-start)<.001f);
    check("rooms activate independently",h.nightCity.roomStarted[1]<0&&h.nightCity.roomStarted[2]<0);
    const auto savedRooms=c.nightCity.roomStarted;const float savedClock=c.nightCity.clock;
    ++h.nightCity.sequence;const auto complete=h.nightCitySnapshot();--h.nightCity.sequence;
    check("invalid room timestamps reject the entire snapshot",!c.nightCityRead(complete.substr(0,complete.rfind(' '))+" nan")&&c.nightCity.roomStarted==savedRooms&&c.nightCity.clock==savedClock);
    h.pointCount=0;h.nightCityLights(4,true);check("lit room provides a real local light",h.pointCount==1&&h.pointColor[1]>3);
    const float roomDarkness=h.infectionLightingForLocal().darkness;
    h.curWeapon=W_M4;auto& gun=h.weapons[W_M4];gun.mag=20;gun.cooldown=gun.reloadTimer=gun.switchTimer=0;gun.reloading=false;
    h.tryFire();check("human can fire inside a powered light room",gun.mag==19);
    h.pvpm.find(cid)->protectUntil=0;const float hpBefore=h.pvpm.find(cid)->health;
    check("host accepts firearm damage inside a lit room",h.pvpDamage(hid,cid,20,false,h.player.pos,W_M4)&&h.pvpm.find(cid)->health<hpBefore);
    place(h,{0,0,25});check("entering room never increases global outdoor exposure",h.infectionLightingForLocal().darkness==roomDarkness&&roomDarkness==1);
    advance(4.7f);check("room remains lit before five seconds",nightCityRoomPowered(start,h.nightCity.clock));
    place(h,{-18,4,6});advance(.6f);
    check("room turns off after five seconds even after reentry",!nightCityRoomPowered(start,h.nightCity.clock)&&h.nightCity.roomStarted[0]==start);
    check("both peers observe the same blackout",!nightCityRoomPowered(c.nightCity.roomStarted[0],c.nightCity.clock)&&!nightCityRoomPowered(o.nightCity.roomStarted[0],o.nightCity.clock));
    h.pointCount=0;h.nightCityLights(4,true);check("unpowered room removes actual illumination",h.pointCount==0);
    gun.cooldown=gun.switchTimer=0;gun.mag=20;h.tryFire();check("blackout does not jam firearms",gun.mag==19);
    check("blackout firearm damage reaches the host health state",h.pvpDamage(hid,cid,20,false,h.player.pos,W_M4));
    place(o,{26,8,6});drain(180);const float second=h.nightCity.roomStarted[1];
    check("remote human independently activates second room",second>start+5&&std::fabs(c.nightCity.roomStarted[1]-second)<.001f);
    advance(39.3f);check("lights remain off for the full forty seconds",!nightCityRoomPowered(start,h.nightCity.clock));
    for(auto* g:{&h,&c,&o})g->net.setTestImpairment(.1f,.15f);
    advance(.8f);check("lights return after forty dark seconds",nightCityRoomPowered(start,h.nightCity.clock));
    check("light phase converges despite packet loss and duplication",nightCityRoomPowered(c.nightCity.roomStarted[0],c.nightCity.clock)&&nightCityRoomPowered(o.nightCity.roomStarted[0],o.nightCity.clock));
    advance(5);for(auto* g:{&h,&c,&o})g->net.setTestImpairment(0,0);
    check("light cycle repeats automatically",!nightCityRoomPowered(start,h.nightCity.clock));
    place(h,{-27,0,-6.7f});h.pointCount=0;h.nightCityLights(4,false);
    check("dark stairs have bounded blue or purple flare lights",h.pointCount>0&&h.pointCount<=4&&h.pointColor[2]>h.pointColor[1]);
    place(h,{-18,4,6});place(c,{-18,4,7.2f});c.player.yaw=0;c.netPushLocal();drain(150);h.pvpm.find(hid)->protectUntil=0;
    check("infected claws remain dangerous in light rooms",h.pvpDamage(cid,hid,18,false,c.player.pos,-2));
    // Board a descending car through its actual window using normal owner
    // movement. No teleport, invulnerability or host-written rider poses.
    roles(false);place(h,nightCityLiftOrigin(0)+Vec3(0,12,-.4f));place(c,{0,0,25});place(o,{5,0,25});drain(180);
    check("host can summon occupied car downward",h.nightCityRequest(hid,h.pvpm.epoch,h.pvpm.find(hid)->life,200,0,0));
    for(int i=0;i<160&&h.nightCity.lifts[0].phase!=NC_MOVING;++i)tick();
    advance(.8f);const float carHeight=nightCityLiftHeight(c.nightCity.lifts[0],c.nightCity.clock);
    place(c,nightCityLiftOrigin(0)+Vec3(0,carHeight,2.35f));c.player.onGround=false;c.keys[g_set.key[ACT_FORWARD]]=true;c.keys[g_set.key[ACT_JUMP]]=true;
    bool boarded=false,bodyClear=true,climbed=false;
    for(int i=0;i<26;++i){tick();climbed|=c.nightCity.vaultLift==0;bodyClear&=!c.circleBlocked(c.player.pos.x,c.player.pos.z,c.player.pos.y+.03f,.35f,1.7f,0);}
    c.clearGameplayInput();const float after=nightCityLiftHeight(c.nightCity.lifts[0],c.nightCity.clock);boarded=nightCityInCab(c.player.pos,0,after);
    logLine("[night-city] window entry feet %.3f %.3f %.3f car=%.3f climbed=%d clear=%d",c.player.pos.x,c.player.pos.y,c.player.pos.z,after,climbed,bodyClear);
    check("infected climbs through a moving window",climbed&&boarded&&h.nightCity.lifts[0].phase==NC_MOVING);
    check("window traversal never overlaps a solid frame",bodyClear);
    drain(200);remote=h.net.findById(cid);
    check("host receives the boarded owner's normal pose",remote&&length(Vec3(remote->rx,remote->ry,remote->rz)-c.player.pos)<.3f);
    h.pvpm.find(hid)->protectUntil=0;h.pvpm.find(cid)->infection.nextStrike=0;
    check("infected can damage a passenger after moving-window entry",h.pvpDamage(cid,hid,18,false,c.player.pos,-2));
    const float cabinH=nightCityLiftHeight(c.nightCity.lifts[0],c.nightCity.clock);const Vec3 center=nightCityLiftOrigin(0)+Vec3(0,cabinH,0);
    check("rear access window is physically open",!c.circleBlocked(center.x,center.z+1.7f,center.y+.56f,.35f,1.8f,0));
    check("window jamb still blocks a body",c.circleBlocked(center.x+1.4f,center.z+1.7f,center.y+.56f,.35f,1.8f,0));
    check("side cage remains solid",c.circleBlocked(center.x+1.6f,center.z,center.y+.56f,.35f,1.8f,0));
    place(c,center+Vec3(0,0,2.35f));c.player.onGround=false;c.nightCityVaultMove(.02f,{0,0,-1});
    c.pvpm.find(cid)->alive=false;check("death interrupts window climbing",!c.nightCityVaultMove(.02f,{0,0,-1})&&c.nightCity.vaultLift<0);
    // The lock changes in the middle of a round, counts waiting infected, and
    // never awards a death or a fresh health bar to an existing Screamer.
    roles(false);auto* s=h.pvpm.find(cid);s->infection.kind=s->infection.selected=INFECTION_SCREAMER;s->infection.screamUsed=0;c.infectionPreference=INFECTION_SCREAMER;
    check("minority infected can scream",h.infectionScream(cid,h.pvpm.epoch,s->life));
    const int life=s->life,deaths=s->deaths;const float hpCurrent=s->health;h.pvpm.find(oid)->team=INFECTION_INFECTED;h.net.applyPvpTeam(oid,INFECTION_INFECTED);h.infectionClassUpdate(0);
    check("majority locks Screamer in the current round",h.pvpm.infectionScreamerLocked()&&s->infection.kind==INFECTION_RUNNER);
    check("forced fallback preserves life deaths and health",s->life==life&&s->deaths==deaths&&s->alive&&s->health<=hpCurrent);
    check("lock cancels active human reveal",h.infectionScreamRemaining()==0);
    check("locked class and ability requests are denied",!h.infectionChooseClass(cid,h.pvpm.epoch,s->life,INFECTION_SCREAMER)&&!h.infectionScream(cid,h.pvpm.epoch,s->life));
    h.pvpm.find(oid)->alive=false;h.pvpm.find(oid)->respawnAt=h.pvpm.t+2;h.pvpm.find(oid)->respawnRequested=true;
    check("respawning infected still count toward majority",h.pvpm.infectionScreamerLocked());
    auto respawn=h.pvpm;auto* returning=respawn.find(cid);returning->alive=false;returning->respawnAt=respawn.t;
    respawn.spawnNow(cid,[](const Vec3&,const Vec3&){return true;});
    check("a locked saved Screamer preference spawns as Runner",returning->alive&&returning->infection.kind==INFECTION_RUNNER&&returning->infection.selected==INFECTION_SCREAMER);
    respawn.find(oid)->connected=false;returning->alive=false;returning->respawnAt=respawn.t;respawn.spawnNow(cid,[](const Vec3&,const Vec3&){return true;});
    check("a later balanced respawn restores saved Screamer preference",returning->alive&&returning->infection.kind==INFECTION_SCREAMER);
    h.infectionBroadcastState();drain(200);check("peers agree on locked class and reveal",c.pvpm.infectionScreamerLocked()&&o.pvpm.infectionScreamerLocked()&&c.pvpm.find(cid)->infection.kind==INFECTION_RUNNER&&c.infectionScreamRemaining()==0);
    h.pvpm.find(oid)->connected=false;check("disconnect restores class availability at equality",!h.pvpm.infectionScreamerLocked());
    check("reselecting preferred Screamer after unlock can redeploy",h.infectionChooseClass(cid,h.pvpm.epoch,s->life,INFECTION_SCREAMER)&&!s->alive&&s->deaths==deaths);
    h.pvpm.find(oid)->connected=true;h.pvpStart(PVP_INFECTION);drain(350);
    check("round restart resets both cars queues and call history",h.nightCity.lifts[0].floor==0&&h.nightCity.lifts[0].queue==0&&h.nightCity.requests.empty());
    check("round restart resets all light triggers",h.nightCity.roomStarted==std::array<float,3>{{-1,-1,-1}}&&c.nightCity.roomStarted==h.nightCity.roomStarted);
    h.audio.initOffline(false,false);h.audio.setMasterVolume(1);h.audio.setSfxVolume(1);
    for(auto sound:{SND_NIGHT_LIFT_MOTOR,SND_NIGHT_LIFT_DOOR,SND_NIGHT_LIFT_CHIME}){h.audio.resetVoices();h.audio.play(sound,.5f);std::vector<short> pcm(44100*2);h.audio.renderOffline(pcm.data(),44100);int peak=0,clipped=0;for(short sample:pcm){peak=std::max(peak,std::abs(int(sample)));clipped+=std::abs(int(sample))>=32760;}check("lift cue is audible without clipping",peak>100&&clipped<10);}
    cleanup();logLine("[night-city] summary %d passed %d failed",pass,fail);return fail;
}
