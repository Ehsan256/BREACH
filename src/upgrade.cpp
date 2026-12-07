// Weapon level upgrades (see upgrade.h): rules, wire lines, and the Game glue (menu, purchases, host/client sync, HUD).
#include "game.h"
#include "armory_game.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

static_assert(UPG_SLOTS >= WEAPON_COUNT, "UPG_SLOTS must cover every weapon");

UpgLevels g_upgLocal;

// ======================================================================================================
//  Pure rules
// ======================================================================================================
static const int   COST_BASE[UPG_MAX_LEVEL + 1] = {0, 500, 1000, 1750, 2750, 4000};
// price factor per weapon (M4, M134, M24, KATANA, SPAS, M320, MP7, AK, DEAGLE)
static const float COST_MUL[STANDARD_WEAPON_COUNT] = {1.0f, 1.6f, 1.3f, 0.6f, 1.1f, 1.4f, 0.9f, 1.0f, 1.0f};

int upgCost(int weapon, int toLevel) {
    if (weapon < 0 || weapon >= WEAPON_COUNT || toLevel < 1 || toLevel > UPG_MAX_LEVEL) return 0;
    float f = weapon < STANDARD_WEAPON_COUNT ? COST_MUL[weapon] : 1.0f;
    return (int)(std::floor(COST_BASE[toLevel] * f / 50.0f + 0.5f)) * 50;
}
int upgAmmoCost() { return 250; }
int upgArmorCost() { return 300; }

UpgEffect upgEffect(int level, int weaponKind) {
    UpgEffect e;
    int L = level < 0 ? 0 : (level > UPG_MAX_LEVEL ? UPG_MAX_LEVEL : level);
    e.damage = 1.0f + 0.16f * L + 0.008f * L * L;      // +16.8% at L1, +100% at L5; wave modes only
    if (weaponKind == 1) return e;                     // melee: damage only
    e.mag = 1.0f + 0.10f * L;
    e.reserve = 1.0f + 0.15f * L;
    e.spread = 1.0f - 0.06f * L;
    e.recoil = 1.0f - 0.08f * L;
    if (weaponKind == 0) {                             // firearms: handling too (the launcher keeps its fixed cadence)
        e.rpm = 1.0f + 0.03f * L;
        e.reloadTime = 1.0f - 0.06f * L;
    } else {
        e.reloadTime = 1.0f - 0.04f * L;
    }
    return e;
}

int upgMagSizeAt(int w, int level) {
    if (w < 0 || w >= WEAPON_COUNT) return 0;
    const WeaponDef& d = WEAPONS[w];
    if (d.magSize <= 0) return d.magSize;
    return d.magSize + (int)std::floor(d.magSize * (upgEffect(level, d.kind).mag - 1.0f) + 0.5f);
}
int upgMaxReserveAt(int w, int level) {
    if (w < 0 || w >= WEAPON_COUNT) return 0;
    const WeaponDef& d = WEAPONS[w];
    if (w == W_RPG) return std::max(0, rpg::config().maxAmmo - 1);   // rpg.cfg: total rockets = tube + reserve
    if (d.maxReserve <= 0) return d.maxReserve;
    return (int)std::floor(d.maxReserve * upgEffect(level, d.kind).reserve + 0.5f);
}

static int lvlOf(int w) { return (w >= 0 && w < UPG_SLOTS) ? g_upgLocal.lvl[w] : 0; }
float upgDamageMul(int w) { return (w >= 0 && w < WEAPON_COUNT) ? upgEffect(lvlOf(w), WEAPONS[w].kind).damage : 1.0f; }
int   upgMagSize(int w) { return upgMagSizeAt(w, lvlOf(w)); }
int   upgMaxReserve(int w) { return upgMaxReserveAt(w, lvlOf(w)); }
float upgRpmMul(int w) { return (w >= 0 && w < WEAPON_COUNT) ? upgEffect(lvlOf(w), WEAPONS[w].kind).rpm : 1.0f; }
float upgReloadMul(int w) { return (w >= 0 && w < WEAPON_COUNT) ? upgEffect(lvlOf(w), WEAPONS[w].kind).reloadTime : 1.0f; }
float upgSpreadMul(int w) { return (w >= 0 && w < WEAPON_COUNT) ? upgEffect(lvlOf(w), WEAPONS[w].kind).spread : 1.0f; }
float upgRecoilMul(int w) { return (w >= 0 && w < WEAPON_COUNT) ? upgEffect(lvlOf(w), WEAPONS[w].kind).recoil : 1.0f; }
bool  upgIsMax(int w) { return lvlOf(w) >= UPG_MAX_LEVEL; }
std::string upgWeaponName(int w) {
    if (w < 0 || w >= WEAPON_COUNT) return "";
    std::string n = WEAPONS[w].name;
    int L = lvlOf(w);
    if (L >= UPG_MAX_LEVEL) n += " MAX";
    else if (L > 0) n += " +" + std::to_string(L);
    return n;
}

UpgResult upgPurchase(UpgLevels& lv, int& points, int weapon, int kind, bool allowed, bool armorFull) {
    UpgResult r;
    if (!allowed) { r.why = "UPGRADES ARE ONLY AVAILABLE IN WAVE MODES"; return r; }
    if (kind == UK_LEVEL) {
        if (weapon < 0 || weapon >= WEAPON_COUNT) { r.why = "UNKNOWN WEAPON"; return r; }
        int cur = lv.lvl[weapon];
        if (cur >= UPG_MAX_LEVEL) { r.why = "ALREADY AT MAX LEVEL"; return r; }
        int c = upgCost(weapon, cur + 1);
        if (c <= 0) { r.why = "NOT FOR SALE"; return r; }
        r.cost = c;
        if (points < c) { r.why = "NOT ENOUGH POINTS"; return r; }
        points -= c; lv.lvl[weapon] = cur + 1; r.newLevel = cur + 1; r.ok = true; r.why = "";
        return r;
    }
    if (kind == UK_AMMO || kind == UK_ARMOR) {
        if (kind == UK_ARMOR && armorFull) { r.why = "ARMOR IS FULL"; return r; }
        int c = kind == UK_AMMO ? upgAmmoCost() : upgArmorCost();
        r.cost = c;
        if (points < c) { r.why = "NOT ENOUGH POINTS"; return r; }
        points -= c; r.ok = true; r.why = "";
        return r;
    }
    r.why = "BAD REQUEST";
    return r;
}

// ---- wire
std::string upgEncodeBuy(int weapon, int kind) { char b[48]; snprintf(b, sizeof(b), "UP B %d %d", weapon, kind); return b; }
bool upgDecodeBuy(const char* line, int& weapon, int& kind) {
    int w = 0, k = 0;
    if (!line || sscanf(line, "UP B %d %d", &w, &k) != 2) return false;
    if (k < 0 || k >= UK_COUNT || w < -1 || w >= WEAPON_COUNT) return false;
    weapon = w; kind = k; return true;
}
std::string upgEncodeLevels(int player, const UpgLevels& lv) {
    std::string s = "UP L " + std::to_string(player);
    for (int i = 0; i < UPG_SLOTS; i++) s += " " + std::to_string(lv.lvl[i]);
    return s;
}
bool upgDecodeLevels(const char* line, int& player, UpgLevels& lv) {
    if (!line || strncmp(line, "UP L ", 5) != 0) return false;
    const char* p = line + 5;
    char* e = nullptr;
    long pid = strtol(p, &e, 10);
    if (e == p || pid < 0) return false;
    UpgLevels t;
    for (int i = 0; i < UPG_SLOTS; i++) {
        p = e;
        long v = strtol(p, &e, 10);
        if (e == p || v < 0 || v > UPG_MAX_LEVEL) return false;     // malformed / out-of-range tables are dropped whole
        t.lvl[i] = (int)v;
    }
    player = (int)pid; lv = t; return true;
}
std::string upgEncodeReply(bool ok, int weapon, int kind, int points) { char b[64]; snprintf(b, sizeof(b), "UP R %d %d %d %d", ok ? 1 : 0, weapon, kind, points); return b; }
bool upgDecodeReply(const char* line, bool& ok, int& weapon, int& kind, int& points) {
    int o = 0, w = 0, k = 0, p = 0;
    if (!line || sscanf(line, "UP R %d %d %d %d", &o, &w, &k, &p) != 4) return false;
    ok = o != 0; weapon = w; kind = k; points = p; return true;
}

std::string upgHostRequest(std::map<int, UpgLevels>& table, int player, const char* line, int& points, bool allowed, bool& levelsChanged,
                           bool& grantAmmo, bool& grantArmor) {
    levelsChanged = grantAmmo = grantArmor = false;
    int w = 0, k = 0;
    if (player <= 0 || !upgDecodeBuy(line, w, k)) return std::string();
    UpgLevels& lv = table[player];
    int pts = points;
    UpgResult r = upgPurchase(lv, pts, w, k, allowed);
    if (r.ok) {
        points = pts;
        if (k == UK_LEVEL) levelsChanged = true;
        else if (k == UK_AMMO) grantAmmo = true;
        else grantArmor = true;
    }
    return upgEncodeReply(r.ok, w, k, points);
}

// ======================================================================================================
//  Game glue
// ======================================================================================================
void Game::upgReset() {
    g_upgLocal = UpgLevels();
    upg = UpgUi();                      // closes the menu, forgets every table; the host re-broadcasts (dirty is true by default)
}

bool Game::upgActive() const {
    if((pvpEvolutionOn() || worldWarOn()))return false;
    if (!upgShopEnabled) return false;
    if ((demo && !getenv("MW4_UPGMENU")) || !hostilesEnabled) return false;
    if (gameMode != MODE_SURVIVAL && gameMode != MODE_ZOMBIE) return false;
    if (net.active() && !net.coop()) return false;
    return true;
}

// New level table for the local player: tops the magazine / reserve up by what the level added, clamps when caps shrink (new run).
void Game::upgApplyLevels(const UpgLevels& nl) {
    if(gameMode==MODE_EXTRACTION) { g_upgLocal=UpgLevels(); return; }
    for (int w = 0; w < WEAPON_COUNT; w++) {
        if (nl.lvl[w] == g_upgLocal.lvl[w]) continue;
        int oldMag = weaponMagSizeAt(weapons[w], w, g_upgLocal.lvl[w]), newMag = weaponMagSizeAt(weapons[w], w, nl.lvl[w]);
        int oldRes = upgMaxReserveAt(w, g_upgLocal.lvl[w]), newRes = upgMaxReserveAt(w, nl.lvl[w]);
        WeaponState& ws = weapons[w];
        if (WEAPONS[w].magSize > 0) ws.mag = std::max(0, std::min(newMag, ws.mag + std::max(0, newMag - oldMag)));
        if (WEAPONS[w].maxReserve > 0) ws.reserve = std::max(0, std::min(newRes, ws.reserve + std::max(0, newRes - oldRes)));
    }
    g_upgLocal = nl;
}

void Game::upgGrant(int kind) {
    if(gameMode==MODE_EXTRACTION) { g_upgLocal=UpgLevels(); return; }
    if (kind == UK_AMMO) {
        for (int i = 0; i < WEAPON_COUNT; i++) {
            weapons[i].reserve = weaponMaxReserve(weapons[i], i);
            if (WEAPONS[i].magSize > 0 && !weapons[i].reloading) weapons[i].mag = weaponMagSize(weapons[i], i);
        }
    } else if (kind == UK_ARMOR) {
        player.armor = std::min(ARMOR_MAX, player.armor + UPG_ARMOR_GIVE);
    }
}

void Game::upgMessage(const std::string& m, bool ok) { upg.msg = m; upg.msgOk = ok; upg.msgT = 2.4f; }

// Buy from the menu / auto-upgrade. Solo and host spend at once; a client sends a reliable request and waits for the host's reply.
bool Game::upgBuy(int w, int kind) {
    if(kind==UK_LEVEL && !operatorCanUseWeapon(w,g_set.skin)) { upgMessage("THIS SIGNATURE BELONGS TO ANOTHER OPERATOR",false); return false; }
    if (!upgActive()) { upgMessage("UPGRADES ARE ONLY AVAILABLE IN WAVE MODES", false); return false; }
    const bool armorFull = player.armor >= ARMOR_MAX - 0.5f;
    if (net.active() && !net.isHost()) {
        if (upg.pendingT > 0.0f) return false;
        UpgLevels probe = g_upgLocal; int pts = score;
        UpgResult r = upgPurchase(probe, pts, w, kind, true, armorFull);         // local pre-check: no round trip for a purchase that cannot work
        if (!r.ok) { upgMessage(r.why, false); audio.play(SND_UI, 0.4f); return false; }
        net.requestUpg(upgEncodeBuy(w, kind));
        upg.pendingT = 2.0f;
        return true;
    }
    UpgLevels nl = g_upgLocal; int pts = score;
    UpgResult r = upgPurchase(nl, pts, w, kind, true, armorFull);
    if (!r.ok) { upgMessage(r.why, false); audio.play(SND_UI, 0.4f); return false; }
    score = pts;
    upg.boughtTotal++;
    if (kind == UK_LEVEL) {
        upgApplyLevels(nl);
        upgMessage(std::string(WEAPONS[w].name) + " -> LEVEL " + std::to_string(r.newLevel), true);
        audio.play(SND_POWERUP, 0.55f);
        upg.flash = 0.5f;
        upg.dirty = true;
    } else {
        upgGrant(kind);
        upgMessage(kind == UK_AMMO ? "AMMO REFILLED" : "ARMOR +50", true);
        audio.play(SND_PICKUP_ARMOR, 0.55f);
    }
    return true;
}

// Host: serve client requests, broadcast level tables (on change and whenever somebody joined). Client: apply the host's answers.
void Game::upgNetPump() {
    if((pvpEvolutionOn() || worldWarOn())){net.evUpg.clear();g_upgLocal=UpgLevels();return;}
    if(gameMode==MODE_EXTRACTION) { net.evUpg.clear(); g_upgLocal=UpgLevels(); return; }
    { extern void shopNetPump(Game&); shopNetPump(*this); }   // shop.cpp consumes the "UP S ..." lines first
    if (!net.active()) { net.evUpg.clear(); return; }
    if (net.isHost()) {
        upg.table[net.myId()] = g_upgLocal;
        for (auto& ev : net.evUpg) {
            int pts = score; bool ch = false, ga = false, gr = false;
            std::string reply = upgHostRequest(upg.table, ev.player, ev.line.c_str(), pts, upgActive(), ch, ga, gr);
            if (reply.empty()) continue;
            score = pts;
            net.sendUpg(ev.player, reply);
            if (ch) upg.dirty = true;
        }
        net.evUpg.clear();
        if (upg.dirty || net.peersJoinedCount() != upg.lastJoined) {
            for (auto& kv : upg.table) net.sendUpg(0, upgEncodeLevels(kv.first, kv.second));
            upg.dirty = false; upg.lastJoined = net.peersJoinedCount();
        }
        return;
    }
    for (auto& ev : net.evUpg) {
        int pid = 0; UpgLevels lv; bool ok = false; int w = 0, k = 0, pts = 0;
        if (upgDecodeLevels(ev.line.c_str(), pid, lv)) {
            if (pid == net.myId()) {
                UpgLevels old = g_upgLocal;
                upgApplyLevels(lv);
                for (int i = 0; i < WEAPON_COUNT; i++)
                    if (lv.lvl[i] > old.lvl[i]) { upgMessage(std::string(WEAPONS[i].name) + " -> LEVEL " + std::to_string(lv.lvl[i]), true); upg.flash = 0.5f; audio.play(SND_POWERUP, 0.55f); }
            } else upg.table[pid] = lv;
        } else if (upgDecodeReply(ev.line.c_str(), ok, w, k, pts)) {
            upg.pendingT = 0.0f;
            score = pts;
            if (ok && k != UK_LEVEL) { upgGrant(k); upgMessage(k == UK_AMMO ? "AMMO REFILLED" : "ARMOR +50", true); audio.play(SND_PICKUP_ARMOR, 0.55f); }
            else if (!ok) { upgMessage("THE HOST REFUSED THE PURCHASE", false); audio.play(SND_UI, 0.4f); }
        }
    }
    net.evUpg.clear();
}

void Game::upgUpdate(float dt) {
    if((pvpEvolutionOn() || worldWarOn())){g_upgLocal=UpgLevels();upg.open=false;return;}
    if(gameMode==MODE_EXTRACTION) { g_upgLocal=UpgLevels(); upg.open=false; return; }
    upg.msgT = std::max(0.0f, upg.msgT - dt);
    upg.pendingT = std::max(0.0f, upg.pendingT - dt);
    upg.flash = std::max(0.0f, upg.flash - dt);
    if (getenv("MW4_UPGMENU") && state == ST_PLAY) { upg.open = true; upg.sel = clampInt(atoi(getenv("MW4_UPGMENU")), 0, WEAPON_COUNT + 1); score = 3000; g_upgLocal.lvl[W_M4] = 2; g_upgLocal.lvl[W_KATANA] = UPG_MAX_LEVEL; }   // screenshot hook
    if (!upgActive() || state != ST_PLAY) { upg.open = false; upg.autoOpened = false; upg.prevClear = false; return; }

    // the break between waves opens the menu on its own; the next wave closes it again unless the player reopened it by hand
    if (waveClear && !upg.prevClear) { upg.open = true; upg.autoOpened = true; upg.sel = curWeapon; wheelQueue = 0; }
    if (!waveClear && upg.prevClear && upg.autoOpened) { upg.open = false; upg.autoOpened = false; }
    upg.prevClear = waveClear;

    if (pressed['U'] && !keys[VK_TAB]) { upg.open = !upg.open; upg.autoOpened = false; upg.sel = curWeapon; wheelQueue = 0; audio.play(SND_UI_HOVER, 0.35f); }

    if (g_set.autoUpgrade) {      // held weapon levels itself as soon as the points allow
        int w = curWeapon, L = g_upgLocal.lvl[w];
        if (L < UPG_MAX_LEVEL && score >= upgCost(w, L + 1)) upgBuy(w, UK_LEVEL);
    }
    if (!upg.open) return;

    const int ROWS = WEAPON_COUNT + 2;
    int step = 0;
    while (wheelQueue != 0) { step += wheelQueue > 0 ? -1 : 1; wheelQueue += wheelQueue > 0 ? -1 : 1; }
    if (pressed[VK_UP]) step--;
    if (pressed[VK_DOWN]) step++;
    if (step) {
        for(int n=0;n<std::abs(step);n++) do { upg.sel=(upg.sel+(step<0?-1:1)+ROWS)%ROWS; }
            while(upg.sel<WEAPON_COUNT && !operatorCanUseWeapon(upg.sel,g_set.skin));
        audio.play(SND_UI_HOVER,.30f);
    }
    if(actPressed(ACT_SIGNATURE)) { upg.sel=signatureWeapon(g_set.skin); pressed[g_set.key[ACT_SIGNATURE]]=false; }
    for (int i = 0; i < STANDARD_WEAPON_COUNT; i++) {              // number keys pick a weapon row and never switch the gun while the menu is open
        int vk = i < 9 ? '1' + i : '0';
        if (pressed[vk]) { upg.sel = i; pressed[vk] = false; audio.play(SND_UI_HOVER, 0.30f); }
    }
    if (pressed['O']) { g_set.autoUpgrade = !g_set.autoUpgrade; g_setDirty = true; upgMessage(g_set.autoUpgrade ? "AUTO-UPGRADE ON" : "AUTO-UPGRADE OFF", true); }
    if (pressed['E']) { upg.open = false; upg.autoOpened = false; return; }
    if (pressed[VK_RETURN] || mousePressed[0]) {
        mousePressed[0] = false;
        weapons[curWeapon].cooldown = std::max(weapons[curWeapon].cooldown, 0.15f);
        if (upg.sel < WEAPON_COUNT) upgBuy(upg.sel, UK_LEVEL);
        else upgBuy(-1, upg.sel == WEAPON_COUNT ? UK_AMMO : UK_ARMOR);
    }
}

// ---------------------------------------------------------------------------------------------------- drawing
static std::string fmtPct(float mul) {
    char b[24]; float p = (mul - 1.0f) * 100.0f;
    snprintf(b, sizeof(b), "%s%d%%", p >= -0.5f ? "+" : "", (int)std::floor(p + (p >= 0 ? 0.5f : -0.5f)));
    return b;
}

void Game::upgDraw() {
    if (!upgActive() || state != ST_PLAY) return;
    const float W = (float)width, H = (float)height;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    const Vec4 cWhite(0.95f, 0.95f, 0.92f, 1), cDim(0.62f, 0.67f, 0.65f, 1), cGold(1.0f, 0.82f, 0.32f, 1), cGreen(0.45f, 0.95f, 0.5f, 1), cRed(1.0f, 0.4f, 0.35f, 1);
    char b[96];
    if (!upg.open) {
        if (waveClear && bannerTimer <= 0.0f) {
            snprintf(b, sizeof(b), "[U] UPGRADES    POINTS %d    NEXT WAVE %.1fs", score, std::max(0.0f, waveClearTimer));
            hud.centered(fontSmall, W * 0.5f, H * 0.17f, 0.46f * us, Vec4(1.0f, 0.88f, 0.5f, 0.92f), b);
        }
        if (upg.msgT > 0.0f && !upg.msg.empty())
            hud.centered(fontSmall, W * 0.5f, H * 0.21f, 0.46f * us, upg.msgOk ? cGreen : cRed, upg.msg);
        return;
    }
    const float pw = std::min(W * 0.78f, 1040.0f * us), ph = std::min(H * 0.80f, 660.0f * us);
    const float px = (W - pw) * 0.5f, py = (H - ph) * 0.5f;
    hud.rect(0, 0, W, H, Vec4(0, 0, 0, 0.30f));
    hud.rect(px, py, pw, ph, Vec4(0.03f, 0.04f, 0.04f, 0.90f));
    hud.rect(px, py, pw, 3.0f, Vec4(0.95f, 0.62f, 0.24f, 0.9f));
    hud.text(fontBig, px + 18 * us, py + 10 * us, 0.56f * us, Vec4(0.96f, 0.94f, 0.88f, 1), "UPGRADES");
    snprintf(b, sizeof(b), "POINTS  %d", score);
    hud.text(fontSmall, px + 20 * us, py + 60 * us, 0.54f * us, cGold, b);
    if (waveClear) snprintf(b, sizeof(b), "NEXT WAVE IN  %.1fs", std::max(0.0f, waveClearTimer));
    else snprintf(b, sizeof(b), "WAVE %d IN PROGRESS", wave);
    hud.text(fontSmall, px + pw - 18 * us - fontSmall.measure(b, 0.58f * us), py + 20 * us, 0.58f * us, waveClear ? Vec4(1.0f, 0.88f, 0.5f, 1) : cDim, b);
    snprintf(b, sizeof(b), "[O] AUTO-UPGRADE: %s", g_set.autoUpgrade ? "ON" : "OFF");
    hud.text(fontSmall, px + pw - 18 * us - fontSmall.measure(b, 0.46f * us), py + 54 * us, 0.46f * us, g_set.autoUpgrade ? cGreen : cDim, b);

    const int ROWS = STANDARD_WEAPON_COUNT + 3;
    const float top = py + 96 * us, listW = pw * 0.46f, rh = (ph - 96 * us - 50 * us) / (float)ROWS;
    for (int row=0;row<ROWS;row++) {
        int i=row<=STANDARD_WEAPON_COUNT ? operatorWeaponRow(row,g_set.skin) : WEAPON_COUNT+row-STANDARD_WEAPON_COUNT-1;
        float y=top+row*rh;
        bool sel = i == upg.sel;
        if (sel) hud.rect(px + 8 * us, y, listW, rh - 2, Vec4(0.95f, 0.62f, 0.24f, 0.22f));
        std::string name; int cost = 0; bool isMax = false; int L = 0; bool afford;
        if (i < WEAPON_COUNT) {
            name = WEAPONS[i].name; L = g_upgLocal.lvl[i]; isMax = L >= UPG_MAX_LEVEL; cost = isMax ? 0 : upgCost(i, L + 1);
            if(isSignatureWeapon(i)) snprintf(b,sizeof(b),"%s",keyName(g_set.key[ACT_SIGNATURE]).c_str()); else snprintf(b, sizeof(b), "%d", (i + 1) % 10);
            hud.text(fontSmall, px + 14 * us, y + 2 * us, 0.40f * us, cDim, b);
        } else if (i == WEAPON_COUNT) { name = "AMMO REFILL (ALL GUNS)"; cost = upgAmmoCost(); }
        else { name = "ARMOR +50"; cost = upgArmorCost(); }
        afford = score >= cost;
        hud.text(fontSmall, px + 36 * us, y + 2 * us, 0.44f * us, sel ? cWhite : Vec4(0.78f, 0.82f, 0.80f, 1), name);
        if (i < WEAPON_COUNT) {
            float bx = px + 36 * us + listW * 0.50f;
            for (int k = 0; k < UPG_MAX_LEVEL; k++) hud.rect(bx + k * 11 * us, y + 5 * us, 9 * us, 9 * us, k < L ? (isMax ? cGold : Vec4(0.95f, 0.64f, 0.26f, 1)) : Vec4(0.16f, 0.18f, 0.18f, 1));
        }
        if (i < WEAPON_COUNT && isMax) snprintf(b, sizeof(b), "MAX");
        else snprintf(b, sizeof(b), "%d", cost);
        hud.text(fontSmall, px + 8 * us + listW - 10 * us - fontSmall.measure(b, 0.44f * us), y + 2 * us, 0.44f * us,
                 isMax ? cGold : (afford ? cGreen : Vec4(0.55f, 0.35f, 0.33f, 1)), b);
    }

    // detail panel
    const float dx = px + listW + 30 * us, dw = pw - listW - 48 * us;
    float y = top;
    if (upg.sel < WEAPON_COUNT) {
        const int w = upg.sel; const WeaponDef& d = WEAPONS[w]; const int L = g_upgLocal.lvl[w], N = std::min(UPG_MAX_LEVEL, L + 1);
        hud.text(fontBig, dx, y, 0.50f * us, cWhite, d.name); y += 44 * us;
        snprintf(b, sizeof(b), "LEVEL %d / %d%s", L, UPG_MAX_LEVEL, L >= UPG_MAX_LEVEL ? "   MAX - GOLDEN FINISH" : "");
        hud.text(fontSmall, dx, y, 0.48f * us, L >= UPG_MAX_LEVEL ? cGold : cWhite, b); y += 30 * us;
        UpgEffect c = upgEffect(L, d.kind), n = upgEffect(N, d.kind), mx = upgEffect(UPG_MAX_LEVEL, d.kind);
        auto line = [&](const char* label, const std::string& cur, const std::string& nxt) {
            hud.text(fontSmall, dx, y, 0.42f * us, cDim, label);
            std::string t = L >= UPG_MAX_LEVEL ? cur : cur + "   >   " + nxt;
            hud.text(fontSmall, dx + dw * 0.36f, y, 0.42f * us, L >= UPG_MAX_LEVEL ? cGold : cWhite, t);
            y += 24 * us;
        };
        line("DAMAGE", fmtPct(c.damage), fmtPct(n.damage));
        if (d.magSize > 1) line("MAGAZINE", std::to_string(weaponMagSizeAt(weapons[w], w, L)), std::to_string(weaponMagSizeAt(weapons[w], w, N)));
        if (d.maxReserve > 0 && mx.reserve != 1.0f) line("RESERVE", std::to_string(upgMaxReserveAt(w, L)), std::to_string(upgMaxReserveAt(w, N)));
        if (mx.rpm != 1.0f) { snprintf(b, sizeof(b), "%d RPM", (int)(d.rpm * c.rpm + 0.5f)); char b2[32]; snprintf(b2, sizeof(b2), "%d RPM", (int)(d.rpm * n.rpm + 0.5f)); line("FIRE RATE", b, b2); }
        if (mx.reloadTime != 1.0f) { snprintf(b, sizeof(b), "%.2fs", d.reloadTime * c.reloadTime); char b2[32]; snprintf(b2, sizeof(b2), "%.2fs", d.reloadTime * n.reloadTime); line("RELOAD", b, b2); }
        if (mx.spread != 1.0f) line("SPREAD", fmtPct(c.spread), fmtPct(n.spread));
        if (mx.recoil != 1.0f) line("RECOIL", fmtPct(c.recoil), fmtPct(n.recoil));
        y += 10 * us;
        if (L >= UPG_MAX_LEVEL) hud.text(fontSmall, dx, y, 0.50f * us, cGold, "FULLY UPGRADED");
        else {
            int cost = upgCost(w, L + 1);
            snprintf(b, sizeof(b), "NEXT LEVEL COST  %d", cost);
            hud.text(fontSmall, dx, y, 0.50f * us, score >= cost ? cGreen : cRed, b); y += 26 * us;
            hud.text(fontSmall, dx, y, 0.42f * us, cDim, score >= cost ? "ENTER OR CLICK TO BUY" : "NOT ENOUGH POINTS");
        }
    } else {
        bool ammo = upg.sel == WEAPON_COUNT; int cost = ammo ? upgAmmoCost() : upgArmorCost();
        hud.text(fontBig, dx, y, 0.50f * us, cWhite, ammo ? "AMMO REFILL" : "ARMOR VEST"); y += 40 * us;
        hud.text(fontSmall, dx, y, 0.44f * us, cDim, ammo ? "FILLS EVERY MAGAZINE AND RESERVE TO ITS CURRENT CAP" : "ADDS 50 VEST POINTS (UP TO THE MAXIMUM)"); y += 30 * us;
        snprintf(b, sizeof(b), "COST  %d", cost);
        hud.text(fontSmall, dx, y, 0.50f * us, score >= cost ? cGreen : cRed, b);
    }
    // footer
    hud.text(fontSmall, px + 18 * us, py + ph - 34 * us, 0.40f * us, cDim,
             "UP / DOWN / WHEEL / 1-0 SELECT    ENTER OR CLICK BUY    O AUTO-UPGRADE    U / E / ESC CLOSE");
    if (upg.msgT > 0.0f && !upg.msg.empty())
        hud.text(fontSmall, px + 18 * us, py + ph - 58 * us, 0.48f * us, upg.msgOk ? cGreen : cRed, upg.msg);
    if (upg.pendingT > 0.0f) hud.text(fontSmall, px + pw - 18 * us - fontSmall.measure("WAITING FOR HOST...", 0.42f * us), py + ph - 34 * us, 0.42f * us, cDim, "WAITING FOR HOST...");
}
