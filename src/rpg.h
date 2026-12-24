#pragma once
// RPG launcher: pure gameplay maths + tuning table (rpg.cpp), no GL, no Game dependency, so every number can be unit tested.
//
// Authority model:
//   * The rocket is a normal host-owned throwable (Grenade::rocket). Solo / offline PvP / the LAN host simulate it and run the blast once.
//   * Damage and knockback of one blast are computed from the SAME distance / cover test on that authority. Remote players receive their
//     knockback as one reliable "RK" impulse, the owner of a body (every client moves its own player) integrates it with ordinary physics.
//   * Config values that shape the blast (damage, radius, speed, knockback) are read on the authority only; clients mirror positions,
//     detonation events and impulses. rpg::sanitize() clamps every value, so a hand edited rpg.cfg can never produce NaN or absurd launches.
#include "math.h"
#include <string>

namespace rpg {

struct Config {
    // ---- rocket
    float damage          = 260.0f;  // blast damage at the centre against players (one-shots inside ~4.7 m with the default radius)
    float enemyDamage     = 900.0f;  // blast damage at the centre against AI soldiers / zombies (they carry wave-scaled health)
    float radius          = 7.5f;    // blast radius (m): damage and knockback both fall to zero here
    float launchSpeed     = 22.0f;   // muzzle speed (m/s)
    float speed           = 54.0f;   // cruise speed the motor accelerates to (m/s)
    float accel           = 60.0f;   // motor acceleration (m/s^2)
    float gravity         = 1.8f;    // drop (m/s^2); the motor thrust keeps the speed, so the flight droops only slightly
    float lifetime        = 6.0f;    // seconds before an unspent rocket self-destructs
    float detonationDelay = 0.0f;    // seconds the rocket rests on its impact point before the blast (0 = instant)
    float selfDamageScale = 0.45f;   // damage scale for the shooter (rocket jumps are possible, point blank still hurts)
    float armDistance     = 0.0f;    // an impact nearer than this to the muzzle is a dud (0 = always armed)
    // ---- launch physics
    float knockback       = 24.0f;   // horizontal launch speed at the blast centre (m/s)
    float verticalLaunch  = 14.0f;   // vertical launch speed at the blast centre (m/s)
    float knockbackFalloff = 1.0f;   // exponent of the (1 - dist / radius) falloff; > 1 concentrates the push near the centre
    float maxLaunchSpeed  = 34.0f;   // |velocity| cap after an impulse (keeps launches inside the map)
    float airControl      = 0.16f;   // share of normal air steering kept while launched
    float restitution     = 0.30f;   // wall bounce: share of the normal speed kept
    float recoveryTime    = 0.60f;   // seconds of reduced control after landing (ramps back to full)
    float recoveryControl = 0.35f;   // control share right after landing
    // ---- weapon
    float reloadTime      = 2.6f;    // seconds
    int   maxAmmo         = 5;       // total rockets carried (loaded + reserve)
    // ---- feedback
    float particleDuration = 1.0f;   // multiplier on the smoke / fire / dust lifetimes of the blast
    float shakeIntensity   = 1.0f;   // multiplier on the camera shake of a blast (also scales the launch tumble shake)
};

// The live table (defaults, then rpg.cfg). Always sanitised.
const Config& config();
Config& mutableConfig();                          // tests / the config loader
void resetConfig();                               // defaults
void sanitize(Config& c);                         // clamps every field into its safe range, replaces NaN by the default
bool parseLine(Config& c, const std::string& line);   // "key value" or "key=value"; '#' starts a comment; false = unknown key / bad number
bool loadFile(const std::string& path);           // missing file = keep defaults (returns false); bad lines are skipped
bool writeDefaults(const std::string& path);      // writes a commented rpg.cfg with the shipped defaults
std::string configPath();                         // <exe folder>\rpg.cfg
void loadDefaultConfig();                         // loadFile(configPath()), creating the file with defaults on first run

// ---- blast maths
float falloff(float dist, float radius, float power);              // 1 at the centre -> 0 at `radius`
float playerDamage(float dist, bool self, const Config& c);        // linear over the whole radius, self scaled
float enemyDamage(float dist, const Config& c);
float shakeAmount(float dist, const Config& c);                    // camera shake added by a blast `dist` metres from the camera

struct Impulse {
    Vec3 v;                 // velocity change (m/s)
    float scale = 0;        // falloff at this distance (0 = unaffected)
};
// `blast` = explosion centre, `center` = the body's torso centre, `heading` = rocket travel direction (used for near-direct hits, may be 0).
Impulse knockbackImpulse(const Vec3& blast, const Vec3& center, const Vec3& heading, const Config& c);
// vel += impulse, then the total speed is capped at c.maxLaunchSpeed (vertical speed keeps priority over horizontal when capping)
Vec3 applyImpulse(const Vec3& vel, const Impulse& imp, const Config& c);

// ---- rocket flight (shared by the host, the offline game and the client side prediction)
struct Flight { Vec3 pos, vel; float age = 0; };
void flightLaunch(Flight& f, const Vec3& muzzle, const Vec3& dir, const Vec3& inherit, const Config& c);
void flightStep(Flight& f, float dt, const Config& c);             // thrust toward the cruise speed, a little gravity
float flightSpeedAt(float age, const Config& c);                   // scalar speed of an undisturbed rocket after `age` seconds

// ---- body launch state (local player, remote bodies, AI soldiers)
struct Launch {
    bool  active = false;       // airborne after a blast (control is reduced, tumble plays)
    float t = 0;                // seconds since lift-off
    float pitch = 0, roll = 0;  // tumble angles (rad), applied about the body centre
    float pitchV = 0, rollV = 0;// tumble rates (rad/s)
    float yawV = 0;             // spin about the vertical axis (rad/s)
    float recover = 0;          // seconds of post-landing recovery left
    float landFx = 0;           // 1 -> 0 landing impact animation (squash, camera dip)
    float landSpeed = 0;        // vertical speed of the last touchdown
    float wallCooldown = 0;     // minimum time between two wall slam reactions
    float peakSpeed = 0;
    int   bounces = 0;
    int   seq = 0;              // increments on every launch (visual state machines, tests)
};
void launchBegin(Launch& l, const Vec3& vel, const Vec3& blastDir, unsigned seed, const Config& c);
void launchStep(Launch& l, float dt, bool grounded);
void launchUpright(Launch& l);      // a plain shove: thrown just as far, but the body stays standing
// A touchdown. Returns the landing strength 0..1 used by camera dip, sound and the squash animation.
float launchLand(Launch& l, float impactSpeed, const Config& c);
// 0..1 multiplier on movement input: airControl while airborne, then ramps from recoveryControl to 1 over recoveryTime.
float controlScale(const Launch& l, const Config& c);
bool launchBusy(const Launch& l);                                  // airborne or still recovering
// Camera tumble: small, readable roll / pitch wobble for the first person view (full rotations would only disorient).
float cameraRoll(const Launch& l);
float cameraPitch(const Launch& l);
// Body pose weight 0..1 for third person bodies (arms / legs flail while airborne, brace on landing)
float flailWeight(const Launch& l);

} // namespace rpg
