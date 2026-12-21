#include "game.h"

// Phase 7 tombstone: Castel (PVP_CASTEL, id 8) was removed in Phase 1 and
// its flag simulation is deleted here. The enum value, PV castleCarrier
// wire fields (always -1/-1), mode name and Wooden Palace map stay so old
// saves and net lines decode safely; pvpModeRemoved() keeps it unselectable
// and castelOn() can never be true again. See docs/PHASE7.md.
bool Game::castelOn() const { return false; }
void Game::castelUpdate(float) {}
void PvpMatch::castleRelease(int) { castleCarrier[0] = castleCarrier[1] = -1; }
void PvpMatch::tickCastel(const PvpLosFn&) {}
