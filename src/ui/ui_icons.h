#pragma once
// Icon atlas (SVG sources in assets/ui/icons, baked by tools/bake-ui.ps1) and keyboard / controller prompt glyphs.
#include "../render.h"

// Append only. The order matches UI_ICON_NAMES in ui_icons.cpp (= the SVG file names).
enum UiIcon {
    ICON_FRAG, ICON_FLASH, ICON_SMOKE, ICON_DECOY, ICON_KNIFE,
    ICON_DRONE, ICON_SENTRY, ICON_DSHK, ICON_ANTIAIR,
    ICON_PERK_RELOAD, ICON_PERK_SPRINT, ICON_PERK_REGEN, ICON_PERK_SILENT, ICON_PERK_SCAVENGER,
    ICON_PERK_OVERKILL, ICON_PERK_GHOST, ICON_PERK_TRACKER, ICON_PERK_HARDENED,
    ICON_UAV, ICON_COUNTER_UAV, ICON_CARE_PACKAGE, ICON_AIRSTRIKE, ICON_GUNSHIP,
    ICON_FLAG, ICON_HARDPOINT, ICON_BOMB, ICON_DOGTAG, ICON_EXTRACT, ICON_OBJECTIVE,
    ICON_MEDAL_HEADSHOT, ICON_MEDAL_MULTIKILL, ICON_MEDAL_STREAK, ICON_MEDAL_REVENGE, ICON_MEDAL_ASSIST,
    ICON_PING_ENEMY, ICON_PING_MOVE, ICON_PING_ITEM, ICON_PING_DANGER,
    ICON_SKULL, ICON_HEALTH, ICON_ARMOR, ICON_ARMOR_BREAK, ICON_AMMO, ICON_STAMINA, ICON_LOCK, ICON_CHECK, ICON_ARROW,
    ICON_PAD_START, ICON_PAD_BACK, ICON_PAD_DPAD_UP, ICON_PAD_DPAD_DOWN, ICON_PAD_DPAD_LEFT, ICON_PAD_DPAD_RIGHT,
    ICON_SHOCK, ICON_EMP, ICON_STIM, ICON_AMMO_CRATE,
    // Evolution messages, boxes and effects
    ICON_EVO_HAND, ICON_EVO_CROWN, ICON_EVO_GIFT, ICON_EVO_CHICKEN, ICON_EVO_JETPACK, ICON_EVO_DISCO, ICON_EVO_CUP, ICON_EVO_MOON, ICON_EVO_SNOW, ICON_EVO_BUBBLE,
    ICON_EVO_PARTY, ICON_EVO_TROPHY, ICON_EVO_BIGHEAD, ICON_EVO_TINY, ICON_EVO_EYE, ICON_EVO_SWAP, ICON_EVO_DICE, ICON_EVO_CLOCK, ICON_EVO_HIC, ICON_EVO_SPRING,
    ICON_COUNT
};
extern const char* const UI_ICON_NAMES[ICON_COUNT];

// Square icon of `size` pixels centred on (cx, cy). angle rotates it (radians, clockwise; for ICON_ARROW pass
// ScreenMarker::angle). outlinePx > 0 adds a dark outline. Without the atlas a plain diamond is drawn instead.
void uiIcon(HUD& hud, UiIcon icon, float cx, float cy, float size, const Vec4& color, float outlinePx = 0, float angle = 0);

// ---- input prompts. (x, y) is the top left, h the glyph height; the draw calls return the width used. ----
enum UiPad {
    PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_LT, PAD_RT, PAD_LS, PAD_RS,
    PAD_DPAD_UP, PAD_DPAD_DOWN, PAD_DPAD_LEFT, PAD_DPAD_RIGHT, PAD_START, PAD_BACK, PAD_COUNT
};
float uiKeycapWidth(const Font& f, const std::string& label, float h);
float uiKeycap(HUD& hud, const Font& f, float x, float y, float h, const std::string& label, float alpha = 1.0f);
float uiPadWidth(const Font& f, UiPad button, float h);
float uiPadGlyph(HUD& hud, const Font& f, float x, float y, float h, UiPad button, float alpha = 1.0f);
// XInput button mask (pad.h bindings, 0x1000 = A ...) -> glyph; PAD_COUNT when unknown.
UiPad uiPadFromMask(unsigned short mask);
