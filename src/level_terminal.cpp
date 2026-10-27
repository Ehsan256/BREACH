// HALVERN GATES (key "terminal") - 100 x 72 m fictional airport: concourse hall, gate lounges with a mezzanine and jet bridges,
// baggage corridor, a parked airliner on the apron and a service lane. For TDM / FFA / Domination and co-op.
// Layout reference: Terminal (COD-inspired structure only: terminal interior joined to an aircraft apron with a grounded passenger plane
// as the dominant landmark, a contested boarding bridge and a side service lane). Original geometry, names, materials and signage; every
// dimension is a BREACH estimate scaled to our 1.8 m player / 0.3 m stair riser, nothing is copied from any game file.
//
// Plan (x east, z south, y up; playable area x in [-50, 50], z in [-36, 36]; collision is mirror-symmetric about z = 0 so both teams have
// identical travel times; team ALPHA starts in the north half, BRAVO in the south half):
//   * terminal building  x -50..-10, z -30..30, 6.3 m walls + roof (skylight gaps over the concourse)
//        - concourse     x -38..-10, z -12..12: check-in islands (1.05 m counters), kiosks, seat banks, columns, DOM B
//        - gate lounges  x -38..-10, z +-(12..30): seat banks, duty-free island, mezzanine (y 3.2) + stairs with landing, bridge to the apron
//        - baggage hall  x -50..-38, z -30..30: west corridor with conveyors and two security / storage rooms (indoor route west)
//        - facade        x = -10: doors, 1.1 m sill lounge windows (bullet-proof glass), concourse glass (shoot-through) broken by piers
//   * jet bridges        y 3.2 deck x -10..2 (enclosed, slit windows) + 11-step stair down to the apron (contested choke, alternate
//                        ground route = the facade doors); the airliner itself is NOT enterable
//   * apron              x -10..50: airliner (fuselage 36 m, wings with 2.1 m clearance, engines, main gear), baggage / fuel / loader
//                        cover staggered so that no row has a 40 m clear run, DOM A / C
//   * service lane       z -35.6..-30.4 (and mirrored): behind a hoarding wall with gaps, baffled by container blocks, links the
//                        baggage hall to the far apron without crossing the open apron
//   * domination         A = north apron (fuel truck), B = concourse, C = south apron
#include <vector>
#include <string>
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

int g_tmTriangles = 0, g_tmDrawCalls = 0, g_tmColliders = 0;

namespace {
typedef Vec3 V3;
const V3 wallC(0.80f, 0.79f, 0.74f), wallD(0.70f, 0.72f, 0.74f), roomC(0.74f, 0.78f, 0.80f), steelC(0.42f, 0.46f, 0.50f),
         lam(0.55f, 0.42f, 0.30f), seatC(0.18f, 0.30f, 0.46f), seatD(0.46f, 0.20f, 0.18f), concC(0.62f, 0.62f, 0.60f), glassC(0.40f, 0.54f, 0.64f),
         planeC(0.86f, 0.88f, 0.92f), uldC(0.62f, 0.66f, 0.70f), uldD(0.54f, 0.60f, 0.52f), uldE(0.66f, 0.56f, 0.40f), hoard(0.58f, 0.62f, 0.66f),
         truckC(0.78f, 0.34f, 0.22f), yellow(0.88f, 0.76f, 0.20f), rubber(0.10f, 0.10f, 0.11f);
const float TH = 6.3f;       // terminal wall height
const float DOORH = 2.5f;

struct B {
    std::vector<GeoItem> V;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    GeoItem* wall(const char* id, float cx, float cz, bool alongX, float len, float h, float th, V3 col, std::vector<GeoOpening> ops = {}, float y0 = 0, int mat = MAT_CONCRETE) {
        GeoItem* g = mk(id, GC_WALL, GK_WALL, V3(cx, y0, cz), alongX ? 0.0f : 90.0f, V3(len, h, th), mat, col);
        g->ops = ops; return g;
    }
    // box on the ground (or at y): dims (along-x, height, along-z) before yaw
    GeoItem* cov(const char* id, GeoCat c, float x, float z, V3 dim, V3 col, int mat = MAT_CONCRETE, float yaw = 0, float y = 0) {
        return mk(id, c, GK_BOX, V3(x, y, z), yaw, dim, mat, col);
    }
    GeoItem* room(const char* id, float x0, float z0, float x1, float z1, float h, V3 col, std::vector<GeoOpening> ops) {
        GeoItem* g = mk(id, GC_WALL, GK_HOUSE, V3((x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f), 0, V3(x1 - x0, h, z1 - z0), MAT_CONCRETE, col);
        g->param = 1; g->ops = ops; return g;
    }
};

// glass panes in the facade (x = -10): z range (north half), y range, kind 0 = bullet-proof (stops bullets, see-through), 1 = shoot-through
struct Pane { float z0, z1, y0, y1; int kind; };
const Pane kPanes[] = {
    { -18.6f, -13.0f, 0.9f, 4.6f, 0 },     // lounge window band
    { -6.4f, -2.2f, 0.0f, 4.8f, 1 },       // concourse glazing
};
}

// ---------------------------------------------------------------------------------------------------------------- manifest
std::vector<GeoItem> terminalManifest() {
    B b; auto& V = b.V;
    // ---------------------------------------------------------------- ground (visual only)
    auto vis = [&](const char* id, float x, float z, float sx, float sz, float y, int mat, V3 col, const char* note) {
        auto* g = b.mk(id, GC_FLOOR, GK_SLAB, V3(x, y, z), 0, V3(sx, 0.05f, sz), mat, col); g->flags = GF_VISUAL_ONLY; g->notes = note; };
    { auto* g = b.mk("tm_ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(130, 0.2f, 110), MAT_GROUND, V3(0.50f, 0.52f, 0.50f)); g->flags = GF_VISUAL_ONLY; g->notes = "ground plane, no collider"; }
    vis("tm_apron", 20, 0, 60, 72, 0.012f, MAT_ASPHALT, V3(0.50f, 0.51f, 0.53f), "apron asphalt (te_apron_asphalt stand-in)");
    vis("tm_floor_con", -24, 0, 28, 24, 0.014f, MAT_CONCRETE, V3(0.80f, 0.78f, 0.74f), "concourse terrazzo (te_terrazzo_floor stand-in)");
    vis("tm_floor_wing_n", -24, -21, 28, 18, 0.014f, MAT_CONCRETE, V3(0.74f, 0.74f, 0.72f), "gate lounge polished concrete");
    vis("tm_floor_wing_s", -24, 21, 28, 18, 0.014f, MAT_CONCRETE, V3(0.74f, 0.74f, 0.72f), "gate lounge polished concrete");
    vis("tm_floor_bag", -44, 0, 12, 60, 0.014f, MAT_CONCRETE, V3(0.58f, 0.58f, 0.57f), "baggage hall floor");
    vis("tm_lane_n", 0, -33, 100, 5.4f, 0.016f, MAT_ASPHALT, V3(0.44f, 0.45f, 0.47f), "service lane north");
    vis("tm_lane_s", 0, 33, 100, 5.4f, 0.016f, MAT_ASPHALT, V3(0.44f, 0.45f, 0.47f), "service lane south");

    // ---------------------------------------------------------------- single pieces (not mirrored)
    b.wall("tm_per_w", -49.8f, 0, false, 60.0f, TH, 0.4f, wallD);
    // airliner (not traversable: solid fuselage, hand-built wings above head height, engines and gear as separate colliders)
    { auto* f = b.mk("tm_fuselage", GC_COVER, GK_FUSELAGE, V3(26, 0, 0), 180.0f, V3(36, 4.2f, 4.2f), MAT_METAL, planeC); f->notes = "36 m hard-cover mass; belly clearance approximated as solid; NOT enterable"; }
    b.wall("tm_hall_part0", -46.25f, 0.0f, true, 7.5f, 3.0f, 0.3f, roomC);       // centre partition of the baggage hall, open towards the concourse door
    b.cov("tm_centre_desk", GC_COVER, -20, 0, V3(3.4f, 1.1f, 1.0f), lam, MAT_WOOD);            // information desk on the axis (DOM B centre ring stays open)

    // ---------------------------------------------------------------- NORTH HALF (mirrored in z to the south half)
    size_t q0 = V.size();
    // -- terminal shell
    b.wall("tm_n_wall", -30, -30, true, 40.0f, TH, 0.4f, wallC, { {6, 8.4f, 0, DOORH}, {24, 26.4f, 0, DOORH}, {14, 18, 3.5f, 5.0f}, {31, 35, 3.5f, 5.0f} });
    b.wall("tm_facade", -10, -15, false, 30.0f, TH, 0.4f, wallC,
           { {1.8f, 5.2f, 3.2f, 5.6f}, {7.8f, 10.2f, 0, DOORH}, {11.4f, 17.0f, 0.9f, 4.6f}, {20.6f, 23.0f, 0, DOORH}, {23.6f, 27.8f, 0, 4.8f} });
    b.wall("tm_w1", -24, -12, true, 28.0f, TH, 0.3f, roomC, { {3.0f, 5.4f, 0, DOORH}, {10.0f, 16.0f, 0, 3.2f}, {18.0f, 21.0f, 1.0f, 2.4f}, {23.5f, 25.9f, 0, DOORH} });
    b.wall("tm_w2n", -38, -21, false, 18.0f, TH, 0.3f, roomC, { {2.0f, 4.4f, 0, DOORH}, {12.0f, 14.4f, 0, DOORH} });
    b.wall("tm_w2c", -38, -6, false, 12.0f, TH, 0.3f, roomC, { {2.5f, 4.9f, 0, DOORH}, {9.6f, 12.0f, 0, DOORH} });
    // roofs: lounge + corridor solid, concourse in four strips with 2 m skylight gaps
    for (int i = 0; i < 4; i++) {
        static const float rx0[4] = { -38, -29, -22, -15 }, rx1[4] = { -31, -24, -17, -10 };
        char id[32]; snprintf(id, sizeof id, "tm_roof_con%d", i);
        auto* r = b.mk(strdup(id), GC_FLOOR, GK_SLAB, V3((rx0[i] + rx1[i]) * 0.5f, TH + 0.4f, -6.0f), 0, V3(rx1[i] - rx0[i], 0.4f, 12.0f), MAT_CONCRETE, wallD);
        (void)r;
    }
    b.mk("tm_roof_wing", GC_FLOOR, GK_SLAB, V3(-24, TH + 0.4f, -21), 0, V3(28, 0.4f, 18), MAT_CONCRETE, wallD);
    b.mk("tm_roof_bag", GC_FLOOR, GK_SLAB, V3(-44, TH + 0.4f, -15), 0, V3(12, 0.4f, 30), MAT_CONCRETE, wallD);

    // -- concourse (z -12..0 half)
    b.cov("tm_chk_a", GC_COVER, -32.4f, -6.6f, V3(7.0f, 1.05f, 1.4f), lam, MAT_WOOD, 90);      // check-in island, counter height
    b.cov("tm_chk_b", GC_COVER, -21, -3.6f, V3(5.0f, 1.05f, 1.4f), lam, MAT_WOOD);
    b.cov("tm_kiosk_a", GC_COVER, -13.3f, -8.0f, V3(2.4f, 2.3f, 1.4f), steelC, MAT_METAL);       // tall info stand in front of the east door
    b.cov("tm_kiosk_b", GC_COVER, -33.8f, -3.2f, V3(2.4f, 2.3f, 1.1f), steelC, MAT_METAL);
    b.cov("tm_bay_screen", GC_COVER, -25.0f, -9.5f, V3(7.2f, 2.4f, 0.3f), V3(0.58f, 0.66f, 0.70f), MAT_CONCRETE);      // post-security divestment bay screen
    b.cov("tm_flight_stand", GC_COVER, -18.5f, -9.2f, V3(3.2f, 2.4f, 0.4f), V3(0.20f, 0.26f, 0.40f), MAT_METAL);
    b.cov("tm_seat_a", GC_COVER, -17.5f, -5.0f, V3(4.2f, 0.9f, 0.7f), seatC, MAT_WHITE);
    b.cov("tm_seat_b", GC_COVER, -33.0f, -9.8f, V3(4.2f, 0.9f, 0.7f), seatD, MAT_WHITE);
    for (int i = 0; i < 5; i++) {
        static const float cx[5] = { -33, -24, -15.5f, -30, -18 }, cz[5] = { -9, -9.5f, -9, -3, -1.6f };
        char id[24]; snprintf(id, sizeof id, "tm_col_con%d", i);
        b.cov(strdup(id), GC_COVER, cx[i], cz[i], V3(0.8f, TH, 0.8f), concC);
    }
    // -- gate lounge (z -30..-12)
    b.cov("tm_seat_l1", GC_COVER, -34.5f, -14.5f, V3(4.2f, 0.9f, 0.7f), seatC, MAT_WHITE);
    b.cov("tm_seat_l2", GC_COVER, -33.5f, -20.5f, V3(4.2f, 0.9f, 0.7f), seatD, MAT_WHITE, 90);
    b.cov("tm_seat_l3", GC_COVER, -17.0f, -16.5f, V3(4.2f, 0.9f, 0.7f), seatC, MAT_WHITE);
    b.cov("tm_seat_l4", GC_COVER, -22.0f, -14.0f, V3(4.2f, 0.9f, 0.7f), seatD, MAT_WHITE);
    b.cov("tm_duty", GC_COVER, -22.0f, -19.5f, V3(3.2f, 1.7f, 1.6f), lam, MAT_WOOD);
    b.cov("tm_vend", GC_COVER, -10.9f, -16.0f, V3(0.8f, 1.9f, 2.4f), V3(0.62f, 0.18f, 0.16f), MAT_METAL, 90);
    b.cov("tm_door_screen", GC_COVER, -25.0f, -27.4f, V3(4.2f, 2.4f, 0.3f), V3(0.58f, 0.66f, 0.70f), MAT_CONCRETE);      // privacy screen behind the service door
    b.cov("tm_col_l1", GC_COVER, -24, -23.3f, V3(0.7f, TH, 0.7f), concC);
    b.cov("tm_col_l2", GC_COVER, -16, -23.3f, V3(0.7f, TH, 0.7f), concC);
    b.cov("tm_col_l3", GC_COVER, -12, -23.3f, V3(0.7f, TH, 0.7f), concC);
    b.cov("tm_col_l4", GC_COVER, -34, -26.0f, V3(0.7f, TH, 0.7f), concC);
    // mezzanine (y 3.2) over the north-east of the lounge, with the stairs up from the lounge and the jet bridge going east
    b.mk("tm_mezz", GC_FLOOR, GK_SLAB, V3(-20, 3.2f, -26.5f), 0, V3(20.0f, 0.4f, 7.0f), MAT_CONCRETE, V3(0.66f, 0.66f, 0.64f));
    { auto* s = b.mk("tm_mezz_stairs", GC_STAIRS, GK_STAIRS, V3(-28, 0, -17.2f), 270, V3(2.4f, 3.2f, 1.2f), MAT_CONCRETE, V3(0.62f, 0.62f, 0.60f)); s->notes = "11 risers, 0.29 m, landing flush with the mezzanine"; }
    b.cov("tm_mezz_desk", GC_COVER, -15.5f, -27.0f, V3(3.0f, 1.0f, 0.8f), lam, MAT_WOOD, 0, 3.2f);
    b.cov("tm_mezz_seat", GC_COVER, -21.0f, -28.6f, V3(4.2f, 0.9f, 0.7f), seatC, MAT_WHITE, 0, 3.2f);
    // -- jet bridge (enclosed deck at y 3.2 from the mezzanine through the facade to the apron stair)
    b.mk("tm_bridge_deck", GC_FLOOR, GK_SLAB, V3(-4, 3.2f, -26.5f), 0, V3(12.0f, 0.4f, 3.4f), MAT_METAL, V3(0.60f, 0.62f, 0.64f));
    b.wall("tm_bridge_wn", -4, -28.1f, true, 12.0f, 2.4f, 0.2f, V3(0.84f, 0.85f, 0.86f), { {2, 4, 0.8f, 1.8f}, {6, 8, 0.8f, 1.8f} }, 3.2f, MAT_METAL);
    b.wall("tm_bridge_ws", -4, -24.9f, true, 12.0f, 2.4f, 0.2f, V3(0.84f, 0.85f, 0.86f), { {2, 4, 0.8f, 1.8f}, {6, 8, 0.8f, 1.8f} }, 3.2f, MAT_METAL);
    b.mk("tm_bridge_roof", GC_FLOOR, GK_SLAB, V3(-4, 5.8f, -26.5f), 0, V3(12.2f, 0.2f, 3.6f), MAT_METAL, V3(0.80f, 0.81f, 0.83f));
    b.cov("tm_bridge_col", GC_COVER, -3.0f, -26.5f, V3(0.7f, 2.8f, 0.7f), steelC, MAT_METAL);
    { auto* s = b.mk("tm_bridge_stairs", GC_STAIRS, GK_STAIRS, V3(6.6f, 0, -26.5f), 90 + 90, V3(2.6f, 3.2f, 1.2f), MAT_METAL, V3(0.58f, 0.60f, 0.62f)); s->notes = "apron stair, ascends west"; }
    // -- baggage hall (x -50..-38)
    b.cov("tm_belt_a", GC_COVER, -40.5f, -20.5f, V3(1.0f, 0.9f, 9.0f), V3(0.16f, 0.16f, 0.17f), MAT_METAL);
    b.cov("tm_belt_b", GC_COVER, -43.0f, -8.5f, V3(1.0f, 0.9f, 6.0f), V3(0.16f, 0.16f, 0.17f), MAT_METAL);
    b.cov("tm_bag_cart", GC_COVER, -40.2f, -14.0f, V3(1.0f, 1.0f, 2.6f), steelC, MAT_METAL);
    b.wall("tm_hall_part", -44.0f, -14.0f, true, 12.0f, 3.0f, 0.3f, roomC, { {3.0f, 5.4f, 0, DOORH} });   // gap at x -47..-44.6
    b.cov("tm_bag_stack", GC_COVER, -48.0f, -12.0f, V3(1.4f, 1.5f, 1.4f), uldE, MAT_WOOD);
    b.room("tm_sec_room", -48.0f, -29.0f, -40.0f, -22.0f, 3.2f, roomC,
           {});
    V.back().ops = { {2.0f, 4.2f, 0, DOORH, 1}, {1.2f, 3.4f, 0, DOORH, 3}, {4.4f, 6.4f, 1.0f, 2.2f, 3} };
    b.cov("tm_sec_desk", GC_COVER, -45.0f, -26.5f, V3(2.2f, 0.9f, 0.9f), lam, MAT_WOOD);

    // -- facade end walls, bridge shadows and the lane (north)
    b.wall("tm_per_n", 0, -35.8f, true, 100.0f, 3.0f, 0.4f, hoard);
    // lane divider (hoarding wall) with gaps at x -1..2, 13..16, 29..32, 45..48
    b.wall("tm_div0", -5.5f, -30.0f, true, 9.0f, 2.8f, 0.4f, hoard);
    b.wall("tm_div1", 7.5f, -30.0f, true, 11.0f, 2.8f, 0.4f, hoard);
    b.wall("tm_div2", 22.5f, -30.0f, true, 13.0f, 2.8f, 0.4f, hoard);
    b.wall("tm_div3", 38.5f, -30.0f, true, 13.0f, 2.8f, 0.4f, hoard);
    // lane baffles: service-vehicle blocks staggered so no lane row has a clear run over 40 m
    struct Baf { const char* id; float x, z0, z1; };
    const Baf baf[] = { {"tm_baf_a0", -40, -35.6f, -32.4f}, {"tm_baf_b0", -22, -33.6f, -30.4f}, {"tm_baf_a1", -4, -35.6f, -32.4f},
                        {"tm_baf_b1", 14, -33.6f, -30.4f}, {"tm_baf_a2", 32, -35.6f, -32.4f}, {"tm_baf_b2", 46, -33.6f, -30.4f} };
    for (auto& f : baf) b.cov(f.id, GC_COVER, f.x, (f.z0 + f.z1) * 0.5f, V3(2.2f, 2.4f, f.z1 - f.z0), uldD, MAT_METAL);

    // -- apron (north)
    b.wall("tm_hoard_g14", 2.0f, -18.5f, false, 8.0f, 2.8f, 0.3f, hoard);
    b.wall("tm_hoard_g13", 3.0f, -9.5f, false, 5.0f, 2.8f, 0.3f, hoard);
    b.cov("tm_uld_n1", GC_COVER, 8.8f, -26.2f, V3(2.2f, 2.6f, 6.5f), uldC, MAT_METAL);
    b.cov("tm_bloader", GC_COVER, 6.0f, -4.5f, V3(6.0f, 2.0f, 1.6f), yellow, MAT_METAL, -20);
    b.cov("tm_gpu_n", GC_COVER, 9.0f, -13.5f, V3(1.8f, 2.2f, 2.6f), yellow, MAT_METAL);       // generator trailer
    b.mk("tm_fueltruck", GC_COVER, GK_CAR, V3(30, 0, -22), 0, V3(2.5f, 2.9f, 7.6f), MAT_METAL, V3(0.82f, 0.82f, 0.80f))->param = 4;
    b.cov("tm_hoard_s12", GC_COVER, 24.0f, -29.0f, V3(0.3f, 2.8f, 3.4f), hoard, MAT_CONCRETE);
    b.cov("tm_uld_n2", GC_COVER, 34.5f, -12.5f, V3(2.2f, 2.6f, 5.0f), uldE, MAT_METAL);
    b.cov("tm_deicer", GC_COVER, 42.0f, -13.0f, V3(3.0f, 3.2f, 6.0f), V3(0.76f, 0.32f, 0.20f), MAT_METAL);
    b.cov("tm_airstairs", GC_COVER, 36.0f, -3.6f, V3(4.6f, 2.4f, 1.6f), V3(0.70f, 0.72f, 0.74f), MAT_METAL);
    b.cov("tm_uld_n3", GC_COVER, 18.0f, -17.6f, V3(2.2f, 2.6f, 2.4f), uldD, MAT_METAL);
    b.cov("tm_uld_n4", GC_COVER, 19.0f, -26.0f, V3(2.2f, 2.6f, 2.4f), uldC, MAT_METAL);
    b.cov("tm_cart_n1", GC_COVER, 13.0f, -21.0f, V3(3.0f, 0.9f, 1.4f), steelC, MAT_METAL);
    b.cov("tm_cart_n2", GC_COVER, 15.0f, -21.0f, V3(3.0f, 0.9f, 1.4f), steelC, MAT_METAL);
    b.cov("tm_cart_n3", GC_COVER, 17.0f, -21.0f, V3(1.6f, 1.2f, 1.2f), yellow, MAT_METAL);
    b.cov("tm_jersey_n", GC_COVER, 28.0f, -11.0f, V3(3.2f, 0.95f, 0.5f), concC);
    b.cov("tm_jersey_n2", GC_COVER, 41.0f, -24.0f, V3(0.5f, 0.95f, 3.2f), concC);
    b.cov("tm_gpu_n2", GC_COVER, 31.5f, -6.5f, V3(1.6f, 1.2f, 0.9f), yellow, MAT_METAL);
    b.cov("tm_uld_n5", GC_COVER, 30.0f, -8.5f, V3(2.2f, 2.6f, 2.4f), uldE, MAT_METAL);
    b.cov("tm_tug", GC_COVER, 41.0f, -5.5f, V3(3.0f, 2.2f, 1.6f), V3(0.30f, 0.46f, 0.30f), MAT_METAL);
    b.cov("tm_scr_a", GC_COVER, -6.5f, -21.0f, V3(6.0f, 2.8f, 0.3f), hoard, MAT_CONCRETE);
    b.cov("tm_scr_b", GC_COVER, -0.5f, -9.0f, V3(7.0f, 2.8f, 0.3f), hoard, MAT_CONCRETE);
    b.cov("tm_scr_tail", GC_COVER, 46.2f, -12.0f, V3(6.2f, 2.8f, 0.3f), hoard, MAT_CONCRETE);
    // wings (above head height, tight underside), engine, main gear
    b.cov("tm_wing_root", GC_COVER, 22.5f, -5.1f, V3(7.0f, 0.5f, 6.0f), planeC, MAT_METAL, 0, 2.1f);
    b.cov("tm_wing_out", GC_COVER, 24.0f, -11.0f, V3(5.2f, 0.4f, 6.0f), planeC * 0.95f, MAT_METAL, 0, 2.1f);
    b.cov("tm_engine", GC_COVER, 20.5f, -6.6f, V3(3.0f, 1.45f, 1.3f), V3(0.70f, 0.72f, 0.76f), MAT_METAL, 0, 0.6f);
    b.cov("tm_wheel_a", GC_COVER, 27.0f, -2.6f, V3(1.1f, 1.1f, 0.5f), rubber, MAT_METAL);
    b.cov("tm_wheel_b", GC_COVER, 29.4f, -2.6f, V3(1.1f, 1.1f, 0.5f), rubber, MAT_METAL);
    b.cov("tm_chock_n", GC_COVER, 12.0f, -2.9f, V3(0.9f, 0.18f, 0.3f), yellow, MAT_METAL);
    size_t q1 = V.size();
    mirrorRange(V, q0, q1, MIR_Z, "_s");

    // ---------------------------------------------------------------- volumes
    auto vol = [&](const char* id, GeoKind k, V3 c, V3 d, V3 col) { auto* v = b.mk(id, GC_VOLUME, k, c, 0, d, MAT_WHITE, col); v->flags = 0; };
    vol("tm_dom_a", GK_VOL_DOM, V3(22, 1, -19), V3(8, 2, 8), V3(1, 1, 1));
    vol("tm_dom_b", GK_VOL_DOM, V3(-24, 1, 0), V3(8, 2, 8), V3(1, 1, 1));
    vol("tm_dom_c", GK_VOL_DOM, V3(22, 1, 19), V3(8, 2, 8), V3(1, 1, 1));
    vol("tm_kill_floor", GK_VOL_KILL, V3(0, -3.5f, 0), V3(130, 6, 110), V3(1, 0, 0));
    vol("tm_safe_n", GK_VOL_SAFE, V3(-33, 1.5f, -26), V3(9, 3, 8), V3(0, 1, 0));
    vol("tm_safe_s", GK_VOL_SAFE, V3(-33, 1.5f, 26), V3(9, 3, 8), V3(0, 1, 0));
    return V;
}

// ---------------------------------------------------------------------------------------------------------------- registration data
static std::vector<Vec3> mirroredZ(const std::vector<Vec3>& a) { std::vector<Vec3> r; for (auto& p : a) r.push_back(Vec3(p.x, p.y, -p.z)); return r; }

void terminalFillDef(MapDef& d) {
    d.key = "terminal"; d.name = "HALVERN GATES";
    d.bounds = { -50, -36, 50, 36 };
    // bright overcast-clear airport daylight: pale hazy fog, high white sun, strong ambient so the roofed terminal stays readable
    d.light = { Vec3(0.74f, 0.80f, 0.88f), 0.0050f, normalize(Vec3(-0.42f, 0.70f, 0.34f)), Vec3(1.30f, 1.24f, 1.12f), Vec3(0.36f, 0.37f, 0.40f), 0.0f, false, 4, 1.0f, 10.0f, 0.9f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    d.teamA = { {-36, 0, -27}, {-33, 0, -27.5f}, {-36, 0, -24}, {-31, 0, -29}, {-30, 0, -33.5f}, {-14, 0, -33.5f} };
    d.teamB = mirroredZ(d.teamA);
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1];
    d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    // FFA / survival enemy candidates (first 12 are used by Game::enemySpawns): concourse, lounges, baggage hall, apron, lane
    d.ffaSpawns = { {-34, 0, -15.5f}, {-34, 0, 15.5f}, {-18, 0, -7.5f}, {-18, 0, 7.5f}, {-44, 0, -2}, {-44, 0, 2}, {-16, 0, -19}, {-16, 0, 19},
                    {20, 0, -24}, {20, 0, 24}, {10, 0, -9}, {10, 0, 9}, {36, 0, -18}, {36, 0, 18} };
    d.domPoints = { Vec3(22, 0, -19), Vec3(-24, 0, 0), Vec3(22, 0, 19) };
    d.meta = { "amb_terminal_concourse_jets", "thumb_terminal", "Airport terminal and apron: concourse, gate lounges, jet bridges, parked airliner.", "medium|vertical|day|airport" };
}

void terminalRegisterRules(int mapIndex) {
    MapDef tmp; terminalFillDef(tmp);
    PvpRules r;
    r.modeMask = 7;
    for (auto& p : tmp.teamA) { PvpSpawn s; s.pos = p; s.yaw = 3.14159265f; r.team[0].push_back(s); }     // forward = (-sin yaw, -cos yaw): pi faces +z
    for (auto& p : tmp.teamB) { PvpSpawn s; s.pos = p; s.yaw = 0.0f; r.team[1].push_back(s); }
    for (auto& p : tmp.ffaSpawns) { PvpSpawn s; s.pos = p; r.ffa.push_back(s); }
    // fallback tier: quiet corners of the baggage hall and the far lane
    for (Vec3 p : { Vec3(-46, 0, -17), Vec3(-46, 0, 17), Vec3(40, 0, -33.5f), Vec3(40, 0, 33.5f) }) { PvpSpawn s; s.pos = p; r.fallback.push_back(s); }
    char nm = 'A';
    for (auto& p : tmp.domPoints) { PvpPoint pt; pt.pos = p; pt.radius = 4.0f; pt.name = nm++; r.points.push_back(pt); }
    r.scoreLimit[PVP_TDM] = 60; r.scoreLimit[PVP_FFA] = 25; r.scoreLimit[PVP_DOM] = 150;
    pvpRegisterRules(mapIndex, r);
}

// ---------------------------------------------------------------------------------------------------------------- build
static void dressing(LevelKit& k, Game& g) {
    auto P = [&](float x, float y, float z, int axis, float w, float h, V3 c, float e = 1.0f) { k.poster(V3(x, y, z), axis, w, h, c, e); };
    for (int s = -1; s <= 1; s += 2) {     // s = -1 north, +1 south
        const float fz = (float)s;
        const int toS = s < 0 ? 2 : 3, toN = s < 0 ? 3 : 2;    // axis facing the map centre / the outside
        // ---- flight boards and gate signs (original fictional names: HALVERN FIELD, NORTHWIND AIR)
        P(-37.84f, 4.2f, fz * 6.0f, 0, 3.6f, 1.1f, V3(0.95f, 0.62f, 0.10f));                 // concourse west wall: departures board
        P(-37.84f, 4.2f, fz * 2.0f, 0, 3.6f, 1.1f, V3(0.95f, 0.62f, 0.10f));
        P(-37.84f, 3.0f, fz * 6.0f, 0, 3.0f, 0.25f, V3(0.9f, 0.9f, 0.85f));
        P(-24.0f, 4.6f, fz * 11.84f, toS, 8.0f, 0.9f, V3(0.18f, 0.30f, 0.52f));               // HALVERN GATES band over the security lane opening
        P(-24.0f, 4.1f, fz * 11.84f, toS, 4.0f, 0.2f, V3(0.9f, 0.88f, 0.76f));
        P(-9.78f, 4.4f, fz * 16.0f, 0, 5.0f, 0.8f, V3(0.18f, 0.30f, 0.52f));                  // GATE band on the lounge window piers (facing the lounge)
        P(-37.84f, 3.8f, fz * 21.0f, 0, 5.0f, 0.9f, V3(0.18f, 0.42f, 0.40f));
        P(-23.0f, 4.0f, fz * 29.84f, toN == 2 ? 3 : 2, 6.0f, 0.9f, V3(0.84f, 0.74f, 0.30f));
        // ---- opaque signage panels breaking the facade glass (outside face)
        P(-9.78f, 5.2f, fz * 4.5f, 1, 4.6f, 0.9f, V3(0.18f, 0.30f, 0.52f));
        P(-9.78f, 5.2f, fz * 16.0f, 1, 5.6f, 0.9f, V3(0.84f, 0.76f, 0.30f));
        // ---- tilt: dust decals on the polished floor
        k.plane(MAT_WHITE, V3(-25, 0, fz * 7.0f), 2.4f, 1.4f, V3(0.60f, 0.58f, 0.54f), 1.0f, 0.03f);
        k.plane(MAT_WHITE, V3(-18, 0, fz * 19.0f), 3.0f, 1.6f, V3(0.62f, 0.60f, 0.56f), 1.0f, 0.03f);
        // ---- apron markings: stand lead-in lines, safety zone box, taxi line
        k.plane(MAT_WHITE, V3(10, 0, fz * 8.0f), 8.0f, 0.2f, yellow, 1.0f, 0.03f);
        k.plane(MAT_WHITE, V3(26, 0, fz * 16.5f), 40.0f, 0.2f, V3(0.9f, 0.9f, 0.88f), 1.0f, 0.03f);
        k.plane(MAT_WHITE, V3(6.0f, 0, fz * 10.0f), 0.2f, 20.0f, V3(0.9f, 0.9f, 0.88f), 1.0f, 0.03f);
        k.plane(MAT_WHITE, V3(12, 0, fz * 33.0f), 0.2f, 5.0f, yellow, 1.0f, 0.03f);
        k.plane(MAT_WHITE, V3(30, 0, fz * 33.0f), 0.2f, 5.0f, yellow, 1.0f, 0.03f);
        // ---- hoarding paint (stand numbers as colour blocks)
        P(2.0f - 0.17f, 1.9f, fz * 18.5f, 1, 5.0f, 1.0f, V3(0.18f, 0.30f, 0.52f));
        P(2.0f + 0.17f, 1.9f, fz * 18.5f, 0, 5.0f, 1.0f, V3(0.84f, 0.76f, 0.30f));
        P(3.0f - 0.17f, 1.9f, fz * 9.5f, 1, 3.6f, 1.0f, V3(0.18f, 0.42f, 0.40f));
        P(0.0f, 2.2f, fz * 30.2f + (s < 0 ? 0.0f : 0.0f) + (s < 0 ? 0.21f : -0.21f), s < 0 ? 3 : 2, 10.0f, 1.0f, V3(0.84f, 0.76f, 0.30f));     // lane divider, apron side
        P(-5.5f, 2.2f, fz * 30.2f + (s < 0 ? 0.21f : -0.21f), s < 0 ? 2 : 3, 6.0f, 0.8f, V3(0.60f, 0.20f, 0.16f));                                // lane side marker
        // ---- terminal glass frames (mullions break the pane visually)
        for (float zz : { -18.6f, -16.8f, -15.0f, -13.0f }) k.box(MAT_METAL, V3(-10.0f, 2.75f, fz * (-zz)), V3(0.16f, 3.7f, 0.12f), V3(0.30f, 0.32f, 0.34f), false, 1.0f);
        for (float zz : { -6.4f, -4.9f, -3.5f, -2.2f }) k.box(MAT_METAL, V3(-10.0f, 2.4f, fz * (-zz)), V3(0.16f, 4.8f, 0.12f), V3(0.30f, 0.32f, 0.34f), false, 1.0f);
        // ---- ceiling trusses over the concourse (visual only)
        for (float x = -35.0f; x <= -12.0f; x += 6.0f) k.boxM(MAT_METAL, Mat4::translation(V3(x, 5.5f, fz * 6.0f)), V3(0.25f, 0.5f, 12.0f), steelC, 1.0f);
        // ---- lighting strips
        for (float x : { -34.0f, -24.0f, -14.0f }) k.fluoStrip(V3(x, 6.2f, fz * 6.0f), 6.0f, false, 0.0f, true, false, 3.0f);
        for (float x : { -30.0f, -18.0f }) k.fluoStrip(V3(x, 6.2f, fz * 21.0f), 6.0f, false, 0.0f, true, false, 3.0f);
        k.fluoStrip(V3(-44.0f, 6.2f, fz * 15.0f), 8.0f, false, 0.0f, true, false, 3.0f);
        g.lamps.push_back({ V3(-24, 5.0f, fz * 5.0f), V3(1.0f, 0.97f, 0.90f) });
        g.lamps.push_back({ V3(-24, 5.0f, fz * 20.0f), V3(1.0f, 0.97f, 0.90f) });
        g.lamps.push_back({ V3(-44, 5.0f, fz * 12.0f), V3(0.95f, 0.97f, 1.0f) });
        // ---- mezzanine rails (open south edge and west edge)
        k.railing(V3(-26.4f, 3.2f, fz * 23.0f), V3(-10.4f, 3.2f, fz * 23.0f), 1.0f, steelC);
        k.railing(V3(-29.9f, 3.2f, fz * 29.8f), V3(-29.9f, 3.2f, fz * 23.0f), 1.0f, steelC);
        // ---- bridge: cab canopy visual and the rotunda sign
        k.boxM(MAT_METAL, Mat4::translation(V3(1.8f, 4.5f, fz * 26.5f)), V3(1.0f, 1.8f, 3.6f), V3(0.82f, 0.82f, 0.84f), 1.0f);
        P(3.0f, 5.3f, fz * 24.7f, s < 0 ? 3 : 2, 2.4f, 0.4f, V3(0.84f, 0.76f, 0.30f));
        // ---- aircraft: window row, door, livery stripe, tail fin colours, engine intake (visual), wing flap lines
        for (float x = 18.0f; x <= 34.0f; x += 1.6f) P(x, 2.9f, fz * 2.12f, toN, 0.5f, 0.45f, V3(0.08f, 0.10f, 0.14f), 1.0f);
        P(26.0f, 1.8f, fz * 2.12f, toN, 16.0f, 0.18f, V3(0.18f, 0.30f, 0.52f));
        P(19.2f, 1.2f, fz * 2.13f, toN, 1.3f, 2.0f, V3(0.60f, 0.62f, 0.66f));
        P(26.0f, 1.8f, fz * 2.13f, toN, 12.0f, 0.5f, V3(0.76f, 0.20f, 0.16f));
        k.tube(MAT_METAL, V3(19.0f, 1.3f, fz * 6.6f), V3(22.0f, 1.3f, fz * 6.6f), 0.70f, V3(0.78f, 0.80f, 0.84f), false, 14, true);
        k.tube(MAT_METAL, V3(18.8f, 1.3f, fz * 6.6f), V3(19.4f, 1.3f, fz * 6.6f), 0.50f, V3(0.12f, 0.12f, 0.14f), false, 12, true);
        k.boxM(MAT_METAL, Mat4::translation(V3(41.0f, 3.0f, fz * 1.6f)), V3(2.4f, 0.12f, 2.6f), V3(0.86f, 0.88f, 0.92f), 1.0f);     // tailplane
        // ---- lamp masts on the apron
        k.lampPost(V3(12.0f, 0, fz * 25.0f), 6.0f, V3(1.0f, 0.97f, 0.88f), false);
        k.lampPost(V3(38.0f, 0, fz * 26.0f), 6.0f, V3(1.0f, 0.97f, 0.88f), false);
        // ---- apron bollards and bins
        k.bollard(V3(-8.5f, 0, fz * 8.0f), 0.9f, V3(0.9f, 0.76f, 0.2f)); k.bollard(V3(-8.5f, 0, fz * 22.0f), 0.9f, V3(0.9f, 0.76f, 0.2f));
        k.trashBin(V3(-9.2f, 0, fz * 11.0f));
    }
    // sign over the apron entrance of the concourse (fictional field name)
    P(-9.6f, 5.6f, 0.0f, 0, 4.0f, 1.0f, V3(0.18f, 0.30f, 0.52f));
    // east end: chain-link fence (see-through, bullets pass, stops walkers and the nav)
    k.chainlink(V3(49.6f, 0, -35.0f), V3(49.6f, 0, 35.0f), 2.4f, {}, true);
    // glass: the pane colliders carry the vision / bullet flags (the renderer has no alpha, so the pane is drawn as a tinted slab)
    for (int s = -1; s <= 1; s += 2) for (const Pane& p : kPanes) {
        float za = s < 0 ? p.z0 : -p.z1, zb = s < 0 ? p.z1 : -p.z0;
        V3 c(-10.0f, (p.y0 + p.y1) * 0.5f, (za + zb) * 0.5f), sz(0.06f, p.y1 - p.y0, zb - za);
        k.box(MAT_WHITE, c, sz, glassC, true, 1.0f);
        k.col.back().mn = c - sz * 0.5f; k.col.back().mx = c + sz * 0.5f;
        k.col.back().flags = p.kind == 0 ? CFP_GLASS_SOLID : CFP_GLASS_SHOOT;
    }
}

void terminalBuild(Game& g) {
    std::vector<GeoItem> items = terminalManifest();
    { std::vector<std::string> probs; int n = validateManifest(items, &probs); if (n) { for (auto& p : probs) logLine("[terminal] manifest problem: %s", p.c_str()); } }
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x7E41A1u;
    g.trav.clear();
    buildManifest(k, items);
    dressing(k, g);
    g.trav.addSafetyFloor(-60.0f, -48.0f, 60.0f, 48.0f, -0.6f);
    k.finish(g.levelMeshes);
    int tris = 0, calls = 0; for (int i = 0; i < MAT_COUNT; i++) { tris += (int)k.mb[i].indices.size() / 3; if (!k.mb[i].indices.empty()) calls++; }
    g_tmTriangles = tris; g_tmDrawCalls = calls; g_tmColliders = (int)g.colliders.size();
    logLine("[level terminal] triangles=%d drawCalls=%d colliders=%d lamps=%d", tris, calls, (int)g.colliders.size(), (int)g.lamps.size());
}
