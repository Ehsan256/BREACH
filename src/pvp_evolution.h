#pragma once
#include "weapon_roster.h"

// One kill with every weapon in the shared arsenal, ending with the katana.
// These stable indices are the same on host and clients; the host owns the stage.
static const int PVP_EVOLUTION_STAGES = MODERN_WEAPON_COUNT;
int pvpEvolutionWeapon(int stage);
bool pvpEvolutionValidStage(int stage);

class Game;
int runPvpEvolutionTests(Game&);
int runPvpEvolutionNetTests(Game&);
