// GIRDERLINE (skyworks) map-specific checks.   Breach.exe --swtest --mute   (results in mw4.log under [swtest], exit code = failures)
// Manifest sanity, point symmetry, nav connectivity between every spawn and domination point, travel-time symmetry, spawn-to-spawn LOS,
// upper-floor overlook, stairs / scaffold / ladder traversal, kill volumes and edge barriers, sightline census, spawn selection, frame proxy.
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
#include "mapdef.h"
#include "pvp.h"

std::vector<GeoItem> skyworksManifest();
extern int g_swTriangles, g_swDrawCalls;
static const float FL_Y = 3.6f;

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[swtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
}

int runSkyworksTests(Game& g) {
    g_pass = g_fail = 0;
    char buf[300];
    logLine("[swtest] ---- begin ----");
    const MapDef* md = mapDefByKey("skyworks");
    if (!md) { report("map registered", false, "key skyworks missing"); return 1; }
    const MapDef& D = *md;
    report("map registered with bounds 104 x 80", std::fabs((D.bounds.maxX - D.bounds.minX) - 104.0f) < 0.01f && std::fabs((D.bounds.maxZ - D.bounds.minZ) - 80.0f) < 0.01f, D.name);

    g.mapIndex = MAP_NIGHT; g.buildLevel();
    const int nightCol = (int)g.colliders.size(), nightTris = 93340, nightCalls = 7;
    logLine("[swtest] baseline NIGHT DEPOT: colliders=%d triangles=%d", nightCol, nightTris);

    // ---- manifest
    std::vector<GeoItem> items = skyworksManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& s : probs) logLine("[swtest]   manifest problem: %s", s.c_str());
    snprintf(buf, sizeof buf, "%d items, %d problems", (int)items.size(), np);
    report("manifest valid (unique ids, finite, positive dims, materials)", np == 0, buf);
    int cat[GC_COUNT] = {0}, kinds[GK_COUNT] = {0};
    for (auto& it : items) { cat[it.cat]++; kinds[it.kind]++; }
    logLine("[swtest] manifest: walls=%d floors=%d doors=%d windows=%d stairs=%d cover=%d props=%d volumes=%d | houses=%d cars=%d containers=%d scaffold=%d",
            cat[GC_WALL], cat[GC_FLOOR], cat[GC_DOOR], cat[GC_WINDOW], cat[GC_STAIRS], cat[GC_COVER], cat[GC_PROP], cat[GC_VOLUME], kinds[GK_HOUSE], kinds[GK_CAR], kinds[GK_CONTAINER], kinds[GK_SCAFFOLD]);
    {   // collision point symmetry: every solid item has a partner at (-x, -z) with the same kind and base height
        int asym = 0;
        for (auto& it : items) {
            if ((it.flags & GF_VISUAL_ONLY) || it.kind >= GK_VOL_KILL) continue;
            if (std::fabs(it.pos.x) < 0.01f && std::fabs(it.pos.z) < 0.01f) continue;
            bool found = false;
            for (auto& o : items) if (&o != &it && o.kind == it.kind && std::fabs(o.pos.x + it.pos.x) < 0.01f && std::fabs(o.pos.z + it.pos.z) < 0.01f && std::fabs(o.pos.y - it.pos.y) < 0.01f) { found = true; break; }
            if (!found) { asym++; logLine("[swtest]   asymmetric: %s (%.1f, %.1f)", it.id.c_str(), it.pos.x, it.pos.z); }
        }
        snprintf(buf, sizeof buf, "%d unmatched", asym);
        report("collision geometry point-symmetric about the origin (travel-time fairness)", asym == 0, buf);
    }

    // ---- vehicles and containers: collider tightness
    {
        std::vector<AABB> cc; std::vector<Lamp> ll; std::vector<Ramp> rr;
        bool ok = true;
        const int kindsT[] = { 1, 4 }; const float maxH[] = { 1.75f, 3.9f };
        for (int i = 0; i < 2; i++) {
            cc.clear(); LevelKit k(cc, ll, rr);
            k.car(Vec3(0, 0, 0), 0, Vec3(0.5f), false, kindsT[i]);
            float top = 0; for (auto& b : cc) top = std::max(top, b.mx.y);
            logLine("[swtest] vehicle kind %d: %d collider(s), top %.2f m", kindsT[i], (int)cc.size(), top);
            if (cc.empty() || top > maxH[i] || top < 1.0f) ok = false;
        }
        report("vehicle colliders match bodywork", ok, "pickup <= 1.75 m, tipper <= 3.9 m");
    }

    // ---- build the map
    g.mapIndex = D.id; g.buildLevel();
    logLine("[swtest] GIRDERLINE: colliders=%d triangles=%d drawCalls=%d | NIGHT DEPOT: colliders=%d triangles=%d drawCalls=%d", (int)g.colliders.size(), g_swTriangles, g_swDrawCalls, nightCol, nightTris, nightCalls);
    snprintf(buf, sizeof buf, "colliders %d vs %d (x%.2f), triangles %d vs %d (x%.2f), draw calls %d vs %d", (int)g.colliders.size(), nightCol, (double)g.colliders.size() / std::max(1, nightCol),
             g_swTriangles, nightTris, (double)g_swTriangles / nightTris, g_swDrawCalls, nightCalls);
    report("frame-time proxy vs night depot: triangles <= 1.0x, colliders <= 2.5x, draw calls <= 7", g_swTriangles <= nightTris && (int)g.colliders.size() <= (int)(nightCol * 2.5) && g_swDrawCalls <= nightCalls, buf);
    logLine("[swtest] nav %dx%d nodes=%d", g.nav.dimX, g.nav.dimZ, g.nav.nodeCount());
    report("bounds are the MapDef bounds", std::fabs(g.bounds.minX - (D.bounds.minX - 1)) < 0.01f && std::fabs(g.bounds.maxZ - (D.bounds.maxZ + 1)) < 0.01f, "playable +- 1 m wall");

    auto eye = [](const Vec3& p, float h = 1.6f) { return p + Vec3(0, h, 0); };
    auto free_ = [&](const Vec3& p) { return !g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f); };
    auto reach = [&](const Vec3& a, const Vec3& b, float* len = nullptr) {
        std::vector<Vec3> path; bool ok = g.nav.findPath(a, b, path) && !g.nav.lastPathPartial();
        if (len) *len = ok ? g.nav.pathLength(a, path) : -1.0f;
        return ok;
    };

    // ---- nav connectivity
    {
        std::vector<Vec3> all; std::vector<std::string> nm;
        auto add = [&](const std::vector<Vec3>& v, const char* n) { for (size_t i = 0; i < v.size(); i++) { all.push_back(v[i]); nm.push_back(std::string(n) + std::to_string(i)); } };
        add(D.teamA, "teamA"); add(D.teamB, "teamB"); add(D.ffaSpawns, "ffa"); add(D.domPoints, "dom");
        int bad = 0, pairs = 0;
        for (size_t i = 0; i < all.size(); i++) {
            if (!free_(all[i])) { bad++; logLine("[swtest]   %s inside a collider (%.1f, %.1f)", nm[i].c_str(), all[i].x, all[i].z); }
            if (all[i].x < g.bounds.minX + 1 || all[i].x > g.bounds.maxX - 1 || all[i].z < g.bounds.minZ + 1 || all[i].z > g.bounds.maxZ - 1) { bad++; logLine("[swtest]   %s out of bounds", nm[i].c_str()); }
            for (size_t j = i + 1; j < all.size(); j++) { pairs++; if (!reach(all[i], all[j])) { bad++; logLine("[swtest]   no path %s -> %s", nm[i].c_str(), nm[j].c_str()); } }
        }
        snprintf(buf, sizeof buf, "%d points, %d pairs, %d problems", (int)all.size(), pairs, bad);
        report("every spawn / domination point is in bounds, free, and reachable from every other", bad == 0, buf);
    }
    // ---- travel-time symmetry and route census
    {
        float a0A, b0C, a0B, b0B, a0C, b0A;
        bool ok = reach(D.teamA[0], D.domPoints[0], &a0A) && reach(D.teamB[0], D.domPoints[2], &b0C) && reach(D.teamA[0], D.domPoints[1], &a0B) && reach(D.teamB[0], D.domPoints[1], &b0B)
               && reach(D.teamA[0], D.domPoints[2], &a0C) && reach(D.teamB[0], D.domPoints[0], &b0A);
        snprintf(buf, sizeof buf, "A->A %.1f  B->C %.1f | A->B %.1f  B->B %.1f | A->C %.1f  B->A %.1f m", a0A, b0C, a0B, b0B, a0C, b0A);
        report("travel times mirrored (A to A == B to C, centre equal)", ok && std::fabs(a0A - b0C) < 1.5f && std::fabs(a0B - b0B) < 1.5f && std::fabs(a0C - b0A) < 1.5f, buf);
        float spawn = 0; reach(D.teamA[0], D.teamB[0], &spawn);
        snprintf(buf, sizeof buf, "spawn-to-spawn path %.1f m, spawn-to-centre %.1f m (%.0f%%)", spawn, a0B, 100.0f * a0B / std::max(1.0f, spawn));
        report("spawn-to-spawn route is long (>= 75 m) and the centre is about half way", spawn >= 75.0f && a0B / spawn > 0.4f && a0B / spawn < 0.6f, buf);
        const PvpRules* R = pvpRulesForMap(D.id);
        std::string err;
        bool ok2 = R && pvpValidateRules(*R, err, [&](const Vec3& a, const Vec3& b) { float l = 0; return reach(a, b, &l) ? l / 5.0f : 999.0f; });
        report("pvpValidateRules (counts, domination placement, mirrored travel times)", ok2, err.empty() ? "ok" : err.c_str());
        // three routes: temporarily block the centre / north ring / south ring with a wall and confirm the spawns stay connected
        struct Cut { const char* n; Vec3 mn, mx; };
        Cut cuts[] = { {"centre (core + yard)", Vec3(-26, 0, -22), Vec3(26, 6, 22)}, {"north strip", Vec3(-20, 0, -40), Vec3(20, 6, -27)}, {"south strip", Vec3(-20, 0, 27), Vec3(20, 6, 40)},
                       {"west lane", Vec3(-52, 0, -14), Vec3(-30, 6, 0)}, {"east lane", Vec3(30, 0, 0), Vec3(52, 6, 14)} };
        size_t baseCols = g.colliders.size();
        int cutOk = 0;
        for (auto& c : cuts) {
            g.colliders.resize(baseCols); g.colliders.push_back({ c.mn, c.mx });
            g.buildCollisionGrid(); g.buildNavGrid();
            float l = 0; bool r = reach(D.teamA[0], D.teamB[0], &l);
            logLine("[swtest] route cut %-22s: spawn-to-spawn %s %.1f m", c.n, r ? "still connected" : "DISCONNECTED", l);
            if (r) cutOk++;
        }
        g.colliders.resize(baseCols); g.buildCollisionGrid(); g.buildNavGrid();
        snprintf(buf, sizeof buf, "%d of %d single-route cuts leave the spawns connected", cutOk, (int)(sizeof cuts / sizeof cuts[0]));
        report("no single route is the only way across (>= 3 connected routes)", cutOk == (int)(sizeof cuts / sizeof cuts[0]), buf);
    }
    // ---- spawn-to-spawn LOS and upper-floor overlook
    {
        int los = 0, pairs = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) for (float h : { 0.6f, 1.6f }) { pairs++; if (g.lineOfSight(eye(a, h), eye(b, h))) los++; }
        snprintf(buf, sizeof buf, "%d of %d sight lines clear", los, pairs);
        report("no team A / team B spawn line of sight (crouch + eye height)", los == 0, buf);
        // from every sample on the core upper floor: count how many team A / team B candidates are visible; none may see candidates of both teams
        int both = 0, seeA = 0, seeB = 0, samples = 0;
        for (float x = -11.5f; x <= 11.5f; x += 1.0f) for (float z = -8.5f; z <= 8.5f; z += 1.0f) {
            if (g.circleBlocked(x, z, FL_Y, 0.3f, 1.8f, 0.5f)) continue;
            if (std::fabs(g.groundHeightAt(x, z, 0.3f, FL_Y, 0.5f) - FL_Y) > 0.05f) continue;
            samples++;
            Vec3 p(x, FL_Y + 1.6f, z); int a = 0, b = 0;
            for (auto& s : D.teamA) if (g.lineOfSight(p, eye(s, 1.0f))) a++;
            for (auto& s : D.teamB) if (g.lineOfSight(p, eye(s, 1.0f))) b++;
            if (a) seeA++; if (b) seeB++; if (a && b) both++;
        }
        snprintf(buf, sizeof buf, "%d upper-floor samples: %d see an ALPHA candidate, %d see a BRAVO candidate, %d see both", samples, seeA, seeB, both);
        report("core upper floor never overlooks both spawn compounds", samples > 50 && both == 0, buf);
    }
    // ---- stairs, scaffold, ladders
    {
        int flights = 0, bad = 0;
        for (auto& sr : g_stairRecs) {
            if (sr.rise < 3.0f) continue;
            flights++;
            Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            float y = sr.foot.y;
            for (float t = -0.6f; t < sr.run + sr.landing - 0.3f; t += 0.1f) {
                Vec3 p = sr.foot + along * t;
                float gy = g.groundHeightAt(p.x, p.z, 0.34f, y, 0.5f);
                if (gy - y > 0.5f + 1e-3f) { bad++; logLine("[swtest]   stair jump %.2f at t=%.1f foot (%.1f, %.1f)", gy - y, t, sr.foot.x, sr.foot.z); break; }
                y = gy;
            }
            if (std::fabs(y - (sr.foot.y + sr.rise)) > 0.02f) { bad++; logLine("[swtest]   stair at (%.1f, %.1f) ends at y=%.2f", sr.foot.x, sr.foot.z, y); }
            Vec3 top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0);
            if (!reach(D.teamA[0], sr.foot - along * 0.8f) || !reach(D.teamA[0], top)) { bad++; logLine("[swtest]   stair nav link missing (%.1f, %.1f)", sr.foot.x, sr.foot.z); }
        }
        snprintf(buf, sizeof buf, "%d core flights, %d problems", flights, bad);
        report("core stairs: continuous ground height, landing flush at y 3.6, both ends on the nav graph", flights == 2 && bad == 0, buf);
        // upper floor reachable on the nav graph from both teams; every entrance
        Vec3 upW(-8.0f, FL_Y, 6.0f), upE(8.0f, FL_Y, -6.0f);
        bool u1 = reach(D.teamA[0], upW) && reach(D.teamB[0], upW) && reach(D.teamA[0], upE) && reach(D.teamB[0], upE);
        report("upper floor reachable from both teams", u1, u1 ? "ok" : "no path");
        // scaffold: deck at y 3.6, links the core floor and the plinth roof; rails keep the player on it
        bool d1 = std::fabs(g.groundHeightAt(-6.0f, 12.6f, 0.3f, FL_Y, 0.5f) - FL_Y) < 0.04f;
        bool d2 = std::fabs(g.groundHeightAt(-6.0f, 17.5f, 0.3f, FL_Y, 0.5f) - FL_Y) < 0.04f;
        bool d3 = std::fabs(g.groundHeightAt(-6.0f, 8.0f, 0.3f, FL_Y, 0.5f) - FL_Y) < 0.04f;
        bool railL = g.circleBlocked(-7.0f, 12.6f, FL_Y, 0.34f, 1.8f, 0.5f), railR = g.circleBlocked(-5.0f, 12.6f, FL_Y, 0.34f, 1.8f, 0.5f);
        snprintf(buf, sizeof buf, "deck=%d roof=%d core=%d railW=%d railE=%d", (int)d1, (int)d2, (int)d3, (int)railL, (int)railR);
        report("scaffold link: deck, plinth roof and core floor all at y 3.6, side rails solid", d1 && d2 && d3 && railL && railR, buf);
        {   // physical walk: core floor -> deck -> plinth roof with the real capsule (the nav graph snaps the deck to the ground below it, so it is not used here)
            int blockedSteps = 0, dropSteps = 0; float y = FL_Y;
            for (float z = 5.0f; z <= 20.0f; z += 0.1f) {
                if (g.circleBlocked(-6.0f, z, y, 0.34f, 1.8f, 0.5f)) { blockedSteps++; if (blockedSteps % 5 == 1) logLine("[swtest]   blocked at z=%.1f y=%.2f", z, y); }
                float gy = g.groundHeightAt(-6.0f, z, 0.34f, y, 0.5f);
                if (std::fabs(gy - FL_Y) > 0.04f) dropSteps++;
                y = gy;
            }
            snprintf(buf, sizeof buf, "%d blocked steps, %d steps off y 3.6 along x=-6, z 5..20", blockedSteps, dropSteps);
            report("scaffold link walkable end to end (core floor, deck, plinth roof)", blockedSteps == 0 && dropSteps == 0, buf);
        }
        // ladders
        int lb = 0;
        for (auto& l : g.trav.ladders) {
            Vec3 outward = l.dir == 0 ? Vec3(-1, 0, 0) : l.dir == 1 ? Vec3(1, 0, 0) : l.dir == 2 ? Vec3(0, 0, -1) : Vec3(0, 0, 1);
            Vec3 stand = l.pos + outward * 0.5f;
            if (g.circleBlocked(stand.x, stand.z, 0.0f, 0.3f, 1.8f, 0.5f)) { lb++; logLine("[swtest]   ladder foot blocked"); }
            Vec3 into = Vec3(-outward.x, 0, -outward.z);
            Vec3 land = l.pos + into * (l.lip + 0.5f); land.y = l.top;
            if (g.circleBlocked(land.x, land.z, l.top, 0.34f, 1.8f, 0.5f)) { lb++; logLine("[swtest]   ladder landing blocked at (%.1f, %.1f, %.1f)", land.x, land.y, land.z); }
            Vec3 ro = l.pos + outward * 0.3f + Vec3(0, 1.5f, 0); float t = 3; Vec3 n;
            if (!g.rayWorld(ro, into, 1.0f, t, n)) { lb++; logLine("[swtest]   no wall behind the ladder"); }
        }
        snprintf(buf, sizeof buf, "%d ladders, %d problems", (int)g.trav.ladders.size(), lb);
        report("plinth ladders (ground counters to the roof): foot free, wall behind, landing free", g.trav.ladders.size() == 2 && lb == 0, buf);
    }
    // ---- kill volumes and edge barriers
    {
        int shafts = 0; bool floorKill = false;
        for (auto& kv : g.trav.kills) {
            if (kv.box.mx.y > 2.0f && kv.box.mx.y < 4.0f && kv.box.mx.x - kv.box.mn.x < 4) shafts++;
            if (kv.box.mx.y <= -0.5f) floorKill = true;
        }
        report("kill volumes: both lift-shaft holes + out-of-map safety floor", shafts == 2 && floorKill, shafts == 2 && floorKill ? "ok" : "missing");
        // upper-floor perimeter: rail line blocked everywhere except the four documented gaps
        int open = 0;
        for (float z = -8.6f; z <= 8.6f; z += 0.5f) { if (!g.circleBlocked(-12.1f, z, FL_Y, 0.2f, 1.8f, 0.5f)) { if (!(z > -5.6f && z < -3.4f)) open++; } }
        for (float z = -8.6f; z <= 8.6f; z += 0.5f) { if (!g.circleBlocked(12.1f, z, FL_Y, 0.2f, 1.8f, 0.5f)) { if (!(z > 3.4f && z < 5.6f)) open++; } }
        for (float x = -11.8f; x <= 11.8f; x += 0.5f) { if (!g.circleBlocked(x, 9.1f, FL_Y, 0.2f, 1.8f, 0.5f)) { if (!(x > -7.1f && x < -4.9f)) open++; } }
        for (float x = -11.8f; x <= 11.8f; x += 0.5f) { if (!g.circleBlocked(x, -9.1f, FL_Y, 0.2f, 1.8f, 0.5f)) { if (!(x > 4.9f && x < 7.1f)) open++; } }
        snprintf(buf, sizeof buf, "%d open samples outside the four gaps", open);
        report("upper-floor edge barriers closed except the stair and scaffold gaps", open == 0, buf);
        // a body walking off the open south side of the shaft hole is killed: ground check at the hole centre is below the volume top
        float hy = g.groundHeightAt(-4.5f, -4.5f, 0.3f, FL_Y, 5.0f);
        snprintf(buf, sizeof buf, "ground at the hole centre y=%.2f", hy);
        report("lift shaft hole has no floor (falls into the kill volume)", hy < 3.0f, buf);
    }
    // ---- sightlines
    {
        float worstX = 0, worstZ = 0; Vec3 wx, wz; std::map<int, float> rowEW, colNS;
        for (float z = D.bounds.minZ + 0.5f; z <= D.bounds.maxZ - 0.5f; z += 0.5f) for (float x = D.bounds.minX + 1; x <= D.bounds.maxX - 1; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 120, lim = D.bounds.maxX - x; Vec3 n;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            if (t > 40.0f && std::fmod(x + 51.0f, 4.0f) < 0.01f) { auto& e = rowEW[(int)std::floor(z / 2.0f) * 2]; e = std::max(e, t); }
            if (t > worstX) { worstX = t; wx = Vec3(x, 0, z); }
        }
        for (float x = D.bounds.minX + 0.5f; x <= D.bounds.maxX - 0.5f; x += 0.5f) for (float z = D.bounds.minZ + 1; z <= D.bounds.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 120, lim = D.bounds.maxZ - z; Vec3 n;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > 60.0f) { auto& e = colNS[(int)std::floor(x / 2.0f) * 2]; e = std::max(e, t); }
            if (t > worstZ) { worstZ = t; wz = Vec3(x, 0, z); }
        }
        for (auto& kv : rowEW) logLine("[swtest]   EW>40 rows z=%d..%d max run %.0f", kv.first, kv.first + 2, kv.second);
        for (auto& kv : colNS) logLine("[swtest]   NS cols x=%d..%d max run %.0f", kv.first, kv.first + 2, kv.second);
        snprintf(buf, sizeof buf, "longest east-west run %.1f m from (%.1f, %.1f)", worstX, wx.x, wx.z);
        report("no east-west sightline over 60 m", worstX <= 60.0f, buf);
        report("(generic --maptest rule) no east-west sightline over 40 m on 1 m rows from a 4 m grid", rowEW.empty(), buf);
        snprintf(buf, sizeof buf, "longest north-south run %.1f m from (%.1f, %.1f)", worstZ, wz.x, wz.z);
        report("no north-south sightline over 60 m", worstZ <= 60.0f, buf);
        logLine("[swtest] sightline census: E-W %.1f m, N-S %.1f m (axis-aligned, eye 1.6 m, ground level)", worstX, worstZ);
        // cover rhythm: low rays (0.8 m) along the strips
        struct Lane { const char* n; float z; };
        Lane lanes[] = { {"north strip", -34.0f}, {"south strip", 34.0f}, {"yard north", -20.0f}, {"yard south", 20.0f} };
        for (auto& L : lanes) {
            float worst = 0;
            for (float x = -48; x <= 48; x += 2.0f) {
                if (g.circleBlocked(x, L.z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
                float t = 100; Vec3 n; if (!g.rayWorld(Vec3(x, 0.8f, L.z), Vec3(1, 0, 0), 60.0f, t, n)) t = 60.0f;
                worst = std::max(worst, t);
            }
            logLine("[swtest] lane %s (z=%.0f): longest 0.8 m clear run %.1f m", L.n, L.z, worst);
        }
    }
    // ---- perimeter and out of bounds
    {
        int leaks = 0;
        for (float x = D.bounds.minX + 1; x <= D.bounds.maxX - 1; x += 1.0f) for (int sgn = -1; sgn <= 1; sgn += 2) {
            float z = sgn < 0 ? D.bounds.minZ + 1.0f : D.bounds.maxZ - 1.0f;
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float tt = 5; Vec3 n; if (!g.rayWorld(Vec3(x, 1.0f, z), Vec3(0, 0, (float)sgn), 3.0f, tt, n)) leaks++;
        }
        for (float z = D.bounds.minZ + 1; z <= D.bounds.maxZ - 1; z += 1.0f) for (int sgn = -1; sgn <= 1; sgn += 2) {
            float x = sgn < 0 ? D.bounds.minX + 1.0f : D.bounds.maxX - 1.0f;
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float tt = 5; Vec3 n; if (!g.rayWorld(Vec3(x, 1.0f, z), Vec3((float)sgn, 0, 0), 3.0f, tt, n)) leaks++;
        }
        snprintf(buf, sizeof buf, "edge leaks=%d", leaks);
        report("perimeter closed", leaks == 0, buf);
    }
    // ---- spawn selection
    {
        const PvpRules* R = pvpRulesForMap(D.id);
        int unsafe = 0, picks = 0; std::set<int> used;
        if (R) for (int mode = 0; mode < 2; mode++) {
            PvpSpawnHistory hist;
            std::vector<Vec3> enemies = mode == 0 ? std::vector<Vec3>{ D.domPoints[1], D.teamB[0] + Vec3(6, 0, 0), Vec3(-20, 0, -16) } : std::vector<Vec3>{ D.domPoints[1], Vec3(-24, 0, -8), Vec3(24, 0, 9) };
            for (int i = 0; i < 20; i++) {
                PvpSpawnResult r = pvpPickSpawn(*R, mode == 0 ? PVP_TDM : PVP_FFA, 0, enemies, {}, [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(eye(a), eye(b)); }, hist);
                picks++; if (!r.safe) unsafe++; used.insert(mode * 100 + r.index);
                hist.recent.push_back(r.spawn.pos); if (hist.recent.size() > 4) hist.recent.erase(hist.recent.begin());
            }
        }
        snprintf(buf, sizeof buf, "%d picks, %d unsafe, %d distinct spawns used", picks, unsafe, (int)used.size());
        report("spawn selection finds a safe candidate every time and rotates", R && unsafe == 0 && used.size() >= 6, buf);
    }
    // ---- co-op
    {
        int far_ = 0, los = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            Vec3 d = g.enemySpawns[i] - g.playerSpawn; d.y = 0;
            if (length(d) >= 8.0f) far_++;
            if (g.lineOfSight(eye(g.playerSpawn), eye(g.enemySpawns[i]))) los++;
        }
        snprintf(buf, sizeof buf, "%d enemy spawns, %d >= 8 m away, %d in view of the player spawn", g.enemySpawnCount, far_, los);
        report("co-op / zombie enemy spawns spread out and mostly out of view", g.enemySpawnCount == 12 && far_ == g.enemySpawnCount && los <= 2, buf);
    }
    logLine("[swtest] %d passed, %d failed", g_pass, g_fail);
    g.mapIndex = MAP_STREET; g.buildLevel();
    return g_fail;
}
