// Phase 5 pure rules (see phase5.h / docs/PHASE5.md).
#include "phase5.h"
#include <algorithm>
#include <cmath>

namespace p5 {

float skyRadiusAt(float t, bool enabled) {
    if (!enabled || t < SKY_STAGES[0].startAt) return SKY_FULL_RADIUS;
    float from = SKY_FULL_RADIUS;
    for (int i = 0; i < SKY_STAGE_COUNT; i++) {
        const float start = SKY_STAGES[i].startAt, to = SKY_STAGES[i].radius;
        if (t < start) return from;
        if (t < start + SKY_SHRINK_SECONDS) {
            const float u = (t - start) / SKY_SHRINK_SECONDS;
            return from + (to - from) * u;
        }
        from = to;
    }
    return from;
}
int skyStageAt(float t, bool enabled) {
    if (!enabled) return 0;
    int stage = 0;
    for (int i = 0; i < SKY_STAGE_COUNT; i++)
        if (t >= SKY_STAGES[i].startAt) stage = i + 1;
    return stage;
}
float skyWarnIn(float t, bool enabled, float* nextRadius) {
    if (!enabled) return -1.f;
    for (int i = 0; i < SKY_STAGE_COUNT; i++) {
        const float start = SKY_STAGES[i].startAt;
        if (t >= start - SKY_WARN_SECONDS && t < start) {
            if (nextRadius) *nextRadius = SKY_STAGES[i].radius;
            return start - t;
        }
    }
    return -1.f;
}
bool skyOutside(const Vec3& pos, float radius) {
    return pos.x * pos.x + pos.z * pos.z > radius * radius;
}

bool grappleModeAllowed(int pvpMode) {
    // Sealed: Death Race/Derby (seated), Hunt/Prop Panic (disguise hunt),
    // Infection (Knightmare owns the grapple), Christmas (own rules),
    // Skyfall (19: a hook undoes ring-outs), Convoy (25: ambushers are
    // infected forms; escort keeps guns).
    switch (pvpMode) {
        case 9: case 15: case 16: case 17: case 19: case 20: case 21: return false;
        case 25: return false;
        default: return pvpMode >= 0 && pvpMode < 26;
    }
}
bool grappleCarrierSealed(bool carryingObjective) { return carryingObjective; }
GrappleGate grappleGate(bool enabled, bool modeAllowed, float stamina,
                        float cooldownLeft, float anchorDist, bool anchorSolid) {
    if (!enabled) return {false, "GRAPPLE OFF (HOST)"};
    if (!modeAllowed) return {false, "NO GRAPPLE IN THIS MODE"};
    if (cooldownLeft > 0) return {false, "GRAPPLE RECHARGING"};
    if (stamina < GRAPPLE_STAMINA) return {false, "NOT ENOUGH STAMINA"};
    if (!anchorSolid || anchorDist > GRAPPLE_RANGE) return {false, "AIM AT A SOLID SURFACE"};
    if (anchorDist < GRAPPLE_MIN_RANGE) return {false, "TOO CLOSE"};
    return {true, ""};
}
Vec3 grapplePull(const Vec3& vel, const Vec3& pos, const Vec3& anchor, float dt,
                 bool grounded) {
    Vec3 to = anchor - pos;
    const float dist = length(to);
    if (dist < 0.01f || dt <= 0) return vel;
    to = to * (1.f / dist);
    // Grounded + low anchor: no floor drag. Only the upward component of
    // the pull applies (a hop toward a ledge), horizontal velocity is
    // left to the player's own movement.
    if (grounded && anchor.y < pos.y + 1.0f) {
        Vec3 v = vel;
        if (to.y > 0) v.y += to.y * GRAPPLE_PULL * dt;
        return v;
    }
    Vec3 v = vel + to * (GRAPPLE_PULL * dt);
    // Gravity still fights the winch a little so arcs feel physical.
    v.y -= 6.f * dt;
    // Soft arrival: the speed cap shrinks as the anchor nears, so you
    // arrive at the wall instead of slamming into it at full winch speed.
    const float cap = std::min(GRAPPLE_MAX_SPEED, 3.f + dist * 2.5f);
    const float speed = length(v);
    if (speed > cap) v = v * (cap / speed);
    return v;
}

float bigHeadScale(bool mutatorOn) { return mutatorOn ? BIG_HEAD_SCALE : 1.f; }

int derbyCarCount(int humans, int botsAvailable, bool ffaEnabled) {
    if (!ffaEnabled) return 2;   // legacy 2v2 team cars
    const int want = std::max(DERBY_FFA_MIN_CARS, humans);
    const int have = humans + std::max(0, botsAvailable);
    return std::max(2, std::min(DERBY_FFA_MAX_CARS, std::min(want, have)));
}
Vec3 derbyFfaSpawn(int index, int count) {
    const int n = std::max(2, count);
    const float a = 2.f * PI * (float)(index % n) / (float)n;
    return Vec3(std::sin(a) * 24.f, 0, std::cos(a) * 24.f);
}
float derbyFfaYaw(int index, int count) {
    // Tangent to the spawn ring, all cars rolling the same way around the
    // arena. Facing centre turned every start/respawn into a head-on pile.
    const int n = std::max(2, count);
    const float a = 2.f * PI * (float)(index % n) / (float)n;
    return a - PI * .5f;   // forward(yaw)=(-sin,-cos) = (cos a,-sin a), the ring tangent
}
int derbyFfaWinner(const std::vector<int>& scores, int target) {
    int best = -1, bestScore = -1; bool tie = false;
    for (int i = 0; i < (int)scores.size(); i++) {
        if (scores[i] > bestScore) { bestScore = scores[i]; best = i; tie = false; }
        else if (scores[i] == bestScore) tie = true;
    }
    if (bestScore >= target) return best;   // reached the target: wins outright
    return tie ? -1 : best;
}

const EvolveAbilityDef& evolveAbility(int stage) {
    static const EvolveAbilityDef defs[5] = {
        { EA_DASH,   "RUNNER DASH",    5.f,  0.f,  0.f,  0.f },
        { EA_LEAP,   "HARPY LEAP",     6.f,  0.f,  0.f,  0.f },
        { EA_LUNGE,  "KNIGHTMARE LUNGE", 7.f, 0.f,  0.f,  0.f },
        { EA_SCREAM, "SCREAMER SCREAM", 12.f, 14.f, 0.f, 6.f },
        { EA_SLAM,   "IRONHIDE SLAM",  10.f, 6.f,  45.f, 11.f },
    };
    return defs[std::max(0, std::min(4, stage))];
}
bool evolveAbilityReady(float now, float readyAt) { return now >= readyAt; }

int propHunterCount(int players, bool multiEnabled) {
    if (!multiEnabled || players < 6) return 1;
    return players >= 9 ? 3 : 2;
}
int propHunterHealthEach(int props, int hunters) {
    const int total = 100 + 25 * std::max(1, props);
    // Split the pool, but never below a fightable 100 HP each.
    return std::max(100, total / std::max(1, hunters));
}
int propScanChargesEach(int props, int hunters) {
    const int total = 2 + std::max(0, props) / 2;
    return std::max(1, total / std::max(1, hunters));
}
bool propChangeAllowed(bool hidePhase, int huntChangesLeft) {
    return hidePhase || huntChangesLeft > 0;
}
bool propDecoyAllowed(bool hidePhase, int decoysLeft, bool disguised) {
    (void)hidePhase;   // drop it while hiding or after your one hunt change
    return disguised && decoysLeft > 0;
}

int momentScore(const MomentInput& in) {
    int score = 10;
    if (in.headshot) score += 30;
    if (in.melee) score += 25;
    if (in.dropkick) score += 45;
    if (in.ringOut) score += 40;
    if (in.carWreck) score += 35;
    if (in.finalForm) score += 60;
    if (in.combo > 1) score += (in.combo - 1) * 35;
    score += (int)(in.victimStage * 5.f);
    // A plain single kill is only replay-worthy as a fallback best.
    return score;
}
bool momentBeats(int score, int bestScore) { return score > bestScore; }

} // namespace p5
