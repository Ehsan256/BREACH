#pragma once
// Account inventory and saved builds. No Game, renderer or network dependencies.
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "weapon_bits.h"
#include "weapon_roster.h"

struct WeaponDef;
namespace prog { struct Profile; struct Class; }

namespace armory {
// Assigning an occupied weapon swaps slots, keeping number keys unambiguous.
bool assignWeaponKey(std::array<int,10>& keys, int slot, int weapon);
void normalizeWeaponKeys(std::array<int,10>& keys);
constexpr int WEAPON_CAP = WEAPON_STORAGE_CAP, INITIAL_LOADOUTS = 3, MAX_LOADOUTS = 12, STICKER_COUNT = 8;
enum Slot { OPTIC, MUZZLE, BARREL, UNDERBARREL, MAGAZINE, STOCK, AMMUNITION, SLOT_COUNT };
// Persisted IDs: never reorder. Zero means the weapon's stock part in every slot.
enum AttachmentId { ATT_STOCK = 0, IRON_SIGHT, RED_DOT, ACOG, SCOPE, SUPPRESSOR, FOREGRIP,
    LONG_BARREL, COMPACT_BARREL, EXTENDED_MAG, LIGHTWEIGHT_STOCK, STABLE_STOCK,
    HIGH_VELOCITY_AMMO, SOFT_POINT_AMMO, COMPENSATOR, QUICK_MAG, ATTACHMENT_COUNT };
enum Category { ASSAULT_RIFLE, SMG, LMG, SNIPER, SHOTGUN, PISTOL, LAUNCHER, MELEE, CATEGORY_COUNT };
enum Collection { STANDARD, SIGNATURE, WORLD_WAR_II, EVOLUTION_COLLECTION };
struct WeaponMeta { int weapon; Category category; Collection collection; int operatorId; };
struct EquipmentDef { int id; const char* name; bool loadoutAllowed; };
struct Effects {
    float damage = 1, range = 1, rpm = 1, spread = 1, recoil = 1;
    float movement = 1, ads = 1, reload = 1, magazine = 1, noise = 1, sprintDelay = 1;
};
struct AttachmentDef {
    int id; Slot slot; const char* name; const char* description;
    WeaponBits weaponMask; long xp; Effects effects; int optic = -1; bool suppressed = false;
};
struct WeaponConfig {
    int weapon = W_M4;
    std::array<int, SLOT_COUNT> attachments{};
    int skin = 0, charm = -1;
    std::array<int, 4> stickers{};
};
struct Loadout {
    std::string name = "LOADOUT";
    WeaponConfig build[2];
    int melee = 0, grenade = 0, perk = 0;
    std::array<int, 3> gadgets{{0, 1, 2}}; // Stable GrenadeType IDs, never mode-pool indices.
    Loadout() { build[1].weapon = W_DEAGLE; }   // G22 retired: the DEAGLE .50 is the default sidearm
};
struct Inventory {
    // Ownership is independent of selection, compatibility, XP and base-weapon ownership.
    std::array<bool, WEAPON_CAP> weapons{};
    std::set<std::pair<int, int>> attachments, skins; // (weapon, item ID)
    std::set<int> charms, stickers;
    std::vector<Loadout> loadouts;
    int active = -1; // -1 preserves the legacy Arsenal start-weapon choice
    Inventory();   // all existing weapons accessible; three initial loadouts
};
enum ValidationMode { OWNED, COMPATIBILITY_ONLY };
struct EffectiveStats {
    int weapon = 0, magazine = 0, optic = 0;
    float damage = 0, rpm = 0, range = 0, spreadHip = 0, spreadAds = 0, recoil = 0;
    float reload = 0, ads = 0, sprintDelay = 0, move = 1, noise = 1; // move/noise multiply existing movement/noise rules
    float falloffStart = 0, falloffEnd = 0, adsFov = 0;
    bool suppressed = false;
};

const std::vector<WeaponMeta>& weaponDefs();
const WeaponMeta* weaponMeta(int weapon);
const char* weaponName(int weapon); // uses the existing WEAPONS names
const char* categoryName(int category);
const char* slotName(int slot);
const std::vector<EquipmentDef>& equipmentDefs();
const std::vector<AttachmentDef>& attachmentDefs();
const AttachmentDef* attachmentDef(int id); // 0 is contextual stock; returns nullptr
bool compatible(int weapon, int slot, int attachment);
bool slotSupported(int weapon, int slot);
bool eligible(int weapon, int operatorId, bool worldWar = false, int team = 0);
bool ownsWeapon(const Inventory&, int weapon);
bool ownsAttachment(const Inventory&, int weapon, int attachment);
bool ownsSkin(const Inventory&, int weapon, int skin);
bool ownsCharm(const Inventory&, int charm);
bool ownsSticker(const Inventory&, int sticker);
bool grantWeapon(Inventory&, int weapon);
bool grantAttachment(Inventory&, int weapon, int attachment);
bool grantSkin(Inventory&, int weapon, int skin);
bool grantCharm(Inventory&, int charm);
bool grantSticker(Inventory&, int sticker);
void refreshUnlocks(prog::Profile&); // additive XP/level grants, never revokes ownership
int normalize(WeaponConfig&, const Inventory* inventory = nullptr, ValidationMode mode = COMPATIBILITY_ONLY);
int normalize(Loadout&, const prog::Profile&, ValidationMode mode = OWNED);
int normalizeGadgets(std::array<int, 3>&);
void sanitize(prog::Profile&);
EffectiveStats resolve(const WeaponConfig&); // compatibility-only; cosmetics never affect stats
WeaponDef resolveWeapon(const WeaponConfig&); // copy of WEAPONS with effective scalar balance
WeaponConfig fromLegacy(int weapon, int optic, bool suppressor, bool grip, int skin = 0, int charm = -1);
void migrateLegacy(prog::Profile&); // called exactly once when reading version 1
Loadout defaultLoadout(int index);
int createLoadout(Inventory&, const std::string& name = ""); // index or -1 at cap
bool renameLoadout(Inventory&, int index, const std::string& name);
int duplicateLoadout(Inventory&, int index); // new index or -1
bool deleteLoadout(Inventory&, int index); // deleting the last slot resets it
bool activateLoadout(Inventory&, int index); // -1 selects legacy Arsenal
const Loadout* activeLoadout(const Inventory&);
} // namespace armory

int runArmoryTests();
