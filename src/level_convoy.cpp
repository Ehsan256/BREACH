// AMBUSH PASS: dedicated CONVOY AMBUSH map.
//
// A ~1,112 m serpentine escort route (about half a Death Race lap:
// deathRaceTrackLength() ~= 2,323 m). At the truck's 3.0 m/s cap that
// is 6.2 minutes of pure rolling and roughly 7-8 minutes contested
// (one contester slows it to 40%, two stop it), inside a 10-minute
// clock. Six legs, five hairpin-ish bends, seven authored ambush
// zones, checkpoints at 1/3 and 2/3.
//
// Nothing here invents art: the road treatment and paint tints are
// level_death_race.cpp's, building/ground/prop colours are
// level_street.cpp's (BLACKOUT STREET), the lighting preset is
// level_nuketown.cpp's, and every prop is a LevelKit street prop
// (jersey, container, crate, sandbag, streetLamp, wreck car...).
// Buildings and ambush cover are placed from the centreline at fixed
// lateral offsets and clearance-checked in code, so no collider can
// enter the truck corridor -- phase6_test rebuilds the level and
// asserts >4.2 m clearance from the centreline over every collider.
#include "game.h"
#include "level_kit.h"
#include "level_convoy.h"
#include "phase6.h"
#include <cmath>

namespace {
// Paint tints: level_death_race.cpp verbatim.
const Vec3 paintWhite(1.60f, 1.62f, 1.60f), paintRed(1.48f, .50f, .44f),
           paintYellow(1.52f, 1.20f, .60f), paintBlack(.20f, .21f, .23f);
// Building / ground / prop colours: level_street.cpp verbatim.
const Vec3 concrete(.76f, .78f, .77f), concreteDark(.48f, .51f, .52f),
           trim(.57f, .60f, .60f), roofSlab(.66f, .64f, .60f),
           hangarMetal(.48f, .59f, .62f), barracks(.78f, .79f, .74f),
           garage(.84f, .80f, .70f), glassDark(.07f, .10f, .13f),
           windowLit(1.3f, .95f, .5f), awningRed(.62f, .20f, .16f),
           skylineCol(.33f, .38f, .41f), lampCol(1.0f, .70f, .36f);
const Vec3 containerCols[6] = {{.62f, .30f, .22f}, {.26f, .39f, .36f}, {.55f, .36f, .24f},
                               {.30f, .35f, .44f}, {.34f, .42f, .30f}, {.72f, .62f, .22f}};
const Vec3 wreckCols[4] = {{.58f, .55f, .5f}, {.42f, .2f, .16f},
                           {.3f, .36f, .42f}, {.5f, .5f, .46f}};

float flatLen(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
Vec3 tangentAt(const std::vector<Vec3>& route, size_t i) {
    const size_t a = i > 0 ? i - 1 : 0;
    const size_t b = i + 1 < route.size() ? i + 1 : route.size() - 1;
    Vec3 d = route[b] - route[a]; d.y = 0;
    return length(d) > .01f ? normalize(d) : Vec3(1, 0, 0);
}
} // namespace

const std::vector<Vec3>& convoyWaypoints() {
    // Six east-west legs joined by bends, start depot SW, finish NW.
    static const std::vector<Vec3> w = {
        {-121, 0, -135}, {-39, 0, -135}, {49, 0, -135}, {102, 0, -115},
        {107, 0, -79}, {68, 0, -58}, {-19, 0, -58}, {-93, 0, -58},
        {-114, 0, -34}, {-107, 0, 2}, {-58, 0, 23}, {29, 0, 23},
        {97, 0, 23}, {119, 0, 47}, {107, 0, 83}, {54, 0, 104},
        {-35, 0, 104}, {-102, 0, 104}, {-124, 0, 128}, {-112, 0, 160},
    };
    return w;
}

std::vector<Vec3> convoySmoothedRoute() {
    // Catmull-Rom through the waypoints (same spline as the Death Race
    // track), 10 samples per span. Bends stay gentle enough that the
    // flanking escort cars remain on the 9 m road.
    const auto& w = convoyWaypoints();
    std::vector<Vec3> p;
    p.push_back(w.front());
    for (const auto& v : w) p.push_back(v);
    p.push_back(w.back());
    std::vector<Vec3> out;
    for (size_t i = 1; i + 2 < p.size(); i++) {
        const Vec3& p0 = p[i - 1]; const Vec3& p1 = p[i];
        const Vec3& p2 = p[i + 1]; const Vec3& p3 = p[i + 2];
        for (int j = 0; j < 10; j++) {
            const float t = j / 10.f, t2 = t * t, t3 = t2 * t;
            out.push_back((p1 * 2.f + (p2 - p0) * t +
                           (p0 * 2.f - p1 * 5.f + p2 * 4.f - p3) * t2 +
                           (p3 - p0 + (p1 - p2) * 3.f) * t3) * .5f);
        }
    }
    out.push_back(w.back());
    for (auto& v : out) v.y = 0;
    return out;
}

float convoyRouteLength() {
    const auto r = convoySmoothedRoute();
    float total = 0;
    for (size_t i = 1; i < r.size(); i++) total += flatLen(r[i - 1], r[i]);
    return total;
}

Vec3 convoyRouteAt(float frac, float lateral) {
    const auto r = convoySmoothedRoute();
    float want = convoyRouteLength() * clampf(frac, 0.f, 1.f);
    for (size_t i = 1; i < r.size(); i++) {
        const float seg = flatLen(r[i - 1], r[i]);
        if (want <= seg) {
            const Vec3 pos = r[i - 1] + (r[i] - r[i - 1]) * (seg > .01f ? want / seg : 0.f);
            const Vec3 d = tangentAt(r, i);
            return pos + Vec3(-d.z, 0, d.x) * lateral;
        }
        want -= seg;
    }
    return r.back();
}

Vec3 convoyCheckpointPos(int index) {
    return convoyRouteAt(index == 0 ? 1.f / 3.f : 2.f / 3.f, 0.f);
}

int convoyMapId() {
    const auto* map = mapDefByKey("convoy");
    return map ? map->id : -1;
}

namespace {
// One ribbon quad between lateral offsets s0..s1 on segment a->b
// (level_death_race.cpp ribbon/paintStrip, same UV conventions).
void ribbon(LevelKit& k, int mat, const Vec3& a, const Vec3& b,
            float s0, float s1, float lift, float tile, Vec3 tint,
            float v0, float v1, bool paintUv = false) {
    Vec3 d = b - a; d.y = 0;
    const float len = length(d);
    if (len < .01f) return;
    d = d / len;
    const Vec3 side(-d.z, 0, d.x);
    const Vec3 P00 = a + side * s0 + Vec3(0, lift, 0);
    const Vec3 P01 = b + side * s0 + Vec3(0, lift, 0);
    const Vec3 P11 = b + side * s1 + Vec3(0, lift, 0);
    const Vec3 P10 = a + side * s1 + Vec3(0, lift, 0);
    const float u0 = paintUv ? .05f : s0 / tile;
    const float u1 = paintUv ? .05f + std::fabs(s1 - s0) / 8.f : s1 / tile;
    const float vv0 = paintUv ? v0 / 8.f : v0 / tile;
    const float vv1 = paintUv ? v1 / 8.f : v1 / tile;
    k.mesh(mat).addQuad(P10, P11, P01, P00, Vec3(0, 1, 0),
                        {u1, vv0}, {u1, vv1}, {u0, vv1}, {u0, vv0}, tint);
}

// Street-style town block: solid walls, roof slab + parapet (Street
// barracks/garage treatment), dark/lit windows, door + awning, rooftop
// clutter. Axis-aligned; placement is clearance-checked by the caller.
void building(LevelKit& k, float cx, float cz, float sx, float sz, float h,
              int mat, Vec3 color, unsigned seed) {
    k.box(mat, {cx, h * .5f, cz}, {sx, h, sz}, color, true, 2.4f);
    k.box(MAT_CONCRETE, {cx, h + .15f, cz}, {sx + .4f, .3f, sz + .4f}, roofSlab, true, 2.2f);
    const float rt = h + .3f, ph = .45f;
    k.box(MAT_CONCRETE, {cx, rt + ph * .5f, cz - sz * .5f}, {sx + .4f, ph, .25f}, trim, true, 1.5f);
    k.box(MAT_CONCRETE, {cx, rt + ph * .5f, cz + sz * .5f}, {sx + .4f, ph, .25f}, trim, true, 1.5f);
    k.box(MAT_CONCRETE, {cx - sx * .5f, rt + ph * .5f, cz}, {.25f, ph, sz + .4f}, trim, true, 1.5f);
    k.box(MAT_CONCRETE, {cx + sx * .5f, rt + ph * .5f, cz}, {.25f, ph, sz + .4f}, trim, true, 1.5f);
    const int cols = std::max(2, (int)(sx / 3.4f));
    for (int face = -1; face <= 1; face += 2)
        for (int i = 0; i < cols; i++) {
            const float x = cx - sx * .5f + (i + .5f) * sx / cols;
            for (float wy : {1.9f, h - 1.5f}) {
                if (wy < 1.2f || wy > h - .8f) continue;
                const bool lit = ((seed + i * 7 + (face > 0 ? 3 : 0)) % 5) == 0;
                k.box(MAT_WHITE, {x, wy, cz + face * (sz * .5f + .03f)}, {1.25f, 1.35f, .06f},
                      lit ? windowLit : glassDark, false, 1.f);
            }
        }
    const float dx = cx - sx * .28f;
    k.box(MAT_METAL, {dx, 1.15f, cz + sz * .5f + .04f}, {1.15f, 2.3f, .08f},
          Vec3(.3f, .42f, .34f), false, 1.f);   // Street locker green
    k.awning({dx, 0, cz + sz * .5f}, 2, 2.2f, 1.1f, 2.65f, awningRed);
    k.box(MAT_METAL, {cx + sx * .24f, rt + .45f, cz - sz * .18f}, {1.8f, .9f, 1.4f},
          Vec3(.42f, .46f, .48f), true, 1.2f);
    k.cyl(MAT_METAL, {cx - sx * .3f, rt, cz + sz * .2f}, .4f, .9f, Vec3(.38f, .4f, .42f), false, 12);
}

// Checkpoint / depot gantry: Death Race gate parts (posts, base,
// checker banner) at truck scale; posts offset 5.9 m, beam at 5.75 m.
void gantry(LevelKit& k, const Vec3& at, const Vec3& tangent, Vec3 stripe) {
    Vec3 d = tangent; d.y = 0; d = normalize(d);
    const Vec3 side(-d.z, 0, d.x);
    const float yaw = std::atan2(-d.x, -d.z);
    for (int s = -1; s <= 1; s += 2) {
        const Vec3 foot = at + side * (s * 5.9f);
        k.box(MAT_CONCRETE, foot + Vec3(0, .3f, 0), {1.f, .6f, 1.f}, Vec3(.55f, .59f, .64f), true, 2.2f);
        k.tube(MAT_METAL, foot, foot + Vec3(0, 6.f, 0), .18f, Vec3(.20f, .24f, .27f), true, 10);
        k.cyl(MAT_CONCRETE, foot + Vec3(0, .62f, 0), .21f, .5f, paintRed, false, 10, 8.f);
    }
    k.tube(MAT_METAL, at - side * 5.9f + Vec3(0, 6.f, 0), at + side * 5.9f + Vec3(0, 6.f, 0),
           .13f, Vec3(.25f, .29f, .34f), false, 10);
    const Mat4 m = Mat4::translation(at + Vec3(0, 5.45f, 0)) * Mat4::rotationY(yaw);
    k.boxM(MAT_METAL, m, {7.f, .85f, .15f}, Vec3(.10f, .15f, .20f), 2.f);
    for (int i = 0; i < 14; i++) for (int row = 0; row < 2; row++) for (float face : {-.09f, .09f})
        k.boxM(MAT_CONCRETE, m * Mat4::translation({-3.25f + i * .5f, .20f - row * .40f, face}),
               {.5f, .40f, .035f}, (i + row) % 2 ? paintWhite : paintBlack, 8.f);
    k.boxM(MAT_CONCRETE, m * Mat4::translation({0, -.62f, 0}), {11.6f, .3f, .1f}, stripe, 8.f);
    k.lamps.push_back({at + Vec3(0, 5.2f, 0), Vec3(1.f, .82f, .55f)});
}

// Clearance of an axis-aligned rect from the whole centreline.
float rectClearance(const std::vector<Vec3>& route, float cx, float cz, float sx, float sz) {
    float best = 1e9f;
    for (const auto& p : route) {
        const float dx = std::max(std::fabs(p.x - cx) - sx * .5f, 0.f);
        const float dz = std::max(std::fabs(p.z - cz) - sz * .5f, 0.f);
        best = std::min(best, std::sqrt(dx * dx + dz * dz));
    }
    return best;
}
} // namespace

void buildConvoyLevel(Game& g) {
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0xC04701u;
    const auto route = convoySmoothedRoute();
    const float x0 = -152, x1 = 152, z0 = -168, z1 = 188;

    // ---------------------------------------------------------------- ground
    // Street ground plane (tint/uv verbatim), sized to the serpentine.
    k.plane(MAT_GROUND, {0, 0, 10}, 360, 430, Vec3(.72f, .76f, .70f), 4.0f, 0.f);
    // Asphalt repair patches (Street) + side streets between legs.
    for (float z : {-96.f, -16.f, 64.f, 144.f})
        k.plane(MAT_ASPHALT, {0, 0, z}, 270, 8, Vec3(1, 1, 1), 4.0f, .012f);
    for (float x : {-70.f, 0.f, 70.f})
        k.plane(MAT_ASPHALT, {x, 0, 10}, 8, 340, Vec3(1, 1, 1), 4.0f, .010f);
    for (int i = 0; i < 14; i++) {
        const float px = -130.f + (i * 47 % 260), pz = -150.f + (i * 83 % 320);
        k.plane(MAT_ASPHALT, {px, 0, pz}, 3.2f, 5.0f, Vec3(.66f, .65f, .64f), 2.0f, .017f);
    }
    // Depot aprons: Street hangar/barracks floor concrete.
    k.plane(MAT_CONCRETE, {-121, 0, -135}, 36, 30, Vec3(.52f, .52f, .5f), 3.0f, .02f);
    k.plane(MAT_CONCRETE, {-112, 0, 160}, 32, 32, Vec3(.55f, .54f, .52f), 3.0f, .02f);
    for (int i = 0; i < 5; i++) {
        k.box(MAT_WHITE, {-133.f + i * 5.f, .03f, -124.5f}, {.16f, .01f, 7.f},
              Vec3(1.0f, .98f, .9f) * .85f, false, 1.f);
        k.box(MAT_WHITE, {-124.f + i * 5.f, .03f, 171.f}, {.16f, .01f, 7.f},
              Vec3(1.0f, .98f, .9f) * .85f, false, 1.f);
    }

    // ---------------------------------------------------------------- road ribbon
    // Death Race treatment: gravel runoff, asphalt bands with polished
    // wheel lanes, concrete-paint edge lines and worn centre dashes.
    float travelled = 0;
    for (size_t i = 1; i < route.size(); i++) {
        const Vec3& a = route[i - 1];
        const Vec3& b = route[i];
        const float seg = flatLen(a, b);
        const float wear = .94f + .11f * lvNoise3(travelled * .011f, 3.7f, 0, 41);
        ribbon(k, MAT_GROUND, a, b, -6.3f, 6.3f, .022f, 2.6f,
               Vec3(1.02f, .94f, .82f) * wear, travelled, travelled + seg);
        const float bands[][2] = {{-4.5f, -2.6f}, {-2.6f, -.9f}, {-.9f, .9f}, {.9f, 2.6f}, {2.6f, 4.5f}};
        const float bandF[] = {.93f, .87f, 1.0f, .87f, .93f};
        for (int bi = 0; bi < 5; bi++)
            ribbon(k, MAT_ASPHALT, a, b, bands[bi][0], bands[bi][1], .045f, 3.4f,
                   Vec3(.96f, .99f, 1.05f) * (wear * bandF[bi]), travelled, travelled + seg);
        for (int s = -1; s <= 1; s += 2)
            ribbon(k, MAT_CONCRETE, a, b, s * 4.02f, s * 4.28f, .058f, 8.f,
                   paintWhite * (.86f * wear), travelled, travelled + seg, true);
        if ((i % 2) == 0)
            ribbon(k, MAT_CONCRETE, a, b, -.09f, .09f, .058f, 8.f,
                   paintYellow * (.78f * wear), travelled, travelled + seg, true);
        travelled += seg;
    }
    for (int cp = 0; cp < 2; cp++) {
        const Vec3 at = convoyCheckpointPos(cp);
        size_t best = 1; float bd = 1e9f;
        for (size_t i = 1; i < route.size(); i++) {
            const float d = flatLen(route[i], at);
            if (d < bd) { bd = d; best = i; }
        }
        ribbon(k, MAT_CONCRETE, route[best - 1], route[best], -4.5f, 4.5f, .062f, 8.f,
               paintRed * .9f, 0, 2.2f, true);
        gantry(k, at, tangentAt(route, best), paintRed);
        const Vec3 side(-tangentAt(route, best).z, 0, tangentAt(route, best).x);
        k.sign(at + side * 7.4f, std::atan2(-side.x, -side.z), 2.6f,
               Vec3(.30f, .35f, .44f), paintYellow);
        k.bollard(at - side * 5.6f, .85f, concreteDark);
        k.bollard(at + side * 5.6f, .85f, concreteDark);
    }
    // End gates use the route's own tangent so both posts stay clear of the
    // truck corridor (a hand-picked tangent swung a post inside 2 m).
    gantry(k, route.front(), tangentAt(route, 0), paintYellow);
    gantry(k, route.back(), tangentAt(route, route.size() - 1), paintWhite);

    // ---------------------------------------------------------------- buildings
    // Placed from the centreline every ~44 m (front row, offset 21 m)
    // and ~97 m (back row, offset 37 m), alternating sides, Street
    // materials/colours in cycle. Any rect that would come within
    // 13.5 m of ANY part of the route (next leg included) is skipped.
    const struct { float sx, sz, h; int mat; Vec3 col; } kinds[4] = {
        {18, 12, 7, MAT_METAL, hangarMetal}, {16, 12, 6, MAT_CONCRETE, barracks},
        {20, 14, 8, MAT_CONCRETE, garage}, {14, 12, 5.5f, MAT_CONCRETE, concrete},
    };
    float distFront = 0, distBack = 0; int placed = 0;
    for (size_t i = 1; i < route.size(); i++) {
        const float seg = flatLen(route[i - 1], route[i]);
        distFront += seg; distBack += seg;
        const bool front = distFront >= 44.f;
        if (!front && distBack < 97.f) continue;
        const float offset = front ? 21.f : 37.f;
        if (front) distFront = 0; else distBack = 0;
        const Vec3 d = tangentAt(route, i);
        const Vec3 side(-d.z, 0, d.x);
        const int s = (placed % 2) ? 1 : -1;
        const auto& kind = kinds[placed % 4];
        const Vec3 at = route[i] + side * (s * offset);
        placed++;
        if (at.x < x0 + 14 || at.x > x1 - 14 || at.z < z0 + 12 || at.z > z1 - 12) continue;
        if (rectClearance(route, at.x, at.z, kind.sx, kind.sz) < 13.5f) continue;
        building(k, at.x, at.z, kind.sx, kind.sz, kind.h, kind.mat, kind.col,
                 3 + placed * 6);
    }
    // Depot buildings.
    building(k, -128, -158, 20, 12, 6, MAT_METAL, hangarMetal, 101);
    building(k, -104, -156, 16, 12, 5.5f, MAT_CONCRETE, barracks, 103);
    building(k, -92, 168, 18, 12, 6, MAT_CONCRETE, garage, 107);
    building(k, -130, 176, 16, 12, 5.5f, MAT_CONCRETE, concrete, 109);

    // ---------------------------------------------------------------- ambush zones
    // Seven zones: container stack (Street palette) with stairs,
    // sandbag nest, crates/barrels, jersey pair -- all offset from the
    // centreline, alternating sides so the escort must watch both.
    const float zoneFrac[7] = {.10f, .24f, .38f, .52f, .66f, .80f, .92f};
    for (int zi = 0; zi < 7; zi++) {
        const int s = (zi % 2) ? 1 : -1;
        const Vec3 centre = convoyRouteAt(zoneFrac[zi], 0.f);
        const Vec3 ahead = convoyRouteAt(zoneFrac[zi] + .01f, 0.f);
        Vec3 d = ahead - centre; d.y = 0; d = normalize(d);
        const Vec3 side(-d.z, 0, d.x);
        const float yaw = std::atan2(-d.x, -d.z);
        const Vec3 stackAt = centre + side * (s * 11.5f);
        k.container(stackAt + Vec3(0, 1.3f, 0), yaw, containerCols[zi % 6]);
        k.container(stackAt + Vec3(0, 3.9f, 0), yaw, containerCols[(zi + 2) % 6]);
        // Stairs up the stack, running parallel to the road.
        const Vec3 foot = stackAt - d * 7.5f + side * (s * 1.8f);
        const int dir = std::fabs(d.x) > std::fabs(d.z) ? (d.x > 0 ? 0 : 1)
                                                        : (d.z > 0 ? 2 : 3);
        k.stairs(MAT_METAL, foot, dir, 1.5f, 2.6f, Vec3(.50f, .52f, .54f), true);
        k.sandbagWall(centre + side * (s * 8.2f) - d * 2.5f,
                      centre + side * (s * 8.2f) + d * 2.5f, 3);
        k.crateStack(centre - side * (s * 9.5f) + d * 3.f, 1.3f, yaw + .3f, 2);
        k.barrelStack(centre - side * (s * 9.5f) - d * 3.f, 3, yaw);
        k.jersey(centre + side * (s * 6.9f) + d * 6.f, yaw, 3.4f);
        k.jersey(centre - side * (s * 6.9f) - d * 6.f, yaw, 3.4f);
        k.dumpster(centre + side * (s * 13.f) + d * 6.f, yaw, Vec3(.18f, .32f, .2f));
        k.tireStack(centre - side * (s * 8.8f) + d * 7.f, 4);
    }
    // Depot cover.
    k.container({-132, 1.3f, -122}, .3f, containerCols[1]);
    k.container({-108, 1.3f, -148}, -.2f, containerCols[3]);
    k.container({-100, 1.3f, 150}, .9f, containerCols[4]);
    k.sandbagWall({-112, 0, -126}, {-112, 0, -121}, 3);
    k.sandbagWall({-102, 0, 152}, {-102, 0, 157}, 3);
    k.tankH({-140, 0, -146}, 1.1f, 5.f, 0.f, Vec3(.55f, .56f, .52f));
    k.tankV({-96, 0, 178}, 1.2f, 3.6f, Vec3(.46f, .5f, .52f), true);
    k.crateStack({-134, 0, -138}, 1.3f, .2f, 2);
    k.barrelStack({-104, 0, 166}, 3, .4f);

    // ---------------------------------------------------------------- roadside props
    // Jerseys / Street lamps / crates from the centreline at fixed
    // offsets; wreck cars (Street colours/kinds) parked parallel.
    float dist = 0;
    int propIndex = 0;
    for (size_t i = 1; i < route.size(); i++) {
        dist += flatLen(route[i - 1], route[i]);
        if (dist < 16.f) continue;
        dist = 0;
        propIndex++;
        const Vec3 d = tangentAt(route, i);
        const Vec3 side(-d.z, 0, d.x);
        const float yaw = std::atan2(-d.x, -d.z);
        const int s = (propIndex % 2) ? 1 : -1;
        if (propIndex % 4 == 0) {
            const Vec3 at = route[i] + side * (s * 6.9f);
            k.jersey(at, yaw, 3.4f);
            k.jersey(at + d * 3.6f, yaw, 3.4f);
        } else if (propIndex % 4 == 1) {
            const Vec3 at = route[i] + side * (s * 6.5f);
            const Vec3 arm = side * (float)-s;
            k.streetLamp(at, std::atan2(arm.x, arm.z), 5.0f, lampCol);
        } else if (propIndex % 4 == 2) {
            const Vec3 at = route[i] + side * (s * 8.8f);
            k.crate(at + Vec3(0, .65f, 0), 1.3f, yaw + .3f);
            k.barrel(at + d * 1.8f, propIndex % 3);
        } else {
            const Vec3 at = route[i] + side * (s * 9.2f);
            k.car(at, yaw + (s > 0 ? PI : 0.f), wreckCols[propIndex % 4], true, propIndex % 4);
        }
    }

    // ---------------------------------------------------------------- perimeter + skyline
    const float wallH = 3.2f;
    const Vec3 wallCol(.74f, .72f, .68f);   // Street perimeter
    k.box(MAT_CONCRETE, {(x0 + x1) * .5f, wallH * .5f, z0}, {x1 - x0, wallH, .8f}, wallCol, true, 2.4f);
    k.box(MAT_CONCRETE, {(x0 + x1) * .5f, wallH * .5f, z1}, {x1 - x0, wallH, .8f}, wallCol, true, 2.4f);
    k.box(MAT_CONCRETE, {x0, wallH * .5f, (z0 + z1) * .5f}, {.8f, wallH, z1 - z0}, wallCol, true, 2.4f);
    k.box(MAT_CONCRETE, {x1, wallH * .5f, (z0 + z1) * .5f}, {.8f, wallH, z1 - z0}, wallCol, true, 2.4f);
    for (float x = x0 + 6; x < x1; x += 12.f) {
        k.box(MAT_CONCRETE, {x, wallH * .5f, z0 + .55f}, {.7f, wallH + .5f, .5f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {x, wallH * .5f, z1 - .55f}, {.7f, wallH + .5f, .5f}, trim, true, 1.5f);
    }
    unsigned sd = 3;
    for (int i = 0; i < 9; i++) {
        const float sx = -150.f + i * 38.f;
        for (float sz : {z0 - 26.f, z1 + 26.f}) {
            const float h = 16.f + (i % 3) * 7.f;
            k.box(MAT_CONCRETE, {sx, h * .5f, sz}, {24, h, 16}, skylineCol, false, 8.f);
            k.windowGrid({sx - 9.f, 3.f, sz + (sz < 0 ? 8.03f : -8.03f)},
                         sz < 0 ? 2 : 3, 7, (int)(h / 3.f), 2.6f, 3.0f, sd++, .22f, windowLit);
            k.cyl(MAT_METAL, {sx + 2.f, h, sz}, 1.4f, 2.2f, Vec3(.4f, .36f, .32f), false, 10);
        }
    }

    k.finish(g.levelMeshes);
    k.finishGlow(g.glowMesh);
}

void convoyDefine(MapDef& d) {
    d.key = "convoy"; d.name = "AMBUSH PASS"; d.build = buildConvoyLevel;
    d.bounds = {-152, -168, 152, 188};
    d.modes = MM_TDM | MM_PRACTICE;
    d.light = {{.68f, .76f, .86f}, .0032f, normalize(Vec3(-.42f, .78f, .38f)),
               {1.30f, 1.22f, 1.06f}, {.36f, .38f, .43f}, 0, false, 6, 1.f, 9.f, 1.f};   // Nuketown preset
    d.meta = {"amb_street_wind_distant_fire", "thumb_convoy",
              "Escort the truck 1.1 km down Ambush Pass: six legs, seven ambush zones, two checkpoints.",
              "convoy|escort|ambush|vehicle"};
    const Vec3 escort[] = {
        {-117, 0, -142}, {-117, 0, -128}, {-111, 0, -142}, {-111, 0, -128},
        {-126, 0, -142}, {-126, 0, -128}, {-115, 0, -130}, {-108, 0, -140},
    };
    // Infected spawns at the ambush zones, 13.5 m off the centreline
    // (outside the 7 m contest ring), alternating sides; forward
    // respawns near the truck take over once it is rolling.
    std::vector<Vec3> infected;
    const float zoneFrac[7] = {.10f, .24f, .38f, .52f, .66f, .80f, .92f};
    for (int zi = 0; zi < 7; zi++) {
        const int s = (zi % 2) ? 1 : -1;
        infected.push_back(convoyRouteAt(zoneFrac[zi], s * 13.5f));
        infected.push_back(convoyRouteAt(zoneFrac[zi] + .015f, -s * 13.5f));
    }
    for (const auto& p : escort) { d.teamA.push_back(p); d.ffaSpawns.push_back(p); }
    for (const auto& p : infected) { d.teamB.push_back(p); d.ffaSpawns.push_back(p); }
    d.playerSpawn = escort[6];
    for (int i = 0; i < 9; i++) d.lanSpawns[i] = d.ffaSpawns[i % (int)d.ffaSpawns.size()];

    PvpRules r;
    r.convoyAuthored = true;
    r.convoyRoute = convoySmoothedRoute();
    r.modeMask = 1u << PVP_CONVOY;
    r.respawnDelay = 2.f;
    r.protectTime = 2.f;
    r.dangerRadius = 10.f;
    r.losRange = 90.f;
    r.timeLimit[PVP_CONVOY] = p6::CV_TIME;
    r.scoreLimit[PVP_CONVOY] = p6::CV_CHECKPOINTS;
    const float escortYaw = -PI * .5f;   // face east, down the first leg
    for (const auto& p : escort) r.team[0].push_back({p, escortYaw});
    for (const auto& p : infected) r.team[1].push_back({p, escortYaw});
    r.points = {
        {convoyCheckpointPos(0), 6.f, 'A'},
        {convoyCheckpointPos(1), 6.f, 'B'},
        {convoyWaypoints().back(), 6.f, 'C'},
    };
    for (const auto& s : r.team[0]) r.ffa.push_back(s);
    for (const auto& s : r.team[1]) r.ffa.push_back(s);
    r.fallback = r.ffa;
    pvpRegisterRules(d.id, r);
}
