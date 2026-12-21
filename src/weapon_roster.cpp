#include "weapon_roster.h"

// Retired (kept in code, not selectable): RV-01 Outlaw, RV-04 Pilgrim and SP-03 Quake.
// Handguns in play: DEAGLE .50, MARSHAL .357, RV-03 Kingsnake and the Flint-Knock.
bool isRemovedWeapon(int w) {
    return w == W_ARSENAL_RV_01 ||
           w == W_ARSENAL_RV_04 || w == W_ARSENAL_SP_03;
}

bool operatorCanUseWeapon(int w, int skin) {
    if (isRemovedWeapon(w) || isExpansionWeapon(w)) return false;
    return isArsenalWeapon(w) || w == W_FLINTKNOCK || w == W_RPG || (w >= 0 && w < MODERN_WEAPON_COUNT && (w < STANDARD_WEAPON_COUNT || w == signatureWeapon(skin)));
}

int nextOperatorWeapon(int w, int dir, int skin) {
    for (int n = 0; n < WEAPON_COUNT; ++n) {
        w = (w + (dir < 0 ? -1 : 1) + WEAPON_COUNT) % WEAPON_COUNT;
        if (w != W_RPG && operatorCanUseWeapon(w, skin)) return w;   // the RPG has its own key / X menu row, the wheel keeps its old loop
    }
    return 0;
}
