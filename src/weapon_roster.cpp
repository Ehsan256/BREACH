#include "weapon_roster.h"

// One revolver is enough: RV-03 Kingsnake works in loadouts and Evolution, the MARSHAL .357 only ever was in Evolution.
static const int RETIRED_REVOLVER = W_MARSHAL;

// The one rule for guns that are out of play: no loadout, wheel, Evolution ladder, bot, shop or reward
// offers them and the host refuses them. Their IDs stay reserved so saves and network IDs keep their meaning.
bool isHiddenWeapon(int w) {
    if (w == RETIRED_REVOLVER) return true;
    switch (w) {
        // Expansion guns in play.
        case W_EXP_WHIRLWIND: case W_EXP_JACKHAMMER: case W_EXP_BLACKFIN: case W_EXP_FUSEBOX: return false;
        // Near-copies of the M4, of each other, of the SPAS-12, of the SR-01 and of the heavier LMGs.
        case W_ARSENAL_AR_01: case W_ARSENAL_AR_05: case W_ARSENAL_AR_07: case W_ARSENAL_AR_10:
        case W_ARSENAL_SMG_01: case W_ARSENAL_SMG_02: case W_ARSENAL_SMG_04: case W_ARSENAL_SMG_07: case W_ARSENAL_SMG_08:
        case W_ARSENAL_SG_01: case W_ARSENAL_SR_03: case W_ARSENAL_LMG_04:
        case W_ARSENAL_RV_01: case W_ARSENAL_RV_04:
        // One rocket launcher (RPG-7) and three grenade launchers (M320, Fusebox, Skipjack) are enough.
        case W_ARSENAL_SP_01: case W_ARSENAL_SP_03: return true;
        default: return isExpansionWeapon(w);
    }
}

namespace {
struct Playable {
    int id[WEAPON_COUNT], count = 0;
    Playable() { for (int w = 0; w < WEAPON_COUNT; ++w) if (!isHiddenWeapon(w)) id[count++] = w; }
};
const Playable& playable() { static const Playable list; return list; }
}
int playableWeaponCount() { return playable().count; }
int playableWeapon(int row) { return row >= 0 && row < playable().count ? playable().id[row] : -1; }

bool operatorCanUseWeapon(int w, int skin) {
    if (isHiddenWeapon(w)) return false;
    return isArsenalWeapon(w) || w == W_FLINTKNOCK || w == W_RPG || (w >= 0 && w < MODERN_WEAPON_COUNT && (w < STANDARD_WEAPON_COUNT || w == signatureWeapon(skin)));
}

int nextOperatorWeapon(int w, int dir, int skin) {
    for (int n = 0; n < WEAPON_COUNT; ++n) {
        w = (w + (dir < 0 ? -1 : 1) + WEAPON_COUNT) % WEAPON_COUNT;
        if (w != W_RPG && operatorCanUseWeapon(w, skin)) return w;   // the RPG has its own key / X menu row, the wheel keeps its old loop
    }
    return 0;
}
