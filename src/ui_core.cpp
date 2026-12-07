// UI toolkit behaviour (ui/ui_core.h).
#include "ui/ui_core.h"
#include "ui/ui_theme.h"
#include <windows.h>

namespace uikit {
namespace {

bool focusable(const Control& c) { return c.action != 0 && c.kind != LABEL; }

bool visible(const State& s, const Control& c) {
    if (c.region < 0 || c.region >= (int)s.regions.size()) return true;
    const Rect& v = s.regions[c.region].view;
    return c.rect.y < v.bottom() && c.rect.bottom() > v.y;
}

bool hit(const State& s, const Control& c, float mx, float my) {
    if (!focusable(c) || !c.rect.contains(mx, my)) return false;
    return c.region < 0 || c.region >= (int)s.regions.size() || s.regions[c.region].view.contains(mx, my);
}

// Toolkit spatial navigation. Unlike navigate() it measures sideways distance between edges, not centres, so wide
// rows and narrow buttons line up. Order: wholly beyond the edge before overlapping, and within each, rows of the
// same scroll region (even off screen) before other controls (only what is visible).
int move(const State& s, const std::vector<Control>& c, int current, int dx, int dy) {
    const Rect& f = c[current].rect;
    for (int pass = 0; pass < 4; pass++) {
        const bool beyond = pass < 2, sameOnly = !(pass & 1);
        float best = 1e30f;
        int found = -1;
        for (int i = 0; i < (int)c.size(); i++) {
            if (i == current || !focusable(c[i])) continue;
            const bool same = c[i].region >= 0 && c[i].region == c[current].region;
            if (sameOnly ? !same : (!same && !visible(s, c[i]))) continue;
            const Rect& r = c[i].rect;
            const float x = (r.x + r.w * .5f) - (f.x + f.w * .5f), y = (r.y + r.h * .5f) - (f.y + f.h * .5f);
            const float along = dx ? x * dx : y * dy;
            if (along <= .5f) continue;
            if (beyond && !(dx > 0 ? r.x >= f.right() - 1 : dx < 0 ? r.right() <= f.x + 1 : dy > 0 ? r.y >= f.bottom() - 1 : r.bottom() <= f.y + 1)) continue;
            const float gap = std::max(0.f, dx ? std::max(r.y - f.bottom(), f.y - r.bottom()) : std::max(r.x - f.right(), f.x - r.right()));
            const float score = along + gap * 3.f + std::fabs(dx ? y : x) * .1f;
            if (score < best) { best = score; found = i; }
        }
        if (found >= 0) return found;
    }
    return current;
}

Event make(Event::Type type, const Control& c, Cue cue) {
    Event e;
    e.type = type; e.action = c.action; e.value = c.value; e.amount = c.amount; e.index = c.index; e.text = c.text; e.cue = cue;
    return e;
}

void setFocus(State& s, const std::vector<Control>& c, int i) {
    if (s.focusAction != c[i].action || s.focusValue != c[i].value) s.focusTime = 0;
    s.focusIndex = i; s.focus(c[i].action, c[i].value);
    if (c[i].region >= 0 && c[i].region < (int)s.regions.size()) s.regions[c[i].region].reveal(c[i].rect);
}

Event slide(const Control& c, float amount) {
    amount = clampf(amount, 0.f, 1.f);
    if (std::fabs(amount - c.amount) < 1e-4f) return Event();
    Event e = make(Event::CHANGE, c, CUE_CHANGE);
    e.amount = amount;
    return e;
}

float sliderAmount(const Control& c, float mx) {
    // the track is the right 45% of the row (ui_widgets.cpp draws the same span)
    const float x0 = c.rect.x + c.rect.w * 0.50f, x1 = c.rect.x + c.rect.w * 0.95f;
    float a = clampf((mx - x0) / std::max(1.f, x1 - x0), 0.f, 1.f);
    if (c.step > 0) a = clampf(std::floor(a / c.step + 0.5f) * c.step, 0.f, 1.f);
    return a;
}

// click = a mouse press (a first click on a CARD only previews it)
Event press(State& s, const Control& c, bool click) {
    if (!c.enabled) return make(Event::DENIED, c, CUE_DENY);
    s.pressTime = uitheme::MOTION_FAST;
    switch (c.kind) {
        case CARD:
            if (click && !c.selected) return make(Event::SELECT, c, CUE_CLICK);
            break;
        case TOGGLE: {
            Event e = make(Event::CHANGE, c, CUE_CHANGE);
            e.amount = c.amount > 0.5f ? 0.f : 1.f;
            return e;
        }
        case SLIDER: return Event();
        case DROPDOWN: {
            s.dropOpen = !c.options.empty();
            s.dropCursor = std::max(0, std::min(c.index, (int)c.options.size() - 1));
            Event e; e.cue = CUE_CLICK; return e;
        }
        case TEXT_FIELD: {
            s.editing = true; s.editText = c.text;
            s.osk = s.pad; s.keyAt = 10;   // starts on Q
            Event e; e.cue = CUE_CLICK; return e;
        }
        default: break;
    }
    return make(Event::ACTIVATE, c, CUE_CLICK);
}

Event dialogUpdate(State& s, const Input& in, bool mouseMoved) {
    Dialog& d = s.dialog;
    const auto c = dialogControls(d, in.screenW, in.screenH);
    const int n = (int)c.size();
    Event e;
    auto choose = [&](int id, Cue cue) {
        e.type = Event::DIALOG; e.action = d.token; e.value = id; e.cue = cue;
        d.open = false; s.barValid = false;
        return e;
    };
    if (!n) { d.open = false; return e; }
    d.focus = std::max(0, std::min(d.focus, n - 1));
    if (in.pressed[VK_ESCAPE]) return choose(DLG_CANCEL, CUE_BACK);
    int hover = -1;
    for (int i = 0; i < n; i++) if (c[i].rect.contains(in.mx, in.my)) hover = i;
    if (hover != s.hover && hover >= 0 && mouseMoved) e.cue = CUE_HOVER;
    s.hover = hover;
    if (in.mousePressed && hover >= 0) return choose(c[hover].value, CUE_CLICK);
    const int dir = (in.pressed[VK_RIGHT] || in.pressed[VK_DOWN] || in.pressed[VK_TAB]) ? 1 : (in.pressed[VK_LEFT] || in.pressed[VK_UP]) ? -1 : 0;
    if (dir) { d.focus = (d.focus + dir + n) % n; e.cue = CUE_FOCUS; }
    if (in.pressed[VK_RETURN] || in.pressed[VK_SPACE]) return choose(c[d.focus].value, CUE_CLICK);
    return e;
}

Event dropdownUpdate(State& s, const Control& owner, const Input& in, bool mouseMoved) {
    const int n = (int)owner.options.size();
    Event e;
    auto close = [&](Cue cue) { s.dropOpen = false; e.cue = cue; return e; };
    auto choose = [&](int i) {
        s.dropOpen = false;
        if (i == owner.index) { e.cue = CUE_CLICK; return e; }
        e = make(Event::CHANGE, owner, CUE_CHANGE);
        e.index = i; e.text = owner.options[i];
        return e;
    };
    if (!n || !owner.enabled) return close(CUE_NONE);
    if (in.pressed[VK_ESCAPE]) return close(CUE_BACK);
    if (in.pressed[VK_UP]) { s.dropCursor--; e.cue = CUE_FOCUS; }
    if (in.pressed[VK_DOWN]) { s.dropCursor++; e.cue = CUE_FOCUS; }
    s.dropCursor = std::max(0, std::min(n - 1, s.dropCursor - in.wheel));
    if (in.pressed[VK_RETURN] || in.pressed[VK_SPACE]) return choose(s.dropCursor);
    int first = 0;
    const auto rows = dropdownRects(owner, s.dropCursor, in.screenH, first);
    for (int i = 0; i < (int)rows.size(); i++) {
        if (!rows[i].contains(in.mx, in.my)) continue;
        if (in.mousePressed) return choose(first + i);
        if (mouseMoved && s.dropCursor != first + i) { s.dropCursor = first + i; e.cue = CUE_HOVER; }
        return e;
    }
    if (in.mousePressed) return close(CUE_BACK);
    return e;
}

Event textUpdate(State& s, const Control& owner, const Input& in) {
    Event e;
    auto commit = [&]() {
        s.editing = false;
        e = make(Event::CHANGE, owner, CUE_CLICK);
        e.text = s.editText;
        return e;
    };
    auto cancel = [&]() { s.editing = false; e.cue = CUE_BACK; return e; };
    if (in.pad) s.osk = true;
    if (s.osk && (in.padPressed & 0x0010)) return commit();   // START (it also arrives as Esc, so test it first)
    if (in.pressed[VK_ESCAPE]) return cancel();
    std::string& t = s.editText;
    auto add = [&](char ch) {
        if ((int)t.size() < owner.maxLength) { t += ch; e.cue = CUE_CHANGE; }
        else e.cue = CUE_DENY;
    };
    auto erase = [&]() { if (!t.empty()) { t.pop_back(); e.cue = CUE_CHANGE; } };
    if (s.osk) {
        const auto keys = keyboardControls(owner.rect, in.screenW, in.screenH);
        const int n = (int)keys.size();
        s.keyAt = std::max(0, std::min(s.keyAt, n - 1));
        auto type = [&](int key) {
            if (key == OSK_DONE) return commit();
            if (key == OSK_CANCEL) return cancel();
            if (key == OSK_DELETE) erase();
            else if (key == OSK_CLEAR) { t.clear(); e.cue = CUE_CHANGE; }
            else add((char)key);
            return e;
        };
        if (in.mousePressed) {
            for (int i = 0; i < n; i++) if (keys[i].rect.contains(in.mx, in.my)) { s.keyAt = i; return type(keys[i].value); }
            if (!keyboardRect(owner.rect, in.screenW, in.screenH).contains(in.mx, in.my) && !owner.rect.contains(in.mx, in.my)) return commit();
            return e;
        }
        // The pad's face buttons are read directly: what A / X send as keys differs between menus and the death screen.
        if (in.pad) {
            const int dx = in.pressed[VK_RIGHT] ? 1 : in.pressed[VK_LEFT] ? -1 : 0;
            const int dy = dx ? 0 : in.pressed[VK_DOWN] ? 1 : in.pressed[VK_UP] ? -1 : 0;
            if (dx || dy) {
                int next = navigate(keys, s.keyAt, dx, dy);
                if (next == s.keyAt) {   // wrap at the edges
                    for (int i = 0; i < n; i++) {
                        const Rect &a = keys[i].rect, &b = keys[next].rect;
                        if (dx ? a.y == b.y && (a.x - b.x) * dx < 0 : (a.y - b.y) * dy < 0 && std::fabs(a.x - keys[s.keyAt].rect.x) < a.w) next = i;
                    }
                }
                s.keyAt = next; e.cue = CUE_FOCUS;
            }
            if (in.padPressed & 0x4000) erase();
            if (in.padPressed & 0x8000) add(' ');
            if (in.padPressed & 0x1000) return type(keys[s.keyAt].value);
            return e;
        }
    } else if (in.mousePressed && !owner.rect.contains(in.mx, in.my)) return commit();
    if (in.pressed[VK_RETURN]) return commit();
    for (int k = 'A'; k <= 'Z'; k++) if (in.pressed[k]) add((char)k);
    for (int k = 0; k <= 9; k++) if (in.pressed['0' + k] || in.pressed[VK_NUMPAD0 + k]) add((char)('0' + k));
    if (in.pressed[VK_SPACE]) add(' ');
    if (in.pressed[VK_OEM_MINUS] || in.pressed[VK_SUBTRACT]) add('-');
    if (in.pressed[VK_OEM_PERIOD] || in.pressed[VK_DECIMAL]) add('.');
    if (in.pressed[VK_OEM_1]) add(':');
    if (in.pressed[VK_BACK]) erase();
    if (in.pressed[VK_DELETE]) { t.clear(); e.cue = CUE_CHANGE; }
    return e;
}

Event controlsUpdate(State& s, const Frame& f, const Input& in, bool mouseMoved) {
    const auto& c = f.controls;
    const int n = (int)c.size();
    Event e;

    int current = findControl(c, s.focusAction, s.focusValue);
    if (current < 0 || !focusable(c[current])) {   // the list changed: stay near the old place
        current = -1;
        for (int i = std::max(0, std::min(s.focusIndex, n - 1)); i < n && current < 0; i++) if (focusable(c[i])) current = i;
        for (int i = 0; i < n && current < 0; i++) if (focusable(c[i])) current = i;
        if (current >= 0) { s.focus(c[current].action, c[current].value); s.focusTime = 0; }
        s.dropOpen = s.editing = s.dragging = false;
    }
    if (current >= 0) s.focusIndex = current;

    if (s.dropOpen) return dropdownUpdate(s, c[current], in, mouseMoved);
    if (s.editing) return textUpdate(s, c[current], in);
    if (s.dragging) {
        if (in.mouseDown && current >= 0 && c[current].kind == SLIDER) return slide(c[current], sliderAmount(c[current], in.mx));
        s.dragging = false;
    }

    if (mouseMoved || in.mousePressed || in.wheel) s.mouseActive = true;
    else if (in.pressed[VK_UP] || in.pressed[VK_DOWN] || in.pressed[VK_LEFT] || in.pressed[VK_RIGHT] || in.pressed[VK_TAB]) s.mouseActive = false;
    int hover = -1;
    if (s.mouseActive)
        for (int i = 0; i < n; i++) if (hit(s, c[i], in.mx, in.my)) hover = i;   // later controls are drawn on top
    if (hover < 0 || c[hover].action != s.hoverAction || c[hover].value != s.hoverValue) {
        s.hoverTime = 0;
        if (hover >= 0 && mouseMoved) e.cue = CUE_HOVER;
    }
    s.hover = hover;
    s.hoverAction = hover >= 0 ? c[hover].action : 0;
    s.hoverValue = hover >= 0 ? c[hover].value : 0;

    if (in.wheel) {
        for (ScrollRegion& r : s.regions)
            if (r.view.contains(in.mx, in.my)) { r.scroll(-in.wheel * r.view.h * 0.2f); return e; }
    }

    if (in.mousePressed && hover >= 0) {
        setFocus(s, c, hover);
        if (c[hover].kind == SLIDER && c[hover].enabled) {
            s.dragging = true;
            return slide(c[hover], sliderAmount(c[hover], in.mx));
        }
        return press(s, c[hover], true);
    }

    for (const Shortcut& k : f.shortcuts) {
        if ((k.vk > 0 && k.vk < 256 && in.pressed[k.vk]) || (k.pad && (in.padPressed & k.pad))) {
            e.type = Event::SHORTCUT; e.action = k.id; e.cue = CUE_CLICK;
            return e;
        }
    }

    const int tabDir = (in.pressed['E'] || in.pressed[VK_NEXT] || (in.padPressed & 0x0200)) ? 1
                     : (in.pressed['Q'] || in.pressed[VK_PRIOR] || (in.padPressed & 0x0100)) ? -1 : 0;
    if (tabDir) {
        std::vector<int> tabs;
        int at = 0;
        for (int i = 0; i < n; i++)
            if (c[i].kind == TAB && c[i].action && c[i].enabled) {
                if (c[i].selected) at = (int)tabs.size();
                tabs.push_back(i);
            }
        if (tabs.size() > 1) {
            const int next = tabs[(at + tabDir + (int)tabs.size()) % (int)tabs.size()];
            if (current >= 0 && c[current].kind == TAB) setFocus(s, c, next);
            return make(Event::ACTIVATE, c[next], CUE_CLICK);
        }
    }

    if (in.pressed[VK_ESCAPE]) { e.type = Event::BACK; e.cue = CUE_BACK; return e; }
    if (current < 0) return e;

    const int dx = in.pressed[VK_RIGHT] ? 1 : in.pressed[VK_LEFT] ? -1 : 0;
    const int dy = in.pressed[VK_DOWN] ? 1 : in.pressed[VK_UP] ? -1 : 0;
    if (dx && c[current].kind == SLIDER && c[current].enabled) return slide(c[current], c[current].amount + dx * c[current].step);
    if (dx || dy || in.pressed[VK_TAB]) {
        int next = current;
        if (dx || dy) next = move(s, c, current, dx, dy);
        else for (int i = 1; i <= n; i++) if (focusable(c[(current + i) % n])) { next = (current + i) % n; break; }
        if (next != current) { setFocus(s, c, next); e.cue = CUE_FOCUS; }
        return e;   // moving focus never changes a selection
    }
    if (in.pressed[VK_RETURN] || in.pressed[VK_SPACE]) return press(s, c[current], false);
    return e;
}

}  // namespace

int findControl(const std::vector<Control>& c, int action, int value) {
    for (int i = 0; i < (int)c.size(); i++) if (c[i].action == action && c[i].value == value) return i;
    return -1;
}

int State::described(const std::vector<Control>& c) const {
    if (hover >= 0 && hover < (int)c.size()) return hover;
    return findControl(c, focusAction, focusValue);
}

Event update(State& s, const Frame& frame, const Input& in) {
    const bool mouseMoved = in.mx != s.pmx || in.my != s.pmy;
    s.pmx = in.mx; s.pmy = in.my;
    s.pad = in.pad; s.reduceMotion = in.reduceMotion;
    s.pageTime += in.dt; s.focusTime += in.dt; s.hoverTime += in.dt;
    s.pressTime = std::max(0.f, s.pressTime - in.dt);

    const Event e = s.dialog.open ? dialogUpdate(s, in, mouseMoved) : controlsUpdate(s, frame, in, mouseMoved);

    const int i = findControl(frame.controls, s.focusAction, s.focusValue);
    if (i >= 0) {
        const Rect& to = frame.controls[i].rect;
        const float k = (!s.barValid || s.reduceMotion) ? 1.f : 1 - std::exp(-in.dt * 30.f);
        s.bar = {lerpf(s.bar.x, to.x, k), lerpf(s.bar.y, to.y, k), lerpf(s.bar.w, to.w, k), lerpf(s.bar.h, to.h, k)};
        s.barValid = true;
    } else s.barValid = false;
    return e;
}

Dialog confirmDialog(int token, const std::string& title, const std::string& body, const std::string& yes, bool destructive) {
    Dialog d;
    d.open = true; d.token = token; d.title = title; d.body = body;
    d.buttons = {{DLG_CANCEL, "CANCEL", false}, {DLG_YES, yes, destructive}};
    return d;
}

Dialog unsavedDialog(int token) {
    Dialog d;
    d.open = true; d.token = token; d.title = "UNSAVED CHANGES"; d.body = "Save your changes before leaving?";
    d.buttons = {{DLG_CANCEL, "CANCEL", false}, {DLG_DISCARD, "DISCARD", true}, {DLG_SAVE, "SAVE", false}};
    return d;
}

Rect dialogRect(float W, float H) {
    const float s = uiScale(W, H), w = std::min(W, 760 * s), h = std::min(H, 340 * s);
    return {(W - w) * 0.5f, (H - h) * 0.5f, w, h};
}

std::vector<Control> dialogControls(const Dialog& d, float W, float H) {
    const float s = uiScale(W, H), gap = uitheme::GUTTER * s, pad = uitheme::SPACE_L * s;
    const Rect box = dialogRect(W, H);
    const int n = (int)d.buttons.size();
    std::vector<Control> out;
    if (!n) return out;
    const float bw = (box.w - 2 * pad - gap * (n - 1)) / n, bh = 56 * s;
    for (int i = 0; i < n; i++) {
        Control c;
        c.rect = {box.x + pad + i * (bw + gap), box.bottom() - pad - bh, bw, bh};
        c.action = 1; c.value = d.buttons[i].id; c.label = d.buttons[i].label;
        out.push_back(c);
    }
    return out;
}

Rect keyboardRect(const Rect& field, float W, float H) {
    const float s = uiScale(W, H), w = 10 * 72 * s + 2 * uitheme::GUTTER * s, h = 52 * s + 5 * 62 * s + uitheme::GUTTER * s;
    // below a field in the top half, above one in the bottom half; beside it when it sits in the left column
    const float x = field.right() < W * 0.45f ? W - w - uitheme::SPACE_XL * s : (W - w) * 0.5f;
    const float y = field.y + field.h * 0.5f < H * 0.5f ? H - h - 68 * s : 72 * s;
    return {x, y, w, h};
}

std::vector<Control> keyboardControls(const Rect& field, float W, float H) {
    static const char* const ROWS[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM.:"};
    const float s = uiScale(W, H), cell = 72 * s, line = 62 * s, gap = 6 * s;
    const Rect box = keyboardRect(field, W, H);
    const float x0 = box.x + uitheme::GUTTER * s, y0 = box.y + 52 * s;
    std::vector<Control> out;
    auto add = [&](int key, const std::string& label, float col, int row, float span) {
        Control c;
        c.rect = {x0 + col * cell, y0 + row * line, span * cell - gap, line - gap};
        c.action = 1; c.value = key; c.label = label;
        out.push_back(c);
    };
    for (int row = 0; row < 4; row++)
        for (int col = 0; ROWS[row][col]; col++) add(ROWS[row][col], std::string(1, ROWS[row][col]), (float)col, row, 1);
    add(OSK_DELETE, "DEL", 9, 3, 1);
    add(' ', "SPACE", 0, 4, 4);
    add(OSK_CLEAR, "CLEAR", 4, 4, 2);
    add(OSK_CANCEL, "CANCEL", 6, 4, 2);
    add(OSK_DONE, "DONE", 8, 4, 2);
    return out;
}

std::vector<Rect> dropdownRects(const Control& owner, int cursor, float screenH, int& first) {
    const int n = (int)owner.options.size(), shown = std::min(n, 8);
    first = std::max(0, std::min(cursor - shown / 2, n - shown));
    const float h = owner.rect.h, total = h * shown;
    const float y = owner.rect.bottom() + total <= screenH ? owner.rect.bottom() : std::max(0.f, owner.rect.y - total);
    std::vector<Rect> out;
    for (int i = 0; i < shown; i++) out.push_back({owner.rect.x + owner.rect.w * 0.5f, y + i * h, owner.rect.w * 0.5f, h});
    return out;
}

// ---- stack ------------------------------------------------------------------------------------------------------
void Stack::push(std::unique_ptr<Screen> screen) {
    if (!screen) return;
    screen->state.pageTime = 0; screen->state.pageDir = 1;
    pages_.push_back(std::move(screen));
}

void Stack::pop() {
    if (pages_.empty()) return;
    pages_.back()->leave();
    dead_.push_back(std::move(pages_.back()));
    pages_.pop_back();
    if (Screen* s = top()) { s->state.pageTime = 0; s->state.pageDir = -1; s->state.barValid = false; }
}

void Stack::clear() { while (!pages_.empty()) pop(); }

bool Stack::back() {
    Screen* s = top();
    if (!s) return false;
    if (s->dirty()) { s->state.dialog = unsavedDialog(TOKEN_UNSAVED); return true; }
    if (!s->canLeave()) return false;
    const std::string warning = s->leaveWarning();
    if (!warning.empty()) { s->state.dialog = confirmDialog(TOKEN_LEAVE, "LEAVE THIS PAGE?", warning, "LEAVE", true); return true; }
    pop();
    return true;
}

Event Stack::update(const Input& in) {
    dead_.clear();
    Screen* s = top();
    if (!s) return Event();
    Frame frame;
    s->build(frame, in.screenW, in.screenH);
    const Event e = uikit::update(s->state, frame, in);
    if (e.type == Event::BACK) {
        // a page that cannot be left still hears BACK (the home page may offer to quit)
        if (!back()) s->event(*this, e);
    } else if (e.type == Event::DIALOG && e.action == TOKEN_UNSAVED) {
        bool done = false;
        if (e.value == DLG_SAVE) done = s->save();
        else if (e.value == DLG_DISCARD) { s->discard(); done = true; }
        if (done && s->canLeave()) pop();
    } else if (e.type == Event::DIALOG && e.action == TOKEN_LEAVE) {
        if (e.value == DLG_YES) pop();
    } else if (e.type != Event::NONE) {
        s->event(*this, e);
    }
    return e;
}

}  // namespace uikit
