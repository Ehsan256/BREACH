#pragma once
// Single source of the DESIGN.md tokens: colours, team palettes (with colourblind variants), spacing, type, motion
// and the one UI scale rule. Pure data (no Game, no GL).
#include "../math.h"

// ---- scale ------------------------------------------------------------------------------------------------------
// The one rule: 1 unit = 1 pixel on a 1920x1080 screen, limited by the tighter axis, clamped.
// New UI authors sizes in these units and multiplies by uiScale(). Gameplay HUD code goes through hud_layout.h /
// hud_context.h, which add the player's HUD SCALE on top of this.
inline float uiScale(float W, float H) { return clampf(std::min(W / 1920.0f, H / 1080.0f), 0.5f, 2.0f); }

namespace uitheme {

// ---- colours (DESIGN.md front matter) ---------------------------------------------------------------------------
inline const Vec4 INK(0.95f, 0.94f, 0.89f, 1.0f);          // primary text
inline const Vec4 DIM(0.65f, 0.72f, 0.69f, 1.0f);          // secondary text
inline const Vec4 AMBER(0.95f, 0.62f, 0.24f, 1.0f);        // focus, actions, pending work
inline const Vec4 GREEN(0.49f, 0.86f, 0.59f, 1.0f);        // owned / equipped / better
inline const Vec4 RED(0.98f, 0.56f, 0.46f, 1.0f);          // worse / destructive
inline const Vec4 PANEL(0.045f, 0.064f, 0.060f, 1.0f);
inline const Vec4 BACKGROUND(0.019f, 0.028f, 0.026f, 1.0f);
inline const Vec4 ON_AMBER(0.04f, 0.05f, 0.05f, 1.0f);     // dark text on an amber fill
inline const Vec4 OUTLINE(0.0f, 0.0f, 0.0f, 0.85f);        // text / icon outline over the live world
inline Vec4 alpha(const Vec4& c, float a) { return Vec4(c.x, c.y, c.z, c.w * a); }
constexpr float HUD_PANEL_ALPHA = 0.72f;                   // one panel opacity for gameplay HUD backings

// ---- spacing / type / motion (1080p units, seconds) -------------------------------------------------------------
constexpr float SPACE_XS = 4, SPACE_S = 8, GUTTER = 12, SPACE_M = 16, MARGIN = 24, SPACE_L = 32, SPACE_XL = 48;
constexpr float TYPE_DISPLAY = 64, TYPE_TITLE = 40, TYPE_HEADING = 28, TYPE_BODY = 20, TYPE_LABEL = 17, TYPE_CAPTION = 14;
// HUD::text takes a scale relative to the font's own pixel height (72 big, 30 small): textScale(TYPE_BODY, 30) * uiScale().
inline float textScale(float size1080, float fontPixelHeight) { return size1080 / fontPixelHeight; }
constexpr float MOTION_FAST = 0.12f, MOTION_PAGE = 0.16f, MOTION_SLOW = 0.20f;

// ---- team palettes ----------------------------------------------------------------------------------------------
enum Colorblind { CB_OFF = 0, CB_PROTANOPIA, CB_DEUTERANOPIA, CB_TRITANOPIA, CB_COUNT };
inline const char* colorblindName(int mode) {
    static const char* n[CB_COUNT] = {"OFF", "PROTANOPIA", "DEUTERANOPIA", "TRITANOPIA"};
    return (mode >= 0 && mode < CB_COUNT) ? n[mode] : n[0];
}
struct TeamPalette { Vec4 friendly, enemy, neutral, squad, objective; };
inline TeamPalette palette(int mode) {
    const Vec4 neutral(0.94f, 0.95f, 0.92f, 1.0f);
    switch (mode) {
        case CB_PROTANOPIA:   return {Vec4(0.34f, 0.62f, 1.0f, 1), Vec4(1.0f, 0.76f, 0.10f, 1), neutral, Vec4(0.55f, 0.92f, 1.0f, 1), Vec4(0.95f, 0.45f, 0.95f, 1)};
        case CB_DEUTERANOPIA: return {Vec4(0.30f, 0.58f, 1.0f, 1), Vec4(1.0f, 0.60f, 0.08f, 1), neutral, Vec4(0.60f, 0.88f, 1.0f, 1), Vec4(0.98f, 0.92f, 0.35f, 1)};
        case CB_TRITANOPIA:   return {Vec4(0.15f, 0.86f, 0.80f, 1), Vec4(1.0f, 0.24f, 0.48f, 1), neutral, Vec4(0.62f, 0.95f, 0.70f, 1), Vec4(0.96f, 0.96f, 0.96f, 1)};
        default:              return {Vec4(0.45f, 0.68f, 1.0f, 1), Vec4(1.0f, 0.30f, 0.30f, 1), neutral, GREEN, AMBER};
    }
}

}  // namespace uitheme
