#pragma once
// Articulated character and weapon models, including imported humanoid anatomy.
#include "render.h"
#include "math.h"
#include <functional>
#include <vector>

struct Enemy;

// Material slots of the soldier model. Each part mesh is split per slot so the renderer can
// give every slot its own colour (EnemyLook) without textures.
enum EnemySlot {
    SL_SKIN = 0, SL_UNI, SL_UNI2, SL_VEST, SL_HELM, SL_BOOT, SL_GEAR, SL_GLOVE, SL_GUN, SL_METAL,
    SL_ACCENT,      // type markings: medic cross, rusher bandana, heavy / boss lights, spitter sacs, exploder charges (values > 1 glow)
    SL_COUNT
};
static const int ENEMY_FLASH_ID = 100000;   // muzzle flash blob (drawn with the engine sphere mesh)

struct EnemyLook {
    Vec3 col[SL_COUNT];
    float bulk = 1.0f;
    int pack = 0;
};
struct EnemySurface { float roughness, specular; };
EnemySurface enemySurfaceForSlot(int slot);
EnemyLook enemyLookFor(int faceId, float seed);
// Look of a concrete enemy: soldier type colours (heavy / sniper / rusher / medic / boss) and special zombie skins.
EnemyLook enemyLookForEnemy(const Enemy& e);
// Model scale of an enemy by type / zombie kind (the spawners and LAN clients use the same table).
float enemyScaleFor(int type, bool zombie, int zKind);
// World position of the gun muzzle in the current pose (visual tracer / flash origin).
Vec3 enemyMuzzleWorld(const Enemy& e, float time);
float enemyRestSink(const Enemy& e);   // metres the resting corpse pokes under the ground plane (added to Enemy::deathLift on death)
float enemyFootSlideMetric(int type, float speed, float* maxOut = nullptr, int* samplesOut = nullptr);   // D1 headless: mean world speed of a planted ankle (m/s)
float enemyFootSlideMetricZ(int zKind, float speed, float seed, float* maxOut = nullptr, int* samplesOut = nullptr);   // same for a zombie kind
void enemyPoseSignature(const Enemy& e, float time, std::vector<Vec3>& out, std::vector<int>* partIds = nullptr);   // headless: world points of the limb parts (pose continuity / NaN tests)
float enemyAnkleGroundGap(const Enemy& e, float time, float slope);   // headless: lowest ankle above a sloped plane (foot IK test)
void enemyPoseGroundTest();     // MW4_GROUNDTEST=1: logs lowest body point for walk / death poses (floating / sunk check)

// Per-frame animation state update (call once per rendered frame per enemy).
void enemyAnimUpdate(Enemy& e, float dt, float time);
int enemyFaceFor(const Enemy& e);                  // face sheet expression (0..19) from the animation state (shot, alert, aiming, rage ...)

// Emit all parts of a soldier: callback gets (modelMatrix, meshId). meshId >= 0 => enemyDrawMesh(meshId),
// meshId == ENEMY_FLASH_ID => muzzle flash blob. faceFallback adds a built-in modelled face (no face sheet).
void enemyEmitParts(const Enemy& e, float time, bool faceFallback,
                    const std::function<void(const Mat4&, int)>& part);
Mat4 enemyHeadMatrix(const Enemy& e, float time);   // transform for curved face meshes (head-local space)
struct BodyInput bodyInput(const Enemy& e);               // what the operator body graph is fed (body_graph.h)
void enemyDrawMesh(int id);
const Mesh* enemyMeshForId(int id);   // Phase 7 instanced merge; nullptr = fallback draw
int enemyMeshSlot(int id);
bool loadOperatorHead(MeshBuilder& mesh, int operatorId); // CPU import; also usable by headless asset checks
bool loadOperatorUniformLimb(MeshBuilder& mesh, int bodyPart);
GLuint operatorHeadTexture(int operatorId);
GLuint operatorHeadTextureForMesh(int meshId);

// Curved face patch wrapped on the head ellipsoid (head-local space), uv = given cell crop of the face sheet.
void buildFacePatch(MeshBuilder& b, float u0, float v0, float u1, float v1);

// Viewmodel pieces. b[] has VMM_COUNT builders (METAL, TAN, BLACK, GLOVE, SLEEVE).
void buildWeaponModel(int which, MeshBuilder* b);
void buildRailOpticModel(MeshBuilder& mesh,bool magnified,int lod=0);
void buildSignatureWeapon(int weapon, MeshBuilder* b);
void buildSignatureMagazine(MeshBuilder& b, int weapon);
void buildSignatureAction(MeshBuilder& b, int weapon);
void buildSignatureGlass(MeshBuilder& b, int weapon);
Vec3 signatureMagazineSeat(int weapon);
void buildSignatureComplete(int weapon, MeshBuilder* b);
void drawSignatureWorldMesh(int operatorId, int slot);
static const int SIGNATURE_WORLD_ID = 80000;
void buildViewHand(MeshBuilder& glove, MeshBuilder& sleeve);   // left hand fist (hole centre at origin, curls around Z) + camo sleeve
void buildViewMag(MeshBuilder& b, int which);    // detachable magazine meshes (reload animation)
void buildViewMagazine(MeshBuilder& b, int which);   // 0 M4 mag, 1 G22 mag, 2 M134 ammo box, 3 M24 rounds clip (each around its seated centre)
void buildViewHandPistol(MeshBuilder& glove, MeshBuilder& sleeve);   // G22 support hand (hole centre at origin)

// Software-rendered weapon thumbnail (3/4 view, flat key light) for the ARSENAL page and the X quick menu: no GL state, no FBO,
// deterministic, so the headless test can check that every icon is non-empty. rgba = cw*ch*4 straight-alpha bytes (transparent
// background); returns the number of covered pixels.
int renderWeaponIcon(int weapon, int cw, int ch, unsigned char* rgba);
void buildViewHandKatanaR(MeshBuilder& glove, MeshBuilder& sleeve);   // katana guard hand (hole centre at origin, curls around Z)
void buildViewKnife(MeshBuilder* b);   // commando knife + baked right fist (V melee), blade toward -Z, grip toward +Z

// ---- multiplayer operators (count + names in settings.h)
void applySkinLook(EnemyLook& look, int skin);   // apply the operator material palette
