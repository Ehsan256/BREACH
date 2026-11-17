#pragma once
#include "math.h"
#include "weapon_roster.h"
#include "rpg.h"
#include <map>

constexpr int RIOT_WEAPON = W_RPG;
// Fixed match rules: three times the stock RPG radius and one third its reload
// duration. Local rpg.cfg tuning must not change a competitor's Riot loadout.
constexpr float RIOT_BLAST_RADIUS = 7.5f * 3.f;
constexpr float RIOT_ENEMY_DAMAGE = 260.f;
constexpr float RIOT_SELF_DAMAGE = 12.f;
constexpr float RIOT_MAX_HORIZONTAL = 11.5f;
constexpr float RIOT_MAX_VERTICAL = 14.5f;
constexpr float RIOT_RELOAD_TIME = 3.4f / 3.f;
constexpr float RIOT_SHOT_INTERVAL = RIOT_RELOAD_TIME - .08f; // bounded network jitter allowance
rpg::Config rocketRiotRocketConfig();

struct RocketRiotRuntime {
    int epoch=0, life=0, serial=0, blasts=0, launches=0;
    std::map<int,int> impulseSeen; // projectile -> serial, cleared on life changes
    float jumpFlash=0;
};
Vec3 rocketRiotImpulse(const Vec3& blast,const Vec3& base,bool self);
class Game;
int runRocketRiotGameTests(Game&);
