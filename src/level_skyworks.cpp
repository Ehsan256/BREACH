// GIRDERLINE (key "skyworks") - 104 x 80 m fictional high-rise construction site, for TDM / FFA / Domination and co-op.
// Layout reference: COD-inspired structure only ("Skyworks" original map #5 of the PvP map pack: diagonal spawns, concrete core with two
// floors, scaffold link, crane base, site office, loading corridor). Original geometry, names, materials and signage; every dimension is a
// BREACH estimate scaled to our 1.8 m player / 0.3 m stair riser, nothing is copied from any game file.
//
// Plan (x east, z south, y up; playable x in [-52, 52], z in [-40, 40]). The COLLISION is exactly point-symmetric (rotation by 180 degrees
// about the origin), so both teams have identical travel times; the dressing (colours, crane vs hoist mast, signs) differs.
//   * SW compound (team ALPHA)  x -52..-34, z 18..40: site office (2 exits, interior route), cabins, hoarding walls with two offset gates
//     plus a covered exit to the west lane; NE compound (team BRAVO) is the 180 degree copy: material staging yard.
//   * west lane  : NW stack yard x -52..-30, z -40..16: materials shed, loading dock (0.9 m, stairs), stacks, crane base at (-22,-26)
//     east lane  : SE copy (loading corridor, loading platform, hoist tower base)
//   * north / south strips (z -40..-28 / 28..40): chicanes of containers and formwork walls (nothing runs the full width)
//   * central yard around the core: concrete forms, jersey barriers, pallet islands, a truck, sandbags
//   * concrete core x -12..12, z -9..9: open columned podium (ground floor, 4 sides open), two exterior concrete stairs (12 risers, landing)
//     to the upper floor y 3.6 with partial walls, waist-high edge barriers, an unfinished lift shaft (kill volume) per half
//   * scaffold link: core upper floor -> material plinth roof (y 3.6) 6.9 m, 1.6 m wide, ladder down on the plinth's outer face (ground counter)
//   * domination: A (-27,21.5) beside the site office gate, B (0,0) core podium, C (27,-21.5)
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

namespace {
typedef Vec3 V3;
// palette: raw concrete, plywood hoarding, safety yellow / orange, steel, container colours (one shared texture, vertex-colour variation)
const V3 conc(0.64f, 0.64f, 0.62f), concD(0.50f, 0.51f, 0.52f), raw(0.70f, 0.68f, 0.64f), ply(0.72f, 0.60f, 0.40f), plyD(0.62f, 0.50f, 0.32f),
         yel(0.88f, 0.70f, 0.10f), ora(0.86f, 0.42f, 0.12f), steel(0.42f, 0.46f, 0.50f), steelL(0.58f, 0.60f, 0.62f), cabW(0.80f, 0.80f, 0.76f),
         cabB(0.30f, 0.42f, 0.56f), cRed(0.58f, 0.22f, 0.18f), cBlue(0.22f, 0.36f, 0.52f), cGrn(0.24f, 0.42f, 0.32f), cOrg(0.70f, 0.42f, 0.18f),
         tarp(0.30f, 0.46f, 0.62f), rebar(0.44f, 0.30f, 0.22f), brick(0.62f, 0.34f, 0.26f), tim(0.74f, 0.58f, 0.36f), pipe(0.36f, 0.38f, 0.40f);
const float WH = 3.2f, FL = 3.6f;      // hoarding height, core upper floor top
const float DOORH = 2.3f;
struct AbsOp { int side; float a, b, y0, y1; };

struct B {
    std::vector<GeoItem> V;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        std::string nid = id; { int n = 0; for (auto& e : V) if (e.id == nid || e.id.rfind(nid + "#", 0) == 0) n++; if (n) nid += "#" + std::to_string(n); }
        GeoItem g; g.id = nid; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    GeoItem* wall(const char* id, float cx, float cz, bool alongX, float len, float h, float th, V3 col, std::vector<GeoOpening> ops = {}, float y0 = 0, int mat = MAT_CONCRETE, GeoCat cat = GC_WALL) {
        GeoItem* g = mk(id, cat, GK_WALL, V3(cx, y0, cz), alongX ? 0.0f : 90.0f, V3(len, h, th), mat, col);
        g->ops = ops; return g;
    }
    GeoItem* house(const char* id, float x0, float z0, float x1, float z1, float h, V3 col, std::vector<AbsOp> ops, bool roof) {
        GeoItem* g = mk(id, GC_WALL, GK_HOUSE, V3((x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f), 0, V3(x1 - x0, h, z1 - z0), MAT_CONCRETE, col);
        g->param = roof ? 1 : 0;
        for (auto& o : ops) { float base = o.side <= 1 ? x0 : z0; g->ops.push_back({ o.a - base, o.b - base, o.y0, o.y1, o.side }); }
        return g;
    }
    GeoItem* box(const char* id, GeoCat c, float x, float z, V3 dim, V3 col, int mat = MAT_CONCRETE, float yaw = 0, float y = 0) {
        return mk(id, c, GK_BOX, V3(x, y, z), yaw, dim, mat, col);
    }
    GeoItem* cont(const char* id, float x, float z, float yaw, V3 col) {       // 6.1 x 2.6 x 2.44 shipping container, base on the ground
        return mk(id, GC_COVER, GK_CONTAINER, V3(x, 0, z), yaw, V3(6.1f, 2.6f, 2.44f), MAT_METAL, col);
    }
    GeoItem* vis(const char* id, float x, float z, float sx, float sz, float y, int mat, V3 col, const char* note) {
        GeoItem* g = mk(id, GC_FLOOR, GK_SLAB, V3(x, y, z), 0, V3(sx, 0.05f, sz), mat, col); g->flags = GF_VISUAL_ONLY; g->notes = note; return g;
    }
    GeoItem* vol(const char* id, GeoKind k, V3 c, V3 dim) { GeoItem* g = mk(id, GC_VOLUME, k, c, 0, dim, MAT_WHITE, V3(1, 1, 1)); g->flags = 0; return g; }
};
}

// ---------------------------------------------------------------------------------------------------------------- manifest
std::vector<GeoItem> skyworksManifest() {
    B b; auto& V = b.V;
    // ---------------------------------------------------------------- ground and surface patches (visual only)
    { auto* g = b.mk("sk_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(124, 0.2f, 100), MAT_GROUND, V3(0.66f, 0.62f, 0.54f)); g->flags = GF_VISUAL_ONLY; g->notes = "dusty site ground (sk_construction_dust), no collider"; }
    b.vis("sk_asphalt_yard", 0, 0, 64, 40, 0.012f, MAT_ASPHALT, V3(0.46f, 0.46f, 0.48f), "site asphalt around the core (sk_site_asphalt)");
    b.vis("sk_pad_sw", -43, 29, 18, 22, 0.014f, MAT_CONCRETE, V3(0.60f, 0.60f, 0.58f), "site office compound slab");
    b.vis("sk_pad_ne", 43, -29, 18, 22, 0.014f, MAT_CONCRETE, V3(0.58f, 0.58f, 0.56f), "material staging compound slab");
    b.vis("sk_gravel_w", -41, -12, 22, 56, 0.01f, MAT_SAND, V3(0.62f, 0.58f, 0.50f), "gravel stack yard, west lane");
    b.vis("sk_gravel_e", 41, 12, 22, 56, 0.01f, MAT_SAND, V3(0.60f, 0.56f, 0.48f), "gravel loading corridor, east lane");
    b.vis("sk_core_pad", 0, 0, 30, 24, 0.02f, MAT_CONCRETE, V3(0.66f, 0.66f, 0.64f), "core podium slab");
    b.vis("sk_stripe_n", 0, -13.5f, 30, 0.25f, 0.03f, MAT_WHITE, V3(1.2f, 0.95f, 0.2f), "safety stripe (sk_safety_stripe), must not collide");
    b.vis("sk_stripe_s", 0, 13.5f, 30, 0.25f, 0.03f, MAT_WHITE, V3(1.2f, 0.95f, 0.2f), "safety stripe");

    // ---------------------------------------------------------------- WEST HALF (x < 0). Mirrored by 180 degrees at the end.
    size_t q0 = V.size();
    // ---- SW site-office compound
    b.wall("sk_cmp_n", -43, 18, true, 18, WH, 0.3f, ply, { {5, 9, 0, 2.6f} }, 0, MAT_WOOD)->notes = "hoarding with the covered north exit (x -47..-43)";
    b.wall("sk_cmp_e", -34, 29, false, 22, WH, 0.3f, ply, { {2, 5.5f, 0, 2.6f}, {15, 19, 0, 2.6f} }, 0, MAT_WOOD)->notes = "east hoarding: gate 1 z 20..23.5 (to the yard), gate 2 z 33..37 (to the south strip)";
    b.wall("sk_cmp_screen", -45, 14.5f, true, 8, 2.8f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "screen outside the north exit: no straight shot out of the compound";
    b.box("sk_cabin_a", GC_COVER, -39, 21.5f, V3(2.5f, 2.6f, 6.0f), cabW, MAT_METAL)->notes = "portable cabin 3 m behind gate 1";
    b.box("sk_cabin_b", GC_COVER, -38.5f, 35.5f, V3(2.5f, 2.6f, 6.0f), cabB, MAT_METAL)->notes = "portable cabin behind gate 2";
    b.house("sk_office", -49.5f, 27, -42, 37, 3.0f, cabW,
            { {0, -48.3f, -46.5f, 0, DOORH}, {0, -44.6f, -43.2f, 1.0f, 2.2f}, {1, -48.6f, -47.2f, 1.0f, 2.2f}, {1, -45.0f, -43.6f, 1.0f, 2.2f},
              {2, 30.0f, 31.8f, 1.0f, 2.2f}, {3, 30.5f, 32.5f, 0, DOORH}, {3, 34.0f, 35.6f, 1.0f, 2.2f} }, true)->notes = "site office: north door + east door, 1.0 m sills";
    b.wall("sk_office_part", -45.2f, 32, false, 9.7f, 3.0f, 0.2f, cabW * 0.92f, { {3.2f, 5.2f, 0, DOORH} })->notes = "interior partition with a doorway: short interior route, two exits";
    b.box("sk_office_desk", GC_COVER, -47.8f, 34.6f, V3(1.9f, 0.95f, 0.8f), tim, MAT_WOOD);
    b.box("sk_office_files", GC_COVER, -43.4f, 29.2f, V3(1.0f, 1.8f, 0.5f), steel, MAT_METAL);
    b.box("sk_office_table", GC_COVER, -43.6f, 34.4f, V3(1.6f, 0.9f, 1.0f), tim, MAT_WOOD);
    { auto* g = b.mk("sk_pickup", GC_COVER, GK_CAR, V3(-47.5f, 0, 24.8f), 90, V3(4.9f, 1.6f, 1.95f), MAT_METAL, V3(0.88f, 0.84f, 0.70f)); g->param = 1; g->notes = "site pickup, low cover"; }
    b.box("sk_toilets", GC_COVER, -51.0f, 21.0f, V3(1.2f, 2.3f, 3.6f), cGrn, MAT_METAL)->notes = "portable toilet row";
    b.mk("sk_sand_cmp", GC_COVER, GK_SANDBAG_CLUSTER, V3(-36.5f, 0, 28.5f), 0, V3(3, 1, 3), MAT_WHITE, V3(0.62f, 0.56f, 0.42f))->param = 0;
    b.mk("sk_cmp_barrel", GC_PROP, GK_BARREL, V3(-41.0f, 0, 25.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, ora)->param = 1;

    // ---- west lane: stack yard (NW)
    b.mk("sk_shed_roof", GC_COVER, GK_SLAB, V3(-43, 3.4f, -7), 0, V3(10.6f, 0.2f, 10.6f), MAT_METAL, steelL)->notes = "materials shed roof, y 3.2..3.4";
    for (float px : { -47.6f, -38.4f }) for (float pz : { -11.6f, -7.0f, -2.4f }) b.box("sk_shed_post", GC_PROP, px, pz, V3(0.4f, 3.2f, 0.4f), steel, MAT_METAL);
    b.box("sk_shed_rack", GC_COVER, -43, -7, V3(1.0f, 2.2f, 6.0f), tim * 0.9f, MAT_WOOD)->notes = "timber racking, passages 3.9 m wide each side";
    b.box("sk_shed_bricks", GC_COVER, -45.6f, -3.8f, V3(1.4f, 1.4f, 1.2f), brick, MAT_CONCRETE);
    b.mk("sk_dock", GC_FLOOR, GK_SLAB, V3(-44, 0.9f, -21.5f), 0, V3(8, 0.9f, 9), MAT_CONCRETE, concD)->notes = "loading dock / platform, top y 0.9";
    { auto* g = b.mk("sk_dock_stairs", GC_STAIRS, GK_STAIRS, V3(-44, 0, -15.74f), 270, V3(2.0f, 0.9f, 0.8f), MAT_CONCRETE, conc); g->notes = "3 risers of 0.30 m onto the dock from the south"; }
    b.mk("sk_dock_crates", GC_COVER, GK_CRATE, V3(-46.4f, 0.9f, -24.0f), 20, V3(1.3f, 1.3f, 1.3f), MAT_WOOD, tim)->notes = "stacked crates on the dock";
    b.box("sk_dock_lift", GC_COVER, -41.8f, -21.0f, V3(1.2f, 1.9f, 2.4f), yel, MAT_METAL)->notes = "forklift (box approximation, collider matches the bodywork)";
    b.box("sk_dock_wall", GC_COVER, -48.4f, -19.6f, V3(0.3f, 1.1f, 4.0f), conc, MAT_CONCRETE, 0, 0.9f)->notes = "low wall on the dock edge: cover while standing on the platform";
    b.wall("sk_form_nw", -35.5f, -30.5f, false, 6, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "formwork wall at the north end of the west lane";
    b.box("sk_timber_n", GC_COVER, -41.0f, -31.5f, V3(3.0f, 2.2f, 1.4f), tim, MAT_WOOD)->notes = "timber stack";
    b.box("sk_pipes_n", GC_COVER, -48.0f, -33.5f, V3(4.0f, 1.4f, 1.6f), pipe, MAT_METAL)->notes = "pipe stack (low)";
    b.cont("sk_cont_nw", -30.0f, -34.5f, 0, cRed)->notes = "container across the north strip";
    b.box("sk_ply_stack", GC_COVER, -38.0f, -20.0f, V3(2.4f, 1.6f, 1.2f), plyD, MAT_WOOD, 0)->notes = "plywood sheet stack";
    b.mk("sk_jersey_w1", GC_COVER, GK_JERSEY, V3(-33.0f, 0, -22.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    b.mk("sk_sand_w", GC_COVER, GK_SANDBAG_CLUSTER, V3(-35.5f, 0, -13.0f), 90, V3(3, 1, 3), MAT_WHITE, V3(0.62f, 0.56f, 0.42f))->param = 2;
    b.cont("sk_cont_w", -30.0f, -9.0f, 90, cBlue)->notes = "container along the lane edge";
    b.box("sk_pallets_w", GC_COVER, -34.0f, 2.0f, V3(1.4f, 1.6f, 1.4f), brick, MAT_CONCRETE);
    b.box("sk_skip_w", GC_COVER, -38.5f, 8.0f, V3(1.9f, 1.2f, 1.2f), rebar, MAT_METAL)->notes = "builder's skip";
    b.box("sk_rebar_w", GC_COVER, -45.0f, 5.0f, V3(4.0f, 0.9f, 1.0f), rebar, MAT_METAL, 90)->notes = "rebar bundles (sk_rebar), low";
    b.box("sk_blocks_w", GC_COVER, -49.0f, -1.0f, V3(1.6f, 1.5f, 1.6f), conc, MAT_CONCRETE);
    b.box("sk_tarp_w", GC_COVER, -49.0f, 11.0f, V3(2.2f, 1.8f, 1.8f), tarp, MAT_WOOD, 0)->notes = "tarped stock pile";
    b.mk("sk_jersey_w2", GC_COVER, GK_JERSEY, V3(-31.0f, 0, 2.0f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    b.mk("sk_barrel_w", GC_PROP, GK_BARREL, V3(-36.0f, 0, -26.0f), 0, V3(0.6f, 0.9f, 0.6f), MAT_METAL, ora)->param = 0;
    // crane base: hard cover only (the tower, jib and cables are visual and not traversable)
    b.box("sk_crane_base", GC_COVER, -22.0f, -26.0f, V3(5.0f, 1.6f, 5.0f), concD, MAT_CONCRETE)->notes = "crane ballast base: hard cover";
    b.box("sk_crane_mast", GC_COVER, -22.0f, -26.0f, V3(2.2f, 7.0f, 2.2f), steel, MAT_METAL, 0, 1.6f)->notes = "mast foot collider; tower above is visual";

    // ---- central yard, west half
    b.wall("sk_form_c1", -21.0f, -9.0f, false, 6, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "concrete forms: panel wall, breaks the yard's west-east lines";
    b.wall("sk_form_c2", -19.0f, 13.0f, true, 6, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER);
    b.box("sk_pallet_c1", GC_COVER, -17.0f, -17.0f, V3(2.0f, 1.4f, 1.4f), brick, MAT_CONCRETE, 0)->notes = "brick pallet island";
    b.mk("sk_jersey_c1", GC_COVER, GK_JERSEY, V3(-25.0f, 0, -3.0f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    b.mk("sk_jersey_c2", GC_COVER, GK_JERSEY, V3(-17.5f, 0, 5.0f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    b.box("sk_rebar_c", GC_COVER, -27.0f, -17.0f, V3(4.0f, 0.9f, 1.0f), rebar, MAT_METAL, 0)->notes = "rebar bundle, low";
    { auto* g = b.mk("sk_truck", GC_COVER, GK_CAR, V3(-24.0f, 0, 10.0f), 90, V3(7.6f, 2.5f, 2.5f), MAT_METAL, cOrg); g->param = 4; g->notes = "parked tipper truck, tall cover"; }
    b.mk("sk_sand_c", GC_COVER, GK_SANDBAG_CLUSTER, V3(-23.5f, 0, 17.0f), 180, V3(3, 1, 3), MAT_WHITE, V3(0.62f, 0.56f, 0.42f))->param = 1;
    b.mk("sk_crate_a", GC_COVER, GK_CRATE, V3(-29.5f, 0, 25.5f), 18, V3(1.4f, 1.4f, 1.4f), MAT_WOOD, tim);
    b.box("sk_mixer", GC_COVER, -28.0f, 14.0f, V3(2.0f, 1.8f, 2.0f), ora, MAT_METAL)->notes = "concrete mixer";
    b.wall("sk_brk_a", -22.5f, -14.0f, false, 5.5f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break: formwork panel, west-east rows z -17..-11";
    b.wall("sk_brk_b", -14.0f, -22.5f, false, 4.0f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break: hoarding return beside the crane";
    b.wall("sk_brk_c", -15.0f, 9.0f, false, 5.0f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break beside the podium";
    b.wall("sk_brk_d", -32.0f, 24.0f, true, 5.0f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break: screen beside gate 1";
    b.wall("sk_brk_e", -13.0f, -15.0f, true, 4.0f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break: north-south lines beside the podium";
    b.wall("sk_brk_f", -1.5f, -17.0f, true, 6.0f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "forecourt screen (with its mirror it covers x -4.5..4.5)";
    b.wall("sk_brk_g", -38.0f, 13.25f, false, 5.5f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "sightline break east of the compound north exit (rows z 10.5..16)";
    {   // site partition hoarding at x -17.8 with 3 m gates every ~10 m; each gate has a staggered screen 2.6 m behind it, so no west-east row is clear for more than ~36 m
        const float gz[] = { -35.0f, -25.0f, -15.0f, -4.5f, 6.0f, 16.0f, 26.0f, 35.5f };
        float z0 = -39.7f; int n = 0;
        for (int i = 0; i <= 8; i++) {
            float hw = i == 3 ? 0.95f : 1.5f;
            float z1 = i < 8 ? gz[i] - hw : 39.7f;
            if (z1 - z0 > 0.3f) { char id[32]; snprintf(id, sizeof id, "sk_part_%d", n++); b.wall(id, -17.8f, (z0 + z1) * 0.5f, false, z1 - z0, 2.6f, 0.3f, ply, {}, 0, MAT_WOOD, GC_COVER)->notes = "partition hoarding segment between gates"; }
            if (i < 8) {
                z0 = gz[i] + hw;
                if (i != 3) { char id[32]; snprintf(id, sizeof id, "sk_gscr_%d", i); b.wall(id, -15.2f, gz[i], false, 4.4f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER)->notes = "screen behind the gate"; }
            }
        }
    }
    b.box("sk_form_low", GC_COVER, -14.5f, -3.0f, V3(0.6f, 1.1f, 3.5f), plyD, MAT_WOOD)->notes = "low form panel beside the podium";

    // ---- south strip, west half: chicane of containers / forms, material plinth with a roof deck (scaffold link target)
    b.cont("sk_cont_s1", -30.0f, 36.5f, 90, cRed)->notes = "south-strip chicane, south side";
    b.cont("sk_cont_s2", -19.0f, 30.6f, 90, cGrn)->notes = "south-strip chicane, north side";
    b.wall("sk_form_s", -8.0f, 36.5f, false, 6.1f, 2.6f, 0.3f, plyD, {}, 0, MAT_WOOD, GC_COVER);
    b.box("sk_plinth", GC_WALL, -6.0f, 19.0f, V3(8, 3.6f, 6), raw, MAT_CONCRETE)->notes = "material plinth (storage block), roof deck y 3.6 reached by the scaffold link and by ladder";
    b.wall("sk_plinth_rail_n", -6.0f, 16.1f, true, 8, 1.3f, 0.2f, conc, { {3.1f, 4.9f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "edge barrier with the scaffold gap";
    b.wall("sk_plinth_rail_w", -9.9f, 19.0f, false, 6, 1.3f, 0.2f, conc, { {2.3f, 3.7f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "edge barrier with the ladder gap";
    b.wall("sk_plinth_rail_e", -2.1f, 19.0f, false, 6, 1.3f, 0.2f, conc, {}, FL, MAT_CONCRETE, GC_COVER);
    b.wall("sk_plinth_rail_s", -6.0f, 21.9f, true, 8, 1.3f, 0.2f, conc, {}, FL, MAT_CONCRETE, GC_COVER);
    b.box("sk_plinth_crate", GC_COVER, -4.0f, 19.8f, V3(1.3f, 1.3f, 1.3f), tim, MAT_WOOD, 25, FL)->notes = "roof cover";
    b.box("sk_plinth_vent", GC_COVER, -8.2f, 18.0f, V3(1.4f, 1.6f, 1.4f), steel, MAT_METAL, 0, FL)->notes = "roof hvac unit (sk_hvac_metal)";
    { auto* g = b.mk("sk_scaffold", GC_FLOOR, GK_SCAFFOLD, V3(-6.0f, FL, 12.65f), 90, V3(6.9f, 0.12f, 1.6f), MAT_METAL, yel); g->notes = "short scaffold walkway, 1.6 m wide, rails 1.0 m"; }
    b.box("sk_excav", GC_COVER, -14.0f, 32.5f, V3(2.6f, 2.5f, 4.4f), yel, MAT_METAL, 0)->notes = "parked excavator body";
    b.mk("sk_jersey_s", GC_COVER, GK_JERSEY, V3(-24.5f, 0, 25.5f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    b.box("sk_pallets_s", GC_COVER, -3.0f, 27.0f, V3(1.4f, 1.4f, 2.0f), brick, MAT_CONCRETE, 0);

    // ---- core, west half: slab pieces around the lift shaft hole (-5.7..-3.3, -5.7..-3.3), columns, stairs, partial walls
    b.mk("sk_up_n", GC_FLOOR, GK_SLAB, V3(-6.1f, FL, -7.45f), 0, V3(12.2f, 0.3f, 3.5f), MAT_CONCRETE, raw);
    b.mk("sk_up_s", GC_FLOOR, GK_SLAB, V3(-6.1f, FL, 2.95f), 0, V3(12.2f, 0.3f, 12.5f), MAT_CONCRETE, raw);
    b.mk("sk_up_w", GC_FLOOR, GK_SLAB, V3(-8.95f, FL, -4.5f), 0, V3(6.5f, 0.3f, 2.4f), MAT_CONCRETE, raw);
    b.mk("sk_up_e", GC_FLOOR, GK_SLAB, V3(-1.65f, FL, -4.5f), 0, V3(3.3f, 0.3f, 2.4f), MAT_CONCRETE, raw);
    for (float cx : { -11.65f, -4.4f }) for (float cz : { -8.65f, 8.65f }) { b.box("sk_col", GC_COVER, cx, cz, V3(0.7f, 3.3f, 0.7f), conc, MAT_CONCRETE); b.box("sk_colup", GC_PROP, cx, cz, V3(0.5f, 3.0f, 0.5f), concD, MAT_CONCRETE, 0, FL)->notes = "unfinished column stub with rebar"; }
    for (float cz : { -3.0f, 3.0f }) { b.box("sk_col", GC_COVER, -11.65f, cz, V3(0.7f, 3.3f, 0.7f), conc, MAT_CONCRETE); b.box("sk_colup", GC_PROP, -11.65f, cz, V3(0.5f, 3.0f, 0.5f), concD, MAT_CONCRETE, 0, FL); }
    b.box("sk_lift_block", GC_WALL, -4.5f, 4.5f, V3(3.0f, 3.3f, 3.0f), concD, MAT_CONCRETE)->notes = "services core (lift motor room), solid";
    b.wall("sk_shaft_n", -4.5f, -5.825f, true, 2.9f, 3.3f, 0.25f, concD)->notes = "sealed lift shaft below the upper-floor hole";
    b.wall("sk_shaft_s", -4.5f, -3.175f, true, 2.9f, 3.3f, 0.25f, concD);
    b.wall("sk_shaft_w", -5.825f, -4.5f, false, 2.4f, 3.3f, 0.25f, concD);
    b.wall("sk_shaft_e", -3.175f, -4.5f, false, 2.4f, 3.3f, 0.25f, concD);
    b.wall("sk_shaft_rail_n", -4.5f, -5.78f, true, 2.4f, 1.3f, 0.15f, yel, {}, FL, MAT_METAL, GC_COVER)->notes = "guard on three sides of the shaft hole, the south side is open (kill volume below)";
    b.wall("sk_shaft_rail_w", -5.78f, -4.5f, false, 2.4f, 1.3f, 0.15f, yel, {}, FL, MAT_METAL, GC_COVER);
    b.wall("sk_shaft_rail_e", -3.22f, -4.5f, false, 2.4f, 1.3f, 0.15f, yel, {}, FL, MAT_METAL, GC_COVER);
    b.wall("sk_shear_a", -7.5f, -0.75f, false, 3.5f, 3.3f, 0.3f, concD)->notes = "ground shear wall, staggered with its mirror: breaks the west-east line through the podium";
    b.wall("sk_shear_b", -9.7f, -6.3f, true, 3.6f, 3.3f, 0.3f, concD);
    { auto* g = b.mk("sk_stair_w", GC_STAIRS, GK_STAIRS, V3(-18.14f, 0, -4.5f), 0, V3(1.8f, FL, 1.2f), MAT_CONCRETE, conc); g->notes = "12 risers of 0.30 m, tread 0.42, ascends east, 1.2 m landing flush with the upper floor"; }
    b.wall("sk_up_wall1", -8.0f, -7.25f, false, 3.5f, 2.6f, 0.25f, raw, {}, FL, MAT_CONCRETE, GC_WALL)->notes = "partial wall, north-west nook";
    b.wall("sk_up_wall2", -10.15f, 2.4f, true, 3.5f, 2.6f, 0.25f, raw, {}, FL, MAT_CONCRETE, GC_WALL)->notes = "partial wall, west side";
    b.wall("sk_up_low", -4.25f, -1.0f, true, 3.5f, 1.1f, 0.25f, concD, {}, FL, MAT_CONCRETE, GC_COVER)->notes = "waist-high cover on the upper floor";
    b.box("sk_up_stub", GC_COVER, -2.0f, 6.0f, V3(1.2f, 2.6f, 1.2f), raw, MAT_CONCRETE, 0, FL)->notes = "stair-core stub";
    b.box("sk_up_pallet", GC_COVER, -9.0f, 6.5f, V3(1.4f, 1.2f, 1.4f), brick, MAT_CONCRETE, 0, FL);
    b.box("sk_pod_pallet", GC_COVER, -2.5f, -7.0f, V3(1.2f, 1.3f, 1.2f), tim, MAT_WOOD, 0)->notes = "pallet cover on the podium";
    b.mk("sk_pod_crates", GC_COVER, GK_CRATE, V3(-9.0f, 0, 5.5f), 20, V3(1.3f, 1.3f, 1.3f), MAT_WOOD, tim);
    // spawn-safe volume of the compound
    b.vol("sk_safe_a", GK_VOL_SAFE, V3(-43, 1.5f, 29), V3(18, 3, 22));
    b.vol("sk_dom_a", GK_VOL_DOM, V3(-25, 1, 20.5f), V3(8, 2, 8));
    b.vol("sk_kill_shaft", GK_VOL_KILL, V3(-4.5f, -23.5f, -4.5f), V3(2.4f, 53.0f, 2.4f))->notes = "lift shaft hole: anything below y 3.0 inside dies (FELL)";
    mirrorRange(V, q0, V.size(), ROT180, "_r");

    // ---------------------------------------------------------------- UNIQUE / CENTRE ITEMS
    b.wall("sk_per_s", 0, 40, true, 104.6f, WH, 0.6f, ply, {}, 0, MAT_WOOD)->notes = "perimeter hoarding";
    b.wall("sk_per_n", 0, -40, true, 104.6f, WH, 0.6f, ply, {}, 0, MAT_WOOD);
    b.wall("sk_per_w", -52, 0, false, 80.6f, WH, 0.6f, ply, {}, 0, MAT_WOOD);
    b.wall("sk_per_e", 52, 0, false, 80.6f, WH, 0.6f, ply, {}, 0, MAT_WOOD);
    // core upper-floor edge barriers (1.3 m), gaps at the two stairs and the two scaffold links
    b.wall("sk_edge_n", 0, -9.1f, true, 24.4f, 1.3f, 0.2f, conc, { {17.3f, 19.1f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "north edge barrier, scaffold gap x 5.1..6.9";
    b.wall("sk_edge_s", 0, 9.1f, true, 24.4f, 1.3f, 0.2f, conc, { {5.3f, 7.1f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "south edge barrier, scaffold gap x -6.9..-5.1";
    b.wall("sk_edge_w", -12.1f, 0, false, 18.4f, 1.3f, 0.2f, conc, { {3.8f, 5.6f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "west edge barrier, stair gap z -5.4..-3.6";
    b.wall("sk_edge_e", 12.1f, 0, false, 18.4f, 1.3f, 0.2f, conc, { {12.8f, 14.6f, 0, 1.3f} }, FL, MAT_CONCRETE, GC_COVER)->notes = "east edge barrier, stair gap z 3.6..5.4";
    b.vol("sk_dom_b", GK_VOL_DOM, V3(0, 1, 0), V3(6, 2, 6));
    b.vol("sk_kill_floor", GK_VOL_KILL, V3(0, -3.5f, 0), V3(130, 6, 110))->notes = "safety floor below the map";
    return V;
}

// ---------------------------------------------------------------------------------------------------------------- registration data
static std::vector<Vec3> rot180(const std::vector<Vec3>& a) { std::vector<Vec3> r; for (auto& p : a) r.push_back(Vec3(-p.x, p.y, -p.z)); return r; }

void skyworksFillDef(MapDef& d) {
    d.key = "skyworks"; d.name = "GIRDERLINE";
    d.bounds = { -52, -40, 52, 40 };
    // clear construction-site daylight: high sun, pale blue-grey dust haze
    d.light = { Vec3(0.66f, 0.72f, 0.78f), 0.0055f, normalize(Vec3(-0.34f, 0.80f, 0.30f)), Vec3(1.34f, 1.26f, 1.08f), Vec3(0.30f, 0.32f, 0.35f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    d.teamA = { {-50, 0, 21}, {-47.5f, 0, 22.5f}, {-45, 0, 20.5f}, {-42.5f, 0, 22.5f}, {-37, 0, 27}, {-36.5f, 0, 31}, {-45, 0, 38.3f} };
    d.teamB = rot180(d.teamA);
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1];
    d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // FFA / survival enemy candidates (first 12 are used by Game::enemySpawns): all four quarters, none in the compounds
    std::vector<Vec3> w = { {-45, 0, -8.5f}, {-40, 0, -35}, {-21, 0, -34}, {-22, 0, 4}, {-11, 0, 29}, {-32, 0, -13} };
    d.ffaSpawns = w; for (auto& p : rot180(w)) d.ffaSpawns.push_back(p);
    d.domPoints = { Vec3(-25, 0, 20.5f), Vec3(0, 0, 0), Vec3(25, 0, -20.5f) };
    d.meta = { "amb_skyworks_wind_crane_clank", "thumb_skyworks", "Construction site: concrete core, scaffold link, crane base.", "medium|vertical|day|industrial" };
}

void skyworksRegisterRules(int mapIndex) {
    MapDef tmp; skyworksFillDef(tmp);
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : tmp.teamA) { PvpSpawn s; s.pos = p; s.yaw = 0.0f; r.team[0].push_back(s); }
    for (auto& p : tmp.teamB) { PvpSpawn s; s.pos = p; s.yaw = 3.14159265f; r.team[1].push_back(s); }
    for (auto& p : tmp.ffaSpawns) { PvpSpawn s; s.pos = p; r.ffa.push_back(s); }
    // fallback tier: quiet corners well away from both compounds
    for (Vec3 p : { Vec3(-44, 0, -8.5f), Vec3(44, 0, 8.5f), Vec3(-8, 0, -33), Vec3(8, 0, 33), Vec3(-40, 0, -35), Vec3(40, 0, 35) }) { PvpSpawn s; s.pos = p; r.fallback.push_back(s); }
    char nm = 'A';
    for (auto& p : tmp.domPoints) { PvpPoint pt; pt.pos = p; pt.radius = 4.0f; pt.name = nm++; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 60; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(mapIndex, r);
}

// ---------------------------------------------------------------------------------------------------------------- build
int g_swTriangles = 0, g_swDrawCalls = 0;

static void towerCrane(LevelKit& k, V3 base, float h) {
    // lattice mast (visual): four chords, rings and diagonals; jib + counter-jib + counterweight + cab. Never collides.
    const float s = 1.0f;
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        k.tube(MAT_METAL, base + V3(sx * s, 1.6f, sz * s), base + V3(sx * s, h, sz * s), 0.09f, yel, false, 6);
    for (float y = 3.0f; y < h; y += 3.0f) {
        k.tube(MAT_METAL, base + V3(-s, y, -s), base + V3(s, y, -s), 0.04f, yel * 0.9f, false, 5);
        k.tube(MAT_METAL, base + V3(s, y, -s), base + V3(s, y, s), 0.04f, yel * 0.9f, false, 5);
        k.tube(MAT_METAL, base + V3(s, y, s), base + V3(-s, y, s), 0.04f, yel * 0.9f, false, 5);
        k.tube(MAT_METAL, base + V3(-s, y, s), base + V3(-s, y, -s), 0.04f, yel * 0.9f, false, 5);
        k.tube(MAT_METAL, base + V3(-s, y - 3.0f, -s), base + V3(s, y, -s), 0.03f, yel * 0.8f, false, 4);
        k.tube(MAT_METAL, base + V3(s, y - 3.0f, s), base + V3(-s, y, s), 0.03f, yel * 0.8f, false, 4);
    }
    k.boxM(MAT_METAL, Mat4::translation(base + V3(8.0f, h + 1.0f, 0)), V3(30.0f, 0.5f, 1.2f), yel, 1.5f);                // jib
    k.boxM(MAT_METAL, Mat4::translation(base + V3(-6.5f, h + 1.0f, 0)), V3(9.0f, 0.5f, 1.2f), yel, 1.5f);               // counter-jib
    k.boxM(MAT_METAL, Mat4::translation(base + V3(-9.0f, h + 0.1f, 0)), V3(2.6f, 1.8f, 1.6f), concD, 1.0f);              // counterweight
    k.boxM(MAT_METAL, Mat4::translation(base + V3(0, h + 0.5f, 0)), V3(2.0f, 2.0f, 2.0f), yel * 0.85f, 1.0f);            // slewing unit
    k.boxM(MAT_METAL, Mat4::translation(base + V3(1.2f, h - 1.0f, 1.4f)), V3(1.4f, 1.6f, 1.4f), ora, 1.0f);              // cab
    k.boxM(MAT_METAL, Mat4::translation(base + V3(0, h + 3.2f, 0)), V3(0.4f, 4.4f, 0.4f), yel, 1.0f);                    // tip
    k.tube(MAT_METAL, base + V3(0, h + 5.2f, 0), base + V3(22.0f, h + 1.2f, 0), 0.03f, steel, false, 4);
    k.tube(MAT_METAL, base + V3(0, h + 5.2f, 0), base + V3(-12.0f, h + 1.2f, 0), 0.03f, steel, false, 4);
    k.tube(MAT_METAL, base + V3(14.0f, h + 0.7f, 0), base + V3(14.0f, h - 9.0f, 0), 0.02f, V3(0.1f), false, 4);          // hook line
    k.boxM(MAT_METAL, Mat4::translation(base + V3(14.0f, h - 9.3f, 0)), V3(0.7f, 0.5f, 0.5f), ora, 1.0f);
}

static void hoistMast(LevelKit& k, V3 base, float h) {
    const float s = 0.9f;
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
        k.tube(MAT_METAL, base + V3(sx * s, 1.6f, sz * s), base + V3(sx * s, h, sz * s), 0.08f, steelL, false, 6);
    for (float y = 2.5f; y < h; y += 2.5f) {
        k.tube(MAT_METAL, base + V3(-s, y, -s), base + V3(s, y, s), 0.03f, steel, false, 4);
        k.tube(MAT_METAL, base + V3(s, y, -s), base + V3(-s, y, s), 0.03f, steel, false, 4);
    }
    k.boxM(MAT_METAL, Mat4::translation(base + V3(1.6f, 3.0f, 0)), V3(1.4f, 2.4f, 1.8f), ora, 1.0f);          // hoist car
    k.boxM(MAT_METAL, Mat4::translation(base + V3(0, h + 0.4f, 0)), V3(2.2f, 0.8f, 2.2f), steel, 1.0f);
}

static void dressing(LevelKit& k) {
    auto P = [&](float x, float y, float z, int axis, float w, float h, V3 c, float e = 1.0f) { k.poster(V3(x, y, z), axis, w, h, c, e); };
    const V3 hazA(1.2f, 0.95f, 0.15f), hazB(0.14f, 0.14f, 0.14f), whiteB(0.92f, 0.92f, 0.88f);
    // ---- perimeter hoarding boards (inside faces): GIRDERLINE banners and hazard bands, different colours west / east
    for (int i = 0; i < 6; i++) {
        float x = -45.0f + i * 18.0f;
        P(x, 2.25f, 39.68f, 3, 5.0f, 0.9f, i & 1 ? V3(0.16f, 0.30f, 0.52f) : V3(0.82f, 0.34f, 0.12f));       // south, faces -z
        P(x, 1.45f, 39.68f, 3, 5.0f, 0.12f, hazA); P(x, 1.25f, 39.68f, 3, 5.0f, 0.12f, hazB);
        P(-x, 2.25f, -39.68f, 2, 5.0f, 0.9f, i & 1 ? V3(0.20f, 0.46f, 0.34f) : V3(0.70f, 0.18f, 0.16f));     // north, faces +z
        P(-x, 1.45f, -39.68f, 2, 5.0f, 0.12f, hazA); P(-x, 1.25f, -39.68f, 2, 5.0f, 0.12f, hazB);
    }
    for (int i = 0; i < 4; i++) {
        float z = -28.0f + i * 18.0f;
        P(-51.68f, 2.25f, z, 0, 5.0f, 0.9f, i & 1 ? V3(0.82f, 0.34f, 0.12f) : V3(0.16f, 0.30f, 0.52f));     // west, faces +x
        P(51.68f, 2.25f, -z, 1, 5.0f, 0.9f, i & 1 ? V3(0.70f, 0.18f, 0.16f) : V3(0.20f, 0.46f, 0.34f));    // east, faces -x
    }
    // ---- compound gate signs: site-entrance boards over the north exit of each compound
    P(-45.0f, 2.8f, 18.18f, 3, 3.6f, 0.55f, hazA);  P(-45.0f, 2.8f, 17.82f, 2, 3.6f, 0.55f, V3(0.2f, 0.5f, 0.3f));
    P(45.0f, 2.8f, -18.18f, 2, 3.6f, 0.55f, hazA);  P(45.0f, 2.8f, -17.82f, 3, 3.6f, 0.55f, V3(0.7f, 0.3f, 0.2f));
    // office name board and door lamp stripe
    P(-45.75f, 2.55f, 26.83f, 2, 3.2f, 0.4f, V3(0.16f, 0.30f, 0.52f));
    // ---- core: hazard band along the podium slab edge, numbered bays (colour tiles), yellow stripes on the stairs' foot
    for (float x = -10.0f; x <= 10.0f; x += 4.0f) {
        P(x, 3.2f, 9.2f + 0.02f, 2 + 1, 2.4f, 0.18f, hazA); P(x, 3.2f, -9.2f - 0.02f, 2, 2.4f, 0.18f, hazA);
    }
    P(-12.25f, 3.2f, 0, 1, 12.0f, 0.18f, hazA); P(12.25f, 3.2f, 0, 0, 12.0f, 0.18f, hazA);
    // ---- tower crane (west lane) and hoist tower (east lane): base positions match the collider boxes
    towerCrane(k, V3(-22.0f, 1.6f, -26.0f), 34.0f);
    hoistMast(k, V3(22.0f, 1.6f, 26.0f), 22.0f);
    // ---- barrels, cable drums, cones (dressing; tight colliders from the kit)
    k.cableSpool(V3(-44.0f, 0, 7.0f)); k.cableSpool(V3(-26.5f, 0, 6.5f)); k.cableSpool(V3(-12.0f, 0, 24.5f));
    k.cableSpool(V3(44.0f, 0, -7.0f)); k.cableSpool(V3(26.5f, 0, -6.5f)); k.cableSpool(V3(12.0f, 0, -24.5f));
    k.barrel(V3(-44.8f, 0, 6.0f), 2, true); k.barrel(V3(-33.0f, 0, 36.0f), 1, true); k.barrel(V3(-12.4f, 0, 22.8f), 0, true);
    k.barrel(V3(44.8f, 0, -6.0f), 2, true); k.barrel(V3(33.0f, 0, -36.0f), 1, true); k.barrel(V3(12.4f, 0, -22.8f), 0, true);
    k.lampPost(V3(-36.5f, 0, 19.5f), 4.2f, V3(1.2f, 1.1f, 0.8f), false); k.lampPost(V3(36.5f, 0, -19.5f), 4.2f, V3(1.2f, 1.1f, 0.8f), false);
}

void skyworksBuild(Game& g) {
    std::vector<GeoItem> items = skyworksManifest();
    { std::vector<std::string> probs; int n = validateManifest(items, &probs); if (n) { for (auto& p : probs) logLine("[skyworks] manifest problem: %s", p.c_str()); } }
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x5C1A0u;
    g.trav.clear();
    buildManifest(k, items);
    dressing(k);
    // kill volumes recorded by the manifest (lift shaft holes); the big floor volume is the safety floor below
    for (const GeoVolume& v : geoVolumes())
        if (v.kind == GK_VOL_KILL && v.mn.y < -10.0f && v.mx.x - v.mn.x < 10.0f) g.trav.addKillVolume(AABB{ v.mn, v.mx }, 0.0f);
    // ladders: plinth west face (west) and its 180 degree copy (east); climber faces the wall
    g.trav.addLadder(V3(-10.15f, 0.0f, 19.0f), 3.6f, 0, 0.9f, 0.3f);
    g.trav.addLadder(V3(10.15f, 0.0f, -19.0f), 3.6f, 1, 0.9f, 0.3f);
    k.ladderVisual(V3(-10.10f, 0, 19.0f), 3.6f, 1);
    k.ladderVisual(V3(10.10f, 0, -19.0f), 3.6f, 0);
    g.trav.addSafetyFloor(-70.0f, -56.0f, 70.0f, 56.0f, -0.6f);
    k.finish(g.levelMeshes);
    int tris = 0, calls = 0; for (int i = 0; i < MAT_COUNT; i++) { tris += (int)k.mb[i].indices.size() / 3; if (!k.mb[i].indices.empty()) calls++; }
    g_swTriangles = tris; g_swDrawCalls = calls;
    logLine("[level skyworks] triangles=%d drawCalls=%d colliders=%d lamps=%d", tris, calls, (int)g.colliders.size(), (int)g.lamps.size());
}
