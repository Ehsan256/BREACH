#include "game.h"
#include "mapdef.h"
#include "menu_layout.h"
#include "net_pvp_snapshot.h"
#include <memory>
#include <cmath>
#include <cstdio>

int runInfectionLoadoutTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[infection-loadout] %s %s",ok?"PASS":"FAIL",name);};
    auto fixture=std::make_unique<Game>();auto& g=*fixture;
    const auto* map=mapDefByKey("foundry");if(!map)return 1;
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;
    if(!g.net.host(0,false,map->id,"LOADOUT"))return 1;
    for(int id=2;id<=4;++id){NetPlayer p;p.id=id;p.name="PEER";p.lastHeard=netSnapshotAge(0);g.net.players().push_back(p);}
    g.pvpStart(PVP_INFECTION);g.pvpm.infectionStarters={1,3,4};g.pvpUpdate(10);
    g.clearGameplayInput();g.player.pos={};g.player.yaw=g.player.pitch=0;g.state=ST_PLAY;g.colliders.clear();g.ballisticWorld.clear();g.buildCollisionGrid();
    auto* human=g.pvpm.find(1);const int life=human->life,epoch=g.pvpm.epoch;
    for(auto& p:g.pvpm.pl){p.protectUntil=0;p.pos={float(p.id*4),0,0};if(auto* peer=g.net.findById(p.id)){peer->ownerLife=peer->pvpLife=p.life;peer->x=peer->rx=p.pos.x;peer->y=peer->ry=p.pos.y;peer->z=peer->rz=p.pos.z;}}human->pos={};
    check("human receives five flares and a ready night-vision charge",INFECTION_FLARES==5 && human->team==INFECTION_SURVIVOR && human->infection.flaresUsed==0 && human->infection.visionUsed==0);
    check("runner and brute use the chosen health, speed and damage",infectionClassDef(INFECTION_RUNNER).health==100 && std::fabs(infectionClassDef(INFECTION_RUNNER).speed-1.82f)<.001f && infectionClassDef(INFECTION_BRUTE).health==450 && infectionClassDef(INFECTION_BRUTE).damage==700);
    auto* spitter=g.pvpm.find(2);spitter->infection.kind=INFECTION_SPITTER;
    const bool launch=g.infectionLaunchSpit(2,epoch,spitter->life,1);
    g.pvpm.t+=3.99f;const bool early=g.infectionLaunchSpit(2,epoch,spitter->life,2);
    g.pvpm.t+=.02f;const bool recharged=g.infectionLaunchSpit(2,epoch,spitter->life,3);
    check("poison rejects an early shot and recharges after four seconds",launch && !early && recharged && std::fabs(spitter->infection.nextSpit-g.pvpm.t-4)<.001f);
    g.pvpm.infection.spit.clear();spitter->infection.kind=INFECTION_RUNNER;
    const int preference=g.infectionPreference;g.pressed['C']=true;g.infectionClassInput();g.clearGameplayInput();
    check("C no longer changes infected form",g.infectionPreference==preference);
    g.menuActivate(RID_INFECTION_CLASS);
    check("settings open the visual infected picker",g.mu.operatorChoosing && g.mu.infectedChoosing);
    g.mu.operatorChoosing=g.mu.infectedChoosing=false;g.state=ST_PLAY;
    {
        auto setup=std::make_unique<Game>();auto& s=*setup;
        s.state=ST_MENU;s.gameMode=MODE_DEATHMATCH;s.pvpSel=PVP_INFECTION;s.mapIndex=map->id;s.netMode=1;s.mu.page=PG_MULTI;
        std::vector<MenuRow> rows;s.menuBuildRows(rows);
        bool offered=false;for(const auto& row:rows)offered|=row.id==RID_INFECTION_RESPAWNS&&row.enabled;
        check("the starter sees an enabled zombie respawn choice in match setup",offered);
        check("zombie respawns default to twenty",s.matchApplied.infectionRespawns==20);
        s.menuAdjust(RID_INFECTION_RESPAWNS,-1);
        const bool lowered=s.matchApplied.infectionRespawns==19&&s.matchDraft.infectionRespawns==19;
        s.menuAdjust(RID_INFECTION_RESPAWNS,1);s.menuAdjust(RID_INFECTION_RESPAWNS,1);
        check("the starter can lower the choice and it wraps from twenty to zero",lowered&&s.matchApplied.infectionRespawns==0);
    }
    const Settings saved=g_set;
    const std::string path="infection-loadout-settings-test.cfg";
    g_set.infectedClass=2;settingsSaveTo(path);g_set.infectedClass=0;settingsLoadFrom(path);
    check("infected preference survives settings save and load",g_set.infectedClass==2);
    g_set=saved;std::remove(path.c_str());
    check("stale epochs and lives cannot consume equipment",!g.infectionFieldAction(1,epoch-1,life,'F',1) && !g.infectionFieldAction(1,epoch,life-1,'N',1));
    check("infected cannot deploy human equipment",!g.infectionFieldAction(2,epoch,g.pvpm.find(2)->life,'F',1));
    g.infectionGearInput();g.pressed['Y']=true;g.infectionGearInput();g.clearGameplayInput();
    check("Y selects only the emergency vision slot",g.infectionGear==1);
    g.pressed[g_set.key[ACT_GRENADE]]=true;g.infectionGearInput();g.clearGameplayInput();
    check("G activates exactly three seconds of host-authorized vision",human->infection.visionUsed==1 && std::fabs(human->infection.visionUntil-g.pvpm.t-3)<.001f && g.infectionNightVisionActive());
    const int request=human->infection.gearRequest;
    check("duplicate vision activation cannot extend its duration",!g.infectionFieldAction(1,epoch,life,'N',request));
    g.pvpm.t+=2.99f;check("vision remains on just before its deadline",g.infectionNightVisionActive());
    g.pvpm.t+=.02f;check("vision switches off at three seconds",!g.infectionNightVisionActive());
    check("second vision request is rejected before the recharge deadline",!g.infectionFieldAction(1,epoch,life,'N',request+1));
    g.colliders.push_back({{-5,-1,-3.1f},{5,5,-2.9f}});g.buildCollisionGrid();
    check("first flare accepted",g.infectionFieldAction(1,epoch,life,'F',request+2));
    const auto& flare=human->infection.flares[0];
    check("throw arcs stop before solid walls",flare.end.z>-2.94f && flare.end.z<-.1f && flare.flight>0 && flare.flight<1);
    check("duplicate flare and cooldown spam do not spend extra charges",!g.infectionFieldAction(1,epoch,life,'F',request+2) && !g.infectionFieldAction(1,epoch,life,'F',request+3) && human->infection.flaresUsed==1);
    g.pvpm.t+=.7f;check("second flare accepted",g.infectionFieldAction(1,epoch,life,'F',request+4));
    g.pvpm.t+=.7f;check("third flare accepted",g.infectionFieldAction(1,epoch,life,'F',request+5));
    g.pvpm.t+=.7f;check("fourth flare accepted",g.infectionFieldAction(1,epoch,life,'F',request+6));
    g.pvpm.t+=.7f;check("fifth flare accepted",g.infectionFieldAction(1,epoch,life,'F',request+7));
    g.pvpm.t+=.7f;check("sixth flare rejected",!g.infectionFieldAction(1,epoch,life,'F',request+8) && human->infection.flaresUsed==INFECTION_FLARES);
    bool ordered=true;for(int i=1;i<INFECTION_FLARES;++i)ordered&=human->infection.flares[i-1].born<human->infection.flares[i].born;
    check("all five flares remain independently active",ordered);
    auto snap=g.pvpm.snapshot();snap.seq=800;PvpSnapshot decoded;
    const auto wire=pvpEncodeState(snap);
    check("charges and all flight paths round-trip through the actual snapshot",pvpDecodeState(wire.c_str(),decoded) && decoded.pl[0].infection.flaresUsed==INFECTION_FLARES && decoded.pl[0].infection.visionUsed==1 && length(decoded.pl[0].infection.flares[INFECTION_FLARES-1].end-flare.end)<.03f);
    snap.pl[0].infection.visionUsed=2;
    check("invalid consumable counts are rejected",!pvpDecodeState(pvpEncodeState(snap).c_str(),decoded));
    g.pvpm.spawnNow(1,{});human=g.pvpm.find(1);g.pvpAppliedLife=human->life;g.infectionSpawnLoadout();
    check("spawn/loadout cannot replenish per-round equipment",human->infection.flaresUsed==INFECTION_FLARES && human->infection.visionUsed==1);
    {
        const int start=g.startWeapon,primary=g_set.primary;g.startWeapon=g_set.primary=W_M4;
        armory::Loadout kit;const int picks[]={W_RPG,W_M134,W_AK,W_DEAGLE};
        for(int n=0;n<armory::GUN_SLOTS;++n)kit.build[n].weapon=picks[n];
        const bool applied=applyLoadout(g,kit,ApplyWhen::Spawn);
        bool legal=applied&&g.infectionGuns[1]==W_M134&&g.infectionGuns[2]==W_AK&&g.infectionGuns[3]==W_DEAGLE&&!g.infectionWeaponAllowed(W_RPG);
        for(int w:g.infectionGuns)legal&=!armory::explosive(w)&&g.infectionWeaponAllowed(w)&&g.weapons[w].mag>0;
        check("survivors keep their own four guns and only the launcher is replaced",legal&&g.weaponRows()==armory::GUN_SLOTS&&g.grenades==0);
        g.startWeapon=start;g_set.primary=primary;
    }
    auto& gun=g.weapons[g.curWeapon];gun.mag=0;gun.reserve=0;g.updateWeapons(.02f);
    check("empty reserves replenish while the magazine still needs reloading",gun.reserve>0 && gun.mag==0);
    gun.reloading=false;gun.cooldown=0;g.startReload();
    for(int n=0;n<400;++n)g.updateWeapons(.02f);
    check("normal reload completes using unlimited reserves",gun.mag==weaponMagSize(gun,g.curWeapon));
    human->infection.visionUntil=g.pvpm.t+3;human->team=INFECTION_INFECTED;
    check("conversion immediately disables human vision",!g.infectionNightVisionActive());
    g.pvpm.start(*g.pvpm.rules,PVP_INFECTION);
    bool fresh=true;for(const auto& p:g.pvpm.pl)fresh&=p.infection.flaresUsed==0 && p.infection.visionUsed==0 && p.infection.gearRequest==0;
    check("new round restores exactly the initial consumables",fresh);
    g.pvpStop();g.net.leave();g_set=saved;
    logLine("[infection-loadout] summary %d passed %d failed",passed,failed);return failed;
}
