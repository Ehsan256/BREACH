// shop.cpp - zombie-mode wall buys, mystery box and pack-a-punch (see shop.h). Rules are pure; the Game glue (placement, interaction, prompt, net) is below.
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
#include <sstream>
#define private public
#include "game.h"
#include "armory_game.h"
#undef private
#include "mapdef.h"
#include "shop.h"
#include "hud_layout.h"

// =================================================================================================== pure rules
int shopWallPrice(int w) {
    switch (w) {
        case W_M4: return 1200;   // M4A1
        case W_M24: return 2500;   // M24 sniper
        case W_SPAS: return 1500;   // SPAS-12
        case W_MP7: return 1000;   // MP7
        case W_AK: return 1500;   // AK-47
        case W_DEAGLE: return 1800;   // Deagle
        default: break;        // minigun / katana / launcher: box only
    }
    if (isSignatureWeapon(w)) return 0;   // signatures are issued by operator selection
    return 0;
}
int shopWallAmmoPrice(int w) { int p = shopWallPrice(w); return p > 0 ? std::max(50, (p / 2 / 50) * 50) : 0; }
bool shopBoxEligible(int w) { return w >= 0 && w < WEAPON_COUNT && !isHiddenWeapon(w) && (w < STANDARD_WEAPON_COUNT||isArsenalWeapon(w)||w==W_FLINTKNOCK||w==W_MARSHAL) && WEAPONS[w].kind != 1; }
static uint32_t rngNext(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 8; }
int shopBoxRoll(uint32_t& rng, int held, WeaponBits owned) {
    int pool[WEAPON_STORAGE_CAP], n = 0;
    for (int w = 0; w < WEAPON_COUNT; w++) if (shopBoxEligible(w) && w != held) pool[n++] = w;
    if (n == 0) return held;
    // weapons the buyer does not own yet are twice as likely (the box is how you get the ones the walls do not sell)
    int weights[WEAPON_STORAGE_CAP], tot = 0;
    for (int i = 0; i < n; i++) { weights[i] = owned.test(pool[i]) ? 1 : 2; tot += weights[i]; }
    int r = (int)(rngNext(rng) % (uint32_t)tot);
    for (int i = 0; i < n; i++) { if (r < weights[i]) return pool[i]; r -= weights[i]; }
    return pool[n - 1];
}

ShopResult shopPurchase(const ShopObj& o, int held, int* lvl, int& points, WeaponBits& owned, uint32_t& rng, bool inRange) {
    ShopResult r;
    if (!inRange) { r.why = "TOO FAR AWAY"; return r; }
    if (o.kind == SH_WALL) {
        int w = o.weapon;
        bool has = owned.test(w);
        r.cost = has ? shopWallAmmoPrice(w) : shopWallPrice(w);
        r.ammoOnly = has; r.weapon = w;
        if (r.cost <= 0) { r.why = "NOT FOR SALE"; return r; }
        if (points < r.cost) { r.why = "NOT ENOUGH POINTS"; return r; }
        points -= r.cost; owned.set(w); r.ok = true;
    } else if (o.kind == SH_BOX) {
        r.cost = SHOP_BOX_COST;
        if (points < r.cost) { r.why = "NOT ENOUGH POINTS"; return r; }
        points -= r.cost;
        r.weapon = shopBoxRoll(rng, held, owned);
        owned.set(r.weapon); r.ok = true;
    } else if (o.kind == SH_PAP) {
        r.cost = SHOP_PAP_COST;
        if (held < 0 || held >= WEAPON_COUNT || WEAPONS[held].kind == 1) { r.why = "HOLD A GUN"; return r; }
        if (lvl[held] >= UPG_MAX_LEVEL) { r.why = "ALREADY MAX LEVEL"; return r; }
        if (points < r.cost) { r.why = "NOT ENOUGH POINTS"; return r; }
        points -= r.cost;
        lvl[held] = std::min(UPG_MAX_LEVEL, lvl[held] + SHOP_PAP_LEVELS);
        r.weapon = held; r.newLevel = lvl[held]; r.ok = true;
    } else r.why = "?";
    return r;
}

std::string shopEncodeBuy(int obj, int held) { char b[64]; snprintf(b, sizeof b, "UP S B %d %d", obj, held); return b; }
bool shopDecodeBuy(const char* l, int& obj, int& held) { return sscanf(l, "UP S B %d %d", &obj, &held) == 2; }
std::string shopEncodeReply(bool ok, int obj, int w, int lv, int pts) { char b[96]; snprintf(b, sizeof b, "UP S R %d %d %d %d %d", ok ? 1 : 0, obj, w, lv, pts); return b; }
bool shopDecodeReply(const char* l, bool& ok, int& obj, int& w, int& lv, int& pts) { int o = 0; if (sscanf(l, "UP S R %d %d %d %d %d", &o, &obj, &w, &lv, &pts) != 5) return false; ok = o != 0; return true; }
std::string shopEncodeBox(int obj, int w, int pl) { char b[64]; snprintf(b, sizeof b, "UP S X %d %d %d", obj, w, pl); return b; }
bool shopDecodeBox(const char* l, int& obj, int& w, int& pl) { return sscanf(l, "UP S X %d %d %d", &obj, &w, &pl) == 3; }

// =================================================================================================== Game glue
namespace {
struct ShopState {
    std::vector<ShopObj> objs;
    int placedMap = -1; size_t placedCols = 0;
    uint32_t rng = 0xB0C5u;
    std::map<int, WeaponBits> owned;        // host: per net player id; id 0 = the local player when offline
    float msgT = 0; std::string msg; bool msgOk = true;
    float pendingT = 0, cooldown = 0;
    int boxFlashObj = -1; float boxFlashT = 0; int boxFlashWeapon = -1;
    int boughtTotal = 0;
};
ShopState S;
const WeaponBits START_OWNED = weaponBit(W_M4)|weaponBit(W_DEAGLE);       // M4A1 + Desert Eagle sidearm
}

bool shopHandoffReady() { return S.pendingT<=0; }

std::string shopHandoffEncode(int retiringHost) {
    std::ostringstream out;int count=0;for(const auto&entry:S.owned)if(entry.first>0&&entry.first!=retiringHost)count++;
    out<<"SHF2 "<<S.rng<<' '<<count;for(const auto&entry:S.owned)if(entry.first>0&&entry.first!=retiringHost){out<<' '<<entry.first;for(auto word:entry.second.words)out<<' '<<word;}return out.str();
}
bool shopHandoffRestore(const std::string&line,int newHost,bool validateOnly) {
    std::istringstream in(line);std::string tag,extra;uint32_t rng;int count;std::map<int,WeaponBits> owned;
    if(!(in>>tag>>rng>>count)||tag!="SHF2"||count<0||count>16)return false;
    constexpr WeaponBits allWeaponBits=weaponBitsBelow(WEAPON_COUNT);
    for(int i=0;i<count;i++){int id;WeaponBits mask;if(!(in>>id)||id<1||id>1000000||owned.count(id))return false;for(auto& word:mask.words){unsigned long long value;if(!(in>>value)||value>0xffffffffULL)return false;word=uint32_t(value);}if(bool(mask&~allWeaponBits))return false;owned[id]=mask;}
    if(in>>extra)return false;
    if(!validateOnly){const auto local=owned.find(newHost);const WeaponBits localOwned=local==owned.end()?START_OWNED:local->second;owned.erase(newHost);owned[0]=localOwned;S.owned=owned;S.rng=rng;S.pendingT=S.cooldown=0;}
    return true;
}

static bool shopActive(const Game& g) {
    if (g.gameMode != MODE_ZOMBIE || !g.hostilesEnabled || g.demo) return false;
    if (g.net.active() && !g.net.coop()) return false;
    return true;
}

static void shopMsg(const std::string& m, bool ok) { S.msg = m; S.msgOk = ok; S.msgT = 2.4f; }

// ---- placement: ring-sample nav points around the spawn, probe four directions for a wall, keep spread-out spots in distance bands
static bool wallProbe(const Game& g, const Vec3& p, Vec3& wallPt, Vec3& nrm) {
    float bestT = 1.4f; bool ok = false;
    for (int d = 0; d < 4; d++) {
        Vec3 dir = d == 0 ? Vec3(1, 0, 0) : d == 1 ? Vec3(-1, 0, 0) : d == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
        float t = 0; Vec3 n;
        if (g.rayWorld(Vec3(p.x, p.y + 1.3f, p.z), dir, 1.4f, t, n) && t < bestT && std::fabs(n.y) < 0.3f && t > 0.5f) {
            // the whole plaque width must be flat wall: probe 0.5 m either side
            Vec3 side(-dir.z, 0, dir.x); bool flat = true;
            for (int s = -1; s <= 1; s += 2) {
                float t2 = 0; Vec3 n2;
                if (!g.rayWorld(Vec3(p.x + side.x * 0.5f * s, p.y + 1.3f, p.z + side.z * 0.5f * s), dir, 1.4f, t2, n2) || std::fabs(t2 - t) > 0.12f) flat = false;
            }
            if (!flat) continue;
            bestT = t; wallPt = Vec3(p.x, p.y + 1.3f, p.z) + dir * t; nrm = n; ok = true;
        }
    }
    return ok;
}

void shopPlace(Game& g) {
    S.objs.clear();
    S.placedMap = g.mapIndex; S.placedCols = g.colliders.size();
    if (!g.nav.ready()) return;
    uint32_t seed = 0x5105u + (uint32_t)g.mapIndex * 7919u;
    auto rnd = [&]() { return (float)(rngNext(seed) & 0xffff) / 65536.0f; };
    struct Cand { Vec3 stand, wall, nrm; float dSpawn; };
    std::vector<Cand> cands;
    const Vec3 sp = g.playerSpawn;
    for (int i = 0; i < 900 && cands.size() < 80; i++) {
        float a = rnd() * 6.2832f, d = 6.0f + rnd() * 48.0f;
        Vec3 q(sp.x + std::cos(a) * d, sp.y, sp.z + std::sin(a) * d), p;
        if (q.x < g.bounds.minX + 2 || q.x > g.bounds.maxX - 2 || q.z < g.bounds.minZ + 2 || q.z > g.bounds.maxZ - 2) continue;
        if (!g.nav.nearestFree(q, p, 3) || std::fabs(p.y - sp.y) > 0.6f) continue;   // same level as the spawn (highrise spawns on a deck)
        if (g.circleBlocked(p.x, p.z, p.y, 0.4f, 1.8f, 0.3f)) continue;
        Vec3 w, n;
        if (!wallProbe(g, p, w, n)) continue;
        Cand c; c.stand = p; c.wall = w; c.nrm = n; c.dSpawn = std::sqrt((p.x - sp.x) * (p.x - sp.x) + (p.z - sp.z) * (p.z - sp.z));
        cands.push_back(c);
    }
    // layout: 4 wall buys, the box, pack-a-punch. Bands are distances from the player spawn; later pieces keep >= 9 m from earlier ones.
    struct Slot { int kind, weapon; float lo, hi; };
    const Slot slots[6] = { {SH_WALL, W_MP7, 6, 22}, {SH_WALL, W_AK, 10, 36}, {SH_WALL, W_SPAS, 14, 44}, {SH_WALL, W_M24, 20, 56}, {SH_BOX, 0, 12, 40}, {SH_PAP, 0, 22, 60} };
    for (const Slot& s : slots) {
        int best = -1; float bestScore = -1e9f;
        for (int i = 0; i < (int)cands.size(); i++) {
            const Cand& c = cands[i];
            float minD = 1e9f;
            for (const ShopObj& o : S.objs) minD = std::min(minD, std::sqrt((o.pos.x - c.stand.x) * (o.pos.x - c.stand.x) + (o.pos.z - c.stand.z) * (o.pos.z - c.stand.z)));
            if (minD < 9.0f) continue;
            float band = c.dSpawn < s.lo ? s.lo - c.dSpawn : (c.dSpawn > s.hi ? c.dSpawn - s.hi : 0.0f);
            std::vector<Vec3> path;
            float sc = -band * 3.0f + std::min(minD, 25.0f) * 0.2f;
            if (sc > bestScore) {
                if (!g.nav.findPath(sp, c.stand, path) || g.nav.lastPathPartial()) continue;
                bestScore = sc; best = i;
            }
        }
        if (best < 0) continue;
        ShopObj o; o.id = (int)S.objs.size(); o.kind = s.kind; o.weapon = s.weapon;
        o.pos = cands[best].stand; o.wall = cands[best].wall; o.yaw = std::atan2(cands[best].nrm.x, cands[best].nrm.z);
        S.objs.push_back(o);
    }
    logLine("[shop] map %d: placed %d objects (%d candidates)", g.mapIndex, (int)S.objs.size(), (int)cands.size());
}

const std::vector<ShopObj>& shopObjects() { return S.objs; }

static WeaponBits& ownedOf(Game& g, int pid) { auto it = S.owned.find(pid); if (it == S.owned.end()) it = S.owned.emplace(pid, START_OWNED).first; return it->second; }

static void grantWeapon(Game& g, int w, bool ammoOnly) {
    if (w < 0 || w >= WEAPON_COUNT) return;
    g.weapons[w].mag = weaponMagSize(g.weapons[w], w); g.weapons[w].reserve = weaponMaxReserve(g.weapons[w], w);
    g.weapons[w].reloading = false;
    g.loadoutGrant(w);
    if (!ammoOnly && w != g.curWeapon) g.switchWeapon(w);
    if (!g.mute) g.audio.play(SND_PICKUP, 0.6f);
}

static const char* kindName(int k) { return k == SH_WALL ? "WALL BUY" : k == SH_BOX ? "MYSTERY BOX" : "PACK-A-PUNCH"; }

static bool inRange(const ShopObj& o, const Vec3& p, float extra) {
    float dx = p.x - o.pos.x, dz = p.z - o.pos.z;
    return std::sqrt(dx * dx + dz * dz) <= SHOP_RANGE + extra && std::fabs(p.y - o.pos.y) < 2.0f;
}

// Host: one request from player `pid` (the host's own presses come through here too with pid = myId / 0).
static std::string hostBuy(Game& g, int pid, int objId, int held, bool local) {
    if (objId < 0 || objId >= (int)S.objs.size() || !shopActive(g)) return shopEncodeReply(false, objId, -1, -1, g.score);
    const ShopObj& o = S.objs[objId];
    Vec3 pp = g.player.pos; bool found = local;
    if (!local) for (auto& p : g.net.players()) if (p.id == pid) { pp = Vec3(p.x, p.y, p.z); found = true; }
    UpgLevels nl; bool isLocal = local || pid == g.net.myId();
    nl = isLocal ? g_upgLocal : g.upg.table[pid];
    WeaponBits& own = ownedOf(g, isLocal ? 0 : pid);
    int pts = g.score;
    ShopResult r = shopPurchase(o, held, nl.lvl, pts, own, S.rng, found && inRange(o, pp, 0.8f));
    if (!r.ok) return shopEncodeReply(false, objId, -1, -1, g.score);
    g.score = pts; S.boughtTotal++;
    if (r.newLevel >= 0) { if (isLocal) g.upgApplyLevels(nl); else g.upg.table[pid] = nl; g.upg.dirty = true; }
    if (o.kind == SH_BOX && g.net.active() && g.net.isHost()) g.net.sendUpg(0, shopEncodeBox(objId, r.weapon, isLocal ? g.net.myId() : pid));
    return shopEncodeReply(true, objId, r.weapon, r.newLevel, g.score);
}

static void applyReply(Game& g, bool ok, int objId, int w, int lv, int pts, const std::string& refusal) {
    g.score = pts; S.pendingT = 0;
    if (!ok) { shopMsg(refusal.empty() ? "PURCHASE REFUSED" : refusal, false); if (!g.mute) g.audio.play(SND_UI, 0.4f); return; }
    if (objId < 0 || objId >= (int)S.objs.size()) return;
    const ShopObj& o = S.objs[objId];
    if (o.kind == SH_PAP) { shopMsg(std::string(WEAPONS[w].name) + " PACKED -> LEVEL " + std::to_string(lv), true); g.upg.flash = 0.6f; if (!g.mute) g.audio.play(SND_POWERUP, 0.6f); }
    else {
        bool ammo = o.kind == SH_WALL && (S.owned.count(0) ? false : false);
        grantWeapon(g, w, false);
        shopMsg(std::string(o.kind == SH_BOX ? "MYSTERY BOX: " : "BOUGHT: ") + WEAPONS[w].name, true);
        if (o.kind == SH_BOX) { S.boxFlashObj = objId; S.boxFlashT = 1.2f; S.boxFlashWeapon = w; }
    }
}

// local interaction: returns true when a request was made
static bool tryBuy(Game& g, int objId) {
    if (S.cooldown > 0 || objId < 0 || objId >= (int)S.objs.size()) return false;
    S.cooldown = 0.35f;
    const ShopObj& o = S.objs[objId];
    int held = g.curWeapon;
    if (g.net.active() && !g.net.isHost()) {
        if (S.pendingT > 0) return false;
        g.net.requestUpg(shopEncodeBuy(objId, held));
        S.pendingT = 2.0f;
        return true;
    }
    // offline / host: run the same host code path. A pre-check yields the reason text for the refusal.
    UpgLevels probe = g_upgLocal; int pts = g.score; WeaponBits own = ownedOf(g, 0); uint32_t rg = S.rng;
    ShopResult pre = shopPurchase(o, held, probe.lvl, pts, own, rg, true);
    std::string reply = hostBuy(g, g.net.active() ? g.net.myId() : 0, objId, held, true);
    bool ok = false; int ob = 0, w = 0, lv = 0, p2 = 0;
    if (shopDecodeReply(reply.c_str(), ok, ob, w, lv, p2)) applyReply(g, ok, ob, w, lv, p2, pre.why);
    return true;
}

static int nearestObj(const Game& g, float& dist) {
    int best = -1; dist = 1e9f;
    for (const ShopObj& o : S.objs) {
        if (o.kind == SH_PAP && !g.upgShopEnabled) continue;      // pack-a-punch is gone: guns upgrade automatically
        if (!inRange(o, g.player.pos, 0.0f)) continue;
        float dx = g.player.pos.x - o.pos.x, dz = g.player.pos.z - o.pos.z, d = std::sqrt(dx * dx + dz * dz);
        if (d < dist) { dist = d; best = o.id; }
    }
    return best;
}

// per frame (game_update.cpp, next to updateRevive)
void shopUpdate(Game& g, float dt) {
    S.msgT = std::max(0.0f, S.msgT - dt); S.pendingT = std::max(0.0f, S.pendingT - dt); S.cooldown = std::max(0.0f, S.cooldown - dt);
    S.boxFlashT = std::max(0.0f, S.boxFlashT - dt);
    if (!shopActive(g) || g.state != ST_PLAY) return;
    if (S.placedMap != g.mapIndex || S.placedCols != g.colliders.size()) { S.owned.clear(); shopPlace(g); }
    if (g.upg.open || g.player.health <= 0) return;
    float d; int id = nearestObj(g, d);
    if (id >= 0 && g.pressed['E']) { g.pressed['E'] = false; tryBuy(g, id); }
}

// prompt zone + world labels (enemy_types.cpp draws it next to the revive prompt)
void shopDrawPrompt(Game& g, float W, float promptY, float ui) {
    if (!shopActive(g) || g.state != ST_PLAY || S.objs.empty()) return;
    const Vec4 cWhite(0.95f, 0.95f, 0.92f, 1), cGold(1.0f, 0.82f, 0.32f, 1), cRed(1.0f, 0.4f, 0.35f, 1), cGreen(0.45f, 0.95f, 0.5f, 1), cDim(0.7f, 0.74f, 0.72f, 0.85f);
    for (const ShopObj& o : S.objs) {            // distance-faded labels over the plaques
        float dx = o.wall.x - g.player.pos.x, dz = o.wall.z - g.player.pos.z, d = std::sqrt(dx * dx + dz * dz);
        if (d > 18.0f) continue;
        float sx, sy; bool vis;
        g.projectToScreen(g.sceneFrame.vp, Vec3(o.wall.x, o.wall.y + 0.35f, o.wall.z), sx, sy, vis);
        if (!vis) continue;
        float a = d < 12.0f ? 1.0f : (18.0f - d) / 6.0f;
        std::string nm = o.kind == SH_WALL ? WEAPONS[o.weapon].name : kindName(o.kind);
        Vec4 c = o.kind == SH_WALL ? cDim : (o.kind == SH_BOX ? Vec4(0.5f, 0.85f, 1.0f, 0.9f) : Vec4(0.85f, 0.55f, 1.0f, 0.9f));
        c.w *= a;
        g.hud.centered(g.fontSmall, sx, sy, 0.38f * ui, c, nm);
    }
    float d; int id = nearestObj(g, d);
    if (id >= 0 && !g.upg.open) {
        const ShopObj& o = S.objs[id];
        char b[128]; int cost; std::string label;
        WeaponBits own = ownedOf(g, 0);
        if (o.kind == SH_WALL) { bool has = own.test(o.weapon); cost = has ? shopWallAmmoPrice(o.weapon) : shopWallPrice(o.weapon); label = std::string(has ? "AMMO " : "BUY ") + WEAPONS[o.weapon].name; }
        else if (o.kind == SH_BOX) { cost = SHOP_BOX_COST; label = "MYSTERY BOX"; }
        else { cost = SHOP_PAP_COST; label = std::string("PACK-A-PUNCH ") + WEAPONS[g.curWeapon].name; }
        snprintf(b, sizeof b, "[E] %s    %d", label.c_str(), cost);
        g.hud.centered(g.fontSmall, W * 0.5f, promptY + 30.0f * ui, 0.5f * ui, g.score >= cost ? cWhite : cRed, b);
    }
    if (S.msgT > 0.0f && !S.msg.empty()) g.hud.centered(g.fontSmall, W * 0.5f, promptY + 56.0f * ui, 0.46f * ui, S.msgOk ? cGreen : cRed, S.msg);
}

// called first thing in Game::upgNetPump: consumes "UP S ..." lines so the upgrade code never sees them
void shopNetPump(Game& g) {
    if (!g.net.active()) return;
    auto& evs = g.net.evUpg;
    for (size_t i = 0; i < evs.size();) {
        const std::string line = evs[i].line;
        if (line.compare(0, 5, "UP S ") != 0) { i++; continue; }
        int player = evs[i].player;
        evs.erase(evs.begin() + i);
        if (g.net.isHost()) {
            int obj = 0, held = 0;
            if (shopDecodeBuy(line.c_str(), obj, held)) g.net.sendUpg(player, hostBuy(g, player, obj, held, false));
        } else {
            bool ok; int obj, w, lv, pts, pl;
            if (shopDecodeReply(line.c_str(), ok, obj, w, lv, pts)) applyReply(g, ok, obj, w, lv, pts, "");
            else if (shopDecodeBox(line.c_str(), obj, w, pl) && pl != g.net.myId() && w >= 0 && w < WEAPON_COUNT) { shopMsg("A MYSTERY BOX WAS OPENED: " + std::string(WEAPONS[w].name), true); S.boxFlashObj = obj; S.boxFlashT = 1.2f; S.boxFlashWeapon = w; }
        }
    }
}

// =================================================================================================== headless checks (called from zombie_test.cpp)
int runShopChecks(Game& g) {
    int fail = 0, pass = 0;
    char buf[200];
    auto rep = [&](const char* name, bool ok, const char* detail) { if (ok) pass++; else fail++; logLine("[zombietest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail); };
    {
        const auto previous=S.owned;const uint32_t previousRng=S.rng;
        const WeaponBits expected=START_OWNED|weaponBit(WEAPON_COUNT-1);
        S.owned.clear();S.owned[7]=expected;
        const auto line=shopHandoffEncode(99);
        bool roundtrip=shopHandoffRestore(line,7,true)&&shopHandoffRestore(line,7)&&S.owned.size()==1&&S.owned[0]==expected;
        bool rejected=!shopHandoffRestore("SHF2 7 1 7 4294967296 0 0",7,true)&&!shopHandoffRestore("SHF2 7 1 7 3 0",7,true)&&!shopHandoffRestore(line+" trailing",7,true);
        std::ostringstream future;future<<"SHF2 7 1 7";for(auto word:weaponBit(WEAPON_COUNT).words)future<<' '<<word;
        rejected&=!shopHandoffRestore(future.str(),7,true);
        rep("shop: three-word handoff preserves highest registered ownership and rejects truncated, overflowing or future IDs",roundtrip&&rejected,"");
        S.owned=previous;S.rng=previousRng;
    }

    // ---- prices
    bool pricesOk = true;
    for (int w = 0; w < WEAPON_COUNT; w++) { int p = shopWallPrice(w), a = shopWallAmmoPrice(w); if (p > 0 && !(a > 0 && a < p)) pricesOk = false; if (p == 0 && a != 0) pricesOk = false; }
    snprintf(buf, sizeof buf, "m4 %d deagle %d sniper %d box %d pap %d", shopWallPrice(W_M4), shopWallPrice(W_DEAGLE), shopWallPrice(W_M24), SHOP_BOX_COST, SHOP_PAP_COST);
    rep("shop: wall prices > ammo prices, box-only guns not sold on walls", pricesOk && shopWallPrice(W_M134) == 0 && shopWallPrice(W_KATANA) == 0 && shopWallPrice(W_M320) == 0, buf);

    // ---- box pool
    uint32_t rg = 12345u; int hits[WEAPON_STORAGE_CAP] = {0}; bool heldRepeat = false;
    for (int i = 0; i < 600; i++) { int w = shopBoxRoll(rg, W_AK, START_OWNED); if (w == W_AK) heldRepeat = true; if (w >= 0 && w < WEAPON_STORAGE_CAP) hits[w]++; }
    int distinct = 0; for (int w = 0; w < WEAPON_COUNT; w++) if (hits[w]) distinct++;
    snprintf(buf, sizeof buf, "%d distinct, held repeated %d, minigun %d launcher %d katana %d", distinct, (int)heldRepeat, hits[W_M134], hits[W_M320], hits[W_KATANA]);
    rep("shop: mystery box rolls every non-melee gun but never the held one", !heldRepeat && hits[W_KATANA] == 0 && hits[W_M134] > 0 && hits[W_M320] > 0 && distinct >= 7, buf);

    // ---- purchases
    ShopObj wall; wall.kind = SH_WALL; wall.weapon = W_AK; ShopObj box; box.kind = SH_BOX; ShopObj pap; pap.kind = SH_PAP;
    int lvl[UPG_SLOTS] = {0}; WeaponBits own = START_OWNED; uint32_t rr = 7u; int pts = 1000;
    ShopResult r = shopPurchase(wall, W_M4, lvl, pts, own, rr, true);
    bool poor = !r.ok && pts == 1000 && !own.test(W_AK);
    pts = 2000; r = shopPurchase(wall, W_M4, lvl, pts, own, rr, true);
    bool bought = r.ok && pts == 2000 - 1500 && own.test(W_AK) && !r.ammoOnly;
    pts = 1000; r = shopPurchase(wall, W_M4, lvl, pts, own, rr, true);          // again: owned -> half-price ammo
    bool ammo = r.ok && r.ammoOnly && r.cost == shopWallAmmoPrice(W_AK) && pts == 1000 - r.cost;
    pts = 5000; r = shopPurchase(wall, W_M4, lvl, pts, own, rr, false);
    bool farOk = !r.ok && pts == 5000;
    snprintf(buf, sizeof buf, "poor %d bought %d ammo %d range %d", (int)poor, (int)bought, (int)ammo, (int)farOk);
    rep("shop: wall buy charges full then half price, refuses when poor or out of range", poor && bought && ammo && farOk, buf);
    pts = 3000; r = shopPurchase(box, W_M24, lvl, pts, own, rr, true);
    bool boxOk = r.ok && pts == 3000 - SHOP_BOX_COST && r.weapon != W_M24 && shopBoxEligible(r.weapon);
    pts = 900; r = shopPurchase(box, W_M24, lvl, pts, own, rr, true);
    snprintf(buf, sizeof buf, "box ok %d, poor refused %d", (int)boxOk, (int)(!r.ok && pts == 900));
    rep("shop: mystery box takes 950 and rolls a weapon; refuses below 950", boxOk && !r.ok && pts == 900, buf);
    pts = 9000; lvl[W_M4] = 4; r = shopPurchase(pap, W_M4, lvl, pts, own, rr, true);
    bool cap = r.ok && lvl[W_M4] == UPG_MAX_LEVEL && pts == 9000 - SHOP_PAP_COST;
    r = shopPurchase(pap, W_M4, lvl, pts, own, rr, true);
    bool maxRef = !r.ok && pts == 9000 - SHOP_PAP_COST;
    lvl[W_M134] = 0; r = shopPurchase(pap, W_M134, lvl, pts, own, rr, true);
    snprintf(buf, sizeof buf, "cap %d maxRefused %d +2 %d", (int)cap, (int)maxRef, lvl[W_M134]);
    rep("shop: pack-a-punch adds 2 levels (cap 5), refuses a max weapon without charging", cap && maxRef && lvl[W_M134] == 2, buf);
    pts = 9000; r = shopPurchase(pap, W_KATANA, lvl, pts, own, rr, true);
    rep("shop: pack-a-punch refuses the knife", !r.ok && pts == 9000, "katana");

    // ---- wire
    int a = 0, b2 = 0, c = 0, d = 0, e = 0; bool ok2 = false;
    bool w1 = shopDecodeBuy(shopEncodeBuy(5, 7).c_str(), a, b2) && a == 5 && b2 == 7;
    bool w2 = shopDecodeReply(shopEncodeReply(true, 3, 8, 4, 1234).c_str(), ok2, a, b2, c, d) && ok2 && a == 3 && b2 == 8 && c == 4 && d == 1234;
    bool w3 = shopDecodeBox(shopEncodeBox(2, 6, 3).c_str(), a, b2, c) && a == 2 && b2 == 6 && c == 3;
    bool w4 = !shopDecodeBuy("UP B 1 2", a, b2) && !shopDecodeReply("UP R 1", ok2, a, b2, c, d);
    rep("shop: wire lines round-trip and never collide with the upgrade lines", w1 && w2 && w3 && w4, "UP S B/R/X");

    // ---- placement on every zombie-capable map
    int savedMap = g.mapIndex; GameMode savedMode = (GameMode)g.gameMode; bool savedHost = g.hostilesEnabled;
    int mapsBad = 0, mapsTested = 0; std::string badList;
    for (int m = 0; m < mapDefCount(); m++) {
        if (!(mapDef(m).modes & MM_ZOMBIE)) continue;
        g.mapIndex = m; g.buildLevel(); shopPlace(g); mapsTested++;
        bool ok = (int)S.objs.size() == 6;
        int kinds[3] = {0, 0, 0};
        for (size_t i = 0; i < S.objs.size() && ok; i++) {
            const ShopObj& o = S.objs[i]; kinds[o.kind]++;
            if (g.circleBlocked(o.pos.x, o.pos.z, o.pos.y, 0.3f, 1.8f, 0.3f)) ok = false;
            std::vector<Vec3> path;
            if (!g.nav.findPath(g.playerSpawn, o.pos, path) || g.nav.lastPathPartial()) ok = false;
            for (size_t j = 0; j < i; j++) { float dx = o.pos.x - S.objs[j].pos.x, dz = o.pos.z - S.objs[j].pos.z; if (std::sqrt(dx * dx + dz * dz) < 8.0f) ok = false; }
            float wd = std::sqrt((o.wall.x - o.pos.x) * (o.wall.x - o.pos.x) + (o.wall.z - o.pos.z) * (o.wall.z - o.pos.z));
            if (wd > 1.5f) ok = false;
        }
        if (kinds[SH_WALL] != 4 || kinds[SH_BOX] != 1 || kinds[SH_PAP] != 1) ok = false;
        if (!ok) { mapsBad++; badList += std::to_string(m) + " (" + std::to_string((int)S.objs.size()) + ") "; }
    }
    snprintf(buf, sizeof buf, "%d maps, %d bad: %s", mapsTested, mapsBad, badList.c_str());
    rep("shop: every zombie map gets 4 wall buys + box + pap on reachable, spread-out wall spots", mapsTested > 0 && mapsBad == 0, buf);

    // ---- full local interaction (offline host path): box purchase deducts points and gives ammo for the rolled gun
    g.mapIndex = MAP_STREET; g.buildLevel(); g.gameMode = MODE_ZOMBIE; g.hostilesEnabled = true; g.state = ST_PLAY;
    shopPlace(g); S.owned.clear(); S.cooldown = 0;
    int boxId = -1, papId = -1; for (const ShopObj& o : S.objs) { if (o.kind == SH_BOX) boxId = o.id; if (o.kind == SH_PAP) papId = o.id; }
    bool glue = boxId >= 0 && papId >= 0;
    if (glue) {
        bool muteSaved = g.mute; g.mute = true; g.upgShopEnabled = true;
        g.player.pos = S.objs[boxId].pos; g.score = 3000; g.curWeapon = W_DEAGLE;
        for (int w = 0; w < WEAPON_COUNT; w++) g.weapons[w].mag = g.weapons[w].reserve = 0;
        tryBuy(g, boxId);
        int got = -1; for (int w = 0; w < WEAPON_COUNT; w++) if (g.weapons[w].reserve > 0) got = w;
        bool boxGlue = g.score == 3000 - SHOP_BOX_COST && got >= 0 && got != W_DEAGLE;
        g.player.pos = S.objs[papId].pos; S.cooldown = 0; g.score = 5000; g.curWeapon = W_M4; g_upgLocal = UpgLevels();
        tryBuy(g, papId);
        bool papGlue = g.score == 5000 - SHOP_PAP_COST && g_upgLocal.lvl[W_M4] == SHOP_PAP_LEVELS;
        g.player.pos = S.objs[papId].pos + Vec3(30, 0, 0); S.cooldown = 0; int before = g.score;
        tryBuy(g, papId);                                      // the pre-check ran with range = true, but hostBuy re-checks the position
        bool rangeGlue = g.score == before;
        snprintf(buf, sizeof buf, "box %d pap %d host range check %d", (int)boxGlue, (int)papGlue, (int)rangeGlue);
        rep("shop: local interaction buys the box and pack-a-punch through the host path and re-checks range", boxGlue && papGlue && rangeGlue, buf);
        g.mute = muteSaved; g_upgLocal = UpgLevels();
    } else rep("shop: local interaction", false, "no box or pap placed on street");
    g.gameMode = savedMode; g.hostilesEnabled = savedHost; g.mapIndex = savedMap; g.buildLevel();
    S.objs.clear(); S.placedMap = -1;
    logLine("[zombietest] shop checks: %d passed, %d failed", pass, fail);
    return fail;
}
