// FOUNDRY CROSSING (key "foundry") - original PvP map #1 of the map pack (Part I): 84 x 64 m active metalworks yard.
// Layout reference: none (original BREACH design from the pack's Part I brief; no COD title involved). Original geometry, names and materials.
// All dimensions are BREACH blockout estimates at engine scale (player 1.8 m, stair riser 0.30 m), not measurements of anything else.
//
// Plan (x east, z south, y up; playable x in [-42,42], z in [-32,32]; perimeter inner faces at x +-42.5, z +-32.5). West half is authored,
// the east half is its X mirror (travel-time mirrored); the north/south yard walls are Z mirrors of each other.
//   * spawn yards (Team A west / Team B east): 15 x 22 m walled service yards, three exits (north door, south door, east opening behind a
//     baffle wall) = two hard turns before any firing lane.
//   * north lane "catwalk route": Furnace housing, stair mass, S-curve of tall cover (press, container, press), raised service bridge
//     (deck y 3.6, 28.6 m long = the central third only) with a stair at each end (12 risers, 1.2 m landing).
//   * middle lane: walled channel behind the yard (baffle) -> central loading court 24 x 22 m with the central furnace housing, two offset
//     machine housings per side and parts racks (no straight spawn-to-spawn shot, middle contestable from both side lanes).
//   * south lane "workshop route": a door row along a strip, then the two roofed workshops (two bays each, three doors + exit) joined by a
//     south court with a container block.
//   * domination: A in the west workshop apron, B in the loading court, C in the east workshop apron (mirrored).
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include <cmath>
#include <algorithm>

namespace {
typedef Vec3 V3;
const V3 cBrick(0.50f, 0.27f, 0.20f), cBrickD(0.36f, 0.20f, 0.16f), cConc(0.58f, 0.57f, 0.54f), cConcD(0.42f, 0.42f, 0.42f), cSteel(0.40f, 0.44f, 0.48f),
         cSteelD(0.28f, 0.30f, 0.33f), cRust(0.55f, 0.30f, 0.18f), cYellow(1.10f, 0.86f, 0.18f), cPlaster(0.66f, 0.62f, 0.52f),
         cPallet(0.62f, 0.47f, 0.28f), cCanvas(0.46f, 0.50f, 0.36f), cTile(0.50f, 0.50f, 0.47f), cGrate(0.30f, 0.32f, 0.35f);
const V3 lampWarm(1.45f, 1.05f, 0.55f);
const float PI_ = 3.14159265f;

struct Builder {
    std::vector<GeoItem> V;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
};
}

// ============================================================================== manifest (west half + mirrors)
std::vector<GeoItem> foundryManifest() {
    Builder B;
    auto mk = [&](const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return B.mk(id, c, k, pos, yaw, dim, mat, col); };
    auto& V = B.V;
    const float WH = 3.8f;      // inner wall height

    // ---------------- ground (visual only) + surface patches
    { auto* g = mk("fx_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(110, 0.2f, 84), MAT_GROUND, V3(0.50f, 0.46f, 0.40f)); g->flags = GF_VISUAL_ONLY; g->notes = "fc_oil_stain dirt, no collider"; }
    { auto* g = mk("fx_lane_court", GC_FLOOR, GK_SLAB, V3(0, 0.012f, 0), 0, V3(25, 0.1f, 23), MAT_CONCRETE, V3(0.62f, 0.60f, 0.56f)); g->flags = GF_VISUAL_ONLY; g->notes = "fc_worn_concrete loading court"; }
    { auto* g = mk("fx_lane_n", GC_FLOOR, GK_SLAB, V3(0, 0.010f, -21.5f), 0, V3(72, 0.1f, 20), MAT_ASPHALT, V3(0.56f, 0.55f, 0.55f)); g->flags = GF_VISUAL_ONLY; g->notes = "north lane asphalt"; }
    { auto* g = mk("fx_lane_s", GC_FLOOR, GK_SLAB, V3(0, 0.010f, 22.5f), 0, V3(20, 0.1f, 20), MAT_ASPHALT, V3(0.56f, 0.55f, 0.55f)); g->flags = GF_VISUAL_ONLY; g->notes = "south court asphalt"; }

    // ---------------- perimeter (unmirrored)
    mk("fx_wall_n", GC_WALL, GK_WALL, V3(0, 0, -32.8f), 0, V3(86.2f, 4.6f, 0.6f), MAT_CONCRETE, cBrickD);
    mk("fx_wall_s", GC_WALL, GK_WALL, V3(0, 0, 32.8f), 0, V3(86.2f, 4.6f, 0.6f), MAT_CONCRETE, cBrickD);
    mk("fx_wall_w", GC_WALL, GK_WALL, V3(-42.8f, 0, 0), 90, V3(66, 4.6f, 0.6f), MAT_CONCRETE, cBrickD);
    mk("fx_wall_e", GC_WALL, GK_WALL, V3(42.8f, 0, 0), 90, V3(66, 4.6f, 0.6f), MAT_CONCRETE, cBrickD);

    // ---------------- centre (X-symmetric, unmirrored)
    mk("fx_furnace_core", GC_COVER, GK_BOX, V3(0, 0, 0), 0, V3(4.8f, 4.2f, 6.4f), MAT_CONCRETE, cBrick)->notes = "central furnace housing, tall opaque; fc_brick";
    mk("fx_bridge_deck", GC_FLOOR, GK_SLAB, V3(0, 3.6f, -24), 0, V3(28.6f, 0.2f, 3.0f), MAT_METAL, cGrate)->notes = "raised service bridge, 3.0 m wide, deck top y 3.6, central third only; fc_grated_floor";
    mk("fx_jersey_yard", GC_COVER, GK_JERSEY, V3(-29.8f, 0, 0), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc)->notes = "baffles the yard's east opening";
    mk("fx_bridge_crate_a", GC_COVER, GK_BOX, V3(-11, 3.6f, -25.0f), 0, V3(1.4f, 1.0f, 0.7f), MAT_WOOD, cPallet)->notes = "bridge west-end cover (ground counter-angle: container + press below)";
    mk("fx_bridge_crate_b", GC_COVER, GK_BOX, V3(11, 3.6f, -23.0f), 0, V3(1.4f, 1.0f, 0.7f), MAT_WOOD, cPallet)->notes = "bridge east-end cover";
    // south-court container block (breaks the workshop-exit to workshop-exit line)
    mk("fx_court_s_cont", GC_COVER, GK_CONTAINER, V3(0, 0, 26.5f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust)->notes = "south court block";
    mk("fx_court_s_pallet_a", GC_COVER, GK_BOX, V3(0, 0, 20.0f), 0, V3(2.4f, 1.0f, 1.2f), MAT_WOOD, cPallet)->notes = "low pallet stack";
    mk("fx_court_s_jersey", GC_COVER, GK_JERSEY, V3(0, 0, 31.0f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("fx_court_pallet_n", GC_COVER, GK_BOX, V3(0, 0, -6.0f), 0, V3(2.4f, 0.9f, 1.4f), MAT_WOOD, cPallet)->notes = "waist-high pallet stack, court north";
    mk("fx_court_pallet_s", GC_COVER, GK_BOX, V3(0, 0, 9.0f), 0, V3(2.4f, 0.9f, 1.4f), MAT_WOOD, cPallet)->notes = "waist-high pallet stack, court south";
    mk("fx_court_line", GC_PROP, GK_PROP_BOX, V3(0, 0.02f, 5.2f), 0, V3(9, 0.02f, 0.2f), MAT_WHITE, cYellow * 0.9f)->flags = 0;

    // ---------------- west half skeleton
    size_t h0 = V.size();
    // yard north side (mirrored in Z to the south side afterwards)
    size_t z0 = V.size();
    {   // one long wall z=-11.25 from x=-42.5 to -12: yard north wall (door at x -33.5..-30.5) + channel north wall (gap x -20..-17)
        auto* w = mk("fx_part_n", GC_WALL, GK_WALL, V3(-27.25f, 0, -11.25f), 0, V3(30.5f, WH, 0.5f), MAT_CONCRETE, cConc);
        w->ops = { { 2.5f, 5.5f, 0, 2.6f }, { 9.0f, 12.0f, 0, 2.6f }, { 22.5f, 25.5f, 0, 2.6f } };
        w->notes = "yard north wall + channel north wall; two 3 m yard doors (x -40..-37, -33.5..-30.5) and a 3 m channel gap (x -20..-17)";
    }
    mk("fx_door_yard_n2", GC_DOOR, GK_DOOR, V3(-38.5f, 0, -11.25f), 0, V3(3, 2.6f, 0.5f), MAT_METAL, cYellow * 0.8f);
    mk("fx_door_yard_n", GC_DOOR, GK_DOOR, V3(-32, 0, -11.25f), 0, V3(3, 2.6f, 0.5f), MAT_METAL, cYellow * 0.8f);
    mk("fx_door_chan_n", GC_DOOR, GK_DOOR, V3(-18.5f, 0, -11.25f), 0, V3(3, 2.6f, 0.5f), MAT_METAL, cYellow * 0.8f);
    mk("fx_yc_container", GC_COVER, GK_CONTAINER, V3(-35.5f, 0, -7.3f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cSteel)->notes = "yard cover 1";
    mk("fx_yc_gen", GC_COVER, GK_BOX, V3(-39.2f, 0, -2.6f), 0, V3(1.8f, 1.6f, 2.4f), MAT_METAL, cRust)->notes = "yard cover 2: generator housing";
    mk("fx_yc_cabinet", GC_COVER, GK_BOX, V3(-32.0f, 0, -4.6f), 0, V3(3.4f, 2.1f, 0.8f), MAT_METAL, cSteel)->notes = "yard cover 3: tall switchgear cabinet, blocks the north-south line through the yard doors";
    size_t z1 = V.size();
    mirrorRange(V, z0, z1, MIR_Z, "_z");

    mk("fx_yard_e", GC_WALL, GK_WALL, V3(-26.75f, 0, 0), 90, V3(23, WH, 0.5f), MAT_CONCRETE, cConc)->ops = { { 9.0f, 14.0f, 0, 2.8f } };
    mk("fx_door_yard_e", GC_DOOR, GK_DOOR, V3(-26.75f, 0, 0), 90, V3(5, 2.8f, 0.5f), MAT_METAL, cYellow * 0.8f);
    mk("fx_baffle", GC_WALL, GK_WALL, V3(-22.5f, 0, 0), 90, V3(17, 3.6f, 0.5f), MAT_CONCRETE, cConcD)->notes = "hard turn after the yard's east opening";
    mk("fx_yard_safe", GC_VOLUME, GK_VOL_SAFE, V3(-34.5f, 1.9f, 0), 0, V3(15, 3.8f, 22), MAT_WHITE, V3(0, 1, 0))->flags = 0;

    // NW apron (north of the yard) + north lane
    mk("fx_furnace_a", GC_COVER, GK_BOX, V3(-18.5f, 0, -28.85f), 0, V3(7, 5.6f, 7.3f), MAT_CONCRETE, cBrick)->notes = "north furnace housing, tall opaque; fc_brick";
    { auto* s = mk("fx_stair_w", GC_STAIRS, GK_STAIRS, V3(-20.5f, 0, -24), 0, V3(2.4f, 3.6f, 1.2f), MAT_METAL, cGrate); s->notes = "ground to bridge, 12 risers, ascends east"; }
    mk("fx_press_a", GC_COVER, GK_BOX, V3(-13.5f, 0, -18.7f), 0, V3(3, 3.6f, 3.4f), MAT_METAL, cSteelD)->notes = "stamping press, cover pocket 1";
    mk("fx_cont_n", GC_COVER, GK_CONTAINER, V3(-8, 0, -21.58f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust)->notes = "container, cover pocket 2 / ground counter-angle to the bridge end";
    mk("fx_press_b", GC_COVER, GK_BOX, V3(-6.3f, 0, -14.25f), 0, V3(3.4f, 3.3f, 5.5f), MAT_METAL, cSteelD)->notes = "forging press, cover pocket 3";
    mk("fx_nw_cont", GC_COVER, GK_CONTAINER, V3(-37.5f, 0, -19.5f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cSteel)->notes = "NW apron cover";
    mk("fx_nw_pallet_a", GC_COVER, GK_BOX, V3(-31.0f, 0, -17.0f), 0, V3(2.2f, 0.9f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_nw_pallet_b", GC_COVER, GK_BOX, V3(-30.0f, 0, -24.5f), 0, V3(1.2f, 1.0f, 2.4f), MAT_WOOD, cPallet);
    mk("fx_n_pallet_c", GC_COVER, GK_BOX, V3(-23.5f, 0, -15.5f), 0, V3(2.4f, 0.9f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_n_jersey", GC_COVER, GK_JERSEY, V3(-23.8f, 0, -19.5f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("fx_n_sandbags", GC_COVER, GK_SANDBAG_CLUSTER, V3(-1.2f, 0, -19.5f), 90, V3(3, 1, 3), MAT_WHITE, V3(0.62f, 0.56f, 0.42f))->param = 0;
    mk("fx_hopper_n", GC_COVER, GK_BOX, V3(-3.4f, 0, -17.0f), 0, V3(1.8f, 2.4f, 2.4f), MAT_METAL, cRust)->notes = "tall hopper: breaks the north-south line through the centre strip";
    mk("fx_hopper_s", GC_COVER, GK_BOX, V3(-3.4f, 0, 17.0f), 0, V3(1.8f, 2.4f, 2.4f), MAT_METAL, cSteel)->notes = "tall hopper (south court)";
    mk("fx_n_cart", GC_COVER, GK_BOX, V3(-1.5f, 0, -12.8f), 0, V3(1.8f, 1.0f, 1.0f), MAT_METAL, cSteel);

    // channel + court (west half)
    mk("fx_rack_n", GC_COVER, GK_BOX, V3(-12, 0, -8.7f), 0, V3(1.2f, 2.6f, 4.6f), MAT_METAL, cSteelD)->notes = "tall parts rack at the court mouth";
    mk("fx_rack_s", GC_COVER, GK_BOX, V3(-12, 0, 8.7f), 0, V3(1.2f, 2.6f, 4.6f), MAT_METAL, cSteelD);
    mk("fx_mach_n", GC_COVER, GK_BOX, V3(-7, 0, -4.8f), 0, V3(2.8f, 2.4f, 3.6f), MAT_METAL, cRust)->notes = "machine housing (offset pair with the south one)";
    mk("fx_mach_s", GC_COVER, GK_BOX, V3(-7, 0, 4.8f), 0, V3(2.8f, 2.4f, 3.6f), MAT_METAL, cSteel);
    mk("fx_chan_pallet_n", GC_COVER, GK_BOX, V3(-17.0f, 0, -7.5f), 0, V3(2.2f, 0.9f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_chan_pallet_s", GC_COVER, GK_BOX, V3(-17.0f, 0, 7.5f), 0, V3(2.2f, 0.9f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_court_pallet_w", GC_COVER, GK_BOX, V3(-5.0f, 0, 0), 0, V3(1.2f, 0.9f, 2.0f), MAT_WOOD, cPallet);

    // south: strip cover, workshop W, SW apron
    mk("fx_strip_mach", GC_COVER, GK_BOX, V3(-9.5f, 0, 13.0f), 0, V3(3, 2.4f, 2.8f), MAT_METAL, cSteelD)->notes = "closes the strip's east end; also breaks the rows 11.6..14.4";
    {
        auto* h = mk("fx_workshop_w", GC_WALL, GK_HOUSE, V3(-19, 0, 23.5f), 0, V3(16, 5.0f, 18), MAT_CONCRETE, cPlaster);
        h->param = 1;
        h->ops = { { 3.0f, 6.0f, 0, 2.6f, 0 }, { 10.0f, 12.5f, 1.0f, 2.3f, 0 },      // north door (x -24..-21), north window sill 1.0
                   { 2.5f, 5.5f, 0, 2.6f, 2 },                                           // west door (z 17..20)
                   { 10.5f, 13.5f, 0, 2.6f, 3 } };                                       // east exit (z 25..28)
        h->notes = "west workshop x -27..-11, z 14.5..32.5; three door-width openings + a window; roofed (no roof access)";
    }
    { auto* w = mk("fx_div_w", GC_WALL, GK_WALL, V3(-19, 0, 23), 0, V3(15.4f, 4.5f, 0.3f), MAT_CONCRETE, cPlaster * 0.9f); w->ops = { { 5.7f, 8.7f, 0, 2.6f } }; w->notes = "bay divider with a 3 m opening"; }
    mk("fx_ws_bench1", GC_COVER, GK_BOX, V3(-24.3f, 0, 21.2f), 0, V3(1.0f, 1.0f, 2.4f), MAT_WOOD, cPallet * 0.9f);
    mk("fx_ws_crate1", GC_COVER, GK_CRATE, V3(-22.2f, 0, 18.4f), 20, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_ws_rack", GC_COVER, GK_BOX, V3(-14.8f, 0, 17.8f), 0, V3(1.0f, 2.4f, 3.0f), MAT_METAL, cSteelD)->notes = "tall tool rack, bay 1";
    mk("fx_ws_lathe", GC_COVER, GK_BOX, V3(-17.5f, 0, 20.2f), 0, V3(3.2f, 1.3f, 1.0f), MAT_METAL, cSteel);
    mk("fx_ws_bench2", GC_COVER, GK_BOX, V3(-24.5f, 0, 28.0f), 0, V3(1.0f, 1.0f, 3.0f), MAT_WOOD, cPallet * 0.9f);
    mk("fx_ws_oven", GC_COVER, GK_BOX, V3(-15.7f, 0, 28.5f), 0, V3(2.6f, 2.6f, 3.0f), MAT_CONCRETE, cBrickD)->notes = "crucible oven, bay 2";
    mk("fx_ws_crate2", GC_COVER, GK_CRATE, V3(-21.0f, 0, 30.6f), -10, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cPallet);
    mk("fx_ws_low", GC_COVER, GK_BOX, V3(-18.0f, 0, 25.5f), 0, V3(3, 1.0f, 0.9f), MAT_METAL, cSteel);
    mk("fx_sw_cont", GC_COVER, GK_CONTAINER, V3(-37.5f, 0, 15.7f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust)->notes = "SW apron cover";
    mk("fx_sw_pallet_a", GC_COVER, GK_BOX, V3(-30.5f, 0, 25.5f), 0, V3(1.2f, 1.0f, 2.2f), MAT_WOOD, cPallet)->notes = "point A cover";
    mk("fx_sw_pallet_b", GC_COVER, GK_BOX, V3(-35.5f, 0, 20.0f), 0, V3(2.4f, 0.9f, 1.2f), MAT_WOOD, cPallet)->notes = "point A cover";
    mk("fx_sw_jersey", GC_COVER, GK_JERSEY, V3(-32.0f, 0, 18.2f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("fx_sw_cont2", GC_COVER, GK_CONTAINER, V3(-37.5f, 0, 29.3f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cSteel)->notes = "SW apron back block";
    mk("fx_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-33, 1, 22.5f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1))->flags = 0;
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_X, "_e");
    mk("fx_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 5.2f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1))->flags = 0;
    mk("fx_kill_trough_w", GC_VOLUME, GK_VOL_KILL, V3(-39.0f, -0.8f, -31.35f), 0, V3(4.8f, 2.2f, 2.0f), MAT_WHITE, V3(1, 0, 0))->flags = 0;
    mk("fx_kill_trough_e", GC_VOLUME, GK_VOL_KILL, V3(39.0f, -0.8f, -31.35f), 0, V3(4.8f, 2.2f, 2.0f), MAT_WHITE, V3(1, 0, 0))->flags = 0;
    mk("fx_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(110, 6, 84), MAT_WHITE, V3(1, 0, 0))->flags = 0;
    return V;
}

// ============================================================================== level builder
int g_foundryTris = 0, g_foundryDraws = 0;       // frame-time proxy of the last build (read by foundry_test.cpp)
void foundryBuild(std::vector<AABB>& col, std::vector<Lamp>& lamps, std::vector<Ramp>& ramps, Mesh* meshes, Mesh& glow, Traversal& trav,
                  std::vector<MapPickup>& pickups, const Vec3& playerSpawn, const Vec3* enemySpawns, int enemyCount) {
    LevelKit k(col, lamps, ramps);
    k.rngState = 0x5F0D2Bu;
    trav.clear();
    std::vector<GeoItem> items = foundryManifest();
    buildManifest(k, items);

    // ---------------- bridge supports, rails, piers (X-symmetric centre)
    const V3 rail(0.82f, 0.66f, 0.14f);
    k.railing(V3(-14.3f, 3.6f, -25.45f), V3(14.3f, 3.6f, -25.45f), 1.0f, rail, true);
    k.railing(V3(-14.3f, 3.6f, -22.55f), V3(14.3f, 3.6f, -22.55f), 1.0f, rail, true);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (float px : { 3.0f, 13.0f }) {
            k.column(V3(sx * px, 0, -25.8f), 3.4f, 0.5f, cConc);
            k.column(V3(sx * px, 0, -22.2f), 3.4f, 0.5f, cConc);
            k.box(MAT_METAL, V3(sx * px, 3.33f, -24.0f), V3(0.4f, 0.14f, 3.8f), cSteelD, false, 1.0f);      // cross beam
        }
    }
    for (float x = -13.0f; x <= 13.0f; x += 2.6f) k.box(MAT_WHITE, V3(x, 3.61f, -23.98f), V3(0.9f, 0.012f, 0.18f), cYellow * 0.8f, false, 1.0f);   // deck chevrons

    // ---------------- per-side props (s = -1 west, +1 east)
    for (int s = -1; s <= 1; s += 2) {
        auto P = [&](float x, float y, float z) { return V3(s * x, y, z); };
        auto face = [&](int axis) { return (s > 0 && axis < 2) ? 1 - axis : axis; };
        auto yw = [&](float y) { return s > 0 ? -y : y; };
        // chimney, tank farm and landmarks (visual silhouettes, colliders tight or none)
        k.cyl(MAT_CONCRETE, P(-27.0f, 0, -35.5f), 1.7f, 24.0f, cBrick, false, 16, 2.4f);
        k.cyl(MAT_CONCRETE, P(-27.0f, 23.5f, -35.5f), 1.95f, 0.5f, cBrickD, false, 16, 2.4f);
        k.cyl(MAT_METAL, P(-18.5f, 5.6f, -30.0f), 0.9f, 7.0f, cSteelD, false, 14, 1.6f);                           // stack above Furnace A
        k.tankV(P(-38.5f, 0, -26.0f), 2.4f, 7.0f, cSteel, true);
        k.tankH(P(-39.5f, 0, 24.0f), 1.5f, 4.0f, yw(PI_ * 0.5f), cSteelD);
        k.pipeRun(P(-41.8f, 3.0f, -14.0f), P(-41.8f, 3.0f, -30.0f), 0.18f, cSteel, 3);
        k.pipeRun(P(-41.8f, 2.6f, 14.0f), P(-41.8f, 2.6f, 30.0f), 0.18f, cRust, 3);
        // furnace mouth glow + brick banding on the court furnace (west and east faces, once per side)
        k.poster(P(-2.43f, 1.3f, 0), face(1), 2.2f, 1.7f, V3(3.4f, 1.15f, 0.25f), 1.0f);
        k.poster(P(-2.43f, 3.7f, 0), face(1), 3.6f, 0.30f, cYellow * 0.9f, 1.0f);
        // signage plates: lane colours over the yard exits (north = blue, east opening = yellow, south = red)
        k.poster(P(-32.0f, 3.25f, -11.52f), 3, 3.2f, 0.5f, V3(0.2f, 0.45f, 0.78f), 1.0f);
        k.poster(P(-32.0f, 3.25f, 11.52f), 2, 3.2f, 0.5f, V3(0.75f, 0.2f, 0.18f), 1.0f);
        k.poster(P(-27.02f, 3.3f, 0), face(1), 5.0f, 0.5f, cYellow * 0.9f, 1.0f);
        k.poster(P(-18.5f, 3.2f, -11.52f), 3, 3.2f, 0.45f, V3(0.2f, 0.45f, 0.78f), 1.0f);
        k.poster(P(-18.5f, 3.2f, 11.52f), 2, 3.2f, 0.45f, V3(0.75f, 0.2f, 0.18f), 1.0f);
        k.poster(P(-18.5f, 4.35f, -25.18f), 2, 5.0f, 0.7f, cYellow * 0.85f, 1.0f);                                  // furnace A plate
        k.poster(P(-18.5f, 4.35f, -25.17f), 2, 1.1f, 0.4f, V3(0.12f, 0.12f, 0.12f), 1.0f);
        k.poster(P(-10.98f, 3.3f, 26.5f), face(0), 3.2f, 0.5f, V3(0.75f, 0.2f, 0.18f), 1.0f);                       // workshop exit plate
        k.poster(P(-27.02f, 3.3f, 18.5f), face(1), 3.2f, 0.5f, V3(0.2f, 0.45f, 0.78f), 1.0f);
        k.sign(P(-35.0f, 0, 27.6f), yw(0.0f), 2.4f, V3(0.9f, 0.78f, 0.15f), V3(0.1f, 0.1f, 0.1f));
        k.sign(P(-24.0f, 0, -13.0f), yw(PI_), 2.2f, V3(0.2f, 0.45f, 0.78f), V3(1.5f, 1.5f, 1.5f));
        // loose props
        k.forklift(P(-33.5f, 0, 19.0f), yw(2.2f), V3(0.9f, 0.62f, 0.12f));
        { V3 fc = P(-33.5f, 0, 19.0f); col.push_back({ fc - V3(1.0f, 0, 1.0f), fc + V3(1.0f, 1.5f, 1.0f) }); }
        k.barrelStack(P(-41.0f, 0, -9.3f), 3, 0.2f);
        k.barrelStack(P(-30.5f, 0, 31.0f), 3, 0.4f);
        k.barrel(P(-26.0f, 0, 14.0f), 1, true);
        k.cableSpool(P(-33.0f, 0, 9.0f));
        k.crateStack(P(-28.8f, 0, 12.2f), 1.0f, 0.3f, 2);
        k.crateStack(P(-39.5f, 0, 11.4f), 1.1f, 0.1f, 1);
        k.crate(P(-33.0f, 0.55f, -21.0f), 1.1f, 0.3f, true);
        k.crateStack(P(-23.0f, 0, 12.7f), 1.0f, 0.2f, 1);
        k.sandbagCluster(P(-32.0f, 0, 28.5f), yw(0.6f), 1);
        k.sandbagCluster(P(-6.5f, 0, 18.5f), yw(0.0f), 2);
        k.pallet(P(-37.0f, 0, 4.2f), yw(0.3f));
        k.fireBarrel(P(-40.6f, 0, 8.0f));
        k.fireBarrel(P(-26.2f, 0, -14.5f));
        k.trashBin(P(-41.3f, 0, 12.4f));
        k.hydrant(P(-27.8f, 0, 10.5f));
        k.tireStack(P(-6.0f, 0, 29.5f), 3);
        // slag trough hazard in the north corner (rails on the open side; the east end is open = instant kill volume)
        k.plane(MAT_WHITE, P(-39.0f, 0, -31.35f), 4.8f, 1.9f, V3(3.4f, 1.1f, 0.22f), 1.0f, 0.04f);
        k.glowRect(P(-39.0f, 0.06f, -31.35f), 5.6f, 3.2f, V3(1.4f, 0.45f, 0.08f));
        k.railing(P(-41.4f, 0, -29.95f), P(-36.4f, 0, -29.95f), 1.0f, rail, true);
        for (int i = 0; i < 4; i++) k.plane(MAT_WHITE, P(-35.4f + i * 0.0f, 0, -31.9f + i * 0.55f), 0.9f, 0.22f, cYellow * 0.9f, 1.0f, 0.03f);
        // floor markings and decals: oil stains, safety lines (fc_oil_stain, fc_safety_yellow)
        k.plane(MAT_WHITE, P(-12.5f, 0, 0), 0.18f, 22.0f, cYellow * 0.9f, 1.0f, 0.035f);
        k.plane(MAT_WHITE, P(-37.0f, 0, 0), 0.18f, 18.0f, cYellow * 0.7f, 1.0f, 0.035f);
        k.plane(MAT_WHITE, P(-19.0f, 0, 12.9f), 15.0f, 0.15f, cYellow * 0.8f, 1.0f, 0.035f);
        k.plane(MAT_WHITE, P(-19.0f, 0, -12.9f), 15.0f, 0.15f, cYellow * 0.8f, 1.0f, 0.035f);
        k.plane(MAT_WHITE, P(-33.0f, 0, 22.5f), 9.0f, 0.2f, V3(0.9f, 0.9f, 0.9f), 1.0f, 0.035f);                        // point A ring edges
        k.plane(MAT_WHITE, P(-33.0f, 0, 22.5f - 4.5f), 0.2f, 0.2f, V3(0.9f, 0.9f, 0.9f), 1.0f, 0.035f);
        const float oil[6][4] = { { -34, -5, 3.6f, 2.4f }, { -30, 17, 3.0f, 2.0f }, { -12, -17, 3.4f, 2.2f }, { -4, 4, 2.6f, 1.8f }, { -20, 25, 3.2f, 2.0f }, { -38, -15, 2.8f, 1.8f } };
        for (auto& o : oil) k.plane(MAT_WHITE, P(o[0], 0, o[1]), o[2], o[3], V3(0.12f, 0.115f, 0.11f), 1.0f, 0.027f);
        // workshop interior floor tile (visual, fc_factory_tile)
        k.plane(MAT_CONCRETE, P(-19.0f, 0, 23.5f), 15.4f, 17.4f, cTile, 3.0f, 0.02f);
        // workshop corrugated cladding on the west flank and north face (visual, fc_painted_steel)
        k.corrugated(MAT_METAL, P(-27.18f, 0.2f, 17.0f), V3(0, 0, -1), V3(0, 1, 0), V3(s * 1.0f, 0, 0), 2.2f, 4.4f, 0.4f, 0.06f, cSteel * 0.9f, 1.6f);
        k.corrugated(MAT_METAL, P(-27.18f, 0.2f, 32.2f), V3(0, 0, -1), V3(0, 1, 0), V3(s * 1.0f, 0, 0), 12.0f, 4.4f, 0.4f, 0.06f, cSteel * 0.9f, 1.6f);
        // awnings over the workshop doors
        k.awning(P(-27.05f, 0, 18.5f), face(1), 3.6f, 1.4f, 2.8f, V3(0.30f, 0.45f, 0.35f));
        k.awning(P(-22.5f, 0, 14.4f), 3, 3.6f, 1.4f, 2.8f, V3(0.30f, 0.45f, 0.35f));
        // lighting: warm work lights, flood masts, workshop strips
        k.depotLamp(P(-39.5f, 0, -9.7f), yw(0.0f), 5.2f, lampWarm, 5.0f);
        k.depotLamp(P(-39.5f, 0, 9.7f), yw(PI_), 5.2f, lampWarm, 5.0f);
        k.depotLamp(P(-24.5f, 0, -12.4f), yw(PI_), 5.4f, lampWarm, 5.5f);
        k.depotLamp(P(-20.5f, 0, -9.8f), yw(0.0f), 5.0f, lampWarm, 5.0f);
        k.depotLamp(P(-20.5f, 0, 9.8f), yw(PI_), 5.0f, lampWarm, 5.0f);
        k.depotLamp(P(-10.0f, 0, 0.0f), yw(PI_ * 0.5f), 5.4f, lampWarm, 5.5f);
        k.depotLamp(P(-8.0f, 0, 31.6f), yw(PI_), 5.4f, lampWarm, 5.5f);
        k.depotLamp(P(-29.5f, 0, 28.5f), yw(PI_), 5.4f, lampWarm, 5.5f);
        k.depotLamp(P(-8.0f, 0, -30.8f), yw(0.0f), 5.4f, lampWarm, 5.5f);
        k.floodMast(P(-40.5f, 0, 30.5f), 8.5f, yw(-PI_ * 0.25f), lampWarm * 1.1f);
        k.fluoStrip(P(-19.0f, 4.88f, 18.7f), 6.0f, true, 0.0f, true, true, 3.4f);
        k.fluoStrip(P(-19.0f, 4.88f, 28.0f), 6.0f, true, 0.0f, true, true, 3.4f);
    }
    k.crane(V3(0, 0, -38.0f), 0.0f, 20.0f, 17.0f, 8.0f, V3(0.78f, 0.55f, 0.12f));

    trav.addSafetyFloor(-47, -37, 47, 37, -0.6f);
    trav.addKillVolume(AABB{ V3(-41.4f, -2.0f, -32.4f), V3(-36.6f, 0.3f, -30.3f) });
    trav.addKillVolume(AABB{ V3(36.6f, -2.0f, -32.4f), V3(41.4f, 0.3f, -30.3f) });

    k.finish(meshes);
    k.finishGlow(glow);
    pickups = { { { -31.0f, 0, 6.5f }, 0 }, { { 31.0f, 0, 6.5f }, 0 }, { { -18.0f, 0, 12.8f }, 1 }, { { 18.0f, 0, 12.8f }, 1 }, { { 0, 0, -14.0f }, 0 },
                { { 0, 0, 14.0f }, 1 }, { { -11.0f, 3.6f, -23.0f }, 3 }, { { 11.0f, 3.6f, -25.0f }, 3 }, { { -19.0f, 0, 31.0f }, 0 }, { { 19.0f, 0, 31.0f }, 0 } };
    {   // LevelKit::validate assumes a +-37 m map, so connectivity is checked by --maptest / foundry_test.cpp on the real nav graph; log the triangle count here
        int tris = 0; for (int i = 0; i < MAT_COUNT; i++) tris += (int)k.mb[i].indices.size() / 3;
        int draws = 0, glowTris = (int)k.glowMb.indices.size() / 3;
        for (int i = 0; i < MAT_COUNT; i++) if (!k.mb[i].indices.empty()) draws++;
        g_foundryTris = tris; g_foundryDraws = draws + (glowTris > 0 ? 1 : 0);
        logLine("[level foundry] triangles=%d glowTriangles=%d drawMeshes=%d colliders=%d lamps=%d", tris, glowTris, g_foundryDraws, (int)col.size(), (int)lamps.size());
        (void)playerSpawn; (void)enemySpawns; (void)enemyCount;
    }
}

// ============================================================================== MapDef data + PvP rules
static void foundryTeams(std::vector<Vec3>& a, std::vector<Vec3>& b) {
    a = { { -40.5f, 0, -6.5f }, { -40.5f, 0, 6.5f }, { -37.0f, 0, 0 }, { -34.5f, 0, -4.0f }, { -34.5f, 0, 4.0f }, { -31.5f, 0, -8.5f }, { -31.5f, 0, 8.5f }, { -40.5f, 0, 0.3f } };
    b.clear();
    for (auto& p : a) b.push_back(Vec3(-p.x, p.y, p.z));
}

PvpRules foundryRules(const MapDef& d) {
    PvpRules r;
    std::vector<Vec3> a, b; foundryTeams(a, b);
    r.modeMask = 7 | (1u << PVP_INFECTION);
    r.scoreLimit[PVP_TDM] = 75; r.scoreLimit[PVP_FFA] = 30; r.scoreLimit[PVP_DOM] = 200;
    for (auto& p : a) r.team[0].push_back({ p, 0.0f });          // yaw 0 = facing +x (east) as elsewhere in the PvP rules
    for (auto& p : b) r.team[1].push_back({ p, PI_ });
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, 0.0f });
    r.fallback = { { Vec3(-37.0f, 0, 0), 0.0f }, { Vec3(37.0f, 0, 0), PI_ } };
    const Vec3 dom[3] = { { -33.0f, 0, 22.5f }, { 0, 0, 5.2f }, { 33.0f, 0, 22.5f } };
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = dom[i]; p.radius = 4.5f; p.name = (char)('A' + i); r.points.push_back(p); }
    return r;
}

void foundryFillDef(MapDef& d) {
    d.key = "foundry"; d.name = "FOUNDRY CROSSING";
    d.bounds = { -42, -32, 42, 32 };
    d.light = { Vec3(0.52f, 0.44f, 0.36f), 0.0085f, normalize(Vec3(-0.55f, 0.38f, 0.50f)), Vec3(1.30f, 1.00f, 0.70f), Vec3(0.27f, 0.25f, 0.25f), 0.18f, false, 4, 0.85f, 10.0f, 0.85f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    foundryTeams(d.teamA, d.teamB);
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2];
    d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    d.ffaSpawns = { { -34.5f, 0, -21 }, { -28, 0, -15 }, { -10, 0, -19 }, { 10, 0, -19 }, { 28, 0, -15 }, { 34.5f, 0, -21 }, { 0, 0, 10.5f }, { -8, 0, 22 }, { 8, 0, 22 },
                    { -36, 0, 27 }, { 36, 0, 27 }, { -19, 0, 6.5f } };
    d.domPoints = { Vec3(-33, 0, 22.5f), Vec3(0, 0, 5.2f), Vec3(33, 0, 22.5f) };
    d.meta = { "amb_foundry_furnace_hum_machinery", "thumb_foundry", "Active metalworks yard: three lanes, a raised service bridge and two workshops.", "medium|vertical|dusk" };
}
