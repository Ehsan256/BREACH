#include "game.h"
#include "models.h"
#include "enemy_types.h"
float enemyDebugHealTotal();

#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <unordered_map>
#include <functional>

// ---------------------------------------------------------------------------
// Enemy AI: nav-grid pathfinding + small state machine (see nav.h / nav.cpp).
//   PATROL      wander / sweep toward the player's side of the map
//   INVESTIGATE go to last seen / heard position
//   CHASE       A* toward the player (or last seen), run-and-gun when in sight
//   ENGAGE      stand and fire, strafe with randomised durations, pause (peek)
//   TAKE_COVER  run to a nearby navigable cell that hides from the player
//   HIDE        wait behind cover, then pop out to CHASE/ENGAGE
//   FLANK       path to a point offset to the side of the player
//   RETREAT     low health: break contact to a covered cell far from the player
// ---------------------------------------------------------------------------
// (enum AiState is declared in game.h)
static const char* AI_NAMES[AI_COUNT] = { "PATROL", "INVESTIGATE", "CHASE", "ENGAGE", "COVER", "HIDE", "FLANK", "RETREAT" };

static inline float flatDist(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

static inline Vec3 flatNorm(Vec3 v) {
    v.y = 0;
    return normalize(v);
}

// A noisy position estimate that is still standable at the target's height. A point that lands over the void beside a roof
// edge would send the enemy to the ground below it (it can never "arrive" there: wrong level) - so try a few offsets, then fall back.
static Vec3 snapNoisy(const NavGrid& nav, const Vec3& base, float errX, float errZ) {
    for (int i = 0; i < 6; i++) {
        Vec3 p(base.x + rndRange(-errX, errX), base.y, base.z + rndRange(-errZ, errZ));
        if (!nav.ready() || !nav.blockedAt(p.x, p.z, p.y)) return p;
    }
    return base;
}

// ---------------------------------------------------------------------------------------------
// D6 hearing model
// ---------------------------------------------------------------------------------------------
float aiNoiseRadius(int k, bool suppressed) {
    float r = 0.0f;
    bool gun = true;
    switch (k) {
    case NOISE_RIFLE: case NOISE_SMG: case NOISE_PISTOL: r = 52.0f; break;
    case NOISE_SHOTGUN: r = 62.0f; break;
    case NOISE_SNIPER: r = 70.0f; break;
    case NOISE_HEAVY: r = 85.0f; break;
    case NOISE_KNIFE: r = 6.0f; gun = false; break;            // (guess) a blade swing is only heard next to you
    case NOISE_EXPLOSION: r = 60.0f; gun = false; break;
    case NOISE_FOOT_WALK: r = 8.0f; gun = false; break;
    case NOISE_FOOT_SPRINT: r = 16.0f; gun = false; break;
    case NOISE_FOOT_CROUCH: r = 0.0f; gun = false; break;
    default: break;
    }
    return (gun && suppressed) ? r * 0.5f : r;
}

float aiFootstepNoise(bool sprinting, bool crouched, float hspeed) {
    if (sprinting) return aiNoiseRadius(NOISE_FOOT_SPRINT, false);
    if (crouched) return aiNoiseRadius(NOISE_FOOT_CROUCH, false);
    if (hspeed > 3.5f) return aiNoiseRadius(NOISE_FOOT_WALK, false);
    return 0.0f;
}

// ---------------------------------------------------------------------------------------------
// D14 stuck bookkeeping (process wide so --aidebug and the tests can read it)
// ---------------------------------------------------------------------------------------------
static int g_stuckEvents = 0, g_stuckRecoveries = 0;
struct StuckSpot { int cx, cz, n; };
static std::vector<StuckSpot> g_stuckSpots;
void aiStuckStats(int& events, int& recoveries) { events = g_stuckEvents; recoveries = g_stuckRecoveries; }
static void noteStuck(const Vec3& p) {
    g_stuckEvents++;
    int cx = (int)std::floor(p.x / 2.0f), cz = (int)std::floor(p.z / 2.0f);
    for (auto& s : g_stuckSpots) if (s.cx == cx && s.cz == cz) { s.n++; return; }
    if (g_stuckSpots.size() < 64) g_stuckSpots.push_back({cx, cz, 1});
}

// Escalating recovery for an enemy that keeps failing the progress check (e.stuckRun counts consecutive failures).
//  run 3..4: hop to the nearest free nav cell on the enemy's own level (probe a little along the travel direction)
//  run >= 5: give up on this route: wander to a random free spot nearby (INVESTIGATE) so the next plan starts elsewhere
// Returns true when it moved or re-targeted the enemy.
bool Game::aiUnstick(Enemy& e, const Vec3& dir) {
    if (!nav.ready() || e.stuckRun < 3) return false;
    bool did = false;
    if (e.stuckRun >= 5) {
        Vec3 w;
        if (nav.randomFreeNear(e.pos, 4.0f, w) && std::fabs(w.y - e.pos.y) < 0.7f &&
            !circleBlocked(w.x,w.z,w.y,.34f*std::max(1.f,e.scale),1.82f*std::max(1.f,e.scale),.5f)) {
            e.lastSeen = w;
            e.path.clear();
            e.repathT = 0;
            e.jitterT = 0;
            aiSetState(e, AI_INVESTIGATE);
            did = true;
        }
    } else {
        Vec3 f;
        Vec3 probe = e.pos + flatNorm(dir) * 0.9f;
        if (nav.nearestFree(probe, f, 3) && std::fabs(f.y - e.pos.y) < 0.7f &&
            !circleBlocked(f.x, f.z, f.y, .34f*std::max(1.f,e.scale), 1.82f*std::max(1.f,e.scale), 0.5f)) {
            e.pos.x = f.x; e.pos.z = f.z;
            e.vel = Vec3(0, 0, 0);
            e.path.clear();
            e.repathT = 0;
            did = true;
        }
    }
    if (did) {
        g_stuckRecoveries++;
        if (aiDebug) logLine("AI UNSTICK e%d run=%d -> (%.2f,%.2f,y%.2f) state=%s", e.netId, e.stuckRun, e.pos.x, e.pos.z, e.pos.y, AI_NAMES[e.ai]);
    }
    return did;
}

// ---------------------------------------------------------------------------------------------
// D8 callouts: one existing voice id, per kind pitch / volume; per-enemy and global rate limit
// ---------------------------------------------------------------------------------------------
void Game::enemyBark(Enemy& e, int kind) {
    static float lastAny = -9.0f;
    if (!e.alive || e.passive || e.zombie || kind < 0 || kind >= BARK_COUNT) return;
    if (gameTime < lastAny) lastAny = -9.0f;                       // game restarted
    if (e.barkCd > 0.0f || gameTime - lastAny < 0.35f) return;
    //                                     alert  reload grenade manDown flank
    static const float vol[BARK_COUNT]   = {0.70f, 0.42f, 0.85f, 0.65f, 0.50f};
    static const float pitch[BARK_COUNT] = {0.94f, 1.12f, 0.80f, 0.86f, 1.02f};
    static const float cd[BARK_COUNT]    = {12.0f, 8.0f, 6.0f, 5.0f, 9.0f};     // (guess) per enemy cooldown, seconds
    float var = 0.88f + 0.24f * hashf((unsigned)(e.netId * 7 + kind * 13 + (int)(gameTime * 3.0f)));
    e.barkCd = cd[kind];
    lastAny = gameTime;
    audio.playAt(SND_ENEMY_ALERT, e.pos + Vec3(0, 1.6f, 0), cameraPos(), cameraRight(), vol[kind], pitch[kind] * var);
}

// Another soldier's slide, mantle, jump and landing, from the movement state the body animation already follows.
void Game::operatorMoveSounds(Enemy& e, float gain, bool slides) {
    if (!e.body.init) return;
    const LocoState& s = e.body.loco;
    const int was = e.heardLoco, now = (int)s.state;
    const float fall = e.heardFall;
    e.heardLoco = now;
    e.heardFall = s.state == Loco::Air ? std::max(fall, -s.vel.y) : 0.0f;
    if (was < 0 || was == now || !e.alive || state == ST_MENU || length2(e.pos - player.pos) > 30.0f * 30.0f) return;
    SoundId id; float volume, pitch = 1.0f;
    if (s.state == Loco::Slide) {
        if (!slides) return;
        id = SND_BODY_SLIDE; volume = .80f; pitch = slideSoundPitch(stepSoundAt(e.pos));
    } else if (s.state == Loco::Mantle) { id = SND_MANTLE; volume = .70f; }
    else if (s.state == Loco::Air) { if (s.vel.y < 2.0f) return; id = SND_JUMP; volume = .55f; }
    else if (was == (int)Loco::Air && s.state != Loco::Swim && s.state != Loco::Ladder && fall > LOCO_LAND_SPEED) {
        id = SND_LAND; volume = clampf(.25f + fall * .07f, .3f, .9f);
    } else return;
    const float cover = lineOfSight(cameraPos(), e.pos + Vec3(0, 1.2f, 0)) ? 0.0f : .7f;
    audio.playAt(id, e.pos + Vec3(0, .15f, 0), cameraPos(), cameraRight(), volume * gain, pitch, cover);
}

// Foot-plant sounds: enemyAnimUpdate counts plants (animSteps); play one sound per new plant, near listeners only.
void Game::enemyFootsteps(Enemy& e) {
    // A soldier body (PvP bot) sounds like another player: surface steps, quieter when friendly, plus movement cues.
    const bool soldier = !e.zombie && e.operatorId >= 0 && e.operatorWeapon >= 0 && !(e.pvpBotId && infectionPhantom(e.pvpBotId));
    float side = 1.0f;
    if (soldier && pvpOn() && pvpm.teamMode()) {
        const auto* bot = pvpm.find(e.pvpBotId); const auto* me = pvpm.find(pvpLocalId());
        if (bot && me && bot->team == me->team) side = .5f;
    }
    if (soldier) operatorMoveSounds(e, side);
    if (e.animSteps == e.animStepsHeard) return;
    e.animStepsHeard = e.animSteps;
    if (!e.alive || state == ST_MENU) return;
    float dx = e.pos.x - player.pos.x, dz = e.pos.z - player.pos.z;
    if (dx * dx + dz * dz > (soldier ? 30.0f * 30.0f : 25.0f * 25.0f)) return;
    if (soldier) {
        const int flags = e.presentation.flags;
        const float gain = (flags & WP_CROUCH) ? .13f : (flags & WP_SPRINT) ? .75f : .45f;
        const float cover = lineOfSight(cameraPos(), e.pos + Vec3(0, 1.2f, 0)) ? 0.0f : .7f;
        audio.playAt((SoundId)stepSoundAt(e.pos), e.pos + Vec3(0, .08f, 0), cameraPos(), cameraRight(), gain * side,
                     .94f + .10f * hashf((unsigned)(e.animSteps * 31 + e.netId)), cover);
        return;
    }
    float spd = std::min(1.0f, e.animSpd);
    float vol = (e.zombie ? 0.10f : 0.13f) + 0.12f * spd;
    float sc = e.scale > 0.05f ? e.scale : 1.0f;      // big bodies stomp louder and deeper
    audio.playAt(SND_ENEMY_STEP, e.pos + Vec3(0, 0.08f, 0), cameraPos(), cameraRight(), vol * std::min(1.6f, sc), (0.92f + 0.16f * hashf((unsigned)(e.animSteps * 31 + e.netId))) / std::sqrt(sc));
}

void Game::updateEnemies(float dt) {
    if(gameMode==MODE_EXTRACTION) { extractionEnemies(dt); return; }
    // ground slope along each enemy's facing (two cheap grid lookups, every third tick, near the player only): feeds the leg IK foot plant in models.cpp
    static unsigned slopeTick = 0;
    slopeTick++;
    auto sampleSlope = [&](Enemy& e) {
        if (e.alive && e.body.init && length2(e.pos - player.pos) < 35.0f * 35.0f)   // operator foot IK
            bodyGroundFeet(e.body, e.pos, e.yaw, [&](float x, float z) { return groundHeightAt(x, z, 0.1f, e.pos.y, 0.45f); }, dt);
        if (!e.alive || e.passive || (e.netId + slopeTick) % 3u != 0u) return;
        float dx = e.pos.x - player.pos.x, dz = e.pos.z - player.pos.z;
        if (dx * dx + dz * dz > 40.0f * 40.0f) { e.animSlopeT = 0.0f; return; }
        float fx = -std::sin(e.yaw) * 0.30f, fz = -std::cos(e.yaw) * 0.30f;
        float hf = groundHeightAt(e.pos.x + fx, e.pos.z + fz, 0.12f, e.pos.y + 0.5f, 0.5f);
        float hb = groundHeightAt(e.pos.x - fx, e.pos.z - fz, 0.12f, e.pos.y + 0.5f, 0.5f);
        e.animSlopeT = (hf - hb) / 0.60f;
    };
    if (net.active() && !net.isHost()) {
        for (auto& e : enemies) {
            if (!e.alive) e.deathTime += dt;
            e.hitFlash = std::max(0.0f, e.hitFlash - dt);
            e.muzzleFlash = std::max(0.0f, e.muzzleFlash - dt);
            sampleSlope(e);
            enemyAnimUpdate(e, dt, gameTime);
            enemyFootsteps(e);
        }
        return;
    }
    flushPendingSpawns(dt);   // queued zombie spawns, before any loop over enemies [D1]
    if (aiDebug && !aiDbgInit) aiDebugTick(dt);

    for (auto& e : enemies) {
        if (!e.alive) {
            e.deathTime += dt;
            e.hitFlash = std::max(0.0f, e.hitFlash - dt);       // (corpses used to keep the red hit tint forever)
            e.muzzleFlash = 0.0f;
            e.tele = 0.0f;
            continue;
        }
        e.painCd = std::max(0.0f, e.painCd - dt);
        e.legHitT = std::max(0.0f, e.legHitT - dt);
        e.staggerT = std::max(0.0f, e.staggerT - dt);
        e.barkCd = std::max(0.0f, e.barkCd - dt);
        e.alertT = std::max(0.0f, e.alertT - dt);
        e.alertCd = std::max(0.0f, e.alertCd - dt);
        e.hitFlash = std::max(0.0f, e.hitFlash - dt);
        e.muzzleFlash = std::max(0.0f, e.muzzleFlash - dt);

        if(e.coopBotId){zombieCompanionThink(e,dt);continue;}
        if ((e.passive || (demo && !aiDebug)) && (!e.zombie || e.pvpBotId)) {   // infected bots are driven by updatePvpBots
            Vec3 to = player.pos - e.pos;
            if (length2(to) > 0.01f && e.targetId != -2) {          // (targetId -2 = MW4_LINEUP staging: keeps its own yaw)
                float desired = std::atan2(-to.x, -to.z);
                e.yaw = desired;
            }
            e.walkPhase += dt * 0.5f;
            continue;
        }
        if (e.launch.active || e.launch.recover > 0.0f) {     // RPG blast: airborne bodies fly instead of thinking (rpg_game.cpp)
            rpgUpdateEnemyFlight(e, dt);
            if (e.launch.active) { enemyAnimUpdate(e, dt, gameTime); continue; }
        }
        enemyThink(e, dt);
    }

    // soft separation (resolved through moveCircle so nobody is pushed into a wall); the push distance follows the body size,
    // and a coarse 2 m grid keeps big waves from going O(n^2)
    auto separate = [&](size_t i, size_t j) {
        Vec3 d = enemies[j].pos - enemies[i].pos;
        d.y = 0;
        float l = length(d);
        float minDist = clampf(0.95f * 0.5f * (enemies[i].scale + enemies[j].scale), 0.45f, 1.8f);
        if (l > 0.001f && l < minDist) {
            Vec3 push = d / l * ((minDist - l) * 0.5f);
            moveCircle(enemies[i].pos,.34f*std::max(1.f,enemies[i].scale),-push,1.82f*std::max(1.f,enemies[i].scale));
            moveCircle(enemies[j].pos,.34f*std::max(1.f,enemies[j].scale),push,1.82f*std::max(1.f,enemies[j].scale));
        }
    };
    int aliveN = 0;
    for (auto& e : enemies) aliveN += e.alive ? 1 : 0;
    if (aliveN <= 40) {
        for (size_t i = 0; i < enemies.size(); i++) {
            if (!enemies[i].alive) continue;
            for (size_t j = i + 1; j < enemies.size(); j++) if (enemies[j].alive) separate(i, j);
        }
    } else {
        std::unordered_map<long long, std::vector<int>> cells;
        auto key = [](int cx, int cz) { return ((long long)cx << 32) ^ (long long)(unsigned)cz; };
        for (size_t i = 0; i < enemies.size(); i++)
            if (enemies[i].alive) cells[key((int)std::floor(enemies[i].pos.x * 0.5f), (int)std::floor(enemies[i].pos.z * 0.5f))].push_back((int)i);
        for (size_t i = 0; i < enemies.size(); i++) {
            if (!enemies[i].alive) continue;
            int cx = (int)std::floor(enemies[i].pos.x * 0.5f), cz = (int)std::floor(enemies[i].pos.z * 0.5f);
            for (int ox = -1; ox <= 1; ox++) for (int oz = -1; oz <= 1; oz++) {
                auto it = cells.find(key(cx + ox, cz + oz));
                if (it == cells.end()) continue;
                for (int j : it->second) if ((size_t)j > i) separate(i, (size_t)j);
            }
        }
    }
    for (auto& e : enemies) {
        if (!e.alive) continue;
        Vec3 d = e.pos - player.pos;
        d.y = 0;
        float l = length(d);
        if (l < 1.25f && l > 0.001f) moveCircle(e.pos, 0.34f, d / l * (1.25f - l), 1.82f);
        clampToWorld(e.pos);
        settleOnGround(e.pos, 0.34f, dt);

        // an enemy that is hopelessly stuck out of sight gets relocated to a fresh spawn point
        if (!e.passive && e.stuckRun >= 6 && !(demo && !aiDebug)) {
            Vec3 peye = player.pos + Vec3(0, player.eye * 0.92f, 0);
            // zombies frozen in a horde jam are moved even in plain sight, as long as they are not part of the melee ring around the player
            if (!lineOfSight(e.pos + Vec3(0, 1.55f, 0), peye) || flatDist(e.pos, player.pos) > 30.0f || (e.zombie && flatDist(e.pos, player.pos) > 7.0f)) {
                if (aiDebug) logLine("AI relocate e%d from (%.1f,%.1f) after %d stuck events", e.netId, e.pos.x, e.pos.z, e.stuckRun);
                e.pos = aiPickSpawn(16.0f);
                e.path.clear();
                e.stuckRun = 0;
                aiSetState(e, AI_INVESTIGATE);
            }
        }
    }

    enemies.erase(std::remove_if(enemies.begin(), enemies.end(),
        [](const Enemy& e) { return !e.pvpBotId && !e.alive && e.deathTime > 10.0f; }), enemies.end());   // PvP actors survive until their next life / round.
    {   // corpse cap: big waves leave a lot of bodies, drop the oldest beyond 40 (20 in zombie mode)
        const size_t corpseCap = gameMode == MODE_ZOMBIE ? 20 : 40;
        std::vector<int> dead;
        for (size_t i = 0; i < enemies.size(); i++) if (!enemies[i].pvpBotId&&!enemies[i].alive) dead.push_back((int)i);
        if (dead.size() > corpseCap) {
            std::sort(dead.begin(), dead.end(), [&](int a, int b) { return enemies[a].deathTime > enemies[b].deathTime; });   // oldest first
            dead.resize(dead.size() - corpseCap);
            std::sort(dead.begin(), dead.end(), std::greater<int>());
            for (int i : dead) enemies.erase(enemies.begin() + i);                                                           // highest index first
        }
    }

    for (auto& e : enemies) {
        sampleSlope(e);
        enemyAnimUpdate(e, dt, gameTime);
        enemyFootsteps(e);
    }

    if (aiDebug) aiDebugTick(dt);
}

void Game::aiSetState(Enemy& e, int st) {
    if (e.ai == st) return;
    e.ai = st;
    e.aiT = 0;
    e.hideT = 0;
    e.pauseT = 0;
    e.path.clear();
    e.pathIdx = 0;
    e.repathT = rndRange(0.0f, 0.3f);
    e.stuckT = 0;
    e.stuckRef = e.pos;
    if (st == AI_ENGAGE) {
        e.strafeT = rndRange(0.3f, 1.0f);
        e.strafeDir = rnd01() < 0.5f ? -1.0f : 1.0f;
    }
    if (st == AI_CHASE && !e.alerted) aiAlert(e);
}

// First notice of the player: shout + a short startled pause (the enemy stops and looks at the target).
void Game::aiAlert(Enemy& e) {
    if (e.alerted || e.alertCd > 0.0f || e.passive || e.zombie) return;
    e.alerted = true;
    e.alertCd = 12.0f;
    e.alertT = 0.34f * clampf(difficultyReaction, 0.6f, 1.6f);       // D9: startled pause scales with the preset (REGULAR = 1.0 = unchanged)
    audio.playAt(SND_ENEMY_ALERT, e.pos + Vec3(0, 1.6f, 0), cameraPos(), cameraRight(), 0.7f, 0.94f + 0.12f * hashf((unsigned)e.netId));
    e.barkCd = std::max(e.barkCd, 4.0f);
}

// Accelerate toward the wish velocity (flat) and move through the collision world.
// Source-style: quick start (~0.3 s to run speed), quicker stop; speed lost to walls is bled off.
void Game::aiAccelerate(Enemy& e, const Vec3& wish, float dt) {
    const float ACC = 10.5f, DEC = 15.0f;
    Vec3 dv = wish - e.vel;
    dv.y = 0;
    float dl = length(dv);
    float a = length2(wish) > length2(e.vel) ? ACC : DEC;
    float md = a * dt;
    if (dl > md) dv = dv * (md / dl);
    e.vel += dv;
    e.vel.y = 0;
    Vec3 step = e.vel * dt;
    if (length2(step) > 1e-10f) {
        Vec3 before = e.pos;
        const float bodyScale=std::max(1.f,e.scale);
        moveCircle(e.pos, .34f*bodyScale, step, 1.82f*bodyScale);
        Vec3 got = e.pos - before;
        got.y = 0;
        if (aiDebug && length2(got) > 1.0f) {            // debug: a step of a few cm must never move an enemy metres - report the culprit
            logLine("AI EJECT e%d from (%.2f,%.2f,y%.2f) step (%.3f,%.3f) -> (%.2f,%.2f)", e.netId, before.x, before.z, before.y, step.x, step.z, e.pos.x, e.pos.z);
            for (const AABB& b : colliders)
                if (before.x > b.mn.x - 1.0f && before.x < b.mx.x + 1.0f && before.z > b.mn.z - 1.0f && before.z < b.mx.z + 1.0f && b.mx.y > before.y)
                    logLine("    box x[%.2f,%.2f] y[%.2f,%.2f] z[%.2f,%.2f]", b.mn.x, b.mx.x, b.mn.y, b.mx.y, b.mn.z, b.mx.z);
            for (const Ramp& r : ramps) {
                AABB b = r.bounds();
                if (before.x > b.mn.x - 1.0f && before.x < b.mx.x + 1.0f && before.z > b.mn.z - 1.0f && before.z < b.mx.z + 1.0f)
                    logLine("    ramp x[%.2f,%.2f] z[%.2f,%.2f] low %.2f rise %.2f dir %d", b.mn.x, b.mx.x, b.mn.z, b.mx.z, r.pos.y, r.rise, r.dir);
            }
        }
        if (length2(got) > 0.5f * 0.5f + length2(step) * 4.0f) {
            // moveCircle's penetration response can throw a walker a whole box length when its hull grazes an overhang;
            // an enemy step is a few cm, so undo anything absurd and let the stuck logic re-plan
            e.pos = before;
            e.vel = Vec3(0, 0, 0);
            // the hull overlaps something (a slab edge / parapet over the stairs): slide to the nearest spot where it physically fits,
            // preferring the way we wanted to go (the same overlap test moveCircle applies, so the next step is no longer an eject)
            {
                Vec3 want = length2(step) > 1e-10f ? normalize(Vec3(step.x, 0, step.z)) : Vec3(0, 0, 0);
                float bestScore = 1e9f;
                Vec3 bestP;
                bool found = false;
                for (int k = 0; k < 12; k++) {
                    float a = (float)k * (PI / 6.0f);
                    Vec3 dir(std::cos(a), 0, std::sin(a));
                    for (int ri = 0; ri < 3; ri++) {
                        float r = 0.30f + 0.30f * (float)ri;
                        Vec3 p = before + dir * r;
                        float g = groundHeightAt(p.x,p.z,.34f*bodyScale,before.y,STEP_HEIGHT);
                        if (std::fabs(g - before.y) > 0.6f || circleBlocked(p.x,p.z,g,.34f*bodyScale,1.82f*bodyScale,STEP_HEIGHT)) continue;
                        float sc = r - 0.35f * dot(dir, want);
                        if (sc < bestScore) { bestScore = sc; bestP = p; found = true; }
                    }
                }
                if (found) {
                    Vec3 d = bestP - before;
                    d.y = 0;
                    float dl = length(d);
                    float mv = std::min(dl, 0.12f);
                    if (dl > 1e-4f) { e.pos.x = before.x + d.x / dl * mv; e.pos.z = before.z + d.z / dl * mv; }
                }
            }
        } else if (length2(got) < length2(step) * 0.55f) e.vel = got / std::max(dt, 1e-4f);
    }
    e.walkPhase += length(e.vel) * dt * 2.4f;     // legacy counter (render phase is distance-driven in enemyAnimUpdate)
}

// Move one step in direction `dir` (flat) at `speed`; updates heading.
void Game::aiStep(Enemy& e, const Vec3& dirIn, float speed, float dt) {
    Vec3 dir = flatNorm(dirIn);
    if (length2(dir) < 1e-6f) return;
    float sp = speed;
    if (e.alertT > 0.0f) sp = 0.0f;           // startled: freeze and look at the player
    if (e.legHitT > 0.0f) sp *= 0.62f;        // limping after a leg hit
    if (e.staggerT > 0.0f) sp *= 0.55f;       // (guess) staggering after a torso / arm hit
    e.stepped = true;
    aiAccelerate(e, dir * sp, dt);
    e.heading = dir;
    e.curSpd = speed;
}

// Follow an A* path toward `goal`. Returns true once within arriveDist of the goal.
bool Game::aiMoveTo(Enemy& e, const Vec3& goalIn, float speed, float dt, float arriveDist) {
    NavGrid::SweepFn fits;
    if(e.scale>1.05f) {
        const float radius=.34f*e.scale,height=1.82f*e.scale;
        fits=[this,radius,height](const Vec3& a,const Vec3& b) {
            int count=std::max(1,(int)std::ceil(length(b-a)/.2f));float y=a.y;
            for(int i=1;i<=count;i++) {
                Vec3 p=lerp(a,b,(float)i/count);
                if(circleBlocked(p.x,p.z,y,radius,height,STEP_HEIGHT))return false;
                float next=groundHeightAt(p.x,p.z,radius,y,STEP_HEIGHT);
                if(y-next>STEP_HEIGHT)return false;y=next;
            }
            return std::fabs(y-b.y)<.75f;
        };
    }
    Vec3 goal(goalIn.x, goalIn.y, goalIn.z);       // y = surface height of the goal (multi-level nav)
    // arrival counts only on (roughly) the same level: a player on the roof above is not "reached" from the street
    if (flatDist(e.pos, goal) < arriveDist && std::fabs(e.pos.y - goal.y) < 1.4f) {
        e.stuckT = 0;
        e.stuckRef = e.pos;
        return true;
    }

    e.repathT -= dt;
    bool need = e.path.empty() || e.repathT <= 0.0f || flatDist(goal, e.pathGoal) > 3.0f || std::fabs(goal.y - e.pathGoal.y) > 1.0f;
    if (need) {
        std::vector<Vec3> np;
        int expanded = 0;
        bool ok = nav.ready() && nav.findPath(e.pos, goal, np, &expanded,fits);
        // the goal's own surface is not part of our walkable area (over a roof edge / unreachable level): the path only leads to the nearest
        // reachable spot. Remember it, reaching that spot then counts as arrival instead of an endless "stuck" loop under the target
        e.goalLevelMiss = ok && !np.empty() && (nav.lastPathPartial() || std::fabs(np.back().y - goal.y) > 1.4f);
        if (ok) e.path.swap(np);
        else {
            e.path.clear();
            if (fits||std::fabs(goal.y - e.pos.y) > 1.2f) { e.path.push_back(e.pos); e.goalLevelMiss = true; }     // no fitting route: do not walk blindly into an undersized opening
            else { e.path.push_back(goal); e.goalLevelMiss = false; }
        }
        e.pathIdx = 0;
        e.pathGoal = goal;
        e.repathT = rndRange(0.4f, 0.8f);
        e.plans++;
        e.lastPathLen = nav.ready() ? nav.pathLength(e.pos, e.path) : flatDist(e.pos, goal);
        if (aiDebug && (!ok || expanded > 7000 || nav.lastPathPartial())) {
            Vec3 gp(0, 0, 0);
            nav.probe(goal, gp);
            logLine("AI e%d plan %s expanded=%d len=%.1f from (%.1f,%.1f,y%.1f) to (%.1f,%.1f,y%.1f) goalNode y=%.1f", e.netId,
                    ok ? (nav.lastPathPartial() ? "PARTIAL" : "ok") : "FAILED", expanded, e.lastPathLen, e.pos.x, e.pos.z, e.pos.y,
                    goal.x, goal.z, goal.y, gp.y);
        }
    }

    int n = (int)e.path.size();
    if (e.goalLevelMiss && n > 0 && e.pathIdx >= n - 1 && flatDist(e.pos, e.path[n - 1]) < 0.7f) {
        if(goal.y-e.pos.y>1.2f) {
            // Holding below a genuinely unreachable roof is intentional.
            e.stuckT=0;e.stuckRef=e.pos;return true;
        }
        // Reaching the end of a partial route is not reaching a same-floor
        // target. Previously this reset the stuck timer on every frame and
        // bypassed recovery forever in small disconnected cover pockets.
        e.vel=Vec3();e.stuckT+=dt;
        if(e.stuckT>=1.f) {
            e.stuckCount++;e.stuckRun++;noteStuck(e.pos);
            aiUnstick(e,flatNorm(goal-e.pos));
            e.path.clear();e.repathT=0;e.stuckT=0;e.stuckRef=e.pos;
        }
        return false;
    }
    while (e.pathIdx < n) {
        float thr = (e.pathIdx == n - 1) ? 0.35f : 0.5f;
        // a waypoint on a higher step only counts once the enemy has actually climbed to it (it must not skip a tread
        // while still standing at the foot / beside the stairs)
        float wy = e.path[e.pathIdx].y;
        if (flatDist(e.pos, e.path[e.pathIdx]) < thr && e.pos.y >= wy - 0.15f && e.pos.y <= wy + 0.9f) e.pathIdx++;
        else break;
    }
    if (nav.ready() && e.pathIdx + 1 < n && nav.los(e.pos, e.path[e.pathIdx + 1]) && (!fits||fits(e.pos,e.path[e.pathIdx+1]))) e.pathIdx++;
    Vec3 wp = e.pathIdx < n ? e.path[e.pathIdx] : goal;
    Vec3 dir = flatNorm(wp - e.pos);

    const float cmdSpeed = speed;       // the speed we were asked for (the corner / stop easing below must not make the stuck test stricter)
    // ease off before sharp corners and before the final stop (smooth start/stop instead of constant speed)
    {
        float dWp = flatDist(e.pos, wp);
        float k = 1.0f;
        if (e.pathIdx + 1 < n) {
            Vec3 nextDir = flatNorm(e.path[e.pathIdx + 1] - wp);
            float cosA = dot(dir, nextDir);
            float minK = 0.55f + 0.45f * (cosA + 1.0f) * 0.5f;
            k = lerpf(minK, 1.0f, smoothstepf(0.3f, 2.2f, dWp));
        } else {
            float dEnd = flatDist(e.pos, goal);
            k = lerpf(0.62f, 1.0f, smoothstepf(arriveDist, arriveDist + 2.6f, dEnd));
        }
        speed *= k;
    }

    // separation steering
    Vec3 sep(0, 0, 0);
    for (const Enemy& o : enemies) {
        if (&o == &e || !o.alive) continue;
        float dx = e.pos.x - o.pos.x, dz = e.pos.z - o.pos.z;
        float d2 = dx * dx + dz * dz;
        if (d2 < 1.6f * 1.6f && d2 > 1e-6f) {
            float d = std::sqrt(d2);
            float w = (1.6f - d) / 1.6f;
            sep += Vec3(dx / d, 0, dz / d) * w;
        }
    }
    // A dense ring of allies must not cancel a chaser's forward intent. Keep
    // lateral separation, but bound the backwards force near melee range.
    bool pressing=e.zombie&&flatDist(e.pos,goal)<8.f;
    Vec3 steering=sep*(pressing?.25f:.9f);
    if(pressing) {float opposing=dot(steering,dir);if(opposing<-.6f)steering+=dir*(-.6f-opposing);}
    dir=flatNorm(dir+steering);
    if (e.jitterT > 0.0f) {
        e.jitterT -= dt;
        dir = flatNorm(dir * 0.5f + e.jitterDir);
    }
    // When the melee ring is full, search around it instead of oscillating in
    // place behind the front row. Only use this on the same floor with clear LOS.
    if(pressing&&e.stuckRun>0&&flatDist(e.pos,goal)>3.5f&&std::fabs(goal.y-e.pos.y)<.6f&&lineOfSight(e.pos+Vec3(0,1,0),goal+Vec3(0,1,0))) {
        Vec3 inward=flatNorm(goal-e.pos),around(-inward.z,0,inward.x);
        dir=flatNorm(inward*.35f+around);
    }
    if (length2(dir) < 1e-6f) dir = flatNorm(wp - e.pos);

    aiStep(e, dir, speed, dt);

    // anti-stuck: no progress for 1s -> replan with a sideways nudge
    e.stuckT += dt;
    if (e.stuckT >= 1.0f) {
        float moved = flatDist(e.pos, e.stuckRef);
        // a walker on a straight run that only jostles inside a crowd (many small moves, no net progress toward the goal) is stuck too
        if (n <= 1 && moved >= cmdSpeed * 0.17f && flatDist(e.stuckRef, goal) > 3.5f && flatDist(e.stuckRef, goal) - flatDist(e.pos, goal) < cmdSpeed * 0.1f) moved = 0.0f;
        if (moved < cmdSpeed * 0.17f) {
            Vec3 perp(-dir.z, 0, dir.x);
            float sgn = rnd01() < 0.5f ? 1.0f : -1.0f;
            if (nav.ready()) {          // sidestep toward the side that is open (not into the wall / railing that probably stopped us)
                bool a = nav.blockedAt(e.pos.x + perp.x * 0.7f * sgn, e.pos.z + perp.z * 0.7f * sgn, e.pos.y);
                bool b = nav.blockedAt(e.pos.x - perp.x * 0.7f * sgn, e.pos.z - perp.z * 0.7f * sgn, e.pos.y);
                if (a && !b) sgn = -sgn;
            }
            // squeezed by a squad mate on a narrow stair / doorway: that is traffic, not a stuck walker (the first two times)
            bool traffic = false;
            for (const Enemy& o : enemies) {
                if (&o == &e || !o.alive || std::fabs(o.pos.y - e.pos.y) > 1.0f) continue;
                Vec3 od(o.pos.x - e.pos.x, 0, o.pos.z - e.pos.z);
                float ol = length(od);
                if (ol < 1.15f && ol > 1e-4f && dot(od / ol, dir) > 0.3f) { traffic = true; break; }
            }
            if (traffic && e.allyBlock < 2) {
                e.allyBlock++;
                e.jitterDir = perp * sgn;
                e.jitterT = 0.5f;
                e.repathT = 0;
            } else {
            e.allyBlock = 0;
            e.stuckCount++;
            e.stuckRun++;
            noteStuck(e.pos);
            e.repathT = 0;
            e.jitterDir = perp * sgn;
            e.jitterT = 0.6f;
            if (nav.ready() && nav.blockedAt(e.pos.x, e.pos.z, e.pos.y)) {
                Vec3 f;
                if (nav.nearestFree(e.pos, f, 4)) { e.pos.x = f.x; e.pos.z = f.z; }
            }
            aiUnstick(e, dir);
            if (aiDebug) {
                logLine("AI STUCK e%d state=%s at (%.2f,%.2f) y=%.2f goal (%.1f,%.1f,y%.1f) count=%d run=%d wp=(%.2f,%.2f,y%.2f) %d/%d moved=%.2f", e.netId, AI_NAMES[e.ai],
                        e.pos.x, e.pos.z, e.pos.y, goal.x, goal.z, goal.y, e.stuckCount, e.stuckRun, wp.x, wp.z, wp.y, e.pathIdx, n, moved);
                { Vec3 gp(0, 0, 0); nav.probe(goal, gp); logLine("     goal snaps to nav surface y=%.2f", gp.y); }
                for (int pi = std::max(0, e.pathIdx - 1); pi < std::min(n, e.pathIdx + 3); pi++)
                    logLine("     path[%d] = (%.2f, %.2f, y%.2f)", pi, e.path[pi].x, e.path[pi].z, e.path[pi].y);
            }
            e.path.clear();
            }
        } else if (moved > cmdSpeed * 0.4f) {
            e.stuckRun = 0;
            e.allyBlock = 0;
        }
        e.stuckRef = e.pos;
        e.stuckT = 0;
    }
    return false;
}

// Choose a covered cell near the enemy (hidden from the threat's eye). On success the enemy
// has a path to it in e.path / e.coverPos.
bool Game::aiFindCover(Enemy& e, const Vec3& threatPos, const Vec3& threatEye, bool retreat) {
    if (!nav.ready()) return false;
    float R = retreat ? 18.0f : 12.0f;
    float curDP = flatDist(e.pos, threatPos);
    struct Cand { float score; Vec3 p; float dE; };
    Cand best[3];
    int nb = 0;
    for (int i = 0; i < 56; i++) {
        Vec3 c;
        if (!nav.randomFreeNear(e.pos, R, c)) continue;
        float dE = flatDist(e.pos, c), dP = flatDist(threatPos, c);
        if (dE < 1.0f || dP < 4.0f) continue;
        if (std::fabs(c.y - e.pos.y) > 1.2f) continue;     // stay on this level
        if (lineOfSight(c + Vec3(0, 1.55f, 0), threatEye)) continue;
        float score;
        if (retreat) {
            if (dP < curDP - 1.0f) continue;
            score = dE * 0.4f - dP * 0.8f;
        } else {
            score = dE + std::max(0.0f, curDP - dP) * 0.9f;
        }
        Cand cd{score, c, dE};
        int pos = nb;
        while (pos > 0 && best[pos - 1].score > cd.score) pos--;
        if (pos >= 3) continue;
        for (int k = std::min(nb, 2); k > pos; k--) best[k] = best[k - 1];
        best[pos] = cd;
        if (nb < 3) nb++;
    }
    for (int i = 0; i < nb; i++) {
        std::vector<Vec3> np;
        if (!nav.findPath(e.pos, best[i].p, np) || nav.lastPathPartial()) continue;      // (a partial path ends somewhere else: e.g. a room that is walled off from these stairs)
        float L = nav.pathLength(e.pos, np);
        if (L > best[i].dE * 2.2f + 6.0f) continue;
        e.coverPos = best[i].p;
        e.hasCover = true;
        e.path.swap(np);
        e.pathIdx = 0;
        e.pathGoal = best[i].p;
        e.repathT = rndRange(0.5f, 0.9f);
        return true;
    }
    return false;
}

// Player gunshots / explosions alert enemies within `radius` (muffled by walls).
void Game::alertEnemies(const Vec3& pos, float radius) {
    if (net.active() && !net.isHost()) return;
    for (auto& e : enemies) {
        if (!e.alive || e.passive || (demo && !aiDebug)) continue;
        float dist = flatDist(e.pos, pos);
        if (dist > radius) continue;
        bool open = lineOfSight(e.pos + Vec3(0, 1.5f, 0), pos);
        if (!open && dist > radius * 0.6f) continue;
        e.hearT = 4.0f;
        if (!e.hadLos) {
            float err = 1.5f + dist * 0.08f;
            // surface height of the noise: the player's feet when the shot came from the player, else the sound's own height
            float fy = flatDist(pos, player.pos) < 0.6f ? player.pos.y : std::max(0.0f, pos.y - 0.2f);
            e.lastSeen = snapNoisy(nav, Vec3(pos.x, fy, pos.z), err, err);
            if (e.ai == AI_PATROL || (e.ai == AI_INVESTIGATE && e.aiT > 1.0f)) {
                aiSetState(e, AI_INVESTIGATE);
            }
            if (e.ai == AI_INVESTIGATE) e.repathT = 0;
        }
    }
}

void Game::enemyThink(Enemy& e, float dt) {
    e.stepped = false;
    if (e.stunT > 0.0f) {                 // shock charge: no movement, no aiming, no fire
        e.stunT = std::max(0.0f, e.stunT - dt);
        e.aiT += dt;
        if (!e.stepped) aiAccelerate(e, Vec3(0, 0, 0), dt);
        return;
    }
    if (e.zombie) {
        zombieThink(e, dt);
        if (!e.stepped) aiAccelerate(e, Vec3(0, 0, 0), dt);       // coast to a stop instead of freezing
        return;
    }
    Vec3 eye = e.pos + Vec3(0, 1.55f * (e.scale > 0.05f ? e.scale : 1.0f), 0);
    Vec3 ppos = player.pos;
    Vec3 peye;
    Vec3 pvel = player.vel;
    float chestH = 0;
    bool localTarget = true;
    e.targetId = -1;
    if (net.active() && net.isHost()) {
        float best = (player.health > 0.0f) ? length2(player.pos - e.pos) : 1.0e9f;
        for (auto& np : net.players()) {
            if (np.local || !np.alive) continue;
            float d2 = length2(Vec3(np.x, 0, np.z) - e.pos);
            if (d2 < best) {
                best = d2;
                e.targetId = np.id;
                ppos = Vec3(np.x, np.y, np.z);
                pvel = Vec3(0, 0, 0);
                localTarget = false;
            }
        }
    }
    {   // sight and aim points follow the target's stance
        const int tid = localTarget ? pvpLocalId() : e.targetId;
        peye = actorPoint(tid, ppos, AP_HEAD);
        chestH = actorPoint(tid, ppos, AP_CHEST).y - ppos.y;
    }
    Vec3 to = ppos - e.pos;
    to.y = 0;
    float dist = length(to);
    bool playing = state == ST_PLAY;
    float hspeed = std::sqrt(pvel.x * pvel.x + pvel.z * pvel.z);

    e.aiT += dt;
    e.sinceFire += dt;
    e.coverCheckT -= dt;
    e.flankCd -= dt;
    e.peekT -= dt;
    e.hurtT = std::max(0.0f, e.hurtT - dt);
    e.curSpd = 0;

    bool los = dist < (e.type == ET_SNIPER ? 130.0f : 75.0f) && e.blindT <= 0.0f && lineOfSight(eye, peye);     // blindT: flashbang (B11)

    // --- damage reaction ---
    if (e.lastHp > e.maxHealth + 0.5f || e.lastHp <= 0.0f) e.lastHp = e.health;
    if (e.health < e.lastHp - 0.01f) {
        e.hurtT = 1.2f;
        e.hearT = 3.0f;
        e.coverCheckT = 0.0f;
        if (!los) e.lastSeen = snapNoisy(nav, ppos, 2.5f, 2.5f);
        if (e.ai == AI_PATROL) aiSetState(e, AI_INVESTIGATE);
    }
    e.lastHp = e.health;

    // --- perception ---
    Vec3 prevSeen = e.lastSeen;
    if (los) {
        if (!e.hadLos) {
            float base = rndRange(0.22f, 0.5f) * difficultyReaction;
            if (e.lostT < 1.2f) base *= 0.35f;
            if (localTarget) {
                if (player.crouched && hspeed < 1.0f) base *= 1.0f + clampf(dist / 25.0f, 0.0f, 1.0f) * 0.8f;
                else if (player.sprinting) base *= 0.7f;
            }
            e.reaction = std::max(0.0f, base);
            e.aimPos = Vec3(prevSeen.x, ppos.y + chestH, prevSeen.z);
            if (e.ai == AI_PATROL || e.ai == AI_INVESTIGATE) aiAlert(e);    // first notice: shout + startled pause
        }
        e.lastSeen = ppos;
        e.reaction = std::max(0.0f, e.reaction - dt);
        e.losT += dt;
        e.lostT = 0;
        e.intelT = 0;
        e.lastLosDist = dist;
    } else {
        e.losT = 0;
        e.lostT += dt;
        e.reaction = std::max(e.reaction, 0.2f);
        if (e.lostT > 10.0f) e.alerted = false;
    }
    e.hadLos = los;

    // aim tracks the target with a lag that depends on difficulty -> moving players are harder to hit
    {
        Vec3 tgt(ppos.x, ppos.y + chestH, ppos.z);
        if (los) {
            float rate = std::max(1.5f, difficultyAim * e.accuracy);
            e.aimPos += (tgt - e.aimPos) * std::min(1.0f, rate * dt);
        }
    }

    // --- hearing: footsteps ---
    if (!los && localTarget && playing) {
        bool loud = dist < aiFootstepNoise(player.sprinting, player.crouched, hspeed);      // D6 (same numbers as before: 16 m sprinting, 8 m fast walk)
        if (loud) {
            e.lastSeen = snapNoisy(nav, ppos, 1.5f, 1.5f);
            e.hearT = std::max(e.hearT, 1.0f);
            if (e.ai == AI_PATROL) aiSetState(e, AI_INVESTIGATE);
        }
    }
    // --- radio / squad intel leak so waves never stall ---
    if (!los && e.hearT <= 0.0f) {
        e.intelT += dt;
        if (e.intelT > 8.0f + e.seed * 0.4f) {
            e.intelT = 0;
            e.lastSeen = snapNoisy(nav, ppos, 6.0f, 6.0f);
            if (e.ai == AI_PATROL) aiSetState(e, AI_INVESTIGATE);
        }
    } else if (los) {
        e.intelT = 0;
    }
    e.hearT = std::max(0.0f, e.hearT - dt);

    float healthFrac = e.health / std::max(1.0f, e.maxHealth);
    bool canAct = los && e.reaction <= 0.0f;
    bool allowFire = false;
    float fireMul = 1.0f;
    bool lookAtTarget = los;

    auto tryFlank = [&]() -> bool {
        if (!nav.ready()) return false;
        Vec3 u = flatNorm(to);
        e.flankSide = rnd01() < 0.5f ? -1.0f : 1.0f;
        Vec3 perp(-u.z * e.flankSide, 0, u.x * e.flankSide);
        Vec3 fp = ppos + perp * rndRange(8.0f, 12.0f) + u * rndRange(-2.0f, 3.0f);
        fp.x = clampf(fp.x, -33.0f, 33.0f);
        fp.z = clampf(fp.z, -33.0f, 33.0f);
        Vec3 snapped;
        if (!nav.nearestFree(fp, snapped, 8)) return false;
        std::vector<Vec3> np;
        if (!nav.findPath(e.pos, snapped, np) || nav.lastPathPartial()) return false;
        if (nav.pathLength(e.pos, np) > dist * 2.6f + 20.0f) return false;
        aiSetState(e, AI_FLANK);
        enemyBark(e, BARK_FLANK);
        e.flankPos = snapped;
        e.path.swap(np);
        e.pathIdx = 0;
        e.pathGoal = snapped;
        e.repathT = rndRange(0.4f, 0.8f);
        return true;
    };
    auto commit = [&]() {
        if (e.role == 1 && dist > 18.0f && e.flankCd <= 0.0f) {
            e.flankCd = rndRange(8.0f, 14.0f);
            if (tryFlank()) return;
        }
        aiSetState(e, dist <= e.pref * 1.1f ? AI_ENGAGE : AI_CHASE);
    };
    auto takeCover = [&](bool retreat) -> bool {
        if (e.type == ET_BOSS || !aiFindCover(e, ppos, peye, retreat)) return false;
        Vec3 keep = e.coverPos;
        std::vector<Vec3> kp; kp.swap(e.path);
        int ki = e.pathIdx;
        float pg = e.repathT;
        aiSetState(e, retreat ? AI_RETREAT : AI_TAKE_COVER);
        e.coverPos = keep;
        e.path.swap(kp);
        e.pathIdx = ki;
        e.pathGoal = keep;
        e.repathT = pg;
        return true;
    };
    auto tryRetreat = [&]() -> bool {
        if (e.type == ET_BOSS || e.retreats >= 2 || healthFrac >= 0.3f) return false;
        e.retreats++;
        if (rnd01() > clampf(0.35f + 0.5f * difficultyTactics, 0.0f, 1.0f)) return false;
        return takeCover(true);
    };

    // type behaviour (sniper laser, rusher knife, medic, boss attacks): may take over the movement of this tick
    bool typeHandled = false;
    if (e.type != ET_RIFLEMAN) {
        EnemyCtx ctx;
        ctx.los = los; ctx.canAct = canAct; ctx.localTarget = localTarget; ctx.dist = dist; ctx.chestH = chestH;
        ctx.ppos = ppos; ctx.peye = peye; ctx.to = to;
        ctx.allowFire = allowFire; ctx.fireMul = fireMul; ctx.lookAtTarget = lookAtTarget;
        typeHandled = enemyTypeThink(e, dt, ctx);
        if (typeHandled) { allowFire = ctx.allowFire; fireMul = ctx.fireMul; lookAtTarget = ctx.lookAtTarget; }
        else if (ctx.lookAtTarget) lookAtTarget = true;
    }

    if (!typeHandled && !e.zombie) {      // soldier grenade throws + stand-still-in-the-open rule (enemy_grenade.cpp)
        extern bool enemyGrenadeThink(Game&, Enemy&, float, bool, bool, float, const Vec3&, const Vec3&);
        if (enemyGrenadeThink(*this, e, dt, los, localTarget, dist, ppos, peye)) { typeHandled = true; lookAtTarget = true; }
    }
    if (!typeHandled) switch (e.ai) {
    case AI_PATROL: {
        if (canAct) { commit(); break; }
        e.wanderT -= dt;
        if (e.wanderT <= 0.0f) {
            Vec3 u = flatNorm(to);
            Vec3 c = e.pos + u * rndRange(3.0f, 9.0f) + Vec3(rndRange(-4.0f, 4.0f), 0, rndRange(-4.0f, 4.0f));
            Vec3 snapped;
            if (nav.ready() && nav.nearestFree(c, snapped, 6)) e.flankPos = snapped;   // flankPos doubles as the wander goal
            else e.flankPos = c;
            e.wanderT = rndRange(3.0f, 6.0f);
            e.path.clear();
        }
        if (aiMoveTo(e, e.flankPos, e.speed * 0.6f, dt, 0.8f)) e.wanderT = std::min(e.wanderT, 0.4f);
        lookAtTarget = false;
        break;
    }
    case AI_INVESTIGATE: {
        if (canAct) { commit(); break; }
        bool arrived = aiMoveTo(e, e.lastSeen, e.speed * 0.9f, dt, 1.2f);
        if (arrived) {
            e.hideT += dt;                       // dwell counter
            if (e.hideT > 1.0f) aiSetState(e, AI_PATROL);
        }
        lookAtTarget = false;
        break;
    }
    case AI_CHASE: {
        Vec3 goal = los ? ppos : e.lastSeen;
        if (los && canAct) {
            if (tryRetreat()) break;
            if (dist <= e.pref * 1.1f) { aiSetState(e, AI_ENGAGE); break; }
            if (e.role == 1 && dist > 18.0f && e.flankCd <= 0.0f) {
                e.flankCd = rndRange(8.0f, 14.0f);
                if (tryFlank()) break;
            }
        }
        bool arrived = aiMoveTo(e, goal, e.speed * (los ? 1.0f : 1.15f), dt, los ? std::max(2.0f, e.pref * 0.7f) : 1.0f);
        if (arrived && !los) { aiSetState(e, AI_INVESTIGATE); break; }
        if (arrived && los) { aiSetState(e, AI_ENGAGE); break; }
        if (canAct && dist < 36.0f) { allowFire = true; fireMul = 1.7f; }
        break;
    }
    case AI_ENGAGE: {
        if (!los && e.lostT > 0.7f) { aiSetState(e, AI_CHASE); break; }
        if (dist > e.pref * 1.5f + 3.0f) { aiSetState(e, AI_CHASE); break; }
        if (e.coverCheckT <= 0.0f) {
            e.coverCheckT = rndRange(1.5f, 3.0f);
            if (tryRetreat()) break;
            float p = (e.role == 2 ? 0.55f : 0.18f) * difficultyTactics;
            if (e.hurtT > 0.0f) p += 0.25f * difficultyTactics;
            if (e.peekT > 0.0f) p = 0.0f;
            if (rnd01() < p && takeCover(false)) break;
        }
        Vec3 n = flatNorm(to);
        Vec3 side(-n.z * e.strafeDir, 0, n.x * e.strafeDir);
        Vec3 mv(0, 0, 0);
        if (e.pauseT > 0.0f) {
            e.pauseT -= dt;
        } else {
            e.strafeT -= dt;
            if (e.strafeT <= 0.0f) {
                e.strafeT = rndRange(0.5f, 1.6f);
                float r = rnd01();
                if (r < 0.3f) e.pauseT = rndRange(0.3f, 0.9f);
                else if (r < 0.8f) e.strafeDir = -e.strafeDir;
            }
            mv = side * 0.55f;
        }
        if (dist < 6.0f) mv = mv * 0.5f - n * 0.9f;
        else if (dist > e.pref * 1.15f) mv += n * 0.6f;
        if (length2(mv) > 1e-4f) {
            Vec3 nm = flatNorm(mv);
            if (nav.ready() && (nav.blockedAt(e.pos.x + nm.x * 0.9f, e.pos.z + nm.z * 0.9f, e.pos.y))) {
                e.strafeDir = -e.strafeDir;
                mv = Vec3(-side.x, 0, -side.z) * 0.55f;
                nm = flatNorm(mv);
                if (nav.blockedAt(e.pos.x + nm.x * 0.9f, e.pos.z + nm.z * 0.9f, e.pos.y)) mv = Vec3(0, 0, 0);
            }
            if (length2(mv) > 1e-4f) aiStep(e, mv, e.speed * std::min(1.0f, length(mv)) * 0.9f, dt);
        }
        lookAtTarget = true;
        allowFire = canAct;
        break;
    }
    case AI_TAKE_COVER:
    case AI_RETREAT: {
        bool retreat = e.ai == AI_RETREAT;
        if (e.aiT > 9.0f) { aiSetState(e, AI_CHASE); break; }
        bool arrived = aiMoveTo(e, e.coverPos, e.speed * (retreat ? 1.2f : 1.15f), dt, 0.5f);
        if (arrived) {
            aiSetState(e, AI_HIDE);
            e.hideT = retreat ? rndRange(3.0f, 5.0f) : rndRange(1.2f, 2.8f);
            break;
        }
        if (canAct && dist < 30.0f && !retreat) { allowFire = true; fireMul = 2.4f; }
        break;
    }
    case AI_HIDE: {
        lookAtTarget = true;
        if (los && e.aiT > 0.35f) {                // cover compromised
            if (e.coverCheckT <= 0.0f) {
                e.coverCheckT = rndRange(1.5f, 2.5f);
                if (takeCover(false)) break;
            }
            aiSetState(e, AI_ENGAGE);
            e.peekT = rndRange(1.5f, 2.5f);
            break;
        }
        e.hideT -= dt;
        if (e.hideT <= 0.0f) {                     // pop out
            e.peekT = rndRange(2.2f, 3.8f);
            e.lastSeen = snapNoisy(nav, ppos, 3.0f, 3.0f);      // (y used to be 0: a player on a roof sent the pop-out to the ground below)
            aiSetState(e, AI_CHASE);
        }
        break;
    }
    case AI_FLANK: {
        if (e.aiT > 14.0f) { aiSetState(e, AI_CHASE); break; }
        if (canAct && dist < std::min(e.pref, 14.0f)) { aiSetState(e, AI_ENGAGE); break; }
        bool arrived = aiMoveTo(e, e.flankPos, e.speed * 1.1f, dt, 1.0f);
        if (arrived) { aiSetState(e, AI_CHASE); break; }
        if (canAct && dist < 26.0f) { allowFire = true; fireMul = 1.8f; }
        break;
    }
    default:
        aiSetState(e, AI_INVESTIGATE);
        break;
    }

    // --- facing ---
    Vec3 face(0, 0, 0);
    bool aimTurn = lookAtTarget || e.hearT > 2.0f || e.alertT > 0.0f;
    if (aimTurn) face = to;
    else if (e.curSpd > 0.0f) face = e.heading;
    if (length2(face) > 0.01f) {
        float desired = std::atan2(-face.x, -face.z);
        float d = desired - e.yaw;
        while (d > PI) d -= 2.0f * PI;
        while (d < -PI) d += 2.0f * PI;
        // limited angular speed: aiming turns are brisk, body turns while running have a real turn radius
        float spd = length(e.vel);
        float rate = aimTurn ? 6.0f : lerpf(8.0f, 4.4f, clampf(spd / 3.5f, 0.0f, 1.0f));
        float step = dt * rate;
        e.yaw += clampf(d, -step, step);
    }
    if (!e.stepped) aiAccelerate(e, Vec3(0, 0, 0), dt);     // no move command this tick: ease to a stop

    // --- shooting ---
    e.spreadMul = fireMul;
    const EnemyTypeDef& td = enemyTypeDef(e.type);          // per type burst / range numbers (RIFLEMAN = the original 2-4 rounds, 0.10 s apart, 1.0-1.9 s pause, 48 m)
    const bool bursts = e.type != ET_SNIPER && e.type != ET_BOSS && e.type != ET_RUSHER;   // those three only use telegraphed attacks / melee
    if (bursts && allowFire && los && dist < td.range && e.reaction <= 0.0f && playing) {
        if (e.burstLeft > 0) {
            e.burstTimer -= dt;
            if (e.burstTimer <= 0.0f) {
                enemyShoot(e);
                e.burstLeft--;
                e.burstTimer = td.burstGap;
                e.sinceFire = 0;
                if (e.burstLeft == 0 && rnd01() < 0.15f) { enemyBark(e, BARK_RELOAD); if (e.animReloadT <= 0.0f && e.type != ET_RUSHER) e.animReloadT = 1.5f; }      // (guess) flavor only, enemies have no magazines
            }
        } else {
            e.fireTimer -= dt;
            if (e.fireTimer <= 0.0f) {
                e.burstLeft = td.burstMin + (int)(rnd01() * (float)td.burstVar);
                e.burstTimer = 0.0f;
                e.fireTimer = rndRange(td.fireMin, td.fireMax) * difficultyReaction * (fireMul > 1.2f ? 1.4f : 1.0f);
            }
        }
    } else {
        e.burstLeft = 0;
        e.fireTimer = std::min(e.fireTimer, 0.9f);
    }

    clampToWorld(e.pos);
    settleOnGround(e.pos, 0.34f, dt);
}

void Game::enemyShoot(Enemy& e) {
    Vec3 f(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    Vec3 r(std::cos(e.yaw), 0, -std::sin(e.yaw));
    const EnemyTypeDef& td = enemyTypeDef(e.type);
    const float sc = e.scale > 0.05f ? e.scale : 1.0f;
    Vec3 muzzle = e.pos + Vec3(0, 1.30f * sc, 0) + f * (0.48f * sc) + r * (0.16f * sc);     // where the bullet starts (inside the body envelope: no shots through corners)
    Vec3 visMuzzle = enemyMuzzleWorld(e, gameTime);                                          // where the gun barrel really is (tracer / flash)
    if (length2(visMuzzle - muzzle) > 4.0f) visMuzzle = muzzle;
    Vec3 ppos = player.pos;
    if (e.targetId >= 0) {
        NetPlayer* tp = net.findById(e.targetId);
        if (tp) ppos = Vec3(tp->x, tp->y, tp->z);
        else e.targetId = -1;
    }
    Vec3 target = actorPoint(e.targetId >= 0 ? e.targetId : pvpLocalId(), ppos, AP_CHEST);
    if (length2(e.aimPos) > 0.01f) target = e.aimPos;      // lagged aim point (see enemyThink)
    Vec3 dir = normalize(target - muzzle);
    float aimDist = length(target - muzzle);

    // accuracy: difficulty, state (run-and-gun), time on target, player stance / distance
    float m = e.spreadMul;
    if (e.type == ET_SNIPER) {
        m = 0.08f;                                  // laser shot: it goes exactly where the line was frozen
    } else {
        if (e.losT < 0.8f) m *= 1.6f;
        if (e.targetId < 0) {
            if (player.sprinting) m *= 1.3f;
            if (player.crouched) m *= 1.25f;
            if (adsT > 0.5f) m *= 1.15f;
        }
        m *= 1.0f + aimDist / 80.0f;
    }
    float spread = deg2rad(1.4f) * m * td.spread * difficultySpread / std::max(0.5f, e.accuracy);
    float a = rnd01() * 2.0f * PI;
    float rad = std::sqrt(rnd01()) * spread;
    Vec3 up = normalize(cross(r, f));
    dir = normalize(dir + r * (std::cos(a) * rad) + up * (std::sin(a) * rad));

    float range = std::max(90.0f, td.range + 10.0f);
    float wt = 0;
    Vec3 wn;
    bool wh = rayBallistic(muzzle, dir, range, wt, wn);
    float maxT = wh ? wt : range;

    PlayerHit ph;
    if (e.targetId < 0) ph = rayPlayer(muzzle, dir, maxT);
    float emplacementT=0;
    const int emplacement=sentryRay(muzzle,dir,std::min(maxT,ph.hit?ph.t:length(ppos-muzzle)),emplacementT);
    Vec3 end;
    if(emplacement) {
        end=muzzle+dir*emplacementT;
        const float dmg=(5.2f+std::min(wave*.45f,6.f))*difficultyDamage*td.dmg;
        sentryApply(emplacement,dmg,-1);addImpact(end,-dir,false);
    } else if (e.targetId >= 0) {
        float dmg = (5.2f + std::min(wave * 0.45f, 6.0f)) * rndRange(0.82f, 1.18f) * difficultyDamage * td.dmg;
        NetPlayer* tp = net.findById(e.targetId);
        if (tp && lineOfSight(muzzle, actorPoint(e.targetId, ppos, AP_CENTRE))) {
            net.damageClient(e.targetId, dmg, e.pos.x, e.pos.z);
            end = muzzle + dir * length(ppos - muzzle);
            addImpact(end, normalize(muzzle - end), true);
        } else {
            end = muzzle + dir * range;
        }
    } else if (ph.hit) {
        end = muzzle + dir * ph.t;
        float dmg = (5.2f + std::min(wave * 0.45f, 6.0f)) * rndRange(0.82f, 1.18f) * difficultyDamage * td.dmg;
        damagePlayer(dmg, e.pos);
        addImpact(end, normalize(muzzle - end), true);
    } else if (wh) {
        end = muzzle + dir * wt;
        addImpact(end, wn, false);
    } else {
        end = muzzle + dir * range;
    }

    addMuzzleFlash(visMuzzle, dir);
    addTracer(visMuzzle, end, 0.012f);
    e.muzzleFlash = e.type == ET_SNIPER ? 0.12f : 0.07f;
    audio.playAt(td.shotSnd, muzzle, cameraPos(), cameraRight(), td.shotVol, td.shotPitch);
    if (e.targetId < 0 && !ph.hit) {      // near miss: bullet whiz at the closest point to the player's head (rate limited)
        static float lastWhizT = -9.0f;
        Vec3 head = cameraPos(), sd = end - muzzle;
        float sl2 = length2(sd), tw = sl2 > 1e-4f ? clampf(dot(head - muzzle, sd) / sl2, 0.0f, 1.0f) : 0.0f;
        Vec3 cp = muzzle + sd * tw;
        float cd = length(cp - head);
        if (cd < 2.5f && tw > 0.03f && tw < 0.999f && gameTime - lastWhizT > 0.12f) {
            lastWhizT = gameTime;
            audio.playAt(SND_WHIZ, cp, head, cameraRight(), 0.95f * (1.0f - cd / 3.0f), 0.92f + 0.2f * rnd01());
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Hit / death reactions (called from damageEnemy). Directions are relative to the shooter = the player's camera.
// ---------------------------------------------------------------------------------------------
static void localPushDir(const Enemy& e, const Vec3& from, const Vec3& hitPos, float& bx, float& bz) {
    Vec3 tv = hitPos - from;
    tv.y = 0;
    float l = length(tv);
    if (l < 0.01f) { bx = 0; bz = 1; return; }
    tv = tv / l;
    Vec3 f(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    Vec3 r(std::cos(e.yaw), 0, -std::sin(e.yaw));
    bx = dot(tv, r);          // bullet travel along the enemy's right
    bz = -dot(tv, f);         // bullet travel toward the enemy's back (+ = shot from the front)
}

void Game::enemyHitReact(Enemy& e, float dmg, bool head, const Vec3& hitPos) {
    float bx, bz;
    localPushDir(e, cameraPos(), hitPos, bx, bz);
    e.flinchDir = std::atan2(bx, bz);
    e.flinch = head ? 1.0f : clampf(0.45f + dmg / 70.0f, 0.45f, 1.0f);
    const float heft = e.scale > 1.3f ? 0.30f : (e.scale > 1.05f ? 0.60f : 1.0f);      // big bodies barely flinch
    e.flinch *= heft;
    float hy = hitPos.y - e.pos.y;
    // D2 body part: head / leg / arm (outside the torso width) / torso; each has its own reaction
    const float sc = e.scale > 0.05f ? e.scale : 1.0f;
    Vec3 rgt(std::cos(e.yaw), 0, -std::sin(e.yaw));
    float lat = std::fabs(dot(hitPos - e.pos, rgt));
    int part = head ? 1 : (hy < 0.85f * sc ? 4 : (lat > 0.27f * sc ? 3 : 2));
    e.hitPart = part;
    if (part == 1) e.headSnap = 1.0f;
    else if (part == 4) e.legHitT = std::max(e.legHitT, 1.5f);           // leg hit: slowed + limp
    else if (part == 2) e.staggerT = std::max(e.staggerT, 0.40f * heft); // torso: stagger (slow + deeper flinch blend)
    else e.staggerT = std::max(e.staggerT, 0.20f * heft);                // arm: brief stagger
    // small stagger impulse along the bullet direction
    Vec3 f(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    Vec3 r(std::cos(e.yaw), 0, -std::sin(e.yaw));
    float push = clampf(dmg / 40.0f, 0.3f, 1.2f) * heft;
    e.vel += (r * bx - f * bz) * push;
    e.vel.y = 0;
    if (e.painCd <= 0.0f && !e.passive) {
        e.painCd = 0.5f + 0.3f * rnd01();
        audio.playAt(SND_ENEMY_PAIN, e.pos + Vec3(0, 1.5f, 0), cameraPos(), cameraRight(), 0.62f, 0.93f + 0.14f * rnd01());
    }
}

void Game::enemyDeathReact(Enemy& e, bool head, const Vec3& hitPos) {
    float bx, bz;
    localPushDir(e, cameraPos(), hitPos, bx, bz);
    bool frontal = bz > 0.35f, rear = bz < -0.35f;
    // D3: the body is thrown a little along the killing blow (more for a shotgun), only into free space
    {
        Vec3 bd = hitPos - cameraPos();
        bd.y = 0;
        if (length2(bd) > 1e-4f && !e.zombie) {
            bd = normalize(bd);
            float slide = (curWeapon == W_SPAS ? 0.6f : 0.3f) / std::max(1.0f, e.scale * e.scale);     // (guess) metres
            Vec3 np = e.pos + bd * slide;
            if (!circleBlocked(np.x, np.z, e.pos.y, 0.34f, 1.82f, 0.5f) &&
                std::fabs(groundHeightAt(np.x, np.z, 0.22f, e.pos.y, 1.4f) - e.pos.y) < 0.15f) {
                e.pos.x = np.x; e.pos.z = np.z;
            }
        }
    }
    // D8 / D6: a squad mate close by hears the body drop, calls it out and looks toward it
    for (Enemy& o : enemies) {
        if (&o == &e || !o.alive || o.passive || o.zombie) continue;
        if (flatDist(o.pos, e.pos) > 14.0f) continue;
        o.hearT = std::max(o.hearT, 2.0f);
        if (!o.hadLos && o.ai == AI_PATROL) { o.lastSeen = snapNoisy(nav, e.pos, 2.0f, 2.0f); aiSetState(o, AI_INVESTIGATE); }
        enemyBark(o, BARK_MAN_DOWN);
        break;                                                              // one callout is enough
    }
    int kind;
    if (frontal) kind = 0;                                                // shot from the front: thrown backwards
    else if (rear) kind = 1;                                              // shot in the back: pitches onto the face
    else kind = 2;                                                        // from the side: spins and drops that way
    bool shotgun = curWeapon == W_SPAS, katana = curWeapon == W_KATANA;
    if (!head && !shotgun && frontal && rnd01() < 0.22f) kind = 2;        // some variety for torso kills
    if (katana && frontal) kind = rnd01() < 0.5f ? 1 : 2;                 // cut down: folds forward or sideways
    if (head && !rear) kind = 0;                                          // headshot: head snaps back
    e.deathKind = kind;
    float side = bx > 0 ? -1.0f : 1.0f;                                   // RZ(+) drops the head toward -x: fall toward the push side
    if (std::fabs(bx) < 0.1f) side = rnd01() < 0.5f ? -1.0f : 1.0f;
    e.deathSide = side;
    e.deathRoll = side * rndRange(0.12f, 0.35f);

    // lie along the ground the body lands on (ramp / stairs / crate): measure the ground under the body axis
    Vec3 f(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    Vec3 r(std::cos(e.yaw), 0, -std::sin(e.yaw));
    Vec3 axis = kind == 0 ? f * -1.0f : (kind == 1 ? f : r * -side);      // direction the head ends up in
    float g[4];
    const float sd[4] = {0.0f, 0.55f, 1.05f, 1.55f};
    for (int i = 0; i < 4; i++)
        g[i] = groundHeightAt(e.pos.x + axis.x * sd[i], e.pos.z + axis.z * sd[i], 0.22f, e.pos.y, 1.4f) - e.pos.y;
    float slope = (g[3] - g[1]) / (sd[3] - sd[1]);
    float tilt = clampf(std::atan(slope), -0.45f, 0.6f);
    float lift = 0.0f;
    for (int i = 0; i < 4; i++) lift = std::max(lift, g[i] - sd[i] * std::tan(tilt));
    e.deathTilt = tilt;
    e.deathLift = clampf(lift, 0.0f, 0.9f);
    e.deathLift = clampf(e.deathLift + enemyRestSink(e), 0.0f, 1.3f);     // lie ON the backpack / limbs, not in the floor (models.cpp)
    audio.playAt(SND_ENEMY_DEATH, e.pos + Vec3(0, 1.2f, 0), cameraPos(), cameraRight(), 0.8f, 0.92f + 0.16f * rnd01());
}

// Pick a spawn point (from the map's enemySpawns) away from the player, preferably out of sight.
Vec3 Game::aiPickSpawn(float minDist) {
    Vec3 first = enemySpawnCount > 0 ? enemySpawns[0] : Vec3(0, 0, -20);
    Vec3 peye = player.pos + Vec3(0, player.eye * 0.92f, 0);
    std::vector<Vec3> bad;      // bot-match finding: a few spawn spots sit in pockets with no complete nav path to the player (zombies there stand still)
    for (int attempt = 0; attempt < 3; attempt++) {
        Vec3 best = first;
        float bestScore = -1.0e9f;
        bool found = false;
        for (int tries = 0; tries < 24; tries++) {
            Vec3 base = enemySpawnCount > 0 ? enemySpawns[(int)(rnd01() * enemySpawnCount) % enemySpawnCount]
                                            : Vec3(rndRange(-28.0f, 28.0f), 0, rndRange(-28.0f, 28.0f));
            Vec3 p = base + Vec3(rndRange(-1.6f, 1.6f), 0, rndRange(-1.6f, 1.6f));
            if (nav.ready()) {
                Vec3 s;
                if (!nav.nearestFree(p, s, 4)) continue;
                p = s;
            }
            if (!nav.ready()) p.y = 0;
            float d = flatDist(p, player.pos);
            if (d < minDist) continue;
            bool skip = false;
            for (auto& b : bad) if (flatDist(p, b) < 3.0f) { skip = true; break; }
            if (skip) continue;
            bool crowded = false;
            for (auto& o : enemies) if (o.alive && length2(o.pos - p) < 2.25f) { crowded = true; break; }
            if (crowded) continue;
            bool seen = lineOfSight(peye, p + Vec3(0, 1.5f, 0));
            float score = (seen ? -20.0f : 0.0f) + std::min(d, 40.0f) * 0.2f + rnd01() * 3.0f;
            if (score > bestScore) { bestScore = score; best = p; found = true; }
        }
        if (attempt == 0) first = best;
        if (!found || !nav.ready()) return best;
        std::vector<Vec3> pth;   // one path check per pick; a sealed pocket is rejected and the next best spot is tried
        if (nav.findPath(best, player.pos, pth) && !nav.lastPathPartial()) return best;
        bad.push_back(best);
        if (attempt == 0) first = best;
    }
    return first;   // player off the nav mesh (or every spot rejected): behave as before
}

void Game::spawnEnemy() {
    Vec3 p = aiPickSpawn(14.0f);

    Enemy e;
    e.netId = nextEnemyNetId++;
    e.targetId = -1;
    e.pos = p;
    e.yaw = std::atan2(-(player.pos.x - p.x), -(player.pos.z - p.z));
    e.health = e.maxHealth = (100.0f + std::min(wave * 12.0f, 120.0f)) * zbal::enemyHpScale(std::max(wave - 10, 0) + 1) * difficultyHealth * pveHealthMul();
    e.lastHp = e.health;
    e.speed = (2.5f + std::min(wave * 0.12f, 1.3f)) * difficultySpeed;
    e.reaction = rndRange(0.35f, 0.8f) * difficultyReaction;
    e.fireTimer = rndRange(0.7f, 1.6f) * difficultyReaction;
    static const int liveFaces[12] = {0, 1, 2, 3, 4, 5, 10, 12, 13, 14, 17, 18};
    e.faceId = liveFaces[(int)(rnd01() * 12.0f) % 12];
    e.seed = rnd01() * 10.0f;
    e.passive = demo && !aiDebug;
    e.lastSeen = snapNoisy(nav, player.pos, 5.0f, 5.0f);

    // tactical personality
    float flankP = clampf(0.12f + wave * 0.04f, 0.0f, 0.4f) * difficultyTactics;
    float coverP = clampf(0.30f * difficultyTactics + 0.10f, 0.0f, 0.7f);
    float r = rnd01();
    e.role = r < flankP ? 1 : (rnd01() < coverP ? 2 : 0);
    e.pref = e.role == 1 ? rndRange(8.0f, 15.0f) : (e.role == 2 ? rndRange(14.0f, 24.0f) : rndRange(9.0f, 20.0f));
    e.accuracy = rndRange(0.85f, 1.15f);
    e.ai = AI_INVESTIGATE;
    e.repathT = rndRange(0.0f, 0.6f);          // stagger path planning between enemies
    e.strafeDir = rnd01() < 0.5f ? -1.0f : 1.0f;
    e.wanderT = rndRange(0.0f, 2.0f);
    e.aimPos = player.pos + Vec3(0, 1.4f, 0);
    e.heading = Vec3(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    e.stuckRef = e.pos;
    applyEnemyType(e, pickEnemyType());          // heavy / sniper / rusher / medic / boss: stats, scale, preferred range (enemy_types.cpp; RIFLEMAN = unchanged)
    enemies.push_back(e);
}

// Debug aid (--aidebug): in --demo mode, spawn active enemies at every spawn point around a
// stationary invulnerable player and log how the AI behaves. MW4_AIPOS="x,z" moves the player.
void Game::aiDebugTick(float dt) {
    static std::vector<float> reached;     // per netId: time first within 10m with LOS (or <6m), -1 = not yet
    static float nextLog = 2.0f, nextDetail = 6.0f;
    if (!aiDbgInit) {
        aiDbgInit = true;
        demoStatic = true;
        keys[g_set.key[ACT_FORWARD]] = false;
        mouseDown[0] = mouseDown[1] = false;
        enemies.clear();
        char buf[64] = {0};
        if (GetEnvironmentVariableA("MW4_AIPOS", buf, sizeof(buf)) > 0) {
            float x = 0, z = 0, y = 0;
            int got = sscanf(buf, "%f,%f,%f", &x, &z, &y);       // MW4_AIPOS="x,z" or "x,z,y" (y = floor / roof height)
            if (got >= 2) player.pos = Vec3(x, got >= 3 ? y : 0.0f, z);
        }
        player.vel = Vec3(0, 0, 0);
        player.health = 100;
        reached.assign(256, -1.0f);
        int n = std::max(enemySpawnCount, 1);
        pickEnemyType();                            // (parses MW4_ETYPE: "mix" gives every spawn point a different soldier type, 0..5 forces one type)
        for (int i = 0; i < n; i++) {
            int savedType = dbgEnemyType;
            if (dbgMixWave) dbgEnemyType = i % ET_COUNT;
            if (gameMode == MODE_ZOMBIE) spawnZombie(); else spawnEnemy();
            dbgEnemyType = savedType;
            Enemy& e = enemies.back();
            if (dbgMixWave && i % 2 == 0) { e.health = e.maxHealth * 0.5f; e.lastHp = e.health; }     // (mix test: wounded squad mates for the medics to find)
            Vec3 p = enemySpawns[i];
            Vec3 s;
            if (nav.ready() && nav.nearestFree(p, s, 6)) p = s;
            e.pos = p;
            e.yaw = std::atan2(-(player.pos.x - p.x), -(player.pos.z - p.z));
            e.lastSeen = snapNoisy(nav, player.pos, 4.0f, 4.0f);
            e.stuckRef = e.pos;
            e.vel = Vec3(0, 0, 0);
        }
        logLine("AIDEBUG nav: %d nodes, %d above 1m, %d upper nodes reachable from the player's cell", nav.nodeCount(), nav.upperNodeCount(),
                nav.reachableUpper(player.pos));
        if (GetEnvironmentVariableA("MW4_NAVCELLS", buf, sizeof(buf)) > 0) {      // MW4_NAVCELLS="x0,z0,x1,z1": dump nav layers / edges there
            float r[4];
            if (sscanf(buf, "%f,%f,%f,%f", &r[0], &r[1], &r[2], &r[3]) == 4) nav.dumpRect(r[0], r[1], r[2], r[3]);
        }
        if (GetEnvironmentVariableA("MW4_NAVSPOTS", buf, sizeof(buf)) > 0) {      // list reachable roofs / floors (x, z, y) for MW4_AIPOS tests
            std::vector<NavGrid::Spot> sp = nav.reachableSpots(Vec3(playerSpawn.x, 0, playerSpawn.z));
            for (size_t i = 0; i < sp.size() && i < 24; i++)
                logLine("  NAVSPOT x=%.1f z=%.1f y=%.2f nodes=%d", sp[i].p.x, sp[i].p.z, sp[i].p.y, sp[i].n);
        }
        if (GetEnvironmentVariableA("MW4_NAVDUMP", buf, sizeof(buf)) > 0) {
            FILE* f = fopen("navdump.txt", "w");
            if (f) {
                for (int cz = 0; cz < nav.dimZ; cz++) {
                    for (int cx = 0; cx < nav.dimX; cx++) {
                        Vec3 c = nav.cellCenter(cx, cz);
                        char ch = nav.blockedCell(cx, cz) ? '#' : '.';
                        for (auto& e : enemies) if (flatDist(e.pos, c) < 0.36f) ch = 'E';
                        if (flatDist(player.pos, c) < 0.36f) ch = 'P';
                        fputc(ch, f);
                    }
                    fputc(10, f);
                }
                fclose(f);
            }
        }
        if (GetEnvironmentVariableA("MW4_NAVDUMP", buf, sizeof(buf)) > 0)
            for (auto& b : colliders) logLine("  box y[%.2f,%.2f] x[%.1f,%.1f] z[%.1f,%.1f]", b.mn.y, b.mx.y, b.mn.x, b.mx.x, b.mn.z, b.mx.z);
        logLine("AIDEBUG init: map=%d player=(%.1f,%.1f,y=%.2f) enemies=%d navBlocked=%d", (int)mapIndex, player.pos.x, player.pos.z,
                player.pos.y, (int)enemies.size(), nav.blockedCount());
        nextLog = gameTime + 2.0f;
        nextDetail = gameTime + 6.0f;
        return;
    }
    // invulnerable player, but count what would have hit
    static float dmgTaken = 0;
    if (player.health < 100.0f) { dmgTaken += 100.0f - player.health; player.health = 100.0f; }
    if (state != ST_PLAY) state = ST_PLAY;

    for (auto& e : enemies) {
        if (!e.alive || e.netId < 0 || e.netId >= 256) continue;
        float d = flatDist(e.pos, player.pos);
        bool los = lineOfSight(e.pos + Vec3(0, 1.55f, 0), player.pos + Vec3(0, 1.5f, 0));
        bool sameLevel = std::fabs(e.pos.y - player.pos.y) < 2.0f;      // "reached" means on the player's floor / roof
        if (reached[e.netId] < 0 && sameLevel && ((los && d < 18.0f) || d < 5.0f)) {
            reached[e.netId] = gameTime;
            logLine("AIDEBUG e%d REACHED player at t=%.1f dist=%.1f dy=%.1f los=%d state=%s stuck=%d plans=%d", e.netId, gameTime, d,
                    e.pos.y - player.pos.y, los ? 1 : 0, AI_NAMES[e.ai], e.stuckCount, e.plans);
        }
    }

    {   // teleport detector: nobody should move > 1 m in one tick
        static Vec3 lastP[256];
        static bool lastOk[256];
        for (auto& e : enemies) {
            if (!e.alive || e.netId < 0 || e.netId >= 256) continue;
            if (lastOk[e.netId] && length(e.pos - lastP[e.netId]) > 1.0f)
                logLine("AI JUMP e%d t=%.2f (%.2f,%.2f,y%.2f) -> (%.2f,%.2f,y%.2f) state=%s", e.netId, gameTime, lastP[e.netId].x, lastP[e.netId].z,
                        lastP[e.netId].y, e.pos.x, e.pos.z, e.pos.y, AI_NAMES[e.ai]);
            lastP[e.netId] = e.pos;
            lastOk[e.netId] = true;
        }
    }
    {   // MW4_AITRACE=<enemy id>: position / velocity / state of that enemy every ~0.25 s
        static int traceId = -2;
        static float traceNext = 0, traceDt = 0.25f;
        if (traceId == -2) {
            char tb[16] = {0};
            traceId = GetEnvironmentVariableA("MW4_AITRACE", tb, sizeof(tb)) > 0 ? atoi(tb) : -1;      // "5" or "5,0.03" (interval)
            const char* cm = strchr(tb, ',');
            if (cm) traceDt = (float)atof(cm + 1);
        }
        if (traceId >= 0 && gameTime >= traceNext) {
            traceNext = gameTime + traceDt;
            for (auto& e : enemies)
                if (e.netId == traceId)
                    logLine("TRACE e%d t=%.2f st=%s pos=(%.2f,%.2f,y%.2f) vel=(%.2f,%.2f) |v|=%.2f yaw=%.2f wp=%d/%d animSpd=%.2f phase=%.1f steps=%d",
                            e.netId, gameTime, AI_NAMES[e.ai], e.pos.x, e.pos.z, e.pos.y, e.vel.x, e.vel.z, length(e.vel), e.yaw,
                            e.pathIdx, (int)e.path.size(), e.animSpd, e.animPhase, e.animSteps);
        }
    }

    if (gameTime < nextLog) return;
    nextLog += 2.0f;
    int counts[AI_COUNT] = {0};
    int alive = 0, reachedN = 0, stuckTotal = 0, losN = 0;
    float maxD = 0;
    for (auto& e : enemies) {
        if (!e.alive) continue;
        alive++;
        counts[e.ai]++;
        stuckTotal += e.stuckCount;
        if (e.netId >= 0 && e.netId < 256 && reached[e.netId] >= 0) reachedN++;
        if (e.hadLos) losN++;
        maxD = std::max(maxD, flatDist(e.pos, player.pos));
    }
    {   // D14: process-wide stuck events / recoveries + the worst 2 m cells
        int ev, rc;
        aiStuckStats(ev, rc);
        if (ev > 0 && !g_stuckSpots.empty()) {
            int b0 = 0, b1 = -1;
            for (int i = 1; i < (int)g_stuckSpots.size(); i++) {
                if (g_stuckSpots[i].n > g_stuckSpots[b0].n) { b1 = b0; b0 = i; }
                else if (b1 < 0 || g_stuckSpots[i].n > g_stuckSpots[b1].n) b1 = i;
            }
            logLine("AIDEBUG stuckEvents=%d recoveries=%d hot=(%d,%d)x%d (%d,%d)x%d", ev, rc,
                    g_stuckSpots[b0].cx * 2, g_stuckSpots[b0].cz * 2, g_stuckSpots[b0].n,
                    b1 >= 0 ? g_stuckSpots[b1].cx * 2 : 0, b1 >= 0 ? g_stuckSpots[b1].cz * 2 : 0, b1 >= 0 ? g_stuckSpots[b1].n : 0);
        }
    }
    logLine("AIDEBUG t=%.1f alive=%d reached=%d los=%d stuckTotal=%d maxDist=%.1f dmgIfHit=%.0f healed=%.0f | P%d I%d C%d E%d T%d H%d F%d R%d",
            gameTime, alive, reachedN, losN, stuckTotal, maxD, dmgTaken, enemyDebugHealTotal(),
            counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], counts[7]);
    if (gameTime >= nextDetail) {
        nextDetail += 6.0f;
        for (auto& e : enemies) {
            if (!e.alive) continue;
            logLine("  e%d ty=%d role=%d st=%-11s pos=(%5.1f,%5.1f,y%4.1f) dist=%5.1f los=%d pathLen=%5.1f wp=%d/%d plans=%d stuck=%d hp=%.0f",
                    e.netId, e.type, e.role, AI_NAMES[e.ai], e.pos.x, e.pos.z, e.pos.y, flatDist(e.pos, player.pos), e.hadLos ? 1 : 0, e.lastPathLen,
                    e.pathIdx, (int)e.path.size(), e.plans, e.stuckCount, e.health);
        }
    }
}

int Game::aliveEnemies() const {
    int n = 0;
    for (auto& e : enemies) if (e.alive&&!e.coopBotId) n++;
    return n;
}

