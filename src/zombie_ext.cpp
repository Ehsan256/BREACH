#include "game.h"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------------------------------------------------
// Zombie tuning constants (one block, plan section 13). Other translation units see the extern declarations in game.h.
// ---------------------------------------------------------------------------------------------------------------------
const float ZOMBIE_HP_GROWTH = 1.20f;        // zombie base health +20% of the current value per wave
const float ZOMBIE_COUNT_GROWTH = 1.15f;     // wave spawn count +15% per wave
const int MAX_ZOMBIES_ALIVE = 70;            // hard ceiling for every zombie spawn, wave or special
const int ZOMBIE_ALIVE_CAP_MAX = 40;         // wave spawner stops adding while this many are alive
const int HOST_MAX_PERIODIC_SPAWNS = 10;     // corpse host lifetime spawn limit (score farming guard)
const int HOST_BURST_DMG_N = 4;              // crawlers released at 66% and 33% health
const int HOST_BURST_DEATH_N = 7;            // crawlers released on death (plus wave/10)
const float VOLATILE_RADIUS = 5.0f;          // blast radius that damages other enemies
const float VOLATILE_PLAYER_RADIUS = 4.4f;   // flat player damage radius (no falloff)
const float VOLATILE_PLAYER_DMG = 10.0f;     // exactly 10 on REGULAR
const float VOLATILE_ENEMY_FRAC = 0.30f;     // collateral damage as a fraction of the victim's max health

// ---------------------------------------------------------------------------------------------------------------------
// Random free point on a ring around center (host bursts, escorts, volatile / anchor / teleporter placement)
// ---------------------------------------------------------------------------------------------------------------------
Vec3 Game::ringPoint(const Vec3& center, float rMin, float rMax) const {
    float a = rndRange(0.0f, 6.2831853f);
    float r = rndRange(rMin, rMax);
    Vec3 p = center + Vec3(std::cos(a) * r, 0, std::sin(a) * r);
    if (nav.ready()) { Vec3 s; if (nav.nearestFree(p, s, 4)) p = s; }
    clampToWorld(p);
    return p;
}

// ---------------------------------------------------------------------------------------------------------------------
// Pending spawn queue [D1]: gameplay code that may run inside an enemies loop (host bursts, escorts) only queues here.
// ---------------------------------------------------------------------------------------------------------------------
void Game::queueZombie(int kind, const Vec3& pos, float delay) {
    if (net.active() && !net.isHost()) return;      // LAN clients never spawn; the host replicates them
    pendingSpawns.push_back(PendingZombie{kind, pos, delay, false});
}

void Game::flushPendingSpawns(float dt) {
    // called at the top of updateEnemies (host / offline), so enemies stays stable while loops run
    int alive = aliveEnemies();
    for (size_t i = 0; i < pendingSpawns.size();) {
        PendingZombie& p = pendingSpawns[i];
        p.delay -= dt;
        if (p.delay > 0.0f) { i++; continue; }
        if (alive < MAX_ZOMBIES_ALIVE) {
            Vec3 pos = p.pos;
            if (nav.ready()) { Vec3 s; if (nav.nearestFree(pos, s, 4)) pos = s; }
            clampToWorld(pos);
            enemies.push_back(makeZombie(p.kind, pos));      // makeZombie assigns the netId
            alive++;
        }
        pendingSpawns.erase(pendingSpawns.begin() + i);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Volatile / bomb-vest detonation: fx + collateral + flat player damage, exactly once per zombie [D7]
// ---------------------------------------------------------------------------------------------------------------------
void Game::volatileBlast(Enemy& e) {
    if (e.exploded) return;
    e.exploded = true;
    Vec3 pos = e.pos + Vec3(0, 1.0f, 0);

    // fx, sound, light, shake and alert only: no 0-damage hit reactions on anyone from explode() itself
    bool hurtEnemies = explodeHurtEnemies, hurtPlayer = explodeHurtPlayer;
    explodeHurtEnemies = false;
    explodeHurtPlayer = false;
    explode(pos, VOLATILE_RADIUS, 0.0f);
    explodeHurtEnemies = hurtEnemies;
    explodeHurtPlayer = hurtPlayer;

    hfx.srcTag = "FRAG";                       // collateral kills in the feed
    for (auto& o : enemies) {
        if (&o == &e || !o.alive) continue;
        float d = length(o.pos - pos);
        if (d < VOLATILE_RADIUS) damageEnemy(o, VOLATILE_ENEMY_FRAC * o.maxHealth * (1.0f - d / VOLATILE_RADIUS), false, o.pos + Vec3(0, 1.0f, 0));
    }
    hfx.srcTag = nullptr;

    // player: flat 10 * difficulty inside 4.4 m, no distance falloff
    Vec3 flat = player.pos - e.pos;
    flat.y = 0;
    if (state == ST_PLAY && length(flat) < VOLATILE_PLAYER_RADIUS && std::fabs(player.pos.y - e.pos.y) < 2.2f)
        damagePlayer(VOLATILE_PLAYER_DMG * difficultyDamage, pos);

    if (net.active() && net.isHost()) {         // LAN teammates in range (same flat damage)
        for (auto& np : net.players()) {
            if (np.local || !np.alive) continue;
            float dx = np.x - e.pos.x, dz = np.z - e.pos.z;
            if (dx * dx + dz * dz < VOLATILE_PLAYER_RADIUS * VOLATILE_PLAYER_RADIUS)
                net.damageClient(np.id, VOLATILE_PLAYER_DMG * difficultyDamage, pos.x, pos.z);
        }
    }

    // contact detonation kills the volatile itself; when called from enemyKilledHook it is already dead
    creditKill = false;
    damageEnemy(e, 1.0e9f, false, pos);
    creditKill = true;
}

