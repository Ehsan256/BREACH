// SKYLINE SPAN (highrise) self-test. Runs headless inside buildLevelHighrise when MW4_HRTEST is set
// (e.g.  set MW4_HRTEST=1 & Breach.exe --maptest --mute ; results go to mw4.log as "[hrtest] ..."). Not part of the default suites.
#include <cstdio>
#include <cstdarg>
#include <string>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <windows.h>
#define private public       // reads Game internals (colliders, nav, trav) like level_maptest.cpp
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"

struct HighriseStats { int items = 0, colliders = 0, verts = 0, tris = 0, drawCalls = 0, stairFlights = 0, volumes = 0, ladders = 0, lamps = 0; };
extern HighriseStats g_hrStats;
std::vector<GeoItem> highriseManifest();

namespace {
int g_ok = 0, g_bad = 0;
void rep(const char* name, bool ok, const char* fmt = "", ...) {
    char d[240]; va_list ap; va_start(ap, fmt); vsnprintf(d, sizeof d, fmt, ap); va_end(ap);
    if (ok) g_ok++; else g_bad++;
    logLine("[hrtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, d);
}
const float R = 8.0f, L = 4.4f;
}

int hrSelfTest(Game& g) {
    g_ok = g_bad = 0;
    const MapDef* md = mapDefByKey("highrise");
    if (!md) return 0;
    const int mi = md->id;
    char buf[240];
    logLine("[hrtest] ---- SKYLINE SPAN ----");
    // ---- perf proxy: this map vs the night depot baseline (build night, read, rebuild this map)
    int myCol = (int)g.colliders.size();
    int nCol = 0, nTris = 0, nDraw = 0, nLamps = 0;
    g.mapIndex = MAP_NIGHT; g.buildLevel();
    nCol = (int)g.colliders.size(); nLamps = (int)g.lamps.size();
    for (int i = 0; i < MAT_COUNT; i++) { if (g.levelMeshes[i].indexCount > 0) nDraw++; nTris += g.levelMeshes[i].indexCount / 3; }
    int nNavNodes = g.nav.nodeCount();
    g.mapIndex = mi; g.buildLevel();
    int myTris = 0, myDraw = 0;
    for (int i = 0; i < MAT_COUNT; i++) { if (g.levelMeshes[i].indexCount > 0) myDraw++; myTris += g.levelMeshes[i].indexCount / 3; }
    logLine("[hrtest] perf: highrise colliders=%d tris=%d draws=%d lamps=%d navNodes=%d | night depot colliders=%d tris=%d draws=%d lamps=%d navNodes=%d",
            myCol, myTris, myDraw, (int)g.lamps.size(), g.nav.nodeCount(), nCol, nTris, nDraw, nLamps, nNavNodes);
    // headless runs upload no GL meshes (indexCount stays 0): use the builder stats of this map and the night depot's logged "[level night] triangles=93340"
    const int nightTris = 93340;
    snprintf(buf, sizeof buf, "colliders %d vs %d, tris %d vs %d (night, from the validate log), draw calls %d (material meshes, max %d)", myCol, nCol, g_hrStats.tris, nightTris, g_hrStats.drawCalls, (int)MAT_COUNT);
    rep("frame-time proxy: colliders within 1.5x and triangles under the night depot", myCol <= nCol * 3 / 2 + 50 && g_hrStats.tris <= nightTris, buf);

    // ---- manifest
    {
        std::vector<GeoItem> items = highriseManifest();
        std::vector<std::string> probs;
        int np = validateManifest(items, &probs);
        for (auto& p : probs) logLine("[hrtest]   manifest: %s", p.c_str());
        int cat[GC_COUNT] = {};
        for (auto& it : items) cat[it.cat]++;
        snprintf(buf, sizeof buf, "%d items (wall %d floor %d door %d window %d stairs %d cover %d prop %d volume %d), %d problems", (int)items.size(),
                 cat[GC_WALL], cat[GC_FLOOR], cat[GC_DOOR], cat[GC_WINDOW], cat[GC_STAIRS], cat[GC_COVER], cat[GC_PROP], cat[GC_VOLUME], np);
        rep("manifest valid", np == 0, buf);
    }
    // ---- points
    std::vector<Vec3> pts;
    for (auto& p : md->teamA) pts.push_back(p);
    for (auto& p : md->teamB) pts.push_back(p);
    for (auto& p : md->ffaSpawns) pts.push_back(p);
    for (auto& p : md->domPoints) pts.push_back(p);
    int blocked = 0, unreach = 0, unreachB = 0;
    for (auto& p : pts) {
        if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[hrtest]   blocked (%.1f,%.1f,%.1f)", p.x, p.y, p.z); }
        std::vector<Vec3> path;
        if (!(g.nav.findPath(md->teamA[0], p, path) && !g.nav.lastPathPartial())) { unreach++; logLine("[hrtest]   unreachable from A0 (%.1f,%.1f,%.1f)", p.x, p.y, p.z); }
        if (!(g.nav.findPath(md->teamB[0], p, path) && !g.nav.lastPathPartial())) { unreachB++; logLine("[hrtest]   unreachable from B0 (%.1f,%.1f,%.1f)", p.x, p.y, p.z); }
    }
    snprintf(buf, sizeof buf, "%d points, %d blocked", (int)pts.size(), blocked); rep("spawns / ffa / domination free of colliders", blocked == 0, buf);
    snprintf(buf, sizeof buf, "%d from A0, %d from B0 unreachable", unreach, unreachB); rep("nav connects every spawn and domination point both ways", unreach == 0 && unreachB == 0, buf);
    // ---- spawn-to-spawn LOS
    {
        int seen = 0, pairs = 0;
        std::vector<Vec3> all = md->teamA; all.insert(all.end(), md->teamB.begin(), md->teamB.end());
        for (auto& a : md->teamA) for (auto& b : md->teamB) {
            pairs++;
            if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) seen++;
        }
        int ffaSeen = 0;
        for (auto& f : md->ffaSpawns) for (auto& t : all) if (g.lineOfSight(f + Vec3(0, 1.6f, 0), t + Vec3(0, 1.6f, 0))) ffaSeen++;
        snprintf(buf, sizeof buf, "%d/%d team pairs see each other; %d ffa<->team lines open", seen, pairs, ffaSeen);
        rep("spawn-to-spawn no line of sight", seen == 0, buf);
        int exposed = 0;
        for (float z = -8.0f; z <= 8.0f; z += 2.0f) for (float x = -43.0f; x <= -36.0f; x += 2.0f)
            if (g.lineOfSight(Vec3(x, R + 1.6f, z), Vec3(-x, R + 1.6f, -z))) exposed++;
        snprintf(buf, sizeof buf, "%d court cells see the mirrored cell", exposed); rep("spawn courts mutually blind", exposed == 0, buf);
    }
    // ---- routes: team A -> team B through each crossing
    {
        struct W { const char* n; Vec3 p; } ws[] = { {"centre deck", Vec3(0, R, -2.0f)}, {"north bridge", Vec3(0, R, -22.5f)}, {"south bridge", Vec3(0, R, 22.5f)}, {"tunnel", Vec3(0, L, 0)},
                                                      {"north ledge", Vec3(-25.0f, R, -30.8f)} };
        std::vector<Vec3> p1, p2;
        int okN = 0;
        for (auto& w : ws) {
            bool a = g.nav.findPath(md->teamA[2], w.p, p1) && !g.nav.lastPathPartial();
            float la = a ? g.nav.pathLength(md->teamA[2], p1) : -1;
            bool b = a && g.nav.findPath(w.p, md->teamB[2], p2) && !g.nav.lastPathPartial();
            float lb = b ? g.nav.pathLength(w.p, p2) : -1;
            logLine("[hrtest]   route via %-12s %s  A->wp %.1f m, wp->B %.1f m", w.n, (a && b) ? "OK" : "NO", la, lb);
            if (a && b) okN++;
        }
        snprintf(buf, sizeof buf, "%d of 5 waypoints usable (centre deck, north, south, tunnel, north ledge)", okN);
        rep("at least 3 connected routes team A -> team B", okN >= 4, buf);
    }
    // ---- stairs (physics): walk each flight with the real ground query
    {
        struct F { const char* n; float x0, x1, z; } fl[] = {
            {"A west", -29.64f, -23.6f, 0.0f}, {"A east", 29.64f, 23.6f, 0.0f},
            {"B west-n", -10.86f, -16.9f, -5.1f}, {"B west-s", -10.86f, -16.9f, 5.1f}, {"B east-n", 10.86f, 16.9f, -5.1f}, {"B east-s", 10.86f, 16.9f, 5.1f} };
        int good = 0;
        for (auto& f : fl) {
            float y = L, maxStep = 0, prev = L; bool mono = true;
            int n = 120;
            for (int i = 0; i <= n; i++) {
                float x = f.x0 + (f.x1 - f.x0) * i / n;
                y = g.groundHeightAt(x, f.z, 0.3f, y);
                if (y < prev - 0.01f) mono = false;
                maxStep = std::max(maxStep, y - prev); prev = y;
            }
            bool ok = mono && y >= R - 0.02f && maxStep <= 0.31f;
            logLine("[hrtest]   stair %-9s top y %.3f max rise per sample %.3f %s", f.n, y, maxStep, ok ? "OK" : "BAD");
            if (ok) good++;
        }
        snprintf(buf, sizeof buf, "%d of 6 flights climb hall -> roof", good); rep("stair traversal (12 risers, landing flush)", good == 6, buf);
    }
    // ---- ladders
    {
        bool two = g.trav.ladders.size() == 2;
        int landOk = 0;
        for (auto& l : g.trav.ladders) {
            float dz = l.dir == 2 ? 1.0f : -1.0f;        // climber faces dz; the landing is behind the wall (further along dz)
            Vec3 land(l.pos.x, l.top, l.pos.z + dz * (l.lip + 0.45f));
            Vec3 foot(l.pos.x, l.pos.y, l.pos.z - dz * 0.8f);
            std::vector<Vec3> path;
            bool reach = g.nav.findPath(md->teamA[0], foot, path) && !g.nav.lastPathPartial();
            bool free = !g.circleBlocked(land.x, land.z, land.y, 0.34f, 1.8f, 0.5f);
            logLine("[hrtest]   ladder at (%.1f,%.1f,%.1f) dir %d top %.1f: landing free=%d foot reachable=%d", l.pos.x, l.pos.y, l.pos.z, l.dir, l.top, (int)free, (int)reach);
            if (free && reach) landOk++;
        }
        snprintf(buf, sizeof buf, "%d ladders, %d with free landing + reachable foot", (int)g.trav.ladders.size(), landOk);
        rep("ladders to both lookout roofs", two && landOk == 2, buf);
    }
    // ---- kill volumes / falls
    {
        auto killed = [&](Vec3 p) { for (auto& k : g.trav.kills) if (k.box.contains(p)) return true; return false; };
        bool gapKill = killed(Vec3(0, 6.0f, -10.0f)) && killed(Vec3(0, 6.0f, 10.0f));
        bool bridgesSafe = !killed(Vec3(0, R, -22.5f)) && !killed(Vec3(0, R, 22.5f)) && !killed(Vec3(0, R, 0)) && !killed(Vec3(0, L, 0));
        bool rimKill = killed(Vec3(-26.0f, 7.0f, -32.6f)) && killed(Vec3(-46.0f, 7.0f, 0.0f)) && killed(Vec3(46.0f, 7.0f, 10.0f)) && killed(Vec3(10.0f, 7.0f, 33.0f));
        bool floorKill = killed(Vec3(-20.0f, 2.0f, 20.0f));
        bool hallSafe = !killed(Vec3(-20.0f, L, 0)) && !killed(Vec3(-12.0f, L, 4.0f));
        snprintf(buf, sizeof buf, "gap %d bridges-safe %d rim %d floor %d hall-safe %d, %d volumes", (int)gapKill, (int)bridgesSafe, (int)rimKill, (int)floorKill, (int)hallSafe, (int)g.trav.kills.size());
        rep("fall / kill volumes cover every edge and spare walkable floors", gapKill && bridgesSafe && rimKill && floorKill && hallSafe, buf);
        int leaks = 0;
        auto leak = [&](float x, float z, float dx, float dz, const char* what) {
            Vec3 o(x, R + 0.6f, z), d(dx, 0, dz); float t; Vec3 n;
            if (!g.rayWorld(o, d, 3.0f, t, n)) { leaks++; logLine("[hrtest]   open edge at %s (%.1f,%.1f)", what, x, z); }
        };
        for (float x = -43.0f; x <= -10.0f; x += 3.0f) { if (x > -27.6f && x < -24.4f) continue; leak(x, -31.4f, 0, -1, "north ledge"); leak(-x, 31.4f, 0, 1, "south ledge"); }
        leak(0.0f, 2.9f, 0, 1, "centre deck"); leak(0.0f, -2.9f, 0, -1, "centre deck");
        for (float x = -8.0f; x <= 8.0f; x += 2.0f) { leak(x, -23.7f, 0, -1, "north bridge"); leak(x, -21.3f, 0, 1, "north bridge"); leak(x, 20.9f, 0, -1, "south bridge"); leak(x, 24.1f, 0, 1, "south bridge"); }
        snprintf(buf, sizeof buf, "%d leaks", leaks);
        rep("guard rails block every routed edge (deliberate ledge gap excepted)", leaks == 0, buf);
        float t; Vec3 n;
        bool openGap = !g.rayWorld(Vec3(-26.0f, R + 0.6f, -31.4f), Vec3(0, 0, -1), 3.0f, t, n);
        rep("deliberate open ledge section (fall volume below)", openGap, openGap ? "ray free" : "ray blocked");
    }
    // ---- sightlines at roof eye height
    {
        float best = 0; Vec3 bs; int bd = 0; int over45 = 0, over60 = 0, cells = 0;
        const MapBounds& B = md->bounds;
        for (float x = B.minX + 2; x <= B.maxX - 2; x += 2) for (float z = B.minZ + 2; z <= B.maxZ - 2; z += 2) {
            if (g.groundHeightAt(x, z, 0.3f, R, 0.5f) < R - 0.05f || g.circleBlocked(x, z, R, 0.3f, 1.8f, 0.5f)) continue;
            cells++;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
                float lim = d == 0 ? B.maxX - x : d == 1 ? x - B.minX : d == 2 ? B.maxZ - z : z - B.minZ;
                float t = lim; Vec3 n;
                if (!g.rayWorld(Vec3(x, R + 1.6f, z), dir, lim, t, n)) t = lim;
                if (t > 45) over45++;
                if (t > 60) over60++;
                if (t > best) { best = t; bs = Vec3(x, R, z); bd = d; }
            }
        }
        {   // east-west runs over 40 m (the shared PvP harness limit), one line per offender
            int shown = 0;
            for (float z = B.minZ + 1; z <= B.maxZ - 1 && shown < 14; z += 1.0f) {
                float w = 0, wx = 0;
                for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) {
                    if (g.groundHeightAt(x, z, 0.3f, R, 0.5f) < R - 0.05f || g.circleBlocked(x, z, R, 0.3f, 1.8f, 0.5f)) continue;
                    float t = B.maxX - x; Vec3 n;
                    if (!g.rayWorld(Vec3(x, R + 1.6f, z), Vec3(1, 0, 0), B.maxX - x, t, n)) t = B.maxX - x;
                    if (t > w) { w = t; wx = x; }
                }
                if (w > 40.0f) { logLine("[hrtest]   x-run %.1f m at z=%.0f from x=%.0f", w, z, wx); shown++; }
            }
        }
        snprintf(buf, sizeof buf, "longest %.1f m from (%.0f,%.0f) dir %d; %d of %d cells x4 dirs over 45 m, %d over 60 m", best, bs.x, bs.z, bd, over45, cells, over60);
        rep("no axis sightline over 60 m at roof eye height", best <= 60.0f, buf);
        float hb = 0;
        for (float x = -29.0f; x <= -10.0f; x += 1.0f) for (float z = -5.0f; z <= 5.0f; z += 1.0f) {
            if (g.circleBlocked(x, z, L, 0.3f, 1.8f, 0.5f)) continue;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
                float t = 40; Vec3 n;
                if (!g.rayWorld(Vec3(x, L + 1.6f, z), dir, 40.0f, t, n)) t = 40.0f;
                hb = std::max(hb, t);
            }
        }
        logLine("[hrtest] longest hall sightline %.1f m (hall + tunnel)", hb);
    }
    // ---- cover rhythm along the lanes: eye-height blockers on z = -18 / +18 between x -44 and -10
    for (int s = -1; s <= 1; s += 2) {
        float z = s * 18.0f; float x = -44.0f;
        std::string hits;
        while (x < -10.0f) {
            float t; Vec3 n;
            if (!g.rayWorld(Vec3(x, R + 1.6f, z), Vec3(1, 0, 0), -10.0f - x, t, n)) break;
            char b[24]; snprintf(b, sizeof b, " %.1f", x + t); hits += b; x += t + 1.0f;
        }
        logLine("[hrtest] lane z=%+.0f eye-height blockers (x):%s", z, hits.c_str());
    }
    // ---- domination travel times (pvpValidateRules with real nav path time)
    {
        const PvpRules* pr = pvpRulesForMap(mi);
        std::string err;
        bool ok = false;
        if (pr) {
            auto pathTime = [&](const Vec3& a, const Vec3& b) {
                std::vector<Vec3> path;
                if (!g.nav.findPath(a, b, path) || g.nav.lastPathPartial()) return 9999.0f;
                return g.nav.pathLength(a, path) / 5.0f;
            };
            ok = pvpValidateRules(*pr, err, pathTime);
            for (int t = 0; t < 2; t++) {
                char line[200]; snprintf(line, sizeof line, "team %c to A/B/C:", 'A' + t);
                std::string s = line;
                for (auto& pt : pr->points) { snprintf(line, sizeof line, " %.1fs", pathTime(pr->team[t][0].pos, pt.pos)); s += line; }
                logLine("[hrtest] %s", s.c_str());
            }
        }
        rep("PvpRules valid (counts, domination, mirrored travel)", pr && ok, err.c_str());
        if (pr) {
            PvpSpawnHistory h; std::vector<Vec3> en = { Vec3(20.0f, R, 0.0f) }, fr;
            PvpLosFn los = [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0)); };
            PvpSpawnResult r0 = pvpPickSpawn(*pr, PVP_TDM, 0, en, fr, los, h);
            PvpSpawnResult r1 = pvpPickSpawn(*pr, PVP_FFA, -1, en, fr, los, h);
            snprintf(buf, sizeof buf, "tdm idx %d safe %d, ffa idx %d safe %d", r0.index, (int)r0.safe, r1.index, (int)r1.safe);
            rep("spawn selection finds safe spawns", r0.index >= 0 && r0.safe && r1.index >= 0 && r1.safe, buf);
        }
    }
    logLine("[hrtest] ---- done: %d pass, %d fail ----", g_ok, g_bad);
    return g_bad;
}
