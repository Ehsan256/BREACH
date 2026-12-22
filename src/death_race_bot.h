#pragma once
// Pure driving rules for the bots that fill empty Death Race seats.
#include "math.h"
#include <algorithm>
#include <cmath>

namespace raceBot {
struct Input {
    float headingErr = 0;      // signed angle to the lookahead point (rad)
    float curvature = 0;       // upcoming track curvature 0..1
    float speed = 0, topSpeed = 40;
    float gapToLeader = 0;     // metres behind the leader
    float stuckFor = 0;        // seconds below crawl speed while racing
};
struct Control { float steer = 0, throttle = 0; bool reverse = false, nitro = false; };
constexpr float CATCH_UP_CAP = 0.08f;   // at most +8% target speed when trailing

inline float catchUpScale(float gapToLeader) {
    return 1.f + CATCH_UP_CAP * clampf((gapToLeader - 20.f) / 120.f, 0.f, 1.f);
}
inline Control control(const Input& in) {
    Control c;
    c.steer = clampf(in.headingErr * 1.8f, -1.f, 1.f);
    const float curveSpeed = in.topSpeed * (1.f - .55f * clampf(in.curvature, 0.f, 1.f));
    const float target = curveSpeed * catchUpScale(in.gapToLeader);
    c.throttle = in.speed < target ? 1.f : (in.speed > target * 1.08f ? -.6f : .25f);
    if (std::fabs(in.headingErr) > 2.4f && in.speed < 4.f) { c.reverse = true; c.throttle = -1.f; c.steer = -c.steer; }
    if (in.stuckFor > 2.5f) { c.reverse = true; c.throttle = -1.f; }   // back out when wedged
    c.nitro = !c.reverse && in.curvature < .15f && std::fabs(in.headingErr) < .12f && in.gapToLeader > 15.f;
    return c;
}
} // namespace raceBot
