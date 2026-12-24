#pragma once
#include "weapon_roster.h"

// Rules of the burst and charge guns, shared by the shooter, the bots and the host's checks.
struct WeaponState;

// ---- three-round bursts (TRIDENT, TRIAD) ----
float weaponBurstRest(int weapon);                                       // seconds from the last shot of a burst to the next burst
float weaponShotSpan(int weapon, int burstLeft, float interval);         // the cooldown the last shot started with
float weaponBurstCadence(int weapon);                                    // shots per second a held trigger really reaches

// ---- hold to charge, release to fire (HELION) ----
static const float CHARGE_FULL_TIME = 0.75f;     // seconds of holding for full damage
static const float CHARGE_MIN_TIME = 0.12f;      // a tap still charges this long before the shot leaves
static const float CHARGE_MIN_DAMAGE = 1.0f / 3.0f;
float chargeDamageMul(float seconds);            // 1/3 at the start .. 1 at full charge
float chargeTimeForDamage(float mul);            // the shortest charge that gives this share of full damage
// One frame of the trigger. `ready` is false while anything cancels the charge (reload, switch, sprint, melee, menu, cooldown).
// True: the charge in w.charge leaves the barrel now.
bool weaponChargeStep(WeaponState& w, bool held, bool ready, float dt);

// ---- host side: a client cannot skip the charge ----
// Every shot spends its own cooldown plus the charge its damage needs, and only real time pays for it. The small
// credit absorbs hits that were delayed on the way and then arrived together.
struct ChargeGate { int life = 0; float credit = 0, at = -1; };
bool burstGateAccept(ChargeGate& gate, int life, int weapon, float now);   // wave modes: at most three shots in a row, then the real cadence
bool chargeGateAccept(ChargeGate& gate, int life, int weapon, float damageShare, float now);
