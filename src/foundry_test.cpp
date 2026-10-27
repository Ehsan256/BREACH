// FOUNDRY CROSSING map-specific checks (called from --maptest). Results go to mw4.log as [foundry] lines; returns the number of failures.
#include <vector>
#include <string>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"

std::vector<GeoItem> foundryManifest();

namespace {
int g_fail = 0;
void rep(const char* name, bool ok, const char* detail) { if (!ok) g_fail++; logLine("[foundry] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail); }
struct Perf { int meshes = 0; long idx = 0; size_t cols = 0; };
Perf perfOf(Game& g) {
    Perf p; p.cols = g.colliders.size();
    for (int i = 0; i < MAT_COUNT; i++) if (g.levelMeshes[i].indexCount > 0) { p.meshes++; p.idx += g.levelMeshes[i].indexCount; }
    if (g.glowMesh.indexCount > 0) { p.meshes++; p.idx += g.glowMesh.indexCount; }
    return p;
}
}

int runFoundryChecks(Game& g) {
    g_fail = 0;
    char buf[300];
    const MapDef* D = mapDefByKey("foundry");
    if (!D) { rep("foundry registered", false, "missing"); return g_fail; }
    logLine("[foundry] ---- begin (map id %d) ----", D->id);
    std::vector<GeoItem> items = foundryManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& p : probs) logLine("[foundry]   manifest: %s", p.c_str());
    int cnt[GC_COUNT] = {};
    for (auto& it : items) cnt[it.cat]++;
    snprintf(buf, sizeof buf, "%d items (wall %d floor %d door %d window %d stairs %d cover %d prop %d volume %d), %d problems", (int)items.size(), cnt[GC_WALL], cnt[GC_FLOOR],
             cnt[GC_DOOR], cnt[GC_WINDOW], cnt[GC_STAIRS], cnt[GC_COVER], cnt[GC_PROP], cnt[GC_VOLUME], np);
    rep("manifest valid", np == 0, buf);
    g.mapIndex = D->id; g.buildLevel();
    const MapBounds& B = D->bounds;
    {   // eye-height east-west sightlines: report every offending row
        int badRows = 0; float worst = 0;
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 0.5f) {
            float rowWorst = 0, wx = 0;
            for (float x = B.minX + 1; x <= B.maxX - 1; x += 2.0f) {
                if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
                float t = 80; Vec3 n; float lim = B.maxX - x;
                if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
                if (t > rowWorst) { rowWorst = t; wx = x; }
            }
            worst = std::max(worst, rowWorst);
            if (rowWorst > 38.0f) { badRows++; logLine("[foundry]   row z=%.1f run %.1f m from x=%.0f", z, rowWorst, wx); }
        }
        snprintf(buf, sizeof buf, "worst east-west run %.1f m, %d rows over 38 m", worst, badRows);
        rep("no E-W sightline over 38 m (half-metre rows)", badRows == 0, buf);
        float wz = 0;
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 80; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            wz = std::max(wz, t);
        }
        snprintf(buf, sizeof buf, "worst north-south run %.1f m", wz);
        rep("no N-S sightline over 45 m", wz <= 45.0f, buf);
    }
    {   // every cross-team spawn pair: no LOS at eye height or at jump height
        int los = 0;
        for (auto& a : D->teamA) for (auto& b : D->teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0)) || g.lineOfSight(a + Vec3(0, 2.4f, 0), b + Vec3(0, 2.4f, 0))) los++;
        snprintf(buf, sizeof buf, "%d pairs with LOS", los); rep("spawn-to-spawn no LOS", los == 0, buf);
    }
    {   // the bridge deck cannot see into either spawn yard
        int seen = 0, total = 0;
        std::vector<Vec3> sp = D->teamA; sp.insert(sp.end(), D->teamB.begin(), D->teamB.end());
        for (float x = -14.0f; x <= 14.0f; x += 1.0f) for (float z = -25.0f; z <= -23.0f; z += 1.0f) for (auto& p : sp) {
            total++;
            if (g.lineOfSight(Vec3(x, 3.6f + 1.6f, z), p + Vec3(0, 1.6f, 0)) || g.lineOfSight(Vec3(x, 3.6f + 1.6f, z), p + Vec3(0, 0.3f, 0))) seen++;
        }
        snprintf(buf, sizeof buf, "%d of %d deck->spawn lines clear", seen, total);
        rep("bridge has no view into a spawn", seen == 0, buf);
    }
    {   // nav connectivity between spawns, objectives, ffa/enemy spawns and the bridge
        std::vector<Vec3> pts; std::vector<std::string> nm;
        for (size_t i = 0; i < D->teamA.size(); i++) { pts.push_back(D->teamA[i]); nm.push_back("A" + std::to_string(i)); }
        for (size_t i = 0; i < D->teamB.size(); i++) { pts.push_back(D->teamB[i]); nm.push_back("B" + std::to_string(i)); }
        for (size_t i = 0; i < D->domPoints.size(); i++) { pts.push_back(D->domPoints[i]); nm.push_back(std::string("dom") + (char)('A' + i)); }
        for (size_t i = 0; i < D->ffaSpawns.size(); i++) { pts.push_back(D->ffaSpawns[i]); nm.push_back("ffa" + std::to_string(i)); }
        pts.push_back(Vec3(0, 3.6f, -24)); nm.push_back("bridgeMid");
        pts.push_back(Vec3(-12, 3.6f, -24)); nm.push_back("bridgeW");
        pts.push_back(Vec3(12, 3.6f, -24)); nm.push_back("bridgeE");
        int bad = 0, tried = 0;
        for (size_t i = 0; i < pts.size(); i++) for (size_t j = i + 1; j < pts.size(); j++) {
            if (i % 3 != 0 && j % 5 != 0) continue;
            std::vector<Vec3> path; tried++;
            bool ok = g.nav.findPath(pts[i], pts[j], path) && !g.nav.lastPathPartial();
            if (!ok) { bad++; if (bad < 12) logLine("[foundry]   no path %s -> %s", nm[i].c_str(), nm[j].c_str()); }
        }
        snprintf(buf, sizeof buf, "%d points, %d pairs tried, %d failing", (int)pts.size(), tried, bad);
        rep("nav connectivity (spawns, objectives, ffa, bridge)", bad == 0, buf);
    }
    {   // stairs both ends
        std::vector<Vec3> p1, p2;
        bool up = g.nav.findPath(Vec3(-24, 0, -23), Vec3(12, 3.6f, -24), p1) && !g.nav.lastPathPartial();
        bool down = g.nav.findPath(Vec3(-12, 3.6f, -24), Vec3(24, 0, -23), p2) && !g.nav.lastPathPartial();
        float maxY = 0; for (auto& v : p1) maxY = std::max(maxY, v.y);
        snprintf(buf, sizeof buf, "up=%d down=%d path peak y %.2f, %d flights", (int)up, (int)down, maxY, (int)g_stairRecs.size());
        rep("stairs: ground <-> bridge at both ends", up && down && maxY > 3.0f && g_stairRecs.size() == 2, buf);
    }
    {   // domination A and C: mirrored travel distance from the matching spawn
        std::vector<Vec3> pa, pc;
        bool ok1 = g.nav.findPath(D->teamA[0], D->domPoints[0], pa), ok2 = g.nav.findPath(D->teamB[0], D->domPoints[2], pc);
        float la = 0, lc = 0;
        for (size_t i = 1; i < pa.size(); i++) la += length(pa[i] - pa[i - 1]);
        for (size_t i = 1; i < pc.size(); i++) lc += length(pc[i] - pc[i - 1]);
        snprintf(buf, sizeof buf, "A %.1f m, C %.1f m", la, lc);
        rep("domination A and C mirrored in travel distance", ok1 && ok2 && std::fabs(la - lc) < 1.0f, buf);
    }
    {
        const PvpRules* r = pvpRulesForMap(D->id);
        std::string err;
        bool ok = r && pvpValidateRules(*r, err);
        snprintf(buf, sizeof buf, "%s", r ? (ok ? "ok" : err.c_str()) : "not registered");
        rep("PvpRules registered + valid (TDM/FFA/DOM)", ok && r->supports(PVP_TDM) && r->supports(PVP_FFA) && r->supports(PVP_DOM), buf);
    }
    {
        snprintf(buf, sizeof buf, "kill volumes %d", (int)g.trav.kills.size());
        rep("kill volumes registered (safety floor + slag troughs)", g.trav.kills.size() >= 3, buf);
    }
    {   // performance proxy against the night depot baseline
        Perf pf = perfOf(g);
        int fid = D->id;
        g.mapIndex = MAP_NIGHT; g.buildLevel();
        Perf pn = perfOf(g);
        g.mapIndex = fid; g.buildLevel();
        snprintf(buf, sizeof buf, "foundry: %zu colliders, %d draw meshes, %ld indices | night depot: %zu colliders, %d meshes, %ld indices", pf.cols, pf.meshes, pf.idx, pn.cols, pn.meshes, pn.idx);
        rep("perf proxy within 1.5x of the night depot (colliders, draw calls, indices)", pf.cols <= pn.cols * 3 / 2 + 40 && pf.meshes <= pn.meshes + 2 && pf.idx <= pn.idx * 3 / 2, buf);
    }
    logLine("[foundry] %d failures", g_fail);
    return g_fail;
}
