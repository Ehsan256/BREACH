#include "game.h"
#include "armory_game.h"
#include "handling_graph.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace hg {

const char* const CLASS_NAMES[CLASS_COUNT] = {"pistol", "smg", "shotgun", "ar", "br", "lmg", "sniper", "launcher", "melee"};

bool enabled() {
    static const bool on = std::getenv("MW4_LEGACY_HANDLING") == nullptr;
    return on && refinedMotionEnabled();
}

Quat fromRotationVector(const Vec3& v) {
    const float angle = length(v);
    if (angle < 1e-6f) return {};
    const float s = std::sin(angle * .5f) / angle;
    return {std::cos(angle * .5f), v.x * s, v.y * s, v.z * s};
}
Mat4 toMatrix(const Quat& q) {
    Mat4 r;
    r.m[0] = 1 - 2 * (q.y * q.y + q.z * q.z); r.m[1] = 2 * (q.x * q.y + q.w * q.z);     r.m[2] = 2 * (q.x * q.z - q.w * q.y);
    r.m[4] = 2 * (q.x * q.y - q.w * q.z);     r.m[5] = 1 - 2 * (q.x * q.x + q.z * q.z); r.m[6] = 2 * (q.y * q.z + q.w * q.x);
    r.m[8] = 2 * (q.x * q.z + q.w * q.y);     r.m[9] = 2 * (q.y * q.z - q.w * q.x);     r.m[10] = 1 - 2 * (q.x * q.x + q.y * q.y);
    return r;
}

// ---------------------------------------------------------------- pose data

namespace {
const char* STATE_KEYS[STATE_COUNT] = {"idle", "walk", "run", "sprint", "tacSprint", "slide", "air", "land", "mantle", "ladder",
                                       "swim", "crouch", "crouchWalk", "down", "ready", "bash"};
const char* CHANNEL_KEYS[CHANNELS] = {"x", "y", "z", "rx", "ry", "rz", "release", "hx", "hy", "hz"};

// The rifle table every class file is applied over, so a missing file or key still plays.
PoseSet basePoses() {
    PoseSet p;
    auto set = [](Entry& e, float x, float y, float z, float rx, float ry, float rz, float blend) {
        e.v[CX] = x; e.v[CY] = y; e.v[CZ] = z; e.v[CRX] = deg2rad(rx); e.v[CRY] = deg2rad(ry); e.v[CRZ] = deg2rad(rz); e.blend = blend;
    };
    set(p.state[SPRINT], .015f, -.025f, .060f, -9.2f, 5.7f, -24.1f, .22f);
    set(p.state[TAC_SPRINT], .020f, -.040f, .050f, 48, 8, -14, .26f);
    p.state[TAC_SPRINT].v[RELEASE] = 1; p.state[TAC_SPRINT].swing = 1; p.state[TAC_SPRINT].flip = deg2rad(-22);
    set(p.state[SLIDE], 0, -.045f, .025f, 2, 3, -11, .16f);
    set(p.state[AIR], 0, -.012f, .008f, -2.5f, 0, -2, .18f);
    set(p.state[LAND], 0, -.022f, .010f, -3.5f, 0, 1.5f, .08f);
    set(p.state[MANTLE], .070f, -.100f, .060f, -16, 14, -22, .14f);
    p.state[MANTLE].v[RELEASE] = 1;
    set(p.state[LADDER], .060f, -.150f, .060f, -24, 18, -28, .22f);
    p.state[LADDER].v[RELEASE] = 1; p.state[LADDER].v[HX] = -.17f; p.state[LADDER].v[HY] = -.10f; p.state[LADDER].v[HZ] = -.46f;
    set(p.state[SWIM], .030f, -.110f, .030f, -10, 8, -16, .30f);
    set(p.state[CROUCH], -.006f, -.006f, 0, 0, 0, -3.5f, .20f);
    set(p.state[CROUCH_WALK], -.008f, -.010f, .004f, -1, 0, -4.5f, .20f);
    set(p.state[DOWN], 0, -.050f, .010f, -4, 0, 6, .30f);
    p.state[READY].blend = .18f;
    p.state[BASH].blend = .08f;
    p.mantleHigh = p.state[MANTLE];
    set(p.mantleHigh, .090f, -.170f, .080f, -28, 20, -30, .16f);
    p.vault = p.state[MANTLE];
    set(p.vault, .040f, -.060f, .040f, -8, 10, -26, .10f);
    p.draw = {.10f, -.42f, 0, deg2rad(46), deg2rad(-11.5f), deg2rad(20)};
    p.holster = {.07f, -.64f, .06f, deg2rad(11.5f), 0, 0};
    p.bashWind = {.05f, .02f, .10f, deg2rad(8), deg2rad(-14), deg2rad(-18)};
    p.bashStrike = {-.12f, .02f, -.17f, deg2rad(-6), deg2rad(34), deg2rad(30)};
    p.gunBash = 1;
    return p;
}

bool setField(Entry& e, const std::string& key, float v) {
    for (int c = 0; c < CHANNELS; c++)
        if (key == CHANNEL_KEYS[c]) {
            if (c >= CRX && c <= CRZ) v = deg2rad(clampf(v, -120, 120));
            else v = clampf(v, c == RELEASE ? 0.f : -.8f, c == RELEASE ? 1.f : .8f);
            e.v[c] = v;
            return true;
        }
    if (key == "blend") { e.blend = clampf(v, .02f, 1.f); return true; }
    if (key == "swing") { e.swing = clampf(v, 0, 2); return true; }
    if (key == "flip") { e.flip = deg2rad(clampf(v, -90, 90)); return true; }
    return false;
}
bool setMotion(Motion& m, const std::string& key, float v) {
    float* value = key == "x" ? &m.x : key == "y" ? &m.y : key == "z" ? &m.z : nullptr;
    if (value) { *value = clampf(v, -1, 1); return true; }
    value = key == "rx" ? &m.rx : key == "ry" ? &m.ry : key == "rz" ? &m.rz : nullptr;
    if (value) { *value = deg2rad(clampf(v, -150, 150)); return true; }
    return false;
}
bool apply(PoseSet& set, const std::string& path, float v) {
    if (path == "gunBash") { set.gunBash = v; return true; }
    const size_t cut = path.find('/');
    if (cut == std::string::npos) return false;
    const std::string group = path.substr(0, cut), key = path.substr(cut + 1);
    for (int s = 0; s < STATE_COUNT; s++)
        if (group == STATE_KEYS[s]) return setField(set.state[s], key, v);
    if (group == "mantleHigh") return setField(set.mantleHigh, key, v);
    if (group == "vault") return setField(set.vault, key, v);
    if (group == "draw") return setMotion(set.draw, key, v);
    if (group == "holster") return setMotion(set.holster, key, v);
    if (group == "bashWind") return setMotion(set.bashWind, key, v);
    if (group == "bashStrike") return setMotion(set.bashStrike, key, v);
    return false;
}

PoseSet g_weapon[WEAPON_COUNT];
bool g_loaded = false;
}

bool parse(const std::string& json, PoseSet& set, int weapon, std::string* error, int* unknown) {
    std::vector<std::pair<std::string, std::string>> pairs;
    if (!tuningReadJson(json, pairs, error)) return false;
    PoseSet result = set;
    const std::string own = weapon >= 0 && weapon < WEAPON_COUNT ? std::string("weapons/") + WEAPON_SHORT[weapon] + "/" : std::string();
    for (int pass = 0; pass < 2; pass++)          // class values first, then this weapon's overrides
        for (const auto& kv : pairs) {
            if (kv.first.find("_comment") != std::string::npos) continue;
            const bool row = kv.first.compare(0, 8, "weapons/") == 0;
            if (row != (pass == 1)) continue;
            std::string path = kv.first;
            if (row) {
                if (own.empty() || path.compare(0, own.size(), own) != 0) continue;
                path = path.substr(own.size());
            }
            if (!apply(result, path, (float)std::atof(kv.second.c_str())) && unknown) ++*unknown;
        }
    set = result;
    return true;
}

int classOf(int weapon) {
    if (const auto* meta = armory::weaponMeta(weapon)) {
        if (meta->category == armory::LAUNCHER) return LAUNCHER;
        if (meta->category == armory::MELEE) return MELEE;
    }
    static_assert(int(SNIPER) == int(LC_SNIPER), "handling classes extend the movement classes");
    return locoClassOf(weapon);
}

std::string folder() {
    const std::string path = locoTuningPath();                  // <exe>\assets\tuning\movement.json
    return path.substr(0, path.find_last_of('\\') + 1) + "handling\\";
}

bool reload() {
    std::string text[CLASS_COUNT];
    bool ok = true;
    for (int c = 0; c < CLASS_COUNT; c++) {
        const std::string path = folder() + CLASS_NAMES[c] + ".json";
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) { logLine("handling/%s.json: not found, using built-in values", CLASS_NAMES[c]); ok = false; continue; }
        char buf[4096];
        for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) text[c].append(buf, n);
        fclose(f);
        PoseSet probe = basePoses();
        std::string error;
        int unknown = 0;
        if (!parse(text[c], probe, -1, &error, &unknown)) { logLine("handling/%s.json: %s", CLASS_NAMES[c], error.c_str()); text[c].clear(); ok = false; }
        else if (unknown) { logLine("handling/%s.json: %d unknown keys ignored", CLASS_NAMES[c], unknown); ok = false; }
    }
    for (int w = 0; w < WEAPON_COUNT; w++) {
        g_weapon[w] = basePoses();
        const std::string& json = text[classOf(w)];
        if (!json.empty()) parse(json, g_weapon[w], w);
    }
    g_loaded = true;
    return ok;
}

const PoseSet& poses(int weapon) {
    if (!g_loaded) reload();
    return g_weapon[clampInt(weapon, 0, WEAPON_COUNT - 1)];
}

// ---------------------------------------------------------------- inertialization

void Decay::start(float offset, float velocity, float time) {
    *this = Decay();
    const float sign = offset < 0 ? -1.f : 1.f;
    const float x = std::fabs(offset), v = std::min(0.f, velocity * sign);     // never let the offset grow after the interrupt
    if (x < 1e-6f || time <= 0) return;
    float t = time;
    if (v < 0) t = std::min(t, -5 * x / v);
    if (t < 1e-4f) return;
    const float accel = std::max(0.f, (-8 * v * t - 20 * x) / (t * t));
    const float t3 = t * t * t;
    a = sign * -(accel * t * t + 6 * v * t + 12 * x) / (2 * t3 * t * t);
    b = sign * (3 * accel * t * t + 16 * v * t + 30 * x) / (2 * t3 * t);
    c = sign * -(3 * accel * t * t + 12 * v * t + 20 * x) / (2 * t3);
    halfAccel = sign * accel * .5f;
    v0 = sign * v;
    x0 = sign * x;
    duration = t;
}
float Decay::at(float t) const {
    if (t >= duration) return 0;
    return ((((a * t + b) * t + c) * t + halfAccel) * t + v0) * t + x0;
}

// ---------------------------------------------------------------- graph

State select(const Facts& f) {
    if (f.loco == Loco::Down) return DOWN;
    if (f.loco == Loco::Mantle) return MANTLE;
    if (f.bash) return BASH;
    const bool carry = f.loco == Loco::Sprint || f.loco == Loco::TacSprint || f.loco == Loco::Ladder || f.loco == Loco::Swim;
    if (carry && f.action) return READY;
    return State(int(f.loco) < int(Loco::Count) ? int(f.loco) : IDLE);
}

namespace {
float smooth(float x) { x = clampf(x, 0, 1); return x * x * (3 - 2 * x); }

const Entry& entryFor(const PoseSet& set, State state, int mantleKind) {
    if (state == MANTLE && mantleKind == MK_HIGH) return set.mantleHigh;
    if (state == MANTLE && mantleKind == MK_VAULT) return set.vault;
    return set.state[state];
}

void target(const PoseSet& set, const Facts& f, State state, float age, float (&v)[CHANNELS]) {
    const Entry& e = entryFor(set, state, f.mantleKind);
    std::memcpy(v, e.v, sizeof(v));
    float amount = 1;
    if (state == SPRINT || state == TAC_SPRINT || state == CROUCH_WALK) amount = clampf(f.speed, 0, 1);
    if (state == LAND) amount = std::sin(PI * clampf(f.locoTime / LOCO_LAND_TIME, 0, 1));
    if (state == MANTLE) amount = smooth(f.actionU / .18f) * (1 - smooth((f.actionU - .78f) / .22f));
    for (int c = CX; c <= CRZ; c++) v[c] *= amount;
    if (state == TAC_SPRINT) {
        v[RELEASE] *= amount;
        const float stride = std::sin(f.gaitPhase), step = std::sin(f.gaitPhase * 2);
        v[CY] += .012f * step * e.swing * amount;
        v[CRZ] += .05f * stride * e.swing * amount;
        v[HY] += .045f * stride * e.swing;
        v[HZ] += .085f * stride * e.swing;
        const float u = age / .34f;
        if (u < 1) { const float s = std::sin(PI * u); v[CRZ] += e.flip * s * s * amount; }
    }
    if (state == MANTLE) {
        v[RELEASE] *= smooth(f.actionU / .12f) * (1 - smooth((f.actionU - .82f) / .18f));
        if (f.hasLedge) { v[HX] = f.ledge.x; v[HY] = f.ledge.y; v[HZ] = f.ledge.z; }
    }
    if (state == LADDER) {
        v[HY] += .09f * std::sin(f.climb * 6.f);
        v[CY] -= .010f * std::sin(f.climb * 6.f);
    }
    if (state == BASH) {
        const float u = clampf(f.actionU, 0, 1);
        const float wind = u < .22f ? smooth(u / .22f) : 1 - smooth((u - .22f) / .22f);
        const float strike = smooth((u - .24f) / .22f) * (1 - smooth((u - .56f) / .44f));
        const Motion& w = set.bashWind;
        const Motion& s = set.bashStrike;
        v[CX] = w.x * wind + s.x * strike; v[CY] = w.y * wind + s.y * strike; v[CZ] = w.z * wind + s.z * strike;
        v[CRX] = w.rx * wind + s.rx * strike; v[CRY] = w.ry * wind + s.ry * strike; v[CRZ] = w.rz * wind + s.rz * strike;
    }
    if (f.reloading) v[RELEASE] = 0;        // the reload owns the support hand
}
}

Output step(Graph& g, const PoseSet& set, const Facts& f, float dt) {
    dt = std::max(0.f, dt);
    const State next = select(f);
    const int kind = next == MANTLE ? f.mantleKind : 0;
    float v[CHANNELS];
    const bool changed = g.valid && (next != g.state || kind != g.kind);
    if (!g.valid || changed) g.age = 0;
    else g.age += dt;
    target(set, f, next, g.age, v);
    if (!g.valid) {
        for (auto& d : g.decay) d = Decay();
        g.decayAge = 0;
    } else if (changed) {
        float blend = entryFor(set, next, kind).blend;
        if (next == READY) blend = std::min(blend, std::max(.05f, f.readyTime));
        for (int c = 0; c < CHANNELS; c++) g.decay[c].start(g.out[c] - v[c], g.rate[c], blend);
        g.decayAge = 0;
    }
    g.decayAge += dt;
    for (int c = 0; c < CHANNELS; c++) {
        float value = v[c] + g.decay[c].at(g.decayAge);
        if (c == RELEASE) value = clampf(value, 0, 1);
        if (!g.valid) g.rate[c] = 0;
        else if (dt > 1e-5f) g.rate[c] = (value - g.out[c]) / dt;
        g.out[c] = value;
    }
    g.state = next;
    g.kind = kind;
    g.valid = true;
    Output o;
    o.pose.pos = {g.out[CX], g.out[CY], g.out[CZ]};
    o.pose.rot = fromRotationVector({g.out[CRX], g.out[CRY], g.out[CRZ]});
    o.release = f.reloading ? 0.f : g.out[RELEASE];
    o.hand = {g.out[HX], g.out[HY], g.out[HZ]};
    return o;
}

// ---------------------------------------------------------------- procedural layers

LayerOutput layers(const LayerInput& in) {
    LayerOutput o;
    Vec3 &pos = o.pos, &rot = o.rot;

    // stance breathing
    const float breath = (1.0f - in.ads * (in.refined ? .95f : .85f)) * in.strength * (1 - .45f * in.stance) * (1 + .8f * in.exertion);
    pos.x += std::sin(in.time * 1.15f) * 0.0016f * breath;
    pos.y += std::sin(in.time * 1.70f) * 0.0022f * breath;
    rot.z += std::sin(in.time * 0.9f) * 0.004f * breath;

    // walk bob on the footstep phase
    const float bob = in.bobAmp * (1.0f - 0.9f * in.ads) * in.strength;
    pos.x += std::cos(in.bobPhase) * 0.009f * bob;
    pos.y += std::sin(in.bobPhase * 2.0f) * 0.012f * bob;
    rot.z += std::cos(in.bobPhase) * 0.012f * bob;
    rot.x += std::sin(in.bobPhase * 2.0f) * 0.008f * bob;

    // A figure-eight shoulder swing, with a smaller recoil of the arms at each planted foot.
    // Heavy weapons stay closer to the chest; pistols and the SMG move more freely.
    const float run = in.sprint * in.bobAmp * (1.0f - in.reload) * clampf(.85f / in.mass, .55f, 1.10f) * in.strength;
    const float stride = in.bobPhase;
    const float sway = std::cos(stride), bounce = std::sin(stride * 2.0f);
    const float plant = std::pow(.5f - .5f * std::sin(stride * 2.0f), 3.0f);
    pos.x += sway * .017f * run;
    pos.y += (bounce * .012f - plant * .006f) * run;
    pos.z += (std::sin(stride * 2.0f + .55f) * .011f + plant * .005f) * run;
    rot.x += (bounce * .015f - plant * .010f) * run;
    rot.y += sway * .020f * run;
    rot.z += std::sin(stride) * .027f * run;

    // Momentum lags into a turn and tips forward slightly when braking, without moving the aim.
    const float travel = (1.0f - in.ads) * (1.0f - .85f * in.reload) * in.strength;
    pos.z += clampf(in.moveForwardRate, -3.0f, 3.0f) * .004f * travel;
    rot.x -= in.moveForward * .025f * travel;
    rot.z -= in.moveSide * .035f * travel;

    // look sway pivots about the firing hand; the landing kick drops the whole gun
    pos.x += in.swayX * in.strength;
    pos.y += (in.swayY + in.landY) * in.strength;
    const Vec3 lag(in.swayRX * in.strength, in.swayRY * in.strength, -in.swayX * 1.2f * in.strength);
    if (in.pivotSway) o.pivot += lag; else rot += lag;
    rot.x += in.landRate * -0.004f * in.strength;

    // recoil
    pos.z += in.kickZ;
    rot.x += in.kickRX + in.recoilPitch * 0.10f * (1.0f - in.ads);
    rot.y += in.kickRY;
    rot.z += in.kickRZ;
    return o;
}

}
