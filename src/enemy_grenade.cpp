// enemy_grenade.cpp - soldier grenade throws (frag / flash / smoke) with arc prediction, squad coordination and LAN replication.
//
//   host/offline : enemyGrenadeThink (game_ai.cpp, before the state machine) decides + winds up (Enemy::tele 0..1 = throw progress, also the replicated anim value),
//                  the grenade is a normal Grenade (grenadesList, owner = 1) so it flies/bounces/fuses with the player-grenade physics,
//                  detonation goes through enemyGrenadeDetonate (detonateGrenade hook): frag hurts players only, flash blinds players only, smoke deploys a volume.
//   replication  : the host adds every owner-1 grenade to the existing projectile snapshot (NetProj kind 4 + type, enemy_types.cpp send block); clients mirror it as a
//                  visual-only EnemyProj and play the impact fx (enemyGrenadeImpactFx: blast / local flash blind / smoke) when it leaves the snapshot.
//   animation    : Enemy::animThrowT counts down the throw pose (models.cpp: support hand pulls the pin, winds up overhead, lobs); on clients it is derived from tele.
// Tunables live in the egr namespace below (and are checked by runEnemyGrenadeChecks, tag [zombietest]).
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
#include "enemy_types.h"
#include "weapon_logic.h"

namespace egr {
constexpr float GRAV = 15.0f;               // = updateGrenades (non-impact grenades)
constexpr float MIN_DIST = 8.0f, MAX_DIST = 27.0f;
constexpr float WINDUP = 0.75f;             // pin out -> release (Enemy::tele runs 0..1 over it)
constexpr float ANIM = 0.95f;               // length of the pose in models.cpp (wind-up + follow-through)
constexpr float CD_MIN = 16.0f, CD_MAX = 26.0f;   // per soldier
constexpr float SQUAD_CD = 6.0f;            // minimum gap between two throws of the whole squad
constexpr float FRAG_RADIUS = 6.0f, FRAG_DMG = 52.0f;   // player damage at the centre (explode(): falls to 0 at 7/8 radius)
constexpr float PLANT_TIME = 1.6f;          // the target must have stayed put this long (a mover is not worth a grenade)
constexpr float FLUSH_LOST_MIN = 1.2f, FLUSH_LOST_MAX = 7.0f;   // lost sight for this long: throw at the last known position
constexpr float STAND_STILL_T = 3.0f;       // standing in the open under the player's eyes this long -> moves (cover or flank)
}

static float s_lastSquadThrow = -99.0f;
static int g_throws = 0, g_detonations = 0;
int enemyGrenadeThrowCount() { return g_throws; }
int enemyGrenadeDetonationCount() { return g_detonations; }
void enemyGrenadeResetCounters() { g_throws = g_detonations = 0; s_lastSquadThrow = -99.0f; }

// Launch velocity that lands on `target` after T seconds (ballistic, gravity egr::GRAV).
static Vec3 arcVelocity(const Vec3& from, const Vec3& target, float T) {
    Vec3 d = target - from;
    return Vec3(d.x / T, d.y / T + 0.5f * egr::GRAV * T, d.z / T);
}

// Arc prediction: sample the flight and ray-test each segment against the world. Returns true when the whole arc is free until `Tflight`;
// `landed` is where it ends (first hit or the end of the arc).
static bool arcClear(const Game& g, const Vec3& from, const Vec3& v0, float Tflight, Vec3& landed) {
    Vec3 prev = from;
    const int N = 14;
    for (int i = 1; i <= N; i++) {
        float t = Tflight * (float)i / N;
        Vec3 p = from + v0 * t + Vec3(0, -0.5f * egr::GRAV * t * t, 0);
        Vec3 d = p - prev; float len = length(d), th = 0; Vec3 n;
        if (len > 1e-4f && g.rayWorld(prev, d / len, len, th, n)) { landed = prev + d / len * th; return false; }
        prev = p;
    }
    landed = prev;
    return true;
}

// Plan a throw: tries three flight times (flat to lob). On success fills the release position/velocity and flight time.
bool enemyGrenadePlan(const Game& g, const Vec3& hand, const Vec3& target, Vec3& vel, float& flight) {
    float dist = std::sqrt((target.x - hand.x) * (target.x - hand.x) + (target.z - hand.z) * (target.z - hand.z));
    if (dist < 3.0f || dist > egr::MAX_DIST + 6.0f) return false;
    const float base = clampf(dist / 14.0f, 0.65f, 1.7f);
    const float tries[3] = { base, base * 1.35f, base * 1.75f };
    for (float T : tries) {
        Vec3 v = arcVelocity(hand, target, T), landed;
        if (!arcClear(g, hand, v, T * 0.985f, landed)) continue;
        float dx = landed.x - target.x, dz = landed.z - target.z;
        if (dx * dx + dz * dz > 1.5f * 1.5f) continue;
        vel = v; flight = T;
        return true;
    }
    return false;
}

static bool throwTypeUsable(const Enemy& e) {
    return !e.zombie && e.alive && !e.passive && (e.type == ET_RIFLEMAN || e.type == ET_HEAVY || e.type == ET_MEDIC);
}

static int pickType(const Enemy& e, bool los, float dist) {
    float hp = e.health / std::max(1.0f, e.maxHealth);
    if (hp < 0.45f && los && dist < 22.0f) return GT_SMOKE;                       // hurt and seen: cover the retreat
    unsigned h = (unsigned)(e.netId * 977 + (int)(e.seed * 100.0f) + g_throws * 31);
    h ^= h >> 7; h *= 0x9E3779B1u;
    unsigned r = (h >> 8) % 100u;
    if (!los) return r < 30 ? GT_FLASH : GT_FRAG;                                  // flushing someone out of cover: mostly frags, some flashes
    return r < 70 ? GT_FRAG : (r < 90 ? GT_FLASH : GT_SMOKE);
}

static void releaseGrenade(Game& g, Enemy& e) {
    Grenade gr;
    gr.owner = 1; gr.netId = g.nextProjId; g.nextProjId = g.nextProjId >= 60000 ? 1 : g.nextProjId + 1;
    gr.type = e.throwType;
    gr.pos = e.pos + Vec3(0, 1.55f * e.scale, 0) + Vec3(-std::sin(e.yaw), 0, -std::cos(e.yaw)) * 0.4f;
    // re-plan from the real release point (the body may have turned a little during the wind-up)
    Vec3 v; float T = 1.0f;
    if (!enemyGrenadePlan(g, gr.pos, e.throwTarget, v, T)) { v = arcVelocity(gr.pos, e.throwTarget, clampf(length(e.throwTarget - gr.pos) / 14.0f, 0.65f, 1.7f)); T = 1.0f; }
    gr.vel = v;
    gr.fuse = T + 0.55f;                       // goes off just after it lands
    gr.dmg = egr::FRAG_DMG; gr.radius = egr::FRAG_RADIUS; gr.selfDmg = -1.0f;
    g.grenadesList.push_back(gr);
    g_throws++;
    if (!g.mute) g.audio.playAt(SND_KNIFE, gr.pos, g.cameraPos(), g.cameraRight(), 0.5f, 0.8f);
}

// Squad coordination when a throw starts: one voice call, the squad's flankers go now, riflemen in sight keep their reaction short (suppress).
static void squadReact(Game& g, Enemy& e) {
    g.enemyBark(e, BARK_GRENADE);
    for (auto& o : g.enemies) {
        if (&o == &e || !o.alive || o.zombie || o.passive) continue;
        float d = length(o.pos - e.pos);
        if (d > 30.0f) continue;
        if (o.role == 1) o.flankCd = 0.0f;                                    // flankers move while the grenade is in the air
        else if (o.hadLos) o.reaction = 0.0f;                                  // everyone with a line keeps the head down with fire
        if (d < 14.0f && o.barkCd <= 0.0f && o.netId % 3 == 0) g.enemyBark(o, BARK_ALERT);
    }
}

// Called once per enemy per tick (host / offline). Returns true while the soldier is busy with the throw (the state machine is skipped).
bool enemyGrenadeThink(Game& g, Enemy& e, float dt, bool los, bool localTarget, float dist, const Vec3& ppos, const Vec3& peye) {
    e.throwCd = std::max(0.0f, e.throwCd - dt);
    e.animThrowT = std::max(0.0f, e.animThrowT - dt);
    if (!throwTypeUsable(e)) { if (e.throwPhase) { e.throwPhase = 0; e.tele = 0; } return false; }

    // ---- target stands still? (a runner is not worth a grenade)
    float moved = (ppos.x - e.tgtPos.x) * (ppos.x - e.tgtPos.x) + (ppos.z - e.tgtPos.z) * (ppos.z - e.tgtPos.z);
    if (moved > 1.2f * 1.2f) { e.tgtPos = ppos; e.tgtStillT = 0.0f; } else e.tgtStillT += dt;

    // ---- wind-up in progress
    if (e.throwPhase == 1) {
        e.throwT -= dt;
        e.tele = clampf(1.0f - e.throwT / egr::WINDUP, 0.02f, 1.0f);
        Vec3 look = e.throwTarget - e.pos; look.y = 0;
        if (length2(look) > 0.01f) e.yaw = std::atan2(-look.x, -look.z);
        e.vel = Vec3(0, 0, 0);
        if (e.throwT <= 0.0f) {
            releaseGrenade(g, e);
            e.throwPhase = 0; e.tele = 0.0f;
            e.throwCd = rndRange(egr::CD_MIN, egr::CD_MAX);
        }
        return true;
    }

    // ---- stand still in the open: after a few seconds in the player's sight, move (cover first, flank when the cover search fails)
    bool still = length2(Vec3(e.vel.x, 0, e.vel.z)) < 0.04f;
    if (still && los && (e.ai == AI_ENGAGE || e.ai == AI_CHASE) && e.type != ET_SNIPER && e.type != ET_BOSS) e.openStillT += dt; else e.openStillT = 0.0f;
    if (e.openStillT > egr::STAND_STILL_T) {
        e.openStillT = 0.0f;
        if (g.aiFindCover(e, ppos, peye, false)) g.aiSetState(e, AI_TAKE_COVER);
        else if (e.role == 1) e.flankCd = 0.0f;
    }

    // ---- decide
    if (e.throwCd > 0.0f || !localTarget || g.state != ST_PLAY || g.player.health <= 0.0f) return false;
    if (g.gameTime - s_lastSquadThrow < egr::SQUAD_CD) return false;
    Vec3 target; bool want = false;
    if (los && dist >= egr::MIN_DIST && dist <= egr::MAX_DIST && e.tgtStillT >= egr::PLANT_TIME && e.reaction <= 0.0f) { target = ppos; want = true; }
    else if (!los && e.lostT >= egr::FLUSH_LOST_MIN && e.lostT <= egr::FLUSH_LOST_MAX && e.alerted) {
        float dl = length(Vec3(e.lastSeen.x - e.pos.x, 0, e.lastSeen.z - e.pos.z));
        if (dl >= egr::MIN_DIST && dl <= egr::MAX_DIST && e.lastLosDist > 0.0f) { target = e.lastSeen; want = true; }
    }
    if (!want) return false;
    int type = pickType(e, los, dist);
    if (type == GT_SMOKE) target = e.pos + (ppos - e.pos) * 0.35f;              // smoke lands between the two of them
    Vec3 hand = e.pos + Vec3(0, 1.55f * e.scale, 0);
    Vec3 v; float T;
    if (!enemyGrenadePlan(g, hand, target + Vec3(0, 0.1f, 0), v, T)) { e.throwCd = 3.0f; return false; }   // no clear arc: look again in 3 s
    e.throwPhase = 1; e.throwT = egr::WINDUP; e.throwType = type; e.throwTarget = target + Vec3(0, 0.1f, 0);
    e.animThrowT = egr::ANIM; e.tele = 0.02f; e.path.clear();
    s_lastSquadThrow = g.gameTime;
    squadReact(g, e);
    return true;
}

// ---------------------------------------------------------------------------------------------------- detonation (host and the client-side fx)
static void flashPlayerOnly(Game& g, const Vec3& pos) {
    if (!g.mute) {
        g.audio.playAt(SND_EXPLOSION, pos, g.cameraPos(), g.cameraRight(), 0.55f);
        g.audio.playAt(SND_HITMARKER_HEAD, pos, g.cameraPos(), g.cameraRight(), 0.6f, 0.45f);
    }
    LightFx lf; lf.pos = pos + Vec3(0, 0.3f, 0); lf.color = Vec3(1, 1, 1); lf.radius = 26.0f; lf.t = lf.maxT = 0.35f;
    g.lightFx.push_back(lf);
    Vec3 eye = g.cameraPos(); float d = length(eye - pos);
    float facing = dot(normalize(pos - eye), g.cameraForward(false));
    bool los = d < 0.6f || g.lineOfSight(pos + Vec3(0, 0.15f, 0), eye);
    float blind = g.state == ST_PLAY ? flashPlayerBlind(d, facing, los) : 0.0f;
    blind *= perkFlashScale(g.hasPerk(PERK_HARDENED) ? PERK_HARDENED : 0);
    if (blind > 0.0f && blind > g.flashBlind) { g.flashBlind = blind; g.flashBlindTotal = blind; if (!g.mute) g.audio.playTinnitus(std::min(blind, 4.5f)); }
}

static void smokeDeploy(Game& g, const Vec3& pos) {
    SmokeVol s; s.pos = pos + Vec3(0, 0.9f, 0); s.age = 0.0f;
    g.smokes.push_back(s);
    if (g.smokes.size() > 6) g.smokes.erase(g.smokes.begin());
    if (!g.mute) g.audio.playAt(SND_EXPLODE_TAIL, pos, g.cameraPos(), g.cameraRight(), 0.35f, 1.6f);
    for (int i = 0; i < 14 && g.fxRoom(20); i++) {
        Particle p; p.pos = pos + Vec3(0, 0.4f, 0);
        p.vel = Vec3(rndRange(-2.5f, 2.5f), rndRange(0.2f, 1.6f), rndRange(-2.5f, 2.5f));
        p.color = Vec3(0.66f, 0.67f, 0.68f); p.life = p.maxLife = rndRange(2.5f, 4.0f);
        p.size0 = 0.8f; p.size1 = 3.2f; p.alpha = 0.40f; p.additive = 0; p.texKind = 3;
        g.fx.ps.push_back(p);
    }
}

// detonateGrenade hook for owner == 1 grenades (host / offline)
void enemyGrenadeDetonate(Game& g, Grenade& gr) {
    gr.alive = false;
    g_detonations++;
    if (gr.type == GT_FLASH) { flashPlayerOnly(g, gr.pos); g.alertEnemies(gr.pos, 20.0f); return; }
    if (gr.type == GT_SMOKE) { smokeDeploy(g, gr.pos); return; }
    g.enemyExplosion(gr.pos, gr.radius, gr.dmg, false);       // players only (also LAN clients); soldiers are not hurt by their own side
}

// client mirror: the projectile left the snapshot = it went off on the host. kind = 4 + GrenadeType.
void enemyGrenadeImpactFx(Game& g, const EnemyProj& p) {
    int type = p.kind - 4;
    if (type == GT_FLASH) flashPlayerOnly(g, p.pos);
    else if (type == GT_SMOKE) smokeDeploy(g, p.pos);
    else {
        g.explodeFx(p.pos, egr::FRAG_RADIUS);
        if (!g.mute) { g.audio.playAt(SND_EXPLOSION, p.pos, g.cameraPos(), g.cameraRight(), 1.0f); g.audio.playAt(SND_EXPLODE_TAIL, p.pos, g.cameraPos(), g.cameraRight(), 0.55f); }
        LightFx lf; lf.pos = p.pos; lf.color = Vec3(1.0f, 0.52f, 0.18f); lf.radius = 18.0f; lf.t = lf.maxT = 0.55f;
        g.lightFx.push_back(lf);
        float pd = length(g.player.pos - p.pos);
        float sk = clampf(1.0f - pd / 32.0f, 0.0f, 1.0f);
        g.player.shake = std::min(1.3f, g.player.shake + sk * (0.45f + 0.75f * sk));
    }
}

// host: grenades for the projectile snapshot (called from the enemy_types.cpp send block)
int enemyGrenadeSnapshot(const Game& g, std::vector<NetProj>& v, int maxN) {
    if(g.net.active())return 0; // reliable throwable lifecycle owns LAN soldier grenades too
    int n = 0;
    for (const Grenade& gr : g.grenadesList) {
        if (!gr.alive || gr.owner != 1 || (int)v.size() >= maxN) continue;
        NetProj q; q.id = gr.netId; q.kind = 4 + clampInt(gr.type, 0, 2);
        q.x = gr.pos.x; q.y = gr.pos.y; q.z = gr.pos.z; q.vx = gr.vel.x; q.vy = gr.vel.y; q.vz = gr.vel.z;
        v.push_back(q); n++;
    }
    return n;
}

// =====================================================================================================================
// headless checks (ai_test.cpp calls runEnemyGrenadeChecks; tag [zombietest])
// =====================================================================================================================
int runEnemyGrenadeChecks(Game& g) {
    int pass = 0, fail = 0;
    char buf[200];
    auto rep = [&](const char* name, bool ok, const char* detail) { if (ok) pass++; else fail++; logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail); };
    const float DT = 1.0f / 60.0f;
    bool savedMute = g.mute; g.mute = true;
    auto flat = [&](bool wall) {
        g.resetGame(); g.state = ST_PLAY; g.gameMode = MODE_SURVIVAL; g.applyDifficulty();
        g.colliders.clear(); g.ramps.clear(); g.trav.clear(); g.enemies.clear(); g.grenadesList.clear(); g.smokes.clear();
        if (wall) g.colliders.push_back(AABB{Vec3(-1, 0, -30), Vec3(1, 6, 30)});
        g.buildCollisionGrid(); g.buildNavGrid();
        g.player.pos = Vec3(0, 0, 0); g.player.health = 100.0f; g.player.armor = 0.0f; g.gameTime = 100.0f;
        enemyGrenadeResetCounters();
    };
    // ---- arc planner
    {
        flat(false);
        Vec3 v; float T = 0;
        bool ok = enemyGrenadePlan(g, Vec3(15, 1.6f, 0), Vec3(0, 0.1f, 0), v, T);
        Vec3 p = Vec3(15, 1.6f, 0) + v * T + Vec3(0, -0.5f * egr::GRAV * T * T, 0);
        snprintf(buf, sizeof buf, "ok %d flight %.2f s lands (%.2f, %.2f, %.2f)", (int)ok, T, p.x, p.y, p.z);
        rep("enemy grenade: the planned arc lands on the target", ok && std::fabs(p.x) < 0.05f && std::fabs(p.z) < 0.05f && std::fabs(p.y - 0.1f) < 0.05f, buf);
        flat(true);   // a 6 m wall between thrower and target: flat throw blocked, a lob clears it or the plan refuses (never a throw into the wall)
        ok = enemyGrenadePlan(g, Vec3(15, 1.6f, 0), Vec3(-8, 0.1f, 0), v, T);
        bool sane = true;
        if (ok) { Vec3 landed; sane = arcClear(g, Vec3(15, 1.6f, 0), v, T * 0.985f, landed); }
        snprintf(buf, sizeof buf, "plan %d clear %d", (int)ok, (int)sane);
        rep("enemy grenade: with a wall in the way the planner lobs over it or refuses, never throws into it", sane, buf);
        flat(true);
        ok = enemyGrenadePlan(g, Vec3(3, 1.6f, 0), Vec3(-8, 0.1f, 0), v, T);
        rep("enemy grenade: a 6 m wall right in front of the thrower has no clear arc (refused)", !ok, "wall at x 0..1, 6 m high");
    }
    // ---- full behaviour: planted target in the open -> windup -> grenade flies, bounces, detonates, hurts the player and not the squad
    {
        flat(false);
        Enemy a; a.alive = true; a.passive = false; a.zombie = false; a.type = ET_RIFLEMAN; a.pos = Vec3(18, 0, 0); a.scale = 1.0f; a.health = a.maxHealth = 100; a.netId = 11; a.alerted = true;
        a.yaw = std::atan2(18.0f, 0.0f); a.reaction = 0.0f; a.ai = AI_ENGAGE;
        Enemy mate = a; mate.netId = 12; mate.pos = Vec3(4, 0, 1.2f); mate.role = 1; mate.flankCd = 9.0f;      // a flanker right next to the player: inside the blast radius too
        g.enemies.push_back(a); g.enemies.push_back(mate);
        bool sawTele = false, sawPose = false; int thrownAt = -1;
        Vec3 pp = g.player.pos;
        for (int f = 0; f < 60 * 12; f++) {
            g.gameTime += DT;
            enemyGrenadeThink(g, g.enemies[0], DT, true, true, 18.0f, pp, pp + Vec3(0, 1.6f, 0));
            if (g.enemies[0].tele > 0) sawTele = true;
            if (g.enemies[0].animThrowT > 0) sawPose = true;
            if (thrownAt < 0 && enemyGrenadeThrowCount() > 0) thrownAt = f;
            g.updateGrenades(DT);
            g.player.health = std::max(g.player.health, 1.0f);
            if (enemyGrenadeDetonationCount() > 0) break;
        }
        float hp = g.player.health;
        bool mateOk = g.enemies[1].health >= 99.9f && g.enemies[1].alive;
        snprintf(buf, sizeof buf, "tele %d pose %d thrown at frame %d, detonations %d, player hp %.0f, squad mate hp %.0f, mate flankCd %.1f", (int)sawTele, (int)sawPose, thrownAt, enemyGrenadeDetonationCount(), hp, g.enemies[1].health, g.enemies[1].flankCd);
        rep("enemy grenade: a planted player in the open is winded-up on (telegraph + pose), grenade thrown, detonates", sawTele && sawPose && thrownAt > 0 && enemyGrenadeDetonationCount() == 1, buf);
        rep("enemy grenade: frag hurts the player (range-limited) and never the thrower's squad", hp < 100.0f && mateOk, buf);
        // cooldowns: no second throw within the personal cooldown, and the squad gap holds for another soldier
        int before = enemyGrenadeThrowCount();
        for (int f = 0; f < 60 * 5; f++) { g.gameTime += DT; g.enemies[0].tgtStillT = 5.0f; enemyGrenadeThink(g, g.enemies[0], DT, true, true, 18.0f, pp, pp + Vec3(0, 1.6f, 0)); g.updateGrenades(DT); g.player.health = 100; }
        rep("enemy grenade: the same soldier waits 16+ s before the next throw", enemyGrenadeThrowCount() == before, "5 s after a throw");
        // a moving target is not worth a grenade
        flat(false);
        Enemy b = a; b.pos = Vec3(18, 0, 0); b.netId = 13; g.enemies.clear(); g.enemies.push_back(b);
        int th0 = enemyGrenadeThrowCount();
        for (int f = 0; f < 60 * 6; f++) { g.gameTime += DT; Vec3 mv(0, 0, std::sin(f * 0.05f) * 6.0f); enemyGrenadeThink(g, g.enemies[0], DT, true, true, 18.0f, mv, mv + Vec3(0, 1.6f, 0)); }
        rep("enemy grenade: a target that keeps moving is never grenaded", enemyGrenadeThrowCount() == th0, "6 s of strafing");
        // too close / too far
        flat(false);
        Enemy c = a; c.pos = Vec3(5, 0, 0); c.netId = 14; g.enemies.clear(); g.enemies.push_back(c);
        for (int f = 0; f < 60 * 4; f++) { g.gameTime += DT; enemyGrenadeThink(g, g.enemies[0], DT, true, true, 5.0f, pp, pp + Vec3(0, 1.6f, 0)); }
        rep("enemy grenade: no throw inside 8 m (self frag range)", enemyGrenadeThrowCount() == 0, "5 m");
        // flush: lost sight, last position known 15 m away
        flat(false);
        Enemy d = a; d.netId = 15; d.pos = Vec3(18, 0, 0); d.lostT = 2.0f; d.lastSeen = Vec3(2, 0, 0); d.lastLosDist = 14.0f; g.enemies.clear(); g.enemies.push_back(d);
        for (int f = 0; f < 60 * 3; f++) { g.gameTime += DT; g.enemies[0].lostT = 2.5f; enemyGrenadeThink(g, g.enemies[0], DT, false, true, 18.0f, pp, pp + Vec3(0, 1.6f, 0)); }
        rep("enemy grenade: out of sight, a soldier flushes the last known position", enemyGrenadeThrowCount() >= 1, "lostT 2.5 s");
    }
    // ---- types: flash only blinds the player, smoke leaves a volume
    {
        flat(false);
        Grenade fl; fl.owner = 1; fl.type = GT_FLASH; fl.pos = Vec3(3, 0.5f, 0); g.player.yaw = 0.0f;
        float b0 = g.flashBlind; g.player.pitch = 0;
        g.flashBlind = 0;
        Vec3 fwd = g.cameraForward(false);
        fl.pos = g.cameraPos() + fwd * 3.0f;              // right in front of the face
        enemyGrenadeDetonate(g, fl);
        bool blind = g.flashBlind > 0.0f;
        Grenade sm; sm.owner = 1; sm.type = GT_SMOKE; sm.pos = Vec3(8, 0.2f, 0);
        enemyGrenadeDetonate(g, sm);
        snprintf(buf, sizeof buf, "blind %.1f smokes %d", g.flashBlind, (int)g.smokes.size());
        rep("enemy grenade: a flash in the face blinds the player, smoke deploys a volume", blind && g.smokes.size() == 1, buf);
        (void)b0;
        // replication snapshot
        flat(false);
        Grenade fg; fg.owner = 1; fg.type = GT_FRAG; fg.netId = 77; fg.pos = Vec3(4, 2, 1); fg.vel = Vec3(1, 2, 3);
        Grenade pg; pg.owner = 0; pg.netId = 78;
        g.grenadesList.push_back(fg); g.grenadesList.push_back(pg);
        std::vector<NetProj> v; int n = enemyGrenadeSnapshot(g, v, 16);
        rep("enemy grenade: only soldier grenades go into the replicated projectile snapshot (kind 4 + type)", n == 1 && v.size() == 1 && v[0].id == 77 && v[0].kind == 4 && std::fabs(v[0].vz - 3.0f) < 1e-4f, "owner filter");
        g.grenadesList.clear();
    }
    // ---- stand still in the open: moves to cover after the timer
    {
        flat(false);
        g.colliders.push_back(AABB{Vec3(8, 0, 6), Vec3(10, 3, 12)});   // some cover to find
        g.buildCollisionGrid(); g.buildNavGrid();
        Enemy s; s.alive = true; s.passive = false; s.type = ET_RIFLEMAN; s.pos = Vec3(14, 0, 0); s.scale = 1.0f; s.health = s.maxHealth = 100; s.netId = 31;
        s.ai = AI_ENGAGE; s.throwCd = 999.0f; s.hadLos = true; s.losT = 5.0f; s.role = 2;
        g.enemies.push_back(s);
        Vec3 pp = g.player.pos; bool moved = false;
        for (int f = 0; f < 60 * 6; f++) { g.gameTime += DT; enemyGrenadeThink(g, g.enemies[0], DT, true, true, 14.0f, pp, pp + Vec3(0, 1.6f, 0)); if (g.enemies[0].ai == AI_TAKE_COVER) { moved = true; break; } }
        snprintf(buf, sizeof buf, "state after 6 s: %d (AI_TAKE_COVER=%d)", g.enemies[0].ai, (int)AI_TAKE_COVER);
        rep("soldier AI: standing still in the open under the player's eyes for 3 s sends the soldier to cover", moved, buf);
    }
    g.grenadesList.clear(); g.enemies.clear();
    g.mute = savedMute;
    logLine("[zombietest] enemy grenade checks: %d passed, %d failed", pass, fail);
    return fail;
}
