// HALDEN ROW (key "oldquarter") - 96 x 72 m fictional old-town district around a tram junction, for TDM / FFA / Domination and co-op.
// Layout reference: COD-inspired structure only (urban three-lane map: west/east spawns, north street, central tram square, south
// alley, civic building with rooftop link, market flank). Original geometry, names, materials and signage; every dimension is a
// BREACH estimate scaled to our 1.8 m player / 0.3 m stair riser, nothing is copied from any game file.
//
// Plan (x east, z south, y up; playable area x in [-48, 48], z in [-36, 36]; collision is mirror-symmetric about x = 0 so both
// teams have identical travel times; the dressing (colours, awnings, signs, ladder / roof link) differs between west and east):
//   * spawn plazas   x +-48..-35.5, z +-11: bus-stop plaza (west) / market loading yard (east), tall shop walls N and S, low masonry
//                    wall + two openings towards the centre, exits north and south
//   * halls          x +-30..-18, z +-12..12: tram waiting hall (west) / market arcade (east): ticket office / stall block in the middle
//                    (kills the spawn-to-spawn line), five doors each, windows with 1.0 m sills
//   * tram junction  irregular open square between the halls: shelter with a solid back panel, planters, kiosk, wreck, tram rails
//   * north street   z -23.5..-12: staggered hoardings (chicane), vans, civic forecourt screen
//   * civic building x -13.5..13.5, z -35.5..-23.5: lobby + two side rooms, two front doors + two side exits, two stairs to a
//                    U-shaped upper floor (two approach angles), west door -> short bridge -> roof of the west shop block,
//                    ladder on the east/west shop-block roofs (the east roof has the ladder only)
//   * shop blocks    three storefronts per quadrant (north + south rows), corner shops beside the plazas
//   * south alley    z 19..23.5: delivery alley behind two walled courtyards, a newsagent in the middle, depot at the south centre
//   * domination     A = tram hall, B = tram junction, C = market arcade
#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public
#include "level_kit.h"
#undef private
#include "mapdef.h"
#include "pvp.h"
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {
typedef Vec3 V3;
// palette: warm brick / plaster / slate; deliberately varied per building (vertex colour variation on one shared texture)
const V3 brickA(0.60f, 0.34f, 0.26f), brickB(0.56f, 0.30f, 0.24f), brickC(0.66f, 0.42f, 0.30f), plasterA(0.80f, 0.72f, 0.56f),
         plasterB(0.72f, 0.74f, 0.66f), plasterC(0.78f, 0.62f, 0.50f), stoneG(0.66f, 0.64f, 0.60f), slate(0.40f, 0.43f, 0.47f),
         civicC(0.74f, 0.68f, 0.56f), hallW(0.56f, 0.66f, 0.64f), hallE(0.72f, 0.54f, 0.40f), concC(0.62f, 0.62f, 0.60f),
         steel(0.40f, 0.44f, 0.48f), wood(0.58f, 0.44f, 0.28f), green(0.22f, 0.40f, 0.24f);
const float WH = 3.4f, TH = 0.3f;      // storey wall height, shell thickness

struct AbsOp { int side; float a, b, y0, y1; };

struct B {
    std::vector<GeoItem> V;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    // wall centred at (cx, y0, cz); ops: along-wall intervals from the wall start (min coordinate)
    GeoItem* wall(const char* id, float cx, float cz, bool alongX, float len, float h, float th, V3 col, std::vector<GeoOpening> ops = {}, float y0 = 0, int mat = MAT_CONCRETE, GeoCat cat = GC_WALL) {
        GeoItem* g = mk(id, cat, GK_WALL, V3(cx, y0, cz), alongX ? 0.0f : 90.0f, V3(len, h, th), mat, col);
        g->ops = ops; return g;
    }
    // absolute-coordinate house: ops given in world coordinates along the edge
    GeoItem* house(const char* id, float x0, float z0, float x1, float z1, float h, V3 col, std::vector<AbsOp> ops, bool roof) {
        GeoItem* g = mk(id, GC_WALL, GK_HOUSE, V3((x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f), 0, V3(x1 - x0, h, z1 - z0), MAT_CONCRETE, col);
        g->param = roof ? 1 : 0;
        for (auto& o : ops) { float base = o.side <= 1 ? x0 : z0; g->ops.push_back({ o.a - base, o.b - base, o.y0, o.y1, o.side }); }
        return g;
    }
    GeoItem* box(const char* id, GeoCat c, float x, float z, V3 dim, V3 col, int mat = MAT_CONCRETE, float yaw = 0, float y = 0) {
        return mk(id, c, GK_BOX, V3(x, y, z), yaw, dim, mat, col);
    }
};
const float DOORH = 2.3f;
}

// ---------------------------------------------------------------------------------------------------------------- manifest
std::vector<GeoItem> oldQuarterManifest() {
    B b; auto& V = b.V;
    // ---------------------------------------------------------------- ground (visual only)
    { auto* g = b.mk("oq_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(130, 0.2f, 110), MAT_GROUND, V3(0.58f, 0.56f, 0.52f)); g->flags = GF_VISUAL_ONLY; g->notes = "ground plane, no collider"; }
    auto vis = [&](const char* id, float x, float z, float sx, float sz, float y, int mat, V3 col, const char* note) {
        auto* g = b.mk(id, GC_FLOOR, GK_SLAB, V3(x, y, z), 0, V3(sx, 0.05f, sz), mat, col); g->flags = GF_VISUAL_ONLY; g->notes = note; };
    vis("oq_road_n", 0, -17.75f, 96, 11.5f, 0.012f, MAT_ASPHALT, V3(0.50f, 0.50f, 0.52f), "north street asphalt");
    vis("oq_road_c", 0, 0, 36, 24, 0.014f, MAT_ASPHALT, V3(0.54f, 0.53f, 0.52f), "tram junction paving");
    vis("oq_road_s", 0, 21.3f, 96, 4.4f, 0.012f, MAT_ASPHALT, V3(0.46f, 0.46f, 0.48f), "south alley asphalt");
    vis("oq_walk_n", 0, -22.8f, 96, 1.4f, 0.02f, MAT_CONCRETE, V3(0.70f, 0.69f, 0.66f), "pavement in front of the north row");
    vis("oq_walk_s", 0, 22.9f, 96, 1.2f, 0.02f, MAT_CONCRETE, V3(0.68f, 0.67f, 0.64f), "pavement in front of the south row");
    vis("oq_plaza_w", -41.5f, 0, 13, 22, 0.016f, MAT_CONCRETE, V3(0.66f, 0.62f, 0.56f), "bus-stop plaza paving (west)");
    vis("oq_plaza_e", 41.5f, 0, 13, 22, 0.016f, MAT_CONCRETE, V3(0.60f, 0.60f, 0.56f), "market loading yard paving (east)");
    vis("oq_rail_a", 0, 4.3f, 36, 0.12f, 0.03f, MAT_METAL, V3(0.52f, 0.52f, 0.54f), "tram rail");
    vis("oq_rail_b", 0, 5.7f, 36, 0.12f, 0.03f, MAT_METAL, V3(0.52f, 0.52f, 0.54f), "tram rail");

    // ---------------------------------------------------------------- perimeter (centre pieces; the side ones come with the quadrant)
    b.wall("oq_per_n", 0, -36.0f, true, 96.8f, 4.4f, 0.4f, slate);
    b.wall("oq_per_s", 0, 36.0f, true, 96.8f, 4.4f, 0.4f, slate);

    // ---------------------------------------------------------------- NORTH-WEST QUADRANT (mirrored in z to the south-west, then in x to the east)
    size_t q0 = V.size();
    b.wall("oq_per_w", -48.0f, -18.0f, false, 36.0f, 4.4f, 0.4f, slate);
    // N1 two-room shop: partition with a connecting doorway
    b.house("oq_n1", -47.7f, -35.5f, -37.7f, -23.5f, WH, brickA, { {1, -41.0f, -39.6f, 0, DOORH}, {1, -39.4f, -38.0f, 1.0f, 2.4f} }, true);
    b.wall("oq_n1_part", -42.7f, -29.5f, false, 11.7f, WH, 0.2f, brickA * 0.9f, { {4.0f, 5.5f, 0, DOORH} });
    b.box("oq_n1_counter", GC_COVER, -40.6f, -30.0f, V3(0.8f, 1.05f, 3.0f), wood, MAT_WOOD);
    b.box("oq_n1_display", GC_COVER, -38.7f, -26.0f, V3(1.8f, 2.1f, 0.5f), wood * 0.9f, MAT_WOOD)->notes = "display cabinet behind the shop window (also breaks the north-south line)";
    b.box("oq_n1_shelf", GC_COVER, -45.0f, -34.9f, V3(4.0f, 2.0f, 0.5f), wood * 0.9f, MAT_WOOD);
    // N2 corner store
    b.house("oq_n2", -37.4f, -35.5f, -27.9f, -23.5f, WH, plasterA, { {1, -35.7f, -34.3f, 0, DOORH}, {1, -31.6f, -30.2f, 0, DOORH}, {1, -33.7f, -32.2f, 1.0f, 2.4f} }, true);
    b.box("oq_n2_counter", GC_COVER, -33.0f, -29.0f, V3(2.6f, 1.05f, 0.8f), wood, MAT_WOOD);
    b.box("oq_n2_shelf", GC_COVER, -31.0f, -34.9f, V3(4.5f, 2.0f, 0.5f), wood * 0.9f, MAT_WOOD);
    // N3 arcade shop: roof is walkable (parapet added with the ladder below)
    b.house("oq_n3", -27.6f, -35.5f, -17.0f, -23.5f, WH, brickC, { {1, -25.6f, -24.2f, 0, DOORH}, {1, -20.6f, -19.2f, 0, DOORH}, {1, -23.2f, -21.8f, 1.0f, 2.4f}, {3, -27.4f, -26.0f, 1.0f, 2.4f} }, true);
    b.box("oq_n3_counter", GC_COVER, -22.0f, -29.5f, V3(3.0f, 1.05f, 0.8f), wood, MAT_WOOD);
    b.box("oq_n3_crates", GC_COVER, -25.5f, -33.5f, V3(1.2f, 1.2f, 1.2f), wood, MAT_WOOD, 20);
    // corner shop beside the plaza (door onto the plaza and onto the passage)
    b.house("oq_nw1", -47.7f, -23.2f, -41.5f, -11.2f, WH, plasterC, { {1, -46.2f, -44.8f, 0, DOORH}, {3, -17.6f, -16.2f, 0, DOORH}, {3, -21.8f, -20.0f, 1.0f, 2.4f}, {3, -14.6f, -13.2f, 1.0f, 2.4f} }, true);
    b.box("oq_nw1_counter", GC_COVER, -44.8f, -17.5f, V3(3.0f, 1.05f, 0.8f), wood, MAT_WOOD, 90);
    // stock racks 2.8 m inside every storefront door: tall, narrow, break the long north-south lines through facing doors
    for (auto rk : { std::make_pair("oq_rack_n1", -40.3f), std::make_pair("oq_rack_n2a", -35.0f), std::make_pair("oq_rack_n2b", -30.9f), std::make_pair("oq_rack_n3a", -24.9f), std::make_pair("oq_rack_n3b", -19.9f) })
        b.box(rk.first, GC_COVER, rk.second, -26.3f, V3(1.6f, 2.0f, 0.4f), wood * 0.9f, MAT_WOOD)->notes = "stock rack behind the door";
    // plaza low masonry wall, north half (1.1 m: cover, you can fire over it)
    b.wall("oq_plaza_low", -35.5f, -6.0f, false, 7.0f, 1.1f, 0.5f, stoneG);
    b.box("oq_plaza_planter", GC_COVER, -38.5f, -4.5f, V3(2.4f, 0.9f, 0.9f), stoneG);
    b.box("oq_passage_kiosk", GC_COVER, -40.3f, -15.5f, V3(2.0f, 2.5f, 2.0f), plasterB)->notes = "ticket booth: breaks the north-south line down the passage";
    b.box("oq_plaza_crate", GC_COVER, -40.0f, -9.0f, V3(1.1f, 1.1f, 1.1f), wood, MAT_WOOD, 18);
    size_t q1 = V.size();
    mirrorRange(V, q0, q1, MIR_Z, "_s");
    mirrorRange(V, q0, V.size(), MIR_X, "_e");          // the four quadrants are identical in collision

    // ---------------------------------------------------------------- plaza dressing that is NOT mirrored in z: bus-stop shelter on the north wall (east: loading canopy)
    size_t pz0 = V.size();
    b.wall("oq_bus_back", -44.5f, -10.55f, true, 4.0f, 2.3f, 0.12f, steel, {}, 0, MAT_METAL, GC_COVER);
    b.mk("oq_bus_roof", GC_COVER, GK_SLAB, V3(-44.5f, 2.55f, -9.6f), 0, V3(4.4f, 0.14f, 2.1f), MAT_METAL, slate);
    b.box("oq_bus_post_a", GC_PROP, -46.5f, -8.7f, V3(0.12f, 2.5f, 0.12f), steel, MAT_METAL);
    b.box("oq_bus_post_b", GC_PROP, -42.5f, -8.7f, V3(0.12f, 2.5f, 0.12f), steel, MAT_METAL);
    b.box("oq_bus_bench", GC_PROP, -44.5f, -9.9f, V3(2.2f, 0.45f, 0.5f), wood, MAT_WOOD);
    b.mk("oq_plaza_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(-40.0f, 0, 6.5f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 2;
    mirrorRange(V, pz0, V.size(), MIR_X, "_e");
    // ---------------------------------------------------------------- WEST HALL (tram waiting hall); mirrored to the market arcade
    size_t h0 = V.size();
    b.house("oq_hall", -30.0f, -12.0f, -18.0f, 12.0f, 4.2f, hallW,
            { {2, -1.4f, 1.4f, 0, 2.6f}, {2, -9.0f, -7.4f, 1.1f, 2.5f}, {2, 7.4f, 9.0f, 1.1f, 2.5f},
              {0, -25.6f, -23.4f, 0, 2.5f}, {1, -25.6f, -23.4f, 0, 2.5f}, {0, -29.0f, -27.2f, 1.0f, 2.6f}, {0, -20.8f, -19.2f, 1.0f, 2.6f},
              {1, -29.0f, -27.2f, 1.0f, 2.6f}, {1, -20.8f, -19.2f, 1.0f, 2.6f},
              {3, -1.4f, 1.4f, 0, 2.6f}, {3, 5.0f, 6.8f, 0, 2.5f}, {3, -6.8f, -5.0f, 0, 2.5f} }, true);
    b.box("oq_hall_office", GC_COVER, -24.0f, 0, V3(2.6f, 2.8f, 6.4f), plasterB, MAT_CONCRETE)->notes = "ticket office, solid block: kills the spawn-to-spawn line";
    b.box("oq_hall_bench_a", GC_COVER, -20.2f, -5.8f, V3(0.55f, 0.5f, 2.6f), wood, MAT_WOOD);
    b.box("oq_hall_bench_b", GC_COVER, -20.2f, 5.8f, V3(0.55f, 0.5f, 2.6f), wood, MAT_WOOD);
    b.box("oq_hall_pillar_a", GC_COVER, -27.5f, -7.5f, V3(0.7f, 4.2f, 0.7f), stoneG);
    b.box("oq_hall_pillar_b", GC_COVER, -27.5f, 7.5f, V3(0.7f, 4.2f, 0.7f), stoneG);
    b.box("oq_hall_trunks", GC_COVER, -28.4f, 3.0f, V3(1.0f, 1.0f, 1.8f), wood, MAT_WOOD, 0)->notes = "luggage trunks";
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_X, "_e");
    // mirrored hall: the south-west plaza wall etc are already in the quadrants

    // ---------------------------------------------------------------- CIVIC BUILDING (central, x-symmetric, 2 storeys: ground 3.3 clear, floor top y 3.6, roof top 7.5)
    const float CW_ = 13.5f, UF = 3.6f, CH_ = 7.2f;
    b.wall("oq_civ_front", 0, -23.5f, true, 2 * CW_, CH_, TH, civicC,
           { {9.7f, 11.9f, 0, 2.5f}, {15.1f, 17.3f, 0, 2.5f},                      // the two front doors (x -3.8..-1.6 and 1.6..3.8)
             {2.0f, 3.8f, 1.0f, 2.4f}, {5.0f, 6.8f, 1.0f, 2.4f}, {20.2f, 22.0f, 1.0f, 2.4f}, {23.2f, 25.0f, 1.0f, 2.4f},   // ground windows, side rooms
             {0.6f, 1.8f, 4.7f, 6.1f}, {3.9f, 4.9f, 4.7f, 6.1f}, {7.0f, 8.0f, 4.7f, 6.1f}, {12.4f, 14.6f, 4.7f, 6.1f}, {19.0f, 20.0f, 4.7f, 6.1f}, {22.1f, 23.1f, 4.7f, 6.1f}, {25.2f, 26.4f, 4.7f, 6.1f} });
    b.wall("oq_civ_back", 0, -35.5f, true, 2 * CW_, CH_, TH, civicC);
    b.wall("oq_civ_west", -CW_, -29.5f, false, 12.0f, CH_, TH, civicC, { {6.6f, 8.4f, 0, 2.4f}, {1.9f, 3.7f, UF, UF + 2.2f} });
    b.wall("oq_civ_east", CW_, -29.5f, false, 12.0f, CH_, TH, civicC, { {6.6f, 8.4f, 0, 2.4f} });
    { auto* g = b.mk("oq_civ_roof", GC_FLOOR, GK_SLAB, V3(0, 7.5f, -29.5f), 0, V3(2 * CW_ + 0.6f, 0.3f, 12.6f), MAT_CONCRETE, civicC * 0.8f); g->notes = "flat roof, not accessible"; }
    // upper floor: north gallery + wings (U shape around the lobby / side rooms)
    b.mk("oq_civ_gal", GC_FLOOR, GK_SLAB, V3(0, UF, -33.2f), 0, V3(2 * CW_ - 0.3f, 0.3f, 4.3f), MAT_CONCRETE, stoneG)->notes = "north gallery floor";
    b.wall("oq_civ_gal_rail", 0, -31.0f, true, 23.4f, 1.1f, 0.2f, stoneG * 0.9f, {}, UF)->notes = "waist-high gallery wall over the lobby: cover for the upper floor";
    // ground partitions (x +-5) with two doorways each; ground floor ceiling is the floor slab above
    size_t c0 = V.size();
    b.wall("oq_civ_part_w", -5.0f, -29.5f, false, 11.7f, 3.3f, 0.2f, civicC * 0.95f, { {2.1f, 3.6f, 0, DOORH}, {7.25f, 9.45f, 0, DOORH} });
    b.mk("oq_civ_wing_w", GC_FLOOR, GK_SLAB, V3(-12.55f, UF, -27.35f), 0, V3(1.7f, 0.3f, 7.3f), MAT_CONCRETE, stoneG)->notes = "upper floor wing over the side pocket + stair landing";
    { auto* g = b.mk("oq_civ_stair_w", GC_STAIRS, GK_STAIRS, V3(-6.6f, 0, -27.0f), 180, V3(1.8f, UF, 1.2f), MAT_CONCRETE, concC); g->notes = "12 risers of 0.30 m, tread 0.42, ascends west, 1.2 m landing flush with the upper floor"; }
    b.wall("oq_civ_wing_rail_a", -11.8f, -29.45f, false, 3.1f, 1.1f, 0.2f, stoneG * 0.9f, {}, UF);
    b.wall("oq_civ_wing_rail_b", -11.8f, -24.9f, false, 2.4f, 1.1f, 0.2f, stoneG * 0.9f, {}, UF);
    b.box("oq_civ_bench_w", GC_COVER, -9.0f, -33.3f, V3(2.4f, 0.5f, 0.6f), wood, MAT_WOOD);
    b.box("oq_civ_cabinet_w", GC_COVER, -12.7f, -34.5f, V3(1.2f, 1.9f, 1.2f), wood * 0.85f, MAT_WOOD);
    b.box("oq_civ_desk_w", GC_COVER, -8.5f, -31.0f, V3(2.8f, 1.05f, 0.9f), wood, MAT_WOOD)->notes = "clerk's desk in the side room";
    size_t c1 = V.size();
    mirrorRange(V, c0, c1, MIR_X, "_e");
    b.box("oq_civ_desk", GC_COVER, 0, -31.8f, V3(3.4f, 1.05f, 0.9f), wood, MAT_WOOD)->notes = "information desk, lobby";
    b.box("oq_civ_col_a", GC_COVER, -2.6f, -27.0f, V3(0.7f, 3.3f, 0.7f), stoneG);
    b.box("oq_civ_col_b", GC_COVER, 2.6f, -27.0f, V3(0.7f, 3.3f, 0.7f), stoneG);
    // forecourt screen (fills the centre of the north street so no row runs through)
    b.wall("oq_civ_screen", 0, -20.4f, false, 5.8f, 2.8f, 0.4f, civicC * 0.9f, {}, 0, MAT_CONCRETE, GC_COVER)->notes = "forecourt clock-board screen, blocks the centre of the north street";

    // ---------------------------------------------------------------- WEST HALF: roof link, north street, courtyards, alley (mirrored to the east afterwards, except the bridge)
    size_t w0 = V.size();
    // N3 roof (top y 3.6): parapet with a 2.0 m gap for the ladder (east edge) and the bridge landing
    const float PH = 1.0f, PT = 0.25f;
    b.wall("oq_roof_par_n", -22.3f, -35.5f, true, 10.8f, PH, PT, concC, {}, 3.6f);
    b.wall("oq_roof_par_s", -22.3f, -23.5f, true, 10.8f, PH, PT, concC, {}, 3.6f);
    b.wall("oq_roof_par_w", -27.6f, -29.5f, false, 12.0f, PH, PT, concC, {}, 3.6f);
    b.wall("oq_roof_par_e1", -17.0f, -34.6f, false, 1.8f, PH, PT, concC, {}, 3.6f);          // z -35.5..-33.7
    b.wall("oq_roof_par_e2", -17.0f, -30.6f, false, 2.2f, PH, PT, concC, {}, 3.6f);          // z -31.7..-29.5 (bridge gap before it, ladder gap -29.5..-28.1 after it)
    b.wall("oq_roof_par_e3", -17.0f, -25.8f, false, 4.6f, PH, PT, concC, {}, 3.6f);
    b.box("oq_roof_vent", GC_COVER, -23.0f, -31.0f, V3(1.6f, 1.2f, 1.6f), steel, MAT_METAL)->notes = "roof vent block: cover on the roof";
    // north street chicane: hoardings every 12 m, vans on the kerb
    b.wall("oq_hoard_a", -26.0f, -20.4f, false, 5.8f, 2.8f, 0.25f, V3(0.55f, 0.57f, 0.56f), {}, 0, MAT_METAL, GC_COVER)->notes = "painted hoarding, west half rows z -23.3..-17.5";
    b.wall("oq_hoard_b", -14.0f, -14.6f, false, 5.8f, 2.8f, 0.25f, V3(0.50f, 0.54f, 0.56f), {}, 0, MAT_METAL, GC_COVER)->notes = "painted hoarding, rows z -17.5..-11.7";
    { auto* g = b.mk("oq_van_w", GC_COVER, GK_CAR, V3(-20.0f, 0, -21.2f), 90, V3(4.8f, 2.0f, 2.0f), MAT_METAL, V3(0.30f, 0.38f, 0.50f)); g->param = 2; g->notes = "parked van: tall body, kerb side"; }
    { auto* g = b.mk("oq_pickup_w", GC_COVER, GK_CAR, V3(-33.0f, 0, -14.0f), 90, V3(4.9f, 1.6f, 1.95f), MAT_METAL, V3(0.58f, 0.22f, 0.18f)); g->param = 1; g->notes = "parked pickup, low cover"; }
    b.mk("oq_jersey_n", GC_COVER, GK_JERSEY, V3(-8.0f, 0, -16.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concC);
    b.mk("oq_jersey_n2", GC_COVER, GK_JERSEY, V3(-30.0f, 0, -18.0f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concC);
    b.mk("oq_sand_n", GC_COVER, GK_SANDBAG_CLUSTER, V3(-6.0f, 0, -13.5f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 0;
    b.box("oq_crate_n", GC_COVER, -23.5f, -14.6f, V3(1.2f, 1.2f, 1.2f), wood, MAT_WOOD, 30);
    b.mk("oq_barrel_n", GC_PROP, GK_BARREL, V3(-24.5f, 0, -13.2f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, V3(0.4f, 0.3f, 0.2f))->param = 1;
    // junction (west half): planters
    b.box("oq_ticket_a", GC_COVER, -12.0f, -5.9f, V3(0.8f, 1.9f, 2.0f), V3(0.30f, 0.36f, 0.44f), MAT_METAL)->notes = "ticket machines: break the hall-door rows through the junction";
    b.box("oq_ticket_b", GC_COVER, -12.0f, 5.9f, V3(0.8f, 1.9f, 2.0f), V3(0.30f, 0.36f, 0.44f), MAT_METAL);
    b.box("oq_planter_a", GC_COVER, -8.0f, -6.0f, V3(2.6f, 0.9f, 1.0f), stoneG)->notes = "planter, waist-high cover";
    b.box("oq_planter_b", GC_COVER, -9.5f, 7.0f, V3(1.0f, 0.9f, 2.6f), stoneG);
    b.box("oq_junc_crate", GC_COVER, -13.5f, 2.0f, V3(1.1f, 1.1f, 1.1f), wood, MAT_WOOD, 12);
    b.mk("oq_junc_jersey", GC_COVER, GK_JERSEY, V3(-13.0f, 0, -4.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concC);
    // hall front strip (plaza side)
    b.box("oq_front_bench", GC_COVER, -32.5f, 10.0f, V3(2.4f, 0.5f, 0.5f), wood, MAT_WOOD);
    // courtyard (walled yard south of the hall)
    b.wall("oq_yard_w", -31.0f, 15.5f, false, 7.0f, 2.4f, 0.3f, brickB, { {2.0f, 4.0f, 0, 2.3f} });
    b.wall("oq_yard_s", -24.25f, 19.0f, true, 13.5f, 2.4f, 0.3f, brickB, { {4.5f, 6.7f, 0, 2.3f} });
    b.wall("oq_yard_e", -17.5f, 15.5f, false, 7.0f, 2.4f, 0.3f, brickB, { {2.5f, 5.5f, 0, 2.3f} });
    b.box("oq_yard_crates", GC_COVER, -28.5f, 16.5f, V3(2.0f, 1.2f, 1.2f), wood, MAT_WOOD, 8);
    b.box("oq_yard_dumpster", GC_COVER, -20.0f, 17.8f, V3(1.95f, 1.2f, 1.25f), V3(0.20f, 0.34f, 0.26f), MAT_METAL);
    b.box("oq_yard_shed", GC_COVER, -28.0f, 13.3f, V3(2.4f, 2.2f, 1.4f), plasterC)->notes = "tool shed against the hall wall";
    b.mk("oq_yard_barrel", GC_PROP, GK_BARREL, V3(-21.5f, 0, 13.4f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, V3(0.4f, 0.3f, 0.2f))->param = 0;
    // delivery alley chicane
    b.wall("oq_alley_a", -26.0f, 20.6f, false, 2.9f, 2.8f, 0.25f, V3(0.50f, 0.52f, 0.54f), {}, 0, MAT_METAL, GC_COVER)->notes = "loading-dock screen, alley rows z 19.15..22.05";
    b.wall("oq_alley_b", -14.0f, 22.2f, false, 2.4f, 2.8f, 0.25f, V3(0.54f, 0.50f, 0.46f), {}, 0, MAT_METAL, GC_COVER)->notes = "loading-dock screen, alley rows z 21.0..23.4";
    { auto* g = b.mk("oq_pickup_s", GC_COVER, GK_CAR, V3(-20.0f, 0, 20.4f), 90, V3(4.9f, 1.6f, 1.95f), MAT_METAL, V3(0.30f, 0.42f, 0.34f)); g->param = 1; g->notes = "delivery pickup"; }
    b.wall("oq_alley_c", -4.0f, 20.6f, false, 2.8f, 2.8f, 0.25f, V3(0.50f, 0.52f, 0.54f), {}, 0, MAT_METAL, GC_COVER)->notes = "loading-dock screen beside the newsagent door, alley rows z 19.2..22.0";
    b.box("oq_substation", GC_COVER, -15.4f, 9.6f, V3(3.0f, 2.6f, 1.2f), V3(0.36f, 0.42f, 0.40f), MAT_METAL)->notes = "tram substation cabinet: breaks the passage-to-passage north-south line";
    b.box("oq_alley_pallets", GC_COVER, -9.0f, 20.4f, V3(1.4f, 1.1f, 1.4f), wood, MAT_WOOD, 25);
    b.mk("oq_alley_skip", GC_COVER, GK_BOX, V3(-33.0f, 0, 21.0f), 0, V3(1.9f, 1.2f, 1.2f), MAT_METAL, V3(0.46f, 0.28f, 0.20f))->notes = "builder's skip";
    size_t w1 = V.size();
    mirrorRange(V, w0, w1, MIR_X, "_e");
    // roof link bridge: west only (civic gallery door -> N3 roof)
    b.wall("oq_roof_par_e_close", 17.0f, -32.7f, false, 2.0f, PH, PT, concC, {}, 3.6f);   // east roof: bridge gap closed (no bridge on this side)
    b.mk("oq_bridge", GC_FLOOR, GK_SLAB, V3(-15.2f, UF, -32.7f), 0, V3(4.2f, 0.3f, 1.9f), MAT_METAL, steel)->notes = "short roof bridge, west only; deck top y 3.6";
    b.wall("oq_bridge_rail_a", -15.2f, -33.7f, true, 3.4f, 1.0f, 0.1f, steel, {}, UF, MAT_METAL);
    b.wall("oq_bridge_rail_b", -15.2f, -31.7f, true, 3.4f, 1.0f, 0.1f, steel, {}, UF, MAT_METAL);

    // ---------------------------------------------------------------- CENTRE (x-symmetric)
    b.wall("oq_shelter_back", 0, 0.0f, false, 7.0f, 2.4f, 0.3f, V3(0.28f, 0.34f, 0.40f), {}, 0, MAT_CONCRETE, GC_COVER)->notes = "tram shelter back panel: the junction's broken sightline";
    b.mk("oq_shelter_roof", GC_COVER, GK_SLAB, V3(0, 2.9f, 0.4f), 0, V3(6.4f, 0.16f, 3.6f), MAT_METAL, slate)->notes = "shelter canopy y 2.74..2.9 (head clear)";
    b.box("oq_shelter_post_a", GC_PROP, -3.0f, 2.0f, V3(0.14f, 2.8f, 0.14f), steel, MAT_METAL);
    b.box("oq_shelter_post_b", GC_PROP, 3.0f, 2.0f, V3(0.14f, 2.8f, 0.14f), steel, MAT_METAL);
    b.box("oq_shelter_post_c", GC_PROP, -3.0f, -1.2f, V3(0.14f, 2.8f, 0.14f), steel, MAT_METAL);
    b.box("oq_shelter_post_d", GC_PROP, 3.0f, -1.2f, V3(0.14f, 2.8f, 0.14f), steel, MAT_METAL);
    b.box("oq_shelter_bench", GC_COVER, 0, 1.4f, V3(3.0f, 0.5f, 0.5f), wood, MAT_WOOD);
    b.box("oq_kiosk", GC_WALL, 0, -8.0f, V3(2.6f, 2.6f, 2.4f), V3(0.55f, 0.28f, 0.22f), MAT_CONCRETE)->notes = "news kiosk: solid block";
    b.mk("oq_wreck", GC_COVER, GK_CAR, V3(0, 0, 11.2f), 90, V3(4.4f, 1.5f, 1.8f), MAT_METAL, V3(0.34f, 0.30f, 0.28f))->param = 0;
    b.box("oq_junc_planter_c", GC_COVER, 0, 8.2f, V3(1.4f, 0.9f, 1.4f), stoneG);
    // newsagent (centre-south) and depot (south centre)
    b.house("oq_newsagent", -6.0f, 13.5f, 6.0f, 19.0f, WH, plasterB,
            { {0, -1.4f, 1.4f, 0, DOORH}, {1, -1.4f, 1.4f, 0, DOORH}, {0, -4.8f, -3.2f, 1.0f, 2.4f}, {0, 3.2f, 4.8f, 1.0f, 2.4f}, {2, 15.2f, 17.0f, 1.0f, 2.4f}, {3, 15.2f, 17.0f, 1.0f, 2.4f} }, true);
    b.box("oq_newsagent_rack", GC_COVER, -3.0f, 16.2f, V3(0.6f, 1.9f, 3.0f), wood * 0.9f, MAT_WOOD);
    b.box("oq_newsagent_rack_e", GC_COVER, 3.0f, 16.2f, V3(0.6f, 1.9f, 3.0f), wood * 0.9f, MAT_WOOD);
    b.house("oq_depot", -13.5f, 23.5f, 13.5f, 35.5f, WH + 0.6f, V3(0.60f, 0.58f, 0.52f),
            { {0, -2.6f, 2.6f, 0, 3.0f}, {0, -10.4f, -9.0f, 0, DOORH}, {0, 9.0f, 10.4f, 0, DOORH}, {2, 28.0f, 29.8f, 0, DOORH}, {3, 28.0f, 29.8f, 0, DOORH},
              {0, -6.5f, -4.5f, 1.2f, 2.6f}, {0, 4.5f, 6.5f, 1.2f, 2.6f} }, true);
    b.box("oq_depot_rack_w", GC_COVER, -9.7f, 26.4f, V3(1.6f, 2.0f, 0.4f), wood * 0.9f, MAT_WOOD);
    b.box("oq_depot_rack_e", GC_COVER, 9.7f, 26.4f, V3(1.6f, 2.0f, 0.4f), wood * 0.9f, MAT_WOOD);
    b.box("oq_depot_crates_a", GC_COVER, -5.0f, 30.0f, V3(1.2f, 1.2f, 1.2f), wood, MAT_WOOD, 15);
    b.box("oq_depot_crates_b", GC_COVER, 5.0f, 30.0f, V3(1.2f, 1.2f, 1.2f), wood, MAT_WOOD, -15);
    b.box("oq_depot_rack", GC_COVER, 0, 34.7f, V3(8.0f, 2.2f, 0.6f), wood * 0.85f, MAT_WOOD);
    b.box("oq_depot_pillar_a", GC_COVER, -8.5f, 29.5f, V3(0.7f, 4.0f, 0.7f), stoneG);
    b.box("oq_depot_pillar_b", GC_COVER, 8.5f, 29.5f, V3(0.7f, 4.0f, 0.7f), stoneG);

    // ---------------------------------------------------------------- volumes (not colliders)
    { auto* v = b.mk("oq_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-24, 1, -8.2f), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = b.mk("oq_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 6.2f), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = b.mk("oq_dom_c", GC_VOLUME, GK_VOL_DOM, V3(24, 1, -8.2f), 0, V3(8, 2, 8), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = b.mk("oq_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(130, 6, 110), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = b.mk("oq_safe_w", GC_VOLUME, GK_VOL_SAFE, V3(-43.0f, 1.5f, 0), 0, V3(10, 3, 18), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    { auto* v = b.mk("oq_safe_e", GC_VOLUME, GK_VOL_SAFE, V3(43.0f, 1.5f, 0), 0, V3(10, 3, 18), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    return V;
}

// ---------------------------------------------------------------------------------------------------------------- registration data
static std::vector<Vec3> mirrored(const std::vector<Vec3>& a) { std::vector<Vec3> r; for (auto& p : a) r.push_back(Vec3(-p.x, p.y, p.z)); return r; }

void oldQuarterFillDef(MapDef& d) {
    d.key = "oldquarter"; d.name = "HALDEN ROW";
    d.bounds = { -48, -36, 48, 36 };
    // late afternoon: warm low sun from the west-south-west, hazy warm fog, a few interior lamps
    d.light = { Vec3(0.78f, 0.66f, 0.52f), 0.0080f, normalize(Vec3(-0.72f, 0.34f, 0.40f)), Vec3(1.50f, 1.15f, 0.80f), Vec3(0.27f, 0.25f, 0.25f), 0.0f, false, 4, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    d.teamA = { {-45, 0, -6}, {-45, 0, -2}, {-45, 0, 2}, {-45, 0, 6}, {-42, 0, 8}, {-42, 0, -5.5f}, {-39, 0, 2.5f} };
    d.teamB = mirrored(d.teamA);
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1];
    d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // FFA / survival enemy candidates (first 12 are used by Game::enemySpawns): every quarter of the map, nothing in view of the plazas
    d.ffaSpawns = { {-39, 0, -18}, {39, 0, -18}, {-24, 0, 9}, {24, 0, 9}, {-38, 0, 17}, {38, 0, 17}, {-10, 0, -21.5f}, {10, 0, -21.5f},
                    {-21, 0, -15.5f}, {21, 0, -15.5f}, {0, 0, 24.5f}, {0, 0, 30} };
    d.domPoints = { Vec3(-24, 0, -8.2f), Vec3(0, 0, 6.2f), Vec3(24, 0, -8.2f) };
    d.meta = { "amb_oldquarter_street_tram_bells", "thumb_oldquarter", "Old-town district: tram junction, civic hall, market arcade.", "medium|vertical|day|urban" };
}

void oldQuarterRegisterRules(int mapIndex) {
    const MapDef* d = nullptr;
    MapDef tmp; oldQuarterFillDef(tmp); d = &tmp;
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : d->teamA) { PvpSpawn s; s.pos = p; s.yaw = 0.0f; r.team[0].push_back(s); }
    for (auto& p : d->teamB) { PvpSpawn s; s.pos = p; s.yaw = 3.14159265f; r.team[1].push_back(s); }
    for (auto& p : d->ffaSpawns) { PvpSpawn s; s.pos = p; r.ffa.push_back(s); }
    // fallback tier: quiet corners behind the halls and inside the side rooms
    for (Vec3 p : { Vec3(-24, 0, 9.5f), Vec3(24, 0, 9.5f), Vec3(-38, 0, -18), Vec3(38, 0, -18), Vec3(-9, 0, -31), Vec3(9, 0, -31) }) { PvpSpawn s; s.pos = p; r.fallback.push_back(s); }
    char nm = 'A';
    for (auto& p : d->domPoints) { PvpPoint pt; pt.pos = p; pt.radius = 4.0f; pt.name = nm++; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 60; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(mapIndex, r);
}

// ---------------------------------------------------------------------------------------------------------------- build
static void dressing(LevelKit& k) {
    auto P = [&](float x, float y, float z, int axis, float w, float h, V3 c, float e = 1.0f) { k.poster(V3(x, y, z), axis, w, h, c, e); };
    // ---- shop signs over the doors, north row (faces +z at z = -23.5 + 0.17), mirrored on the south row (faces -z)
    struct Sg { float x, w; V3 c; };
    const Sg signs[] = { {-39.8f, 2.4f, V3(0.22f, 0.40f, 0.52f)}, {-35.0f, 2.6f, V3(0.68f, 0.24f, 0.20f)}, {-30.9f, 2.4f, V3(0.24f, 0.46f, 0.34f)},
                         {-24.9f, 2.6f, V3(0.84f, 0.74f, 0.52f)}, {-19.9f, 2.4f, V3(0.28f, 0.28f, 0.52f)} };
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) {
        float x = signs[i].x;
        // west and east use different colour order for the same footprints
        V3 c = s < 0 ? signs[i].c : signs[(i + 2) % 5].c;
        float xx = s * x;
        P(xx, 2.95f, -23.5f + 0.17f, 2, signs[i].w, 0.55f, c);
        P(xx, 2.95f, 23.5f - 0.17f, 3, signs[i].w, 0.55f, c * 0.92f);
        P(xx, 2.55f, -23.5f + 0.17f, 2, signs[i].w * 0.6f, 0.1f, V3(0.12f, 0.12f, 0.12f));
        P(xx, 2.55f, 23.5f - 0.17f, 3, signs[i].w * 0.6f, 0.1f, V3(0.12f, 0.12f, 0.12f));
    }
    // ---- civic: clock board over the forecourt screen, tower with four clock faces, banner strips
    P(0.21f, 2.0f, -20.4f, 0, 4.6f, 1.4f, V3(0.88f, 0.84f, 0.70f));              // screen face (towards the east)
    P(-0.21f, 2.0f, -20.4f, 1, 4.6f, 1.4f, V3(0.70f, 0.20f, 0.18f));             // screen face (towards the west)
    P(0, 6.7f, -23.5f + 0.17f, 2, 8.0f, 0.5f, V3(0.18f, 0.22f, 0.36f));          // civic name band
    P(0, 6.1f, -23.5f + 0.17f, 2, 3.0f, 0.18f, V3(0.84f, 0.74f, 0.40f));
    k.boxM(MAT_CONCRETE, Mat4::translation(V3(0, 7.5f + 2.6f, -29.5f)), V3(3.6f, 5.2f, 3.6f), V3(0.70f, 0.64f, 0.52f), 2.0f);           // clock tower body (landmark, visual)
    k.boxM(MAT_CONCRETE, Mat4::translation(V3(0, 7.5f + 5.6f, -29.5f)), V3(4.2f, 0.5f, 4.2f), V3(0.40f, 0.42f, 0.46f), 1.0f);
    for (int a = 0; a < 4; a++) {
        float dx = a == 0 ? 1.81f : a == 1 ? -1.81f : 0, dz = a == 2 ? 1.81f : a == 3 ? -1.81f : 0;
        k.poster(V3(dx, 7.5f + 3.6f, -29.5f + dz), a, 2.2f, 2.2f, V3(0.92f, 0.90f, 0.80f), 1.0f);
        k.poster(V3(dx * 1.005f, 7.5f + 3.6f, -29.5f + dz * 1.005f), a, 0.12f, 1.0f, V3(0.08f, 0.08f, 0.08f), 1.0f);
        k.poster(V3(dx * 1.01f, 7.5f + 3.9f, -29.5f + dz * 1.01f), a, 0.8f, 0.1f, V3(0.08f, 0.08f, 0.08f), 1.0f);
    }
    // ---- halls: gable signs and awnings in different colours (west: teal / east: orange-and-cream market stripes)
    for (int s = -1; s <= 1; s += 2) {
        V3 base = s < 0 ? V3(0.20f, 0.46f, 0.46f) : V3(0.82f, 0.46f, 0.16f);
        float fx = s * 18.0f + (s < 0 ? 0.17f : -0.17f);              // inner face of the hall (towards the junction)
        int ax = s < 0 ? 0 : 1;
        P(fx, 3.5f, 0, ax, 7.0f, 0.6f, base);
        P(fx, 3.0f, 0, ax, 3.0f, 0.2f, V3(0.9f, 0.88f, 0.76f));
        k.awning(V3(s * 18.0f - s * 0.15f, 0, -6.0f), s < 0 ? 0 : 1, 2.6f, 1.6f, 2.8f, base);
        k.awning(V3(s * 18.0f - s * 0.15f, 0, 6.0f), s < 0 ? 0 : 1, 2.6f, 1.6f, 2.8f, base * 0.9f);
        float ox = s * 30.0f + (s < 0 ? -0.17f : 0.17f);              // outer face (plaza side)
        P(ox, 3.4f, 0, s < 0 ? 1 : 0, 6.0f, 0.7f, s < 0 ? V3(0.82f, 0.74f, 0.30f) : V3(0.22f, 0.40f, 0.62f));
        k.awning(V3(s * 18.0f - s * 0.15f, 0, 0), s < 0 ? 0 : 1, 3.2f, 1.8f, 2.9f, s < 0 ? V3(0.72f, 0.74f, 0.70f) : V3(0.72f, 0.24f, 0.16f));
    }
    // ---- tram shelter sign + route plates, rail ties
    P(0.17f, 2.1f, 0, 0, 5.0f, 0.3f, V3(0.18f, 0.40f, 0.62f));
    P(-0.17f, 2.1f, 0, 1, 5.0f, 0.3f, V3(0.62f, 0.30f, 0.18f));
    P(0.17f, 1.4f, 0, 0, 3.6f, 0.8f, V3(0.86f, 0.84f, 0.76f));
    P(-0.17f, 1.4f, 0, 1, 3.6f, 0.8f, V3(0.86f, 0.84f, 0.76f));
    for (float x = -17.0f; x <= 17.0f; x += 1.2f) k.boxM(MAT_WOOD, Mat4::translation(V3(x, 0.025f, 5.0f)), V3(0.22f, 0.05f, 2.0f), V3(0.30f, 0.24f, 0.18f), 1.0f);
    // catenary poles (thin colliders, tight)
    for (float x : { -14.0f, 14.0f }) { k.cyl(MAT_METAL, V3(x, 0, 8.5f), 0.12f, 6.0f, V3(0.30f, 0.32f, 0.34f), true, 8, 1.0f); k.tube(MAT_METAL, V3(x, 5.8f, 8.5f), V3(x, 5.8f, 5.0f), 0.04f, V3(0.28f, 0.3f, 0.32f), false, 6); }
    // ---- plaza & market signs
    P(-47.74f, 2.4f, -3.0f, 0, 4.0f, 1.0f, V3(0.84f, 0.70f, 0.22f));           // HALDEN BUS STATION board on the west wall
    P(-47.74f, 2.4f, 3.0f, 0, 4.0f, 1.0f, V3(0.20f, 0.36f, 0.58f));
    P(47.74f, 2.4f, -3.0f, 1, 4.0f, 1.0f, V3(0.72f, 0.22f, 0.18f));            // MARKET LOADING
    P(47.74f, 2.4f, 3.0f, 1, 4.0f, 1.0f, V3(0.86f, 0.80f, 0.60f));
    // ---- brick patch / stain decals (vertex-colour variation on the big faces)
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 7; i++) {
        float x = s * (18.0f + 4.1f * i), tint = 0.8f + 0.06f * ((i * 5) % 4);
        P(x, 1.0f, -23.5f + 0.16f, 2, 1.6f, 1.2f, V3(0.42f, 0.30f, 0.24f) * tint, 0.9f);
        P(x + 1.9f, 0.45f, 23.5f - 0.16f, 3, 2.2f, 0.7f, V3(0.36f, 0.32f, 0.28f) * tint, 0.9f);
    }
    // oil stains and painted lines
    k.plane(MAT_WHITE, V3(-6, 0, -17), 3.0f, 1.6f, V3(0.12f, 0.12f, 0.13f), 1.0f, 0.03f);
    k.plane(MAT_WHITE, V3(11, 0, -15), 2.4f, 1.8f, V3(0.12f, 0.12f, 0.13f), 1.0f, 0.03f);
    for (float x = -40.0f; x <= 40.0f; x += 4.0f) k.plane(MAT_WHITE, V3(x, 0, -17.75f), 1.6f, 0.14f, V3(0.9f, 0.86f, 0.5f), 1.0f, 0.03f);
    for (float x = -40.0f; x <= 40.0f; x += 4.0f) k.plane(MAT_WHITE, V3(x, 0, 21.3f), 1.2f, 0.12f, V3(0.9f, 0.86f, 0.5f), 1.0f, 0.03f);
}

int g_oqTriangles = 0, g_oqDrawCalls = 0;

void oldQuarterBuild(Game& g) {
    std::vector<GeoItem> items = oldQuarterManifest();
    { std::vector<std::string> probs; int n = validateManifest(items, &probs); if (n) { for (auto& p : probs) logLine("[oldquarter] manifest problem: %s", p.c_str()); } }
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x0D17A5u;
    g.trav.clear();
    buildManifest(k, items);
    dressing(k);
    // ladders to the shop-block roofs (fire escapes in the 3.5 m side passages)
    g.trav.addLadder(V3(-16.85f, 0.0f, -28.8f), 3.6f, 1, 0.9f, 0.3f);
    g.trav.addLadder(V3(16.85f, 0.0f, -28.8f), 3.6f, 0, 0.9f, 0.3f);
    k.ladderVisual(V3(-16.80f, 0, -28.8f), 3.6f, 0);
    k.ladderVisual(V3(16.80f, 0, -28.8f), 3.6f, 1);
    // street furniture: lamps on the pavements, bins, hydrants
    for (float x : { -36.0f, -8.0f, 8.0f, 36.0f }) { k.streetLamp(V3(x, 0, -22.4f), 0, 5.0f, V3(1.2f, 1.0f, 0.7f), false); k.streetLamp(V3(x, 0, 22.4f), 3.14159f, 5.0f, V3(1.2f, 1.0f, 0.7f), false); }
    k.trashBin(V3(-33.5f, 0, -22.4f)); k.trashBin(V3(33.5f, 0, -22.4f)); k.hydrant(V3(-12.0f, 0, -22.4f)); k.hydrant(V3(12.0f, 0, 22.4f));
    k.bollard(V3(-16.0f, 0, 3.0f), 0.9f, V3(0.3f, 0.3f, 0.32f)); k.bollard(V3(16.0f, 0, 3.0f), 0.9f, V3(0.3f, 0.3f, 0.32f));
    k.bollard(V3(-16.0f, 0, 8.0f), 0.9f, V3(0.3f, 0.3f, 0.32f)); k.bollard(V3(16.0f, 0, 8.0f), 0.9f, V3(0.3f, 0.3f, 0.32f));
    // planter greenery (visual): flat canopy on top of each planter
    for (Vec3 p : { V3(-8, 0.92f, -6), V3(8, 0.92f, -6), V3(-9.5f, 0.92f, 7), V3(9.5f, 0.92f, 7), V3(0, 0.92f, 8.2f) }) k.plane(MAT_GROUND, p, 1.0f, 1.0f, green, 1.0f, p.y);
    // interior lamps: lobby, both halls, newsagent, depot (the nearest few are uploaded as real point lights)
    const V3 warm(1.0f, 0.82f, 0.56f);
    for (Vec3 p : { V3(0, 3.0f, -29.5f), V3(-24, 3.7f, -8.0f), V3(24, 3.7f, -8.0f), V3(-24, 3.7f, 8.0f), V3(24, 3.7f, 8.0f), V3(0, 2.8f, 16.0f), V3(0, 3.8f, 29.5f), V3(-9, 2.8f, -30), V3(9, 2.8f, -30) }) g.lamps.push_back({ p, warm });
    g.trav.addSafetyFloor(-60.0f, -48.0f, 60.0f, 48.0f, -0.6f);
    k.finish(g.levelMeshes);
    {   // LevelKit::validate assumes a +-37 m map, so connectivity is checked by --maptest / --oqtest on the real nav graph; log the frame-time proxy here
        int tris = 0, calls = 0; for (int i = 0; i < MAT_COUNT; i++) { tris += (int)k.mb[i].indices.size() / 3; if (!k.mb[i].indices.empty()) calls++; }
        g_oqTriangles = tris; g_oqDrawCalls = calls;
        logLine("[level oldquarter] triangles=%d drawCalls=%d colliders=%d lamps=%d", tris, calls, (int)g.colliders.size(), (int)g.lamps.size());
    }
}
