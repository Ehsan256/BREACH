#pragma once
#include "math.h"
#include "weapon_roster.h"
#include "rpg.h"
#include <map>

constexpr int RIOT_WEAPON = W_RPG;
// Fixed match rules: 2.5 times smaller than the former 22.5m blast. Damage
// stays unchanged; event multipliers are chosen by the host at launch time.
constexpr float RIOT_BLAST_RADIUS = 9.f;
constexpr float RIOT_ENEMY_DAMAGE = 260.f;
constexpr float RIOT_SELF_DAMAGE = 12.f;
constexpr float RIOT_MAX_HORIZONTAL = 11.5f;
constexpr float RIOT_MAX_VERTICAL = 14.5f;
constexpr float KNOCKOUT_RPG_RADIUS = RIOT_BLAST_RADIUS * .5f;
constexpr float KNOCKOUT_MAX_HORIZONTAL = 16.f;
constexpr float KNOCKOUT_MAX_VERTICAL = 20.f;
constexpr float RIOT_RELOAD_TIME = 3.4f / 3.f;
constexpr float RIOT_SHOT_INTERVAL = RIOT_RELOAD_TIME - .08f; // bounded network jitter allowance
rpg::Config rocketRiotRocketConfig();

struct RocketRiotRuntime {
    int epoch=0, life=0, serial=0, blasts=0, launches=0;
    std::map<int,int> impulseSeen; // projectile -> serial, cleared on life changes
    float jumpFlash=0;
};
Vec3 rocketRiotImpulse(const Vec3& blast,const Vec3& base,bool self,float radius=RIOT_BLAST_RADIUS,bool knockout=false);
class Game;
int runRocketRiotGameTests(Game&);
