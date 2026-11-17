#pragma once
#include "math.h"
#include <map>

constexpr int RIOT_WEAPON = 6;
constexpr float RIOT_BLAST_RADIUS = 6.8f;
constexpr float RIOT_ENEMY_DAMAGE = 140.f;
constexpr float RIOT_SELF_DAMAGE = 12.f;
constexpr float RIOT_MAX_HORIZONTAL = 11.5f;
constexpr float RIOT_MAX_VERTICAL = 14.5f;
constexpr float RIOT_SHOT_INTERVAL = 1.8f;

struct RocketRiotRuntime {
    int epoch=0, life=0, serial=0, blasts=0, launches=0;
    std::map<int,int> impulseSeen; // projectile -> serial, cleared on life changes
    float jumpFlash=0;
};
Vec3 rocketRiotImpulse(const Vec3& blast,const Vec3& base,bool self);
class Game;
int runRocketRiotGameTests(Game&);
