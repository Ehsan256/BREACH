// Change Class anytime: spawn grace window, hotkey, the class row on the death / deploy card, and the safe way to
// drop the editor when the player is alive again. Also the in-game first-run notice.
#include "game.h"
#include "firstrun.h"
#include "pad.h"
#include "ui/ui_widgets.h"

namespace {
constexpr float CLASS_GRACE_SECONDS = 5.0f;
enum { ROW_CLASS = 1, ROW_EDIT = 2 };
}

// ------------------------------------------------------------------------------------------------- spawn grace
void Game::classGraceStart() { classGraceT = CLASS_GRACE_SECONDS; classGraceHealth = 0; }

// The window closes early the moment the player fires, uses equipment or takes damage.
void Game::classGraceTick(float dt) {
    if (classGraceT <= 0) return;
    classGraceT = std::max(0.f, classGraceT - dt);
    const float health = player.health + player.armor;
    const bool used = mouseDown[0] || actPressed(ACT_GRENADE) || actPressed(ACT_GRENADE_TYPE) || actPressed(ACT_KNIFE) ||
        actPressed(ACT_THROWKNIFE) || actPressed(ACT_FIELD_UPGRADE) || actPressed(ACT_STREAK);
    if (used || health < classGraceHealth - .5f) classGraceT = 0;
    classGraceHealth = health;
}

void Game::classChanged() {
    if (state == ST_MENU) return;
    if (pvpPost.loadouts) { armoryUi.note("LOADOUT APPLIES NEXT ROUND"); return; }
    const auto* selected = armory::activeLoadout(prog::g_prof.inventory);
    if (!selected) return;
    const auto policy = loadoutPolicyNow();
    const char* message = "LOADOUT CHANGES NEXT SPAWN";
    if (!policy.anyEditable()) message = "MODE ASSIGNED KIT - CLASS SAVED";
    else if (state != ST_DEAD && player.health > 0 && classGraceOpen() && policy.kit != loadout::KIT_EXTRACTION) {
        applyLoadout(*this, *selected, ApplyWhen::GraceSwap);
        message = "CLASS CHANGED";
    }
    armoryUi.note(message);
    if (state != ST_DEAD) addFeed(message, Vec3(.95f, .62f, .24f));
}

bool Game::classHotkey() {
    if (armoryVisible()) {
        const auto* top = classStack.top();
        if (state == ST_MENU || (top && top->state.editing)) return false;
        armoryClose();
        return true;
    }
    if ((pvpOn() && pvpm.over) || (gameMode == MODE_EXTRACTION && (ex.result || state == ST_DEAD))) return false;
    if (state == ST_DEAD && !deadPause) { armoryOpen(); return true; }
    if (state != ST_PLAY || wpnMenuOpen || upg.open) return false;
    state = ST_PAUSE;
    mu.pausePage = 0; mu.row = 0; mu.scroll = 0; mu.capturing = false; mu.confirm = 0; mu.selY = -1;
    captureMouse(false);
    armoryOpen();
    armoryUi.resumeOnClose = true;
    return true;
}

// The respawn never waits for the editor: whatever was auto-saved is what spawns.
void Game::classEditorDrop() {
    if (!deathLoadoutOpen) return;
    classStack.clear();
    armoryUi.cancelTransient();
    armoryUi.initialized = armoryUi.resumeOnClose = false;
    deathLoadoutOpen = false;
    mu.pausePage = 0;
}

// ------------------------------------------------------------------------------------------------- death / deploy card
std::vector<uikit::Control> Game::classRowControls() const {
    std::vector<uikit::Control> out;
    if (!loadoutPolicyNow().anyEditable()) return out;
    const auto& inv = prog::g_prof.inventory;
    const auto ids = armory::classIds(inv);
    const float W = (float)width, H = (float)height, s = uiScale(W, H), card = 200 * s, gap = 8 * s, edit = 160 * s;
    const int count = std::max(1, std::min({(int)ids.size(), 8, (int)((W * .9f - edit) / (card + gap))}));
    int active = 0;
    for (int i = 0; i < (int)ids.size(); ++i) if (ids[i] == inv.active) active = i;
    const int first = std::max(0, std::min(active - count / 2, (int)ids.size() - count));
    float x = (W - count * (card + gap) - edit) * .5f;
    const float y = H - 134 * s;
    auto add = [&](int action, int value, float w, const std::string& label, const std::string& detail) {
        uikit::Control k;
        k.rect = {x, y, w, 88 * s};
        k.action = action; k.value = value; k.label = label; k.detail = detail; k.selected = action == ROW_CLASS && value == inv.active;
        out.push_back(k);
        x += w + gap;
    };
    for (int i = first; i < first + count && i < (int)ids.size(); ++i) {
        const auto& kit = *armory::classById(inv, ids[i]);
        add(ROW_CLASS, ids[i], card, kit.name, armory::weaponName(kit.build[0].weapon));
    }
    add(ROW_EDIT, 0, edit, "EDIT CLASS", keyName(g_set.key[ACT_CHANGE_CLASS]));
    return out;
}

std::string Game::classPrompt() const {
    if (padAvailable()) return "D-PAD  CHANGE CLASS";
    const int key = g_set.key[ACT_CHANGE_CLASS];
    return (key ? keyName(key) : std::string("L")) + "  CHANGE CLASS";
}
std::string Game::deathPrompt() const { return (padAvailable() ? "A  RESPAWN     " : "SPACE  RESPAWN     ") + classPrompt(); }

void Game::classPick(int id) {
    if (!armory::classById(prog::g_prof.inventory, id) || prog::g_prof.inventory.active == id) return;
    prog::g_prof.inventory.active = id;
    prog::g_profDirty = true;
    prog::profileSave();
    if (!mute) audio.play(SND_UI_CLICK, .4f);
}

void Game::classRowInput() {
    if (state != ST_DEAD || deathLoadoutOpen || deadPause || (pvpOn() && pvpm.over)) return;
    const auto row = classRowControls();
    if (row.empty()) return;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    if (pressed[VK_LBUTTON] || clicked) for (const auto& k : row) if (k.rect.contains(mu.mx, mu.my)) {
        pressed[VK_LBUTTON] = false;
        clicked = false;
        if (k.action == ROW_CLASS) classPick(k.value);
        else armoryOpen();
        return;
    }
    if (!huntOn() && !infectionOn()) for (int i = 0; i + 1 < (int)row.size() && i < 9; ++i) if (pressed['1' + i]) classPick(row[i].value);
    const int step = (padPressedButtons() & 0x0008) ? 1 : (padPressedButtons() & 0x0004) ? -1 : 0;
    if (step) {
        const auto ids = armory::classIds(prog::g_prof.inventory);
        const int n = (int)ids.size();
        int at = 0;
        for (int i = 0; i < n; ++i) if (ids[i] == prog::g_prof.inventory.active) at = i;
        classPick(ids[(at + step + n) % n]);
    }
}

void Game::classRowDraw() {
    if (state != ST_DEAD || pauseMenuOpen() || deathLoadoutOpen || (pvpOn() && pvpm.over)) return;
    using namespace uitheme;
    uikit::Painter p(hud, fontSmall, fontBig, (float)width, (float)height);
    const float s = p.s;
    const auto policy = loadoutPolicyNow();
    const auto row = classRowControls();
    if (row.empty()) {
        const uikit::Rect bar = {p.W * .2f, p.H - 90 * s, p.W * .6f, 44 * s};
        hud.rect(bar.x, bar.y, bar.w, bar.h, alpha(BACKGROUND, .94f));
        p.centered(bar, TYPE_LABEL, AMBER, std::string("MODE ASSIGNED: ") + policy.reason);
        return;
    }
    for (int i = 0; i < (int)row.size(); ++i) {
        const auto& k = row[i];
        const auto& r = k.rect;
        hud.rect(r.x, r.y, r.w, r.h, alpha(k.selected ? PANEL : BACKGROUND, .94f));
        if (k.selected) hud.outline(r.x, r.y, r.w, r.h, std::max(1.f, 3 * s), AMBER);
        const std::string label = k.action == ROW_CLASS && i < 9 ? std::to_string(i + 1) + "  " + k.label : k.label;
        p.text(r.x + 10 * s, r.y + 12 * s, TYPE_LABEL, k.selected ? AMBER : INK, label, r.w - 20 * s);
        if (k.action == ROW_CLASS) {          // the four guns as they are built
            const auto& guns = armory::classById(prog::g_prof.inventory, k.value)->build;
            const float cell = (r.w - 12 * s) / armory::GUN_SLOTS;
            for (int g = 0; g < armory::GUN_SLOTS; ++g) armory::drawGun(*this, hud, guns[g], {r.x + 6 * s + g * cell, r.y + 40 * s, cell - 4 * s, 40 * s});
        } else p.text(r.x + 10 * s, r.y + 52 * s, TYPE_CAPTION, DIM, k.detail, r.w - 20 * s);
    }
    const auto* kit = armory::activeLoadout(prog::g_prof.inventory);
    if (!kit) return;
    std::string line = std::string(grenadeName(kit->lethal)) + " + " + grenadeName(kit->tactical) + " + " + grenadeName(kit->fieldUpgrade);
    for (int perk : kit->perks) if (perk) line += std::string(" / ") + PERK_NAMES[perk];
    if (!policy.weaponsEditable()) line = std::string("WEAPONS MODE ASSIGNED / ") + line;
    const uikit::Rect info = {row.front().rect.x, row.front().rect.y - 30 * s, row.back().rect.right() - row.front().rect.x, 26 * s};
    hud.rect(info.x, info.y, info.w, info.h, alpha(BACKGROUND, .88f));
    p.centered(info, TYPE_CAPTION, INK, line);
}

// ------------------------------------------------------------------------------------------------- first run
namespace {
struct WelcomeScreen : uikit::Screen {
    FirstRunNotice notice;
    explicit WelcomeScreen(const FirstRunNotice& n) : notice(n) {}
    bool canLeave() const override { return false; }
    void build(uikit::Frame& f, float W, float H) override {
        const float s = uiScale(W, H), y = H * .74f;
        if (notice.askFirewall) {
            f.add(uikit::BUTTON, 1, {W * .5f - 372 * s, y, 360 * s, 56 * s}, "ALLOW LAN PLAY");
            f.add(uikit::BUTTON, 2, {W * .5f + 12 * s, y, 360 * s, 56 * s}, "NOT NOW");
        } else f.add(uikit::BUTTON, 2, {W * .5f - 180 * s, y, 360 * s, 56 * s}, "CONTINUE");
    }
    void paint(uikit::Painter& p) override {
        using namespace uitheme;
        const float s = p.s;
        p.hud.rect(0, 0, p.W, p.H, BACKGROUND);
        const uikit::Rect box = {p.W * .5f - 520 * s, p.H * .18f, 1040 * s, p.H * .5f};
        p.hud.rect(box.x, box.y, box.w, box.h, PANEL);
        p.hud.rect(box.x, box.y, box.w, 3 * s, AMBER);
        p.text(box.x + SPACE_XL * s, box.y + SPACE_L * s, TYPE_TITLE, INK, notice.title, box.w - 2 * SPACE_XL * s, true);
        float y = box.y + 112 * s;
        size_t start = 0;
        while (start < notice.body.size()) {              // one wrapped paragraph per line
            size_t end = notice.body.find('\n', start);
            if (end == std::string::npos) end = notice.body.size();
            y += p.wrapped({box.x + SPACE_XL * s, y, box.w - 2 * SPACE_XL * s, box.bottom() - y}, TYPE_BODY, DIM,
                           notice.body.substr(start, end - start)) + SPACE_M * s;
            start = end + 1;
        }
    }
    void event(uikit::Stack& stack, const uikit::Event& e) override {
        if (e.type != uikit::Event::ACTIVATE && e.type != uikit::Event::BACK) return;
        firstRunFinish(notice, e.type == uikit::Event::ACTIVATE && e.action == 1);
        stack.pop();
    }
};
}

void Game::welcomeOpen(const FirstRunNotice& notice) {
    if (notice.show) welcome.push(std::unique_ptr<uikit::Screen>(new WelcomeScreen(notice)));
}
bool Game::welcomeFrame(float dt) {
    if (welcome.empty()) return false;
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    uikit::playCue(audio, welcome.update(uikit::gatherInput(keys, pressed, clicked, mu.mx, mu.my, 0, dt, (float)width, (float)height)).cue, mute);
    return true;
}
bool Game::welcomeDraw() {
    if (welcome.empty()) return false;
    uikit::Painter p(hud, fontSmall, fontBig, (float)width, (float)height);
    uikit::paintStack(p, welcome);
    return true;
}
