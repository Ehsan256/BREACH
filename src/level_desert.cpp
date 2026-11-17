#include "level_kit.h"
#include "terrain_render.h"
#include "water_surface.h"
#include "vegetation.h"
#include <cmath>

// DESERT OUTPOST - adobe compound under a hard sun: crenellated walls with corner towers, a two-storey fort house with
// roof access, a domed shrine with minaret, market stalls, tents under camo nets, an oasis, a rock plateau with a ramp,
// wrecked military vehicles and sand dunes beyond the walls.

namespace {
struct TerrainMeshScope {
    LevelKit& kit;MeshBuilder* previous;
    TerrainMeshScope(LevelKit& k,MeshBuilder& target,bool enabled):kit(k),previous(k.meshOverride){if(enabled)kit.meshOverride=&target;}
    ~TerrainMeshScope(){kit.meshOverride=previous;}
};
}

void Game::buildLevelDesert() {
    LevelKit k(colliders, lamps, ramps);
    k.rngState = 0xDE5E27u;
    k.desertPalette=getenv("MW4_OLDMATERIALS")==nullptr&&getenv("MW4_OLDPBR")==nullptr&&getenv("MW4_NOPBR")==nullptr;
    // Render-only material review fixture: a one-metre cube, sphere and plane.
    // Ordinary map construction never enters this opt-in capture path.
    if(const char* sample=getenv("MW4_MATERIALCHECK")) {
        int material=clampInt(atoi(sample),0,MAT_COUNT-1);k.desertPalette=false;
        k.plane(material,{0,0,0},14,14,{1,1,1},materialDesc(material).repeatMeters,0);
        k.box(material,{2,.5f,0},{1,1,1},{1,1,1},false,materialDesc(material).repeatMeters);
        k.ellipsoid(material,Mat4::translation({-1.5f,1,0}),{1,1,1},{1,1,1},32,20,0,1,materialDesc(material).repeatMeters);
        k.finish(levelMeshes);return;
    }
    if(const char* treeCheck=getenv("MW4_TREECHECK")) {
        // Opt-in metric stage; ordinary maps do not acquire these trees yet.
        k.desertPalette=false;
        k.plane(MAT_GRASS_DIRT,{0,0,0},150,150,{1,1,1},materialDesc(MAT_GRASS_DIRT).repeatMeters,0);
        const bool dead=strcmp(treeCheck,"dead")==0;
        const bool broadleaf=strcmp(treeCheck,"broadleaf")==0;
        for(unsigned variant=0;variant<2;variant++) {
            unsigned seed=19;while(hashU(seed)%2!=variant)++seed;
            const float height=dead?(variant?5.6f:8.6f):broadleaf?(variant?8.2f:6.6f):(variant?7.8f:9.5f);
            vegetationAdd(dead?VEG_DEAD_TREE:broadleaf?VEG_BROADLEAF:VEG_TREE,{variant?3.f:-3.f,-.015f,0},height,seed);
        }
        k.box(MAT_WHITE,{0,.5f,0},{1,1,1},{.55f,.55f,.55f},false,1);
        logLine("[tree-review] queued=%zu metric-reference=1m",vegetationCount());
        k.finish(levelMeshes);return;
    }

    const Vec3 adobe(0.86f, 0.72f, 0.54f), adobeDark(0.70f, 0.58f, 0.42f), adobeLight(0.94f, 0.82f, 0.64f);
    const Vec3 rockC(0.66f, 0.55f, 0.42f);
    const int cliffMaterial=k.desertPalette?MAT_SANDSTONE:MAT_CONCRETE;

    // ---------------------------------------------------------------- ground
    const bool terrain=terrainUseReplacement();
    {
    // Preserve the exact old bullet surfaces and every map RNG call while the
    // visual ground becomes the layered heightfield. Walkers retain y=0 here.
    TerrainMeshScope originalGround(k,k.retainedStaticPhysics,terrain);
    k.plane(MAT_GROUND, {0, 0, 0}, 150, 150, {0.98f, 0.86f, 0.62f}, 8.0f, 0.0f);
    k.plane(MAT_ASPHALT, {0, 0, -4}, 15, 66, {0.80f, 0.70f, 0.52f}, 5.0f, 0.012f);       // packed dirt road
    for (int i = 0; i < 12; i++) {
        k.plane(MAT_GROUND, {k.rr(-30, 30), 0, k.rr(-30, 30)}, k.rr(2, 5), k.rr(2, 5), {0.86f, 0.72f, 0.5f}, 4.0f, 0.014f);   // darker patches
        k.puddle({k.rr(-28, 28), 0, k.rr(-28, 28)}, k.rr(0.8f, 1.6f), k.rr(0.6f, 1.2f), k.rr(0, 3));
    }
    }
    for (int i = 0; i < 3; i++) k.box(MAT_WHITE, {0, 0.02f, 22.0f - i * 16.0f}, {11.0f, 0.01f, 0.3f}, {1.0f, 0.9f, 0.62f}, false, 1.0f);

    // ---------------------------------------------------------------- perimeter: adobe wall + merlons + corner towers
    {
        const float h = 3.4f, th = 1.0f;
        k.box(MAT_CONCRETE, {0, h * 0.5f, -34.0f}, {70.0f, h, th}, adobe, true, 2.4f);
        k.box(MAT_CONCRETE, {0, h * 0.5f, 34.0f}, {70.0f, h, th}, adobe, true, 2.4f);
        k.box(MAT_CONCRETE, {-34.0f, h * 0.5f, 0}, {th, h, 70.0f}, adobe, true, 2.4f);
        k.box(MAT_CONCRETE, {34.0f, h * 0.5f, 0}, {th, h, 70.0f}, adobe, true, 2.4f);
        for (float t = -32.0f; t <= 32.0f; t += 2.0f) {
            for (int s = -1; s <= 1; s += 2) {
                k.boxM(MAT_CONCRETE, Mat4::translation({t, h + 0.25f, s * 34.0f}), {1.0f, 0.5f, th * 0.7f}, adobeLight, 1.5f);
                k.boxM(MAT_CONCRETE, Mat4::translation({s * 34.0f, h + 0.25f, t}), {th * 0.7f, 0.5f, 1.0f}, adobeLight, 1.5f);
            }
        }
        for (int s = -1; s <= 1; s += 2) {      // buttress pilasters
            for (float t = -28.0f; t < 30.0f; t += 8.0f) {
                k.boxM(MAT_CONCRETE, Mat4::translation({t, h * 0.5f, s * 33.4f}), {0.8f, h, 0.5f}, adobeDark, 1.5f);
                k.boxM(MAT_CONCRETE, Mat4::translation({s * 33.4f, h * 0.5f, t}), {0.5f, h, 0.8f}, adobeDark, 1.5f);
            }
        }
        k.tower({33.0f, 0, 33.0f}, 2.3f, 6.2f, adobe, true);
        k.tower({-33.0f, 0, 33.0f}, 2.3f, 6.2f, adobe, true);
        k.tower({33.0f, 0, -33.0f}, 2.3f, 6.2f, adobe, true);
    }

    // ---------------------------------------------------------------- dunes, mesas and distant outcrops
    {
    MeshBuilder discardedBackground;
    TerrainMeshScope oldBackground(k,discardedBackground,terrain);
    for (int i = 0; i < 12; i++) {
        float a = i / 12.0f * 2.0f * PI + 0.3f;
        float d = 62.0f + k.rr(0, 14);
        k.ellipsoid(MAT_GROUND, Mat4::translation({std::cos(a) * d, -1.5f, std::sin(a) * d}) * Mat4::rotationY(a), {k.rr(18, 28), k.rr(6, 10), k.rr(10, 16)}, {0.98f, 0.84f, 0.6f}, 12, 8, 0.06f, i + 40, 8.0f);
    }
    k.ellipsoid(cliffMaterial, Mat4::translation({-62.0f, 4.0f, -40.0f}), {10.0f, 9.0f, 8.0f}, rockC * 0.9f, 12, 8, 0.12f, 77, 8.0f);
    k.ellipsoid(cliffMaterial, Mat4::translation({64.0f, 3.0f, -30.0f}), {9.0f, 7.0f, 9.0f}, rockC * 0.85f, 12, 8, 0.12f, 78, 8.0f);
    k.box(cliffMaterial, {-20.0f, 7.0f, -78.0f}, {26.0f, 14.0f, 10.0f}, rockC * 0.8f, false, 10.0f);
    k.box(cliffMaterial, {30.0f, 5.0f, -80.0f}, {30.0f, 10.0f, 10.0f}, rockC * 0.75f, false, 10.0f);
    }
    // distant ruined buildings
    for (int i = 0; i < 4; i++) k.rbox(MAT_CONCRETE, Mat4::translation({-48.0f + i * 32.0f, 3.0f, 56.0f}), {10.0f, 6.0f + (i % 2) * 3.0f, 8.0f}, 0.5f, adobeDark, 1, 6.0f);

    // ---------------------------------------------------------------- FORT HOUSE (west): 2 floors, roof by stairs
    {
        const float x0 = -28.0f, x1 = -12.0f, z0 = -20.0f, z1 = -6.0f;
        k.plane(MAT_CONCRETE, {(x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f}, 15.4f, 13.4f, {0.78f, 0.66f, 0.5f}, 3.0f, 0.02f);
        // ground floor walls (3.2 high) with arched doorways and windows
        k.wall(MAT_CONCRETE, true, z1 - 0.3f, x0, x1, 0.6f, 0, 5.8f, adobe, {{-22.0f, -19.6f + 0.0f, 0, 2.5f}, {-17.5f, -15.0f, 0, 2.5f}, {-26.0f, -25.0f, 1.2f, 2.3f}, {-14.5f, -13.5f, 1.2f, 2.3f}, {-20.0f, -18.5f, 3.9f, 5.0f}, {-26.5f, -25.5f, 3.9f, 5.0f}, {-14.5f, -13.5f, 3.9f, 5.0f}}, 2.4f, true, adobeLight);
        k.wall(MAT_CONCRETE, true, z0 + 0.3f, x0, x1, 0.6f, 0, 5.8f, adobe, {{-24.0f, -22.5f, 1.2f, 2.3f}, {-17.0f, -15.5f, 1.2f, 2.3f}, {-21.0f, -19.5f, 3.9f, 5.0f}}, 2.4f, true, adobeLight);
        k.wall(MAT_CONCRETE, false, x0 + 0.3f, z0, z1, 0.6f, 0, 5.8f, adobe, {{-14.5f, -12.0f, 0, 2.5f}, {-18.5f, -17.0f, 1.2f, 2.3f}, {-9.5f, -8.0f, 1.2f, 2.3f}, {-16.5f, -15.0f, 3.9f, 5.0f}}, 2.4f, true, adobeLight);
        k.wall(MAT_CONCRETE, false, x1 - 0.3f, z0, z1, 0.6f, 0, 5.8f, adobe, {{-11.5f, -9.0f, 0, 2.5f}, {-17.0f, -15.5f, 1.2f, 2.3f}, {-17.0f, -15.5f, 3.9f, 5.0f}, {-8.5f, -7.0f, 3.9f, 5.0f}}, 2.4f, true, adobeLight);
        // upper floor slab with stairwell, interior stairs (foot at the east wall, climbing north)
        k.box(MAT_CONCRETE, {-22.8f, 3.05f, -13.0f}, {10.4f, 0.3f, 13.0f}, adobeDark, true);
        k.box(MAT_CONCRETE, {-15.1f, 3.05f, -15.8f}, {5.0f, 0.3f, 7.4f}, adobeDark, true);
        k.stairs(MAT_CONCRETE, {-13.9f, 0, -7.5f}, 3, 1.5f, 3.2f, adobeDark, true);
        // roof + parapet (gap on the west side where the exterior stairs land)
        const float rt = 6.1f, ph = 0.55f;
        k.box(MAT_CONCRETE, {-20.0f, 5.95f, -13.0f}, {16.4f, 0.3f, 14.4f}, adobeDark, true);
        k.box(MAT_CONCRETE, {-20.0f, rt + ph * 0.5f, z0 - 0.1f}, {16.4f, ph, 0.35f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {-20.0f, rt + ph * 0.5f, z1 + 0.1f}, {16.4f, ph, 0.35f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {x1 + 0.2f, rt + ph * 0.5f, -13.0f}, {0.35f, ph, 14.4f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {x0 - 0.2f, rt + ph * 0.5f, -17.2f}, {0.35f, ph, 6.0f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {x0 - 0.2f, rt + ph * 0.5f, -7.4f}, {0.35f, ph, 2.8f}, adobeLight, true, 1.5f);
        // exterior stairs on the west... actually along the south wall, climbing west -> east? place them along the north-south west face
        k.stairs(MAT_CONCRETE, {-29.0f, 0, -20.1f}, 2, 1.5f, rt, adobeDark, true, 0.40f, 0.31f);
        // roof props: water barrels, sandbag nest, antenna
        k.barrelStack({-14.0f, rt, -9.0f}, 2, 0.3f);
        k.sandbagWall({-17.0f, rt, -7.0f}, {-13.0f, rt, -7.0f}, 2);
        k.tankV({-23.0f, rt, -17.5f}, 0.8f, 1.5f, {0.55f, 0.5f, 0.42f}, false);
        k.tube(MAT_METAL, {-14.5f, rt, -18.0f}, {-14.5f, rt + 4.0f, -18.0f}, 0.05f, {0.45f, 0.45f, 0.48f}, false, 6);
        // interior furniture
        k.box(MAT_WOOD, {-26.5f, 0.45f, -18.0f}, {1.8f, 0.9f, 0.8f}, {0.6f, 0.45f, 0.3f}, true, 1.0f);
        k.crate({-16.0f, 0.5f, -18.5f}, 1.0f, 0.3f);
        k.crate({-26.0f, 3.7f, -9.0f}, 1.0f, 0.2f);
        k.box(MAT_WOOD, {-17.0f, 3.2f + 0.45f, -18.5f}, {2.0f, 0.9f, 0.9f}, {0.6f, 0.45f, 0.3f}, true, 1.0f);
        // awning over the south door + hanging rugs (colour accents)
        k.boxM(MAT_SAND, Mat4::translation({-19.8f, 2.9f, z1 + 0.9f}) * Mat4::rotationX(-0.18f), {5.0f, 0.06f, 2.0f}, {0.62f, 0.2f, 0.16f}, 1.0f);
        for (int s = -1; s <= 1; s += 2) k.tube(MAT_WOOD, {-19.8f + s * 2.3f, 0, z1 + 1.8f}, {-19.8f + s * 2.3f, 2.9f, z1 + 1.8f}, 0.07f, {0.45f, 0.32f, 0.2f}, true, 6);
        k.box(MAT_WHITE, {-27.2f, 2.2f, -8.9f}, {0.05f, 1.2f, 0.9f}, {0.7f, 0.2f, 0.15f}, false, 1.0f);
        k.box(MAT_WHITE, {-27.2f, 2.2f, -16.5f}, {0.05f, 1.2f, 0.9f}, {0.15f, 0.35f, 0.6f}, false, 1.0f);
    }

    // ---------------------------------------------------------------- SHRINE (east): domed block, minaret, roof ring
    {
        const float cx = 18.0f, cz = 8.0f;
        k.plane(MAT_CONCRETE, {cx, 0, cz}, 12.0f, 12.0f, {0.8f, 0.7f, 0.54f}, 3.0f, 0.02f);
        k.wall(MAT_CONCRETE, true, cz - 4.75f, cx - 5.0f, cx + 5.0f, 0.5f, 0, 4.5f, adobeLight, {{cx - 1.3f, cx + 1.3f, 0, 2.7f}, {cx - 4.0f, cx - 3.0f, 1.3f, 2.5f}, {cx + 3.0f, cx + 4.0f, 1.3f, 2.5f}}, 2.4f, true, adobe);
        k.wall(MAT_CONCRETE, true, cz + 4.75f, cx - 5.0f, cx + 5.0f, 0.5f, 0, 4.5f, adobeLight, {{cx - 1.3f, cx + 1.3f, 0, 2.7f}}, 2.4f, true, adobe);
        k.wall(MAT_CONCRETE, false, cx - 4.75f, cz - 5.0f, cz + 5.0f, 0.5f, 0, 4.5f, adobeLight, {{cz - 1.3f, cz + 1.3f, 0, 2.7f}, {cz - 4.0f, cz - 3.0f, 1.3f, 2.5f}}, 2.4f, true, adobe);
        k.wall(MAT_CONCRETE, false, cx + 4.75f, cz - 5.0f, cz + 5.0f, 0.5f, 0, 4.5f, adobeLight, {{cz - 1.3f, cz + 1.3f, 0, 2.7f}, {cz + 3.0f, cz + 4.0f, 1.3f, 2.5f}}, 2.4f, true, adobe);
        k.box(MAT_CONCRETE, {cx, 4.65f, cz}, {10.6f, 0.3f, 10.6f}, adobeDark, true);
        // parapet with a gap on the south side for the roof stairs
        float rt = 4.8f;
        k.box(MAT_CONCRETE, {cx, rt + 0.3f, cz - 5.15f}, {10.6f, 0.6f, 0.3f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {cx - 5.15f, rt + 0.3f, cz}, {0.3f, 0.6f, 10.6f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {cx + 5.15f, rt + 0.3f, cz}, {0.3f, 0.6f, 10.6f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {cx - 3.5f, rt + 0.3f, cz + 5.15f}, {3.6f, 0.6f, 0.3f}, adobeLight, true, 1.5f);
        k.box(MAT_CONCRETE, {cx + 3.5f, rt + 0.3f, cz + 5.15f}, {3.6f, 0.6f, 0.3f}, adobeLight, true, 1.5f);
        // dome on a drum
        k.cyl(MAT_CONCRETE, {cx, rt, cz}, 3.3f, 0.7f, adobeLight, true, 18, 2.4f);
        k.lathe(MAT_CONCRETE, Mat4::translation({cx, rt + 0.7f, cz}),
                {LP(3.3f, 0, true), LP(3.3f, 0.2f, true), LP(3.1f, 0.9f), LP(2.5f, 1.8f), LP(1.5f, 2.5f), LP(0.6f, 2.9f), LP(0.2f, 3.1f), LP(0, 3.2f, true)}, 18, {0.92f, 0.86f, 0.74f}, 2.4f);
        k.lathe(MAT_METAL, Mat4::translation({cx, rt + 3.9f, cz}), {LP(0.08f, 0, true), LP(0.08f, 0.8f), LP(0.18f, 0.9f, true), LP(0.0f, 1.1f, true)}, 8, {1.2f, 0.9f, 0.3f}, 1.0f);
        // exterior stairs on the south face (climb west -> east along the wall)
        k.stairs(MAT_CONCRETE, {cx + 6.5f, 0, cz + 6.0f}, 1, 1.6f, rt, adobeDark, true, 0.40f, 0.30f);
        // minaret
        k.tower({cx + 6.8f, 0, cz - 6.2f}, 0.9f, 9.0f, adobeLight, false);
        k.lathe(MAT_CONCRETE, Mat4::translation({cx + 6.8f, 9.0f, cz - 6.2f}), {LP(1.15f, 0, true), LP(1.2f, 0.2f), LP(0.8f, 0.5f), LP(0.4f, 1.3f), LP(0, 1.7f, true)}, 12, adobeLight, 2.0f);
        // arches around the entrance + green tile band
        k.box(MAT_WHITE, {cx, 3.3f, cz + 5.03f}, {10.0f, 0.5f, 0.04f}, {0.1f, 0.5f, 0.35f}, false, 1.0f);
        k.arch({cx, 0, cz - 7.4f}, 0.0f, 2.8f, 3.6f, 0.6f, 0.5f, adobeLight);
    }

    // ---------------------------------------------------------------- ROCK PLATEAU (north-west) with a long ramp
    {
        bool cliff=k.desertPalette&&vegetationUseRocks();
        {
        TerrainMeshScope retainedCliff(k,k.naturePhysics,cliff);
        k.rbox(cliffMaterial, Mat4::translation({-30.0f, 1.2f, -31.0f}), {8.6f, 2.4f, 6.4f}, 0.45f, rockC, 2, 4.0f);
        }
        if(cliff)vegetationAddRock({-30,0,-31},{8.6f,2.4f,6.4f},0,rockC,0xc11ff01u,true);
        k.col.push_back({{-34.3f, 0, -34.2f}, {-25.7f, 2.4f, -27.8f}});
        k.ramp(cliffMaterial, {-22.7f, 0, -31.0f}, {5.9f, 0, 2.6f}, 1, 2.4f, rockC * 1.05f);
        for (int i = 0; i < 4; i++) k.rock({-33.0f + i * 2.0f, 2.2f, -33.6f + (i & 1) * 0.6f}, {1.1f, 0.7f, 0.9f}, rockC * 0.95f, false);
        k.sandbagWall({-26.4f, 2.4f, -29.0f}, {-26.4f, 2.4f, -33.0f}, 2);
        k.rock({-26.0f, 0, -27.0f}, {1.8f, 1.2f, 1.4f}, rockC, true);
        k.rock({-24.0f, 0, -34.2f}, {1.5f, 1.0f, 1.2f}, rockC * 0.9f, false);
        k.dryShrub({-21.0f, 0, -28.5f}, 1.0f);
    }

    // ---------------------------------------------------------------- MARKET stalls
    for (int i = 0; i < 4; i++) {
        float x = -7.0f + i * 4.5f, z = -22.0f;
        Vec3 awn = i % 2 ? Vec3(0.7f, 0.22f, 0.16f) : Vec3(0.18f, 0.35f, 0.55f);
        k.box(MAT_WOOD, {x, 0.5f, z}, {2.4f, 1.0f, 0.9f}, {0.62f, 0.46f, 0.3f}, true, 1.0f);
        for (int s = -1; s <= 1; s += 2) k.cyl(MAT_WOOD, {x + s * 1.1f, 0, z + 0.9f}, 0.05f, 2.4f, {0.5f, 0.38f, 0.26f}, false, 6, 1.0f);
        k.boxM(MAT_SAND, Mat4::translation({x, 2.4f, z + 0.3f}) * Mat4::rotationX(0.18f), {2.8f, 0.05f, 2.1f}, awn, 1.0f);
        k.rbox(MAT_WOOD, Mat4::translation({x - 0.6f, 1.12f, z}), {0.5f, 0.24f, 0.4f}, 0.05f, {0.7f, 0.5f, 0.2f}, 1, 1.0f);
        k.rbox(MAT_WOOD, Mat4::translation({x + 0.5f, 1.1f, z}), {0.45f, 0.2f, 0.4f}, 0.05f, {0.5f, 0.6f, 0.25f}, 1, 1.0f);
    }

    // ---------------------------------------------------------------- tents + camo nets (north-east)
    k.tent({23.0f, 0, -20.0f}, 0.2f, 3.4f, 5.0f, 2.6f, {0.62f, 0.58f, 0.4f});
    k.tent({28.0f, 0, -12.0f}, -0.4f, 3.0f, 4.4f, 2.4f, {0.55f, 0.55f, 0.38f});
    k.tent({17.0f, 0, -26.0f}, 0.0f, 3.2f, 4.6f, 2.5f, {0.6f, 0.56f, 0.4f});
    k.netCanopy({8.0f, 0, -14.0f}, 8.0f, 7.0f, 3.2f, {0.34f, 0.4f, 0.24f});
    k.sandbagRing({8.0f, 0, -14.0f}, 3.1f, 2, PI * 0.5f, 1.8f);
    k.crateStack({8.0f, 0, -14.0f}, 1.1f, 0.3f, 1);
    k.cableSpool({4.5f, 0, -17.0f});

    // ---------------------------------------------------------------- OASIS (south-east): pond, palms, bushes
    {
        const Vec3 oc(24.0f, 0, 24.0f);
        bool water=waterSurfaceUseReplacement();
        {
            TerrainMeshScope retainedWater(k,k.retainedStaticPhysics,water);
            k.cylM(k.desertPalette?MAT_WHITE:MAT_METAL, Mat4::translation({oc.x, 0.02f, oc.z}), 4.4f, 0.015f, {0.12f, 0.36f, 0.42f}, 22, 3.0f, true);
        }
        if(water)waterSurfaceAddDisk({oc.x,.0275f,oc.z},4.4f,1.1f);
        for (int i = 0; i < 10; i++) {
            float a = i * PI * 0.2f + 0.2f;
            k.rock({oc.x + std::cos(a) * 4.7f, 0, oc.z + std::sin(a) * 4.7f}, {k.rr(0.5f, 0.8f), k.rr(0.3f, 0.5f), k.rr(0.5f, 0.8f)}, rockC, false);
        }
        k.palm({oc.x - 5.0f, 0, oc.z - 3.0f}, 7.0f, 0.12f, 0.8f);
        k.palm({oc.x + 5.0f, 0, oc.z - 2.0f}, 8.0f, 0.15f, 2.4f);
        k.palm({oc.x + 1.0f, 0, oc.z + 5.5f}, 6.5f, 0.1f, 4.0f);
        k.palm({oc.x - 3.0f, 0, oc.z + 4.0f}, 7.5f, 0.13f, 5.3f);
        k.bush({oc.x - 6.0f, 0, oc.z + 1.0f}, 1.4f, {0.22f, 0.4f, 0.16f});
        k.bush({oc.x + 6.5f, 0, oc.z + 2.0f}, 1.2f, {0.24f, 0.42f, 0.18f});
        k.bush({oc.x, 0, oc.z - 5.6f}, 1.3f, {0.2f, 0.38f, 0.15f});
        k.palm({-24.0f, 0, 24.0f}, 6.5f, 0.1f, 1.0f);
        k.palm({-27.0f, 0, 20.0f}, 7.5f, 0.12f, 3.0f);
        k.bush({-22.0f, 0, 22.0f}, 1.3f, {0.24f, 0.4f, 0.16f});
    }

    // ---------------------------------------------------------------- WATER TOWER + tanks
    {
        const Vec3 b(-9.0f, 0, 12.0f);
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) k.box(MAT_METAL, {b.x + sx * 1.3f, 2.4f, b.z + sz * 1.3f}, {0.22f, 4.8f, 0.22f}, {0.5f, 0.42f, 0.32f}, true, 1.0f);
        for (int i = 0; i < 2; i++) for (int s = -1; s <= 1; s += 2) {
            k.tube(MAT_METAL, {b.x - 1.3f, 0.8f + i * 1.6f, b.z + s * 1.3f}, {b.x + 1.3f, 2.2f + i * 1.6f, b.z + s * 1.3f}, 0.04f, {0.45f, 0.4f, 0.32f}, false, 6);
            k.tube(MAT_METAL, {b.x + 1.3f, 0.8f + i * 1.6f, b.z + s * 1.3f}, {b.x - 1.3f, 2.2f + i * 1.6f, b.z + s * 1.3f}, 0.04f, {0.45f, 0.4f, 0.32f}, false, 6);
        }
        k.lathe(MAT_METAL, Mat4::translation({b.x, 4.8f, b.z}), {LP(0, 0, true), LP(1.7f, 0, true, 0.6f), LP(1.8f, 0.3f), LP(1.8f, 1.9f), LP(1.5f, 2.5f), LP(0.8f, 2.8f), LP(0, 2.9f, true)}, 18, {0.62f, 0.52f, 0.38f}, 2.0f);
        k.pipeRun({b.x + 1.9f, 0.0f, b.z + 1.5f}, {b.x + 1.9f, 5.0f, b.z + 1.5f}, 0.1f, {0.35f, 0.38f, 0.4f}, 3);
        k.barrelStack({b.x + 3.0f, 0, b.z - 1.0f}, 3, 0.2f);
    }

    // ---------------------------------------------------------------- cover: sandbags, wrecks, crates, barrels
    k.sandbagRing({-6.0f, 0, 6.0f}, 4.5f, 2, 1.2f, 2.2f);
    k.sandbagRing({-16.0f, 0, 22.0f}, 3.8f, 2, 0.0f, 2.0f);
    k.sandbagRing({26.0f, 0, -2.0f}, 3.5f, 2, 3.0f, 2.0f);
    k.sandbagWall({-5.0f, 0, 17.0f}, {-1.0f, 0, 17.0f}, 3);
    k.sandbagWall({4.0f, 0, 20.0f}, {8.0f, 0, 20.0f}, 3);
    k.sandbagWall({-3.0f, 0, -8.0f}, {2.0f, 0, -8.0f}, 3);
    k.car({-3.0f, 0, -2.0f}, 0.4f, {0.42f, 0.44f, 0.3f}, true, 3);
    k.car({5.0f, 0, -29.0f}, -0.3f, {0.36f, 0.4f, 0.28f}, true, 5);
    k.car({-12.0f, 0, 14.0f}, 1.2f, {0.46f, 0.4f, 0.32f}, true, 4);
    k.car({12.0f, 0, 26.0f}, 0.3f, {0.5f, 0.48f, 0.4f}, true, 1);
    k.crateStack({4.0f, 0, 17.0f}, 1.2f, 0.2f, 2); k.crateStack({6.0f, 0, 22.0f}, 1.2f, 0.5f, 1);
    k.crateStack({-10.0f, 0, -3.0f}, 1.2f, 0.3f, 2); k.crateStack({-24.0f, 0, 4.0f}, 1.2f, 0.1f, 1);
    k.crateStack({22.0f, 0, -4.0f}, 1.2f, 0.4f, 1); k.crateStack({-2.0f, 0, -26.0f}, 1.2f, 0.2f, 2);
    k.crateStack({12.0f, 0, 29.0f}, 1.2f, 0.0f, 1);
    k.barrelStack({9.0f, 0, 3.0f}, 3, 0.3f); k.barrelStack({-22.0f, 0, -24.0f}, 3, 0.7f); k.barrelStack({28.0f, 0, 14.0f}, 2, 0.1f);
    k.barrelStack({-6.0f, 0, 28.0f}, 3, 0.5f);
    k.drumLying({14.0f, 0, -4.0f}, 0.7f, {0.5f, 0.3f, 0.18f});
    k.tireStack({-18.0f, 0, 8.0f}, 4); k.tire({2.0f, 0, 8.0f}, 0.4f, true, 0.4f);
    // lone rocks, shrubs, cacti
    for (int i = 0; i < 9; i++) {
        float x = k.rr(-30, 30), z = k.rr(-30, 30);
        if (std::fabs(x) < 8 && z > 18) continue;
        if (i % 3 == 0) k.rock({x, 0, z}, {k.rr(0.7f, 1.3f), k.rr(0.5f, 0.9f), k.rr(0.7f, 1.2f)}, rockC, true);
        else if (i % 3 == 1) k.dryShrub({x, 0, z}, k.rr(0.8f, 1.3f));
        else k.cactus({x, 0, z}, k.rr(1.6f, 2.4f));
    }
    k.cactus({-30.0f, 0, 14.0f}, 2.4f); k.cactus({30.0f, 0, -20.0f}, 2.0f); k.cactus({-31.0f, 0, -2.0f}, 1.8f);
    k.dryShrub({10.0f, 0, 10.0f}, 1.0f); k.dryShrub({-14.0f, 0, 28.0f}, 1.1f); k.dryShrub({30.0f, 0, 3.0f}, 1.0f);

    // ---------------------------------------------------------------- lamps (low masts) + banners
    k.lampPost({-10.0f, 0, 16.0f}, 4.6f, {1.0f, 0.72f, 0.38f});
    k.lampPost({13.0f, 0, -2.0f}, 4.6f, {1.0f, 0.72f, 0.38f});
    k.lampPost({-12.0f, 0, -24.0f}, 4.6f, {1.0f, 0.72f, 0.38f});
    k.lampPost({12.0f, 0, 22.0f}, 4.6f, {1.0f, 0.72f, 0.38f});
    // flag pole near the spawn
    k.tube(MAT_METAL, {2.5f, 0, 21.0f}, {2.5f, 7.0f, 21.0f}, 0.06f, {0.6f, 0.6f, 0.62f}, true, 6);
    k.box(MAT_WHITE, {3.5f, 6.4f, 21.0f}, {2.0f, 1.2f, 0.03f}, {0.75f, 0.18f, 0.14f}, false, 1.0f);

    k.finish(levelMeshes);
    Vec3 es[12];
    for (int i = 0; i < enemySpawnCount; i++) es[i] = enemySpawns[i];
    k.validate("desert", playerSpawn, es, enemySpawnCount);
}
