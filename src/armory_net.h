#pragma once
#include "armory.h"
#include <string>

class Game;
namespace loadout { struct LoadoutPolicy; }
enum ArmoryNetPolicy { ARMORY_NET_MODERN, ARMORY_NET_WW2, ARMORY_NET_EVOLUTION, ARMORY_NET_EXTRACTION, ARMORY_NET_JUGGERNAUT, ARMORY_NET_ROCKET_RIOT };
// Fourteen byte-sized stable IDs, hexadecimal; no whitespace or wire-supplied stat scalars.
constexpr int ARMORY_NET_TOKEN_SIZE = 28;
std::string netArmoryEncode(const armory::WeaponConfig&);
bool netArmoryDecode(const std::string&, armory::WeaponConfig&);
bool netArmoryAllowed(const armory::WeaponConfig&, ArmoryNetPolicy, int operatorId, int team, int evolutionWeapon=-1);
int netArmoryAttach(const armory::WeaponConfig&);
float netArmoryDamageCeiling(const armory::WeaponConfig&, bool head, bool cleave=false);
// Loadout descriptor: the four builds, then melee, lethal, tactical, field upgrade, three perks and three streaks as bytes.
constexpr int LOADOUT_NET_TOKEN_SIZE = ARMORY_NET_TOKEN_SIZE*armory::GUN_SLOTS + 20;
std::string netLoadoutEncode(const armory::Loadout&);              // "" when a build cannot be encoded
bool netLoadoutDecode(const std::string&, armory::Loadout&);       // shape and weapon builds; legality is netLoadoutValidate
// Makes the class legal for the mode and returns how many choices were rejected. Weapon rules apply only where the
// mode lets the player choose weapons. XP unlocks live in the owner's profile: the host cannot verify them.
int netLoadoutValidate(armory::Loadout&, const loadout::LoadoutPolicy&, int operatorId, int team);
int runArmoryNetTests(Game&);
