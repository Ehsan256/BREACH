// Headless SKYFALL checks: Breach.exe --alltests --suites skyfall --mute
#include <memory>
#define private public
#include "game.h"
#undef private
#include "mapdef.h"
#include "skyfall.h"
#include <cmath>

int runSkyfallTests(Game&) {
    int failed = 0, passed = 0;
    auto check = [&](const char* name, bool ok) { (ok ? passed : failed)++; logLine("[skyfall] %s %s", ok ? "PASS" : "FAIL", name); };
    auto close = [](float a, float b) { return std::fabs(a - b) < .01f; };

    // ---- registration
    check("mode id is appended after the shipped modes", PVP_SKYFALL == 19 && PVP_COUNT == 20 && PVP_HVT == 18);
    check("free-for-all fixed arena without drones", pvpIndividualMode(PVP_SKYFALL) && pvpFixedArenaMode(PVP_SKYFALL) && !pvpDronesInMode(PVP_SKYFALL));
    check("map keeps its shipped id", std::string(mapDef(skyfallMapId()).key) == "skyfall" && skyfallMapId() == 36);
    const PvpRules* arena = pvpRulesForMap(skyfallMapId());
    bool only = arena && arena->supports(PVP_SKYFALL);
    for (int m = 0; m < PVP_COUNT; m++) if (m != PVP_SKYFALL) only &= !arena->supports(m);
    check("the platform hosts SKYFALL and nothing else", only);
    bool elsewhere = false;
    for (int m = 0; m < mapDefCount(); m++) if (m != skyfallMapId()) if (const auto* r = pvpRulesForMap(m)) elsewhere |= r->supports(PVP_SKYFALL);
    check("no other map offers SKYFALL", !elsewhere);

    // ---- shrink schedule, spawns, bots
    float next = 0;
    check("full deck for the first minute", close(sky::radiusAt(0), 14) && close(sky::radiusAt(59), 14) && sky::stageAt(59) == 0);
    check("the ring interpolates to each stage", sky::radiusAt(65) < 14 && sky::radiusAt(65) > 10.5f && close(sky::radiusAt(70), 10.5f) && close(sky::radiusAt(240), 5) && sky::stageAt(240) == 4);
    check("five-second warning names the next radius", close(sky::warnIn(57, &next), 3) && close(next, 10.5f) && sky::warnIn(30) < 0);
    check("respawns stay inside the ring", close(sky::clampSpawn({8, 14, 0}, 5).x, 3) && close(sky::clampSpawn({2, 14, 0}, 5).x, 2) && close(sky::spawnRadius(14), 8));
    check("near, far and downward hits all shove the same", close(sky::shove({26, 9, 0}).x, sky::SHOVE_FLAT) && close(sky::shove({.5f, -9, 0}).x, sky::SHOVE_FLAT) && close(sky::shove({5, 4, 0}).y, sky::SHOVE_UP) && close(sky::shove({}).y, sky::SHOVE_UP));
    check("bots recover from the rim and never aim outside", sky::botGoal({13, 14, 0}, {0, 14, 0}, true).x < 11 && sky::botGoal({6, 14, 0}, {12, 14, 0}, true, 14, 1).x <= 13.01f);

    // ---- match rules
    {
        PvpMatch m;
        check("match starts", m.start(*arena, PVP_SKYFALL));
        m.addPlayer(1, 0, "A"); m.addPlayer(2, 1, "B");
        m.spawnNow(1, nullptr); m.spawnNow(2, nullptr);
        m.skyfallKnock(1, 2, W_FLINTKNOCK);
        check("a recent shove credits the ring-out", m.skyfallCredit(2) == 1);
        m.t += sky::KNOCK_CREDIT + 1;
        check("a stale shove is the victim's own fault", m.skyfallCredit(2) == -1);
        check("other weapons cannot score", !m.kill(1, 2, false, W_M4).valid);
        m.kill(1, 2, false, W_FLINTKNOCK);
        check("a ring-out scores one", m.find(1)->score == 1 && m.find(1)->objective == 1);
        m.skyfallKnock(1, 2, -2);
        m.spawnNow(2, nullptr);
        check("a shove never outlives the life it hit", m.skyfallCredit(2) == -1);
        m.kill(-1, 1, false, -1);
        check("falling on your own costs a point", m.find(1)->score == 0);
        m.spawnNow(1, nullptr);
        for (int i = 0; i < sky::TARGET && !m.over; i++) { m.kill(1, 2, false, W_FLINTKNOCK); m.spawnNow(2, nullptr); }
        check("six ring-outs win", m.over && m.winnerPlayer == 1);
        PvpSnapshot decoded;
        check("snapshot round-trips", pvpDecodeState(pvpEncodeState(m.snapshot()).c_str(), decoded) && decoded.mode == PVP_SKYFALL);
        PvpMatch late;
        late.start(*arena, PVP_SKYFALL); late.addPlayer(1, 0, "A"); late.addPlayer(2, 1, "B");
        late.spawnNow(1, nullptr); late.spawnNow(2, nullptr); late.find(2)->score = 2;
        late.timeLeft = .01f; late.tick(.1f, nullptr);
        check("timeout goes to the leader", late.over && late.winnerPlayer == 2);
    }

    // ---- the real game flow, offline with bots
    auto game = std::make_unique<Game>();
    Game& g = *game;
    g.width = 1280; g.height = 720; g.mapIndex = skyfallMapId(); g.gameMode = MODE_DEATHMATCH; g.pvpSel = PVP_SKYFALL;
    g.pvpBotCount = 3; g.botRosterCustom = false;
    g.buildLevel(); g.resetGame(); g.state = ST_PLAY; g.hostilesEnabled = false; g.pvpBotCount = 3; g.clearGameplayInput();
    if (g.pvpStart(PVP_SKYFALL)) g.startPvpBots();
    check("offline match starts on the platform with three bots", g.skyfallOn() && g.pvpm.pl.size() == 4 && g.enemies.size() == 3);
    if (!g.skyfallOn()) return failed;
    check("the Flint-Knock is the whole kit", g.curWeapon == W_FLINTKNOCK && g.weapons[W_FLINTKNOCK].mag == 1 && g.weapons[W_M4].mag == 0 && g.gadgetPoolSize() == 0 && !g.airAvailable());
    bool armed = true;
    for (const auto& e : g.enemies) armed &= e.operatorWeapon == W_FLINTKNOCK;
    check("every bot carries the Flint-Knock", armed);
    const int me = g.pvpLocalId(), foe = g.enemies.front().pvpBotId;
    g.pvpm.find(foe)->protectUntil = 0;
    g.pvpm.find(me)->protectUntil = 0;
    const float before = g.pvpm.find(foe)->health;
    check("rifles cannot hurt anyone here", !g.pvpDamage(me, foe, 50, false, g.player.pos, W_M4));
    check("the ball does token damage and earns credit", g.pvpDamage(me, foe, 68, true, g.player.pos, W_FLINTKNOCK) &&
          close(before - g.pvpm.find(foe)->health, sky::GUN_DAMAGE) && g.pvpm.skyfallCredit(foe) == me);
    g.pvpDamage(me, foe, 85, false, g.player.pos, -2);
    check("melee chips and shoves the bot", close(before - g.pvpm.find(foe)->health, sky::GUN_DAMAGE + sky::CHIP_DAMAGE) && g.enemies.front().launch.active);
    g.pvpm.find(foe)->pos = {0, 2, 20}; g.enemies.front().pos = {0, 2, 20};
    g.skyfallUpdate(.016f);
    check("the fog rings the bot out for the shover", !g.pvpm.find(foe)->alive && g.pvpm.find(me)->score == 1);
    const int deaths = g.pvpm.find(foe)->deaths;
    g.skyfallUpdate(.016f);
    check("one fall is one ring-out", g.pvpm.find(foe)->deaths == deaths);
    // A hit throws a player the same way whether they stood, charged or fled.
    {
        Vec3 out[4]; const Vec3 moving[4] = {{0, 0, 0}, {-6, 0, 0}, {6, 0, 0}, {3, -9, 7}};
        for (int i = 0; i < 4; ++i) {
            g.player.launch = rpg::Launch(); g.player.pos = {0, sky::PLATFORM_Y, 0}; g.player.onGround = true; g.player.vel = moving[i];
            g.flintLaunchVictim(me, flint::enemyKnockback({1, 0, 0}, flint::enemyScale(2.f + i * 8.f)), {-2, sky::PLATFORM_Y, 0});
            out[i] = g.player.vel;
        }
        bool same = close(out[0].x, sky::SHOVE_FLAT) && close(out[0].y, sky::SHOVE_UP);
        for (const Vec3& v : out) same &= close(length(v - out[0]), 0);
        check("every hit throws a player equally, at any range and speed", same);
        // Fly it out: a hit from the centre is big but survivable on the full deck.
        g.player.launch = rpg::Launch(); g.player.pos = {0, sky::PLATFORM_Y, 0}; g.player.onGround = true; g.player.vel = {};
        g.flintLaunchVictim(me, {1, 0, 0}, {-2, sky::PLATFORM_Y, 0});
        for (int i = 0; i < 240 && g.player.launch.active; ++i) g.rpgMoveLaunched(1 / 60.f, 1.8f, .34f);
        logLine("[skyfall] centre hit carries %.2f m", g.player.pos.x);
        check("a centre hit always moves you at least a third of the deck", g.player.pos.x > 7.f && g.player.pos.x < sky::RADIUS && g.player.onGround);
        g.player.launch = rpg::Launch(); g.player.vel = {};
    }
    // Standing outside the shrunken ring: grace first, then the floor goes.
    g.pvpm.t = 80;
    g.player.pos = {13, sky::PLATFORM_Y, 0};
    g.skyfallUpdate(.016f);
    const bool grace = g.pvpm.find(me)->alive;
    g.pvpm.t += sky::OUTSIDE_GRACE + .1f;
    g.skyfallUpdate(.016f);
    check("three seconds outside the ring ends the life", grace && !g.pvpm.find(me)->alive && g.state == ST_DEAD);
    // Bots fight, fall and respawn on their own.
    bool sane = true;
    for (int i = 0; i < 60 * 40 && !g.pvpm.over; i++) {
        g.updatePvpBots(1 / 60.f);
        g.skyfallUpdate(1 / 60.f);
        g.pvpm.tick(1 / 60.f, [&](const Vec3& a, const Vec3& b) { return g.lineOfSight(a, b); });
        for (const auto& e : g.enemies) sane &= std::isfinite(e.pos.x + e.pos.y + e.pos.z);
    }
    int activity = 0;
    for (const auto& p : g.pvpm.pl) if (p.id != me) activity += p.kills + p.deaths + p.shots;
    check("bots keep fighting with finite positions", sane && activity > deaths + 3);
    g.pvpStop();
    logLine("[skyfall] %d passed, %d failed", passed, failed);
    return failed;
}
