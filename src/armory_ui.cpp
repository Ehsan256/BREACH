#include "game.h"
#include "armory_ui.h"
#include "armory_preview.h"
#include "menu_layout.h"
#include "menu_navigation.h"
#include "pad.h"
#include "ui/ui_widgets.h"
#include <algorithm>
#include <cstdio>

// Weapon art lives in Game's private icon sheet and preview renderer.
struct ClassUiAccess {
    static void icon(Game& g, HUD& hud, int weapon, uikit::Rect r, float alpha = 1) {
        g.bakeWeaponIcons();
        if (!g.texWeaponIcon || weapon < 0 || weapon >= WEAPON_COUNT) return;
        const float h = std::min(r.h, r.w * .5f), w = h * 2;
        hud.setTextureRGBA(g.texWeaponIcon);
        hud.rectTex(r.x + (r.w - w) * .5f, r.y + (r.h - h) * .5f, w, h, g.weaponIconUV[weapon][0], g.weaponIconUV[weapon][1],
                    g.weaponIconUV[weapon][2], g.weaponIconUV[weapon][3], Vec4(1, 1, 1, alpha));
        hud.setTexture(hud.whiteTex);
    }
    // The gun as built, camo and attachments included; the stock picture stands in until its own is drawn.
    static void gun(Game& g, HUD& hud, const armory::WeaponConfig& config, uikit::Rect r, float alpha = 1) {
        const GLuint tex = armoryThumbnail(g, hud, config);
        if (!tex) { icon(g, hud, config.weapon, r, alpha); return; }
        const float h = std::min(r.h, r.w * .5f), w = h * 2;
        hud.setTextureRGBA(tex);
        hud.rectTex(r.x + (r.w - w) * .5f, r.y + (r.h - h) * .5f, w, h, 0, 0, 1, 1, Vec4(1, 1, 1, alpha));
        hud.setTexture(hud.whiteTex);
    }
    static bool preview(Game& g, HUD& hud, const armory::WeaponConfig& config, const armory::UiState& u, uikit::Rect r) {
        hud.flush();
        const GLuint tex = armoryPreviewTexture(g, config, u.yaw, u.pitch, u.zoom, int(r.w), int(r.h));
        if (!tex) return false;
        hud.setTextureRGBA(tex);
        hud.rectTex(r.x, r.y, r.w, r.h, 0, 1, 1, 0, Vec4(1, 1, 1, 1));
        hud.setTexture(hud.whiteTex);
        return true;
    }
};

namespace armory {
using uikit::Control;
using uikit::Event;
using uikit::Frame;
using uikit::Painter;
using uikit::Rect;
using namespace uitheme;

loadout::Slot classPolicySlot(int s) {
    if (s <= CS_GUN4) return loadout::SLOT_GUNS;
    if (s <= CS_FIELD) return loadout::Slot(loadout::SLOT_MELEE + s - CS_MELEE);
    return s < CS_STREAK1 ? loadout::SLOT_PERKS : loadout::SLOT_STREAKS;
}
const char* streakName(int id) {
    static const char* names[SS_COUNT] = {"NONE", "UAV", "CARE PACKAGE", "SENTRY GUN", "AIR SUPPORT", "C130 GUNSHIP", "COUNTER-UAV"};
    return id >= 0 && id < SS_COUNT ? names[id] : names[0];
}
const char* streakAbout(int id) {
    static const char* text[SS_COUNT] = {"", "Your team sees every enemy on the radar for a while.", "Calls in a crate with ammo, health or another streak.",
        "A turret that watches the spot you place it on.", "Jets strike the area you mark.", "You take the guns of a C130 circling the map.", "Blinds the enemy team's radar."};
    return id >= 0 && id < SS_COUNT ? text[id] : "";
}
const char* equipmentAbout(int id) {
    switch (id) {
        case GT_FRAG: return "Explosive grenade. Hold to cook it before the throw.";
        case GT_FLASH: return "Blinds everyone looking at it.";
        case GT_SMOKE: return "A thick cloud that hides movement.";
        case GT_SHOCK: return "Damages and stuns whoever is close to it.";
        case GT_EMP: return "A wide electric pulse with light damage.";
        case GT_DRONE: return "Fly a small camera over the map.";
        case GT_SENTRY: return "Place an automatic turret.";
        case GT_DSHK: return "Set up a heavy machine gun and man it.";
        case GT_ANTIAIR: return "A launcher for enemy aircraft.";
        case GT_DECOY: return "A hologram of you that draws fire.";
        case GT_STIM: return "Heals you and speeds you up for 8 seconds.";
        case GT_AMMO_CRATE: return "Drops a crate that refills ammunition.";
        default: return "";
    }
}
std::vector<int> classIds(const Inventory& inv) {
    std::vector<int> out;
    for (int i = 0; i < (int)inv.loadouts.size(); ++i) out.push_back(i);
    for (int i = 0; i < PRESET_COUNT; ++i) out.push_back(PRESET_BASE + i);
    return out;
}
const Loadout* classById(const Inventory& inv, int id) {
    if (id >= PRESET_BASE) return id < PRESET_BASE + PRESET_COUNT ? &presetLoadout(id - PRESET_BASE) : nullptr;
    return id >= 0 && id < (int)inv.loadouts.size() ? &inv.loadouts[id] : nullptr;
}

int ClassContext::view() const { return classById(profile->inventory, profile->inventory.active) ? profile->inventory.active : 0; }
const Loadout& ClassContext::viewed() const {
    static const Loadout fallback;
    const Loadout* l = classById(profile->inventory, view());
    return l ? *l : fallback;
}
ClassContext::Snapshot ClassContext::snapshot() const { return {profile->inventory.loadouts, profile->inventory.active, profile->weaponKeys}; }
bool ClassContext::save() {
    prog::g_profDirty = true;
    if (prog::g_profReadOnly || profile->storageReadOnly) {
        ui->saveFailed = true;
        ui->note("PROFILE IS READ-ONLY - CHANGES ARE NOT SAVED");
        return false;
    }
    if (!prog::saveTo(*profile, prog::profilePath())) {
        ui->saveFailed = true;
        ui->note("SAVE FAILED - CHECK THE PROFILE FOLDER, THEN RETRY SAVE");
        return false;
    }
    prog::g_profDirty = false;
    ui->saveFailed = false;
    ui->note("SAVED");
    return true;
}
bool ClassContext::edit(const std::function<void()>& change) {
    const Snapshot before = snapshot();
    const std::string was = prog::serialize(*profile);
    change();
    if (prog::serialize(*profile) == was) return false;
    if (!classById(profile->inventory, profile->inventory.active)) profile->inventory.active = 0;   // the class being edited is the one played
    history.push_back(before);
    if (history.size() > 32) history.erase(history.begin());
    save();
    if (changed) changed();
    return true;
}
bool ClassContext::undo() {
    if (history.empty()) return false;
    const Snapshot s = history.back();
    history.pop_back();
    profile->inventory.loadouts = s.loadouts;
    profile->inventory.active = s.active;
    profile->weaponKeys = s.keys;
    save();
    if (changed) changed();
    return true;
}

namespace {

const Vec4 GUN_PLATE(1, 1, 1, .13f);     // lifts black guns off the dark cards
const char* typeName(int category) {
    static const char* names[CATEGORY_COUNT] = {"ASSAULT RIFLE", "SMG", "LMG", "SNIPER", "SHOTGUN", "PISTOL", "LAUNCHER", "MELEE"};
    return category >= 0 && category < CATEGORY_COUNT ? names[category] : "";
}
int gunType(int w) { const auto* m = weaponMeta(w); return m ? int(m->category) : -1; }
// Why the operator cannot carry the gun; empty when they can.
std::string restriction(int w, int op) {
    const auto* m = weaponMeta(w);
    if (!m) return "UNKNOWN WEAPON";
    if (m->collection == WORLD_WAR_II) return "WWII FACTION ARSENAL ONLY";
    if (m->collection == EVOLUTION_COLLECTION) return "EVOLUTION RACE ONLY";
    if (m->collection == SIGNATURE && m->operatorId != op) return std::string("REQUIRES ") + skinName(m->operatorId);
    return "";
}
// Why a gun of the class cannot be used right now (operator or mode); empty when it can.
std::string gunProblem(const ClassContext& c, int w) {
    if (const char* mode = c.policy.gunBlocked(w)) return mode;
    return restriction(w, c.op);
}
std::string upper(std::string s) {
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}
std::string partName(int id) {
    const auto* d = attachmentDef(id);
    return d ? d->name : "STOCK";
}
std::string partList(const WeaponConfig& c) {
    std::string out;
    int more = 0;
    for (int slot = 0; slot < SLOT_COUNT; ++slot) if (c.attachments[slot]) {
        if (out.size() > 26) ++more;
        else out += (out.empty() ? "" : " + ") + partName(c.attachments[slot]);
    }
    return out.empty() ? "STOCK BUILD" : more ? out + " + " + std::to_string(more) + " MORE" : out;
}
bool gunCard(int slot) { return slot <= CS_GUN4; }
std::string slotValue(const Loadout& l, int slot) {
    if (gunCard(slot)) return weaponName(l.build[slot].weapon);
    switch (slot) {
        case CS_MELEE: return l.melee ? "KATANA" : "COMBAT KNIFE";
        case CS_LETHAL: return grenadeName(l.lethal);
        case CS_TACTICAL: return grenadeName(l.tactical);
        case CS_FIELD: return grenadeName(l.fieldUpgrade);
        case CS_PERK1: case CS_PERK2: case CS_PERK3: return PERK_NAMES[l.perks[slot - CS_PERK1]];
        default: return streakName(l.streaks[slot - CS_STREAK1]);
    }
}
const char* slotTitle(int slot) {
    static const char* names[CS_COUNT] = {"GUN 1", "GUN 2", "GUN 3", "GUN 4", "MELEE", "LETHAL", "TACTICAL", "FIELD UPGRADE",
        "PERK 1", "PERK 2", "PERK 3", "SCORESTREAK 1", "SCORESTREAK 2", "SCORESTREAK 3"};
    return names[slot];
}

// What one shot deals: every pellet of a shotgun, the blast of a launcher.
float shotDamage(const WeaponConfig& c) {
    const auto& w = WEAPONS[c.weapon];
    if (w.kind == 2) return weaponLauncherProfile(c.weapon).damage;
    return resolve(c).damage * std::max(1, w.pellets);
}
// Attachments and camos this gun can still earn.
int unlocksLeft(const Inventory& inv, int w) {
    int left = 0;
    for (const auto& a : attachmentDefs()) if (compatible(w, a.slot, a.id) && !ownsAttachment(inv, w, a.id)) ++left;
    for (int s = 1; s < 10; ++s) if (!ownsSkin(inv, w, s)) ++left;
    return left;
}

void statLines(Painter& p, const Rect& r, const WeaponConfig& current, const WeaponConfig& candidate) {
    const auto base = resolve(current), next = resolve(candidate);
    const float s = p.s;
    float y = r.y;
    auto line = [&](const char* name, float value, float old, const char* unit, int decimals, bool higherBetter) {
        if (y + 28 * s > r.bottom()) return;
        char text[64];
        snprintf(text, sizeof text, "%.*f%s", decimals, value, unit);
        p.text(r.x, y, TYPE_LABEL, DIM, name, r.w * .46f);
        p.text(r.x + r.w * .48f, y, TYPE_LABEL, INK, text, r.w * .26f);
        if (std::fabs(value - old) > .001f) {
            snprintf(text, sizeof text, "%+.*f", decimals, value - old);
            p.text(r.x + r.w * .76f, y, TYPE_LABEL, (value > old) == higherBetter ? GREEN : RED, text, r.w * .24f);
        }
        y += 28 * s;
    };
    line("DAMAGE PER SHOT", shotDamage(candidate), shotDamage(current), "", 1, true);
    line("FIRE RATE", next.rpm, base.rpm, " RPM", 0, true);
    line("RANGE", next.range, base.range, " M", 0, true);
    line("MAGAZINE", float(next.magazine), float(base.magazine), "", 0, true);
    line("RELOAD", next.reload, base.reload, " S", 2, false);
    line("TIME TO AIM", next.ads * 1000, base.ads * 1000, " MS", 0, false);
    line("RECOIL", next.recoil, base.recoil, " X", 2, false);
    line("MOVE SPEED", next.move, base.move, " X", 2, true);
}

struct ClassScreen : uikit::Screen {
    ClassContext& c;
    Frame last;                      // the controls as last built, for previews in paint()
    explicit ClassScreen(ClassContext& context) : c(context) {}
    virtual Rect previewRect(float, float) const { return {}; }
    int described() const { return state.described(last.controls); }
    void background(Painter& p, const std::string& title, const std::string& sub) {
        p.text(MARGIN * 2 * p.s, 104 * p.s, TYPE_TITLE, INK, title, 360 * p.s, true);
        if (!sub.empty()) p.text(MARGIN * 2 * p.s, 156 * p.s, TYPE_LABEL, AMBER, sub, p.W - 4 * MARGIN * p.s);
    }
    void common(Frame& f, float W, float s) {
        f.add(uikit::BUTTON, CA_BACK, {W - 208 * s, 104 * s, 160 * s, 44 * s}, "BACK");
        Control& u = f.add(uikit::BUTTON, CA_UNDO, {W - 380 * s, 104 * s, 160 * s, 44 * s}, "UNDO");
        u.enabled = !c.history.empty();
        if (c.ui->saveFailed) f.add(uikit::BUTTON, CA_RETRY, {W - 570 * s, 104 * s, 178 * s, 44 * s}, "RETRY SAVE");
        uikit::Shortcut undoKey;
        undoKey.id = CA_UNDO; undoKey.vk = 'Z'; undoKey.pad = 0x4000; undoKey.label = "UNDO";
        f.shortcuts.push_back(undoKey);
    }
    bool commonEvent(uikit::Stack& stack, const Event& e) {
        if (e.type == Event::SHORTCUT && e.action == CA_UNDO) { c.undo(); return true; }
        if (e.type != Event::ACTIVATE) return false;
        if (e.action == CA_UNDO) { c.undo(); return true; }
        if (e.action == CA_RETRY) { c.save(); return true; }
        if (e.action == CA_BACK) {
            if (stack.depth() > 1) stack.pop();
            else c.closeRequested = true;
            return true;
        }
        return false;
    }
    void rewind() { if (!state.regions.empty()) state.regions[0].offset = 0; }
};

// ------------------------------------------------------------------------------------------------- gun picker
// A picture grid of every gun this operator can carry. Type, filter and sort are remembered in the profile, the search
// for the visit. One click (or Enter) puts the gun in the slot; hovering only previews it.
struct GunScreen : ClassScreen {
    int slot, shown;                 // shown: the gun described on the right
    std::string listed;              // the query the grid was last built for
    static constexpr float CARD_H = 176, STAR = 40;
    GunScreen(ClassContext& context, int s) : ClassScreen(context), slot(s) {
        const auto list = options();             // the remembered type or filter may leave the current gun out
        shown = list.empty() || std::find(list.begin(), list.end(), current()) != list.end() ? current() : list.front();
        state.focus(list.empty() ? CA_CLEAR : CA_PICK, list.empty() ? 0 : shown);
    }
    int current() const { return c.viewed().build[slot].weapon; }
    bool favourite(int w) const { const auto& f = c.profile->favouriteGuns; return std::find(f.begin(), f.end(), w) != f.end(); }
    // the grid follows the draft while the search is being typed; cancelling restores the committed text
    std::string query() const { return state.editing && state.focusAction == CA_SEARCH ? state.editText : c.ui->gunSearch; }

    std::vector<int> arsenal() const {   // guns of other operators, factions and modes are never listed
        std::vector<int> out;
        for (const auto& w : weaponDefs()) if (loadoutGun(w.weapon) && eligible(w.weapon, c.op)) out.push_back(w.weapon);
        return out;
    }
    bool passes(int w, int filter) const {
        if (filter == PICK_USABLE) return ownsWeapon(c.profile->inventory, w) && gunProblem(c, w).empty();
        if (filter == PICK_FAVOURITE) return favourite(w);
        return filter != PICK_UNLOCKS || unlocksLeft(c.profile->inventory, w) > 0;
    }
    bool filterUseful(int filter) const {   // a filter that would hide nothing, or everything, is not offered
        if (filter == PICK_ALL || filter == c.profile->gunFilter) return true;
        int in = 0, all = 0;
        for (int w : arsenal()) { ++all; in += passes(w, filter); }
        return in > 0 && in < all;
    }
    std::vector<int> matching(int type) const {
        std::vector<int> out;
        const std::string q = upper(query());
        for (int w : arsenal())
            if ((type < 0 || gunType(w) == type) && passes(w, c.profile->gunFilter) &&
                (upper(weaponName(w)).find(q) != std::string::npos || upper(typeName(gunType(w))).find(q) != std::string::npos)) out.push_back(w);
        return out;
    }
    std::vector<int> options() const {
        auto out = matching(c.profile->gunType);
        const prog::Profile& p = *c.profile;
        auto score = [&](int w) -> float {   // larger comes first
            WeaponConfig stock; stock.weapon = w;
            switch (p.gunSort) {
                case SORT_DAMAGE: return shotDamage(stock);
                case SORT_FIRE_RATE: return WEAPONS[w].rpm;
                case SORT_RANGE: return WEAPONS[w].range;
                case SORT_HANDLING: { const auto r = resolve(stock); return -(r.ads + r.sprintDelay); }
                case SORT_XP: return float(p.wxp[w]);
                case SORT_RECENT: {
                    const auto at = std::find(p.recentGuns.begin(), p.recentGuns.end(), w);
                    return at == p.recentGuns.end() ? -1000.f : -float(at - p.recentGuns.begin());
                }
                case SORT_TYPE: { static const int order[CATEGORY_COUNT] = {0, 1, 4, 3, 2, 5, 6, 7}; return -float(order[gunType(w)]); }
                default: return 0;
            }
        };
        std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
            const float x = score(a), y = score(b);
            return x != y ? x > y : std::string(weaponName(a)) < weaponName(b);
        });
        return out;
    }
    void remember(int& field, int value) {
        field = value;
        rewind();
        prog::g_profDirty = true;
        prog::profileSave();
    }
    Rect previewRect(float W, float H) const override {
        const float s = uiScale(W, H), w = 560 * s;
        return {W - w - MARGIN * 2 * s, 236 * s, w, 280 * s};
    }
    void build(Frame& f, float W, float H) override {
        width = W; height = H;
        const float s = uiScale(W, H), m = MARGIN * 2 * s;
        common(f, W, s);
        const float side = previewRect(W, H).x - 28 * s, listW = side - m;
        // types, each with how many guns the search and filter leave in it
        static const int types[] = {-1, ASSAULT_RIFLE, SMG, SHOTGUN, SNIPER, LMG, PISTOL, LAUNCHER};
        static const char* names[] = {"ALL", "ASSAULT", "SMG", "SHOTGUN", "SNIPER", "LMG", "PISTOL", "LAUNCHER"};
        const float tab = listW / 8;
        for (int i = 0; i < 8; ++i)
            f.add(uikit::TAB, CA_CATEGORY, {m + i * tab, 184 * s, tab - 6 * s, 44 * s},
                  std::string(names[i]) + " " + std::to_string(matching(types[i]).size()), types[i]).selected = c.profile->gunType == types[i];
        const float top = 240 * s;
        Control& find = f.add(uikit::TEXT_FIELD, CA_SEARCH, {m, top, 270 * s, 44 * s}, "SEARCH");
        find.text = c.ui->gunSearch; find.maxLength = 18;
        Control& sort = f.add(uikit::DROPDOWN, CA_SORT, {m + 280 * s, top, 330 * s, 44 * s}, "SORT BY");
        sort.options = {"TYPE", "NAME", "DAMAGE", "FIRE RATE", "RANGE", "HANDLING", "WEAPON XP", "RECENTLY USED"};
        sort.index = c.profile->gunSort;
        static const char* filters[] = {"ALL", "USABLE NOW", "FAVOURITES", "UNLOCKS LEFT"};
        float x = m + 620 * s;
        bool choice = false;
        for (int i = PICK_USABLE; i < PICK_COUNT; ++i) choice |= filterUseful(i);
        for (int i = 0; choice && i < PICK_COUNT; ++i) if (filterUseful(i)) {
            const float w = (i == PICK_ALL ? 66 : 168) * s;
            if (x + w > side) break;
            f.add(uikit::BUTTON, CA_FILTER, {x, top, w, 44 * s}, filters[i], i).selected = c.profile->gunFilter == i;
            x += w + 8 * s;
        }
        uikit::Shortcut key;
        key.id = CA_SEARCH; key.vk = VK_OEM_2; key.pad = 0x8000; key.label = "SEARCH";
        f.shortcuts.push_back(key);
        key.id = CA_FAVOURITE; key.vk = 'F'; key.pad = 0x0020; key.label = "FAVOURITE";
        f.shortcuts.push_back(key);

        const auto list = options();
        const Rect view = {m, top + 56 * s, listW, H - top - 56 * s - 104 * s};
        const int columns = std::max(2, int(listW / (270 * s)));
        const float gap = 10 * s, cw = (view.w - 8 * s - gap * (columns - 1)) / columns, ch = CARD_H * s;
        uikit::ScrollRegion& region = state.region(0, view, ((int)list.size() + columns - 1) / columns * (ch + gap));
        if (listed != query()) { listed = query(); region.offset = 0; }
        for (int i = 0; i < (int)list.size(); ++i) {
            const int id = list[i], held = gunSlot(c.viewed(), id);
            std::string why = gunProblem(c, id);
            if (why.empty() && !ownsWeapon(c.profile->inventory, id)) why = "LOCKED";
            Control& k = f.add(uikit::CARD, CA_PICK, region.place(i % columns * (cw + gap), i / columns * (ch + gap), cw, ch), weaponName(id), id);
            k.region = 0;
            k.selected = true;                       // one click equips
            k.enabled = why.empty();
            k.detail = !why.empty() ? why : held == slot ? "EQUIPPED" : held >= 0 ? std::string("IN ") + slotTitle(held) + " / SWAPS" : "";
        }
        if (list.empty()) f.add(uikit::BUTTON, CA_CLEAR, {m, top + 116 * s, 330 * s, 48 * s}, "SHOW ALL GUNS");
        last = f;
        const int d = described();
        if (d >= 0 && last.controls[d].action == CA_PICK) shown = last.controls[d].value;
    }
    void paint(Painter& p) override {
        background(p, slotTitle(slot), "");
        const float s = p.s;
        p.text(MARGIN * 2 * s + 200 * s, 118 * s, TYPE_BODY, DIM, c.viewed().name + std::string(" / ANY TYPE OF GUN"), 700 * s);
        if (options().empty()) p.text(MARGIN * 2 * s, 316 * s, TYPE_BODY, DIM, "NO GUN MATCHES THIS SEARCH AND FILTER", 640 * s);
        const Rect r = previewRect(p.W, p.H);
        const WeaponConfig now = c.viewed().build[slot];
        const int held = gunSlot(c.viewed(), shown);
        const WeaponConfig candidate = held >= 0 ? c.viewed().build[held] : freshBuild(c, shown);
        p.text(r.x, 186 * s, TYPE_HEADING, INK, weaponName(shown), r.w);
        p.hud.rect(r.x, r.y, r.w, r.h, PANEL);
        p.hud.rect(r.x, r.y, r.w, r.h, GUN_PLATE);
        if (c.game) ClassUiAccess::gun(*c.game, p.hud, candidate, {r.x + 10 * s, r.y + 6 * s, r.w - 20 * s, r.h - 12 * s});
        const Inventory& inv = c.profile->inventory;
        const int left = unlocksLeft(inv, shown);
        std::string line = typeName(gunType(shown));
        if (weaponMeta(shown)->collection == SIGNATURE) line += std::string(" / ") + skinName(weaponMeta(shown)->operatorId) + " SIGNATURE";
        p.text(r.x, r.bottom() + 12 * s, TYPE_LABEL, AMBER, line, r.w);
        p.text(r.x, r.bottom() + 38 * s, TYPE_LABEL, DIM, std::to_string(c.profile->wxp[shown]) + " WEAPON XP / " +
               (left ? std::to_string(left) + " UNLOCKS LEFT" : std::string("EVERYTHING UNLOCKED")), r.w);
        p.text(r.x, r.bottom() + 76 * s, TYPE_CAPTION, DIM, shown == now.weapon ? std::string("EQUIPPED NOW") : std::string("COMPARED WITH ") + weaponName(now.weapon), r.w);
        statLines(p, {r.x, r.bottom() + 102 * s, r.w, p.H - r.bottom() - 102 * s - 90 * s}, now, candidate);
    }
    static Rect star(const Rect& r, float s) { return {r.right() - STAR * s, r.y, STAR * s, STAR * s}; }
    bool paintControl(Painter& p, const Control& k, bool) override {
        if (k.action != CA_PICK) return false;
        const float s = p.s, pad = 12 * s;
        const Rect r = {k.rect.x + p.dx, k.rect.y, k.rect.w, k.rect.h};
        const int held = gunSlot(c.viewed(), k.value);
        p.hud.rect(r.x, r.y, r.w, 96 * s, GUN_PLATE);
        if (c.game) ClassUiAccess::gun(*c.game, p.hud, held >= 0 ? c.viewed().build[held] : freshBuild(c, k.value),
                                       {r.x + pad, r.y + 6 * s, r.w - 2 * pad, 92 * s}, k.enabled ? 1.f : .35f);
        p.text(r.x + pad, r.y + 100 * s, TYPE_BODY, k.enabled ? INK : DIM, k.label, r.w - 2 * pad);
        const auto& w = WEAPONS[k.value];
        WeaponConfig stock; stock.weapon = k.value;
        char stats[96];
        snprintf(stats, sizeof stats, "%s   DMG %.0f   RPM %.0f", typeName(gunType(k.value)), shotDamage(stock), w.rpm);
        p.text(r.x + pad, r.y + 126 * s, TYPE_CAPTION, DIM, stats, r.w - 2 * pad);
        if (!k.detail.empty()) p.text(r.x + pad, r.y + 149 * s, TYPE_CAPTION, !k.enabled ? RED : held == slot ? GREEN : AMBER, k.detail, r.w - 2 * pad);
        if (held == slot) p.hud.outline(r.x, r.y, r.w, r.h, std::max(1.f, 2 * s), GREEN);
        const Rect mark = star(r, s);
        const bool on = favourite(k.value);
        if (on || shown == k.value) {
            p.hud.outline(mark.x + 11 * s, mark.y + 11 * s, 18 * s, 18 * s, std::max(1.f, 2 * s), on ? AMBER : DIM);
            if (on) p.hud.rect(mark.x + 15 * s, mark.y + 15 * s, 10 * s, 10 * s, AMBER);
        }
        return true;
    }
    void toggleFavourite(int w) {
        auto& f = c.profile->favouriteGuns;
        const auto at = std::find(f.begin(), f.end(), w);
        const bool on = at == f.end();
        if (on) f.push_back(w); else f.erase(at);
        prog::g_profDirty = true;
        prog::profileSave();
        c.ui->note(std::string(weaponName(w)) + (on ? " ADDED TO FAVOURITES" : " REMOVED FROM FAVOURITES"));
    }
    void event(uikit::Stack& stack, const Event& e) override {
        if (commonEvent(stack, e)) return;
        if (e.type == Event::SHORTCUT && e.action == CA_FAVOURITE) { toggleFavourite(shown); return; }
        if (e.type == Event::SHORTCUT && e.action == CA_SEARCH) {
            state.focus(CA_SEARCH);
            state.editing = true; state.editText = c.ui->gunSearch; state.osk = state.pad; state.keyAt = 10;
            return;
        }
        if (e.type == Event::CHANGE && e.action == CA_SEARCH) {
            c.ui->gunSearch = e.text;
            rewind();
            const auto list = options();
            if (!list.empty()) state.focus(CA_PICK, list.front());
            return;
        }
        if (e.type == Event::CHANGE && e.action == CA_SORT) { remember(c.profile->gunSort, e.index); return; }
        if (e.action == CA_PICK && (e.type == Event::ACTIVATE || e.type == Event::DENIED) && state.mouseActive) {
            const int at = uikit::findControl(last.controls, CA_PICK, e.value);
            if (at >= 0 && star(last.controls[at].rect, uiScale(width, height)).contains(state.pmx, state.pmy)) { toggleFavourite(e.value); return; }
        }
        if (e.type == Event::DENIED && e.action == CA_PICK) {
            const std::string why = gunProblem(c, e.value);
            c.ui->note(std::string(weaponName(e.value)) + ": " + (why.empty() ? std::string("LOCKED") : why));
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        if (e.action == CA_CATEGORY) { remember(c.profile->gunType, e.value); return; }
        if (e.action == CA_FILTER) { remember(c.profile->gunFilter, e.value); return; }
        if (e.action == CA_CLEAR) {
            c.ui->gunSearch.clear();
            c.profile->gunType = -1;
            remember(c.profile->gunFilter, PICK_ALL);
            state.focus(CA_PICK, current());
            return;
        }
        if (e.action != CA_PICK || !c.custom()) return;
        c.edit([&] { equipGun(c.profile->inventory.loadouts[c.view()], slot, freshBuild(c, e.value)); });
        stack.pop();
    }
    float width = 1920, height = 1080;
    static WeaponConfig freshBuild(const ClassContext& c, int w) {
        WeaponConfig config;
        config.weapon = w;
        config.skin = c.profile->camo[w];
        config.charm = c.profile->charm;
        normalize(config, &c.profile->inventory, OWNED);
        return config;
    }
};

// ------------------------------------------------------------------------------------------------- melee, equipment, perks, streaks
struct PickScreen : ClassScreen {
    int slot;
    PickScreen(ClassContext& context, int s) : ClassScreen(context), slot(s) { state.focus(CA_PICK, current()); }
    int current() const {
        const Loadout& l = c.viewed();
        if (slot == CS_MELEE) return l.melee;
        if (slot == CS_LETHAL) return l.lethal;
        if (slot == CS_TACTICAL) return l.tactical;
        if (slot == CS_FIELD) return l.fieldUpgrade;
        return slot < CS_STREAK1 ? l.perks[slot - CS_PERK1] : l.streaks[slot - CS_STREAK1];
    }
    std::vector<int> options() const {
        std::vector<int> out;
        if (slot == CS_MELEE) out = {0, 1};
        else if (slot <= CS_FIELD) {
            for (int t = 0; t < GT_COUNT; ++t)
                if (slot == CS_LETHAL ? isLethal(t) : slot == CS_TACTICAL ? isTactical(t) : isFieldUpgrade(t)) out.push_back(t);
        } else if (slot < CS_STREAK1) {
            out = perksInTier(slot - CS_PERK1);
            out.insert(out.begin(), 0);
        } else for (int i = SS_NONE + 1; i < SS_COUNT; ++i) out.push_back(i);
        return out;
    }
    std::string name(int id) const {
        if (slot == CS_MELEE) return id ? "KATANA" : "COMBAT KNIFE";
        if (slot <= CS_FIELD) return grenadeName(id);
        return slot < CS_STREAK1 ? PERK_NAMES[id] : streakName(id);
    }
    const char* about(int id) const {
        if (slot == CS_MELEE) return id ? "A drawn blade with a power dash. It has its own key and stays in your hands." : "A quick strike that keeps your gun in hand.";
        if (slot <= CS_FIELD) return equipmentAbout(id);
        return slot < CS_STREAK1 ? PERK_ABOUT[id] : streakAbout(id);
    }
    // why the item cannot be chosen; empty when it can
    std::string requirement(int id) const {
        return slot == CS_MELEE && id && !ownsWeapon(c.profile->inventory, W_KATANA) ? "LOCKED - NOT OWNED" : "";
    }
    void build(Frame& f, float W, float H) override {
        const float s = uiScale(W, H), m = MARGIN * 2 * s, top = 196 * s;
        common(f, W, s);
        const auto list = options();
        const Rect view = {m, top, std::min(1100 * s, W - 2 * m), H - top - 110 * s};
        uikit::ScrollRegion& region = state.region(0, view, list.size() * 84 * s);
        for (int i = 0; i < (int)list.size(); ++i) {
            const int id = list[i];
            Control& k = f.add(uikit::CARD, CA_PICK, region.place(0, i * 84 * s, view.w, 76 * s), name(id), id);
            k.region = 0;
            k.selected = true;
            const std::string why = requirement(id);
            k.enabled = why.empty();
            k.detail = !why.empty() ? why : id == current() ? "EQUIPPED" : "";
            if (slot >= CS_STREAK1) for (int i2 = 0; i2 < STREAK_SLOTS; ++i2)
                if (i2 != slot - CS_STREAK1 && c.viewed().streaks[i2] == id) k.detail = "IN STREAK " + std::to_string(i2 + 1) + " / SWAPS";
        }
        last = f;
    }
    void paint(Painter& p) override { background(p, slotTitle(slot), c.viewed().name); }
    bool paintControl(Painter& p, const Control& k, bool) override {
        if (k.action != CA_PICK) return false;
        const float s = p.s, pad = 18 * s;
        const Rect r = {k.rect.x + p.dx, k.rect.y, k.rect.w, k.rect.h};
        const bool on = k.value == current();
        p.text(r.x + pad, r.y + 14 * s, TYPE_BODY, k.enabled ? INK : DIM, k.label, r.w * .6f);
        p.text(r.x + pad, r.y + 44 * s, TYPE_LABEL, DIM, about(k.value), r.w - 2 * pad);
        if (!k.detail.empty()) p.text(r.right() - 260 * s, r.y + 16 * s, TYPE_LABEL, on ? GREEN : AMBER, k.detail, 244 * s);
        if (on) p.hud.rect(r.x, r.y, 4 * s, r.h, GREEN);
        return true;
    }
    void event(uikit::Stack& stack, const Event& e) override {
        if (commonEvent(stack, e)) return;
        if (e.type == Event::DENIED) { if (e.action == CA_PICK) c.ui->note(requirement(e.value)); return; }
        if (e.type != Event::ACTIVATE || e.action != CA_PICK || !c.custom() || !requirement(e.value).empty()) return;
        const int id = e.value;
        c.edit([&] {
            Loadout& l = c.profile->inventory.loadouts[c.view()];
            if (slot == CS_MELEE) l.melee = id;
            else if (slot <= CS_FIELD) setEquipment(l, id);
            else if (slot < CS_STREAK1) l.perks[slot - CS_PERK1] = id;
            else {   // streaks stay distinct: picking one that is in another slot swaps them
                const int at = slot - CS_STREAK1;
                for (int i = 0; i < STREAK_SLOTS; ++i) if (i != at && l.streaks[i] == id) l.streaks[i] = l.streaks[at];
                l.streaks[at] = id;
            }
        });
        if (slot >= CS_STREAK1 && c.streaksLocked) c.ui->note("SCORESTREAK CHANGES APPLY NEXT LIFE - THIS LIFE ALREADY HAS SCORE");
        stack.pop();
    }
};

// ------------------------------------------------------------------------------------------------- gunsmith
struct GunsmithScreen : ClassScreen {
    int gun, tab = 0, slot = OPTIC;
    GunsmithScreen(ClassContext& context, int which) : ClassScreen(context), gun(which) { state.focus(CA_ATTACH_SLOT, OPTIC); }
    const WeaponConfig& saved() const { return c.viewed().build[gun]; }
    Rect previewRect(float W, float H) const override {
        const float s = uiScale(W, H), x = MARGIN * 2 * s + 820 * s;
        return {x, 250 * s, W - x - MARGIN * 2 * s, 400 * s};
    }
    std::vector<int> options() const {
        std::vector<int> out;
        const int weapon = saved().weapon;
        if (tab == 0) {
            out.push_back(0);
            for (const auto& a : attachmentDefs()) if (compatible(weapon, slot, a.id)) out.push_back(a.id);
        } else if (tab == 1) for (int i = 0; i < prog::CAMO_COUNT; ++i) out.push_back(i);
        else for (int i = -1; i < prog::CHARM_COUNT; ++i) out.push_back(i);
        return out;
    }
    int installed() const { return tab == 0 ? saved().attachments[slot] : tab == 1 ? saved().skin : saved().charm; }
    std::string name(int id) const { return tab == 0 ? partName(id) : tab == 1 ? std::string(prog::camoName(id)) : id < 0 ? std::string("NO CHARM") : std::string(prog::charmName(id)); }
    WeaponConfig with(int id) const {
        WeaponConfig config = saved();
        if (tab == 0) { if (compatible(config.weapon, slot, id)) config.attachments[slot] = id; }
        else if (tab == 1) config.skin = id;
        else config.charm = id;
        return config;
    }
    std::string requirement(int id) const {
        const Inventory& inv = c.profile->inventory;
        const int weapon = saved().weapon;
        if (tab == 0) {
            if (id == 0 || ownsAttachment(inv, weapon, id)) return "";
            const auto* a = attachmentDef(id);
            return a ? "NEEDS " + std::to_string(a->xp) + " WEAPON XP" : "LOCKED";
        }
        if (tab == 1) {
            if (ownsSkin(inv, weapon, id)) return "";
            return id >= 10 ? "NEEDS PLAYER LEVEL " + std::to_string(prog::camoLevelNeeded(id))
                            : "NEEDS " + std::to_string(prog::camoXpNeeded(id)) + " WEAPON XP";
        }
        return id < 0 || ownsCharm(inv, id) ? std::string() : "NEEDS PLAYER LEVEL " + std::to_string(prog::charmLevel(id));
    }
    void build(Frame& f, float W, float H) override {
        const float s = uiScale(W, H), m = MARGIN * 2 * s, top = 250 * s;
        common(f, W, s);
        static const char* tabs[] = {"ATTACHMENTS", "CAMO", "CHARMS"};
        for (int i = 0; i < 3; ++i) f.add(uikit::TAB, CA_TAB, {m + i * 208 * s, 190 * s, 200 * s, 44 * s}, tabs[i], i).selected = tab == i;
        const float gx = m + 660 * s, gw = (W - m - gx) / GUN_SLOTS;
        for (int i = 0; i < GUN_SLOTS; ++i)
            f.add(uikit::BUTTON, CA_GUN, {gx + i * gw, 190 * s, gw - 8 * s, 44 * s}, std::to_string(i + 1) + "  " + weaponName(c.viewed().build[i].weapon), i).selected = gun == i;
        if (tab == 0) for (int i = 0; i < SLOT_COUNT; ++i) {
            Control& k = f.add(uikit::LIST_ITEM, CA_ATTACH_SLOT, {m, top + i * 56 * s, 360 * s, 50 * s}, slotName(i), i);
            k.selected = slot == i;
            k.enabled = slotSupported(saved().weapon, i);
            k.detail = k.enabled ? partName(saved().attachments[i]) : "FIXED";
        }
        const auto list = options();
        const Rect view = {m + 380 * s, top, 410 * s, H - top - 110 * s};
        uikit::ScrollRegion& region = state.region(0, view, list.size() * 56 * s);
        for (int i = 0; i < (int)list.size(); ++i) {
            const int id = list[i];
            const std::string why = requirement(id);
            Control& k = f.add(uikit::LIST_ITEM, CA_OPTION, region.place(0, i * 56 * s, view.w, 50 * s), name(id), id);
            k.region = 0;
            k.selected = id == installed();
            k.enabled = why.empty();
            k.detail = !why.empty() ? why : k.selected ? "EQUIPPED" : "";
            k.tooltip = why;
        }
        // Number-key shortcut used when the whole arsenal is open (Practice).
        Control& key = f.add(uikit::DROPDOWN, CA_QUICKKEY, {m, top + SLOT_COUNT * 56 * s + 16 * s, 360 * s, 48 * s}, "QUICK KEY");
        key.options.push_back("NONE");
        for (int i = 0; i < 10; ++i) {
            key.options.push_back(std::string(1, i < 9 ? char('1' + i) : '0'));
            if (c.profile->weaponKeys[i] == saved().weapon) key.index = i + 1;
        }
        last = f;
    }
    void paint(Painter& p) override {
        background(p, "GUNSMITH", std::string(weaponName(saved().weapon)) + " / " + c.viewed().name + " / " + slotTitle(gun));
        const float s = p.s;
        const Rect view = previewRect(p.W, p.H);
        const int d = described();
        const bool onOption = d >= 0 && last.controls[d].action == CA_OPTION;
        const WeaponConfig candidate = onOption ? with(last.controls[d].value) : saved();
        p.hud.rect(view.x, view.y, view.w, view.h, PANEL);
        if (c.game && !ClassUiAccess::preview(*c.game, p.hud, candidate, *c.ui, view)) ClassUiAccess::icon(*c.game, p.hud, candidate.weapon, view);
        p.text(view.x + 12 * s, view.bottom() - 28 * s, TYPE_CAPTION, DIM, "DRAG TO ROTATE / WHEEL TO ZOOM", view.w - 24 * s);
        statLines(p, {view.x, view.bottom() + 20 * s, std::min(view.w, 620 * s), p.H - view.bottom() - 100 * s}, saved(), candidate);
    }
    void event(uikit::Stack& stack, const Event& e) override {
        if (commonEvent(stack, e)) return;
        if (e.type == Event::DENIED && e.action == CA_OPTION) { c.ui->note(requirement(e.value)); return; }
        if (e.type == Event::CHANGE && e.action == CA_QUICKKEY) {
            const int weapon = saved().weapon;
            if (e.index > 0) c.edit([&] { assignWeaponKey(c.profile->weaponKeys, e.index - 1, weapon); });
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        if (e.action == CA_GUN) { gun = e.value; if (!slotSupported(saved().weapon, slot)) slot = OPTIC; rewind(); }
        else if (e.action == CA_TAB) { tab = e.value; rewind(); }
        else if (e.action == CA_ATTACH_SLOT) { slot = e.value; rewind(); }
        else if (e.action == CA_OPTION && c.custom() && requirement(e.value).empty()) {
            const WeaponConfig next = with(e.value);
            c.edit([&] {
                Loadout& l = c.profile->inventory.loadouts[c.view()];
                l.build[gun] = next;
                normalize(l.build[gun], &c.profile->inventory, OWNED);
            });
        }
    }
};

// ------------------------------------------------------------------------------------------------- loadouts
// Classes on the left; on the right only what the mode lets the player choose.
struct LoadoutsScreen : ClassScreen {
    explicit LoadoutsScreen(ClassContext& context) : ClassScreen(context) {
        if (shown(CS_GUN1)) state.focus(CA_SLOT, CS_GUN1);
        else state.focus(CA_CLASS, c.view());        // never BACK: Enter would close the page
    }

    bool shown(int slot) const { return c.policy.editable(classPolicySlot(slot)); }
    bool gunsAssigned() const { return c.policy.slot[loadout::SLOT_GUNS] == loadout::FIXED; }
    // why a card cannot be edited; empty when it can
    std::string locked() const { return c.custom() ? "" : "PRESET - COPY IT TO EDIT"; }

    struct Layout { Rect card[CS_COUNT], assigned; };
    Layout layout(float W, float H) const {
        Layout out;
        const float s = uiScale(W, H), x = MARGIN * 2 * s + 372 * s, w = W - x - MARGIN * 2 * s, g = GUTTER * s;
        std::vector<int> gear, boosts;
        for (int slot = CS_MELEE; slot <= CS_FIELD; ++slot) if (shown(slot)) gear.push_back(slot);
        for (int slot = CS_PERK1; slot < CS_COUNT; ++slot) if (shown(slot)) boosts.push_back(slot);
        const float row = 92 * s, bottom = H - 104 * s;
        float y = 196 * s;
        if (gunsAssigned()) { out.assigned = {x, y, w, 132 * s}; y += 132 * s + g; }
        if (shown(CS_GUN1)) {
            const float below = (gear.empty() ? 0 : row + g) + (boosts.empty() ? 0 : row + g);
            const float h = clampf((bottom - y - below) * .5f - 52 * s - g, 150 * s, 250 * s);
            for (int gun = 0; gun < GUN_SLOTS; ++gun)
                out.card[gun] = {x + gun % 2 * (w + g) * .5f, y + gun / 2 * (h + 52 * s + g), (w - g) * .5f, h};
            y += 2 * (h + 52 * s + g);
        }
        auto line = [&](const std::vector<int>& slots) {
            if (slots.empty()) return;
            const float cell = (w + g) / slots.size();
            for (int i = 0; i < (int)slots.size(); ++i) out.card[slots[i]] = {x + i * cell, y, cell - g, row};
            y += row + g;
        };
        line(gear); line(boosts);
        return out;
    }
    void build(Frame& f, float W, float H) override {
        const float s = uiScale(W, H), m = MARGIN * 2 * s;
        const Inventory& inv = c.profile->inventory;
        const Loadout& l = c.viewed();
        common(f, W, s);
        const bool room = (int)inv.loadouts.size() < MAX_LOADOUTS;
        const auto ids = classIds(inv);
        const Rect view = {m, 196 * s, 340 * s, H - 196 * s - 172 * s};
        uikit::ScrollRegion& region = state.region(0, view, ids.size() * 56 * s);
        for (int i = 0; i < (int)ids.size(); ++i) {
            const Loadout& kit = *classById(inv, ids[i]);
            Control& k = f.add(uikit::LIST_ITEM, CA_CLASS, region.place(0, i * 56 * s, view.w, 50 * s), kit.name, ids[i]);
            k.region = 0;
            k.selected = ids[i] == c.view();
            k.detail = ids[i] == inv.active ? "ACTIVE" : k.selected ? "NOT USED" : ids[i] >= PRESET_BASE ? "PRESET" : "";
        }
        f.add(uikit::BUTTON, CA_NEW, {m, view.bottom() + 12 * s, view.w, 48 * s}, "NEW CLASS").enabled = room;
        const float x = m + 372 * s;
        if (c.custom()) {
            Control& name = f.add(uikit::TEXT_FIELD, CA_NAME, {x, 104 * s, 430 * s, 44 * s}, "CLASS NAME");
            name.text = l.name;
            name.maxLength = prog::NAME_MAX;
            f.add(uikit::BUTTON, CA_DUPLICATE, {x + 442 * s, 104 * s, 160 * s, 44 * s}, "DUPLICATE").enabled = room;
            f.add(uikit::BUTTON, CA_DELETE, {x + 614 * s, 104 * s, 130 * s, 44 * s}, "DELETE");
        } else f.add(uikit::BUTTON, CA_COPY_PRESET, {x, 104 * s, 430 * s, 44 * s}, "COPY TO A CUSTOM CLASS").enabled = room;
        const Layout at = layout(W, H);
        const std::string why = locked();
        for (int slot = 0; slot < CS_COUNT; ++slot) if (shown(slot)) {
            Control& k = f.add(uikit::CARD, CA_SLOT, at.card[slot], slotTitle(slot), slot);
            k.selected = true;                       // one click opens the picker
            k.detail = slotValue(l, slot);
            k.enabled = why.empty();
            k.tooltip = why;
            if (!gunCard(slot)) continue;
            const Rect& card = at.card[slot];
            f.add(uikit::BUTTON, CA_GUNSMITH, {card.x, card.bottom() + 6 * s, card.w, 40 * s}, "ATTACHMENTS AND CAMO", slot).enabled = why.empty();
        }
        last = f;
    }
    void paint(Painter& p) override {
        background(p, "LOADOUTS", c.policy.anyEditable() && c.policy.editable(loadout::SLOT_GUNS) ? std::string(c.policy.reason) : std::string());
        const Rect r = layout(p.W, p.H).assigned;
        if (r.w <= 0) return;
        const float s = p.s;
        p.hud.rect(r.x, r.y, r.w, r.h, PANEL);
        p.hud.rect(r.x, r.y, 4 * s, r.h, AMBER);
        p.text(r.x + 24 * s, r.y + 20 * s, TYPE_HEADING, INK, "THIS MODE GIVES YOU YOUR WEAPONS", r.w - 48 * s);
        p.text(r.x + 24 * s, r.y + 60 * s, TYPE_BODY, AMBER, c.policy.reason, r.w - 48 * s);
        p.text(r.x + 24 * s, r.y + 92 * s, TYPE_LABEL, DIM, c.policy.anyEditable() ? "THE CHOICES BELOW STILL COME FROM YOUR CLASS" : "YOUR CLASSES ARE KEPT FOR THE OTHER MODES", r.w - 48 * s);
    }
    bool paintControl(Painter& p, const Control& k, bool) override {
        if (k.action != CA_SLOT) return false;
        const float s = p.s, pad = 14 * s;
        const Rect r = {k.rect.x + p.dx, k.rect.y, k.rect.w, k.rect.h};
        if (!gunCard(k.value)) {
            p.text(r.x + pad, r.y + 12 * s, TYPE_CAPTION, DIM, k.label, r.w - 2 * pad);
            p.text(r.x + pad, r.y + 36 * s, TYPE_BODY, k.enabled ? INK : DIM, k.detail, r.w - 2 * pad);
            if (k.value >= CS_STREAK1 && c.streaksLocked) p.text(r.x + pad, r.y + 66 * s, TYPE_CAPTION, AMBER, "APPLIES NEXT LIFE", r.w - 2 * pad);
            return true;
        }
        const WeaponConfig& gun = c.viewed().build[k.value];
        const std::string problem = gunProblem(c, gun.weapon);
        p.hud.rect(r.x, r.y, r.w, r.h, GUN_PLATE);
        if (c.game) ClassUiAccess::gun(*c.game, p.hud, gun, {r.x + r.w * .30f, r.y + 8 * s, r.w * .68f, r.h - 16 * s}, problem.empty() ? 1.f : .4f);
        p.text(r.x + pad, r.y + 12 * s, TYPE_LABEL, AMBER, k.label, r.w * .5f);
        p.text(r.x + pad, r.y + 38 * s, TYPE_HEADING, k.enabled ? INK : DIM, k.detail, r.w * .55f);
        p.text(r.x + pad, r.y + 72 * s, TYPE_LABEL, DIM, typeName(gunType(gun.weapon)), r.w * .4f);
        p.text(r.x + pad, r.bottom() - 28 * s, TYPE_CAPTION, problem.empty() ? DIM : RED,
               problem.empty() ? partList(gun) : problem + " - CLICK TO CHOOSE ANOTHER GUN", r.w - 2 * pad);
        return true;
    }
    void event(uikit::Stack& stack, const Event& e) override {
        Inventory& inv = c.profile->inventory;
        if (e.type == Event::DIALOG) {
            if (e.value == uikit::DLG_YES && c.custom()) c.edit([&] {
                const int at = c.view();
                deleteLoadout(inv, at);
                inv.active = std::min(at, (int)inv.loadouts.size() - 1);
            });
            return;
        }
        if (commonEvent(stack, e)) return;
        if (e.type == Event::DENIED) {
            if (e.action == CA_SLOT || e.action == CA_GUNSMITH) c.ui->note(locked());
            else if (e.action == CA_NEW || e.action == CA_DUPLICATE || e.action == CA_COPY_PRESET) c.ui->note("ALL " + std::to_string(MAX_LOADOUTS) + " CLASSES ARE IN USE - DELETE ONE FIRST");
            return;
        }
        if (e.type == Event::CHANGE && e.action == CA_NAME && c.custom()) {
            if (!e.text.empty()) c.edit([&] { renameLoadout(inv, c.view(), e.text); });
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        switch (e.action) {
            case CA_CLASS:
                c.edit([&] { inv.active = e.value; });
                if (c.policy.weaponsEditable()) for (const auto& b : c.viewed().build) if (!gunProblem(c, b.weapon).empty())
                    c.ui->note(std::string(weaponName(b.weapon)) + ": " + gunProblem(c, b.weapon) + " - CHOOSE ANOTHER GUN");
                break;
            case CA_NEW: c.edit([&] { const int id = createLoadout(inv); if (id >= 0) inv.active = id; }); break;
            case CA_DUPLICATE: c.edit([&] { const int id = duplicateLoadout(inv, c.view()); if (id >= 0) inv.active = id; }); break;
            case CA_COPY_PRESET: {
                const int preset = c.view() - PRESET_BASE;
                c.edit([&] { const int id = createLoadout(inv); if (id >= 0 && copyPreset(inv, preset, id)) inv.active = id; });
                break;
            }
            case CA_DELETE:
                state.dialog = uikit::confirmDialog(1, "DELETE CLASS?", "Remove " + c.viewed().name + "? The last class resets to a default kit instead.", "DELETE", true);
                break;
            case CA_SLOT:
                if (!shown(e.value) || !locked().empty()) break;
                if (gunCard(e.value)) stack.push(std::unique_ptr<uikit::Screen>(new GunScreen(c, e.value)));
                else stack.push(std::unique_ptr<uikit::Screen>(new PickScreen(c, e.value)));
                break;
            case CA_GUNSMITH: if (shown(e.value) && locked().empty()) stack.push(std::unique_ptr<uikit::Screen>(new GunsmithScreen(c, e.value))); break;
        }
    }
};

} // namespace

void drawGun(Game& g, HUD& hud, const WeaponConfig& config, uikit::Rect r, float alpha) { ClassUiAccess::gun(g, hud, config, r, alpha); }
std::unique_ptr<uikit::Screen> makeClassScreen(ClassContext& c) { return std::unique_ptr<uikit::Screen>(new LoadoutsScreen(c)); }
uikit::Rect classPreviewRect(uikit::Screen* top, float W, float H) {
    auto* screen = dynamic_cast<ClassScreen*>(top);
    return screen && !screen->state.editing ? screen->previewRect(W, H) : uikit::Rect();
}
} // namespace armory

// ------------------------------------------------------------------------------------------------- game glue
bool Game::postLoadoutsAvailable() const {   // Christmas and the Hunt battlefield stage draw their own result screens
    return pvpOn() && pvpm.over && pvpPost.open && !christmasOn() && !huntResultActive();
}
void Game::postLoadoutsDrop() {
    if (!pvpPost.loadouts) return;
    pvpPost.loadouts = false;
    classStack.clear();
    armoryUi.cancelTransient();
    armoryUi.initialized = armoryUi.resumeOnClose = false;
    clearGameplayInput();
}

bool Game::armoryVisible() const { return (pvpPost.loadouts && pvpOn() && pvpm.over) || (state==ST_DEAD&&deathLoadoutOpen) || (state==ST_MENU && mu.page==4) || (state==ST_PAUSE && mu.pausePage==2); }

loadout::LoadoutPolicy Game::classEditorPolicy(int returnPage) const {
    if (state != ST_MENU) return loadoutPolicyNow();
    // From a match setup page the chosen mode's rules show; from the front end everything is editable.
    if (returnPage == PG_PLAY || returnPage == PG_MULTI)
        return loadout::loadoutPolicy({gameMode, gameMode == MODE_DEATHMATCH ? pvpSel : -1});
    return loadout::loadoutPolicy({MODE_SURVIVAL, -1});
}

void Game::armoryOpen(int returnPage) {
    const bool failed = armoryUi.saveFailed;
    armoryUi = armory::UiState();
    armoryUi.initialized = true;
    armoryUi.returnPage = returnPage;
    if (failed && prog::g_profDirty) { armoryUi.saveFailed = true; armoryUi.note("CHANGES NOT SAVED - RETRY SAVE"); }
    classCtx = armory::ClassContext();
    classCtx.profile = &prog::g_prof;
    classCtx.ui = &armoryUi;
    classCtx.game = this;
    classCtx.op = g_set.skin;
    classCtx.policy = classEditorPolicy(returnPage);
    classCtx.changed = [this] { classChanged(); };
    classStack.clear();
    classStack.push(armory::makeClassScreen(classCtx));
    if (const char* view = getenv("MW4_LOADOUTVIEW")) {   // screenshot hook: "action,slot[,pvp mode]" opens a picker or the Gunsmith
        int action = 0, slot = 0, pvp = -1, type = -1;     // type narrows the gun list
        sscanf(view, "%d,%d,%d,%d", &action, &slot, &pvp, &type);
        if (prog::g_profReadOnly) prog::g_prof.gunType = type;
        if (pvp >= 0) { gameMode = MODE_DEATHMATCH; pvpSel = pvp; armoryUi.returnPage = PG_PLAY; classCtx.policy = classEditorPolicy(PG_PLAY); }
        if (action) classStack.top()->event(classStack, uikit::Event{uikit::Event::ACTIVATE, action, slot});
    }
    // Over the results screen the match state stays as it is, so ready / vote / countdown carry on underneath.
    pvpPost.loadouts = pvpOn() && pvpm.over && state != ST_MENU;
    deathLoadoutOpen = state == ST_DEAD && !pvpPost.loadouts;
    if (pvpPost.loadouts) { captureMouse(false); mu.pausePage = 0; }
    else if (deathLoadoutOpen) { captureMouse(false); prt.kc.skip(); if (auto* local = pvpm.find(pvpLocalId())) local->respawnRequested = false; }
    else if (state == ST_PAUSE) { mu.pausePage = 2; mu.confirm = 0; }
    else menuGo(PG_ARSENAL);
    clearGameplayInput();
}
void Game::armoryFocusLost() {
    armoryUi.cancelTransient();
    if (auto* top = classStack.top()) { top->state.editing = top->state.dropOpen = top->state.dragging = false; top->state.dialog.open = false; }
}

void Game::armoryClose() {
    if (pvpPost.loadouts) { postLoadoutsDrop(); return; }
    const bool resume = armoryUi.resumeOnClose;
    classStack.clear();
    armoryUi.cancelTransient();
    armoryUi.initialized = armoryUi.resumeOnClose = false;
    if (state == ST_DEAD) { deathLoadoutOpen = false; mu.pausePage = 0; mu.row = 0; mu.selY = -1; }
    else if (state == ST_PAUSE) {
        mu.pausePage = 0; mu.row = 0; mu.selY = -1;
        if (resume) resumeFromPause();
        else {
            std::vector<MenuRow> choices;
            menuBuildRows(choices);
            for (int i = 0; i < (int)choices.size(); i++) if (choices[i].id == RID_ARSENAL) { mu.row = i; break; }
        }
    } else if (state == ST_MENU) {
        menuGo(armoryUi.returnPage);
        if (armoryUi.returnPage == PG_PROFILE) { prt.uiTab = 0; prt.uiRow = 0; }
    }
    clearGameplayInput();
}

// Esc / B: one level at a time (dialog, open field, picker page, editor).
void Game::armoryBack() {
    uikit::Screen* top = classStack.top();
    // START reaches here as Esc, but on the on-screen keyboard it means DONE (the toolkit reads the button).
    if (top && top->state.editing && (padPressedButtons() & 0x0010)) return;
    if (top && (top->state.dialog.open || top->state.dropOpen || top->state.editing))
        top->state.dialog.open = top->state.dropOpen = top->state.editing = false;
    else if (classStack.depth() > 1) classStack.pop();
    else { armoryClose(); return; }
    clearGameplayInput();
}

void Game::arsenalFrame(float dt) {
    if (!armoryUi.initialized || classStack.empty()) armoryOpen();
    if (armoryUi.noticeT > 0) armoryUi.noticeT -= dt;
    // follows the host too: a lobby client's mode can change while the editor is open
    classCtx.policy = state != ST_MENU ? loadoutPolicyNow() : classEditorPolicy(armoryUi.returnPage);
    const auto* streaks = state != ST_MENU && state != ST_DEAD && !pvpPost.loadouts && pvpOn() ? pvpm.ms.find(pvpLocalId()) : nullptr;
    classCtx.streaksLocked = streaks && streaks->score > 0;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    uikit::Input in = uikit::gatherInput(keys, pressed, clicked, mu.mx, mu.my, armoryUi.wheel, dt, (float)width, (float)height);
    armoryUi.wheel = 0;
    in.pressed[VK_ESCAPE] = false;                       // inputKey routes Esc to armoryBack
    const uikit::Rect preview = armory::classPreviewRect(classStack.top(), in.screenW, in.screenH);
    if (preview.w > 0) {
        if (keys['J']) armory::uiOrbit(armoryUi, -dt, 0);
        if (keys['L']) armory::uiOrbit(armoryUi, dt, 0);
        if (keys['I']) armory::uiOrbit(armoryUi, 0, -dt);
        if (keys['K']) armory::uiOrbit(armoryUi, 0, dt);
        if (in.wheel && preview.contains(mu.mx, mu.my)) { armory::uiOrbit(armoryUi, 0, 0, in.wheel * .08f); in.wheel = 0; }
        if (in.mousePressed && preview.contains(mu.mx, mu.my)) { armoryUi.dragging = true; armoryUi.dragX = mu.mx; armoryUi.dragY = mu.my; }
        if (armoryUi.dragging) {
            if (!keys[VK_LBUTTON]) armoryUi.dragging = false;
            else { armory::uiOrbit(armoryUi, (mu.mx - armoryUi.dragX) * .009f, (mu.my - armoryUi.dragY) * .009f); armoryUi.dragX = mu.mx; armoryUi.dragY = mu.my; }
        }
    }
    uikit::playCue(audio, classStack.update(in).cue, mute);
    if (classCtx.closeRequested) { classCtx.closeRequested = false; armoryClose(); }
}

void Game::arsenalDraw() {
    if (classStack.empty()) return;
    hud.rect(0, 0, float(width), float(height), Vec4(.018f, .026f, .030f, deathLoadoutOpen ? .96f : 1.f));
    menuNavigationDraw();
    uikit::Painter p(hud, fontSmall, fontBig, float(width), float(height));
    uikit::paintStack(p, classStack);
    if (pvpPost.loadouts) {   // the next round does not wait for the editor
        const float count = pvpPost.lobby.countdown;
        p.text(p.W * .55f, 23 * menuUiScale(p.W, p.H), uitheme::TYPE_LABEL, uitheme::AMBER,   // right side of the top bar
               count >= 0 ? "NEXT ROUND IN " + std::to_string((int)std::ceil(count))
                          : std::to_string(pvpPost.lobby.readyCount()) + " / " + std::to_string(pvpPost.lobby.p.size()) + " READY - BACK RETURNS TO THE RESULTS",
               p.W * .43f);
    }
    if (armoryUi.noticeT > 0 || armoryUi.saveFailed)
        p.text(uitheme::MARGIN * 2 * p.s, p.H - 92 * p.s, uitheme::TYPE_LABEL,
               armoryUi.saveFailed ? uitheme::RED : uitheme::AMBER, armoryUi.notice, p.W - 4 * uitheme::MARGIN * p.s);
}
