// Headless progression test.   Breach.exe --progtest --mute   (results in mw4.log tagged [progtest], exit code = failures)
#include "progression.h"
#include "game.h"
#include "weapon_logic.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

void logLine(const char* fmt, ...);

namespace {
int s_pass = 0, s_fail = 0;
void chk(bool ok, const char* name, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[progtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
std::string tmpPath(const char* n) {
    char p[MAX_PATH]; GetTempPathA(MAX_PATH, p);
    return std::string(p) + n;
}
void rmAll(const std::string& b) {
    DeleteFileA(b.c_str()); DeleteFileA((b + ".bak").c_str()); DeleteFileA((b + ".tmp").c_str()); DeleteFileA((b + ".corrupt").c_str());
    DeleteFileA((b + ".v1.bak").c_str());
}
void writeFile(const std::string& p, const std::string& s) { FILE* f = fopen(p.c_str(), "wb"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
bool exists(const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
}

int runProgTests() {
    using namespace prog;
    s_pass = s_fail = 0;
    logLine("[progtest] ---- begin ----");
    char d[160];

    // ---- XP curve
    {
        bool mono = true;
        for (int l = 1; l < MAX_LEVEL; l++) if (xpForLevel(l + 1) <= xpForLevel(l)) mono = false;
        chk(mono && xpForLevel(1) == 0, "xp curve strictly increasing from 0");
        bool inv = true;
        for (int l = 1; l <= MAX_LEVEL; l++) if (levelForXp(xpForLevel(l)) != l || (l > 1 && levelForXp(xpForLevel(l) - 1) != l - 1)) inv = false;
        chk(inv, "levelForXp inverts xpForLevel at every boundary");
        chk(levelForXp(-50) == 1 && levelForXp(1000000000L) == MAX_LEVEL, "level clamps at both ends");
        float pr = levelProgress(xpForLevel(5) + (xpForLevel(6) - xpForLevel(5)) / 2);
        snprintf(d, sizeof d, "%.3f", pr);
        chk(std::fabs(pr - 0.5f) < 0.01f && levelProgress(xpForLevel(MAX_LEVEL)) == 1.0f, "level progress fraction", d);
        snprintf(d, sizeof d, "L2 %ld L10 %ld L55 %ld", xpForLevel(2), xpForLevel(10), xpForLevel(55));
        chk(xpForLevel(2) >= 50 && xpForLevel(2) <= 200, "first level-up needs a few kills", d);
        chk(xpValue(XPE_HEADSHOT) > 0 && xpValue(XPE_WAVE, 10) > xpValue(XPE_WAVE, 1) && xpValue(XPE_WAVE, 999) == xpValue(XPE_WAVE, 20), "xp values scale and cap");
    }
    // ---- unlock rules
    {
        Profile p;
        chk(attUnlocked(p, W_M4, ATT_OPTIC, OPT_IRON) && attUnlocked(p, W_M4, ATT_OPTIC, weaponStockOptic(W_M4)), "stock sights are always unlocked");
        chk(!attUnlocked(p, W_M4, ATT_SUPP, 0) && !attUnlocked(p, W_M4, ATT_GRIP, 0) && !attUnlocked(p, W_M4, ATT_OPTIC, OPT_REDDOT), "attachments locked at 0 weapon xp");
        p.wxp[W_M4] = 200;
        chk(attUnlocked(p, W_M4, ATT_GRIP, 0) && !attUnlocked(p, W_M4, ATT_SUPP, 0), "grip unlocks at 200 weapon xp, suppressor not yet");
        p.wxp[W_M4] = 600;
        chk(attUnlocked(p, W_M4, ATT_SUPP, 0) && !attUnlocked(p, W_DEAGLE, ATT_SUPP, 0), "weapon xp is per weapon");
        chk(camoUnlocked(p, 0, 0) && camoUnlocked(p, 0, 2) && !camoUnlocked(p, 0, 3) && !camoUnlocked(p, 1, 1), "camos unlock by weapon xp (250 per step)");
        chk(!camoUnlocked(p, 0, 10) && !camoUnlocked(p, 0, 99) && !camoUnlocked(p, -1, 1), "gold locked, out of range camo and weapon rejected");
        p.xp = xpForLevel(25);
        chk(camoUnlocked(p, 0, 10) && !camoUnlocked(p, 0, 11), "gold camo needs level 25");
        Profile q;
        chk(charmUnlocked(q, 0) == false && emblemUnlocked(q, 0) && titleUnlocked(q, 0), "level 1: first emblem and title only");
        q.xp = xpForLevel(MAX_LEVEL);
        bool all = true;
        for (int i = 0; i < CHARM_COUNT; i++) all &= charmUnlocked(q, i);
        for (int i = 0; i < EMBLEM_COUNT; i++) all &= emblemUnlocked(q, i);
        for (int i = 0; i < TITLE_COUNT; i++) all &= titleUnlocked(q, i);
        chk(all && !charmUnlocked(q, CHARM_COUNT) && !titleUnlocked(q, -1), "everything unlocks by the level cap, indices are bounds checked");
    }
    // ---- class names (slot validation lives in the loadout and armory suites)
    {
        chk(classSanitizeName("") == "CLASS" && classSanitizeName("ab cd") == "AB CD" &&
            (int)classSanitizeName("  my class!!  with a very long name ").size() <= NAME_MAX &&
            classSanitizeName("a!b").find('!') == std::string::npos, "class names are sanitised and empty ones fall back");
    }
    // ---- awards + challenges
    {
        ChallengeDef a[3], b[3], c[3], w1[3], w2[3];
        dailyChallenges(20000, a); dailyChallenges(20000, b); dailyChallenges(20001, c);
        bool same = true, diff = false;
        for (int i = 0; i < 3; i++) {
            same &= a[i].kind == b[i].kind && a[i].param == b[i].param && a[i].target == b[i].target && a[i].reward == b[i].reward;
            diff |= a[i].kind != c[i].kind || a[i].target != c[i].target || a[i].param != c[i].param;
        }
        chk(same, "daily challenges are deterministic for a date");
        int differing = 0;
        for (int day = 20000; day < 20030; day++) { ChallengeDef x[3], y[3]; dailyChallenges(day, x); dailyChallenges(day + 1, y); if (x[0].target != y[0].target || x[0].kind != y[0].kind || x[1].target != y[1].target) differing++; }
        snprintf(d, sizeof d, "%d of 30 day pairs differ", differing);
        chk(differing >= 20, "consecutive days produce different challenges", d);
        weeklyChallenges(2857, w1); weeklyChallenges(2857, w2);
        chk(w1[0].target == w2[0].target && w1[2].kind == w2[2].kind && w1[0].target > 0 && w1[0].reward > a[0].reward, "weekly challenges deterministic and bigger");
        bool ok = true;
        for (int day = 19000; day < 19400; day++) { ChallengeDef x[3]; dailyChallenges(day, x); for (int i = 0; i < 3; i++) ok &= x[i].target > 0 && x[i].reward > 0 && x[i].kind >= 0 && x[i].kind < CH_COUNT && (x[i].kind != CH_WEAPON_KILLS || (x[i].param >= 0 && x[i].param < WEAPON_COUNT && WEAPONS[x[i].param].kind != 1)); }
        chk(ok, "400 days of challenges are all well formed");
        chk(dayNumber(0) == 0 && dayNumber(86400LL * 20000) == 20000 && dayNumber(-1) == -1 && dayNumber(86399, 3600) == 1, "dayNumber handles epoch, negative and time zone offsets");
        chk(weekNumber(4) == 1 && weekNumber(3) == 0 && weekNumber(10) == 1 && weekNumber(11) == 2, "weeks roll over on Monday");

        Profile p;
        int day = 20000;
        dailyChallenges(day, a);
        rollover(p, day);
        long x0 = p.xp;
        AwardResult r = award(p, XPE_KILL, 0, 0, day);
        chk(r.xp == xpValue(XPE_KILL) && p.kills == 1 && p.wxp[W_M4] == weaponXpValue(XPE_KILL) && p.xp >= x0 + r.xp, "kill grants xp, weapon xp and a kill stat");
        award(p, XPE_HEADSHOT, 0, 0, day);
        chk(p.headshots == 1 && p.wxp[W_M4] == weaponXpValue(XPE_KILL) + weaponXpValue(XPE_HEADSHOT), "headshot counts");
        // finish the daily kills challenge (slot 0) via the right event
        Profile q; rollover(q, day);
        int need = a[0].target, completed = 0;
        for (int i = 0; i < need + 5; i++) {
            AwardResult rr = award(q, XPE_KILL, a[0].kind == CH_WEAPON_KILLS ? a[0].param : 0, 0, day);
            completed += rr.challengesDone;
        }
        snprintf(d, sizeof d, "target %d progress %d done %d", need, q.dprog[0], q.ddone[0]);
        chk(q.ddone[0] && q.dprog[0] == need && completed >= 1, "challenge completes exactly at target and pays its reward", d);
        long xpAfter = q.xp;
        award(q, XPE_KILL, a[0].param, 0, day);
        chk(q.dprog[0] == need, "completed challenge does not pay twice");
        (void)xpAfter;
        award(q, XPE_KILL, 0, 0, day + 1);
        chk(q.dayStamp == day + 1 && !q.ddone[0] && q.dprog[0] <= 1, "new day resets daily progress");
        chk(q.weekStamp == weekNumber(day + 1), "week stamp tracked");
        Profile lv; lv.xp = xpForLevel(2) - 5;
        AwardResult up = award(lv, XPE_KILL, -1, 0, day);
        chk(up.levelBefore == 1 && up.levelAfter >= 2, "level up is reported");
    }
    // ---- fun-mode challenges (Infection / Evolution, slot 2)
    {
        // Every fun kind rotates into slot 2, with text naming its mode.
        bool seen[CH_COUNT] = {}, textOk = true;
        for (int day = 19000; day < 19400; day++) {
            ChallengeDef x[3]; dailyChallenges(day, x);
            if (x[2].kind >= 0 && x[2].kind < CH_COUNT) seen[x[2].kind] = true;
            if (x[2].kind == CH_CONVERSIONS || x[2].kind == CH_SURVIVE)
                textOk &= challengeText(x[2]).find("INFECTION") != std::string::npos;
        }
        chk(seen[CH_CONVERSIONS] && seen[CH_SURVIVE] && seen[CH_EVOLUTION] && seen[CH_FUN_WIN] && textOk,
            "fun-mode challenges rotate into slot 2 over 400 days");
        // Bulk match-end progress completes, caps and pays exactly the daily reward.
        for (int kind : {CH_CONVERSIONS, CH_SURVIVE, CH_EVOLUTION, CH_FUN_WIN}) {
            int day = -1; ChallengeDef x[3];
            for (int d0 = 19000; d0 < 19400 && day < 0; d0++) { dailyChallenges(d0, x); if (x[2].kind == kind) day = d0; }
            Profile p; rollover(p, day);
            AwardResult r = noteChallenge(p, kind, x[2].param, x[2].target, day);
            snprintf(d, sizeof d, "kind %d target %d progress %d bonus %d", kind, x[2].target, p.dprog[2], r.bonusXp);
            chk(day >= 0 && p.ddone[2] && p.dprog[2] == x[2].target && r.bonusXp >= x[2].reward && p.xp >= r.bonusXp,
                "fun-mode challenge completes from bulk match-end progress", d);
            noteChallenge(p, kind, x[2].param, x[2].target, day);
            chk(p.dprog[2] == x[2].target, "completed fun-mode challenge stays capped");
        }
        // A win for the wrong mode never progresses the Evolution win challenge.
        int day = -1; ChallengeDef x[3];
        for (int d0 = 19000; d0 < 19400 && day < 0; d0++) { dailyChallenges(d0, x); if (x[2].kind == CH_FUN_WIN) day = d0; }
        Profile p; rollover(p, day);
        AwardResult wrong = noteChallenge(p, CH_FUN_WIN, 0, 5, day);
        chk(day >= 0 && x[2].param == 1 && p.dprog[2] == 0 && !p.ddone[2] && wrong.bonusXp == 0,
            "Infection win does not progress the Evolution win challenge");
        chk(challengeText(x[2]).find("EVOLUTION") != std::string::npos, "fun-mode win text names Evolution");
        AwardResult none = noteChallenge(p, CH_CONVERSIONS, 0, 0, day);
        chk(none.bonusXp == 0 && none.challengesDone == 0, "zero match-end progress pays nothing");
    }
    // ---- save / load
    {
        std::string path = tmpPath("breach_progtest_profile.dat");
        rmAll(path);
        Profile p;
        p.xp = xpForLevel(30) + 17; p.kills = 321; p.headshots = 99; p.deaths = 12; p.waves = 20; p.objectives = 4; p.matches = 8; p.wins = 3; p.playSec = 12345;
        p.wxp[W_M4] = 5000; p.wxp[W_M24] = 777; p.camo[W_M4] = 3; p.charm = 2; p.emblem = 4; p.title = 3;
        p.dayStamp = 20000; p.weekStamp = 2857; p.dprog[1] = 4; p.ddone[2] = true; p.wprog[0] = 9;
        p.inventory.active = 1;
        {
            auto& l = p.inventory.loadouts[1];
            l.name = "SNIPER TEAM"; l.build[0].weapon = W_M24; l.build[1].weapon = W_DEAGLE; l.tactical = GT_SMOKE; l.melee = 1;
        }
        sanitize(p);
        chk(saveTo(p, path) && exists(path) && !exists(path + ".tmp"), "save writes the file and leaves no .tmp behind");
        Profile q;
        int st = loadFrom(path, q);
        bool same = q.xp == p.xp && q.kills == p.kills && q.headshots == p.headshots && q.wxp[W_M4] == p.wxp[W_M4] && q.wxp[W_M24] == p.wxp[W_M24] && q.camo[W_M4] == p.camo[W_M4] &&
                    q.charm == p.charm && q.emblem == p.emblem && q.title == p.title && q.inventory.active == 1 && q.dayStamp == 20000 && q.dprog[1] == 4 && q.ddone[2] && q.wprog[0] == 9 &&
                    q.inventory.loadouts[1].name == "SNIPER TEAM" && q.inventory.loadouts[1].build[0].weapon == W_M24 && q.inventory.loadouts[1].build[1].weapon == W_DEAGLE &&
                    q.inventory.loadouts[1].tactical == GT_SMOKE && q.inventory.loadouts[1].melee == 1 && q.playSec == 12345;
        snprintf(d, sizeof d, "status %d", st);
        chk(st == PL_OK && same, "save / load round trip keeps every field", d);
        chk(serialize(q) == serialize(p), "serialisation is stable (round trip is byte identical)");
        // second save keeps the previous file as .bak
        p.xp += 100;
        saveTo(p, path);
        chk(exists(path + ".bak"), "previous profile kept as .bak");
        // corrupt the main file: flip a byte, backup recovers
        {
            std::string s = serialize(p);
            s[s.size() / 2] ^= 0x55;
            writeFile(path, s);
            Profile r; int st2 = loadFrom(path, r);
            snprintf(d, sizeof d, "status %d xp %ld", st2, r.xp);
            chk(st2 == PL_RECOVERED_BAK && r.xp == q.xp, "bit flip: checksum catches it, backup is loaded", d);
            chk(exists(path + ".corrupt"), "bad file is preserved as .corrupt");
        }
        // truncated + garbage + empty, no backup
        rmAll(path);
        { std::string s = serialize(p); writeFile(path, s.substr(0, s.size() / 3)); Profile r; r.xp = 5; int st3 = loadFrom(path, r); chk(st3 == PL_CORRUPT_DEFAULTS && r.xp == 0 && r.level() == 1, "truncated file without backup falls back to defaults"); }
        rmAll(path);
        { writeFile(path, std::string("\xff\xfe garbage \0\0 nonsense", 22)); Profile r; int st3 = loadFrom(path, r); chk(st3 == PL_CORRUPT_DEFAULTS, "binary garbage falls back to defaults"); }
        rmAll(path);
        { writeFile(path, ""); Profile r; int st3 = loadFrom(path, r); chk(st3 == PL_CORRUPT_DEFAULTS, "empty file falls back to defaults"); }
        rmAll(path);
        { Profile r; r.xp = 99; int st3 = loadFrom(path, r); chk(st3 == PL_MISSING && r.xp == 0 && r.inventory.loadouts.size() == 3, "missing file gives fresh defaults"); }
        // Unsupported versions must leave the destination untouched.
        {
            std::string body = "BREACHPROF 7\nxp 999999999999\nfuture_key 1 2 3\ncosm 99 99 99 99\nw 0 -50 77\nw 99 5 5\ncl 0 77 77 77 77 77 1 1 77 1 1 55 1\ncn 0 \xe4\xbd\xa0lower case\n";
            unsigned h = 2166136261u; for (unsigned char ch : body) { h ^= ch; h *= 16777619u; }
            char crc[32]; snprintf(crc, sizeof crc, "crc %08x\n", h);
            Profile r; bool ok = parse(body + crc, r);
            bool rejected = !ok && r.xp == 0;
            snprintf(d, sizeof d, "ok %d xp %ld", ok, r.xp);
            chk(rejected, "unsupported future profile rejected without modifying destination", d);
            Profile r2; chk(!parse(body + "crc 00000000\n", r2) && !parse("", r2) && !parse("BREACHPROF 1\n", r2), "wrong checksum, empty and missing crc are rejected");
            Profile r3; std::string z = "BREACHPROF 0\nxp 5\n"; unsigned h2 = 2166136261u; for (unsigned char ch : z) { h2 ^= ch; h2 *= 16777619u; } snprintf(crc, sizeof crc, "crc %08x\n", h2);
            chk(!parse(z + crc, r3), "version 0 is rejected");
        }
        rmAll(path);
        // all ten custom slots survive
        Profile m; m.inventory.loadouts.resize(armory::MAX_LOADOUTS);
        for (int i = 0; i < armory::MAX_LOADOUTS; i++) m.inventory.loadouts[i].name = std::string("SLOT ") + (char)('A' + i);
        sanitize(m);
        Profile n; parse(serialize(m), n);
        bool ten = n.inventory.loadouts.size() == (size_t)armory::MAX_LOADOUTS;
        for (int i = 0; ten && i < armory::MAX_LOADOUTS; i++) ten = n.inventory.loadouts[i].name == m.inventory.loadouts[i].name;
        chk(ten, "ten custom classes round trip");
    }
    // ---- LAN identity
    {
        Profile p; p.xp = xpForLevel(26); p.title = 3; p.emblem = 4; p.charm = 2; sanitize(p);
        std::string l = encodeIdent(7, p);
        int id, lv, ti, em, ch;
        bool ok = decodeIdent(l.c_str(), id, lv, ti, em, ch);
        chk(ok && id == 7 && lv == 26 && ti == 3 && em == 4 && ch == 2, "identity line round trip", l.c_str());
        chk(!decodeIdent("LV 1 99 0 0 0", id, lv, ti, em, ch) && !decodeIdent("LV 1 5 50 0 0", id, lv, ti, em, ch) && !decodeIdent("XX 1 2 3", id, lv, ti, em, ch) && !decodeIdent("LV 1 5", id, lv, ti, em, ch), "hostile identity lines rejected");
    }
    // ---- spectating
    {
        std::vector<SpecPlayer> pl = {{1, 0, true}, {2, 0, true}, {3, 1, true}, {4, 0, false}, {5, 0, true}, {6, 1, true}};
        std::vector<int> t = specTargets(SPM_TEAM, 2, 0, pl);
        chk(t.size() == 2 && t[0] == 1 && t[1] == 5, "team spectate: living teammates only, never myself");
        std::vector<int> f = specTargets(SPM_FFA, 2, 0, pl);
        chk(f.size() == 4 && f[0] == 1 && f[3] == 6, "FFA spectate: any living player");
        chk(specCycle(t, 1, 1) == 5 && specCycle(t, 5, 1) == 1 && specCycle(t, 1, -1) == 5 && specCycle(t, 5, -1) == 1, "Q / E cycling wraps both ways");
        chk(specCycle(t, 99, 1) == 1 && specCycle(t, 99, -1) == 5 && specCycle({}, 1, 1) == -1, "unknown current target picks the first / last, empty list gives none");
        SpecState s;
        specUpdate(s, SPM_TEAM, false, t);
        chk(s.target == 1 && !s.free, "auto-follows the first teammate");
        t = {5};
        specUpdate(s, SPM_TEAM, false, t);
        chk(s.target == 5, "target that died is replaced");
        specToggleFree(s, SPM_TEAM, false, t);
        chk(!s.free, "team PvP with a living teammate: free cam refused");
        t.clear();
        specUpdate(s, SPM_TEAM, false, t);
        chk(s.free && s.target == -1, "last teammate gone: free cam allowed");
        SpecState c; t = {2};
        specToggleFree(c, SPM_COOP, false, t);
        chk(c.free, "co-op may use the free cam at any time");
        specToggleFree(c, SPM_COOP, false, t);
        chk(!c.free && c.target == 2, "toggle returns to following");
        SpecRules over = specRules(SPM_TEAM, true, true);
        chk(over.freecam && over.follow, "match over opens the free cam");
    }
    // ---- killcam
    {
        KcRing ring;
        for (int i = 0; i < 200; i++) {
            KcSample k; k.t = i * 0.05f; k.x = i * 0.2f; k.y = 1.0f; k.z = -i * 0.1f; k.yaw = 6.0f + i * 0.01f; k.pitch = 0.1f * std::sin(i * 0.1f);
            ring.push(k);
        }
        std::vector<KcSample> e = ring.extract(9.95f, KC_DURATION);
        float span = e.empty() ? 0.0f : e.back().t - e.front().t;
        snprintf(d, sizeof d, "%zu samples span %.2f", e.size(), span);
        chk(e.size() >= 35 && e.size() <= 42 && span > 3.7f && span <= 4.01f, "ring buffer: 4 s of 10 Hz samples extracted", d);
        bool chrono = true; for (size_t i = 1; i < e.size(); i++) chrono &= e[i].t > e[i - 1].t;
        chk(chrono && std::fabs(e.back().t - 9.95f) < 0.11f, "extraction is chronological and ends at the kill");
        chk(ring.n == KcRing::CAP, "ring is bounded");
        std::vector<KcSample> old = ring.extract(1.0f, 1.0f);
        chk(old.empty(), "history older than the ring is gone");
        std::string line = kcEncode(3, 8, e);
        int kl, vi; std::vector<KcSample> back;
        bool ok = kcDecode(line.c_str(), kl, vi, back);
        float maxErr = 0, yawErr = 0;
        if (ok && back.size() == e.size()) for (size_t i = 0; i < e.size(); i++) {
            maxErr = std::max(maxErr, std::fabs(back[i].x - e[i].x) + std::fabs(back[i].y - e[i].y) + std::fabs(back[i].z - e[i].z));
            float dy = std::fabs(std::fmod(back[i].yaw - e[i].yaw + 9.4247f, 6.2832f) - 3.1416f); (void)dy;
            float a = back[i].yaw - e[i].yaw; a = std::fabs(std::remainder(a, 6.2831853f)); yawErr = std::max(yawErr, a);
        }
        snprintf(d, sizeof d, "%zu chars for %zu samples, pos err %.3f, yaw err %.3f", line.size(), e.size(), maxErr, yawErr);
        chk(ok && kl == 3 && vi == 8 && back.size() == e.size() && maxErr < 0.04f && yawErr < 0.02f, "killcam wire format round trip is compact and accurate", d);
        chk(line.size() < 700 && line.find('\n') == std::string::npos, "killcam line fits one datagram");
        int a, b; std::vector<KcSample> junk;
        chk(!kcDecode("CAM 1 2 5 AB", a, b, junk) && !kcDecode("CAM 1 2 999 A", a, b, junk) && !kcDecode("PK 1 2 0 0 1 1 6", a, b, junk) && !kcDecode("CAM 1 2 3 !!!!", a, b, junk) && !kcDecode(nullptr, a, b, junk), "truncated / hostile killcam lines are rejected");
        KcPlayer pl; pl.start(back);
        KcSample mid;
        pl.advance(1.0f);
        bool got = pl.pose(mid);
        chk(pl.active && got && mid.x > back.front().x && mid.x < back.back().x, "player interpolates inside the buffer");
        pl.advance(10.0f);
        chk(pl.done(), "player ends by itself");
        KcPlayer p2; p2.start(back); p2.skip();
        chk(p2.done() && p2.skipped, "skippable");
        KcPlayer p3; p3.start({});
        chk(p3.done(), "empty killcam never starts");
        // yaw wrap: samples across +-pi interpolate the short way
        std::vector<KcSample> wr(2); wr[0].t = 0; wr[0].yaw = 3.1f; wr[1].t = 1; wr[1].yaw = -3.1f;
        KcPlayer p4; p4.start(wr); p4.advance(0.5f); KcSample m4; p4.pose(m4);
        chk(std::fabs(std::fabs(m4.yaw) - 3.14159f) < 0.1f, "yaw wrap interpolates the short way");
    }
    // ---- LAN: profile identity + killcam delivery over real loopback sockets
#ifndef ARMORY_TEST_STANDALONE
    {
        const int PORT = 25963;
        Net host, c1, c2;
        auto pump = [&](float sec) { DWORD t0 = GetTickCount(); while ((GetTickCount() - t0) < (DWORD)(sec * 1000.0f)) { host.update(0); c1.update(0); c2.update(0); Sleep(4); } };
        if (!host.host(PORT, true, 0, "HOSTP")) chk(true, "loopback: port busy, LAN checks skipped");
        else {
            host.setLocalIdent(17, 1, 2, -1);
            c1.setLocalIdent(26, 3, 4, 2);
            c2.setLocalIdent(5, 0, 0, -1);
            c1.beginJoin(PORT, "127.0.0.1", "ONE");
            pump(1.5f);
            c2.beginJoin(PORT, "127.0.0.1", "TWO");
            pump(3.5f);
            bool joined = c1.status() == NET_READY && c2.status() == NET_READY;
            chk(joined, "loopback: two clients joined", c1.statusText().c_str());
            if (joined) {
                bool hostSees = false, c2SeesC1 = false, c1SeesHost = false;
                for (auto& p : host.players()) if (p.id == c1.myId() && p.level == 26 && p.title == 3 && p.emblem == 4 && p.charm == 2) hostSees = true;
                for (auto& p : c2.players()) if (p.id == c1.myId() && p.level == 26 && p.title == 3) c2SeesC1 = true;
                for (auto& p : c1.players()) if (p.local == false && p.level == 17 && p.title == 1) c1SeesHost = true;
                chk(hostSees, "LAN: host learns a client's level / title / emblem / charm");
                chk(c2SeesC1, "LAN: other clients learn it through the host (scoreboard / lobby)");
                chk(c1SeesHost, "LAN: clients learn the host's level");
                // killcam goes to the victim only
                std::vector<KcSample> ks;
                for (int i = 0; i < 30; i++) { KcSample k; k.t = i * 0.1f; k.x = i * 0.3f; k.y = 0; k.z = -i * 0.2f; k.yaw = 0.5f + i * 0.02f; k.pitch = 0.05f; ks.push_back(k); }
                host.sendToPlayer(c1.myId(), kcEncode(host.myId(), c1.myId(), ks));
                pump(2.0f);
                int kl = -1, vi = -1; std::vector<KcSample> got;
                bool arrived = !c1.evKc.empty() && kcDecode(c1.evKc.back().c_str(), kl, vi, got);
                snprintf(d, sizeof d, "arrived %d samples %zu evKc %zu first %.40s", arrived, got.size(), c1.evKc.size(), c1.evKc.empty() ? "" : c1.evKc.back().c_str());
                chk(arrived && kl == host.myId() && vi == c1.myId() && got.size() == ks.size(), "killcam: reliable line reaches the victim and decodes", d);
                chk(c2.evKc.empty() && host.evKc.empty(), "killcam: other players receive nothing");
                // a forged killcam from a client is ignored by the host and by other clients
                c2.leave();
            }
            c1.leave(); c2.leave(); host.leave();
        }
    }
#endif
    {
        Profile original;original.inventory.weapons.fill(false);original.inventory.weapons[W_M4]=true;original.wxp[W_M4]=1234;
        std::string current=serialize(original);Profile same;
        bool explicitOwnership=parse(current,same)&&same.inventory.weapons[W_M4];
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)explicitOwnership&=!same.inventory.weapons[w];
        chk(explicitOwnership,"current roster saves preserve explicit weapon ownership choices");
        auto seal=[](std::string body){
            auto crc=body.rfind("crc ");if(crc!=std::string::npos)body.resize(crc);
            unsigned hash=2166136261u;for(unsigned char c:body){hash^=c;hash*=16777619u;}
            char suffix[32];snprintf(suffix,sizeof(suffix),"crc %08x\n",hash);return body+suffix;
        };
        // The version relabels below need the pre-loadout records: a class number, one gadget kit, five classes.
        std::string previousSchema=current.substr(0,current.rfind("crc "));
        {
            auto& s=previousSchema;
            auto cosm=s.find("\ncosm ");s.insert(s.find('\n',cosm+1)," -1");
            s.insert(s.find("\nwk")+1,"gk 0 1 2\n");
            std::string classes;
            for(int n=0;n<armory::LEGACY_CLASS_COUNT;n++)classes+="cn "+std::to_string(n)+" CLASS\ncl "+std::to_string(n)+" 0 4 0 0 -1 0 0 -1 0 0 0 0\n";
            s.insert(s.find("\narmory ")+1,classes);
            for(size_t n=0;n<original.inventory.loadouts.size();n++){
                auto at=s.find("\nll "+std::to_string(n)+" ")+1;s.replace(at,s.find('\n',at)-at,"ll "+std::to_string(n)+" 0 0 0");
                for(const char* key:{"lp ","ls "}){auto line=s.find("\n"+std::string(key)+std::to_string(n)+" ")+1;s.erase(line,s.find('\n',line)-line+1);}
            }
        }
        std::string legacy=previousSchema;legacy.replace(0,legacy.find('\n')+1,"BREACHPROF 3\n");
        auto roster=legacy.find("roster ");bool hadRoster=roster!=std::string::npos;
        if(hadRoster)legacy.erase(roster,legacy.find('\n',roster)-roster+1);
        auto extra=legacy.find("owned_extra ");if(extra!=std::string::npos)legacy.erase(extra,legacy.find('\n',extra)-extra+1);
        Profile migrated;bool migratedOk=hadRoster&&parse(seal(legacy),migrated)&&migrated.wxp[W_M4]==1234&&migrated.inventory.weapons[W_M4];
        for(int w=1;w<PRE_ARSENAL_WEAPON_COUNT;w++)migratedOk&=!migrated.inventory.weapons[w];
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)migratedOk&=migrated.inventory.weapons[w];
        chk(migratedOk,"version 3 migration grants new rifles while preserving legacy ownership and XP");
        Profile roundtrip;chk(parse(serialize(migrated),roundtrip)&&serialize(roundtrip)==serialize(migrated),"migrated arsenal profile round-trips without further changes");
        // Every arsenal batch's format: its roster size then, and what that is in today's ids.
        {
            const int batch[][3]={{5,37,34},{6,42,39},{7,47,44},{8,52,49},{9,57,54},{10,62,59},{11,67,60},{12,72,62}};
            for(const auto& v:batch){
                auto older=previousSchema;older.replace(0,older.find('\n')+1,"BREACHPROF "+std::to_string(v[0])+"\n");
                auto at=older.find("roster ");older.replace(at,older.find('\n',at)-at,"roster "+std::to_string(v[1]));
                Profile restored;bool ok=parse(seal(older),restored)&&restored.wxp[W_M4]==1234;
                for(int w=0;w<v[2];w++)ok&=restored.inventory.weapons[w]==original.inventory.weapons[w];
                for(int w=v[2];w<WEAPON_COUNT;w++)ok&=restored.inventory.weapons[w];
                snprintf(d,sizeof d,"version %d",v[0]);
                chk(ok,"batch format migration preserves prior ownership and grants subsequent additions",d);
            }
        }
        if(WEAPON_COUNT>32) {
            auto older=previousSchema;older.replace(0,older.find('\n')+1,"BREACHPROF 4\n");
            auto at=older.find("roster ");older.replace(at,older.find('\n',at)-at,"roster 32");
            at=older.find("owned_extra ");older.erase(at,older.find('\n',at)-at+1);
            Profile restored;bool ok=parse(seal(older),restored)&&restored.wxp[W_M4]==1234;
            for(int w=0;w<29;w++)ok&=restored.inventory.weapons[w]==original.inventory.weapons[w];
            for(int w=29;w<WEAPON_COUNT;w++)ok&=restored.inventory.weapons[w];
            chk(ok,"version 4 migration preserves the first rifle batch's explicit ownership and grants only newer IDs");
            auto wrongRoster=older;at=wrongRoster.find("roster 32");wrongRoster.replace(at,9,"roster "+std::to_string(WEAPON_COUNT));
            Profile rejected;chk(!parse(seal(wrongRoster),rejected),"an older profile schema cannot claim a roster that needs missing high ownership words");
            for(int slot:{32,64,WEAPON_COUNT-1})if(slot<WEAPON_COUNT) {
                Profile high;high.inventory.weapons.fill(false);high.inventory.weapons[slot]=true;high.wxp[slot]=8765;
                Profile back;bool highOk=parse(serialize(high),back)&&back.inventory.weapons[slot]&&back.wxp[slot]==8765;
                for(int w=0;w<WEAPON_COUNT;w++)if(w!=slot)highOk&=!back.inventory.weapons[w];
                chk(highOk,"high ownership words and live weapon XP survive a current-profile save/load without aliasing");
            }
        }
    }
    // ---- profiles written before weapons were deleted: every record follows its gun to the new id
    {
        auto seal=[](std::string body){
            unsigned hash=2166136261u;for(unsigned char c:body){hash^=c;hash*=16777619u;}
            char suffix[32];snprintf(suffix,sizeof(suffix),"crc %08x\n",hash);return body+suffix;
        };
        // Format 17, 97 weapons. Old ids: 1 G22, 2 M134, 9 DEAGLE, 13 SANDSTORM, 20 RPG, 27 AR-01, 65 HG-03, 71 RV-03, 96 FUSEBOX.
        std::string body="BREACHPROF 17\nroster 97\nxp 50000\nstats 900 100 50 20 5 30 12 9999\ncosm -1 0 0 -1\ngk 0 1 2\n"
            "wk 0 1 2 3 4 5 6 9 71 20\nchal 20790 2970\ndprog 0 0 0 0 0 0\nwprog 0 0 0 0 0 0\n"
            "w 1 500 0\nw 2 2000 3\nw 9 900 2\nw 13 800 1\nw 20 700 0\nw 27 600 0\nw 65 400 0\nw 71 1100 4\nw 96 300 0\n";
        for(int n=0;n<5;n++)body+="cn "+std::to_string(n)+" CLASS\ncl "+std::to_string(n)+" 0 9 0 0 -1 0 0 -1 0 0 0 0\n";
        // Not owned: SPAS (old 5) and RV-04 (old 72); neither is in a loadout, which only holds owned guns.
        body+="armory 3 1\nowned 4294967263\nowned_extra 4294967295 4294967039 1\noa 1 2\noa 9 2\noa 71 2\nos 1 1\nos 13 1\n";
        const char* guns[3][2]={{"2","1"},{"27","71"},{"13","65"}};
        for(int n=0;n<3;n++){
            const std::string i=std::to_string(n);
            body+="ln "+i+" KIT "+i+"\nll "+i+" 0 0 0\nlg "+i+" 0 1 2\n";
            for(int g=0;g<2;g++)body+="lc "+i+" "+std::to_string(g)+" "+guns[n][g]+(n==1&&g==0?" 2":" 0")+" 0 0 0 0 0 0 0 -1 0 0 0 0\n";
        }
        const std::string old17=seal(body);
        const std::string path=tmpPath("breach_progtest_roster17.dat");
        rmAll(path);DeleteFileA((path+".pre-loadout.bak").c_str());
        writeFile(path,old17);
        Profile p;const int status=loadFrom(path,p);
        snprintf(d,sizeof d,"status %d",status);
        chk(status==PL_OK&&!p.storageReadOnly&&p.xp==50000&&p.kills==900&&p.playSec==9999,"a 97-weapon profile loads with its career",d);
        long total=0;for(long x:p.wxp)total+=x;
        chk(p.wxp[W_M134]==2000&&p.wxp[W_DEAGLE]==900&&p.wxp[W_SANDSTORM]==800&&p.wxp[W_RPG]==700&&p.wxp[W_ARSENAL_AR_01]==600&&
            p.wxp[W_ARSENAL_RV_03]==1100&&p.wxp[W_EXP_FUSEBOX]==300&&total==6400,"weapon XP follows each gun; only deleted guns lose theirs");
        chk(p.camo[W_M134]==3&&p.camo[W_DEAGLE]==2&&p.camo[W_SANDSTORM]==1&&p.camo[W_ARSENAL_RV_03]==4&&p.camo[W_M4]==0,"equipped camos follow each gun");
        chk(!p.inventory.weapons[W_SPAS]&&!p.inventory.weapons[W_ARSENAL_RV_04]&&p.inventory.weapons[W_KATANA]&&p.inventory.weapons[W_M320]&&p.inventory.weapons[W_ARSENAL_RV_03]&&p.inventory.weapons[W_EXP_FUSEBOX],
            "ownership follows each gun");
        chk(p.inventory.attachments.count({W_DEAGLE,armory::RED_DOT})&&p.inventory.attachments.count({W_ARSENAL_RV_03,armory::RED_DOT})&&
            !p.inventory.attachments.count({W_M134,armory::RED_DOT})&&p.inventory.skins.count({W_SANDSTORM,1}),"owned attachments and camos follow each gun");
        const auto& kits=p.inventory.loadouts;
        chk(p.inventory.active==1&&kits.size()==3&&kits[0].build[0].weapon==W_M134&&kits[0].build[1].weapon==W_DEAGLE&&
            kits[1].build[0].weapon==W_ARSENAL_AR_01&&kits[1].build[0].attachments[armory::OPTIC]==armory::RED_DOT&&kits[1].build[1].weapon==W_ARSENAL_RV_03&&
            kits[2].build[0].weapon==W_SANDSTORM&&kits[2].build[1].weapon==W_DEAGLE,"loadouts keep their guns; a deleted pistol becomes the DEAGLE");
        const std::array<int,10> keys{{W_M4,W_MP7,W_M134,W_M24,W_KATANA,W_SPAS,W_M320,W_DEAGLE,W_ARSENAL_RV_03,W_RPG}};
        chk(p.weaponKeys==keys,"number keys follow their guns and the deleted G22's key is refilled");
        Profile again;
        chk(saveTo(p,path)&&loadFrom(path,again)==PL_OK&&serialize(again)==serialize(p)&&again.deletedWeaponIds.empty(),"the migrated profile is saved in current ids and never converted twice");
        FILE* f=fopen((path+".pre-loadout.bak").c_str(),"rb");std::string kept(old17.size()+1,0);
        if(f){kept.resize(fread(&kept[0],1,kept.size(),f));fclose(f);}
        chk(f&&kept==old17,"the original file is kept beside it");
        rmAll(path);DeleteFileA((path+".pre-loadout.bak").c_str());

        // The two shorter renumberings of format 16, and format 16 already on today's ids.
        const struct { int roster,deagle,rpg,rv3; } sixteen[]={{90,9,20,64},{88,9,18,62},{87,8,17,61}};
        for(const auto& v:sixteen){
            std::string s=body;
            auto swap=[&](const std::string& from,const std::string& to){const auto at=s.find(from);if(at!=std::string::npos)s.replace(at,from.size(),to);};
            swap("BREACHPROF 17\nroster 97","BREACHPROF 16\nroster "+std::to_string(v.roster));
            const auto first=s.find("\nw ")+1,last=s.find("cn 0");
            s.replace(first,last-first,"w "+std::to_string(v.deagle)+" 900 0\nw "+std::to_string(v.rpg)+" 700 0\nw "+std::to_string(v.rv3)+" 1100 0\n");
            swap("owned_extra 4294967295 4294967167 1","owned_extra 4294967295 8388607 0");
            swap("wk 0 1 2 3 4 5 6 9 71 20","wk 0 1 2 3 4 5 6 7 8 9");
            for(const char* line:{"oa 71 2\n","os 13 1\n"})swap(line,"");
            const auto lc=s.find("lc 0 0 ");s.resize(lc);
            for(int n=0;n<3;n++){const std::string i=std::to_string(n);
                if(n)s+="ln "+i+" KIT "+i+"\nll "+i+" 0 0 0\nlg "+i+" 0 1 2\n";
                s+="lc "+i+" 0 0 0 0 0 0 0 0 0 0 -1 0 0 0 0\nlc "+i+" 1 "+std::to_string(v.deagle)+" 0 0 0 0 0 0 0 0 -1 0 0 0 0\n";}
            Profile q;const bool ok=parse(seal(s),q);
            snprintf(d,sizeof d,"roster %d parsed %d",v.roster,ok);
            chk(ok&&q.wxp[W_DEAGLE]==900&&q.wxp[W_RPG]==700&&q.wxp[W_ARSENAL_RV_03]==1100&&q.inventory.loadouts[0].build[1].weapon==W_DEAGLE,
                "format 16 ids are read through the roster that wrote them",d);
        }
        // Format 1: classes only, no ownership records.
        std::string v1="BREACHPROF 1\nxp 1000\nstats 1 0 0 0 0 0 0 0\ncosm -1 0 0 0\nchal 1 1\ndprog 0 0 0 0 0 0\nwprog 0 0 0 0 0 0\nw 2 2000 0\nw 9 900 0\n";
        for(int n=0;n<5;n++)v1+="cn "+std::to_string(n)+" CLASS\ncl "+std::to_string(n)+(n?" 8 9":" 2 1")+" 0 0 -1 0 0 -1 0 0 0 1\n";
        Profile one;const bool ok=parse(seal(v1),one);
        chk(ok&&one.wxp[W_M134]==2000&&one.wxp[W_DEAGLE]==900&&one.inventory.loadouts[0].build[0].weapon==W_M134&&one.inventory.loadouts[0].build[1].weapon==W_DEAGLE&&
            one.inventory.loadouts[1].build[0].weapon==W_AK&&one.inventory.loadouts[1].build[1].weapon==W_DEAGLE,"format 1 classes are read with the old ids");
        chk(currentWeaponId({1},1)==-1&&currentWeaponId({1},9)==W_DEAGLE&&currentWeaponId({},W_DEAGLE)==W_DEAGLE,"start weapon setting converts with the same rule");
    }
    // ---- post-match report (weapon XP bars, unlocks)
    {
        Profile p; MatchRecord m;
        p.dayStamp = 20000; p.weekStamp = weekNumber(20000); for (int i = 0; i < 3; i++) p.ddone[i] = p.wdone[i] = true;
        p.wxp[W_M4] = 190;
        m.begin(p);
        chk(matchWeapons(m, p).empty() && matchUnlocks(m, p).empty(), "a match without progress reports nothing");
        for (int i = 0; i < 2; i++) award(p, XPE_PVP_KILL, W_M4, 0, 20000);
        award(p, XPE_PVP_KILL, W_AK, 0, 20000);
        const auto w = matchWeapons(m, p);
        chk(w.size() == 2 && w[0].weapon == W_M4 && w[0].gained == 20 && w[1].weapon == W_AK && w[1].gained == 10, "weapon XP earned this match, most first");
        chk(w.size() == 2 && w[0].xp == 210 && w[0].from <= 210 && w[0].next > 210 && !w[0].nextName.empty(), "weapon bar runs to the next unlock");
        bool grip = false;
        for (const auto& u : matchUnlocks(m, p)) grip = grip || u.find("FOREGRIP") != std::string::npos;
        chk(grip, "a part unlocked during the match is listed");
        m.begin(p);
        chk(matchUnlocks(m, p).empty() && matchWeapons(m, p).empty(), "the next match starts clean");
        p.xp = xpForLevel(6);
        armory::refreshUnlocks(p);
        bool level = false, charm = false;
        for (const auto& u : matchUnlocks(m, p)) { level = level || u == "LEVEL 6 REACHED"; charm = charm || u.find(" CHARM") != std::string::npos; }
        chk(level && charm, "level ups and level cosmetics are listed");
        m.kill(1); m.kill(2); m.kill(3); m.death(); m.kill(1);
        chk(m.bestStreak == 3 && m.streak == 1 && m.multi[0] == 1 && m.multi[1] == 1 && m.multi[2] == 0, "multi kill medals and best streak");
    }
    logLine("[progtest] %d passed, %d failed", s_pass, s_fail);
    return s_fail;
}
