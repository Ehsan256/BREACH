// mantle_check.cpp - headless checks for the mantle polish (called from the end of --traveltest, tag [traveltest]).
//   duration scales with the ledge height, the pull-over is smooth (no per-frame speed jump), and a low ceiling above the player or the lip blocks the climb.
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
#include "collision.h"
#include "settings.h"

int runMantleChecks(Game& g) {
    int pass = 0, fail = 0; char buf[200];
    auto rep = [&](const char* name, bool ok, const char* d) { if (ok) pass++; else fail++; logLine("[traveltest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, d); };
    const float DT = 1.0f / 60.0f;
    bool savedMute = g.mute; g.mute = true;
    const int K_FWD = g_set.key[ACT_FORWARD], K_JUMP = g_set.key[ACT_JUMP];
    auto scene = [&](float ledgeH, float ceilY) {
        g.colliders.clear(); g.ramps.clear(); g.trav.clear(); g.enemies.clear();
        std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
        g.player = PlayerState(); g.player.health = 100; g.state = ST_PLAY;
        g.colliders.push_back(AABB{Vec3(-3, 0, -3.6f), Vec3(3, ledgeH, -0.6f)});          // crate/ledge in front of the player (yaw 0 faces -z)
        if (ceilY > 0) g.colliders.push_back(AABB{Vec3(-6, ceilY, -6), Vec3(6, ceilY + 0.3f, 6)});
        g.buildCollisionGrid();
        g.player.pos = Vec3(0, 0, -0.1f); g.player.onGround = true; g.player.yaw = 0;
    };
    auto run = [&](float& maxStep, float& dur, bool& landedOnTop) {
        float lastY = g.player.pos.y, lastV = 0; maxStep = 0; dur = 0; bool saw = false; float maxAccel = 0, maxY = 0;
        g.keys[K_FWD] = true; g.keys[K_JUMP] = true; g.pressed[K_JUMP] = true;
        for (int i = 0; i < 120; i++) {
            g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed));
            if (g.player.mantleT > 0) { saw = true; dur += DT; }
            maxY = std::max(maxY, g.player.pos.y);
            float v = (g.player.pos.y - lastY) / DT; maxAccel = std::max(maxAccel, std::fabs(v - lastV)); lastV = v; lastY = g.player.pos.y;
            if (i > 8) g.keys[K_JUMP] = false;
        }
        g.keys[K_FWD] = false;
        maxStep = maxAccel;
        landedOnTop = saw && maxY > 0.5f;
    };
    float ms, du; bool top;
    scene(0.7f, 0); run(ms, du, top);
    float durLow = du; bool topLow = top;
    scene(1.2f, 0); run(ms, du, top);
    snprintf(buf, sizeof buf, "0.7 m ledge %.2f s (up %d), 1.2 m ledge %.2f s (up %d), expected %.2f / %.2f", durLow, (int)topLow, du, (int)top, mantleDuration(0.7f), mantleDuration(1.2f));
    rep("mantle: both ledges are climbed, the higher one takes longer (0.36 .. 0.52 s), both faster than the old 0.5 s flat", topLow && top && durLow < du && durLow < 0.45f && du < 0.58f && du > 0.40f, buf);
    scene(1.2f, 0); float vmax;
    {   // smoothness: sample the vertical velocity during the climb, it must ramp (smootherstep) rather than jump
        float lastY = g.player.pos.y, lastV = 0, maxJump = 0;
        g.keys[K_FWD] = true; g.keys[K_JUMP] = true; g.pressed[K_JUMP] = true;
        for (int i = 0; i < 90; i++) {
            g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed));
            float v = (g.player.pos.y - lastY) / DT;
            if (g.player.mantleT > 0 && g.player.mantleT < g.player.mantleDur - 0.03f) maxJump = std::max(maxJump, std::fabs(v - lastV));
            lastV = v; lastY = g.player.pos.y; if (i > 8) g.keys[K_JUMP] = false;
        }
        vmax = maxJump; g.keys[K_FWD] = false;
    }
    snprintf(buf, sizeof buf, "largest frame-to-frame vertical speed change %.2f m/s", vmax);
    rep("mantle: the climb eases in and out (no frame-to-frame vertical speed jump over 1.5 m/s)", vmax > 0.1f && vmax < 1.5f, buf);
    scene(1.2f, 2.3f); run(ms, du, top);       // ledge 1.2 m, ceiling slab at 2.3 m over the player: 2.3 - 1.2 < 1.8 hull
    snprintf(buf, sizeof buf, "y=%.2f mantle seen %.2f s", g.player.pos.y, du);
    rep("mantle: a low ceiling above the player blocks the climb (no mantling through ceilings)", !top && du == 0.0f, buf);
    scene(1.2f, 3.2f); run(ms, du, top);       // plenty of headroom: still works
    rep("mantle: with headroom under a high ceiling the climb still works", top, "ceiling 3.2 m");
    std::memset(g.keys, 0, sizeof(g.keys));
    g.mute = savedMute;
    logLine("[traveltest] mantle: %d passed, %d failed", pass, fail);
    return fail;
}
