#include "mutators.h"
#include <algorithm>

namespace mutators {
namespace {

// PvpMode ids (pvp.h), duplicated as plain ints so this stays a pure module
// with no Game/pvp.h dependency. Keep in step with enum PvpMode.
constexpr int M_TDM = 0, M_FFA = 1, M_DOM = 2, M_SND = 3, M_KC = 4, M_HP = 5,
              M_EVOLUTION = 6, M_WW2 = 7, M_CASTEL = 8, M_HUNT = 9, M_TRAIN = 10,
              M_KNIVES = 11, M_JUGGERNAUT = 12, M_ROCKET_RIOT = 13, M_KNOCKOUT = 14,
              M_CHRISTMAS = 15, M_INFECTION = 16, M_DEATH_RACE = 17, M_HVT = 18,
              M_SKYFALL = 19, M_PROP = 20, M_DERBY = 21, M_LOOT = 22, M_EVOLVE = 23,
              M_COUNT = 24;

constexpr int CAT_PISTOL = 5, CAT_MELEE = 7;   // armory::Category ids

const Def DEFS[COUNT] = {
    { "low_gravity",    "LOW GRAVITY",          "0.35x gravity, higher jumps, soft landings." },
    { "speed",          "SPEED 1.5X",           "Everyone moves 1.5x faster." },
    { "pistols_only",   "PISTOLS ONLY",         "Sidearms only. No gadgets, streaks or shop guns." },
    { "flint_knock",    "FLINT-KNOCK ONLY",     "One flintlock ball, then reload. Nothing else." },
    { "random_loadouts","RANDOM LOADOUTS",      "A fresh random legal kit every life." },
    { "vampire",        "VAMPIRE",              "+35 health on every credited kill." },
    { "one_hit_melee",  "ONE-HIT MELEE",        "Knife and gun-bash kill in one hit." },
    { "no_hud",         "NO HUD",               "No HUD. Scoreboard and pause still work." },
    { "infinite_ammo",  "INFINITE AMMO",        "Magazines never empty." },
    { "heavy_dropkick", "HEAVY DROPKICK",       "Heavy dropkick for all, stamina capped at 50%." },
    { "big_head",       "BIG HEAD",             "Giant heads: 1.9x head hitbox for everyone." },
};

bool removedMode(int mode) { return mode == M_SND || mode == M_CASTEL || mode == M_TRAIN; }
// Modes with their own complete ruleset: no mutators at all.
bool sealedMode(int mode) {
    return mode == M_DEATH_RACE || mode == M_INFECTION || mode == M_HUNT || mode == M_CHRISTMAS || mode == M_PROP || mode == M_DERBY;
}
bool weaponBit(int bit) { return bit == PISTOLS_ONLY || bit == FLINT_KNOCK_ONLY; }

unsigned nextRand(unsigned& s) { s = s * 1664525u + 1013904223u; return s >> 8; }

} // namespace

const Def* defs() { return DEFS; }
const char* label(int bit) { return bit >= 0 && bit < COUNT ? DEFS[bit].label : ""; }

bool allowedInMode(int mode, int bit) {
    if (bit < 0 || bit >= COUNT || mode < 0 || mode >= M_COUNT) return false;
    if (removedMode(mode) || sealedMode(mode)) return false;
    switch (mode) {
        case M_EVOLUTION:
            // The ladder owns weapons/ammo and kill credit drives promotion:
            // no weapon, random, vampire, one-hit or infinite-ammo mutators.
            return bit == LOW_GRAVITY || bit == SPEED || bit == NO_HUD || bit == HEAVY_DROPKICK || bit == BIG_HEAD;
        case M_ROCKET_RIOT: case M_KNOCKOUT:
            // RPG-only arena with its own events; movement/HUD mutators stack.
            return bit == LOW_GRAVITY || bit == SPEED || bit == NO_HUD || bit == BIG_HEAD;
        case M_KNIVES:
            return !weaponBit(bit) && bit != RANDOM_LOADOUTS && bit != INFINITE_AMMO;
        case M_SKYFALL:
            // Flint-Knock + dropkick is the mode; movement/HUD mutators stack.
            return bit == LOW_GRAVITY || bit == SPEED || bit == NO_HUD || bit == HEAVY_DROPKICK || bit == BIG_HEAD;
        case M_EVOLVE:
            // The form ladder owns weapons and health; movement/HUD stack.
            return bit == LOW_GRAVITY || bit == SPEED || bit == NO_HUD || bit == HEAVY_DROPKICK;
        case M_WW2:
            // Faction arsenal is the mode identity; the rest stacks.
            return !weaponBit(bit) && bit != RANDOM_LOADOUTS;
        default:
            return true;   // TDM / FFA / DOM / KC / HP / Juggernaut / HVT / Loot Run
    }
}

const char* blockedReason(int mode, int bit, int mask) {
    if (bit < 0 || bit >= COUNT) return "UNKNOWN MUTATOR";
    if (mode < 0 || mode >= M_COUNT || removedMode(mode)) return "MODE REMOVED";
    if (sealedMode(mode)) return "THIS MODE RUNS ITS OWN RULES - NO MUTATORS";
    if (weaponBit(bit) && (mask & (1 << (bit == PISTOLS_ONLY ? FLINT_KNOCK_ONLY : PISTOLS_ONLY))))
        return "WEAPON MUTATORS ARE MUTUALLY EXCLUSIVE";
    if (allowedInMode(mode, bit)) return "";
    switch (mode) {
        case M_EVOLUTION: return "EVOLUTION LADDER OWNS WEAPONS AND KILL CREDIT";
        case M_ROCKET_RIOT: case M_KNOCKOUT: return "ROCKET ARENA IS RPG-ONLY";
        case M_KNIVES: return "KNIVES ONLY ALREADY FIXES THE KIT";
        case M_WW2: return "WW2 FACTION ARSENAL IS FIXED";
        case M_SKYFALL: return "SKYFALL IS FLINT-KNOCK AND DROPKICK ONLY";
        case M_EVOLVE: return "EVOLVE! FORM LADDER OWNS WEAPONS AND HEALTH";
        default: return "NOT AVAILABLE IN THIS MODE";
    }
}

int sanitizeMask(int mode, int mask) {
    int out = 0;
    for (int bit = 0; bit < COUNT; bit++)
        if ((mask & (1 << bit)) && allowedInMode(mode, bit)) out |= 1 << bit;
    if ((out & (1 << PISTOLS_ONLY)) && (out & (1 << FLINT_KNOCK_ONLY)))
        out &= ~(1 << FLINT_KNOCK_ONLY);
    return out;
}

bool on(const matchset::Config& cfg, int mode, int bit) {
    return cfg.mutatorsEnabled && bit >= 0 && bit < COUNT &&
           (cfg.mutatorMask & (1 << bit)) != 0 && allowedInMode(mode, bit);
}
int activeMask(const matchset::Config& cfg, int mode) {
    return cfg.mutatorsEnabled ? sanitizeMask(mode, cfg.mutatorMask) : 0;
}

float gravityScale(const matchset::Config& cfg, int mode) { return on(cfg, mode, LOW_GRAVITY) ? 0.35f : 1.0f; }
float jumpScale(const matchset::Config& cfg, int mode) { return on(cfg, mode, LOW_GRAVITY) ? 1.35f : 1.0f; }
float terminalVelocity(const matchset::Config& cfg, int mode) { return on(cfg, mode, LOW_GRAVITY) ? -12.0f : -40.0f; }
float headScale(const matchset::Config& cfg, int mode) { return on(cfg, mode, BIG_HEAD) ? 1.9f : 1.0f; }
float speedScale(const matchset::Config& cfg, int mode) { return on(cfg, mode, SPEED) ? 1.5f : 1.0f; }
float meleeDamage(const matchset::Config& cfg, int mode, float base) {
    return on(cfg, mode, ONE_HIT_MELEE) ? std::max(base, 200.0f) : base;
}
float meleeCeiling(const matchset::Config& cfg, int mode) {
    return on(cfg, mode, ONE_HIT_MELEE) ? 200.0f : 55.0f;
}
float healOnKill(const matchset::Config& cfg, int mode, float health, float maxHealth) {
    if (!on(cfg, mode, VAMPIRE) || health <= 0) return 0.0f;
    // Juggernaut cap: the armored role (maxHealth far above the 100 base)
    // never heals past the ordinary 100 ceiling from Vampire.
    const float cap = std::min(maxHealth, 100.0f);
    return std::max(0.0f, std::min(35.0f, cap - health));
}

bool weaponMutatorOn(const matchset::Config& cfg, int mode) {
    return on(cfg, mode, PISTOLS_ONLY) || on(cfg, mode, FLINT_KNOCK_ONLY);
}
bool weaponAllowed(const matchset::Config& cfg, int mode, int weapon, int category, bool isFlintKnock) {
    if (weapon == -2 || category == CAT_MELEE) return true;   // knife/katana always legal
    if (on(cfg, mode, FLINT_KNOCK_ONLY)) return isFlintKnock;
    if (on(cfg, mode, PISTOLS_ONLY)) return category == CAT_PISTOL || isFlintKnock;
    return true;
}
bool grantsAllowed(const matchset::Config& cfg, int mode) { return !weaponMutatorOn(cfg, mode); }

void clearDerived(matchset::Config& cfg) {
    if (!cfg.mutatorDerived) return;
    cfg.infiniteAmmo = cfg.mutatorBaseInfiniteAmmo;
    cfg.dropkick = cfg.mutatorBaseDropkick;
    cfg.stamina = cfg.mutatorBaseStamina;
    cfg.mutatorDerived = false;
}

void applyDerived(matchset::Config& cfg, int mode) {
    // Reversible derivation: first undo any previous derivation so the base
    // captured below is always the host's own setting, never a leaked one.
    clearDerived(cfg);
    cfg.mutatorBaseInfiniteAmmo = cfg.infiniteAmmo;
    cfg.mutatorBaseDropkick = cfg.dropkick;
    cfg.mutatorBaseStamina = cfg.stamina;
    cfg.mutatorDerived = true;
    cfg.mutatorMask = sanitizeMask(mode, cfg.mutatorMask);
    if (on(cfg, mode, INFINITE_AMMO)) cfg.infiniteAmmo = true;
    if (on(cfg, mode, HEAVY_DROPKICK)) {
        cfg.dropkick = matchset::DROPKICK_HEAVY;
        // Low stamina: cap the tank at 50% (NONE/INFINITE both become 50 so
        // the sprint-jump the kick needs stays possible but costly).
        if (cfg.stamina <= matchset::STAMINA_NONE || cfg.stamina >= matchset::STAMINA_INFINITE || cfg.stamina > 50)
            cfg.stamina = 50;
    }
}

bool chaosAllowed(int mode, int bit) {
    if (!allowedInMode(mode, bit)) return false;
    // Curated pool: chaos is a surprise, not a punishment. NO_HUD hides
    // the objective the mode is about; BIG_HEAD presentation is a cube.
    return bit != NO_HUD && bit != BIG_HEAD;
}
bool chaosConflict(int a, int b) {
    if (a == b) return false;
    if (weaponBit(a) && weaponBit(b)) return true;
    auto pair = [&](int x, int y) { return (a == x && b == y) || (a == y && b == x); };
    return pair(FLINT_KNOCK_ONLY, INFINITE_AMMO) ||
           pair(FLINT_KNOCK_ONLY, RANDOM_LOADOUTS) ||
           pair(SPEED, LOW_GRAVITY);
}

int rollChaosMask(unsigned seed, int mode, bool masterEnabled) {
    if (!masterEnabled) return 0;
    int pool[COUNT], n = 0;
    for (int bit = 0; bit < COUNT; bit++) if (chaosAllowed(mode, bit)) pool[n++] = bit;
    if (n == 0) return 0;
    unsigned s = seed ? seed : 0x9E3779B9u;
    const int want = std::min(n, 1 + (int)(nextRand(s) % CHAOS_MAX));   // 1-2 mutators
    int mask = 0, picked = 0;
    for (int guard = 0; picked < want && guard < 64; guard++) {
        const int bit = pool[nextRand(s) % (unsigned)n];
        if (mask & (1 << bit)) continue;
        bool conflict = false;
        for (int other = 0; other < COUNT; other++)
            if ((mask & (1 << other)) && chaosConflict(bit, other)) conflict = true;
        if (conflict) continue;
        mask |= 1 << bit;
        picked++;
    }
    return sanitizeMask(mode, mask);
}

std::string maskLabel(int mask) {
    std::string out;
    for (int bit = 0; bit < COUNT; bit++) {
        if (!(mask & (1 << bit))) continue;
        if (!out.empty()) out += " + ";
        out += DEFS[bit].label;
    }
    return out;
}

} // namespace mutators
