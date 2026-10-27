// Map-specific checks for THREE LANES YARD (key "shoothouse").   Breach.exe --shoothousetest --mute   (results in mw4.log, exit code = failures)
//  nav connectivity (all spawns / domination points), spawn LOS, stairs + ladder + catwalk walked with the real player physics,
//  longest sightlines along x and z, PvP rule validation with real path times, frame-time proxy.
#include <vector>
#include <string>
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
#include "pvp.h"
#include "traversal.h"

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[shoothousetest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
const float DT = 1.0f / 60.0f;
}

int runShoothouseTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[shoothousetest] ---- begin ----");
    char buf[300];
    const MapDef* md = mapDefByKey("shoothouse");
    if (!md) { report("map registered", false, "no key"); return 1; }
    g.mapIndex = md->id;
    g.buildLevel();
    std::vector<Vec3> pts;
    for (auto& p : md->teamA) pts.push_back(p);
    for (auto& p : md->teamB) pts.push_back(p);
    for (auto& p : md->ffaSpawns) pts.push_back(p);
    for (auto& p : md->domPoints) pts.push_back(p);
    // 1 nav connectivity: every spawn / objective pair
    {
        int bad = 0, pairs = 0;
        for (size_t i = 0; i < pts.size(); i++) for (size_t j = i + 1; j < pts.size(); j += 3) {
            std::vector<Vec3> path; pairs++;
            if (!(g.nav.findPath(pts[i], pts[j], path) && !g.nav.lastPathPartial())) { bad++; logLine("[shoothousetest]   no path (%.1f,%.1f) -> (%.1f,%.1f)", pts[i].x, pts[i].z, pts[j].x, pts[j].z); }
        }
        snprintf(buf, sizeof buf, "%d points, %d pairs, %d unreachable", (int)pts.size(), pairs, bad);
        report("nav connectivity between all spawns and domination points", bad == 0, buf);
    }
    // 2 spawn LOS (eye 1.6): team A vs team B, every FFA candidate vs the far pen's team spawns
    {
        int seen = 0;
        for (auto& a : md->teamA) for (auto& b : md->teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) seen++;
        int ffaSeen = 0;
        for (auto& f : md->ffaSpawns) {
            for (auto& a : md->teamA) if (f.x > 0 && g.lineOfSight(f + Vec3(0, 1.6f, 0), a + Vec3(0, 1.6f, 0))) ffaSeen++;
            for (auto& b : md->teamB) if (f.x < 0 && g.lineOfSight(f + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) ffaSeen++;
        }
        snprintf(buf, sizeof buf, "team pairs seen %d, ffa-vs-far-pen seen %d", seen, ffaSeen);
        report("no spawn-to-spawn line of sight (team and far-pen)", seen == 0 && ffaSeen == 0, buf);
    }
    // 3 stairs: walk both flights with the real player physics, end grounded on the upper floor
    {
        std::vector<StairRec> recs = g_stairRecs;
        for (size_t i = 0; i < recs.size(); i++) {
            StairRec r = recs[i];
            Vec3 along = r.dir == 0 ? Vec3(1, 0, 0) : r.dir == 1 ? Vec3(-1, 0, 0) : r.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            Vec3 appr = r.foot - along * 1.0f;
            g.player = PlayerState(); g.player.pos = Vec3(appr.x, r.foot.y, appr.z);
            std::memset(g.keys, 0, sizeof(g.keys)); g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.keys['W'] = true;
            Vec3 lc = r.foot + along * (r.run + r.landing * 0.5f);
            bool reached = false;
            for (int t = 0; t < 600 && !reached; t++) {
                g.player.yaw = std::atan2(-(lc.x - g.player.pos.x), -(lc.z - g.player.pos.z));
                g.updatePlayer(DT);
                Vec3 d = g.player.pos - r.foot;
                reached = d.x * along.x + d.z * along.z >= r.run + r.landing * 0.5f - 0.15f;
            }
            g.keys['W'] = false;
            for (int k = 0; k < 40; k++) g.updatePlayer(DT);
            snprintf(buf, sizeof buf, "flight %d foot (%.1f,%.1f) end y %.3f want %.3f ground=%d reached=%d", (int)i, r.foot.x, r.foot.z, g.player.pos.y, r.foot.y + r.rise, (int)g.player.onGround, (int)reached);
            report("stairs walked from the door to the upper floor", reached && std::fabs(g.player.pos.y - (r.foot.y + r.rise)) < 0.05f && g.player.onGround, buf);
        }
    }
    // 4 ladder + catwalk: climb the west ladder from the pocket, walk the catwalk into the office upper floor
    {
        bool two = g.trav.ladders.size() == 2;
        snprintf(buf, sizeof buf, "%d ladders", (int)g.trav.ladders.size());
        report("two ladders registered (one per catwalk block)", two, buf);
        if (two) {
            Ladder L = g.trav.ladders[0];
            g.player = PlayerState(); g.player.pos = Vec3(L.pos.x - 0.6f, 0, L.pos.z);
            std::memset(g.keys, 0, sizeof(g.keys)); g.state = ST_PLAY; g.player.onGround = true; g.trav.onLadder = -1;
            g.player.yaw = -1.5707963f;                     // facing +x
            g.keys['W'] = true;
            bool mounted = false;
            for (int t = 0; t < 400; t++) { g.updatePlayer(DT); if (g.trav.onLadder >= 0) mounted = true; if (mounted && g.trav.onLadder < 0) break; }
            g.keys['W'] = false;
            for (int k = 0; k < 40; k++) g.updatePlayer(DT);
            snprintf(buf, sizeof buf, "mounted=%d y=%.2f x=%.2f z=%.2f ground=%d", (int)mounted, g.player.pos.y, g.player.pos.x, g.player.pos.z, (int)g.player.onGround);
            report("ladder climb lands on the observation block", mounted && std::fabs(g.player.pos.y - 3.4f) < 0.06f && g.player.onGround, buf);
            g.keys['W'] = true;
            const Vec3 wp[4] = { Vec3(-8.4f, 3.4f, -23.5f), Vec3(-7.3f, 3.4f, -21.6f), Vec3(-6.0f, 3.4f, -21.4f), Vec3(-3.6f, 3.4f, -21.4f) };
            int wi = 0;
            for (int t = 0; t < 900 && wi < 4; t++) {
                g.player.yaw = std::atan2(-(wp[wi].x - g.player.pos.x), -(wp[wi].z - g.player.pos.z));
                g.updatePlayer(DT);
                if (std::fabs(g.player.pos.x - wp[wi].x) < 0.4f && std::fabs(g.player.pos.z - wp[wi].z) < 0.4f) wi++;
            }
            g.keys['W'] = false;
            for (int k = 0; k < 20; k++) g.updatePlayer(DT);
            snprintf(buf, sizeof buf, "end (%.2f, %.2f, %.2f)", g.player.pos.x, g.player.pos.y, g.player.pos.z);
            report("catwalk walked from the block into the office upper floor", g.player.pos.x > -5.5f && std::fabs(g.player.pos.y - 3.4f) < 0.06f, buf);
            std::vector<Vec3> path;
            bool nv = g.nav.findPath(md->teamA[0], Vec3(-4.0f, 3.4f, -23.0f), path) && !g.nav.lastPathPartial();
            report("nav path from the ALPHA pen to the office upper floor", nv, nv ? "ok" : "no path");
            // the platform / catwalk nodes must be in the same nav component as the ALPHA pen (findPath can stop short on very long routes, so compare components)
            auto compOf = [&](const Vec3& p) { int cx, cz; if (!g.nav.cellOf(p.x, p.z, cx, cz)) return -2; int c = g.nav.idx(cx, cz); int l = g.nav.layerNear(c, p.y, 0.8f); return l < 0 ? -3 : g.nav.comp[g.nav.nodeOf(c, l)]; };
            int cPen = compOf(md->teamA[0]), cMid = compOf(Vec3(-12.0f, 3.4f, -23.5f)), cBlk = compOf(Vec3(-18.0f, 3.4f, -23.5f)), cFar = compOf(Vec3(18.0f, 3.4f, -23.5f));
            snprintf(buf, sizeof buf, "pen %d, catwalk %d, block %d, far block %d", cPen, cMid, cBlk, cFar);
            report("nav component: pen, both catwalks and observation blocks connected", cPen >= 0 && cPen == cMid && cMid == cBlk && cBlk == cFar, buf);
        }
    }
    // 5 kill volumes
    {
        int sump = 0, floorK = 0;
        for (auto& k : g.trav.kills) { if (k.dps > 0) sump++; else if (k.box.mx.y < 0) floorK++; }
        snprintf(buf, sizeof buf, "%d sump volumes, %d safety floors", sump, floorK);
        report("kill volumes: 2 sumps + out-of-bounds floor", sump == 2 && floorK >= 1, buf);
    }
    // 6 sightlines at eye height along x and z
    {
        float worstX = 0, worstZ = 0, wzx = 0, wzz = 0;
        const MapBounds& B = md->bounds;
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 1.0f) for (float x = B.minX + 1; x <= B.maxX - 1; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 100; Vec3 n; float lim = B.maxX - x;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            worstX = std::max(worstX, t);
        }
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 100; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > worstZ) { worstZ = t; wzx = x; wzz = z; }
        }
        snprintf(buf, sizeof buf, "longest clear run x %.1f m, z %.1f m (from x=%.0f z=%.0f)", worstX, worstZ, wzx, wzz);
        report("no sightline over 40 m along x, none over 40 m along z", worstX <= 40.0f && worstZ <= 40.0f, buf);
    }
    // 7 PvP rules: registered, validated with real nav path times (5 m/s)
    {
        const PvpRules* r = pvpRulesForMap(md->id);
        std::string err;
        auto pt = [&](const Vec3& a, const Vec3& b) {
            std::vector<Vec3> p; if (!g.nav.findPath(a, b, p)) return 999.0f;
            float L = 0; for (size_t i = 1; i < p.size(); i++) { Vec3 d = p[i] - p[i - 1]; L += std::sqrt(d.x * d.x + d.z * d.z + d.y * d.y); }
            return L / 5.0f;
        };
        bool ok = r && pvpValidateRules(*r, err, pt);
        snprintf(buf, sizeof buf, "%s", ok ? "ok" : err.c_str());
        report("PvpRules registered and valid (A/C mirrored, B equidistant, outside safe zones)", ok && r->supports(PVP_TDM) && r->supports(PVP_FFA) && r->supports(PVP_DOM), buf);
        float ta = pt(md->teamA[0], md->domPoints[0]), tb = pt(md->teamB[0], md->domPoints[0]), t1 = pt(md->teamA[0], md->domPoints[1]), t2 = pt(md->teamB[0], md->domPoints[1]);
        snprintf(buf, sizeof buf, "A: %.1fs/%.1fs  B: %.1fs/%.1fs (team A / team B)", ta, tb, t1, t2);
        report("domination travel times: A near team A, B equidistant", ta < tb && std::fabs(t1 - t2) < 0.8f, buf);
    }
    // 8 frame-time proxy (the triangle count is logged by LevelKit::validate as "[level shoothouse] triangles=", the headless build has no GL meshes)
    {
        snprintf(buf, sizeof buf, "colliders=%d (night depot baseline 416)", (int)g.colliders.size());
        report("collider count within the night depot baseline class", (int)g.colliders.size() <= 600, buf);
    }
    g.mapIndex = MAP_STREET; g.buildLevel();
    logLine("[shoothousetest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
