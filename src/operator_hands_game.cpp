#include "game.h"

int Game::viewHandSkin() const {
    if(infectionShapeHuman(pvpLocalId()))return pvpm.find(pvpLocalId())->infection.shape.skin;
    // Match the visible operator. Period soldiers use neutral service gloves.
    if(worldWarOn())return 4;
    return g_set.skin>=0 && g_set.skin<SKIN_COUNT ? g_set.skin : 4;
}
