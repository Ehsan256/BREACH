#pragma once
#include "weapon_roster.h"

// Two independently shuffled gun rotations, followed by one final katana.
// The host chooses 10 (short, for small groups), 20, 30 or 40 guns per
// rotation before deploying.
constexpr int PVP_EVOLUTION_ROTATIONS = 2;
constexpr int PVP_EVOLUTION_STAGES = 41; // default: 20 guns twice, then katana
constexpr int PVP_EVOLUTION_MAX_STAGES = 81;
inline int pvpEvolutionGunCount(int count) { return count==10||count==30||count==40?count:20; }
inline int pvpEvolutionStageCount(int count) { return PVP_EVOLUTION_ROTATIONS*pvpEvolutionGunCount(count)+1; }
constexpr float PVP_EVOLUTION_COMBO_SECONDS=10.f;
constexpr float PVP_EVOLUTION_PULSE_PERIOD=12.f;
constexpr float PVP_EVOLUTION_PULSE_SECONDS=2.f;
constexpr int PVP_EVOLUTION_COMEBACK_DEATHS=3;
// A racer this many stages behind the front earns comeback reload help after
// one fewer death; a leader this far ahead heals less per promotion.
constexpr int PVP_EVOLUTION_COMEBACK_GAP=5;
constexpr int PVP_EVOLUTION_SNOWBALL_LEAD=3;
constexpr int PVP_EVOLUTION_MELEE_WEAPON=-2; // gun-bash: demotes the victim, never advances the attacker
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
bool pvpEvolutionHardStage(int weapon);   // slow/trick stage: shaped rotations never open, cluster or close on it
unsigned pvpEvolutionNextSeed(unsigned previous);
bool pvpEvolutionValidStage(int stage);
// Slow, situational stages (launchers, shotguns, bolt snipers). Rotations are
// shaped so these never open a rotation, sit back to back, or close one.
bool pvpEvolutionHardStage(int weapon);
// Applied by the host after ordinary hit validation/falloff and before armor.
// Every pellet must still connect; the launcher still needs an armed blast.
float pvpEvolutionDamageMultiplier(int weapon,float distance);
bool pvpEvolutionAcceptBurst(PvpEvolutionRun& run,int life,float now);
struct PvpMatch;
struct PvpPlayer;
// Finalists stay exposed through spawn protection; ties do not hide them.
bool pvpEvolutionKatanaMarked(const PvpMatch& match,const PvpPlayer& player);

class Game;
int runPvpEvolutionTests(Game&);
int runPvpEvolutionNetTests(Game&);
