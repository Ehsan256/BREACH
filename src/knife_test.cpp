// Headless checks for the throwing knives:  Breach.exe --knife-test --mute      (results in mw4.log, exit code = failures)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#define private public
#include "game.h"
#undef private
#include "throwing_knife.h"
#include "knife_rules_check.h"

int runKnifeTests(Game&) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { logLine("[knifetest] %s %s", ok ? "PASS" : "FAIL", name); if (!ok) failures++; };

    // ---- pure rules (shared with tools/knife_logic_test.cpp) ----------------------------------------------------
    failures += knifeRuleChecks([&](bool ok, const char* name) { check(ok, name); });

    // ---- game flow ---------------------------------------------------------------------------------------------
    const auto profile = prog::g_prof; const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    const Settings settings = g_set;
    prog::g_profReadOnly = true; prog::g_prof.inventory.active = -1;
    auto fixture = std::make_unique<Game>(); Game& g = *fixture;
    const int key = g_set.key[ACT_THROWKNIFE];
    auto fresh = [&]() {
        g.pvpStop(); g.net.leave(); g.resetGame(); g.enemies.clear(); g.colliders.clear(); g.ramps.clear(); g.trav.clear();
        g.activePowerups.clear(); g.pickups.clear(); g.eProjs.clear(); g.pendingSpawns.clear(); g.bounds = {-80, 80, -80, 80}; g.buildCollisionGrid();
        g.state = ST_PLAY; g.gameMode = MODE_PRACTICE; g.demo = false; g.mute = true; g.curWeapon = W_M4;
        g.player.pos = {0, 0, 0}; g.player.yaw = g.player.pitch = 0; g.player.onGround = true; g.player.health = 100; g.player.stamina = 1;
        g.player.rootT = g.player.mantleT = 0; g.meleeTimer = g.throwTimer = 0;
        g.weapons[W_M4] = WeaponState(); g.weapons[W_M4].mag = WEAPONS[W_M4].magSize; g.weapons[W_M4].reserve = WEAPONS[W_M4].startReserve;
        g.upg.open = false; g.wpnMenuOpen = false; g.showScores = false;
        g.clearGameplayInput(); g.knifeRefill(); g.knifeList.clear();
    };
    auto hold = [&](bool down, bool edge) { g.keys[key] = down; g.pressed[key] = edge; };
    auto throwOne = [&]() {                                       // press, hold a moment, release, play out the animation
        hold(true, true); g.updateKnifeInput(1.0f / 60); hold(true, false);
        for (int i = 0; i < 6; i++) g.updateKnifeInput(1.0f / 60);
        hold(false, false);
        for (int i = 0; i < 90 && (g.knifeAiming || g.knifeThrowT > 0); i++) g.updateKnifeInput(1.0f / 60);
    };
    auto fly = [&](float seconds) { for (float t = 0; t < seconds; t += 1.0f / 60) g.updateKnives(1.0f / 60); };

    fresh();
    check(g.knives == KNIFE_START_COUNT && g.knives == 3, "every run starts with three throwing knives");
    check(g.knivesAvailable(), "knives are available in a plain run");

    hold(true, true); g.updateKnifeInput(1.0f / 60);
    check(g.knifeAiming && g.knives == 3, "pressing the key raises the blade (nothing thrown yet)");
    check(g.knifeBusy(), "the raised blade owns the hands");
    hold(true, false);
    for (int i = 0; i < 12; i++) g.updateKnifeInput(1.0f / 60);
    check(g.vm.knifeUp > 0.9f, "the viewmodel brings the knife fully up while the key is held");
    hold(false, false); g.updateKnifeInput(1.0f / 60);
    check(!g.knifeAiming && g.knifeThrowT > 0 && g.throwTimer > 0 && g.knifeList.empty(), "releasing starts the throw animation; the blade has not left yet");
    for (int i = 0; i < 90 && g.knifeThrowT > 0; i++) g.updateKnifeInput(1.0f / 60);
    check(g.knives == 2 && g.knifeList.size() == 1 && g.knifeList[0].state == KS_FLYING, "the blade leaves the hand mid-animation and costs one knife");

    // ---- one-shot kill
    fresh();
    { Enemy e; e.pos = {0, 0, -12}; e.passive = true; e.health = e.maxHealth = 100; e.scale = 1; g.enemies.push_back(e); }
    throwOne(); fly(1.0f);
    check(!g.enemies[0].alive || g.enemies[0].health <= 0, "a direct hit kills a standard enemy outright");
    check(g.knifeList.empty() && g.knives == 2, "a blade that hits a body is spent");

    fresh();
    { Enemy e; e.pos = {0, 0, -30}; e.passive = true; e.health = e.maxHealth = 1000; e.scale = 1; g.enemies.push_back(e); }
    throwOne(); fly(1.5f);
    check(!g.enemies[0].alive || g.enemies[0].health <= 0, "even a 1000 hp non-boss target dies to one blade at 30 m");

    fresh();
    { Enemy e; e.pos = {6, 0, -12}; e.passive = true; e.health = e.maxHealth = 100; e.scale = 1; g.enemies.push_back(e); }
    throwOne(); fly(1.5f);
    check(g.enemies[0].alive && g.enemies[0].health == 100, "a miss 6 m to the side does no damage");

    // ---- wall: sticks, can be recovered
    fresh();
    g.colliders.push_back({{-10, 0, -22}, {10, 6, -21}, MAT_CONCRETE}); g.buildCollisionGrid();
    throwOne(); fly(1.2f);
    check(g.knifeList.size() == 1 && g.knifeList[0].state == KS_STUCK && g.knifeList[0].pickable, "a blade that hits a wall sticks into it and waits to be recovered");
    check(g.knives == 2, "the thrown blade is still out of the inventory");
    g.player.pos = {0, 0, -20.2f};
    fly(0.1f);
    check(g.knives == 3 && g.knifeList.empty(), "walking up to it recovers the blade");
    g.knives = 3; g.player.pos = {0, 0, -20.2f};
    g.knifeList.push_back(ThrowKnife()); g.knifeList.back().state = KS_DROPPED; g.knifeList.back().pickable = true; g.knifeList.back().pos = {0, 0.02f, -20.4f}; g.knifeList.back().wait = 5;
    fly(0.1f);
    check(g.knives == 3 && g.knifeList.size() == 1, "a full quiver does not pick up more than three");

    // ---- floor + empty
    fresh();
    g.player.pitch = -0.6f;
    throwOne(); fly(1.5f);
    check(g.knifeList.size() == 1 && g.knifeList[0].state == KS_DROPPED, "a blade thrown at the ground lies on the floor");
    fresh(); g.knives = 0;
    hold(true, true); g.updateKnifeInput(1.0f / 60);
    check(!g.knifeAiming, "with no knives the key does not raise a blade");
    fresh(); g.knives = 1;
    throwOne(); fly(0.1f);
    check(g.knives == 0, "the last blade can be thrown");

    // ---- modes that must not offer it
    fresh();
    g.pvpm.active = true; g.pvpm.mode = PVP_EVOLUTION;
    check(!g.knivesAvailable(), "Evolution (fixed weapon ladder) has no throwing knives");
    g.pvpm.mode = PVP_KNIVES;
    check(g.knifeModeOn() && g.grenadeCount(GT_FRAG) == 0 && g.knivesAvailable(), "the knife duel has blades and no grenades");
    g.pvpm.active = false;

    // ---- the duel's rules
    check(std::string(PVP_MODE_NAMES[PVP_KNIVES]) == "THROWING KNIVES" && pvpIndividualMode(PVP_KNIVES), "the duel is a named free-for-all mode");
    {
        PvpRules r; r.modeMask = 1u << PVP_KNIVES;
        for (int i = 0; i < 4; i++) { PvpSpawn s; s.pos = Vec3((float)i * 8, 0, 0); r.ffa.push_back(s); }
        pvpRegisterRules(99991, r);
        const PvpRules* reg = pvpRulesForMap(99991);
        check(reg && reg->supports(PVP_KNIVES), "every registered map offers the knife duel");
        PvpMatch m; const bool started = m.start(*reg, PVP_KNIVES); check(started, "the match starts in knife mode");
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 0, "B");
        const auto kr = m.kill(1, 2, false, KNIFE_WEAPON);
        check(kr.valid && kr.credited && m.find(1)->score == 1 && m.find(2)->deaths == 1, "a thrown-knife kill scores one point for the thrower");
        for (int i = 0; i < reg->scoreLimit[PVP_KNIVES]; i++) { m.find(2)->alive = true; m.find(2)->protectUntil = 0; m.kill(1, 2, false, KNIFE_WEAPON); }
        m.checkEnd();
        check(m.over && m.winnerPlayer == 1, "the first player to the kill limit wins");
        pvpClearRules(99991);
    }

    // ---- inventory refill on respawn keeps knives the player threw that are still in flight for others
    fresh();
    g.knives = 0; ThrowKnife mirror; mirror.mirror = true; g.knifeList.push_back(mirror); ThrowKnife mine; g.knifeList.push_back(mine);
    g.knifeRefill();
    check(g.knives == 3 && g.knifeList.size() == 1 && g.knifeList[0].mirror, "respawn refills the quiver and drops only the player's own blades");

    g_set = settings; prog::g_prof = profile; prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly;
    logLine("[knifetest] %s (%d failure%s)", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures;
}
