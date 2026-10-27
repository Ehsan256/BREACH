// RELAY TOWER (key "relay") - 58 x 52 m remote communications station for TDM / FFA / Domination, also usable by co-op / zombie waves.
// Layout reference: BREACH_PvP_Maps.md Part I, Map 3 "Relay Tower" (an original BREACH map; no third-party level is copied).
// All dimensions are BREACH estimates scaled to the engine (player 1.8 m, riser 0.30 m).
//
// Plan (x east, z south, y up; playable x in [-29,29], z in [-26,26]; team ALPHA = south / z+, BRAVO = north / z-):
//   * central pad     26 x 16 m concrete pad, top 1.0 m (mantle height), carrying the relay tower
//   * cable trench    4.4 m wide channel through the pad along x (floor = ground, banks 1.0 m), open at both ends, two ramps up
//                     onto the pad (south bank at x=-8, north bank at x=+8), serpentine cable cabinets break every sightline
//   * tower           12 x 12 m service deck at y 3.9 on four columns (covered approach under it, switchgear + transformer cover),
//                     two stairs (south and north side, 13 risers + landing); 4 x 4 x 3 m equipment core with a ladder (west face)
//                     to the 4 x 4 m upper platform at y 6.9 (opaque panels north / south: it overlooks the centre, not the spawns)
//   * spawn halls     roofed 16 x 8 m maintenance (south) / generator (north) halls, two doors each (west + centre / east + centre),
//                     interior baffles behind the doors; MIR_Z pair (so both teams have identical exits and travel)
//   * west route      two service sheds (offset doorways, windows with 1.0 m sills) + 3.4 m exterior passage
//   * east route      inner broken wall (staggered gaps, one low ruin) + outer strip with staggered jersey barriers and the broken perimeter
//   * domination      A west yard (-18.6, 4.8), B tower base (0, 0), C east yard (20.2, -5.4): A is team ALPHA's, C is team BRAVO's
// Everything is built from a GeoItem manifest (south half + MIR_Z mirror; only the trench cabinets, bank ramps and under-deck cover are ROT180 pairs).
#define private public     // the registry build function reaches Game internals (same trick as level_maptest.cpp)
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#undef private
#include "level_relay.h"
#include <cmath>
#include <algorithm>

RelayStats g_relayStats;

namespace {
typedef Vec3 V3;
const V3 cConc(0.66f, 0.62f, 0.54f), cConcD(0.50f, 0.47f, 0.42f), cSand(0.74f, 0.66f, 0.50f), cSteel(0.44f, 0.48f, 0.52f),
         cRust(0.58f, 0.34f, 0.22f), cYellow(0.86f, 0.68f, 0.14f), cWood(0.62f, 0.48f, 0.30f), cTeal(0.22f, 0.40f, 0.42f),
         cRed(0.62f, 0.20f, 0.16f), cGreen(0.30f, 0.42f, 0.28f), cPad(0.58f, 0.56f, 0.50f), cDeck(0.40f, 0.43f, 0.46f);

struct Builder {
    std::vector<GeoItem> V;
    GeoItem* mk(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    // wall along x between x0..x1 at z; ops are world x intervals {a, b, y0, y1}
    GeoItem* wallX(const std::string& id, float x0, float x1, float z, float h, float th, int mat, V3 col, std::vector<GeoOpening> ops = {}, float y = 0) {
        GeoItem* g = mk(id, GC_WALL, GK_WALL, V3((x0 + x1) * 0.5f, y, z), 0, V3(x1 - x0, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - x0, o.b - x0, o.y0, o.y1, 0 });
        return g;
    }
    GeoItem* wallZ(const std::string& id, float z0, float z1, float x, float h, float th, int mat, V3 col, std::vector<GeoOpening> ops = {}, float y = 0) {
        GeoItem* g = mk(id, GC_WALL, GK_WALL, V3(x, y, (z0 + z1) * 0.5f), 90, V3(z1 - z0, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - z0, o.b - z0, o.y0, o.y1, 0 });
        return g;
    }
    // solid box standing on the ground: centre (cx, cz), size sx (x) / sz (z) / h
    GeoItem* box(const std::string& id, float cx, float cz, float sx, float sz, float h, int mat, V3 col, GeoCat cat = GC_COVER, float y = 0) {
        return mk(id, cat, GK_BOX, V3(cx, y, cz), 0, V3(sx, h, sz), mat, col);
    }
    GeoItem* slab(const std::string& id, float cx, float cz, float sx, float sz, float topY, float th, int mat, V3 col) {
        return mk(id, GC_FLOOR, GK_SLAB, V3(cx, topY, cz), 0, V3(sx, th, sz), mat, col);
    }
    GeoItem* door(const std::string& id, float x, float z, bool alongX, float w, float h, V3 col) {
        return mk(id, GC_DOOR, GK_DOOR, V3(x, 0, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.4f), MAT_METAL, col);
    }
    GeoItem* window(const std::string& id, float x, float z, bool alongX, float w, float sill, float h, V3 col) {
        GeoItem* g = mk(id, GC_WINDOW, GK_WINDOW, V3(x, sill, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.4f), MAT_WHITE, col);
        g->flags = 0;      // open frame: pane is decoration, the sill/lintel are in the wall openings
        return g;
    }
};

const float TH = 1.0f;          // pad top
const float DECK = 3.9f;        // service deck top
const float PLAT = 6.9f;        // upper platform top
}

std::vector<GeoItem> relayManifest() {
    Builder B;
    auto& V = B.V;
    typedef GeoOpening O;

    // ======================================================================== ground + perimeter
    { auto* g = B.slab("rl_ground", 0, 0, 120, 120, 0.0f, 0.2f, MAT_GROUND, V3(0.70f, 0.63f, 0.50f)); g->flags = GF_VISUAL_ONLY; g->notes = "dry hardpan, no collider"; }
    { auto* g = B.slab("rl_apron", 0, 0, 56.0f, 50.0f, 0.012f, 0.1f, MAT_ASPHALT, V3(0.66f, 0.64f, 0.60f)); g->flags = GF_VISUAL_ONLY; g->notes = "worn concrete apron inside the fence"; }
    const float PH = 3.0f, PT = 0.5f;
    B.wallX("rl_per_n", -29.0f, 29.0f, -25.75f, PH, PT, MAT_CONCRETE, cConcD)->notes = "north perimeter";
    B.wallX("rl_per_s", -29.0f, 29.0f, 25.75f, PH, PT, MAT_CONCRETE, cConcD)->notes = "south perimeter";
    B.wallZ("rl_per_w", -25.5f, 25.5f, -28.75f, PH, PT, MAT_CONCRETE, cConcD)->notes = "west perimeter (intact)";
    // broken east perimeter (cosmetic breaches: the playable clamp keeps everybody inside), south half then mirrored
    size_t e0 = V.size();
    B.wallZ("rl_pe_a", 3.0f, 8.0f, 28.75f, PH, PT, MAT_CONCRETE, cConcD);
    B.wallZ("rl_pe_b", 8.0f, 10.5f, 28.75f, 0.9f, PT, MAT_CONCRETE, cConcD)->notes = "collapsed section, rubble";
    B.wallZ("rl_pe_c", 10.5f, 15.5f, 28.75f, PH, PT, MAT_CONCRETE, cConcD);
    B.wallZ("rl_pe_d", 17.5f, 25.5f, 28.75f, PH, PT, MAT_CONCRETE, cConcD)->notes = "gap z 15.5..17.5 = breach";
    B.wallZ("rl_pe_e", -3.0f, 3.0f, 28.75f, 2.2f, PT, MAT_CONCRETE, cConcD)->notes = "centre section, partly collapsed";
    size_t e1 = V.size();
    mirrorRange(V, e0, e1 - 1, MIR_Z, "_n");     // everything except the centre piece

    // ======================================================================== central pad + trench (ROT180 pairs)
    size_t p0 = V.size();
    B.slab("rl_pad_s1", -11.1f, 5.1f, 3.8f, 5.8f, TH, 1.0f, MAT_CONCRETE, cPad)->notes = "south bank west of the ramp notch";
    B.slab("rl_pad_s2", -8.0f, 7.1f, 2.4f, 1.8f, TH, 1.0f, MAT_CONCRETE, cPad)->notes = "behind the ramp";
    B.slab("rl_pad_s3", 3.1f, 5.1f, 19.8f, 5.8f, TH, 1.0f, MAT_CONCRETE, cPad)->notes = "south bank east of the ramp notch";
    // trench cable cabinets: 1.4 m long, 1.9 m high, 2.6 m wide of the 4.4 m trench -> 1.8 m passage on the opposite side
    B.box("rl_tr_cab1", -10.3f, 0.9f, 1.4f, 2.6f, 1.9f, MAT_METAL, cSteel)->notes = "cable junction cabinet, passage on the north side";
    B.box("rl_tr_cab2", 2.5f, 0.9f, 1.4f, 2.6f, 1.9f, MAT_METAL, cRust)->notes = "cable junction cabinet under the deck";
    // under-deck cover: switchgear row and transformer (south), tall enough (1.9 m) to break lines from the trench and the pad
    B.box("rl_sw1", -3.4f, 3.5f, 3.6f, 1.4f, 1.9f, MAT_METAL, cSteel, GC_COVER, TH)->notes = "switchgear row";
    B.box("rl_tf1", 3.0f, 5.3f, 2.8f, 1.8f, 1.9f, MAT_METAL, cTeal, GC_COVER, TH)->notes = "transformer";
    B.box("rl_pad_crate1", 9.6f, 4.0f, 1.0f, 1.0f, 1.0f, MAT_WOOD, cWood, GC_COVER, TH)->notes = "waist-high cover on the pad's east shoulder";
    B.box("rl_pad_reel1", 11.2f, 6.6f, 1.4f, 1.4f, 1.1f, MAT_WOOD, cWood * 0.9f, GC_COVER, TH)->notes = "cable reel stack";
    B.box("rl_pad_col_a", -5.6f, 5.6f, 0.6f, 0.6f, 2.6f, MAT_CONCRETE, cConcD, GC_WALL, TH)->notes = "deck column";
    size_t p1 = V.size();
    mirrorRange(V, p0, p1, ROT180, "_r");
    // deck columns of the other two corners come from the ROT180 copy (-5.6,5.6)->(5.6,-5.6); add the remaining pair
    B.box("rl_pad_col_b", 5.6f, 5.6f, 0.6f, 0.6f, 2.6f, MAT_CONCRETE, cConcD, GC_WALL, TH);
    B.box("rl_pad_col_c", -5.6f, -5.6f, 0.6f, 0.6f, 2.6f, MAT_CONCRETE, cConcD, GC_WALL, TH);

    // ======================================================================== tower (centre, MIR_Z mirrored where it has two sides)
    B.slab("rl_deck", 0, 0, 12.0f, 12.0f, DECK, 0.3f, MAT_METAL, cDeck)->notes = "service deck top y 3.9, over the trench and the pad";
    B.box("rl_core", 0, 0, 4.0f, 4.0f, PLAT - DECK, MAT_METAL, cSteel * 0.9f, GC_WALL, DECK)->notes = "equipment core, top y 6.9 = upper platform";
    size_t t0 = V.size();
    B.mk("rl_stairs_s", GC_STAIRS, GK_STAIRS, V3(0, 0, 12.66f), 270, V3(1.8f, DECK, 1.2f), MAT_CONCRETE, cConc)->notes = "13 risers x 0.30, tread 0.42, 1.2 m landing flush with the deck";
    B.box("rl_deck_pan1", -4.0f, 3.7f, 2.8f, 0.3f, 2.2f, MAT_METAL, cTeal, GC_COVER, DECK)->notes = "opaque equipment panel";
    B.box("rl_deck_pan2", 4.0f, 3.7f, 0.3f, 2.8f, 2.2f, MAT_METAL, cRust, GC_COVER, DECK)->notes = "opaque equipment panel";
    B.box("rl_deck_crate", -4.4f, 1.2f, 1.0f, 1.0f, 1.0f, MAT_WOOD, cWood, GC_COVER, DECK)->notes = "waist-high crate";
    B.box("rl_deck_crate2", 4.6f, 0.9f, 1.2f, 0.9f, 0.9f, MAT_METAL, cYellow * 0.8f, GC_COVER, DECK);
    size_t t1 = V.size();
    mirrorRange(V, t0, t1, MIR_Z, "_n");
    B.mk("rl_ladder", GC_PROP, GK_LADDER, V3(-2.08f, DECK, 0), 180, V3(0.5f, PLAT - DECK, 0.1f), MAT_METAL, cYellow)->flags = 0;
    V.back().notes = "west face of the core, climber stands at x<-2 facing +x; top landing y 6.9";

    // ======================================================================== spawn halls (ROT180 pair)
    size_t h0 = V.size();
    const float HW = 8.0f, HZ0 = 17.0f, HZ1 = 25.2f, HH = 3.3f, HT = 0.4f;
    B.wallX("rl_hs_n", -HW - 0.2f, HW + 0.2f, HZ0, HH, HT, MAT_CONCRETE, cConc, { O{ 3.0f, 4.8f, 0, 2.3f } });
    B.wallX("rl_hs_s", -HW - 0.2f, HW + 0.2f, HZ1, HH, HT, MAT_CONCRETE, cConc);
    B.wallZ("rl_hs_w", HZ0 + 0.2f, HZ1 - 0.2f, -HW, HH, HT, MAT_CONCRETE, cConc, { O{ 19.3f, 21.1f, 0, 2.3f } });
    B.wallZ("rl_hs_e", HZ0 + 0.2f, HZ1 - 0.2f, HW, HH, HT, MAT_CONCRETE, cConc);
    B.slab("rl_hs_roof", 0, (HZ0 + HZ1) * 0.5f, 16.8f, 8.6f, HH + 0.3f, 0.3f, MAT_CONCRETE, cConcD)->notes = "solid roof: nothing on the tower sees into the hall";
    B.wallZ("rl_hs_baf_w", 18.8f, 21.6f, -5.9f, 2.4f, 0.4f, MAT_METAL, cSteel)->notes = "baffle behind the west door";
    B.wallX("rl_hs_baf_n", 2.6f, 5.2f, 19.3f, 2.4f, 0.4f, MAT_METAL, cSteel)->notes = "baffle behind the centre door";
    B.door("rl_hs_door_w", -HW, 20.2f, false, 1.8f, 2.3f, cYellow);
    B.door("rl_hs_door_n", 3.9f, HZ0, true, 1.8f, 2.3f, cYellow);
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_Z, "_n");
    // interior props: south = maintenance depot, north = generator room (same footprints so the halls play the same)
    B.box("rl_hs_lockers", -6.4f, 24.55f, 2.4f, 0.7f, 1.9f, MAT_METAL, cSteel)->notes = "locker row";
    B.box("rl_hs_bench", -1.8f, 24.1f, 2.4f, 0.9f, 1.0f, MAT_WOOD, cWood)->notes = "workbench";
    B.box("rl_hs_shelf", 6.4f, 24.55f, 2.4f, 0.7f, 1.9f, MAT_METAL, cRust);
    B.box("rl_hs_crate", 1.9f, 19.9f, 1.0f, 1.0f, 1.0f, MAT_WOOD, cWood)->notes = "low cover in the hall";
    B.box("rl_hn_gen1", 6.4f, -24.4f, 2.4f, 0.9f, 1.3f, MAT_METAL, cGreen)->notes = "generator set";
    B.box("rl_hn_gen2", -1.8f, -24.1f, 2.4f, 0.9f, 1.3f, MAT_METAL, cGreen * 0.9f);
    B.box("rl_hn_rack", -6.4f, -24.55f, 2.4f, 0.7f, 1.9f, MAT_METAL, cSteel);
    B.box("rl_hn_tank", 1.9f, -19.9f, 1.0f, 1.0f, 1.0f, MAT_METAL, cRust)->notes = "fuel drum crate, low cover";

    // ======================================================================== west: service sheds (south shed, mirrored to the north)
    size_t w0 = V.size();
    const float SX0 = -25.0f, SX1 = -19.0f, SZ0 = 9.0f, SZ1 = 14.5f, SH = 3.0f, ST = 0.4f;
    B.wallX("rl_sh_n", SX0 - 0.2f, SX1 + 0.2f, SZ0, SH, ST, MAT_CONCRETE, cSand, { O{ -24.4f, -22.4f, 0, 2.2f } })->notes = "north door x -24.4..-22.4";
    B.wallX("rl_sh_s", SX0 - 0.2f, SX1 + 0.2f, SZ1, SH, ST, MAT_CONCRETE, cSand, { O{ -21.6f, -19.6f, 0, 2.2f } })->notes = "south door x -21.6..-19.6 (offset from the north door)";
    B.wallZ("rl_sh_w", SZ0 + 0.2f, SZ1 - 0.2f, SX0, SH, ST, MAT_CONCRETE, cSand, { O{ 11.0f, 12.4f, 1.0f, 2.1f } })->notes = "window sill 1.0";
    B.wallZ("rl_sh_e", SZ0 + 0.2f, SZ1 - 0.2f, SX1, SH, ST, MAT_CONCRETE, cSand, { O{ 10.4f, 11.8f, 1.0f, 2.1f } })->notes = "window sill 1.0";
    B.slab("rl_sh_roof", (SX0 + SX1) * 0.5f, (SZ0 + SZ1) * 0.5f, 6.5f, 5.9f, SH + 0.3f, 0.3f, MAT_METAL, cRust * 0.8f)->notes = "corrugated roof (not reachable)";
    B.door("rl_sh_door_n", -23.4f, SZ0, true, 2.0f, 2.2f, cYellow);
    B.door("rl_sh_door_s", -20.6f, SZ1, true, 2.0f, 2.2f, cYellow);
    B.window("rl_sh_win_w", SX0, 11.7f, false, 1.4f, 1.0f, 1.1f, V3(0.55f, 0.75f, 0.85f));
    B.window("rl_sh_win_e", SX1, 11.1f, false, 1.4f, 1.0f, 1.1f, V3(0.55f, 0.75f, 0.85f));
    B.box("rl_sh_bench", -20.6f, 9.9f, 2.2f, 0.9f, 1.0f, MAT_WOOD, cWood)->notes = "workbench inside, east of the north door";
    B.box("rl_sh_cab", -24.4f, 13.6f, 0.9f, 1.8f, 1.9f, MAT_METAL, cSteel)->notes = "tool cabinet, south-west corner";
    B.box("rl_sh_crate", -19.9f, 12.9f, 0.8f, 0.8f, 0.9f, MAT_WOOD, cWood);
    // west yard (domination A) cover and passage cover
    B.mk("rl_wy_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(-22.6f, 0, 3.4f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 0;
    B.mk("rl_wy_crate1", GC_COVER, GK_CRATE, V3(-20.4f, 0, 5.8f), 20, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cWood);
    B.mk("rl_wy_crate2", GC_COVER, GK_CRATE, V3(-21.4f, 0, 7.2f), -10, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, cWood * 0.9f);
    B.mk("rl_wy_jersey", GC_COVER, GK_JERSEY, V3(-18.6f, 0, 2.9f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_wy_car", GC_COVER, GK_CAR, V3(-16.0f, 0, 11.4f), 0, V3(4.8f, 1.7f, 1.9f), MAT_METAL, V3(0.62f, 0.52f, 0.24f))->param = 1;
    B.box("rl_wp_pan_a", -27.75f, 5.5f, 1.5f, 0.3f, 2.2f, MAT_METAL, cSteel, GC_COVER)->notes = "passage chicane: screen on the wall side, 1.85 m gap towards the shed";
    B.box("rl_wp_pan_b", -25.9f, 17.0f, 1.5f, 0.3f, 2.2f, MAT_METAL, cTeal, GC_COVER)->notes = "passage chicane: screen on the shed side, gap towards the wall";
    // hall west yard (corner room west of the spawn hall)
    B.mk("rl_wh_cont", GC_COVER, GK_CONTAINER, V3(-18.0f, 0, 21.5f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cTeal)->notes = "closed container, 3.3 m lane north, 2.5 m south";
    B.mk("rl_wh_jersey", GC_COVER, GK_JERSEY, V3(-12.4f, 0, 19.0f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_wh_drum", GC_COVER, GK_BARREL, V3(-26.4f, 0, 22.4f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cYellow)->param = 0;
    B.box("rl_wh_spool", -13.5f, 23.6f, 1.2f, 1.2f, 0.8f, MAT_WOOD, cWood * 0.9f)->notes = "cable drum";
    { auto* f = B.mk("rl_wh_fence", GC_COVER, GK_CHAINLINK, V3(-26.4f, 0, 19.0f), 0, V3(4.2f, 2.2f, 0.06f), MAT_METAL, cSteel); f->ops = { O{ 1.4f, 2.8f, 0, 2.2f } }; }
    size_t w1 = V.size();
    mirrorRange(V, w0, w1, MIR_Z, "_n");

    // ======================================================================== east: broken inner wall + staggered barriers (south half, mirrored)
    size_t x0 = V.size();
    const float EW = 21.0f, ET = 0.5f;
    B.wallZ("rl_ew_stub", 1.5f, 3.5f, EW, 2.2f, ET, MAT_CONCRETE, cConcD)->notes = "centre stub, gap z -1.5..1.5 and 3.5..6.0";
    B.wallZ("rl_ew_1", 6.0f, 9.5f, EW, 2.6f, ET, MAT_CONCRETE, cConcD);
    B.wallZ("rl_ew_2", 12.5f, 14.5f, EW, 2.2f, ET, MAT_CONCRETE, cConcD)->notes = "stub";
    B.wallZ("rl_ew_3", 14.5f, 16.5f, EW, 1.1f, ET, MAT_CONCRETE, cConcD * 0.9f)->notes = "collapsed low ruin (cover, mantle height)";
    B.wallZ("rl_ew_4", 19.5f, 25.0f, EW, 2.6f, ET, MAT_CONCRETE, cConcD);
    B.wallX("rl_eb_w1", 21.4f, 24.8f, 8.0f, 2.4f, 0.4f, MAT_CONCRETE, cConcD * 0.95f)->notes = "collapsed wall chunk, gap towards the outer wall";
    B.wallX("rl_eb_w2", 24.9f, 28.4f, 12.0f, 2.4f, 0.4f, MAT_CONCRETE, cConcD * 0.9f)->notes = "collapsed wall chunk, gap towards the inner wall (staggered)";
    B.wallX("rl_eb_w3", 21.4f, 25.0f, 21.0f, 2.4f, 0.4f, MAT_CONCRETE, cConcD * 0.95f)->notes = "collapsed wall chunk";
    B.box("rl_ey_cab", 18.6f, 8.6f, 1.4f, 1.4f, 2.2f, MAT_METAL, cTeal)->notes = "relay cabinet: tall cover and a sightline break in the east yard";
    B.mk("rl_eb_j3", GC_COVER, GK_JERSEY, V3(23.4f, 0, 16.5f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_eb_j5", GC_COVER, GK_JERSEY, V3(24.0f, 0, 3.4f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_eb_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(25.8f, 0, 5.8f), 180, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 2;
    B.mk("rl_eb_cont", GC_COVER, GK_CONTAINER, V3(16.5f, 0, 14.0f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust)->notes = "east lane container, gaps 2.3 m west / 3 m east";
    B.mk("rl_ey_jersey", GC_COVER, GK_JERSEY, V3(16.2f, 0, 3.6f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc)->notes = "east yard (domination C) cover";
    B.mk("rl_ey_crate2", GC_COVER, GK_CRATE, V3(19.6f, 0, 6.8f), -5, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, cWood * 0.9f);
    B.box("rl_ey_spool", 12.0f, 21.4f, 1.3f, 1.3f, 0.8f, MAT_WOOD, cWood * 0.9f);
    B.mk("rl_eh_cont", GC_COVER, GK_CONTAINER, V3(14.0f, 0, 22.0f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cSteel)->notes = "south-east pocket container";
    size_t x1 = V.size();
    mirrorRange(V, x0, x1, MIR_Z, "_n");

    // ======================================================================== forecourt cover between the halls and the pad (south half, mirrored)
    size_t f0 = V.size();
    B.mk("rl_fc_cont1", GC_COVER, GK_CONTAINER, V3(-9.5f, 0, 15.2f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cGreen)->notes = "forecourt container, west of the stairs";
    B.box("rl_fc_gen", 4.2f, 11.4f, 2.4f, 1.6f, 2.0f, MAT_METAL, cTeal)->notes = "transformer cabinet east of the stairs";
    B.box("rl_wl_tank", -13.5f, 5.0f, 1.4f, 1.4f, 2.2f, MAT_METAL, cSand * 0.9f)->notes = "storage tank, west lane";
    B.box("rl_el_tank", 13.5f, 5.0f, 1.4f, 1.4f, 2.2f, MAT_METAL, cSand * 0.9f)->notes = "storage tank, east lane";
    B.box("rl_fc_cab", 9.4f, 11.8f, 1.4f, 1.4f, 2.2f, MAT_METAL, cRust)->notes = "relay cabinet east of the spawn hall";
    B.mk("rl_fc_jersey1", GC_COVER, GK_JERSEY, V3(-3.8f, 0, 15.0f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_fc_jersey2", GC_COVER, GK_JERSEY, V3(5.8f, 0, 15.4f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("rl_fc_crate", GC_COVER, GK_CRATE, V3(-2.4f, 0, 10.6f), 25, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cWood);
    B.mk("rl_fc_barrels", GC_PROP, GK_BARREL, V3(2.4f, 0, 13.8f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cYellow)->param = 0;
    size_t f1 = V.size();
    mirrorRange(V, f0, f1, MIR_Z, "_n");

    // ======================================================================== volumes
    { auto* v = B.mk("rl_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-18.6f, 1.0f, 4.8f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination A, west yard, ALPHA side"; }
    { auto* v = B.mk("rl_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1.0f, 0), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination B, tower base / trench"; }
    { auto* v = B.mk("rl_dom_c", GC_VOLUME, GK_VOL_DOM, V3(20.2f, 1.0f, -5.4f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination C, east yard, BRAVO side"; }
    { auto* v = B.mk("rl_safe_s", GC_VOLUME, GK_VOL_SAFE, V3(0, 1.6f, 21.1f), 0, V3(16, 3.2f, 8), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    { auto* v = B.mk("rl_safe_n", GC_VOLUME, GK_VOL_SAFE, V3(0, 1.6f, -21.1f), 0, V3(16, 3.2f, 8), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    // beyond the broken perimeter / outside the compound: the site sits on a ridge, anything past the wall falls
    { auto* v = B.mk("rl_kill_w", GC_VOLUME, GK_VOL_KILL, V3(-34.6f, 0, 0), 0, V3(10, 100, 80), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = B.mk("rl_kill_e", GC_VOLUME, GK_VOL_KILL, V3(34.6f, 0, 0), 0, V3(10, 100, 80), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = B.mk("rl_kill_n", GC_VOLUME, GK_VOL_KILL, V3(0, 0, -31.6f), 0, V3(80, 100, 10), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = B.mk("rl_kill_s", GC_VOLUME, GK_VOL_KILL, V3(0, 0, 31.6f), 0, V3(80, 100, 10), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    return V;
}

void buildLevelRelay(Game& g) {
    std::vector<GeoItem> V = relayManifest();
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x7E1A9u;
    g.trav.clear();
    GeoBuildResult br = buildManifest(k, V);

    // ---- trench: ramps up onto the pad (south bank x=-8, north bank x=+8) + floor, cable trays, kerbs
    k.ramp(MAT_CONCRETE, V3(-8.0f, 0, 4.2f), V3(2.4f, 0, 4.0f), 2, TH, cConc * 0.95f);
    k.ramp(MAT_CONCRETE, V3(8.0f, 0, -4.2f), V3(2.4f, 0, 4.0f), 3, TH, cConc * 0.95f);
    k.plane(MAT_CONCRETE, V3(0, 0, 0), 26.0f, 4.4f, V3(0.42f, 0.41f, 0.38f), 3.0f, 0.02f);
    for (int s = -1; s <= 1; s += 2) {
        k.tube(MAT_METAL, V3(-13.0f, 0.55f, s * 2.12f), V3(13.0f, 0.55f, s * 2.12f), 0.05f, cSteel * 0.8f, false, 6);
        k.tube(MAT_METAL, V3(-13.0f, 0.80f, s * 2.12f), V3(13.0f, 0.80f, s * 2.12f), 0.05f, cYellow * 0.7f, false, 6);
        for (int i = -6; i <= 6; i++) k.boxM(MAT_METAL, Mat4::translation(V3(i * 2.0f, 0.68f, s * 2.16f)), V3(0.08f, 0.5f, 0.06f), cSteel * 0.7f, 1.0f);
    }
    // loose cable runs on the floor: debris-flagged so they never snag
    for (int i = 0; i < 9; i++) {
        float x = -11.0f + i * 2.6f;
        g.colliders.push_back(debrisBox(V3(x - 0.05f, 0, -2.0f), V3(x + 0.05f, 0.1f, 2.0f)));
        k.boxM(MAT_ASPHALT, Mat4::translation(V3(x, 0.05f, 0)), V3(0.1f, 0.1f, 4.0f), V3(0.07f, 0.07f, 0.08f), 1.0f);
    }
    // ---- tower: rails, mast, signage
    const V3 rail(0.82f, 0.64f, 0.12f);
    const float RH = 1.2f;
    auto R = [&](float y, float ax, float az, float bx, float bz) { k.railing(V3(ax, y, az), V3(bx, y, bz), RH, rail, true); };
    R(DECK, -5.9f, -5.9f, -5.9f, 5.9f); R(DECK, 5.9f, -5.9f, 5.9f, 5.9f);
    R(DECK, -5.9f, 5.9f, -0.95f, 5.9f); R(DECK, 0.95f, 5.9f, 5.9f, 5.9f);
    R(DECK, -5.9f, -5.9f, -0.95f, -5.9f); R(DECK, 0.95f, -5.9f, 5.9f, -5.9f);
    // upper platform: west edge open at the ladder, north / south edges carry opaque panels, east edge railed
    R(PLAT, -1.9f, -1.9f, -1.9f, -0.6f); R(PLAT, -1.9f, 0.6f, -1.9f, 1.9f);
    R(PLAT, 1.9f, -1.9f, 1.9f, 1.9f);
    R(PLAT, -1.9f, -1.9f, -1.2f, -1.9f); R(PLAT, 1.2f, -1.9f, 1.9f, -1.9f);
    R(PLAT, -1.9f, 1.9f, -1.2f, 1.9f); R(PLAT, 1.2f, 1.9f, 1.9f, 1.9f);
    k.box(MAT_METAL, V3(0, PLAT + 1.1f, -1.85f), V3(2.4f, 2.2f, 0.2f), cTeal, true);
    k.box(MAT_METAL, V3(0, PLAT + 1.1f, 1.85f), V3(2.4f, 2.2f, 0.2f), cRust, true);
    g.trav.addLadder(V3(-2.0f, DECK, 0), PLAT, 0, 0.9f, 0.3f);
    // lattice mast (visual only, no colliders): four legs converging to the beacon, rings every 2.8 m, dish, beacons
    const float MAST = 18.0f;
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        k.tube(MAT_METAL, V3(sx * 1.55f, PLAT, sz * 1.55f), V3(sx * 0.18f, PLAT + MAST, sz * 0.18f), 0.07f, cSteel * 0.85f, false, 6);
    for (int i = 1; i <= 6; i++) {
        float t = i / 6.5f, y = PLAT + MAST * t, hw = 1.55f + (0.18f - 1.55f) * t;
        k.tube(MAT_METAL, V3(-hw, y, -hw), V3(hw, y, -hw), 0.035f, cSteel * 0.7f, false, 5);
        k.tube(MAT_METAL, V3(hw, y, -hw), V3(hw, y, hw), 0.035f, cSteel * 0.7f, false, 5);
        k.tube(MAT_METAL, V3(hw, y, hw), V3(-hw, y, hw), 0.035f, cSteel * 0.7f, false, 5);
        k.tube(MAT_METAL, V3(-hw, y, hw), V3(-hw, y, -hw), 0.035f, cSteel * 0.7f, false, 5);
        k.tube(MAT_METAL, V3(-hw, y, -hw), V3(hw * 0.7f, y + 2.8f * 0.9f, hw * 0.7f), 0.02f, cSteel * 0.6f, false, 4);
    }
    k.ellipsoid(MAT_METAL, matTY(V3(0.0f, PLAT + 11.0f, -1.2f), 0.3f), V3(1.5f, 0.18f, 1.5f), V3(0.78f, 0.78f, 0.76f), 12, 6, 0.0f, 3u);
    k.ellipsoid(MAT_METAL, matTY(V3(0.0f, PLAT + 14.5f, 1.0f), -0.5f), V3(1.1f, 0.14f, 1.1f), V3(0.74f, 0.74f, 0.72f), 12, 6, 0.0f, 5u);
    k.boxM(MAT_WHITE, Mat4::translation(V3(0, PLAT + MAST + 0.2f, 0)), V3(0.3f, 0.3f, 0.3f), V3(2.2f, 0.25f, 0.2f), 1.0f);   // red beacon
    k.boxM(MAT_WHITE, Mat4::translation(V3(1.55f, PLAT + 0.25f, 1.55f)), V3(0.15f, 0.15f, 0.15f), V3(2.0f, 0.3f, 0.2f), 1.0f);
    // tower base plates (original signage): hazard stripes on the columns, panel plates on the deck, number plate by each stair
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        k.poster(V3(sx * 5.6f, 2.0f, sz * 5.28f), sz > 0 ? 3 : 2, 0.5f, 1.2f, V3(0.9f, 0.7f, 0.1f), 1.0f);      // hazard plate on every deck column
        k.poster(V3(sx * 5.6f, 3.0f, sz * 5.28f), sz > 0 ? 3 : 2, 0.5f, 0.3f, V3(0.1f, 0.1f, 0.12f), 1.0f);
    }
    for (int s = -1; s <= 1; s += 2) {
        k.poster(V3(0, DECK - 0.15f, s * 6.16f), s > 0 ? 3 : 2, 4.0f, 0.3f, s > 0 ? V3(0.2f, 0.45f, 0.75f) : V3(0.9f, 0.45f, 0.12f), 1.0f);   // deck fascia, ALPHA blue / BRAVO orange
        k.poster(V3(0, DECK - 0.15f, -s * 6.16f), s > 0 ? 2 : 3, 4.0f, 0.3f, s > 0 ? V3(0.9f, 0.45f, 0.12f) : V3(0.2f, 0.45f, 0.75f), 1.0f);
    }
    for (int s = -1; s <= 1; s += 2) {
        k.poster(V3(s * 6.16f, DECK - 0.15f, 0), s > 0 ? 0 : 1, 4.0f, 0.3f, V3(0.9f, 0.78f, 0.15f), 1.0f);
        k.poster(V3(s * 5.58f, 1.9f, 0.0f), s > 0 ? 0 : 1, 3.0f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    }
    // ---- hall + shed + yard signage (blocks of colour: no text)
    k.poster(V3(0.0f, 2.55f, 16.78f), 3, 3.0f, 0.5f, V3(0.2f, 0.45f, 0.75f), 1.0f);       // ALPHA hall plate over the centre door side
    k.poster(V3(0.0f, 2.55f, -16.78f), 2, 3.0f, 0.5f, V3(0.9f, 0.45f, 0.12f), 1.0f);      // BRAVO hall plate
    k.poster(V3(-8.23f, 2.55f, 20.2f), 1, 1.8f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    k.poster(V3(-8.23f, 2.55f, -20.2f), 1, 1.8f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
    for (int s = -1; s <= 1; s += 2) {
        k.poster(V3(-22.0f, 2.45f, s * 8.78f), s > 0 ? 3 : 2, 2.4f, 0.45f, V3(0.9f, 0.78f, 0.15f), 1.0f);       // shed plate
        k.poster(V3(-22.0f, 2.2f, s * 8.77f), s > 0 ? 3 : 2, 1.0f, 0.1f, V3(0.12f, 0.12f, 0.12f), 1.0f);
        k.poster(V3(20.72f, 2.0f, s * 7.8f), 1, 2.4f, 0.5f, V3(0.75f, 0.2f, 0.18f), 1.0f);                         // east wall warning plate
        k.sign(V3(-24.0f, 0, s * 3.4f), 0, 2.2f, V3(0.9f, 0.78f, 0.15f), V3(0.1f, 0.1f, 0.1f));                   // yard signs
        k.sign(V3(22.5f, 0, s * 1.2f), 1, 2.2f, V3(0.75f, 0.2f, 0.18f), V3(0.1f, 0.1f, 0.1f));
    }
    // painted lines + oil stains (visual, flush with the ground)
    auto line = [&](float x, float z, float sx, float sz, V3 c) { k.plane(MAT_WHITE, V3(x, 0, z), sx, sz, c, 1.0f, 0.03f); };
    for (int s = -1; s <= 1; s += 2) {
        line(0, s * 14.5f, 14.0f, 0.15f, V3(1.1f, 0.9f, 0.3f));
        line(-18.6f, s * 4.8f, 7.0f, 0.15f, V3(1.1f, 0.9f, 0.3f)); line(-18.6f, s * 4.8f, 0.15f, 7.0f, V3(1.1f, 0.9f, 0.3f));   // A mark
        line(20.2f, s * 5.4f, 7.0f, 0.15f, V3(1.1f, 0.9f, 0.3f)); line(20.2f, s * 5.4f, 0.15f, 7.0f, V3(1.1f, 0.9f, 0.3f));
        k.plane(MAT_WHITE, V3(-8.0f * s, 0, 12.0f * s), 3.2f, 2.2f, V3(0.13f, 0.13f, 0.14f), 1.0f, 0.025f);
        k.plane(MAT_WHITE, V3(17.0f * s, 0, -9.0f * s), 2.6f, 1.8f, V3(0.14f, 0.14f, 0.15f), 1.0f, 0.025f);
    }
    // ---- dressing: dry shrubs and rocks outside the walls (landmarks over the wall; beyond the playable bounds)
    for (int i = 0; i < 9; i++) {
        float t = i / 8.0f;
        k.dryShrub(V3(-29.9f - k.rr(0, 1.4f), 0, -22.0f + 44.0f * t), 1.0f + k.rr(0, 0.5f));
        k.dryShrub(V3(29.9f + k.rr(0, 1.4f), 0, -22.0f + 44.0f * t), 1.0f + k.rr(0, 0.5f));
    }
    k.rock(V3(-32.0f, 0.6f, 14.0f), V3(2.0f, 1.4f, 1.8f), V3(0.58f, 0.50f, 0.40f), false);
    k.rock(V3(33.0f, 0.5f, -12.0f), V3(2.4f, 1.2f, 2.0f), V3(0.60f, 0.52f, 0.42f), false);
    k.lampPost(V3(-24.0f, 0, 0.0f), 6.0f, V3(1.4f, 1.3f, 1.0f), false);
    k.lampPost(V3(24.0f, 0, 0.0f), 6.0f, V3(1.4f, 1.3f, 1.0f), false);

    // ---- stats for the frame-time proxy (before finish() drops the builders)
    g_relayStats = RelayStats();
    g_relayStats.items = (int)V.size();
    for (int m = 0; m < MAT_COUNT; m++) { g_relayStats.verts += (int)k.mb[m].vertices.size(); g_relayStats.indices += (int)k.mb[m].indices.size(); if (!k.mb[m].indices.empty()) g_relayStats.drawCalls++; }
    g_relayStats.stairFlights = br.stairs;
    k.finish(g.levelMeshes);
    // kill volumes recorded by the manifest -> traversal
    for (const GeoVolume& gv : geoVolumes()) {
        if (gv.kind == GK_VOL_KILL) { g.trav.addKillVolume(AABB{ gv.mn, gv.mx }, 0.0f); g_relayStats.volumes++; }
    }
    g.trav.addSafetyFloor(-45.0f, -45.0f, 45.0f, 45.0f, -0.6f);
    g_relayStats.ladders = (int)g.trav.ladders.size();
    g_relayStats.colliders = (int)g.colliders.size();
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    k.validate("relay", g.playerSpawn, es, g.enemySpawnCount);
}

// MapDef entry + PvP rules (called once from mapdef.cpp's registry with the id the entry gets)
void relayDefine(MapDef& d, int id) {
    d.id = id; d.key = "relay"; d.name = "RELAY TOWER"; d.hidden = true; d.build = buildLevelRelay;
    d.bounds = { -29.0f, -26.0f, 29.0f, 26.0f };
    // hard dry daylight: high sun, warm white, light dusty haze
    d.light = { Vec3(0.74f, 0.70f, 0.62f), 0.0050f, normalize(Vec3(-0.32f, 0.80f, 0.50f)), Vec3(1.55f, 1.40f, 1.12f), Vec3(0.27f, 0.28f, 0.30f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    const Vec3 a[6] = { {-1.0f, 0, 19.9f}, {-2.2f, 0, 21.8f}, {0.4f, 0, 22.8f}, {3.0f, 0, 21.8f}, {5.6f, 0, 22.8f}, {-4.5f, 0, 22.6f} };
    for (auto& p : a) { d.teamA.push_back(p); d.teamB.push_back(Vec3(p.x, p.y, -p.z)); }
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
    d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // free-for-all / co-op wave candidates: halls, both lanes, yards, forecourts, trench mouths
    d.ffaSpawns = { {-4.5f, 0, -22.6f}, {11.0f, 0, 20.0f}, {-27.0f, 0, 3.0f}, {27.0f, 0, -3.0f}, {-24.0f, 0, -22.0f}, {26.0f, 0, 19.0f},
                    {-14.0f, 0, -16.0f}, {19.0f, 0, 12.5f}, {-14.0f, 0, 3.0f}, {15.5f, 0, -0.2f}, {-23.0f, 0, -11.5f}, {-5.5f, 0, -13.0f} };
    d.domPoints = { Vec3(-18.6f, 0, 4.8f), Vec3(0, 0, 0), Vec3(20.2f, 0, -5.4f) };
    d.meta = { "amb_relay_wind_hum", "thumb_relay", "Dry relay station: a trench through the pad, a climbable tower, sheds west and a broken wall east.", "small|vertical|day" };
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : d.teamA) r.team[0].push_back({ p, 3.14159265f });          // facing north (-z)
    for (auto& p : d.teamB) r.team[1].push_back({ p, 0.0f });
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, 0.0f });
    r.fallback = { { Vec3(-27.0f, 0, 3.0f), 0 }, { Vec3(27.0f, 0, -3.0f), 0 }, { Vec3(-4.5f, 0, 22.6f), 0 }, { Vec3(4.5f, 0, -22.6f), 0 } };
    const char nm[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = 4.5f; pt.name = nm[i]; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 50; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(id, r);
}
