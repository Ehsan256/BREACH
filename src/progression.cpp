#include "progression.h"
#include "dropkick.h"
#include "game.h"
#include "weapon_logic.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cctype>
#include <io.h>
#include <sstream>

void logLine(const char* fmt, ...);

namespace prog {

Profile g_prof;
bool g_profDirty = false;
bool g_profReadOnly = true;     // stays true for headless test flows (they never reach progInit); a normal run clears it in Game::progInit

// ------------------------------------------------------------------ XP
long xpForLevel(int level) {
    if (level <= 1) return 0;
    if (level > MAX_LEVEL) level = MAX_LEVEL;
    double l = level - 1;
    return (long)std::llround(60.0 * std::pow(l, 1.75) + 40.0 * l);
}
int levelForXp(long xp) {
    if (xp < 0) xp = 0;
    int lv = 1;
    while (lv < MAX_LEVEL && xp >= xpForLevel(lv + 1)) lv++;
    return lv;
}
float levelProgress(long xp) {
    int lv = levelForXp(xp);
    if (lv >= MAX_LEVEL) return 1.0f;
    long a = xpForLevel(lv), b = xpForLevel(lv + 1);
    return b > a ? (float)(xp - a) / (float)(b - a) : 0.0f;
}
int xpValue(int ev, int wave) {
    switch (ev) {
        case XPE_KILL: return 20;
        case XPE_HEADSHOT: return 10;
        case XPE_OBJECTIVE: return 60;
        case XPE_WAVE: return 40 + 5 * std::max(0, std::min(wave, 20));
        case XPE_PVP_KILL: return 25;
        case XPE_MATCH_END: return 50;
        case XPE_MATCH_WIN: return 150;
    }
    return 0;
}
int weaponXpValue(int ev) {
    if (ev == XPE_KILL || ev == XPE_PVP_KILL) return 10;
    if (ev == XPE_HEADSHOT) return 5;
    return 0;
}

// ------------------------------------------------------------------ unlocks
long attXpNeeded(int k, int v) {
    if (k == ATT_GRIP) return 200;
    if (k == ATT_SUPP) return 600;
    if (k == ATT_OPTIC) { if (v == OPT_REDDOT) return 400; if (v == OPT_ACOG) return 1000; if (v == OPT_SCOPE) return 1800; }
    return 0;
}
static bool wOk(int w) { return w >= 0 && w < WPN_MAX && (w < MODERN_WEAPON_COUNT||isArsenalWeapon(w)||w==W_FLINTKNOCK); }
bool attUnlocked(const Profile& p, int w, int k, int v) {
    if (!wOk(w)) return false;
    if (k == ATT_OPTIC && (v < 0 || v == weaponStockOptic(w) || v == OPT_IRON)) return true;
    return p.wxp[w] >= attXpNeeded(k, v);
}
long camoXpNeeded(int c) { return (c >= 1 && c <= 9) ? 250L * c : 0; }
int camoLevelNeeded(int c) { return c == 10 ? 25 : (c == 11 ? 50 : 1); }
bool camoUnlocked(const Profile& p, int w, int c) {
    if (c == 0) return true;
    if (c < 0 || c >= CAMO_COUNT || !wOk(w)) return false;
    if (c >= 10) return p.level() >= camoLevelNeeded(c);
    return p.wxp[w] >= camoXpNeeded(c);
}
int charmLevel(int i) { return i <= 0 ? 2 : 2 + i * 5; }
int emblemLevel(int i) { return i <= 0 ? 1 : 1 + i * 5; }
int titleLevel(int i) { return i <= 0 ? 1 : 1 + i * 5; }
bool charmUnlocked(const Profile& p, int i) { return i >= 0 && i < CHARM_COUNT && p.level() >= charmLevel(i); }
bool emblemUnlocked(const Profile& p, int i) { return i >= 0 && i < EMBLEM_COUNT && p.level() >= emblemLevel(i); }
bool titleUnlocked(const Profile& p, int i) { return i >= 0 && i < TITLE_COUNT && p.level() >= titleLevel(i); }
const char* camoName(int i) {
    static const char* n[CAMO_COUNT] = {"NONE", "WOODLAND", "DESERT", "URBAN", "TIGER", "ARCTIC", "DIGITAL", "BLOOD", "NEON", "OCEAN", "GOLD", "DIAMOND"};
    return i >= 0 && i < CAMO_COUNT ? n[i] : "NONE";
}
const char* charmName(int i) {
    static const char* n[CHARM_COUNT] = {"DOG TAG", "BULLET", "SKULL", "CLOVER", "STAR", "FLAME", "CROWN", "REAPER"};
    return i >= 0 && i < CHARM_COUNT ? n[i] : "NONE";
}
const char* emblemName(int i) {
    static const char* n[EMBLEM_COUNT] = {"CHEVRON", "SHIELD", "WINGS", "CROSSHAIR", "WOLF", "DIAMOND", "LIGHTNING", "SUNBURST"};
    return i >= 0 && i < EMBLEM_COUNT ? n[i] : "CHEVRON";
}
const char* titleName(int i) {
    static const char* n[TITLE_COUNT] = {"RECRUIT", "OPERATIVE", "MARKSMAN", "VETERAN", "SPECIALIST", "ENFORCER", "GHOST", "WARDEN", "LEGEND", "BREACHER"};
    return i >= 0 && i < TITLE_COUNT ? n[i] : "RECRUIT";
}

// ------------------------------------------------------------------ names
std::string classSanitizeName(const std::string& s) {
    std::string o;
    for (char ch : s) {
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == ' ') o += ch;
        if ((int)o.size() >= NAME_MAX) break;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    while (!o.empty() && o[0] == ' ') o.erase(0, 1);
    return o.empty() ? std::string("CLASS") : o;
}
// ------------------------------------------------------------------ calendar + challenges
static int daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}
int dayNumber(long long t, int tz) {
    long long s = t + tz;
    long long d = s / 86400;
    if (s % 86400 < 0) d--;
    return (int)d;
}
int weekNumber(int day) { return (day + 3) / 7; }
int todayDay() {
    time_t now = time(nullptr);
    struct tm lt = {};
    localtime_s(&lt, &now);
    return daysFromCivil(lt.tm_year + 1900, (unsigned)lt.tm_mon + 1, (unsigned)lt.tm_mday);
}
static unsigned lcg(unsigned& s) { s = s * 1664525u + 1013904223u; return s >> 8; }
static int pick(unsigned& s, int lo, int hi, int step) { int n = (hi - lo) / step + 1; return lo + (int)(lcg(s) % (unsigned)n) * step; }
static void makeChallenges(unsigned seed, bool weekly, ChallengeDef out[3]) {
    unsigned s = seed * 2654435761u + 977u;
    lcg(s); lcg(s);
    const float m = weekly ? 5.0f : 1.0f;
    // slot 0: kills (any, or with one gun); slot 1: headshots or wave clears;
    // slot 2: objectives, XP, or a fun-mode challenge (Infection / Evolution). Slot 2 is last, so its
    // extra rolls never reshuffle slots 0-1 for a day already in progress.
    {
        ChallengeDef c;
        if (lcg(s) % 2 == 0) { c.kind = CH_KILLS; c.target = (int)(pick(s, 30, 80, 10) * m); }
        else {
            c.kind = CH_WEAPON_KILLS;
            int guns[16], n = 0;
            for (int i = 0; i < STANDARD_WEAPON_COUNT && n < 16; i++) if (WEAPONS[i].kind != 1) guns[n++] = i;
            c.param = guns[lcg(s) % (unsigned)n];
            c.target = (int)(pick(s, 15, 35, 5) * m);
        }
        c.reward = weekly ? 1500 : 300;
        out[0] = c;
    }
    {
        ChallengeDef c;
        if (lcg(s) % 2 == 0) { c.kind = CH_HEADSHOTS; c.target = (int)(pick(s, 8, 20, 4) * m); }
        else { c.kind = CH_WAVES; c.target = (int)(pick(s, 3, 6, 1) * m); }
        c.reward = weekly ? 1800 : 350;
        out[1] = c;
    }
    {
        ChallengeDef c;
        const unsigned roll = lcg(s) % 3;
        if (roll == 0) { c.kind = CH_OBJECTIVES; c.target = (int)(pick(s, 2, 5, 1) * m); }
        else if (roll == 1) { c.kind = CH_XP; c.target = (int)(pick(s, 600, 1200, 200) * m); }
        else switch (lcg(s) % 5) {   // weekly targets scale gentler than x5: these need whole matches, not kills
            case 0: c.kind = CH_CONVERSIONS; c.target = pick(s, 2, 4, 1) * (weekly ? 3 : 1); break;
            case 1: c.kind = CH_SURVIVE; c.target = pick(s, 90, 180, 30) * (weekly ? 4 : 1); break;
            case 2: c.kind = CH_EVOLUTION; c.target = pick(s, 10, 20, 5) * (weekly ? 4 : 1); break;
            case 3: c.kind = CH_FUN_WIN; c.param = 1; c.target = weekly ? 3 : 1; break;   // win Evolution
            default: c.kind = CH_DROPKICK_KILLS; c.target = weekly ? 15 : 3; break;
        }
        // Phase 3 modes join slot 2 append-only: one roll in three swaps the
        // fun challenge for a new-mode one; slots 0/1 never reshuffle.
        if (roll == 2 && lcg(s) % 3 == 0) switch (lcg(s) % 8) {
            case 0: c.kind = CH_RINGOUTS; c.target = pick(s, 5, 10, 1) * (weekly ? 4 : 1); break;
            case 1: c.kind = CH_LOOT_BANKED; c.target = pick(s, 4, 8, 1) * (weekly ? 4 : 1); break;
            case 2: c.kind = CH_EVOLVE_FORMS; c.target = pick(s, 2, 4, 1) * (weekly ? 3 : 1); break;
            case 3: c.kind = CH_PROP_SURVIVE; c.target = weekly ? 3 : 1; break;
            case 4: c.kind = CH_DERBY_WRECKS; c.target = pick(s, 2, 5, 1) * (weekly ? 3 : 1); break;
            case 5: c.kind = CH_BLACKBOX_HOLD; c.target = pick(s, 30, 60, 10) * (weekly ? 3 : 1); break;
            case 6: c.kind = CH_CONVOY_TRUCK; c.target = pick(s, 300, 900, 100) * (weekly ? 3 : 1); break;
            default: c.kind = CH_FUN_WIN; c.param = 2 + (int)(lcg(s) % 7); c.target = weekly ? 3 : 1; break;
        }
        c.reward = weekly ? 2200 : 450;
        out[2] = c;
    }
}
void dailyChallenges(int day, ChallengeDef out[3]) { makeChallenges((unsigned)day, false, out); }
void weeklyChallenges(int week, ChallengeDef out[3]) { makeChallenges((unsigned)week + 100000u, true, out); }
std::string challengeText(const ChallengeDef& c) {
    char b[96];
    switch (c.kind) {
        case CH_KILLS: snprintf(b, sizeof b, "GET %d KILLS", c.target); break;
        case CH_HEADSHOTS: snprintf(b, sizeof b, "LAND %d HEADSHOTS", c.target); break;
        case CH_WAVES: snprintf(b, sizeof b, "CLEAR %d WAVES", c.target); break;
        case CH_OBJECTIVES: snprintf(b, sizeof b, "COMPLETE %d OBJECTIVES", c.target); break;
        case CH_WEAPON_KILLS: snprintf(b, sizeof b, "GET %d KILLS WITH %s", c.target, wOk(c.param) ? WEAPONS[c.param].name : "A GUN"); break;
        case CH_XP: snprintf(b, sizeof b, "EARN %d XP", c.target); break;
        case CH_CONVERSIONS: snprintf(b, sizeof b, "CONVERT %d SURVIVORS IN INFECTION", c.target); break;
        case CH_SURVIVE: snprintf(b, sizeof b, "SURVIVE %d SECONDS IN INFECTION", c.target); break;
        case CH_EVOLUTION: snprintf(b, sizeof b, "EARN %d EVOLUTION PROMOTIONS", c.target); break;
        case CH_FUN_WIN: { static const char* names[] = {"INFECTION","EVOLUTION","SKYFALL","PROP PANIC","DEMOLITION DERBY","LOOT RUN","EVOLVE!","BLACK BOX","CONVOY AMBUSH"};
            snprintf(b, sizeof b, "WIN %d %s MATCH%s", c.target, names[c.param >= 0 && c.param < 9 ? c.param : 0], c.target == 1 ? "" : "ES"); } break;
        case CH_RINGOUTS: snprintf(b, sizeof b, "SCORE %d SKYFALL RING-OUTS", c.target); break;
        case CH_LOOT_BANKED: snprintf(b, sizeof b, "BANK %d LOOT IN LOOT RUN", c.target); break;
        case CH_EVOLVE_FORMS: snprintf(b, sizeof b, "REACH FORM %d IN EVOLVE!", c.target + 1); break;
        case CH_PROP_SURVIVE: snprintf(b, sizeof b, "SURVIVE %d PROP PANIC HUNT%s AS A PROP", c.target, c.target == 1 ? "" : "S"); break;
        case CH_DERBY_WRECKS: snprintf(b, sizeof b, "WRECK %d CARS IN DEMOLITION DERBY", c.target); break;
        case CH_BLACKBOX_HOLD: snprintf(b, sizeof b, "HOLD THE BLACK BOX FOR %d SECONDS", c.target); break;
        case CH_CONVOY_TRUCK: snprintf(b, sizeof b, "DEAL %d CLAW DAMAGE TO THE CONVOY TRUCK/CARS", c.target); break;
        case CH_DROPKICK_KILLS: snprintf(b, sizeof b, "GET %d DROPKICK KILLS (SPRINT, JUMP, MELEE)", c.target); break;
        default: snprintf(b, sizeof b, "?"); break;
    }
    return b;
}
void rollover(Profile& p, int day) {
    int wk = weekNumber(day);
    if (p.dayStamp != day) { p.dayStamp = day; for (int i = 0; i < 3; i++) { p.dprog[i] = 0; p.ddone[i] = false; } }
    if (p.weekStamp != wk) { p.weekStamp = wk; for (int i = 0; i < 3; i++) { p.wprog[i] = 0; p.wdone[i] = false; } }
}
static int chNote(Profile& p, int kind, int weapon, int amount, int day) {
    ChallengeDef d[3], w[3];
    dailyChallenges(day, d); weeklyChallenges(weekNumber(day), w);
    int bonus = 0;
    for (int i = 0; i < 3; i++) {
        if (!p.ddone[i] && d[i].kind == kind && ((kind != CH_WEAPON_KILLS && kind != CH_FUN_WIN) || d[i].param == weapon)) {
            p.dprog[i] += amount;
            if (p.dprog[i] >= d[i].target) { p.dprog[i] = d[i].target; p.ddone[i] = true; bonus += d[i].reward; }
        }
        if (!p.wdone[i] && w[i].kind == kind && ((kind != CH_WEAPON_KILLS && kind != CH_FUN_WIN) || w[i].param == weapon)) {
            p.wprog[i] += amount;
            if (p.wprog[i] >= w[i].target) { p.wprog[i] = w[i].target; p.wdone[i] = true; bonus += w[i].reward; }
        }
    }
    return bonus;
}
AwardResult award(Profile& p, int ev, int weapon, int wave, int day) {
    AwardResult r;
    rollover(p, day);
    r.levelBefore = p.level();
    int xp = xpValue(ev, wave);
    p.xp += xp;
    r.xp = xp;
    int bonus = 0, done = 0;
    auto cnt = [&](int b) { if (b > 0) done++; return b; };
    if (ev == XPE_KILL || ev == XPE_PVP_KILL) {
        p.kills++;
        bonus += cnt(chNote(p, CH_KILLS, weapon, 1, day));
        if (weapon == dropkick::WEAPON) bonus += cnt(chNote(p, CH_DROPKICK_KILLS, weapon, 1, day));
        if (wOk(weapon)) bonus += cnt(chNote(p, CH_WEAPON_KILLS, weapon, 1, day));
    } else if (ev == XPE_HEADSHOT) { p.headshots++; bonus += cnt(chNote(p, CH_HEADSHOTS, weapon, 1, day)); }
    else if (ev == XPE_OBJECTIVE) { p.objectives++; bonus += cnt(chNote(p, CH_OBJECTIVES, weapon, 1, day)); }
    else if (ev == XPE_WAVE) { p.waves++; bonus += cnt(chNote(p, CH_WAVES, weapon, 1, day)); }
    else if (ev == XPE_MATCH_END) p.matches++;
    else if (ev == XPE_MATCH_WIN) p.wins++;
    int wx = weaponXpValue(ev);
    if (wx > 0 && wOk(weapon)) p.wxp[weapon] += wx;
    bonus += cnt(chNote(p, CH_XP, weapon, xp, day));
    p.xp += bonus;
    r.bonusXp = bonus; r.challengesDone = done;
    r.levelAfter = p.level();
    armory::refreshUnlocks(p);
    return r;
}
AwardResult noteChallenge(Profile& p, int kind, int param, int amount, int day) {
    AwardResult r;
    rollover(p, day);
    r.levelBefore = p.level();
    if (amount > 0) r.bonusXp = chNote(p, kind, param, amount, day);
    if (r.bonusXp > 0) { r.challengesDone = 1; p.xp += r.bonusXp; }
    r.levelAfter = p.level();
    if (r.bonusXp > 0) armory::refreshUnlocks(p);
    return r;
}
void noteDeath(Profile& p) { p.deaths++; }

// ------------------------------------------------------------------ one match
void MatchRecord::begin(const Profile& p) {
    *this = MatchRecord();
    start = p;
    armory::refreshUnlocks(start);      // anything already earned is not news at the end of the match
}
void MatchRecord::kill(int combo) {
    bestStreak = std::max(bestStreak, ++streak);
    if (combo >= 2) multi[std::min(combo, 4) - 2]++;
}
static bool freeOptic(const armory::AttachmentDef& d, int weapon) { return d.slot == armory::OPTIC && (d.optic == OPT_IRON || d.optic == weaponStockOptic(weapon)); }
std::vector<MatchWeapon> matchWeapons(const MatchRecord& m, const Profile& now) {
    std::vector<MatchWeapon> out;
    for (int w = 0; w < WPN_MAX; w++) {
        if (!wOk(w) || now.wxp[w] <= m.start.wxp[w]) continue;
        MatchWeapon r;
        r.weapon = w; r.xp = now.wxp[w]; r.gained = r.xp - m.start.wxp[w];
        auto step = [&](long need, const char* name) {
            if (need <= r.xp) r.from = std::max(r.from, need);
            else if (!r.next || need < r.next) { r.next = need; r.nextName = name; }
        };
        for (const auto& d : armory::attachmentDefs())
            if (armory::compatible(w, d.slot, d.id) && !freeOptic(d, w)) step(d.xp, d.name);
        for (int c = 1; c <= 9; c++) step(camoXpNeeded(c), camoName(c));
        out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](const MatchWeapon& a, const MatchWeapon& b) { return a.gained > b.gained; });
    return out;
}
std::vector<std::string> matchUnlocks(const MatchRecord& m, const Profile& now) {
    std::vector<std::string> out;
    const Profile& was = m.start;
    if (now.level() > was.level()) out.push_back("LEVEL " + std::to_string(now.level()) + " REACHED");
    for (const auto& a : now.inventory.attachments) {
        const auto* d = armory::attachmentDef(a.second);
        if (d && !freeOptic(*d, a.first) && !was.inventory.attachments.count(a)) out.push_back(std::string(d->name) + " / " + armory::weaponName(a.first));
    }
    for (const auto& s : now.inventory.skins)       // level camos arrive on every weapon at once: listed once below
        if (s.second < 10 && !was.inventory.skins.count(s)) out.push_back(std::string(camoName(s.second)) + " CAMO / " + armory::weaponName(s.first));
    for (int c = 10; c < CAMO_COUNT; c++)
        if (now.level() >= camoLevelNeeded(c) && was.level() < camoLevelNeeded(c)) out.push_back(std::string(camoName(c)) + " CAMO / ALL WEAPONS");
    for (int i = 0; i < CHARM_COUNT; i++) if (charmUnlocked(now, i) && !charmUnlocked(was, i)) out.push_back(std::string(charmName(i)) + " CHARM");
    for (int i = 0; i < EMBLEM_COUNT; i++) if (emblemUnlocked(now, i) && !emblemUnlocked(was, i)) out.push_back(std::string(emblemName(i)) + " EMBLEM");
    for (int i = 0; i < TITLE_COUNT; i++) if (titleUnlocked(now, i) && !titleUnlocked(was, i)) out.push_back(std::string(titleName(i)) + " TITLE");
    ChallengeDef d[3], w[3];
    dailyChallenges(now.dayStamp, d); weeklyChallenges(now.weekStamp, w);
    for (int i = 0; i < 3; i++) if (now.ddone[i] && !(was.ddone[i] && was.dayStamp == now.dayStamp)) out.push_back("DAILY DONE: " + challengeText(d[i]));
    for (int i = 0; i < 3; i++) if (now.wdone[i] && !(was.wdone[i] && was.weekStamp == now.weekStamp)) out.push_back("WEEKLY DONE: " + challengeText(w[i]));
    return out;
}

// ------------------------------------------------------------------ save / load
// Deleting a weapon moved every higher id down, so a file's ids are read through the roster that wrote it,
// identified by its format version and "roster" size. These are the ids (in the writer's numbering) that are gone:
//   versions up to 15 and 17     G22, M1911A1, P38, HG-01..06, RV-02
//   version 16 with 90 weapons   G22, M1911A1, P38
//   version 16 with 88 weapons   G22
// Version 16 with 87 weapons and later versions use the current ids. Deleting another gun needs a new row here.
static std::vector<int> deletedIds(int ver, int roster) {
    static const int gone[] = {1, 16, 19, 63, 64, 65, 66, 67, 68, 70};
    int n = 0;
    if (ver <= 15 || ver == 17) n = 10;
    else if (ver == 16) n = roster == 90 ? 3 : roster == 88 ? 1 : 0;
    return std::vector<int>(gone, gone + n);
}
static int deletedBelow(const std::vector<int>& gone, int id) {
    return (int)std::count_if(gone.begin(), gone.end(), [id](int g) { return g < id; });
}
int currentWeaponId(const std::vector<int>& gone, int saved) {
    if (saved < 0 || std::find(gone.begin(), gone.end(), saved) != gone.end()) return -1;
    return saved - deletedBelow(gone, saved);
}
static unsigned fnv(const char* s, size_t n) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; }
    return h;
}
std::string serialize(const Profile& p) {
    std::string o;
    char b[256];
    snprintf(b, sizeof b, "BREACHPROF %d\n", VERSION); o += b;
    o += "roster "+std::to_string(WEAPON_COUNT)+"\n";
    snprintf(b, sizeof b, "xp %ld\nstats %d %d %d %d %d %d %d %ld\n", p.xp, p.kills, p.headshots, p.deaths, p.waves, p.objectives, p.matches, p.wins, p.playSec); o += b;
    snprintf(b, sizeof b, "cosm %d %d %d\n", p.charm, p.emblem, p.title); o += b;
    o += "wk"; for(int w:p.weaponKeys)o += " "+std::to_string(w); o += "\n";
    snprintf(b, sizeof b, "chal %d %d\n", p.dayStamp, p.weekStamp); o += b;
    snprintf(b, sizeof b, "dprog %d %d %d %d %d %d\n", p.dprog[0], p.dprog[1], p.dprog[2], p.ddone[0], p.ddone[1], p.ddone[2]); o += b;
    snprintf(b, sizeof b, "wprog %d %d %d %d %d %d\n", p.wprog[0], p.wprog[1], p.wprog[2], p.wdone[0], p.wdone[1], p.wdone[2]); o += b;
    for (int i = 0; i < WPN_MAX; i++) if (p.wxp[i] || p.camo[i]) { snprintf(b, sizeof b, "w %d %ld %d\n", i, p.wxp[i], p.camo[i]); o += b; }
    const auto& inv = p.inventory;
    snprintf(b, sizeof b, "armory %zu %d\n", inv.loadouts.size(), inv.active); o += b;
    WeaponBits mask;
    for (int w = 0; w < armory::WEAPON_CAP; w++) if (inv.weapons[w]) mask.set(w);
    o += "owned " + std::to_string(mask.words[0]) + "\n";
    if(WEAPON_COUNT>32)o+="owned_extra "+std::to_string(mask.words[1])+" "+std::to_string(mask.words[2])+" "+std::to_string(mask.words[3])+"\n";
    for (auto a : inv.attachments) o += "oa " + std::to_string(a.first) + " " + std::to_string(a.second) + "\n";
    for (auto s : inv.skins) o += "os " + std::to_string(s.first) + " " + std::to_string(s.second) + "\n";
    for (int c : inv.charms) o += "oc " + std::to_string(c) + "\n";
    for (int s : inv.stickers) o += "ot " + std::to_string(s) + "\n";
    for (size_t n = 0; n < inv.loadouts.size(); n++) {
        const auto& l = inv.loadouts[n];
        o += "ln " + std::to_string(n) + " " + l.name + "\n";
        snprintf(b, sizeof b, "ll %zu %d %d %d %d\n", n, l.melee, l.lethal, l.tactical, l.fieldUpgrade); o += b;
        snprintf(b, sizeof b, "lp %zu %d %d %d\n", n, l.perks[0], l.perks[1], l.perks[2]); o += b;
        snprintf(b, sizeof b, "ls %zu %d %d %d\n", n, l.streaks[0], l.streaks[1], l.streaks[2]); o += b;
        snprintf(b, sizeof b, "lg %zu %d %d %d\n", n, l.gadgets[0], l.gadgets[1], l.gadgets[2]); o += b;
        for (int g = 0; g < 2; g++) {
            const auto& c = l.build[g];
            o += "lc " + std::to_string(n) + " " + std::to_string(g) + " " + std::to_string(c.weapon);
            for (int a : c.attachments) o += " " + std::to_string(a);
            o += " " + std::to_string(c.skin) + " " + std::to_string(c.charm);
            for (int s : c.stickers) o += " " + std::to_string(s);
            o += "\n";
        }
    }
    unsigned h = fnv(o.data(), o.size());
    snprintf(b, sizeof b, "crc %08x\n", h); o += b;
    return o;
}
bool parse(const std::string& text, Profile& out) {
    if (text.size() < 16 || text.size() > 65536 || text.find('\0') != std::string::npos) return false;
    size_t cp = text.rfind("crc ");
    if (cp == std::string::npos || cp == 0 || text[cp - 1] != '\n' || text.size() - cp != 13 || text.back() != '\n') return false;
    for (size_t n = cp + 4; n < cp + 12; n++) if (!std::isxdigit((unsigned char)text[n])) return false;
    unsigned want = 0;
    if (sscanf(text.c_str() + cp, "crc %x", &want) != 1) return false;
    if (fnv(text.data(), cp) != want) return false;
    size_t first = text.find('\n');
    std::istringstream header(text.substr(0, first));
    std::string key, extra;
    int ver;
    if (!(header >> key >> ver) || key != "BREACHPROF" || ver < 1 || ver > VERSION || (header >> extra)) return false;
    Profile p;
    std::array<armory::LegacyClass, armory::LEGACY_CLASS_COUNT> legacy;
    std::array<int, 3> legacyKit{{0, 1, 2}};
    std::vector<int> legacyHeld;
    const bool v2 = ver >= LOADOUT_VERSION;
    const int maxSlots = v2 ? armory::MAX_LOADOUTS : 12;
    int activeClass = -1, active = -1;
    int fields = 0, names = 0, classes = 0;
    WeaponBits wxSeen;
    bool hasArmory = false, hasOwned = false, hasOwnedExtra=false, hasGadgets = false, hasWeaponKeys = false;
    // The ids depend on the roster size, so it is read before any record that holds one.
    int savedRoster = 0;
    const size_t rosterAt = text.find("\nroster ");
    if (ver >= 4 && rosterAt != std::string::npos) savedRoster = atoi(text.c_str() + rosterAt + 8);
    const std::vector<int> gone = deletedIds(ver, savedRoster);
    const int savedCount = WEAPON_COUNT + (int)gone.size();
    const int savedPreArsenal = PRE_ARSENAL_WEAPON_COUNT + deletedBelow(gone, 27);   // 27 = first arsenal id before the deletions
    if (ver < 4) savedRoster = savedPreArsenal;
    // A deleted gun was always a handgun: whoever carried one now carries the DEAGLE.
    auto heldWeapon = [&](int& w) {
        if (w < 0 || w >= savedCount) return;          // out of range: sanitize replaces it
        const int now = currentWeaponId(gone, w);
        w = now < 0 ? W_DEAGLE : now;
    };
    bool hasRoster=false;
    std::array<bool, armory::WEAPON_CAP> savedOwned{};
    std::array<int, 12> loadFields{};
    size_t pos = first + 1;
    while (pos < cp) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos || e > cp || e - pos > 512) return false;
        std::string ln = text.substr(pos, e - pos);
        pos = e + 1;
        std::istringstream in(ln);
        if (!(in >> key)) return false;
        auto once = [&](int bit) { if (fields & bit) return false; fields |= bit; return true; };
        if(ver>=4&&key=="roster") {
            int n;
            if(hasRoster||!(in>>n)||n!=savedRoster||n<savedPreArsenal||n>savedCount)return false;hasRoster=true;
        }
        else if (key == "xp") { if (!once(1) || !(in >> p.xp)) return false; }
        else if (key == "stats") { if (!once(2) || !(in >> p.kills >> p.headshots >> p.deaths >> p.waves >> p.objectives >> p.matches >> p.wins >> p.playSec)) return false; }
        else if (key == "cosm") { if (!once(4) || !(in >> p.charm >> p.emblem >> p.title) || (!v2 && !(in >> activeClass))) return false; }
        else if (!v2 && ver >= 3 && key == "gk") {
            if(hasGadgets || !(in >> legacyKit[0] >> legacyKit[1] >> legacyKit[2])) return false;
            hasGadgets=true;
        }
        else if (ver >= 3 && key == "wk") {
            if(hasWeaponKeys)return false;
            for(int& w:p.weaponKeys) {
                if(!(in>>w))return false;
                if(w>=0&&w<savedCount)w=currentWeaponId(gone,w);      // a deleted gun's key is refilled by sanitize
            }
            hasWeaponKeys=true;
        }
        else if (key == "chal") { if (!once(8) || !(in >> p.dayStamp >> p.weekStamp)) return false; }
        else if (key == "dprog" || key == "wprog") {
            const bool daily = key == "dprog";
            int* progress = daily ? p.dprog : p.wprog;
            bool* done = daily ? p.ddone : p.wdone;
            int a[3];
            if (!once(daily ? 16 : 32) || !(in >> progress[0] >> progress[1] >> progress[2] >> a[0] >> a[1] >> a[2])) return false;
            for (int n = 0; n < 3; n++) { if (a[n] != 0 && a[n] != 1) return false; done[n] = a[n] != 0; }
        } else if (key == "w") {
            int n;
            if (!(in >> n) || n < 0 || n >= savedCount || wxSeen.test(n)) return false;
            wxSeen.set(n);
            long xp; int camo;
            if (!(in >> xp >> camo)) return false;
            const int now = currentWeaponId(gone, n);
            if (now >= 0) { p.wxp[now] = xp; p.camo[now] = camo; }
        } else if (!v2 && (key == "cn" || key == "cl")) {
            int n;
            if (!(in >> n) || n < 0 || n >= armory::LEGACY_CLASS_COUNT) return false;
            auto& c = legacy[n];
            if (key == "cn") {
                if (names & (1 << n)) return false;
                names |= 1 << n;
                std::getline(in >> std::ws, c.name);
                if (c.name.empty()) return false;
            } else {
                if (classes & (1 << n)) return false;
                classes |= 1 << n;
                int s0, g0, s1, g1, used;
                if (!(in >> c.primary >> c.secondary >> c.melee >> c.grenade >> c.optic[0] >> s0 >> g0 >> c.optic[1] >> s1 >> g1 >> c.perk >> used)) return false;
                for (int b : {s0, g0, s1, g1, used}) if (b != 0 && b != 1) return false;
                heldWeapon(c.primary); heldWeapon(c.secondary);
                c.supp[0] = s0 != 0; c.grip[0] = g0 != 0; c.supp[1] = s1 != 0; c.grip[1] = g1 != 0; c.used = used != 0;
            }
        } else if (ver >= 2 && key == "armory") {
            int count;
            if (hasArmory || !(in >> count >> active) || count < 1 || count > maxSlots) return false;
            hasArmory = true;
            p.inventory.active = active;
            p.inventory.loadouts.assign(count, armory::Loadout());
            legacyHeld.assign(count, 0);
        } else if (ver >= 2 && hasArmory && key == "owned") {
            unsigned long long mask;
            if (hasOwned || !(in >> mask) || mask > 0xffffffffULL) return false;
            hasOwned = true;
            for (int w = 0; w < 32; w++) savedOwned[w] = (mask & (1ULL << w)) != 0;
        } else if(ver>=5&&hasArmory&&key=="owned_extra") {
            unsigned long long middle,high,top=0;
            if(hasOwnedExtra||!(in>>middle>>high)||middle>0xffffffffULL||high>0xffffffffULL)return false;
            // Absent in the two-word format; every later build writes it.
            if(!(in>>top)){in.clear();top=0;}else if(top>0xffffffffULL)return false;
            hasOwnedExtra=true;
            for(int w=32;w<armory::WEAPON_CAP;w++)savedOwned[w]=((w<64?middle:w<96?high:top)>>(w%32)&1ULL)!=0;
        } else if (ver >= 2 && hasArmory && (key == "oa" || key == "os")) {
            int w, id;
            if (!(in >> w >> id) || w < 0 || w >= savedCount) return false;
            w = currentWeaponId(gone, w);
            if (w < 0) {}                                  // parts and camos of a deleted gun go with it
            else if (key == "oa") { if (!armory::grantAttachment(p.inventory, w, id)) return false; }
            else if (!armory::grantSkin(p.inventory, w, id)) return false;
        } else if (ver >= 2 && hasArmory && (key == "oc" || key == "ot")) {
            int id;
            if (!(in >> id)) return false;
            if (key == "oc") { if (!armory::grantCharm(p.inventory, id)) return false; }
            else if (!armory::grantSticker(p.inventory, id)) return false;
        } else if (ver >= 2 && hasArmory && (key == "ln" || key == "ll" || key == "lc" || (ver >= 3 && key == "lg") || (v2 && (key == "lp" || key == "ls")))) {
            int n;
            if (!(in >> n) || n < 0 || n >= (int)p.inventory.loadouts.size()) return false;
            auto& l = p.inventory.loadouts[n];
            int flag = key == "ln" ? 1 : 2;
            if (key == "ln") { std::getline(in >> std::ws, l.name); if (l.name.empty()) return false; }
            else if (key == "ll") {
                int oldPerk;
                if (!(in >> l.melee)) return false;
                if (v2) { if (!(in >> l.lethal >> l.tactical >> l.fieldUpgrade)) return false; }
                else if (!(in >> legacyHeld[n] >> oldPerk)) return false; // The old perk slot never held a perk.
            }
            else if (key == "lp") { flag=32; if(!(in >> l.perks[0] >> l.perks[1] >> l.perks[2])) return false; }
            else if (key == "ls") { flag=64; if(!(in >> l.streaks[0] >> l.streaks[1] >> l.streaks[2])) return false; }
            else if (key == "lg") { flag=16; if(!(in >> l.gadgets[0] >> l.gadgets[1] >> l.gadgets[2])) return false; }
            else {
                int g;
                if (!(in >> g) || g < 0 || g > 1) return false;
                flag = 4 << g;
                auto& c = l.build[g];
                if (!(in >> c.weapon)) return false;
                for (int& a : c.attachments) if (!(in >> a)) return false;
                if (!(in >> c.skin >> c.charm)) return false;
                for (int& s : c.stickers) if (!(in >> s)) return false;
                if (c.weapon >= 0 && c.weapon < savedCount && currentWeaponId(gone, c.weapon) < 0) { c = armory::WeaponConfig(); c.weapon = W_DEAGLE; }
                else heldWeapon(c.weapon);
            }
            if (loadFields[n] & flag) return false;
            loadFields[n] |= flag;
        } else {
            return false;
        }
        if (in >> extra) return false;
    }
    if (fields != 63 || (!v2 && (names != 31 || classes != 31))) return false;
    if(ver>=4&&!hasRoster)return false;
    if(ver>=4&&savedRoster>savedPreArsenal+5*(ver-3))return false;
    if(ver>=5&&savedRoster>32&&!hasOwnedExtra)return false;
    if (ver >= 2) {
        if (!hasArmory || !hasOwned) return false;
        if(!v2 && ver >= 3 && !hasGadgets) return false;
        for (size_t n = 0; n < p.inventory.loadouts.size(); n++) {
            if (loadFields[n] != (v2 ? 127 : ver >= 3 ? 31 : 15)) return false;
            if (v2) continue;
            auto& l=p.inventory.loadouts[n];
            if(ver == 2) { l.gadgets={{legacyHeld[n],GT_FRAG,GT_FLASH}};armory::normalizeGadgets(l.gadgets); }
            armory::equipmentFromKit(l, legacyHeld[n]);
        }
    } else armory::migrateLegacy(p, legacy, activeClass);
    if (!v2) {
        auto& inv = p.inventory;
        // Only ten custom slots remain: keep the selected kit even if it sat beyond them.
        if ((int)inv.loadouts.size() > armory::MAX_LOADOUTS) {
            if (inv.active >= armory::MAX_LOADOUTS && inv.active < (int)inv.loadouts.size()) {
                inv.loadouts[armory::MAX_LOADOUTS - 1] = inv.loadouts[inv.active];
                inv.active = armory::MAX_LOADOUTS - 1;
            }
            inv.loadouts.resize(armory::MAX_LOADOUTS);
        }
        // The old "start weapon" choice had its own gadget kit: give it a real class of its own.
        if (inv.active < 0 || inv.active >= (int)inv.loadouts.size()) {
            const int n = armory::createLoadout(inv, "ARSENAL");
            inv.active = p.startClass = n < 0 ? 0 : n;
            if (n < 0) p.startClass = -1;
            else {
                auto& l = inv.loadouts[n];
                l.gadgets = legacyKit; armory::normalizeGadgets(l.gadgets);
                armory::equipmentFromKit(l, l.gadgets[0]);
                if (!armory::isSidearm(l.build[1].weapon)) l.perks[0] = PERK_OVERKILL;   // keep an old two-primary class intact
            }
        }
        p.arsenalGadgets = legacyKit;
    }
    if (hasOwned) {
        p.inventory.weapons.fill(false);
        for (int w = 0; w < savedCount && w < armory::WEAPON_CAP; w++)
            if (currentWeaponId(gone, w) >= 0) p.inventory.weapons[currentWeaponId(gone, w)] = savedOwned[w];
    }
    for(int w=savedRoster-deletedBelow(gone,savedRoster);w<WEAPON_COUNT;w++)p.inventory.weapons[w]=true;   // added since that save
    p.deletedWeaponIds = gone;
    sanitize(p);
    out = p;
    return true;
}
void sanitize(Profile& p) {
    armory::normalizeGadgets(p.arsenalGadgets);
    armory::normalizeWeaponKeys(p.weaponKeys);
    p.xp = std::max(0L, std::min(p.xp, 100000000L));
    auto cl = [](int& v, int hi) { v = std::max(0, std::min(v, hi)); };
    cl(p.kills, 100000000); cl(p.headshots, 100000000); cl(p.deaths, 100000000); cl(p.waves, 100000000);
    cl(p.objectives, 100000000); cl(p.matches, 100000000); cl(p.wins, 100000000);
    p.playSec = std::max(0L, std::min(p.playSec, 1000000000L));
    for (int i = 0; i < 3; i++) { cl(p.dprog[i], 100000); cl(p.wprog[i], 100000); }
    for (int i = 0; i < WPN_MAX; i++) { p.wxp[i] = std::max(0L, std::min(p.wxp[i], 100000000L)); if (p.camo[i] < 0 || p.camo[i] >= CAMO_COUNT) p.camo[i] = 0; }
    if (p.charm < -1 || p.charm >= CHARM_COUNT) p.charm = -1;
    if (p.emblem < 0 || p.emblem >= EMBLEM_COUNT) p.emblem = 0;
    if (p.title < 0 || p.title >= TITLE_COUNT) p.title = 0;
    // cosmetics must be unlocked; camos too (a hand edited file cannot grant them)
    if (p.charm >= 0 && !charmUnlocked(p, p.charm)) p.charm = -1;
    if (!emblemUnlocked(p, p.emblem)) p.emblem = 0;
    if (!titleUnlocked(p, p.title)) p.title = 0;
    for (int i = 0; i < WPN_MAX; i++) if (p.camo[i] && !camoUnlocked(p, i, p.camo[i])) p.camo[i] = 0;
    armory::sanitize(p);
}
static std::string readAll(const std::string& path, bool& ok) {
    ok = false;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return "";
    std::string s;
    char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) { s.append(buf, n); if (s.size() > 70000) break; }
    ok = ferror(f) == 0;
    fclose(f);
    return s;
}
static int fileVersion(const std::string& text) {
    std::istringstream in(text.substr(0, text.find('\n')));
    std::string magic, version, extra;
    if (!(in >> magic >> version) || magic != "BREACHPROF" || (in >> extra)) return -1;
    int n = 0;
    for (char c : version) {
        if (c < '0' || c > '9') return -1;
        n = std::min(VERSION + 1, n * 10 + c - '0');
    }
    return n;
}
static bool unsupportedVersion(const std::string& text) { return fileVersion(text) > VERSION; }
bool saveTo(const Profile& p, const std::string& path) {
    if (p.storageReadOnly) return false;
    bool exists;
    std::string previous = readAll(path, exists);
    if (!exists && GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    if (unsupportedVersion(previous)) return false;
    Profile old;
    bool previousGood = exists && parse(previous, old);
    if (!previousGood) {
        bool backupExists;
        if (unsupportedVersion(readAll(path + ".bak", backupExists))) return false;
    }
    Profile clean = p; sanitize(clean);
    std::string tmp = path + ".tmp", data = serialize(clean);
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) { logLine("profile: cannot write %s", tmp.c_str()); return false; }
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (fflush(f) == 0) && ok;
    if (ok) ok = _commit(_fileno(f)) == 0;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { DeleteFileA(tmp.c_str()); return false; }
    // Keep a permanent pre-migration copy, and never replace a good backup with corrupt input.
    if (previousGood) {
        if (fileVersion(previous) == 1 && GetFileAttributesA((path + ".v1.bak").c_str()) == INVALID_FILE_ATTRIBUTES &&
            !CopyFileA(path.c_str(), (path + ".v1.bak").c_str(), TRUE)) { DeleteFileA(tmp.c_str()); return false; }
        if (fileVersion(previous) < LOADOUT_VERSION && GetFileAttributesA((path + ".pre-loadout.bak").c_str()) == INVALID_FILE_ATTRIBUTES &&
            !CopyFileA(path.c_str(), (path + ".pre-loadout.bak").c_str(), TRUE)) { DeleteFileA(tmp.c_str()); return false; }
        if (!CopyFileA(path.c_str(), (path + ".bak").c_str(), FALSE)) { DeleteFileA(tmp.c_str()); return false; }
    }
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        logLine("profile: rename failed (%lu)", GetLastError());
        DeleteFileA(tmp.c_str());
        return false;
    }
    return true;
}
int loadFrom(const std::string& path, Profile& out) {
    Profile tmp;
    bool ok;
    std::string s = readAll(path, ok);
    auto unsupported = [&]() {
        out = Profile(); sanitize(out); out.storageReadOnly = true;
        return PL_UNSUPPORTED_VERSION;
    };
    if (ok) {
        if (unsupportedVersion(s)) return unsupported();
        if (parse(s, tmp)) { out = tmp; return PL_OK; }
        logLine("profile: %s is corrupt, trying the backup", path.c_str());
        CopyFileA(path.c_str(), (path + ".corrupt").c_str(), FALSE);
        std::string b = readAll(path + ".bak", ok);
        if (ok && unsupportedVersion(b)) return unsupported();
        if (ok && parse(b, tmp)) { out = tmp; return PL_RECOVERED_BAK; }
        out = Profile(); sanitize(out);
        return PL_CORRUPT_DEFAULTS;
    }
    std::string b = readAll(path + ".bak", ok);
    if (ok && unsupportedVersion(b)) return unsupported();
    if (ok && parse(b, tmp)) { out = tmp; return PL_RECOVERED_BAK; }
    out = Profile();
    sanitize(out);
    return PL_MISSING;
}
std::string profilePath() {
    char path[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) slash[1] = 0; else path[0] = 0;
    return std::string(path) + "profile.dat";
}
void profileLoad() {
    int st = loadFrom(profilePath(), g_prof);
    if (g_prof.storageReadOnly) g_profReadOnly = true;
    g_profDirty = false;
    logLine("profile: loaded (status %d) level %d xp %ld", st, g_prof.level(), g_prof.xp);
}
void profileSave() {
    if (g_profReadOnly || g_prof.storageReadOnly) return;
    if (saveTo(g_prof, profilePath())) g_profDirty = false;
}

// ------------------------------------------------------------------ LAN identity
std::string encodeIdent(int id, const Profile& p) {
    char b[64];
    snprintf(b, sizeof b, "LV %d %d %d %d %d", id, p.level(), p.title, p.emblem, p.charm);
    return b;
}
bool decodeIdent(const char* line, int& id, int& level, int& title, int& emblem, int& charm) {
    if (!line || strncmp(line, "LV ", 3) != 0) return false;
    if (sscanf(line, "LV %d %d %d %d %d", &id, &level, &title, &emblem, &charm) != 5) return false;
    if (level < 1 || level > MAX_LEVEL || title < 0 || title >= TITLE_COUNT || emblem < 0 || emblem >= EMBLEM_COUNT || charm < -1 || charm >= CHARM_COUNT) return false;
    return true;
}

// ------------------------------------------------------------------ spectating
SpecRules specRules(int mode, bool matchOver, bool anyTarget) {
    SpecRules r;
    r.follow = anyTarget;
    // team PvP with living teammates: follow only (a free camera would scout for the team); everything else may free-fly
    r.freecam = (mode != SPM_TEAM) || matchOver || !anyTarget;
    return r;
}
std::vector<int> specTargets(int mode, int myId, int myTeam, const std::vector<SpecPlayer>& all) {
    std::vector<int> t;
    for (auto& p : all) {
        if (p.id == myId || !p.alive) continue;
        if (mode != SPM_FFA && p.team != myTeam) continue;
        t.push_back(p.id);
    }
    std::sort(t.begin(), t.end());
    return t;
}
int specCycle(const std::vector<int>& t, int cur, int dir) {
    if (t.empty()) return -1;
    int idx = -1;
    for (size_t i = 0; i < t.size(); i++) if (t[i] == cur) idx = (int)i;
    int n = (int)t.size();
    if (idx < 0) return dir >= 0 ? t[0] : t[n - 1];
    return t[((idx + (dir >= 0 ? 1 : -1)) % n + n) % n];
}
void specUpdate(SpecState& s, int mode, bool over, const std::vector<int>& t) {
    SpecRules r = specRules(mode, over, !t.empty());
    bool valid = false;
    for (int id : t) if (id == s.target) valid = true;
    if (!r.freecam) s.free = false;
    if (s.free) { if (!valid) s.target = -1; return; }
    if (!valid) s.target = t.empty() ? -1 : t[0];
    if (s.target < 0 && r.freecam) s.free = true;
}
void specToggleFree(SpecState& s, int mode, bool over, const std::vector<int>& t) {
    SpecRules r = specRules(mode, over, !t.empty());
    if (s.free) { s.free = false; s.target = t.empty() ? -1 : t[0]; if (s.target < 0 && r.freecam) s.free = true; }
    else if (r.freecam) s.free = true;
}

// ------------------------------------------------------------------ killcam
void KcRing::push(const KcSample& k) {
    if (n > 0 && k.t - last < 0.095f && k.t >= last) return;
    if (n > 0 && k.t < last - 0.5f) clear();      // clock restarted
    s[head] = k; head = (head + 1) % CAP; if (n < CAP) n++;
    last = k.t;
}
std::vector<KcSample> KcRing::extract(float tEnd, float dur) const {
    std::vector<KcSample> o;
    for (int i = 0; i < n; i++) {
        const KcSample& k = s[((head - n + i) % CAP + CAP) % CAP];
        if (k.t >= tEnd - dur - 1e-4f && k.t <= tEnd + 1e-4f) o.push_back(k);
    }
    return o;
}
static const char* KC_FIN = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef";
static const char* KC_CON = "ghijklmnopqrstuvwxyz0123456789+-";
static void putVar(std::string& o, int v) {
    unsigned z = ((unsigned)v << 1) ^ (unsigned)(v >> 31);
    for (;;) {
        unsigned bits = z & 31u; z >>= 5;
        if (z) o += KC_CON[bits]; else { o += KC_FIN[bits]; break; }
    }
}
static bool getVar(const char*& p, int& v) {
    unsigned z = 0; int sh = 0;
    for (int i = 0; i < 7; i++) {
        char ch = *p++;
        const char* f = ch ? strchr(KC_FIN, ch) : nullptr;
        const char* c = ch ? strchr(KC_CON, ch) : nullptr;
        if (!f && !c) return false;
        unsigned bits = (unsigned)(f ? f - KC_FIN : c - KC_CON);
        z |= bits << sh; sh += 5;
        if (f) { v = (int)(z >> 1) ^ -(int)(z & 1); return true; }
    }
    return false;
}
static float wrapPi(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
std::string kcEncode(int killer, int victim, const std::vector<KcSample>& s) {
    char h[64];
    int n = (int)std::min<size_t>(s.size(), 80);
    snprintf(h, sizeof h, "CAM %d %d %d ", killer, victim, n);   // not "K...": reliable payloads starting with K are refused (netDecodeR)
    std::string o = h;
    int px = 0, py = 0, pz = 0, pyaw = 0, ppit = 0, pt = 0;
    for (int i = 0; i < n; i++) {
        int t = (int)std::lround(s[i].t * 100.0f), x = (int)std::lround(s[i].x * 100.0f), y = (int)std::lround(s[i].y * 100.0f), z = (int)std::lround(s[i].z * 100.0f);
        int yw = (int)std::lround(s[i].yaw * 100.0f), pt2 = (int)std::lround(s[i].pitch * 100.0f);
        int dyaw = yw - pyaw;
        const int turn = 628;                                  // 2*pi in 1/100 rad: encode the shortest difference
        while (dyaw > turn / 2) dyaw -= turn;
        while (dyaw < -turn / 2) dyaw += turn;
        putVar(o, i == 0 ? 0 : t - pt);
        putVar(o, x - px); putVar(o, y - py); putVar(o, z - pz);
        putVar(o, i == 0 ? yw : dyaw); putVar(o, pt2 - ppit);
        pt = t; px = x; py = y; pz = z; pyaw = i == 0 ? yw : pyaw + dyaw; ppit = pt2;
    }
    return o;
}
bool kcDecode(const char* line, int& killer, int& victim, std::vector<KcSample>& out) {
    if (!line || strncmp(line, "CAM ", 4) != 0) return false;
    int n = 0, off = 0;
    if (sscanf(line, "CAM %d %d %d %n", &killer, &victim, &n, &off) < 3 || n < 0 || n > 80 || off <= 0) return false;
    const char* p = line + off;
    std::vector<KcSample> o;
    int px = 0, py = 0, pz = 0, pyaw = 0, ppit = 0, t = 0;
    for (int i = 0; i < n; i++) {
        int d[6];
        for (int k = 0; k < 6; k++) if (!getVar(p, d[k])) return false;
        t += d[0]; px += d[1]; py += d[2]; pz += d[3]; pyaw = i == 0 ? d[4] : pyaw + d[4]; ppit += d[5];
        KcSample k;
        k.t = t / 100.0f; k.x = px / 100.0f; k.y = py / 100.0f; k.z = pz / 100.0f; k.yaw = pyaw / 100.0f; k.pitch = ppit / 100.0f;
        o.push_back(k);
    }
    if (!o.empty()) { float t0 = o[0].t; for (auto& k : o) k.t -= t0; }
    out = o;
    return true;
}
void KcPlayer::start(const std::vector<KcSample>& samples) {
    s = samples; t = 0; skipped = false;
    if (!s.empty()) { float t0 = s[0].t; for (auto& k : s) k.t -= t0; }
    active = s.size() >= 2;
}
void KcPlayer::advance(float dt) {
    if (!active) return;
    t += dt;
    if (t >= duration() + 0.6f) active = false;       // short hold on the last frame, then back to the death view
}
bool KcPlayer::pose(KcSample& o) const {
    if (s.empty()) return false;
    if (t <= s.front().t) { o = s.front(); return true; }
    if (t >= s.back().t) { o = s.back(); return true; }
    for (size_t i = 1; i < s.size(); i++) {
        if (t <= s[i].t) {
            const KcSample &a = s[i - 1], &b = s[i];
            float u = b.t > a.t ? (t - a.t) / (b.t - a.t) : 0.0f;
            o.t = t; o.x = a.x + (b.x - a.x) * u; o.y = a.y + (b.y - a.y) * u; o.z = a.z + (b.z - a.z) * u;
            o.yaw = a.yaw + wrapPi(b.yaw - a.yaw) * u; o.pitch = a.pitch + (b.pitch - a.pitch) * u;
            return true;
        }
    }
    o = s.back();
    return true;
}

} // namespace prog
