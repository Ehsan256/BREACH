#include "game.h"
#include "mapdef.h"
#include <memory>

int runPvpEvolutionGameTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[evolutiongame] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto upgrades=g_upgLocal;
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;
    auto game=std::make_unique<Game>();auto& g=*game;
    const auto* map=mapDefByKey("foundry");
    if(!map){check("test arena exists",false);return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.resetGame();g.state=ST_PLAY;
    check("Evolution starts with a fresh M4 and three drones",g.pvpStart(PVP_EVOLUTION)&&g.curWeapon==0&&g.weapons[0].mag==WEAPONS[0].magSize&&g.pvpDroneCharges==3);
    int id=g.pvpLocalId();bool exclusive=true;
    for(int w=1;w<WEAPON_COUNT;w++)exclusive&=g.weapons[w].mag==0&&g.weapons[w].reserve==0;
    check("unassigned weapons are empty and ordinary grenades unavailable",exclusive&&g.grenadeCount(GT_FRAG)==0&&g.grenadeCount(GT_FLASH)==0&&g.grenadeCount(GT_SMOKE)==0);
    g.switchWeapon(3);g.pressed['X']=true;g.updateWeaponMenu(.1f);g.pressed['X']=false;
    check("number-key and quick-menu switching cannot leave the ladder",g.curWeapon==0&&!g.wpnMenuOpen);
    g.melee();check("quick knife cannot substitute for the assigned gun",g.meleeTimer==0);
    g.grenadeType=GT_FRAG;g.throwGrenade();check("frag input cannot create a hidden explosive",g.grenadesList.empty());
    g.cycleGrenadeType();g.throwGrenade();
    check("Evolution retains the existing drone ability",g.grenadeType==GT_DRONE&&g.pvpDroneCharges==2&&g.pvpDroneScanning());
    // Every operator must be able to wield every assigned signature in this mode.
    bool signatures=true,refill=true;
    for(int stage=0;stage<PVP_EVOLUTION_STAGES;stage++){
        g.pvpm.find(id)->evolutionStage=stage;g.pvpEvolutionSyncLoadout();
        int assigned=pvpEvolutionWeapon(stage);
        for(int op=0;op<SIGNATURE_COUNT;op++){g_set.skin=op;signatures&=g.pvpEvolutionAllowedWeapon(assigned);}
        refill&=g.curWeapon==assigned&&g.weapons[assigned].mag==WEAPONS[assigned].magSize;
    }
    check("all operator signatures work across all four characters",signatures);
    check("promotion equips and supplies every actual weapon",refill&&g.curWeapon==4);
    g.weapons[4].switchTimer=0;g.pvpDroneLaunchT=0;g.melee();
    check("final stage can perform the real katana swing",g.meleeTimer>0&&g.curWeapon==4);
    g.meleeTimer=0;g.pvpm.find(id)->evolutionStage=4;g.pvpEvolutionSyncLoadout();
    int gun=g.curWeapon;g.weapons[gun].mag--;g.weapons[gun].reserve--;int reserve=g.weapons[gun].reserve;
    g.pvpEvolutionSyncLoadout();g.updateWeapons(0);
    check("unchanged snapshots never refill a living player's ammunition",g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.curWeapon=3;g.pvpEvolutionSyncLoadout();
    check("correcting a stale weapon selection cannot farm ammunition",g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.pvpSpawnLocal();
    check("respawn keeps earned stage and restores its ammo and drones",g.pvpm.find(id)->evolutionStage==4&&g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize&&g.pvpDroneCharges==3);
    g.pickups.push_back(Pickup());g.updatePickups(.01f);
    check("map pickups cannot override Evolution loadout",g.pickups.empty());
    g.perk=PERK_COUNT-1;g.upg.open=true;g.upgUpdate(.01f);
    check("upgrade and perk advantages stay disabled",!g.upg.open&&!g.upgActive()&&g.modesReloadMul()==1&&g.modesSprintMul()==1&&g.modesStepMul()==1);
    // Fire and normally reload past the launcher's old four-round life budget.
    // Keep projectile damage outside this isolated ammunition fixture; the UDP
    // test below uses actual unarmed impacts against the map's floor.
    int launcherStage=0;while(launcherStage<PVP_EVOLUTION_STAGES&&pvpEvolutionWeapon(launcherStage)!=6)launcherStage++;
    g.pvpm.find(id)->evolutionStage=launcherStage;g.pvpEvolutionSyncLoadout();g.clearGameplayInput();
    g_set.autoReload=true;g.player.sprinting=false;g.player.vel={};g.pvpDroneLaunchT=0;
    auto weaponTick=[&](int frames){for(int i=0;i<frames;i++){g.gameTime+=.02f;g.updateWeapons(.02f);}};
    auto readyLauncher=[&](){for(int i=0;i<300&&(g.weapons[6].mag<=0||g.weapons[6].reloading||g.weapons[6].cooldown>0||g.weapons[6].switchTimer>0);i++)weaponTick(1);};
    bool supplied=true,chamber=true,blocked=true,reloads=true;
    const int rounds=WEAPONS[6].startReserve+WEAPONS[6].magSize+2;
    for(int shot=0;shot<rounds;shot++) {
        readyLauncher();const size_t before=g.grenadesList.size();
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        supplied&=g.grenadesList.size()==before+1;
        chamber&=g.weapons[6].mag==0&&g.weapons[6].cooldown>0;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        blocked&=g.grenadesList.size()==before+1;
        weaponTick(16);reloads&=g.weapons[6].reloading&&g.weapons[6].mag==0;
        readyLauncher();supplied&=g.weapons[6].mag==1&&g.weapons[6].reserve>0;
        g.grenadesList.clear();
    }
    check("Evolution launcher fires and reloads beyond its original finite life budget",supplied);
    check("unlimited launcher reserve still consumes its chamber and honors cooldown",chamber&&blocked);
    check("unlimited launcher reserve preserves the timed reload animation",reloads);
    g.weapons[6].mag=g.weapons[6].reserve=0;g.weapons[6].emptyT=0;weaponTick(1);
    check("an already exhausted Evolution launcher regains reserve without a free chamber",g.weapons[6].reserve>0&&g.weapons[6].mag==0&&!g.weapons[6].reloading);
    readyLauncher();check("an exhausted Evolution launcher reloads through the normal state machine",g.weapons[6].mag==1&&!g.weapons[6].reloading);
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);g.pvpBotCount=1;g.startPvpBots();
    g.player.pos={0,0,0};g.pvpm.setPos(id,g.player.pos);g.pvpm.find(id)->protectUntil=0;
    bool botWon=false;
    if(!g.enemies.empty()){
        auto& bot=g.enemies.back();bot.pos={0,0,-2};
        auto* matchBot=g.pvpm.find(bot.pvpBotId);matchBot->pos=bot.pos;matchBot->protectUntil=0;
        matchBot->evolutionStage=PVP_EVOLUTION_STAGES-1;
        for(int i=0;i<40&&!g.pvpm.over;i++)g.updatePvpBots(.05f);
        botWon=g.pvpm.over&&g.pvpm.winnerPlayer==bot.pvpBotId&&g.player.health==0;
    }
    check("a bot uses real katana swing timing to complete Evolution",botWon);
    g.pvpStop();g.pvpEvolutionSyncLoadout();
    check("leaving Evolution restores ordinary weapon selection",!g.pvpEvolutionOn()&&g.evolutionStageApplied==-1&&g.pvpEvolutionAllowedWeapon(0));
    check("Evolution preserves the chosen perk for later ordinary matches",g.perk==PERK_COUNT-1);
    g.pvpStart(PVP_TDM);g.player.yaw=0;g.player.pitch=0;g.flashBlind=0;
    Grenade flash;flash.type=GT_FLASH;flash.pos=g.player.pos+Vec3(0,1.5f,-1);g.detonateGrenade(flash);
    check("ordinary offline PvP flash still applies actual blindness",g.flashBlind>0&&!flash.alive);
    // A normal PvP launcher must still spend its last reserve round and stop.
    g.flashBlind=0;g.enemies.clear();g.curWeapon=6;g.weapons[6]=WeaponState();
    g.weapons[6].mag=0;g.weapons[6].reserve=1;g.clearGameplayInput();
    readyLauncher();const bool spentReserve=g.weapons[6].mag==1&&g.weapons[6].reserve==0;
    const size_t before=g.grenadesList.size();g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
    weaponTick(180);
    check("ordinary PvP launcher still consumes its finite reserve and runs dry",spentReserve&&g.grenadesList.size()==before+1&&g.weapons[6].mag==0&&g.weapons[6].reserve==0&&!g.weapons[6].reloading);
    g.pvpStop();
    g_set=settings;g_upgLocal=upgrades;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;
    logLine("[evolutiongame] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
