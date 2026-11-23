// Main-menu profile: career/challenges, an Armory route, identity and progression requirements.
#include "game.h"
#include "menu_navigation.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

using namespace prog;

namespace {
const Vec4 DIM(0.62f, 0.68f, 0.66f, 0.9f);
const Vec4 AMB(0.95f, 0.62f, 0.24f, 1.0f);
const Vec4 WHT(0.96f, 0.94f, 0.88f, 1.0f);
const Vec4 GRN(0.42f, 0.86f, 0.46f, 1.0f);
const Vec4 RED(0.90f, 0.38f, 0.30f, 1.0f);
const char* TAB_TITLES[4] = {"STATUS", "ARMORY", "IDENTITY", "UNLOCKS"};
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
}

struct ProgUi {
// ---------------------------------------------------------------------------------------------------- rows
    static void buildRows(Game& g, std::vector<Row>& rows) {
    Profile& p = g_prof;
    Runtime& R = g.prt;
    rows.clear();
    if (R.uiTab == 1) {
        Row row; row.label="OPEN ARMORY"; row.value="LOADOUTS / GUNSMITH"; rows.push_back(row);
        return;
    }
    if (R.uiTab == 2) {
        auto add=[&](const std::string& label,const std::string& value) { Row row; row.label=label; row.value=value; rows.push_back(row); };
        int op=R.browse[1], em=R.browse[3], ti=R.browse[4];
        add("OPERATOR",std::string(skinName(op))+(g_set.skin==op?"   EQUIPPED":""));
        add("EMBLEM",std::string(emblemName(em))+(p.emblem==em?"   EQUIPPED":emblemUnlocked(p,em)?"":"   LOCKED"));
        add("TITLE",std::string(titleName(ti))+(p.title==ti?"   EQUIPPED":titleUnlocked(p,ti)?"":"   LOCKED"));
        add("WEAPON APPEARANCE","OPEN ARMORY");
        return;
    }
}

    static void notice(Game& g, const std::string& s) { g.prt.uiNotice = s; g.prt.uiNoticeT = 3.0f; }

    static void adjustRow(Game& g, int row, int dir, bool enter) {
    Profile& p = g_prof;
    Runtime& R = g.prt;
    auto snd = [&](float v) { if (!g.mute) g.audio.play(SND_UI_HOVER, v); };
    if (R.uiTab==1) { if (enter) g.armoryOpen(7); return; }
    if (R.uiTab==2) {
        if (row==3) { if (enter) g.armoryOpen(7); return; }
        int which=row==0?1:row==1?3:4;
        int count=row==0?SKIN_COUNT:row==1?EMBLEM_COUNT:TITLE_COUNT;
        int& selected=R.browse[which];
        if (!enter) { selected=(selected+dir+count)%count; snd(.5f); return; }
        if (row==0) {
            g_set.skin=selected; g_setDirty=true;
            notice(g,settingsSave()?"OPERATOR SAVED":"SETTINGS SAVE FAILED - TRY AGAIN");
            g.net.setLocalSkin(g_set.skin);
        } else if ((row==1 && emblemUnlocked(p,selected)) || (row==2 && titleUnlocked(p,selected))) {
            if (row==1) p.emblem=selected; else p.title=selected;
            g_profDirty=true;
            if (!g_profReadOnly && saveTo(p,profilePath())) { g_profDirty=false; notice(g,"IDENTITY SAVED"); }
            else notice(g,"PROFILE SAVE FAILED OR READ-ONLY - TRY AGAIN");
        } else notice(g,"LOCKED  REACH LEVEL "+std::to_string(row==1?emblemLevel(selected):titleLevel(selected)));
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
    if (prt.uiTab==1) { prt.editName=false; armoryOpen(7); return; }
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
    const float px = W * 0.07f, py = 218.f * menuUiScale(W,H), rowH = 34.0f * us, listW = std::min(W * 0.46f, 640.0f * us);

    if (pressed['Q'] || pressed['E']) {
        prt.uiTab = ((prt.uiTab + (pressed['E'] ? 1 : 3)) % 4);
        prt.uiRow = 0; snd(SND_UI_HOVER, 0.5f);
        if (prt.uiTab==1) { armoryOpen(7); return; }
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
            if (mu.mx >= tx && mu.mx < tx + 140.0f * us && mu.my >= 164.f * menuUiScale(W,H) && mu.my < 164.f * menuUiScale(W,H) + 30.0f * us) {
                prt.uiTab = t; prt.uiRow = 0; snd(SND_UI_CLICK, 0.5f);
                if (t==1) { armoryOpen(7); return; }
                if (t == 2) { prt.browse[0] = g_prof.camo[clampInt(prt.uiWeapon, 0, MODERN_WEAPON_COUNT - 1)]; prt.browse[1] = g_set.skin; prt.browse[2] = g_prof.charm; prt.browse[3] = g_prof.emblem; prt.browse[4] = g_prof.title; }
                return;
            }
        }
        for (int i = 0; i < n; i++) {
            float ry = py + i * rowH;
            if (mu.mx >= px && mu.mx < px + listW && mu.my >= ry && mu.my < ry + rowH) {
                prt.uiRow = i;
                if(prt.uiTab==2&&i<3) {
                    const float local=(mu.mx-px)/listW;
                    if(local>=.84f)ProgUi::adjustRow(*this,i,+1,true);
                    else if(local>=.74f)ProgUi::adjustRow(*this,i,+1,false);
                    else if(local>=.64f)ProgUi::adjustRow(*this,i,-1,false);
                } else ProgUi::adjustRow(*this,i,+1,true);
                snd(SND_UI_CLICK, 0.5f);
            }
        }
    }
    if (pressed[VK_ESCAPE] || pressed[VK_BACK]) {
        if (g_profDirty) profileSave();
        menuGo(0);   // PG_MAIN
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
    hud.text(fontBig, W*.07f, 82.f*menuUiScale(W,H), .62f*menuUiScale(W,H), F(WHT), "PROFILE");

    const float px = W * 0.07f, py = 218.f * menuUiScale(W,H), rowH = 34.0f * us, listW = std::min(W * 0.46f, 640.0f * us);
    // tabs
    for (int t = 0; t < 4; t++) {
        float tx = px + t * 150.0f * us, ty = 164.f * menuUiScale(W,H);
        bool on = t == R.uiTab;
        hud.rect(tx, ty, 140.0f * us, 30.0f * us, on ? Vec4(0.80f, 0.52f, 0.20f, 0.92f * fade) : Vec4(0.10f, 0.13f, 0.13f, 0.75f * fade));
        hud.centered(fontSmall, tx + 70.0f * us, ty + 4.0f * us, 0.44f * us, on ? F(Vec4(0.06f, 0.05f, 0.04f, 1)) : F(DIM), TAB_TITLES[t]);
    }
    hud.text(fontSmall, px - 28, 164.f * menuUiScale(W,H) + 4, 0.5f * us, F(DIM), "Q");
    hud.text(fontSmall, px + 4 * 150.0f * us - 6, 164.f * menuUiScale(W,H) + 4, 0.5f * us, F(DIM), "E");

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
        const auto* active=armory::activeLoadout(p.inventory);
        std::string cl = active ? "ACTIVE LOADOUT  " + active->name : "LEGACY START WEAPON ACTIVE";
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
            float vs = hudFit(0.46f * us, fontSmall.measure(v, 0.46f * us), listW * (R.uiTab==2&&i<3?.32f:.5f));
            const float end=R.uiTab==2&&i<3?px+listW*.61f:px+listW;
            hud.text(fontSmall,end-fontSmall.measure(v,vs),ry+5.f*us,vs,F(vc),v);
            if(R.uiTab==2&&i<3) {
                const float starts[]={.64f,.74f,.84f},ends[]={.73f,.83f,1.f};
                const char* labels[]={"<",">","APPLY"};
                for(int button=0;button<3;button++) {
                    float bx=px+listW*starts[button],bw=listW*(ends[button]-starts[button]);
                    hud.rect(bx,ry,bw,rowH-2,F(Vec4(.10f,.13f,.13f,1)));
                    hud.centered(fontSmall,bx+bw*.5f,ry+5*us,.34f*us,F(WHT),labels[button]);
                }
            }
        }
        // preview panel
        float ph = std::min(H * 0.6f, 420.0f * us);
        hud.rect(rx, py, rw, ph, F(Vec4(0.03f, 0.05f, 0.05f, 0.8f)));
        hud.rect(rx, py, rw, 3.0f * us, F(Vec4(0.95f, 0.62f, 0.24f, 0.95f)));
        if (R.uiTab == 1) {
            hud.text(fontSmall,rx+20*us,py+24*us,.52f*us,F(WHT),"LOADOUTS AND WEAPON BUILDS");
            hud.text(fontSmall,rx+20*us,py+60*us,.42f*us,F(DIM),"OPEN ARMORY TO CUSTOMIZE YOUR NEXT SPAWN");
        } else {
            float sw = std::min(rw - 40.0f * us, 280.0f * us), sh = 150.0f * us;
            float sx = rx + 20.0f * us, sy = py + 20.0f * us;
            if (R.uiRow == 0) {                                // operator portrait
                Texture& tex = opTex();
                static const float left[] = {20, 401, 779, 1156}, right[] = {382, 760, 1137, 1515};
                int o = clampInt(R.browse[1], 0, SKIN_COUNT - 1);
                float pw2 = std::min(rw - 40.0f * us, 240.0f * us), ph2 = pw2 * 1.12f;
                hud.rect(sx - 3, sy - 3, pw2 + 6, ph2 + 6, F(Vec4(0.20f, 0.26f, 0.30f, 1)));
                if (tex.id) { hud.setTextureRGBA(tex.id); hud.rectTex(sx, sy, pw2, ph2, left[o] / 1536.f, 135.f / 1024.f, right[o] / 1536.f, 650.f / 1024.f, F(Vec4(1, 1, 1, 1))); hud.setTexture(hud.whiteTex); }
                hud.text(fontSmall, sx, sy + ph2 + 14.0f * us, 0.56f * us, F(WHT), skinName(o));
                hud.text(fontSmall, sx, sy + ph2 + 46.0f * us, 0.38f * us, F(DIM), "APPEARANCE ONLY - SHOWN TO OTHER PLAYERS IN LAN GAMES");
            } else if (R.uiRow == 1) {
                int em = R.browse[3];
                hud.rect(sx, sy, sw, sh, F(Vec4(0.08f, 0.10f, 0.10f, 1)));
                bool ul = emblemUnlocked(p, em);
                ProgUi::drawEmblem(*this, em, sx + sw * 0.5f, sy + sh * 0.5f, 44.0f * us, F(ul ? AMB : Vec4(0.4f, 0.4f, 0.4f, 1)));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.56f * us, F(WHT), emblemName(em));
                hud.text(fontSmall, sx, sy + sh + 46.0f * us, 0.40f * us, F(ul ? GRN : RED), "UNLOCKS AT LEVEL " + std::to_string(emblemLevel(em)) + (ul ? "   UNLOCKED" : ""));
            } else if (R.uiRow == 2) {
                int ti = R.browse[4];
                bool ul = titleUnlocked(p, ti);
                hud.rect(sx, sy, sw, sh, F(Vec4(0.08f, 0.10f, 0.10f, 1)));
                hud.centered(fontBig, sx + sw * 0.5f, sy + sh * 0.35f, 0.5f * us, F(ul ? WHT : Vec4(0.4f, 0.4f, 0.4f, 1)), titleName(ti));
                hud.text(fontSmall, sx, sy + sh + 14.0f * us, 0.40f * us, F(ul ? GRN : RED), "UNLOCKS AT LEVEL " + std::to_string(titleLevel(ti)) + (ul ? "   UNLOCKED" : ""));
            } else {
                hud.text(fontSmall, sx, sy, 0.46f * us, F(WHT), "WEAPON COSMETICS");
                hud.text(fontSmall, sx, sy + 30.0f * us, 0.40f * us, F(DIM), "SKINS AND CHARMS ARE SAVED IN ARMORY LOADOUTS");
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
