#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

// Game-layer regression coverage: these checks exercise the real weapon,
// equipment and damage paths, complementing the pure match-rule tests.
int runJuggernautGameTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[juggernautgame] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("foundry");
    if(!map){check("authored arena exists",false);cleanup();return failed;}
    auto ready=[&](){
        g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.clearGameplayInput();g.pvpStart(PVP_JUGGERNAUT);
        // Controlled floor only for equipment-path tests. Real map collision
        // and movement remain covered by the separate loopback UDP suite.
        g.ballisticWorld.clear();g.colliders.clear();g.colliders.push_back({{-200,-2,-200},{200,0,200}});g.buildCollisionGrid();
        g.player.pos={0,0,0};g.player.vel={};g.player.onGround=true;g.player.pitch=g.player.yaw=0;g.spawnShield=0;
        const int local=g.pvpLocalId();
        for(int id:{local,70,71}){auto& p=g.pvpm.addPlayer(id,0,id==local?"LOCAL":"CHALLENGER");p.life=std::max(1,p.life);p.alive=p.present=true;p.health=100;p.armor=0;p.protectUntil=0;p.pos={float(id==local?0:id==70?6:-6),0,-6};}
        g.pvpm.find(local)->pos=g.player.pos;g.pvpm.juggernautAssign(70);g.juggernautUpdate(0);
        g.pvpm.t+=3;for(auto& p:g.pvpm.pl)p.protectUntil=0;
        g.throwTimer=g.meleeTimer=0;g.evoDecoyUpdate(0);g.gunshipUpdate(0);
    };
    ready();const int local=g.pvpLocalId();
    check("Juggernaut starts in a normal authored PvP arena",g.juggernautOn()&&g.pvpm.juggernautId==70&&g.pvpm.find(70)->health>100);
    bool allWeapons=true,loaded=true;
    for(int weapon=0;weapon<WEAPON_COUNT;++weapon){
        g.weapons[g.curWeapon].switchTimer=0;g.throwTimer=g.meleeTimer=0;g.switchWeapon(weapon);
        allWeapons&=g.pvpEvolutionAllowedWeapon(weapon)&&g.curWeapon==weapon;
        loaded&=weapon==W_KATANA||(g.weapons[weapon].mag>0&&g.weapons[weapon].reserve>0);
    }
    check("all modern signature WWII and Evolution weapons can be selected",allWeapons);
    check("every firearm receives usable ammunition on spawn",loaded);
    std::set<int> gadgets;for(int slot=0;slot<g.gadgetPoolSize();++slot)gadgets.insert(g.gadgetPoolSlot(slot));
    bool fullPool=gadgets.size()==GT_COUNT;for(int type=0;type<GT_COUNT;++type)fullPool&=gadgets.count(type)>0;
    check("all ten gadget choices are available in a normal three-slot kit",fullPool&&g.gadgetSlots()==3&&g.gadgetKitEditable());
    g.gadgetPickOpenNow();for(auto& selected:g.gadgetDraft)selected=false;g.pressed['0']=true;g.gadgetPickUpdate();g.pressed['0']=false;
    check("the tenth gadget has a working zero-key shortcut",g.gadgetDraft[GT_DECOY]);g.gadgetPickClose(false);
    bool stocked=true;for(int type=0;type<GT_COUNT;++type)stocked&=g.grenadeCount(type)>0;
    check("frag flash smoke drone air support C130 anti-air sentry DShK and decoy have stock",stocked);
    g.gadgetPickOpenNow();for(bool& selected:g.gadgetDraft)selected=false;
    for(int slot=0;slot<g.gadgetPoolSize();++slot){const int type=g.gadgetPoolSlot(slot);g.gadgetDraft[slot]=type==GT_FRAG||type==GT_DRONE||type==GT_DECOY;}
    g.gadgetPickClose(true);g.progSpawnApply();
    auto equippedKit=[&](){std::set<int> equipped;for(int slot=0;slot<g.gadgetSlots();++slot)equipped.insert(g.gadgetSlot(slot));return equipped==std::set<int>{GT_FRAG,GT_DRONE,GT_DECOY};};
    check("committing a decoy kit survives saved-kit normalization",!g.gadgetPickOpen&&equippedKit()&&std::find(prog::g_prof.arsenalGadgets.begin(),prog::g_prof.arsenalGadgets.end(),GT_DECOY)!=prog::g_prof.arsenalGadgets.end());
    g.pvpSpawnLocal();g.evoDecoyUpdate(0);
    check("respawn preserves exactly the three selected gadget choices including decoy",g.gadgetSlots()==3&&equippedKit()&&g.evoDecoyCharges()==1);
    g.player.pos={};g.pvpm.find(local)->pos={};g.spawnShield=0;for(auto& p:g.pvpm.pl)p.protectUntil=0;
    check("challengers cannot farm each other for kill or score",!g.pvpDamage(local,71,250,false,g.player.pos,W_M4)&&g.pvpm.find(71)->health==100&&g.pvpm.find(local)->score==0);

    bool weaponDamage=true;
    for(int weapon:std::initializer_list<int>{0,W_BASTION,W_GARAND,W_MP40,W_KESTREL,W_ATLAS,W_RPG}){
        auto* owner=g.pvpm.find(70);owner->health=g.pvpm.juggernautHealth;owner->armor=0;owner->protectUntil=0;
        const float before=owner->health;weaponDamage&=g.pvpDamage(local,70,10,false,g.player.pos,weapon)&&std::fabs(owner->health-(before-10))<.01f;
    }
    check("real host damage accepts modern signature WWII Evolution and RPG weapons",weaponDamage);
    auto* owner=g.pvpm.find(70);owner->health=g.pvpm.juggernautHealth;owner->armor=PVP_JUGGERNAUT_ARMOR;owner->protectUntil=0;
    const float armoredHp=owner->health,armoredArmor=owner->armor;
    const bool bullet=g.pvpDamage(local,70,40,false,g.player.pos,W_M4);
    check("armor absorbs part of a shot without clipping Juggernaut health to 100",bullet&&owner->health>100&&owner->health<armoredHp&&owner->armor<armoredArmor);
    const float beforeGrenade=owner->health;const bool grenade=g.pvpDamage(local,70,75,false,g.player.pos,PVP_FRAG_WEAPON);
    check("host-simulated frag damage reaches the armored role",grenade&&owner->health<beforeGrenade);
    owner->protectUntil=g.pvpm.t+.5f;const float protectedHp=owner->health;
    check("brief role protection rejects damage rather than becoming permanent immunity",!g.pvpDamage(local,70,40,false,g.player.pos,W_M4)&&owner->health==protectedHp);
    g.pvpm.t+=.6f;check("damage resumes after temporary protection",g.pvpDamage(local,70,40,false,g.player.pos,W_M4));

    g.curWeapon=W_GARAND;g.weapons[W_GARAND].mag=7;g.weapons[W_GARAND].reserve=19;g.pvpDroneCharges=0;g.pvpm.find(local)->droneCharges=0;
    g.evoDecoyRelease();const int decoys=g.evoDecoyCharges();
    const int life=g.pvpm.find(local)->life,score=g.pvpm.find(local)->score;
    owner->armor=0;owner->health=10;owner->protectUntil=0;
    const bool lethal=g.pvpDamage(local,70,20,false,g.player.pos,W_GARAND);g.juggernautUpdate(0);
    check("killing the Juggernaut grants 25 points and transfers the role",lethal&&g.pvpm.juggernautId==local&&g.pvpm.find(local)->score==score+PVP_JUGGERNAUT_KILL_POINTS&&g.pvpm.find(70)->health==0);
    check("same-life promotion grants armored player vitals without respawning",g.pvpm.find(local)->life==life&&g.player.health==g.pvpm.juggernautHealth&&g.player.armor==PVP_JUGGERNAUT_ARMOR&&g.state==ST_PLAY);
    check("role transfer preserves the chosen WWII gun and spent ammunition drones and decoy stock",g.curWeapon==W_GARAND&&g.weapons[W_GARAND].mag==7&&g.weapons[W_GARAND].reserve==19&&g.pvpDroneCharges==0&&g.pvpm.find(local)->droneCharges==0&&g.evoDecoyCharges()==decoys);
    const int credited=g.pvpm.find(local)->score;
    check("duplicate corpse hits cannot transfer or score twice",!g.pvpDamage(local,70,20,false,g.player.pos,W_M4)&&g.pvpm.find(local)->score==credited);

    ready();g.grenadeType=GT_GUNSHIP;g.throwTimer=g.meleeTimer=0;g.throwGrenade();
    check("C130 launches through normal gadget input in Juggernaut",g.gunshipActive()&&g.grenadeCount(GT_GUNSHIP)==1&&g.gunshipLocalFlight()&&g.gunshipLocalFlight()->shots==2);
    g.gunshipExit();g.grenadeType=GT_DRONE;g.throwTimer=g.meleeTimer=0;g.throwGrenade();
    check("normal drone remains usable by a challenger",g.pvpDroneCharges==2&&g.pvpDroneScanning());
    ready();g.grenadeType=GT_DECOY;g.throwTimer=g.meleeTimer=0;g.evoDecoyRelease();
    check("a challenger can release its real decoy projection",g.evoDecoyCharges()==0&&g.evoDecoy.owners[local].active);
    ready();g.pvpm.juggernautAssign(local);g.juggernautUpdate(0);g.grenadeType=GT_DECOY;g.throwTimer=g.meleeTimer=0;g.evoDecoyRelease();
    check("Juggernaut keeps the same usable decoy ability",g.evoDecoyCharges()==0&&g.evoDecoy.owners[local].active);

    g.pvpStop();g.resetGame();g.state=ST_PLAY;g.pvpStart(PVP_TDM);
    check("returning to normal PvP restores ordinary health and weapon restrictions",!g.juggernautOn()&&g.player.health==100&&!g.pvpEvolutionAllowedWeapon(W_GARAND)&&!g.pvpEvolutionAllowedWeapon(W_KESTREL)&&g.evoDecoyCharges()==0);
    g.pvpStop();g.resetGame();g.state=ST_PLAY;g.pvpStart(PVP_EVOLUTION);
    check("Evolution retains its fixed ladder and two-gadget kit",g.pvpEvolutionOn()&&!g.pvpEvolutionAllowedWeapon(W_GARAND)&&g.gadgetSlots()==2&&g.grenadeCount(GT_GUNSHIP)==0);
    cleanup();logLine("[juggernautgame] ---- %d pass, %d fail ----",passed,failed);return failed;
}
