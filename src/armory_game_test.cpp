#include "game.h"
#include "armory_game.h"
#include "armory_preview.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>

int runArmoryGameTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? passed : failed)++;
        logLine("[armory-game-test] %s %s", ok ? "PASS" : "FAIL", name);
    };
    auto close = [](float a, float b) { return std::fabs(a-b) < .0001f; };
    const auto settings = g_set;
    const auto profile = prog::g_prof;
    const auto upgrades = g_upgLocal;
    const bool readOnly = prog::g_profReadOnly, dirty = prog::g_profDirty;
    prog::g_profReadOnly = true;
    prog::g_prof = prog::Profile();
    prog::g_prof.xp = prog::xpForLevel(prog::MAX_LEVEL);
    for (auto& xp : prog::g_prof.wxp) xp = 10000;
    armory::refreshUnlocks(prog::g_prof);
    g_upgLocal = UpgLevels();
    g_set.skin = 0; g_set.primary = W_M4;
    g_set.key[ACT_KNIFE] = 'V'; g_set.key[ACT_FORWARD] = 'W';

    bool stock = true;
    for (int wi = 0; wi < WEAPON_COUNT; wi++) {
        WeaponState w;
        const auto actual = armoryWeaponDef(w, wi);
        const auto& base = WEAPONS[wi];
        stock &= actual.magSize == base.magSize && close(actual.damage, base.damage) &&
            close(actual.range, base.range) && close(actual.rpm, base.rpm) &&
            close(actual.spreadHip, base.spreadHip) && close(actual.spreadAds, base.spreadAds) &&
            close(actual.recoil, base.recoil) && close(actual.reloadTime, base.reloadTime) &&
            close(weaponMovementMul(w, wi), 1) && close(weaponAdsDuration(w, wi), weaponAdsSettleTime(wi));
    }
    check("stock gameplay preserves all twenty weapon baselines", stock);

    WeaponState legacy;
    legacy.suppressor = legacy.grip = true;
    check("legacy suppressor and grip apply once including ADS cost",
        close(armoryWeaponDef(legacy, W_M4).damage, WEAPONS[W_M4].damage * SUPPRESSOR_DMG_MUL) &&
        close(armoryWeaponDef(legacy, W_M4).recoil, WEAPONS[W_M4].recoil * RECOIL_GRIP_MUL) &&
        close(weaponAdsDuration(legacy, W_M4), weaponAdsSettleTime(W_M4) * 1.15f));

    WeaponState extended;
    extended.armoryConfigured = true;
    extended.configuration.weapon = W_M4;
    extended.configuration.attachments[armory::MAGAZINE] = armory::EXTENDED_MAG;
    extended.mag = 3; extended.reserve = 100;
    const int cap = weaponMagSize(extended, W_M4);
    reloadStart(extended, W_M4);
    check("empty-reload preview equals the actual configured magazine reload", [&]() {
        WeaponState empty = extended; empty.mag = 0; empty.reloading = false;
        reloadStart(empty, W_M4);
        return close(weaponBuildReloadDuration(empty.configuration), empty.rl.total);
    }());
    const float commitAt = reloadPhaseStart(extended.rl, RP_MAG_IN) + extended.rl.dur[RP_MAG_IN];
    reloadAdvance(extended, W_M4, commitAt - .001f);
    reloadCancel(extended);
    check("extended-mag cancellation before commit conserves all rounds", cap > 30 && extended.mag == 3 && extended.reserve == 100);
    reloadStart(extended, W_M4);
    const float snapshotTime = extended.rl.total;
    extended.configuration.attachments[armory::MAGAZINE] = armory::QUICK_MAG;
    reloadAdvance(extended, W_M4, snapshotTime + 20);
    const int reserveAfter = extended.reserve;
    reloadAdvance(extended, W_M4, 20);
    check("large reload dt commits the starting capacity exactly once", extended.mag == cap && extended.reserve == 103-cap && extended.reserve == reserveAfter && !extended.reloading);
    extended.mag = 0; extended.reserve = 100;
    reloadStart(extended, W_M4);
    reloadAdvance(extended, W_M4, reloadPhaseStart(extended.rl, RP_MAG_IN) + extended.rl.dur[RP_MAG_IN] + .001f);
    const int committed = extended.mag;
    reloadCancel(extended);
    check("cancelling after commit keeps the seated magazine", committed == weaponMagSize(extended, W_M4) && extended.mag + extended.reserve == 100);

    WeaponState shells;
    shells.armoryConfigured = true; shells.configuration.weapon = W_SPAS;
    shells.configuration.attachments[armory::MAGAZINE] = armory::QUICK_MAG;
    shells.reserve = 20;
    reloadStart(shells, W_SPAS);
    check("shell reload preview equals the actual configured full reload", close(weaponBuildReloadDuration(shells.configuration), shells.rl.total));
    const float scale = weaponReloadScale(shells, W_SPAS);
    const float firstShell = shells.rl.dur[RP_MAG_OUT] + shells.rl.shellTime;
    check("shell opening, insert, charge and return share configured timing",
        close(shells.rl.dur[RP_MAG_OUT], .30f*scale) && close(shells.rl.shellTime, .50f*scale) &&
        close(shells.rl.dur[RP_CHARGE], .35f*scale) && close(shells.rl.dur[RP_RETURN], .25f*scale));
    reloadAdvance(shells, W_SPAS, firstShell - .001f);
    bool beforeShell = shells.mag == 0;
    reloadAdvance(shells, W_SPAS, .002f);
    reloadCancel(shells);
    check("shell cancellation keeps only inserts whose scaled commit time passed", beforeShell && shells.mag == 1 && shells.reserve == 19);
    reloadStart(shells, W_SPAS); reloadAdvance(shells, W_SPAS, 100);
    check("large dt shell reload respects custom capacity and conserves ammo", shells.mag == weaponMagSize(shells, W_SPAS) && shells.mag + shells.reserve == 20 && !shells.reloading);

    auto first = std::make_unique<Game>(), second = std::make_unique<Game>();
    auto& g = *first; auto& other = *second;
    auto fresh = [&](Game& target) {
        target.pvpStop(); target.gameMode = MODE_SURVIVAL; target.resetGame(); target.state = ST_PLAY;
        target.startWeapon = W_M4; target.curWeapon = W_M4; target.waveScaling = false;
        target.clearGameplayInput(); target.vm.dbgInit = true; target.vm.dbgReload = -1; target.vm.dbgFlags = 0;
    };
    auto& inventory = prog::g_prof.inventory;
    fresh(g);
    check("RPG is on zero by default and unassigned guns remain in the quick menu",
        g.weaponSlot(9)==W_RPG&&g.weaponSlot(10)==W_DEAGLE&&g.weaponSlot(11)==signatureWeapon(g_set.skin));
    armory::assignWeaponKey(prog::g_prof.weaponKeys,1,W_RPG);
    g.pressed['2']=true;g.updateWeapons(.016f);
    check("actual number-key input selects the customized RPG slot",g.curWeapon==W_RPG);
    g.clearGameplayInput();
    check("wheel order follows the customized number slots",g.nextMatchWeapon(g.weaponSlot(0),1)==W_RPG);
    prog::g_prof.weaponKeys=prog::Profile().weaponKeys;
    inventory.active = 0;
    auto& loadout = inventory.loadouts[0];
    loadout.build[0].weapon = W_M4;
    loadout.build[0].attachments[armory::MAGAZINE] = armory::EXTENDED_MAG;
    loadout.build[0].attachments[armory::STOCK] = armory::LIGHTWEIGHT_STOCK;
    loadout.build[0].attachments[armory::BARREL] = armory::COMPACT_BARREL;
    loadout.build[0].attachments[armory::AMMUNITION] = armory::SOFT_POINT_AMMO;
    loadout.build[1].weapon = W_MP7;
    loadout.grenade = GT_SMOKE;
    fresh(g); g.progSpawnApply();
    check("spawn equips both selected builds and tactical without removing the arsenal",
        g.curWeapon == W_M4 && g.lastWeapon == W_MP7 && g.grenadeType == GT_SMOKE &&
        g.weapons[W_M4].armoryConfigured && g.weapons[W_MP7].armoryConfigured &&
        g.weapons[W_M4].mag == weaponMagSize(g.weapons[W_M4], W_M4) && g.pvpEvolutionAllowedWeapon(W_M24) && g.pvpEvolutionAllowedWeapon(W_KATANA));
    const auto deployed = g.weapons[W_M4].configuration;
    {
        WeaponState displayed=g.weapons[W_M4];displayed.configuration.skin=2;displayed.configuration.charm=3;
        auto appearance=armoryAppearance(displayed,W_M4);
        check("held weapon consumes the complete spawned build including finish charm and every attachment",
            appearance.skin==2&&appearance.charm==3&&appearance.attachments==deployed.attachments);
    }
    loadout.gadgets={{GT_AIR,GT_GUNSHIP,GT_ANTIAIR}};
    fresh(g);g.progSpawnApply();
    check("redeployment maps saved support gadget IDs into the co-op pool",
        g.gadgetSlot(0)==GT_AIR&&g.gadgetSlot(1)==GT_GUNSHIP&&g.gadgetSlot(2)==GT_ANTIAIR&&g.grenadeType==GT_AIR);
    g.gadgetPickOpenNow();for(bool& selected:g.gadgetDraft)selected=false;
    g.gadgetDraft[0]=g.gadgetDraft[2]=g.gadgetDraft[6]=true;g.gadgetPickClose(true);
    check("saving a gadget picker updates only the active saved loadout",
        loadout.gadgets==std::array<int,3>{{GT_FRAG,GT_SMOKE,GT_DSHK}}&&inventory.loadouts[1].gadgets==std::array<int,3>{{GT_FRAG,GT_FLASH,GT_SMOKE}});
    fresh(g);g.progSpawnApply();
    check("a saved picker kit survives match reset and deployment",g.gadgetSlot(0)==GT_FRAG&&g.gadgetSlot(1)==GT_SMOKE&&g.gadgetSlot(2)==GT_DSHK);
    loadout.gadgets={{GT_DRONE,GT_DSHK,GT_FLASH}};
    fresh(g);g.progSpawnApply();
    bool available=true;for(int slot=0;slot<3;slot++)available&=g.gadgetSlot(slot)!=GT_DRONE;
    check("restricted modes use available fallback gadgets without destroying the saved kit",available&&loadout.gadgets[0]==GT_DRONE&&loadout.gadgets[1]==GT_DSHK);
    inventory.active=-1;prog::g_prof.arsenalGadgets={{GT_AIR,GT_GUNSHIP,GT_ANTIAIR}};
    fresh(g);g.progSpawnApply();
    check("the Arsenal sentinel restores its own persistent gadget kit",g.gadgetSlot(0)==GT_AIR&&g.gadgetSlot(1)==GT_GUNSHIP&&g.gadgetSlot(2)==GT_ANTIAIR);
    inventory.active=0;loadout.gadgets={{GT_FRAG,GT_FLASH,GT_SMOKE}};fresh(g);g.progSpawnApply();
    const auto stats = armory::resolve(deployed);
    check("mobility, ADS, sprint handling and damage use the deployed resolver",
        close(weaponMovementMul(g.weapons[W_M4], W_M4), stats.move) && stats.move > 1 &&
        close(g.adsDuration(W_M4), stats.ads) && stats.ads < weaponAdsSettleTime(W_M4) &&
        close(weaponSprintFireDelay(g.weapons[W_M4], W_M4), stats.sprintDelay) && stats.sprintDelay < sprintFireDelay(W_M4) &&
        close(armoryWeaponDef(g.weapons[W_M4], W_M4).damage, stats.damage) && stats.damage > WEAPONS[W_M4].damage);

    g.weapons[W_M4].mag = 2; g.weapons[W_M4].reserve = 11;
    loadout.build[0].attachments[armory::MAGAZINE] = armory::QUICK_MAG;
    g.state = ST_PAUSE; g.updateWeaponMenu(0); g.state = ST_PLAY;
    g.switchWeapon(W_MP7); g.weapons[W_MP7].switchTimer = 0; g.switchWeapon(W_M4); g.weapons[W_M4].switchTimer = 0;
    check("menu edits and weapon switches neither mutate a deployed build nor refill ammo",
        g.weapons[W_M4].mag == 2 && g.weapons[W_M4].reserve == 11 &&
        g.weapons[W_M4].configuration.attachments == deployed.attachments && weaponMagSize(g.weapons[W_M4], W_M4) == cap);
    fresh(other); other.progSpawnApply();
    check("two Game instances retain independent builds for the same weapon",
        weaponMagSize(g.weapons[W_M4], W_M4) == cap && weaponMagSize(other.weapons[W_M4], W_M4) < WEAPONS[W_M4].magSize &&
        g.weapons[W_M4].configuration.attachments != other.weapons[W_M4].configuration.attachments);
    const int reserveBeforeSpawn = g.weapons[W_M4].reserve;
    g.progSpawnApply();
    check("next spawn applies the edited magazine without increasing reserve",
        weaponMagSize(g.weapons[W_M4], W_M4) < WEAPONS[W_M4].magSize && g.weapons[W_M4].mag == weaponMagSize(g.weapons[W_M4], W_M4) && g.weapons[W_M4].reserve == reserveBeforeSpawn);

    loadout.melee = 1; fresh(g); g.progSpawnApply();
    g.pressed['V'] = true; g.updateWeapons(0); g.clearGameplayInput();
    check("katana melee selection makes the melee binding equip the existing blade", g.curWeapon == W_KATANA && g.meleeTimer == 0);
    g.pressed['V'] = true; g.updateWeapons(0); g.clearGameplayInput();
    check("the selected katana uses its normal swing and combo path", g.curWeapon == W_KATANA && g.meleeTimer > 0 && g.meleeStage == 0);
    loadout.melee = 0; fresh(g); g.progSpawnApply();
    g.pressed['V'] = true; g.updateWeapons(0); g.clearGameplayInput();
    check("knife melee selection preserves the quick stab without unequipping the gun", g.curWeapon == W_M4 && g.meleeTimer > 0 && g.meleeStage == 3);
    g.meleeTimer = 0;

    prog::g_prof.camo[W_M24] = 2; prog::g_prof.charm = 0;
    fresh(g); g.progSpawnApply();
    prog::g_prof.camo[W_M24] = 3;
    check("unconfigured weapons retain their deployment cosmetic snapshot",
        armoryAppearance(g.weapons[W_M24], W_M24).skin == 2 && armoryAppearance(g.weapons[W_M24], W_M24).charm == 0);
    g.curWeapon = W_DEAGLE;
    const int firedXp = prog::g_prof.wxp[W_M4], heldXp = prog::g_prof.wxp[W_DEAGLE];
    Enemy delayed; delayed.health = 1; delayed.alive = true;
    g.damageEnemy(delayed, 100, true, delayed.pos, false, W_M4);
    check("delayed lethal damage credits the firing weapon after a switch",
        !delayed.alive && prog::g_prof.wxp[W_M4] == firedXp + 15 && prog::g_prof.wxp[W_DEAGLE] == heldXp);

    // The shot goes through the actual hitscan, damage and recoil path, with deterministic spread.
    auto shot = [&](bool custom) {
        g.enemies.clear(); g.player = PlayerState(); g.player.pos = {0,0,0}; g.player.pitch = -.06f;
        Enemy enemy; enemy.pos = {0,0,-6}; enemy.health = enemy.maxHealth = 1000; enemy.alive = true;
        g.enemies.push_back(enemy); g.curWeapon = W_M4; g.adsT = 1; g.bloom = 0; g.recoilShot = 0; g.recoilIdleT = 1;
        g.weapons[W_M4] = WeaponState(); g.weapons[W_M4].mag = 10;
        if (custom) { g.weapons[W_M4].armoryConfigured = true; g.weapons[W_M4].configuration.weapon = W_M4;
            g.weapons[W_M4].configuration.attachments[armory::AMMUNITION] = armory::SOFT_POINT_AMMO;
            g.weapons[W_M4].configuration.attachments[armory::UNDERBARREL] = armory::FOREGRIP; }
        rnd01Seed(42); g.tryFire();
        return 1000-g.enemies[0].health;
    };
    const float normalDamage = shot(false), normalKick = g.player.recoilPitch;
    const float customDamage = shot(true), customKick = g.player.recoilPitch;
    const auto customDef = armoryWeaponDef(g.weapons[W_M4], W_M4);
    const float expectedDamageRatio = customDef.damage * weaponFalloff(customDef, 6) /
        (WEAPONS[W_M4].damage * weaponFalloff(WEAPONS[W_M4], 6));
    check("live hitscan spends one round and applies effective damage and recoil",
        normalDamage > 0 && std::fabs(customDamage/normalDamage-expectedDamageRatio) < .002f &&
        customKick < normalKick && g.weapons[W_M4].mag == 9);
    g.weapons[W_M4].configuration.attachments[armory::AMMUNITION] = armory::HIGH_VELOCITY_AMMO;
    g.tryFire();
    check("actual fire cooldown follows customized RPM", close(g.weapons[W_M4].cooldown, 60.f/armory::resolve(g.weapons[W_M4].configuration).rpm));
    const float actualSpread = weaponShotSpread(g.weapons[W_M4], W_M4, .3f, .216f, 2, .2f, .01f);
    const auto def = armoryWeaponDef(g.weapons[W_M4], W_M4);
    check("firing and HUD share the movement, ADS and bloom spread calculation",
        close(actualSpread, lerpf(def.spreadHip, def.spreadAds, .3f)*(1+2*.025f+.2f*.28f)+.01f*(1-.216f)));

    auto walkSpeed = [&](bool custom) {
        g.player = PlayerState(); g.player.pos = {0,0,0}; g.aiming = false;
        g.clearGameplayInput(); g.keys[g_set.key[ACT_FORWARD]] = true;
        g.weapons[W_M4] = WeaponState(); g.curWeapon = W_M4;
        if (custom) { g.weapons[W_M4].armoryConfigured = true; g.weapons[W_M4].configuration.weapon = W_M4;
            g.weapons[W_M4].configuration.attachments[armory::STOCK] = armory::LIGHTWEIGHT_STOCK; }
        for (int i = 0; i < 120; i++) g.updatePlayer(1.f/60.f);
        g.clearGameplayInput();
        return length(Vec3(g.player.vel.x,0,g.player.vel.z));
    };
    const float stockSpeed = walkSpeed(false), lightSpeed = walkSpeed(true);
    check("actual player movement responds to the equipped stock", stockSpeed > 4.9f && lightSpeed > stockSpeed*1.04f);

    fresh(g); g.progSpawnApply();
    g.score = 10000;
    const int oldCap = weaponMagSize(g.weapons[W_M4], W_M4);
    g.weapons[W_M4].mag = 2;
    UpgLevels levels; levels.lvl[W_M4] = 1; g.upgApplyLevels(levels);
    check("wave upgrade purchase grants only the customized capacity delta",
        g.weapons[W_M4].mag == 2 + weaponMagSize(g.weapons[W_M4], W_M4)-oldCap);
    const auto previewBefore = armory::resolve(deployed);
    const float reloadBefore = weaponBuildReloadDuration(deployed);
    g_upgLocal.lvl[W_M4] = UPG_MAX_LEVEL;
    const auto previewAfter = armory::resolve(deployed);
    check("out-of-game Armory stats never inherit wave upgrades", close(previewBefore.damage, previewAfter.damage) && previewBefore.magazine == previewAfter.magazine && close(reloadBefore, weaponBuildReloadDuration(deployed)));
    WeaponPresentation remote; remote.flags=WP_RELOAD|WP_EMPTY; remote.phase=RP_MAG_SWAP; remote.phaseU=500;
    remote.armoryConfigured=true; remote.configuration=deployed;
    auto upgradedPose=worldWeaponPose(W_M4,remote); g_upgLocal=UpgLevels();
    auto neutralPose=worldWeaponPose(W_M4,remote);
    bool samePose=true; for(int i=0;i<16;i++) samePose &= close(upgradedPose.magazine.m[i],neutralPose.magazine.m[i]);
    check("remote reload pose does not inherit local upgrades",samePose);

    fresh(g); g.progSpawnApply();
    const int active = inventory.active;
    loadout.build[0].attachments[armory::OPTIC] = armory::RED_DOT;
    loadout.build[0].skin = 2;
    g.gameMode = MODE_EXTRACTION; g.weapons[W_M4].mag = 3; g.weapons[W_M4].reserve = 7;
    g.progSpawnApply();
    check("Extraction drops stale bonuses without changing its ammo ledger or saved selection",
        g.weapons[W_M4].armoryConfigured && weaponMagSize(g.weapons[W_M4], W_M4) == WEAPONS[W_M4].magSize &&
        g.weapons[W_M4].optic == OPT_REDDOT && g.weapons[W_M4].configuration.skin == 2 &&
        g.weapons[W_M4].configuration.attachments[armory::AMMUNITION] == 0 &&
        g.weapons[W_M4].mag == 3 && g.weapons[W_M4].reserve == 7 && inventory.active == active);
    g.gameMode = MODE_PRACTICE; g.hostilesEnabled = false; g.mapIndex = worldWarMapId();
    const bool ww = g.pvpStart(PVP_WW2);
    check("WWII retains faction-only stock weapons and preserves modern selection",
        ww && isWorldWarWeapon(g.curWeapon) && !g.weapons[g.curWeapon].armoryConfigured && !g.pvpEvolutionAllowedWeapon(W_M4) && inventory.active == active);
    g.pvpStop();
    if (const auto* map = mapDefByKey("foundry")) g.mapIndex = map->id;
    const bool evolution = g.pvpStart(PVP_EVOLUTION);
    check("Evolution retains stage weapons without Armory bonuses",
        evolution && g.curWeapon == W_M4 && !g.weapons[W_M4].armoryConfigured && g.weapons[W_M4].mag == WEAPONS[W_M4].magSize && inventory.active == active);
    g.pvpStop(); g.gameMode = MODE_SURVIVAL; g.progSpawnApply();
    check("returning to an ordinary mode restores the selected modern build", g.weapons[W_M4].armoryConfigured && g.curWeapon == loadout.build[0].weapon);
    g.startWeapon = W_M24; g.curWeapon = W_M24; g.progSpawnApply();
    check("explicit start-weapon override wins and clears stale builds", g.curWeapon == W_M24 && !g.weapons[W_M4].armoryConfigured && !g.prt.spawnApplied);

    // Leave the old match active, as returning to the menu does; deploy owns cleanup.
    g.startWeapon = g_set.primary = W_M4; g.netChoice = 0;
    const auto* foundry = mapDefByKey("foundry");
    check("deployment regression map supports Evolution", foundry && pvpRulesForMap(foundry->id) && pvpRulesForMap(foundry->id)->supports(PVP_EVOLUTION));
    if (foundry) for (int mode : {PVP_WW2, PVP_EVOLUTION}) {
        g.gameMode = MODE_DEATHMATCH; g.hostilesEnabled = true; g.pvpSel = mode;
        g.mapIndex = mode == PVP_WW2 ? worldWarMapId() : foundry->id;
        g.deploy();
        bool restricted = g.pvpOn() && g.pvpm.mode == mode && g.gameMode == MODE_PRACTICE;
        for (int wi = 0; wi < WEAPON_COUNT; wi++) {
            const bool allowed = mode == PVP_WW2 ? worldWarCanUseWeapon(wi, g.worldWarTeam()) : wi == W_M4;
            const int reserve = mode == PVP_EVOLUTION && allowed ? std::max(WEAPONS[wi].startReserve, WEAPONS[wi].magSize*3) : WEAPONS[wi].startReserve;
            restricted &= !g.weapons[wi].armoryConfigured && g.pvpEvolutionAllowedWeapon(wi) == allowed &&
                g.weapons[wi].mag == (allowed ? WEAPONS[wi].magSize : 0) && g.weapons[wi].reserve == (allowed ? reserve : 0);
        }
        check(mode == PVP_WW2 ? "actual WWII deployment starts faction-only stock loadout" : "actual Evolution deployment starts its stock stage loadout", restricted);
        g.state = ST_MENU; g.gameMode = MODE_SURVIVAL; g.hostilesEnabled = true;
        check("return-to-menu fixture retains the previous active match", g.pvpOn());
        g.deploy();
        check(mode == PVP_WW2 ? "WWII-to-Survival deployment restores modern builds and ammunition" : "Evolution-to-Survival deployment restores modern builds and ammunition",
            !g.pvpOn() && g.gameMode == MODE_SURVIVAL && g.curWeapon == W_M4 && g.lastWeapon == W_MP7 &&
            g.weapons[W_M4].armoryConfigured && g.weapons[W_MP7].armoryConfigured && g.prt.spawnApplied &&
            g.weapons[W_M4].configuration.attachments == loadout.build[0].attachments &&
            g.weapons[W_M4].mag == weaponMagSize(g.weapons[W_M4], W_M4) && g.weapons[W_M4].reserve == WEAPONS[W_M4].startReserve &&
            g.weapons[W_MP7].mag == weaponMagSize(g.weapons[W_MP7], W_MP7) && g.weapons[W_MP7].reserve == WEAPONS[W_MP7].startReserve &&
            g.weapons[W_M24].mag == WEAPONS[W_M24].magSize && g.weapons[W_M24].reserve == WEAPONS[W_M24].startReserve &&
            g.grenadeType == loadout.grenade && inventory.active == active);
    }
    g.gameMode = MODE_ZOMBIE; g.deploy();
    check("actual Zombie deployment equips the secondary build first",
        !g.pvpOn() && g.curWeapon == W_MP7 && g.lastWeapon == W_M4 && g.weapons[W_M4].armoryConfigured && g.weapons[W_MP7].armoryConfigured);
    g.gameMode = MODE_SURVIVAL; g.startWeapon = W_M24; g.deploy();
    check("actual deployment honors the CLI weapon override",
        g.curWeapon == W_M24 && !g.weapons[W_M4].armoryConfigured && !g.weapons[W_MP7].armoryConfigured && !g.prt.spawnApplied);

    // Real UDP delivery exercises the first XR reset and subsequent accepted snapshots.
    loadout.build[0].attachments[armory::OPTIC] = armory::IRON_SIGHT;
    loadout.build[0].charm = 3; loadout.build[0].stickers[2] = 4;
    loadout.build[1].attachments[armory::OPTIC] = armory::ACOG;
    loadout.build[1].skin = 3; loadout.build[1].charm = 2; loadout.build[1].stickers[0] = 5;
    auto campaignBuilds = [&](const Game& target) {
        bool ok = target.curWeapon == W_M4 && target.exAmmo.primary == W_M4 && inventory.active == active;
        for (const auto& saved : loadout.build) {
            const auto& w = target.weapons[saved.weapon];
            ok &= w.armoryConfigured && w.configuration.weapon == saved.weapon &&
                w.configuration.attachments[armory::OPTIC] == saved.attachments[armory::OPTIC] && w.optic == armory::resolve(saved).optic &&
                w.configuration.skin == saved.skin && w.configuration.charm == saved.charm && w.configuration.stickers == saved.stickers &&
                !w.suppressor && !w.grip && weaponMagSize(w, saved.weapon) == WEAPONS[saved.weapon].magSize;
            for (int slot = armory::MUZZLE; slot < armory::SLOT_COUNT; slot++) ok &= w.configuration.attachments[slot] == 0;
        }
        return ok;
    };
    auto ammunition = [](const Game& target) {
        std::array<int, MODERN_WEAPON_COUNT> totals{};
        for (int wi = 0; wi < MODERN_WEAPON_COUNT; wi++) totals[wi] = target.weapons[wi].mag + target.weapons[wi].reserve;
        return totals;
    };
    std::array<int, MODERN_WEAPON_COUNT> initialIssue{};
    for (int wi : std::initializer_list<int>{W_M4, W_DEAGLE, signatureWeapon(g_set.skin)}) initialIssue[wi] = EX_AMMO[wi].loaded + EX_AMMO[wi].reserve;
    const auto* blackwater = mapDefByKey("blackwater");
    constexpr int port = 25986;
    const bool hosted = blackwater && g.net.host(port, true, blackwater->id, "ARMORY_HOST");
    check("Extraction Armory loopback host binds", hosted);
    if (hosted) {
        g.net.setZombieMode(2); g.startWeapon = W_M4; g.deploy();
        check("Extraction host deployment retains appearance with exact campaign issue",
            campaignBuilds(g) && ammunition(g) == initialIssue && g.exAmmo.accounts[g.net.myId()].total == initialIssue);
        other.net.beginJoin(port, "127.0.0.1", "ARMORY_CLIENT");
        auto pump = [&](int ms) {
            DWORD until = GetTickCount() + ms;
            while ((int)(until - GetTickCount()) > 0) { g.net.update(0); other.net.update(0); Sleep(2); }
        };
        pump(700);
        const bool joined = other.net.status() == NET_READY && other.net.zombieMode() == 2 && other.net.netMap() == blackwater->id;
        check("Extraction Armory client completes real handshake", joined);
        if (joined) {
            other.startWeapon = W_M4; other.deploy();
            check("Extraction client deployment configures both builds before the first snapshot",
                !other.exReceived && campaignBuilds(other) && ammunition(other) == initialIssue);
            auto snapshot = [&]() {
                ++g.ex.seq; g.net.sendExtraction(extractionEncode(g.ex), true); pump(100); other.extractionUpdate(0);
            };
            other.curWeapon = W_DEAGLE; other.weapons[W_M4].mag -= 2;
            snapshot();
            check("first authoritative XR restores both saved sights and cosmetics before exact ledger issue",
                other.exReceived && other.ex.epoch == g.ex.epoch && other.ex.seq == g.ex.seq && campaignBuilds(other) &&
                ammunition(other) == initialIssue && other.exAmmo.accounts[other.net.myId()].total == initialIssue &&
                other.weapons[W_M4].mag == EX_AMMO[W_M4].loaded && other.weapons[W_M4].reserve == EX_AMMO[W_M4].reserve);
            other.tryFire();
            auto spentIssue = initialIssue; --spentIssue[W_M4];
            check("Extraction fixture spends a round through actual firing", ammunition(other) == spentIssue);
            snapshot(); snapshot();
            check("later accepted XR snapshots preserve builds without reissuing spent ammunition",
                other.ex.seq == g.ex.seq && campaignBuilds(other) && ammunition(other) == spentIssue);
            const int oldEpoch = g.ex.epoch;
            g.extractionStart(); snapshot();
            check("new Extraction epoch restores builds and issues one fresh ammunition budget",
                g.ex.epoch > oldEpoch && other.ex.epoch == g.ex.epoch && campaignBuilds(other) && ammunition(other) == initialIssue);
            other.startWeapon = W_M24; other.deploy(); snapshot();
            auto overrideIssue = initialIssue; overrideIssue[W_M24] = EX_AMMO[W_M24].loaded + EX_AMMO[W_M24].reserve;
            check("Extraction first snapshot preserves CLI primary and rare-weapon ledger budget",
                other.exReceived && other.ex.epoch == g.ex.epoch && other.curWeapon == W_M24 && other.exAmmo.primary == W_M24 &&
                !other.weapons[W_M4].armoryConfigured && !other.weapons[W_MP7].armoryConfigured && !other.prt.spawnApplied && ammunition(other) == overrideIssue);
        }
    }
    other.net.leave(); g.net.leave();

    // Migration retains old classes as data; only inventory.active selects deployments.
    prog::g_prof = prog::Profile(); prog::g_prof.xp = prog::xpForLevel(prog::MAX_LEVEL);
    for (auto& xp : prog::g_prof.wxp) xp = 10000;
    prog::g_prof.activeClass = 4; prog::g_prof.camo[W_M4] = 2; prog::g_prof.charm = 3;
    for (int slot = 0; slot < prog::CLASS_SLOTS; slot++) {
        auto& c = prog::g_prof.cls[slot]; c = prog::classDefault(slot); c.used = true;
        c.primary = W_M4; c.secondary = W_MP7; c.optic[0] = OPT_IRON; c.supp[0] = c.grip[0] = true;
        c.melee = slot % 2; c.grenade = slot % 3;
    }
    armory::migrateLegacy(prog::g_prof);
    check("deployment fixture migrates all five used legacy classes", inventory.loadouts.size() == 5 && inventory.active == 4 && prog::g_prof.activeClass == 4);
    g.gameMode = MODE_SURVIVAL; g.mapIndex = MAP_STREET; g.startWeapon = g_set.primary = W_M4;
    for (int slot = 0; slot < prog::CLASS_SLOTS; slot++) {
        const bool selected = armory::activateLoadout(inventory, slot);
        g.deploy();
        const auto& c = prog::g_prof.cls[slot];
        check("each migrated legacy slot deploys its saved equipment while retaining the old class",
            selected && inventory.loadouts[slot].name == c.name && c.used && prog::g_prof.activeClass == 4 &&
            g.curWeapon == W_M4 && g.lastWeapon == W_MP7 && g.weapons[W_M4].armoryConfigured && g.weapons[W_MP7].armoryConfigured &&
            g.weapons[W_M4].optic == OPT_IRON && g.weapons[W_M4].suppressor && g.weapons[W_M4].grip &&
            g.weapons[W_M4].configuration.skin == 2 && g.weapons[W_M4].configuration.charm == 3 && g.armoryMelee == c.melee && g.grenadeType == c.grenade);
    }
    const bool legacyStart = armory::activateLoadout(inventory, -1);
    g.startWeapon = g_set.primary = W_M24; g.deploy();
    bool noBuilds = true;
    for (const auto& w : g.weapons) noBuilds &= !w.armoryConfigured;
    check("legacy-start sentinel honors the displayed start weapon despite a retained active legacy class",
        legacyStart && inventory.active == -1 && prog::g_prof.activeClass == 4 && prog::g_prof.cls[4].used && inventory.loadouts.size() == 5 &&
        g.curWeapon == W_M24 && noBuilds && !g.prt.spawnApplied && g.weapons[W_M24].mag == WEAPONS[W_M24].magSize && g.weapons[W_M24].reserve == WEAPONS[W_M24].startReserve);
    g.player.health = 0; g.state = ST_DEAD; g.respawnPlayer();
    check("actual respawn also honors legacy-start without resurrecting the retained class",
        g.state == ST_PLAY && g.curWeapon == W_M24 && !g.weapons[W_M4].armoryConfigured && !g.prt.spawnApplied);

    g_set = settings; g_upgLocal = upgrades; prog::g_prof = profile;
    prog::g_profReadOnly = readOnly; prog::g_profDirty = dirty;
    logLine("[armory-game-test] ---- %d pass, %d fail ----", passed, failed);
    return failed;
}
