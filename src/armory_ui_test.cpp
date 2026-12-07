// Loadouts screen, picker and Gunsmith driven through the real input path.
#include "game.h"
#include "armory_ui.h"
#include "menu_layout.h"
#include "mapdef.h"
#include <memory>
#include <set>

struct ArmoryUiAccess {
    static int run() {
        using namespace armory;
        const auto savedProfile = prog::g_prof;
        const bool savedDirty = prog::g_profDirty, savedReadOnly = prog::g_profReadOnly;
        const int savedOperator = g_set.skin;
        prog::g_prof = prog::Profile(); prog::g_profReadOnly = true; g_set.skin = 0;
        std::unique_ptr<Game> ptr(new Game());
        Game& g = *ptr; g.mute = true; g.state = ST_MENU; g.width = 1920; g.height = 1080;
        int failed = 0, checks = 0;
        auto check = [&](bool ok, const char* name) { ++checks; if (!ok) { ++failed; logLine("[armory-ui-test] FAIL %s", name); } };
        auto frame = [&](int key) { g.clearGameplayInput(); if (key) g.pressed[key] = true; g.arsenalFrame(.016f); };
        auto action = [&](int a, int value = 0) {
            g.clearGameplayInput();
            if (g.classStack.empty()) return;
            g.classStack.top()->state.focus(a, value);
            g.pressed[VK_RETURN] = true;
            g.arsenalFrame(.016f);
        };
        auto& inv = prog::g_prof.inventory;

        g.curWeapon = W_M24; g.weapons[W_M24].mag = 2;
        g.armoryOpen();
        check(g.armoryVisible() && g.classStack.depth() == 1, "Loadouts opens from the front end");
        const std::string before = prog::serialize(prog::g_prof);
        action(CA_SLOT, CS_PRIMARY);
        check(g.classStack.depth() == 2 && before == prog::serialize(prog::g_prof) && g.weapons[W_M24].mag == 2, "opening a picker changes nothing");
        g.inputKey(VK_ESCAPE, true, false);
        check(g.classStack.depth() == 1 && g.armoryVisible(), "Escape returns from the picker to the class");

        // every control of every page is inside the screen, and fixed ones never overlap
        for (int page = 0; page < 3; ++page) {
            if (page) action(page == 1 ? CA_SLOT : CA_GUNSMITH, 0);
            for (const auto& size : {std::make_pair(1280.f, 720.f), std::make_pair(1920.f, 1080.f), std::make_pair(1600.f, 900.f)}) {
                uikit::Frame f;
                g.classStack.top()->build(f, size.first, size.second);
                bool bounds = true, distinct = true;
                for (size_t i = 0; i < f.controls.size(); ++i) {
                    const auto& a = f.controls[i];
                    if (a.region >= 0) continue;
                    bounds &= a.rect.x >= 0 && a.rect.y >= 0 && a.rect.right() <= size.first + .5f && a.rect.bottom() <= size.second + .5f;
                    for (size_t j = 0; j < i; ++j) {
                        const auto& b = f.controls[j];
                        if (b.region >= 0) continue;
                        distinct &= !(a.rect.x < b.rect.right() - .5f && b.rect.x < a.rect.right() - .5f && a.rect.y < b.rect.bottom() - .5f && b.rect.y < a.rect.bottom() - .5f);
                    }
                }
                check(bounds, "controls fit the screen");
                check(distinct, "controls do not overlap");
            }
            if (page) g.inputKey(VK_ESCAPE, true, false);
        }

        {   // weapon search and the ALL / OWNED / LOCKED filter
            action(CA_SLOT, CS_PRIMARY);
            auto listed = [&]() {
                uikit::Frame f; g.classStack.top()->build(f, 1920, 1080);
                std::vector<int> out;
                for (const auto& k : f.controls) if (k.action == CA_PICK) out.push_back(k.value);
                return out;
            };
            auto matches = [&](const std::vector<int>& ids, const std::string& q) {
                for (int w : ids) if (std::string(weaponName(w)).find(q) == std::string::npos) return false;
                return !ids.empty();
            };
            const std::vector<int> all = listed();
            const std::string name = weaponName(W_M134);
            const std::string q = name.substr(0, 3);
            frame(VK_OEM_2);
            check(g.classStack.top()->state.editing && g.classStack.top()->state.focusAction == CA_SEARCH, "slash starts a weapon search");
            for (char ch : q) frame((unsigned char)(ch == '-' ? VK_OEM_MINUS : ch));
            const std::vector<int> found = listed();
            check(matches(found, q) && found.size() < all.size(), "the list narrows while typing");
            frame(VK_RETURN);
            check(!g.classStack.top()->state.editing && listed() == found && g.classStack.top()->state.focusAction == CA_PICK, "Enter keeps the search and focuses the first result");
            action(CA_CATEGORY, SNIPER);
            check(listed().size() < found.size() || found.size() == 0, "search and category combine");
            action(CA_CATEGORY, -1);
            action(CA_SEARCH); frame(VK_DELETE); frame(VK_RETURN);
            check(listed() == all, "clearing the search restores every weapon");
            action(CA_FILTER, PICK_OWNED);
            const std::vector<int> owned = listed();
            action(CA_FILTER, PICK_LOCKED);
            const std::vector<int> lockedList = listed();
            bool split = owned.size() + lockedList.size() == all.size();
            for (int w : owned) split &= ownsWeapon(inv, w);
            for (int w : lockedList) split &= !ownsWeapon(inv, w);
            check(split, "OWNED and LOCKED split the arsenal");
            action(CA_FILTER, PICK_ALL);
            action(CA_SEARCH); for (int i = 0; i < 8; ++i) frame('Q'); frame(VK_RETURN);
            check(listed().empty(), "an unmatched search shows an empty list");
            g.inputKey(VK_ESCAPE, true, false);
            check(g.classStack.depth() == 1, "Escape still leaves the picker");
        }

        const int original = inv.loadouts[0].build[0].weapon;
        action(CA_SLOT, CS_PRIMARY); action(CA_PICK, W_M134);
        check(inv.loadouts[0].build[0].weapon == W_M134 && inv.active == 0 && g.classStack.depth() == 1, "primary swap is two steps and auto-saves");
        check(g.armoryUi.saveFailed && prog::g_profDirty, "a read-only save reports the failure and stays dirty");
        action(CA_UNDO);
        check(inv.loadouts[0].build[0].weapon == original, "undo restores the previous weapon");
        action(CA_CLASS, 1);
        check(inv.active == 1, "selecting a class makes it active");
        action(CA_CLASS, PRESET_BASE + 1);
        action(CA_SLOT, CS_PRIMARY);
        check(inv.active == PRESET_BASE + 1 && g.classStack.depth() == 1, "presets are read-only");
        action(CA_COPY_PRESET);
        check(inv.loadouts.size() == 4 && inv.active == 3 && inv.loadouts[3].build[0].weapon == presetLoadout(1).build[0].weapon, "a preset copies into a custom class");
        action(CA_DELETE); g.inputKey(VK_ESCAPE, true, false);
        check(inv.loadouts.size() == 4 && g.armoryVisible(), "Escape cancels the delete dialog only");
        action(CA_DELETE); frame(VK_RIGHT); frame(VK_RETURN);
        check(inv.loadouts.size() == 3, "confirmed delete removes the class");

        action(CA_CLASS, 0);
        action(CA_SLOT, CS_PRIMARY); action(CA_PICK, W_M134);
        action(CA_GUNSMITH, 0); action(CA_ATTACH_SLOT, BARREL); action(CA_OPTION, LONG_BARREL);
        check(inv.loadouts[0].build[0].attachments[BARREL] == 0, "a locked attachment cannot be equipped");
        grantAttachment(inv, W_M134, LONG_BARREL);
        action(CA_OPTION, LONG_BARREL);
        check(inv.loadouts[0].build[0].attachments[BARREL] == LONG_BARREL && g.classStack.depth() == 2, "an owned attachment equips and auto-saves");
        g.inputKey(VK_ESCAPE, true, false); g.inputKey(VK_ESCAPE, true, false);
        check(!g.armoryVisible() && g.classStack.empty(), "Escape leaves the editor from the class page");

        g.gameMode = MODE_DEATHMATCH; g.pvpSel = PVP_EVOLUTION;
        g.armoryOpen(PG_PLAY);
        action(CA_SLOT, CS_PRIMARY);
        check(g.classStack.depth() == 1 && g.armoryUi.notice.find("MODE ASSIGNED") == 0, "a mode-assigned slot explains why it is locked");
        g.armoryClose();

        g.gameMode = MODE_SURVIVAL; g.state = ST_PAUSE; g.player.health = 100;
        g.armoryOpen();
        action(CA_SLOT, CS_SECONDARY); g.inputKey(VK_ESCAPE, true, false);
        g.keys['W'] = true; g.mouseDown[0] = true; g.inputKey(VK_ESCAPE, true, false);
        check(g.state == ST_PAUSE && g.mu.pausePage == 0 && !g.keys['W'] && !g.mouseDown[0], "closing returns to pause and clears gameplay input");

        UiState orbit;
        uiOrbit(orbit, 100, 100, 100);
        check(std::isfinite(orbit.yaw) && std::fabs(orbit.yaw) <= 3.142f && orbit.pitch == 1.15f && orbit.zoom == 1.65f, "orbit is bounded");

        {   // Loadouts over the post-match results: ready state and the countdown carry on underneath
            std::unique_ptr<Game> over(new Game());
            Game& m = *over; m.mute = true; m.width = 1280; m.height = 720;
            m.mapIndex = mapDefByKey("foundry")->id; m.gameMode = MODE_PRACTICE; m.resetGame(); m.state = ST_PLAY; m.pvpStart(PVP_TDM);
            m.pvpm.over = true; m.pvpm.winnerTeam = 0; m.pvpPostUpdate(0); m.pvpPost.age = 1;
            auto openResults = [&]() { m.clearGameplayInput(); m.pressed[g_set.key[ACT_CHANGE_CLASS]] = true; m.pvpPostInput(); m.clearGameplayInput(); };
            m.pvpPostRequest(1, m.pvpm.epoch, ++m.pvpPost.request, 0, 1); m.pvpPostUpdate(.05f);
            openResults();
            check(m.armoryVisible() && m.pvpPost.loadouts && m.state == ST_PLAY && !m.classStack.empty(), "Loadouts opens over the results");
            m.pressed[VK_RETURN] = true; m.arsenalFrame(.016f); m.clearGameplayInput();
            m.pvpPostUpdate(.1f);
            check(m.pvpPost.lobby.p[0].ready && m.pvpPost.lobby.countdown > 0 && m.pvpPost.lobby.countdown < 5, "the countdown runs while the editor is open");
            m.inputKey(VK_ESCAPE, true, false); if (m.classStack.depth()) m.inputKey(VK_ESCAPE, true, false);
            check(!m.armoryVisible() && m.pvpm.over && m.pvpPost.open && m.pvpPost.lobby.p[0].ready, "Back returns to the results with ready intact");
            openResults();
            m.inputKey(g_set.key[ACT_CHANGE_CLASS], true, false);
            check(!m.armoryVisible() && m.pvpm.over, "the class key closes it again");
            openResults();
            for (int i = 0; i < 80 && m.pvpm.over; ++i) m.pvpPostUpdate(.1f);
            check(!m.pvpm.over && !m.pvpPost.loadouts && !m.armoryVisible() && m.classStack.empty() && !m.deathLoadoutOpen, "the next round starts and drops the editor");
            m.pvpStop();
        }

        prog::g_prof = savedProfile; prog::g_profDirty = savedDirty; prog::g_profReadOnly = savedReadOnly; g_set.skin = savedOperator;
        logLine("[armory-ui-test] %d checks, %d failures", checks, failed);
        return failed;
    }
};

int runArmoryUiTests() { return ArmoryUiAccess::run(); }
