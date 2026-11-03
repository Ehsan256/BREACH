#pragma once
#include "armory.h"

struct WeaponDef;
struct WeaponState;
struct ReloadState;
class Game;

// The deployed state is authoritative; profile/menu changes take effect at the next spawn.
WeaponDef armoryWeaponDef(const WeaponState& state, int weapon);
int weaponMagSize(const WeaponState& state, int weapon);
int weaponMagSizeAt(const WeaponState& state, int weapon, int upgradeLevel);
int weaponMaxReserve(const WeaponState& state, int weapon);
float weaponReloadScale(const WeaponState& state, int weapon);
// Actual full reload duration with no wave upgrades; a tactical shell reload starts with one round.
float weaponBuildReloadDuration(const armory::WeaponConfig& config, bool empty = true);
ReloadState weaponBuildReloadState(const armory::WeaponConfig& config, bool empty);
float weaponAdsDuration(const WeaponState& state, int weapon);
float weaponSprintFireDelay(const WeaponState& state, int weapon);
float weaponMovementMul(const WeaponState& state, int weapon);
float weaponNoiseMul(const WeaponState& state, int weapon);
float weaponShotSpread(const WeaponState& state, int weapon, float adsT, float adsE,
                       float speed, float bob, float bloom);
int runArmoryGameTests(Game& game);
