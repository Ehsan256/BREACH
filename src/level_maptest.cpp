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
#include <chrono>
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "classic_dust2.h"
#include "level_pool.h"
#include "level_shipment_source.h"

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
    for (int m = 0; m < mapDefCount(); m++) {
        if(m==poolMapId()&&!poolAssetsAvailable()){logLine("[maptest] SKIP Pool Day: optional original assets not installed");continue;}
        if(m==shipmentSourceMapId()&&!shipmentSourceAssetsAvailable()){logLine("[maptest] SKIP SHIPMENT SOURCE: optional original assets not installed");continue;}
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
            if (p.x < g.bounds.minX + 1.0f || p.x > g.bounds.maxX - 1.0f || p.z < g.bounds.minZ + 1.0f || p.z > g.bounds.maxZ - 1.0f) { oob++; logLine("[maptest]   m%d %s#%d out of bounds (%.1f,%.1f)", m, kinds[i], (int)i, p.x, p.z); }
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
        snprintf(nm, sizeof nm, "m%d team spawns out of view", m); snprintf(buf, sizeof buf, "dist %.1f los=%d", std::sqrt((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z)), (int)seen); report(nm, (mapDef(m).modes & MM_DEATHMATCH) ? !seen : true, (mapDef(m).modes & MM_DEATHMATCH) ? buf : "co-op-only insertion: teammates intentionally regroup together");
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
    for (int m = 0; m < mapDefCount(); m++) {
        if(m==poolMapId()&&!poolAssetsAvailable())continue;
        g.mapIndex = m; g.buildLevel();
        float best = 0; Vec3 bs(0,0,0); int bd = 0;
        for (float x = g.bounds.minX + 3; x <= g.bounds.maxX - 3; x += 2) for (float z = g.bounds.minZ + 3; z <= g.bounds.maxZ - 3; z += 2) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1,0,0) : d == 1 ? Vec3(-1,0,0) : d == 2 ? Vec3(0,0,1) : Vec3(0,0,-1);
                float t = 80; Vec3 n;
                float lim = d == 0 ? g.bounds.maxX - x : d == 1 ? x - g.bounds.minX : d == 2 ? g.bounds.maxZ - z : z - g.bounds.minZ;
                if (!g.rayWorld(Vec3(x, 1.6f, z), dir, lim, t, n)) t = lim;
                if (m <= 1 && t > 60.0f) logLine("[maptest]   m%d long run %.1f from (%.0f,%.0f) dir %d", m, t, x, z, d);
                if (t > best) { best = t; bs = Vec3(x, 0, z); bd = d; }
            }
        }
        logLine("[maptest] m%d longest axis sightline %.1f m from (%.0f,%.0f) dir %d", m, best, bs.x, bs.z, bd);
        if (m <= 1) { snprintf(nm, sizeof nm, "m%d no sightline over 60 m", m); snprintf(buf, sizeof buf, "%.1f m", best); report(nm, best <= 60.0f, buf); }
    }

    // ---- E1: per-map world size. Old maps keep the legacy +-37 m / 148x148 nav grid; a synthetic 104x80 m level proves the big one.
    {
        int oldOk = 1;
        for (int m = 0; m < MAP_COUNT; m++) {
            g.mapIndex = m; g.buildLevel();
            if (!(g.bounds.isDefault() && g.nav.dimX == 148 && g.nav.dimZ == 148 && g.nav.originX == -37.0f && g.nav.originZ == -37.0f)) oldOk = 0;
            Vec3 q(99, 0, -99); g.clampToWorld(q);
            if (std::fabs(q.x - 34.9f) > 1e-4f || std::fabs(q.z + 34.9f) > 1e-4f) oldOk = 0;
            auto tn = std::chrono::steady_clock::now(); g.buildNavGrid();
            double nms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tn).count();
            logLine("[maptest] m%d nav %dx%d nodes=%d mem=%.2f MB rebuild %.0f ms", m, g.nav.dimX, g.nav.dimZ, g.nav.nodeCount(), g.nav.memoryBytes() / 1048576.0, nms);
        }
        report("E1 old maps keep default bounds / nav 148x148 / clamp 34.9", oldOk == 1, oldOk ? "ok" : "mismatch");
        {   // default shadow box must be the shipped +-58 m one
            Mat4 lv = Mat4::lookAt(Vec3(0, 0, -4) + g.sunDir * 90.0f, Vec3(0, 0, -4), Vec3(0, 1, 0));
            Mat4 ref = Mat4::ortho(-58, 58, -58, 58, 1.0f, 220.0f) * lv;
            float md = 0; for (int i = 0; i < 16; i++) md = std::max(md, std::fabs(ref.m[i] - g.shadowVP.m[i]));
            snprintf(buf, sizeof buf, "max diff %.6f", md); report("E1 default shadow ortho unchanged", md < 1e-5f, buf);
        }

        // synthetic 104 x 80 m level: perimeter, a dividing wall with a 6 m gap, crates on an 8 m lattice, a raised block
        g.mapIndex = 0; g.buildLevel();
        g.colliders.clear(); g.ramps.clear();
        g.setMapBounds(-52, 52, -40, 40);
        auto box = [&](float cx, float cy, float cz, float sx, float sy, float sz) { g.colliders.push_back({Vec3(cx - sx * 0.5f, cy - sy * 0.5f, cz - sz * 0.5f), Vec3(cx + sx * 0.5f, cy + sy * 0.5f, cz + sz * 0.5f)}); };
        box(-52, 1.5f, 0, 0.8f, 3, 80); box(52, 1.5f, 0, 0.8f, 3, 80); box(0, 1.5f, -40, 104, 3, 0.8f); box(0, 1.5f, 40, 104, 3, 0.8f);
        box(0, 2, -21.5f, 1, 4, 37); box(0, 2, 21.5f, 1, 4, 37);                 // dividing wall at x=0, gap z in [-3,3]
        for (int ix = -5; ix <= 5; ix++) for (int iz = -4; iz <= 4; iz++) {
            float x = ix * 8.0f + 3.0f, z = iz * 8.0f + 3.0f;
            if (std::fabs(x) < 4.0f) continue;
            box(x, 0.75f, z, 2, 1.5f, 2);
        }
        box(30, 1.5f, 0, 10, 3, 10);
        g.playerSpawn = Vec3(-48, 0, -36);
        g.buildCollisionGrid();
        auto t0 = std::chrono::steady_clock::now();
        g.buildNavGrid();
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        snprintf(buf, sizeof buf, "%dx%d cells, %d nodes, %.0f ms, %.2f MB", g.nav.dimX, g.nav.dimZ, g.nav.nodeCount(), ms, g.nav.memoryBytes() / 1048576.0);
        logLine("[maptest] E1 big nav: %s", buf);
        report("E1 104x80 nav grid covers the map", g.nav.dimX >= 208 && g.nav.dimZ >= 160 && g.nav.originX <= -53.0f && g.nav.originZ <= -41.0f, buf);
        report("E1 104x80 nav build < 1500 ms", ms < 1500.0, buf);
        // path across the whole map must go through the wall gap
        std::vector<Vec3> path; Vec3 a(-48, 0, -36), b(48, 0, 36);
        auto t1 = std::chrono::steady_clock::now();
        bool ok = g.nav.findPath(a, b, path) && !g.nav.lastPathPartial();
        double pms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
        float len = ok ? g.nav.pathLength(a, path) : 0.0f, straight = std::sqrt(96.0f * 96.0f + 72.0f * 72.0f);
        bool viaGap = false;
        { Vec3 pr = a; for (auto& w : path) { if ((pr.x < 0.0f) != (w.x < 0.0f)) { float t = (0.0f - pr.x) / (w.x - pr.x); float zc = pr.z + t * (w.z - pr.z); if (std::fabs(zc) < 3.0f) viaGap = true; } pr = w; } }
        if (!ok) viaGap = false;
        snprintf(buf, sizeof buf, "len %.1f (straight %.1f), %d waypoints, %.1f ms, gap=%d", len, straight, (int)path.size(), pms, (int)viaGap);
        logLine("[maptest] E1 big path: %s", buf);
        report("E1 path corner-to-corner across 104x80", ok && len >= straight && len < straight * 1.5f, buf);
        report("E1 path crosses the dividing wall through the gap", viaGap, buf);
        Vec3 q(200, 0, -200); g.clampToWorld(q);
        snprintf(buf, sizeof buf, "(%.1f, %.1f)", q.x, q.z); report("E1 clampToWorld follows bounds", std::fabs(q.x - 50.9f) < 1e-3f && std::fabs(q.z + 38.9f) < 1e-3f, buf);
        bool blockedEdge = g.nav.blockedAt(51.5f, 39.5f, 0.0f);
        bool midFree = !g.nav.blockedAt(40.0f, 20.0f, 0.0f);
        report("E1 nav blocks the outer ring, open ground inside", blockedEdge && midFree, blockedEdge ? "ring blocked" : "ring OPEN");
        // shadow ortho must contain every corner of the bounds (up to 14 m high)
        int outside = 0;
        for (int i = 0; i < 8; i++) {
            float x = (i & 1) ? 52.0f : -52.0f, z = (i & 2) ? 40.0f : -40.0f, y = (i & 4) ? 14.0f : 0.0f;
            const float* m = g.shadowVP.m;
            float cx = m[0]*x + m[4]*y + m[8]*z + m[12], cy = m[1]*x + m[5]*y + m[9]*z + m[13], cz = m[2]*x + m[6]*y + m[10]*z + m[14], cw = m[3]*x + m[7]*y + m[11]*z + m[15];
            if (std::fabs(cx / cw) > 1.0f || std::fabs(cy / cw) > 1.0f || std::fabs(cz / cw) > 1.0f) outside++;
        }
        snprintf(buf, sizeof buf, "%d corners outside, fit span %.1f m (default 116)", outside, g.shadowSpanM);
        report("E1 shadow ortho covers the 104x80 bounds", outside == 0, buf);
        { int base = 2048; int want = std::min(4096, (int)std::ceil(base * std::max(1.0f, g.shadowSpanM / 116.0f) / 256.0f) * 256);
          snprintf(buf, sizeof buf, "span %.1f m -> %d px = %.2f cm/texel (default 5.66)", g.shadowSpanM, want, g.shadowSpanM * 100.0f / want);
          report("E1 shadow texel density within 15% of default", g.shadowSpanM * 100.0f / want < 5.66f * 1.15f, buf); }
        // restore a normal map for whoever runs next
        g.mapIndex = 0; g.buildLevel();
        report("E1 bounds reset to default after buildLevel", g.bounds.isDefault() && g.nav.dimX == 148, "ok");
    }
    // ======================================================== MapDef registry + manifest validation (pack section I)
    {
        // registry sanity
        int n = mapDefCount(), badReg = 0;
        std::set<std::string> keys;
        for (int m = 0; m < n; m++) {
            const MapDef& d = mapDef(m);
            if (d.id != m || !d.key[0] || !d.name[0] || !d.build || !keys.insert(d.key).second) badReg++;
            if (!(d.bounds.minX < d.bounds.maxX && d.bounds.minZ < d.bounds.maxZ)) badReg++;
            if (d.ffaSpawns.size() < 8) badReg++;
            float sl = length(d.light.sunDir); if (!(std::fabs(sl - 1.0f) < 1e-3f)) badReg++;
            if (m < MAP_COUNT && d.hidden) badReg++;
            if (d.meta.ambienceId == nullptr || d.meta.thumbKey == nullptr) badReg++;
        }
        snprintf(buf, sizeof buf, "%d maps, %d problems", n, badReg); report("mapdef registry sane", n >= MAP_COUNT + 1 && badReg == 0, buf);
        bool stepOk = true;
        for (int c = 0; c < n; c++) for (int dir = -1; dir <= 1; dir += 2) if (mapDef(mapMenuStep(c, dir)).hidden) stepOk = false;
        report("menu map step skips hidden maps", stepOk && mapDef(MAP_GREYBOX).hidden, "greybox hidden");
        report("map lookup by key", mapDefByKey("greybox") == &mapDef(MAP_GREYBOX) && mapDefByKey("nope") == nullptr, "greybox/nope");
        // bounds hook fires from buildLevel with the map bounds
        static int s_hookCalls; static float s_hookMax;
        s_hookCalls = 0; s_hookMax = 0;
        g_setMapBoundsHook = [](Game&, float, float, float x1, float) { s_hookCalls++; s_hookMax = x1; };
        g.mapIndex = MAP_GREYBOX; g.buildLevel();
        g_setMapBoundsHook = nullptr;
        snprintf(buf, sizeof buf, "calls=%d maxX=%.1f", s_hookCalls, s_hookMax); report("setMapBounds hook called from buildLevel", s_hookCalls == 1 && s_hookMax == mapDef(MAP_GREYBOX).bounds.maxX, buf);
    }
    {
        std::vector<GeoItem> items = greyboxManifest();
        std::vector<std::string> probs;
        int np = validateManifest(items, &probs);
        for (auto& p : probs) logLine("[maptest]   manifest: %s", p.c_str());
        snprintf(buf, sizeof buf, "%d items, %d problems", (int)items.size(), np); report("greybox manifest valid (unique ids, finite, positive dims, mats)", np == 0 && items.size() > 40, buf);
        // negative cases
        std::vector<GeoItem> t = items; t[1].id = t[0].id;
        report("manifest check catches duplicate id", validateManifest(t) > 0, "dup");
        t = items; t[2].pos.x = NAN;
        report("manifest check catches non-finite transform", validateManifest(t) > 0, "nan");
        t = items; t[3].dim.y = 0;
        report("manifest check catches non-positive dimension", validateManifest(t) > 0, "zero dim");
        t = items; t[3].mat = 99;
        report("manifest check catches unknown material", validateManifest(t) > 0, "mat 99");
        // mirror: involution + stairs flip + house sides
        int badMir = 0;
        const MirrorMode modes[3] = { MIR_X, MIR_Z, ROT180 };
        for (MirrorMode mm : modes) for (auto& it : items) {
            GeoItem a = mirrorItem(mirrorItem(it, mm, "_a"), mm, "_b");
            float dy = std::fabs(std::fmod(a.yawDeg - it.yawDeg + 540.0f, 360.0f) - 180.0f);
            if (std::fabs(a.pos.x - it.pos.x) > 1e-3f || std::fabs(a.pos.z - it.pos.z) > 1e-3f || dy > 1e-2f || a.ops.size() != it.ops.size()) badMir++;
            for (size_t i = 0; i < it.ops.size() && i < a.ops.size(); i++) if (std::fabs(a.ops[i].a - it.ops[i].a) > 1e-3f || std::fabs(a.ops[i].b - it.ops[i].b) > 1e-3f || a.ops[i].side != it.ops[i].side) badMir++;
        }
        snprintf(buf, sizeof buf, "%d mismatches", badMir); report("mirror X / Z / rotate180 twice = identity", badMir == 0, buf);
        GeoItem st; st.kind = GK_STAIRS; st.pos = Vec3(-13, 0, -15); st.yawDeg = 0;
        GeoItem sm = mirrorItem(st, MIR_X, "m"), sz = mirrorItem(st, MIR_Z, "z"), sr = mirrorItem(st, ROT180, "r");
        report("mirror flips stair ascent direction", std::fabs(sm.pos.x - 13) < 1e-3f && std::fabs(sm.yawDeg - 180) < 1e-2f && std::fabs(sz.pos.z - 15) < 1e-3f && std::fabs(sz.yawDeg) < 1e-2f
               && std::fabs(sr.yawDeg - 180) < 1e-2f && std::fabs(sr.pos.x - 13) < 1e-3f && std::fabs(sr.pos.z - 15) < 1e-3f, "yaw 0 -> 180 (X), 0 (Z), 180 (R)");
        // pairs actually emitted by greyboxManifest are mirror images
        int asym = 0;
        for (auto& it : items) {
            size_t L = it.id.size();
            if (L > 2 && it.id.compare(L - 2, 2, "_m") == 0) {
                std::string base = it.id.substr(0, L - 2);
                const GeoItem* o = nullptr;
                for (auto& x : items) if (x.id == base) o = &x;
                if (!o || std::fabs(o->pos.x + it.pos.x) > 1e-3f || std::fabs(o->pos.z - it.pos.z) > 1e-3f) asym++;
            }
        }
        snprintf(buf, sizeof buf, "%d asymmetric", asym); report("greybox east half mirrors the west half", asym == 0, buf);
        // builder emits colliders only where the flags say so
        std::vector<AABB> cc; std::vector<Lamp> ll; std::vector<Ramp> rr;
        LevelKit k(cc, ll, rr);
        GeoBuildResult br = buildManifest(k, items);
        int badCol = 0, solid = 0, vis = 0;
        for (size_t i = 0; i < items.size(); i++) {
            const GeoItem& it = items[i];
            bool wantNone = !(it.flags & GF_COLLIDE) || (it.flags & GF_VISUAL_ONLY) || it.kind == GK_AWNING || it.kind == GK_LADDER || it.kind >= GK_VOL_KILL;
            if (wantNone) { vis++; if (br.colAdded[i] != 0) { badCol++; logLine("[maptest]   manifest %s should not collide (%d)", it.id.c_str(), br.colAdded[i]); } }
            else { solid++; if (br.colAdded[i] < 1) { badCol++; logLine("[maptest]   manifest %s has no collider", it.id.c_str()); } }
        }
        snprintf(buf, sizeof buf, "%d solid, %d visual-only, %d bad", solid, vis, badCol); report("manifest colliders match flags (no stray visual-only collision)", badCol == 0 && solid > 20 && vis > 5, buf);
        const auto& vols = geoVolumes();
        int nk = 0, nd = 0, ns = 0, nl = 0; bool killCovers = true;
        const MapBounds& GB = mapDef(MAP_GREYBOX).bounds;
        for (auto& v : vols) {
            if (v.kind == GK_VOL_KILL) { nk++; if (v.mn.x > GB.minX || v.mx.x < GB.maxX || v.mn.z > GB.minZ || v.mx.z < GB.maxZ || v.mx.y > 0) killCovers = false; }
            else if (v.kind == GK_VOL_DOM) nd++; else if (v.kind == GK_VOL_SAFE) ns++; else if (v.kind == GK_VOL_LADDER) nl++;
        }
        snprintf(buf, sizeof buf, "kill=%d dom=%d safe=%d ladder=%d", nk, nd, ns, nl); report("manifest volumes recorded (kill covers bounds, 3 dom, 2 safe, ladder)", nk >= 1 && killCovers && nd == 3 && ns == 2 && nl >= 1, buf);
    }
    {   // new LevelKit helpers
        std::vector<AABB> cc; std::vector<Lamp> ll; std::vector<Ramp> rr;
        auto hit = [&](float x, float y, float z) { for (auto& b : cc) if (b.contains(Vec3(x, y, z))) return true; return false; };
        {
            LevelKit k(cc, ll, rr);
            k.fenceLine(Vec3(0, 0, 0), Vec3(10, 0, 0), 1.6f, Vec3(0.5f), { {4, 6} });
            report("fenceLine: solid either side of the gap, open inside it", hit(2, 0.8f, 0) && hit(8, 0.8f, 0) && !hit(5, 0.8f, 0) && !hit(4.2f, 0.8f, 0) && !hit(5.8f, 0.8f, 0), "gap 4..6");
            cc.clear(); LevelKit k2(cc, ll, rr);
            k2.chainlink(Vec3(0, 0, 0), Vec3(0, 0, 12), 2.2f, { {5, 7} });
            report("chainlink: gap is passable", hit(0, 1.0f, 2) && hit(0, 1.0f, 10) && !hit(0, 1.0f, 6), "gap 5..7");
            cc.clear(); LevelKit k3(cc, ll, rr);
            k3.houseShell(0, 0, 8, 6, 3, 0.3f, Vec3(0.6f), { {0, 2.0f, 3.4f, 0, 2.2f}, {3, 2.0f, 3.4f, 0, 2.2f}, {2, 2.0f, 3.0f, 1.0f, 2.2f} }, true);
            bool doors = !hit(2.7f, 1.0f, 0) && !hit(8, 1.0f, 2.7f), solidW = hit(6, 1.0f, 0) && hit(0, 1.0f, 5), win = !hit(0, 1.6f, 2.5f) && hit(0, 0.5f, 2.5f), roofOk = hit(4, 3.1f, 3);
            snprintf(buf, sizeof buf, "doors=%d walls=%d window=%d roof=%d", doors, solidW, win, roofOk); report("houseShell: doors/window open, walls + roof solid", doors && solidW && win && roofOk, buf);
            cc.clear(); LevelKit k4(cc, ll, rr);
            k4.fuselage(Vec3(0, 0, 0), 0, 8, 2.6f, Vec3(0.5f));
            size_t nf = cc.size();
            bool tight = true; for (auto& b : cc) if (b.mx.y > 2.7f) tight = false;
            snprintf(buf, sizeof buf, "%d boxes, tallest ok=%d", (int)nf, tight); report("fuselage: several tight boxes (no tall invisible collision)", nf >= 4 && tight && !hit(0, 3.0f, 0), buf);
            cc.clear(); LevelKit k5(cc, ll, rr);
            k5.scaffoldWalk(Vec3(-6, 3, 0), Vec3(6, 3, 0), 2.4f, Vec3(0.5f));
            report("scaffoldWalk: deck solid at height, walkable underneath", hit(0, 2.95f, 0) && !hit(0, 1.0f, 0) && !hit(0, 0.5f, 0.3f), "deck y 3, centre clear below");
            cc.clear(); LevelKit k6(cc, ll, rr);
            k6.sandbagCluster(Vec3(0, 0, 0), 0, 0); size_t a0 = cc.size(); k6.sandbagCluster(Vec3(20, 0, 0), 0, 1); size_t a1 = cc.size() - a0; k6.sandbagCluster(Vec3(40, 0, 0), 0, 2); size_t a2 = cc.size() - a0 - a1;
            snprintf(buf, sizeof buf, "colliders %d/%d/%d", (int)a0, (int)a1, (int)a2); report("sandbagCluster presets emit colliders", a0 > 0 && a1 > a0 && a2 > 0, buf);
            cc.clear(); LevelKit k7(cc, ll, rr);
            k7.awning(Vec3(0, 0, 0), 2, 3, 1.4f, 2.5f, Vec3(0.3f)); k7.ladderVisual(Vec3(5, 0, 0), 3, 0);
            report("awning + ladderVisual are visual only", cc.empty(), "0 colliders");
        }
    }
    // ======================================================== PvP layout validation (every registered map that defines teams)
    for (int m = 0; m < mapDefCount(); m++) {
        if(m==poolMapId()&&!poolAssetsAvailable())continue;
        const MapDef& D = mapDef(m);
        if (D.teamA.empty() || D.teamB.empty()) continue;
        if (m == shipmentSourceMapId()) {
            // Imported mp_shipment brush work: the legacy projection below needs one
            // floor plus LevelKit stair/objective metadata. Validate its real hull instead.
            extern int runShipmentSourceTests(Game&);
            g_fail += runShipmentSourceTests(g);
            continue;
        }
        g.mapIndex = m; g.buildLevel();
        const MapBounds& B = D.bounds;
        if(dust2Active()) {
            // The checks below project all routes onto the first team's floor
            // and require LevelKit stair metadata. Imported BSP floors instead
            // need the real multi-layer graph and physical hull walks. Keep the
            // legacy checks unchanged for every procedurally authored arena.
            extern int runSiroccoTests(Game&);
            g_fail+=m==poolMapId()?runPoolTests(g):runSiroccoTests(g);
            continue;
        }
        // coarse 1 m walk grid from the real collision test
        const int NX = (int)std::ceil(B.maxX - B.minX), NZ = (int)std::ceil(B.maxZ - B.minZ);
        std::vector<char> blk((size_t)NX * NZ, 0);
        auto cellX = [&](float x) { return std::max(0, std::min(NX - 1, (int)std::floor(x - B.minX))); };
        auto cellZ = [&](float z) { return std::max(0, std::min(NZ - 1, (int)std::floor(z - B.minZ))); };
        for (int cz = 0; cz < NZ; cz++) for (int cx = 0; cx < NX; cx++)
            blk[(size_t)cz * NX + cx] = g.circleBlocked(B.minX + cx + 0.5f, B.minZ + cz + 0.5f, D.teamA[0].y, 0.34f, 1.8f, 0.5f) ? 1 : 0;
        // BFS path (4-neighbour); `extra` = additional blocked cells; returns cell path or empty
        auto bfs = [&](Vec3 a, Vec3 b, const std::vector<char>& extra) {
            std::vector<int> prev((size_t)NX * NZ, -2), path;
            int s = cellZ(a.z) * NX + cellX(a.x), t = cellZ(b.z) * NX + cellX(b.x);
            std::deque<int> q; q.push_back(s); prev[s] = -1;
            while (!q.empty() && prev[t] == -2) {
                int c = q.front(); q.pop_front();
                int cx = c % NX, cz = c / NX;
                const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
                for (int d = 0; d < 4; d++) {
                    int nx = cx + dx[d], nz = cz + dz[d];
                    if (nx < 0 || nz < 0 || nx >= NX || nz >= NZ) continue;
                    int ni = nz * NX + nx;
                    if (prev[ni] != -2 || (blk[ni] && ni != t) || (!extra.empty() && extra[ni] && ni != t)) continue;
                    prev[ni] = c; q.push_back(ni);
                }
            }
            if (prev[t] == -2) return path;
            for (int c = t; c != -1; c = prev[c]) path.push_back(c);
            std::reverse(path.begin(), path.end());
            return path;
        };
        // number of distinct routes: block the middle half of each found path (radius 2 cells) and search again
        auto routes = [&](Vec3 a, Vec3 b, int maxR, float* firstLen) {
            std::vector<char> extra((size_t)NX * NZ, 0);
            int found = 0;
            for (int r = 0; r < maxR; r++) {
                std::vector<int> p = bfs(a, b, extra);
                if (p.empty()) break;
                if (r == 0 && firstLen) *firstLen = (float)p.size();
                found++;
                size_t i0 = p.size() / 4, i1 = p.size() * 3 / 4;
                for (size_t i = i0; i < i1; i++) {
                    int cx = p[i] % NX, cz = p[i] / NX;
                    for (int oz = -2; oz <= 2; oz++) for (int ox = -2; ox <= 2; ox++) {
                        int nx = cx + ox, nz = cz + oz;
                        if (nx >= 0 && nz >= 0 && nx < NX && nz < NZ) extra[(size_t)nz * NX + nx] = 1;
                    }
                }
            }
            return found;
        };
        // spawns: in bounds, free, nav-reachable, no cross-team LOS
        int oob = 0, blocked = 0, unreach = 0, los = 0;
        std::vector<Vec3> all = D.teamA; all.insert(all.end(), D.teamB.begin(), D.teamB.end());
        for (auto& p : all) {
            if (p.x < B.minX || p.x > B.maxX || p.z < B.minZ || p.z > B.maxZ) oob++;
            if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) blocked++;
            std::vector<Vec3> path;
            if (!(g.nav.findPath(D.teamA[0], p, path) && !g.nav.lastPathPartial())) unreach++;
        }
        for (auto& a : D.teamA) for (auto& b : D.teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) los++;
        snprintf(buf, sizeof buf, "%d candidates: %d out, %d blocked, %d unreachable", (int)all.size(), oob, blocked, unreach);
        snprintf(nm, sizeof nm, "m%d pvp spawns in bounds, free and reachable", m); report(nm, oob == 0 && blocked == 0 && unreach == 0, buf);
        snprintf(buf, sizeof buf, "%d visible pairs of %d", los, (int)(D.teamA.size() * D.teamB.size()));
        snprintf(nm, sizeof nm, "m%d no team A to team B spawn line of sight", m); report(nm, los == 0, buf);
        // route graph connects the two halves with at least three routes
        float len0 = 0;
        int nr = routes(D.teamA[0], D.teamB[0], 5, &len0);
        snprintf(buf, sizeof buf, "%d routes, shortest %.0f cells", nr, len0);
        snprintf(nm, sizeof nm, "m%d route graph connects halves (>=3 routes)", m); report(nm, nr >= 3, buf);
        // objectives: free, nav-reachable and approachable by >=2 routes from each team; travel times balanced
        int badObj = 0;
        for (size_t i = 0; i < D.domPoints.size(); i++) {
            const Vec3& o = D.domPoints[i];
            std::vector<Vec3> path;
            bool free_ = !g.circleBlocked(o.x, o.z, o.y, 0.34f, 1.8f, 0.5f);
            bool nav = g.nav.findPath(D.teamA[0], o, path) && !g.nav.lastPathPartial();
            float la = 0, lb = 0;
            int ra = routes(D.teamA[0], o, 3, &la), rb = routes(D.teamB[0], o, 3, &lb);
            bool ok = free_ && nav && ra >= 2 && rb >= 2;
            if (i == 1) ok = ok && std::fabs(la - lb) <= 2.0f;                     // contested point: equal travel time for both teams
            if (!ok) { badObj++; logLine("[maptest]   m%d objective %d: free=%d nav=%d routes A=%d B=%d len A=%.0f B=%.0f", m, (int)i, (int)free_, (int)nav, ra, rb, la, lb); }
        }
        snprintf(buf, sizeof buf, "%d points, %d bad", (int)D.domPoints.size(), badObj);
        snprintf(nm, sizeof nm, "m%d objectives reachable from >=2 routes per team", m); report(nm, D.domPoints.size() == 3 && badObj == 0, buf);
        // stairs: top and bottom both on the nav graph
        int badStairs = 0;
        for (auto& sr : g_stairRecs) {
            Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            Vec3 bottom = sr.foot - along * 0.8f;
            Vec3 top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0);
            std::vector<Vec3> p1, p2;
            bool a = g.nav.findPath(D.teamA[0], bottom, p1) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(D.teamA[0], top, p2) && !g.nav.lastPathPartial();
            if (!a || !b) { badStairs++; logLine("[maptest]   m%d stair at (%.1f,%.1f) bottom=%d top=%d", m, sr.foot.x, sr.foot.z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d flights, %d bad", (int)g_stairRecs.size(), badStairs);
        snprintf(nm, sizeof nm, "m%d stairs top and bottom on the nav graph", m); report(nm, !g_stairRecs.empty() && badStairs == 0, buf);
        // no dominant lane: no axis sightline over 40 m at eye height inside the bounds
        float worst = 0, wx = 0, wz = 0;
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 1.0f) for (float x = B.minX + 1; x <= B.maxX - 1; x += 4.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 80; Vec3 n;
            float lim = B.maxX - x;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            if (t > worst) { worst = t; wx = x; wz = z; }
        }
        snprintf(buf, sizeof buf, "longest east-west clear run %.1f m from (%.0f,%.0f)", worst, wx, wz);
        snprintf(nm, sizeof nm, "m%d no sightline over 40 m along x", m); report(nm, worst <= 40.0f, buf);
    }
    { extern int runLadderChecks(Game&); g_fail += runLadderChecks(g); }   // ladder_check.cpp
    { extern int runFoundryChecks(Game&); g_fail += runFoundryChecks(g); }   // foundry_test.cpp
    g.mapIndex = MAP_STREET; g.buildLevel();
    logLine("[maptest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
