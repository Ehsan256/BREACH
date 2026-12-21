// --matchsettingstest: pure settings rules plus the real bot roster / rule overrides / actions on a live offline PvP match.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runMatchSettingsTests(Game&) {
    int failures = 0;
    auto check = [&](bool ok, const char* name) { logLine("[matchsettings] %s %s", ok ? "PASS" : "FAIL", name); if (!ok) failures++; };
    using namespace matchset;
    {   // ---- pure logic
        Config s; s.maxPlayers = 99; s.roundSeconds = 100; s.freezeSeconds = 4; s.godMode = true; s.clamp();
        check(s.maxPlayers == PLAYERS_MAX && s.roundSeconds == 90 && s.freezeSeconds == 3 && !s.godMode, "settings clamp to presets; god mode needs cheats");
        s.cheats = true; s.godMode = true; s.clamp();
        check(s.godActive() && Config() != s, "god mode is active only with cheats");
        unsigned rng = 1; int n[2] = { 0, 0 };
        check(pickTeam(PICK_A, 5, 0, false, rng) == 0 && pickTeam(PICK_B, 0, 5, false, rng) == 1 && pickTeam(PICK_RANDOM, 3, 1, false, rng) == 1 && pickTeam(PICK_A, 3, 1, true, rng) == 1, "team pick: explicit, random-with-bias and auto balance");
        for (int i = 0; i < 40; i++) n[pickTeam(PICK_RANDOM, 2, 2, false, rng)]++;
        check(n[0] > 5 && n[1] > 5, "random team pick uses both teams on ties");
        check(balanceDonor(4, 1) == 0 && balanceDonor(1, 4) == 1 && balanceDonor(3, 2) == -1, "balance donor");
        std::vector<BotSlot> r; for (int i = 0; i < PLAYERS_MAX; i++) { BotSlot b; b.id = nextBotId(r); r.push_back(b); }
        check(nextBotId(r) == -1 && r.front().id == BOT_ID_BASE && botCap(8, 1) == 7 && botCap(2, 1) == 1, "bot ids and caps");
        check(roundPresetValue(roundPresetIndex(0)) == 0 && roundPresetValue(roundPresetIndex(600)) == 600 && freezePresetValue(0) == -1, "presets");
        Config st; check(st.stamina == STAMINA_DEFAULT && st.staminaScale() == 1.f && !st.staminaNone() && !st.staminaInfinite(), "stamina defaults to a normal tank");
        st.stamina = 50; check(std::fabs(st.staminaScale() - 2.f) < 1e-5f && Config() != st, "50% stamina drains twice as fast");
        st.stamina = STAMINA_INFINITE; check(st.staminaInfinite() && st.staminaScale() == 0.f, "infinite stamina is free");
        st.stamina = STAMINA_NONE; check(st.staminaNone(), "stamina can be disabled");
        st.stamina = 500; st.clamp(); check(st.stamina == STAMINA_INFINITE, "stamina clamps into range");
        st.stamina = -4; st.clamp(); check(st.stamina == STAMINA_NONE, "negative stamina clamps to none");
        Config dk; check(dk.dropkick == DROPKICK_NORMAL, "dropkick defaults to NORMAL");
        dk.dropkick = DROPKICK_HEAVY; check(Config() != dk && std::string(dropkickName(dk.dropkick)) == "HEAVY", "dropkick HEAVY is a real setting change");
        dk.dropkick = 99; dk.clamp(); check(dk.dropkick == DROPKICK_HEAVY, "dropkick clamps high to HEAVY");
        dk.dropkick = -2; dk.clamp(); check(dk.dropkick == DROPKICK_OFF && std::string(dropkickName(dk.dropkick)) == "OFF", "dropkick clamps low to OFF");
    }
    // ---- live match on a synthetic arena (same fixture style as the offline bot experience test)
    const auto profile = prog::g_prof; const bool dirty = prog::g_profDirty, readOnly = prog::g_profReadOnly;
    prog::g_profReadOnly = true; prog::g_prof.inventory.active = -1;
    const PvpRules* original = pvpRulesForMap(0); PvpRules savedRules; if (original) savedRules = *original;
    PvpRules rules; rules.sndFreeze = .1f; rules.sndInter = 1;
    for (int i = 0; i < 8; i++) {
        rules.team[0].push_back({{-28, 0, -15.f + i * 4}, 0}); rules.team[1].push_back({{28, 0, -15.f + i * 4}, PI});
        rules.ffa.push_back({{-25.f + i * 7, 0, -24}, 0}); rules.ffa.push_back({{-25.f + i * 7, 0, 24}, PI});
    }
    rules.fallback = rules.ffa;
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = {-12.f + i * 12, 0, 0}; p.radius = 3; p.name = char('A' + i); rules.points.push_back(p); }
    pvpRegisterRules(0, rules);
    auto fixture = std::make_unique<Game>(); Game& g = *fixture; g.mapIndex = 0; g.demo = false; g.pvpBotCount = 1;
    g.bounds = {-40, 40, -40, 40}; g.playerSpawn = {-28, 0, -28}; g.colliders.clear(); g.ramps.clear(); g.buildCollisionGrid(); g.buildNavGrid();
    auto begin = [&](int mode) { g.pvpStop(); g.enemies.clear(); g.state = ST_PLAY; g.gameMode = MODE_PRACTICE; g.player.health = 100;
        bool ok = g.pvpStart(mode); if (ok) g.startPvpBots(); g.pvpUpdate(.05f); return ok; };
    auto botEnemies = [&]() { int n = 0; for (auto& e : g.enemies) if (e.pvpBotId) n++; return n; };
    auto teamCount = [&](int t) { int n = 0; for (auto& p : g.pvpm.pl) if (p.present && p.team == t) n++; return n; };
    auto noLos = [](const Vec3&, const Vec3&) { return false; };
    g.msScopeReset();
    check(begin(PVP_TDM) && g.msBotsAvailable() && g.msBotCount() == 1, "TDM starts with the menu bot count");
    std::string why;
    int id = g.msAddBot(PICK_B, SKILL_HARD, &why);
    check(id >= BOT_ID_BASE && g.pvpm.find(id) && g.pvpm.find(id)->team == 1 && g.pvpBotSkill(id) == SKILL_HARD && botEnemies() == 2, "add bot: team, difficulty and a real body");
    check(g.pvpm.find(id) && g.pvpm.find(id)->alive && g.pvpm.find(id)->life > 0, "added bot is spawned");
    g.matchApplied.maxPlayers = 4; g.msAddBot(PICK_A, SKILL_EASY); why.clear(); g.msAddBot(PICK_A, SKILL_EASY, &why);
    check(g.msBotCount() == 3 && !why.empty(), "bot count is capped by maximum players");
    check(g.msRemoveBot(id) && !g.pvpm.find(id) && botEnemies() == 2 && g.msBotCount() == 2, "remove bot");
    check(g.msAddBot(PICK_B, SKILL_NORMAL) == id, "freed bot id is reused");
    g.matchApplied.maxPlayers = 8;
    for (int i = 0; i < 3; i++) g.msAddBot(PICK_A, SKILL_NORMAL);
    g.matchApplied.autoBalance = true;
    const int moved = g.msBalanceBots();
    check(moved > 0 && std::abs(teamCount(0) - teamCount(1)) <= 1, "auto balance moves bots until teams differ by at most one");
    int before = g.msBotCount(); int autoId = g.msAddBot(PICK_A, SKILL_NORMAL);
    check(autoId > 0 && g.msBotCount() == before + 1 && std::abs(teamCount(0) - teamCount(1)) <= 1, "auto balance steers new bots");
    g.matchApplied.autoBalance = false;
    int mover = g.botRoster.front().id; int lifeBefore = g.pvpm.find(mover)->life; int t0 = g.pvpm.find(mover)->team;
    check(g.msSetBotTeam(mover, 1 - t0) && g.pvpm.find(mover)->team == 1 - t0 && g.pvpm.find(mover)->life > lifeBefore, "moving a bot re-spawns it on the other team");
    int localTeam = g.pvpm.find(g.pvpLocalId())->team;
    int mate = -1; for (auto& b : g.botRoster) if (g.pvpm.find(b.id)->team == localTeam) mate = b.id;
    if (mate < 0) { mate = g.botRoster.back().id; g.msSetBotTeam(mate, localTeam); }
    for (auto& p : g.pvpm.pl) p.protectUntil = 0;
    check(!g.pvpDamage(g.pvpLocalId(), mate, 10, false, g.player.pos), "friendly fire off: teammate damage refused");
    g.matchDraft = g.matchApplied; g.matchDraft.friendlyFire = true; g.msApplyDraft();
    check(g.pvpm.friendlyFire && g.pvpDamage(g.pvpLocalId(), mate, 10, false, g.player.pos) && g.pvpm.find(mate)->health < 100, "friendly fire on: teammate takes damage");
    check(g.msRemoveAllBots() > 0 && g.msBotCount() == 0 && botEnemies() == 0 && g.botRoster.empty(), "remove all bots");
    g.matchApplied = Config();
    g.msAddBot(PICK_B, SKILL_EXPERT); g.msAddBot(PICK_B, SKILL_EASY);
    check(begin(PVP_TDM) && g.msBotCount() == 2 && g.pvpBotSkill(g.botRoster[0].id) == SKILL_EXPERT && teamCount(1) == 2, "custom roster survives a match restart");
    int mine = g.pvpm.find(g.pvpLocalId())->team;
    g.matchApplied.allowTeamSwitch = false; check(!g.msSwitchLocalTeam(), "team switching can be locked");
    g.matchApplied.allowTeamSwitch = true; check(g.msSwitchLocalTeam() && g.pvpm.find(g.pvpLocalId())->team == 1 - mine && g.msPendingLocalRespawn, "local team switch");
    g.pvpUpdate(.05f); check(!g.msPendingLocalRespawn, "team switch re-spawns the player");
    g.matchApplied.roundSeconds = 120; begin(PVP_TDM);
    check(g.pvpm.rules == &g.matchRules && g.pvpm.rules->timeLimit[PVP_TDM] == 120 && std::fabs(g.pvpm.timeLeft - 119.95f) < .01f, "round duration override reaches the match clock after the fixture's 50ms tick");
    g.matchDraft = g.matchApplied; g.matchDraft.roundSeconds = 300; g.msApplyDraft();
    check(std::fabs(g.pvpm.timeLeft - 300) < 1.f && g.pvpm.rules->timeLimit[PVP_TDM] == 300, "applying a new duration shifts the running clock");
    g.matchApplied = Config(); g.matchApplied.freezeSeconds = 7; g.matchApplied.roundSeconds = 75; begin(PVP_SND);
    check(g.pvpm.rules->sndFreeze == 7 && g.pvpm.rules->sndRound == 75, "S&D freeze and round overrides");
    g.pvpm.ms.roundLeft = 10; check(g.msRestartRound() && !g.pvpm.ms.roundLive, "restart round");
    for (int i = 0; i < 60; i++) g.pvpm.tick(.05f, noLos);
    check(g.pvpm.ms.roundLive && g.pvpm.ms.roundLeft > 60, "round restarts with a full clock");
    g.matchApplied = Config(); g.matchApplied.infiniteWarmup = true; begin(PVP_TDM);
    float left = g.pvpm.timeLeft; for (int i = 0; i < 40; i++) g.pvpm.tick(.05f, noLos);
    g.pvpm.teamScore[0] = 99999; g.pvpm.checkEnd();
    check(g.pvpm.timeLeft == left && !g.pvpm.over, "infinite warmup freezes the clock and ignores the score limit");
    g.pvpm.teamScore[0] = 5; g.pvpm.teamScore[1] = 2;
    check(g.msEndMatch() && g.pvpm.over && g.pvpm.winnerTeam == 0, "end match: leader wins");
    g.matchApplied = Config(); g.matchApplied.cheats = true; g.matchApplied.godMode = true; begin(PVP_TDM);
    for (auto& p : g.pvpm.pl) p.protectUntil = 0;
    int enemyBot = g.botRoster.empty() ? 20 : g.botRoster[0].id;
    check(!g.pvpDamage(enemyBot, g.pvpLocalId(), 50, false, Vec3()) && g.pvpm.find(g.pvpLocalId())->health == 100, "god mode blocks PvP damage");
    g.matchApplied.godMode = false;
    int localNow = g.pvpm.find(g.pvpLocalId())->team;
    if (g.pvpm.find(enemyBot)->team == localNow) g.msSetBotTeam(enemyBot, 1 - localNow);
    for (auto& p : g.pvpm.pl) p.protectUntil = 0;
    check(g.pvpDamage(enemyBot, g.pvpLocalId(), 50, false, Vec3()) && g.pvpm.find(g.pvpLocalId())->health < 100, "damage works with god mode off");
    g.pvpStop(); g.enemies.clear();
    check(!g.msBotsAvailable(&why) && !why.empty() && g.msAddBot(PICK_A, 1) < 0, "bots refuse outside PvP with a reason");
    g.msScopeReset();
    check(g.matchApplied == Config() && g.botRoster.empty() && !g.botRosterCustom, "new match scope forgets settings and roster");
    if (original) pvpRegisterRules(0, savedRules); else pvpClearRules(0);
    prog::g_prof = profile; prog::g_profDirty = dirty; prog::g_profReadOnly = readOnly;
    logLine("[matchsettings] %s (%d failures)", failures ? "FAILED" : "ALL PASSED", failures);
    return failures;
}
