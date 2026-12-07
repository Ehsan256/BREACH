#include "game.h"
#include "material_loader.h"
#include "depth_mesh.h"
#include "vegetation.h"
#include "weather.h"
#include "environment_probe.h"
#include "terrain_render.h"
#include "water_surface.h"
#include "face_atlas.h"
#include "models.h"
#include "mapdef.h"
#include "level_kit.h"
#include "level_shipment_source.h"
#include "classic_dust2.h"

#include <cmath>
#include <algorithm>
#include <stdexcept>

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
    releaseShadowDepthBatches();
    LARGE_INTEGER t0, t1, freq;
    QueryPerformanceCounter(&t0);
    QueryPerformanceFrequency(&freq);
    const long long meshBytesBefore = gfxMeshBytes;
    dust2Clear();
    ballisticWorld.clear();
    for (int i = 0; i < MAT_COUNT; i++) levelMeshes[i].destroy();
    levelChunksClear();
    huntWorld=HuntWorld(); // A rebuilt map invalidates every owned fixture index.
    nightCity=NightCityState();
    colliders.clear();
    ramps.clear();
    trav.clear();                     // ladders / kill volumes / water of the previous map (traversal.h); builders that use them refill it
    lamps.clear();
    bounds = WorldBounds();           // default +-36 m; the MapDef bounds (below) or a level builder's setMapBounds() enlarge it
    applyMapSettings();
    if (!matMaps[MAT_WHITE].albedo.id) matMaps[MAT_WHITE].albedo = texWhite;   // flat-colour/emissive material needs a white albedo
    glowMesh.destroy();      // additive fake-light geometry is built only by the night / indoor maps
    const MapDef& md = mapDef(mapIndex);
    if (g_setMapBoundsHook) g_setMapBoundsHook(*this, md.bounds.minX, md.bounds.minZ, md.bounds.maxX, md.bounds.maxZ);
    setPlayableBounds(md.bounds.minX, md.bounds.minZ, md.bounds.maxX, md.bounds.maxZ);   // nav / clamp / minimap / shadow follow the MapDef (E1)
    BallisticWorld pendingBallistics;
    auto previousHook=std::move(g_buildBallisticHook);
    g_buildBallisticHook=[this,&pendingBallistics](const MeshBuilder* meshes,int count){
        buildBallisticWorld(meshes,count);pendingBallistics=std::move(ballisticWorld);
    };
    vegetationBeginMap(mapIndex==MAP_DESERT&&!getenv("MW4_MATERIALCHECK"),
                       mapIndex==shipmentSourceMapId()&&!getenv("MW4_MATERIALCHECK"));
    terrainBeginMap(mapIndex,gfxQuality);
    waterSurfaceBeginMap(mapIndex,gfxQuality);
    {
        DepthMeshCapture captureWorldPositions;
        md.build(*this);
        structureBuild();
        riotCoverBuild();
    }
    vegetationPrepare(gfxQuality);
    terrainBakeContactAO(gfxQuality,colliders);
    weatherPrepare(mapIndex,gfxQuality);
    prepareEnvironmentProbe(mapIndex,gfxQuality,skyShader,sunDir,skyNight,ambient);
    std::vector<bool> materialUsed(MAT_COUNT,false);
    for(int id=0;id<MAT_COUNT;id++)materialUsed[id]=levelMeshes[id].indexCount>0;
    if(mapIndex==christmasMapId())for(const auto& cell:christmasStructureLayout())for(const auto& surface:cell.surfaces)
        if(surface.material>=0&&surface.material<MAT_COUNT&&!surface.mesh.indices.empty())materialUsed[surface.material]=true;
    if(glGenVertexArrays)for(int id=MAT_DESERT_SAND;id<MAT_COUNT;id++) {
        if(!materialUsed[id])matMaps[id].destroy();
        else if(!matMaps[id].physical&&!loadScannedMaterial(id,gfxQuality,matMaps[id]))
            throw std::runtime_error(std::string("Missing required scanned material: ")+materialDesc(id).name);
    }
    if(glGenVertexArrays)for(int id=MAT_DESERT_SAND;id<MAT_COUNT;id++)if(materialUsed[id]) {
        physicalSceneShader(0);physicalSceneShader(1);break;
    }
    g_buildBallisticHook=std::move(previousHook);
    buildCollisionGrid();
    if(christmasSnowMap(mapIndex))nav=NavGrid();else buildNavGrid(); // Snow campaign uses route steering; the standalone arena has human players only.
    ballisticWorld=std::move(pendingBallistics);
    // graphics overhaul (Phase 0): load-time + resource accounting and a spawn marker the capture scripts can read
    QueryPerformanceCounter(&t1);
    logLine("[load] map=%d (%s) buildLevel %.1f ms | colliders %zu, ramps %zu, lamps %zu | meshUpload %lld KiB, textureUploadTotal %lld MiB, shaderCompile %.1f ms | spawn %.1f, %.1f, %.1f | bounds %.0f..%.0f x %.0f..%.0f",
            (int)mapIndex, md.name, (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart,
            colliders.size(), ramps.size(), lamps.size(),
            (gfxMeshBytes - meshBytesBefore) / 1024, gfxTextureBytes / (1024 * 1024), gfxShaderCompileMs,
            playerSpawn.x, playerSpawn.y, playerSpawn.z,
            md.bounds.minX, md.bounds.maxX, md.bounds.minZ, md.bounds.maxZ);
}

void Game::buildBallisticWorld(const MeshBuilder* meshes,int count) {
    std::vector<AABB> surfaces;
    for(const auto& water:trav.waters) {
        AABB surface{{water.x0,water.surfaceY-.055f,water.z0},{water.x1,water.surfaceY+.015f,water.z1}};
        surfaces.push_back(surface);
    }
    ballisticWorld.build(meshes,count,colliders,surfaces);
}

void Game::applyMapSettings() {
    // everything comes from the MapDef registry (mapdef.cpp): lighting preset, player / LAN / enemy spawns
    const MapDef& md = mapDef(mapIndex);
    const MapLighting& L = md.light;
    skyNight = L.skyNight; noSun = L.noSun; pointLimit = L.pointLimit; vmLightScale = L.vmLightScale; lampRadius = L.lampRadius; lampGain = L.lampGain;
    mapPickups.clear();
    fogColor = L.fog; fogDensity = L.fogDensity * weatherFogMul(mapIndex, gfxQuality); sunDir = L.sunDir; sunColor = L.sunColor; ambient = L.ambient;
    playerSpawn = md.playerSpawn;
    for (int i = 0; i < 9; i++) spawnPoints[i] = md.lanSpawns[i];     // co-op / team spawns of the LAN modes ([0] ALPHA, [1] BRAVO, [idx] co-op player idx)
    enemySpawnCount = (int)std::min<size_t>(12, md.ffaSpawns.size());
    for (int i = 0; i < enemySpawnCount; i++) enemySpawns[i] = md.ffaSpawns[i];
    { extern void applyLanSpawnOverrides(int, Vec3*, Vec3*); applyLanSpawnOverrides(mapIndex, spawnPoints, enemySpawns); }   // E13 spawn audit (level_kit.cpp)
    if (const char* pl = getenv("MW4_PLIM")) pointLimit = std::max(0, std::min(12, atoi(pl)));      // tuning aid: how many point lights the dark maps upload
    updateShadowVP();
}

void Game::setMapBounds(float minX, float maxX, float minZ, float maxZ) {
    bounds.minX = std::min(minX, maxX); bounds.maxX = std::max(minX, maxX);
    bounds.minZ = std::min(minZ, maxZ); bounds.maxZ = std::max(minZ, maxZ);
    updateShadowVP();
}

// Sun shadow ortho fit. Default bounds keep the shipped +-58 m box exactly (old maps identical). Bigger maps fit the
// bounds' light-space extent tightly and grow the shadow map so the texel size stays near the 116 m / base-size density.
void Game::updateShadowVP() {
    if (bounds.isDefault()) {
        Mat4 lightView = Mat4::lookAt(Vec3(0, 0, -4) + sunDir * 90.0f, Vec3(0, 0, -4), Vec3(0, 1, 0));
        Mat4 lightProj = Mat4::ortho(-58, 58, -58, 58, 1.0f, 220.0f);
        shadowVP = lightProj * lightView;
        if (shadowBaseSize > 0 && shadow.tex && shadow.size != shadowBaseSize) shadow.create(shadowBaseSize);
        if (shadow.size > 0) shadowTexelCm = 11600.0f / shadow.size;
        shadowSpanM = 116.0f;
        return;
    }
    Vec3 c(bounds.cx(), 0, bounds.cz());
    float R = 0.5f * std::sqrt(bounds.width() * bounds.width() + bounds.depth() * bounds.depth());
    float dist = std::max(90.0f, R + 25.0f);
    Mat4 lv = Mat4::lookAt(c + sunDir * dist, c, Vec3(0, 1, 0));
    float lx0 = 1e30f, lx1 = -1e30f, ly0 = 1e30f, ly1 = -1e30f;
    for (int i = 0; i < 8; i++) {
        float x = (i & 1) ? bounds.maxX : bounds.minX, z = (i & 2) ? bounds.maxZ : bounds.minZ, y = (i & 4) ? 14.0f : 0.0f;
        float vx = lv.m[0] * x + lv.m[4] * y + lv.m[8] * z + lv.m[12];
        float vy = lv.m[1] * x + lv.m[5] * y + lv.m[9] * z + lv.m[13];
        lx0 = std::min(lx0, vx); lx1 = std::max(lx1, vx); ly0 = std::min(ly0, vy); ly1 = std::max(ly1, vy);
    }
    const float M = 3.0f;
    lx0 -= M; lx1 += M; ly0 -= M; ly1 += M;
    float span = std::max(lx1 - lx0, ly1 - ly0);
    float ex = 0.5f * (span - (lx1 - lx0)), ey = 0.5f * (span - (ly1 - ly0));   // square footprint: uniform texels
    Mat4 lp = Mat4::ortho(lx0 - ex, lx1 + ex, ly0 - ey, ly1 + ey, 1.0f, dist + R + 30.0f);
    shadowVP = lp * lv;
    if (shadowBaseSize > 0 && shadow.tex) {
        int want = (int)std::ceil(shadowBaseSize * std::max(1.0f, span / 116.0f) / 256.0f) * 256;
        want = std::min(want, shadowBaseSize >= 2048 ? 4096 : 2048);
        if(graphicsVeryLow())want=512;
        if (2.0f * shadowFitRadius < span) want = shadowBaseSize;      // the per-frame camera-fit box (game_render.cpp) needs no growth
        if (want != shadow.size) shadow.create(want);
    }
    if (shadow.size > 0) shadowTexelCm = span * 100.0f / shadow.size;
    shadowSpanM = span;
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
        "..\\assets\\faces.png"
    };
    // The sheet is cut into one padded 256x256 tile per face. Everything outside the face ellipse is filled with the nearest edge colour,
    // so mip-mapping at a distance never averages in the dark card background / red brackets (which turned far faces into dark red blobs).
    const int cols = 5, rows = 4, TILE = 256;
    for (int i = 0; i < (int)(sizeof(candidates)/sizeof(candidates[0])) && !faceSheetOk; i++) {
        std::vector<unsigned char> src;
        int sw = 0, sh = 0;
        if (!loadImagePixels(candidates[i], src, sw, sh) || sw < cols * 16 || sh < rows * 16) continue;
        std::vector<unsigned char> atlas;
        if(!buildEnemyFaceAtlas(src,sw,sh,atlas))continue;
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
    prepareArsenalWorldLods(*this);
}

void Game::buildWeaponMesh(int which) {
    if(which<0||which>=WEAPON_COUNT)return;
    // A render-time ensure must not replace live GL names every frame. The
    // Christmas Santa observer used to do this and orphan an entire gun's
    // buffers on every draw, eventually exhausting system/driver memory.
    for(const auto& part:vmGun[which])if(part.vao)return;
    MeshBuilder b[VMM_COUNT];
    buildWeaponModel(which, b);       // models_weapons.cpp
    Mesh* dst = vmGun[which];
    for (int i = 0; i < VMM_COUNT; i++) dst[i] = b[i].build();
}
