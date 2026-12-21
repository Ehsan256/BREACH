// Mutator enforcement glue (docs/MUTATORS.md): the weapon predicate every layer
// shares, the forced/random kit issued per life, and the active-mutators banner.
// Pure rules live in mutators.cpp; this file is the Game-facing half.
#include "game.h"
#include <algorithm>
#include <vector>

bool Game::mutatorWeaponAllowed(int weapon) const {
    const armory::WeaponMeta* meta = armory::weaponMeta(weapon);
    return mutators::weaponAllowed(matchApplied, mutatorMode(), weapon,
                                   meta ? (int)meta->category : -1, isFlintKnock(weapon));
}

void Game::mutatorBanner() {
    const int mask = mutators::activeMask(matchApplied, mutatorMode());
    if (!mask) return;
    addFeed((chaosMatch ? "CHAOS PLAYLIST - " : "MUTATORS - ") + mutators::maskLabel(mask),
            Vec3(0.95f, 0.75f, 0.35f));
}

// Legal firearm pool for the random kit / forced pistol: armory-meta weapons
// the mutator predicate accepts, excluding melee and launchers from primaries.
std::vector<int> Game::mutatorLegalPool(bool pistolsOnly) const {
    std::vector<int> pool;
    for (const auto& meta : armory::weaponDefs()) {
        if (meta.category == armory::MELEE) continue;
        if (pistolsOnly && meta.category != armory::PISTOL) continue;
        if (!pistolsOnly && meta.category == armory::LAUNCHER) continue;
        if (mutatorWeaponAllowed(meta.weapon)) pool.push_back(meta.weapon);
    }
    return pool;
}

namespace {
unsigned rollNext(unsigned& s) { s = s * 1664525u + 1013904223u; return s >> 8; }
} // namespace

// Called at the end of loadoutIssue (every spawn / class swap): weapon
// mutators replace the issued kit outright (like rocketRiotLoadout), random
// loadouts reroll a fresh legal kit. Host validation of a client's kit is
// legality, not equality (game_net.cpp loadoutNetAccept), so each peer rolling
// its own random kit is fine; bots reroll in spawnPvpBot.
void Game::mutatorApplyKit() {
    if (!pvpOn() && gameMode != MODE_DEATHMATCH) return;
    const bool flint = mutatorOn(mutators::FLINT_KNOCK_ONLY);
    const bool pistols = mutatorOn(mutators::PISTOLS_ONLY);
    const bool random = mutatorOn(mutators::RANDOM_LOADOUTS);
    if (!flint && !pistols && !random) return;
    if (rocketArenaOn() || pvpEvolutionOn() || infectionOn() || huntOn() || christmasOn()) return;

    static unsigned rng = 0x51F15EEDu;
    rng ^= (unsigned)(gameTime * 1000.0f) + (unsigned)(pvpLocalId() * 2654435761u);
    int primary = -1, secondary = -1;
    if (flint) {
        primary = W_FLINTKNOCK;
    } else if (random) {
        const std::vector<int> primaries = mutatorLegalPool(pistols);
        const std::vector<int> sidearms = mutatorLegalPool(true);
        if (!primaries.empty()) primary = primaries[rollNext(rng) % primaries.size()];
        if (!sidearms.empty()) secondary = sidearms[rollNext(rng) % sidearms.size()];
        if (secondary == primary) secondary = -1;
    } else {   // pistols only: keep the class sidearm if it is legal, else the Deagle
        secondary = mutatorWeaponAllowed(liveLoadout.build[1].weapon) &&
                    armory::weaponMeta(liveLoadout.build[1].weapon) &&
                    armory::weaponMeta(liveLoadout.build[1].weapon)->category == armory::PISTOL
                        ? liveLoadout.build[1].weapon : W_DEAGLE;
        primary = secondary;
        secondary = -1;
    }
    if (primary < 0) primary = W_DEAGLE;

    for (int w = 0; w < WEAPON_COUNT; w++) {
        reloadCancel(weapons[w]);
        weapons[w] = WeaponState();
        weapons[w].configuration = armory::fromLegacy(w, -1, false, false);
        weapons[w].armoryConfigured = true;
    }
    auto issue = [&](int w) {
        if (w < 0) return;
        weapons[w].mag = WEAPONS[w].magSize;
        weapons[w].reserve = std::max(WEAPONS[w].startReserve, WEAPONS[w].magSize * 3);
    };
    issue(primary);
    issue(secondary);
    curWeapon = primary;
    lastWeapon = secondary >= 0 ? secondary : primary;
    carry = loadout::Carry();
    carry.restricted = true;
    carry.primary = primary;
    carry.secondary = secondary;
    carry.melee = -1;   // combat knife stays on the melee key
    if (flint || pistols) {
        // Zero gadgets / streak charges / drones: the mutator is the whole kit.
        grenades = flashGren = smokeGren = pvpDroneCharges = 0;
        knives = 0;
        knifeAiming = false;
        knifeThrowT = 0;
        fieldTimers.clear();
    }
    actQueue = ActionQueue();
    aiming = adsLatch = false;
    adsT = scopeFade = 0;
    cooking = false;
    cookT = throwTimer = meleeTimer = 0;
    wpnMenuOpen = false;
    vm.poseValid = false;
}
