#pragma once
#include "math.h"
#include <algorithm>
#include <cmath>

// Dropkick (docs/DROPKICK.md): a Dying Light style both-feet kick. Sprint,
// jump, then press the melee binding (default V, rebindable, controller melee
// button) while airborne with real forward momentum. Pure rules only, like
// rpg.h, so every number is unit tested headless (dropkick_test.cpp); the
// Game glue lives in dropkick.cpp.
//
// Anti-spam is the point of the design, so it is layered:
//   * stamina: the pool is 0..1, sprint drains 0.115/s and regen is 0.16/s
//     after a 1 s delay (game_update.cpp), a slide costs 0.12. One kick
//     costs 0.45 -- about 3.9 s of sprinting, or 2.8 s of regen plus the
//     delay -- and needs 0.50 in the tank to start at all, so a whiffed
//     kick still leaves you unable to kick again until you have recovered.
//   * exhaustion: if the kick leaves the tank under 0.25 you are exhausted
//     and the next kick needs 0.60, not 0.50.
//   * once per airborne period, a 1.6 s cooldown floor from the trigger,
//     and a 0.75 s landing recovery (no firing, no sprint) with the weapon
//     lowered. There is no way to chain kicks: every kick ends on the
//     ground, winded, with the gun down.
namespace dropkick {

constexpr int   WEAPON = -6;          // kill-feed / progression identity, like KNIFE_WEAPON=-5, melee=-2
constexpr float STAMINA_COST = 0.45f; // share of the 0..1 pool, paid on trigger even on a whiff
constexpr float STAMINA_MIN = 0.50f;  // minimum tank to start a kick
constexpr float EXHAUST_BELOW = 0.25f;// post-kick tank under this = exhausted
constexpr float EXHAUST_CLEAR = 0.60f;// exhausted players need this much tank for the next kick
constexpr float COOLDOWN = 1.6f;      // seconds from trigger before another kick can start
constexpr float RECOVERY = 0.75f;     // landing recovery: no fire, no sprint, weapon lowered
constexpr float DURATION = 0.36f;     // kick animation; contact lands at the halfway frame (0.18 s)
constexpr float MIN_FORWARD_SPEED = 5.6f; // m/s along facing: walk is 5.3, sprint gaits are 6.3+
constexpr float REACH = 3.1f;         // metres, a little past the 2.7 m knife / 2.85 m host melee reach
constexpr float CONE_DEG = 50.0f;     // frontal half-angle (knife/bash use 55)
constexpr float PVP_DAMAGE = 35.0f;   // vs knife/bash 55 and katana 85: the launch is the weapon
constexpr float HEAVY_DAMAGE = 55.0f; // host HEAVY setting: knife/bash damage plus the launch

// Host match setting (match_settings.h Config::dropkick, synced in LCFG).
enum Setting { SETTING_OFF = 0, SETTING_NORMAL = 1, SETTING_HEAVY = 2 };
inline int clampSetting(int s) { return s < SETTING_OFF ? SETTING_OFF : s > SETTING_HEAVY ? SETTING_HEAVY : s; }
inline bool settingEnabled(int s) { return clampSetting(s) != SETTING_OFF; }
// Player/bot damage for a setting; OFF is 0 because the kick never starts
// (the melee press falls back to the ordinary swing, no stamina paid).
inline float pvpDamage(int s) { return clampSetting(s) == SETTING_HEAVY ? HEAVY_DAMAGE
                                      : clampSetting(s) == SETTING_NORMAL ? PVP_DAMAGE : 0.0f; }

// Victim knockdown: a kicked player/bot is thrown to the ground on landing
// and stays down about a second (the last GETUP_TIME is the get-up), unable
// to fire, move, sprint or melee (looking stays free). Two seconds of
// knockdown immunity after getting up stop stun-lock chains; a kick during
// immunity still damages and launches, it just cannot knock down again.
constexpr float KNOCKDOWN_TIME = 1.0f;  // total time on the ground, get-up included
constexpr float GETUP_TIME = 0.35f;     // tail of KNOCKDOWN_TIME spent rising
constexpr float KNOCK_IMMUNE = 2.0f;    // post-get-up knockdown immunity
constexpr float KNOCK_PENDING_MAX = 4.0f; // longest flight that still ends in a knockdown

struct KnockState {
    float pendingT = 0;   // armed by the host, waiting for touchdown
    float downT = 0;      // seconds of knockdown left (get-up included)
    float immuneT = 0;    // seconds of post-get-up immunity left
    bool down() const { return downT > 0; }
    bool pending() const { return pendingT > 0; }
    bool immune() const { return immuneT > 0; }
    void clear() { pendingT = downT = immuneT = 0; }
    // Host arms the knockdown at the kick. Rejected while already down,
    // already armed, or immune: that rejection is the anti-chain rule.
    bool arm() {
        if (downT > 0 || pendingT > 0 || immuneT > 0) return false;
        pendingT = KNOCK_PENDING_MAX;
        return true;
    }
    // Advance one tick. `grounded` is the victim's own touchdown truth
    // (owner-simulated movement); `alive` false cancels everything, so a
    // victim who dies from the kick or the fall is never knocked down.
    // Returns true on the frame the knockdown starts.
    bool tick(float dt, bool grounded, bool alive) {
        if (!alive) { clear(); return false; }
        if (downT > 0) {
            downT -= dt;
            if (downT <= 0) { downT = 0; immuneT = KNOCK_IMMUNE; }
            return false;
        }
        if (pendingT > 0) {
            if (grounded) { pendingT = 0; downT = KNOCKDOWN_TIME; return true; }
            pendingT = std::max(0.0f, pendingT - dt);
            return false;
        }
        immuneT = std::max(0.0f, immuneT - dt);
        return false;
    }
    // Fallen-pose weight 0..1 for rendering and the victim camera: a fast
    // drop, a held sprawl, then the get-up over the last GETUP_TIME.
    float pose() const {
        if (downT <= 0) return 0.0f;
        const float elapsed = KNOCKDOWN_TIME - downT;
        auto smooth = [](float x) { x = std::max(0.0f, std::min(1.0f, x)); return x * x * (3 - 2 * x); };
        if (elapsed < 0.12f) return smooth(elapsed / 0.12f);
        if (downT > GETUP_TIME) return 1.0f;
        return smooth(downT / GETUP_TIME);
    }
};
constexpr float AI_DAMAGE = 90.0f;    // vs zombies/AI, above a knife hit so the kick clears a doorway
// Victim launch (feel retune: the old 11 / 6.5 read as a shove -- 0.65 s of
// air, ~7 m, and the 6.5 m/s touchdown never reached the ground-bounce
// threshold in rpg_game.cpp, so victims just stopped dead). At gravity
// 20 m/s^2 the NORMAL launch below is ~2.8 m of rise, ~1.05 s of air and
// ~16 m before the first touchdown, then a real ground bounce (rebound
// ~4 m/s, another ~5 m) into the knockdown. The 10.5 m/s flat touchdown
// stays under FALL_SAFE_SPEED (13), so the flight itself never deals fall
// damage; the cost is the stamina bill, landing recovery and 1 s knockdown
// immunity, not extra damage. RPG blast centre (24 / 14) still out-throws it.
constexpr float KNOCK_FORWARD = 15.5f;// m/s horizontal launch (RPG blast centre is 24)
constexpr float KNOCK_UP = 10.5f;     // m/s vertical: ~2.8 m of rise, bounces on touchdown, under fall-damage speed
constexpr float AI_KNOCK_SCALE = 1.25f; // zombies/AI fly a little further than players
constexpr float BIG_KNOCK_SCALE = 0.35f;// brutes/tanks/bosses shrug most of it off
// The host setting scales the launch as well as the damage: HEAVY throws
// ~18% harder (18.3 / 12.4, touchdown still under fall-damage speed), OFF
// never launches because the kick never starts. Callers in modes that force
// NORMAL (Skyfall/Evolve!) must pass SETTING_NORMAL, not the raw setting.
constexpr float HEAVY_KNOCK_SCALE = 1.18f;
inline float knockScale(int s) { return clampSetting(s) == SETTING_HEAVY ? HEAVY_KNOCK_SCALE
                                       : clampSetting(s) == SETTING_NORMAL ? 1.0f : 0.0f; }

struct Facts {
    bool airborne = false;
    bool usedThisAir = false;   // already kicked since leaving the ground
    bool exhausted = false;
    float forwardSpeed = 0;     // velocity along facing, m/s (negative = backward)
    float stamina = 0;          // 0..1
    float cooldownT = 0;        // seconds of cooldown floor left
    float recoveryT = 0;        // seconds of landing recovery left
    int setting = SETTING_NORMAL; // host match setting; OFF never triggers
};

inline float staminaRequired(bool exhausted) { return exhausted ? EXHAUST_CLEAR : STAMINA_MIN; }

// Every gate in one place: standing, walking, backward, slow-jump, tired and
// repeat kicks all fail here, on the client and in the host check alike.
inline bool canTrigger(const Facts& f) {
    return settingEnabled(f.setting) && f.airborne && !f.usedThisAir && f.forwardSpeed >= MIN_FORWARD_SPEED &&
           f.stamina >= staminaRequired(f.exhausted) && f.cooldownT <= 0 && f.recoveryT <= 0;
}

// Pay the stamina. Returns the new tank; sets exhausted when the kick
// emptied it. A whiff pays exactly the same as a hit.
inline float payStamina(float stamina, bool& exhausted) {
    const float left = std::max(0.0f, stamina - STAMINA_COST);
    if (left < EXHAUST_BELOW) exhausted = true;
    return left;
}
inline bool clearExhaustion(float stamina, bool exhausted) {
    return exhausted && stamina >= EXHAUST_CLEAR ? false : exhausted;
}

// Launch velocity for a victim, from the kicker's flat facing. The victim's
// own momentum is replaced, not added to, so the flight is readable and the
// same on every machine. `scale` is AI_KNOCK_SCALE / BIG_KNOCK_SCALE / 1.
inline Vec3 knockback(const Vec3& flatForward, float scale = 1.0f) {
    const float len = std::sqrt(flatForward.x * flatForward.x + flatForward.z * flatForward.z);
    if (len < 1e-4f || !std::isfinite(len)) return Vec3(0, KNOCK_UP * scale, 0);
    return Vec3(flatForward.x / len * KNOCK_FORWARD * scale, KNOCK_UP * scale,
                flatForward.z / len * KNOCK_FORWARD * scale);
}

} // namespace dropkick
