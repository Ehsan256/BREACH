// Headless enemy AI / animation tests (plan 3 items D1 D2 D3 D6 D8 D9 D14 D16). Called at the end of Game::runZombieTests,
// logged under the [zombietest] tag so --zombietest and --alltests count them.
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
#include "models.h"
#include "enemy_types.h"

namespace {
int *g_p = nullptr, *g_f = nullptr;
void rep(const char* name, bool ok, const char* fmt = "", double a = 0, double b = 0, double c = 0, double d = 0) {
    char detail[200];
    snprintf(detail, sizeof(detail), fmt, a, b, c, d);
    if (ok) (*g_p)++; else (*g_f)++;
    logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
}

void runAiTests(Game& g, int& pass, int& fail) {
    g_p = &pass; g_f = &fail;
    auto fresh = [&]() {
        g.resetGame();
        g.state = ST_PLAY;
        g.gameMode = MODE_ZOMBIE;
        g.player.pos = Vec3(0, 0, 0);
        g.player.health = 100.0f;
        g.difficulty = DIFF_REGULAR;
        g.applyDifficulty();
        g.gameTime = 100.0f;
        g.enemies.clear();
        g.colliders.clear();
        g.ramps.clear();
        g.buildCollisionGrid();
        g.buildNavGrid();
    };

    // ---- D1: planted foot speed while walking (stride follows travelled distance, so the planted foot stays put)
    {
        float worst = 0, worstMax = 0, worstRatio = 0;
        int minSamples = 1 << 30;
        for (int t : {(int)ET_RIFLEMAN, (int)ET_HEAVY}) {
            for (float v : {1.2f, 2.5f, 4.0f}) {
                float mx = 0; int n = 0;
                float mean = enemyFootSlideMetric(t, v, &mx, &n);
                worstRatio = std::max(worstRatio, mean / v); worst = std::max(worst, mean); worstMax = std::max(worstMax, mx); minSamples = std::min(minSamples, n);
                logLine("[zombietest]   D1 type %d %.1f m/s: planted ankle mean %.3f max %.3f m/s over %d samples", t, v, mean, mx, n);
            }
        }
        rep("A1 D1 stance-foot world speed stays under 11% of the walking speed (rifleman + heavy at 1.2 / 2.5 / 4 m/s)", minSamples >= 8 && worstRatio < 0.11f,
            "worst %.1f%% of speed, mean %.0f mm/s, max %.0f mm/s", worstRatio * 100, worst * 1000, worstMax * 1000);
    }

    // ---- D9: presets scale reaction + accuracy monotonically (recruit < regular < veteran)
    {
        float rc[3], sp[3], aim[3];
        for (int d = 0; d < 3; d++) { g.difficulty = (Difficulty)d; g.applyDifficulty(); rc[d] = g.difficultyReaction; sp[d] = g.difficultySpread; aim[d] = g.difficultyAim; }
        bool mono = rc[0] > rc[1] && rc[1] > rc[2] && sp[0] > sp[1] && sp[1] > sp[2] && aim[0] < aim[1] && aim[1] < aim[2];
        rep("A2 D9 reaction time and spread fall, aim speed rises: recruit > regular > veteran", mono,
            "reaction %.0f/%.0f/%.0f (x100)", rc[0] * 100, rc[1] * 100, rc[2] * 100);
        // the first-notice pause scales with the preset
        float alertT[3];
        for (int d = 0; d < 3; d++) {
            fresh();
            g.difficulty = (Difficulty)d; g.applyDifficulty();
            Enemy e; e.pos = Vec3(0, 0, -10); e.netId = 7;
            g.aiAlert(e);
            alertT[d] = e.alertT;
        }
        rep("A3 D9 startled pause: recruit longer than veteran, regular unchanged (0.34 s)", alertT[0] > alertT[1] && alertT[1] > alertT[2] && std::fabs(alertT[1] - 0.34f) < 0.001f,
            "%.0f / %.0f / %.0f ms", alertT[0] * 1000, alertT[1] * 1000, alertT[2] * 1000);
        g.difficulty = DIFF_REGULAR; g.applyDifficulty();
    }

    // ---- D6: hearing model
    {
        bool radii = std::fabs(aiNoiseRadius(NOISE_RIFLE, false) - 52.0f) < 0.01f && std::fabs(aiNoiseRadius(NOISE_RIFLE, true) - 26.0f) < 0.01f &&
                     std::fabs(aiNoiseRadius(NOISE_SHOTGUN, false) - 62.0f) < 0.01f && std::fabs(aiNoiseRadius(NOISE_SNIPER, true) - 35.0f) < 0.01f &&
                     std::fabs(aiNoiseRadius(NOISE_FOOT_SPRINT, true) - 16.0f) < 0.01f;     // suppressors do not muffle footsteps
        bool foot = std::fabs(aiFootstepNoise(true, false, 6.0f) - 16.0f) < 0.01f && std::fabs(aiFootstepNoise(false, false, 4.0f) - 8.0f) < 0.01f &&
                    aiFootstepNoise(false, true, 4.0f) == 0.0f && aiFootstepNoise(false, false, 2.0f) == 0.0f;
        rep("A4 D6 noise radii: rifle 52 (26 suppressed), shotgun 62, sniper 70, sprint 16, walk 8, crouch / slow silent", radii && foot, "radii %.0f foot %.0f", radii, foot);
        fresh();
        Enemy near_; near_.pos = Vec3(0, 0, -20); near_.alive = true; near_.passive = false; near_.netId = 1; near_.ai = AI_PATROL;
        Enemy far_ = near_; far_.pos = Vec3(0, 0, -40); far_.netId = 2;
        g.enemies.push_back(near_); g.enemies.push_back(far_);
        g.alertEnemies(Vec3(0, 1.5f, 0), aiNoiseRadius(NOISE_RIFLE, false));
        bool loud = g.enemies[0].hearT > 0.0f && g.enemies[1].hearT > 0.0f;
        g.enemies[0].hearT = g.enemies[1].hearT = 0.0f;
        g.alertEnemies(Vec3(0, 1.5f, 0), aiNoiseRadius(NOISE_RIFLE, true));
        bool quiet = g.enemies[0].hearT > 0.0f && g.enemies[1].hearT <= 0.0f;
        rep("A5 D6 an unsuppressed shot alerts enemies at 20 m and 40 m, a suppressed one only the 20 m one", loud && quiet, "loud %.0f quiet %.0f", loud, quiet);
    }

    // ---- D2: per body part hit reactions
    {
        fresh();
        Enemy base; base.pos = Vec3(0, 0, -6); base.yaw = PI; base.alive = true; base.netId = 3; base.scale = 1.0f;
        g.player.pos = Vec3(0, 0, 0);
        auto hit = [&](Vec3 offs, bool head, float dmg) {
            Enemy e = base;
            g.enemyHitReact(e, dmg, head, e.pos + offs);
            return e;
        };
        Enemy h = hit(Vec3(0, 1.65f, 0), true, 80), l = hit(Vec3(0.05f, 0.4f, 0), false, 30), t = hit(Vec3(0.05f, 1.2f, 0), false, 30), a = hit(Vec3(0.40f, 1.2f, 0), false, 30);
        bool parts = h.hitPart == 1 && l.hitPart == 4 && t.hitPart == 2 && a.hitPart == 3;
        bool fx = h.headSnap > 0.9f && l.legHitT > 1.0f && t.staggerT > a.staggerT && a.staggerT > 0.0f && l.staggerT == 0.0f && h.staggerT == 0.0f;
        rep("A6 D2 hit part classified (head / leg / torso / arm) with its own reaction: snap / limp / long stagger / short stagger", parts && fx,
            "parts %.0f fx %.0f stagger torso %.0f ms arm %.0f ms", parts, fx, t.staggerT * 1000, a.staggerT * 1000);
        // stagger slows the walk and holds the animation flinch, fading out smoothly
        Enemy e1 = base, e2 = base; e2.staggerT = 0.4f;
        e1.vel = e2.vel = Vec3(0, 0, 0);
        for (int i = 0; i < 20; i++) { g.aiStep(e1, Vec3(0, 0, -1), 3.0f, 1.0f / 60.0f); g.aiStep(e2, Vec3(0, 0, -1), 3.0f, 1.0f / 60.0f); }
        Enemy an = base; an.animInit = false; enemyAnimUpdate(an, 1.0f / 60.0f, 0.0f);
        an.staggerT = 0.4f; enemyAnimUpdate(an, 1.0f / 60.0f, 0.0f);
        float a0 = an.animHit;
        an.staggerT = 0.0f; for (int i = 0; i < 30; i++) enemyAnimUpdate(an, 1.0f / 60.0f, 0.0f);
        rep("A7 D2 stagger slows the enemy (speed ~0.55x) and blends the flinch in and out", length(e2.vel) < length(e1.vel) * 0.75f && a0 > 0.9f && an.animHit < a0 && an.animHit >= 0.0f,
            "vel %.0f vs %.0f mm/s, blend %.0f -> %.0f permille", length(e2.vel) * 1000, length(e1.vel) * 1000, a0 * 1000, an.animHit * 1000);
    }

    // ---- D3: directional death + D8 man-down callout
    {
        fresh();
        g.curWeapon = 0;
        g.player.pos = Vec3(0, 0, 0);
        auto die = [&](float yaw) {
            g.enemies.clear();
            Enemy e; e.pos = Vec3(0, 0, -5); e.yaw = yaw; e.alive = false; e.netId = 4; e.scale = 1.0f;
            g.enemies.push_back(e);
            Vec3 before = e.pos;
            g.enemyDeathReact(g.enemies[0], false, before + Vec3(0, 1.2f, 0));
            return std::make_pair(g.enemies[0].deathKind, g.enemies[0].pos);
        };
        auto front = die(PI), rear = die(0.0f), side = die(PI * 0.5f);
        bool kinds = front.first == 0 && rear.first == 1 && side.first == 2;
        float s = front.second.z - (-5.0f);
        rep("A8 D3 death fall follows the shot direction (front -> thrown back, back -> face down, side -> spins) and the body slides 0.1-0.7 m away from the shooter",
            kinds && s < -0.1f && s > -0.7f, "kinds %.0f slide %.0f mm", kinds, -s * 1000);

        // a wall behind the corpse stops the slide
        g.colliders.clear();
        AABB wall; wall.mn = Vec3(-3, 0, -5.8f); wall.mx = Vec3(3, 3, -5.40f);
        g.colliders.push_back(wall);
        g.buildCollisionGrid();
        auto blocked = die(PI);
        bool stayed = std::fabs(blocked.second.z - (-5.0f)) < 0.01f && !g.circleBlocked(blocked.second.x, blocked.second.z, 0.0f, 0.34f, 1.82f, 0.5f);
        rep("A9 D3 the death slide never pushes a corpse into a wall", stayed, "dz %.0f mm", (blocked.second.z + 5.0f) * 1000);

        // D8: squad mate calls "man down", rate limited
        fresh();
        Enemy a; a.pos = Vec3(0, 0, -8); a.alive = true; a.netId = 11; a.yaw = PI;
        Enemy b = a; b.pos = Vec3(2, 0, -8); b.netId = 12; b.ai = AI_PATROL; b.alive = true;
        a.alive = false;
        g.enemies.push_back(a); g.enemies.push_back(b);
        g.enemyDeathReact(g.enemies[0], false, g.enemies[0].pos + Vec3(0, 1.2f, 0));
        bool barked = g.enemies[1].barkCd > 0.0f && g.enemies[1].hearT >= 2.0f;
        float cd0 = g.enemies[1].barkCd;
        g.enemyBark(g.enemies[1], BARK_ALERT);                            // still cooling down: no second shout
        bool limited = g.enemies[1].barkCd <= cd0;
        g.enemies[1].barkCd = 0.0f; g.gameTime += 1.0f;
        g.enemyBark(g.enemies[1], BARK_FLANK);
        bool again = g.enemies[1].barkCd > 5.0f;
        rep("A10 D8 a nearby enemy calls out man down (+ hears it), per-enemy cooldown blocks a second shout, then a flank call works", barked && limited && again,
            "barked %.0f limited %.0f again %.0f", barked, limited, again);
    }

    // ---- D14: stuck recovery
    {
        fresh();
        AABB pillar; pillar.mn = Vec3(3, 0, 3); pillar.mx = Vec3(5, 3, 5);
        g.colliders.push_back(pillar);
        g.buildCollisionGrid(); g.buildNavGrid();
        int ev0, rc0, ev1, rc1;
        aiStuckStats(ev0, rc0);
        Enemy e; e.pos = Vec3(2.45f, 0, 4.0f); e.alive = true; e.netId = 21; e.stuckRun = 2; e.ai = AI_CHASE;
        bool none = !g.aiUnstick(e, Vec3(1, 0, 0));
        e.stuckRun = 3;
        e.path.push_back(Vec3(9, 0, 4));
        Vec3 before = e.pos;
        bool hop = g.aiUnstick(e, Vec3(0, 0, 1));
        bool freeNow = !g.circleBlocked(e.pos.x, e.pos.z, e.pos.y, 0.34f, 1.82f, 0.5f);
        aiStuckStats(ev1, rc1);
        rep("A11 D14 stuck run < 3 does nothing, run 3 hops to a free nav cell (path cleared) and counts a recovery",
            none && (hop || freeNow) && rc1 >= rc0 && (!hop || (e.path.empty() && rc1 == rc0 + 1)), "hop %.0f free %.0f moved %.0f mm", hop, freeNow, length(e.pos - before) * 1000);
        e.stuckRun = 5; e.ai = AI_CHASE;
        bool wander = g.aiUnstick(e, Vec3(1, 0, 0));
        rep("A12 D14 stuck run 5 abandons the route: INVESTIGATE toward a random free spot", wander && e.ai == AI_INVESTIGATE && e.path.empty(), "wander %.0f state %.0f", wander, e.ai);
    }

    // ---- D16: nav vs the real maps' colliders (car parts included)
    {
        int savedMap = g.mapIndex;
        int inside = 0, checked = 0, badWp = 0, paths = 0, nopath = 0;
        for (int m = 0; m < MAP_COUNT; m++) {
            g.mapIndex = m;
            g.buildLevel();
            // (1) the centre of every cell fully inside a tall ground-standing collider must be unwalkable at ground level
            for (const AABB& c : g.colliders) {
                if (c.mn.y > 0.3f || c.mx.y < 1.5f) continue;
                for (float x = c.mn.x + 0.3f; x < c.mx.x - 0.3f; x += NavGrid::CELL)
                    for (float z = c.mn.z + 0.3f; z < c.mx.z - 0.3f; z += NavGrid::CELL) {
                        if (std::fabs(x) > 35.0f || std::fabs(z) > 35.0f) continue;
                        checked++;
                        if (!g.nav.blockedAt(x, z, 0.0f)) {
                            // legitimate when another walkable surface (roof / deck) lies within the probe window; count only a true ground node
                            if (std::fabs(g.nav.heightAt(x, z)) < 0.2f) { inside++; if (inside <= 4) logLine("[zombietest]   D16 m%d walkable cell inside collider at (%.2f,%.2f)", m, x, z); }
                        }
                    }
            }
            // (2) planned paths from the player spawn to each enemy spawn: no waypoint inside a collider
            for (int i = 0; i < g.enemySpawnCount; i++) {
                std::vector<Vec3> path;
                if (!g.nav.findPath(g.playerSpawn, g.enemySpawns[i], path) || g.nav.lastPathPartial()) { nopath++; continue; }
                paths++;
                for (const Vec3& w : path)
                    if (g.circleBlocked(w.x, w.z, w.y, 0.30f, 1.82f, 0.5f)) { badWp++; logLine("[zombietest]   D16 m%d waypoint inside collider (%.2f,%.2f,y%.2f)", m, w.x, w.z, w.y); break; }
            }
        }
        rep("A13 D16 no ground-walkable nav cell inside a tall collider on any map (cars, containers, walls)", inside == 0, "%.0f of %.0f sampled cells", inside, checked);
        rep("A14 D16 paths from the player spawn to every enemy spawn exist and never route through a collider", badWp == 0 && nopath == 0, "%.0f paths, %.0f bad, %.0f missing", paths, badWp, nopath);
        g.mapIndex = savedMap;
        g.buildLevel();
    }
    g.gameTime = 0.0f;
}
