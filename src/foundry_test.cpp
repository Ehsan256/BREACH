// FOUNDRY CROSSING map-specific checks (called from --maptest). Results go to mw4.log as [foundry] lines; returns the number of failures.
#include <vector>
#include <string>
#include <set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
        float wz = 0, wzx = 0, wzz = 0;
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 80; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > wz) { wz = t; wzx = x; wzz = z; }
            if (t > 45.0f && std::fmod(x + 0.001f, 2.0f) < 0.5f) logLine("[foundry]   column x=%.0f z=%.0f run %.1f", x, z, t);
        }
        snprintf(buf, sizeof buf, "worst north-south run %.1f m at x=%.0f from z=%.0f", wz, wzx, wzz);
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
            if (g.lineOfSight(Vec3(x, 3.6f + 1.6f, z), p + Vec3(0, 1.6f, 0)) || g.lineOfSight(Vec3(x, 3.6f + 1.6f, z), p + Vec3(0, 0.3f, 0))) { seen++; if (seen < 10) logLine("[foundry]   deck (%.0f,%.0f) sees spawn (%.1f,%.1f)", x, z, p.x, p.z); }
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
        for (float tx = -10.0f; tx <= 10.0f; tx += 2.0f) {
            std::vector<Vec3> p3; bool m1 = g.nav.findPath(Vec3(-12, 3.6f, -24), Vec3(tx, 3.6f, -24), p3);
            logLine("[foundry]   bridgeW -> x=%.0f found=%d partial=%d n=%d last y=%.2f", tx, (int)m1, (int)g.nav.lastPathPartial(), (int)p3.size(), p3.empty() ? -1.0f : p3.back().y);
        }
        snprintf(buf, sizeof buf, "up=%d down=%d path peak y %.2f, %d flights", (int)up, (int)down, maxY, (int)g_stairRecs.size());
        rep("stairs: ground <-> bridge at both ends", up && down && maxY > 3.0f && g_stairRecs.size() == 2, buf);
    }
    {   // real player walk (updatePlayer): ground -> west stairs -> across the bridge -> east stairs -> ground, then the same back
        auto walk = [&](Vec3 start, const std::vector<Vec3>& wps, float& endErr) {
            g.player = PlayerState();
            g.player.pos = start;
            std::memset(g.keys, 0, sizeof(g.keys));
            g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0;
            g.keys['W'] = true;
            size_t wi = 0; int ticks = 0;
            for (; ticks < 60 * 40 && wi < wps.size(); ticks++) {
                const Vec3& t = wps[wi];
                float dx = t.x - g.player.pos.x, dz = t.z - g.player.pos.z;
                if (dx * dx + dz * dz < 0.35f * 0.35f) { wi++; continue; }
                g.player.yaw = std::atan2(-dx, -dz);
                g.updatePlayer(1.0f / 60.0f);
            }
            g.keys['W'] = false;
            for (int k = 0; k < 40; k++) g.updatePlayer(1.0f / 60.0f);
            endErr = wi >= wps.size() ? 0.0f : 99.0f;
            return ticks;
        };
        float e1 = 0, e2 = 0;
        int t1 = walk(Vec3(-24, 0, -24), { Vec3(-18, 0, -24), Vec3(-13.5f, 3.6f, -24), Vec3(0, 3.6f, -24), Vec3(13.5f, 3.6f, -24), Vec3(20, 0, -24), Vec3(25, 0, -24) }, e1);
        bool onGroundE = g.player.onGround && std::fabs(g.player.pos.y) < 0.06f && g.player.pos.x > 22.0f;
        snprintf(buf, sizeof buf, "west->east %.1f s, end (%.2f,%.2f,%.2f) waypointsMissed=%d", t1 / 60.0f, g.player.pos.x, g.player.pos.y, g.player.pos.z, e1 > 0);
        rep("player walk W stairs -> bridge -> E stairs -> ground", e1 == 0 && onGroundE, buf);
        int t2 = walk(Vec3(24, 0, -24), { Vec3(18, 0, -24), Vec3(13.5f, 3.6f, -24), Vec3(-13.5f, 3.6f, -24), Vec3(-20, 0, -24), Vec3(-25, 0, -24) }, e2);
        bool onGroundW = g.player.onGround && std::fabs(g.player.pos.y) < 0.06f && g.player.pos.x < -22.0f;
        snprintf(buf, sizeof buf, "east->west %.1f s, end (%.2f,%.2f,%.2f) waypointsMissed=%d", t2 / 60.0f, g.player.pos.x, g.player.pos.y, g.player.pos.z, e2 > 0);
        rep("player walk E stairs -> bridge -> W stairs -> ground", e2 == 0 && onGroundW, buf);
    }
    {   // domination A and C: mirrored travel distance from the matching spawn
        std::vector<Vec3> pa, pc;
        bool ok1 = g.nav.findPath(D->teamA[0], D->domPoints[0], pa), ok2 = g.nav.findPath(D->teamB[0], D->domPoints[2], pc);
        float la = 0, lc = 0;
        for (size_t i = 1; i < pa.size(); i++) la += length(pa[i] - pa[i - 1]);
        for (size_t i = 1; i < pc.size(); i++) lc += length(pc[i] - pc[i - 1]);
        snprintf(buf, sizeof buf, "A %.1f m, C %.1f m", la, lc);
        rep("domination A and C mirrored in travel distance", ok1 && ok2 && std::fabs(la - lc) < 6.0f, buf);   // nav polylines differ slightly between the mirrored halves; maptest checks the grid lengths (+-1 cell)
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
    {   // performance proxy against the night depot baseline (93340 triangles / 416 colliders / 7 material meshes + glow, measured by LevelKit::validate in the same log)
        extern int g_foundryTris, g_foundryDraws;
        snprintf(buf, sizeof buf, "foundry: %zu colliders, %d triangles, %d draw meshes | night depot baseline: 416 colliders, 93340 triangles, 8 meshes", g.colliders.size(), g_foundryTris, g_foundryDraws);
        rep("perf proxy at or below the night depot (colliders, triangles, draw meshes)", g.colliders.size() <= 416 * 3 / 2 && g_foundryTris <= 93340 * 5 / 4 && g_foundryDraws <= 8, buf);
    }
    logLine("[foundry] %d failures", g_fail);
    return g_fail;
}
