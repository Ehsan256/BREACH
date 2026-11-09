#pragma once
// The throwing-knife rules that need no Game / GL: flight, aim loft, hit geometry, regeneration.
// Shared by the in-engine suite (knife_test.cpp) and the standalone checker (tools/knife_logic_test.cpp).
#include "throwing_knife.h"
#include <cmath>
#include <cstdio>
#include <functional>

// returns the number of failed checks; `check(ok, name)` reports each one
inline int knifeRuleChecks(const std::function<void(bool, const char*)>& report) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { report(ok, name); if (!ok) failures++; };
    for (float dist : { 6.0f, 15.0f, 30.0f, 55.0f }) {            // the loft cancels gravity: the blade crosses the crosshair at any range
        Vec3 p(0, 1.6f, 0), v = knifeLaunchVelocity(Vec3(0, 0, -1), dist);
        float t = 0;
        while (p.z > -dist) { knifeIntegrate(p, v, 1.0f / 240.0f); t += 1.0f / 240.0f; if (t > 5) break; }
        char name[80]; snprintf(name, sizeof name, "a blade thrown at %.0f m arrives within 12 cm of the aim line (dy %.3f)", dist, p.y - 1.6f);
        check(std::fabs(p.y - 1.6f) < 0.12f, name);
    }
    float tt = 0;
    check(knifeSegmentHitsCapsule(Vec3(0, 1, -2), Vec3(0, 1, 2), Vec3(0, 0, 0), 1.8f, KNIFE_PLAYER_RADIUS, tt) && tt > 0.2f && tt < 0.6f, "a segment through a body capsule hits it near the middle");
    check(!knifeSegmentHitsCapsule(Vec3(2, 1, -2), Vec3(2, 1, 2), Vec3(0, 0, 0), 1.8f, KNIFE_PLAYER_RADIUS, tt), "a segment passing 2 m wide misses");
    check(!knifeSegmentHitsCapsule(Vec3(0, 2.6f, -2), Vec3(0, 2.6f, 2), Vec3(0, 0, 0), 1.8f, KNIFE_PLAYER_RADIUS, tt), "a segment passing over the head misses");
    check(knifeHeadHit(1.65f, 0, 1.8f) && !knifeHeadHit(1.0f, 0, 1.8f), "head band is the top fifth of the body");
    float timer = 0; int given = 0;
    for (int i = 0; i < 100; i++) given += knifeRegenTick(timer, 0.1f, 0);
    check(given == 2, "the duel hands out one replacement blade every KNIFE_REGEN_SECONDS (10 s -> 2)");
    timer = 3; check(knifeRegenTick(timer, 5.0f, KNIFE_MAX_COUNT) == 0 && timer == 0, "a full quiver never regenerates");
    return failures;
}
