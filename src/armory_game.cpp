#include "game.h"
#include "armory_game.h"
#include <algorithm>
#include <cmath>

namespace {
bool configured(const WeaponState& state, int weapon) {
    return state.armoryConfigured && state.configuration.weapon == weapon;
}
armory::WeaponConfig deployedConfig(const WeaponState& state, int weapon) {
    if (configured(state, weapon)) return state.configuration;
    return armory::fromLegacy(weapon, state.optic, state.suppressor, state.grip);
}
}

WeaponDef armoryWeaponDef(const WeaponState& state, int weapon) {
    return armory::resolveWeapon(deployedConfig(state, weapon));
}

int weaponMagSizeAt(const WeaponState& state, int weapon, int level) {
    if (weapon < 0 || weapon >= WEAPON_COUNT) return 0;
    const int base = armoryWeaponDef(state, weapon).magSize;
    if (base <= 0) return 0;
    return base + (int)std::floor(base * (upgEffect(level, WEAPONS[weapon].kind).mag - 1.0f) + 0.5f);
}
int weaponMagSize(const WeaponState& state, int weapon) {
    if (weapon < 0 || weapon >= WEAPON_COUNT) return 0;
    return weaponMagSizeAt(state, weapon, g_upgLocal.lvl[weapon]);
}
int weaponMaxReserve(const WeaponState& state, int weapon) {
    (void)state; // Magazine attachments change the magazine, not the reserve-ammunition budget.
    return upgMaxReserve(weapon);
}
float weaponReloadScale(const WeaponState& state, int weapon) {
    if (weapon < 0 || weapon >= WEAPON_COUNT) return 1.0f;
    return armoryWeaponDef(state, weapon).reloadTime / WEAPONS[weapon].reloadTime * upgReloadMul(weapon);
}
float weaponAdsDuration(const WeaponState& state, int weapon) {
    return armory::resolve(deployedConfig(state, weapon)).ads;
}
float weaponSprintFireDelay(const WeaponState& state, int weapon) {
    return armory::resolve(deployedConfig(state, weapon)).sprintDelay;
}
float weaponMovementMul(const WeaponState& state, int weapon) {
    return armory::resolve(deployedConfig(state, weapon)).move;
}
float weaponNoiseMul(const WeaponState& state, int weapon) {
    return armory::resolve(deployedConfig(state, weapon)).noise;
}
float weaponShotSpread(const WeaponState& state, int weapon, float adsT, float adsE,
                       float speed, float bob, float bloom) {
    const WeaponDef d = armoryWeaponDef(state, weapon);
    float spread = lerpf(d.spreadHip, d.spreadAds, adsT) * upgSpreadMul(weapon);
    spread *= 1.0f + speed * 0.025f + bob * 0.28f;
    spread += bloom * bloomAdsScale(adsE);
    return std::max(spread, deg2rad(0.05f));
}
