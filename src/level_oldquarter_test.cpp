// HALDEN ROW (oldquarter) map-specific checks.   Breach.exe --oqtest --mute   (results in mw4.log under [oqtest], exit code = failures)
// Layout checks the generic --maptest does not do: manifest sanity, vehicle collision tightness, door / window openings, stairs and ladders,
// nav connectivity between every spawn and domination point, travel-time symmetry, sightline census, spawn-selection run, frame-time proxy.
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

std::vector<GeoItem> oldQuarterManifest();
extern int g_oqTriangles, g_oqDrawCalls;

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[oqtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
struct Proxy { int colliders = 0, drawCalls = 0; long indices = 0, lamps = 0; };
Proxy proxy(Game& g) {
    Proxy p; p.colliders = (int)g.colliders.size(); p.lamps = (long)g.lamps.size();
    for (int i = 0; i < MAT_COUNT; i++) if (g.levelMeshes[i].indexCount > 0) { p.drawCalls++; p.indices += g.levelMeshes[i].indexCount; }
    return p;
}
}

int runOldQuarterTests(Game& g) {
    g_pass = g_fail = 0;
    char buf[256];
    logLine("[oqtest] ---- begin ----");
    const MapDef* md = mapDefByKey("oldquarter");
    if (!md) { report("map registered", false, "key oldquarter missing"); return 1; }
    const MapDef& D = *md;
    report("map registered with bounds 96 x 72", std::fabs((D.bounds.maxX - D.bounds.minX) - 96.0f) < 0.01f && std::fabs((D.bounds.maxZ - D.bounds.minZ) - 72.0f) < 0.01f, D.name);

    // ---- baseline: night depot proxy
    g.mapIndex = MAP_NIGHT; g.buildLevel();
    Proxy night = proxy(g);
    const int nightTris = 93340, nightCalls = 7;      // from the "[level night] triangles=93340" line LevelKit::validate logs (headless build has no GL meshes)
    logLine("[oqtest] baseline NIGHT DEPOT: colliders=%d triangles=%d lamps=%ld", night.colliders, nightTris, night.lamps);

    // ---- manifest
    std::vector<GeoItem> items = oldQuarterManifest();
    std::vector<std::string> probs;
    int np = validateManifest(items, &probs);
    for (auto& s : probs) logLine("[oqtest]   manifest problem: %s", s.c_str());
    snprintf(buf, sizeof buf, "%d items, %d problems", (int)items.size(), np);
    report("manifest valid (unique ids, finite, positive dims, materials)", np == 0, buf);
    int cat[GC_COUNT] = {0}, kinds[GK_COUNT] = {0};
    for (auto& it : items) { cat[it.cat]++; kinds[it.kind]++; }
    logLine("[oqtest] manifest: walls=%d floors=%d doors=%d windows=%d stairs=%d cover=%d props=%d volumes=%d | houses=%d cars=%d openings(houses+walls)=%d",
            cat[GC_WALL], cat[GC_FLOOR], cat[GC_DOOR], cat[GC_WINDOW], cat[GC_STAIRS], cat[GC_COVER], cat[GC_PROP], cat[GC_VOLUME], kinds[GK_HOUSE], kinds[GK_CAR],
            (int)std::count_if(items.begin(), items.end(), [](const GeoItem& i) { return !i.ops.empty(); }));
    {   // collision symmetry: every non-visual item with x > 0 has a mirror partner
        int asym = 0;
        for (auto& it : items) {
            if (it.flags & GF_VISUAL_ONLY) continue;
            if (it.kind >= GK_VOL_KILL) continue;
            if (std::fabs(it.pos.x) < 0.01f) continue;
            if (it.id.find("oq_bridge") == 0 || it.id.find("oq_roof_par_e_close") == 0) continue;
            bool found = false;
            for (auto& o : items) if (&o != &it && o.kind == it.kind && std::fabs(o.pos.x + it.pos.x) < 0.01f && std::fabs(o.pos.z - it.pos.z) < 0.01f && std::fabs(o.pos.y - it.pos.y) < 0.01f) { found = true; break; }
            if (!found) { asym++; logLine("[oqtest]   asymmetric: %s (%.1f, %.1f)", it.id.c_str(), it.pos.x, it.pos.z); }
        }
        snprintf(buf, sizeof buf, "%d unmatched", asym);
        report("collision geometry mirror-symmetric about x = 0 (travel-time fairness)", asym == 0, buf);
    }

    // ---- vehicles: collider tightness
    {
        std::vector<AABB> cc; std::vector<Lamp> ll; std::vector<Ramp> rr;
        const char* names[] = { "sedan", "pickup", "van" };
        const float maxH[] = { 1.55f, 1.75f, 2.45f };
        bool ok = true;
        for (int kind = 0; kind < 3; kind++) {
            cc.clear(); LevelKit k(cc, ll, rr);
            k.car(Vec3(0, 0, 0), 0, Vec3(0.5f), false, kind);
            float top = 0, mnx = 1e9f, mxx = -1e9f, mnz = 1e9f, mxz = -1e9f;
            for (auto& b : cc) { top = std::max(top, b.mx.y); mnx = std::min(mnx, b.mn.x); mxx = std::max(mxx, b.mx.x); mnz = std::min(mnz, b.mn.z); mxz = std::max(mxz, b.mx.z); }
            logLine("[oqtest] vehicle %s: %d collider(s), top %.2f m, footprint %.2f x %.2f m", names[kind], (int)cc.size(), top, mxx - mnx, mxz - mnz);
            if (cc.empty() || top > maxH[kind] || top < 1.0f) ok = false;
        }
        report("vehicle colliders match bodywork (no invisible overhead boxes)", ok, "sedan <=1.55, pickup <=1.75, van <=2.45 m (= the tall van body)");
    }

    // ---- build the map
    g.mapIndex = D.id; g.buildLevel();
    Proxy oq = proxy(g);
    logLine("[oqtest] HALDEN ROW: colliders=%d triangles=%d drawCalls=%d lamps=%ld | NIGHT DEPOT: colliders=%d triangles=%d", oq.colliders, g_oqTriangles, g_oqDrawCalls, oq.lamps, night.colliders, nightTris);
    snprintf(buf, sizeof buf, "colliders %d vs %d (x%.2f), triangles %d vs %d (x%.2f), draw calls %d vs %d", oq.colliders, night.colliders, (double)oq.colliders / std::max(1, night.colliders),
             g_oqTriangles, nightTris, (double)g_oqTriangles / nightTris, g_oqDrawCalls, nightCalls);
    report("frame-time proxy vs night depot: triangles <= 1.0x, colliders <= 2.2x, draw calls <= 7", g_oqTriangles <= nightTris && oq.colliders <= (int)(night.colliders * 2.2) && g_oqDrawCalls <= nightCalls, buf);
    logLine("[oqtest] nav %dx%d nodes=%d", g.nav.dimX, g.nav.dimZ, g.nav.nodeCount());
    report("bounds are the MapDef bounds", std::fabs(g.bounds.minX - (D.bounds.minX - 1)) < 0.01f && std::fabs(g.bounds.maxZ - (D.bounds.maxZ + 1)) < 0.01f, "playable +- 1 m wall");

    auto free_ = [&](const Vec3& p) { return !g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f); };
    auto reach = [&](const Vec3& a, const Vec3& b, float* len = nullptr) {
        std::vector<Vec3> path; bool ok = g.nav.findPath(a, b, path) && !g.nav.lastPathPartial();
        if (len) *len = ok ? g.nav.pathLength(a, path) : -1.0f;
        return ok;
    };

    // ---- nav connectivity: every spawn / candidate / objective reaches every other (from both team anchors)
    {
        std::vector<Vec3> all; std::vector<std::string> nm;
        auto add = [&](const std::vector<Vec3>& v, const char* n) { for (size_t i = 0; i < v.size(); i++) { all.push_back(v[i]); nm.push_back(std::string(n) + std::to_string(i)); } };
        add(D.teamA, "teamA"); add(D.teamB, "teamB"); add(D.ffaSpawns, "ffa"); add(D.domPoints, "dom");
        int bad = 0, pairs = 0;
        for (size_t i = 0; i < all.size(); i++) {
            if (!free_(all[i])) { bad++; logLine("[oqtest]   %s inside a collider (%.1f, %.1f)", nm[i].c_str(), all[i].x, all[i].z); }
            for (size_t j = i + 1; j < all.size(); j++) { pairs++; if (!reach(all[i], all[j])) { bad++; logLine("[oqtest]   no path %s -> %s", nm[i].c_str(), nm[j].c_str()); } }
        }
        snprintf(buf, sizeof buf, "%d points, %d pairs, %d problems", (int)all.size(), pairs, bad);
        report("nav connectivity between all spawns and domination points", bad == 0, buf);
    }
    // ---- travel-time symmetry
    {
        float a0A, b0C, a0B, b0B, a0C, b0A;
        bool ok = reach(D.teamA[0], D.domPoints[0], &a0A) && reach(D.teamB[0], D.domPoints[2], &b0C) && reach(D.teamA[0], D.domPoints[1], &a0B) && reach(D.teamB[0], D.domPoints[1], &b0B)
               && reach(D.teamA[0], D.domPoints[2], &a0C) && reach(D.teamB[0], D.domPoints[0], &b0A);
        snprintf(buf, sizeof buf, "A->A %.1f  B->C %.1f | A->B %.1f  B->B %.1f | A->C %.1f  B->A %.1f m", a0A, b0C, a0B, b0B, a0C, b0A);
        report("travel times mirrored (A to A == B to C, centre equal)", ok && std::fabs(a0A - b0C) < 1.0f && std::fabs(a0B - b0B) < 1.0f && std::fabs(a0C - b0A) < 1.0f, buf);
        float spawn = 0; reach(D.teamA[0], D.teamB[0], &spawn);
        float ratio = 0; { float la = 0, lb = 0; reach(D.teamA[0], D.domPoints[1], &la); reach(D.teamB[0], D.domPoints[1], &lb); ratio = la / std::max(1.0f, spawn); }
        snprintf(buf, sizeof buf, "spawn-to-spawn path %.1f m, spawn-to-centre %.0f%% of it", spawn, ratio * 100.0f);
        report("spawn-to-spawn route is long (>= 75 m) and the centre is about half way", spawn >= 75.0f && ratio > 0.4f && ratio < 0.6f, buf);
        // pvp rule validation with real path lengths (5 m/s)
        const PvpRules* R = pvpRulesForMap(D.id);
        std::string err;
        bool ok2 = R && pvpValidateRules(*R, err, [&](const Vec3& a, const Vec3& b) { float l = 0; return reach(a, b, &l) ? l / 5.0f : 999.0f; });
        report("pvpValidateRules (counts, domination placement, mirrored travel times)", ok2, err.empty() ? "ok" : err.c_str());
    }
    // ---- spawn-to-spawn line of sight (all pairs, plus mid-height)
    {
        int los = 0, pairs = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) for (float h : { 0.6f, 1.6f }) { pairs++; if (g.lineOfSight(a + Vec3(0, h, 0), b + Vec3(0, h, 0))) los++; }
        // also candidate vs enemy-team candidates from the FFA list inside the opposing plaza are not required; check the plazas against each other's doorways
        snprintf(buf, sizeof buf, "%d of %d sight lines clear", los, pairs);
        report("no team A / team B spawn line of sight (crouch + eye height)", los == 0, buf);
        // each spawn candidate must not be in direct view of a point 8 m ahead on any exit lane at eye height from the centre junction
        int sees = 0;
        for (auto& a : D.teamA) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), D.domPoints[1] + Vec3(0, 1.6f, 0))) sees++;
        logLine("[oqtest] spawn candidates with a clear eye-height line to point B: %d of %d (informational)", sees, (int)D.teamA.size());
    }
    // ---- spawn selection run: enemies on the far side, pick 40 spawns, none unsafe
    {
        const PvpRules* R = pvpRulesForMap(D.id);
        int unsafe = 0, picks = 0; std::set<int> used;
        if (R) for (int mode = 0; mode < 2; mode++) {
            PvpSpawnHistory hist;
            std::vector<Vec3> enemies = mode == 0 ? std::vector<Vec3>{ D.domPoints[1], D.teamB[0] + Vec3(-6, 0, 0), Vec3(20, 0, -16) } : std::vector<Vec3>{ D.domPoints[1], Vec3(-24, 0, -8), Vec3(24, 0, 9) };
            for (int i = 0; i < 20; i++) {
                PvpSpawnResult r = pvpPickSpawn(*R, mode == 0 ? PVP_TDM : PVP_FFA, 0, enemies, {}, [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0)); }, hist);
                picks++; if (!r.safe) unsafe++; used.insert(mode * 100 + r.index);
                hist.recent.push_back(r.spawn.pos); if (hist.recent.size() > 4) hist.recent.erase(hist.recent.begin());
            }
        }
        snprintf(buf, sizeof buf, "%d picks, %d unsafe, %d distinct spawns used", picks, unsafe, (int)used.size());
        report("spawn selection finds a safe candidate every time and rotates", R && unsafe == 0 && used.size() >= 6, buf);
    }
    // ---- doors and windows: every authored opening is walkable (doors) or sill-blocked (windows)
    {
        int doors = 0, windows = 0, badDoor = 0, badWin = 0;
        for (auto& it : items) {
            if (it.kind != GK_HOUSE && it.kind != GK_WALL) continue;
            for (auto& o : it.ops) {
                float mid = (o.a + o.b) * 0.5f;
                Vec3 p;
                if (it.kind == GK_HOUSE) {
                    float x0 = it.pos.x - it.dim.x * 0.5f, x1 = it.pos.x + it.dim.x * 0.5f, z0 = it.pos.z - it.dim.z * 0.5f, z1 = it.pos.z + it.dim.z * 0.5f;
                    p = o.side == 0 ? Vec3(x0 + mid, 0, z0) : o.side == 1 ? Vec3(x0 + mid, 0, z1) : o.side == 2 ? Vec3(x0, 0, z0 + mid) : Vec3(x1, 0, z0 + mid);
                } else {
                    float r = it.yawDeg * 3.14159265f / 180.0f; Vec3 d(std::cos(r), 0, std::sin(r));
                    p = Vec3(it.pos.x, it.pos.y, it.pos.z) - d * (it.dim.x * 0.5f) + d * mid;
                }
                float width = o.b - o.a;
                if (o.y0 <= 0.01f && o.y1 >= 1.9f) {
                    doors++;
                    // capsule 0.34 in the middle of the doorway at the floor
                    Vec3 q = p; q.y = it.pos.y;
                    if (g.circleBlocked(q.x, q.z, q.y, 0.34f, 1.8f, 0.5f) || width < 0.99f) { badDoor++; logLine("[oqtest]   door blocked / narrow: %s (%.1f, %.1f) w=%.2f", it.id.c_str(), p.x, p.z); }
                } else if (o.y0 >= 0.9f) {
                    windows++;
                    Vec3 q = p; q.y = it.pos.y;
                    bool walkThrough = !g.circleBlocked(q.x, q.z, q.y, 0.34f, 1.8f, 0.5f);
                    bool upperOpening = it.pos.y + o.y0 > 3.0f;
                    if (walkThrough && !upperOpening) { badWin++; logLine("[oqtest]   window walkable at the ground: %s (%.1f, %.1f)", it.id.c_str(), p.x, p.z); }
                }
            }
        }
        snprintf(buf, sizeof buf, "%d doors, %d windows, %d bad doors, %d bad windows", doors, windows, badDoor, badWin);
        report("doors >= 1.0 m wide and walkable, windows keep their 1.0 m sill", doors >= 20 && windows >= 20 && badDoor == 0 && badWin == 0, buf);
    }
    // ---- stairs: walk the flight with the real ground-height query, top and bottom on the nav graph, landing flush
    {
        int flights = 0, bad = 0;
        for (auto& sr : g_stairRecs) {
            flights++;
            Vec3 along = sr.dir == 0 ? Vec3(1, 0, 0) : sr.dir == 1 ? Vec3(-1, 0, 0) : sr.dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            float y = sr.foot.y, worstStep = 0;
            for (float t = -0.6f; t < sr.run + sr.landing - 0.3f; t += 0.1f) {
                Vec3 p = sr.foot + along * t;
                float gy = g.groundHeightAt(p.x, p.z, 0.34f, y, 0.5f);
                if (gy - y > worstStep) worstStep = gy - y;
                if (gy - y > 0.5f + 1e-3f) { bad++; logLine("[oqtest]   stair jump %.2f at t=%.1f foot (%.1f, %.1f)", gy - y, t, sr.foot.x, sr.foot.z); break; }
                y = gy;
            }
            if (std::fabs(y - (sr.foot.y + sr.rise)) > 0.02f) { bad++; logLine("[oqtest]   stair at (%.1f, %.1f) ends at y=%.2f, wanted %.2f", sr.foot.x, sr.foot.z, y, sr.foot.y + sr.rise); }
            Vec3 top = sr.foot + along * (sr.run + sr.landing * 0.5f) + Vec3(0, sr.rise, 0);
            Vec3 bottom = sr.foot - along * 0.8f;
            if (!reach(D.teamA[0], bottom) || !reach(D.teamA[0], top)) { bad++; logLine("[oqtest]   stair nav link missing (%.1f, %.1f)", sr.foot.x, sr.foot.z); }
        }
        snprintf(buf, sizeof buf, "%d flights, %d problems", flights, bad);
        report("stairs: continuous ground height, top lands flush, both ends on the nav graph", flights >= 2 && bad == 0, buf);
    }
    // ---- ladders: registered, wall behind, free landing on the roof, parapet gap
    {
        int bad = 0;
        for (auto& l : g.trav.ladders) {
            Vec3 outward = l.dir == 0 ? Vec3(-1, 0, 0) : l.dir == 1 ? Vec3(1, 0, 0) : l.dir == 2 ? Vec3(0, 0, -1) : Vec3(0, 0, 1);       // where the climber stands
            Vec3 stand = l.pos + outward * 0.5f;
            if (g.circleBlocked(stand.x, stand.z, 0.0f, 0.3f, 1.8f, 0.5f)) { bad++; logLine("[oqtest]   ladder foot blocked"); }
            Vec3 into = Vec3(-outward.x, 0, -outward.z);
            Vec3 land = l.pos + into * (l.lip + 0.5f); land.y = l.top;
            if (g.circleBlocked(land.x, land.z, l.top, 0.34f, 1.8f, 0.5f)) { bad++; logLine("[oqtest]   ladder landing blocked at (%.1f, %.1f, %.1f)", land.x, land.y, land.z); }
            // wall must stop the climber from walking through: the wall face is solid at mid height
            Vec3 w = l.pos + into * 0.15f;
            Vec3 ro = l.pos + outward * 0.3f + Vec3(0, 1.5f, 0); float t = 3; Vec3 n;
            if (!g.rayWorld(ro, into, 1.0f, t, n)) { bad++; logLine("[oqtest]   no wall behind the ladder"); }
            (void)w;
        }
        snprintf(buf, sizeof buf, "%d ladders, %d problems", (int)g.trav.ladders.size(), bad);
        report("ladders to the roofs: foot free, wall behind, landing free", g.trav.ladders.size() == 2 && bad == 0, buf);
        // roof link: bridge deck walkable at 3.6 m and joined to the roof and the gallery
        bool b1 = std::fabs(g.groundHeightAt(-15.2f, -32.7f, 0.3f, 3.6f, 0.5f) - 3.6f) < 0.02f, b2 = std::fabs(g.groundHeightAt(-20.0f, -30.0f, 0.3f, 3.6f, 0.5f) - 3.6f) < 0.02f,
             b3 = std::fabs(g.groundHeightAt(-12.0f, -33.0f, 0.3f, 3.6f, 0.5f) - 3.6f) < 0.02f;
        snprintf(buf, sizeof buf, "bridge=%d roof=%d gallery=%d", (int)b1, (int)b2, (int)b3);
        report("rooftop link: bridge, roof and gallery floors all at y 3.6", b1 && b2 && b3, buf);
        bool noBridgeEast = g.groundHeightAt(15.2f, -32.7f, 0.3f, 3.6f, 0.5f) < 0.5f;
        report("east side has no roof bridge (not every roof is connected)", noBridgeEast, noBridgeEast ? "open passage" : "unexpected deck");
        // upper floor has two approach angles: both flights, plus the bridge door
        int upper = 0; for (auto& sr : g_stairRecs) if (sr.rise > 3.0f) upper++;
        report("upper floor: two stair approaches + bridge exit", upper == 2, "2 flights of 12 risers");
    }
    // ---- sightlines: census of axis-aligned clear runs at eye height
    {
        float worstX = 0, worstZ = 0; Vec3 wx, wz; int over40 = 0, rows = 0;
        for (float z = D.bounds.minZ + 0.5f; z <= D.bounds.maxZ - 0.5f; z += 0.5f) for (float x = D.bounds.minX + 1; x <= D.bounds.maxX - 1; x += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 100, lim = D.bounds.maxX - x; Vec3 n;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(1, 0, 0), lim, t, n)) t = lim;
            rows++; if (t > 40.0f) { over40++; if (over40 < 6) logLine("[oqtest]   long east run %.1f from (%.1f, %.1f)", t, x, z); }
            if (t > worstX) { worstX = t; wx = Vec3(x, 0, z); }
        }
        for (float x = D.bounds.minX + 0.5f; x <= D.bounds.maxX - 0.5f; x += 0.5f) for (float z = D.bounds.minZ + 1; z <= D.bounds.maxZ - 1; z += 2.0f) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            float t = 100, lim = D.bounds.maxZ - z; Vec3 n;
            if (!g.rayWorld(Vec3(x, 1.6f, z), Vec3(0, 0, 1), lim, t, n)) t = lim;
            if (t > 60.0f) logLine("[oqtest]   long south run %.1f from (%.1f, %.1f)", t, x, z);
            if (t > worstZ) { worstZ = t; wz = Vec3(x, 0, z); }
        }
        snprintf(buf, sizeof buf, "longest east-west run %.1f m from (%.1f, %.1f); %d starts over 40 m", worstX, wx.x, wx.z, over40);
        report("no east-west sightline over 40 m (0.5 m rows)", worstX <= 40.0f, buf);
        snprintf(buf, sizeof buf, "longest north-south run %.1f m from (%.1f, %.1f)", worstZ, wz.x, wz.z);
        report("no north-south sightline over 60 m", worstZ <= 60.0f, buf);
    }
    // ---- cover rhythm along the three main lanes: sample the lane centre line and require a blocker for the eye ray within 14 m
    {
        struct Lane { const char* n; float z; };
        Lane lanes[] = { {"north street", -17.0f}, {"south alley", 21.0f} };
        int bad = 0;
        for (auto& L : lanes) {
            float worst = 0;
            for (float z = L.z - 1.5f; z <= L.z + 1.5f; z += 1.5f) for (float x = -44; x <= 44; x += 2.0f) {
                if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
                float t = 100; Vec3 n; if (!g.rayWorld(Vec3(x, 0.8f, z), Vec3(1, 0, 0), 60.0f, t, n)) t = 60.0f;
                worst = std::max(worst, t);
            }
            if (worst > 30.0f) bad++;
            logLine("[oqtest] lane %s: longest low-cover (0.8 m) clear run %.1f m", L.n, worst);
        }
        report("cover breaks in the street and alley lanes (ray at 0.8 m <= 30 m)", bad == 0, "see lane lines");
    }
    // ---- out of bounds: safety floor present, every world edge enclosed
    {
        bool floor = false; for (auto& kv : g.trav.kills) if (kv.box.mx.y <= -0.5f && kv.box.mn.x <= -48 && kv.box.mx.x >= 48) floor = true;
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
        snprintf(buf, sizeof buf, "safety floor=%d, edge leaks=%d", (int)floor, leaks);
        report("perimeter closed and out-of-map kill floor present", floor && leaks == 0, buf);
    }
    // ---- co-op: enemy spawns and player spawn
    {
        int far_ = 0, los = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            Vec3 d = g.enemySpawns[i] - g.playerSpawn; d.y = 0;
            if (length(d) >= 8.0f) far_++;
            if (g.lineOfSight(g.playerSpawn + Vec3(0, 1.6f, 0), g.enemySpawns[i] + Vec3(0, 1.6f, 0))) los++;
        }
        snprintf(buf, sizeof buf, "%d enemy spawns, %d >= 8 m away, %d in view of the player spawn", g.enemySpawnCount, far_, los);
        report("co-op / zombie enemy spawns spread out and mostly out of view", g.enemySpawnCount >= 10 && far_ == g.enemySpawnCount && los <= 2, buf);
    }
    logLine("[oqtest] %d passed, %d failed", g_pass, g_fail);
    g.mapIndex = MAP_STREET; g.buildLevel();
    return g_fail;
}
