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
        int assigned=g.pvpm.evolutionWeapon(stage);
        for(int op=0;op<SIGNATURE_COUNT;op++){g_set.skin=op;signatures&=g.pvpEvolutionAllowedWeapon(assigned);}
        refill&=g.curWeapon==assigned&&g.weapons[assigned].mag==WEAPONS[assigned].magSize;
    }
    check("all operator signatures work across all four characters",signatures);
    check("promotion equips and supplies every actual weapon",refill&&g.curWeapon==4);
    g.weapons[4].switchTimer=0;g.pvpDroneLaunchT=0;g.melee();
    check("final stage can perform the real katana swing",g.meleeTimer>0&&g.curWeapon==4);
    int rifleStage=0;while(rifleStage<PVP_EVOLUTION_STAGES&&g.pvpm.evolutionWeapon(rifleStage)!=7)rifleStage++;
    g.meleeTimer=0;g.pvpm.find(id)->evolutionStage=rifleStage;g.pvpEvolutionSyncLoadout();
    int gun=g.curWeapon;g.weapons[gun].mag--;g.weapons[gun].reserve--;int reserve=g.weapons[gun].reserve;
    g.pvpEvolutionSyncLoadout();g.updateWeapons(0);
    check("unchanged snapshots never refill a living player's ammunition",g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.curWeapon=3;g.pvpEvolutionSyncLoadout();
    check("correcting a stale weapon selection cannot farm ammunition",g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.pvpSpawnLocal();
    check("respawn keeps earned stage and restores its ammo and drones",g.pvpm.find(id)->evolutionStage==rifleStage&&g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize&&g.pvpDroneCharges==3);
    g.pickups.push_back(Pickup());g.updatePickups(.01f);
    check("map pickups cannot override Evolution loadout",g.pickups.empty());
    g.perk=PERK_COUNT-1;g.upg.open=true;g.upgUpdate(.01f);
    check("upgrade and perk advantages stay disabled",!g.upg.open&&!g.upgActive()&&g.modesReloadMul()==1&&g.modesSprintMul()==1&&g.modesStepMul()==1);

    // Measure the real reload state machine before and after three actual
    // authoritative deaths at the same earned weapon stage.
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);id=g.pvpLocalId();g.clearGameplayInput();
    auto reloadDuration=[&](){
        g.clearGameplayInput();g.curWeapon=0;g.weapons[0]=WeaponState();g.weapons[0].mag=0;
        g.weapons[0].reserve=WEAPONS[0].magSize*2;g.player.sprinting=false;g.pvpDroneLaunchT=0;g.startReload();
        if(!g.weapons[0].reloading)return 0.f;
        // Perk/comeback speed multiplies reloadAdvance's elapsed time; rl.total
        // remains the nominal animation length. Measure real simulation time.
        constexpr float dt=1.f/240.f;float elapsed=0;
        for(int tick=0;tick<2400&&g.weapons[0].reloading;tick++){g.gameTime+=dt;g.updateWeapons(dt);elapsed+=dt;}
        return !g.weapons[0].reloading&&g.weapons[0].mag==WEAPONS[0].magSize&&g.weapons[0].reserve==WEAPONS[0].magSize?elapsed:0.f;
    };
    const float ordinaryReload=reloadDuration();
    auto& rival=g.pvpm.addPlayer(80,0,"COMEBACK RIVAL");rival.life=1;rival.health=100;rival.armor=0;rival.alive=rival.present=true;rival.protectUntil=0;
    bool defeats=true;
    for(int loss=1;loss<=3;loss++) {
        auto* me=g.pvpm.find(id);auto* attacker=g.pvpm.find(80);me->protectUntil=0;
        defeats&=g.pvpDamage(80,id,1000,false,attacker->pos,g.pvpm.evolutionWeapon(attacker->evolutionStage))&&g.state==ST_DEAD&&me->evolution.deathsAtStage==loss;
        g.gameTime+=3;g.pvpm.t+=3;g.player.deathTimer=3;g.pvpSpawnLocal();
        defeats&=g.state==ST_PLAY&&g.curWeapon==0&&g.pvpm.find(id)->evolutionStage==0;
    }
    const float assistedReload=reloadDuration();
    if(!defeats||ordinaryReload<=0||std::fabs(assistedReload/ordinaryReload-.8f)>=.004f)
        logLine("[evolutiongame] reload timing defeats=%d ordinary=%.4f assisted=%.4f speed=%.3f deathsAtStage=%d",defeats?1:0,ordinaryReload,assistedReload,g.modesReloadMul(),g.pvpm.find(id)->evolution.deathsAtStage);
    check("three real same-stage deaths unlock a twenty-percent shorter reload animation",
          defeats&&ordinaryReload>0&&std::fabs(assistedReload/ordinaryReload-.8f)<.004f&&std::fabs(g.modesReloadMul()-1.25f)<.001f);
    auto* me=g.pvpm.find(id);me->health=g.player.health=40;me->armor=g.player.armor=0;me->protectUntil=0;
    auto* leader=g.pvpm.find(80);leader->health=100;leader->armor=0;leader->alive=true;leader->protectUntil=0;
    const bool promoted=g.pvpDamage(id,80,1000,false,g.player.pos,0);
    check("real leader defeat promotes once heals local HUD health and removes comeback reload assistance",
          promoted&&g.pvpm.find(id)->evolutionStage==1&&g.pvpm.find(id)->health==90&&g.player.health==90&&g.modesReloadMul()==1&&
          g.pvpm.find(id)->evolution.deathsAtStage==0&&(g.pvpm.find(id)->evolution.flags&PVP_EVO_BOUNTY));
    const int reward=g.pvpm.find(id)->evolution.event;
    check("repeated fatal damage cannot grant another local heal or promotion",
          !g.pvpDamage(id,80,1000,false,g.player.pos,0)&&g.player.health==90&&g.pvpm.find(id)->evolution.event==reward);
    g.pvpEvolutionSyncLoadout();const float promotionEnds=g.evolutionPromoteT;const int seenReward=g.evolutionRewardSeen;
    g.gameTime+=.2f;g.pvpEvolutionSyncLoadout();
    check("repeated identical reward state never restarts promotion feedback",g.evolutionPromoteT==promotionEnds&&seenReward==reward&&g.evolutionRewardSeen==seenReward);
    g.pvpm.find(80)->evolutionStage=PVP_EVOLUTION_STAGES-2;g.pvpEvolutionSyncLoadout();
    g.pvpm.find(80)->evolutionStage=PVP_EVOLUTION_STAGES-1;g.pvpEvolutionSyncLoadout();
    const float finalistEnds=g.evolutionFinalistT;g.gameTime+=.2f;g.pvpEvolutionSyncLoadout();
    check("a newly earned katana announces once without replaying on repeated snapshots",finalistEnds>g.gameTime&&g.evolutionFinalistT==finalistEnds&&!g.evolutionFinalistName.empty());
    g.evolutionPresentationEpoch=0;g.pvpEvolutionSyncLoadout();
    check("late-join presentation baselines existing rewards and finalists without false announcements",
          g.evolutionRewardSeen==reward&&g.evolutionPromoteT==0&&g.evolutionFinalistT==0&&g.evolutionVictoryT==0);
    // Exercise beacon lifetime through the real damage/respawn path. The
    // automatic warning must not consume or launch a player's recon gadget.
    g.pvpm.spawnNow(80,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});
    g.pvpm.find(80)->protectUntil=0;g.pvpm.find(80)->health=100;
    g.pvpm.find(80)->pos=g.player.pos+Vec3(0,0,-8);
    const int reconCharges=g.pvpDroneCharges;
    g.pvpEvolutionSyncLoadout();
    const int alarmCycle=g.evolutionKatanaAlarmCycle;
    g.pvpEvolutionSyncLoadout();
    check("living remote finalist starts one periodic warning without spending recon charges",
          pvpEvolutionKatanaMarked(g.pvpm,*g.pvpm.find(80))&&alarmCycle>=0&&g.evolutionKatanaAlarmCycle==alarmCycle&&g.pvpDroneCharges==reconCharges);
    const float alarmTime=g.pvpm.t;
    g.pvpm.t=std::max(0.f,alarmTime-1.3f);g.pvpEvolutionSyncLoadout();
    bool clockStable=g.evolutionKatanaAlarmCycle==alarmCycle;
    g.pvpm.t=alarmTime;g.pvpEvolutionSyncLoadout();clockStable&=g.evolutionKatanaAlarmCycle==alarmCycle;
    g.pvpm.find(80)->pos=g.player.pos+Vec3(0,0,-60);g.pvpEvolutionSyncLoadout();
    g.pvpm.find(80)->pos=g.player.pos+Vec3(0,0,-8);g.pvpEvolutionSyncLoadout();
    check("clock reconciliation and alarm-distance jitter cannot replay the same pulse",clockStable&&g.evolutionKatanaAlarmCycle==alarmCycle);
    const bool finalistKilled=g.pvpDamage(id,80,1000,false,g.player.pos,g.pvpm.evolutionWeapon(g.pvpm.find(id)->evolutionStage));
    g.pvpEvolutionSyncLoadout();
    check("real fatal damage immediately clears the finalist beacon and alarm source",
          finalistKilled&&!pvpEvolutionKatanaMarked(g.pvpm,*g.pvpm.find(80))&&g.evolutionKatanaAlarmCycle==alarmCycle);
    g.pvpm.spawnNow(80,[&](const Vec3& a,const Vec3& b){return g.lineOfSight(a,b);});
    check("real respawn immediately reattaches the warning to the retained final stage",
          pvpEvolutionKatanaMarked(g.pvpm,*g.pvpm.find(80))&&g.pvpm.isProtected(80));
    const unsigned previousSeed=g.pvpm.evolutionSeed,nextSeed=pvpEvolutionNextSeed(previousSeed);
    int changedStage=1;while(changedStage<PVP_EVOLUTION_STAGES-1&&pvpEvolutionWeapon(changedStage,previousSeed)==pvpEvolutionWeapon(changedStage,nextSeed))changedStage++;
    g.pvpm.find(id)->evolutionStage=changedStage;g.pvpEvolutionSyncLoadout();
    const int previousWeapon=g.curWeapon;g.pvpm.epoch+=100000;g.pvpm.evolutionSeed=nextSeed;g.pvpEvolutionSyncLoadout();
    check("a newly received round seed replaces a stale same-stage weapon loadout",
          changedStage<PVP_EVOLUTION_STAGES-1&&g.curWeapon!=previousWeapon&&g.curWeapon==g.pvpm.evolutionWeapon(changedStage)&&g.evolutionSeedApplied==nextSeed);
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);id=g.pvpLocalId();g.clearGameplayInput();
    // Fire and normally reload past the launcher's finite life budget.
    // Keep projectile damage outside this isolated ammunition fixture; the UDP
    // test below uses actual unarmed impacts against the map's floor.
    int launcherStage=0;while(launcherStage<PVP_EVOLUTION_STAGES&&g.pvpm.evolutionWeapon(launcherStage)!=6)launcherStage++;
    g.pvpm.find(id)->evolutionStage=launcherStage;g.pvpEvolutionSyncLoadout();g.clearGameplayInput();
    g_set.autoReload=true;g.player.sprinting=false;g.player.vel={};g.pvpDroneLaunchT=0;
    auto weaponTick=[&](int frames){for(int i=0;i<frames;i++){g.gameTime+=.02f;g.updateWeapons(.02f);}};
    auto readyLauncher=[&](){for(int i=0;i<300&&(g.weapons[6].mag<=0||g.weapons[6].reloading||g.weapons[6].cooldown>0||g.weapons[6].switchTimer>0);i++)weaponTick(1);};
    bool supplied=true,chamber=true,blocked=true,reloads=true;int reloadCycles=0;
    const int rounds=WEAPONS[6].startReserve+WEAPONS[6].magSize+2;
    for(int shot=0;shot<rounds;shot++) {
        readyLauncher();const size_t before=g.grenadesList.size();const int loaded=g.weapons[6].mag;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        supplied&=g.grenadesList.size()==before+1;
        chamber&=loaded>0&&g.weapons[6].mag==loaded-1&&g.weapons[6].cooldown>0;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        blocked&=g.grenadesList.size()==before+1;
        weaponTick(16);
        if(loaded==1){reloads&=g.weapons[6].reloading&&g.weapons[6].mag==0;reloadCycles++;}
        else reloads&=!g.weapons[6].reloading&&g.weapons[6].mag==loaded-1;
        readyLauncher();supplied&=g.weapons[6].mag>0&&g.weapons[6].reserve>0;
        g.grenadesList.clear();
    }
    check("Evolution launcher fires and reloads beyond its original finite life budget",supplied);
    check("unlimited launcher reserve still consumes one loaded round and honors cooldown",chamber&&blocked);
    check("unlimited launcher reserve preserves timed reloads only when the magazine empties",reloads&&reloadCycles>=2);
    g.weapons[6].mag=g.weapons[6].reserve=0;g.weapons[6].emptyT=0;weaponTick(1);
    check("an already exhausted Evolution launcher regains reserve without a free chamber",g.weapons[6].reserve>0&&g.weapons[6].mag==0&&!g.weapons[6].reloading);
    readyLauncher();check("an exhausted Evolution launcher reloads its full magazine through the normal state machine",g.weapons[6].mag==weaponMagSize(g.weapons[6],6)&&!g.weapons[6].reloading);
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);g.pvpBotCount=1;g.startPvpBots();
    g.player.pos={0,0,0};g.pvpm.setPos(id,g.player.pos);g.pvpm.find(id)->protectUntil=0;
    bool botWon=false,botMarked=false;
    if(!g.enemies.empty()){
        auto& bot=g.enemies.back();bot.pos={0,0,-2};
        auto* matchBot=g.pvpm.find(bot.pvpBotId);matchBot->pos=bot.pos;matchBot->protectUntil=0;
        matchBot->evolutionStage=PVP_EVOLUTION_STAGES-1;
        botMarked=pvpEvolutionKatanaMarked(g.pvpm,*matchBot);
        for(int i=0;i<40&&!g.pvpm.over;i++)g.updatePvpBots(.05f);
        botWon=g.pvpm.over&&g.pvpm.winnerPlayer==bot.pvpBotId&&g.player.health==0;
    }
    check("a bot uses real katana swing timing to complete Evolution",botWon);
    bool markedAfterVictory=false;for(const auto& racer:g.pvpm.pl)markedAfterVictory|=pvpEvolutionKatanaMarked(g.pvpm,racer);
    check("bot finalist warning exists before its winning swing and ends with the round",botMarked&&botWon&&!markedAfterVictory);
    g.pvpEvolutionSyncLoadout();const float victoryEnds=g.evolutionVictoryT;g.gameTime+=.2f;g.pvpEvolutionSyncLoadout();
    check("the actual katana victory presents one bounded finish without replay",botWon&&g.evolutionVictorySeen&&victoryEnds>g.gameTime&&g.evolutionVictoryT==victoryEnds);
    g.evolutionPresentationEpoch=0;g.pvpEvolutionSyncLoadout();
    check("joining a finished race does not replay its winning strike",g.evolutionVictorySeen&&g.evolutionVictoryT==0);
    g.pvpStop();g.pvpEvolutionSyncLoadout();
    check("leaving Evolution restores ordinary weapon selection",!g.pvpEvolutionOn()&&g.evolutionStageApplied==-1&&g.pvpEvolutionAllowedWeapon(0));
    check("leaving Evolution clears finalist combo and victory presentation state",g.evolutionPresentationEpoch==0&&g.evolutionRewardSeen==0&&g.evolutionStagesSeen.empty()&&g.evolutionFinalistT==0&&g.evolutionVictoryT==0);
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
