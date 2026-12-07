#pragma once
// What a gameplay HUD widget needs to place itself: the safe area, the one scale and the opacity.
// Build one per frame inside drawHUD:   const HudContext hc = hudContext((float)width, (float)height);
#include "../hud_layout.h"

enum HudAnchor { HA_TOP_LEFT, HA_TOP, HA_TOP_RIGHT, HA_LEFT, HA_CENTER, HA_RIGHT, HA_BOTTOM_LEFT, HA_BOTTOM, HA_BOTTOM_RIGHT };

struct HudContext {
    float W = 0, H = 0;
    float scale = 1;        // screen pixels per 1080p unit, including the player's HUD SCALE
    float opacity = 1;      // player's HUD OPACITY; HUD::flush already applies it, do not multiply it in again
    HudLayout layout;       // the named zones (hud_layout.h); layout.ui is in the older 900 line units
    HudRect safe;
    float px(float units1080) const { return units1080 * scale; }
    // A w x h box (1080p units) pinned to a safe-area anchor; dx / dy (1080p units) always point into the screen
    // (for centred axes they are plain right / down offsets).
    HudRect place(HudAnchor a, float w, float h, float dx = 0, float dy = 0) const {
        const int col = (int)a % 3, row = (int)a / 3;
        HudRect r;
        r.w = px(w); r.h = px(h);
        r.x = col == 0 ? safe.x + px(dx) : col == 1 ? safe.x + (safe.w - r.w) * 0.5f + px(dx) : safe.r() - r.w - px(dx);
        r.y = row == 0 ? safe.y + px(dy) : row == 1 ? safe.y + (safe.h - r.h) * 0.5f + px(dy) : safe.b() - r.h - px(dy);
        return r;
    }
};

inline HudContext hudContext(float W, float H, float opacity = 1.0f) {
    HudContext c;
    c.W = W; c.H = H; c.opacity = opacity;
    c.scale = uiScale(W, H) * hudUserFactor(W, H);
    c.layout = hudLayout(W, H);
    c.safe = c.layout.safe;
    return c;
}
