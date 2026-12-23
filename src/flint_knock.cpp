// Flint-Knock glue (rules and numbers in flint_knock.h, design in
// docs/FLINT_KNOCK.md).
//
// Authority model, following the RPG pattern:
//   * The shooter moves their own body (every client simulates its own
//     player), so the self-knockback is applied locally in tryFire the
//     instant the shot leaves. Other players see the flight through the
//     ordinary position/loco replication; there is no extra wire message
//     and nothing for a client to forge beyond the movement it already owns.
//     The host still validates the shot itself (damage ceiling, aim
//     plausibility, armory build) exactly like any other firearm, and the
//     impulse is a fixed constant of the weapon, not a reported value.
//   * A hit victim is launched by the authority: the host/offline machine
//     sends one reliable "RK" impulse (the RPG blast path, rpgRead) to a
//     remote victim, launches its own body directly, and shoves AI/bot
//     bodies through rpgLaunchEnemy. No knockdown, this is just a shove.
#include "game.h"
#include "skyfall.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// Local shot: throw the shooter opposite their aim. Plain velocity, not the
// RPG launch state, so air control stays full (Fortnite feel) and there is
// no tumble or landing recovery; the movement code's own air-speed cap and
// flint::MAX_SPEED bound the result. Death Race seats own their motion, so
// the kick does not apply there (rpgLaunchLocal refuses the same way).
void Game::flintSelfKnock(const Vec3& aimDir) {
    if (deathRaceOn()) return;
    if (state != ST_PLAY || player.health <= 0) return;
    player.vel = flint::selfKnockVelocity(player.vel, aimDir, player.onGround, skyfallOn() ? sky::SELF_KNOCK_SCALE : 1.f);
    if (player.vel.y > 0.5f) { player.onGround = false; player.pos.y += 0.02f; }
    if (!player.onGround) { player.sprinting = false; sprintLatch = false; }
    flintFallProtectT = flint::FALL_PROTECT_TIME;
    player.shake = std::min(1.0f, player.shake + 0.16f);
    netPushLocal();   // publish the launch velocity at once, not at the next tick
}

// Host/offline: shove a hit player. Remote victims integrate their own body
// from one reliable RK impulse; the id comes from the shared throwable
// counter so the client's one-push-per-id guard never eats a second shove.
void Game::flintLaunchVictim(int victim, const Vec3& impulse, const Vec3& from) {
    if (pvpOn() && pvpm.isProtected(victim)) return;   // spawn-protected: cannot be shoved off
    if (victim == pvpLocalId()) {   // host/offline is the victim
        rpgLaunchLocal(impulse, from);
        return;
    }
    if (net.active() && net.isHost()) {
        const int id = throwNext++;   // shared throwable id space: unique, positive, deduped by rpgRead
        char b[200];
        snprintf(b, sizeof b, "RK %d %d %d %.3f %.3f %.3f %.3f %.3f %.3f", throwEpoch,
                 id, id, impulse.x, impulse.y, impulse.z, from.x, from.y, from.z);
        net.sendThrowable(b, true, victim);
    }
}

// AI soldier / zombie / PvP bot body: same launch state as a blast, scaled
// down for the big kinds. rpgLaunchEnemy itself refuses bosses and passive
// bodies, and ignores a shove too weak to leave the ground.
void Game::flintKnockEnemy(Enemy& e, const Vec3& shotDir, float distance, int shooter) {
    if (!e.alive) return;
    if (pvpOn() && e.pvpBotId && shooter > 0 && !pvpm.friendlyFire) {   // no shoving teammates about
        const auto *from = pvpm.find(shooter), *to = pvpm.find(e.pvpBotId);
        if (from && to && pvpm.sameSide(*from, *to)) return;
    }
    if (pvpOn() && e.pvpBotId && pvpm.isProtected(e.pvpBotId)) return;
    const bool big = e.zKind == ZK_BRUTE || e.zKind == ZK_TANK || e.zKind == ZK_HOST;
    rpg::Impulse imp;
    imp.v = flint::enemyKnockback(shotDir, flint::enemyScale(distance) * (big ? flint::BIG_SCALE : 1.0f));
    imp.scale = 1.0f;
    rpgLaunchEnemy(e, imp, e.pos - shotDir, true);
}
