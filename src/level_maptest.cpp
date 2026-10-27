// Headless map sanity test.   Breach.exe --maptest --mute   (results go to mw4.log, exit code = number of failures)
// For every map: spawns inside bounds, not inside colliders, reachable on the nav grid from the player spawn,
// team spawns (ALPHA/BRAVO) not in view of each other, spawn list sanity.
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
#include "level_kit.h"

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[maptest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
}

int runMapTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[maptest] ---- begin ----");
    char nm[160], buf[200];
    for (int m = 0; m < MAP_COUNT; m++) {
        g.mapIndex = m;
        g.buildLevel();
        std::vector<Vec3> pts;
        std::vector<const char*> kinds;
        pts.push_back(g.playerSpawn); kinds.push_back("player");
        for (int i = 0; i < 9; i++) { pts.push_back(g.spawnPoints[i]); kinds.push_back("lan"); }
        for (int i = 0; i < g.enemySpawnCount; i++) { pts.push_back(g.enemySpawns[i]); kinds.push_back("enemy"); }
        int oob = 0, blocked = 0, unreach = 0;
        for (size_t i = 0; i < pts.size(); i++) {
            const Vec3& p = pts[i];
            if (std::fabs(p.x) > 35.0f || std::fabs(p.z) > 35.0f) { oob++; logLine("[maptest]   m%d %s#%d out of bounds (%.1f,%.1f)", m, kinds[i], (int)i, p.x, p.z); }
            if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[maptest]   m%d %s#%d inside collider (%.1f,%.1f,%.1f)", m, kinds[i], (int)i, p.x, p.y, p.z); }
            else if (i > 0) {
                std::vector<Vec3> path;
                bool ok = g.nav.findPath(g.playerSpawn, p, path) && !g.nav.lastPathPartial();
                if (!ok) { unreach++; logLine("[maptest]   m%d %s#%d unreachable (%.1f,%.1f,%.1f)", m, kinds[i], (int)i, p.x, p.y, p.z); }
            }
        }
        snprintf(nm, sizeof nm, "m%d spawns inside bounds", m); snprintf(buf, sizeof buf, "%d points, %d out", (int)pts.size(), oob); report(nm, oob == 0, buf);
        snprintf(nm, sizeof nm, "m%d spawns not inside colliders", m); snprintf(buf, sizeof buf, "%d blocked", blocked); report(nm, blocked == 0, buf);
        snprintf(nm, sizeof nm, "m%d spawns reachable from player spawn", m); snprintf(buf, sizeof buf, "%d unreachable", unreach); report(nm, unreach == 0, buf);
        // team spawns not in view of each other (eye height 1.6)
        Vec3 a = g.spawnPoints[0] + Vec3(0, 1.6f, 0), b = g.spawnPoints[1] + Vec3(0, 1.6f, 0);
        bool seen = g.lineOfSight(a, b);
        snprintf(nm, sizeof nm, "m%d team spawns out of view", m); snprintf(buf, sizeof buf, "dist %.1f los=%d", std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)), (int)seen); report(nm, !seen, buf);
        // enemy spawn list: distinct points, at least 8 m from the player spawn
        int dup = 0, close = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            Vec3 d = g.enemySpawns[i] - g.playerSpawn; d.y = 0;
            if (std::sqrt(d.x*d.x + d.z*d.z) < 8.0f) close++;
            for (int j = i + 1; j < g.enemySpawnCount; j++) { Vec3 e = g.enemySpawns[i] - g.enemySpawns[j]; if (std::fabs(e.x) + std::fabs(e.z) < 1.0f) dup++; }
        }
        snprintf(nm, sizeof nm, "m%d enemy spawn list sane", m); snprintf(buf, sizeof buf, "%d spawns, %d dup, %d near player", g.enemySpawnCount, dup, close); report(nm, g.enemySpawnCount >= 8 && dup == 0 && close == 0, buf);
        logLine("[maptest] m%d info: lamps=%d colliders=%d", m, (int)g.lamps.size(), (int)g.colliders.size());
        // map meta present
        const MapMeta& mm = mapMeta(m);
        snprintf(nm, sizeof nm, "m%d map meta", m); snprintf(buf, sizeof buf, "amb=%s thumb=%s", mm.ambienceId, mm.thumbKey); report(nm, mm.ambienceId && mm.thumbKey && mm.blurb, buf);
    }
    // E2 sightline: longest axis-aligned clear run at eye height (1.6 m) from a 2 m grid of free start points; street + dock must stay <= 60 m
    for (int m = 0; m < MAP_COUNT; m++) {
        g.mapIndex = m; g.buildLevel();
        float best = 0; Vec3 bs(0,0,0); int bd = 0;
        for (float x = -33; x <= 33; x += 2) for (float z = -33; z <= 33; z += 2) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1,0,0) : d == 1 ? Vec3(-1,0,0) : d == 2 ? Vec3(0,0,1) : Vec3(0,0,-1);
                float t = 80; Vec3 n;
                float lim = d == 0 ? 36.0f - x : d == 1 ? x + 36.0f : d == 2 ? 36.0f - z : z + 36.0f;
                if (!g.rayWorld(Vec3(x, 1.6f, z), dir, lim, t, n)) t = lim;
                if (m <= 1 && t > 60.0f) logLine("[maptest]   m%d long run %.1f from (%.0f,%.0f) dir %d", m, t, x, z, d);
                if (t > best) { best = t; bs = Vec3(x, 0, z); bd = d; }
            }
        }
        logLine("[maptest] m%d longest axis sightline %.1f m from (%.0f,%.0f) dir %d", m, best, bs.x, bs.z, bd);
        if (m <= 1) { snprintf(nm, sizeof nm, "m%d no sightline over 60 m", m); snprintf(buf, sizeof buf, "%.1f m", best); report(nm, best <= 60.0f, buf); }
    }
    logLine("[maptest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
