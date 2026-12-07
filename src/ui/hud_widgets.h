#pragma once
// Shared gameplay HUD widgets and the ModeHud interface. A mode describes what it wants shown by filling a ModeHud;
// Game::drawModeHud places every piece in its hud_layout.h zone. Modes do not draw their own strips, banners,
// objective lines, markers or prompts.
#include "ui_icons.h"
#include "ui_theme.h"
#include "ui_project.h"
#include <vector>

namespace hudw {

struct ScoreSide {
    std::string label, value;
    Vec4 color = uitheme::INK;
    float fraction = -1;                    // 0..1 progress bar toward the goal, < 0 hides it
};
struct ScoreStrip {                         // HE_STATUS
    bool show = false;
    ScoreSide left, right;
    std::string clock, caption;
    Vec4 clockColor = uitheme::INK, captionColor = uitheme::DIM;
};
struct Objective {                          // HE_OBJECTIVE: one line, optionally a second one and a bar
    std::string text, detail;
    Vec4 color = uitheme::AMBER;
    float progress = -1;
};
struct Banner {                             // HE_BANNER (y overrides the zone top when >= 0, in pixels)
    std::string title, sub, foot;
    Vec4 color = uitheme::AMBER;
    float alpha = 1, y = -1;
};
struct CardLine { std::string text; Vec4 color = uitheme::DIM; };
struct Card {                               // HE_TEAMMATES: the mode's own record / role panel
    std::string title, big;
    Vec4 accent = uitheme::AMBER;
    std::vector<CardLine> lines;
};
struct Prompt {                             // interaction prompt under the reticle, with a hold ring
    std::string key, text;                  // key "" = plain notice
    Vec4 color = uitheme::AMBER;
    float progress = -1;                    // hold progress 0..1, < 0 hides the ring
    float y = -1;                           // pixels, < 0 = HE_PROMPT
};
struct Waypoint {
    Vec3 pos;
    std::string label;
    Vec4 color = uitheme::AMBER;
    UiIcon icon = ICON_OBJECTIVE;
    bool edge = true;                       // clamp to the screen edge with an arrow when off screen
    bool distance = true;
    float ring = -1;                        // capture / contest progress around the icon
    float pulse = 0;                        // 0..1 extra size, for attention
};

// True when the view ray passes close to a standing body at `feet`: the rule for naming an enemy.
inline bool aimedAt(const Vec3& eye, const Vec3& forward, const Vec3& feet, float range = 60.0f) {
    const Vec3 to = feet + Vec3(0, 1.1f, 0) - eye;
    const float along = dot(to, forward);
    if (along <= 0.5f || along > range) return false;
    const Vec3 miss = to - forward * along;
    return miss.x * miss.x + miss.z * miss.z < 0.55f * 0.55f && std::fabs(miss.y) < 0.95f;
}

// screenMarker, with off screen arrows additionally kept clear of the top stack and the bottom panels.
inline ScreenMarker placeWaypoint(const Mat4& vp, const Vec3& at, float W, float H, float ui) {
    ScreenMarker m = screenMarker(vp, at, W, H, 64.0f * ui);
    if (!m.onScreen) m.pos.y = clampf(m.pos.y, std::min(150.0f * ui, H * 0.3f), std::max(H - 170.0f * ui, H * 0.6f));
    return m;
}

}  // namespace hudw

struct ModeHud {
    hudw::ScoreStrip score;
    hudw::Objective objective;
    hudw::Banner banner;
    hudw::Card card;
    hudw::Prompt prompt;
    std::vector<hudw::Waypoint> waypoints;
};
