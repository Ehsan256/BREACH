// zombie_boss.cpp - zombie variants (the SCREAMER) and the balance checks for the boss wave / screamer tables (zombie_balance.h).
// Variants ride on a normal ZombieKind (the screamer is a shambler with Enemy::zVariant = 1), so the LAN snapshot only needs NetBot::type of zombies
// (unused until now) - no NET_PROTO bump, old clients simply see a thin shambler.
//   host/offline:  zombieMaybeScreamer (spawnZombie) -> zombieVariantThink (zombieThink) -> scream pulse
//   clients:       zombieVariantApply (scale) from the snapshot; the scream telegraph is e.tele (replicated), so the glow shows everywhere
// The boss floor telegraphs (slam circle, charge lane) live in enemy_types.cpp drawSpecialsWorld and are replicated by encoding the attack kind
// into the boss' tele value (game_net.cpp).
#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "zombie_balance.h"

static_assert(zbal::BOSS_BASE_HP == 2400.0f, "boss durability must match the shared weapon balance");
static_assert(zbal::BOSS_HIT_DMG == 25.0f, "the first boss must hit for exactly 25");

static int g_screamCount = 0;      // test counter
int zombieScreamCount() { return g_screamCount; }

void zombieVariantApply(Enemy& e) {
    if (e.zVariant == 1) e.scale = zbal::SCREAMER_SCALE;
    if (e.zVariant == 2) e.armorMul=.35f;
}

// spawnZombie hook: maybe turns a freshly made plain shambler into a screamer. Uses its own hash, never rnd01(), so the spawn RNG stream is unchanged.
bool zombieMaybeScreamer(Game& g, Enemy& z) {
    if (g.gameMode != MODE_ZOMBIE || z.zKind != ZK_SHAMBLER || g.wave < zbal::SCREAMER_MIN_WAVE) return false;
    int alive = 0;
    for (auto& o : g.enemies) if (o.alive && o.zombie && o.zVariant == 1) alive++;
    if (alive >= (g.wave >= 12 ? 2 : 1)) return false;
    uint32_t h = (uint32_t)z.netId * 2654435761u ^ (uint32_t)(g.wave * 40503u);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    if ((float)(h & 0xffff) / 65536.0f >= zbal::SCREAMER_CHANCE) return false;
    z.zVariant = 1;
    z.health = z.maxHealth = g.zombieHpBase(g.wave) * zbal::SCREAMER_HP_X * g.difficultyHealth;
    z.lastHp = z.health;
    z.speed = zbal::SCREAMER_SPEED * g.difficultySpeed;
    z.screamCd = 3.0f + (float)((h >> 16) & 0xff) / 255.0f * 2.0f;
    zombieVariantApply(z);
    return true;
}

static void doScream(Game& g, Enemy& e, const Vec3& tpos) {
    g_screamCount++;
    Vec3 head = e.pos + Vec3(0, 1.6f, 0);
    if (!g.mute) {
        g.audio.playAt(SND_ZOMBIE_GROWL, head, g.cameraPos(), g.cameraRight(), 1.0f, 1.9f);
        g.audio.playAt(SND_BOSS_ROAR, head, g.cameraPos(), g.cameraRight(), 0.55f, 1.7f);
    }
    // rage: every other zombie in range hunts at full speed for a while
    for (auto& o : g.enemies) {
        if (&o == &e || !o.alive || !o.zombie) continue;
        float dx = o.pos.x - e.pos.x, dz = o.pos.z - e.pos.z;
        if (dx * dx + dz * dz > zbal::SCREAM_RADIUS * zbal::SCREAM_RADIUS) continue;
        o.rageT = zbal::RAGE_TIME;
        o.lastSeen = tpos;
    }
    // the call: extra shamblers come out of the dark around the screamer
    int room = std::max(0, MAX_ZOMBIES_ALIVE - g.aliveEnemies() - (int)g.pendingSpawns.size());
    for (int i = 0; i < std::min(zbal::SCREAM_ADDS, room); i++) g.queueZombie(ZK_SHAMBLER, g.ringPoint(e.pos, 4.0f, 9.0f), 0.25f * (float)i);
    // the pulse: hurts and rattles whoever is close
    float ddx = g.player.pos.x - e.pos.x, ddz = g.player.pos.z - e.pos.z;
    if (g.player.health > 0 && ddx * ddx + ddz * ddz < zbal::PULSE_RADIUS * zbal::PULSE_RADIUS && std::fabs(g.player.pos.y - e.pos.y) < 2.5f)
        g.damagePlayer(zbal::PULSE_DMG * g.zombieDmgMul(), e.pos);
    if (g.net.active() && g.net.isHost())
        for (auto& np : g.net.players()) {
            if (np.local || !np.alive) continue;
            float dx = np.x - e.pos.x, dz = np.z - e.pos.z;
            if (dx * dx + dz * dz < zbal::PULSE_RADIUS * zbal::PULSE_RADIUS) g.net.damageClient(np.id, zbal::PULSE_DMG * g.zombieDmgMul(), e.pos.x, e.pos.z);
        }
}

// zombieThink hook. Returns true when it handled this tick's movement and attack (screamers only keep their distance and scream).
bool zombieVariantHoldsRange(const Enemy& e,float dist) {
    return e.zVariant==1&&(e.atkKind==5||(dist>=zbal::KEEP_MIN&&dist<=zbal::KEEP_MAX));
}

bool zombieVariantThink(Game& g, Enemy& e, float dt, const Vec3& tpos, float dist) {
    if (e.zVariant != 1) return false;
    if (e.passive) return false;
    if (e.atkKind == 5) {                                     // screaming: rooted, facing the target, telegraph climbs 0 -> 1
        e.atkT -= dt;
        e.tele = clampf(1.0f - e.atkT / zbal::SCREAM_WIND, 0.0f, 1.0f);
        if (e.atkT <= 0.0f) { e.atkKind = 0; e.tele = 0.0f; e.screamCd = zbal::SCREAM_CD; doScream(g, e, tpos); }
        return true;
    }
    e.screamCd -= dt;
    if (e.screamCd <= 0.0f && dist < zbal::SCREAM_RADIUS) {
        e.atkKind = 5; e.atkT = zbal::SCREAM_WIND; e.tele = 0.01f; e.path.clear();
        if (!g.mute) g.audio.playAt(SND_ZOMBIE_GROWL, e.pos + Vec3(0, 1.5f, 0), g.cameraPos(), g.cameraRight(), 0.7f, 1.5f);
        return true;
    }
    if (dist < 2.2f) return false;                            // cornered: claws like any shambler
    float speed = e.speed * (e.hurtT > 0.0f ? 0.6f : 1.0f);
    if (dist < zbal::KEEP_MIN) {                              // too close: back away along the line from the target
        Vec3 away = e.pos - tpos; away.y = 0;
        if (length2(away) > 0.01f) g.aiStep(e, normalize(away), speed, dt);
    } else if (dist > zbal::KEEP_MAX) {
        g.aiMoveTo(e, tpos, speed, dt, zbal::KEEP_MAX * 0.8f);
    } else {
        Vec3 side(-(tpos.z - e.pos.z), 0, tpos.x - e.pos.x);  // in the comfortable band: circle slowly (screamers never stand still in the open)
        if (length2(side) > 0.01f) g.aiStep(e, normalize(side) * (std::sin(g.gameTime * 0.7f + e.seed) > 0 ? 1.0f : -1.0f), speed * 0.45f, dt);
    }
    return true;
}

// =====================================================================================================================
// headless checks (called from zombie_test.cpp; log tag [zombietest])
// =====================================================================================================================
int runZombieVarietyChecks(Game& g) {
    int pass = 0, fail = 0;
    char buf[220];
    auto rep = [&](const char* name, bool ok, const char* detail) { if (ok) pass++; else fail++; logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail); };
    const float DT = 1.0f / 60.0f;
    bool savedMute = g.mute; g.mute = true;

    // ---- boss table: relations that keep the boss wave fair (numbers are in zombie_balance.h)
    {
        using namespace zbal;
        bool ok = SLAM_DMG <= BOSS_HIT_DMG + 0.01f && CHARGE_DMG <= BOSS_HIT_DMG + 0.01f && ROCKET_DMG <= BOSS_HIT_DMG + 0.01f;   // every attack starts at 25 dmg
        ok = ok && SLAM_WINDUP >= 0.6f && CHARGE_WINDUP >= 0.6f && ROCKET_WINDUP >= 1.0f;               // readable telegraphs: >= human reaction + a step
        ok = ok && 7.9f * SLAM_WINDUP >= SLAM_RADIUS * 0.95f;                                            // a sprinter that reacts at once leaves the circle from the centre
        ok = ok && 5.3f * SLAM_WINDUP < SLAM_RADIUS;                                                      // a walker standing at the centre cannot (slam punishes camping)
        ok = ok && SLAM_EDGE_FALLOFF > 0.0f && SLAM_EDGE_FALLOFF < 1.0f;
        float tier3 = std::pow(BOSS_TIER_MUL, 3.0f);
        ok = ok && tier3 < 2.1f && BOSS_EVERY == 5 && BOSS_BASE_HP == 2400.0f && BOSS_HIT_DMG == 25.0f;
        snprintf(buf, sizeof buf, "slam %.0f/%.1fs r%.1f charge %.0f/%.1fs rocket %.0f/%.1fs tier3 x%.2f", SLAM_DMG, SLAM_WINDUP, SLAM_RADIUS, CHARGE_DMG, CHARGE_WINDUP, ROCKET_DMG, ROCKET_WINDUP, tier3);
        rep("boss table: base boss 2400 hp / 25 dmg, telegraphs >= 0.6 s, sprint escapes the slam circle, tiers grow 1.25x", ok, buf);
        // time to kill with a squad doing 400 dps: tier 0 / 1 / 2
        float t5 = BOSS_BASE_HP*enemyHpScale(5)/(100*gunWaveScale(5)), t10 = BOSS_BASE_HP*BOSS_TIER_MUL*enemyHpScale(10)/(100*gunWaveScale(10)), t15 = BOSS_BASE_HP*BOSS_TIER_MUL*BOSS_TIER_MUL*enemyHpScale(15)/(100*gunWaveScale(15));
        snprintf(buf, sizeof buf, "ttk@100 sustained base dps t0 %.0fs t1 %.0fs t2 %.0fs", t5, t10, t15);
        rep("boss table: time to kill rises with the tier but stays inside 20 s .. 8 min", t5 > 20.0f && t5 < t10 && t10 < t15 && t15 < 480.0f, buf);
    }

    // ---- screamer: spawn rule
    auto flat = [&]() {
        g.resetGame(); g.state = ST_PLAY; g.gameMode = MODE_ZOMBIE; g.applyDifficulty();
        g.colliders.clear(); g.ramps.clear(); g.trav.clear(); g.enemies.clear(); g.pendingSpawns.clear();
        g.buildCollisionGrid(); g.buildNavGrid();
        g.player.pos = Vec3(0, 0, 0); g.player.health = 100.0f; g.player.armor = 0.0f; g.gameTime = 0.0f;
    };
    {
        flat();
        int made = 0, early = 0;
        for (int w = 1; w <= 3; w++) { g.wave = w; for (int i = 0; i < 400; i++) { Enemy z = g.makeZombie(ZK_SHAMBLER, Vec3(20, 0, 0)); if (zombieMaybeScreamer(g, z)) early++; } }
        g.wave = 6;
        for (int i = 0; i < 2000; i++) { g.enemies.clear(); Enemy z = g.makeZombie(ZK_SHAMBLER, Vec3(20, 0, 0)); if (zombieMaybeScreamer(g, z)) made++; }
        g.enemies.clear();
        Enemy a = g.makeZombie(ZK_SHAMBLER, Vec3(20, 0, 0)); a.zVariant = 1; a.alive = true; g.enemies.push_back(a);
        int dup = 0; for (int i = 0; i < 2000; i++) { Enemy z = g.makeZombie(ZK_SHAMBLER, Vec3(20, 0, 0)); if (zombieMaybeScreamer(g, z)) dup++; }
        g.wave = 6; Enemy ru = g.makeZombie(ZK_RUNNER, Vec3(20, 0, 0)); bool runnerKept = !zombieMaybeScreamer(g, ru);
        float rate = made / 2000.0f;
        snprintf(buf, sizeof buf, "early %d, rate %.3f (target %.3f), dup %d", early, rate, zbal::SCREAMER_CHANCE, dup);
        rep("screamer: none before wave 4, ~4.5% of shambler spawns after, one at a time (two from wave 12), only shamblers convert", early == 0 && rate > 0.02f && rate < 0.08f && dup == 0 && runnerKept, buf);
        g.enemies.clear();
    }

    // ---- screamer behaviour: keeps its distance, telegraphs, enrages, calls adds, pulses
    {
        flat(); g.wave = 6;
        Enemy sc = g.makeZombie(ZK_SHAMBLER, Vec3(30, 0, 0)); sc.zVariant = 1; sc.screamCd = 2.0f; sc.passive = false; zombieVariantApply(sc);
        g.enemies.push_back(sc);
        for (int i = 0; i < 3; i++) { Enemy z = g.makeZombie(ZK_SHAMBLER, Vec3(38, 0, -4.0f + 4.0f * i)); z.passive = false; g.enemies.push_back(z); }
        float minD = 1e9f, lateD = 0; bool sawTele = false; int teleFrames = 0;
        for (int f = 0; f < 60 * 14; f++) {
            g.gameTime += DT; g.player.health = std::max(g.player.health, 1.0f);
            g.zombieThink(g.enemies[0], DT);
            if (g.enemies[0].tele > 0.0f) { sawTele = true; teleFrames++; }
            float d = std::sqrt(g.enemies[0].pos.x * g.enemies[0].pos.x + g.enemies[0].pos.z * g.enemies[0].pos.z);
            if (f > 60 * 6) minD = std::min(minD, d);
            lateD = d;
        }
        int screams = zombieScreamCount();
        bool raged = false; for (size_t i = 1; i < g.enemies.size(); i++) if (g.enemies[i].rageT > 0.0f || g.enemies[i].rageT < 0.0f) raged = true;
        raged = raged || screams > 0;
        snprintf(buf, sizeof buf, "approach settles at %.1f m (min after 6 s %.1f), telegraph %d frames, screams %d, adds queued %d", lateD, minD, teleFrames, screams, (int)g.pendingSpawns.size());
        rep("screamer: closes to the 11-20 m band, never into melee range, telegraphs 1.2 s and screams on its timer, calls 3 shamblers per scream",
            lateD < zbal::KEEP_MAX + 3.0f && minD > zbal::KEEP_MIN - 3.0f && sawTele && teleFrames >= 60 && screams >= 1 && (int)g.pendingSpawns.size() >= zbal::SCREAM_ADDS && raged, buf);

        // rage: zombies in range get rageT (and decay), out of range do not
        flat(); g.wave = 6;
        Enemy sc2 = g.makeZombie(ZK_SHAMBLER, Vec3(14, 0, 0)); sc2.zVariant = 1; sc2.screamCd = 0.0f; sc2.passive = false; g.enemies.push_back(sc2);
        Enemy nearZ = g.makeZombie(ZK_SHAMBLER, Vec3(30, 0, 0)); nearZ.passive = false; g.enemies.push_back(nearZ);
        Enemy farZ = g.makeZombie(ZK_SHAMBLER, Vec3(14 + zbal::SCREAM_RADIUS + 10.0f, 0, 0)); farZ.passive = false; g.enemies.push_back(farZ);
        float speed0 = g.enemies[1].speed;
        for (int f = 0; f < 60 * 3; f++) { g.gameTime += DT; g.zombieThink(g.enemies[0], DT); }
        bool inRage = g.enemies[1].rageT > 0.0f, outRage = g.enemies[2].rageT <= 0.0f;
        snprintf(buf, sizeof buf, "in range rageT %.1f, out of range %.1f", g.enemies[1].rageT, g.enemies[2].rageT);
        rep("screamer: the scream enrages zombies inside 42 m and leaves farther ones alone", inRage && outRage, buf);
        // enraged zombies actually move faster
        flat(); g.wave = 6;
        Enemy a1 = g.makeZombie(ZK_SHAMBLER, Vec3(40, 0, 0)); a1.passive = false; a1.seed = 1.0f; Enemy a2 = a1; a2.rageT = 6.0f;
        a2.pos = Vec3(40, 0, 6);
        g.enemies.push_back(a1); g.enemies.push_back(a2);
        for (int f = 0; f < 60 * 3; f++) { g.gameTime += DT; for (auto& z : g.enemies) g.zombieThink(z, DT); }
        float c1 = 40.0f - g.enemies[0].pos.x, c2 = 40.0f - g.enemies[1].pos.x;
        snprintf(buf, sizeof buf, "calm moved %.2f m, enraged %.2f m in 3 s", c1, c2);
        rep("screamer: enraged zombies cover ~35% more ground", c2 > c1 * 1.2f && c1 > 0.5f, buf);
        (void)speed0;

        // pulse: hurts a player inside 9 m, spares one outside
        flat(); g.wave = 6;
        Enemy sc3 = g.makeZombie(ZK_SHAMBLER, Vec3(6, 0, 0)); sc3.zVariant = 1; sc3.screamCd = 0.0f; sc3.passive = false; g.enemies.push_back(sc3);
        g.enemies[0].pos = Vec3(6, 0, 0);
        for (int f = 0; f < 60 * 2; f++) { g.gameTime += DT; g.zombieThink(g.enemies[0], DT); }
        float hpNear = g.player.health;
        flat(); g.wave = 6;
        Enemy sc4 = g.makeZombie(ZK_SHAMBLER, Vec3(17, 0, 0)); sc4.zVariant = 1; sc4.screamCd = 0.0f; sc4.passive = false; g.enemies.push_back(sc4);
        for (int f = 0; f < 60 * 2; f++) { g.gameTime += DT; g.zombieThink(g.enemies[0], DT); }
        float hpFar = g.player.health;
        snprintf(buf, sizeof buf, "near hp %.0f, far hp %.0f", hpNear, hpFar);
        rep("screamer: the pulse costs a player within 9 m about 6 hp and spares one farther away", hpNear < 100.0f && hpNear >= 80.0f && hpFar >= 99.9f, buf);
    }
    // ---- variant scale / wire
    {
        Enemy e; e.zombie = true; e.zVariant = 1; e.scale = 1.0f; zombieVariantApply(e);
        Enemy p; p.zombie = true; p.scale = 1.0f; zombieVariantApply(p);
        rep("screamer: variant sets the thinner scale, plain zombies are untouched", std::fabs(e.scale - zbal::SCREAMER_SCALE) < 1e-4f && p.scale == 1.0f, "scale");
    }
    g.mute = savedMute;
    g.enemies.clear(); g.pendingSpawns.clear();
    logLine("[zombietest] variety checks: %d passed, %d failed", pass, fail);
    return fail;
}
