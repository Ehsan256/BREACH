// SHIPMENT - SOURCE: map-specific validation, called from --maptest (level_maptest.cpp)
// and from the standalone --shipment-source-test switch.
//
// This map is imported third-party brush work, not a procedurally authored arena:
// tools/import_shipment.js turns the Radiant source into triangles plus one AABB
// per brush. The generic PvP layout checks project every route onto a single floor
// and expect LevelKit stair metadata and three authored domination points, none of
// which an imported layout can provide (it is a walled container yard with no DOM
// mode). Mirroring the Pool Day precedent, the imported map is validated against
// its own real, multi-height collision hull instead.
#include <vector>
#include <string>
#include <set>
#include <deque>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#define private public
#include "game.h"
#undef private
#include "level_shipment_source.h"
#include "level_kit.h"
#include "pvp.h"

namespace {
struct Sheet {
    int pass = 0, fail = 0;
    void check(const char* name, bool ok, const std::string& detail = std::string()) {
        (ok ? pass : fail)++;
        if (detail.empty()) logLine("[shipment-source] %s  %s", ok ? "PASS" : "FAIL", name);
        else logLine("[shipment-source] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail.c_str());
    }
};

// Coarse 1 m walk grid over the playable area, built from the engine's own
// capsule test so the route count measures the collision hull the bots use.
struct WalkGrid {
    const MapBounds* B = nullptr;
    int NX = 0, NZ = 0;
    std::vector<char> blk;
    int cellX(float x) const { return std::max(0, std::min(NX - 1, (int)std::floor(x - B->minX))); }
    int cellZ(float z) const { return std::max(0, std::min(NZ - 1, (int)std::floor(z - B->minZ))); }
    void build(Game& g, const MapBounds& b, float y) {
        B = &b;
        NX = (int)std::ceil(b.maxX - b.minX);
        NZ = (int)std::ceil(b.maxZ - b.minZ);
        blk.assign((size_t)NX * NZ, 0);
        for (int cz = 0; cz < NZ; cz++) for (int cx = 0; cx < NX; cx++)
            blk[(size_t)cz * NX + cx] = g.circleBlocked(b.minX + cx + 0.5f, b.minZ + cz + 0.5f, y, 0.34f, 1.8f, 0.5f) ? 1 : 0;
    }
    std::vector<int> path(Vec3 a, Vec3 b, const std::vector<char>& extra) const {
        std::vector<int> prev((size_t)NX * NZ, -2), out;
        int s = cellZ(a.z) * NX + cellX(a.x), t = cellZ(b.z) * NX + cellX(b.x);
        std::deque<int> q;
        q.push_back(s);
        prev[s] = -1;
        while (!q.empty() && prev[t] == -2) {
            int c = q.front();
            q.pop_front();
            int cx = c % NX, cz = c / NX;
            const int dx[4] = { 1, -1, 0, 0 }, dz[4] = { 0, 0, 1, -1 };
            for (int d = 0; d < 4; d++) {
                int nx = cx + dx[d], nz = cz + dz[d];
                if (nx < 0 || nz < 0 || nx >= NX || nz >= NZ) continue;
                int ni = nz * NX + nx;
                if (prev[ni] != -2 || (blk[ni] && ni != t) || (!extra.empty() && extra[ni] && ni != t)) continue;
                prev[ni] = c;
                q.push_back(ni);
            }
        }
        if (prev[t] == -2) return out;
        for (int c = t; c != -1; c = prev[c]) out.push_back(c);
        std::reverse(out.begin(), out.end());
        return out;
    }
    // Count physically distinct corridors: block the middle of each route found
    // (radius `rad` cells) and search again.
    int routes(Vec3 a, Vec3 b, int maxR, int rad, float* firstLen) const {
        std::vector<char> extra((size_t)NX * NZ, 0);
        int found = 0;
        for (int r = 0; r < maxR; r++) {
            std::vector<int> p = path(a, b, extra);
            if (p.empty()) break;
            if (r == 0 && firstLen) *firstLen = (float)p.size();
            found++;
            for (size_t i = p.size() / 4; i < p.size() * 3 / 4; i++) {
                int cx = p[i] % NX, cz = p[i] / NX;
                for (int oz = -rad; oz <= rad; oz++) for (int ox = -rad; ox <= rad; ox++) {
                    int nx = cx + ox, nz = cz + oz;
                    if (nx >= 0 && nz >= 0 && nx < NX && nz < NZ) extra[(size_t)nz * NX + nx] = 1;
                }
            }
        }
        return found;
    }
};
}   // namespace

int runShipmentSourceTests(Game& g) {
    Sheet sheet;
    const MapDef* d = mapDefByKey("mp_shipment");
    sheet.check("registry keeps a stable appended map id", d && d->id == 29 && mapDef(d->id).key == d->key
                && d->build == shipmentSourceBuild, d ? std::to_string(d->id) : "missing");
    sheet.check("aliases resolve to the imported map", d && mapDefByKey("shipment_source") == d
                && mapDefByKey("mp-shipment") == d && mapDefByKey("mp_shipment_source") == d);
    const MapDef* clamp = mapDefByKey("shipment");
    sheet.check("the original CLAMP YARD map is untouched", clamp && clamp != d && !strcmp(clamp->name, "CLAMP YARD")
                && mapDefByKey("shipment")->id != (d ? d->id : -1));
    sheet.check("optional map is hidden only while the import is absent", d && d->hidden == !shipmentSourceAssetsAvailable());
    sheet.check("imported world is installed for the dedicated test", shipmentSourceAssetsAvailable());
    if (!d || !shipmentSourceAssetsAvailable()) {
        logLine("[shipment-source] %d pass, %d fail", sheet.pass, sheet.fail);
        return sheet.fail;
    }

    const int oldMap = g.mapIndex;
    const PlayerState oldPlayer = g.player;
    const auto oldState = g.state;
    const auto oldMode = g.gameMode;
    const bool oldMute = g.mute;
    g.net.leave();
    g.pvpStop();
    g.mute = true;
    g.mapIndex = d->id;
    g.buildLevel();

    sheet.check("brush precision: AABB colliders imported", g.colliders.size() >= 400 && g.colliders.size() <= 520,
                std::to_string(g.colliders.size()) + " colliders");
    bool finite = true;
    for (const AABB& c : g.colliders)
        for (float v : { c.mn.x, c.mn.y, c.mn.z, c.mx.x, c.mx.y, c.mx.z })
            if (!std::isfinite(v) || c.mn.x > c.mx.x || c.mn.y > c.mx.y || c.mn.z > c.mx.z) finite = false;
    sheet.check("every collider is finite and well formed", finite);
    int containerTops = 0;
    for (const AABB& c : g.colliders) {
        float area = (c.mx.x - c.mn.x) * (c.mx.z - c.mn.z);
        if (c.mx.y > 2.5f && c.mn.y < 0.2f && area > 4.0f && area < 200.0f) containerTops++;
    }
    sheet.check("container shells provide full-height cover", containerTops >= 12,
                std::to_string(containerTops) + " boxes over 2.5 m");

    sheet.check("playable bounds follow the authored arena", g.bounds.minX == d->bounds.minX - 1.0f
                && g.bounds.maxX == d->bounds.maxX + 1.0f && g.bounds.minZ == d->bounds.minZ - 1.0f
                && g.bounds.maxZ == d->bounds.maxZ + 1.0f);

    // --- authored spawns
    const bool counts = d->teamA.size() == 8 && d->teamB.size() == 8 && d->ffaSpawns.size() == 8;
    sheet.check("eight authored starts per team and for free-for-all", counts,
                std::to_string(d->teamA.size()) + "/" + std::to_string(d->teamB.size()) + "/"
                + std::to_string(d->ffaSpawns.size()));
    sheet.check("map settings install the authored spawns", length(g.playerSpawn - d->playerSpawn) < 1.0e-4f
                && length(g.spawnPoints[0] - d->teamA[0]) < 1.0e-4f && length(g.spawnPoints[1] - d->teamB[0]) < 1.0e-4f
                && g.enemySpawnCount == (int)d->ffaSpawns.size(),
                std::to_string(g.enemySpawnCount) + " enemy spawns");

    int nearPlayer = 0;
    for (const Vec3& p : d->ffaSpawns) {
        Vec3 delta = p - d->playerSpawn;
        if (std::sqrt(delta.x * delta.x + delta.z * delta.z) < 8.0f) nearPlayer++;
    }
    sheet.check("no free-for-all start begins on top of the player", nearPlayer == 0, std::to_string(nearPlayer) + " near player");

    const PvpRules* rules = pvpRulesForMap(d->id);
    std::string error;
    sheet.check("native spawn rules validate", rules && pvpValidateRules(*rules, error));
    if (!error.empty()) logLine("[shipment-source] rules: %s", error.c_str());
    sheet.check("team deathmatch, free-for-all, kill confirmed and knives available",
                rules && rules->supports(PVP_TDM) && rules->supports(PVP_FFA) && rules->supports(PVP_KC)
                && rules->supports(PVP_KNIVES));
    sheet.check("modes needing authored objectives stay unavailable",
                rules && !rules->supports(PVP_DOM) && !rules->supports(PVP_SND) && !rules->supports(PVP_HP));

    // --- spawns stand, reach the floor and the nav graph
    std::vector<Vec3> all = d->teamA;
    all.insert(all.end(), d->teamB.begin(), d->teamB.end());
    all.insert(all.end(), d->ffaSpawns.begin(), d->ffaSpawns.end());
    all.push_back(d->playerSpawn);
    int blocked = 0, floating = 0, unreachable = 0;
    for (const Vec3& p : all) {
        blocked += g.circleBlocked(p.x, p.z, p.y, 0.34f, 1.8f, 0.5f) ? 1 : 0;
        floating += std::fabs(g.groundHeightAt(p.x, p.z, 0.34f, p.y) - p.y) > 0.06f ? 1 : 0;
        std::vector<Vec3> route;
        const bool ok = g.nav.findPath(d->playerSpawn, p, route) && !g.nav.lastPathPartial();
        if (!ok) {
            unreachable++;
            logLine("[shipment-source] unreachable start %.2f %.2f", p.x, p.z);
        }
    }
    sheet.check("every start stands clear of the collision hull", blocked == 0, std::to_string(blocked) + " blocked");
    sheet.check("every start's feet sit on the yard floor", floating == 0, std::to_string(floating) + " floating");
    sheet.check("every start is reachable from the player start", unreachable == 0, std::to_string(unreachable) + " unreachable");
    sheet.check("navigation covers the container yard", g.nav.nodeCount() > 3000, std::to_string(g.nav.nodeCount()) + " nodes");

    int visiblePairs = 0;
    for (const Vec3& a : d->teamA)
        for (const Vec3& b : d->teamB)
            visiblePairs += g.lineOfSight(a + Vec3(0, 1.6f, 0), b + Vec3(0, 1.6f, 0)) ? 1 : 0;
    sheet.check("no team A start sees a team B start", visiblePairs == 0, std::to_string(visiblePairs) + " visible pairs");

    // --- the container lanes: two independent corridors and no enormous detour
    WalkGrid grid;
    grid.build(g, d->bounds, d->teamA[0].y);
    float shortest = 0;
    const int corridors = grid.routes(d->teamA[0], d->teamB[0], 5, 2, &shortest);
    Vec3 straight = d->teamB[0] - d->teamA[0];
    const float distance = std::sqrt(straight.x * straight.x + straight.z * straight.z);
    sheet.check("both halves connect through at least two independent lanes", corridors >= 2,
                std::to_string(corridors) + " lanes, shortest " + std::to_string((int)shortest) + " cells");
    sheet.check("no lane is a forced detour around the whole yard", shortest > 0 && shortest <= distance * 1.6f,
                std::to_string(shortest) + " cells for " + std::to_string(distance) + " m straight");

    // --- the yard is a closed box: walls stop sight and bullets
    int enclosed = 0;
    const Vec3 eye(d->teamA[0].x, 1.6f, d->playerSpawn.z);
    const Vec3 dirs[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (int i = 0; i < 4; i++) {
        float t = 0;
        Vec3 n;
        if (g.rayWorld(eye, dirs[i], 40.0f, t, n) && t > 1.0f) enclosed++;
    }
    sheet.check("perimeter walls enclose the yard on all four sides", enclosed == 4, std::to_string(enclosed) + "/4 walls");

    // Ballistic triangles must agree with the AABB collision for the arena wall.
    float hull = 0, mesh = 0;
    Vec3 normal;
    const Vec3 shot(d->playerSpawn.x, 1.6f, d->playerSpawn.z);
    const bool hitHull = g.rayWorld(shot, { 0, 0, -1 }, 40.0f, hull, normal);
    const bool hitMesh = g.rayBallistic(shot, { 0, 0, -1 }, 40.0f, mesh, normal);
    sheet.check("rendered wall and its collision hull line up", hitHull && hitMesh && std::fabs(hull - mesh) < 0.75f,
                "hull " + std::to_string(hull) + " mesh " + std::to_string(mesh));

    // --- a standing player can actually walk the map (not just pathfind it)
    {
        std::vector<Vec3> route;
        bool ok = g.nav.findPath(d->teamA[0], d->teamB[0], route) && !g.nav.lastPathPartial() && !route.empty();
        Vec3 p = d->teamA[0];
        for (size_t w = 0; ok && w < route.size(); w++) {
            const Vec3 target = route[w];
            for (int step = 0; step < 1500; step++) {
                Vec3 delta = target - p;
                delta.y = 0;
                const float dist = length(delta);
                if (dist < 0.045f) break;
                const Vec3 before = p;
                g.moveCircle(p, 0.34f, delta * (std::min(0.06f, dist) / dist), 1.8f);
                p.y = g.groundHeightAt(p.x, p.z, 0.34f, p.y);
                if (length(p - before) < 0.00001f) { ok = false; break; }
            }
            if (length(p - target) > 0.3f) ok = false;
        }
        if (length(p - d->teamB[0]) > 1.2f) ok = false;
        sheet.check("a standing player crosses from ALPHA to BRAVO without teleporting", ok,
                    "ended at " + std::to_string(p.x) + " " + std::to_string(p.z));
    }

    // --- rebuilding is deterministic and switching away clears the import
    const size_t firstCount = g.colliders.size();
    g.buildLevel();
    sheet.check("rebuilding the map is deterministic", g.colliders.size() == firstCount
                && length(g.playerSpawn - d->playerSpawn) < 1.0e-4f, std::to_string(g.colliders.size()) + " colliders");
    g.mapIndex = MAP_STREET;
    g.buildLevel();
    sheet.check("switching to a native map clears the imported colliders", g.colliders.size() != firstCount);

    g.player = oldPlayer;
    g.gameMode = oldMode;
    g.state = oldState;
    g.mute = oldMute;
    if (oldMap != MAP_STREET) {
        g.mapIndex = oldMap;
        g.buildLevel();
    }
    logLine("[shipment-source] %d pass, %d fail", sheet.pass, sheet.fail);
    return sheet.fail;
}
