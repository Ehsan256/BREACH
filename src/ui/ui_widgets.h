#pragma once
// UI toolkit drawing and game glue: widget painting, tooltip, dropdown, dialog, footer prompts, sounds, input.
// Behaviour is in ui_core.h. A screen is used like this:
//     uikit::Input in = uikit::gatherInput(keys, pressed, clicked, mx, my, wheel, dt, width, height);
//     uikit::playCue(audio, stack.update(in).cue, mute);
//     uikit::Painter p(hud, fontSmall, fontBig, width, height);
//     uikit::paintStack(p, stack);
#include "ui_core.h"
#include "ui_icons.h"
#include "ui_theme.h"

class Audio;

namespace uikit {

struct Painter {
    HUD& hud;
    const Font& body;
    const Font& title;
    float W, H, s;                   // s = uiScale: author sizes in 1080p units and multiply by s
    float dx = 0;                    // page slide
    Painter(HUD& h, const Font& bodyFont, const Font& titleFont, float w, float height)
        : hud(h), body(bodyFont), title(titleFont), W(w), H(height), s(uiScale(w, height)) {}
    // size is a 1080p type size (uitheme::TYPE_*); text longer than maxWidth is cut with "..."
    float text(float x, float y, float size, const Vec4& color, const std::string& str, float maxWidth = 0, bool large = false);
    void centered(const Rect& r, float size, const Vec4& color, const std::string& str);
    float wrapped(const Rect& r, float size, const Vec4& color, const std::string& str);   // returns the height used
    float wrappedHeight(float w, float size, const std::string& str) const;                // the height wrapped() needs
};

void paintControls(Painter& p, Screen& screen, const Frame& frame, bool active);
void paintStack(Painter& p, Stack& stack);   // visible pages, then dropdown, tooltip, footer and dialog of the top one

// ---- footer prompts ---------------------------------------------------------------------------------------------
struct Glyph {
    std::string key;                 // keycap text (keyboard / mouse)
    UiPad pad = PAD_COUNT;           // controller glyph; PAD_COUNT: draw the keycap
};
Glyph promptGlyph(const Shortcut& s, bool pad);
unsigned short padActionMask(int action);             // current controller binding of a game Action, 0 if none
Shortcut actionShortcut(int id, int action, const std::string& label);   // follows the player's bindings
std::vector<Shortcut> footerPrompts(const State& state, const Frame& frame);   // accept / back / tabs + shortcuts
void paintFooter(Painter& p, const State& state, const Frame& frame);

// ---- glue -------------------------------------------------------------------------------------------------------
Input gatherInput(const bool* keys, const bool* pressed, bool clicked, float mx, float my, int wheel, float dt, float W, float H);
void playCue(Audio& audio, Cue cue, bool mute = false);

}  // namespace uikit
