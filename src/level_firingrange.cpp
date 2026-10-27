// DUSTLINE RANGE (key "firingrange") - 84 x 64 m military training compound for TDM / FFA / Domination and survival / zombie.
// Layout reference: COD-inspired "Firing Range" (central watchtower with ladder, broad main road, shoot-house, container lane, dirt-road flank).
// Original geometry, names, signage and materials; all dimensions are estimates scaled to the engine (player 1.8 m, riser 0.3 m).
//
// Plan (x east, z south, y up; playable x in [-42,42], z in [-32,32]; perimeter wall inner face at +-41 / +-31).
// The whole layout is built for the NORTH half (z <= 0) and rotated 180 degrees about the origin for the south half, so both
// teams get identical routes; only the watchtower sits on the axis (itself 4-fold symmetric apart from the ladder).
//   * spawn compounds   NW (team ALPHA) and SE (team BRAVO): 12 x 14 m walled yards, two exits each, screens behind the exits
//   * main road         x in [-7,7]: APC wreck, plywood firing-line screens, sandbag nests; never one straight lane
//   * watchtower        centre: ground room (two doors, equipment rack) + deck at 3.3 m via ladder + glazed cabin (domination B)
//   * container yard    NW / SE interior: 5 loaded containers + one hollow ambush container (domination A / C)
//   * shoot house       NE / SW: two floors, 4 entrances, 14 windows, stair with landing, rails around the stair hole
//   * dirt flank        perimeter ring behind plywood / corrugated screens and sheds, reconnects to the road and the houses
#define private public     // the registry build function reaches Game internals (same trick as level_maptest.cpp)
#include "game.h"
#undef private
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <string>
#include <cstdio>
#include <cstdlib>

int g_frTris = 0, g_frVerts = 0, g_frDraws = 0;      // builder stats for the self-test

namespace {
typedef Vec3 V3;
struct Op { float a, b, y0, y1; };
const V3 plyC(0.68f, 0.54f, 0.34f), corrC(0.52f, 0.56f, 0.55f), concW(0.60f, 0.60f, 0.57f), concD(0.45f, 0.46f, 0.45f), earth(0.57f, 0.50f, 0.40f),
         steel(0.40f, 0.45f, 0.50f), olive(0.36f, 0.42f, 0.30f), sandC(0.64f, 0.58f, 0.43f), safety(1.10f, 0.86f, 0.18f), houseC(0.62f, 0.58f, 0.50f),
         cRed(0.58f, 0.22f, 0.18f), cBlue(0.22f, 0.33f, 0.52f), cGreen(0.24f, 0.42f, 0.30f), cOrange(0.76f, 0.44f, 0.18f), cGrey(0.46f, 0.49f, 0.52f), cTeal(0.18f, 0.40f, 0.42f);
const float CL = 6.1f, CW = 2.44f, CH = 2.6f;

typedef std::function<void(LevelKit&, int)> Deco;      // second arg: +1 north half as authored, -1 rotated 180 degrees

struct Builder {
    std::vector<GeoItem> V;
    std::vector<Deco> deco;
    int n = 0;
    GeoItem* mk(const char* pre, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        char id[64]; snprintf(id, sizeof id, "fr_%s_%d", pre, n++);
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    // wall along x from xa to xb at z; ops are in world x coordinates (y relative to the wall base)
    GeoItem* wx(const char* pre, float xa, float xb, float z, float y0, float h, float th, int mat, V3 col, std::vector<Op> ops = {}) {
        GeoItem* g = mk(pre, GC_WALL, GK_WALL, V3((xa + xb) * 0.5f, y0, z), 0, V3(xb - xa, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - xa, o.b - xa, o.y0, o.y1 });
        return g;
    }
    GeoItem* wz(const char* pre, float za, float zb, float x, float y0, float h, float th, int mat, V3 col, std::vector<Op> ops = {}) {
        GeoItem* g = mk(pre, GC_WALL, GK_WALL, V3(x, y0, (za + zb) * 0.5f), 90, V3(zb - za, h, th), mat, col);
        for (auto& o : ops) g->ops.push_back({ o.a - za, o.b - za, o.y0, o.y1 });
        return g;
    }
    static Op door(float a, float b) { return { a, b, 0, 2.2f }; }
    static Op win(float a, float b) { return { a, b, 1.0f, 2.1f }; }
    // slab with top face at yTop covering [x0,x1] x [z0,z1]
    void slab(const char* pre, float x0, float x1, float z0, float z1, float yTop, float th, int mat, V3 col) {
        mk(pre, GC_FLOOR, GK_SLAB, V3((x0 + x1) * 0.5f, yTop, (z0 + z1) * 0.5f), 0, V3(x1 - x0, th, z1 - z0), mat, col);
    }
    // hollow container: openDir -1/+1 = which long-axis end is open (0 none); doorSide -1/+1 = long side with a door
    void hollow(float cx, float cz, bool alongX, int openDir, int doorSide, float doorOff, V3 col) {
        const float yawL = alongX ? 0.0f : 90.0f, yawE = alongX ? 90.0f : 0.0f, T = 0.12f, WH = CH - T;
        for (int s = -1; s <= 1; s += 2) {
            V3 p = alongX ? V3(cx, 0, cz + s * (CW * 0.5f - T * 0.5f)) : V3(cx + s * (CW * 0.5f - T * 0.5f), 0, cz);
            GeoItem* g = mk("hc", GC_WALL, GK_WALL, p, yawL, V3(CL, WH, T), MAT_METAL, col * 0.85f);
            if (doorSide == s) g->ops.push_back({ doorOff, doorOff + 1.4f, 0, 2.2f });
        }
        for (int e = -1; e <= 1; e += 2) {
            if (openDir == e) continue;
            V3 p = alongX ? V3(cx + e * (CL * 0.5f - T * 0.5f), 0, cz) : V3(cx, 0, cz + e * (CL * 0.5f - T * 0.5f));
            mk("hc", GC_WALL, GK_WALL, p, yawE, V3(CW - 2 * T, WH, T), MAT_METAL, col * 0.78f);
        }
        mk("hcr", GC_WALL, GK_SLAB, V3(cx, CH, cz), yawL, V3(CL, T, CW), MAT_METAL, col * 0.92f);
        GeoItem* f = mk("hcf", GC_FLOOR, GK_SLAB, V3(cx, 0.03f, cz), yawL, V3(CL - 0.2f, 0.02f, CW - 0.2f), MAT_METAL, V3(0.20f, 0.21f, 0.22f));
        f->flags = GF_VISUAL_ONLY;
    }
};
inline V3 R(V3 p, int s) { return V3(p.x * s, p.y, p.z * s); }
inline int RA(int axis, int s) { return s > 0 ? axis : (axis ^ 1); }     // poster facing axis under rot180
}

void buildLevelFiringRange(Game& g) {
    Builder B;
    auto& V = B.V;
    auto mk = [&](const char* pre, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return B.mk(pre, c, k, pos, yaw, dim, mat, col); };
    typedef Builder BB;

    // ================================================================== ground, perimeter, road (unique items, not mirrored)
    { auto* q = mk("ground", GC_FLOOR, GK_SLAB, V3(0, 0, 0), 0, V3(130, 0.2f, 130), MAT_GROUND, V3(0.60f, 0.52f, 0.40f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("road", GC_FLOOR, GK_SLAB, V3(0, 0.012f, 0), 0, V3(13, 0.1f, 62), MAT_ASPHALT, V3(0.66f, 0.67f, 0.68f)); q->flags = GF_VISUAL_ONLY; q->notes = "main road, asphalt look, no collider"; }
    { auto* q = mk("dirtN", GC_FLOOR, GK_SLAB, V3(0, 0.008f, -27.5f), 0, V3(80, 0.1f, 7), MAT_SAND, V3(0.74f, 0.64f, 0.46f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("dirtS", GC_FLOOR, GK_SLAB, V3(0, 0.008f, 27.5f), 0, V3(80, 0.1f, 7), MAT_SAND, V3(0.74f, 0.64f, 0.46f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("dirtE", GC_FLOOR, GK_SLAB, V3(37.5f, 0.008f, 0), 0, V3(7, 0.1f, 50), MAT_SAND, V3(0.74f, 0.64f, 0.46f)); q->flags = GF_VISUAL_ONLY; }
    { auto* q = mk("dirtW", GC_FLOOR, GK_SLAB, V3(-37.5f, 0.008f, 0), 0, V3(7, 0.1f, 50), MAT_SAND, V3(0.74f, 0.64f, 0.46f)); q->flags = GF_VISUAL_ONLY; }
    mk("per_n", GC_WALL, GK_WALL, V3(0, 0, -31.5f), 0, V3(86, 3.0f, 1.0f), MAT_CONCRETE, earth * 0.9f)->notes = "perimeter berm wall, inner face z -31";
    mk("per_s", GC_WALL, GK_WALL, V3(0, 0, 31.5f), 0, V3(86, 3.0f, 1.0f), MAT_CONCRETE, earth * 0.9f);
    mk("per_w", GC_WALL, GK_WALL, V3(-41.5f, 0, 0), 90, V3(62, 3.0f, 1.0f), MAT_CONCRETE, earth * 0.9f);
    mk("per_e", GC_WALL, GK_WALL, V3(41.5f, 0, 0), 90, V3(62, 3.0f, 1.0f), MAT_CONCRETE, earth * 0.9f);

    // ================================================================== WATCHTOWER (centre)
    {
        // ground room: footprint outer +-3.0, wall 3.0 high; doors west/east, slit windows north/south
        auto* t = mk("tower", GC_WALL, GK_HOUSE, V3(0, 0, 0), 0, V3(6.3f, 3.0f, 6.3f), MAT_CONCRETE, concW);
        t->param = 0;
        t->ops = { { 2.15f, 4.15f, 0, 2.3f, 2 }, { 2.15f, 4.15f, 0, 2.3f, 3 }, { 0.95f, 1.95f, 1.2f, 2.0f, 0 }, { 4.35f, 5.35f, 1.2f, 2.0f, 1 } };
        t->notes = "tower ground room x,z +-3.3 (inner face 3.0): doors W/E 2.0 m, slits N/S (sill 1.2); deck slab on top at y 3.3";
        mk("tower_deck", GC_FLOOR, GK_SLAB, V3(0, 3.3f, 0), 0, V3(6.6f, 0.3f, 6.6f), MAT_CONCRETE, concD)->notes = "deck top y 3.3, ladder on the south face";
        mk("tower_rack", GC_COVER, GK_BOX, V3(-1.4f, 0, 0), 0, V3(0.5f, 2.0f, 2.2f), MAT_METAL, steel)->notes = "equipment rack: blocks the door-to-door line, keeps the centre free";
        mk("tower_rack2", GC_COVER, GK_BOX, V3(1.4f, 0, 0), 0, V3(0.5f, 2.0f, 2.2f), MAT_METAL, steel * 0.9f)->notes = "second rack: keeps the room point-symmetric (equal travel time for both teams)";
        mk("tower_crate1", GC_COVER, GK_CRATE, V3(1.9f, 0, -2.0f), 20, V3(1.0f, 1, 1), MAT_WOOD, plyC);
        mk("tower_crate2", GC_COVER, GK_CRATE, V3(-1.9f, 0, 2.0f), 20, V3(1.0f, 1, 1), MAT_WOOD, plyC * 0.9f);
        // parapet (1.0 m) round the deck edge, open 1.4 m at the ladder head
        mk("tp_n", GC_WALL, GK_WALL, V3(0, 3.3f, -3.2f), 0, V3(6.4f, 1.0f, 0.2f), MAT_CONCRETE, concW);
        mk("tp_w", GC_WALL, GK_WALL, V3(-3.2f, 3.3f, 0), 90, V3(6.4f, 1.0f, 0.2f), MAT_CONCRETE, concW);
        mk("tp_e", GC_WALL, GK_WALL, V3(3.2f, 3.3f, 0), 90, V3(6.4f, 1.0f, 0.2f), MAT_CONCRETE, concW);
        mk("tp_s1", GC_WALL, GK_WALL, V3(-2.0f, 3.3f, 3.2f), 0, V3(2.4f, 1.0f, 0.2f), MAT_CONCRETE, concW);
        mk("tp_s2", GC_WALL, GK_WALL, V3(2.0f, 3.3f, 3.2f), 0, V3(2.4f, 1.0f, 0.2f), MAT_CONCRETE, concW);
        // lookout cabin 3.6 m square, 2.4 m walls, 1.0 m sills: limited windows, door south
        B.wx("tc_n", -1.9f, 1.9f, -1.7f, 3.3f, 2.4f, 0.2f, MAT_WOOD, olive, { BB::win(-1.0f, 0.2f) });
        B.wx("tc_s", -1.9f, 1.9f, 1.7f, 3.3f, 2.4f, 0.2f, MAT_WOOD, olive, { BB::door(-0.8f, 0.8f) });
        B.wz("tc_w", -1.7f, 1.7f, -1.7f, 3.3f, 2.4f, 0.2f, MAT_WOOD, olive, { BB::win(-0.6f, 0.8f) });
        B.wz("tc_e", -1.7f, 1.7f, 1.7f, 3.3f, 2.4f, 0.2f, MAT_WOOD, olive, { BB::win(-1.2f, 0.2f) });
        mk("tc_roof", GC_WALL, GK_SLAB, V3(0, 5.9f, 0), 0, V3(4.2f, 0.2f, 4.2f), MAT_METAL, steel);
        mk("tc_crate", GC_COVER, GK_BOX, V3(0.9f, 3.3f, -0.9f), 0, V3(0.8f, 0.9f, 0.8f), MAT_WOOD, plyC)->notes = "ammo box inside the cabin";
        { auto* l = mk("tower_ladder", GC_PROP, GK_LADDER, V3(0, 0, 3.3f), 90, V3(0.5f, 3.3f, 0.1f), MAT_METAL, sandC); l->flags = 0; l->notes = "ladder to the deck, climber faces -z"; }
        { auto* v = mk("dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 0), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    }
    B.deco.push_back([=](LevelKit& k, int s) { (void)s;
        k.tube(MAT_METAL, V3(1.6f, 5.9f, 1.6f), V3(1.6f, 9.4f, 1.6f), 0.05f, V3(0.55f, 0.18f, 0.15f), false, 8);       // radio mast (landmark)
        k.box(MAT_WHITE, V3(1.6f, 9.0f, 1.6f), V3(0.9f, 0.14f, 0.05f), V3(0.85f, 0.2f, 0.12f), false, 1.0f);           // pennant
        k.poster(V3(0.0f, 2.45f, 3.32f), 2, 2.4f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);                                 // ground-floor sign band over the ladder
        k.poster(V3(0.0f, 2.45f, -3.32f), 3, 2.4f, 0.5f, V3(0.9f, 0.78f, 0.15f), 1.0f);
        k.poster(V3(3.32f, 2.6f, 0.0f), 0, 1.6f, 0.5f, V3(0.2f, 0.45f, 0.75f), 1.0f);
        k.poster(V3(-3.32f, 2.6f, 0.0f), 1, 1.6f, 0.5f, V3(0.75f, 0.2f, 0.18f), 1.0f);
        for (int i = 0; i < 4; i++) {            // yellow-black hazard bands on the deck edge
            float a = -2.4f + i * 1.6f;
            k.plane(MAT_WHITE, V3(a, 0, 2.95f), 0.8f, 0.14f, V3(1.1f, 0.85f, 0.15f), 1.0f, 3.31f);
            k.plane(MAT_WHITE, V3(a, 0, -2.95f), 0.8f, 0.14f, V3(1.1f, 0.85f, 0.15f), 1.0f, 3.31f);
        }
    });

    // ================================================================== NORTH HALF (rotated 180 deg afterwards)
    size_t h0 = V.size();
    // ---------------------------------------------------------------- spawn compound A (NW): x -41..-29, z -31..-17
    {
        B.wz("sc_e", -31.0f, -17.0f, -29.0f, 0, 2.8f, 0.4f, MAT_CONCRETE, concW, { BB::door(-27.0f, -24.0f) });
        B.wx("sc_s", -41.0f, -28.8f, -17.0f, 0, 2.8f, 0.4f, MAT_CONCRETE, concW, { BB::door(-38.0f, -35.0f) });
        mk("sc_scr1", GC_COVER, GK_WALL, V3(-31.6f, 0, -25.0f), 90, V3(3.2f, 2.4f, 0.2f), MAT_WOOD, plyC)->notes = "screen behind the east exit";
        mk("sc_scr2", GC_COVER, GK_WALL, V3(-36.5f, 0, -19.4f), 0, V3(3.4f, 2.4f, 0.2f), MAT_WOOD, plyC)->notes = "screen behind the south exit";
        mk("sc_crate1", GC_COVER, GK_CRATE, V3(-39.4f, 0, -26.4f), 12, V3(1.2f, 1, 1), MAT_WOOD, plyC);
        mk("sc_locker", GC_COVER, GK_BOX, V3(-34.0f, 0, -30.3f), 0, V3(2.6f, 1.3f, 0.7f), MAT_METAL, olive)->notes = "equipment lockers along the north wall";
        { auto* v = mk("safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-35, 1.4f, -24), 0, V3(12, 2.8f, 14), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
        B.deco.push_back([=](LevelKit& k, int s) {
            k.tireStack(R(V3(-39.6f, 0, -22.0f), s), 3);
            k.barrel(R(V3(-40.0f, 0, -29.8f), s), 1, true);
            k.cableSpool(R(V3(-30.6f, 0, -29.6f), s));
            k.poster(R(V3(-28.78f, 2.3f, -20.0f), s), RA(1, s), 3.0f, 0.55f, V3(0.2f, 0.45f, 0.75f), 1.0f);     // ALPHA yard plate (east wall, inner face)
            k.poster(R(V3(-40.78f, 2.0f, -24.0f), s), RA(0, s), 3.4f, 0.6f, V3(0.9f, 0.78f, 0.15f), 1.0f);
            k.lampPost(R(V3(-30.0f, 0, -18.6f), s), 4.2f, V3(1.3f, 1.2f, 0.95f), false);
        });
    }
    // ---------------------------------------------------------------- north dirt lane (z -31..-24): serpentine screens, boundary with openings
    {
        const float zA = -29.25f, zB = -25.75f;
        const float xs[7] = { -24, -13, -2, 9, 20, 29, 37 };
        for (int i = 0; i < 7; i++) {
            bool a = (i % 2) == 0;
            mk("lane_scr", GC_COVER, GK_WALL, V3(xs[i], 0, a ? zA : zB), 90, V3(3.5f, 2.4f, 0.2f), MAT_WOOD, a ? plyC : plyC * 0.9f)->notes = "serpentine plywood screen, 3.5 m gap beside it";
        }
        // boundary z -23.6 between lane and the yards (3 openings, sheds fill the rest)
        B.wx("lb1", -29.0f, -19.0f, -23.6f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wx("lb2", -15.0f, -9.0f, -23.6f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wx("lb3", -1.0f, 5.0f, -23.6f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wx("lb4", 14.0f, 20.0f, -23.6f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wx("lb5", 26.0f, 34.0f, -23.6f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        // storage shed on the road side (x -9..-1, z -23.3..-17.3)
        { auto* s = mk("shed", GC_WALL, GK_HOUSE, V3(-5.0f, 0, -20.3f), 0, V3(8, 2.8f, 6), MAT_CONCRETE, houseC); s->param = 1;
          s->ops = { { 3.0f, 4.8f, 0, 2.2f, 1 }, { 2.5f, 4.1f, 0, 2.2f, 2 }, { 1.0f, 2.4f, 1.0f, 2.0f, 0 }, { 1.5f, 2.9f, 1.0f, 2.0f, 3 } };
          s->notes = "storage shed x -9..-1, z -23.3..-17.3: south door, west door, windows north + east"; }
        mk("shed_c1", GC_COVER, GK_BOX, V3(-6.6f, 0, -21.3f), 0, V3(1.6f, 1.0f, 0.9f), MAT_WOOD, plyC)->notes = "workbench";
        mk("shed_c2", GC_COVER, GK_CRATE, V3(-2.5f, 0, -18.6f), 25, V3(1.0f, 1, 1), MAT_WOOD, plyC);
        // shower block (x 9..14, z -23.3..-19.8): two doors, roofed
        { auto* s = mk("shower", GC_WALL, GK_HOUSE, V3(11.5f, 0, -21.55f), 0, V3(5, 2.6f, 3.5f), MAT_CONCRETE, houseC * 0.95f); s->param = 1;
          s->ops = { { 1.3f, 3.1f, 0, 2.2f, 0 }, { 1.9f, 3.7f, 0, 2.2f, 1 }, { 0.6f, 1.8f, 1.0f, 1.9f, 3 } };
          s->notes = "shower block x 9..14: doors north + south, small window east"; }
    }
    // ---------------------------------------------------------------- container yard (NW): dominates A
    {
        mk("cy1", GC_COVER, GK_CONTAINER, V3(-22.5f, 0, -17.2f), 0, V3(CL, CH, CW), MAT_METAL, cRed);
        mk("cy2", GC_COVER, GK_CONTAINER, V3(-14.5f, 0, -18.0f), 90, V3(CL, CH, CW), MAT_METAL, cBlue);
        mk("cy3", GC_COVER, GK_CONTAINER, V3(-20.0f, 0, -12.0f), 90, V3(CL, CH, CW), MAT_METAL, cGreen);
        mk("cy4", GC_COVER, GK_CONTAINER, V3(-13.2f, 0, -10.6f), 0, V3(CL, CH, CW), MAT_METAL, cOrange);
        B.hollow(-25.2f, -9.0f, false, 1, -1, 1.2f, cTeal);
        mk("cy_box1", GC_COVER, GK_BOX, V3(-16.6f, 0, -16.6f), 0, V3(1.8f, 1.1f, 0.9f), MAT_WOOD, plyC)->notes = "pallet stack, dom A cover";
        mk("cy_crate", GC_COVER, GK_CRATE, V3(-17.4f, 0, -7.4f), 33, V3(1.2f, 1, 1), MAT_WOOD, plyC);
        mk("cy_sand", GC_COVER, GK_SANDBAG_CLUSTER, V3(-8.6f, 0, -8.4f), 90, V3(3, 1, 3), MAT_WHITE, sandC)->param = 0;
        mk("cy_jersey", GC_COVER, GK_JERSEY, V3(-22.0f, 0, -3.6f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concW);
        { auto* v = mk("dom_a", GC_VOLUME, GK_VOL_DOM, V3(-17, 1, -13.5f), 0, V3(9, 2, 9), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
        B.deco.push_back([=](LevelKit& k, int s) {
            k.barrelStack(R(V3(-11.0f, 0, -20.4f), s), 3, 0.3f);
            k.pallet(R(V3(-19.0f, 0, -6.2f), s), 0.4f);
            k.poster(R(V3(-22.5f, 2.35f, -15.97f), s), RA(2, s), 2.6f, 0.45f, V3(0.9f, 0.78f, 0.15f), 1.0f);     // container stencil plates
            k.poster(R(V3(-13.28f, 2.35f, -18.0f), s), RA(0, s), 2.2f, 0.45f, V3(1.0f, 1.0f, 1.0f), 1.0f);
        });
    }
    // ---------------------------------------------------------------- west lane boundary (x -34) + storage strip x -34..-27
    {
        B.wz("wb1", -17.0f, -12.0f, -34.0f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wz("wb2", -8.0f, -2.0f, -34.0f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        { auto* s = mk("shedw", GC_WALL, GK_HOUSE, V3(-29.6f, 0, -11.6f), 0, V3(5, 2.8f, 5.5f), MAT_CONCRETE, houseC * 0.97f); s->param = 1;
          s->ops = { { 1.2f, 2.8f, 0, 2.2f, 0 }, { 1.5f, 3.1f, 0, 2.2f, 3 }, { 1.4f, 2.8f, 1.0f, 2.0f, 2 } };
          s->notes = "tool shed x -32..-27: north door, east door, west window"; }
        mk("shedw_c", GC_COVER, GK_BOX, V3(-30.3f, 0, -10.2f), 0, V3(1.4f, 1.0f, 0.8f), MAT_WOOD, plyC);
        mk("sw_nest", GC_COVER, GK_SANDBAG_CLUSTER, V3(-29.0f, 0, -4.4f), 0, V3(3, 1, 3), MAT_WHITE, sandC)->param = 1;
        mk("sw_scr", GC_COVER, GK_WALL, V3(-26.0f, 0, -2.2f), 0, V3(4.0f, 2.4f, 0.2f), MAT_WOOD, plyC)->notes = "plywood wall, breaks the west rows";
        B.deco.push_back([=](LevelKit& k, int s) {
            k.tireStack(R(V3(-37.5f, 0, -12.4f), s), 4);
            k.barrel(R(V3(-39.6f, 0, -6.8f), s), 2, true);
            k.crateStack(R(V3(-39.4f, 0, 0.9f), s), 1.1f, 0.2f, 2);
            k.dumpster(R(V3(-30.6f, 0, -7.4f), s), 1.57f, V3(0.2f, 0.34f, 0.26f));
        });
    }
    // ---------------------------------------------------------------- road (north half): APC wreck, plywood screens, nests, jersey, truck
    {
        mk("rd_apc", GC_COVER, GK_CAR, V3(-3.6f, 0, -10.0f), 90, V3(5.4f, 2.4f, 2.6f), MAT_METAL, V3(0.34f, 0.38f, 0.30f))->param = 5;
        mk("rd_scr2", GC_COVER, GK_WALL, V3(-8.0f, 0, -14.8f), 0, V3(5.0f, 2.4f, 0.2f), MAT_WOOD, plyC * 0.92f)->notes = "west shoulder screen (its rot180 copy covers the east shoulder in the south half)";
        mk("rd_nest", GC_COVER, GK_SANDBAG_CLUSTER, V3(4.2f, 0, -13.4f), 90, V3(3, 1, 3), MAT_WHITE, sandC)->param = 1;
        mk("rd_jersey1", GC_COVER, GK_JERSEY, V3(-3.0f, 0, -17.5f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concW);
        mk("rd_jersey2", GC_COVER, GK_JERSEY, V3(-3.0f, 0, -20.7f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concW);
        mk("rd_scr", GC_COVER, GK_WALL, V3(5.2f, 0, -16.5f), 0, V3(9.6f, 2.4f, 0.2f), MAT_WOOD, plyC)->notes = "tall plywood cover on the east half of the road";
        mk("rd_truck", GC_COVER, GK_CAR, V3(2.4f, 0, -27.5f), 90, V3(6.5f, 2.8f, 2.5f), MAT_METAL, V3(0.36f, 0.40f, 0.30f))->param = 4;
        // firing-line screens either side of the tower with target frames in front (rows -7..-3 get tall blockers on both sides)
        mk("fl_w", GC_COVER, GK_WALL, V3(-11.0f, 0, -5.0f), 90, V3(6.4f, 2.4f, 0.25f), MAT_WOOD, plyC)->notes = "firing-line screen west";
        mk("fl_e", GC_COVER, GK_WALL, V3(11.0f, 0, -5.0f), 90, V3(6.4f, 2.4f, 0.25f), MAT_WOOD, plyC)->notes = "firing-line screen east";
        B.deco.push_back([=](LevelKit& k, int s) {
            // painted road markings
            k.plane(MAT_WHITE, R(V3(0, 0, -15.0f), s), 0.16f, 14.0f, V3(0.88f, 0.84f, 0.5f), 1.0f, 0.03f);
            k.plane(MAT_WHITE, R(V3(-5.8f, 0, -15.0f), s), 0.14f, 28.0f, V3(0.85f, 0.85f, 0.85f), 1.0f, 0.03f);
            k.plane(MAT_WHITE, R(V3(5.8f, 0, -15.0f), s), 0.14f, 28.0f, V3(0.85f, 0.85f, 0.85f), 1.0f, 0.03f);
            k.plane(MAT_WHITE, R(V3(0, 0, -5.4f), s), 11.0f, 0.4f, V3(1.0f, 0.85f, 0.2f), 1.0f, 0.03f);          // stop line
            k.plane(MAT_WHITE, R(V3(-3.6f, 0, -10.0f), s), 6.2f, 3.4f, V3(0.12f, 0.12f, 0.13f), 1.0f, 0.025f);    // oil under the wreck
            k.barrel(R(V3(5.4f, 0, -9.4f), s), 0, true);
            k.barrel(R(V3(5.9f, 0, -8.7f), s), 2, true);
            k.crate(R(V3(-5.6f, 0, -14.6f), s) + V3(0, 0.55f, 0), 1.1f, 0.4f, true);
            k.bollard(R(V3(-6.6f, 0, -22.4f), s), 0.9f, V3(0.9f, 0.75f, 0.15f));
            k.bollard(R(V3(6.6f, 0, -22.4f), s), 0.9f, V3(0.9f, 0.75f, 0.15f));
            // target frames on the firing line (thin collider, paper board + posts)
            for (int i = -1; i <= 1; i += 2) {
                V3 c = R(V3(i * 11.0f, 0, -8.7f), s);
                k.box(MAT_METAL, c + V3(-0.5f, 0.9f, 0), V3(0.08f, 1.8f, 0.08f), steel, false, 1.0f);
                k.box(MAT_METAL, c + V3(0.5f, 0.9f, 0), V3(0.08f, 1.8f, 0.08f), steel, false, 1.0f);
                k.box(MAT_WHITE, c + V3(0, 1.3f, 0), V3(1.0f, 1.3f, 0.05f), V3(0.9f, 0.88f, 0.78f), true, 1.0f);
                k.box(MAT_WHITE, c + V3(0, 1.3f, s * -0.03f), V3(0.5f, 0.6f, 0.05f), V3(0.75f, 0.12f, 0.1f), false, 1.0f);
            }
        });
    }
    // ---------------------------------------------------------------- east lane boundary (x 34) + training ground
    {
        B.wz("eb1", -24.0f, -14.5f, 34.0f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        B.wz("eb2", -10.5f, -2.0f, 34.0f, 0, 2.4f, 0.3f, MAT_METAL, corrC);
        mk("ts_nest", GC_COVER, GK_SANDBAG_CLUSTER, V3(8.8f, 0, -12.0f), 0, V3(3, 1, 3), MAT_WHITE, sandC)->param = 2;
        mk("ts_crate", GC_COVER, GK_CRATE, V3(13.2f, 0, -8.0f), 15, V3(1.1f, 1, 1), MAT_WOOD, plyC);
        mk("fl_c", GC_COVER, GK_WALL, V3(14.0f, 0, 0.0f), 90, V3(3.0f, 2.4f, 0.25f), MAT_WOOD, plyC)->notes = "centre berm screen east (rot180 copy west): breaks the z=0 row";
        mk("ts_scr", GC_COVER, GK_WALL, V3(14.0f, 0, -16.0f), 90, V3(3.0f, 2.4f, 0.2f), MAT_WOOD, plyC);
        mk("el_cont", GC_COVER, GK_CONTAINER, V3(38.0f, 0, -8.0f), 90, V3(CL, CH, CW), MAT_METAL, cGrey)->notes = "single container in the east lane, 2.4 m passage beside it";
        mk("el_jersey", GC_COVER, GK_JERSEY, V3(36.5f, 0, -18.0f), 0, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, concW);
        mk("el_scr1", GC_COVER, GK_WALL, V3(40.0f, 0, -4.6f), 0, V3(2.6f, 2.4f, 0.2f), MAT_WOOD, plyC)->notes = "tall screen at the east edge of the lane";
        mk("el_scr2", GC_COVER, GK_WALL, V3(35.8f, 0, -16.5f), 0, V3(3.4f, 2.4f, 0.2f), MAT_WOOD, plyC * 0.92f);
        mk("el_nest", GC_COVER, GK_SANDBAG_CLUSTER, V3(37.6f, 0, -1.6f), 180, V3(3, 1, 3), MAT_WHITE, sandC)->param = 0;
        B.deco.push_back([=](LevelKit& k, int s) {
            k.barrelStack(R(V3(39.8f, 0, -22.4f), s), 3, 0.1f);
            k.tireStack(R(V3(35.6f, 0, -4.8f), s), 3);
            k.cableSpool(R(V3(9.4f, 0, -7.0f), s));
            k.sign(R(V3(7.2f, 0, -3.0f), s), s > 0 ? 3.14159f : 0.0f, 2.1f, V3(0.9f, 0.78f, 0.15f), V3(0.1f, 0.1f, 0.1f));
        });
    }
    // ---------------------------------------------------------------- SHOOT HOUSE (NE): x 16..32, z -21..-9, two floors
    {
        const V3 hc = houseC, hd = houseC * 0.88f;
        // ground floor, wall height 2.7 under a 0.3 slab (floor 2 top y 3.0)
        B.wx("sh_n", 15.85f, 32.15f, -21.0f, 0, 2.7f, 0.3f, MAT_CONCRETE, hc, { BB::door(23.0f, 25.0f), BB::win(18.0f, 19.6f), BB::win(28.5f, 30.0f) });
        B.wx("sh_s", 15.85f, 32.15f, -9.0f, 0, 2.7f, 0.3f, MAT_CONCRETE, hc, { BB::door(18.0f, 20.0f), BB::win(26.0f, 27.4f), BB::win(29.0f, 30.6f) });
        B.wz("sh_w", -20.85f, -9.15f, 16.0f, 0, 2.7f, 0.3f, MAT_CONCRETE, hc, { BB::door(-19.2f, -17.4f), BB::win(-12.0f, -10.6f) });
        B.wz("sh_e", -20.85f, -9.15f, 32.0f, 0, 2.7f, 0.3f, MAT_CONCRETE, hc, { BB::win(-19.8f, -18.2f), BB::win(-16.6f, -15.2f), BB::door(-13.5f, -11.5f) });
        B.wz("sh_p1", -20.85f, -9.15f, 22.0f, 0, 2.7f, 0.2f, MAT_CONCRETE, hd, { BB::door(-19.5f, -17.7f), BB::door(-13.5f, -11.8f) });
        B.wx("sh_p2", 22.1f, 31.85f, -15.0f, 0, 2.7f, 0.2f, MAT_CONCRETE, hd, { BB::door(26.5f, 28.5f) });
        B.wx("sh_p3", 16.15f, 21.9f, -15.0f, 0, 2.7f, 0.2f, MAT_CONCRETE, hd, { BB::door(18.4f, 20.2f) });
        // upper floor slab with the stair hole x 24..28.2, z -11.4..-9.6 (stairs rise +x, foot x 23)
        B.slab("sh_f1", 15.85f, 32.15f, -21.15f, -11.4f, 3.0f, 0.3f, MAT_CONCRETE, concD);
        B.slab("sh_f2", 15.85f, 24.0f, -11.4f, -9.6f, 3.0f, 0.3f, MAT_CONCRETE, concD);
        B.slab("sh_f3", 28.2f, 32.15f, -11.4f, -9.6f, 3.0f, 0.3f, MAT_CONCRETE, concD);
        B.slab("sh_f4", 15.85f, 32.15f, -9.6f, -8.85f, 3.0f, 0.3f, MAT_CONCRETE, concD);
        { auto* st = mk("sh_stair", GC_STAIRS, GK_STAIRS, V3(24.0f, 0, -10.5f), 0, V3(1.8f, 3.0f, 1.2f), MAT_CONCRETE, concW); st->notes = "10 risers, landing 1.2 m flush with floor 2"; }
        // upper floor walls (base y 3.0, 2.7 high)
        B.wx("su_n", 15.85f, 32.15f, -21.0f, 3.0f, 2.7f, 0.3f, MAT_CONCRETE, hc * 0.97f, { BB::win(17.0f, 18.6f), BB::win(21.0f, 22.6f), BB::win(26.0f, 27.6f) });
        B.wx("su_s", 15.85f, 32.15f, -9.0f, 3.0f, 2.7f, 0.3f, MAT_CONCRETE, hc * 0.97f, { BB::win(17.0f, 18.6f), BB::win(24.0f, 25.6f), BB::win(29.0f, 30.6f) });
        B.wz("su_w", -20.85f, -9.15f, 16.0f, 3.0f, 2.7f, 0.3f, MAT_CONCRETE, hc * 0.97f, { BB::win(-20.0f, -18.4f), BB::win(-15.7f, -14.3f), BB::win(-12.0f, -10.5f) });
        B.wz("su_e", -20.85f, -9.15f, 32.0f, 3.0f, 2.7f, 0.3f, MAT_CONCRETE, hc * 0.97f, { BB::win(-20.0f, -18.4f), BB::win(-16.0f, -14.5f), BB::win(-12.5f, -11.0f) });
        B.wz("su_p1", -20.85f, -9.15f, 21.0f, 3.0f, 2.7f, 0.2f, MAT_CONCRETE, hd, { BB::door(-19.0f, -17.2f), BB::door(-13.2f, -11.5f) });
        B.wx("su_p2", 21.1f, 31.85f, -15.0f, 3.0f, 2.7f, 0.2f, MAT_CONCRETE, hd, { BB::door(26.0f, 28.0f) });
        B.slab("sh_roof", 15.85f, 32.15f, -21.15f, -8.85f, 5.9f, 0.2f, MAT_METAL, steel);
        mk("sh_c1", GC_COVER, GK_BOX, V3(18.3f, 0, -19.0f), 0, V3(1.6f, 1.0f, 0.8f), MAT_WOOD, plyC)->notes = "training table";
        mk("sh_c2", GC_COVER, GK_CRATE, V3(29.5f, 0, -19.2f), 20, V3(1.0f, 1, 1), MAT_WOOD, plyC);
        mk("sh_c3", GC_COVER, GK_BOX, V3(18.4f, 0, -11.4f), 0, V3(1.0f, 1.1f, 1.8f), MAT_METAL, steel)->notes = "locker";
        mk("sh_c4", GC_COVER, GK_CRATE, V3(29.3f, 0, -13.2f), -25, V3(0.9f, 1, 1), MAT_WOOD, plyC);
        mk("sh_u1", GC_COVER, GK_BOX, V3(18.5f, 3.0f, -17.0f), 0, V3(1.4f, 1.0f, 0.8f), MAT_WOOD, plyC);
        mk("sh_u2", GC_COVER, GK_CRATE, V3(29.0f, 3.0f, -19.3f), 10, V3(1.0f, 1, 1), MAT_WOOD, plyC);
        mk("sh_u3", GC_COVER, GK_BOX, V3(26.0f, 3.0f, -12.8f), 0, V3(1.8f, 1.0f, 0.8f), MAT_METAL, steel);
        B.deco.push_back([=](LevelKit& k, int s) {
            const V3 rc(0.85f, 0.72f, 0.2f);
            // rails round the stair hole (open where the stair lands)
            k.railing(R(V3(24.0f, 3.0f, -11.4f), s), R(V3(28.2f, 3.0f, -11.4f), s), 0.95f, rc, true);
            k.railing(R(V3(24.0f, 3.0f, -9.6f), s), R(V3(28.2f, 3.0f, -9.6f), s), 0.95f, rc, true);
            k.railing(R(V3(24.0f, 3.0f, -11.4f), s), R(V3(24.0f, 3.0f, -9.6f), s), 0.95f, rc, true);
            k.sandbagCluster(R(V3(14.0f, 0, -18.4f), s), s > 0 ? 3.14159f : 0.0f, 0);      // door cover west entrance
            k.sandbagCluster(R(V3(24.0f, 0, -23.0f), s), 0.0f, 0);
            k.tireStack(R(V3(33.0f, 0, -9.4f), s), 3);
            // painted door numbers and a roof sign (original plates)
            k.poster(R(V3(24.0f, 2.45f, -21.17f), s), RA(3, s), 1.8f, 0.4f, V3(0.9f, 0.78f, 0.15f), 1.0f);
            k.poster(R(V3(19.0f, 2.45f, -8.83f), s), RA(2, s), 1.8f, 0.4f, V3(0.75f, 0.2f, 0.18f), 1.0f);
            k.poster(R(V3(15.83f, 2.45f, -18.3f), s), RA(1, s), 1.8f, 0.4f, V3(0.2f, 0.45f, 0.75f), 1.0f);
            k.poster(R(V3(32.17f, 2.45f, -12.5f), s), RA(0, s), 1.8f, 0.4f, V3(0.9f, 0.9f, 0.9f), 1.0f);
            k.box(MAT_METAL, R(V3(24.0f, 6.6f, -15.0f), s), V3(3.6f, 1.0f, 0.12f), V3(0.9f, 0.78f, 0.15f), false, 1.0f);
            k.box(MAT_METAL, R(V3(22.6f, 6.15f, -15.0f), s), V3(0.1f, 0.4f, 0.1f), steel, false, 1.0f);
            k.box(MAT_METAL, R(V3(25.4f, 6.15f, -15.0f), s), V3(0.1f, 0.4f, 0.1f), steel, false, 1.0f);
        });
    }
    // ---------------------------------------------------------------- misc north-half dressing
    B.deco.push_back([=](LevelKit& k, int s) {
        k.rock(R(V3(-40.0f, 0.4f, -15.0f), s), V3(1.2f, 0.9f, 1.5f), earth * 0.8f, true);
        k.rock(R(V3(40.3f, 0.4f, -26.5f), s), V3(1.0f, 0.8f, 1.4f), earth * 0.75f, true);
        k.dryShrub(R(V3(-18.0f, 0, -29.8f), s), 1.0f);
        k.dryShrub(R(V3(14.0f, 0, -30.2f), s), 1.1f);
        k.hydrant(R(V3(6.4f, 0, -23.0f), s));
        k.trashBin(R(V3(-8.4f, 0, -16.9f), s));
    });
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, ROT180, "_r");

    // ---------------------------------------------------------------- volumes
    { auto* v = mk("kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(110, 6, 90), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }

    std::vector<std::string> probs;
    validateManifest(V, &probs);
    for (auto& p : probs) logLine("[firingrange] manifest: %s", p.c_str());

    // ================================================================== build
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x7E5A1Cu;
    g.trav.clear();
    GeoBuildResult br = buildManifest(k, V);
    {   // manifest summary (documented in docs/maps/firingrange.md)
        int cat[GC_COUNT] = {0}, doors = 0, wins = 0;
        for (auto& it : V) { cat[it.cat]++; for (auto& o : it.ops) { if (o.y0 <= 0.01f) doors++; else wins++; } }
        logLine("[firingrange] manifest items=%d walls=%d floors=%d cover=%d props=%d stairs=%d volumes=%d openings: doors=%d windows=%d", (int)V.size(), cat[GC_WALL], cat[GC_FLOOR], cat[GC_COVER], cat[GC_PROP], br.stairs, br.volumes, doors, wins);
    }
    for (auto& d : B.deco) { d(k, 1); d(k, -1); }
    // ladder: face -z, wall face z = 3.3, deck at 3.3, lip 0.3
    g.trav.addLadder(V3(0, 0, 3.3f), 3.3f, 3, 0.9f, 0.3f);
    // safety floor outside the walls / beneath everything; kill volume under the map
    g.trav.addSafetyFloor(-48, -38, 48, 38, -0.8f);
    g_frTris = g_frVerts = g_frDraws = 0;
    for (int i = 0; i < MAT_COUNT; i++) if (!k.mb[i].indices.empty()) { g_frDraws++; g_frTris += (int)k.mb[i].indices.size() / 3; g_frVerts += (int)k.mb[i].vertices.size(); }
    k.finish(g.levelMeshes);
    Vec3 es[12];
    for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
    g.buildCollisionGrid();
    k.validate("firingrange", g.playerSpawn, es, g.enemySpawnCount);
    {   // optional headless self-test (level_firingrange_test.cpp): MW4_FRTEST=1 with --maptest / --alltests
        static bool ran = false;
        extern int frSelfTest(Game&);
        if (!ran && getenv("MW4_FRTEST")) { ran = true; g.buildCollisionGrid(); g.buildNavGrid(); frSelfTest(g); }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------
// MapDef data (called from the one-block registry entry in mapdef.cpp): bounds, lighting, spawns, domination points, PvP rules.
void firingRangeDef(MapDef& d) {
    typedef Vec3 V3;
    d.name = "DUSTLINE RANGE";
    d.bounds = { -42, -32, 42, 32 };
    d.light = { V3(0.68f, 0.73f, 0.78f), 0.0062f, normalize(V3(-0.46f, 0.64f, 0.42f)), V3(1.20f, 1.14f, 1.04f), V3(0.30f, 0.31f, 0.33f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    const V3 a[6] = { {-37.5f, 0, -28.5f}, {-35.5f, 0, -28.6f}, {-39.0f, 0, -24.0f}, {-33.8f, 0, -22.0f}, {-37.5f, 0, -21.2f}, {-33.2f, 0, -28.2f} };
    for (int i = 0; i < 6; i++) { d.teamA.push_back(a[i]); d.teamB.push_back(V3(-a[i].x, 0, -a[i].z)); }
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0]; d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2];
    d.lanSpawns[5] = d.teamB[2]; d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    const V3 f[6] = { {-19.0f, 0, -28.5f}, {-6.5f, 0, -27.0f}, {38.0f, 0, -20.0f}, {-38.0f, 0, -10.0f}, {-17.0f, 0, -4.5f}, {20.6f, 0, -12.5f} };
    for (int i = 0; i < 6; i++) { d.ffaSpawns.push_back(f[i]); d.ffaSpawns.push_back(V3(-f[i].x, 0, -f[i].z)); }
    d.domPoints = { V3(-17, 0, -13.5f), V3(0, 0, 0), V3(17, 0, 13.5f) };
    d.meta = { "amb_range_wind_distant_fire", "thumb_firingrange", "Training compound: watchtower, main road, shoot house, container yard.", "medium|vertical|day" };

    PvpRules r;
    r.modeMask = 7;
    auto yawTo = [](const V3& from) { V3 t = V3(0, 0, 0) - from; return std::atan2(-t.x, -t.z); };
    for (int i = 0; i < 6; i++) {
        r.team[0].push_back({ d.teamA[i], yawTo(d.teamA[i]) });
        r.team[1].push_back({ d.teamB[i], yawTo(d.teamB[i]) });
    }
    for (auto& p : d.ffaSpawns) r.ffa.push_back({ p, yawTo(p) });
    for (int i = 0; i < 6; i += 2) { r.ffa.push_back({ d.teamA[i], yawTo(d.teamA[i]) }); r.ffa.push_back({ d.teamB[i], yawTo(d.teamB[i]) }); }
    const V3 fb[4] = { {-38.0f, 0, -10.0f}, {38.0f, 0, 10.0f}, {-19.0f, 0, -28.5f}, {19.0f, 0, 28.5f} };
    for (auto& p : fb) r.fallback.push_back({ p, yawTo(p) });
    r.points = { { d.domPoints[0], 4.5f, 'A' }, { d.domPoints[1], 4.5f, 'B' }, { d.domPoints[2], 4.5f, 'C' } };
    pvpRegisterRules(d.id, r);
}
