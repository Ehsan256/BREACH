#include "level_kit.h"
#include "level_audit.h"
#include "vegetation.h"
#include <cmath>
#include <algorithm>
#include <queue>

static inline Vec3 V3(float r, float g, float b) { return Vec3(r, g, b); }

static Vec3 glow(Vec3 c) { return c * (2.8f / std::max(0.2f, std::max(c.x, std::max(c.y, c.z)))); }

static Vec3 barrelColor(int v) {
    switch (((v % 6) + 6) % 6) {
        case 0: return V3(0.55f, 0.22f, 0.14f);
        case 1: return V3(0.30f, 0.35f, 0.24f);
        case 2: return V3(0.20f, 0.30f, 0.50f);
        case 3: return V3(0.72f, 0.58f, 0.16f);
        case 4: return V3(0.45f, 0.47f, 0.48f);
        default: return V3(0.16f, 0.16f, 0.17f);
    }
}

// ------------------------------------------------------------------ drums, pipes, tanks

void LevelKit::barrel(Vec3 p, int variant, bool collide) {
    Vec3 c = barrelColor(variant);
    std::vector<LP> pr = {
        LP(0, 0, true), LP(0.255f, 0, true, 0.6f), LP(0.272f, 0.03f, true, 0.7f), LP(0.292f, 0.07f, false, 0.85f),
        LP(0.296f, 0.16f), LP(0.287f, 0.20f, false, 0.85f), LP(0.296f, 0.24f), LP(0.298f, 0.41f),
        LP(0.287f, 0.45f, false, 0.85f), LP(0.298f, 0.49f), LP(0.298f, 0.68f), LP(0.287f, 0.72f, false, 0.85f),
        LP(0.296f, 0.76f), LP(0.296f, 0.85f), LP(0.280f, 0.89f, false, 0.75f), LP(0.268f, 0.92f, true, 0.7f),
        LP(0.252f, 0.92f, true, 0.7f), LP(0.236f, 0.90f, true, 0.55f), LP(0.0f, 0.90f, true, 0.6f)};
    lathe(MAT_METAL, Mat4::translation(p), pr, 16, c, 1.6f);
    // bungs
    cylM(MAT_METAL, Mat4::translation(p + Vec3(0.10f, 0.9f, 0.04f)), 0.045f, 0.03f, c * 0.55f, 8, 1.0f);
    cylM(MAT_METAL, Mat4::translation(p + Vec3(-0.09f, 0.9f, -0.06f)), 0.035f, 0.025f, c * 0.5f, 8, 1.0f);
    if (collide) { col.push_back({p + Vec3(-0.30f, 0, -0.30f), p + Vec3(0.30f, 0.92f, 0.30f)}); col.back().mat = MAT_METAL; }
}

void LevelKit::barrelStack(Vec3 p, int n, float yaw) {
    Vec3 offs[6] = {{0, 0, 0}, {0.62f, 0, 0.08f}, {0.28f, 0, 0.55f}, {-0.36f, 0, 0.5f}, {1.2f, 0, 0.5f}, {-0.7f, 0, -0.1f}};
    float ca = std::cos(yaw), sa = std::sin(yaw);
    for (int i = 0; i < std::min(n, 6); i++) {
        Vec3 o = offs[i];
        Vec3 w(o.x * ca + o.z * sa, 0, -o.x * sa + o.z * ca);
        barrel(p + w, (int)(rnd() * 5.9f), true);
    }
}

void LevelKit::drumLying(Vec3 p, float yaw, Vec3 c) {
    std::vector<LP> pr = {LP(0, -0.46f, true), LP(0.26f, -0.46f, true), LP(0.29f, -0.40f), LP(0.298f, -0.30f), LP(0.28f, -0.22f, false, 0.8f),
                          LP(0.298f, -0.14f), LP(0.298f, 0.14f), LP(0.28f, 0.22f, false, 0.8f), LP(0.298f, 0.30f), LP(0.29f, 0.40f),
                          LP(0.26f, 0.46f, true), LP(0, 0.46f, true)};
    Mat4 m = Mat4::translation(p + Vec3(0, 0.30f, 0)) * Mat4::rotationY(yaw) * Mat4::rotationX(PI * 0.5f);
    lathe(MAT_METAL, m, pr, 14, c, 1.6f);
    colYaw(p + Vec3(0, 0.30f, 0), Vec3(0.6f, 0.6f, 0.92f), yaw); col.back().mat=MAT_METAL;
}

void LevelKit::pipeRun(Vec3 a, Vec3 b, float r, Vec3 color, int brackets) {
    tube(MAT_METAL, a, b, r, color, false, 12);
    Vec3 d = normalize(b - a);
    float L = length(b - a);
    for (int e = 0; e < 2; e++) {
        Vec3 p = e ? b - d * 0.06f : a;
        tube(MAT_METAL, p, p + d * 0.06f, r * 1.28f, color * 0.75f, false, 12);
    }
    for (int i = 1; i <= brackets; i++) {
        Vec3 p = a + d * (L * i / (brackets + 1));
        tube(MAT_METAL, p - d * 0.04f, p + d * 0.04f, r * 1.22f, color * 0.6f, false, 12);
    }
}

void LevelKit::tankV(Vec3 base, float r, float h, Vec3 color, bool ladder) {
    std::vector<LP> pr = {LP(0, 0.15f, true), LP(r * 0.96f, 0.15f, true, 0.55f), LP(r, 0.25f, true, 0.7f), LP(r, h - r * 0.25f),
                          LP(r * 0.96f, h - r * 0.12f, false, 0.95f), LP(r * 0.78f, h + r * 0.10f, false, 1.0f),
                          LP(r * 0.45f, h + r * 0.20f, false, 1.05f), LP(0, h + r * 0.24f, true, 1.05f)};
    lathe(MAT_METAL, Mat4::translation(base), pr, 20, color, 2.2f);
    // bands
    for (int i = 1; i <= 3; i++) {
        float y = h * i / 4.0f;
        lathe(MAT_METAL, Mat4::translation(base + Vec3(0, y, 0)),
              {LP(r * 0.99f, -0.05f, true, 0.7f), LP(r * 1.02f, -0.03f, true, 0.7f), LP(r * 1.02f, 0.03f, true, 0.7f), LP(r * 0.99f, 0.05f, true, 0.7f)}, 20, color * 0.8f, 2.0f);
    }
    // legs / skirt posts
    for (int i = 0; i < 4; i++) {
        float a = i * PI * 0.5f + 0.4f;
        cylM(MAT_METAL, Mat4::translation(base + Vec3(std::cos(a) * r * 0.85f, 0, std::sin(a) * r * 0.85f)), 0.07f, 0.4f, color * 0.6f, 8, 1.0f);
    }
    if (ladder) {
        for (int s = -1; s <= 1; s += 2) tube(MAT_METAL, base + Vec3(r + 0.02f, 0.2f, s * 0.2f), base + Vec3(r + 0.02f, h, s * 0.2f), 0.025f, V3(0.4f, 0.4f, 0.42f), false, 6);
        for (float y = 0.5f; y < h; y += 0.4f) tube(MAT_METAL, base + Vec3(r + 0.02f, y, -0.2f), base + Vec3(r + 0.02f, y, 0.2f), 0.018f, V3(0.4f, 0.4f, 0.42f), false, 5);
    }
    col.push_back({base - Vec3(r * 0.9f, 0, r * 0.9f), base + Vec3(r * 0.9f, h + r * 0.2f, r * 0.9f)});col.back().mat=MAT_METAL;
}

void LevelKit::tankH(Vec3 base, float r, float len, float yaw, Vec3 color) {
    std::vector<LP> pr;
    int cap = 6;
    pr.push_back(LP(0, -len * 0.5f - r * 0.55f, true));
    for (int i = 1; i <= cap; i++) {
        float t = (float)i / cap * PI * 0.5f;
        pr.push_back(LP(r * std::sin(t), -len * 0.5f - r * 0.55f * std::cos(t), false, 0.95f));
    }
    pr.push_back(LP(r, len * 0.5f));
    for (int i = cap - 1; i >= 0; i--) {
        float t = (float)i / cap * PI * 0.5f;
        pr.push_back(LP(r * std::sin(t), len * 0.5f + r * 0.55f * std::cos(t), false, 0.95f));
    }
    pr.back().hard = true;
    Mat4 m = Mat4::translation(base + Vec3(0, r + 0.35f, 0)) * Mat4::rotationY(yaw) * Mat4::rotationX(PI * 0.5f);
    lathe(MAT_METAL, m, pr, 18, color, 2.2f);
    for (int s = -1; s <= 1; s += 2) {
        Mat4 sm = Mat4::translation(base) * Mat4::rotationY(yaw) * Mat4::translation(Vec3(0, 0.2f, s * len * 0.3f));
        boxM(MAT_CONCRETE, sm, Vec3(r * 1.5f, 0.45f, 0.35f), V3(0.55f, 0.55f, 0.52f), 1.0f);
    }
    Mat4 hm = Mat4::translation(base) * Mat4::rotationY(yaw) * Mat4::translation(Vec3(0, r * 2 + 0.38f, 0));
    cylM(MAT_METAL, hm, 0.28f, 0.14f, color * 0.7f, 12, 1.0f);
    colYaw(base + Vec3(0, r + 0.35f, 0), Vec3(r * 2, r * 2 + 0.7f, len + r * 1.1f), yaw); col.back().mat=MAT_METAL;
}

void LevelKit::cableSpool(Vec3 base) {
    std::vector<LP> pr = {LP(0, 0, true), LP(0.58f, 0, true, 0.8f), LP(0.6f, 0.02f, true, 0.8f), LP(0.6f, 0.08f, true, 0.8f), LP(0.4f, 0.08f, true, 0.7f),
                          LP(0.28f, 0.1f, false, 0.55f), LP(0.28f, 0.7f, false, 0.55f), LP(0.4f, 0.72f, true, 0.7f), LP(0.6f, 0.72f, true, 0.8f),
                          LP(0.6f, 0.8f, true, 0.8f), LP(0.58f, 0.8f, true, 0.8f), LP(0, 0.8f, true)};
    lathe(MAT_WOOD, Mat4::translation(base), pr, 16, V3(0.85f, 0.68f, 0.46f), 1.5f);
    col.push_back({base - Vec3(0.6f, 0, 0.6f), base + Vec3(0.6f, 0.8f, 0.6f)});
}

// ------------------------------------------------------------------ cover

static void bagPiece(LevelKit& k, Vec3 pos, float yaw, Vec3 col, float len, float h, float w) {
    // pillow-shaped bag: octagonal cross-section extruded along the bag length (22 triangles)
    float hw = w * 0.5f, hh = h * 0.5f, cx = hw * 0.55f, cy = hh * 0.55f;
    std::vector<Vec2> pr = {Vec2(-cx, -hh), Vec2(cx, -hh), Vec2(hw, -cy), Vec2(hw, cy), Vec2(cx, hh), Vec2(-cx, hh), Vec2(-hw, cy), Vec2(-hw, -cy)};
    k.prism(MAT_SAND, matTY(pos, yaw) * Mat4::rotationY(PI * 0.5f), pr, len, col, 1.0f, 0.5f);
}

void LevelKit::sandbagWall(Vec3 a, Vec3 b, int rows, bool collide) {
    Vec3 d = b - a;
    d.y = 0;
    float L = length(d);
    if (L < 0.2f) return;
    Vec3 dir = d / L;
    float yaw = std::atan2(-dir.z, dir.x);        // local +x -> dir
    float bl = 0.58f, bh = 0.26f, bw = 0.38f;
    for (int r = 0; r < rows; r++) {
        int n = std::max(1, (int)std::floor((L - (r & 1 ? bl * 0.5f : 0)) / bl));
        float off = (r & 1) ? bl * 0.5f : 0.0f;
        float used = n * bl;
        float start = (L - used) * 0.5f + off * 0.0f + bl * 0.5f;
        if (r & 1) start = (L - used) * 0.5f + bl * 0.5f + bl * 0.2f;
        for (int i = 0; i < n; i++) {
            float t = start + i * bl;
            if (t > L - bl * 0.3f) continue;
            Vec3 p = a + dir * t + Vec3(0, a.y * 0 + bh * 0.5f + r * (bh - 0.02f), 0);
            float j = rr(-0.03f, 0.03f);
            Vec3 c(1.02f + rr(-0.06f, 0.05f), 0.95f + rr(-0.06f, 0.04f), 0.78f + rr(-0.06f, 0.04f));
            bagPiece(*this, p + Vec3(-dir.z, 0, dir.x) * j, yaw + rr(-0.07f, 0.07f), c, bl * 0.97f, bh, bw);
        }
    }
    if (collide) {
        float hh = rows * (bh - 0.02f) + 0.04f;
        // split into ~1.8m pieces so diagonal runs do not get a huge AABB
        int pieces = std::max(1, (int)std::ceil(L / 1.8f));
        bool axis = std::fabs(dir.x) < 0.02f || std::fabs(dir.z) < 0.02f;
        if (axis) pieces = 1;
        for (int i = 0; i < pieces; i++) {
            Vec3 p0 = a + dir * (L * i / pieces), p1 = a + dir * (L * (i + 1) / pieces);
            Vec3 mn = minv(p0, p1) - Vec3(bw * 0.5f, 0, bw * 0.5f), mx = maxv(p0, p1) + Vec3(bw * 0.5f, hh, bw * 0.5f);
            mn.y = a.y; mx.y = a.y + hh;
            if (axis) {
                if (std::fabs(dir.x) < 0.02f) { mn.x = a.x - bw * 0.5f; mx.x = a.x + bw * 0.5f; }
                else { mn.z = a.z - bw * 0.5f; mx.z = a.z + bw * 0.5f; }
            }
            col.push_back({mn, mx});
        }
    }
}

void LevelKit::sandbagRing(Vec3 c, float radius, int rows, float gapAngle, float gapWidth) {
    int n = std::max(8, (int)(radius * 2.0f * PI / 1.7f));
    for (int i = 0; i < n; i++) {
        float a0 = (float)i / n * 2.0f * PI, a1 = (float)(i + 1) / n * 2.0f * PI;
        float am = (a0 + a1) * 0.5f;
        float diff = std::fabs(std::remainder(am - gapAngle, 2.0f * PI));
        if (diff < gapWidth * 0.5f / radius * 1.0f + 0.01f) continue;
        Vec3 p0 = c + Vec3(std::cos(a0) * radius, 0, std::sin(a0) * radius);
        Vec3 p1 = c + Vec3(std::cos(a1) * radius, 0, std::sin(a1) * radius);
        sandbagWall(p0, p1, rows, true);
    }
}

void LevelKit::tire(Vec3 p, float r, bool upright, float yaw) {
    Mat4 m = Mat4::translation(p + Vec3(0, upright ? r : 0.12f, 0)) * Mat4::rotationY(yaw);
    if (upright) m = m * Mat4::rotationX(PI * 0.5f);
    torus(MAT_METAL, m, r - 0.12f, 0.12f, V3(0.08f, 0.08f, 0.085f), 16, 8, 1.0f);
}

void LevelKit::tireStack(Vec3 p, int n) {
    for (int i = 0; i < n; i++) tire(p + Vec3(rr(-0.03f, 0.03f), i * 0.24f, rr(-0.03f, 0.03f)), 0.40f, false, rr(0, 3));
    col.push_back({p - Vec3(0.4f, 0, 0.4f), p + Vec3(0.4f, n * 0.24f + 0.02f, 0.4f)});
}

void LevelKit::crate(Vec3 c, float s, float yaw, bool collide) {
    Vec3 wood(0.92f, 0.76f, 0.52f), dark(0.62f, 0.48f, 0.30f);
    Mat4 m = matTY(c, yaw);
    rbox(MAT_WOOD, m, Vec3(s, s, s), std::min(0.06f, s * 0.07f), wood, 1, 1.0f);
    float e = s * 0.5f, t = 0.07f * s + 0.02f;
    // edge frame: 4 verticals + top/bottom perimeter
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(sx * (e - t * 0.5f), 0, sz * (e - t * 0.5f))), Vec3(t, s * 1.012f, t), dark, 1.0f);
    for (int sy = -1; sy <= 1; sy += 2) {
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(0, sy * (e - t * 0.5f), e - t * 0.5f)), Vec3(s * 1.012f, t, t), dark, 1.0f);
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(0, sy * (e - t * 0.5f), -e + t * 0.5f)), Vec3(s * 1.012f, t, t), dark, 1.0f);
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(e - t * 0.5f, sy * (e - t * 0.5f), 0)), Vec3(t, t, s * 1.012f), dark, 1.0f);
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(-e + t * 0.5f, sy * (e - t * 0.5f), 0)), Vec3(t, t, s * 1.012f), dark, 1.0f);
    }
    // X brace on two faces
    for (int f = 0; f < 2; f++) {
        float zz = (f ? -1 : 1) * (e + 0.004f);
        for (int d = -1; d <= 1; d += 2)
            boxM(MAT_WOOD, m * Mat4::translation(Vec3(0, 0, zz)) * Mat4::rotationZ(d * 0.78f), Vec3(s * 1.2f, t * 0.8f, 0.012f), dark * 0.95f, 1.0f);
    }
    if (collide) { tagMat = MAT_WOOD; colYaw(c, Vec3(s, s, s), yaw); tagMat = -1; }
}

void LevelKit::crateStack(Vec3 base, float s, float yaw, int n) {
    for (int i = 0; i < n; i++) {
        float j = i ? rr(-0.06f, 0.06f) : 0;
        crate(base + Vec3(j, s * 0.5f + i * s, rr(-0.05f, 0.05f) * (i > 0)), s, yaw + (i ? rr(-0.15f, 0.15f) : 0), true);
    }
}

void LevelKit::pallet(Vec3 c, float yaw) {
    Mat4 m = matTY(c, yaw);
    Vec3 w(0.72f, 0.56f, 0.36f);
    for (int i = -2; i <= 2; i++) boxM(MAT_WOOD, m * Mat4::translation(Vec3(i * 0.24f, 0.13f, 0)), Vec3(0.18f, 0.025f, 1.2f), w, 1.0f);
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)
        boxM(MAT_WOOD, m * Mat4::translation(Vec3(i * 0.42f, 0.065f, j * 0.5f)), Vec3(0.11f, 0.11f, 0.11f), w * 0.85f, 1.0f);
}

void LevelKit::jersey(Vec3 base, float yaw, float len) {
    std::vector<Vec2> pr = {Vec2(-0.42f, 0), Vec2(0.42f, 0), Vec2(0.37f, 0.17f), Vec2(0.20f, 0.70f), Vec2(0.15f, 0.93f),
                            Vec2(0.08f, 1.04f), Vec2(-0.08f, 1.04f), Vec2(-0.15f, 0.93f), Vec2(-0.20f, 0.70f), Vec2(-0.37f, 0.17f)};
    float v = rr(0.94f, 1.04f);
    prism(MAT_CONCRETE, matTY(base, yaw), pr, len, V3(v, v * 0.98f, v * 0.92f), 1.6f, 0.55f);
    boxM(MAT_METAL, matTY(base, yaw) * Mat4::translation(Vec3(0, 0.5f, len * 0.5f + 0.003f)), Vec3(0.2f, 0.12f, 0.01f), V3(1.3f, 0.9f, 0.15f), 1.0f);
    colYawChunks(base + Vec3(0, 0.52f, 0), Vec3(0.84f, 1.04f, len), yaw, 3);
}

void LevelKit::bollard(Vec3 base, float h, Vec3 color) {
    lathe(MAT_METAL, Mat4::translation(base),
          {LP(0, 0, true), LP(0.13f, 0, true, 0.7f), LP(0.13f, 0.05f, true, 0.7f), LP(0.09f, 0.08f, true), LP(0.085f, h - 0.1f), LP(0.095f, h - 0.06f, true), LP(0.09f, h - 0.02f, true), LP(0.05f, h, true), LP(0, h, true)},
          10, color, 1.0f);
    col.push_back({base - Vec3(0.1f, 0, 0.1f), base + Vec3(0.1f, h, 0.1f)});
}

// ------------------------------------------------------------------ containers

void LevelKit::container(Vec3 c, float yaw, Vec3 color, bool collide) {
    const float L = 6.1f, W = 2.44f, H = 2.6f;
    Mat4 m = matTY(c, yaw);
    Vec3 frame = color * 0.72f;
    boxM(MAT_METAL, m, Vec3(L - 0.04f, H - 0.12f, W - 0.14f), color * 0.85f, 2.0f);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 o = m.transformPoint(Vec3(-L * 0.5f + 0.15f, -H * 0.5f + 0.12f, s * (W * 0.5f - 0.07f)));
        corrugated(MAT_METAL, o, m.transformDir(Vec3(1, 0, 0)), m.transformDir(Vec3(0, 1, 0)), m.transformDir(Vec3(0, 0, (float)s)),
                   L - 0.3f, H - 0.24f, 0.4f, 0.06f, color, 1.6f);
        // top & bottom rails
        for (int y = -1; y <= 1; y += 2)
            boxM(MAT_METAL, m * Mat4::translation(Vec3(0, y * (H * 0.5f - 0.06f), s * (W * 0.5f - 0.05f))), Vec3(L, 0.12f, 0.12f), frame, 1.0f);
        // label patches
        Vec3 patch = lerp(color, V3(0.9f, 0.88f, 0.8f), 0.55f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(rr(-1.8f, 1.2f), 0.5f, s * (W * 0.5f + 0.012f))), Vec3(0.9f, 0.34f, 0.012f), patch, 1.0f);
    }
    // corner posts
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * (L * 0.5f - 0.07f), 0, sz * (W * 0.5f - 0.07f))), Vec3(0.14f, H, 0.14f), frame * 0.9f, 1.0f);
    // end frames (top/bottom)
    for (int sx = -1; sx <= 1; sx += 2) for (int y = -1; y <= 1; y += 2)
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * (L * 0.5f - 0.06f), y * (H * 0.5f - 0.06f), 0)), Vec3(0.12f, 0.12f, W), frame, 1.0f);
    // roof plate with ribs
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, H * 0.5f - 0.02f, 0)), Vec3(L - 0.1f, 0.06f, W - 0.1f), color * 0.9f, 2.0f);
    for (int i = -1; i <= 1; i++)
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, H * 0.5f + 0.01f, i * 0.7f)), Vec3(L - 0.4f, 0.04f, 0.14f), color * 0.8f, 1.0f);
    // door end (+x): two doors with locking bars; closed end (-x)
    boxM(MAT_METAL, m * Mat4::translation(Vec3(L * 0.5f - 0.03f, 0, 0)), Vec3(0.06f, H - 0.2f, W - 0.2f), color * 0.95f, 1.5f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(L * 0.5f + 0.005f, 0, 0)), Vec3(0.02f, H - 0.3f, 0.04f), frame * 0.7f, 1.0f);
    for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 2; k++) {
        float z = s * (0.22f + k * 0.45f);
        cylM(MAT_METAL, m * Mat4::translation(Vec3(L * 0.5f + 0.045f, -H * 0.5f + 0.18f, z)), 0.022f, H - 0.38f, V3(0.55f, 0.56f, 0.57f), 6, 1.0f, false);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(L * 0.5f + 0.07f, 0.0f, z)), Vec3(0.04f, 0.16f, 0.07f), V3(0.30f, 0.30f, 0.32f), 1.0f);
    }
    boxM(MAT_METAL, m * Mat4::translation(Vec3(-L * 0.5f + 0.03f, 0, 0)), Vec3(0.06f, H - 0.2f, W - 0.2f), color * 0.9f, 1.5f);
    if (collide) { tagMat = MAT_METAL; colYawChunks(c, Vec3(L, H, W), yaw, 4, 0); tagMat = -1; }
}

// ------------------------------------------------------------------ street furniture

void LevelKit::streetLamp(Vec3 base, float yaw, float h, Vec3 lampColor, bool reg) {
    Mat4 m = matTY(base, yaw);
    Vec3 pc(0.36f, 0.38f, 0.40f);
    lathe(MAT_METAL, m, {LP(0, 0, true), LP(0.24f, 0, true, 0.6f), LP(0.24f, 0.08f, true, 0.6f), LP(0.16f, 0.14f, false, 0.7f), LP(0.12f, 0.3f, false, 0.8f), LP(0.12f, 0.42f, true, 0.8f), LP(0, 0.42f, true, 0.8f)}, 12, pc, 1.0f);
    std::vector<Vec3> pts; std::vector<float> rad;
    for (int i = 0; i <= 8; i++) { float t = i / 8.0f; pts.push_back(m.transformPoint(Vec3(0, 0.4f + (h - 0.4f) * t, 0))); rad.push_back(lerpf(0.105f, 0.055f, t)); }
    loft(MAT_METAL, pts, rad, 10, pc, false, 1.5f);
    // curved arm (bezier) in local z
    Vec3 P0(0, h - 0.1f, 0), P1(0, h + 0.75f, 0.1f), P2(0, h + 0.85f, 0.9f), P3(0, h + 0.45f, 1.85f);
    std::vector<Vec3> ap; std::vector<float> ar;
    for (int i = 0; i <= 10; i++) {
        float t = i / 10.0f, u = 1 - t;
        Vec3 p = P0 * (u * u * u) + P1 * (3 * u * u * t) + P2 * (3 * u * t * t) + P3 * (t * t * t);
        ap.push_back(m.transformPoint(p)); ar.push_back(lerpf(0.06f, 0.035f, t));
    }
    loft(MAT_METAL, ap, ar, 8, pc, false, 1.5f);
    Vec3 head = Vec3(0, h + 0.38f, 1.95f);
    rbox(MAT_METAL, m * Mat4::translation(head), Vec3(0.42f, 0.14f, 0.95f), 0.06f, V3(0.30f, 0.32f, 0.34f), 2, 1.0f);
    boxM(MAT_WHITE, m * Mat4::translation(head + Vec3(0, -0.075f, 0)), Vec3(0.30f, 0.025f, 0.78f), glow(lampColor), 1.0f);
    if (reg) lamps.push_back({m.transformPoint(head + Vec3(0, -0.2f, 0)), lampColor});
    col.push_back({base - Vec3(0.13f, 0, 0.13f), base + Vec3(0.13f, h, 0.13f)});
}

void LevelKit::lampPost(Vec3 base, float h, Vec3 lampColor, bool reg) {
    Vec3 pc(0.34f, 0.36f, 0.38f);
    lathe(MAT_METAL, Mat4::translation(base), {LP(0, 0, true), LP(0.18f, 0, true, 0.6f), LP(0.18f, 0.1f, true, 0.6f), LP(0.07f, 0.16f), LP(0.055f, h - 0.1f), LP(0.07f, h - 0.04f, true), LP(0, h - 0.04f, true)}, 10, pc, 1.0f);
    rbox(MAT_METAL, Mat4::translation(base + Vec3(0, h + 0.06f, 0)), Vec3(0.46f, 0.18f, 0.46f), 0.07f, V3(0.28f, 0.3f, 0.32f), 2, 1.0f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(0, h - 0.04f, 0)), Vec3(0.34f, 0.03f, 0.34f), glow(lampColor), 1.0f);
    if (reg) lamps.push_back({base + Vec3(0, h - 0.18f, 0), lampColor});
    col.push_back({base - Vec3(0.1f, 0, 0.1f), base + Vec3(0.1f, h, 0.1f)});
}

void LevelKit::trashBin(Vec3 base) {
    lathe(MAT_METAL, Mat4::translation(base), {LP(0, 0, true), LP(0.24f, 0, true, 0.6f), LP(0.28f, 0.8f, false, 0.9f), LP(0.30f, 0.84f, true, 0.8f), LP(0.31f, 0.9f, true), LP(0.26f, 0.93f, true, 0.7f), LP(0.1f, 0.98f), LP(0, 1.0f, true)},
          12, V3(0.18f, 0.28f, 0.2f), 1.0f);
    col.push_back({base - Vec3(0.3f, 0, 0.3f), base + Vec3(0.3f, 1.0f, 0.3f)});
}

void LevelKit::dumpster(Vec3 c, float yaw, Vec3 color) {
    Mat4 m = matTY(c, yaw);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, 0.55f, 0)), Vec3(1.9f, 1.1f, 1.2f), 0.06f, color, 2, 1.4f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.14f, 0)) * Mat4::rotationZ(0.05f), Vec3(2.0f, 0.1f, 1.3f), color * 0.7f, 1.0f);
    for (int s = -1; s <= 1; s += 2) boxM(MAT_METAL, m * Mat4::translation(Vec3(s * 0.7f, 0.1f, 0)), Vec3(0.12f, 0.2f, 1.1f), V3(0.1f, 0.1f, 0.1f), 1.0f);
    tagMat = MAT_METAL; colYaw(c + Vec3(0, 0.6f, 0), Vec3(1.95f, 1.2f, 1.25f), yaw); tagMat = -1;
}

void LevelKit::sign(Vec3 base, float yaw, float h, Vec3 panel, Vec3 stripe) {
    Mat4 m = matTY(base, yaw);
    cylM(MAT_METAL, m, 0.04f, h, V3(0.42f, 0.44f, 0.45f), 8, 1.0f);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, h + 0.1f, 0.05f)), Vec3(0.9f, 0.6f, 0.04f), 0.015f, panel, 1, 1.0f);
    boxM(MAT_WHITE, m * Mat4::translation(Vec3(0, h + 0.12f, 0.078f)), Vec3(0.74f, 0.12f, 0.01f), stripe, 1.0f);
    boxM(MAT_WHITE, m * Mat4::translation(Vec3(0, h - 0.02f, 0.078f)), Vec3(0.5f, 0.07f, 0.01f), stripe * 0.9f, 1.0f);
    col.push_back({base - Vec3(0.06f, 0, 0.06f), base + Vec3(0.06f, h, 0.06f)});
}

void LevelKit::hydrant(Vec3 base) {
    Vec3 c(0.7f, 0.14f, 0.1f);
    lathe(MAT_METAL, Mat4::translation(base), {LP(0, 0, true), LP(0.14f, 0, true, 0.6f), LP(0.14f, 0.05f, true), LP(0.1f, 0.1f), LP(0.1f, 0.5f), LP(0.13f, 0.54f, true, 1.1f), LP(0.13f, 0.58f, true, 1.1f), LP(0.1f, 0.62f), LP(0.075f, 0.74f), LP(0.04f, 0.78f), LP(0, 0.8f, true)}, 10, c, 1.0f);
    for (int s = -1; s <= 1; s += 2) cylM(MAT_METAL, Mat4::translation(base + Vec3(s * 0.1f, 0.4f, 0)) * Mat4::rotationZ(-s * PI * 0.5f), 0.045f, 0.1f, c * 0.8f, 8, 1.0f);
    col.push_back({base - Vec3(0.17f, 0, 0.17f), base + Vec3(0.17f, 0.8f, 0.17f)});
}

// ------------------------------------------------------------------ nature

namespace {
struct NatureMeshScope {
    LevelKit& kit;MeshBuilder* previous;
    bool replaced;
    explicit NatureMeshScope(LevelKit& value,bool enabled=true):kit(value),previous(value.meshOverride),
        replaced(enabled&&value.desertPalette&&vegetationUseInstances()) {
        if(replaced)kit.meshOverride=&kit.naturePhysics;
    }
    ~NatureMeshScope(){kit.meshOverride=previous;}
};
}

void LevelKit::bush(Vec3 c, float s, Vec3 color) {
    NatureMeshScope visual(*this);
    unsigned seed = (unsigned)(rnd() * 1e6f);
    if(visual.replaced)vegetationAdd(VEG_SHRUB,c,s,seed);
    int n = 3 + (int)(rnd() * 2.0f);
    for (int i = 0; i < n; i++) {
        float a = i * 2.4f + rnd();
        float d = i == 0 ? 0.0f : s * 0.38f;
        Vec3 off(std::cos(a) * d, 0, std::sin(a) * d);
        float rs = s * (i == 0 ? 0.62f : rr(0.36f, 0.5f));
        ellipsoid(desertPalette?MAT_WHITE:MAT_GROUND, Mat4::translation(c + off + Vec3(0, rs * 0.6f, 0)), Vec3(rs, rs * 0.78f, rs), color * rr(0.85f, 1.15f), 12, 8, 0.22f, seed + i, 1.5f);
    }
    col.push_back({c - Vec3(s * 0.3f, 0, s * 0.3f), c + Vec3(s * 0.3f, s * 0.7f, s * 0.3f)});
}

void LevelKit::rock(Vec3 c, Vec3 r, Vec3 color, bool collide) {
    NatureMeshScope visual(*this,vegetationUseRocks());
    unsigned seed = (unsigned)(rnd() * 1e6f);
    float yaw=rnd()*6.0f;
    if(visual.replaced)vegetationAddRock(c+Vec3(0,r.y*.55f,0),r*2,yaw,color,seed);
    ellipsoid(desertPalette?MAT_ROCK:MAT_CONCRETE, Mat4::translation(c + Vec3(0, r.y * 0.55f, 0)) * Mat4::rotationY(yaw), r, color, 14, 10, 0.26f, seed, 2.0f);
    if (collide) col.push_back({c - Vec3(r.x * 0.72f, 0, r.z * 0.72f), c + Vec3(r.x * 0.72f, r.y * 1.05f, r.z * 0.72f)});
}

void LevelKit::palm(Vec3 base, float h, float lean, float yaw) {
    NatureMeshScope visual(*this);
    if(visual.replaced)vegetationAddPalm(base,h,lean,yaw,hashU(rngState));
    Vec3 dir(std::cos(yaw), 0, std::sin(yaw));
    std::vector<Vec3> pts; std::vector<float> rad;
    int n = 10;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n;
        pts.push_back(base + dir * (lean * h * t * t) + Vec3(0, h * t, 0));
        rad.push_back(lerpf(0.24f, 0.12f, t) + ((i & 1) ? 0.012f : 0.0f));
    }
    loft(desertPalette?MAT_PALM_BARK:MAT_WOOD, pts, rad, 8, V3(0.78f, 0.62f, 0.44f), false, 1.2f);
    Vec3 top = pts.back();
    // crown frond leaves
    int fronds = 10;
    for (int f = 0; f < fronds; f++) {
        float a = f * 2.0f * PI / fronds + rnd() * 0.3f;
        Vec3 fd(std::cos(a), 0, std::sin(a));
        Vec3 across(-fd.z, 0, fd.x);
        float L = rr(1.9f, 2.5f);
        float rise = rr(0.55f, 0.9f);
        int seg = 6;
        Vec3 gcol = V3(0.18f, 0.34f, 0.12f) * rr(0.8f, 1.3f);
        Vec3 prev = top, prevL = top, prevR = top;
        for (int i = 1; i <= seg; i++) {
            float t = (float)i / seg;
            Vec3 p = top + fd * (L * t) + Vec3(0, rise * std::sin(t * 2.4f) - L * 0.38f * t * t, 0);
            float w = 0.42f * std::sin(std::min(t * 3.14159f, 3.1f)) * (1.0f - 0.35f * t) + 0.02f;
            Vec3 l = p - across * w, r = p + across * w;
            Vec3 tan = normalize(p - prev);
            Vec3 nrm = normalize(cross(across, tan));
            if (nrm.y < 0) nrm = -nrm;
            Vec3 cc = gcol * (0.8f + 0.25f * t);
            for (int side = 0; side < 2; side++) {
                Vec3 nn = side ? -nrm : nrm;
                Vertex a0 = Vertex{prevL, nn, Vec2(0, (float)(i - 1) / seg), cc}, a1 = Vertex{prevR, nn, Vec2(1, (float)(i - 1) / seg), cc};
                Vertex b0 = Vertex{r, nn, Vec2(1, t), cc}, b1 = Vertex{l, nn, Vec2(0, t), cc};
                // emit with the given normal
                MeshBuilder& B = mesh(MAT_WHITE);
                for (int tri = 0; tri < 2; tri++) {
                    Vertex q[3] = {tri ? a0 : a0, tri ? b0 : a1, tri ? b1 : b0};
                    if (tri) { q[0] = a0; q[1] = b0; q[2] = b1; } else { q[0] = a0; q[1] = a1; q[2] = b0; }
                    Vec3 g = cross(q[1].pos - q[0].pos, q[2].pos - q[0].pos);
                    if (length2(g) < 1e-12f) continue;
                    uint32_t base0 = (uint32_t)B.vertices.size();
                    B.vertices.push_back(q[0]); B.vertices.push_back(q[1]); B.vertices.push_back(q[2]);
                    if (dot(g, nn) >= 0) { B.indices.push_back(base0); B.indices.push_back(base0 + 1); B.indices.push_back(base0 + 2); }
                    else { B.indices.push_back(base0); B.indices.push_back(base0 + 2); B.indices.push_back(base0 + 1); }
                }
            }
            prev = p; prevL = l; prevR = r;
        }
    }
    ellipsoid(MAT_WOOD, Mat4::translation(top + Vec3(0, 0.05f, 0)), Vec3(0.2f, 0.16f, 0.2f), V3(0.55f, 0.4f, 0.25f), 8, 6, 0.1f, 5, 1.0f);
    col.push_back({base - Vec3(0.22f, 0, 0.22f), base + Vec3(0.22f, h * 0.6f, 0.22f)});
}

void LevelKit::cactus(Vec3 base, float h) {
    NatureMeshScope visual(*this,vegetationUseCacti());
    if(visual.replaced)vegetationAddCactus(base,h);
    Vec3 g(0.2f, 0.36f, 0.17f);
    float r = 0.2f;
    lathe(MAT_GROUND, Mat4::translation(base), {LP(0, 0, true), LP(r * 0.95f, 0, true, 0.7f), LP(r, 0.1f), LP(r * 1.04f, h * 0.5f), LP(r, h * 0.85f), LP(r * 0.75f, h * 0.96f), LP(r * 0.3f, h * 1.01f), LP(0, h * 1.02f, true)}, 12, g, 1.2f);
    for (int a = 0; a < 2; a++) {
        float sg = a ? -1.0f : 1.0f;
        float y0 = h * (0.38f + 0.14f * a);
        std::vector<Vec3> pts; std::vector<float> rad;
        Vec3 o = base + Vec3(sg * r * 0.8f, y0, 0);
        pts = {o, o + Vec3(sg * 0.22f, 0.02f, 0), o + Vec3(sg * 0.4f, 0.14f, 0), o + Vec3(sg * 0.46f, 0.4f, 0), o + Vec3(sg * 0.46f, 0.7f + 0.2f * a, 0)};
        rad = {r * 0.5f, r * 0.5f, r * 0.48f, r * 0.46f, r * 0.4f};
        loft(MAT_GROUND, pts, rad, 8, g * 1.05f, false, 1.0f);
    }
    col.push_back({base - Vec3(0.26f, 0, 0.26f), base + Vec3(0.26f, h * 0.9f, 0.26f)});
}

void LevelKit::dryShrub(Vec3 c, float s) {
    NatureMeshScope visual(*this);
    unsigned seed = (unsigned)(rnd() * 1e6f);
    if(visual.replaced)vegetationAdd(VEG_DRY_SHRUB,c,s,seed);
    for (int i = 0; i < 3; i++) {
        float a = i * 2.1f + rnd();
        ellipsoid(MAT_GROUND, Mat4::translation(c + Vec3(std::cos(a) * s * 0.25f, s * 0.22f, std::sin(a) * s * 0.25f)),
                  Vec3(s * 0.38f, s * 0.26f, s * 0.38f), V3(0.55f, 0.46f, 0.24f) * rr(0.8f, 1.15f), 9, 6, 0.35f, seed + i, 1.5f);
    }
}

void LevelKit::puddle(Vec3 c, float rx, float rz, float yaw) {
    MeshBuilder& B = meshOverride?*meshOverride:mb[MAT_ASPHALT];
    int n = 16;
    Vec3 dark(0.34f, 0.37f, 0.42f);
    float cy = std::cos(yaw), sy = std::sin(yaw);
    unsigned seed = (unsigned)(rnd() * 1e6f);
    for (int i = 0; i < n; i++) {
        float a0 = (float)i / n * 2 * PI, a1 = (float)(i + 1) / n * 2 * PI;
        float f0 = 0.75f + 0.45f * lvNoise3(std::cos(a0) * 2, std::sin(a0) * 2, 1, seed);
        float f1 = 0.75f + 0.45f * lvNoise3(std::cos(a1) * 2, std::sin(a1) * 2, 1, seed);
        auto P = [&](float a, float f) {
            float x = std::cos(a) * rx * f, z = std::sin(a) * rz * f;
            return Vec3(c.x + x * cy - z * sy, c.y + 0.016f, c.z + x * sy + z * cy);
        };
        Vec3 up(0, 1, 0);
        Vertex v0 = Vertex{Vec3(c.x, c.y + 0.016f, c.z), up, Vec2(0.5f, 0.5f), dark};
        Vertex v1 = Vertex{P(a0, f0), up, Vec2(0.5f + std::cos(a0) * 0.5f, 0.5f + std::sin(a0) * 0.5f), dark};
        Vertex v2 = Vertex{P(a1, f1), up, Vec2(0.5f + std::cos(a1) * 0.5f, 0.5f + std::sin(a1) * 0.5f), dark};
        uint32_t b0 = (uint32_t)B.vertices.size();
        B.vertices.push_back(v0); B.vertices.push_back(v2); B.vertices.push_back(v1);
        B.indices.push_back(b0); B.indices.push_back(b0 + 1); B.indices.push_back(b0 + 2);
    }
}

void LevelKit::manhole(Vec3 c, float r) {
    cylM(MAT_METAL, Mat4::translation(Vec3(c.x, 0.012f, c.z)), r, 0.012f, V3(0.22f, 0.21f, 0.2f), 14, 1.0f, true);
    cylM(MAT_METAL, Mat4::translation(Vec3(c.x, 0.022f, c.z)), r * 0.78f, 0.008f, V3(0.16f, 0.155f, 0.15f), 14, 0.5f, true);
}

// ------------------------------------------------------------------ vehicles

struct CarSpec {
    float L, W, bodyH, clear, cabL, cabH, cabZ, wheelR, wheelZf, wheelZr, hoodH;
};

static void carWheel(LevelKit& k, Mat4 base, Vec3 p, float r, float w, bool flat, bool left) {
    float rr = flat ? r * 0.88f : r;
    std::vector<LP> pr = {LP(0, -w, true, 0.5f), LP(rr * 0.62f, -w, true, 0.5f), LP(rr * 0.82f, -w * 0.96f, true, 0.7f), LP(rr * 0.96f, -w * 0.9f), LP(rr, -w * 0.6f),
                          LP(rr, w * 0.6f), LP(rr * 0.96f, w * 0.9f), LP(rr * 0.82f, w * 0.96f, true, 0.7f), LP(rr * 0.62f, w, true, 0.5f), LP(0, w, true, 0.5f)};
    Mat4 m = base * Mat4::translation(p) * Mat4::rotationZ(PI * 0.5f);
    k.lathe(MAT_METAL, m, pr, 14, V3(0.07f, 0.07f, 0.075f), 1.2f);
    // hub
    float hx = left ? -1.0f : 1.0f;
    k.cylM(MAT_METAL, base * Mat4::translation(p + Vec3(hx * w * 1.0f, 0, 0)) * Mat4::rotationZ(PI * 0.5f * (left ? 1.0f : -1.0f)), r * 0.5f, 0.02f, V3(0.55f, 0.56f, 0.58f), 10, 1.0f, true);
}

void LevelKit::car(Vec3 b, float yaw, Vec3 color, bool wreck, int kind) {
    if(g_carAuditHook)g_carAuditHook(b,yaw,kind);
    CarSpec s;
    switch (kind) {
        case 1: s = {4.9f, 1.95f, 0.78f, 0.34f, 1.7f, 0.62f, -0.55f, 0.38f, 1.5f, -1.4f, 0.0f}; break;     // pickup
        case 2: s = {4.8f, 2.0f, 1.55f, 0.30f, 3.6f, 0.0f, -0.3f, 0.36f, 1.5f, -1.5f, 0.0f}; break;        // van
        case 3: s = {3.9f, 1.82f, 0.72f, 0.40f, 1.6f, 0.58f, -0.2f, 0.42f, 1.2f, -1.2f, 0.0f}; break;      // jeep
        case 4: s = {7.6f, 2.5f, 1.0f, 0.62f, 1.9f, 1.05f, 2.3f, 0.52f, 2.4f, -2.3f, 0.0f}; break;         // truck (cab at +z)
        case 5: s = {6.2f, 2.7f, 1.35f, 0.62f, 2.8f, 0.62f, -0.5f, 0.55f, 2.0f, -2.0f, 0.0f}; break;       // apc
        default: s = {4.4f, 1.82f, 0.66f, 0.30f, 2.0f, 0.55f, -0.25f, 0.33f, 1.35f, -1.3f, 0.0f}; break;   // sedan
    }
    Mat4 m = matTY(b, yaw);
    Vec3 body = color;
    Vec3 glass(0.07f, 0.10f, 0.13f), dark(0.08f, 0.08f, 0.085f), rust(0.5f, 0.3f, 0.18f);
    if (wreck) { body = body * 0.72f; glass = V3(0.1f, 0.12f, 0.14f); }
    const float bodyH = kind == 2 ? 1.05f : s.bodyH;
    float yb = s.clear + bodyH * 0.5f;
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, yb, 0)), Vec3(s.W, bodyH, s.L), 0.16f, body, 2, 1.4f);
    // underbody / sills
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, s.clear * 0.6f, 0)), Vec3(s.W * 0.85f, s.clear * 0.8f, s.L * 0.9f), dark, 1.0f);
    float yTop = s.clear + bodyH;
    // Real apertures keep the rendered cab and triangle-based shots in agreement.
    auto cabin = [&](float cz, float len, float width, float roof) {
        const float h = roof - yTop;
        rbox(MAT_METAL, m * Mat4::translation({0,roof-.05f,cz}), {width,.10f,len}, .045f, body, 2, 1.4f);
        for(int side:{-1,1}) {
            const float x=side*(width*.5f-.06f);
            boxM(MAT_METAL,m*Mat4::translation({x,yTop+.035f,cz}),{.12f,.07f,len},body,1.f);
            for(int end:{-1,1})
                boxM(MAT_METAL,m*Mat4::translation({x,yTop+h*.5f,cz+end*(len*.5f-.06f)}),{.12f,h,.12f},body,1.f);
            if(kind==0)boxM(MAT_METAL,m*Mat4::translation({x,yTop+h*.5f,cz}),{.10f,h,.09f},dark,1.f);
            boxM(MAT_METAL,m*Mat4::translation({side*width*.23f,yTop+.045f,cz-.18f}),{width*.32f,.09f,len*.28f},dark,1.f);
        }
        boxM(MAT_METAL,m*Mat4::translation({0,yTop+.045f,cz+len*.5f-.14f}),{width-.12f,.09f,.25f},dark,1.f);
    };
    if (kind == 2) {   // van: closed cargo, open-window cab
        rbox(MAT_METAL,m*Mat4::translation({0,(yTop+2.376f)*.5f,-.975f}),{s.W*.97f,2.376f-yTop,2.85f},.12f,body,2,1.4f);
        cabin(1.425f,1.95f,s.W*.97f,2.376f);
    } else if (kind == 4) {   // truck: cab + cargo with canvas
        cabin(s.cabZ,s.cabL,s.W*.92f,yTop+s.cabH-.1f);
        // cargo bed with canvas vault
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, yTop - 0.05f, -1.2f)), Vec3(s.W * 0.96f, 0.14f, 4.6f), body * 0.8f, 1.2f);
        vault(MAT_SAND, m * Mat4::translation(Vec3(0, yTop + 0.02f, -1.2f)), s.W * 0.46f, 1.35f, 4.5f, V3(0.78f, 0.7f, 0.5f) * (wreck ? 0.75f : 1.0f), 10, 1.5f);
    } else if (kind == 5) {   // APC: sloped hull + turret
        rbox(MAT_METAL, m * Mat4::translation(Vec3(0, yTop + 0.28f, -0.4f)), Vec3(s.W * 0.88f, 0.62f, s.L * 0.62f), 0.22f, body * 1.05f, 2, 1.4f);
        lathe(MAT_METAL, m * Mat4::translation(Vec3(0, yTop + 0.55f, -0.7f)), {LP(0, 0, true), LP(0.62f, 0, true), LP(0.66f, 0.18f), LP(0.55f, 0.36f), LP(0.2f, 0.42f), LP(0, 0.42f, true)}, 16, body * 0.9f, 1.4f);
        tube(MAT_METAL, m.transformPoint(Vec3(0, yTop + 0.8f, -0.4f)), m.transformPoint(Vec3(0, yTop + 0.84f, 1.4f)), 0.07f, dark, false, 8);
        for (int sd = -1; sd <= 1; sd += 2) boxM(MAT_METAL, m * Mat4::translation(Vec3(sd * 0.7f, yTop + 0.38f, 1.9f)), Vec3(0.5f, 0.07f, 0.04f), glass, 1.0f);
    } else {
        cabin(s.cabZ,s.cabL,s.W*(kind==3?.9f:.86f),kind==3?1.71f:yTop+s.cabH-.1f);
        if (kind == 1) {   // pickup bed
            const float rear=-s.L*.5f,front=s.cabZ-s.cabL*.5f,bz=(rear+front)*.5f,bedLen=front-rear;
            boxM(MAT_METAL,m*Mat4::translation({0,yTop-.03f,bz}),{s.W*.92f,.06f,bedLen},body*.7f,1.f);
            for(int sd:{-1,1})rbox(MAT_METAL,m*Mat4::translation({sd*s.W*.45f,yTop+.2f,bz}),{.08f,.45f,bedLen},.03f,body,1,1.f);
            rbox(MAT_METAL,m*Mat4::translation({0,yTop+.2f,rear}),{s.W*.92f,.45f,.08f},.03f,body,1,1.f);
        }
        if (kind == 3) {   // jeep roll bar + spare
            tube(MAT_METAL, m.transformPoint(Vec3(-0.7f, yTop + 0.55f, -0.85f)), m.transformPoint(Vec3(0.7f, yTop + 0.55f, -0.85f)), 0.04f, dark, false, 6);
            tire(m.transformPoint(Vec3(0, yTop - 0.2f, -s.L * 0.5f - 0.2f)), 0.33f, true, yaw);
        }
    }
    // bumpers, grille, lights
    float fz = s.L * 0.5f;
    // Small modeled fittings give the shared vehicle silhouettes readable scale.
    // They are decorative and stay inside the existing collision envelope.
    for(int side=-1;side<=1;side+=2) {
        float x=side*(s.W*.5f+.025f);
        float cab=s.cabZ;
        boxM(MAT_METAL,m*Mat4::translation({x,yTop+.12f,cab+.12f}),{.055f,.055f,.24f},dark,1.f);
        if(kind!=5) {
            boxM(MAT_METAL,m*Mat4::translation({x,yTop+.16f,cab-s.cabL*.22f}),{.045f,.045f,.25f},body*.65f,1.f);
            for(int seam=0;seam<2;seam++)boxM(MAT_METAL,m*Mat4::translation({side*(s.W*.5f+.006f),s.clear+bodyH*.6f,cab+(seam?-.42f:.42f)}),{.012f,bodyH*.6f,.018f},body*.55f,1.f);
        }
    }
    for(int bar=-2;bar<=2;bar++)boxM(MAT_METAL,m*Mat4::translation({bar*s.W*.065f,s.clear+s.bodyH*.45f,fz+.027f}),{.022f,.13f,.018f},body*.75f,1.f);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, s.clear + 0.14f, fz - 0.02f)), Vec3(s.W * 0.98f, 0.22f, 0.2f), 0.07f, dark, 1, 1.0f);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, s.clear + 0.14f, -fz + 0.02f)), Vec3(s.W * 0.98f, 0.22f, 0.2f), 0.07f, dark, 1, 1.0f);
    Vec3 hl = wreck ? V3(0.45f, 0.45f, 0.4f) : V3(2.2f, 2.0f, 1.5f);
    Vec3 tl = wreck ? V3(0.3f, 0.06f, 0.05f) : V3(1.8f, 0.2f, 0.15f);
    for (int sd = -1; sd <= 1; sd += 2) {
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(sd * s.W * 0.36f, s.clear + s.bodyH * 0.65f, fz + 0.005f)), Vec3(0.26f, 0.13f, 0.03f), hl, 1.0f);
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(sd * s.W * 0.38f, s.clear + s.bodyH * 0.65f, -fz - 0.005f)), Vec3(0.22f, 0.11f, 0.03f), tl, 1.0f);
    }
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, s.clear + s.bodyH * 0.45f, fz + 0.006f)), Vec3(s.W * 0.4f, 0.14f, 0.03f), dark, 1.0f);
    // wheels
    float wy = s.wheelR, wx = s.W * 0.5f - 0.1f;
    int nAxle = (kind == 4 || kind == 5) ? 2 : 1;
    for (int ax = 0; ax < 2; ax++) for (int sd = -1; sd <= 1; sd += 2) {
        float z = ax ? s.wheelZr : s.wheelZf;
        bool flat = wreck && ((ax + (sd > 0 ? 1 : 0)) % 3 == 0);
        carWheel(*this, m, Vec3(sd * wx, flat ? wy * 0.9f : wy, z), s.wheelR, kind >= 4 ? 0.2f : 0.14f, flat, sd < 0);
        if (nAxle == 2) carWheel(*this, m, Vec3(sd * wx, wy, z + (ax ? 1.05f : -1.05f)), s.wheelR, 0.2f, false, sd < 0);
    }
    if (wreck) {   // rust / scorch patches
        boxM(MAT_METAL, m * Mat4::translation(Vec3(rr(-0.4f, 0.4f), yTop + 0.012f, s.L * 0.28f)), Vec3(0.8f, 0.012f, 0.9f), rust, 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(s.W * 0.4f, s.clear + s.bodyH * 0.5f, rr(-0.8f, 0.8f))), Vec3(0.012f, 0.3f, 0.9f), rust * 0.8f, 1.0f);
    }
    // Conservative walker volumes preserve hood/roof traversal; bullets use the visible mesh.
    static const float carTop[6] = {1.41f, 1.64f, 2.376f, 1.71f, 2.99f, 2.94f};
    const float roofH = (kind >= 0 && kind < 6) ? carTop[kind] : yTop + s.cabH;
    const float deckH = yTop;                                       // hood / trunk / bed floor
    tagMat = MAT_METAL;
    if (kind == 2) {                                                // van: one tall box body, no separate cab
        colYawChunks(b + Vec3(0, roofH * 0.5f, 0), Vec3(s.W, roofH, s.L), yaw, 4);
    } else if (kind == 5) {                                         // APC: hull + upper hull + turret
        const float upperH = 2.56f;
        colYawChunks(b + Vec3(0, deckH * 0.5f, 0), Vec3(s.W, deckH, s.L), yaw, 4);
        colYawChunks(m.transformPoint(Vec3(0, (deckH + upperH) * 0.5f, -0.4f)), Vec3(s.W * 0.88f, upperH - deckH, s.L * 0.62f), yaw, 3);
        colYaw(m.transformPoint(Vec3(0, (upperH + roofH) * 0.5f, -0.7f)), Vec3(1.32f, roofH - upperH, 1.32f), yaw);
    } else {
        colYawChunks(b + Vec3(0, deckH * 0.5f, 0), Vec3(s.W, deckH, s.L), yaw, 4);
        float cabW = s.W * (kind == 3 ? 0.9f : 0.86f);
        float cabTop = (kind == 4) ? yTop + s.cabH - 0.1f : roofH;  // truck: cab roof, canvas is higher
        if (cabTop > deckH + 0.05f)
            colYaw(m.transformPoint(Vec3(0, (deckH + cabTop) * 0.5f, s.cabZ)), Vec3(cabW, cabTop - deckH, s.cabL), yaw);
        if (kind == 4)                                              // truck cargo canvas
            colYawChunks(m.transformPoint(Vec3(0, (deckH + roofH) * 0.5f, -1.35f)), Vec3(s.W * 0.92f, roofH - deckH, 4.5f), yaw, 3);
    }
    tagMat = -1;
}

// ------------------------------------------------------------------ structures

void LevelKit::arch(Vec3 c, float yaw, float width, float height, float depth, float thick, Vec3 color) {
    Mat4 m = matTY(c, yaw);
    float yS = height - width * 0.5f;
    for (int s = -1; s <= 1; s += 2)
        rbox(MAT_CONCRETE, m * Mat4::translation(Vec3(s * (width * 0.5f + thick * 0.5f), yS * 0.5f, 0)), Vec3(thick, yS, depth), 0.08f, color, 2, 1.6f);
    int N = 9;
    float rm = width * 0.5f + thick * 0.5f;
    for (int k = 0; k < N; k++) {
        float a = PI * (k + 0.5f) / N;
        float seg = PI * rm / N * 1.04f;
        boxM(MAT_CONCRETE, m * Mat4::translation(Vec3(std::cos(a) * rm, yS + std::sin(a) * rm, 0)) * Mat4::rotationZ(a), Vec3(thick, seg, depth), color * (0.94f + 0.06f * (k & 1)), 1.4f);
    }
    // wall above
    float top = yS + width * 0.5f + thick;
    float wallH = 0.55f;
    boxM(MAT_CONCRETE, m * Mat4::translation(Vec3(0, top + wallH * 0.5f - 0.02f, 0)), Vec3(width + thick * 2.0f, wallH, depth), color * 0.97f, 1.8f);
    for (int s = -1; s <= 1; s += 2) {
        boxM(MAT_CONCRETE, m * Mat4::translation(Vec3(s * (width * 0.5f + thick * 0.5f), (yS + top) * 0.5f, 0)), Vec3(thick, top - yS, depth), color, 1.6f);
    }
    // colliders: two piers + header
    float ca = std::fabs(std::cos(yaw)), sa = std::fabs(std::sin(yaw));
    (void)ca; (void)sa;
    for (int s = -1; s <= 1; s += 2) colYaw(c + Vec3(0, 0, 0) + Vec3(std::cos(yaw) * s * (width * 0.5f + thick * 0.5f), (top) * 0.5f, -std::sin(yaw) * s * (width * 0.5f + thick * 0.5f)),
                                            Vec3(thick, top, depth), yaw);
    colYaw(c + Vec3(0, height + (wallH + thick) * 0.5f + 0.05f, 0), Vec3(width + thick * 2.0f, wallH + thick, depth), yaw);
}

void LevelKit::tower(Vec3 base, float r, float h, Vec3 color, bool crenel) {
    std::vector<LP> pr = {LP(0, 0, true), LP(r * 1.08f, 0, true, 0.7f), LP(r * 1.08f, 0.5f, true, 0.85f), LP(r * 1.0f, 0.6f, false, 1.0f), LP(r * 0.92f, h * 0.96f),
                          LP(r * 1.06f, h * 0.97f, true, 0.85f), LP(r * 1.06f, h, true, 0.85f), LP(r * 0.96f, h, true, 0.7f), LP(0, h, true, 0.7f)};
    lathe(MAT_CONCRETE, Mat4::translation(base), pr, 20, color, 2.0f);
    if (crenel) {
        int n = 10;
        for (int i = 0; i < n; i++) {
            float a = (i + 0.5f) / n * 2 * PI;
            boxM(MAT_CONCRETE, Mat4::translation(base + Vec3(std::cos(a) * r * 0.98f, h + 0.3f, std::sin(a) * r * 0.98f)) * Mat4::rotationY(-a), Vec3(0.26f, 0.6f, r * 0.42f), color * 0.95f, 1.0f);
        }
    }
    for (int i = 0; i < 3; i++) {
        float a = 0.4f + i * 2.1f;
        boxM(MAT_METAL, Mat4::translation(base + Vec3(std::cos(a) * r * 0.97f, h * (0.55f + 0.1f * (i % 2)), std::sin(a) * r * 0.97f)) * Mat4::rotationY(-a), Vec3(0.12f, 0.7f, 0.35f), V3(0.04f, 0.04f, 0.05f), 1.0f);
    }
    col.push_back({base - Vec3(r * 1.0f, 0, r * 1.0f), base + Vec3(r * 1.0f, h + (crenel ? 0.6f : 0.0f), r * 1.0f)});
}

void LevelKit::tent(Vec3 c, float yaw, float w, float l, float h, Vec3 color) {
    std::vector<Vec2> pr = {Vec2(-w * 0.5f, 0), Vec2(w * 0.5f, 0), Vec2(w * 0.5f, h * 0.38f), Vec2(w * 0.12f, h * 0.9f), Vec2(0, h), Vec2(-w * 0.12f, h * 0.9f), Vec2(-w * 0.5f, h * 0.38f)};
    Mat4 m = matTY(c, yaw);
    prism(MAT_SAND, m, pr, l, color, 1.6f, 0.2f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, h * 0.4f, l * 0.5f + 0.01f)), Vec3(w * 0.38f, h * 0.7f, 0.04f), color * 0.2f, 1.0f);
    for (int s = -1; s <= 1; s += 2) {
        tube(MAT_WOOD, m.transformPoint(Vec3(s * (w * 0.5f + 0.35f), 0, l * 0.5f)), m.transformPoint(Vec3(s * w * 0.4f, h * 0.4f, l * 0.5f)), 0.015f, V3(0.4f, 0.3f, 0.2f), false, 4);
    }
    colYaw(c + Vec3(0, h * 0.5f, 0), Vec3(w, h * 0.85f, l), yaw);
}

void LevelKit::netCanopy(Vec3 c, float w, float l, float h, Vec3 color) {
    int nx = 9, nz = 9;
    MeshBuilder& B = mb[desertPalette?MAT_CANVAS:MAT_GROUND];
    std::vector<Vec3> P((nx + 1) * (nz + 1));
    for (int i = 0; i <= nz; i++) for (int j = 0; j <= nx; j++) {
        float u = (float)j / nx, v = (float)i / nz;
        float sag = 0.45f * std::sin(u * PI) * std::sin(v * PI);
        float wob = 0.12f * lvNoise3(u * 5, v * 5, 2, 77);
        P[i * (nx + 1) + j] = Vec3(c.x + (u - 0.5f) * w, h - sag + wob, c.z + (v - 0.5f) * l);
    }
    for (int i = 0; i < nz; i++) for (int j = 0; j < nx; j++) {
        Vec3 a = P[i * (nx + 1) + j], b = P[i * (nx + 1) + j + 1], cc = P[(i + 1) * (nx + 1) + j + 1], d = P[(i + 1) * (nx + 1) + j];
        Vec3 n = normalize(cross(cc - a, b - a));
        if (n.y < 0) n = -n;
        Vec3 cl = color * (0.8f + 0.35f * lvNoise3(j * 0.8f, i * 0.8f, 3, 5));
        for (int side = 0; side < 2; side++) {
            Vec3 nn = side ? -n : n;
            Vertex va{a, nn, Vec2(0, 0), cl}, vb{b, nn, Vec2(1, 0), cl}, vc{cc, nn, Vec2(1, 1), cl}, vd{d, nn, Vec2(0, 1), cl};
            uint32_t b0 = (uint32_t)B.vertices.size();
            B.vertices.push_back(va); B.vertices.push_back(vb); B.vertices.push_back(vc); B.vertices.push_back(vd);
            if (!side) { B.indices.insert(B.indices.end(), {b0, b0 + 2, b0 + 1, b0, b0 + 3, b0 + 2}); }
            else { B.indices.insert(B.indices.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3}); }
            // note: orientation chosen so that normal nn (up for side 0) faces the viewer
        }
    }
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        cyl(MAT_WOOD, Vec3(c.x + sx * w * 0.5f, 0, c.z + sz * l * 0.5f), 0.07f, h + 0.1f, V3(0.55f, 0.42f, 0.28f), true, 8, 1.0f);
}

void LevelKit::poster(Vec3 c, int axis, float w, float h, Vec3 color, float emis) {
    Vec3 sz = axis <= 1 ? Vec3(0.02f, h, w) : Vec3(w, h, 0.02f);
    boxM(MAT_WHITE, Mat4::translation(c), sz, color * emis, 1.0f);
}

void LevelKit::windowGrid(Vec3 o, int facing, int cols, int rows, float cw, float ch, unsigned seed, float litChance, Vec3 lit) {
    Vec3 dark(0.05f, 0.06f, 0.08f);
    MeshBuilder& B = mb[MAT_WHITE];
    for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) {
        bool on = hashf(seed * 977u + r * 131u + c * 17u) < litChance;
        Vec3 colr = on ? lit * (0.7f + 0.6f * hashf(seed + r * 7u + c * 3u)) : dark;
        float u = c * cw, y = r * ch, hw = cw * 0.275f, hh = ch * 0.275f;
        Vec3 p, du, n;
        if (facing == 0) { p = o + Vec3(0, y, u); du = Vec3(0, 0, -hw); n = Vec3(1, 0, 0); }
        else if (facing == 1) { p = o + Vec3(0, y, u); du = Vec3(0, 0, hw); n = Vec3(-1, 0, 0); }
        else { p = o + Vec3(u, y, 0); du = Vec3(hw, 0, 0); n = Vec3(0, 0, 1); }
        Vec3 dv(0, hh, 0);
        B.addQuad(p - du - dv, p + du - dv, p + du + dv, p - du + dv, n, Vec2(0, 0), Vec2(1, 0), Vec2(1, 1), Vec2(0, 1), colr);
        // Shallow architectural sills give the distant facades actual depth.
        // They are decorative; gameplay collision and window openings stay unchanged.
        Vec3 sill=p-dv+Vec3(0,-.055f,0)+n*.045f;
        Vec3 size=std::fabs(n.x)>.5f?Vec3(.18f,.10f,hw*2+.16f):Vec3(hw*2+.16f,.10f,.18f);
        box(MAT_CONCRETE,sill,size,Vec3(.48f,.50f,.49f),false,1.0f);

    }
}

void LevelKit::forklift(Vec3 b, float yaw, Vec3 color) {
    Mat4 m = matTY(b, yaw);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, 0.62f, -0.2f)), Vec3(1.1f, 0.7f, 1.7f), 0.12f, color, 2, 1.4f);
    rbox(MAT_METAL, m * Mat4::translation(Vec3(0, 0.42f, -1.05f)), Vec3(1.0f, 0.55f, 0.5f), 0.1f, color * 0.55f, 2, 1.4f);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = 0; sz < 2; sz++) {
        tube(MAT_METAL, m.transformPoint(Vec3(sx * 0.48f, 1.0f, sz ? -0.6f : 0.4f)), m.transformPoint(Vec3(sx * 0.48f, 2.0f, sz ? -0.6f : 0.4f)), 0.03f, V3(0.12f, 0.12f, 0.12f), false, 6);
    }
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 2.0f, -0.1f)), Vec3(1.1f, 0.05f, 1.2f), V3(0.12f, 0.12f, 0.12f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.0f, 0.76f)), Vec3(0.9f, 1.6f, 0.08f), V3(0.2f, 0.2f, 0.22f), 1.0f);
    for (int sx = -1; sx <= 1; sx += 2) {
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * 0.3f, 0.06f, 1.65f)), Vec3(0.1f, 0.06f, 1.0f), V3(0.2f, 0.2f, 0.2f), 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * 0.3f, 0.7f, 0.9f)), Vec3(0.1f, 1.4f, 0.08f), V3(0.22f, 0.22f, 0.22f), 1.0f);
        carWheel(*this, m, Vec3(sx * 0.55f, 0.3f, 0.4f), 0.3f, 0.14f, false, sx < 0);
        carWheel(*this, m, Vec3(sx * 0.5f, 0.25f, -1.0f), 0.25f, 0.12f, false, sx < 0);
    }
    tagMat=MAT_METAL; colYawChunks(b + Vec3(std::sin(yaw) * 0.42f, 1.01f, std::cos(yaw) * 0.42f), Vec3(1.38f, 2.03f, 3.45f), yaw, 3); tagMat=-1;
}

void LevelKit::shelf(Vec3 b, float yaw, float w, float h, float d) {
    Mat4 m = matTY(b, yaw);
    Vec3 post(0.2f, 0.32f, 0.55f), beam(0.8f, 0.4f, 0.12f);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * (w * 0.5f - 0.04f), h * 0.5f, sz * (d * 0.5f - 0.04f))), Vec3(0.08f, h, 0.08f), post, 1.0f);
    int levels = std::max(2, (int)(h / 1.1f));
    for (int i = 0; i < levels; i++) {
        float y = 0.25f + i * ((h - 0.35f) / levels);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, y, 0)), Vec3(w, 0.06f, d), beam, 1.0f);
        int items = (int)(w / 0.7f);
        for (int k = 0; k < items; k++) {
            float s = rr(0.38f, 0.6f);
            float x = -w * 0.5f + (k + 0.5f) * (w / items);
            if (rnd() < 0.25f) continue;
            rbox(MAT_WOOD, m * Mat4::translation(Vec3(x, y + 0.03f + s * 0.5f * 0.8f, rr(-0.05f, 0.05f))), Vec3(w / items * 0.8f, s * 0.8f, d * 0.8f), 0.03f, V3(0.86f, 0.7f, 0.48f) * rr(0.85f, 1.1f), 1, 1.0f);
        }
    }
    colYaw(b + Vec3(0, h * 0.5f, 0), Vec3(w, h, d), yaw); col.back().mat=MAT_METAL;
}

void LevelKit::crane(Vec3 base, float yaw, float span, float height, float reach, Vec3 color) {
    // gantry: two A-legs at local x=+-span/2, girder running along local x; reach cantilever beyond +x
    Mat4 m = matTY(base, yaw);
    Vec3 steel = color * 0.7f;
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        Vec3 bt = m.transformPoint(Vec3(sx * span * 0.5f, 0, sz * 2.4f));
        Vec3 tp = m.transformPoint(Vec3(sx * span * 0.5f, height, sz * 1.3f));
        tube(MAT_METAL, bt, tp, 0.28f, color, false, 8);
        colYaw(m.transformPoint(Vec3(sx * span * 0.5f, 0, sz * 2.4f)) + Vec3(0, 1.0f, 0), Vec3(0.8f, 2.0f, 0.8f), 0.0f);
    }
    for (int sx = -1; sx <= 1; sx += 2) {
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * span * 0.5f, 0.35f, 0)), Vec3(1.0f, 0.5f, 5.2f), steel, 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx * span * 0.5f, height * 0.5f, 0)), Vec3(0.5f, height * 0.9f, 0.4f), steel, 1.0f);
        for (int k = 0; k < 4; k++)
            tube(MAT_METAL, m.transformPoint(Vec3(sx * span * 0.5f, height * (k * 0.22f + 0.05f), -2.0f + 0.5f * k)), m.transformPoint(Vec3(sx * span * 0.5f, height * (k * 0.22f + 0.2f), 2.0f - 0.5f * k)), 0.06f, steel, false, 6);
    }
    float gx0 = -span * 0.5f - 2.0f, gx1 = span * 0.5f + reach;
    boxM(MAT_METAL, m * Mat4::translation(Vec3((gx0 + gx1) * 0.5f, height + 0.5f, 0)), Vec3(gx1 - gx0, 1.0f, 1.6f), color, 1.5f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3((gx0 + gx1) * 0.5f, height + 1.05f, 0)), Vec3(gx1 - gx0, 0.1f, 1.9f), steel, 1.5f);
    // trolley + hanging spreader
    float tx = span * 0.1f;
    boxM(MAT_METAL, m * Mat4::translation(Vec3(tx, height - 0.2f, 0)), Vec3(2.2f, 0.7f, 2.2f), V3(0.72f, 0.6f, 0.12f), 1.0f);
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        tube(MAT_METAL, m.transformPoint(Vec3(tx + sx * 0.9f, height - 0.5f, sz * 0.9f)), m.transformPoint(Vec3(tx + sx * 0.9f, height - 4.2f, sz * 0.9f)), 0.02f, V3(0.1f, 0.1f, 0.1f), false, 4);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(tx, height - 4.4f, 0)), Vec3(2.6f, 0.4f, 1.1f), V3(0.15f, 0.15f, 0.16f), 1.0f);
    // cab
    rbox(MAT_METAL, m * Mat4::translation(Vec3(gx1 - 3.0f, height - 0.8f, 1.3f)), Vec3(1.5f, 1.3f, 1.4f), 0.12f, V3(0.75f, 0.62f, 0.14f), 2, 1.2f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(gx1 - 3.0f, height - 0.75f, 2.01f)), Vec3(1.2f, 0.7f, 0.03f), V3(0.07f, 0.1f, 0.13f), 1.0f);
}

// ------------------------------------------------------------------ validation (debug aid, logs only)

void LevelKit::validate(const char* name, const Vec3& spawn, const Vec3* es, int ec) {
    const float R = 37.0f, cell = 0.5f, pr = 0.38f;
    int N = (int)(2 * R / cell);
    std::vector<char> blocked((size_t)N * N, 0), seen((size_t)N * N, 0);
    auto idx = [&](float x, float z, int& ix, int& iz) { ix = (int)((x + R) / cell); iz = (int)((z + R) / cell); return ix >= 0 && iz >= 0 && ix < N && iz < N; };
    for (auto& b : col) {
        if (b.mx.y < 0.55f || b.mn.y > 1.7f) continue;      // steppable or overhead
        int x0, z0, x1, z1;
        idx(std::max(b.mn.x - pr, -R + 0.01f), std::max(b.mn.z - pr, -R + 0.01f), x0, z0);
        idx(std::min(b.mx.x + pr, R - 0.01f), std::min(b.mx.z + pr, R - 0.01f), x1, z1);
        for (int z = std::max(z0, 0); z <= std::min(z1, N - 1); z++) for (int x = std::max(x0, 0); x <= std::min(x1, N - 1); x++) blocked[(size_t)z * N + x] = 1;
    }
    for (auto& b : col) if (spawn.x > b.mn.x - pr && spawn.x < b.mx.x + pr && spawn.z > b.mn.z - pr && spawn.z < b.mx.z + pr && !(b.mx.y < 0.55f || b.mn.y > 1.7f))
        logLine("[level %s] spawn blocked by collider (%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f)", name, b.mn.x, b.mn.y, b.mn.z, b.mx.x, b.mx.y, b.mx.z);
    int free = 0;
    for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
        float wx = -R + (x + 0.5f) * cell, wz = -R + (z + 0.5f) * cell;
        if (std::fabs(wx) > 34.8f || std::fabs(wz) > 34.8f) blocked[(size_t)z * N + x] = 1;
        if (!blocked[(size_t)z * N + x]) free++;
    }
    int sx, sz;
    int reach = 0;
    bool spawnOk = idx(spawn.x, spawn.z, sx, sz) && !blocked[(size_t)sz * N + sx];
    if (spawnOk) {
        std::queue<int> q;
        q.push(sz * N + sx); seen[(size_t)sz * N + sx] = 1;
        while (!q.empty()) {
            int cur = q.front(); q.pop(); reach++;
            int cx = cur % N, cz = cur / N;
            const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
            for (int k = 0; k < 4; k++) {
                int nx = cx + dx[k], nz = cz + dz[k];
                if (nx < 0 || nz < 0 || nx >= N || nz >= N) continue;
                size_t id = (size_t)nz * N + nx;
                if (blocked[id] || seen[id]) continue;
                seen[id] = 1; q.push((int)id);
            }
        }
    }
    int okSpawns = 0, badSpawns = 0;
    for (int i = 0; i < ec; i++) {
        int ex, ez;
        if (idx(es[i].x, es[i].z, ex, ez) && seen[(size_t)ez * N + ex]) okSpawns++;
        else { badSpawns++; logLine("[level %s] enemy spawn %d (%.1f,%.1f) blocked/unreachable", name, i, es[i].x, es[i].z); }
    }
    int tris = 0; for (int i = 0; i < MAT_COUNT; i++) tris += (int)mb[i].indices.size() / 3;
    logLine("[level %s] triangles=%d", name, tris);
    logLine("[level %s] colliders=%d free=%d reachable=%d (%.0f%%) playerSpawn %s enemySpawns ok=%d bad=%d lamps=%d",
            name, (int)col.size(), free, reach, free ? 100.0f * reach / free : 0.0f, spawnOk ? "ok" : "BLOCKED", okSpawns, badSpawns, (int)lamps.size());
}

void LevelKit::perimeter(int mat, float half, float h, float thick, Vec3 color, Vec3 trim, float every) {
    float len = half * 2 + thick;
    box(mat, Vec3(-half, h * 0.5f, 0), Vec3(thick, h, len), color, true, 2.4f);
    box(mat, Vec3(half, h * 0.5f, 0), Vec3(thick, h, len), color, true, 2.4f);
    box(mat, Vec3(0, h * 0.5f, -half), Vec3(len, h, thick), color, true, 2.4f);
    box(mat, Vec3(0, h * 0.5f, half), Vec3(len, h, thick), color, true, 2.4f);
    float pw = thick + 0.45f;
    for (float t = -half + every * 0.5f; t < half; t += every) {
        for (int s = -1; s <= 1; s += 2) {
            // pilasters on the inside face
            boxM(MAT_CONCRETE, Mat4::translation(Vec3(s * (half - thick * 0.5f - 0.15f), h * 0.5f, t)), Vec3(0.35f, h, 0.7f), trim, 1.6f);
            boxM(MAT_CONCRETE, Mat4::translation(Vec3(t, h * 0.5f, s * (half - thick * 0.5f - 0.15f))), Vec3(0.7f, h, 0.35f), trim, 1.6f);
        }
    }
    // cap + base trim
    for (int s = -1; s <= 1; s += 2) {
        boxM(MAT_CONCRETE, Mat4::translation(Vec3(s * half, h + 0.08f, 0)), Vec3(pw, 0.16f, len + 0.2f), trim * 0.9f, 1.6f);
        boxM(MAT_CONCRETE, Mat4::translation(Vec3(0, h + 0.08f, s * half)), Vec3(len + 0.2f, 0.16f, pw), trim * 0.9f, 1.6f);
        boxM(MAT_CONCRETE, Mat4::translation(Vec3(s * (half - thick * 0.5f - 0.04f), 0.22f, 0)), Vec3(0.12f, 0.44f, len), trim * 0.75f, 1.6f);
        boxM(MAT_CONCRETE, Mat4::translation(Vec3(0, 0.22f, s * (half - thick * 0.5f - 0.04f))), Vec3(len, 0.44f, 0.12f), trim * 0.75f, 1.6f);
    }
}
