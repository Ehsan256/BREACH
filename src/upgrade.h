#pragma once
// Weapon level upgrades for the wave modes (zombie + survival): pure rules (costs, per-level effects, purchase validation, wire lines)
// plus the small Game glue declared in game.h (upgrade.cpp). Levels 0..UPG_MAX_LEVEL per weapon, bought with the match points (`score`).
//
// Multiplayer is host-authoritative: a client sends "UP B <weapon> <kind>" (reliable), the host validates the points / level and answers the
// owner with "UP R <ok> <weapon> <kind> <points>"; the new level table is broadcast as "UP L <player> <l0> .. <l11>" (to everybody, reliable,
// again whenever a player joins, so late joiners see everyone's levels). In co-op the points are the shared team pool the host already owns.
#include <string>
#include <map>
#include <vector>
#include "weapon_bits.h"

static const int UPG_SLOTS = WEAPON_STORAGE_CAP; // >= WEAPON_COUNT (static_assert in upgrade.cpp)
static const int UPG_MAX_LEVEL = 5;

enum UpgKind { UK_LEVEL = 0, UK_AMMO = 1, UK_ARMOR = 2, UK_COUNT };

struct UpgLevels { int lvl[UPG_SLOTS] = {0}; };

// Per-level multipliers for one weapon at one level (1.0 = unchanged). weaponKind: 0 firearm, 1 melee, 2 launcher (WeaponDef::kind).
struct UpgEffect {
    float damage = 1, mag = 1, reserve = 1, rpm = 1;
    float reloadTime = 1;      // multiplier on the reload duration (< 1 = faster)
    float spread = 1, recoil = 1;
};
UpgEffect upgEffect(int level, int weaponKind);

int  upgCost(int weapon, int toLevel);            // points for buying level `toLevel` (1..5); 0 = not buyable
int  upgAmmoCost();                               // refill every weapon
int  upgArmorCost();
static const float UPG_ARMOR_GIVE = 50.0f;

// Result of one purchase attempt. Pure: touches only the level table and the points it is handed.
struct UpgResult { bool ok = false; int cost = 0; int newLevel = 0; const char* why = ""; };
UpgResult upgPurchase(UpgLevels& lv, int& points, int weapon, int kind, bool allowed, bool armorFull = false);

// wire
std::string upgEncodeBuy(int weapon, int kind);
bool upgDecodeBuy(const char* line, int& weapon, int& kind);
std::string upgEncodeLevels(int player, const UpgLevels& lv);
bool upgDecodeLevels(const char* line, int& player, UpgLevels& lv);
std::string upgEncodeReply(bool ok, int weapon, int kind, int points);
bool upgDecodeReply(const char* line, bool& ok, int& weapon, int& kind, int& points);

// Host-side handling of one request line from `player`: validates, spends points, updates the table of that player.
// Returns the reply line for the owner (empty = malformed, ignore). `levelsChanged` tells the caller to broadcast the table.
std::string upgHostRequest(std::map<int, UpgLevels>& table, int player, const char* line, int& points, bool allowed, bool& levelsChanged,
                           bool& grantAmmo, bool& grantArmor);

// ---- the LOCAL player's levels: read by weapon_logic / damage / HUD code. Zero outside the wave modes and after a restart.
extern UpgLevels g_upgLocal;
float upgDamageMul(int w);
int   upgMagSizeAt(int w, int level);       // magazine capacity of weapon w at a level (pure, from WeaponDef)
int   upgMaxReserveAt(int w, int level);
int   upgMagSize(int w);          // effective magazine capacity (base WeaponDef::magSize at level 0)
int   upgMaxReserve(int w);
float upgRpmMul(int w);
float upgReloadMul(int w);
float upgSpreadMul(int w);
float upgRecoilMul(int w);
bool  upgIsMax(int w);
std::string upgWeaponName(int w);   // "M4A1 CARBINE +2", "... MAX" at level 5

// ---- menu / sync state (a member of Game)
struct UpgUi {
    bool open = false, autoOpened = false;
    int  sel = 0;
    bool prevClear = false;
    float msgT = 0; std::string msg; bool msgOk = true;
    float pendingT = 0;                      // client: a request is in flight
    std::map<int, UpgLevels> table;          // host: levels of every player (key = net id); client: levels of the others
    bool dirty = true;                       // host: broadcast the table
    int lastJoined = -1;
    float flash = 0;
    int boughtTotal = 0;                     // stats / tests
};

int runUpgradeTests(class Game& g);   // upgrade_test.cpp
