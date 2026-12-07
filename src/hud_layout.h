#pragma once
// HUD layout system: one place that owns every in-game HUD rectangle.
//
//  - All sizes are in "ui" units (900 line units) derived from the one scale rule uiScale() in ui/ui_theme.h, times the
//    player's HUD SCALE.
//  - A safe area (margin 24 ui, and never wider than a 16:9 frame so ultrawide HUDs stay near the centre) bounds every element.
//  - Named anchor zones:  TL minimap, score / timer bar, kill feed, notices, teammates | TC compass, wave/objective strip,
//    boss bar, banner | TR fps/ping | R scorestreaks | BL vitals + power-ups | BR slots, ammo, equipment | BC help row |
//    centre reticle + prompt, medals / XP popups below it.
//  - Pure data / pure math (no Game, no GL) so --hudtest can verify "no overlap, all inside the safe area" headless.
#include <algorithm>
#include "ui/ui_theme.h"

enum HudEl {
    HE_MINIMAP = 0, HE_TEAMMATES, HE_POWERUPS,                    // left column
    HE_COMPASS, HE_STATUS, HE_OBJECTIVE, HE_BOSS, HE_BANNER,      // top centre stack (status = wave / zombies / mode, or the PvP score strip)
    HE_SCORE, HE_KILLFEED, HE_NOTICES, HE_STATS,                  // top right
    L.e[HE_STATS]     = R(x1 - 170 * ui, y0, 170 * ui, 16 * ui);
    // bottom: the help band owns the very bottom, everything else is stacked above it
    float hw = std::min(sw, 1100.0f * ui);
    L.e[HE_HELP]      = R(cx - hw * 0.5f, y1 - 18 * ui, hw, 18 * ui);
    const float bot = L.e[HE_HELP].y - 6 * ui;
    L.e[HE_VITALS]    = R(x0, bot - 64 * ui, 330 * ui, 64 * ui);
    L.e[HE_POWERUPS]  = R(x0, L.e[HE_VITALS].y - 6 * ui - 170 * ui, 190 * ui, 170 * ui);
    L.e[HE_GRENADE]   = R(x1 - 300 * ui, bot - 54 * ui, 300 * ui, 54 * ui);
    L.e[HE_AMMO]      = R(x1 - 300 * ui, L.e[HE_GRENADE].y - 8 * ui - 110 * ui, 300 * ui, 110 * ui);
    L.e[HE_SLOTS]     = R(x1 - 300 * ui, L.e[HE_AMMO].y - 6 * ui - 24 * ui, 300 * ui, 24 * ui);
    L.e[HE_STREAKS]   = R(x1 - 170 * ui, L.e[HE_SLOTS].y - 10 * ui - 120 * ui, 170 * ui, 120 * ui);
    // centre
    L.e[HE_RETICLE]   = R(cx - 130 * ui, cy - 130 * ui, 260 * ui, 260 * ui);
    L.e[HE_PROMPT]    = R(cx - 170 * ui, cy + 152 * ui, 340 * ui, 26 * ui);
    L.e[HE_MEDALS]    = R(cx - 150 * ui, L.e[HE_PROMPT].b() + 6 * ui, 300 * ui, 130 * ui);
    // modal pieces
    float my0 = L.e[HE_BOSS].b() + 6 * ui, my1 = L.e[HE_VITALS].y - 6 * ui;
    float mh = std::min(my1 - my0 - 24 * ui, std::min(H * 0.70f, 600.0f * std::min(ui, 1.5f)));
    float mw = std::min(W * 0.60f, 820.0f * std::min(ui, 1.5f));
    mw = std::min(mw, L.e[HE_GRENADE].x - 12 * ui - x0);
    L.weaponMenu = R(x0, my0, mw, mh);
    L.summary = R(cx - 190 * ui, std::max(H * 0.335f, L.e[HE_BANNER].b() + 8 * ui), 380 * ui, 196 * ui);
    return L;
}

// shrink a text scale so a string of measured width `w` (at `scale`) fits `maxW`
inline float hudFit(float scale, float w, float maxW) { return (w > maxW && w > 0.0f) ? scale * (maxW / w) : scale; }
