// SKYFALL pure rules (skyfall.h) and the match-side ring-out credit.
#include "skyfall.h"
#include "pvp.h"
#include <algorithm>
#include <cmath>

namespace sky {
float radiusAt(float t) {
    float from = RADIUS;
    for (const Stage& stage : STAGES) {
        if (t < stage.startAt) return from;
        if (t < stage.startAt + SHRINK_SECONDS) return from + (stage.radius - from) * (t - stage.startAt) / SHRINK_SECONDS;
        from = stage.radius;
    }
    return from;
}
int stageAt(float t) {
    int stage = 0;
    for (int i = 0; i < STAGE_COUNT; i++) if (t >= STAGES[i].startAt) stage = i + 1;
    return stage;
}
float warnIn(float t, float* nextRadius) {
    for (const Stage& stage : STAGES) if (t >= stage.startAt - WARN_SECONDS && t < stage.startAt) {
        if (nextRadius) *nextRadius = stage.radius;
        return stage.startAt - t;
    }
    return -1.f;
}
Vec3 clampSpawn(const Vec3& pos, float safeRadius) {
    const float r = std::sqrt(pos.x * pos.x + pos.z * pos.z), want = spawnRadius(safeRadius);
    if (r <= want || r < .01f) return pos;
    return Vec3(pos.x * want / r, pos.y, pos.z * want / r);
}
Vec3 shove(const Vec3& direction) {
    const float flat = std::sqrt(direction.x * direction.x + direction.z * direction.z);
    if (!(flat > 1e-4f) || !std::isfinite(flat)) return Vec3(0, SHOVE_UP, 0);
    return Vec3(direction.x / flat * SHOVE_FLAT, SHOVE_UP, direction.z / flat * SHOVE_FLAT);
}
Vec3 botGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy, float safeRadius, int botId) {
    const float safe = std::max(3.f, safeRadius);
    const float r = std::sqrt(pos.x * pos.x + pos.z * pos.z);
    // Recovery first: outside / near the ring edge (or knocked toward it),
    // head for a point well inside at our own angle - not the centre pile.
    if (r > safe - 2.5f) {
        const float want = std::max(0.f, safe - 4.f);
        if (r < .01f) return Vec3(0, PLATFORM_Y, 0);
        return Vec3(pos.x * want / r, PLATFORM_Y, pos.z * want / r);
    }
    if (!hasEnemy) {
        // Hold a spread ring inside the deck instead of stacking centre.
        const float a = (float)(botId % 8) * PI / 4.f;
        const float hold = std::max(0.f, safe - 5.f);
        return Vec3(std::sin(a) * hold, PLATFORM_Y, std::cos(a) * hold);
    }
    const float er = std::sqrt(enemy.x * enemy.x + enemy.z * enemy.z);
    Vec3 goal = enemy;
    if (er > safe - 3.5f && r < er) {
        // Enemy is on the rim and we hold the inside: aim past them so the
        // shove line points off the deck, capped inside the ring.
        if (er > .01f) goal = enemy * std::min(1.3f, (safe - 1.f) / er);
    } else if (r > er + 2.f && er > .01f) {
        // We are outside the enemy: do not chase outward into a self
        // ring-out. Cut to their inside shoulder first, then push.
        goal = enemy * (std::max(0.f, er - 1.5f) / er);
    } else {
        // Close with a per-bot tangential offset so a bot pack does not
        // queue on one line (and the Flint-Knock self-knock has a lane).
        Vec3 to = enemy - pos; to.y = 0;
        const float d = std::sqrt(to.x * to.x + to.z * to.z);
        if (d > 3.f) {
            const float side = (float)((botId % 3) - 1) * 1.6f;
            goal.x += -to.z / d * side;
            goal.z += to.x / d * side;
        }
    }
    // Never set a goal outside the safe ring.
    const float gr = std::sqrt(goal.x * goal.x + goal.z * goal.z);
    if (gr > safe - 1.f && gr > .01f) { goal.x *= (safe - 1.f) / gr; goal.z *= (safe - 1.f) / gr; }
    goal.y = PLATFORM_Y;
    return goal;
}
} // namespace sky

float PvpMatch::skyfallRadius() const { return mode == PVP_SKYFALL ? sky::radiusAt(t) : sky::RADIUS; }
void PvpMatch::skyfallKnock(int attacker, int victim, int weapon) {
    PvpPlayer* v = find(victim);
    if (mode != PVP_SKYFALL || attacker == victim || attacker < 0 || !v) return;
    v->knockBy = attacker; v->knockWeapon = weapon; v->knockAt = t;
}
int PvpMatch::skyfallCredit(int victim) const {
    const PvpPlayer* v = find(victim);
    if (!v || v->knockBy < 0 || t - v->knockAt > sky::KNOCK_CREDIT) return -1;
    return find(v->knockBy) ? v->knockBy : -1;
}
