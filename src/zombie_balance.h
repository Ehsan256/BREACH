#pragma once
// zombie_balance.h - one table for the boss-wave and screamer numbers (used by enemy_types.cpp, zombie_boss.cpp and the balance checks in
// runZombieVarietyChecks). Everything is constexpr so other translation units can use it in constant initialisers.
//
// BOSS WAVE (every BOSS_EVERY waves, game_update.cpp starts it): one boss, a ring of escorts, 60 % of the normal wave. The boss has three telegraphed attacks:
//   ROCKET (fan of rockets), GROUND SLAM (radius circle drawn on the floor, fills over the wind-up: leave it), CHARGE (red lane drawn on the floor).
// Dodge budget: a player at 5.3 m/s walking speed crosses 4.7 m during the slam wind-up, so the radius (7 m) is escapable only from <= 2.3 m inside it
// if you run at once; a sprinter (7.9 m/s) gets 7.1 m. That is intended: slam punishes standing still, not sprinting.
namespace zbal {
constexpr int   BOSS_EVERY = 5;
constexpr float BOSS_BASE_HP = 10000.0f;      // the first boss of a run has exactly this health (no wave scaling)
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
