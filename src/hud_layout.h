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
    HE_SCORE, HE_KILLFEED, HE_NOTICES, HE_STATS,                  // score bar, feed, notices (left column); fps/ping (top right)
    HE_VITALS,                                                    // bottom left
    HE_SLOTS, HE_AMMO, HE_GRENADE,                                // bottom right stack (top to bottom)
    HE_HELP,                                                      // bottom centre (full width band, everything else sits above it)
    HE_RETICLE, HE_PROMPT,                                        // screen centre: crosshair, hit feedback, reload / low ammo text; interact / respawn prompt
    HE_STREAKS,                                                   // right side, above the weapon stack
    HE_MEDALS,                                                    // lower centre: medal cards + XP popups
    HE_COUNT
};

struct HudRect {
    float x = 0, y = 0, w = 0, h = 0;
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w * 0.5f; }
};

inline bool hudOverlap(const HudRect& a, const HudRect& c) {
    const float e = 0.01f;
    return a.x < c.r() - e && c.x < a.r() - e && a.y < c.b() - e && c.y < a.b() - e;
}

// The player's HUD SCALE (0.7..1.3). Set by Game::render around the gameplay HUD only (1 for menus and anything with
// hit targets). It is applied to the layout itself, so panels, text and spacing shrink or grow together and stay
// anchored to the safe area. Above 1 it is capped so the top stack still clears the reticle.
inline float g_hudScale = 1.0f;
inline float hudUiBase(float W, float H) { return std::max(0.7f, uiScale(W, H) * 1.2f); }   // 900 line units
inline float hudUi(float W, float H) {
    float u = hudUiBase(W, H);
    if (g_hudScale > 1.0f) return std::min(std::min(u * g_hudScale, std::max(u, H / 864.0f)), std::max(u, W / 1250.0f));
    return u * g_hudScale;
}
inline float hudUserFactor(float W, float H) { return hudUi(W, H) / hudUiBase(W, H); }
// For HUD panels authored against a 1280x720 canvas.
inline float hud720(float W, float H) { return uiScale(W, H) * 1.5f * hudUserFactor(W, H); }

struct HudLayout {
    float W = 0, H = 0, ui = 1, m = 24;
    HudRect safe;
    HudRect e[HE_COUNT];
    HudRect weaponMenu;     // X quick menu (modal; the left column + banner are hidden while it is open)
    HudRect summary;        // end-of-wave card (modal-ish: sits under the top stack, over the reticle on purpose)
    const HudRect& operator[](int i) const { return e[i]; }
};

inline const char* hudElName(int i) {
    static const char* n[HE_COUNT] = {"minimap", "teammates", "powerups", "compass", "status", "objective", "boss", "banner",
                                      "score", "killfeed", "notices", "stats", "vitals", "slots", "ammo", "grenade", "help", "reticle", "prompt", "streaks", "medals"};
    return (i >= 0 && i < HE_COUNT) ? n[i] : "?";
}

inline HudLayout hudLayout(float W, float H) {
    HudLayout L;
    L.W = W; L.H = H;
    const float ui = L.ui = hudUi(W, H);
    const float m = L.m = 24.0f * ui;
    float sw = std::min(W - 2 * m, H * (16.0f / 9.0f) - 2 * m);
    L.safe = {(W - sw) * 0.5f, m, sw, H - 2 * m};
    const float x0 = L.safe.x, x1 = L.safe.r(), y0 = L.safe.y, y1 = L.safe.b(), cx = W * 0.5f, cy = H * 0.5f;
    auto R = [](float x, float y, float w, float h) { HudRect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; };

    // left column: minimap, score / timer bar attached below, kill feed, notices, teammates
    L.e[HE_MINIMAP]   = R(x0, y0, 180 * ui, 180 * ui);
    L.e[HE_SCORE]     = R(x0, L.e[HE_MINIMAP].b() + 4 * ui, 180 * ui, 40 * ui);
    L.e[HE_KILLFEED]  = R(x0, L.e[HE_SCORE].b() + 6 * ui, 340 * ui, 112 * ui);
    L.e[HE_NOTICES]   = R(x0, L.e[HE_KILLFEED].b() + 4 * ui, 300 * ui, 60 * ui);
    L.e[HE_TEAMMATES] = R(x0, L.e[HE_NOTICES].b() + 6 * ui, 190 * ui, 130 * ui);
    // top centre stack
    L.e[HE_COMPASS]   = R(cx - 215 * ui, y0, 430 * ui, 30 * ui);
    L.e[HE_STATUS]    = R(cx - 180 * ui, L.e[HE_COMPASS].b() + 6 * ui, 360 * ui, 62 * ui);
    L.e[HE_OBJECTIVE] = R(cx - 180 * ui, L.e[HE_STATUS].b() + 4 * ui, 360 * ui, 32 * ui);
    L.e[HE_BOSS]      = R(cx - 210 * ui, L.e[HE_OBJECTIVE].b() + 4 * ui, 420 * ui, 48 * ui);
    L.e[HE_BANNER]    = R(cx - 230 * ui, L.e[HE_BOSS].b() + 6 * ui, 460 * ui, 86 * ui);
    // top right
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
    L.e[HE_STREAKS]   = R(x1 - 170 * ui, L.e[HE_SLOTS].y - 42 * ui - 120 * ui, 170 * ui, 120 * ui);   // above the knife plate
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
