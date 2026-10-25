#pragma once
// Procedural character + weapon models (smooth, organic shapes). See models.cpp / models_weapons.cpp.
#include "render.h"
#include "math.h"
#include <functional>

struct Enemy;

// Material slots of the soldier model. Each part mesh is split per slot so the renderer can
// give every slot its own colour (EnemyLook) without textures.
enum EnemySlot {
    SL_SKIN = 0, SL_UNI, SL_UNI2, SL_VEST, SL_HELM, SL_BOOT, SL_GEAR, SL_GLOVE, SL_GUN, SL_METAL, SL_COUNT
};
static const int ENEMY_FLASH_ID = 100000;   // muzzle flash blob (drawn with the engine sphere mesh)

struct EnemyLook {
    Vec3 col[SL_COUNT];
    float bulk = 1.0f;
    int pack = 0;
};
EnemyLook enemyLookFor(int faceId, float seed);

// Per-frame animation state update (call once per rendered frame per enemy).
void enemyAnimUpdate(Enemy& e, float dt, float time);

// Emit all parts of a soldier: callback gets (modelMatrix, meshId). meshId >= 0 => enemyDrawMesh(meshId),
// meshId == ENEMY_FLASH_ID => muzzle flash blob. faceFallback adds a built-in modelled face (no face sheet).
void enemyEmitParts(const Enemy& e, float time, bool faceFallback,
                    const std::function<void(const Mat4&, int)>& part);
Mat4 enemyHeadMatrix(const Enemy& e, float time);   // transform for curved face meshes (head-local space)
void enemyDrawMesh(int id);
int enemyMeshSlot(int id);

// Curved face patch wrapped on the head ellipsoid (head-local space), uv = given cell crop of the face sheet.
void buildFacePatch(MeshBuilder& b, float u0, float v0, float u1, float v1);

// Viewmodel pieces. b[] has VMM_COUNT builders (METAL, TAN, BLACK, GLOVE, SLEEVE).
void buildWeaponModel(int which, MeshBuilder* b);
void buildViewHand(MeshBuilder& glove, MeshBuilder& sleeve);   // left hand fist (hole centre at origin, curls around Z) + camo sleeve
void buildViewMag(MeshBuilder& b, int which);    // detachable magazine meshes (reload animation)
void buildViewMagazine(MeshBuilder& b, int which);   // 0 M4 mag, 1 G22 mag, 2 M134 ammo box, 3 M24 rounds clip (each around its seated centre)
void buildViewHandPistol(MeshBuilder& glove, MeshBuilder& sleeve);   // G22 support hand (hole centre at origin)
