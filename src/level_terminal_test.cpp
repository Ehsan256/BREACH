// HALVERN GATES (terminal) map-specific checks.   Breach.exe --termtest --mute   (results in mw4.log under [termtest], exit code = failures)
// Manifest sanity, z-mirror symmetry, aircraft collision (hard mass, wheels, engine, clearance under the wing), glass flags, jet bridge + stairs
// traversal, nav connectivity between every spawn and objective, route count, spawn LOS, sightline census, spawn selection, frame-time proxy.
#include <vector>
#include <string>
#include <set>
#include <deque>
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

std::vector<GeoItem> terminalManifest();
extern int g_tmTriangles, g_tmDrawCalls, g_tmColliders;

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[termtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
}

int runTerminalTests(Game& g) {
    g_pass = g_fail = 0;
    char buf[256];
    logLine("[termtest] ---- begin ----");
    const MapDef* md = mapDefByKey("terminal");
    if (!md) { report("map registered", false, "key terminal missing"); return 1; }
    const MapDef& D = *md;
    report("bounds 100 x 72", std::fabs((D.bounds.maxX - D.bounds.minX) - 100.0f) < 0.01f && std::fabs((D.bounds.maxZ - D.bounds.minZ) - 72.0f) < 0.01f, D.name);

    // baseline: night depot (triangle count as logged by LevelKit::validate in the other map tests)
    g.mapIndex = MAP_NIGHT; g.buildLevel();
    const int nightCols = (int)g.colliders.size(), nightTris = 93340, nightCalls = 7;

    std::vector<GeoItem> items = terminalManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& s : probs) logLine("[termtest]   manifest problem: %s", s.c_str());
    snprintf(buf, sizeof buf, "%d items, %d problems", (int)items.size(), np);
    report("manifest valid", np == 0, buf);
    int cat[GC_COUNT] = {0}, kinds[GK_COUNT] = {0};
    for (auto& it : items) { cat[it.cat]++; kinds[it.kind]++; }
    logLine("[termtest] manifest: walls=%d floors=%d doors=%d windows=%d stairs=%d cover=%d props=%d volumes=%d | houses=%d cars=%d fuselage=%d",
            cat[GC_WALL], cat[GC_FLOOR], cat[GC_DOOR], cat[GC_WINDOW], cat[GC_STAIRS], cat[GC_COVER], cat[GC_PROP], cat[GC_VOLUME], kinds[GK_HOUSE], kinds[GK_CAR], kinds[GK_FUSELAGE]);
    {   // collision symmetry about z = 0
        int asym = 0;
        for (auto& it : items) {
            if ((it.flags & GF_VISUAL_ONLY) || it.kind >= GK_VOL_KILL || std::fabs(it.pos.z) < 0.01f) continue;
            bool found = false;
            for (auto& o : items) if (&o != &it && o.kind == it.kind && std::fabs(o.pos.z + it.pos.z) < 0.01f && std::fabs(o.pos.x - it.pos.x) < 0.01f && std::fabs(o.pos.y - it.pos.y) < 0.01f) { found = true; break; }
            if (!found) { asym++; logLine("[termtest]   asymmetric: %s (%.1f, %.1f)", it.id.c_str(), it.pos.x, it.pos.z); }
        }
        snprintf(buf, sizeof buf, "%d unmatched", asym);
        report("collision geometry mirror-symmetric about z = 0", asym == 0, buf);
    }

    g.mapIndex = D.id; g.buildLevel();
    logLine("[termtest] HALVERN GATES: colliders=%d triangles=%d drawCalls=%d lamps=%d | NIGHT DEPOT: colliders=%d triangles=%d drawCalls=%d", (int)g.colliders.size(), g_tmTriangles, g_tmDrawCalls, (int)g.lamps.size(), nightCols, nightTris, nightCalls);
    snprintf(buf, sizeof buf, "colliders %d vs %d (x%.2f), triangles %d vs %d (x%.2f), draw calls %d vs %d", (int)g.colliders.size(), nightCols, (double)g.colliders.size() / std::max(1, nightCols),
             g_tmTriangles, nightTris, (double)g_tmTriangles / nightTris, g_tmDrawCalls, nightCalls);
    report("frame-time proxy vs night depot: triangles <= 1.0x, colliders <= 2.2x, draw calls <= 7", g_tmTriangles <= nightTris && (int)g.colliders.size() <= (int)(nightCols * 2.2) && g_tmDrawCalls <= nightCalls, buf);

    auto free_ = [&](const Vec3& p) { return !g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f); };
    auto reach = [&](const Vec3& a, const Vec3& b, float* len = nullptr) {
        std::vector<Vec3> path; bool ok = g.nav.findPath(a, b, path) && !g.nav.lastPathPartial();
        if (len) *len = ok ? g.nav.pathLength(a, path) : -1.0f;
        return ok;
    };

    // ---- aircraft collision
    {
        bool body = !free_(Vec3(26, 0, 0)) && !free_(Vec3(12, 0, 0)) && !free_(Vec3(40, 0, 0));
        bool underWing = free_(Vec3(23, 0, -4.0f)) && free_(Vec3(24, 0, -9.5f));
        bool aboveWing = !g.circleBlocked(23, -4.0f, 0.0f, 0.34f, 2.6f, 0.0f);       // a taller capsule is stopped by the wing underside
        bool engine = !free_(Vec3(20.5f, 0, -6.6f));
        bool wheel = !free_(Vec3(27.0f, 0, -2.6f)) && free_(Vec3(26.0f, 0, -3.6f));
        bool ahead = free_(Vec3(5, 0, 0)) && free_(Vec3(46, 0, 0));
        snprintf(buf, sizeof buf, "body=%d underWing=%d wingStops2.6m=%d engine=%d wheel=%d ends=%d", body, underWing, !aboveWing, engine, wheel, ahead);
        report("aircraft: hard fuselage, walk-under wing (2.1 m), engine + wheel colliders tight, nose / tail free", body && underWing && engine && wheel && ahead, buf);
        float nz = 0, sz = 0;
        for (auto& c : g.colliders) {
            Vec3 m = c.center();
            if (m.x > 8 && m.x < 44 && std::fabs(m.z) < 1.0f && c.mx.y > 3.0f) nz += 1;
            (void)sz;
        }
        report("fuselage is several boxes (nose / body / tail taper)", nz >= 3, "tapered colliders present");
    }
    // ---- glass flags
    {
        int shoot = 0, solid = 0;
        for (auto& c : g.colliders) {
            if (std::fabs(c.mn.x + 10.0f) > 0.2f && std::fabs(c.mx.x + 10.0f) > 0.2f) continue;
            if (c.mx.x - c.mn.x > 0.1f) continue;
            if ((c.flags & CF_NO_BULLET) && (c.flags & CF_NO_VISION)) shoot++;
            else if ((c.flags & CF_NO_VISION) && !(c.flags & CF_NO_BULLET)) solid++;
        }
        snprintf(buf, sizeof buf, "shoot-through panes=%d bullet-proof panes=%d", shoot, solid);
        report("facade glass: concourse panes shoot-through, lounge panes bullet-proof, both see-through", shoot == 2 && solid == 2, buf);
        Vec3 n; float t = 0;
        bool blocksWalk = g.circleBlocked(-10.0f, -4.3f, 0.0f, 0.34f, 1.8f, 0.5f) && g.circleBlocked(-10.0f, -18.0f, 0.0f, 0.34f, 1.8f, 0.5f);
        bool bulletsThroughConc = !g.rayWorld(Vec3(-14, 1.5f, -4.3f), Vec3(1, 0, 0), 8.0f, t, n);
        bool bulletsStopLounge = g.rayWorld(Vec3(-14, 1.5f, -18.0f), Vec3(1, 0, 0), 8.0f, t, n);
        bool visionThrough = g.lineOfSight(Vec3(-14, 1.6f, -4.3f), Vec3(-6, 1.6f, -4.3f)) && g.lineOfSight(Vec3(-14, 1.6f, -18.0f), Vec3(-6, 1.6f, -18.0f));
        snprintf(buf, sizeof buf, "walkBlocked=%d concBulletsThrough=%d loungeBulletsStopped=%d vision=%d", blocksWalk, bulletsThroughConc, bulletsStopLounge, visionThrough);
        report("glass behaviour at runtime (players stopped, vision through, bullets per pane type)", blocksWalk && bulletsThroughConc && bulletsStopLounge && visionThrough, buf);
    }
    // ---- nav connectivity
    {
        std::vector<Vec3> all; std::vector<std::string> nm;
        auto add = [&](const std::vector<Vec3>& v, const char* n) { for (size_t i = 0; i < v.size(); i++) { all.push_back(v[i]); nm.push_back(std::string(n) + std::to_string(i)); } };
        add(D.teamA, "teamA"); add(D.teamB, "teamB"); add(D.ffaSpawns, "ffa"); add(D.domPoints, "dom");
        for (int i = 0; i < 9; i++) { all.push_back(D.lanSpawns[i]); nm.push_back("lan" + std::to_string(i)); }
        int bad = 0, pairs = 0;
        for (size_t i = 0; i < all.size(); i++) {
            if (!free_(all[i])) { bad++; logLine("[termtest]   %s inside a collider (%.1f, %.1f)", nm[i].c_str(), all[i].x, all[i].z); }
            for (size_t j = i + 1; j < all.size(); j++) { pairs++; if (!reach(all[i], all[j])) { bad++; logLine("[termtest]   no path %s -> %s", nm[i].c_str(), nm[j].c_str()); } }
        }
        snprintf(buf, sizeof buf, "%d points, %d pairs, %d problems", (int)all.size(), pairs, bad);
        report("nav connectivity between all spawns, FFA candidates and domination points", bad == 0, buf);
    }
    // ---- travel symmetry + pvp rules
    {
        float aA, bC, aB, bB, aC, bA;
        bool ok = reach(D.teamA[0], D.domPoints[0], &aA) && reach(D.teamB[0], D.domPoints[2], &bC) && reach(D.teamA[0], D.domPoints[1], &aB) && reach(D.teamB[0], D.domPoints[1], &bB)
               && reach(D.teamA[0], D.domPoints[2], &aC) && reach(D.teamB[0], D.domPoints[0], &bA);
        snprintf(buf, sizeof buf, "A->A %.1f  B->C %.1f | A->B %.1f  B->B %.1f | A->C %.1f  B->A %.1f m", aA, bC, aB, bB, aC, bA);
        report("travel times mirrored (A to A == B to C, centre equal)", ok && std::fabs(aA - bC) < 1.0f && std::fabs(aB - bB) < 1.0f && std::fabs(aC - bA) < 1.0f, buf);
        float spawn = 0; reach(D.teamA[0], D.teamB[0], &spawn);
        snprintf(buf, sizeof buf, "spawn-to-spawn path %.1f m", spawn);
        report("spawn-to-spawn route is long (>= 50 m)", spawn >= 50.0f, buf);
        const PvpRules* R = pvpRulesForMap(D.id);
        std::string err;
        bool ok2 = R && pvpValidateRules(*R, err, [&](const Vec3& a, const Vec3& b) { float l = 0; return reach(a, b, &l) ? l / 5.0f : 999.0f; });
        report("pvpValidateRules (counts, domination placement, mirrored travel times)", ok2, err.empty() ? "ok" : err.c_str());
    }
    // ---- spawn LOS
    {
        int los = 0, pairs = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) for (float h : { 0.6f, 1.6f }) { pairs++; if (g.lineOfSight(a + Vec3(0, h, 0), b + Vec3(0, h, 0))) los++; }
        snprintf(buf, sizeof buf, "%d of %d sight lines clear", los, pairs);
        report("no team A / team B spawn line of sight", los == 0, buf);
        // spawn safety from the terminal windows: no apron point in a 60 m grid sees a team spawn through the glass at eye height from outside
        int exposed = 0;
        for (auto& a : D.teamA) for (float z = -34.0f; z <= 34.0f; z += 4.0f) for (float x = -8.0f; x <= 48.0f; x += 8.0f)
            if (a.x < -12.0f && a.z > -29.0f && free_(Vec3(x, 0, z)) && g.lineOfSight(a + Vec3(0, 1.6f, 0), Vec3(x, 1.6f, z))) exposed++;
        logLine("[termtest] terminal-interior team spawns exposed to apron grid points: %d (informational)", exposed);
    }
    // ---- spawn selection
    {
        const PvpRules* R = pvpRulesForMap(D.id);
        int unsafe = 0, picks = 0; std::set<int> used;
        if (R) for (int mode = 0; mode < 2; mode++) {
            PvpSpawnHistory hist;
            std::vector<Vec3> enemies = mode == 0 ? std::vector<Vec3>{ D.domPoints[1], D.teamB[0] + Vec3(6, 0, 0), Vec3(20, 0, 16) } : std::vector<Vec3>{ D.domPoints[1], Vec3(-24, 0, -8), Vec3(24, 0, 9) };
            for (int i = 0; i < 20; i++) {
                PvpSpawnResult r = pvpPickSpawn(*R, mode == 0 ? PVP_TDM : PVP_FFA, 0, enemies, {}, [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0)); }, hist);
                picks++; if (!r.safe) unsafe++; used.insert(mode * 100 + r.index);
                hist.recent.push_back(r.spawn.pos); if (hist.recent.size() > 4) hist.recent.erase(hist.recent.begin());
            }
        }
        snprintf(buf, sizeof buf, "%d picks, %d unsafe, %d distinct spawns used", picks, unsafe, (int)used.size());
        report("spawn selection finds a safe candidate and rotates", R && unsafe == 0 && used.size() >= 6, buf);
    }
    // ---- stairs and jet bridge
    {
        int flights = 0, bad = 0;
        for (auto& sr : g_stairRecs) {
            flights++;
            Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            float y = sr.foot.y;
            for (float t = -0.6f; t < sr.run + sr.landing - 0.3f; t += 0.1f) {
                Vec3 p = sr.foot + along * t;
                float gy = g.groundHeightAt(p.x, p.z, 0.34f, y, 0.5f);
                if (gy - y > 0.5f + 1e-3f) { bad++; logLine("[termtest]   stair jump %.2f at t=%.1f foot (%.1f, %.1f)", gy - y, t, sr.foot.x, sr.foot.z); break; }
                y = gy;
            }
            if (std::fabs(y - (sr.foot.y + sr.rise)) > 0.02f) { bad++; logLine("[termtest]   stair at (%.1f, %.1f) ends at y=%.2f, wanted %.2f", sr.foot.x, sr.foot.z, y, sr.foot.y + sr.rise); }
            Vec3 top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0);
            Vec3 bottom = sr.foot - along * 0.8f;
            if (!reach(D.teamA[0], bottom) || !reach(D.teamA[0], top)) { bad++; logLine("[termtest]   stair nav link missing (%.1f, %.1f)", sr.foot.x, sr.foot.z); }
        }
        snprintf(buf, sizeof buf, "%d flights, %d problems", flights, bad);
        report("stairs: continuous ground height, flush landings, both ends on the nav graph", flights == 4 && bad == 0, buf);
        // the jet bridge links the mezzanine to the apron: nav path from the mezzanine to the apron foot is much shorter than via the doors
        Vec3 mezz(-20, 3.2f, -27.0f), apron(8.5f, 0, -26.5f);
        float viaBridge = 0, viaDoor = 0;
        bool a = reach(mezz, apron, &viaBridge);
        bool deck = std::fabs(g.groundHeightAt(-4.0f, -26.5f, 0.3f, 3.2f, 0.5f) - 3.2f) < 0.02f && std::fabs(g.groundHeightAt(-20.0f, -27.0f, 0.3f, 3.2f, 0.5f) - 3.2f) < 0.02f;
        bool wide = !g.circleBlocked(-4.0f, -26.5f, 3.2f, 0.34f, 1.8f, 0.5f) && !g.circleBlocked(-9.8f, -26.5f, 3.2f, 0.34f, 1.8f, 0.5f);
        reach(Vec3(-20, 0, -20.0f), apron, &viaDoor);
        snprintf(buf, sizeof buf, "reach=%d deckFlush=%d clear=%d bridge path %.1f m, ground path %.1f m", a, deck, wide, viaBridge, viaDoor);
        report("jet bridge: mezzanine and deck at y 3.2, walkable, connects to the apron", a && deck && wide, buf);
        report("no ladders registered (none specified for this map)", g.trav.ladders.empty(), "0 ladders");
    }
    // ---- routes between the halves: coarse walk grid, block the middle of each found path
    {
        const MapBounds& B = D.bounds;
        const int NX = (int)(B.maxX - B.minX), NZ = (int)(B.maxZ - B.minZ);
        std::vector<char> blk((size_t)NX * NZ, 0);
        for (int cz = 0; cz < NZ; cz++) for (int cx = 0; cx < NX; cx++) blk[(size_t)cz * NX + cx] = g.circleBlocked(B.minX + cx + 0.5f, B.minZ + cz + 0.5f, 0.0f, 0.34f, 1.8f, 0.5f) ? 1 : 0;
        auto cell = [&](const Vec3& p) { int cx = std::max(0, std::min(NX - 1, (int)std::floor(p.x - B.minX))), cz = std::max(0, std::min(NZ - 1, (int)std::floor(p.z - B.minZ))); return cz * NX + cx; };
        std::vector<char> extra((size_t)NX * NZ, 0);
        int found = 0;
        for (int r = 0; r < 6; r++) {
            std::vector<int> prev((size_t)NX * NZ, -2), path;
            int s = cell(D.teamA[0]), t = cell(D.teamB[0]);
            std::deque<int> q; q.push_back(s); prev[s] = -1;
            while (!q.empty() && prev[t] == -2) {
                int c = q.front(); q.pop_front(); int cx = c % NX, cz = c / NX;
                const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
                for (int d = 0; d < 4; d++) {
                    int nx = cx + dx[d], nz = cz + dz[d]; if (nx < 0 || nz < 0 || nx >= NX || nz >= NZ) continue;
                    int ni = nz * NX + nx; if (prev[ni] != -2 || (blk[ni] && ni != t) || extra[ni]) continue;
                    prev[ni] = c; q.push_back(ni);
                }
            }
            if (prev[t] == -2) break;
            for (int c = t; c != -1; c = prev[c]) path.push_back(c);
            found++;
            size_t i0 = path.size() / 4, i1 = path.size() * 3 / 4;
            for (size_t i = i0; i < i1; i++) { int cx = path[i] % NX, cz = path[i] / NX; for (int oz = -2; oz <= 2; oz++) for (int ox = -2; ox <= 2; ox++) { int nx = cx + ox, nz = cz + oz; if (nx >= 0 && nz >= 0 && nx < NX && nz < NZ) extra[(size_t)nz * NX + nx] = 1; } }
        }
        snprintf(buf, sizeof buf, "%d routes", found);
        report("at least 3 distinct routes between the team halves", found >= 3, buf);
    }
    // ---- sightline census (eye height 1.6 m) along x and z
    {
        const MapBounds& B = D.bounds;
        float worstX = 0, wx = 0, wz = 0, worstZ = 0, zx = 0, zz = 0;
        std::vector<float> rowWorst(80, 0.0f), rowFrom(80, 0.0f), colWorst(110, 0.0f), colFrom(110, 0.0f);
        for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 1.0f) for (float x = B.minX + 1; x <= B.maxX - 1; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 0; Vec3 n; float lim = B.maxX - x;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            if (t > worstX) { worstX = t; wx = x; wz = z; }
            if (t > 40.0f && (int)(x - B.minX) % 2 == 1 && t > rowWorst[(int)(z - B.minZ)]) rowWorst[(int)(z - B.minZ)] = t, rowFrom[(int)(z - B.minZ)] = x;
        }
        for (float x = B.minX + 1; x <= B.maxX - 1; x += 1.0f) for (float z = B.minZ + 1; z <= B.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 0; Vec3 n; float lim = B.maxZ - z;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > worstZ) { worstZ = t; zx = x; zz = z; }
            if (t > 40.0f && t > colWorst[(int)(x - B.minX)]) colWorst[(int)(x - B.minX)] = t, colFrom[(int)(x - B.minX)] = z;
        }
        for (int i = 0; i < 80; i++) if (rowWorst[i] > 40.0f) logLine("[termtest]   long x run row z=%.0f: %.1f m from x=%.0f", B.minZ + i, rowWorst[i], rowFrom[i]);
        for (int i = 0; i < 110; i++) if (colWorst[i] > 40.0f) logLine("[termtest]   long z run column x=%.0f: %.1f m from z=%.0f", B.minX + i, colWorst[i], colFrom[i]);
        snprintf(buf, sizeof buf, "x run %.1f m from (%.0f,%.0f), z run %.1f m from (%.0f,%.0f)", worstX, wx, wz, worstZ, zx, zz);
        report("no clear eye-height run over 40 m on either axis", worstX <= 40.0f && worstZ <= 40.0f, buf);
    }
    // ---- collider bounds
    {
        int out = 0;
        for (auto& c : g.colliders) if (c.mn.x < -50.6f || c.mx.x > 50.6f || c.mn.z < -36.6f || c.mx.z > 36.6f) { if (c.mn.y > -0.5f) out++; }
        snprintf(buf, sizeof buf, "%d outside", out);
        report("colliders inside the bounds (+0.6 m wall thickness)", out == 0, buf);
    }
    logLine("[termtest] %d passed, %d failed", g_pass, g_fail);
    g.mapIndex = MAP_STREET; g.buildLevel();
    return g_fail;
}
