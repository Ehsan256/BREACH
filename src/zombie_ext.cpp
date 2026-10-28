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
const int GUN_UPGRADE_SCORE = 7500;          // zombie mode score that permanently upgrades the guns
const float GUN_UPGRADE_MUL = 1.4f;          // permanent gun damage multiplier after the 7500-score upgrade
const float ZOMBIE_BOSS_HP_X = 18.0f;   // = zbal::BOSS_HP_X (zombie_balance.h; static_assert in zombie_boss.cpp)        // zombie boss health = zombieHpBase(wave) x this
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


// ---------------------------------------------------------------------------------------------------------------------
// Climbing to a player on a block / roof. canMelee's vertical gate means a zombie at the foot of the wall cannot hit someone above it, so:
//   1. the nav graph already routes over stairs / ramps / mantle-height steps (aiMoveTo): if that reaches the player's level nothing here runs;
//   2. otherwise (aiMoveTo ended on the nearest reachable base point: e.goalLevelMiss) shamblers and runners (two thirds of them, ladders are
//      optional) walk to a ladder from Game::trav whose top lands near the player and climb it; brutes, crawlers, tanks and the other
//      specials never use ladders (they keep the stairs-only nav);
//   3. with no such ladder they stay gathered at the base point and spread out (zombieSpread). Spitters keep lobbing (dy limit) and tanks charge.
// A ladder climb is scripted (no physics): approach point at the wall, rise 1.7 m/s, step onto the landing behind the lip.
// e.climbLad = ladder index (-1 none); e.climbT < 0: walking to the ladder (counts down to a timeout), >= 0: on the ladder.
// ---------------------------------------------------------------------------------------------------------------------
static float zFlatDist(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
static Vec3 ladderFwd(int d) { return d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }

bool Game::zombieClimbThink(Enemy& e, float dt, const Vec3& tpos) {
    if (trav.ladders.empty() || e.passive) return false;
    if (e.climbLad >= 0) {
        if (e.climbLad >= (int)trav.ladders.size()) { e.climbLad = -1; return false; }
        const Ladder& L = trav.ladders[e.climbLad];
        const Vec3 f = ladderFwd(L.dir);
        if (e.climbT < 0.0f) {                                        // walking to the foot of the ladder
            e.climbT -= dt;
            Vec3 foot(L.pos.x - f.x * 0.55f, L.pos.y, L.pos.z - f.z * 0.55f);
            if (e.climbT < -25.0f || std::fabs(tpos.y - L.top) > 2.5f) { e.climbLad = -1; e.climbT = 0; e.ladderChkT = 3.0f; return false; }
            if (zFlatDist(e.pos, foot) < 0.7f && std::fabs(e.pos.y - L.pos.y) < 0.9f) { e.climbT = 0.0f; e.path.clear(); }
            else { aiMoveTo(e, foot, e.speed, dt, 0.35f); return true; }
        }
        e.climbT += dt;
        e.pos.x = L.pos.x - f.x * 0.45f; e.pos.z = L.pos.z - f.z * 0.45f;
        e.pos.y = std::min(L.top, e.pos.y + 1.7f * dt);
        e.yaw = std::atan2(-f.x, -f.z);
        e.vel = Vec3(0, 0, 0); e.curSpd = 1.4f; e.stepped = true;
        if (e.pos.y >= L.top - 0.001f || e.climbT > 9.0f) {          // top: step onto the landing behind the lip
            Vec3 p = L.pos + f * (L.lip + 0.55f);
            e.pos = Vec3(p.x, L.top, p.z);
            e.climbLad = -1; e.climbT = 0; e.ladderChkT = 2.0f;
            e.path.clear(); e.repathT = 0; e.stuckT = 0; e.stuckRef = e.pos; e.goalLevelMiss = false;
        }
        return true;
    }
    if (e.zKind != ZK_SHAMBLER && e.zKind != ZK_RUNNER) return false;             // brutes, crawlers, exploders: stairs only (tanks / specials never get here)
    if (((unsigned)(e.seed * 977.0f)) % 3u == 0u) return false;                                // ladders are optional: a third of the horde never uses them
    if (tpos.y - e.pos.y < 1.2f || !e.goalLevelMiss) return false;                 // same level, or the nav (stairs) does reach the target
    e.ladderChkT -= dt;
    if (e.ladderChkT > 0.0f) return false;
    e.ladderChkT = 1.0f;
    int best = -1;
    float bs = 1.0e9f;
    for (int i = 0; i < (int)trav.ladders.size(); i++) {
        const Ladder& L = trav.ladders[i];
        const Vec3 f = ladderFwd(L.dir);
        if (std::fabs(L.top - tpos.y) > 1.5f || L.pos.y > e.pos.y + 1.0f) continue;
        Vec3 land = L.pos + f * (L.lip + 0.55f); land.y = L.top;
        float dl = zFlatDist(land, tpos);
        if (dl > 30.0f) continue;
        Vec3 foot(L.pos.x - f.x * 0.55f, L.pos.y, L.pos.z - f.z * 0.55f);
        float de = zFlatDist(e.pos, foot);
        if (nav.ready()) {
            std::vector<Vec3> tmp;
            if (!nav.findPath(e.pos, foot, tmp) || nav.lastPathPartial()) continue;                 // the foot of the ladder must be reachable on foot
            std::vector<Vec3> up;
            if (!nav.findPath(land, tpos, up) || nav.lastPathPartial()) continue;                   // ...and the roof must lead on to the player
        } else if (de > 40.0f || std::fabs(L.pos.y - e.pos.y) > 1.0f) continue;
        float sc = de + dl;
        if (sc < bs) { bs = sc; best = i; }
    }
    if (best < 0) return false;
    e.climbLad = best; e.climbT = -0.001f;
    return false;                                                                   // next tick starts walking to it
}

void Game::zombieSpread(Enemy& e, float dt) {
    Vec3 push(0, 0, 0);
    for (const Enemy& o : enemies) {
        if (&o == &e || !o.alive || !o.zombie) continue;
        float dx = e.pos.x - o.pos.x, dz = e.pos.z - o.pos.z, d2 = dx * dx + dz * dz;
        if (d2 < 1.5f * 1.5f && d2 > 1e-6f && std::fabs(o.pos.y - e.pos.y) < 1.5f) { float d = std::sqrt(d2); push += Vec3(dx / d, 0, dz / d) * ((1.5f - d) / 1.5f); }
    }
    if (length2(push) > 1e-4f) aiStep(e, push, e.speed * 0.55f * std::min(1.0f, length(push)), dt);
}
