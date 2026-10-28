#include "level_kit.h"
#include <cmath>

// DOCKYARD - harbour: hollow warehouse with mezzanine + ramp to its roof, container yard with stacked 2-high boxes,
// quay with a gantry crane, and a moored cargo ship whose deck (reached by a gangway ramp) is a second combat level.

void Game::buildLevelDock() {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0xD0C4A7u;

    const Vec3 slab(0.50f, 0.53f, 0.55f), wallC(0.54f, 0.57f, 0.60f), trim(0.42f, 0.45f, 0.48f);
    const Vec3 paintY(1.25f, 1.05f, 0.5f), paintW(0.95f, 0.97f, 1.0f);
    const float quayX = 26.3f;     // water edge (x > quayX is water)

    // ---------------------------------------------------------------- ground, water, markings
    k.box(MAT_CONCRETE, {-24.0f, -0.5f, 0}, {100.0f, 1.0f, 150.0f}, slab, false, 6.0f);                 // x -74..26
    k.box(MAT_CONCRETE, {quayX + 0.0f, -0.25f, 0}, {0.01f, 0.5f, 150.0f}, slab, false, 6.0f);
    k.box(MAT_CONCRETE, {50.0f, -0.5f, -42.0f}, {50.0f, 1.0f, 66.0f}, slab, false, 6.0f);              // far NE ground (beyond arena)
    k.box(MAT_CONCRETE, {50.0f, -0.5f, 70.0f}, {50.0f, 1.0f, 20.0f}, slab, false, 6.0f);
    // water (visual only)
    k.plane(MAT_METAL, {quayX + 40.0f, 0, 0}, 80.0f, 150.0f, {0.07f, 0.20f, 0.26f}, 6.0f, -0.45f);
    for (int i = 0; i < 14; i++) {
        float z = -32.0f + i * 5.0f + k.rr(-1, 1);
        k.box(MAT_METAL, {quayX + k.rr(3, 9), -0.43f, z}, {k.rr(2.5f, 5.0f), 0.004f, 0.08f}, {0.2f, 0.4f, 0.46f}, false, 1.0f);
    }
    // quay lip with fenders and bollards
    k.box(MAT_CONCRETE, {quayX - 0.35f, 0.08f, 0}, {0.7f, 0.16f, 74.0f}, {0.62f, 0.64f, 0.66f}, false, 2.0f);
    for (float z = -34.0f; z < 35.0f; z += 4.4f) {
        k.tire({quayX + 0.12f, -0.35f, z}, 0.4f, true, PI * 0.5f);
        k.bollard({quayX - 0.6f, 0, z + 1.9f}, 0.55f, {0.1f, 0.1f, 0.12f});
    }
    // guard chain along the water edge, gap at the gangway
    const float ladZ[2] = {-24.0f, 24.0f};     // quay ladders out of the harbour (swim water below, 1.8 m gaps in the chain)
    {
        float zs[8] = {-35.0f, ladZ[0] - 0.9f, ladZ[0] + 0.9f, -1.2f, 1.2f, ladZ[1] - 0.9f, ladZ[1] + 0.9f, 35.0f};
        for (int seg = 0; seg < 4; seg++)
            k.railing({quayX - 0.1f, 0, zs[seg * 2]}, {quayX - 0.1f, 0, zs[seg * 2 + 1]}, 1.15f, {0.95f, 0.8f, 0.15f}, true);
    }
    // deep harbour: sea bed 3.5 m down (Traversal::waters sinks the ground plane there), quay wall, swim water, ladders back onto the quay
    k.col.push_back({{quayX - 0.3f, -3.6f, -100.0f}, {quayX, 0.0f, 100.0f}});
    trav.addWater(quayX, -100.0f, 120.0f, 100.0f, -0.45f, -3.5f, 0.5f, -1);
    for (float lz : ladZ) {
        k.ladderVisual({quayX + 0.04f, -3.5f, lz}, 4.3f, 0);
        trav.addLadder(Vec3(quayX, -3.5f, lz), 0.0f, 1, 0.9f, 0.3f);
    }
    // asphalt strips and rail tracks
    k.plane(MAT_ASPHALT, {0, 0, -2}, 26, 72, {0.78f, 0.8f, 0.84f}, 5.0f, 0.012f);
    for (int s = -1; s <= 1; s += 2) {
        k.box(MAT_METAL, {-12.5f + s * 0.72f, 0.06f, 0}, {0.09f, 0.08f, 72.0f}, {0.3f, 0.28f, 0.26f}, false, 1.0f);
        for (float z = -35.0f; z < 35.0f; z += 0.9f) k.box(MAT_WOOD, {-12.5f, 0.03f, z}, {2.1f, 0.06f, 0.2f}, {0.42f, 0.34f, 0.26f}, false, 1.0f);
    }
    for (int i = 0; i < 5; i++) k.box(MAT_WHITE, {-11.0f + i * 7.3f, 0.025f, 33.5f}, {0.3f, 0.01f, 1.6f}, paintY, false, 1.0f);
    k.box(MAT_WHITE, {13.0f, 0.025f, 0}, {0.18f, 0.01f, 70.0f}, paintY, false, 1.0f);
    for (int i = 0; i < 6; i++) k.box(MAT_WHITE, {23.0f, 0.025f, -30.0f + i * 12.0f}, {0.25f, 0.01f, 5.0f}, paintW * 0.9f, false, 1.0f);
    for (int i = 0; i < 12; i++) { // hazard stripes along the quay edge
        k.box(MAT_WHITE, {quayX - 0.45f, 0.17f, -33.0f + i * 5.9f}, {0.3f, 0.005f, 2.2f}, paintY, false, 1.0f);
    }
    // puddles, oil and manholes
    k.puddle({4.0f, 0, 22.0f}, 2.0f, 1.2f, 0.4f); k.puddle({-4.0f, 0, -8.0f}, 1.8f, 1.1f, 1.2f); k.puddle({18.0f, 0, 8.0f}, 2.2f, 1.4f, 0.1f);
    k.puddle({-8.0f, 0, 18.0f}, 1.4f, 0.9f, 2.0f); k.puddle({10.0f, 0, -22.0f}, 1.6f, 1.0f, 0.7f);
    k.manhole({0.0f, 0, 14.0f}, 0.45f); k.manhole({16.0f, 0, -16.0f}, 0.45f); k.manhole({-6.0f, 0, -28.0f}, 0.45f);

    // ---------------------------------------------------------------- perimeter (west/north/south walls; east is the water)
    {
        float h = 5.0f, th = 0.9f;
        k.box(MAT_CONCRETE, {-36.0f, h * 0.5f, 0}, {th, h, 73.0f}, wallC, true, 2.4f);
        k.box(MAT_CONCRETE, {0, h * 0.5f, -36.0f}, {73.0f, h, th}, wallC, true, 2.4f);
        k.box(MAT_CONCRETE, {0, h * 0.5f, 36.0f}, {73.0f, h, th}, wallC, true, 2.4f);
        k.box(MAT_CONCRETE, {36.0f, 0.7f, 0}, {th, 1.4f, 73.0f}, wallC, true, 2.4f);          // low sea wall
        for (float t = -33.0f; t < 34.0f; t += 6.0f) {
            k.boxM(MAT_CONCRETE, Mat4::translation({-35.4f, h * 0.5f, t}), {0.5f, h, 0.8f}, trim, 1.6f);
            k.boxM(MAT_CONCRETE, Mat4::translation({t, h * 0.5f, -35.4f}), {0.8f, h, 0.5f}, trim, 1.6f);
            k.boxM(MAT_CONCRETE, Mat4::translation({t, h * 0.5f, 35.4f}), {0.8f, h, 0.5f}, trim, 1.6f);
        }
        k.boxM(MAT_CONCRETE, Mat4::translation({-36.0f, h + 0.1f, 0}), {1.3f, 0.2f, 74.0f}, trim * 0.9f, 1.6f);
        k.boxM(MAT_CONCRETE, Mat4::translation({0, h + 0.1f, -36.0f}), {74.0f, 0.2f, 1.3f}, trim * 0.9f, 1.6f);
        k.boxM(MAT_CONCRETE, Mat4::translation({0, h + 0.1f, 36.0f}), {74.0f, 0.2f, 1.3f}, trim * 0.9f, 1.6f);
        // painted numbers / stripes on the walls
        for (int i = 0; i < 6; i++) k.box(MAT_WHITE, {-35.52f, 2.4f, -30.0f + i * 12.0f}, {0.04f, 0.9f, 1.4f}, {0.8f, 0.8f, 0.85f}, false, 1.0f);
        k.box(MAT_WHITE, {-35.52f, 0.9f, 0}, {0.04f, 0.25f, 70.0f}, paintY * 0.8f, false, 1.0f);
    }
    // distant harbour backdrop: stacked containers, tank farm silhouettes, cranes
    {
        Vec3 cc[6] = {{0.62f, 0.3f, 0.22f}, {0.26f, 0.39f, 0.36f}, {0.34f, 0.42f, 0.3f}, {0.3f, 0.35f, 0.44f}, {0.55f, 0.36f, 0.24f}, {0.4f, 0.44f, 0.3f}};
        for (int i = 0; i < 14; i++) {
            float x = -66.0f + i * 10.0f;
            int h = 2 + (i * 7) % 4;
            for (int l = 0; l < h; l++) k.box(MAT_METAL, {x, 1.3f + l * 2.6f, -50.0f - (i % 3) * 3.0f}, {2.4f, 2.6f, 12.0f}, cc[(i + l * 2) % 6], false, 2.0f);
        }
        for (int i = 0; i < 6; i++) k.box(MAT_CONCRETE, {-70.0f + i * 28.0f, 5.0f, -88.0f}, {28.0f, 10.0f + (i % 3) * 6.0f, 10.0f}, {0.33f, 0.36f, 0.4f}, false, 10.0f);
        k.crane({-52.0f, 0, -64.0f}, 0.0f, 12.0f, 22.0f, 14.0f, {0.8f, 0.3f, 0.15f});
        k.crane({10.0f, 0, -70.0f}, 0.0f, 12.0f, 24.0f, 12.0f, {0.2f, 0.4f, 0.6f});
        // distant ships on the far water
        k.prism(MAT_METAL, Mat4::translation({82.0f, 0, -10.0f}), {Vec2(-6, -1.0f), Vec2(6, -1.0f), Vec2(7, 4.0f), Vec2(-7, 4.0f)}, 70.0f, {0.28f, 0.1f, 0.08f}, 4.0f, 0.7f);
        k.box(MAT_METAL, {82.0f, 7.0f, 18.0f}, {9.0f, 6.0f, 8.0f}, {0.8f, 0.8f, 0.82f}, false, 4.0f);
        for (int i = 0; i < 5; i++) k.box(MAT_METAL, {82.0f + ((i & 1) ? 2.0f : -2.0f), 6.0f, -22.0f + i * 7.0f}, {2.4f, 2.6f, 6.1f}, cc[i % 6], false, 2.0f);
    }

    // ---------------------------------------------------------------- WAREHOUSE (west): hollow, mezzanine, ramp to roof
    {
        Vec3 wc(0.62f, 0.66f, 0.70f);
        const float x0 = -34.0f, x1 = -10.0f, z0 = -23.0f, z1 = -5.0f, H = 5.6f;
        k.plane(MAT_CONCRETE, {(x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f}, 23.0f, 17.0f, {0.42f, 0.44f, 0.46f}, 3.0f, 0.02f);
        // south wall: two sliding door bays
        k.wall(MAT_METAL, true, z1 - 0.3f, x0, x1, 0.6f, 0, H, wc,
               {{-31.0f, -26.0f, 0, 4.0f}, {-19.0f, -14.0f, 0, 4.0f}, {-23.5f, -21.5f, 4.3f, 5.2f}, {-33.0f, -32.0f, 3.6f, 4.8f}, {-12.0f, -11.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, true, z0 + 0.3f, x0, x1, 0.6f, 0, H, wc, {{-28.0f, -25.0f, 3.6f, 4.8f}, {-20.0f, -17.0f, 3.6f, 4.8f}, {-14.0f, -11.5f, 0, 3.4f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, false, x0 + 0.3f, z0, z1, 0.6f, 0, H, wc, {{-14.5f, -12.0f, 0, 3.0f}, {-20.0f, -17.5f, 3.6f, 4.8f}, {-9.0f, -7.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        k.wall(MAT_METAL, false, x1 - 0.3f, z0, z1, 0.6f, 0, H, wc, {{-15.0f, -12.5f, 0, 3.2f}, {-20.0f, -18.0f, 3.6f, 4.8f}, {-9.0f, -7.0f, 3.6f, 4.8f}}, 2.0f, true, trim);
        // roof (flat, with parapet; access by the ramp)
        const float rt = H + 0.3f, ph = 0.5f;
        k.box(MAT_METAL, {(x0 + x1) * 0.5f, H + 0.15f, (z0 + z1) * 0.5f}, {24.4f, 0.3f, 18.4f}, {0.5f, 0.54f, 0.58f}, true);
        k.box(MAT_CONCRETE, {(x0 + x1) * 0.5f, rt + ph * 0.5f, z0 - 0.1f}, {24.4f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {x0 - 0.1f, rt + ph * 0.5f, (z0 + z1) * 0.5f}, {0.3f, ph, 18.4f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {x1 + 0.1f, rt + ph * 0.5f, (z0 + z1) * 0.5f}, {0.3f, ph, 18.4f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-30.4f, rt + ph * 0.5f, z1 + 0.1f}, {8.0f, ph, 0.3f}, trim, true, 1.5f);
        k.box(MAT_CONCRETE, {-16.0f, rt + ph * 0.5f, z1 + 0.1f}, {12.0f, ph, 0.3f}, trim, true, 1.5f);
        // truck ramp up to the roof along the south wall (ascends west -> east), lands in the parapet gap
        k.ramp(MAT_CONCRETE, {-17.0f, 0, -3.9f}, {10.0f, 0, 2.2f}, 1, rt, {0.58f, 0.6f, 0.62f});
        k.box(MAT_CONCRETE, {-24.2f, rt * 0.5f, -3.9f}, {4.4f, rt, 2.2f}, {0.58f, 0.6f, 0.62f}, true, 1.5f);
        // roof furniture: skylights, vents, AC, tank
        for (int i = 0; i < 3; i++) k.rbox(MAT_METAL, Mat4::translation({-30.0f + i * 7.0f, rt + 0.3f, -14.0f}), {3.0f, 0.6f, 2.0f}, 0.12f, {0.4f, 0.55f, 0.6f}, 2, 1.0f);
        k.col.push_back({{-31.5f, rt, -15.0f}, {-14.5f, rt + 0.6f, -13.0f}});
        k.tankV({-14.0f, rt, -20.0f}, 0.9f, 1.8f, {0.5f, 0.52f, 0.5f}, false);
        k.box(MAT_METAL, {-26.0f, rt + 0.5f, -20.0f}, {1.6f, 1.0f, 1.4f}, {0.42f, 0.46f, 0.48f}, true);
        k.sandbagWall({-30.0f, rt, -8.0f}, {-26.0f, rt, -8.0f}, 3);
        // interior mezzanine: stairs inside near the east door, catwalk along the east and north walls
        k.stairs(MAT_METAL, {-11.5f, 0, -6.6f}, 3, 1.7f, 2.8f, {0.46f, 0.48f, 0.5f}, true);
        k.catwalk({-11.5f, 2.8f, -10.8f}, {-11.5f, 2.8f, -21.5f}, 1.8f, {0.4f, 0.42f, 0.46f}, true, true);
        k.catwalk({-11.2f, 2.8f, -21.5f}, {-31.5f, 2.8f, -21.5f}, 1.7f, {0.4f, 0.42f, 0.46f}, true, true);
        for (float x = -14.0f; x > -32.0f; x -= 4.5f) k.box(MAT_METAL, {x, 1.4f, -21.5f}, {0.2f, 2.8f, 0.2f}, {0.38f, 0.4f, 0.44f}, true, 1.0f);
        // interior racks & stock
        k.shelf({-27.5f, 0, -22.0f}, 0, 6.0f, 2.4f, 0.7f); k.shelf({-18.5f, 0, -22.0f}, 0, 4.0f, 2.4f, 0.7f);
        k.shelf({-32.8f, 0, -16.5f}, PI * 0.5f, 5.0f, 2.4f, 0.7f);
        k.shelf({-29.0f, 0, -13.5f}, 0, 6.5f, 2.2f, 0.8f);
        k.shelf({-29.0f, 0, -16.2f}, 0, 6.5f, 2.2f, 0.8f);
        k.crateStack({-17.0f, 0, -9.0f}, 1.3f, 0.3f, 2); k.crate({-15.6f, 0.5f, -9.4f}, 1.0f, 0.1f);
        k.pallet({-21.5f, 0, -12.0f}, 0.2f); k.crate({-21.5f, 0.7f, -12.0f}, 1.1f, 0.2f);
        k.forklift({-22.0f, 0, -9.5f}, 2.6f, {0.85f, 0.62f, 0.12f});
        k.barrelStack({-33.0f, 0, -8.0f}, 3, 0.4f);
        k.cableSpool({-24.5f, 0, -17.5f});
        for (int i = 0; i < 2; i++) k.tube(MAT_METAL, {x0 + 0.8f, 5.0f, -9.0f - i * 8.0f}, {x1 - 0.8f, 5.0f, -9.0f - i * 8.0f}, 0.12f, {0.3f, 0.3f, 0.34f}, false, 8);
        lamps.push_back({{-27.0f, 4.7f, -13.0f}, {0.85f, 0.9f, 1.0f}});
        lamps.push_back({{-17.0f, 4.7f, -15.0f}, {0.85f, 0.9f, 1.0f}});
        k.box(MAT_WHITE, {-27.0f, 4.85f, -13.0f}, {4.0f, 0.06f, 0.2f}, {2.0f, 2.1f, 2.3f}, false, 1.0f);
        k.box(MAT_WHITE, {-17.0f, 4.85f, -15.0f}, {4.0f, 0.06f, 0.2f}, {2.0f, 2.1f, 2.3f}, false, 1.0f);
        // loading dock ledge (vaultable) along the south face
        k.box(MAT_CONCRETE, {-29.5f, 0.55f, z1 + 1.6f}, {2.0f, 1.1f, 2.0f}, {0.6f, 0.62f, 0.64f}, true, 1.5f);
        k.box(MAT_WHITE, {-33.2f, 3.2f, -5.31f}, {1.6f, 0.4f, 0.04f}, {0.9f, 0.2f, 0.12f}, false, 1.0f);
        // signage
        k.box(MAT_WHITE, {-22.0f, 4.7f, z1 + 0.04f}, {7.0f, 0.55f, 0.05f}, {0.1f, 0.2f, 0.45f}, false, 1.0f);
        k.box(MAT_WHITE, {-22.0f, 4.7f, z1 + 0.07f}, {6.2f, 0.12f, 0.04f}, {1.7f, 1.7f, 1.6f}, false, 1.0f);
        // exterior pipes and drums
        for (int i = 0; i < 3; i++) k.pipeRun({x1 + 0.2f, 0.5f + i * 0.4f, -22.0f}, {x1 + 0.2f, 0.5f + i * 0.4f, -6.0f}, 0.1f, {0.34f, 0.32f, 0.3f}, 3);
    }

    // ---------------------------------------------------------------- CONTAINER YARD (centre)
    {
        Vec3 cc[8] = {{0.62f, 0.3f, 0.22f}, {0.26f, 0.39f, 0.36f}, {0.34f, 0.42f, 0.3f}, {0.3f, 0.35f, 0.44f}, {0.55f, 0.36f, 0.24f}, {0.72f, 0.62f, 0.22f}, {0.2f, 0.28f, 0.5f}, {0.5f, 0.15f, 0.12f}};
        // stack A: Ca + Cb on the ground, Cc on Ca; ramp to Cb's roof, second ramp on Cb to Cc's roof
        k.container({8.0f, 1.3f, 5.0f}, PI * 0.5f, cc[0]);
        k.container({8.0f, 1.3f, 11.1f}, PI * 0.5f, cc[1]);
        k.container({8.0f, 3.9f, 5.0f}, PI * 0.5f, cc[2]);
        k.ramp(MAT_METAL, {11.5f, 0, 11.1f}, {4.4f, 0, 1.8f}, 1, 2.6f, {0.5f, 0.52f, 0.55f});
        k.ramp(MAT_METAL, {8.0f, 2.6f, 11.9f}, {1.7f, 0, 3.3f}, 3, 2.6f, {0.5f, 0.52f, 0.55f});
        // stack B (mirror, west of the rail track), reached by stairs
        k.container({-6.0f, 1.3f, 14.0f}, PI * 0.5f, cc[3]);
        k.container({-6.0f, 1.3f, 20.1f}, PI * 0.5f, cc[4]);
        k.container({-6.0f, 3.9f, 14.0f}, PI * 0.5f, cc[5]);
        k.stairs(MAT_METAL, {-1.0f, 0, 21.8f}, 1, 1.5f, 2.6f, {0.5f, 0.52f, 0.55f}, true);
        k.stairs(MAT_METAL, {-6.0f, 2.6f, 20.85f}, 3, 1.5f, 2.6f, {0.5f, 0.52f, 0.55f}, true);
        // maze lanes
        k.container({17.0f, 1.3f, -2.0f}, 0.0f, cc[6]);
        k.container({17.0f, 3.9f, -2.0f}, 0.0f, cc[7]);
        k.container({4.0f, 1.3f, -4.0f}, PI * 0.5f, cc[5]);
        k.container({-3.0f, 1.3f, -12.0f}, 0.0f, cc[2]);
        k.container({18.0f, 1.3f, 18.0f}, PI * 0.5f, cc[3]);
        k.container({18.0f, 1.3f, 24.2f}, PI * 0.5f, cc[0]);
        k.container({20.0f, 1.3f, -14.0f}, PI * 0.5f, cc[1]);
        k.container({10.0f, 1.3f, 30.0f}, 0.2f, cc[4]);
        // ramp from the ground onto the 1-high container at (4,-4)
        k.ramp(MAT_METAL, {4.0f, 0, -8.0f}, {1.6f, 0, 3.4f}, 2, 2.6f, {0.5f, 0.52f, 0.55f});
    }

    // ---------------------------------------------------------------- TANK FARM + PIPE RACK (north)
    {
        k.tankV({8.0f, 0, -30.0f}, 2.3f, 6.5f, {0.62f, 0.64f, 0.62f}, true);
        k.tankV({14.0f, 0, -30.0f}, 2.3f, 6.5f, {0.8f, 0.78f, 0.72f}, true);
        k.tankV({20.0f, 0, -30.0f}, 2.0f, 5.5f, {0.55f, 0.6f, 0.66f}, true);
        k.pipeRun({8.0f, 4.5f, -27.6f}, {20.0f, 4.5f, -27.6f}, 0.18f, {0.7f, 0.35f, 0.15f}, 4);
        k.pipeRun({8.0f, 4.0f, -27.4f}, {20.0f, 4.0f, -27.4f}, 0.14f, {0.3f, 0.34f, 0.4f}, 4);
        for (float x = 8.0f; x <= 20.1f; x += 4.0f) k.box(MAT_METAL, {x, 2.0f, -27.2f}, {0.2f, 4.0f, 0.2f}, {0.4f, 0.42f, 0.45f}, true, 1.0f);
        k.tankH({-4.0f, 0, -31.0f}, 1.3f, 6.0f, 0.0f, {0.5f, 0.52f, 0.5f});
        k.tankH({-4.0f, 0, -26.0f}, 1.3f, 6.0f, 0.0f, {0.6f, 0.58f, 0.5f});
        // low containment wall (vaultable)
        k.box(MAT_CONCRETE, {14.0f, 0.4f, -25.0f}, {16.0f, 0.8f, 0.4f}, {0.6f, 0.62f, 0.64f}, true, 1.5f);
    }

    // ---------------------------------------------------------------- GANTRY CRANE over the quay
    k.crane({22.0f, 0, -12.0f}, 0.0f, 6.0f, 13.0f, 14.0f, {0.86f, 0.42f, 0.12f});
    lamps.push_back({{22.0f, 13.0f, -12.0f}, {1.0f, 0.95f, 0.85f}});

    // ---------------------------------------------------------------- SHIP (east) with gangway
    {
        const float sx = 31.75f, zA = -17.0f, zB = 9.0f, deck = 2.4f, zg = -1.0f;
        Vec3 hull(0.34f, 0.12f, 0.1f), hullTop(0.14f, 0.16f, 0.2f);
        std::vector<Vec2> prof = {Vec2(-3.3f, -0.9f), Vec2(3.3f, -0.9f), Vec2(3.75f, -0.3f), Vec2(3.85f, 1.2f), Vec2(3.9f, deck), Vec2(-3.9f, deck), Vec2(-3.85f, 1.2f), Vec2(-3.75f, -0.3f)};
        k.prism(MAT_METAL, Mat4::translation({sx, 0, (zA + zB) * 0.5f}), prof, zB - zA, hull, 2.0f, 0.7f);
        // black upper band
        k.prism(MAT_METAL, Mat4::translation({sx, 0.0f, (zA + zB) * 0.5f}), {Vec2(-3.86f, 0.8f), Vec2(3.86f, 0.8f), Vec2(3.91f, deck - 0.02f), Vec2(-3.91f, deck - 0.02f)}, zB - zA + 0.02f, hullTop, 2.0f, 0.7f);
        // bow
        k.ellipsoid(MAT_METAL, Mat4::translation({sx, 0.75f, zA}), {3.9f, 1.65f, 5.4f}, hull, 18, 12, 0.0f, 1, 3.0f);
        // deck plating
        k.box(MAT_METAL, {sx, deck - 0.05f, (zA + zB) * 0.5f}, {7.5f, 0.1f, zB - zA}, {0.36f, 0.4f, 0.38f}, false, 2.0f);
        k.col.push_back({{sx - 3.9f, -0.6f, zA}, {sx + 3.9f, deck, zB}});
        k.col.push_back({{sx - 3.4f, -0.6f, zA - 4.5f}, {sx + 3.4f, 1.2f, zA}});
        // gunwale rails
        for (int s = -1; s <= 1; s += 2) {
            if (s < 0) { k.railing({sx - 3.7f, deck, zA}, {sx - 3.7f, deck, zg - 1.2f}, 1.1f, {0.9f, 0.9f, 0.9f}, true); k.railing({sx - 3.7f, deck, zg + 1.2f}, {sx - 3.7f, deck, zB}, 1.1f, {0.9f, 0.9f, 0.9f}, true); }
            else k.railing({sx + 3.7f, deck, zA}, {sx + 3.7f, deck, zB}, 1.1f, {0.9f, 0.9f, 0.9f}, true);
        }
        k.railing({sx - 3.7f, deck, zA}, {sx + 3.7f, deck, zA}, 1.1f, {0.9f, 0.9f, 0.9f}, true);
        // deck cargo: staggered stacks (aisles >= 1.2 m)
        Vec3 cc[6] = {{0.62f, 0.3f, 0.22f}, {0.26f, 0.39f, 0.36f}, {0.2f, 0.28f, 0.5f}, {0.72f, 0.62f, 0.22f}, {0.5f, 0.15f, 0.12f}, {0.34f, 0.42f, 0.3f}};
        k.container({sx - 1.85f, deck + 1.3f, -12.0f}, PI * 0.5f, cc[0]);
        k.container({sx - 1.85f, deck + 3.9f, -12.0f}, PI * 0.5f, cc[2]);
        k.container({sx + 1.85f, deck + 1.3f, -5.0f}, PI * 0.5f, cc[1]);
        k.container({sx + 1.85f, deck + 3.9f, -5.0f}, PI * 0.5f, cc[3]);
        k.container({sx + 1.85f, deck + 1.3f, -11.0f}, PI * 0.5f, cc[4]);
        // hatch covers, bollards, winch
        k.rbox(MAT_METAL, Mat4::translation({sx, deck + 0.18f, -2.5f}), {3.0f, 0.36f, 2.4f}, 0.06f, {0.3f, 0.4f, 0.32f}, 2, 1.5f);
        k.col.push_back({{sx - 1.5f, deck, -3.7f}, {sx + 1.5f, deck + 0.36f, -1.3f}});
        for (int i = 0; i < 3; i++) k.cyl(MAT_METAL, {sx - 3.2f, deck, zA + 1.5f + i * 1.2f}, 0.14f, 0.5f, {0.1f, 0.1f, 0.12f}, false, 10, 1.0f);
        k.lathe(MAT_METAL, Mat4::translation({sx, deck, zA + 2.0f}), {LP(0, 0, true), LP(0.55f, 0, true), LP(0.55f, 0.5f), LP(0.3f, 0.65f), LP(0, 0.7f, true)}, 14, {0.2f, 0.22f, 0.25f}, 1.0f);
        // accommodation block: 2 tiers with an outside stair up the front to the tier-1 roof
        k.box(MAT_METAL, {sx + 0.2f, deck + 1.5f, 6.25f}, {6.6f, 3.0f, 5.5f}, {0.88f, 0.88f, 0.86f}, true, 2.0f);
        k.box(MAT_METAL, {sx + 0.2f, deck + 4.2f, 6.9f}, {5.0f, 2.4f, 4.2f}, {0.9f, 0.9f, 0.88f}, true, 2.0f);
        for (int i = 0; i < 6; i++) {
            k.box(MAT_WHITE, {sx - 2.6f + i * 1.0f + 0.4f, deck + 1.7f, 3.47f}, {0.7f, 0.5f, 0.04f}, {0.06f, 0.1f, 0.14f}, false, 1.0f);
            k.box(MAT_WHITE, {sx - 1.6f + i * 0.8f + 0.2f, deck + 4.5f, 4.77f}, {0.6f, 0.6f, 0.04f}, {0.06f, 0.1f, 0.14f}, false, 1.0f);
        }
        k.box(MAT_WHITE, {sx + 0.2f, deck + 3.02f, 3.48f}, {6.6f, 0.12f, 0.04f}, {1.2f, 0.25f, 0.2f}, false, 1.0f);
        k.stairs(MAT_METAL, {sx - 2.0f, deck, -0.7f}, 2, 1.6f, 3.0f, {0.5f, 0.52f, 0.54f}, true);
        // funnel + mast
        k.lathe(MAT_METAL, Mat4::translation({sx + 0.2f, deck + 5.4f, 7.6f}), {LP(0, 0, true), LP(1.0f, 0, true), LP(0.9f, 1.6f), LP(0.95f, 2.0f, true, 0.4f), LP(0.0f, 2.0f, true, 0.4f)}, 16, {0.7f, 0.2f, 0.12f}, 2.0f);
        k.tube(MAT_METAL, {sx + 0.2f, deck + 5.4f, 5.6f}, {sx + 0.2f, deck + 9.5f, 5.6f}, 0.07f, {0.8f, 0.8f, 0.82f}, false, 6);
        lamps.push_back({{sx + 0.2f, deck + 3.4f, 3.0f}, {0.7f, 0.95f, 0.7f}});
        // name on the hull
        k.box(MAT_WHITE, {sx - 3.93f, 1.4f, -6.0f}, {0.04f, 0.5f, 5.0f}, {1.3f, 1.3f, 1.25f}, false, 1.0f);
        // gangway: ramp on the quay, bridge over the gap
        k.ramp(MAT_METAL, {22.7f, 0, zg}, {7.0f, 0, 2.0f}, 0, deck, {0.46f, 0.48f, 0.5f});
        k.box(MAT_METAL, {quayX + 0.3f + 0.7f, deck - 0.1f, zg}, {4.3f, 0.2f, 2.0f}, {0.46f, 0.48f, 0.5f}, true, 1.0f);
        k.railing({25.8f, deck, zg - 0.95f}, {28.0f, deck, zg - 0.95f}, 1.0f, {0.95f, 0.8f, 0.15f}, true);
        k.railing({25.8f, deck, zg + 0.95f}, {28.0f, deck, zg + 0.95f}, 1.0f, {0.95f, 0.8f, 0.15f}, true);
        // mooring lines
        for (float z : {-14.0f, 5.0f}) {
            k.tube(MAT_WOOD, {quayX - 0.6f, 0.5f, z + 1.9f}, {sx - 3.8f, deck - 0.4f, z - 2.5f}, 0.04f, {0.55f, 0.45f, 0.3f}, false, 6);
        }
    }

    // ---------------------------------------------------------------- light poles, cover, props
    k.streetLamp({-20.0f, 0, 2.0f}, 0.0f, 6.0f, {0.95f, 0.78f, 0.5f});
    k.streetLamp({24.0f, 0, 14.0f}, -PI * 0.5f, 6.0f, {0.95f, 0.78f, 0.5f});
    k.streetLamp({-4.0f, 0, -20.0f}, PI * 0.5f, 6.0f, {0.95f, 0.78f, 0.5f});
    k.streetLamp({22.0f, 0, -24.0f}, -PI * 0.5f, 6.0f, {0.95f, 0.78f, 0.5f});
    // cover: jersey barriers, low walls, crates, barrels, tires
    k.sightWall(true, -9.5f, -1.0f, 12.5f); k.sightWall(true, -8.0f, 21.5f, 29.5f);   // E2 sightline breakers (guess)
    k.jersey({-6.0f, 0, 4.0f}, 0.0f, 4.0f); k.jersey({12.0f, 0, -8.0f}, PI * 0.5f, 4.0f); k.jersey({-16.0f, 0, 22.0f}, 0.0f, 4.0f);
    k.jersey({20.0f, 0, 30.0f}, 0.0f, 3.2f); k.jersey({-2.0f, 0, -26.0f}, 0.1f, 3.2f);
    k.jersey({-12.0f, 0, 5.0f}, 0.0f, 3.2f);
    k.box(MAT_CONCRETE, {-6.0f, 0.6f, 24.0f}, {8.0f, 1.2f, 0.7f}, {0.82f, 0.82f, 0.8f}, true, 1.6f);
    k.crateStack({-22.0f, 0, 5.0f}, 1.3f, 0.2f, 2); k.crateStack({-24.5f, 0, 6.5f}, 1.1f, 0.5f, 1);
    k.crateStack({12.0f, 0, 18.0f}, 1.4f, 0.1f, 2); k.crateStack({-1.0f, 0, 8.0f}, 1.2f, 0.3f, 1);
    k.crateStack({10.0f, 0, -14.0f}, 1.3f, 0.4f, 2);
    k.barrelStack({12.0f, 0, 6.0f}, 3, 0.2f); k.barrelStack({-14.0f, 0, -3.0f}, 3, 0.7f); k.barrelStack({-4.0f, 0, 30.0f}, 3, 0.1f);
    k.barrelStack({24.0f, 0, 6.0f}, 3, 0.5f);
    k.drumLying({-10.0f, 0, 24.0f}, 0.6f, {0.3f, 0.35f, 0.24f});
    k.tireStack({-18.0f, 0, 14.0f}, 5); k.tireStack({16.0f, 0, 12.0f}, 4); k.tireStack({-26.0f, 0, 26.0f}, 3);
    k.pallet({6.0f, 0, 22.0f}, 0.3f); k.pallet({-12.0f, 0, 12.0f}, 1.2f);
    k.dumpster({-30.0f, 0, 14.0f}, PI * 0.5f, {0.2f, 0.3f, 0.45f});
    k.car({-8.0f, 0, 10.0f}, 0.4f, {0.3f, 0.4f, 0.55f}, true, 1);
    k.car({0.0f, 0, 33.0f}, 1.4f, {0.55f, 0.5f, 0.4f}, true, 4);
    k.forklift({-3.0f, 0, 0.0f}, 0.9f, {0.85f, 0.62f, 0.12f});
    k.trashBin({-24.0f, 0, 22.0f}); k.hydrant({-8.0f, 0, -4.0f});
    k.sign({0.0f, 0, 31.0f}, 0.0f, 2.4f, {0.1f, 0.3f, 0.6f}, {1.5f, 1.5f, 1.5f});
    // coiled rope / buoys near the quay
    for (int i = 0; i < 4; i++) k.torus(MAT_WOOD, Mat4::translation({22.0f, 0.1f, 20.0f + i * 0.0f}), 0.4f, 0.1f, {0.6f, 0.5f, 0.35f}, 14, 6, 1.0f);
    k.lathe(MAT_METAL, Mat4::translation({24.0f, 0, 26.0f}), {LP(0, 0, true), LP(0.5f, 0, true), LP(0.6f, 0.5f), LP(0.5f, 1.0f), LP(0.2f, 1.2f), LP(0, 1.25f, true)}, 12, {0.8f, 0.2f, 0.12f}, 1.0f);
    k.col.push_back({{23.4f, 0, 25.4f}, {24.6f, 1.2f, 26.6f}});

    k.finish(levelMeshes);
    Vec3 es[12];
    for (int i = 0; i < enemySpawnCount; i++) es[i] = enemySpawns[i];
    k.validate("dock", playerSpawn, es, enemySpawnCount);
}
