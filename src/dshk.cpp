// DShK 38 emplacement gadget.
//
// Selecting the DSHK 38 gadget and pressing the use key drops a heavy machine gun in front of the
// operator. The operator is pinned behind it (no movement, limited traverse) for dshk::SECONDS and
// fires it with the normal trigger: tryFire() reads the DShK weapon table while mounted, so hit
// detection, damage numbers, kill credit and tracers are exactly the ordinary firearm path. The gun
// has no magazine (infinite rounds), a low cadence, high damage and a heavy, slowly recovering kick.
#include "dshk.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

bool Game::dshkAvailable() const {
    return !pvpOn() && !huntOn() && !pvpEvolutionOn() && !(gameMode == MODE_EXTRACTION && ex.result);
}

void Game::dshkReset() {
    dshk = DshkState();
    dshk.charges = dshk::CHARGES;
}

bool Game::dshkDeploy() {
    if (!dshkAvailable() || dshk.on || dshk.charges <= 0 || state != ST_PLAY) return false;
    if (!player.onGround || player.mantleT > 0.0f || katanaDashT > 0.0f || gunshipOperator(gunshipLocalId()) || antiAirHandsBusy() || player.rootT > 0.0f) {
        addFeed("CAN'T DEPLOY DSHK 38 HERE", Vec3(0.95f, 0.45f, 0.30f));
        return false;
    }
    const float yaw = player.yaw;
    const Vec3 fwd(-std::sin(yaw), 0, -std::cos(yaw));

    // Keep the gun body (about half a metre ahead of its pivot) out of walls and cover.
    float dist = dshk::STANDOFF, t = 0;
    Vec3 n;
    const Vec3 probe = player.pos + Vec3(0, 0.95f, 0);
    if (rayWorld(probe, fwd, dist + 0.6f, t, n)) dist = t - 0.6f;
    if (dist < 0.7f) {
        addFeed("NO ROOM FOR DSHK 38", Vec3(0.95f, 0.45f, 0.30f));
        return false;
    }
    Vec3 at = player.pos + fwd * dist;
    at.y = groundHeightAt(at.x, at.z, 0.3f, player.pos.y + 0.3f, 0.6f);
    if (std::fabs(at.y - player.pos.y) > 0.55f) {
        addFeed("GROUND TOO UNEVEN FOR DSHK 38", Vec3(0.95f, 0.45f, 0.30f));
        return false;
    }

    cancelReload();
    aiming = false; adsLatch = false; adsT = scopeFade = 0;
    cooking = false; cookT = 0; actQueue = ActionQueue();
    wpnMenuOpen = wpnMenuSticky = false;
    crouchLatch = sprintLatch = false;
    player.vel = Vec3(0, 0, 0);
    player.recoilPitch = player.recoilYaw = 0;
    weapons[curWeapon].cooldown = std::max(weapons[curWeapon].cooldown, 0.30f);

    dshk.on = true;
    dshk.t = dshk::SECONDS;
    dshk.yaw = yaw;
    dshk.pos = at;
    dshk.flash = dshk.kick = 0;
    dshk.charges--;
    audio.play(SND_EQUIP, 0.8f, 0.0f, 0.65f);
    audio.play(SND_IMPACT_METAL, 0.7f, 0.0f, 0.6f);
    addFeed("DSHK 38 DEPLOYED - 30s - INFINITE AMMO", Vec3(0.98f, 0.74f, 0.30f));
    return true;
}

void Game::dshkDismount(bool announce) {
    if (!dshk.on) return;
    dshk.on = false;
    dshk.t = 0;
    player.recoilPitch = player.recoilYaw = 0;
    weapons[curWeapon].cooldown = std::max(weapons[curWeapon].cooldown, 0.35f);
    if (announce) {
        audio.play(SND_EQUIP, 0.6f, 0.0f, 0.8f);
        addFeed("DSHK 38 STOWED", Vec3(0.75f, 0.9f, 0.7f));
    }
}

void Game::dshkClampLook() {
    float d = std::remainder(player.yaw - dshk.yaw, 2.0f * PI);
    d = clampf(d, -dshk::ARC_YAW, dshk::ARC_YAW);
    player.yaw = dshk.yaw + d;
    player.pitch = clampf(player.pitch, dshk::PITCH_MIN, dshk::PITCH_MAX);
}

// Called from updateWeapons() once the per-frame weapon timers have run. Returns true while the
// gun owns the weapon slot (switching, reloading, melee and grenades are all suspended).
bool Game::dshkTick(float dt) {
    if (!dshk.on) return false;
    bool dead = player.health <= 0.0f;
    if (!dead && gameMode == MODE_EXTRACTION) dead = !exReceived || ex.result;
    if (dead || state != ST_PLAY || !dshkAvailable()) { dshkDismount(false); return false; }

    dshk.t -= dt;
    dshk.flash = std::max(0.0f, dshk.flash - dt);
    dshk.kick *= std::exp(-dt * 10.0f);
    if (dshk.t <= 0.0f) { dshkDismount(true); return false; }
    if (actPressed(ACT_GRENADE)) { dshkDismount(true); return true; }

    aiming = false; adsT = scopeFade = 0;
    WeaponState& w = weapons[curWeapon];
    if (w.reloading) reloadCancel(w);

    const bool wantFire = mouseDown[0] && !upg.open;
    if (wantFire && w.cooldown <= 0.0f) {
        tryFire();
        if (w.cooldown > 0.0f) dshk.flash = 0.06f;
    }
    return true;
}

// World pass: tripod, receiver, long barrel and an ammunition box. The swivel follows the aim.
void Game::dshkDraw() {
    if (!dshk.on) return;
    sceneShader.set1i("uUseTex", 0);
    auto part = [&](const Mat4& frame, const Vec3& c, const Vec3& s, const Vec3& col) {
        sceneShader.setMat4("uModel", frame * Mat4::translation(c) * Mat4::scaling(s));
        sceneShader.set3f("uBaseColor", col);
        cubeMesh.draw();
    };
    const Vec3 steel(0.10f, 0.11f, 0.12f), dark(0.06f, 0.065f, 0.07f), olive(0.17f, 0.21f, 0.11f), brass(0.75f, 0.52f, 0.16f);
    const Mat4 base = Mat4::translation(dshk.pos) * Mat4::rotationY(dshk.yaw);

    // pedestal and three splayed legs (fixed to the deploy heading)
    part(base, Vec3(0, 0.03f, 0), Vec3(0.28f, 0.06f, 0.28f), dark);
    part(base, Vec3(0, 0.47f, 0), Vec3(0.11f, 0.88f, 0.11f), steel);
    for (int i = 0; i < 3; i++) {
        const Mat4 leg = base * Mat4::rotationY(i * 2.0944f + 0.52f) * Mat4::translation(Vec3(0, 0.30f, -0.26f)) * Mat4::rotationX(0.62f);
        part(leg, Vec3(0, 0, 0), Vec3(0.06f, 0.06f, 0.78f), steel);
    }

    // swivel: yaw and elevation follow where the operator is aiming
    const float gy = player.yaw + player.recoilYaw, gp = player.pitch + player.recoilPitch;
    const Mat4 sw = Mat4::translation(dshk.pos + Vec3(0, 0.93f, 0)) * Mat4::rotationY(gy) * Mat4::rotationX(gp)
                  * Mat4::translation(Vec3(0, 0, dshk.kick * 0.10f));            // the gun rides back on each round
    part(sw, Vec3(0, 0, -0.08f), Vec3(0.16f, 0.20f, 0.64f), steel);              // receiver
    part(sw, Vec3(0, 0.02f, -0.92f), Vec3(0.055f, 0.055f, 1.06f), dark);         // barrel
    part(sw, Vec3(0, 0.02f, -0.62f), Vec3(0.12f, 0.12f, 0.42f), steel);          // cooling jacket
    part(sw, Vec3(0, 0.02f, -1.50f), Vec3(0.11f, 0.11f, 0.16f), dark);           // muzzle brake
    part(sw, Vec3(0, 0.02f, 0.30f), Vec3(0.36f, 0.05f, 0.05f), steel);           // spade grip bar
    part(sw, Vec3(-0.18f, 0.02f, 0.31f), Vec3(0.05f, 0.15f, 0.05f), dark);
    part(sw, Vec3(0.18f, 0.02f, 0.31f), Vec3(0.05f, 0.15f, 0.05f), dark);
    part(sw, Vec3(-0.22f, -0.17f, -0.02f), Vec3(0.20f, 0.26f, 0.36f), olive);    // ammunition box
    part(sw, Vec3(-0.12f, -0.03f, -0.02f), Vec3(0.12f, 0.035f, 0.10f), brass);   // belt feed
    part(sw, Vec3(0, 0.15f, -0.20f), Vec3(0.03f, 0.05f, 0.03f), dark);           // front sight post
}
