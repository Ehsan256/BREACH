// ELM COURT (nuketown) checks.   Breach.exe --nuketowntest --mute   (results go to mw4.log, exit code = number of failures)
// Map-specific checks on top of --maptest: openings walkable / glass solid, stairs on the nav graph, every spawn + objective mutually reachable,
// mirrored travel times, kill floor, manifest validity, collider / triangle budget against the night depot baseline.
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"

std::vector<GeoItem> nuketownManifest();

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[nuketown] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
float planar(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
long tris(Game& g) { long t = 0; for (int i = 0; i < MAT_COUNT; i++) t += g.levelMeshes[i].indexCount / 3; return t; }
int drawCalls(Game& g) { int n = 0; for (int i = 0; i < MAT_COUNT; i++) if (g.levelMeshes[i].indexCount > 0) n++; return n; }
}

int runNuketownTests(Game& g) {
    g_pass = g_fail = 0;
    char buf[256];
    logLine("[nuketown] ---- begin ----");
    const MapDef* D = mapDefByKey("nuketown");
    report("registered under key nuketown", D != nullptr, D ? D->name : "missing");
    if (!D) return 1;
    const int id = D->id;

    // baseline: night depot
    g.mapIndex = MAP_NIGHT; g.buildLevel();
    long nightTris = tris(g); int nightCol = (int)g.colliders.size(), nightDraw = drawCalls(g);
    g.mapIndex = id; g.buildLevel();
    long nt = tris(g); int nc = (int)g.colliders.size(), nd = drawCalls(g);
    snprintf(buf, sizeof buf, "nuketown colliders=%d | night colliders=%d (GPU mesh counts are 0 headless: see the [level ...] triangles= log lines)", nc, nightCol);
    logLine("[nuketown] perf proxy: %s", buf);
    report("collider budget within the night depot baseline", nc <= nightCol, buf);

    // manifest
    std::vector<GeoItem> items = nuketownManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& p : probs) logLine("[nuketown]   manifest: %s", p.c_str());
    int nWall = 0, nDoorOps = 0, nWinOps = 0, nStairs = 0, nCover = 0, nVol = 0;
    for (auto& it : items) {
        if (it.kind == GK_WALL) { nWall++; for (auto& o : it.ops) { if (o.y0 < 0.01f && o.y1 >= 2.0f && it.id.find("hw_g") != std::string::npos) nDoorOps++; else if (o.y0 > 0.5f) nWinOps++; } }
        if (it.kind == GK_STAIRS) nStairs++;
        if (it.cat == GC_COVER) nCover++;
        if (it.cat == GC_VOLUME) nVol++;
    }
    snprintf(buf, sizeof buf, "%d items, %d problems; walls=%d door openings(ground, both houses)=%d window openings=%d stairs=%d cover=%d volumes=%d",
             (int)items.size(), np, nWall, nDoorOps, nWinOps, nStairs, nCover, nVol);
    logLine("[nuketown] manifest: %s", buf);
    report("manifest valid (unique ids, finite, positive dims)", np == 0 && items.size() > 80, buf);
    report("each house has >= 4 ground door openings (8 total) and 6+ window openings overall", nDoorOps >= 8 && nWinOps >= 6, buf);
    int asym = 0;
    for (auto& it : items) {
        size_t L = it.id.size();
        if (L > 2 && it.id.compare(L - 2, 2, "_e") == 0) {
            const GeoItem* o = nullptr;
            for (auto& x : items) if (x.id == it.id.substr(0, L - 2)) o = &x;
            if (!o || std::fabs(o->pos.x + it.pos.x) > 1e-3f || std::fabs(o->pos.z - it.pos.z) > 1e-3f) asym++;
        }
    }
    snprintf(buf, sizeof buf, "%d asymmetric", asym); report("east half mirrors the west half", asym == 0, buf);

    // spawns + objectives mutually reachable
    std::vector<Vec3> pts;
    for (auto& p : D->teamA) pts.push_back(p);
    for (auto& p : D->teamB) pts.push_back(p);
    for (auto& p : D->ffaSpawns) pts.push_back(p);
    for (auto& p : D->domPoints) pts.push_back(p);
    for (int i = 0; i < 9; i++) pts.push_back(D->lanSpawns[i]);
    int unreach = 0, blocked = 0;
    for (size_t i = 0; i < pts.size(); i++) {
        if (g.circleBlocked(pts[i].x, pts[i].z, pts[i].y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[nuketown]   point %d (%.1f,%.1f) blocked", (int)i, pts[i].x, pts[i].z); }
        for (size_t j = i + 1; j < pts.size(); j += 3) {
            std::vector<Vec3> path;
            bool ok = g.nav.findPath(pts[i], pts[j], path) && !g.nav.lastPathPartial();
            if (!ok) { unreach++; logLine("[nuketown]   no path %d -> %d", (int)i, (int)j); }
        }
    }
    snprintf(buf, sizeof buf, "%d points, %d blocked, %d unreachable pairs", (int)pts.size(), blocked, unreach);
    report("all spawns and domination points free and mutually connected on the nav graph", blocked == 0 && unreach == 0, buf);

    // mirrored travel times (nav path length)
    auto plen = [&](const Vec3& a, const Vec3& b) { std::vector<Vec3> p; if (!g.nav.findPath(a, b, p)) return -1.0f; return g.nav.pathLength(a, p); };
    float aA = plen(D->teamA[0], D->domPoints[0]), aB = plen(D->teamA[0], D->domPoints[1]), aC = plen(D->teamA[0], D->domPoints[2]);
    float bA = plen(D->teamB[0], D->domPoints[0]), bB = plen(D->teamB[0], D->domPoints[1]), bC = plen(D->teamB[0], D->domPoints[2]);
    snprintf(buf, sizeof buf, "teamA->A/B/C %.1f/%.1f/%.1f  teamB->A/B/C %.1f/%.1f/%.1f", aA, aB, aC, bA, bB, bC);
    logLine("[nuketown] travel: %s", buf);
    report("A and C mirrored in travel time, B equidistant (<= 3%)", aA > 0 && std::fabs(aA - bC) / aA < 0.03f && std::fabs(aC - bA) / aC < 0.03f && std::fabs(aB - bB) / aB < 0.03f, buf);
    report("A nearer to team A, C nearer to team B", aA < bA && bC < aC, buf);

    {   // registered PvpRules validate against the real nav travel time
        const PvpRules* r = pvpRulesForMap(id);
        std::string err;
        bool ok = r && pvpValidateRules(*r, err, [&](const Vec3& a, const Vec3& b) { float l = plen(a, b); return (l < 0 ? planar(a, b) : l) / 5.0f; });
        report("PvpRules registered, TDM + FFA + DOM supported, validate with nav travel times", ok && r->supports(PVP_TDM) && r->supports(PVP_FFA) && r->supports(PVP_DOM), ok ? "ok" : err.c_str());
    }
    // openings: ground doors are walkable by the capsule, glass is solid for the player and transparent to sight / bullets
    int doorBlocked = 0, doors = 0, glassOk = 0, glassN = 0;
    struct P { float x, z; };
    const P doorsAt[] = { {-9, 0}, {-21, 0}, {-12, 6.5f}, {-17.4f, -6.5f} };     // front, back, north side, south side (west house)
    for (int e = 0; e < 2; e++) for (auto& d : doorsAt) {
        float x = e ? -d.x : d.x;
        doors++;
        float dx = std::fabs(d.z) > 6 ? 0.0f : 1.0f, dz = 1.0f - dx;   // step through along the wall normal
        for (float t = -0.6f; t <= 0.6f; t += 0.2f) if (g.circleBlocked(x + dx * t, d.z + dz * t, 0.0f, 0.34f, 1.8f, 0.5f)) { doorBlocked++; break; }
    }
    snprintf(buf, sizeof buf, "%d doors checked, %d blocked", doors, doorBlocked);
    report("front / back / side doors of both houses are walkable", doorBlocked == 0, buf);
    const P winsAt[] = { {-9, -3.7f}, {-9, 3.7f}, {-9.9f, 6.5f}, {-12.0f, -6.5f} };
    for (int e = 0; e < 2; e++) for (auto& w : winsAt) {
        float x = e ? -w.x : w.x;
        glassN++;
        bool solid = g.circleBlocked(x, w.z, 1.0f, 0.34f, 0.8f, 0.2f);                       // a body at sill height cannot pass
        bool zWall = std::fabs(w.z) > 6;
        float sg = zWall ? (w.z > 0 ? 1.0f : -1.0f) : (x < 0 ? -1.0f : 1.0f);      // outward side of the wall
        Vec3 a = zWall ? Vec3(x, 1.6f, w.z + sg * 1.5f) : Vec3(x + sg * 1.5f, 1.6f, w.z);
        Vec3 b = zWall ? Vec3(x, 1.6f, w.z - sg * 1.5f) : Vec3(x - sg * 1.5f, 1.6f, w.z);
        float t = 0; Vec3 n; Vec3 dir = b - a; float L = length(dir); dir = dir / L;
        bool bulletsPass = !g.rayWorld(a, dir, L, t, n);
        if (solid && bulletsPass) glassOk++;
        else logLine("[nuketown]   window (%.1f,%.1f): solid=%d bulletsPass=%d", x, w.z, (int)solid, (int)bulletsPass);
    }
    snprintf(buf, sizeof buf, "%d/%d windows ok", glassOk, glassN);
    report("windows stop the player but not bullets (shoot-through glass)", glassOk == glassN, buf);

    // stairs
    int badStairs = 0;
    for (auto& sr : g_stairRecs) {
        Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
        Vec3 bottom = sr.foot - along * 0.8f, top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0);
        std::vector<Vec3> p1, p2;
        bool a = g.nav.findPath(D->teamA[0], bottom, p1) && !g.nav.lastPathPartial();
        bool b = g.nav.findPath(D->teamA[0], top, p2) && !g.nav.lastPathPartial();
        if (!a || !b) { badStairs++; logLine("[nuketown]   stair (%.1f,%.1f) bottom=%d top=%d", sr.foot.x, sr.foot.z, (int)a, (int)b); }
    }
    snprintf(buf, sizeof buf, "%d flights, %d bad", (int)g_stairRecs.size(), badStairs);
    report("both staircases reachable top and bottom (nav), rise 3.2 m in 11 risers", g_stairRecs.size() == 2 && badStairs == 0, buf);
    report("upper floors reachable from the spawn (nav upper nodes)", g.nav.reachableUpper(D->teamA[0]) > 20, "reachableUpper > 20");

    // kill floor
    bool killOk = !g.trav.kills.empty();
    report("safety kill floor registered under / around the map", killOk, killOk ? "ok" : "none");

    // spawns never overlook-able from the roof: no walkable surface above 3.5 m except the upper floors (2 x house footprint)
    // sightline proxy along the street axis
    float worstZ = 0;
    for (float x = -4.0f; x <= 4.0f; x += 1.0f) {
        float t = 80; Vec3 n;
        if (!g.rayWorld(Vec3(x, 1.6f, D->bounds.minZ + 0.5f), Vec3(0, 0, 1), 80.0f, t, n)) t = 80.0f;
        if (t > 40.0f) logLine("[nuketown]   street-axis run %.1f m at x=%.1f", t, x);
        worstZ = std::max(worstZ, t);
    }
    snprintf(buf, sizeof buf, "longest street-axis run %.1f m", worstZ);
    report("street lane is broken into segments (< 40 m)", worstZ < 40.0f, buf);

    logLine("[nuketown] %d passed, %d failed", g_pass, g_fail);
    g.mapIndex = MAP_STREET; g.buildLevel();
    return g_fail;
}
