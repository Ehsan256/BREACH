#pragma once
// Loadout core. The saved data is armory::Loadout (armory.h); this file owns the two rules around it:
//   loadoutPolicy(mode, role)       the single place that decides what a mode lets the player choose
//   applyLoadout(game, l, when)     the single path that issues a class into the live inventory
// Equipment, perks and scorestreaks are carried in Game::liveLoadout for their own systems to read.
#include <vector>
#include "armory.h"
#include "armory_net.h"

class Game;

namespace loadout {
enum Slot { SLOT_GUNS, SLOT_MELEE, SLOT_LETHAL, SLOT_TACTICAL, SLOT_FIELD_UPGRADE, SLOT_PERKS, SLOT_STREAKS, SLOT_COUNT };
enum SlotRule { EDITABLE, FIXED, HIDDEN };   // chosen by the player / assigned by the mode / does not exist in the mode
// Who issues the weapons. Only KIT_PLAYER carries "your class and nothing else".
enum Kit { KIT_PLAYER, KIT_WORLD_WAR, KIT_EXTRACTION, KIT_INFECTION_SURVIVOR, KIT_INFECTED, KIT_EVOLUTION, KIT_ROCKET, KIT_KNIVES, KIT_CHRISTMAS, KIT_HUNT };
enum Role { ROLE_PLAYER, ROLE_JUGGERNAUT, ROLE_INFECTED };
struct ModeId { int game = 0; int pvp = -1; };   // GameMode, and PvpMode while a match is running

struct LoadoutPolicy {
    SlotRule slot[SLOT_COUNT] = {};
    Kit kit = KIT_PLAYER;
    bool splitEquipment = true;                  // lethal / tactical / field upgrade come from the class
    bool allWeaponsOption = false;               // Practice: the player may keep the whole arsenal instead
    bool stockBuilds = false;                    // peers see stock weapons, never saved attachments or cosmetics
    ArmoryNetPolicy net = ARMORY_NET_MODERN;     // how the host validates reported weapon builds
    const char* reason = "";                     // one line for locked slots, or the rule the class must follow
    const char* noExplosives = nullptr;          // set: launchers are not offered, issued or accepted, and this says why
    // Why a gun of the class cannot be used here; null when it can.
    const char* gunBlocked(int weapon) const { return noExplosives && armory::explosive(weapon) ? noExplosives : nullptr; }
    bool editable(Slot s) const { return slot[s] == EDITABLE; }
    bool weaponsEditable() const { return editable(SLOT_GUNS); }
    bool anyEditable() const { for (SlotRule r : slot) if (r == EDITABLE) return true; return false; }
};
LoadoutPolicy loadoutPolicy(ModeId mode, Role role = ROLE_PLAYER);

// What the local player holds under the carry rule. restricted == false means no limit.
struct Carry {
    bool restricted = false;
    std::array<int, armory::GUN_SLOTS> guns{{-1, -1, -1, -1}};
    int melee = -1;                                 // W_KATANA, or -1 for the combat knife
    std::vector<int> extra;                         // bought or restored during the life (Zombie shop, checkpoint)
};
constexpr int KEY_KNIFE = -2;                       // Game::loadoutKeyWeapon: the key is a knife strike
}

enum class ApplyWhen { Spawn, GraceSwap };
// Issues the class into the live inventory under the current mode's policy. Spawn refills; GraceSwap also
// drops whatever the hands were doing and is refused (false) when nothing is editable or the player is not alive.
// Returns true when the class's weapons were deployed.
bool applyLoadout(Game& game, const armory::Loadout& selected, ApplyWhen when);
int runLoadoutTests(Game& game);
