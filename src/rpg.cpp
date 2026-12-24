#include "rpg.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace rpg {

namespace {
Config g_cfg;
bool g_loaded = false;

struct Key { const char* name; float Config::*f; int Config::*i; float lo, hi; const char* note; };
const Key KEYS[] = {
    {"damage",           &Config::damage,           nullptr, 1,    5000, "blast damage at the centre against players"},
    {"enemy_damage",     &Config::enemyDamage,      nullptr, 1,    20000,"blast damage at the centre against AI soldiers and zombies"},
    {"radius",           &Config::radius,           nullptr, 1.5f, 20,   "blast radius in metres (damage and knockback reach zero here)"},
    {"launch_speed",     &Config::launchSpeed,      nullptr, 4,    120,  "muzzle speed in m/s"},
    {"speed",            &Config::speed,            nullptr, 8,    120,  "cruise speed the motor accelerates to, m/s"},
    {"accel",            &Config::accel,            nullptr, 0,    400,  "motor acceleration, m/s^2"},
    {"gravity",          &Config::gravity,          nullptr, 0,    20,   "rocket drop, m/s^2"},
    {"lifetime",         &Config::lifetime,         nullptr, 0.5f, 20,   "seconds before an unspent rocket self-destructs"},
    {"detonation_delay", &Config::detonationDelay,  nullptr, 0,    2,    "seconds between impact and blast"},
    {"self_damage_scale",&Config::selfDamageScale,  nullptr, 0,    2,    "damage scale for the shooter"},
    {"arm_distance",     &Config::armDistance,      nullptr, 0,    20,   "impacts nearer than this to the muzzle are duds"},
    {"knockback",        &Config::knockback,        nullptr, 0,    80,   "horizontal launch speed at the blast centre, m/s"},
    {"vertical_launch",  &Config::verticalLaunch,   nullptr, 0,    60,   "vertical launch speed at the blast centre, m/s"},
    {"knockback_falloff",&Config::knockbackFalloff, nullptr, 0.25f,4,    "exponent of the distance falloff of the push"},
    {"max_launch_speed", &Config::maxLaunchSpeed,   nullptr, 6,    90,   "velocity cap after an impulse, m/s"},
    {"air_control",      &Config::airControl,       nullptr, 0,    1,    "share of normal air steering kept while launched"},
    {"restitution",      &Config::restitution,      nullptr, 0,    0.9f, "wall bounce: share of the normal speed kept"},
    {"recovery_time",    &Config::recoveryTime,     nullptr, 0,    3,    "seconds of reduced control after landing"},
    {"recovery_control", &Config::recoveryControl,  nullptr, 0,    1,    "control share right after landing"},
    {"reload_time",      &Config::reloadTime,       nullptr, 0.4f, 15,   "reload duration in seconds"},
    {"max_ammo",         nullptr, &Config::maxAmmo,          1,    12,   "rockets carried in total (loaded + reserve)"},
    {"particle_duration",&Config::particleDuration, nullptr, 0.2f, 3,    "multiplier on smoke / fire lifetimes of the blast"},
    {"shake_intensity",  &Config::shakeIntensity,   nullptr, 0,    3,    "multiplier on the camera shake of a blast"},
};
const int NKEYS = (int)(sizeof(KEYS) / sizeof(KEYS[0]));

float fin(float v, float def) { return std::isfinite(v) ? v : def; }
} // namespace

const Config& config() { return g_cfg; }
Config& mutableConfig() { return g_cfg; }
void resetConfig() { g_cfg = Config(); }

void sanitize(Config& c) {
    const Config d;
    for (int i = 0; i < NKEYS; i++) {
        const Key& k = KEYS[i];
        if (k.f) c.*(k.f) = clampf(fin(c.*(k.f), d.*(k.f)), k.lo, k.hi);
        else c.*(k.i) = clampInt(c.*(k.i), (int)k.lo, (int)k.hi);
    }
    if (c.speed < c.launchSpeed) c.speed = c.launchSpeed;      // the motor never slows the rocket down
}

bool parseLine(Config& c, const std::string& raw) {
    std::string line = raw.substr(0, raw.find('#'));
    for (char& ch : line) if (ch == '=' || ch == '\t' || ch == '\r') ch = ' ';
    std::istringstream in(line);
    std::string key, val, extra;
    if (!(in >> key)) return true;                // blank / comment-only line
    if (!(in >> val) || (in >> extra)) return false;
    for (char& ch : key) ch = (char)tolower((unsigned char)ch);
    char* end = nullptr;
    double v = strtod(val.c_str(), &end);
    if (!end || *end || !std::isfinite(v)) return false;
    for (int i = 0; i < NKEYS; i++) {
        const Key& k = KEYS[i];
        if (key != k.name) continue;
        if (k.f) c.*(k.f) = (float)v; else c.*(k.i) = (int)std::lround(v);
        return true;
    }
    return false;
}

std::string configPath() {
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0; else path[0] = 0;
    return std::string(path) + "rpg.cfg";
}

bool writeDefaults(const std::string& path) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    const Config d;
    out << "# RPG launcher tuning. One \"key value\" per line, '#' starts a comment. Values are clamped to safe ranges.\n"
           "# In LAN games the host's damage / radius / speed / knockback are the ones that count; ammo, reload and effects are per player.\n";
    for (int i = 0; i < NKEYS; i++) {
        const Key& k = KEYS[i];
        out << "# " << k.note << "\n" << k.name << " ";
        if (k.f) out << d.*(k.f); else out << d.*(k.i);
        out << "\n";
    }
    return bool(out);
}

bool loadFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    Config c;
    std::string line;
    while (std::getline(in, line)) parseLine(c, line);     // unknown keys / bad numbers are skipped, the rest still applies
    sanitize(c);
    g_cfg = c;
    return true;
}

void loadDefaultConfig() {
    if (g_loaded) return;
    g_loaded = true;
    const std::string p = configPath();
    if (!loadFile(p)) writeDefaults(p);
}

// ------------------------------------------------------------------------------------------------ blast maths
float falloff(float dist, float radius, float power) {
    if (!(radius > 0.0f) || !(dist < radius)) return 0.0f;
    const float t = 1.0f - clampf(dist / radius, 0.0f, 1.0f);
    return power == 1.0f ? t : std::pow(t, std::max(0.05f, power));
}

float playerDamage(float dist, bool self, const Config& c) {
    return c.damage * (self ? c.selfDamageScale : 1.0f) * falloff(dist, c.radius, 1.0f);
}

float enemyDamage(float dist, const Config& c) { return c.enemyDamage * falloff(dist, c.radius, 1.0f); }

float shakeAmount(float dist, const Config& c) {
    const float reach = std::max(12.0f, c.radius * 4.3f);
    const float s = clampf(1.0f - dist / reach, 0.0f, 1.0f);
    return std::min(1.6f, s * (0.45f + 0.75f * s) * 1.25f * c.shakeIntensity);
}

Impulse knockbackImpulse(const Vec3& blast, const Vec3& center, const Vec3& heading, const Config& c) {
    Impulse out;
    const Vec3 d = center - blast;
    const float dist = length(d);
    out.scale = falloff(dist, c.radius, c.knockbackFalloff);
    if (out.scale <= 0.0f) return out;
    Vec3 dir = dist > 0.02f ? d / dist : Vec3(0, 1, 0);
    // A (near) direct hit has no meaningful centre-to-body direction: the body is shoved along the rocket's flight, lifted a little.
    const float direct = 0.9f;
    if (dist < direct) {
        Vec3 push = length2(heading) > 1e-6f ? normalize(heading) * 0.85f + Vec3(0, 0.50f, 0) : Vec3(0, 1, 0);
        dir = normalize(lerp(dir, normalize(push), 1.0f - dist / direct));
    }
    Vec3 h(dir.x, 0, dir.z);
    const float hl = length(h);
    h = hl > 0.02f ? h / hl : Vec3(0, 0, 0);          // blast straight below / above: no sideways direction
    // Horizontal strength fades only a little when the blast is below the body (a rocket jump is mostly vertical anyway).
    const float horiz = c.knockback * out.scale * (1.0f - 0.30f * clampf(dir.y, 0.0f, 1.0f));
    // Vertical: a blast at the feet / under the body lifts the most; one level with the torso still pops the body off the ground;
    // one above the head never pushes into the floor.
    const float lift = c.verticalLaunch * out.scale * clampf(0.38f + 0.62f * dir.y, 0.0f, 1.0f);
    out.v = Vec3(h.x * horiz, lift, h.z * horiz);
    return out;
}

Vec3 applyImpulse(const Vec3& vel, const Impulse& imp, const Config& c) {
    Vec3 v = vel + imp.v;
    const float sp = length(v);
    if (sp > c.maxLaunchSpeed && sp > 1e-4f) {
        const float vy = v.y;
        const float hs = std::sqrt(v.x * v.x + v.z * v.z);
        // vertical speed keeps priority so a rocket jump never degenerates into a flat slide
        const float vyMax = std::min(std::fabs(vy), c.maxLaunchSpeed * 0.82f) * (vy < 0 ? -1.0f : 1.0f);
        const float hMax = std::sqrt(std::max(0.0f, c.maxLaunchSpeed * c.maxLaunchSpeed - vyMax * vyMax));
        const float k = hs > hMax && hs > 1e-4f ? hMax / hs : 1.0f;
        v = Vec3(v.x * k, vyMax, v.z * k);
    }
    return v;
}

// ------------------------------------------------------------------------------------------------ flight
float flightSpeedAt(float age, const Config& c) { return std::min(c.speed, c.launchSpeed + c.accel * std::max(0.0f, age)); }

void flightLaunch(Flight& f, const Vec3& muzzle, const Vec3& dir, const Vec3& inherit, const Config& c) {
    f.pos = muzzle;
    f.age = 0;
    // The shooter's own motion is added to the muzzle velocity (a strafing player throws the rocket a little sideways, like a real launch),
    // but never enough to overtake the player when running forward at full speed.
    f.vel = normalize(dir) * c.launchSpeed + inherit * 0.35f;
}

void flightStep(Flight& f, float dt, const Config& c) {
    f.age += dt;
    f.vel.y -= c.gravity * dt;
    float sp = length(f.vel);
    if (sp > 1e-4f) {
        const float target = c.speed;
        if (sp < target) sp = std::min(target, sp + c.accel * dt);
        f.vel = f.vel / length(f.vel) * sp;
    }
    f.pos += f.vel * dt;
}

// ------------------------------------------------------------------------------------------------ launched bodies
void launchBegin(Launch& l, const Vec3& vel, const Vec3& blastDir, unsigned seed, const Config& c) {
    const float hs = std::sqrt(vel.x * vel.x + vel.z * vel.z);
    const float side = (hashU(seed * 2654435761u + 17u) & 1u) ? 1.0f : -1.0f;
    const bool fresh = !l.active;
    l.active = true;
    l.seq++;
    if (fresh) l.t = 0;
    l.recover = 0;
    l.peakSpeed = std::max(l.peakSpeed * (fresh ? 0.0f : 1.0f), length(vel));
    // Roll follows the sideways component of the push, pitch the forward throw (head over heels for a big launch).
    const float sp = clampf(length(vel) / std::max(8.0f, c.maxLaunchSpeed), 0.0f, 1.0f);
    l.rollV  = side * (1.6f + 5.0f * sp) * (0.6f + 0.4f * hashf(seed + 3u));
    l.pitchV = -(1.2f + 6.5f * sp) * (hs > 3.0f ? 1.0f : 0.45f) * (0.7f + 0.3f * hashf(seed + 9u));
    l.yawV   = side * (0.8f + 2.4f * sp) * hashf(seed + 21u);
    (void)blastDir;
}

void launchUpright(Launch& l) { l.roll = l.pitch = l.rollV = l.pitchV = l.yawV = 0; }

void launchStep(Launch& l, float dt, bool grounded) {
    l.wallCooldown = std::max(0.0f, l.wallCooldown - dt);
    l.landFx = std::max(0.0f, l.landFx - dt * 2.4f);
    if (l.active) {
        l.t += dt;
        if (!grounded) {
            l.roll  += l.rollV * dt;
            l.pitch += l.pitchV * dt;
            // The tumble slows down on the way, so the body hangs readable at the apex and is never spinning wildly on touchdown.
            const float damp = std::exp(-0.9f * dt);
            l.rollV *= damp; l.pitchV *= damp; l.yawV *= damp;
        }
    } else {
        l.recover = std::max(0.0f, l.recover - dt);
    }
    if (!l.active || grounded) {
        // Settle upright with a critically damped ease (shortest way round).
        const float k = std::exp(-12.0f * dt);
        auto wrap = [](float a) { return a - 2.0f * PI * std::floor((a + PI) / (2.0f * PI)); };
        l.roll = wrap(l.roll) * k; l.pitch = wrap(l.pitch) * k;
        l.rollV *= k; l.pitchV *= k; l.yawV *= k;
        if (std::fabs(l.roll) < 1e-3f && std::fabs(l.pitch) < 1e-3f) { l.roll = l.pitch = 0; }
    }
}

float launchLand(Launch& l, float impactSpeed, const Config& c) {
    const float s = clampf((impactSpeed - 2.0f) / 16.0f, 0.0f, 1.0f);
    l.landSpeed = impactSpeed;
    l.landFx = std::max(l.landFx, 0.35f + 0.65f * s);
    l.active = false;
    l.recover = c.recoveryTime;
    return s;
}

float controlScale(const Launch& l, const Config& c) {
    if (l.active) return c.airControl;
    if (l.recover > 0.0f && c.recoveryTime > 0.0f) {
        const float u = 1.0f - clampf(l.recover / c.recoveryTime, 0.0f, 1.0f);
        return lerpf(c.recoveryControl, 1.0f, u * u * (3.0f - 2.0f * u));
    }
    return 1.0f;
}

bool launchBusy(const Launch& l) { return l.active || l.recover > 0.0f; }

float cameraRoll(const Launch& l) {
    if (!l.active && l.landFx <= 0.0f && std::fabs(l.roll) < 1e-3f) return 0.0f;
    return clampf(std::sin(l.roll) * 0.34f, -0.40f, 0.40f);
}
float cameraPitch(const Launch& l) {
    if (!l.active && l.landFx <= 0.0f && std::fabs(l.pitch) < 1e-3f) return 0.0f;
    return clampf(std::sin(l.pitch) * 0.12f, -0.14f, 0.14f);
}

float flailWeight(const Launch& l) {
    if (l.active) return clampf(l.t / 0.12f, 0.0f, 1.0f);
    return clampf(l.landFx, 0.0f, 1.0f) * 0.6f;
}

} // namespace rpg
