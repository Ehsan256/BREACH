#include "level_kit.h"
#include <cmath>
#include <algorithm>

// NIGHT DEPOT - an outdoor-industrial rail depot at night. Moonlight is the only directional light; lamp posts are emissive
// meshes backed by real point lights (the nearest few, see Game::updatePointLights) and by fake geometry: additive light pools on
// the ground, faint light cones and halos around the bulbs (LevelKit::glow*, drawn in an unlit additive pass after the level).
// Layout (x east, z south, y up; walls at +-35): spawn plaza in the south, four rail tracks with wagons in the middle-east,
// a warehouse with a mezzanine and a roof stair in the west, a two-deck signal tower in the north-east, tank farm west.
//
// This file also holds the glow helpers and the outdoor props shared with level_indoor.cpp.

static inline Vec3 V3(float r, float g, float b) { return Vec3(r, g, b); }
static Vec3 emis(Vec3 c, float peak = 3.0f) { return c * (peak / std::max(0.2f, std::max(c.x, std::max(c.y, c.z)))); }

// ------------------------------------------------------------------ additive glow geometry (colours are radiance multipliers, edges fade to black)

static uint32_t gvert(MeshBuilder& B, const Vec3& p, const Vec3& c) {
    Vertex v;
    v.pos = p; v.normal = Vec3(0, 1, 0); v.uv = Vec2(0, 0); v.color = c;
    B.vertices.push_back(v);
    return (uint32_t)B.vertices.size() - 1;
}
static void gquad(MeshBuilder& B, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    B.indices.insert(B.indices.end(), {a, b, c, a, c, d});
}

static void glowDisc(MeshBuilder& B, const Vec3& c, const Vec3& ex, const Vec3& ez, float radius, const Vec3& color, int segs, int rings) {
    std::vector<uint32_t> prev;
    for (int r = 0; r <= rings; r++) {
        float t = (float)r / rings, f = 1.0f - t * t;
        f *= f;
        std::vector<uint32_t> cur;
        for (int j = 0; j < segs; j++) {
            float a = (float)j / segs * 2.0f * PI;
            cur.push_back(gvert(B, c + (ex * std::cos(a) + ez * std::sin(a)) * (radius * t), color * f));
        }
        if (r > 0) for (int j = 0; j < segs; j++) { int j2 = (j + 1) % segs; gquad(B, prev[j], prev[j2], cur[j2], cur[j]); }
        prev = cur;
    }
}

static void glowShell(MeshBuilder& B, const Vec3& top, const Vec3& bot, float rt, float rb, const Vec3& ct, const Vec3& cb, int segs) {
    std::vector<uint32_t> t(segs), b(segs);
    for (int j = 0; j < segs; j++) {
        float a = (float)j / segs * 2.0f * PI, ca = std::cos(a), sa = std::sin(a);
        t[j] = gvert(B, top + Vec3(ca * rt, 0, sa * rt), ct);
        b[j] = gvert(B, bot + Vec3(ca * rb, 0, sa * rb), cb);
    }
    for (int j = 0; j < segs; j++) { int j2 = (j + 1) % segs; gquad(B, t[j], t[j2], b[j2], b[j]); }
}

void LevelKit::glowPool(Vec3 c, float radius, Vec3 color, int segs) {
    glowDisc(glowMb, c, Vec3(1, 0, 0), Vec3(0, 0, 1), radius, color, segs, 6);
}

void LevelKit::glowRect(Vec3 c, float sx, float sz, Vec3 color) {
    const int N = 6;
    std::vector<uint32_t> id((N + 1) * (N + 1));
    for (int iz = 0; iz <= N; iz++) for (int ix = 0; ix <= N; ix++) {
        float u = (float)ix / N * 2.0f - 1.0f, v = (float)iz / N * 2.0f - 1.0f;
        float f = (1.0f - u * u) * (1.0f - v * v);
        f *= f;
        id[iz * (N + 1) + ix] = gvert(glowMb, Vec3(c.x + u * sx * 0.5f, c.y, c.z + v * sz * 0.5f), color * f);
    }
    for (int iz = 0; iz < N; iz++) for (int ix = 0; ix < N; ix++)
        gquad(glowMb, id[iz * (N + 1) + ix], id[iz * (N + 1) + ix + 1], id[(iz + 1) * (N + 1) + ix + 1], id[(iz + 1) * (N + 1) + ix]);
}

void LevelKit::glowCone(Vec3 apex, float height, float radius, Vec3 color, int segs) {
    const float sc[3] = {1.0f, 0.70f, 0.42f};
    for (int i = 0; i < 3; i++)
        glowShell(glowMb, apex, apex - Vec3(0, height, 0), 0.05f, radius * sc[i], color * 0.55f, color * 0.08f, segs);
}

void LevelKit::glowShaft(Vec3 top, Vec3 bottom, float rTop, float rBot, Vec3 color, int segs) {
    const float sc[3] = {1.0f, 0.74f, 0.50f};
    for (int i = 0; i < 3; i++)
        glowShell(glowMb, top, bottom, rTop * sc[i], rBot * sc[i], color * 0.60f, color * 0.16f, segs);
}

void LevelKit::glowHalo(Vec3 c, float radius, Vec3 color) {
    glowDisc(glowMb, c, Vec3(1, 0, 0), Vec3(0, 1, 0), radius, color, 14, 4);
    glowDisc(glowMb, c, Vec3(0, 0, 1), Vec3(0, 1, 0), radius, color, 14, 4);
    glowDisc(glowMb, c, Vec3(1, 0, 0), Vec3(0, 0, 1), radius * 0.8f, color * 0.6f, 14, 4);
}

// ------------------------------------------------------------------ lights

void LevelKit::depotLamp(Vec3 base, float yaw, float h, Vec3 color, float poolR) {
    streetLamp(base, yaw, h, color, true);                       // pole, arm, housing, emissive panel, point-light registration
    Vec3 head = matTY(base, yaw).transformPoint(Vec3(0, h + 0.20f, 1.95f));
    glowPool(Vec3(head.x, base.y + 0.02f, head.z), poolR, color * 0.30f);
    glowCone(head, head.y - base.y, poolR * 0.60f, color * 0.035f);
    glowHalo(head + Vec3(0, 0.05f, 0), 1.0f, color * 0.50f);
}

void LevelKit::floodMast(Vec3 base, float h, float yaw, Vec3 color) {
    Mat4 m = matTY(base, yaw);
    Vec3 pc(0.30f, 0.32f, 0.35f);
    tube(MAT_METAL, base, base + Vec3(0, h, 0), 0.14f, pc, false, 10);
    cyl(MAT_METAL, base - Vec3(0, 0.0f, 0), 0.30f, 0.5f, pc * 0.8f, true, 10, 1.0f);
    col.push_back({base - Vec3(0.2f, 0, 0.2f), base + Vec3(0.2f, h, 0.2f)});
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, h + 0.15f, 0.12f)), Vec3(2.6f, 1.15f, 0.22f), pc * 0.85f, 1.0f);
    for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++)
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(-0.82f + c * 0.82f, h + 0.15f + (r ? 0.26f : -0.26f), 0.26f)), Vec3(0.66f, 0.40f, 0.05f), emis(color, 4.0f), 1.0f);
    Vec3 head = m.transformPoint(Vec3(0, h, 1.2f));
    lamps.push_back({head, color});
    glowPool(Vec3(head.x, base.y + 0.02f, head.z), 11.0f, color * 0.30f, 22);
    glowCone(head + Vec3(0, 0.3f, 0), head.y - base.y, 5.5f, color * 0.07f, 14);
    glowHalo(m.transformPoint(Vec3(0, h + 0.15f, 0.5f)), 1.7f, color * 0.55f);
}

void LevelKit::fireBarrel(Vec3 base) {
    barrel(base, 5, true);
    Vec3 fl(1.0f, 0.42f, 0.10f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(0, 0.98f, 0)), Vec3(0.40f, 0.14f, 0.40f), emis(fl, 4.5f), 1.0f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(0.03f, 1.16f, -0.02f)), Vec3(0.26f, 0.24f, 0.24f), emis(Vec3(1.0f, 0.62f, 0.15f), 5.0f), 1.0f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(-0.02f, 1.36f, 0.03f)), Vec3(0.13f, 0.22f, 0.13f), emis(Vec3(1.0f, 0.80f, 0.35f), 5.0f), 1.0f);
    lamps.push_back({base + Vec3(0, 1.3f, 0), Vec3(1.0f, 0.46f, 0.14f)});
    glowPool(Vec3(base.x, base.y + 0.02f, base.z), 4.6f, Vec3(0.50f, 0.20f, 0.05f));
    glowHalo(base + Vec3(0, 1.2f, 0), 1.3f, Vec3(0.55f, 0.24f, 0.06f));
}

void LevelKit::signalMast(Vec3 base, float h, bool red) {
    Vec3 pc(0.22f, 0.24f, 0.27f);
    cyl(MAT_METAL, base, 0.07f, h, pc, true, 8, 1.0f);
    boxM(MAT_METAL, Mat4::translation(base + Vec3(0, h + 0.3f, 0)), Vec3(0.34f, 0.86f, 0.3f), pc * 0.7f, 1.0f);
    Vec3 on = red ? Vec3(1.0f, 0.10f, 0.06f) : Vec3(0.12f, 1.0f, 0.30f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(0, h + 0.5f, 0.155f)), Vec3(0.20f, 0.20f, 0.03f), on * 4.2f, 1.0f);
    boxM(MAT_WHITE, Mat4::translation(base + Vec3(0, h + 0.12f, 0.155f)), Vec3(0.20f, 0.20f, 0.03f), Vec3(0.10f, 0.10f, 0.10f), 1.0f);
    glowHalo(base + Vec3(0, h + 0.5f, 0.3f), 0.8f, on * 0.45f);
}

// ------------------------------------------------------------------ rail props (track runs along local z)

static void wheelSet(LevelKit& k, const Mat4& m, float z, float y) {
    for (int s = -1; s <= 1; s += 2) {
        float cx = s * 0.72f;
        k.cylM(MAT_METAL, m * Mat4::translation(Vec3(cx + 0.07f, y, z)) * Mat4::rotationZ(PI * 0.5f), 0.42f, 0.14f, V3(0.14f, 0.14f, 0.15f), 12, 1.0f, true);
    }
    k.tube(MAT_METAL, m.transformPoint(Vec3(-0.8f, y, z)), m.transformPoint(Vec3(0.8f, y, z)), 0.05f, V3(0.12f, 0.12f, 0.13f), false, 6);
}
static void bogie(LevelKit& k, const Mat4& m, float z) {
    k.boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.50f, z)), Vec3(1.9f, 0.18f, 2.5f), V3(0.13f, 0.13f, 0.14f), 1.0f);
    for (int s = -1; s <= 1; s += 2) k.boxM(MAT_METAL, m * Mat4::translation(Vec3(s * 0.86f, 0.46f, z)), Vec3(0.12f, 0.24f, 2.2f), V3(0.16f, 0.15f, 0.15f), 1.0f);
    wheelSet(k, m, z - 0.9f, 0.42f);
    wheelSet(k, m, z + 0.9f, 0.42f);
}

void LevelKit::railTrack(float x, float z0, float z1, bool alongZ) {
    (void)alongZ;
    float len = z1 - z0, cz = (z0 + z1) * 0.5f;
    plane(MAT_GROUND, Vec3(x, 0, cz), 3.7f, len, V3(0.72f, 0.72f, 0.74f), 2.0f, 0.012f);        // ballast strip (gravel footsteps)
    for (int s = -1; s <= 1; s += 2) {
        boxM(MAT_METAL, Mat4::translation(Vec3(x + s * 0.72f, 0.115f, cz)), Vec3(0.07f, 0.13f, len), V3(0.34f, 0.27f, 0.22f), 1.0f);
        boxM(MAT_METAL, Mat4::translation(Vec3(x + s * 0.72f, 0.18f, cz)), Vec3(0.12f, 0.03f, len), V3(0.42f, 0.38f, 0.35f), 1.0f);
    }
    for (float z = z0 + 0.4f; z < z1; z += 0.78f)
        boxM(MAT_WOOD, Mat4::translation(Vec3(x, 0.06f, z)), Vec3(2.3f, 0.10f, 0.20f), V3(0.30f, 0.24f, 0.19f), 1.0f);
}

void LevelKit::boxcar(Vec3 base, float yaw, Vec3 color) {
    const float L = 12.2f, W = 3.0f;
    Mat4 m = matTY(base, yaw);
    Vec3 body = color, dark = color * 0.62f, under(0.12f, 0.12f, 0.13f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.85f, 0)), Vec3(W - 0.5f, 0.32f, L - 0.4f), under, 2.0f);            // underframe
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 2.25f, 0)), Vec3(W - 0.1f, 2.5f, L - 0.2f), body, 2.0f);              // body
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 3.52f, 0)), Vec3(W + 0.1f, 0.10f, L), dark, 2.0f);                    // roof plate
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 3.62f, 0)), Vec3(W - 0.9f, 0.08f, L - 0.6f), body * 0.78f, 2.0f);     // raised roof centre
    for (int s = -1; s <= 1; s += 2) {
        float sx = s * (W * 0.5 - 0.04f);
        for (float z = -L * 0.5f + 0.5f; z < L * 0.5f - 0.3f; z += 0.75f)                                                   // vertical sheet ribs
            boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.015f, 2.25f, z)), Vec3(0.05f, 2.4f, 0.10f), dark, 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.035f, 1.18f, 0)), Vec3(0.05f, 0.14f, L - 0.2f), dark * 0.9f, 1.0f);   // lower rail
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.035f, 3.42f, 0)), Vec3(0.05f, 0.14f, L - 0.2f), dark * 0.9f, 1.0f);   // upper rail
        // sliding door (lighter panel) + track + handle
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.06f, 2.2f, 0.4f)), Vec3(0.06f, 2.2f, 2.5f), body * 1.12f, 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.10f, 3.28f, 0.7f)), Vec3(0.06f, 0.08f, 4.8f), V3(0.10f, 0.10f, 0.11f), 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(sx + s * 0.11f, 2.0f, -0.78f)), Vec3(0.07f, 0.34f, 0.07f), V3(0.10f, 0.10f, 0.10f), 1.0f);
        // weathering stripe + stencil patch
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(sx + s * 0.04f, 3.0f, -3.9f)), Vec3(0.03f, 0.34f, 1.6f), color * 0.55f + V3(0.25f, 0.25f, 0.22f), 1.0f);
    }
    for (int e = -1; e <= 1; e += 2) {                                                                                      // end ladders + buffers + coupler
        for (int s = -1; s <= 1; s += 2) {
            Vec3 lb = m.transformPoint(Vec3(s * 1.25f, 0.9f, e * (L * 0.5f + 0.05f)));
            tube(MAT_METAL, lb, lb + Vec3(0, 2.6f, 0), 0.025f, V3(0.12f, 0.12f, 0.12f), false, 6);
        }
        for (int r = 0; r < 5; r++) {
            Vec3 a = m.transformPoint(Vec3(-1.25f, 1.2f + r * 0.5f, e * (L * 0.5f + 0.05f))), b = m.transformPoint(Vec3(1.25f, 1.2f + r * 0.5f, e * (L * 0.5f + 0.05f)));
            tube(MAT_METAL, a, b, 0.018f, V3(0.12f, 0.12f, 0.12f), false, 5);
        }
        for (int s = -1; s <= 1; s += 2)
            boxM(MAT_METAL, m * Mat4::translation(Vec3(s * 0.9f, 0.95f, e * (L * 0.5f + 0.22f))), Vec3(0.34f, 0.34f, 0.3f), V3(0.10f, 0.10f, 0.11f), 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.80f, e * (L * 0.5f + 0.5f))), Vec3(0.28f, 0.22f, 0.9f), V3(0.10f, 0.10f, 0.11f), 1.0f);
    }
    bogie(*this, m, -4.3f);
    bogie(*this, m, 4.3f);
    tagMat = MAT_METAL;
    colYawChunks(base + Vec3(0, 1.85f, 0), Vec3(W, 3.7f, L), yaw, 3, 2);
    tagMat = -1;
}

void LevelKit::flatcar(Vec3 base, float yaw, Vec3 color) {
    const float L = 12.2f, W = 3.0f;
    Mat4 m = matTY(base, yaw);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.78f, 0)), Vec3(W - 0.5f, 0.30f, L - 0.4f), V3(0.12f, 0.12f, 0.13f), 2.0f);
    boxM(MAT_WOOD, m * Mat4::translation(Vec3(0, 1.0f, 0)), Vec3(W, 0.18f, L), V3(0.36f, 0.29f, 0.22f), 2.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.0f, 0)), Vec3(W + 0.1f, 0.12f, 0.3f), color * 0.8f, 1.0f);
    for (int s = -1; s <= 1; s += 2) {
        boxM(MAT_METAL, m * Mat4::translation(Vec3(s * (W * 0.5f + 0.02f), 0.96f, 0)), Vec3(0.10f, 0.26f, L), color * 0.7f, 1.0f);
        for (float z = -5.4f; z <= 5.5f; z += 1.8f)                                                                         // stake pockets
            boxM(MAT_METAL, m * Mat4::translation(Vec3(s * (W * 0.5f + 0.1f), 1.16f, z)), Vec3(0.08f, 0.26f, 0.12f), V3(0.12f, 0.12f, 0.12f), 1.0f);
    }
    for (int e = -1; e <= 1; e += 2) boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.80f, e * (L * 0.5f + 0.5f))), Vec3(0.28f, 0.22f, 0.9f), V3(0.10f, 0.10f, 0.11f), 1.0f);
    bogie(*this, m, -4.3f);
    bogie(*this, m, 4.3f);
    tagMat = MAT_METAL;
    colYawChunks(base + Vec3(0, 0.55f, 0), Vec3(W, 1.1f, L), yaw, 3, 2);
    tagMat = -1;
}

void LevelKit::tankcar(Vec3 base, float yaw, Vec3 color) {
    const float L = 12.2f, W = 3.0f;
    Mat4 m = matTY(base, yaw);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.80f, 0)), Vec3(1.0f, 0.30f, L - 0.4f), V3(0.12f, 0.12f, 0.13f), 2.0f);
    std::vector<LP> pr = {LP(0, -5.6f, true), LP(0.55f, -5.48f, false, 0.9f), LP(0.98f, -5.2f), LP(1.28f, -4.75f), LP(1.40f, -4.2f, true, 0.95f), LP(1.43f, -3.0f),
                          LP(1.43f, 3.0f), LP(1.40f, 4.2f, true, 0.95f), LP(1.28f, 4.75f), LP(0.98f, 5.2f), LP(0.55f, 5.48f, false, 0.9f), LP(0, 5.6f, true)};
    lathe(MAT_METAL, m * Mat4::translation(Vec3(0, 2.28f, 0)) * Mat4::rotationX(PI * 0.5f), pr, 20, color, 2.0f);
    for (float z = -3.6f; z <= 3.7f; z += 1.2f)                                                                             // reinforcing bands
        lathe(MAT_METAL, m * Mat4::translation(Vec3(0, 2.28f, z)) * Mat4::rotationX(PI * 0.5f), {LP(1.43f, -0.03f, true), LP(1.47f, -0.02f), LP(1.47f, 0.02f), LP(1.43f, 0.03f, true)}, 20, color * 0.7f, 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 3.78f, 0)), Vec3(0.5f, 0.12f, 9.0f), V3(0.22f, 0.22f, 0.24f), 1.0f);        // top walkway
    cylM(MAT_METAL, m * Mat4::translation(Vec3(0, 3.70f, 0)), 0.42f, 0.34f, V3(0.22f, 0.22f, 0.24f), 12, 1.0f, true);
    for (int e = -1; e <= 1; e += 2) boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.80f, e * (L * 0.5f + 0.5f))), Vec3(0.28f, 0.22f, 0.9f), V3(0.10f, 0.10f, 0.11f), 1.0f);
    bogie(*this, m, -4.3f);
    bogie(*this, m, 4.3f);
    (void)W;
    tagMat = MAT_METAL;
    colYawChunks(base + Vec3(0, 1.9f, 0), Vec3(2.9f, 3.8f, L - 0.6f), yaw, 3, 2);
    tagMat = -1;
}

// ------------------------------------------------------------------ the map

void Game::buildLevelNight() {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0x41C7D3u;

    const Vec3 slab(0.50f, 0.52f, 0.57f), wallC(0.52f, 0.55f, 0.60f), trim(0.42f, 0.45f, 0.50f), steel(0.40f, 0.43f, 0.48f);
    const Vec3 sodium(1.0f, 0.70f, 0.36f), coolW(0.78f, 0.90f, 1.0f);
    const Vec3 carCol[6] = {V3(0.46f, 0.22f, 0.16f), V3(0.26f, 0.36f, 0.33f), V3(0.40f, 0.34f, 0.24f), V3(0.28f, 0.31f, 0.42f), V3(0.50f, 0.37f, 0.18f), V3(0.33f, 0.16f, 0.14f)};
    auto yawToCentre = [](float x, float z) { return std::atan2(-x, -z); };       // lamp arm points to the middle of the map
    auto lampAt = [&](float x, float z, float h = 6.2f, float pool = 6.0f, Vec3 c = Vec3(1.0f, 0.70f, 0.36f)) {
        k.depotLamp(Vec3(x, 0, z), yawToCentre(x, z), h, c, pool);
    };

    // ---------------------------------------------------------------- ground
    k.box(MAT_GROUND, {0, -0.5f, 0}, {190.0f, 1.0f, 190.0f}, V3(0.62f, 0.62f, 0.66f), false, 8.0f);
    k.plane(MAT_GROUND, {0, 0, 0}, 74.0f, 74.0f, V3(0.78f, 0.78f, 0.82f), 5.0f, 0.004f);
    k.plane(MAT_ASPHALT, {0, 0, 26.5f}, 70.0f, 17.0f, V3(0.78f, 0.80f, 0.86f), 5.0f, 0.012f);                    // spawn plaza
    k.plane(MAT_ASPHALT, {-5.5f, 0, -7.0f}, 7.0f, 38.0f, V3(0.78f, 0.80f, 0.86f), 5.0f, 0.012f);                  // west service road
    k.plane(MAT_CONCRETE, {-21.5f, 0, -20.0f}, 24.0f, 23.0f, V3(0.55f, 0.57f, 0.60f), 3.0f, 0.020f);             // warehouse floor / apron
    k.plane(MAT_CONCRETE, {-22.0f, 0, -4.0f}, 24.0f, 9.0f, V3(0.60f, 0.62f, 0.65f), 3.0f, 0.020f);               // west yard pad
    k.plane(MAT_CONCRETE, {29.0f, 0, -3.0f}, 12.0f, 3.2f, V3(0.55f, 0.57f, 0.60f), 3.0f, 0.020f);
    // road markings
    for (int i = 0; i < 9; i++) k.box(MAT_WHITE, {-5.5f, 0.026f, 12.0f - i * 4.0f}, {0.16f, 0.01f, 2.0f}, V3(1.2f, 1.1f, 0.6f), false, 1.0f);
    for (int i = 0; i < 12; i++) k.box(MAT_WHITE, {-30.0f + i * 5.4f, 0.026f, 31.5f}, {0.18f, 0.01f, 2.6f}, V3(1.0f, 1.0f, 1.0f), false, 1.0f);
    k.box(MAT_WHITE, {0, 0.026f, 19.2f}, {70.0f, 0.01f, 0.18f}, V3(1.2f, 1.1f, 0.6f), false, 1.0f);
    for (int i = 0; i < 6; i++) k.puddle({-26.0f + i * 10.0f + k.rr(-2, 2), 0, 25.0f + k.rr(-4, 4)}, k.rr(1.2f, 2.2f), k.rr(0.8f, 1.4f), k.rr(0, 3));
    k.puddle({-4.0f, 0, -8.0f}, 1.8f, 1.1f, 1.0f); k.puddle({28.0f, 0, 12.0f}, 2.0f, 1.2f, 0.3f); k.puddle({-20.0f, 0, 6.0f}, 2.2f, 1.3f, 0.6f);
    k.manhole({-5.5f, 0, 2.0f}, 0.45f); k.manhole({4.0f, 0, 24.0f}, 0.45f);

    // ---------------------------------------------------------------- perimeter + distant skyline
    k.perimeter(MAT_CONCRETE, 35.2f, 4.6f, 0.8f, wallC, trim, 8.0f);
    {
        const Vec3 bc(0.11f, 0.125f, 0.16f);
        for (int i = 0; i < 9; i++) {      // north skyline (faces +z: lit windows)
            float x = -64.0f + i * 16.0f, w = 11.0f + (i * 5 % 7), h = 14.0f + (i * 11 % 16);
            k.box(MAT_CONCRETE, {x, h * 0.5f, -66.0f - (i % 3) * 6.0f}, {w, h, 12.0f}, bc * (0.8f + 0.1f * (i % 3)), false, 8.0f);
            k.windowGrid({x - w * 0.5f + 1.2f, 3.0f, -66.0f - (i % 3) * 6.0f + 6.03f}, 2, (int)(w / 2.2f), (int)((h - 4.0f) / 3.0f), 2.2f, 3.0f, 100u + i, 0.22f, V3(1.9f, 1.5f, 0.8f));
        }
        for (int i = 0; i < 6; i++) {      // west + east (face +x / -x)
            float z = -45.0f + i * 18.0f, h = 12.0f + (i * 7 % 14), d = 12.0f + (i % 3) * 3.0f;
            k.box(MAT_CONCRETE, {-70.0f - d * 0.5f, h * 0.5f, z}, {d, h, 13.0f}, bc * 0.9f, false, 8.0f);
            k.windowGrid({-70.0f + 0.03f, 3.0f, z - 5.0f}, 0, 5, (int)((h - 4.0f) / 3.0f), 2.2f, 3.0f, 200u + i, 0.2f, V3(1.9f, 1.5f, 0.8f));
            k.box(MAT_CONCRETE, {70.0f + d * 0.5f, h * 0.5f, z + 4.0f}, {d, h * 0.9f, 13.0f}, bc * 0.85f, false, 8.0f);
            k.windowGrid({70.0f - 0.03f, 3.0f, z - 1.0f}, 1, 5, (int)((h * 0.9f - 4.0f) / 3.0f), 2.2f, 3.0f, 300u + i, 0.2f, V3(1.9f, 1.5f, 0.8f));
        }
        for (int i = 0; i < 7; i++) k.box(MAT_CONCRETE, {-60.0f + i * 20.0f, 4.0f + (i % 2) * 3.0f, 75.0f}, {16.0f, 8.0f + (i % 2) * 6.0f, 10.0f}, bc * 0.8f, false, 8.0f);   // south: plain silhouettes
        k.crane({-48.0f, 0, -50.0f}, 0.4f, 12.0f, 26.0f, 14.0f, V3(0.22f, 0.20f, 0.20f));
        k.crane({58.0f, 0, 38.0f}, PI * 0.5f, 12.0f, 24.0f, 12.0f, V3(0.20f, 0.20f, 0.24f));
        // red aviation beacons on the skyline cranes
        k.box(MAT_WHITE, {-48.0f + 0.0f, 27.5f, -50.0f}, {0.5f, 0.5f, 0.5f}, V3(5.0f, 0.2f, 0.1f), false, 1.0f);
        k.glowHalo({-48.0f, 27.5f, -50.0f}, 2.2f, V3(0.55f, 0.04f, 0.02f));
    }

    // ---------------------------------------------------------------- RAIL YARD (4 tracks, wagons, roof stairs)
    const float tx[4] = {8.0f, 13.0f, 18.0f, 23.0f};
    for (int t = 0; t < 4; t++) {
        k.railTrack(tx[t], -34.5f, 17.0f);
        k.box(MAT_METAL, {tx[t], 0.45f, 17.6f}, {1.9f, 0.9f, 0.5f}, V3(0.30f, 0.12f, 0.10f), true, 1.0f);              // buffer stop
        k.box(MAT_WHITE, {tx[t], 0.62f, 17.34f}, {0.9f, 0.12f, 0.03f}, V3(1.3f, 1.2f, 0.4f), false, 1.0f);
    }
    k.boxcar({8, 0, -25}, 0.0f, carCol[0]);  k.boxcar({8, 0, -8}, 0.0f, carCol[1]);
    k.boxcar({13, 0, -20}, 0.0f, carCol[2]); k.flatcar({13, 0, -3}, 0.0f, carCol[3]);
    k.crate({12.3f, 1.65f, -6.2f}, 1.1f, 0.2f); k.crate({13.5f, 1.65f, -2.4f}, 1.1f, 0.5f); k.crate({12.6f, 2.75f, -2.6f}, 0.9f, 0.1f);
    k.drumLying({13.2f, 1.1f, 1.2f}, 0.1f, V3(0.28f, 0.34f, 0.24f));
    k.tankcar({18, 0, -6}, 0.0f, V3(0.24f, 0.27f, 0.22f)); k.boxcar({18, 0, 10}, 0.0f, carCol[4]);
    k.boxcar({23, 0, -14}, 0.0f, carCol[5]); k.boxcar({23, 0, 4}, 0.0f, carCol[1]);
    // stairs up to two wagon roofs, cover on the roofs
    k.stairs(MAT_METAL, {1.0f, 0, -8.0f}, 0, 1.4f, 3.7f, steel, true);
    k.stairs(MAT_METAL, {30.0f, 0, 4.0f}, 1, 1.4f, 3.7f, steel, true);
    k.crate({9.0f, 4.2f, -11.0f}, 1.0f, 0.3f); k.crate({22.8f, 4.2f, 7.0f}, 1.0f, 0.2f); k.crate({23.4f, 4.2f, 2.0f}, 0.9f, 0.7f);
    k.sandbagWall({7.0f, 3.7f, -4.0f}, {9.0f, 3.7f, -4.0f}, 2);
    // signals between the tracks, trackside cabinets
    k.signalMast({10.5f, 0, 15.2f}, 3.6f, true); k.signalMast({15.5f, 0, 15.2f}, 3.6f, false); k.signalMast({20.5f, 0, 15.2f}, 3.6f, true);
    k.box(MAT_METAL, {3.2f, 0.7f, 12.0f}, {0.7f, 1.4f, 1.1f}, V3(0.26f, 0.30f, 0.26f), true, 1.0f);
    k.box(MAT_WHITE, {3.2f, 1.0f, 12.56f}, {0.12f, 0.06f, 0.03f}, V3(0.2f, 3.0f, 0.5f), false, 1.0f);

    // ---------------------------------------------------------------- WAREHOUSE (west): hollow shed with a mezzanine, roof reached by an outside stair
    {
        const float x0 = -33.0f, x1 = -10.0f, z0 = -31.0f, z1 = -9.0f, H = 5.6f;
        Vec3 wc(0.50f, 0.54f, 0.58f);
        k.wall(MAT_METAL, true, z1 - 0.3f, x0, x1, 0.6f, 0, H, wc,
               {{-30.0f, -26.6f, 0, 3.8f}, {-20.0f, -16.6f, 0, 3.8f}, {-24.0f, -22.0f, 4.1f, 5.1f}, {-33.0f, -32.0f, 3.6f, 4.8f}, {-13.5f, -11.5f, 3.6f, 4.8f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, true, z0 + 0.3f, x0, x1, 0.6f, 0, H, wc, {{-22.0f, -19.0f, 0, 3.2f}, {-30.0f, -27.0f, 3.6f, 4.8f}, {-15.0f, -12.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, false, x0 + 0.3f, z0, z1, 0.6f, 0, H, wc, {{-18.0f, -15.5f, 0, 3.0f}, {-26.0f, -23.0f, 3.6f, 4.8f}, {-14.0f, -11.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, false, x1 - 0.3f, z0, z1, 0.6f, 0, H, wc, {{-27.0f, -24.5f, 0, 3.0f}, {-14.5f, -12.0f, 0, 3.0f}, {-22.0f, -19.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        const float rt = H + 0.3f, ph = 0.5f;
        k.box(MAT_METAL, {-21.5f, H + 0.15f, -20.0f}, {23.4f, 0.3f, 22.4f}, V3(0.42f, 0.45f, 0.50f), true);
        k.box(MAT_CONCRETE, {-21.5f, rt + ph * 0.5f, z0 - 0.1f}, {23.4f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-21.5f, rt + ph * 0.5f, z1 + 0.1f}, {23.4f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {x0 - 0.1f, rt + ph * 0.5f, -20.0f}, {0.3f, ph, 22.4f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {x1 + 0.1f, rt + ph * 0.5f, -26.0f}, {0.3f, ph, 10.0f}, trim, true, 1.5f);                 // east parapet with a gap at the stair landing
        k.box(MAT_CONCRETE, {x1 + 0.1f, rt + ph * 0.5f, -13.2f}, {0.3f, ph, 8.4f}, trim, true, 1.5f);
        // outside stair along the east wall up to a landing that joins the roof
        k.stairs(MAT_METAL, {-8.2f, 0, -10.6f}, 3, 1.6f, rt, steel, true);
        k.box(MAT_METAL, {-8.9f, rt - 0.1f, -20.3f}, {2.6f, 0.2f, 2.7f}, steel, true, 1.0f);
        k.railing({-7.6f, rt, -21.6f}, {-7.6f, rt, -19.0f}, 1.05f, V3(0.78f, 0.62f, 0.14f), true);
        k.railing({-10.2f, rt, -21.6f}, {-7.6f, rt, -21.6f}, 1.05f, V3(0.78f, 0.62f, 0.14f), true);
        // roof furniture
        for (int i = 0; i < 3; i++) k.rbox(MAT_METAL, Mat4::translation(Vec3(-30.0f + i * 7.0f, rt + 0.3f, -16.0f)), Vec3(3.0f, 0.6f, 2.0f), 0.12f, V3(0.30f, 0.42f, 0.46f), 2, 1.0f);
        k.col.push_back({{-31.5f, rt, -17.0f}, {-14.5f, rt + 0.6f, -15.0f}});
        k.tankV({-14.0f, rt, -27.0f}, 0.9f, 1.8f, V3(0.42f, 0.44f, 0.42f), false);
        k.box(MAT_METAL, {-26.0f, rt + 0.5f, -26.0f}, {1.6f, 1.0f, 1.4f}, V3(0.34f, 0.38f, 0.40f), true);
        k.sandbagWall({-30.0f, rt, -11.0f}, {-26.0f, rt, -11.0f}, 3);
        k.sandbagWall({-20.0f, rt, -28.0f}, {-17.0f, rt, -28.0f}, 3);
        // mezzanine along the north end: deck at y=3.0 on posts, stair up at the east end, lit office room at the west
        k.box(MAT_METAL, {-21.5f, 2.85f, -23.8f}, {21.8f, 0.3f, 13.2f}, V3(0.36f, 0.38f, 0.42f), true, 0.9f);
        k.stairs(MAT_METAL, {-12.0f, 0, -13.0f}, 3, 1.6f, 3.0f, steel, true);
        k.railing({-32.0f, 3.0f, -17.35f}, {-13.2f, 3.0f, -17.35f}, 1.05f, V3(0.78f, 0.62f, 0.14f), true);
        for (float x = -30.0f; x <= -14.0f; x += 4.0f) k.box(MAT_METAL, {x, 1.35f, -17.35f}, {0.3f, 2.7f, 0.3f}, V3(0.32f, 0.34f, 0.38f), true, 1.0f);
        k.wall(MAT_CONCRETE, true, -20.6f, -32.4f, -26.0f, 0.2f, 3.0f, 5.4f, V3(0.60f, 0.62f, 0.60f), {{-30.0f, -28.4f, 3.0f, 5.0f}, {-27.6f, -26.0f, 4.0f, 5.0f}}, 1.6f, false);
        k.wall(MAT_CONCRETE, false, -26.0f, -30.4f, -20.6f, 0.2f, 3.0f, 5.4f, V3(0.60f, 0.62f, 0.60f), {{-25.0f, -23.0f, 4.0f, 5.0f}}, 1.6f, false);
        k.desk({-30.5f, 3.0f, -27.5f}, 0.0f, true); k.chair({-30.5f, 3.0f, -26.2f}, PI);
        k.shelf({-31.8f, 3.0f, -24.0f}, PI * 0.5f, 4.0f, 2.0f, 0.6f);
        k.crateStack({-17.0f, 3.0f, -28.0f}, 1.1f, 0.2f, 2); k.crate({-20.5f, 3.55f, -26.0f}, 1.1f, 0.5f); k.barrelStack({-14.0f, 3.0f, -27.0f}, 3, 0.4f);
        lamps.push_back({{-29.0f, 5.0f, -24.0f}, V3(1.0f, 0.82f, 0.55f)});
        k.box(MAT_WHITE, {-29.0f, 5.2f, -24.0f}, {1.4f, 0.06f, 0.3f}, emis(V3(1.0f, 0.82f, 0.55f), 3.4f), false, 1.0f);
        k.glowRect({-29.0f, 3.03f, -24.0f}, 5.0f, 4.0f, V3(0.38f, 0.28f, 0.14f));
        // ground floor stock
        k.shelf({-27.5f, 0, -29.3f}, 0, 6.0f, 2.4f, 0.7f); k.shelf({-19.0f, 0, -29.3f}, 0, 5.0f, 2.4f, 0.7f);
        k.shelf({-31.8f, 0, -13.0f}, PI * 0.5f, 5.0f, 2.4f, 0.7f);
        k.shelf({-28.0f, 0, -12.5f}, 0, 6.0f, 2.2f, 0.8f); k.shelf({-28.0f, 0, -15.5f}, 0, 6.0f, 2.2f, 0.8f);
        k.crateStack({-16.0f, 0, -12.0f}, 1.3f, 0.3f, 2); k.crate({-14.6f, 0.5f, -12.6f}, 1.0f, 0.1f);
        k.pallet({-21.0f, 0, -14.5f}, 0.2f); k.crate({-21.0f, 0.7f, -14.5f}, 1.1f, 0.2f);
        k.pallet({-24.5f, 0, -20.0f}, 1.0f); k.pallet({-18.0f, 0, -22.0f}, 0.4f);
        k.forklift({-25.0f, 0, -17.8f}, 2.4f, V3(0.78f, 0.58f, 0.12f));
        k.barrelStack({-32.0f, 0, -9.5f}, 3, 0.5f);
        k.cableSpool({-21.5f, 0, -19.5f});
        for (int i = 0; i < 2; i++) k.tube(MAT_METAL, {x0 + 0.8f, 5.0f, -12.0f - i * 8.0f}, {x1 - 0.8f, 5.0f, -12.0f - i * 8.0f}, 0.12f, V3(0.26f, 0.26f, 0.3f), false, 8);
        const Vec3 wl(0.92f, 0.95f, 1.0f);
        for (int i = 0; i < 4; i++) {          // hanging work lights: emissive panel + point light + pool on the floor
            float lx = i < 2 ? -27.0f : -17.0f, lz = (i & 1) ? -22.0f : -13.5f;
            if (i == 3) lz = -14.0f;
            lamps.push_back({{lx, 4.7f, lz}, wl});
            k.box(MAT_WHITE, {lx, 4.9f, lz}, {1.8f, 0.07f, 0.35f}, emis(wl, 3.6f), false, 1.0f);
            k.glowPool({lx, 0.04f, lz}, 5.0f, wl * 0.22f);
            k.glowCone({lx, 4.85f, lz}, 4.8f, 2.6f, wl * 0.03f);
        }
        // spill of warm light through the big south doors
        k.glowRect({-28.3f, 0.04f, z1 + 2.0f}, 3.6f, 4.6f, V3(0.10f, 0.12f, 0.15f));
        k.glowRect({-18.3f, 0.04f, z1 + 2.0f}, 3.6f, 4.6f, V3(0.10f, 0.12f, 0.15f));
        k.box(MAT_WHITE, {-22.0f, 4.9f, z1 + 0.05f}, {7.0f, 0.5f, 0.05f}, V3(0.10f, 0.20f, 0.45f), false, 1.0f);
        k.box(MAT_WHITE, {-22.0f, 4.9f, z1 + 0.09f}, {6.0f, 0.10f, 0.04f}, emis(V3(1.0f, 0.9f, 0.5f), 3.2f), false, 1.0f);
    }

    // ---------------------------------------------------------------- SIGNAL TOWER (north-east): two decks, cabin on the upper one
    {
        const Vec3 tc(0.36f, 0.40f, 0.46f), rail(0.78f, 0.62f, 0.14f);
        const float y1 = 3.2f, y2 = 6.4f;
        k.box(MAT_METAL, {26.0f, y1 - 0.1f, -29.0f}, {12.0f, 0.2f, 10.0f}, tc, true, 1.0f);              // deck 1: x 20..32, z -34..-24 (head-on approach strip before the flight-B foot at x 22.4)
        k.box(MAT_METAL, {29.5f, y2 - 0.1f, -30.0f}, {5.0f, 0.2f, 8.0f}, tc, true, 1.0f);                // deck 2: x 27..32, z -34..-26
        const float px[3] = {20.3f, 27.15f, 31.7f}, pz[2] = {-33.7f, -26.3f};
        for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) {
            float h = (i == 0) ? y1 : y2;
            k.box(MAT_METAL, {px[i], h * 0.5f, pz[j]}, {0.3f, h, 0.3f}, tc * 0.8f, true, 1.0f);
        }
        k.box(MAT_METAL, {20.3f, y1 * 0.5f, -24.3f}, {0.3f, y1, 0.3f}, tc * 0.8f, true, 1.0f);
        k.box(MAT_METAL, {31.7f, y1 * 0.5f, -24.3f}, {0.3f, y1, 0.3f}, tc * 0.8f, true, 1.0f);
        for (int s = 0; s < 3; s++) {          // cross bracing
            k.tube(MAT_METAL, {20.3f, 0.2f, -33.7f + s * 0.0f}, {27.15f, y1, -33.7f}, 0.04f, tc * 0.7f, false, 6);
            k.tube(MAT_METAL, {27.15f, 0.2f, -33.7f}, {31.7f, y2 - 0.2f, -33.7f}, 0.04f, tc * 0.7f, false, 6);
        }
        k.stairs(MAT_METAL, {27.0f, 0, -19.4f}, 3, 1.6f, y1, tc, true);                                   // flight A: ground -> deck 1 (north)
        k.stairs(MAT_METAL, {22.4f, y1, -29.0f}, 0, 1.6f, y2 - y1, tc, true);                              // flight B: deck 1 -> deck 2 (east)
        // railings: deck 1 (gap where flight A arrives), deck 2 (gap where flight B arrives)
        k.railing({20.1f, y1, -24.1f}, {26.15f, y1, -24.1f}, 1.05f, rail, true);
        k.railing({27.85f, y1, -24.1f}, {31.9f, y1, -24.1f}, 1.05f, rail, true);
        k.railing({31.9f, y1, -24.1f}, {31.9f, y1, -33.9f}, 1.05f, rail, true);
        k.railing({20.1f, y1, -24.1f}, {20.1f, y1, -33.9f}, 1.05f, rail, true);
        k.railing({26.9f, y2, -26.1f}, {31.9f, y2, -26.1f}, 1.05f, rail, true);
        k.railing({31.9f, y2, -26.1f}, {31.9f, y2, -33.9f}, 1.05f, rail, true);
        k.railing({27.1f, y2, -26.1f}, {27.1f, y2, -27.9f}, 1.05f, rail, true);
        k.railing({27.1f, y2, -30.1f}, {27.1f, y2, -33.9f}, 1.05f, rail, true);
        // signal cabin on deck 2 (windows all round, door facing the stair)
        const Vec3 cw(0.55f, 0.58f, 0.56f);
        k.wall(MAT_CONCRETE, true, -29.1f, 28.6f, 31.4f, 0.22f, y2, y2 + 2.6f, cw, {{29.6f, 31.0f, y2, y2 + 2.1f}}, 1.6f, true, trim);        // door faces the deck strip
        k.wall(MAT_CONCRETE, true, -33.0f, 28.6f, 31.4f, 0.22f, y2, y2 + 2.6f, cw, {{29.2f, 30.8f, y2 + 1.0f, y2 + 2.1f}}, 1.6f, true, trim);
        k.wall(MAT_CONCRETE, false, 28.6f, -33.0f, -29.1f, 0.22f, y2, y2 + 2.6f, cw, {{-32.0f, -30.2f, y2 + 1.0f, y2 + 2.1f}}, 1.6f, true, trim);
        k.wall(MAT_CONCRETE, false, 31.4f, -33.0f, -29.1f, 0.22f, y2, y2 + 2.6f, cw, {{-32.0f, -30.2f, y2 + 1.0f, y2 + 2.1f}}, 1.6f, true, trim);
        k.box(MAT_METAL, {30.0f, y2 + 2.7f, -31.05f}, {3.2f, 0.2f, 4.2f}, tc * 0.9f, true, 1.0f);
        // inside: console glowing green/amber
        k.box(MAT_METAL, {30.0f, y2 + 0.45f, -32.4f}, {2.2f, 0.9f, 0.7f}, V3(0.22f, 0.24f, 0.26f), true, 1.0f);
        k.box(MAT_WHITE, {30.2f, y2 + 0.95f, -32.2f}, {1.8f, 0.05f, 0.4f}, V3(0.3f, 2.4f, 0.8f), false, 1.0f);
        k.box(MAT_WHITE, {29.2f, y2 + 1.2f, -32.7f}, {0.5f, 0.35f, 0.04f}, V3(2.6f, 1.8f, 0.5f), false, 1.0f);
        lamps.push_back({{30.0f, y2 + 2.2f, -31.0f}, V3(0.6f, 1.0f, 0.7f)});
        k.glowRect({30.0f, y2 + 0.03f, -31.0f}, 2.6f, 3.6f, V3(0.08f, 0.22f, 0.12f));
        // roof mast with a red beacon
        k.tube(MAT_METAL, {30.0f, y2 + 2.8f, -30.6f}, {30.0f, y2 + 5.2f, -30.6f}, 0.05f, tc, false, 6);
        k.box(MAT_WHITE, {30.0f, y2 + 5.3f, -30.6f}, {0.28f, 0.28f, 0.28f}, V3(6.0f, 0.25f, 0.12f), false, 1.0f);
        k.glowHalo({30.0f, y2 + 5.3f, -30.6f}, 2.4f, V3(0.60f, 0.05f, 0.03f));
        // cover on the decks
        k.crate({24.0f, y1 + 0.5f, -32.0f}, 1.0f, 0.4f); k.crate({25.0f, y1 + 0.5f, -26.0f}, 1.0f, 0.2f); k.barrel({31.0f, y1, -25.0f}, 2, true);
        k.sandbagWall({29.0f, y2, -26.7f}, {31.4f, y2, -26.7f}, 3);
        // floodlight on deck 2 and warm work light on deck 1
        lamps.push_back({{25.0f, y1 + 2.3f, -29.0f}, sodium});
        k.box(MAT_WHITE, {25.0f, y1 + 2.45f, -29.0f}, {0.5f, 0.08f, 0.5f}, emis(sodium, 3.2f), false, 1.0f);
        k.glowPool({25.0f, y1 + 0.04f, -29.0f}, 4.4f, sodium * 0.30f);
        k.glowHalo({25.0f, y1 + 2.4f, -29.0f}, 0.9f, sodium * 0.45f);
    }

    // ---------------------------------------------------------------- CONTAINER STACK + TANK FARM + EAST DOCK
    {
        k.container({-1.5f, 1.3f, -31.0f}, PI * 0.5f, carCol[3]);
        k.container({-1.5f, 1.3f, -24.9f}, PI * 0.5f, carCol[0]);
        k.container({-1.5f, 3.9f, -31.0f}, PI * 0.5f, carCol[4]);
        k.ramp(MAT_METAL, {1.42f, 0, -24.9f}, {4.4f, 0, 1.8f}, 1, 2.6f, V3(0.42f, 0.44f, 0.48f));
        k.container({-1.5f, 1.3f, -18.6f}, PI * 0.5f, carCol[2]);
        // tank farm in the west yard
        k.tankV({-30.0f, 0, -2.0f}, 2.3f, 6.5f, V3(0.52f, 0.54f, 0.52f), true);
        k.tankV({-24.0f, 0, -2.0f}, 2.3f, 6.5f, V3(0.62f, 0.60f, 0.54f), true);
        k.tankV({-18.0f, 0, -2.0f}, 2.0f, 5.5f, V3(0.46f, 0.50f, 0.56f), true);
        k.pipeRun({-30.0f, 4.5f, -4.4f}, {-18.0f, 4.5f, -4.4f}, 0.18f, V3(0.55f, 0.28f, 0.12f), 4);
        k.pipeRun({-30.0f, 4.0f, -4.2f}, {-18.0f, 4.0f, -4.2f}, 0.14f, V3(0.26f, 0.30f, 0.36f), 4);
        for (float x = -30.0f; x <= -17.9f; x += 4.0f) k.box(MAT_METAL, {x, 2.0f, -4.6f}, {0.2f, 4.0f, 0.2f}, V3(0.32f, 0.34f, 0.38f), true, 1.0f);
        k.tankH({-27.0f, 0, 10.0f}, 1.3f, 6.0f, 0.0f, V3(0.44f, 0.46f, 0.44f));
        k.tankH({-27.0f, 0, 13.5f}, 1.3f, 6.0f, 0.0f, V3(0.52f, 0.50f, 0.44f));
        k.box(MAT_CONCRETE, {-24.0f, 0.4f, 3.0f}, {16.0f, 0.8f, 0.4f}, V3(0.5f, 0.52f, 0.54f), true, 1.5f);      // low bund wall (vaultable)
        k.jersey({-16.0f, 0, 9.0f}, PI * 0.5f, 3.2f); k.jersey({-12.0f, 0, 12.0f}, 0.3f, 3.2f);
        k.dumpster({-32.0f, 0, 6.0f}, PI * 0.5f, V3(0.18f, 0.28f, 0.40f));
        // east loading dock: platform 1.1 m high with a ramp, stacked pallets
        k.box(MAT_CONCRETE, {33.0f, 0.55f, -17.0f}, {3.6f, 1.1f, 18.0f}, V3(0.55f, 0.57f, 0.60f), true, 1.5f);
        k.ramp(MAT_CONCRETE, {32.9f, 0, -6.1f}, {3.2f, 0, 3.2f}, 3, 1.1f, V3(0.55f, 0.57f, 0.60f));
        k.crateStack({33.0f, 1.1f, -22.0f}, 1.2f, 0.2f, 2); k.crate({33.2f, 1.65f, -14.0f}, 1.1f, 0.4f); k.pallet({32.8f, 1.1f, -18.0f}, 0.2f);
        k.crateStack({28.0f, 0, -9.0f}, 1.3f, 0.3f, 2); k.crateStack({28.5f, 0, 14.0f}, 1.2f, 0.5f, 2); k.barrelStack({29.0f, 0, 8.0f}, 3, 0.2f);
        k.jersey({27.0f, 0, 20.0f}, 0.0f, 3.2f); k.jersey({31.0f, 0, 2.0f}, PI * 0.5f, 3.2f);
        k.sign({33.0f, 0, 28.0f}, PI, 2.4f, V3(0.1f, 0.3f, 0.6f), V3(1.5f, 1.5f, 1.5f));
    }

    // ---------------------------------------------------------------- SPAWN PLAZA (south): guard shack, chicane, vehicles
    {
        // guard shack: lit interior seen through the windows
        const float sx0 = -22.0f, sx1 = -15.0f, sz0 = 23.0f, sz1 = 27.0f, sh = 2.9f;
        Vec3 sc(0.52f, 0.55f, 0.50f);
        k.wall(MAT_CONCRETE, true, sz1, sx0, sx1, 0.25f, 0, sh, sc, {{-19.4f, -18.0f, 0, 2.2f}, {-16.6f, -15.4f, 1.0f, 2.1f}}, 1.6f, true, trim);
        k.wall(MAT_CONCRETE, true, sz0, sx0, sx1, 0.25f, 0, sh, sc, {{-20.5f, -17.0f, 1.0f, 2.1f}}, 1.6f, true, trim);
        k.wall(MAT_CONCRETE, false, sx0, sz0, sz1, 0.25f, 0, sh, sc, {{24.0f, 26.0f, 1.0f, 2.1f}}, 1.6f, true, trim);
        k.wall(MAT_CONCRETE, false, sx1, sz0, sz1, 0.25f, 0, sh, sc, {{24.3f, 25.7f, 1.0f, 2.1f}}, 1.6f, true, trim);
        k.box(MAT_CONCRETE, {(sx0 + sx1) * 0.5f, sh + 0.12f, (sz0 + sz1) * 0.5f}, {sx1 - sx0 + 0.8f, 0.24f, sz1 - sz0 + 0.8f}, trim, true, 1.5f);
        k.desk({-18.5f, 0, 24.2f}, 0.0f, true); k.chair({-18.5f, 0, 25.4f}, 0.0f);
        k.shelf({-21.6f, 0, 25.0f}, PI * 0.5f, 2.6f, 1.8f, 0.5f);
        lamps.push_back({{-18.5f, 2.5f, 25.0f}, V3(1.0f, 0.86f, 0.58f)});
        k.box(MAT_WHITE, {-18.5f, 2.7f, 25.0f}, {1.5f, 0.06f, 0.3f}, emis(V3(1.0f, 0.86f, 0.58f), 3.4f), false, 1.0f);
        k.glowRect({-18.5f, 0.05f, 28.8f}, 3.6f, 3.0f, V3(0.22f, 0.17f, 0.09f));         // light spilling out of the door
        k.glowRect({-13.2f, 0.05f, 25.0f}, 2.4f, 2.6f, V3(0.16f, 0.12f, 0.06f));
        // chicane of barriers and vehicles
        k.jersey({-9.0f, 0, 19.8f}, 0.0f, 4.0f); k.jersey({-1.5f, 0, 20.6f}, 0.0f, 3.2f); k.jersey({6.5f, 0, 19.6f}, 0.0f, 4.0f); k.jersey({14.0f, 0, 20.4f}, 0.0f, 3.2f);
        k.jersey({-27.0f, 0, 19.8f}, 0.0f, 4.0f); k.jersey({24.0f, 0, 19.8f}, 0.0f, 4.0f);
        k.car({11.0f, 0, 27.0f}, 0.3f, V3(0.28f, 0.34f, 0.46f), false, 4);                                   // flatbed truck
        k.car({-9.0f, 0, 30.5f}, -0.2f, V3(0.40f, 0.30f, 0.22f), true, 1);                                   // wrecked pickup
        k.car({25.0f, 0, 29.0f}, 1.5f, V3(0.32f, 0.36f, 0.30f), false, 3);                                    // jeep
        k.crateStack({-3.0f, 0, 22.0f}, 1.3f, 0.2f, 2); k.crateStack({3.0f, 0, 16.5f}, 1.2f, 0.4f, 1); k.crate({4.5f, 0.45f, 16.9f}, 0.9f, 0.1f);
        k.barrelStack({-12.0f, 0, 16.0f}, 3, 0.3f); k.tireStack({-24.0f, 0, 17.0f}, 4); k.tireStack({20.0f, 0, 31.0f}, 3);
        k.pallet({16.0f, 0, 17.0f}, 0.6f); k.trashBin({-14.0f, 0, 30.0f}); k.hydrant({6.0f, 0, 33.5f});
        k.sandbagWall({-6.0f, 0, 24.0f}, {-3.0f, 0, 24.0f}, 2);
        k.fireBarrel({-4.0f, 0, 30.5f}); k.fireBarrel({-29.0f, 0, 12.0f}); k.fireBarrel({28.0f, 0, -2.0f}); k.fireBarrel({-7.8f, 0, -6.0f});
        k.sign({0.0f, 0, 33.0f}, 0.0f, 2.4f, V3(0.1f, 0.3f, 0.6f), V3(1.5f, 1.5f, 1.5f));
        // a boom barrier + hazard-striped gate post
        k.box(MAT_METAL, {-3.6f, 0.6f, 33.0f}, {0.4f, 1.2f, 0.4f}, V3(0.5f, 0.5f, 0.12f), true, 1.0f);
        k.box(MAT_WHITE, {-1.4f, 1.15f, 33.0f}, {4.4f, 0.1f, 0.1f}, V3(1.1f, 1.0f, 0.9f), false, 1.0f);
        k.box(MAT_WHITE, {-3.4f, 1.15f, 33.0f}, {0.2f, 0.12f, 0.12f}, V3(4.0f, 0.2f, 0.1f), false, 1.0f);
    }

    // ---------------------------------------------------------------- lamp posts, flood masts
    lampAt(-12.0f, 32.0f); lampAt(12.0f, 32.0f); lampAt(-28.0f, 30.0f); lampAt(30.0f, 30.0f);
    lampAt(-7.0f, 14.0f); lampAt(-7.0f, -4.0f); lampAt(-5.0f, -28.0f); lampAt(4.0f, 22.0f);
    lampAt(3.2f, 4.0f); lampAt(3.2f, -16.0f); lampAt(26.5f, 12.0f, 6.2f, 6.0f); lampAt(26.5f, -10.0f);
    lampAt(-31.0f, 2.0f); lampAt(-12.0f, -33.0f); lampAt(20.0f, -34.0f, 6.2f, 5.0f);
    lampAt(34.0f, 14.0f, 6.2f, 5.0f);
    k.floodMast({-34.0f, 0, 22.0f}, 9.0f, PI * 0.5f * 0.9f, coolW);
    k.floodMast({15.5f, 0, -33.5f}, 9.0f, PI, coolW);
    k.floodMast({34.0f, 0, 33.0f}, 9.0f, -PI * 0.75f, coolW);

    // ---------------------------------------------------------------- finish
    k.finish(levelMeshes);
    k.finishGlow(glowMesh);
    // static pickups: ammo, medkits and armor in cover (supply drops and enemy drops come on top of these)
    mapPickups = {
        {{-2.0f, 0, 25.0f}, 0}, {{6.0f, 0, 31.5f}, 1}, {{-24.0f, 0, 14.0f}, 0}, {{-16.0f, 0, -20.0f}, 1},
        {{-25.0f, 3.0f, -24.0f}, 3}, {{27.5f, 3.2f, -26.0f}, 0}, {{29.5f, 6.4f, -31.5f}, 3}, {{15.5f, 0, 14.0f}, 1},
        {{33.0f, 1.1f, -12.0f}, 0}, {{-4.0f, 0, -14.0f}, 1}, {{9.0f, 3.7f, -8.0f}, 2}
    };
    Vec3 es[12];
    for (int i = 0; i < enemySpawnCount; i++) es[i] = enemySpawns[i];
    k.validate("night", playerSpawn, es, enemySpawnCount);
}
