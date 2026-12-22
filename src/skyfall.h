#pragma once
// SKYFALL (docs/SKYFALL.md): free-for-all ring-out on a railless platform high
// above a kill fog. The Flint-Knock barely scratches; its shove is the weapon.
// Pure rules only, unit tested headless in skyfall_test.cpp. The safe ring is a
// function of the match clock, so host and clients derive the same ring from
// the ordinary PV snapshot and nothing extra goes over the wire.
#include "math.h"
#include <cmath>

namespace sky {
constexpr float PLATFORM_Y = 14.f, RADIUS = 14.f, KILL_Y = PLATFORM_Y - 4.f;
constexpr int TARGET = 6;
constexpr float TIME = 240.f, HEALTH = 100.f, GUN_DAMAGE = 1.f;
constexpr float CHIP_DAMAGE = 15.f;       // melee damage in-mode
constexpr float KNOCK_CREDIT = 6.f;       // seconds a knock stays credited
constexpr float SELF_KNOCK_SCALE = .5f;   // a level shot must not throw the shooter off the deck
constexpr float RESPAWN_GRACE = 3.f;
constexpr float SHOVE_FLAT = 12.f, SHOVE_UP = 8.f;   // every hit, at every range
constexpr float GUN_SPREAD = .0009f;      // rad: the ball goes where the crosshair points

// ---- shrinking safe ring
constexpr float WARN_SECONDS = 5.f, SHRINK_SECONDS = 10.f;
constexpr float OUTSIDE_GRACE = 3.f;      // seconds outside before the floor goes
struct Stage { float startAt; float radius; };
constexpr Stage STAGES[] = { {60.f, 10.5f}, {110.f, 8.f}, {160.f, 6.f}, {210.f, 5.f} };
constexpr int STAGE_COUNT = 4;

float radiusAt(float t);
int stageAt(float t);
float warnIn(float t, float* nextRadius = nullptr);   // seconds to the next shrink inside its warning, else -1
inline bool outside(const Vec3& pos, float radius) { return pos.x * pos.x + pos.z * pos.z > radius * radius; }
inline bool ringOut(const Vec3& pos) { return pos.y < KILL_Y; }

// Respawn ring: always comfortably inside the shrink, never on the fight.
inline float spawnRadius(float safeRadius) {
    const float r = safeRadius - 2.f;
    return r < 2.5f ? 2.5f : r > 8.f ? 8.f : r;
}
Vec3 clampSpawn(const Vec3& pos, float safeRadius);
// The victim's new velocity. It replaces whatever they were doing, so running
// toward or away from the shooter never changes how far a hit throws them.
Vec3 shove(const Vec3& direction);
// Recover inside the ring first, then take the inside line on the enemy.
Vec3 botGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy, float safeRadius = RADIUS, int botId = 0);
}
