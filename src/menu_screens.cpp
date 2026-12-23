// Front end and settings as uikit screens (ui/ui_core.h). Home, Play, Quick Play, mode / map pickers, Multiplayer
// (lobby roster and server browser), Operators, Profile and Settings. The row model and what a row does stay in
// menu.cpp (menuBuildRows / menuActivate / menuAdjust); this file places the rows, adds the screen-only controls and
// paints the panels. mu.page names the page on top of the stack. The in-match pause list and Loadouts are elsewhere.
#include "game.h"
#include "menu_layout.h"
#include "menu_navigation.h"
#include "menu_internal.h"
#include <map>
#include "mode_catalog.h"
#include "guide.h"
#include "mapdef.h"
#include "ui/ui_widgets.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

using namespace prog;
using uikit::Control;
using uikit::Event;
using uikit::Rect;
namespace T = uitheme;

namespace {
// controls that exist only on screens (rows use their RowId as the action)
enum {
    SC_ADDR = RID_SCREEN0, SC_SERVER, SC_FILTER, SC_HIDEFULL, SC_TEAM, SC_REFRESH, SC_CONNECT, SC_JOIN, SC_PASSWORD,
    SC_SEARCH, SC_WEAPON, SC_EMBLEM, SC_TITLE, SC_ROSTER_TEAM, SC_ROSTER_KICK, SC_READY, SC_PWCANCEL, SC_CANCEL, SC_LOADOUTS
};
enum { KEY_PREV = 1, KEY_NEXT, KEY_DEPLOY, KEY_REFRESH, KEY_LOADOUTS };
enum { ASK_QUIT = 1, ASK_CLOSE_LOBBY, ASK_RESET_KEYS, ASK_SECTION = 10, ASK_KICK = 100 };
const char* const PROFILE_SECTIONS[3] = {"STATUS", "UNLOCKS", "IDENTITY"};

Texture& operatorSheet() {
    static Texture tex; static bool tried = false;
    if (!tried) {
        tried = true;
        for (const char* p : {"assets/operators/operators.png", "../assets/operators/operators.png"}) if (!tex.id) tex = loadTextureFile(p, false, true);
    }
    return tex;
}
void operatorPortrait(HUD& hud, int op, const Rect& r) {
    static const float left[] = {20, 401, 779, 1156}, right[] = {382, 760, 1137, 1515};
    Texture& tex = operatorSheet();
    hud.rect(r.x, r.y, r.w, r.h, Vec4(0.09f, 0.12f, 0.11f, 1));
    if (!tex.id || op < 0 || op >= SKIN_COUNT) return;
    const float w = std::min(r.w, r.h * (right[op] - left[op]) / 515.0f), h = w * 515.0f / (right[op] - left[op]);
    hud.setTextureRGBA(tex.id);
    hud.rectTex(r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h, left[op] / 1536.f, 135.f / 1024.f, right[op] / 1536.f, 650.f / 1024.f, Vec4(1, 1, 1, 1));
    hud.setTexture(hud.whiteTex);
}
void drawEmblem(HUD& h, int id, float cx, float cy, float s, const Vec4& c) {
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
std::string lobbyStatus(const LobbyHost& h) {
    const LobbyInfo& i = h.info;
    char b[96];
    const bool pvp = i.mode >= LM_TDM && i.mode != LM_EXTRACTION;
    if (i.state == LS_LOBBY) return "IN LOBBY";
    if (i.state == LS_OVER) return "MATCH OVER";
    if (i.state == LS_INTERMISSION) snprintf(b, sizeof(b), "WAVE %d CLEARED", i.wave);
    else if (pvp) {
        const int t = std::max(0, i.timeLeft);
        if (i.mode == LM_FFA || i.mode == LM_EVOLUTION || i.mode == LM_JUGGERNAUT || i.mode == LM_ROCKET_RIOT) snprintf(b, sizeof(b), "%d:%02d LEFT", t / 60, t % 60);
        else snprintf(b, sizeof(b), "%d:%02d LEFT  %d - %d", t / 60, t % 60, i.scoreA, i.scoreB);
    } else snprintf(b, sizeof(b), "WAVE %d", i.wave);
    return b;
}
bool containsText(const std::string& hay, std::string needle) {
    for (char& c : needle) c = (char)toupper((unsigned char)c);
    std::string h = hay;
    for (char& c : h) c = (char)toupper((unsigned char)c);
    return h.find(needle) != std::string::npos;
}
}

struct MenuScreen : uikit::Screen {
    Game& g;
    int page;
    bool pause;
    int preview = 0;                 // browse grids: the previewed card (a second click confirms)
    int lastFocus = 0;
    bool ready = false;              // client: the ready flag we last sent
    std::string search;
    std::vector<Control> shown;      // last built controls (help follows hover and focus)

    MenuScreen(Game& game, int p, bool inPause) : g(game), page(p), pause(inPause) {}
    bool canLeave() const override { return false; }   // Back is handled in event(), so nothing is lost by accident

    bool connecting() const { return g.net.role() == NET_CLIENT && g.net.status() == NET_SEARCHING; }
    float scale() const { return uiScale((float)g.width, (float)g.height); }
    float barHeight() const { return 62 * menuUiScale((float)g.width, (float)g.height); }
    float top() const { return barHeight() + 112 * scale(); }
    float bottom() const { return g.height - 128 * scale(); }   // below: action row, notice, footer
    float actionY() const { return g.height - 118 * scale(); }

    std::vector<LobbyHost> servers() const {
        std::vector<LobbyHost> out;
        for (const LobbyHost& h : g.lobby.list.sorted(lobbyClock())) {
            if (g.lobbyModeFilter >= 0 && (!h.haveInfo || h.info.mode != g.lobbyModeFilter)) continue;
            if (g.lobbyHideFull && h.haveInfo && h.info.players >= h.info.maxPlayers) continue;
            out.push_back(h);
        }
        return out;
    }

    // ---- building -------------------------------------------------------------------------------------------------
    Control& button(uikit::Frame& f, int action, const Rect& r, const std::string& label, int value = 0) {
        return f.add(uikit::BUTTON, action, r, label, value);
    }
    void addRow(uikit::Frame& f, const MenuRow& row, const Rect& r, int region) {
        uikit::Kind kind = row.kind == KIND_SLIDER ? uikit::SLIDER : row.kind == KIND_TOGGLE ? uikit::TOGGLE
                         : row.kind == KIND_TEXT ? uikit::TEXT_FIELD : row.kind == KIND_BUTTON && row.value.empty() ? uikit::BUTTON : uikit::LIST_ITEM;
        Control& c = f.add(kind, row.id, r, row.label);
        c.enabled = row.enabled;
        c.region = region;
        if (kind == uikit::SLIDER) { c.amount = clampf(row.frac, 0, 1); c.step = menuSliderStep(row.id); c.detail = row.value; }
        else if (kind == uikit::TOGGLE) c.amount = row.value.compare(0, 2, "ON") == 0 ? 1.f : 0.f;
        else if (kind == uikit::TEXT_FIELD) { c.text = g.lobbyName.empty() ? lobbyDefaultName(g.playerName) : g.lobbyName; c.maxLength = 24; }
        else c.detail = row.kind == KIND_CHOICE && row.enabled ? "<  " + row.value + "  >" : row.value;
    }
    // a scrolling column of rows
    void rowList(uikit::Frame& f, const std::vector<MenuRow>& rows, int region, float x, float y, float w, float h) {
        const float s = scale(), rh = 50 * s;
        uikit::ScrollRegion& area = state.region(region, {x, y, w, h}, rows.size() * rh);
        for (int i = 0; i < (int)rows.size(); i++) addRow(f, rows[i], area.place(0, i * rh, w, rh - 5 * s), region);
    }
    // where a setting stands: its group, or while searching the section it was found in
    std::map<int, std::string> foundIn;
    std::string settingHeading(int id) const {
        const char* group = settingsGroup(id);
        const auto found = foundIn.find(id);
        if (search.empty() || found == foundIn.end()) return group ? group : "";
        return found->second + (group ? std::string("  /  ") + group : std::string());
    }
    void settingsList(uikit::Frame& f, const std::vector<MenuRow>& rows, float x, float y0, float w, float h) {
        const float s = scale(), rh = 50 * s, head = 40 * s;
        std::vector<float> at;
        std::vector<std::pair<float, std::string>> heads;
        std::string current;
        float y = 0;
        for (const MenuRow& r : rows) {
            const std::string group = settingHeading(r.id);
            if (!group.empty() && group != current) { heads.push_back({y, group}); y += head; }
            current = group;
            at.push_back(y); y += rh;
        }
        uikit::ScrollRegion& area = state.region(0, {x, y0, w, h}, y);
        for (const auto& h2 : heads) f.add(uikit::LABEL, 0, area.place(0, h2.first, w, head), h2.second).region = 0;
        for (int i = 0; i < (int)rows.size(); i++) addRow(f, rows[i], area.place(0, at[i], w, rh - 5 * s), 0);
    }
    // In a match the controls of the mode being played lead, and options only other modes use step aside. Search still finds them.
    void fitToMatch(std::vector<MenuRow>& rows) const {
        if (!pause) return;
        const bool race = g.deathRaceOn();
        auto vehicle = [](const MenuRow& r) { return r.id >= RID_KEY0 + ACT_VEHICLE_SWAP && r.id <= RID_KEY0 + ACT_VEHICLE_RESET; };
        if (race) std::stable_partition(rows.begin(), rows.end(), vehicle);
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const MenuRow& r) { return (!race && vehicle(r)) || (g.pvpOn() && r.id == RID_AUTOUPGRADE); }), rows.end());
    }
    static int cardGroup(int id) { return id >= 500 && id < 500 + PVP_COUNT ? modeUse(MODE_DEATHMATCH, id - 500).group : MG_COOP; }
    bool cardCurrent(int id) const {
        return id == RID_MAP0 + (int)g.mapIndex || id == (g.gameMode == MODE_DEATHMATCH ? 500 + g.pvpSel : RID_MODE0 + (int)g.gameMode);
    }
    void cardGrid(uikit::Frame& f, const std::vector<MenuRow>& rows, float x, float y0, float w, bool grouped) {
        const float s = scale(), gap = 14 * s, ch = 168 * s, head = 40 * s;
        const int columns = std::max(2, (int)(w / (300 * s)));
        const float cw = (w - gap * (columns - 1)) / columns;
        std::vector<Rect> at;
        std::vector<std::pair<int, float>> heads;
        float y = 0;
        int column = 0, group = -1;
        for (const MenuRow& r : rows) {
            if (grouped && cardGroup(r.id) != group) {
                if (column) y += ch + gap;
                column = 0; group = cardGroup(r.id);
                heads.push_back({group, y}); y += head;
            } else if (column == columns) { column = 0; y += ch + gap; }
            at.push_back({column++ * (cw + gap), y, cw, ch});
        }
        uikit::ScrollRegion& area = state.region(0, {x, y0, w, bottom() - y0}, rows.empty() ? 0 : y + ch + gap);
        for (const auto& h : heads) {
            Control& c = f.add(uikit::LABEL, 0, area.place(0, h.second, w, head), MODE_GROUP_NAMES[h.first]);
            c.region = 0;
        }
        for (int i = 0; i < (int)rows.size(); i++) {
            Control& c = f.add(uikit::CARD, rows[i].id, area.place(at[i].x, at[i].y, at[i].w, at[i].h), rows[i].label);
            c.region = 0;
            c.selected = cardCurrent(rows[i].id);
        }
    }
    std::vector<MenuRow> pageRows() {
        std::vector<MenuRow> rows;
        if (page != PG_SETTINGS) {
            g.menuBuildRows(rows);
            if (page == PG_MAPS && !search.empty())
                rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const MenuRow& r) { return r.id != RID_BACK && !containsText(r.label, search); }), rows.end());
            return rows;
        }
        if (search.empty()) { g.menuBuildRows(rows); fitToMatch(rows); return rows; }
        foundIn.clear();
        const int tab = g.mu.tab;
        for (int t = 0; t < MENU_TAB_COUNT; t++) {
            std::vector<MenuRow> section;
            g.mu.tab = t;
            g.menuBuildRows(section);
            for (const MenuRow& r : section) {
                const char* group = settingsGroup(r.id);
                if (r.id == RID_BACK || !(containsText(r.label, search) || containsText(MENU_TABS[t], search) || (group && containsText(group, search)))) continue;
                rows.push_back(r); foundIn[r.id] = MENU_TABS[t];
            }
        }
        g.mu.tab = tab;
        MenuRow back; back.id = RID_BACK; back.label = "BACK";
        rows.push_back(back);
        return rows;
    }

    void build(uikit::Frame& f, float W, float H) override {
        const float s = scale(), m = 48 * s, ay = actionY(), ah = 52 * s;
        for (auto& area : state.regions) area.content = 0;
        if (!pause) for (int i = 0; i < MENU_SECTION_COUNT; i++) {
            const MenuRect r = menuSectionRect(W, H, i);
            Control& c = f.add(uikit::TAB, RID_NAV0 + i, {r.x, r.y, r.w, r.h}, MENU_SECTION_NAMES[i]);
            c.selected = menuSectionForPage(page) == i;
        }
        int preferred = 0;
        std::vector<MenuRow> rows = pageRows(), body;
        MenuRow deploy;
        bool back = false;
        for (const MenuRow& r : rows) {
            if (r.id == RID_BACK) back = true;
            else if (r.id == RID_DEPLOY) deploy = r;
            else body.push_back(r);
        }
        if (!body.empty()) preferred = body.front().id;
        float actionX = m;

        switch (page) {
            case PG_MAIN: case PG_NETWORK: {
                const float w = std::min(640 * s, W * 0.46f), rh = std::min(86 * s, (bottom() - top()) / std::max(1, (int)body.size()));
                for (int i = 0; i < (int)body.size(); i++) {
                    Control& c = button(f, body[i].id, {m, top() + i * rh, w, rh - 7 * s}, body[i].label);
                    c.detail = body[i].value; c.enabled = body[i].enabled;
                }
                break;
            }
            case PG_MODES:
                cardGrid(f, body, m, top(), W * 0.68f - m, true);
                preferred = g.gameMode == MODE_DEATHMATCH ? 500 + g.pvpSel : RID_MODE0 + (int)g.gameMode;
                break;
            case PG_MAPS: {
                Control& find = f.add(uikit::TEXT_FIELD, SC_SEARCH, {m, top(), 420 * s, 44 * s}, "SEARCH MAPS");
                find.text = search; find.maxLength = 18;
                cardGrid(f, body, m, top() + 56 * s, W * 0.68f - m, false);
                preferred = search.empty() ? RID_MAP0 + (int)g.mapIndex : preferred;
                break;
            }
            case PG_PLAY: case PG_MULTI:
                rowList(f, body, 0, m, top(), W * 0.52f - m, bottom() - top());
                if (deploy.id) {
                    const std::string label = g.netChoice == 2 ? (g.net.status() == NET_READY ? "WAITING FOR HOST" : "CONNECT") : page == PG_PLAY && modeUse(g.gameMode, g.pvpSel).needsPlayers ? "OPEN A LOBBY FOR THIS MODE" : "START MATCH";
                    Control& c = button(f, RID_DEPLOY, {m, ay, W * 0.34f, ah}, label);
                    c.detail = deploy.value; c.enabled = deploy.enabled; c.selected = true;
                    actionX = m + W * 0.34f + 12 * s;
                    f.shortcuts.push_back({KEY_DEPLOY, VK_F5, 0x4000, "START"});
                    preferred = RID_DEPLOY;
                }
                if (page == PG_MULTI) buildRoster(f, W);
                break;
            case PG_SETTINGS: {
                const float side = 310 * s, rh = 50 * s;
                Control& find = f.add(uikit::TEXT_FIELD, SC_SEARCH, {m, top(), side, rh - 6 * s}, "SEARCH");
                find.text = search; find.maxLength = 18;
                for (int t = 0; t < MENU_TAB_COUNT; t++) {
                    Control& c = f.add(pause ? uikit::TAB : uikit::LIST_ITEM, RID_SECTION0 + t, {m, top() + (t + 1) * rh + 6 * s, side, rh - 6 * s}, MENU_TABS[t]);
                    c.selected = search.empty() && g.mu.tab == t;
                }
                settingsList(f, body, m + side + 24 * s, top(), std::min(W * 0.70f - m - side - 24 * s, 900 * s), bottom() - top());
                break;
            }
            case PG_QUICK: {
                std::vector<MenuRow> modes, maps, rest;
                for (const MenuRow& r : body) (r.id >= RID_QMODE0 && r.id < RID_QMODE0 + PVP_COUNT ? modes : r.id >= RID_QMAP0 && r.id < RID_QMAP0 + 64 ? maps : rest).push_back(r);
                const float w = (W * 0.70f - m - 24 * s) * 0.5f;
                rowList(f, modes, 0, m, top() + 28 * s, w, bottom() - top() - 28 * s);
                rowList(f, maps, 1, m + w + 24 * s, top() + 28 * s, w, bottom() - top() - 28 * s);
                float x = m;
                for (const MenuRow& r : rest) {
                    const bool start = r.id == RID_QSTART;
                    Control& c = button(f, r.id, {x, ay, (start ? 360 : 260) * s, ah}, start ? r.label : r.label + ": " + r.value);
                    c.selected = start;
                    x += c.rect.w + 12 * s;
                    if (!start) { preferred = RID_QSTART; }
                }
                actionX = x;
                preferred = RID_QSTART;
                break;
            }
            case PG_OPERATORS: {
                const float gap = 16 * s, w = (W - 2 * m - gap * (SKIN_COUNT - 1)) / SKIN_COUNT;
                for (int i = 0; i < (int)body.size(); i++) {
                    Control& c = f.add(uikit::CARD, body[i].id, {m + i * (w + gap), top(), w, bottom() - top() - 70 * s}, body[i].label);
                    c.detail = body[i].value;
                    c.selected = preview == body[i].id;
                }
                preferred = RID_OPERATOR0 + g_set.skin;
                break;
            }
            case PG_PROFILE: preferred = buildProfile(f, W); back = true; break;
            case PG_LOBBY: preferred = buildBrowser(f, W); back = true; break;
        }
        if (back && !(page == PG_LOBBY && (g.lobbyPwOpen || connecting()))) {
            const float x = page == PG_LOBBY ? W - m - 180 * s : actionX;
            button(f, RID_BACK, {x, ay, 180 * s, ah}, "BACK");
        }

        // left / right change the focused choice
        for (const MenuRow& r : rows)
            if (r.kind == KIND_CHOICE && r.enabled && r.id == state.focusAction) {
                f.shortcuts.push_back({KEY_PREV, VK_LEFT, 0, "PREVIOUS"});
                f.shortcuts.push_back({KEY_NEXT, VK_RIGHT, 0, "NEXT"});
            }
        if (page == PG_PROFILE && (state.focusAction == SC_EMBLEM || state.focusAction == SC_TITLE)) {
            f.shortcuts.push_back({KEY_PREV, VK_LEFT, 0, "PREVIOUS"});
            f.shortcuts.push_back({KEY_NEXT, VK_RIGHT, 0, "NEXT"});
        }

        if (!state.focusAction && preferred) state.focus(preferred);
        if (state.focusAction != lastFocus) {   // focus set from code: scroll it into view
            lastFocus = state.focusAction;
            const int i = uikit::findControl(f.controls, state.focusAction, state.focusValue);
            if (i >= 0 && f.controls[i].region >= 0) {
                uikit::ScrollRegion& area = state.regions[f.controls[i].region];
                const float before = area.offset;
                area.reveal(f.controls[i].rect);
                if (area.offset != before) { lastFocus = 0; }
            }
        }
        shown = f.controls;
    }

    void buildRoster(uikit::Frame& f, float W) {
        const float s = scale(), x = W * 0.54f, w = W - x - 48 * s, rh = 40 * s;
        int i = 0;
        for (const auto& p : g.net.players()) {
            const float y = top() + 34 * s + i++ * rh;
            if (y + rh > rosterBottom()) break;
            if (!g.net.isHost() || p.local) continue;
            button(f, SC_ROSTER_TEAM, {x + w - 170 * s, y, 84 * s, rh - 6 * s}, "TEAM", p.id);
            button(f, SC_ROSTER_KICK, {x + w - 80 * s, y, 80 * s, rh - 6 * s}, "KICK", p.id);
        }
        if (g.net.active()) {
            button(f, SC_READY, {x, rosterBottom() + 8 * s, 200 * s, 40 * s}, localReady() ? "READY: YES" : "READY: NO").selected = localReady();
            button(f, SC_LOADOUTS, {x + 212 * s, rosterBottom() + 8 * s, 180 * s, 40 * s}, "LOADOUTS");
            f.shortcuts.push_back({KEY_LOADOUTS, g_set.key[ACT_CHANGE_CLASS], 0x8000, "LOADOUTS"});
        }
    }
    float rosterBottom() const { return top() + (bottom() - top()) * 0.58f; }
    bool playerReady(int id) const {
        for (const auto& p : g.net.lobbyCtl.p) if (p.id == id) return p.ready;
        return false;
    }
    bool localReady() const {
        if (!g.net.isHost()) return ready;
        for (const auto& p : g.net.players()) if (p.local) return playerReady(p.id);
        return false;
    }

    int buildProfile(uikit::Frame& f, float W) {
        const float s = scale(), m = 48 * s, side = 240 * s;
        for (int t = 0; t < 3; t++) button(f, RID_SECTION0 + t, {m, top() + t * 56 * s, side, 48 * s}, PROFILE_SECTIONS[t]).selected = g.prt.uiTab == t;
        const float x = m + side + 24 * s;
        if (g.prt.uiTab == 1) {
            const float rh = 40 * s, w = 420 * s;
            uikit::ScrollRegion& area = state.region(0, {x, top(), w, bottom() - top()}, MODERN_WEAPON_COUNT * rh);
            for (int i = 0; i < MODERN_WEAPON_COUNT; i++) {
                Control& c = f.add(uikit::LIST_ITEM, SC_WEAPON, area.place(0, i * rh, w, rh - 4 * s), WEAPONS[i].name, i);
                c.detail = std::to_string(g_prof.wxp[i]) + " XP"; c.region = 0; c.selected = g.prt.uiWeapon == i;
            }
        } else if (g.prt.uiTab == 2) {
            const int em = g.prt.browse[3], ti = g.prt.browse[4];
            Control& e = f.add(uikit::LIST_ITEM, SC_EMBLEM, {x, top(), 560 * s, 50 * s}, "EMBLEM");
            e.detail = std::string(emblemName(em)) + (g_prof.emblem == em ? "  EQUIPPED" : emblemUnlocked(g_prof, em) ? "" : "  LOCKED");
            Control& t = f.add(uikit::LIST_ITEM, SC_TITLE, {x, top() + 58 * s, 560 * s, 50 * s}, "TITLE");
            t.detail = std::string(titleName(ti)) + (g_prof.title == ti ? "  EQUIPPED" : titleUnlocked(g_prof, ti) ? "" : "  LOCKED");
        }
        return RID_SECTION0 + g.prt.uiTab;
    }

    int buildBrowser(uikit::Frame& f, float W) {
        const float s = scale(), m = 48 * s, w = W - 2 * m, ay = actionY(), ah = 52 * s;
        if (g.lobbyPwOpen) {
            Control& pw = f.add(uikit::TEXT_FIELD, SC_PASSWORD, {m, top(), 640 * s, 52 * s}, "PASSWORD");
            pw.text = g.lobbyPwText; pw.maxLength = 24; pw.secret = true;
            button(f, SC_JOIN, {m, top() + 64 * s, 314 * s, 52 * s}, "JOIN").enabled = !g.lobbyPwText.empty();
            button(f, SC_PWCANCEL, {m + 326 * s, top() + 64 * s, 314 * s, 52 * s}, "CANCEL");
            return SC_PASSWORD;
        }
        if (connecting()) {
            button(f, SC_CANCEL, {m, top() + 80 * s, 320 * s, 52 * s}, "CANCEL JOIN");
            return SC_CANCEL;
        }
        const std::string filter = g.lobbyModeFilter < 0 ? "ALL" : LOBBY_MODE_NAMES[g.lobbyModeFilter];
        f.add(uikit::LIST_ITEM, SC_FILTER, {m, top(), 440 * s, 44 * s}, "MODE").detail = "<  " + filter + "  >";
        f.add(uikit::TOGGLE, SC_HIDEFULL, {m + 452 * s, top(), 300 * s, 44 * s}, "HIDE FULL").amount = g.lobbyHideFull ? 1.f : 0.f;
        button(f, SC_TEAM, {m + 764 * s, top(), 300 * s, 44 * s}, std::string("YOUR TEAM: ") + pvpTeamName(g.net.preferredTeam() == 1 ? 1 : 0, PVP_TDM));
        button(f, SC_REFRESH, {m + 1076 * s, top(), 180 * s, 44 * s}, "REFRESH");
        f.shortcuts.push_back({KEY_REFRESH, VK_F5, 0x8000, "REFRESH"});
        const auto list = servers();
        const float rh = 92 * s, listY = top() + 56 * s;
        uikit::ScrollRegion& area = state.region(0, {m, listY, w, bottom() - listY}, list.size() * rh);
        for (int i = 0; i < (int)list.size(); i++) {
            Control& c = f.add(uikit::CARD, SC_SERVER, area.place(0, i * rh, w, rh - 6 * s), "", i);
            c.region = 0;
            c.selected = list[i].key() == g.lobbySel;
        }
        Control& addr = f.add(uikit::TEXT_FIELD, SC_ADDR, {m, ay, 480 * s, ah}, "DIRECT IP");
        addr.text = g.lobbyAddr; addr.maxLength = 21;
        button(f, SC_CONNECT, {m + 492 * s, ay, 200 * s, ah}, "CONNECT").enabled = !g.lobbyAddr.empty();
        button(f, SC_JOIN, {m + 704 * s, ay, 220 * s, ah}, "JOIN SELECTED").enabled = !g.lobbySel.empty();
        return list.empty() ? SC_ADDR : SC_SERVER;
    }

    // ---- events ---------------------------------------------------------------------------------------------------
    void notice(const std::string& text, float seconds = 4) { g.menuNotice = text; g.menuNoticeT = seconds; }
    void goBack() {
        if (pause) { g.menuActivate(RID_BACK); return; }
        if (page == PG_MAIN) { state.dialog = uikit::confirmDialog(ASK_QUIT, "QUIT BREACH?", "Return to the desktop.", "QUIT", true); return; }
        if ((page == PG_SETTINGS || page == PG_MAPS) && !search.empty()) { search.clear(); return; }
        if (page == PG_LOBBY) {
            if (g.lobbyPwOpen) { g.lobbyPwOpen = false; g.lobbyPwText.clear(); return; }
            if (connecting()) { g.net.leave(); g.netAutoDeploy = false; notice("JOIN CANCELLED", 3); return; }
        }
        if (page == PG_MULTI && g.net.active()) {
            state.dialog = uikit::confirmDialog(ASK_CLOSE_LOBBY, g.net.isHost() ? "CLOSE YOUR LOBBY?" : "LEAVE THIS LOBBY?",
                g.net.isHost() ? "Everyone connected to you is disconnected." : "You will be disconnected from the host.", g.net.isHost() ? "CLOSE" : "LEAVE", true);
            return;
        }
        if (page == PG_PROFILE && g_profDirty) profileSave();
        g.menuActivate(RID_BACK);
    }
    void navigate(int section) {
        if (page == PG_MULTI && g.net.active()) {
            if (section == 1) return;
            state.dialog = uikit::confirmDialog(ASK_SECTION + section, "LEAVE THE LOBBY?", "Changing section closes your connection.", "LEAVE", true);
            return;
        }
        g.menuSection(section);
    }
    void adjust(int dir) {
        const int id = state.focusAction;
        if (id == SC_EMBLEM) g.prt.browse[3] = (g.prt.browse[3] + dir + EMBLEM_COUNT) % EMBLEM_COUNT;
        else if (id == SC_TITLE) g.prt.browse[4] = (g.prt.browse[4] + dir + TITLE_COUNT) % TITLE_COUNT;
        else g.menuAdjust(id, dir);
    }
    void equipIdentity(bool emblem) {
        const int pick = g.prt.browse[emblem ? 3 : 4];
        if (!(emblem ? emblemUnlocked(g_prof, pick) : titleUnlocked(g_prof, pick))) {
            notice("LOCKED  REACH LEVEL " + std::to_string(emblem ? emblemLevel(pick) : titleLevel(pick))); return;
        }
        (emblem ? g_prof.emblem : g_prof.title) = pick;
        g_profDirty = true;
        if (!g_profReadOnly && saveTo(g_prof, profilePath())) { g_profDirty = false; notice("IDENTITY SAVED"); }
        else notice("PROFILE SAVE FAILED OR READ-ONLY - TRY AGAIN");
    }
    void joinSelected() {
        if (g.lobbyPwOpen) { g.lobbyPwOpen = false; g.lobbyJoin(g.lobbyPwIp, g.lobbyPwPort); g.lobbyPwText.clear(); return; }
        for (const LobbyHost& h : g.lobby.list.sorted(lobbyClock())) {
            if (h.key() != g.lobbySel) continue;
            std::string why;
            if (!lobbyJoinable(h, &why)) { notice("CANNOT JOIN: " + why, 6); return; }
            if (h.info.flags & LF_LOCKED) { g.lobbyPwOpen = true; g.lobbyPwText.clear(); g.lobbyPwIp = h.ip; g.lobbyPwPort = h.port; state.focus(SC_PASSWORD); }
            else g.lobbyJoin(h.ip, h.port);
            return;
        }
        notice("SELECT A HOST FIRST", 3);
    }

    void event(uikit::Stack&, const Event& e) override {
        const int a = e.action;
        if (e.type == Event::BACK) { goBack(); return; }
        if (e.type == Event::DIALOG) {
            if (e.value != uikit::DLG_YES) return;
            if (a == ASK_QUIT) g.running = false;
            else if (a == ASK_CLOSE_LOBBY) g.menuActivate(RID_BACK);
            else if (a == ASK_RESET_KEYS) g.menuActivate(RID_RESETKEYS);
            else if (a >= ASK_KICK) g.net.kick(a - ASK_KICK, false, "REMOVED BY HOST");
            else if (a >= ASK_SECTION) g.menuSection(a - ASK_SECTION);
            return;
        }
        if (e.type == Event::SHORTCUT) {
            if (a == KEY_PREV) adjust(-1);
            else if (a == KEY_NEXT) adjust(1);
            else if (a == KEY_DEPLOY) g.menuActivate(RID_DEPLOY);
            else if (a == KEY_REFRESH) g.lobby.refreshNow();
            else if (a == KEY_LOADOUTS) g.armoryOpen(page);
            return;
        }
        if (e.type == Event::SELECT) {
            if (a == SC_SERVER) { const auto list = servers(); if (e.value < (int)list.size()) g.lobbySel = list[e.value].key(); }
            else if (page == PG_MODES || page == PG_MAPS) g.menuActivate(a);      // one click chooses; pointing previews
            else preview = a;
            return;
        }
        if (e.type == Event::CHANGE) {
            if (a == SC_SEARCH) { search = e.text; return; }
            if (a == SC_ADDR) { g.lobbyAddr = e.text; if (!e.text.empty()) state.focus(SC_CONNECT); return; }
            if (a == SC_PASSWORD) { g.lobbyPwText = e.text; if (!e.text.empty()) state.focus(SC_JOIN); return; }
            if (a == SC_HIDEFULL) { g.lobbyHideFull = !g.lobbyHideFull; return; }
            if (a == RID_LOBBYNAME) { g.lobbyName = lobbyCleanText(e.text, 24); return; }
            for (const MenuRow& r : pageRows()) {
                if (r.id != a) continue;
                if (r.kind == KIND_SLIDER) {
                    menuSliderSet(a, e.amount);
                    if (a >= RID_MASTER && a <= RID_VOICE) g.applyAudioSettings();
                    if (a == RID_RSCALE) { g.renderScale = g_set.renderScale; g.govFail = 1.1f; }
                } else g.menuAdjust(a, 1);
                return;
            }
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        if (a >= RID_NAV0 && a < RID_NAV0 + MENU_SECTION_COUNT) { navigate(a - RID_NAV0); return; }
        if (a >= RID_SECTION0 && a < RID_SECTION0 + MENU_TAB_COUNT) {
            if (page == PG_PROFILE) {
                g.prt.uiTab = a - RID_SECTION0;
                if (g.prt.uiTab == 2) { g.prt.browse[3] = g_prof.emblem; g.prt.browse[4] = g_prof.title; }
            } else { g.mu.tab = a - RID_SECTION0; search.clear(); }
            return;
        }
        switch (a) {
            case RID_BACK: goBack(); return;
            case RID_RESETKEYS: state.dialog = uikit::confirmDialog(ASK_RESET_KEYS, "RESET KEY BINDINGS?", "Every keyboard and mouse binding returns to its default.", "RESET", true); return;
            case SC_SERVER: { const auto list = servers(); if (e.value < (int)list.size()) { g.lobbySel = list[e.value].key(); joinSelected(); } return; }
            case SC_JOIN: joinSelected(); return;
            case SC_FILTER:
                do g.lobbyModeFilter = g.lobbyModeFilter + 1 >= LM_COUNT ? -1 : g.lobbyModeFilter + 1;
                while (g.lobbyModeFilter == LM_KC || g.lobbyModeFilter == LM_HUNT || g.lobbyModeFilter == LM_JUGGERNAUT);
                return;
            case SC_TEAM: g.net.setPreferredTeam(g.net.preferredTeam() == 1 ? 0 : 1); return;
            case SC_REFRESH: g.lobby.refreshNow(); return;
            case SC_LOADOUTS: g.armoryOpen(page); return;
            case SC_CONNECT: {
                std::string ip; int port = LOBBY_PORT;
                if (lobbyParseAddr(g.lobbyAddr, ip, port)) g.lobbyJoin(ip, port);
                else notice("ENTER THE HOST ADDRESS AS A.B.C.D OR A.B.C.D:PORT");
                return;
            }
            case SC_PWCANCEL: case SC_CANCEL: goBack(); return;
            case SC_WEAPON: g.prt.uiWeapon = e.value; return;
            case SC_EMBLEM: equipIdentity(true); return;
            case SC_TITLE: equipIdentity(false); return;
            case SC_READY: { const bool next = !localReady(); ready = next; g.net.lobbySetReady(next); return; }
            case SC_ROSTER_TEAM:
                for (const auto& p : g.net.players()) if (p.id == e.value) { g.net.setAssignedTeam(p.id, p.team == 1 ? 0 : 1); break; }
                return;
            case SC_ROSTER_KICK:
                for (const auto& p : g.net.players()) if (p.id == e.value) { state.dialog = uikit::confirmDialog(ASK_KICK + p.id, "REMOVE PLAYER?", p.name + " will be disconnected.", "REMOVE", true); break; }
                return;
        }
        for (const MenuRow& r : pageRows()) {
            if (r.id != a) continue;
            if (r.kind == KIND_CHOICE || r.kind == KIND_TOGGLE) g.menuAdjust(a, 1);
            else g.menuActivate(a);
            return;
        }
    }

    // ---- painting -------------------------------------------------------------------------------------------------
    int describedAction() const {
        const int i = state.described(shown);
        return i >= 0 && i < (int)shown.size() ? shown[i].action : 0;
    }
    std::string title() const {
        switch (page) {
            case PG_MAIN: return "PLAY";
            case PG_QUICK: return "QUICK PLAY";
            case PG_PLAY: return "MATCH SETUP";
            case PG_MULTI: return g.net.active() && !g.net.isHost() ? "LOBBY" : "HOST MATCH";
            case PG_NETWORK: return "MULTIPLAYER";
            case PG_LOBBY: return "SERVER BROWSER";
            case PG_MODES: return "CHOOSE YOUR MODE";
            case PG_MAPS: return "CHOOSE YOUR MAP";
            case PG_OPERATORS: return "OPERATORS";
            case PG_PROFILE: return "PROFILE";
            default: return "SETTINGS";
        }
    }
    std::string subtitle() const {
        switch (page) {
            case PG_QUICK: return "Tick the modes and maps you want. No map ticked means any map.";
            case PG_MODES: return "Point at a mode to read about it, click to choose it.";
            case PG_MAPS: return std::string("Every map that supports ") + modeName(g.gameMode, g.pvpSel) + ".";
            case PG_OPERATORS: return "Click to preview, click again or press Enter to choose.";
            case PG_SETTINGS: return search.empty() ? "Changes save automatically." : "Results for \"" + search + "\". Back clears the search.";
            default: return std::string();
        }
    }
    void helpPanel(uikit::Painter& p, const Rect& r, int id, bool art) {
        const float s = p.s;
        p.hud.rect(r.x, r.y, r.w, r.h, T::alpha(T::PANEL, 0.92f));
        float y = r.y + 14 * s;
        if (art) {
            // the panel names what is pointed at, never the current match by mistake
            int game = 0, pvp = 0;
            const bool setup = page == PG_PLAY || page == PG_MULTI;
            const matchset::Config& rules = g.matchApplied;
            if (rowMode(id, game, pvp)) { guidePanel(p, r, id, g.mapIndex, modeGuideText(game, pvp, modeMapFor(g.mapIndex, game, pvp), page == PG_QUICK ? nullptr : &rules)); return; }
            if (setup && id == RID_MODE) {
                const int row = g.gameMode == MODE_DEATHMATCH ? 500 + g.pvpSel : RID_MODE0 + g.gameMode;
                guidePanel(p, r, row, g.mapIndex, modeGuideText(g.gameMode, g.pvpSel, g.mapIndex, &rules));
                return;
            }
            const bool mapRow = (id >= RID_MAP0 && id < RID_MAP0 + mapDefCount()) || (id >= RID_QMAP0 && id < RID_QMAP0 + mapDefCount());
            const int map = menuArtworkMap(id, g.mapIndex);
            if (mapRow || (setup && id == RID_MAP)) { guidePanel(p, r, id, map, mapGuideText(map)); return; }
            const float h = std::min(r.h * 0.42f, (r.w - 28 * s) * 9 / 16);
            rowArt(p.hud, id, g.mapIndex, r.x + 14 * s, y, r.w - 28 * s, h);
            y += h + 14 * s;
            if (page != PG_MAIN && page != PG_NETWORK && page != PG_QUICK) {
                p.text(r.x + 14 * s, y, T::TYPE_HEADING, T::INK, mapDisplayName(map), r.w - 28 * s); y += 36 * s;
                p.text(r.x + 14 * s, y, T::TYPE_LABEL, T::AMBER, std::string("MODE: ") + modeName(g.gameMode, g.pvpSel), r.w - 28 * s); y += 26 * s;
                const std::string limits = g.gameMode == MODE_DEATHMATCH ? matchLimits(g.pvpSel, g.mapIndex, rules) : std::string();
                if (!limits.empty()) { p.text(r.x + 14 * s, y, T::TYPE_LABEL, T::AMBER, limits, r.w - 28 * s); y += 26 * s; }
                y += 8 * s;
            }
        }
        if (id && !(id >= RID_NAV0 && id < SC_ADDR)) {
            // the help may be for the pointed-at row, not the focused one: name it
            if (page == PG_SETTINGS) for (const Control& c : shown) if (c.action == id) { p.text(r.x + 14 * s, y, T::TYPE_HEADING, T::INK, c.label, r.w - 28 * s); y += 36 * s; break; }
            y += p.wrapped({r.x + 14 * s, y, r.w - 28 * s, r.bottom() - y - 10 * s}, T::TYPE_BODY, T::DIM, g.menuHelp(id));
        }
        if (page == PG_SETTINGS && g.mu.tab == 5 && y + 150 * s < r.bottom()) {
            p.hud.rect(r.x + 14 * s, y + 20 * s, r.w - 28 * s, 120 * s, Vec4(0.07f, 0.10f, 0.085f, 1));
            g.drawCrosshair(r.x + r.w * 0.5f, y + 80 * s, 9 * s, 13 * s, 1, 0.9f);
        }
    }

    void paint(uikit::Painter& p) override {
        const float s = p.s, W = p.W, H = p.H, m = 48 * s;
        p.hud.rect(0, 0, W, H, T::alpha(T::BACKGROUND, pause ? 0.97f : 0.92f));
        const float bar = barHeight(), b = menuUiScale(W, H);
        p.hud.rect(0, 0, W, bar, Vec4(0.014f, 0.021f, 0.024f, 1));
        p.hud.rect(32 * b, 17 * b, 3 * b, 24 * b, T::AMBER);
        p.hud.text(p.body, 46 * b, 18 * b, 0.64f * b, T::INK, "BREACH");
        p.text(m + p.dx, bar + 20 * s, T::TYPE_TITLE, T::INK, title(), W - 2 * m, true);
        p.text(m + p.dx, bar + 74 * s, T::TYPE_LABEL, T::DIM, subtitle(), W - 2 * m);
        const int id = describedAction();
        const auto side = [&](float x) { return Rect{x + p.dx, top(), W - x - m, bottom() - top()}; };
        switch (page) {
            case PG_MAIN: case PG_NETWORK: helpPanel(p, side(std::min(640 * s, W * 0.46f) + m + 28 * s), id, true); break;
            case PG_MODES: case PG_MAPS: helpPanel(p, side(W * 0.68f + 24 * s), id ? id : preview, true); break;
            case PG_PLAY: helpPanel(p, side(W * 0.54f), id, true); break;
            case PG_MULTI: paintRoster(p, id); break;
            case PG_SETTINGS: helpPanel(p, side(std::min(W * 0.70f, m + 334 * s + 900 * s) + 28 * s), id, false); break;
            case PG_QUICK:
                p.text(m + p.dx, top(), T::TYPE_LABEL, T::AMBER, "MODES");
                p.text(m + (W * 0.70f - m - 24 * s) * 0.5f + 24 * s + p.dx, top(), T::TYPE_LABEL, T::AMBER, "MAPS");
                helpPanel(p, side(W * 0.70f + 24 * s), id, true);
                break;
            case PG_OPERATORS: p.text(m + p.dx, bottom() - 40 * s, T::TYPE_BODY, T::DIM, id >= RID_OPERATOR0 ? g.menuHelp(id) : std::string(), W - 2 * m); break;
            case PG_PROFILE: paintProfile(p); break;
            case PG_LOBBY: paintBrowser(p); break;
        }
        if (g.menuNoticeT > 0 && !g.menuNotice.empty()) p.text(W * 0.54f, bar + 36 * s, T::TYPE_LABEL, T::AMBER, g.menuNotice, W * 0.46f - m);   // beside the title: the bottom edge holds buttons and prompts
    }

    void paintRoster(uikit::Painter& p, int id) {
        const float s = p.s, x = p.W * 0.54f + p.dx, w = p.W - p.W * 0.54f - 48 * s, rh = 40 * s;
        p.hud.rect(x - 8 * s, top(), w + 16 * s, rosterBottom() - top(), T::alpha(T::PANEL, 0.92f));
        const float cols[] = {0, 0.11f, 0.38f, 0.47f, 0.63f, 0.71f};
        const char* heads[] = {"TEAM", "PLAYER", "LVL", "OPERATOR", "PING", "READY"};
        const float tableW = g.net.isHost() ? w - 190 * s : w;
        for (int i = 0; i < 6; i++) p.text(x + tableW * cols[i], top() + 8 * s, T::TYPE_CAPTION, T::DIM, heads[i]);
        const bool teams = g.net.active() && !g.net.coop() && !(g.gameMode == MODE_DEATHMATCH && pvpIndividualMode(g.pvpSel));
        const auto palette = T::palette(g_set.colorblind);
        int i = 0;
        auto line = [&](int team, const std::string& name, int level, int skin, int ping, const char* readyText) {
            const float y = top() + 34 * s + i++ * rh + 7 * s;
            if (y + rh > rosterBottom()) return;
            const float cw = tableW * 0.26f;
            p.text(x, y, T::TYPE_LABEL, !teams ? T::DIM : team == 1 ? palette.enemy : palette.friendly, teams ? pvpTeamName(team == 1 ? 1 : 0, g.pvpSel) : "-", tableW * 0.10f);
            p.text(x + tableW * cols[1], y, T::TYPE_LABEL, T::INK, name, cw);
            p.text(x + tableW * cols[2], y, T::TYPE_LABEL, T::INK, std::to_string(level));
            p.text(x + tableW * cols[3], y, T::TYPE_LABEL, T::INK, skinName(skin), tableW * 0.15f);
            p.text(x + tableW * cols[4], y, T::TYPE_LABEL, T::DIM, ping < 0 ? std::string("-") : std::to_string(ping));
            p.text(x + tableW * cols[5], y, T::TYPE_LABEL, T::GREEN, readyText);
        };
        for (const auto& q : g.net.players())
            line(q.team, q.name + (q.local ? " (YOU)" : ""), q.level, q.skin, q.ping,
                 g.net.isHost() ? (playerReady(q.id) ? "YES" : "-") : q.local ? (ready ? "YES" : "-") : "");
        if (!i) line(g.net.preferredTeam(), g.playerName + " (YOU)", g_prof.level(), g_set.skin, -1, "-");
        std::string status = g.net.isHost() ? "YOU ARE HOST" : g.net.active() ? "WAITING FOR HOST" : "LOBBY NOT OPEN";
        if (g.net.active() && !g.net.isHost() && g.net.repLobby.total) status += "  /  " + std::to_string(g.net.repLobby.ready) + " OF " + std::to_string(g.net.repLobby.total) + " READY";
        if (g.gameMode == MODE_DEATHMATCH && g.pvpSel != PVP_HUNT) status += "  /  AI BOTS: " + std::to_string(g.pvpBotCount);
        const float sx = g.net.active() ? 404 * s : 212 * s;
        p.text(x + sx, rosterBottom() + 18 * s, T::TYPE_LABEL, T::AMBER, status, w - sx);
        helpPanel(p, {x - 8 * s, rosterBottom() + 58 * s, w + 16 * s, bottom() - rosterBottom() - 58 * s}, id, false);
    }

    void paintProfile(uikit::Painter& p) {
        const float s = p.s, x = 48 * s + 264 * s + p.dx;
        Profile& q = g_prof;
        if (g.prt.uiTab == 0) {
            const int lv = q.level();
            char b[160];
            snprintf(b, sizeof b, "LEVEL %d   %s", lv, titleName(q.title));
            p.text(x, top(), T::TYPE_TITLE, T::INK, b, 0, true);
            drawEmblem(p.hud, q.emblem, p.W - 130 * s, top() + 60 * s, 40 * s, T::AMBER);
            const float bw = 760 * s, by = top() + 58 * s;
            p.hud.rect(x, by, bw, 16 * s, T::PANEL);
            p.hud.rect(x, by, bw * levelProgress(q.xp), 16 * s, T::AMBER);
            if (lv < MAX_LEVEL) snprintf(b, sizeof b, "%ld / %ld XP TO LEVEL %d", q.xp - xpForLevel(lv), xpForLevel(lv + 1) - xpForLevel(lv), lv + 1);
            else snprintf(b, sizeof b, "MAX LEVEL   %ld XP", q.xp);
            p.text(x, by + 22 * s, T::TYPE_LABEL, T::DIM, b);
            const long mins = q.playSec / 60;
            snprintf(b, sizeof b, "KILLS %d     HEADSHOTS %d (%d%%)     DEATHS %d", q.kills, q.headshots, q.kills ? 100 * q.headshots / q.kills : 0, q.deaths);
            p.text(x, by + 58 * s, T::TYPE_BODY, T::INK, b);
            snprintf(b, sizeof b, "WAVES %d     OBJECTIVES %d     MATCHES %d (WON %d)     TIME %ldH %02ldM", q.waves, q.objectives, q.matches, q.wins, mins / 60, mins % 60);
            p.text(x, by + 86 * s, T::TYPE_BODY, T::INK, b);
            float y = by + 134 * s;
            for (int pass = 0; pass < 2; pass++) {
                ChallengeDef c[3];
                if (pass == 0) dailyChallenges(q.dayStamp, c); else weeklyChallenges(q.weekStamp, c);
                p.text(x, y, T::TYPE_LABEL, T::AMBER, pass == 0 ? "DAILY CHALLENGES" : "WEEKLY CHALLENGES"); y += 30 * s;
                for (int i = 0; i < 3; i++) {
                    const int done = pass == 0 ? q.dprog[i] : q.wprog[i];
                    const bool complete = pass == 0 ? q.ddone[i] : q.wdone[i];
                    snprintf(b, sizeof b, "%s   %d/%d   +%d XP", challengeText(c[i]).c_str(), done, c[i].target, c[i].reward);
                    p.text(x, y, T::TYPE_LABEL, complete ? T::GREEN : T::INK, b, 540 * s);
                    p.hud.rect(x + 560 * s, y + 5 * s, 200 * s, 8 * s, T::PANEL);
                    p.hud.rect(x + 560 * s, y + 5 * s, 200 * s * clampf((float)done / std::max(1, c[i].target), 0, 1), 8 * s, complete ? T::GREEN : T::AMBER);
                    y += 28 * s;
                }
                y += 12 * s;
            }
        } else if (g.prt.uiTab == 1) {
            const int w = clampInt(g.prt.uiWeapon, 0, MODERN_WEAPON_COUNT - 1);
            const float ux = x + 450 * s;
            float y = top();
            p.text(ux, y, T::TYPE_HEADING, T::INK, WEAPONS[w].name); y += 40 * s;
            p.text(ux, y, T::TYPE_BODY, T::AMBER, "WEAPON XP " + std::to_string(q.wxp[w])); y += 34 * s;
            auto item = [&](float at, float& cy, const std::string& name, const std::string& need, bool ok) {
                p.text(at, cy, T::TYPE_LABEL, ok ? T::GREEN : T::DIM, name, 230 * s);
                p.text(at + 240 * s, cy, T::TYPE_LABEL, ok ? T::GREEN : T::DIM, ok ? "UNLOCKED" : need);
                cy += 24 * s;
            };
            auto xp = [](long n) { return std::to_string(n) + " XP"; };
            static const char* OPTICS[OPT_COUNT] = {"IRON SIGHTS", "RED DOT", "ACOG 3X", "SCOPE"};
            item(ux, y, "FOREGRIP", xp(attXpNeeded(ATT_GRIP, 0)), attUnlocked(q, w, ATT_GRIP, 0));
            item(ux, y, "SUPPRESSOR", xp(attXpNeeded(ATT_SUPP, 0)), attUnlocked(q, w, ATT_SUPP, 0));
            for (int o = 1; o < OPT_COUNT; o++) item(ux, y, OPTICS[o], xp(attXpNeeded(ATT_OPTIC, o)), attUnlocked(q, w, ATT_OPTIC, o));
            for (int c = 1; c <= 9; c++) item(ux, y, std::string("CAMO ") + camoName(c), xp(camoXpNeeded(c)), camoUnlocked(q, w, c));
            const float lx = ux + 380 * s;
            float ly = top();
            p.text(lx, ly, T::TYPE_LABEL, T::AMBER, "PLAYER LEVEL UNLOCKS"); ly += 30 * s;
            auto level = [&](const std::string& name, int lv) { if (ly + 24 * s < bottom()) item(lx, ly, name, "LEVEL " + std::to_string(lv), q.level() >= lv); };
            for (int i = 1; i < EMBLEM_COUNT; i++) level(std::string("EMBLEM ") + emblemName(i), emblemLevel(i));
            for (int i = 1; i < TITLE_COUNT; i++) level(std::string("TITLE ") + titleName(i), titleLevel(i));
            for (int i = 0; i < CHARM_COUNT; i++) level(std::string("CHARM ") + charmName(i), charmLevel(i));
            level("CAMO GOLD", camoLevelNeeded(10));
            level("CAMO DIAMOND", camoLevelNeeded(11));
        } else {
            const int em = g.prt.browse[3];
            p.hud.rect(x, top() + 130 * s, 280 * s, 190 * s, T::PANEL);
            drawEmblem(p.hud, em, x + 140 * s, top() + 225 * s, 50 * s, emblemUnlocked(q, em) ? T::AMBER : T::DIM);
            p.text(x, top() + 336 * s, T::TYPE_LABEL, T::DIM, "Left / right browses, Enter equips. Weapon skins and charms are set in Loadouts.");
        }
    }

    void paintBrowser(uikit::Painter& p) {
        const float s = p.s, m = 48 * s;
        if (g.lobbyPwOpen) return;
        if (connecting()) { p.text(m, top(), T::TYPE_HEADING, T::AMBER, "CONNECTING..."); return; }
        if (servers().empty()) {
            const float y = top() + 80 * s;
            p.text(m, y, T::TYPE_HEADING, T::INK, "NO MATCHES FOUND YET");
            p.text(m, y + 46 * s, T::TYPE_BODY, T::DIM, "Ask a friend to host on the same network, or enter their address under Direct IP.");
            p.text(m, y + 78 * s, T::TYPE_BODY, T::AMBER, "Still empty? Check that BREACH is allowed through the host's firewall (UDP 25900).");
        }
    }

    bool paintControl(uikit::Painter& p, const Control& c, bool focused) override {
        const float s = p.s;
        const Rect r = {c.rect.x + p.dx, c.rect.y, c.rect.w, c.rect.h};
        if (c.action == SC_PASSWORD) {   // never show the password
            p.text(r.x + 16 * s, r.y + 16 * s, T::TYPE_BODY, focused ? T::ON_AMBER : T::INK, c.label);
            const std::string& value = focused && state.editing ? state.editText : c.text;
            p.text(r.x + r.w * 0.5f, r.y + 16 * s, T::TYPE_BODY, focused ? T::ON_AMBER : T::INK, std::string(value.size(), '*') + (focused && state.editing ? "_" : ""));
            return true;
        }
        if (c.kind != uikit::CARD) return false;
        const float in = 4 * s;
        if (c.action == SC_SERVER) {
            const auto list = servers();
            if (c.value >= (int)list.size()) return true;
            const LobbyHost& h = list[c.value];
            std::string why;
            const bool ok = lobbyJoinable(h, &why);
            const float art = (r.h - 2 * in) * 1.78f, tx = r.x + art + 20 * s, w = r.w - art - 30 * s;
            menuArt(p.hud, h.haveInfo ? h.info.mapId : -1, r.x + in, r.y + in, art, r.h - 2 * in);
            if (c.selected) p.hud.rect(r.x, r.y, in, r.h, T::GREEN);
            if (!h.haveInfo) {
                p.text(tx, r.y + 16 * s, T::TYPE_BODY, T::INK, h.key(), w);
                p.text(tx, r.y + 48 * s, T::TYPE_LABEL, T::RED, why, w);
                return true;
            }
            const LobbyInfo& i = h.info;
            p.text(tx, r.y + 16 * s, T::TYPE_BODY, T::INK, i.name + ((i.flags & LF_LOCKED) ? "  [LOCKED]" : ""), w * 0.34f);
            p.text(tx + w * 0.36f, r.y + 16 * s, T::TYPE_BODY, T::INK, std::string(LOBBY_MODE_NAMES[clampInt(i.mode, 0, LM_COUNT - 1)]) + " / " + i.mapName, w * 0.42f);
            p.text(tx + w * 0.80f, r.y + 16 * s, T::TYPE_BODY, i.players >= i.maxPlayers ? T::RED : T::INK, std::to_string(i.players) + "/" + std::to_string(i.maxPlayers));
            p.text(tx + w * 0.90f, r.y + 16 * s, T::TYPE_BODY, h.ping < 0 ? T::DIM : h.ping < 90 ? T::GREEN : T::AMBER, h.ping < 0 ? std::string("-") : std::to_string(h.ping) + " MS");
            std::string detail = why;
            if (ok) {
                detail = std::string(DIFF_NAMES[clampInt(i.diff, 0, DIFF_COUNT - 1)]) + "  /  " + lobbyStatus(h) + "  /  ";
                for (size_t n = 0; n < i.names.size(); n++) detail += (n ? ", " : "") + i.names[n];
            }
            p.text(tx, r.y + 50 * s, T::TYPE_LABEL, ok ? T::DIM : T::RED, detail, w);
            return true;
        }
        const float labelH = 34 * s;
        const Rect art = {r.x + in, r.y + in, r.w - 2 * in, r.h - 2 * in - labelH};
        if (c.action >= RID_OPERATOR0 && c.action < RID_OPERATOR0 + SKIN_COUNT) operatorPortrait(p.hud, c.action - RID_OPERATOR0, art);
        else {
            rowArt(p.hud, c.action, g.mapIndex, art.x, art.y, art.w, art.h);
            modeObjective(p.hud, c.action, r.right() - 46 * s, r.y + 10 * s, 36 * s);
        }
        if (c.selected) {
            p.hud.rect(art.x, art.bottom() - 4 * s, art.w, 4 * s, T::GREEN);
            p.hud.rect(art.x, art.y, 100 * s, 26 * s, T::GREEN);
            p.text(art.x + 8 * s, art.y + 4 * s, T::TYPE_LABEL, T::ON_AMBER, "SELECTED");
        }
        p.text(r.x + 12 * s, r.bottom() - labelH + 6 * s, T::TYPE_BODY, T::INK, c.detail.empty() ? c.label : c.label + "  /  " + c.detail, r.w - 24 * s);
        return true;
    }
};

// ---- Game glue ------------------------------------------------------------------------------------------------------
namespace {
MenuScreen* topScreen(const std::shared_ptr<uikit::Stack>& stack) { return stack ? static_cast<MenuScreen*>(stack->top()) : nullptr; }
}

void Game::menuSync(bool pauseCtx) {
    if (!screens) screens = std::make_shared<uikit::Stack>();
    auto push = [&](int page) { screens->push(std::unique_ptr<uikit::Screen>(new MenuScreen(*this, page, pauseCtx))); };
    if (pauseCtx) {
        if (!topScreen(screens) || !topScreen(screens)->pause) { screens->clear(); push(PG_SETTINGS); }
        return;
    }
    if (topScreen(screens) && topScreen(screens)->pause) screens->clear();
    if (screens->empty()) push(PG_MAIN);
    if (mu.page == PG_ARSENAL || topScreen(screens)->page == mu.page) return;
    bool below = false;
    for (const auto& s : screens->pages()) below = below || static_cast<MenuScreen*>(s.get())->page == mu.page;
    if (below) while (topScreen(screens)->page != mu.page) screens->pop();
    else push(mu.page);
}

void Game::menuOpenPicker(int page) {
    menuSync(false);
    mu.page = page;
    mu.capturing = false;
    screens->push(std::unique_ptr<uikit::Screen>(new MenuScreen(*this, page, false)));
}

void Game::menuPicked(int returnPage) {
    menuSync(false);
    const int n = screens->depth();
    if (n >= 2 && static_cast<MenuScreen*>(screens->pages()[n - 2].get())->page == returnPage) { screens->pop(); mu.page = returnPage; }
    else menuGo(returnPage);
}

void Game::menuBack() {
    menuSync(false);
    const int from = mu.page;
    if (from == PG_LOBBY) lobby.close();
    if (from == PG_LOBBY || from == PG_MULTI) { net.leave(); netChoice = 0; netAutoDeploy = false; }
    if (screens->depth() > 1) screens->pop();
    if (from == PG_MULTI && screens->depth() > 1 && topScreen(screens)->page == PG_LOBBY) screens->pop();
    mu.page = topScreen(screens)->page;
    mu.capturing = false;
}

void Game::menuSection(int section) {
    if (prog::g_profDirty) prog::profileSave();
    menuSaveSettings();
    lobby.close();
    if (net.active()) net.leave();
    netChoice = 0; netAutoDeploy = false;
    mu.page = PG_MAIN;
    menuSync(false);
    switch (section) {
        case 1: menuGo(PG_NETWORK); break;
        case 2: armoryOpen(PG_MAIN); break;
        case 3: menuGo(PG_OPERATORS); break;
        case 4: prt.uiTab = 0; menuGo(PG_PROFILE); break;
        case 5: menuGo(PG_SETTINGS); break;
    }
}

bool Game::menuFocus(int rowId) {
    menuSync(pauseMenuOpen());
    MenuScreen* screen = topScreen(screens);
    screen->state.focus(rowId);
    uikit::Frame frame;
    screen->build(frame, (float)width, (float)height);
    return uikit::findControl(frame.controls, rowId, 0) >= 0;
}

void Game::menuScreensFrame(float dt, bool pauseCtx) {
    menuSync(pauseCtx);
    MenuScreen* screen = topScreen(screens);
    if (screen->page == PG_LOBBY) {
        if (!lobby.isOpen()) lobby.open(LOBBY_PORT);
        lobby.update(lobbyClock());
        if (g_netNeedPassword && !lobbyPwOpen && !screen->connecting()) {   // the host answered AUTH and we had no password
            g_netNeedPassword = false; lobbyPwOpen = true; lobbyPwText.clear(); screen->state.focus(SC_PASSWORD);
        }
    }
    if (screen->page == PG_PROFILE) prog::rollover(prog::g_prof, prog::todayDay());

    uikit::Input in = uikit::gatherInput(keys, pressed, clicked, mu.mx, mu.my, mu.wheel, dt, (float)width, (float)height);
    mu.wheel = 0;
    if (!screen->state.editing && !screen->state.dialog.open) {
        const int wasd[4][2] = {{'W', VK_UP}, {'S', VK_DOWN}, {'A', VK_LEFT}, {'D', VK_RIGHT}};
        for (auto& k : wasd) in.pressed[k[1]] = in.pressed[k[1]] || pressed[k[0]];
        // Page Up / Down move through a long list (the toolkit would otherwise switch tabs)
        const int jump = in.pressed[VK_NEXT] ? 8 : in.pressed[VK_PRIOR] ? -8 : 0;
        in.pressed[VK_NEXT] = in.pressed[VK_PRIOR] = false;
        uikit::Frame frame;
        screen->build(frame, (float)width, (float)height);
        const int at = uikit::findControl(frame.controls, screen->state.focusAction, screen->state.focusValue);
        if (jump && at >= 0 && frame.controls[at].region >= 0) {
            int to = at;
            for (int i = at + (jump > 0 ? 1 : -1), n = std::abs(jump); n > 0 && i >= 0 && i < (int)frame.controls.size(); i += jump > 0 ? 1 : -1)
                if (frame.controls[i].region == frame.controls[at].region) { to = i; n--; }
            screen->state.focus(frame.controls[to].action, frame.controls[to].value);
        }
        // a held left / right keeps a slider moving
        const bool left = keys[VK_LEFT] || keys['A'], right = keys[VK_RIGHT] || keys['D'];
        if (at >= 0 && frame.controls[at].kind == uikit::SLIDER && left != right && !in.pressed[VK_LEFT] && !in.pressed[VK_RIGHT]) {
            if ((mu.repT -= dt) <= 0) { in.pressed[left ? VK_LEFT : VK_RIGHT] = true; mu.repT = 0.045f; }
        } else mu.repT = 0.35f;
    }
    const uikit::Event e = screens->update(in);
    uikit::playCue(audio, e.cue, mute);
    // persist once the user stopped dragging / holding (so a held slider writes the file once)
    if (!keys[VK_LBUTTON] && !keys[VK_LEFT] && !keys[VK_RIGHT] && !keys['A'] && !keys['D']) menuSaveSettings();
}

void Game::menuScreensDraw(bool pauseCtx) {
    menuSync(pauseCtx);
    uikit::Painter painter(hud, fontSmall, fontBig, (float)width, (float)height);
    uikit::paintStack(painter, *screens);
}
