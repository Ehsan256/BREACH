// Headless dropkick checks: Breach.exe --alltests --suites dropkick --mute
// Pure rules first (dropkick.h), then the real Game flow offline: trigger,
// stamina bill, cone hit, launch, once-per-air, landing recovery, host gate.
#include <cmath>
#include <memory>
#define private public
#include "game.h"
#undef private
#include "dropkick.h"

int runDropkickTests(Game&) {
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? passed : failed)++;
        logLine("[dropkick] %s %s", ok ? "PASS" : "FAIL", name);
    };
    using namespace dropkick;
    auto near = [](float a, float b) { return std::fabs(a - b) < 0.001f; };

    // ---- pure trigger gates ----
    Facts f; f.airborne = true; f.forwardSpeed = 7.0f; f.stamina = 1.0f;
    check("sprint-jump with a full tank can dropkick", canTrigger(f));
    Facts g = f; g.airborne = false;
    check("standing/walking kick is rejected", !canTrigger(g));
    g = f; g.forwardSpeed = 5.3f;   // walk speed
    check("slow jump at walk speed is rejected", !canTrigger(g));
    g = f; g.forwardSpeed = -7.0f;
    check("backward momentum is rejected", !canTrigger(g));
    g = f; g.stamina = STAMINA_MIN - 0.01f;
    check("under half a tank is rejected", !canTrigger(g));
    g = f; g.usedThisAir = true;
    check("second kick in one airborne period is rejected", !canTrigger(g));
    g = f; g.cooldownT = 0.5f;
    check("cooldown floor blocks the kick", !canTrigger(g));
    g = f; g.recoveryT = 0.5f;
    check("landing recovery blocks the kick", !canTrigger(g));
    g = f; g.exhausted = true; g.stamina = 0.55f;
    check("exhausted player needs 60 percent, not 50", !canTrigger(g));
    g.stamina = EXHAUST_CLEAR;
    check("exhausted player at 60 percent can kick", canTrigger(g));

    // ---- stamina bill ----
    bool exh = false;
    check("kick costs 45 percent of the pool", near(payStamina(1.0f, exh), 0.55f) && !exh);
    check("kick from half a tank leaves 5 percent and exhausts",
          near(payStamina(0.50f, exh), 0.05f) && exh);
    check("exhaustion clears only at 60 percent",
          clearExhaustion(0.59f, true) && !clearExhaustion(0.60f, true));
    check("two kicks need a full regen cycle between them",
          STAMINA_COST * 2 > 1.0f - STAMINA_MIN);

    // ---- damage / knockback numbers ----
    check("PvP damage is moderate, under the 55 knife/bash", PVP_DAMAGE == 35.0f && PVP_DAMAGE < 55.0f);
    check("AI damage beats a knife hit", AI_DAMAGE == 90.0f && AI_DAMAGE > 55.0f);
    Vec3 kb = knockback(Vec3(0, 0, -1));
    check("knockback launches forward and up", near(kb.x, 0) && near(kb.y, KNOCK_UP) && near(kb.z, -KNOCK_FORWARD));
    Vec3 kb2 = knockback(Vec3(3, 0, 4), AI_KNOCK_SCALE);
    check("knockback normalizes facing and scales for AI",
          near(std::sqrt(kb2.x * kb2.x + kb2.z * kb2.z), KNOCK_FORWARD * AI_KNOCK_SCALE) &&
          near(kb2.y, KNOCK_UP * AI_KNOCK_SCALE));
    check("flat-ground landing from the launch stays under fall-damage speed",
          KNOCK_UP < 13.0f);   // FALL_SAFE_SPEED, collision.h

    // ---- third-person pose: both feet forward ----
    {
        BodyInput in; in.pos = Vec3(0, 1, 0); in.flags = WP_DROPKICK | WP_MELEE; in.actionU = 500;
        BodyAnim b = bodySettled(in, nullptr);
        BodyPose p = bodySample(b, in, 1.0f);
        check("observer pose drives both feet forward",
              p.foot[0].pos.z < -0.45f && p.foot[1].pos.z < -0.45f && p.pelvisY < 0.75f);
    }

    // ---- challenge ----
    {
        ChallengeDef c; c.kind = CH_DROPKICK_KILLS; c.target = 3;
        check("challenge text explains the input",
              challengeText(c).find("DROPKICK") != std::string::npos);
        bool progressed = false;
        for (int day = 0; day < 90 && !progressed; day++) {
            ChallengeDef d[3]; dailyChallenges(day, d);
            for (int i = 0; i < 3; i++) if (d[i].kind == CH_DROPKICK_KILLS) {
                Profile p; award(p, XPE_KILL, WEAPON, 1, day);
                progressed = p.dprog[i] == 1;
            }
        }
        check("dropkick kills progress the dropkick challenge", progressed);
    }

    // ---- Game flow, offline ----
    const auto settings = g_set; const auto profile = prog::g_prof;
    const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    prog::g_profReadOnly = true; prog::g_prof.inventory.active = -1;
    auto fixture = std::make_unique<Game>(); Game& gm = *fixture;
    auto fresh = [&]() {
        gm.pvpStop(); gm.net.leave(); gm.resetGame();
        gm.enemies.clear(); gm.colliders.clear(); gm.ramps.clear(); gm.trav.clear();
        gm.ballisticWorld.clear(); gm.buildCollisionGrid();
        gm.state = ST_PLAY; gm.gameMode = MODE_PRACTICE; gm.demo = false; gm.mute = true;
        gm.curWeapon = gm.lastWeapon = W_M4; gm.hostilesEnabled = false;
        gm.player.pos = {0, 0.5f, 0}; gm.player.vel = {0, 2.0f, -7.0f};
        gm.player.yaw = gm.player.pitch = 0; gm.player.onGround = false;
        gm.player.health = 100; gm.player.stamina = 1; gm.player.crouched = false;
        gm.meleeTimer = gm.throwTimer = 0; gm.clearGameplayInput();
    };
    auto addEnemy = [&](Vec3 at, float hp) {
        Enemy e; e.pos = at; e.health = e.maxHealth = hp; e.scale = 1; e.zombie = true;
        gm.enemies.push_back(e);
    };

    fresh(); addEnemy({0, 0, -2.2f}, 500);
    check("airborne sprint momentum is dropkick-ready", gm.dropkickReady());
    gm.melee();
    check("melee binding starts the dropkick, not the knife",
          gm.meleeStage == 4 && gm.dropkickActive());
    check("stamina is paid on trigger", near(gm.player.stamina, 0.55f));
    for (int i = 0; i < 30 && gm.meleeTimer > 0; i++) gm.updateWeapons(1.0f / 60);
    check("cone hit deals AI damage", gm.enemies[0].health < 500 - AI_DAMAGE + 1 && gm.enemies[0].alive);
    check("victim is launched forward and up",
          gm.enemies[0].launch.active && gm.enemies[0].flyVel.z < -8.0f && gm.enemies[0].flyVel.y > 4.0f);
    check("kicker momentum is spent on connect", std::fabs(gm.player.vel.z) < 3.0f);

    // Once per airborne period: still in the air, next melee is a knife.
    gm.player.stamina = 1; gm.dropkickCdT = 0;
    gm.melee();
    check("no second dropkick in the same jump", gm.meleeStage != 4);
    gm.meleeTimer = 0;

    // Landing recovery.
    gm.player.onGround = true; gm.dropkickWasAir = true;
    gm.dropkickTick(1.0f / 60);
    check("landing after a kick starts recovery", gm.dropkickRecoveryT > 0.7f);
    gm.melee();
    check("no melee during landing recovery", gm.meleeTimer == 0);
    for (int i = 0; i < 60; i++) gm.dropkickTick(1.0f / 60);
    check("recovery ends after about 0.75 s", gm.dropkickRecoveryT == 0);

    // Whiff still costs, and a tired player cannot kick.
    fresh();
    gm.melee();
    for (int i = 0; i < 30 && gm.meleeTimer > 0; i++) gm.updateWeapons(1.0f / 60);
    check("whiffed kick still pays full stamina", near(gm.player.stamina, 0.55f));
    fresh(); gm.player.stamina = 0.49f;
    check("tired player is not dropkick-ready", !gm.dropkickReady());
    gm.melee();
    check("tired player gets the ordinary knife instead", gm.meleeStage == 3);
    fresh(); gm.player.onGround = true; gm.player.vel = {0, 0, -7.0f};
    check("grounded sprint is not dropkick-ready", !gm.dropkickReady());
    fresh(); gm.player.vel = {0, 2.0f, 7.0f};
    check("backward jump is not dropkick-ready", !gm.dropkickReady());
    fresh(); gm.player.stamina = 0.55f; gm.melee();
    check("kick from 55 percent exhausts the player",
          gm.meleeStage == 4 && gm.dropkickExhausted && near(gm.player.stamina, 0.10f));

    // Behind / out of cone is not hit.
    fresh(); addEnemy({0, 0, 2.2f}, 500);
    gm.melee();
    for (int i = 0; i < 30 && gm.meleeTimer > 0; i++) gm.updateWeapons(1.0f / 60);
    check("enemy behind the kicker is untouched", gm.enemies[0].health == 500);

    // ---- host gate ----
    fresh();
    NetPlayer peer; peer.id = 2; peer.alive = true; peer.yaw = 0;
    peer.presentation.flags = WP_DROPKICK | WP_MELEE;
    peer.hasLoco = true; peer.loco.grounded = false; peer.loco.vel = {0, 1, -7};
    gm.net.m_players.push_back(peer);
    gm.gameTime = 100;
    check("host accepts an airborne kick pose with momentum", gm.dropkickHostGate(2));
    check("host cooldown floor rejects an immediate repeat", !gm.dropkickHostGate(2));
    gm.gameTime += COOLDOWN;
    gm.net.m_players.back().loco.grounded = true;
    check("host rejects a grounded kick report", !gm.dropkickHostGate(2));
    gm.net.m_players.back().loco.grounded = false;
    gm.net.m_players.back().loco.vel = {0, 1, -5.3f};
    check("host rejects a walk-speed kick report", !gm.dropkickHostGate(2));
    gm.net.m_players.back().loco.vel = {0, 1, -7};
    gm.net.m_players.back().presentation.flags = WP_MELEE;
    check("host rejects a report with no kick pose", !gm.dropkickHostGate(2));

    gm.pvpStop(); gm.net.leave();
    g_set = settings; prog::g_prof = profile;
    prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly;
    logLine("[dropkick] %d passed, %d failed", passed, failed);
    return failed;
}
