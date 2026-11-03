#pragma once
#include "math.h"
#include <vector>
#include <cstdint>

struct Enemy;
class Game;

// Presentation only: these never change damage, movement, hitboxes or aim input.
constexpr int COMBAT_DEBRIS_LIMIT = 96;
constexpr int COMBAT_SHOCK_LIMIT = 8;
struct CombatDebris {
    Vec3 pos,vel,angles,spin,size;
    float age=0,lifetime=5;
    int material=0,bounces=0;
    bool resting=false;
};
struct CombatShock {float delay=0,strength=0;};
struct CombatReactionState {
    std::vector<CombatDebris> debris;
    std::vector<CombatShock> shocks;
    uint32_t serial=0;
    float debrisSoundCooldown=0;
};

// Source is the attacker/blast position, not the point where the bullet hits.
// Must be called once per accepted hit (network events are deduplicated by caller).
void combatImpactPose(Enemy& actor,const Vec3& source,float damage,bool head,bool killed);
float combatShockStrength(float distance,float radius,bool covered);
bool combatAudioRegression();
int runCombatReactionTests(Game& game);
