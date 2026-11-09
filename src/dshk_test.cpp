// Headless checks for the DShK 38 emplacement gadget:  Breach.exe --dshk-test --mute
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#define private public
#include "game.h"
#undef private
#include "dshk.h"

int runDshkTests(Game&) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { logLine("[dshktest] %s %s", ok ? "PASS" : "FAIL", name); if (!ok) failures++; };
    const auto profile = prog::g_prof; const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    const Settings settings = g_set; const UpgLevels levels = g_upgLocal;
    prog::g_profReadOnly = true; prog::g_prof.activeClass = -1; g_upgLocal = UpgLevels();
    auto fixture = std::make_unique<Game>(); Game& g = *fixture;
    auto fresh = [&]() {
        g.pvpStop(); g.net.leave(); g.resetGame(); g.enemies.clear(); g.colliders.clear(); g.ramps.clear(); g.trav.clear();
        g.activePowerups.clear(); g.pickups.clear(); g.eProjs.clear(); g.pendingSpawns.clear(); g.bounds = {-60, 60, -60, 60}; g.buildCollisionGrid();
        g.state = ST_PLAY; g.gameMode = MODE_PRACTICE; g.demo = false; g.mute = true; g.curWeapon = 0;
        g.player.pos = {0, 0, 0}; g.player.yaw = g.player.pitch = 0; g.player.onGround = true; g.player.health = 100; g.player.stamina = 1;
        g.player.rootT = g.player.mantleT = 0; g.player.recoilPitch = g.player.recoilYaw = 0; g.meleeTimer = g.throwTimer = 0;
        g.weapons[0] = WeaponState(); g.weapons[0].mag = WEAPONS[0].magSize; g.weapons[0].reserve = WEAPONS[0].startReserve;
        g.upg.open = false; g.wpnMenuOpen = false; g.showScores = false; g.grenadeType = GT_DSHK;
        g.clearGameplayInput();
    };
    auto target = [&](Vec3 at) { Enemy e; e.pos = at; e.passive = true; e.health = e.maxHealth = 1.0e6f; e.scale = 1; g.enemies.push_back(e); };
    auto inGadgets = [&]() { bool f = false; for (int i = 0; i < g.gadgetPoolSize(); i++) f |= g.gadgetPoolSlot(i) == GT_DSHK; return f; };

    fresh();
    check(inGadgets(), "the DSHK 38 is in the gadget inventory");
    { int pool = -1; for (int i = 0; i < g.gadgetPoolSize(); i++) if (g.gadgetPoolSlot(i) == GT_DSHK) pool = i;
      const int saved = g.gadgetKit[0]; g.gadgetKit[0] = pool;
      check(pool >= 0 && g.gadgetSlot(0) == GT_DSHK, "the DSHK 38 can be picked into the three-gadget kit"); g.gadgetKit[0] = saved; }
    check(g.grenadeCount(GT_DSHK) == dshk::CHARGES, "a fresh run carries the full set of deployments");
    check(std::string(grenadeName(GT_DSHK)) == "DSHK 38", "the gadget is named DSHK 38");

    // ---- deploy
    fresh();
    g.throwGrenade();
    check(g.dshk.on && std::fabs(g.dshk.t - dshk::SECONDS) < 0.01f, "using the gadget mounts the gun for thirty seconds");
    check(g.grenadeCount(GT_DSHK) == dshk::CHARGES - 1, "a deployment spends one charge");
    check(std::fabs(g.dshk.pos.z + dshk::STANDOFF) < 0.05f && std::fabs(g.dshk.pos.x) < 0.01f, "the gun is dropped in front of the operator");

    // ---- pinned behind it
    g.keys[g_set.key[ACT_FORWARD]] = true; g.keys[g_set.key[ACT_SPRINT]] = true;
    for (int i = 0; i < 30; i++) g.updatePlayer(1.f / 60.f);
    check(std::fabs(g.player.pos.x) < 0.001f && std::fabs(g.player.pos.z) < 0.001f, "the operator cannot walk away from the gun");
    g.clearGameplayInput();
    g.player.yaw = 3.0f; g.player.pitch = 1.4f; g.updatePlayer(1.f / 60.f);
    check(std::fabs(std::remainder(g.player.yaw - g.dshk.yaw, 2 * PI)) <= dshk::ARC_YAW + 0.001f && g.player.pitch <= dshk::PITCH_MAX + 0.001f, "traverse and elevation are limited");
    g.player.yaw = 0; g.player.pitch = 0;

    // ---- firing: infinite rounds, high damage, low cadence, heavy kick
    target({0, 0, -12});
    const int mag = g.weapons[0].mag, shotsBefore = g.hfx.stats.shotsFired;
    g.updateWeapons(0.35f);                      // deployment locks the trigger briefly
    check(g.hfx.stats.shotsFired == shotsBefore, "the trigger is locked for a moment after deploying");
    g.mouseDown[0] = true; g.mousePressed[0] = true;
    g.updateWeapons(0.01f);
    const float dealt = 1.0e6f - g.enemies[0].health;
    check(dealt >= 100.0f, "one DShK round does heavy damage");
    check(g.weapons[0].mag == mag, "firing does not draw on the equipped weapon's magazine");
    check(g.player.recoilPitch >= dshk::KICK * 0.9f, "each round kicks the view hard");
    check(std::fabs(g.weapons[0].cooldown - 60.0f / dshk::RPM) < 0.02f, "cadence is the slow DShK rate");
    g.updateWeapons(0.01f);
    check(g.hfx.stats.shotsFired == shotsBefore + 1, "the trigger respects the low fire rate");

    // ---- thirty seconds of sustained fire, then it is gone
    g.enemies[0].health = g.enemies[0].maxHealth = 1.0e9f;
    int frames = 0, rounds0 = g.hfx.stats.shotsFired;
    const float window = g.dshk.t;
    for (; g.dshk.on && frames < 60 * 40; frames++) { g.mouseDown[0] = true; g.updateWeapons(1.f / 60.f); }
    const int fired = g.hfx.stats.shotsFired - rounds0;
    const float expected = window * dshk::RPM / 60.0f;
    check(!g.dshk.on && std::fabs(frames / 60.0f - window) < 0.1f, "the gun is stowed when the thirty seconds run out");
    check(std::fabs(fired - expected) <= 4.0f, "the full window is thirty seconds of continuous fire");
    check(g.weapons[0].mag == mag, "the whole burst never touched the magazine");
    check(std::fabs(g.player.recoilPitch) < 0.001f, "view kick is cleared when the gun is stowed");

    // ---- charges, early exit, death, walls
    g.mouseDown[0] = false;
    g.throwTimer = 0; g.throwGrenade();
    check(g.dshk.on && g.grenadeCount(GT_DSHK) == 0, "the second deployment spends the last charge");
    g.pressed[g_set.key[ACT_GRENADE]] = true; g.updateWeapons(0.01f); g.clearGameplayInput();
    check(!g.dshk.on, "pressing use again leaves the gun early");
    g.throwTimer = 0; g.throwGrenade();
    check(!g.dshk.on, "no charges left means no deployment");

    fresh(); g.player.health = 0; g.throwGrenade(); g.updateWeapons(0.01f);
    check(!g.dshk.on, "a dead player cannot man the gun");

    fresh(); g.throwGrenade(); g.player.health = 0; g.updateWeapons(0.01f);
    check(!g.dshk.on, "dying while mounted drops the gun");

    fresh(); g.colliders = {{{-8, 0, -1.1f}, {8, 4, -1.0f}}}; g.buildCollisionGrid(); g.throwGrenade();
    check(!g.dshk.on && g.grenadeCount(GT_DSHK) == dshk::CHARGES, "it cannot be dropped into a wall and costs nothing when refused");

    fresh(); g.player.onGround = false; g.throwGrenade();
    check(!g.dshk.on, "it cannot be deployed mid-air");

    fresh(); g.throwGrenade(); g.resetGame(); g.grenadeType = GT_DSHK;
    check(!g.dshk.on && g.grenadeCount(GT_DSHK) == dshk::CHARGES, "a new run dismounts and refills the charges");

    prog::g_prof = profile; prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly; g_set = settings; g_upgLocal = levels;
    logLine("[dshktest] %s (%d failure%s)", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures;
}
