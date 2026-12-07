// Post-match progression band: weapon XP earned this match, what it unlocked and the medals won.
// Everything comes from the profile (prog::MatchRecord, progression.h) and the host-owned match rows.
#include "game.h"
#include "armory.h"
#include "hud_layout.h"
#include "ui/ui_icons.h"
#include "ui/ui_theme.h"

void Game::pvpDrawProgress(const PvpPostLayout& l) {
    using namespace uitheme;
    const float u = l.ui, y = l.progY;
    auto text = [&](float x, float ty, float scale, float width, const Vec4& c, const std::string& s) {
        hud.text(fontSmall, l.x + x * u, ty, hudFit(scale * u, fontSmall.measure(s, scale * u), width * u), c, s);
    };
    const float sectionX[3] = {20, 490, 810}, sectionW[3] = {460, 310, 310};
    const char* titles[3] = {"WEAPON XP", "UNLOCKS", "MEDALS"};
    for (int i = 0; i < 3; i++) {
        hud.rect(l.x + sectionX[i] * u, y, sectionW[i] * u, 62 * u, Vec4(1, 1, 1, .025f));
        hud.rect(l.x + sectionX[i] * u, y, sectionW[i] * u, 1 * u, alpha(AMBER, .55f));
        text(sectionX[i] + 6, y + 3 * u, .27f, sectionW[i] - 12, DIM, titles[i]);
    }
    auto row = [&](int i) { return y + (15 + i * 15) * u; };

    const auto weapons = prog::matchWeapons(prt.match, prog::g_prof);
    if (weapons.empty()) text(26, row(0), .30f, 440, DIM, "NO WEAPON XP THIS MATCH");
    else if (weapons.size() > 3) text(300, y + 3 * u, .27f, 170, DIM, "+" + std::to_string(weapons.size() - 3) + " MORE WEAPONS");
    for (int i = 0; i < 3 && i < (int)weapons.size(); i++) {
        const auto& w = weapons[i];
        const float ry = row(i);
        text(26, ry, .30f, 146, INK, armory::weaponName(w.weapon));
        text(178, ry, .30f, 58, AMBER, "+" + std::to_string(w.gained) + " XP");
        const float done = w.next > w.from ? clampf(float(w.xp - w.from) / float(w.next - w.from), 0, 1) : 1.0f;
        hud.rect(l.x + 242 * u, ry + 4 * u, 90 * u, 5 * u, Vec4(1, 1, 1, .12f));
        hud.rect(l.x + 242 * u, ry + 4 * u, 90 * u * done, 5 * u, AMBER);
        text(340, ry, .27f, 134, DIM, w.next ? w.nextName + " " + std::to_string(w.next - w.xp) + " XP" : std::string("ALL UNLOCKED"));
    }

    const auto unlocks = prog::matchUnlocks(prt.match, prog::g_prof);
    if (unlocks.empty()) text(496, row(0), .30f, 296, DIM, "NOTHING NEW THIS TIME");
    const int shown = unlocks.size() > 3 ? 2 : (int)unlocks.size();
    for (int i = 0; i < shown; i++) {
        uiIcon(hud, ICON_CHECK, l.x + 502 * u, row(i) + 7 * u, 11 * u, GREEN);
        text(513, row(i), .30f, 280, INK, unlocks[i]);
    }
    if ((int)unlocks.size() > shown) text(513, row(2), .30f, 280, DIM, "+" + std::to_string(unlocks.size() - shown) + " MORE");

    struct Medal { const char* name; int count; UiIcon icon; };
    std::vector<Medal> medals;
    auto medal = [&](const char* name, int count, UiIcon icon) { if (count > 0) medals.push_back({name, count, icon}); };
    if (const auto* me = pvpm.find(pvpLocalId())) {
        medal("MVP", pvpm.summary().mvpId == me->id ? 1 : 0, ICON_OBJECTIVE);
        medal("MULTI KILL", prt.match.multi[2], ICON_MEDAL_MULTIKILL);
        medal("TRIPLE KILL", prt.match.multi[1], ICON_MEDAL_MULTIKILL);
        medal("DOUBLE KILL", prt.match.multi[0], ICON_MEDAL_MULTIKILL);
        if (prt.match.bestStreak >= 3) medals.push_back({"BEST STREAK", prt.match.bestStreak, ICON_MEDAL_STREAK});
        medal("HEADSHOT", me->headshots, ICON_MEDAL_HEADSHOT);
        medal("REVENGE", me->teamwork.revenge, ICON_MEDAL_REVENGE);
        medal("SAVIOR", me->teamwork.savior, ICON_MEDAL_ASSIST);
        medal("ASSIST", me->teamwork.assists, ICON_MEDAL_ASSIST);
        medal("RECON ASSIST", me->teamwork.recon, ICON_MEDAL_ASSIST);
    }
    if (medals.empty()) text(816, row(0), .30f, 296, DIM, "NO MEDALS THIS MATCH");
    const int cells = medals.size() > 6 ? 5 : (int)medals.size();
    for (int i = 0; i < cells; i++) {
        const float x = 810 + (i % 2) * 155.0f, ry = row(i / 2);
        uiIcon(hud, medals[i].icon, l.x + (x + 12) * u, ry + 7 * u, 13 * u, AMBER);
        text(x + 23, ry, .29f, 128, INK, std::string(medals[i].name) + (medals[i].count > 1 ? "  x" + std::to_string(medals[i].count) : ""));
    }
    if ((int)medals.size() > cells) text(810 + 155 + 23, row(2), .29f, 128, DIM, "+" + std::to_string(medals.size() - cells) + " MORE");
}
