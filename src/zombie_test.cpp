// Headless zombie mode test.   MW4.exe --zombietest   (results go to mw4.log, exit code = number of failures)
// Drives the real Game zombie spawn / wave / queue code with synthetic state; tests are added phase by phase.
#include <unordered_map>
#include "game.h"
#include "zombie_balance.h"
#include "extraction_assets.h"

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <windows.h>

void runAiTests(Game& g, int& pass, int& fail);   // ai_test.cpp (D1 D2 D3 D6 D8 D9 D14 D16)
bool zombieVariantHoldsRange(const Enemy&,float);

namespace {

int g_pass = 0, g_fail = 0;

void report(const char* name, bool ok, const char* fmt = "", int a = 0, int b = 0, int c = 0, int d = 0) {
    char detail[160];
    snprintf(detail, sizeof(detail), fmt, a, b, c, d);
    if (ok) g_pass++; else g_fail++;
    logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

const float DT = 1.0f / 60.0f;

struct HordeProgressWindow {
    std::unordered_map<int,Vec3> previous;
    struct Stalled {int id;float distance,moved;};
    std::vector<Stalled> stalled;
    int alive=0,farCount=0;
    void snapshot(const std::vector<Enemy>& enemies) {
        previous.clear();for(const auto& e:enemies)if(e.alive)previous[e.netId]=e.pos;
    }
    void sample(const std::vector<Enemy>& enemies,const Vec3& target) {
        alive=farCount=0;stalled.clear();
        for(const auto& e:enemies)if(e.alive) {
            alive++;
            const float distance=length(Vec3(e.pos.x-target.x,0,e.pos.z-target.z));
            if(distance>4.f)farCount++;
            auto old=previous.find(e.netId);if(old==previous.end())continue;
            const float moved=length(Vec3(e.pos.x-old->second.x,0,e.pos.z-old->second.z));
            const bool holder=e.zKind==ZK_SPITTER||e.zKind==ZK_ANCHOR||e.zKind==ZK_HOST||e.zKind==ZK_TELEPORTER||e.zKind==ZK_VOLATILE||zombieVariantHoldsRange(e,distance);
            if(distance>4.f&&moved<1.5f&&!holder)stalled.push_back({e.netId,distance,moved});
        }
        snapshot(enemies);
    }
};

} // namespace

int Game::runZombieTests() {
    g_pass = g_fail = 0;
    logLine("[zombietest] ---- begin ----");
    rnd01Seed(0);      // same RNG stream standalone and inside --alltests

    auto resetAll = [&]() {
        resetGame();
        botRoster.clear(); // this fixture tests the hostile director; co-op roster cases use their own fixture
        waveScaling = false; reviveEnabled = true;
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
        bool table = std::fabs(h1 - 200.0f) < 0.5f && std::fabs(h2 - 230.0f) < 0.5f &&
                     std::fabs(h3 - 264.5f) < 0.5f && std::fabs(h5 - 349.8f) < 0.5f;
        report("T1 wave health: 200 / 230 / 264.5 / 349.8 (x1.15 a wave)", table, "%d %d %d %d (x10)",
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
            int want = (w % 5 == 0 && hostilesEnabled) ? std::max(2, expect[w - 1] * 6 / 10) : expect[w - 1];   // boss rounds (Phase 6) spawn 60%
            if(w>=2&&w%5!=0&&1+(w-2)%3==3)want=std::max(8,want*3/4); // runner surges exchange count for speed
            if (wave != w || toSpawn != want) {
                ok = false;
                badWave = w;
                badGot = toSpawn;
                break;
            }
        }
        report("T2 wave count: base growth with authored boss and runner-surge budgets", ok, "bad wave %d got %d", badWave, badGot);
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

    // ------------------------------------------------------------------ T9: corpse host bursts, periodic cap, death burst
    {
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        Enemy h = makeZombie(ZK_HOST, Vec3(0, 0, 20));
        h.passive = false;
        h.health = h.maxHealth = 1000.0f;
        h.attackT = 999.0f;
        h.spawnT = 999.0f;                      // keep the periodic spawn out of this check
        enemies.clear();
        enemies.push_back(h);

        int before = (int)enemies.size();
        enemies[0].health = 659.0f;
        zombieThink(enemies[0], DT);
        flushPendingSpawns(1.0f);
        int after66 = (int)enemies.size() - before;

        enemies[0].health = 329.0f;
        zombieThink(enemies[0], DT);
        flushPendingSpawns(1.0f);
        int after33 = (int)enemies.size() - before - after66;

        report("T9 host bursts exactly 4 crawlers at 66% and 33%", after66 == 4 && after33 == 4,
               "at 66%% %d, at 33%% %d", after66, after33);

        // periodic spawn: telegraph then 1-2 zombies, lifetime counter advances
        resetAll();
        wave = 5;
        Enemy p = makeZombie(ZK_HOST, Vec3(0, 0, 20));
        p.passive = false;
        p.health = p.maxHealth = 1000.0f;
        p.attackT = 999.0f;
        p.spawnT = 0.0f;
        p.atkT = 0.0f;
        enemies.clear();
        enemies.push_back(p);
        zombieThink(enemies[0], DT);             // starts the 0.4 s telegraph
        bool teleOk = pendingSpawns.empty() && enemies[0].atkT > 0.0f;
        zombieThink(enemies[0], 0.5f);           // telegraph expires: queue 1-2
        int queued = (int)pendingSpawns.size();
        flushPendingSpawns(1.0f);
        int spawned = enemies[0].spawnedCount;
        report("T9 host telegraphs, then spawns 1-2 zombies and counts them", teleOk && queued >= 1 && queued <= 2 && spawned == queued,
               "queued %d spawned %d", queued, spawned);

        // lifetime cap
        resetAll();
        wave = 5;
        Enemy cap = makeZombie(ZK_HOST, Vec3(0, 0, 20));
        cap.passive = false;
        cap.health = cap.maxHealth = 1000.0f;
        cap.attackT = 999.0f;
        cap.spawnT = 0.0f;
        cap.atkT = 0.0f;
        cap.spawnedCount = HOST_MAX_PERIODIC_SPAWNS;
        enemies.clear();
        enemies.push_back(cap);
        zombieThink(enemies[0], DT);
        bool capOk = pendingSpawns.empty();
        report("T9 host never spawns past its lifetime limit", capOk, "queued %d", (int)pendingSpawns.size());

        // hard alive cap
        resetAll();
        wave = 5;
        enemies.clear();
        for (int i = 0; i < MAX_ZOMBIES_ALIVE; i++) {
            Enemy z;
            z.zombie = true;
            z.alive = true;
            z.health = z.maxHealth = 100.0f;
            z.pos = Vec3((float)(i % 10) * 1.5f, 0, (float)(i / 10) * 1.5f);
            enemies.push_back(z);
        }
        Enemy capped = makeZombie(ZK_HOST, Vec3(0, 0, 20));
        capped.passive = false;
        capped.health = capped.maxHealth = 1000.0f;
        capped.attackT = 999.0f;
        capped.spawnT = 0.0f;
        capped.atkT = 0.0f;
        enemies.push_back(capped);
        zombieThink(enemies.back(), DT);
        bool hardCapOk = pendingSpawns.empty();
        report("T9 host never spawns at the MAX_ZOMBIES_ALIVE ceiling", hardCapOk, "alive %d queued %d", aliveEnemies(), (int)pendingSpawns.size());

        // death burst: exactly 7 crawlers at wave 5
        resetAll();
        wave = 5;
        enemies.clear();
        powerupDrops.clear();
        Enemy d = makeZombie(ZK_HOST, Vec3(0, 0, 10));
        d.burstDead = false;
        enemies.push_back(d);
        enemyKilledHook(enemies[0], false);
        int deathQueued = (int)pendingSpawns.size();
        flushPendingSpawns(1.0f);
        int crawlers = 0;
        for (auto& e : enemies) if (e.alive && e.zombie && e.zKind == ZK_CRAWLER) crawlers++;
        report("T9 host death burst releases exactly 7 crawlers (wave < 10)", deathQueued == 7 && crawlers == 7,
               "queued %d crawlers %d", deathQueued, crawlers);

        // 200 randomised death bursts while iterating enemies: the queue must keep the vector stable
        bool stable = true;
        for (int it = 0; it < 200 && stable; it++) {
            enemies.clear();
            pendingSpawns.clear();
            powerupDrops.clear();
            Enemy hb = makeZombie(ZK_HOST, Vec3(0, 0, 10));
            hb.burstDead = false;
            enemies.push_back(hb);
            size_t sz = enemies.size();
            for (auto& e : enemies) if (e.alive && e.zKind == ZK_HOST) enemyKilledHook(e, false);
            if (enemies.size() != sz) stable = false;
            flushPendingSpawns(1.0f);
            if ((int)enemies.size() != 1 + 7) stable = false;
        }
        report("T9 200 host death bursts inside an enemies loop do not invalidate it", stable,
               "last size %d", (int)enemies.size());
    }

    // ------------------------------------------------------------------ T6: volatile / bomb-vest
    {
        bool faster = true;
        int badD = 0, badW = 0;
        for (int d = 0; d < DIFF_COUNT && faster; d++) {
            difficulty = d;
            applyDifficulty();
            for (int w = 1; w <= 40; w++) {
                wave = w;
                Enemy v = makeZombie(ZK_VOLATILE, Vec3(0, 0, 10));
                Enemy r = makeZombie(ZK_RUNNER, Vec3(0, 0, 10));
                if (!(v.speed > r.speed)) { faster = false; badD = d; badW = w; break; }
            }
        }
        report("T6 volatile is faster than the runner on waves 1..40, all difficulties", faster,
               "difficulty %d wave %d", badD, badW);

        // flat 10 on REGULAR inside 4.4 m, 0 outside
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy vNear = makeZombie(ZK_VOLATILE, Vec3(0, 0, 3.0f));
        enemies.clear();
        enemies.push_back(vNear);
        volatileBlast(enemies[0]);
        float dmgNear = 100.0f - player.health;

        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy vFar = makeZombie(ZK_VOLATILE, Vec3(0, 0, 6.0f));
        enemies.clear();
        enemies.push_back(vFar);
        volatileBlast(enemies[0]);
        float dmgFar = 100.0f - player.health;

        resetAll();
        wave = 5;
        difficulty = DIFF_VETERAN;
        applyDifficulty();
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy vet = makeZombie(ZK_VOLATILE, Vec3(0, 0, 3.0f));
        enemies.clear();
        enemies.push_back(vet);
        volatileBlast(enemies[0]);
        float dmgVet = 100.0f - player.health;

        report("T6 volatile deals exactly 10 (REGULAR, 3 m), 0 at 6 m, 13.5 on VETERAN",
               std::fabs(dmgNear - 10.0f) < 0.01f && dmgFar < 0.01f && std::fabs(dmgVet - 13.5f) < 0.01f,
               "near %d far %d vet %d", (int)(dmgNear * 10), (int)(dmgFar * 10), (int)(dmgVet * 10));

        // exactly one explosion per volatile: fuse and shot in the same frame, both orders
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy one = makeZombie(ZK_VOLATILE, Vec3(0, 0, 3.0f));
        enemies.clear();
        enemies.push_back(one);
        volatileBlast(enemies[0]);
        enemyKilledHook(enemies[0], false);
        float onceA = 100.0f - player.health;

        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy one2 = makeZombie(ZK_VOLATILE, Vec3(0, 0, 3.0f));
        enemies.clear();
        enemies.push_back(one2);
        enemyKilledHook(enemies[0], false);          // shot first
        volatileBlast(enemies[0]);                   // fuse in the same frame
        float onceB = 100.0f - player.health;

        report("T6 volatile explodes exactly once (fuse+shot, both orders)", std::fabs(onceA - 10.0f) < 0.01f && std::fabs(onceB - 10.0f) < 0.01f,
               "blast then shot %d, shot then blast %d", (int)(onceA * 10), (int)(onceB * 10));

        // chain: two volatiles 3 m apart both explode, each only once
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy a = makeZombie(ZK_VOLATILE, Vec3(0, 0, 3.0f));
        Enemy b = makeZombie(ZK_VOLATILE, Vec3(0, 0, 6.0f));
        b.health = 1.0f;
        b.maxHealth = 100.0f;                        // collateral from a is lethal, so b chains
        enemies.clear();
        enemies.push_back(a);
        enemies.push_back(b);
        volatileBlast(enemies[0]);
        bool both = enemies[0].exploded && enemies[1].exploded;
        float chainDmg = 100.0f - player.health;
        volatileBlast(enemies[0]);
        volatileBlast(enemies[1]);
        float after = 100.0f - player.health;
        report("T6 chain: both volatiles explode once, only the near one hurts the player",
               both && std::fabs(chainDmg - 10.0f) < 0.01f && std::fabs(after - 10.0f) < 0.01f,
               "both %d dmg %d after repeat %d", both, (int)(chainDmg * 10), (int)(after * 10));
    }

    // ------------------------------------------------------------------ T8: anchor / trapper root
    {
        resetAll();
        wave = 6;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        player.onGround = true;
        Enemy an = makeZombie(ZK_ANCHOR, Vec3(0, 0, 12.0f));
        an.passive = false;
        an.atkCd = 0.0f;
        an.attackT = 999.0f;
        enemies.clear();
        enemies.push_back(an);

        zombieThink(enemies[0], DT);                        // starts the 0.8 s wind-up
        bool windup = enemies[0].atkT > 0.7f && eProjs.empty();
        zombieThink(enemies[0], 0.9f);                      // wind-up expires: fire
        bool fired = eProjs.size() == 1 && eProjs[0].kind == 3 && eProjs[0].src == enemies[0].netId;
        report("T8 anchor winds up, then fires a straight tendril (kind 3, src = anchor netId)", windup && fired,
               "windup %d projs %d", windup, (int)eProjs.size());

        // a passive anchor never fires
        resetAll();
        wave = 6;
        player.pos = Vec3(0, 0, 0);
        Enemy pas = makeZombie(ZK_ANCHOR, Vec3(0, 0, 12.0f));
        pas.passive = true;
        pas.atkCd = 0.0f;
        enemies.clear();
        enemies.push_back(pas);
        zombieThink(enemies[0], DT);
        report("T8 passive anchor never winds up or fires", enemies[0].atkT <= 0.0f && eProjs.empty(),
               "atkT %d projs %d", (int)(enemies[0].atkT * 100), (int)eProjs.size());

        // tendril hit: root 2.5 s, 4 damage, source recorded
        resetAll();
        wave = 6;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        player.onGround = true;
        Enemy a2 = makeZombie(ZK_ANCHOR, Vec3(0, 0, 12.0f));
        a2.passive = false;
        a2.atkCd = 999.0f;
        a2.attackT = 999.0f;
        enemies.clear();
        enemies.push_back(a2);
        fireEnemyProj(Vec3(0, 1.5f, 12.0f), Vec3(0, 1.0f, 0), 3, ANCHOR_TENDRIL_DMG, 30.0f);
        eProjs.back().src = enemies[0].netId;
        int guard = 0;
        while (!eProjs.empty() && guard++ < 180) updateSpecials(DT);
        bool rooted = std::fabs(player.rootT - ANCHOR_ROOT_TIME) < 0.01f && std::fabs(player.health - 96.0f) < 0.01f &&
                      player.rootSrc == enemies[0].netId;
        report("T8 tendril hit roots for 2.5 s and deals exactly 4", rooted,
               "root %d hp %d", (int)(player.rootT * 10), (int)(player.health * 10));

        // movement + jump blocked, looking still works
        keys[g_set.key[ACT_FORWARD]] = true;
        keys[g_set.key[ACT_JUMP]] = true;
        player.onGround = true;
        Vec3 p0 = player.pos;
        for (int i = 0; i < 12; i++) updatePlayer(DT);
        float moved = std::sqrt((player.pos.x - p0.x) * (player.pos.x - p0.x) + (player.pos.z - p0.z) * (player.pos.z - p0.z));
        bool frozen = moved < 0.001f && player.vel.y < 1.0f;
        float yaw0 = player.yaw;
        mouseDX = 0.5f;
        updatePlayer(DT);
        bool canLook = std::fabs(player.yaw - yaw0) > 0.0001f;
        keys[g_set.key[ACT_FORWARD]] = false;
        keys[g_set.key[ACT_JUMP]] = false;
        report("T8 rooted player cannot walk or jump, but can still look", frozen && canLook,
               "moved %d jumpV %d look %d", (int)(moved * 1000), (int)(player.vel.y * 10), canLook);

        // the root runs out after 2.5 s and leaves a 1.5 s grace period
        int frames = 0;
        while (player.rootT > 0.0f && frames < 600) { updateSpecials(DT); frames++; }
        float rootTime = (float)frames * DT;
        bool timed = std::fabs(rootTime - ANCHOR_ROOT_TIME) < 0.05f && player.rootImmuneT > 1.4f;
        report("T8 root ends at 2.5 s and starts the 1.5 s grace period", timed,
               "time %d grace %d", (int)(rootTime * 100), (int)(player.rootImmuneT * 100));

        // a second tendril during the grace period damages but does not root again
        player.health = 100.0f;
        fireEnemyProj(Vec3(0, 1.5f, 12.0f), Vec3(0, 1.0f, 0), 3, ANCHOR_TENDRIL_DMG, 30.0f);
        eProjs.back().src = enemies[0].netId;
        guard = 0;
        while (!eProjs.empty() && guard++ < 180) updateSpecials(DT);
        bool immuneOk = player.rootT <= 0.0f && std::fabs(player.health - 96.0f) < 0.01f;
        report("T8 tendril during the grace period damages but does not root", immuneOk,
               "root %d hp %d", (int)(player.rootT * 10), (int)(player.health * 10));

        // killing the anchor breaks the root immediately
        auto rootAgain = [&]() {
            player.rootImmuneT = 0.0f;
            player.health = 100.0f;
            fireEnemyProj(Vec3(0, 1.5f, 12.0f), Vec3(0, 1.0f, 0), 3, ANCHOR_TENDRIL_DMG, 30.0f);
            eProjs.back().src = enemies[0].netId;
            int g2 = 0;
            while (!eProjs.empty() && g2++ < 180) updateSpecials(DT);
        };
        rootAgain();
        bool rootedAgain = player.rootT > 2.0f;
        enemies[0].alive = false;
        updateSpecials(DT);
        bool killBreak = rootedAgain && player.rootT <= 0.0f && player.rootImmuneT > 1.4f;
        report("T8 killing the anchor breaks the root immediately", killBreak,
               "rooted %d root %d", rootedAgain, (int)(player.rootT * 10));

        // 20% of the anchor's max health breaks it, 19% does not
        enemies[0].alive = true;
        enemies[0].health = enemies[0].maxHealth;
        rootAgain();
        float mh = enemies[0].maxHealth;
        enemies[0].health = player.rootAnchorHp0 - 0.19f * mh;
        updateSpecials(DT);
        bool stillRooted = player.rootT > 0.0f;
        enemies[0].health = player.rootAnchorHp0 - 0.21f * mh;
        updateSpecials(DT);
        bool dmgBreak = player.rootT <= 0.0f;
        report("T8 20% anchor damage breaks the root, 19% does not", stillRooted && dmgBreak,
               "at19 %d at21 %d", stillRooted, dmgBreak);

        // death and respawn clear the root
        enemies[0].health = enemies[0].maxHealth;
        rootAgain();
        bool wasRooted = player.rootT > 0.0f;
        killPlayer();
        bool deathClear = wasRooted && player.rootT <= 0.0f;
        player.rootT = ANCHOR_ROOT_TIME;                    // stale root: respawn must clear it too
        mouseCaptured = true;                               // no window in this test: keep captureMouse(true) from clipping the real cursor
        respawnPlayer();
        bool respawnClear = player.rootT <= 0.0f && player.rootImmuneT <= 0.0f;
        report("T8 death and respawn clear the root", deathClear && respawnClear,
               "death %d respawn %d", deathClear, respawnClear);
    }

    // ------------------------------------------------------------------ T7: teleporter
    {
        resetAll();
        wave = 7;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        colliders.clear();                              // synthetic world: one pillar + a real nav grid, so the landing check means something
        ramps.clear();
        AABB pillar;
        pillar.mn = Vec3(3.0f, 0.0f, 3.0f);
        pillar.mx = Vec3(5.0f, 3.0f, 5.0f);
        colliders.push_back(pillar);
        buildCollisionGrid();
        buildNavGrid();

        Enemy tp = makeZombie(ZK_TELEPORTER, Vec3(0, 0, 12.0f));
        tp.passive = false;
        tp.blinkT = 0.2f;
        tp.attackT = 999.0f;
        enemies.clear();
        enemies.push_back(tp);

        Vec3 start = enemies[0].pos, prev = start;
        float maxJump = 0.0f;
        bool inCollider = false;
        for (int i = 0; i < 480; i++) {                 // 8 s
            zombieThink(enemies[0], DT);
            if (length(enemies[0].pos - prev) > 1.0f) maxJump = std::max(maxJump, length(enemies[0].pos - start));
            if (circleBlocked(enemies[0].pos.x, enemies[0].pos.z, enemies[0].pos.y, 0.34f, 1.82f, 0.5f)) inCollider = true;
            prev = enemies[0].pos;
        }
        report("T7 teleporter blinks more than 2 m within 8 s and never lands in a collider", maxJump > 2.0f && !inCollider,
               "jump %d inCollider %d", (int)(maxJump * 10), inCollider);

        // melee: 5 damage, then not again before the 5.0 s cooldown
        resetAll();
        wave = 7;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy mt = makeZombie(ZK_TELEPORTER, Vec3(0, 0, 1.0f));
        mt.passive = false;
        mt.attackT = 0.0f;
        mt.blinkT = 999.0f;                             // stay in melee range for this check
        enemies.clear();
        enemies.push_back(mt);
        zombieThink(enemies[0], DT);
        float dmg1 = 100.0f - player.health;
        float el = 0.0f, t2 = -1.0f;
        for (int i = 0; i < 330 && t2 < 0.0f; i++) {    // 5.5 s
            zombieThink(enemies[0], DT);
            el += DT;
            if (100.0f - player.health > dmg1 + 0.01f) t2 = el;
        }
        report("T7 teleporter melees for exactly 5, then not again before 5.0 s",
               std::fabs(dmg1 - 5.0f) < 0.01f && t2 >= 4.9f && t2 <= 5.1f,
               "dmg %d second hit %d", (int)(dmg1 * 10), (int)(t2 * 10));
    }

    // ------------------------------------------------------------------ T11: brute throws a zombie
    {
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        colliders.clear();
        ramps.clear();
        buildCollisionGrid();
        buildNavGrid();

        Enemy br = makeZombie(ZK_BRUTE, Vec3(0, 0, 12.0f));
        br.passive = false;
        br.throwCd = 0.0f;
        Enemy donor = makeZombie(ZK_SHAMBLER, Vec3(2.0f, 0, 12.0f));
        donor.passive = true;
        enemies.clear();
        enemies.push_back(br);
        enemies.push_back(donor);
        int kills0 = kills, score0 = score;

        bool projSeen = false;
        for (int i = 0; i < 90 && !projSeen; i++) {                  // wind-up is 0.9 s
            zombieThink(enemies[0], DT);
            for (auto& p : eProjs) if (p.kind == 2) projSeen = true;
        }
        bool donorGone = !enemies[1].alive;
        bool unpaid = kills == kills0 && score == score0;
        report("T11 brute consumes the donor without credit and fires a flung-zombie projectile",
               projSeen && donorGone && unpaid, "proj %d donorGone %d unpaid %d", projSeen, donorGone, unpaid);

        // the projectile hits for 14 (REGULAR) and shoves the player
        player.health = 100.0f;
        float hp0 = player.health;
        for (int i = 0; i < 240 && player.health >= hp0; i++) updateSpecials(DT);
        float flingDmg = hp0 - player.health;
        report("T11 flung zombie deals 14 damage on a hit", std::fabs(flingDmg - 14.0f) < 0.5f, "dmg %d (x10)", (int)(flingDmg * 10));

        // no donor available: the brute just melees for 40
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        player.health = 100.0f;
        Enemy mb = makeZombie(ZK_BRUTE, Vec3(0, 0, 1.2f));
        mb.passive = false;
        mb.attackT = 0.0f;
        mb.throwCd = 0.0f;
        enemies.clear();
        enemies.push_back(mb);
        bool noProj = true;
        for (int i = 0; i < 60; i++) {
            zombieThink(enemies[0], DT);
            for (auto& p : eProjs) if (p.kind == 2) noProj = false;
        }
        float meleeDmg = 100.0f - player.health;
        report("T11 brute without a donor melees for 40 and throws nothing", noProj && std::fabs(meleeDmg - 40.0f) < 0.5f,
               "dmg %d (x10) noProj %d", (int)(meleeDmg * 10), noProj);
    }

    // ------------------------------------------------------------------ T13-T15: boss round
    {
        resetAll();
        hostilesEnabled = true;
        colliders.clear();
        ramps.clear();
        buildCollisionGrid();
        buildNavGrid();
        wave = 4;
        startWave();                                    // -> wave 5
        bool pend = bossPending && wave == 5;
        int ts = toSpawn;
        enemies.clear();
        tickWorld(60);                                  // 1 s: boss not out yet, nothing spawns, wave cannot clear
        bool held = bossPending && enemies.empty() && !waveClear && toSpawn == ts;
        toSpawn = 0;                                    // only the boss and its escorts count below
        // Stop exactly on the spawn tick so queued positions still describe
        // the authored escort ring rather than a second of chasing/moving boss.
        for(int i=0;i<180&&bossPending;i++)tickWorld(1);
        int bosses = 0;
        for (auto& e : enemies) if (e.alive && e.type == ET_BOSS && !e.zombie) bosses++;
        float expectHp = zbal::BOSS_BASE_HP * zbal::enemyHpScale(wave) * difficultyHealth;
        bool hpOk = bosses == 1 && std::fabs(enemies[0].maxHealth - expectHp) < 1.0f;
        bool ring=pendingSpawns.size()==8;
        const Vec3 origin=enemies[0].pos;
        for(const auto& escort:pendingSpawns) {
            const float d=length(Vec3(escort.pos.x-origin.x,0,escort.pos.z-origin.z));
            if(d<1.5f||d>8.f)ring=false;
        }
        tickWorld(72);                                  // last escort is delayed 7 * 0.15 = 1.05 s; allow the full queue to flush
        int esc = 0;
        for (auto& e : enemies) if (e.alive && e.zombie) {
            esc++;
        }
        report("T13 wave 5: boss pending, wave held, exactly one boss with zombie-scale HP, 8 escorts around it",
               pend && held && bosses == 1 && hpOk && esc == 8 && ring,
               "pend %d held %d bosses %d esc %d", pend, held, bosses, hpOk ? esc : -1);

        int bossWaves = 0, others = 0;
        for (int w = 1; w <= 15; w++) {
            resetAll();
            hostilesEnabled = true;
            wave = w - 1;
            startWave();
            if (bossPending) { if (w % 5 == 0) bossWaves++; else others++; }
            else if (w % 5 == 0) others++;
        }
        resetAll();
        gameMode = MODE_SURVIVAL;
        hostilesEnabled = true;
        wave = 4;
        startWave();
        bool survOk = bossPending && wave == 5;
        report("T14 waves 5, 10, 15 are boss waves, all others are not; survival still boss-pends on wave 5",
               bossWaves == 3 && others == 0 && survOk, "boss %d other %d surv %d", bossWaves, others, survOk);

        // every boss spawn is 25% stronger than the one before (health, speed), restarting at tier 0 on a new run
        resetAll();
        wave = 5; difficultyHealth = 1.0f;
        player.pos = Vec3(0, 0, 0);
        enemies.clear();
        spawnBoss(); spawnBoss(); spawnBoss();
        bool tiers = enemies.size() >= 3 && enemies[0].bossTier == 0 && enemies[1].bossTier == 1 && enemies[2].bossTier == 2;
        float h0 = enemies[0].maxHealth, h1 = enemies[1].maxHealth, h2 = enemies[2].maxHealth;
        bool grow = std::fabs(h1 / h0 - 1.25f) < 0.01f && std::fabs(h2 / h1 - 1.25f) < 0.01f && enemies[1].speed > enemies[0].speed;
        resetAll(); enemies.clear(); wave = 5; spawnBoss();
        report("T14b each boss spawn is 25% stronger (health, speed); tier restarts after a reset", tiers && grow && enemies[0].bossTier == 0,
               "tiers %d hp %d %d %d", tiers, (int)h0, (int)h1, (int)h2);

        // boss death in zombie mode drops exactly one 2x damage power-up with a 60 s life
        resetAll();
        wave = 5;
        player.pos = Vec3(0, 0, 0);
        enemies.clear();
        spawnBoss();
        powerupDrops.clear();
        enemies[0].passive = true;
        damageEnemy(enemies[0], 1e9f, false, enemies[0].pos);
        int drops = 0;
        float life = 0.0f;
        for (auto& d : powerupDrops) if (d.type == PU_DOUBLE_DAMAGE) { drops++; life = d.life; }
        report("T15 zombie boss death drops one 2x damage power-up lasting 60 s", drops == 1 && std::fabs(life - 60.0f) < 0.01f,
               "drops %d life %d", drops, (int)life);
    }

    // ------------------------------------------------------------------ T16/T17: 2x damage power-up and damage multipliers
    {
        resetAll();
        bool inactive = !powerupActive(PU_DOUBLE_DAMAGE) && powerupDamageMul() == 1.0f;
        activatePowerupImpl(PU_DOUBLE_DAMAGE);
        float t1 = 0.0f;
        for (auto& a : activePowerups) if (a.type == PU_DOUBLE_DAMAGE) t1 = a.t;
        tickWorld(120);                                 // 2 s, then pick up another: refresh, not stack
        activatePowerupImpl(PU_DOUBLE_DAMAGE);
        int count = 0;
        float t2 = 0.0f;
        for (auto& a : activePowerups) if (a.type == PU_DOUBLE_DAMAGE) { count++; t2 = a.t; }
        report("T16 2x damage lasts 60 s and a second pickup refreshes instead of stacking",
               inactive && powerupActive(PU_DOUBLE_DAMAGE) && std::fabs(t1 - 60.0f) < 0.1f && count == 1 && std::fabs(t2 - 60.0f) < 0.1f,
               "t1 %d count %d t2 %d", (int)t1, count, (int)t2);

        // hand grenade: damage doubled, self damage fixed at 58
        grenades = 3;
        throwTimer = 0.0f;
        grenadesList.clear();
        throwGrenade();
        bool g2 = !grenadesList.empty() && std::fabs(grenadesList.back().dmg - 330.0f) < 0.01f && std::fabs(grenadesList.back().selfDmg - 58.0f) < 0.01f;
        activePowerups.clear();
        grenades = 3;
        throwTimer = 0.0f;
        grenadesList.clear();
        throwGrenade();
        bool g1 = !grenadesList.empty() && std::fabs(grenadesList.back().dmg - 165.0f) < 0.01f && std::fabs(grenadesList.back().selfDmg - 58.0f) < 0.01f;
        report("T16 hand grenade deals 165 normally and 330 with 2x damage, self damage stays 58", g1 && g2, "g1 %d g2 %d", g1, g2);

        // melee
        auto meleeDmg = [&]() {
            resetAll();
            player.yaw = 0.0f; player.pitch = 0.0f;
            Enemy t = makeZombie(ZK_SHAMBLER, Vec3(0, 0, -1.6f));
            t.passive = true;
            t.health = t.maxHealth = 5000.0f;
            enemies.clear();
            enemies.push_back(t);
            curWeapon = W_M4;
            meleeTimer = 0.0f;
            melee();
            updateWeapons(MELEE_TIME * .52f);
            return 5000.0f - enemies[0].health;
        };
        float m1 = meleeDmg();
        activatePowerupImpl(PU_DOUBLE_DAMAGE);
        meleeTimer = 0.0f;
        enemies[0].health = 5000.0f;
        melee();
        updateWeapons(MELEE_TIME * .52f);
        float m2 = 5000.0f - enemies[0].health;
        report("T16 melee damage doubles with the power-up", m1 > 1.0f && std::fabs(m2 - 2.0f * m1) < 1.0f, "m1 %d m2 %d", (int)m1, (int)m2);

        // random zombie drops never roll the 2x damage power-up
        resetAll();
        Enemy dz = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 10.0f));
        bool never4 = true;
        int drops = 0;
        for (int i = 0; i < 20000; i++) {
            powerupDrops.clear();
            enemyKilledHook(dz, false);
            for (auto& d : powerupDrops) { drops++; if (d.type == PU_DOUBLE_DAMAGE) never4 = false; }
        }
        report("T16 random zombie drops never produce 2x damage", never4 && drops > 100, "drops %d never4 %d", drops, never4);

        // multiplier math: 27 base
        resetAll();
        float base = 27.0f;
        float m_none = base * gunDamageMul();
        gunUpgradeTier = 1; gunsUpgraded = true;
        float m_up = base * gunDamageMul();
        gunUpgradeTier = 2;
        float m_up2 = base * gunDamageMul();
        gunUpgradeTier = 0; gunsUpgraded = false;
        activatePowerupImpl(PU_DOUBLE_DAMAGE);
        float m_pu = base * gunDamageMul();
        gunUpgradeTier = 1; gunsUpgraded = true;
        float m_both = base * gunDamageMul();
        gameMode = MODE_SURVIVAL;
        activePowerups.clear();
        float m_surv = base * gunDamageMul();           // survival uses the same score milestones
        report("T17 multiplier: 27 -> 27 / 28.35 (t1) / 29.7 (t2) / 54 (2x) / 56.7 (t1+2x) / 28.35 (survival)",
               std::fabs(m_none - 27.0f) < 0.01f && std::fabs(m_up - 28.35f) < 0.01f && std::fabs(m_up2 - 29.7f) < 0.01f &&
               std::fabs(m_pu - 54.0f) < 0.01f && std::fabs(m_both - 56.7f) < 0.01f && std::fabs(m_surv - 28.35f) < 0.01f,
               "%d %d %d %d (x10)", (int)(m_none * 10), (int)(m_up * 10), (int)(m_pu * 10), (int)(m_both * 10));
    }

    // ------------------------------------------------------------------ T18: gun upgrade every 5000 score
    {
        resetAll();
        const int t1 = zbal::tierScore(1, 1.0f), t2 = zbal::tierScore(2, 1.0f), t3 = zbal::tierScore(3, 1.0f), t4 = zbal::tierScore(4, 1.0f);   // 4000 * n^1.35
        score = t1 - 1;
        updateSpecials(DT);
        bool at4999 = gunUpgradeTier == 0 && !gunsUpgraded;
        score = t1;
        updateSpecials(DT);
        bool at5000 = gunUpgradeTier == 1 && gunsUpgraded && std::fabs(gunDamageMul() - 1.05f) < 0.001f;
        size_t feeds0 = feeds.size();
        updateSpecials(DT);
        bool once = feeds.size() == feeds0 && gunUpgradeTier == 1;   // no second banner / feed entry for the same tier
        score = t2 - 1; updateSpecials(DT);
        bool before10 = gunUpgradeTier == 1;
        score = t2; updateSpecials(DT);
        bool at10000 = gunUpgradeTier == 2 && std::fabs(gunDamageMul() - 1.10f) < 0.001f;
        score = t3; updateSpecials(DT);
        bool at15000 = gunUpgradeTier == 3 && std::fabs(gunDamageMul() - 1.15f) < 0.001f;
        score = t4; updateSpecials(DT);
        bool at20000 = gunUpgradeTier == 4 && std::fabs(gunDamageMul() - 1.20f) < 0.001f;
        score = zbal::tierScore(6, 1.0f); updateSpecials(DT);               // several thresholds at once: every one of them counts
        bool jumped = gunUpgradeTier == 6;
        score = 100000000; updateSpecials(DT);                              // the cap: +100 % of base, never more
        bool capped = gunUpgradeTier == GUN_TIER_CAP && std::fabs(gunDamageMul() - 2.0f) < 0.001f;
        resetGame();
        {   // dying keeps the earned tier and banks the score; a fresh run clears both
            resetAll(); gameMode = MODE_ZOMBIE; score = t1; updateSpecials(DT);
            gunScoreCarry += score; keepGunTier = true; resetGame();
            bool kept = gunUpgradeTier == 1 && gunsUpgraded && score == 0 && std::fabs(gunDamageMul() - 1.05f) < 0.001f;
            score = t2 - t1 - 1; updateSpecials(DT); bool notYet = gunUpgradeTier == 1;      // run total one short of tier 2
            score = t2 - t1; updateSpecials(DT); bool next = gunUpgradeTier == 2;            // run total exactly tier 2
            resetGame();
            report("gun tier survives death (score banked), clears on a new run", kept && notYet && next && gunUpgradeTier == 0 && gunScoreCarry == 0);
        }
        {   // spawn immunity: respawn grants 5 s during which damagePlayer does nothing; 3 s death wait in every mode
            resetAll(); player.health = 100; spawnShield = 0; respawnPlayer();
            damagePlayer(50.0f, Vec3(0, 0, 5)); bool blocked = player.health == 100.0f && spawnShield > 4.9f;
            spawnShield = 0.0f; damagePlayer(50.0f, Vec3(0, 0, 5)); bool hurt = player.health == 50.0f;
            report("5 s spawn immunity blocks damage; 3 s respawn wait", blocked && hurt && RESPAWN_WAIT == 3.0f && !(reviveEnabled = false));
        }
        bool cleared = !gunsUpgraded && gunUpgradeTier == 0 && std::fabs(gunDamageMul() - 1.0f) < 0.001f;
        resetAll();
        gameMode = MODE_SURVIVAL;
        score = t1;
        updateSpecials(DT);
        bool survivalYes = gunUpgradeTier == 1 && std::fabs(gunDamageMul() - 1.05f) < 0.001f;
        report("T18 score tiers at 4000 * n^1.35, +5 % of base each (additive), capped at 20, once per tier",
               at4999 && at5000 && once && before10 && at10000 && at15000 && at20000 && jumped && capped,
               "4999 %d 5000 %d 10k %d 20k %d", at4999, at5000, at10000, at20000);
        report("T18 upgrade resets to tier 0 on a new run and also applies in survival", cleared && survivalYes, "cleared %d surv %d", cleared, survivalYes);
    }

    // ------------------------------------------------------------------ T18b: balance table - body shots to kill (STK) per wave and difficulty
    {
        static const float hpD[4] = {0.80f, 1.00f, 1.30f, 1.45f}, gunD[4] = {1.10f, 1.00f, 0.95f, 0.90f};
        static const float lo[4] = {2, 2, 3, 3}, hi[4] = {9, 11, 13, 15};
        static const int waves[] = {1, 5, 10, 15, 20, 30, 40, 50, 75, 100};
        bool inBand = true, monoHp = true, smooth = true;
        int badD = 0, badW = 0;
        float badV = 0.0f;
        for (int d = 0; d < 4; d++) {
            std::string row;
            for (int w : waves) {
                const int tier = std::min(GUN_TIER_CAP, w * 2 / 3), lvl = std::min(5, w / 4);    // what a normal run has by wave w
                const float hp=200.f*zbal::enemyHpScale(w)*hpD[d];
                const float dmg=zbal::capBodyShot(WEAPONS[W_M4].damage*zbal::tierDamageMul(tier)*zbal::gunWaveScale(w)*gunD[d]*upgEffect(lvl,0).damage,hp,false,false,false,true);
                const float stk=std::ceil(hp/dmg);
                if (stk < lo[d] || stk > hi[d]) { inBand = false; badD = d; badW = w; badV = stk; }
                char c[24]; snprintf(c, sizeof c, " w%d:%.1f", w, stk); row += c;
            }
            fprintf(stderr, "[zombietest] STK diff %d%s\n", d, row.c_str());
        }
        for (int w = 1; w < 200; w++) {
            if (zbal::enemyHpScale(w + 1) < zbal::enemyHpScale(w)) monoHp = false;
            if(zbal::enemyHpScale(w+1)/zbal::enemyHpScale(w)>1.151f||zbal::gunWaveScale(w+1)/zbal::gunWaveScale(w)>1.151f||zbal::gunWaveScale(w+1)<zbal::gunWaveScale(w))smooth=false;
        }
        report("T18b M4 body shots to kill stay in the band for every difficulty, waves 1-100", inBand, "diff %d wave %d stk x10 %d", badD, badW, (int)(badV * 10.0f));
        report("T18b health and damage track smoothly every wave without calibration cliffs",monoHp&&smooth);

        // zbal::capBodyShot: the guard the real bullet-hit path applies (game_update.cpp); nukes, explosions and debug kills never call it
        bool never = true; bool headUnaffected = true; bool heavyUnaffected = true; bool bossUnaffected = true; bool nonWaveUnaffected = true;
        for (float maxHp : {100.0f, 5000.0f, 1.0e6f}) {
            const float huge = 1.0e9f;
            if (zbal::capBodyShot(huge, maxHp, false, false, false, true) >= maxHp) never = false;
            if (zbal::capBodyShot(huge, maxHp, true, false, false, true) != huge) headUnaffected = false;       // headshots: unguarded
            if (zbal::capBodyShot(huge, maxHp, false, true, false, true) != huge) heavyUnaffected = false;      // M24/launcher/.50: unguarded
            if (zbal::capBodyShot(huge, maxHp, false, false, true, true) != huge) bossUnaffected = false;       // boss: unguarded
            if (zbal::capBodyShot(huge, maxHp, false, false, false, false) != huge) nonWaveUnaffected = false;  // pvp/deathmatch: unguarded
        }
        report("T18b no stacked body shot one-shots a full-health enemy, headshots/heavy guns/boss/non-wave-modes stay unguarded",
               never && headUnaffected && heavyUnaffected && bossUnaffected && nonWaveUnaffected);

        // boss stays a bit harder than trash at every wave the boss round can occur, and gets harder still with every later boss this run
        resetAll(); wave = 5; difficultyHealth = 1.0f; enemies.clear();
        spawnBoss(); spawnBoss(); spawnBoss();
        bool haveBosses = enemies.size() >= 3;
        float ratioLo = 1.0e9f, ratioHi = 0.0f;
        bool ratioGrows = true;
        float prevRatio = 0.0f;
        for (int w = 5; w <= 100; w += 5) {
            const float trashHp = 200.0f * zbal::enemyHpScale(w);
            for (int tier = 0; tier <= 3; tier++) {
                const float bossHp = zbal::BOSS_BASE_HP * zbal::enemyHpScale(w) * std::pow(zbal::BOSS_TIER_MUL, (float)tier);
                const float ratio = bossHp / trashHp;
                ratioLo = std::min(ratioLo, ratio); ratioHi = std::max(ratioHi, ratio);
                if (tier == 0) { if (w > 5 && ratio < prevRatio - 0.01f) ratioGrows = false; prevRatio = ratio; }
            }
        }
        report("T13c boss spawns and scales (sanity before the ratio check)", haveBosses);
        report("T13c boss stays at least 12x a trash zombie's health at every boss wave, every tier, and the first-boss ratio never drops with wave",
               ratioLo >= 11.99f && ratioGrows, "ratio lo x10 %d hi x10 %d grows %d", (int)(ratioLo * 10.0f), (int)(ratioHi * 10.0f), (int)ratioGrows);
    }

    // ------------------------------------------------------------------ T19: swept launcher hit
    {
        auto launch = [&](float scale) {
            resetAll();
            colliders.clear(); ramps.clear();
            buildCollisionGrid(); buildNavGrid();
            Enemy t = makeZombie(ZK_SHAMBLER, Vec3(0, 0, -10.3f));
            t.passive = true;
            t.scale = scale;
            t.health = t.maxHealth = 5000.0f;
            enemies.clear();
            enemies.push_back(t);
            grenadesList.clear();
            Grenade g;
            g.pos = Vec3(0, 1.0f, 0);
            g.vel = Vec3(0, 0, -58.0f);
            g.impact = true;
            g.fuse = 4.0f;
            g.radius = 7.2f;
            g.dmg = 210.0f;
            g.selfDmg = 0.0f;
            grenadesList.push_back(g);
            for (int i = 0; i < 10 && !grenadesList.empty(); i++) updateGrenades(0.05f);
            return enemies[0].health < 5000.0f && grenadesList.empty();
        };
        bool a = launch(1.0f), b = launch(1.6f);
        report("T19 a 58 m/s launcher round at 20 fps detonates on a zombie in its path (scale 1.0 and 1.6)", a && b, "a %d b %d", a, b);
    }

    // ------------------------------------------------------------------ T20: hand grenade rests on a raised surface
    {
        resetAll();
        colliders.clear(); ramps.clear();
        AABB box;
        box.mn = Vec3(5.0f, 0.0f, 5.0f);
        box.mx = Vec3(8.0f, 1.0f, 8.0f);
        colliders.push_back(box);
        buildCollisionGrid();
        grenadesList.clear();
        Grenade g;
        g.pos = Vec3(6.5f, 1.5f, 6.5f);
        g.vel = Vec3(0, 0, 0);
        g.fuse = 20.0f;
        grenadesList.push_back(g);
        for (int i = 0; i < 120; i++) updateGrenades(DT);
        float y = grenadesList.empty() ? -1.0f : grenadesList[0].pos.y;
        report("T20 hand grenade rests on top of a 1 m crate, not at y = 0.12", y > 1.0f && y < 1.3f, "y %d (x100)", (int)(y * 100));
    }

    // ------------------------------------------------------------------ T21: crowd cost and corpse cap
    {
        resetAll();
        colliders.clear(); ramps.clear();
        buildCollisionGrid(); buildNavGrid();
        enemies.clear();
        for (int i = 0; i < 80; i++) {
            Enemy z = makeZombie(i % 3 == 0 ? ZK_CRAWLER : ZK_SHAMBLER, Vec3(-10.0f + (i % 10) * 0.8f, 0, -10.0f - (i / 10) * 0.8f));
            z.passive = true;
            enemies.push_back(z);
        }
        LARGE_INTEGER f, t0, t1;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t0);
        for (int i = 0; i < 200; i++) { gameTime += DT; updateEnemies(DT); }
        QueryPerformanceCounter(&t1);
        double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart / 200.0;
        resetAll();
        enemies.clear();
        for (int i = 0; i < 100; i++) {
            Enemy z = makeZombie(ZK_SHAMBLER, Vec3(20.0f, 0, 20.0f + i));
            z.alive = false;
            z.deathTime = (float)(i % 39);
            enemies.push_back(z);
        }
        updateEnemies(DT);
        int dead = 0;
        for (auto& e : enemies) dead += e.alive ? 0 : 1;
        report("T21 80 zombies cost under 4 ms per updateEnemies and corpses are capped at 40", ms < 4.0 && dead <= 40,
               "ms*100 %d dead %d", (int)(ms * 100), dead);
    }

    // ------------------------------------------------------------------ T23: overlapping acid pools share one tick
    {
        auto acidDmg = [&](int pools) {
            resetAll();
            acidPools.clear();
            for (int i = 0; i < pools; i++) { AcidPool a; a.pos = Vec3(0, 0, 0); a.radius = 3.0f; a.life = 10.0f; acidPools.push_back(a); }
            player.pos = Vec3(0, 0, 0);
            player.health = 100.0f;
            for (int i = 0; i < 120; i++) updateSpecials(DT);        // 2 s
            return 100.0f - player.health;
        };
        float one = acidDmg(1), two = acidDmg(2);
        report("T23 two overlapping acid pools deal the same damage as one (3.6 per 0.5 s)", one > 3.0f && std::fabs(one - two) < 0.01f,
               "one %d two %d (x10)", (int)(one * 10), (int)(two * 10));
    }

    // ------------------------------------------------------------------ T24: soak
    {
        resetAll();
        colliders.clear(); ramps.clear();
        buildCollisionGrid(); buildNavGrid();
        wave = 11;
        startWave();                                    // wave 12
        enemies.clear();
        bool ok = true;
        const float SDT = 1.0f / 30.0f;
        for (int i = 0; i < 3600 && ok; i++) {          // 120 simulated seconds
            player.health = 100.0f;
            if (i % 5 == 0 && !enemies.empty()) {
                Enemy& e = enemies[(size_t)(rnd01() * (float)enemies.size()) % enemies.size()];
                if (e.alive) damageEnemy(e, rndRange(5.0f, 400.0f), false, e.pos + Vec3(0, 1.0f, 0));
            }
            tickWorld(1, SDT);
            for (auto& e : enemies) {
                if (!(std::isfinite(e.pos.x) && std::isfinite(e.pos.y) && std::isfinite(e.pos.z)) || std::fabs(e.pos.x) > 500.0f || std::fabs(e.pos.z) > 500.0f) ok = false;
            }
        }
        report("T24 120 s soak at wave 12: no NaN, nobody outside the map", ok, "ok %d alive %d", ok, aliveEnemies());
    }

    // ------------------------------------------------------------------ T26/T27: melee never reaches through a floor
    {
        resetAll(); gameMode = MODE_ZOMBIE;
        colliders.clear(); ramps.clear();
        colliders.push_back(AABB{Vec3(-6, 3.8f, -6), Vec3(6, 4.0f, 6)});    // 4 m roof slab
        buildCollisionGrid();
        player.pos = Vec3(0, 4.0f, 0);
        player.health = 100.0f;
        enemies.clear();
        enemies.push_back(makeZombie(ZK_SHAMBLER, Vec3(0, 0, -1.2f)));      // right under the slab
        enemies[0].attackT = 0.0f;
        for (int i = 0; i < 60 * 8; i++) { gameTime += DT; zombieThink(enemies[0], DT); }
        report("T26 a zombie at the foot of the building cannot melee a player on the roof", player.health >= 99.9f, "hp %d", (int)player.health);

        enemies[0].pos = Vec3(1.0f, 4.0f, 0);                              // now both on the roof
        enemies[0].attackT = 0.0f;
        player.health = 100.0f;
        for (int i = 0; i < 60 * 3; i++) { gameTime += DT; zombieThink(enemies[0], DT); }
        report("T27 the same zombie on the roof still hits (reach is not broken)", player.health < 99.0f, "hp %d", (int)player.health);

        colliders.clear(); ramps.clear(); buildCollisionGrid();            // low crate test
        player.pos = Vec3(0, 1.2f, 0);
        player.health = 100.0f;
        enemies[0].pos = Vec3(1.2f, 0, 0);
        enemies[0].attackT = 0.0f;
        for (int i = 0; i < 60 * 3; i++) { gameTime += DT; zombieThink(enemies[0], DT); }
        report("T28 a 1.2 m elevation difference is still inside melee reach", player.health < 99.0f, "hp %d", (int)player.health);
        colliders.clear(); ramps.clear(); buildCollisionGrid();
    }

    // ------------------------------------------------------------------ T29: LAN packet codecs + protocol version
    {
        std::vector<NetPU> qi, qo;
        NetPU a; a.type = PU_INSTA_KILL; a.t = 150; a.max = 150; qi.push_back(a);
        NetPU b; b.type = PU_DOUBLE_DAMAGE; b.t = 599; b.max = 600; qi.push_back(b);
        bool q1 = netDecodeQ(netEncodeQ(qi).c_str(), qo) && qo.size() == 2 && qo[1].type == PU_DOUBLE_DAMAGE && qo[1].t == 599 && qo[0].max == 150;
        bool q0 = netDecodeQ(netEncodeQ(std::vector<NetPU>()).c_str(), qo) && qo.empty();            // an empty list is a valid "clear"
        bool qbad = !netDecodeQ("Q 2 1 2 3", qo) && !netDecodeQ("Q 99", qo);
        NetDrop di; di.id = 7; di.type = PU_NUKE; di.x = 1.5f; di.y = 0.9f; di.z = -4.25f; di.life = NET_DROP_PICKED; di.picker = 3;
        NetDrop dout;
        bool d1 = netDecodeD(netEncodeD(di).c_str(), dout) && dout.id == 7 && dout.type == PU_NUKE && std::fabs(dout.z + 4.25f) < 0.01f && dout.life == NET_DROP_PICKED && dout.picker == 3;
        bool dbad = !netDecodeD("D 0 1 0 0 0 5 0", dout) && !netDecodeD("D 3", dout);
        int gid = 0;
        bool g1 = netDecodeG(netEncodeG(42).c_str(), gid) && gid == 42 && !netDecodeG("G 0", gid) && !netDecodeG("G x", gid);
        std::vector<NetProj> pi, po;
        NetProj p1; p1.id = 9; p1.kind = 1; p1.x = 3; p1.y = 1.5f; p1.z = -8; p1.vx = 1; p1.vy = -0.5f; p1.vz = 20; pi.push_back(p1);
        bool e1 = netDecodeE(netEncodeE(pi).c_str(), po) && po.size() == 1 && po[0].id == 9 && po[0].kind == 1 && std::fabs(po[0].vz - 20.0f) < 0.05f;
        bool e0 = netDecodeE(netEncodeE(std::vector<NetProj>()).c_str(), po) && po.empty();
        char hello[64];
        snprintf(hello, sizeof(hello), "HELLO PLAYER %d", NET_PROTO);
        bool hv = netHelloVersionOk(hello) && !netHelloVersionOk("HELLO PLAYER") && !netHelloVersionOk("HELLO PLAYER 1") && NET_PROTO >= 3;
        report("T29 Q/D/G packets round-trip and bad input is rejected", q1 && q0 && qbad && d1 && dbad && g1,
               "q %d%d%d d %d", q1 && q0, qbad, d1, dbad);
        report("T29 E (projectile) packet round-trips; an old unversioned HELLO is refused", e1 && e0 && hv, "e %d%d hello %d", e1, e0, hv);
    }

    // ------------------------------------------------------------------ T30: host-authoritative pickup (net-free path): range, one-shot, ids, cap
    {
        resetAll();
        powerupDrops.clear(); activePowerups.clear();
        spawnPowerup(Vec3(10, 0, 0), PU_INSTA_KILL);
        int id1 = powerupDrops.back().id;
        bool farOk = !puHostPickup(id1, Vec3(10, 0.9f, 3.0f), -1);                         // 3 m away: refused
        bool noEffect = !powerupActive(PU_INSTA_KILL) && powerupDrops.size() == 1 && powerupDrops[0].life > 0.0f;
        bool nearOk = puHostPickup(id1, Vec3(10, 0.9f, 1.5f), -1);
        bool active = powerupActive(PU_INSTA_KILL) && nearOk;
        bool twice = !puHostPickup(id1, Vec3(10, 0.9f, 0.5f), -1);                       // a taken drop cannot be taken again
        float t = 0; for (auto& a : activePowerups) if (a.type == PU_INSTA_KILL) t = a.t;
        report("T30 pickup is validated by distance (<= 2.2 m), applied once, timer = 15 s", farOk && noEffect && nearOk && active && twice && std::fabs(t - 15.0f) < 0.1f,
               "farOk %d nearOk %d active %d twice %d", farOk, nearOk, active, twice);
        std::vector<NetPU> lst = puBuildList();
        report("T30 host list carries the team timer (deciseconds)", lst.size() == 1 && lst[0].type == PU_INSTA_KILL && lst[0].t == 150 && lst[0].max == 150, "n %d t %d", (int)lst.size(), lst.empty() ? 0 : lst[0].t);
        powerupDrops.clear();
        for (int i = 0; i < 12; i++) spawnPowerup(Vec3((float)i, 0, 0), i % 4);
        bool uniq = true;
        for (size_t i = 0; i < powerupDrops.size(); i++) for (size_t j = i + 1; j < powerupDrops.size(); j++) if (powerupDrops[i].id == powerupDrops[j].id) uniq = false;
        bool ids = true;
        for (auto& d : powerupDrops) if (d.id < 1 || d.id > 255) ids = false;
        report("T30 at most 8 drops with unique ids 1..255", powerupDrops.size() == 8 && uniq && ids, "n %d uniq %d ids %d", (int)powerupDrops.size(), uniq, ids);
        powerupDrops.clear(); activePowerups.clear();
    }

    // ------------------------------------------------------------------ T31: client mirror: timers from the host list, nuke never kills on a client, max ammo is local
    {
        resetAll();
        activePowerups.clear();
        std::vector<NetPU> l; NetPU u; u.type = PU_DOUBLE_POINTS; u.t = 123; u.max = 200; l.push_back(u);
        puApplyList(l);
        bool adopted = powerupActive(PU_DOUBLE_POINTS) && activePowerups.size() == 1 && std::fabs(activePowerups[0].t - 12.3f) < 0.01f && std::fabs(activePowerups[0].maxT - 20.0f) < 0.01f;
        puApplyList(std::vector<NetPU>());
        bool cleared = activePowerups.empty();                                          // a new run: the host replicates an empty list
        activatePowerupImpl(PU_INSTA_KILL, 2, true);                                    // mirror of a host pickup: no local timer
        bool noTimer = !powerupActive(PU_INSTA_KILL);
        enemies.clear();
        for (int i = 0; i < 3; i++) { Enemy z = makeZombie(ZK_SHAMBLER, Vec3((float)i, 0, 12)); z.passive = true; enemies.push_back(z); }
        activatePowerupImpl(PU_NUKE, 2, true);
        int alive = 0; for (auto& e : enemies) if (e.alive) alive++;
        bool noKill = alive == 3;
        weapons[W_M4].reserve = 0;
        activatePowerupImpl(PU_MAX_AMMO, 2, true);
        bool ammo = weapons[W_M4].reserve == WEAPONS[W_M4].maxReserve;
        activatePowerupImpl(PU_NUKE);                                                   // host / offline: really kills, once
        alive = 0; for (auto& e : enemies) if (e.alive) alive++;
        report("T31 client mirror adopts the host timer list, a mirrored pickup adds no timer and the nuke only kills on the host",
               adopted && cleared && noTimer && noKill && ammo && alive == 0, "adopt %d clr %d notimer %d nokill %d", adopted, cleared, noTimer, noKill);
        report("T31 mirrored max ammo refills locally", ammo, "ammo %d", ammo);
    }

    // ------------------------------------------------------------------ T32: acid glob / rocket mirror on a LAN client
    {
        resetAll();
        eProjs.clear(); acidPools.clear();
        net.repProjs.clear();
        NetProj q; q.id = 11; q.kind = 0; q.x = 0; q.y = 3; q.z = -6; q.vx = 0; q.vy = 2; q.vz = 10;
        net.repProjs.push_back(q);
        projNetApply();
        bool spawned = eProjs.size() == 1 && eProjs[0].id == 11 && eProjs[0].kind == 0 && eProjs[0].life > 0.0f;
        net.repProjs[0].z = -5; net.repProjs[0].y = 3.2f;
        projNetApply();
        bool updated = eProjs.size() == 1 && std::fabs(eProjs[0].pos.z + 5.0f) < 0.01f;
        net.repProjs.clear();                                                           // landed on the host
        projNetApply();
        bool impact = acidPools.size() == 1 && !eProjs.empty() && eProjs[0].life <= 0.0f;
        bool noDmg = player.health >= 99.9f;
        report("T32 projectile snapshot spawns / updates a visual glob and the landing leaves an acid pool (no direct damage)",
               spawned && updated && impact && noDmg, "spawn %d upd %d impact %d dmg %d", spawned, updated, impact, noDmg);
        net.repProjs.clear(); eProjs.clear(); acidPools.clear();
    }

    // ------------------------------------------------------------------ T33: spitter dy limit
    {
        auto spits = [&](float playerY) {
            resetAll();
            colliders.clear(); ramps.clear(); buildCollisionGrid();
            player.pos = Vec3(0, playerY, 0);
            enemies.clear();
            enemies.push_back(makeZombie(ZK_SPITTER, Vec3(0, 0, -12)));
            enemies[0].atkCd = 0.0f;
            eProjs.clear();
            bool wind = false;
            for (int i = 0; i < 60 * 5; i++) {
                gameTime += DT;
                enemies[0].pos.x = 0; enemies[0].pos.z = -12; enemies[0].pos.y = 0;     // hold the spitter in place (the test is about the decision)
                zombieThink(enemies[0], DT);
                if (enemies[0].atkT > 0.0f || !eProjs.empty()) wind = true;
            }
            return wind;
        };
        bool low = spits(3.0f), roof = spits(12.0f);
        report("T33 a spitter spits at a target 3 m above but not at one 12 m above", low && !roof, "low %d roof %d", low, roof);
    }

    // ------------------------------------------------------------------ T34: tank charge stops when the target changes floor
    {
        auto tankState = [&](float y0, float y1, bool& charged) {
            resetAll();
            colliders.clear(); ramps.clear(); buildCollisionGrid();
            player.pos = Vec3(0, y0, 0);
            enemies.clear();
            enemies.push_back(makeZombie(ZK_TANK, Vec3(0, 0, -14)));
            enemies[0].atkCd = 0.0f;
            charged = false;
            int kindAfter = -1;
            for (int i = 0; i < 60 * 6; i++) {
                gameTime += DT;
                zombieThink(enemies[0], DT);
                if (!charged && enemies[0].atkKind == 2) { charged = true; player.pos.y = y1; continue; }   // the target climbs a floor during the charge
                if (charged) { kindAfter = enemies[0].atkKind; break; }
            }
            return kindAfter;
        };
        bool ch1 = false, ch2 = false;
        int after = tankState(0.0f, 4.0f, ch1);
        tankState(4.0f, 4.0f, ch2);                                                      // target already on another floor: never charges
        report("T34 tank charge ends (stun) when the target's floor changes > 1.5 m, and never starts against another floor", ch1 && after == 3 && !ch2, "charged %d after %d never %d", ch1, after, !ch2);
    }

    // ------------------------------------------------------------------ T35: roof edge groan; soldiers cannot shoot up through the slab (plan 0.3 audit)
    {
        resetAll(); gameMode = MODE_ZOMBIE;
        colliders.clear(); ramps.clear();
        colliders.push_back(AABB{Vec3(-6, 3.8f, -6), Vec3(6, 4.0f, 6)});
        buildCollisionGrid();
        player.pos = Vec3(0, 4.0f, 0);
        player.health = 100.0f;
        enemies.clear();
        enemies.push_back(makeZombie(ZK_SHAMBLER, Vec3(0, 0, -1.2f)));
        enemies[0].attackT = 0.0f;
        enemies[0].groanT = 8.0f;
        gameTime += DT; zombieThink(enemies[0], DT);
        bool groan = enemies[0].groanT <= 2.5f && enemies[0].swingT <= 0.0f;
        enemies.clear();
        Enemy sol; sol.pos = Vec3(0, 0, -3); sol.yaw = PI; sol.alive = true; sol.aimPos = player.pos + Vec3(0, 1.4f, 0);
        enemies.push_back(sol);
        player.health = 100.0f;
        for (int i = 0; i < 200; i++) enemyShoot(enemies[0]);
        report("T35 a zombie under a roof groans instead of swinging; a soldier cannot shoot through the slab", groan && player.health >= 99.9f, "groan %d hp %d", groan, (int)player.health);
        colliders.clear(); ramps.clear(); buildCollisionGrid();
    }

    // ------------------------------------------------------------------ T40: every kind spawns after its unlock wave, never before; waves only get harder
    {
        struct Unlock { int kind, wave; };
        static const Unlock U[] = { {ZK_RUNNER, 3}, {ZK_BRUTE, 5}, {ZK_SPITTER, 4}, {ZK_EXPLODER, 6}, {ZK_TANK, 8}, {ZK_HOST, 4}, {ZK_VOLATILE, 5}, {ZK_ANCHOR, 6}, {ZK_TELEPORTER, 7} };
        bool allSeen = true, noneEarly = true; int missing = -1, early = -1;
        for (const Unlock& u : U) {
            resetAll(); gameMode = MODE_ZOMBIE; hostilesEnabled = true;
            bool seenAt = false, seenBefore = false;
            for (int pass = 0; pass < 2; pass++) {
                wave = pass == 0 ? u.wave - 1 : u.wave + 4;
                for (int i = 0; i < 4000; i++) {
                    enemies.clear();
                    spawnZombie();
                    for (auto& e : enemies) if (e.zKind == u.kind) { if (pass == 0) seenBefore = true; else seenAt = true; }
                    if (pass == 1 && seenAt) break;
                }
            }
            if (!seenAt) { allSeen = false; missing = u.kind; }
            if (seenBefore) { noneEarly = false; early = u.kind; }
        }
        report("T40 every zombie kind spawns after its unlock wave and never before", allSeen && noneEarly, "missing kind %d early kind %d", missing, early);

        resetAll(); difficultyHealth = 1.0f; difficultySpeed = 1.0f;
        bool mono = true; int badW = 0;
        float prevHp = 0, prevSp[3] = {0, 0, 0}; int prevCount = 0;
        for (int w = 1; w <= 40; w++) {
            wave = w;
            float hp = zombieHpBase(w);
            wave = w - 1; startWave();                                         // the real spawn count (x1.15 to wave 12, then +3 a wave, cap 100)
            int cnt = ((w % 5 == 0 && hostilesEnabled)||zombieEvent==3) ? prevCount : toSpawn; // special waves trade horde size for a distinct threat
            float sp[3] = { makeZombie(ZK_SHAMBLER, Vec3(0, 0, 10)).speed, makeZombie(ZK_RUNNER, Vec3(0, 0, 10)).speed, makeZombie(ZK_BRUTE, Vec3(0, 0, 10)).speed };
            if (w > 1 && (hp < prevHp || cnt < prevCount || sp[0] < prevSp[0] - 1e-4f || sp[1] < prevSp[1] - 1e-4f || sp[2] < prevSp[2] - 1e-4f)) { mono = false; badW = w; }
            prevHp = hp; prevCount = cnt; for (int k = 0; k < 3; k++) prevSp[k] = sp[k];
        }
        report("T40 waves 1-40: health, ordinary-wave count and speed keep ramping", mono, "first bad wave %d", badW);
    }

    // ------------------------------------------------------------------ T41: spawn placement, alive cap, every kind dies, exploder blast, single kill credit
    {
        // Spawns must land on walkable ground, clear of props, and at least the requested distance from the player.
        resetAll();
        colliders.clear(); ramps.clear();
        enemies.clear(); pendingSpawns.clear();
        AABB prop;
        prop.mn = Vec3(18.0f, 0.0f, 18.0f);
        prop.mx = Vec3(22.0f, 3.0f, 22.0f);
        colliders.push_back(prop);
        buildCollisionGrid(); buildNavGrid();
        player.pos = Vec3(0, 0, 0);
        enemySpawnCount = 0;
        for (int i = 0; i < 8; i++) {
            float a = (float)i * 6.2831853f / 8.0f;
            enemySpawns[enemySpawnCount++] = Vec3(std::cos(a) * 22.0f, 0, std::sin(a) * 22.0f);
        }
        enemySpawns[enemySpawnCount++] = Vec3(4.0f, 0, 4.0f);          // close to the player: must never be picked
        bool farOk = true, walkOk = true, clearOk = true, built = true;
        float nearest = 1.0e9f;
        for (int i = 0; i < 200; i++) {
            enemies.clear();
            spawnZombie();
            if (enemies.empty()) { built = false; break; }
            Vec3 p = enemies[0].pos;
            float d = std::sqrt((p.x - player.pos.x) * (p.x - player.pos.x) + (p.z - player.pos.z) * (p.z - player.pos.z));
            nearest = std::min(nearest, d);
            if (d < 15.5f) farOk = false;
            if (nav.ready() && !nav.walkable(p)) walkOk = false;
            if (circleBlocked(p.x, p.z, p.y, 0.42f, 1.7f, 0.5f)) clearOk = false;
        }
        report("T41 spawns are >= 16 m away, on walkable ground, and clear of props", built && farOk && walkOk && clearOk,
               "built %d far %d walk %d clear %d", built, farOk, walkOk, clearOk);

        // Wave spawner stops adding at the alive cap (min(9 + 2*wave, 40)) and leaves the queue untouched.
        resetAll();
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        enemies.clear(); pendingSpawns.clear();
        wave = 20; toSpawn = 5; spawnTimer = 0.0f; hostilesEnabled = true;
        for (int i = 0; i < ZOMBIE_ALIVE_CAP_MAX; i++) {
            Enemy z = makeZombie(ZK_SHAMBLER, Vec3(-12.0f + (i % 20) * 1.0f, 0, -10.0f - (i / 20) * 1.0f));
            z.alive = true; z.health = z.maxHealth = 100000.0f;
            enemies.push_back(z);
        }
        int capBefore = aliveEnemies(), queueBefore = toSpawn;
        updateWaves(DT);
        report("T41 wave spawner respects ZOMBIE_ALIVE_CAP_MAX", aliveEnemies() == capBefore && toSpawn == queueBefore && aliveEnemies() <= ZOMBIE_ALIVE_CAP_MAX,
               "alive %d->%d queue %d->%d", capBefore, aliveEnemies(), queueBefore, toSpawn);

        // Every kind can die by damage and leaves a finite corpse; nothing is appended while the enemies vector is iterated.
        bool allDie = true, finite = true, noPush = true; int badKind = -1;
        for (int k = 0; k < ZK_COUNT; k++) {
            resetAll();
            colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
            enemies.clear(); pendingSpawns.clear();
            player.pos = Vec3(0, 0, 20.0f);
            Enemy z = makeZombie(k, Vec3(0, 0, 0));
            z.health = z.maxHealth = 100.0f;
            enemies.push_back(z);
            damageEnemy(enemies[0], 1000.0f, true, enemies[0].pos + Vec3(0, 1.2f, 0));
            if (enemies[0].alive) { allDie = false; badKind = k; }
            if (!(std::isfinite(enemies[0].pos.x) && std::isfinite(enemies[0].pos.y) && std::isfinite(enemies[0].pos.z) &&
                  std::isfinite(enemies[0].deathTime) && std::isfinite(enemies[0].deathRoll) && std::isfinite(enemies[0].deathTilt))) { finite = false; badKind = k; }
            if (enemies.size() != 1) noPush = false;
            for (auto& p : pendingSpawns) if (!(std::isfinite(p.pos.x) && std::isfinite(p.pos.y) && std::isfinite(p.pos.z))) finite = false;
        }
        report("T41 all 11 kinds die from damage with finite corpse state and no in-loop pushes", allDie && finite && noPush,
               "die %d finite %d noPush %d bad %d", allDie, finite, noPush, badKind);

        // Exploder death blast: a neighbour 2 m away takes damage at the blast centre falloff, the player is unhurt.
        resetAll();
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        enemies.clear(); pendingSpawns.clear(); grenadesList.clear();
        player.pos = Vec3(0, 0, 30.0f); player.health = 100.0f;
        Enemy ex = makeZombie(ZK_EXPLODER, Vec3(0, 0, 0));
        ex.health = ex.maxHealth = 1.0f;
        Enemy nbr = makeZombie(ZK_SHAMBLER, Vec3(2.0f, 0, 0));
        nbr.health = nbr.maxHealth = 100000.0f;
        nbr.passive = true;
        enemies.push_back(ex); enemies.push_back(nbr);
        damageEnemy(enemies[0], 10.0f, false, enemies[0].pos + Vec3(0, 1.0f, 0));
        float blastDmg = enemies[1].maxHealth - enemies[1].health;
        report("T41 exploder death blast hurts a nearby zombie, not the far player", blastDmg > 1.0f && player.health >= 99.99f,
               "blast dmg %d player %d", (int)blastDmg, (int)player.health);

        // Overkill counts one kill and one score award; a second hit on the corpse is ignored.
        resetAll();
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        enemies.clear(); pendingSpawns.clear();
        player.pos = Vec3(0, 0, 20.0f);
        Enemy o = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 0));
        o.health = o.maxHealth = 50.0f;
        enemies.push_back(o);
        int kills0 = kills, score0 = score;
        damageEnemy(enemies[0], 5000.0f, false, enemies[0].pos + Vec3(0, 1.0f, 0));
        int kills1 = kills, score1 = score;
        damageEnemy(enemies[0], 5000.0f, false, enemies[0].pos + Vec3(0, 1.0f, 0));
        report("T41 overkill credits exactly one kill and one score award",
               kills1 - kills0 == 1 && score1 > score0 && kills == kills1 && score == score1,
               "kills %d score %d", kills - kills0, score - score0);
    }

    // ------------------------------------------------------------------ T42: late-wave hordes: corpses clear within 14 s, a zombie frozen in plain sight is moved
    {
        resetAll(); gameMode = MODE_ZOMBIE; wave = 12;
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        player.pos = Vec3(0, 0, 0);
        enemies.clear();
        for (int i = 0; i < 60; i++) {                       // 60 fresh bodies: the cap keeps 20, the rest go at 14 s
            Enemy z = makeZombie(ZK_SHAMBLER, Vec3(30.0f + (i % 10), 0, 30.0f + (i / 10)));
            z.alive = false; z.deathTime = 0.0f; enemies.push_back(z);
        }
        updateEnemies(DT);
        int capped = 0; for (auto& e : enemies) capped += e.alive ? 0 : 1;
        for (int i = 0; i < 11 * 60; i++) { gameTime += DT; updateEnemies(DT); }
        int left = 0; for (auto& e : enemies) left += e.alive ? 0 : 1;
        report("T42 zombie corpses: capped at 20 in zombie mode and all gone after 10 s", capped <= 20 && left == 0, "capped %d left %d", capped, left);

        resetAll(); gameMode = MODE_ZOMBIE; wave = 12; hostilesEnabled = true;
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        enemySpawnCount = 0;
        for (int i = 0; i < 8; i++) { float a = (float)i * 6.2831853f / 8.0f; enemySpawns[enemySpawnCount++] = Vec3(std::cos(a) * 25.0f, 0, std::sin(a) * 25.0f); }
        player.pos = Vec3(0, 0, 0);
        enemies.clear();
        Enemy z = makeZombie(ZK_SHAMBLER, Vec3(0, 0, -12.0f)); z.stuckRun = 6; enemies.push_back(z);
        Vec3 p0 = enemies[0].pos;
        updateEnemies(DT);
        float moved = std::sqrt((enemies[0].pos.x - p0.x) * (enemies[0].pos.x - p0.x) + (enemies[0].pos.z - p0.z) * (enemies[0].pos.z - p0.z));
        report("T42 a zombie stuck 6x in plain sight (12 m away) is relocated instead of standing still", moved > 3.0f, "moved %d dm", (int)(moved * 10));
    }

    // ------------------------------------------------------------------ T43: the nuke kills armored zombies too (tank body armor used to leave them alive)
    {
        resetAll(); gameMode = MODE_ZOMBIE; wave = 12;
        colliders.clear(); ramps.clear(); buildCollisionGrid(); buildNavGrid();
        player.pos = Vec3(0, 0, 0); enemies.clear(); pendingSpawns.clear();
        enemies.push_back(makeZombie(ZK_TANK, Vec3(0, 0, -8.0f)));
        enemies.push_back(makeZombie(ZK_SHAMBLER, Vec3(3.0f, 0, -8.0f)));
        activatePowerupImpl(PU_NUKE);
        int alive = 0; for (auto& e : enemies) alive += e.alive ? 1 : 0;
        report("T43 nuke kills every zombie including the armored tank", alive == 0, "alive %d", alive);
    }

    {
        resetAll();colliders.clear();buildCollisionGrid();
        auto savedNav=std::move(nav);nav=NavGrid();
        player.pos={0,0,0};enemySpawnCount=1;enemySpawns[0]={20,0,20};enemies.clear();
        Enemy stuck=makeZombie(ZK_SHAMBLER,enemySpawns[0]);stuck.passive=false;stuck.wdPos=stuck.pos;stuck.wdT=7.99f;stuck.stuckRun=3;
        zombieThink(stuck,.02f);
        report("T44 failed watchdog relocation retains a short retry instead of claiming recovery",stuck.wdT>=6.f&&stuck.wdT<8.f);
        stuck.pos=stuck.wdPos+Vec3(3.1f,0,0);stuck.wdT=3.f;const Vec3 milestone=stuck.pos;
        zombieThink(stuck,.02f);
        report("T44 real movement resets the progress timeout immediately instead of waiting for its poll",stuck.wdT<.1f&&length2(stuck.wdPos-milestone)<1e-8f);
        Enemy ranged=makeZombie(ZK_SHAMBLER,{15,0,0});ranged.passive=false;ranged.zVariant=1;ranged.wdPos=ranged.pos;ranged.wdT=7.99f;ranged.screamCd=100;
        zombieThink(ranged,.02f);
        report("T44 screamer intentionally holding its distance is not relocated by the chaser watchdog",ranged.wdT==7.99f&&length(ranged.pos-Vec3(15,0,0))<.1f);
        ranged.pos={28,0,0};ranged.wdPos=ranged.pos;ranged.wdT=7.99f;
        zombieThink(ranged,.02f);
        report("T44 screamer stalled beyond its preferred range still uses chaser recovery",ranged.wdT<.1f&&length(ranged.pos-Vec3(28,0,0))>6.f);
        nav=std::move(savedNav);
    }
    // ------------------------------------------------------------------ T44: horde audit on every real map: a wave-12 horde chases a stationary player; nobody may stand frozen far away
    {
        Enemy a,b;a.netId=41;a.pos={10,0,0};a.seed=.5f;a.alive=true;a.zKind=ZK_SHAMBLER;
        b=a;b.netId=42;b.pos={20,0,0};
        HordeProgressWindow audit;audit.snapshot({a,b});
        Enemy newcomer=a;newcomer.netId=43;
        b.pos.x+=2;
        audit.sample({b,newcomer,a},{});
        report("T44 progress audit tracks stable IDs through spawn, reorder and duplicate cosmetic seeds",audit.stalled.size()==1&&audit.stalled[0].id==41);
        b.pos.x+=2;newcomer.pos.x+=2;
        audit.sample({newcomer,b},{});
        report("T44 progress audit replaces stale failure counts after despawn and cohort changes",audit.stalled.empty()&&audit.alive==2&&audit.farCount==2);
        Enemy ranged=a;ranged.netId=44;ranged.zVariant=1;ranged.pos={15,0,0};
        Enemy outOfRange=ranged;outOfRange.netId=45;outOfRange.pos={30,0,0};
        audit.snapshot({a,ranged,outOfRange});audit.sample({a,ranged,outOfRange},{});
        report("T44 audit distinguishes an intentional screamer band from ordinary and out-of-range stalls",audit.stalled.size()==2&&audit.stalled[0].id==41&&audit.stalled[1].id==45);
    }
    for(int encounterIdBase:{39200,39300,440000})for (int m = 0; m < MAP_COUNT; m++) {
        rnd01Seed(1000u+m); // Scenario seed is independent of preceding combat/balance checks.
        resetAll(); mapIndex = (MapId)m; gameMode = MODE_ZOMBIE; buildLevel(); wave = 12; hostilesEnabled = true; difficultyHealth = 1.0f;
        player.pos = playerSpawn; enemies.clear(); pendingSpawns.clear();
        // Screamer selection hashes netId, independently of rnd01. Isolate
        // both inputs so preceding suites cannot change this encounter.
        const int savedEnemyId=nextEnemyNetId;
        // Cover the ID range in the retained failures as well as a separate
        // cohort; one fixed hash mix must not hide the previous regression.
        nextEnemyNetId=encounterIdBase+(encounterIdBase==440000?m*1000:0);
        logLine("[T44-scenario] map %d seed %u idBase %d",m,1000u+m,nextEnemyNetId);
        for (int i = 0; i < 40; i++) spawnZombie();
        HordeProgressWindow progress;progress.snapshot(enemies);
        const float dt = 1.0f / 30.0f; int frozenNow = 0, aliveNow = 0, farNow = 0;
        for (int step = 0; step < 90 * 30; step++) {
            gameTime += dt; player.health = 100.0f; player.pos = playerSpawn;
            flushPendingSpawns(dt); updateEnemies(dt);
            if (step % 300 == 299) {                                   // every 10 s: who has not moved 1.5 m and is not already at the player?
                progress.sample(enemies,player.pos);frozenNow=int(progress.stalled.size());aliveNow=progress.alive;farNow=progress.farCount;
                if(step==90*30-1)for(const auto& bad:progress.stalled)for(const auto& e:enemies)if(e.netId==bad.id)
                    logLine("[T44-diag] map %d id %d kind %d variant %d dist %.1f moved %.2f stuckRun %d state %d path %d atkKind %d wdT %.2f wdMove %.2f pos (%.1f,%.1f,%.1f)",m,e.netId,e.zKind,e.zVariant,bad.distance,bad.moved,e.stuckRun,int(e.ai),int(e.path.size()),e.atkKind,e.wdT,length(Vec3(e.pos.x-e.wdPos.x,0,e.pos.z-e.wdPos.z)),e.pos.x,e.pos.y,e.pos.z);
            }
        }
        report("T44 map horde audit: no chasing zombie is left standing frozen after 90 s", frozenNow == 0,
               "map %d alive %d far %d frozen %d", m, aliveNow, farNow, frozenNow);
        nextEnemyNetId=savedEnemyId;
    }

    // ------------------------------------------------------------------ T45: a player on a roof is hit at roof height, not at the ground below
    {
        resetAll(); gameMode = MODE_ZOMBIE;
        colliders.clear(); ramps.clear();
        AABB roof; roof.mn = Vec3(-6, 0, -6); roof.mx = Vec3(6, 6.0f, 6); colliders.push_back(roof);
        buildCollisionGrid(); buildNavGrid(); enemies.clear();
        player.pos = Vec3(0, 6.0f, 0); player.eye = 1.66f;
        PlayerHit up = rayPlayer(Vec3(0, 7.2f, 5.0f), Vec3(0, 0, -1), 20.0f);            // level with the roof player's chest
        PlayerHit low = rayPlayer(Vec3(0, 1.2f, 5.0f), Vec3(0, 0, -1), 20.0f);           // level with the ground below: must miss
        float hp0 = player.health;
        Enemy z = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 7.0f)); enemies.push_back(z);
        Enemy z2 = makeZombie(ZK_SHAMBLER, Vec3(0, 0, 6.5f)); z2.pos.x = 0.6f; enemies.push_back(z2);
        for (int i = 0; i < 300; i++) { gameTime += DT; player.pos = Vec3(0, 6.0f, 0); updateEnemies(DT); }
        report("T45 roof player: hit box sits at roof height and zombies on the ground below cannot hurt them", up.hit && !low.hit && player.health >= hp0 - 0.01f,
               "roof hit %d ground-level hit %d hp %d", up.hit, low.hit, (int)player.health);
    }

    // ------------------------------------------------------------------ T46: long high-wave soak: real wave spawner, a player who keeps killing, 5 simulated minutes per map
    for (int m = 0; m < MAP_COUNT; m += 2) {
        rnd01Seed(4600u+m);
        resetAll(); mapIndex = (MapId)m; gameMode = MODE_ZOMBIE; buildLevel(); wave = 25; hostilesEnabled = true; difficultyHealth = 1.0f;
        player.pos = playerSpawn; enemies.clear(); pendingSpawns.clear(); toSpawn = 400; spawnTimer = 0.0f;
        const int savedEnemyId=nextEnemyNetId;nextEnemyNetId=460000+m*1000;
        logLine("[T46-scenario] map %d seed %u idBase %d",m,4600u+m,nextEnemyNetId);
        const float dt = 1.0f / 30.0f; size_t maxTotal = 0; int maxDead = 0, maxAlive = 0, frozen = 0, farN = 0, kills0 = kills;
        HordeProgressWindow progress;progress.snapshot(enemies);double worstMs = 0.0;
        struct TimingSample { double ms; ULONGLONG cycles; int step, alive; bool cyclesValid; };
        std::vector<TimingSample> timings; timings.reserve(300 * 30);
        int overBudget = 0;
        const HANDLE testThread = GetCurrentThread();
        LARGE_INTEGER fq, t0, t1; QueryPerformanceFrequency(&fq);
        for (int step = 0; step < 300 * 30; step++) {
            gameTime += dt; player.health = 100.0f; player.pos = playerSpawn;
            // Thread cycles exclude descheduling. Keep these diagnostic calls
            // outside the original wall-clock interval and retain its assertion.
            ULONGLONG cycles0 = 0, cycles1 = 0;
            const bool cyclesStarted = QueryThreadCycleTime(testThread, &cycles0) != FALSE;
            QueryPerformanceCounter(&t0);
            updateWaves(dt); flushPendingSpawns(dt); updateEnemies(dt);
            QueryPerformanceCounter(&t1);
            const bool cyclesFinished = QueryThreadCycleTime(testThread, &cycles1) != FALSE;
            const double sampleMs = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart;
            worstMs = std::max(worstMs, sampleMs); if (sampleMs >= 25.0) overBudget++;
            // Measure the corpse cap after the cleanup tick, before a new death can chain-explode neighbours.
            int dead = 0, alive = 0; for (auto& e : enemies) (e.alive ? alive : dead)++;
            const bool cyclesValid = cyclesStarted && cyclesFinished && cycles1 >= cycles0;
            timings.push_back({sampleMs, cyclesValid ? cycles1 - cycles0 : 0, step, alive, cyclesValid});
            maxTotal = std::max(maxTotal, enemies.size()); maxDead = std::max(maxDead, dead); maxAlive = std::max(maxAlive, alive);
            if (step % 15 == 14) {                                    // the simulated player kills the nearest living zombie twice a second
                int best = -1; float bd = 1.0e9f;
                for (size_t i = 0; i < enemies.size(); i++) if (enemies[i].alive) { float d = length(enemies[i].pos - player.pos); if (d < bd) { bd = d; best = (int)i; } }
                if (best >= 0 && bd < 25.0f) damageEnemy(enemies[best], 1.0e9f, false, enemies[best].pos + Vec3(0, 1.2f, 0));
            }
            if (step % 300 == 299) {
                progress.sample(enemies,player.pos);frozen=int(progress.stalled.size());farN=progress.farCount;
                for(const auto& bad:progress.stalled)for(const auto& e:enemies)if(e.netId==bad.id)
                    logLine("[T46-diag] t %d map %d id %d kind %d variant %d dist %.1f moved %.2f stuckRun %d wdT %.1f pos (%.1f,%.1f,%.1f)",step/30,m,e.netId,e.zKind,e.zVariant,bad.distance,bad.moved,e.stuckRun,e.wdT,e.pos.x,e.pos.y,e.pos.z);
            }
        }
        // Report after the soak; logging and percentile work never enter the measured update.
        std::sort(timings.begin(), timings.end(), [](const TimingSample& a, const TimingSample& b) { return a.ms < b.ms; });
        std::vector<ULONGLONG> cycleSamples; cycleSamples.reserve(timings.size());
        for (const auto& sample : timings) if (sample.cyclesValid) cycleSamples.push_back(sample.cycles);
        std::sort(cycleSamples.begin(), cycleSamples.end());
        logLine("[T46-timing] map %d samples %u over25 %d p50 %.1f us p99 %.1f us validCycles %u cycleP50 %llu cycleP99 %llu cycleMax %llu",
            m, (unsigned)timings.size(), overBudget, timings[timings.size()/2].ms*1000, timings[timings.size()*99/100].ms*1000,
            (unsigned)cycleSamples.size(), cycleSamples.empty()?0ull:cycleSamples[cycleSamples.size()/2],
            cycleSamples.empty()?0ull:cycleSamples[cycleSamples.size()*99/100], cycleSamples.empty()?0ull:cycleSamples.back());
        for (size_t i = 0; i < std::min(size_t(4), timings.size()); i++) {
            const auto& sample = timings[timings.size()-1-i];
            logLine("[T46-timing] map %d slowRank %u step %d alive %d wall %.1f us cycles %llu valid %d",
                m, (unsigned)i+1, sample.step, sample.alive, sample.ms*1000, sample.cycles, (int)sample.cyclesValid);
        }
        logLine("[T46-stat] map %d kills %d maxTotal %d maxDead %d maxAlive %d far %d frozen %d worst %d us pending %d", m, kills - kills0, (int)maxTotal, maxDead, maxAlive, farN, frozen, (int)(worstMs * 1000), (int)pendingSpawns.size());
        report("T46 5 min wave-25 soak: corpses stay bounded, nothing frozen, update stays cheap",
               maxDead <= 21 && frozen == 0 && worstMs < 25.0 && pendingSpawns.size() < 200,
               "map %d dead %d frozen %d worst %d us", m, maxDead, frozen, (int)(worstMs * 1000));
        nextEnemyNetId=savedEnemyId;
    }

    // ------------------------------------------------------------------ T47-T49: melee gate vs elevated players (block, same level, stairs-adjacent)
    {
        resetAll(); gameMode = MODE_ZOMBIE;
        colliders.clear(); ramps.clear();
        colliders.push_back(AABB{Vec3(-3, 0, -3), Vec3(3, 3.0f, 3)});       // 3 m block
        buildCollisionGrid();
        Vec3 onBlock(0, 3.0f, 0);
        bool below = canMelee(Vec3(0, -1.0f, 0.5f), 1.0f, onBlock, 2.0f);      // 4 m under the player
        bool base  = canMelee(Vec3(3.5f, 0.0f, 0), 1.0f, Vec3(2.9f, 3.0f, 0), 2.0f);   // at the foot of the wall
        report("T47 zombie 4 m below / at the foot of a 3 m block cannot melee a player on it", !below && !base, "below %d base %d", below, base);

        colliders.clear(); buildCollisionGrid();
        bool same = canMelee(Vec3(0, 3.0f, 1.2f), 1.0f, Vec3(0, 3.0f, 0), 2.0f);
        report("T48 zombie on the same level still melees", same, "same %d", same);

        ramps.clear();
        bool stairs = canMelee(Vec3(0, 0.0f, 1.2f), 1.0f, Vec3(0, 0.7f, 0), 2.0f);   // player one stair-flight step up
        report("T49 stairs-adjacent (0.7 m up) melee still works", stairs, "stairs %d", stairs);
    }

    // ------------------------------------------------------------------ T25: DEAGLE table
    report("T25 DEAGLE does 98 body damage at 180 rpm",
           std::fabs(WEAPONS[W_DEAGLE].damage - 98.0f) < 0.01f && std::fabs(WEAPONS[W_DEAGLE].rpm - 180.0f) < 0.01f,
           "dmg %d rpm %d", (int)WEAPONS[W_DEAGLE].damage, (int)WEAPONS[W_DEAGLE].rpm);

    runAiTests(*this, g_pass, g_fail);

    // (these run after the AI suite on purpose: they consume RNG, and a few AI checks are statistical)
    auto flatDist = [](const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); };
    // ------------------------------------------------------------------ T50: zombies reach a player on a block via a ladder (shambler/runner, optional), others gather at the base and spread out
    {
        auto scene = [&](bool withLadder) {
            resetAll();
            wave = 3;
            colliders.clear(); ramps.clear(); trav.clear();
            colliders.push_back(AABB{Vec3(-4, 0, -4), Vec3(4, 3.0f, 4)});          // 8 m square, 3 m high, no stairs
            if (withLadder) trav.addLadder(Vec3(4.0f, 0, 0), 3.0f, 1, 0.9f, 0.3f);   // east face, climber faces -X
            buildCollisionGrid(); buildNavGrid();
            player.pos = Vec3(0, 3.0f, 0); player.health = 100.0f;
            enemies.clear();
        };
        auto mk = [&](int kind, Vec3 p, float seed) { Enemy z = makeZombie(kind, p); z.passive = false; z.seed = seed; z.attackT = 0.0f; z.wdT = 0.0f; enemies.push_back(z); };
        auto run = [&](float secs) { for (int i = 0; i < (int)(secs * 60); i++) { gameTime += DT; player.health = std::max(player.health, 1.0f); for (auto& e : enemies) zombieThink(e, DT); } };

        scene(true);
        mk(ZK_SHAMBLER, Vec3(10, 0, 0), 1.0f);        // 977 % 3 != 0: ladder user
        mk(ZK_SHAMBLER, Vec3(10, 0, 3), 3.0f);        // 2931 % 3 == 0: never uses ladders
        mk(ZK_BRUTE, Vec3(10, 0, -3), 1.0f);
        mk(ZK_TANK, Vec3(11, 0, 6), 1.0f);
        float maxY[4] = {0, 0, 0, 0};
        for (int i = 0; i < 25 * 60; i++) { run(1.0f / 60.0f); for (int k = 0; k < 4; k++) maxY[k] = std::max(maxY[k], enemies[k].pos.y); }
        float hp = player.health;
        report("T50 ladder: the shambler climbs onto the 3 m block and attacks the player there", maxY[0] > 2.8f && enemies[0].pos.y > 2.8f && hp < 100.0f, "maxY %d y %d hp %d", (int)(maxY[0] * 10), (int)(enemies[0].pos.y * 10), (int)hp);
        report("T50 ladders are optional per zombie, and brutes / tanks never climb them", maxY[1] < 0.6f && maxY[2] < 0.6f && maxY[3] < 0.6f, "%d %d %d", (int)(maxY[1] * 10), (int)(maxY[2] * 10), (int)(maxY[3] * 10));

        scene(false);
        for (int k = 0; k < 6; k++) mk(ZK_SHAMBLER, Vec3(10.0f + k, 0, -5.0f + 2 * k), 1.0f + k);
        mk(ZK_SPITTER, Vec3(14, 0, 8), 1.0f);
        run(40.0f);
        float minD = 1e9f, maxZ = 0.0f, nearBase = 0;
        for (int a = 0; a < 6; a++) {
            maxZ = std::max(maxZ, enemies[a].pos.y);
            if (flatDist(enemies[a].pos, Vec3(0, 0, 0)) < 9.0f) nearBase++;
            for (int b = a + 1; b < 6; b++) minD = std::min(minD, flatDist(enemies[a].pos, enemies[b].pos));
        }
        report("T50 no climbable route: the horde gathers at the foot of the block (nobody clips up or wanders off) and spreads out, player untouched",
               maxZ < 0.6f && nearBase == 6 && minD > 0.6f && player.health >= 99.0f, "maxY %d near %d minDist %d hp %d", (int)(maxZ * 10), (int)nearBase, (int)(minD * 100), (int)player.health);
        trav.clear(); colliders.clear(); buildCollisionGrid(); buildNavGrid(); enemies.clear();
    }

    // ------------------------------------------------------------------ T51: revive over the network, host side (real UDP loopback, a bare Net plays the client)
    {
        const int PORT = 25981;
        resetAll();
        colliders.clear(); ramps.clear(); trav.clear(); buildCollisionGrid();
        enemies.clear();
        player.pos = Vec3(0, 0, 0); player.health = 100.0f;
        net.leave();
        bool hosted = net.host(PORT, true, 0, "HOSTT");
        if (!hosted) {
            report("T51 revive host: port busy, skipped", true, "skipped");
        } else {
            Net c1, c2;
            c1.beginJoin(PORT, "127.0.0.1", "ONE");
            float now = 0;
            std::vector<ReviveWire> got1, got2;
            auto last = [](std::vector<ReviveWire>& v, int id) { for (int i = (int)v.size() - 1; i >= 0; i--) if (v[i].id == id) return i; return -1; };
            bool c1Alive = true; Vec3 c1Pos(1.0f, 0, 0);
            auto step = [&](float dt, bool hostHold, bool clientHold, int holdTarget) {
                now += dt; gameTime += dt; frameTime = dt;
                if (c1.status() == NET_READY) c1.pushLocal(c1Pos.x, c1Pos.y, c1Pos.z, 0, 0, c1Alive ? 100.0f : 0.0f, c1Alive, 0, 0, 0);
                if (c1.status() == NET_READY && clientHold) c1.sendReviveHold(holdTarget, true);
                keys['F'] = hostHold; pressed['F'] = false;
                net.update(now); c1.update(now); if (c2.status() != NET_IDLE) c2.update(now);
                updateRevive(dt);
                netHandleEvents();
                for (auto& l : c1.evRevive) { ReviveWire w; if (reviveDecode(l.c_str(), w)) got1.push_back(w); }
                c1.evRevive.clear();
                for (auto& l : c2.evRevive) { ReviveWire w; if (reviveDecode(l.c_str(), w)) got2.push_back(w); }
                c2.evRevive.clear();
                Sleep(1);
            };
            for (int i = 0; i < 400 && c1.status() != NET_READY; i++) step(0.02f, false, false, 0);
            const int cid = c1.myId();
            bool joined = c1.status() == NET_READY && cid >= 2 && cid < REVIVE_SLOTS;
            for (int i = 0; i < 40; i++) step(0.05f, false, false, 0);
            report("T51 revive host: client joined, nobody is downed while everyone lives", joined && !revive[cid].downed, "id %d", cid);

            // A. the client dies with the host alive: downed on the host, replicated to the client
            c1Alive = false;
            for (int i = 0; i < 60; i++) step(0.05f, false, false, 0);
            int la = last(got1, cid);
            report("T51 revive host: a teammate's death makes them downed (host state) and every client is told", joined && revive[cid].downed && la >= 0 && got1[la].downed == 1 && std::fabs(got1[la].x - 1.0f) < 0.2f,
                   "host downed %d lines %d bleed %d", revive[cid].downed, (int)got1.size(), la >= 0 ? got1[la].bleedDs : -1);

            // B. a late joiner gets the downed slot in the join burst
            c2.beginJoin(PORT, "127.0.0.1", "TWO");
            for (int i = 0; i < 120; i++) step(0.05f, false, false, 0);
            int lb = last(got2, cid);
            report("T51 revive host: a late joiner is told who is downed", c2.status() == NET_READY && lb >= 0 && got2[lb].downed == 1, "c2 status %d lines %d", c2.status(), (int)got2.size());

            // C. the host holds F next to them: progress rises, 4 s later they are up, with the revived notice on the wire
            float midProg = 0;
            for (int i = 0; i < 60; i++) step(1.0f / 30.0f, true, false, 0);
            midProg = revive[cid].progress;
            for (int i = 0; i < 90; i++) step(1.0f / 30.0f, true, false, 0);
            bool sawRevived = false, c2Revived = false;
            for (int i = 0; i < 20; i++) step(0.05f, false, false, 0);
            for (auto& w : got1) if (w.id == cid && w.revived == 1 && w.downed == 0) sawRevived = true;
            for (auto& w : got2) if (w.id == cid && w.revived == 1 && w.downed == 0) c2Revived = true;
            report("T51 revive host: holding F revives in ~4 s (progress shown on the way), the notice reaches clients", midProg > 0.35f && midProg < 0.65f && !revive[cid].downed && sawRevived && c2Revived,
                   "mid %d%% downed %d notice %d/%d", (int)(midProg * 100), revive[cid].downed, sawRevived, c2Revived);

            // D. nobody helps: bleed-out ends it
            c1Alive = true; for (int i = 0; i < 20; i++) step(0.05f, false, false, 0);
            c1Alive = false; for (int i = 0; i < 10; i++) step(0.05f, false, false, 0);
            bool downedAgain = revive[cid].downed;
            got1.clear();
            for (int i = 0; i < 130; i++) step(0.25f, false, false, 0);
            int ld = last(got1, cid);
            report("T51 revive host: left alone, the downed player bleeds out after 30 s and every client sees them cleared", downedAgain && !revive[cid].downed && ld >= 0 && got1[ld].downed == 0 && got1[ld].revived == 0, "again %d now %d", downedAgain, revive[cid].downed);

            // E. the host goes down; the client (in range, alive) holds F and the host is revived at 40 hp
            c1Alive = true; for (int i = 0; i < 20; i++) step(0.05f, false, false, 0);
            player.health = 0.0f; state = ST_DEAD;
            for (int i = 0; i < 10; i++) step(0.05f, false, false, 0);
            bool hostDowned = revive[net.myId()].downed;
            bool blocked = reviveBlocksRespawn();
            for (int i = 0; i < 160 && state == ST_DEAD; i++) step(1.0f / 30.0f, false, true, net.myId());
            report("T51 revive host: a client holding F (VH) revives the downed host; respawn is blocked while bleeding", hostDowned && blocked && state == ST_PLAY && std::fabs(player.health - REVIVE_HEALTH) < 0.5f,
                   "downed %d blocked %d state %d hp %d", hostDowned, blocked, (int)state, (int)player.health);
            net.leave(); c1.leave(); c2.leave();
            for (int i = 0; i < REVIVE_SLOTS; i++) reviveClear(revive[i]);
            reviveNet.reset();
            state = ST_PLAY; player.health = 100.0f; keys['F'] = false;
        }
    }

    // ------------------------------------------------------------------ T52: revive over the network, client side (a bare Net plays the host)
    {
        const int PORT = 25983;
        resetAll();
        enemies.clear(); player.pos = Vec3(0, 0, 0); player.health = 100.0f;
        net.leave();
        Net h;
        bool hosted = h.host(PORT, true, 0, "HOSTT");
        if (!hosted) {
            report("T52 revive client: port busy, skipped", true, "skipped");
        } else {
            net.beginJoin(PORT, "127.0.0.1", "CLI");
            float now = 0;
            auto step = [&](float dt) { now += dt; h.update(now); net.update(now); reviveNetClient(); Sleep(1); };
            for (int i = 0; i < 400 && net.status() != NET_READY; i++) step(0.02f);
            const int me = net.myId();
            int other = me == 2 ? 3 : 2;
            ReviveWire w; w.id = other; w.rev = 5; w.downed = 1; w.bleedDs = 250; w.progPct = 25; w.reviver = 1; w.x = 0.8f; w.y = 0; w.z = 0.0f;
            h.sendRevive(reviveEncode(w), true);
            for (int i = 0; i < 40; i++) step(0.05f);
            bool applied = net.status() == NET_READY && revive[other].downed && std::fabs(revive[other].bleed - 25.0f) < 0.2f && std::fabs(revive[other].progress - 0.25f) < 0.02f;
            w.rev = 4; w.downed = 0; h.sendRevive(reviveEncode(w), false);                   // an older datagram arriving late must not clear it
            for (int i = 0; i < 30; i++) step(0.05f);
            bool stale = revive[other].downed;
            keys['F'] = true; h.evReviveHold.clear();
            for (int i = 0; i < 20; i++) { updateRevive(0.05f); step(0.05f); }
            bool reported = false;
            for (auto& hh : h.evReviveHold) if (hh.player == me && hh.target == other && hh.on) reported = true;
            keys['F'] = false; pressed['F'] = false;
            report("T52 revive client: VR state is mirrored, a stale one is ignored, holding F near a downed teammate is reported to the host", applied && stale && reported, "applied %d stale %d reported %d", applied, stale, reported);

            state = ST_DEAD; player.health = 0.0f;
            ReviveWire self; self.id = me; self.rev = 6; self.downed = 1; self.bleedDs = 200; self.x = 3.0f; self.y = 0; self.z = 4.0f;
            h.sendRevive(reviveEncode(self), true);
            for (int i = 0; i < 30; i++) step(0.05f);
            bool down = revive[me].downed && reviveBlocksRespawn();
            self.rev = 7; self.downed = 0; self.revived = 1;
            h.sendRevive(reviveEncode(self), true);
            for (int i = 0; i < 40; i++) step(0.05f);
            report("T52 revive client: own downed state blocks the respawn click; the host's revive notice stands the player up at that spot with 40 hp",
                   down && state == ST_PLAY && std::fabs(player.health - REVIVE_HEALTH) < 0.5f && std::fabs(player.pos.x - 3.0f) < 0.1f && std::fabs(player.pos.z - 4.0f) < 0.1f && !reviveBlocksRespawn(),
                   "down %d state %d hp %d posx %d", down, (int)state, (int)player.health, (int)player.pos.x);
            net.leave(); h.leave();
            for (int i = 0; i < REVIVE_SLOTS; i++) reviveClear(revive[i]);
            reviveNet.reset();
            state = ST_PLAY; player.health = 100.0f;
        }
    }

    { extern int runEnemyGrenadeChecks(Game&); g_fail += runEnemyGrenadeChecks(*this); }   // enemy_grenade.cpp: soldier grenades
    { extern int runShopChecks(Game&); g_fail += runShopChecks(*this); }   // shop.cpp: wall buys, mystery box, pack-a-punch
    { extern int runZombieVarietyChecks(Game&); g_fail += runZombieVarietyChecks(*this); }   // zombie_boss.cpp: screamer + boss wave
    { extern int runZombieCoopChecks(Game&); g_fail += runZombieCoopChecks(*this); }

    // Authored zombie mesh: render-only view for shamblers / runners, hit zones on the drawn joints.
    for (int kind : {ZK_SHAMBLER, ZK_RUNNER, ZK_BRUTE, ZK_CRAWLER}) {
        resetAll();
        Enemy z = makeZombie(kind, Vec3(0, 0, -5));
        z.yaw = 0; z.zVariant = 0;
        const bool plain = kind == ZK_SHAMBLER || kind == ZK_RUNNER;
        Enemy view;
        const bool viewed = zombieImportedView(z, view);
        report("T60 plain zombies use the authored mesh without becoming Extraction creatures", viewed == plain && z.creature < 0 && (!plain || view.creature >= 0), "kind %d viewed %d", kind, viewed);
        if (!plain) continue;
        Vec3 za[ZA_COUNT];
        const bool zones = zombieImportedZones(z, gameTime, za);
        report("T61 the authored zombie mesh loads and yields its joints", zones, "kind %d", kind);
        if (!zones) continue;
        enemies.clear(); enemies.push_back(z);
        auto shoot = [&](const Vec3& local) {
            float t = 0, mult = 0; int idx = -1;
            const Vec3 at = z.pos + local * z.scale;
            return rayEnemy(at - Vec3(0, 0, 4), Vec3(0, 0, 1), 20.0f, t, idx, mult) ? (int)std::lround(mult * 10) : 0;
        };
        const int head = shoot(za[ZA_HEAD]), belly = shoot(za[ZA_BELLY]), shin = shoot((za[ZA_KNEE_R] + za[ZA_FOOT_R]) * 0.5f), air = shoot(Vec3(0, 2.4f, 0));
        report("T62 rays at the drawn head / belly / shin score head / torso / limb damage, above it nothing", head == 26 && belly == 10 && shin == 7 && air == 0, "%d %d %d %d", head, belly, shin, air);
    }

    resetAll();
    logLine("[zombietest] ---- %d passed, %d failed ----", g_pass, g_fail);
    return g_fail;
}
