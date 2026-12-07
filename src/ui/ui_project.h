#pragma once
// Shared world -> screen projection for HUD markers. Pure math, screen origin top-left.
#include "../math.h"

// False when the point is behind the camera or outside the near / far planes. The result may be off screen sideways.
inline bool worldToScreen(const Mat4& viewProj, const Vec3& at, float W, float H, Vec2& out) {
    const Vec4 c = viewProj * Vec4(at, 1.0f);
    if (c.w <= 0.1f || c.z < -c.w || c.z > c.w) return false;
    out = Vec2((c.x / c.w * 0.5f + 0.5f) * W, (0.5f - c.y / c.w * 0.5f) * H);
    return true;
}

struct ScreenMarker {
    Vec2 pos;               // inside [margin, size - margin]
    bool onScreen = false;  // true: pos is the projected point itself
    float angle = 0;        // off screen: direction to the target for an arrow (radians, 0 = up, clockwise)
};
// Waypoint placement: the projected point when visible, otherwise clamped to the screen edge (also for targets behind).
inline ScreenMarker screenMarker(const Mat4& viewProj, const Vec3& at, float W, float H, float margin) {
    ScreenMarker m;
    const Vec4 c = viewProj * Vec4(at, 1.0f);
    const float hw = W * 0.5f, hh = H * 0.5f, ew = std::max(1.0f, hw - margin), eh = std::max(1.0f, hh - margin);
    if (c.w > 0.1f) {
        const float dx = c.x / c.w * hw, dy = -c.y / c.w * hh;
        if (std::fabs(dx) <= ew && std::fabs(dy) <= eh) { m.pos = Vec2(hw + dx, hh + dy); m.onScreen = true; return m; }
    }
    // Clip x / y keep the correct side even behind the camera (only the divide by a negative w would mirror them).
    float dx = c.x * hw, dy = -c.y * hh;
    if (std::fabs(dx) < 1e-4f && std::fabs(dy) < 1e-4f) { dx = 0; dy = 1; }   // straight behind: point down
    const float t = std::min(ew / std::max(1e-6f, std::fabs(dx)), eh / std::max(1e-6f, std::fabs(dy)));
    m.pos = Vec2(hw + dx * t, hh + dy * t);
    m.angle = std::atan2(dx, -dy);
    return m;
}
