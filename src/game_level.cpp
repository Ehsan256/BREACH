#include "game.h"
#include "models.h"

#include <cmath>
#include <algorithm>

void Game::buildPropMeshes() {
    {
        MeshBuilder b;
        b.addBox({0, 0, 0}, {1, 1, 1}, {1, 1, 1}, 1.0f);
        cubeMesh = b.build();
    }
    {
        MeshBuilder b;
        b.addCylinderSmooth({0, 0, 0}, 0.5f, 1.0f, 20, {1, 1, 1}, 2.0f);
        cylMesh = b.build();
    }
    {
        MeshBuilder b;
        b.addSphere({0, 0, 0}, {0.5f, 0.5f, 0.5f}, {1, 1, 1}, 20, 14);   // smooth normals
        sphereMesh = b.build();
    }
}

void Game::buildLevel() {
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i].destroy();
    colliders.clear();
    ramps.clear();
    lamps.clear();
    applyMapSettings();
    if (!matMaps[MAT_WHITE].albedo.id) matMaps[MAT_WHITE].albedo = texWhite;   // flat-colour/emissive material needs a white albedo
    glowMesh.destroy();      // additive fake-light geometry is built only by the night / indoor maps
    if (mapIndex == MAP_DOCK) buildLevelDock();
    else if (mapIndex == MAP_DESERT) buildLevelDesert();
    else if (mapIndex == MAP_NIGHT) buildLevelNight();
    else if (mapIndex == MAP_TOWER) buildLevelTower();
    else buildLevelStreet();
    buildCollisionGrid();
    buildNavGrid();
}

void Game::applyMapSettings() {
    // lighting model defaults (the three day maps); the night / indoor maps override them below
    skyNight = 0.0f; noSun = false; pointLimit = 0; vmLightScale = 1.0f; lampRadius = 9.0f; lampGain = 1.0f;
    mapPickups.clear();
    {   // co-op / team spawns of the LAN modes (spawnPoints[0] = team ALPHA, [1] = team BRAVO, [idx] = co-op player idx)
        static const Vec3 def[9] = { {-26, 0, -25}, {26, 0, -25}, {-30, 0, 5}, {30, 0, 3}, {0, 0, -31}, {-24, 0, 21}, {24, 0, 23}, {-15, 0, -31}, {15, 0, -31} };
        for (int i = 0; i < 9; i++) spawnPoints[i] = def[i];
    }
    if (mapIndex == MAP_NIGHT) {
        // NIGHT DEPOT: moonlight is the only directional light (dim, blue); lamp posts are real point lights (nearest 6) + additive pools
        fogColor = Vec3(0.045f, 0.058f, 0.080f);
        fogDensity = 0.0130f;
        sunDir = normalize(Vec3(-0.38f, 0.52f, 0.46f));
        sunColor = Vec3(0.18f, 0.22f, 0.30f);
        ambient = Vec3(0.105f, 0.115f, 0.140f);
        skyNight = 1.0f; pointLimit = 3; vmLightScale = 0.48f; lampRadius = 11.0f; lampGain = 0.75f;
        playerSpawn = Vec3(0, 0, 28);
        Vec3 pts[] = {
            {-30, 0, -33}, {-6, 0, -33}, {33, 0, -33}, {33, 0, 6},
            {32, 0, 18}, {-24, 0, 6.5f}, {-33, 0, 30}, {32, 0, 26},
            {-14, 0, 14}, {17, 0, 31}, {-4, 0, -14}, {-20, 0, -18}
        };
        enemySpawnCount = 12;
        for (int i = 0; i < 12; i++) enemySpawns[i] = pts[i];
        Vec3 sp[9] = { {-22, 0, 28}, {22, 0, 28}, {-6, 0, 30}, {6, 0, 30}, {0, 0, 24}, {-14, 0, 24}, {14, 0, 24}, {-30, 0, 24}, {30, 0, 24} };
        for (int i = 0; i < 9; i++) spawnPoints[i] = sp[i];
    } else if (mapIndex == MAP_TOWER) {
        // BREACH TOWER: indoors. No sun (no shadow pass), flat dark ambient, fluorescent strips as emissive geometry + additive floor pools,
        // the nearest lights as real point lights
        fogColor = Vec3(0.020f, 0.024f, 0.032f);
        fogDensity = 0.0100f;
        sunDir = normalize(Vec3(0.0f, 1.0f, 0.0f));
        sunColor = Vec3(0.0f, 0.0f, 0.0f);
        ambient = Vec3(0.155f, 0.153f, 0.145f);
        noSun = true; pointLimit = 6; vmLightScale = 0.55f; lampRadius = 8.0f;
        playerSpawn = Vec3(0, 0, 3.2f);
        Vec3 pts[] = {
            {0, 0, -30}, {0, 0, 30}, {-30, 0, 0}, {30, 0, 0},
            {-22.7f, 0, -24.2f}, {21.4f, 0, 18}, {25.5f, 0, -21}, {-20, 0, 20},
            {-16, 4, -22}, {16, 4, 22}, {22, 4, -16}, {-22, 4, 16}
        };
        enemySpawnCount = 12;
        for (int i = 0; i < 12; i++) enemySpawns[i] = pts[i];
        Vec3 sp[9] = { {0, 0, -18}, {0, 0, 18}, {-1.8f, 0, 3.5f}, {1.8f, 0, 3.5f}, {-2, 0, -3}, {2, 0, -3}, {-1.5f, 0, 0}, {1.5f, 0, 0}, {0, 0, -5.5f} };
        for (int i = 0; i < 9; i++) spawnPoints[i] = sp[i];
    } else if (mapIndex == MAP_DOCK) {
        fogColor = Vec3(0.57f, 0.63f, 0.67f);
        fogDensity = 0.0105f;
        sunDir = normalize(Vec3(-0.45f, 0.66f, 0.35f));
        sunColor = Vec3(1.12f, 1.10f, 1.02f);
        ambient = Vec3(0.22f, 0.24f, 0.27f);
        playerSpawn = Vec3(0, 0, 27);
        Vec3 pts[] = {
            {-29, 0, -27}, {22, 0, -23}, {-31, 0, 8}, {22, 0, 4},
            {0, 0, -33}, {-21, 0, 19}, {22, 0, 22}, {-14, 0, -30},
            {3, 0, -30}, {-32, 0, -1}, {15, 0, 27}, {-8, 0, 29}
        };
        enemySpawnCount = 12;
        for (int i = 0; i < 12; i++) enemySpawns[i] = pts[i];
    } else if (mapIndex == MAP_DESERT) {
        fogColor = Vec3(0.72f, 0.67f, 0.57f);
        fogDensity = 0.0075f;
        sunDir = normalize(Vec3(-0.52f, 0.62f, 0.58f));
        sunColor = Vec3(1.38f, 1.26f, 1.04f);
        ambient = Vec3(0.25f, 0.26f, 0.28f);
        playerSpawn = Vec3(0, 0, 28);
        Vec3 pts[] = {
            {-28, 0, -25}, {27, 0, -24}, {-30, 0, 10}, {31, 0, 9},
            {0, 0, -32}, {-20, 0, 28}, {24, 0, 23}, {-12, 0, -31},
            {16, 0, -30}, {-33, 0, -3}, {31, 0, -5}, {0, 0, 30}
        };
        enemySpawnCount = 12;
        for (int i = 0; i < 12; i++) enemySpawns[i] = pts[i];
    } else {
        fogColor = Vec3(0.59f, 0.63f, 0.67f);
        fogDensity = 0.0085f;
        sunDir = normalize(Vec3(-0.55f, 0.42f, 0.62f));
        sunColor = Vec3(1.22f, 1.14f, 1.02f);
        ambient = Vec3(0.23f, 0.25f, 0.28f);
        playerSpawn = Vec3(0, 0, 25);
        Vec3 pts[] = {
            {-26, 0, -25}, {26, 0, -25}, {-30, 0, 0}, {29, 0, -8},
            {0, 0, -31}, {-30, 0, 24}, {24, 0, 23}, {-15, 0, -31},
            {15, 0, -31}, {-32, 0, -10}, {32, 0, -12}, {0, 0, 30}
        };
        enemySpawnCount = 12;
        for (int i = 0; i < 12; i++) enemySpawns[i] = pts[i];
    }
    if (const char* pl = getenv("MW4_PLIM")) pointLimit = std::max(0, std::min(12, atoi(pl)));      // tuning aid: how many point lights the dark maps upload
    Mat4 lightView = Mat4::lookAt(Vec3(0, 0, -4) + sunDir * 90.0f, Vec3(0, 0, -4), Vec3(0, 1, 0));
    Mat4 lightProj = Mat4::ortho(-58, 58, -58, 58, 1.0f, 220.0f);
    shadowVP = lightProj * lightView;
}

#if 0   // legacy box-only levels, replaced by level_street.cpp / level_dock.cpp / level_desert.cpp
void Game::buildLevelStreet() {
    MeshBuilder mb[MAT_COUNT];

    auto addBox = [&](int mat, Vec3 c, Vec3 s, Vec3 col, bool collide, float uv = 2.4f) {
        mb[mat].addBox(c, s, col, uv);
        if (collide) colliders.push_back({c - s * 0.5f, c + s * 0.5f});
    };
    auto addCyl = [&](int mat, Vec3 base, float rad, float h, Vec3 col, bool collide = true) {
        mb[mat].addCylinder(base, rad, h, 18, col, 2.0f);
        if (collide) colliders.push_back({base - Vec3(rad, 0, rad), base + Vec3(rad, h, rad)});
    };
    auto addPlane = [&](int mat, Vec3 c, float sx, float sz, Vec3 col, float uv, float y) {
        mb[mat].addPlaneXZ(c, sx, sz, col, uv, y);
    };

    addPlane(MAT_GROUND, {0, 0, 0}, 150, 150, {1.0f, 0.98f, 0.94f}, 4.0f, 0.0f);
    addPlane(MAT_ASPHALT, {0, 0, -2}, 14, 82, {1.0f, 1.0f, 1.0f}, 4.0f, 0.012f);

    for (int i = 0; i < 22; i++) {
        float z = 34.0f - i * 3.6f;
        addBox(MAT_WHITE, {0, 0.02f, z}, {0.18f, 0.01f, 1.7f}, {1.35f, 1.25f, 0.85f}, false, 1.0f);
    }
    addBox(MAT_WHITE, {-6.0f, 0.02f, -2}, {0.16f, 0.01f, 80}, {0.9f, 0.9f, 0.85f}, false, 1.0f);
    addBox(MAT_WHITE, {6.0f, 0.02f, -2}, {0.16f, 0.01f, 80}, {0.9f, 0.9f, 0.85f}, false, 1.0f);

    // helipad
    addCyl(MAT_WHITE, {18.0f, 0.0f, 21.0f}, 5.0f, 0.025f, {0.34f, 0.35f, 0.34f}, false);
    addBox(MAT_WHITE, {18.0f, 0.04f, 21.0f}, {4.0f, 0.01f, 0.35f}, {1.3f, 1.2f, 0.8f}, false, 1.0f);
    addBox(MAT_WHITE, {18.0f, 0.04f, 21.0f}, {0.35f, 0.01f, 4.0f}, {1.3f, 1.2f, 0.8f}, false, 1.0f);

    // perimeter walls
    addBox(MAT_CONCRETE, {-36, 1.5f, 0}, {0.8f, 3.0f, 73}, {0.88f, 0.86f, 0.82f}, true);
    addBox(MAT_CONCRETE, { 36, 1.5f, 0}, {0.8f, 3.0f, 73}, {0.88f, 0.86f, 0.82f}, true);
    addBox(MAT_CONCRETE, {0, 1.5f, -36}, {72, 3.0f, 0.8f}, {0.88f, 0.86f, 0.82f}, true);
    addBox(MAT_CONCRETE, {0, 1.5f,  36}, {72, 3.0f, 0.8f}, {0.88f, 0.86f, 0.82f}, true);

    // hangar
    addBox(MAT_METAL, {-24.5f, 3.5f, -12}, {0.6f, 7.0f, 14}, {0.72f, 0.76f, 0.78f}, true);
    addBox(MAT_METAL, { -9.5f, 3.5f, -12}, {0.6f, 7.0f, 14}, {0.72f, 0.76f, 0.78f}, true);
    addBox(MAT_METAL, {-17.0f, 3.5f, -18.7f}, {15.6f, 7.0f, 0.6f}, {0.72f, 0.76f, 0.78f}, true);
    addBox(MAT_METAL, {-17.0f, 7.15f, -12}, {15.6f, 0.4f, 14.6f}, {0.60f, 0.64f, 0.66f}, true);
    addBox(MAT_METAL, {-17.0f, 6.3f, -5.05f}, {15.6f, 1.2f, 0.5f}, {0.55f, 0.58f, 0.60f}, true);
    addBox(MAT_WOOD, {-21.0f, 0.7f, -14.2f}, {2.4f, 1.4f, 2.2f}, {0.95f, 0.78f, 0.55f}, true);
    addBox(MAT_WOOD, {-21.0f, 1.9f, -14.2f}, {1.6f, 1.0f, 1.4f}, {0.90f, 0.72f, 0.50f}, true);
    addBox(MAT_WOOD, {-13.5f, 0.6f, -9.5f}, {2.0f, 1.2f, 2.0f}, {0.95f, 0.78f, 0.55f}, true);
    addBox(MAT_METAL, {-17.0f, 1.2f, -16.5f}, {3.0f, 2.4f, 1.6f}, {0.45f, 0.50f, 0.42f}, true);
    addBox(MAT_WHITE, {-17.0f, 5.6f, -17.8f}, {4.2f, 0.12f, 0.5f}, {1.4f, 1.2f, 0.7f}, false);

    // barracks
    addBox(MAT_CONCRETE, {13.85f, 2.75f, -5.0f}, {5.70f, 5.5f, 0.5f}, {0.90f, 0.86f, 0.78f}, true);
    addBox(MAT_CONCRETE, {22.15f, 2.75f, -5.0f}, {5.70f, 5.5f, 0.5f}, {0.90f, 0.86f, 0.78f}, true);
    addBox(MAT_CONCRETE, {18.0f, 4.35f, -5.0f}, {2.6f, 2.3f, 0.5f}, {0.90f, 0.86f, 0.78f}, true);
    addBox(MAT_CONCRETE, {11.25f, 2.75f, -10.0f}, {0.5f, 5.5f, 10.0f}, {0.86f, 0.82f, 0.74f}, true);
    addBox(MAT_CONCRETE, {24.75f, 2.75f, -10.0f}, {0.5f, 5.5f, 10.0f}, {0.86f, 0.82f, 0.74f}, true);
    addBox(MAT_CONCRETE, {18.0f, 2.75f, -14.75f}, {14.0f, 5.5f, 0.5f}, {0.86f, 0.82f, 0.74f}, true);
    addBox(MAT_CONCRETE, {18.0f, 5.65f, -10.0f}, {14.5f, 0.3f, 10.5f}, {0.72f, 0.70f, 0.66f}, true);
    addBox(MAT_WOOD, {14.5f, 0.55f, -12.0f}, {1.8f, 1.1f, 1.2f}, {0.85f, 0.68f, 0.48f}, true);
    addBox(MAT_WOOD, {21.8f, 0.5f, -8.0f}, {1.6f, 1.0f, 1.6f}, {0.85f, 0.68f, 0.48f}, true);
    addBox(MAT_WHITE, {18.0f, 4.1f, -12.0f}, {3.0f, 0.10f, 0.5f}, {1.4f, 1.2f, 0.7f}, false);

    // watchtower
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            addCyl(MAT_METAL, {-2.0f + sx * 1.4f, 0, -30.0f + sz * 1.4f}, 0.10f, 5.0f, {0.55f, 0.58f, 0.60f});
        }
    }
    addBox(MAT_METAL, {-2.0f, 5.0f, -30.0f}, {4.2f, 0.35f, 4.2f}, {0.62f, 0.65f, 0.66f}, true);
    addBox(MAT_METAL, {-2.0f, 7.2f, -30.0f}, {4.8f, 0.2f, 4.8f}, {0.48f, 0.50f, 0.52f}, true);
    addBox(MAT_SAND, {-4.0f, 5.5f, -30.0f}, {0.4f, 0.8f, 4.2f}, {0.95f, 0.9f, 0.75f}, true);
    addBox(MAT_SAND, { 0.0f, 5.5f, -30.0f}, {0.4f, 0.8f, 4.2f}, {0.95f, 0.9f, 0.75f}, true);
    addBox(MAT_SAND, {-2.0f, 5.5f, -32.0f}, {4.2f, 0.8f, 0.4f}, {0.95f, 0.9f, 0.75f}, true);

    // containers
    addBox(MAT_METAL, {-27.0f, 1.35f, 9.0f}, {6.2f, 2.7f, 2.7f}, {0.62f, 0.30f, 0.22f}, true);
    addBox(MAT_METAL, {-27.0f, 4.05f, 9.0f}, {6.2f, 2.7f, 2.7f}, {0.26f, 0.39f, 0.36f}, true);
    addBox(MAT_METAL, {27.0f, 1.35f, 6.0f}, {6.2f, 2.7f, 2.7f}, {0.34f, 0.42f, 0.30f}, true);
    addBox(MAT_METAL, {14.0f, 1.35f, -23.0f}, {6.2f, 2.7f, 2.7f}, {0.30f, 0.35f, 0.44f}, true);
    addBox(MAT_METAL, {14.0f, 4.05f, -23.0f}, {6.2f, 2.7f, 2.7f}, {0.55f, 0.36f, 0.24f}, true);

    // sandbag walls
    struct BagWall { Vec3 c; Vec3 s; };
    BagWall bags[] = {
        {{-4.5f, 0.45f, 13.0f}, {6.0f, 0.9f, 0.7f}},
        {{ 5.0f, 0.45f, 10.5f}, {5.5f, 0.9f, 0.7f}},
        {{-10.5f, 0.45f, 1.5f}, {0.7f, 0.9f, 5.0f}},
        {{ 10.5f, 0.45f, 0.5f}, {0.7f, 0.9f, 5.0f}},
        {{-1.5f, 0.45f, -7.0f}, {5.5f, 0.9f, 0.7f}},
        {{ 7.0f, 0.45f, -12.0f}, {4.0f, 0.9f, 0.7f}},
        {{-26.0f, 0.45f, -2.0f}, {0.7f, 0.9f, 5.5f}},
        {{ 22.0f, 0.45f, 14.0f}, {5.5f, 0.9f, 0.7f}},
        {{-14.0f, 0.45f, 20.0f}, {6.0f, 0.9f, 0.7f}}
    };
    for (auto& b : bags) addBox(MAT_SAND, b.c, b.s, {1.0f, 0.96f, 0.80f}, true, 1.2f);

    // barriers
    for (int i = 0; i < 4; i++) {
        float z = 8.0f - i * 7.0f;
        addBox(MAT_CONCRETE, {-7.6f, 0.55f, z}, {0.8f, 1.1f, 3.4f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);
        addBox(MAT_CONCRETE, { 7.6f, 0.55f, z - 2.2f}, {0.8f, 1.1f, 3.4f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);
    }

    // crates
    struct Crate { Vec3 c; float s; };
    Crate crates[] = {
        {{-6.0f, 0.65f, 18.0f}, 1.3f}, {{-4.6f, 0.5f, 19.1f}, 1.0f},
        {{ 8.0f, 0.7f, 17.0f}, 1.4f}, {{ 9.3f, 0.45f, 16.2f}, 0.9f},
        {{-12.0f, 0.6f, -4.0f}, 1.2f}, {{-11.0f, 0.45f, -5.5f}, 0.9f},
        {{ 12.0f, 0.75f, -1.0f}, 1.5f}, {{ 13.3f, 0.45f, -2.0f}, 0.9f},
        {{-25.0f, 0.65f, 18.0f}, 1.3f}, {{ 24.0f, 0.7f, -14.0f}, 1.4f},
        {{ 3.0f, 0.55f, -19.0f}, 1.1f}, {{-6.0f, 0.55f, -25.0f}, 1.1f}
    };
    for (auto& c : crates) addBox(MAT_WOOD, c.c, {c.s * 1.1f, c.s, c.s * 1.1f}, {0.92f, 0.76f, 0.52f}, true, 1.0f);

    // barrels
    Vec3 barrelPos[] = {
        {11.5f, 0, 2.0f}, {12.3f, 0, 3.0f}, {-12.0f, 0, 8.0f}, {-12.7f, 0, 9.0f},
        {18.5f, 0, -1.5f}, {-8.0f, 0, -16.0f}, {5.5f, 0, -24.0f}, {26.0f, 0, 16.0f},
        {-28.0f, 0, -10.0f}, {-28.8f, 0, -11.0f}
    };
    for (auto& bp : barrelPos) {
        addCyl(MAT_METAL, bp, 0.36f, 1.05f, rnd01() > 0.5f ? Vec3(0.55f, 0.25f, 0.16f) : Vec3(0.30f, 0.35f, 0.24f));
    }

    // lamps
    Vec3 lampBases[] = {{-9.5f, 0, 9.0f}, {10.5f, 0, 4.0f}, {-12.0f, 0, -20.0f}, {9.0f, 0, -18.0f}, {0.0f, 0, -28.0f}};
    for (auto& lb : lampBases) {
        addCyl(MAT_METAL, lb, 0.08f, 4.3f, {0.40f, 0.42f, 0.44f});
        addBox(MAT_METAL, {lb.x, 4.35f, lb.z + 0.35f}, {0.12f, 0.12f, 0.9f}, {0.40f, 0.42f, 0.44f}, false);
        addBox(MAT_WHITE, {lb.x, 4.28f, lb.z + 0.72f}, {0.34f, 0.12f, 0.30f}, {1.7f, 1.35f, 0.75f}, false);
        lamps.push_back({{lb.x, 4.15f, lb.z + 0.72f}, {1.0f, 0.70f, 0.36f}});
    }

    // distant skyline
    struct SkyBox { Vec3 c; Vec3 s; };
    SkyBox sky[] = {
        {{-58, 13, -55}, {18, 26, 14}}, {{-34, 9, -62}, {16, 18, 12}},
        {{-8, 16, -66}, {18, 32, 14}}, {{18, 11, -60}, {20, 22, 12}},
        {{46, 15, -58}, {16, 30, 14}}, {{68, 8, -48}, {18, 16, 12}},
        {{-60, 7, 18}, {14, 14, 18}}, {{62, 9, 20}, {16, 18, 20}}
    };
    for (auto& s : sky) addBox(MAT_CONCRETE, s.c, s.s, {0.37f, 0.35f, 0.35f}, false, 8.0f);

    for (int i = 0; i < 7; i++) {
        float x = -70.0f + i * 24.0f;
        addBox(MAT_CONCRETE, {x, 2.0f, -80.0f}, {30.0f, 4.0f + (i % 3) * 3.0f, 10.0f}, {0.32f, 0.30f, 0.30f}, false, 10.0f);
    }

    // ---- detail pass: wrecks, extra cover, props, signage ----
    struct Wreck { Vec3 c; float yaw; };
    Wreck wrecks[] = { {{-3.4f, 0, -1.0f}, 0.35f}, {{4.6f, 0, -15.5f}, -0.5f}, {{-9.0f, 0, 24.0f}, 1.1f} };
    for (auto& w : wrecks) {
        Mat4 root = Mat4::translation(w.c) * Mat4::rotationY(w.yaw);
        auto part = [&](Vec3 c, Vec3 s, Vec3 col, float uv) {
            mb[MAT_METAL].addBoxMat(root * Mat4::translation(c), s, col, uv);
        };
        Vec3 body(0.58f, 0.55f, 0.50f), rust(0.60f, 0.34f, 0.20f), glass(0.34f, 0.40f, 0.42f), tire(0.10f, 0.10f, 0.10f);
        part({0, 0.62f, 0}, {1.85f, 0.60f, 4.20f}, body, 1.4f);
        part({0, 1.16f, -0.25f}, {1.70f, 0.62f, 2.10f}, rust, 1.4f);
        part({0, 1.20f, -1.35f}, {1.52f, 0.44f, 0.06f}, glass, 1.0f);
        part({0, 1.20f, 0.86f}, {1.52f, 0.44f, 0.06f}, glass, 1.0f);
        part({0.80f, 1.18f, -0.25f}, {0.06f, 0.40f, 1.70f}, glass, 1.0f);
        part({-0.80f, 1.18f, -0.25f}, {0.06f, 0.40f, 1.70f}, glass, 1.0f);
        part({0, 0.34f, 0}, {1.95f, 0.22f, 4.30f}, rust, 1.6f);
        part({0.86f, 0.30f, -1.40f}, {0.34f, 0.60f, 0.60f}, tire, 0.6f);
        part({-0.86f, 0.30f, -1.40f}, {0.34f, 0.60f, 0.60f}, tire, 0.6f);
        part({0.86f, 0.30f, 1.40f}, {0.34f, 0.60f, 0.60f}, tire, 0.6f);
        part({-0.86f, 0.30f, 1.40f}, {0.34f, 0.60f, 0.60f}, tire, 0.6f);
        colliders.push_back({w.c - Vec3(1.25f, 0, 2.35f), w.c + Vec3(1.25f, 1.5f, 2.35f)});
    }

    // jersey barriers angled along the road
    addBox(MAT_CONCRETE, {-5.2f, 0.55f, -3.5f}, {0.8f, 1.1f, 3.2f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);
    addBox(MAT_CONCRETE, { 5.4f, 0.55f, 4.0f}, {0.8f, 1.1f, 3.2f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);
    addBox(MAT_CONCRETE, {-6.2f, 0.55f, 21.0f}, {0.8f, 1.1f, 3.2f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);
    addBox(MAT_CONCRETE, { 6.6f, 0.55f, 25.0f}, {0.8f, 1.1f, 3.2f}, {1.0f, 0.98f, 0.92f}, true, 1.6f);

    // barracks rooftop clutter + sandbag nest
    addBox(MAT_SAND, {18.0f, 5.85f, -7.0f}, {3.4f, 0.7f, 0.5f}, {0.95f, 0.9f, 0.75f}, true);
    addBox(MAT_METAL, {21.0f, 6.05f, -12.5f}, {1.6f, 1.0f, 1.6f}, {0.42f, 0.46f, 0.48f}, false);
    addBox(MAT_METAL, {15.5f, 5.95f, -11.0f}, {1.2f, 0.8f, 1.2f}, {0.38f, 0.42f, 0.44f}, false);
    addCyl(MAT_METAL, {21.0f, 6.55f, -12.5f}, 0.22f, 0.9f, {0.30f, 0.33f, 0.34f}, false);

    // pipes running along the hangar wall
    for (int i = 0; i < 3; i++) {
        addCyl(MAT_METAL, {-25.0f, 0.55f + i * 0.42f, -5.2f}, 0.12f, 13.4f, {0.34f, 0.30f, 0.26f}, false);
    }

    // scattered debris on the asphalt
    addPlane(MAT_ASPHALT, {-2.0f, 0, 6.0f}, 1.4f, 1.0f, {0.80f, 0.79f, 0.78f}, 2.0f, 0.016f);
    addPlane(MAT_ASPHALT, {3.2f, 0, -9.0f}, 1.1f, 1.8f, {0.78f, 0.77f, 0.76f}, 2.0f, 0.016f);

    // extra lamps for night coverage
    Vec3 lampBases2[] = {{20.0f, 0, 12.0f}, {-20.0f, 0, -6.0f}, {3.0f, 0, 30.0f}, {-4.0f, 0, 24.0f}};
    for (auto& lb : lampBases2) {
        addCyl(MAT_METAL, lb, 0.08f, 4.3f, {0.40f, 0.42f, 0.44f});
        addBox(MAT_METAL, {lb.x, 4.35f, lb.z + 0.35f}, {0.12f, 0.12f, 0.9f}, {0.40f, 0.42f, 0.44f}, false);
        addBox(MAT_WHITE, {lb.x, 4.28f, lb.z + 0.72f}, {0.34f, 0.12f, 0.30f}, {1.7f, 1.35f, 0.75f}, false);
        lamps.push_back({{lb.x, 4.15f, lb.z + 0.72f}, {1.0f, 0.70f, 0.36f}});
    }

    // radio antenna mast
    addCyl(MAT_METAL, {27.5f, 0, -24.0f}, 0.10f, 9.0f, {0.42f, 0.44f, 0.46f});
    addBox(MAT_METAL, {27.5f, 4.2f, -24.0f}, {2.4f, 0.08f, 0.08f}, {0.40f, 0.42f, 0.44f}, false);
    addBox(MAT_METAL, {27.5f, 6.6f, -24.0f}, {1.8f, 0.08f, 0.08f}, {0.40f, 0.42f, 0.44f}, false);
    addBox(MAT_WHITE, {27.5f, 8.85f, -24.0f}, {0.14f, 0.30f, 0.14f}, {0.9f, 0.25f, 0.20f}, false);

    // ---- street dressing: markings, kerb furniture, puddles, signage ----
    for (int i = 0; i < 7; i++) {
        addPlane(MAT_WHITE, {-5.4f + i * 1.8f, 0, -24.0f}, 0.55f, 3.6f, {0.92f, 0.90f, 0.82f}, 1.0f, 0.016f);
        addPlane(MAT_WHITE, {-5.4f + i * 1.8f, 0,  16.0f}, 0.55f, 3.6f, {0.92f, 0.90f, 0.82f}, 1.0f, 0.016f);
    }
    for (int i = 0; i < 9; i++) {
        float z = 30.0f - i * 8.0f;
        addCyl(MAT_METAL, {-7.35f, 0.0f, z}, 0.085f, 0.95f, {0.85f, 0.86f, 0.88f}, true);
        addCyl(MAT_METAL, { 7.35f, 0.0f, z + 3.6f}, 0.085f, 0.95f, {0.85f, 0.86f, 0.88f}, true);
        addBox(MAT_WHITE, {-7.35f, 0.90f, z}, {0.20f, 0.07f, 0.20f}, {0.95f, 0.35f, 0.28f}, false);
        addBox(MAT_WHITE, { 7.35f, 0.90f, z + 3.6f}, {0.20f, 0.07f, 0.20f}, {0.95f, 0.35f, 0.28f}, false);
    }
    addCyl(MAT_METAL, {-2.6f, 0.013f, 8.0f}, 0.42f, 0.010f, {0.30f, 0.29f, 0.27f}, false);
    addCyl(MAT_METAL, { 3.1f, 0.013f, -14.0f}, 0.40f, 0.010f, {0.30f, 0.29f, 0.27f}, false);
    addPlane(MAT_ASPHALT, {-1.4f, 0, -3.0f}, 3.2f, 5.0f, {0.72f, 0.71f, 0.70f}, 2.0f, 0.017f);
    addPlane(MAT_ASPHALT, { 2.0f, 0, 21.0f}, 2.4f, 3.4f, {0.70f, 0.69f, 0.68f}, 2.0f, 0.017f);
    addPlane(MAT_METAL, {-4.6f, 0, 11.0f}, 2.6f, 1.6f, {0.32f, 0.34f, 0.38f}, 2.0f, 0.018f);
    addPlane(MAT_METAL, { 4.9f, 0, -20.0f}, 2.0f, 2.6f, {0.30f, 0.32f, 0.36f}, 2.0f, 0.018f);
    addBox(MAT_WOOD, {-9.4f, 0.16f, 2.0f}, {1.2f, 0.20f, 1.6f}, {0.80f, 0.64f, 0.44f}, false, 0.8f);
    addBox(MAT_WOOD, {-9.1f, 0.38f, 2.2f}, {1.1f, 0.20f, 1.4f}, {0.78f, 0.62f, 0.42f}, false, 0.8f);
    addBox(MAT_WOOD, { 8.6f, 0.18f, -9.0f}, {1.4f, 0.22f, 1.1f}, {0.80f, 0.64f, 0.44f}, false, 0.8f);
    addBox(MAT_METAL, {-8.8f, 0.22f, -12.0f}, {0.7f, 0.44f, 0.7f}, {0.30f, 0.34f, 0.28f}, false);
    addBox(MAT_METAL, { 9.5f, 0.20f, 6.5f}, {0.6f, 0.40f, 0.6f}, {0.34f, 0.30f, 0.24f}, false);
    addCyl(MAT_METAL, {7.6f, 0.0f, -6.0f}, 0.11f, 5.2f, {0.34f, 0.36f, 0.34f}, true);
    addBox(MAT_METAL, {4.6f, 5.15f, -6.0f}, {6.0f, 0.16f, 0.16f}, {0.34f, 0.36f, 0.34f}, false);
    addBox(MAT_METAL, {1.9f, 4.70f, -6.0f}, {0.34f, 0.95f, 0.28f}, {0.20f, 0.22f, 0.20f}, false);
    addBox(MAT_WHITE, {1.9f, 5.00f, -6.16f}, {0.18f, 0.18f, 0.03f}, {2.2f, 0.35f, 0.28f}, false, 0.4f);
    addBox(MAT_WHITE, {1.9f, 4.70f, -6.16f}, {0.18f, 0.18f, 0.03f}, {2.2f, 1.6f, 0.30f}, false, 0.4f);
    addBox(MAT_WHITE, {1.9f, 4.40f, -6.16f}, {0.18f, 0.18f, 0.03f}, {0.30f, 1.9f, 0.45f}, false, 0.4f);
    addCyl(MAT_METAL, {7.9f, 0.0f, 14.0f}, 0.13f, 0.62f, {0.62f, 0.16f, 0.12f}, true);
    addCyl(MAT_METAL, {7.9f, 0.62f, 14.0f}, 0.075f, 0.16f, {0.62f, 0.16f, 0.12f}, false);
    addBox(MAT_METAL, {7.9f, 0.40f, 14.0f}, {0.42f, 0.12f, 0.12f}, {0.62f, 0.16f, 0.12f}, false);
    addCyl(MAT_METAL, {-8.2f, 0.0f, -24.5f}, 0.06f, 2.6f, {0.42f, 0.44f, 0.44f}, true);
    addBox(MAT_WHITE, {-8.2f, 2.75f, -24.5f}, {0.9f, 0.62f, 0.05f}, {0.92f, 0.90f, 0.86f}, false, 0.7f);
    addBox(MAT_WHITE, {-8.2f, 2.98f, -24.5f}, {0.78f, 0.16f, 0.06f}, {0.72f, 0.14f, 0.12f}, false, 0.7f);

    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i] = mb[i].build();
}

void Game::buildLevelDock() {
    MeshBuilder mb[MAT_COUNT];
    auto addBox = [&](int mat, Vec3 c, Vec3 s, Vec3 col, bool collide, float uv = 2.4f) {
        mb[mat].addBox(c, s, col, uv);
        if (collide) colliders.push_back({c - s * 0.5f, c + s * 0.5f});
    };
    auto addCyl = [&](int mat, Vec3 base, float rad, float h, Vec3 col, bool collide = true) {
        mb[mat].addCylinder(base, rad, h, 18, col, 2.0f);
        if (collide) colliders.push_back({base - Vec3(rad, 0, rad), base + Vec3(rad, h, rad)});
    };
    addBox(MAT_CONCRETE, {0, -0.5f, 0}, {150, 1.0f, 150}, {0.42f, 0.44f, 0.45f}, false, 6.0f);
    addBox(MAT_ASPHALT, {0, 0.01f, -3}, {26, 0.02f, 74}, {0.9f, 0.9f, 0.92f}, false, 5.0f);
    for (int i = 0; i < 4; i++) {
        addBox(MAT_WHITE, {-11.0f + i * 7.3f, 0.04f, 34}, {0.3f, 0.01f, 1.6f}, {1.3f, 1.25f, 0.9f}, false, 1.0f);
    }
    addBox(MAT_CONCRETE, {-36, 2.5f, 0}, {0.9f, 5.0f, 73}, {0.52f, 0.54f, 0.56f}, true);
    addBox(MAT_CONCRETE, { 36, 2.5f, 0}, {0.9f, 5.0f, 73}, {0.52f, 0.54f, 0.56f}, true);
    addBox(MAT_CONCRETE, {0, 2.5f, -36}, {72, 5.0f, 0.9f}, {0.52f, 0.54f, 0.56f}, true);
    addBox(MAT_CONCRETE, {0, 2.5f,  36}, {72, 5.0f, 0.9f}, {0.52f, 0.54f, 0.56f}, true);
    addBox(MAT_METAL, {-22.0f, 4.0f, -14.0f}, {24.0f, 8.0f, 18.0f}, {0.58f, 0.62f, 0.66f}, true);
    addBox(MAT_METAL, {-22.0f, 8.3f, -14.0f}, {25.0f, 0.6f, 19.0f}, {0.46f, 0.50f, 0.54f}, true);
    Vec3 ccols[6] = {{0.62f,0.30f,0.22f},{0.26f,0.39f,0.36f},{0.34f,0.42f,0.30f},{0.30f,0.35f,0.44f},{0.55f,0.36f,0.24f},{0.40f,0.44f,0.30f}};
    for (int i = 0; i < 6; i++) {
        float x = 4.0f + (i % 2) * 7.0f;
        float z = 14.0f - i * 5.0f;
        addBox(MAT_METAL, {x, 1.4f, z}, {6.4f, 2.8f, 2.8f}, ccols[i], true);
        if (i % 2 == 1) addBox(MAT_METAL, {x, 4.2f, z}, {6.4f, 2.8f, 2.8f}, ccols[(i + 3) % 6], true);
    }
    for (int i = 0; i < 5; i++) {
        float z = 26.0f - i * 11.0f;
        addCyl(MAT_METAL, {26.0f, 0, z}, 0.55f, 9.0f, {0.48f, 0.50f, 0.52f});
        addBox(MAT_METAL, {26.0f, 9.2f, z}, {3.0f, 0.5f, 0.7f}, {0.52f, 0.54f, 0.56f}, false);
    }
    struct Wall { Vec3 c; Vec3 s; };
    Wall walls[] = {
        {{-6.0f, 0.6f, 4.0f}, {8.0f, 1.2f, 0.7f}},
        {{9.0f, 0.6f, -8.0f}, {0.7f, 1.2f, 7.0f}},
        {{-16.0f, 0.6f, 20.0f}, {10.0f, 1.2f, 0.7f}},
        {{18.0f, 0.6f, 24.0f}, {7.0f, 1.2f, 0.7f}},
        {{-2.0f, 0.6f, -26.0f}, {9.0f, 1.2f, 0.7f}}
    };
    for (auto& w : walls) addBox(MAT_CONCRETE, w.c, w.s, {0.86f, 0.84f, 0.80f}, true, 1.6f);
    Vec3 barrels[] = {{12.0f,0,6.0f},{13.0f,0,7.0f},{-14.0f,0,-22.0f},{-14.8f,0,-23.0f},{20.0f,0,-16.0f},{-8.0f,0,-24.0f},{15.0f,0,-20.0f},{30.0f,0,10.0f}};
    for (auto& bp : barrels) addCyl(MAT_METAL, bp, 0.38f, 1.1f, rnd01() > 0.5f ? Vec3(0.52f, 0.24f, 0.15f) : Vec3(0.26f, 0.34f, 0.28f));
    Vec3 lampBases[] = {{-14.0f,0,12.0f},{16.0f,0,2.0f},{-18.0f,0,-28.0f},{18.0f,0,-26.0f}};
    for (auto& lb : lampBases) {
        addCyl(MAT_METAL, lb, 0.08f, 5.0f, {0.40f, 0.42f, 0.44f});
        addBox(MAT_METAL, {lb.x, 5.05f, lb.z + 0.4f}, {0.12f, 0.12f, 0.9f}, {0.40f, 0.42f, 0.44f}, false);
        addBox(MAT_WHITE, {lb.x, 4.98f, lb.z + 0.8f}, {0.34f, 0.12f, 0.30f}, {1.7f, 1.5f, 0.95f}, false);
        lamps.push_back({{lb.x, 4.85f, lb.z + 0.8f}, {0.9f, 0.78f, 0.5f}});
    }
    for (int i = 0; i < 7; i++) {
        float x = -70.0f + i * 24.0f;
        addBox(MAT_CONCRETE, {x, 4.0f, -82.0f}, {28.0f, 8.0f + (i % 3) * 6.0f, 10.0f}, {0.33f, 0.36f, 0.40f}, false, 10.0f);
    }
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i] = mb[i].build();
}

void Game::buildLevelDesert() {
    MeshBuilder mb[MAT_COUNT];
    auto addBox = [&](int mat, Vec3 c, Vec3 s, Vec3 col, bool collide, float uv = 2.4f) {
        mb[mat].addBox(c, s, col, uv);
        if (collide) colliders.push_back({c - s * 0.5f, c + s * 0.5f});
    };
    auto addCyl = [&](int mat, Vec3 base, float rad, float h, Vec3 col, bool collide = true) {
        mb[mat].addCylinder(base, rad, h, 16, col, 2.0f);
        if (collide) colliders.push_back({base - Vec3(rad, 0, rad), base + Vec3(rad, h, rad)});
    };
    addBox(MAT_GROUND, {0, -0.5f, 0}, {150, 1.0f, 150}, {0.95f, 0.82f, 0.58f}, false, 8.0f);
    addBox(MAT_ASPHALT, {0, 0.01f, -6}, {16, 0.02f, 62}, {0.72f, 0.66f, 0.50f}, false, 5.0f);
    for (int i = 0; i < 3; i++) addBox(MAT_WHITE, {0, 0.04f, 22.0f - i * 16.0f}, {12.0f, 0.01f, 0.35f}, {0.9f, 0.86f, 0.6f}, false, 1.0f);
    addBox(MAT_CONCRETE, {0, 1.6f, -34}, {72, 3.2f, 1.0f}, {0.78f, 0.68f, 0.50f}, true);
    addBox(MAT_CONCRETE, {-34, 1.6f, 0}, {1.0f, 3.2f, 72}, {0.78f, 0.68f, 0.50f}, true);
    addBox(MAT_CONCRETE, { 34, 1.6f, 0}, {1.0f, 3.2f, 72}, {0.78f, 0.68f, 0.50f}, true);
    addBox(MAT_CONCRETE, {0, 1.6f, 34}, {72, 3.2f, 1.0f}, {0.78f, 0.68f, 0.50f}, true);
    addBox(MAT_CONCRETE, {-20.0f, 1.8f, -12.0f}, {16.0f, 3.6f, 12.0f}, {0.80f, 0.70f, 0.52f}, true);
    addBox(MAT_CONCRETE, {-20.0f, 3.8f, -12.0f}, {17.0f, 0.5f, 13.0f}, {0.66f, 0.58f, 0.44f}, true);
    addBox(MAT_CONCRETE, {18.0f, 1.5f, 10.0f}, {14.0f, 3.0f, 10.0f}, {0.82f, 0.72f, 0.54f}, true);
    addBox(MAT_CONCRETE, {18.0f, 3.2f, 10.0f}, {15.0f, 0.4f, 11.0f}, {0.68f, 0.60f, 0.46f}, true);
    struct BagRing { Vec3 c; float r; };
    BagRing rings[] = {{{-6.0f, 0, 6.0f}, 6.0f}, {{8.0f, 0, -14.0f}, 5.0f}, {{-16.0f, 0, 22.0f}, 5.5f}, {{24.0f, 0, -4.0f}, 4.5f}};
    for (auto& r : rings) {
        int n = (int)(r.r * 6);
        for (int i = 0; i < n; i++) {
            float a = (float)i / n * 2.0f * PI;
            addBox(MAT_SAND, {r.c.x + std::cos(a) * r.r, 0.4f, r.c.z + std::sin(a) * r.r},
                   {1.5f, 0.8f, 0.7f}, {1.05f, 0.96f, 0.74f}, true, 1.2f);
        }
    }
    Vec3 crates[] = {{4.0f,0,18.0f},{6.0f,0,20.0f},{-10.0f,0,-4.0f},{-24.0f,0,4.0f},{22.0f,0,-22.0f},{-2.0f,0,-26.0f},{12.0f,0,26.0f}};
    for (auto& c : crates) addBox(MAT_WOOD, {c.x, 0.6f, c.z}, {1.2f, 1.2f, 1.2f}, {0.86f, 0.70f, 0.46f}, true, 1.0f);
    Vec3 barrels[] = {{9.0f,0,3.0f},{10.0f,0,4.0f},{-22.0f,0,-24.0f},{-22.8f,0,-25.0f},{28.0f,0,20.0f},{-6.0f,0,28.0f}};
    for (auto& bp : barrels) addCyl(MAT_METAL, bp, 0.38f, 1.05f, rnd01() > 0.5f ? Vec3(0.55f, 0.30f, 0.18f) : Vec3(0.36f, 0.36f, 0.26f));
    addCyl(MAT_METAL, {0.0f, 0, 14.0f}, 0.25f, 5.5f, {0.62f, 0.58f, 0.42f});
    addBox(MAT_METAL, {0.0f, 5.6f, 14.0f}, {3.6f, 0.35f, 3.6f}, {0.58f, 0.54f, 0.40f}, true);
    Vec3 lampBases[] = {{-12.0f,0,16.0f},{14.0f,0,-2.0f},{-20.0f,0,-26.0f},{16.0f,0,26.0f}};
    for (auto& lb : lampBases) {
        addCyl(MAT_METAL, lb, 0.08f, 4.6f, {0.46f, 0.42f, 0.34f});
        addBox(MAT_WHITE, {lb.x, 4.55f, lb.z + 0.7f}, {0.34f, 0.12f, 0.30f}, {1.8f, 1.45f, 0.85f}, false);
        lamps.push_back({{lb.x, 4.45f, lb.z + 0.7f}, {1.0f, 0.72f, 0.38f}});
    }
    for (int i = 0; i < 7; i++) {
        float x = -70.0f + i * 24.0f;
        addBox(MAT_CONCRETE, {x, 3.0f, -80.0f}, {30.0f, 6.0f + (i % 3) * 5.0f, 10.0f}, {0.62f, 0.55f, 0.42f}, false, 10.0f);
    }
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i] = mb[i].build();
}

#endif

void Game::buildHandMeshes() {
    {
        MeshBuilder g, s;
        buildViewHand(g, s);          // models_weapons.cpp: gloved left fist + sleeve
        vmHandMesh = g.build();
        vmHandSleeve = s.build();
    }
    for (int w = 0; w < WEAPON_COUNT; w++) {     // moving parts: M4 carrier, G22 slide, M134 barrels, M24 bolt
        MeshBuilder m;
        buildViewMag(m, w);
        vmExtra[w] = m.build();
    }
}

void Game::buildEnemyFaceAssets() {
    static const char* candidates[] = {
        "assets\\faces.png",
        "..\\assets\\faces.png",
        "C:\\Users\\CNE\\Downloads\\Telegram Desktop\\Rayan NPC.PNG"
    };
    // The sheet is cut into one padded 256x256 tile per face. Everything outside the face ellipse is filled with the nearest edge colour,
    // so mip-mapping at a distance never averages in the dark card background / red brackets (which turned far faces into dark red blobs).
    const int cols = 5, rows = 4, TILE = 256;
    for (int i = 0; i < 3 && !faceSheetOk; i++) {
        std::vector<unsigned char> src;
        int sw = 0, sh = 0;
        if (!loadImagePixels(candidates[i], src, sw, sh) || sw < cols * 16 || sh < rows * 16) continue;
        std::vector<unsigned char> atlas((size_t)cols * TILE * rows * TILE * 4);
        const float cw = (float)sw / cols, ch = (float)sh / rows;
        const float ER = 0.94f;                                   // ellipse radius (fraction of the tile half-size) that stays untouched
        auto sample = [&](float x, float y, float* o) {
            x = clampf(x, 0.0f, (float)sw - 1.001f); y = clampf(y, 0.0f, (float)sh - 1.001f);
            int x0 = (int)x, y0 = (int)y; float fx = x - x0, fy = y - y0;
            for (int k = 0; k < 3; k++) {
                float a = src[((size_t)y0 * sw + x0) * 4 + k], b = src[((size_t)y0 * sw + x0 + 1) * 4 + k];
                float c = src[((size_t)(y0 + 1) * sw + x0) * 4 + k], d = src[((size_t)(y0 + 1) * sw + x0 + 1) * 4 + k];
                o[k] = (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
            }
        };
        for (int id = 0; id < FACE_COUNT; id++) {
            int c = id % cols, r = id / cols;
            float sx0 = (c + 0.085f) * cw, sx1 = (c + 0.945f) * cw, sy0 = (r + 0.040f) * ch, sy1 = (r + 0.765f) * ch;
            for (int ty = 0; ty < TILE; ty++)
                for (int tx = 0; tx < TILE; tx++) {
                    float ex = ((tx + 0.5f) / TILE - 0.5f) * 2.0f, ey = ((ty + 0.5f) / TILE - 0.5f) * 2.0f;
                    float rr = std::sqrt(ex * ex + ey * ey);
                    if (rr > ER) { ex *= ER / rr; ey *= ER / rr; }
                    float col[3];
                    sample(lerpf(sx0, sx1, ex * 0.5f + 0.5f), lerpf(sy0, sy1, ey * 0.5f + 0.5f), col);
                    unsigned char* d = &atlas[(((size_t)(r * TILE + ty)) * cols * TILE + (size_t)c * TILE + tx) * 4];
                    d[0] = (unsigned char)col[0]; d[1] = (unsigned char)col[1]; d[2] = (unsigned char)col[2]; d[3] = 255;
                }
        }
        faceSheet.id = createTextureEx(cols * TILE, rows * TILE, atlas.data(), 4, true);       // sRGB: filtering / mip-mapping happens in linear light
        if (faceSheet.id) {
            glBindTexture(GL_TEXTURE_2D, faceSheet.id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        faceSheet.w = cols * TILE; faceSheet.h = rows * TILE;
        faceSheetOk = faceSheet.id != 0;
        if (faceSheetOk) logLine("Face sheet loaded: %s (%dx%d) -> %dx%d padded atlas", candidates[i], sw, sh, faceSheet.w, faceSheet.h);
    }
    if (!faceSheetOk) logLine("Face sheet NOT found - falling back to block heads");

    for (int id = 0; id < FACE_COUNT; id++) {
        int c = id % cols, r = id / cols;
        float u0 = (c + 0.004f) / cols, u1 = (c + 0.996f) / cols;     // whole tile (the shader's ellipse trims it); tiny inset keeps fract() inside the tile
        float v0 = (r + 0.004f) / rows, v1 = (r + 0.996f) / rows;

        MeshBuilder b;
        buildFacePatch(b, u0, v0, u1, v1);   // curved patch wrapped on the head ellipsoid (models.cpp)
        faceMeshes[id] = b.build();
    }
    int built = 0;
    for (int id = 0; id < FACE_COUNT; id++) built += faceMeshes[id].indexCount > 0 ? 1 : 0;
    logLine("Face meshes built: %d/%d (sheet %s)", built, FACE_COUNT, faceSheetOk ? "ok" : "MISSING");
}

void Game::buildWeaponMeshes() {
    for (int i = 0; i < WEAPON_COUNT; i++) buildWeaponMesh(i);
}

void Game::buildWeaponMesh(int which) {
    MeshBuilder b[VMM_COUNT];
    buildWeaponModel(which, b);       // models_weapons.cpp
    Mesh* dst = vmGun[which];
    for (int i = 0; i < VMM_COUNT; i++) dst[i] = b[i].build();
}
