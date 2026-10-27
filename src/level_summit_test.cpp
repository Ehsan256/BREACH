// HOARFROST STATION (key "summit") map-specific checks.   Breach.exe --sumtest --mute   (results go to mw4.log as [summit] lines, exit code = failures)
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
#include "traversal.h"
#include "collision.h"

std::vector<GeoItem> summitManifest();
extern int g_summitTris, g_summitDraws, g_summitCols;

namespace {
int g_fail = 0;
void rep(const char* name, bool ok, const char* detail) { if (!ok) g_fail++; logLine("[summit] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail); }
struct Perf { int meshes = 0; long idx = 0; size_t cols = 0; };
Perf perfOf(Game& g) {
    Perf p; p.cols = g.colliders.size();
    for (int i = 0; i < MAT_COUNT; i++) if (g.levelMeshes[i].indexCount > 0) { p.meshes++; p.idx += g.levelMeshes[i].indexCount; }
    if (g.glowMesh.indexCount > 0) { p.meshes++; p.idx += g.glowMesh.indexCount; }
    return p;
}
float pathLen(Game& g, Vec3 a, Vec3 b, bool* ok = nullptr) {
    std::vector<Vec3> path;
    bool f = g.nav.findPath(a, b, path) && !g.nav.lastPathPartial();
    if (ok) *ok = f;
    return f ? g.nav.pathLength(a, path) : -1.0f;
}
}

int runSummitTests(Game& g) {
    g_fail = 0;
    char buf[400];
    const MapDef* D = mapDefByKey("summit");
    if (!D) { rep("summit registered", false, "missing"); return 1; }
    logLine("[summit] ---- begin (map id %d) ----", D->id);
    std::vector<GeoItem> items = summitManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& p : probs) logLine("[summit]   manifest: %s", p.c_str());
    int cnt[GC_COUNT] = {};
    for (auto& it : items) cnt[it.cat]++;
    snprintf(buf, sizeof buf, "%d items (wall %d floor %d door %d window %d stairs %d cover %d prop %d volume %d), %d problems", (int)items.size(), cnt[GC_WALL], cnt[GC_FLOOR],
             cnt[GC_DOOR], cnt[GC_WINDOW], cnt[GC_STAIRS], cnt[GC_COVER], cnt[GC_PROP], cnt[GC_VOLUME], np);
    rep("manifest valid", np == 0, buf);
    g.mapIndex = D->id; g.buildLevel();
    const MapBounds& B = D->bounds;
    Perf pf = perfOf(g);
    snprintf(buf, sizeof buf, "%d colliders, %ld indices (%ld tris), %d draw meshes, %d lamps", (int)pf.cols, pf.idx, pf.idx / 3, pf.meshes, (int)g.lamps.size());
    logLine("[summit] perf summit: %s", buf);
    {   // frame-time proxy vs the night depot
        Game& G = g;
        G.mapIndex = MAP_NIGHT; G.buildLevel();
        Perf nd = perfOf(G);
        snprintf(buf, sizeof buf, "night depot: %d colliders, %ld tris, %d draws; summit/night = colliders %.2f, tris %.2f", (int)nd.cols, nd.idx / 3, nd.meshes,
                 (double)pf.cols / nd.cols, (double)pf.idx / nd.idx);
        logLine("[summit] perf baseline: %s", buf);
        snprintf(buf, sizeof buf, "summit %d colliders (night %d), %d triangles incl. glow (night depot 93.3k per docs/maps/foundry.md), %d draw meshes", (int)pf.cols, (int)nd.cols, g_summitTris, g_summitDraws);
        rep("frame-time proxy within 1.5x of night depot (colliders and triangles)", (double)pf.cols <= nd.cols * 1.5 && g_summitTris <= 93300 * 1.5, buf);
        G.mapIndex = D->id; G.buildLevel();
    }
    // ---- sightlines at eye height (shared test limit 40 m along x; ours 38). Also report the north-south runs.
    {
        int badRows = 0; float worst = 0;
        for (float z = B.minZ + 0.5f; z <= B.maxZ - 0.5f; z += 0.5f) {
            float rowWorst = 0, wx = 0;
            for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) {
                if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
                float t = 90; Vec3 n; float lim = B.maxX - x;
                if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
                if (t > rowWorst) { rowWorst = t; wx = x; }
            }
            worst = std::max(worst, rowWorst);
            if (rowWorst > 38.0f) { badRows++; logLine("[summit]   row z=%.1f run %.1f m from x=%.0f", z, rowWorst, wx); }
        }
        snprintf(buf, sizeof buf, "worst east-west run %.1f m, %d rows over 38 m", worst, badRows);
        rep("east-west sightlines <= 38 m at eye height", badRows == 0, buf);
        float nsWorst = 0, nx = 0, nz = 0;
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 90; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > nsWorst) { nsWorst = t; nx = x; nz = z; }
        }
        snprintf(buf, sizeof buf, "longest north-south run %.1f m from (%.0f,%.0f)", nsWorst, nx, nz);
        rep("north-south sightlines <= 55 m (lane width, informational limit)", nsWorst <= 55.0f, buf);
    }
    // ---- spawns, objectives, connectivity
    {
        std::vector<Vec3> pts; std::vector<std::string> nm;
        for (size_t i = 0; i < D->teamA.size(); i++) { pts.push_back(D->teamA[i]); nm.push_back("A" + std::to_string(i)); }
        for (size_t i = 0; i < D->teamB.size(); i++) { pts.push_back(D->teamB[i]); nm.push_back("B" + std::to_string(i)); }
        for (size_t i = 0; i < D->ffaSpawns.size(); i++) { pts.push_back(D->ffaSpawns[i]); nm.push_back("F" + std::to_string(i)); }
        for (size_t i = 0; i < D->domPoints.size(); i++) { pts.push_back(D->domPoints[i]); nm.push_back(std::string("D") + (char)('A' + i)); }
        for (int i = 0; i < 9; i++) { pts.push_back(D->lanSpawns[i]); nm.push_back("L" + std::to_string(i)); }
        int oob = 0, blocked = 0;
        for (size_t i = 0; i < pts.size(); i++) {
            const Vec3& p = pts[i];
            if (p.x < B.minX + 1 || p.x > B.maxX - 1 || p.z < B.minZ + 1 || p.z > B.maxZ - 1) { oob++; logLine("[summit]   %s out of bounds", nm[i].c_str()); }
            if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[summit]   %s inside a collider (%.1f,%.1f)", nm[i].c_str(), p.x, p.z); }
            for (const KillVolume& kv : g.trav.kills) if (kv.box.contains(p + Vec3(0, 0.1f, 0))) { blocked++; logLine("[summit]   %s inside a kill volume", nm[i].c_str()); }
        }
        snprintf(buf, sizeof buf, "%d points, %d out, %d blocked", (int)pts.size(), oob, blocked);
        rep("all spawns / objectives in bounds, free, outside kill volumes", oob == 0 && blocked == 0, buf);
        int unreach = 0, pairs = 0;
        for (size_t i = 0; i < pts.size(); i++) for (size_t j = i + 1; j < pts.size(); j++) {
            if (nm[i][0] == 'L' || nm[j][0] == 'L') continue;
            bool ok; pathLen(g, pts[i], pts[j], &ok); pairs++;
            if (!ok) { unreach++; logLine("[summit]   no nav path %s -> %s", nm[i].c_str(), nm[j].c_str()); }
        }
        snprintf(buf, sizeof buf, "%d pairs, %d unreachable", pairs, unreach);
        rep("nav connectivity between all spawns and domination points", unreach == 0, buf);
        float lA = pathLen(g, D->teamA[0], D->domPoints[0]), lB = pathLen(g, D->teamB[0], D->domPoints[2]);
        float mA = pathLen(g, D->teamA[0], D->domPoints[1]), mB = pathLen(g, D->teamB[0], D->domPoints[1]);
        float cA = pathLen(g, D->teamA[0], D->domPoints[2]), cB = pathLen(g, D->teamB[0], D->domPoints[0]);
        snprintf(buf, sizeof buf, "A0->A %.1f vs B0->C %.1f; A0->B %.1f vs B0->B %.1f; A0->C %.1f vs B0->A %.1f", lA, lB, mA, mB, cA, cB);
        rep("travel times mirrored (A/C and B within 1.5 m)", std::fabs(lA - lB) < 1.5f && std::fabs(mA - mB) < 1.5f && std::fabs(cA - cB) < 1.5f && lA > 0 && mA > 0, buf);
        // spawn-to-spawn line of sight at eye and raised-eye heights
        int los = 0, tot = 0;
        for (auto& a : D->teamA) for (auto& b : D->teamB) for (float h : { 1.6f, 2.1f }) { tot++; if (g.lineOfSight(a + Vec3(0, h, 0), b + Vec3(0, h, 0))) los++; }
        snprintf(buf, sizeof buf, "%d of %d lines", los, tot); rep("no spawn-to-spawn line of sight (team A vs team B)", los == 0, buf);
        // team spawn vs every FFA candidate pair: nothing sees a team spawn from far away outdoors
        int farSee = 0;
        for (auto& a : D->teamA) for (auto& b : D->ffaSpawns) { float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); if (d > 30 && g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) farSee++; }
        snprintf(buf, sizeof buf, "%d long sight lines from team A spawns to FFA candidates", farSee); rep("team A spawns not visible from far FFA candidates", farSee == 0, buf);
        // PvP rules authoring check with real path times
        const PvpRules* R = pvpRulesForMap(D->id);
        std::string err;
        bool rulesOk = R && pvpValidateRules(*R, err, [&](const Vec3& a, const Vec3& b) { float l = pathLen(g, a, b); return l < 0 ? 999.0f : l / 5.0f; });
        snprintf(buf, sizeof buf, "%s", R ? (rulesOk ? "ok" : err.c_str()) : "no rules"); rep("pvpValidateRules (counts, dom placement, mirrored travel time)", rulesOk, buf);
        snprintf(buf, sizeof buf, "enemy spawns %d", g.enemySpawnCount); rep("zombie / co-op enemy spawn list (>= 8)", g.enemySpawnCount >= 8, buf);
    }
    // ---- doors: clear width, openings really open; windows: sill height blocks, head open
    {
        int badDoor = 0, nd = 0, badWin = 0, nw = 0;
        for (auto& it : items) {
            if (it.kind == GK_DOOR) {
                nd++;
                bool alongX = std::fabs(std::cos(it.yawDeg * 0.0174533f)) > 0.5f;
                for (float o : { -0.5f, 0.0f, 0.5f }) {
                    float x = it.pos.x + (alongX ? o * (it.dim.x * 0.5f - 0.25f) : 0), z = it.pos.z + (alongX ? 0 : o * (it.dim.x * 0.5f - 0.25f));
                    if (g.circleBlocked(x, z, 0.0f, 0.34f, 1.8f, 0.5f)) { badDoor++; logLine("[summit]   door %s blocked at (%.2f,%.2f)", it.id.c_str(), x, z); break; }
                }
            } else if (it.kind == GK_PROP_BOX && it.id.find("_sill") != std::string::npos) {
                nw++;
                float sill = it.pos.y + 0.08f;
                bool headOpen = true, sillSolid = false;
                for (auto& b : g.colliders) { if (b.contains(Vec3(it.pos.x, sill + 0.6f, it.pos.z))) headOpen = false; if (b.contains(Vec3(it.pos.x, sill - 0.3f, it.pos.z))) sillSolid = true; }
                if (!headOpen || !sillSolid) { badWin++; logLine("[summit]   window %s open=%d sillSolid=%d", it.id.c_str(), (int)headOpen, (int)sillSolid); }
            }
        }
        snprintf(buf, sizeof buf, "%d door frames, %d blocked", nd, badDoor); rep("all door openings clear (capsule passes at centre and jambs)", nd >= 20 && badDoor == 0, buf);
        snprintf(buf, sizeof buf, "%d open windows, %d bad", nw, badWin); rep("open windows: solid below the sill, open above it", nw >= 8 && badWin == 0, buf);
    }
    // ---- stairs: walk the centre line with the real ground query; nav top / bottom
    {
        int bad = 0;
        for (auto& sr : g_stairRecs) {
            Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            float y = sr.foot.y, len = sr.run + sr.landing;
            bool ok = true;
            for (float s = -0.6f; s <= len - 0.1f; s += 0.1f) {
                Vec3 p = sr.foot + along * s;
                float gy = g.groundHeightAt(p.x, p.z, 0.34f, y, STEP_HEIGHT);
                if (gy - y > STEP_HEIGHT + 0.01f || g.circleBlocked(p.x, p.z, gy, 0.34f, 1.8f, STEP_HEIGHT)) { ok = false; break; }
                y = gy;
            }
            if (!ok || std::fabs(y - (sr.foot.y + sr.rise)) > 0.06f) { bad++; logLine("[summit]   stair at (%.1f,%.1f) walk failed end y=%.2f want %.2f", sr.foot.x, sr.foot.z, y, sr.foot.y + sr.rise); }
            Vec3 top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0), bottom = sr.foot - along * 0.8f;
            bool a, b2; pathLen(g, D->teamA[0], bottom, &a); pathLen(g, D->teamA[0], top, &b2);
            if (!a || !b2) { bad++; logLine("[summit]   stair at (%.1f,%.1f) nav bottom=%d top=%d", sr.foot.x, sr.foot.z, (int)a, (int)b2); }
        }
        snprintf(buf, sizeof buf, "%d flights, %d bad", (int)g_stairRecs.size(), bad); rep("stairs walkable with the real ground query, top + bottom on nav", g_stairRecs.size() >= 2 && bad == 0, buf);
    }
    // ---- ladders: base clear, wall tall enough, landing free behind the lip and walkable at the top height
    {
        int bad = 0;
        for (auto& l : g.trav.ladders) {
            Vec3 f = l.dir == 0 ? Vec3(1, 0, 0) : l.dir == 1 ? Vec3(-1, 0, 0) : l.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);   // climber faces this way
            Vec3 stand = l.pos - f * 0.6f, land = l.pos + f * (l.lip + 0.6f);
            bool baseFree = !g.circleBlocked(stand.x, stand.z, 0.0f, 0.34f, 1.8f, 0.5f);
            bool wallOk = false; for (auto& b : g.colliders) if (b.contains(Vec3(l.pos.x + f.x * 0.1f, l.top - 0.3f, l.pos.z + f.z * 0.1f))) wallOk = true;
            float gy = g.groundHeightAt(land.x, land.z, 0.34f, l.top, STEP_HEIGHT);
            bool landOk = std::fabs(gy - l.top) < 0.05f && !g.circleBlocked(land.x, land.z, gy, 0.34f, 1.8f, STEP_HEIGHT);
            if (!baseFree || !wallOk || !landOk) { bad++; logLine("[summit]   ladder (%.1f,%.1f) base=%d wall=%d landing=%d (gy %.2f)", l.pos.x, l.pos.z, (int)baseFree, (int)wallOk, (int)landOk, gy); }
        }
        snprintf(buf, sizeof buf, "%d ladders, %d bad", (int)g.trav.ladders.size(), bad); rep("ladders: base free, wall to the top, landing free + walkable", g.trav.ladders.size() == 4 && bad == 0, buf);
    }
    // ---- kill volumes / fences
    {
        int coverBad = 0, killsAtGround = 0;
        for (const KillVolume& kv : g.trav.kills) if (kv.box.mx.y > 0.0f && kv.box.mn.y < 0.0f) killsAtGround++;
        for (float x = B.minX + 0.5f; x <= B.maxX - 0.5f; x += 0.5f) for (float z : { -32.0f, 32.0f }) {
            bool k = false; for (const KillVolume& kv : g.trav.kills) if (kv.box.contains(Vec3(x, 0.05f, z))) k = true;
            if (!k) coverBad++;
        }
        snprintf(buf, sizeof buf, "%d ground kill volumes, %d uncovered edge samples", killsAtGround, coverBad);
        rep("both crevasse strips are kill volumes over the full width", killsAtGround >= 2 && coverBad == 0, buf);
        int leaks = 0, gaps = 0;
        for (float z : { -30.6f, 30.6f }) for (float x = B.minX + 0.5f; x <= B.maxX - 0.5f; x += 0.25f) {
            bool blocked = g.circleBlocked(x, z, 0.0f, 0.2f, 1.8f, 0.5f);
            if (!blocked) {
                gaps++;
                float dir = z < 0 ? -1.0f : 1.0f;
                bool botBlocked = g.nav.blockedAt(x, z + dir * 0.6f, 0.0f);
                if (!botBlocked) leaks++;
            }
        }
        snprintf(buf, sizeof buf, "%d open samples along the fences (lookout gaps), %d not covered by the bot barrier", gaps, leaks);
        rep("fence is solid except the lookout gaps; bots cannot path through the gaps", gaps >= 40 && leaks == 0, buf);
        // a player at a gap really dies: walk into the strip
        Vec3 gp(-31.5f, 0, -31.5f); bool dies = false;
        for (const KillVolume& kv : g.trav.kills) if (kv.box.contains(gp)) dies = true;
        rep("player stepping through a lookout gap lands in a kill volume", dies && !g.circleBlocked(-31.5f, -30.6f, 0.0f, 0.34f, 1.8f, 0.5f), "gap at x -31.5");
        bool fenceTall = g.circleBlocked(-20.0f, -30.6f, 0.0f, 0.2f, 1.8f, 1.25f);
        rep("fence cannot be mantled (taller than the 1.25 m mantle limit)", fenceTall, "1.4 m");
    }
    // ---- alternate routes: indoor vs outdoor from spawn, no single choke (nav path with the middle of each blocked is covered by --maptest)
    {
        bool toNorth = false, toSouth = false, toWing = false;
        std::vector<Vec3> p;
        toNorth = g.nav.findPath(D->teamA[0], Vec3(-30, 0, -20), p) && !g.nav.lastPathPartial();
        toSouth = g.nav.findPath(D->teamA[0], Vec3(-30, 0, 20), p) && !g.nav.lastPathPartial();
        toWing = g.nav.findPath(D->teamA[0], Vec3(-22, 0, 0), p) && !g.nav.lastPathPartial();
        snprintf(buf, sizeof buf, "north=%d south=%d wing=%d", (int)toNorth, (int)toSouth, (int)toWing);
        rep("spawn A reaches the north ledge, the south passage and the wing", toNorth && toSouth && toWing, buf);
    }
    snprintf(buf, sizeof buf, "%d failures", g_fail);
    logLine("[summit] ---- done: %s ----", buf);
    return g_fail;
}
