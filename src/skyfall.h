#pragma once
// SKYFALL (docs/SKYFALL.md): free-for-all ring-out on a railless platform high
// above a kill fog. The Flint-Knock barely scratches; its shove is the weapon.
// Pure rules only, unit tested headless in skyfall_test.cpp. The platform is one
// fixed size for the whole match.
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

inline bool ringOut(const Vec3& pos) { return pos.y < KILL_Y; }

// The victim's new velocity. It replaces whatever they were doing, so running
// toward or away from the shooter never changes how far a hit throws them.
Vec3 shove(const Vec3& direction);
// Recover inside the ring first, then take the inside line on the enemy.
Vec3 botGoal(const Vec3& pos, const Vec3& enemy, bool hasEnemy, float safeRadius = RADIUS, int botId = 0);
}
