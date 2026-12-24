// Opt-in capture of every requested gun in one launch (no effect during normal play):
//   MW4_GUN_SWEEP="0,1,24-30"            weapon IDs and ranges
//   MW4_GUN_SWEEP_POSES="idle,ads,..."   idle ads reload reload2 fire (default: all)
//   MW4_GUN_SWEEP_OPTIC=0..3             optional sight, fitted the same way as in a loadout
// Writes sweep-w<ID>-<pose>.bmp next to the exe and one "[gunsweep]" line per image:
//   cover   % of the screen covered by gun and arms
//   core    % of the middle box (30% x 30% of the screen height) that is covered
//   centre  1 when the exact aim point is hidden
//   gap     pixels at 720p from the aim point down to the first covered pixel in the centre column (-1 = none)
#include "game.h"
#include "armory_game.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
struct Pose { const char* name; float ads, reload; bool fire; };
const Pose POSES[] = {{"idle",0,-1,false},{"ads",1,-1,false},{"reload",0,.42f,false},{"reload2",0,.70f,false},{"fire",0,-1,true}};
struct Shot { int weapon; const Pose* pose; };
struct Sweep {
    bool parsed = false, active = false, done = false;
    std::vector<Shot> shots;
    size_t at = 0;
    int frame = -30, optic = -1, saved = 0;      // the first frames let the map settle
    float cover = 0, core = 0; int centre = 0, gap = -1;
} S;

const int SETTLE = 40;     // fixed 1/60 s steps: longer than any raise or aim transition is not needed, the pose is forced

void parse() {
    S.parsed = true;
    const char* ids = std::getenv("MW4_GUN_SWEEP");
    if (!ids || !*ids) return;
    const char* poses = std::getenv("MW4_GUN_SWEEP_POSES");
    const std::string want = std::string(",") + (poses && *poses ? poses : "idle,ads,reload,reload2,fire") + ",";
    if (const char* o = std::getenv("MW4_GUN_SWEEP_OPTIC")) S.optic = std::atoi(o);
    for (const char* p = ids; *p;) {
        char* end = nullptr;
        long a = std::strtol(p, &end, 10), b = a;
        if (end == p) break;
        if (*end == '-') { p = end + 1; b = std::strtol(p, &end, 10); }
        for (long w = a; w <= b; w++) if (w >= 0 && w < WEAPON_COUNT && w != W_KATANA)
            for (const Pose& q : POSES) if (want.find(std::string(",") + q.name + ",") != std::string::npos) S.shots.push_back({(int)w, &q});
        p = *end == ',' ? end + 1 : end;
        if (p == end && *p) break;
    }
    S.active = !S.shots.empty();
    if (!S.active) logLine("[gunsweep] FAIL nothing to capture in '%s'", ids);
}
}

bool gunSweepActive() { if (!S.parsed) parse(); return S.active && !S.done; }

// Before the simulation step: put the requested gun and pose in place.
void gunSweepBegin(Game& g) {
    if (!gunSweepActive() || S.frame < 0) return;
    const Shot& s = S.shots[S.at];
    g.demo = true; g.demoStatic = true; g.openArsenalFixture = true;
    g.vm.dbgInit = true;
    g.vm.dbgAds = s.pose->ads;
    g.vm.dbgFlags = 1;
    WeaponState& w = g.weapons[s.weapon];
    if (S.frame == 0) {
        reloadCancel(g.weapons[g.curWeapon]);
        g.curWeapon = s.weapon;
        w = WeaponState();
        w.mag = WEAPONS[s.weapon].magSize; w.reserve = WEAPONS[s.weapon].maxReserve;
        if (S.optic >= 0) {
            w.armoryConfigured = true;
            w.configuration = armory::fromLegacy(s.weapon, S.optic, false, false);
            w.optic = armory::resolve(w.configuration).optic;
        }
        g.vm.dbgReload = -1; g.adsT = 0; g.scopeFade = 0; g.bloom = 0; g.vmKick = g.vmFlash = 0;
        g.player.recoilPitch = g.player.recoilYaw = 0;
        g.vm.poseValid = false;
    }
    w.switchTimer = 0;
    if (s.pose->reload >= 0) { w.mag = 0; g.vm.dbgReload = s.pose->reload; }
    if (s.pose->fire && S.frame >= SETTLE - 12) { g.vm.dbgFlags = 8; g.mouseDown[0] = true; }
}

// Right after the gun is drawn (its pass clears depth first, so every depth value below 1 belongs to the gun or arms).
void gunSweepMeasure(Game&) {
    if (!gunSweepActive() || S.frame != SETTLE) return;
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    const int w = vp[2], h = vp[3];
    std::vector<float> d((size_t)w * h, 1.f);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(vp[0], vp[1], w, h, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
    const int cx = w / 2, cy = h / 2, box = (int)(h * .15f);
    size_t all = 0, core = 0, coreN = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const bool on = d[(size_t)y * w + x] < .99999f;
        all += on;
        if (std::abs(x - cx) < box && std::abs(y - cy) < box) { coreN++; core += on; }
    }
    S.cover = 100.f * all / ((float)w * h); S.core = 100.f * core / std::max<size_t>(1, coreN);
    S.centre = d[(size_t)cy * w + cx] < .99999f;
    S.gap = -1;
    for (int y = cy; y >= 0; y--) if (d[(size_t)y * w + cx] < .99999f) { S.gap = (int)std::lround((cy - y) * 720.f / h); break; }
}

// After the frame is finished: save it and move on. Returns false when the sweep is complete.
bool gunSweepEnd(Game& g) {
    if (!gunSweepActive()) return true;
    if (S.frame == SETTLE) {
        const Shot& s = S.shots[S.at];
        char file[96]; snprintf(file, sizeof file, "sweep-w%d-%s.bmp", s.weapon, s.pose->name);
        g.saveScreenshot(file);
        const WeaponState& w = g.weapons[s.weapon];
        const bool ok = g.curWeapon == s.weapon && (s.pose->reload < 0 || w.reloading) && (!s.pose->fire || w.mag < WEAPONS[s.weapon].magSize);
        logLine("[gunsweep] %s weapon=%d pose=%s cover=%.1f core=%.1f centre=%d gap=%d scope=%.2f fov=%.1f name=%s", ok ? "PASS" : "FAIL",
                s.weapon, s.pose->name, S.cover, S.core, S.centre, S.gap, g.scopeFade, g.fovNow, WEAPONS[s.weapon].name);
        S.saved++; S.frame = 0;
        g.mouseDown[0] = g.mouseDown[1] = false;
        if (++S.at >= S.shots.size()) { S.done = true; logLine("[gunsweep] done: %d images", S.saved); return false; }
        return true;
    }
    S.frame++;
    return true;
}
