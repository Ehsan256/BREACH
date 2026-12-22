#pragma once
// Pure driving rules for the bots that fill empty Death Race seats.
#include "math.h"
#include <algorithm>
#include <cmath>

namespace raceBot {
struct Input {
    float headingErr = 0;      // signed angle to the lookahead point (rad)
    float curvature = 0;       // upcoming track curvature 0..1
    float speed = 0, topSpeed = 30;
    float gapToLeader = 0;     // metres behind the leader
    float stuckFor = 0;        // seconds below crawl speed while racing
};
struct Control { float steer = 0, throttle = 0; bool reverse = false, nitro = false; };
constexpr float BEND_SPEED = 16.f;
constexpr float CATCH_UP_CAP = 0.08f;   // at most +8% target speed when trailing

inline float catchUpScale(float gapToLeader) {
    return 1.f + CATCH_UP_CAP * clampf((gapToLeader - 20.f) / 120.f, 0.f, 1.f);
}
inline Control control(const Input& in) {
    Control c;
    c.steer = clampf(-in.headingErr * 3.f, -1.f, 1.f);     // positive steer turns right, positive yaw error is left
    const float bend = std::max(clampf((std::fabs(in.headingErr) - .12f) / .25f, 0.f, 1.f), clampf(in.curvature * 1.4f, 0.f, 1.f));
    const float target = lerpf(in.topSpeed, BEND_SPEED, bend) * catchUpScale(in.gapToLeader);
    c.throttle = in.speed < target ? 1.f : (in.speed > target * 1.15f ? -.6f : 0.f);
    if (in.stuckFor > 1.2f) { c.reverse = true; c.throttle = -1.f; c.steer = -c.steer; }   // back out when wedged
    c.nitro = !c.reverse && bend < .1f && in.gapToLeader > 15.f;
    return c;
}
} // namespace raceBot
