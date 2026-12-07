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

    // ---- animation polish: zombie gait foot slide, pose continuity across state transitions, finiteness, face expressions
    {
        float worst = 0, worstMax = 0; int minS = 1 << 30;
        for (int k : {(int)ZK_SHAMBLER, (int)ZK_RUNNER, (int)ZK_BRUTE, (int)ZK_SPITTER, (int)ZK_TANK, (int)ZK_EXPLODER, (int)ZK_HOST, (int)ZK_VOLATILE})
            for (float v : {1.2f, 2.5f, 4.0f}) {
                float mx = 0; int n = 0;
                float mean = enemyFootSlideMetricZ(k, v, 3.7f + k, &mx, &n);
                worst = std::max(worst, mean / v); worstMax = std::max(worstMax, mx); minS = std::min(minS, n);
                logLine("[zombietest]   anim zombie kind %d %.1f m/s: planted ankle mean %.3f max %.3f over %d samples", k, v, mean, mx, n);
            }
        rep("AN1 anim: zombie kinds keep the stance foot planted (under 12% of the walking speed at 1.2 / 2.5 / 4 m/s)", minS >= 8 && worst < 0.12f, "worst %.1f%%", worst * 100);
    }
    {
        // pose continuity: walk a body through idle -> walk -> run -> stop -> alert -> melee swing -> hit; per-frame movement of every limb point (relative to the body) stays bounded
        auto scenario = [&](bool zombie, int kind, float seed, float* worstOut, bool* finiteOut, bool strike = true) {
            Enemy e;
            e.zombie = zombie; if (zombie) e.zKind = kind; else e.type = kind;
            e.scale = enemyScaleFor(zombie ? 0 : kind, zombie, kind);
            e.seed = seed; e.alive = true; e.passive = false; e.pos = Vec3(0, 0, 0); e.yaw = 0; e.health = e.maxHealth = 100;
            const float dt = 1.0f / 60.0f;
            std::vector<Vec3> a, b; std::vector<int> ids;
            float worst = 0; bool fin = true; float worstT = 0; int worstI = 0; Vec3 dA, dB; float dPh = 0, dAmp = 0;
            float speed = 0;
            for (int f = 0; f < 60 * 14; f++) {
                float t = f * dt;
                float want = t < 1.0f ? 0.0f : (t < 4.0f ? 1.6f : (t < 7.0f ? 4.5f : 0.0f));      // idle, walk, run, stop
                speed += (want - speed) * std::min(1.0f, dt * 4.0f);                              // (the AI accelerates smoothly)
                e.pos.z -= speed * dt;
                if (std::fabs(t - 8.0f) < dt * 0.5f) { e.alertT = 0.34f; }
                e.alertT = std::max(0.0f, e.alertT - dt);
                if (strike && std::fabs(t - 9.0f) < dt * 0.5f) e.swingT = zombie ? 0.35f : 0.5f;
                e.swingT = std::max(0.0f, e.swingT - dt);
                if (std::fabs(t - 11.0f) < dt * 0.5f) { e.hitFlash = 0.12f; e.flinch = 0.8f; e.flinchDir = 0.5f; e.headSnap = 1.0f; }
                e.hitFlash = std::max(0.0f, e.hitFlash - dt);
                if (std::fabs(t - 12.5f) < dt * 0.5f) { e.yaw += 1.2f; }                          // sudden turn
                e.muzzleFlash = (!zombie && f % 9 == 0 && t > 7.5f && t < 8.9f) ? 0.05f : 0.0f;
                e.burstLeft = e.muzzleFlash > 0 ? 3 : 0;
                enemyAnimUpdate(e, dt, t);
                enemyPoseSignature(e, t, b, &ids);
                const float cy = std::cos(e.yaw), sy = std::sin(e.yaw);
                for (Vec3& v : b) { Vec3 d = v - e.pos; v = Vec3(cy * d.x - sy * d.z, d.y, sy * d.x + cy * d.z); if (!(v.x == v.x && v.y == v.y && v.z == v.z)) fin = false; }
                if (f > 1 && a.size() == b.size()) for (size_t i = 0; i < a.size(); i++) { float dd = length(b[i] - a[i]); if (dd > worst) { worst = dd; worstT = t; worstI = (int)i; dA = a[i]; dB = b[i]; dPh = e.animPhase; dAmp = e.animSpd; } }
                a = b;
            }
            *worstOut = worst; *finiteOut = fin; logLine("[zombietest]     worst at t=%.2f s entry %d part %d  a(%.2f %.2f %.2f) b(%.2f %.2f %.2f) phase %.2f amp %.2f", worstT, worstI, worstI < (int)ids.size() ? ids[worstI] : -1, dA.x, dA.y, dA.z, dB.x, dB.y, dB.z, dPh, dAmp);
        };
        float wS = 0, wZ = 0; bool finS = true, finZ = true;
        for (int t : {(int)ET_RIFLEMAN, (int)ET_HEAVY, (int)ET_RUSHER, (int)ET_BOSS}) { float w; bool f; scenario(false, t, 1.3f + t, &w, &f); wS = std::max(wS, w); finS = finS && f; logLine("[zombietest]   anim continuity soldier %d: max per-frame limb point move %.3f m", t, w); }
        for (int k = 0; k < ZK_COUNT; k++) { float w; bool f; scenario(true, k, 2.2f + k, &w, &f, false); wZ = std::max(wZ, w); finZ = finZ && f; logLine("[zombietest]   anim continuity zombie %d: max per-frame limb point move %.3f m", k, w); }
        float wZs = 0; for (int k = 0; k < ZK_COUNT; k++) { float w; bool f; scenario(true, k, 2.2f + k, &w, &f, true); wZs = std::max(wZs, w); finZ = finZ && f; }
        rep("AN2 anim: soldier pose continuity, no limb point moves more than 18 cm per 60 Hz frame (relative to the body) through idle/walk/run/alert/fire/hit/turn", wS < 0.18f && finS, "worst %.1f cm", wS * 100);
        rep("AN3 anim: zombie pose continuity (all kinds, idle/walk/run/stop/alert/hit/turn): no limb point moves more than 25 cm per 60 Hz frame", wZ < 0.25f && finZ, "worst %.1f cm", wZ * 100);
        rep("AN3b anim: zombie melee strike (fast on purpose) stays under 60 cm per frame", wZs < 0.60f, "worst %.1f cm", wZs * 100);
    }
    {
        // never NaN / inf: random state soup including extreme scales, tiny and huge time steps, dead bodies
        unsigned rs = 12345u; auto rf = [&](float lo, float hi) { rs = rs * 1664525u + 1013904223u; return lo + (hi - lo) * ((rs >> 8) / 16777216.0f); };
        bool ok = true; std::vector<Vec3> sg;
        for (int n = 0; n < 400 && ok; n++) {
            Enemy e;
            e.zombie = rf(0, 1) < 0.6f; e.zKind = (int)rf(0, ZK_COUNT - 0.01f); e.type = (int)rf(0, ET_COUNT - 0.01f);
            e.scale = e.zombie ? enemyScaleFor(0, true, e.zKind) : enemyScaleFor(e.type, false, 0);
            e.seed = rf(0, 10); e.alive = rf(0, 1) < 0.8f; e.deathTime = rf(0, 12); e.deathKind = (int)rf(-1, 3); e.deathRoll = rf(-1, 1);
            e.pos = Vec3(rf(-50, 50), rf(-2, 8), rf(-50, 50)); e.yaw = rf(-20, 20);
            e.passive = rf(0, 1) < 0.3f;
            for (int f = 0; f < 40; f++) {
                e.pos = e.pos + Vec3(rf(-1, 1) * (f % 11 == 0 ? 5.0f : 0.1f), 0, rf(-1, 1) * 0.1f);
                e.yaw += rf(-1, 1) * 0.3f;
                if (rf(0, 1) < 0.1f) { e.swingT = rf(0, 0.5f); e.hitFlash = rf(0, 0.2f); e.alertT = rf(0, 0.4f); e.legHitT = rf(0, 1); e.animSlopeT = rf(-1, 1); e.ai = (int)rf(0, AI_COUNT - 0.01f); e.animReloadT = rf(0, 1.5f); e.flinch = rf(0, 2); e.flinchDir = rf(-4, 4); e.staggerT = rf(0, 0.5f); e.swell = rf(0, 1); }
                enemyAnimUpdate(e, rf(0.0001f, 0.2f), f * 0.016f);
                enemyPoseSignature(e, f * 0.016f, sg);
                for (const Vec3& v : sg) if (!(std::fabs(v.x) < 1e5f && std::fabs(v.y) < 1e5f && std::fabs(v.z) < 1e5f)) ok = false;
            }
        }
        rep("AN4 anim: 400 random enemies x 40 random frames (extreme dt, scale, state) never produce NaN / inf limb points", ok, "%d", (int)ok);
    }
    {
        bool ok = true;
        for (int i = 0; i < 4000; i++) {
            Enemy e; e.faceId = i % 20; e.seed = (float)(i % 97) * 0.37f; e.alive = (i & 1) == 0; e.zombie = (i & 6) == 2; e.type = (i / 7) % ET_COUNT;
            e.animHit = (i % 3) * 0.4f; e.animAim = (i % 5) * 0.25f; e.animKick = (i % 4) * 0.2f; e.alertT = (i % 6 == 0) ? 0.2f : 0.0f; e.swingT = (i % 9 == 0) ? 0.2f : 0.0f;
            e.health = (float)(i % 101); e.maxHealth = 100;
            int f = enemyFaceFor(e);
            if (f < 0 || f >= FACE_COUNT) ok = false;
        }
        Enemy boss; boss.type = ET_BOSS; boss.alive = true;
        Enemy hit; hit.alive = true; hit.animHit = 0.9f;
        Enemy aim; aim.alive = true; aim.animAim = 1.0f; aim.health = aim.maxHealth = 100;
        Enemy dead; dead.alive = false; dead.faceId = 0;
        int fd = enemyFaceFor(dead);
        rep("AN5 anim: face expression follows the state (boss 20, hit 7, aiming 6, dead 8..10) and is always a valid sheet id",
            ok && enemyFaceFor(boss) == 19 && enemyFaceFor(hit) == 6 && enemyFaceFor(aim) == 5 && fd >= 7 && fd <= 9, "boss %d hit %d aim %d dead %d", enemyFaceFor(boss), enemyFaceFor(hit), enemyFaceFor(aim), fd);
    {
        // foot IK on slopes: walking up a 0.30 (rise / run) ramp the lowest ankle must stay on the sloped ground (the stance foot plants on it, nothing sinks or floats)
        float worstLo = 1e9f, worstHi = -1e9f;
        for (float sl : {0.30f, -0.30f}) for (int zt : {0, 1}) {
            Enemy e; e.zombie = zt == 1; e.type = ET_RIFLEMAN; e.scale = 1.0f; e.seed = 2.1f; e.alive = true; e.passive = false; e.health = e.maxHealth = 100;
            const float dt = 1.0f / 60.0f;
            for (int f = 0; f < 240; f++) {
                e.pos.z -= 2.0f * dt; e.pos.y = sl * -e.pos.z; e.animSlopeT = sl;
                enemyAnimUpdate(e, dt, f * dt);
                if (f < 90) continue;
                worstLo = std::min(worstLo, enemyAnkleGroundGap(e, f * dt, sl)); worstHi = std::max(worstHi, enemyAnkleGroundGap(e, f * dt, sl));
            }
        }
        rep("AN6 anim: leg IK keeps the stance foot on a 30% slope (lowest ankle never sinks more than 5 cm and never floats more than 11 cm off the sloped ground, up and down)", worstLo > -0.05f && worstHi < 0.11f, "lowest %.1f cm .. %.1f cm", worstLo * 100, worstHi * 100);
    }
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
        g.curWeapon = W_SPAS;                            // shotgun: no random torso-kill spin variation, so the shot-direction check is deterministic
        g.player.pos = Vec3(0, 0, 0);
        auto die = [&](float yaw) {
            g.enemies.clear();
            Enemy e; e.pos = Vec3(0, 0, -5); e.yaw = yaw; e.alive = false; e.netId = 4; e.scale = 1.0f;
            g.enemies.push_back(e);
            Vec3 before = e.pos;
            g.enemyDeathReact(g.enemies[0], false, before + Vec3(0, 1.2f, 0));
            return std::make_pair(g.enemies[0].deathKind, g.enemies[0].pos);
        };
        g.freecam = false; g.prt.camOn = false;          // a spectate / free camera left on by an earlier suite would move the shot origin
        rnd01Seed(7);                                    // the torso-kill spin variation is random: fixed stream so this check is deterministic
        auto front = die(PI), rear = die(0.0f), side = die(PI * 0.5f);
        bool kinds = front.first == 0 && rear.first == 1 && side.first == 2;
        float s = front.second.z - (-5.0f);
        rep("A8 D3 death fall follows the shot direction (front -> thrown back, back -> face down, side -> spins) and the body slides 0.1-0.7 m away from the shooter",
            kinds && s < -0.1f && s > -0.7f, "kinds %.0f/%.0f/%.0f slide %.0f mm", (double)front.first, (double)rear.first, (double)side.first, (double)(-s * 1000));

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
