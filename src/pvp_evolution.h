#pragma once
#include "weapon_roster.h"

// Two independently shuffled gun rotations, followed by one final katana.
// The host chooses 20, 30 or 40 guns per rotation before deploying.
constexpr int PVP_EVOLUTION_ROTATIONS = 2;
constexpr int PVP_EVOLUTION_STAGES = 41; // default: 20 guns twice, then katana
constexpr int PVP_EVOLUTION_MAX_STAGES = 81;
inline int pvpEvolutionGunCount(int count) { return count==30||count==40?count:20; }
inline int pvpEvolutionStageCount(int count) { return PVP_EVOLUTION_ROTATIONS*pvpEvolutionGunCount(count)+1; }
constexpr float PVP_EVOLUTION_COMBO_SECONDS=10.f;
constexpr float PVP_EVOLUTION_PULSE_PERIOD=12.f;
constexpr float PVP_EVOLUTION_PULSE_SECONDS=2.f;
constexpr int PVP_EVOLUTION_COMEBACK_DEATHS=3;
enum PvpEvolutionReward { PVP_EVO_BOUNTY=1, PVP_EVO_FINAL=2 };
struct PvpEvolutionRun {
    int deathsAtStage=0,combo=0,event=0,flags=0;
    float comboUntil=0,eventAt=0,heal=0;
    // Host-only fire budget. Three arriving burst hits may be batched by UDP;
    // sustained reports cannot exceed the real three-round/recovery cycle.
    int burstLife=0;
    float burstTokens=3.f,burstAt=-1.f;
};
int pvpEvolutionWeapon(int stage);
int pvpEvolutionWeapon(int stage,unsigned seed);
int pvpEvolutionWeapon(int stage,unsigned seed,int gunsPerRotation);
unsigned pvpEvolutionNextSeed(unsigned previous);
bool pvpEvolutionValidStage(int stage);
// Applied by the host after ordinary hit validation/falloff and before armor.
// Every pellet must still connect; the launcher still needs an armed blast.
float pvpEvolutionDamageMultiplier(int weapon,float distance);
bool pvpEvolutionAcceptBurst(PvpEvolutionRun& run,int life,float now,int weapon=W_TRIDENT);   // every PvP mode, any burst gun
struct PvpMatch;
struct PvpPlayer;
// Finalists stay exposed through spawn protection; ties do not hide them.
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player);

class Game;
int runPvpEvolutionTests(Game&);
int runPvpEvolutionNetTests(Game&);
