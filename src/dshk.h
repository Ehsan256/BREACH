#pragma once
// DShK 38 emplacement gadget (dshk.cpp). Drop it in front of you, stay behind it and fire for a fixed time.
// Every gameplay number lives here so the feel (damage / cadence / kick) can be tuned in one place.
#include "game.h"

namespace dshk {
constexpr int   CHARGES   = 2;           // deployments per life
constexpr float SECONDS   = 30.0f;       // time on the gun
constexpr float DAMAGE    = 76.0f;       // game balance: heavy rounds, bounded by belt and heat
constexpr float RPM       = 600.0f;      // cyclic cadence: USAF National Museum DShK-1938/46 technical notes
constexpr int BELT        = 150;
constexpr float HEALTH   = 360.0f;
constexpr float HEAT_SHOT= .045f, COOLING=.19f, RESUME_HEAT=.35f;
constexpr float RANGE     = 420.0f;
constexpr float SPREAD    = 0.0075f;     // radians (about 0.43 deg): a stable platform
constexpr float KICK      = .018f;
constexpr float KICK_YAW  = .0045f;
constexpr float RECOVERY  = 9.0f;
constexpr float SHAKE     = .14f;
constexpr float ARC_YAW   = PI*.5f;      // total 180 degrees, centred on deployment heading
constexpr float PITCH_MIN = -0.55f, PITCH_MAX = 0.80f;
constexpr float EYE       = 1.12f;       // kneeling behind the gun
constexpr float STANDOFF  = 1.15f;       // gun distance in front of the operator
}
void buildDshkModel(MeshBuilder& mount,MeshBuilder& gun,MeshBuilder& belt);

// Same table shape as every other weapon, so tryFire() can read it unchanged.
inline WeaponDef dshkWeaponDef() {
    WeaponDef d = WEAPONS[W_M4];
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
