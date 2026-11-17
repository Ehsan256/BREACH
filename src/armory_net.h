#pragma once
#include "armory.h"
#include <string>

class Game;
enum ArmoryNetPolicy { ARMORY_NET_MODERN, ARMORY_NET_WW2, ARMORY_NET_EVOLUTION, ARMORY_NET_EXTRACTION, ARMORY_NET_JUGGERNAUT, ARMORY_NET_ROCKET_RIOT };
// Fourteen byte-sized stable IDs, hexadecimal; no whitespace or wire-supplied stat scalars.
constexpr int ARMORY_NET_TOKEN_SIZE = 28;
std::string netArmoryEncode(const armory::WeaponConfig&);
bool netArmoryDecode(const std::string&, armory::WeaponConfig&);
bool netArmoryAllowed(const armory::WeaponConfig&, ArmoryNetPolicy, int operatorId, int team, int evolutionWeapon=-1);
int netArmoryAttach(const armory::WeaponConfig&);
float netArmoryDamageCeiling(const armory::WeaponConfig&, bool head, bool cleave=false);
int runArmoryNetTests(Game&);
