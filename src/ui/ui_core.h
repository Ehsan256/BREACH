#pragma once
// UI toolkit core: controls, spatial navigation, input handling, scroll regions, dialogs, drafts and the screen
// stack. No Game, no GL, so every behaviour is testable headless. Drawing lives in ui_widgets.h.
//
// A screen rebuilds its control list every frame (the Armory model): build() describes what is on screen,
// update() turns input into one Event, event() applies it. A control is identified by (action, value).
#include "../math.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace uikit {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < right() && py < bottom(); }
};

// LABEL (or action 0) is text only: never focused or clicked.
enum Kind { BUTTON, CARD, TAB, LIST_ITEM, SLIDER, TOGGLE, DROPDOWN, TEXT_FIELD, LABEL };

struct Control {
    Rect rect;                       // screen pixels
    int action = 0, value = 0;
    std::string label, detail;       // detail: second line (cards, list rows) / value text (slider)
    bool enabled = true, selected = false;   // disabled controls stay focusable so the restriction can be read
    // appended so existing aggregate initialisers stay valid
    Kind kind = BUTTON;
    float amount = 0, step = 0.05f;  // SLIDER 0..1; TOGGLE 0 / 1
    std::string text;                // TEXT_FIELD contents
    std::vector<std::string> options;   // DROPDOWN
    int index = 0;                   // DROPDOWN current option
    int maxLength = 24;              // TEXT_FIELD
    bool secret = false;             // TEXT_FIELD: the on-screen keyboard masks the draft
    int region = -1;                 // scroll region (State::region) that clips this control
    std::string tooltip;
};

// Directional navigation by visual position.
inline int navigate(const std::vector<Control>& controls, int current, int dx, int dy) {
    if (controls.empty()) return -1;
    if (current < 0 || current >= (int)controls.size()) return 0;
    auto center = [](const Rect& r, bool x) { return x ? r.x + r.w * .5f : r.y + r.h * .5f; };
    float best = 1e30f;
    int found = current;
    const Rect& from = controls[current].rect;
    for (int i = 0; i < (int)controls.size(); ++i) {
        if (i == current) continue;
        float x = center(controls[i].rect, true) - center(from, true), y = center(controls[i].rect, false) - center(from, false);
        float along = dx ? x * dx : y * dy, across = dx ? std::fabs(y) : std::fabs(x);
        if (along <= .5f) continue;
        float score = along + across * 3.f + across * across / std::max(1.f, along);
        if (score < best) { best = score; found = i; }
    }
    return found;
}

// Vertical scroll region. build() calls State::region() and positions rows with place().
struct ScrollRegion {
    Rect view;
    float content = 0, offset = 0;
    float limit() const { return std::max(0.f, content - view.h); }
    void scroll(float pixels) { offset = clampf(offset + pixels, 0.f, limit()); }
    // content space (0,0 = top left of the view when unscrolled) -> screen
    Rect place(float x, float y, float w, float h) const { return {view.x + x, view.y + y - offset, w, h}; }
    void reveal(const Rect& r) {     // r in screen space
        if (r.y < view.y) scroll(r.y - view.y);
        else if (r.bottom() > view.bottom()) scroll(std::min(r.bottom() - view.bottom(), r.y - view.y));
    }
};

// A footer prompt that is also the binding: pressing vk or the pad button yields Event::SHORTCUT with this id.
struct Shortcut {
    int id = 0;
    int vk = 0;                      // virtual key (g_set.key[...] for game actions)
    unsigned short pad = 0;          // XInput mask: 0x4000 X, 0x8000 Y, 0x20 BACK ...
    std::string label;
};

struct Frame {
    std::vector<Control> controls;
    std::vector<Shortcut> shortcuts;
    // The returned reference is only valid until the next add().
    Control& add(Kind kind, int action, const Rect& rect, const std::string& label, int value = 0) {
        Control c;
        c.kind = kind; c.action = action; c.value = value; c.rect = rect; c.label = label;
        controls.push_back(c);
        return controls.back();
    }
};

struct Input {
    float mx = -1, my = -1;
    int wheel = 0;                   // notches, + = up
    bool mouseDown = false, mousePressed = false;
    bool pressed[256] = {};          // fresh key presses (the pad's d-pad / A / B arrive here as arrows / Enter / Esc)
    unsigned short padPressed = 0;   // fresh XInput buttons (LB / RB / X / Y)
    bool pad = false;                // the last device used was the controller
    bool reduceMotion = false;
    float dt = 0.016f, screenW = 1920, screenH = 1080;
};

enum Cue { CUE_NONE, CUE_HOVER, CUE_FOCUS, CUE_CLICK, CUE_BACK, CUE_DENY, CUE_CHANGE };

struct Event {
    // SELECT: a CARD was previewed by a first click. ACTIVATE: confirm / press. CHANGE: amount, index or text.
    enum Type { NONE, ACTIVATE, SELECT, CHANGE, BACK, DENIED, SHORTCUT, DIALOG };
    Type type = NONE;
    int action = 0, value = 0;       // DIALOG: action = dialog token, value = button id. SHORTCUT: action = id
    float amount = 0;
    int index = 0;
    std::string text;
    Cue cue = CUE_NONE;
};

// ---- modal / confirm dialog --------------------------------------------------------------------------------------
enum { DLG_CANCEL = 0, DLG_YES = 1, DLG_SAVE = 2, DLG_DISCARD = 3 };
struct DialogButton { int id = 0; std::string label; bool destructive = false; };
struct Dialog {
    bool open = false;
    int token = 0;                   // caller's id for what is being asked (negative values are the stack's own)
    std::string title, body;
    std::vector<DialogButton> buttons;
    int focus = 0;
};
// Opens with the safe (first, CANCEL) button focused.
Dialog confirmDialog(int token, const std::string& title, const std::string& body, const std::string& yes, bool destructive = false);
Dialog unsavedDialog(int token);     // CANCEL / DISCARD / SAVE
Rect dialogRect(float W, float H);
std::vector<Control> dialogControls(const Dialog& d, float W, float H);
std::vector<Rect> dropdownRects(const Control& owner, int cursor, float screenH, int& first);   // visible option rows

// ---- on-screen keyboard (controller text entry) ----------------------------------------------------------------
// Characters type themselves; the other keys carry these values.
enum { OSK_DELETE = 1, OSK_CLEAR, OSK_CANCEL, OSK_DONE };
Rect keyboardRect(const Rect& field, float W, float H);              // kept clear of the field being edited
std::vector<Control> keyboardControls(const Rect& field, float W, float H);   // value = the key

// ---- per screen UI state ----------------------------------------------------------------------------------------
struct State {
    int focusAction = 0, focusValue = 0, focusIndex = 0;
    int hover = -1;                  // control under the mouse; never moves focus or selects anything
    int hoverAction = 0, hoverValue = 0;
    float hoverTime = 0, focusTime = 0, pressTime = 0, pageTime = 0;
    int pageDir = 1;                 // +1 entered by push, -1 revealed by back
    Rect bar;                        // animated focus highlight
    bool barValid = false;
    bool dragging = false;           // slider
    bool dropOpen = false;
    int dropCursor = 0;
    bool editing = false;
    std::string editText;
    bool osk = false;                // the on-screen keyboard is up (the controller was used while editing)
    int keyAt = 0;                   // its focused key
    bool pad = false, reduceMotion = false;
    float pmx = -1, pmy = -1;
    bool mouseActive = false;        // a resting cursor stops counting as hover once the keys / pad take over
    std::vector<ScrollRegion> regions;
    Dialog dialog;

    ScrollRegion& region(int id, const Rect& view, float content) {
        if (id >= (int)regions.size()) regions.resize(id + 1);
        ScrollRegion& r = regions[id];
        r.view = view; r.content = content; r.scroll(0);
        return r;
    }
    void focus(int action, int value = 0) { focusAction = action; focusValue = value; }
    // what help text, previews and tooltips describe: the hovered control, else the focused one
    int described(const std::vector<Control>& c) const;
};

int findControl(const std::vector<Control>& c, int action, int value);
Event update(State& s, const Frame& frame, const Input& in);

// ---- motion -----------------------------------------------------------------------------------------------------
// 0..1 ease-out progress of a transition that started `time` seconds ago.
inline float motion(float time, float duration, bool reduce) {
    if (reduce || duration <= 0) return 1;
    float t = 1 - clampf(time / duration, 0.f, 1.f);
    return 1 - t * t * t;
}

// ---- draft model ------------------------------------------------------------------------------------------------
template <class T, class Equal = std::equal_to<T>>
struct Draft {
    T saved{}, value{};
    void load(const T& v) { saved = value = v; }
    bool dirty() const { return !Equal()(saved, value); }
    void commit() { saved = value; }
    void revert() { value = saved; }
};

// ---- screen stack -----------------------------------------------------------------------------------------------
class Stack;
struct Painter;                      // ui_widgets.h

struct Screen {
    State state;
    virtual ~Screen() {}
    virtual void build(Frame& out, float W, float H) = 0;
    virtual void event(Stack&, const Event&) {}
    virtual bool dirty() const { return false; }         // leaving asks Save / Discard / Cancel
    virtual bool save() { return true; }                 // false: stay on the page (report why in the screen)
    virtual void discard() {}
    virtual std::string leaveWarning() const { return std::string(); }   // non empty: leaving asks to confirm
    virtual void leave() {}                              // the page is being popped (after save / discard / confirm)
    virtual bool canLeave() const { return true; }       // false for the home page
    virtual bool overlay() const { return false; }       // keep the page below visible
    virtual void paint(Painter&) {}                      // background, headings, previews (under the controls)
    virtual bool paintControl(Painter&, const Control&, bool /*focused*/) { return false; }   // custom card art
};

class Stack {
public:
    enum { TOKEN_UNSAVED = -1, TOKEN_LEAVE = -2 };
    void push(std::unique_ptr<Screen> screen);
    void pop();                      // immediate, unguarded; safe to call from the screen's own event()
    void clear();
    bool back();                     // Esc / B: guarded pop. False when the top page cannot be left
    Event update(const Input& in);   // returns the event too (its cue is the sound to play)
    Screen* top() const { return pages_.empty() ? nullptr : pages_.back().get(); }
    int depth() const { return (int)pages_.size(); }
    bool empty() const { return pages_.empty(); }
    const std::vector<std::unique_ptr<Screen>>& pages() const { return pages_; }
private:
    std::vector<std::unique_ptr<Screen>> pages_, dead_;   // popped pages live until the next update
};

}  // namespace uikit
