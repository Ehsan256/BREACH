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
    const auto settings=g_set;prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    {
        prog::Class loadout=prog::classDefault(0);loadout.grenade=GT_DRONE;
        prog::classValidate(loadout,prog::g_prof);
        check("saved classes cannot carry the PvP drone into ordinary modes",loadout.grenade==GT_FRAG);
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
        PvpDroneEvent event;event.epoch=77;event.event=5;event.owner=1;event.life=3;event.started=10.125f;event.until=13.125f;
        event.origin={1,2,-3};event.yaw=.45f;event.name="RECON \"SCOUT\"";event.targets={{2,4},{3,2}};
        const auto encoded=pvpEncodeDrone(event);PvpDroneEvent copy;
        check("three-second scan event round trips names target lives and flight origin",pvpDecodeDrone(encoded.c_str(),copy)&&copy.epoch==77&&copy.event==5&&copy.owner==1&&copy.life==3&&copy.name==event.name&&copy.targets.size()==2&&copy.targets[0].id==2&&copy.targets[0].life==4&&length(copy.origin-event.origin)<.001f&&std::fabs(copy.until-copy.started-3.f)<.001f);
        const char* bad[]={"PG 77","PG 0 1 1 1 0 3000 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 0 3001 0 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 0 3000 nan 0 0 0 0 \"SCOUT\"","PG 77 1 1 1 0 3000 0 0 0 0 1 1 1 \"SCOUT\"","PG 77 1 1 1 0 3000 0 0 0 0 2 2 1 2 1 \"SCOUT\"","PG 77 1 1 1 0 3000 0 0 0 0 1 2 0 \"SCOUT\"","PG 77 1 1 1 0 3000 0 0 0 0 16 \"SCOUT\"","PG 77 1 1 1 0 3000 0 0 0 0 0 \"SCOUT\" trailing"};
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
    check("a fresh PvP life has one selectable named drone",g.pvpDroneCharges==1&&g.grenadeCount(GT_DRONE)==1&&std::string(grenadeName(GT_DRONE))=="DRONE");
    g.grenadeType=GT_SMOKE;g.cycleGrenadeType();const bool selected=g.grenadeType==GT_DRONE;
    g.cycleGrenadeType();check("PvP gadget cycling includes drone after smoke then wraps to frag",selected&&g.grenadeType==GT_FRAG);
    g.grenadeType=GT_DRONE;
    const int key=g_set.key[ACT_GRENADE];g.keys[key]=g.pressed[key]=true;g.updateGrenadeInput(.02f);g.pressed[key]=false;
    g.updateGrenadeInput(5.f);
    check("a held drone cannot cook detonate or consume its charge",g.cooking&&g.pvpDroneCharges==1&&!g.pvpDroneScanning()&&g.grenadesList.empty());
    g.keys[key]=false;g.updateGrenadeInput(.02f);
    const int event=g.pvpDroneScanEvent;const float deadline=g.pvpDroneScanUntil;
    check("releasing the drone consumes one charge and starts the launch animation",g.pvpDroneCharges==0&&g.pvpDroneScanning()&&g.pvpDroneLaunchT>0&&event>0&&!g.cooking&&g.grenadesList.empty());
    check("the host fixes the scan lifetime at exactly three seconds",std::fabs(deadline-g.pvpm.t-3.f)<.001f);
    check("drone box authority is limited to living captured enemies",g.pvpDroneCanReveal(2)&&!g.pvpDroneCanReveal(3)&&!g.pvpDroneCanReveal(g.pvpLocalId())&&!g.pvpDroneCanReveal(999));
    g.pvpm.find(2)->alive=false;check("a target death immediately removes its reveal",!g.pvpDroneCanReveal(2));
    g.pvpm.find(2)->alive=true;g.pvpm.find(2)->life++;
    check("a target's new life cannot inherit an earlier drone reveal",!g.pvpDroneCanReveal(2));
    g.throwTimer=0;g.throwGrenade();g.pvpDroneActivate(g.pvpLocalId(),g.pvpAppliedLife,99);
    check("repeat requests cannot consume again or extend the original deadline",g.pvpDroneCharges==0&&g.pvpDroneScanEvent==event&&std::fabs(g.pvpDroneScanUntil-deadline)<.001f);
    g.pvpm.t=deadline-.01f;check("scan is still active immediately before its deadline",g.pvpDroneScanning());
    g.pvpm.t=deadline;g.pvpDroneUpdate(0);
    check("the scan ends at its three-second deadline",!g.pvpDroneScanning()&&g.pvpDroneScanUntil==0);

    ready();const int life=g.pvpAppliedLife;
    check("invalid owners and wrong-life requests cannot spend a fresh charge",!g.pvpDroneActivate(999,life,1)&&!g.pvpDroneActivate(g.pvpLocalId(),life+1,1)&&g.pvpDroneCharges==1&&!g.pvpDroneScanning());
    g.state=ST_PAUSE;g.pressed[key]=g.keys[key]=true;g.updateGrenadeInput(.02f);g.keys[key]=false;g.updateGrenadeInput(.02f);
    check("paused input cannot deploy a drone",g.pvpDroneCharges==1&&!g.pvpDroneScanning());
    g.state=ST_PLAY;g.clearGameplayInput();g.pvpDroneRelease();
    g.pvpm.find(g.pvpLocalId())->alive=false;g.state=ST_DEAD;g.pvpDroneUpdate(0);
    check("operator death disables an active scan immediately",!g.pvpDroneScanning());

    g.pvpStop();g.net.leave();g.state=ST_PLAY;g.gameMode=MODE_SURVIVAL;g.grenadeType=GT_SMOKE;
    g.cycleGrenadeType();g.pvpDroneRelease();
    check("ordinary modes retain three grenade slots and cannot deploy a drone",g.grenadeType==GT_FRAG&&g.grenadeCount(GT_DRONE)==0&&!g.pvpDroneScanning()&&g.grenadesList.empty());

    g.pvpStop();g.net.leave();
    check("drone rendered HUD and exposure regressions",runPvpDroneRenderTests(g)==0);
    prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;
    logLine("[pvpdrone] end: %d pass, %d fail",passed,failed);return failed;
}
