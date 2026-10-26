#include "level_kit.h"
#include <cmath>
#include <algorithm>

// BREACH TOWER - a two-floor indoor CQB complex, 68 x 68 m.
//   3 x 3 grid of blocks split by the wall lines x,z = +-8: a central double-height ATRIUM (balcony ring on floor 2, skylight),
//   four WINGS (N/E/S/W) with a 2.8 m corridor and four small rooms each, and four CORNER blocks (server hall, open office,
//   storage, canteen) each with an enclosed STAIRWELL in its outer corner. Every room has two doors (corridor + corner block) so
//   the floor plan is full of loops. Floor 1: y = 0, floor 2: y = 4.0, roof slab: 7.6..8.0.
// Lighting: no sun (Game::noSun), dark flat ambient, fluorescent strips = emissive geometry + additive floor pools (+ a registered
// point light each; the nearest few are real lights), a blue skylight shaft in the atrium. Some strips are dead on purpose.

static inline Vec3 V3(float r, float g, float b) { return Vec3(r, g, b); }
static Vec3 emis(Vec3 c, float peak = 3.0f) { return c * (peak / std::max(0.2f, std::max(c.x, std::max(c.y, c.z)))); }

// ------------------------------------------------------------------ props

void LevelKit::fluoStrip(Vec3 c, float len, bool alongX, float floorY, bool lit, bool reg, float poolW) {
    Vec3 hs = alongX ? Vec3(len + 0.12f, 0.06f, 0.30f) : Vec3(0.30f, 0.06f, len + 0.12f);
    boxM(MAT_METAL, Mat4::translation(c + Vec3(0, 0.03f, 0)), hs, V3(0.30f, 0.32f, 0.34f), 1.0f);
    Vec3 lc(0.86f, 0.95f, 1.0f);
    boxM(MAT_WHITE, Mat4::translation(c + Vec3(0, -0.012f, 0)), alongX ? Vec3(len, 0.03f, 0.17f) : Vec3(0.17f, 0.03f, len),
         lit ? emis(lc, 3.8f) : V3(0.13f, 0.14f, 0.15f), 1.0f);
    if (!lit) return;
    glowRect(Vec3(c.x, floorY + 0.03f, c.z), alongX ? len + poolW : poolW, alongX ? poolW : len + poolW, lc * 0.22f);
    if (reg) lamps.push_back({c - Vec3(0, 0.85f, 0), lc * 0.85f});
}

void LevelKit::desk(Vec3 base, float yaw, bool monitor) {
    Mat4 m = matTY(base, yaw);
    boxM(MAT_WOOD, m * Mat4::translation(Vec3(0, 0.74f, 0)), Vec3(1.6f, 0.05f, 0.8f), V3(0.66f, 0.52f, 0.38f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(-0.76f, 0.36f, 0)), Vec3(0.04f, 0.72f, 0.74f), V3(0.30f, 0.32f, 0.34f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0.76f, 0.36f, 0)), Vec3(0.04f, 0.72f, 0.74f), V3(0.30f, 0.32f, 0.34f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.50f, -0.36f)), Vec3(1.5f, 0.40f, 0.03f), V3(0.30f, 0.32f, 0.34f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0.52f, 0.34f, 0.0f)), Vec3(0.44f, 0.60f, 0.66f), V3(0.36f, 0.38f, 0.40f), 1.0f);
    if (monitor) {
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.80f, -0.18f)), Vec3(0.12f, 0.08f, 0.10f), V3(0.10f, 0.10f, 0.11f), 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.0f, -0.19f)), Vec3(0.56f, 0.34f, 0.03f), V3(0.08f, 0.08f, 0.09f), 1.0f);
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(0, 1.0f, -0.172f)), Vec3(0.50f, 0.29f, 0.01f), emis(V3(0.30f, 0.58f, 1.0f), 2.4f), 1.0f);
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0.0f, 0.77f, 0.14f)), Vec3(0.42f, 0.015f, 0.14f), V3(0.09f, 0.09f, 0.10f), 1.0f);
    }
    tagMat = MAT_WOOD;
    colYaw(base + Vec3(0, 0.4f, 0), Vec3(1.6f, 0.8f, 0.8f), yaw);
    tagMat = -1;
}

void LevelKit::chair(Vec3 base, float yaw) {
    Mat4 m = matTY(base, yaw);
    Vec3 dk(0.12f, 0.13f, 0.15f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.46f, 0)), Vec3(0.46f, 0.07f, 0.46f), dk, 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.78f, 0.22f)), Vec3(0.44f, 0.46f, 0.06f), dk, 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.26f, 0)), Vec3(0.06f, 0.36f, 0.06f), V3(0.35f, 0.36f, 0.38f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.05f, 0)), Vec3(0.56f, 0.05f, 0.08f), V3(0.35f, 0.36f, 0.38f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 0.05f, 0)), Vec3(0.08f, 0.05f, 0.56f), V3(0.35f, 0.36f, 0.38f), 1.0f);
}

void LevelKit::serverRack(Vec3 base, float yaw) {
    Mat4 m = matTY(base, yaw);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.0f, 0)), Vec3(0.8f, 2.0f, 1.0f), V3(0.10f, 0.11f, 0.13f), 1.0f);
    boxM(MAT_METAL, m * Mat4::translation(Vec3(0, 1.0f, 0.505f)), Vec3(0.74f, 1.9f, 0.02f), V3(0.16f, 0.17f, 0.19f), 1.0f);
    for (int i = 0; i < 9; i++)         // vent slots
        boxM(MAT_METAL, m * Mat4::translation(Vec3(0.0f, 0.2f + i * 0.2f, 0.516f)), Vec3(0.58f, 0.025f, 0.01f), V3(0.04f, 0.04f, 0.05f), 1.0f);
    for (int i = 0; i < 9; i++) {
        float r = rnd();
        Vec3 c = r < 0.55f ? V3(0.2f, 2.6f, 0.5f) : (r < 0.8f ? V3(2.6f, 1.5f, 0.2f) : V3(0.3f, 0.8f, 2.8f));
        boxM(MAT_WHITE, m * Mat4::translation(Vec3(0.28f, 0.2f + i * 0.2f, 0.52f)), Vec3(0.05f, 0.025f, 0.01f), c, 1.0f);
        if (rnd() < 0.5f) boxM(MAT_WHITE, m * Mat4::translation(Vec3(0.20f, 0.2f + i * 0.2f, 0.52f)), Vec3(0.03f, 0.025f, 0.01f), V3(2.4f, 0.2f, 0.1f) * (rnd() < 0.2f ? 1.0f : 0.0f), 1.0f);
    }
    tagMat = MAT_METAL;
    colYaw(base + Vec3(0, 1.0f, 0), Vec3(0.8f, 2.0f, 1.0f), yaw);
    tagMat = -1;
}

// decorative wall vent; facing as in poster(): 0:+x 1:-x 2:+z 3:-z (the direction the grille looks)
void LevelKit::ventGrille(Vec3 c, int facing, float w, float h) {
    bool ax = facing <= 1;
    Vec3 fs = ax ? Vec3(0.05f, h, w) : Vec3(w, h, 0.05f);
    boxM(MAT_METAL, Mat4::translation(c), fs, V3(0.40f, 0.42f, 0.44f), 1.0f);
    Vec3 in = ax ? Vec3(0.06f, h - 0.1f, w - 0.1f) : Vec3(w - 0.1f, h - 0.1f, 0.06f);
    boxM(MAT_METAL, Mat4::translation(c), in, V3(0.03f, 0.03f, 0.04f), 1.0f);
    float sgn = (facing == 0 || facing == 2) ? 1.0f : -1.0f;
    int n = std::max(3, (int)(h / 0.12f));
    for (int i = 0; i < n; i++) {
        float y = c.y - h * 0.5f + 0.07f + i * ((h - 0.14f) / (n - 1));
        Vec3 off = ax ? Vec3(sgn * 0.02f, 0, 0) : Vec3(0, 0, sgn * 0.02f);
        Vec3 ss = ax ? Vec3(0.05f, 0.025f, w - 0.1f) : Vec3(w - 0.1f, 0.025f, 0.05f);
        boxM(MAT_METAL, Mat4::translation(Vec3(c.x, y, c.z) + off), ss, V3(0.36f, 0.38f, 0.40f), 1.0f);
    }
}

void LevelKit::ductRun(Vec3 a, Vec3 b, float w, float h, Vec3 color) {
    Vec3 c = (a + b) * 0.5f, d = b - a;
    bool alongX = std::fabs(d.x) > std::fabs(d.z);
    float len = alongX ? std::fabs(d.x) : std::fabs(d.z);
    boxM(MAT_METAL, Mat4::translation(c), alongX ? Vec3(len, h, w) : Vec3(w, h, len), color, 1.5f);
    for (float t = 0.6f; t < len - 0.3f; t += 2.4f) {          // flanged joints
        Vec3 p = alongX ? Vec3(std::min(a.x, b.x) + t, c.y, c.z) : Vec3(c.x, c.y, std::min(a.z, b.z) + t);
        boxM(MAT_METAL, Mat4::translation(p), alongX ? Vec3(0.08f, h + 0.06f, w + 0.06f) : Vec3(w + 0.06f, h + 0.06f, 0.08f), color * 0.7f, 1.0f);
    }
}

void LevelKit::plantPot(Vec3 base, float s) {
    lathe(MAT_CONCRETE, Mat4::translation(base), {LP(0, 0, true), LP(0.22f * s, 0, true, 0.6f), LP(0.30f * s, 0.40f * s), LP(0.32f * s, 0.45f * s, true), LP(0.26f * s, 0.45f * s, true, 0.5f), LP(0, 0.42f * s, true, 0.4f)},
          12, V3(0.55f, 0.52f, 0.48f), 1.0f);
    ellipsoid(MAT_GROUND, Mat4::translation(base + Vec3(0, 0.45f * s + 0.55f * s, 0)), Vec3(0.50f * s, 0.62f * s, 0.50f * s), V3(0.22f, 0.46f, 0.20f), 10, 7, 0.35f, (unsigned)(base.x * 31 + base.z * 17), 1.0f);
    col.push_back({base - Vec3(0.3f * s, 0, 0.3f * s), base + Vec3(0.3f * s, 0.9f * s, 0.3f * s)});
    col.back().mat = MAT_CONCRETE;
}

void LevelKit::column(Vec3 base, float h, float w, Vec3 color) {
    box(MAT_CONCRETE, base + Vec3(0, h * 0.5f, 0), Vec3(w, h, w), color, true, 2.0f);
    boxM(MAT_CONCRETE, Mat4::translation(base + Vec3(0, 0.12f, 0)), Vec3(w + 0.14f, 0.24f, w + 0.14f), color * 0.8f, 1.0f);
    boxM(MAT_CONCRETE, Mat4::translation(base + Vec3(0, h - 0.1f, 0)), Vec3(w + 0.14f, 0.2f, w + 0.14f), color * 0.8f, 1.0f);
}

// slab (floor/ceiling) with rectangular holes: cuts the area into a grid at the hole edges and emits one collider box per row run
void LevelKit::slabWithHoles(int mat, float x0, float x1, float z0, float z1, float yTop, float thick, const std::vector<Vec4>& holes, Vec3 color, float uv) {
    std::vector<float> xs = {x0, x1}, zs = {z0, z1};
    for (auto& h : holes) {
        xs.push_back(clampf(h.x, x0, x1)); xs.push_back(clampf(h.z, x0, x1));
        zs.push_back(clampf(h.y, z0, z1)); zs.push_back(clampf(h.w, z0, z1));
    }
    std::sort(xs.begin(), xs.end()); xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
    std::sort(zs.begin(), zs.end()); zs.erase(std::unique(zs.begin(), zs.end()), zs.end());
    auto isHole = [&](float cx, float cz) {
        for (auto& h : holes) if (cx > h.x && cx < h.z && cz > h.y && cz < h.w) return true;
        return false;
    };
    for (size_t iz = 0; iz + 1 < zs.size(); iz++) {
        float cz = (zs[iz] + zs[iz + 1]) * 0.5f;
        size_t ix = 0;
        while (ix + 1 < xs.size()) {
            if (isHole((xs[ix] + xs[ix + 1]) * 0.5f, cz)) { ix++; continue; }
            size_t jx = ix;
            while (jx + 1 < xs.size() && !isHole((xs[jx] + xs[jx + 1]) * 0.5f, cz)) jx++;
            float ax = xs[ix], bx = xs[jx];
            if (bx - ax > 0.01f && zs[iz + 1] - zs[iz] > 0.01f)
                box(mat, Vec3((ax + bx) * 0.5f, yTop - thick * 0.5f, cz), Vec3(bx - ax, thick, zs[iz + 1] - zs[iz]), color, true, uv);
            ix = jx;
        }
    }
}

// ------------------------------------------------------------------ the map

void Game::buildLevelTower() {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0xB4EAC4u;

    const float FH = 3.6f, F2 = 4.0f;                       // clear height per floor; floor-2 level
    const float E = 33.4f;                                  // inner face of the outer wall
    const Vec3 wallA(1.00f, 1.00f, 1.02f), wallB(0.86f, 0.93f, 1.00f), wallC(1.02f, 0.92f, 0.80f), wallD(0.80f, 0.95f, 0.88f), trimC(0.30f, 0.32f, 0.35f);
    const Vec3 steel(0.34f, 0.37f, 0.42f);
    auto litChance = [&](unsigned s) { return hashf(s * 2654435761u + 77u) > 0.17f; };      // ~1 in 6 strips is dead

    // ---------------------------------------------------------------- shell: outer walls, floor slab with holes, roof slab with skylight
    {
        const float T = 0.6f, o = E + T * 0.5f, hgt = F2 + FH + 0.4f;
        k.box(MAT_CONCRETE, {0, hgt * 0.5f, -o}, {2 * E + 2 * T, hgt, T}, V3(0.80f, 0.82f, 0.86f), true, 3.0f);
        k.box(MAT_CONCRETE, {0, hgt * 0.5f, o}, {2 * E + 2 * T, hgt, T}, V3(0.80f, 0.82f, 0.86f), true, 3.0f);
        k.box(MAT_CONCRETE, {-o, hgt * 0.5f, 0}, {T, hgt, 2 * E}, V3(0.80f, 0.82f, 0.86f), true, 3.0f);
        k.box(MAT_CONCRETE, {o, hgt * 0.5f, 0}, {T, hgt, 2 * E}, V3(0.80f, 0.82f, 0.86f), true, 3.0f);
        // ground slab (visual only: y = 0 is the implicit ground) and the surface zones for footstep sounds
        k.box(MAT_CONCRETE, {0, -0.5f, 0}, {2 * E + 2 * T + 12.0f, 1.0f, 2 * E + 2 * T + 12.0f}, V3(0.40f, 0.42f, 0.45f), false, 6.0f);
        k.plane(MAT_CONCRETE, {0, 0, 0}, 2 * E, 2 * E, V3(0.78f, 0.80f, 0.84f), 3.0f, 0.004f);
        // floor 2 slab: holes = atrium void and the four stairwells
        std::vector<Vec4> holes = {Vec4(-5.0f, -5.0f, 5.0f, 5.0f)};
        holes.push_back(Vec4(29.4f, -30.88f, 32.0f, -24.0f));   holes.push_back(Vec4(-32.0f, -30.88f, -29.4f, -24.0f));      // exactly the stair footprints
        holes.push_back(Vec4(29.4f, 24.0f, 32.0f, 30.88f));     holes.push_back(Vec4(-32.0f, 24.0f, -29.4f, 30.88f));
        k.slabWithHoles(MAT_CONCRETE, -E, E, -E, E, F2, 0.4f, holes, V3(0.80f, 0.82f, 0.86f), 3.0f);
        // roof slab: skylight hole over the atrium
        k.slabWithHoles(MAT_CONCRETE, -E, E, -E, E, F2 + FH + 0.4f, 0.4f, {Vec4(-4.0f, -4.0f, 4.0f, 4.0f)}, V3(0.72f, 0.74f, 0.78f), 3.0f);
    }

    // ---------------------------------------------------------------- wall helpers
    auto rotp = [](int w, float x, float z) { for (int i = 0; i < w; i++) { float nx = -z, nz = x; x = nx; z = nz; } return Vec2(x, z); };
    // wall in a wing's local frame (north wing, rotated by w quarter turns): lAlongX = runs along local x at local z=fixed
    auto wallW = [&](int w, bool lAlongX, float fixed, float from, float to, float thick, float y0, Vec3 color, std::vector<Opening> ops) {
        Vec2 A = lAlongX ? rotp(w, from, fixed) : rotp(w, fixed, from);
        Vec2 B = lAlongX ? rotp(w, to, fixed) : rotp(w, fixed, to);
        bool wx = std::fabs(A.x - B.x) > std::fabs(A.y - B.y);
        float wfix = wx ? A.y : A.x;
        float wf = wx ? std::min(A.x, B.x) : std::min(A.y, B.y), wt = wx ? std::max(A.x, B.x) : std::max(A.y, B.y);
        std::vector<Opening> wo;
        for (auto& o : ops) {
            Vec2 oa = lAlongX ? rotp(w, o.a, fixed) : rotp(w, fixed, o.a);
            Vec2 ob = lAlongX ? rotp(w, o.b, fixed) : rotp(w, fixed, o.b);
            float a = wx ? oa.x : oa.y, b = wx ? ob.x : ob.y;
            wo.push_back({std::min(a, b), std::max(a, b), o.y0, o.y1});
        }
        k.wall(MAT_CONCRETE, wx, wfix, wf, wt, thick, y0, y0 + FH, color, wo, 2.4f, true, trimC);
    };
    auto door = [&](float c, float y0, float w = 1.8f) { return Opening{c - w * 0.5f, c + w * 0.5f, y0, y0 + 2.35f}; };
    auto arch = [&](float c, float y0, float w = 2.8f) { return Opening{c - w * 0.5f, c + w * 0.5f, y0, y0 + 2.9f}; };

    // ---------------------------------------------------------------- both floors: block lines, wing partitions, rooms, lights
    for (int fl = 0; fl < 2; fl++) {
        const float y0 = fl ? F2 : 0.0f;
        const float cy = y0 + FH - 0.12f;                    // ceiling fixture height
        // the four block lines (x,z = +-8): rotated copies of the north line z=-8 (doors at -27,-14 | arch 0 | 14,27 along it)
        for (int w = 0; w < 4; w++) {
            wallW(w, true, -8.0f, -E, E, 0.3f, y0, wallA, {door(-27.0f, y0), door(-14.0f, y0), arch(0.0f, y0), door(14.0f, y0), door(27.0f, y0)});
            // wing: corridor partitions (x = +-1.5) with a door per room, room dividers, room contents
            wallW(w, false, -1.5f, -E, -8.0f, 0.2f, y0, wallB, {door(-27.0f, y0), door(-14.0f, y0)});
            wallW(w, false, 1.5f, -E, -8.0f, 0.2f, y0, wallB, {door(-27.0f, y0), door(-14.0f, y0)});
            wallW(w, true, -20.7f, -7.9f, -1.6f, 0.2f, y0, wallC, {});
            wallW(w, true, -20.7f, 1.6f, 7.9f, 0.2f, y0, wallC, {});
            // corridor ceiling fixtures + floor planes
            for (int i = 0; i < 4; i++) {
                float lz = -30.5f + i * 6.4f;
                Vec2 p = rotp(w, 0.0f, lz);
                bool on = litChance((unsigned)(fl * 400 + w * 40 + i));
                k.fluoStrip({p.x, cy, p.y}, 2.4f, (w & 1) != 0, y0, on, true, 2.5f);
            }
            for (int s = -1; s <= 1; s += 2) for (int r = 0; r < 2; r++) {         // the four rooms of the wing
                float lx = s * 4.75f, lz = r == 0 ? -27.1f : -14.4f;
                Vec2 p = rotp(w, lx, lz);
                unsigned seed = (unsigned)(fl * 800 + w * 80 + (s > 0) * 8 + r * 2 + 3);
                bool on = litChance(seed);
                k.fluoStrip({p.x, cy, p.y}, 3.0f, (w & 1) == 0 ? false : true, y0, on, true, 3.6f);
                // wood floor + contents by room type
                k.plane(MAT_WOOD, Vec3(p.x, 0, p.y), (w & 1) ? 12.5f : 6.2f, (w & 1) ? 6.2f : 12.5f, V3(0.72f, 0.66f, 0.60f), 2.0f, y0 + 0.014f);
                int type = (int)(hashf(seed * 7u + 11u) * 3.0f) % 3;
                auto L = [&](float ax, float az) { return rotp(w, lx + ax * s, lz + az); };
                auto rotYaw = [&](float yw) { return yw - w * PI * 0.5f; };
                if (type == 0) {                      // office: two desks at the ends of the room (the door axis stays free), chairs, filing shelf
                    Vec2 d1 = L(0.0f, -4.4f), d2 = L(0.0f, 4.6f), c1 = L(0.0f, -3.3f), c2 = L(0.0f, 3.5f), f1 = L(-2.4f * 0.0f + 2.5f, -5.6f);
                    k.desk({d1.x, y0, d1.y}, rotYaw(0.0f), true); k.chair({c1.x, y0, c1.y}, rotYaw(0.0f));
                    k.desk({d2.x, y0, d2.y}, rotYaw(PI), true); k.chair({c2.x, y0, c2.y}, rotYaw(PI));
                    k.box(MAT_METAL, {f1.x, y0 + 0.65f, f1.y}, Vec3(0.6f, 1.3f, 0.6f), V3(0.36f, 0.38f, 0.40f), true, 1.0f);
                } else if (type == 1) {               // meeting room: long table + chairs, whiteboard on a wall away from the doors
                    Vec2 t = L(0.0f, 0.0f);
                    k.box(MAT_WOOD, {t.x, y0 + 0.37f, t.y}, (w & 1) ? Vec3(4.4f, 0.74f, 1.4f) : Vec3(1.4f, 0.74f, 4.4f), V3(0.58f, 0.44f, 0.32f), true, 1.5f);
                    for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j++) {
                        Vec2 cc = L(i * 1.15f, j * 1.4f);
                        k.chair({cc.x, y0, cc.y}, rotYaw(i > 0 ? -PI * 0.5f : PI * 0.5f));
                    }
                    Vec2 wb = L(2.95f, 3.4f);
                    k.boxM(MAT_WHITE, Mat4::translation(Vec3(wb.x, y0 + 1.5f, wb.y)), (w & 1) ? Vec3(2.4f, 1.1f, 0.04f) : Vec3(0.04f, 1.1f, 2.4f), V3(0.95f, 0.95f, 0.93f), 1.0f);
                } else {                              // storage: shelves at both ends, crates in the corners
                    Vec2 a = L(0.0f, -5.2f), b = L(0.0f, 5.4f), c = L(2.2f * 0.0f - 2.2f, -3.3f), d = L(2.1f, 3.6f);
                    k.shelf({a.x, y0, a.y}, rotYaw(0.0f), 3.6f, 2.2f, 0.6f);
                    k.shelf({b.x, y0, b.y}, rotYaw(0.0f), 3.6f, 2.2f, 0.6f);
                    k.crateStack({c.x, y0, c.y}, 1.1f, 0.3f, 2); k.crate({d.x, y0 + 0.5f, d.y}, 1.0f, 0.2f);
                }
            }
            // ductwork over the corridor, wall vents, exit sign at the corridor end
            {
                Vec2 a = rotp(w, 0.8f, -32.0f), b = rotp(w, 0.8f, -10.0f);
                k.ductRun({a.x, y0 + FH - 0.42f, a.y}, {b.x, y0 + FH - 0.42f, b.y}, 0.7f, 0.34f, V3(0.46f, 0.48f, 0.50f));
                Vec2 e = rotp(w, 0.0f, -E + 0.04f);
                int fcg = (w == 0) ? 2 : (w == 1) ? 1 : (w == 2) ? 3 : 0;          // corridor end wall faces back into the corridor
                k.ventGrille({e.x + ((w == 1) ? -0.0f : 0.0f), y0 + 2.5f, e.y}, fcg, 0.9f, 0.5f);
                k.boxM(MAT_WHITE, Mat4::translation(Vec3(e.x, y0 + 2.9f, e.y)), (w & 1) ? Vec3(0.05f, 0.22f, 0.7f) : Vec3(0.7f, 0.22f, 0.05f), V3(0.2f, 3.0f, 0.5f), 1.0f);   // EXIT
                Vec2 v1 = rotp(w, -1.36f, -16.0f), v2 = rotp(w, 1.36f, -24.0f);
                k.ventGrille({v1.x, y0 + 0.5f, v1.y}, (w == 0) ? 0 : (w == 1) ? 2 : (w == 2) ? 1 : 3, 0.7f, 0.5f);
                k.ventGrille({v2.x, y0 + 0.5f, v2.y}, (w == 0) ? 1 : (w == 1) ? 3 : (w == 2) ? 0 : 2, 0.7f, 0.5f);
            }
        }
        // stairwells at the four outer corners (walls here; stairs below)
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
            float xc = sx * 30.7f;
            // wall across the foot side (door on floor 1, solid above the hole on floor 2) and the inner side wall (door to the landing on floor 2)
            k.wall(MAT_CONCRETE, true, sz * 24.0f, sx > 0 ? 28.0f : -E, sx > 0 ? E : -28.0f, 0.3f, y0, y0 + FH, wallD,
                   fl == 0 ? std::vector<Opening>{Opening{xc - 0.9f, xc + 0.9f, 0.0f, 2.35f}} : std::vector<Opening>{}, 2.4f, true, trimC);
            float zl0 = sz < 0 ? -E : 24.0f, zl1 = sz < 0 ? -24.0f : E;
            float dz = sz * 32.2f;
            k.wall(MAT_CONCRETE, false, sx * 28.0f, zl0, zl1, 0.3f, y0, y0 + FH, wallD,
                   fl == 1 ? std::vector<Opening>{Opening{dz - 0.9f, dz + 0.9f, y0, y0 + 2.35f}} : std::vector<Opening>{}, 2.4f, true, trimC);
            k.fluoStrip({xc, cy, sz * 28.6f}, 2.0f, false, y0, litChance((unsigned)(fl * 90 + (sx > 0) * 3 + (sz > 0) * 5 + 600)), true, 2.2f);
        }
    }
    // stairs: foot 1 m inside the door wall, ascending towards the outer wall; railing on the open landing edge above
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        k.stairs(MAT_CONCRETE, {sx * 30.7f, 0, sz * 25.0f}, sz < 0 ? 3 : 2, 2.6f, F2, V3(0.46f, 0.48f, 0.52f), true);
        // solid blocks beside the flight (no dead-end closets under the slab) and railings along the open stair sides on floor 2
        for (int side = -1; side <= 1; side += 2) {
            float bx0 = side < 0 ? 28.0f : 32.0f, bx1 = side < 0 ? 29.4f : E;
            k.box(MAT_CONCRETE, {sx * (bx0 + bx1) * 0.5f, 1.8f, sz * 27.44f}, {bx1 - bx0, 3.6f, 6.88f}, V3(0.80f, 0.95f, 0.88f), true, 2.0f);
            float rx = sx * (side < 0 ? 29.34f : 32.06f);
            k.railing({rx, F2, sz * 30.5f}, {rx, F2, sz * 24.2f}, 1.05f, V3(0.78f, 0.62f, 0.14f), true);
        }
        k.glowRect({sx * 30.7f, F2 + 0.03f, sz * 32.2f}, 3.4f, 2.0f, V3(0.05f, 0.09f, 0.06f));
    }

    // ---------------------------------------------------------------- ATRIUM: columns, balcony railing, skylight shaft, floor pools
    {
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) k.column({sx * 6.5f, 0, sz * 6.5f}, F2 + FH, 0.7f, V3(0.54f, 0.56f, 0.60f));
        const Vec3 rl(0.78f, 0.62f, 0.14f);
        k.railing({-5.0f, F2, -5.0f}, {5.0f, F2, -5.0f}, 1.05f, rl, true); k.railing({5.0f, F2, -5.0f}, {5.0f, F2, 5.0f}, 1.05f, rl, true);
        k.railing({5.0f, F2, 5.0f}, {-5.0f, F2, 5.0f}, 1.05f, rl, true);   k.railing({-5.0f, F2, 5.0f}, {-5.0f, F2, -5.0f}, 1.05f, rl, true);
        // skylight: bluish emissive glass in the roof hole, a light shaft and a pool on the atrium floor
        k.box(MAT_WHITE, {0, F2 + FH + 0.30f, 0}, {8.0f, 0.06f, 8.0f}, V3(0.30f, 0.50f, 1.05f) * 1.5f, false, 1.0f);
        for (int i = -1; i <= 1; i++) { k.box(MAT_METAL, {i * 2.7f, F2 + FH + 0.26f, 0}, {0.14f, 0.1f, 8.0f}, V3(0.15f, 0.16f, 0.18f), false, 1.0f); k.box(MAT_METAL, {0, F2 + FH + 0.26f, i * 2.7f}, {8.0f, 0.1f, 0.14f}, V3(0.15f, 0.16f, 0.18f), false, 1.0f); }
        k.glowShaft({0, F2 + FH + 0.2f, 0}, {0, 0.05f, 0}, 3.9f, 5.6f, V3(0.010f, 0.018f, 0.036f), 16);
        k.glowPool({0, 0.04f, 0}, 8.0f, V3(0.085f, 0.115f, 0.170f), 24);
        lamps.push_back({{0, F2 + FH - 0.5f, 0}, V3(0.45f, 0.62f, 1.0f)});
        lamps.push_back({{0, 2.0f, 0}, V3(0.40f, 0.55f, 0.95f)});
        lamps.push_back({{0, 2.6f, 4.0f}, V3(0.9f, 0.85f, 0.7f)}); lamps.push_back({{0, 2.6f, -4.0f}, V3(0.9f, 0.85f, 0.7f)});
        // pendant lamps over the balcony corners
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
            Vec3 pc(sx * 6.5f, F2 + FH - 1.6f, sz * 3.0f);
            k.tube(MAT_METAL, pc + Vec3(0, 0.12f, 0), Vec3(pc.x, F2 + FH, pc.z), 0.015f, V3(0.12f, 0.12f, 0.13f), false, 5);
            k.box(MAT_WHITE, pc, {0.9f, 0.08f, 0.9f}, emis(V3(0.95f, 0.88f, 0.70f), 3.4f), false, 1.0f);
            lamps.push_back({pc - Vec3(0, 0.2f, 0), V3(0.95f, 0.85f, 0.62f)});
            k.glowPool({pc.x, F2 + 0.04f, pc.z}, 3.4f, V3(0.17f, 0.14f, 0.09f));
            k.glowPool({pc.x, 0.04f, pc.z}, 5.0f, V3(0.22f, 0.18f, 0.11f));
            k.glowHalo(pc, 0.8f, V3(0.4f, 0.34f, 0.22f));
        }
        // ground floor furniture: reception desk, benches, planters, wall screens
        k.box(MAT_WOOD, {0, 0.55f, 6.0f}, {4.4f, 1.1f, 0.8f}, V3(0.48f, 0.36f, 0.26f), true, 1.2f);
        k.box(MAT_METAL, {0, 1.12f, 6.0f}, {4.5f, 0.05f, 0.9f}, V3(0.22f, 0.23f, 0.25f), false, 1.0f);
        for (int s = -1; s <= 1; s += 2) {
            k.box(MAT_WOOD, {s * 3.6f, 0.25f, 0}, {0.6f, 0.5f, 2.6f}, V3(0.34f, 0.28f, 0.22f), true, 1.0f);
            k.plantPot({s * 3.4f, 0, 3.4f}, 1.2f); k.plantPot({s * 3.4f, 0, -3.4f}, 1.2f);
        }
        for (int s2 = -1; s2 <= 1; s2 += 2) {          // wall info boards: dark bezel + glowing text lines
            k.boxM(MAT_METAL, Mat4::translation(Vec3(s2 * 4.6f, 2.2f, -7.77f)), Vec3(2.7f, 1.3f, 0.05f), V3(0.07f, 0.07f, 0.08f), 1.0f);
            for (int li = 0; li < 5; li++)
                k.boxM(MAT_WHITE, Mat4::translation(Vec3(s2 * 4.6f - 0.3f + (li % 2) * 0.2f, 2.65f - li * 0.22f, -7.74f)), Vec3(1.4f - (li % 3) * 0.3f, 0.07f, 0.01f), emis(V3(0.35f, 0.65f, 1.0f), 2.2f), 1.0f);
        }
        k.boxM(MAT_WHITE, Mat4::translation(Vec3(-7.78f, 2.2f, -3.5f)), Vec3(0.04f, 0.9f, 1.8f), emis(V3(1.0f, 0.55f, 0.20f), 1.6f), 1.0f);
        // upper balcony: couches along the walls, a plant
        k.box(MAT_WOOD, {-6.6f, F2 + 0.25f, 3.5f}, {0.7f, 0.5f, 2.4f}, V3(0.34f, 0.28f, 0.22f), true, 1.0f);
        k.box(MAT_WOOD, {6.6f, F2 + 0.25f, -3.5f}, {0.7f, 0.5f, 2.4f}, V3(0.34f, 0.28f, 0.22f), true, 1.0f);
        k.plantPot({-6.6f, F2, -6.6f}, 1.0f);
    }

    // ---------------------------------------------------------------- CORNER BLOCKS (floor 1; floor 2 gets lighter dressing)
    {
        // NE: SERVER HALL - rows of racks, metal raised floor
        k.plane(MAT_METAL, {18.0f, 0, -20.0f}, 19.0f, 24.0f, V3(0.55f, 0.58f, 0.62f), 2.0f, 0.016f);
        for (int row = 0; row < 3; row++) {
            float x = 13.0f + row * 4.6f;
            for (int seg = 0; seg < 2; seg++) {
                float zs = seg == 0 ? -31.0f : -19.0f, ze = seg == 0 ? -23.5f : -11.5f;
                for (float z = zs; z <= ze; z += 1.02f) k.serverRack({x, 0, z}, row & 1 ? -PI * 0.5f : PI * 0.5f);
            }
        }
        k.serverRack({26.5f, 0, -12.5f}, PI); k.serverRack({25.4f, 0, -12.5f}, PI); k.serverRack({24.3f, 0, -12.5f}, PI);
        k.desk({26.0f, 0, -17.0f}, PI * 0.5f, true); k.chair({27.2f, 0, -17.0f}, -PI * 0.5f);
        k.ductRun({9.0f, FH - 0.4f, -17.0f}, {27.5f, FH - 0.4f, -17.0f}, 0.9f, 0.4f, V3(0.46f, 0.48f, 0.5f));
        for (int i = 0; i < 6; i++) k.fluoStrip({12.0f + (i % 3) * 5.0f, FH - 0.12f, i < 3 ? -27.0f : -15.0f}, 3.0f, true, 0.0f, i != 4, true, 3.4f);
        // NW: OPEN OFFICE - desk islands, low dividers, plants
        k.plane(MAT_WOOD, {-18.0f, 0, -20.0f}, 19.0f, 24.0f, V3(0.60f, 0.62f, 0.66f), 3.0f, 0.016f);
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) {
            float x = -26.0f + c * 6.6f, z = -29.0f + r * 6.8f;
            if (c == 0 && r == 0) continue;
            k.desk({x, 0, z}, 0.0f, true); k.chair({x, 0, z + 0.95f}, 0.0f);
            k.desk({x, 0, z + 2.8f}, PI, true); k.chair({x, 0, z + 1.85f}, PI);
        }
        k.plantPot({-10.5f, 0, -10.5f}, 1.3f); k.plantPot({-10.5f, 0, -30.0f}, 1.1f); k.plantPot({-26.0f, 0, -10.2f}, 1.0f);
        for (int i = 0; i < 6; i++) k.fluoStrip({-26.0f + (i % 3) * 7.0f, FH - 0.12f, i < 3 ? -26.5f : -14.0f}, 3.2f, true, 0.0f, i != 2, true, 3.4f);
        // SW: STORAGE - shelf lanes, crate stacks, a forklift
        k.plane(MAT_CONCRETE, {-18.0f, 0, 20.0f}, 19.0f, 24.0f, V3(0.52f, 0.54f, 0.57f), 3.0f, 0.016f);
        for (int r = 0; r < 3; r++) { k.shelf({-15.0f, 0, 12.0f + r * 6.5f}, 0.0f, 7.0f, 2.4f, 0.8f); k.shelf({-23.0f, 0, 12.0f + r * 6.5f}, 0.0f, 6.0f, 2.4f, 0.8f); }
        k.crateStack({-10.5f, 0, 31.0f}, 1.4f, 0.2f, 2); k.crateStack({-12.0f, 0, 29.5f}, 1.2f, 0.5f, 1); k.pallet({-27.0f, 0, 14.0f}, 0.3f); k.crate({-27.0f, 0.7f, 14.0f}, 1.1f, 0.4f);
        k.forklift({-18.5f, 0, 31.0f}, PI * 0.5f, V3(0.78f, 0.58f, 0.12f));
        k.barrelStack({-12.0f, 0, 10.5f}, 3, 0.3f);
        for (int i = 0; i < 6; i++) k.fluoStrip({-26.0f + (i % 3) * 7.0f, FH - 0.12f, i < 3 ? 13.5f : 26.0f}, 3.2f, true, 0.0f, i != 1, true, 3.4f);
        // SE: CANTEEN - tables with chairs, counter, vending machines (glowing fronts)
        k.plane(MAT_WOOD, {18.0f, 0, 20.0f}, 19.0f, 24.0f, V3(0.74f, 0.70f, 0.64f), 2.0f, 0.016f);
        for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++) {
            float x = 13.0f + c * 5.6f, z = 15.0f + r * 6.0f;
            k.box(MAT_WOOD, {x, 0.37f, z}, {2.2f, 0.74f, 1.0f}, V3(0.62f, 0.50f, 0.36f), true, 1.2f);
            k.chair({x - 0.7f, 0, z - 0.95f}, 0.0f); k.chair({x + 0.7f, 0, z - 0.95f}, 0.0f); k.chair({x - 0.7f, 0, z + 0.95f}, PI); k.chair({x + 0.7f, 0, z + 0.95f}, PI);
        }
        k.box(MAT_METAL, {26.5f, 0.55f, 14.0f}, {0.8f, 1.1f, 6.0f}, V3(0.42f, 0.44f, 0.46f), true, 1.0f);
        k.box(MAT_WOOD, {26.5f, 1.12f, 14.0f}, {0.95f, 0.06f, 6.1f}, V3(0.46f, 0.36f, 0.26f), false, 1.0f);
        for (int i = 0; i < 2; i++) {
            float z = 29.5f - i * 1.4f;
            k.box(MAT_METAL, {12.0f, 1.0f, z}, {0.9f, 2.0f, 1.1f}, V3(0.30f, 0.12f, 0.12f), true, 1.0f);
            k.boxM(MAT_WHITE, Mat4::translation(Vec3(12.47f, 1.15f, z)), Vec3(0.03f, 1.3f, 0.8f), emis(i ? V3(0.9f, 1.2f, 2.0f) : V3(2.0f, 1.0f, 0.5f), 2.6f), 1.0f);
            k.glowRect({13.6f, 0.04f, z}, 2.6f, 2.0f, i ? V3(0.05f, 0.08f, 0.14f) : V3(0.14f, 0.08f, 0.04f));
            lamps.push_back({{12.9f, 1.4f, z}, i ? V3(0.55f, 0.75f, 1.0f) : V3(1.0f, 0.6f, 0.3f)});
        }
        k.plantPot({10.5f, 0, 10.5f}, 1.3f); k.plantPot({26.0f, 0, 10.5f}, 1.1f);
        for (int i = 0; i < 6; i++) k.fluoStrip({12.0f + (i % 3) * 6.0f, FH - 0.12f, i < 3 ? 14.5f : 25.0f}, 3.2f, true, 0.0f, i != 5, true, 3.4f);

        // floor 2 corner blocks: partitions and desks / storage so the upper level has cover too
        for (int b = 0; b < 4; b++) {
            float bx = (b & 1) ? 1.0f : -1.0f, bz = (b & 2) ? 1.0f : -1.0f;
            for (int i = 0; i < 4; i++) {
                float x = bx * (13.0f + (i % 2) * 7.5f), z = bz * (13.0f + (i / 2) * 7.5f);
                if (b == 0 || b == 3) { k.desk({x, F2, z}, 0.0f, true); k.chair({x, F2, z + 1.0f}, PI); }
                else { k.crateStack({x, F2, z}, 1.3f, 0.3f + i, 2); k.crate({x + 1.7f, F2 + 0.5f, z - 0.6f}, 1.0f, 0.6f); }
            }
            k.box(MAT_WHITE, {bx * 16.75f, F2 + 0.65f, bz * 16.75f}, {0.08f, 1.3f, 4.0f}, V3(0.62f, 0.66f, 0.72f), true, 1.0f);
            k.box(MAT_WHITE, {bx * 16.75f, F2 + 0.65f, bz * 16.75f}, {4.0f, 1.3f, 0.08f}, V3(0.62f, 0.66f, 0.72f), true, 1.0f);
            for (int i = 0; i < 4; i++) k.fluoStrip({bx * (13.0f + (i % 2) * 8.0f), F2 + FH - 0.12f, bz * (13.0f + (i / 2) * 8.0f)}, 3.2f, true, F2, litChance((unsigned)(b * 11 + i + 900)), true, 3.4f);
            k.plane(b == 0 || b == 3 ? MAT_WOOD : MAT_CONCRETE, {bx * 18.0f, 0, bz * 20.0f}, 19.0f, 24.0f, V3(0.62f, 0.62f, 0.66f), 3.0f, F2 + 0.016f);
        }
    }

    // ---------------------------------------------------------------- finish
    k.finish(levelMeshes);
    k.finishGlow(glowMesh);
    mapPickups = {
        {{-3.0f, 0, 2.0f}, 0}, {{4.0f, 0, -3.0f}, 1}, {{-14.0f, 0, -14.0f}, 0}, {{19.0f, 0, 17.0f}, 1}, {{-22.0f, 0, 23.0f}, 3},
        {{25.0f, 0, -28.0f}, 3}, {{0, 0, -22.0f}, 0}, {{0, 0, 22.0f}, 1}, {{-22.0f, 0, 0}, 0}, {{22.0f, 0, 0}, 1},
        {{6.7f, F2, 4.5f}, 2}, {{-6.7f, F2, -4.5f}, 0}, {{0, F2, -22.0f}, 1}, {{0, F2, 22.0f}, 3}
    };
    Vec3 es[12];
    for (int i = 0; i < enemySpawnCount; i++) es[i] = enemySpawns[i];
    k.validate("tower", playerSpawn, es, enemySpawnCount);
}
