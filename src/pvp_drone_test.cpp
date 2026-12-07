// Actual gadget input and blast-resolution regressions. Live peer synchronization
// is exercised separately by pvp_drone_net_test.cpp.
#include "game.h"
#include "mapdef.h"
#include "pvp_drone_model.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
int runPvpDroneRenderTests(Game&);

int runPvpDroneTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[pvpdrone] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    const auto settings=g_set;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    {
        armory::Loadout loadout;loadout.lethal=loadout.tactical=GT_DRONE;
        armory::normalize(loadout,prog::g_prof);
        check("saved classes cannot carry the PvP drone into ordinary modes",loadout.lethal==GT_FRAG&&loadout.tactical==GT_FLASH);
    }
    {
        MeshBuilder body,rotor,lights;pvpBuildDroneModel(body,rotor,lights);
        bool valid=true;size_t triangles=0;
        for(const auto* mesh:{&body,&rotor,&lights}) {
            valid&=!mesh->vertices.empty()&&!mesh->indices.empty()&&mesh->indices.size()%3==0;
            triangles+=mesh->indices.size()/3;
            for(const auto& v:mesh->vertices)valid&=std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z)&&length(v.pos)<4&&length(v.normal)>.5f;
            for(auto i:mesh->indices)valid&=i<mesh->vertices.size();
        }
        check("original drone body rotors and lights produce finite bounded indexed 3D geometry",valid&&triangles>50&&triangles<20000);
    }
    {
        PvpDroneEvent event;event.epoch=77;event.event=5;event.owner=1;event.life=3;event.request=7;event.charges=2;event.started=10.125f;event.until=14.125f;
        event.origin={1,2,-3};event.yaw=.45f;event.name="RECON \"SCOUT\"";event.targets={{2,4},{3,2}};
        const auto encoded=pvpEncodeDrone(event);PvpDroneEvent copy;
        check("four-second scan event round trips names target lives and flight origin",pvpDecodeDrone(encoded.c_str(),copy)&&copy.epoch==77&&copy.event==5&&copy.owner==1&&copy.life==3&&copy.request==7&&copy.charges==2&&copy.name==event.name&&copy.targets.size()==2&&copy.targets[0].id==2&&copy.targets[0].life==4&&length(copy.origin-event.origin)<.001f&&std::fabs(copy.until-copy.started-4.f)<.001f);
        const char* bad[]={"PG 77","PG 0 1 1 1 1 2 0 4000 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 3000 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 4001 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 nan 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 0 0 0 0 1 1 1 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 0 0 0 0 2 2 1 2 1 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 0 0 0 0 1 2 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 0 0 0 0 16 \"SCOUT\"","PG 77 1 1 1 1 3 0 4000 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 0 2 0 4000 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 1 2 0 4000 0 0 0 0 0 \"SCOUT\" trailing"};
        bool rejected=true;for(const auto* line:bad)rejected&=!pvpDecodeDrone(line,copy)&&copy.event==5&&copy.name==event.name;
        check("malformed scan events reject atomically without changing accepted state",rejected);
    }
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const auto* map=mapDefByKey("foundry");
    check("drone regression has a real PvP arena",map!=nullptr);
    if(!map){prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;return failed;}

    // Keep impacts at the edge of the shared radius so both baseline and boosted
    // hits are nonlethal. This measures real health loss rather than a constant.
    auto blastLoss=[&](bool pvp,int type,bool launcher,bool soldier){
        g.pvpStop();g.net.leave();g.net.host(0,!pvp,0,"BLAST_TEST");
        g.gameMode=pvp?MODE_PRACTICE:MODE_SURVIVAL;g.mapIndex=0;
        g.colliders.clear();g.enemies.clear();g.smokes.clear();g.grenadesList.clear();
        g.state=ST_PLAY;g.player.health=100;g.player.armor=0;g.spawnShield=0;
        g.player.pos={};g.player.vel={};g.throwReset();
        if(pvp)g.pvpStart(PVP_TDM);
        g.player.pos={};g.player.health=100;g.player.armor=0;g.spawnShield=0;
        if(auto* me=g.pvpm.find(g.net.myId())){me->pos={};me->health=100;me->armor=0;me->protectUntil=0;}
        g.netPushLocal();
        Grenade grenade;grenade.pos={0,0,-6};grenade.type=type;grenade.impact=launcher;
        grenade.owner=soldier?1:0;grenade.throwOwner=soldier?0:g.net.myId();grenade.throwTeam=g.net.myTeam();
        grenade.throwId=1;grenade.radius=launcher?7.2f:8.f;grenade.dmg=launcher?252.f:165.f;
        grenade.selfDmg=launcher?150.f*(58.f/165.f):58.f;
        if(type!=GT_FRAG)grenade.dmg=grenade.selfDmg=0;
        g.throwDetonate(grenade);g.netHandleEvents();
        return 100.f-g.player.health;
    };
    const float ordinaryFrag=blastLoss(false,GT_FRAG,false,false);
    const float pvpFrag=blastLoss(true,GT_FRAG,false,false);
    check("real PvP frag impact deals exactly 2.5 times ordinary player damage",ordinaryFrag>0&&std::fabs(pvpFrag-ordinaryFrag*2.5f)<.02f);
    const float ordinaryLauncher=blastLoss(false,GT_FRAG,true,false);
    const float pvpLauncher=blastLoss(true,GT_FRAG,true,false);
    check("the PvP frag boost does not alter launcher damage",ordinaryLauncher>0&&std::fabs(pvpLauncher-ordinaryLauncher)<.02f);
    const float ordinarySoldier=blastLoss(false,GT_FRAG,false,true);
    const float pvpSoldier=blastLoss(true,GT_FRAG,false,true);
    check("the PvP frag boost does not alter soldier grenade damage",ordinarySoldier>0&&std::fabs(pvpSoldier-ordinarySoldier)<.02f);
    check("flash and smoke remain non-damaging in PvP",blastLoss(true,GT_FLASH,false,false)==0&&blastLoss(true,GT_SMOKE,false,false)==0);

    auto ready=[&](){
        g.pvpStop();g.net.leave();g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;
        g.buildLevel();g.resetGame();g.state=ST_PLAY;g.playerName="RECON_OWNER";
        g.net.host(0,false,map->id,"RECON_OWNER");g.pvpStart(PVP_TDM);
        for(int id:{2,3}) {
            auto& participant=g.pvpm.addPlayer(id,id==2?1:0,id==2?"TARGET":"FRIEND");
            participant.life=1;participant.alive=true;participant.health=100;participant.pos={float(id*4),0,0};
            NetPlayer peer;peer.id=id;peer.team=participant.team;peer.name=participant.name;peer.pvpLife=peer.ownerLife=1;
            peer.alive=true;peer.health=100;peer.x=participant.pos.x;g.net.players().push_back(peer);
        }
        g.clearGameplayInput();g.grenadeType=GT_DRONE;g.throwTimer=g.meleeTimer=0;
    };
    ready();
    check("a fresh PvP life has three selectable named drones",g.pvpDroneCharges==3&&g.grenadeCount(GT_DRONE)==3&&std::string(grenadeName(GT_DRONE))=="DRONE");
    g.gadgetKit[0]=GT_SMOKE;g.gadgetKit[1]=GT_DRONE;g.gadgetKit[2]=GT_GUNSHIP;
    g.grenadeType=GT_SMOKE;g.cycleGrenadeType();const bool selected=g.grenadeType==GT_DRONE;
    g.cycleGrenadeType();const bool shipSelected=g.grenadeType==GT_GUNSHIP;g.cycleGrenadeType();
    check("PvP cycles only the three equipped gadgets and wraps back to the first",g.gadgetSlots()==3&&selected&&shipSelected&&g.grenadeType==GT_SMOKE);
    g.gadgetKit[0]=GT_FRAG;g.gadgetKit[1]=GT_AIR;g.gadgetKit[2]=GT_ANTIAIR;
    g.grenadeType=GT_FRAG;g.cycleGrenadeType();const bool airSelected=g.grenadeType==GT_AIR;
    g.cycleGrenadeType();const bool aaSelected=g.grenadeType==GT_ANTIAIR;g.cycleGrenadeType();
    check("changing the kit exposes selected support equipment without leaking unequipped gadgets",airSelected&&aaSelected&&g.grenadeType==GT_FRAG);
    g.grenadeType=GT_DRONE;
    const int key=g_set.key[ACT_GRENADE];g.keys[key]=g.pressed[key]=true;g.updateGrenadeInput(.02f);g.pressed[key]=false;
    g.updateGrenadeInput(5.f);
    check("a held drone cannot cook detonate or consume its charge",g.cooking&&g.pvpDroneCharges==3&&!g.pvpDroneScanning()&&g.grenadesList.empty());
    g.keys[key]=false;g.updateGrenadeInput(.02f);
    const int event=g.pvpDroneScanEvent;const float deadline=g.pvpDroneScanUntil;
    check("releasing the drone consumes one charge and starts the launch animation",g.pvpDroneCharges==2&&g.pvpDroneScanning()&&g.pvpDroneLaunchT>0&&event>0&&!g.cooking&&g.grenadesList.empty());
    check("the host fixes the scan lifetime at exactly four seconds",std::fabs(deadline-g.pvpm.t-4.f)<.001f);
    check("drone box authority is limited to living captured enemies",g.pvpDroneCanReveal(2)&&!g.pvpDroneCanReveal(3)&&!g.pvpDroneCanReveal(g.pvpLocalId())&&!g.pvpDroneCanReveal(999));
    g.pvpm.find(2)->alive=false;check("a target death immediately removes its reveal",!g.pvpDroneCanReveal(2));
    g.pvpm.find(2)->alive=true;g.pvpm.find(2)->life++;
    check("a target's new life cannot inherit an earlier drone reveal",!g.pvpDroneCanReveal(2));
    g.throwTimer=0;g.throwGrenade();g.pvpDroneActivate(g.pvpLocalId(),g.pvpAppliedLife,99);
    check("repeat requests cannot consume again or extend the original deadline",g.pvpDroneCharges==2&&g.pvpDroneScanEvent==event&&std::fabs(g.pvpDroneScanUntil-deadline)<.001f);
    g.pvpm.t=deadline-.01f;check("scan is still active immediately before its deadline",g.pvpDroneScanning());
    g.pvpm.t=deadline;g.pvpDroneUpdate(0);
    check("the scan ends at its four-second deadline",!g.pvpDroneScanning()&&g.pvpDroneScanUntil==0);
    check("replaying a rejected overlapping request after expiry cannot spend stock",!g.pvpDroneActivate(g.pvpLocalId(),g.pvpAppliedLife,99)&&g.pvpDroneCharges==2);
    g.pvpDroneRequest=99;g.throwTimer=0;g.pvpDroneRelease();
    check("a second independent scan consumes only the second drone",g.pvpDroneCharges==1&&g.pvpDroneScanning()&&std::fabs(g.pvpDroneScanUntil-g.pvpm.t-4.f)<.001f);
    g.pvpm.t=g.pvpDroneScanUntil;g.pvpDroneUpdate(0);g.throwTimer=0;g.pvpDroneRelease();
    check("the third drone remains usable for another full four-second scan",g.pvpDroneCharges==0&&g.pvpDroneScanning()&&std::fabs(g.pvpDroneScanUntil-g.pvpm.t-4.f)<.001f);
    const int exhaustedEvent=g.pvpDroneScanEvent;
    g.pvpm.t=g.pvpDroneScanUntil;g.pvpDroneUpdate(0);g.throwTimer=0;g.pvpDroneRelease();
    check("a fourth launch is denied until the next life",g.pvpDroneCharges==0&&!g.pvpDroneScanning()&&g.pvpDroneScanEvent==exhaustedEvent);
    {
        // Kill resupply on the authority: the operator is out of drones, so an enemy kill earns one.
        const int me=g.pvpLocalId();auto* self=g.pvpm.find(me);
        g.pvpHandleKill(me,2,false);
        check("an enemy kill with no drones left grants exactly one drone to the HUD and the authoritative stock",g.pvpDroneCharges==1&&self->droneCharges==1&&g.grenadeCount(GT_DRONE)==1&&self->droneGrant==1);
        g.pvpm.find(2)->alive=true;g.pvpHandleKill(me,2,false);
        check("a kill while a drone is still in stock grants nothing",g.pvpDroneCharges==1&&self->droneCharges==1&&self->droneGrant==1);
        g.throwTimer=0;g.pvpDroneRelease();
        check("the earned drone launches a normal four-second scan",g.pvpDroneCharges==0&&self->droneCharges==0&&g.pvpDroneScanning()&&std::fabs(g.pvpDroneScanUntil-g.pvpm.t-4.f)<.001f);
        g.pvpm.find(2)->alive=true;g.pvpHandleKill(me,2,false);
        check("emptying the stock again makes the next kill earn another drone, even mid-scan",g.pvpDroneCharges==1&&self->droneCharges==1&&self->droneGrant==2&&g.pvpDroneScanning());
        g.pvpm.find(2)->alive=true;g.pvpm.find(me)->droneCharges=g.pvpDroneCharges=0;
        g.pvpHandleKill(-1,2,false);
        check("a non-player death never resupplies anyone",g.pvpDroneCharges==0&&self->droneCharges==0);
    }

    ready();
    // Deliberately deliver inventory acknowledgements and accepted scans in
    // different orders. Their request revisions share one per-life account.
    const int id=g.pvpLocalId(),ep=g.pvpm.epoch,alive=g.pvpAppliedLife;
    auto ack=[&](int request,int stock,int accepted,float until=0){return "PA "+std::to_string(ep)+" "+std::to_string(id)+" "+std::to_string(alive)+" "+std::to_string(request)+" "+std::to_string(stock)+" "+std::to_string(accepted)+" "+std::to_string((int)std::lround(until*1000.f));};
    auto scan=[&](int request,int stock,float start){PvpDroneEvent e;e.epoch=ep;e.event=request;e.owner=id;e.life=alive;e.request=request;e.charges=stock;e.started=start;e.until=start+4;e.name="RECON_OWNER";e.targets={{2,1}};return pvpEncodeDrone(e);};
    g.pvpm.t=14.1f;g.pvpDroneRequest=g.pvpDronePending=2;g.pvpDroneCharges=1;
    check("an early accepted acknowledgement keeps the launch pending for its scan",g.pvpDroneRead(ack(2,1,1,18).c_str())&&g.pvpDroneCharges==1&&g.pvpDronePending==2);
    check("a delayed earlier scan cannot refill stock while a newer request is pending",g.pvpDroneRead(scan(1,2,10).c_str())&&g.pvpDroneCharges==1&&g.pvpDronePending==2&&!g.pvpDroneScanning());
    check("the matching scan completes the pending request with one drone left",g.pvpDroneRead(scan(2,1,14).c_str())&&g.pvpDroneCharges==1&&g.pvpDronePending==0&&g.pvpDroneScanning());
    check("old acknowledgements and scan replay cannot refill spent drones",!g.pvpDroneRead(ack(1,2,1,14).c_str())&&!g.pvpDroneRead(scan(1,2,10).c_str())&&g.pvpDroneCharges==1);
    g.pvpm.t=18.1f;g.pvpDroneRequest=g.pvpDronePending=3;g.pvpDroneCharges=0;
    check("a rejected request restores its predicted charge without starting a scan",g.pvpDroneRead(ack(3,1,0).c_str())&&g.pvpDroneCharges==1&&g.pvpDronePending==0&&!g.pvpDroneScanning());
    g.pvpDroneRequest=g.pvpDronePending=4;g.pvpDroneCharges=0;
    check("a final scan arriving before its acknowledgement spends once",g.pvpDroneRead(scan(4,0,18.1f).c_str())&&g.pvpDroneCharges==0&&g.pvpDronePending==0&&g.pvpDroneScanning());
    check("late rejected acknowledgements cannot refund a newer accepted scan",!g.pvpDroneRead(ack(3,1,0).c_str())&&!g.pvpDroneRead(ack(4,0,1,22.1f).c_str())&&g.pvpDroneCharges==0);
    auto* remote=g.pvpm.find(2);remote->droneCharges=0;remote->droneRequest=remote->droneAcceptedRequest=9;
    auto snapshot=g.pvpm.snapshot();for(auto& peer:snapshot.pl)if(peer.id==2)++peer.life;g.pvpm.apply(snapshot);
    check("a remote respawn snapshot resets the per-life inventory request revisions",g.pvpm.find(2)->droneCharges==3&&g.pvpm.find(2)->droneRequest==0&&g.pvpm.find(2)->droneAcceptedRequest==0);

    ready();g.pvpm.t=10;g.pvpDroneRequest=g.pvpDronePending=1;g.pvpDroneCharges=2;
    const std::string missingScanAck="PA "+std::to_string(g.pvpm.epoch)+" "+std::to_string(g.pvpLocalId())+" "+std::to_string(g.pvpAppliedLife)+" 1 2 1 14000";
    const bool acceptedWithoutScan=g.pvpDroneRead(missingScanAck.c_str());g.pvpDroneUpdate(0);
    check("an acknowledgement alone never grants enemy reveal",acceptedWithoutScan&&g.pvpDronePending==1&&g.pvpDroneCharges==2&&!g.pvpDroneScanning()&&!g.pvpDroneCanReveal(2));
    g.pvpm.t=14;g.pvpDroneUpdate(0);
    check("a missing scan event cannot lock the two remaining drones past its deadline",g.pvpDronePending==0&&g.pvpDroneCharges==2&&!g.pvpDroneScanning());

    ready();
    {
        // "PR" line: the host tells the killer a kill with an empty stock earned a drone.
        const int rid=g.pvpLocalId(),rep=g.pvpm.epoch,rlife=g.pvpAppliedLife;auto* self=g.pvpm.find(rid);
        auto supply=[&](int stock,int grant,int epoch,int owner,int lifeOf){return "PR "+std::to_string(epoch)+" "+std::to_string(owner)+" "+std::to_string(lifeOf)+" "+std::to_string(stock)+" "+std::to_string(grant);};
        self->droneCharges=g.pvpDroneCharges=0;
        check("a host resupply line gives the empty killer one drone",g.pvpDroneRead(supply(1,1,rep,rid,rlife).c_str())&&g.pvpDroneCharges==1&&self->droneCharges==1&&self->droneGrant==1);
        g.pvpDroneCharges=0;self->droneCharges=0;
        check("a replayed resupply line cannot refund a launched drone",!g.pvpDroneRead(supply(1,1,rep,rid,rlife).c_str())&&g.pvpDroneCharges==0&&self->droneCharges==0&&self->droneGrant==1);
        const std::string bad[]={supply(1,2,rep+1,rid,rlife),supply(1,2,rep,rid+1,rlife),supply(1,2,rep,rid,rlife-1),supply(1,2,rep,rid,rlife+1),supply(0,2,rep,rid,rlife),
            supply(PVP_DRONE_CHARGES,2,rep,rid,rlife),supply(1,0,rep,rid,rlife),supply(1,2,rep,rid,rlife)+" 9","PR x y z","PR "+std::to_string(rep)};
        bool rejected=true;for(const auto& line:bad)rejected&=!g.pvpDroneRead(line.c_str());
        check("wrong-epoch other-owner stale-life future-life empty full zero-grant trailing and malformed resupply lines are rejected",rejected&&g.pvpDroneCharges==0&&self->droneCharges==0&&self->droneGrant==1);
        check("a newer resupply line is accepted after the older one",g.pvpDroneRead(supply(1,2,rep,rid,rlife).c_str())&&g.pvpDroneCharges==1&&self->droneGrant==2);
        self->droneCharges=g.pvpDroneCharges=0;g.pvpDroneRequest=g.pvpDronePending=7;
        check("a launch the host has not processed yet is still deducted from the resupplied stock",g.pvpDroneRead(supply(1,3,rep,rid,rlife).c_str())&&g.pvpDroneCharges==0&&self->droneCharges==1&&g.pvpDronePending==7);
    }

    ready();const int life=g.pvpAppliedLife;
    check("invalid owners and wrong-life requests cannot spend a fresh charge",!g.pvpDroneActivate(999,life,1)&&!g.pvpDroneActivate(g.pvpLocalId(),life+1,1)&&g.pvpDroneCharges==3&&!g.pvpDroneScanning());
    g.state=ST_PAUSE;g.pressed[key]=g.keys[key]=true;g.updateGrenadeInput(.02f);g.keys[key]=false;g.updateGrenadeInput(.02f);
    check("paused input cannot deploy a drone",g.pvpDroneCharges==3&&!g.pvpDroneScanning());
    g.state=ST_PLAY;g.clearGameplayInput();g.pvpDroneRelease();
    g.pvpm.find(g.pvpLocalId())->alive=false;g.state=ST_DEAD;g.pvpDroneUpdate(0);
    check("operator death disables an active scan immediately",!g.pvpDroneScanning());

    g.pvpStop();g.net.leave();g.state=ST_PLAY;g.gameMode=MODE_SURVIVAL;g.grenadeType=GT_SMOKE;
    g.gadgetKit[0]=2;g.gadgetKit[1]=3;g.gadgetKit[2]=5; // smoke / air / anti-air in the ordinary pool
    g.cycleGrenadeType();const bool ordinaryAir=g.grenadeType==GT_AIR;g.cycleGrenadeType();const bool ordinaryAntiAir=g.grenadeType==GT_ANTIAIR;
    g.pvpDroneRelease();
    check("ordinary equipped support gadgets cycle correctly and cannot deploy a drone",ordinaryAir&&ordinaryAntiAir&&g.grenadeCount(GT_DRONE)==0&&!g.pvpDroneScanning()&&g.grenadesList.empty());

    g.pvpStop();g.net.leave();
    check("drone rendered HUD and exposure regressions",runPvpDroneRenderTests(g)==0);
    prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;
    logLine("[pvpdrone] end: %d pass, %d fail",passed,failed);return failed;
}
