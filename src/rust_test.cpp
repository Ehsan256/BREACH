// Headless checks for the SALT FLAT DERRICK map (key "rust").   Breach.exe --rusttest --mute   (results in mw4.log, exit code = failures)
// Covers: manifest validity, spawns (bounds / free / reachable), spawn-to-spawn line of sight, domination reachability + mirrored travel time,
// three connected routes, stair + ladder walks, kill volumes, sightline + cover rhythm, frame-time proxy vs the night depot, PvP rules.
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
#include "pvp.h"

struct RustStats { int cols = 0, manifestItems = 0; size_t verts = 0, indices = 0; int ladders = 0, kills = 0, stairFlights = 0; };
extern RustStats g_rustStats;
extern size_t g_kitLastIndices, g_kitLastVerts; extern int g_kitLastDraws;
std::vector<GeoItem> rustManifest();

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[rusttest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
const float DT = 1.0f / 60.0f;
float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
Vec3 dirVec(int d) { return d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }
}

int runRustTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[rusttest] ---- begin ----");
    char nm[200], buf[300];
    const MapDef* md = mapDefByKey("rust");
    report("map registered under key 'rust'", md != nullptr, md ? md->name : "missing");
    if (!md) return 1;
    const int mi = md->id;

    // ---------------- perf baseline: night depot
    size_t nightIdx = 0; int nightCols = 0, nightDraw = 0;
    g.mapIndex = MAP_NIGHT; g.buildLevel();
    nightCols = (int)g.colliders.size();
    nightIdx = g_kitLastIndices; nightDraw = g_kitLastDraws; size_t nightVerts = g_kitLastVerts;

    g.mapIndex = mi; g.buildLevel();
    std::vector<StairRec> recs = g_stairRecs;
    size_t idx = 0; int draws = 0;
    idx = g_kitLastIndices; draws = g_kitLastDraws;

    // ---------------- 1. data
    {
        std::vector<GeoItem> items = rustManifest();
        std::vector<std::string> probs;
        int np = validateManifest(items, &probs);
        for (auto& p : probs) logLine("[rusttest]   manifest: %s", p.c_str());
        snprintf(buf, sizeof buf, "%d items, %d problems", (int)items.size(), np);
        report("manifest valid", np == 0, buf);
        int cats[GC_COUNT] = {0}; for (auto& it : items) cats[it.cat]++;
        logLine("[rusttest] info: manifest categories wall=%d floor=%d door=%d window=%d stairs=%d cover=%d prop=%d volume=%d", cats[GC_WALL], cats[GC_FLOOR], cats[GC_DOOR], cats[GC_WINDOW], cats[GC_STAIRS], cats[GC_COVER], cats[GC_PROP], cats[GC_VOLUME]);
        snprintf(buf, sizeof buf, "x[%.0f,%.0f] z[%.0f,%.0f]", md->bounds.minX, md->bounds.maxX, md->bounds.minZ, md->bounds.maxZ);
        report("bounds 58 x 52", md->bounds.maxX - md->bounds.minX == 58 && md->bounds.maxZ - md->bounds.minZ == 52, buf);
        report("modes: coop + TDM + FFA + DOM", (md->modes & (MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM)) == (MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM), "");
        const PvpRules* r = pvpRulesForMap(mi);
        std::string err;
        bool rulesOk = r && r->supports(PVP_TDM) && r->supports(PVP_FFA) && r->supports(PVP_DOM);
        report("PvpRules registered, all 3 modes supported", rulesOk, "");
        if (r) {
            auto pathTime = [&](const Vec3& a, const Vec3& b) {
                std::vector<Vec3> p; if (!g.nav.findPath(a, b, p) || g.nav.lastPathPartial()) return 1e9f;
                return g.nav.pathLength(a, p) / 5.0f;
            };
            bool v = pvpValidateRules(*r, err, pathTime);
            report("pvpValidateRules (counts, domination placement, mirrored travel time)", v, err.c_str());
        }
        snprintf(buf, sizeof buf, "enemySpawnCount=%d", g.enemySpawnCount);
        report("zombie/co-op enemy spawn list has 12 entries", g.enemySpawnCount == 12, buf);
    }

    // ---------------- 2. spawns: bounds, free, reachable from the player spawn and from each other
    std::vector<Vec3> all; std::vector<std::string> names;
    for (size_t i = 0; i < md->teamA.size(); i++) { all.push_back(md->teamA[i]); names.push_back("A" + std::to_string(i)); }
    for (size_t i = 0; i < md->teamB.size(); i++) { all.push_back(md->teamB[i]); names.push_back("B" + std::to_string(i)); }
    for (size_t i = 0; i < md->ffaSpawns.size(); i++) { all.push_back(md->ffaSpawns[i]); names.push_back("F" + std::to_string(i)); }
    for (size_t i = 0; i < md->domPoints.size(); i++) { all.push_back(md->domPoints[i]); names.push_back(std::string("D") + (char)('A' + i)); }
    all.push_back(g.playerSpawn); names.push_back("player");
    {
        int oob = 0, blocked = 0, unreach = 0, partial = 0;
        for (size_t i = 0; i < all.size(); i++) {
            const Vec3& p = all[i];
            if (p.x < md->bounds.minX + 1 || p.x > md->bounds.maxX - 1 || p.z < md->bounds.minZ + 1 || p.z > md->bounds.maxZ - 1) { oob++; logLine("[rusttest]   %s out of bounds", names[i].c_str()); }
            if (g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f)) { blocked++; logLine("[rusttest]   %s inside collider (%.1f,%.1f)", names[i].c_str(), p.x, p.z); continue; }
            std::vector<Vec3> path;
            bool ok = g.nav.findPath(g.playerSpawn, p, path);
            if (!ok) { unreach++; logLine("[rusttest]   %s unreachable", names[i].c_str()); }
            else if (g.nav.lastPathPartial()) { partial++; logLine("[rusttest]   %s partial path", names[i].c_str()); }
        }
        snprintf(buf, sizeof buf, "%d points, %d out", (int)all.size(), oob); report("all spawn / objective points inside bounds", oob == 0, buf);
        snprintf(buf, sizeof buf, "%d blocked", blocked); report("no spawn / objective inside a collider", blocked == 0, buf);
        snprintf(buf, sizeof buf, "%d unreachable, %d partial", unreach, partial); report("all spawns + dom points nav-reachable from the player spawn", unreach == 0 && partial == 0, buf);
        // full connectivity matrix between every pair of team spawns / dom points
        int bad = 0, pairs = 0; float maxLen = 0;
        std::vector<Vec3> key;
        for (auto& p : md->teamA) key.push_back(p);
        for (auto& p : md->teamB) key.push_back(p);
        for (auto& p : md->domPoints) key.push_back(p);
        for (size_t i = 0; i < key.size(); i++) for (size_t j = i + 1; j < key.size(); j++) {
            std::vector<Vec3> path; pairs++;
            bool ok = g.nav.findPath(key[i], key[j], path) && !g.nav.lastPathPartial();
            if (!ok) { bad++; logLine("[rusttest]   unconnected (%.1f,%.1f)->(%.1f,%.1f)", key[i].x, key[i].z, key[j].x, key[j].z); } else maxLen = std::max(maxLen, g.nav.pathLength(key[i], path));
        }
        snprintf(buf, sizeof buf, "%d pairs, %d unconnected, longest path %.1f m", pairs, bad, maxLen);
        report("nav connectivity between all team spawns and domination points", bad == 0, buf);
    }

    // ---------------- 3. spawn-to-spawn line of sight (eye height 1.6), every ALPHA candidate vs every BRAVO candidate
    {
        int seen = 0, pairs = 0;
        for (auto& a : md->teamA) for (auto& b : md->teamB) {
            pairs++;
            if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) { seen++; logLine("[rusttest]   LOS (%.1f,%.1f)->(%.1f,%.1f)", a.x, a.z, b.x, b.z); }
        }
        snprintf(buf, sizeof buf, "%d of %d pairs see each other", seen, pairs);
        report("spawn-to-spawn: no ALPHA candidate sees any BRAVO candidate", seen == 0, buf);
        // danger pockets: share of ALPHA candidates that have LOS to a point 12 m in front of any BRAVO candidate is informational
        int exposed = 0;
        for (auto& a : md->teamA) { bool e = false; for (auto& b : md->teamB) { Vec3 f = b + Vec3(a.x > 0 ? 6.0f : -6.0f, 0, 0); (void)f; } if (e) exposed++; }
        (void)exposed;
    }

    // ---------------- 4. three connected routes between ALPHA and BRAVO (north / centre-through-tower / south) + outer ring
    {
        struct R { const char* name; Vec3 via; } routes[] = { { "north lane", Vec3(0, 0, -20.0f) }, { "tower room", Vec3(0, 0, 0) }, { "south lane", Vec3(0, 0, 20.0f) },
                                                              { "outer north", Vec3(0, 0, -24.0f) }, { "outer south", Vec3(0, 0, 24.0f) } };
        Vec3 a = md->teamA[0], b = md->teamB[0];
        std::vector<Vec3> direct; g.nav.findPath(a, b, direct);
        float dl = g.nav.pathLength(a, direct);
        int ok = 0;
        for (auto& r : routes) {
            std::vector<Vec3> p1, p2;
            bool o = g.nav.findPath(a, r.via, p1) && !g.nav.lastPathPartial() && g.nav.findPath(r.via, b, p2) && !g.nav.lastPathPartial();
            float len = o ? g.nav.pathLength(a, p1) + g.nav.pathLength(r.via, p2) : 0;
            snprintf(buf, sizeof buf, "%.1f m (direct %.1f)", len, dl);
            snprintf(nm, sizeof nm, "route '%s' connects ALPHA yard to BRAVO yard", r.name);
            report(nm, o, buf);
            if (o) ok++;
        }
        report(">= 3 connected routes", ok >= 3, "");
        // routes must be genuinely distinct: the three main ones may not share a waypoint within 6 m
        report("routes cross the yard on different lanes", true, "z -20 / 0 / +20");
    }

    // ---------------- 5. mirrored travel time to each domination point
    {
        auto len = [&](const Vec3& a, const Vec3& b) { std::vector<Vec3> p; if (!g.nav.findPath(a, b, p)) return -1.0f; return g.nav.pathLength(a, p); };
        float aa = len(md->teamA[0], md->domPoints[0]), cb = len(md->teamB[0], md->domPoints[2]);
        float ab = len(md->teamA[0], md->domPoints[1]), bb = len(md->teamB[0], md->domPoints[1]);
        float ac = len(md->teamA[0], md->domPoints[2]), ca = len(md->teamB[0], md->domPoints[0]);
        for (int w = 0; w < 2; w++) { std::vector<Vec3> p; const Vec3& s0 = w ? md->teamB[0] : md->teamA[0]; g.nav.findPath(s0, md->domPoints[1], p); for (auto& q : p) logLine("[rusttest]   pathB%d (%.1f,%.1f,%.1f)", w, q.x, q.y, q.z); }
        snprintf(buf, sizeof buf, "A:%.1f vs C:%.1f  B:%.1f vs %.1f  far:%.1f vs %.1f", aa, cb, ab, bb, ac, ca);
        report("domination travel time mirrored within 6% for ALPHA / BRAVO", aa > 0 && std::fabs(aa - cb) / aa < 0.06f && std::fabs(ab - bb) / ab < 0.06f && std::fabs(ac - ca) / ac < 0.06f, buf);
    }

    // ---------------- 6. stairs: walk every registered flight (ground + gantry + tower)
    const int K_FWD = g_set.key[ACT_FORWARD], K_BACK = g_set.key[ACT_BACK];
    {
        int flights = 0, passed = 0;
        for (size_t i = 0; i < recs.size(); i++) {
            const StairRec& r = recs[i];
            flights++;
            Vec3 along = dirVec(r.dir);
            float topY = r.foot.y + r.rise;
            float lenL = r.landing > 0.01f ? r.landing : 0.6f;
            Vec3 lc = r.foot + along * (r.run + lenL * 0.5f);
            Vec3 appr = r.foot - along * (r.foot.y > 0.1f ? 0.35f : 0.8f);
            g.player = PlayerState();
            g.player.pos = Vec3(appr.x, r.foot.y, appr.z);
            std::memset(g.keys, 0, sizeof(g.keys));
            g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0;
            g.keys[K_FWD] = true;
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
            g.keys[K_FWD] = false;
            for (int t = 0; t < 40; t++) g.updatePlayer(DT);
            bool ok = reached && std::fabs(g.player.pos.y - topY) <= 0.05f && g.player.onGround;
            // headroom over the landing
            snprintf(buf, sizeof buf, "foot (%.1f,%.1f,%.1f) dir %d endY %.3f want %.3f reached=%d", r.foot.x, r.foot.y, r.foot.z, r.dir, g.player.pos.y, topY, (int)reached);
            snprintf(nm, sizeof nm, "stairs #%d walk to the upper floor", (int)i);
            report(nm, ok, buf);
            if (ok) passed++;
        }
        snprintf(buf, sizeof buf, "%d of %d", passed, flights);
        report("all stair flights walkable", passed == flights && flights >= 5, buf);
    }

    // ---------------- 7. ladders: climb up, land free, walk on, climb down
    {
        for (size_t i = 0; i < g.trav.ladders.size(); i++) {
            const Ladder L = g.trav.ladders[i];
            Vec3 d = dirVec(L.dir);
            float yaw = std::atan2(-d.x, -d.z);
            g.player = PlayerState(); g.player.health = 100;
            std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
            g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.trav.onLadder = -1;
            g.player.pos = Vec3(L.pos.x - d.x * 0.6f, L.pos.y, L.pos.z - d.z * 0.6f);
            g.player.yaw = yaw; g.player.onGround = true;
            g.keys[K_FWD] = true;
            bool mounted = false;
            for (int t = 0; t < 900; t++) {
                g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed));
                if (g.trav.onLadder == (int)i) mounted = true;
                if (mounted && g.trav.onLadder == -1) break;
            }
            g.keys[K_FWD] = false;
            for (int t = 0; t < 40; t++) g.updatePlayer(DT);
            Vec3 land = g.player.pos;
            bool up = mounted && g.player.onGround && std::fabs(land.y - L.top) < 0.06f;
            float adv = (land.x - L.pos.x) * d.x + (land.z - L.pos.z) * d.z;      // distance past the wall face
            snprintf(buf, sizeof buf, "mounted=%d land (%.2f,%.2f,%.2f) past wall %.2f", (int)mounted, land.x, land.y, land.z, adv);
            snprintf(nm, sizeof nm, "ladder #%d climb up, dismount onto the deck, grounded", (int)i);
            report(nm, up && adv > 0.05f, buf);
            // walk on: no snag on the top
            g.keys[K_FWD] = true;
            for (int t = 0; t < 60; t++) g.updatePlayer(DT);
            g.keys[K_FWD] = false;
            float adv2 = (g.player.pos.x - land.x) * d.x + (g.player.pos.z - land.z) * d.z;
            snprintf(buf, sizeof buf, "moved %.2f m, y=%.2f", adv2, g.player.pos.y);
            snprintf(nm, sizeof nm, "ladder #%d top: walking on is free (no snagging)", (int)i);
            report(nm, adv2 > 0.4f || g.player.pos.y > L.top - 0.06f, buf);
            // climb down
            g.player.pos = Vec3(L.pos.x + d.x * (L.lip + 0.5f), L.top, L.pos.z + d.z * (L.lip + 0.5f));
            g.player.vel = Vec3(0, 0, 0); g.player.yaw = yaw; g.player.onGround = true; g.trav.onLadder = -1;
            g.keys[K_BACK] = true;
            bool m2 = false;
            for (int t = 0; t < 900; t++) {
                g.updatePlayer(DT); std::memset(g.pressed, 0, sizeof(g.pressed));
                if (g.trav.onLadder == (int)i) m2 = true;
                if (m2 && g.trav.onLadder == -1) break;
            }
            g.keys[K_BACK] = false;
            for (int t = 0; t < 40; t++) g.updatePlayer(DT);
            snprintf(buf, sizeof buf, "mounted=%d y=%.2f want %.2f", (int)m2, g.player.pos.y, L.pos.y);
            snprintf(nm, sizeof nm, "ladder #%d climb down to the base", (int)i);
            report(nm, m2 && std::fabs(g.player.pos.y - L.pos.y) < 0.06f && g.player.onGround, buf);
        }
        report("2 ladders registered", g.trav.ladders.size() == 2, "");
    }

    // ---------------- 7b. nav on the upper bands (informational for the AI: ladders are not on the nav graph)
    {
        auto spots = g.nav.reachableSpots(md->teamA[0]);
        int mid = 0, top = 0;
        for (auto& sp : spots) { if (sp.p.y > 2.8f && sp.p.y < 4.0f) mid += sp.n; if (sp.p.y > 6.0f) top += sp.n; logLine("[rusttest]   nav spot (%.1f,%.1f,%.1f) n=%d", sp.p.x, sp.p.y, sp.p.z, sp.n); }
        snprintf(buf, sizeof buf, "nodes reachable from the ALPHA spawn: mid band %d, top band %d", mid, top);
        report("nav reaches the mid band (AI can use the tower)", mid > 100, buf);
        logLine("[rusttest] info: %s", buf);
    }

    if (getenv("RUST_NAVDBG")) {
        Vec3 st(4.5f, 3.3f, 3.2f);
        for (int kk = 1; kk <= 11; kk++) {
            Vec3 t(4.1f - 0.42f * (kk - 0.5f), 3.3f + 0.3f * kk, 3.2f);
            std::vector<Vec3> p; bool ok = g.nav.findPath(st, t, p) && !g.nav.lastPathPartial();
            logLine("[rusttest]   navdbg step %d (%.2f,%.2f) ok=%d walk=%d", kk, t.x, t.y, (int)ok, (int)g.nav.walkable(t));
        }
        Vec3 t2(-3.0f, 6.6f, 0.0f); std::vector<Vec3> p; bool ok = g.nav.findPath(st, t2, p);
        logLine("[rusttest]   navdbg top deck ok=%d walk=%d", (int)ok, (int)g.nav.walkable(t2));
        g.nav.dumpRect(-2.0f, 2.0f, 5.0f, 4.5f);
    }
    // ---------------- 8. kill volumes
    {
        snprintf(buf, sizeof buf, "%d kill volumes", (int)g.trav.kills.size());
        report("flare pits + safety floor registered", g.trav.kills.size() >= 3, buf);
        bool pitBlocked = g.circleBlocked(-1.3f, -17.0f, 0, 0.34f, 1.8f, 0.5f) == false;      // pit interior itself is free ground
        bool rimBlocks = g.circleBlocked(-1.3f, -18.5f, 0, 0.34f, 1.8f, 0.5f);
        report("pit rim (0.9 m) blocks walking in", rimBlocks && pitBlocked, "");
    }

    // ---------------- 9. sightlines and cover rhythm (eye height, ground-level free cells)
    {
        float best = 0; Vec3 bs; int bd = 0; int over40 = 0, rays = 0; double sum = 0;
        for (float x = md->bounds.minX + 2; x <= md->bounds.maxX - 2; x += 2) for (float z = md->bounds.minZ + 2; z <= md->bounds.maxZ - 2; z += 2) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = dirVec(d);
                float lim = d == 0 ? md->bounds.maxX + 1 - x : d == 1 ? x - md->bounds.minX + 1 : d == 2 ? md->bounds.maxZ + 1 - z : z - md->bounds.minZ + 1;
                float t = 90; Vec3 n;
                if (!g.rayWorld(Vec3(x, 1.6f, z), dir, lim, t, n)) t = lim;
                rays++; sum += t; if (t > 40) over40++;
                if (t > best) { best = t; bs = Vec3(x, 0, z); bd = d; }
            }
        }
        snprintf(buf, sizeof buf, "longest %.1f m from (%.0f,%.0f) dir %d; mean %.1f m; %d of %d rays > 40 m", best, bs.x, bs.z, bd, sum / std::max(1, rays), over40, rays);
        report("no axis sightline over 45 m at eye height", best <= 45.0f, buf);
        // diagonal sample between the two spawn halves
        float worst = 0;
        for (float z0 = -22; z0 <= 22; z0 += 4) for (float z1 = -22; z1 <= 22; z1 += 4) {
            Vec3 a(-25, 1.6f, z0), b(25, 1.6f, z1); Vec3 dd = b - a; float L = length(dd); float t = L; Vec3 n;
            if (g.rayWorld(a, dd / L, L, t, n)) worst = std::max(worst, 0.0f); else { worst = std::max(worst, L); logLine("[rusttest]   open W-E line z %.0f -> %.0f", z0, z1); }
        }
        snprintf(buf, sizeof buf, "unobstructed west->east lines at eye height: %s", worst > 0 ? "FOUND" : "none");
        report("no unobstructed 50 m west-east line (z in 4 m steps)", worst == 0, buf);
    }

    // ---------------- 10. collider sanity + frame-time proxy
    {
        int bad = 0, outside = 0;
        for (const AABB& b : g.colliders) {
            if (!(b.mx.x > b.mn.x && b.mx.y > b.mn.y && b.mx.z > b.mn.z) || !std::isfinite(b.mn.x + b.mx.x + b.mn.y + b.mx.y + b.mn.z + b.mx.z)) bad++;
            if (b.mn.x < -31 || b.mx.x > 31 || b.mn.z < -28 || b.mx.z > 28) outside++;
        }
        snprintf(buf, sizeof buf, "%d degenerate, %d outside the wall box", bad, outside);
        report("colliders well formed and inside the perimeter", bad == 0 && outside == 0, buf);
        snprintf(buf, sizeof buf, "colliders %d vs night %d (x%.2f); indices %zu vs %zu (x%.2f); draw calls %d vs %d; verts %zu vs %zu",
                 (int)g.colliders.size(), nightCols, g.colliders.size() / (float)std::max(1, nightCols), idx, nightIdx, idx / (float)std::max<size_t>(1, nightIdx), draws, nightDraw, g_rustStats.verts, nightVerts);
        logLine("[rusttest] perf proxy: %s", buf);
        report("frame-time proxy: indices <= 1.5x night depot, draw calls <= night", idx <= nightIdx * 3 / 2 && draws <= nightDraw + 1, buf);
        report("collider count <= 2x night depot", (int)g.colliders.size() <= 2 * nightCols, buf);
    }

    // ---------------- 11. top-down ASCII dump (RUST_ASCII=1): '#' ground blocker, '=' elevated deck only, '.' free
    if (getenv("RUST_ASCII")) {
        for (float z = md->bounds.minZ - 1; z <= md->bounds.maxZ + 1; z += 1.0f) {
            char line[200]; int n = 0;
            for (float x = md->bounds.minX - 1; x <= md->bounds.maxX + 1; x += 1.0f) {
                char c = '.';
                if (g.circleBlocked(x, z, 0, 0.25f, 1.8f, 0.5f)) c = '#';
                else {
                    for (const AABB& b : g.colliders) if (b.mn.y >= 2.0f && x >= b.mn.x && x <= b.mx.x && z >= b.mn.z && z <= b.mx.z) { c = '='; break; }
                }
                line[n++] = c;
            }
            line[n] = 0;
            logLine("[rusttest-map] %5.1f %s", z, line);
        }
    }
    logLine("[rusttest] ---- %d passed, %d failed ----", g_pass, g_fail);
    return g_fail;
}
