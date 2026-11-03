// DUSTLINE RANGE (firingrange) self-test. Runs headless inside buildLevelFiringRange when the environment variable MW4_FRTEST is set
// (e.g.  set MW4_FRTEST=1 & Breach.exe --maptest --mute ; results are written to mw4.log as "[frtest] ..."). MW4_FRDUMP=1 also writes an ASCII plan.
#include <cstdio>
#include <cstdarg>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <deque>
#include <algorithm>
#include <windows.h>
#define private public       // reads Game internals (colliders, keys, player, nav) like level_maptest.cpp
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "settings.h"
#include "traversal.h"
#include "pvp.h"

namespace {
int g_ok = 0, g_bad = 0;
void rep(const char* name, bool ok, const char* fmt = "", ...) {
    char d[200]; va_list ap; va_start(ap, fmt); vsnprintf(d, sizeof d, fmt, ap); va_end(ap);
    if (ok) g_ok++; else g_bad++;
    logLine("[frtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, d);
}
const float DT = 1.0f / 60.0f;
}

int frSelfTest(Game& g) {
    g_ok = g_bad = 0;
    const MapDef* md = mapDefByKey("firingrange");
    if (!md) return 0;
    char buf[200];
    logLine("[frtest] ---- DUSTLINE RANGE ----");
    const MapBounds& B = md->bounds;
    std::vector<Vec3> all = md->teamA; all.insert(all.end(), md->teamB.begin(), md->teamB.end());
    for (auto& p : md->ffaSpawns) all.push_back(p);
    for (auto& p : md->domPoints) all.push_back(p);

    // ---- ASCII plan (1 m cells)
    if (getenv("MW4_FRDUMP")) {
        for (float z = B.minZ + 0.5f; z < B.maxZ; z += 1.0f) {
            std::string row;
            for (float x = B.minX + 0.5f; x < B.maxX; x += 1.0f) {
                char c = g.circleBlocked(x, z, 0.0f, 0.34f, 1.8f, 0.5f) ? '#' : '.';
                for (auto& p : md->domPoints) if (std::fabs(p.x - x) < 0.5f && std::fabs(p.z - z) < 0.5f) c = 'D';
                for (auto& p : all) if (std::fabs(p.x - x) < 0.5f && std::fabs(p.z - z) < 0.5f && c == '.') c = 's';
                row += c;
            }
            logLine("[frdump] %s", row.c_str());
        }
    }
    // ---- distinct routes team A -> team B (same method as level_maptest.cpp): block the middle half of each found path, search again
    {
        const int NX = (int)std::ceil(B.maxX - B.minX), NZ = (int)std::ceil(B.maxZ - B.minZ);
        std::vector<char> blk((size_t)NX * NZ, 0), extra((size_t)NX * NZ, 0);
        for (int cz = 0; cz < NZ; cz++) for (int cx = 0; cx < NX; cx++) blk[(size_t)cz * NX + cx] = g.circleBlocked(B.minX + cx + 0.5f, B.minZ + cz + 0.5f, 0.0f, 0.34f, 1.8f, 0.5f) ? 1 : 0;
        auto cx_ = [&](float x) { return std::max(0, std::min(NX - 1, (int)std::floor(x - B.minX))); };
        auto cz_ = [&](float z) { return std::max(0, std::min(NZ - 1, (int)std::floor(z - B.minZ))); };
        std::vector<std::vector<int>> paths;
        for (int r = 0; r < 5; r++) {
            std::vector<int> prev((size_t)NX * NZ, -2), path;
            int s0 = cz_(md->teamA[0].z) * NX + cx_(md->teamA[0].x), t = cz_(md->teamB[0].z) * NX + cx_(md->teamB[0].x);
            std::deque<int> q; q.push_back(s0); prev[s0] = -1;
            while (!q.empty() && prev[t] == -2) {
                int c = q.front(); q.pop_front(); int x = c % NX, z = c / NX;
                const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
                for (int d = 0; d < 4; d++) { int nx = x + dx[d], nz = z + dz[d]; if (nx < 0 || nz < 0 || nx >= NX || nz >= NZ) continue; int ni = nz * NX + nx;
                    if (prev[ni] != -2 || (blk[ni] && ni != t) || (extra[ni] && ni != t)) continue; prev[ni] = c; q.push_back(ni); }
            }
            if (prev[t] == -2) {
                if (getenv("MW4_FRDUMP")) {
                    logLine("[frroute] route %d not found; reachable cells from team A start:", r + 1);
                    for (int z = 0; z < NZ; z++) { std::string row; for (int x = 0; x < NX; x++) { int i2 = z * NX + x; row += blk[i2] ? '#' : extra[i2] ? 'x' : prev[i2] != -2 ? '+' : '.'; } logLine("[frroute] %s", row.c_str()); }
                }
                break;
            }
            for (int c = t; c != -1; c = prev[c]) path.push_back(c);
            std::reverse(path.begin(), path.end());
            paths.push_back(path);
            for (size_t i = path.size() / 4; i < path.size() * 3 / 4; i++) { int x = path[i] % NX, z = path[i] / NX;
                for (int oz = -2; oz <= 2; oz++) for (int ox = -2; ox <= 2; ox++) { int nx = x + ox, nz = z + oz; if (nx >= 0 && nz >= 0 && nx < NX && nz < NZ) extra[(size_t)nz * NX + nx] = 1; } }
        }
        snprintf(buf, sizeof buf, "%d routes", (int)paths.size()); rep("at least 3 distinct routes between the spawns", paths.size() >= 3, buf);
        if (getenv("MW4_FRDUMP")) for (size_t r = 0; r < paths.size(); r++) {
            std::vector<std::string> rows(NZ, std::string(NX, ' '));
            for (int z = 0; z < NZ; z++) for (int x = 0; x < NX; x++) rows[z][x] = blk[(size_t)z * NX + x] ? '#' : '.';
            for (int c : paths[r]) rows[c / NX][c % NX] = '*';
            logLine("[frroute] route %d length %d", (int)r + 1, (int)paths[r].size());
            for (auto& rw : rows) logLine("[frroute] %s", rw.c_str());
        }
    }
    // ---- nav connectivity between every spawn / candidate / dom point
    {
        int bad = 0, n = 0;
        for (size_t i = 0; i < all.size(); i++) for (size_t j = i + 1; j < all.size(); j++) {
            std::vector<Vec3> path; n++;
            if (!(g.nav.findPath(all[i], all[j], path) && !g.nav.lastPathPartial())) { bad++; logLine("[frtest]   no path (%.1f,%.1f) -> (%.1f,%.1f)", all[i].x, all[i].z, all[j].x, all[j].z); }
        }
        snprintf(buf, sizeof buf, "%d pairs, %d without a path", n, bad); rep("nav connects all spawns, FFA candidates and domination points", bad == 0, buf);
    }
    // ---- spawn-to-spawn LOS (team vs team, FFA vs FFA beyond 12 m is only logged)
    {
        int los = 0;
        for (auto& a : md->teamA) for (auto& b : md->teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) los++;
        snprintf(buf, sizeof buf, "%d visible", los); rep("no team A / team B spawn line of sight", los == 0, buf);
        int ffaLos = 0, pairs = 0;
        for (size_t i = 0; i < md->ffaSpawns.size(); i++) for (size_t j = i + 1; j < md->ffaSpawns.size(); j++) {
            pairs++;
            if (g.lineOfSight(md->ffaSpawns[i] + Vec3(0, 1.6f, 0), md->ffaSpawns[j] + Vec3(0, 1.6f, 0))) ffaLos++;
        }
        logLine("[frtest] info: FFA candidate pairs in mutual view %d of %d", ffaLos, pairs);
    }
    // ---- sightlines: longest axis-aligned eye-height run in x and z
    {
        float bx = 0, bz = 0; Vec3 px, pz;
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 1.0f) for (float x = B.minX + 1; x <= B.maxX - 1; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 90; Vec3 n; float lim = B.maxX - x;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            if (t > bx) { bx = t; px = Vec3(x, 0, z); }
            if (t > 40.0f) logLine("[frtest]   long x run %.1f at z=%.0f from x=%.0f", t, z, x);
        }
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 90; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > bz) { bz = t; pz = Vec3(x, 0, z); }
            if (t > 40.0f) logLine("[frtest]   long z run %.1f at x=%.0f from z=%.0f", t, x, z);
        }
        snprintf(buf, sizeof buf, "x %.1f m from (%.0f,%.0f); z %.1f m from (%.0f,%.0f)", bx, px.x, px.z, bz, pz.x, pz.z);
        rep("longest eye-height sightline under 40 m (x) and 40 m (z)", bx <= 40.0f && bz <= 40.0f, buf);
    }
    // ---- real physics: stair climb, ladder climb, deck walk
    {
        const int K_FWD = g_set.key[ACT_FORWARD];
        auto reset = [&]() { std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed)); g.player = PlayerState(); g.player.health = 100; g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.trav.onLadder = -1; g.trav.mountCd = 0; };
        auto step = [&](int n) { for (int i = 0; i < n; i++) { g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed)); } };
        // shoot-house stair (north-east house, rising +x from x 23): walk from the foot to the landing
        reset();
        g.player.pos = Vec3(22.8f, 0, -10.5f); g.player.yaw = -1.5708f; g.player.onGround = true;
        g.keys[K_FWD] = true; step(260); g.keys[K_FWD] = false; step(20);
        snprintf(buf, sizeof buf, "end (%.2f, %.2f, %.2f)", g.player.pos.x, g.player.pos.y, g.player.pos.z);
        rep("shoot-house stair: walking forward reaches the upper floor (y 3.0)", std::fabs(g.player.pos.y - 3.0f) < 0.1f && g.player.pos.x > 28.0f, buf);
        // and the mirrored one in the south-west house (rising -x from x -23)
        reset();
        g.player.pos = Vec3(-22.8f, 0, 10.5f); g.player.yaw = 1.5708f; g.player.onGround = true;
        g.keys[K_FWD] = true; step(260); g.keys[K_FWD] = false; step(20);
        snprintf(buf, sizeof buf, "end (%.2f, %.2f, %.2f)", g.player.pos.x, g.player.pos.y, g.player.pos.z);
        rep("mirrored shoot-house stair reaches the upper floor", std::fabs(g.player.pos.y - 3.0f) < 0.1f && g.player.pos.x < -28.0f, buf);
        // tower ladder: south face, climber faces -z (yaw 0)
        reset();
        g.player.pos = Vec3(0, 0, 3.9f); g.player.yaw = 0.0f; g.player.onGround = true;
        g.keys[K_FWD] = true; step(30);
        bool mounted = g.trav.onLadder == 0;
        for (int i = 0; i < 400 && g.trav.onLadder == 0; i++) step(1);
        g.keys[K_FWD] = false; step(40);
        snprintf(buf, sizeof buf, "mounted=%d end (%.2f, %.2f, %.2f) ground=%d", (int)mounted, g.player.pos.x, g.player.pos.y, g.player.pos.z, (int)g.player.onGround);
        bool topOk = mounted && g.player.onGround && std::fabs(g.player.pos.y - 3.3f) < 0.08f && std::fabs(g.player.pos.x) < 3.3f && std::fabs(g.player.pos.z) < 3.3f;
        rep("tower ladder: mount, climb, land on the 3.3 m deck", topOk, buf);
        // walk round the deck: forward along the walkway (turn east) and check the player stays on the deck
        g.player.yaw = -1.5708f; g.keys[K_FWD] = true; step(50); g.keys[K_FWD] = false; step(10);
        snprintf(buf, sizeof buf, "(%.2f, %.2f, %.2f)", g.player.pos.x, g.player.pos.y, g.player.pos.z);
        rep("deck walkway is walkable after the dismount", std::fabs(g.player.pos.y - 3.3f) < 0.08f && g.player.pos.x > 0.5f, buf);
        // climb down again from the landing: back off the edge
        reset();
        g.player.pos = Vec3(0, 3.3f, 2.6f); g.player.yaw = 3.14159f; g.player.onGround = true;      // standing on the walkway, facing +z (away from the cabin)
        const int K_BACK = g_set.key[ACT_BACK];
        g.keys[K_FWD] = true;
        for (int i = 0; i < 90 && g.trav.onLadder != 0; i++) step(1);
        bool hung = g.trav.onLadder == 0;
        g.keys[K_FWD] = false; g.keys[K_BACK] = true;
        for (int i = 0; i < 400 && g.trav.onLadder == 0; i++) step(1);
        g.keys[K_BACK] = false; step(30);
        snprintf(buf, sizeof buf, "(%.2f, %.2f, %.2f) ladder=%d", g.player.pos.x, g.player.pos.y, g.player.pos.z, g.trav.onLadder);
        rep("deck: walking off the ladder head hangs on the ladder and climbs down to the ground", hung && g.player.pos.y < 0.1f && g.player.pos.z > 3.3f && g.player.health == 100, buf);
        reset();
    }
    // ---- PvP rules: authoring check with real nav travel time + spawn selection with enemies on the objectives
    {
        const PvpRules* pr = pvpRulesForMap(md->id);
        std::string err;
        auto ptime = [&](const Vec3& a, const Vec3& b) { std::vector<Vec3> p; if (!g.nav.findPath(a, b, p)) return 999.0f; float L = 0; Vec3 c = a; for (auto& q : p) { L += std::sqrt((q.x - c.x) * (q.x - c.x) + (q.z - c.z) * (q.z - c.z)); c = q; } return L / 5.0f; };
        bool ok = pr && pvpValidateRules(*pr, err, ptime);
        rep("pvpValidateRules with nav travel times (A/C mirrored, B equidistant)", ok, "%s", ok ? "ok" : err.c_str());
        if (pr) {
            PvpLosFn los = [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a, b); };   // pvpPickSpawn adds the eye height itself
            int unsafe = 0, picks = 0;
            for (int mode = 0; mode < PVP_COUNT; mode++) for (int team = 0; team < 2; team++) {
                if(!pr->supports(mode))continue;
                PvpSpawnHistory h;
                std::vector<Vec3> enemies = { md->domPoints[0], md->domPoints[1], md->domPoints[2] };
                for (int i = 0; i < 12; i++) { PvpSpawnResult r = pvpPickSpawn(*pr, mode, team, enemies, {}, los, h); picks++; if (!r.safe || r.fallback) unsafe++; if (!r.safe || r.fallback) logLine("[frtest]   unsafe pick mode %d team %d at (%.1f,%.1f) idx %d fb %d note %s", mode, team, r.spawn.pos.x, r.spawn.pos.z, r.index, (int)r.fallback, r.note.c_str()); h.recent.push_back(r.spawn.pos); if (h.recent.size() > 4) h.recent.erase(h.recent.begin()); }
            }
            snprintf(buf, sizeof buf, "%d picks, %d unsafe / fallback", picks, unsafe);
            rep("spawn selection finds a safe spawn with enemies on A, B, C", unsafe == 0, buf);
        }
    }
    // ---- colliders / draw proxy
    {
        extern int g_frTris, g_frVerts, g_frDraws;
        int mesh = g_frDraws; long idx = g_frTris;
        int cheapest = 0;
        for (auto& c : g.colliders) { Vec3 s = c.size(); if (s.x < 0.01f || s.y < 0.01f || s.z < 0.01f) cheapest++; }
        logLine("[frtest] perf proxy: colliders=%d (degenerate %d) draw-calls(level meshes)=%d triangles=%ld lamps=%d", (int)g.colliders.size(), cheapest, mesh, idx, (int)g.lamps.size());
        logLine("[frtest] vertices=%d", g_frVerts);
        int saved = g.mapIndex;
        g.mapIndex = MAP_NIGHT; g.buildLevel();
        int ncol = (int)g.colliders.size();
        logLine("[frtest] night depot baseline: colliders=%d lamps=%d (mesh sizes are not measurable headless)", ncol, (int)g.lamps.size());
        g.mapIndex = saved; g.buildLevel();
        rep("collider count within 2x of the night depot", (int)g.colliders.size() <= ncol * 2, "%d vs %d", (int)g.colliders.size(), ncol);
    }
    logLine("[frtest] %d passed, %d failed", g_ok, g_bad);
    return g_bad;
}
