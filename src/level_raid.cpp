// SALTWIND VILLA (key "raid") - 92 x 70 m hillside mansion with a central pool courtyard, for TDM / FFA / Domination and co-op / zombie waves.
// Layout reference: BREACH_PvP_Maps.md Part I E4 "Raid - construction plan" + Part II COD Reference 4 "Raid" (structure only; original geometry,
// materials and names, nothing copied from any game). All dimensions are BREACH estimates in engine metres (player 1.8 m, riser 0.30 m).
//
// Plan (x east, z south, y up; playable x in [-46,46], z in [-35,35]; team ALPHA = south-west yard, BRAVO = north-east yard):
//   * pool courtyard   34 x 26 m deck around (0,0); 18 x 12 m wading pool (0.42 m deep, walkers slowed, visual water volume), pool island,
//                      privacy screens, planters, low walls with gaps
//   * west third       ALPHA yard (SW), 3-bay garage (12 x 14 m, 3 openings), serpentine drive with staggered walls and parked cars,
//                      cabana / pool house (two doors), north-west garden with garden shed and hedge rows
//   * south link       garage-to-courtyard passage (9 m wide, crates / planters / van), south lawn (fountain, gazebo, hedges) up to the foyer
//   * east third       mansion 22 x 37 m: two double-height entry halls (foyer south, gallery north) with a stair each (12 risers, landing),
//                      a two-storey middle block (lounge, kitchen, dining, library below; bedroom, guest room, master, study above),
//                      central corridor, doors between every room pair, courtyard-facing and rear-facing openings; rear garden strip
//   * north link       shore promenade + garden beds along the sea wall, divider walls with staggered passages
//   * BRAVO yard (NE)  walled service yard behind the mansion, two exits (west to the garden, south into the rear strip)
//   * domination       A west drive (-25, 5), B pool (0, 0), C north garden (5.5,-26.5)
// Everything is built from a GeoItem manifest (raidManifest); trees / signage / ground decals are added in buildLevelRaid.
#define private public     // the registry build function reaches Game internals (same trick as level_maptest.cpp)
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#undef private
#include <cmath>
#include <algorithm>

struct RaidStats { int items = 0, colliders = 0, verts = 0, indices = 0, drawCalls = 0, stairFlights = 0, volumes = 0, ladders = 0; };
RaidStats g_raidStats;
std::vector<GeoItem> raidManifest();     // exposed for the raid test

namespace {
typedef Vec3 V3;
const V3 cStuc(0.84f, 0.76f, 0.62f), cStucD(0.74f, 0.66f, 0.54f), cTrim(0.72f, 0.69f, 0.62f), cPlast(0.88f, 0.85f, 0.78f), cDeck(0.78f, 0.74f, 0.66f),
         cGrass(0.40f, 0.52f, 0.30f), cHedge(0.20f, 0.36f, 0.20f), cHedgeL(0.28f, 0.44f, 0.24f), cStone(0.62f, 0.58f, 0.52f), cStoneD(0.50f, 0.47f, 0.42f),
         cWood(0.58f, 0.42f, 0.28f), cWoodD(0.45f, 0.33f, 0.22f), cTile(0.20f, 0.56f, 0.64f), cWater(0.30f, 0.66f, 0.80f), cRoof(0.62f, 0.34f, 0.24f),
         cMetal(0.40f, 0.43f, 0.46f), cGarage(0.66f, 0.64f, 0.58f), cGlass(0.55f, 0.75f, 0.85f), cGravel(0.76f, 0.70f, 0.58f), cAsph(0.34f, 0.35f, 0.37f),
         cMarble(0.86f, 0.86f, 0.84f), cTeal(0.22f, 0.44f, 0.46f), cRed(0.62f, 0.22f, 0.18f), cYel(0.88f, 0.70f, 0.18f);

const float H1 = 3.1f;      // ground storey wall height (slab underside)
const float UF = 3.4f;      // upper floor top
const float TOP = 6.5f;     // top of the tall walls / upper storey walls
const float ROOF = 6.8f;    // roof top
const float WT = 0.30f;     // wall thickness
const float MX0 = 18.0f, MX1 = 40.0f, MZ0 = -24.4f, MZ1 = 16.8f;     // mansion footprint (outer wall centrelines)
const float BZ0 = -15.7f, BZ1 = 7.7f;                                  // middle block (two storeys) z range

struct Builder {
    std::vector<GeoItem> V;
    GeoItem* mk(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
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
    GeoItem* box(const std::string& id, float cx, float cz, float sx, float sz, float h, int mat, V3 col, GeoCat cat = GC_COVER, float y = 0) {
        return mk(id, cat, GK_BOX, V3(cx, y, cz), 0, V3(sx, h, sz), mat, col);
    }
    GeoItem* slab(const std::string& id, float cx, float cz, float sx, float sz, float topY, float th, int mat, V3 col) {
        return mk(id, GC_FLOOR, GK_SLAB, V3(cx, topY, cz), 0, V3(sx, th, sz), mat, col);
    }
    GeoItem* vis(const std::string& id, float cx, float cz, float sx, float sz, float topY, int mat, V3 col, const char* note = "") {   // visual-only floor decal
        GeoItem* g = slab(id, cx, cz, sx, sz, topY, 0.05f, mat, col); g->flags = GF_VISUAL_ONLY; g->notes = note; return g;
    }
    GeoItem* door(const std::string& id, float x, float z, bool alongX, float w, float h, V3 col, float y = 0) {
        GeoItem* g = mk(id, GC_DOOR, GK_DOOR, V3(x, y, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.3f), MAT_METAL, col);
        return g;
    }
    GeoItem* window(const std::string& id, float x, float z, bool alongX, float w, float sill, float h, float y = 0) {
        GeoItem* g = mk(id, GC_WINDOW, GK_WINDOW, V3(x, y + sill, z), alongX ? 0.0f : 90.0f, V3(w, h, 0.3f), MAT_WHITE, cGlass);
        g->flags = 0;
        return g;
    }
    GeoItem* crate(const std::string& id, float x, float z, float yaw, float s, V3 col = cWood) {
        return mk(id, GC_COVER, GK_CRATE, V3(x, 0, z), yaw, V3(s, s, s), MAT_WOOD, col);
    }
    GeoItem* car(const std::string& id, float x, float z, float yaw, int kind, V3 col) {
        GeoItem* g = mk(id, GC_COVER, GK_CAR, V3(x, 0, z), yaw, V3(4.6f, 1.6f, 1.9f), MAT_METAL, col); g->param = kind; return g;
    }
    GeoItem* barrel(const std::string& id, float x, float z, int variant) {
        GeoItem* g = mk(id, GC_PROP, GK_BARREL, V3(x, 0, z), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cMetal); g->param = variant; return g;
    }
    // windowed opening helper: sill 1.0 .. 2.3
    static GeoOpening win(float a, float b, float s = 1.0f, float t = 2.3f) { return GeoOpening{ a, b, s, t, 0 }; }
    static GeoOpening dor(float a, float b, float h = 2.3f) { return GeoOpening{ a, b, 0, h, 0 }; }
};
typedef GeoOpening O;
}

std::vector<GeoItem> raidManifest() {
    Builder B;
    auto& V = B.V;
    auto win = [](float a, float b, float s = 1.0f, float t = 2.3f) { return GeoOpening{ a, b, s, t, 0 }; };
    auto dor = [](float a, float b, float h = 2.3f) { return GeoOpening{ a, b, 0, h, 0 }; };
    int n = 0;
    auto nid = [&](const char* p) { return std::string(p) + std::to_string(++n); };

    // ======================================================================== ground, perimeter, shore
    { auto* g = B.slab("ra_ground", 0, 0, 130, 100, 0.0f, 0.2f, MAT_GROUND, cGrass); g->flags = GF_VISUAL_ONLY; g->notes = "lawn / hillside ground, no collider"; }
    B.wallZ("ra_per_w", -36.0f, 36.0f, -47.0f, 3.2f, 0.5f, MAT_CONCRETE, cStucD)->notes = "west estate wall";
    B.wallZ("ra_per_e", -36.0f, 36.0f, 47.0f, 3.2f, 0.5f, MAT_GROUND, cHedge)->notes = "east boundary hedge-wall";
    B.wallX("ra_per_s", -47.0f, 47.0f, 36.0f, 4.0f, 0.6f, MAT_CONCRETE, cStone)->notes = "south hillside retaining wall";
    B.wallX("ra_per_n", -47.0f, 47.0f, -36.0f, 1.4f, 0.6f, MAT_CONCRETE, cTrim)->notes = "north sea wall, 1.4 m";
    { auto* g = B.box("ra_hill1", 0, 40.5f, 120, 8.0f, 6.0f, MAT_GROUND, cGrass * 0.9f, GC_WALL); g->flags = GF_VISUAL_ONLY; g->notes = "terraced hillside behind the south wall"; }
    { auto* g = B.box("ra_hill2", 0, 50.0f, 120, 10.0f, 11.0f, MAT_GROUND, cGrass * 0.8f, GC_WALL); g->flags = GF_VISUAL_ONLY; }
    { auto* g = B.slab("ra_sea", 0, -52.0f, 140, 30.0f, -0.9f, 0.1f, MAT_WHITE, V3(0.18f, 0.42f, 0.58f)); g->flags = GF_VISUAL_ONLY; g->notes = "sea beyond the north wall"; }

    // ======================================================================== courtyard + pool
    B.vis("ra_deck", 0.5f, 0, 34.5f, 26.0f, 0.012f, MAT_CONCRETE, cDeck, "courtyard deck");
    B.vis("ra_pool_floor", 0, 0, 18.0f, 12.0f, 0.03f, MAT_CONCRETE, cTile, "pool tile floor, wading depth");
    B.vis("ra_pool_water", 0, 0, 18.0f, 12.0f, 0.42f, MAT_WHITE, cWater, "visual water surface, water volume slows walkers (0.42 m deep)");
    { auto* g = B.box("ra_curb_n", 0, -6.1f, 18.6f, 0.3f, 0.5f, MAT_CONCRETE, cTrim, GC_PROP); g->flags = GF_VISUAL_ONLY; g->notes = "pool coping, visual"; }
    { auto* g = B.box("ra_curb_s", 0, 6.1f, 18.6f, 0.3f, 0.5f, MAT_CONCRETE, cTrim, GC_PROP); g->flags = GF_VISUAL_ONLY; }
    { auto* g = B.box("ra_curb_w", -9.1f, 0, 0.3f, 12.0f, 0.5f, MAT_CONCRETE, cTrim, GC_PROP); g->flags = GF_VISUAL_ONLY; }
    { auto* g = B.box("ra_curb_e", 9.1f, 0, 0.3f, 12.0f, 0.5f, MAT_CONCRETE, cTrim, GC_PROP); g->flags = GF_VISUAL_ONLY; }
    B.box("ra_island", -2.6f, 2.4f, 2.6f, 1.8f, 1.05f, MAT_CONCRETE, cStone)->notes = "pool island / sun deck, waist-high hard cover in the water";
    B.box("ra_island_pl", 3.8f, -2.6f, 1.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD)->notes = "pool planter block";
    // offset hard cover: privacy screens 2.0 m
    B.wallZ("ra_scr_w", -5.5f, -2.5f, -12.5f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "privacy screen west";
    B.wallZ("ra_scr_e", 2.5f, 5.5f, 13.0f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "privacy screen east";
    B.wallX("ra_scr_n", -5.0f, -1.5f, -9.6f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "privacy screen north";
    B.wallX("ra_scr_s", 2.0f, 5.5f, 9.6f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "privacy screen south";
    // planters (waist high)
    B.box("ra_pl_n1", -7.5f, -8.2f, 3.0f, 0.9f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_pl_n2", 8.0f, -8.4f, 3.0f, 0.9f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_pl_s1", -8.0f, 8.4f, 3.0f, 0.9f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_pl_s2", 9.0f, 8.0f, 0.9f, 3.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_pl_w", -14.5f, 4.5f, 0.9f, 2.4f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_pl_e", 15.0f, -4.0f, 0.9f, 2.4f, 1.0f, MAT_CONCRETE, cStoneD);
    for (int i = 0; i < 6; i++) { auto* g = B.box(nid("ra_pl_g"), 0, 0, 0.7f, 0.7f, 0.5f, MAT_GROUND, cHedgeL, GC_PROP, 1.0f); const float px[6] = { -7.5f, 8.0f, -8.0f, 9.0f, -14.5f, 15.0f }, pz[6] = { -8.2f, -8.4f, 8.4f, 8.0f, 4.5f, -4.0f }; g->pos.x = px[i]; g->pos.z = pz[i]; g->flags = GF_VISUAL_ONLY; g->notes = "planter greenery, visual"; }
    // low courtyard walls (0.9 m) with gaps
    B.wallX("ra_lw_n1", -16.5f, -9.5f, -12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.wallX("ra_lw_n2", -4.0f, 3.0f, -12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.wallX("ra_lw_n3", 8.5f, 14.5f, -12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.wallX("ra_lw_s1", -16.5f, -10.0f, 12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.wallX("ra_lw_s2", -3.0f, 4.0f, 12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.wallX("ra_lw_s3", 9.5f, 15.5f, 12.6f, 0.9f, 0.35f, MAT_CONCRETE, cTrim);
    B.mk("ra_pool_umb", GC_PROP, GK_AWNING, V3(14.2f, 0, 1.0f), 180, V3(3.0f, 2.6f, 3.0f), MAT_METAL, V3(0.88f, 0.84f, 0.70f))->flags = 0;
    for (int i = 0; i < 3; i++) { auto* g = B.box(nid("ra_lounger"), -11.5f, -2.0f + i * 2.0f, 0.7f, 1.9f, 0.4f, MAT_WHITE, V3(0.92f, 0.90f, 0.84f), GC_PROP); g->flags = GF_VISUAL_ONLY; g->notes = "low lounger, visual (never blocks)"; }

    // ======================================================================== MANSION shell
    // ---- exterior walls (tall in the entry halls, ground + upper in the middle block)
    // west wall x=18
    B.wallZ("ra_mw_g", MZ0, BZ0, MX0, TOP, WT, MAT_CONCRETE, cStuc, { dor(-22.6f, -20.8f), O{ -18.5f, -17.0f, 4.2f, 5.6f, 0 } })->notes = "gallery west wall: door to the terrace, clerestory";
    B.wallZ("ra_mw_l", BZ0, BZ1, MX0, H1, WT, MAT_CONCRETE, cStuc, { dor(-11.0f, -8.6f, 2.4f), win(-14.2f, -12.6f), win(-6.8f, -5.4f), win(-2.8f, -0.8f, 1.1f), win(2.2f, 4.2f, 1.1f) })->notes = "lower west wall: french door (lounge), windows sill 1.0-1.1";
    B.wallZ("ra_mw_u", BZ0, BZ1, MX0, 3.1f, WT, MAT_CONCRETE, cStuc, { dor(-11.0f, -8.6f, 2.4f), win(-14.2f, -12.8f, 0.9f), win(1.0f, 2.6f, 1.3f, 2.3f) }, UF)->notes = "upper west wall: balcony door (bedroom), one window each";
    B.wallZ("ra_mw_f", BZ1, MZ1, MX0, TOP, WT, MAT_CONCRETE, cStuc, { dor(10.6f, 12.4f), O{ 8.9f, 10.0f, 4.4f, 5.8f, 0 } })->notes = "foyer west wall: door to the terrace";
    // east wall x=40
    B.wallZ("ra_me_g", MZ0, BZ0, MX1, TOP, WT, MAT_CONCRETE, cStuc, { dor(-19.2f, -17.6f) })->notes = "gallery rear door to the east strip";
    B.wallZ("ra_me_l", BZ0, BZ1, MX1, H1, WT, MAT_CONCRETE, cStuc, { win(-13.6f, -11.6f), win(-9.0f, -7.0f), dor(-1.2f, 0.6f), win(3.4f, 5.4f) })->notes = "lower east wall: library rear door, dining/library windows";
    B.wallZ("ra_me_u", BZ0, BZ1, MX1, 3.1f, WT, MAT_CONCRETE, cStuc, { win(-13.0f, -10.5f, 0.9f), win(-8.0f, -6.0f, 0.9f), win(-1.0f, 1.0f, 0.9f), win(3.0f, 5.0f, 0.9f) }, UF)->notes = "upper east wall: master / study windows over the rear strip";
    B.wallZ("ra_me_f", BZ1, MZ1, MX1, TOP, WT, MAT_CONCRETE, cStuc, { O{ 9.5f, 10.7f, 4.4f, 5.8f, 0 } });
    // north wall z=-22.5 (no windows: nothing looks into the BRAVO yard)
    B.wallX("ra_mn", MX0, MX1, MZ0, TOP, WT, MAT_CONCRETE, cStuc, { dor(28.0f, 29.8f) })->notes = "gallery north door to the garden";
    // south wall z=14.8
    B.wallX("ra_ms", MX0, MX1, MZ1, TOP, WT, MAT_CONCRETE, cStuc, { O{ 28.0f, 30.6f, 0, 2.5f, 0 }, win(32.5f, 34.5f), win(36.0f, 38.0f), O{ 19.0f, 21.0f, 4.4f, 5.8f, 0 }, O{ 25.0f, 27.0f, 4.4f, 5.8f, 0 } })->notes = "foyer front doors, sidelights";
    // middle block north / south walls (lower + upper)
    B.wallX("ra_mc0_l", MX0, MX1, BZ0, H1, WT, MAT_CONCRETE, cPlast, { dor(26.8f, 28.7f), dor(37.6f, 39.2f) })->notes = "lower cross wall gallery | block";
    B.wallX("ra_mc0_u", MX0, MX1, BZ0, 3.1f, WT, MAT_CONCRETE, cPlast, { dor(33.9f, 36.1f, 2.4f) }, UF)->notes = "upper wall, stair 2 doorway";
    B.wallX("ra_mc1_l", MX0, MX1, BZ1, H1, WT, MAT_CONCRETE, cPlast, { dor(26.8f, 28.7f), dor(19.2f, 20.8f), dor(36.4f, 38.0f) })->notes = "lower cross wall block | foyer";
    B.wallX("ra_mc1_u", MX0, MX1, BZ1, 3.1f, WT, MAT_CONCRETE, cPlast, { dor(21.4f, 23.6f, 2.4f), win(33.0f, 35.0f, 1.0f, 2.3f) }, UF)->notes = "upper wall, stair 1 doorway";
    // ---- floors / roof
    B.slab("ra_floor_up", (MX0 + MX1) * 0.5f, (-16.0f + 8.3f) * 0.5f, MX1 - MX0 + 0.4f, 8.3f + 16.0f, UF, 0.3f, MAT_WOOD, cWood)->notes = "upper floor, top 3.4, edges flush with the entry-hall stair landings";
    B.slab("ra_roof", (MX0 + MX1) * 0.5f, (MZ0 + MZ1) * 0.5f, MX1 - MX0 + 0.8f, MZ1 - MZ0 + 0.8f, ROOF, 0.3f, MAT_CONCRETE, cRoof)->notes = "flat roof with eaves (not reachable)";
    B.vis("ra_fl_foyer", 29.0f, 12.25f, 21.8f, 8.8f, 0.02f, MAT_CONCRETE, cMarble, "marble foyer floor");
    B.vis("ra_fl_gallery", 29.0f, -20.05f, 21.8f, 8.3f, 0.02f, MAT_WOOD, cWood * 1.05f, "gallery wood floor");
    B.vis("ra_fl_lower", 29.0f, -4.0f, 21.8f, 22.8f, 0.02f, MAT_WOOD, cWood, "lower rooms wood floor");
    B.vis("ra_fl_kitchen", 22.0f, 1.6f, 7.6f, 11.2f, 0.03f, MAT_CONCRETE, cMarble * 0.92f, "kitchen tile");
    // ---- lower partitions
    B.wallZ("ra_pw_l1", BZ0, BZ1, 26.0f, H1, 0.2f, MAT_CONCRETE, cPlast, { dor(-11.5f, -9.9f), dor(1.0f, 2.6f) })->notes = "west rooms | corridor: lounge door, kitchen door";
    B.wallZ("ra_pw_l2", BZ0, BZ1, 29.5f, H1, 0.2f, MAT_CONCRETE, cPlast, { dor(-9.4f, -7.8f), dor(-1.0f, 0.6f) })->notes = "corridor | east rooms: dining door, library door (offset from the west doors)";
    B.wallX("ra_pw_l3", MX0, 26.0f, -4.5f, H1, 0.2f, MAT_CONCRETE, cPlast, { dor(21.0f, 22.6f) })->notes = "lounge | kitchen";
    B.wallX("ra_pw_l4", 29.5f, MX1, -4.5f, H1, 0.2f, MAT_CONCRETE, cPlast, { dor(36.5f, 38.1f) })->notes = "dining | library";
    B.wallX("ra_pw_l5", 26.0f, 29.5f, -4.5f, H1, 0.2f, MAT_CONCRETE, cPlast, { dor(28.0f, 29.3f) })->notes = "corridor cross wall (breaks the 23 m corridor sightline)";
    // ---- upper partitions
    B.wallZ("ra_pw_u1", BZ0, BZ1, 26.0f, 3.1f, 0.2f, MAT_CONCRETE, cPlast, { dor(-8.3f, -6.7f), dor(1.5f, 3.1f) }, UF)->notes = "upper west rooms | corridor";
    B.wallZ("ra_pw_u2", BZ0, BZ1, 29.5f, 3.1f, 0.2f, MAT_CONCRETE, cPlast, { dor(-11.5f, -9.9f), dor(3.5f, 5.1f) }, UF)->notes = "upper corridor | master / study";
    B.wallX("ra_pw_u3", MX0, 26.0f, -4.5f, 3.1f, 0.2f, MAT_CONCRETE, cPlast, { dor(20.0f, 21.6f) }, UF)->notes = "bedroom | guest room";
    B.wallX("ra_pw_u4", 29.5f, MX1, -4.5f, 3.1f, 0.2f, MAT_CONCRETE, cPlast, { dor(37.0f, 38.6f) }, UF)->notes = "master | study";
    B.wallX("ra_pw_u5", 26.0f, 29.5f, -4.5f, 3.1f, 0.2f, MAT_CONCRETE, cPlast, { dor(26.2f, 27.6f) }, UF)->notes = "corridor cross wall, door on the opposite side to the lower one";
    // ---- stairs (12 risers x 0.2833, tread 0.42, 1.2 m landing flush with the upper floor)
    B.mk("ra_stair1", GC_STAIRS, GK_STAIRS, V3(22.5f, 0, 14.4f), 270, V3(1.8f, UF, 1.2f), MAT_CONCRETE, cTrim)->notes = "foyer stair, ascends north into the guest room";
    B.mk("ra_stair2", GC_STAIRS, GK_STAIRS, V3(35.0f, 0, -22.0f), 90, V3(1.8f, UF, 1.2f), MAT_CONCRETE, cTrim)->notes = "gallery stair, ascends south into the master bedroom";
    // ---- balcony (west, over the courtyard terrace) + terrace
    B.slab("ra_balcony", 16.4f, -9.8f, 3.2f, 6.0f, UF, 0.3f, MAT_CONCRETE, cTrim)->notes = "bedroom balcony, 3.2 x 6.0 m, solid parapet 1.1 m (one-way view into the courtyard)";
    B.wallZ("ra_balc_w", -12.8f, -6.8f, 14.8f, 1.1f, 0.2f, MAT_CONCRETE, cStuc, {}, UF);
    B.wallX("ra_balc_n", 14.8f, 18.0f, -12.8f, 1.1f, 0.2f, MAT_CONCRETE, cStuc, {}, UF);
    B.wallX("ra_balc_s", 14.8f, 18.0f, -6.8f, 1.1f, 0.2f, MAT_CONCRETE, cStuc, {}, UF);
    B.box("ra_balc_col1", 15.0f, -12.6f, 0.4f, 0.4f, UF - 0.3f, MAT_CONCRETE, cTrim, GC_WALL)->notes = "balcony column";
    B.box("ra_balc_col2", 15.0f, -7.0f, 0.4f, 0.4f, UF - 0.3f, MAT_CONCRETE, cTrim, GC_WALL);
    // front porch awning + rear awning
    B.mk("ra_awn_front", GC_PROP, GK_AWNING, V3(29.3f, 0, 16.95f), 90, V3(4.0f, 2.8f, 1.6f), MAT_METAL, cRoof * 0.9f)->flags = 0;
    B.mk("ra_awn_lib", GC_PROP, GK_AWNING, V3(40.2f, 0, -0.3f), 0, V3(2.6f, 2.7f, 1.4f), MAT_METAL, cRoof * 0.9f)->flags = 0;
    // doors (frames) on the openings
    B.door("ra_d_gw", MX0, -21.7f, false, 1.8f, 2.3f, cTrim); B.door("ra_d_gn", 28.9f, MZ0, true, 1.8f, 2.3f, cTrim); B.door("ra_d_ge", MX1, -18.4f, false, 1.6f, 2.3f, cTrim);
    B.door("ra_d_fw", MX0, 11.5f, false, 1.8f, 2.3f, cTrim); B.door("ra_d_ff", 29.3f, MZ1, true, 2.6f, 2.5f, cTrim); B.door("ra_d_lw", MX0, -9.8f, false, 2.4f, 2.4f, cTrim);
    B.door("ra_d_le", MX1, -0.3f, false, 1.8f, 2.3f, cTrim);
    B.door("ra_d_h1", 26.0f, -10.7f, false, 1.6f, 2.3f, cWoodD); B.door("ra_d_h2", 26.0f, 1.8f, false, 1.6f, 2.3f, cWoodD);
    B.door("ra_d_h3", 29.5f, -8.6f, false, 1.6f, 2.3f, cWoodD); B.door("ra_d_h4", 29.5f, -0.2f, false, 1.6f, 2.3f, cWoodD);
    B.door("ra_d_c1", 21.8f, -4.5f, true, 1.6f, 2.3f, cWoodD); B.door("ra_d_c2", 37.3f, -4.5f, true, 1.6f, 2.3f, cWoodD);
    B.door("ra_d_x0", 27.75f, BZ0, true, 1.9f, 2.3f, cWoodD); B.door("ra_d_x1", 38.4f, BZ0, true, 1.6f, 2.3f, cWoodD);
    B.door("ra_d_y0", 27.75f, BZ1, true, 1.9f, 2.3f, cWoodD); B.door("ra_d_y1", 20.0f, BZ1, true, 1.6f, 2.3f, cWoodD); B.door("ra_d_y2", 37.2f, BZ1, true, 1.6f, 2.3f, cWoodD);
    B.door("ra_d_x2", 28.65f, -4.5f, true, 1.3f, 2.3f, cWoodD);
    // windows (frames)
    B.window("ra_w1", MX0, -13.4f, false, 1.6f, 1.0f, 1.3); B.window("ra_w2", MX0, -6.1f, false, 1.4f, 1.0f, 1.3); B.window("ra_w3", MX0, -1.8f, false, 2.0f, 1.1f, 1.2);
    B.window("ra_w4", MX0, 3.2f, false, 2.0f, 1.1f, 1.2); B.window("ra_w5", MX0, -13.5f, false, 1.4f, 0.9f, 1.4f, UF); B.window("ra_w6", MX0, 1.8f, false, 1.6f, 1.3f, 1.0f, UF);
    B.window("ra_w7", MX1, -12.6f, false, 2.0f, 1.0f, 1.3); B.window("ra_w8", MX1, -8.0f, false, 2.0f, 1.0f, 1.3); B.window("ra_w9", MX1, 4.4f, false, 2.0f, 1.0f, 1.3);
    B.window("ra_w10", MX1, -11.75f, false, 2.5f, 0.9f, 1.4f, UF); B.window("ra_w11", MX1, -7.0f, false, 2.0f, 0.9f, 1.4f, UF);
    B.window("ra_w12", MX1, 0.0f, false, 2.0f, 0.9f, 1.4f, UF); B.window("ra_w13", MX1, 4.0f, false, 2.0f, 0.9f, 1.4f, UF);
    B.window("ra_w14", 33.5f, MZ1, true, 2.0f, 1.0f, 1.3); B.window("ra_w15", 37.0f, MZ1, true, 2.0f, 1.0f, 1.3); B.window("ra_w16", 34.0f, BZ1, true, 2.0f, 1.0f, 1.3f, UF);
    // ---- interior furnishing (cover rhythm inside the rooms)
    B.box("ra_in_sofa", 21.0f, -13.0f, 3.0f, 1.0f, 0.9f, MAT_WOOD, cTeal)->notes = "lounge sofa";
    B.box("ra_in_table", 23.0f, -8.0f, 1.4f, 1.4f, 0.8f, MAT_WOOD, cWoodD);
    B.box("ra_in_shelf", 18.8f, -5.6f, 0.5f, 2.2f, 1.9f, MAT_WOOD, cWoodD)->notes = "bookshelf (lounge)";
    B.box("ra_in_island", 22.0f, 1.5f, 3.2f, 1.2f, 1.0f, MAT_CONCRETE, cMarble)->notes = "kitchen island";
    B.box("ra_in_cabinet", 19.0f, -1.8f, 0.8f, 2.0f, 2.0f, MAT_WOOD, cWoodD)->notes = "kitchen tall cabinets under the window";
    B.box("ra_in_fridge", 18.9f, 6.2f, 0.8f, 1.2f, 1.9f, MAT_METAL, cMetal);
    B.box("ra_in_dtable", 34.0f, -10.0f, 4.0f, 1.4f, 0.8f, MAT_WOOD, cWoodD)->notes = "dining table";
    B.box("ra_in_sideboard", 39.0f, -14.8f, 2.0f, 0.8f, 1.1f, MAT_WOOD, cWood);
    B.box("ra_in_lib1", 35.0f, 6.9f, 5.0f, 0.5f, 2.0f, MAT_WOOD, cWoodD)->notes = "library shelving";
    B.box("ra_in_desk", 33.0f, 1.8f, 2.0f, 0.9f, 0.9f, MAT_WOOD, cWood);
    B.box("ra_in_chair", 38.5f, 2.5f, 1.6f, 1.6f, 0.9f, MAT_WOOD, cTeal);
    B.box("ra_foy_bench", 33.0f, 11.8f, 3.0f, 0.8f, 0.9f, MAT_WOOD, cWood)->notes = "foyer bench";
    B.box("ra_foy_plant", 38.5f, 9.0f, 1.0f, 1.0f, 1.1f, MAT_CONCRETE, cStoneD);
    B.wallZ("ra_foy_scr", 9.4f, 13.6f, 26.5f, 2.6f, 0.3f, MAT_CONCRETE, cMarble)->notes = "foyer display wall: breaks the line from the west door through the room";
    B.box("ra_foy_console", 26.5f, 15.9f, 2.2f, 0.7f, 1.0f, MAT_WOOD, cWoodD);
    B.box("ra_gal_statue", 26.0f, -19.0f, 1.0f, 1.0f, 1.3f, MAT_CONCRETE, cMarble)->notes = "gallery plinth";
    B.wallZ("ra_gal_scr", -23.8f, -20.2f, 31.5f, 2.6f, 0.3f, MAT_CONCRETE, cMarble)->notes = "gallery display panel: breaks the east-west line through the two gallery doors";
    B.box("ra_gal_bench", 38.0f, -23.4f, 2.0f, 0.8f, 0.9f, MAT_WOOD, cWood);
    B.box("ra_gal_plant", 19.2f, -23.4f, 1.0f, 1.0f, 1.1f, MAT_CONCRETE, cStoneD);
    // upper rooms
    B.box("ra_up_bed1", 22.0f, -13.2f, 2.2f, 2.4f, 0.7f, MAT_WOOD, cTeal, GC_COVER, UF)->notes = "bedroom bed";
    B.box("ra_up_wardrobe", 18.9f, -6.0f, 0.8f, 2.0f, 1.9f, MAT_WOOD, cWoodD, GC_COVER, UF);
    B.box("ra_up_bed2", 22.0f, 5.0f, 2.0f, 2.2f, 0.7f, MAT_WOOD, cRed * 0.9f, GC_COVER, UF)->notes = "guest bed";
    B.box("ra_up_dresser", 24.8f, 0.0f, 0.8f, 1.8f, 1.0f, MAT_WOOD, cWoodD, GC_COVER, UF);
    B.box("ra_up_mbed", 36.0f, -12.5f, 2.6f, 2.6f, 0.7f, MAT_WOOD, cTeal, GC_COVER, UF)->notes = "master bed";
    B.box("ra_up_mwardrobe", 33.0f, -5.4f, 3.0f, 0.7f, 1.9f, MAT_WOOD, cWoodD, GC_COVER, UF);
    B.box("ra_up_desk", 37.5f, 5.0f, 2.0f, 1.0f, 0.9f, MAT_WOOD, cWood, GC_COVER, UF)->notes = "study desk";
    B.box("ra_up_shelf", 31.5f, 1.8f, 0.5f, 2.6f, 1.9f, MAT_WOOD, cWoodD, GC_COVER, UF);
    B.box("ra_up_cor", 27.8f, -9.0f, 1.0f, 1.0f, 1.1f, MAT_CONCRETE, cStoneD, GC_COVER, UF)->notes = "corridor plinth";

    // ======================================================================== courtyard terrace east of the water + north/south terraces
    B.box("ra_tr_pl1", 15.5f, -11.0f, 1.0f, 2.6f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_tr_pl2", 15.4f, 8.5f, 1.0f, 3.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.mk("ra_tr_crate", GC_COVER, GK_CRATE, V3(11.5f, 0, -9.8f), 18, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, cWood);

    // ======================================================================== WEST: drive, garage, cabana, yard A
    // ---- ALPHA yard (SW): walls with two exits + outside baffles
    B.wallX("ra_ya_n1", -46.0f, -43.5f, 19.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD);
    B.wallX("ra_ya_n2", -40.5f, -34.5f, 19.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD)->notes = "north exit gap x -43.5..-40.5";
    B.wallZ("ra_ya_e1", 19.5f, 27.5f, -34.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD);
    B.wallZ("ra_ya_e2", 30.5f, 35.0f, -34.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD)->notes = "east exit gap z 27.5..30.5";
    B.wallX("ra_ya_baf_n", -46.0f, -39.0f, 16.4f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "baffle outside the north exit: no straight line out";
    B.wallZ("ra_ya_baf_e", 26.0f, 32.2f, -32.3f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "baffle outside the east exit";
    B.box("ra_ya_crate1", -45.1f, 20.9f, 1.2f, 1.2f, 1.2f, MAT_WOOD, cWood)->notes = "yard cover";
    B.mk("ra_ya_jersey", GC_COVER, GK_JERSEY, V3(-38.5f, 0, 25.5f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cStone);
    B.barrel("ra_ya_barrel", -35.5f, 22.0f, 0);
    B.crate("ra_ya_crate2", -44.7f, 34.1f, 10, 1.2); B.crate("ra_ya_crate3", -36.5f, 33.8f, -10, 1.1);
    B.vis("ra_ya_floor", -40.3f, 27.2f, 11.4f, 15.4f, 0.013f, MAT_ASPHALT, cAsph, "yard asphalt");
    // ---- garage (3 bays): x -30..-18, z 13..27
    const float GX0 = -30.0f, GX1 = -18.0f, GZ0 = 13.0f, GZ1 = 27.0f;
    B.wallX("ra_g_n", GX0 - 0.15f, GX1 + 0.15f, GZ0, 3.2f, 0.3f, MAT_CONCRETE, cGarage, { dor(-28.0f, -24.0f, 2.7f), win(-21.5f, -19.5f, 1.2f, 2.4f) })->notes = "north wall: wide bay opening 4 m, small window";
    B.wallX("ra_g_s", GX0 - 0.15f, GX1 + 0.15f, GZ1, 3.2f, 0.3f, MAT_CONCRETE, cGarage, { win(-27.0f, -25.0f, 1.2f, 2.4f), dor(-21.4f, -19.8f) })->notes = "south wall: man door, window";
    B.wallZ("ra_g_w", GZ0 + 0.15f, GZ1 - 0.15f, GX0, 3.2f, 0.3f, MAT_CONCRETE, cGarage, { dor(17.5f, 19.1f) })->notes = "west wall: man door from the alley";
    B.wallZ("ra_g_e", GZ0 + 0.15f, GZ1 - 0.15f, GX1, 3.2f, 0.3f, MAT_CONCRETE, cGarage, { dor(16.0f, 20.0f, 2.7f), win(22.5f, 24.0f, 1.2f, 2.4f) })->notes = "east wall: wide bay opening onto the south link";
    B.slab("ra_g_roof", (GX0 + GX1) * 0.5f, (GZ0 + GZ1) * 0.5f, 12.8f, 14.8f, 3.5f, 0.3f, MAT_CONCRETE, cRoof * 0.85f)->notes = "garage roof (not reachable)";
    B.wallX("ra_g_part", GX0 + 0.15f, -26.0f, 18.5f, 2.6f, 0.2f, MAT_CONCRETE, cGarage)->notes = "interior partition stub";
    B.wallZ("ra_g_part2", 21.0f, GZ1 - 0.15f, -22.5f, 2.6f, 0.2f, MAT_CONCRETE, cGarage)->notes = "second stub (offset bays)";
    B.car("ra_g_car", -24.5f, 21.0f, 0, 0, V3(0.35f, 0.38f, 0.5f))->notes = "parked sedan in the middle bay";
    B.box("ra_g_bench", -28.8f, 15.5f, 0.9f, 3.0f, 1.0f, MAT_WOOD, cWoodD)->notes = "garage workbench";
    B.box("ra_g_shelf", -19.0f, 25.8f, 2.4f, 0.6f, 1.9f, MAT_METAL, cMetal);
    B.mk("ra_g_drum", GC_PROP, GK_BARREL, V3(-28.8f, 0, 25.8f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cYel)->param = 0;
    B.door("ra_g_dw", GX0, 18.3f, false, 1.6f, 2.2f, cMetal); B.door("ra_g_ds", -20.6f, GZ1, true, 1.6f, 2.2f, cMetal);
    B.vis("ra_g_floor", -24.0f, 20.0f, 11.6f, 13.6f, 0.014f, MAT_CONCRETE, cGarage * 0.8f, "garage floor");
    // ---- drive: staggered walls and cover (spacing ~9-11 m)
    B.wallZ("ra_dr_w1", 3.0f, 11.5f, -37.5f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "drive wall 1";
    B.wallZ("ra_dr_w2", -9.0f, -1.0f, -30.0f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "drive wall 2";
    B.wallX("ra_dr_w3", -46.0f, -40.0f, -2.0f, 1.0f, 0.4f, MAT_CONCRETE, cStone)->notes = "low wall";
    B.wallX("ra_dr_w4", -28.0f, -22.0f, 9.0f, 1.0f, 0.4f, MAT_CONCRETE, cStone)->notes = "low wall by the garage bay";
    B.car("ra_dr_pick", -42.5f, 9.0f, 0, 1, V3(0.5f, 0.22f, 0.18f));
    B.car("ra_dr_sedan", -33.0f, 6.5f, 90, 0, V3(0.30f, 0.34f, 0.40f));
    B.car("ra_dr_jeep", -34.5f, -6.5f, 0, 3, V3(0.28f, 0.38f, 0.30f));
    B.mk("ra_dr_jersey1", GC_COVER, GK_JERSEY, V3(-24.0f, 0, 3.5f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cStone);
    B.crate("ra_dr_crate1", -39.0f, -6.5f, 20, 1.2); B.crate("ra_dr_crate2", -35.2f, 15.0f, -12, 1.1);
    B.barrel("ra_dr_barrel", -31.5f, 3.0f, 1);
    B.box("ra_dr_planter", -44.0f, 4.0f, 2.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.vis("ra_drive", -34.0f, 3.0f, 24.0f, 28.0f, 0.013f, MAT_ASPHALT, cAsph, "drive asphalt");
    // ---- cabana / pool house x -27..-19, z -13..-4
    const float CX0 = -27.0f, CX1 = -19.0f, CZ0 = -13.0f, CZ1 = -4.0f;
    B.wallX("ra_cb_n", CX0 - 0.15f, CX1 + 0.15f, CZ0, 3.0f, 0.3f, MAT_CONCRETE, cStuc, { win(-26.4f, -25.0f) });
    B.wallX("ra_cb_s", CX0 - 0.15f, CX1 + 0.15f, CZ1, 3.0f, 0.3f, MAT_CONCRETE, cStuc, { dor(-24.4f, -22.6f) })->notes = "south door";
    B.wallZ("ra_cb_w", CZ0 + 0.15f, CZ1 - 0.15f, CX0, 3.0f, 0.3f, MAT_CONCRETE, cStuc, { win(-12.4f, -11.2f) });
    B.wallZ("ra_cb_e", CZ0 + 0.15f, CZ1 - 0.15f, CX1, 3.0f, 0.3f, MAT_CONCRETE, cStuc, { dor(-9.4f, -7.6f), win(-6.8f, -5.4f) })->notes = "east door to the pool deck";
    B.slab("ra_cb_roof", (CX0 + CX1) * 0.5f, (CZ0 + CZ1) * 0.5f, 8.8f, 9.8f, 3.3f, 0.3f, MAT_CONCRETE, cRoof * 0.9f)->notes = "cabana roof (not reachable)";
    B.door("ra_cb_ds", -23.5f, CZ1, true, 1.8f, 2.3f, cWoodD); B.door("ra_cb_de", CX1, -8.5f, false, 1.8f, 2.3f, cWoodD);
    B.window("ra_cb_w1", -25.7f, CZ0, true, 2.0f, 1.0f, 1.3f); B.window("ra_cb_w2", CX0, -11.8f, false, 1.2f, 1.0f, 1.3f); B.window("ra_cb_w3", CX1, -6.1f, false, 1.4f, 1.0f, 1.3f);
    B.box("ra_cb_bar", -24.0f, -11.6f, 3.4f, 0.8f, 1.1f, MAT_CONCRETE, cMarble)->notes = "cabana bar";
    B.box("ra_cb_fridge", -25.8f, -5.2f, 1.0f, 0.9f, 1.9f, MAT_METAL, cMetal);
    B.box("ra_cb_bench", -20.0f, -11.4f, 0.8f, 2.0f, 0.5f, MAT_WOOD, cWood);
    B.vis("ra_cb_floor", -23.0f, -8.5f, 7.6f, 8.6f, 0.02f, MAT_WOOD, cWood, "cabana floor");
    B.mk("ra_cb_awn", GC_PROP, GK_AWNING, V3(-18.7f, 0, -8.5f), 0, V3(3.4f, 2.6f, 1.6f), MAT_METAL, V3(0.30f, 0.50f, 0.52f))->flags = 0;
    // ---- NW garden: garden shed + hedges + beds
    {
        auto* g = B.mk("ra_gh", GC_WALL, GK_HOUSE, V3(-37.0f, 0, -27.0f), 0, V3(8.0f, 2.8f, 6.0f), MAT_WHITE, V3(0.62f, 0.78f, 0.80f));
        g->param = 1; g->ops = { { 2.0f, 3.6f, 0, 2.2f, 1 }, { 4.4f, 6.0f, 0, 2.2f, 0 }, { 1.0f, 3.0f, 0.9f, 2.4f, 0 }, { 3.0f, 5.0f, 0.9f, 2.4f, 1 }, { 1.4f, 3.0f, 0.9f, 2.4f, 2 }, { 1.0f, 2.6f, 0.9f, 2.4f, 3 } };
        g->notes = "garden shed footprint x -41..-33, z -30..-24, two doors, opposite windows";
    }
    B.box("ra_gh_bench", -37.0f, -28.0f, 3.2f, 0.8f, 0.9f, MAT_WOOD, cWood)->notes = "garden shed potting bench";
    B.box("ra_nw_h1", -43.0f, -16.5f, 6.0f, 1.0f, 2.0f, MAT_GROUND, cHedge)->notes = "hedge row";
    B.box("ra_nw_h2", -30.0f, -19.5f, 1.0f, 6.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_nw_h3", -40.5f, -33.5f, 5.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_nw_h4", -24.0f, -29.0f, 5.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_nw_pl", -20.0f, -20.0f, 2.4f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.wallZ("ra_nw_w1", -35.0f, -27.0f, -14.5f, 2.4f, 0.4f, MAT_CONCRETE, cStucD)->notes = "garden divider, 2.4 m";
    B.mk("ra_nw_crate", GC_COVER, GK_CRATE, V3(-31.0f, 0, -14.5f), 25, V3(1.1f, 1.1f, 1.1f), MAT_WOOD, cWood);
    B.mk("ra_nw_fence", GC_COVER, GK_FENCE, V3(-42.0f, 0, -9.2f), 0, V3(8.0f, 1.5f, 0.1f), MAT_METAL, cMetal)->ops = { O{ 3.2f, 4.8f, 0, 1.5f, 0 } };

    // ======================================================================== NORTH link: shore promenade + garden
    B.wallZ("ra_no_d1", -35.0f, -27.0f, -12.0f, 2.4f, 0.4f, MAT_CONCRETE, cStucD)->notes = "north divider 1 (leaves z -27..-25 open on the south side)";
    B.wallZ("ra_no_d2", -35.0f, -28.5f, 6.0f, 2.4f, 0.4f, MAT_CONCRETE, cStucD)->notes = "north divider 2";
    B.wallZ("ra_no_d3", -35.0f, -28.0f, 21.0f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "north divider 3 (between the garden and the BRAVO yard)";
    B.box("ra_no_h1", -17.5f, -31.5f, 4.0f, 1.0f, 2.0f, MAT_GROUND, cHedge)->notes = "shore hedge";
    B.box("ra_no_h2", -4.0f, -32.0f, 5.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_no_h3", 12.0f, -31.0f, 5.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_no_h4", 2.0f, -22.0f, 9.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_no_h5", -20.0f, -15.5f, 1.0f, 3.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_no_h6", 13.0f, -20.0f, 4.0f, 1.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_no_pl1", -7.0f, -26.0f, 3.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_no_pl2", 9.5f, -25.5f, 3.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_no_pl3", 25.0f, -30.0f, 3.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_no_statue", -1.5f, -28.0f, 1.2f, 1.2f, 2.0f, MAT_CONCRETE, cMarble)->notes = "garden statue plinth, 2.0 m";
    B.mk("ra_no_pergola", GC_PROP, GK_AWNING, V3(14.0f, 0, -29.0f), 270, V3(5.0f, 2.8f, 3.0f), MAT_WOOD, cWood)->flags = 0;
    B.mk("ra_no_bench", GC_COVER, GK_BOX, V3(-14.0f, 0, -33.4f), 0, V3(2.0f, 0.6f, 0.7f), MAT_WOOD, cWood);
    B.crate("ra_no_crate1", 3.0f, -17.0f, 15, 1.1); B.crate("ra_no_crate2", 17.5f, -26.5f, -8, 1.2);
    B.vis("ra_no_path", 0.0f, -30.0f, 60.0f, 3.0f, 0.013f, MAT_SAND, cGravel, "promenade gravel");
    B.vis("ra_no_path2", -30.0f, -20.0f, 3.0f, 14.0f, 0.013f, MAT_SAND, cGravel, "garden path");

    // ======================================================================== BRAVO yard (NE) + east strip
    B.wallX("ra_yb_s1", 33.5f, 40.5f, -26.6f, 2.6f, 0.4f, MAT_CONCRETE, cStucD)->notes = "BRAVO yard south wall";
    B.wallX("ra_yb_s2", 43.5f, 46.0f, -26.6f, 2.6f, 0.4f, MAT_CONCRETE, cStucD)->notes = "south exit gap x 40.5..43.5";
    B.wallZ("ra_yb_w1", -35.0f, -31.5f, 33.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD);
    B.wallZ("ra_yb_w2", -28.5f, -24.4f, 33.5f, 2.6f, 0.4f, MAT_CONCRETE, cStucD)->notes = "west exit gap z -31.5..-28.5; also closes the alley behind the mansion";
    B.wallZ("ra_yb_baf_w", -33.0f, -27.0f, 31.2f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "baffle outside the west exit";
    B.wallX("ra_yb_baf_s", 40.2f, 44.0f, -24.4f, 2.2f, 0.4f, MAT_CONCRETE, cStucD)->notes = "baffle outside the south exit (passage 40.0 side: 0.3 m, east 2.0 m)";
    B.box("ra_yb_crate1", 44.6f, -32.8f, 1.2f, 1.2f, 1.2f, MAT_WOOD, cWood);
    B.mk("ra_yb_jersey", GC_COVER, GK_JERSEY, V3(38.5f, 0, -28.2f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cStone);
    B.barrel("ra_yb_barrel", 36.0f, -33.0f, 2);
    B.crate("ra_yb_crate2", 44.8f, -28.2f, 15, 1.1);
    B.vis("ra_yb_floor", 39.8f, -30.8f, 12.4f, 8.4f, 0.013f, MAT_ASPHALT, cAsph, "yard asphalt");
    // east strip cover (staggered, ~9 m)
    B.wallX("ra_es_h1", 43.0f, 46.0f, -13.0f, 1.8f, 0.8f, MAT_GROUND, cHedge)->notes = "east strip hedge (leaves 3 m on the west side)";
    B.wallX("ra_es_h2", 40.3f, 43.3f, -4.0f, 1.8f, 0.8f, MAT_GROUND, cHedge);
    B.wallX("ra_es_h3", 43.2f, 46.0f, 7.0f, 1.8f, 0.8f, MAT_GROUND, cHedge);
    B.wallX("ra_es_h4", 40.3f, 43.3f, 17.0f, 1.8f, 0.8f, MAT_GROUND, cHedge);
    B.box("ra_es_pl1", 44.2f, -18.5f, 1.2f, 1.2f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_es_pl2", 41.2f, 2.0f, 1.2f, 1.2f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_es_pl3", 44.5f, 12.0f, 1.2f, 1.2f, 1.0f, MAT_CONCRETE, cStoneD);
    B.mk("ra_es_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(44.0f, 0, -8.5f), 90, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f))->param = 0;
    B.crate("ra_es_crate", 41.5f, 11.0f, 30, 1.0);

    // ======================================================================== SOUTH link (garage -> courtyard) and south lawn
    B.wallZ("ra_sl_w", 16.0f, 21.0f, -9.0f, 2.4f, 0.5f, MAT_CONCRETE, cStone)->notes = "south link east wall, 2 openings";
    B.wallZ("ra_sl_w2", 24.5f, 35.0f, -9.0f, 2.4f, 0.5f, MAT_CONCRETE, cStone)->notes = "gap z 21..24.5 to the lawn";
    B.car("ra_sl_van", -14.0f, 19.5f, 90, 2, V3(0.78f, 0.74f, 0.60f));
    B.box("ra_sl_pl", -11.5f, 26.0f, 2.4f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.crate("ra_sl_c1", -16.2f, 29.5f, 18, 1.2); B.crate("ra_sl_c2", -15.0f, 30.8f, -5, 1.0);
    B.wallX("ra_sl_low", -15.0f, -11.5f, 33.0f, 1.0f, 0.4f, MAT_CONCRETE, cStone);
    B.mk("ra_sl_jersey", GC_COVER, GK_JERSEY, V3(-12.5f, 0, 14.5f), 0, V3(2.4f, 1.0f, 0.6f), MAT_CONCRETE, cStone);
    B.wallX("ra_sl_pergola", -17.0f, -10.0f, 23.5f, 0.3f, 0.3f, MAT_WOOD, cWood, {}, 2.3f)->flags = GF_VISUAL_ONLY;
    // south lawn
    B.box("ra_lw_h1", -3.0f, 22.0f, 10.0f, 0.9f, 2.0f, MAT_GROUND, cHedge)->notes = "lawn hedge";
    B.box("ra_lw_h2", 12.0f, 28.5f, 8.0f, 0.9f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_lw_h3", 20.5f, 20.5f, 0.9f, 6.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_lw_h4", 34.0f, 25.0f, 8.0f, 0.9f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_lw_h5", 6.0f, 17.5f, 0.9f, 4.0f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_lw_h6", 42.5f, 31.0f, 5.0f, 0.9f, 2.0f, MAT_GROUND, cHedge);
    B.box("ra_lw_fountain", 12.0f, 21.0f, 3.2f, 3.2f, 0.9f, MAT_CONCRETE, cStone)->notes = "fountain basin (square), hard waist-high cover";
    B.box("ra_lw_fountain_w", 12.0f, 21.0f, 2.6f, 2.6f, 0.82f, MAT_WHITE, cWater, GC_PROP, 0.0f)->flags = GF_VISUAL_ONLY;
    B.box("ra_lw_pl1", 27.0f, 31.0f, 3.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_lw_pl2", 32.5f, 18.0f, 1.0f, 3.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_lw_pl3", -3.0f, 31.0f, 3.0f, 1.0f, 1.0f, MAT_CONCRETE, cStoneD);
    B.box("ra_lw_pl4", 23.5f, 26.0f, 1.0f, 3.0f, 1.0f, MAT_CONCRETE, cStoneD);
    // gazebo (4 posts + visual roof)
    for (int i = 0; i < 4; i++) { const float gx = 3.0f + (i & 1) * 4.0f, gz = 27.0f + (i >> 1) * 4.0f; B.box(nid("ra_gaz"), gx, gz, 0.35f, 0.35f, 2.6f, MAT_WOOD, cWood, GC_WALL); }
    B.slab("ra_gaz_roof", 5.0f, 29.0f, 5.0f, 5.0f, 3.0f, 0.2f, MAT_WOOD, cRoof)->flags = GF_VISUAL_ONLY;
    B.box("ra_gaz_bench", 5.0f, 28.6f, 2.0f, 0.7f, 0.5f, MAT_WOOD, cWood, GC_PROP)->flags = GF_VISUAL_ONLY;
    B.vis("ra_lw_path", 29.3f, 25.0f, 3.6f, 20.4f, 0.013f, MAT_SAND, cGravel, "gravel path to the front door");
    B.vis("ra_lw_path2", 12.0f, 17.0f, 36.0f, 2.0f, 0.013f, MAT_SAND, cGravel, "cross path");
    B.vis("ra_sl_floor", -13.0f, 24.0f, 9.0f, 22.0f, 0.013f, MAT_CONCRETE, cGarage, "south link paving");
    // tennis-court-style retaining ledge: waist-high ledge steps along the south wall (visual terrace)
    B.wallX("ra_lw_ledge", 14.0f, 25.0f, 34.5f, 1.2f, 0.8f, MAT_CONCRETE, cStone)->notes = "retaining ledge, mantle-height cover";

    // ======================================================================== sightline breakers (tall hedge screens / estate walls, offset so every lane keeps a way round)
    B.wallZ("ra_sb_cw", 4.5f, 11.5f, -15.5f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "south-west court privacy screen";
    B.wallX("ra_sb_sl", -12.5f, -9.4f, 21.0f, 2.2f, 0.4f, MAT_CONCRETE, cStone)->notes = "garage forecourt wall piece";
    B.wallX("ra_sb_n4", 14.5f, 17.7f, 3.5f, 2.3f, 0.5f, MAT_GROUND, cHedge);
    B.wallZ("ra_sb_nw1", -26.5f, -12.0f, -8.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "north garden hedge screen";
    B.wallX("ra_sb_nt", -17.0f, -6.0f, -18.5f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "north terrace hedge";
    B.wallZ("ra_sb_ne", -27.0f, -23.0f, 14.0f, 2.3f, 0.5f, MAT_GROUND, cHedge);
    B.wallZ("ra_sb_ne2", -14.0f, -5.0f, 7.0f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "courtyard north-east privacy screen";
    B.wallX("ra_sb_nt2", 8.5f, 17.0f, -17.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "terrace hedge beside the mansion";
    B.wallX("ra_sb_cn", -1.5f, 2.0f, -9.6f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "joins the north privacy screen";
    B.wallX("ra_sb_cs", 7.5f, 11.0f, 9.6f, 2.0f, 0.3f, MAT_CONCRETE, cStuc)->notes = "south privacy screen 2";
    B.wallZ("ra_sb_pier", -2.0f, 3.5f, -19.5f, 2.4f, 0.5f, MAT_CONCRETE, cStucD)->notes = "gate pier wall at the west mouth of the courtyard";
    B.wallX("ra_sb_gw", -36.0f, -26.0f, -20.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "west garden hedge wall";
    B.wallX("ra_sb_dw", -38.0f, -29.0f, 8.0f, 2.4f, 0.4f, MAT_CONCRETE, cStucD)->notes = "drive wall (carport side)";
    B.wallZ("ra_sb_l1", 24.0f, 34.5f, 24.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "lawn hedge screen";
    B.wallZ("ra_sb_l2", 18.0f, 28.0f, 36.0f - 0.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "lawn hedge screen east";
    B.wallZ("ra_sb_l3", 22.0f, 34.0f, -2.0f, 2.3f, 0.5f, MAT_GROUND, cHedge)->notes = "lawn hedge screen west";
    B.wallX("ra_sb_n3", 14.5f, 17.7f, -18.0f, 2.3f, 0.5f, MAT_GROUND, cHedge);

    // ======================================================================== volumes
    { auto* v = B.mk("ra_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-25.0f, 1.0f, 5.0f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination A, west drive junction"; }
    { auto* v = B.mk("ra_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0.0f, 1.0f, 0.0f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination B, pool"; }
    { auto* v = B.mk("ra_dom_c", GC_VOLUME, GK_VOL_DOM, V3(5.5f, 1.0f, -26.5f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; v->notes = "domination C, north-east garden"; }
    { auto* v = B.mk("ra_water", GC_VOLUME, GK_VOL_WATER, V3(0.0f, 0.2f, 0.0f), 0, V3(18, 0.42f, 12), MAT_WHITE, V3(0.2f, 0.5f, 0.8f)); v->flags = 0; v->notes = "pool: 0.42 m wading depth, speed x0.7"; }
    { auto* v = B.mk("ra_safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-40.3f, 1.6f, 27.2f), 0, V3(11.4f, 3.2f, 15.4f), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    { auto* v = B.mk("ra_safe_b", GC_VOLUME, GK_VOL_SAFE, V3(39.8f, 1.6f, -30.8f), 0, V3(12.4f, 3.2f, 8.4f), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    { auto* v = B.mk("ra_kill_n", GC_VOLUME, GK_VOL_KILL, V3(0, 0, -43.0f), 0, V3(130, 100, 14), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; v->notes = "cliff / sea beyond the north sea wall"; }
    { auto* v = B.mk("ra_kill_w", GC_VOLUME, GK_VOL_KILL, V3(-56.0f, 0, 0), 0, V3(16, 100, 100), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = B.mk("ra_kill_e", GC_VOLUME, GK_VOL_KILL, V3(56.0f, 0, 0), 0, V3(16, 100, 100), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    { auto* v = B.mk("ra_kill_s", GC_VOLUME, GK_VOL_KILL, V3(0, 0, 44.0f), 0, V3(130, 100, 14), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }
    return V;
}

void buildLevelRaid(Game& g) {
    std::vector<GeoItem> V = raidManifest();
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x4A1D5u;
    g.trav.clear();
    GeoBuildResult br = buildManifest(k, V);
    typedef Vec3 V3;
    // ---- rails: stair openings are guarded by the kit's stair rails; the balcony has solid parapet walls. Entry-hall upper edge: no open edge (walls).
    // ---- trees (trunk collider + raised canopy that never blocks eye-height sight)
    auto tree = [&](float x, float z, float h, float rad) {
        k.cyl(MAT_WOOD, V3(x, 0, z), 0.26f, h, V3(0.38f, 0.28f, 0.20f), true, 10);
        k.ellipsoid(MAT_GROUND, matTY(V3(x, h + rad * 0.55f, z), 0.0f), V3(rad, rad * 0.8f, rad), V3(0.24f, 0.42f, 0.22f), 10, 6, 0.3f, (unsigned)(x * 31 + z * 17 + 7));
    };
    const float tr[][3] = { {-44, -22, 5}, {-26, -17, 5.5f}, {-22, 8, 5}, {-8, -16, 5.5f}, {0, 16.5f, 5}, {-6, 33, 6}, {24, 32, 5.5f}, {44.5f, 24, 6}, {-45, -28, 6}, {16, 24, 5}, {36, 31.5f, 5}, {-39, 33, 6} };
    for (auto& t : tr) tree(t[0], t[1], 2.8f, t[2] * 0.5f);
    // ---- original signage: block-colour plates
    k.poster(V3(28.0f, 3.6f, 16.97f), 2, 3.0f, 0.5f, V3(0.9f, 0.72f, 0.2f), 1.0f);            // foyer plate
    k.poster(V3(-24.0f, 3.0f, 12.84f), 3, 3.6f, 0.4f, V3(0.2f, 0.45f, 0.75f), 1.0f);          // garage plate ALPHA blue (faces the drive, north wall)
    k.poster(V3(29.0f, 2.55f, -24.24f), 2, 2.6f, 0.4f, V3(0.9f, 0.45f, 0.12f), 1.0f);         // north door plate BRAVO orange (faces into the gallery)
    k.poster(V3(-23.0f, 2.5f, -13.16f), 3, 2.0f, 0.4f, V3(0.2f, 0.60f, 0.62f), 1.0f);
    k.poster(V3(0.0f, 0.46f, -6.2f), 3, 6.0f, 0.18f, V3(0.9f, 0.9f, 0.8f), 1.0f);             // pool lane marking
    k.poster(V3(0.0f, 0.46f, 6.2f), 2, 6.0f, 0.18f, V3(0.9f, 0.9f, 0.8f), 1.0f);
    k.sign(V3(-43.0f, 0, 17.6f), 3, 2.2f, V3(0.2f, 0.45f, 0.75f), V3(0.1f, 0.1f, 0.1f));      // ALPHA yard sign
    k.sign(V3(42.0f, 0, -26.2f), 2, 2.2f, V3(0.9f, 0.45f, 0.12f), V3(0.1f, 0.1f, 0.1f));      // BRAVO yard sign
    k.sign(V3(29.3f, 0, 20.0f), 3, 1.8f, V3(0.9f, 0.72f, 0.2f), V3(0.2f, 0.2f, 0.2f));        // villa gate sign
    k.sign(V3(-17.0f, 0, 14.0f), 3, 2.0f, V3(0.75f, 0.2f, 0.18f), V3(0.1f, 0.1f, 0.1f));      // garage lane warning
    // ---- ground decals: tyre marks, welcome mat, drain
    auto line = [&](float x, float z, float sx, float sz, V3 c) { k.plane(MAT_WHITE, V3(x, 0, z), sx, sz, c, 1.0f, 0.032f); };
    line(-38.0f, 14.0f, 6.0f, 0.15f, V3(1.0f, 0.9f, 0.4f)); line(-26.5f, 6.0f, 0.15f, 8.0f, V3(1.0f, 0.9f, 0.4f));
    line(29.3f, 13.4f, 3.0f, 1.2f, V3(0.45f, 0.18f, 0.14f));
    line(-33.0f, 0.0f, 2.8f, 1.8f, V3(0.12f, 0.12f, 0.13f)); line(5.5f, -26.5f, 7.0f, 0.15f, V3(0.9f, 0.9f, 0.7f)); line(5.5f, -26.5f, 0.15f, 7.0f, V3(0.9f, 0.9f, 0.7f));
    line(-25.0f, 5.0f, 7.0f, 0.15f, V3(0.9f, 0.9f, 0.7f)); line(-25.0f, 5.0f, 0.15f, 7.0f, V3(0.9f, 0.9f, 0.7f));
    // ---- lamps: courtyard + garden + yards (registered lights only if the preset allows points)
    const float lp[][2] = { {-16, -12}, {16, 12}, {-16, 12}, {-24, 4}, {24, -26}, {0, -33}, {-40, 22}, {40, -28}, {10, 30} };
    for (auto& l : lp) k.lampPost(V3(l[0], 0, l[1]), 3.4f, V3(1.4f, 1.2f, 0.8f), false);
    // ---- pool wading volume and hazards
    for (const GeoVolume& gv : geoVolumes()) {
        if (gv.kind == GK_VOL_KILL) g.trav.addKillVolume(AABB{ gv.mn, gv.mx }, 0.0f);
        if (gv.kind == GK_VOL_WATER) g.trav.addWater(gv.mn.x, gv.mn.z, gv.mx.x, gv.mx.z, 0.42f, 0.0f, 0.7f, -1);
    }
    // ---- roof access: ladder on the east strip face of the villa up to the flat roof (blank wall section between the windows, z -4)
    k.ladderVisual(V3(MX1 + WT * 0.5f + 0.04f, 0, -4.0f), ROOF, 0);
    g.trav.addLadder(V3(MX1 + WT * 0.5f, 0, -4.0f), ROOF, 1, 0.9f, 0.3f);
    g_raidStats = RaidStats();
    g_raidStats.items = (int)V.size();
    g_raidStats.stairFlights = br.stairs;
    g_raidStats.volumes = (int)g.trav.kills.size() + (int)g.trav.waters.size();
    for (int m = 0; m < MAT_COUNT; m++) { g_raidStats.verts += (int)k.mb[m].vertices.size(); g_raidStats.indices += (int)k.mb[m].indices.size(); if (!k.mb[m].indices.empty()) g_raidStats.drawCalls++; }
    k.finish(g.levelMeshes);
    g.trav.addSafetyFloor(-60.0f, -60.0f, 60.0f, 60.0f, -0.6f);
    g_raidStats.ladders = (int)g.trav.ladders.size();
    g_raidStats.colliders = (int)g.colliders.size();
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    k.validate("raid", g.playerSpawn, es, g.enemySpawnCount);
}

// MapDef entry + PvP rules (called once from mapdef.cpp's registry with the id the entry gets)
void raidDefine(MapDef& d, int id) {
    d.id = id; d.key = "raid"; d.name = "SALTWIND VILLA"; d.hidden = false; d.build = buildLevelRaid;
    d.bounds = { -46.0f, -35.0f, 46.0f, 35.0f };
    // warm late-afternoon: low golden sun, light salt haze, readable ambient fill
    d.light = { Vec3(0.80f, 0.68f, 0.54f), 0.0042f, normalize(Vec3(-0.60f, 0.44f, 0.40f)), Vec3(1.50f, 1.18f, 0.84f), Vec3(0.31f, 0.30f, 0.32f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    d.teamA = { {-44.0f, 0, 31.5f}, {-41.5f, 0, 25.5f}, {-44.0f, 0, 28.0f}, {-40.0f, 0, 30.5f}, {-37.0f, 0, 23.0f}, {-37.5f, 0, 28.0f} };
    d.teamB = { {41.0f, 0, -31.5f}, {40.5f, 0, -33.0f}, {37.0f, 0, -31.0f}, {36.0f, 0, -29.0f}, {40.0f, 0, -29.0f}, {45.0f, 0, -29.5f} };
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
    d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // FFA / co-op wave candidates: yards, drive, gardens, lawn, east strip, mansion rooms, courtyard decks
    d.ffaSpawns = { {-37.5f, 0, 21.8f}, {38.0f, 0, -30.0f}, {-40.0f, 0, -4.0f}, {-38.0f, 0, -21.0f}, {-14.0f, 0, 26.0f}, {-5.0f, 0, -29.0f},
                    {16.0f, 0, -29.0f}, {26.0f, 0, 26.0f}, {43.0f, 0, 3.0f}, {-14.0f, 0, 8.0f}, {14.0f, 0, -8.0f}, {37.5f, 0, -7.0f} };
    d.domPoints = { Vec3(-25.0f, 0, 5.0f), Vec3(0, 0, 0), Vec3(5.5f, 0, -26.5f) };
    d.meta = { "amb_villa_sea_gulls_pool", "thumb_raid", "Hillside villa: a pool courtyard, a garage drive in the west and a two-storey mansion in the east.", "medium|vertical|day" };
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : d.teamA) r.team[0].push_back({ p, -0.8f });
    for (auto& p : d.teamB) r.team[1].push_back({ p, 2.3f });
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, 0.0f });
    r.fallback = { { Vec3(-40.0f, 0, -4.0f), 0 }, { Vec3(43.0f, 0, 3.0f), 0 }, { Vec3(-14.0f, 0, 26.0f), 0 }, { Vec3(16.0f, 0, -29.0f), 0 } };
    const char nm[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = 4.5f; pt.name = nm[i]; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 60; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(id, r);
}
