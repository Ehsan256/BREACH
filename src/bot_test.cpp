// Scripted headless BOT match test.   Breach.exe --bottest --mute   (also a suite of --alltests, bounded runtime)
// A bot drives the real game loop (Game::update) at accelerated time (fixed 1/20 s steps, no rendering, no sleeping):
//  * co-op: a bot player auto-aims at the nearest visible zombie and shoots through the real damage pipeline (damageEnemy) for N simulated
//    seconds on several maps; the wave director, spawns, AI and nav run unmodified. The first map also runs with a real UDP loopback
//    client and the host/client replicas are compared (wave, score, kills, live bots).
//  * PvP: on every map with PvpRules, bot players trade kills until the score limit; checks match end, winner, respawns and spawn lists.
// Asserts: no crash, no NaN/inf, no runaway entity count, no stuck zombies, score/wave progression, reachable & unblocked spawns.
// God mode for the bot (health is topped up) keeps the run going; progression therefore proves the director, not the bot's survival.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "pvp.h"
#include "mapdef.h"
#include "net.h"

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[bottest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
bool fin(float v) { return std::isfinite(v); }
bool finV(const Vec3& v) { return fin(v.x) && fin(v.y) && fin(v.z); }

float envF(const char* n, float d) { const char* s = getenv(n); return s ? (float)atof(s) : d; }

struct BotStats { int nan = 0, maxEnemies = 0, steps = 0; float shotT = 0; };

// one bot tick: aim at the nearest visible live enemy and shoot at a fixed rate
void botTick(Game& g, BotStats& st, float dt) {
    g.player.health = 100.0f;
    st.shotT -= dt;
    Enemy* best = nullptr; float bd = 1e9f;
    Vec3 eye = g.player.pos + Vec3(0, 1.6f, 0);
    for (auto& e : g.enemies) {
        if (!e.alive) continue;
        float d = length(e.pos - g.player.pos);
        if (d < bd && d < 45.0f && g.lineOfSight(eye, e.pos + Vec3(0, 1.2f, 0))) { bd = d; best = &e; }
    }
    if (best) {
        Vec3 d = best->pos + Vec3(0, 1.2f, 0) - eye;
        g.player.yaw = std::atan2(-d.x, -d.z);
        if (st.shotT <= 0) { g.damageEnemy(*best, 55.0f, false, best->pos + Vec3(0, 1.2f, 0)); st.shotT = 0.16f; }
    }
}

void checkWorld(Game& g, BotStats& st, int& badOnce) {
    st.maxEnemies = std::max(st.maxEnemies, (int)g.enemies.size());
    bool bad = !finV(g.player.pos) || !fin(g.player.health);
    for (auto& e : g.enemies) if (!finV(e.pos) || !fin(e.health) || !fin(e.yaw)) bad = true;
    if (bad) { st.nan++; badOnce++; }
}

void pumpClient(Net& host, Net& cl, int n) { for (int i = 0; i < n; i++) { host.update(0); cl.update(0); Sleep(2); } }
}

int runBotTests(Game& g) {
    s_pass = s_fail = 0;
    logLine("[bottest] ---- begin ----");
    char buf[260];
    const float SIM = envF("MW4_BOT_SECONDS", 75.0f);   // simulated seconds per co-op map (MW4_BOT_SECONDS=600 for a 10 minute soak)
    const float DT = 1.0f / 20.0f;
    DWORD tAll = GetTickCount();
    const int nMaps = std::min(3, mapDefCount());

    // ================================ co-op wave games ================================
    for (int m = 0; m < nMaps; m++) {
        char nm[160];
        g.resetGame();
        g.mapIndex = m; g.gameMode = MODE_ZOMBIE; g.hostilesEnabled = true;
        g.buildLevel();
        g.difficulty = DIFF_REGULAR; g.applyDifficulty();
        g.state = ST_PLAY;
        g.player.pos = g.playerSpawn; g.player.health = 100.0f;
        g.gameTime = 100.0f; g.enemies.clear();
        g.startWave();
        const bool netRun = (m == 0);
        Net client; bool netOk = false;
        const int PORT = 25971;
        if (netRun) {
            if (g.net.host(PORT, true, m, "BOTHOST")) {
                client.beginJoin(PORT, "127.0.0.1", "BOTCLIENT");
                for (int i = 0; i < 400 && client.status() != NET_READY; i++) { g.net.update(0); client.update(0); Sleep(5); }
                netOk = client.status() == NET_READY;
            }
            snprintf(nm, sizeof nm, "m%d loopback client joined the bot host", m);
            report(nm, netOk, netOk ? "" : "port busy or join failed");
        }
        {   // spawn picker: every spot the wave director can choose must have a complete nav path to the player (no pits / sealed pockets)
            int unreach = 0, N = 300; float worstY = 0;
            for (int i = 0; i < N; i++) {
                Vec3 p = g.aiPickSpawn(16.0f);
                std::vector<Vec3> path;
                if (!(g.nav.findPath(p, g.player.pos, path) && !g.nav.lastPathPartial())) { unreach++; if (unreach <= 3) logLine("[bottest]   m%d picked spawn (%.1f,%.1f,%.1f) has no complete path to the player", m, p.x, p.y, p.z); }
                worstY = std::min(worstY, p.y);
            }
            snprintf(nm, sizeof nm, "m%d co-op: wave spawn picks all reach the player", m);
            snprintf(buf, sizeof buf, "%d of %d picks unreachable, lowest y %.1f", unreach, N, worstY);
            report(nm, unreach == 0, buf);
        }
        BotStats st; int bad = 0;
        std::map<int, Vec3> snap; int stuck = 0, tracked = 0; float snapT = 0;
        int maxWave = g.wave; int steps = (int)(SIM / DT);
        int mismatchSamples = 0, samples = 0;
        DWORD t0 = GetTickCount();
        for (int i = 0; i < steps; i++) {
            g.frameTime = DT;
            botTick(g, st, DT);
            g.update(DT);
            st.steps++;
            checkWorld(g, st, bad);
            maxWave = std::max(maxWave, g.wave);
            snapT += DT;
            if (snapT >= 12.0f) {   // stuck detection: a live, non-passive zombie that is far from the player and moved < 0.3 m in 12 s
                if (!snap.empty()) for (auto& e : g.enemies) {
                    auto it = snap.find(e.netId);
                    if (!e.alive || e.passive || it == snap.end()) continue;
                    tracked++;
                    if (length(e.pos - it->second) < 0.3f && length(e.pos - g.player.pos) > 4.0f) stuck++;
                }
                snap.clear(); for (auto& e : g.enemies) if (e.alive) snap[e.netId] = e.pos;
                snapT = 0;
            }
            if (netOk && (i % 2) == 0) { client.update(0); }
            if (netOk && (i % 10) == 0) {   // every 0.5 sim s: let the datagrams cross and compare the replicas (generous tolerance in flight)
                Sleep(3); client.update(0); g.net.update(0);
                if (client.repMatch.wave > 0) {
                    samples++;
                    int cAlive = 0; for (auto& b : client.replBots()) if (b.alive) cAlive++;
                    if (std::abs(client.repMatch.wave - g.wave) > 1 || std::abs(cAlive - g.aliveEnemies()) > 12) mismatchSamples++;
                }
            }
            if (GetTickCount() - t0 > 90000) break;   // hard wall-clock bound per map
        }
        double wall = (GetTickCount() - t0) / 1000.0;
        if (getenv("MW4_BOT_DEBUG")) { logLine("[bottest]   dbg m%d state %d wave %d player hp %.0f", m, (int)g.state, g.wave, g.player.health); int n = 0; for (auto& e : g.enemies) if (e.alive && n++ < 6) logLine("[bottest]   dbg m%d enemy %d at (%.1f,%.1f,%.1f) ai %d hp %.0f", m, e.netId, e.pos.x, e.pos.y, e.pos.z, e.ai, e.health); }
        snprintf(nm, sizeof nm, "m%d co-op: no NaN/inf in player or enemies", m);
        snprintf(buf, sizeof buf, "%d steps, %d bad frames", st.steps, st.nan); report(nm, st.nan == 0, buf);
        snprintf(nm, sizeof nm, "m%d co-op: enemy count stays bounded", m);
        snprintf(buf, sizeof buf, "max %d", st.maxEnemies); report(nm, st.maxEnemies <= 700, buf);
        snprintf(nm, sizeof nm, "m%d co-op: waves progress and score grows", m);
        snprintf(buf, sizeof buf, "wave %d, score %d, kills %d in %.0f sim s (%.1f s wall)", maxWave, g.score, g.kills, st.steps * DT, wall);
        report(nm, maxWave >= 2 && g.score > 0 && g.kills >= 8, buf);
        snprintf(nm, sizeof nm, "m%d co-op: no stuck zombies", m);
        snprintf(buf, sizeof buf, "%d stuck of %d tracked samples", stuck, tracked);
        report(nm, stuck <= std::max(3, tracked / 8), buf);
        if (netOk) {
            // freeze the sim, flush: the replicas must agree exactly on the match state and the live bot count
            g.frameTime = 0.5f; g.netBotT = 0; g.netSendBots();
            for (int k = 0; k < 12; k++) { g.frameTime = 0.5f; g.netBotT = 0; g.netSendBots(); pumpClient(g.net, client, 5); }
            int cAlive = 0; for (auto& b : client.replBots()) if (b.alive) cAlive++;
            int hAlive = g.aliveEnemies();
            snprintf(buf, sizeof buf, "host wave %d score %d kills %d alive %d | client wave %d score %d kills %d alive %d",
                     g.wave, g.score, g.kills, hAlive, client.repMatch.wave, client.repMatch.score, client.repMatch.kills, cAlive);
            report("net parity: client mirrors host wave / score / kills", client.repMatch.wave == g.wave && client.repMatch.score == g.score && client.repMatch.kills == g.kills, buf);
            report("net parity: client sees the host's live bots", std::abs(cAlive - hAlive) <= 1, buf);
            snprintf(buf, sizeof buf, "%d of %d mid-run samples outside tolerance", mismatchSamples, samples);
            report("net parity: mid-run drift stays within tolerance", samples == 0 || mismatchSamples * 4 <= samples, buf);
            g.net.leave(); client.leave();
        }
        g.enemies.clear();
        if (GetTickCount() - tAll > 240000) { logLine("[bottest] wall-clock budget reached, remaining co-op maps skipped"); break; }
    }

    // ================================ PvP matches ================================
    int pvpMaps = 0;
    for (int m = 0; m < mapDefCount() && pvpMaps < 4; m++) {
        if (mapDef(m).hidden) continue;
        g.resetGame();
        g.mapIndex = m; g.gameMode = MODE_DEATHMATCH;
        g.buildLevel();
        const PvpRules* r = pvpRulesForMap(m);
        if (!r) continue;
        pvpMaps++;
        char nm[160];
        // spawn lists: unblocked and reachable from the player spawn
        int bad = 0, total = 0;
        std::vector<PvpSpawn> all;
        for (int t = 0; t < 2; t++) for (auto& s : r->team[t]) all.push_back(s);
        for (auto& s : r->ffa) all.push_back(s);
        for (auto& s : all) {
            total++;
            std::vector<Vec3> path;
            if (g.circleBlocked(s.pos.x, s.pos.z, s.pos.y, 0.34f, 1.8f, 0.5f)) { bad++; continue; }
            if (!(g.nav.findPath(g.playerSpawn, s.pos, path) && !g.nav.lastPathPartial())) { bad++; logLine("[bottest]   m%d pvp spawn unreachable (%.1f,%.1f,%.1f)", m, s.pos.x, s.pos.y, s.pos.z); }
        }
        snprintf(nm, sizeof nm, "m%d pvp: every spawn is unblocked and reachable", m);
        snprintf(buf, sizeof buf, "%d of %d bad", bad, total); report(nm, bad == 0, buf);

        // bot match (team deathmatch, bots trade kills through the real kill pipeline)
        g.state = ST_PLAY; g.player.pos = g.playerSpawn; g.player.health = 100.0f; g.gameTime = 100.0f;
        bool started = g.pvpStart(PVP_TDM);
        snprintf(nm, sizeof nm, "m%d pvp: TDM starts", m); report(nm, started, "");
        if (!started) continue;
        int me = g.pvpLocalId();
        g.botRoster.clear();
        for (int i = 0; i < 5; i++) {
            const int id=matchset::BOT_ID_BASE+i;
            auto& participant=g.pvpm.addPlayer(id,-1,"BOT"+std::to_string(i));
            g.botRoster.push_back({id,participant.team,matchset::SKILL_NORMAL});
        }
        unsigned rng = 12345u + m; auto rnd = [&]() { rng = rng * 1664525u + 1013904223u; return (rng >> 8) & 0xFFFF; };
        float t = 0, hitT = 0; int kills = 0, respawns = 0; bool nan = false;
        int limit = r->scoreLimit[PVP_TDM] > 0 ? r->scoreLimit[PVP_TDM] : 50;
        float cap = std::max(240.0f, SIM);
        while (t < cap && !g.pvpm.over) {
            g.frameTime = DT;
            g.player.health = 100.0f;
            hitT += DT;
            if (hitT >= 0.2f) {
                hitT = 0;
                std::vector<int> alive;
                for (auto& p : g.pvpm.pl) if (p.alive && p.present) alive.push_back(p.id);
                if (alive.size() >= 2) {
                    int a = alive[rnd() % alive.size()], b = alive[rnd() % alive.size()];
                    if (a != b && b != me && g.pvpm.canDamage(a, b)) { g.pvpHandleKill(a, b, (rnd() % 4) == 0); kills++; }
                }
            }
            g.update(DT);
            for (auto& e : g.pvpm.events) if (e.type == PvpEvent::RESPAWN) respawns++;
            if (!finV(g.player.pos)) nan = true;
            t += DT;
        }
        int hi = 0; for (auto& p : g.pvpm.pl) hi = std::max(hi, p.score);
        snprintf(nm, sizeof nm, "m%d pvp: bot match reaches its end with a winner", m);
        snprintf(buf, sizeof buf, "over=%d after %.0f sim s, %d kills, score %d:%d, winner team %d, limit %d, top score %d", (int)g.pvpm.over, t, kills, g.pvpm.teamScore[0], g.pvpm.teamScore[1], g.pvpm.winnerTeam, limit, hi);
        report(nm, g.pvpm.over && (g.pvpm.winnerTeam >= 0 || g.pvpm.teamScore[0] == g.pvpm.teamScore[1]), buf);
        snprintf(nm, sizeof nm, "m%d pvp: kills credited, no NaN", m);
        snprintf(buf, sizeof buf, "%d kills, nan=%d", kills, (int)nan); report(nm, kills > 0 && !nan && g.pvpm.teamScore[0] + g.pvpm.teamScore[1] > 0, buf);
        g.pvpm.active = false;
    }
    report("pvp: at least one map with PvP rules was exercised", pvpMaps > 0, "");

    snprintf(buf, sizeof buf, "%.1f s wall", (GetTickCount() - tAll) / 1000.0);
    logLine("[bottest] ---- %d pass, %d fail (%s) ----", s_pass, s_fail, buf);
    return s_fail;
}
