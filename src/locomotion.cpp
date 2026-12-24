#include "game.h"
#include "armory_game.h"
#include "locomotion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>
#include <windows.h>

// ---------------------------------------------------------------- state machine

const char* locoName(Loco s) {
    static const char* n[] = {"IDLE", "WALK", "RUN", "SPRINT", "TAC SPRINT", "SLIDE", "AIR", "LAND",
                              "MANTLE", "LADDER", "SWIM", "CROUCH", "CROUCH WALK", "DOWN"};
    static_assert(sizeof(n) / sizeof(n[0]) == size_t(Loco::Count), "Every locomotion state needs a name");
    return s < Loco::Count ? n[int(s)] : "?";
}

namespace {
float flat(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
struct Context { const LocoFacts& f; const LocoState& current; float speed; };
struct Rule { Loco state; bool (*when)(const Context&); };
// First match wins: the order IS the priority.
const Rule RULES[] = {
    {Loco::Down,       [](const Context& c) { return c.f.down; }},
    {Loco::Mantle,     [](const Context& c) { return c.f.mantle; }},
    {Loco::Ladder,     [](const Context& c) { return c.f.ladder; }},
    {Loco::Swim,       [](const Context& c) { return c.f.swim; }},
    {Loco::Slide,      [](const Context& c) { return c.f.slide; }},
    {Loco::Air,        [](const Context& c) { return !c.f.grounded; }},
    {Loco::TacSprint,  [](const Context& c) { return c.f.tacSprint; }},
    {Loco::Sprint,     [](const Context& c) { return c.f.sprint; }},
    {Loco::Land,       [](const Context& c) {
        if (c.current.state == Loco::Air) return c.current.vel.y < -LOCO_LAND_SPEED;
        return c.current.state == Loco::Land && c.current.stateT < LOCO_LAND_TIME; }},
    {Loco::CrouchWalk, [](const Context& c) { return c.f.crouched && c.speed > .3f; }},
    {Loco::Crouch,     [](const Context& c) { return c.f.crouched; }},
    {Loco::Idle,       [](const Context& c) { return c.speed <= .3f; }},
    {Loco::Walk,       [](const Context& c) { return c.f.walking || c.f.aiming || c.speed < 3.4f; }},
    {Loco::Run,        [](const Context&) { return true; }},
};
void enter(LocoState& s, Loco next) {
    if (next == s.state) return;
    s.prev = s.state;
    s.state = next;
    s.stateT = 0;
}
}

Loco locoSelect(const LocoFacts& f, const LocoState& current) {
    const Context c{f, current, flat(f.vel)};
    for (const auto& rule : RULES)
        if (rule.when(c)) return rule.state;
    return Loco::Idle;
}

void locoStep(LocoState& s, const LocoFacts& f, float dt) {
    s.stateT += std::max(0.f, dt);
    enter(s, locoSelect(f, s));
    const float speed = flat(f.vel);
    s.vel = f.vel;
    s.speed01 = clampf(speed / std::max(.1f, f.topSpeed), 0, 1);
    if (speed > .2f) {
        const float forward = -std::sin(f.yaw) * f.vel.x - std::cos(f.yaw) * f.vel.z;
        const float right = std::cos(f.yaw) * f.vel.x - std::sin(f.yaw) * f.vel.z;
        s.moveDir = std::atan2(right, forward);
    }
    s.stance = clampf(f.stance, 0, 1);
    s.tacCharge = clampf(f.tacCharge, 0, 1);
    s.gaitPhase = f.gaitPhase;
    s.grounded = f.grounded;
    s.actionDur = f.actionDur;
    s.from = f.from;
    s.to = f.to;
}

// ---------------------------------------------------------------- replication

void locoWrite(std::ostream& out, const LocoState& s) {
    const auto cm = [](float v) { return std::lround(clampf(v, -20000.f, 20000.f) * 100); };
    out << int(s.state) << ' ' << cm(s.stateT > 100 ? 100 : s.stateT) << ' ' << cm(s.vel.x) << ' ' << cm(s.vel.y) << ' ' << cm(s.vel.z)
        << ' ' << cm(s.speed01) << ' ' << cm(s.moveDir) << ' ' << cm(s.stance) << ' ' << cm(s.tacCharge)
        << ' ' << cm(s.gaitPhase) << ' ' << cm(s.lean) << ' ' << int(s.grounded);
    // Endpoints only exist for the two scripted actions.
    if (s.state == Loco::Mantle || s.state == Loco::Slide)
        out << ' ' << cm(s.actionDur) << ' ' << cm(s.from.x) << ' ' << cm(s.from.y) << ' ' << cm(s.from.z)
            << ' ' << cm(s.to.x) << ' ' << cm(s.to.y) << ' ' << cm(s.to.z);
}

bool locoRead(std::istream& in, LocoState& s) {
    LocoState r;
    const auto read = [&](float& v, float limit) {
        long n = 0;
        if (!(in >> n) || std::fabs(n * .01f) > limit) return false;
        v = n * .01f;
        return true;
    };
    int state = 0, grounded = 0;
    if (!(in >> state) || state < 0 || state >= int(Loco::Count)) return false;
    r.state = Loco(state);
    if (!read(r.stateT, 100.01f) || !read(r.vel.x, 200) || !read(r.vel.y, 200) || !read(r.vel.z, 200) ||
        !read(r.speed01, 1.01f) || !read(r.moveDir, 3.2f) || !read(r.stance, 1.01f) || !read(r.tacCharge, 1.01f) ||
        !read(r.gaitPhase, 6.3f) || !read(r.lean, 1.01f) || !(in >> grounded) || grounded < 0 || grounded > 1) return false;
    r.grounded = grounded != 0;
    if (r.state == Loco::Mantle || r.state == Loco::Slide)
        if (!read(r.actionDur, 20) || !read(r.from.x, 20000) || !read(r.from.y, 20000) || !read(r.from.z, 20000) ||
            !read(r.to.x, 20000) || !read(r.to.y, 20000) || !read(r.to.z, 20000)) return false;
    s = r;
    return true;
}

void locoApplySnapshot(LocoState& live, const LocoState& snapshot) {
    const Loco prev = live.state == snapshot.state ? live.prev : live.state;
    const float phase = live.gaitPhase;
    const bool same = live.state == snapshot.state;
    live = snapshot;
    live.prev = prev;
    // Soft phase sync: pull toward the sender instead of popping the feet.
    if (same) live.gaitPhase = std::fmod(phase + std::remainder(snapshot.gaitPhase - phase, 2 * PI) * .25f + 2 * PI, 2 * PI);
}

void locoAdvance(LocoState& live, float dt) {
    dt = std::max(0.f, dt);
    live.stateT += dt;
    if (live.grounded && live.state != Loco::Slide)
        live.gaitPhase = std::fmod(live.gaitPhase + flat(live.vel) * dt * 1.45f, 2 * PI);
}

// ---------------------------------------------------------------- tuning

namespace {
const char* CLASS_KEYS[LC_COUNT] = {"pistol", "smg", "shotgun", "ar", "br", "lmg", "sniper"};
struct Field { const char* key; float LocoTuning::* value; float lo, hi; };
const Field FIELDS[] = {
    {"strafe", &LocoTuning::strafe, .1f, 1.5f}, {"back", &LocoTuning::back, .1f, 1.5f}, {"slowWalk", &LocoTuning::slowWalk, .1f, 1},
    {"accel", &LocoTuning::accel, 1, 60}, {"friction", &LocoTuning::friction, 1, 40}, {"stopSpeed", &LocoTuning::stopSpeed, .1f, 8},
    {"airAccel", &LocoTuning::airAccel, 0, 40}, {"airMinSpeed", &LocoTuning::airMinSpeed, 0, 8},
    {"jumpSpeed", &LocoTuning::jumpSpeed, 1, 12}, {"jumpBuffer", &LocoTuning::jumpBuffer, 0, .3f},
    {"sprintResume", &LocoTuning::sprintResume, 0, 2},
    {"tacRecharge", &LocoTuning::tacRecharge, .1f, 60}, {"tacRechargeDelay", &LocoTuning::tacRechargeDelay, 0, 20},
    {"tacMinStart", &LocoTuning::tacMinStart, 0, 1}, {"tacDoubleTap", &LocoTuning::tacDoubleTap, .05f, 1},
    {"tacSprintOutMul", &LocoTuning::tacSprintOutMul, 1, 3},
    {"slideBoost", &LocoTuning::slideBoost, 0, 6}, {"slideMax", &LocoTuning::slideMax, 4, 20},
    {"slideTime", &LocoTuning::slideTime, .2f, 3}, {"slideMaxTime", &LocoTuning::slideMaxTime, .2f, 6},
    {"slideBrake", &LocoTuning::slideBrake, 0, 30}, {"slideDrag", &LocoTuning::slideDrag, 0, 10},
    {"slideSlope", &LocoTuning::slideSlope, 0, 40}, {"slideCooldown", &LocoTuning::slideCooldown, 0, 5},
    {"slideMinSpeed", &LocoTuning::slideMinSpeed, .5f, 1}, {"slideCancelHold", &LocoTuning::slideCancelHold, .05f, 2},
    {"crouchTime", &LocoTuning::crouchTime, .05f, 1},
    {"landMinSpeed", &LocoTuning::landMinSpeed, 1, 20}, {"landFullSpeed", &LocoTuning::landFullSpeed, 2, 40},
    {"landMaxPenalty", &LocoTuning::landMaxPenalty, 0, .9f}, {"landTime", &LocoTuning::landTime, .05f, 2},
    {"mantleHighTime", &LocoTuning::mantleHighTime, .5f, 2}, {"vaultMinTime", &LocoTuning::vaultMinTime, .2f, 1},
    {"vaultMaxTime", &LocoTuning::vaultMaxTime, .2f, 1.2f},
    {"infected/walk", &LocoTuning::infectedWalk, .5f, 12}, {"infected/sprint", &LocoTuning::infectedSprint, .5f, 14},
    {"infected/ads", &LocoTuning::infectedAds, .5f, 12}, {"infected/crouch", &LocoTuning::infectedCrouch, .5f, 12},
    {"infected/slowWalk", &LocoTuning::infectedSlowWalk, .5f, 12},
};
struct ProfileField { const char* key; float LocoProfile::* value; float lo, hi; };
const ProfileField PROFILE_FIELDS[] = {
    {"walk", &LocoProfile::walk, .5f, 12}, {"sprint", &LocoProfile::sprint, .5f, 14}, {"tac", &LocoProfile::tac, .5f, 16},
    {"ads", &LocoProfile::ads, .5f, 12}, {"crouch", &LocoProfile::crouch, .5f, 12},
    {"tacTime", &LocoProfile::tacTime, 0, 30}, {"sprintOutScale", &LocoProfile::sprintOutScale, .1f, 5},
};

int defaultClass(int weapon) {
    switch (weapon) {   // battle rifles and marksman rifles sit between assault rifles and LMGs
        case W_ATLAS: case W_GARAND: case W_FRONTIER: case W_ARSENAL_AR_08: case W_ARSENAL_SR_04:
        case W_ARSENAL_SR_05: case W_ARSENAL_SP_04: case W_EXP_IRONWOLF: case W_EXP_LANCER: case W_EXP_SENTINEL:
        case W_HELION:
            return LC_BR;
        default: break;
    }
    const auto* meta = armory::weaponMeta(weapon);
    if (!meta) return LC_AR;
    switch (meta->category) {
        case armory::SMG: return LC_SMG;
        case armory::LMG: return LC_LMG;
        case armory::SNIPER: case armory::LAUNCHER: return LC_SNIPER;
        case armory::SHOTGUN: return LC_SHOTGUN;
        case armory::PISTOL: case armory::MELEE: return LC_PISTOL;
        default: return LC_AR;
    }
}

// Minimal JSON reader: nested objects of numbers and strings, flattened to "a/b/c".
struct Pair { std::string path, text; bool number; };
struct Reader {
    const char* p;
    std::vector<Pair>& out;
    std::string error;
    void space() { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p; }
    bool fail(const char* why) { if (error.empty()) error = why; return false; }
    bool string(std::string& s) {
        space();
        if (*p != '"') return fail("string expected");
        for (++p; *p && *p != '"'; ++p) { if (*p == '\\' && p[1]) ++p; s += *p; }
        if (*p != '"') return fail("unterminated string");
        ++p;
        return true;
    }
    bool object(const std::string& prefix, int depth) {
        space();
        if (*p != '{' || depth > 4) return fail("object expected");
        ++p; space();
        if (*p == '}') { ++p; return true; }
        for (;;) {
            std::string key;
            if (!string(key)) return false;
            space();
            if (*p++ != ':') return fail("':' expected");
            space();
            const std::string path = prefix.empty() ? key : prefix + "/" + key;
            if (*p == '{') { if (!object(path, depth + 1)) return false; }
            else if (*p == '"') { std::string v; if (!string(v)) return false; out.push_back({path, v, false}); }
            else {
                char* end = nullptr;
                const double v = std::strtod(p, &end);
                if (end == p || !std::isfinite(v)) return fail("number expected");
                out.push_back({path, std::string(p, (const char*)end), true});
                p = end;
            }
            space();
            if (*p == ',') { ++p; continue; }
            if (*p == '}') { ++p; return true; }
            return fail("',' or '}' expected");
        }
    }
};

LocoTuning g_loco;
bool g_locoLoaded = false;

void resolveWeapons(LocoTuning& t) {
    for (int w = 0; w < WEAPON_COUNT; w++) t.weapon[w] = t.cls[defaultClass(w)];
}
bool applyProfileField(LocoProfile& p, const std::string& key, float v) {
    for (const auto& f : PROFILE_FIELDS)
        if (key == f.key) { p.*f.value = clampf(v, f.lo, f.hi); return true; }
    return false;
}
}

bool tuningReadJson(const std::string& json, std::vector<std::pair<std::string, std::string>>& out, std::string* error) {
    std::vector<Pair> pairs;
    Reader reader{json.c_str(), pairs, {}};
    if (json.compare(0, 3, "\xEF\xBB\xBF") == 0) reader.p += 3;
    bool ok = reader.object("", 0);
    if (ok) { reader.space(); if (*reader.p) ok = reader.fail("text after the closing brace"); }
    if (!ok) { if (error) *error = reader.error; return false; }
    for (const auto& kv : pairs) out.push_back({kv.path, kv.text});
    return true;
}

LocoTuning locoDefaultTuning() {
    LocoTuning t;
    //                          class        walk  sprint tac   ads   crouch tacT  sprintOut
    t.cls[LC_PISTOL]  = {LC_PISTOL,  5.9f, 6.8f, 8.3f, 3.6f, 2.9f, 5.0f, 1.1f};
    t.cls[LC_SMG]     = {LC_SMG,     5.7f, 6.6f, 8.1f, 3.3f, 2.8f, 4.5f, 1.5f};
    t.cls[LC_SHOTGUN] = {LC_SHOTGUN, 5.5f, 6.4f, 7.8f, 3.0f, 2.7f, 4.0f, 1.3f};
    t.cls[LC_AR]      = {LC_AR,      5.3f, 6.3f, 7.6f, 2.8f, 2.6f, 4.0f, 1.6f};
    t.cls[LC_BR]      = {LC_BR,      5.1f, 6.1f, 7.3f, 2.6f, 2.5f, 3.5f, 1.5f};
    t.cls[LC_LMG]     = {LC_LMG,     4.8f, 5.8f, 6.9f, 2.3f, 2.3f, 2.5f, 1.4f};
    t.cls[LC_SNIPER]  = {LC_SNIPER,  4.9f, 5.9f, 7.0f, 2.2f, 2.4f, 3.0f, 1.1f};
    resolveWeapons(t);
    return t;
}

bool locoParseTuning(const std::string& json, LocoTuning& t, std::string* error) {
    std::vector<Pair> pairs;
    Reader reader{json.c_str(), pairs, {}};
    if (json.compare(0, 3, "\xEF\xBB\xBF") == 0) reader.p += 3;
    bool ok = reader.object("", 0);
    if (ok) { reader.space(); if (*reader.p) ok = reader.fail("text after the closing brace"); }
    if (!ok) { if (error) *error = reader.error; return false; }
    LocoTuning r = t;
    const auto unknown = [](const std::string& path) { logLine("movement.json: unknown key '%s' ignored", path.c_str()); };
    const auto comment = [](const std::string& path) { return path.find("_comment") != std::string::npos; };
    for (const auto& kv : pairs) {          // globals and classes first, so weapon rows inherit the edited class
        if (comment(kv.path) || kv.path.compare(0, 8, "weapons/") == 0) continue;
        const float v = (float)std::atof(kv.text.c_str());
        if (kv.path.compare(0, 8, "classes/") == 0) {
            const size_t cut = kv.path.find('/', 8);
            const std::string name = kv.path.substr(8, cut == std::string::npos ? std::string::npos : cut - 8);
            int cls = 0;
            while (cls < LC_COUNT && name != CLASS_KEYS[cls]) ++cls;
            if (cls == LC_COUNT || cut == std::string::npos || !kv.number || !applyProfileField(r.cls[cls], kv.path.substr(cut + 1), v)) unknown(kv.path);
            continue;
        }
        bool found = false;
        for (const auto& f : FIELDS)
            if (kv.path == f.key && kv.number) { r.*f.value = clampf(v, f.lo, f.hi); found = true; break; }
        if (!found) unknown(kv.path);
    }
    resolveWeapons(r);
    // "class" rows before field rows: moving a gun to another class must not wipe its own overrides.
    for (int pass = 0; pass < 2; pass++)
        for (const auto& kv : pairs) {
            if (comment(kv.path) || kv.path.compare(0, 8, "weapons/") != 0) continue;
            const size_t cut = kv.path.rfind('/');
            const std::string name = kv.path.substr(8, cut > 8 ? cut - 8 : 0), key = kv.path.substr(cut + 1);
            int w = 0;
            while (w < WEAPON_COUNT && name != WEAPON_SHORT[w]) ++w;
            if (w == WEAPON_COUNT) { if (!pass) unknown(kv.path); continue; }
            if (key == "class") {
                if (pass) continue;
                for (int cls = 0; cls < LC_COUNT; cls++)
                    if (kv.text == CLASS_KEYS[cls]) r.weapon[w] = r.cls[cls];
            } else if (pass && (!kv.number || !applyProfileField(r.weapon[w], key, (float)std::atof(kv.text.c_str())))) unknown(kv.path);
        }
    t = r;
    return true;
}

std::string locoTuningPath() {
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0; else path[0] = 0;
    return std::string(path) + "assets\\tuning\\movement.json";
}

bool locoReloadTuning() {
    if (!g_locoLoaded) { g_loco = locoDefaultTuning(); g_locoLoaded = true; }
    const std::string path = locoTuningPath();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { logLine("movement.json: not found, using built-in values"); return false; }
    std::string text;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, n);
    fclose(f);
    LocoTuning next = locoDefaultTuning();      // a removed key returns to its default
    std::string error;
    if (!locoParseTuning(text, next, &error)) { logLine("movement.json: %s - keeping the previous values", error.c_str()); return false; }
    g_loco = next;
    logLine("movement.json: loaded");
    return true;
}

const LocoTuning& locoTuning() {
    if (!g_locoLoaded) locoReloadTuning();
    return g_loco;
}
int locoClassOf(int weapon) { return locoProfile(weapon).cls; }
const LocoProfile& locoProfile(int weapon) { return locoTuning().weapon[clampInt(weapon, 0, WEAPON_COUNT - 1)]; }

// ---------------------------------------------------------------- pure movement rules

float locoDirScale(float ix, float iz, const LocoTuning& t) {
    const float n = ix * ix + iz * iz;
    if (n < 1e-6f) return 1;
    return (ix * ix * t.strafe + iz * iz * (iz > 0 ? 1.f : t.back)) / n;
}

void locoAirControl(Vec3& vel, const Vec3& wishDir, float wishSpeed, float dt, const LocoTuning& t) {
    if (wishSpeed <= 0 || (wishDir.x == 0 && wishDir.z == 0)) return;
    const float before = flat(vel);
    vel.x += wishDir.x * t.airAccel * dt;
    vel.z += wishDir.z * t.airAccel * dt;
    const float after = flat(vel), cap = std::max(before, std::min(t.airMinSpeed, wishSpeed));
    if (after > cap && after > 0) { vel.x *= cap / after; vel.z *= cap / after; }
}

float locoSlideSpeed(float speed, float slope, float dt, const LocoTuning& t) {
    const float decel = t.slideBrake + t.slideDrag * speed + t.slideSlope * clampf(slope, -.7f, .7f);
    return clampf(speed - decel * dt, 0.f, t.slideMax);
}

void locoMantleCurve(int kind, float t, float& yv, float& hv) {
    const auto sm = [](float x) { x = clampf(x, 0.f, 1.f); return x * x * x * (x * (x * 6.f - 15.f) + 10.f); };   // no velocity jump at either end
    if (kind == MK_HIGH) {       // two stages: reach and hang, then press up and over
        yv = .55f * sm(t / .40f) + .45f * sm((t - .46f) / .32f);
        hv = sm((t - .70f) / .30f);
    } else if (kind == MK_VAULT) {   // yv is the lift over the obstacle here, not progress
        yv = sm(t / .32f) * (1 - sm((t - .68f) / .32f));
        hv = clampf(t, 0.f, 1.f);
    } else {                     // climb first, then pull over
        yv = sm(t / .62f);
        hv = sm((t - .30f) / .70f);
    }
}

float locoLandPenalty(float impact, const LocoTuning& t) {
    return t.landMaxPenalty * clampf((impact - t.landMinSpeed) / std::max(.1f, t.landFullSpeed - t.landMinSpeed), 0.f, 1.f);
}

bool locoTacStep(LocoControl& c, bool allowed, float tacTime, float dt, const LocoTuning& t) {
    const bool on = c.tacWanted && allowed && tacTime > 0 && (c.tacActive ? c.tacCharge > 0 : c.tacCharge >= t.tacMinStart);
    c.tacActive = on;
    if (on) {
        c.tacCharge = std::max(0.f, c.tacCharge - dt / tacTime);
        c.tacRestT = t.tacRechargeDelay;
        if (c.tacCharge <= 0) c.tacWanted = false;       // spent: a new press is needed
    } else if (c.tacRestT > 0) c.tacRestT = std::max(0.f, c.tacRestT - dt);
    else c.tacCharge = std::min(1.f, c.tacCharge + dt / t.tacRecharge);
    return on;
}

// ---------------------------------------------------------------- Game glue

bool Game::modernMotion() const {
    // Rocket Riot / Knockout and the infected bodies keep their own physics; MW4_LEGACY_MOTION is the rollback.
    return refinedMotionEnabled() && !rocketArenaOn() && !(infectionOn() && infectionInfected(pvpLocalId())&&!infectionShapeHuman(pvpLocalId()));
}

float Game::sprintOutDelay(const WeaponState& state, int weapon, bool fromTac) const {
    const float base = weaponSprintFireDelay(state, weapon);
    if (!modernMotion()) return base;
    return base * locoProfile(weapon).sprintOutScale * (fromTac ? locoTuning().tacSprintOutMul : 1.f);
}

void Game::updateLocoState(float dt) {
    const LocoControl& m = player.motion;
    LocoFacts f;
    const auto* hp = huntOn() ? hunt.find(pvpLocalId()) : nullptr;
    f.down = state == ST_DEAD || player.health <= 0 || (hp && hp->status == HUNT_DOWNED);
    f.mantle = player.mantleT > 0;
    f.ladder = trav.onLadder >= 0;
    const auto* water = trav.waterAt(player.pos);
    f.swim = water && water->surfaceY - player.pos.y >= Traversal::SWIM_DEPTH;
    f.slide = player.slideT > 0;
    f.grounded = player.onGround;
    f.sprint = player.sprinting;
    f.tacSprint = player.sprinting && m.tacActive;
    f.crouched = player.crouched;
    f.walking = player.walking;
    f.aiming = aiming;
    f.vel = player.vel;
    f.yaw = player.yaw;
    f.stance = (1.70f - player.eye) / (1.70f - 1.12f);
    f.tacCharge = m.tacCharge;
    f.gaitPhase = std::fmod(player.bobPhase, 2 * PI);
    f.topSpeed = locoProfile(curWeapon).tac;
    if (f.mantle) { f.actionDur = player.mantleDur; f.from = player.mantleFrom; f.to = player.mantleTo; }
    else if (f.slide) {
        f.actionDur = locoTuning().slideTime;
        if (player.loco.state == Loco::Slide) { f.from = player.loco.from; f.to = player.loco.to; }
        else { f.from = player.pos; f.to = player.vel; }
    }
    locoStep(player.loco, f, dt);
}
