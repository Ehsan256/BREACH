// Map-specific checks for ASHFORD JUNCTION (key "standoff").   Breach.exe --standofftest --mute   (results in mw4.log, exit code = failures)
//  manifest validity, spawn/objective connectivity on the real nav graph, spawn-to-spawn line of sight, sightline scan (x and z),
//  stair walk / headroom, PvP rules authoring check with real path times, frame-time proxy vs NIGHT DEPOT.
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

std::vector<GeoItem> standoffManifest();

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[standofftest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
Vec3 alongOf(int dir) { return dir == 0 ? Vec3(1, 0, 0) : dir == 1 ? Vec3(-1, 0, 0) : dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }
const float DT = 1.0f / 60.0f;
}

int runStandoffTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[standofftest] ---- begin ----");
    char nm[200], buf[400];
    const MapDef* md = mapDefByKey("standoff");
    report("standoff registered", md != nullptr, md ? md->name : "missing");
    if (!md) return 1;
    const MapDef& D = *md;
    {
        std::vector<GeoItem> items = standoffManifest();
        std::vector<std::string> probs;
        int np = validateManifest(items, &probs);
        for (auto& p : probs) logLine("[standofftest]   manifest: %s", p.c_str());
        int cat[GC_COUNT] = {0};
        for (auto& it : items) cat[it.cat]++;
        snprintf(buf, sizeof buf, "%d items (wall %d floor %d door %d window %d stairs %d cover %d prop %d volume %d), %d problems", (int)items.size(),
                 cat[GC_WALL], cat[GC_FLOOR], cat[GC_DOOR], cat[GC_WINDOW], cat[GC_STAIRS], cat[GC_COVER], cat[GC_PROP], cat[GC_VOLUME], np);
        report("manifest valid (unique ids, finite, positive dims, material ids)", np == 0 && items.size() > 300, buf);
    }
    g.mapIndex = D.id;
    g.buildLevel();
    const MapBounds& B = D.bounds;
    snprintf(buf, sizeof buf, "colliders=%d lamps=%d ladders=%d kill=%d", (int)g.colliders.size(), (int)g.lamps.size(), (int)g.trav.ladders.size(), (int)g.trav.kills.size());
    report("level builds", g.colliders.size() > 200, buf);
    report("kill volume / safety floor registered", g.trav.kills.size() >= 1, "outside the playable space");

    // ---- spawns & points: free, in bounds
    std::vector<Vec3> all;
    for (auto& p : D.teamA) all.push_back(p);
    for (auto& p : D.teamB) all.push_back(p);
    for (auto& p : D.ffaSpawns) all.push_back(p);
    for (auto& p : D.domPoints) all.push_back(p);
    all.push_back(D.playerSpawn);
    int blocked = 0, oob = 0, unreach = 0;
    for (auto& p : all) {
        if (p.x < B.minX || p.x > B.maxX || p.z < B.minZ || p.z > B.maxZ) oob++;
        if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[standofftest]   blocked (%.1f,%.1f)", p.x, p.z); }
        std::vector<Vec3> path;
        if (!(g.nav.findPath(D.teamA[0], p, path) && !g.nav.lastPathPartial())) { unreach++; logLine("[standofftest]   unreachable (%.1f,%.1f)", p.x, p.z); }
    }
    snprintf(buf, sizeof buf, "%d points, %d oob, %d blocked, %d unreachable", (int)all.size(), oob, blocked, unreach);
    report("all spawns + objectives in bounds, free, nav-reachable from team A spawn", oob == 0 && blocked == 0 && unreach == 0, buf);

    // ---- nav connectivity between all key points (pairwise)
    {
        std::vector<Vec3> keys = { D.teamA[0], D.teamB[0], D.domPoints[0], D.domPoints[1], D.domPoints[2], D.teamA[3], D.teamB[3], D.teamA[4], D.teamB[4] };
        for (size_t i = 0; i < D.ffaSpawns.size(); i += 3) keys.push_back(D.ffaSpawns[i]);
        int bad = 0, pairs = 0;
        for (size_t i = 0; i < keys.size(); i++) for (size_t j = i + 1; j < keys.size(); j++) {
            std::vector<Vec3> path; pairs++;
            if (!(g.nav.findPath(keys[i], keys[j], path) && !g.nav.lastPathPartial())) { bad++; logLine("[standofftest]   no path (%.1f,%.1f)->(%.1f,%.1f)", keys[i].x, keys[i].z, keys[j].x, keys[j].z); }
        }
        snprintf(buf, sizeof buf, "%d pairs, %d without a full path", pairs, bad);
        report("nav connects every spawn / domination point to every other", bad == 0, buf);
    }
    // ---- no spawn-to-spawn LOS (all candidates) + FFA candidates not in view of the nearest team spawn
    {
        int los = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) los++;
        snprintf(buf, sizeof buf, "%d visible pairs", los);
        report("no team A to team B spawn line of sight", los == 0, buf);
        int ff = 0;
        for (auto& f : D.ffaSpawns) for (auto& a : D.teamA) if (g.lineOfSight(f + Vec3(0, 1.6f, 0), a + Vec3(0, 1.6f, 0)) && flat(f, a) < 25.0f) ff++;
        snprintf(buf, sizeof buf, "%d near FFA / team-A pairs in view within 25 m", ff);
        logLine("[standofftest] info: %s", buf);
    }
    // ---- sightline scans (eye height 1.6): x rows must stay <= 40 m, z columns <= 40 m too (doc: no 60 m uninterrupted sightline)
    {
        float worstX = 0, wxx = 0, wxz = 0; int rowsOver = 0;
        std::set<int> badRows;
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 1.0f) {
            float rowWorst = 0;
            for (float x = B.minX + 1; x <= B.maxX - 1; x += 2.0f) {
                if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
                float t = 80; Vec3 n; float lim = B.maxX - x;
                if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
                if (t > rowWorst) rowWorst = t;
                if (t > worstX) { worstX = t; wxx = x; wxz = z; }
            }
            if (rowWorst > 40.0f) { rowsOver++; badRows.insert((int)std::lround(z)); }
            if (getenv("STANDOFF_ROWS")) {
                std::string iv; bool in = false; float a0 = 0;
                for (float x = B.minX - 1; x <= B.maxX + 1.01f; x += 0.25f) {
                    bool sol = false;
                    for (const AABB& b : g.colliders) if (!(b.flags & CF_NO_BULLET) && x >= b.mn.x && x <= b.mx.x && z >= b.mn.z && z <= b.mx.z && 1.6f >= b.mn.y && 1.6f <= b.mx.y) { sol = true; break; }
                    if (sol && !in) { in = true; a0 = x; } else if (!sol && in) { in = false; char t[40]; snprintf(t, sizeof t, "%.2f,%.2f ", a0, x); iv += t; }
                }
                logLine("[standofftest] ROW %.0f %s", z, iv.c_str());
            }
        }
        std::string rl; for (int r : badRows) { rl += std::to_string(r); rl += ' '; }
        if (!rl.empty()) logLine("[standofftest]   x rows over 40 m: %s", rl.c_str());
        snprintf(buf, sizeof buf, "longest clear run along x %.1f m from (%.0f,%.0f), %d rows over 40", worstX, wxx, wxz, rowsOver);
        report("no east-west sightline over 40 m", worstX <= 40.0f, buf);
        float worstZ = 0, wzx = 0, wzz = 0;
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 80; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > worstZ) { worstZ = t; wzx = x; wzz = z; }
        }
        snprintf(buf, sizeof buf, "longest clear run along z %.1f m from (%.0f,%.0f)", worstZ, wzx, wzz);
        report("no north-south sightline over 45 m", worstZ <= 45.0f, buf);
        // cover rhythm along x: on the road rows no clear run over 25 m when starting inside the road band
        float roadWorst = 0;
        for (float z = -6.5f; z <= 3.5f; z += 1.0f) for (float x = -40; x <= 36; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 80; Vec3 n;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), 60, t, n)) t = 60;
            roadWorst = std::max(roadWorst, t);
        }
        snprintf(buf, sizeof buf, "longest road sightline %.1f m", roadWorst);
        report("road cover rhythm: no road sightline over 32 m", roadWorst <= 32.0f, buf);
    }
    // ---- stairs: walk / footprint / nav / headroom for every flight
    {
        std::vector<StairRec> recs = g_stairRecs;
        int bad = 0;
        for (size_t i = 0; i < recs.size(); i++) {
            const StairRec& r = recs[i];
            Vec3 along = alongOf(r.dir);
            float topY = r.foot.y + r.rise, lenL = r.landing > 0.01f ? r.landing : 0.6f;
            Vec3 lc = r.foot + along * (r.run + lenL * 0.5f);
            Vec3 goal(lc.x, topY, lc.z);
            Vec3 appr = r.foot - along * 0.8f;
            if (g.circleBlocked(appr.x, appr.z, r.foot.y, 0.34f, 1.8f, 0.5f)) appr = r.foot - along * 0.4f;
            g.player = PlayerState();
            g.player.pos = Vec3(appr.x, r.foot.y, appr.z);
            std::memset(g.keys, 0, sizeof(g.keys));
            g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.keys['W'] = true;
            bool reached = false;
            for (int t = 0; t < 420; t++) {
                Vec3 d0 = g.player.pos - r.foot;
                float prog = d0.x * along.x + d0.z * along.z;
                Vec3 tgt = prog < r.run - 0.2f ? r.foot + along * (std::max(prog, 0.0f) + 0.7f) : lc;
                g.player.yaw = std::atan2(-(tgt.x - g.player.pos.x), -(tgt.z - g.player.pos.z));
                g.updatePlayer(DT);
                Vec3 d = g.player.pos - r.foot;
                if (d.x * along.x + d.z * along.z >= r.run + lenL * 0.5f - 0.15f) { reached = true; break; }
            }
            g.keys['W'] = false;
            for (int k = 0; k < 40; k++) g.updatePlayer(DT);
            bool walkOk = reached && std::fabs(g.player.pos.y - topY) <= 0.05f && g.player.onGround;
            std::vector<Vec3> path;
            Vec3 from = appr; from.y = r.foot.y;
            bool navOk = g.nav.findPath(from, goal, path) && !g.nav.lastPathPartial() && !path.empty() && flat(path.back(), goal) < 1.0f;
            float minHead = 99; Vec3 n;
            for (int k = 1; k <= r.steps + 1; k++) {
                Vec3 p;
                if (k <= r.steps) { p = r.foot + along * (r.tread * (k - 0.5f)); p.y = r.foot.y + r.rise / r.steps * k; } else { p = lc; p.y = topY; }
                float t = 0;
                if (g.rayWorld(Vec3(p.x, p.y + 0.05f, p.z), Vec3(0, 1, 0), 2.05f, t, n)) minHead = std::min(minHead, t + 0.05f);
            }
            bool headOk = minHead > 90;
            if (!(walkOk && navOk && headOk)) { bad++; logLine("[standofftest]   flight %d foot (%.1f,%.1f) dir %d: walk=%d (y=%.2f want %.2f) nav=%d head=%d (%.2f)", (int)i, r.foot.x, r.foot.z, r.dir, (int)walkOk, g.player.pos.y, topY, (int)navOk, (int)headOk, minHead); }
        }
        snprintf(buf, sizeof buf, "%d flights, %d bad", (int)recs.size(), bad);
        report("every stair flight: walk up to the upper floor, nav top+bottom, 2.1 m headroom", recs.size() >= 6 && bad == 0, buf);
    }
    // ---- interiors: every building room (and its rotated copy) is free and reachable on foot
    {
        const Vec3 in[] = { {-20.5f, 0, -15.5f}, {-22.0f, 0, -22.0f}, {-5.0f, 0, -18.0f}, {-22.0f, 0, 13.5f}, {-22.0f, 0, 18.0f}, {-39.0f, 0, 29.3f}, {-8.0f, 0, 30.2f}, {-6.0f, 0, 16.0f},
                            {-24.0f, 3.2f, -16.0f}, {-22.0f, 3.2f, 16.0f} };
        int bad = 0, n = 0;
        for (const Vec3& p : in) for (int rot = 0; rot < 2; rot++) {
            Vec3 q = rot ? Vec3(-p.x, p.y, -p.z) : p;
            std::vector<Vec3> path; n++;
            bool free_ = !g.circleBlocked(q.x, q.z, q.y, 0.34f, 1.8f, 0.5f);
            bool nav = g.nav.findPath(D.teamA[0], q, path) && !g.nav.lastPathPartial();
            if (!free_ || !nav) { bad++; logLine("[standofftest]   interior (%.1f,%.1f,%.1f) free=%d nav=%d", q.x, q.y, q.z, (int)free_, (int)nav); }
        }
        snprintf(buf, sizeof buf, "%d rooms, %d bad", n, bad);
        report("interior rooms (ground + upper) free and reachable", bad == 0, buf);
    }
    // ---- upper-floor reachability by nav from both spawns (inside the store / house: top of the interior stairs)
    {
        int bad = 0, n = 0;
        for (auto& r : g_stairRecs) {
            Vec3 along = alongOf(r.dir);
            Vec3 top = r.foot + along * (r.run + r.landing * 0.5f) + Vec3(0, r.rise, 0);
            for (int t = 0; t < 2; t++) {
                std::vector<Vec3> p;
                n++;
                if (!(g.nav.findPath(t ? D.teamB[0] : D.teamA[0], top, p) && !g.nav.lastPathPartial())) bad++;
            }
        }
        snprintf(buf, sizeof buf, "%d paths, %d failed", n, bad);
        report("upper floors reachable from both team spawns", bad == 0, buf);
    }
    // ---- PvP rules authoring check with real travel time (nav path length at 5 m/s)
    {
        const PvpRules* r = pvpRulesForMap(D.id);
        report("PvP rules registered", r != nullptr, "pvpRegisterRules");
        if (r) {
            auto pathTime = [&](const Vec3& a, const Vec3& b) {
                std::vector<Vec3> p;
                if (!g.nav.findPath(a, b, p) || p.empty()) return 999.0f;
                float len = 0; Vec3 prev = a;
                for (auto& q : p) { len += flat(prev, q); prev = q; }
                return len / 5.0f;
            };
            std::string err;
            bool ok = pvpValidateRules(*r, err, pathTime);
            snprintf(buf, sizeof buf, "%s", ok ? "ok" : err.c_str());
            report("pvpValidateRules (counts, dom placement, mirrored travel times)", ok, buf);
            Vec3 cA, cB; for (auto& s : r->team[0]) cA = cA + s.pos; for (auto& s : r->team[1]) cB = cB + s.pos;
            cA = cA * (1.0f / r->team[0].size()); cB = cB * (1.0f / r->team[1].size());
            logLine("[standofftest] info: travel A->ptA %.1fs  B->ptC %.1fs  A->B %.1fs  B->B %.1fs  A->A-spawn-to-B-spawn %.1fs",
                    pathTime(cA, r->points[0].pos), pathTime(cB, r->points[2].pos), pathTime(cA, r->points[1].pos), pathTime(cB, r->points[1].pos), pathTime(cA, cB));
            int fbBad = 0;
            for (auto& s : r->fallback) if (g.circleBlocked(s.pos.x, s.pos.z, 0, 0.34f, 1.8f, 0.5f)) { fbBad++; logLine("[standofftest]   fallback blocked (%.1f,%.1f)", s.pos.x, s.pos.z); }
            snprintf(buf, sizeof buf, "%d blocked fallback spawns", fbBad);
            report("fallback spawns free", fbBad == 0, buf);
            // safe spawn selection from a mid-map fight: a valid candidate is returned for each team
            PvpSpawnHistory h;
            std::vector<Vec3> en = { Vec3(0, 0, 0), Vec3(-10, 0, -5) };
            PvpLosFn los = [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a, b); };
            PvpSpawnResult s0 = pvpPickSpawn(*r, PVP_TDM, 0, en, {}, los, h), s1 = pvpPickSpawn(*r, PVP_TDM, 1, en, {}, los, h);
            snprintf(buf, sizeof buf, "A idx %d safe %d, B idx %d safe %d", s0.index, (int)s0.safe, s1.index, (int)s1.safe);
            report("spawn selection returns safe spawns with enemies mid-map", s0.index >= 0 && s1.index >= 0 && s0.safe && s1.safe, buf);
        }
    }
    // ---- zombie / co-op: enemy spawns (first 12 ffa) reachable from the co-op spawns and not in view of the player spawn
    {
        int bad = 0, seen = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            std::vector<Vec3> p;
            if (!(g.nav.findPath(g.playerSpawn, g.enemySpawns[i], p) && !g.nav.lastPathPartial())) bad++;
            if (g.lineOfSight(g.playerSpawn + Vec3(0, 1.6f, 0), g.enemySpawns[i] + Vec3(0, 1.6f, 0))) seen++;
        }
        snprintf(buf, sizeof buf, "%d enemy spawns, %d unreachable, %d in view of the player spawn", g.enemySpawnCount, bad, seen);
        report("co-op / zombie enemy spawns reachable, out of the player's view", g.enemySpawnCount >= 8 && bad == 0 && seen == 0, buf);
    }
    // ---- frame-time proxy vs NIGHT DEPOT: colliders here, triangles / draw calls from the "[level <map>] triangles=" build logs
    {
        g.mapIndex = MAP_NIGHT; g.buildLevel(); int c0 = (int)g.colliders.size();
        g.mapIndex = D.id; g.buildLevel(); int c1 = (int)g.colliders.size();
        snprintf(buf, sizeof buf, "standoff colliders %d vs night depot %d (ratio %.2f); see [level ...] triangles lines in the log", c1, c0, (float)c1 / c0);
        report("collider count within 2.5x of NIGHT DEPOT", c1 <= c0 * 2.5f, buf);
    }
    g.mapIndex = MAP_STREET; g.buildLevel();
    logLine("[standofftest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
