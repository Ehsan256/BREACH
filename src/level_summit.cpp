// HOARFROST STATION (key "summit") - original PvP map: snowy mountaintop research facility, 88 x 66 m.
// Layout reference: COD-inspired "Summit" structure (central control room, side wings, catwalks, exterior ledges with fall volumes).
// Original geometry, names, materials and signage; every dimension is a BREACH blockout estimate at engine scale (player 1.8 m, stair riser 0.30 m).
//
// Plan (x east, z south, y up; playable x in [-44,44], z in [-33,33]; perimeter inner faces at x +-44, z +-33). The west half is authored and
// mirrored in X (travel-time mirrored); the north and south exterior routes are NOT mirrored (different cover rhythm).
//   * spawn compounds (A west / B east): 10 x 18 m roofed barracks with a baffle wall; exits: east door -> equipment wing (indoor route),
//     north door -> north ledge route, south door -> south passage (outdoor routes).
//   * wings (x +-(12..34), z -14..14, roofed 4.2 m): boiler room + pump house (north band), compressor hall (middle band, domination A/C),
//     generator room + workshop (south band); doors inside every band, exterior doors and sill-high windows on the facades,
//     a ladder at each facade up to the (parapet-edged) wing roof.
//   * central control hall (24 x 20 m, 6.6 m high): turbine mass, generator housings, consoles, two metal stair flights up to a grated
//     catwalk (y 3.0) along the north wall, four doors to the wings, two to the north yard, two to the south yard. Domination B.
//   * north ledge route (z -30.5..-14.25): serpentine of tall wind-break walls / container / trailer (A/B alternation), radome house in the
//     centre yard; beyond a 1.4 m guard fence the crevasse strip is a kill volume (lookout gaps in the fence).
//   * south passage (z 14.25..30.5): rock outcrops, sheds, tank, ice walls and the gondola terminal in the centre; same guard fence / crevasse.
#include <vector>
#include <string>
#include <functional>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <cmath>
#include <cstdio>
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <algorithm>
#include <string>

namespace {
typedef Vec3 V3;
const V3 cConc(0.56f, 0.58f, 0.60f), cConcD(0.40f, 0.42f, 0.45f), cSteel(0.34f, 0.42f, 0.50f), cSteelD(0.24f, 0.28f, 0.33f), cGrate(0.27f, 0.29f, 0.32f),
         cYellow(0.95f, 0.72f, 0.12f), cRust(0.50f, 0.30f, 0.22f), cRed(0.66f, 0.20f, 0.17f), cOrange(0.88f, 0.42f, 0.12f), cSnow(0.66f, 0.70f, 0.75f),
         cSnowD(0.56f, 0.61f, 0.68f), cIce(0.52f, 0.68f, 0.80f), cEpoxy(0.44f, 0.48f, 0.50f), cPanel(0.20f, 0.30f, 0.36f), cGlass(0.50f, 0.62f, 0.68f),
         cWhite(0.80f, 0.82f, 0.84f), cBlue(0.18f, 0.42f, 0.76f), cCable(0.12f, 0.13f, 0.14f);
const float HW = 4.2f, HH = 6.6f, T = 0.5f, TI = 0.3f, ROOF = 4.5f;

struct OpDef { float c, w, y0, y1; int kind; };      // kind 0 door, 1 open window, 2 glass window (frosted pane, solid), 3 plain gap
OpDef Door(float c, float w = 2.4f, float h = 2.4f) { return { c, w, 0, h, 0 }; }
OpDef Win(float c, float w = 1.6f, float sill = 1.1f, float h = 1.2f) { return { c, w, sill, sill + h, 1 }; }
OpDef Glass(float c, float w, float sill, float h) { return { c, w, sill, sill + h, 2 }; }
OpDef Gap(float c, float w, float h) { return { c, w, 0, h, 3 }; }

struct Mf {
    std::vector<GeoItem> V;
    GeoItem& add(const std::string& id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return V.back();
    }
    void frames(const std::string& id, bool alongX, float fixed, float y, float t, const std::vector<OpDef>& ops, V3 frameCol) {
        int i = 0;
        for (const OpDef& o : ops) {
            std::string n = id + "_o" + std::to_string(i++);
            V3 p = alongX ? V3(o.c, y, fixed) : V3(fixed, y, o.c);
            float yaw = alongX ? 0.0f : 90.0f;
            if (o.kind == 0) { GeoItem& d = add(n + "_door", GC_DOOR, GK_DOOR, p, yaw, V3(o.w, o.y1, t), MAT_METAL, frameCol); d.flags = 0; d.notes = "frame trim inside the wall thickness: visual only (the wall opening is the walkable clearance)"; }
            else if (o.kind == 1) {
                GeoItem& s = add(n + "_sill", GC_PROP, GK_PROP_BOX, p + V3(0, o.y0 - 0.08f, 0), yaw, alongX ? V3(o.w + 0.2f, 0.08f, t + 0.12f) : V3(t + 0.12f, 0.08f, o.w + 0.2f), MAT_CONCRETE, cConcD);
                s.flags = 0; s.notes = "window sill trim, visual only";
            } else if (o.kind == 2) {
                GeoItem& w = add(n + "_glass", GC_WINDOW, GK_WINDOW, p + V3(0, o.y0, 0), yaw, V3(o.w, o.y1 - o.y0, t), MAT_WHITE, cGlass);
                w.notes = "frosted pane: blocks player + bullets + sight (opaque on purpose)";
            }
        }
    }
    // wall along x from x0 to x1 at z
    void wallX(const std::string& id, float x0, float x1, float z, float h, float t, int mat, V3 col, std::vector<OpDef> ops = {}, float y = 0, V3 fcol = cYellow) {
        GeoItem& g = add(id, GC_WALL, GK_WALL, V3((x0 + x1) * 0.5f, y, z), 0, V3(x1 - x0, h, t), mat, col);
        for (auto& o : ops) g.ops.push_back({ o.c - o.w * 0.5f - x0, o.c + o.w * 0.5f - x0, o.y0, o.y1 });
        frames(id, true, z, y, t, ops, fcol);
    }
    void wallZ(const std::string& id, float z0, float z1, float x, float h, float t, int mat, V3 col, std::vector<OpDef> ops = {}, float y = 0, V3 fcol = cYellow) {
        GeoItem& g = add(id, GC_WALL, GK_WALL, V3(x, y, (z0 + z1) * 0.5f), 90, V3(z1 - z0, h, t), mat, col);
        for (auto& o : ops) g.ops.push_back({ o.c - o.w * 0.5f - z0, o.c + o.w * 0.5f - z0, o.y0, o.y1 });
        frames(id, false, x, y, t, ops, fcol);
    }
    GeoItem& box(const std::string& id, GeoCat c, float x, float z, V3 dim, int mat, V3 col, float yaw = 0, float y = 0) {
        return add(id, c, GK_BOX, V3(x, y, z), yaw, dim, mat, col);
    }
    GeoItem& slab(const std::string& id, float cx, float cz, float yTop, float w, float d, float th, int mat, V3 col) {
        return add(id, GC_FLOOR, GK_SLAB, V3(cx, yTop, cz), 0, V3(w, th, d), mat, col);
    }
    GeoItem& vol(const std::string& id, GeoKind k, V3 c, V3 d) {
        GeoItem& g = add(id, GC_VOLUME, k, c, 0, d, MAT_WHITE, V3(1, 1, 1)); g.flags = 0; return g;
    }
};

// ============================================================================== manifest (west half authored, east half = X mirror)
}

std::vector<GeoItem> summitManifest() {
    Mf m;
    // ---------------------------------------------------------------- central items (symmetric by construction)
    // perimeter north / south (4.2 m retaining wall, snow capped)
    m.wallX("su_perim_n", -44.5f, 44.5f, -33.25f, HW, T, MAT_CONCRETE, cConcD);
    m.wallX("su_perim_s", -44.5f, 44.5f, 33.25f, HW, T, MAT_CONCRETE, cConcD);
    { auto& g = m.slab("su_ground", 0, 0, 0.0f, 100, 76, 0.2f, MAT_WHITE, cSnow); g.flags = GF_VISUAL_ONLY; g.cat = GC_FLOOR; g.notes = "su_snow_compact ground plane, no collider (patches added in the builder)"; }
    // control hall shell: north / south walls, doors at x +-7, frosted clerestory panes at x +-3.4
    m.wallX("su_hall_n", -12.25f, 12.25f, -10.0f, HH, T, MAT_CONCRETE, cConc, { Door(-7), Door(7), Glass(-3.4f, 3.0f, 3.6f, 1.8f), Glass(3.4f, 3.0f, 3.6f, 1.8f) });
    m.wallX("su_hall_s", -12.25f, 12.25f, 10.0f, HH, T, MAT_CONCRETE, cConc, { Door(-7), Door(7), Glass(-3.4f, 3.0f, 3.6f, 1.8f), Glass(3.4f, 3.0f, 3.6f, 1.8f) });
    m.slab("su_hall_roof", 0, 0, 6.9f, 24.5f, 20.5f, 0.3f, MAT_CONCRETE, cConcD).notes = "control hall roof, not walkable (no access)";
    m.slab("su_catwalk_n", 0, -8.75f, 3.0f, 23.5f, 2.0f, 0.14f, MAT_METAL, cGrate).notes = "su_steel_grate catwalk, stairs at both ends, rail on the hall side";
    m.add("su_turbine", GC_COVER, GK_BOX, V3(0, 0, 0), 0, V3(7.0f, 3.0f, 3.6f), MAT_METAL, cSteel).notes = "central turbine mass: breaks the x axis through the hall";
    m.box("su_turbine_cap", GC_COVER, 0, 0, V3(5.6f, 0.5f, 2.4f), MAT_METAL, cSteelD, 0, 3.0f).notes = "cap, still blocks sight at 3.0-3.5";
    // wall-mounted pipe runs inside the hall are visual only (builder)
    // kill volumes: crevasse strips (ground level beyond the guard fences) and a bound at the bottom of the map
    m.vol("su_kill_n", GK_VOL_KILL, V3(0, -1.35f, -31.95f), V3(90, 3.3f, 2.1f)).notes = "north crevasse: instant kill, 'FELL'";
    m.vol("su_kill_s", GK_VOL_KILL, V3(0, -1.35f, 31.95f), V3(90, 3.3f, 2.1f)).notes = "south crevasse: instant kill, 'FELL'";
    // guard fences (1.4 m, cannot be jumped or mantled) with two lookout gaps per half
    {
        auto& fn = m.add("su_fence_n", GC_COVER, GK_FENCE, V3(0, 0, -30.6f), 0, V3(88, 1.4f, 0.1f), MAT_METAL, cYellow);
        fn.ops = { { 10.5f, 14.5f, 0, 1.4f }, { 26.5f, 30.5f, 0, 1.4f }, { 57.5f, 61.5f, 0, 1.4f }, { 73.5f, 77.5f, 0, 1.4f } };
        fn.notes = "crevasse guard fence, lookout gaps (4 m) centred at x -31.5, -15.5, 15.5, 31.5";
        auto& fs = m.add("su_fence_s", GC_COVER, GK_FENCE, V3(0, 0, 30.6f), 0, V3(88, 1.4f, 0.1f), MAT_METAL, cYellow);
        fs.ops = { { 8, 12, 0, 1.4f }, { 42, 46, 0, 1.4f }, { 76, 80, 0, 1.4f } };
        fs.notes = "crevasse guard fence, lookout gaps (4 m) centred at x -34, 0, 34";
    }
    // north centre yard
    { auto& r = m.box("su_radome", GC_PROP, 0, -21.5f, V3(6.6f, 3.6f, 6.6f), MAT_CONCRETE, cWhite); r.flags = 0; r.notes = "radome house r 3.3 m: drawn + cross-shaped octagon colliders by the builder (this entry is documentation only)"; }
    // gondola terminal (south centre)
    {
        auto& h = m.add("su_terminal", GC_WALL, GK_HOUSE, V3(0, 0, 23.0f), 0, V3(11.0f, 3.6f, 8.0f), MAT_CONCRETE, cConc);
        h.param = 1;
        h.ops = { { 2.4f, 5.0f, 0, 2.8f, 2 }, { 2.4f, 5.0f, 0, 2.8f, 3 }, { 2.5f, 4.5f, 0, 2.3f, 0 }, { 6.5f, 8.5f, 0, 2.3f, 0 }, { 2.0f, 4.0f, 1.1f, 2.3f, 1 }, { 7.0f, 9.0f, 1.1f, 2.3f, 1 } };
        h.notes = "gondola terminal 11 x 8: open bays east + west (z 21..24), 2 doors north, 2 windows south";
    }
    m.box("su_gondola", GC_COVER, 0, 23.0f, V3(3.2f, 2.3f, 3.2f), MAT_METAL, cOrange).notes = "parked gondola cabin inside the terminal";
    m.box("su_gondola_winch", GC_COVER, 0, 26.3f, V3(5.0f, 1.2f, 0.9f), MAT_METAL, cSteelD).notes = "winch housing against the south wall, medium cover";

    // ---------------------------------------------------------------- west half
    size_t h0 = m.V.size();
    // perimeter west (also the spawn compound's west wall)
    m.wallZ("su_perim_w", -33.5f, 33.5f, -44.25f, HW, T, MAT_CONCRETE, cConcD);
    // ---- spawn compound (x -44..-34, z -9..9)
    m.wallX("su_cmp_n", -44.0f, -33.75f, -9.0f, HW, T, MAT_CONCRETE, cConc, { Door(-38) });
    m.wallX("su_cmp_s", -44.0f, -33.75f, 9.0f, HW, T, MAT_CONCRETE, cConc, { Door(-40.5f) });
    m.wallZ("su_cmp_baffle", -3.5f, 3.5f, -37.5f, 2.8f, 0.4f, MAT_CONCRETE, cConcD);
    m.slab("su_cmp_roof", -39.0f, 0, ROOF, 10.5f, 18.5f, 0.3f, MAT_CONCRETE, cConcD).notes = "walkable roof (ladders on the wing facade side)";
    for (int i = 0; i < 3; i++) m.box("su_cmp_locker" + std::to_string(i), GC_COVER, -43.1f, -6.0f + i * 6.0f, V3(0.6f, 2.0f, 2.4f), MAT_METAL, cSteel).notes = "locker bank, spawn-row side";
    m.box("su_cmp_bench_n", GC_COVER, -39.3f, -6.6f, V3(1.0f, 0.55f, 2.4f), MAT_WOOD, cRust).notes = "low bench (step-over)";
    m.box("su_cmp_bench_s", GC_COVER, -39.3f, 6.6f, V3(1.0f, 0.55f, 2.4f), MAT_WOOD, cRust);
    m.box("su_cmp_table", GC_COVER, -35.6f, 0, V3(1.0f, 0.9f, 2.2f), MAT_WOOD, cRust).notes = "briefing table beside the east door";
    // ---- wing shell
    m.wallX("su_wing_n", -34.25f, -11.75f, -14.0f, HW, T, MAT_CONCRETE, cConc, { Door(-29), Door(-17), Win(-32.6f), Win(-24.4f), Win(-13.6f) });
    m.wallX("su_wing_s", -34.25f, -11.75f, 14.0f, HW, T, MAT_CONCRETE, cConc, { Door(-27), Door(-17.5f), Win(-32.6f), Win(-23.4f), Win(-13.6f) });
    m.wallZ("su_wing_w", -14.25f, 14.25f, -34.0f, HW, T, MAT_CONCRETE, cConc, { Door(0.0f, 2.6f, 2.4f) });
    m.wallZ("su_wing_e_n", -14.25f, -9.75f, -12.0f, HW, T, MAT_CONCRETE, cConc);
    m.wallZ("su_wing_e", -10.0f, 10.0f, -12.0f, HH, T, MAT_CONCRETE, cConc, { Door(-6), Door(6) });
    m.wallZ("su_wing_e_s", 9.75f, 14.25f, -12.0f, HW, T, MAT_CONCRETE, cConc);
    m.wallX("su_wing_band_n", -34.0f, -12.0f, -5.0f, HW, TI, MAT_CONCRETE, cConcD, { Door(-29, 2.2f, 2.3f), Door(-20, 2.2f, 2.3f) });
    m.wallX("su_wing_band_s", -34.0f, -12.0f, 5.0f, HW, TI, MAT_CONCRETE, cConcD, { Door(-29, 2.2f, 2.3f), Door(-20, 2.2f, 2.3f) });
    m.wallZ("su_wing_div_n", -14.0f, -5.0f, -24.0f, HW, TI, MAT_CONCRETE, cConcD, { Door(-9.5f, 2.2f, 2.3f) });
    m.wallZ("su_wing_div_s", 5.0f, 14.0f, -24.0f, HW, TI, MAT_CONCRETE, cConcD, { Door(9.5f, 2.2f, 2.3f) });
    m.slab("su_wing_roof", -23.0f, 0, ROOF, 22.5f, 28.5f, 0.3f, MAT_CONCRETE, cConcD).notes = "walkable roof, parapet 0.9 m on the north and south edges, ladders at x -20.8 (N) / -21.4 (S)";
    m.wallX("su_roof_par_n", -34.25f, -11.75f, -14.0f, 0.9f, 0.25f, MAT_CONCRETE, cConc, { Gap(-20.8f, 1.8f, 0.9f) }, ROOF);
    m.wallX("su_roof_par_s", -34.25f, -11.75f, 14.0f, 0.9f, 0.25f, MAT_CONCRETE, cConc, { Gap(-21.4f, 1.8f, 0.9f) }, ROOF);
    m.wallZ("su_roof_par_w", -9.0f, 9.0f, -43.9f, 0.9f, 0.25f, MAT_CONCRETE, cConc, {}, ROOF);
    { auto& l = m.add("su_ladder_n", GC_PROP, GK_LADDER, V3(-20.8f, 0, -14.3f), 270, V3(0.5f, ROOF, 0.1f), MAT_METAL, cYellow); l.flags = 0; l.notes = "to the wing roof (y 4.5), climber faces +z"; }
    { auto& l = m.add("su_ladder_s", GC_PROP, GK_LADDER, V3(-21.4f, 0, 14.3f), 90, V3(0.5f, ROOF, 0.1f), MAT_METAL, cYellow); l.flags = 0; l.notes = "to the wing roof (y 4.5), climber faces -z"; }
    // ---- wing interior cover
    // north band, boiler room (x -34..-24)
    m.box("su_boiler_bench", GC_COVER, -26.6f, -12.6f, V3(2.6f, 0.9f, 0.9f), MAT_METAL, cSteelD).notes = "low bench";
    m.box("su_boiler_panel", GC_COVER, -32.9f, -7.2f, V3(0.8f, 2.2f, 2.0f), MAT_METAL, cPanel).notes = "tall switch panel";
    // pump house (x -24..-12)
    m.box("su_pump_bank", GC_COVER, -21.6f, -11.9f, V3(3.0f, 1.3f, 1.4f), MAT_METAL, cSteel).notes = "pump bank, medium";
    m.box("su_pump_cab", GC_COVER, -14.0f, -9.0f, V3(0.8f, 2.2f, 2.4f), MAT_METAL, cPanel).notes = "tall control cabinet";
    // compressor hall (middle band): three offset housings around the domination point at (-22,0,0)
    m.box("su_comp_a", GC_COVER, -29.0f, 2.2f, V3(3.2f, 2.4f, 2.0f), MAT_METAL, cSteel);
    m.box("su_comp_b", GC_COVER, -24.8f, -2.4f, V3(3.2f, 2.4f, 2.0f), MAT_METAL, cSteelD);
    m.box("su_comp_c", GC_COVER, -18.6f, 2.0f, V3(3.2f, 2.4f, 2.0f), MAT_METAL, cSteel);
    m.box("su_comp_manifold", GC_COVER, -21.5f, 3.8f, V3(0.9f, 0.9f, 1.6f), MAT_METAL, cYellow).notes = "low pipe manifold between the housings";
    m.box("su_comp_tank", GC_COVER, -13.6f, -2.6f, V3(1.4f, 1.1f, 1.4f), MAT_METAL, cRust);
    // south band: generator room (x -34..-24) and workshop
    m.box("su_gen_set", GC_COVER, -31.0f, 10.6f, V3(3.4f, 1.8f, 1.6f), MAT_METAL, cOrange).notes = "generator set, medium";
    m.box("su_gen_rack", GC_COVER, -33.0f, 7.0f, V3(0.7f, 2.2f, 2.2f), MAT_METAL, cSteelD).notes = "battery rack, tall";
    m.box("su_work_bench", GC_COVER, -19.6f, 11.8f, V3(3.0f, 0.95f, 0.9f), MAT_WOOD, cRust).notes = "workbench";
    m.box("su_work_shelf", GC_COVER, -13.8f, 8.4f, V3(0.6f, 2.0f, 2.6f), MAT_WOOD, cRust);
    // ---- hall west half
    m.add("su_hall_stairs", GC_STAIRS, GK_STAIRS, V3(-8.0f, 0, -2.0f), 270, V3(2.0f, 3.0f, 1.55f), MAT_METAL, cGrate).notes = "ground to catwalk: 10 risers, 1.55 m landing flush with the deck";
    m.box("su_hall_stairbase", GC_COVER, -8.0f, -6.975f, V3(2.0f, 2.7f, 1.55f), MAT_METAL, cGrate).notes = "solid base under the stair landing (closes the sight line under the deck)";
    m.box("su_hall_post_a", GC_COVER, -3.5f, -7.95f, V3(0.25f, 2.86f, 0.25f), MAT_METAL, cSteelD).notes = "catwalk support";
    m.box("su_hall_post_b", GC_COVER, -10.8f, -7.95f, V3(0.25f, 2.86f, 0.25f), MAT_METAL, cSteelD);
    m.box("su_hall_housing", GC_COVER, -6.5f, 5.9f, V3(2.4f, 2.6f, 3.0f), MAT_METAL, cSteel).notes = "housing: fills the west S door line (z 4.4..7.4)";
    m.box("su_hall_gen", GC_COVER, -10.4f, 0.6f, V3(2.2f, 2.2f, 2.8f), MAT_METAL, cPanel).notes = "generator against the west wall";
    m.box("su_hall_console", GC_COVER, -3.6f, -4.4f, V3(3.0f, 1.0f, 1.0f), MAT_METAL, cPanel).notes = "control console bank, low cover (intended)";
    m.box("su_hall_xfmr", GC_COVER, -3.2f, -8.7f, V3(1.4f, 1.5f, 1.4f), MAT_METAL, cSteelD).notes = "transformer under the catwalk";
    m.box("su_hall_console2", GC_COVER, -3.4f, 5.0f, V3(1.0f, 1.0f, 2.6f), MAT_METAL, cPanel).notes = "south-side console";
    // ---- domination volumes and safe zone
    m.vol("su_dom_a", GK_VOL_DOM, V3(-22.0f, 1, 0), V3(9, 2, 9));
    m.vol("su_safe_a", GK_VOL_SAFE, V3(-39.0f, 1.6f, 0), V3(10, 3.2f, 18));
    // ---- north ledge route (west half): A/B serpentine
    m.wallZ("su_na1", -33.0f, -22.5f, -39.5f, 2.6f, 0.5f, MAT_CONCRETE, cConc);
    m.add("su_nb1", GC_COVER, GK_CONTAINER, V3(-31.0f, 0, -17.3f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cOrange).notes = "supply container along z (B)";
    m.wallZ("su_na2", -33.0f, -22.5f, -23.5f, 2.6f, 0.5f, MAT_CONCRETE, cConc);
    m.box("su_snowcat", GC_COVER, -27.0f, -27.0f, V3(2.3f, 2.4f, 5.2f), MAT_METAL, cOrange).notes = "parked snowcat (cab 2.4 m), tight box";
    m.box("su_nb2", GC_COVER, -13.6f, -18.4f, V3(2.5f, 2.7f, 8.4f), MAT_METAL, cSteel).notes = "generator trailer along z (B)";
    m.wallZ("su_na3", -33.0f, -22.5f, -7.5f, 2.6f, 0.5f, MAT_CONCRETE, cConc);
    // low cover on the north route
    m.add("su_n_sand1", GC_COVER, GK_SANDBAG_CLUSTER, V3(-35.5f, 0, -17.0f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.58f, 0.5f)).param = 0;
    m.add("su_n_sand2", GC_COVER, GK_SANDBAG_CLUSTER, V3(-19.0f, 0, -26.5f), 180, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.58f, 0.5f)).param = 2;
    m.add("su_n_sand3", GC_COVER, GK_SANDBAG_CLUSTER, V3(-10.5f, 0, -17.0f), 90, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.58f, 0.5f)).param = 1;
    m.box("su_n_berm1", GC_COVER, -36.0f, -26.5f, V3(4.2f, 1.0f, 1.6f), MAT_WHITE, cSnow, 12).notes = "snow berm, low cover";
    m.box("su_n_berm2", GC_COVER, -27.5f, -17.5f, V3(3.4f, 1.0f, 1.5f), MAT_WHITE, cSnow, -8);
    m.box("su_n_berm3", GC_COVER, -14.0f, -27.5f, V3(4.0f, 1.0f, 1.6f), MAT_WHITE, cSnow, 6);
    m.add("su_n_crate1", GC_COVER, GK_CRATE, V3(-42.0f, 0, -20.0f), 15, V3(1.3f, 1.3f, 1.3f), MAT_WOOD, V3(0.7f, 0.6f, 0.42f));
    m.add("su_n_crate2", GC_COVER, GK_CRATE, V3(-20.0f, 0, -29.0f), 30, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, V3(0.7f, 0.6f, 0.42f));
    m.add("su_n_barrel1", GC_PROP, GK_BARREL, V3(-9.0f, 0, -28.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, cRust);
    // ---- south passage (west half)
    m.add("su_sa2", GC_COVER, GK_CONTAINER, V3(-24.0f, 0, 27.5f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cBlue).notes = "supply container along z";
    m.add("su_sb3", GC_COVER, GK_CONTAINER, V3(-10.5f, 0, 17.4f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust).notes = "container along z against the wing, south centre yard";
    m.box("su_sa3", GC_COVER, -8.5f, 29.25f, V3(2.0f, 2.8f, 6.5f), MAT_WHITE, cIce).notes = "ice wall block at the centre yard";
    {
        auto& h = m.add("su_shed", GC_WALL, GK_HOUSE, V3(-33.0f, 0, 18.25f), 0, V3(4.0f, 3.0f, 8.0f), MAT_CONCRETE, cConc);
        h.param = 1;
        h.ops = { { 1.0f, 3.0f, 0, 2.3f, 1 }, { 3.0f, 5.2f, 0, 2.3f, 2 }, { 3.0f, 5.0f, 1.0f, 2.2f, 3 } };
        h.notes = "equipment shed 4 x 8 flush to the wing wall: door south face, door west face, window east face";
    }
    m.add("su_s_sand1", GC_COVER, GK_SANDBAG_CLUSTER, V3(-28.5f, 0, 18.0f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.58f, 0.5f)).param = 1;
    m.add("su_s_sand2", GC_COVER, GK_SANDBAG_CLUSTER, V3(-12.0f, 0, 22.0f), 270, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.58f, 0.5f)).param = 0;
    m.box("su_s_berm1", GC_COVER, -38.0f, 16.5f, V3(3.6f, 1.0f, 1.6f), MAT_WHITE, cSnow, -10);
    m.box("su_s_berm2", GC_COVER, -20.0f, 22.0f, V3(3.8f, 1.0f, 1.6f), MAT_WHITE, cSnow, 15);
    m.box("su_s_berm3", GC_COVER, -15.0f, 28.5f, V3(3.4f, 1.0f, 1.5f), MAT_WHITE, cSnow, -5);
    m.add("su_s_crate1", GC_COVER, GK_CRATE, V3(-35.0f, 0, 27.0f), 20, V3(1.3f, 1.3f, 1.3f), MAT_WOOD, V3(0.7f, 0.6f, 0.42f));
    m.add("su_s_crate2", GC_COVER, GK_CRATE, V3(-29.5f, 0, 23.5f), 40, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, V3(0.7f, 0.6f, 0.42f));
    m.add("su_s_jersey", GC_COVER, GK_JERSEY, V3(-28.0f, 0, 29.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    size_t h1 = m.V.size();
    mirrorRange(m.V, h0, h1, MIR_X, "_e");
    return m.V;
}

namespace {
// round-ish solid (cross of two boxes: an octagon-like footprint instead of the full square)
void roundCol(std::vector<AABB>& col, V3 c, float r, float h) {
    col.push_back({ V3(c.x - r * 0.95f, c.y, c.z - r * 0.5f), V3(c.x + r * 0.95f, c.y + h, c.z + r * 0.5f) });
    col.push_back({ V3(c.x - r * 0.5f, c.y, c.z - r * 0.95f), V3(c.x + r * 0.5f, c.y + h, c.z + r * 0.95f) });
}
AABB navFence(V3 mn, V3 mx) { AABB b{ mn, mx }; b.flags = CF_NO_PLAYER | CF_NO_BULLET | CF_NO_VISION; return b; }   // blocks bots / zombies only
}

int g_summitTris = 0, g_summitDraws = 0, g_summitCols = 0;

void summitBuild(Game& g) {
    std::vector<GeoItem> items = summitManifest();
    { std::vector<std::string> probs; int n = validateManifest(items, &probs); if (n) for (auto& p : probs) logLine("[summit] manifest problem: %s", p.c_str()); }
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x5A11C7u;
    g.trav.clear();
    buildManifest(k, items);
    for (const GeoVolume& v : geoVolumes()) if (v.kind == GK_VOL_KILL) g.trav.addKillVolume(AABB{ v.mn, v.mx });
    std::vector<AABB>& col = g.colliders;

    // ---------------- ground variation: snow patches, ice patches, drift streaks (su_snow_compact / su_snow_drift / su_ice_patch)
    for (int ix = 0; ix < 11; ix++) for (int iz = 0; iz < 8; iz++) {
        float x = -40.0f + ix * 8.0f, z = -28.0f + iz * 8.0f;
        float v = 0.93f + 0.14f * k.rnd();
        V3 c = cSnow * v; c.z = std::min(1.0f, c.z + 0.02f * k.rnd());
        k.plane(MAT_WHITE, V3(x + k.rr(-1, 1), 0, z + k.rr(-1, 1)), k.rr(5.5f, 8.5f), k.rr(5.5f, 8.5f), c, 1.0f, 0.012f + 0.0008f * (ix * 8 + iz));
    }
    for (int i = 0; i < 9; i++) {      // ice patches (blue-tinted, matt: no gloss)
        float x = -38.0f + i * 9.4f, z = (i % 2 ? 1.0f : -1.0f) * k.rr(16.0f, 26.0f);
        k.plane(MAT_WHITE, V3(x, 0, z), k.rr(2.6f, 4.2f), k.rr(1.6f, 2.6f), cIce * 0.92f, 1.0f, 0.09f + 0.001f * i);
    }
    // ---------------- floors indoors (su_floor_epoxy / su_concrete_cold), visual only
    k.plane(MAT_CONCRETE, V3(-23.0f, 0, 0), 21.8f, 27.6f, cEpoxy, 3.0f, 0.02f);
    k.plane(MAT_CONCRETE, V3(23.0f, 0, 0), 21.8f, 27.6f, cEpoxy, 3.0f, 0.02f);
    k.plane(MAT_CONCRETE, V3(-39.0f, 0, 0), 9.6f, 17.6f, cEpoxy * 0.95f, 3.0f, 0.02f);
    k.plane(MAT_CONCRETE, V3(39.0f, 0, 0), 9.6f, 17.6f, cEpoxy * 0.95f, 3.0f, 0.02f);
    k.plane(MAT_CONCRETE, V3(0, 0, 0), 23.4f, 19.4f, cEpoxy * 0.88f, 3.0f, 0.02f);
    for (float x : { -9.0f, 9.0f }) k.plane(MAT_WHITE, V3(x, 0, 0), 0.18f, 18.0f, cYellow * 0.75f, 1.0f, 0.035f);          // hall lane lines
    k.plane(MAT_WHITE, V3(0, 0, 0), 22.0f, 0.18f, cYellow * 0.75f, 1.0f, 0.036f);
    for (int s = -1; s <= 1; s += 2) {
        k.plane(MAT_WHITE, V3(s * 22.0f, 0, 0), 9.0f, 0.15f, cWhite * 0.9f, 1.0f, 0.037f);                                  // point A / C ring marks
        k.plane(MAT_WHITE, V3(s * 22.0f, 0, 0), 0.15f, 9.0f, cWhite * 0.9f, 1.0f, 0.037f);
        k.plane(MAT_SAND, V3(s * 39.0f, 0, 0), 1.2f, 16.0f, cBlue * 0.8f, 1.0f, 0.038f);                                     // spawn stripe
    }
    // snow caps on the roofs (visual)
    for (int s = -1; s <= 1; s += 2) {
        k.plane(MAT_WHITE, V3(s * 23.0f, 0, 0), 22.0f, 28.0f, cSnow * 0.97f, 1.0f, ROOF + 0.012f);
        k.plane(MAT_WHITE, V3(s * 39.0f, 0, 0), 10.0f, 18.0f, cSnow * 0.97f, 1.0f, ROOF + 0.012f);
    }
    k.plane(MAT_WHITE, V3(0, 0, 0), 24.0f, 20.0f, cSnowD, 1.0f, 6.9f + 0.012f);

    // ---------------- crevasse strips: dark open chasm look over the kill volumes, ice lip along the fence
    for (int s = -1; s <= 1; s += 2) {
        k.plane(MAT_WHITE, V3(0, 0, s * 31.95f), 88.0f, 2.1f, V3(0.03f, 0.05f, 0.09f), 1.0f, 0.15f);
        k.plane(MAT_WHITE, V3(0, 0, s * 30.8f), 88.0f, 0.35f, cIce * 1.05f, 1.0f, 0.16f);
        for (int i = 0; i < 18; i++) k.plane(MAT_WHITE, V3(-42.0f + i * 5.0f, 0, s * 31.6f), 1.6f, 0.3f, cWhite, 1.0f, 0.17f);   // frost edge teeth
    }
    // nav barriers across the lookout gaps (players pass, bots never path into the crevasse); gap centres from the manifest
    for (float gx : { -31.5f, -15.5f, 15.5f, 31.5f }) col.push_back(navFence(V3(gx - 2.1f, 0, -31.0f), V3(gx + 2.1f, 2.0f, -30.4f)));
    for (float gx : { -34.0f, 0.0f, 34.0f }) col.push_back(navFence(V3(gx - 2.1f, 0, 30.4f), V3(gx + 2.1f, 2.0f, 31.0f)));
    // warning plates at the gaps
    for (float gx : { -31.5f, -15.5f, 15.5f, 31.5f }) { k.poster(V3(gx - 2.0f, 1.2f, -30.55f), 2, 0.5f, 1.0f, cYellow, 1.0f); k.poster(V3(gx + 2.0f, 1.2f, -30.55f), 2, 0.5f, 1.0f, cYellow, 1.0f); k.poster(V3(gx, 0.04f, -30.2f), 2, 3.6f, 0.02f, cRed * 1.1f, 1.0f); }
    for (float gx : { -34.0f, 0.0f, 34.0f }) { k.poster(V3(gx - 2.0f, 1.2f, 30.55f), 3, 0.5f, 1.0f, cYellow, 1.0f); k.poster(V3(gx + 2.0f, 1.2f, 30.55f), 3, 0.5f, 1.0f, cYellow, 1.0f); k.poster(V3(gx, 0.04f, 30.2f), 3, 3.6f, 0.02f, cRed * 1.1f, 1.0f); }

    // ---------------- landmarks
    // radome house in the north centre yard: drum + dome + service door stripe, tight octagon colliders
    k.cyl(MAT_CONCRETE, V3(0, 0, -21.5f), 3.3f, 3.6f, cWhite, false, 20, 2.4f);
    k.ellipsoid(MAT_WHITE, Mat4::translation(V3(0, 3.6f, -21.5f)), V3(3.1f, 2.7f, 3.1f), cWhite * 0.95f, 20, 10, 0.02f, 77u, 1.0f);
    roundCol(col, V3(0, 0, -21.5f), 3.3f, 3.6f);
    k.poster(V3(0, 1.2f, -18.18f), 2, 1.6f, 2.2f, cRed * 0.9f, 1.0f);              // sealed hatch plate
    k.poster(V3(0, 3.2f, -18.17f), 2, 6.0f, 0.4f, cYellow * 0.9f, 1.0f);
    // aerial mast on the control hall roof (visual silhouette)
    k.tube(MAT_METAL, V3(0, 6.9f, 0), V3(0, 21.0f, 0), 0.22f, cRed, false, 8);
    for (int i = 0; i < 5; i++) k.tube(MAT_METAL, V3(-1.6f, 8.5f + i * 2.6f, 0), V3(1.6f, 8.5f + i * 2.6f, 0), 0.05f, cWhite, false, 5);
    for (int i = 0; i < 4; i++) { float a = i * 1.5708f + 0.78f; k.tube(MAT_METAL, V3(0, 18.0f, 0), V3(std::cos(a) * 7.0f, 6.9f, std::sin(a) * 7.0f), 0.025f, cCable, false, 4); }
    k.boxM(MAT_WHITE, Mat4::translation(V3(0, 21.2f, 0)), V3(0.5f, 0.5f, 0.5f), V3(2.4f, 0.3f, 0.2f), 1.0f);          // red beacon
    // gondola pylons and cable (visual, 9 m above the south passage)
    for (float px : { -34.0f, 34.0f }) {
        k.tube(MAT_METAL, V3(px, 0, 22.0f), V3(px, 9.2f, 22.0f), 0.30f, cSteelD, false, 8);
        k.tube(MAT_METAL, V3(px - 1.4f, 9.2f, 22.0f), V3(px + 1.4f, 9.2f, 22.0f), 0.12f, cSteelD, false, 6);
        col.push_back({ V3(px - 0.3f, 0, 21.7f), V3(px + 0.3f, 3.0f, 22.3f) });
    }
    k.tube(MAT_METAL, V3(-34.0f, 9.2f, 22.0f), V3(0, 6.4f, 22.0f), 0.04f, cCable, false, 4);
    k.tube(MAT_METAL, V3(34.0f, 9.2f, 22.0f), V3(0, 6.4f, 22.0f), 0.04f, cCable, false, 4);

    // ---------------- wing / hall detailing
    // hall catwalk rails (south edge, gaps at the stair landings), wall pipes, ceiling duct, warning lights
    for (float x0 : { -11.75f, -6.9f, 9.1f }) {
        float x1 = x0 == -11.75f ? -9.1f : (x0 == -6.9f ? 6.9f : 11.75f);
        k.railing(V3(x0, 3.0f, -7.78f), V3(x1, 3.0f, -7.78f), 1.05f, cYellow * 0.9f, true);
    }
    k.pipeRun(V3(-11.6f, 2.6f, -6.0f), V3(-11.6f, 2.6f, 9.0f), 0.16f, cSteel, 3);
    k.pipeRun(V3(11.6f, 2.6f, -6.0f), V3(11.6f, 2.6f, 9.0f), 0.16f, cSteel, 3);
    k.pipeRun(V3(-11.6f, 5.4f, -9.0f), V3(11.6f, 5.4f, -9.0f), 0.2f, cRust, 4);
    k.ductRun(V3(-11.0f, 6.2f, 6.0f), V3(11.0f, 6.2f, 6.0f), 1.0f, 0.5f, cConcD);
    k.cyl(MAT_METAL, V3(0, 3.5f, 0), 1.1f, 0.35f, cSteelD, false, 14, 1.0f);                        // turbine exhaust collar
    k.tube(MAT_METAL, V3(0, 3.8f, 0), V3(0, 6.6f, 0), 0.5f, cSteel, false, 12);                      // exhaust stack to the roof
    for (int s = -1; s <= 1; s += 2) {
        k.poster(V3(s * 11.74f, 4.4f, 0), s < 0 ? 0 : 1, 5.0f, 0.5f, cYellow * 0.85f, 1.0f);       // hall wall bands
        k.poster(V3(s * 11.74f, 1.2f, 0), s < 0 ? 0 : 1, 0.5f, 0.5f, cRed, 1.0f);
        k.boxM(MAT_WHITE, Mat4::translation(V3(s * 5.0f, 6.3f, -4.0f)), V3(0.3f, 0.2f, 0.3f), V3(2.0f, 0.5f, 0.2f), 1.0f);    // warning lights
        k.boxM(MAT_WHITE, Mat4::translation(V3(s * 5.0f, 6.3f, 4.0f)), V3(0.3f, 0.2f, 0.3f), V3(2.0f, 0.5f, 0.2f), 1.0f);
    }
    // boiler tanks in the boiler rooms (round solids), compressor stacks, vent grilles
    for (int s = -1; s <= 1; s += 2) {
        auto P = [&](float x, float y, float z) { return V3(s * x, y, z); };
        k.cyl(MAT_METAL, P(-31.0f, 0, -10.6f), 1.1f, 2.8f, cSteel, false, 16, 1.6f);
        roundCol(col, P(-31.0f, 0, -10.6f), 1.1f, 2.8f);
        k.cyl(MAT_METAL, P(-28.0f, 0, -7.0f), 0.9f, 2.4f, cRust, false, 14, 1.6f);
        roundCol(col, P(-28.0f, 0, -7.0f), 0.9f, 2.4f);
        k.ventGrille(P(-33.7f, 2.4f, -2.0f), s < 0 ? 0 : 1, 1.2f, 0.8f);
        k.ventGrille(P(-33.7f, 2.4f, 2.0f), s < 0 ? 0 : 1, 1.2f, 0.8f);
        k.ventGrille(P(-12.3f, 2.4f, -2.0f), s < 0 ? 1 : 0, 1.2f, 0.8f);
        k.pipeRun(P(-33.6f, 3.2f, -4.8f), P(-33.6f, 3.2f, 4.8f), 0.14f, cRust, 3);
        k.pipeRun(P(-24.0f, 3.5f, 4.6f), P(-13.0f, 3.5f, 4.6f), 0.14f, cSteel, 3);
        // spawn compound dressing: bunk frames (visual-only low bunks on the south wall) and a flag pole of the team colour
        k.poster(P(-43.98f, 2.4f, 0), s < 0 ? 0 : 1, 4.0f, 0.5f, s < 0 ? cBlue : cOrange, 1.0f);
        k.poster(P(-34.27f, 3.0f, 0), s < 0 ? 1 : 0, 2.6f, 0.4f, s < 0 ? cBlue : cOrange, 1.0f);
        // lane colour plates over the compound exits (blue = north ledge, red = south passage, yellow = wing corridor door)
        k.poster(P(-38.0f, 3.2f, -9.27f), 3, 3.0f, 0.45f, cBlue, 1.0f);
        k.poster(P(-40.5f, 3.2f, 9.27f), 2, 3.0f, 0.45f, cRed, 1.0f);
        k.poster(P(-34.27f, 3.6f, 0), s < 0 ? 1 : 0, 2.6f, 0.4f, cYellow, 1.0f);
        // wing facade signage and warning stripes
        k.poster(P(-29.0f, 3.4f, -14.27f), 3, 3.4f, 0.5f, cBlue, 1.0f);
        k.poster(P(-17.0f, 3.4f, -14.27f), 3, 3.4f, 0.5f, cBlue, 1.0f);
        k.poster(P(-27.0f, 3.4f, 14.27f), 2, 3.4f, 0.5f, cRed, 1.0f);
        k.poster(P(-17.5f, 3.4f, 14.27f), 2, 3.4f, 0.5f, cRed, 1.0f);
        k.poster(P(-23.0f, 0.5f, -14.27f), 3, 22.0f, 0.18f, cYellow * 0.8f, 1.0f);
        k.poster(P(-23.0f, 0.5f, 14.27f), 2, 22.0f, 0.18f, cYellow * 0.8f, 1.0f);
        // hall exterior door plates (blue north, red south)
        k.poster(P(-7.0f, 3.1f, -10.27f), 3, 3.0f, 0.45f, cBlue, 1.0f);
        k.poster(P(-7.0f, 3.1f, 10.27f), 2, 3.0f, 0.45f, cRed, 1.0f);
        // awnings over the exterior doors
        k.awning(P(-29.0f, 0, -14.27f), 3, 3.4f, 1.2f, 2.7f, cSteel);
        k.awning(P(-17.0f, 0, -14.27f), 3, 3.4f, 1.2f, 2.7f, cSteel);
        k.awning(P(-27.0f, 0, 14.27f), 2, 3.4f, 1.2f, 2.7f, cSteel);
        k.awning(P(-17.5f, 0, 14.27f), 2, 3.4f, 1.2f, 2.7f, cSteel);
        // exterior props
        k.tankV(P(-41.0f, 0, -14.5f), 1.6f, 4.2f, cSteel, true);
        roundCol(col, P(-41.0f, 0, -14.5f), 1.6f, 4.2f);
        k.tankV(P(-17.0f, 0, 19.0f), 2.0f, 5.5f, cConc, true);
        roundCol(col, P(-17.0f, 0, 19.0f), 2.0f, 5.5f);
        k.rock(P(-40.5f, 0, 26.6f), V3(2.3f, 2.1f, 6.4f), cConcD * 1.05f, true);
        k.rock(P(-3.0f, 0, -30.2f), V3(2.4f, 1.6f, 1.8f), cConcD, false);
        k.barrelStack(P(-33.0f, 0, -12.2f), 3, 0.2f);
        k.fireBarrel(P(-37.0f, 0, 12.3f));
        k.hydrant(P(-36.0f, 0, 12.0f));
        k.trashBin(P(-20.0f, 0, 15.5f));
        k.pipeRun(P(-43.8f, 3.2f, -30.0f), P(-43.8f, 3.2f, -12.0f), 0.18f, cSteel, 3);
        // lamp posts along the routes (cool white)
        k.lampPost(P(-36.0f, 0, -12.0f), 4.4f, V3(0.9f, 0.95f, 1.1f), false);
        k.lampPost(P(-24.0f, 0, -17.0f), 4.4f, V3(0.9f, 0.95f, 1.1f), false);
        k.lampPost(P(-26.0f, 0, 17.0f), 4.4f, V3(0.9f, 0.95f, 1.1f), false);
        k.lampPost(P(-10.0f, 0, 16.0f), 4.4f, V3(0.9f, 0.95f, 1.1f), false);
        k.lampPost(P(-10.0f, 0, -17.0f), 4.4f, V3(0.9f, 0.95f, 1.1f), false);
        // snow drifts: rounded visual mounds against walls and berms (no collider; the real cover is in the manifest)
        k.ellipsoid(MAT_WHITE, Mat4::translation(P(-27.0f, 0, -16.0f)), V3(3.2f, 0.7f, 1.2f), cSnow * 1.04f, 12, 6, 0.04f, 31u, 1.0f);
        k.ellipsoid(MAT_WHITE, Mat4::translation(P(-36.0f, 0, 14.8f)), V3(3.0f, 0.65f, 1.0f), cSnow * 1.04f, 12, 6, 0.04f, 33u, 1.0f);
        k.ellipsoid(MAT_WHITE, Mat4::translation(P(-12.5f, 0, -30.0f)), V3(3.6f, 0.8f, 1.3f), cSnow * 1.04f, 12, 6, 0.04f, 35u, 1.0f);
        // perimeter ice streak decals
        k.plane(MAT_WHITE, P(-43.7f, 0, 0), 0.5f, 60.0f, cSnowD, 1.0f, 0.02f);
    }
    // frost edge along the hall exterior and cable conduits
    k.poster(V3(0, 5.4f, -10.27f), 3, 24.0f, 0.3f, cYellow * 0.85f, 1.0f);
    k.poster(V3(0, 5.4f, 10.27f), 2, 24.0f, 0.3f, cYellow * 0.85f, 1.0f);
    k.pipeRun(V3(-12.0f, 4.0f, -10.4f), V3(12.0f, 4.0f, -10.4f), 0.14f, cCable, 4);
    // gondola terminal detail: winch drum, cable stub, signage plate
    k.cyl(MAT_METAL, V3(0, 1.3f, 26.2f), 0.6f, 0.9f, cSteelD, false, 14, 1.0f);
    k.poster(V3(0, 3.0f, 18.82f), 3, 5.0f, 0.6f, cOrange, 1.0f);
    k.poster(V3(-3.0f, 3.0f, 18.82f), 3, 0.5f, 0.5f, cWhite, 1.0f);

    // ---------------- ladders (data in traversal; visual rails come from the manifest ladder items)
    for (int s = -1; s <= 1; s += 2) {
        g.trav.addLadder(V3(s * 20.8f, 0, -14.25f), ROOF, 2, 0.9f, 0.3f);
        g.trav.addLadder(V3(s * 21.4f, 0, 14.25f), ROOF, 3, 0.9f, 0.3f);
    }
    g.trav.addSafetyFloor(-52.0f, -40.0f, 52.0f, 40.0f, -0.6f);

    // ---------------- lighting: cool exterior sun comes from the preset; neutral industrial interior lamps (nearest few uploaded)
    const V3 white(0.95f, 0.98f, 1.05f), warm(1.05f, 0.95f, 0.78f);
    for (V3 p : { V3(-6, 5.9f, -3), V3(6, 5.9f, -3), V3(-6, 5.9f, 4), V3(6, 5.9f, 4), V3(0, 5.9f, 0), V3(-22, 3.8f, 0), V3(22, 3.8f, 0), V3(-29, 3.8f, -9.5f),
                  V3(29, 3.8f, -9.5f), V3(-18, 3.8f, -9.5f), V3(18, 3.8f, -9.5f), V3(-29, 3.8f, 9.5f), V3(29, 3.8f, 9.5f), V3(-18, 3.8f, 9.5f), V3(18, 3.8f, 9.5f),
                  V3(-40, 3.8f, 0), V3(40, 3.8f, 0), V3(0, 3.2f, 23) }) g.lamps.push_back({ p, white });
    for (V3 p : { V3(-36, 4.6f, -12), V3(36, 4.6f, -12), V3(0, 4.0f, -18), V3(-26, 4.6f, 17), V3(26, 4.6f, 17) }) g.lamps.push_back({ p, warm });
    for (float x : { -22.0f, 22.0f }) { k.fluoStrip(V3(x, 4.1f, 0), 6.0f, true, 0.0f, true, false, 3.4f); }
    k.fluoStrip(V3(0, 6.5f, -3.0f), 8.0f, true, 0.0f, true, false, 3.4f);
    k.fluoStrip(V3(0, 6.5f, 4.0f), 8.0f, true, 0.0f, true, false, 3.4f);
    k.finish(g.levelMeshes);
    k.finishGlow(g.glowMesh);
    {
        int tris = 0, draws = 0; for (int i = 0; i < MAT_COUNT; i++) { tris += (int)k.mb[i].indices.size() / 3; if (!k.mb[i].indices.empty()) draws++; }
        int glowTris = (int)k.glowMb.indices.size() / 3;
        g_summitTris = tris + glowTris; g_summitDraws = draws + (glowTris > 0 ? 1 : 0); g_summitCols = (int)col.size();
        logLine("[level summit] triangles=%d glowTriangles=%d drawMeshes=%d colliders=%d lamps=%d", tris, glowTris, g_summitDraws, (int)col.size(), (int)g.lamps.size());
    }
}

// ============================================================================== MapDef data + PvP rules
static const float PI_S = 3.14159265f;
static void summitTeams(std::vector<Vec3>& a, std::vector<Vec3>& b) {
    a = { { -41.5f, 0, -6.5f }, { -41.5f, 0, -3.2f }, { -41.5f, 0, 0 }, { -41.5f, 0, 3.2f }, { -41.5f, 0, 6.5f }, { -38.5f, 0, -4.4f }, { -38.5f, 0, 4.4f }, { -36.0f, 0, -5.5f } };
    b.clear();
    for (auto& p : a) b.push_back(Vec3(-p.x, p.y, p.z));
}
static const Vec3 kSummitDom[3] = { { -22.0f, 0, 0 }, { 0, 0, 6.8f }, { 22.0f, 0, 0 } };

void summitRegisterRules(int mapIndex) {
    MapDef d; extern void summitFillDef(MapDef&); summitFillDef(d);
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : d.teamA) { PvpSpawn s; s.pos = p; s.yaw = 0.0f; r.team[0].push_back(s); }
    for (auto& p : d.teamB) { PvpSpawn s; s.pos = p; s.yaw = PI_S; r.team[1].push_back(s); }
    for (auto& p : d.ffaSpawns) { PvpSpawn s; s.pos = p; r.ffa.push_back(s); }
    for (Vec3 p : { Vec3(-22, 0, -9.5f), Vec3(22, 0, -9.5f), Vec3(-22, 0, 9.5f), Vec3(22, 0, 9.5f), Vec3(-36, 0, -22), Vec3(36, 0, -22) }) { PvpSpawn s; s.pos = p; r.fallback.push_back(s); }
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = kSummitDom[i]; p.radius = 4.5f; p.name = (char)('A' + i); r.points.push_back(p); }
    r.scoreLimit[PVP_TDM] = 60; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(mapIndex, r);
}

void summitFillDef(MapDef& d) {
    d.key = "summit"; d.name = "HOARFROST STATION";
    d.bounds = { -44, -33, 44, 33 };
    // cold daylight: pale blue haze, cool sun from the south-west, restrained snow brightness (ambient kept moderate), a few interior lamps
    d.light = { Vec3(0.62f, 0.70f, 0.78f), 0.0072f, normalize(Vec3(-0.46f, 0.52f, 0.40f)), Vec3(1.08f, 1.08f, 1.12f), Vec3(0.30f, 0.32f, 0.36f), 0.0f, false, 6, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    summitTeams(d.teamA, d.teamB);
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2];
    d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    d.ffaSpawns = { { -38.0f, 0, -17.0f }, { 38.0f, 0, -17.0f }, { -20.0f, 0, -22.0f }, { 20.0f, 0, -22.0f }, { 0, 0, -28.0f }, { -38.0f, 0, 22.0f }, { 38.0f, 0, 22.0f },
                    { -22.0f, 0, 24.0f }, { 22.0f, 0, 24.0f }, { 0, 0, 14.0f }, { -29.0f, 0, 9.5f }, { 29.0f, 0, -9.5f } };
    d.domPoints = { kSummitDom[0], kSummitDom[1], kSummitDom[2] };
    d.meta = { "amb_summit_wind_snow_machinery", "thumb_summit", "Snowy mountaintop research station: control hall, equipment wings, catwalks and crevasse ledges.", "medium|vertical|day|snow" };
}
