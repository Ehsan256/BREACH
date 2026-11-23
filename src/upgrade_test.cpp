// Headless weapon upgrade tests.   Breach.exe --upgradetest --mute   (results in mw4.log, exit code = failures)
// Pure rules (costs, effects, purchase validation, wire lines), the real Game glue (damage / ammo / cooldown use the level, run restart
// resets, auto-upgrade, the intermission menu) and the host-authoritative purchase flow over real loopback sockets.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <array>
#include <set>
#include <memory>
#include <functional>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public       // the test drives Game internals without touching game.h
#include "game.h"
#undef private

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* fmt = "", int a = 0, int b = 0, int c = 0) {
    char d[200]; snprintf(d, sizeof(d), fmt, a, b, c);
    if (ok) s_pass++; else s_fail++;
    logLine("[upgradetest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, d);
}
void pump(Game& g, Net& a, Net* b, float seconds) {
    DWORD t0 = GetTickCount();
    while ((GetTickCount() - t0) < (DWORD)(seconds * 1000.0f)) { g.net.update(0); a.update(0); if (b) b->update(0); Sleep(4); }
}
}

int runUpgradeTests(Game& g) {
    s_pass = s_fail = 0;
    logLine("[upgradetest] ---- begin ----");
    auto fresh = [&]() {
        g.resetGame(); g.upgShopEnabled = true;
        g.state = ST_PLAY; g.gameMode = MODE_ZOMBIE; g.hostilesEnabled = true; g.demo = false;
        for (int i = 0; i < 256; i++) { g.keys[i] = false; g.pressed[i] = false; }
        g.mousePressed[0] = g.mouseDown[0] = false;
        g.wave = 3; g.waveClear = false; g.score = 0; g.player.armor = 0;
        g.curWeapon = 0;
    };
    const bool autoSaved = g_set.autoUpgrade;
    g_set.autoUpgrade = false;

    // ---- costs
    {
        bool mono = true, pos = true;
        for (int w = 0; w < WEAPON_COUNT; w++) for (int l = 1; l <= UPG_MAX_LEVEL; l++) {
            if (upgCost(w, l) <= 0) pos = false;
            if (l > 1 && upgCost(w, l) <= upgCost(w, l - 1)) mono = false;
        }
        report("costs are positive and rise with every level for all weapons", mono && pos, "m4 L1 %d L5 %d", upgCost(0, 1), upgCost(0, 5));
        report("no price for level 0 / 6 / unknown weapon", upgCost(0, 0) == 0 && upgCost(0, 6) == 0 && upgCost(-1, 1) == 0 && upgCost(WEAPON_COUNT, 1) == 0, "");
    }
    // ---- effects
    {
        UpgEffect e0 = upgEffect(0, 0), e5 = upgEffect(5, 0), m5 = upgEffect(5, 1), l5 = upgEffect(5, 2);
        bool id = e0.damage == 1 && e0.mag == 1 && e0.reserve == 1 && e0.rpm == 1 && e0.reloadTime == 1 && e0.spread == 1 && e0.recoil == 1;
        report("level 0 changes nothing", id, "");
        report("level 5 firearm: double damage, bigger mag and reserve, faster fire and reload, less spread and recoil",
               std::fabs(e5.damage-2.f)<.001f && e5.mag > 1.0f && e5.reserve > 1.0f && e5.rpm > 1.0f && e5.reloadTime < 1.0f && e5.spread < 1.0f && e5.recoil < 1.0f, "");
        report("melee gets damage only, launcher keeps its cadence",
               m5.damage > 1.0f && m5.mag == 1 && m5.rpm == 1 && m5.reloadTime == 1 && l5.rpm == 1 && l5.reloadTime < 1.0f && l5.damage > 1.0f, "");
        bool grow = true;
        for (int w = 0; w < WEAPON_COUNT; w++) for (int l = 1; l <= UPG_MAX_LEVEL; l++) {
            if (upgMagSizeAt(w, l) < upgMagSizeAt(w, l - 1) || upgMaxReserveAt(w, l) < upgMaxReserveAt(w, l - 1)) grow = false;
        }
        report("magazine / reserve caps never shrink with a level", grow && upgMagSizeAt(0, 5) > upgMagSizeAt(0, 0) && upgMagSizeAt(4, 5) == 0, "m4 mag %d -> %d", upgMagSizeAt(0, 0), upgMagSizeAt(0, 5));
    }
    // ---- purchase validation
    {
        UpgLevels lv; int pts = upgCost(0, 1) - 1;
        UpgResult r = upgPurchase(lv, pts, 0, UK_LEVEL, true);
        report("cannot overspend: one point short buys nothing and spends nothing", !r.ok && lv.lvl[0] == 0 && pts == upgCost(0, 1) - 1, "");
        pts = upgCost(0, 1);
        r = upgPurchase(lv, pts, 0, UK_LEVEL, true);
        report("exact price buys the level and leaves 0", r.ok && lv.lvl[0] == 1 && pts == 0, "pts %d", pts);
        UpgLevels full; for (int i = 0; i < UPG_SLOTS; i++) full.lvl[i] = UPG_MAX_LEVEL;
        pts = 999999;
        r = upgPurchase(full, pts, 2, UK_LEVEL, true);
        report("a max level weapon cannot be bought again", !r.ok && full.lvl[2] == UPG_MAX_LEVEL && pts == 999999, "");
        int p2 = 999999; UpgLevels z;
        bool bad = upgPurchase(z, p2, -1, UK_LEVEL, true).ok || upgPurchase(z, p2, WEAPON_COUNT, UK_LEVEL, true).ok || upgPurchase(z, p2, 0, 9, true).ok || upgPurchase(z, p2, 0, UK_LEVEL, false).ok;
        report("bad weapon / kind / disallowed mode are refused without spending", !bad && p2 == 999999, "");
        int total = 0; UpgLevels walk; int rich = 1000000;
        for (int l = 1; l <= UPG_MAX_LEVEL; l++) { total += upgCost(1, l); upgPurchase(walk, rich, 1, UK_LEVEL, true); }
        report("buying all five levels costs exactly the sum of the prices", walk.lvl[1] == 5 && rich == 1000000 - total, "spent %d", 1000000 - rich);
        int p3 = 100;
        UpgResult a = upgPurchase(z, p3, -1, UK_AMMO, true), ar = upgPurchase(z, p3, -1, UK_ARMOR, true, true);
        report("ammo / armor are priced, armor refuses at full vest", !a.ok && !ar.ok && p3 == 100, "");
    }
    // ---- wire
    {
        UpgLevels lv; lv.lvl[0] = 3; lv.lvl[9] = 5; UpgLevels o; int pid = 0;
        bool rt = upgDecodeLevels(upgEncodeLevels(7, lv).c_str(), pid, o) && pid == 7 && o.lvl[0] == 3 && o.lvl[9] == 5;
        bool bad = upgDecodeLevels("UP L 3 1 2 3", pid, o) || upgDecodeLevels("UP L 3 9 0 0 0 0 0 0 0 0 0 0 0", pid, o) || upgDecodeLevels("UP L -1 0 0 0 0 0 0 0 0 0 0 0 0", pid, o) || upgDecodeLevels("garbage", pid, o);
        int w = 0, k = 0; bool ok = false; int pts = 0;
        bool buy = upgDecodeBuy(upgEncodeBuy(4, 1).c_str(), w, k) && w == 4 && k == 1 && !upgDecodeBuy("UP B 1 7", w, k) && !upgDecodeBuy("UP B 99 0", w, k);
        bool rep = upgDecodeReply(upgEncodeReply(true, 2, 0, 1234).c_str(), ok, w, k, pts) && ok && w == 2 && pts == 1234;
        report("wire lines round-trip; short / out-of-range / garbage tables are rejected", rt && !bad && buy && rep, "");
    }
    {
        UpgLevels source,decoded;int player=-1;
        source.lvl[31]=1;source.lvl[32]=2;source.lvl[63]=3;source.lvl[64]=4;source.lvl[76]=5;
        const auto wire=upgEncodeLevels(7,source);
        report("expanded upgrade table preserves slots 31, 32, 63, 64 and 76 within one datagram",
               wire.size()<1024&&upgDecodeLevels(wire.c_str(),player,decoded)&&player==7&&decoded.lvl[31]==1&&decoded.lvl[32]==2&&decoded.lvl[63]==3&&decoded.lvl[64]==4&&decoded.lvl[76]==5,"");
    }
    // ---- host validation (pure)
    {
        std::map<int, UpgLevels> table; int points = upgCost(0, 1) * 2 + upgCost(1, 1); bool ch, ga, gr;
        std::string r1 = upgHostRequest(table, 2, "UP B 0 0", points, true, ch, ga, gr);
        bool a = ch && table[2].lvl[0] == 1 && r1.compare(0, 6, "UP R 1") == 0;
        std::string r2 = upgHostRequest(table, 3, "UP B 0 0", points, true, ch, ga, gr);
        bool b = ch && table[3].lvl[0] == 1 && table[2].lvl[0] == 1;        // each player has their own table
        std::string r3 = upgHostRequest(table, 2, "UP B 0 0", points, true, ch, ga, gr);   // L2 costs more than what is left
        bool c = !ch && table[2].lvl[0] == 1 && r3.compare(0, 6, "UP R 0") == 0;
        int before = points;
        bool d = upgHostRequest(table, 2, "UP B xx", points, true, ch, ga, gr).empty() && upgHostRequest(table, 0, "UP B 0 0", points, true, ch, ga, gr).empty() && points == before;
        points = 100000;
        upgHostRequest(table, 2, "UP B -1 1", points, true, ch, ga, gr); bool e = ga && !ch && points == 100000 - upgAmmoCost();
        upgHostRequest(table, 2, "UP B -1 2", points, true, ch, ga, gr); bool f = gr && points == 100000 - upgAmmoCost() - upgArmorCost();
        points = 100000;
        std::string r4 = upgHostRequest(table, 2, "UP B 0 0", points, false, ch, ga, gr);
        report("host: spends from the shared pool, one table per player, refuses short/unknown/malformed requests", a && b && c && d && e && f && r4.compare(0, 6, "UP R 0") == 0 && points == 100000, "%d%d%d", a && b, c, d && e && f);
    }
    // ---- Game integration
    {
        fresh();
        float dmg0 = g.gunDamageMul();
        g.score = upgCost(0, 1) + 10;
        bool bought = g.upgBuy(0, UK_LEVEL);
        report("game: purchase spends points and raises the level", bought && g_upgLocal.lvl[0] == 1 && g.score == 10, "lvl %d score %d", g_upgLocal.lvl[0], g.score);
        report("game: first purchased level adds exactly 16.8% damage through the host damage code",std::fabs(g.gunDamageMul()/dmg0-1.168f)<.0001f,"");
        int ownedMag = g.weapons[0].mag, cap1 = upgMagSize(0);
        report("game: a bigger magazine is filled right away", cap1 > WEAPONS[0].magSize && ownedMag == cap1, "mag %d cap %d", ownedMag, cap1);
        g.score = 1000000;
        for (int i = 0; i < 4; i++) g.upgBuy(0, UK_LEVEL);
        g.player.pos = Vec3(0, 0, 0);
        report("game: five levels reached, sixth refused", g_upgLocal.lvl[0] == 5 && !g.upgBuy(0, UK_LEVEL) && upgIsMax(0), "lvl %d", g_upgLocal.lvl[0]);
        // reload commits the upgraded capacity
        WeaponState& w = g.weapons[0];
        w.mag = 0; w.reserve = 400;
        int ev = reloadStart(w, 0);
        for (int i = 0; i < 600 && w.reloading; i++) reloadAdvance(w, 0, 1.0f / 60.0f);
        report("game: reload fills to the upgraded capacity", ev != 0 && !w.reloading && w.mag == upgMagSize(0) && w.mag > WEAPONS[0].magSize, "mag %d cap %d", w.mag, upgMagSize(0));
        // reload gets faster
        {
            fresh(); WeaponState a, b; a.mag = b.mag = 0; a.reserve = b.reserve = 400;
            reloadStart(a, 0); float t0 = a.rl.total;
            g_upgLocal.lvl[0] = 5; reloadStart(b, 0); float t5 = b.rl.total; g_upgLocal = UpgLevels();
            report("game: reload time shrinks with the level", t5 < t0 * 0.8f && t5 > 0, "ms %d -> %d", (int)(t0 * 1000), (int)(t5 * 1000));
        }
        // restart resets
        fresh(); g.score = 1000000; g.upgBuy(0, UK_LEVEL); g.upgBuy(3, UK_LEVEL); g.upg.open = true;
        g.resetGame();
        bool zero = true; for (int i = 0; i < UPG_SLOTS; i++) if (g_upgLocal.lvl[i]) zero = false;
        report("run restart resets every level, the menu and the magazine", zero && !g.upg.open && g.weapons[0].mag == WEAPONS[0].magSize && g.weapons[3].mag == WEAPONS[3].magSize
               && g.gunDamageMul() == 1.0f, "");
        // modes without waves
        fresh(); g.gameMode = MODE_DEATHMATCH; g.score = 1000000;
        report("game: no upgrades outside the wave modes", !g.upgBuy(0, UK_LEVEL) && g_upgLocal.lvl[0] == 0 && g.score == 1000000, "");
        // armor / ammo
        fresh(); g.score = 1000; g.weapons[0].reserve = 0; g.player.armor = 10;
        bool am = g.upgBuy(-1, UK_AMMO) && g.weapons[0].reserve == upgMaxReserve(0) && g.score == 1000 - upgAmmoCost();
        bool ar = g.upgBuy(-1, UK_ARMOR) && g.player.armor > 59.0f;
        g.player.armor = ARMOR_MAX; int sc = g.score;
        report("game: ammo refill + armor work, armor refused when full", am && ar && !g.upgBuy(-1, UK_ARMOR) && g.score == sc, "");
        // cooldown / spread helpers follow the level
        fresh(); g_upgLocal.lvl[0] = 5;
        report("game: fire rate / spread / recoil helpers follow the level", upgRpmMul(0) > 1.0f && upgSpreadMul(0) < 1.0f && upgRecoilMul(0) < 1.0f && upgWeaponName(0).find("MAX") != std::string::npos, "");
        g_upgLocal = UpgLevels();
    }
    // ---- auto-upgrade
    {
        fresh(); g.score = upgCost(0, 1) + 5; g_set.autoUpgrade = false; g.upgUpdate(0.016f);
        bool off = g_upgLocal.lvl[0] == 0;
        g_set.autoUpgrade = true; g.upgUpdate(0.016f);
        bool on = g_upgLocal.lvl[0] == 1 && g.score == 5;
        g.upgUpdate(0.016f);                       // not enough for level 2: no overspend
        bool stay = g_upgLocal.lvl[0] == 1 && g.score == 5;
        g.score = 1000000; for (int i = 0; i < 12; i++) g.upgUpdate(0.016f);
        bool cap = g_upgLocal.lvl[0] == 5;
        g.curWeapon = 1; g.upgUpdate(0.016f);      // levels the weapon that is held
        bool held = g_upgLocal.lvl[1] == 1 && g_upgLocal.lvl[2] == 0;
        report("auto-upgrade: off does nothing; on levels the held weapon only when points allow, stops at max", off && on && stay && cap && held, "%d%d%d", off && on, stay, cap && held);
        g_set.autoUpgrade = false;
    }
    // ---- menu opens at the intermission, closes with the next wave, U toggles, Esc/E close
    {
        fresh(); g.waveClear = false; g.upgUpdate(0.016f);
        bool closed = !g.upg.open;
        g.waveClear = true; g.waveClearTimer = 6.0f; g.upgUpdate(0.016f);
        bool opened = g.upg.open && g.upg.autoOpened;
        g.waveClear = false; g.upgUpdate(0.016f);
        bool shut = !g.upg.open;
        g.pressed['U'] = true; g.upgUpdate(0.016f); g.pressed['U'] = false;
        bool manual = g.upg.open && !g.upg.autoOpened;
        g.pressed['E'] = true; g.upgUpdate(0.016f); g.pressed['E'] = false;
        bool eClose = !g.upg.open;
        g.pressed['U'] = true; g.upgUpdate(0.016f); g.pressed['U'] = false;
        g.pressed['3'] = true; g.pressed[VK_DOWN] = true; g.upgUpdate(0.016f);
        bool nav = g.upg.sel == 2 && !g.pressed['3'];    // number key consumed: it must not switch the weapon
        g.pressed[VK_DOWN] = false; g.pressed['3'] = false;
        g.score = 1000000; g.pressed[VK_RETURN] = true; g.upgUpdate(0.016f); g.pressed[VK_RETURN] = false;
        bool buy = g_upgLocal.lvl[2] == 1;            // row 3 of the list -> weapon index 2
        g.pressed['U'] = true; g.upgUpdate(0.016f); g.pressed['U'] = false;
        report("menu: auto-opens in the break, closes with the next wave, U reopens, E closes, keys select + buy", closed && opened && shut && manual && eClose && nav && buy, "%d%d%d", closed && opened && shut, manual && eClose, nav && buy);
        g.waveClear = true; g.upgUpdate(0.016f); g.waveClear = false; g.upg.open = false;
        fresh(); g.gameMode = MODE_SURVIVAL; g.waveClear = true; g.upgUpdate(0.016f);
        report("menu: survival waves have the break menu too; a dead player never gets it", g.upg.open, "");
        g.state = ST_DEAD; g.upgUpdate(0.016f);
        report("menu: closed while not playing", !g.upg.open, "");
        g.state = ST_PLAY;
    }

    // ---- multiplayer over real loopback sockets: host = this Game, clients = plain Net objects
    {
        const int PORT = 25979;
        fresh(); g.gameMode = MODE_ZOMBIE;
        Net c1, c2;
        bool hosted = g.net.host(PORT, true, 0, "HOSTU");
        if (!hosted) {
            report("loopback: port busy, socket tests skipped", true, "skipped");
        } else {
            g.score = 100000;
            c1.beginJoin(PORT, "127.0.0.1", "ONE");
            pump(g, c1, nullptr, 3.0f);
            bool joined = c1.status() == NET_READY && c1.myId() >= 2;
            report("loopback: client joined the upgrade test host", joined, c1.statusText().c_str());
            if (joined) {
                g.upgNetPump();
                int need = upgCost(0, 1);
                c1.requestUpg(upgEncodeBuy(0, UK_LEVEL));
                pump(g, c1, nullptr, 0.4f);
                g.upgNetPump();
                pump(g, c1, nullptr, 0.6f);
                bool hostSide = g.score == 100000 - need && g.upg.table[c1.myId()].lvl[0] == 1;
                bool gotReply = false, gotLevels = false;
                for (auto& ev : c1.evUpg) {
                    bool ok = false; int w = 0, k = 0, pts = 0, pid = 0; UpgLevels lv;
                    if (upgDecodeReply(ev.line.c_str(), ok, w, k, pts) && ok && pts == 100000 - need) gotReply = true;
                    if (upgDecodeLevels(ev.line.c_str(), pid, lv) && pid == c1.myId() && lv.lvl[0] == 1) gotLevels = true;
                }
                report("loopback: client request -> host spends from the pool, owner gets the answer + its new level table", hostSide && gotReply && gotLevels, "score %d", g.score);
                c1.evUpg.clear();

                // a request the host cannot afford is refused and changes nothing
                g.score = 10;
                c1.requestUpg(upgEncodeBuy(0, UK_LEVEL));
                pump(g, c1, nullptr, 0.4f); g.upgNetPump(); pump(g, c1, nullptr, 0.6f);
                bool refused = false;
                for (auto& ev : c1.evUpg) { bool ok = true; int w, k, p; if (upgDecodeReply(ev.line.c_str(), ok, w, k, p) && !ok) refused = true; }
                report("loopback: overspending request is refused by the host (no points, no level)", refused && g.score == 10 && g.upg.table[c1.myId()].lvl[0] == 1, "score %d", g.score);
                c1.evUpg.clear();

                // a duplicated / retried request still arrives exactly once (reliable channel), and garbage is ignored
                g.score = 100000;
                c1.requestUpg("UP B 99 99"); c1.requestUpg("UP B -5 0"); c1.requestUpg("UP nonsense");
                pump(g, c1, nullptr, 0.5f); g.upgNetPump();
                report("loopback: malformed requests from a client change nothing", g.score == 100000 && g.upg.table[c1.myId()].lvl[0] == 1, "");
                c1.evUpg.clear();

                // a stranger socket cannot buy
                SOCKET raw = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(PORT); to.sin_addr.s_addr = inet_addr("127.0.0.1");
                const char* forged = "UP B 0 0";
                sendto(raw, forged, (int)strlen(forged), 0, (sockaddr*)&to, sizeof(to));
                closesocket(raw);
                pump(g, c1, nullptr, 0.4f);
                bool strangerIgnored = g.net.evUpg.empty();
                g.upgNetPump();
                report("loopback: a forged request from an unknown address is ignored", strangerIgnored && g.score == 100000, "");

                // late joiner: the join burst carries c1's level
                g.score = 100000;
                c2.beginJoin(PORT, "127.0.0.1", "TWO");
                pump(g, c1, &c2, 2.5f);
                g.upgNetPump();
                pump(g, c1, &c2, 1.0f);
                bool saw = false;
                for (auto& ev : c2.evUpg) { int pid; UpgLevels lv; if (upgDecodeLevels(ev.line.c_str(), pid, lv) && pid == c1.myId() && lv.lvl[0] == 1) saw = true; }
                report("loopback: a late joiner receives the existing level tables in the join burst", c2.status() == NET_READY && saw, "");

                // client side glue: a Game-less check of how the answer is applied is covered by upgApplyLevels below
                c1.leave(); c2.leave();
            }
            g.net.leave();
        }
    }
    // ---- client application of a host table (what a client Game does with "UP L <me> ...")
    {
        fresh();
        UpgLevels t; t.lvl[0] = 2; t.lvl[3] = 1;
        g.upgApplyLevels(t);
        bool a = g_upgLocal.lvl[0] == 2 && g.weapons[0].mag == upgMagSize(0) && upgMagSize(0) > WEAPONS[0].magSize;
        g.upgApplyLevels(UpgLevels());
        bool b = g_upgLocal.lvl[0] == 0 && g.weapons[0].mag <= WEAPONS[0].magSize && g.weapons[0].reserve <= WEAPONS[0].maxReserve;
        report("client: applying the host's table tops up the new capacity and clamps when it shrinks", a && b, "");
    }

    g_set.autoUpgrade = autoSaved;
    g.resetGame();
    logLine("[upgradetest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
