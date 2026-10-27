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
const int GUN_UPGRADE_SCORE = 10000;         // zombie mode score that permanently upgrades the guns
const float GUN_UPGRADE_MUL = 1.4f;          // permanent gun damage multiplier after the 10000-score upgrade
const float ZOMBIE_BOSS_HP_X = 12.0f;        // zombie boss health = zombieHpBase(wave) x this
const int BOSS_ESCORTS_BASE = 6;             // escort zombies around the boss
const int BOSS_ESCORTS_PER_5_WAVES = 2;      // +2 escorts per 5 waves
const int HOST_MAX_PERIODIC_SPAWNS = 10;     // corpse host lifetime spawn limit (score farming guard)
const int HOST_BURST_DMG_N = 4;              // crawlers released at 66% and 33% health
const int HOST_BURST_DEATH_N = 7;            // crawlers released on death (plus wave/10)
const float VOLATILE_RADIUS = 5.0f;          // blast radius that damages other enemies
const float VOLATILE_PLAYER_RADIUS = 4.4f;   // flat player damage radius (no falloff)
const float VOLATILE_PLAYER_DMG = 10.0f;     // exactly 10 on REGULAR
const float VOLATILE_ENEMY_FRAC = 0.30f;     // collateral damage as a fraction of the victim's max health
const float ANCHOR_ROOT_TIME = 2.5f;         // tendril root duration
const float ANCHOR_IMMUNE_TIME = 1.5f;       // grace after any root ends (prevents a perma-lock)
const float ANCHOR_BREAK_FRAC = 0.20f;       // shooting 20% of the anchor's max health frees the player
const float ANCHOR_CD_MIN = 6.0f;            // seconds between tendrils
const float ANCHOR_CD_MAX = 9.0f;
const float ANCHOR_TENDRIL_DMG = 4.0f;       // 4 on REGULAR (x difficultyDamage at fire time)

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

// ---------------------------------------------------------------------------------------------------------------------
// Anchor root: countdown, early break (anchor dead / lost 20% of its max health), then the grace period [D12]
// ---------------------------------------------------------------------------------------------------------------------
void Game::updatePlayerRoot(float dt) {
    if (player.rootImmuneT > 0.0f) player.rootImmuneT = std::max(0.0f, player.rootImmuneT - dt);
    if (player.rootT <= 0.0f) return;

    player.rootT -= dt;
    const Enemy* src = nullptr;
    for (auto& e : enemies) if (e.alive && e.netId == player.rootSrc) { src = &e; break; }
    bool broke = !src || (player.rootAnchorHp0 - src->health >= ANCHOR_BREAK_FRAC * src->maxHealth);
    if (broke) player.rootT = 0.0f;
    if (player.rootT > 0.0f) return;

    player.rootT = 0.0f;
    player.rootImmuneT = ANCHOR_IMMUNE_TIME;
    if (broke) {                                // shot free (or the anchor died): tell the player
        audio.play(SND_UI, 0.6f, 0.0f, 1.35f);
        HfxBanner b;
        b.text = "BROKE FREE";
        b.col = Vec4(0.72f, 0.45f, 1.0f, 1.0f);
        b.t = b.maxT = 1.2f;
        hfx.banners.push_back(b);
    }
}

