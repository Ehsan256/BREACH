// water.cpp - swimming in deep water volumes (Traversal::waters with surfaceY - floorY >= 1.3), splash fx and the headless checks (--traveltest).
// Called from Game::updateTraversal (traversal.cpp) when no ladder takes over. Shallow water (wading) stays the speed multiplier in traversal.cpp.
#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "traversal.h"
#include "collision.h"
#include "settings.h"

namespace {
const float PR = 0.36f, HULL_STAND = 1.80f;   // = game_update.cpp's player radius / hull
struct SwimState {
    bool swimming = false;
    bool wasWet = false;
    float air = 1.0f;          // 1 = full lungs
    float drownTick = 0.0f;
    float strokeT = 0.0f;
    int splashes = 0;          // test counter
};
SwimState g_sw;
const float SWIM_AIR_SECONDS = 20.0f;
const float SWIM_SPEED = 3.0f, SWIM_SPRINT = 4.4f, SWIM_VERT = 2.0f;
const float FLOAT_BELOW_SURFACE = 1.3f;   // feet this far below the surface: eye (1.7) sits 0.4 m above it
const float DROWN_DPS = 12.0f;
}

float swimAirFraction() { return g_sw.air; }
bool swimIsSwimming() { return g_sw.swimming; }
int swimSplashCount() { return g_sw.splashes; }
void swimReset() { g_sw = SwimState(); }

static void splashFx(Game& g, const Vec3& p, float strength) {
    g_sw.splashes++;
    int n = strength > 0.6f ? 5 : 2;
    for (int i = 0; i < n; i++) {
        float a = (float)i / n * 6.2832f;
        g.addImpact(Vec3(p.x + std::cos(a) * 0.25f, p.y, p.z + std::sin(a) * 0.25f), Vec3(0, 1, 0), false);
    }
    if (!g.mute) g.audio.play(SND_LAND, 0.35f + 0.3f * strength, 0.0f, 1.6f - 0.3f * strength);
}

// returns true when the swim step has taken over the player's movement this frame
bool waterSwim(Game& g, float dt, float iz, bool crouch, bool jumpPressed) {
    Traversal& T = g.trav;
    PlayerState& P = g.player;
    if (T.waters.empty()) { g_sw.swimming = false; return false; }
    const WaterPlane* w = T.waterAt(P.pos);
    bool deepWater = w && (w->surfaceY - w->floorY) >= Traversal::SWIM_DEPTH + 0.3f;
    // splash on crossing the surface (entering from above with some speed, or leaving)
    bool wet = w != nullptr;
    if (wet != g_sw.wasWet) {
        float sp = std::min(1.0f, std::fabs(P.vel.y) / 8.0f + 0.2f);
        const WaterPlane* ref = w;
        if (!ref) for (const WaterPlane& q : T.waters) if (P.pos.x >= q.x0 && P.pos.x <= q.x1 && P.pos.z >= q.z0 && P.pos.z <= q.z1) { ref = &q; break; }
        if (ref) splashFx(g, Vec3(P.pos.x, ref->surfaceY, P.pos.z), sp);
        g_sw.wasWet = wet;
    }
    if (!deepWater) {
        g_sw.swimming = false;
        g_sw.air = std::min(1.0f, g_sw.air + dt * 0.5f);
        return false;
    }
    float depth = w->surfaceY - P.pos.y;
    if (!g_sw.swimming) { if (depth >= Traversal::SWIM_DEPTH + 0.25f) g_sw.swimming = true; else return false; }
    else if (depth < Traversal::SWIM_DEPTH - 0.1f) { g_sw.swimming = false; return false; }
    if (P.health <= 0 || P.mantleT > 0.0f || P.rootT > 0.0f) return false;

    // Let the existing collision-checked mantle animation take a surface
    // swimmer over a reachable rim. Swimming otherwise returns before the
    // normal jump/mantle path, leaving deep pools impossible to exit.
    P.mantleCd=std::max(0.f,P.mantleCd-dt);
    if(!crouch&&iz>.1f&&P.mantleCd<=0&&!P.launch.active&&depth<=1.55f&&
       (jumpPressed||g.actDown(ACT_JUMP))) {
        Vec3 landing;float ledge;
        if(g.findMantle(P.pos,P.yaw,landing,ledge)){g_sw.swimming=false;return false;}
    }

    // ---- horizontal: wish direction, sprint drains stamina
    float ix = 0;
    if (g.actDown(ACT_RIGHT)) ix += 1.0f;
    if (g.actDown(ACT_LEFT)) ix -= 1.0f;
    Vec3 fwd(-std::sin(P.yaw), 0, -std::cos(P.yaw)), right(std::cos(P.yaw), 0, -std::sin(P.yaw));
    Vec3 wish = fwd * iz + right * ix;
    if (length2(wish) > 1.0f) wish = normalize(wish);
    // host stamina rule (match settings): none = always empty, infinite = always full, else a tank of that percent
    const float staminaScale = g.matchApplied.staminaScale();
    const bool endlessStamina = g.infectionEndlessStamina();
    if (endlessStamina) P.stamina = 1;
    else if (g.matchApplied.staminaNone()) { P.stamina = 0; P.staminaDelay = 1.0f; }
    else if (g.matchApplied.staminaInfinite()) P.stamina = 1;
    bool sprint = g.actDown(ACT_SPRINT) && iz > 0.1f && P.stamina > 0.04f;
    P.sprinting = false;
    if (sprint) { P.stamina = std::max(0.0f, P.stamina - dt * 0.09f * staminaScale); P.staminaDelay = 1.0f; }
    else { P.staminaDelay = std::max(0.0f, P.staminaDelay - dt); if (P.staminaDelay <= 0) P.stamina = std::min(1.0f, P.stamina + dt * 0.10f * staminaScale); }
    if (endlessStamina || g.matchApplied.staminaInfinite()) P.stamina = 1;
    float spd = sprint ? SWIM_SPRINT : SWIM_SPEED;
    Vec3 want = wish * spd;
    float k = std::min(1.0f, dt * 6.0f);
    P.vel.x += (want.x - P.vel.x) * k;
    P.vel.z += (want.z - P.vel.z) * k;
    Vec3 before = P.pos;
    g.moveCircle(P.pos, PR, Vec3(P.vel.x * dt, 0, P.vel.z * dt), HULL_STAND);
    if (dt > 0) { P.vel.x = (P.pos.x - before.x) / dt; P.vel.z = (P.pos.z - before.z) / dt; }

    // ---- vertical: buoyancy spring to the floating height, jump = up, crouch = dive
    float targetY = w->surfaceY - FLOAT_BELOW_SURFACE;
    float vyWant = (targetY - P.pos.y) * 4.0f;
    if (jumpPressed || g.actDown(ACT_JUMP)) vyWant = SWIM_VERT;
    else if (crouch) vyWant = -SWIM_VERT;
    vyWant = std::max(-SWIM_VERT, std::min(SWIM_VERT, vyWant));
    P.vel.y += (vyWant - P.vel.y) * std::min(1.0f, dt * 5.0f);
    float ny = P.pos.y + P.vel.y * dt;
    float floorY = g.groundHeightAt(P.pos.x, P.pos.z, PR, std::max(P.pos.y, w->floorY), STEP_HEIGHT);
    floorY = std::max(floorY, w->floorY);
    if (ny < floorY) { ny = floorY; if (P.vel.y < 0) P.vel.y = 0; }
    float cap = w->surfaceY - 0.9f;               // treading water: jumping cannot lift the player out of the water
    if (ny > cap) { ny = std::max(P.pos.y, cap); if (P.vel.y > 0) P.vel.y = 0; }
    P.pos.y = ny;
    P.onGround = false;

    // ---- air: head below the surface drains, surfacing refills fast
    bool headUnder = P.pos.y + P.eye < w->surfaceY;
    if (headUnder) {
        g_sw.air = std::max(0.0f, g_sw.air - dt / SWIM_AIR_SECONDS);
        if (g_sw.air <= 0.0f) { g_sw.drownTick += dt; if (g_sw.drownTick >= 0.5f) { g.damagePlayer(DROWN_DPS * g_sw.drownTick, P.pos); g_sw.drownTick = 0; } }
    } else { g_sw.air = std::min(1.0f, g_sw.air + dt * 1.2f); g_sw.drownTick = 0; }

    // ---- stroke splashes while moving at the surface
    float sp = std::sqrt(P.vel.x * P.vel.x + P.vel.z * P.vel.z);
    if (sp > 1.0f && !headUnder) { g_sw.strokeT -= dt * sp; if (g_sw.strokeT <= 0) { g_sw.strokeT = 2.4f; splashFx(g, Vec3(P.pos.x, w->surfaceY, P.pos.z), 0.2f); } }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------------------
int runWaterChecks(Game& g) {
    int pass = 0, fail = 0;
    char buf[160];
    auto report = [&](const char* name, bool ok, const char* detail) {
        if (ok) pass++; else fail++;
        logLine("[traveltest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
    };
    const float DT = 1.0f / 60.0f;
    const int K_FWD = g_set.key[ACT_FORWARD], K_CROUCH = g_set.key[ACT_CROUCH];
    bool savedMute = g.mute; g.mute = true;
    auto fresh = [&]() {
        g.colliders.clear(); g.ramps.clear(); g.trav.clear(); g.enemies.clear();
        std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
        g.player = PlayerState(); g.player.health = 100; g.state = ST_PLAY; swimReset();
    };
    auto step = [&](int n) { for (int i = 0; i < n; i++) { g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed)); } };
    // pool: 3 m deep, 40 x 40, seabed collider at y -3 .. -2.9
    auto pool = [&]() {
        fresh();
        g.colliders.push_back(AABB{Vec3(-40, -3.0f, -40), Vec3(40, -2.9f, 40)});
        g.trav.addWater(-20, -20, 20, 20, 0.0f, -2.9f, 0.5f, -1);
        g.buildCollisionGrid();
    };
    pool();
    g.player.pos = Vec3(0, 0.5f, 0); g.player.vel = Vec3(0, -4.0f, 0); g.player.onGround = false;
    step(150);
    snprintf(buf, sizeof buf, "feet y=%.2f swimming=%d splashes=%d", g.player.pos.y, (int)g_sw.swimming, g_sw.splashes);
    report("S1 dropping into deep water floats the player with the head above the surface", g_sw.swimming && g.player.pos.y > -1.6f && g.player.pos.y < -0.9f && g.player.health == 100.0f, buf);
    report("S2 entering the water made a splash", g_sw.splashes >= 1, buf);
    float z0 = g.player.pos.z;
    g.keys[K_FWD] = true; step(120); g.keys[K_FWD] = false;
    float dist = z0 - g.player.pos.z;
    snprintf(buf, sizeof buf, "swam %.2f m in 2 s", dist);
    report("S3 forward swims at ~3 m/s (slower than the 5.3 m/s walk)", dist > 4.5f && dist < 6.6f, buf);
    g.keys[K_CROUCH] = true; step(90); g.keys[K_CROUCH] = false;
    snprintf(buf, sizeof buf, "feet y=%.2f air=%.2f", g.player.pos.y, g_sw.air);
    report("S4 crouch dives, air starts draining under the surface", g.player.pos.y < -2.0f && g_sw.air < 0.95f, buf);
    g.keys[K_CROUCH] = true; step(60 * 22); g.keys[K_CROUCH] = false;
    snprintf(buf, sizeof buf, "air=%.2f hp=%.0f state=%d", g_sw.air, g.player.health, (int)g.state);
    report("S5 staying under for 20 s runs out of air and drowns", g_sw.air <= 0.0f && (g.player.health < 100.0f || g.state != ST_PLAY), buf);
    pool();
    g.player.pos = Vec3(0, -2.0f, 0); g_sw.swimming = true; g_sw.air = 0.3f;
    step(180);
    snprintf(buf, sizeof buf, "feet y=%.2f air=%.2f", g.player.pos.y, g_sw.air);
    report("S6 buoyancy brings a diver back up and the air refills", g.player.pos.y > -1.6f && g_sw.air > 0.95f, buf);
    fresh();   // shallow water never swims
    g.colliders.push_back(AABB{Vec3(-40, -0.1f, -40), Vec3(40, 0.0f, 40)});
    g.trav.addWater(-20, -20, 20, 20, 0.4f, 0.0f, 0.5f, -1);
    g.buildCollisionGrid();
    g.player.pos = Vec3(0, 0, 0); g.player.onGround = true;
    g.keys[K_FWD] = true; step(60); g.keys[K_FWD] = false;
    snprintf(buf, sizeof buf, "y=%.2f swimming=%d", g.player.pos.y, (int)g_sw.swimming);
    report("S7 wading depth is walked, not swum", !g_sw.swimming && std::fabs(g.player.pos.y) < 0.05f && g.player.onGround, buf);
    fresh();   // nav: deep cells are blocked for the planner
    g.colliders.push_back(AABB{Vec3(-40, -3.0f, -40), Vec3(40, 0.0f, -10)});
    g.colliders.push_back(AABB{Vec3(-40, -3.0f, 10), Vec3(40, 0.0f, 40)});
    g.colliders.push_back(AABB{Vec3(-40, -3.0f, -10), Vec3(40, -2.9f, 10)});
    g.trav.addWater(-40, -10, 40, 10, 0.0f, -2.9f, 0.5f, -1);
    g.buildCollisionGrid();
    g.buildNavGrid();
    bool deep = g.trav.deepAt(0, 0, -2.9f), bank = !g.trav.deepAt(0, -20, 0.0f);
    std::vector<Vec3> path;
    bool found = g.nav.findPath(Vec3(0, 0, -20), Vec3(0, 0, 20), path) && !g.nav.lastPathPartial();
    snprintf(buf, sizeof buf, "deepAt=%d bank=%d routeThroughWater=%d", (int)deep, (int)bank, (int)found);
    report("S8 the nav planner will not route through deep water", deep && bank && !found, buf);
    fresh(); g.buildCollisionGrid();
    g.mute = savedMute;
    logLine("[traveltest] water: %d passed, %d failed", pass, fail);
    return fail;
}
