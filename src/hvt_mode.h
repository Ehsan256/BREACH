#pragma once
#include "math.h"
#include <vector>

// HVT (HIGH VALUE TARGET) escort mode: attackers push a payload along a track
// while defenders try to stop it. Overwatch-style payload progression.

constexpr float HVT_ROUND_SECONDS = 480.f;
constexpr float HVT_PUSH_SPEED = 0.04f;       // progress per second (0→1 in 25s of uncontested push)
constexpr float HVT_ROLLBACK_SPEED = 0.015f;   // progress lost per second when only defenders near
constexpr float HVT_CONTEST_RADIUS = 5.0f;     // distance to count as near the payload
constexpr float HVT_VERTICAL_TOLERANCE = 2.5f; // |dy| allowed
constexpr float HVT_WIN_PROGRESS = 1.0f;

enum HvtOutcome { HVT_NO_RESULT, HVT_ESCORTED, HVT_DEFENDED, HVT_ABORTED };

struct HvtActor {
    int id = 0, team = -1, life = 0;
    Vec3 pos;
    bool alive = false, present = false;
};

struct HvtMatch {
    int epoch = 0, winner = -1, outcome = HVT_NO_RESULT;
    double clock = 0;
    float progress = 0, attackerCount = 0, defenderCount = 0;
    float unattended = 0;

    void reset(int newEpoch);
    void tick(float dt, const std::vector<HvtActor>& actors);
    void finish(int team, int result);
    bool finished() const { return outcome != HVT_NO_RESULT; }
    float remaining() const { return float(std::max(0.0, double(HVT_ROUND_SECONDS) - clock)); }
};
