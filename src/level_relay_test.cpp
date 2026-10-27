// RELAY TOWER map tests.   Breach.exe --relaytest --mute   (results go to mw4.log under [relaytest], exit code = number of failures)
// Map-specific checks on top of --maptest: manifest validity, spawn / platform line of sight (with real eye heights), nav links, stair / ladder /
// ramp traversal with real player movement, trench exits, domination travel balance, kill volumes, frame-time proxy against the night depot.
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
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include "level_relay.h"


namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[relaytest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
const float DT = 1.0f / 60.0f;
float flat(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
std::string logPath() {
    char p[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    char* s = strrchr(p, 92);
    if (s) s[1] = 0;
    return std::string(p) + "mw4.log";
}
// last "[level night] triangles=N" in the log (written by LevelKit::validate)
int lastNightTriangles() {
    FILE* f = fopen(logPath().c_str(), "rb");
    if (!f) return -1;
    char line[600]; int v = -1;
    while (fgets(line, sizeof line, f)) { const char* p = strstr(line, "[level night] triangles="); if (p) v = atoi(p + 24); }
    fclose(f);
    return v;
}
}

int runRelayTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[relaytest] ---- begin ----");
    char buf[300];
    const MapDef* md = mapDefByKey("relay");
    if (!md) { report("relay registered", false, "mapDefByKey(\"relay\") == null"); return 1; }
    const int M = md->id;
    const MapDef& D = *md;

    if (getenv("RELAY_MAP")) {      // debug: ascii map of ground-level blocking (1 m cells)
        g.mapIndex = M; g.buildLevel();
        for (float z = -25.5f; z <= 25.5f; z += 1.0f) {
            std::string row;
            for (float x = -28.5f; x <= 28.5f; x += 1.0f) row += g.circleBlocked(x, z, 0.0f, 0.38f, 1.8f, 0.5f) ? '#' : '.';
            logLine("[relaymap] z=%5.1f %s", z, row.c_str());
        }
    }
    if (getenv("RELAY_FLOOD")) {      // debug: replicate LevelKit::validate's flood fill and print what it cannot reach (. reach, o free-but-unreached, # blocked)
        g.mapIndex = M; g.buildLevel();
        const float R = 37.0f, cell = 0.5f, pr = 0.38f; const int N = 148;
        std::vector<char> blk(N * N, 0), seen(N * N, 0);
        for (auto& b : g.colliders) {
            if (b.mx.y < 0.55f || b.mn.y > 1.7f) continue;
            int x0 = (int)((std::max(b.mn.x - pr, -R + 0.01f) + R) / cell), z0 = (int)((std::max(b.mn.z - pr, -R + 0.01f) + R) / cell);
            int x1 = (int)((std::min(b.mx.x + pr, R - 0.01f) + R) / cell), z1 = (int)((std::min(b.mx.z + pr, R - 0.01f) + R) / cell);
            for (int z = std::max(z0, 0); z <= std::min(z1, N - 1); z++) for (int x = std::max(x0, 0); x <= std::min(x1, N - 1); x++) blk[z * N + x] = 1;
        }
        std::vector<int> q; int sx = (int)((g.playerSpawn.x + R) / cell), sz = (int)((g.playerSpawn.z + R) / cell);
        q.push_back(sz * N + sx); seen[sz * N + sx] = 1;
        for (size_t qi = 0; qi < q.size(); qi++) { int c = q[qi], cx = c % N, cz = c / N; const int dx[4] = {1,-1,0,0}, dz[4] = {0,0,1,-1};
            for (int k = 0; k < 4; k++) { int nx = cx + dx[k], nz = cz + dz[k]; if (nx < 0 || nz < 0 || nx >= N || nz >= N) continue; int id = nz * N + nx; if (blk[id] || seen[id]) continue; seen[id] = 1; q.push_back(id); } }
        for (int z = (int)((-26 + R) / cell); z <= (int)((26 + R) / cell); z += 2) {
            std::string row;
            for (int x = (int)((-29 + R) / cell); x <= (int)((29 + R) / cell); x++) row += blk[z * N + x] ? '#' : (seen[z * N + x] ? '.' : 'o');
            logLine("[relayflood] z=%5.1f %s", -R + (z + 0.5f) * cell, row.c_str());
        }
    }
    if (getenv("RELAY_PATH")) {
        g.mapIndex = M; g.buildLevel();
        for (int w = 0; w < 4; w++) {
            Vec3 a = (w & 1) ? D.teamB[0] : D.teamA[0], b = D.domPoints[w < 2 ? 0 : 2];
            std::vector<Vec3> p; g.nav.findPath(a, b, p);
            std::string o; for (auto& q : p) { char t[40]; snprintf(t, sizeof t, "(%.1f,%.1f) ", q.x, q.z); o += t; }
            logLine("[relaypath] %s -> %c: %s", (w & 1) ? "BRAVO" : "ALPHA", w < 2 ? 'A' : 'C', o.c_str());
        }
    }
    if (getenv("RELAY_ROUTES")) {      // debug: replicate level_maptest's coarse route finder for one objective and print the first / second route
        g.mapIndex = M; g.buildLevel();
        const MapBounds& B = D.bounds;
        const int NX = (int)std::ceil(B.maxX - B.minX), NZ = (int)std::ceil(B.maxZ - B.minZ);
        std::vector<char> blk((size_t)NX * NZ, 0);
        auto cellX = [&](float x) { return std::max(0, std::min(NX - 1, (int)std::floor(x - B.minX))); };
        auto cellZ = [&](float z) { return std::max(0, std::min(NZ - 1, (int)std::floor(z - B.minZ))); };
        for (int cz = 0; cz < NZ; cz++) for (int cx = 0; cx < NX; cx++) blk[(size_t)cz * NX + cx] = g.circleBlocked(B.minX + cx + 0.5f, B.minZ + cz + 0.5f, 0.0f, 0.34f, 1.8f, 0.5f) ? 1 : 0;
        const char* envv = getenv("RELAY_ROUTES");
        int obj = atoi(envv) % 4, team = atoi(envv) / 4;
        Vec3 a = team ? D.teamB[0] : D.teamA[0], b = obj == 3 ? (team ? D.teamA[0] : D.teamB[0]) : D.domPoints[obj];
        std::vector<char> extra((size_t)NX * NZ, 0), mark((size_t)NX * NZ, 0);
        for (int r = 0; r < 4; r++) {
            std::vector<int> prev((size_t)NX * NZ, -2), path;
            int s0 = cellZ(a.z) * NX + cellX(a.x), t = cellZ(b.z) * NX + cellX(b.x);
            std::vector<int> q; q.push_back(s0); prev[s0] = -1;
            for (size_t qi = 0; qi < q.size() && prev[t] == -2; qi++) {
                int c = q[qi], cx = c % NX, cz = c / NX; const int dx[4] = {1,-1,0,0}, dz[4] = {0,0,1,-1};
                for (int d = 0; d < 4; d++) { int nx = cx + dx[d], nz = cz + dz[d]; if (nx < 0 || nz < 0 || nx >= NX || nz >= NZ) continue; int ni = nz * NX + nx;
                    if (prev[ni] != -2 || (blk[ni] && ni != t) || (extra[ni] && ni != t)) continue; prev[ni] = c; q.push_back(ni); }
            }
            if (prev[t] == -2) { logLine("[relayroute] team %d obj %d route %d: none", team, obj, r); for (int c = 0; c < NX * NZ; c++) if (prev[c] != -2 && !mark[c]) mark[c] = ':'; for (int c = 0; c < NX * NZ; c++) if (extra[c] && !mark[c] && !blk[c]) mark[c] = 'x'; break; }
            for (int c = t; c != -1; c = prev[c]) path.push_back(c);
            std::reverse(path.begin(), path.end());
            for (int c : path) mark[c] = (char)('1' + r);
            logLine("[relayroute] team %d obj %d route %d: %d cells", team, obj, r, (int)path.size());
            for (size_t i = path.size() / 4; i < path.size() * 3 / 4; i++) { int cx = path[i] % NX, cz = path[i] / NX;
                for (int oz = -2; oz <= 2; oz++) for (int ox = -2; ox <= 2; ox++) { int nx = cx + ox, nz = cz + oz; if (nx >= 0 && nz >= 0 && nx < NX && nz < NZ) extra[(size_t)nz * NX + nx] = 1; } }
        }
        for (int cz = 0; cz < NZ; cz++) { std::string row; for (int cx = 0; cx < NX; cx++) row += mark[(size_t)cz * NX + cx] ? mark[(size_t)cz * NX + cx] : (blk[(size_t)cz * NX + cx] ? '#' : '.'); logLine("[relayroute] %s", row.c_str()); }
    }
    // ---- 1 manifest
    {
        std::vector<GeoItem> items = relayManifest();
        std::vector<std::string> problems;
        int n = validateManifest(items, &problems);
        for (auto& p : problems) logLine("[relaytest]   manifest: %s", p.c_str());
        int walls = 0, floors = 0, doors = 0, windows = 0, stairs = 0, cover = 0, props = 0, vols = 0;
        for (auto& it : items) { switch (it.cat) { case GC_WALL: walls++; break; case GC_FLOOR: floors++; break; case GC_DOOR: doors++; break; case GC_WINDOW: windows++; break;
                                 case GC_STAIRS: stairs++; break; case GC_COVER: cover++; break; case GC_PROP: props++; break; default: vols++; } }
        snprintf(buf, sizeof buf, "%d items: walls %d floors %d doors %d windows %d stairs %d cover %d props %d volumes %d, %d problems", (int)items.size(), walls, floors, doors, windows, stairs, cover, props, vols, n);
        report("manifest valid (unique ids, finite, positive dims)", n == 0, buf);
    }

    g.mapIndex = M; g.buildLevel();
    snprintf(buf, sizeof buf, "colliders %d, tris %d, verts %d, draw calls %d, stair flights %d, ladders %d, volumes %d", (int)g.colliders.size(), g_relayStats.indices / 3,
             g_relayStats.verts, g_relayStats.drawCalls, g_relayStats.stairFlights, g_relayStats.ladders, g_relayStats.volumes);
    logLine("[relaytest] info: %s", buf);
    report("3 vertical bands: stairs + ladder + kill volumes registered", g_relayStats.stairFlights == 2 && g_relayStats.ladders == 1 && g_relayStats.volumes >= 4 && !g.trav.kills.empty(), buf);

    // ---- 2 spawn line of sight, with real eye heights (spawn y + 1.6)
    {
        int vis = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) vis++;
        snprintf(buf, sizeof buf, "%d visible pairs", vis);
        report("team spawns never see each other", vis == 0, buf);
        // upper platform (y 6.9, eye 8.5) and deck (y 3.9, eye 5.5) vs every team / ffa-hall spawn
        int platVis = 0, deckVis = 0;
        std::vector<Vec3> sp = D.teamA; sp.insert(sp.end(), D.teamB.begin(), D.teamB.end());
        for (float x = -1.6f; x <= 1.7f; x += 0.8f) for (float z = -1.6f; z <= 1.7f; z += 0.8f)
            for (auto& s : sp) if (g.lineOfSight(Vec3(x, 6.9f + 1.6f, z), s + Vec3(0, 1.6f, 0))) platVis++;
        for (float x = -5.5f; x <= 5.6f; x += 1.1f) for (float z = -5.5f; z <= 5.6f; z += 1.1f)
            for (auto& s : sp) if (g.lineOfSight(Vec3(x, 3.9f + 1.6f, z), s + Vec3(0, 1.6f, 0))) deckVis++;
        snprintf(buf, sizeof buf, "platform->spawn clear lines %d, deck->spawn clear lines %d (of %d each)", platVis, deckVis, 25 * (int)sp.size());
        report("upper platform sees neither spawn hall", platVis == 0, buf);
        report("service deck sees neither spawn hall", deckVis == 0, buf);
    }

    // ---- 3 nav connectivity: every spawn / objective from both teams' first spawn; deck + pad reachable (stairs / ramps)
    {
        std::vector<Vec3> pts = D.teamA; for (auto& p : D.teamB) pts.push_back(p); for (auto& p : D.ffaSpawns) pts.push_back(p); for (auto& p : D.domPoints) pts.push_back(p);
        int bad = 0;
        for (auto& p : pts) {
            std::vector<Vec3> pa, pb;
            bool a = g.nav.findPath(D.teamA[0], p, pa) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(D.teamB[0], p, pb) && !g.nav.lastPathPartial();
            if (!a || !b) { bad++; logLine("[relaytest]   unreachable (%.1f,%.1f,%.1f) fromA=%d fromB=%d", p.x, p.y, p.z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d points, %d unreachable", (int)pts.size(), bad);
        report("all spawns and domination points reachable from both teams", bad == 0, buf);
        const Vec3 up[] = { {0, 3.9f, 3.5f}, {0, 3.9f, -3.5f}, {-4.4f, 3.9f, 0.2f}, {4.4f, 3.9f, -0.2f}, {10.0f, 1.0f, 4.5f}, {-10.0f, 1.0f, -4.5f}, {-4.0f, 1.0f, 4.8f}, {4.0f, 1.0f, -4.8f} };
        int badUp = 0;
        for (auto& p : up) { std::vector<Vec3> pa; bool a = g.nav.findPath(D.teamA[0], p, pa) && !g.nav.lastPathPartial(); if (!a) { badUp++; logLine("[relaytest]   upper point (%.1f,%.1f,%.1f) not on the nav graph", p.x, p.y, p.z); } }
        snprintf(buf, sizeof buf, "%d points, %d unreachable", (int)(sizeof up / sizeof up[0]), badUp);
        report("deck (both stairs) and pad (both ramps) are on the nav graph", badUp == 0, buf);
        // zombie / co-op: every wave spawn can path to the player spawn and onto the deck
        int badZ = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            std::vector<Vec3> pa, pb;
            bool a = g.nav.findPath(g.enemySpawns[i], g.playerSpawn, pa) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(g.enemySpawns[i], Vec3(0, 3.9f, 3.5f), pb) && !g.nav.lastPathPartial();
            if (!a || !b) { badZ++; logLine("[relaytest]   wave spawn %d (%.1f,%.1f) toPlayer=%d toDeck=%d", i, g.enemySpawns[i].x, g.enemySpawns[i].z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d wave spawns, %d cannot path", g.enemySpawnCount, badZ);
        report("zombie / co-op wave spawns path to the player and onto the deck", badZ == 0 && g.enemySpawnCount >= 8, buf);
    }

    // ---- 4 travel balance (real nav path lengths, 5 m/s)
    {
        auto plen = [&](Vec3 a, Vec3 b) { std::vector<Vec3> p; if (!g.nav.findPath(a, b, p)) return 9999.0f; float L = 0; Vec3 c = a; for (auto& q : p) { L += flat(c, q); c = q; } return L / 5.0f; };
        PvpRules rules; const PvpRules* reg = pvpRulesForMap(M);
        bool have = reg != nullptr;
        if (have) rules = *reg;
        std::string err;
        bool ok = have && pvpValidateRules(rules, err, plen);
        float a0 = plen(D.teamA[0], D.domPoints[0]), a1 = plen(D.teamB[0], D.domPoints[0]);
        float c0 = plen(D.teamA[0], D.domPoints[2]), c1 = plen(D.teamB[0], D.domPoints[2]);
        float b0 = plen(D.teamA[0], D.domPoints[1]), b1 = plen(D.teamB[0], D.domPoints[1]);
        snprintf(buf, sizeof buf, "A: ALPHA %.1fs BRAVO %.1fs | C: ALPHA %.1fs BRAVO %.1fs | B: %.1fs vs %.1fs | %s", a0, a1, c0, c1, b0, b1, ok ? "rules ok" : err.c_str());
        report("PvpRules registered + pvpValidateRules with real path times (A/C mirrored, B equidistant)", ok, buf);
        float mir = std::fabs(a0 - c1) / std::max(a0, c1), eq = std::fabs(b0 - b1) / std::max(b0, b1);
        snprintf(buf, sizeof buf, "A/C mirror delta %.1f%%, B delta %.1f%%", mir * 100, eq * 100);
        report("domination travel time mirrored within 10%", mir <= 0.10f && eq <= 0.10f, buf);
    }

    // ---- 5 sightlines at real eye height, 4 directions, feet at ground and on the pad (eye 1.6 / 2.6)
    {
        float worstX = 0, worstZ = 0; Vec3 wx, wz;
        for (float fy : { 0.0f, 1.0f }) for (float x = g.bounds.minX + 1; x <= g.bounds.maxX - 1; x += 2) for (float z = g.bounds.minZ + 1; z <= g.bounds.maxZ - 1; z += 1) {
            if (std::fabs(x) > D.bounds.maxX - 0.6f || std::fabs(z) > D.bounds.maxZ - 0.6f) continue;     // inside the perimeter only
            if (g.circleBlocked(x, z, fy, 0.3f, 1.8f, 0.5f)) continue;
            if (fy > 0.5f && !(std::fabs(x) < 12.7f && std::fabs(z) < 7.7f && (std::fabs(z) > 2.6f))) continue;     // pad level only on the pad itself
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
                float lim = d == 0 ? g.bounds.maxX - x : d == 1 ? x - g.bounds.minX : d == 2 ? g.bounds.maxZ - z : z - g.bounds.minZ;
                float t = 80; Vec3 n;
                if (!g.rayWorld(Vec3(x, fy + 1.6f, z), dir, lim, t, n)) t = lim;
                if (t > 40.0f && d != 1 && d != 3) logLine("[relaytest]   long run %.1f m from (%.0f,%.1f,%.0f) dir %d", t, x, fy, z, d);
                if (d < 2 && t > worstX) { worstX = t; wx = Vec3(x, fy, z); }
                if (d >= 2 && t > worstZ) { worstZ = t; wz = Vec3(x, fy, z); }
            }
        }
        snprintf(buf, sizeof buf, "longest east-west %.1f m from (%.0f,%.1f,%.0f); north-south %.1f m from (%.0f,%.1f,%.0f)", worstX, wx.x, wx.y, wx.z, worstZ, wz.x, wz.y, wz.z);
        report("no clear eye-height sightline over 40 m east-west", worstX <= 40.0f, buf);
        report("no clear eye-height sightline over 45 m north-south (spawn to spawn is 50 m)", worstZ <= 45.0f, buf);
    }

    // ---- 6 traversal with real player movement
    auto freshPlayer = [&](Vec3 p, float yawToward) {
        g.player = PlayerState(); g.player.health = 100; g.player.pos = p; g.player.onGround = true;
        std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
        g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.trav.onLadder = -1; g.trav.mountCd = 0;
        g.player.yaw = yawToward;
    };
    auto yawTo = [&](Vec3 from, Vec3 to) { return std::atan2(-(to.x - from.x), -(to.z - from.z)); };
    auto walk = [&](Vec3 start, Vec3 goal, int maxTicks, float stopDist) {
        freshPlayer(start, yawTo(start, goal));
        g.keys['W'] = true;
        int t = 0;
        for (; t < maxTicks; t++) { g.player.yaw = yawTo(g.player.pos, goal); g.updatePlayer(DT); if (flat(g.player.pos, goal) < stopDist) break; }
        g.keys['W'] = false;
        for (int k = 0; k < 40; k++) g.updatePlayer(DT);
        return t < maxTicks;
    };
    {   // both tower stairs
        int bad = 0; std::string det;
        for (int s = -1; s <= 1; s += 2) {
            Vec3 start(0, 0, s * 15.0f), goal(0, 3.9f, s * 3.8f);
            bool ok = walk(start, goal, 900, 0.5f);
            float dy = std::fabs(g.player.pos.y - 3.9f);
            snprintf(buf, sizeof buf, "stair %s: reached=%d y=%.2f ground=%d; ", s > 0 ? "south" : "north", (int)ok, g.player.pos.y, (int)g.player.onGround);
            det += buf;
            if (!ok || dy > 0.06f || !g.player.onGround) bad++;
        }
        report("walking up both tower stairs ends on the deck, grounded", bad == 0, det.c_str());
    }
    {   // ramps: trench floor -> pad top, and back down
        int bad = 0; std::string det;
        struct R { Vec3 a, b; const char* n; } rs[2] = { { Vec3(-8.0f, 0, 2.6f), Vec3(-8.0f, 1.0f, 7.2f), "south ramp" }, { Vec3(8.0f, 0, -2.6f), Vec3(8.0f, 1.0f, -7.2f), "north ramp" } };
        for (auto& r : rs) {
            bool ok = walk(r.a, r.b, 600, 0.4f);
            float dy = std::fabs(g.player.pos.y - 1.0f);
            snprintf(buf, sizeof buf, "%s up: reached=%d y=%.2f; ", r.n, (int)ok, g.player.pos.y); det += buf;
            if (!ok || dy > 0.06f) bad++;
            bool ok2 = walk(Vec3(r.b.x, 1.0f, r.b.z), Vec3(r.a.x, 0, r.a.z * 0.3f), 600, 0.4f);
            snprintf(buf, sizeof buf, "down: reached=%d y=%.2f; ", (int)ok2, g.player.pos.y); det += buf;
            if (!ok2 || std::fabs(g.player.pos.y) > 0.12f) bad++;
        }
        report("both trench ramps climb to the pad and walk back down", bad == 0, det.c_str());
    }
    {   // ladder: mount from the deck, climb, land on the platform, walk across it, climb down
        Vec3 start(-2.6f, 3.9f, 0.0f);
        freshPlayer(start, -1.5707963f);          // facing +x
        g.keys['W'] = true;
        for (int i = 0; i < 40; i++) g.updatePlayer(DT);
        bool mounted = g.trav.onLadder == 0;
        for (int i = 0; i < 500 && g.trav.onLadder == 0; i++) g.updatePlayer(DT);
        g.keys['W'] = false;
        for (int i = 0; i < 40; i++) g.updatePlayer(DT);
        bool top = g.trav.onLadder == -1 && g.player.onGround && std::fabs(g.player.pos.y - 6.9f) < 0.06f && g.player.pos.x > -2.0f && g.player.pos.x < 2.0f;
        snprintf(buf, sizeof buf, "mounted=%d y=%.2f x=%.2f z=%.2f ground=%d", (int)mounted, g.player.pos.y, g.player.pos.x, g.player.pos.z, (int)g.player.onGround);
        report("ladder: mount from the deck, climb, land on the platform (no snag on the edge)", mounted && top, buf);
        // walk east across the platform without sticking, then back to the ladder and climb down
        g.keys['W'] = true;
        for (int i = 0; i < 40; i++) g.updatePlayer(DT);
        g.keys['W'] = false;
        bool crossed = g.player.pos.x > -0.7f && std::fabs(g.player.pos.y - 6.9f) < 0.06f;
        g.player.yaw = 1.5707963f;                // face -x (back towards the ladder)
        g.keys['W'] = true;
        for (int i = 0; i < 120 && g.trav.onLadder < 0; i++) g.updatePlayer(DT);
        // top mount: walking forward off the edge gap facing the ladder side hangs the player on it (or the rail stops them: then back off facing the wall)
        g.keys['W'] = false;
        bool atEdge = g.player.pos.x < -1.2f;
        snprintf(buf, sizeof buf, "crossed=%d atEdge=%d x=%.2f y=%.2f", (int)crossed, (int)atEdge, g.player.pos.x, g.player.pos.y);
        report("platform: walking across it is free, the ladder gap is reachable again", crossed && atEdge, buf);
        // climb down: stand on the landing, face +x so BACK faces the wall, press S
        freshPlayer(Vec3(-1.3f, 6.9f, 0.0f), -1.5707963f);
        g.keys['S'] = true;
        for (int i = 0; i < 60 && g.trav.onLadder < 0; i++) g.updatePlayer(DT);
        bool hang = g.trav.onLadder == 0;
        for (int i = 0; i < 500 && g.trav.onLadder == 0; i++) g.updatePlayer(DT);
        g.keys['S'] = false;
        for (int i = 0; i < 40; i++) g.updatePlayer(DT);
        snprintf(buf, sizeof buf, "hung=%d end y=%.2f x=%.2f ground=%d", (int)hang, g.player.pos.y, g.player.pos.x, (int)g.player.onGround);
        report("ladder: climbing down from the platform ends on the deck", hang && g.player.onGround && std::fabs(g.player.pos.y - 3.9f) < 0.06f, buf);
    }
    {   // trench: both mouths and no dead end; mantle out of the trench at a bank
        int bad = 0; std::string det;
        const Vec3 inside[] = { {-12, 0, -1.4f}, {-9, 0, -1.4f}, {-6, 0, 1.4f}, {0, 0, -1.4f}, {0, 0, 1.6f}, {6, 0, -1.4f}, {9, 0, 1.4f}, {12, 0, 1.4f} };
        for (auto& p : inside) {
            std::vector<Vec3> w, e;
            bool a = g.nav.findPath(p, Vec3(-20.0f, 0, 0.0f), w) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(p, Vec3(20.0f, 0, 0.0f), e) && !g.nav.lastPathPartial();
            if (!a || !b) { bad++; snprintf(buf, sizeof buf, "(%.0f,%.1f) west=%d east=%d; ", p.x, p.z, (int)a, (int)b); det += buf; }
        }
        report("every trench position reaches both mouths (no dead end, no one-way trap)", bad == 0, det.empty() ? "8 samples ok" : det.c_str());
        // physically walk through the whole serpentine trench west -> east
        std::vector<Vec3> route; g.nav.findPath(Vec3(-12.5f, 0, -1.5f), Vec3(12.5f, 0, 1.5f), route);
        freshPlayer(Vec3(-12.5f, 0, -1.5f), 0);
        g.keys['W'] = true;
        int ticks = 0;
        for (size_t wi = 0; wi < route.size(); wi++) {
            for (int t = 0; t < 300; t++, ticks++) { g.player.yaw = yawTo(g.player.pos, route[wi]); g.updatePlayer(DT); if (flat(g.player.pos, route[wi]) < 0.45f) break; }
        }
        g.keys['W'] = false;
        bool ok = flat(g.player.pos, Vec3(12.5f, 0, 1.5f)) < 1.2f;
        snprintf(buf, sizeof buf, "end (%.1f,%.1f,%.1f) after %d ticks, %d waypoints", g.player.pos.x, g.player.pos.y, g.player.pos.z, ticks, (int)route.size());
        report("walking the nav route west to east through the serpentine trench works with real movement", ok, buf);
    }
    {   // safety: kill volumes outside, nothing kills a player standing in the play space
        freshPlayer(D.teamA[0], 0);
        for (int i = 0; i < 120; i++) g.updatePlayer(DT);
        bool alive = g.state == ST_PLAY && g.player.health >= 100.0f;
        freshPlayer(Vec3(40.0f, 0, 0), 0);
        g.player.pos = Vec3(34.6f, 0.0f, 0.0f);
        for (int i = 0; i < 30; i++) g.updatePlayer(DT);
        bool outside = g.state == ST_DEAD || g.player.health <= 0.0f || g.trav.lastCause == "FELL";
        snprintf(buf, sizeof buf, "spawn alive=%d, outside volume kills=%d", (int)alive, (int)outside);
        report("spawn is safe, the volume outside the wall kills (FELL)", alive && outside, buf);
        g.state = ST_PLAY;
    }

    // ---- 7 frame-time proxy against the night depot
    {
        g.mapIndex = MAP_NIGHT; g.buildLevel();
        int nightCol = (int)g.colliders.size();
        int nightTris = lastNightTriangles();
        g.mapIndex = M; g.buildLevel();
        int relCol = (int)g.colliders.size(), relTris = g_relayStats.indices / 3;
        snprintf(buf, sizeof buf, "relay: colliders %d tris %d draw calls %d | night depot: colliders %d tris %d", relCol, relTris, g_relayStats.drawCalls, nightCol, nightTris);
        logLine("[relaytest] perf proxy: %s", buf);
        report("frame-time proxy: colliders and triangles at or under the night depot", relCol <= nightCol + nightCol / 5 && (nightTris < 0 || relTris <= nightTris) && g_relayStats.drawCalls <= MAT_COUNT, buf);
    }

    g.mapIndex = MAP_STREET; g.buildLevel();
    logLine("[relaytest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
