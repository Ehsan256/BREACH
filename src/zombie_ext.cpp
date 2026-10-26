#include "game.h"

// ---------------------------------------------------------------------------------------------------------------------
// Zombie tuning constants (one block, plan section 13). Other translation units see the extern declarations in game.h.
// ---------------------------------------------------------------------------------------------------------------------
const float ZOMBIE_HP_GROWTH = 1.20f;        // zombie base health +20% of the current value per wave
const float ZOMBIE_COUNT_GROWTH = 1.15f;     // wave spawn count +15% per wave
const int MAX_ZOMBIES_ALIVE = 70;            // hard ceiling for every zombie spawn, wave or special
const int ZOMBIE_ALIVE_CAP_MAX = 40;         // wave spawner stops adding while this many are alive
