#pragma once
#include "weapon_roster.h"

// One kill with every weapon in the shared arsenal, ending with the katana.
// These stable indices are the same on host and clients; the host owns the stage.
static const int PVP_EVOLUTION_STAGES = MODERN_WEAPON_COUNT + EVOLUTION_EXTRA_COUNT;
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
unsigned pvpEvolutionNextSeed(unsigned previous);
bool pvpEvolutionValidStage(int stage);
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
