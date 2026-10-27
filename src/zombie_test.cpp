// Headless zombie mode test.   MW4.exe --zombietest   (results go to mw4.log, exit code = number of failures)
// Drives the real Game zombie spawn / wave / queue code with synthetic state; tests are added phase by phase.
#include "game.h"

#include <cmath>
#include <cstdio>
#include <algorithm>

namespace {

int g_pass = 0, g_fail = 0;

void report(const char* name, bool ok, const char* fmt = "", int a = 0, int b = 0, int c = 0, int d = 0) {
    char detail[160];
    snprintf(detail, sizeof(detail), fmt, a, b, c, d);
    if (ok) g_pass++; else g_fail++;
    logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

const float DT = 1.0f / 60.0f;

} // namespace

int Game::runZombieTests() {
    g_pass = g_fail = 0;
    logLine("[zombietest] ---- begin ----");

    auto resetAll = [&]() {
        resetGame();
        state = ST_PLAY;
        gameMode = MODE_ZOMBIE;
        for (int i = 0; i < 256; i++) { keys[i] = false; pressed[i] = false; }
        for (int i = 0; i < 3; i++) { mouseDown[i] = false; mousePressed[i] = false; }
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        player.armor = 0.0f;
        difficulty = DIFF_REGULAR;
        applyDifficulty();
        wave = 0;
        gameTime = 0.0f;
    };
    auto tickWorld = [&](int n, float dt = DT) {
        for (int i = 0; i < n; i++) {
            gameTime += dt;
            updateEnemies(dt);
            updateSpecials(dt);
            updateGrenades(dt);
            updateWaves(dt);
            updateTimers(dt);
        }
    };

    // ------------------------------------------------------------------ T1: wave health table
    {
        resetAll();
        float h1 = zombieHpBase(1), h2 = zombieHpBase(2), h3 = zombieHpBase(3), h5 = zombieHpBase(5);
        bool table = std::fabs(h1 - 355.0f) < 0.5f && std::fabs(h2 - 426.0f) < 0.5f &&
                     std::fabs(h3 - 511.2f) < 0.5f && std::fabs(h5 - 736.1f) < 0.5f;
        report("T1 wave health: 355 / 426 / 511.2 / 736.1", table, "%d %d %d %d (x10)",
               (int)(h1 * 10), (int)(h2 * 10), (int)(h3 * 10), (int)(h5 * 10));

        wave = 3;
        difficultyHealth = 1.0f;
        Enemy s = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 10));
        bool spawnOk = std::fabs(s.health - zombieHpBase(3)) < 0.5f && s.maxHealth == s.health;
        difficultyHealth = 1.3f;
        Enemy s2 = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 10));
        bool diffOk = std::fabs(s2.health - zombieHpBase(3) * 1.3f) < 0.5f;
        report("T1 spawned shambler matches the table, difficulty still multiplies", spawnOk && diffOk,
               "hp %d scaled %d", (int)s.health, (int)s2.health);
    }

    // ------------------------------------------------------------------ T2: wave spawn count table
    {
        resetAll();
        static const int expect[12] = { 8, 9, 11, 12, 14, 16, 19, 21, 24, 28, 32, 37 };
        bool ok = true;
        int badWave = 0, badGot = 0;
        for (int w = 1; w <= 12; w++) {
            startWave();
            if (wave != w || toSpawn != expect[w - 1]) {
                ok = false;
                badWave = w;
                badGot = toSpawn;
                break;
            }
        }
        report("T2 wave count: round(8 * 1.15^(w-1)) over waves 1..12", ok, "bad wave %d got %d", badWave, badGot);
    }

    // ------------------------------------------------------------------ T5: brute rebalance
    {
        resetAll();
        wave = 5;
        Enemy b = makeZombie(ZK_BRUTE, Vec3(0, 0, 10));
        bool stats = std::fabs(b.health - zombieHpBase(5) * 1.6f) < 0.5f && std::fabs(b.speed - 2.7f) < 0.01f;
        report("T5 brute health x1.6, speed 2.7", stats, "hp %d speed %d", (int)b.health, (int)(b.speed * 100));

        resetAll();
        wave = 1;
        Enemy brute = makeZombie(ZK_BRUTE, Vec3(0, 0, 1.0f));
        brute.passive = false;
        brute.attackT = 0.0f;
        float hp0 = player.health;
        zombieThink(brute, DT);
        report("T5 brute melee deals 40 (REGULAR)", std::fabs((hp0 - player.health) - 40.0f) < 0.01f,
               "damage %d", (int)(hp0 - player.health));

        bool faster = true;
        int badD = 0, badW = 0;
        for (int d = 0; d < DIFF_COUNT && faster; d++) {
            difficulty = d;
            applyDifficulty();
            for (int w = 5; w <= 30; w++) {
                wave = w;
                Enemy run = makeZombie(ZK_RUNNER, Vec3(0, 0, 10));
                Enemy bru = makeZombie(ZK_BRUTE, Vec3(0, 0, 10));
                if (!(run.speed > bru.speed)) { faster = false; badD = d; badW = w; break; }
            }
        }
        report("T5 runner is faster than the brute on waves 5..30, all difficulties", faster, "difficulty %d wave %d", badD, badW);
    }

    // ------------------------------------------------------------------ T10: pending spawn queue [D1]
    {
        resetAll();
        wave = 3;
        enemies.clear();
        for (int i = 0; i < 5; i++) {
            Enemy e;
            e.zombie = true;
            e.alive = true;
            e.health = e.maxHealth = 100.0f;
            e.netId = 500 + i;
            e.pos = Vec3((float)i * 2.0f, 0, 0);
            enemies.push_back(e);
        }
        int before = (int)enemies.size();
        for (auto& e : enemies) queueZombie(ZK_CRAWLER, e.pos + Vec3(0, 0, 1.0f));   // what enemyKilledHook does inside explode()
        bool stable = (int)enemies.size() == before;
        flushPendingSpawns(0.0f);
        bool spawned = (int)enemies.size() == before + 5;
        bool sane = true;
        for (int i = before; i < (int)enemies.size(); i++) {
            const Enemy& e = enemies[i];
            if (!e.alive || !e.zombie || e.zKind != ZK_CRAWLER || !std::isfinite(e.pos.x) || !std::isfinite(e.pos.y) || !std::isfinite(e.pos.z)) sane = false;
        }
        report("T10 queue does not grow enemies mid-loop and flushes all on free cells", stable && spawned && sane,
               "before %d after %d", before, (int)enemies.size());
        queueZombie(ZK_CRAWLER, Vec3(0, 0, 0));
        resetGame();
        report("T10 resetGame clears the pending queue", pendingSpawns.empty(), "left %d", (int)pendingSpawns.size());
    }

    // ------------------------------------------------------------------ T12: every kind builds through makeZombie
    {
        resetAll();
        wave = 6;
        bool ok = ZK_COUNT == 11;
        int badKind = -1;
        for (int k = 0; k < ZK_COUNT; k++) {
            Enemy e = makeZombie(k, Vec3(0, 0, 10));
            bool sane = e.zombie && e.zKind == k && e.health > 0.0f && e.maxHealth == e.health &&
                        e.scale > 0.0f && e.speed > 0.0f;
            if (!sane) { ok = false; badKind = k; break; }
        }
        report("T12 all 11 kinds build with sane stats, ZK_COUNT == 11", ok, "bad kind %d", badKind);
    }

    resetAll();
    logLine("[zombietest] ---- %d passed, %d failed ----", g_pass, g_fail);
    return g_fail;
}
