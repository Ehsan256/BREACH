// SKYLINE SPAN (key "highrise") - 94 x 68 m unfinished high-rise: two rooftop masses with a service hall each, three bridges and a lower tunnel.
// Layout reference: COD Reference 5 "Highrise" (structure only: two roof masses, exposed central crossing, flank routes, service cores, risky edge).
// Source: BREACH_PvP_Maps.md E5 + COD Reference 5. Original geometry / materials / names; every dimension is a BREACH estimate (player 1.8 m, riser 0.30 m).
//
// Plan (x east, z south, y up; playable x in [-47,47], z in [-34,34]; roof top y = 8.0 over a street 8 m below; team ALPHA = west, BRAVO = east):
//   * west / east roof mass   36 x 64 m solid mass x in [-45,-9] / [9,45], z in [-32,32], top y 8.0
//   * spawn court             9.6 x 18 m walled, tarp-roofed court on the outer rim, four doorways + baffles (no sight out, none in)
//   * service hall            21 x 12 m lower floor (y 4.4) cut into each mass, ceiling = roof slab; two columns pairs, generator, crates; 3 stairs (12 risers,
//                             1.2 m landing) to the roof: centre stair house (with a ladder to its 3.4 m lookout roof) and a north / south stair house each
//   * centre bridge           18 m box girder (deck y 8.0, 6 m wide), 2 offset plywood screens on the deck, 2 rail-guarded sides;
//                             inside it a 4.8 m wide service tunnel (y 4.4) with 2 staggered baffles + window openings joins the two halls (lower route)
//   * north bridge            2.6 m steel beam walk at z -22.5 (tarp curtain + jersey barriers), south bridge 3.4 m plank bridge at z +22.5 (different cover)
//   * edge ledge              2.45 m strip behind a 2.6 m hoarding on each long rim (3 doorways each), guard rail with one open 3 m section: high-risk fast flank
//   * north / south lanes     rebar / HVAC / crate / tank / sandbag cover every 8-12 m, a shear wall with window + doorway, an unfinished core shell
//   * kill / fall             explicit kill volumes in the gap and beyond every rim + a safety floor under the whole map
//   * domination              A west centre lane (-17.5, 8, 0), B centre bridge (0, 8, 0), C east centre lane (17.5, 8, 0)
// Everything is a GeoItem manifest (NW quarter + MIR_Z, west centre, ROT180 to the east mass, then the centre pieces).
#define private public     // the registry build function reaches Game internals (same trick as level_maptest.cpp)
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#undef private
#include <cmath>
#include <algorithm>
#include <cstdlib>

struct HighriseStats { int items = 0, colliders = 0, verts = 0, tris = 0, drawCalls = 0, stairFlights = 0, volumes = 0, ladders = 0, lamps = 0; };
HighriseStats g_hrStats;
int hrSelfTest(Game&);        // level_highrise_test.cpp

namespace {
typedef Vec3 V3;
typedef GeoOpening O;
const float R = 8.0f;           // roof top
const float L = 4.4f;           // service floor
const float RAIL = 1.1f;
const V3 cConc(0.62f, 0.61f, 0.58f), cConcD(0.47f, 0.46f, 0.45f), cRoof(0.50f, 0.50f, 0.49f), cSteel(0.44f, 0.48f, 0.53f),
         cRust(0.58f, 0.34f, 0.22f), cOrange(0.92f, 0.46f, 0.10f), cPly(0.68f, 0.55f, 0.36f), cHvac(0.66f, 0.69f, 0.70f),
         cTarpB(0.22f, 0.40f, 0.62f), cTarpO(0.80f, 0.40f, 0.14f), cYellow(0.88f, 0.70f, 0.14f), cDark(0.20f, 0.21f, 0.23f),
         cGlass(0.35f, 0.52f, 0.62f), cGirder(0.40f, 0.42f, 0.45f), cWoodD(0.55f, 0.42f, 0.27f);

struct Builder {
    std::vector<GeoItem> V;
    GeoItem* mk(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    GeoItem* wallX(const std::string& id, float x0, float x1, float z, float h, float th, int mat, V3 col, std::vector<GeoOpening> ops = {}, float y = R) {
        GeoItem* g = mk(id, GC_WALL, GK_WALL, V3((x0 + x1) * 0.5f, y, z), 0, V3(x1 - x0, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - x0, o.b - x0, o.y0, o.y1, 0 });
        return g;
    }
    GeoItem* wallZ(const std::string& id, float z0, float z1, float x, float h, float th, int mat, V3 col, std::vector<GeoOpening> ops = {}, float y = R) {
        GeoItem* g = mk(id, GC_WALL, GK_WALL, V3(x, y, (z0 + z1) * 0.5f), 90, V3(z1 - z0, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - z0, o.b - z0, o.y0, o.y1, 0 });
        return g;
    }
    GeoItem* box(const std::string& id, float cx, float cz, float sx, float sz, float h, int mat, V3 col, GeoCat cat = GC_COVER, float y = R) {
        return mk(id, cat, GK_BOX, V3(cx, y, cz), 0, V3(sx, h, sz), mat, col);
    }
    GeoItem* slab(const std::string& id, float cx, float cz, float sx, float sz, float topY, float th, int mat, V3 col) {
        return mk(id, GC_FLOOR, GK_SLAB, V3(cx, topY, cz), 0, V3(sx, th, sz), mat, col);
    }
    GeoItem* door(const std::string& id, float x, float z, bool alongX, float w, float h, V3 col, float y = R) {
        return mk(id, GC_DOOR, GK_DOOR, V3(x, y, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.3f), MAT_METAL, col);
    }
    GeoItem* window(const std::string& id, float x, float z, bool alongX, float w, float sill, float h, V3 col, float y = R) {
        GeoItem* g = mk(id, GC_WINDOW, GK_WINDOW, V3(x, y + sill, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.3f), MAT_WHITE, col);
        g->flags = 0;
        return g;
    }
    // four-wall shell on the roof (open top: the caller adds the roof slab); per-side openings in world coordinates
    void shell(const std::string& p, float x0, float z0, float x1, float z1, float h, float th, V3 col, std::vector<GeoOpening> n, std::vector<GeoOpening> s,
               std::vector<GeoOpening> w, std::vector<GeoOpening> e, float y = R) {
        wallX(p + "_n", x0 - th * 0.5f, x1 + th * 0.5f, z0, h, th, MAT_CONCRETE, col, n, y);
        wallX(p + "_s", x0 - th * 0.5f, x1 + th * 0.5f, z1, h, th, MAT_CONCRETE, col, s, y);
        wallZ(p + "_w", z0 + th * 0.5f, z1 - th * 0.5f, x0, h, th, MAT_CONCRETE, col, w, y);
        wallZ(p + "_e", z0 + th * 0.5f, z1 - th * 0.5f, x1, h, th, MAT_CONCRETE, col, e, y);
    }
};
}

std::vector<GeoItem> highriseManifest() {
    Builder B;
    auto& V = B.V;

    // ======================================================================== street, skyline (visual only)
    { auto* g = B.slab("hr_street", 0, 0, 220, 170, 0.0f, 0.2f, MAT_ASPHALT, V3(0.32f, 0.33f, 0.35f)); g->flags = GF_VISUAL_ONLY; g->notes = "street level 8 m below the roof, no collider"; }
    {
        struct Sky { float x, z, w, d, h; V3 c; };
        const Sky sk[] = {
            { -72, -40, 22, 20, 46, V3(0.50f, 0.55f, 0.60f) }, { -78, 4, 20, 26, 62, V3(0.44f, 0.48f, 0.54f) }, { -70, 44, 24, 18, 38, V3(0.56f, 0.54f, 0.50f) },
            { 72, -42, 24, 20, 58, V3(0.46f, 0.50f, 0.56f) }, { 80, 2, 22, 24, 42, V3(0.54f, 0.58f, 0.62f) }, { 70, 46, 20, 20, 70, V3(0.42f, 0.46f, 0.52f) },
            { -30, -62, 28, 18, 34, V3(0.58f, 0.56f, 0.52f) }, { 26, -66, 26, 20, 52, V3(0.48f, 0.52f, 0.58f) }, { -4, -78, 30, 16, 74, V3(0.45f, 0.49f, 0.55f) },
            { -26, 62, 26, 20, 44, V3(0.52f, 0.56f, 0.60f) }, { 30, 64, 28, 18, 36, V3(0.57f, 0.55f, 0.51f) }, { 2, 80, 30, 16, 66, V3(0.43f, 0.47f, 0.53f) },
        };
        int i = 0;
        for (const Sky& s : sk) {
            auto* g = B.box("hr_sky" + std::to_string(i++), s.x, s.z, s.w, s.d, s.h, MAT_CONCRETE, s.c, GC_PROP, 0.0f);
            g->flags = GF_VISUAL_ONLY; g->notes = "skyline block outside the bounds, visual only (cheap backdrop instead of a detailed mesh)";
        }
    }

    // ======================================================================== NW quarter (x -45..-9, z -34..0); MIR_Z gives the south quarter
    size_t q0 = V.size();
    B.slab("hr_mass_n", -27.0f, -19.0f, 36.0f, 26.0f, R, R, MAT_CONCRETE, cRoof)->notes = "solid roof mass, top y 8.0 (street is 8 m below)";
    // ---- spawn court (west rim): tarp roof, doors north / east, baffles
    B.wallX("hr_ct_n", -44.8f, -34.8f, -9.0f, 3.2f, 0.4f, MAT_CONCRETE, cConc, { O{ -43.0f, -41.0f, 0, 2.4f } })->notes = "north court wall, doorway x -43..-41";
    B.wallZ("hr_ct_w", -9.0f, 0.0f, -44.6f, 3.2f, 0.4f, MAT_CONCRETE, cConc)->notes = "west court wall on the rim";
    B.wallZ("hr_ct_e", -9.0f, 0.0f, -35.0f, 3.2f, 0.4f, MAT_CONCRETE, cConc, { O{ -7.5f, -5.5f, 0, 2.4f } })->notes = "east court wall, doorway z -7.5..-5.5, solid middle: no straight shot out";
    B.slab("hr_ct_roof", -39.8f, -4.6f, 10.2f, 9.2f, R + 3.4f, 0.3f, MAT_METAL, cTarpB)->notes = "tarp / formwork roof: nothing on the lookouts sees into the court";
    B.door("hr_ct_door_n", -42.0f, -9.0f, true, 2.0f, 2.4f, cYellow);
    B.door("hr_ct_door_e", -35.0f, -6.5f, false, 2.0f, 2.4f, cYellow);
    B.wallZ("hr_ct_baf", -8.6f, -4.4f, -37.4f, 2.6f, 0.25f, MAT_METAL, cSteel)->notes = "baffle behind the east doorway";
    B.wallX("hr_ct_baf2", -44.2f, -39.8f, -7.2f, 2.6f, 0.25f, MAT_METAL, cSteel)->notes = "baffle behind the north doorway";
    B.box("hr_ct_crate", -43.5f, -7.9f, 1.0f, 1.0f, 1.0f, MAT_WOOD, cPly)->notes = "waist-high crate in the court corner";
    B.box("hr_ct_bench", -43.3f, -2.4f, 0.8f, 2.4f, 0.9f, MAT_WOOD, cWoodD)->notes = "site bench against the west wall";
    // ---- rims
    B.wallZ("hr_par_w", -32.0f, -9.0f, -44.8f, RAIL, 0.4f, MAT_CONCRETE, cConc)->notes = "west rim parapet (low wall, 1.1 m)";
    B.wallX("hr_hoard", -44.4f, -9.6f, -29.4f, 2.6f, 0.3f, MAT_WOOD, cPly, { O{ -38.4f, -36.4f, 0, 2.3f }, O{ -24.4f, -22.4f, 0, 2.3f }, O{ -13.4f, -11.4f, 0, 2.3f } })
        ->notes = "hoarding between the roof lane and the edge ledge, 3 doorways";
    B.box("hr_ledge_pal", -31.0f, -30.0f, 1.4f, 0.9f, 0.9f, MAT_WOOD, cPly * 0.9f)->notes = "pallet on the ledge, vault-high, 1.3 m passage";
    B.box("hr_ledge_end", -10.3f, -30.8f, 2.2f, 2.4f, 2.4f, MAT_METAL, cSteel * 0.9f)->notes = "toolbox shed closing the ledge stub: no dead-end nook";
    B.box("hr_ledge_spool", -18.5f, -30.05f, 1.3f, 1.0f, 1.0f, MAT_WOOD, cWoodD)->notes = "cable spool on the ledge";
    // ---- north lane cover (every 8-12 m along x, staggered in z)
    B.box("hr_rebar1", -40.0f, -14.0f, 4.0f, 1.0f, 0.8f, MAT_METAL, cRust)->notes = "rebar bundle: waist-high, vaultable, NOT a climb to anywhere";
    B.box("hr_hvac1", -33.0f, -23.0f, 3.2f, 2.0f, 2.2f, MAT_METAL, cHvac)->notes = "HVAC unit, blocks eye-height lines";
    B.mk("hr_crate1", GC_COVER, GK_CRATE, V3(-34.5f, R, -14.0f), 12, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cPly);
    B.mk("hr_crate2", GC_COVER, GK_CRATE, V3(-33.1f, R, -14.4f), -8, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, cPly * 0.92f);
    B.box("hr_ply1", -36.5f, -19.5f, 0.3f, 3.0f, 2.2f, MAT_WOOD, cPly, GC_COVER)->notes = "stacked formwork plywood, eye-height blocker";
    B.box("hr_tank1", -39.5f, -25.0f, 2.2f, 2.2f, 2.6f, MAT_METAL, cSteel, GC_COVER)->notes = "water tank";
    B.mk("hr_sand1", GC_COVER, GK_SANDBAG_CLUSTER, V3(-28.5f, R, -26.5f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 0;
    // unfinished core shell (stair-less room, doors + windows), roofed
    B.shell("hr_core", -28.5f, -15.5f, -23.5f, -10.5f, 3.2f, 0.3f, cConcD,
            { O{ -27.7f, -25.9f, 0, 2.3f } }, { O{ -27.0f, -25.4f, 1.0f, 2.2f } }, { O{ -14.5f, -12.9f, 1.0f, 2.2f } }, { O{ -13.4f, -11.6f, 0, 2.3f } });
    B.slab("hr_core_roof", -26.0f, -13.0f, 5.5f, 5.5f, R + 3.4f, 0.2f, MAT_CONCRETE, cConcD * 0.9f)->notes = "core shell roof (not reachable)";
    B.door("hr_core_door_n", -26.8f, -15.5f, true, 1.8f, 2.3f, cYellow);
    B.door("hr_core_door_e", -23.5f, -12.5f, false, 1.8f, 2.3f, cYellow);
    B.window("hr_core_win_s", -26.2f, -10.5f, true, 1.6f, 1.0f, 1.2f, cGlass);
    B.window("hr_core_win_w", -28.5f, -13.7f, false, 1.6f, 1.0f, 1.2f, cGlass);
    B.box("hr_core_box", -25.0f, -14.2f, 1.6f, 0.9f, 1.0f, MAT_METAL, cRust)->notes = "inside the core: waist cover next to the north door";
    // shear wall with a window and a doorway
    B.wallZ("hr_shear", -27.0f, -18.0f, -20.5f, 3.2f, 0.4f, MAT_CONCRETE, cConc, { O{ -23.5f, -21.5f, 1.0f, 2.2f }, O{ -20.2f, -18.4f, 0, 2.3f } })
        ->notes = "unfinished concrete shear wall: window sill 1.0 + doorway";
    B.mk("hr_col1", GC_WALL, GK_BOX, V3(-17.0f, R, -14.5f), 0, V3(0.7f, 3.6f, 0.7f), MAT_CONCRETE, cConcD)->notes = "unfinished column with rebar stubs";
    B.mk("hr_col2", GC_WALL, GK_BOX, V3(-17.0f, R, -17.4f), 0, V3(0.7f, 3.6f, 0.7f), MAT_CONCRETE, cConcD);
    B.box("hr_chill", -23.4f, -7.5f, 2.8f, 1.2f, 2.4f, MAT_METAL, cHvac * 0.95f)->notes = "chiller unit: cuts the north-south line through the ledge doorway";
    B.mk("hr_jersey2", GC_COVER, GK_JERSEY, V3(-18.0f, R, -9.9f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("hr_barrel1", GC_PROP, GK_BARREL, V3(-18.0f, R, -27.2f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cOrange)->param = 1;
    B.mk("hr_barrel2", GC_PROP, GK_BARREL, V3(-17.2f, R, -27.7f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cRust)->param = 0;
    // ---- B stair house (north): walls + roof over the stair hole, open to the west
    B.wallX("hr_bh_s", -17.4f, -10.6f, -4.1f, 3.0f, 0.2f, MAT_CONCRETE, cConcD);
    B.wallX("hr_bh_n", -17.4f, -10.6f, -6.1f, 3.0f, 0.2f, MAT_CONCRETE, cConcD);
    B.wallZ("hr_bh_e", -6.0f, -4.2f, -10.6f, 3.0f, 0.2f, MAT_CONCRETE, cConcD);
    B.slab("hr_bh_roof", -13.95f, -5.1f, 6.9f, 2.4f, R + 3.1f, 0.3f, MAT_CONCRETE, cConcD * 0.9f)->notes = "stair house roof";
    // ---- bridge-head vestibule: tall partition at x=-14 (2 doorways) so no lane sees across the gap; blockers behind the doorways
    B.wallZ("hr_vest", -29.25f, -6.3f, -14.0f, 3.0f, 0.3f, MAT_CONCRETE, cConc, { O{ -27.0f, -25.0f, 0, 2.3f }, O{ -16.0f, -14.0f, 0, 2.3f } })
        ->notes = "bridge-head partition: doorways z -27..-25 and -16..-14; the north bridge mouth (z -23.8..-21.2) sits behind it";
    B.door("hr_vest_door1", -14.0f, -26.0f, false, 2.0f, 2.3f, cYellow);
    B.door("hr_vest_door2", -14.0f, -15.0f, false, 2.0f, 2.3f, cYellow);
    B.box("hr_vest_blk1", -11.6f, -26.0f, 1.2f, 3.0f, 2.4f, MAT_METAL, cHvac * 0.9f)->notes = "HVAC unit directly behind the doorway: no line through";
    B.box("hr_vest_blk2", -11.6f, -15.0f, 1.2f, 3.0f, 2.4f, MAT_WOOD, cPly)->notes = "formwork stack behind the second doorway";
    B.mk("hr_vest_pal", GC_COVER, GK_CRATE, V3(-11.2f, R, -19.0f), 25, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, cPly * 0.9f);
    // ---- street-level piers (visual structure, collide so nothing sees along the void): under the gap and beyond the rims
    B.mk("hr_pier_w", GC_PROP, GK_BOX, V3(-30.0f, 0.0f, -33.0f), 0, V3(1.6f, R - 0.5f, 1.2f), MAT_CONCRETE, cConcD)->notes = "street-level pier beyond the north rim (visual structure, cuts the void line)";
    // hall roof slabs (north half; the south half is the MIR_Z copy). Holes: stair A (centre) and stair B (this quarter)
    B.slab("hr_hr_p1", -23.5f, -3.45f, 13.0f, 5.1f, R, 0.5f, MAT_CONCRETE, cRoof)->notes = "hall roof, x -30..-17, z -6..-0.9";
    B.slab("hr_hr_p2", -13.88f, -2.55f, 6.24f, 3.3f, R, 0.5f, MAT_CONCRETE, cRoof)->notes = "hall roof beside stair B";
    B.slab("hr_hr_p3", -9.88f, -3.45f, 1.76f, 5.1f, R, 0.5f, MAT_CONCRETE, cRoof);
    B.mk("hr_stairs_b", GC_STAIRS, GK_STAIRS, V3(-10.76f, L, -5.1f), 180, V3(1.8f, R - L, 1.2f), MAT_CONCRETE, cConc)->notes = "stair B: 12 risers x 0.30, tread 0.42, landing 1.2 flush with the roof";
    // hall: columns, equipment
    B.wallZ("hr_hall_gw", -6.0f, -3.0f, -9.0f, R - 0.5f - L, 0.6f, MAT_CONCRETE, cConcD, { O{ -5.3f, -3.7f, 1.0f, 2.2f } }, L)->notes = "hall wall on the gap side with a window (sill 1.0), tunnel mouth stays open";
    B.box("hr_hall_col", -20.0f, -3.4f, 0.7f, 0.7f, R - 0.5f - L, MAT_CONCRETE, cConcD, GC_WALL, L)->notes = "hall column";
    B.box("hr_hall_crate", -26.0f, -4.0f, 1.2f, 1.2f, 1.2f, MAT_WOOD, cPly, GC_COVER, L);
    B.box("hr_hall_gen", -14.4f, -1.9f, 2.6f, 1.0f, 1.4f, MAT_METAL, cYellow * 0.85f, GC_COVER, L)->notes = "generator set in the hall";
    B.box("hr_hall_pallet", -24.0f, -1.9f, 1.4f, 1.2f, 0.7f, MAT_WOOD, cWoodD, GC_COVER, L);
    size_t q1 = V.size();
    mirrorRange(V, q0, q1, MIR_Z, "_z");

    // ======================================================================== west centre (z straddles 0)
    size_t c0 = V.size();
    B.slab("hr_mass_w", -37.5f, 0.0f, 15.0f, 12.0f, R, R, MAT_CONCRETE, cRoof)->notes = "mass between the court and the hall";
    B.slab("hr_hall_floor", -19.5f, 0.0f, 21.0f, 12.0f, L, L, MAT_CONCRETE, cConc * 0.9f)->notes = "service floor y 4.4";
    B.slab("hr_hr_p4", -16.25f, 0.0f, 14.5f, 1.8f, R, 0.5f, MAT_CONCRETE, cRoof)->notes = "hall roof, centre strip east of stair A";
    B.mk("hr_stairs_a", GC_STAIRS, GK_STAIRS, V3(-29.74f, L, 0.0f), 0, V3(1.8f, R - L, 1.2f), MAT_CONCRETE, cConc)->notes = "stair A (centre): 12 risers, landing flush with the roof at x -24.76..-23.5";
    // stair house A: walls on three sides + lookout roof at 3.4
    B.wallX("hr_ah_n", -30.4f, -23.1f, -1.4f, 3.2f, 0.2f, MAT_CONCRETE, cConcD);
    B.wallX("hr_ah_s", -30.4f, -23.1f, 1.4f, 3.2f, 0.2f, MAT_CONCRETE, cConcD);
    B.wallZ("hr_ah_w", -1.3f, 1.3f, -30.3f, 3.2f, 0.2f, MAT_CONCRETE, cConcD);
    B.slab("hr_ah_roof", -26.7f, 0.0f, 7.4f, 3.2f, R + 3.4f, 0.2f, MAT_CONCRETE, cConcD * 0.9f)->notes = "lookout roof y 11.4, reached by the ladder on the north wall";
    B.wallZ("hr_ah_pe", -1.6f, 1.6f, -23.3f, 1.9f, 0.2f, MAT_CONCRETE, cConc, { O{ -0.8f, 0.8f, 1.15f, 1.65f } }, R + 3.4f)
        ->notes = "east lookout panel with a narrow slit: the lookout cannot dominate the whole bridge";
    B.wallX("hr_ah_ps", -30.2f, -23.3f, 1.55f, 1.0f, 0.2f, MAT_CONCRETE, cConc, {}, R + 3.4f)->notes = "south parapet of the lookout";
    B.wallX("hr_ah_pn1", -30.2f, -27.8f, -1.55f, 1.0f, 0.2f, MAT_CONCRETE, cConc, {}, R + 3.4f);
    B.wallX("hr_ah_pn2", -26.2f, -23.3f, -1.55f, 1.0f, 0.2f, MAT_CONCRETE, cConc, {}, R + 3.4f)->notes = "north parapet, gap x -27.8..-26.2 = ladder exit";
    B.wallZ("hr_ah_pw", -1.6f, 1.6f, -30.3f, 1.0f, 0.2f, MAT_CONCRETE, cConc, {}, R + 3.4f);
    // centre lane cover
    B.box("hr_ply2", -19.5f, 2.6f, 0.3f, 3.2f, 2.4f, MAT_WOOD, cPly, GC_COVER)->notes = "plywood screen breaking the z=0 line";
    B.box("hr_ply3", -14.5f, -2.6f, 0.3f, 3.2f, 2.4f, MAT_WOOD, cPly * 0.95f, GC_COVER);
    B.mk("hr_crate3", GC_COVER, GK_CRATE, V3(-11.5f, R, 1.6f), 18, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, cPly);
    B.mk("hr_crate4", GC_COVER, GK_CRATE, V3(-21.8f, R, -2.0f), -12, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, cPly * 0.9f);
    B.box("hr_spool", -32.5f, 3.4f, 1.2f, 1.2f, 1.0f, MAT_WOOD, cWoodD)->notes = "cable spool by the court doorway";
    B.box("hr_hall_col3", -20.0f, 0.0f, 0.7f, 0.7f, R - 0.5f - L, MAT_CONCRETE, cConcD, GC_WALL, L);
    size_t c1 = V.size();

    // ---- west half = [q0, c1) (the NW quarter and its MIR_Z copy sit at q0..q1+(q1-q0)); rotate it 180 degrees to make the east mass
    size_t wEnd = V.size();
    mirrorRange(V, q0, wEnd, ROT180, "_r");
    (void)c0; (void)c1;

    // ======================================================================== centre: girder bridge, tunnel, north / south bridges
    B.slab("hr_gd_floor", 0.0f, 0.0f, 18.0f, 6.0f, L, 0.6f, MAT_CONCRETE, cGirder)->notes = "tunnel floor y 4.4";
    B.slab("hr_gd_deck", 0.0f, 0.0f, 18.0f, 6.0f, R, 0.5f, MAT_CONCRETE, cGirder * 1.05f)->notes = "centre bridge deck y 8.0, 6 m wide";
    for (int s = -1; s <= 1; s += 2) {
        std::string id = s < 0 ? "hr_gd_wn" : "hr_gd_ws";
        B.wallX(id, -9.0f, 9.0f, s * 2.7f, R - L - 0.5f, 0.6f, MAT_CONCRETE, cGirder, { O{ -5.0f, -3.4f, 1.0f, 2.2f }, O{ 3.4f, 5.0f, 1.0f, 2.2f } }, L)
            ->notes = "girder wall under the deck with 2 window openings (sill 1.0)";
    }
    B.wallZ("hr_gd_baf1", -2.4f, 0.4f, -4.5f, 2.6f, 0.3f, MAT_METAL, cSteel, {}, L)->notes = "tunnel baffle, passage on the south side";
    B.wallZ("hr_gd_baf2", -0.4f, 2.4f, 4.5f, 2.6f, 0.3f, MAT_METAL, cSteel, {}, L)->notes = "tunnel baffle, passage on the north side";
    B.box("hr_gd_crate", 0.0f, -1.7f, 1.0f, 1.0f, 1.0f, MAT_WOOD, cPly, GC_COVER, L)->notes = "tunnel crate: low cover in the middle";
    B.box("hr_dk_scr1", -3.0f, -1.25f, 0.25f, 3.5f, 2.4f, MAT_WOOD, cPly, GC_COVER, R)->notes = "deck screen, covers z -3..0.5";
    B.box("hr_dk_scr2", 3.0f, 1.25f, 0.25f, 3.5f, 2.4f, MAT_WOOD, cPly * 0.95f, GC_COVER, R)->notes = "deck screen, covers z -0.5..3: together they break every straight line across";
    B.box("hr_dk_box1", 0.0f, 2.1f, 1.2f, 0.8f, 0.9f, MAT_METAL, cRust, GC_COVER, R)->notes = "tool chest";
    // north bridge: steel beam walk
    B.slab("hr_nb_deck", 0.0f, -22.5f, 18.0f, 2.6f, R, 0.3f, MAT_METAL, cSteel * 0.9f)->notes = "north bridge: steel beam walk, 2.6 m";
    B.mk("hr_nb_j1", GC_COVER, GK_JERSEY, V3(-4.5f, R, -22.0f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    B.mk("hr_nb_j2", GC_COVER, GK_JERSEY, V3(4.5f, R, -23.0f), 90, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    // south bridge: plank bridge
    B.slab("hr_sb_deck", 0.0f, 22.5f, 18.0f, 3.4f, R, 0.3f, MAT_WOOD, cWoodD)->notes = "south bridge: plank bridge, 3.4 m";
    B.box("hr_sb_rebar", -4.0f, 23.2f, 3.0f, 1.0f, 0.8f, MAT_METAL, cRust, GC_COVER, R)->notes = "rebar bundle";
    B.box("hr_sb_pal", 4.0f, 21.8f, 1.6f, 1.2f, 0.8f, MAT_WOOD, cPly, GC_COVER, R)->notes = "pallet stack";
    for (float pz : { -33.0f, -22.5f, -13.0f, 13.0f, 22.5f, 33.0f }) B.mk("hr_pier_c" + std::to_string((int)pz), GC_PROP, GK_BOX, V3(0.0f, 0.0f, pz), 0, V3(1.4f, R - 0.5f, 1.4f), MAT_CONCRETE, cConcD);
    // volumes: kill (gap + beyond every rim) and domination
    auto vol = [&](const char* id, GeoKind k, float x0, float y0, float z0, float x1, float y1, float z1) {
        GeoItem* g = B.mk(id, GC_VOLUME, k, V3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, (z0 + z1) * 0.5f), 0, V3(x1 - x0, y1 - y0, z1 - z0), MAT_WHITE, V3(1, 0, 0));
        g->flags = 0;
        return g;
    };
    vol("hr_kill_gap_n", GK_VOL_KILL, -9.0f, -30.0f, -34.0f, 9.0f, R - 0.8f, -3.0f)->notes = "fall volume in the gap north of the girder";
    vol("hr_kill_gap_s", GK_VOL_KILL, -9.0f, -30.0f, 3.0f, 9.0f, R - 0.8f, 34.0f);
    vol("hr_kill_rim_n", GK_VOL_KILL, -47.0f, -30.0f, -34.0f, 47.0f, R - 0.8f, -32.15f)->notes = "beyond the north ledge rail";
    vol("hr_kill_rim_s", GK_VOL_KILL, -47.0f, -30.0f, 32.15f, 47.0f, R - 0.8f, 34.0f);
    vol("hr_kill_rim_w", GK_VOL_KILL, -47.0f, -30.0f, -34.0f, -45.15f, R - 0.8f, 34.0f);
    vol("hr_kill_rim_e", GK_VOL_KILL, 45.15f, -30.0f, -34.0f, 47.0f, R - 0.8f, 34.0f);
    vol("hr_dom_a", GK_VOL_DOM, -20.0f, R, -2.5f, -15.0f, R + 2.5f, 2.5f)->notes = "domination A";
    vol("hr_dom_b", GK_VOL_DOM, -2.5f, R, -2.5f, 2.5f, R + 2.5f, 2.5f)->notes = "domination B (centre bridge)";
    vol("hr_dom_c", GK_VOL_DOM, 15.0f, R, -2.5f, 20.0f, R + 2.5f, 2.5f)->notes = "domination C";
    // east differs from west only in cover: a pallet / tank swap with the same footprint (kept equal in cover value)
    for (auto& it : V) {
        if (it.id == "hr_hvac1_r") { it.color = cHvac * 0.85f; it.notes = "east: same HVAC footprint, painted differently"; }
        if (it.id == "hr_tank1_r") { it.dim = V3(2.6f, 2.6f, 1.9f); it.mat = MAT_WOOD; it.color = cPly * 0.9f; it.notes = "east: lumber stack instead of the water tank (same cover height 2.6 m)"; }
        if (it.id == "hr_ply1_r") { it.mat = MAT_METAL; it.color = cSteel * 0.9f; it.notes = "east: steel sheet screen instead of plywood"; }
    }
    return V;
}

// ============================================================================ build
void buildLevelHighrise(Game& g) {
    std::vector<GeoItem> V = highriseManifest();
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x41C5E9u;
    g.trav.clear();
    GeoBuildResult br = buildManifest(k, V);
    auto rail = [&](float ax, float az, float bx, float bz, V3 c = cOrange) { k.railing(V3(ax, R, az), V3(bx, R, bz), RAIL, c, true); };
    auto railX = [&](float x0, float x1, float z) { rail(x0, z, x1, z); };
    auto railZ = [&](float z0, float z1, float x) { rail(x, z0, x, z1); };

    // ---- guard rails: gap-facing roof edges (bridge mouths left open), ledge rails with one open section, centre-bridge sides, bridge sides
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        float ex = sx * 9.2f;
        float mouthA = sz < 0 ? 23.8f : 24.2f, mouthB = sz < 0 ? 21.2f : 20.8f;      // bridge mouth (north 2.6 m, south 3.4 m)
        railZ(sz * 32.0f, sz * mouthA, ex);          // ledge end .. bridge mouth
        railZ(sz * mouthB, sz * 6.0f, ex);           // bridge mouth .. hall corner
        // long rim rail along z = +-32 with an open 3 m section at x +-24.5..27.5 (fall volume below)
        railX(sx * 44.8f, sx * 27.5f, sz * 32.0f);
        railX(sx * 24.5f, sx * 9.4f, sz * 32.0f);
    }
    for (int s = -1; s <= 1; s += 2) {
        railX(-9.0f, 9.0f, s * 3.0f);                 // centre bridge
        railX(-9.0f, 9.0f, -22.5f + s * 1.3f);        // north bridge
        railX(-9.0f, 9.0f, 22.5f + s * 1.7f);         // south bridge
    }
    // ---- ladder (stair house A lookout): west on the north wall (climber at z < -1.5 faces +z), east (ROT180) on the south wall
    for (int sx = -1; sx <= 1; sx += 2) {
        float wz = sx < 0 ? -1.5f : 1.5f;
        V3 b(sx * 26.9f, R, wz);
        k.ladderVisual(b + V3(0, 0, sx < 0 ? -0.04f : 0.04f), 3.4f, sx < 0 ? 3 : 2);
        g.trav.addLadder(b, R + 3.4f, sx < 0 ? 2 : 3, 0.9f, 0.3f);
    }

    // ---- stair house A east house mirrored by the manifest; lamps in halls + tunnel, tunnel fluorescents
    for (int sx = -1; sx <= 1; sx += 2) {
        k.fluoStrip(V3(sx * 19.5f, R - 0.55f, -3.0f), 3.0f, true, L, true, true);
        k.fluoStrip(V3(sx * 19.5f, R - 0.55f, 3.0f), 3.0f, true, L, true, false);
        k.fluoStrip(V3(sx * 26.0f, R - 0.55f, 0.0f), 2.0f, true, L, true, false);
    }
    k.fluoStrip(V3(0, R - 0.9f, 0), 5.0f, true, L, true, true);
    k.fluoStrip(V3(-6.5f, R - 0.9f, 0), 2.5f, true, L, true, false);
    k.fluoStrip(V3(6.5f, R - 0.9f, 0), 2.5f, true, L, true, false);

    // ---- roof surface variation (visual only): membrane patches, dust, painted lines, hazard stripes, oil stains
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        for (int i = 0; i < 7; i++) {
            float x = sx * (11.0f + k.rr(0, 31.0f)), z = sz * (k.rr(1.5f, 28.5f));
            k.plane(MAT_ASPHALT, V3(x, 0, z), k.rr(2.0f, 5.5f), k.rr(1.6f, 4.5f), V3(0.19f, 0.20f, 0.22f) * k.rr(0.8f, 1.2f), 2.0f, R + 0.012f);   // roof membrane patch
        }
        for (int i = 0; i < 4; i++)
            k.plane(MAT_SAND, V3(sx * (12.0f + k.rr(0, 30.0f)), 0, sz * k.rr(2.0f, 28.0f)), k.rr(1.8f, 3.6f), k.rr(1.2f, 2.6f), V3(0.60f, 0.56f, 0.48f), 2.0f, R + 0.016f);   // concrete dust
        // ledge walkway: yellow edge line
        k.plane(MAT_WHITE, V3(sx * 27.0f, 0, sz * 31.55f), 34.0f, 0.12f, V3(1.15f, 0.95f, 0.30f), 1.0f, R + 0.02f);
        // hazard bars at the bridge mouths
        for (int i = 0; i < 6; i++) k.plane(MAT_WHITE, V3(sx * 8.4f, 0, sz * 22.5f - 1.2f + 0.5f * i), 0.5f, 0.25f, (i & 1) ? V3(0.12f, 0.12f, 0.12f) : V3(1.1f, 0.88f, 0.15f), 1.0f, R + 0.02f);
    }
    // domination marks (A, B, C) and centre line
    auto frame = [&](float cx, float cz, float r) {
        V3 c(1.1f, 0.92f, 0.28f);
        k.plane(MAT_WHITE, V3(cx, 0, cz - r), 2 * r, 0.14f, c, 1.0f, R + 0.025f); k.plane(MAT_WHITE, V3(cx, 0, cz + r), 2 * r, 0.14f, c, 1.0f, R + 0.025f);
        k.plane(MAT_WHITE, V3(cx - r, 0, cz), 0.14f, 2 * r, c, 1.0f, R + 0.025f); k.plane(MAT_WHITE, V3(cx + r, 0, cz), 0.14f, 2 * r, c, 1.0f, R + 0.025f);
    };
    frame(-17.5f, 0, 2.6f); frame(0, 0, 2.6f); frame(17.5f, 0, 2.6f);
    // spawn pads: team colours
    for (int sx = -1; sx <= 1; sx += 2) {
        V3 tc = sx < 0 ? V3(0.20f, 0.45f, 0.80f) : V3(0.92f, 0.46f, 0.12f);
        k.plane(MAT_WHITE, V3(sx * 41.0f, 0, 0), 5.0f, 14.0f, tc * 0.55f, 1.0f, R + 0.02f);
        k.poster(V3(sx * 34.78f, R + 2.7f, 0.0f), sx < 0 ? 0 : 1, 5.0f, 0.5f, tc, 1.0f);      // plate over the solid middle of the court wall (outside face)
        k.poster(V3(sx * 35.2f, R + 2.7f, 0.0f), sx < 0 ? 1 : 0, 5.0f, 0.5f, tc, 1.0f);      // inside face
    }
    // original signage: coloured plates + yard signs
    for (int s = -1; s <= 1; s += 2) {
        k.poster(V3(-22.4f, R + 2.2f, s * 9.0f), s < 0 ? 3 : 2, 2.2f, 0.4f, cYellow, 1.0f);
        k.poster(V3(22.4f, R + 2.2f, s * 9.0f), s < 0 ? 3 : 2, 2.2f, 0.4f, cYellow, 1.0f);
        k.poster(V3(-23.2f, R + 3.0f, s * 1.45f), s < 0 ? 3 : 2, 2.0f, 0.5f, cTarpB, 1.0f);      // stair house plates
        k.poster(V3(23.2f, R + 3.0f, s * 1.45f), s < 0 ? 3 : 2, 2.0f, 0.5f, cTarpO, 1.0f);
        k.sign(V3(-12.0f, R, s * 16.0f), 0, 2.2f, cYellow, V3(0.1f, 0.1f, 0.1f));
        k.sign(V3(12.0f, R, s * 16.0f), 1, 2.2f, cYellow, V3(0.1f, 0.1f, 0.1f));
        k.poster(V3(0, R + 0.9f, s * 3.04f), s < 0 ? 3 : 2, 5.0f, 0.3f, cOrange, 1.0f);           // centre bridge fascia
        k.poster(V3(-9.4f, R + 0.55f, -22.5f + s * 1.35f), s < 0 ? 3 : 2, 1.6f, 0.2f, V3(1.0f, 0.2f, 0.1f), 1.0f);
    }
    // warning lights on the bridge rails (emissive blocks)
    for (int i = -2; i <= 2; i++) for (int s = -1; s <= 1; s += 2) k.boxM(MAT_WHITE, Mat4::translation(V3(i * 3.6f, R + RAIL + 0.12f, s * 3.0f)), V3(0.12f, 0.12f, 0.12f), V3(2.4f, 0.5f, 0.15f), 1.0f);
    // visual: underside truss under the three bridges
    for (int b = 0; b < 3; b++) {
        float z = b == 0 ? -22.5f : b == 1 ? 22.5f : 0.0f;
        for (int i = -3; i <= 3; i++) k.tube(MAT_METAL, V3(i * 3.0f, R - 0.3f, z - 1.0f), V3(i * 3.0f + 1.5f, R - 1.6f, z), 0.05f, cGirder * 0.8f, false, 5);
    }
    // facades below the roof line: window bands on the outer faces (visual)
    for (int sx = -1; sx <= 1; sx += 2) for (int row = 0; row < 3; row++) {
        float y = 1.2f + row * 2.3f;
        k.poster(V3(sx * 45.04f, y, 0), sx < 0 ? 1 : 0, 60.0f, 1.0f, cGlass * 0.5f, 1.0f);
        k.poster(V3(sx * 9.04f, y, -24.0f), sx < 0 ? 0 : 1, 14.0f, 1.0f, cGlass * 0.5f, 1.0f);
    }
    // landmark: tower crane (visual only, far above the roofs) with a counter weight, and an unfinished lift core at the east
    {
        const V3 cc(0.88f, 0.70f, 0.14f);
        const float cx = -52.0f, cz = -18.0f, H = 44.0f;
        for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) k.tube(MAT_METAL, V3(cx + a * 1.1f, 0, cz + b * 1.1f), V3(cx + a * 1.1f, H, cz + b * 1.1f), 0.12f, cc, false, 6);
        for (int i = 1; i < 16; i++) { float y = i * H / 16.0f; k.tube(MAT_METAL, V3(cx - 1.1f, y, cz - 1.1f), V3(cx + 1.1f, y + 2.7f, cz + 1.1f), 0.04f, cc * 0.8f, false, 4); }
        k.tube(MAT_METAL, V3(cx - 12.0f, H, cz), V3(cx + 40.0f, H, cz), 0.2f, cc, false, 6);
        k.tube(MAT_METAL, V3(cx - 12.0f, H + 0.5f, cz), V3(cx + 40.0f, H + 0.5f, cz), 0.1f, cc * 0.9f, false, 5);
        k.boxM(MAT_METAL, Mat4::translation(V3(cx - 10.0f, H - 1.2f, cz)), V3(3.0f, 2.2f, 2.0f), V3(0.50f, 0.50f, 0.52f), 1.0f);
        k.boxM(MAT_METAL, Mat4::translation(V3(cx, H + 2.6f, cz)), V3(2.4f, 2.4f, 2.4f), cc * 0.9f, 1.0f);
        k.boxM(MAT_WHITE, Mat4::translation(V3(cx, H + 4.2f, cz)), V3(0.4f, 0.4f, 0.4f), V3(2.4f, 0.3f, 0.2f), 1.0f);   // red beacon
        k.tube(MAT_METAL, V3(cx + 26.0f, H, cz), V3(cx + 26.0f, H - 18.0f, cz), 0.03f, cDark, false, 4);
        k.boxM(MAT_METAL, Mat4::translation(V3(cx + 26.0f, H - 18.5f, cz)), V3(1.8f, 1.0f, 1.2f), V3(0.6f, 0.3f, 0.2f), 1.0f);
        // east: bare lift core shaft with floor slabs
        for (int i = 0; i < 5; i++) k.boxM(MAT_CONCRETE, Mat4::translation(V3(54.0f, 8.0f + i * 8.0f, 20.0f)), V3(7.0f, 0.4f, 7.0f), cConc, 2.0f);
        for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) k.boxM(MAT_CONCRETE, Mat4::translation(V3(54.0f + a * 3.3f, 22.0f, 20.0f + b * 3.3f)), V3(0.5f, 44.0f, 0.5f), cConcD, 2.0f);
    }

    // ---- stats for the frame-time proxy (before finish() drops the builders)
    g_hrStats = HighriseStats();
    g_hrStats.items = (int)V.size();
    for (int m = 0; m < MAT_COUNT; m++) { g_hrStats.verts += (int)k.mb[m].vertices.size(); g_hrStats.tris += (int)k.mb[m].indices.size() / 3; if (!k.mb[m].indices.empty()) g_hrStats.drawCalls++; }
    g_hrStats.stairFlights = br.stairs;
    k.finishGlow(g.glowMesh);
    k.finish(g.levelMeshes);
    for (const GeoVolume& gv : geoVolumes())
        if (gv.kind == GK_VOL_KILL) { g.trav.addKillVolume(AABB{ gv.mn, gv.mx }, 0.0f); g_hrStats.volumes++; }
    g.trav.addSafetyFloor(-48.0f, -35.0f, 48.0f, 35.0f, L - 0.6f);
    g_hrStats.volumes++;
    g_hrStats.ladders = (int)g.trav.ladders.size();
    g_hrStats.colliders = (int)g.colliders.size();
    g_hrStats.lamps = (int)g.lamps.size();
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    logLine("[level highrise] colliders=%d tris=%d verts=%d draw calls=%d lamps=%d ladders=%d volumes=%d stairs=%d", g_hrStats.colliders, g_hrStats.tris, g_hrStats.verts, g_hrStats.drawCalls, g_hrStats.lamps, g_hrStats.ladders, g_hrStats.volumes, g_hrStats.stairFlights);   // (LevelKit::validate assumes a ground-level +-37 m map)
    {   // optional headless self-test (level_highrise_test.cpp): MW4_HRTEST=1 with --maptest / --alltests
        static bool ran = false;
        if (!ran && getenv("MW4_HRTEST")) { ran = true; g.buildCollisionGrid(); g.buildNavGrid(); hrSelfTest(g); }
    }
}

// ============================================================================ MapDef entry + PvP rules (one-block registry entry in mapdef.cpp)
void highriseFillDef(MapDef& d) {
    d.key = "highrise"; d.name = "SKYLINE SPAN"; d.build = buildLevelHighrise;
    d.bounds = { -47.0f, -34.0f, 47.0f, 34.0f };
    // clear high-altitude daylight: strong sun for edge readability, a little distant haze only
    d.light = { Vec3(0.70f, 0.76f, 0.84f), 0.0034f, normalize(Vec3(-0.45f, 0.74f, 0.42f)), Vec3(1.50f, 1.36f, 1.14f), Vec3(0.30f, 0.33f, 0.38f), 0.0f, false, 6, 1.0f, 8.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    const Vec3 a[6] = { {-41.0f, R, -6.0f}, {-41.0f, R, -3.0f}, {-41.0f, R, 0.0f}, {-41.0f, R, 3.0f}, {-41.0f, R, 6.0f}, {-39.0f, R, 0.0f} };
    for (auto& p : a) { d.teamA.push_back(p); d.teamB.push_back(Vec3(-p.x, p.y, -p.z)); }
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
    d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // free-for-all / co-op candidates: lanes, ledges, halls, bridges (all on the roof or the service floor)
    d.ffaSpawns = { {-37.0f, R, -22.0f}, {37.0f, R, 22.0f}, {-37.0f, R, 22.0f}, {37.0f, R, -22.0f}, {-24.0f, R, -24.0f}, {24.0f, R, 24.0f},
                    {-24.0f, R, 24.0f}, {24.0f, R, -24.0f}, {-24.0f, L, -3.5f}, {24.0f, L, 3.5f}, {-11.5f, R, 8.0f}, {11.5f, R, -8.0f} };
    d.domPoints = { Vec3(-17.5f, R, 0.0f), Vec3(0.0f, R, 0.0f), Vec3(17.5f, R, 0.0f) };
    d.meta = { "amb_highrise_wind_height", "thumb_highrise", "Unfinished high-rise: two roof masses, three bridges, a service tunnel and a risky edge ledge.", "medium|vertical|day" };
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : d.teamA) r.team[0].push_back({ p, -1.5707963f });          // facing east (+x)
    for (auto& p : d.teamB) r.team[1].push_back({ p, 1.5707963f });           // facing west
    for (size_t i = 0; i < d.ffaSpawns.size(); i++) r.ffa.push_back({ d.ffaSpawns[i], d.ffaSpawns[i].x < 0 ? -1.5707963f : 1.5707963f });
    r.fallback = { { Vec3(-24.0f, R, -24.0f), -1.5707963f }, { Vec3(24.0f, R, 24.0f), 1.5707963f }, { Vec3(-24.0f, R, 24.0f), -1.5707963f }, { Vec3(24.0f, R, -24.0f), 1.5707963f } };
    const char nm[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = 4.0f; pt.name = nm[i]; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 50; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    r.dangerRadius = 11.0f;
    pvpRegisterRules(d.id, r);
}
