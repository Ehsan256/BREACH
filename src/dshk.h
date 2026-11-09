#pragma once
// DShK 38 emplacement gadget (dshk.cpp). Drop it in front of you, stay behind it and fire for a fixed time.
// Every gameplay number lives here so the feel (damage / cadence / kick) can be tuned in one place.
#include "game.h"

namespace dshk {
constexpr int   CHARGES   = 2;           // deployments per life
constexpr float SECONDS   = 30.0f;       // time on the gun
constexpr float DAMAGE    = 112.0f;      // per round: one body shot drops a 100 hp player
constexpr float RPM       = 170.0f;      // low cadence, each round counts
constexpr float RANGE     = 420.0f;
constexpr float SPREAD    = 0.0075f;     // radians (about 0.43 deg): a stable platform
constexpr float KICK      = 0.060f;      // radians of view climb per round (about 3.4 deg)
constexpr float KICK_YAW  = 0.014f;      // random sideways kick per round
constexpr float RECOVERY  = 5.0f;        // view recoil decay per second (stock guns use 9)
constexpr float SHAKE     = 0.34f;       // camera shake added per round
constexpr float ARC_YAW   = 1.22f;       // traverse limit either side of the deploy heading (about 70 deg)
constexpr float PITCH_MIN = -0.55f, PITCH_MAX = 0.80f;
constexpr float EYE       = 1.12f;       // kneeling behind the gun
constexpr float STANDOFF  = 1.15f;       // gun distance in front of the operator
}

// Same table shape as every other weapon, so tryFire() can read it unchanged.
inline WeaponDef dshkWeaponDef() {
    WeaponDef d = WEAPONS[0];
    d.name = "DSHK 38";
    d.magSize = 1; d.startReserve = 0; d.maxReserve = 0;
    d.damage = dshk::DAMAGE; d.rpm = dshk::RPM; d.automatic = true;
    d.spreadHip = d.spreadAds = dshk::SPREAD;
    d.reloadTime = 0; d.recoil = 5.0f; d.range = dshk::RANGE;
    d.kind = 0; d.pellets = 1; d.optic = 0;
    d.falloffStart = 250.0f; d.falloffEnd = 400.0f; d.minMul = 0.75f;
    d.headMul = 1.6f; d.limbMul = 0.9f;
    return d;
}
