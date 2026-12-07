// Headless tests for Search & Destroy, Kill Confirmed, Hardpoint, streaks and perks.   Breach.exe --modetest --mute   (log tag [modetest])
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "pvp.h"
#include "modes.h"
#include "lobby.h"
#include "mapdef.h"
#include "level_pool.h"
#include "level_shipment_source.h"

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[modetest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
PvpSpawn sp(float x, float z) { PvpSpawn s; s.pos = Vec3(x, 0, z); return s; }
PvpRules makeRules() {
    PvpRules r;
    for (int i = 0; i < 6; i++) { r.team[0].push_back(sp(-40, -10 + i * 4)); r.team[1].push_back(sp(40, -10 + i * 4)); }
    for (int i = 0; i < 10; i++) r.ffa.push_back(sp(-36 + i * 8, (i % 2) ? 20 : -20));
    r.fallback.push_back(sp(-38, 30)); r.fallback.push_back(sp(38, -30));
    PvpPoint a, b, c;
    a.pos = Vec3(-18, 0, 0); a.name = 'A'; b.pos = Vec3(0, 0, 0); b.name = 'B'; c.pos = Vec3(18, 0, 0); c.name = 'C';
    r.points = { a, b, c };
    r.scoreLimit[PVP_SND] = 3; r.scoreLimit[PVP_KC] = 3; r.scoreLimit[PVP_HP] = 6;
    r.hpRotate = 10; r.sndInter = 1; r.protectTime = 0.5f; r.sndFreeze = 0.5f;
    return r;
}
const PvpLosFn LOS = [](const Vec3&, const Vec3&) { return true; };
void run(PvpMatch& m, float secs, float dt = 0.05f) { for (float t = 0; t < secs; t += dt) m.tick(dt, LOS); }
void pos(PvpMatch& m, int id, Vec3 p) { m.find(id)->pos = p; }
// 2v2: ids 1,2 = team 0, ids 3,4 = team 1
void setup(PvpMatch& m, const PvpRules& r, int mode) {
    m = PvpMatch();
    m.start(r, mode);
    m.addPlayer(1, 0, "A1"); m.addPlayer(2, 0, "A2"); m.addPlayer(3, 1, "B1"); m.addPlayer(4, 1, "B2");
    for (auto& p : m.pl) { p.alive = true; }
}
}

int runModeTests(Game& g) {
    s_pass = s_fail = 0;
    logLine("[modetest] ---- begin ----");
    char buf[240];
    PvpRules R = makeRules();

    // ---------------------------------------------------------------- data
    {
        std::vector<float> rad;
        std::vector<Vec3> s = modeBombSites(R, &rad);
        report("bomb sites derive from domination points A and B", s.size() == 2 && s[0].x == R.points[0].pos.x && s[1].x == R.points[1].pos.x && rad.size() == 2);
        std::string err;
        report("sites validate (reachable, apart, outside spawn zones)", modeValidate(R, err), err.c_str());
        PvpRules bad = R; bad.points[1].pos = Vec3(-17, 0, 0); bad.points[2].pos = Vec3(-16, 0, 0);
        report("overlapping sites are rejected", !modeValidate(bad, err), err.c_str());
        PvpRules unreach = R;
        report("unreachable site is rejected", !modeValidate(unreach, err, [](const Vec3&, const Vec3& b) { return b.x < -10 ? -1.0f : 5.0f; }), err.c_str());
        PvpRules two = R; two.points.resize(1);
        report("S&D / hardpoint need two sites / zones; KC does not", !two.supports(PVP_SND) && !two.supports(PVP_HP) && two.supports(PVP_KC));
        PvpRules ord = R; ord.hpOrder = { 2, 0, 1 };
        std::vector<int> o = modeHillOrder(ord), o2 = modeHillOrder(R);
        report("hardpoint rotation order comes from map data (default A,B,C)", o.size() == 3 && o[0] == 2 && o[1] == 0 && o2[0] == 0 && o2[2] == 2);
        PvpRules own = R; PvpPoint a; a.pos = Vec3(5, 0, 5); PvpPoint b; b.pos = Vec3(5, 0, -5); own.sites = { a, b };
        report("authored sites override the derived ones", modeBombSites(own)[0].z == 5);
        report("mode names registered", std::strcmp(PVP_MODE_NAMES[PVP_SND], "SEARCH & DESTROY") == 0 && std::strcmp(PVP_MODE_NAMES[PVP_KC], "KILL CONFIRMED") == 0 &&
               std::strcmp(PVP_MODE_NAMES[PVP_HP], "HARDPOINT") == 0 && std::strcmp(LOBBY_MODE_NAMES[LM_SND], "SEARCH & DESTROY") == 0 &&
               std::strcmp(LOBBY_MODE_NAMES[LM_KC], "KILL CONFIRMED") == 0 && std::strcmp(LOBBY_MODE_NAMES[LM_HP], "HARDPOINT") == 0);
        LobbyInfo li; li.mode = LM_HP; li.name = "X"; li.mapName = "M"; LobbyInfo o3; unsigned tok = 0;
        report("lobby info packet round-trips the new modes", lobbyDecodeInfo(lobbyEncodeInfo(li, 3).c_str(), o3, tok) && o3.mode == LM_HP);
    }

    // ---------------------------------------------------------------- Search & Destroy
    {
        PvpMatch m; setup(m, R, PVP_SND);
        run(m, 0.1f);
        bool live = m.ms.roundLive;
        int att = m.ms.attackers;
        report("round starts on the first tick, team 0 attacks", live && att == 0 && m.ms.round == 0);
        report("bomb carrier is an attacker", m.ms.carrier == 1 || m.ms.carrier == 2);
        report("everyone is alive and protected at round start", m.find(3)->alive && m.isProtected(3));
        run(m, 1.0f);
        // one life per round
        int victim = 3;
        m.kill(1, victim, false);
        run(m, 10.0f);
        report("one life per round: a dead player does not respawn mid-round", !m.find(victim)->alive);
        // plant: carrier walks to site A and holds the key
        int carrier = m.ms.carrier;
        pos(m, carrier, Vec3(-18, 0, 1));
        m.ms.setUse(carrier, true);
        run(m, 2.0f);
        report("planting needs time (progress, no instant plant)", !m.ms.planted && m.ms.plantProg > 0.3f && m.ms.planter == carrier);
        m.ms.setUse(carrier, false); run(m, 0.1f);
        report("releasing the key resets plant progress", m.ms.plantProg == 0 && !m.ms.planted);
        pos(m, carrier, Vec3(10, 0, 30));
        m.ms.setUse(carrier, true); run(m, 6.0f);
        report("cannot plant away from a site", !m.ms.planted);
        pos(m, carrier, Vec3(0, 0, 2));
        run(m, 4.5f);
        report("plants at site B after the plant time", m.ms.planted && m.ms.site == 1 && m.ms.bombLeft > 30);
        m.ms.setUse(carrier, false);
        // defuse with progress by the surviving defender (id 4); a defender far away cannot
        pos(m, 4, Vec3(20, 0, 20)); m.ms.setUse(4, true); run(m, 8.0f);
        report("defuse needs the defuser next to the bomb", m.ms.planted && m.ms.defuseProg == 0 && m.ms.roundLive);
        pos(m, 4, Vec3(0, 0, 1)); run(m, 3.0f);
        report("defuse progresses with the defuser present", m.ms.planted && m.ms.defuseProg > 0.3f && m.ms.defuser == 4);
        pos(m, 4, Vec3(30, 0, 30)); run(m, 0.1f);
        report("leaving resets defuse progress", m.ms.defuseProg == 0);
        pos(m, 4, Vec3(0, 0, 1)); run(m, 7.5f);
        report("defusing ends the round for the defenders", !m.ms.roundLive && m.ms.roundWinner == 1 && m.ms.roundReason == 2 && m.ms.wins[1] == 1 && m.teamScore[1] == 1);
        // next round starts after the intermission, everybody is back
        run(m, 1.5f);
        report("next round respawns everyone", m.ms.roundLive && m.ms.round == 1 && m.find(victim)->alive && m.find(1)->alive);
        // explosion
        carrier = m.ms.carrier;
        pos(m, carrier, Vec3(-18, 0, 0)); m.ms.setUse(carrier, true); run(m, 4.5f);
        report("round 2: bomb planted at A", m.ms.planted && m.ms.site == 0);
        m.ms.setUse(carrier, false);
        pos(m, carrier, Vec3(-30, 0, 0));
        run(m, 40.2f);
        report("an undefused bomb detonates and attackers win the round", m.ms.wins[0] == 1 && m.ms.roundReason == 1 && !m.ms.roundLive);
        // elimination: kill both defenders before a plant
        run(m, 1.5f);
        m.kill(1, 3, false); m.kill(1, 4, false); run(m, 0.1f);
        report("eliminating the defenders ends the round for the attackers", m.ms.wins[0] == 2 && m.ms.roundReason == 3);
        // time expiry: nobody plants -> defenders win. Round 4 -> half is (2*3-1)/2 = 2 rounds, swap happened after round 2
        report("sides swap at the half (after 2 of up to 5 rounds with a limit of 3)", m.ms.swapped && m.ms.attackers == 1);
        run(m, 1.5f);
        report("after the swap team 1 attacks, carrier belongs to team 1", m.ms.roundLive && (m.ms.carrier == 3 || m.ms.carrier == 4) && m.ms.attackers == 1);
        run(m, 101.0f);
        report("timeout without a plant: defenders win", m.ms.roundReason == 4 && m.ms.roundWinner == 0 && m.ms.wins[0] == 3);
        report("reaching the round limit ends the match", m.over && m.winnerTeam == 0 && m.summary().headline == "BLUE WINS");
        PvpSummary sm = m.summary();
        report("scoreboard rows exist for all players with objective credit", sm.rows.size() == 4 && sm.teamScore[0] == 3);
    }
    {   // attackers dead but bomb planted: round continues; planted + defenders dead: attackers win
        PvpMatch m; setup(m, R, PVP_SND); run(m, 1.0f);
        int c = m.ms.carrier; pos(m, c, Vec3(0, 0, 0)); m.ms.setUse(c, true); run(m, 4.5f);
        bool planted = m.ms.planted; m.ms.setUse(c, false);
        m.kill(3, 1, false); m.kill(3, 2, false); run(m, 0.2f);
        report("all attackers dead but bomb planted: round goes on", planted && m.ms.roundLive);
        m.kill(1, 3, false); run(m, 0.1f); m.kill(1, 4, false) ; run(m, 0.1f);
        report("planted bomb and defenders eliminated: attackers win", !m.ms.roundLive && m.ms.roundWinner == 0);
        // dropped bomb pickup
        PvpMatch d; setup(d, R, PVP_SND); run(d, 1.0f);
        int cc = d.ms.carrier; int other = cc == 1 ? 2 : 1;
        pos(d, cc, Vec3(-20, 0, 5)); pos(d, other, Vec3(-30, 0, 5)); run(d, 0.1f);
        d.kill(3, cc, false);
        bool dropped = d.ms.carrier == -1;
        pos(d, other, d.ms.bombPos + Vec3(0.5f, 0, 0)); run(d, 0.2f);
        report("bomb carrier death drops the bomb, a teammate picks it up", dropped && d.ms.carrier == other);
    }

    // ---------------------------------------------------------------- Kill Confirmed
    {
        PvpMatch m; setup(m, R, PVP_KC); run(m, 1.0f);
        for (auto& p : m.pl) p.protectUntil = 0;
        pos(m, 3, Vec3(5, 0, 5)); pos(m, 1, Vec3(-30, 0, 0)); pos(m, 2, Vec3(-30, 5, 0)); pos(m, 4, Vec3(30, 0, 30));
        m.kill(1, 3, false);
        report("a kill drops a tag at the victim, no score yet", m.ms.tags.size() == 1 && m.teamScore[0] == 0 && m.ms.tags[0].team == 1);
        pos(m, 1, Vec3(5.5f, 0, 5)); run(m, 0.1f);
        report("an enemy collecting the tag confirms the kill (team score, objective)", m.teamScore[0] == 1 && m.ms.tags.empty() && m.find(1)->objective == 1);
        pos(m, 1, Vec3(-30, 0, 0));
        pos(m, 4, Vec3(30, 0, 30)); m.kill(1, 4, false);
        pos(m, 3, Vec3(30.2f, 0, 30)); m.find(3)->alive = true; m.find(3)->respawnAt = -1; run(m, 0.1f);
        report("a teammate of the victim denies the tag (no team score)", m.teamScore[0] == 1 && m.ms.tags.empty());
        pos(m, 1, Vec3(-30, 0, 0)); m.find(2)->pos = Vec3(-30, 0, 5);
        pos(m, 3, Vec3(0, 0, -8)); m.kill(1, 3, false);
        pos(m, 3, Vec3(50, 0, 50)); pos(m, 4, Vec3(50, 0, 51)); pos(m, 1, Vec3(-30, 0, 0)); pos(m, 2, Vec3(-30, 0, 4));
        for (auto& p : m.pl) if (p.id == 3) p.respawnAt = 1e9f;
        run(m, 31.0f);
        report("uncollected tags expire", m.ms.tags.empty() && m.teamScore[0] == 1);
        // limit
        m.teamScore[0] = 2; m.find(3)->alive = true; pos(m, 3, Vec3(8, 0, 8)); m.kill(1, 3, false); pos(m, 1, Vec3(8, 0, 8)); run(m, 0.1f);
        report("confirm limit ends the match", m.over && m.winnerTeam == 0);
    }

    // ---------------------------------------------------------------- Hardpoint
    {
        PvpRules RH = R; RH.scoreLimit[PVP_HP] = 1000;
        PvpMatch m; setup(m, RH, PVP_HP); run(m, 0.2f);
        for (auto& p : m.pl) p.protectUntil = 0;
        Vec3 zoneA = R.points[0].pos;
        pos(m, 1, zoneA); pos(m, 2, Vec3(-40, 0, 20)); pos(m, 3, Vec3(40, 0, 20)); pos(m, 4, Vec3(40, 0, 25));
        run(m, 3.05f);
        report("a lone team inside the active hill scores 1/s", m.teamScore[0] >= 2 && m.teamScore[0] <= 3 && m.ms.hpOwner == 0 && m.teamScore[1] == 0);
        pos(m, 3, zoneA + Vec3(1, 0, 0)); int before = m.teamScore[0]; run(m, 3.0f);
        report("a contested hill scores for nobody", m.ms.hpContested && m.teamScore[0] == before && m.teamScore[1] == 0);
        pos(m, 3, Vec3(40, 0, 20));
        run(m, 6.0f);
        report("hill rotates to B after the rotation time", m.ms.hpIndex == 1);
        pos(m, 1, R.points[1].pos); int b0 = m.teamScore[0]; run(m, 2.1f);
        report("scoring follows the rotated hill", m.teamScore[0] > b0 && m.ms.hpOwner == 0);
        run(m, 10.0f);
        report("rotation order cycles A,B,C,A", m.ms.hpIndex == 2);
        pos(m, 1, R.points[2].pos);
        m.rules = &R;
        for (int i = 0; i < 40 && !m.over; i++) run(m, 1.0f);
        report("score limit ends hardpoint", m.over && m.winnerTeam == 0);
    }

    // ---------------------------------------------------------------- streaks
    {
        PvpMatch m; setup(m, R, PVP_TDM); run(m, 1.0f);
        for (auto& p : m.pl) p.protectUntil = 0;
        auto kills = [&](int killer, int n, int firstVictim) { for (int i = 0; i < n; i++) { PvpPlayer* v = m.find(firstVictim); v->alive = true; m.kill(killer, firstVictim, false); } };
        kills(1, 3, 3);
        report("3 kills in a row earn a UAV", m.ms.hasStreak(1, STK_UAV));
        PvpMatch before = m;
        m.ms.useStreak(m, 1, STK_UAV, Vec3(), 0);
        report("using the UAV reveals enemies for my team only, for a limited time", m.ms.teamSeesEnemies(m, 0) && !m.ms.teamSeesEnemies(m, 1) && !m.ms.hasStreak(1, STK_UAV));
        run(m, 31.0f);
        report("UAV expires", !m.ms.teamSeesEnemies(m, 0));
        m.find(1)->alive = true; m.kill(3, 1, false);
        report("dying resets the streak counter", m.ms.st(1).kills == 0);
        kills(2, 5, 4);
        report("5 kills earn a care package (and the 3 kill UAV)", m.ms.hasStreak(2, STK_CRATE) && m.ms.hasStreak(2, STK_UAV));
        report("using a streak you do not own fails", !m.ms.useStreak(m, 2, STK_SENTRY, Vec3(), 0));
        pos(m, 2, Vec3(0, 0, 20));
        m.ms.useStreak(m, 2, STK_CRATE, Vec3(0, 0, 22), 0);
        report("care package spawns a crate with a reward", m.ms.crates.size() == 1 && m.ms.crates[0].reward >= 0 && m.ms.crates[0].reward < CR_COUNT);
        pos(m, 3, Vec3(0, 0, 22)); run(m, 1.0f);
        report("the crate cannot be claimed while it is still falling", m.ms.crates.size() == 1);
        run(m, 3.0f);
        report("a player standing at the landed crate claims it", m.ms.crates.empty());
        // sentry
        kills(2, 2, 4);
        report("7 kills earn a sentry gun", m.ms.hasStreak(2, STK_SENTRY));
        for (auto& p : m.pl) { p.protectUntil = 0; p.alive = true; }
        pos(m, 3, Vec3(0, 0, 8)); pos(m, 4, Vec3(60, 0, 60)); pos(m, 1, Vec3(0, 0, 30)); pos(m, 2, Vec3(0, 0, 20));
        m.ms.useStreak(m, 2, STK_SENTRY, Vec3(0, 0, 18), 0);
        m.ms.hits.clear();
        run(m, 3.0f);
        bool shot = false, friendly = false;
        for (auto& h : m.ms.hits) { if (h.victim == 3 && h.attacker == 2) shot = true; if (h.victim == 1 || h.victim == 2) friendly = true; }
        report("sentry shoots the nearest enemy in range and never a teammate", shot && !friendly && !m.ms.hits.empty());
        m.ms.hits.clear();
        m.find(3)->protectUntil = m.t + 5.0f; run(m, 2.0f);
        bool hitProtected = false; for (auto& h : m.ms.hits) if (h.victim == 3) hitProtected = true;
        report("sentry respects spawn protection (PvpRules)", !hitProtected && !m.canDamage(2, 3));
        m.find(3)->protectUntil = 0; m.ms.hits.clear();
        PvpMatch n = m; n.ms.sentries.clear();
        std::function<bool(const Vec3&, const Vec3&)> blocked = [](const Vec3&, const Vec3&) { return false; };
        m.ms.tickMode(m, 1.0f, blocked);
        bool hitBlocked = false; for (auto& h : m.ms.hits) if (h.victim == 3) hitBlocked = true;
        report("sentry needs line of sight", !hitBlocked);
        m.ms.damageSentry(m.ms.sentries[0].id, 500, 3, m); run(m, 0.1f);
        report("enemy fire destroys the sentry", m.ms.sentries.empty());
        // FFA: no UAV
        PvpMatch f; setup(f, R, PVP_FFA); run(f, 1.0f);
        for (int i = 0; i < 3; i++) { f.find(3)->alive = true; f.kill(1, 3, false); }
        report("FFA does not award UAV (would reveal everyone)", !f.ms.hasStreak(1, STK_UAV));
        // streak points feed the existing counters: kills + score
        report("streaks are driven by the existing kill counters", m.find(2)->kills >= 7);
    }

    // ---------------------------------------------------------------- perks
    {
        report("perk multipliers", perkReloadScale(PERK_QUICK_RELOAD) < 1 && perkSprintScale(PERK_FAST_SPRINT) > 1 && perkRegenScale(PERK_REGEN) > 1 &&
               perkStepScale(PERK_SILENT) < 0.5f && perkScavengeAmmo(PERK_SCAVENGER) > 0 && perkReloadScale(PERK_NONE) == 1 && perkSprintScale(PERK_REGEN) == 1);
        Game& G = g;
        const auto oldPerks = G.liveLoadout.perks; bool wasActive = G.pvpm.active;
        G.pvpm.active = false;
        bool inert = G.modesReloadMul() == 1.0f && G.modesSprintMul() == 1.0f && G.modesRegenMul() == 1.0f && G.modesStepMul() == 1.0f;
        G.liveLoadout.perks = {}; bool inert2 = G.modesReloadMul() == 1.0f;
        G.liveLoadout.perks[0] = PERK_QUICK_RELOAD;
        G.pvpm.active = true;
        bool q = G.modesReloadMul() > 1.3f;
        G.liveLoadout.perks[0] = PERK_FAST_SPRINT; bool s = G.modesSprintMul() > 1.0f;
        G.liveLoadout.perks[0] = PERK_REGEN; bool rg = G.modesRegenMul() > 1.0f;
        G.liveLoadout.perks[0] = PERK_SILENT; bool sl = G.modesStepMul() < 0.5f;
        G.liveLoadout.perks = oldPerks; G.pvpm.active = wasActive;
        report("class perks are applied through the hooks", inert && inert2 && q && s && rg && sl);
    }

    // ---------------------------------------------------------------- replication (loopback encode / decode, late join)
    {
        PvpMatch h; setup(h, R, PVP_SND); run(h, 1.0f);
        int c = h.ms.carrier; pos(h, c, Vec3(0, 0, 0)); h.ms.setUse(c, true); run(h, 4.5f);
        h.ms.wins[0] = 1; h.ms.swapped = true;
        for (int i = 0; i < 6; i++) { ModeTag t; t.id = i + 1; t.victim = 3; t.team = 1; t.pos = Vec3(i * 1.5f, 0, 2); t.expire = h.t + 20; h.ms.tags.push_back(t); }
        for (int i = 0; i < 4; i++) { ModeCrate cr; cr.id = 20 + i; cr.owner = 1; cr.reward = i; cr.pos = Vec3(i, 0, -3); cr.landT = h.t + 1; cr.expire = h.t + 50; h.ms.crates.push_back(cr); }
        for (int i = 0; i < 4; i++) { ModeSentry s; s.id = 30 + i; s.owner = 2; s.team = 0; s.pos = Vec3(i * 2, 0, 5); s.expire = h.t + 30; h.ms.sentries.push_back(s); }
        for (int id = 1; id <= 10; id++) { auto& p = h.ms.st(id); p.kills = id; p.ready = { STK_UAV, STK_CRATE, STK_SENTRY }; }
        h.ms.uavUntil[0] = h.t + 12;
        std::string line = modeEncode(h);
        snprintf(buf, sizeof buf, "%d bytes", (int)line.size());
        report("worst-case PM line fits one datagram", line.size() < 1000, buf);
        PvpMatch cl; cl.start(R, PVP_SND); cl.t = h.t;       // late joiner: fresh match, applies the first line it sees
        bool ok = modeDecode(line.c_str(), cl);
        report("late join: one PM line rebuilds round / bomb / entities / streaks", ok && cl.ms.planted && cl.ms.site == h.ms.site && cl.ms.wins[0] == 1 && cl.ms.swapped &&
               cl.ms.tags.size() == 6 && cl.ms.crates.size() == 4 && cl.ms.sentries.size() == 4 && cl.ms.pls.size() == 10 && cl.ms.teamSeesEnemies(cl, 0) && !cl.ms.teamSeesEnemies(cl, 1) &&
               std::fabs(cl.ms.bombLeft - h.ms.bombLeft) < 0.11f && cl.teamScore[0] == 1);
        PvpMatch cl2 = cl;
        bool bad = !modeDecode("PM 1 2", cl2) && !modeDecode("PM x", cl2) && !modeDecode("PX 1", cl2) && !modeDecode(nullptr, cl2);
        std::string trunc = line.substr(0, line.size() / 2);
        bad = bad && !modeDecode(trunc.c_str(), cl2);
        report("malformed / truncated PM lines are rejected and leave state untouched", bad && cl2.ms.tags.size() == 6 && cl2.ms.planted);
        ModeEvent e; e.type = ModeEvent::PLANT; e.a = 1; e.b = 2; ModeEvent d;
        report("PE event lines round-trip", modeDecodeEvent(modeEncodeEvent(e).c_str(), d) && d.type == ModeEvent::PLANT && d.a == 1 && d.b == 2 && !modeDecodeEvent("PE 99 1 1", d));
        // host sends reliable PE for events: the unreliable PM can be lost without losing the transition
        PvpMatch lost; lost.start(R, PVP_SND); lost.t = h.t;
        report("a client that missed earlier lines converges from the next PM", modeDecode(modeEncode(h).c_str(), lost) && lost.ms.planted);
    }

    // ---------------------------------------------------------------- Game path (solo host)
    {
        int oldMap = g.mapIndex;
        g.mapIndex = 0; g.buildLevel();
        PvpRules r = makeRules();
        pvpRegisterRules(0, r);
        g.state = ST_PLAY;
        bool started = g.pvpStart(PVP_SND);
        report("pvpStart accepts Search & Destroy on a map with rules", started && g.pvpm.mode == PVP_SND);
        int me = g.pvpLocalId();
        g.pvpm.addPlayer(2, 1, "RIVAL"); g.pvpm.find(2)->team = 1; g.pvpm.find(2)->kills = 0; g.pvpm.find(me)->team = 0;
        for (int i = 0; i < 20; i++) g.pvpUpdate(0.05f);
        report("round is live through the Game path", g.pvpm.ms.roundLive);
        g.pvpm.ms.hits.clear();
        ModeHit h; h.attacker = 2; h.victim = me; h.dmg = 5; h.sentry = true;
        g.pvpm.find(me)->protectUntil = 0; g.pvpm.find(2)->protectUntil = 0;
        g.state = ST_PLAY; g.spawnShield = 0.0f; g.player.health = 100; g.player.armor = 0;
        float hp0 = g.player.health;
        g.modesHostHit(h);
        snprintf(buf, sizeof buf, "me=%d team=%d over=%d alive=%d/%d canDmg=%d hp=%.1f netActive=%d", me, g.pvpm.find(me)->team, (int)g.pvpm.over, (int)g.pvpm.find(me)->alive, (int)g.pvpm.find(2)->alive, (int)g.pvpm.canDamage(2, me), g.player.health, (int)g.net.active());
        report("sentry hit damages the local player through damagePlayer", g.player.health < hp0, buf);
        g.pvpm.find(me)->health=3.0f;g.pvpm.find(me)->armor=0;g.pvpSyncVitals(me);
        g.modesHostHit(h);
        report("a lethal sentry hit credits the owner", g.pvpm.find(2)->kills == 1);
        g.pvpStop();
        pvpClearRules(0);
        g.mapIndex = oldMap; g.buildLevel();
        report("pvpStop leaves the game as before", !g.pvpOn());
    }

    // ---------------------------------------------------------------- advertised objective modes on each PvP map
    {
        int checked = 0, checkedKC = 0, checkedHP = 0, bad = 0;
        int oldMap = g.mapIndex;
        for (int mi = 0; mi < mapDefCount(); mi++) {
            if(mi==poolMapId()&&!poolAssetsAvailable()) {
                logLine("[modetest] SKIP Pool Day: optional original assets not installed");
                continue;
            }
            if(std::string(mapDef(mi).key)=="mp_shipment"&&!shipmentSourceAssetsAvailable()) {
                logLine("[modetest] SKIP Shipment Source: optional original assets not installed");
                continue;
            }
            const MapDef& D = mapDef(mi);
            if (D.teamA.empty() || D.teamB.empty()) continue;
            g.mapIndex = mi; g.buildLevel();
            const PvpRules* pr = pvpRulesForMap(mi);
            if (!pr && D.hidden) continue;     // the TEST_GREYBOX has teams but no PvpRules
            if (!pr) { bad++; logLine("[modetest]   map %d has no PvP rules", mi); continue; }
            // Specialized battlefields intentionally restrict their mode mask.
            // Missing data is still a failure when that mode is advertised.
            if (pr->modeMask & (1u << PVP_KC)) {
                checkedKC++;
                if (!pr->supports(PVP_KC)) { bad++; logLine("[modetest]   map %d advertises unsupported KC", mi); }
            }
            if (pr->modeMask & (1u << PVP_HP)) {
                checkedHP++;
                const auto order = modeHillOrder(*pr);
                bool valid = pr->supports(PVP_HP) && !order.empty();
                for (int point : pr->hpOrder) valid = valid && point >= 0 && point < (int)pr->points.size();
                if (!valid) { bad++; logLine("[modetest]   map %d advertises HP without valid hills / rotation", mi); }
            }
            if (!(pr->modeMask & (1u << PVP_SND))) continue;
            if (!pr->supports(PVP_SND)) { bad++; logLine("[modetest]   map %d advertises S&D without valid sites", mi); continue; }
            std::vector<Vec3> sites = modeBombSites(*pr);
            std::string err;
            auto pathTime = [&](const Vec3& a, const Vec3& b) {
                std::vector<Vec3> path;
                if (!(g.nav.findPath(a, b, path) && !g.nav.lastPathPartial())) return -1.0f;
                float len = 0; for (size_t i = 1; i < path.size(); i++) len += length2(path[i] - path[i - 1]) > 0 ? std::sqrt(length2(path[i] - path[i - 1])) : 0.0f;
                return len / 5.0f;
            };
            bool ok = modeValidate(*pr, err, pathTime);
            for (auto& s : sites) if (g.circleBlocked(s.x, s.z, s.y, 0.34f, 1.8f, 0.5f)) { ok = false; err = "site blocked"; }
            checked++;
            if (!ok) { bad++; logLine("[modetest]   map %d (%s): %s", mi, D.name, err.c_str()); }
        }
        g.mapIndex = oldMap; g.buildLevel();
        snprintf(buf, sizeof buf, "%d S&D / %d KC / %d HP maps checked, %d bad", checked, checkedKC, checkedHP, bad);
        report("advertised objective modes: S&D sites reachable and clear; KC supported; HP hills and rotation valid",
            checked >= 5 && checkedKC >= 5 && checkedHP >= 5 && bad == 0, buf);
        const MapDef* trainMap = mapDefByKey("the_train");
        const PvpRules* trainRules = trainMap ? pvpRulesForMap(trainMap->id) : nullptr;
        const unsigned unsupported = (1u << PVP_SND) | (1u << PVP_KC) | (1u << PVP_HP);
        report("Train explicitly offers Train / TDM / FFA without advertising S&D, KC or HP",
            trainRules && trainRules->trainAuthored && trainRules->supports(PVP_TRAIN) &&
            trainRules->supports(PVP_TDM) && trainRules->supports(PVP_FFA) && !(trainRules->modeMask & unsupported) &&
            !trainRules->supports(PVP_SND) && !trainRules->supports(PVP_KC) && !trainRules->supports(PVP_HP));
    }

    logLine("[modetest] ---- %d passed, %d failed ----", s_pass, s_fail);
    return s_fail;
}
