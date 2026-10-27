// ASHFORD JUNCTION (key "standoff") - 90 x 70 m rural town: main road, two-storey store / house, graveyard lane, backyard shortcut.
// Layout reference: COD-inspired medium urban map "Standoff" (structure only: main road, north + south building blocks, graveyard flank,
// backyard shortcut, central landmark). Original geometry, names, colours and signage. All dimensions are BREACH estimates.
//
// Coordinates: x east, z south, y up. Playable bounds x [-45, 45], z [-35, 35]; perimeter wall inner face 1 m outside.
// The layout is point-symmetric (ROT180) about the centre: the west half is authored once, the east half is a rotated copy
// (so spawn-to-objective travel times are identical). The copy differs in colour / props / use:
//     west half            east half (rotated copy)
//     NW General Store     SE Diner
//     SW Corner House      NE Hostel
//     SW graveyard + chapel  NE orchard + barn
//     NW lumber yard       SE lumber yard (copy)
// Road: east-west, 11 m wide, jogs by 3 m at the central plaza (west half z -7..4, east half z -4..7). Central landmark: a water tower
// on four legs over the plaza (domination point B beneath it) with a wrecked bus and billboard breaking the road sightlines.
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <algorithm>
#define private public
#include "level_kit.h"
#undef private
#include "mapdef.h"
#include "pvp.h"

namespace {
typedef Vec3 V3;
const float PI_ = 3.14159265f;

// palette (late-day neutral)
const V3 brickR(0.58f, 0.29f, 0.22f), brickF(0.66f, 0.48f, 0.38f), stucco(0.80f, 0.74f, 0.60f), sage(0.60f, 0.68f, 0.60f), cream(0.86f, 0.82f, 0.68f),
         teal(0.30f, 0.52f, 0.52f), trimW(0.88f, 0.86f, 0.80f), conc(0.62f, 0.63f, 0.62f), concD(0.44f, 0.46f, 0.47f), stoneG(0.58f, 0.60f, 0.58f),
         wood(0.60f, 0.46f, 0.30f), woodD(0.42f, 0.32f, 0.22f), steel(0.42f, 0.46f, 0.50f), rust(0.58f, 0.34f, 0.24f), roofC(0.40f, 0.24f, 0.20f),
         wallBrick(0.52f, 0.34f, 0.28f), hay(0.88f, 0.74f, 0.36f), dirt(0.40f, 0.34f, 0.26f);

struct Op { int side; float a, b, y0, y1; };
enum ExK { X_LAMP, X_BUSH, X_TREE, X_POSTER, X_BIN, X_HYDRANT, X_PUDDLE, X_GRAVE, X_TOMB, X_CROSS, X_DUMPSTER, X_BENCH, X_TIRES, X_SILO, X_CONE };
struct Extra { ExK k; V3 p; float yaw, a, b; int i; V3 c; };

struct Builder {
    std::vector<GeoItem> V;
    std::vector<Extra> X;
    int cnt = 0;
    GeoItem* mk(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    void ex(ExK k, V3 p, float yaw = 0, float a = 0, float b = 0, int i = 0, V3 c = V3(1, 1, 1)) { X.push_back({ k, p, yaw, a, b, i, c }); }

    // solid box standing on the floor at y (base), centre x,z; w along x, d along z
    GeoItem* box(const std::string& id, float x, float z, float w, float h, float d, int mat, V3 col, float y = 0, bool collide = true, GeoCat cat = GC_COVER) {
        GeoItem* g = mk(id, cat, GK_BOX, V3(x, y, z), 0, V3(w, h, d), mat, col);
        if (!collide) g->flags = 0;
        return g;
    }
    // visual-only decoration box (no collider)
    void deco(const std::string& id, float x, float y, float z, float w, float h, float d, int mat, V3 col) { box(id, x, z, w, h, d, mat, col, y, false, GC_PROP); }
    void slab(const std::string& id, float x0, float z0, float x1, float z1, float yTop, float th, int mat, V3 col, bool vis = false) {
        GeoItem* g = mk(id, GC_FLOOR, GK_SLAB, V3((x0 + x1) * 0.5f, yTop, (z0 + z1) * 0.5f), 0, V3(x1 - x0, th, z1 - z0), mat, col);
        if (vis) g->flags = GF_VISUAL_ONLY;
    }
    // floor slab with one rectangular stair opening
    void slabHole(const std::string& id, float x0, float z0, float x1, float z1, float yTop, float th, float hx0, float hz0, float hx1, float hz1, int mat, V3 col) {
        if (hx0 - x0 > 0.01f) slab(id + "_w", x0, z0, hx0, z1, yTop, th, mat, col);
        if (x1 - hx1 > 0.01f) slab(id + "_e", hx1, z0, x1, z1, yTop, th, mat, col);
        if (hz0 - z0 > 0.01f) slab(id + "_n", hx0, z0, hx1, hz0, yTop, th, mat, col);
        if (z1 - hz1 > 0.01f) slab(id + "_s", hx0, hz1, hx1, z1, yTop, th, mat, col);
    }
    void guard(const std::string& id, float x0, float z0, float x1, float z1, float y) {
        GeoItem* g = mk(id, GC_COVER, GK_BOX, V3((x0 + x1) * 0.5f, y, (z0 + z1) * 0.5f), 0, V3(std::max(x1 - x0, 0.1f), 1.0f, std::max(z1 - z0, 0.1f)), MAT_METAL, V3(0.30f, 0.32f, 0.34f));
        g->notes = "guard rail / balustrade, 1.0 m";
    }
    void stairs(const std::string& id, V3 foot, float yaw, float width, float rise, float landing, int mat, V3 col) {
        mk(id, GC_STAIRS, GK_STAIRS, foot, yaw, V3(width, rise, landing), mat, col);
    }
    // trim (lintel / sill) around an opening, visual only
    void trimBox(const std::string& id, bool aX, float fixed, float c, float len, float y, float hh, float dep, V3 col) {
        GeoItem* g = mk(id, GC_PROP, GK_BOX, aX ? V3(c, y, fixed) : V3(fixed, y, c), 0, aX ? V3(len, hh, dep) : V3(dep, hh, len), MAT_CONCRETE, col);
        g->flags = 0;
    }
    // one wall run with openings (ops in world coordinates along the run, y relative to the wall base)
    void wall(const std::string& id, bool aX, float fixed, float from, float to, float y, float h, float t, int mat, V3 col, V3 trim, const std::vector<Op>& ops) {
        float len = to - from, mid = (from + to) * 0.5f;
        GeoItem* g = mk(id, GC_WALL, GK_WALL, aX ? V3(mid, y, fixed) : V3(fixed, y, mid), aX ? 0.0f : 90.0f, V3(len, h, t), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - from, o.b - from, o.y0, std::min(o.y1, h), 0 });
        int n = 0;
        for (auto& o : ops) {
            float w = o.b - o.a, c = (o.a + o.b) * 0.5f;
            char nm[16]; snprintf(nm, sizeof nm, "_t%d", n++);
            if (o.y1 < h - 0.05f) trimBox(id + nm + "l", aX, fixed, c, w + 0.26f, y + o.y1, 0.09f, t + 0.12f, trim);
            if (o.y0 > 0.3f) trimBox(id + nm + "s", aX, fixed, c, w + 0.26f, y + o.y0 - 0.08f, 0.08f, t + 0.16f, trim);
        }
    }
    void shell(const std::string& id, float x0, float z0, float x1, float z1, float y, float h, float t, int mat, V3 col, V3 trim, const std::vector<Op>& ops) {
        auto side = [&](int s) { std::vector<Op> o; for (auto& p : ops) if (p.side == s) o.push_back(p); return o; };
        float ht = t * 0.5f;
        wall(id + "_n", true, z0, x0 - ht, x1 + ht, y, h, t, mat, col, trim, side(0));
        wall(id + "_s", true, z1, x0 - ht, x1 + ht, y, h, t, mat, col, trim, side(1));
        wall(id + "_w", false, x0, z0 + ht, z1 - ht, y, h, t, mat, col, trim, side(2));
        wall(id + "_e", false, x1, z0 + ht, z1 - ht, y, h, t, mat, col, trim, side(3));
    }
    // two-storey building: shells, floors, roof, interior stairs with hole + guard rails, wood floor
    // stair: foot (x,z), dir (0:+x 1:-x 2:+z 3:-z), width ; returns nothing. Ground / upper opening lists are separate.
    void twoStory(const std::string& id, float x0, float z0, float x1, float z1, int mat, V3 col, V3 trim, V3 floorCol, V3 roofCol,
                  const std::vector<Op>& gOps, const std::vector<Op>& uOps, float sx, float sz, int sdir, float sw) {
        const float T = 0.35f, FH = 3.2f, UH = 3.0f;
        shell(id + "_g", x0, z0, x1, z1, 0, FH, T, mat, col, trim, gOps);
        shell(id + "_u", x0, z0, x1, z1, FH, UH, T, mat, col * 0.97f, trim, uOps);
        slab(id + "_gf", x0 + 0.1f, z0 + 0.1f, x1 - 0.1f, z1 - 0.1f, 0.03f, 0.2f, MAT_WOOD, floorCol, true);
        // stair run = 11 steps * 0.42
        float run = 11 * 0.42f, hx0, hx1, hz0, hz1;

        if (sdir == 0) { hx0 = sx; hx1 = sx + run; hz0 = sz - sw * 0.5f; hz1 = sz + sw * 0.5f; }
        else if (sdir == 1) { hx0 = sx - run; hx1 = sx; hz0 = sz - sw * 0.5f; hz1 = sz + sw * 0.5f; }
        else if (sdir == 2) { hz0 = sz; hz1 = sz + run; hx0 = sx - sw * 0.5f; hx1 = sx + sw * 0.5f; }
        else { hz0 = sz - run; hz1 = sz; hx0 = sx - sw * 0.5f; hx1 = sx + sw * 0.5f; }
        slabHole(id + "_fl", x0, z0, x1, z1, FH, 0.3f, hx0, hz0, hx1, hz1, MAT_WOOD, floorCol * 0.9f);
        stairs(id + "_st", V3(sx, 0, sz), sdir == 0 ? 0.0f : sdir == 1 ? 180.0f : sdir == 2 ? 90.0f : 270.0f, sw, FH, 1.2f, MAT_WOOD, wood);
        // guard the three open sides of the stairwell upstairs (landing side stays open)
        if (sdir == 0 || sdir == 1) {
            guard(id + "_gr_a", hx0, hz0 - 0.1f, hx1, hz0, FH); guard(id + "_gr_b", hx0, hz1, hx1, hz1 + 0.1f, FH);
            if (sdir == 0) guard(id + "_gr_c", hx0 - 0.1f, hz0, hx0, hz1, FH); else guard(id + "_gr_c", hx1, hz0, hx1 + 0.1f, hz1, FH);
        } else {
            guard(id + "_gr_a", hx0 - 0.1f, hz0, hx0, hz1, FH); guard(id + "_gr_b", hx1, hz0, hx1 + 0.1f, hz1, FH);
            if (sdir == 2) guard(id + "_gr_c", hx0, hz0 - 0.1f, hx1, hz0, FH); else guard(id + "_gr_c", hx0, hz1, hx1, hz1 + 0.1f, FH);
        }
        slab(id + "_roof", x0 - 0.25f, z0 - 0.25f, x1 + 0.25f, z1 + 0.25f, FH + UH + 0.3f, 0.3f, MAT_CONCRETE, roofCol);
    }
};

// ------------------------------------------------------------------------------------------------ the west half (variant 0) / its rotated copy (variant 1)
void westHalf(Builder& B, int v) {
    const bool w = v == 0;
    const V3 storeC = w ? brickF : cream, storeT = w ? trimW : teal, houseC = w ? sage : brickR, houseT = trimW;
    const V3 chapC = w ? stoneG : V3(0.56f, 0.30f, 0.22f);
    auto M = [&](const char* id, GeoCat c, GeoKind k, V3 p, float yaw, V3 d, int mat, V3 col) { return B.mk(id, c, k, p, yaw, d, mat, col); };

    // ---- road, sidewalks, markings (visual only)
    B.slab("so_road", -46, -7, 0, 4, 0.012f, 0.1f, MAT_ASPHALT, V3(0.95f, 0.95f, 0.95f), true);
    B.slab("so_walk_n", -46, -12, -1, -7, 0.03f, 0.1f, MAT_CONCRETE, V3(0.74f, 0.73f, 0.70f), true);
    B.slab("so_walk_s", -46, 4, -1, 8, 0.03f, 0.1f, MAT_CONCRETE, V3(0.74f, 0.73f, 0.70f), true);
    for (int i = 0; i < 9; i++) { char id[32]; snprintf(id, sizeof id, "so_dash%d", i); B.deco(id, -43.0f + i * 5.0f, 0.02f, -1.5f, 2.0f, 0.01f, 0.14f, MAT_WHITE, V3(1.25f, 1.05f, 0.55f)); }
    B.deco("so_edge_n", -23, 0.02f, -6.6f, 46, 0.01f, 0.12f, MAT_WHITE, V3(0.9f, 0.9f, 0.85f));
    B.deco("so_edge_s", -23, 0.02f, 3.6f, 46, 0.01f, 0.12f, MAT_WHITE, V3(0.9f, 0.9f, 0.85f));

    // ================================================================ SPAWN YARD A (x -46..-33, z -14..12)
    {
        const V3 wc = wallBrick;
        B.wall("so_ya_n", true, -14, -46, -32.8f, 0, 2.8f, 0.35f, MAT_CONCRETE, wc, trimW, { { 0, -41, -38.5f, 0, 2.4f } });
        B.wall("so_ya_s", true, 12, -46, -32.8f, 0, 2.8f, 0.35f, MAT_CONCRETE, wc, trimW, { { 0, -40, -37.5f, 0, 2.4f } });
        B.wall("so_ya_e", false, -33, -13.8f, 11.8f, 0, 2.8f, 0.35f, MAT_CONCRETE, wc, trimW, { { 0, -1.0f, 2.5f, 0, 2.6f } });
        B.wall("so_ya_screen", false, -37, -2.5f, 6.0f, 0, 2.8f, 0.35f, MAT_CONCRETE, wc * 0.92f, trimW, {});
        B.box("so_ya_shed", -43.3f, -12.0f, 3.4f, 3.0f, 3.0f, MAT_WOOD, woodD)->notes = "storage shed, solid";
        M("so_ya_crate1", GC_COVER, GK_CRATE, V3(-40.6f, 0, -5.6f), 15, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
        M("so_ya_crate2", GC_COVER, GK_CRATE, V3(-40.4f, 0, 5.4f), -10, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
        M("so_ya_pickup", GC_COVER, GK_CAR, V3(-43.0f, 0, 7.6f), 90, V3(4.9f, 1.5f, 1.95f), MAT_METAL, V3(0.34f, 0.40f, 0.52f))->param = 1;
        M("so_ya_barrel1", GC_PROP, GK_BARREL, V3(-44.2f, 0, -8.4f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, rust)->param = 1;
        M("so_ya_barrel2", GC_PROP, GK_BARREL, V3(-43.3f, 0, -8.7f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, rust)->param = 0;
        B.box("so_ya_hay1", -44.2f, 2.8f, 1.2f, 1.1f, 1.6f, MAT_SAND, hay)->notes = "hay bale";
        B.box("so_ya_hay2", -44.2f, 4.2f, 1.2f, 1.1f, 1.6f, MAT_SAND, hay * 0.94f);
        B.box("so_ya_trough", -36.0f, -9.5f, 0.7f, 0.8f, 2.6f, MAT_WOOD, woodD)->notes = "water trough";
        B.box("so_ya_stack", -38.2f, 9.2f, 1.6f, 1.3f, 1.2f, MAT_CONCRETE, concD)->notes = "stone block pile";
        B.mk("so_safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-40, 1.2f, 0), 0, V3(12, 2.4f, 25), MAT_WHITE, V3(0, 1, 0))->flags = 0;
    }

    // ================================================================ NW: GENERAL STORE (two-storey) x -29..-15, z -25..-12
    {
        std::vector<Op> g = {
            { 1, -23.4f, -21.4f, 0, 2.3f }, { 1, -28.0f, -25.2f, 0.9f, 2.4f }, { 1, -19.6f, -16.6f, 0.9f, 2.4f },
            { 2, -19.5f, -17.7f, 0, 2.3f }, { 2, -23.8f, -21.6f, 1.0f, 2.3f },
            { 0, -20.8f, -19.0f, 0, 2.3f }, { 0, -27.0f, -25.0f, 1.0f, 2.3f },
            { 3, -23.5f, -21.7f, 0, 2.3f }, { 3, -21.2f, -19.6f, 1.0f, 2.3f } };
        std::vector<Op> u = {
            { 1, -23.6f, -21.4f, 0, 2.3f }, { 1, -28.2f, -26.0f, 0.9f, 2.2f }, { 1, -19.6f, -17.2f, 0.9f, 2.2f },
            { 2, -20.6f, -18.8f, 0.9f, 2.2f },
            { 0, -28.0f, -26.4f, 0.9f, 2.2f }, { 0, -23.6f, -21.8f, 0.9f, 2.2f }, { 0, -18.0f, -16.4f, 0.9f, 2.2f },
            { 3, -18.9f, -17.4f, 0, 2.3f }, { 3, -22.4f, -20.6f, 0.9f, 2.2f } };
        B.twoStory("so_store", -29, -25, -15, -12, MAT_CONCRETE, storeC, storeT, wood * 0.9f, roofC, g, u, -23.0f, -22.6f, 1, 1.3f);
        // exterior fire-escape stair on the east (alley) face, lands on the upper east door
        B.stairs("so_store_fire", V3(-14.25f, 0, -12.6f), 270, 1.2f, 3.2f, 1.8f, MAT_METAL, steel);
        // front balcony (cover for the upper front rooms) + posts
        B.slab("so_store_balc", -24.5f, -11.9f, -20.5f, -9.9f, 3.2f, 0.2f, MAT_WOOD, woodD);
        B.guard("so_store_balc_f", -24.5f, -10.0f, -20.5f, -9.9f, 3.2f); B.guard("so_store_balc_l", -24.5f, -11.9f, -24.4f, -10.0f, 3.2f); B.guard("so_store_balc_r", -20.6f, -11.9f, -20.5f, -10.0f, 3.2f);
        B.box("so_store_post_l", -24.4f, -10.1f, 0.2f, 3.0f, 0.2f, MAT_WOOD, woodD); B.box("so_store_post_r", -20.6f, -10.1f, 0.2f, 3.0f, 0.2f, MAT_WOOD, woodD);
        // interior: counter, shelves, crates; upstairs: bed, table, wardrobe
        B.box("so_store_counter", -19.5f, -17.5f, 4.2f, 1.05f, 0.7f, MAT_WOOD, woodD)->notes = "shop counter";
        B.box("so_store_shelf_n", -17.2f, -24.2f, 3.2f, 1.9f, 0.6f, MAT_WOOD, wood);
        B.box("so_store_shelf_w", -27.5f, -16.5f, 0.6f, 1.8f, 3.0f, MAT_WOOD, wood);
        M("so_store_crate", GC_COVER, GK_CRATE, V3(-16.4f, 0, -13.3f), 25, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood);
        B.box("so_store_bed", -25.5f, -14.2f, 2.0f, 0.7f, 1.0f, MAT_WOOD, woodD, 3.2f)->notes = "upstairs bed";
        B.box("so_store_table", -19.0f, -20.5f, 1.6f, 0.8f, 1.0f, MAT_WOOD, wood, 3.2f);
        B.box("so_store_ward", -16.4f, -23.7f, 1.0f, 2.0f, 0.8f, MAT_WOOD, woodD, 3.2f);
    }

    // ================================================================ NW: POST OFFICE (single storey) x -9..-2, z -21..-12
    {
        std::vector<Op> g = { { 1, -6.2f, -4.4f, 0, 2.3f }, { 1, -8.4f, -7.0f, 1.0f, 2.3f }, { 1, -3.6f, -2.6f, 1.0f, 2.3f },
                              { 2, -17.6f, -15.8f, 0, 2.3f }, { 0, -5.9f, -4.3f, 0, 2.3f }, { 3, -13.8f, -12.4f, 0, 2.3f }, { 3, -20.0f, -19.0f, 1.0f, 2.2f } };
        B.shell("so_post", -9, -21, -2, -12, 0, 3.4f, 0.35f, MAT_CONCRETE, w ? brickR : sage, trimW, g);
        B.slab("so_post_fl", -8.9f, -20.9f, -2.1f, -12.1f, 0.03f, 0.2f, MAT_WOOD, wood * 0.85f, true);
        B.slab("so_post_roof", -9.25f, -21.25f, -1.75f, -11.75f, 3.7f, 0.3f, MAT_CONCRETE, roofC);
        B.box("so_post_counter", -5.5f, -15.4f, 3.0f, 1.05f, 0.6f, MAT_WOOD, woodD);
        B.box("so_post_boxes", -7.9f, -19.6f, 1.2f, 1.4f, 1.0f, MAT_WOOD, wood);
        B.mk("so_post_awn", GC_PROP, GK_AWNING, V3(-6.9f, 0, -11.8f), 90, V3(4.0f, 2.7f, 1.4f), MAT_METAL, V3(0.22f, 0.38f, 0.55f))->flags = 0;
    }

    // ================================================================ SW: CORNER HOUSE (two-storey) x -28..-17, z 11..21
    {
        std::vector<Op> g = {
            { 0, -23.2f, -21.4f, 0, 2.3f }, { 0, -27.0f, -25.0f, 1.0f, 2.3f }, { 0, -19.8f, -18.0f, 1.0f, 2.3f },
            { 2, 13.0f, 15.0f, 1.0f, 2.3f }, { 2, 17.2f, 18.8f, 0, 2.3f },
            { 1, -22.6f, -20.8f, 0, 2.3f }, { 1, -26.5f, -24.5f, 1.0f, 2.3f }, { 1, -19.5f, -18.0f, 1.0f, 2.3f },
            { 3, 18.4f, 20.0f, 0, 2.3f } };
        std::vector<Op> u = {
            { 0, -23.2f, -21.4f, 0, 2.3f }, { 0, -27.0f, -25.2f, 0.9f, 2.2f }, { 0, -19.8f, -18.0f, 0.9f, 2.2f },
            { 2, 13.4f, 15.2f, 0.9f, 2.2f }, { 2, 17.4f, 19.0f, 0.9f, 2.2f },
            { 1, -26.0f, -24.4f, 0.9f, 2.2f }, { 1, -19.6f, -18.0f, 0.9f, 2.2f },
            { 3, 16.4f, 17.8f, 0, 2.3f } };
        B.twoStory("so_house", -28, 11, -17, 21, MAT_CONCRETE, houseC, houseT, wood * 0.95f, roofC, g, u, -22.0f, 20.0f, 1, 1.2f);
        B.stairs("so_house_fire", V3(-16.2f, 0, 11.5f), 90, 1.2f, 3.2f, 1.8f, MAT_METAL, steel);
        B.slab("so_house_deck", -24.4f, 8.9f, -20.2f, 10.9f, 3.2f, 0.2f, MAT_WOOD, woodD);
        B.guard("so_house_deck_f", -24.4f, 8.9f, -20.2f, 9.0f, 3.2f); B.guard("so_house_deck_l", -24.4f, 9.0f, -24.3f, 10.9f, 3.2f); B.guard("so_house_deck_r", -20.3f, 9.0f, -20.2f, 10.9f, 3.2f);
        B.box("so_house_post_l", -24.3f, 9.1f, 0.2f, 3.0f, 0.2f, MAT_WOOD, woodD); B.box("so_house_post_r", -20.3f, 9.1f, 0.2f, 3.0f, 0.2f, MAT_WOOD, woodD);
        B.box("so_house_sofa", -25.0f, 13.5f, 2.0f, 0.85f, 0.9f, MAT_WOOD, V3(0.40f, 0.34f, 0.44f));
        B.box("so_house_table", -21.5f, 16.8f, 1.4f, 0.8f, 1.2f, MAT_WOOD, wood);
        B.box("so_house_kitchen", -19.0f, 20.2f, 2.4f, 0.95f, 0.6f, MAT_WOOD, concD);
        B.box("so_house_bed1", -26.0f, 14.0f, 1.0f, 0.7f, 2.0f, MAT_WOOD, woodD, 3.2f);
        B.box("so_house_bed2", -19.0f, 13.5f, 1.0f, 0.7f, 2.0f, MAT_WOOD, woodD, 3.2f);
        B.box("so_house_dresser", -18.0f, 19.8f, 0.6f, 1.0f, 1.8f, MAT_WOOD, wood, 3.2f);
        B.wall("so_house_part", true, 15.6f, -27.83f, -17.17f, 0, 3.2f, 0.2f, MAT_CONCRETE, houseC * 0.95f, trimW, { { 0, -27.4f, -25.9f, 0, 2.3f } });
        B.box("so_garden_shed", -18.4f, 9.7f, 1.8f, 2.4f, 2.4f, MAT_WOOD, woodD)->notes = "tool shed in the front garden, solid";
        B.box("so_hedge", -7.5f, 8.5f, 0.8f, 2.2f, 5.0f, MAT_GROUND, V3(0.26f, 0.40f, 0.22f))->notes = "tall clipped hedge, breaks the south sidewalk sightline";
        B.box("so_kiosk", -15.2f, -9.2f, 2.4f, 2.6f, 4.8f, MAT_WOOD, V3(0.52f, 0.34f, 0.24f))->notes = "newspaper kiosk on the north sidewalk, solid; pedestrians pass on the road side";
        B.box("so_stub_n", -18.0f, -26.9f, 0.4f, 2.4f, 3.3f, MAT_CONCRETE, wallBrick)->notes = "brick gate pillar wall, breaks the north lane sightline";
        B.box("so_stub_s", -30.0f, 26.25f, 0.4f, 2.4f, 3.5f, MAT_CONCRETE, wallBrick)->notes = "brick gate pillar wall at the cemetery corridor";
        // front garden: low picket fence with a gate gap
        B.mk("so_house_fence", GC_COVER, GK_FENCE, V3(-22.5f, 0, 8.2f), 0, V3(11.0f, 1.0f, 0.1f), MAT_WOOD, trimW)->ops = { { 5.0f, 7.2f, 0, 1.0f } };
    }

    // ================================================================ BACKYARD SHORTCUT x -11..-2, z 13..24 (brick walls, 4 entrances)
    {
        const V3 wc = wallBrick * 1.05f;
        B.wall("so_by_n", true, 13, -11.2f, -1.8f, 0, 2.4f, 0.3f, MAT_CONCRETE, wc, trimW, { { 0, -8.0f, -5.4f, 0, 2.3f } });
        B.wall("so_by_s", true, 24, -11.2f, -1.8f, 0, 2.4f, 0.3f, MAT_CONCRETE, wc, trimW, { { 0, -7.5f, -5.0f, 0, 2.3f } });
        B.wall("so_by_w", false, -11, 13.15f, 23.85f, 0, 2.4f, 0.3f, MAT_CONCRETE, wc, trimW, { { 0, 17.5f, 19.3f, 0, 2.3f } });
        B.wall("so_by_e", false, -2, 13.15f, 23.85f, 0, 2.4f, 0.3f, MAT_CONCRETE, wc, trimW, { { 0, 20.0f, 22.0f, 0, 2.3f } });
        B.box("so_by_shed", -9.2f, 15.4f, 2.6f, 2.4f, 2.6f, MAT_WOOD, woodD)->notes = "garden shed, solid";
        M("so_by_crates", GC_COVER, GK_CRATE, V3(-6.0f, 0, 18.4f), 20, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
        M("so_by_crate2", GC_COVER, GK_CRATE, V3(-4.2f, 0, 21.4f), -30, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
        B.box("so_by_lowwall", -8.2f, 20.4f, 3.2f, 1.0f, 0.35f, MAT_CONCRETE, concD)->notes = "low garden wall (vault cover)";
        B.box("so_by_wood", -3.6f, 15.4f, 1.8f, 0.9f, 0.8f, MAT_WOOD, woodD)->notes = "woodpile";
    }

    // ================================================================ SOUTH-WEST: gate field, chapel, graveyard, caretaker's shed
    {
        // chapel (west end of the graveyard lane); the tower is a solid mass in its south-west corner
        std::vector<Op> g = { { 3, 30.4f, 32.2f, 0, 2.4f }, { 0, -41.0f, -39.4f, 0, 2.4f }, { 2, 29.6f, 30.6f, 2.0f, 3.8f }, { 1, -41.8f, -40.8f, 2.0f, 3.8f }, { 1, -38.8f, -37.8f, 2.0f, 3.8f },
                              { 0, -43.4f, -42.4f, 2.0f, 3.8f }, { 0, -38.2f, -37.2f, 2.0f, 3.8f }, { 3, 33.0f, 34.0f, 2.0f, 3.8f } };
        B.shell("so_chapel", -44.5f, 27.5f, -36, 34.5f, 0, 5.2f, 0.4f, MAT_CONCRETE, chapC, trimW, g);
        B.slab("so_chapel_fl", -44.4f, 27.6f, -36.1f, 34.4f, 0.03f, 0.2f, MAT_WOOD, wood * 0.8f, true);
        B.slab("so_chapel_roof", -44.8f, 27.2f, -35.7f, 34.8f, 5.5f, 0.3f, MAT_CONCRETE, roofC);
        B.box("so_chapel_tower", -43.4f, 33.0f, 2.4f, 11.0f, 2.4f, MAT_CONCRETE, chapC * 0.95f, 0, true, GC_WALL)->notes = "bell tower mass (landmark), solid";
        B.box("so_chapel_altar", -37.4f, 31.0f, 0.9f, 1.0f, 2.0f, MAT_CONCRETE, concD);
        B.box("so_chapel_pew1", -40.5f, 30.4f, 3.4f, 0.9f, 0.55f, MAT_WOOD, woodD);
        B.box("so_chapel_pew2", -40.5f, 32.2f, 3.4f, 0.9f, 0.55f, MAT_WOOD, woodD);
        B.ex(X_CONE, V3(-43.4f, 11.0f, 33.0f), 0, 1.6f, 3.2f, 0, roofC);
        // gate field: hay, well, lone tree
        B.box("so_gf_well", -41.0f, 18.5f, 1.6f, 0.9f, 1.6f, MAT_CONCRETE, stoneG)->notes = "stone well, cover";
        B.box("so_gf_hay1", -37.0f, 15.5f, 1.6f, 1.1f, 1.2f, MAT_SAND, hay);
        B.box("so_gf_hay2", -35.6f, 16.9f, 1.2f, 1.1f, 1.6f, MAT_SAND, hay * 0.92f);
        B.ex(X_TREE, V3(-44.0f, 0, 15.0f), 0, 5.5f, 0, 0, V3(0.38f, 0.48f, 0.26f));
        B.ex(X_TREE, V3(-34.0f, 0, 21.0f), 0, 6.0f, 1, 0, V3(0.38f, 0.48f, 0.26f));
        // cemetery fence (iron, 1.4 m): north side + west side with gaps; graves inside
        B.mk("so_gy_fn", GC_COVER, GK_FENCE, V3(-26.0f, 0, 26.6f), 0, V3(21.0f, 1.4f, 0.1f), MAT_METAL, V3(0.18f, 0.2f, 0.22f))->ops = { { 4.5f, 6.8f, 0, 1.4f }, { 14.0f, 16.0f, 0, 1.4f } };
        B.mk("so_gy_fw", GC_COVER, GK_FENCE, V3(-35.6f, 0, 31.0f), 90, V3(8.0f, 1.4f, 0.1f), MAT_METAL, V3(0.18f, 0.2f, 0.22f))->ops = { { 2.2f, 4.4f, 0, 1.4f } };
        B.box("so_gy_crypt", -27.0f, 30.5f, 3.4f, 2.8f, 3.4f, MAT_CONCRETE, stoneG * 0.95f)->notes = "family crypt, solid, no interior";
        B.box("so_gy_crypt_door", -27.0f, 28.75f, 1.0f, 2.0f, 0.1f, MAT_METAL, V3(0.2f, 0.22f, 0.24f), 0, false, GC_PROP);
        B.ex(X_CROSS, V3(-19.0f, 0, 31.5f), 0, 0, 0, 0, stoneG);
        // caretaker's shed (single storey, two doors) x -11..-5, z 28..33
        std::vector<Op> sg = { { 0, -9.0f, -7.4f, 0, 2.3f }, { 3, 29.5f, 31.1f, 0, 2.3f }, { 2, 30.5f, 31.8f, 1.0f, 2.2f } };
        B.shell("so_care", -11, 28, -5, 33, 0, 3.2f, 0.3f, MAT_CONCRETE, w ? stucco : brickF, trimW, sg);
        B.slab("so_care_fl", -10.9f, 28.1f, -5.1f, 32.9f, 0.03f, 0.2f, MAT_WOOD, wood * 0.8f, true);
        B.slab("so_care_roof", -11.25f, 27.75f, -4.75f, 33.25f, 3.5f, 0.3f, MAT_CONCRETE, roofC);
        B.box("so_care_bench", -8.0f, 32.0f, 2.2f, 0.95f, 0.6f, MAT_WOOD, woodD);
        B.box("so_care_dirt", -14.5f, 31.5f, 2.4f, 1.0f, 1.6f, MAT_GROUND, dirt)->notes = "spoil heap";
        if (w) {
            // graves: rows of headstones and two tomb slabs
            for (int r = 0; r < 3; r++) for (int c = 0; c < 6; c++) {
                float gx = -33.0f + c * 2.6f + ((r & 1) ? 1.0f : 0.0f), gz = 28.6f + r * 2.2f;
                if (std::fabs(gx + 27.0f) < 3.0f && std::fabs(gz - 30.5f) < 3.0f) continue;     // crypt
                if (std::fabs(gx + 19.0f) < 2.0f && std::fabs(gz - 31.5f) < 2.0f) continue;
                B.ex(X_GRAVE, V3(gx, 0, gz), 0);
            }
            B.ex(X_TOMB, V3(-22.0f, 0, 29.0f), 0); B.ex(X_TOMB, V3(-23.5f, 0, 33.0f), 0);
        } else {
            for (int r = 0; r < 3; r++) for (int c = 0; c < 6; c++) {
                float gx = -33.0f + c * 2.8f + ((r & 1) ? 1.4f : 0.0f), gz = 29.0f + r * 2.4f;
                if (std::fabs(gx + 27.0f) < 3.0f && std::fabs(gz - 30.5f) < 3.0f) continue;
                B.ex(X_TREE, V3(gx, 0, gz), 0, 3.6f, 0, 0, V3(0.44f, 0.54f, 0.26f));
            }
        }
    }

    // ================================================================ NORTH-WEST: lumber yard + feed silo + north lane
    {
        B.ex(X_SILO, V3(-40.0f, 0, -20.0f), 0, 1.7f, 6.5f, 0, V3(0.62f, 0.64f, 0.62f));
        B.box("so_ly_pile1", -36.5f, -30.0f, 5.0f, 1.5f, 1.4f, MAT_WOOD, wood)->notes = "lumber stack";
        B.box("so_ly_pile2", -29.0f, -28.4f, 3.0f, 2.6f, 1.4f, MAT_WOOD, wood * 0.9f)->notes = "tall lumber stack";
        B.box("so_ly_pile3", -33.0f, -23.0f, 1.4f, 1.3f, 3.6f, MAT_WOOD, wood * 0.95f);
        // sawmill roof on posts
        B.slab("so_ly_roof", -25.4f, -33.0f, -18.6f, -27.0f, 3.5f, 0.2f, MAT_METAL, V3(0.46f, 0.30f, 0.26f));
        for (int sx = 0; sx < 2; sx++) for (int sz = 0; sz < 2; sz++) {
            char id[32]; snprintf(id, sizeof id, "so_ly_post%d%d", sx, sz);
            B.box(id, -25.0f + sx * 6.0f, -32.5f + sz * 5.0f, 0.3f, 3.3f, 0.3f, MAT_WOOD, woodD);
        }
        B.box("so_ly_logs", -22.0f, -30.0f, 3.6f, 0.9f, 1.0f, MAT_WOOD, wood * 0.85f);
        M("so_ly_truck", GC_COVER, GK_CAR, V3(-8.0f, 0, -29.8f), 90, V3(7.6f, 2.6f, 2.5f), MAT_METAL, V3(0.40f, 0.44f, 0.34f))->param = 4;
        B.box("so_ly_hay1", -15.0f, -27.0f, 1.2f, 1.1f, 1.6f, MAT_SAND, hay); B.box("so_ly_hay2", -13.6f, -26.0f, 1.2f, 1.1f, 1.6f, MAT_SAND, hay * 0.93f);
        B.box("so_ly_hay3", -16.5f, -32.8f, 1.2f, 2.2f, 2.6f, MAT_SAND, hay * 0.9f)->notes = "double-stacked hay";
        M("so_ly_jersey1", GC_COVER, GK_JERSEY, V3(-3.8f, 0, -27.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
        M("so_ly_jersey2", GC_COVER, GK_JERSEY, V3(-3.8f, 0, -32.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
        // east side of the feed lane / alley between store and post office
        B.box("so_alley_crates", -11.5f, -22.0f, 1.2f, 1.2f, 1.2f, MAT_WOOD, wood);
        B.ex(X_DUMPSTER, V3(-13.2f, 0, -23.8f), 1.5708f, 0, 0, 0, V3(0.2f, 0.36f, 0.26f));
        B.ex(X_BIN, V3(-9.6f, 0, -14.0f));
        B.ex(X_BIN, V3(-14.0f, 0, -24.4f));
    }

    // ================================================================ ROAD COVER (west half): wrecks, billboard, stalls, shelters
    {
        M("so_rd_truck", GC_COVER, GK_CAR, V3(-30.0f, 0, -2.4f), 0, V3(2.5f, 2.6f, 7.6f), MAT_METAL, V3(0.50f, 0.50f, 0.46f))->param = 4;
        M("so_rd_van", GC_COVER, GK_CAR, V3(-19.0f, 0, 2.2f), 0, V3(2.0f, 2.1f, 4.8f), MAT_METAL, V3(0.62f, 0.60f, 0.52f))->param = 2;
        M("so_rd_van2", GC_COVER, GK_CAR, V3(-12.0f, 0, -4.4f), 0, V3(2.0f, 2.1f, 4.8f), MAT_METAL, V3(0.36f, 0.42f, 0.50f))->param = 2;
        B.box("so_rd_wagon", -9.8f, 0.9f, 2.2f, 0.8f, 5.4f, MAT_WOOD, woodD)->notes = "hay wagon bed (road cover)";
        B.box("so_rd_wagon_hay", -9.8f, 0.9f, 2.0f, 1.4f, 5.0f, MAT_SAND, hay * 0.95f, 0.8f)->notes = "hay load, tall cover on the road";
        for (int s = 0; s < 2; s++) for (int t = 0; t < 2; t++) { char id[24]; snprintf(id, sizeof id, "so_rd_wheel%d%d", s, t); B.deco(id, -9.8f + (s ? 1.2f : -1.2f), 0.0f, -1.2f + t * 4.2f, 0.2f, 0.9f, 0.9f, MAT_WOOD, woodD * 0.8f); }
        M("so_rd_jersey1", GC_COVER, GK_JERSEY, V3(-24.0f, 0, 0.2f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
        M("so_rd_jersey2", GC_COVER, GK_JERSEY, V3(-24.0f, 0, -4.8f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
        M("so_rd_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(-37.0f, 0, -4.2f), 180, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 0;
        // bus shelter on the north sidewalk (back wall + roof)
        B.box("so_rd_shelter_back", -33.5f, -10.8f, 4.0f, 2.5f, 0.2f, MAT_METAL, V3(0.26f, 0.34f, 0.40f))->notes = "bus shelter back panel";
        B.slab("so_rd_shelter_roof", -35.6f, -10.9f, -31.4f, -8.6f, 2.7f, 0.12f, MAT_METAL, V3(0.26f, 0.34f, 0.40f));
        B.box("so_rd_shelter_p1", -35.4f, -8.8f, 0.12f, 2.5f, 0.12f, MAT_METAL, steel); B.box("so_rd_shelter_p2", -31.6f, -8.8f, 0.12f, 2.5f, 0.12f, MAT_METAL, steel);
        B.ex(X_BENCH, V3(-33.5f, 0, -10.3f), 0);
        // market stall + billboard on the south sidewalk
        B.box("so_rd_stall", -33.0f, 6.6f, 3.0f, 2.3f, 1.8f, MAT_WOOD, V3(0.55f, 0.28f, 0.22f))->notes = "closed market stall, solid";
        B.slab("so_rd_stall_roof", -34.8f, 5.6f, -31.2f, 7.6f, 2.6f, 0.1f, MAT_METAL, V3(0.7f, 0.2f, 0.2f));
        B.box("so_rd_bill", -13.5f, 6.0f, 4.6f, 3.0f, 0.3f, MAT_WOOD, V3(0.46f, 0.50f, 0.44f))->notes = "billboard board on a post frame";
        B.deco("so_rd_bill_img", -13.5f, 1.2f, 5.83f, 4.2f, 1.6f, 0.02f, MAT_WHITE, V3(0.9f, 0.8f, 0.3f));
        B.ex(X_POSTER, V3(-13.5f, 2.0f, 5.84f), 0, 3.6f, 0.9f, 3, V3(0.20f, 0.42f, 0.62f));
        // trash, hydrant, lamps
        B.ex(X_HYDRANT, V3(-26.0f, 0, 5.0f));
        B.ex(X_BIN, V3(-17.0f, 0, 5.2f)); B.ex(X_BIN, V3(-29.0f, 0, -8.0f));
        B.ex(X_LAMP, V3(-40.0f, 0, -8.0f), 0, 6.0f); B.ex(X_LAMP, V3(-25.0f, 0, -8.0f), 0, 6.0f); B.ex(X_LAMP, V3(-8.0f, 0, -8.0f), 0, 6.0f);
        B.ex(X_LAMP, V3(-30.0f, 0, 5.0f), PI_, 6.0f); B.ex(X_LAMP, V3(-8.0f, 0, 5.0f), PI_, 6.0f);
        B.ex(X_PUDDLE, V3(-16.0f, 0, -2.0f), 0.4f, 1.8f, 1.0f); B.ex(X_PUDDLE, V3(-35.0f, 0, 1.0f), 1.0f, 1.4f, 0.9f);
        // posters / signage (original)
        B.ex(X_POSTER, V3(-22.4f, 5.85f, -11.8f), 0, 7.0f, 0.5f, 2, w ? V3(0.20f, 0.46f, 0.56f) : V3(0.78f, 0.30f, 0.22f));
        B.ex(X_POSTER, V3(-22.4f, 5.85f, -11.79f), 0, 4.6f, 0.2f, 2, V3(0.95f, 0.92f, 0.78f));
        B.ex(X_POSTER, V3(-29.2f, 2.0f, -15.5f), 0, 2.6f, 1.8f, 1, V3(0.84f, 0.62f, 0.20f));
        B.ex(X_POSTER, V3(-22.5f, 5.85f, 10.8f), 0, 6.0f, 0.5f, 3, w ? V3(0.52f, 0.30f, 0.22f) : V3(0.22f, 0.40f, 0.34f));
        B.ex(X_POSTER, V3(-5.4f, 3.0f, -11.8f), 0, 3.6f, 0.5f, 2, V3(0.22f, 0.38f, 0.60f));
        B.ex(X_POSTER, V3(-9.8f, 2.0f, 12.83f), 0, 1.8f, 1.2f, 3, V3(0.78f, 0.26f, 0.22f));
        B.ex(X_POSTER, V3(-42.0f, 1.9f, 11.8f), 0, 2.4f, 1.4f, 3, V3(0.30f, 0.50f, 0.30f));
        // hedges / bushes
        B.ex(X_BUSH, V3(-27.0f, 0, 9.0f), 0, 0.9f, 0, 0, V3(0.30f, 0.44f, 0.24f)); B.ex(X_BUSH, V3(-18.5f, 0, 9.2f), 0, 0.9f, 0, 0, V3(0.32f, 0.46f, 0.26f));
        B.ex(X_BUSH, V3(-15.0f, 0, 22.5f), 0, 1.1f, 0, 0, V3(0.30f, 0.44f, 0.24f));
    }
}

// ------------------------------------------------------------------------------------------------ extras
void applyExtra(LevelKit& k, const Extra& e, bool rot) {
    V3 p = e.p; float yaw = e.yaw; int axis = e.i;
    if (rot) { p.x = -p.x; p.z = -p.z; yaw += PI_; if (e.k == X_POSTER) axis ^= 1; }
    float sgn = rot ? -1.0f : 1.0f;
    switch (e.k) {
    case X_LAMP: k.streetLamp(p, yaw, e.a > 0 ? e.a : 6.0f, V3(1.2f, 1.1f, 0.85f), false); break;
    case X_BUSH: k.bush(p, e.a, e.c); break;
    case X_TREE: {
        float h = e.a;
        k.cyl(MAT_WOOD, p, 0.2f, h * 0.55f, V3(0.34f, 0.26f, 0.2f), true, 10, 1.0f);
        if (e.i == 0 && e.b == 1) {   // dead tree: bare limbs
            for (int j = 0; j < 4; j++) { float a = j * 1.7f + p.x; k.tube(MAT_WOOD, p + V3(0, h * 0.45f, 0), p + V3(std::cos(a) * 1.2f, h * 0.9f, std::sin(a) * 1.2f), 0.06f, V3(0.3f, 0.24f, 0.2f), false, 6); }
        } else {
            float r = h * 0.3f;
            unsigned sd = (unsigned)(std::fabs(p.x * 31.0f + p.z * 17.0f)) + 7u;
            k.ellipsoid(MAT_GROUND, Mat4::translation(p + V3(0, h * 0.68f, 0)), V3(r, r * 0.8f, r), e.c, 12, 8, 0.25f, sd, 1.5f);
            k.ellipsoid(MAT_GROUND, Mat4::translation(p + V3(r * 0.6f, h * 0.55f, r * 0.3f)), V3(r * 0.7f, r * 0.55f, r * 0.7f), e.c * 0.9f, 10, 6, 0.25f, sd + 1, 1.5f);
        }
        break;
    }
    case X_POSTER: k.poster(p, axis, e.a, e.b, e.c, 1.0f); break;
    case X_BIN: k.trashBin(p); break;
    case X_HYDRANT: k.hydrant(p); break;
    case X_PUDDLE: k.puddle(p, e.a, e.b, yaw); break;
    case X_GRAVE: {
        k.box(MAT_CONCRETE, p + V3(0, 0.45f, 0), V3(0.55f, 0.9f, 0.16f), V3(0.52f + 0.1f * std::sin(p.x), 0.54f, 0.52f), true, 1.0f);
        k.box(MAT_GROUND, p + V3(0, 0.04f, 0.6f * sgn), V3(0.7f, 0.08f, 1.3f), dirt, false, 1.0f);
        break;
    }
    case X_TOMB: k.box(MAT_CONCRETE, p + V3(0, 0.3f, 0), V3(1.0f, 0.6f, 2.0f), V3(0.55f, 0.57f, 0.55f), true, 1.0f); break;
    case X_CROSS:
        k.box(MAT_CONCRETE, p + V3(0, 0.55f, 0), V3(1.4f, 1.1f, 1.4f), e.c, true, 1.0f);
        k.box(MAT_CONCRETE, p + V3(0, 2.3f, 0), V3(0.5f, 2.4f, 0.5f), e.c * 1.05f, true, 1.0f);
        k.box(MAT_CONCRETE, p + V3(0, 3.0f, 0), V3(1.6f, 0.45f, 0.4f), e.c * 1.05f, false, 1.0f);
        break;
    case X_DUMPSTER: k.dumpster(p, yaw, e.c); break;
    case X_BENCH: {
        bool alongZ = std::fabs(std::sin(yaw)) > 0.5f;
        k.box(MAT_WOOD, p + V3(0, 0.25f, 0), alongZ ? V3(0.5f, 0.5f, 1.6f) : V3(1.6f, 0.5f, 0.5f), wood, true, 1.0f);
        break;
    }
    case X_TIRES: k.tireStack(p, e.i); break;
    case X_SILO: {
        k.cyl(MAT_METAL, p, e.a, e.b, e.c, true, 20, 2.0f);
        k.lathe(MAT_METAL, Mat4::translation(p + V3(0, e.b, 0)), { LP(e.a * 1.04f, 0, true), LP(e.a * 0.9f, 0.3f), LP(e.a * 0.5f, 0.9f), LP(0.1f, 1.3f, true) }, 18, e.c * 0.8f, 1.5f);
        k.box(MAT_METAL, p + V3(e.a * 0.8f, 1.0f, 0), V3(0.5f, 2.0f, 0.9f), e.c * 0.7f, true, 1.0f);
        break;
    }
    case X_CONE:
        k.lathe(MAT_METAL, Mat4::translation(p), { LP(e.a, 0, true), LP(e.a * 0.8f, e.b * 0.3f), LP(e.a * 0.3f, e.b * 0.8f), LP(0.04f, e.b, true) }, 4, e.c, 1.5f);
        break;
    }
}
}   // namespace

// ------------------------------------------------------------------------------------------------ the level
static void buildStandoffManifest(std::vector<GeoItem>& out, std::vector<Extra>& wx, std::vector<Extra>& ex, std::vector<Extra>& gx) {
    Builder G;
    // ---- global (unmirrored)
    { auto* g = G.mk("so_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(150, 0.2f, 120), MAT_GROUND, V3(0.60f, 0.64f, 0.50f)); g->flags = GF_VISUAL_ONLY; }
    G.slab("so_plaza", -6, -7, 6, 7, 0.013f, 0.1f, MAT_ASPHALT, V3(0.92f, 0.92f, 0.92f), true);
    G.slab("so_plaza_walk", -4.5f, -4.5f, 4.5f, 4.5f, 0.03f, 0.1f, MAT_CONCRETE, V3(0.70f, 0.70f, 0.68f), true);
    const V3 pw(0.46f, 0.40f, 0.34f);
    G.mk("so_per_n", GC_WALL, GK_WALL, V3(0, 0, -36.5f), 0, V3(96, 3.8f, 1.0f), MAT_CONCRETE, pw);
    G.mk("so_per_s", GC_WALL, GK_WALL, V3(0, 0, 36.5f), 0, V3(96, 3.8f, 1.0f), MAT_CONCRETE, pw);
    G.mk("so_per_w", GC_WALL, GK_WALL, V3(-46.5f, 0, 0), 90, V3(72, 3.8f, 1.0f), MAT_CONCRETE, pw);
    G.mk("so_per_e", GC_WALL, GK_WALL, V3(46.5f, 0, 0), 90, V3(72, 3.8f, 1.0f), MAT_CONCRETE, pw);
    // lane cross walls at the centre line (brick, 2.4 m, 2 m gate): the quiet lanes are never one 90 m corridor
    G.wall("so_cw_n", false, 0, -35.8f, -24.2f, 0, 2.4f, 0.3f, MAT_CONCRETE, wallBrick, trimW, { { 0, -31.5f, -29.5f, 0, 2.3f } });
    G.wall("so_cw_s", false, 0, 24.2f, 35.8f, 0, 2.4f, 0.3f, MAT_CONCRETE, wallBrick, trimW, { { 0, 29.5f, 31.5f, 0, 2.3f } });
    // central landmark: wrecked bus + town board + water-tower legs (tower itself built in buildLevelStandoff)
    G.mk("so_bus", GC_COVER, GK_BOX, V3(1.0f, 0, 5.2f), 0, V3(9.0f, 2.8f, 2.5f), MAT_METAL, V3(0.62f, 0.56f, 0.30f))->notes = "wrecked school bus, hard cover, blocks the road sightline";
    G.mk("so_bus2", GC_COVER, GK_BOX, V3(-1.0f, 0, -5.2f), 0, V3(9.0f, 2.8f, 2.5f), MAT_METAL, V3(0.40f, 0.52f, 0.36f))->notes = "second wreck (point-symmetric partner)";
    G.mk("so_town_board", GC_COVER, GK_BOX, V3(6.2f, 0, -1.6f), 0, V3(0.4f, 2.6f, 4.2f), MAT_WOOD, wood)->notes = "town notice board";
    G.mk("so_town_board2", GC_COVER, GK_BOX, V3(-6.2f, 0, 1.6f), 0, V3(0.4f, 2.6f, 4.2f), MAT_WOOD, wood);
    // domination + safety volumes (flags 0: no collision)
    G.mk("so_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-20, 1, -9.2f), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1))->flags = 0;
    G.mk("so_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 0), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1))->flags = 0;
    G.mk("so_dom_c", GC_VOLUME, GK_VOL_DOM, V3(20, 1, 9.2f), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1))->flags = 0;
    G.mk("so_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.0f, 0), 0, V3(110, 6, 90), MAT_WHITE, V3(1, 0, 0))->flags = 0;
    // dom ground marks (visual)
    for (int i = 0; i < 3; i++) {
        float cx = i == 0 ? -20.0f : i == 1 ? 0.0f : 20.0f, cz = i == 0 ? -9.2f : i == 1 ? 0.0f : 9.2f;
        char id[24];
        snprintf(id, sizeof id, "so_domm%d_a", i); G.deco(id, cx, 0.045f, cz - 2.8f, 5.6f, 0.01f, 0.14f, MAT_WHITE, V3(1.1f, 1.1f, 1.1f));
        snprintf(id, sizeof id, "so_domm%d_b", i); G.deco(id, cx, 0.045f, cz + 2.8f, 5.6f, 0.01f, 0.14f, MAT_WHITE, V3(1.1f, 1.1f, 1.1f));
        snprintf(id, sizeof id, "so_domm%d_c", i); G.deco(id, cx - 2.8f, 0.045f, cz, 0.14f, 0.01f, 5.6f, MAT_WHITE, V3(1.1f, 1.1f, 1.1f));
        snprintf(id, sizeof id, "so_domm%d_d", i); G.deco(id, cx + 2.8f, 0.045f, cz, 0.14f, 0.01f, 5.6f, MAT_WHITE, V3(1.1f, 1.1f, 1.1f));
    }
    G.ex(X_POSTER, V3(1.0f, 1.8f, 5.2f - 1.26f), 0, 3.0f, 0.6f, 3, V3(0.8f, 0.2f, 0.2f));
    G.ex(X_POSTER, V3(-1.0f, 1.8f, -5.2f + 1.26f), 0, 3.0f, 0.6f, 2, V3(0.2f, 0.4f, 0.7f));
    G.ex(X_POSTER, V3(5.99f, 1.8f, -1.6f), 0, 3.0f, 1.6f, 1, V3(0.9f, 0.85f, 0.7f));
    G.ex(X_POSTER, V3(-5.99f, 1.8f, 1.6f), 0, 3.0f, 1.6f, 0, V3(0.9f, 0.85f, 0.7f));

    Builder W; westHalf(W, 0);
    Builder E; westHalf(E, 1);
    out = G.V;
    out.insert(out.end(), W.V.begin(), W.V.end());
    for (const GeoItem& it : E.V) out.push_back(mirrorItem(it, ROT180, "_e"));
    wx = W.X; ex = E.X; gx = G.X;
}

void buildLevelStandoff(Game& g) {
    std::vector<GeoItem> items; std::vector<Extra> wx, ex, gx;
    buildStandoffManifest(items, wx, ex, gx);
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x57A7D0u;
    g.trav.clear();
    buildManifest(k, items);
    for (const Extra& e : wx) applyExtra(k, e, false);
    for (const Extra& e : ex) applyExtra(k, e, true);
    for (const Extra& e : gx) applyExtra(k, e, false);
    // water tower over the plaza: four braced legs, tank + roof far above head height
    {
        const V3 legC(0.34f, 0.36f, 0.38f);
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
            k.box(MAT_METAL, V3(sx * 2.0f, 4.0f, sz * 2.0f), V3(0.45f, 8.0f, 0.45f), legC, true, 1.0f);
            k.tube(MAT_METAL, V3(sx * 2.0f, 1.0f, sz * 2.0f), V3(-sx * 2.0f, 6.5f, sz * 2.0f), 0.04f, legC, false, 6);
            k.tube(MAT_METAL, V3(sx * 2.0f, 1.0f, sz * 2.0f), V3(sx * 2.0f, 6.5f, -sz * 2.0f), 0.04f, legC, false, 6);
        }
        k.cyl(MAT_METAL, V3(0, 8.0f, 0), 2.6f, 3.4f, V3(0.46f, 0.38f, 0.30f), false, 24, 2.0f);
        k.lathe(MAT_METAL, Mat4::translation(V3(0, 11.4f, 0)), { LP(2.7f, 0, true), LP(2.0f, 0.5f), LP(0.2f, 1.2f, true) }, 24, V3(0.38f, 0.30f, 0.26f), 1.5f);
        k.box(MAT_METAL, V3(0, 7.95f, 0), V3(5.4f, 0.2f, 5.4f), legC, false, 1.0f);
        k.poster(V3(0, 9.6f, 2.62f), 2, 3.4f, 1.0f, V3(0.9f, 0.88f, 0.8f), 1.0f);
        k.poster(V3(0, 9.6f, 2.63f), 2, 2.4f, 0.4f, V3(0.2f, 0.4f, 0.6f), 1.0f);
        k.poster(V3(0, 9.6f, -2.62f), 3, 3.4f, 1.0f, V3(0.9f, 0.88f, 0.8f), 1.0f);
    }
    // distant skyline beyond the perimeter (no colliders)
    for (int i = 0; i < 9; i++) {
        float x = -52.0f + i * 13.0f;
        k.box(MAT_CONCRETE, V3(x, 6.0f + (i % 3) * 2.0f, -50.0f), V3(10.0f, 12.0f + (i % 3) * 4.0f, 9.0f), V3(0.50f, 0.50f, 0.50f), false, 8.0f);
        k.box(MAT_CONCRETE, V3(x + 3.0f, 5.0f + (i % 2) * 2.0f, 50.0f), V3(11.0f, 10.0f + (i % 2) * 4.0f, 9.0f), V3(0.48f, 0.49f, 0.50f), false, 8.0f);
    }
    {   // frame-time proxy, logged on every build (compare with the "[level night] triangles=" line)
        int tris = 0, draws = 0;
        for (int i = 0; i < MAT_COUNT; i++) { int n = (int)k.mb[i].indices.size() / 3; tris += n; if (n > 0) draws++; }
        logLine("[level standoff] triangles=%d drawcalls=%d colliders=%d", tris, draws, (int)g.colliders.size());
    }
    k.finish(g.levelMeshes);
    g.trav.addSafetyFloor(-60, -50, 60, 50, -0.6f);
    // (LevelKit::validate assumes a +-37 m map; connectivity is checked by --maptest / --standofftest on the real nav graph instead)
}

// exposed for the colliders-only unit test (standoff_test.cpp) and docs: the manifest the level is built from
std::vector<GeoItem> standoffManifest() {
    std::vector<GeoItem> items; std::vector<Extra> a, b, c;
    buildStandoffManifest(items, a, b, c);
    return items;
}

// ------------------------------------------------------------------------------------------------ MapDef entry
MapDef makeStandoffMapDef(int id) {
    MapDef d;
    d.id = id; d.key = "standoff"; d.name = "ASHFORD JUNCTION"; d.build = buildLevelStandoff;
    d.bounds = { -45, -35, 45, 35 };
    d.light = { Vec3(0.64f, 0.66f, 0.68f), 0.0055f, normalize(Vec3(-0.40f, 0.52f, 0.40f)), Vec3(1.08f, 1.02f, 0.92f), Vec3(0.36f, 0.37f, 0.40f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    const float yA = -1.5708f, yB = 1.5708f;
    const Vec3 ta[6] = { {-41.5f, 0, -1.5f}, {-41.5f, 0, 2.5f}, {-43.5f, 0, 0.5f}, {-38.8f, 0, -7.2f}, {-41.0f, 0, 10.0f}, {-43.5f, 0, -4.5f} };
    for (int i = 0; i < 6; i++) { d.teamA.push_back(ta[i]); d.teamB.push_back(Vec3(-ta[i].x, 0, -ta[i].z)); }
    d.playerSpawn = d.teamA[0];
    // [0] ALPHA, [1] BRAVO, [2..8] co-op players: all in the west yard so a co-op squad starts together
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamA[2]; d.lanSpawns[4] = d.teamA[3]; d.lanSpawns[5] = d.teamA[4]; d.lanSpawns[6] = d.teamA[5];
    d.lanSpawns[7] = Vec3(-42.5f, 0, 3.6f); d.lanSpawns[8] = Vec3(-39.5f, 0, -3.5f);
    // free-for-all / co-op enemy candidates: the whole town, west half + rotated copies
    const Vec3 f[6] = { {-36.0f, 0, -24.0f}, {-17.5f, 0, -30.5f}, {-12.0f, 0, -18.0f}, {-14.0f, 0, 5.2f}, {-30.0f, 0, 22.5f}, {-8.5f, 0, 18.2f} };
    for (int i = 0; i < 6; i++) { d.ffaSpawns.push_back(f[i]); d.ffaSpawns.push_back(Vec3(-f[i].x, 0, -f[i].z)); }
    d.domPoints = { Vec3(-20, 0, -9.2f), Vec3(0, 0, 0), Vec3(20, 0, 9.2f) };
    d.meta = { "amb_standoff_town_wind_crows", "thumb_standoff", "Rural town crossroads: road fight, two-storey store and house, graveyard lane, backyard shortcut.", "medium|vertical|day" };

    PvpRules r;
    for (int i = 0; i < 6; i++) { PvpSpawn s; s.pos = d.teamA[i]; s.yaw = yA; r.team[0].push_back(s); PvpSpawn t; t.pos = d.teamB[i]; t.yaw = yB; r.team[1].push_back(t); }
    for (auto& p : d.ffaSpawns) { PvpSpawn s; s.pos = p; s.yaw = p.x < 0 ? yA : yB; r.ffa.push_back(s); }
    const Vec3 fb[6] = { {-35.2f, 0, -12.6f}, {35.2f, 0, 12.6f}, {-31.0f, 0, -21.0f}, {31.0f, 0, 21.0f}, {-24.5f, 0, -26.2f}, {24.5f, 0, 26.2f} };
    for (auto& p : fb) { PvpSpawn s; s.pos = p; s.yaw = p.x < 0 ? yA : yB; r.fallback.push_back(s); }
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = d.domPoints[i]; p.radius = 4.5f; p.name = (char)('A' + i); r.points.push_back(p); }
    r.modeMask = 7;
    pvpRegisterRules(id, r);
    return d;
}
