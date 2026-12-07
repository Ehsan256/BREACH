// traversal.cpp - ladders, kill volumes, water, and the headless test (--traveltest). See traversal.h.
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <windows.h>
#define private public       // the test reads Game internals (colliders, keys, player) without touching game.h
#include "game.h"
#undef private

namespace {
const float PR = 0.36f;                       // player capsule radius (updatePlayer)
Vec3 dirVec(int d) { return d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }
}

// First free landing behind the lip: checked with the real capsule so the climber is never put inside geometry.
static bool ladderLanding(const Game& g, const Ladder& L, Vec3& out) {
    Vec3 f = dirVec(L.dir);
    for (float extra : {0.05f, 0.2f, 0.35f, 0.5f, 0.7f}) {
        Vec3 p = L.pos + f * (L.lip + PR + extra);
        float gh = g.groundHeightAt(p.x, p.z, PR, L.top, STEP_HEIGHT);
        if (std::fabs(gh - L.top) > 0.15f) continue;
        if (g.circleBlocked(p.x, p.z, gh, PR, 1.8f, STEP_HEIGHT)) continue;
        out = Vec3(p.x, gh, p.z);
        return true;
    }
    return false;
}

extern bool waterSwim(Game& g, float dt, float iz, bool crouch, bool jumpPressed);   // water.cpp

bool Game::updateTraversal(float dt, float iz, bool crouch, bool jumpPressed) {
    Traversal& T = trav;
    T.speedMul = 1.0f;
    if (state != ST_PLAY) { T.onLadder = -1; return false; }
    if (T.ladders.empty() && T.kills.empty() && T.waters.empty()) return false;

    // ---- kill / fall volumes (player + enemies). dps <= 0: instant. Damage volumes tick 4x per second.
    if (!T.kills.empty()) {
        T.killTick += dt;
        bool tick = T.killTick >= 0.25f;
        float acc = tick ? T.killTick : 0.0f;
        if (tick) T.killTick = 0.0f;
        for (const KillVolume& kv : T.kills) {
            if (kv.dps > 0.0f && !tick) continue;
            if (kv.box.contains(Vec3(player.pos.x, player.pos.y + 0.05f, player.pos.z))) {
                T.cause = "FELL"; T.lastCause = "FELL";
                if (kv.dps <= 0.0f) { player.health = 0; killPlayer(); }
                else damagePlayer(kv.dps * acc, player.pos);
                T.cause.clear();
                if (state != ST_PLAY) { T.onLadder = -1; return false; }
            }
            for (size_t i = 0; i < enemies.size(); i++) {
                Enemy& e = enemies[i];
                if (!e.alive || !kv.box.contains(Vec3(e.pos.x, e.pos.y + 0.05f, e.pos.z))) continue;
                damageEnemy(e, kv.dps <= 0.0f ? 1.0e6f : kv.dps * acc, false, e.pos + Vec3(0, 0.5f, 0));
            }
        }
    }

    // ---- water: slows walking while the feet are under the surface (footstep sound: Game::stepSoundAt)
    if (!T.waters.empty()) {
        const WaterPlane* w = T.waterAt(player.pos);
        if (w) T.speedMul = w->slow;
    }

    // ---- ladders
    T.mountCd = std::max(0.0f, T.mountCd - dt);
    T.forceDown = std::max(0.0f, T.forceDown - dt);
    if (T.ladders.empty()) return waterSwim(*this, dt, iz, crouch, jumpPressed);
    Vec3 fwd(-std::sin(player.yaw), 0, -std::cos(player.yaw));

    if (T.onLadder >= 0) {
        if (T.onLadder >= (int)T.ladders.size() || player.rootT > 0.0f || player.mantleT > 0.0f || player.health <= 0) { T.onLadder = -1; return false; }
        const Ladder& L = T.ladders[T.onLadder];
        Vec3 f = dirVec(L.dir);
        Vec3 hang = L.pos - f * (PR + 0.05f);
        if (jumpPressed) {                                   // kick off the rungs, away from the wall
            T.onLadder = -1; T.mountCd = 0.45f;
            player.vel = Vec3(-f.x * 3.2f, 3.5f, -f.z * 3.2f);
            player.onGround = false;
            return false;
        }
        float in = T.forceDown > 0.0f ? -1.0f : iz;
        float spd = crouch ? 1.3f : 2.6f;
        float k = std::min(1.0f, dt * 14.0f);
        player.pos.x += (hang.x - player.pos.x) * k;
        player.pos.z += (hang.z - player.pos.z) * k;
        float y = player.pos.y + in * spd * dt;
        player.vel = Vec3(0, 0, 0);
        player.onGround = false;
        player.sprinting = false;
        if (y >= L.top - 0.02f && in > 0.0f) {               // top: ease onto the landing (reuses the mantle lerp)
            Vec3 land;
            if (ladderLanding(*this, L, land)) {
                player.mantleT = player.mantleDur = 0.4f;
                player.mantleFrom = Vec3(player.pos.x, L.top - 0.02f, player.pos.z);
                player.mantleTo = land;
                player.motion.mantleKind = MK_CLIMB; player.motion.mantleTop = L.top;
                T.onLadder = -1; T.mountCd = 0.35f;
                return false;
            }
            y = L.top - 0.02f;                               // nowhere to step off: hold at the top, never pop above it
        }
        if (y <= L.pos.y && in < 0.0f) {                     // bottom: step off onto the ground
            T.onLadder = -1; T.mountCd = 0.25f;
            player.pos.y = groundHeightAt(player.pos.x, player.pos.z, PR, L.pos.y, STEP_HEIGHT);
            player.onGround = true;
            return false;
        }
        player.pos.y = std::max(y, L.pos.y);
        return true;
    }

    if (T.mountCd > 0.0f || player.rootT > 0.0f || player.mantleT > 0.0f || (std::fabs(iz) < 0.1f)) return waterSwim(*this, dt, iz, crouch, jumpPressed);
    for (int i = 0; i < (int)T.ladders.size(); i++) {
        const Ladder& L = T.ladders[i];
        Vec3 f = dirVec(L.dir);
        Vec3 rel = player.pos - L.pos;
        float along = rel.x * f.x + rel.z * f.z;             // < 0 on the climbing side of the wall, > lip on the landing side
        float lat = std::fabs(rel.x * f.z - rel.z * f.x);
        if (lat > L.width * 0.5f + 0.15f) continue;
        float facing = fwd.x * f.x + fwd.z * f.z;
        // bottom / mid-wall mount: facing the wall, close to it, pressing forward
        if (iz > 0.1f && facing > 0.5f && along >= -(PR + 0.45f) && along <= 0.05f &&
            player.pos.y >= L.pos.y - 0.15f && player.pos.y <= L.top - 0.5f) {
            T.onLadder = i;
            return true;
        }
        // top mount: standing on the landing next to the lip, backing off the edge (BACK facing the wall) or walking onto it (FORWARD facing away)
        if (player.onGround && std::fabs(player.pos.y - L.top) < 0.3f && along >= L.lip && along <= L.lip + PR + 0.6f &&
            ((iz < -0.1f && facing > 0.5f) || (iz > 0.1f && facing < -0.5f))) {
            Vec3 hang = L.pos - f * (PR + 0.05f);
            player.pos = Vec3(hang.x, L.top - 0.3f, hang.z);
            player.vel = Vec3(0, 0, 0);
            player.onGround = false;
            T.onLadder = i; T.forceDown = 0.35f;
            return true;
        }
    }
    return waterSwim(*this, dt, iz, crouch, jumpPressed);
}

// ===========================================================================
// Headless test:  Breach.exe --traveltest --mute      (results in mw4.log, exit code = number of failures)
// ===========================================================================
namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* fmt = "", float a = 0, float b = 0, float c = 0) {
    char d[200];
    snprintf(d, sizeof d, fmt, a, b, c);
    if (ok) g_pass++; else g_fail++;
    logLine("[traveltest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, d);
}
const float DT = 1.0f / 60.0f;
}

int Game::runTraversalTests() {
    g_pass = g_fail = 0;
    logLine("[traveltest] ---- begin ----");
    bool savedMute = mute;
    mute = true;
    int savedMap = mapIndex;
    const int K_FWD = g_set.key[ACT_FORWARD], K_BACK = g_set.key[ACT_BACK], K_JUMP = g_set.key[ACT_JUMP], K_CROUCH = g_set.key[ACT_CROUCH];

    auto freshScene = [&]() {
        colliders.clear(); ramps.clear(); trav.clear(); enemies.clear();
        std::memset(keys, 0, sizeof(keys));
        std::memset(pressed, 0, sizeof(pressed));
        player = PlayerState();
        player.health = 100;
        state = ST_PLAY;
        mouseDX = mouseDY = 0;
    };
    auto step = [&](int frames) { for (int i = 0; i < frames; i++) { updatePlayer(DT); std::memset(pressed, 0, sizeof(pressed)); } };
    auto box = [&](float x0, float y0, float z0, float x1, float y1, float z1, unsigned char fl = 0) {
        AABB b{Vec3(x0, y0, z0), Vec3(x1, y1, z1)}; b.flags = fl; colliders.push_back(b);
    };
    // ladder scene: wall z in [-0.3, 0] up to 3 m, platform behind it at 3 m. Climber stands south (z > 0) facing -z (yaw 0).
    auto ladderScene = [&](bool withPlatform) {
        freshScene();
        box(-3, 0, -0.3f, 3, 3, 0);
        if (withPlatform) box(-3, 2.5f, -5, 3, 3, -0.3f);
        trav.addLadder(Vec3(0, 0, 0), 3.0f, 3, 0.9f, 0.3f);
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 0.6f);
        player.onGround = true;
    };

    // ---------------------------------------------------------------- 1. flags default-compatible
    {
        AABB d{Vec3(0, 0, 0), Vec3(1, 1, 1)};
        report("F1 AABB flags default to 0 (solid for everything)", d.flags == 0, "flags=%.0f", (float)d.flags);
        int flagged = 0, total = 0;
        for (int m = 0; m < MAP_COUNT; m++) {
            mapIndex = m; buildLevel();
            for (const AABB& b : colliders) { total++; if (b.flags) flagged++; }
        }
        report("F2 no collider of the shipped maps carries a flag", flagged == 0, "%.0f flagged of %.0f", (float)flagged, (float)total);
        report("F3 shipped maps register no ladders / kill volumes / water", trav.ladders.empty() && trav.kills.empty() && trav.waters.empty());
        // rayWorld == rayWorldBrute on the last map with flags off (the grid path takes the skip mask)
        int mism = 0;
        uint32_t s = 99u;
        auto rnd = [&]() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xffffff) / 16777216.0f; };
        for (int i = 0; i < 400; i++) {
            Vec3 ro(rnd() * 60 - 30, rnd() * 3 + 0.3f, rnd() * 60 - 30);
            Vec3 rd = normalize(Vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) + Vec3(0, 0.01f, 0));
            float t1 = 0, t2 = 0; Vec3 n1, n2;
            bool a = rayWorld(ro, rd, 80.0f, t1, n1), b = rayWorldBrute(ro, rd, 80.0f, t2, n2);
            if (a != b || (a && std::fabs(t1 - t2) > 1e-3f)) mism++;
        }
        report("F4 rayWorld still matches brute force on flag-free colliders", mism == 0, "%.0f mismatches of 400", (float)mism);
    }

    // ---------------------------------------------------------------- 2. glass / chain-link / flag behaviour
    {
        struct Case { const char* name; unsigned char fl; bool bullet, vision, player; } cases[] = {
            { "plain wall      (0)",                        0,                 true,  true,  true },
            { "glass solid     (NO_VISION)",                CFP_GLASS_SOLID,   true,  false, true },
            { "glass shoot-thru(NO_VISION|NO_BULLET)",      CFP_GLASS_SHOOT,   false, false, true },
            { "chain-link      (NO_VISION|NO_BULLET)",      CFP_CHAINLINK,     false, false, true },
            { "ghost for player(NO_PLAYER)",                CF_NO_PLAYER,      true,  true,  false },
            { "sight-only screen",                          CFP_VISION_ONLY,   false, true,  false },
        };
        for (const Case& c : cases) {
            freshScene();
            box(-4, 0, -5.2f, 4, 3, -5.0f, c.fl);
            buildCollisionGrid();
            Vec3 ro(0, 1.5f, 0), rd(0, 0, -1), n; float t = 0;
            bool hit = rayWorld(ro, rd, 20.0f, t, n);
            bool okB = hit == c.bullet && (!hit || std::fabs(t - 5.0f) < 0.01f);
            bool los = lineOfSight(Vec3(0, 1.5f, 0), Vec3(0, 1.5f, -9));
            bool okV = los == !c.vision;
            player.pos = Vec3(0, 0, -3.5f); player.onGround = true; player.yaw = 0;
            keys[K_FWD] = true;
            step(120);
            keys[K_FWD] = false;
            bool through = player.pos.z < -5.3f;
            bool okP = through == !c.player && (c.player ? player.pos.z > -5.0f + PR - 0.05f : true);
            char nm[200];
            snprintf(nm, sizeof nm, "G %s: bullet %s, sight %s, move %s", c.name, c.bullet ? "stops" : "passes", c.vision ? "blocked" : "clear", c.player ? "blocked" : "passes");
            report(nm, okB && okV && okP, "bullet=%.0f sight=%.0f z=%.2f", (float)okB, (float)okV, player.pos.z);
        }
        // a shoot-through pane must not hide a wall behind it
        freshScene();
        box(-4, 0, -5.2f, 4, 3, -5.0f, CFP_GLASS_SHOOT);
        box(-4, 0, -9.2f, 4, 3, -9.0f);
        buildCollisionGrid();
        float t = 0; Vec3 n;
        bool h = rayWorld(Vec3(0, 1.5f, 0), Vec3(0, 0, -1), 30.0f, t, n);
        report("G7 shoot-through glass: the ray continues to the wall behind (t=9)", h && std::fabs(t - 9.0f) < 0.01f, "t=%.2f", t);
        // nav ignores a CF_NO_NAV box
        freshScene();
        box(-1, 0, -1, 1, 3, 1);
        buildCollisionGrid(); buildNavGrid();
        int blkPlain = nav.blockedCount();
        freshScene();
        box(-1, 0, -1, 1, 3, 1, CF_NO_NAV);
        buildCollisionGrid(); buildNavGrid();
        int blkFlag = nav.blockedCount();
        report("G8 CF_NO_NAV collider is invisible to the nav planner (fewer ground-blocked cells)", blkFlag < blkPlain, "plain=%.0f flagged=%.0f", (float)blkPlain, (float)blkFlag);
    }

    // ---------------------------------------------------------------- 3. ladders
    {
        ladderScene(true);
        keys[K_FWD] = true;
        step(30);
        report("L1 facing the ladder + forward mounts it", trav.onLadder == 0, "onLadder=%.0f y=%.2f", (float)trav.onLadder, player.pos.y);
        float y0 = player.pos.y;
        step(30);
        float rate = (player.pos.y - y0) / 0.5f;
        report("L2 W climbs at ~2.6 m/s", trav.onLadder == 0 && rate > 2.4f && rate < 2.8f, "rate=%.2f y=%.2f", rate, player.pos.y);
        bool noClip = player.pos.z > 0.2f;
        for (int i = 0; i < 300 && trav.onLadder == 0; i++) step(1);
        keys[K_FWD] = false;
        step(40);
        report("L3 climb to the top lands on the platform, grounded, off the ladder",
               trav.onLadder == -1 && player.onGround && std::fabs(player.pos.y - 3.0f) < 0.05f && player.pos.z < -0.3f - PR + 0.05f,
               "y=%.2f z=%.2f", player.pos.y, player.pos.z);
        report("L4 the capsule stayed in front of the wall while climbing (no wall clip)", noClip, "z=%.2f", player.pos.z);
        // walk on after landing: not snagged
        player.yaw = 0.0f;             // fwd = -z: further across the platform
        keys[K_FWD] = true; step(60); keys[K_FWD] = false;
        report("L5 after the dismount the player walks freely across the platform", player.pos.z < -1.5f && std::fabs(player.pos.y - 3.0f) < 0.05f, "z=%.2f y=%.2f", player.pos.z, player.pos.y);

        // climb down from the top: back off the edge facing the wall
        ladderScene(true);
        player.pos = Vec3(0, 3.0f, -0.9f); player.yaw = 0.0f;     // facing -z? fwd=(0,0,-1) is the climbing direction (towards the wall side)... platform is at -z, so this faces away from the edge
        keys[K_BACK] = true;
        step(10);
        bool mounted = trav.onLadder == 0;
        step(25);
        float yd = player.pos.y;
        report("L6 top mount: BACK facing the wall from the landing hangs on the ladder and goes down", mounted && trav.onLadder == 0 && yd < 2.6f, "mounted=%.0f y=%.2f", (float)mounted, yd);
        for (int i = 0; i < 300 && trav.onLadder == 0; i++) step(1);
        keys[K_BACK] = false;
        step(5);
        report("L7 S climbs all the way down and steps off on the ground", trav.onLadder == -1 && player.onGround && std::fabs(player.pos.y) < 0.05f && player.pos.z > 0.0f, "y=%.2f z=%.2f", player.pos.y, player.pos.z);

        // walking onto the top from behind (FORWARD while facing away from the edge side)
        ladderScene(true);
        player.pos = Vec3(0, 3.0f, -1.0f); player.yaw = 3.14159265f;    // fwd=+z: towards the lip
        keys[K_FWD] = true;
        step(40);
        bool m2 = trav.onLadder == 0 || player.pos.y < 2.9f;
        keys[K_FWD] = false;
        step(1);
        report("L8 top mount: walking towards the edge (FORWARD) also climbs down", m2, "y=%.2f z=%.2f", player.pos.y, player.pos.z);

        // jump kicks off
        ladderScene(true);
        keys[K_FWD] = true; step(60);
        keys[K_FWD] = false;
        float yj = player.pos.y;
        pressed[K_JUMP] = true; keys[K_JUMP] = true;
        step(1);
        keys[K_JUMP] = false;
        bool off = trav.onLadder == -1 && player.vel.z > 2.0f && player.vel.y > 1.0f;
        step(120);
        report("L9 jump releases the ladder away from the wall and falls back to the ground", off && player.onGround && player.pos.y < 0.05f && player.pos.z > 0.5f, "off=%.0f y=%.2f z=%.2f", (float)off, player.pos.y, player.pos.z);

        // crouch halves the speed
        ladderScene(true);
        keys[K_FWD] = true; step(30);
        float yc0 = player.pos.y;
        keys[K_CROUCH] = true; step(60);
        float rc = (player.pos.y - yc0) / 1.0f;
        keys[K_CROUCH] = false; keys[K_FWD] = false;
        report("L10 crouching slows the climb to ~half", trav.onLadder == 0 && rc > 1.1f && rc < 1.5f, "rate=%.2f", rc);

        // no mount when facing away / beside the ladder / not pressing forward
        ladderScene(true);
        player.yaw = 3.14159265f; keys[K_FWD] = true; step(20);
        bool awayOk = trav.onLadder == -1;
        keys[K_FWD] = false;
        ladderScene(true);
        player.pos = Vec3(2.0f, 0, 0.6f); keys[K_FWD] = true; step(30);
        bool sideOk = trav.onLadder == -1;
        keys[K_FWD] = false;
        ladderScene(true);
        step(30);
        bool idleOk = trav.onLadder == -1;
        report("L11 no mount when facing away, standing beside the ladder, or idle", awayOk && sideOk && idleOk, "away=%.0f side=%.0f idle=%.0f", (float)awayOk, (float)sideOk, (float)idleOk);

        // no landing: stop at the top, never above it
        ladderScene(false);
        keys[K_FWD] = true; step(400); keys[K_FWD] = false;
        report("L12 without a landing the climber holds at the top (no pop over the lip)", trav.onLadder == 0 && player.pos.y <= 3.0f && player.pos.y > 2.9f, "y=%.3f", player.pos.y);

        // landing that is slightly blocked near the lip: falls back to the next free spot
        ladderScene(true);
        box(-0.6f, 3.0f, -0.9f, 0.6f, 4.0f, -0.35f);        // obstacle right behind the lip: the first three landing spots are blocked
        buildCollisionGrid();
        keys[K_FWD] = true; step(30);
        for (int i = 0; i < 400 && trav.onLadder == 0; i++) step(1);
        keys[K_FWD] = false; step(40);
        report("L13 a blocked first landing spot falls back to the next free one (no snag)", trav.onLadder == -1 && std::fabs(player.pos.y - 3.0f) < 0.05f && player.pos.z < -1.0f, "y=%.2f z=%.2f", player.pos.y, player.pos.z);
        // nav: ladders are not part of the planner graph (zombies take stairs); nothing to assert beyond not crashing
    }

    // ---------------------------------------------------------------- 4. kill / fall volumes
    {
        freshScene();
        trav.addKillVolume(AABB{Vec3(8, -50, -2), Vec3(12, 0.3f, 2)});
        buildCollisionGrid();
        player.pos = Vec3(10, 5.0f, 0); player.onGround = false;
        step(120);
        report("K1 falling into a kill volume kills the player with cause FELL", state == ST_DEAD && trav.lastCause == "FELL", "state=%.0f hp=%.0f", (float)state, player.health);
        bool feed = false;
        for (auto& k : hfx.killFeed) if (k.killer == "FELL") feed = true;
        report("K2 the kill feed names FELL as the killer", feed);

        freshScene();
        trav.addKillVolume(AABB{Vec3(8, -50, -2), Vec3(12, 0.3f, 2)});
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 0); player.onGround = true;
        step(120);
        report("K3 outside the volume nothing happens", state == ST_PLAY && player.health == 100.0f);

        freshScene();
        trav.addKillVolume(AABB{Vec3(-2, -5, -2), Vec3(2, 3, 2)}, 20.0f);
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 0); player.onGround = true;
        step(60);
        float hp = player.health;
        report("K4 damage volume drains ~dps per second (20 dps)", state == ST_PLAY && hp < 85.0f && hp > 70.0f, "hp=%.1f", hp);
        step(300);
        report("K5 a damage volume eventually kills (FELL)", state == ST_DEAD && trav.lastCause == "FELL", "state=%.0f", (float)state);

        freshScene();
        trav.addSafetyFloor(-10, -10, 10, 10, 0.1f);
        buildCollisionGrid();
        player.pos = Vec3(0, 3, 0); player.onGround = false;
        step(90);
        report("K6 safety floor kills whatever lands on the void ground inside it", state == ST_DEAD, "state=%.0f", (float)state);
        freshScene();
        trav.addSafetyFloor(-10, -10, 10, 10, 0.1f);
        box(-3, 0, -3, 3, 2.8f, 3);
        buildCollisionGrid();
        player.pos = Vec3(0, 2.8f, 0); player.onGround = true;
        step(90);
        report("K7 standing on a platform above the safety floor is safe", state == ST_PLAY && player.health == 100.0f, "y=%.2f", player.pos.y);

        freshScene();
        trav.addKillVolume(AABB{Vec3(-20, -50, -20), Vec3(20, 0.3f, 20)});
        buildCollisionGrid();
        Enemy e; e.zombie = true; e.alive = true; e.health = e.maxHealth = 100.0f; e.pos = Vec3(30, 0, 30);
        Enemy e2 = e; e2.pos = Vec3(5, 0, 5); e2.netId = 77;
        enemies.push_back(e); enemies.push_back(e2);
        player.pos = Vec3(30, 0, 29); player.onGround = true;
        step(2);
        report("K8 enemies inside a kill volume die, the ones outside live", !enemies[1].alive && enemies[0].alive, "e0=%.0f e1=%.0f", (float)enemies[0].alive, (float)enemies[1].alive);
        enemies.clear();
    }

    // ---------------------------------------------------------------- 5. water
    {
        freshScene();
        trav.addWater(-30, -30, 30, 30, 0.0f, -0.4f, 0.5f, SND_STEP_METAL);   // surface at feet level: not "under"
        trav.waters[0].surfaceY = 0.3f;                                        // shallow: 0.3 m deep, feet at y=0
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 20); player.onGround = true;
        keys[K_FWD] = true; step(180); keys[K_FWD] = false;
        float dWet = 20.0f - player.pos.z;
        freshScene();
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 20); player.onGround = true;
        keys[K_FWD] = true; step(180); keys[K_FWD] = false;
        float dDry = 20.0f - player.pos.z;
        report("W1 shallow water slows the walk (~0.5x)", dWet > 1.0f && dWet < dDry * 0.62f && dWet > dDry * 0.4f, "wet=%.2f dry=%.2f", dWet, dDry);
        freshScene();
        trav.addWater(-5, -5, 5, 5, 0.3f, -0.4f, 1.0f, SND_STEP_METAL);
        buildCollisionGrid();
        bool inSnd = stepSoundAt(Vec3(0, 0, 0)) == SND_STEP_METAL;
        bool outSnd = stepSoundAt(Vec3(8, 0, 0)) != SND_STEP_METAL || stepSoundAt(Vec3(8, 0, 0)) == stepSoundAt(Vec3(9, 0, 0));
        bool highSnd = stepSoundAt(Vec3(0, 1.0f, 0)) != SND_STEP_METAL;       // feet above the surface
        report("W2 water footstep sound id applies only under the surface and inside the plane", inSnd && outSnd && highSnd);
        float t = 0; Vec3 n;
        bool ray = rayWorld(Vec3(0, 1.0f, 0), Vec3(0, -1, 0), 5.0f, t, n);
        report("W3 water is visual only: a ray hits the ground plane (y=0.01), not the surface", ray && std::fabs(t - 0.99f) < 0.01f, "t=%.3f", t);
        // slow = 1 changes nothing
        freshScene();
        trav.addWater(-30, -30, 30, 30, 0.3f, -0.4f, 1.0f);
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 20); player.onGround = true;
        keys[K_FWD] = true; step(180); keys[K_FWD] = false;
        report("W4 slow=1 water leaves speed untouched", std::fabs((20.0f - player.pos.z) - dDry) < 0.01f, "%.3f vs %.3f", 20.0f - player.pos.z, dDry);
    }

    // ---------------------------------------------------------------- 6. low debris
    {
        // ground walk through 0.3 m debris
        freshScene();
        colliders.push_back(debrisBox(Vec3(-0.5f, 0, -3), Vec3(0.5f, 0.3f, -2.4f)));
        buildCollisionGrid();
        player.pos = Vec3(0, 0, 0); player.onGround = true; player.yaw = 0;
        keys[K_FWD] = true;
        float maxY = 0; for (int i = 0; i < 180; i++) { step(1); maxY = std::max(maxY, player.pos.y); }
        keys[K_FWD] = false;
        report("D1 walking over 0.3 m debris: never stopped, ends on the ground behind it", player.pos.z < -3.5f && std::fabs(player.pos.y) < 0.01f, "z=%.2f y=%.2f", player.pos.z, player.pos.y);
        // airborne low skim: 0.3 m debris, feet at 0.1 m: unflagged blocks (air step 0.12), flagged does not
        auto skim = [&](unsigned char fl, float h) {
            freshScene();
            AABB b{Vec3(-0.5f, 0, -3), Vec3(0.5f, h, -2.4f)}; b.flags = fl; colliders.push_back(b);
            buildCollisionGrid();
            player.pos = Vec3(0, 0.1f, -1.9f); player.onGround = false; player.vel = Vec3(0, 0.0f, -5.3f); player.yaw = 0;
            keys[K_FWD] = true; step(4); keys[K_FWD] = false;      // the first 4 frames are airborne: an unflagged box stops the capsule, debris does not
            return player.pos.z;
        };
        float zPlain = skim(0, 0.3f), zDebris = skim(CF_DEBRIS, 0.3f), zTall = skim(CF_DEBRIS, 0.8f);
        report("D2 airborne capsule skims 0.3 m debris (flagged passes, unflagged blocks)", zDebris < -2.2f && zPlain > -2.1f, "debris z=%.2f plain z=%.2f", zDebris, zPlain);
        report("D3 a flagged box taller than DEBRIS_MAX_H (0.8 m) still blocks", zTall > -2.4f, "z=%.2f", zTall);
        report("D4 threshold constant: debris limit 0.45 m is under the 0.5 m step height", DEBRIS_MAX_H < STEP_HEIGHT && DEBRIS_STEP > DEBRIS_MAX_H);
        // a bunch of debris cannot trap the player: strafe-walk a 6 m run through a field
        freshScene();
        for (int i = 0; i < 12; i++) colliders.push_back(debrisBox(Vec3(-3 + i * 0.5f, 0, -2.0f - (i % 3) * 0.7f), Vec3(-2.7f + i * 0.5f, 0.25f, -1.7f - (i % 3) * 0.7f)));
        buildCollisionGrid();
        player.pos = Vec3(-3, 0, 0); player.onGround = true; player.yaw = 0;
        keys[K_FWD] = true; step(120); keys[K_FWD] = false;
        report("D5 a debris field does not hold the capsule", player.pos.z < -4.2f, "z=%.2f", player.pos.z);
    }

    { extern int runWaterChecks(Game&); g_fail += runWaterChecks(*this); }   // water.cpp: swimming
    { extern int runMantleChecks(Game&); g_fail += runMantleChecks(*this); }   // mantle_check.cpp
    mute = savedMute;
    mapIndex = savedMap;
    freshScene();
    std::memset(keys, 0, sizeof(keys));
    logLine("[traveltest] ---- %d passed, %d failed ----", g_pass, g_fail);
    return g_fail;
}
