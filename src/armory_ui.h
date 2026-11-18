#pragma once
#include "armory.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace armory {
// UI categories intentionally put launcher equipment beside tactical grenades.
enum UiCategory { UI_ALL = -1, UI_AR, UI_SMG, UI_SHOTGUN, UI_SNIPER, UI_LMG, UI_SECONDARY, UI_MELEE, UI_TACTICAL };
enum UiFilter { FILTER_ALL, FILTER_OWNED, FILTER_LOCKED };
enum UiScreen { COLLECTION, GUNSMITH, LOADOUT_OVERVIEW, LOADOUT_MANAGE };
enum UiAction { A_NONE, A_BACK, A_CATEGORY, A_FILTER, A_WEAPON, A_EQUIPMENT, A_KNIFE,
    A_OPEN, A_PRIMARY, A_SECONDARY, A_SLOT, A_TAB, A_COSMETIC_KIND, A_CANDIDATE, A_APPLY,
    A_CARD_PAGE, A_OPTION_PAGE, A_LOADOUT, A_LOADOUT_PAGE, A_CREATE, A_RENAME, A_DUPLICATE,
    A_DELETE, A_RESET, A_ACTIVATE, A_LEGACY, A_EDIT_PRIMARY, A_EDIT_SECONDARY,
    A_ZOOM, A_ORBIT_RESET, A_CONFIRM, A_CANCEL, A_NAME_KEY, A_NAME_BACKSPACE, A_NAME_SAVE,
    A_SAVE_RETRY, A_PERK, A_WEAPON_KEY, A_SEARCH,
    A_OVERVIEW, A_CHANGE_PRIMARY, A_CHANGE_SECONDARY, A_MANAGE, A_SAVE_BUILD, A_DISCARD, A_BROWSE_GEAR, A_BROWSE_MELEE };
struct UiRect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < right() && py < bottom(); }
};
struct UiControl {
    UiRect rect;
    int action = A_NONE, value = 0;
    std::string label, detail;
    bool enabled = true, selected = false;
};
struct UiState {
    bool initialized = false;
    int returnPage = 0, screen = LOADOUT_OVERVIEW, category = UI_ALL, filter = FILTER_ALL;
    int editSlot = 0;
    int weapon = 0, equipment = -1, loadout = 0, loadoutPage = 0, cardPage = 0;
    int tab = 0, slot = OPTIC, cosmeticKind = 0, optionPage = 0, candidate = 0;
    int focusAction = A_WEAPON, focusValue = 0;
    WeaponConfig draft;
    bool draftChanged = false;
    float yaw = 1.15f, pitch = -.12f, zoom = 1;
    bool dragging = false;
    float dragX = 0, dragY = 0, mouseX = -1, mouseY = -1;
    int wheel = 0;
    bool searching = false;
    std::string search;
    bool renaming = false;
    std::string nameDraft;
    int confirm = A_NONE;
    bool saveFailed = false;
    std::string notice;
    float noticeT = 0;
    void cancelTransient() { searching=false; dragging = false; wheel = 0; renaming = false; nameDraft.clear(); confirm = A_NONE; }
};
struct UiLayout {
    float scale = 1, gap = 10;
    UiRect header, rail, content, details, preview, options, loadouts, tools, help, modal;
    int cardColumns = 2, cardRows = 2, loadoutColumns = 3;
    int cardCapacity() const { return cardColumns * cardRows; }
};
// Pure geometry shared by hit-testing, rendering, and the headless layout checks.
inline UiLayout uiLayout(float width, float height) {
    UiLayout l;
    l.scale = std::max(.5f, std::min(width / 1280.f, height / 720.f));
    float s = l.scale, m = 24*s, g = l.gap = 12*s;
    l.header = {m, 78*s, width-2*m, 66*s};
    l.help = {m, height-29*s, width-2*m, 20*s};
    l.tools = {m, height-70*s, width-2*m, 32*s};
    l.loadouts = {m, height-138*s, width-2*m, 84*s};
    float top = 158*s, bottom = height-88*s;
    float rail = 158*s, details = 284*s;
    l.rail = {m, top, rail, bottom-top};
    l.details = {width-m-details, top, details, bottom-top};
    l.content = {m+rail+g, top, width-2*m-rail-details-2*g, bottom-top};
    l.preview = {l.content.x, top+48*s, l.content.w, l.content.h*.43f};
    l.options = {l.content.x, l.preview.bottom()+48*s, l.content.w, bottom-l.preview.bottom()-48*s};
    l.cardColumns = l.content.w >= 610*s ? 3 : 2;
    l.cardRows = std::max(1, (int)((l.content.h-86*s)/(108*s)));
    l.loadoutColumns = width >= 1500*s ? 4 : 3;
    l.modal = {width*.5f-300*s, height*.5f-205*s, 600*s, 410*s};
    return l;
}
inline int uiPageCount(int count, int capacity) { return std::max(1, (count+capacity-1)/capacity); }
inline void uiOrbit(UiState& ui, float dx, float dy, float dz = 0) {
    ui.yaw = std::remainder(ui.yaw + dx, 6.283185307f);
    ui.pitch = std::max(-1.15f, std::min(1.15f, ui.pitch + dy));
    ui.zoom = std::max(.65f, std::min(1.65f, ui.zoom + dz));
}
// Directional navigation uses visual positions, including disabled items so restrictions remain inspectable.
inline int uiNavigate(const std::vector<UiControl>& controls, int current, int dx, int dy) {
    if (controls.empty()) return -1;
    if (current < 0 || current >= (int)controls.size()) return 0;
    auto center = [](const UiRect& r, bool x) { return x ? r.x+r.w*.5f : r.y+r.h*.5f; };
    float best = 1e30f;
    int found = current;
    const auto& from = controls[current].rect;
    for (int i=0; i<(int)controls.size(); ++i) {
        if (i==current) continue;
        float x = center(controls[i].rect,true)-center(from,true), y = center(controls[i].rect,false)-center(from,false);
        float along = dx ? x*dx : y*dy, across = dx ? std::fabs(y) : std::fabs(x);
        if (along <= .5f) continue;
        float score = along + across*3.f + across*across/std::max(1.f,along);
        if (score < best) { best=score; found=i; }
    }
    return found;
}
std::vector<int> uiWeaponList(const UiState&, const Inventory&);
std::vector<UiControl> uiControls(const UiState&, const prog::Profile&, const UiLayout&, int operatorId);
WeaponConfig uiPreviewConfig(const UiState&);
} // namespace armory

int runArmoryUiTests();
