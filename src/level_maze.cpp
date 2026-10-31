// CARGO KNOT (key "maze") - compact 42 x 42 m freight sorting yard for FFA / short TDM / small domination (also co-op / zombie).
// Layout reference: COD-inspired tiny container-yard arena (outer ring, four pockets, open centre). Original geometry, names and materials.
//
// Plan (x east, z south, y up; playable area x,z in [-21, 21]; perimeter wall inner face at +-21):
//   * outer ring  3 m lanes inside the wall, chopped by full-lane steel panels and two centre hoardings so it is never one sprint
//   * north pocket  two closed containers with a 2.0 m passage between them (centred on x = 0), crate stagger at the north mouth
//   * south pocket  maintenance shed (9 x 7 m), two doors on different walls, windows with 1.0 m sills, waist-high interior cover
//   * west pocket   angled steel barrier + low cargo stacks = close zigzag (domination point A)
//   * east pocket   covered loading bay, one 2.2 m door on the north wall + one broad 6.4 m exit towards the centre (domination point C)
//   * centre        10 x 10 m loading square with low cover on offset corners (domination point B)
//   * dock          one 1.5 m loading dock in the south-west, two stair access points, walled on the sides that look into the yard
//   * south-east    stacked container block with the dock's footprint (no second platform, keeps travel times even)
// Hollow containers are built from wall pieces (open end / side door) so their interiors are walkable and collision-aligned.
// All sizes are estimates scaled to our metre scale (player 1.8 m, 0.3 m stair riser, 6.1 x 2.44 x 2.6 m container).
#define private public
#include "level_kit.h"
#undef private
#include "mapdef.h"
#include "pvp.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace {
typedef Vec3 V3;
const V3 cRed(0.60f, 0.20f, 0.17f), cBlue(0.20f, 0.31f, 0.52f), cGreen(0.20f, 0.42f, 0.29f), cRust(0.52f, 0.31f, 0.20f),
         cSand(0.70f, 0.60f, 0.38f), cGrey(0.46f, 0.49f, 0.52f), cTeal(0.18f, 0.40f, 0.42f), cOrange(0.78f, 0.42f, 0.16f);
const V3 conc(0.60f, 0.61f, 0.60f), concD(0.44f, 0.46f, 0.47f), steel(0.42f, 0.46f, 0.50f), wood(0.62f, 0.48f, 0.30f), yellow(1.15f, 0.92f, 0.28f);
const float CL = 6.1f, CW = 2.44f, CH = 2.6f;
const float PI_F = 3.14159265f;

struct Corr { V3 origin, u, outN; float width, height; V3 color; };

struct Builder {
    std::vector<GeoItem> V;
    std::vector<Corr> corr;
    GeoItem* mk(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    // hollow container: openDir -1/+1 = which long-axis end is open (0 = both closed); doorSide -1/+1 = long side with a door (0 none)
    void hollow(const std::string& id, float cx, float cz, bool alongX, int openDir, int doorSide, float doorOff, V3 col) {
        const float yawL = alongX ? 0.0f : 90.0f, yawE = alongX ? 90.0f : 0.0f, T = 0.12f, WH = CH - T;
        for (int s = -1; s <= 1; s += 2) {
            V3 p = alongX ? V3(cx, 0, cz + s * (CW * 0.5f - T * 0.5f)) : V3(cx + s * (CW * 0.5f - T * 0.5f), 0, cz);
            GeoItem* g = mk(id + (s < 0 ? "_sa" : "_sb"), GC_WALL, GK_WALL, p, yawL, V3(CL, WH, T), MAT_METAL, col * 0.85f);
            if (doorSide == s) g->ops.push_back({ doorOff, doorOff + 1.4f, 0, 2.2f });
            V3 u = alongX ? V3(1, 0, 0) : V3(0, 0, 1), out = alongX ? V3(0, 0, (float)s) : V3((float)s, 0, 0);
            V3 face = p + out * (T * 0.5f - 0.02f) - u * (CL * 0.5f - 0.15f);
            corr.push_back({ V3(face.x, 0.12f, face.z), u, out, CL - 0.3f, WH - 0.2f, col });
        }
        for (int e = -1; e <= 1; e += 2) {
            if (openDir == e) continue;
            V3 p = alongX ? V3(cx + e * (CL * 0.5f - T * 0.5f), 0, cz) : V3(cx, 0, cz + e * (CL * 0.5f - T * 0.5f));
            mk(id + (e < 0 ? "_ea" : "_eb"), GC_WALL, GK_WALL, p, yawE, V3(CW - 2 * T, WH, T), MAT_METAL, col * 0.78f);
        }
        mk(id + "_roof", GC_WALL, GK_SLAB, V3(cx, CH, cz), yawL, V3(CL, T, CW), MAT_METAL, col * 0.92f);
        GeoItem* f = mk(id + "_floor", GC_FLOOR, GK_SLAB, V3(cx, 0.03f, cz), yawL, V3(CL - 0.2f, 0.02f, CW - 0.2f), MAT_METAL, V3(0.20f, 0.21f, 0.22f));
        f->flags = GF_VISUAL_ONLY; f->notes = "dark steel floor, no collider";
    }
};

// ---------------------------------------------------------------- spawn / objective data (shared by the MapDef entry and the builder)
const V3 kTeamA[6] = { V3(-19.5f, 0, -18.0f), V3(-16.5f, 0, -19.5f), V3(-19.5f, 0, -14.5f), V3(-12.5f, 0, -19.5f), V3(-19.5f, 0, 10.5f), V3(-17.0f, 0, 19.5f) };
const V3 kFfa[12] = { V3(-19.5f, 0, -18.0f), V3(19.5f, 0, -18.0f), V3(-19.5f, 0, -12.5f), V3(19.5f, 0, -12.5f), V3(-12.5f, 0, -19.5f), V3(12.5f, 0, -19.5f),
                      V3(-19.5f, 0, 10.5f), V3(19.5f, 0, 10.5f), V3(-17.0f, 0, 19.5f), V3(17.0f, 0, 19.5f), V3(4.5f, 0, -19.5f), V3(-4.5f, 0, 19.5f) };
const V3 kDom[3] = { V3(-10.5f, 0, 0.8f), V3(0, 0, 0), V3(10.5f, 0, 0.8f) };
}

void buildLevelMaze(Game& g) {
    Builder B;
    auto& V = B.V;
    auto mk = [&](const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return B.mk(id, c, k, pos, yaw, dim, mat, col); };
    const float H = 21.0f, WT = 0.6f, WHt = 3.4f;

    // ---------------- ground (visual only) + perimeter
    { auto* q = mk("mz_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(130, 0.2f, 130), MAT_GROUND, V3(0.62f, 0.60f, 0.55f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("mz_yard", GC_FLOOR, GK_SLAB, V3(0, 0.012f, 0), 0, V3(46, 0.1f, 46), MAT_ASPHALT, V3(0.74f, 0.75f, 0.78f)); q->flags = GF_VISUAL_ONLY; }
    mk("mz_wall_n", GC_WALL, GK_WALL, V3(0, 0, -H - WT * 0.5f), 0, V3(2 * H + 2 * WT, WHt, WT), MAT_CONCRETE, concD);
    mk("mz_wall_s", GC_WALL, GK_WALL, V3(0, 0, H + WT * 0.5f), 0, V3(2 * H + 2 * WT, WHt, WT), MAT_CONCRETE, concD);
    mk("mz_wall_w", GC_WALL, GK_WALL, V3(-H - WT * 0.5f, 0, 0), 90, V3(2 * H, WHt, WT), MAT_CONCRETE, concD);
    mk("mz_wall_e", GC_WALL, GK_WALL, V3(H + WT * 0.5f, 0, 0), 90, V3(2 * H, WHt, WT), MAT_CONCRETE, concD);

    // ---------------- x = 0 column (self-symmetric): north pocket pair, hoardings, south shed
    mk("mz_npA", GC_COVER, GK_CONTAINER, V3(-2.22f, 0, -11.0f), 90, V3(CL, CH, CW), MAT_METAL, cRed)->notes = "north pocket, west module";
    mk("mz_npB", GC_COVER, GK_CONTAINER, V3(2.22f, 0, -11.0f), 90, V3(CL, CH, CW), MAT_METAL, cBlue)->notes = "north pocket, east module; 2.0 m passage x -1..1";
    mk("mz_np_crate", GC_COVER, GK_CRATE, V3(3.4f, 0, -15.6f), 20, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood)->notes = "stagger at the passage's north mouth";
    mk("mz_hoard_n", GC_WALL, GK_WALL, V3(0, 0, -18.5f), 90, V3(5.0f, 2.8f, 0.4f), MAT_METAL, V3(0.55f, 0.57f, 0.56f))->notes = "north hoarding z -21..-16, breaks the ring";
    mk("mz_hoard_s", GC_WALL, GK_WALL, V3(0, 0, 17.95f), 90, V3(6.1f, 2.8f, 0.4f), MAT_METAL, V3(0.55f, 0.57f, 0.56f))->notes = "south hoarding z 14.9..21, abuts the shed";
    { auto* s = mk("mz_shed", GC_WALL, GK_HOUSE, V3(0, 0, 11.5f), 0, V3(9, 3.2f, 7), MAT_CONCRETE, V3(0.58f, 0.57f, 0.52f)); s->param = 1;
      s->ops = { { 1.0f, 3.0f, 0, 2.3f, 0 }, { 6.0f, 8.0f, 0, 2.3f, 1 }, { 2.2f, 3.6f, 1.0f, 2.2f, 2 }, { 4.6f, 6.0f, 1.0f, 2.2f, 2 }, { 2.2f, 3.6f, 1.0f, 2.2f, 3 }, { 4.6f, 6.0f, 1.0f, 2.2f, 3 } };
      s->notes = "maintenance shed x -4.5..4.5, z 8..15; north door x -3.5..-1.5, south door x 1.5..3.5; 4 windows, sill 1.0"; }
    mk("mz_shed_c1", GC_COVER, GK_BOX, V3(-2.2f, 0, 10.0f), 0, V3(1.8f, 1.0f, 0.9f), MAT_WOOD, wood)->notes = "waist-high workbench";
    mk("mz_shed_c2", GC_COVER, GK_BOX, V3(0.9f, 0, 12.8f), 0, V3(0.9f, 1.0f, 2.0f), MAT_METAL, steel)->notes = "waist-high tool cabinet";
    mk("mz_shed_c3", GC_COVER, GK_CRATE, V3(-2.6f, 0, 13.4f), 25, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood);
    mk("mz_shed_c4", GC_COVER, GK_BOX, V3(0.2f, 0, 9.4f), 0, V3(0.9f, 1.0f, 0.9f), MAT_WOOD, wood * 0.9f)->notes = "waist-high crate between the doors";
    mk("mz_loading_cabinet",GC_COVER,GK_BOX,V3(0,0,5.4f),0,V3(1.4f,2.1f,1.4f),MAT_METAL,cGrey)->notes="packed loading cabinet breaks the south cross-yard view without using opaque chainlink";

    // ---------------- west pocket (domination A): angled barrier + low cargo stacks = zigzag (unmirrored, the east side is the bay)
    mk("mz_wp_stackA", GC_COVER, GK_CRATE, V3(-9.4f, 0, 2.8f), 12, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
    mk("mz_wp_stackC", GC_COVER, GK_BOX, V3(-14.8f, 0, 3.2f), 0, V3(2.4f, 1.1f, 1.2f), MAT_WOOD, wood * 0.9f)->notes = "low pallet stack";
    mk("mz_wp_stackD", GC_COVER, GK_BOX, V3(-7.2f, 0, -3.6f), 90, V3(2.2f, 1.1f, 1.1f), MAT_METAL, cOrange * 0.8f)->notes = "low cargo block";
    mk("mz_wp_stackE", GC_COVER, GK_BOX, V3(-16.4f, 0, -0.6f), 90, V3(2.0f, 1.1f, 1.0f), MAT_WOOD, wood * 0.85f)->notes = "low stack on the ring side of the zigzag";

    // ---------------- east pocket (domination C): covered loading bay with a door + a broad exit
    { auto* b = mk("mz_bay", GC_WALL, GK_HOUSE, V3(12.0f, 0, 0), 0, V3(8, 3.4f, 8), MAT_CONCRETE, V3(0.56f, 0.55f, 0.50f)); b->param = 1;
      b->ops = { { 2.8f, 5.0f, 0, 2.4f, 0 }, { 0.8f, 7.2f, 0, 3.0f, 2 }, { 5.2f, 6.6f, 1.0f, 2.2f, 1 } };
      b->notes = "loading bay x 8..16, z -4..4: 2.2 m door north, 6.4 m exit west, window south; roofed"; }
    mk("mz_bay_pallets", GC_COVER, GK_BOX, V3(13.6f, 0, 2.2f), 0, V3(1.6f, 1.1f, 1.6f), MAT_WOOD, wood)->notes = "pallet stack inside the bay";
    mk("mz_bay_rack", GC_COVER, GK_BOX, V3(14.8f, 0, -2.0f), 0, V3(0.7f, 1.8f, 2.6f), MAT_METAL, steel)->notes = "steel parts rack";

    // ---------------- west half skeleton (mirrored to the east): centre cover, ring chicanes, containers, props
    size_t h0 = V.size();
    mk("mz_ctr_j1", GC_COVER, GK_JERSEY, V3(-3.4f, 0, -3.6f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    mk("mz_ctr_p1", GC_COVER, GK_CRATE, V3(-1.6f, 0, -1.6f), 18, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood);
    mk("mz_ctr_p2", GC_COVER, GK_CRATE, V3(-3.0f, 0, 3.6f), -14, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood * 0.92f);
    mk("mz_ctr_j2", GC_COVER, GK_JERSEY, V3(-1.2f, 0, 4.6f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    // ring chicanes (full-lane steel panels on the north and south lanes)
    mk("mz_ch_n", GC_COVER, GK_WALL, V3(-8.5f, 0, -19.8f), 90, V3(2.4f, 2.6f, 0.25f), MAT_METAL, cGrey)->notes = "north ring chicane, 1.4 m kick to the container";
    mk("mz_ch_s", GC_COVER, GK_WALL, V3(-8.5f, 0, 20.0f), 90, V3(2.0f, 2.6f, 0.25f), MAT_METAL, cGrey)->notes = "south ring chicane";
    // closed container modules
    mk("mz_w1", GC_COVER, GK_CONTAINER, V3(-16.9f, 0, -8.8f), 90, V3(CL, CH, CW), MAT_METAL, cRed);
    mk("mz_w2", GC_COVER, GK_CONTAINER, V3(-11.0f, 0, -15.4f), 0, V3(CL, CH, CW), MAT_METAL, cBlue);
    mk("mz_w4", GC_COVER, GK_CONTAINER, V3(-7.2f, 0, 14.2f), 90, V3(CL, CH, CW), MAT_METAL, cGreen);
    mk("mz_w5", GC_COVER, GK_CONTAINER, V3(-6.6f, 0, -6.0f), 0, V3(CL, CH, CW), MAT_METAL, cSand)->notes = "inner module west of the loading square";
    B.hollow("mz_h1", -10.2f, -10.8f, true, -1, 0, 0, cRust);                 // open west end
    B.hollow("mz_h2", -12.0f, 8.4f, false, 1, -1, 1.6f, cTeal);               // open south end + west side door
    // props
    mk("mz_w_barrel1", GC_PROP, GK_BARREL, V3(-19.6f, 0, -4.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cOrange)->param = 0;
    mk("mz_w_crates", GC_COVER, GK_CRATE, V3(-4.4f, 0, -10.8f), 40, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, wood);
    mk("mz_w_fence", GC_COVER, GK_CHAINLINK, V3(-18.0f, 0, 3.0f), 90, V3(5.0f, 2.2f, 0.06f), MAT_METAL, steel)->notes = "ring-side chain-link screen (player blocking, see-through)";
    mk("mz_w_jersey", GC_COVER, GK_JERSEY, V3(-15.2f, 0, -19.2f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_X, "_e");

    // ---------------- low loading dock (south-west), two stair access points
    mk("mz_dock", GC_FLOOR, GK_SLAB, V3(-15.0f, 1.5f, 14.9f), 0, V3(6.0f, 1.5f, 5.8f), MAT_CONCRETE, V3(0.55f, 0.56f, 0.55f))->notes = "solid dock block top y 1.5, x -18..-12, z 12..17.8";
    mk("mz_dock_st_n", GC_STAIRS, GK_STAIRS, V3(-15.3f, 0, 9.9f), 90, V3(1.8f, 1.5f, 0.6f), MAT_CONCRETE, conc)->notes = "5 risers from the north";
    mk("mz_dock_st_e", GC_STAIRS, GK_STAIRS, V3(-9.9f, 0, 14.5f), 180, V3(1.8f, 1.5f, 0.6f), MAT_CONCRETE, conc)->notes = "5 risers from the east";
    // shield walls on the two edges that look into the yard (stair mouths stay open): the platform sees the ring, not the whole map
    mk("mz_dock_wn1", GC_WALL, GK_WALL, V3(-17.1f, 1.5f, 12.15f), 0, V3(1.8f, 2.3f, 0.3f), MAT_METAL, cGrey);
    mk("mz_dock_wn2", GC_WALL, GK_WALL, V3(-13.2f, 1.5f, 12.15f), 0, V3(2.4f, 2.3f, 0.3f), MAT_METAL, cGrey);
    mk("mz_dock_we1", GC_WALL, GK_WALL, V3(-12.15f, 1.5f, 12.8f), 90, V3(1.6f, 2.3f, 0.3f), MAT_METAL, cGrey);
    mk("mz_dock_we2", GC_WALL, GK_WALL, V3(-12.15f, 1.5f, 16.6f), 90, V3(2.4f, 2.3f, 0.3f), MAT_METAL, cGrey);
    mk("mz_dock_crate", GC_COVER, GK_CRATE, V3(-16.4f, 1.5f, 16.2f), 20, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood)->notes = "cover on the platform";
    // south-east block: same footprint as the dock, two stacked container layers (landmark + even travel times)
    mk("mz_se1", GC_COVER, GK_CONTAINER, V3(15.0f, 0, 13.3f), 0, V3(CL, CH, CW), MAT_METAL, cOrange);
    mk("mz_se2", GC_COVER, GK_CONTAINER, V3(15.0f, 0, 16.1f), 0, V3(CL, CH, CW), MAT_METAL, cTeal);

    // ---------------- volumes (data only; the traversal kill floor is added below)
    for (int i = 0; i < 3; i++) {
        char id[16]; snprintf(id, sizeof id, "mz_dom_%c", 'a' + i);
        auto* v = mk(id, GC_VOLUME, GK_VOL_DOM, V3(kDom[i].x, 1, kDom[i].z), 0, V3(7, 2, 7), MAT_WHITE, V3(1, 1, 1)); v->flags = 0;
    }
    { auto* v = mk("mz_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(100, 6, 100), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }

    // ================================================================ build
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x3A2E71u;
    g.trav.clear();
    std::vector<std::string> problems;
    if (validateManifest(V, &problems)) for (auto& p : problems) logLine("[maze] manifest problem: %s", p.c_str());
    buildManifest(k, V);
    for (const Corr& c : B.corr) k.corrugated(MAT_METAL, c.origin, c.u, V3(0, 1, 0), c.outN, c.width, c.height, 0.4f, 0.06f, c.color, 1.6f);

    // angled zigzag barrier (38 degrees) with tight chunked colliders instead of one fat AABB
    {
        const V3 c(-13.4f, 1.2f, -2.4f), sz(5.0f, 2.4f, 0.25f);
        const float yaw = -38.0f * PI_F / 180.0f;
        k.boxM(MAT_METAL, matTY(c, yaw), sz, V3(0.46f, 0.38f, 0.30f), 2.4f);
        k.colYawChunks(c, sz, yaw, 5, 0);
    }
    // double-stack landmarks: a second module sits on the first (solid column, no overhang)
    k.container(V3(15.0f, 1.35f + CH, 13.3f), 0, cOrange * 0.85f, true);
    k.container(V3(15.0f, 1.35f + CH, 16.1f), 0, cTeal * 0.85f, true);
    k.container(V3(-7.2f, 1.35f + CH, 14.2f), -PI_F * 0.5f, cGreen * 0.85f, true);
    k.container(V3(7.2f, 1.35f + CH, 14.2f), -PI_F * 0.5f, cGreen * 0.85f, true);

    // dock rails on the two open sides (west / south); the yard-facing sides are walled
    const V3 railC(0.85f, 0.72f, 0.2f);
    k.railing(V3(-18.0f, 1.5f, 12.0f), V3(-18.0f, 1.5f, 17.8f), 0.95f, railC, true);
    k.railing(V3(-18.0f, 1.5f, 17.8f), V3(-12.0f, 1.5f, 17.8f), 0.95f, railC, true);

    // ---------------- painted markings (visual): centre square, lane lines, oil stains
    auto line = [&](float x, float z, float sx, float sz, V3 c) { k.plane(MAT_WHITE, V3(x, 0, z), sx, sz, c, 1.0f, 0.03f); };
    line(0, -5.0f, 10.0f, 0.18f, yellow); line(0, 5.0f, 10.0f, 0.18f, yellow); line(-5.0f, 0, 0.18f, 10.0f, yellow); line(5.0f, 0, 0.18f, 10.0f, yellow);
    for (int i = -4; i <= 4; i += 2) line((float)i, -5.0f, 0.5f, 0.5f, V3(0.9f, 0.9f, 0.9f));
    for (int s = -1; s <= 1; s += 2) {
        line(s * 19.6f, -17.0f, 0.15f, 5.0f, yellow * 0.9f); line(s * 19.6f, 17.0f, 0.15f, 5.0f, yellow * 0.9f);
        k.plane(MAT_WHITE, V3(s * 15.0f, 0, s * 4.5f), 3.6f, 2.4f, V3(0.12f, 0.12f, 0.13f), 1.0f, 0.025f);
        k.plane(MAT_WHITE, V3(s * 2.0f, 0, s * 17.5f), 2.6f, 1.8f, V3(0.14f, 0.14f, 0.15f), 1.0f, 0.025f);
    }
    // ---------------- original signage (plain colour plates / stripes, no text, no real-world marks)
    k.poster(V3(0.0f, 2.45f, 7.97f), 3, 2.4f, 0.55f, V3(0.9f, 0.78f, 0.15f), 1.0f);                  // shed plate, north face
    k.poster(V3(0.0f, 2.1f, 7.96f), 3, 1.2f, 0.12f, V3(0.12f, 0.12f, 0.12f), 1.0f);
    k.poster(V3(11.9f, 2.9f, -4.03f), 3, 3.0f, 0.5f, V3(0.2f, 0.45f, 0.75f), 1.0f);                  // bay plate
    k.poster(V3(11.9f, 2.9f, -4.06f), 3, 0.5f, 0.3f, V3(1.0f, 1.0f, 1.0f), 1.0f);
    k.poster(V3(-20.97f, 2.2f, 0.0f), 0, 2.2f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);                  // gate plates on the perimeter wall
    k.poster(V3(20.97f, 2.2f, 0.0f), 1, 2.2f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    k.poster(V3(-10.0f, 2.2f, -20.97f), 2, 2.2f, 0.5f, V3(0.75f, 0.2f, 0.18f), 1.0f);
    k.poster(V3(10.0f, 2.2f, 20.97f), 3, 2.2f, 0.5f, V3(0.2f, 0.45f, 0.75f), 1.0f);
    k.poster(V3(0.21f, 2.2f, -18.5f), 0, 2.2f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);                  // hoarding plates (x faces of the centre panels)
    k.poster(V3(0.21f, 2.2f, 18.0f), 0, 2.2f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    k.sign(V3(-1.6f, 0, -6.4f), 0, 2.2f, V3(0.9f, 0.78f, 0.15f), V3(0.1f, 0.1f, 0.1f));

    // ---------------- loose props (own tight colliders)
    k.forklift(V3(16.2f, 0, 7.6f), 0.0f, V3(0.9f, 0.62f, 0.12f));
    k.pallet(V3(-1.8f, 0, -17.2f), 0.3f); k.pallet(V3(14.0f, 0, -18.4f), 1.2f);
    k.crateStack(V3(17.6f, 0, -9.0f), 1.0f, 0.2f, 2);
    k.crateStack(V3(-19.5f, 0, -1.5f), 1.2f, 0.1f, 2); k.crateStack(V3(19.5f, 0, 1.5f), 1.2f, -0.1f, 2);   // tall lane breakers on the west / east ring
    k.barrelStack(V3(-19.3f, 0, -6.4f), 3, 0.0f);
    k.barrel(V3(18.6f, 0, 5.2f), 1, true); k.barrel(V3(19.6f, 0, 5.9f), 2, true);
    k.tireStack(V3(5.4f, 0, 18.4f), 3);
    k.trashBin(V3(-19.8f, 0, 6.6f));
    k.hydrant(V3(20.2f, 0, -2.0f));
    // outside the wall: crane and light mast silhouettes (landmarks over the 3.4 m wall; colliders sit beyond the playable bounds)
    k.crane(V3(0, 0, -29.0f), 0.0f, 16.0f, 16.0f, 8.0f, V3(0.78f, 0.55f, 0.12f));
    k.lampPost(V3(-24.0f, 0, 12.0f), 6.0f, V3(1.4f, 1.3f, 1.0f), false);
    k.lampPost(V3(24.0f, 0, -12.0f), 6.0f, V3(1.4f, 1.3f, 1.0f), false);

    k.finish(g.levelMeshes);
    g.trav.addSafetyFloor(-H - 6, -H - 6, H + 6, H + 6, -0.6f);

    if (getenv("MW4_MAZE_DUMP")) {          // developer aid: 0.5 m ASCII plan of everything that blocks a walker, north (z -22) at the top
        const int N = 88;
        for (int rz = 0; rz < N; rz++) {
            std::string row;
            for (int rx = 0; rx < N; rx++) {
                float x = -22.0f + rx * 0.5f, z = -22.0f + rz * 0.5f;
                char ch = '.';
                for (const AABB& b : g.colliders) {
                    if (x + 0.5f <= b.mn.x || x >= b.mx.x || z + 0.5f <= b.mn.z || z >= b.mx.z) continue;
                    if (b.mx.y < 0.2f) continue;
                    if (b.mn.y >= 2.0f) { if (ch == '.') ch = '^'; continue; }
                    if (b.mn.y > 0.2f) { if (ch == '.') ch = 'p'; continue; }
                    ch = b.mx.y < 1.3f ? 'o' : '#';
                }
                row += ch;
            }
            logLine("[mazemap] %02d %s", rz, row.c_str());
        }
    }
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    k.validate("maze", g.playerSpawn, es, g.enemySpawnCount);
}

// Fills the registry entry (called from mapdef.cpp with d.id already set) and registers the PvP rules for it.
void mazeFillMapDef(MapDef& d) {
    d.key = "maze"; d.name = "CARGO KNOT"; d.hidden = false; d.build = [](Game& g) { buildLevelMaze(g); };
    d.bounds = { -21, -21, 21, 21 };
    d.light = { Vec3(0.62f, 0.66f, 0.70f), 0.0040f, normalize(Vec3(-0.50f, 0.62f, 0.45f)), Vec3(1.22f, 1.17f, 1.06f), Vec3(0.30f, 0.31f, 0.33f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    for (int i = 0; i < 6; i++) { d.teamA.push_back(kTeamA[i]); d.teamB.push_back(Vec3(-kTeamA[i].x, 0, kTeamA[i].z)); }
    for (int i = 0; i < 12; i++) d.ffaSpawns.push_back(kFfa[i]);
    for (int i = 0; i < 3; i++) d.domPoints.push_back(kDom[i]);
    d.playerSpawn = Vec3(0, 0, 2.6f);                          // co-op: start mid-yard, zombies come from the ring
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    const Vec3 coop[7] = { {-2.0f, 0, 2.2f}, {2.0f, 0, 2.2f}, {-3.6f, 0, 0.6f}, {3.6f, 0, 0.6f}, {-1.0f, 0, -3.2f}, {1.0f, 0, -3.2f}, {0.0f, 0, 0.8f} };
    for (int i = 0; i < 7; i++) d.lanSpawns[2 + i] = coop[i];
    d.meta = { "amb_maze_yard_wind_cranes", "thumb_maze", "Tiny freight yard: containers, a shed, a bay and a loading dock.", "small|tight|day" };

    PvpRules r;
    r.modeMask = 7;
    r.scoreLimit[PVP_TDM] = 40; r.scoreLimit[PVP_FFA] = 20; r.scoreLimit[PVP_DOM] = 120;
    r.timeLimit[PVP_TDM] = 420; r.timeLimit[PVP_FFA] = 420; r.timeLimit[PVP_DOM] = 480;
    r.dangerRadius = 8.0f;
    for (int i = 0; i < 6; i++) {
        PvpSpawn a; a.pos = d.teamA[i]; a.yaw = 0.0f;      // faces east
        PvpSpawn b; b.pos = d.teamB[i]; b.yaw = PI_F;      // faces west
        r.team[0].push_back(a); r.team[1].push_back(b);
    }
    for (int i = 0; i < 12; i++) { PvpSpawn s; s.pos = kFfa[i]; s.yaw = kFfa[i].x < 0 ? 0.0f : PI_F; r.ffa.push_back(s); }
    for (int i = 0; i < 4; i++) { PvpSpawn s; s.pos = Vec3(i < 2 ? -1.0f : 1.0f, 0, i % 2 ? 3.4f : -3.2f); r.fallback.push_back(s); }
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = kDom[i]; p.radius = 3.5f; p.name = (char)('A' + i); r.points.push_back(p); }
    std::string err;
    if (!pvpValidateRules(r, err)) logLine("[maze] PvP rules invalid: %s", err.c_str());
    pvpRegisterRules(d.id, r);
}
