#include "game.h"
#include "armory_game.h"
#include <algorithm>

using namespace prog;

namespace loadout {
LoadoutPolicy loadoutPolicy(ModeId mode, Role role) {
    LoadoutPolicy p;
    auto rule = [&](Slot first, Slot last, SlotRule r) { for (int s = first; s <= last; ++s) p.slot[s] = r; };
    auto assigned = [&](Kit kit, ArmoryNetPolicy net, const char* why) {
        rule(SLOT_PRIMARY, SLOT_STREAKS, FIXED);
        p.kit = kit; p.net = net; p.reason = why; p.splitEquipment = false;
        p.stockBuilds = net != ARMORY_NET_MODERN;
    };
    switch (mode.pvp) {
        case -1:
            if (mode.game == MODE_EXTRACTION) {
                rule(SLOT_PRIMARY, SLOT_MELEE, FIXED);
                p.kit = KIT_EXTRACTION; p.net = ARMORY_NET_EXTRACTION;
                p.reason = "CAMPAIGN ISSUES WEAPONS AND AMMUNITION";
            } else p.allWeaponsOption = mode.game == MODE_PRACTICE;
            break;
        case PVP_DEATH_RACE:
            p.net = ARMORY_NET_JUGGERNAUT;
            p.splitEquipment = false;
            rule(SLOT_LETHAL, SLOT_STREAKS, HIDDEN);
            p.reason = "ALL WEAPONS / VEHICLE CREW COMBAT";
            break;
        case PVP_JUGGERNAUT:
            p.net = ARMORY_NET_JUGGERNAUT;
            if (role == ROLE_JUGGERNAUT) {
                rule(SLOT_PRIMARY, SLOT_STREAKS, FIXED);
                p.reason = "THE JUGGERNAUT KEEPS THE KIT HELD WHEN PROMOTED";
            }
            break;
        case PVP_WW2:
            rule(SLOT_PRIMARY, SLOT_MELEE, FIXED);
            p.kit = KIT_WORLD_WAR; p.net = ARMORY_NET_WW2; p.stockBuilds = true; p.reason = "FACTION WEAPONS";
            break;
        case PVP_INFECTION:
            if (role == ROLE_INFECTED) assigned(KIT_INFECTED, ARMORY_NET_MODERN, "INFECTED FIGHT WITH THEIR CLAWS");
            else {
                rule(SLOT_PRIMARY, SLOT_MELEE, FIXED);
                rule(SLOT_LETHAL, SLOT_FIELD_UPGRADE, HIDDEN);
                p.kit = KIT_INFECTION_SURVIVOR; p.splitEquipment = false; p.reason = "SURVIVOR WEAPONS ARE ISSUED FOR THE ROUND";
            }
            break;
        case PVP_EVOLUTION: assigned(KIT_EVOLUTION, ARMORY_NET_EVOLUTION, "THE EVOLUTION LADDER ASSIGNS WEAPONS"); break;
        case PVP_ROCKET_RIOT:
        case PVP_KNOCKOUT: assigned(KIT_ROCKET, ARMORY_NET_ROCKET_RIOT, "RPG-7 ONLY"); break;
        case PVP_KNIVES: assigned(KIT_KNIVES, ARMORY_NET_MODERN, "THROWING KNIVES ONLY"); break;
        case PVP_CHRISTMAS: assigned(KIT_CHRISTMAS, ARMORY_NET_JUGGERNAUT, "YOUR CHRISTMAS ROLE ASSIGNS THE KIT"); break;
        case PVP_HUNT: assigned(KIT_HUNT, ARMORY_NET_EVOLUTION, "YOUR HUNT CLASS ASSIGNS THE KIT"); break;
        default: break; // TDM, FFA, Domination, S&D, Kill Confirmed, Hardpoint, Castel, Train: full create-a-class
    }
    return p;
}
}

// ---------------------------------------------------------------------------------------------------- live state
loadout::LoadoutPolicy Game::loadoutPolicyNow() const { return loadoutPolicyFor(pvpLocalId()); }
loadout::LoadoutPolicy Game::loadoutPolicyFor(int player) const {
    const int mode = pvpm.active ? pvpm.mode : -1;
    loadout::Role role = loadout::ROLE_PLAYER;
    if (mode == PVP_JUGGERNAUT && pvpm.juggernautId == player) role = loadout::ROLE_JUGGERNAUT;
    if (mode == PVP_INFECTION && infectionInfected(player)) role = loadout::ROLE_INFECTED;
    return loadout::loadoutPolicy({gameMode, mode}, role);
}
bool Game::loadoutCarryActive() const {
    if (deathRaceOn()) return false;
    if (!carry.restricted) return false;
    const auto policy = loadoutPolicyNow();
    return policy.kit == loadout::KIT_PLAYER && !(policy.allWeaponsOption && g_set.practiceAllWeapons);
}
std::vector<int> Game::loadoutWeapons() const {
    std::vector<int> out;
    for (int w : {carry.primary, carry.secondary, carry.melee}) if (w >= 0) out.push_back(w);
    out.insert(out.end(), carry.extra.begin(), carry.extra.end());
    return out;
}
bool Game::loadoutCarries(int weapon) const {
    if (!loadoutCarryActive()) return true;
    const auto held = loadoutWeapons();
    return std::find(held.begin(), held.end(), weapon) != held.end();
}
void Game::loadoutGrant(int weapon) {
    if (!carry.restricted || weapon < 0 || weapon >= WEAPON_COUNT) return;
    const auto held = loadoutWeapons();
    if (std::find(held.begin(), held.end(), weapon) == held.end()) carry.extra.push_back(weapon);
}
// Number keys: 1 primary, 2 secondary, 3 melee, then anything picked up since.
int Game::loadoutKeyWeapon(int key) const {
    if (key == 0) return carry.primary;
    if (key == 1) return carry.secondary;
    if (key == 2) return carry.melee >= 0 ? carry.melee : loadout::KEY_KNIFE;
    return key >= 3 && key - 3 < (int)carry.extra.size() ? carry.extra[key - 3] : -1;
}

// ---------------------------------------------------------------------------------------------------- apply
// `selected` is null when no class is chosen (tests and capture runs): the arsenal stays open.
void Game::loadoutIssue(const armory::Loadout* selected, bool graceSwap) {
    infectionShapeRestoreWeapon();
    using loadout::Kit;
    const auto policy = loadoutPolicyNow();
    const Kit kit = policy.kit;
    prt.spawnApplied = false;
    carry = loadout::Carry();
    liveLoadout = selected ? *selected : armory::Loadout();
    if (selected) armory::normalize(liveLoadout, g_prof);
    loadoutNetHave = loadoutNetDirty = selected != nullptr; // loadoutNetPump sends what was issued
    loadoutNetGrace = graceSwap;

    if (graceSwap) {
        for (auto& w : weapons) { reloadCancel(w); w.switchTimer = w.cooldown = 0; }
        actQueue = ActionQueue(); aiming = adsLatch = false; adsT = scopeFade = 0;
        cooking = false; cookT = throwTimer = meleeTimer = 0; vm.poseValid = false;
    }
    if (kit != loadout::KIT_EXTRACTION) { // The campaign ledger owns its finite ammunition.
        for (int i = 0; i < WEAPON_COUNT; i++) {
            weapons[i].mag = WEAPONS[i].magSize;
            weapons[i].reserve = i == W_RPG ? std::max(0, rpg::config().maxAmmo - 1) : WEAPONS[i].startReserve;
            weapons[i].reloading = false;
            weapons[i].reloadTimer = 0;
        }
        grenades = 3;
        refillGadgetCharges();
        knifeRefill();
        if (juggernautOn()) flashGren = smokeGren = GRENADE_START_COUNT;
    }
    if (!huntOn() && !juggernautOn() && !pvpEvolutionOn() && !operatorCanUseWeapon(curWeapon, g_set.skin)) curWeapon = W_M4;

    // A class carries lethal / tactical / field upgrade. Only a run with no class (tests, captures) still
    // uses the stored gadget ids, which are indices into the current mode's pool.
    if (selected && policy.splitEquipment && gadgetPoolSize() > 3) grenadeType = equipmentType(0);
    else if (policy.splitEquipment && gadgetPoolSize() > 3) {
        auto ids = g_prof.arsenalGadgets;
        armory::normalizeGadgets(ids);
        bool used[16] = {}; int count = 0;
        for (int type : ids) for (int i = 0; i < gadgetPoolSize(); ++i)
            if (gadgetPoolSlot(i) == type && !used[i]) { gadgetKit[count++] = i; used[i] = true; break; }
        for (int i = 0; count < 3 && i < gadgetPoolSize(); ++i) if (!used[i]) gadgetKit[count++] = i;
        bool held = false;
        for (int s = 0; s < 3; s++) if (gadgetSlot(s) == grenadeType) held = true;
        if (!held) grenadeType = gadgetSlot(0);
    }
    equipAction = ACT_GRENADE;
    fieldTimers.clear();

    armoryMelee = 0;
    for (int i = 0; i < WEAPON_COUNT; ++i) {
        auto& w = weapons[i];
        if (w.armoryConfigured) { w.optic = -1; w.suppressor = w.grip = false; }
        w.configuration = armory::WeaponConfig();
        w.configuration.weapon = i;
        w.configuration.skin = g_prof.camo[i];
        w.configuration.charm = g_prof.charm;
        armory::normalize(w.configuration);
        w.armoryConfigured = false;
    }
    switch (kit) { // Mode-assigned kits: the mode's own issue routine is the whole inventory.
        case loadout::KIT_CHRISTMAS: // The campaign advertises stock weapon statistics on the LAN.
        case loadout::KIT_HUNT:      // huntApplyLoadout issues the class when the round assigns it.
        case loadout::KIT_KNIVES:
            return;
        case loadout::KIT_WORLD_WAR: {
            worldWarLoadout(true);
            bool equipped = false;
            for (int s = 0; s < gadgetSlots(); s++) if (gadgetSlot(s) == grenadeType) equipped = true;
            if (!equipped) grenadeType = gadgetSlot(0);
            return;
        }
        case loadout::KIT_EVOLUTION: pvpEvolutionSyncLoadout(true); return;
        case loadout::KIT_ROCKET: rocketRiotLoadout(); return;
        default: break;
    }
    // --weapon N on the command line wins for this run.
    if (selected && startWeapon == g_set.primary) {
        armory::Loadout& l = liveLoadout;
        for (int g = 0; g < 2; g++) {
            auto& config = l.build[g];
            if (!operatorCanUseWeapon(config.weapon, g_set.skin)) {
                config = armory::WeaponConfig();
                config.weapon = l.build[1 - g].weapon == W_M4 ? W_DEAGLE : W_M4;
            }
            // A second primary needs Overkill; without it the class falls back to the sidearm.
            if (g == 1 && kit == loadout::KIT_PLAYER && !openKit() && !armory::isSidearm(config.weapon) && !hasPerk(PERK_OVERKILL)) {
                config = armory::WeaponConfig();
                config.weapon = l.build[0].weapon == W_DEAGLE ? W_M4 : W_DEAGLE;
            }
            if (kit == loadout::KIT_EXTRACTION)
                for (int slot = armory::MUZZLE; slot < armory::SLOT_COUNT; ++slot) config.attachments[slot] = 0;
            WeaponState& w = weapons[config.weapon];
            w.configuration = config;
            w.armoryConfigured = true;
            const auto stats = armory::resolve(config);
            w.optic = stats.optic;
            w.suppressor = stats.suppressed;
            w.grip = config.attachments[armory::UNDERBARREL] == armory::FOREGRIP;
            reloadCancel(w);
            if (kit != loadout::KIT_EXTRACTION) w.mag = weaponMagSize(w, config.weapon);
        }
        const int first = gameMode == MODE_ZOMBIE ? 1 : 0;
        curWeapon = l.build[first].weapon;
        lastWeapon = l.build[1 - first].weapon;
        weapons[curWeapon].switchTimer = 0.0f;
        prt.spawnApplied = true;
        if (kit != loadout::KIT_EXTRACTION) { // The ledger also issues campaign equipment.
            armoryMelee = l.melee;
            prt.kcOffered = false;
            prt.spec = SpecState();
            prt.freeInit = false;
        }
        if (kit == loadout::KIT_PLAYER)
            carry = {true, l.build[0].weapon, l.build[1].weapon, l.melee == 1 ? W_KATANA : -1, {}};
    }
    if (infectionOn()) infectionSpawnLoadout();
    mutatorApplyKit();   // weapon/random mutators replace or reroll the issued kit (mutators_game.cpp)
}

bool applyLoadout(Game& game, const armory::Loadout& selected, ApplyWhen when) {
    return game.loadoutApply(selected, when == ApplyWhen::GraceSwap);
}
bool Game::loadoutApply(const armory::Loadout& selected, bool graceSwap) {
    if (graceSwap && (state == ST_DEAD || player.health <= 0 || !loadoutPolicyNow().anyEditable())) return false;
    const armory::Loadout copy = selected; // May alias liveLoadout.
    loadoutIssue(&copy, graceSwap);
    return prt.spawnApplied;
}
