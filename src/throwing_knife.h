#pragma once
// Throwing knives (Rainbow Six style): every player carries KNIFE_START_COUNT blades, a dedicated key (ACT_THROWKNIFE) holds to aim
// (arc preview) and releases to throw. A direct hit is a one-shot kill. Blades that miss stick into the world (or drop to the floor) and can
// be picked up again by walking over them. The PvP "THROWING KNIVES" mode (PVP_KNIVES) is a free-for-all where this is the only weapon.
// Pure helpers live here (no GL / Game) so the flight, hit and inventory rules are unit testable; Game glue is in throwing_knife.cpp.
#include "math.h"

// Weapon id carried by a thrown-knife hit on the wire / in pvpDamage. -1 non-weapon, -2 melee knife, AIR_WEAPON -3, GUNSHIP_WEAPON -4 are taken.
constexpr int   KNIFE_WEAPON        = -5;
constexpr int   KNIFE_START_COUNT   = 3;       // carried at the start of every life / run
constexpr int   KNIFE_MAX_COUNT     = 3;
constexpr float KNIFE_SPEED         = 42.0f;   // m/s at release
constexpr float KNIFE_GRAVITY       = 9.0f;    // m/s^2 (flatter than a grenade)
constexpr float KNIFE_RANGE         = 90.0f;   // a blade that flies this far without touching anything is gone
constexpr float KNIFE_LIFE          = 4.0f;    // seconds of flight at most
constexpr float KNIFE_DAMAGE        = 400.0f;  // direct hit: lethal against every standard target (bosses / armour are handled by the caller)
constexpr float KNIFE_THROW_TIME    = 0.46f;   // full throw animation (wind-up, whip, follow-through)
constexpr float KNIFE_RELEASE_AT    = 0.50f;   // fraction of the animation at which the blade leaves the hand
constexpr float KNIFE_AIM_RAISE     = 0.16f;   // seconds to bring the knife up while the key is held
constexpr float KNIFE_STUCK_LIFE    = 40.0f;   // seconds a landed blade waits to be recovered
constexpr float KNIFE_PICKUP_RADIUS = 1.45f;
constexpr float KNIFE_REGEN_SECONDS = 4.5f;    // PvP knife mode only: a free replacement blade this often, up to the cap
constexpr float KNIFE_PLAYER_RADIUS = 0.42f;   // hit capsule used against humans (the head box is handled separately)
constexpr float KNIFE_STEP          = 0.35f;   // maximum distance moved per collision sub-step

enum KnifeState { KS_FLYING = 0, KS_STUCK, KS_DROPPED };   // stuck = embedded in a wall, dropped = lying on the floor

struct ThrowKnife {
    Vec3  pos, vel;
    Vec3  stuckNormal;               // surface normal when stuck (blade sticks out of the wall along it)
    float age = 0;                   // seconds since release
    float spin = 0;                  // visual end-over-end angle
    float wait = 0;                  // seconds left before a landed blade disappears
    float travelled = 0;
    int   state = KS_FLYING;
    int   owner = 0;                 // PvP id of the thrower (0 = this machine's player)
    int   botTarget = 0;             // offline PvP bot blade: the PvP id it is aimed at (hit tested against that player only)
    bool  mirror = false;            // another player's blade (visual only, never hurts anyone here and cannot be picked up)
    bool  alive = true;
    bool  pickable = false;          // landed and recoverable by the local player
};

// release velocity: `dir` is the unit direction from the hand to the point under the crosshair, `dist` the distance to it. The blade is
// lofted just enough to cancel gravity over that distance, so it lands exactly where the crosshair was (no carrier velocity: aim is exact).
inline Vec3 knifeLaunchVelocity(const Vec3& dir, float dist) {
    const float t = dist / KNIFE_SPEED;
    return dir * KNIFE_SPEED + Vec3(0, 0.5f * KNIFE_GRAVITY * t, 0);
}

// One integration step (semi-implicit Euler, same ordering as the arc preview so the preview matches the real flight).
inline void knifeIntegrate(Vec3& pos, Vec3& vel, float dt) {
    vel.y -= KNIFE_GRAVITY * dt;
    pos += vel * dt;
}

// Closest approach of a segment a->b to a vertical capsule (feet at `base`, height h, radius r). Returns true on contact and the
// fraction along the segment of the first touch (coarse but conservative: fast blades are stepped in <= KNIFE_STEP pieces by the caller).
inline bool knifeSegmentHitsCapsule(const Vec3& a, const Vec3& b, const Vec3& base, float h, float r, float& tOut) {
    const Vec3 d = b - a;
    const int n = 1 + (int)(length(d) / 0.12f);
    for (int i = 0; i <= n; i++) {
        const float t = (float)i / (float)n;
        const Vec3 p = a + d * t;
        const float y = p.y < base.y ? base.y : (p.y > base.y + h ? base.y + h : p.y);
        const float dx = p.x - base.x, dz = p.z - base.z, dy = p.y - y;
        if (dx * dx + dz * dz + dy * dy <= r * r) { tOut = t; return true; }
    }
    return false;
}

// head box test: above this fraction of the body height a hit counts as a headshot (feedback only, the kill is the same)
inline bool knifeHeadHit(float hitY, float baseY, float bodyHeight) { return hitY - baseY > bodyHeight * 0.80f; }

// inventory rules ------------------------------------------------------------------------------------------------
inline int knifeClamp(int n) { return n < 0 ? 0 : (n > KNIFE_MAX_COUNT ? KNIFE_MAX_COUNT : n); }
// time accumulator for the knife duel: returns how many blades to give back this tick
inline int knifeRegenTick(float& timer, float dt, int have) {
    if (have >= KNIFE_MAX_COUNT) { timer = 0; return 0; }
    timer += dt;
    if (timer < KNIFE_REGEN_SECONDS) return 0;
    timer -= KNIFE_REGEN_SECONDS;
    return 1;
}
