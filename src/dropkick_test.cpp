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
    auto nearEq = [](float a, float b) { return std::fabs(a - b) < 0.001f; };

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
    check("kick costs 45 percent of the pool", nearEq(payStamina(1.0f, exh), 0.55f) && !exh);
    check("kick from half a tank leaves 5 percent and exhausts",
          nearEq(payStamina(0.50f, exh), 0.05f) && exh);
    check("exhaustion clears only at 60 percent",
          clearExhaustion(0.59f, true) && !clearExhaustion(0.60f, true));
    check("two kicks need a full regen cycle between them",
          STAMINA_COST * 2 > 1.0f - STAMINA_MIN);

    // ---- damage / knockback numbers ----
    check("PvP damage is moderate, under the 55 knife/bash", PVP_DAMAGE == 35.0f && PVP_DAMAGE < 55.0f);
    check("AI damage beats a knife hit", AI_DAMAGE == 90.0f && AI_DAMAGE > 55.0f);
    Vec3 kb = knockback(Vec3(0, 0, -1));
    check("knockback launches forward and up", nearEq(kb.x, 0) && nearEq(kb.y, KNOCK_UP) && nearEq(kb.z, -KNOCK_FORWARD));
    Vec3 kb2 = knockback(Vec3(3, 0, 4), AI_KNOCK_SCALE);
    check("knockback normalizes facing and scales for AI",
          nearEq(std::sqrt(kb2.x * kb2.x + kb2.z * kb2.z), KNOCK_FORWARD * AI_KNOCK_SCALE) &&
          nearEq(kb2.y, KNOCK_UP * AI_KNOCK_SCALE));
    check("flat-ground landing from the launch stays under fall-damage speed",
          KNOCK_UP < 13.0f);   // FALL_SAFE_SPEED, collision.h
    // Feel retune: the launch must read as a throw, not a shove, and the
    // touchdown must clear the rpg_game.cpp ground-bounce threshold (8.5).
    check("victim launch is a real throw with a bounce",
          KNOCK_FORWARD >= 15.0f && KNOCK_UP > 8.5f &&
          KNOCK_FORWARD * (2 * KNOCK_UP / 20.0f) > 15.0f);   // >15 m to first touchdown at g=20
    check("host setting scales the launch (OFF 0 / NORMAL 1 / HEAVY harder)",
          knockScale(SETTING_OFF) == 0 && knockScale(SETTING_NORMAL) == 1.0f &&
          knockScale(SETTING_HEAVY) > 1.1f &&
          KNOCK_UP * knockScale(SETTING_HEAVY) < 13.0f);   // HEAVY touchdown still fall-safe

    // ---- host setting: OFF / NORMAL / HEAVY ----
    check("setting damage is 0 / 35 / 55", pvpDamage(SETTING_OFF) == 0 && pvpDamage(SETTING_NORMAL) == 35.0f &&
          pvpDamage(SETTING_HEAVY) == 55.0f && HEAVY_DAMAGE == 55.0f);
    check("setting clamps out-of-range values", clampSetting(-3) == SETTING_OFF && clampSetting(9) == SETTING_HEAVY &&
          !settingEnabled(SETTING_OFF) && settingEnabled(SETTING_HEAVY));
    { Facts s = f; s.setting = SETTING_OFF;
      check("OFF setting never triggers", !canTrigger(s));
      s.setting = SETTING_HEAVY;
      check("HEAVY setting triggers like NORMAL", canTrigger(s)); }

    // ---- knockdown state machine ----
    {
        KnockState k;
        check("knockdown arms once", k.arm() && k.pending() && !k.arm());
        check("no knockdown while still flying", !k.tick(0.5f, false, true) && k.pending() && !k.down());
        check("knockdown starts on touchdown", k.tick(0.01f, true, true) && k.down());
        check("pose sprawls then holds", k.pose() >= 0 && [&]{ k.tick(0.2f, true, true); return k.pose() > 0.95f; }());
        check("cannot re-arm while down", !k.arm());
        for (int i = 0; i < 200 && k.down(); i++) k.tick(1.0f / 60, true, true);
        check("down about one second, then immune", !k.down() && k.immune() && !k.arm());
        for (int i = 0; i < 60; i++) k.tick(1.0f / 60, true, true);
        check("still immune one second after get-up", k.immune() && !k.arm());
        for (int i = 0; i < 70; i++) k.tick(1.0f / 60, true, true);
        check("immunity ends after two seconds", !k.immune() && k.arm());
        check("death cancels a pending knockdown", !k.tick(0.01f, true, false) && !k.down() && !k.pending());
        KnockState low; low.arm();
        check("low launch knocks down immediately", low.tick(0.001f, true, true) && low.down());
        KnockState ledge; ledge.arm();
        for (int i = 0; i < 300; i++) ledge.tick(1.0f / 60, false, true);
        check("very long fall outlives the pending window", !ledge.pending() && !ledge.down());
        KnockState getup; getup.arm(); getup.tick(0.01f, true, true);
        for (int i = 0; i < 48; i++) getup.tick(1.0f / 60, true, true);   // 0.8 s: inside the get-up
        check("get-up pose is partway up", getup.down() && getup.pose() > 0.05f && getup.pose() < 0.95f);
    }

    // ---- third-person pose: both feet forward, held at the contact frame ----
    {
        BodyInput in; in.pos = Vec3(0, 1, 0); in.flags = WP_DROPKICK | WP_MELEE; in.actionU = 500;
        BodyAnim b = bodySettled(in, nullptr);
        BodyPose p = bodySample(b, in, 1.0f);
        check("observer pose drives both feet forward",
              p.foot[0].pos.z < -0.60f && p.foot[1].pos.z < -0.60f && p.pelvisY < 0.65f && p.torsoPitch > 0.4f);
        in.actionU = 600;   // hold window after the 0.18 s contact peak
        BodyPose held = bodySample(b, in, 1.0f);
        check("kick pose holds briefly after contact",
              held.foot[0].pos.z < -0.60f && held.foot[1].pos.z < -0.60f);
        in.actionU = 1000;
        BodyPose done = bodySample(b, in, 1.0f);
        check("kick pose recovers by the end", done.foot[0].pos.z > held.foot[0].pos.z + 0.3f);
    }
    // ---- third-person knockdown pose: flat on the ground ----
    {
        BodyInput in; in.pos = Vec3(0, 0, 0); in.flags = WP_KNOCKDOWN; in.actionU = 1000;
        BodyAnim b = bodySettled(in, nullptr);
        BodyPose p = bodySample(b, in, 1.0f);
        check("knockdown pose is fallen and horizontal",
              p.pelvisY < 0.35f && p.torsoPitch > 1.0f && p.foot[0].pos.y < 0.25f && p.foot[1].pos.y < 0.25f);
        in.actionU = 0;
        BodyPose up = bodySample(b, in, 1.0f);
        check("get-up returns to standing", up.pelvisY > 0.8f && up.torsoPitch < 0.3f);
        WeaponPresentation wp; wp.flags = WP_KNOCKDOWN | WP_DROPKICK;
        check("knockdown flag passes presentation validation", validWeaponPresentation(wp));
    }

    // ---- challenge ----
    {
        prog::ChallengeDef c; c.kind = prog::CH_DROPKICK_KILLS; c.target = 3;
        check("challenge text explains the input",
              prog::challengeText(c).find("DROPKICK") != std::string::npos);
        bool progressed = false;
        for (int day = 0; day < 90 && !progressed; day++) {
            prog::ChallengeDef d[3]; prog::dailyChallenges(day, d);
            for (int i = 0; i < 3; i++) if (d[i].kind == prog::CH_DROPKICK_KILLS) {
                prog::Profile p; prog::award(p, prog::XPE_KILL, WEAPON, 1, day);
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
    check("stamina is paid on trigger", nearEq(gm.player.stamina, 0.55f));
    for (int i = 0; i < 30 && gm.meleeTimer > 0; i++) gm.updateWeapons(1.0f / 60);
    check("cone hit deals AI damage", gm.enemies[0].health < 500 - AI_DAMAGE + 1 && gm.enemies[0].alive);
    check("victim is launched forward and up",
          gm.enemies[0].launch.active && gm.enemies[0].flyVel.z < -15.0f && gm.enemies[0].flyVel.y > 10.0f);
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
    check("whiffed kick still pays full stamina", nearEq(gm.player.stamina, 0.55f));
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
          gm.meleeStage == 4 && gm.dropkickExhausted && nearEq(gm.player.stamina, 0.10f));

    // Behind / out of cone is not hit.
    fresh(); addEnemy({0, 0, 2.2f}, 500);
    gm.melee();
    for (int i = 0; i < 30 && gm.meleeTimer > 0; i++) gm.updateWeapons(1.0f / 60);
    check("enemy behind the kicker is untouched", gm.enemies[0].health == 500);

    // ---- host setting OFF: ordinary melee, no stamina bill ----
    fresh(); gm.matchApplied.dropkick = SETTING_OFF;
    check("OFF setting is not dropkick-ready", !gm.dropkickReady());
    gm.melee();
    check("OFF setting falls back to the ordinary swing, stamina untouched",
          gm.meleeStage != 4 && nearEq(gm.player.stamina, 1.0f));
    gm.meleeTimer = 0; gm.matchApplied.dropkick = SETTING_HEAVY;
    check("HEAVY setting is dropkick-ready", gm.dropkickReady());
    gm.matchApplied.dropkick = SETTING_NORMAL;

    // ---- local knockdown flow ----
    fresh(); gm.player.onGround = false; gm.player.vel = {0, -3.0f, -8.0f};
    check("knockdown arms on the local victim", gm.knockLocal.arm());
    gm.dropkickTick(1.0f / 60);
    check("still flying: not down yet", !gm.dropkickKnocked());
    gm.player.onGround = true; gm.player.vel = {};
    gm.dropkickTick(1.0f / 60);
    check("touchdown throws the victim to the ground", gm.dropkickKnocked() && gm.player.rootT > 0);
    gm.meleeTimer = 0; gm.melee();
    check("no melee while knocked down", gm.meleeTimer == 0);
    check("knocked victim cannot dropkick", !gm.dropkickReady());
    for (int i = 0; i < 90 && gm.dropkickKnocked(); i++) gm.dropkickTick(1.0f / 60);
    check("victim gets up after about a second", !gm.dropkickKnocked() && gm.knockLocal.immune());
    check("immunity blocks an immediate re-knockdown", !gm.knockLocal.arm());
    gm.knockLocal.clear();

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
    gm.net.m_players.back().presentation.flags = WP_DROPKICK | WP_MELEE;
    gm.gameTime += COOLDOWN;
    gm.matchApplied.dropkick = SETTING_OFF;
    check("host setting OFF rejects every kick report", !gm.dropkickHostGate(2));
    gm.matchApplied.dropkick = SETTING_NORMAL;
    gm.knockHost[2].arm(); gm.knockHost[2].tick(0.01f, true, true);
    check("host rejects a kick from a knocked-down player", gm.dropkickHostKnocked(2) && !gm.dropkickHostGate(2));
    gm.knockHost.clear();

    gm.pvpStop(); gm.net.leave();
    g_set = settings; prog::g_prof = profile;
    prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly;
    logLine("[dropkick] %d passed, %d failed", passed, failed);
    return failed;
}
