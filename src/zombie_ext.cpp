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

