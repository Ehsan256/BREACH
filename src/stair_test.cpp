// Headless stair / landing test.   Breach.exe --stairtest --mute   (results go to mw4.log, exit code = number of failures)
// Builds every map, then for every flight registered by LevelKit::stairs (g_stairRecs) checks:
//  1 walk foot -> landing in 6 s, ends on the upper floor (+-0.05) and grounded
//  2 a 1 x 1 m footprint at the landing centre is free of colliders above the floor
//  3 nav.findPath(foot, landing) succeeds and is not partial
//  4 nothing above 2.1 m headroom over the landing and every tread
//  5 a zombie (aiMoveTo + nav, 5 m/s) walks from the street (6 m / 12 m before the flight, or the chain's ground flight, or the player spawn) to the landing;
//    passes within 15 s, a log note flags arrivals slower than the 10 s target (the street side of a building is often not its door side)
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
#define private public       // the test reads Game internals (colliders, nav, keys) without touching game.h
#include "game.h"
#undef private
#include "level_kit.h"

namespace {
int g_pass = 0, g_fail = 0;
void report(const char* name, bool ok, const char* detail) {
    if (ok) g_pass++; else g_fail++;
    logLine("[stairtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
const float DT = 1.0f / 60.0f;
float flatDist(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }
Vec3 alongOf(int dir) { return dir == 0 ? Vec3(1, 0, 0) : dir == 1 ? Vec3(-1, 0, 0) : dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }
}

int runStairTests(Game& g) {
    g_pass = g_fail = 0;
    logLine("[stairtest] ---- begin ----");
    char nm[200], buf[260];
    if (getenv("STAIR_AI")) g.aiDebug = true;
    int flights = 0;
    for (int m = 0; m < MAP_COUNT; m++) {
        g.mapIndex = m;
        g.buildLevel();
        std::vector<StairRec> recs = g_stairRecs;
        logLine("[stairtest] map %d: %d flights, %d colliders", m, (int)recs.size(), (int)g.colliders.size());
        for (size_t i = 0; i < recs.size(); i++) {
            const StairRec& r = recs[i];
            flights++;
            Vec3 along = alongOf(r.dir);
            float topY = r.foot.y + r.rise;
            float lenL = r.landing > 0.01f ? r.landing : 0.6f;
            Vec3 lc = r.foot + along * (r.run + lenL * 0.5f);      // landing centre (xz)
            Vec3 goal(lc.x, topY, lc.z);
            char tag[100];
            snprintf(tag, sizeof tag, "m%d f%d (%.1f,%.1f,%.1f) d%d", m, (int)i, r.foot.x, r.foot.y, r.foot.z, r.dir);

            // approach point: up to 0.8 m before the first step, else from the side (flights can start against a wall line);
            // the hull must fit there. The walker steers at the first step, then at the landing centre.
            Vec3 appr = r.foot - along * 0.8f;
            float apprY = r.foot.y;
            {
                Vec3 c[5];
                int nc = 0;
                for (float back : {0.8f, 0.6f, 0.4f, 0.2f}) c[nc++] = r.foot - along * back;
                bool fit = false;
                for (int k = 0; k < nc && !fit; k++) { appr = c[k]; fit = !g.circleBlocked(appr.x, appr.z, r.foot.y, 0.34f, 1.8f, 0.5f); }
                if (!fit) {                                  // flight starts against a wall line: stand on the first step (entry is covered by checks 3 and 5)
                    appr = r.foot + along * 0.45f;
                    apprY = r.foot.y + r.rise / r.steps * (r.steps >= 2 ? 2 : 1);
                }
            }
            // ---- 1 walk
            {
                g.player = PlayerState();
                g.player.pos = Vec3(appr.x, apprY, appr.z);
                std::memset(g.keys, 0, sizeof(g.keys));
                g.state = ST_PLAY;
                g.mouseDX = g.mouseDY = 0;
                g.keys['W'] = true;
                int ticks = 0; bool reached = false;
                for (; ticks < 360; ticks++) {
                    Vec3 d0 = g.player.pos - r.foot;
                    float prog = d0.x * along.x + d0.z * along.z;
                    Vec3 tgt = prog < r.run - 0.2f ? r.foot + along * (std::max(prog, 0.0f) + 0.7f) : lc;     // aim along the flight centre line
                    g.player.yaw = std::atan2(-(tgt.x - g.player.pos.x), -(tgt.z - g.player.pos.z));
                    g.updatePlayer(DT);
                    if (getenv("STAIR_DBG") && (ticks % 15) == 0 && atoi(getenv("STAIR_DBG")) == m * 100 + (int)i) logLine("   dbg t%d pos (%.2f,%.2f,%.2f) tgt (%.2f,%.2f)", ticks, g.player.pos.x, g.player.pos.y, g.player.pos.z, tgt.x, tgt.z);
                    Vec3 d = g.player.pos - r.foot;
                    if (d.x * along.x + d.z * along.z >= r.run + lenL * 0.5f - 0.15f) { reached = true; break; }
                }
                g.keys['W'] = false;
                for (int k = 0; k < 40; k++) g.updatePlayer(DT);
                float dy = g.player.pos.y - topY;
                snprintf(buf, sizeof buf, "t=%.1fs endY %.3f want %.3f ground=%d reached=%d from (%.2f,%.2f) end (%.2f,%.2f)", ticks * DT, g.player.pos.y, topY, (int)g.player.onGround, (int)reached, appr.x, appr.z, g.player.pos.x, g.player.pos.z);
                snprintf(nm, sizeof nm, "1 walk %s", tag);
                report(nm, reached && std::fabs(dy) <= 0.05f && g.player.onGround, buf);
            }
            // ---- 2 footprint
            {
                int hit = -1;
                for (size_t c = 0; c < g.colliders.size(); c++) {
                    const AABB& b = g.colliders[c];
                    if (b.mx.x <= lc.x - 0.5f || b.mn.x >= lc.x + 0.5f || b.mx.z <= lc.z - 0.5f || b.mn.z >= lc.z + 0.5f) continue;
                    if (b.mx.y <= topY + 0.06f || b.mn.y >= topY + 1.8f) continue;
                    hit = (int)c; break;
                }
                if (hit >= 0) { const AABB& b = g.colliders[hit]; snprintf(buf, sizeof buf, "blocked by box (%.2f,%.2f,%.2f)-(%.2f,%.2f,%.2f)", b.mn.x, b.mn.y, b.mn.z, b.mx.x, b.mx.y, b.mx.z); }
                else snprintf(buf, sizeof buf, "free");
                snprintf(nm, sizeof nm, "2 footprint %s", tag);
                report(nm, hit < 0, buf);
            }
            // ---- 3 nav
            {
                std::vector<Vec3> path;
                Vec3 from = appr; from.y = apprY;
                bool ok = g.nav.findPath(from, goal, path);
                bool partial = g.nav.lastPathPartial();
                bool endOk = ok && !path.empty() && flatDist(path.back(), goal) < 1.0f && std::fabs(path.back().y - topY) < 0.6f;
                snprintf(buf, sizeof buf, "found=%d partial=%d pts=%d endOk=%d last (%.2f,%.2f,y%.2f) goal (%.2f,%.2f,y%.2f)", (int)ok, (int)partial, (int)path.size(), (int)endOk, path.empty() ? 0.f : path.back().x, path.empty() ? 0.f : path.back().z, path.empty() ? 0.f : path.back().y, goal.x, goal.z, goal.y);
                snprintf(nm, sizeof nm, "3 nav %s", tag);
                report(nm, ok && !partial && endOk, buf);
            }
            // ---- 4 headroom
            {
                float minHead = 99.0f; Vec3 n;
                for (int k = 1; k <= r.steps + 1; k++) {
                    Vec3 p;
                    if (k <= r.steps) { p = r.foot + along * (r.tread * (k - 0.5f)); p.y = r.foot.y + r.rise / r.steps * k; }
                    else { p = lc; p.y = topY; }
                    float t = 0;
                    if (g.rayWorld(Vec3(p.x, p.y + 0.05f, p.z), Vec3(0, 1, 0), 2.05f, t, n)) minHead = std::min(minHead, t + 0.05f);
                }
                snprintf(buf, sizeof buf, minHead > 90 ? "clear >= 2.1" : "lowest ceiling %.2f m", minHead);
                snprintf(nm, sizeof nm, "4 headroom %s", tag);
                report(nm, minHead > 90.0f, buf);
            }
            // ---- 5 zombie from the street: candidates = 6 m before the flight (or before the chain's ground flight), 12 m before, the player spawn
            {
                Vec3 sa = r.foot - along * 6.0f, sb = r.foot - along * 12.0f; sa.y = sb.y = 0;
                if (r.foot.y > 0.05f) {
                    sa.y = sb.y = r.foot.y;              // an upper flight with no ground flight in its chain (ship deck): start on its own level
                    float best = 1e9f;
                    for (const StairRec& q : recs) {
                        if (q.foot.y > 0.05f) continue;
                        float d = flatDist(q.foot, r.foot);
                        if (d < best && d < 14.0f) { best = d; sa = q.foot - alongOf(q.dir) * 6.0f; sb = q.foot - alongOf(q.dir) * 12.0f; sa.y = sb.y = 0; }
                    }
                }
                Vec3 cands[3] = { sa, sb, g.playerSpawn };
                float tEnd = -1.0f, endD = 0, endY = 0; int used = -1;
                for (int ci = 0; ci < 3 && tEnd < 0.0f; ci++) {
                    Vec3 sp;
                    if (!g.nav.nearestFree(cands[ci], sp)) continue;
                    g.enemies.clear();
                    Enemy z = g.makeZombie(ZK_SHAMBLER, sp);
                    z.pos = sp; z.passive = false;
                    for (int t = 0; t < 900; t++) {
                        g.gameTime += DT;
                        bool arrived = g.aiMoveTo(z, goal, 5.0f, DT, 0.8f);
                        g.settleOnGround(z.pos, 0.34f, DT);
                        if (getenv("STAIR_DBGZ") && (t % 30) == 0 && atoi(getenv("STAIR_DBGZ")) == m * 100 + (int)i) logLine("   zdbg c%d t%d pos (%.2f,%.2f,%.2f) pathIdx %d/%d", ci, t, z.pos.x, z.pos.y, z.pos.z, z.pathIdx, (int)z.path.size());
                        if (arrived && std::fabs(z.pos.y - topY) < 0.6f) { tEnd = t * DT; used = ci; break; }
                    }
                    endY = z.pos.y; endD = flatDist(z.pos, goal);
                    if (tEnd < 0.0f) { std::vector<Vec3> pp; bool fo = g.nav.findPath(sp, goal, pp); logLine("   nav from cand: found=%d partial=%d pts=%d last (%.1f,%.1f,y%.1f)", (int)fo, (int)g.nav.lastPathPartial(), (int)pp.size(), pp.empty()?0.f:pp.back().x, pp.empty()?0.f:pp.back().z, pp.empty()?0.f:pp.back().y); }
                    if (tEnd < 0.0f) logLine("   cand %d start (%.1f,%.1f,y%.1f) end (%.1f,%.1f,y%.2f) plans %d stuck %d", ci, sp.x, sp.z, sp.y, z.pos.x, z.pos.z, z.pos.y, z.plans, z.stuckCount);
                }
                snprintf(buf, sizeof buf, "start#%d arrive=%.1fs endY %.2f want %.2f, %.1f m from goal", used, tEnd, endY, topY, endD);
                snprintf(nm, sizeof nm, "5 zombie %s", tag);
                if (tEnd > 10.0f) logLine("[stairtest] NOTE  zombie route %s took %.1fs (> 10 s target)", tag, tEnd);
                report(nm, tEnd >= 0.0f, buf);
            }
        }
    }
    logLine("[stairtest] %d flights, %d passed, %d failed", flights, g_pass, g_fail);
    return g_fail;
}
