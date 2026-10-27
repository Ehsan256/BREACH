// SALT FLAT DERRICK (key "rust"): desert oil yard around a three-band steel tower.
// layout reference: COD "Rust" (structure only: central multi-level tower, ground ring, low flank structures, risky outer perimeter).
// All geometry, materials and names here are original. Dimensions are estimates scaled to the engine metre (player 1.8 m, riser 0.30).
//
// Coordinates: x east, y up, z south. Bounds x [-29,29], z [-26,26]. The yard is point-symmetric about the origin (ROT180), so ALPHA
// (west) and BRAVO (east) have identical travel times to every objective. The tower sits on the origin and is built by hand.
//   band 0  ground           y = 0.0
//   band 1  mid deck         y = 3.3   (11 risers of 0.30), 10 x 10 m
//   band 2  top deck         y = 6.6   (22 risers worth of height), 5.3 x 10 m on the west half of the tower
// (top deck is x -5..-0.1)
// Traversal: N/S ground stairs to the mid deck, mid->top stair, ladder from the ground to the top deck, ladder from the mid deck to
// the top deck, and a bridge + gantry + stair pair on the west and east sides of the mid deck.
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <algorithm>

struct RustStats { int cols = 0, manifestItems = 0; size_t verts = 0, indices = 0; int ladders = 0, kills = 0, stairFlights = 0; };
RustStats g_rustStats;

namespace {
const float MID = 3.3f, TOP = 6.6f;
const Vec3 STEEL(0.52f, 0.54f, 0.54f), STEELD(0.38f, 0.40f, 0.42f), RUSTC(0.60f, 0.34f, 0.21f), OXIDE(0.52f, 0.25f, 0.18f), YELLOW(0.86f, 0.68f, 0.12f),
           CONC(0.76f, 0.70f, 0.60f), TAN(0.80f, 0.69f, 0.50f), BLUE(0.28f, 0.40f, 0.52f), TEAL(0.30f, 0.46f, 0.42f), SHEET(0.62f, 0.45f, 0.31f),
           DECK(0.34f, 0.36f, 0.38f), SANDC(0.95f, 0.82f, 0.60f);

struct Port { float x, z; };

std::vector<GeoItem> g_items;

GeoItem* mk(const char* id, GeoCat c, GeoKind k, Vec3 pos, float yaw, Vec3 dim, int mat, Vec3 col) {
    GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
    g_items.push_back(g);
    return &g_items.back();
}
}

// ================================================================== west half (mirrored to the east with ROT180)
static std::vector<GeoItem> rustWestHalf() {
    g_items.clear();
    // ---- perimeter sheet-metal wall (walls sit 1 m outside the playable bounds)
    mk("wall_n", GC_WALL, GK_WALL, Vec3(0, 0, -26.4f), 0, Vec3(59.6f, 3.4f, 0.8f), MAT_METAL, SHEET)->notes = "north perimeter, mirrored to the south";
    mk("wall_w", GC_WALL, GK_WALL, Vec3(-29.4f, 0, 0), 90, Vec3(52.0f, 3.4f, 0.8f), MAT_METAL, SHEET)->notes = "west perimeter, mirrored to the east";

    // ---- ALPHA yard (west): pump house, containers, tank. Spawn area is x -28..-20, z -3..8.
    {
        auto* g = mk("pump_house", GC_WALL, GK_HOUSE, Vec3(-23.5f, 0, -7), 0, Vec3(7, 3.0f, 6), MAT_CONCRETE, CONC);
        g->param = 1;
        g->ops = { { 1.2f, 2.4f, 0, 2.2f, 3 }, { 4.4f, 5.6f, 0, 2.2f, 1 }, { 2.0f, 3.4f, 1.0f, 2.2f, 0 }, { 3.8f, 5.0f, 1.0f, 2.2f, 3 } };
        g->notes = "x -27..-20, z -10..-4: east door, south door, north window (sill 1.0), east window (sill 1.0), roofed";
    }
    mk("cont_w1", GC_COVER, GK_CONTAINER, Vec3(-26.5f, 0, 11.5f), 90, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, BLUE)->notes = "north-south, shields the spawn yard from the south-west corner";
    mk("cont_w2", GC_COVER, GK_CONTAINER, Vec3(-21.0f, 0, 14.5f), 0, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, OXIDE);
    mk("jersey_w1", GC_COVER, GK_JERSEY, Vec3(-21.5f, 0, 5.2f), 0, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, CONC)->notes = "spawn-yard exit cover";
    mk("jersey_w2", GC_COVER, GK_JERSEY, Vec3(-21.5f, 0, -1.0f), 90, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, CONC);
    mk("crate_w1", GC_COVER, GK_CRATE, Vec3(-27.0f, 0, 4.5f), 12, Vec3(1.3f, 1.3f, 1.3f), MAT_WOOD, TAN);

    // ---- north-west: containers breaking the north strip, outer perimeter route along z -23..-26
    mk("cont_n1", GC_COVER, GK_CONTAINER, Vec3(-23.0f, 0, -19.5f), 0, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, TEAL);
    mk("cont_n2", GC_COVER, GK_CONTAINER, Vec3(-14.0f, 0, -22.2f), 90, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, RUSTC)->notes = "pinches the outer north lane to a 1.5 m squeeze";
    mk("shed_n", GC_WALL, GK_HOUSE, Vec3(-14.5f, 0, -12.0f), 0, Vec3(5.0f, 2.8f, 4.0f), MAT_METAL, STEEL);
    g_items.back().param = 1;
    g_items.back().ops = { { 1.0f, 2.2f, 0, 2.1f, 1 }, { 1.4f, 2.8f, 0, 2.1f, 2 }, { 0.3f, 1.0f, 1.0f, 2.0f, 3 } };
    g_items.back().notes = "equipment shed x -17..-12, z -14..-10: south door, west door, east window";
    mk("fence_n", GC_COVER, GK_CHAINLINK, Vec3(-25.0f, 0, -14.0f), 0, Vec3(8.0f, 2.2f, 0.06f), MAT_METAL, STEEL)->ops = { { 3.0f, 5.0f, 0, 2.2f } };
    mk("jersey_n1", GC_COVER, GK_JERSEY, Vec3(-8.5f, 0, -14.5f), 90, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, CONC);
    mk("sand_n1", GC_COVER, GK_SANDBAG_CLUSTER, Vec3(-8.0f, 0, -9.0f), 180, Vec3(3, 1, 3), MAT_WHITE, Vec3(0.66f, 0.58f, 0.40f))->param = 0;
    mk("cabinet_n1", GC_COVER, GK_BOX, Vec3(-19.0f, 0, -17.0f), 0, Vec3(3.0f, 2.4f, 1.4f), MAT_METAL, BLUE)->notes = "tall cover on the north lane";
    mk("crate_n1", GC_COVER, GK_CRATE, Vec3(-19.5f, 0, -8.0f), -20, Vec3(1.2f, 1.2f, 1.2f), MAT_WOOD, TAN);

    // ---- south-west: low walls and a second shed, wellhead area, re-entry toward the centre
    mk("wall_s1", GC_COVER, GK_WALL, Vec3(-12.0f, 0, 17.5f), 0, Vec3(6.0f, 2.6f, 0.4f), MAT_CONCRETE, CONC)->notes = "block wall, blocks eye-level lines";
    mk("shed_s", GC_WALL, GK_HOUSE, Vec3(-9.5f, 0, 21.5f), 0, Vec3(5.0f, 2.8f, 4.0f), MAT_METAL, BLUE);
    g_items.back().param = 1;
    g_items.back().ops = { { 1.2f, 2.4f, 0, 2.1f, 0 }, { 1.0f, 2.2f, 0, 2.1f, 2 }, { 2.4f, 3.8f, 1.0f, 2.0f, 1 } };
    g_items.back().notes = "shed x -12..-7, z 19.5..23.5: north door, west door, south window";
    mk("cabinet_s1", GC_COVER, GK_BOX, Vec3(-17.5f, 0, 10.0f), 0, Vec3(1.4f, 2.4f, 3.0f), MAT_METAL, TEAL)->notes = "switchgear cabinet, tall hard cover";
    mk("sand_s1", GC_COVER, GK_SANDBAG_CLUSTER, Vec3(-8.0f, 0, 10.5f), 0, Vec3(3, 1, 3), MAT_WHITE, Vec3(0.66f, 0.58f, 0.40f))->param = 1;
    mk("gen_s1", GC_COVER, GK_BOX, Vec3(-6.0f, 0, 17.0f), 0, Vec3(2.2f, 2.2f, 1.6f), MAT_METAL, OXIDE)->notes = "generator housing";
    mk("crate_s1", GC_COVER, GK_CRATE, Vec3(-15.0f, 0, 22.5f), 30, Vec3(1.2f, 1.2f, 1.2f), MAT_WOOD, TAN);
    mk("fence_s", GC_COVER, GK_FENCE, Vec3(-24.5f, 0, 20.0f), 0, Vec3(9.0f, 1.8f, 0.1f), MAT_METAL, STEEL)->ops = { { 4.0f, 6.0f, 0, 1.8f } };

    // ---- inner ring chicanes around the tower
    mk("ring_j1", GC_COVER, GK_JERSEY, Vec3(-8.6f, 0, -4.6f), 90, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, CONC);
    mk("ring_j2", GC_COVER, GK_JERSEY, Vec3(-8.6f, 0, 4.6f), 90, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, CONC);
    mk("skid_s", GC_COVER, GK_BOX, Vec3(-2.5f, 0, 12.8f), 0, Vec3(4.0f, 2.4f, 1.5f), MAT_METAL, BLUE)->notes = "pump skid, breaks the south-lane line (ROT180 twin in the north lane)";
    mk("cabinet_n2", GC_COVER, GK_BOX, Vec3(-5.0f, 0, -15.5f), 0, Vec3(1.4f, 2.4f, 3.0f), MAT_METAL, RUSTC)->notes = "breaks the z=-15 lane";
    mk("stack_s", GC_COVER, GK_BOX, Vec3(-4.5f, 0, 24.3f), 0, Vec3(2.4f, 2.4f, 1.6f), MAT_WOOD, TAN)->notes = "stacked crate bundle on the outer south lane (ROT180 twin on the north lane)";
    mk("ring_blk", GC_COVER, GK_BOX, Vec3(-6.5f, 0, 8.0f), 0, Vec3(1.6f, 1.2f, 1.6f), MAT_CONCRETE, CONC)->notes = "low concrete block";
    return g_items;
}

std::vector<GeoItem> rustManifest() {
    std::vector<GeoItem> V = rustWestHalf();
    size_t n = V.size();
    mirrorRange(V, 0, n, ROT180, "_m");
    // ---- tower items (centre, hand placed, not mirrored)
    g_items.clear();
    const Vec3 st = STEEL;
    // ground pump room under the mid deck: x/z -4.3..4.3, doors on all four sides (W/E 1.8 m, N/S 1.8 m), four windows (sill 1.0)
    {
        auto* g = mk("tower_room", GC_WALL, GK_HOUSE, Vec3(0, 0, 0), 0, Vec3(8.6f, 3.05f, 8.6f), MAT_CONCRETE, TAN);
        g->ops = { { 3.4f, 5.2f, 0, 2.2f, 2 }, { 3.4f, 5.2f, 0, 2.2f, 3 }, { 3.4f, 5.2f, 0, 2.2f, 0 }, { 3.4f, 5.2f, 0, 2.2f, 1 },
                   { 0.7f, 2.1f, 1.0f, 2.2f, 0 }, { 6.5f, 7.9f, 1.0f, 2.2f, 0 }, { 0.7f, 2.1f, 1.0f, 2.2f, 1 }, { 6.5f, 7.9f, 1.0f, 2.2f, 1 } };
        g->notes = "pump room under the tower, ceiling = mid deck; 4 doors (1.8 m), 4 windows with sill 1.0";
    }
    // main ground stairs to the mid deck (north face / south face, rotated pair)
    { auto* g = mk("tower_stair_n", GC_STAIRS, GK_STAIRS, Vec3(-3.0f, 0, -10.82f), 90, Vec3(1.7f, MID, 1.2f), MAT_METAL, DECK); g->notes = "11 risers of 0.30, ends flush at the mid deck north edge"; }
    { auto* g = mk("tower_stair_s", GC_STAIRS, GK_STAIRS, Vec3(3.0f, 0, 10.82f), 270, Vec3(1.7f, MID, 1.2f), MAT_METAL, DECK); g->notes = "ROT180 twin of tower_stair_n"; }
    // mid -> top stair on the mid deck (east side, climbs toward -x onto the top deck)
    { auto* g = mk("tower_stair_top", GC_STAIRS, GK_STAIRS, Vec3(3.9f, MID, 3.2f), 180, Vec3(1.6f, TOP - MID, 1.2f), MAT_METAL, DECK); g->notes = "11 risers, lands on the top deck east edge"; }
    // bridge + gantry + gantry stair pairs (west: z +, east: ROT180)
    { auto* g = mk("gantry_stair_w", GC_STAIRS, GK_STAIRS, Vec3(-13.5f, 0, 10.5f), 270, Vec3(1.8f, MID, 1.2f), MAT_METAL, DECK); g->notes = "west gantry to ground, descends to the south"; }
    { auto* g = mk("gantry_stair_e", GC_STAIRS, GK_STAIRS, Vec3(13.5f, 0, -10.5f), 90, Vec3(1.8f, MID, 1.2f), MAT_METAL, DECK); g->notes = "east gantry to ground, ROT180 twin"; }
    // ladder visuals + ladder volumes (climbable data registered separately on Game::trav)
    { auto* g = mk("ladder_ground_top", GC_PROP, GK_LADDER, Vec3(-5.2f, 0, -2.5f), 180, Vec3(0.5f, TOP, 0.1f), MAT_METAL, YELLOW); g->flags = 0; g->notes = "ground to top deck, west face; climber stands west"; }
    { auto* g = mk("ladder_mid_top", GC_PROP, GK_LADDER, Vec3(-0.1f, MID, -2.5f), 0, Vec3(0.5f, TOP - MID, 0.1f), MAT_METAL, YELLOW); g->flags = 0; g->notes = "mid deck to top deck, climber stands east of the fascia"; }
    // volumes: capture B, fall hazards
    { auto* g = mk("dom_b", GC_VOLUME, GK_VOL_DOM, Vec3(0, 1, 0), 0, Vec3(6, 2, 6), MAT_WHITE, Vec3(1, 1, 1)); g->flags = 0; }
    { auto* g = mk("dom_a", GC_VOLUME, GK_VOL_DOM, Vec3(-12.5f, 1, 0), 0, Vec3(9, 2, 9), MAT_WHITE, Vec3(1, 1, 1)); g->flags = 0; }
    { auto* g = mk("dom_c", GC_VOLUME, GK_VOL_DOM, Vec3(12.5f, 1, 0), 0, Vec3(9, 2, 9), MAT_WHITE, Vec3(1, 1, 1)); g->flags = 0; }
    { auto* g = mk("sump_kill", GC_VOLUME, GK_VOL_KILL, Vec3(-1.3f, 0.15f, -17.0f), 0, Vec3(2.6f, 0.9f, 2.6f), MAT_WHITE, Vec3(1, 0, 0)); g->flags = 0; g->notes = "flare pit: low rim blocks walking in, instant kill"; }
    { auto* g = mk("sump_kill_m", GC_VOLUME, GK_VOL_KILL, Vec3(1.3f, 0.15f, 17.0f), 0, Vec3(2.6f, 0.9f, 2.6f), MAT_WHITE, Vec3(1, 0, 0)); g->flags = 0; g->notes = "ROT180 twin"; }
    for (auto& it : g_items) V.push_back(it);
    return V;
}

// ================================================================== direct kit scenery, tower deck, props
namespace {
Vec3 PM(float s, float x, float y, float z) { return Vec3(s * x, y, s * z); }
const float PI_ = 3.14159265358979f;

void deckRail(LevelKit& k, Vec3 a, Vec3 b, Vec3 col) { k.railing(a, b, 1.05f, col, true); }

// rail along a straight edge at floor height y with gaps given as intervals [t0,t1] along (a->b) in metres
void railWithGaps(LevelKit& k, Vec3 a, Vec3 b, std::vector<std::pair<float, float>> gaps, Vec3 col) {
    Vec3 d = b - a; float L = std::sqrt(d.x * d.x + d.z * d.z);
    Vec3 u = d / L;
    std::sort(gaps.begin(), gaps.end());
    float cur = 0;
    for (auto& g : gaps) { if (g.first - cur > 0.1f) deckRail(k, a + u * cur, a + u * g.first, col); cur = g.second; }
    if (L - cur > 0.1f) deckRail(k, a + u * cur, b, col);
}

void pipeLow(LevelKit& k, Vec3 a, Vec3 b, float r, Vec3 col) {      // pipe on supports; collider = tight box around the pipe
    float yc = r + 0.18f;
    k.pipeRun(a + Vec3(0, yc, 0), b + Vec3(0, yc, 0), r, col, 3);
    Vec3 d = b - a; float L = std::sqrt(d.x * d.x + d.z * d.z); Vec3 u = d / L;
    int nsup = std::max(2, (int)(L / 2.5f) + 1);
    for (int i = 0; i < nsup; i++) {
        Vec3 p = a + u * (L * i / (nsup - 1));
        k.boxM(MAT_CONCRETE, Mat4::translation(p + Vec3(0, 0.1f, 0)), Vec3(0.5f, 0.2f, std::fabs(u.x) > 0.5f ? 0.9f : 0.5f), CONC * 0.9f, 1.0f);
    }
    Vec3 mn = minv(a, b) - Vec3(r, 0, r), mx = maxv(a, b) + Vec3(r, 2 * r + 0.18f, r);
    k.col.push_back({mn, mx});
}

// raised pipe bridge crossing a lane: players pass underneath (clearance 2.4 m); collider only on the pipe itself
void pipeOver(LevelKit& k, Vec3 a, Vec3 b, Vec3 col) {
    float y = 2.7f;
    k.pipeRun(a + Vec3(0, y, 0), b + Vec3(0, y, 0), 0.22f, col, 2);
    k.pipeRun(a + Vec3(0.5f, y - 0.1f, 0.5f), b + Vec3(0.5f, y - 0.1f, 0.5f), 0.16f, col * 0.85f, 2);
    Vec3 mn = minv(a, b) - Vec3(0.3f, 0, 0.3f), mx = maxv(a, b) + Vec3(0.75f, 0, 0.75f);
    k.col.push_back({Vec3(mn.x, y - 0.35f, mn.z), Vec3(mx.x, y + 0.3f, mx.z)});
    for (const Vec3& p : { a, b }) {
        k.cyl(MAT_METAL, Vec3(p.x, 0, p.z), 0.18f, y - 0.2f, STEELD, true, 8, 1.0f);
    }
}

void valveWheel(LevelKit& k, Vec3 c, int axis) {
    k.torus(MAT_METAL, matTY(c, axis ? PI_ * 0.5f : 0) * Mat4::rotationX(PI_ * 0.5f), 0.16f, 0.025f, RUSTC, 14, 6, 1.0f);
    k.tube(MAT_METAL, c - Vec3(0, 0.16f, 0), c + Vec3(0, 0.02f, 0), 0.025f, STEELD, false, 6);
}

// the tower
void buildTower(LevelKit& k) {
    const Vec3 deck = DECK, beam = STEEL, safety = YELLOW;
    // ---- legs (corner columns) and visual bracing
    for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
        k.box(MAT_METAL, Vec3(sx * 4.75f, TOP * 0.5f, sz * 4.75f), Vec3(0.5f, TOP, 0.5f), beam, true, 1.5f);
        k.boxM(MAT_METAL, Mat4::translation(Vec3(sx * 4.75f, 0.12f, sz * 4.75f)), Vec3(0.9f, 0.24f, 0.9f), CONC * 0.9f, 1.0f);        // footing
        k.boxM(MAT_WHITE, Mat4::translation(Vec3(sx * 4.75f, 0.9f, sz * 4.75f)), Vec3(0.52f, 0.5f, 0.52f), safety, 1.0f);              // safety band
    }
    for (int s = -1; s <= 1; s += 2) {
        k.tube(MAT_METAL, Vec3(-4.75f, 0.3f, s * 4.75f), Vec3(4.75f, 3.0f, s * 4.75f), 0.05f, STEELD, false, 6);
        k.tube(MAT_METAL, Vec3(4.75f, 0.3f, s * 4.75f), Vec3(-4.75f, 3.0f, s * 4.75f), 0.05f, STEELD, false, 6);
        k.tube(MAT_METAL, Vec3(s * 4.75f, 3.45f, -4.75f), Vec3(s * 4.75f, 6.3f, 4.75f), 0.05f, STEELD, false, 6);
        k.tube(MAT_METAL, Vec3(s * 4.75f, 3.45f, 4.75f), Vec3(s * 4.75f, 6.3f, -4.75f), 0.05f, STEELD, false, 6);
    }
    // ---- mid deck (grated look: dark steel with lighter edge beams)
    k.box(MAT_METAL, Vec3(0, MID - 0.125f, 0), Vec3(10.0f, 0.25f, 10.0f), deck, true, 0.8f);
    for (int s = -1; s <= 1; s += 2) {
        k.boxM(MAT_WHITE, Mat4::translation(Vec3(0, MID + 0.006f, s * 4.88f)), Vec3(10.0f, 0.012f, 0.22f), safety, 1.0f);
        k.boxM(MAT_WHITE, Mat4::translation(Vec3(s * 4.88f, MID + 0.006f, 0)), Vec3(0.22f, 0.012f, 10.0f), safety, 1.0f);
        k.boxM(MAT_METAL, Mat4::translation(Vec3(0, MID - 0.38f, s * 3.0f)), Vec3(10.0f, 0.26f, 0.14f), beam * 0.85f, 1.0f);       // underside I-beams
        k.boxM(MAT_METAL, Mat4::translation(Vec3(s * 3.0f, MID - 0.38f, 0)), Vec3(0.14f, 0.26f, 10.0f), beam * 0.85f, 1.0f);
    }
    // rails: N edge gap for the north stair (x -3.85..-2.15), S edge gap for the south stair (x 2.15..3.85); W gap for the bridge (z 1.6..3.4)
    railWithGaps(k, Vec3(-4.95f, MID, -4.95f), Vec3(4.95f, MID, -4.95f), { { 4.95f - 3.85f, 4.95f - 2.15f } }, safety * 0.9f);
    railWithGaps(k, Vec3(-4.95f, MID, 4.95f), Vec3(4.95f, MID, 4.95f), { { 4.95f + 2.15f, 4.95f + 3.85f } }, safety * 0.9f);
    railWithGaps(k, Vec3(-4.95f, MID, -4.95f), Vec3(-4.95f, MID, 4.95f), { { 4.95f + 1.6f, 4.95f + 3.4f } }, safety * 0.9f);
    railWithGaps(k, Vec3(4.95f, MID, -4.95f), Vec3(4.95f, MID, 4.95f), { { 4.95f - 3.4f, 4.95f - 1.6f } }, safety * 0.9f);
    // ---- mid-deck equipment
    k.box(MAT_METAL, Vec3(2.4f, MID + 0.9f, 0.0f), Vec3(1.7f, 1.8f, 1.5f), BLUE, true, 1.5f);                                      // compressor housing
    k.box(MAT_METAL, Vec3(-1.2f, MID + 0.95f, -3.9f), Vec3(1.3f, 1.9f, 0.8f), OXIDE, true, 1.5f);                                  // tool locker
    k.box(MAT_METAL, Vec3(-3.9f, MID + 0.55f, 1.2f), Vec3(0.8f, 1.1f, 1.8f), TEAL, true, 1.5f);                                    // valve manifold
    valveWheel(k, Vec3(-3.9f, MID + 1.2f, 1.2f), 0);
    k.crate(Vec3(1.8f, MID + 0.5f, -4.0f), 1.0f, 0.4f, true);
    k.poster(Vec3(-1.2f, MID + 1.4f, -3.49f), 2, 0.9f, 0.5f, YELLOW, 1.0f);
    // ---- fascia plates carrying the ladders (also solid cover)
    k.box(MAT_METAL, Vec3(-5.1f, TOP * 0.5f, -2.5f), Vec3(0.2f, TOP, 1.8f), STEELD, true, 1.5f);                                    // west: ground to top
    k.box(MAT_METAL, Vec3(-0.2f, (MID + TOP) * 0.5f, -2.5f), Vec3(0.2f, TOP - MID, 1.8f), STEELD, true, 1.5f);                      // top deck east face: mid to top
    // ---- top deck (x -5..0.3)
    k.box(MAT_METAL, Vec3(-2.65f, TOP - 0.125f, 0), Vec3(4.7f, 0.25f, 10.0f), deck * 1.05f, true, 0.8f);
    for (int s = -1; s <= 1; s += 2) k.boxM(MAT_WHITE, Mat4::translation(Vec3(-2.65f, TOP + 0.006f, s * 4.88f)), Vec3(4.7f, 0.012f, 0.22f), safety, 1.0f);
    // rails: west gap for the ladder (z -3.4..-1.6), east gap for the stair (z 2.4..4.0) and the east ladder (z -3.4..-1.6)
    railWithGaps(k, Vec3(-4.95f, TOP, -4.95f), Vec3(-0.35f, TOP, -4.95f), {}, safety * 0.9f);
    railWithGaps(k, Vec3(-4.95f, TOP, 4.95f), Vec3(-0.35f, TOP, 4.95f), {}, safety * 0.9f);
    railWithGaps(k, Vec3(-4.95f, TOP, -4.95f), Vec3(-4.95f, TOP, 4.95f), { { 4.95f - 3.4f, 4.95f - 1.6f } }, safety * 0.9f);
    railWithGaps(k, Vec3(-0.35f, TOP, -4.95f), Vec3(-0.35f, TOP, 4.95f), { { 4.95f - 3.4f, 4.95f - 1.7f }, { 4.95f + 2.3f, 4.95f + 4.1f } }, safety * 0.9f);
    // top-deck equipment: winch housing, pipe bench, derrick feet (the mast above them is a visual landmark)
    k.box(MAT_METAL, Vec3(-3.2f, TOP + 0.95f, 2.4f), Vec3(1.8f, 1.9f, 1.6f), OXIDE, true, 1.5f);
    k.box(MAT_METAL, Vec3(-1.9f, TOP + 0.5f, -3.4f), Vec3(2.4f, 1.0f, 0.7f), TEAL, true, 1.5f);
    k.box(MAT_METAL, Vec3(-4.2f, TOP + 0.6f, -4.0f), Vec3(1.0f, 1.2f, 1.0f), BLUE, true, 1.5f);
    for (int sx = 0; sx < 2; sx++) for (int sz = -1; sz <= 1; sz += 2) {
        float x = sx ? -1.0f : -4.2f; float z = sz * 4.4f;
        k.box(MAT_METAL, Vec3(x, TOP + 1.1f, z), Vec3(0.34f, 2.2f, 0.34f), STEELD, true, 1.0f);
        Vec3 apex(-2.65f, TOP + 10.0f, 0);
        k.tube(MAT_METAL, Vec3(x, TOP + 2.2f, z), apex, 0.07f, STEEL, false, 6);
    }
    for (float h = 3.0f; h < 9.0f; h += 2.0f) {          // derrick cross-ties
        float t = (h - 2.2f) / 7.8f, hw = 2.0f * (1.0f - t);
        float zz = 4.4f * (1.0f - t);
        k.tube(MAT_METAL, Vec3(-2.65f - hw, TOP + h, -zz), Vec3(-2.65f + hw, TOP + h, -zz), 0.04f, STEELD, false, 5);
        k.tube(MAT_METAL, Vec3(-2.65f - hw, TOP + h, zz), Vec3(-2.65f + hw, TOP + h, zz), 0.04f, STEELD, false, 5);
        k.tube(MAT_METAL, Vec3(-2.65f, TOP + h, -zz), Vec3(-2.65f, TOP + h, zz), 0.04f, STEELD, false, 5);
    }
    k.boxM(MAT_WHITE, Mat4::translation(Vec3(-2.65f, TOP + 10.1f, 0)), Vec3(0.5f, 0.35f, 0.5f), Vec3(1.8f, 0.45f, 0.25f), 1.0f);       // red-orange beacon
    // ---- ground pump room contents: two vertical vessels block the straight W-E line through the room (they cover the whole door height range)
    for (int s = -1; s <= 1; s += 2) k.tankV(Vec3(s * 1.7f, 0, 0), 1.0f, 2.2f, s < 0 ? TEAL : BLUE, false);
    k.pipeRun(Vec3(-1.7f, 2.5f, 0), Vec3(1.7f, 2.5f, 0), 0.1f, RUSTC, 2);
    k.box(MAT_METAL, Vec3(-1.0f, 0.5f, -3.55f), Vec3(1.6f, 1.0f, 0.5f), STEELD, true, 1.0f);          // control skids against the N / S walls
    k.box(MAT_METAL, Vec3(1.0f, 0.5f, 3.55f), Vec3(1.6f, 1.0f, 0.5f), STEELD, true, 1.0f);
    k.box(MAT_METAL, Vec3(-3.3f, 0.6f, 3.2f), Vec3(0.9f, 1.2f, 0.7f), OXIDE, true, 1.0f);              // corner lockers
    k.box(MAT_METAL, Vec3(3.3f, 0.6f, -3.2f), Vec3(0.9f, 1.2f, 0.7f), OXIDE, true, 1.0f);
    // warning plates on the room: original hazard plaques
    k.poster(Vec3(-4.33f, 1.9f, -2.6f), 1, 0.8f, 0.5f, YELLOW, 1.0f);
    k.poster(Vec3(4.33f, 1.9f, 2.6f), 0, 0.8f, 0.5f, YELLOW, 1.0f);
}

// west gantry + bridge, and its east ROT180 twin (s = +1 west, -1 east)
void buildGantry(LevelKit& k, float s) {
    // west coordinates written as written; east = ROT180 (x -> -x, z -> -z)
    auto W = [&](float x, float y, float z) { return Vec3(s * x, y, s * z); };
    k.catwalk(W(-5.0f, MID, 2.5f), W(-11.0f, MID, 2.5f), 1.8f, DECK, true, true);
    // gantry platform x -16..-11, z 0.8..4.9
    Vec3 c = W(-13.5f, MID - 0.125f, 2.85f);
    k.box(MAT_METAL, c, Vec3(5.0f, 0.25f, 4.1f), DECK * 1.05f, true, 0.8f);
    for (int sx = 0; sx < 2; sx++) for (int sz = 0; sz < 2; sz++) {
        Vec3 p = W(sx ? -15.8f : -11.2f, 0, sz ? 4.7f : 1.0f);
        k.box(MAT_METAL, Vec3(p.x, (MID - 0.25f) * 0.5f, p.z), Vec3(0.4f, MID - 0.25f, 0.4f), STEEL, true, 1.0f);
    }
    // rails: east edge (toward the bridge) gap z 1.6..3.4; south edge gap for the stair (x -14.4..-12.6); west + north closed
    auto line = [&](Vec3 a, Vec3 b, std::vector<std::pair<float, float>> gaps) {
        // a -> b in west coordinates; mirror by transforming ends, gap intervals stay along a->b
        railWithGaps(k, W(a.x, a.y, a.z), W(b.x, b.y, b.z), gaps, YELLOW * 0.9f);
    };
    line(Vec3(-15.95f, MID, 0.85f), Vec3(-15.95f, MID, 4.85f), {});
    line(Vec3(-15.95f, MID, 0.85f), Vec3(-11.05f, MID, 0.85f), {});
    line(Vec3(-11.05f, MID, 0.85f), Vec3(-11.05f, MID, 4.85f), { { 0.75f, 2.55f } });
    line(Vec3(-15.95f, MID, 4.85f), Vec3(-11.05f, MID, 4.85f), { { 15.95f - 14.4f, 15.95f - 12.6f } });
    // equipment on the gantry: valve skid + crate (cover from the ground and from the tower deck)
    k.box(MAT_METAL, W(-14.6f, MID + 0.6f, 1.8f), Vec3(1.8f, 1.2f, 0.8f), s > 0 ? OXIDE : TEAL, true, 1.5f);
    k.crate(W(-12.0f, MID + 0.5f, 4.0f), 1.0f, s > 0 ? 0.3f : 1.1f, true);
    valveWheel(k, W(-14.6f, MID + 1.35f, 1.8f), 0);
    k.poster(W(-15.9f, MID + 1.3f, 3.0f), s > 0 ? 0 : 1, 1.0f, 0.6f, YELLOW, 1.0f);
}

void westScenery(LevelKit& k, float s) {
    auto W = [&](float x, float y, float z) { return Vec3(s * x, y, s * z); };
    const float yw = s > 0 ? 0.0f : PI_;
    // tanks and vessels (hard cover with tight colliders)
    k.tankV(W(-11.0f, 0, -17.5f), 2.4f, 5.5f, Vec3(0.78f, 0.74f, 0.66f), true);
    k.tankV(W(-6.8f, 0, -22.0f), 1.6f, 4.0f, TEAL, true);
    k.tankV(W(-15.5f, 0, 15.0f), 1.0f, 3.5f, Vec3(0.74f, 0.70f, 0.62f), true);
    k.tankH(W(-17.0f, 0, 19.5f), 1.2f, 6.0f, yw, Vec3(0.70f, 0.66f, 0.58f));
    // barrels / spools / crates
    k.barrelStack(W(-27.0f, 0, -12.5f), 4, yw);
    k.barrel(W(-27.4f, 0, -14.0f), 1, true);
    k.cableSpool(W(-25.5f, 0, 17.0f));
    k.crateStack(W(-16.5f, 0, 13.0f), 1.2f, yw + 0.3f, 2);
    k.drumLying(W(-22.5f, 0.0f, -2.5f), yw + 0.5f, RUSTC);
    k.barrel(W(-19.0f, 0, 8.0f), 0, true);
    k.barrel(W(-19.6f, 0, 8.8f), 2, true);
    k.forklift(W(-4.5f, 0, -19.0f), yw + 1.2f, Vec3(0.86f, 0.66f, 0.12f));
    // pipe runs on the ground ring (gaps between segments are the crossings)
    pipeLow(k, W(-13.0f, 0, -9.0f), W(-13.0f, 0, -2.5f), 0.32f, Vec3(0.64f, 0.58f, 0.46f));
    pipeLow(k, W(-13.0f, 0, 2.5f), W(-13.0f, 0, 9.0f), 0.32f, Vec3(0.64f, 0.58f, 0.46f));
    pipeLow(k, W(-3.0f, 0, 14.0f), W(-9.5f, 0, 14.0f), 0.30f, RUSTC);
    pipeLow(k, W(-2.0f, 0, -14.0f), W(-6.0f, 0, -14.0f), 0.30f, STEEL);
    pipeOver(k, W(-10.5f, 0, -3.5f), W(-10.5f, 0, 3.5f), Vec3(0.74f, 0.66f, 0.40f));
    pipeOver(k, W(-19.0f, 0, 3.5f), W(-19.0f, 0, 12.0f), STEEL);
    // wellhead "christmas tree": solid stack with valves
    {
        Vec3 b = W(-15.0f, 0, -0.3f);
        k.box(MAT_CONCRETE, Vec3(b.x, 0.1f, b.z), Vec3(1.6f, 0.2f, 1.6f), CONC, true, 1.0f);
        k.cyl(MAT_METAL, Vec3(b.x, 0.2f, b.z), 0.25f, 1.7f, Vec3(0.66f, 0.18f, 0.14f), true, 12, 1.0f);
        k.tube(MAT_METAL, Vec3(b.x - 0.5f, 1.2f, b.z), Vec3(b.x + 0.5f, 1.2f, b.z), 0.1f, Vec3(0.66f, 0.18f, 0.14f), false, 8);
        valveWheel(k, Vec3(b.x - 0.5f, 1.45f, b.z), 0);
    }
    // sandbag nest next to the spawn exit
    k.sandbagCluster(W(-17.0f, 0, -4.0f), yw, 2);
    // flare pit (west copy at z -17 for s=+1; kill volume in the manifest): rim of 0.9 m blocks around a 2.6 m pit
    {
        float cz = s > 0 ? -17.0f : 17.0f, cx = s > 0 ? -1.3f : 1.3f;
        k.plane(MAT_ASPHALT, Vec3(cx, 0, cz), 2.6f, 2.6f, Vec3(0.05f, 0.05f, 0.05f), 2.0f, 0.03f);
        k.box(MAT_CONCRETE, Vec3(cx, 0.45f, cz - 1.5f), Vec3(3.4f, 0.9f, 0.4f), CONC, true, 1.0f);
        k.box(MAT_CONCRETE, Vec3(cx, 0.45f, cz + 1.5f), Vec3(3.4f, 0.9f, 0.4f), CONC, true, 1.0f);
        k.box(MAT_CONCRETE, Vec3(cx - 1.5f, 0.45f, cz), Vec3(0.4f, 0.9f, 2.6f), CONC, true, 1.0f);
        k.box(MAT_CONCRETE, Vec3(cx + 1.5f, 0.45f, cz), Vec3(0.4f, 0.9f, 2.6f), CONC, true, 1.0f);
        k.sign(Vec3(cx + 2.4f, 0, cz + 2.0f), yw + 0.6f, 1.2f, YELLOW, Vec3(0.1f, 0.1f, 0.1f));
    }
    // signage (original): coloured panels with stripes
    k.sign(W(-20.0f, 0, -10.8f), yw, 1.5f, BLUE, Vec3(0.95f, 0.95f, 0.9f));
    k.sign(W(-9.5f, 0, 6.5f), yw + PI_ * 0.5f, 1.3f, YELLOW, Vec3(0.1f, 0.1f, 0.1f));
    k.sign(W(-26.0f, 0, 7.0f), yw, 1.4f, TEAL, Vec3(0.95f, 0.8f, 0.2f));
    k.poster(W(-23.5f, 2.0f, -3.78f), s > 0 ? 2 : 3, 1.6f, 0.7f, BLUE, 1.0f);      // pump house south face plate
    k.poster(W(-27.0f, 1.9f, 0.3f), s > 0 ? 0 : 1, 1.4f, 0.8f, YELLOW, 1.0f);     // perimeter wall plaque (west side)
    // desert vegetation outside / around
    k.dryShrub(W(-27.5f, 0, 20.5f), 0.9f);
    k.dryShrub(W(-10.0f, 0, 12.5f), 0.7f);
    k.rock(W(-24.0f, 0, 24.0f), Vec3(1.1f, 0.7f, 0.9f), Vec3(0.74f, 0.62f, 0.48f), true);
    k.rock(W(-26.0f, 0, -22.0f), Vec3(1.0f, 0.6f, 1.3f), Vec3(0.72f, 0.60f, 0.46f), true);
}
}

// ================================================================== build
void rustYardBuild(std::vector<AABB>& colliders, std::vector<Lamp>& lamps, std::vector<Ramp>& ramps, Mesh* levelMeshes, Traversal& trav) {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0x5A17F1Du;

    // ---- ground: bleached sand with compacted work-yard patches and oil dirt
    k.plane(MAT_SAND, Vec3(0, 0, 0), 150, 150, SANDC, 9.0f, 0.0f);
    k.plane(MAT_GROUND, Vec3(0, 0, 0), 58, 52, Vec3(0.88f, 0.76f, 0.56f), 6.0f, 0.008f);            // compacted yard
    k.plane(MAT_ASPHALT, Vec3(0, 0, 0), 20, 20, Vec3(0.40f, 0.38f, 0.34f), 5.0f, 0.012f);            // tower apron (concrete/oil slick)
    for (int i = 0; i < 22; i++) {
        float x = k.rr(-27, 27), z = k.rr(-24, 24);
        float tone = k.rr(0.78f, 1.0f);
        k.plane(MAT_GROUND, Vec3(x, 0, z), k.rr(2, 5), k.rr(2, 5), Vec3(0.84f * tone, 0.70f * tone, 0.50f * tone), 4.0f, 0.014f);
    }
    for (int i = 0; i < 9; i++)                                  // oil-dirt decals
        k.plane(MAT_ASPHALT, Vec3(k.rr(-24, 24), 0, k.rr(-22, 22)), k.rr(1.2f, 3.2f), k.rr(1.0f, 2.4f), Vec3(0.10f, 0.09f, 0.08f), 2.0f, 0.016f);
    // sand drifts against the perimeter wall (visual)
    for (int i = 0; i < 12; i++) {
        float t = -27 + i * 5.0f;
        k.ellipsoid(MAT_SAND, Mat4::translation(Vec3(t, 0.1f, (i & 1) ? 25.4f : -25.4f)), Vec3(2.4f, 0.4f, 0.9f), SANDC * 0.95f, 12, 6, 0.1f, 11 + i, 2.0f);
    }
    // dunes beyond the walls (visual, readable skyline)
    for (int i = 0; i < 14; i++) {
        float a = i / 14.0f * 2.0f * PI_ + 0.2f;
        float rx = 46.0f, rz = 41.0f;
        float h = k.rr(2.5f, 5.0f);
        k.ellipsoid(MAT_SAND, Mat4::translation(Vec3(std::cos(a) * rx, 0, std::sin(a) * rz)), Vec3(k.rr(9, 14), h, k.rr(8, 12)), SANDC * 0.93f, 14, 8, 0.12f, 100 + i, 3.0f);
    }

    // ---- manifest: walls, houses, stairs, cover, ladders, volumes
    std::vector<GeoItem> items = rustManifest();
    g_rustStats.manifestItems = (int)items.size();
    GeoBuildResult res = buildManifest(k, items);
    g_rustStats.stairFlights = res.stairs;

    // ---- hand built tower, gantries, props
    buildTower(k);
    buildGantry(k, +1.0f);
    buildGantry(k, -1.0f);
    westScenery(k, +1.0f);
    westScenery(k, -1.0f);

    // ---- traversal data: ladders (base on the wall face, top = deck height, dir = direction the climber faces)
    trav.addLadder(Vec3(-5.2f, 0.0f, -2.5f), TOP, 0, 0.9f, 0.2f);       // ground -> top deck, west face
    trav.addLadder(Vec3(-0.1f, MID, -2.5f), TOP, 1, 0.9f, 0.2f);         // mid deck -> top deck, east face of the top deck fascia
    // ---- kill volumes: flare pits (instant), anything below ground outside the walls (safety floor)
    for (const GeoVolume& v : geoVolumes())
        if (v.kind == GK_VOL_KILL) trav.addKillVolume(AABB{ v.mn, v.mx }, 0.0f);
    trav.addSafetyFloor(-60, -60, 60, 60, -2.0f);

    g_rustStats.cols = (int)colliders.size();
    g_rustStats.ladders = (int)trav.ladders.size();
    g_rustStats.kills = (int)trav.kills.size();
    for (int i = 0; i < MAT_COUNT; i++) { g_rustStats.verts += k.mb[i].vertices.size(); g_rustStats.indices += k.mb[i].indices.size(); }
    k.finish(levelMeshes);
}

// ================================================================== registry data (called from mapdef.cpp, one block)
MapDef rustMapDef(void (*build)(Game&), int id) {
    MapDef d; d.id = id; d.key = "rust"; d.name = "SALT FLAT DERRICK"; d.build = build;     // layout reference: COD "Rust"
    d.bounds = { -29, -26, 29, 26 };
    // hard desert sun, light haze only beyond the yard, ambient lifted so the tower interior reads but stays darker than the sand
    d.light = { Vec3(0.78f, 0.69f, 0.55f), 0.0042f, normalize(Vec3(-0.42f, 0.80f, 0.38f)), Vec3(1.45f, 1.30f, 1.05f), Vec3(0.30f, 0.30f, 0.32f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    // ALPHA spawn candidates in the west yard; BRAVO = ROT180 mirror
    d.teamA = { {-25.5f, 0, 2.0f}, {-25.5f, 0, 5.0f}, {-27.0f, 0, -2.0f}, {-24.5f, 0, 7.0f}, {-27.0f, 0, 0.5f}, {-24.0f, 0, -13.0f}, {-22.0f, 0, 19.5f}, {-24.0f, 0, 17.0f} };
    for (auto& p : d.teamA) d.teamB.push_back(Vec3(-p.x, p.y, -p.z));
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
    d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // co-op / FFA / enemy candidates: all around the ring, none within 8 m of the player spawn
    d.ffaSpawns = { {-25.0f, 0, -17.0f}, {25.0f, 0, 17.0f}, {-14.0f, 0, 24.0f}, {14.0f, 0, -24.0f}, {-5.0f, 0, -22.0f}, {5.0f, 0, 22.0f},
                    {-5.5f, 0, 18.5f}, {5.5f, 0, -18.5f}, {16.0f, 0, 20.5f}, {-16.0f, 0, -20.5f}, {-26.0f, 0, -8.0f}, {26.0f, 0, 8.0f} };
    d.domPoints = { Vec3(-12.5f, 0, 0), Vec3(0, 0, 0), Vec3(12.5f, 0, 0) };
    d.meta = { "amb_rust_wind_creak_pumps", "thumb_rust", "Desert oil yard around a three-level steel tower: ladders, stairs and a risky outer ring.", "small|vertical|day|desert" };
    return d;
}

void rustRegisterPvp(int mapIndex, const MapDef& d) {
    PvpRules r;
    r.modeMask = 7;
    r.scoreLimit[PVP_TDM] = 50; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 200;
    r.dangerRadius = 9.0f; r.losRange = 60.0f;
    const float yawA = 0.0f, yawB = 3.14159265f;     // ALPHA faces east, BRAVO faces west (yaw convention of the game: radians)
    for (const Vec3& p : d.teamA) r.team[0].push_back({ p, yawA });
    for (const Vec3& p : d.teamB) r.team[1].push_back({ p, yawB });
    for (const Vec3& p : d.ffaSpawns) r.ffa.push_back({ p, 0.0f });
    for (const Vec3& p : d.teamA) r.ffa.push_back({ p, yawA });
    for (const Vec3& p : d.teamB) r.ffa.push_back({ p, yawB });
    r.fallback.push_back({ Vec3(-24.0f, 0, 14.0f), 0.0f });
    r.fallback.push_back({ Vec3(24.0f, 0, -14.0f), 3.14159265f });
    const char names[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = i == 1 ? 3.2f : 4.5f; pt.name = names[i]; r.points.push_back(pt); }
    pvpRegisterRules(mapIndex, r);
}
