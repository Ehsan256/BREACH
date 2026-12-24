// Headless PvP tests.   Breach.exe --pvptest --mute   (results in mw4.log, exit code = failures)
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public       // the test drives Game internals without touching game.h
#include "game.h"
#undef private
#include "pvp.h"
int runPvpLifecycleTests(Game&);
int runPvpHealthTests(Game&);

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[pvptest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

// synthetic arena: a wall along z = 0 spanning x in [-30, 30] blocks sight between the north (z > 0) and south (z < 0) halves
bool wallLos(const Vec3& a, const Vec3& b) {
    if ((a.z > 0) == (b.z > 0)) return true;
    float t = a.z / (a.z - b.z);
    float x = a.x + (b.x - a.x) * t;
    return std::fabs(x) > 30.0f;
}

PvpSpawn sp(float x, float z, float yaw = 0) { PvpSpawn s; s.pos = Vec3(x, 0, z); s.yaw = yaw; return s; }

// mirrored rules: team 0 in the west, team 1 in the east, points A / B / C along x
PvpRules makeRules() {
    PvpRules r;
    for (int i = 0; i < 6; i++) { r.team[0].push_back(sp(-40, -10 + i * 4)); r.team[1].push_back(sp(40, -10 + i * 4)); }
    for (int i = 0; i < 10; i++) r.ffa.push_back(sp(-36 + i * 8, (i % 2) ? 20 : -20));
    r.fallback.push_back(sp(-38, 30)); r.fallback.push_back(sp(38, -30));
    PvpPoint a, b, c;
    a.pos = Vec3(-18, 0, 0); a.name = 'A'; b.pos = Vec3(0, 0, 0); b.name = 'B'; c.pos = Vec3(18, 0, 0); c.name = 'C';
    r.points = { a, b, c };
    r.scoreLimit[PVP_TDM] = 5; r.scoreLimit[PVP_FFA] = 4; r.scoreLimit[PVP_DOM] = 10;
    r.timeLimit[PVP_TDM] = r.timeLimit[PVP_FFA] = r.timeLimit[PVP_DOM] = 60;
    return r;
}
}

int runPvpTests(Game& g) {
    s_pass = s_fail = 0;
    logLine("[pvptest] ---- begin ----");
    char buf[240];

    // ---- registry: the five shipped maps have no PvP data, so they behave exactly as before
    {
        bool none = true;
        for (int m = 0; m < 5; m++) if (pvpRulesForMap(m)) none = false;
        report("the five existing maps register no PvpRules (pvpOn stays false)", none && !g.pvpOn());
        PvpRules r = makeRules();
        pvpRegisterRules(99, r);
        bool got = pvpRulesForMap(99) && pvpRulesForMap(99)->supports(PVP_DOM) && pvpRulesForMap(99)->points.size() == 3;
        pvpClearRules(99);
        report("rules register / look up / clear by map index", got && !pvpRulesForMap(99));
        PvpRules two = makeRules(); two.points.pop_back();
        report("domination is only offered with exactly three points", !two.supports(PVP_DOM) && two.supports(PVP_TDM) && two.supports(PVP_FFA));
    }

    // ---- rules validation (mirrored travel times)
    {
        PvpRules r = makeRules();
        std::string err;
        bool ok = pvpValidateRules(r, err);
        report("mirrored rules validate", ok, err.c_str());
        PvpRules bad = makeRules(); bad.points[2].pos = Vec3(30, 0, 0);
        bool rej = !pvpValidateRules(bad, err);
        report("unmirrored A / C travel times are rejected", rej, err.c_str());
        PvpRules inSpawn = makeRules(); inSpawn.points[0].pos = Vec3(-34, 0, 0); inSpawn.points[2].pos = Vec3(34, 0, 0);
        report("a domination point inside a spawn safe zone is rejected", !pvpValidateRules(inSpawn, err), err.c_str());
        PvpRules few = makeRules(); few.team[0].resize(2);
        report("too few spawn candidates are rejected", !pvpValidateRules(few, err), err.c_str());
    }

    // ---- spawn scoring: never an enemy-LOS point while a safe one exists
    {
        PvpRules r = makeRules();
        // team 0 candidates: 3 north of the wall (visible to the enemy at (0, 25) over open ground), 3 south (hidden behind the wall)
        r.team[0].clear();
        r.team[0].push_back(sp(-10, 20)); r.team[0].push_back(sp(0, 15)); r.team[0].push_back(sp(12, 22));
        r.team[0].push_back(sp(-30, -20)); r.team[0].push_back(sp(-20, -25)); r.team[0].push_back(sp(-35, -10));
        std::vector<Vec3> enemies = { Vec3(0, 0, 25), Vec3(15, 0, 28) };
        PvpSpawnHistory h;
        int seenPicks = 0, picks = 0; std::set<int> distinct;
        for (int i = 0; i < 60; i++) {
            PvpSpawnResult s = pvpPickSpawn(r, PVP_TDM, 0, enemies, {}, wallLos, h);
            picks++;
            distinct.insert(s.index);
            for (auto& e : enemies)
                if (wallLos(s.spawn.pos + Vec3(0, 1.6f, 0), e + Vec3(0, 1.6f, 0))) seenPicks++;
        }
        snprintf(buf, sizeof(buf), "%d picks, %d in enemy LOS, %d distinct spawns used", picks, seenPicks, (int)distinct.size());
        report("spawn scoring never picks a point in enemy LOS when a safe one exists", seenPicks == 0, buf);
        bool onlySouth = true;
        for (int i : distinct) if (i < 3) onlySouth = false;
        report("only the hidden (south) candidates are used", onlySouth);
        report("rotation spreads the picks over the safe candidates", distinct.size() >= 2, buf);

        // danger radius: a candidate hidden behind the wall but 6 m from an enemy is rejected
        PvpRules d = makeRules(); d.team[0].clear(); d.team[0].push_back(sp(-30, -20)); d.team[0].push_back(sp(-25, -3)); d.team[0].insert(d.team[0].begin(), sp(-25, -5)); d.dangerRadius = 12;
        std::vector<Vec3> en2 = { Vec3(-25, 0, 5) };
        PvpSpawnHistory h2;
        PvpSpawnResult s2 = pvpPickSpawn(d, PVP_TDM, 0, en2, {}, wallLos, h2);
        report("candidates inside the danger radius (hidden but 10 m away) are rejected", s2.safe && s2.spawn.pos.z == -20, s2.note.c_str());

        // nothing safe: every primary point is seen, the fallback list has a hidden point -> used, and logged
        PvpRules f = makeRules(); f.team[0].clear();
        for (int i = 0; i < 4; i++) f.team[0].push_back(sp(-10 + i * 8, 20));
        f.fallback.clear(); f.fallback.push_back(sp(-38, 30)); f.fallback.push_back(sp(-30, -30));
        std::vector<Vec3> en3 = { Vec3(0, 0, 40) };
        PvpSpawnHistory h3;
        PvpSpawnResult s3 = pvpPickSpawn(f, PVP_TDM, 0, en3, {}, wallLos, h3);
        report("no safe candidate: falls back to a point out of fire and logs it",
               !s3.safe && s3.fallback && s3.spawn.pos.z < 0 && !s3.note.empty(), s3.note.c_str());

        // recent history: with equal scores the last used point is not repeated straight away
        PvpRules e = makeRules();
        PvpSpawnHistory h4;
        int last = -1, repeats = 0;
        for (int i = 0; i < 24; i++) {
            PvpSpawnResult q = pvpPickSpawn(e, PVP_FFA, 0, {}, {}, wallLos, h4);
            if (q.index == last) repeats++;
            last = q.index;
        }
        report("spawn history avoids immediate repeats", repeats == 0, "24 FFA picks, no enemies");
        // FFA list is used for FFA, team list for teams
        PvpSpawnHistory h5;
        PvpSpawnResult q1 = pvpPickSpawn(e, PVP_FFA, 0, {}, {}, wallLos, h5), q2 = pvpPickSpawn(e, PVP_TDM, 1, {}, {}, wallLos, h5);
        report("FFA draws from the FFA list, TDM from the team list", q1.spawn.pos.x > -37 && q2.spawn.pos.x == 40);
    }

    // ---- kill credit
    {
        PvpRules r = makeRules();
        PvpMatch m;
        m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "ONE"); m.addPlayer(2, 0, "TWO"); m.addPlayer(3, 1, "THREE");
        PvpKillResult a = m.kill(1, 3, true);
        report("TDM: enemy kill credits killer and team score", a.credited && m.teamScore[0] == 1 && m.find(1)->kills == 1 && m.find(1)->headshots == 1 && m.find(3)->deaths == 1);
        PvpKillResult b = m.kill(1, 2, false);
        report("TDM: team kill gives no credit", b.teamKill && !b.credited && m.teamScore[0] == 1 && m.find(1)->kills == 1 && m.find(1)->teamKills == 1);
        PvpKillResult c = m.kill(-1, 1, false);
        report("TDM: suicide / world death costs nothing, victim dies", c.suicide && m.teamScore[0] == 1 && !m.find(1)->alive && m.find(1)->deaths == 1);
        PvpKillResult dup = m.kill(2, 3, false);
        report("a dead player cannot be killed twice", !dup.valid && m.teamScore[0] == 1);

        PvpMatch f;
        f.start(r, PVP_FFA);
        f.addPlayer(1, 0, "ONE"); f.addPlayer(2, 0, "TWO"); f.addPlayer(3, 0, "THREE");
        f.kill(1, 2, false);
        f.find(2)->alive = true;
        f.kill(2, 1, false);
        f.find(1)->alive = true;
        f.kill(1, 3, false);
        report("FFA: players on the same tag still kill each other, each kill scores for the killer only",
               f.find(1)->score == 2 && f.find(2)->score == 1 && f.find(3)->score == 0 && f.teamScore[0] == 0);
        f.find(3)->alive = true;
        f.kill(-1, 3, false);
        report("FFA: suicide costs a point but never below zero", f.find(3)->score == 0);
        f.find(1)->alive = true; f.find(2)->alive = true;
        report("FFA: canDamage ignores team tags", f.canDamage(1, 2) && !f.canDamage(1, 99));
        PvpMatch t2;
        t2.start(r, PVP_TDM);
        t2.addPlayer(1, 0, "A"); t2.addPlayer(2, 0, "B"); t2.addPlayer(3, 1, "C");
        report("TDM: canDamage blocks friendly fire only", !t2.canDamage(1, 2) && t2.canDamage(1, 3) && t2.canDamage(3, 1));
        PvpMatch bal;
        bal.start(r, PVP_TDM);
        for (int i = 1; i <= 6; i++) bal.addPlayer(i, -1, "P");
        int n0 = 0; for (auto& p : bal.pl) if (p.team == 0) n0++;
        report("team balancing alternates joiners", n0 == 3);
    }

    // ---- recon drone resupply: a credited kill by a killer with NO drones left earns exactly one drone
    {
        PvpRules r = makeRules();
        r.modeMask = (1u << PVP_COUNT) - 1; r.huntAuthored = r.castleAuthored = r.trainAuthored = true;
        std::string wrong;
        int modesChecked = 0;
        for (int mode = 0; mode < PVP_COUNT; mode++) {
            if (!r.supports(mode) || mode == PVP_INFECTION) continue;
            modesChecked++;
            const bool drones = pvpDronesInMode(mode);
            PvpMatch m;
            m.start(r, mode);
            m.addPlayer(1, 0, "ONE"); m.addPlayer(2, 1, "TWO");
            PvpPlayer* k = m.find(1);
            auto shoot = [&]() { m.find(2)->alive = true; return m.kill(1, 2, false, mode == PVP_EVOLUTION ? m.evolutionWeapon(k->evolutionStage) : -1); };
            PvpKillResult full = shoot();                                   // three drones in stock: nothing to resupply
            const bool fullOk = full.credited && !full.droneGranted && k->droneCharges == PVP_DRONE_CHARGES && k->droneGrant == 0;
            k->droneCharges = 0;
            PvpKillResult empty = shoot();                                  // stock empty: one new drone
            const bool emptyOk = empty.credited && empty.droneGranted == drones && k->droneCharges == (drones ? 1 : 0) && k->droneGrant == (drones ? 1 : 0);
            PvpKillResult again = shoot();                                  // one drone in stock again: no second drone
            const bool againOk = again.credited && !again.droneGranted && k->droneCharges == (drones ? 1 : 0) && k->droneGrant == (drones ? 1 : 0);
            if (!fullOk || !emptyOk || !againOk) wrong += std::string(" ") + PVP_MODE_NAMES[mode];
        }
        report("drone resupply: empty-stock kill earns one drone in every drone mode, never in Hunt / WWII", modesChecked >= 10 && wrong.empty(), wrong.c_str());
        report("drone resupply: Hunt, WWII and Infection disable reconnaissance drones", !pvpDronesInMode(PVP_HUNT) && !pvpDronesInMode(PVP_WW2) && !pvpDronesInMode(PVP_INFECTION) && pvpDronesInMode(PVP_TDM) && pvpDronesInMode(PVP_EVOLUTION) && pvpDronesInMode(PVP_KNIVES) && pvpDronesInMode(PVP_SND));

        PvpMatch m;
        m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "ONE"); m.addPlayer(2, 0, "TWO"); m.addPlayer(3, 1, "THREE"); m.addPlayer(4, 1, "FOUR");
        PvpPlayer* k = m.find(1);
        k->droneCharges = 0;
        PvpKillResult tk = m.kill(1, 2, false);
        report("drone resupply: a team kill earns nothing", tk.teamKill && !tk.credited && !tk.droneGranted && k->droneCharges == 0);
        m.find(3)->droneCharges = 0;
        PvpKillResult suicide = m.kill(3, 3, false);
        report("drone resupply: a suicide earns nothing", suicide.suicide && !suicide.droneGranted && m.find(3)->droneCharges == 0);
        m.find(3)->alive = true;
        k->alive = false;                                                   // a trade: the killer died first (e.g. a grenade landing after death)
        PvpKillResult trade = m.kill(1, 3, false);
        report("drone resupply: a dead killer earns nothing (the next spawn refills the stock anyway)", trade.credited && !trade.droneGranted && k->droneCharges == 0);
        k->alive = true; k->health = 100;
        std::vector<int> victims = { 3, 4 }; int granted = 0;
        m.find(3)->alive = m.find(4)->alive = true;
        for (int v : victims) { PvpKillResult kr = m.kill(1, v, false); if (kr.droneGranted) granted++; }
        report("drone resupply: a multi-kill with an empty stock earns one drone, not one per kill", granted == 1 && k->droneCharges == 1 && k->droneGrant == 1);
        k->droneCharges = 0; m.find(3)->alive = true;
        m.kill(1, 3, false);
        report("drone resupply: after the earned drone is launched the next kill earns another", k->droneCharges == 1 && k->droneGrant == 2);
        k->alive = false;
        m.spawnNow(1, wallLos);
        report("drone resupply: a new life restores the full stock and resets the grant counter", m.find(1)->droneCharges == PVP_DRONE_CHARGES && m.find(1)->droneGrant == 0);
    }

    // ---- score / time limit end
    {
        PvpRules r = makeRules();
        PvpMatch m;
        m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        for (int i = 0; i < 5; i++) { m.find(2)->alive = true; m.kill(1, 2, false); }
        report("TDM ends at the score limit with the right winner", m.over && m.winnerTeam == 0 && m.teamScore[0] == 5);
        m.find(2)->alive = true;
        PvpKillResult late = m.kill(1, 2, false);
        report("no scoring after the match ended", !late.valid && m.teamScore[0] == 5);
        auto ev = m.events; bool endEv = false; for (auto& e : ev) if (e.type == PvpEvent::END && e.a == 0) endEv = true;
        report("END event carries the winner", endEv);

        PvpMatch f;
        f.start(r, PVP_FFA);
        f.addPlayer(1, 0, "A"); f.addPlayer(2, 0, "B");
        for (int i = 0; i < 4; i++) { f.find(2)->alive = true; f.kill(1, 2, false); }
        report("FFA ends when a player reaches the limit", f.over && f.winnerPlayer == 1);
        PvpSummary fs = f.summary();
        report("FFA headline names the winner", fs.headline == "A WINS", fs.headline.c_str());

        PvpMatch tm;
        tm.start(r, PVP_TDM);
        tm.addPlayer(1, 0, "A"); tm.addPlayer(2, 1, "B");
        tm.kill(1, 2, false);
        for (int i = 0; i < 700; i++) tm.tick(0.1f, wallLos);
        report("time limit ends the match, leader wins", tm.over && tm.winnerTeam == 0 && tm.timeLeft == 0);
        PvpMatch tie;
        tie.start(r, PVP_TDM);
        tie.addPlayer(1, 0, "A"); tie.addPlayer(2, 1, "B");
        for (int i = 0; i < 700; i++) tie.tick(0.1f, wallLos);
        PvpSummary ts = tie.summary();
        report("a tie at the time limit is a draw", tie.over && ts.draw && ts.headline == "DRAW");
    }

    // ---- respawn + protection
    {
        PvpRules r = makeRules();
        r.timeLimit[PVP_TDM] = 0;                                  // unlimited so the clock cannot end the test
        PvpMatch m;
        m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.setPos(1, Vec3(-40, 0, -10)); m.setPos(2, Vec3(40, 0, -10));
        m.kill(1, 2, false);
        std::vector<PvpRespawn> none = m.tick(1.0f, wallLos);
        report("victim waits for the respawn delay", none.empty() && !m.find(2)->alive);
        std::vector<PvpRespawn> rs = m.tick(2.5f, wallLos);
        bool back = rs.size() == 1 && rs[0].id == 2 && m.find(2)->alive && rs[0].spawn.index >= 0;
        report("victim respawns after the delay at a chosen spawn", back);
        report("respawn grants 2 s protection: hits are vetoed", m.isProtected(2) && !m.canDamage(1, 2));
        m.tick(1.9f, wallLos);
        bool still = m.isProtected(2) && !m.canDamage(1, 2);
        m.tick(0.2f, wallLos);
        report("protection lasts 2.0 s and then ends", still && !m.isProtected(2) && m.canDamage(1, 2));
        m.kill(1, 2, false); m.tick(3.1f, wallLos);
        m.noteFire(2, false, false);
        report("firing ends spawn protection early", m.find(2)->alive && !m.isProtected(2));
        m.kill(1, 2, false); m.tick(3.1f, wallLos);
        m.setStats(2, 5, 3, 0);
        report("a rising shot counter (LAN peer) also ends protection", !m.isProtected(2));
        bool selfDmg = m.canDamage(2, 2);
        report("own damage (fall) is never vetoed", selfDmg);
    }

    // ---- domination capture math
    {
        PvpRules r = makeRules();
        r.captureTime = 8; r.domTickSec = 5; r.domTickScore = 1; r.scoreLimit[PVP_DOM] = 1000; r.timeLimit[PVP_DOM] = 0;
        PvpMatch m;
        m.start(r, PVP_DOM);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B"); m.addPlayer(3, 0, "C");
        m.setPos(1, Vec3(-18, 0, 1)); m.setPos(2, Vec3(40, 0, 40)); m.setPos(3, Vec3(40, 0, 41));
        for (int i = 0; i < 40; i++) m.tick(0.1f, wallLos);                  // 4 s: half way
        snprintf(buf, sizeof(buf), "progress %.2f after 4 s of 8", m.pts[0].progress);
        report("one capturer fills a point at 1 / captureTime per second", std::fabs(m.pts[0].progress - 0.5f) < 0.02f && m.pts[0].owner == -1, buf);
        for (int i = 0; i < 41; i++) m.tick(0.1f, wallLos);
        report("point A is captured after captureTime and credits the capturer", m.pts[0].owner == 0 && m.find(1)->objective == 1);
        int before = m.teamScore[0];
        for (int i = 0; i < 100; i++) m.tick(0.1f, wallLos);                 // 10 s with one owned point
        snprintf(buf, sizeof(buf), "team score +%d over 10 s", m.teamScore[0] - before);
        report("an owned point ticks 1 score per 5 s", m.teamScore[0] - before == 2, buf);
        // contested: enemy steps in -> frozen
        m.setPos(2, Vec3(-18, 0, -1));
        float pr = m.pts[0].progress;
        for (int i = 0; i < 30; i++) m.tick(0.1f, wallLos);
        report("a contested point does not move", std::fabs(m.pts[0].progress - pr) < 1e-4f && m.pts[0].owner == 0);
        // defender leaves -> enemy neutralises (crosses zero) then captures
        m.setPos(1, Vec3(40, 0, 10));
        for (int i = 0; i < 170; i++) m.tick(0.1f, wallLos);                 // 17 s: progress 1 -> 0 (neutral at 8 s) -> -1 (captured)
        bool neutral = false; for (auto& e : m.events) if (e.type == PvpEvent::NEUTRAL && e.a == 0) neutral = true;
        report("the enemy neutralises, then captures an owned point", neutral && m.pts[0].owner == 1 && m.pts[0].progress <= -0.999f, "");
        // two capturers swing 1.5x faster
        PvpMatch k;
        k.start(r, PVP_DOM);
        k.addPlayer(1, 0, "A"); k.addPlayer(2, 0, "B");
        k.setPos(1, Vec3(0, 0, 1)); k.setPos(2, Vec3(0, 0, -1));
        for (int i = 0; i < 40; i++) k.tick(0.1f, wallLos);
        snprintf(buf, sizeof(buf), "progress %.2f after 4 s", k.pts[1].progress);
        report("two capturers are 1.5x faster", std::fabs(k.pts[1].progress - 0.75f) < 0.02f, buf);
        // dead players and other floors do not capture
        k.find(1)->alive = false; k.find(2)->pos = Vec3(0, 6.0f, 0);
        float p0 = k.pts[1].progress;
        for (int i = 0; i < 20; i++) k.tick(0.1f, wallLos);
        report("dead players and players on another floor do not capture", std::fabs(k.pts[1].progress - p0) < 1e-4f);
        // mirrored travel time: both sides reach their own end in the same time, so equal holders score equally
        PvpMatch sym;
        sym.start(r, PVP_DOM);
        sym.addPlayer(1, 0, "A"); sym.addPlayer(2, 1, "B");
        sym.setPos(1, r.points[0].pos); sym.setPos(2, r.points[2].pos);
        for (int i = 0; i < 400; i++) sym.tick(0.1f, wallLos);
        report("mirrored holders of A and C score equally", sym.pts[0].owner == 0 && sym.pts[2].owner == 1 && sym.teamScore[0] == sym.teamScore[1] && sym.teamScore[0] > 0);
        // score limit
        PvpRules lim = makeRules(); lim.scoreLimit[PVP_DOM] = 3; lim.domTickSec = 1; lim.timeLimit[PVP_DOM] = 0;
        PvpMatch e;
        e.start(lim, PVP_DOM);
        e.addPlayer(1, 0, "A"); e.addPlayer(2, 1, "B");
        e.pts[0].owner = 0; e.pts[0].progress = 1; e.pts[1].owner = 0; e.pts[1].progress = 1;
        e.setPos(1, Vec3(40, 0, 20)); e.setPos(2, Vec3(40, 0, 21));
        for (int i = 0; i < 40; i++) e.tick(0.1f, wallLos);
        report("domination ends at the score limit", e.over && e.winnerTeam == 0 && e.teamScore[0] >= 3);
    }

    // ---- end of match summary
    {
        PvpRules r = makeRules();
        PvpMatch m;
        m.start(r, PVP_TDM);
        m.addPlayer(1, 0, "ACE"); m.addPlayer(2, 0, "SUPPORT"); m.addPlayer(3, 1, "LOSER");
        m.setStats(1, 100, 60, 0); m.setStats(2, 40, 10, 0); m.setStats(3, 0, 0, 0);
        m.noteDamage(1, 520); m.noteDamage(2, 200);
        for (int i = 0; i < 4; i++) { m.find(3)->alive = true; m.kill(1, 3, i < 2); }
        m.find(3)->alive = true; m.kill(2, 3, false);
        PvpSummary s = m.summary();
        const PvpRow* ace = nullptr; for (auto& row : s.rows) if (row.id == 1) ace = &row;
        report("summary: accuracy / headshot % / damage", ace && ace->accuracy == 60 && ace->headshotPct == 50 && ace->damage == 520);
        report("summary: winning side first, MVP is the best winner", s.winnerTeam == 0 && s.rows[0].winnerSide && s.mvpId == 1 && ace->mvp && s.headline == "BLUE WINS", s.headline.c_str());
        bool oneMvp = 0; int nm = 0; for (auto& row : s.rows) nm += row.mvp ? 1 : 0; oneMvp = nm == 1;
        report("summary: exactly one MVP", oneMvp);
        report("summary: players with no shots show no accuracy", s.rows.back().accuracy == -1);
    }

    // ---- LAN wire format
    {
        PvpRules r = makeRules();
        PvpMatch m;
        m.start(r, PVP_DOM);
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.teamScore[0] = 7; m.teamScore[1] = 3; m.pts[1].owner = 1; m.pts[1].progress = -0.8f; m.find(2)->kills = 4; m.find(2)->protectUntil = m.t + 1.5f;
        std::string line = pvpEncodeState(m.snapshot());
        PvpSnapshot s;
        bool ok = pvpDecodeState(line.c_str(), s) && s.mode == PVP_DOM && s.teamScore[0] == 7 && s.pts.size() == 3 && s.pts[1].owner == 1 && std::fabs(s.pts[1].progress + 0.8f) < 0.011f;
        report("PV state round trip", ok, line.c_str());
        PvpMatch c;
        c.start(r, PVP_DOM);
        c.addPlayer(1, 0, "A"); c.addPlayer(2, 1, "B");
        c.apply(s);
        report("client applies the host snapshot", c.teamScore[1] == 3 && c.pts[1].owner == 1 && c.find(2)->kills == 4 && c.isProtected(2));
        report("garbage / truncated state lines are rejected", !pvpDecodeState("PV 9 0", s) && !pvpDecodeState("PV 0 0 -1 -1 0 0 0 0 99", s) && !pvpDecodeState("XX 1", s));
        std::string ps = pvpEncodeSpawn(3, sp(12.5f, -7.25f, 1.5f), 2.0f);
        int id = 0; PvpSpawn q; float pr = 0;
        report("PS spawn round trip", pvpDecodeSpawn(ps.c_str(), id, q, pr) && id == 3 && std::fabs(q.pos.x - 12.5f) < 0.01f && std::fabs(q.pos.z + 7.25f) < 0.01f && std::fabs(pr - 2.0f) < 0.01f, ps.c_str());
        std::string pk = pvpEncodeKill(2, 5, true, 42, 7, true, W_M320);
        int k = 0, v = 0, ep = 0, event = 0, weapon = -1; bool h = false, credited = false;
        report("PK kill round trip", pvpDecodeKill(pk.c_str(), k, v, h, &ep, &event, &credited, &weapon) &&
            k == 2 && v == 5 && h && ep == 42 && event == 7 && credited && weapon == W_M320 &&
            !pvpDecodeKill("PK 1", k, v, h, &ep, &event, &credited, &weapon), pk.c_str());
        snprintf(buf, sizeof(buf), "%d bytes for 2 players + 3 points", (int)line.size());
        report("state line fits one datagram with room for 16 players", line.size() < 200 && line.size() + 14 * 30 < 1000, buf);
        report("versioned Christmas admissions require a compatible protocol",NET_PROTO>=56&&!netHelloVersionOk("HELLO PLAYER 55"));
    }

    // ---- real engine line of sight (map 0 geometry)
    {
        g.mapIndex = 0;
        g.buildLevel();
        PvpRules r = makeRules();
        r.team[0].clear();
        for (int i = 0; i < 16; i++) { float a = i * 6.2831853f / 16.0f; r.team[0].push_back(sp(std::cos(a) * 18.0f, std::sin(a) * 18.0f)); }
        std::vector<Vec3> enemies = { Vec3(2, 0, 3), Vec3(-6, 0, -9) };
        auto los = [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a, b); };
        int safeExists = 0;
        for (auto& c : r.team[0]) {
            bool bad = false;
            for (auto& e : enemies) {
                float dx = c.pos.x - e.x, dz = c.pos.z - e.z;
                if (std::sqrt(dx * dx + dz * dz) < r.dangerRadius || los(c.pos + Vec3(0, 1.6f, 0), e + Vec3(0, 1.6f, 0))) bad = true;
            }
            if (!bad) safeExists++;
        }
        PvpSpawnHistory h;
        int violations = 0;
        auto t0 = std::chrono::steady_clock::now();
        const int N = 200;
        for (int i = 0; i < N; i++) {
            PvpSpawnResult s = pvpPickSpawn(r, PVP_TDM, 0, enemies, {}, los, h);
            for (auto& e : enemies) if (safeExists && los(s.spawn.pos + Vec3(0, 1.6f, 0), e + Vec3(0, 1.6f, 0))) violations++;
        }
        double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / N;
        snprintf(buf, sizeof(buf), "%d of 16 ring points safe, %d violations, %.1f us per pick (16 candidates x 2 enemies)", safeExists, violations, us);
        report("spawn selection with the real map lineOfSight never picks a seen point", violations == 0, buf);
        logLine("[pvptest] PERF spawn pick %.1f us (real LOS, 16 candidates, 2 enemies)", us);
    }

    // ---- Game integration: solo match flow on a registered map (kill feed, respawn, protection), then removed again
    {
        g.mapIndex = 0;
        g.buildLevel();
        PvpRules r = makeRules();
        r.respawnDelay = 1.0f; r.timeLimit[PVP_FFA] = 0; r.scoreLimit[PVP_FFA] = 3;
        r.ffa.clear();
        for (int i = 0; i < 8; i++) r.ffa.push_back(sp(-8 + i * 2.0f, -14 + (i % 2) * 28.0f, 0.5f));
        pvpRegisterRules(0, r);
        g.state = ST_PLAY;
        bool started = g.pvpStart(PVP_FFA);
        report("pvpStart works on a map with rules, refuses an unsupported mode", started && g.pvpOn() && !g.pvpm.rules->supports(PVP_COUNT));
        report("SPAS pellets need five hits on a player, other guns are unscaled",
            std::fabs(WEAPONS[W_SPAS].damage*g.versusDamageMul(W_SPAS)-24.f)<.01f && g.versusDamageMul(W_M4)==1.f);
        int me = g.pvpLocalId();
        g.pvpm.addPlayer(2, 0, "RIVAL");
        bool prot = g.pvpm.isProtected(me);
        report("the local player starts protected", prot);
        Vec3 spawned = g.player.pos;
        bool onList = false; for (auto& s : g.pvpm.rules->ffa) if (std::fabs(s.pos.x - spawned.x) < 0.01f && std::fabs(s.pos.z - spawned.z) < 0.01f) onList = true;
        report("the local player was placed on a listed spawn", onList);
        g.pvpHandleKill(2, me, false);
        g.state = ST_DEAD;
        report("kill credit: rival scored, local death counted, kill feed names + team tag", g.pvpm.find(2)->score == 1 && g.pvpm.find(me)->deaths == 1 && !g.hfx.killFeed.empty() && g.hfx.killFeed.front().killer == "RIVAL");
        for (int i = 0; i < 30; i++) {g.player.deathTimer+=.05f;g.pvpUpdate(0.05f);}
        report("after the respawn delay the local player waits for Space",g.state==ST_DEAD&&!g.pvpm.find(me)->alive);
        g.gadgetPickOpen=true;g.pressed[VK_SPACE]=true;g.pvpUpdate(.05f);
        report("gadget picker blocks the respawn request",g.state==ST_DEAD&&!g.pvpm.find(me)->alive);
        g.gadgetPickOpen=false;g.pvpUpdate(.05f);g.pressed[VK_SPACE]=false;
        report("Space requests an authoritative respawn", g.state == ST_PLAY && g.pvpm.find(me)->alive && g.player.health > 0);
        report("...with protection", g.pvpm.isProtected(me));
        for (int i = 0; i < 2; i++) { g.pvpm.find(me)->alive = true; g.pvpHandleKill(2, me, false); g.state = ST_DEAD;g.player.deathTimer=0; for (int j = 0; j < 30; j++) {g.player.deathTimer+=.05f;g.pvpUpdate(0.05f);} g.pressed[VK_SPACE]=true;g.pvpUpdate(.05f);g.pressed[VK_SPACE]=false; }
        report("score limit ends the match through the Game path", g.pvpm.over && g.pvpm.winnerPlayer == 2);
        PvpSummary s = g.pvpm.summary();
        report("summary headline from the game path", s.headline == "RIVAL WINS", s.headline.c_str());
        g.pvpStop();
        pvpClearRules(0);
        report("pvpStop leaves the game as before", !g.pvpOn() && !pvpRulesForMap(0));
        // idle cost when no match runs (every frame of every non-PvP game)
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 1000000; i++) g.pvpUpdate(0.016f);
        double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / 1e6;
        snprintf(buf, sizeof(buf), "%.1f ns per idle pvpUpdate", ns);
        report("idle pvpUpdate cost is negligible", ns < 200.0, buf);
        logLine("[pvptest] PERF idle pvpUpdate %.1f ns/frame", ns);
        // active match tick cost
        PvpRules big = makeRules();
        PvpMatch m;
        m.start(big, PVP_TDM);
        for (int i = 1; i <= 8; i++) m.addPlayer(i, i % 2, "P");
        auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 100000; i++) m.tick(0.016f, wallLos);
        double tn = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / 1e5;
        snprintf(buf, sizeof(buf), "%.2f us per tick, 8 players", tn);
        report("active match tick cost is negligible", tn < 50.0, buf);
        logLine("[pvptest] PERF match tick %.2f us (8 players)", tn);
    }

    report("PvP confirmed feedback regressions",runPvpFeedbackTests()==0);
    report("PvP visibility and rendered HUD regressions",runPvpVisibilityTests(g)==0);
    report("PvP lifecycle and sender authority regressions",runPvpLifecycleTests(g)==0);
    report("PvP authoritative health regressions",runPvpHealthTests(g)==0);
    report("PvP recon drone and frag regressions",runPvpDroneTests(g)==0);
    report("Evolution ladder and match counter reset regressions",runPvpEvolutionTests(g)==0);
    report("PvP teamwork credit and medal regressions",runPvpTeamworkTests(g)==0);
    report("PvP results and rematch regressions",runPvpPostMatchTests(g)==0);
    logLine("[pvptest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
