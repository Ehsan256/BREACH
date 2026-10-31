// CLAMP YARD (key "shipment") - ultra-small 34 x 34 m container yard for FFA / short TDM / small domination.
// Layout reference: Shipment (COD-inspired structure only: fenced square yard, central cross, container banks, perimeter loop).
// Original geometry, names and materials.
//
// Plan (x east, z south, y up; playable area x,z in [-17, 17]; perimeter wall inner face at +-17):
//   * central cross   two 4 m lanes (x-lane z in [-2,2], z-lane x in [-2,2]) crossing at (0,0); each lane is zig-zagged by 2.8 m
//                     steel baffles on opposite sides, so neither gives a clean view across the yard
//   * four container banks (NE/NW authored, SW/SE are their 180-degree rotations): closed modules, a roofed module with an open
//                     mouth and a side door, and a walk-through module open at both ends (1.5 m channels between modules)
//   * perimeter loop  4.5 m lanes inside the wall, interrupted by baffles, chain-link corner pockets, a van, a forklift and cover;
//                     it meets the centre at several mouths
//   * two loading docks  1.2 m high concrete decks at the ends of the x-lane, each with two stair flights (rot180 pair)
//   * landmarks       gantry crane north, outside container stacks, yard gate plates
// Hollow containers are built from wall pieces so their interiors are walkable and collision-aligned.
#include "level_kit.h"
#include "level_shipment.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace {
typedef Vec3 V3;
const V3 cRed(0.60f, 0.20f, 0.17f), cBlue(0.20f, 0.31f, 0.52f), cGreen(0.20f, 0.42f, 0.29f), cRust(0.52f, 0.31f, 0.20f),
         cSand(0.70f, 0.60f, 0.38f), cTeal(0.18f, 0.40f, 0.42f), cOrange(0.78f, 0.42f, 0.16f);
const V3 conc(0.60f, 0.61f, 0.60f), concD(0.44f, 0.46f, 0.47f), steel(0.42f, 0.46f, 0.50f), wood(0.62f, 0.48f, 0.30f), yellow(1.15f, 0.92f, 0.28f);
const float CL = 6.1f, CW = 2.44f, CH = 2.6f, HB = 17.0f;

struct Corr { V3 origin, u, outN; float width, height; V3 color; };

struct Builder {
    std::vector<GeoItem> V;
    std::vector<Corr> corr;
    std::vector<V3> hollowLamps;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    // hollow container along x. openDir -1/+1 = which end is open, 2 = both, 0 = none; doorSide -1/+1 = long side with a 1.4 m door (0 none).
    // rot: build the 180-degree rotated copy of the same description.
    void hollow(const std::string& id, float cx, float cz, int openDir, int doorSide, float doorOff, V3 col, bool rot) {
        if (rot) { cx = -cx; cz = -cz; if (openDir != 2) openDir = -openDir; doorSide = -doorSide; doorOff = CL - doorOff - 1.4f; }
        const float T = 0.12f, WH = CH - T;
        for (int s = -1; s <= 1; s += 2) {
            V3 p(cx, 0, cz + s * (CW * 0.5f - T * 0.5f));
            GeoItem* g = mk((id + (s < 0 ? "_sa" : "_sb")).c_str(), GC_WALL, GK_WALL, p, 0, V3(CL, WH, T), MAT_METAL, col * 0.85f);
            std::vector<std::pair<float, float>> seg;
            if (doorSide == s) { g->ops.push_back({ doorOff, doorOff + 1.4f, 0, 2.2f }); seg = { { 0.15f, doorOff }, { doorOff + 1.4f, CL - 0.15f } }; }
            else seg = { { 0.15f, CL - 0.15f } };
            V3 face(cx - CL * 0.5f, 0.12f, p.z + s * (T * 0.5f - 0.02f));
            for (auto& sg : seg) if (sg.second - sg.first > 0.3f)
                corr.push_back({ V3(face.x + sg.first, face.y, face.z), V3(1, 0, 0), V3(0, 0, (float)s), sg.second - sg.first, WH - 0.2f, col });
        }
        for (int e = -1; e <= 1; e += 2) {
            if (openDir == e || openDir == 2) continue;
            mk((id + (e < 0 ? "_ea" : "_eb")).c_str(), GC_WALL, GK_WALL, V3(cx + e * (CL * 0.5f - T * 0.5f), 0, cz), 90, V3(CW - 2 * T, WH, T), MAT_METAL, col * 0.78f);
        }
        mk((id + "_roof").c_str(), GC_WALL, GK_SLAB, V3(cx, CH, cz), 0, V3(CL, T, CW), MAT_METAL, col * 0.92f);
        GeoItem* f = mk((id + "_floor").c_str(), GC_FLOOR, GK_SLAB, V3(cx, 0.03f, cz), 0, V3(CL - 0.2f, 0.02f, CW - 0.2f), MAT_METAL, V3(0.24f, 0.25f, 0.26f));
        f->flags = GF_VISUAL_ONLY;
        hollowLamps.push_back(V3(cx, 2.2f, cz));
    }
};
}

void buildLevelShipment(ShipmentCtx& g) {
    Builder B;
    auto& V = B.V;
    auto mk = [&](const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return B.mk(id, c, k, pos, yaw, dim, mat, col); };
    const float WT = 0.6f, WHt = 3.3f;

    // ---------------- ground (visual) + perimeter wall
    { auto* q = mk("sh_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(110, 0.2f, 110), MAT_GROUND, V3(0.58f, 0.57f, 0.52f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("sh_yard", GC_FLOOR, GK_SLAB, V3(0, 0.012f, 0), 0, V3(37, 0.1f, 37), MAT_ASPHALT, V3(0.74f, 0.75f, 0.78f)); q->flags = GF_VISUAL_ONLY; }
    mk("sh_wall_n", GC_WALL, GK_WALL, V3(0, 0, -HB - WT * 0.5f), 0, V3(2 * HB + 2 * WT, WHt, WT), MAT_CONCRETE, concD);
    mk("sh_wall_s", GC_WALL, GK_WALL, V3(0, 0, HB + WT * 0.5f), 0, V3(2 * HB + 2 * WT, WHt, WT), MAT_CONCRETE, concD);
    mk("sh_wall_w", GC_WALL, GK_WALL, V3(-HB - WT * 0.5f, 0, 0), 90, V3(2 * HB, WHt, WT), MAT_CONCRETE, concD);
    mk("sh_wall_e", GC_WALL, GK_WALL, V3(HB + WT * 0.5f, 0, 0), 90, V3(2 * HB, WHt, WT), MAT_CONCRETE, concD);

    // ---------------- half skeleton (NE + NW authored; rot180 copies give SW + SE)
    size_t h0 = V.size();
    // NE bank
    mk("sh_ne1", GC_COVER, GK_CONTAINER, V3(5.0f, 0, -3.22f), 0, V3(CL, CH, CW), MAT_METAL, cRed)->notes = "NE bank, south row, closed";
    mk("sh_ne2", GC_COVER, GK_CONTAINER, V3(11.0f, 0, -5.3f), 90, V3(CL, CH, CW), MAT_METAL, cGreen)->notes = "NE bank, east flank, closed";
    mk("sh_ne4", GC_COVER, GK_CONTAINER, V3(6.68f, 0, -11.28f), 0, V3(CL, CH, CW), MAT_METAL, cSand)->notes = "NE bank, north row (double stack, see below)";
    // NW bank
    mk("sh_nw1", GC_COVER, GK_CONTAINER, V3(-3.22f, 0, -8.0f), 90, V3(CL, CH, CW), MAT_METAL, cBlue)->notes = "NW bank, z-lane flank, closed";
    mk("sh_nw2", GC_COVER, GK_CONTAINER, V3(-9.0f, 0, -3.22f), 0, V3(CL, CH, CW), MAT_METAL, cTeal)->notes = "NW bank, x-lane flank, closed";
    mk("sh_nw4", GC_COVER, GK_CONTAINER, V3(-9.15f, 0, -11.28f), 0, V3(CL, CH, CW), MAT_METAL, cOrange)->notes = "NW bank, north row";
    // lane baffles (2.8 m steel sight walls, collider). x-lane zig-zag, z-lane zig-zag, perimeter baffles.
    mk("sh_bf_x", GC_COVER, GK_WALL, V3(-8.0f, 0, -0.8f), 90, V3(2.4f, 2.8f, 0.3f), MAT_METAL, V3(0.46f, 0.48f, 0.46f))->notes = "x-lane baffle, blocks z -2..0.4; gap on the south side";
    mk("sh_bf_z", GC_COVER, GK_WALL, V3(-0.3f, 0, -9.2f), 0, V3(3.4f, 2.8f, 0.3f), MAT_METAL, V3(0.46f, 0.48f, 0.46f))->notes = "z-lane baffle, gap on the east side";
    mk("sh_bf_n1", GC_COVER, GK_WALL, V3(-3.5f, 0, -15.5f), 90, V3(3.0f, 2.8f, 0.3f), MAT_METAL, V3(0.50f, 0.46f, 0.40f))->notes = "north lane baffle at the wall, gap on the container side";
    mk("sh_bf_n2", GC_COVER, GK_WALL, V3(6.0f, 0, -13.75f), 90, V3(2.5f, 2.8f, 0.3f), MAT_METAL, V3(0.50f, 0.46f, 0.40f))->notes = "north lane baffle on the container side, gap along the wall";
    mk("sh_bf_w", GC_COVER, GK_WALL, V3(13.15f, 0, -5.0f), 0, V3(2.0f, 2.8f, 0.3f), MAT_METAL, V3(0.50f, 0.46f, 0.40f))->notes = "side lane baffle on the container side (pairs with sh_bf_e / its rotation: zig-zag)";
    // chain-link corner pockets
    mk("sh_fence_nw", GC_COVER, GK_CHAINLINK, V3(-15.6f, 0, -12.4f), 0, V3(2.8f, 2.2f, 0.06f), MAT_METAL, steel)->notes = "NW corner pocket screen";
    mk("sh_fence_ne", GC_COVER, GK_CHAINLINK, V3(15.6f, 0, -12.4f), 0, V3(2.8f, 2.2f, 0.06f), MAT_METAL, steel)->notes = "NE corner pocket screen";
    // loose cover
    mk("sh_bf_e", GC_COVER, GK_WALL, V3(15.8f, 0, -8.4f), 0, V3(2.4f, 2.8f, 0.3f), MAT_METAL, V3(0.50f, 0.46f, 0.40f))->notes = "side lane baffle against the wall, 2.4 m gap on the container side; breaks the long N-S view";
    mk("sh_crate_c1", GC_COVER, GK_CRATE, V3(-10.5f, 0, 1.0f), 22, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, wood);
    mk("sh_crate_z", GC_COVER, GK_CRATE, V3(-0.9f, 0, -5.0f), 14, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood);
    mk("sh_barrels_c", GC_PROP, GK_BARREL, V3(1.5f, 0, -1.4f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cOrange)->param = 0;
    mk("sh_barrels_c2", GC_PROP, GK_BARREL, V3(2.2f, 0, -1.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cRust)->param = 1;
    mk("sh_barrel_n", GC_PROP, GK_BARREL, V3(1.0f, 0, -16.2f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cOrange)->param = 2;
    mk("sh_barrel_n2", GC_PROP, GK_BARREL, V3(1.7f, 0, -16.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cRust)->param = 0;
    mk("sh_crate_n", GC_COVER, GK_CRATE, V3(11.8f, 0, -15.9f), 30, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
    // loading dock east end of the x-lane (rot180 copy at the west end)
    mk("sh_dock", GC_FLOOR, GK_SLAB, V3(16.0f, 1.2f, 0), 0, V3(2.0f, 1.2f, 4.0f), MAT_CONCRETE, V3(0.55f, 0.56f, 0.55f))->notes = "solid deck top y 1.2, x 15..17, z -2..2";
    mk("sh_dock_st_n", GC_STAIRS, GK_STAIRS, V3(16.0f, 0, -3.68f), 90, V3(1.6f, 1.2f, 0.0f), MAT_CONCRETE, conc)->notes = "4 risers up to the deck from the north";
    mk("sh_dock_st_s", GC_STAIRS, GK_STAIRS, V3(16.0f, 0, 3.68f), 270, V3(1.6f, 1.2f, 0.0f), MAT_CONCRETE, conc)->notes = "4 risers up to the deck from the south";
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, ROT180, "_r");

    // vehicles (deliberately not rotated copies: van on the north edge, forklift on the south edge)
    mk("sh_van", GC_COVER, GK_CAR, V3(-9.5f, 0, -15.0f), 0, V3(4.8f, 1.9f, 2.0f), MAT_METAL, V3(0.78f, 0.78f, 0.74f))->param = 2;

    // hollow containers (rot180 pairs)
    B.hollow("sh_h_ne", 6.73f, -7.2f, -1, +1, 2.0f, cRust, false);
    B.hollow("sh_h_ne_r", 6.73f, -7.2f, -1, +1, 2.0f, cRust, true);
    B.hollow("sh_h_nw", -9.05f, -7.2f, 2, 0, 0.0f, cGreen * 0.9f, false);
    B.hollow("sh_h_nw_r", -9.05f, -7.2f, 2, 0, 0.0f, cGreen * 0.9f, true);

    // ---------------- volumes
    { auto* v = mk("sh_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-5, 1, 0), 0, V3(4, 2, 4), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("sh_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 0), 0, V3(4, 2, 4), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("sh_dom_c", GC_VOLUME, GK_VOL_DOM, V3(5, 1, 0), 0, V3(4, 2, 4), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("sh_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(60, 6, 60), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = mk("sh_safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-15.2f, 1.2f, 0), 0, V3(3.6f, 2.4f, 30), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    { auto* v = mk("sh_safe_b", GC_VOLUME, GK_VOL_SAFE, V3(15.2f, 1.2f, 0), 0, V3(3.6f, 2.4f, 30), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }

    // ================================================================ build
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x5417C0u;
    g.trav.clear();
    {   std::vector<std::string> probs;
        int np = validateManifest(V, &probs);
        for (auto& p : probs) logLine("[shipment] manifest problem: %s", p.c_str());
        (void)np; }
    {   int cnt[GC_COUNT] = {}, kinds[GK_COUNT] = {};
        for (auto& it : V) { cnt[it.cat]++; kinds[it.kind]++; }
        logLine("[shipment] manifest %d items: wall=%d floor=%d door=%d window=%d stairs=%d cover=%d prop=%d volume=%d | containers=%d fences=%d cars=%d barrels=%d crates=%d",
                (int)V.size(), cnt[GC_WALL], cnt[GC_FLOOR], cnt[GC_DOOR], cnt[GC_WINDOW], cnt[GC_STAIRS], cnt[GC_COVER], cnt[GC_PROP], cnt[GC_VOLUME],
                kinds[GK_CONTAINER], kinds[GK_CHAINLINK], kinds[GK_CAR], kinds[GK_BARREL], kinds[GK_CRATE]); }
    buildManifest(k, V);
    for (const Corr& c : B.corr) k.corrugated(MAT_METAL, c.origin, c.u, V3(0, 1, 0), c.outN, c.width, c.height, 0.4f, 0.06f, c.color, 1.6f);
    for (const V3& p : B.hollowLamps) k.lamps.push_back({ p, V3(0.95f, 0.88f, 0.70f) });

    // double stack landmark on the NE north-row module (+ its rot180 twin): tall solid column, no overhang
    k.container(V3(6.68f, 1.35f + CH, -11.28f), 0, cSand * 0.8f, true);
    k.container(V3(-6.68f, 1.35f + CH, 11.28f), PI, cSand * 0.8f, true);

    // dock rails on the lane side (stairs enter at both ends)
    const V3 railC(0.85f, 0.72f, 0.2f);
    k.railing(V3(15.0f, 1.2f, -2.0f), V3(15.0f, 1.2f, 2.0f), 0.95f, railC, true);
    k.railing(V3(-15.0f, 1.2f, 2.0f), V3(-15.0f, 1.2f, -2.0f), 0.95f, railC, true);
    // crates on the decks
    k.crate(V3(16.2f, 1.2f + 0.5f, 0.4f), 1.0f, 0.3f, true);
    k.crate(V3(-16.2f, 1.2f + 0.5f, -0.4f), 1.0f, 0.3f + PI, true);

    // vehicles / handling equipment
    k.forklift(V3(9.5f, 0, 14.8f), PI * 0.5f, V3(0.9f, 0.62f, 0.12f));
    // crates, pallets, tyres, bins (rot180 copies so both halves play the same)
    for (int s = 1; s >= -1; s -= 2) {
        auto P = [&](float x, float y, float z) { return V3(s * x, y, s * z); };
        float yw = s < 0 ? PI : 0.0f;
        k.pallet(P(11.0f, 0, -1.0f), 0.3f + yw);
        k.crateStack(P(11.8f, 0, 1.0f), 1.0f, 0.2f + yw, 2);
        k.tireStack(P(-13.6f, 0, -14.6f), 3);
        k.pallet(P(3.4f, 0, -15.4f), 1.1f + yw);
        k.trashBin(P(16.4f, 0, -5.4f));
        k.barrelStack(P(-1.5f, 0, -13.4f), 3, 0.4f + yw);
        k.crate(P(-6.4f, 0.55f, -0.4f), 1.1f, 0.5f + yw, true);
        k.drumLying(P(13.6f, 0, 8.4f), 0.7f + yw, V3(0.3f, 0.35f, 0.24f));
    }
    k.hydrant(V3(-16.4f, 0, -12.9f));

    // ---------------- ground detail: yellow lane edges, centre cross, hazard stripes, oil stains (visual, drawn over the asphalt)
    auto line = [&](float x, float z, float sx, float sz, V3 c) { k.plane(MAT_WHITE, V3(x, 0, z), sx, sz, c, 1.0f, 0.03f); };
    for (int s = -1; s <= 1; s += 2) {
        line(s * 12.0f, 0, 0.15f, 12.0f, yellow * 0.9f); line(0, s * 12.0f, 12.0f, 0.15f, yellow * 0.9f);   // lane edge dashes along the wall lanes
        for (int i = 0; i < 4; i++) { line(s * 1.0f, s * (4.0f + i * 1.0f), 0.18f, 0.5f, V3(0.9f, 0.9f, 0.9f)); line(s * (4.0f + i * 1.0f), s * 1.0f, 0.5f, 0.18f, V3(0.9f, 0.9f, 0.9f)); }
        line(s * 15.0f, 0, 0.12f, 4.0f, yellow);                      // dock hazard edge
        k.plane(MAT_WHITE, V3(s * 8.0f, 0, s * 10.0f), 3.2f, 2.0f, V3(0.12f, 0.12f, 0.13f), 1.0f, 0.025f);    // oil stains
        k.plane(MAT_WHITE, V3(s * -13.0f, 0, s * 4.0f), 2.2f, 2.8f, V3(0.14f, 0.14f, 0.15f), 1.0f, 0.025f);
        k.plane(MAT_WHITE, V3(s * 2.0f, 0, s * 6.8f), 1.8f, 1.4f, V3(0.13f, 0.13f, 0.14f), 1.0f, 0.025f);
        for (int i = 0; i < 6; i++) k.box(MAT_WHITE, V3(s * 15.0f, 1.205f, s * (-1.8f + i * 0.72f)), V3(0.1f, 0.01f, 0.36f), (i & 1) ? V3(0.1f, 0.1f, 0.1f) : yellow, false, 1.0f);   // deck edge stripes
    }
    line(0, 0, 4.0f, 0.12f, yellow); line(0, 0, 0.12f, 4.0f, yellow);                                           // point B cross

    // ---------------- original signage: block plates on the wall faces and container flanks
    k.poster(V3(0.0f, 2.3f, -16.97f), 2, 3.0f, 0.6f, V3(0.9f, 0.78f, 0.15f), 1.0f);                           // north gate plate
    k.poster(V3(0.0f, 2.3f, -16.96f), 2, 1.6f, 0.14f, V3(0.12f, 0.12f, 0.12f), 1.0f);
    k.poster(V3(0.0f, 2.3f, 16.97f), 3, 3.0f, 0.6f, V3(0.2f, 0.45f, 0.75f), 1.0f);
    k.poster(V3(-16.97f, 2.3f, -9.0f), 0, 2.4f, 0.55f, V3(0.75f, 0.2f, 0.18f), 1.0f);
    k.poster(V3(16.97f, 2.3f, 9.0f), 1, 2.4f, 0.55f, V3(0.75f, 0.2f, 0.18f), 1.0f);
    k.poster(V3(16.97f, 2.3f, -9.0f), 1, 2.4f, 0.55f, V3(0.2f, 0.45f, 0.75f), 1.0f);
    k.poster(V3(-16.97f, 2.3f, 9.0f), 0, 2.4f, 0.55f, V3(0.2f, 0.45f, 0.75f), 1.0f);
    k.poster(V3(5.5f, 2.0f, -1.98f), 2, 2.0f, 0.4f, V3(0.9f, 0.9f, 0.9f), 1.0f);                              // bay marks on the lane-side container flanks
    k.poster(V3(-5.5f, 2.0f, 1.98f), 3, 2.0f, 0.4f, V3(0.9f, 0.9f, 0.9f), 1.0f);
    k.poster(V3(-9.0f, 2.0f, -1.98f), 2, 1.6f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    k.poster(V3(9.0f, 2.0f, 1.98f), 3, 1.6f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    k.sign(V3(-1.0f, 0, 15.6f), 0.0f, 2.2f, V3(0.9f, 0.78f, 0.15f), V3(0.1f, 0.1f, 0.1f));
    k.sign(V3(1.0f, 0, -15.6f), PI, 2.2f, V3(0.2f, 0.45f, 0.75f), V3(1.0f, 1.0f, 1.0f));

    // ---------------- landmarks outside the playable area (visual only: colliders removed again)
    {
        size_t keep = g.colliders.size();
        k.crane(V3(0, 0, -29.0f), 0.0f, 16.0f, 16.0f, 8.0f, V3(0.78f, 0.55f, 0.12f));
        k.container(V3(-22.0f, 1.35f, 8.0f), 0.0f, cBlue * 0.9f, false);
        k.container(V3(-22.0f, 1.35f + CH, 8.0f), 0.0f, cRed * 0.9f, false);
        k.container(V3(24.0f, 1.35f, -10.0f), 1.6f, cGreen * 0.9f, false);
        k.container(V3(22.0f, 1.35f, 14.0f), 0.0f, cOrange * 0.9f, false);
        k.lampPost(V3(-24.0f, 0, -12.0f), 6.0f, V3(1.4f, 1.3f, 1.0f), false);
        g.colliders.resize(keep);
    }

    long triCount = 0; int drawCalls = 0;
    for (int i = 0; i < MAT_COUNT; i++) if (!k.mb[i].indices.empty()) { drawCalls++; triCount += (long)k.mb[i].indices.size() / 3; }
    k.finish(g.meshes);
    g.trav.addSafetyFloor(-HB - 6, -HB - 6, HB + 6, HB + 6, -0.6f);
    Vec3 es[12];
    for (int i = 0; i < g.enemyCount && i < 12; i++) es[i] = g.enemySpawns[i];
    k.validate("shipment", g.playerSpawn, es, g.enemyCount);

    if (getenv("MW4_SHIPMENT_DUMP")) {   // ASCII plan at 0.5 m (colliders grown by the 0.34 m player radius; '#' blocked, 'S' stairs/low, '.' free), north at the top
        for (int r = 0; r < 68; r++) {
            std::string row;
            float z = -17.0f + (r + 0.5f) * 0.5f;
            for (int c = 0; c < 68; c++) {
                float x = -17.0f + (c + 0.5f) * 0.5f;
                char ch = '.';
                for (auto& b : g.colliders) {
                    if (x > b.mn.x - 0.34f && x < b.mx.x + 0.34f && z > b.mn.z - 0.34f && z < b.mx.z + 0.34f && b.mx.y > 0.5f && b.mn.y < 1.8f) { ch = b.mx.y < 1.3f && b.mn.y < 0.05f ? 'S' : '#'; break; }
                }
                row += ch;
            }
            logLine("[shipdump] %s", row.c_str());
        }
        for (int r = 0; r < 34; r++) {   // exact 1 m grid, the same cell centres the --maptest route search uses
            std::string row;
            float z = -17.0f + r + 0.5f;
            for (int c = 0; c < 34; c++) {
                float x = -17.0f + c + 0.5f;
                char ch = '.';
                for (auto& b : g.colliders)
                    if (x > b.mn.x - 0.34f && x < b.mx.x + 0.34f && z > b.mn.z - 0.34f && z < b.mx.z + 0.34f && b.mx.y > 0.5f && b.mn.y < 1.8f) { ch = '#'; break; }
                row += ch;
            }
            logLine("[shipgrid] %s", row.c_str());
        }
    }
    // frame-time proxy (colliders + draw calls + triangles), logged on every build; compare with the "[level night]" line LevelKit::validate logs
    logLine("[shipment] perf: colliders=%d draw calls=%d triangles=%ld lamps=%d", (int)g.colliders.size(), drawCalls, triCount, (int)g.lamps.size());
}

// MapDef registration (called once from mapdef.cpp's registry build with the id the map gets)
void shipmentMapDef(MapDef& d, int id, void (*build)(Game&)) {
    d.id = id; d.key = "shipment"; d.name = "CLAMP YARD"; d.build = build;
    d.bounds = { -17, -17, 17, 17 };
    d.light = { Vec3(0.66f, 0.70f, 0.74f), 0.0050f, normalize(Vec3(-0.42f, 0.74f, 0.38f)), Vec3(1.12f, 1.08f, 1.00f), Vec3(0.34f, 0.35f, 0.37f), 0.0f, false, 4, 1.0f, 5.0f, 0.8f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    // team A west lane + corner pockets, team B is the 180-degree rotation
    d.teamA = { {-15.2f, 0, -6.6f}, {-15.2f, 0, -10.2f}, {-15.4f, 0, -15.0f}, {-15.2f, 0, 6.6f}, {-15.2f, 0, 10.2f}, {-15.4f, 0, 15.0f} };
    for (auto& p : d.teamA) d.teamB.push_back(Vec3(-p.x, p.y, -p.z));
    d.playerSpawn = Vec3(0, 0, 0);
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[3]; d.lanSpawns[3] = d.teamB[3];
    d.lanSpawns[4] = d.teamA[1]; d.lanSpawns[5] = d.teamB[1]; d.lanSpawns[6] = d.teamA[4]; d.lanSpawns[7] = d.teamB[4]; d.lanSpawns[8] = d.teamA[2];
    d.ffaSpawns = { {-15.4f, 0, -15.0f}, {15.4f, 0, -15.0f}, {-15.4f, 0, 15.0f}, {15.4f, 0, 15.0f}, {-16.1f, 0, -8.4f}, {16.1f, 0, 8.4f},
                    {-13.5f, 0, 10.6f}, {13.5f, 0, -10.6f}, {-1.4f, 0, -15.6f}, {1.4f, 0, 15.6f}, {9.5f, 0, -15.6f}, {-9.5f, 0, 15.6f} };
    d.domPoints = { Vec3(-5, 0, 0), Vec3(0, 0, 0), Vec3(5, 0, 0) };
    d.meta = { "amb_shipment_port_gulls_cranes", "thumb_shipment", "Tiny walled container yard: crossing lanes, container banks and a tight perimeter loop.", "tiny|chaos|day" };

    PvpRules r;
    r.modeMask = 7;
    r.scoreLimit[PVP_TDM] = 50; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    r.timeLimit[PVP_TDM] = 420; r.timeLimit[PVP_FFA] = 420; r.timeLimit[PVP_DOM] = 480;
    r.protectTime = 2.0f; r.respawnDelay = 2.0f; r.dangerRadius = 7.5f; r.losRange = 45.0f;
    r.captureTime = 6.0f;
    for (auto& p : d.teamA) r.team[0].push_back({ p, 0.0f });
    for (auto& p : d.teamB) r.team[1].push_back({ p, 3.14159265f });
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, 0.0f });
    r.fallback = { { Vec3(-16.1f, 0, -8.4f), 0.0f }, { Vec3(16.1f, 0, 8.4f), 3.14159265f }, { Vec3(-1.4f, 0, -15.6f), 0.0f }, { Vec3(1.4f, 0, 15.6f), 0.0f } };
    const char nm[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = 2.0f; pt.name = nm[i]; r.points.push_back(pt); }
    { std::string err; if (!pvpValidateRules(r, err)) logLine("[shipment] PvpRules check FAILED: %s", err.c_str()); else logLine("[shipment] PvpRules check ok (id %d)", id); }
    pvpRegisterRules(id, r);
}
