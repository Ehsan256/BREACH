// LevelKit pack helpers: fences with gaps, house shells, awnings, fuselage cover, scaffold walkways, sandbag clusters, ladders.
#include "level_kit.h"
#include <cmath>
#include <algorithm>

namespace {
// local (x,z) -> world offset for the matTY yaw convention (local +x -> (cos e, -sin e), local +z -> (sin e, cos e))
Vec3 rotY(float e, float lx, float lz) { return Vec3(lx * std::cos(e) + lz * std::sin(e), 0, -lx * std::sin(e) + lz * std::cos(e)); }

// split [0,L] by gaps into solid segments
std::vector<std::pair<float, float>> splitRun(float L, const std::vector<LevelKit::Gap>& gapsIn) {
    std::vector<LevelKit::Gap> gaps = gapsIn;
    std::sort(gaps.begin(), gaps.end(), [](const LevelKit::Gap& a, const LevelKit::Gap& b) { return a.a < b.a; });
    std::vector<std::pair<float, float>> out;
    float cur = 0;
    for (auto& g : gaps) {
        float ga = std::max(g.a, 0.0f), gb = std::min(g.b, L);
        if (gb <= ga) continue;
        if (ga - cur > 0.05f) out.push_back({cur, ga});
        cur = std::max(cur, gb);
    }
    if (L - cur > 0.05f) out.push_back({cur, L});
    return out;
}

void runCollider(LevelKit& k, Vec3 p0, Vec3 p1, float h, float thick) {
    Vec3 d = p1 - p0; d.y = 0;
    float L = length(d);
    if (L < 0.05f) return;
    Vec3 u = d / L;
    float yaw = std::atan2(-u.z, u.x);
    int n = std::max(1, (int)std::ceil(L / 1.5f));
    for (int i = 0; i < n; i++) {
        float t0 = L * i / n, t1 = L * (i + 1) / n;
        Vec3 c = p0 + u * ((t0 + t1) * 0.5f) + Vec3(0, h * 0.5f, 0);
        k.colYaw(c, Vec3(t1 - t0, h, thick), yaw);
    }
}
}

void LevelKit::fenceLine(Vec3 a, Vec3 b, float h, Vec3 color, const std::vector<Gap>& gaps, bool collide) {
    Vec3 d = b - a; d.y = 0;
    float L = length(d);
    if (L < 0.2f) return;
    Vec3 u = d / L;
    for (auto& s : splitRun(L, gaps)) {
        Vec3 p0 = a + u * s.first, p1 = a + u * s.second;
        float len = s.second - s.first;
        int posts = std::max(2, (int)std::ceil(len / 2.4f) + 1);
        for (int i = 0; i < posts; i++) {
            Vec3 p = p0 + (p1 - p0) * ((float)i / (posts - 1));
            tube(MAT_METAL, p, p + Vec3(0, h, 0), 0.04f, color, false, 6);
        }
        tube(MAT_METAL, p0 + Vec3(0, h, 0), p1 + Vec3(0, h, 0), 0.035f, color, false, 6);
        tube(MAT_METAL, p0 + Vec3(0, h * 0.5f, 0), p1 + Vec3(0, h * 0.5f, 0), 0.025f, color, false, 6);
        tube(MAT_METAL, p0 + Vec3(0, 0.15f, 0), p1 + Vec3(0, 0.15f, 0), 0.025f, color, false, 6);
        if (collide) runCollider(*this, p0, p1, h, 0.10f);
    }
}

void LevelKit::chainlink(Vec3 a, Vec3 b, float h, const std::vector<Gap>& gaps, bool collide) {
    Vec3 d = b - a; d.y = 0;
    float L = length(d);
    if (L < 0.2f) return;
    Vec3 u = d / L;
    const Vec3 post(0.52f, 0.54f, 0.56f), wire(0.62f, 0.64f, 0.66f);
    for (auto& s : splitRun(L, gaps)) {
        Vec3 p0 = a + u * s.first, p1 = a + u * s.second;
        float len = s.second - s.first;
        int posts = std::max(2, (int)std::ceil(len / 3.0f) + 1);
        for (int i = 0; i < posts; i++) {
            Vec3 p = p0 + (p1 - p0) * ((float)i / (posts - 1));
            tube(MAT_METAL, p, p + Vec3(0, h + 0.1f, 0), 0.05f, post, false, 6);
        }
        tube(MAT_METAL, p0 + Vec3(0, h, 0), p1 + Vec3(0, h, 0), 0.03f, post, false, 6);
        int rows = std::max(2, (int)(h / 0.45f));
        for (int r = 0; r < rows; r++) {
            float y = 0.2f + (h - 0.3f) * r / (rows - 1);
            tube(MAT_METAL, p0 + Vec3(0, y, 0), p1 + Vec3(0, y, 0), 0.008f, wire, false, 4, false);
        }
        if (collide) {
            const auto first=col.size();
            runCollider(*this,p0,p1,h,.06f);
            // The solid slab is a walker/nav barrier, not an invisible sheet
            // across the fence's visible holes.
            for(auto i=first;i<col.size();i++)col[i].flags|=CFP_CHAINLINK;
        }
    }
}

void LevelKit::houseShell(float x0, float z0, float x1, float z1, float h, float thick, Vec3 color, const std::vector<ShellOpening>& ops, bool roof) {
    if (x1 < x0) std::swap(x0, x1);
    if (z1 < z0) std::swap(z0, z1);
    auto sideOps = [&](int side) {
        std::vector<Opening> o;
        for (auto& s : ops) if (s.side == side) o.push_back({s.a, s.b, s.y0, s.y1});
        return o;
    };
    float ht = thick * 0.5f;
    wall(MAT_CONCRETE, true, z0, x0 - ht, x1 + ht, thick, 0, h, color, sideOps(0), 2.4f, true, color * 0.8f);
    wall(MAT_CONCRETE, true, z1, x0 - ht, x1 + ht, thick, 0, h, color, sideOps(1), 2.4f, true, color * 0.8f);
    wall(MAT_CONCRETE, false, x0, z0 + ht, z1 - ht, thick, 0, h, color, sideOps(2), 2.4f, true, color * 0.8f);
    wall(MAT_CONCRETE, false, x1, z0 + ht, z1 - ht, thick, 0, h, color, sideOps(3), 2.4f, true, color * 0.8f);
    if (roof) box(MAT_CONCRETE, Vec3((x0 + x1) * 0.5f, h + 0.1f, (z0 + z1) * 0.5f), Vec3(x1 - x0 + thick + 0.2f, 0.2f, z1 - z0 + thick + 0.2f), color * 0.7f, true, 3.0f);
}

void LevelKit::awning(Vec3 base, int facing, float w, float depth, float h, Vec3 color) {
    Vec3 out = facing == 0 ? Vec3(1, 0, 0) : facing == 1 ? Vec3(-1, 0, 0) : facing == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
    Vec3 side(-out.z, 0, out.x);
    bool wideX = facing >= 2;     // facing +-z: the panel is wide along x
    Vec3 c = base + out * (depth * 0.5f) + Vec3(0, h, 0);
    Vec3 sz = wideX ? Vec3(w, 0.08f, depth) : Vec3(depth, 0.08f, w);
    boxM(MAT_METAL, Mat4::translation(c), sz, color, 1.5f);
    for (int s = -1; s <= 1; s += 2) {
        Vec3 p = base + out * (depth - 0.08f) + side * (s * (w * 0.5f - 0.1f));
        tube(MAT_METAL, p, p + Vec3(0, h, 0), 0.035f, color * 0.7f, false, 6);
        tube(MAT_METAL, p + Vec3(0, h * 0.8f, 0), base + side * (s * (w * 0.5f - 0.1f)) + Vec3(0, h, 0), 0.02f, color * 0.7f, false, 5);
    }
}

void LevelKit::fuselage(Vec3 base, float yaw, float len, float dia, Vec3 color) {
    struct Part { float off, l, w, hgt, yc; Vec3 tint; };
    const Part parts[] = {
        { 0.0f,         len * 0.50f, dia,         dia,         dia * 0.50f, Vec3(1, 1, 1) },
        { len * 0.32f,  len * 0.16f, dia * 0.78f, dia * 0.78f, dia * 0.42f, Vec3(0.85f, 0.85f, 0.88f) },
        { len * 0.44f,  len * 0.12f, dia * 0.52f, dia * 0.52f, dia * 0.36f, Vec3(0.7f, 0.7f, 0.74f) },
        { -len * 0.32f, len * 0.18f, dia * 0.80f, dia * 0.80f, dia * 0.45f, Vec3(0.85f, 0.85f, 0.88f) },
        { -len * 0.45f, len * 0.10f, dia * 0.50f, dia * 0.50f, dia * 0.38f, Vec3(0.75f, 0.75f, 0.78f) },
    };
    for (auto& p : parts) {
        Vec3 c = base + rotY(yaw, p.off, 0) + Vec3(0, p.yc, 0);
        Vec3 s(p.l, p.hgt, p.w);
        boxM(MAT_METAL, matTY(c, yaw), s, Vec3(color.x * p.tint.x, color.y * p.tint.y, color.z * p.tint.z), 2.0f);
        int m = tagMat; tagMat = MAT_METAL;
        colYaw(c, s, yaw);
        tagMat = m;
    }
    // tail fin (visual, thin): no collider so it never becomes invisible cover
    boxM(MAT_METAL, matTY(base + rotY(yaw, -len * 0.45f, 0) + Vec3(0, dia * 0.95f, 0), yaw), Vec3(len * 0.10f, dia * 0.5f, 0.12f), color * 0.8f, 1.0f);
}

void LevelKit::scaffoldWalk(Vec3 a, Vec3 b, float width, Vec3 color) {
    Vec3 d = b - a; d.y = 0;
    float L = length(d);
    if (L < 0.5f) return;
    Vec3 u = d / L, side(-u.z, 0, u.x);
    float yaw = std::atan2(-u.z, u.x);
    float top = a.y;
    Vec3 mid = (a + b) * 0.5f;
    Vec3 deckC(mid.x, top - 0.06f, mid.z);
    boxM(MAT_WOOD, matTY(deckC, yaw), Vec3(L, 0.12f, width), Vec3(0.6f, 0.5f, 0.38f), 1.5f);
    { int m = tagMat; tagMat = MAT_WOOD; colYaw(deckC, Vec3(L, 0.12f, width), yaw); tagMat = m; }
    int n = std::max(2, (int)std::ceil(L / 3.0f) + 1);
    for (int i = 0; i < n; i++) {
        Vec3 c = a + u * (L * i / (n - 1));
        c.y = 0;
        for (int s = -1; s <= 1; s += 2) {
            Vec3 p = c + side * (s * (width * 0.5f - 0.05f));
            tube(MAT_METAL, p, p + Vec3(0, top - 0.12f, 0), 0.045f, color, false, 6);
            colBox(p + Vec3(0, (top - 0.12f) * 0.5f, 0), Vec3(0.1f, top - 0.12f, 0.1f));
        }
        if (i + 1 < n) {      // diagonal cross brace on the span
            Vec3 c2 = a + u * (L * (i + 1) / (n - 1)); c2.y = 0;
            Vec3 p0 = c + side * (width * 0.5f - 0.05f) + Vec3(0, 0.3f, 0), p1 = c2 + side * (width * 0.5f - 0.05f) + Vec3(0, top * 0.8f, 0);
            tube(MAT_METAL, p0, p1, 0.02f, color * 0.8f, false, 5);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        Vec3 off = side * (s * (width * 0.5f - 0.03f));
        railing(a + off, b + off, 1.0f, color, true);
    }
}

void LevelKit::sandbagCluster(Vec3 c, float yaw, int preset) {
    auto P = [&](float lx, float lz) { return c + rotY(yaw, lx, lz); };
    if (preset == 0) {            // L corner
        sandbagWall(P(-1.4f, 0), P(1.4f, 0), 3, true);
        sandbagWall(P(-1.4f, 0.0f), P(-1.4f, -1.9f), 3, true);
    } else if (preset == 1) {     // U nest
        sandbagWall(P(-1.5f, 1.1f), P(1.5f, 1.1f), 3, true);
        sandbagWall(P(-1.5f, 1.1f), P(-1.5f, -1.0f), 3, true);
        sandbagWall(P(1.5f, 1.1f), P(1.5f, -1.0f), 3, true);
    } else {                      // double straight, staggered
        sandbagWall(P(-1.8f, -0.3f), P(0.4f, -0.3f), 3, true);
        sandbagWall(P(-0.4f, 0.5f), P(1.8f, 0.5f), 3, true);
    }
}

void LevelKit::ladderVisual(Vec3 base, float height, int facing) {
    Vec3 out = facing == 0 ? Vec3(1, 0, 0) : facing == 1 ? Vec3(-1, 0, 0) : facing == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
    Vec3 side(-out.z, 0, out.x);
    const Vec3 lc(0.55f, 0.50f, 0.42f);
    for (int s = -1; s <= 1; s += 2) tube(MAT_METAL, base + side * (s * 0.25f), base + side * (s * 0.25f) + Vec3(0, height, 0), 0.03f, lc, false, 6);
    int rungs = std::max(2, (int)(height / 0.3f));
    for (int i = 0; i < rungs; i++) {
        float y = 0.25f + (height - 0.35f) * i / (rungs - 1);
        tube(MAT_METAL, base + side * -0.25f + Vec3(0, y, 0), base + side * 0.25f + Vec3(0, y, 0), 0.018f, lc, false, 5);
    }
}
