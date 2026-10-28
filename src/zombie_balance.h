#pragma once
// zombie_balance.h - one table for the boss-wave and screamer numbers (used by enemy_types.cpp, zombie_boss.cpp and the balance checks in
// runZombieVarietyChecks). Everything is constexpr so other translation units can use it in constant initialisers.
//
// BOSS WAVE (every BOSS_EVERY waves, game_update.cpp starts it): one boss, a ring of escorts, 60 % of the normal wave. The boss has three telegraphed attacks:
//   ROCKET (fan of rockets), GROUND SLAM (radius circle drawn on the floor, fills over the wind-up: leave it), CHARGE (red lane drawn on the floor).
// Dodge budget: a player at 5.3 m/s walking speed crosses 4.7 m during the slam wind-up, so the radius (7 m) is escapable only from <= 2.3 m inside it
// if you run at once; a sprinter (7.9 m/s) gets 7.1 m. That is intended: slam punishes standing still, not sprinting.
#include <algorithm>
#include <cmath>
namespace zbal {
// ENEMY HP vs GUN DAMAGE: one model. S(w) is the enemy health multiplier relative to wave 1 (tapering growth), D(w) the intended
// "a bit more ammo per kill" drift, and G(w) = S(w) / D(w) the wave-based gun multiplier, so guns can never fall behind or run away from the zombies.
// Body shots to kill with unupgraded guns therefore scale only with D(w): 1 + 0.06 (w - 1), up to DRIFT_CAP_WAVE.
// D(w) stops growing at DRIFT_CAP_WAVE (30: where the score tier and shop level caps are typically reached) and holds flat forever after.
// Past that wave G(w) grows at exactly S(w)'s (tapering) rate, so a fully-upgraded player's STK stays flat instead of climbing without end.
constexpr int DRIFT_CAP_WAVE = 30;
inline float enemyHpScale(int w) {
    w = std::max(w, 1);
    const int a = std::min(w - 1, 14);                       // waves 1..15: x1.15 a wave
    const int b = std::max(0, std::min(w, 50) - 15);         // waves 16..50: x1.07 a wave
    const int c = std::max(0, w - 50);                       // beyond 50: x1.03 a wave
    return std::pow(1.15f, (float)a) * std::pow(1.07f, (float)b) * std::pow(1.03f, (float)std::min(c, 200));
}
inline float gunDrift(int w) { return 1.0f + 0.06f * (float)std::min(std::max(w, 1) - 1, DRIFT_CAP_WAVE - 1); }
inline float gunWaveScale(int w) { return enemyHpScale(w) / gunDrift(w); }

// SCORE TIERS: bounded bonus on top of the wave scale. Tier n needs 4000 * n^1.35 run score (x the difficulty pace), each adds +5 % of base damage.
constexpr int   GUN_TIER_CAP = 20;
constexpr float GUN_TIER_BONUS = 0.05f;
inline int tierScore(int n, float pace) { return (int)std::lround(4000.0 * std::pow((double)n, 1.35) * (double)pace); }
inline float tierDamageMul(int tier) { return 1.0f + GUN_TIER_BONUS * (float)std::min(std::max(tier, 0), GUN_TIER_CAP); }

// Damage per body hit is capped at this share of the victim's max health (power-ups, insta-kill and explosives are exempt: this is applied
// only to the direct bullet-hit path in tryFire, game_update.cpp, never inside damageEnemy/enemyIncomingDamage which nukes/blasts/debug-kills also use).
constexpr float ONE_SHOT_GUARD = 0.35f;
inline float capBodyShot(float dmg, float maxHealth, bool head, bool heavyShot, bool boss, bool waveMode) {
    if (head || heavyShot || boss || !waveMode) return dmg;
    return std::min(dmg, maxHealth * ONE_SHOT_GUARD);
}

constexpr int   BOSS_EVERY = 5;
constexpr float BOSS_BASE_HP = 10000.0f;      // the first boss of a run on wave 1 would have exactly this health; spawnBoss/spawnZombieBoss scale it by enemyHpScale(wave) so the boss tracks gun growth like every other enemy and stays ahead of trash
constexpr float BOSS_HIT_DMG = 25.0f;         // the first boss of a run deals exactly this per connecting attack
constexpr float BOSS_TIER_MUL = 1.25f;        // every later boss: +25 % health, hit damage, speed and fire rate (compounding)
constexpr float SLAM_WINDUP = 0.9f, SLAM_DMG = BOSS_HIT_DMG, SLAM_RADIUS = 7.0f, SLAM_EDGE_FALLOFF = 0.6f;   // damage falls to (1 - falloff) at the rim
constexpr float CHARGE_WINDUP = 0.7f, CHARGE_TIME = 0.8f, CHARGE_DMG = BOSS_HIT_DMG, CHARGE_SPEED_X = 3.4f, CHARGE_LANE_W = 2.6f;
constexpr float ROCKET_WINDUP = 1.5f, ROCKET_DMG = BOSS_HIT_DMG;

// SCREAMER (zombie variant 1): thin, fast-ish, keeps its distance, screams every SCREAM_CD s (SCREAM_WIND s telegraph). The scream
//   * enrages every zombie within SCREAM_RADIUS: speed x RAGE_SPEED_X for RAGE_TIME s and they stop wandering (full tracking),
//   * calls SCREAM_ADDS extra shamblers out of the dark near the screamer (capped by MAX_ZOMBIES_ALIVE),
//   * pulses: players within PULSE_RADIUS take PULSE_DMG and their view is shaken.
constexpr int   SCREAMER_MIN_WAVE = 4;
constexpr float SCREAMER_CHANCE = 0.045f;     // per spawn roll once unlocked and none alive; 2 allowed from wave 12
constexpr float SCREAMER_HP_X = 0.6f, SCREAMER_SPEED = 2.7f, SCREAMER_SCALE = 0.93f;
constexpr float SCREAM_CD = 8.0f, SCREAM_WIND = 1.2f, SCREAM_RADIUS = 42.0f;
constexpr float RAGE_SPEED_X = 1.35f, RAGE_TIME = 6.0f;
constexpr int   SCREAM_ADDS = 3;
constexpr float PULSE_RADIUS = 9.0f, PULSE_DMG = 6.0f;
constexpr float KEEP_MIN = 11.0f, KEEP_MAX = 20.0f;   // preferred distance to the target
}
