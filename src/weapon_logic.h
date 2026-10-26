#pragma once
// Reload state machine (pure logic, no rendering / audio): shared by Game and the headless test (weapon_test.cpp).
//
//   MAG_OUT  -> hand goes to the magwell, mag is pulled out            (event MAG_CLEAR when the mag is free)
//   MAG_SWAP -> old mag is dropped (event DROP_MAG), new one is brought from the belt
//   MAG_IN   -> new mag is inserted; ammo is committed ONCE when this phase completes (event COMMIT)
//   CHARGE   -> bolt / slide rack (only on an EMPTY reload for mag guns, always for bolt/pump guns)
//   RETURN   -> hand returns to the grip, then the reload is finished (event DONE)
//
// Cancelling (weapon switch, grenade, melee, sprint start) before COMMIT leaves ammo untouched.

enum ReloadPhase { RP_NONE = 0, RP_MAG_OUT, RP_MAG_SWAP, RP_MAG_IN, RP_CHARGE, RP_RETURN, RP_COUNT };

enum ReloadEvent {
    RE_STARTED   = 1,
    RE_BOLT_OPEN = 2,     // bolt guns: open the action (plays at t=0)
    RE_MAG_CLEAR = 4,     // magazine is out of the well
    RE_DROP_MAG  = 8,     // old magazine leaves the hand and falls
    RE_COMMIT    = 16,    // ammo committed + magazine seated / rounds loaded
    RE_CHARGE    = 32,    // bolt / slide rack sound moment
    RE_DONE      = 64,
    RE_SHELL     = 128    // shell-by-shell guns: one shell was loaded (ammo +1)
};

struct ReloadState {
    int   phase = RP_NONE;
    float t = 0;                   // seconds since the reload started
    float total = 0;
    float dur[RP_COUNT] = {0, 0, 0, 0, 0, 0};
    bool  empty = false;           // mag was empty when the reload started
    bool  committed = false;       // one-shot: ammo already applied
    bool  dbgFrozen = false;       // viewmodel debug freeze (never touches ammo)
    int   fired = 0;               // ReloadEvent bits that already fired (each fires once)
    int   shellN = 0, shellDone = 0;   // shell mode: shells to load / already loaded
    int   commitCount = 0;         // how many times ammo was committed during this reload (must stay <= 1)
};

struct ReloadProfile {
    float out, swap, in, ret;      // fractions of the weapon's reloadTime
    float charge;                  // seconds added on an empty reload (mag guns) ...
    bool  chargeAlways;            // ... or, for bolt/pump guns, a fraction of reloadTime that is always spent
    float dropAt, grabAt;          // fractions of the SWAP phase: old mag leaves the hand / new one is taken from the belt
    float chargeSndAt;             // fraction of CHARGE at which the rack sound plays
    bool  boltOpenSnd;             // bolt guns: sound at t=0 instead of a mag-out sound
    int   magKind;                 // 0 = detachable box mag / ammo box, 1 = rounds in hand
    bool  shell = false;           // tube-fed: one shell per 0.5 s, each committed on its own (ammo + 1)
};

struct WeaponState;
const ReloadProfile& reloadProfile(int weaponIdx);

// Returns a non-zero event mask (RE_STARTED | events due at t=0) when the reload began, 0 when refused.
int  reloadStart(WeaponState& w, int weaponIdx);
// Advances time; returns the mask of events that fired during this step (in chronological order they were applied).
int  reloadAdvance(WeaponState& w, int weaponIdx, float dt);
// Cancels an active reload. Ammo is never touched. Returns true if a reload was active.
bool reloadCancel(WeaponState& w);
// Debug: puts the weapon into a frozen reload at fraction f (0..1) of the total time. Never changes ammo.
void reloadDebugFreeze(WeaponState& w, int weaponIdx, bool empty, float f);
// Phase start time inside the reload (seconds)
float reloadPhaseStart(const ReloadState& r, int phase);
