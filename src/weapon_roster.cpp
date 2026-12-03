#include "weapon_roster.h"

// Retired weapons: G22, M1911A1, P38, HG-01..06, RV-01, RV-02, RV-04 and SP-03 Quake. IDs stay reserved so saves and net ids remain valid.
// Surviving handguns: DEAGLE .50 (9), MARSHAL .357 and RV-03 Kingsnake.
bool isRemovedWeapon(int w) {
    return w == 1 || w == W_M1911 || w == W_P38 || isArsenalPistol(w) || w == W_ARSENAL_RV_01 || w == W_ARSENAL_RV_02 ||
           w == W_ARSENAL_RV_04 || w == W_ARSENAL_SP_03;
}

bool operatorCanUseWeapon(int w, int skin) {
    if (isRemovedWeapon(w) || isExpansionWeapon(w)) return false;
    return isArsenalWeapon(w) || w == W_RPG || (w >= 0 && w < MODERN_WEAPON_COUNT && (w < STANDARD_WEAPON_COUNT || w == signatureWeapon(skin)));
}

int nextOperatorWeapon(int w, int dir, int skin) {
    for (int n = 0; n < WEAPON_COUNT; ++n) {
        w = (w + (dir < 0 ? -1 : 1) + WEAPON_COUNT) % WEAPON_COUNT;
        if (w != W_RPG && operatorCanUseWeapon(w, skin)) return w;   // the RPG has its own key / X menu row, the wheel keeps its old loop
    }
    return 0;
}
