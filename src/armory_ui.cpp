#include "game.h"
#include "armory_ui.h"
#include "armory_preview.h"
#include "menu_layout.h"
#include "menu_navigation.h"
#include "pad.h"
#include "ui/ui_widgets.h"
#include <cstdio>

// Weapon art lives in Game's private icon sheet and preview renderer.
struct ClassUiAccess {
    static void icon(Game& g, HUD& hud, int weapon, uikit::Rect r) {
        g.bakeWeaponIcons();
        if (!g.texWeaponIcon || weapon < 0 || weapon >= WEAPON_COUNT) return;
        const float h = std::min(r.h, r.w * .5f), w = h * 2;
        hud.setTextureRGBA(g.texWeaponIcon);
        hud.rectTex(r.x + (r.w - w) * .5f, r.y + (r.h - h) * .5f, w, h, g.weaponIconUV[weapon][0], g.weaponIconUV[weapon][1],
                    g.weaponIconUV[weapon][2], g.weaponIconUV[weapon][3], Vec4(1, 1, 1, 1));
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
    if (s <= CS_FIELD) return loadout::Slot(s);              // the first six line up with loadout::Slot
    return s < CS_STREAK1 ? loadout::SLOT_PERKS : loadout::SLOT_STREAKS;
}
const char* streakName(int id) {
    static const char* names[SS_COUNT] = {"NONE", "UAV", "CARE PACKAGE", "SENTRY GUN", "AIR SUPPORT", "C130 GUNSHIP", "COUNTER-UAV"};
    return id >= 0 && id < SS_COUNT ? names[id] : names[0];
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

std::string restriction(int w, int op) {
    const auto* m = weaponMeta(w);
    if (!m) return "UNKNOWN WEAPON";
    if (m->collection == WORLD_WAR_II) return "WWII FACTION ARSENAL ONLY";
    if (m->collection == EVOLUTION_COLLECTION) return "EVOLUTION RACE ONLY";
    if (m->collection == SIGNATURE && m->operatorId != op) return std::string("REQUIRES ") + skinName(m->operatorId);
    return "";
}
std::string upper(std::string s) {
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}
std::string partName(int id) {
    const auto* d = attachmentDef(id);
    return d ? d->name : "STOCK";
}
std::string slotValue(const Loadout& l, int slot) {
    switch (slot) {
        case CS_PRIMARY: return weaponName(l.build[0].weapon);
        case CS_SECONDARY: return weaponName(l.build[1].weapon);
        case CS_MELEE: return l.melee ? "KATANA" : "COMBAT KNIFE";
        case CS_LETHAL: return grenadeName(l.lethal);
        case CS_TACTICAL: return grenadeName(l.tactical);
        case CS_FIELD: return grenadeName(l.fieldUpgrade);
        case CS_PERK1: case CS_PERK2: case CS_PERK3: return PERK_NAMES[l.perks[slot - CS_PERK1]];
        default: return streakName(l.streaks[slot - CS_STREAK1]);
    }
}
const char* slotTitle(int slot) {
    static const char* names[CS_COUNT] = {"PRIMARY", "SECONDARY", "MELEE", "LETHAL", "TACTICAL", "FIELD UPGRADE",
        "PERK 1", "PERK 2", "PERK 3", "SCORESTREAK 1", "SCORESTREAK 2", "SCORESTREAK 3"};
    return names[slot];
}

bool hasOverkill(const Loadout& l) { return std::find(l.perks.begin(), l.perks.end(), (int)PERK_OVERKILL) != l.perks.end(); }
// A primary in the secondary slot only spawns with the Overkill perk (loadout.cpp falls back to a sidearm).
bool needsOverkill(const Loadout& l, int weapon) { return !isSidearm(weapon) && !hasOverkill(l); }
const char* const OVERKILL_NOTE = "NEEDS THE OVERKILL PERK";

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
    line("DAMAGE", next.damage, base.damage, "", 1, true);
    line("FIRE RATE", next.rpm, base.rpm, " RPM", 0, true);
    line("RANGE", next.range, base.range, " M", 0, true);
    line("MAGAZINE", float(next.magazine), float(base.magazine), "", 0, true);
    line("RELOAD", next.reload, base.reload, " S", 2, false);
    line("TIME TO AIM", next.ads * 1000, base.ads * 1000, " MS", 0, false);
    line("RECOIL", next.recoil, base.recoil, " X", 2, false);
    line("MOBILITY", next.move, base.move, " X", 2, true);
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

// ------------------------------------------------------------------------------------------------- slot picker
struct PickScreen : ClassScreen {
    int slot, category = -1, filter = PICK_ALL;
    std::string search, listed;      // listed: the query the list was last built for
    PickScreen(ClassContext& context, int s) : ClassScreen(context), slot(s) { state.focus(CA_PICK, current()); }
    bool weapons() const { return slot <= CS_SECONDARY; }
    int current() const {
        const Loadout& l = c.viewed();
        if (weapons()) return l.build[slot].weapon;
        if (slot == CS_MELEE) return l.melee;
        if (slot == CS_LETHAL) return l.lethal;
        if (slot == CS_TACTICAL) return l.tactical;
        if (slot == CS_FIELD) return l.fieldUpgrade;
        return slot < CS_STREAK1 ? l.perks[slot - CS_PERK1] : l.streaks[slot - CS_STREAK1];
    }
    // the list follows the draft while the search is being typed; cancelling restores the committed text
    std::string query() const { return state.editing && state.focusAction == CA_SEARCH ? state.editText : search; }
    std::vector<int> options() const {
        std::vector<int> out;
        if (weapons()) {
            const std::string q = upper(query());
            for (const auto& w : weaponDefs()) {
                if (isRemovedWeapon(w.weapon) || w.category == MELEE || (category >= 0 && w.category != category)) continue;
                if (filter != PICK_ALL && ownsWeapon(c.profile->inventory, w.weapon) != (filter == PICK_OWNED)) continue;
                if (upper(weaponName(w.weapon)).find(q) != std::string::npos) out.push_back(w.weapon);
            }
        } else if (slot == CS_MELEE) out = {0, 1};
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
        if (weapons()) return weaponName(id);
        if (slot == CS_MELEE) return id ? "KATANA" : "COMBAT KNIFE";
        if (slot <= CS_FIELD) return grenadeName(id);
        return slot < CS_STREAK1 ? PERK_NAMES[id] : streakName(id);
    }
    // why the item cannot be chosen; empty when it can
    std::string requirement(int id) const {
        const int w = weapons() ? id : slot == CS_MELEE && id ? (int)W_KATANA : -1;
        if (w < 0) return "";
        if (!ownsWeapon(c.profile->inventory, w)) return "LOCKED - NOT OWNED";
        return restriction(w, c.op);
    }
    void build(Frame& f, float W, float H) override {
        const float s = uiScale(W, H), m = MARGIN * 2 * s;
        common(f, W, s);
        float top = 190 * s;
        if (weapons()) {
            static const int categories[] = {-1, ASSAULT_RIFLE, SMG, SHOTGUN, SNIPER, LMG, PISTOL, LAUNCHER};
            static const char* names[] = {"ALL", "ASSAULT", "SMG", "SHOTGUN", "SNIPER", "LMG", "PISTOL", "LAUNCHER"};
            for (int i = 0; i < 8; ++i)
                f.add(uikit::TAB, CA_CATEGORY, {m + i * 148 * s, top, 140 * s, 44 * s}, names[i], categories[i]).selected = category == categories[i];
            top += 56 * s;
            Control& find = f.add(uikit::TEXT_FIELD, CA_SEARCH, {m, top, 360 * s, 44 * s}, "SEARCH");
            find.text = search; find.maxLength = 18;
            static const char* filters[] = {"ALL", "OWNED", "LOCKED"};
            for (int i = 0; i < 3; ++i)
                f.add(uikit::BUTTON, CA_FILTER, {m + (372 + i * 108) * s, top, 100 * s, 44 * s}, filters[i], i).selected = filter == i;
            uikit::Shortcut key;
            key.id = CA_SEARCH; key.vk = VK_OEM_2; key.pad = 0x8000; key.label = "SEARCH";
            f.shortcuts.push_back(key);
            top += 56 * s;
        }
        const auto list = options();
        const Rect view = {m, top, 640 * s, H - top - 110 * s};
        uikit::ScrollRegion& region = state.region(0, view, list.size() * 56 * s);
        if (listed != query()) { listed = query(); region.offset = 0; }
        for (int i = 0; i < (int)list.size(); ++i) {
            const int id = list[i];
            const std::string why = requirement(id);
            Control& k = f.add(uikit::LIST_ITEM, CA_PICK, region.place(0, i * 56 * s, view.w, 50 * s), name(id), id);
            k.region = 0;
            k.selected = id == current();
            k.enabled = why.empty();
            k.detail = !why.empty() ? why : slot == CS_SECONDARY && needsOverkill(c.viewed(), id) ? OVERKILL_NOTE
                     : k.selected ? "EQUIPPED" : weapons() && id == c.viewed().build[1 - slot].weapon ? "SWAPS SLOTS" : "";
            k.tooltip = !why.empty() ? why : k.detail == OVERKILL_NOTE
                      ? std::string("A primary in the secondary slot needs Overkill. Without it you spawn with a sidearm.") : std::string();
        }
        last = f;
    }
    void paint(Painter& p) override {
        background(p, slotTitle(slot), c.viewed().name);
        if (!weapons()) return;
        if (options().empty()) p.text(MARGIN * 2 * p.s, 316 * p.s, TYPE_LABEL, DIM, "NO MATCHING WEAPONS - CHANGE THE SEARCH OR FILTER", 640 * p.s);
        const float s = p.s, x = MARGIN * 2 * s + 700 * s, w = p.W - x - MARGIN * 2 * s;
        const int d = described();
        const int weapon = d >= 0 && last.controls[d].action == CA_PICK ? last.controls[d].value : current();
        const WeaponConfig now = c.viewed().build[slot];
        WeaponConfig candidate = now;
        if (weapon != now.weapon) { candidate = WeaponConfig(); candidate.weapon = weapon; }
        p.text(x, 260 * s, TYPE_HEADING, INK, weaponName(weapon), w);
        if (c.game) ClassUiAccess::icon(*c.game, p.hud, weapon, {x, 300 * s, w, 220 * s});
        p.text(x, 536 * s, TYPE_CAPTION, DIM, std::string("COMPARED WITH ") + weaponName(now.weapon), w);
        statLines(p, {x, 566 * s, std::min(w, 620 * s), p.H - 566 * s - 90 * s}, now, candidate);
    }
    void event(uikit::Stack& stack, const Event& e) override {
        if (commonEvent(stack, e)) return;
        if (e.type == Event::DENIED) { if (e.action == CA_PICK) c.ui->note(requirement(e.value)); return; }
        if (e.type == Event::SHORTCUT && e.action == CA_SEARCH) {
            state.focus(CA_SEARCH);
            state.editing = true; state.editText = search; state.osk = state.pad; state.keyAt = 10;
            return;
        }
        if (e.type == Event::CHANGE && e.action == CA_SEARCH) {
            search = e.text;
            rewind();
            const auto list = options();
            if (!list.empty()) state.focus(CA_PICK, list.front());
            return;
        }
        if (e.type != Event::ACTIVATE) return;
        if (e.action == CA_CATEGORY) { category = e.value; rewind(); return; }
        if (e.action == CA_FILTER) { filter = e.value; rewind(); return; }
        if (e.action != CA_PICK || !c.custom() || !requirement(e.value).empty()) return;
        const int id = e.value;
        c.edit([&] {
            Inventory& inv = c.profile->inventory;
            Loadout& l = inv.loadouts[c.view()];
            if (weapons()) {
                if (l.build[1 - slot].weapon == id) std::swap(l.build[0], l.build[1]);
                else if (l.build[slot].weapon != id) {
                    WeaponConfig config;
                    config.weapon = id;
                    config.skin = c.profile->camo[id];
                    config.charm = c.profile->charm;
                    normalize(config, &inv, OWNED);
                    l.build[slot] = config;
                }
            } else if (slot == CS_MELEE) l.melee = id;
            else if (slot <= CS_FIELD) setEquipment(l, id);
            else if (slot < CS_STREAK1) l.perks[slot - CS_PERK1] = id;
            else {   // streaks stay distinct: picking one that is in another slot swaps them
                const int at = slot - CS_STREAK1;
                for (int i = 0; i < STREAK_SLOTS; ++i) if (i != at && l.streaks[i] == id) l.streaks[i] = l.streaks[at];
                l.streaks[at] = id;
            }
        });
        if (slot == CS_SECONDARY && needsOverkill(c.viewed(), id)) c.ui->note(std::string(weaponName(id)) + ": " + OVERKILL_NOTE);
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
        background(p, "GUNSMITH", std::string(weaponName(saved().weapon)) + " / " + c.viewed().name + (gun ? " / SECONDARY" : " / PRIMARY"));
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
        if (e.action == CA_TAB) { tab = e.value; rewind(); }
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
struct LoadoutsScreen : ClassScreen {
    explicit LoadoutsScreen(ClassContext& context) : ClassScreen(context) { state.focus(CA_SLOT, CS_PRIMARY); }

    // why a card cannot be edited; empty when it can
    std::string locked(int slot) const {
        const loadout::SlotRule rule = c.policy.slot[classPolicySlot(slot)];
        if (rule == loadout::HIDDEN) return "NOT IN THIS MODE";
        if (rule == loadout::FIXED) return "MODE ASSIGNED";
        return c.custom() ? "" : "PRESET - COPY TO EDIT";
    }
    Rect cardRect(int slot, float W, float s) const {
        const float x = MARGIN * 2 * s + 372 * s, w = W - x - MARGIN * 2 * s, g = GUTTER * s, top = 196 * s;
        if (slot <= CS_SECONDARY) return {x + slot * (w + g) / 2, top, (w - g) / 2, 190 * s};
        if (slot <= CS_FIELD) return {x + (slot - CS_MELEE) * (w + g) / 4, top + 256 * s, (w + g) / 4 - g, 100 * s};
        const int row = slot >= CS_STREAK1 ? 1 : 0, col = (slot - CS_PERK1) % 3;
        return {x + col * (w + g) / 3, top + 368 * s + row * 108 * s, (w + g) / 3 - g, 96 * s};
    }
    void build(Frame& f, float W, float H) override {
        const float s = uiScale(W, H), m = MARGIN * 2 * s;
        const Inventory& inv = c.profile->inventory;
        const Loadout& l = c.viewed();
        common(f, W, s);
        const auto ids = classIds(inv);
        const Rect view = {m, 196 * s, 340 * s, H - 196 * s - 180 * s};
        uikit::ScrollRegion& region = state.region(0, view, ids.size() * 56 * s);
        for (int i = 0; i < (int)ids.size(); ++i) {
            const Loadout& kit = *classById(inv, ids[i]);
            Control& k = f.add(uikit::LIST_ITEM, CA_CLASS, region.place(0, i * 56 * s, view.w, 50 * s), kit.name, ids[i]);
            k.region = 0;
            k.selected = ids[i] == c.view();
            k.detail = k.selected ? "ACTIVE" : ids[i] >= PRESET_BASE ? "PRESET" : "";
        }
        f.add(uikit::BUTTON, CA_NEW, {m, view.bottom() + 12 * s, view.w, 48 * s}, "NEW CLASS").enabled = (int)inv.loadouts.size() < MAX_LOADOUTS;
        const float x = m + 372 * s;
        if (c.custom()) {
            Control& name = f.add(uikit::TEXT_FIELD, CA_NAME, {x, 104 * s, 520 * s, 44 * s}, "CLASS NAME");
            name.text = l.name;
            name.maxLength = prog::NAME_MAX;
        }
        for (int slot = 0; slot < CS_COUNT; ++slot) {
            const std::string why = locked(slot);
            Control& k = f.add(uikit::CARD, CA_SLOT, cardRect(slot, W, s), slotTitle(slot), slot);
            k.selected = true;                       // one click opens the picker
            k.detail = slotValue(l, slot);
            k.enabled = why.empty();
            if (!k.enabled) k.tooltip = why == "MODE ASSIGNED" || why == "NOT IN THIS MODE" ? std::string(c.policy.reason) : why;
        }
        for (int gun = 0; gun < 2; ++gun) {
            const Rect card = cardRect(gun, W, s);
            f.add(uikit::BUTTON, CA_GUNSMITH, {card.x, card.bottom() + 8 * s, card.w, 44 * s}, "GUNSMITH", gun).enabled = locked(gun).empty();
        }
        const float by = 196 * s + 596 * s;
        if (c.custom()) {
            f.add(uikit::BUTTON, CA_DUPLICATE, {x, by, 220 * s, 48 * s}, "DUPLICATE").enabled = (int)inv.loadouts.size() < MAX_LOADOUTS;
            f.add(uikit::BUTTON, CA_DELETE, {x + 232 * s, by, 220 * s, 48 * s}, "DELETE");
        } else f.add(uikit::BUTTON, CA_COPY_PRESET, {x, by, 452 * s, 48 * s}, "COPY TO A CUSTOM CLASS").enabled = (int)inv.loadouts.size() < MAX_LOADOUTS;
        last = f;
    }
    void paint(Painter& p) override {
        background(p, "LOADOUTS", c.policy.reason[0] ? std::string("MODE ASSIGNED: ") + c.policy.reason : std::string());
    }
    bool paintControl(Painter& p, const Control& k, bool) override {
        if (k.action != CA_SLOT) return false;
        const float s = p.s, pad = 14 * s;
        const Rect r = {k.rect.x + p.dx, k.rect.y, k.rect.w, k.rect.h};
        const std::string why = locked(k.value);
        p.text(r.x + pad, r.y + 10 * s, TYPE_CAPTION, DIM, k.label, r.w - 2 * pad);
        p.text(r.x + pad, r.y + 34 * s, k.value <= CS_SECONDARY ? TYPE_HEADING : TYPE_BODY, k.enabled ? INK : DIM, k.detail, r.w - 2 * pad);
        const std::string tag = !why.empty() ? why
            : k.value == CS_SECONDARY && needsOverkill(c.viewed(), c.viewed().build[1].weapon) ? std::string(OVERKILL_NOTE)
            : k.value >= CS_STREAK1 && c.streaksLocked ? std::string("APPLIES NEXT LIFE") : std::string();
        if (!tag.empty()) p.text(r.x + pad, r.bottom() - 26 * s, TYPE_CAPTION, AMBER, tag, r.w - 2 * pad);
        if (k.value <= CS_SECONDARY && c.game)
            ClassUiAccess::icon(*c.game, p.hud, c.viewed().build[k.value].weapon, {r.x + r.w * .35f, r.y + 66 * s, r.w * .62f, r.h - 72 * s});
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
            if (e.action == CA_SLOT || e.action == CA_GUNSMITH) {
                const std::string why = locked(e.value);
                c.ui->note(why == "MODE ASSIGNED" ? why + ": " + c.policy.reason : why);
            }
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
                for (const auto& b : c.viewed().build) if (!eligible(b.weapon, c.op))
                    c.ui->note(std::string(weaponName(b.weapon)) + ": " + restriction(b.weapon, c.op));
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
            case CA_SLOT: if (locked(e.value).empty()) stack.push(std::unique_ptr<uikit::Screen>(new PickScreen(c, e.value))); break;
            case CA_GUNSMITH: if (locked(e.value).empty()) stack.push(std::unique_ptr<uikit::Screen>(new GunsmithScreen(c, e.value))); break;
        }
    }
};

} // namespace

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
