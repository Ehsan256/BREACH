#pragma once
#include "weapon_roster.h"

// Rules of the burst and charge guns, shared by the shooter, the bots and the host's checks.
struct WeaponState;

// ---- three-round bursts (TRIDENT, TRIAD) ----
float weaponBurstRest(int weapon);                                       // seconds from the last shot of a burst to the next burst
float weaponShotSpan(int weapon, int burstLeft, float interval);         // the cooldown the last shot started with
float weaponBurstCadence(int weapon);                                    // shots per second a held trigger really reaches

// ---- HELION: a normal automatic rifle. In PvP, holding right click also charges a kill shot ----
static const float CHARGE_FULL_TIME = 0.75f;     // seconds of holding right click before the kill shot is ready
static const float CHARGE_KILL_DAMAGE = 2000.0f; // more than any armor, health or bubble can take
inline bool isChargeHit(int weapon, float damage) { return isChargeWeapon(weapon) && damage >= CHARGE_KILL_DAMAGE * 0.5f; }
// One frame of the right button. `ready` is false while anything cancels the charge (reload, switch, sprint, melee, menu).
// True: a full charge was just let go. Letting go early drops it.
bool weaponChargeStep(WeaponState& w, bool held, bool ready, float dt);

// ---- host side: a client cannot skip the charge ----
// Every kill shot spends its own cooldown plus the charge its damage needs, and only real time pays for it. The small
// credit absorbs hits that were delayed on the way and then arrived together.
struct ChargeGate { int life = 0; float credit = 0, at = -1; };
bool burstGateAccept(ChargeGate& gate, int life, int weapon, float now);   // wave modes: at most three shots in a row, then the real cadence
bool chargeGateAccept(ChargeGate& gate, int life, int weapon, float now);
