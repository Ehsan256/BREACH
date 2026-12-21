#pragma once
#include "math.h"
#include <algorithm>
#include <cmath>

// Flint-Knock (docs/FLINT_KNOCK.md): a single-shot flintlock pistol whose
// black-powder kick is the point. Every shot throws the SHOOTER opposite
// their aim, Fortnite-style, so the gun doubles as a movement tool: aim at
// your feet to launch, aim level for a backward hop, aim up mid-air to slam
// back down. Pure rules only, like dropkick.h / rpg.h, so every number is
// unit tested headless (flint_knock_test.cpp); the Game glue lives in
// flint_knock.cpp.
//
// Numbers are tuned against the shipped movement (game_update.cpp):
// gravity 20 m/s^2, jump 6.55 m/s (~1.1 m apex), walk 5.3, sprint gaits
// 6.3+, and the 11.5 m/s horizontal air-speed cap that ordinary (non-launch)
// movement applies every frame. The impulse is ADDED to velocity, never
// replaces it, so momentum is preserved and a sprinting shot carries.
namespace flint {

// ---- self-knockback (the signature) ----
constexpr float SELF_IMPULSE = 12.0f;  // m/s opposite the aim direction, added to velocity.
                                       // Straight down: ~3.6 m apex (jump is ~1.1 m), ~1.2 s of air.
                                       // 45 degrees down: 8.5 back + 8.5 up. Level: 12 back, which the
                                       // 11.5 air cap then holds, so it reads as a fast backward dash.
constexpr float GROUND_POP = 5.0f;     // minimum upward velocity for a grounded shot that is not
                                       // aimed steeply up: breaks ground friction so a level shot
                                       // hops (~0.6 m) instead of skidding. A steep-up grounded shot
                                       // gets no pop, just the backward shove.
constexpr float POP_MAX_AIM_Y = 0.35f; // aimDir.y above this (~20 degrees up) suppresses the pop
constexpr float MAX_SPEED = 17.0f;     // total-speed ceiling after the impulse. Reload (1.65 s) is
                                       // the anti-spam, this cap stops chained air shots from
                                       // accelerating forever or leaving the map.
constexpr float BOT_SCALE = 0.40f;     // bots get a capped share: full impulse would throw their
                                       // pathing off ledges they cannot plan around. 4.8 m/s still
                                       // visibly kicks them and preserves the stage's identity.

// ---- fall-damage protection ----
// A self-launch must not punish its own landing: for FALL_PROTECT_TIME after
// firing, landings up to FALL_PROTECT_IMPACT are free. The impact ceiling
// (18 m/s ~ an 8.1 m drop; the launch apex is ~3 m) keeps it from becoming
// general fall immunity when a shot is fired off a roof.
constexpr float FALL_PROTECT_TIME = 3.0f;
constexpr float FALL_PROTECT_IMPACT = 18.0f;
inline bool fallProtected(float protectT, float impactSpeed) {
    return protectT > 0.0f && impactSpeed <= FALL_PROTECT_IMPACT;
}

// ---- enemy knockback on hit ----
// Less than the dropkick victim launch (15.5 forward / 10.5 up): the bullet
// already did the damage, but the shove is the gun's identity, so it has to
// read at a glance. Feel retune: the old 8 / 4.5 was 0.45 s of air, ~3.6 m
// and no ground bounce (touchdown under the rpg_game.cpp bounce threshold).
// Close range is now ~2.0 m of rise, ~0.9 s of air, ~12 m to first
// touchdown plus a bounce; the 9 m/s touchdown stays under fall-damage
// speed (13). Full strength inside ENEMY_FULL_RANGE, easing to
// ENEMY_MIN_SCALE at ENEMY_FAR_RANGE (still a visible 5.9 / 4.1 shove).
constexpr float ENEMY_FORWARD = 13.0f; // m/s along the shot's flat direction
constexpr float ENEMY_UP = 9.0f;       // m/s up: ~2.0 m of rise, bounces, lands under fall-damage speed
constexpr float ENEMY_FULL_RANGE = 12.0f;
constexpr float ENEMY_FAR_RANGE = 40.0f;
constexpr float ENEMY_MIN_SCALE = 0.45f;
constexpr float BIG_SCALE = 0.35f;     // brutes/tanks/bosses shrug most of it off (as dropkick)

inline float enemyScale(float distance) {
    if (!std::isfinite(distance)) return 0.0f;
    const float t = std::max(0.0f, std::min(1.0f,
        (distance - ENEMY_FULL_RANGE) / (ENEMY_FAR_RANGE - ENEMY_FULL_RANGE)));
    return 1.0f + (ENEMY_MIN_SCALE - 1.0f) * t;
}

// Launch velocity for a hit enemy/player, from the shot direction. Only the
// flat component shoves (a downward shot must not bury the victim, an upward
// shot must not rocket them); the up component is fixed. `scale` folds in
// enemyScale(distance) and BIG_SCALE where relevant.
inline Vec3 enemyKnockback(const Vec3& shotDir, float scale = 1.0f) {
    const float len = std::sqrt(shotDir.x * shotDir.x + shotDir.z * shotDir.z);
    if (len < 1e-4f || !std::isfinite(len) || scale <= 0.0f)
        return Vec3(0, ENEMY_UP * std::max(0.0f, scale), 0);
    return Vec3(shotDir.x / len * ENEMY_FORWARD * scale, ENEMY_UP * scale,
                shotDir.z / len * ENEMY_FORWARD * scale);
}

// The shooter's new velocity after firing along `aimDir` (unit). Impulse is
// added to `vel` (momentum preserved), the grounded pop is applied, then the
// total speed is capped. `scale` is 1 for players, BOT_SCALE for bots; the
// pop and the cap scale with it so a bot hop stays a hop.
inline Vec3 selfKnockVelocity(const Vec3& vel, const Vec3& aimDir, bool grounded, float scale = 1.0f) {
    const float len = length(aimDir);
    if (len < 1e-4f || !std::isfinite(len) || scale <= 0.0f) return vel;
    const Vec3 aim = aimDir / len;
    Vec3 v = vel - aim * (SELF_IMPULSE * scale);
    if (grounded && aim.y <= POP_MAX_AIM_Y)
        v.y = std::max(v.y, GROUND_POP * scale);
    const float cap = MAX_SPEED * std::max(1.0f, scale);
    const float speed = length(v);
    if (speed > cap && std::isfinite(speed)) v = v * (cap / speed);
    return v;
}

} // namespace flint
