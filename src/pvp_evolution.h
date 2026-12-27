#pragma once
#include "weapon_roster.h"

// Any number of different guns, then one final katana.
// The host chooses how many (1..PVP_EVOLUTION_MAX_GUNS) before deploying.
constexpr int PVP_EVOLUTION_MAX_GUNS = 80;
constexpr int PVP_EVOLUTION_DEFAULT_GUNS = 40;
constexpr int PVP_EVOLUTION_STAGES = PVP_EVOLUTION_DEFAULT_GUNS+1; // default ladder, katana included
constexpr int PVP_EVOLUTION_MAX_STAGES = PVP_EVOLUTION_MAX_GUNS+1;
inline int pvpEvolutionGunCount(int count) { return count<1?1:count>PVP_EVOLUTION_MAX_GUNS?PVP_EVOLUTION_MAX_GUNS:count; }
inline int pvpEvolutionStageCount(int count) { return pvpEvolutionGunCount(count)+1; }
constexpr float PVP_EVOLUTION_COMBO_SECONDS=10.f;
constexpr int PVP_EVOLUTION_MOMENTUM=9;          // chained kills before momentum (speed and card) starts
constexpr float PVP_EVOLUTION_PULSE_PERIOD=12.f;
constexpr float PVP_EVOLUTION_PULSE_SECONDS=2.f;
constexpr int PVP_EVOLUTION_COMEBACK_DEATHS=3;
enum PvpEvolutionReward { PVP_EVO_BOUNTY=1, PVP_EVO_FINAL=2 };
// Host switches (matchset::Config::evolutionFun). All off = the plain gun ladder.
enum EvoFunRule { EVO_RULE_SLAP=1, EVO_RULE_GOLD=2, EVO_RULE_BOX=4, EVO_RULE_BOOST=8, EVO_RULE_ALL=15 };
// Slap of shame. A melee kill (weapon -2) with a gun in hand never promotes: only the current gun does.
// A katana holder has no gun to slap with - their swing is the winning weapon - and never loses the katana.
constexpr float PVP_EVO_SLAP_HEAL=50.f;
constexpr float PVP_EVO_SLAP_SPAWN_GRACE=4.f;    // no gun lost right after a respawn
constexpr float PVP_EVO_SLAP_VICTIM_GRACE=10.f;  // nor twice in a row
constexpr float PVP_EVO_SLAP_PAIR_GRACE=30.f;    // nor to the same player again
// No single katana hit takes a full-health (100) player down in Evolution, whatever the attack or bonus.
constexpr float PVP_EVO_KATANA_HIT=60.f,PVP_EVO_KATANA_REPEAT=.18f;
constexpr float PVP_EVO_GOLD_SPEED=1.10f;
struct PvpEvolutionRun {
    int deathsAtStage=0,combo=0,event=0,flags=0;
    float comboUntil=0,eventAt=0,heal=0;
    int rev=0;                      // rises with every stage change: a lost gun is news, an old packet is not
    // Host only, never sent.
    float spawnAt=-100,slapGuard=-100,katanaAt=-100;
    int katanaBy=0,katanaLife=0;
    bool skipReady=false;           // underdog boost: the next gun kill is worth two
    // Host-only fire budget. Three arriving burst hits may be batched by UDP;
    // sustained reports cannot exceed the real three-round/recovery cycle.
    int burstLife=0;
    float burstTokens=3.f,burstAt=-1.f;
};
int pvpEvolutionWeapon(int stage);
int pvpEvolutionWeapon(int stage,unsigned seed);
int pvpEvolutionWeapon(int stage,unsigned seed,int guns);
unsigned pvpEvolutionNextSeed(unsigned previous);
bool pvpEvolutionValidStage(int stage);
// Applied by the host after ordinary hit validation/falloff and before armor.
// Every pellet must still connect; the launcher still needs an armed blast.
float pvpEvolutionDamageMultiplier(int weapon,float distance);
// Host: damage of one katana hit on `victim`, 0 when the same swing arrives twice.
float pvpEvolutionKatanaDamage(PvpEvolutionRun& victim,int attacker,int victimLife,float now,float damage);
// The gun everybody borrows during a mystery box gun shuffle.
int pvpEvolutionShuffleGun(unsigned seed,int serial,int player);
bool pvpEvolutionAcceptBurst(PvpEvolutionRun& run,int life,float now,int weapon=W_TRIDENT);   // every PvP mode, any burst gun
struct PvpMatch;
struct PvpPlayer;
// Finalists stay exposed through spawn protection; ties do not hide them.
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player);

class Game;
int runPvpEvolutionTests(Game&);
int runPvpEvolutionNetTests(Game&);
