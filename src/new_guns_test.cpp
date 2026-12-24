// "newguns": hidden guns, bursts, the charge rifle, bouncing grenades and the host's checks against clients that fire too early.
#include "game.h"
#include "armory_game.h"
#include "pvp_evolution.h"
#include "progression.h"
#include "shop.h"
#include "mapdef.h"
#include "weapon_logic.h"
#include <memory>
#include <set>

bool pvpEvolutionGunEligible(int weapon);

int runNewGunsTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](bool ok, const char* name) { logLine("[newguns] %s %s", ok ? "PASS" : "FAIL", name); ok ? passed++ : failed++; };
    struct Restore { prog::Profile profile = prog::g_prof; bool readOnly = prog::g_profReadOnly; int skin = g_set.skin;
        ~Restore() { prog::g_prof = profile; prog::g_profReadOnly = readOnly; g_set.skin = skin; } } restore;
    prog::g_profReadOnly = true;

    // ---- roster ----
    const int gone[] = {W_ARSENAL_AR_01, W_ARSENAL_AR_05, W_ARSENAL_AR_07, W_ARSENAL_AR_10, W_ARSENAL_SMG_01, W_ARSENAL_SMG_02, W_ARSENAL_SMG_04,
                        W_ARSENAL_SMG_07, W_ARSENAL_SMG_08, W_ARSENAL_SG_01, W_ARSENAL_SR_03, W_ARSENAL_LMG_04, W_ARSENAL_SP_01, W_ARSENAL_SP_03,
                        W_ARSENAL_RV_01, W_ARSENAL_RV_04, W_EXP_MANTICORE, W_EXP_HARRIER, W_EXP_SENTINEL, W_EXP_LONGHORN};
    bool hidden = true;
    for (int w : gone) {
        hidden &= isHiddenWeapon(w) && !armory::loadoutGun(w) && !armory::eligible(w, 0) && !pvpEvolutionGunEligible(w) && !shopBoxEligible(w);
        for (int row = 0; row < playableWeaponCount(); row++) hidden &= playableWeapon(row) != w;
    }
    check(hidden, "a hidden gun is missing from loadouts, menus, Evolution and random rewards");
    bool present = true;
    for (int w : {(int)W_EXP_FUSEBOX, (int)W_EXP_JACKHAMMER, (int)W_EXP_WHIRLWIND, (int)W_EXP_BLACKFIN, (int)W_VIPER9, (int)W_TRIAD, (int)W_HELION, (int)W_SKIPJACK})
        present &= !isHiddenWeapon(w) && armory::loadoutGun(w) && armory::eligible(w, 0) && pvpEvolutionGunEligible(w) && shopBoxEligible(w);
    check(present, "the four returning and four new guns are in loadouts, Evolution and random rewards");
    int eligible = 0;
    for (int w = 0; w < WEAPON_COUNT; w++) eligible += pvpEvolutionGunEligible(w);
    logLine("[newguns] %d guns in Evolution, %d playable", eligible, playableWeaponCount());
    bool forty = eligible >= 40;
    for (unsigned seed = 1; seed <= 200; seed++) {
        std::set<int> guns;
        for (int stage = 0; stage < 40; stage++) guns.insert(pvpEvolutionWeapon(stage, seed, 20));
        forty &= guns.size() == 40;
    }
    check(forty, "a default Evolution match of two rotations uses forty different guns");

    // ---- rules without a world ----
    {
        WeaponState s; s.mag = 30;
        float first = weaponShotCooldown(s, W_TRIAD, WEAPONS[W_TRIAD].rpm), second = weaponShotCooldown(s, W_TRIAD, WEAPONS[W_TRIAD].rpm), rest = weaponShotCooldown(s, W_TRIAD, WEAPONS[W_TRIAD].rpm);
        check(std::fabs(first - second) < 1e-5f && rest > second * 2 && std::fabs(rest - .16f) < 1e-4f && s.burstLeft == 0, "TRIAD fires three rounds and then rests");
        s = WeaponState(); s.mag = 5;
        bool early = false; float t = 0;
        while (t < .6f) { early |= weaponChargeStep(s, true, true, .01f); t += .01f; }
        const float held = s.charge;
        check(!early && std::fabs(held - .6f) < .011f && weaponChargeStep(s, false, true, .01f), "HELION charges while the trigger is held and fires on release");
        check(!weaponChargeStep(s, true, false, .01f) && s.charge == 0 && s.mag == 5, "a gun that is not ready drops the charge without using ammunition");
        check(std::fabs(chargeDamageMul(0) - 1.f / 3) < 1e-4f && std::fabs(chargeDamageMul(CHARGE_FULL_TIME) - 1) < 1e-4f && chargeDamageMul(9) <= 1.0001f && chargeDamageMul(.3f) < chargeDamageMul(.5f),
              "damage grows with the charge from a third to all of it");
        s.charge = 0; int steps = 0; bool fired = weaponChargeStep(s, true, true, .01f);
        while (!fired && steps++ < 60) fired = weaponChargeStep(s, false, true, .01f);
        check(fired && s.charge >= CHARGE_MIN_TIME && s.charge < CHARGE_MIN_TIME + .02f, "a quick tap still fires after the shortest charge");
        for (float share : {.2f, .5f, 1.f}) if (share > .4f) check(std::fabs(chargeDamageMul(chargeTimeForDamage(share)) - share) < .01f, "the host reads the charge time back from the damage");

        ChargeGate gate; float now = 100;
        int full = 0; for (int i = 0; i < 40; i++) { full += chargeGateAccept(gate, 1, W_HELION, 1, now); now += .10f; }      // 4 seconds of full-damage hits, ten a second
        check(full >= 4 && full <= 6, "a client that claims full charges ten times a second gets only the real rate");
        gate = ChargeGate(); now = 100; bool honest = true;
        for (int i = 0; i < 40; i++) { honest &= chargeGateAccept(gate, 1, W_HELION, 1, now); now += CHARGE_FULL_TIME + 60 / WEAPONS[W_HELION].rpm; }
        check(honest, "an honest client never loses a full charge");
        gate = ChargeGate(); now = 100; honest = true;
        for (int i = 0; i < 40; i++) { honest &= chargeGateAccept(gate, 1, W_HELION, chargeDamageMul(CHARGE_MIN_TIME), now); now += CHARGE_MIN_TIME + 60 / WEAPONS[W_HELION].rpm; }
        check(honest, "an honest client never loses a quick shot");
        gate = ChargeGate(); int burst = 0; for (int i = 0; i < 100; i++) burst += burstGateAccept(gate, 1, W_TRIAD, 50 + i * .01f);
        check(burst >= 10 && burst <= 17, "a client cannot skip the rest between bursts against wave enemies");
        PvpEvolutionRun run; int hits = 0; for (int i = 0; i < 100; i++) hits += pvpEvolutionAcceptBurst(run, 1, 50 + i * .01f, W_TRIAD);
        check(hits >= 9 && hits <= 14, "a client cannot skip the rest between bursts against players");
    }

    // ---- the real weapon loop ----
    auto game = std::make_unique<Game>(); auto& g = *game;
    const auto* map = mapDefByKey("foundry");
    if (!map) { check(false, "test arena exists"); return failed; }
    g.mute = true; g.mapIndex = map->id; g.gameMode = MODE_PRACTICE; g.hostilesEnabled = false; g.resetGame(); g.state = ST_PLAY;
    g.colliders.clear(); g.ramps.clear(); g.buildCollisionGrid(); g.enemies.clear();
    auto arm = [&](int w) {
        g.clearGameplayInput(); g.curWeapon = w; g.weapons[w] = WeaponState(); g.weapons[w].mag = WEAPONS[w].magSize; g.weapons[w].reserve = WEAPONS[w].maxReserve;
        g.player.pos = {0, 0, 0}; g.player.vel = {}; g.player.pitch = 0; g.player.yaw = 0; g.player.sprinting = false; g.player.health = 100; g.state = ST_PLAY;
        g.meleeTimer = g.throwTimer = g.sprintOutT = g.fireBufT = 0; g.cooking = false; g.grenadesList.clear();
    };
    auto run = [&](float seconds, bool trigger) {
        g.mousePressed[0] = trigger && !g.mouseDown[0]; g.mouseDown[0] = trigger;
        for (float t = 0; t < seconds - .001f; t += 1.f / 60) { g.gameTime += 1.f / 60; g.updateWeapons(1.f / 60); g.mousePressed[0] = false; }
    };
    auto shots = [&] { return g.hfx.stats.shotsFired; };

    arm(W_TRIAD); int before = shots(); run(1.f / 60, true); run(.5f, false);
    check(shots() - before == 3 && g.weapons[W_TRIAD].mag == WEAPONS[W_TRIAD].magSize - 3, "one TRIAD tap fires exactly three rounds");
    arm(W_HELION); before = shots(); run(.5f, true);
    const bool waiting = shots() == before && g.weapons[W_HELION].charge > .4f;
    run(.05f, false);
    check(waiting && shots() - before == 1 && g.weapons[W_HELION].mag == WEAPONS[W_HELION].magSize - 1 && g.weapons[W_HELION].charge == 0, "holding charges, releasing fires one round");
    const float partial = g.chargeFired; arm(W_HELION); run(1.2f, true); run(.05f, false);
    check(partial > .4f && partial < .6f && std::fabs(g.chargeFired - CHARGE_FULL_TIME) < .02f, "the charge stops at full and is remembered for the damage");

    bool kept = true;
    auto cancelled = [&](const char* how, const std::function<void()>& act) {
        arm(W_HELION); before = shots(); run(.4f, true); act(); run(.10f, true);
        const bool dropped = g.weapons[W_HELION].charge < .2f && shots() == before && g.weapons[W_HELION].mag + g.weapons[W_HELION].reserve >= WEAPONS[W_HELION].magSize + WEAPONS[W_HELION].maxReserve - 1;
        if (!dropped) logLine("[newguns] %s left charge %.2f, %d shots", how, g.weapons[W_HELION].charge, shots() - before);
        kept &= dropped;
    };
    cancelled("switching", [&] { g.switchWeapon(W_M4); });
    cancelled("reloading", [&] { g.weapons[W_HELION].mag--; g.startReload(); });
    cancelled("melee", [&] { g.meleeTimer = .5f; });
    arm(W_HELION); before = shots(); run(.4f, true); g.player.sprinting = true; g.updateWeapons(1.f / 60);
    kept &= g.weapons[W_HELION].charge == 0 && shots() == before; g.player.sprinting = false;
    arm(W_HELION); run(.4f, true); g.killPlayer(); kept &= g.weapons[W_HELION].charge == 0 && g.weapons[W_HELION].mag == WEAPONS[W_HELION].magSize;
    check(kept, "switching, reloading, melee, sprinting and dying drop the charge and keep the round");

    // ---- SKIPJACK: a wall in front, the round comes back and explodes on its fuse ----
    g.state = ST_PLAY; arm(W_SKIPJACK);
    g.colliders.push_back({{-10, 0, -8}, {10, 6, -7}}); g.buildCollisionGrid();
    run(1.f / 60, true); g.mouseDown[0] = false;
    const bool launched = g.grenadesList.size() == 1 && g.grenadesList[0].impact && g.weapons[W_SKIPJACK].mag == WEAPONS[W_SKIPJACK].magSize - 1;
    check(launched, "SKIPJACK launches one round");
    if (launched) {
        const float fuse = g.grenadesList[0].fuse; float lived = 0, furthest = 0; bool back = false;
        while (!g.grenadesList.empty() && g.grenadesList[0].alive && lived < 4) {
            furthest = std::min(furthest, g.grenadesList[0].pos.z); back |= g.grenadesList[0].vel.z > .5f;
            g.gameTime += 1.f / 60; g.updateGrenades(1.f / 60); lived += 1.f / 60;
        }
        logLine("[newguns] fuse %.2f, lived %.2f s, furthest z %.2f, came back %d", fuse, lived, furthest, back);
        check(back && furthest > -7.01f && lived > fuse - .1f && lived < fuse + .1f, "the round bounces off a wall and explodes when its fuse ends");
    }
    arm(W_SKIPJACK); Enemy target; target.pos = {0, 0, -5}; target.alive = true; target.health = 100; g.enemies.push_back(target);
    run(1.f / 60, true); g.mouseDown[0] = false; float direct = 0;
    while (!g.grenadesList.empty() && g.grenadesList[0].alive && direct < 4) { g.updateGrenades(1.f / 60); direct += 1.f / 60; }
    check(direct < .5f, "a direct hit on an enemy explodes at once");
    logLine("[newguns] end: %d passed, %d failed", passed, failed);
    return failed;
}
