#include "charge_weapon.h"
#include "game.h"
#include "weapon_logic.h"

float weaponBurstRest(int weapon) { return weapon == W_TRIAD ? 0.16f : 0.18f; }

float weaponShotSpan(int weapon, int burstLeft, float interval) {
    return isBurstWeapon(weapon) && burstLeft == 0 ? std::max(weaponBurstRest(weapon), interval) : interval;
}

float weaponBurstCadence(int weapon) {
    const float interval = 60.0f / std::max(1.0f, WEAPONS[weapon].rpm);
    return 3.0f / (2.0f * interval + std::max(weaponBurstRest(weapon), interval));
}

float chargeDamageMul(float seconds) {
    return lerpf(CHARGE_MIN_DAMAGE, 1.0f, clampf(seconds / CHARGE_FULL_TIME, 0.0f, 1.0f));
}

float chargeTimeForDamage(float mul) {
    return std::max(CHARGE_MIN_TIME, CHARGE_FULL_TIME * clampf((mul - CHARGE_MIN_DAMAGE) / (1.0f - CHARGE_MIN_DAMAGE), 0.0f, 1.0f));
}

bool weaponChargeStep(WeaponState& w, bool held, bool ready, float dt) {
    if (!ready || w.mag <= 0) { w.charge = 0.0f; return false; }
    if (!held && w.charge <= 0.0f) return false;
    if (!held && w.charge >= CHARGE_MIN_TIME) return true;
    w.charge = std::min(CHARGE_FULL_TIME, w.charge + std::max(0.0f, dt));
    return false;
}

bool burstGateAccept(ChargeGate& gate, int life, int weapon, float now) {
    if (gate.at < 0.0f || gate.life != life || now < gate.at) gate = ChargeGate{life, 4.0f, now};
    gate.credit = std::min(4.0f, gate.credit + (now - gate.at) * weaponBurstCadence(weapon) * 1.15f);   // upgrades raise the rate of fire a little
    gate.at = now;
    if (gate.credit < 1.0f) return false;
    gate.credit -= 1.0f;
    return true;
}

bool chargeGateAccept(ChargeGate& gate, int life, int weapon, float damageShare, float now) {
    const float cooldown = 60.0f / std::max(1.0f, WEAPONS[weapon].rpm);
    const float most = CHARGE_FULL_TIME + cooldown + 0.35f;
    if (gate.at < 0.0f || gate.life != life || now < gate.at) gate = ChargeGate{life, most, now};
    gate.credit = std::min(most, gate.credit + now - gate.at);
    gate.at = now;
    const float cost = (cooldown + chargeTimeForDamage(damageShare)) * 0.95f;     // timers step once per frame on the client
    if (gate.credit < cost) return false;
    gate.credit -= cost;
    return true;
}

bool Game::chargeHitAccept(int shooter, int life, int weapon, float damageShare) {
    if (!isChargeWeapon(weapon) || shooter == pvpLocalId() || (net.active() && shooter == net.myId())) return true;
    return chargeGateAccept(chargeGates[shooter], life, weapon, damageShare, gameTime);
}

// Shots at cars, turrets, walls and decoys carry no damage, so the host works the charge out from the time since the last one.
float Game::chargeShotMul(int shooter, int weapon) {
    if (!isChargeWeapon(weapon)) return 1.0f;
    if (shooter == pvpLocalId() || (net.active() && shooter == net.myId())) return chargeDamageMul(chargeFired);
    if (!net.active()) return 1.0f;                       // bots always wait for a full charge
    const auto last = chargeClock.find(shooter);
    const float waited = last == chargeClock.end() || gameTime < last->second ? CHARGE_FULL_TIME
                                                                              : gameTime - last->second - 60.0f / WEAPONS[weapon].rpm;
    chargeClock[shooter] = gameTime;
    return chargeDamageMul(waited);
}

// Rising tones every quarter, a clear ping when the charge is full, and a glow at the muzzle.
void Game::chargeWeaponCues() {
    const float charge = weapons[curWeapon].charge;
    if (!isChargeWeapon(curWeapon) || charge <= 0.0f || state != ST_PLAY) { chargeCue = 0; return; }
    const float part = charge / CHARGE_FULL_TIME;
    const int step = 1 + (int)(part * 4.0f + 1e-3f);         // 1..4 while charging, 5 when full
    if (step > chargeCue) {
        chargeCue = step;
        if (step == 5) audio.play(SND_HITMARKER_HEAD, 0.35f, 0.0f, 0.75f);
        else audio.play(SND_ENERGY, 0.10f + 0.10f * part, 0.0f, 0.55f + 0.60f * part);
    }
    if (vm.poseValid) {
        muzzleLightT = 0.05f; muzzleLightGain = 0.10f + 0.45f * part; muzzleLightRadius = 2.0f + 2.0f * part;
        muzzleLightPos = vmToWorld(vm.muzzleV); muzzleLightColor = {0.16f, 0.66f, 1.0f};
    }
}
