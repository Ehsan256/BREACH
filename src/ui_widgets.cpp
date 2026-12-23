// UI toolkit drawing (ui/ui_widgets.h). Squared controls, amber focus with dark text (DESIGN.md).
#include "ui/ui_widgets.h"
#include "audio.h"
#include "pad.h"
#include "settings.h"
#include <windows.h>

namespace uikit {
using namespace uitheme;
namespace {

const Vec4 FILL(0.075f, 0.100f, 0.094f, 0.96f);
const Vec4 FILL_HOVER(0.120f, 0.155f, 0.145f, 0.98f);

float fontScale(const Font& f, float size, float s) { return textScale(size, (float)std::max(1, f.pixelHeight)) * s; }
Rect shifted(Rect r, float dx) { r.x += dx; return r; }
void fill(Painter& p, const Rect& r, const Vec4& c) { p.hud.rect(r.x, r.y, r.w, r.h, c); }
void frameRect(Painter& p, const Rect& r, float t, const Vec4& c) { p.hud.outline(r.x, r.y, r.w, r.h, std::max(1.f, t * p.s), c); }
bool filledFocus(Kind k) { return k == BUTTON || k == LIST_ITEM || k == TOGGLE || k == SLIDER || k == DROPDOWN || k == TEXT_FIELD; }

void label(Painter& p, const Rect& r, float x, float size, const Vec4& color, const std::string& str, float maxWidth) {
    p.text(x, r.y + (r.h - size * p.s) * 0.5f, size, color, str, maxWidth);
}

void paintControl(Painter& p, const State& st, const Control& c, const Rect& r, bool focused) {
    const float s = p.s, pad = SPACE_M * s;
    const bool onAmber = focused && filledFocus(c.kind);
    const Vec4 ink = onAmber ? ON_AMBER : (c.enabled ? INK : alpha(DIM, 0.7f));
    const Vec4 dim = onAmber ? alpha(ON_AMBER, 0.8f) : DIM;
    if (!c.enabled) p.hud.rect(r.x, r.y, 4 * s, r.h, alpha(DIM, 0.5f));

    switch (c.kind) {
        case LABEL:
            label(p, r, r.x, TYPE_LABEL, DIM, c.label, r.w);
            break;
        case BUTTON:
            if (c.detail.empty()) p.centered(r, TYPE_BODY, ink, c.label);
            else {
                p.text(r.x + pad, r.y + r.h * 0.5f - TYPE_BODY * s, TYPE_BODY, ink, c.label, r.w - 2 * pad);
                p.text(r.x + pad, r.y + r.h * 0.5f + SPACE_XS * s, TYPE_CAPTION, dim, c.detail, r.w - 2 * pad);
            }
            if (c.selected) frameRect(p, r, 2, GREEN);
            break;
        case TAB:
            p.centered(r, TYPE_BODY, c.selected || focused ? INK : DIM, c.label);
            if (c.selected) p.hud.rect(r.x, r.bottom() - 3 * s, r.w, 3 * s, AMBER);
            break;
        case CARD:
            p.text(r.x + pad, r.bottom() - pad - (TYPE_BODY + TYPE_CAPTION + SPACE_XS) * s, TYPE_BODY, ink, c.label, r.w - 2 * pad);
            p.text(r.x + pad, r.bottom() - pad - TYPE_CAPTION * s, TYPE_CAPTION, DIM, c.detail, r.w - 2 * pad);
            if (c.selected) frameRect(p, r, 2, GREEN);
            break;
        case LIST_ITEM:
            if (c.detail.empty()) label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w - 2 * pad);
            else {
                // the detail column starts at 62 %; a long requirement moves left as far as a short name allows
                const float nameEnd = r.x + pad + std::min(p.body.measure(c.label, fontScale(p.body, TYPE_BODY, s)), r.w * 0.6f - pad) + pad;
                const float fits = r.right() - pad - p.body.measure(c.detail, fontScale(p.body, TYPE_LABEL, s));
                const float x = std::min(r.x + r.w * 0.62f, std::max(nameEnd, fits));
                label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w * 0.6f - pad);
                label(p, r, x, TYPE_LABEL, dim, c.detail, r.right() - pad - x);
            }
            if (c.selected) p.hud.rect(r.x, r.y, 4 * s, r.h, GREEN);
            break;
        case TOGGLE: {
            const bool on = c.amount > 0.5f;
            label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w * 0.7f);
            const float h = r.h * 0.5f, w = h * 2;
            const Rect box = {r.right() - pad - w, r.y + (r.h - h) * 0.5f, w, h};
            fill(p, box, onAmber ? ON_AMBER : (on ? alpha(AMBER, 0.85f) : BACKGROUND));
            p.hud.rect(box.x + (on ? w - h : 0) + 2 * s, box.y + 2 * s, h - 4 * s, h - 4 * s, on && !onAmber ? ON_AMBER : INK);
            label(p, r, box.x - 54 * s, TYPE_LABEL, dim, on ? "ON" : "OFF", 48 * s);
            break;
        }
        case SLIDER: {
            label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w * 0.30f);
            if (!c.detail.empty()) label(p, r, r.x + r.w * 0.36f, TYPE_LABEL, dim, c.detail, r.w * 0.12f);
            const float x0 = r.x + r.w * 0.50f, w = r.w * 0.45f, y = r.y + r.h * 0.5f;   // same span as sliderAmount()
            const float a = clampf(c.amount, 0.f, 1.f);
            p.hud.rect(x0, y - 2 * s, w, 4 * s, alpha(dim, 0.35f));
            p.hud.rect(x0, y - 2 * s, w * a, 4 * s, onAmber ? ON_AMBER : AMBER);
            p.hud.rect(x0 + w * a - 4 * s, y - 11 * s, 8 * s, 22 * s, onAmber ? ON_AMBER : INK);
            break;
        }
        case DROPDOWN: {
            label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w * 0.45f);
            const std::string value = c.index >= 0 && c.index < (int)c.options.size() ? c.options[c.index] : std::string();
            label(p, r, r.x + r.w * 0.52f, TYPE_BODY, ink, value, r.w * 0.40f);
            uiIcon(p.hud, ICON_ARROW, r.right() - pad - 8 * s, r.y + r.h * 0.5f, 16 * s, ink, 0, 3.1415927f);
            break;
        }
        case TEXT_FIELD: {
            const bool editing = focused && st.editing;
            label(p, r, r.x + pad, TYPE_BODY, ink, c.label, r.w * 0.45f);
            const Rect box = {r.x + r.w * 0.5f, r.y + 5 * s, r.w * 0.5f - 8 * s, r.h - 10 * s};
            fill(p, box, BACKGROUND);
            if (editing) frameRect(p, box, 2, AMBER);
            std::string value = editing ? st.editText : c.text;
            if (editing) value += "_";
            label(p, box, box.x + SPACE_S * s, TYPE_BODY, INK, value, box.w - SPACE_M * s);
            break;
        }
    }
}

void scrollbars(Painter& p, const State& st) {
    for (const ScrollRegion& r : st.regions) {
        if (r.limit() <= 0) continue;
        const float w = 4 * p.s, h = std::max(24 * p.s, r.view.h * r.view.h / r.content);
        const float x = r.view.right() + p.dx + 3 * p.s;
        p.hud.rect(x, r.view.y, w, r.view.h, alpha(DIM, 0.18f));
        p.hud.rect(x, r.view.y + (r.view.h - h) * (r.offset / r.limit()), w, h, alpha(DIM, 0.8f));
    }
}

void paintDropdown(Painter& p, const State& st, const Control& c) {
    int first = 0;
    const auto rows = dropdownRects(c, st.dropCursor, p.H, first);
    for (int i = 0; i < (int)rows.size(); i++) {
        const bool cursor = first + i == st.dropCursor;
        const Rect r = shifted(rows[i], p.dx);
        fill(p, r, cursor ? AMBER : PANEL);
        frameRect(p, r, 1, alpha(DIM, 0.35f));
        label(p, r, r.x + SPACE_M * p.s, TYPE_BODY, cursor ? ON_AMBER : INK, c.options[first + i], r.w - SPACE_L * p.s);
        if (first + i == c.index) p.hud.rect(r.x, r.y, 4 * p.s, r.h, GREEN);
    }
}

void paintTooltip(Painter& p, const State& st, const Control& c, bool hovered) {
    if (c.tooltip.empty() || st.dropOpen || st.editing) return;
    if (hovered ? st.hoverTime < 0.4f : st.focusTime < 0.9f) return;
    const float s = p.s, w = std::min(420 * s, p.W - 2 * SPACE_S * s), line = TYPE_LABEL * s * 1.35f;
    const float textW = w - 2 * GUTTER * s;
    const float lines = std::ceil(p.body.measure(c.tooltip, fontScale(p.body, TYPE_LABEL, s)) / std::max(1.f, textW) + 0.34f);
    const float h = std::max(1.f, lines) * line + 2 * GUTTER * s;
    const float x = clampf(c.rect.x + p.dx, SPACE_S * s, p.W - w - SPACE_S * s);
    float y = c.rect.bottom() + SPACE_S * s;
    if (y + h > p.H) y = c.rect.y - h - SPACE_S * s;
    const Rect box = {x, y, w, h};
    fill(p, box, alpha(BACKGROUND, 0.98f));
    frameRect(p, box, 1, alpha(DIM, 0.6f));
    p.wrapped({x + GUTTER * s, y + GUTTER * s, textW, h - GUTTER * s}, TYPE_LABEL, INK, c.tooltip);
}

void paintKeyboard(Painter& p, const State& st, const Control& owner) {
    const float s = p.s;
    const Rect box = shifted(keyboardRect(owner.rect, p.W, p.H), p.dx);
    fill(p, box, PANEL);
    frameRect(p, box, 2, alpha(DIM, 0.6f));
    const std::string typed = (owner.secret ? std::string(st.editText.size(), '*') : st.editText) + "_";
    p.text(box.x + GUTTER * s, box.y + 16 * s, TYPE_LABEL, DIM, owner.label, box.w * 0.28f);
    p.text(box.x + box.w * 0.32f, box.y + 14 * s, TYPE_BODY, INK, typed, box.w * 0.66f);
    const auto keys = keyboardControls(owner.rect, p.W, p.H);
    for (int i = 0; i < (int)keys.size(); i++) {
        const bool focused = i == st.keyAt;
        const Rect r = shifted(keys[i].rect, p.dx);
        fill(p, r, focused ? AMBER : FILL_HOVER);
        p.centered(r, TYPE_BODY, focused ? ON_AMBER : INK, keys[i].label);
    }
}

void paintDialog(Painter& p, const State& st) {
    const Dialog& d = st.dialog;
    const float s = p.s, pad = SPACE_L * s;
    p.hud.rect(0, 0, p.W, p.H, alpha(BACKGROUND, 0.82f));
    const Rect box = dialogRect(p.W, p.H);
    fill(p, box, PANEL);
    frameRect(p, box, 2, alpha(DIM, 0.45f));
    p.text(box.x + pad, box.y + pad, TYPE_TITLE, INK, d.title, box.w - 2 * pad, true);
    p.wrapped({box.x + pad, box.y + pad + 66 * s, box.w - 2 * pad, 110 * s}, TYPE_BODY, DIM, d.body);
    const auto c = dialogControls(d, p.W, p.H);
    for (int i = 0; i < (int)c.size(); i++) {
        const bool focused = i == d.focus, bad = d.buttons[i].destructive;
        fill(p, c[i].rect, focused ? (bad ? RED : AMBER) : (i == st.hover ? FILL_HOVER : FILL));
        p.centered(c[i].rect, TYPE_BODY, focused ? ON_AMBER : (bad ? RED : INK), c[i].label);
    }
}

float promptWidth(const Painter& p, const Glyph& g, float h) {
    return g.pad != PAD_COUNT ? uiPadWidth(p.body, g.pad, h) : uiKeycapWidth(p.body, g.key, h);
}

}  // namespace

float Painter::text(float x, float y, float size, const Vec4& color, const std::string& str, float maxWidth, bool large) {
    const Font& f = large ? title : body;
    const float k = fontScale(f, size, s);
    std::string out = str;
    if (maxWidth > 0 && f.measure(out, k) > maxWidth) {
        while (!out.empty() && f.measure(out + "...", k) > maxWidth) out.pop_back();
        out += "...";
    }
    hud.text(f, x, y, k, color, out, false);
    return f.measure(out, k);
}

void Painter::centered(const Rect& r, float size, const Vec4& color, const std::string& str) {
    const float w = std::min(body.measure(str, fontScale(body, size, s)), r.w - SPACE_S * s);
    text(r.x + (r.w - w) * 0.5f, r.y + (r.h - size * s) * 0.5f, size, color, str, r.w - SPACE_S * s);
}

float Painter::wrapped(const Rect& r, float size, const Vec4& color, const std::string& str) {
    const float k = fontScale(body, size, s), lh = size * s * 1.35f;
    float y = r.y;
    std::string line, word;
    for (size_t i = 0; i <= str.size(); i++) {
        if (i < str.size() && str[i] != ' ') { word += str[i]; continue; }
        const std::string joined = line.empty() ? word : line + " " + word;
        if (!line.empty() && body.measure(joined, k) > r.w) {
            if (y + lh > r.bottom()) return y - r.y;
            text(r.x, y, size, color, line, r.w);
            y += lh; line = word;
        } else line = joined;
        word.clear();
    }
    if (!line.empty() && y + lh <= r.bottom() + lh * 0.5f) { text(r.x, y, size, color, line, r.w); y += lh; }
    return y - r.y;
}

float Painter::wrappedHeight(float w, float size, const std::string& str) const {
    const float k = fontScale(body, size, s), lh = size * s * 1.35f;
    int lines = 0;
    std::string line, word;
    for (size_t i = 0; i <= str.size(); i++) {
        if (i < str.size() && str[i] != ' ') { word += str[i]; continue; }
        const std::string joined = line.empty() ? word : line + " " + word;
        if (!line.empty() && body.measure(joined, k) > w) { lines++; line = word; } else line = joined;
        word.clear();
    }
    return (lines + (line.empty() ? 0 : 1)) * lh;
}

void paintControls(Painter& p, Screen& screen, const Frame& frame, bool active) {
    const State& st = screen.state;
    const auto& c = frame.controls;
    const int focus = active ? findControl(c, st.focusAction, st.focusValue) : -1;
    auto clip = [&](const Control& k) {
        if (k.region < 0 || k.region >= (int)st.regions.size()) return false;
        const Rect& v = st.regions[k.region].view;
        p.hud.pushClip(v.x + p.dx, v.y, v.w, v.h);
        return true;
    };
    // backgrounds, then the sliding focus highlight, then contents
    for (int i = 0; i < (int)c.size(); i++) {
        if (c[i].kind == LABEL) continue;
        const bool clipped = clip(c[i]);
        const bool hover = active && st.hover == i;
        if (c[i].kind != TAB || hover) fill(p, shifted(c[i].rect, p.dx), hover ? FILL_HOVER : FILL);
        if (clipped) p.hud.popClip();
    }
    if (focus >= 0 && st.barValid) {
        const bool clipped = clip(c[focus]);
        Rect bar = shifted(st.bar, p.dx);
        if (st.pressTime > 0 && !st.reduceMotion) {   // press feedback: a 2 unit inset
            const float in = 2 * p.s * st.pressTime / MOTION_FAST;
            bar = {bar.x + in, bar.y + in, bar.w - 2 * in, bar.h - 2 * in};
        }
        if (filledFocus(c[focus].kind)) fill(p, bar, AMBER);
        else frameRect(p, bar, 3, AMBER);
        if (clipped) p.hud.popClip();
    }
    for (int i = 0; i < (int)c.size(); i++) {
        const bool clipped = clip(c[i]);
        if (!screen.paintControl(p, c[i], i == focus)) paintControl(p, st, c[i], shifted(c[i].rect, p.dx), i == focus);
        if (clipped) p.hud.popClip();
    }
    scrollbars(p, st);
}

void paintStack(Painter& p, Stack& stack) {
    const auto& pages = stack.pages();
    if (pages.empty()) return;
    int base = (int)pages.size() - 1;
    while (base > 0 && pages[base]->overlay()) base--;
    const float userAlpha = p.hud.userAlpha;
    for (int i = base; i < (int)pages.size(); i++) {
        Screen& screen = *pages[i];
        const bool active = i == (int)pages.size() - 1;
        const float t = motion(screen.state.pageTime, MOTION_PAGE, screen.state.reduceMotion);
        p.hud.flush();
        p.hud.userAlpha = active ? 0.2f + 0.8f * t : 1.0f;
        p.dx = active ? (1 - t) * 28 * p.s * screen.state.pageDir : 0;
        Frame frame;
        screen.build(frame, p.W, p.H);
        screen.paint(p);
        paintControls(p, screen, frame, active);
        if (active) {
            const State& st = screen.state;
            const int focus = findControl(frame.controls, st.focusAction, st.focusValue);
            if (st.dropOpen && focus >= 0) paintDropdown(p, st, frame.controls[focus]);
            if (st.editing && st.osk && focus >= 0) paintKeyboard(p, st, frame.controls[focus]);
            if (st.dialog.open) paintDialog(p, st);
            paintFooter(p, st, frame);
            if (!st.dialog.open) {
                const int d = st.described(frame.controls);
                if (d >= 0) paintTooltip(p, st, frame.controls[d], d == st.hover);
            }
        }
        p.hud.flush();
        p.hud.userAlpha = userAlpha;
        p.dx = 0;
    }
}

// ---- footer -----------------------------------------------------------------------------------------------------
Glyph promptGlyph(const Shortcut& s, bool pad) {
    Glyph g;
    if (pad && s.pad) g.pad = uiPadFromMask(s.pad);
    if (g.pad == PAD_COUNT && s.vk) g.key = s.vk == VK_RETURN ? "ENTER" : s.vk == VK_ESCAPE ? "ESC" : keyName(s.vk);
    return g;
}

unsigned short padActionMask(int action) {
    switch (action) {
        case ACT_JUMP: return g_pad.bJump;
        case ACT_CROUCH: return g_pad.bCrouch;
        case ACT_RELOAD: return g_pad.bReload;
        case ACT_GRENADE: return g_pad.bGrenade;
        case ACT_KNIFE: return g_pad.bMelee;
        case ACT_SPRINT: return g_pad.bSprint;
        case ACT_WEAPON_MENU: return 0x0002;   // fixed d-pad bindings (pad.cpp)
        case ACT_THROWKNIFE: return 0x0008;
        default: return 0;
    }
}

Shortcut actionShortcut(int id, int action, const std::string& label) {
    Shortcut s;
    s.id = id; s.label = label; s.pad = padActionMask(action);
    s.vk = action >= 0 && action < ACT_COUNT ? g_set.key[action] : 0;
    return s;
}

std::vector<Shortcut> footerPrompts(const State& state, const Frame& frame) {
    std::vector<Shortcut> out;
    auto add = [&](int vk, unsigned short pad, const char* text) {
        Shortcut s; s.vk = vk; s.pad = pad; s.label = text; out.push_back(s);
    };
    const bool modal = state.dialog.open || state.dropOpen || state.editing;
    const bool typing = state.editing && state.osk && state.pad;   // controller prompts for the on-screen keyboard
    add(VK_RETURN, 0x1000, typing ? "TYPE" : state.editing ? "DONE" : "SELECT");
    add(VK_ESCAPE, 0x2000, modal ? "CANCEL" : "BACK");
    if (typing) { add(0, 0x4000, "DELETE"); add(0, 0x8000, "SPACE"); add(0, 0x0010, "DONE"); }
    if (modal) return out;
    int tabs = 0;
    for (const Control& c : frame.controls) tabs += c.kind == TAB && c.action != 0;
    if (tabs > 1) { add('Q', 0x0100, "PREVIOUS TAB"); add('E', 0x0200, "NEXT TAB"); }
    out.insert(out.end(), frame.shortcuts.begin(), frame.shortcuts.end());
    return out;
}

void paintFooter(Painter& p, const State& state, const Frame& frame) {
    const float s = p.s, h = 28 * s;
    float x = MARGIN * s;
    const float y = p.H - MARGIN * s - h;
    for (const Shortcut& k : footerPrompts(state, frame)) {
        const Glyph g = promptGlyph(k, state.pad);
        if (g.pad == PAD_COUNT && g.key.empty()) continue;
        const float w = promptWidth(p, g, h);
        if (g.pad != PAD_COUNT) uiPadGlyph(p.hud, p.body, x, y, h, g.pad);
        else uiKeycap(p.hud, p.body, x, y, h, g.key);
        x += w + SPACE_S * s;
        x += p.text(x, y + (h - TYPE_LABEL * s) * 0.5f, TYPE_LABEL, DIM, k.label) + SPACE_L * s;
    }
}

// ---- glue -------------------------------------------------------------------------------------------------------
Input gatherInput(const bool* keys, const bool* pressed, bool clicked, float mx, float my, int wheel, float dt, float W, float H) {
    Input in;
    std::copy(pressed, pressed + 256, in.pressed);
    in.mx = mx; in.my = my; in.wheel = wheel; in.dt = dt; in.screenW = W; in.screenH = H;
    in.mouseDown = keys[VK_LBUTTON];
    in.mousePressed = clicked || pressed[VK_LBUTTON];
    in.pad = padInUse();
    in.padPressed = padPressedButtons();
    in.reduceMotion = g_set.reduceMotion;
    return in;
}

void playCue(Audio& audio, Cue cue, bool mute) {
    if (mute) return;
    switch (cue) {
        case CUE_HOVER:  audio.play(SND_UI_HOVER, 0.30f); break;
        case CUE_FOCUS:  audio.play(SND_UI_HOVER, 0.40f); break;
        case CUE_CLICK:  audio.play(SND_UI_CLICK, 0.50f); break;
        case CUE_BACK:   audio.play(SND_UI_CLICK, 0.45f, 0.0f, 0.8f); break;
        case CUE_CHANGE: audio.play(SND_UI_CLICK, 0.30f, 0.0f, 1.2f); break;
        case CUE_DENY:   audio.play(SND_EMPTY, 0.50f); break;
        default: break;
    }
}

}  // namespace uikit
