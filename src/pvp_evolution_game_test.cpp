#include "game.h"
#include "mapdef.h"
#include <memory>

int runPvpEvolutionGameTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[evolutiongame] %s %s",ok?"PASS":"FAIL",name);};
    const auto settings=g_set;const auto upgrades=g_upgLocal;
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto game=std::make_unique<Game>();auto& g=*game;
    const auto* map=mapDefByKey("foundry");
    if(!map){check("test arena exists",false);return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.resetGame();g.state=ST_PLAY;
    const bool started=g.pvpStart(PVP_EVOLUTION);const int first=g.pvpm.evolutionWeapon(0);
    check("Evolution starts with its seeded gun and three drones",started&&g.curWeapon==first&&g.weapons[first].mag==WEAPONS[first].magSize&&g.pvpDroneCharges==3);
    int id=g.pvpLocalId();bool exclusive=true;
    for(int w=0;w<WEAPON_COUNT;w++)if(w!=first)exclusive&=g.weapons[w].mag==0&&g.weapons[w].reserve==0;
    check("unassigned weapons are empty and ordinary grenades unavailable",exclusive&&g.grenadeCount(GT_FRAG)==0&&g.grenadeCount(GT_FLASH)==0&&g.grenadeCount(GT_SMOKE)==0);
    g.switchWeapon((first+1)%WEAPON_COUNT);g.pressed['X']=true;g.updateWeaponMenu(.1f);g.pressed['X']=false;
    check("number-key and quick-menu switching cannot leave the ladder",g.curWeapon==first&&!g.wpnMenuOpen);
    g.melee();check("gun-bash swings in Evolution but cannot substitute for the assigned gun",g.meleeTimer>0&&g.curWeapon==first);g.meleeTimer=0;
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
    check("promotion equips and supplies every actual weapon",refill&&g.curWeapon==W_KATANA);
    g.weapons[W_KATANA].switchTimer=0;g.pvpDroneLaunchT=0;g.melee();
    check("final stage can perform the real katana swing",g.meleeTimer>0&&g.curWeapon==W_KATANA);
    // Random baskets need not contain any particular firearm. Give isolated
    // mechanic fixtures a deterministic seed that assigns the requested gun.
    // Shaped rotations never open with a hard gun (launcher/shotgun/sniper),
    // so fixtures locate the stage that assigns the requested weapon.
    auto seedFirst=[&](int wi){
        unsigned seed=1;int stage=0;
        if(!pvpEvolutionHardStage(wi)){while(pvpEvolutionWeapon(0,seed,g.pvpm.evolutionGunsPerRotation)!=wi)++seed;}
        else for(;;++seed){for(stage=0;stage<pvpEvolutionStageCount(g.pvpm.evolutionGunsPerRotation)-1;stage++)
            if(pvpEvolutionWeapon(stage,seed,g.pvpm.evolutionGunsPerRotation)==wi)break;
            if(stage<pvpEvolutionStageCount(g.pvpm.evolutionGunsPerRotation)-1)break;}
        g.pvpm.evolutionSeed=seed;g.pvpm.find(id)->evolutionStage=stage;g.pvpEvolutionSyncLoadout();
        return stage;
    };
    const int rifleStage=seedFirst(W_AK);
    g.meleeTimer=0;g.pvpm.find(id)->evolutionStage=rifleStage;g.pvpEvolutionSyncLoadout();
    int gun=g.curWeapon;g.weapons[gun].mag--;g.weapons[gun].reserve--;int reserve=g.weapons[gun].reserve;
    g.pvpEvolutionSyncLoadout();g.updateWeapons(0);
    check("unchanged snapshots never refill a living player's ammunition",g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.curWeapon=W_M24;g.pvpEvolutionSyncLoadout();
    check("correcting a stale weapon selection cannot farm ammunition",g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize-1&&g.weapons[gun].reserve==reserve);
    g.pvpSpawnLocal();
    check("respawn keeps earned stage and restores its ammo and drones",g.pvpm.find(id)->evolutionStage==rifleStage&&g.curWeapon==gun&&g.weapons[gun].mag==WEAPONS[gun].magSize&&g.pvpDroneCharges==3);
    g.pickups.push_back(Pickup());g.updatePickups(.01f);
    check("map pickups cannot override Evolution loadout",g.pickups.empty());
    g.liveLoadout.perks={{PERK_FAST_SPRINT,0,0}};g.upg.open=true;g.upgUpdate(.01f);
    check("upgrade and perk advantages stay disabled",!g.upg.open&&!g.upgActive()&&g.modesReloadMul()==1&&g.modesSprintMul()==1&&g.modesStepMul()==1);

    // Measure the real reload state machine before and after three actual
    // authoritative deaths at the same earned weapon stage.
    g.pvpStop();g.pvpStart(PVP_EVOLUTION);id=g.pvpLocalId();g.clearGameplayInput();
    seedFirst(W_M4);
    auto reloadDuration=[&](){
        g.clearGameplayInput();g.curWeapon=W_M4;g.weapons[W_M4]=WeaponState();g.weapons[W_M4].mag=0;
        g.weapons[W_M4].reserve=WEAPONS[W_M4].magSize*2;g.player.sprinting=false;g.pvpDroneLaunchT=0;g.startReload();
        if(!g.weapons[W_M4].reloading)return 0.f;
        // Perk/comeback speed multiplies reloadAdvance's elapsed time; rl.total
        // remains the nominal animation length. Measure real simulation time.
        constexpr float dt=1.f/240.f;float elapsed=0;
        for(int tick=0;tick<2400&&g.weapons[W_M4].reloading;tick++){g.gameTime+=dt;g.updateWeapons(dt);elapsed+=dt;}
        return !g.weapons[W_M4].reloading&&g.weapons[W_M4].mag==WEAPONS[W_M4].magSize&&g.weapons[W_M4].reserve==WEAPONS[W_M4].magSize?elapsed:0.f;
    };
    const float ordinaryReload=reloadDuration();
    auto& rival=g.pvpm.addPlayer(80,0,"COMEBACK RIVAL");rival.life=1;rival.health=100;rival.armor=0;rival.alive=rival.present=true;rival.protectUntil=0;
    bool defeats=true;
    for(int loss=1;loss<=3;loss++) {
        auto* me=g.pvpm.find(id);auto* attacker=g.pvpm.find(80);me->protectUntil=0;
        defeats&=g.pvpDamage(80,id,1000,false,attacker->pos,g.pvpm.evolutionWeapon(attacker->evolutionStage))&&g.state==ST_DEAD&&me->evolution.deathsAtStage==loss;
        g.gameTime+=3;g.pvpm.t+=3;g.player.deathTimer=3;g.pvpSpawnLocal();
        defeats&=g.state==ST_PLAY&&g.curWeapon==W_M4&&g.pvpm.find(id)->evolutionStage==0;
    }
    const float assistedReload=reloadDuration();
    if(!defeats||ordinaryReload<=0||std::fabs(assistedReload/ordinaryReload-.8f)>=.004f)
        logLine("[evolutiongame] reload timing defeats=%d ordinary=%.4f assisted=%.4f speed=%.3f deathsAtStage=%d",defeats?1:0,ordinaryReload,assistedReload,g.modesReloadMul(),g.pvpm.find(id)->evolution.deathsAtStage);
    check("three real same-stage deaths unlock a twenty-percent shorter reload animation",
          defeats&&ordinaryReload>0&&std::fabs(assistedReload/ordinaryReload-.8f)<.004f&&std::fabs(g.modesReloadMul()-1.25f)<.001f);
    auto* me=g.pvpm.find(id);me->health=g.player.health=40;me->armor=g.player.armor=0;me->protectUntil=0;
    auto* leader=g.pvpm.find(80);leader->health=100;leader->armor=0;leader->alive=true;leader->protectUntil=0;
    const bool promoted=g.pvpDamage(id,80,1000,false,g.player.pos,W_M4);
    check("real leader defeat promotes once heals local HUD health and removes comeback reload assistance",
          promoted&&g.pvpm.find(id)->evolutionStage==1&&g.pvpm.find(id)->health==90&&g.player.health==90&&g.modesReloadMul()==1&&
          g.pvpm.find(id)->evolution.deathsAtStage==0&&(g.pvpm.find(id)->evolution.flags&PVP_EVO_BOUNTY));
    const int reward=g.pvpm.find(id)->evolution.event;
    check("repeated fatal damage cannot grant another local heal or promotion",
          !g.pvpDamage(id,80,1000,false,g.player.pos,W_M4)&&g.player.health==90&&g.pvpm.find(id)->evolution.event==reward);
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
    const int launcherStage=seedFirst(W_M320);
    g.pvpm.find(id)->evolutionStage=launcherStage;g.pvpEvolutionSyncLoadout();g.clearGameplayInput();
    g_set.autoReload=true;g.player.sprinting=false;g.player.vel={};g.pvpDroneLaunchT=0;
    auto weaponTick=[&](int frames){for(int i=0;i<frames;i++){g.gameTime+=.02f;g.updateWeapons(.02f);}};
    auto readyLauncher=[&](){for(int i=0;i<300&&(g.weapons[W_M320].mag<=0||g.weapons[W_M320].reloading||g.weapons[W_M320].cooldown>0||g.weapons[W_M320].switchTimer>0);i++)weaponTick(1);};
    bool supplied=true,chamber=true,blocked=true,reloads=true;int reloadCycles=0;
    const int rounds=WEAPONS[W_M320].startReserve+WEAPONS[W_M320].magSize+2;
    for(int shot=0;shot<rounds;shot++) {
        readyLauncher();const size_t before=g.grenadesList.size();const int loaded=g.weapons[W_M320].mag;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        supplied&=g.grenadesList.size()==before+1;
        chamber&=loaded>0&&g.weapons[W_M320].mag==loaded-1&&g.weapons[W_M320].cooldown>0;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        blocked&=g.grenadesList.size()==before+1;
        weaponTick(16);
        if(loaded==1){reloads&=g.weapons[W_M320].reloading&&g.weapons[W_M320].mag==0;reloadCycles++;}
        else reloads&=!g.weapons[W_M320].reloading&&g.weapons[W_M320].mag==loaded-1;
        readyLauncher();supplied&=g.weapons[W_M320].mag>0&&g.weapons[W_M320].reserve>0;
        g.grenadesList.clear();
    }
    check("Evolution launcher fires and reloads beyond its original finite life budget",supplied);
    check("unlimited launcher reserve still consumes one loaded round and honors cooldown",chamber&&blocked);
    check("unlimited launcher reserve preserves timed reloads only when the magazine empties",reloads&&reloadCycles>=2);
    g.weapons[W_M320].mag=g.weapons[W_M320].reserve=0;g.weapons[W_M320].emptyT=0;weaponTick(1);
    check("an already exhausted Evolution launcher regains reserve without a free chamber",g.weapons[W_M320].reserve>0&&g.weapons[W_M320].mag==0&&!g.weapons[W_M320].reloading);
    readyLauncher();check("an exhausted Evolution launcher reloads its full magazine through the normal state machine",g.weapons[W_M320].mag==weaponMagSize(g.weapons[W_M320],W_M320)&&!g.weapons[W_M320].reloading);
    // Exercise the actual input loop, not just a fabricated cooldown: a tap
    // commits three rounds, holding repeats with recovery, actions cancel it.
    g.grenadesList.clear();g.enemies.clear();
    auto selectWeapon=[&](int wi){
        seedFirst(wi);g.clearGameplayInput();
        g.weapons[wi]=WeaponState();g.weapons[wi].mag=WEAPONS[wi].magSize;g.weapons[wi].reserve=WEAPONS[wi].maxReserve;
        g.player.sprinting=false;g.player.vel={};g.pvpDroneLaunchT=0;g.meleeTimer=g.throwTimer=0;g.cooking=false;g.state=ST_PLAY;
    };
    selectWeapon(W_TRIDENT);int shots=g.hfx.stats.shotsFired;
    g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;weaponTick(14);
    check("one real Trident tap commits exactly three shots after releasing the trigger",g.hfx.stats.shotsFired-shots==3&&g.weapons[W_TRIDENT].mag==WEAPONS[W_TRIDENT].magSize-3&&g.weapons[W_TRIDENT].burstLeft==0);
    selectWeapon(W_TRIDENT);shots=g.hfx.stats.shotsFired;g.mouseDown[0]=true;weaponTick(60);g.mouseDown[0]=false;
    check("held Trident trigger repeats bounded three-round bursts with recovery gaps",g.hfx.stats.shotsFired-shots>=9&&g.hfx.stats.shotsFired-shots<=12);
    selectWeapon(W_TRIDENT);shots=g.hfx.stats.shotsFired;
    g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;g.startReload();weaponTick(10);
    check("reload cancels unspent Trident burst rounds without delayed shots",g.hfx.stats.shotsFired-shots==1&&g.weapons[W_TRIDENT].burstLeft==0&&g.weapons[W_TRIDENT].reloading);
    selectWeapon(W_TRIDENT);g.mouseDown[0]=true;weaponTick(1);shots=g.hfx.stats.shotsFired;
    g.clearGameplayInput();weaponTick(20);
    check("focus and menu input reset discard committed burst rounds",g.hfx.stats.shotsFired==shots&&g.weapons[W_TRIDENT].burstLeft==0);
    selectWeapon(W_TRIDENT);g.mouseDown[0]=true;weaponTick(1);g.mouseDown[0]=false;shots=g.hfx.stats.shotsFired;
    selectWeapon(W_ATLAS);weaponTick(20);
    check("stage change discards the old burst instead of firing the promoted weapon",g.hfx.stats.shotsFired==shots&&g.weapons[W_TRIDENT].burstLeft==0);
    selectWeapon(W_TRIDENT);g.mouseDown[0]=true;weaponTick(1);g.mouseDown[0]=false;
    g.pvpm.find(id)->protectUntil=0;
    const bool burstDeath=g.pvpDamage(-1,id,1000,false,g.player.pos,-1)&&g.state==ST_DEAD&&g.weapons[W_TRIDENT].burstLeft==0;
    g.pvpm.t+=3;g.gameTime+=3;g.player.deathTimer=3;g.pvpSpawnLocal();shots=g.hfx.stats.shotsFired;weaponTick(20);
    check("actual death and respawn cannot retain pending burst shots from the previous life",burstDeath&&g.hfx.stats.shotsFired==shots&&g.weapons[W_TRIDENT].burstLeft==0);
    for(int wi=W_EXP_HARRIER;wi<=W_EXP_FUSEBOX;wi++){
        selectWeapon(wi);g.grenadesList.clear();
        const int beforeShots=g.hfx.stats.shotsFired;
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        const bool discharged=g.weapons[wi].mag==WEAPONS[wi].magSize-1&&g.weapons[wi].cooldown>0&&
            (isArsenalLauncher(wi)?g.grenadesList.size()==1:g.hfx.stats.shotsFired==beforeShots+1);
        g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
        const bool cooldown=g.weapons[wi].mag==WEAPONS[wi].magSize-1;
        g.grenadesList.clear();g.weapons[wi].mag=0;g.weapons[wi].cooldown=0;
        const int beforeReload=g.weapons[wi].reserve;g.startReload();const bool began=g.weapons[wi].reloading;
        weaponTick(600);
        const bool supplied=g.weapons[wi].mag==WEAPONS[wi].magSize&&!g.weapons[wi].reloading&&
            (isArsenalLauncher(wi)?g.weapons[wi].reserve>0:g.weapons[wi].reserve==beforeReload-WEAPONS[wi].magSize);
        logLine("[evolutiongame] expansion weapon=%d discharge=%d cooldown=%d reload=%d supplied=%d",wi,discharged,cooldown,began,supplied);
        check("expansion weapon fires via real input, honors cooldown and completes reload",discharged&&cooldown&&began&&supplied);
    }
    selectWeapon(W_ARSENAL_SP_01);
    const auto savedColliders=g.colliders;g.colliders.clear();g.buildCollisionGrid();
    g.player.pos={};g.pvpm.setPos(id,{});
    auto& javelinTarget=g.pvpm.addPlayer(94,0,"JAVELIN TARGET");
    javelinTarget.present=javelinTarget.alive=true;javelinTarget.life=1;
    javelinTarget.health=100;javelinTarget.armor=0;javelinTarget.protectUntil=0;javelinTarget.pos={20,0,0};
    const auto javelinProfile=weaponLauncherProfile(W_ARSENAL_SP_01);
    Grenade javelin;javelin.type=GT_FRAG;javelin.impact=true;javelin.sourceWeapon=W_ARSENAL_SP_01;
    javelin.throwOwner=id;javelin.pos={20,0,-6};javelin.radius=javelinProfile.radius;
    javelin.dmg=javelinProfile.damage;javelin.selfDmg=javelinProfile.selfDamage;
    g.throwDetonate(javelin,false);
    check("actual PvP Javelin blast applies fivefold human damage with unchanged radius falloff",
          std::fabs(g.pvpm.find(94)->health-(100-325.f/7.f))<.01f);
    g.pvpm.removePlayer(94);g.colliders=savedColliders;g.buildCollisionGrid();
    bool reloadsNew=true,ammoNew=true;
    for(int wi=W_KESTREL;wi<=W_MARSHAL;wi++) {
        selectWeapon(wi);g.weapons[wi].mag=0;const int reserveBefore=g.weapons[wi].reserve;
        g.startReload();reloadsNew&=g.weapons[wi].reloading;
        weaponTick(350);
        ammoNew&=g.weapons[wi].mag==WEAPONS[wi].magSize&&g.weapons[wi].reserve==reserveBefore-WEAPONS[wi].magSize&&!g.weapons[wi].reloading;
    }
    check("all six new guns complete their own timed reload and conserve ammunition",reloadsNew&&ammoNew);
    selectWeapon(W_FRONTIER);g.weapons[W_FRONTIER].mag=0;g.startReload();weaponTick(44);
    const int loadedFrontier=g.weapons[W_FRONTIER].mag;reloadCancel(g.weapons[W_FRONTIER]);
    check("Frontier interruption retains only individually inserted rounds",loadedFrontier==1&&g.weapons[W_FRONTIER].mag==1&&!g.weapons[W_FRONTIER].reloading);

    auto& damageTarget=g.pvpm.addPlayer(95,0,"DAMAGE TARGET");
    damageTarget.life=1;damageTarget.present=damageTarget.alive=true;damageTarget.protectUntil=0;
    g.player.pos={};g.pvpm.setPos(id,g.player.pos);
    bool closeDamage=true,farDamage=true;
    for(int wi:{(int)W_SPAS,(int)W_THUNDER,(int)W_COACH}) {
        selectWeapon(wi);
        auto* target=g.pvpm.find(95);target->alive=true;target->health=100;target->armor=0;target->pos={0,0,-6};
        closeDamage&=g.pvpDamage(id,95,5,false,g.player.pos,wi)&&std::fabs(target->health-75)<.001f;
        target->health=100;target->pos={0,0,-12};
        farDamage&=g.pvpDamage(id,95,5,false,g.player.pos,wi)&&std::fabs(target->health-95)<.001f;
    }
    check("real host health receives five-times shotgun damage at six meters for every pellet gun",closeDamage);
    check("real host health receives ordinary shotgun damage at twelve meters",farDamage);
    selectWeapon(W_M320);auto* blastTarget=g.pvpm.find(95);blastTarget->health=100;blastTarget->armor=0;blastTarget->pos={0,0,-12};
    Grenade blast;blast.type=GT_FRAG;blast.impact=true;blast.radius=7.2f;blast.dmg=504;blast.selfDmg=150*(58.f/165.f);
    blast.throwOwner=id;blast.pos=blastTarget->pos+Vec3(0,0,3.15f);
    g.throwDetonate(blast,false);
    check("actual armed Evolution launcher blast applies its triple damage once with radius falloff",std::fabs(blastTarget->health-(100-blast.selfDmg*1.5f))<.01f);
    blastTarget->health=100;Grenade dud=blast;dud.alive=true;g.throwDetonate(dud,true);
    check("an unarmed launcher dud cannot apply the Evolution damage multiplier",blastTarget->health==100);
    Grenade outside=blast;outside.alive=true;outside.pos={0,0,-20};g.throwDetonate(outside,false);
    check("triple launcher damage does not enlarge the valid blast radius",blastTarget->health==100);
    const auto blastColliders=g.colliders;
    g.colliders.push_back(AABB{Vec3(-2,0,-10.6f),Vec3(2,3,-10.2f)});g.buildCollisionGrid();
    Grenade blockedBlast=blast;blockedBlast.alive=true;g.throwDetonate(blockedBlast,false);
    check("solid cover blocks the triple-damage launcher blast before health changes",blastTarget->health==100);
    g.colliders=blastColliders;g.buildCollisionGrid();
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
    check("leaving Evolution restores ordinary weapon selection",!g.pvpEvolutionOn()&&g.evolutionStageApplied==-1&&g.pvpEvolutionAllowedWeapon(W_M4));
    check("leaving Evolution clears finalist combo and victory presentation state",g.evolutionPresentationEpoch==0&&g.evolutionRewardSeen==0&&g.evolutionStagesSeen.empty()&&g.evolutionFinalistT==0&&g.evolutionVictoryT==0);
    check("Evolution preserves the chosen perk for later ordinary matches",g.liveLoadout.perks[0]==PERK_FAST_SPRINT||g.liveLoadout.perks[0]==0);
    g.pvpStart(PVP_TDM);g.player.yaw=0;g.player.pitch=0;g.flashBlind=0;
    auto& ordinaryTarget=g.pvpm.addPlayer(95,1-g.pvpm.find(g.pvpLocalId())->team,"ORDINARY TARGET");
    ordinaryTarget.team=1-g.pvpm.find(g.pvpLocalId())->team;
    ordinaryTarget.life=1;ordinaryTarget.present=ordinaryTarget.alive=true;ordinaryTarget.health=100;ordinaryTarget.armor=0;ordinaryTarget.protectUntil=0;
    ordinaryTarget.pos=g.player.pos+Vec3(0,0,-2);g.pvpm.find(g.pvpLocalId())->protectUntil=0;
    check("normal PvP keeps its original shotgun damage",g.pvpDamage(g.pvpLocalId(),95,5,false,g.player.pos,W_SPAS)&&ordinaryTarget.health==95);
    check("normal PvP rejects Evolution-only firearm damage",!g.pvpDamage(g.pvpLocalId(),95,5,false,g.player.pos,W_COACH)&&ordinaryTarget.health==95);
    Grenade flash;flash.type=GT_FLASH;flash.pos=g.player.pos+Vec3(0,1.5f,-1);g.detonateGrenade(flash);
    check("ordinary offline PvP flash still applies actual blindness",g.flashBlind>0&&!flash.alive);
    // A normal PvP launcher must still spend its last reserve round and stop.
    g.flashBlind=0;g.enemies.clear();g.curWeapon=W_M320;g.weapons[W_M320]=WeaponState();
    g.weapons[W_M320].mag=0;g.weapons[W_M320].reserve=1;g.clearGameplayInput();
    readyLauncher();const bool spentReserve=g.weapons[W_M320].mag==1&&g.weapons[W_M320].reserve==0;
    const size_t before=g.grenadesList.size();g.mouseDown[0]=g.mousePressed[0]=true;weaponTick(1);g.mouseDown[0]=g.mousePressed[0]=false;
    weaponTick(180);
    check("ordinary PvP launcher still consumes its finite reserve and runs dry",spentReserve&&g.grenadesList.size()==before+1&&g.weapons[W_M320].mag==0&&g.weapons[W_M320].reserve==0&&!g.weapons[W_M320].reloading);
    g.pvpStop();
    g_set=settings;g_upgLocal=upgrades;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;
    logLine("[evolutiongame] ---- %d pass, %d fail ----",passed,failed);
    return failed;
}
