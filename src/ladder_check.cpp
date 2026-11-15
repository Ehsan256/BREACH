// ladder_check.cpp - every registered ladder must connect two nav-reachable surfaces (called from --maptest).
//   foot: ladder base point (0.55 m out from the wall) reachable on foot from the player spawn,
//   top : landing behind the lip probes onto the nav graph at ~ladder top height (so zombies / bots can walk on from the roof).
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
#include "mapdef.h"
#include "level_pool.h"
#include "settings.h"

static Vec3 ladFwd(int d) { return d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1); }

int runLadderChecks(Game& g) {
    int fails = 0, total = 0;
    for (int m = 0; m < mapDefCount(); m++) {
        if(m==poolMapId()&&!poolAssetsAvailable())continue;
        g.mapIndex = m; g.buildLevel();
        int bad = 0, n = (int)g.trav.ladders.size();
        for (int i = 0; i < n; i++) {
            const Ladder& L = g.trav.ladders[i];
            Vec3 f = ladFwd(L.dir);
            Vec3 foot(L.pos.x - f.x * 0.55f, L.pos.y, L.pos.z - f.z * 0.55f);
            Vec3 land = L.pos + f * (L.lip + 0.55f); land.y = L.top;
            std::vector<Vec3> p; Vec3 pt;
            bool footOk = g.nav.findPath(g.playerSpawn, foot, p) && !g.nav.lastPathPartial();
            if (g.trav.waterAt(Vec3(foot.x, foot.y + 0.3f, foot.z))) footOk = true;      // starts in the water (swim in, climb out)
            else if (L.pos.y > 0.5f) footOk = g.nav.probe(foot, pt);   // mid-level ladders start on an upper deck: just on the graph
            bool topOk = g.nav.probe(land, pt) && std::fabs(pt.y - L.top) < 0.7f;
            // physical climb: stand at the foot facing the wall, hold FORWARD, expect to end up standing on the top surface
            bool climbOk = true;
            {
                std::memset(g.keys, 0, sizeof(g.keys)); std::memset(g.pressed, 0, sizeof(g.pressed));
                g.enemies.clear(); g.player = PlayerState(); g.player.health = 100; g.state = ST_PLAY; g.trav.onLadder = -1;
                g.player.pos = Vec3(foot.x, L.pos.y, foot.z); g.player.onGround = true; g.player.yaw = std::atan2(-f.x, -f.z);
                g.keys[g_set.key[ACT_FORWARD]] = true;
                for (int fr = 0; fr < 60 * 25; fr++) { if (getenv("MW4_LADDBG") && fr % 10 == 0 && fr <= 400) logLine("[maptest]     climb f=%d y=%.2f onLadder=%d x=%.2f z=%.2f vy=%.2f", fr, g.player.pos.y, g.trav.onLadder, g.player.pos.x, g.player.pos.z, g.player.vel.y); g.updatePlayer(1.0f / 60.0f); std::memset(g.pressed, 0, sizeof(g.pressed)); if (g.trav.onLadder < 0 && g.player.mantleT <= 0 && g.player.pos.y > L.top - 0.3f) break; }
                g.keys[g_set.key[ACT_FORWARD]] = false;          // let go: holding W on the roof would walk on and take another ladder's top mount
                for (int fr = 0; fr < 60; fr++) { g.updatePlayer(1.0f / 60.0f); std::memset(g.pressed, 0, sizeof(g.pressed)); }
                climbOk = g.trav.onLadder < 0 && std::fabs(g.player.pos.y - L.top) < 0.15f && g.player.onGround;
                if (!climbOk) logLine("[maptest]   m%d ladder#%d climb ended y=%.2f (top %.2f) onLadder=%d ground=%d", m, i, g.player.pos.y, L.top, g.trav.onLadder, (int)g.player.onGround);
            }
            if (!climbOk) topOk = false;
            if (!footOk || !topOk) { bad++; logLine("[maptest]   m%d ladder#%d at (%.1f,%.1f) foot=%d top=%d", m, i, L.pos.x, L.pos.z, (int)footOk, (int)topOk); }
        }
        total += n;
        if (n) {
            logLine("[maptest] %s m%d ladders connect nav surfaces (%d ladders, %d bad)", bad ? "FAIL" : "PASS", m, n, bad);
            fails += bad ? 1 : 0;
        }
    }
    logLine("[maptest] %s ladder nav check (%d ladders total)", fails ? "FAIL" : "PASS", total);
    return fails;
}
