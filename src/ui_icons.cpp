// See ui/ui_icons.h.
#include "ui/ui_icons.h"
#include "ui/ui_atlas.h"
#include "ui/ui_theme.h"

const char* const UI_ICON_NAMES[ICON_COUNT] = {
    "frag", "flash", "smoke", "decoy", "knife",
    "drone", "sentry", "dshk", "antiair",
    "perk_reload", "perk_sprint", "perk_regen", "perk_silent", "perk_scavenger",
    "perk_overkill", "perk_ghost", "perk_tracker", "perk_hardened",
    "uav", "counter_uav", "care_package", "airstrike", "gunship",
    "flag", "hardpoint", "bomb", "dogtag", "extract", "objective",
    "medal_headshot", "medal_multikill", "medal_streak", "medal_revenge", "medal_assist",
    "ping_enemy", "ping_move", "ping_item", "ping_danger",
    "skull", "health", "armor", "armor_break", "ammo", "stamina", "lock", "check", "arrow",
    "pad_start", "pad_back", "pad_dpad_up", "pad_dpad_down", "pad_dpad_left", "pad_dpad_right",
    "shock", "emp", "stim", "ammo_crate",
    "evo_hand", "evo_crown", "evo_gift", "evo_chicken", "evo_jetpack", "evo_disco", "evo_cup", "evo_moon", "evo_snow", "evo_bubble",
    "evo_party", "evo_trophy", "evo_bighead", "evo_tiny", "evo_eye", "evo_swap", "evo_dice", "evo_clock", "evo_hic", "evo_spring"
};

namespace {
struct IconAtlas {
    bool tried = false;
    GLuint tex = 0;
    SdfAtlas data;
    int entry[ICON_COUNT];
};
IconAtlas& iconAtlas() {
    static IconAtlas a;
    if (!a.tried && glGenerateMipmap) {          // not before a GL context exists
        a.tried = true;
        for (int& e : a.entry) e = -1;
        if (uiLoadSdfAtlas("assets/ui/icons", a.data)) {
            a.tex = uiUploadSdfAtlas(a.data);
            for (size_t i = 0; i < a.data.entries.size(); i++)
                for (int k = 0; k < ICON_COUNT; k++)
                    if (a.data.entries[i].name == UI_ICON_NAMES[k]) a.entry[k] = (int)i;
        }
    }
    return a;
}
}

void uiIcon(HUD& hud, UiIcon icon, float cx, float cy, float size, const Vec4& color, float outlinePx, float angle) {
    if (icon < 0 || icon >= ICON_COUNT || size <= 0) return;
    IconAtlas& a = iconAtlas();
    const float c = std::cos(angle), s = std::sin(angle);
    auto turn = [&](float x, float y) { return Vec2(cx + x * c - y * s, cy + x * s + y * c); };
    if (!a.tex || a.entry[icon] < 0) {
        const float r = size * 0.4f;
        const Vec2 p[4] = {turn(0, -r), turn(r, 0), turn(0, r), turn(-r, 0)};
        const Vec4 col[4] = {color, color, color, color};
        hud.quad(p, col);
        return;
    }
    const SdfAtlas::Entry& e = a.data.entries[a.entry[icon]];
    const float perPx = size / a.data.em;                       // screen pixels per atlas pixel
    const float x0 = e.ox * perPx - size * 0.5f, y0 = e.oy * perPx - size * 0.5f, x1 = x0 + e.w * perPx, y1 = y0 + e.h * perPx;
    const float u0 = e.x / a.data.w, v0 = e.y / a.data.h, u1 = (e.x + e.w) / a.data.w, v1 = (e.y + e.h) / a.data.h;
    hud.setTextureSDF(a.tex);
    auto emit = [&](const Vec4& col, float edge) {
        const Vec2 p[4] = {turn(x0, y0), turn(x1, y0), turn(x1, y1), turn(x0, y1)};
        const float uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
        for (int k = 0; k < 4; k++) hud.verts.push_back({p[k].x, p[k].y, uv[k][0], uv[k][1], col.x, col.y, col.z, col.w, edge});
    };
    if (outlinePx > 0) emit(uitheme::alpha(uitheme::OUTLINE, color.w), uiSdfEdge(outlinePx, perPx));
    emit(color, 0);
}

// ------------------------------------------------------------------ input prompts
namespace {
float labelScale(const Font& f, float h) { return f.pixelHeight > 0 ? h * 0.68f / f.pixelHeight : 0.0f; }
// text centred in a box, using the capital height so uppercase labels sit in the optical middle
void boxLabel(HUD& hud, const Font& f, float cx, float cy, float h, const std::string& s, const Vec4& color) {
    const float scale = labelScale(f, h);
    hud.centered(f, cx, cy - scale * f.pixelHeight * 0.56f, scale, color, s, false);
}
const char* const PAD_LABELS[PAD_COUNT] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "L", "R", "", "", "", "", "", ""};
}

float uiKeycapWidth(const Font& f, const std::string& label, float h) {
    return std::max(h, f.measure(label, labelScale(f, h)) + h * 0.55f);
}

float uiKeycap(HUD& hud, const Font& f, float x, float y, float h, const std::string& label, float alpha) {
    const float w = uiKeycapWidth(f, label, h), t = std::max(1.0f, h * 0.07f);
    hud.rect(x, y, w, h, uitheme::alpha(uitheme::PANEL, 0.92f * alpha));
    hud.outline(x, y, w, h, t, uitheme::alpha(uitheme::DIM, alpha));
    hud.rect(x, y + h - t * 2.2f, w, t * 2.2f, uitheme::alpha(uitheme::DIM, alpha));   // key "lip"
    boxLabel(hud, f, x + w * 0.5f, y + h * 0.46f, h, label, uitheme::alpha(uitheme::INK, alpha));
    return w;
}

float uiPadWidth(const Font& f, UiPad b, float h) {
    if (b >= PAD_LB && b <= PAD_RT) return std::max(h * 1.4f, f.measure(PAD_LABELS[b], labelScale(f, h)) + h * 0.6f);
    return h;
}

float uiPadGlyph(HUD& hud, const Font& f, float x, float y, float h, UiPad b, float alpha) {
    if (b < 0 || b >= PAD_COUNT) return 0;
    const float w = uiPadWidth(f, b, h), cx = x + w * 0.5f, cy = y + h * 0.5f, t = std::max(1.0f, h * 0.08f);
    const Vec4 ink = uitheme::alpha(uitheme::INK, alpha), back = uitheme::alpha(uitheme::PANEL, 0.92f * alpha);
    if (b <= PAD_Y) {                                      // face button: ringed disc, letter in its own colour
        static const Vec4 face[4] = {Vec4(0.52f, 0.86f, 0.42f, 1), Vec4(0.96f, 0.42f, 0.36f, 1), Vec4(0.42f, 0.66f, 0.98f, 1), Vec4(0.96f, 0.80f, 0.30f, 1)};
        hud.circle(cx, cy, h * 0.5f, back);
        hud.ring(cx, cy, h * 0.5f, t, uitheme::alpha(face[b], alpha));
        boxLabel(hud, f, cx, cy, h, PAD_LABELS[b], uitheme::alpha(face[b], alpha));
    } else if (b <= PAD_RT) {                              // bumpers are flat bars, triggers taper at the top
        const bool trigger = b == PAD_LT || b == PAD_RT;
        const float inset = trigger ? h * 0.3f : h * 0.08f, top = y + (trigger ? 0 : h * 0.12f), bottom = y + h * (trigger ? 1.0f : 0.88f);
        const Vec2 p[4] = {{x + inset, top}, {x + w - inset, top}, {x + w, bottom}, {x, bottom}};
        const Vec4 c[4] = {back, back, back, back};
        hud.quad(p, c);
        for (int i = 0; i < 4; i++) hud.line(p[i].x, p[i].y, p[(i + 1) % 4].x, p[(i + 1) % 4].y, t, uitheme::alpha(uitheme::DIM, alpha));
        boxLabel(hud, f, cx, (top + bottom) * 0.5f, h * 0.95f, PAD_LABELS[b], ink);
    } else if (b <= PAD_RS) {                              // stick: two rings
        hud.circle(cx, cy, h * 0.5f, back);
        hud.ring(cx, cy, h * 0.5f, t, uitheme::alpha(uitheme::DIM, alpha));
        hud.ring(cx, cy, h * 0.35f, t * 0.7f, uitheme::alpha(uitheme::DIM, alpha));
        boxLabel(hud, f, cx, cy, h * 0.85f, PAD_LABELS[b], ink);
    } else if (b <= PAD_DPAD_RIGHT) {
        uiIcon(hud, UiIcon(ICON_PAD_DPAD_UP + (b - PAD_DPAD_UP)), cx, cy, h, ink);
    } else {
        hud.circle(cx, cy, h * 0.5f, back);
        uiIcon(hud, b == PAD_START ? ICON_PAD_START : ICON_PAD_BACK, cx, cy, h * 0.6f, ink);
    }
    return w;
}

UiPad uiPadFromMask(unsigned short mask) {
    switch (mask) {
        case 0x1000: return PAD_A;  case 0x2000: return PAD_B;  case 0x4000: return PAD_X;  case 0x8000: return PAD_Y;
        case 0x0100: return PAD_LB; case 0x0200: return PAD_RB; case 0x0040: return PAD_LS; case 0x0080: return PAD_RS;
        case 0x0010: return PAD_START; case 0x0020: return PAD_BACK;
        case 0x0001: return PAD_DPAD_UP; case 0x0002: return PAD_DPAD_DOWN; case 0x0004: return PAD_DPAD_LEFT; case 0x0008: return PAD_DPAD_RIGHT;
        default: return PAD_COUNT;
    }
}
