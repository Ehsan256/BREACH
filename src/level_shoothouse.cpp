// TRAINING YARD "THREE LANES" (key "shoothouse") - 76 x 56 m three-lane training yard for TDM / FFA / Domination (also zombie / co-op).
// Layout reference: COD-inspired three-lane shoot-house (doc E8 + COD Reference 8). Original geometry, names and materials; dimensions are estimates.
//
// Plan (x east, z south, y up; playable x in [-38, 38], z in [-28, 28]; mirrored about x = 0, ALPHA west / BRAVO east):
//   * gate pens      8 x 18.6 m protected entry at each end, 3 exits: north lane, centre lane (behind a jersey baffle), south lane
//   * north lane     CONTAINERS + OFFICE  (orange paint): container pockets, 16 x 7 m two-floor office with stairs at both ends, doors, sill windows,
//                    back alley behind it, two raised catwalks leaving the office upper floor to observation blocks (ladder down into the pockets)
//   * centre lane    BLUE-GREY training lane: central bus/wreck hull (12 x 2.8 m, solid), jersey / plywood chicanes, target frames, sandbags
//   * south lane     JUNKYARD (olive/rust): shanty hut with two doors, truck + car wrecks, tire / pallet / crate clutter, corrugated screens, crusher,
//                    chainlink gate, toxic sump alcove behind a partial barrier (kill volume)
//   * dividers       2.8 m training walls on z = -9.5 / +9.5 with cross-link gaps at x = +-33 (pen exit), +-24 and +-11, plus the open centre at |x| < 2
//   * domination     A (-19, -14.7) north-west pocket, B (0, 8.2) behind the wreck, C (19, -14.7): A / C are exact mirrors, B is equidistant.
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <algorithm>

namespace {
typedef Vec3 V3;
const V3 cOrange(0.80f, 0.50f, 0.28f), cOrangeD(0.62f, 0.40f, 0.24f), cBlueG(0.46f, 0.55f, 0.68f), cBlueD(0.34f, 0.42f, 0.54f), cOlive(0.50f, 0.56f, 0.32f),
         cRust(0.58f, 0.32f, 0.20f), cConc(0.62f, 0.63f, 0.62f), cConcD(0.44f, 0.46f, 0.48f), cPly(0.74f, 0.60f, 0.40f), cSteel(0.42f, 0.47f, 0.52f),
         cYellow(1.15f, 0.92f, 0.26f), cTeal(0.18f, 0.44f, 0.46f), cRed(0.62f, 0.20f, 0.17f), cBlue(0.22f, 0.34f, 0.58f), cGreen(0.22f, 0.44f, 0.30f);
const float PI_F = 3.14159265f;

struct B {
    std::vector<GeoItem> V;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
};
}

// ------------------------------------------------------------------------------------------------ layout data (shared with the registry)
static const V3 kTeamA[6] = { {-35.5f, 0, -4.5f}, {-35.5f, 0, 0}, {-35.5f, 0, 4.5f}, {-33.0f, 0, -3.0f}, {-33.0f, 0, 3.0f}, {-36.8f, 0, 7.0f} };

static std::vector<GeoItem> shoothouseManifest() {
    B b;
    auto& V = b.V;
    auto mk = [&](const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return b.mk(id, c, k, pos, yaw, dim, mat, col); };
    const float WH = 3.6f;

    // ---------------- ground tints (visual only) + perimeter
    { auto* q = mk("sh_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(110, 0.2f, 90), MAT_GROUND, V3(0.58f, 0.57f, 0.52f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("sh_lane_n", GC_FLOOR, GK_SLAB, V3(0, 0.012f, -18.85f), 0, V3(76, 0.1f, 18.6f), MAT_CONCRETE, V3(0.70f, 0.60f, 0.50f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("sh_lane_c", GC_FLOOR, GK_SLAB, V3(0, 0.016f, 0), 0, V3(76, 0.1f, 18.6f), MAT_ASPHALT, V3(0.55f, 0.60f, 0.68f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("sh_lane_s", GC_FLOOR, GK_SLAB, V3(0, 0.012f, 18.85f), 0, V3(76, 0.1f, 18.6f), MAT_GROUND, V3(0.62f, 0.58f, 0.44f)); q->flags = GF_VISUAL_ONLY; }
    mk("sh_wall_n", GC_WALL, GK_WALL, V3(0, 0, -28.4f), 0, V3(78.8f, WH, 0.8f), MAT_CONCRETE, cConcD);
    mk("sh_wall_s", GC_WALL, GK_WALL, V3(0, 0, 28.4f), 0, V3(78.8f, WH, 0.8f), MAT_CONCRETE, cConcD);
    mk("sh_wall_w", GC_WALL, GK_WALL, V3(-38.4f, 0, 0), 90, V3(56, WH, 0.8f), MAT_CONCRETE, cConcD);
    mk("sh_wall_e", GC_WALL, GK_WALL, V3(38.4f, 0, 0), 90, V3(56, WH, 0.8f), MAT_CONCRETE, cConcD);
    // centre: the wreck hull is the unique item (blocks the spawn-to-spawn line)
    mk("sh_wreck", GC_COVER, GK_FUSELAGE, V3(0, 0, 0), 90, V3(12, 2.8f, 2.8f), MAT_METAL, V3(0.40f, 0.46f, 0.55f))->notes = "centre wreck hull, 12 m along z, solid tight boxes";
    mk("sh_crusher", GC_COVER, GK_BOX, V3(0, 0, 19.5f), 0, V3(7, 2.4f, 4.5f), MAT_METAL, cRust)->notes = "scrap crusher block, centre of the south lane";
    { auto* g = mk("sh_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 8.2f), 0, V3(4.5f, 2, 4.5f), MAT_WHITE, V3(1, 1, 1)); g->flags = 0; }
    { auto* g = mk("sh_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.2f, 0), 0, V3(130, 5.0f, 110), MAT_WHITE, V3(1, 0, 0)); g->flags = 0; g->notes = "out-of-bounds floor under the whole yard"; }

    // office 16 x 7, two floors; ground-floor openings
    {
        auto* g = mk("sh_office", GC_WALL, GK_HOUSE, V3(0, 0, -23), 0, V3(16, 3.4f, 7), MAT_CONCRETE, V3(0.84f, 0.74f, 0.58f));
        g->ops = { { 7, 9, 0, 2.3f, 1 }, { 2.4f, 4.2f, 0.9f, 2.2f, 1 }, { 11.8f, 13.6f, 0.9f, 2.2f, 1 },       // south: door + two sill windows
                   { 3, 5, 0, 2.3f, 0 }, { 11, 13, 0, 2.3f, 0 }, { 7, 9, 0.9f, 2.2f, 0 },                     // north: two alley doors + window
                   { 2.1f, 3.9f, 0, 2.3f, 2 }, { 2.1f, 3.9f, 0, 2.3f, 3 } };                                     // end doors
        g->notes = "footprint x -8..8, z -26.5..-19.5; ground height 3.4";
    }
    mk("sh_office_door_s", GC_DOOR, GK_DOOR, V3(0, 0, -19.5f), 0, V3(2, 2.3f, 0.4f), MAT_METAL, cSteel);

    // ---------------- west half (mirrored to the east afterwards)
    size_t h0 = V.size();
    // dividers z = -9.5 / 9.5 (x -38..-2): pen exit gap, two cross-link gaps
    for (int s = -1; s <= 1; s += 2) {
        auto* g = mk(s < 0 ? "sh_div_n" : "sh_div_s", GC_WALL, GK_WALL, V3(-20, 0, 9.5f * s), 0, V3(36, 2.8f, 0.4f), MAT_CONCRETE, s < 0 ? cOrange : cOlive);
        g->ops = { s < 0 ? GeoOpening{ 4.8f, 6.8f, 0, 2.8f } : GeoOpening{ 0.7f, 2.7f, 0, 2.8f }, s < 0 ? GeoOpening{ 12.5f, 15.5f, 0, 2.8f } : GeoOpening{ 15.5f, 18.5f, 0, 2.8f }, { 25.5f, 28.5f, 0, 2.8f } };
        g->notes = "training wall: gates at x -33.2..-31.2 (north pen exit) / -37.3..-35.3 (south pen exit, offset so no sightline runs through the pen), north -25.5..-22.5 / south -22.5..-19.5 (offset: no straight z sightline through both lanes), -12.5..-9.5";
    }
    // gate pen east wall (x = -30): one door-width exit to the centre lane
    { auto* g = mk("sh_pen_e", GC_WALL, GK_WALL, V3(-30, 0, 0), 90, V3(19, WH, 0.4f), MAT_CONCRETE, cConc); g->ops = { { 8.3f, 10.7f, 0, 2.6f } }; }
    mk("sh_pen_baffle", GC_COVER, GK_JERSEY, V3(-27.4f, 0, 0), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc)->notes = "protects the centre exit, no straight line out of the pen";
    { auto* g = mk("sh_safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-34, 1.6f, 0), 0, V3(8, 3.2f, 18.6f), MAT_WHITE, V3(0, 1, 0)); g->flags = 0; }
    { auto* g = mk("sh_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-19, 1, -14.7f), 0, V3(4.5f, 2, 4.5f), MAT_WHITE, V3(1, 1, 1)); g->flags = 0; }

    // ---- north lane: containers + office
    mk("sh_n1", GC_COVER, GK_CONTAINER, V3(-24, 0, -26.8f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRust)->notes = "pocket north side, flush with the perimeter";
    mk("sh_n1_top", GC_COVER, GK_CONTAINER, V3(-24, 2.7f, -26.8f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cBlue)->notes = "stacked second container (landmark, not walkable)";
    mk("sh_n2", GC_COVER, GK_CONTAINER, V3(-24, 0, -20.2f), 0, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cGreen);
    mk("sh_n3", GC_COVER, GK_CONTAINER, V3(-31, 0, -14.6f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cTeal);
    mk("sh_n5", GC_COVER, GK_CONTAINER, V3(-14.6f, 0, -12.7f), 90, V3(6.1f, 2.6f, 2.44f), MAT_METAL, cRed)->notes = "flush with the divider, sightline break in front of the office";
    { auto* g = mk("sh_n_screen", GC_COVER, GK_WALL, V3(-9.5f, 0, -17.55f), 90, V3(3.7f, 2.4f, 0.16f), MAT_WOOD, cPly); g->notes = "plywood screen in front of the office"; }
    { auto* g = mk("sh_n_gate", GC_WALL, GK_WALL, V3(-9.5f, 0, -27.25f), 90, V3(1.5f, 2.4f, 0.16f), MAT_WOOD, cPly); g->notes = "alley gate: back alley reachable only through the office north doors"; }
    // observation block (catwalk end): solid training block 4 x 3.4 x 4, top y 3.4, ladder on the pocket side
    mk("sh_obs_block", GC_COVER, GK_BOX, V3(-18, 0, -23.5f), 0, V3(4, 3.4f, 4), MAT_CONCRETE, cOrangeD)->notes = "catwalk A end block, top y 3.4";
    mk("sh_office_door_w", GC_DOOR, GK_DOOR, V3(-8, 0, -23.5f), 90, V3(1.8f, 2.3f, 0.4f), MAT_METAL, cSteel);
    mk("sh_office_stairs_w", GC_STAIRS, GK_STAIRS, V3(-6.2f, 0, -23.5f), 0, V3(2.0f, 3.4f, 0.9f), MAT_CONCRETE, cConc)->notes = "12 risers, enters from the end door";

    // ---- south lane: junkyard
    {
        auto* g = mk("sh_shanty", GC_WALL, GK_HOUSE, V3(-17, 0, 19.5f), 0, V3(7, 2.6f, 6), MAT_WOOD, V3(0.64f, 0.50f, 0.34f));
        g->param = 1;
        g->ops = { { 0.9f, 2.4f, 0, 2.1f, 2 }, { 2.6f, 4.1f, 0, 2.1f, 3 }, { 2.0f, 3.6f, 1.0f, 2.0f, 0 }, { 3.6f, 5.2f, 1.0f, 2.0f, 1 } };
        g->notes = "footprint x -20.5..-13.5, z 16.5..22.5: 2 doors, 2 windows, roof";
    }
    mk("sh_s_screen1", GC_COVER, GK_WALL, V3(-9.5f, 0, 13.15f), 90, V3(6.9f, 2.4f, 0.2f), MAT_METAL, cRust)->notes = "corrugated screen flush with the south divider";
    mk("sh_s_screen2", GC_COVER, GK_WALL, V3(-23.5f, 0, 24.7f), 90, V3(6.6f, 2.4f, 0.2f), MAT_METAL, V3(0.46f, 0.50f, 0.42f))->notes = "screen flush with the perimeter wall";
    mk("sh_s_screen3", GC_COVER, GK_WALL, V3(-6.0f, 0, 25.0f), 90, V3(6.0f, 2.4f, 0.2f), MAT_METAL, V3(0.50f, 0.46f, 0.36f))->notes = "screen beside the crusher, flush with the perimeter wall";
    { auto* g = mk("sh_s_chain", GC_COVER, GK_CHAINLINK, V3(-34.05f, 0, 17), 0, V3(7.5f, 2.2f, 0.06f), MAT_METAL, cSteel); g->ops = { { 0.8f, 3.2f, 0, 2.2f } }; g->notes = "gate fence, 2.4 m gap"; }

    // ---- mid lane
    mk("sh_c_wall", GC_COVER, GK_WALL, V3(-11.1f, 0, 0), 0, V3(2.8f, 2.4f, 0.18f), MAT_WOOD, cPly)->notes = "breaks the z-axis sightline through the link-2 gates";
    mk("sh_c_part1", GC_COVER, GK_WALL, V3(-9, 0, 7.5f), 90, V3(3.6f, 2.4f, 0.18f), MAT_WOOD, cPly)->notes = "plywood training wall flush with the south divider";
    mk("sh_c_part2", GC_COVER, GK_WALL, V3(-9, 0, -7.5f), 90, V3(3.6f, 2.4f, 0.18f), MAT_WOOD, cPly);
    mk("sh_c_jersey1", GC_COVER, GK_JERSEY, V3(-6.5f, 0, -4.2f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("sh_c_jersey2", GC_COVER, GK_JERSEY, V3(-14.5f, 0, 4.4f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("sh_c_jersey3", GC_COVER, GK_JERSEY, V3(-20.5f, 0, -3.6f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, cConc);
    mk("sh_c_crates", GC_COVER, GK_CRATE, V3(-18.5f, 0, 5.2f), 15, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cPly);
    mk("sh_c_crates2", GC_COVER, GK_CRATE, V3(-12.2f, 0, -3.0f), -20, V3(1.2f, 1.2f, 1.2f), MAT_WOOD, cPly);
    { auto* g = mk("sh_c_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(-4.8f, 0, 7.4f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.6f, 0.55f, 0.4f)); g->param = 0; }
    mk("sh_c_frame1", GC_COVER, GK_WALL, V3(-22.5f, 0, 6.2f), 0, V3(2.4f, 2.0f, 0.12f), MAT_WOOD, V3(0.80f, 0.74f, 0.58f))->notes = "target frame board";
    mk("sh_c_frame2", GC_COVER, GK_WALL, V3(-16.0f, 0, -6.2f), 0, V3(2.4f, 2.0f, 0.12f), MAT_WOOD, V3(0.80f, 0.74f, 0.58f));
    { auto* g = mk("sh_c_line", GC_PROP, GK_SLAB, V3(-27.5f, 0.045f, -4), 0, V3(0.25f, 0.02f, 6), MAT_WHITE, cYellow); g->flags = GF_VISUAL_ONLY; g->notes = "painted line, no collider"; }
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_X, "_e");
    return V;
}

// ------------------------------------------------------------------------------------------------ build
void buildLevelShoothouse(Game& g) {
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x5B007Du;
    std::vector<GeoItem> items = shoothouseManifest();
    buildManifest(k, items);

    // ---------------- mirrored details: +1 west (ALPHA, design coordinates), -1 east (BRAVO, mirrored). yaw args are matTY yaws (x mirror: -e - pi)
    for (int s = 1; s >= -1; s -= 2) {
        auto X = [&](float x) { return s * x; };
        auto P = [&](float x, float y, float z) { return V3(s * x, y, z); };
        auto Y = [&](float e) { return s > 0 ? e : -e - PI_F; };
        const int fx = s > 0 ? 0 : 1;          // facing +x (west) / -x (east): axis index for poster / awning facing "towards the lane"
        const int fxIn = s > 0 ? 1 : 0;
        // ---- gate pen
        k.sandbagCluster(P(-35.6f, 0, -7.2f), Y(0.0f), 0);
        k.crateStack(P(-36.4f, 0, 8.3f), 1.0f, 0.3f, 2);
        k.awning(P(-29.8f, 0, 0), fx, 2.6f, 1.5f, 2.7f, s > 0 ? cBlue : V3(0.78f, 0.42f, 0.16f));
        k.poster(P(-29.77f, 2.3f, -5.0f), fx, 2.6f, 0.9f, s > 0 ? V3(0.25f, 0.45f, 0.95f) : V3(0.95f, 0.50f, 0.18f), 1.0f);       // team banner
        k.poster(P(-29.77f, 2.3f, 5.0f), fx, 2.6f, 0.9f, s > 0 ? V3(0.25f, 0.45f, 0.95f) : V3(0.95f, 0.50f, 0.18f), 1.0f);
        k.poster(P(-37.95f, 2.0f, 0), fxIn == 0 ? 1 : 0, 3.0f, 1.0f, cYellow * 0.9f, 1.0f);   // back wall lane arrows plate (inside the pen, facing the pen)
        // lane colour blocks on the dividers (north orange / centre blue / south olive), facing the lane they mark
        k.poster(P(-27.0f, 2.0f, -9.28f), 2, 3.0f, 0.7f, cOrange * 1.15f, 1.0f);
        k.poster(P(-27.0f, 2.0f, 9.28f), 3, 3.0f, 0.7f, cOlive * 1.15f, 1.0f);
        k.poster(P(-27.0f, 2.0f, -9.72f), 3, 3.0f, 0.7f, cOrange * 1.15f, 1.0f);
        k.poster(P(-27.0f, 2.0f, 9.72f), 2, 3.0f, 0.7f, cOlive * 1.15f, 1.0f);
        k.poster(P(-18.0f, 2.0f, -9.28f), 2, 2.2f, 0.7f, cBlueG * 1.2f, 1.0f);
        k.poster(P(-18.0f, 2.0f, 9.28f), 3, 2.2f, 0.7f, cBlueG * 1.2f, 1.0f);
        k.sign(P(-26.0f, 0, -2.0f), Y(0.0f), 1.9f, V3(0.9f, 0.7f, 0.1f), V3(0.1f, 0.1f, 0.1f));

        // ---- north lane
        k.sandbagCluster(P(-16.6f, 0, -17.6f), Y(0.0f), 1);
        k.barrelStack(P(-12.8f, 0, -26.6f), 3, 0.0f);
        k.crate(P(-11.0f, 0.55f, -21.0f), 1.1f, 0.2f, true);
        k.pallet(P(-28.6f, 0.0f, -12.4f), Y(0.4f));
        k.barrel(P(-29.2f, 0, -9.9f), 1, true);
        k.trashBin(P(-34.5f, 0, -12.0f));
        k.crate(P(-34.6f, 0.55f, -22.0f), 1.1f, 0.5f, true);
        k.crate(P(-33.2f, 0.55f, -21.9f), 1.1f, 0.1f, true);
        k.barrelStack(P(-36.0f, 0, -26.6f), 2, 0.0f);
        k.sign(P(-30.5f, 0, -23.0f), Y(0.0f), 1.9f, V3(0.12f, 0.35f, 0.7f), V3(1.0f, 1.0f, 1.0f));      // yard sign
        // office poster signage (plates on the south face, original names)
        k.poster(P(-4.6f, 2.8f, -19.32f), 2, 3.0f, 0.55f, V3(0.12f, 0.30f, 0.52f), 1.0f);
        k.poster(P(-4.6f, 2.8f, -19.30f), 2, 2.3f, 0.2f, cYellow, 1.0f);
        k.awning(P(-1.0f, 0, -19.3f), 2, 2.8f, 1.4f, 2.6f, V3(0.30f, 0.45f, 0.35f));
        // office upper floor (y 3.4): slab with the two stair holes, walls with sill windows, central divider, roof
        {
            if (s > 0) {
                k.slabWithHoles(MAT_CONCRETE, -7.85f, 7.85f, -26.35f, -19.65f, 3.4f, 0.3f, { Vec4(-6.3f, -24.55f, -1.1f, -22.45f), Vec4(1.1f, -24.55f, 6.3f, -22.45f) }, V3(0.70f, 0.66f, 0.58f), 2.4f);
                const V3 wc(0.84f, 0.74f, 0.58f);
                k.wall(MAT_CONCRETE, true, -19.5f, -8.15f, 8.15f, 0.3f, 3.4f, 6.4f, wc, { {-5.6f, -3.8f, 4.4f, 5.6f}, {-1.0f, 1.0f, 4.4f, 5.6f}, {3.8f, 5.6f, 4.4f, 5.6f} }, 2.4f, true, wc * 0.8f);
                k.wall(MAT_CONCRETE, true, -26.5f, -8.15f, 8.15f, 0.3f, 3.4f, 6.4f, wc, { {-5.6f, -3.8f, 4.4f, 5.6f}, {3.8f, 5.6f, 4.4f, 5.6f} }, 2.4f, true, wc * 0.8f);
                k.wall(MAT_CONCRETE, false, -8.0f, -26.35f, -19.65f, 0.3f, 3.4f, 6.4f, wc, { {-24.4f, -22.6f, 3.4f, 5.6f} }, 2.4f, true, wc * 0.8f);
                k.wall(MAT_CONCRETE, false, 8.0f, -26.35f, -19.65f, 0.3f, 3.4f, 6.4f, wc, { {-24.4f, -22.6f, 3.4f, 5.6f} }, 2.4f, true, wc * 0.8f);
                k.wall(MAT_CONCRETE, false, 0.0f, -26.35f, -19.65f, 0.25f, 3.4f, 6.4f, wc * 0.95f, { {-24.5f, -22.5f, 3.4f, 5.6f} }, 2.4f, false);
                k.box(MAT_CONCRETE, V3(0, 6.55f, -23.0f), V3(16.5f, 0.3f, 7.5f), V3(0.50f, 0.50f, 0.52f), true, 3.0f);                 // roof
            }
        }
        {   // stairwell guard rails on the upper floor (solid): the only way into the well is down the flight from its landing
            const V3 rc(0.78f, 0.62f, 0.14f);
            k.railing(P(-6.35f, 3.4f, -24.6f), P(-6.35f, 3.4f, -22.4f), 1.0f, rc, true);
            k.railing(P(-6.4f, 3.4f, -24.6f), P(-1.9f, 3.4f, -24.6f), 1.0f, rc, true);
            k.railing(P(-6.4f, 3.4f, -22.4f), P(-1.9f, 3.4f, -22.4f), 1.0f, rc, true);
        }
        // catwalk (deck y 3.4) from the office end door to the observation block, view panels, platform rails, ladder down into the pocket
        {
            k.catwalk(P(-8.2f, 3.4f, -23.5f), P(-16.0f, 3.4f, -23.5f), 1.8f, V3(0.42f, 0.44f, 0.46f), true, true);
            k.wall(MAT_WOOD, true, -22.62f, s > 0 ? -14.6f : 11.6f, s > 0 ? -11.6f : 14.6f, 0.12f, 3.4f, 5.7f, cPly, {}, 2.4f, false);     // catwalk view panel (south side)
            k.railing(P(-20.0f, 3.4f, -25.4f), P(-16.0f, 3.4f, -25.4f), 1.05f, V3(0.78f, 0.62f, 0.14f), true);
            k.railing(P(-20.0f, 3.4f, -21.6f), P(-16.0f, 3.4f, -21.6f), 1.05f, V3(0.78f, 0.62f, 0.14f), true);
            k.railing(P(-19.9f, 3.4f, -25.4f), P(-19.9f, 3.4f, -24.2f), 1.05f, V3(0.78f, 0.62f, 0.14f), true);
            k.railing(P(-19.9f, 3.4f, -22.8f), P(-19.9f, 3.4f, -21.6f), 1.05f, V3(0.78f, 0.62f, 0.14f), true);
            k.wall(MAT_WOOD, true, -21.7f, s > 0 ? -19.4f : 17.4f, s > 0 ? -17.4f : 19.4f, 0.14f, 3.4f, 5.6f, cPly, {}, 2.4f, false);      // platform south view panel
            k.ladderVisual(P(-20.0f, 0, -23.5f), 3.4f, s > 0 ? 1 : 0);
            g.trav.addLadder(P(-20.0f, 0, -23.5f), 3.4f, s > 0 ? 0 : 1, 0.9f, 0.4f);
        }
        // ---- south lane (junkyard)
        k.car(P(-27.5f, 0, 20.0f), Y(0.0f), V3(0.52f, 0.36f, 0.22f), true, 4);        // truck wreck (cab +z)
        k.car(P(-31.0f, 0, 12.8f), Y(0.45f), V3(0.50f, 0.18f, 0.16f), true, 0);
        k.car(P(-15.0f, 0, 12.6f), Y(1.5f), V3(0.35f, 0.38f, 0.30f), true, 3);
        k.tireStack(P(-23.5f, 0, 13.2f), 3);
        k.tireStack(P(-16.5f, 0, 24.8f), 4);
        k.tireStack(P(-34.5f, 0, 22.0f), 2);
        k.crateStack(P(-12.0f, 0, 26.2f), 1.1f, 0.2f, 2);
        k.pallet(P(-21.8f, 0, 21.5f), Y(0.3f));
        k.pallet(P(-21.0f, 0, 22.6f), Y(1.2f));
        k.barrel(P(-30.0f, 0, 27.0f), 2, true);
        k.drumLying(P(-18.5f, 0.0f, 12.0f), Y(0.7f), cRust);
        k.dumpster(P(-9.0f, 0.0f, 26.4f), Y(PI_F * 0.5f), V3(0.20f, 0.36f, 0.24f));
        k.tireStack(P(-5.5f, 0, 16.0f), 3);
        k.sign(P(-26.0f, 0, 11.0f), Y(0.0f), 1.9f, V3(0.4f, 0.5f, 0.15f), V3(1.0f, 1.0f, 1.0f));
        // sump alcove: dead-end between corrugated screens, partial jersey barrier, hazard stripes, instant-kill-free toxic sump
        k.wall(MAT_METAL, false, X(-36.6f), 23.2f, 27.9f, 0.2f, 0.0f, 2.2f, V3(0.46f, 0.50f, 0.42f), {}, 2.0f, false);
        k.wall(MAT_METAL, false, X(-30.6f), 23.2f, 27.9f, 0.2f, 0.0f, 2.2f, V3(0.46f, 0.50f, 0.42f), {}, 2.0f, false);
        k.jersey(P(-35.5f, 0, 23.1f), Y(PI_F * 0.5f), 2.6f);
        k.jersey(P(-32.0f, 0, 23.1f), Y(PI_F * 0.5f), 2.6f);
        k.plane(MAT_ASPHALT, P(-33.6f, 0, 25.6f), 5.4f, 4.4f, V3(0.10f, 0.16f, 0.06f), 3.0f, 0.03f);
        k.plane(MAT_WHITE, P(-33.6f, 0, 23.6f), 5.4f, 0.3f, cYellow, 1.0f, 0.045f);
        g.trav.addKillVolume(AABB{ V3(s > 0 ? -36.4f : 30.8f, -3.0f, 23.4f), V3(s > 0 ? -30.8f : 36.4f, 0.6f, 27.8f) }, 45.0f);
        k.poster(P(-33.6f, 1.8f, 27.8f), 3, 3.0f, 0.5f, cYellow, 1.0f);
        // yard lights (visual only, no real light in daylight)
        k.lampPost(P(-31.5f, 0, -9.0f), 5.0f, V3(1.3f, 1.25f, 1.1f), false);
        k.lampPost(P(-31.5f, 0, 9.0f), 5.0f, V3(1.3f, 1.25f, 1.1f), false);
        // landmarks outside the playable area (colliders sit beyond the bounds)
        k.tankV(P(-22.0f, 0, -33.5f), 3.0f, 12.0f, cOrange, false);
        k.tankV(P(-12.0f, 0, -34.0f), 2.2f, 9.0f, cOrangeD, false);
    }
    // centre details (single)
    k.crane(V3(0, 0, 32.5f), 0.0f, 16.0f, 17.0f, 9.0f, cYellow * 0.9f);
    k.sandbagCluster(V3(0, 0, 14.6f), 0.0f, 2);
    k.barrelStack(V3(-3.4f, 0, 22.8f), 2, 0.0f);
    k.barrelStack(V3(3.4f, 0, 22.8f), 2, 0.0f);
    k.tireStack(V3(-4.2f, 0, 19.5f), 2);
    k.tireStack(V3(4.2f, 0, 19.5f), 2);
    // central wreck dressing: cab + tail pieces (visual, tight: inside the hull boxes)
    k.poster(V3(-1.43f, 1.6f, 0), 1, 3.0f, 0.5f, V3(0.9f, 0.8f, 0.2f), 1.0f);
    k.poster(V3(1.43f, 1.6f, 0), 0, 3.0f, 0.5f, V3(0.9f, 0.8f, 0.2f), 1.0f);

    // out-of-bounds safety floor under the whole map
    g.trav.addSafetyFloor(-60, -60, 60, 60, -0.6f);

    k.finish(g.levelMeshes);
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    k.validate("shoothouse", g.playerSpawn, es, g.enemySpawnCount);
}

// ------------------------------------------------------------------------------------------------ MapDef + PvP rules
void shoothouseDefine(MapDef& d) {
    d.key = "shoothouse"; d.name = "THREE LANES YARD"; d.hidden = false;
    d.bounds = { -38, -28, 38, 28 };
    d.build = [](Game& g) { buildLevelShoothouse(g); };
    // bright, even training-yard daylight (light haze, mild grading)
    d.light = { Vec3(0.66f, 0.72f, 0.78f), 0.0050f, normalize(Vec3(-0.40f, 0.78f, 0.38f)), Vec3(1.22f, 1.17f, 1.07f), Vec3(0.34f, 0.35f, 0.37f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    for (int i = 0; i < 6; i++) { d.teamA.push_back(kTeamA[i]); d.teamB.push_back(V3(-kTeamA[i].x, 0, kTeamA[i].z)); }
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2];
    d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // FFA / survival-enemy candidates: lane ends and mid-lane pockets, mirrored
    const V3 w[6] = { {-35.5f, 0, -16.5f}, {-33.5f, 0, -25.0f}, {-19.0f, 0, -5.5f}, {-22.0f, 0, 2.6f}, {-35.5f, 0, 14.8f}, {-34.5f, 0, 20.3f} };
    for (int i = 0; i < 6; i++) d.ffaSpawns.push_back(w[i]);
    for (int i = 0; i < 6; i++) d.ffaSpawns.push_back(V3(-w[i].x, 0, w[i].z));
    d.domPoints = { V3(-19.0f, 0, -14.7f), V3(0.0f, 0, 8.2f), V3(19.0f, 0, -14.7f) };
    d.meta = { "amb_yard_wind_distant_drill", "thumb_shoothouse", "Three-lane training yard: containers and office, centre wreck, junkyard.", "medium|vertical|day" };

    PvpRules r;
    r.modeMask = 7;
    for (int i = 0; i < 6; i++) {
        r.team[0].push_back({ d.teamA[i], -PI_F * 0.5f });
        r.team[1].push_back({ d.teamB[i], PI_F * 0.5f });
    }
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, p.x < 0 ? -PI_F * 0.5f : PI_F * 0.5f });
    r.fallback = { { V3(-36.5f, 0, -14.0f), -PI_F * 0.5f }, { V3(36.5f, 0, 14.0f), PI_F * 0.5f }, { V3(-36.5f, 0, 13.0f), -PI_F * 0.5f }, { V3(36.5f, 0, -14.0f), PI_F * 0.5f } };
    for (int i = 0; i < 3; i++) { PvpPoint p; p.pos = d.domPoints[i]; p.radius = 4.5f; p.name = (char)('A' + i); r.points.push_back(p); }
    pvpRegisterRules(d.id, r);
}
