#pragma once
// Mutators + Chaos Playlist (Phase 2, docs/MUTATORS.md): pure rules, no GL / Game /
// socket dependency, unit tested by --mutatorstest (mutators_test.cpp).
//
// A mutator set is a bitmask in matchset::Config::mutatorMask, gated by the host
// master toggle Config::mutatorsEnabled (host-config registry key "mutators",
// default ON). The mask rides the HC1 token on LCFG as mutator_mask=<int>
// (host_config.cpp), so the host selection is synced, lobby-visible and
// host-enforced exactly like the other host-config toggles; the host's own
// selection persists as hostcfg_mutator_mask in breach.cfg. Mutators lock after
// deploy (match_settings_game.cpp msApplyDraft), like Evolution Chaos.
//
// Big-Head (Phase 5) is bit 10: head hitbox + presentation scale ride the
// same mask sync, so every peer agrees (docs/PHASE5.md).
#include "match_settings.h"
#include <string>

namespace mutators {

// Persisted/wire bit ids: never reorder or reuse a bit.
enum Bit {
    LOW_GRAVITY = 0,      // 0.35x gravity, higher jump, soft terminal velocity
    SPEED = 1,            // 1.5x move speed (humans, bots, peer motion cap)
    PISTOLS_ONLY = 2,     // sidearm-category firearms only, no gadgets/streaks/shop
    FLINT_KNOCK_ONLY = 3, // everyone carries only the Flint-Knock
    RANDOM_LOADOUTS = 4,  // a fresh random legal kit every life
    VAMPIRE = 5,          // +35 health on a credited kill (capped, see healOnKill)
    ONE_HIT_MELEE = 6,    // knife/gun-bash melee kills in one hit (dropkick unchanged)
    NO_HUD = 7,           // no HUD; scoreboard, pause and damage feedback stay
    INFINITE_AMMO = 8,    // forces the existing infinite-ammo match rule on
    HEAVY_DROPKICK = 9,   // dropkick rule forced HEAVY + stamina capped at 50%
    BIG_HEAD = 10,        // 1.9x head hitbox + presentation (Phase 5)
    COUNT = 11
};
constexpr int ALL_MASK = (1 << COUNT) - 1;

struct Def {
    const char* key;    // stable save/wire-ish key, never rename
    const char* label;  // menu row label
    const char* help;   // one-line explanation (docs / blocked-reason suffix)
};
const Def* defs();                  // COUNT entries, index = Bit
const char* label(int bit);         // "" for an out-of-range bit

// Mode compatibility. `mode` is a PvpMode id (pvp.h); removed modes
// (S&D/Castel/Train) allow nothing, so Chaos can never roll them back in.
bool allowedInMode(int mode, int bit);
// Why a mutator cannot be enabled in this mode ("" when allowed). Also covers
// the weapon-mutator mutual exclusion when `mask` already holds the other one.
const char* blockedReason(int mode, int bit, int mask);
// Drop every bit the mode forbids and resolve mutual exclusion (PISTOLS_ONLY
// wins over FLINT_KNOCK_ONLY if a corrupt/hostile mask carries both).
int sanitizeMask(int mode, int mask);
// The one gate every enforcement site reads: master toggle + bit + mode compat.
bool on(const matchset::Config& cfg, int mode, int bit);
int activeMask(const matchset::Config& cfg, int mode);   // 0 when master is OFF

// Scales (1.0 / neutral when the mutator is off).
float gravityScale(const matchset::Config& cfg, int mode);   // 0.35
float jumpScale(const matchset::Config& cfg, int mode);      // 1.35
float terminalVelocity(const matchset::Config& cfg, int mode); // -12 (else -40)
float speedScale(const matchset::Config& cfg, int mode);     // 1.5
float meleeDamage(const matchset::Config& cfg, int mode, float base); // one-hit: 200
float meleeCeiling(const matchset::Config& cfg, int mode);   // host hit ceiling: 55 / 200
float headScale(const matchset::Config& cfg, int mode);  // 1.9 with BIG_HEAD
float healOnKill(const matchset::Config& cfg, int mode, float health, float maxHealth);

// Weapon policy. `category` is an armory::Category id (PISTOL == 5) or -1 for
// weapons with no armory meta; `isFlintKnock` is weapon_roster.h's predicate.
// Melee (knife/katana, category MELEE == 7, and the -2 melee hit id) always
// stays legal: weapon mutators restrict firearms, not the knife.
bool weaponAllowed(const matchset::Config& cfg, int mode, int weapon, int category, bool isFlintKnock);
bool weaponMutatorOn(const matchset::Config& cfg, int mode);  // pistols or flint-knock
// Gadgets / scorestreaks / shop grants are zeroed under a weapon mutator.
bool grantsAllowed(const matchset::Config& cfg, int mode);

// Fold derived rules into the config the rest of the game already reads:
// INFINITE_AMMO -> infiniteAmmo, HEAVY_DROPKICK -> dropkick=HEAVY and stamina
// capped at 50%. Idempotent; call on the host/offline before deploy and
// before configureSession so clients receive the derived values on LCFG.
void applyDerived(matchset::Config& cfg, int mode);
// Undo applyDerived: restore the host's own infiniteAmmo/dropkick/stamina.
void clearDerived(matchset::Config& cfg);

// Chaos Playlist: roll 1-2 mutators from a curated pool for `mode`.
// Curated = mode-compatible minus NO_HUD (objective modes need their HUD;
// chaos must never hide the objective) and BIG_HEAD (presentation is a
// floating cube; manual host pick only), with exclusion pairs on top of
// the weapon-mutator mutual exclusion: FLINT-KNOCK never pairs with
// INFINITE AMMO (semi-auto flintlock) or RANDOM LOADOUTS (the random kit
// collapses to the flintlock), and SPEED never pairs with LOW GRAVITY
// (uncontrollable airtime). Manual host selection is NOT capped/curated.
// Deterministic for a given seed (tests); returns 0 when the mode allows none
// (Death Race / Infection / Hunt / Christmas / Prop Panic / Derby) or the master toggle is off.
constexpr int CHAOS_MAX = 2;
bool chaosAllowed(int mode, int bit);   // curated-pool membership
bool chaosConflict(int a, int b);       // exclusion pair (order-free)
int rollChaosMask(unsigned seed, int mode, bool masterEnabled);
// "LOW GRAVITY + SPEED" for banners/post-match; "" for an empty mask.
std::string maskLabel(int mask);

} // namespace mutators
