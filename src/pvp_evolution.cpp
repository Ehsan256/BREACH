#include "pvp_evolution.h"

int pvpEvolutionWeapon(int stage) {
    static const int order[PVP_EVOLUTION_STAGES] = {
        0, 7, 8, 5, W_SPECTRE, W_BASTION, W_THUNDER, 2, 6, 3, W_SANDSTORM, 9, 1, 4
    };
    return order[stage < 0 ? 0 : stage >= PVP_EVOLUTION_STAGES ? PVP_EVOLUTION_STAGES - 1 : stage];
}
bool pvpEvolutionValidStage(int stage) { return stage >= 0 && stage < PVP_EVOLUTION_STAGES; }
