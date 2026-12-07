// ELM COURT (key "nuketown") - mirrored suburban street for TDM / FFA / Domination and zombie / co-op.
// Layout reference: Nuketown (COD-inspired structure only: two house lots facing each other across a central street).
// Original geometry, names and materials; every dimension is a BREACH estimate, nothing is copied from game files.
//
// Plan (x east, z "north" = +z per the pack's Y axis; playable area x in [-27, 27], z in [-21, 21]; perimeter wall inner face on the bounds):
//   * two house lots mirrored about x = 0: house footprint x +-(9..21), z -6.5..6.5, two storeys (ground 3.0 m, floor slab 3.2 m, roof 6.2 m)
//   * ground floor: front door (street), back door (spawn yard), side doors N + S, interior wall with two doorways, back room partition
//   * upper floor: stairs (11 risers, 2 m wide, 1.2 m landing, ascending +z from the back door hall), street windows only (no rear window: nothing overlooks the own spawn)
//   * spawn yards behind each house (x 21..27) closed by 1.9 m privacy fences with a 1.6 m gate each, plus a 1.3 m side alley along each house
//   * central street x -5..5: sedan (z -6.5), pickup (z 6.6), jersey barrier (z 1.7), median planters (z +-16.5)
//   * north band (z 8..21): garden shed with two doors, hedges, picnic table, brick wall; south band: two offset privacy fence lines with gaps
//   * domination: A (west porch lawn), B (street centre), C (east porch lawn), mirrored in travel time
#include "level_kit.h"
#include "mapdef.h"
#include "pvp.h"
#include "traversal.h"
#include <cmath>
#include <algorithm>
#include <cstdio>

namespace {
typedef Vec3 V3;
const float DEGR = 3.14159265358979f / 180.0f;
const float HX = 27.0f, HZ = 21.0f;

struct Opn { bool alongX; float fixed, c, y0, w, h, t; bool glass; };   // recorded wall opening (world coords) for frames / glass

struct Builder {
    std::vector<GeoItem> V;
    std::vector<Opn> opn;
    GeoItem* mk(const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col;
        V.push_back(g); return &V.back();
    }
    GeoItem* wall(const char* id, V3 pos, float yaw, float len, float h, float t, int mat, V3 col) { return mk(id, GC_WALL, GK_WALL, pos, yaw, V3(len, h, t), mat, col); }
    void rec(GeoItem* w, float a, float b, float y0, float y1, bool glass) {
        bool ax = std::fabs(std::cos(w->yawDeg * DEGR)) > 0.5f;
        float st = (ax ? w->pos.x : w->pos.z) - w->dim.x * 0.5f;
        opn.push_back({ ax, ax ? w->pos.z : w->pos.x, st + (a + b) * 0.5f, w->pos.y + y0, b - a, y1 - y0, w->dim.z, glass });
    }
    void door(GeoItem* w, float a, float b, float hgt = 2.2f) { w->ops.push_back({ a, b, 0, hgt }); rec(w, a, b, 0, hgt, false); }
    void win(GeoItem* w, float a, float b, float y0, float y1) {
        // Keep each glazed opening tall enough for Knightmare's rigged tuck.
        // The pane still blocks ordinary players in every mode.
        y1=std::min(w->dim.y-.15f,std::max(y1,y0+1.5f));
        y0=std::min(y0,y1-1.5f);
        w->ops.push_back({ a, b, y0, y1 }); rec(w, a, b, y0, y1, true);
    }
    void gap(GeoItem* w, float a, float b) { w->ops.push_back({ a, b, 0, w->dim.y }); }
};

void frameBox(LevelKit& k, V3 c, V3 s, V3 col) { k.box(MAT_WOOD, c, s, col, false, 1.0f); }

// one rectangular opening: trim frame (visual) + optional glass collider that stops walkers but lets bullets / sight through
void drawOpening(LevelKit& k, const Opn& o) {
    const V3 trim(0.93f, 0.92f, 0.88f);
    float th = o.t + 0.06f, f = 0.07f;
    auto at = [&](float along, float y, float sAlong, float sY) {
        V3 c = o.alongX ? V3(along, y, o.fixed) : V3(o.fixed, y, along);
        V3 s = o.alongX ? V3(sAlong, sY, th) : V3(th, sY, sAlong);
        frameBox(k, c, s, trim);
    };
    float y1 = o.y0 + o.h;
    at(o.c - o.w * 0.5f - f * 0.5f, o.y0 + o.h * 0.5f, f, o.h + f);          // left jamb
    at(o.c + o.w * 0.5f + f * 0.5f, o.y0 + o.h * 0.5f, f, o.h + f);          // right jamb
    at(o.c, y1 + f * 0.5f, o.w + 2 * f, f);                                    // header
    if (o.glass) {
        at(o.c, o.y0 - f * 0.5f, o.w + 2 * f + 0.1f, f * 1.4f);              // sill board
        // A single pane keeps the visible opening clear for a folded vault.
        // The former deep centre trim blocked the grapple's real mesh ray.
        float g = 0.04f;
        V3 mn = o.alongX ? V3(o.c - o.w * 0.5f, o.y0, o.fixed - g) : V3(o.fixed - g, o.y0, o.c - o.w * 0.5f);
        V3 mx = o.alongX ? V3(o.c + o.w * 0.5f, y1, o.fixed + g) : V3(o.fixed + g, y1, o.c + o.w * 0.5f);
        AABB b{ mn, mx }; b.flags = CFP_GLASS_SHOOT; b.mat = MAT_WHITE;
        k.col.push_back(b);
        // faint glass tint (visual only, thin so the room behind stays readable)
        V3 gc = o.alongX ? V3(o.c, o.y0 + o.h * 0.5f, o.fixed) : V3(o.fixed, o.y0 + o.h * 0.5f, o.c);
        V3 gs = o.alongX ? V3(o.w, o.h, 0.01f) : V3(0.01f, o.h, o.w);
        k.boxM(MAT_WHITE, Mat4::translation(gc), gs, V3(0.34f, 0.46f, 0.52f), 1.0f);
    }
}

// ---------------------------------------------------------------- the manifest
void buildManifestNuketown(Builder& B) {
    auto& V = B.V;
    auto mk = [&](const char* id, GeoCat c, GeoKind k, V3 pos, float yaw, V3 dim, int mat, V3 col) { return B.mk(id, c, k, pos, yaw, dim, mat, col); };
    const V3 blockWall(0.66f, 0.64f, 0.60f), sidingW(0.86f, 0.79f, 0.62f), plaster(0.88f, 0.86f, 0.80f), fenceW(0.74f, 0.66f, 0.50f),
             brick(0.60f, 0.38f, 0.30f), wood(0.62f, 0.48f, 0.30f), steel(0.44f, 0.48f, 0.52f), conc(0.62f, 0.63f, 0.62f), hedge(0.22f, 0.40f, 0.20f);

    // ---------------- central / unique items
    mk("nt_perim_n", GC_WALL, GK_WALL, V3(0, 0, HZ + 0.3f), 0, V3(2 * HX + 1.2f, 3.0f, 0.6f), MAT_CONCRETE, blockWall)->notes = "boundary wall, inner face on the bounds";
    mk("nt_perim_s", GC_WALL, GK_WALL, V3(0, 0, -HZ - 0.3f), 0, V3(2 * HX + 1.2f, 3.0f, 0.6f), MAT_CONCRETE, blockWall * 0.96f);
    mk("nt_jersey_mid", GC_COVER, GK_JERSEY, V3(0, 0, 1.7f), 90, V3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc)->notes = "central obstruction: breaks the street lane";
    mk("nt_planter_n", GC_COVER, GK_BOX, V3(0, 0, 16.5f), 0, V3(2.4f, 0.8f, 1.2f), MAT_CONCRETE, conc * 0.9f)->notes = "median planter (north)";
    mk("nt_planter_s", GC_COVER, GK_BOX, V3(0, 0, -16.5f), 0, V3(2.4f, 0.8f, 1.2f), MAT_CONCRETE, conc * 0.9f)->notes = "median planter (south)";
    mk("nt_hoarding", GC_COVER, GK_WALL, V3(-2.4f, 0, -2.6f), 0, V3(3.0f, 2.3f, 0.15f), MAT_METAL, V3(0.78f, 0.66f, 0.20f))->notes = "road-works hoarding: eye-height sightline breaker west of the centre line";
    mk("nt_shelter_back", GC_COVER, GK_WALL, V3(2.8f, 0, 3.0f), 0, V3(3.0f, 2.2f, 0.12f), MAT_METAL, V3(0.40f, 0.50f, 0.55f))->notes = "bus shelter back panel: sightline breaker east of the centre line";
    mk("nt_shelter_bench", GC_COVER, GK_BOX, V3(2.8f, 0, 2.55f), 0, V3(2.0f, 0.45f, 0.5f), MAT_WOOD, wood)->notes = "bus shelter bench (low cover)";
    { auto* v = mk("nt_dom_a", GC_VOLUME, GK_VOL_DOM, V3(-6.3f, 1, 0), 0, V3(6, 2, 6), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("nt_dom_b", GC_VOLUME, GK_VOL_DOM, V3(0, 1, 0), 0, V3(6, 2, 6), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("nt_dom_c", GC_VOLUME, GK_VOL_DOM, V3(6.3f, 1, 0), 0, V3(6, 2, 6), MAT_WHITE, V3(1, 1, 1)); v->flags = 0; }
    { auto* v = mk("nt_kill_floor", GC_VOLUME, GK_VOL_KILL, V3(0, -3.5f, 0), 0, V3(80, 6, 70), MAT_WHITE, V3(1, 0, 0)); v->flags = 0; }

    // ---------------- west half (mirrored to the east at the end)
    size_t h0 = V.size();
    size_t o0 = B.opn.size();
    mk("nt_perim_w", GC_WALL, GK_WALL, V3(-HX - 0.3f, 0, 0), 90, V3(2 * HZ + 1.2f, 3.0f, 0.6f), MAT_CONCRETE, blockWall * 0.98f);

    // ---- house shell, ground floor (outer faces on x -21.15..-8.85, z -6.65..6.65)
    {
        auto* e = mk("nt_hw_g_east", GC_WALL, GK_WALL, V3(-9, 0, 0), 90, V3(12.7f, 3.0f, 0.3f), MAT_WOOD, sidingW);
        B.door(e, 5.45f, 7.25f);                    // front door z -0.9..0.9
        B.win(e, 1.75f, 3.55f, 1.0f, 2.2f);         // z -4.6..-2.8, sill 1.0
        B.win(e, 9.15f, 10.95f, 0.9f, 2.2f);        // z 2.8..4.6, sill 0.9
        auto* w = mk("nt_hw_g_west", GC_WALL, GK_WALL, V3(-21, 0, 0), 90, V3(12.7f, 3.0f, 0.3f), MAT_WOOD, sidingW);
        B.door(w, 5.45f, 7.25f);                    // back door onto the spawn yard
        B.win(w, 1.95f, 3.35f, 2.0f, 2.6f);         // rear window z -4.4..-3.0 (win expands to a rig-safe 1.5m opening)
        B.win(w, 4.20f, 5.30f, 2.0f, 2.6f);        // rear window z -2.15..-1.05, clear of the stair rail
        auto* n = mk("nt_hw_g_north", GC_WALL, GK_WALL, V3(-15, 0, 6.5f), 0, V3(12.3f, 3.0f, 0.3f), MAT_WOOD, sidingW);
        B.door(n, 8.55f, 9.75f);                    // side door x -12.6..-11.4
        B.win(n, 10.65f, 11.85f, 1.1f, 2.2f);       // x -10.5..-9.3 (front room)
        auto* s = mk("nt_hw_g_south", GC_WALL, GK_WALL, V3(-15, 0, -6.5f), 0, V3(12.3f, 3.0f, 0.3f), MAT_WOOD, sidingW);
        B.door(s, 3.15f, 4.35f);                    // side door x -18.0..-16.8
        B.win(s, 8.35f, 9.95f, 0.9f, 2.2f);         // x -12.8..-11.2
        auto* p = mk("nt_hw_g_part", GC_WALL, GK_WALL, V3(-14.5f, 0, 0), 90, V3(12.4f, 3.0f, 0.2f), MAT_CONCRETE, plaster);
        p->ops.push_back({ 1.2f, 2.7f, 0, 2.2f }); p->ops.push_back({ 8.7f, 10.2f, 0, 2.2f });   // doorways z -5..-3.5 and 2.5..4
        p->notes = "interior wall: blocks the front-door-to-back-door line, two doorways";
        auto* p2 = mk("nt_hw_g_part2", GC_WALL, GK_WALL, V3(-17.75f, 0, -2.2f), 0, V3(6.2f, 3.0f, 0.2f), MAT_CONCRETE, plaster);
        p2->ops.push_back({ 1.65f, 2.95f, 0, 2.2f });   // back-room doorway x -19.2..-17.9
        // floor slab / ceiling with the stairwell
        mk("nt_hw_f1", GC_FLOOR, GK_SLAB, V3(-15, 3.2f, -3.125f), 0, V3(12.3f, 0.2f, 7.05f), MAT_CONCRETE, plaster * 0.9f);
        mk("nt_hw_f2", GC_FLOOR, GK_SLAB, V3(-13.85f, 3.2f, 2.71f), 0, V3(10.0f, 0.2f, 4.62f), MAT_CONCRETE, plaster * 0.9f);
        mk("nt_hw_f3", GC_FLOOR, GK_SLAB, V3(-21.0f, 3.2f, 2.71f), 0, V3(0.3f, 0.2f, 4.62f), MAT_CONCRETE, plaster * 0.9f);
        mk("nt_hw_f4", GC_FLOOR, GK_SLAB, V3(-15, 3.2f, 5.835f), 0, V3(12.3f, 0.2f, 1.63f), MAT_CONCRETE, plaster * 0.9f);
        mk("nt_hw_stairs", GC_STAIRS, GK_STAIRS, V3(-19.85f, 0, 0.4f), 90, V3(2.0f, 3.2f, 1.2f), MAT_WOOD, wood * 0.9f)->notes = "11 risers (0.291), tread 0.42, 2.0 m wide, 1.2 m landing; foot 2.5 m in front of the back door";
        // upper floor
        auto* ue = mk("nt_hw_u_east", GC_WALL, GK_WALL, V3(-9, 3.2f, 0), 90, V3(12.7f, 2.8f, 0.3f), MAT_WOOD, sidingW);
        B.win(ue, 1.75f, 3.75f, 0.9f, 2.0f); B.win(ue, 8.95f, 10.95f, 0.9f, 2.0f);
        mk("nt_hw_u_west", GC_WALL, GK_WALL, V3(-21, 3.2f, 0), 90, V3(12.7f, 2.8f, 0.3f), MAT_WOOD, sidingW)->notes = "blank: no rear window, nothing overlooks the own spawn";
        auto* un = mk("nt_hw_u_north", GC_WALL, GK_WALL, V3(-15, 3.2f, 6.5f), 0, V3(12.3f, 2.8f, 0.3f), MAT_WOOD, sidingW);
        B.win(un, 7.85f, 9.45f, 1.0f, 2.1f);
        auto* us = mk("nt_hw_u_south", GC_WALL, GK_WALL, V3(-15, 3.2f, -6.5f), 0, V3(12.3f, 2.8f, 0.3f), MAT_WOOD, sidingW);
        B.win(us, 7.85f, 9.45f, 1.0f, 2.1f);
        auto* up = mk("nt_hw_u_part", GC_WALL, GK_WALL, V3(-14.5f, 3.2f, 0), 90, V3(12.4f, 2.8f, 0.2f), MAT_CONCRETE, plaster);
        up->ops.push_back({ 9.2f, 11.6f, 0, 2.2f });   // doorway z 3.0..5.4 at the stair landing
        mk("nt_hw_roof", GC_WALL, GK_SLAB, V3(-15, 6.2f, 0), 0, V3(12.7f, 0.2f, 13.7f), MAT_CONCRETE, V3(0.45f, 0.30f, 0.26f))->notes = "flat roof deck under the visual gable (not reachable)";
    }
    // ---- interior furniture (tight boxes)
    mk("nt_hw_sofa", GC_COVER, GK_BOX, V3(-10.3f, 0, -4.2f), 0, V3(1.0f, 0.85f, 2.2f), MAT_WOOD, V3(0.44f, 0.30f, 0.26f))->notes = "sofa below the front window (waist cover)";
    mk("nt_hw_console", GC_COVER, GK_BOX, V3(-14.05f, 0, 0), 0, V3(0.4f, 0.9f, 1.4f), MAT_WOOD, wood * 0.8f);
    mk("nt_hw_table", GC_COVER, GK_BOX, V3(-16.2f, 0, 1.6f), 0, V3(1.4f, 0.8f, 1.3f), MAT_WOOD, wood);
    mk("nt_hw_wardrobe", GC_COVER, GK_BOX, V3(-15.7f, 0, -5.9f), 0, V3(1.6f, 1.9f, 0.5f), MAT_WOOD, wood * 0.75f);
    mk("nt_hw_bed", GC_COVER, GK_BOX, V3(-20.0f, 0, -4.9f), 0, V3(1.0f, 0.5f, 2.0f), MAT_WOOD, V3(0.50f, 0.52f, 0.64f));
    mk("nt_hw_u_bed", GC_COVER, GK_BOX, V3(-12.6f, 3.2f, -4.2f), 0, V3(2.0f, 0.55f, 1.4f), MAT_WOOD, V3(0.52f, 0.46f, 0.60f));
    mk("nt_hw_u_desk", GC_COVER, GK_BOX, V3(-10.0f, 3.2f, 0.5f), 0, V3(0.7f, 0.9f, 1.6f), MAT_WOOD, wood * 0.85f);
    mk("nt_hw_u_dresser", GC_COVER, GK_BOX, V3(-12.0f, 3.2f, 5.9f), 0, V3(1.6f, 1.0f, 0.5f), MAT_WOOD, wood * 0.8f);

    // ---- porch posts + planters + step cover
    mk("nt_hw_post_a", GC_COVER, GK_BOX, V3(-6.95f, 0, 1.5f), 0, V3(0.18f, 2.6f, 0.18f), MAT_WOOD, V3(0.94f, 0.93f, 0.90f));
    mk("nt_hw_post_b", GC_COVER, GK_BOX, V3(-6.95f, 0, -1.5f), 0, V3(0.18f, 2.6f, 0.18f), MAT_WOOD, V3(0.94f, 0.93f, 0.90f));
    mk("nt_hw_planter_a", GC_COVER, GK_BOX, V3(-8.3f, 0, 2.2f), 0, V3(0.8f, 0.6f, 0.9f), MAT_CONCRETE, brick);
    mk("nt_hw_planter_b", GC_COVER, GK_BOX, V3(-8.3f, 0, -2.2f), 0, V3(0.8f, 0.6f, 0.9f), MAT_CONCRETE, brick);
    // ---- front yard hedges and mailbox
    mk("nt_hw_hedge_n1", GC_COVER, GK_BOX, V3(-7.2f, 0, 10.8f), 0, V3(0.9f, 1.8f, 3.6f), MAT_GROUND, hedge);
    mk("nt_hw_hedge_n2", GC_COVER, GK_BOX, V3(-7.2f, 0, 17.0f), 0, V3(0.9f, 1.8f, 4.6f), MAT_GROUND, hedge * 1.05f);
    mk("nt_hw_hedge_s1", GC_COVER, GK_BOX, V3(-7.2f, 0, -10.8f), 0, V3(0.9f, 0.9f, 3.6f), MAT_GROUND, hedge);
    mk("nt_hw_hedge_s2", GC_COVER, GK_BOX, V3(-7.2f, 0, -17.2f), 0, V3(0.9f, 0.9f, 3.6f), MAT_GROUND, hedge * 1.05f);
    mk("nt_hw_mailbox", GC_PROP, GK_BOX, V3(-5.6f, 0, 7.6f), 0, V3(0.3f, 1.2f, 0.3f), MAT_METAL, V3(0.20f, 0.30f, 0.48f))->notes = "mailbox on a post";
    mk("nt_hw_utility", GC_COVER, GK_BOX, V3(-5.7f, 0, -7.6f), 0, V3(0.5f, 1.1f, 0.9f), MAT_METAL, V3(0.46f, 0.50f, 0.46f))->notes = "street utility box";

    // ---- spawn yard (x -27..-21): privacy fences with a gate each, side alleys via chainlink
    { auto* f = mk("nt_hw_pf_n", GC_COVER, GK_WALL, V3(-24.075f, 0, 9), 0, V3(5.85f, 1.9f, 0.12f), MAT_WOOD, fenceW); B.gap(f, 1.4f, 3.0f); f->notes = "yard privacy fence, gate gap x -25.6..-24.0"; }
    { auto* f = mk("nt_hw_pf_s", GC_COVER, GK_WALL, V3(-24.075f, 0, -9), 0, V3(5.85f, 1.9f, 0.12f), MAT_WOOD, fenceW * 0.96f); B.gap(f, 1.8f, 3.4f); f->notes = "yard privacy fence, gate gap x -25.2..-23.6"; }
    { auto* c = mk("nt_hw_alley_n", GC_COVER, GK_CHAINLINK, V3(-15, 0, 9), 0, V3(12.0f, 1.8f, 0.06f), MAT_METAL, steel); c->ops = { { 1.6f, 3.2f, 0, 0 }, { 8.2f, 9.8f, 0, 0 } }; c->notes = "north side alley fence, two gaps"; }
    { auto* c = mk("nt_hw_alley_s", GC_COVER, GK_CHAINLINK, V3(-15, 0, -9), 0, V3(12.0f, 1.8f, 0.06f), MAT_METAL, steel); c->ops = { { 3.4f, 5.0f, 0, 0 }, { 9.0f, 10.6f, 0, 0 } }; c->notes = "south side alley fence, two gaps"; }
    mk("nt_hw_cab_n", GC_COVER, GK_BOX, V3(-15.0f, 0, 7.25f), 0, V3(0.8f, 1.9f, 1.2f), MAT_METAL, V3(0.42f, 0.46f, 0.44f))->notes = "alley storage locker: with the trellis it zig-zags the north alley (no straight sightline)";
    mk("nt_hw_trellis_n", GC_COVER, GK_BOX, V3(-13.4f, 0, 8.4f), 0, V3(0.8f, 2.0f, 1.2f), MAT_WOOD, V3(0.30f, 0.40f, 0.26f))->notes = "vine trellis panel";
    mk("nt_hw_cab_s", GC_COVER, GK_BOX, V3(-14.8f, 0, -7.25f), 0, V3(0.8f, 1.9f, 1.2f), MAT_METAL, V3(0.46f, 0.42f, 0.38f));
    mk("nt_hw_trellis_s", GC_COVER, GK_BOX, V3(-13.2f, 0, -8.4f), 0, V3(0.8f, 2.0f, 1.2f), MAT_WOOD, V3(0.30f, 0.40f, 0.26f));
    mk("nt_hw_yard_shed", GC_COVER, GK_BOX, V3(-26.1f, 0, 6.3f), 0, V3(1.6f, 2.0f, 1.3f), MAT_METAL, V3(0.42f, 0.50f, 0.44f))->notes = "tool shed in the spawn yard corner";
    mk("nt_hw_yard_bench", GC_COVER, GK_BOX, V3(-26.4f, 0, -6.4f), 0, V3(0.7f, 0.5f, 1.8f), MAT_WOOD, wood);
    mk("nt_hw_yard_grill", GC_COVER, GK_BOX, V3(-22.6f, 0, 6.9f), 0, V3(0.9f, 1.0f, 0.6f), MAT_METAL, V3(0.18f, 0.18f, 0.2f));
    // ---- north band (z 8..21)
    { auto* s = mk("nt_hw_shed", GC_WALL, GK_HOUSE, V3(-18.5f, 0, 13.2f), 0, V3(3.6f, 2.4f, 3.0f), MAT_CONCRETE, V3(0.55f, 0.62f, 0.52f)); s->param = 1;
      s->ops = { { 1.2f, 2.3f, 0, 2.0f, 0 }, { 0.8f, 1.9f, 0, 2.0f, 3 }, { 1.0f, 2.0f, 1.0f, 1.9f, 2 } };
      s->notes = "garden shed x -20.3..-16.7, z 11.7..14.7; doors south + east, window west"; }
    mk("nt_hw_planter_box", GC_COVER, GK_BOX, V3(-25.6f, 0, 11.2f), 0, V3(1.6f, 0.8f, 0.8f), MAT_WOOD, wood * 0.9f);
    mk("nt_hw_table_pic", GC_COVER, GK_BOX, V3(-13.5f, 0, 11.0f), 90, V3(2.0f, 0.85f, 0.9f), MAT_WOOD, wood);
    mk("nt_hw_hedge_mid", GC_COVER, GK_BOX, V3(-12.0f, 0, 17.8f), 0, V3(4.5f, 0.9f, 0.9f), MAT_GROUND, hedge * 0.95f);
    mk("nt_hw_brickwall", GC_COVER, GK_WALL, V3(-10.8f, 0, 19.5f), 90, V3(3.0f, 1.9f, 0.3f), MAT_CONCRETE, brick)->notes = "brick garden wall";
    // ---- south band (z -8..-21): two offset privacy fence lines, gaps staggered so no straight line passes both
    { auto* f = mk("nt_hw_fence_p1", GC_COVER, GK_WALL, V3(-17.5f, 0, -14.95f), 90, V3(11.9f, 1.9f, 0.14f), MAT_WOOD, fenceW); B.gap(f, 1.6f, 3.3f); B.gap(f, 7.0f, 8.7f); f->notes = "fence line 1: gaps z -19.3..-17.6 and -13.9..-12.2"; }
    { auto* f = mk("nt_hw_fence_p2", GC_COVER, GK_WALL, V3(-10.5f, 0, -14.85f), 90, V3(11.7f, 1.9f, 0.14f), MAT_WOOD, fenceW * 0.95f); B.gap(f, 3.8f, 5.5f); B.gap(f, 9.3f, 10.9f); f->notes = "fence line 2: gaps z -16.9..-15.2 and -11.4..-9.8"; }
    mk("nt_hw_woodpile", GC_COVER, GK_BOX, V3(-23.6f, 0, -17.5f), 0, V3(2.2f, 1.1f, 0.8f), MAT_WOOD, wood * 0.8f);
    mk("nt_hw_garden_s", GC_COVER, GK_BOX, V3(-14.0f, 0, -17.0f), 0, V3(1.6f, 0.9f, 0.7f), MAT_METAL, V3(0.4f, 0.28f, 0.2f))->notes = "outdoor grill / smoker";
    mk("nt_hw_crate_s", GC_COVER, GK_CRATE, V3(-22.0f, 0, -12.2f), 18, V3(1.0f, 1.0f, 1.0f), MAT_WOOD, wood);
    { auto* v = mk("nt_safe_a", GC_VOLUME, GK_VOL_SAFE, V3(-24.2f, 1.2f, 0), 0, V3(5.6f, 2.4f, 17.6f), MAT_WHITE, V3(0, 1, 0)); v->flags = 0; }
    size_t h1 = V.size();
    size_t o1 = B.opn.size();
    mirrorRange(V, h0, h1, MIR_X, "_e");
    for (size_t i = o0; i < o1; i++) {
        Opn o = B.opn[i];
        if (o.alongX) o.c = -o.c; else o.fixed = -o.fixed;
        B.opn.push_back(o);
    }
    // east house: distinct siding colour (same visual weight), same footprint
    const V3 sidingE(0.58f, 0.70f, 0.74f);
    for (auto& g : V) if (g.id.size() > 2 && g.id.compare(g.id.size() - 2, 2, "_e") == 0 && g.kind == GK_WALL && g.mat == MAT_WOOD && g.color.x == sidingW.x && g.color.y == sidingW.y) g.color = sidingE;
}

// ---------------------------------------------------------------- decor + visuals
void decorate(LevelKit& k, const std::vector<Opn>& opn) {
    const V3 grass(0.60f, 0.64f, 0.38f), curb(0.78f, 0.77f, 0.74f), paint(1.15f, 1.05f, 0.62f), paintW(1.0f, 0.98f, 0.92f);
    // ---- ground
    k.plane(MAT_GROUND, V3(0, 0, 0), 130, 110, grass, 4.0f, 0.0f);
    k.plane(MAT_ASPHALT, V3(0, 0, 0), 10.0f, 42.0f, V3(0.92f), 3.0f, 0.012f);
    for (int s = -1; s <= 1; s += 2) {
        k.plane(MAT_CONCRETE, V3(s * 6.0f, 0, 0), 1.8f, 42.0f, curb, 2.0f, 0.03f);                                  // sidewalks
        k.box(MAT_CONCRETE, V3(s * 5.08f, 0.07f, 0), V3(0.2f, 0.14f, 42.0f), V3(0.85f, 0.84f, 0.8f), false, 1.0f);   // kerbs (steppable)
        for (int i = 0; i < 10; i++) k.box(MAT_CONCRETE, V3(s * 6.0f, 0.034f, -19.0f + i * 4.2f), V3(1.8f, 0.004f, 0.05f), V3(0.5f), false, 1.0f);
        k.plane(MAT_CONCRETE, V3(s * 7.9f, 0, 0), 2.0f, 2.2f, curb * 0.95f, 2.0f, 0.031f);                           // front walks (x +-7.9 centre)
        k.plane(MAT_CONCRETE, V3(s * 7.9f, 0, 0), 2.0f, 1.8f, curb * 0.95f, 2.0f, 0.032f);
        // porch deck + front path
        k.plane(MAT_WOOD, V3(s * 8.0f, 0, 0), 2.0f, 3.6f, V3(0.70f, 0.66f, 0.58f), 1.5f, 0.04f);
        // dirt / worn lawn patches
        k.plane(MAT_SAND, V3(s * 24.0f, 0, 0), 5.0f, 12.0f, V3(0.60f, 0.52f, 0.38f), 3.0f, 0.007f);
        k.plane(MAT_SAND, V3(s * 12.0f, 0, 15.0f), 4.0f, 3.0f, V3(0.55f, 0.50f, 0.36f), 3.0f, 0.007f);
        k.plane(MAT_GROUND, V3(s * 15.0f, 0, -15.0f), 5.0f, 3.5f, V3(0.52f, 0.60f, 0.32f), 3.0f, 0.007f);
        // interior floors (visual): wood boards ground + upper
        k.plane(MAT_WOOD, V3(s * 15.0f, 0, 0), 11.7f, 12.4f, V3(0.66f, 0.54f, 0.38f), 3.0f, 0.02f);
        k.plane(MAT_WOOD, V3(s * 11.9f, 0, 0), 5.3f, 12.4f, V3(0.58f, 0.50f, 0.40f), 3.0f, 3.206f);
        k.plane(MAT_WOOD, V3(s * 17.85f, 0, -1.0f), 6.0f, 10.2f, V3(0.55f, 0.48f, 0.40f), 3.0f, 3.206f);
        // roof: visual gable over the flat deck
        std::vector<Vec2> prof = { Vec2(-7.1f, 0.0f), Vec2(7.1f, 0.0f), Vec2(0.0f, 2.7f) };
        V3 roofCol = s < 0 ? V3(0.52f, 0.25f, 0.20f) : V3(0.30f, 0.38f, 0.40f);
        k.prism(MAT_ASPHALT, matTY(V3(s * 15.0f, 6.2f, 0), 0), prof, 14.2f, roofCol, 2.0f);
        // porch awning + house number plates + door colour
        k.awning(V3(s * 9.0f, 0, 0), s < 0 ? 0 : 1, 3.4f, 2.1f, 2.7f, s < 0 ? V3(0.62f, 0.22f, 0.20f) : V3(0.22f, 0.40f, 0.42f));
        k.poster(V3(s * 8.82f, 1.9f, 1.5f), s < 0 ? 0 : 1, 0.34f, 0.2f, V3(1.4f, 1.2f, 0.6f), 1.0f);                        // house number plate
        // trees
        for (int zz = -1; zz <= 1; zz += 2) {
            V3 tb(s * 7.4f, 0, zz * 14.0f);
            k.cyl(MAT_WOOD, tb, 0.17f, 3.0f, V3(0.38f, 0.28f, 0.2f), true, 10);
            for (int i = 0; i < 3; i++) k.ellipsoid(MAT_GROUND, Mat4::translation(tb + V3(0.5f * (i - 1), 3.5f + 0.4f * (i & 1), 0.35f * (i - 1))), V3(1.9f, 1.4f, 1.9f), V3(0.28f, 0.46f, 0.20f) * (0.9f + 0.1f * i), 14, 9, 0.2f, 31u + i + (zz > 0 ? 7u : 0u), 1.5f);
        }
        // hedge crowns (visual tufts over the box colliders)
        for (float z : { -10.8f, -17.2f }) k.ellipsoid(MAT_GROUND, Mat4::translation(V3(s * 7.2f, 0.78f, z)), V3(0.55f, 0.28f, 1.7f), V3(0.24f, 0.42f, 0.2f), 12, 6, 0.15f, 5u, 1.5f);
        // lawn flowers at the porch (visual colour dots)
        for (int i = 0; i < 4; i++) k.box(MAT_WHITE, V3(s * 8.3f, 0.64f, (i & 1 ? 2.2f : -2.2f) + (i < 2 ? 0.2f : -0.2f)), V3(0.12f), V3(1.2f, 0.5f + 0.2f * i, 0.5f), false, 1.0f);
        // street furniture on the sidewalk
        k.streetLamp(V3(s * 5.5f, 0, 14.5f), s < 0 ? PI * 0.5f : -PI * 0.5f, 5.2f, V3(1.2f, 1.15f, 1.0f), false);
        k.streetLamp(V3(s * 5.5f, 0, -14.5f), s < 0 ? PI * 0.5f : -PI * 0.5f, 5.2f, V3(1.2f, 1.15f, 1.0f), false);
        k.sign(V3(s * 5.6f, 0, 9.4f), s < 0 ? PI * 0.5f : -PI * 0.5f, 2.4f, V3(0.12f, 0.45f, 0.30f), V3(1.0f, 1.0f, 0.95f));         // street name plate
        k.sign(V3(s * 5.6f, 0, -9.4f), s < 0 ? PI * 0.5f : -PI * 0.5f, 2.4f, V3(0.12f, 0.45f, 0.30f), V3(1.0f, 1.0f, 0.95f));
        k.trashBin(V3(s * 5.9f, 0, 4.4f));
        k.hydrant(V3(s * 5.7f, 0, -12.0f));
        // spawn yard dressing
        k.trashBin(V3(s * 26.3f, 0, 3.4f));
        k.tire(V3(s * 25.5f, 0.0f, -3.4f), 0.34f, false, 0.4f);
        k.puddle(V3(s * 24.0f, 0, 2.0f), 1.0f, 0.7f, 0.5f);
        // yard / alley fence post caps and a sign on the fence (original warning plate)
        k.poster(V3(s * 26.3f, 1.35f, 8.93f), 3, 0.5f, 0.35f, V3(0.9f, 0.55f, 0.15f), 1.0f);
    }
    // ---- street paint
    for (int i = 0; i < 10; i++) k.box(MAT_WHITE, V3(0, 0.02f, -18.9f + i * 4.2f), V3(0.14f, 0.01f, 1.9f), paint, false, 1.0f);
    for (int s = -1; s <= 1; s += 2) k.box(MAT_WHITE, V3(s * 4.55f, 0.02f, 0), V3(0.12f, 0.01f, 41.0f), paintW * 0.85f, false, 1.0f);
    for (int z : { 12, -12 }) for (int i = 0; i < 5; i++) k.box(MAT_WHITE, V3(-3.0f + i * 1.5f, 0.021f, (float)z), V3(0.55f, 0.01f, 2.6f), paintW * 0.9f, false, 1.0f);
    k.manhole(V3(1.8f, 0, -2.6f), 0.45f); k.manhole(V3(-2.2f, 0, 10.5f), 0.45f);
    k.puddle(V3(-3.0f, 0, -10.0f), 1.5f, 0.8f, 0.3f);
    k.plane(MAT_ASPHALT, V3(1.2f, 0, 5.0f), 2.8f, 4.0f, V3(0.70f), 2.0f, 0.016f);    // patched asphalt
    // median planters get shrubs (visual)
    for (float z : { 16.5f, -16.5f }) k.ellipsoid(MAT_GROUND, Mat4::translation(V3(0, 0.95f, z)), V3(1.0f, 0.5f, 0.5f), V3(0.26f, 0.44f, 0.22f), 12, 6, 0.2f, 9u, 1.5f);
    // ---- vehicles (colliders from the kit: tight chunks)
    k.car(V3(0, 0, -6.5f), PI * 0.5f, V3(0.56f, 0.12f, 0.12f), false, 0);     // sedan parked across the street (long axis x)
    k.car(V3(0.4f, 0, 6.6f), 0.0f, V3(0.18f, 0.32f, 0.50f), false, 1);        // pickup along the street (long axis z)
    k.car(V3(3.2f, 0, 12.8f), 0.0f, V3(0.86f, 0.84f, 0.78f), false, 2);      // delivery van at the east kerb (long axis z)
    k.car(V3(-3.3f, 0, -12.5f), 0.0f, V3(0.28f, 0.42f, 0.30f), false, 3);     // jeep at the west kerb
    k.awning(V3(2.8f, 0, 3.0f), 3, 3.2f, 1.2f, 2.2f, V3(0.25f, 0.45f, 0.40f));   // bus shelter roof (visual)
    k.poster(V3(-2.4f, 1.5f, -2.69f), 3, 2.2f, 0.7f, V3(1.2f, 0.4f, 0.1f), 1.0f);  // hoarding stripe panel
    k.poster(V3(-2.4f, 1.5f, -2.51f), 2, 2.2f, 0.7f, V3(1.2f, 0.4f, 0.1f), 1.0f);
    // ---- sign panel at the north end + warning plate on the central barrier
    k.poster(V3(0, 0.55f, 2.02f), 2, 2.4f, 0.22f, V3(1.3f, 0.7f, 0.1f), 1.0f);
    k.poster(V3(0, 0.55f, 1.38f), 3, 2.4f, 0.22f, V3(1.3f, 0.7f, 0.1f), 1.0f);
    k.sign(V3(-4.4f, 0, 19.8f), PI, 2.6f, V3(0.78f, 0.10f, 0.08f), V3(1.0f, 1.0f, 0.95f));     // dead-end style plate (original art)
    k.sign(V3(4.4f, 0, -19.8f), 0.0f, 2.6f, V3(0.15f, 0.30f, 0.62f), V3(1.0f, 1.0f, 0.95f));
    // ---- openings: frames, glass colliders (visual + shoot-through), door trim
    for (const Opn& o : opn) drawOpening(k, o);
    // ---- outside the boundary: skyline of neighbouring houses and trees (visual only, beyond the colliders)
    struct Sky { V3 c, s; V3 col, roof; };
    Sky sky[] = {
        {{-38, 3.5f, 8}, {10, 7, 12}, {0.82f, 0.74f, 0.58f}, {0.45f, 0.24f, 0.2f}}, {{-38, 3.5f, -10}, {10, 7, 11}, {0.60f, 0.70f, 0.72f}, {0.3f, 0.34f, 0.36f}},
        {{38, 3.5f, 9}, {10, 7, 11}, {0.78f, 0.70f, 0.66f}, {0.35f, 0.3f, 0.3f}}, {{38, 3.5f, -9}, {10, 7, 12}, {0.84f, 0.82f, 0.72f}, {0.4f, 0.26f, 0.22f}},
        {{-10, 3.2f, 31}, {12, 6.4f, 9}, {0.70f, 0.62f, 0.54f}, {0.3f, 0.3f, 0.34f}}, {{14, 3.5f, 31}, {11, 7, 9}, {0.62f, 0.66f, 0.74f}, {0.42f, 0.24f, 0.2f}},
        {{-8, 3.5f, -31}, {12, 7, 9}, {0.80f, 0.76f, 0.62f}, {0.3f, 0.36f, 0.38f}}, {{16, 3.2f, -31}, {12, 6.4f, 9}, {0.74f, 0.66f, 0.6f}, {0.4f, 0.28f, 0.24f}},
    };
    for (auto& s : sky) {
        k.box(MAT_CONCRETE, s.c, s.s, s.col, false, 4.0f);
        k.box(MAT_ASPHALT, s.c + V3(0, s.s.y * 0.5f + 0.5f, 0), V3(s.s.x + 0.8f, 1.0f, s.s.z + 0.8f), s.roof, false, 3.0f);
    }
    for (int i = 0; i < 9; i++) {
        float tx = -30.0f + i * 7.5f, tz = (i & 1) ? 26.0f : -26.0f;
        k.cyl(MAT_WOOD, V3(tx, 0, tz), 0.35f, 5.0f, V3(0.36f, 0.27f, 0.2f), false, 8);
        k.ellipsoid(MAT_GROUND, Mat4::translation(V3(tx, 7.0f, tz)), V3(3.2f, 3.0f, 3.2f), V3(0.26f, 0.44f, 0.2f), 14, 9, 0.2f, 70u + i, 1.5f);
    }
    // water tower landmark (south-west, over the wall)
    for (int i = 0; i < 4; i++) {
        float lx = -13.0f + ((i & 1) ? 2.2f : -2.2f), lz = -34.0f + ((i & 2) ? 2.2f : -2.2f);
        k.cyl(MAT_METAL, V3(lx, 0, lz), 0.2f, 9.0f, V3(0.4f, 0.42f, 0.44f), false, 8);
    }
    k.cyl(MAT_METAL, V3(-13.0f, 9.0f, -34.0f), 3.0f, 4.2f, V3(0.72f, 0.72f, 0.70f), false, 18, 2.0f);
    k.cyl(MAT_METAL, V3(-13.0f, 13.2f, -34.0f), 2.2f, 0.9f, V3(0.55f, 0.18f, 0.16f), false, 14, 2.0f);
    // radio mast landmark on the east side
    k.cyl(MAT_METAL, V3(34.0f, 0, 26.0f), 0.25f, 16.0f, V3(0.78f, 0.2f, 0.18f), false, 8);
}
}   // namespace

// ================================================================ build entry (called from MapDefAccess::nuketown in mapdef.cpp)
void buildLevelNuketown(std::vector<AABB>& colliders, std::vector<Lamp>& lamps, std::vector<Ramp>& ramps, Traversal& trav, Mesh* levelMeshes,
                        const Vec3& playerSpawn, const Vec3* enemySpawns, int enemyCount) {
    Builder B;
    buildManifestNuketown(B);
    std::vector<std::string> probs;
    int np = validateManifest(B.V, &probs);
    for (auto& p : probs) logLine("[nuketown] manifest problem: %s", p.c_str());
    if (np) logLine("[nuketown] %d manifest problems", np);

    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0x4E554B45u;
    trav.clear();
    GeoBuildResult br = buildManifest(k, B.V);
    decorate(k, B.opn);
    long tri = 0; int calls = 0;      // frame-time proxy (the headless build has no GL meshes): triangles + non-empty material meshes
    for (int i = 0; i < MAT_COUNT; i++) { tri += (long)k.mb[i].indices.size() / 3; if (!k.mb[i].indices.empty()) calls++; }
    k.finish(levelMeshes);
    trav.addSafetyFloor(-HX - 8, -HZ - 8, HX + 8, HZ + 8, -0.6f);
    (void)br; (void)playerSpawn; (void)enemySpawns; (void)enemyCount;
    // LevelKit::validate assumes a +-37 m map; connectivity is checked on the real nav graph by --maptest / --nuketowntest instead
    logLine("[level nuketown] triangles=%ld draw calls=%d colliders=%d (night depot baseline: 93340 triangles / 416 colliders / 7 meshes)", tri, calls, (int)colliders.size());
}

// manifest accessor for tests / docs
std::vector<GeoItem> nuketownManifest() { Builder B; buildManifestNuketown(B); return B.V; }

// ================================================================ MapDef data (called from the registry entry in mapdef.cpp)
void nuketownFill(MapDef& d) {
    d.key = "nuketown"; d.name = "ELM COURT";
    d.bounds = { -HX, -HZ, HX, HZ };
    d.light = { Vec3(0.68f, 0.76f, 0.86f), 0.0032f, normalize(Vec3(-0.42f, 0.78f, 0.38f)), Vec3(1.30f, 1.22f, 1.06f), Vec3(0.36f, 0.38f, 0.43f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
    d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
    d.teamA = { {-24, 0, 0}, {-25.5f, 0, -3.8f}, {-25.5f, 0, 3.8f}, {-23.4f, 0, -5.0f}, {-23.4f, 0, 5.0f}, {-26, 0, 0} };
    for (auto& p : d.teamA) d.teamB.push_back(Vec3(-p.x, p.y, p.z));
    d.playerSpawn = d.teamA[0];
    d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
    d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
    d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
    d.ffaSpawns = { {-24, 0, -11}, {-24, 0, 11}, {-16, 0, -18.5f}, {-16, 0, 18.5f}, {-3, 0, -18.8f}, {-3, 0, 18.8f},
                    {24, 0, -11}, {24, 0, 11}, {16, 0, -18.5f}, {16, 0, 18.5f}, {3, 0, -18.8f}, {3, 0, 18.8f} };
    d.domPoints = { Vec3(-6.3f, 0, 0), Vec3(0, 0, 0), Vec3(6.3f, 0, 0) };
    d.meta = { "amb_suburb_birds_wind", "thumb_elmcourt", "Mirrored suburban street: two houses, vehicles and backyards.", "small|suburb|day|tdm" };

    PvpRules r;
    r.modeMask = 7;
    r.dangerRadius = 10.0f;
    for (auto& p : d.teamA) { PvpSpawn s; s.pos = p; s.yaw = -1.5708f; r.team[0].push_back(s); }
    for (auto& p : d.teamB) { PvpSpawn s; s.pos = p; s.yaw = 1.5708f; r.team[1].push_back(s); }
    for (auto& p : d.ffaSpawns) { PvpSpawn s; s.pos = p; s.yaw = std::atan2(-(0 - p.x), -(0 - p.z)); r.ffa.push_back(s); }
    const Vec3 fb[4] = { {-25, 0, 5.2f}, {-25, 0, -5.2f}, {25, 0, 5.2f}, {25, 0, -5.2f} };
    for (auto& p : fb) { PvpSpawn s; s.pos = p; s.yaw = p.x < 0 ? -1.5708f : 1.5708f; r.fallback.push_back(s); }
    const char nm[3] = { 'A', 'B', 'C' };
    for (int i = 0; i < 3; i++) { PvpPoint pt; pt.pos = d.domPoints[i]; pt.radius = 3.0f; pt.name = nm[i]; r.points.push_back(pt); }
    pvpRegisterRules(d.id, r);
}
