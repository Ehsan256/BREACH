#include "game.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <memory>
#include <sstream>

int runAntiAirNetTests(Game&) {
    int pass=0,fail=0;
    auto ck=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[antiairnet] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const bool ro=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),pilot=std::make_unique<Game>(),shooter=std::make_unique<Game>();
    auto& h=*host;auto& p=*pilot;auto& s=*shooter;
    auto cleanup=[&](){for(auto* g:{&h,&p,&s}){g->pvpStop();g->net.leave();g->clearGameplayInput();}prog::g_prof=profile;prog::g_profReadOnly=ro;prog::g_profDirty=dirty;};
    auto floor=[&](){for(auto* g:{&h,&p,&s}){g->ballisticWorld.clear();g->colliders.clear();g->colliders.push_back({{-500,-2,-500},{500,0,500}});g->buildCollisionGrid();}};
    for(auto* g:{&h,&p,&s}){g->mapIndex=worldWarMapId();g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    floor();constexpr int port=25985;
    h.net.setPreferredTeam(0);p.net.setPreferredTeam(1);s.net.setPreferredTeam(1);
    if(!h.net.host(port,false,h.mapIndex,"AA_HOST")){ck("real UDP host binds",false);cleanup();return fail;}
    p.net.beginJoin(port,"127.0.0.1","AA_PILOT");s.net.beginJoin(port,"127.0.0.1","AA_SHOOTER");
    DWORD deadline=GetTickCount()+800;do{for(auto* g:{&h,&p,&s})g->net.update(0);Sleep(2);}while((int)(deadline-GetTickCount())>0);
    ck("three real UDP participants complete their handshake",p.net.status()==NET_READY&&s.net.status()==NET_READY&&h.net.peerCount()==3);
    if(p.net.status()!=NET_READY||s.net.status()!=NET_READY){cleanup();return fail;}
    h.pvpStart(PVP_WW2);
    auto step=[&](float dt){for(auto* g:{&h,&p,&s}){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(0);}while((int)(until-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<(int)std::ceil(seconds/.02f);i++)step(.02f);drain(140);};
    auto publish=[&](){for(auto* g:{&h,&p,&s}){g->player.vel={};g->player.onGround=true;g->netPushLocal();}drain(200);};
    drain(700);advance(2.2f);floor();
    int pid=p.net.myId(),sid=s.net.myId();const int hid=h.net.myId();
    ck("WWII peers receive the same three-round anti-air inventory",h.worldWarOn()&&p.worldWarOn()&&s.worldWarOn()&&h.antiAirCount()==3&&p.antiAirCount()==3&&s.antiAirCount()==3);
    h.player.pos={-25,0,10};p.player.pos={20,0,0};s.player.pos={0,0,-25};publish();
    p.grenadeType=GT_GUNSHIP;p.throwTimer=p.meleeTimer=0;p.throwGrenade();drain(250);
    ck("remote pilot launches a healthy replicated C130",p.gunshipActive()&&h.gunshipOperator(pid)&&s.gunshipOperator(pid)&&h.gunship.flights.at(pid).health==100&&p.gunshipLocalFlight()->health==100);
    if(!p.gunshipLocalFlight()||!h.gunship.flights.count(pid)||!s.gunship.flights.count(pid)){cleanup();return fail+1;}
    const int initialLife=p.airLife(pid),flight=p.gunshipLocalFlight()->id,color=p.gunshipLocalFlight()->colorSlot;
    const GunshipFlight original=*p.gunshipLocalFlight();
    ck("clients cannot directly author aircraft damage",!s.gunshipDamage(sid,pid,flight,60)&&s.gunship.flights.at(pid).health==100);
    auto snapshot=[&](const GunshipFlight& f,int epoch){std::ostringstream out;out<<"GS "<<epoch<<' '<<f.owner<<' '<<f.life<<' '<<f.id<<' '<<f.seq<<' '<<f.request<<' '<<f.active<<' '<<f.shots<<' '<<f.age<<' '<<f.body.x<<' '<<f.body.y<<' '<<f.body.z<<' '<<f.bodyYaw<<' '<<f.center.x<<' '<<f.center.y<<' '<<f.center.z<<' '<<f.altitude<<' '<<std::quoted(f.name)<<' '<<f.team<<' '<<f.depart<<' '<<f.remaining<<' '<<f.health<<' '<<f.destroyed<<' '<<f.colorSlot<<' '<<f.lockCount<<' '<<f.incoming<<' '<<f.damageFlash;return out.str();};
    ck("host and both observers share the allocated aircraft color",h.gunship.flights.at(pid).colorSlot==color&&s.gunship.flights.at(pid).colorSlot==color);
    h.gunshipLaunch();drain(180);const int hostColor=h.gunshipLocalFlight()?h.gunshipLocalFlight()->colorSlot:-1;
    ck("concurrent aircraft have different replicated owner colors",h.gunshipActive()&&hostColor!=color&&p.gunship.flights.count(hid)&&p.gunship.flights.at(hid).colorSlot==hostColor);
    h.gunshipExit();drain(150);
    s.grenadeType=GT_ANTIAIR;s.throwGrenade();drain(250);
    if(!s.antiAirActive()||!h.antiAirOperator(sid)||!p.antiAirOperator(sid))for(auto* g:{&h,&p,&s}){
        auto unit=g->antiAir.units.find(sid);auto* actor=g->net.findById(sid);
        logLine("[antiairnet] equip peer=%d state=%d epoch=%d life=%d unit=%d/%d/%d pending=%d equippedPending=%d freecam=%d portrait=%d net=%d/%.1f/%d",
            g->net.myId(),(int)g->state,g->throwEpoch,g->airLife(sid),unit!=g->antiAir.units.end(),unit==g->antiAir.units.end()?-1:unit->second.life,unit!=g->antiAir.units.end()&&unit->second.equipped,
            g->antiAir.pending,g->antiAir.equipPending,g->freecam,g->prt.camOn,actor&&actor->alive,actor?actor->health:-1.f,actor&&actor->antiAirEquipped);
    }
    ck("remote equip is acknowledged by host and observer",s.antiAirActive()&&h.antiAirOperator(sid)&&p.antiAirOperator(sid)&&h.net.findById(sid)->antiAirEquipped);
    if(!s.antiAirActive()||!h.antiAir.units.count(sid)){cleanup();return fail+1;}
    auto ar=[&](int request,int op,bool aiming,int life=-1,int epoch=-1){std::ostringstream out;out<<"AR "<<(epoch<0?s.throwEpoch:epoch)<<' '<<(life<0?s.airLife(sid):life)<<' '<<request<<' '<<op<<' '<<aiming;return out.str();};
    auto aim=[&](){auto f=s.gunship.flights.find(pid);if(f==s.gunship.flights.end())return;Vec3 d=normalize(gunshipPlanePosition(f->second)-s.cameraPos());s.player.yaw=std::atan2(-d.x,-d.z);s.player.pitch=std::asin(clampf(d.y,-1,1));s.player.recoilYaw=s.player.recoilPitch=0;};
    auto track=[&](float seconds){s.mouseDown[1]=true;for(int i=0;i<(int)std::ceil(seconds/.02f);i++){aim();step(.02f);}drain(180);};
    auto trigger=[&](){s.mouseDown[0]=true;step(.02f);s.mouseDown[0]=false;step(.02f);drain(180);};
    s.net.sendThrowable(ar(++s.antiAir.request,2,true),true);drain(180);
    ck("host rejects a client fire request before acquisition",h.antiAir.missiles.empty()&&h.antiAirCount(sid)==3&&s.antiAirCount()==3);
    s.net.hitPlayer(pid,100,false,false,s.curWeapon);drain(180);
    ck("equipped remote launcher cannot spoof handheld hits",p.player.health==100&&h.pvpm.find(pid)->health==100);
    const int seq=h.antiAir.units.at(sid).seq;
    std::ostringstream spoof;spoof<<"AS "<<s.throwEpoch<<' '<<sid<<' '<<s.airLife(sid)<<' '<<seq+1000<<" 1 0 1 1 "<<pid<<' '<<flight<<" 1.25 0";
    s.net.sendThrowable(spoof.str(),true);drain(180);
    ck("peer state snapshots cannot change authoritative ammunition or lock",h.antiAirCount(sid)==3&&h.antiAir.units.at(sid).lock==0&&!p.antiAirRead(sid,spoof.str()));
    s.net.sendThrowable(ar(++s.antiAir.request,2,true,s.airLife(sid)-1),true);
    s.net.sendThrowable(ar(++s.antiAir.request,2,true,-1,s.throwEpoch-1),true);
    s.net.sendThrowable(ar(++s.antiAir.request,2,true)+" extra",true);drain(180);
    ck("stale life, stale epoch and malformed requests spend nothing",h.antiAirCount(sid)==3&&h.antiAir.missiles.empty());
    track(.6f);trigger();
    ck("client cannot accelerate the host acquisition clock",h.antiAirCount(sid)==3&&h.antiAir.units.at(sid).lock<ANTIAIR_LOCK_TIME);
    track(1.0f);
    ck("real remote aim acquires a teammate aircraft on the host",h.antiAir.units.at(sid).target==pid&&h.antiAir.units.at(sid).lock>=ANTIAIR_LOCK_TIME-.001f&&h.net.findById(pid)->team==h.net.findById(sid)->team);
    ck("pilot and third participant receive the missile-lock warning",p.gunshipLocalFlight()->lockCount>0&&s.gunship.flights.at(pid).lockCount>0);
    s.player.yaw+=PI;s.netPushLocal();drain(180);advance(.15f);
    ck("host clears a remote lock after its aim leaves the aircraft",h.antiAir.units.at(sid).lock==0&&h.antiAir.units.at(sid).target==0);
    track(1.6f);trigger();
    const int fireRequest=h.antiAir.units.at(sid).request;
    ck("remote trigger creates exactly one host missile and decrements all inventories",h.antiAir.missiles.size()==1&&h.antiAirCount(sid)==2&&s.antiAirCount()==2&&p.antiAirCount(sid)==2);
    if(h.antiAir.missiles.empty()){cleanup();return fail+1;}
    const int missileId=h.antiAir.missiles.front().id;
    ck("the real missile entity replicates its identity to both clients",!s.antiAir.missiles.empty()&&!p.antiAir.missiles.empty()&&s.antiAir.missiles.front().id==missileId&&p.antiAir.missiles.front().id==missileId);
    s.net.sendThrowable(ar(fireRequest,2,true),true);s.net.sendThrowable(ar(++s.antiAir.request,2,true),true);drain(180);
    ck("duplicate and cooldown-bypass requests cannot create extra missiles",h.antiAir.missiles.size()==1&&h.antiAirCount(sid)==2);
    track(.3f);
    ck("incoming missile warning reaches the airborne operator before damage",p.gunshipLocalFlight()->incoming>0&&p.gunshipLocalFlight()->health==100);
    track(1.1f);
    logLine("[antiairnet] first impact health host=%.1f pilot=%.1f observer=%.1f",h.gunship.flights.at(pid).health,p.gunshipLocalFlight()->health,s.gunship.flights.at(pid).health);
    ck("first actual guided hit replicates sixty damage to every peer",h.gunship.flights.at(pid).health==40&&p.gunshipLocalFlight()->health==40&&s.gunship.flights.at(pid).health==40);
    track(.45f);trigger();track(1.5f);
    ck("second actual guided hit destroys the same aircraft everywhere",h.gunship.flights.at(pid).destroyed&&p.gunshipLocalFlight()->destroyed&&s.gunship.flights.at(pid).destroyed&&h.gunship.flights.at(pid).health==0);
    ck("destruction exits the pilot camera and unlocks the real network body",!p.gunshipActive()&&!h.gunshipOperator(pid)&&!s.gunshipOperator(pid)&&!h.net.findById(pid)->gunshipLocked&&p.player.health==100);
    ck("only the aircraft owner is permanently denied C130",h.gunshipBroken(pid)&&p.gunshipBroken(pid)&&s.gunshipBroken(pid)&&p.grenadeCount(GT_GUNSHIP)==0&&!h.gunshipBroken(sid)&&s.grenadeCount(GT_GUNSHIP)==2);
    // The host repeats the destroyed flight for the rest of the match. A held trigger must survive those repeats.
    p.clearGameplayInput();advance(.1f);const float pilotPitch=p.player.pitch;p.player.pitch=1.5f;p.mouseDown[0]=true;bool jammed=false;const int seenFlight=p.gunshipLocalFlight()->seq;
    for(int i=0;i<60;i++){step(.02f);jammed|=p.gunship.blockFire;}p.mouseDown[0]=false;p.player.pitch=pilotPitch;drain(100);
    ck("repeated snapshots of a finished aircraft cannot lock the former pilot's trigger again",p.gunshipLocalFlight()->seq>seenFlight&&!jammed);
    const Vec3 body=p.player.pos;p.keys[g_set.key[ACT_FORWARD]]=true;advance(.2f);p.clearGameplayInput();publish();
    ck("former pilot can move again and host receives the released body",length(p.player.pos-body)>.05f&&length(Vec3(h.net.findById(pid)->x,h.net.findById(pid)->y,h.net.findById(pid)->z)-body)>.05f);
    GunshipFlight stale=original;stale.seq+=100000;
    ck("late healthy snapshot cannot resurrect a destroyed aircraft",!p.gunshipRead(0,snapshot(stale,p.throwEpoch))&&!p.gunshipActive()&&p.gunshipBroken(pid));
    p.gunshipLaunch();drain(150);
    ck("owner redeploy after destruction is rejected",!p.gunshipActive()&&p.grenadeCount(GT_GUNSHIP)==0);
    s.mouseDown[1]=false;s.antiAirToggle();drain(150);s.gunshipLaunch();drain(180);
    ck("successful anti-air shooter can still launch their own C130",s.gunshipActive()&&!s.gunshipBroken(sid)&&s.gunshipLocalFlight()->colorSlot!=color);s.gunshipExit();drain(150);
    h.pvpm.find(pid)->protectUntil=0;h.pvpm.find(pid)->armor=0;h.pvpSyncVitals(pid);drain(100);
    // WWII correctly rejects the modern weapon 0. Deliver ordinary hits using
    // the host faction's real rifle damage and its configured firing interval.
    const int rifle=worldWarWeapon(h.pvpm.find(hid)->team,0);int acceptedHits=0;
    for(int hit=0;hit<4&&h.pvpm.find(pid)->alive;hit++){
        if(h.pvpDamage(hid,pid,WEAPONS[rifle].damage,false,h.player.pos,rifle))acceptedHits++;
        advance(60.f/WEAPONS[rifle].rpm);
    }
    drain(180);
    logLine("[antiairnet] body damage weapon=%d accepted=%d host-health=%.1f pilot-health=%.1f life=%d/%d",rifle,acceptedHits,h.pvpm.find(pid)->health,p.player.health,initialLife,p.airLife(pid));
    ck("pilot body remains subject to ordinary PvP death",acceptedHits>0&&p.state==ST_DEAD&&p.player.health==0);
    advance(2.3f);
    ck("WWII pilot waits for a respawn request and retains the aircraft loss",p.state==ST_DEAD&&!h.pvpm.find(pid)->alive&&p.airLife(pid)==initialLife&&p.gunshipBroken(pid));
    // Human WWII respawns require one real Space tap after the death delay.
    // Exercise the existing request/grant transport instead of authoring life.
    p.inputKey(VK_SPACE,true,false);step(.02f);
    p.inputKey(VK_SPACE,false,false);p.pressed[VK_SPACE]=false;
    for(int i=0;i<250&&p.state==ST_DEAD;i++)step(.02f);
    drain(150);
    ck("requested respawn preserves the aircraft loss",p.state==ST_PLAY&&p.airLife(pid)>initialLife&&p.gunshipBroken(pid)&&p.grenadeCount(GT_GUNSHIP)==0&&p.antiAirCount()==3);
    p.gunshipLaunch();drain(150);ck("new-life launch still cannot repair a destroyed C130",!p.gunshipActive()&&h.gunshipBroken(pid));
    advance(6.2f);
    s.pvpStop();s.net.leave();s.throwReset();s.net.setPreferredTeam(1);s.net.beginJoin(port,"127.0.0.1","AA_LATE_OBSERVER");drain(800);advance(.3f);
    ck("late observer joins after the aircraft wreck expires",s.net.status()==NET_READY&&s.pvpOn());
    ck("late observer still receives broken support and stable owner color",s.gunshipBroken(pid)&&s.gunship.colors.count(pid)&&s.gunship.colors.at(pid)==color&&!s.gunshipOperator(pid));
    const int oldEpoch=p.throwEpoch;h.pvpStart(PVP_WW2);drain(700);advance(2.2f);floor();
    ck("new match restores C130 on host and all clients",p.throwEpoch!=oldEpoch&&!h.gunshipBroken(pid)&&!p.gunshipBroken(pid)&&!s.gunshipBroken(pid)&&p.grenadeCount(GT_GUNSHIP)==2&&s.antiAirCount()==3);
    ck("old-match destroyed state cannot poison a new match",!p.gunshipRead(0,snapshot(stale,oldEpoch))&&!p.gunshipBroken(pid));
    h.pvpStart(PVP_EVOLUTION);drain(700);
    ck("Evolution transition removes AA entities and availability everywhere",!h.antiAirAvailable()&&!p.antiAirAvailable()&&!s.antiAirAvailable()&&h.antiAir.missiles.empty()&&p.antiAir.missiles.empty()&&s.antiAirCount()==0);

    // Co-op uses the same authenticated transport and host missile simulation.
    for(auto* g:{&h,&p,&s}){g->pvpStop();g->net.leave();g->gameMode=MODE_SURVIVAL;g->resetGame();g->state=ST_PLAY;g->hostilesEnabled=false;g->clearGameplayInput();}
    floor();ck("existing co-op UDP host binds",h.net.host(port,true,h.mapIndex,"AA_COOP"));h.throwReset();
    p.net.beginJoin(port,"127.0.0.1","COOP_PILOT");s.net.beginJoin(port,"127.0.0.1","COOP_AA");drain(800);advance(.3f);floor();
    pid=p.net.myId();sid=s.net.myId();h.player.pos={-25,0,0};p.player.pos={20,0,0};s.player.pos={0,0,-25};publish();
    p.gunshipLaunch();drain(250);s.antiAirToggle();drain(250);
    ck("co-op pilot and anti-air operator replicate through existing transport",p.gunshipActive()&&s.antiAirActive()&&h.gunshipOperator(pid)&&h.antiAirOperator(sid));
    if(p.gunshipActive()&&s.antiAirActive()){
        track(1.6f);trigger();track(1.5f);
        ck("co-op guided missile causes the same sixty damage on all peers",h.gunship.flights.at(pid).health==40&&p.gunshipLocalFlight()->health==40&&s.gunship.flights.at(pid).health==40);
        track(.4f);trigger();track(1.5f);
        ck("co-op shoot-down exits camera and permanently disables owner only",h.gunshipBroken(pid)&&p.gunshipBroken(pid)&&s.gunshipBroken(pid)&&!p.gunshipActive()&&p.player.health==100&&!s.gunshipBroken(sid));
    }
    cleanup();logLine("[antiairnet] ---- %d pass, %d fail ----",pass,fail);return fail;
}
