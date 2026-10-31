#include "level_kit.h"
#include <cmath>

// BLACKOUT STREET - dusk urban compound: road, hangar with mezzanine, two-storey barracks with roof access,
// garage with rooftop, fuel stop, watchtower, container yards with stairs.

static inline Vec3 C3(float r, float g, float b) { return Vec3(r, g, b); }

void Game::buildLevelStreet() {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0xB1ACC0u;

    const Vec3 concrete(0.76f, 0.78f, 0.77f), concreteDark(0.48f, 0.51f, 0.52f), trim(0.57f, 0.60f, 0.60f);
    const Vec3 paintY(1.25f, 1.05f, 0.55f), paintW(1.0f, 0.98f, 0.9f);

    // ---------------------------------------------------------------- ground & road
    k.plane(MAT_GROUND, {0, 0, 0}, 150, 150, {0.72f, 0.76f, 0.70f}, 4.0f, 0.0f);
    k.plane(MAT_ASPHALT, {0, 0, 0}, 14.4f, 76, {1, 1, 1}, 4.0f, 0.012f);
    // Raised sidewalks and low kerbs have matching steppable collision.
    for (int s = -1; s <= 1; s += 2) {
        k.box(MAT_CONCRETE, {s * 9.2f, -0.03f, 0}, {3.4f, 0.12f, 74}, {0.78f, 0.77f, 0.74f}, true, 2.0f);
        k.box(MAT_CONCRETE, {s * 7.45f, 0.07f, 0}, {0.3f, 0.14f, 74}, {0.85f, 0.84f, 0.8f}, true, 1.0f);
        for (int i = 0; i < 18; i++) k.box(MAT_CONCRETE, {s * 9.2f, 0.032f, -34.0f + i * 4.0f}, {3.4f, 0.004f, 0.05f}, {0.5f, 0.5f, 0.48f}, false, 1.0f);
    }
    // lane markings
    for (int i = 0; i < 20; i++) k.box(MAT_WHITE, {0, 0.02f, 35.0f - i * 3.7f}, {0.16f, 0.01f, 1.9f}, paintY, false, 1.0f);
    for (int s = -1; s <= 1; s += 2) k.box(MAT_WHITE, {s * 6.4f, 0.02f, 0}, {0.14f, 0.01f, 74}, paintW * 0.85f, false, 1.0f);
    for (int z : {16, -24}) for (int i = 0; i < 7; i++) k.plane(MAT_WHITE, {-5.4f + i * 1.8f, 0, (float)z}, 0.55f, 3.4f, paintW * 0.92f, 1.0f, 0.02f);
    // arrows & stop lines
    k.box(MAT_WHITE, {-3.2f, 0.02f, 21.5f}, {0.3f, 0.01f, 2.4f}, paintW * 0.8f, false, 1.0f);
    k.box(MAT_WHITE, {-3.2f, 0.02f, 23.0f}, {1.0f, 0.01f, 0.3f}, paintW * 0.8f, false, 1.0f);
    k.box(MAT_WHITE, {0, 0.02f, 12.2f}, {12.8f, 0.01f, 0.35f}, paintW * 0.9f, false, 1.0f);
    // manholes, oil, puddles, cracks
    k.manhole({-2.6f, 0, 8.0f}, 0.45f); k.manhole({3.1f, 0, -14.0f}, 0.45f); k.manhole({-1.5f, 0, -30.0f}, 0.45f);
    k.puddle({-4.6f, 0, 11.0f}, 1.5f, 0.9f, 0.3f); k.puddle({4.9f, 0, -20.0f}, 1.2f, 1.5f, 0.8f);
    k.puddle({1.5f, 0, 28.0f}, 1.1f, 0.7f, 1.2f); k.puddle({-3.0f, 0, -6.0f}, 1.6f, 1.0f, 2.0f);
    k.plane(MAT_ASPHALT, {-1.4f, 0, -3.0f}, 3.2f, 5.0f, {0.66f, 0.65f, 0.64f}, 2.0f, 0.017f);
    k.plane(MAT_ASPHALT, {2.0f, 0, 21.0f}, 2.4f, 3.4f, {0.64f, 0.63f, 0.62f}, 2.0f, 0.017f);

    // ---------------------------------------------------------------- perimeter + skyline
    k.perimeter(MAT_CONCRETE, 36.0f, 3.2f, 0.8f, {0.74f, 0.72f, 0.68f}, trim, 6.0f);
    // razor wire coils on the wall tops
    for (int s = -1; s <= 1; s += 2) {
        for (float t = -35.0f; t < 35.0f; t += 3.0f) {
            k.torus(MAT_METAL, Mat4::translation({s * 36.0f, 3.55f, t + 1.5f}) * Mat4::rotationZ(PI * 0.5f), 0.28f, 0.015f, {0.5f, 0.5f, 0.52f}, 8, 3, 1.0f);
            k.torus(MAT_METAL, Mat4::translation({t + 1.5f, 3.55f, s * 36.0f}) * Mat4::rotationX(PI * 0.5f), 0.28f, 0.015f, {0.5f, 0.5f, 0.52f}, 8, 3, 1.0f);
        }
    }
    struct Sky { Vec3 c, s; };
    Sky sky[] = {{{-58, 13, -55}, {18, 26, 14}}, {{-34, 9, -62}, {16, 18, 12}}, {{-8, 16, -66}, {18, 32, 14}}, {{18, 11, -60}, {20, 22, 12}},
                 {{46, 15, -58}, {16, 30, 14}}, {{68, 8, -48}, {18, 16, 12}}, {{-60, 7, 18}, {14, 14, 18}}, {{62, 9, 20}, {16, 18, 20}}};
    unsigned sd = 3;
    for (auto& s : sky) {
        k.box(MAT_CONCRETE, s.c, s.s, {0.33f, 0.38f, 0.41f}, false, 8.0f);
        int cols = (int)(s.s.x / 2.6f), rows = (int)(s.s.y / 3.0f);
        if (s.c.z < -40) k.windowGrid({s.c.x - s.s.x * 0.5f + 1.3f, s.c.y - s.s.y * 0.5f + 2.0f, s.c.z + s.s.z * 0.5f + 0.03f}, 2, cols, rows, 2.6f, 3.0f, sd++, 0.22f, {1.3f, 0.95f, 0.5f});
        else if (s.c.x < 0) k.windowGrid({s.c.x + s.s.x * 0.5f + 0.03f, s.c.y - s.s.y * 0.5f + 2.0f, s.c.z - s.s.z * 0.5f + 1.3f}, 0, (int)(s.s.z / 2.6f), rows, 2.6f, 3.0f, sd++, 0.2f, {1.3f, 0.95f, 0.5f});
        else k.windowGrid({s.c.x - s.s.x * 0.5f - 0.03f, s.c.y - s.s.y * 0.5f + 2.0f, s.c.z - s.s.z * 0.5f + 1.3f}, 1, (int)(s.s.z / 2.6f), rows, 2.6f, 3.0f, sd++, 0.2f, {1.3f, 0.95f, 0.5f});
        // rooftop water tank
        k.cyl(MAT_METAL, {s.c.x + 2.0f, s.c.y + s.s.y * 0.5f, s.c.z}, 1.4f, 2.2f, {0.4f, 0.36f, 0.32f}, false, 10);
    }
    for (int i = 0; i < 7; i++) k.box(MAT_CONCRETE, {-70.0f + i * 24.0f, 2.0f, -80.0f}, {30.0f, 4.0f + (i % 3) * 3.0f, 10.0f}, {0.32f, 0.30f, 0.30f}, false, 10.0f);

    // ---------------------------------------------------------------- HANGAR (west) with mezzanine
    {
        Vec3 wc(0.48f, 0.59f, 0.62f);
        const float H = 6.9f;
        k.plane(MAT_CONCRETE, {-17.0f, 0, -12.0f}, 15.2f, 13.4f, {0.52f, 0.52f, 0.5f}, 3.0f, 0.02f);
        k.plane(MAT_METAL, {-14.5f, 0, -9.0f}, 2.6f, 1.8f, {0.10f, 0.10f, 0.11f}, 2.0f, 0.025f);
        k.wall(MAT_METAL, false, -24.5f, -19.0f, -5.0f, 0.6f, 0, H, wc, {{-17.5f, -15.5f, 4.6f, 5.8f}, {-12.5f, -10.5f, 4.6f, 5.8f}, {-8.5f, -6.5f, 4.6f, 5.8f}}, 2.0f, true, {0.5f, 0.52f, 0.54f});
        k.wall(MAT_METAL, false, -9.5f, -19.0f, -5.0f, 0.6f, 0, H, wc, {{-13.6f, -11.0f, 0, 2.7f}, {-17.5f, -15.5f, 4.6f, 5.8f}, {-8.5f, -6.5f, 4.6f, 5.8f}}, 2.0f, true, {0.5f, 0.52f, 0.54f});
        k.wall(MAT_METAL, true, -18.7f, -24.8f, -9.2f, 0.6f, 0, H + 0.5f, wc, {{-20.0f, -14.0f, 4.6f, 5.8f}}, 2.0f, true, {0.5f, 0.52f, 0.54f});
        k.box(MAT_METAL, {-17.0f, 6.3f, -5.15f}, {15.6f, 1.3f, 0.5f}, {0.55f, 0.58f, 0.60f}, true);
        // arched roof + tie beams + roof collider
        k.vault(MAT_METAL, Mat4::translation({-17.0f, H, -12.0f}), 8.0f, 2.0f, 14.4f, {0.60f, 0.64f, 0.66f}, 16, 2.0f);
        k.colBox({-17.0f, 7.2f, -12.0f}, {16.2f, 0.6f, 14.4f});
        for (int i = 0; i < 5; i++) {
            float z = -18.0f + i * 3.2f;
            k.tube(MAT_METAL, {-24.2f, 6.2f, z}, {-9.8f, 6.2f, z}, 0.07f, {0.46f, 0.48f, 0.5f}, false, 8);
            k.box(MAT_WHITE, {-17.0f, 6.05f, z}, {5.0f, 0.04f, 0.18f}, {1.9f, 1.8f, 1.5f}, false, 1.0f);
        }
        lamps.push_back({{-17.0f, 5.8f, -12.0f}, {0.95f, 0.85f, 0.6f}});
        // mezzanine: west + north catwalks, stairs up from the front
        k.catwalk({-23.3f, 3.0f, -9.9f}, {-23.3f, 3.0f, -17.6f}, 1.8f, {0.42f, 0.44f, 0.46f}, true, true);
        k.catwalk({-23.0f, 3.0f, -17.55f}, {-10.4f, 3.0f, -17.55f}, 1.7f, {0.42f, 0.44f, 0.46f}, true, true);
        k.stairs(MAT_METAL, {-23.3f, 0, -5.7f}, 3, 1.7f, 3.0f, {0.50f, 0.52f, 0.54f}, true);
        for (float x = -22.0f; x < -10.0f; x += 4.0f) k.box(MAT_METAL, {x, 1.5f, -17.55f}, {0.18f, 3.0f, 0.18f}, {0.4f, 0.42f, 0.44f}, true, 1.0f);
        // interior
        k.shelf({-17.2f, 0, -17.85f}, 0, 6.0f, 2.4f, 0.7f);
        k.shelf({-12.0f, 0, -17.85f}, 0, 3.4f, 2.4f, 0.7f);
        k.forklift({-14.0f, 0, -9.5f}, 0.5f, {0.85f, 0.62f, 0.12f});
        k.crateStack({-21.5f, 0, -8.2f}, 1.2f, 0.1f, 2);
        k.crate({-20.2f, 0.5f, -8.0f}, 1.0f, 0.4f);
        k.barrelStack({-12.0f, 0, -7.0f}, 3, 0.3f);
        k.cableSpool({-20.5f, 0, -13.5f});
        k.pallet({-15.5f, 0, -14.5f}, 0.2f);
        k.crate({-15.5f, 0.55f, -14.5f}, 1.1f, 0.2f);
        k.tireStack({-11.0f, 0, -15.0f}, 4);
        k.pipeRun({-24.0f, 1.0f, -6.0f}, {-24.0f, 1.0f, -9.0f}, 0.1f, {0.5f, 0.3f, 0.2f}, 1);
        for (int i = 0; i < 3; i++) k.pipeRun({-24.1f, 0.55f + i * 0.4f, -9.0f}, {-24.1f, 0.55f + i * 0.4f, -17.0f}, 0.1f, {0.34f, 0.3f, 0.26f}, 2);
        // painted bay lines & sign
        k.box(MAT_WHITE, {-17.0f, 0.03f, -7.4f}, {13.0f, 0.01f, 0.18f}, paintY, false, 1.0f);
        k.box(MAT_WHITE, {-17.0f, 5.5f, -4.85f}, {5.0f, 0.5f, 0.05f}, {0.9f, 0.35f, 0.18f}, false, 1.0f);
        k.box(MAT_WHITE, {-17.0f, 5.5f, -4.82f}, {4.4f, 0.12f, 0.04f}, {1.6f, 1.5f, 1.3f}, false, 1.0f);
        // exterior detail: pipe racks, drums, vents
        for (int i = 0; i < 3; i++) k.pipeRun({-25.0f, 0.55f + i * 0.42f, -5.2f}, {-25.0f, 0.55f + i * 0.42f, -18.5f}, 0.12f, {0.34f, 0.3f, 0.26f}, 4);
        k.tankV({-28.0f, 0, -14.0f}, 1.2f, 3.4f, {0.46f, 0.5f, 0.52f}, true);
        k.tankH({-29.5f, 0, -24.0f}, 1.0f, 4.0f, 0.0f, {0.55f, 0.56f, 0.52f});
        k.barrel({-8.3f, 0, -21.0f}, 0); k.barrel({-9.1f, 0, -21.6f}, 1);
    }

    // ---------------------------------------------------------------- BARRACKS (east): 2 floors + roof access
    {
        Vec3 wc(0.78f, 0.79f, 0.74f);
        k.plane(MAT_CONCRETE, {18.0f, 0, -10.0f}, 13.4f, 9.4f, {0.55f, 0.54f, 0.52f}, 3.0f, 0.02f);
        auto wins = [&](float a, float b, float c, float d) { return std::vector<Opening>{{a, b, 1.0f, 2.3f}, {c, d, 4.2f, 5.2f}}; };
        // south wall with door + windows
        {
            auto ops = wins(12.2f, 14.2f, 12.2f, 14.2f);
            ops.push_back({16.7f, 19.3f, 0, 2.5f}); ops.push_back({21.8f, 23.8f, 1.0f, 2.3f}); ops.push_back({21.8f, 23.8f, 4.2f, 5.2f});
            ops.push_back({15.5f, 16.0f, 4.2f, 5.2f}); ops.push_back({20.0f, 20.5f, 4.2f, 5.2f});
            k.wall(MAT_CONCRETE, true, -5.25f, 11.0f, 25.0f, 0.5f, 0, 5.5f, wc, ops, 2.4f, true, {0.6f, 0.58f, 0.54f});
        }
        k.wall(MAT_CONCRETE, true, -14.75f, 11.0f, 25.0f, 0.5f, 0, 5.5f, wc, {{14.0f, 15.5f, 1.0f, 2.3f}, {21.0f, 22.5f, 1.0f, 2.3f}, {13.0f, 15.0f, 4.2f, 5.2f}, {19.0f, 21.0f, 4.2f, 5.2f}}, 2.4f, true, {0.6f, 0.58f, 0.54f});
        k.wall(MAT_CONCRETE, false, 11.25f, -15.0f, -5.0f, 0.5f, 0, 5.5f, wc, {{-9.2f, -7.2f, 0, 2.4f}, {-13.2f, -11.6f, 1.0f, 2.3f}, {-13.2f, -11.6f, 4.2f, 5.2f}, {-8.0f, -6.5f, 4.2f, 5.2f}}, 2.4f, true, {0.6f, 0.58f, 0.54f});
        k.wall(MAT_CONCRETE, false, 24.75f, -15.0f, -5.0f, 0.5f, 0, 5.5f, wc, {{-12.5f, -11.0f, 1.0f, 2.3f}, {-8.5f, -7.0f, 1.0f, 2.3f}, {-13.0f, -11.5f, 4.2f, 5.2f}, {-8.5f, -7.0f, 4.2f, 5.2f}}, 2.4f, true, {0.6f, 0.58f, 0.54f});
        // first-floor slab with stairwell hole
        k.box(MAT_CONCRETE, {16.9f, 3.05f, -10.0f}, {11.8f, 0.3f, 10.0f}, {0.62f, 0.60f, 0.57f}, true);
        k.box(MAT_CONCRETE, {23.9f, 3.05f, -6.94f}, {2.2f, 0.3f, 3.88f}, {0.62f, 0.60f, 0.57f}, true);
        k.stairs(MAT_CONCRETE, {23.7f, 0, -13.5f}, 2, 1.6f, 3.2f, {0.66f, 0.64f, 0.60f}, true);
        // partitions
        k.wall(MAT_CONCRETE, false, 18.0f, -14.5f, -5.5f, 0.25f, 0, 2.9f, {0.78f, 0.74f, 0.66f}, {{-11.0f, -9.0f, 0, 2.3f}}, 2.0f, false);
        k.wall(MAT_CONCRETE, true, -10.0f, 11.5f, 22.6f, 0.25f, 3.2f, 5.5f, {0.78f, 0.74f, 0.66f}, {{16.0f, 18.0f, 3.2f, 5.3f}}, 2.0f, false);
        // roof slab + parapets with a gap for the stairs
        k.box(MAT_CONCRETE, {18.0f, 5.65f, -10.0f}, {14.5f, 0.3f, 10.5f}, {0.66f, 0.64f, 0.60f}, true);
        const float rt = 5.8f, ph = 0.5f;
        k.box(MAT_CONCRETE, {18.0f, rt + ph * 0.5f, -5.0f}, {14.5f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {10.9f, rt + ph * 0.5f, -10.0f}, {0.3f, ph, 10.5f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {25.1f, rt + ph * 0.5f, -10.0f}, {0.3f, ph, 10.5f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {14.4f, rt + ph * 0.5f, -15.1f}, {7.2f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {22.9f, rt + ph * 0.5f, -15.1f}, {4.2f, ph, 0.3f}, trim, true, 1.5f);
        // exterior stairs along the north wall (run east -> west, top lands on the roof)
        k.stairs(MAT_CONCRETE, {27.2f, 0, -16.0f}, 1, 1.6f, rt, {0.66f, 0.64f, 0.60f}, true);
        // rooftop clutter + sandbag nest
        k.sandbagWall({20.5f, rt, -6.0f}, {24.0f, rt, -6.0f}, 3);
        k.sandbagWall({24.0f, rt, -6.0f}, {24.0f, rt, -9.0f}, 3);
        k.box(MAT_METAL, {14.0f, rt + 0.5f, -12.0f}, {1.8f, 1.0f, 1.4f}, {0.42f, 0.46f, 0.48f}, true);
        k.cyl(MAT_METAL, {14.0f, rt + 1.0f, -12.0f}, 0.4f, 0.3f, {0.38f, 0.4f, 0.42f}, false);
        k.box(MAT_METAL, {12.8f, rt + 0.4f, -8.0f}, {1.2f, 0.8f, 1.2f}, {0.38f, 0.42f, 0.44f}, true);
        k.tankV({21.5f, rt, -12.5f}, 0.8f, 1.6f, {0.5f, 0.52f, 0.5f}, false);
        k.pipeRun({13.0f, rt + 0.3f, -13.5f}, {21.5f, rt + 0.3f, -13.5f}, 0.09f, {0.35f, 0.3f, 0.25f}, 3);
        k.tube(MAT_METAL, {16.0f, rt, -9.5f}, {16.0f, rt + 4.5f, -9.5f}, 0.05f, {0.5f, 0.5f, 0.52f}, false, 6);
        // interior: lockers, bunks, desk
        for (int i = 0; i < 5; i++) k.box(MAT_METAL, {12.0f, 1.0f, -14.0f + i * 0.5f}, {0.5f, 2.0f, 0.46f}, {0.3f, 0.42f, 0.34f}, true, 1.0f);
        k.box(MAT_WOOD, {15.5f, 0.45f, -6.6f}, {2.2f, 0.9f, 0.8f}, {0.7f, 0.55f, 0.38f}, true, 1.0f);
        k.crate({20.5f, 0.55f, -12.5f}, 1.1f, 0.2f);
        k.box(MAT_WOOD, {14.5f, 4.1f - 0.5f, -12.5f}, {2.0f, 0.5f, 0.9f}, {0.6f, 0.5f, 0.4f}, true, 1.0f);   // upper floor bunk
        k.box(MAT_WOOD, {14.5f, 3.2f + 0.45f, -7.5f}, {2.0f, 0.9f, 0.9f}, {0.6f, 0.5f, 0.4f}, true, 1.0f);
        lamps.push_back({{18.0f, 2.6f, -9.0f}, {0.8f, 0.6f, 0.35f}});
        // signage
        k.box(MAT_WHITE, {18.0f, 2.95f, -4.95f}, {2.8f, 0.4f, 0.05f}, {0.15f, 0.4f, 0.2f}, false, 1.0f);
        k.box(MAT_WHITE, {18.0f, 2.95f, -4.92f}, {2.2f, 0.1f, 0.04f}, {1.5f, 1.4f, 1.1f}, false, 1.0f);
        // exterior: crates, barrels, sandbag wall at the door
        k.sandbagWall({15.0f, 0, -3.0f}, {17.0f, 0, -3.0f}, 3);
        k.sandbagWall({21.0f, 0, -3.0f}, {23.0f, 0, -3.0f}, 3);
        k.barrelStack({27.2f, 0, -2.0f}, 3, 0.3f);
    }

    // ---------------------------------------------------------------- GARAGE (south-west) with rooftop
    {
        Vec3 wc(0.84f, 0.80f, 0.70f);
        const float H = 3.6f;
        k.plane(MAT_CONCRETE, {-17.5f, 0, 19.5f}, 10.6f, 8.6f, {0.5f, 0.5f, 0.48f}, 3.0f, 0.02f);
        k.wall(MAT_CONCRETE, false, -12.2f, 15.0f, 24.0f, 0.4f, 0, H, wc, {{16.0f, 18.4f, 0.9f, 2.6f}, {19.4f, 21.6f, 0, 2.5f}, {22.4f, 23.4f, 1.0f, 2.4f}}, 2.4f, true, {0.55f, 0.54f, 0.5f});
        k.wall(MAT_CONCRETE, false, -22.8f, 15.0f, 24.0f, 0.4f, 0, H, wc, {{17.0f, 19.0f, 0, 2.4f}, {21.0f, 22.5f, 1.2f, 2.4f}}, 2.4f, true, {0.55f, 0.54f, 0.5f});
        k.wall(MAT_CONCRETE, true, 15.2f, -23.0f, -12.0f, 0.4f, 0, H, wc, {{-20.0f, -18.0f, 1.2f, 2.4f}, {-16.0f, -14.0f, 1.2f, 2.4f}}, 2.4f, true, {0.55f, 0.54f, 0.5f});
        k.wall(MAT_CONCRETE, true, 23.8f, -23.0f, -12.0f, 0.4f, 0, H, wc, {{-21.0f, -17.0f, 0, 2.6f}, {-15.0f, -13.5f, 1.2f, 2.4f}}, 2.4f, true, {0.55f, 0.54f, 0.5f});
        k.box(MAT_CONCRETE, {-17.5f, H + 0.15f, 19.5f}, {10.8f, 0.3f, 9.0f}, {0.66f, 0.64f, 0.6f}, true);
        // roof parapets (gap on the north edge for the stairs)
        const float rt = H + 0.3f, ph = 0.45f;
        k.box(MAT_CONCRETE, {-17.5f, rt + ph * 0.5f, 24.0f}, {10.8f, ph, 0.25f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-12.1f, rt + ph * 0.5f, 19.5f}, {0.25f, ph, 9.0f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-22.9f, rt + ph * 0.5f, 19.5f}, {0.25f, ph, 9.0f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-21.4f, rt + ph * 0.5f, 15.0f}, {2.2f, ph, 0.25f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-14.4f, rt + ph * 0.5f, 15.0f}, {4.6f, ph, 0.25f}, trim, true, 1.5f);
        k.stairs(MAT_CONCRETE, {-24.6f, 0, 14.35f}, 0, 1.5f, rt, {0.66f, 0.64f, 0.6f}, true);
        // rooftop
        k.tankV({-19.0f, rt, 21.0f}, 0.95f, 2.2f, {0.5f, 0.52f, 0.5f}, true);
        k.box(MAT_METAL, {-14.0f, rt + 0.45f, 18.0f}, {1.6f, 0.9f, 1.2f}, {0.44f, 0.47f, 0.5f}, true);
        k.cyl(MAT_METAL, {-14.0f, rt + 0.9f, 18.0f}, 0.4f, 0.12f, {0.35f, 0.37f, 0.4f}, false);
        k.box(MAT_METAL, {-16.0f, rt + 0.4f, 17.5f}, {1.0f, 0.8f, 1.0f}, {0.4f, 0.44f, 0.46f}, true);
        k.pipeRun({-19.0f, rt + 0.5f, 18.5f}, {-14.0f, rt + 0.5f, 18.5f}, 0.08f, {0.35f, 0.3f, 0.25f}, 3);
        k.sandbagWall({-22.0f, rt, 16.5f}, {-22.0f, rt, 19.5f}, 3);
        // storefront awning + sign
        k.boxM(MAT_METAL, Mat4::translation({-11.6f, 2.9f, 19.5f}) * Mat4::rotationZ(0.12f), {1.6f, 0.08f, 9.0f}, {0.62f, 0.2f, 0.16f}, 1.0f);
        k.box(MAT_WHITE, {-12.45f, 3.3f, 19.5f}, {0.05f, 0.4f, 4.0f}, {0.12f, 0.2f, 0.5f}, false, 1.0f);
        k.box(MAT_WHITE, {-12.48f, 3.3f, 19.5f}, {0.04f, 0.14f, 3.2f}, {1.7f, 1.6f, 1.3f}, false, 1.0f);
        // interior: counter, shelves, car on blocks
        k.box(MAT_WOOD, {-15.0f, 0.55f, 20.0f}, {0.8f, 1.1f, 3.6f}, {0.5f, 0.38f, 0.28f}, true, 1.0f);
        k.shelf({-21.9f, 0, 21.0f}, PI * 0.5f, 3.2f, 2.2f, 0.6f);
        k.tireStack({-21.0f, 0, 16.2f}, 5);
        k.barrel({-14.0f, 0, 22.8f}, 4); k.barrel({-14.7f, 0, 23.2f}, 0);
        k.crate({-16.5f, 0.5f, 16.3f}, 1.0f, 0.3f);
        lamps.push_back({{-17.5f, 3.1f, 19.5f}, {0.9f, 0.75f, 0.5f}});
        k.dumpster({-25.8f, 0, 21.0f}, PI * 0.5f, {0.18f, 0.32f, 0.2f});
    }

    // ---------------------------------------------------------------- FUEL STOP (north-east) canopy
    {
        const float cx = 21.0f, cz = -29.0f;
        k.plane(MAT_CONCRETE, {cx, 0, cz}, 14.0f, 9.0f, {0.6f, 0.6f, 0.58f}, 3.0f, 0.022f);
        k.box(MAT_CONCRETE, {cx, 4.55f, cz}, {13.0f, 0.4f, 7.6f}, {0.78f, 0.76f, 0.72f}, true);
        k.box(MAT_WHITE, {cx, 4.3f, cz}, {12.4f, 0.06f, 7.0f}, {1.9f, 1.8f, 1.4f}, false, 1.0f);
        k.box(MAT_WHITE, {cx, 4.55f, cz + 3.83f}, {13.0f, 0.3f, 0.06f}, {1.4f, 0.28f, 0.2f}, false, 1.0f);
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
            k.cyl(MAT_CONCRETE, {cx + sx * 5.6f, 0, cz + sz * 2.8f}, 0.28f, 4.35f, {0.8f, 0.78f, 0.72f}, true, 14, 2.0f);
        }
        for (int s = -1; s <= 1; s += 2) {
            Vec3 ib(cx + s * 2.4f, 0.0f, cz);
            k.box(MAT_CONCRETE, {ib.x, 0.1f, ib.z}, {1.2f, 0.2f, 5.0f}, {0.7f, 0.68f, 0.64f}, false, 1.0f);
            for (int p = -1; p <= 1; p += 2) {
                Vec3 pp(ib.x, 0.2f, cz + p * 1.4f);
                k.rbox(MAT_METAL, Mat4::translation({pp.x, pp.y + 0.8f, pp.z}), {0.6f, 1.6f, 0.45f}, 0.08f, {0.74f, 0.15f, 0.1f}, 2, 1.2f);
                k.box(MAT_WHITE, {pp.x, pp.y + 1.2f, pp.z + 0.23f}, {0.4f, 0.3f, 0.02f}, {0.8f, 1.5f, 1.2f}, false, 1.0f);
                k.col.push_back({{pp.x - 0.35f, 0, pp.z - 0.3f}, {pp.x + 0.35f, 1.8f, pp.z + 0.3f}});
            }
        }
        lamps.push_back({{cx - 3.0f, 4.1f, cz}, {1.0f, 0.95f, 0.8f}});
        lamps.push_back({{cx + 3.0f, 4.1f, cz}, {1.0f, 0.95f, 0.8f}});
        // tank farm + kiosk
        k.tankH({31.0f, 0, -32.0f}, 1.1f, 5.0f, 0.0f, {0.62f, 0.6f, 0.56f});
        k.tankH({31.0f, 0, -26.0f}, 1.1f, 5.0f, 0.0f, {0.5f, 0.54f, 0.5f});
        k.pipeRun({29.2f, 0.4f, -30.0f}, {29.2f, 0.4f, -28.0f}, 0.1f, {0.6f, 0.3f, 0.16f}, 1);
        k.box(MAT_CONCRETE, {13.0f, 1.5f, -32.0f}, {3.0f, 3.0f, 3.0f}, {0.8f, 0.78f, 0.7f}, true);
        k.box(MAT_WHITE, {13.0f, 2.6f, -30.48f}, {2.4f, 0.4f, 0.04f}, {0.8f, 0.2f, 0.15f}, false, 1.0f);
        k.hydrant({17.0f, 0, -25.0f});
    }

    // ---------------------------------------------------------------- WATCHTOWER (north) with stair access
    {
        const float tx = -2.0f, tz = -30.0f;
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
            k.box(MAT_METAL, {tx + sx * 1.9f, 2.5f, tz + sz * 1.9f}, {0.3f, 5.0f, 0.3f}, {0.55f, 0.58f, 0.6f}, true, 1.0f);
        for (int lv = 0; lv < 2; lv++) {
            float y0 = 0.8f + lv * 2.0f;
            for (int s = -1; s <= 1; s += 2) {
                k.tube(MAT_METAL, {tx - 1.9f, y0, tz + s * 1.9f}, {tx + 1.9f, y0 + 1.8f, tz + s * 1.9f}, 0.045f, {0.5f, 0.52f, 0.54f}, false, 6);
                k.tube(MAT_METAL, {tx + 1.9f, y0, tz + s * 1.9f}, {tx - 1.9f, y0 + 1.8f, tz + s * 1.9f}, 0.045f, {0.5f, 0.52f, 0.54f}, false, 6);
            }
        }
        k.box(MAT_METAL, {tx, 5.1f, tz}, {4.4f, 0.3f, 4.4f}, {0.62f, 0.65f, 0.66f}, true);
        k.sandbagWall({tx - 2.0f, 5.25f, tz - 2.0f}, {tx + 2.0f, 5.25f, tz - 2.0f}, 3);
        k.sandbagWall({tx - 2.0f, 5.25f, tz - 2.0f}, {tx - 2.0f, 5.25f, tz + 1.6f}, 3);
        k.sandbagWall({tx + 2.0f, 5.25f, tz - 2.0f}, {tx + 2.0f, 5.25f, tz + 1.0f}, 3);
        k.box(MAT_METAL, {tx, 7.55f, tz}, {5.0f, 0.2f, 5.0f}, {0.48f, 0.5f, 0.52f}, true);
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) k.tube(MAT_METAL, {tx + sx * 2.1f, 5.3f, tz + sz * 2.1f}, {tx + sx * 2.1f, 7.55f, tz + sz * 2.1f}, 0.06f, {0.4f, 0.42f, 0.44f}, false, 6);
        // searchlight
        k.lathe(MAT_METAL, Mat4::translation({tx + 1.0f, 5.4f, tz}) * Mat4::rotationX(-0.4f), {LP(0, 0, true), LP(0.3f, 0, true), LP(0.34f, 0.5f), LP(0.34f, 0.7f, true), LP(0, 0.7f, true)}, 14, {0.3f, 0.32f, 0.34f}, 1.0f);
        lamps.push_back({{tx, 6.9f, tz + 1.5f}, {0.9f, 0.85f, 0.7f}});
        // stairs from the south side (foot at z=-20.8 -> lands on the platform edge z=-27.9)
        k.stairs(MAT_CONCRETE, {tx, 0, tz + 9.2f}, 3, 1.6f, 5.25f, {0.6f, 0.6f, 0.58f}, true, 0.40f, 0.31f);
    }

    // ---------------------------------------------------------------- CONTAINER YARDS with stairs (2-high)
    {
        Vec3 cA(0.62f, 0.30f, 0.22f), cB(0.26f, 0.39f, 0.36f), cC(0.55f, 0.36f, 0.24f), cD(0.30f, 0.35f, 0.44f), cE(0.34f, 0.42f, 0.30f), cF(0.72f, 0.62f, 0.22f);
        // west yard: C1 + C2 on the ground, C3 on top of C1; flight 1 to C2's roof, flight 2 along C2's roof to C3's roof
        k.container({-31.0f, 1.3f, 14.0f}, PI * 0.5f, cA);
        k.container({-31.0f, 1.3f, 7.9f}, PI * 0.5f, cB);
        k.container({-31.0f, 3.9f, 14.0f}, PI * 0.5f, cC);
        k.stairs(MAT_METAL, {-26.0f, 0, 5.8f}, 1, 1.5f, 2.6f, {0.5f, 0.52f, 0.54f}, true);
        k.stairs(MAT_METAL, {-31.0f, 2.6f, 7.1f}, 2, 1.5f, 2.6f, {0.5f, 0.52f, 0.54f}, true);
        k.container({-24.0f, 1.3f, 22.0f}, 0.0f, cD);                  // lone container, cover
        k.crateStack({-26.5f, 0, 11.0f}, 1.1f, 0.3f, 2);
        // east yard (mirrored)
        k.container({31.0f, 1.3f, -2.0f}, PI * 0.5f, cE);
        k.container({31.0f, 1.3f, 4.1f}, PI * 0.5f, cF);
        k.container({31.0f, 3.9f, -2.0f}, PI * 0.5f, cB);
        k.stairs(MAT_METAL, {26.0f, 0, 6.2f}, 0, 1.5f, 2.6f, {0.5f, 0.52f, 0.54f}, true);
        k.stairs(MAT_METAL, {31.0f, 2.6f, 4.85f}, 3, 1.5f, 2.6f, {0.5f, 0.52f, 0.54f}, true);
        k.container({14.0f, 1.3f, -23.0f}, 0.0f, cD);
        k.container({14.0f, 3.9f, -23.0f}, 0.0f, cC);
        k.container({9.0f, 1.3f, 29.5f}, 0.3f, cA);
        // ramp up onto the 1-high container at (14,-23): shallow wooden ramp
        k.ramp(MAT_WOOD, {19.05f, 0, -23.0f}, {4.0f, 0, 1.6f}, 1, 2.6f, {0.8f, 0.65f, 0.45f});
    }

    // ---------------------------------------------------------------- road cover: barriers, wrecks, sandbags
    k.jersey({-7.6f, 0, 8.0f}, 0.0f); k.jersey({-7.6f, 0, 1.0f}, 0.05f); k.jersey({-7.6f, 0, -6.0f}, 0.0f); k.jersey({-7.6f, 0, -13.0f}, -0.04f);
    k.jersey({7.6f, 0, 5.8f}, 0.0f); k.jersey({7.6f, 0, -1.2f}, 0.04f); k.jersey({7.6f, 0, -8.2f}, 0.0f); k.jersey({7.6f, 0, -15.2f}, 0.0f);
    k.jersey({-5.2f, 0, -3.5f}, 0.25f, 3.0f); k.jersey({5.4f, 0, 4.0f}, -0.22f, 3.0f); k.jersey({-6.2f, 0, 21.0f}, 0.1f); k.jersey({6.6f, 0, 25.0f}, -0.1f);
    k.car({-3.4f, 0, -1.0f}, 0.35f, {0.58f, 0.55f, 0.5f}, true, 0);
    k.car({4.6f, 0, -15.5f}, -0.5f, {0.42f, 0.2f, 0.16f}, true, 2);
    k.car({-9.5f, 0, 26.0f}, 1.4f, {0.3f, 0.36f, 0.42f}, true, 1);
    k.car({10.5f, 0, 14.0f}, 0.2f, {0.5f, 0.5f, 0.46f}, true, 3);
    // E2 sightline breakers (guess positions, checked by --maptest): chicane pieces across the lanes so no axis run exceeds 60 m
    k.jersey({1.2f, 0, 19.5f}, 0.0f, 3.2f);
    k.sightWall(true, -20.5f, -8.5f, -4.8f); k.sightWall(true, -20.5f, 0.8f, 4.5f); k.sightWall(true, -12.5f, -4.0f, 0.0f); k.sightWall(true, -23.0f, 3.5f, 10.0f);          // road, staggered (walkable zig-zag)
    k.sightWall(true, 9.0f, 23.5f, 34.5f); k.sightWall(true, -7.0f, -34.5f, -27.0f);          // east / west belts
    k.sightWall(false, -9.0f, -2.0f, 4.0f); k.sightWall(false, 9.0f, -4.0f, 2.0f);            // cross lanes at the road
    k.sightWall(false, -9.0f, 7.0f, 12.0f); k.sightWall(false, 9.0f, 8.0f, 12.0f);
    k.sightWall(false, -11.5f, -34.5f, -19.8f); k.sightWall(false, -10.5f, 25.5f, 34.5f);   // north / south strips
    k.sandbagWall({-7.0f, 0, 13.0f}, {-2.0f, 0, 13.0f}, 3);
    k.sandbagWall({2.5f, 0, 10.5f}, {7.5f, 0, 10.5f}, 3);
    k.sandbagWall({-10.5f, 0, -1.0f}, {-10.5f, 0, 3.5f}, 3);
    k.sandbagWall({10.5f, 0, 2.0f}, {10.5f, 0, -2.5f}, 3);
    k.sandbagWall({-4.0f, 0, -8.0f}, {1.0f, 0, -8.0f}, 3);
    k.sandbagWall({5.0f, 0, -12.0f}, {9.0f, 0, -12.0f}, 3);
    k.sandbagWall({-26.0f, 0, -4.0f}, {-26.0f, 0, 1.5f}, 3);
    k.sandbagWall({20.0f, 0, 14.0f}, {25.0f, 0, 14.0f}, 3);
    k.sandbagWall({-12.0f, 0, 29.0f}, {-17.0f, 0, 29.0f}, 3);

    // crates / pallets / drums / tires
    k.crateStack({-6.0f, 0, 18.0f}, 1.3f, 0.2f, 1); k.crate({-4.5f, 0.5f, 19.1f}, 1.0f, -0.3f);
    k.crateStack({8.0f, 0, 17.0f}, 1.4f, 0.1f, 2); k.crate({9.4f, 0.45f, 16.0f}, 0.9f, 0.5f);
    k.crateStack({-12.0f, 0, -3.0f}, 1.2f, 0.4f, 2); k.crate({-11.0f, 0.45f, -5.0f}, 0.9f, 0.1f);
    k.crateStack({12.0f, 0, -0.5f}, 1.5f, 0.0f, 1); k.crate({13.3f, 0.45f, -2.0f}, 0.9f, 0.3f);
    k.crateStack({-26.0f, 0, 17.5f}, 1.3f, 0.2f, 1);
    k.crateStack({24.0f, 0, -17.5f}, 1.4f, 0.0f, 1);
    k.crateStack({3.0f, 0, -19.0f}, 1.1f, 0.5f, 2); k.crate({-6.0f, 0.55f, -25.0f}, 1.1f, 0.2f);
    k.pallet({8.6f, 0, -9.0f}, 0.3f); k.pallet({-9.5f, 0, 2.0f}, 0.1f);
    k.barrelStack({11.5f, 0, 8.0f}, 3, 0.2f); k.barrelStack({-12.0f, 0, 8.0f}, 3, 0.7f); k.barrelStack({-8.0f, 0, -17.5f}, 2, 0.1f);
    k.barrelStack({5.5f, 0, -24.0f}, 2, 0.5f); k.barrelStack({26.0f, 0, 16.0f}, 3, 0.0f); k.barrelStack({-28.0f, 0, -10.0f}, 3, 0.4f);
    k.drumLying({18.5f, 0, -19.0f}, 0.6f, {0.55f, 0.24f, 0.16f}); k.drumLying({-18.0f, 0, 5.5f}, 1.2f, {0.3f, 0.35f, 0.24f});
    k.tireStack({9.0f, 0, 22.0f}, 4); k.tire({-9.5f, 0, 12.0f}, 0.4f, true, 0.3f); k.tire({3.0f, 0, 25.0f}, 0.4f, false, 0.0f);
    k.dumpster({-9.3f, 0, -26.5f}, 0.0f, {0.22f, 0.34f, 0.25f});
    k.trashBin({9.0f, 0, 12.5f}); k.trashBin({-9.0f, 0, 5.0f}); k.trashBin({9.4f, 0, -20.0f});

    // helipad
    {
        const Vec3 hp(18.0f, 0, 22.0f);
        k.cylM(MAT_CONCRETE, Mat4::translation({hp.x, 0.0f, hp.z}), 5.4f, 0.04f, {0.36f, 0.37f, 0.36f}, 28, 3.0f);
        k.torus(MAT_WHITE, Mat4::translation({hp.x, 0.05f, hp.z}), 4.6f, 0.05f, paintW, 28, 4, 1.0f);
        k.box(MAT_WHITE, {hp.x - 1.0f, 0.06f, hp.z}, {0.35f, 0.01f, 3.4f}, paintY, false, 1.0f);
        k.box(MAT_WHITE, {hp.x + 1.0f, 0.06f, hp.z}, {0.35f, 0.01f, 3.4f}, paintY, false, 1.0f);
        k.box(MAT_WHITE, {hp.x, 0.06f, hp.z}, {2.0f, 0.01f, 0.35f}, paintY, false, 1.0f);
        for (int i = 0; i < 8; i++) {
            float a = i * PI * 0.25f;
            k.box(MAT_WHITE, {hp.x + std::cos(a) * 5.0f, 0.07f, hp.z + std::sin(a) * 5.0f}, {0.22f, 0.12f, 0.22f}, {0.6f, 1.7f, 0.5f}, false, 1.0f);
        }
        k.lampPost({hp.x + 6.4f, 0, hp.z - 4.4f}, 5.0f, {0.9f, 0.9f, 0.85f}, true);
        // windsock
        k.tube(MAT_METAL, {hp.x - 6.2f, 0, hp.z + 4.4f}, {hp.x - 6.2f, 4.2f, hp.z + 4.4f}, 0.05f, {0.5f, 0.5f, 0.52f}, true, 6);
        k.lathe(MAT_WHITE, Mat4::translation({hp.x - 6.2f, 4.1f, hp.z + 4.4f}) * Mat4::rotationZ(-PI * 0.5f + 0.2f), {LP(0.28f, 0, true), LP(0.2f, 0.7f), LP(0.12f, 1.4f, true)}, 10, {1.2f, 0.4f, 0.2f}, 1.0f);
    }

    // ---------------------------------------------------------------- street lamps (arm over the road)
    k.streetLamp({-8.6f, 0, 28.0f}, PI * 0.5f, 5.0f, {1.0f, 0.70f, 0.36f});
    k.streetLamp({8.6f, 0, 18.0f}, -PI * 0.5f, 5.0f, {1.0f, 0.70f, 0.36f});
    k.streetLamp({-8.6f, 0, 4.0f}, PI * 0.5f, 5.0f, {1.0f, 0.70f, 0.36f});
    k.streetLamp({8.6f, 0, -6.0f}, -PI * 0.5f, 5.0f, {1.0f, 0.70f, 0.36f});
    k.streetLamp({-8.6f, 0, -16.0f}, PI * 0.5f, 5.0f, {1.0f, 0.70f, 0.36f});

    k.finish(levelMeshes);
    Vec3 es[12];
    for (int i = 0; i < enemySpawnCount; i++) es[i] = enemySpawns[i];
    k.validate("street", playerSpawn, es, enemySpawnCount);
}
