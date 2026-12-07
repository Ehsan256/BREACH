// UI toolkit checks (--alltests --suites uitest). Set MW4_UI_SHOT=<file.bmp> to also save a widget gallery.
#include "game.h"
#include "pad.h"
#include "ui/ui_widgets.h"
#include <cstdio>
#include <cstdlib>
#include <functional>

namespace {
using namespace uikit;

enum { A_PLAY = 1, A_TAB, A_CARD, A_VOL, A_TOG, A_DROP, A_NAME, A_ROW, A_LOCKED, A_BACKBTN };

void gallery(Frame& f, State& st, float W, float H) {
    const float s = uiScale(W, H);
    auto at = [&](float x, float y, float w, float h) { return Rect{x * s, y * s, w * s, h * s}; };
    const char* tabs[3] = {"CONTROLS", "AUDIO", "VIDEO"};
    for (int i = 0; i < 3; i++) f.add(TAB, A_TAB, at(80 + 230.f * i, 90, 220, 52), tabs[i], i).selected = i == 0;
    f.add(BUTTON, A_PLAY, at(80, 180, 560, 56), "DEPLOY");
    {
        Control& c = f.add(BUTTON, A_LOCKED, at(80, 244, 560, 56), "LOCKED OPTION");
        c.enabled = false; c.tooltip = "Reach level 12 to unlock this option. Disabled controls stay focusable so the reason can be read.";
    }
    { Control& c = f.add(SLIDER, A_VOL, at(80, 308, 560, 56), "VOLUME"); c.amount = 0.5f; c.step = 0.1f; c.detail = "50%"; }
    f.add(TOGGLE, A_TOG, at(80, 372, 560, 56), "REDUCE MOTION").amount = 0;
    { Control& c = f.add(DROPDOWN, A_DROP, at(80, 436, 560, 56), "QUALITY"); c.options = {"LOW", "MEDIUM", "HIGH", "ULTRA"}; c.index = 1; }
    { Control& c = f.add(TEXT_FIELD, A_NAME, at(80, 500, 560, 56), "NAME"); c.text = "AB"; c.maxLength = 4; }
    for (int i = 0; i < 2; i++) { Control& c = f.add(CARD, A_CARD, at(700 + 290.f * i, 180, 270, 190), i ? "M4" : "MP5", i); c.selected = i == 0; c.detail = "ASSAULT"; }
    ScrollRegion& r = st.region(0, at(700, 400, 560, 200), 10 * 56 * s);
    for (int i = 0; i < 10; i++) {
        Control& c = f.add(LIST_ITEM, A_ROW, r.place(0, i * 56 * s, 560 * s, 52 * s), "SERVER " + std::to_string(i), i);
        c.region = 0; c.detail = "8 / 12";
    }
    f.add(BUTTON, A_BACKBTN, at(700, 630, 270, 56), "BACK");
    f.shortcuts.push_back(actionShortcut(7, ACT_RELOAD, "RESET"));
}

struct Page : Screen {
    int* left; int value = 0; Draft<int> draft; bool saveOk = true; std::string warning; bool home = false;
    Event last;
    explicit Page(int* leaves) : left(leaves) {}
    void build(Frame& f, float W, float H) override { gallery(f, state, W, H); }
    void event(Stack&, const Event& e) override { last = e; }
    bool dirty() const override { return draft.dirty(); }
    bool save() override { if (saveOk) draft.commit(); return saveOk; }
    void discard() override { draft.revert(); }
    std::string leaveWarning() const override { return warning; }
    void leave() override { if (left) ++*left; }
    bool canLeave() const override { return !home; }
};
}  // namespace

int runUiKitTests() {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) { logLine("[uitest] %s %s", ok ? "PASS" : "FAIL", name); ok ? ++pass : ++fail; };
    const Settings saved = g_set;
    const float W = 1920, H = 1080;

    State st;
    Frame f;
    auto build = [&]() { f = Frame(); gallery(f, st, W, H); };
    auto frame = [&](Input in) { build(); in.screenW = W; in.screenH = H; return update(st, f, in); };
    auto key = [&](int vk, bool pad = false) { Input in; in.pad = pad; in.pressed[vk] = true; return frame(in); };
    auto button = [&](unsigned short mask) { Input in; in.pad = true; in.padPressed = mask; return frame(in); };
    auto control = [&](int action, int value = 0) { build(); return f.controls[findControl(f.controls, action, value)]; };
    auto mouse = [&](float x, float y, bool click) { Input in; in.mx = x; in.my = y; in.mousePressed = click; in.mouseDown = click; return frame(in); };
    auto point = [&](int action, int value, bool click) { const Control c = control(action, value); return mouse(c.rect.x + 20, c.rect.y + c.rect.h * 0.5f, click); };

    // ---- focus and spatial navigation
    st.focus(A_PLAY);
    Event e = key(VK_DOWN);
    check("Down moves focus to the control below with a focus cue", st.focusAction == A_LOCKED && e.cue == CUE_FOCUS && e.type == Event::NONE);
    e = key(VK_RETURN);
    check("A disabled control is focusable but denies activation", e.type == Event::DENIED && e.cue == CUE_DENY);
    key(VK_UP); e = key(VK_RETURN);
    check("Enter activates the focused button", e.type == Event::ACTIVATE && e.action == A_PLAY && e.cue == CUE_CLICK);
    key(VK_RIGHT);
    check("Right crosses from the button column to the cards", st.focusAction == A_CARD && st.focusValue == 0);

    // ---- hover never moves focus; cards preview first and confirm second
    e = point(A_CARD, 1, false);
    check("Hover makes a sound and describes the control without moving focus", e.cue == CUE_HOVER && st.focusValue == 0 && st.described(f.controls) == findControl(f.controls, A_CARD, 1));
    { Input in; in.mx = st.pmx; in.my = st.pmy; in.pressed[VK_LEFT] = true; frame(in); }
    check("A resting cursor stops describing once the keys take over", st.hover < 0 && st.described(f.controls) == findControl(f.controls, st.focusAction, st.focusValue));
    st.focus(A_CARD, 0);
    e = point(A_CARD, 1, true);
    check("First click on a card selects it for preview", e.type == Event::SELECT && e.value == 1);
    e = point(A_CARD, 0, true);
    check("Click on the selected card confirms it", e.type == Event::ACTIVATE && e.value == 0);
    st.focus(A_CARD, 1); e = key(VK_RETURN);
    check("Enter on a focused card confirms it", e.type == Event::ACTIVATE && e.value == 1);

    // ---- slider / toggle
    st.focus(A_VOL); e = key(VK_RIGHT);
    check("Right steps a slider instead of leaving it", e.type == Event::CHANGE && std::fabs(e.amount - 0.6f) < 1e-4f && st.focusAction == A_VOL);
    Control c = control(A_VOL);
    e = mouse(c.rect.x + c.rect.w * 0.95f, c.rect.y + 10, true);
    check("Clicking the slider track sets its value", e.type == Event::CHANGE && std::fabs(e.amount - 1.f) < 1e-4f && st.dragging);
    { Input in; in.mx = c.rect.x; in.my = 5; in.mouseDown = true; e = frame(in); }
    check("A slider drag continues outside the row", e.type == Event::CHANGE && e.amount == 0.f);
    frame(Input());
    check("Releasing the button ends the drag", !st.dragging);
    st.focus(A_TOG); e = key(VK_RETURN);
    check("Enter flips a toggle", e.type == Event::CHANGE && e.amount == 1.f);

    // ---- dropdown
    st.focus(A_DROP); key(VK_RETURN);
    check("Enter opens a dropdown on the current option", st.dropOpen && st.dropCursor == 1);
    key(VK_DOWN); e = key(VK_RETURN);
    check("Choosing an option reports its index and closes", !st.dropOpen && e.type == Event::CHANGE && e.index == 2 && e.text == "HIGH");
    key(VK_RETURN); e = key(VK_ESCAPE);
    check("Back closes the dropdown without leaving the page", !st.dropOpen && e.type == Event::NONE);
    key(VK_RETURN);
    { int first = 0; const auto rows = dropdownRects(control(A_DROP), st.dropCursor, H, first); e = mouse(rows[3].x + 5, rows[3].y + 5, true); }
    check("Mouse picks a dropdown option", e.type == Event::CHANGE && e.index == 3 && !st.dropOpen);

    // ---- text field
    st.focus(A_NAME); key(VK_RETURN); key('C'); key('Q'); e = key('D');
    check("Typing edits a bounded draft; letters do not switch tabs", st.editing && st.editText == "ABCQ" && e.cue == CUE_DENY);
    key(VK_BACK); e = key(VK_RETURN);
    check("Enter commits the text", !st.editing && e.type == Event::CHANGE && e.text == "ABC");
    key(VK_RETURN); key('Z'); e = key(VK_ESCAPE);
    check("Escape discards the typing", !st.editing && e.type == Event::NONE);
    {
        auto padKey = [&](int vk, unsigned short mask) { Input in; in.pad = true; in.padPressed = mask; if (vk) in.pressed[vk] = true; return frame(in); };
        auto a = [&]() { return padKey(VK_RETURN, 0x1000); };
        padKey(VK_RETURN, 0x1000);
        check("A on a text field opens the on-screen keyboard", st.editing && st.osk && st.editText == "AB");
        padKey(0, 0x4000); padKey(0, 0x4000);
        a(); padKey(VK_RIGHT, 0); a();
        check("X deletes and the d-pad plus A types keys", st.editText == "QW");
        padKey(0, 0x8000); padKey(VK_LEFT, 0); padKey(VK_LEFT, 0); a();
        check("Y adds a space and the cursor wraps along a row", st.editText == "QW P");
        a();
        check("The keyboard respects the field length", st.editText == "QW P");
        e = padKey(VK_ESCAPE, 0x0010);
        check("START finishes even though it also arrives as Esc", !st.editing && e.type == Event::CHANGE && e.text == "QW P");
        padKey(VK_RETURN, 0x1000); padKey(0, 0x4000); e = padKey(VK_ESCAPE, 0x2000);
        check("B cancels the keyboard without a change", !st.editing && e.type == Event::NONE);
        padKey(VK_RETURN, 0x1000); st.editText.clear();
        bool reached = true;
        for (const Control& k : keyboardControls(control(A_NAME).rect, W, H)) {   // walk to every key with the d-pad
            const auto keys = keyboardControls(control(A_NAME).rect, W, H);
            for (int step = 0; step < 40 && keys[st.keyAt].value != k.value; step++) {
                const Rect &at = keys[st.keyAt].rect;
                padKey(at.y < k.rect.y ? VK_DOWN : at.y > k.rect.y ? VK_UP : at.x < k.rect.x ? VK_RIGHT : VK_LEFT, 0);
            }
            reached &= keys[st.keyAt].value == k.value;
        }
        check("Every key is reachable with the d-pad", reached);
        // the mouse works on the same keyboard, and a click inside it never ends the edit
        const auto keys = keyboardControls(control(A_NAME).rect, W, H);
        mouse(keys[10].rect.x + 4, keys[10].rect.y + 4, true);
        const Rect box = keyboardRect(control(A_NAME).rect, W, H);
        mouse(box.x + 2, box.y + 2, true);
        check("Clicking a key types it and the panel keeps the edit open", st.editing && st.editText == "Q");
        key(VK_BACK); key('Z');
        check("A physical keyboard still types while the keyboard is up", st.editText == "Z");
        e = mouse(keys.back().rect.x + 4, keys.back().rect.y + 4, true);
        check("DONE commits the draft", !st.editing && e.type == Event::CHANGE && e.text == "Z");
        bool clear = true;
        for (const auto& size : {std::make_pair(800.f, 600.f), std::make_pair(1280.f, 720.f), std::make_pair(1920.f, 1080.f), std::make_pair(2560.f, 1080.f)}) {
            const float s = uiScale(size.first, size.second);
            for (const Rect& field : {Rect{48 * s, 120 * s, 270 * s, 44 * s}, Rect{48 * s, size.second - 118 * s, 480 * s, 52 * s}}) {
                const Rect k = keyboardRect(field, size.first, size.second);
                clear &= k.x >= 0 && k.y >= 0 && k.right() <= size.first && k.bottom() <= size.second && (k.bottom() <= field.y || k.y >= field.bottom());
            }
        }
        check("The keyboard fits the screen and never covers its field", clear);
    }

    // ---- tabs, shortcuts, back
    st.focus(A_PLAY); e = key('E');
    check("E switches to the next tab", e.type == Event::ACTIVATE && e.action == A_TAB && e.value == 1);
    e = button(0x0100);
    check("LB switches to the previous tab with wrap-around", e.type == Event::ACTIVATE && e.action == A_TAB && e.value == 2);
    e = key(g_set.key[ACT_RELOAD]);
    check("A shortcut follows the bound key", e.type == Event::SHORTCUT && e.action == 7);
    e = button(g_pad.bReload);
    check("A shortcut follows the bound controller button", e.type == Event::SHORTCUT && e.action == 7);
    e = key(VK_ESCAPE);
    check("Escape reports back with its cue", e.type == Event::BACK && e.cue == CUE_BACK);

    // ---- scroll region
    st.focus(A_ROW, 0); st.regions[0].offset = 0;
    for (int i = 0; i < 9; i++) key(VK_DOWN);
    check("Keyboard navigation walks off-screen rows and scrolls them into view",
          st.focusAction == A_ROW && st.focusValue == 9 && st.regions[0].offset > 0 && control(A_ROW, 9).rect.bottom() <= st.regions[0].view.bottom() + 1);
    key(VK_DOWN);
    check("Leaving the end of a list reaches the button below it", st.focusAction == A_BACKBTN);
    st.regions[0].offset = 0; key(VK_UP);
    check("Entering a list from below picks a visible row", st.focusAction == A_ROW && control(A_ROW, st.focusValue).rect.y < st.regions[0].view.bottom());
    c = control(A_ROW, 8);
    e = mouse(c.rect.x + 10, c.rect.y + 10, true);
    check("Clipped rows cannot be clicked", !(e.type == Event::ACTIVATE && e.value == 8));
    { Input in; in.mx = st.regions[0].view.x + 5; in.my = st.regions[0].view.y + 5; in.wheel = -1; st.regions[0].offset = 0; frame(in); }
    check("The mouse wheel scrolls the region under the cursor", st.regions[0].offset > 0);

    // ---- footer prompts
    {
        Shortcut accept; accept.vk = VK_RETURN; accept.pad = 0x1000;
        check("Prompts show the keycap on keyboard and the glyph on controller",
              promptGlyph(accept, false).key == "ENTER" && promptGlyph(accept, false).pad == PAD_COUNT && promptGlyph(accept, true).pad == PAD_A);
        g_set.key[ACT_RELOAD] = 'P';
        check("Action prompts use the rebound key", promptGlyph(actionShortcut(1, ACT_RELOAD, "X"), false).key == keyName('P'));
        g_set.key[ACT_RELOAD] = saved.key[ACT_RELOAD];
        build();
        check("The footer lists select, back, tab and screen shortcuts", footerPrompts(st, f).size() == 5);
    }

    // ---- motion
    {
        State a; Frame two;
        two.add(BUTTON, 1, {0, 0, 100, 40}, "A"); two.add(BUTTON, 2, {0, 100, 100, 40}, "B");
        Input in; update(a, two, in); a.focus(2); update(a, two, in);
        check("The focus highlight slides between controls", a.bar.y > 0 && a.bar.y < 100);
        in.reduceMotion = true; a.focus(1); update(a, two, in);
        check("Reduce Motion moves it instantly", a.bar.y == 0);
        check("Reduce Motion skips page transitions", motion(0, uitheme::MOTION_PAGE, true) == 1 && motion(0, uitheme::MOTION_PAGE, false) == 0 && motion(1, uitheme::MOTION_PAGE, false) == 1);
    }

    // ---- draft, dialogs and the screen stack
    {
        Draft<int> d; d.load(3); d.value = 4;
        const bool dirty = d.dirty(); d.revert();
        check("Draft tracks, reverts and commits changes", dirty && !d.dirty() && d.value == 3 && (d.value = 5, d.commit(), !d.dirty() && d.saved == 5));

        int leaves = 0;
        Stack stack;
        auto home = std::make_unique<Page>(&leaves); home->home = true;
        Page* hp = home.get();
        stack.push(std::move(home));
        auto step = [&](int vk) { Input in; in.screenW = W; in.screenH = H; if (vk) in.pressed[vk] = true; return stack.update(in); };
        step(0); step(VK_ESCAPE);
        check("Back on the home page keeps it and reports to the screen", stack.depth() == 1 && hp->last.type == Event::BACK);

        auto page = std::make_unique<Page>(&leaves);
        Page* p = page.get();
        stack.push(std::move(page)); p->draft.load(1); p->draft.value = 2; step(0); step(VK_ESCAPE);
        check("Leaving a dirty page asks Save / Discard / Cancel", stack.depth() == 2 && p->state.dialog.open && p->state.dialog.buttons.size() == 3);
        step(VK_RETURN);
        check("Cancel is focused first and keeps the draft", stack.depth() == 2 && !p->state.dialog.open && p->draft.value == 2);
        p->saveOk = false; step(VK_ESCAPE); step(VK_RIGHT); step(VK_RIGHT); step(VK_RETURN);
        check("A failed save keeps the page and the draft", stack.depth() == 2 && p->draft.dirty());
        step(VK_ESCAPE); step(VK_RIGHT); step(VK_RETURN);
        check("Discard reverts and leaves", stack.depth() == 1 && leaves == 1);

        page = std::make_unique<Page>(&leaves); p = page.get(); p->warning = "The lobby will close.";
        stack.push(std::move(page)); step(0); step(VK_ESCAPE); step(VK_ESCAPE);
        check("Cancelling a leave warning stays on the page", stack.depth() == 2 && leaves == 1);
        step(VK_ESCAPE); step(VK_RIGHT); step(VK_RETURN);
        check("Confirming the warning leaves once", stack.depth() == 1 && leaves == 2 && stack.top() == hp && hp->state.pageDir == -1);

        hp->state.dialog = confirmDialog(42, "QUIT?", "Close the game.", "QUIT", true);
        const auto buttons = dialogControls(hp->state.dialog, W, H);
        Input in; in.screenW = W; in.screenH = H; in.mx = buttons[1].rect.x + 5; in.my = buttons[1].rect.y + 5; in.mousePressed = true;
        e = stack.update(in);
        check("A modal reports the clicked button to its owner", e.type == Event::DIALOG && e.action == 42 && e.value == DLG_YES && hp->last.action == 42);
    }

    // ---- setting
    {
        const std::string path = settingsPath() + ".uitest";
        g_set.reduceMotion = true; settingsSaveTo(path); g_set.reduceMotion = false; settingsLoadFrom(path);
        check("Reduce Motion is saved and loaded", g_set.reduceMotion);
        std::remove(path.c_str());
        g_set = saved;
    }

    g_set = saved;
    logLine("[uitest] %d passed, %d failed", pass, fail);
    return fail;
}

// Breach.exe --ui-gallery-test (needs the GL window, so it is not part of --alltests): paints every widget, the
// dropdown and a dialog, checks for GL errors and saves ui_gallery*.bmp in the working folder.
int runUiGallery(HUD& hud, const Font& body, const Font& title, int w, int h, const std::function<void(const char*)>& screenshot) {
    int fail = 0;
    Stack stack;
    auto page = std::make_unique<Page>(nullptr);
    Page* p = page.get();
    p->state.focus(A_PLAY);
    stack.push(std::move(page));
    Input in; in.screenW = (float)w; in.screenH = (float)h; in.reduceMotion = true; in.dt = 1.f;
    stack.update(in);
    while (glGetError() != GL_NO_ERROR) {}
    auto draw = [&](const char* file) {
        glBindFramebuffer(0x8D40, 0);
        glViewport(0, 0, w, h);
        hud.begin(w, h);
        hud.rect(0, 0, (float)w, (float)h, uitheme::BACKGROUND);
        Painter painter(hud, body, title, (float)w, (float)h);
        paintStack(painter, stack);
        hud.end();
        const bool ok = glGetError() == GL_NO_ERROR && hud.clips.empty();
        logLine("[uitest] %s paint %s", ok ? "PASS" : "FAIL", file);
        fail += !ok;
        screenshot(file);
    };
    draw("ui_gallery.bmp");
    p->state.focus(A_DROP); p->state.barValid = false; stack.update(in);
    p->state.dropOpen = true; p->state.dropCursor = 2; in.pad = true; stack.update(in);
    draw("ui_gallery_dropdown.bmp");
    p->state.dropOpen = false; p->state.dialog = unsavedDialog(1);
    draw("ui_gallery_dialog.bmp");
    p->state.dialog.open = false; p->state.focus(A_NAME); p->state.barValid = false; stack.update(in);
    p->state.editing = p->state.osk = true; p->state.editText = "ALPHA"; p->state.keyAt = 10;
    draw("ui_gallery_keyboard.bmp");
    return fail;
}
