// Main menu PROFILE page: status (level, stats, challenges), CLASSES editor, COSMETICS (camo / operator / charm / emblem / title with
// preview) and UNLOCKS. Q / E (or click) switch tab, UP / DOWN select a row, LEFT / RIGHT change it, ENTER applies, ESC goes back.
#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

using namespace prog;

GLuint camoTextureId(int c);        // camo_gen.cpp

namespace {
const Vec4 DIM(0.62f, 0.68f, 0.66f, 0.9f);
const Vec4 AMB(0.95f, 0.62f, 0.24f, 1.0f);
const Vec4 WHT(0.96f, 0.94f, 0.88f, 1.0f);
const Vec4 GRN(0.42f, 0.86f, 0.46f, 1.0f);
const Vec4 RED(0.90f, 0.38f, 0.30f, 1.0f);
const char* TAB_TITLES[4] = {"STATUS", "CLASSES", "COSMETICS", "UNLOCKS"};
const char* OPTIC_NAMES[OPT_COUNT] = {"IRON SIGHTS", "RED DOT", "ACOG 3X", "SCOPE"};

struct Row { std::string label, value, note; bool enabled = true; };

Texture& opTex() {
    static Texture tex; static bool tried = false;
    if (!tried) {
        tried = true;
        const char* paths[] = {"assets/operators/operators.png", "../assets/operators/operators.png"};
        for (auto p : paths) if (!tex.id) tex = loadTextureFile(p, false, true);
    }
    return tex;
}
int nextGun(int cur, int dir, int avoid) {
    for (int k = 1; k <= MODERN_WEAPON_COUNT; k++) {
        int w = ((cur + dir * k) % MODERN_WEAPON_COUNT + MODERN_WEAPON_COUNT) % MODERN_WEAPON_COUNT;
        if (operatorCanUseWeapon(w, g_set.skin) && WEAPONS[w].kind != 1 && w != avoid) return w;
    }
    return cur;
}
std::string needText(long need, long have, const char* what) {
    char b[96]; snprintf(b, sizeof b, "LOCKED  %ld %s (HAVE %ld)", need, what, have);
    return b;
}
}

struct ProgUi {
// ---------------------------------------------------------------------------------------------------- rows
    static void buildRows(Game& g, std::vector<Row>& rows) {
    Profile& p = g_prof;
    Runtime& R = g.prt;
    rows.clear();
    if (R.uiTab == 1) {
        Class& c = p.cls[R.uiSlot];
        auto add = [&](const std::string& l, const std::string& v, const std::string& n = "", bool en = true) { Row r; r.label = l; r.value = v; r.note = n; r.enabled = en; rows.push_back(r); };
        add("CLASS SLOT", std::to_string(R.uiSlot + 1) + " / " + std::to_string(CLASS_SLOTS) + (p.activeClass == R.uiSlot ? "   ACTIVE" : ""));
        add("NAME", c.name + (R.editName && ((int)(g.gameTime * 2.0f) % 2) ? "_" : ""), "ENTER TO TYPE A NEW NAME");
        const int gun[2] = {c.primary, c.secondary};
        for (int k = 0; k < 2; k++) {
            int w = gun[k];
            const char* nm = k == 0 ? "PRIMARY" : "SECONDARY";
            add(nm, WEAPONS[w].name, k == 1 && g.gameMode == MODE_ZOMBIE ? "" : "");
            int o = c.optic[k];
            std::string ov = o < 0 ? std::string("STOCK") : std::string(OPTIC_NAMES[std::min(o, OPT_COUNT - 1)]);
            add(std::string("  ") + nm + " OPTIC", weaponOpticMask(w) ? ov : "NOT AVAILABLE", "", weaponOpticMask(w) != 0);
            add(std::string("  ") + nm + " SUPPRESSOR", weaponCanSuppress(w) ? (c.supp[k] ? "ON" : "OFF") : "NOT AVAILABLE", "", weaponCanSuppress(w));
            add(std::string("  ") + nm + " FOREGRIP", weaponCanGrip(w) ? (c.grip[k] ? "ON" : "OFF") : "NOT AVAILABLE", "", weaponCanGrip(w));
        }
        add("MELEE", c.melee == 1 ? "KATANA" : "COMBAT KNIFE");
        add("GRENADE", grenadeName(c.grenade));
        add("PERK", c.perk > 0 && progPerk(c.perk) ? progPerk(c.perk)->name : (progPerkCount() ? "NONE" : "NONE  (NO PERKS INSTALLED YET)"), "", progPerkCount() > 0);
        add(p.activeClass == R.uiSlot ? "DEPLOY WITH THIS CLASS" : "USE THIS CLASS", p.activeClass == R.uiSlot ? "ACTIVE" : "ENTER");
        add("NO CLASS", p.activeClass < 0 ? "ACTIVE (ARSENAL CHOICE)" : "ENTER");
    } else if (R.uiTab == 2) {
        auto add = [&](const std::string& l, const std::string& v) { Row r; r.label = l; r.value = v; rows.push_back(r); };
        int w = clampInt(R.uiWeapon, 0, MODERN_WEAPON_COUNT - 1);
        int cm = R.browse[0], op = R.browse[1], ch = R.browse[2], em = R.browse[3], ti = R.browse[4];
        add("WEAPON", WEAPONS[w].name);
        add("CAMO", std::string(camoName(cm)) + (p.camo[w] == cm ? "   EQUIPPED" : (camoUnlocked(p, w, cm) ? "" : "   LOCKED")));
        add("OPERATOR", std::string(skinName(op)) + (g_set.skin == op ? "   EQUIPPED" : ""));
        add("CHARM", ch < 0 ? "NONE" + std::string(p.charm < 0 ? "   EQUIPPED" : "") : std::string(charmName(ch)) + (p.charm == ch ? "   EQUIPPED" : (charmUnlocked(p, ch) ? "" : "   LOCKED")));
        add("EMBLEM", std::string(emblemName(em)) + (p.emblem == em ? "   EQUIPPED" : (emblemUnlocked(p, em) ? "" : "   LOCKED")));
        add("TITLE", std::string(titleName(ti)) + (p.title == ti ? "   EQUIPPED" : (titleUnlocked(p, ti) ? "" : "   LOCKED")));
    }
}

    static void notice(Game& g, const std::string& s) { g.prt.uiNotice = s; g.prt.uiNoticeT = 3.0f; }

    static void adjustRow(Game& g, int row, int dir, bool enter) {
    Profile& p = g_prof;
    Runtime& R = g.prt;
    auto snd = [&](float v) { if (!g.mute) g.audio.play(SND_UI_HOVER, v); };
    if (R.uiTab == 1) {
        Class& c = p.cls[R.uiSlot];
        bool changed = false;
        if (row == 0) { R.uiSlot = ((R.uiSlot + dir) % CLASS_SLOTS + CLASS_SLOTS) % CLASS_SLOTS; R.editName = false; snd(0.5f); return; }
        if (row == 1) { if (enter) R.editName = !R.editName; return; }
        if (row == 2 || row == 6) {
            int k = row == 2 ? 0 : 1;
            int& w = k == 0 ? c.primary : c.secondary;
            int other = k == 0 ? c.secondary : c.primary;
            w = nextGun(w, dir, other);
            c.optic[k] = -1; c.supp[k] = false; c.grip[k] = false;
            changed = true;
        } else if (row == 3 || row == 7) {
            int k = row == 3 ? 0 : 1, w = k == 0 ? c.primary : c.secondary;
            int mask = weaponOpticMask(w);
            if (!mask) return;
            int cur = c.optic[k];
            for (int step = 0; step < OPT_COUNT + 1; step++) {
                cur += dir;
                if (cur >= OPT_COUNT) cur = -1;
                if (cur < -1) cur = OPT_COUNT - 1;
                if (cur == -1) break;
                if (!(mask & (1 << cur))) continue;
                if (attUnlocked(p, w, ATT_OPTIC, cur)) break;
                notice(g, std::string(OPTIC_NAMES[cur]) + " " + needText(attXpNeeded(ATT_OPTIC, cur), p.wxp[w], "WEAPON XP"));
            }
            c.optic[k] = cur;
            changed = true;
        } else if (row == 4 || row == 8) {
            int k = row == 4 ? 0 : 1, w = k == 0 ? c.primary : c.secondary;
            if (!weaponCanSuppress(w)) return;
            if (!c.supp[k] && !attUnlocked(p, w, ATT_SUPP, 0)) { notice(g, "SUPPRESSOR " + needText(attXpNeeded(ATT_SUPP, 0), p.wxp[w], "WEAPON XP")); return; }
            c.supp[k] = !c.supp[k]; changed = true;
        } else if (row == 5 || row == 9) {
            int k = row == 5 ? 0 : 1, w = k == 0 ? c.primary : c.secondary;
            if (!weaponCanGrip(w)) return;
            if (!c.grip[k] && !attUnlocked(p, w, ATT_GRIP, 0)) { notice(g, "FOREGRIP " + needText(attXpNeeded(ATT_GRIP, 0), p.wxp[w], "WEAPON XP")); return; }
            c.grip[k] = !c.grip[k]; changed = true;
        } else if (row == 10) { c.melee = 1 - c.melee; changed = true; }
        else if (row == 11) { c.grenade = ((c.grenade + dir) % GT_DRONE + GT_DRONE) % GT_DRONE; changed = true; }
        else if (row == 12) {
            int n = progPerkCount();
            if (!n) return;
            int v = c.perk;
            for (int step = 0; step <= n; step++) {
                v = ((v + dir) % (n + 1) + (n + 1)) % (n + 1);
                const PerkInfo* pk = progPerk(v);
                if (v == 0 || (pk && p.level() >= pk->minLevel)) break;
                char b[64]; snprintf(b, sizeof b, "%s UNLOCKS AT LEVEL %d", pk->name, pk->minLevel);
                notice(g, b);
            }
            c.perk = v; changed = true;
        } else if (row == 13) { if (enter) { c.used = true; p.activeClass = R.uiSlot; classValidate(c, p); g_profDirty = true; notice(g, "CLASS " + c.name + " IS ACTIVE - YOU DEPLOY WITH IT"); } return; }
        else if (row == 14) { if (enter) { p.activeClass = -1; g_profDirty = true; notice(g, "NO CLASS - DEPLOYING WITH THE ARSENAL CHOICE"); } return; }
        if (changed) {
            c.used = true;
            classValidate(c, p);
            g_profDirty = true;
            snd(0.5f);
        }
        return;
    }
    if (R.uiTab == 2) {
        int w = clampInt(R.uiWeapon, 0, MODERN_WEAPON_COUNT - 1);
        auto wrap = [&](int& v, int lo, int n) { v = ((v - lo + dir) % n + n) % n + lo; };
        switch (row) {
            case 0: R.uiWeapon = ((R.uiWeapon + dir) % MODERN_WEAPON_COUNT + MODERN_WEAPON_COUNT) % MODERN_WEAPON_COUNT; R.browse[0] = p.camo[R.uiWeapon]; snd(0.5f); break;
            case 1: if (enter) { if (camoUnlocked(p, w, R.browse[0])) { p.camo[w] = R.browse[0]; g_profDirty = true; notice(g, std::string(camoName(R.browse[0])) + " CAMO EQUIPPED ON " + WEAPONS[w].name); } else {
                        int c = R.browse[0]; notice(g, c >= 10 ? "LOCKED  REACH LEVEL " + std::to_string(camoLevelNeeded(c)) : needText(camoXpNeeded(c), p.wxp[w], "WEAPON XP")); } }
                    else { wrap(R.browse[0], 0, CAMO_COUNT); snd(0.5f); } break;
            case 2: if (enter) { g_set.skin = R.browse[1]; g_setDirty = true; settingsSave(); notice(g, std::string("OPERATOR: ") + skinName(g_set.skin)); } else { wrap(R.browse[1], 0, SKIN_COUNT); snd(0.5f); } break;
            case 3: if (enter) { if (R.browse[2] < 0 || charmUnlocked(p, R.browse[2])) { p.charm = R.browse[2]; g_profDirty = true; notice(g, "CHARM EQUIPPED"); } else notice(g, "LOCKED  REACH LEVEL " + std::to_string(charmLevel(R.browse[2]))); }
                    else { wrap(R.browse[2], -1, CHARM_COUNT + 1); snd(0.5f); } break;
            case 4: if (enter) { if (emblemUnlocked(p, R.browse[3])) { p.emblem = R.browse[3]; g_profDirty = true; notice(g, "EMBLEM EQUIPPED"); } else notice(g, "LOCKED  REACH LEVEL " + std::to_string(emblemLevel(R.browse[3]))); }
                    else { wrap(R.browse[3], 0, EMBLEM_COUNT); snd(0.5f); } break;
            case 5: if (enter) { if (titleUnlocked(p, R.browse[4])) { p.title = R.browse[4]; g_profDirty = true; notice(g, "TITLE EQUIPPED"); } else notice(g, "LOCKED  REACH LEVEL " + std::to_string(titleLevel(R.browse[4]))); }
                    else { wrap(R.browse[4], 0, TITLE_COUNT); snd(0.5f); } break;
        }
        return;
    }
    if (R.uiTab == 3) { R.uiWeapon = ((R.uiWeapon + dir) % MODERN_WEAPON_COUNT + MODERN_WEAPON_COUNT) % MODERN_WEAPON_COUNT; snd(0.5f); }
}


    static void drawEmblem(Game& g, int id, float cx, float cy, float s, const Vec4& c) {
    HUD& h = g.hud;
    switch (id % EMBLEM_COUNT) {
        case 0: h.line(cx - s, cy + s * 0.2f, cx, cy - s * 0.6f, 4, c); h.line(cx, cy - s * 0.6f, cx + s, cy + s * 0.2f, 4, c); h.line(cx - s, cy + s * 0.8f, cx, cy, 4, c); h.line(cx, cy, cx + s, cy + s * 0.8f, 4, c); break;
        case 1: h.rect(cx - s * 0.7f, cy - s * 0.8f, s * 1.4f, s * 1.1f, c); h.line(cx - s * 0.7f, cy + s * 0.3f, cx, cy + s, 5, c); h.line(cx + s * 0.7f, cy + s * 0.3f, cx, cy + s, 5, c); break;
        case 2: for (int i = 0; i < 3; i++) { h.line(cx, cy, cx - s * (1.0f - i * 0.2f), cy - s * 0.7f + i * s * 0.35f, 4, c); h.line(cx, cy, cx + s * (1.0f - i * 0.2f), cy - s * 0.7f + i * s * 0.35f, 4, c); } break;
        case 3: h.line(cx - s, cy, cx + s, cy, 3, c); h.line(cx, cy - s, cx, cy + s, 3, c); h.rect(cx - 4, cy - 4, 8, 8, c); break;
        case 4: h.line(cx - s, cy + s, cx - s * 0.6f, cy - s, 5, c); h.line(cx - s * 0.6f, cy - s, cx, cy - s * 0.2f, 5, c); h.line(cx, cy - s * 0.2f, cx + s * 0.6f, cy - s, 5, c); h.line(cx + s * 0.6f, cy - s, cx + s, cy + s, 5, c); break;
        case 5: h.line(cx, cy - s, cx + s, cy, 5, c); h.line(cx + s, cy, cx, cy + s, 5, c); h.line(cx, cy + s, cx - s, cy, 5, c); h.line(cx - s, cy, cx, cy - s, 5, c); break;
        case 6: h.line(cx + s * 0.3f, cy - s, cx - s * 0.4f, cy + s * 0.1f, 6, c); h.line(cx - s * 0.4f, cy + s * 0.1f, cx + s * 0.4f, cy - s * 0.1f, 6, c); h.line(cx + s * 0.4f, cy - s * 0.1f, cx - s * 0.3f, cy + s, 6, c); break;
        default: for (int i = 0; i < 8; i++) { float a = i * 0.7853982f; h.line(cx + std::cos(a) * s * 0.4f, cy + std::sin(a) * s * 0.4f, cx + std::cos(a) * s, cy + std::sin(a) * s, 3, c); } break;
    }
}
    static void drawCharm(Game& g, int id, float cx, float cy, float s, const Vec4& c) {
    HUD& h = g.hud;
    if (id < 0) return;
    h.line(cx, cy - s * 1.6f, cx, cy - s * 0.9f, 2, Vec4(0.7f, 0.7f, 0.72f, c.w));
    switch (id % CHARM_COUNT) {
        case 0: h.rect(cx - s * 0.5f, cy - s * 0.9f, s, s * 1.5f, c); break;
        case 1: h.rect(cx - s * 0.25f, cy - s * 0.9f, s * 0.5f, s * 1.6f, c); break;
        case 2: h.rect(cx - s * 0.55f, cy - s * 0.9f, s * 1.1f, s * 0.9f, c); h.rect(cx - s * 0.3f, cy, s * 0.6f, s * 0.5f, c); break;
        case 3: for (int i = 0; i < 4; i++) { float a = i * 1.5707963f + 0.78f; h.rect(cx + std::cos(a) * s * 0.4f - s * 0.28f, cy - s * 0.2f + std::sin(a) * s * 0.4f - s * 0.28f, s * 0.56f, s * 0.56f, c); } break;
        case 4: for (int i = 0; i < 5; i++) { float a = -1.5707963f + i * 1.2566371f; float b = a + 2.5132741f; h.line(cx + std::cos(a) * s, cy + std::sin(a) * s, cx + std::cos(b) * s, cy + std::sin(b) * s, 3, c); } break;
        case 5: h.line(cx, cy + s * 0.8f, cx - s * 0.5f, cy, 5, c); h.line(cx - s * 0.5f, cy, cx, cy - s, 5, c); h.line(cx, cy - s, cx + s * 0.5f, cy, 5, c); h.line(cx + s * 0.5f, cy, cx, cy + s * 0.8f, 5, c); break;
        case 6: h.line(cx - s, cy + s * 0.6f, cx - s, cy - s * 0.4f, 4, c); h.line(cx - s, cy - s * 0.4f, cx - s * 0.4f, cy + s * 0.1f, 4, c); h.line(cx - s * 0.4f, cy + s * 0.1f, cx, cy - s * 0.6f, 4, c); h.line(cx, cy - s * 0.6f, cx + s * 0.4f, cy + s * 0.1f, 4, c); h.line(cx + s * 0.4f, cy + s * 0.1f, cx + s, cy - s * 0.4f, 4, c); h.line(cx + s, cy - s * 0.4f, cx + s, cy + s * 0.6f, 4, c); break;
        default: h.rect(cx - s * 0.6f, cy - s * 0.9f, s * 1.2f, s * 0.7f, c); h.line(cx, cy - s * 0.2f, cx, cy + s, 4, c); h.line(cx - s * 0.7f, cy + s * 0.3f, cx + s * 0.7f, cy + s * 0.3f, 4, c); break;
    }
}

};

// ---------------------------------------------------------------------------------------------------- frame
void Game::progProfileFrame(float dt) {
    POINT pt;
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    mu.pageT += dt;
    if (prt.uiNoticeT > 0) prt.uiNoticeT -= dt;
    const float W = (float)width, H = (float)height;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };
    std::vector<Row> rows;
    ProgUi::buildRows(*this, rows);
    int n = (int)rows.size();
    prt.uiRow = n ? clampInt(prt.uiRow, 0, n - 1) : 0;
    const float px = W * 0.07f, py = H * 0.25f, rowH = 34.0f * us, listW = std::min(W * 0.46f, 640.0f * us);

    if (prt.editName) {                                   // typing a class name
        Class& c = g_prof.cls[prt.uiSlot];
        for (int k = 'A'; k <= 'Z'; k++) if (pressed[k] && (int)c.name.size() < NAME_MAX) { if (c.name == "CLASS" || (c.name.rfind("CLASS ", 0) == 0 && c.name.size() == 7 && !c.used)) c.name.clear(); c.name += (char)k; g_profDirty = true; }
        for (int k = '0'; k <= '9'; k++) if (pressed[k] && (int)c.name.size() < NAME_MAX) { c.name += (char)k; g_profDirty = true; }
        if (pressed[VK_SPACE] && (int)c.name.size() < NAME_MAX) { c.name += ' '; g_profDirty = true; }
        if (pressed[VK_BACK] && !c.name.empty()) { c.name.pop_back(); g_profDirty = true; }
        if (pressed[VK_RETURN] || pressed[VK_ESCAPE]) { prt.editName = false; c.name = classSanitizeName(c.name); c.used = true; g_profDirty = true; }
        return;
    }
    if (pressed['Q'] || pressed['E']) {
        prt.uiTab = ((prt.uiTab + (pressed['E'] ? 1 : 3)) % 4);
        prt.uiRow = 0; snd(SND_UI_HOVER, 0.5f);
        if (prt.uiTab == 2) { prt.browse[0] = g_prof.camo[clampInt(prt.uiWeapon, 0, MODERN_WEAPON_COUNT - 1)]; prt.browse[1] = g_set.skin; prt.browse[2] = g_prof.charm; prt.browse[3] = g_prof.emblem; prt.browse[4] = g_prof.title; }
        return;
    }
    int d = 0;
    if (pressed[VK_DOWN] || pressed['S']) d = 1;
    if (pressed[VK_UP] || pressed['W']) d = -1;
    if (d && n) { prt.uiRow = ((prt.uiRow + d) % n + n) % n; snd(SND_UI_HOVER, 0.5f); }
    if (pressed[VK_LEFT] || pressed['A']) ProgUi::adjustRow(*this, prt.uiRow, -1, false);
    if (pressed[VK_RIGHT] || pressed['D']) ProgUi::adjustRow(*this, prt.uiRow, +1, false);
    if (pressed[VK_RETURN] || pressed[VK_SPACE]) ProgUi::adjustRow(*this, prt.uiRow, +1, true);
    if (clicked) {
        for (int t = 0; t < 4; t++) {
            float tx = px + t * 150.0f * us;
            if (mu.mx >= tx && mu.mx < tx + 140.0f * us && mu.my >= H * 0.17f && mu.my < H * 0.17f + 30.0f * us) {
                prt.uiTab = t; prt.uiRow = 0; snd(SND_UI_CLICK, 0.5f);
                if (t == 2) { prt.browse[0] = g_prof.camo[clampInt(prt.uiWeapon, 0, MODERN_WEAPON_COUNT - 1)]; prt.browse[1] = g_set.skin; prt.browse[2] = g_prof.charm; prt.browse[3] = g_prof.emblem; prt.browse[4] = g_prof.title; }
                return;
            }
        }
        for (int i = 0; i < n; i++) {
            float ry = py + i * rowH;
            if (mu.mx >= px && mu.mx < px + listW && mu.my >= ry && mu.my < ry + rowH) {
                prt.uiRow = i;
                bool right = mu.mx > px + listW * 0.55f;
                ProgUi::adjustRow(*this, i, right ? +1 : -1, mu.mx > px + listW * 0.80f);   // far right = apply, middle = next, left = previous
                snd(SND_UI_CLICK, 0.5f);
            }
        }
    }
    if (pressed[VK_ESCAPE] || pressed[VK_BACK]) {
        if (g_profDirty) profileSave();
        menuGo(0);   // PG_MAIN
        mu.row = 1;
        snd(SND_UI_CLICK, 0.5f);
    }
}

// ---------------------------------------------------------------------------------------------------- drawing
void Game::progProfileDraw() {
    const float W = (float)width, H = (float)height, cx = W * 0.5f;
    const float us = clampf(H / 900.0f, 0.7f, 1.5f);
    float fade = clampf(mu.pageT / 0.22f, 0.0f, 1.0f);
    fade = fade * fade * (3.0f - 2.0f * fade);
    Profile& p = g_prof;
    Runtime& R = prt;
    auto F = [&](Vec4 c) { c.w *= fade; return c; };
    hud.rect(0, 0, W, H, Vec4(0.015f, 0.02f, 0.02f, 0.62f));
    hud.rect(0, 0, W, 96, Vec4(0.01f, 0.01f, 0.01f, 0.40f));
    hud.centered(fontBig, cx, H * 0.045f, 0.95f, F(WHT), "PROFILE");
    hud.rect(cx - 60, std::max(H * 0.125f, H * 0.045f + 80.0f), 120, 2, Vec4(0.95f, 0.62f, 0.24f, 0.8f * fade));
    const float px = W * 0.07f, py = H * 0.25f, rowH = 34.0f * us, listW = std::min(W * 0.46f, 640.0f * us);
    // tabs
    for (int t = 0; t < 4; t++) {
        float tx = px + t * 150.0f * us, ty = H * 0.17f;
        bool on = t == R.uiTab;
        hud.rect(tx, ty, 140.0f * us, 30.0f * us, on ? Vec4(0.80f, 0.52f, 0.20f, 0.92f * fade) : Vec4(0.10f, 0.13f, 0.13f, 0.75f * fade));
        hud.centered(fontSmall, tx + 70.0f * us, ty + 4.0f * us, 0.44f * us, on ? F(Vec4(0.06f, 0.05f, 0.04f, 1)) : F(DIM), TAB_TITLES[t]);
    }
    hud.text(fontSmall, px - 28, H * 0.17f + 4, 0.5f * us, F(DIM), "Q");
    hud.text(fontSmall, px + 4 * 150.0f * us - 6, H * 0.17f + 4, 0.5f * us, F(DIM), "E");

    const float rx = px + listW + 40.0f * us, rw = W - rx - W * 0.07f;
    if (R.uiTab == 0) {
        int lv = p.level();
        char b[160];
        snprintf(b, sizeof b, "LEVEL %d", lv);
        hud.text(fontBig, px, py - 14, 0.62f * us, F(WHT), b);
        hud.text(fontSmall, px + fontBig.measure(b, 0.62f * us) + 24.0f * us, py + 4, 0.5f * us, F(AMB), titleName(p.title));
        float bw = std::min(listW, 520.0f * us), by = py + 62.0f * us;
        hud.rect(px, by, bw, 16.0f * us, F(Vec4(0.10f, 0.13f, 0.13f, 0.9f)));
        hud.rect(px, by, bw * levelProgress(p.xp), 16.0f * us, F(Vec4(0.95f, 0.62f, 0.24f, 0.95f)));
        if (lv < MAX_LEVEL) snprintf(b, sizeof b, "%ld / %ld XP TO LEVEL %d", p.xp - xpForLevel(lv), xpForLevel(lv + 1) - xpForLevel(lv), lv + 1); else snprintf(b, sizeof b, "MAX LEVEL   %ld XP", p.xp);
        hud.text(fontSmall, px, by + 22.0f * us, 0.42f * us, F(DIM), b);
        float y = by + 62.0f * us;
        const float lh = 26.0f * us;
        long mins = p.playSec / 60;
        snprintf(b, sizeof b, "KILLS %d     HEADSHOTS %d (%d%%)     DEATHS %d", p.kills, p.headshots, p.kills ? 100 * p.headshots / p.kills : 0, p.deaths);
        hud.text(fontSmall, px, y, 0.46f * us, F(WHT), b); y += lh;
        snprintf(b, sizeof b, "WAVES CLEARED %d     OBJECTIVES %d     MATCHES %d (WON %d)     TIME %ldH %02ldM", p.waves, p.objectives, p.matches, p.wins, mins / 60, mins % 60);
        hud.text(fontSmall, px, y, 0.46f * us, F(WHT), b); y += lh * 1.6f;
        rollover(p, todayDay());
        for (int pass = 0; pass < 2; pass++) {
            ChallengeDef c[3];
            if (pass == 0) dailyChallenges(p.dayStamp, c); else weeklyChallenges(p.weekStamp, c);
            hud.text(fontSmall, px, y, 0.5f * us, F(AMB), pass == 0 ? "DAILY CHALLENGES" : "WEEKLY CHALLENGES"); y += lh;
            for (int i = 0; i < 3; i++) {
                int prog = pass == 0 ? p.dprog[i] : p.wprog[i];
                bool done = pass == 0 ? p.ddone[i] : p.wdone[i];
                snprintf(b, sizeof b, "%s   %d/%d   +%d XP", challengeText(c[i]).c_str(), prog, c[i].target, c[i].reward);
                hud.text(fontSmall, px, y, 0.42f * us, F(done ? GRN : WHT), b);
                hud.rect(px + listW - 120.0f * us, y + 6.0f * us, 120.0f * us, 8.0f * us, F(Vec4(0.10f, 0.13f, 0.13f, 0.9f)));
                hud.rect(px + listW - 120.0f * us, y + 6.0f * us, 120.0f * us * clampf((float)prog / (float)c[i].target, 0, 1), 8.0f * us, F(done ? Vec4(0.35f, 0.75f, 0.40f, 1) : AMB));
                y += lh;
            }
            y += lh * 0.5f;
        }
        // right: identity card
        hud.rect(rx, py, rw, 300.0f * us, F(Vec4(0.03f, 0.05f, 0.05f, 0.8f)));
        hud.rect(rx, py, rw, 3.0f * us, F(Vec4(0.95f, 0.62f, 0.24f, 0.95f)));
        ProgUi::drawEmblem(*this, p.emblem, rx + 70.0f * us, py + 90.0f * us, 34.0f * us, F(AMB));
        hud.text(fontSmall, rx + 130.0f * us, py + 40.0f * us, 0.58f * us, F(WHT), playerName);
        hud.text(fontSmall, rx + 130.0f * us, py + 74.0f * us, 0.46f * us, F(AMB), std::string(titleName(p.title)) + "   LEVEL " + std::to_string(lv));
        ProgUi::drawCharm(*this, p.charm, rx + rw - 60.0f * us, py + 110.0f * us, 18.0f * us, F(WHT));
        hud.text(fontSmall, rx + 20.0f * us, py + 150.0f * us, 0.40f * us, F(DIM), p.charm >= 0 ? std::string("CHARM  ") + charmName(p.charm) : std::string("NO CHARM"));
        std::string cl = p.activeClass >= 0 ? "ACTIVE CLASS  " + p.cls[p.activeClass].name : "NO ACTIVE CLASS  (ARSENAL CHOICE)";
        hud.text(fontSmall, rx + 20.0f * us, py + 180.0f * us, 0.40f * us, F(DIM), cl);
        hud.text(fontSmall, rx + 20.0f * us, py + 210.0f * us, 0.40f * us, F(DIM), std::string("OPERATOR  ") + skinName(g_set.skin));
        hud.text(fontSmall, rx + 20.0f * us, py + 250.0f * us, 0.36f * us, F(DIM), "XP FROM KILLS, HEADSHOTS, WAVE CLEARS,");
        hud.text(fontSmall, rx + 20.0f * us, py + 272.0f * us, 0.36f * us, F(DIM), "OBJECTIVES AND FINISHING MATCHES");
    } else if (R.uiTab == 1 || R.uiTab == 2) {
        std::vector<Row> rows;
        ProgUi::buildRows(*this, rows);
        int n = (int)rows.size();
        for (int i = 0; i < n; i++) {
            float ry = py + i * rowH;
            bool sel = i == R.uiRow;
            if (sel) hud.rect(px - 8, ry, listW + 16, rowH - 2, F(Vec4(0.95f, 0.62f, 0.24f, 0.20f)));
            Vec4 lc = rows[i].enabled ? (sel ? WHT : Vec4(0.80f, 0.84f, 0.82f, 1)) : Vec4(0.42f, 0.46f, 0.45f, 1);
            hud.text(fontSmall, px, ry + 5.0f * us, 0.46f * us, F(lc), rows[i].label);
            std::string v = rows[i].value;
            Vec4 vc = rows[i].enabled ? AMB : Vec4(0.42f, 0.46f, 0.45f, 1);
            if (v.find("LOCKED") != std::string::npos) vc = RED;
            else if (v.find("EQUIPPED") != std::string::npos || v.find("ACTIVE") != std::string::npos) vc = GRN;
            float vs = hudFit(0.46f * us, fontSmall.measure(v, 0.46f * us), listW * 0.5f);
            hud.text(fontSmall, px + listW - fontSmall.measure(v, vs), ry + 5.0f * us, vs, F(vc), v);
        }
        // preview panel
        float ph = std::min(H * 0.6f, 420.0f * us);
        hud.rect(rx, py, rw, ph, F(Vec4(0.03f, 0.05f, 0.05f, 0.8f)));
        hud.rect(rx, py, rw, 3.0f * us, F(Vec4(0.95f, 0.62f, 0.24f, 0.95f)));
        if (R.uiTab == 1) {
            const Class& c = p.cls[R.uiSlot];
            hud.text(fontSmall, rx + 20.0f * us, py + 18.0f * us, 0.6f * us, F(WHT), c.name);
            float y = py + 62.0f * us;
            auto line = [&](const std::string& s, const Vec4& col) { hud.text(fontSmall, rx + 20.0f * us, y, 0.42f * us, F(col), s); y += 26.0f * us; };
            for (int k = 0; k < 2; k++) {
                int w = k == 0 ? c.primary : c.secondary;
                std::string a = WEAPONS[w].name;
                a += c.optic[k] >= 0 ? std::string("  +  ") + OPTIC_NAMES[std::min(c.optic[k], OPT_COUNT - 1)] : "";
                if (c.supp[k]) a += "  +  SUPPRESSOR";
                if (c.grip[k]) a += "  +  GRIP";
                line(std::string(k == 0 ? "PRIMARY    " : "SECONDARY  ") + a, WHT);
                char b[96]; snprintf(b, sizeof b, "WEAPON XP %ld     CAMO %s", p.wxp[w], camoName(p.camo[w]));
                line(std::string("             ") + b, DIM);
            }
            line(std::string("MELEE      ") + (c.melee ? "KATANA" : "COMBAT KNIFE"), WHT);
            line(std::string("GRENADE    ") + grenadeName(c.grenade), WHT);
            line(std::string("PERK       ") + (c.perk > 0 && progPerk(c.perk) ? progPerk(c.perk)->name : "NONE"), WHT);
            y += 10.0f * us;
            line(gameMode == MODE_ZOMBIE ? "ZOMBIE MODE STARTS ON THE SECONDARY" : "ZOMBIE MODE STARTS ON THE SECONDARY, OTHER MODES ON THE PRIMARY", DIM);
            line("ATTACHMENTS UNLOCK WITH WEAPON XP (KILLS AND HEADSHOTS)", DIM);
        } else {
            int w = clampInt(R.uiWeapon, 0, MODERN_WEAPON_COUNT - 1);
            float sw = std::min(rw - 40.0f * us, 280.0f * us), sh = 150.0f * us;
            float sx = rx + 20.0f * us, sy = py + 20.0f * us;
            if (R.uiRow <= 1) {                                // camo swatch
                hud.rect(sx - 3, sy - 3, sw + 6, sh + 6, F(Vec4(0.20f, 0.26f, 0.30f, 1)));
                GLuint t = camoTextureId(R.browse[0]);
                bool ul = camoUnlocked(p, w, R.browse[0]);
                if (t) { hud.setTextureRGBA(t); hud.rectTex(sx, sy, sw, sh, 0, 0, 2, 1, F(Vec4(ul ? 1.0f : 0.35f, ul ? 1.0f : 0.35f, ul ? 1.0f : 0.35f, 1))); hud.setTexture(hud.whiteTex); }
                else hud.rect(sx, sy, sw, sh, F(Vec4(0.14f, 0.15f, 0.15f, 1)));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.56f * us, F(WHT), camoName(R.browse[0]));
                std::string req;
                int cm = R.browse[0];
                if (cm == 0) req = "NO CAMO";
                else if (cm >= 10) req = "UNLOCKS AT LEVEL " + std::to_string(camoLevelNeeded(cm)) + (ul ? "   UNLOCKED" : "");
                else req = std::to_string(camoXpNeeded(cm)) + " WEAPON XP ON " + WEAPONS[w].name + (ul ? "   UNLOCKED" : "");
                hud.text(fontSmall, sx, sy + sh + 46.0f * us, 0.40f * us, F(ul ? GRN : RED), req);
                char b[96]; snprintf(b, sizeof b, "%s   WEAPON XP %ld", WEAPONS[w].name, p.wxp[w]);
                hud.text(fontSmall, sx, sy + sh + 74.0f * us, 0.40f * us, F(DIM), b);
                hud.text(fontSmall, sx, sy + sh + 100.0f * us, 0.36f * us, F(DIM), "LEFT / RIGHT BROWSE     ENTER EQUIPS");
            } else if (R.uiRow == 2) {                          // operator portrait
                Texture& tex = opTex();
                static const float left[] = {20, 401, 779, 1156}, right[] = {382, 760, 1137, 1515};
                int o = clampInt(R.browse[1], 0, SKIN_COUNT - 1);
                float pw2 = std::min(rw - 40.0f * us, 240.0f * us), ph2 = pw2 * 1.12f;
                hud.rect(sx - 3, sy - 3, pw2 + 6, ph2 + 6, F(Vec4(0.20f, 0.26f, 0.30f, 1)));
                if (tex.id) { hud.setTextureRGBA(tex.id); hud.rectTex(sx, sy, pw2, ph2, left[o] / 1536.f, 135.f / 1024.f, right[o] / 1536.f, 650.f / 1024.f, F(Vec4(1, 1, 1, 1))); hud.setTexture(hud.whiteTex); }
                hud.text(fontSmall, sx, sy + ph2 + 14.0f * us, 0.56f * us, F(WHT), skinName(o));
                hud.text(fontSmall, sx, sy + ph2 + 46.0f * us, 0.38f * us, F(DIM), "APPEARANCE ONLY - SHOWN TO OTHER PLAYERS IN LAN GAMES");
            } else if (R.uiRow == 3) {
                int ch = R.browse[2];
                hud.rect(sx, sy, sw, sh, F(Vec4(0.08f, 0.10f, 0.10f, 1)));
                bool ul = ch < 0 || charmUnlocked(p, ch);
                ProgUi::drawCharm(*this, ch, sx + sw * 0.5f, sy + sh * 0.55f, 34.0f * us, F(ul ? WHT : Vec4(0.4f, 0.4f, 0.4f, 1)));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.56f * us, F(WHT), ch < 0 ? "NO CHARM" : charmName(ch));
                if (ch >= 0) hud.text(fontSmall, sx, sy + sh + 46.0f * us, 0.40f * us, F(ul ? GRN : RED), "UNLOCKS AT LEVEL " + std::to_string(charmLevel(ch)) + (ul ? "   UNLOCKED" : ""));
                hud.text(fontSmall, sx, sy + sh + 74.0f * us, 0.36f * us, F(DIM), "HANGS FROM THE WEAPON IN THE PROFILE CARD");
            } else if (R.uiRow == 4) {
                int em = R.browse[3];
                hud.rect(sx, sy, sw, sh, F(Vec4(0.08f, 0.10f, 0.10f, 1)));
                bool ul = emblemUnlocked(p, em);
                ProgUi::drawEmblem(*this, em, sx + sw * 0.5f, sy + sh * 0.5f, 44.0f * us, F(ul ? AMB : Vec4(0.4f, 0.4f, 0.4f, 1)));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.56f * us, F(WHT), emblemName(em));
                hud.text(fontSmall, sx, sy + sh + 46.0f * us, 0.40f * us, F(ul ? GRN : RED), "UNLOCKS AT LEVEL " + std::to_string(emblemLevel(em)) + (ul ? "   UNLOCKED" : ""));
            } else if (R.uiRow == 5) {
                int ti = R.browse[4];
                bool ul = titleUnlocked(p, ti);
                hud.rect(sx, sy, sw, sh, F(Vec4(0.08f, 0.10f, 0.10f, 1)));
                hud.centered(fontBig, sx + sw * 0.5f, sy + sh * 0.35f, 0.5f * us, F(ul ? WHT : Vec4(0.4f, 0.4f, 0.4f, 1)), titleName(ti));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.40f * us, F(ul ? GRN : RED), "UNLOCKS AT LEVEL " + std::to_string(titleLevel(ti)) + (ul ? "   UNLOCKED" : ""));
            } else {
                hud.text(fontSmall, sx, sy, 0.46f * us, F(WHT), WEAPONS[w].name);
                hud.text(fontSmall, sx, sy + 30.0f * us, 0.40f * us, F(DIM), "PICK THE WEAPON THE CAMO IS FOR");
            }
        }
    } else {                                                    // UNLOCKS
        int w = clampInt(R.uiWeapon, 0, MODERN_WEAPON_COUNT - 1);
        float y = py;
        char b[160];
        hud.text(fontSmall, px, y, 0.56f * us, F(WHT), std::string("< ") + WEAPONS[w].name + " >"); y += 40.0f * us;
        snprintf(b, sizeof b, "WEAPON XP %ld", p.wxp[w]);
        hud.text(fontSmall, px, y, 0.46f * us, F(AMB), b); y += 36.0f * us;
        auto item = [&](const std::string& name, long need, bool ok) {
            snprintf(b, sizeof b, "%s", name.c_str());
            hud.text(fontSmall, px, y, 0.42f * us, F(ok ? GRN : DIM), b);
            snprintf(b, sizeof b, "%s", ok ? "UNLOCKED" : (std::to_string(need) + " XP").c_str());
            hud.text(fontSmall, px + listW * 0.62f, y, 0.42f * us, F(ok ? GRN : DIM), b);
            y += 26.0f * us;
        };
        item("FOREGRIP", attXpNeeded(ATT_GRIP, 0), attUnlocked(p, w, ATT_GRIP, 0));
        item("SUPPRESSOR", attXpNeeded(ATT_SUPP, 0), attUnlocked(p, w, ATT_SUPP, 0));
        for (int o = 1; o < OPT_COUNT; o++) item(OPTIC_NAMES[o], attXpNeeded(ATT_OPTIC, o), attUnlocked(p, w, ATT_OPTIC, o));
        y += 10.0f * us;
        for (int c = 1; c <= 9; c++) item(std::string("CAMO ") + camoName(c), camoXpNeeded(c), camoUnlocked(p, w, c));
        float y2 = py + 40.0f * us;
        float x2 = px + listW + 40.0f * us;
        hud.text(fontSmall, x2, py, 0.5f * us, F(AMB), std::string("LEVEL ") + std::to_string(p.level()) + " UNLOCKS");
        auto lvItem = [&](const std::string& name, int lv) {
            bool ok = p.level() >= lv;
            hud.text(fontSmall, x2, y2, 0.36f * us, F(ok ? GRN : DIM), name);
            hud.text(fontSmall, x2 + 260.0f * us, y2, 0.36f * us, F(ok ? GRN : DIM), "LEVEL " + std::to_string(lv));
            y2 += 19.0f * us;
        };
        for (int i = 0; i < CHARM_COUNT; i++) lvItem(std::string("CHARM ") + charmName(i), charmLevel(i));
        for (int i = 1; i < EMBLEM_COUNT; i++) lvItem(std::string("EMBLEM ") + emblemName(i), emblemLevel(i));
        for (int i = 1; i < TITLE_COUNT; i++) lvItem(std::string("TITLE ") + titleName(i), titleLevel(i));
        lvItem("CAMO GOLD", camoLevelNeeded(10));
        lvItem("CAMO DIAMOND", camoLevelNeeded(11));
    }
    if (R.uiNoticeT > 0 && !R.uiNotice.empty())
        hud.centered(fontSmall, cx, H * 0.86f, 0.48f * us, Vec4(1.0f, 0.82f, 0.40f, 1), R.uiNotice);
    const char* hint = R.uiTab == 1 ? "UP/DOWN SELECT   LEFT/RIGHT CHANGE   ENTER APPLY   Q/E TAB   ESC BACK"
                     : (R.uiTab == 2 ? "UP/DOWN SELECT   LEFT/RIGHT BROWSE   ENTER EQUIP   Q/E TAB   ESC BACK" : "LEFT/RIGHT WEAPON   Q/E TAB   ESC BACK");
    hud.centered(fontSmall, cx, H * 0.915f, 0.40f * us, DIM, hint);
}
