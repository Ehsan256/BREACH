// SALTWIND VILLA map tests.   Breach.exe --raidtest --mute   (results go to mw4.log under [raidtest], exit code = number of failures)
// Map-specific checks on top of --maptest: manifest validity, spawn / window line of sight (real eye heights), nav links incl. upper floor,
// stair traversal with real player movement, pool wading, domination travel balance, kill volumes, frame-time proxy against the night depot.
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

struct RaidStats { int items, colliders, verts, indices, drawCalls, stairFlights, volumes, ladders; };
extern RaidStats g_raidStats;
std::vector<GeoItem> raidManifest();

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[raidtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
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
int lastNightTriangles() {
    FILE* f = fopen(logPath().c_str(), "rb");
    if (!f) return -1;
    char line[600]; int v = -1;
    while (fgets(line, sizeof line, f)) { const char* p = strstr(line, "[level night] triangles="); if (p) v = atoi(p + 24); }
    fclose(f);
    return v;
}
}

int runRaidTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[raidtest] ---- begin ----");
    char buf[400];
    const MapDef* md = mapDefByKey("raid");
    if (!md) { report("raid registered", false, "mapDefByKey(raid) == null"); return 1; }
    const int M = md->id;
    const MapDef& D = *md;
    g.mapIndex = M; g.buildLevel();

    if (getenv("RAID_MAP")) {      // debug: ascii map of ground-level blocking (1 m cells)
        for (float z = -35.0f; z <= 35.0f; z += 1.0f) {
            std::string row;
            for (float x = -46.0f; x <= 46.0f; x += 1.0f) row += g.circleBlocked(x, z, 0.0f, 0.34f, 1.8f, 0.5f) ? '#' : '.';
            logLine("[raidmap] z=%5.1f %s", z, row.c_str());
        }
    }
    // ---- 1 manifest
    {
        std::vector<GeoItem> items = raidManifest();
        std::vector<std::string> problems;
        int n = validateManifest(items, &problems);
        for (auto& p : problems) logLine("[raidtest]   manifest: %s", p.c_str());
        int cnt[GC_COUNT] = {0};
        for (auto& it : items) cnt[it.cat]++;
        snprintf(buf, sizeof buf, "%d items: walls %d floors %d doors %d windows %d stairs %d cover %d props %d volumes %d, %d problems", (int)items.size(), cnt[GC_WALL], cnt[GC_FLOOR], cnt[GC_DOOR], cnt[GC_WINDOW], cnt[GC_STAIRS], cnt[GC_COVER], cnt[GC_PROP], cnt[GC_VOLUME], n);
        logLine("[raidtest] info: %s", buf);
        report("manifest valid (unique ids, finite, positive dims)", n == 0, buf);
    }
    g.mapIndex = M; g.buildLevel();
    snprintf(buf, sizeof buf, "colliders %d, tris %d, verts %d, draw calls %d, stair flights %d, kill volumes %d, waters %d", (int)g.colliders.size(), g_raidStats.indices / 3,
             g_raidStats.verts, g_raidStats.drawCalls, g_raidStats.stairFlights, (int)g.trav.kills.size(), (int)g.trav.waters.size());
    logLine("[raidtest] info: %s", buf);
    report("2 stair flights, kill volumes and the pool water volume registered", g_raidStats.stairFlights == 2 && g.trav.kills.size() >= 4 && g.trav.waters.size() == 1, buf);

    // ---- 2 line of sight at real eye heights
    {
        int vis = 0;
        for (auto& a : D.teamA) for (auto& b : D.teamB) if (g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0))) vis++;
        snprintf(buf, sizeof buf, "%d visible pairs", vis);
        report("team spawns never see each other", vis == 0, buf);
        int upVis = 0, total = 0;
        std::vector<Vec3> sp = D.teamA; sp.insert(sp.end(), D.teamB.begin(), D.teamB.end());
        for (float x = 18.6f; x <= 39.5f; x += 0.7f) for (float z = -15.0f; z <= 7.3f; z += 0.7f)
            for (auto& s : sp) { total++; if (g.lineOfSight(Vec3(x, 3.4f + 1.6f, z), s + Vec3(0, 1.6f, 0))) upVis++; }
        for (float x = 14.9f; x <= 17.9f; x += 0.6f) for (float z = -12.6f; z <= -7.0f; z += 0.6f)
            for (auto& s : sp) { total++; if (g.lineOfSight(Vec3(x, 3.4f + 1.6f, z), s + Vec3(0, 1.6f, 0))) upVis++; }
        snprintf(buf, sizeof buf, "%d clear lines of %d", upVis, total);
        report("upper floor and balcony see neither spawn yard", upVis == 0, buf);
        int deckPts = 0, deckSeen = 0;
        for (float x = -16; x <= 17; x += 2) for (float z = -12; z <= 12; z += 2) {
            deckPts++;
            bool any = false;
            for (float wz = -13.6f; wz <= -12.8f && !any; wz += 0.4f) any = g.lineOfSight(Vec3(17.0f, 3.4f + 1.6f, wz), Vec3(x, 1.6f, z));
            if (any) deckSeen++;
        }
        snprintf(buf, sizeof buf, "bedroom window sees %d of %d courtyard sample points", deckSeen, deckPts);
        logLine("[raidtest] info: %s", buf);
        report("no single upper window dominates the courtyard (<= 60% of samples)", deckSeen * 10 <= deckPts * 6, buf);
    }

    if (getenv("RAID_NAV")) {
        logLine("[raidnav] upperNodes=%d reachableUpper(A0)=%d", g.nav.upperNodeCount(), g.nav.reachableUpper(D.teamA[0]));
        const Vec3 q[] = { {22.5f, 0, 8.5f}, {22.5f, 3.4f, 8.5f}, {22.0f, 3.4f, 6.0f}, {22.0f, 3.4f, 3.0f}, {22.5f, 1.5f, 12.0f}, {22.5f, 0.0f, 14.6f}, {20.0f, 0, 11.0f} };
        for (auto& p : q) logLine("[raidnav] (%.1f,%.1f,%.1f) blockedAt=%d height=%.2f", p.x, p.y, p.z, (int)g.nav.blockedAt(p.x, p.z, p.y), g.nav.heightAt(p.x, p.z));
        g.nav.dumpRect(21.0f, 7.0f, 24.0f, 9.0f);
    }
    // ---- 3 nav connectivity incl. upper floor
    {
        std::vector<Vec3> pts = D.teamA; for (auto& p : D.teamB) pts.push_back(p); for (auto& p : D.ffaSpawns) pts.push_back(p); for (auto& p : D.domPoints) pts.push_back(p);
        int bad = 0;
        for (auto& p : pts) {
            std::vector<Vec3> pa, pb;
            bool a = g.nav.findPath(D.teamA[0], p, pa) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(D.teamB[0], p, pb) && !g.nav.lastPathPartial();
            if (!a || !b) { bad++; logLine("[raidtest]   unreachable (%.1f,%.1f,%.1f) fromA=%d fromB=%d", p.x, p.y, p.z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d points, %d unreachable", (int)pts.size(), bad);
        report("all spawns and domination points reachable from both teams", bad == 0, buf);
        const Vec3 up[] = { {22, 3.4f, -10}, {22, 3.4f, 3}, {36, 3.4f, -10}, {36, 3.4f, 3}, {27.75f, 3.4f, -8}, {27.75f, 3.4f, 2}, {16.4f, 3.4f, -9.8f} };
        int badUp = 0;
        for (auto& p : up) {
            std::vector<Vec3> pa, pb;
            bool a = g.nav.findPath(D.teamA[0], p, pa) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(D.teamB[0], p, pb) && !g.nav.lastPathPartial();
            if (!a || !b) { badUp++; logLine("[raidtest]   upper point (%.1f,%.1f,%.1f) A=%d B=%d", p.x, p.y, p.z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d points, %d unreachable", (int)(sizeof up / sizeof up[0]), badUp);
        report("4 upper rooms, the corridor and the balcony are on the nav graph from both teams", badUp == 0, buf);
        int badZ = 0;
        for (int i = 0; i < g.enemySpawnCount; i++) {
            std::vector<Vec3> pa, pb;
            bool a = g.nav.findPath(g.enemySpawns[i], g.playerSpawn, pa) && !g.nav.lastPathPartial();
            bool b = g.nav.findPath(g.enemySpawns[i], Vec3(36, 3.4f, -10), pb) && !g.nav.lastPathPartial();
            if (!a || !b) { badZ++; logLine("[raidtest]   wave spawn %d (%.1f,%.1f) toPlayer=%d toUpper=%d", i, g.enemySpawns[i].x, g.enemySpawns[i].z, (int)a, (int)b); }
        }
        snprintf(buf, sizeof buf, "%d wave spawns, %d cannot path", g.enemySpawnCount, badZ);
        report("zombie / co-op wave spawns path to the player and onto the upper floor", badZ == 0 && g.enemySpawnCount >= 8, buf);
    }

    // ---- 4 travel balance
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
        report("PvpRules registered + pvpValidateRules with real path times", ok, buf);
        float mir = std::fabs(a0 - c1) / std::max(a0, c1), eq = std::fabs(b0 - b1) / std::max(b0, b1);
        snprintf(buf, sizeof buf, "A/C mirror delta %.1f%%, B delta %.1f%%", mir * 100, eq * 100);
        report("domination travel time mirrored within 10%", mir <= 0.10f && eq <= 0.10f, buf);
    }

    // ---- 5 sightlines (eye 1.6) in four directions, ground level
    {
        float worstX = 0, worstZ = 0; Vec3 wx, wz;
        for (float x = D.bounds.minX + 1; x <= D.bounds.maxX - 1; x += 2) for (float z = D.bounds.minZ + 1; z <= D.bounds.maxZ - 1; z += 1) {
            if (g.circleBlocked(x, z, 0.0f, 0.3f, 1.8f, 0.5f)) continue;
            for (int d = 0; d < 4; d++) {
                Vec3 dir = d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
                float lim = d == 0 ? D.bounds.maxX - x : d == 1 ? x - D.bounds.minX : d == 2 ? D.bounds.maxZ - z : z - D.bounds.minZ;
                float t = 80; Vec3 n;
                if (!g.rayWorld(Vec3(x, 1.6f, z), dir, lim, t, n)) t = lim;
                if (t > 40.0f && (d == 0 || d == 2) && getenv("RAID_LONG")) logLine("[raidlong] %d %.0f %.0f %.0f", d, x, z, t);
                if (d < 2 && t > worstX) { worstX = t; wx = Vec3(x, 0, z); }
                if (d >= 2 && t > worstZ) { worstZ = t; wz = Vec3(x, 0, z); }
            }
        }
        snprintf(buf, sizeof buf, "longest east-west %.1f m from (%.0f,%.0f); north-south %.1f m from (%.0f,%.0f)", worstX, wx.x, wx.z, worstZ, wz.x, wz.z);
        report("no clear eye-height sightline over 40 m east-west", worstX <= 40.0f, buf);
        report("no clear eye-height sightline over 45 m north-south (doc: no 60 m line)", worstZ <= 45.0f, buf);
    }

    // ---- 6 traversal with real player movement
    auto freshPlayer = [&](Vec3 p, float yaw) {
        g.player = PlayerState(); g.player.health = 100; g.player.pos = p; g.player.onGround = true;
        std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
        g.state = ST_PLAY; g.mouseDX = g.mouseDY = 0; g.trav.onLadder = -1; g.trav.mountCd = 0;
        g.player.yaw = yaw;
    };
    auto yawTo = [&](Vec3 from, Vec3 to) { return std::atan2(-(to.x - from.x), -(to.z - from.z)); };
    auto followRoute = [&](Vec3 a, Vec3 b, float endTol, float* endY) {
        std::vector<Vec3> route; g.nav.findPath(a, b, route);
        freshPlayer(a, yawTo(a, b));
        g.keys['W'] = true;
        for (size_t wi = 0; wi < route.size(); wi++) {
            for (int t = 0; t < 400; t++) { g.player.yaw = yawTo(g.player.pos, route[wi]); g.updatePlayer(DT); if (flat(g.player.pos, route[wi]) < 0.45f) break; }
        }
        g.keys['W'] = false;
        for (int k = 0; k < 40; k++) g.updatePlayer(DT);
        if (endY) *endY = g.player.pos.y;
        return flat(g.player.pos, b) < endTol;
    };
    {
        int bad = 0; std::string det;
        struct S { Vec3 a, b; const char* n; } ss[4] = {
            { Vec3(20.0f, 0, 11.0f), Vec3(22.0f, 3.4f, 3.0f), "stair 1 (foyer) up" },
            { Vec3(22.0f, 3.4f, 3.0f), Vec3(20.0f, 0, 11.0f), "stair 1 down" },
            { Vec3(32.0f, 0, -19.0f), Vec3(36.0f, 3.4f, -10.0f), "stair 2 (gallery) up" },
            { Vec3(36.0f, 3.4f, -10.0f), Vec3(32.0f, 0, -19.0f), "stair 2 down" } };
        for (auto& s : ss) {
            float y = 0; bool ok = followRoute(s.a, s.b, 1.2f, &y);
            bool yok = std::fabs(y - s.b.y) < 0.08f && g.player.onGround;
            snprintf(buf, sizeof buf, "%s: reached=%d y=%.2f ground=%d; ", s.n, (int)ok, y, (int)g.player.onGround); det += buf;
            if (!ok || !yok) bad++;
        }
        report("walking both stairs up and down ends grounded on the right floor", bad == 0, det.c_str());
        float y = 0; bool ok = followRoute(Vec3(22.0f, 3.4f, 3.0f), Vec3(36.0f, 3.4f, -10.0f), 1.2f, &y);
        snprintf(buf, sizeof buf, "reached=%d y=%.2f", (int)ok, y);
        report("upper floor: guest room to master bedroom on foot (doors, corridor)", ok && std::fabs(y - 3.4f) < 0.08f, buf);
    }
    {   // pool wading slows the walker (steady-state speed over the last 30 of 90 ticks)
        auto run = [&](Vec3 st, float yaw) {
            freshPlayer(st, yaw); g.keys['W'] = true; Vec3 mid;
            for (int i = 0; i < 90; i++) { g.updatePlayer(DT); if (i == 59) mid = g.player.pos; }
            g.keys['W'] = false; return flat(g.player.pos, mid); };
        float dOut = run(Vec3(-16.5f, 0, -0.5f), -1.5707963f);
        float dIn = run(Vec3(-8.8f, 0, 2.0f), -1.5707963f);
        const WaterPlane* w = g.trav.waterAt(Vec3(0, 0.0f, 0));
        snprintf(buf, sizeof buf, "last 30 ticks: deck %.2f m, pool %.2f m, waterAt centre=%d", dOut, dIn, (int)(w != nullptr));
        report("pool wading is slower than the deck and the volume is detected", w != nullptr && dIn < dOut * 0.85f, buf);
    }
    {   // safety
        freshPlayer(D.teamA[0], 0);
        for (int i = 0; i < 120; i++) g.updatePlayer(DT);
        bool alive = g.state == ST_PLAY && g.player.health >= 100.0f;
        freshPlayer(Vec3(0, 0, -38.0f), 0);
        g.player.pos = Vec3(0.0f, 0.0f, -38.0f);
        for (int i = 0; i < 30; i++) g.updatePlayer(DT);
        bool outside = g.state == ST_DEAD || g.player.health <= 0.0f || g.trav.lastCause == "FELL";
        snprintf(buf, sizeof buf, "spawn alive=%d, beyond the sea wall kills=%d", (int)alive, (int)outside);
        report("spawn is safe, the volume beyond the sea wall kills (FELL)", alive && outside, buf);
        g.state = ST_PLAY;
    }

    // ---- 7 frame-time proxy against the night depot
    {
        g.mapIndex = MAP_NIGHT; g.buildLevel();
        int nightCol = (int)g.colliders.size();
        int nightTris = lastNightTriangles();
        g.mapIndex = M; g.buildLevel();
        int col = (int)g.colliders.size(), tris = g_raidStats.indices / 3;
        snprintf(buf, sizeof buf, "raid: colliders %d tris %d verts %d draw calls %d | night depot: colliders %d tris %d", col, tris, g_raidStats.verts, g_raidStats.drawCalls, nightCol, nightTris);
        logLine("[raidtest] perf proxy: %s", buf);
        report("frame-time proxy: colliders within 1.5x, triangles at or under the night depot, one draw per material", col <= nightCol * 3 / 2 && (nightTris < 0 || tris <= nightTris) && g_raidStats.drawCalls <= MAT_COUNT, buf);
    }
    g.mapIndex = MAP_STREET; g.buildLevel();
    logLine("[raidtest] %d passed, %d failed", g_pass, g_fail);
    return g_fail;
}
