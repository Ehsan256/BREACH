// Procedural soldier model: smooth capsule/loft body parts, a small skeleton with IK arms,
// walk / aim / strafe / hit / death animation, and a curved face patch for the face sheet.
#include "game.h"
#include "models.h"
#include "models_prims.h"
#include "models_hunt.h"
#include "models_juggernaut.h"
#include "dshk.h"
#include "gfx_perf.h"

#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>

using namespace mp;
#include "models_operators.h"

namespace {

enum Part {
    P_PELVIS = 0, P_TORSO, P_HEAD, P_FACEFALL, P_UARM, P_FARM, P_THIGH, P_SHIN, P_BOOT,
    P_FIST, P_RIFLE, P_PACK1, P_PACK2,
    // ---- enemy type variants (enemy_types.cpp decides which are emitted)
    P_SMG, P_SHOTGUN, P_SNIPER, P_MINIGUN, P_MGBARRELS, P_KNIFE,                       // guns / knife (origin = grip, muzzle toward -Z)
    P_PLATES, P_THIGHPLATE, P_SHINPLATE,                                               // heavy / boss / tank armor (torso / thigh / shin space)
    P_HG_HEAVY, P_HG_BOSS, P_HG_SNIPER, P_HG_RUSHER, P_HG_MEDIC,                       // head gear (head space)
    P_BODY_SNIPER, P_BODY_MEDIC, P_BODY_RUSHER, P_BODY_BOSS, P_ZSPIT, P_ZEXPL,         // torso extras
    P_OP_GHOST, P_OP_PRICE, P_OP_SOAP, P_OP_FARAH,
    P_OP_PELVIS, P_OP_TORSO, P_OP_UARM, P_OP_FARM, P_OP_THIGH, P_OP_SHIN, P_OP_BOOT,
    P_WW_ALLIES, P_WW_AXIS, P_WW_PELVIS, P_WW_TORSO, P_WW_UARM, P_WW_FARM, P_WW_THIGH, P_WW_SHIN, P_WW_BOOT,
    P_GUNSHIP_CONTROLLER, P_HUNT_HELMET, P_HUNT_HARNESS,
    P_JUG_HELMET, P_JUG_HARNESS, P_JUG_DAMAGE, P_COUNT
};

const float THIGH = 0.43f, SHIN = 0.415f, ANKLE = 0.085f;
const float UARM = 0.29f, FARM = 0.265f;

Mesh g_parts[P_COUNT][SL_COUNT];
std::vector<Vec3> g_pv[P_COUNT][SL_COUNT];     // CPU copy of the vertices (every 2nd) for the ground-contact self test
bool g_built = false;

void buildEnemyMeshes() {
    mp::g_detail = 1.3f;
    if (g_built) return;
    g_built = true;
    MeshBuilder mb[P_COUNT][SL_COUNT];
    const Vec3 W(1, 1, 1);
    const Vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);

    // ---------------------------------------------------------------- torso (origin = waist, +Y up, v = +Z back)
    {
        auto& U = mb[P_TORSO][SL_UNI];
        extrudeAxis(U, Vec3(0, 0, 0), Y, X, Z, {
            Sec(-0.03f, .176f, .118f, 0, 0, 2.4f, 0.8f), Sec(0.04f, .188f, .126f, 0, 0, 2.4f, 0.85f),
            Sec(0.17f, .212f, .140f, 0, 0, 2.5f), Sec(0.30f, .238f, .150f, 0, 0, 2.6f),
            Sec(0.385f, .226f, .134f, 0, 0, 2.6f), Sec(0.43f, .15f, .105f), Sec(0.465f, .085f, .078f),
            Sec(0.50f, .066f, .066f)}, 24, W, 0.3f, true, true);
        // shoulder caps
        for (int sgn = -1; sgn <= 1; sgn += 2)
            ellipsoid(U, T(sgn * 0.245f, 0.40f, 0), Vec3(0.080f, 0.082f, 0.080f), W, 16, 10);
        // vest / plate carrier
        auto& V = mb[P_TORSO][SL_VEST];
        extrudeAxis(V, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.025f, .198f, .142f, 0, 0, 3.0f, 0.8f), Sec(0.07f, .214f, .156f, 0, 0, 3.0f),
            Sec(0.20f, .236f, .168f, 0, 0, 3.0f), Sec(0.32f, .252f, .172f, 0, 0, 3.0f),
            Sec(0.385f, .232f, .152f, 0, 0, 3.0f), Sec(0.41f, .19f, .128f, 0, 0, 3.0f, 0.9f)}, 28, W, 0.3f, true, true);
        pillow(V, T(0, 0.24f, -0.178f), Vec3(0.27f, 0.30f, 0.045f), W, 0.016f, 4.0f);
        pillow(V, T(0, 0.23f, 0.176f), Vec3(0.28f, 0.31f, 0.045f), W, 0.016f, 4.0f);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            float x = sgn * 1.0f;
            tube(V, {Vec3(x * 0.09f, 0.30f, -0.16f), Vec3(x * 0.125f, 0.415f, -0.10f), Vec3(x * 0.15f, 0.445f, 0.0f),
                     Vec3(x * 0.13f, 0.40f, 0.12f), Vec3(x * 0.09f, 0.30f, 0.17f)},
                 {0.022f, 0.02f, 0.02f, 0.02f, 0.022f}, W, 8);
        }
        auto& G = mb[P_TORSO][SL_GEAR];
        for (int i = -1; i <= 1; i++)
            pillow(G, T(i * 0.085f, 0.095f, -0.205f), Vec3(0.072f, 0.115f, 0.05f), W, 0.014f, 4.0f);
        pillow(G, T(-0.15f, 0.30f, -0.200f), Vec3(0.055f, 0.085f, 0.04f), W, 0.012f, 4.0f);
        pillow(G, T(0.15f, 0.30f, -0.200f), Vec3(0.06f, 0.06f, 0.035f), W, 0.012f, 4.0f);
        pillow(G, T(0, 0.015f, 0.168f), Vec3(0.20f, 0.05f, 0.04f), W, 0.01f, 4.0f);
        // neck
        capsule(mb[P_TORSO][SL_SKIN], Vec3(0, 0.40f, 0.0f), Vec3(0, 0.525f, -0.006f), 0.056f, 0.052f, W, 14);
    }
    // ---------------------------------------------------------------- pelvis (origin = hip joints, v = +Z back)
    {
        auto& U = mb[P_PELVIS][SL_UNI2];
        extrudeAxis(U, Vec3(0, 0, 0), Y, X, Z, {
            Sec(-0.16f, .13f, .105f, 0, 0, 2.4f, 0.75f), Sec(-0.09f, .18f, .125f, 0, 0, 2.4f, 0.85f),
            Sec(-0.01f, .196f, .134f, 0, 0, 2.5f), Sec(0.045f, .192f, .13f, 0, 0, 2.5f)}, 24, W, 0.3f, true, true);
        auto& G = mb[P_PELVIS][SL_GEAR];
        extrudeAxis(G, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.0f, .202f, .139f, 0, 0, 2.5f), Sec(0.052f, .202f, .139f, 0, 0, 2.5f)}, 24, W, 0.3f, true, true);
        pillow(G, T(0.205f, -0.06f, -0.02f), Vec3(0.05f, 0.17f, 0.11f), W, 0.014f, 4.0f);   // holster
        pillow(G, T(-0.205f, -0.015f, 0.0f), Vec3(0.05f, 0.10f, 0.12f), W, 0.014f, 4.0f);   // pouch
        pillow(mb[P_PELVIS][SL_METAL], T(0, 0.026f, -0.141f), Vec3(0.05f, 0.036f, 0.014f), W, 0.006f, 4.0f);
    }
    // ---------------------------------------------------------------- legs
    {
        capsule(mb[P_THIGH][SL_UNI2], Vec3(0, 0, 0), Vec3(0, -THIGH, 0), 0.104f, 0.076f, W, 16, 0.04f, 1.0f, 1.0f, Vec3(0, 0, 1));
        pillow(mb[P_THIGH][SL_UNI2], T(0, -0.19f, -0.07f), Vec3(0.085f, 0.11f, 0.04f), W, 0.012f, 4.0f);
        capsule(mb[P_SHIN][SL_UNI2], Vec3(0, 0, 0), Vec3(0, -SHIN, 0), 0.079f, 0.058f, W, 16, 0.03f, 1.0f, 1.0f, Vec3(0, 0, 1));
        pillow(mb[P_SHIN][SL_GEAR], T(0, -0.005f, -0.062f), Vec3(0.08f, 0.095f, 0.04f), W, 0.014f, 3.6f);
        // boot: origin = ankle, toe toward -Z
        auto& B = mb[P_BOOT][SL_BOOT];
        extrudeAxis(B, Vec3(0, 0, 0), Y, X, Z, {
            Sec(-0.03f, .062f, .070f, 0, 0.004f, 2.2f), Sec(0.04f, .058f, .060f, 0, 0.0f, 2.2f),
            Sec(0.12f, .056f, .056f), Sec(0.17f, .054f, .053f)}, 16, W, 0.3f, true, true);
        extrude(B, Mat4(), {
            Sec(0.118f, .010f, .010f, 0, -0.045f), Sec(0.102f, .036f, .040f, 0, -0.042f, 2.4f), Sec(0.07f, .052f, .050f, 0, -0.040f, 2.4f),
            Sec(0.0f, .058f, .046f, 0, -0.044f, 2.4f), Sec(-0.08f, .060f, .040f, 0, -0.046f, 2.4f),
            Sec(-0.16f, .052f, .033f, 0, -0.051f, 2.4f), Sec(-0.205f, .034f, .022f, 0, -0.057f, 2.4f),
            Sec(-0.218f, .008f, .008f, 0, -0.060f)}, 16, W, 0.3f, false, false);
        pillow(mb[P_BOOT][SL_GEAR], T(0, -0.081f, -0.045f), Vec3(0.118f, 0.026f, 0.34f), W, 0.012f, 3.0f);
    }
    // ---------------------------------------------------------------- arms (origin = joint, hangs along -Y, Z = elbow bulge)
    {
        capsule(mb[P_UARM][SL_UNI], Vec3(0, 0, 0), Vec3(0, -UARM, 0), 0.071f, 0.056f, W, 14, 0.05f, 1.0f, 1.0f, Vec3(0, 0, 1));
        capsule(mb[P_FARM][SL_UNI], Vec3(0, 0, 0), Vec3(0, -FARM, 0), 0.059f, 0.043f, W, 14, 0.03f, 1.0f, 1.0f, Vec3(0, 0, 1));
        ellipsoid(mb[P_FARM][SL_GEAR], T(0, 0.0f, 0.040f), Vec3(0.040f, 0.042f, 0.032f), W, 12, 8);
    }
    // ---------------------------------------------------------------- fist (origin = wrist, hangs along -Y, curl axis = X)
    {
        auto& G = mb[P_FIST][SL_GLOVE];
        capsule(G, Vec3(0, 0.012f, 0), Vec3(0, -0.03f, 0), 0.040f, 0.039f, W, 14);
        ellipsoid(G, T(0, -0.045f, 0.014f), Vec3(0.044f, 0.040f, 0.030f), W, 14, 9);
        for (int i = 0; i < 4; i++) {
            float x = -0.0315f + i * 0.021f;
            tube(G, {Vec3(x, -0.052f, 0.030f), Vec3(x, -0.088f, 0.034f), Vec3(x, -0.108f, 0.008f),
                     Vec3(x, -0.094f, -0.026f), Vec3(x, -0.064f, -0.031f)},
                 {0.0108f, 0.0105f, 0.0100f, 0.0095f, 0.0088f}, W, 8);
        }
        tube(G, {Vec3(0.040f, -0.040f, 0.022f), Vec3(0.036f, -0.070f, -0.022f), Vec3(0.012f, -0.078f, -0.040f)},
             {0.0135f, 0.0125f, 0.0105f}, W, 8);
    }
    // ---------------------------------------------------------------- rifle (origin = pistol grip centre, muzzle toward -Z)
    {
        auto& GN = mb[P_RIFLE][SL_GUN];
        auto& GR = mb[P_RIFLE][SL_GEAR];
        auto& MT = mb[P_RIFLE][SL_METAL];
        pillow(GN, T(0, 0.002f, -0.09f), Vec3(0.040f, 0.085f, 0.26f), W, 0.010f, 4.0f);                      // lower receiver
        pillow(GN, T(0, 0.058f, -0.11f), Vec3(0.042f, 0.052f, 0.30f), W, 0.012f, 4.0f);                      // upper receiver
        pillow(MT, T(0, 0.089f, -0.14f), Vec3(0.022f, 0.012f, 0.26f), W, 0.004f, 4.0f);                      // rail
        pillow(GR, T(0, -0.060f, 0.012f) * RX(-0.30f), Vec3(0.032f, 0.115f, 0.040f), W, 0.012f, 3.6f);      // grip
        pillow(GR, T(0, -0.078f, -0.118f) * RX(-0.12f), Vec3(0.030f, 0.15f, 0.050f), W, 0.010f, 3.6f);       // magazine
        cyl(GR, T(0, 0.036f, 0) , 0.10f, 0.22f, 0.017f, W, 14, 0.004f);                                      // buffer tube
        pillow(GR, T(0, 0.004f, 0.215f), Vec3(0.040f, 0.085f, 0.14f), W, 0.012f, 3.4f);                      // stock
        pillow(GR, T(0, 0.004f, 0.292f), Vec3(0.036f, 0.098f, 0.022f), W, 0.008f, 3.4f);                     // butt pad
        cyl(GN, T(0, 0.040f, 0), -0.17f, -0.44f, 0.033f, W, 16, 0.006f);                                     // handguard
        cyl(MT, T(0, 0.040f, 0), -0.44f, -0.64f, 0.0105f, W, 10);                                             // barrel
        cyl(GR, T(0, 0.040f, 0), -0.62f, -0.69f, 0.0165f, W, 12, 0.003f);                                    // muzzle brake
        pillow(GR, T(0, 0.110f, -0.15f), Vec3(0.030f, 0.036f, 0.07f), W, 0.008f, 4.0f);                      // red dot
        pillow(GR, T(0, 0.078f, -0.435f), Vec3(0.012f, 0.040f, 0.014f), W, 0.004f, 4.0f);                    // front sight
    }
    // ---------------------------------------------------------------- backpacks (torso space)
    {
        auto& V = mb[P_PACK1][SL_VEST];
        pillow(V, T(0, 0.20f, 0.245f), Vec3(0.30f, 0.34f, 0.15f), W, 0.04f, 3.2f);
        pillow(mb[P_PACK1][SL_GEAR], T(0, 0.12f, 0.325f), Vec3(0.20f, 0.14f, 0.05f), W, 0.02f, 3.6f);
        tube(mb[P_PACK1][SL_GEAR], {Vec3(0.12f, 0.36f, 0.24f), Vec3(0.15f, 0.72f, 0.25f)}, {0.007f, 0.004f}, W, 6);
        auto& V2 = mb[P_PACK2][SL_VEST];
        pillow(V2, T(0, 0.25f, 0.29f), Vec3(0.35f, 0.48f, 0.21f), W, 0.05f, 3.0f);
        pillow(mb[P_PACK2][SL_GEAR], T(0, 0.10f, 0.40f), Vec3(0.26f, 0.20f, 0.06f), W, 0.025f, 3.4f);
        cyl(mb[P_PACK2][SL_UNI2], basisZ(Vec3(-0.17f, 0.52f, 0.30f), Vec3(1, 0, 0)), 0.0f, 0.34f, 0.075f, W, 16, 0.012f);
    }
    // ---------------------------------------------------------------- head (origin = neck top; head centre at y=+0.20)
    {
        ellipsoid(mb[P_HEAD][SL_SKIN], T(0, 0.19f, -0.012f), Vec3(0.155f, 0.19f, 0.17f), W, 20, 12);
        ellipsoid(mb[P_HEAD][SL_SKIN], T(0, 0.075f, -0.058f), Vec3(0.115f, 0.095f, 0.105f), W, 16, 9);
        auto& H = mb[P_HEAD][SL_HELM];
        extrudeAxis(H, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.275f, .184f, .200f, 0, 0.025f, 2.0f, 0.8f), Sec(0.31f, .198f, .212f, 0, 0.022f, 2.0f),
            Sec(0.35f, .202f, .218f, 0, 0.019f, 2.0f), Sec(0.36f, .186f, .202f, 0, 0.014f, 2.0f),
            Sec(0.415f, .140f, .150f, 0, 0.010f), Sec(0.445f, .080f, .088f, 0, 0.009f),
            Sec(0.458f, .035f, .040f, 0, 0.008f), Sec(0.462f, .0012f, .0012f, 0, 0.008f)}, 28, W, 0.3f, false, false);
        auto& G = mb[P_HEAD][SL_GEAR];
        extrudeAxis(G, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.275f, .190f, .206f, 0, 0.025f), Sec(0.300f, .202f, .218f, 0, 0.023f)}, 28, W, 0.3f, true, true);
        for (int sgn = -1; sgn <= 1; sgn += 2)
            pillow(G, T(sgn * 0.192f, 0.13f, 0.0f), Vec3(0.062f, 0.125f, 0.125f), W, 0.02f, 3.0f);
        pillow(G, T(0, 0.20f, 0.236f), Vec3(0.15f, 0.085f, 0.04f), W, 0.014f, 3.6f);
        tube(G, {Vec3(-0.20f, 0.10f, -0.02f), Vec3(-0.18f, 0.06f, -0.13f), Vec3(-0.085f, 0.04f, -0.195f)}, {0.0055f, 0.0055f, 0.0055f}, W, 6);
        ellipsoid(G, T(-0.082f, 0.04f, -0.2f), Vec3(0.014f, 0.012f, 0.012f), W, 8, 6);
        // fallback face (only used when no face sheet is available)
        auto& F = mb[P_FACEFALL][SL_GEAR];
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            ellipsoid(F, T(sgn * 0.066f, 0.20f, -0.158f), Vec3(0.024f, 0.018f, 0.014f), W, 10, 6);
            pillow(mb[P_FACEFALL][SL_HELM], T(sgn * 0.066f, 0.235f, -0.162f), Vec3(0.075f, 0.016f, 0.022f), W, 0.006f, 3.0f);
        }
        pillow(F, T(0, 0.105f, -0.168f), Vec3(0.075f, 0.012f, 0.014f), W, 0.004f, 3.0f);
        ellipsoid(mb[P_FACEFALL][SL_SKIN], T(0, 0.15f, -0.176f), Vec3(0.022f, 0.032f, 0.030f), W, 10, 7);
    }

    // ================================================================ enemy type variants
    // ---------------------------------------------------------------- SMG (medic): short body, straight mag, folded stock, red dot
    {
        auto& GN = mb[P_SMG][SL_GUN];
        auto& GR = mb[P_SMG][SL_GEAR];
        auto& MT = mb[P_SMG][SL_METAL];
        pillow(GN, T(0, 0.012f, -0.08f), Vec3(0.040f, 0.082f, 0.30f), W, 0.010f, 4.0f);
        cyl(GN, T(0, 0.036f, 0), -0.23f, -0.40f, 0.022f, W, 14, 0.004f);
        cyl(MT, T(0, 0.036f, 0), -0.40f, -0.47f, 0.0105f, W, 10);
        pillow(MT, T(0, 0.088f, -0.08f), Vec3(0.020f, 0.010f, 0.24f), W, 0.004f, 4.0f);
        pillow(GR, T(0, -0.060f, 0.012f) * RX(-0.30f), Vec3(0.032f, 0.115f, 0.040f), W, 0.012f, 3.6f);
        pillow(GR, T(0, -0.105f, -0.075f) * RX(-0.04f), Vec3(0.030f, 0.20f, 0.045f), W, 0.010f, 3.6f);
        pillow(GR, T(0, -0.045f, -0.23f), Vec3(0.030f, 0.085f, 0.034f), W, 0.010f, 3.6f);
        pillow(GR, T(0, 0.022f, 0.15f), Vec3(0.030f, 0.050f, 0.18f), W, 0.008f, 3.6f);
        pillow(GR, T(0, 0.108f, -0.10f), Vec3(0.028f, 0.034f, 0.06f), W, 0.008f, 4.0f);
    }
    // ---------------------------------------------------------------- pump shotgun (boss): long barrel, tube magazine, forend
    {
        auto& GN = mb[P_SHOTGUN][SL_GUN];
        auto& GR = mb[P_SHOTGUN][SL_GEAR];
        auto& MT = mb[P_SHOTGUN][SL_METAL];
        pillow(GN, T(0, 0.010f, -0.09f), Vec3(0.046f, 0.095f, 0.28f), W, 0.010f, 4.0f);
        cyl(MT, T(0, 0.046f, 0), -0.22f, -0.82f, 0.0215f, W, 14, 0.003f);
        cyl(MT, T(0, 0.004f, 0), -0.22f, -0.72f, 0.0185f, W, 12, 0.003f);
        cyl(GR, T(0, -0.012f, 0), -0.33f, -0.56f, 0.034f, W, 14, 0.006f);
        pillow(GR, T(0, 0.0f, 0.22f) * RX(0.08f), Vec3(0.040f, 0.095f, 0.28f), W, 0.012f, 3.4f);
        pillow(GR, T(0, -0.060f, 0.012f) * RX(-0.30f), Vec3(0.032f, 0.115f, 0.040f), W, 0.012f, 3.6f);
        pillow(GR, T(0, 0.080f, -0.78f), Vec3(0.010f, 0.022f, 0.010f), W, 0.003f, 4.0f);
        pillow(MT, T(0, 0.070f, -0.10f), Vec3(0.014f, 0.012f, 0.20f), W, 0.004f, 4.0f);
    }
    // ---------------------------------------------------------------- sniper rifle: long barrel, big scope, bipod, laser module
    {
        auto& GN = mb[P_SNIPER][SL_GUN];
        auto& GR = mb[P_SNIPER][SL_GEAR];
        auto& MT = mb[P_SNIPER][SL_METAL];
        auto& AC = mb[P_SNIPER][SL_ACCENT];
        pillow(GN, T(0, 0.015f, -0.10f), Vec3(0.042f, 0.095f, 0.34f), W, 0.010f, 4.0f);
        cyl(MT, T(0, 0.040f, 0), -0.27f, -1.00f, 0.0135f, W, 12, 0.002f);
        cyl(GR, T(0, 0.040f, 0), -0.95f, -1.05f, 0.0205f, W, 12, 0.004f);
        cyl(GN, T(0, 0.036f, 0), -0.27f, -0.62f, 0.027f, W, 14, 0.004f);
        pillow(GR, T(0, 0.0f, 0.24f) * RX(0.06f), Vec3(0.040f, 0.110f, 0.30f), W, 0.012f, 3.4f);
        pillow(GR, T(0, 0.066f, 0.22f), Vec3(0.034f, 0.030f, 0.20f), W, 0.008f, 3.4f);
        pillow(GR, T(0, -0.060f, 0.012f) * RX(-0.30f), Vec3(0.032f, 0.115f, 0.040f), W, 0.012f, 3.6f);
        pillow(GR, T(0, -0.060f, -0.12f), Vec3(0.030f, 0.08f, 0.06f), W, 0.010f, 3.6f);
        cyl(GN, T(0, 0.128f, 0), -0.34f, 0.02f, 0.030f, W, 14, 0.004f);               // scope tube
        cyl(GN, T(0, 0.128f, 0), -0.46f, -0.34f, 0.040f, W, 14, 0.005f);              // objective bell
        cyl(GN, T(0, 0.128f, 0), 0.02f, 0.10f, 0.036f, W, 14, 0.005f);                // eyepiece
        pillow(GR, T(0, 0.092f, -0.05f), Vec3(0.020f, 0.040f, 0.04f), W, 0.006f, 4.0f);
        pillow(GR, T(0, 0.092f, -0.24f), Vec3(0.020f, 0.040f, 0.04f), W, 0.006f, 4.0f);
        pillow(AC, T(0, 0.0f, -0.30f), Vec3(0.026f, 0.026f, 0.06f), W, 0.006f, 3.0f); // laser emitter
        for (int sgn = -1; sgn <= 1; sgn += 2)                                          // folded bipod
            tube(MT, {Vec3(sgn * 0.02f, 0.01f, -0.58f), Vec3(sgn * 0.05f, -0.07f, -0.64f), Vec3(sgn * 0.06f, -0.14f, -0.70f)},
                 {0.006f, 0.006f, 0.005f}, W, 6);
    }
    // ---------------------------------------------------------------- minigun (heavy): housing, handle, belt feed. Barrels spin as their own part.
    {
        auto& GN = mb[P_MINIGUN][SL_GUN];
        auto& GR = mb[P_MINIGUN][SL_GEAR];
        auto& MT = mb[P_MINIGUN][SL_METAL];
        pillow(GN, T(0, 0.020f, 0.0f), Vec3(0.12f, 0.15f, 0.22f), W, 0.020f, 3.2f);
        cyl(GN, T(0, 0.030f, 0), -0.12f, -0.50f, 0.070f, W, 18, 0.010f);
        cyl(MT, T(0, 0.030f, 0), -0.50f, -0.56f, 0.066f, W, 18, 0.004f);
        pillow(GR, T(0, 0.125f, -0.20f), Vec3(0.030f, 0.040f, 0.16f), W, 0.010f, 3.6f);
        pillow(GR, T(0, 0.085f, -0.14f), Vec3(0.025f, 0.05f, 0.02f), W, 0.006f, 4.0f);
        pillow(GR, T(0, 0.085f, -0.26f), Vec3(0.025f, 0.05f, 0.02f), W, 0.006f, 4.0f);
        pillow(GR, T(0, -0.060f, 0.012f) * RX(-0.30f), Vec3(0.032f, 0.115f, 0.040f), W, 0.012f, 3.6f);
        pillow(GR, T(0, -0.065f, -0.30f), Vec3(0.034f, 0.11f, 0.04f), W, 0.010f, 3.6f);
        tube(GR, {Vec3(-0.07f, 0.0f, 0.02f), Vec3(-0.14f, -0.18f, 0.08f), Vec3(-0.17f, -0.40f, 0.12f)}, {0.020f, 0.020f, 0.020f}, W, 8);
        pillow(GR, T(-0.19f, -0.50f, 0.13f), Vec3(0.15f, 0.20f, 0.12f), W, 0.015f, 3.4f);
        auto& B = mb[P_MGBARRELS][SL_METAL];            // rotating barrel cluster, axis = local Z through the origin
        for (int i = 0; i < 6; i++) {
            float a = i * (PI * 2.0f / 6.0f);
            cyl(B, T(0.040f * std::cos(a), 0.040f * std::sin(a), 0), -0.56f, -1.02f, 0.0125f, W, 8, 0.002f);
        }
        cyl(B, Mat4(), -0.60f, -0.64f, 0.055f, W, 12, 0.003f);
        cyl(B, Mat4(), -0.80f, -0.83f, 0.055f, W, 12, 0.003f);
        cyl(B, Mat4(), -0.98f, -1.02f, 0.057f, W, 12, 0.003f);
    }
    // ---------------------------------------------------------------- combat knife (rusher): handle axis = local Y like a pistol grip, blade toward -Z
    {
        auto& MT = mb[P_KNIFE][SL_METAL];
        auto& GR = mb[P_KNIFE][SL_GEAR];
        extrudeAxis(MT, Vec3(0, 0.05f, -0.02f), Vec3(0, 0, -1), X, Y, {
            Sec(0.0f, .0045f, .020f, 0, 0), Sec(0.12f, .0045f, .021f, 0, 0.002f), Sec(0.20f, .0035f, .017f, 0, 0.006f),
            Sec(0.255f, .0015f, .006f, 0, 0.012f), Sec(0.27f, .0004f, .0008f, 0, 0.016f)}, 8, W, 0.3f, true, true);
        cyl(GR, T(0, -0.02f, 0) * RX(PI * 0.5f), -0.065f, 0.065f, 0.0165f, W, 10, 0.004f);
        pillow(MT, T(0, 0.047f, -0.01f), Vec3(0.050f, 0.012f, 0.035f), W, 0.004f, 3.6f);
        pillow(GR, T(0, -0.085f, 0.0f), Vec3(0.036f, 0.016f, 0.036f), W, 0.005f, 3.6f);
    }

    // ---------------------------------------------------------------- heavy armor (torso / thigh / shin space): also boss and tank
    {
        auto& V = mb[P_PLATES][SL_VEST];
        auto& MT = mb[P_PLATES][SL_METAL];
        auto& AC = mb[P_PLATES][SL_ACCENT];
        auto& G = mb[P_PLATES][SL_GEAR];
        pillow(V, T(0, 0.27f, -0.212f), Vec3(0.34f, 0.31f, 0.060f), W, 0.025f, 3.2f);
        pillow(V, T(0, 0.28f, 0.212f), Vec3(0.34f, 0.33f, 0.060f), W, 0.025f, 3.2f);
        pillow(V, T(0, 0.055f, -0.192f), Vec3(0.30f, 0.12f, 0.050f), W, 0.020f, 3.2f);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            ellipsoid(V, T(sgn * 0.300f, 0.430f, 0.0f), Vec3(0.118f, 0.082f, 0.135f), W, 16, 10);
            pillow(MT, T(sgn * 0.330f, 0.385f, 0.0f), Vec3(0.040f, 0.090f, 0.20f), W, 0.010f, 3.4f);
            pillow(G, T(sgn * 0.17f, 0.0f, -0.145f), Vec3(0.10f, 0.12f, 0.07f), W, 0.014f, 3.6f);
        }
        ellipsoid(V, T(0, 0.455f, 0.02f), Vec3(0.17f, 0.050f, 0.145f), W, 16, 8);
        pillow(AC, T(0, 0.335f, -0.246f), Vec3(0.21f, 0.022f, 0.012f), W, 0.005f, 4.0f);
        pillow(AC, T(0, 0.215f, -0.246f), Vec3(0.21f, 0.014f, 0.012f), W, 0.004f, 4.0f);
        auto& TV = mb[P_THIGHPLATE][SL_VEST];
        pillow(TV, T(0, -0.205f, -0.084f), Vec3(0.135f, 0.27f, 0.042f), W, 0.016f, 3.4f);
        pillow(TV, T(0.075f, -0.19f, 0.0f), Vec3(0.03f, 0.22f, 0.12f), W, 0.010f, 3.4f);
        auto& SV = mb[P_SHINPLATE][SL_VEST];
        pillow(SV, T(0, 0.005f, -0.078f), Vec3(0.125f, 0.115f, 0.060f), W, 0.020f, 3.2f);
        pillow(SV, T(0, -0.20f, -0.070f), Vec3(0.110f, 0.24f, 0.040f), W, 0.014f, 3.4f);
    }
    // ---------------------------------------------------------------- head gear
    {
        auto& V = mb[P_HG_HEAVY][SL_VEST];
        auto& AC = mb[P_HG_HEAVY][SL_ACCENT];
        for (int sgn = -1; sgn <= 1; sgn += 2) pillow(V, T(sgn * 0.218f, 0.135f, -0.02f), Vec3(0.036f, 0.16f, 0.19f), W, 0.012f, 3.4f);
        pillow(V, T(0, 0.475f, -0.02f), Vec3(0.06f, 0.040f, 0.34f), W, 0.012f, 3.4f);
        pillow(V, T(0, 0.19f, 0.245f), Vec3(0.30f, 0.21f, 0.050f), W, 0.016f, 3.2f);
        pillow(AC, T(0, 0.492f, -0.16f), Vec3(0.04f, 0.016f, 0.05f), W, 0.004f, 4.0f);

        auto& MH = mb[P_HG_BOSS][SL_METAL];
        auto& VB = mb[P_HG_BOSS][SL_VEST];
        auto& AB = mb[P_HG_BOSS][SL_ACCENT];
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            tube(MH, {Vec3(sgn * 0.17f, 0.36f, -0.02f), Vec3(sgn * 0.29f, 0.46f, -0.04f), Vec3(sgn * 0.33f, 0.62f, -0.10f), Vec3(sgn * 0.30f, 0.76f, -0.16f)},
                 {0.034f, 0.030f, 0.020f, 0.004f}, W, 8);
            pillow(VB, T(sgn * 0.218f, 0.135f, -0.02f), Vec3(0.040f, 0.17f, 0.20f), W, 0.012f, 3.4f);
        }
        pillow(VB, T(0, 0.19f, 0.25f), Vec3(0.32f, 0.23f, 0.055f), W, 0.016f, 3.2f);
        pillow(AB, T(0, 0.50f, -0.10f), Vec3(0.06f, 0.014f, 0.12f), W, 0.004f, 4.0f);   // glowing crest

        auto& H = mb[P_HG_SNIPER][SL_HELM];
        extrudeAxis(H, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.300f, .205f, .220f, 0, 0.018f, 2.0f, 0.8f), Sec(0.335f, .27f, .285f, 0, 0.012f), Sec(0.350f, .275f, .290f, 0, 0.012f),
            Sec(0.365f, .205f, .220f, 0, 0.016f), Sec(0.420f, .195f, .210f, 0, 0.016f), Sec(0.455f, .150f, .165f, 0, 0.014f),
            Sec(0.470f, .005f, .005f, 0, 0.014f)}, 24, W, 0.3f, false, false);
        auto& SC = mb[P_HG_SNIPER][SL_UNI2];
        std::vector<Vec3> ring;
        std::vector<float> rr;
        for (int i = 0; i <= 12; i++) { float a = i * (PI * 2.0f / 12.0f); ring.push_back(Vec3(0.088f * std::sin(a), -0.045f, 0.082f * std::cos(a) + 0.01f)); rr.push_back(0.034f); }
        tube(SC, ring, rr, W, 8);
        tube(SC, {Vec3(0.05f, -0.05f, -0.07f), Vec3(0.10f, -0.20f, -0.10f), Vec3(0.12f, -0.38f, -0.09f)}, {0.03f, 0.028f, 0.012f}, W, 6);

        auto& AR = mb[P_HG_RUSHER][SL_ACCENT];
        auto& HR = mb[P_HG_RUSHER][SL_GLOVE];
        std::vector<Vec3> band;
        std::vector<float> br;
        for (int i = 0; i <= 18; i++) { float a = i * (PI * 2.0f / 18.0f); band.push_back(Vec3(0.236f * std::sin(a), 0.315f, 0.240f * std::cos(a) - 0.004f)); br.push_back(0.021f); }
        tube(AR, band, br, W, 8);
        tube(AR, {Vec3(0.0f, 0.315f, 0.245f), Vec3(0.05f, 0.24f, 0.32f), Vec3(0.09f, 0.12f, 0.34f)}, {0.022f, 0.020f, 0.006f}, W, 6);
        tube(AR, {Vec3(0.0f, 0.315f, 0.245f), Vec3(-0.04f, 0.22f, 0.33f), Vec3(-0.07f, 0.09f, 0.35f)}, {0.022f, 0.020f, 0.006f}, W, 6);
        ellipsoid(HR, T(0, 0.375f, 0.010f), Vec3(0.176f, 0.105f, 0.185f), W, 16, 8);

        auto& AM = mb[P_HG_MEDIC][SL_ACCENT];
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            pillow(AM, T(sgn * 0.2125f, 0.275f, -0.01f), Vec3(0.012f, 0.078f, 0.024f), W, 0.003f, 4.0f);
            pillow(AM, T(sgn * 0.2125f, 0.275f, -0.01f), Vec3(0.012f, 0.024f, 0.078f), W, 0.003f, 4.0f);
        }
        pillow(AM, T(0, 0.462f, -0.02f), Vec3(0.078f, 0.012f, 0.024f), W, 0.003f, 4.0f);
        pillow(AM, T(0, 0.462f, -0.02f), Vec3(0.024f, 0.012f, 0.078f), W, 0.003f, 4.0f);
    }
    // ---------------------------------------------------------------- torso extras
    {
        auto& U2 = mb[P_BODY_SNIPER][SL_UNI2];
        auto& HL = mb[P_BODY_SNIPER][SL_HELM];
        pillow(U2, T(0, 0.28f, 0.205f), Vec3(0.36f, 0.34f, 0.035f), W, 0.014f, 3.0f);
        for (int i = 0; i < 12; i++) {
            float fx = -0.26f + 0.52f * (float)i / 11.0f;
            float z0 = (i % 3 - 1) * 0.07f + 0.02f;
            auto& dst = (i & 1) ? U2 : HL;
            tube(dst, {Vec3(fx, 0.45f, z0), Vec3(fx * 1.08f, 0.31f, z0 + 0.03f), Vec3(fx * 1.14f, 0.15f - 0.03f * (i % 4), z0 + 0.05f)},
                 {0.016f, 0.015f, 0.004f}, W, 6);
        }
        ellipsoid(HL, T(-0.20f, 0.46f, 0.0f), Vec3(0.09f, 0.04f, 0.11f), W, 10, 6);

        auto& AM = mb[P_BODY_MEDIC][SL_ACCENT];
        pillow(AM, T(0, 0.275f, -0.2155f), Vec3(0.150f, 0.046f, 0.014f), W, 0.004f, 4.0f);
        pillow(AM, T(0, 0.275f, -0.2155f), Vec3(0.046f, 0.150f, 0.014f), W, 0.004f, 4.0f);
        pillow(AM, T(0, 0.255f, 0.4045f), Vec3(0.160f, 0.050f, 0.014f), W, 0.004f, 4.0f);
        pillow(AM, T(0, 0.255f, 0.4045f), Vec3(0.050f, 0.160f, 0.014f), W, 0.004f, 4.0f);
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            pillow(AM, T(sgn * 0.3115f, 0.33f, 0.0f), Vec3(0.014f, 0.040f, 0.12f), W, 0.004f, 4.0f);        // arm band
        }

        auto& GR = mb[P_BODY_RUSHER][SL_GEAR];
        auto& MT = mb[P_BODY_RUSHER][SL_METAL];
        tube(GR, {Vec3(0.14f, 0.42f, -0.03f), Vec3(0.15f, 0.40f, -0.17f), Vec3(0.02f, 0.26f, -0.205f), Vec3(-0.13f, 0.11f, -0.185f), Vec3(-0.20f, 0.04f, -0.06f)},
             {0.020f, 0.020f, 0.020f, 0.020f, 0.020f}, W, 8);
        for (int i = 0; i < 6; i++) {
            float f = 0.12f + 0.14f * i;
            pillow(MT, T(0.14f - 0.34f * f, 0.40f - 0.34f * f * 1.1f, -0.185f - 0.02f * std::sin(f * 3.14f)), Vec3(0.022f, 0.042f, 0.022f), W, 0.004f, 3.6f);
        }
        pillow(GR, T(0, 0.0f, -0.17f), Vec3(0.08f, 0.05f, 0.03f), W, 0.008f, 3.6f);

        auto& MB = mb[P_BODY_BOSS][SL_METAL];
        auto& AB = mb[P_BODY_BOSS][SL_ACCENT];
        for (int sgn = -1; sgn <= 1; sgn += 2)
            tube(MB, {Vec3(sgn * 0.33f, 0.47f, 0.0f), Vec3(sgn * 0.39f, 0.62f, 0.0f), Vec3(sgn * 0.41f, 0.84f, -0.04f)}, {0.045f, 0.032f, 0.004f}, W, 8);
        for (int i = 0; i < 3; i++)
            tube(MB, {Vec3(0, 0.40f - 0.12f * i, 0.24f), Vec3(0, 0.46f - 0.12f * i, 0.34f)}, {0.03f, 0.004f}, W, 6);
        ellipsoid(AB, T(0, 0.25f, 0.27f), Vec3(0.085f, 0.11f, 0.05f), W, 12, 8);       // reactor glow on the back
        pillow(AB, T(0, 0.275f, -0.246f), Vec3(0.07f, 0.07f, 0.012f), W, 0.004f, 3.0f);   // chest core

        auto& AS = mb[P_ZSPIT][SL_ACCENT];
        for (int sgn = -1; sgn <= 1; sgn += 2) {
            ellipsoid(AS, T(sgn * 0.14f, 0.50f, -0.04f), Vec3(0.070f, 0.060f, 0.070f), W, 10, 7);
            ellipsoid(AS, T(sgn * 0.23f, 0.12f, -0.12f), Vec3(0.055f, 0.070f, 0.055f), W, 10, 7);
        }
        ellipsoid(AS, T(0, 0.24f, -0.16f), Vec3(0.10f, 0.12f, 0.06f), W, 12, 8);
        ellipsoid(AS, T(0, 0.30f, 0.17f), Vec3(0.12f, 0.14f, 0.07f), W, 12, 8);

        auto& SK = mb[P_ZEXPL][SL_SKIN];
        auto& GX = mb[P_ZEXPL][SL_GEAR];
        auto& AX = mb[P_ZEXPL][SL_ACCENT];
        ellipsoid(SK, T(0, 0.10f, -0.07f), Vec3(0.27f, 0.25f, 0.23f), W, 18, 10);
        for (int i = -1; i <= 1; i++) {
            pillow(GX, T(i * 0.11f, 0.30f, -0.215f), Vec3(0.085f, 0.13f, 0.05f), W, 0.010f, 3.6f);
            pillow(AX, T(i * 0.11f, 0.35f, -0.246f), Vec3(0.030f, 0.018f, 0.012f), W, 0.003f, 4.0f);
        }
        tube(GX, {Vec3(-0.25f, 0.34f, -0.05f), Vec3(-0.1f, 0.26f, -0.225f), Vec3(0.1f, 0.26f, -0.225f), Vec3(0.25f, 0.34f, -0.05f)},
             {0.012f, 0.012f, 0.012f, 0.012f}, W, 6);
        ellipsoid(AX, T(0, 0.12f, -0.285f), Vec3(0.065f, 0.065f, 0.035f), W, 12, 8);
    }

    for (int op = 0; op < SKIN_COUNT; op++) {
        buildOperatorHead(mb[P_OP_GHOST + op], op);
        if (!loadOperatorHead(mb[P_OP_GHOST + op][SL_SKIN], op))
            ellipsoid(mb[P_OP_GHOST + op][SL_SKIN], T(0,.21f,0), Vec3(.135f,.18f,.15f), W,32,24);
    }
    // Reuse the existing CC0 anatomical head for humanoid NPCs; the supplied
    // expression atlas is projected onto its actual nose, cheeks, eyes and lips.
    mb[P_HEAD][SL_SKIN]=mb[P_OP_SOAP][SL_SKIN];
    for (int part = 0; part < 7; part++) buildOperatorBody(mb[P_OP_PELVIS + part], part);
    for(int team=0;team<2;team++)buildWorldWarHead(mb[P_WW_ALLIES+team],team);
    for(int part=0;part<7;part++)buildWorldWarBody(mb[P_WW_PELVIS+part],part);
    buildGunshipController(mb[P_GUNSHIP_CONTROLLER][SL_ACCENT]);
    buildHuntHelmet(mb[P_HUNT_HELMET]);
    buildHuntHarness(mb[P_HUNT_HARNESS]);
    buildJuggernautHelmet(mb[P_JUG_HELMET]);
    buildJuggernautHarness(mb[P_JUG_HARNESS]);
    buildJuggernautDamage(mb[P_JUG_DAMAGE]);

    for (int p = 0; p < P_COUNT; p++)
        for (int s = 0; s < SL_COUNT; s++)
            if (!mb[p][s].indices.empty()) {
                g_parts[p][s] = mb[p][s].build();
                for (size_t k = 0; k < mb[p][s].vertices.size(); k += 2) g_pv[p][s].push_back(mb[p][s].vertices[k].pos);
            }
    mp::g_detail = 1.0f;
    {
        int mult[P_COUNT] = {1, 1, 1, 0, 2, 2, 2, 2, 2, 2, 1, 0, 0};   // (type variants are not counted)
        int tris = 0, draws = 0;
        for (int p = 0; p < P_COUNT; p++)
            for (int s = 0; s < SL_COUNT; s++) {
                tris += (int)(mb[p][s].indices.size() / 3) * mult[p];
                if (!mb[p][s].indices.empty()) draws += mult[p];
            }
        logLine("Soldier model: ~%d triangles, %d draw calls per enemy", tris, draws);
    }
}

// ------------------------------------------------------------------ looks
struct LookDef { Vec3 uni, uni2, vest, helm, boot; };
const LookDef LOOKS[8] = {
    {Vec3(0.26f, 0.29f, 0.19f), Vec3(0.20f, 0.23f, 0.15f), Vec3(0.13f, 0.14f, 0.12f), Vec3(0.17f, 0.18f, 0.15f), Vec3(0.07f, 0.06f, 0.05f)},
    {Vec3(0.46f, 0.40f, 0.27f), Vec3(0.40f, 0.34f, 0.23f), Vec3(0.30f, 0.27f, 0.20f), Vec3(0.36f, 0.32f, 0.24f), Vec3(0.20f, 0.14f, 0.09f)},
    {Vec3(0.30f, 0.32f, 0.35f), Vec3(0.20f, 0.22f, 0.25f), Vec3(0.08f, 0.085f, 0.09f), Vec3(0.17f, 0.18f, 0.19f), Vec3(0.06f, 0.06f, 0.065f)},
    {Vec3(0.10f, 0.115f, 0.16f), Vec3(0.07f, 0.08f, 0.11f), Vec3(0.05f, 0.055f, 0.06f), Vec3(0.10f, 0.11f, 0.12f), Vec3(0.05f, 0.05f, 0.055f)},
    {Vec3(0.26f, 0.24f, 0.15f), Vec3(0.20f, 0.19f, 0.12f), Vec3(0.20f, 0.20f, 0.14f), Vec3(0.22f, 0.21f, 0.15f), Vec3(0.12f, 0.09f, 0.06f)},
    {Vec3(0.34f, 0.17f, 0.15f), Vec3(0.17f, 0.15f, 0.14f), Vec3(0.07f, 0.07f, 0.07f), Vec3(0.12f, 0.12f, 0.12f), Vec3(0.06f, 0.05f, 0.05f)},
    {Vec3(0.20f, 0.30f, 0.30f), Vec3(0.14f, 0.20f, 0.21f), Vec3(0.10f, 0.13f, 0.13f), Vec3(0.15f, 0.20f, 0.20f), Vec3(0.07f, 0.07f, 0.07f)},
    {Vec3(0.36f, 0.35f, 0.30f), Vec3(0.28f, 0.27f, 0.23f), Vec3(0.16f, 0.17f, 0.15f), Vec3(0.22f, 0.22f, 0.19f), Vec3(0.10f, 0.09f, 0.08f)}
};

// ------------------------------------------------------------------ debug pose override (MW4_POSE=walk|aim|low|hit|strafe|back|death|death1|death2)
struct DebugPose { int mode = -1; float t = 0.6f; bool init = false; };
DebugPose& dbg() {
    static DebugPose d;
    if (!d.init) {
        d.init = true;
        const char* p = getenv("MW4_POSE");
        if (p) {
            static const char* names[] = {"walk", "aim", "low", "hit", "strafe", "back", "death", "death1", "death2", "run", "attack", "rise", "crouch", "reload"};
            for (int i = 0; i < 14; i++) if (!strcmp(p, names[i])) d.mode = i;
        }
        const char* t = getenv("MW4_POSE_T");
        if (t) d.t = (float)atof(t);
    }
    return d;
}

struct Ctl {
    bool dead = false;
    float t = 0;          // death time
    float amp = 0, phase = 0, dirA = 0, lean = 0, leanF = 0, aim = 0, kick = 0, hit = 0;
    float time = 0, seed = 0, roll = 0;
    int dk = 0;
    float flash = 0;
    Vec3 pos;
    float yaw = 0;
    // hit reaction / locomotion extras
    float hitAmt = 0, hitBx = 0, hitBz = 0;   // flinch amount and local push direction (x right, z back)
    float headSnap = 0, limp = 0, alert = 0;
    float dLift = 0, dTilt = 0, sink = 0;
    // enemy type
    int type = 0, zk = -1;
    bool zombie = false;
    float S = 1.0f, swingT = 0, spin = 0;
    float slope = 0, crouch = 0, reload = -1.0f;   // ground slope (rise/run), soldier crouch 0..1, reload progress 0..1 (-1 = none)
    float thr = -1.0f;   /* soldier grenade throw progress 0..1 (-1 none; enemy_grenade.cpp) */
    float reach = 0, hdY = 0, hdP = 0, spY = 0, swP = -1.0f, rise = 1.0f;   // spring-smoothed zombie arm raise, head / spine lag, melee swing progress (-1 = none), rise-from-ground 0..1
};

Ctl makeCtl(const Enemy& e, float time) {
    Ctl c;
    c.dead = !e.alive;
    c.t = e.deathTime;
    c.amp = e.animSpd; c.phase = e.animPhase; c.dirA = e.animDir;
    c.lean = e.animLean; c.leanF = e.animLeanF; c.aim = e.animAim; c.kick = e.animKick; c.hit = e.animHitS;
    c.time = time; c.seed = e.seed; c.roll = e.deathRoll;
    if (e.deathKind >= 0) {
        c.dk = e.deathKind % 3;
    } else {
        c.dk = ((int)(e.seed * 5.3f + e.deathRoll * 11.0f + 7.0f)) % 3;
        if (c.dk < 0) c.dk = -c.dk;
    }
    c.hitAmt = e.flinch; c.hitBx = std::sin(e.flinchDir); c.hitBz = std::cos(e.flinchDir);
    c.headSnap = e.animSnapS;
    c.limp = clampf(e.legHitT * 2.2f, 0.0f, 1.0f);
    c.alert = clampf(e.alertT / 0.34f, 0.0f, 1.0f);
    c.dLift = e.deathLift; c.dTilt = e.deathTilt;
    if (e.alive == false) {            // corpses are cleared after 10 s so late-wave hordes never leave a pile
        const float s0 = 5.0f, s1 = 9.5f;                    // every corpse sinks from 5 s and is gone at 10 s (game_ai.cpp)
        if (e.deathTime > s0) c.sink = smoothstepf(s0, s1, e.deathTime) * 0.95f;
    }
    if(e.rescuePose>0) {c.dead=true;c.t=e.rescuePose*.8f;c.sink=0;c.dk=0;c.roll=.35f;c.amp=0;}
    c.flash = e.muzzleFlash;
    c.type = e.type; c.zombie = e.zombie; c.zk = e.zombie ? e.zKind : -1;
    c.S = e.scale > 0.05f ? e.scale : 1.0f;
    if (e.zombie && (e.zKind == ZK_EXPLODER || e.zKind == ZK_VOLATILE)) c.S *= 1.0f + 0.30f * clampf(e.swell, 0.0f, 1.0f);   // swells before the blast
    c.swingT = e.swingT; c.spin = e.spinT;
    c.slope = e.animSlope; c.crouch = e.animCrouch; c.reload = e.animReloadT > 0.0f ? clampf(1.0f - e.animReloadT / 1.5f, 0.0f, 1.0f) : -1.0f;
    c.thr = (e.animThrowT > 0.0f && !e.zombie) ? clampf(1.0f - e.animThrowT / 0.95f, 0.0f, 1.0f) : -1.0f;
    c.reach = e.animReach; c.hdY = e.animHdY; c.hdP = e.animHdP; c.spY = e.animSpY;
    c.swP = (e.swingT > 0.0f && e.animSwMax > 0.01f) ? clampf(1.0f - e.swingT / e.animSwMax, 0.0f, 1.0f) : -1.0f;
    if (e.zombie && e.alive && (!e.passive || e.reaction > 90.0f) && e.animAge < 1.1f) c.rise = clampf(e.animAge / 1.1f, 0.0f, 1.0f);
    c.pos = e.pos; c.yaw = e.yaw;
    c.pos.y -= c.sink;
    if (c.rise < 1.0f) { float u = 1.0f - c.rise; c.pos.y -= u * u * (3.0f - 2.0f * u) * 0.95f * c.S; }   // zombie claws out of the ground
    DebugPose& d = dbg();
    if (d.mode >= 0) {
        c.dead = false;
        switch (d.mode) {
            case 0: c.amp = 0.8f; c.phase = time * 6.0f + e.seed * 2.0f; c.aim = 0.0f; c.reach = 0.9f; break;   // walk
            case 9: c.amp = 1.0f; c.phase = time * 8.0f + e.seed * 2.0f; c.aim = 1.0f; c.reach = 0.9f; break;   // run + aim
            case 1: c.amp = 0.0f; c.aim = 1.0f; break;
            case 2: c.amp = 0.0f; c.aim = 0.0f; break;
            case 3: c.amp = 0.0f; c.aim = 1.0f; c.hit = d.t; c.hitAmt = 1.0f; c.hitBz = 1.0f; break;
            case 4: c.amp = 0.7f; c.phase = time * 6.0f; c.dirA = 1.5f; c.lean = 0.14f; c.aim = 1.0f; break;
            case 5: c.amp = 0.7f; c.phase = time * 6.0f; c.dirA = 3.14f; c.aim = 1.0f; c.leanF = -0.1f; break;
            case 10: c.amp = 0.0f; c.aim = 1.0f; c.reach = 0.9f; c.swP = clampf(d.t, 0.0f, 1.0f); break;   // zombie melee frame at progress t
            case 11: c.amp = 0.0f; c.rise = clampf(d.t, 0.0f, 1.0f); c.reach = 0.9f; if (c.rise < 1.0f) { float u = 1.0f - c.rise; c.pos.y -= u * u * (3.0f - 2.0f * u) * 0.95f * c.S; } break;
            case 12: c.amp = 0.0f; c.aim = 1.0f; c.crouch = 1.0f; break;
            case 13: c.amp = 0.0f; c.aim = 1.0f; c.reload = clampf(d.t, 0.0f, 1.0f); break;
            default: c.dead = true; c.t = d.t; c.dk = d.mode - 6; break;
        }
    }
    return c;
}

Mat4 scaleM(float x, float y, float z) { return Mat4::scaling(Vec3(x, y, z)); }

struct Fn { const std::function<void(const Mat4&, int)>* cb; };
bool g_armDbg = false;

float ease(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// 2-bone IK. Returns elbow E and (clamped) wrist W; pp = unit bulge direction of the elbow.
void solveArm(const Vec3& S, const Vec3& target, float L1, float L2, const Vec3& pole, Vec3& E, Vec3& W, Vec3& pp) {
    Vec3 dv = target - S;
    float d = length(dv);
    Vec3 dir = d > 1e-5f ? dv / d : Vec3(0, -1, 0);
    d = clampf(d, std::fabs(L1 - L2) + 0.02f, (L1 + L2) * 0.995f);
    W = S + dir * d;
    float a = (L1 * L1 - L2 * L2 + d * d) / (2.0f * d);
    float h = std::sqrt(std::max(L1 * L1 - a * a, 0.0f));
    Vec3 p = pole - dir * dot(pole, dir);
    if (length2(p) < 1e-6f) p = Vec3(0, 0, 1) - dir * dir.z;
    pp = normalize(p);
    E = S + dir * a + pp * h;
}

struct GunDef {
    int part = 0;
    Vec3 lgrip;                    // support hand position in the gun frame
    bool lcurlY = false;           // support hand wraps a vertical foregrip (else the barrel axis)
    float flashY = 0, flashZ = 0, flashS = 1.0f;   // muzzle position in the gun frame, flash size factor
    Vec3 aimOff, lowOff;           // held-pose offsets (minigun rides lower)
    bool knife = false;
};
// gun held by each enemy type (grip frame: origin = pistol grip, muzzle toward -Z)
GunDef gunFor(int type, bool zombie) {
    GunDef g;
    g.part = P_RIFLE; g.lgrip = Vec3(-0.002f, 0.032f, -0.305f); g.lcurlY = false; g.flashY = 0.040f; g.flashZ = -0.74f;
    if (zombie) return g;
    switch (type) {
    case ET_HEAVY:
        g.part = P_MINIGUN; g.lgrip = Vec3(0.0f, -0.065f, -0.30f); g.lcurlY = true; g.flashY = 0.030f; g.flashZ = -1.07f; g.flashS = 1.6f;
        g.aimOff = Vec3(-0.05f, -0.11f, 0.0f); g.lowOff = Vec3(0.0f, -0.06f, 0.0f);
        break;
    case ET_SNIPER:
        g.part = P_SNIPER; g.lgrip = Vec3(0.0f, 0.036f, -0.42f); g.lcurlY = false; g.flashY = 0.040f; g.flashZ = -1.10f; g.flashS = 1.2f;
        break;
    case ET_MEDIC:
        g.part = P_SMG; g.lgrip = Vec3(0.0f, -0.045f, -0.23f); g.lcurlY = true; g.flashY = 0.036f; g.flashZ = -0.52f; g.flashS = 0.8f;
        break;
    case ET_RUSHER:
        g.part = P_KNIFE; g.knife = true; g.flashZ = -0.3f;
        break;
    case ET_BOSS:
        g.part = P_SHOTGUN; g.lgrip = Vec3(0.0f, -0.012f, -0.45f); g.lcurlY = false; g.flashY = 0.046f; g.flashZ = -0.88f; g.flashS = 1.7f;
        break;
    default: break;
    }
    return g;
}

void poseEmit(const Enemy& e, float time, bool faceFallback, const std::function<void(const Mat4&, int)>* cb,
              Mat4* headOut, Vec3* muzzleOut = nullptr) {
    buildEnemyMeshes();
    Ctl c = makeCtl(e, time);
    EnemyLook L = enemyLookForEnemy(e);
    // The Hunter's fitted armor uses the covered operator head. Personal hats
    // and scarves must not poke through its ballistic helmet and cheek plates.
    const int op = (e.huntHunter||e.juggernautArmor) ? 0 : e.operatorId;
    const bool mountedDshk=e.alive&&e.operatorWeapon==PVP_DSHK_WEAPON;
    if(mountedDshk){c.flash=0;c.reload=c.thr=-1;}
    float sgnRoll = c.roll < 0 ? -1.0f : 1.0f;
    const float SC = c.S;                                   // model scale (heavy / boss / tank / exploder swell)
    const float seated = clampf(e.gunshipSit,0,1)*(c.dead?1.0f-ease(c.t/.70f):1.0f);
    if(e.raceSeat>=0)c.amp=0;
    if(seated>0) {c.amp*=1-seated;c.aim*=1-seated;c.flash=0;c.reload=c.thr=-1;}
    GunDef gd = gunFor(c.type, c.zombie);
    int held = e.operatorWeapon >= 0 ? e.operatorWeapon : signatureWeapon(op);
    bool signature = op >= 0 && op < SKIN_COUNT && operatorCanUseWeapon(held,op) && isSignatureWeapon(held);
    const bool playerWeapon=op>=0&&op<SKIN_COUNT&&held>=0&&held<WEAPON_COUNT;
    WorldWeaponPose wp;
    if(playerWeapon) {
        wp=worldWeaponPose(held,e.presentation);signature=false;
        gd.knife=held==W_KATANA;gd.lcurlY=false;gd.lgrip=wp.left;
        gd.flashY=wp.muzzle.y;gd.flashZ=wp.muzzle.z;
        c.reload=-1;
    }
    float signatureScale=held==W_SANDSTORM?.78f:.90f;
    if(signature) {
        gd.knife=false; gd.lcurlY=false;
        gd.lgrip=Vec3(0,.115f,held==W_SANDSTORM?-.475f:(held==W_BASTION?-.385f:-.295f));
        if(held==W_THUNDER) gd.lgrip=Vec3(0,.025f,-.395f);
        gd.flashY=.125f;
        gd.flashZ=held==W_SANDSTORM?-1.35f:(held==W_BASTION?-.95f:(held==W_THUNDER?-.70f:-.888f));
        gd.lgrip=gd.lgrip*signatureScale; gd.flashY*=signatureScale; gd.flashZ*=signatureScale;
    }
    const bool plates = e.huntHunter || e.juggernautArmor || (!c.zombie && (c.type == ET_HEAVY || c.type == ET_BOSS)) || (c.zombie && c.zk == ZK_TANK);
    // knife swing progress 0..1 (rusher melee), -1 = not swinging
    const float knifeSw = (gd.knife && c.swingT > 0.0f && !c.dead) ? 1.0f - clampf(c.swingT / 0.50f, 0.0f, 1.0f) : -1.0f;

    // ---- zombie body language: per kind table + per body personality from the seed (arm heights, head tilt, shuffle side)
    //                          reach hand  splay swing hunch sway  headDrop lurch
    struct ZPose { float reach, hand, splay, swing, hunch, sway, headDrop, lurch; };
    static const ZPose ZP[ZK_COUNT] = {
        {0.90f, 0.00f, 0.15f, 0.07f, 0.24f, 1.0f, 0.30f, 0.060f},   // shambler: arms out in front, hunched, head lolling
        {0.30f, 0.00f, 0.10f, 0.34f, 0.40f, 0.8f, 0.10f, 0.030f},   // runner: arms pump, torso dives forward
        {0.55f, -0.04f, 0.38f, 0.12f, 0.26f, 1.7f, 0.18f, 0.050f}, // brute: wide heavy arms, big sway
        {0.50f, 0.10f, 0.05f, 0.05f, 0.30f, 0.9f, 0.34f, 0.040f},  // spitter: hands to the chest, neck craned
        {0.35f, -0.06f, 0.45f, 0.08f, 0.12f, 1.4f, 0.10f, 0.030f}, // tank: arms hang wide
        {0.75f, 0.05f, 0.10f, 0.14f, 0.18f, 1.0f, 0.15f, 0.080f},  // exploder: frantic, jerky
        {0.00f, 0.00f, 0.20f, 0.00f, 0.00f, 1.0f, 0.00f, 0.000f},  // crawler: own pose
        {0.60f, 0.00f, 0.42f, 0.10f, 0.20f, 1.5f, 0.22f, 0.050f},  // host: bulky, arms open
        {0.45f, 0.00f, 0.12f, 0.30f, 0.34f, 0.9f, 0.14f, 0.070f},  // volatile
        {0.95f, 0.04f, 0.20f, 0.05f, 0.18f, 1.0f, 0.20f, 0.040f},  // anchor: reaches
        {0.65f, 0.00f, 0.15f, 0.12f, 0.22f, 1.0f, 0.22f, 0.050f}}; // teleporter
    const ZPose& zp = ZP[c.zombie ? clampInt(c.zk, 0, ZK_COUNT - 1) : 0];
    const bool zb = c.zombie && !c.dead;
    const bool crawl = zb && c.zk == ZK_CRAWLER;
    float zr0 = 0.5f, zr1 = 0.5f, zr2 = 0.5f, zr3 = 0.5f;
    if (c.zombie) {
        unsigned zh = hashU((unsigned)(c.seed * 997.0f) + 12345u);
        zr0 = (zh & 255) / 255.0f; zr1 = ((zh >> 8) & 255) / 255.0f; zr2 = ((zh >> 16) & 255) / 255.0f; zr3 = ((zh >> 24) & 255) / 255.0f;
    }
    const float riseU = c.rise < 1.0f ? 1.0f - c.rise : 0.0f;       // 1 at the start of the rise, 0 when upright

    auto emit = [&](const Mat4& m, int part, int skipSlots = 0) {
        if (!cb) return;
        Mat4 model = m;
        if (!c.zombie) {
            // All soldiers use the anatomical uniform meshes; operators also keep their tailored proportions.
            if (op >= 0 && op < SKIN_COUNT && (part == P_TORSO || part == P_PELVIS))
                model = m * scaleM(op == 3 ? .79f : .88f, 1, .87f);
            if (op >= 0 && op < SKIN_COUNT && (part == P_UARM || part == P_FARM || part == P_THIGH || part == P_SHIN))
                model = m * scaleM(op == 3 ? .82f : .92f, 1, .92f);
            switch(part) {
            case P_PELVIS: part=P_OP_PELVIS; break;
            case P_TORSO: part=P_OP_TORSO; break;
            case P_UARM: part=P_OP_UARM; break;
            case P_FARM: part=P_OP_FARM; break;
            case P_THIGH: part=P_OP_THIGH; break;
            case P_SHIN: part=P_OP_SHIN; break;
            case P_BOOT: part=P_OP_BOOT; break;
            default: break;
            }
        }
        if(e.worldWarFaction>=0&&part>=P_OP_PELVIS&&part<=P_OP_BOOT){if(part==P_OP_TORSO)model=m;part=P_WW_PELVIS+part-P_OP_PELVIS;}
        for (int s = 0; s < SL_COUNT; s++)
            if ((g_parts[part][s].indexCount || !g_pv[part][s].empty()) && !(skipSlots & (1 << s))) (*cb)(model, part * SL_COUNT + s);   // (headless: no GL index buffers, the CPU vertex copy stands in so the pose tests can run)
    };

    // ---------------- root (death: pivot about the feet)
    Mat4 rootBase = T(c.pos) * RY(c.yaw);
    if (e.launch.roll != 0.0f || e.launch.pitch != 0.0f)     // RPG launch tumble about the body centre (rpg.h)
        rootBase = T(c.pos + Vec3(0, 0.9f, 0)) * RY(c.yaw) * RZ(e.launch.roll) * RX(e.launch.pitch) * T(0, -0.9f, 0);
    Mat4 deathXf;
    float tD = c.t;
    float deathK = 0.0f;
    if (c.dead) {
        // Brief loss of support, accelerated fall, then a damped ground impact.
        // The terminal pose is still measured by enemyRestSink for each model.
        float u = clampf((tD - 0.045f) / 0.735f, 0.0f, 1.0f);
        // the body comes to rest along the ground it lands on: dTilt > 0 = head end higher (ramp / stairs), dLift raises it clear of steps
        float thMax = PI * 0.5f - c.dTilt;
        float th = thMax * ease(u * u);
        if (tD > 0.78f) th += 0.045f * std::exp(-11.0f * (tD - 0.78f)) * std::sin((tD - 0.78f) * 25.0f);
        deathK = u;
        float lift = 0.0f;
        float slide = 0.0f;
        float gl = c.dLift * ease(u);
        if (c.dk == 0) {            // knocked backwards
            slide = 0.28f * ease(u);
            lift = 0.20f * std::sin(th) + gl;
            deathXf = T(0, lift, slide) * RX(th) * RZ(0.12f * c.roll);
        } else if (c.dk == 1) {     // crumples forward onto the face
            slide = -0.20f * ease(u);
            lift = 0.19f * std::sin(th) + gl;
            deathXf = T(0, lift, slide) * RX(-th) * RZ(0.10f * c.roll);
        } else {                    // spins and drops sideways
            lift = 0.21f * std::sin(th) + gl;
            // Settle along the impact direction and the measured ground slope.
            deathXf = T(0, lift, 0) * RY(sgnRoll * .24f * std::sin(PI * u)) * RZ(sgnRoll * th);
        }
    }
    if(e.raceSeat>=0)rootBase=rootBase*Mat4::rotationX(e.racePitch)*Mat4::rotationZ(e.raceRoll);
    Mat4 body = rootBase * deathXf * scaleM(L.bulk * SC, SC, L.bulk * SC);

    // ---------------- locomotion parameters
    float amp = c.dead ? 0.0f : c.amp;
    float aim = c.dead ? 0.0f : c.aim;
    float reloadW = 0.0f;                  // reload gesture: weapon drops a little, the support hand goes to the belt for a fresh magazine and returns
    if (!c.dead && !c.zombie && c.reload >= 0.0f) { float r = c.reload; reloadW = r < 0.25f ? ease(r / 0.25f) : (r < 0.70f ? 1.0f : 1.0f - ease((r - 0.70f) / 0.30f)); aim *= 1.0f - 0.55f * reloadW; }
    float throwW = 0.0f;                   // grenade throw: weapon lowers, the support hand pulls the pin, winds up overhead and lobs
    if (!c.dead && !c.zombie && c.thr >= 0.0f) { float r = c.thr; throwW = r < 0.15f ? ease(r / 0.15f) : (r < 0.80f ? 1.0f : 1.0f - ease((r - 0.80f) / 0.20f)); aim *= 1.0f - 0.5f * throwW; }
    const bool graph=!c.zombie&&!c.dead&&playerWeapon&&e.body.init&&!mountedDshk&&e.raceSeat<0&&seated<=0&&e.rescuePose<=0&&e.rescueHelp<=0&&!e.launch.active&&dbg().mode<0;
    BodyPose bp;
    if(graph){bp=bodySample(e.body,bodyInput(e),L.bulk);amp=e.body.move;}
    float ph = graph ? e.body.phase : c.phase;
    float s = std::sin(ph), co = std::cos(ph);
    float time2 = c.time;
    float breath = std::sin(time2 * 1.7f + c.seed * 3.0f);

    float stance = 0.20f * aim * (1.0f - amp);
    // leg swing follows a rounded triangle wave: the stance foot then moves back at an almost constant speed
    // relative to the pelvis, which is what keeps it planted on the ground while the body travels at constant speed
    float sw = std::asin(0.97f * s) * 0.7546f;
    float thL = 0.60f * amp * sw + stance, thR = -0.60f * amp * sw - stance;
    float kL = 0.07f + amp * (0.10f + 0.95f * std::max(0.0f, co)) + 0.16f * aim * (1.0f - amp);
    float kR = 0.07f + amp * (0.10f + 0.95f * std::max(0.0f, -co)) + 0.10f * aim * (1.0f - amp);
    float legYawL = 0.09f, legYawR = -0.09f;
    float splayL = 0.0f, splayR = 0.0f;

    // fold move direction so backwards movement swings the legs backwards
    float dirA = c.dirA;
    float swingSign = 1.0f;
    if (std::fabs(dirA) > PI * 0.5f) { swingSign = -1.0f; dirA -= (dirA > 0 ? PI : -PI); }
    thL *= swingSign; thR *= swingSign;
    if (!c.dead && amp < 0.05f) dirA = 0.0f;
    // leg hit: one leg drags (short swing, stiff knee), the pelvis dips toward it
    float limp = c.dead ? 0.0f : c.limp;
    float limpSide = std::sin(c.seed * 7.31f + 1.7f) < 0 ? -1.0f : 1.0f;
    if (limp > 0.0f) {
        float f = 1.0f - 0.55f * limp;
        if (limpSide > 0) { thL *= f; kL *= 1.0f - 0.5f * limp; } else { thR *= f; kR *= 1.0f - 0.5f * limp; }
    }

    // zombie shuffle: one foot barely lifts (drags), the side and amount are part of the body's personality; only the foot lift changes, never the
    // foot path, so a planted foot still does not skate
    float zDragL = 0.0f, zDragR = 0.0f;
    if (zb && !crawl) {
        float dg = (0.25f + 0.65f * zr2) * (1.0f - smoothstepf(0.5f, 1.0f, amp)) * (c.zk == ZK_RUNNER || c.zk == ZK_VOLATILE ? 0.3f : 1.0f);
        if (zr3 < 0.5f) zDragL = dg; else zDragR = dg;
    }
    if (crawl) {            // crawler: hips low, thighs trailing, knees folded; the legs only paddle
        float cs = 0.32f * amp * sw;
        thL = -0.50f + cs; thR = -0.50f - cs;
        kL = 1.15f + 0.45f * amp * std::max(0.0f, co) + 0.10f * std::sin(c.time * 1.3f + c.seed);
        kR = 1.15f + 0.45f * amp * std::max(0.0f, -co) + 0.10f * std::sin(c.time * 1.3f + c.seed + 2.0f);
    }

    // soldier crouch (cover / hiding): thighs forward, knees folded, the pelvis drops through the leg lengths below
    const float crE = (c.dead || c.zombie) ? 0.0f : c.crouch * (1.0f - smoothstepf(0.10f, 0.40f, amp));
    if (crE > 0.0f) { thL += 0.85f * crE; thR += 0.85f * crE; kL += 1.70f * crE; kR += 1.70f * crE; }
    if(e.rescueHelp>0) {float h=e.rescueHelp;thL=lerpf(thL,1.20f,h);kL=lerpf(kL,2.15f,h);thR=lerpf(thR,.40f,h);kR=lerpf(kR,1.65f,h);}
    float bump = 0.0f;
    if (c.dead) {
        bump =std::sin(PI * clampf(tD / 0.95f, 0.0f, 1.0f));
        float settle = ease(tD / 1.0f);
        thL = (0.55f + 0.2f * (float)(c.dk == 1)) * bump - 0.10f * settle;
        thR = -0.25f * bump + 0.05f * settle * sgnRoll;
        kL = 0.10f + 1.05f * bump + 0.25f * settle;
        kR = 0.10f + 0.65f * bump + 0.10f * settle;
        dirA = 0.0f;
        splayL = 0.10f * settle; splayR = -0.12f * settle;
    }

    // Sit on the ground with raised knees and both boots planted. Derive pelvis
    // height from the actual ankles, and retain this pose at the start of death
    // so a killed controller operator does not suddenly stand up to fall down.
    if(seated>0) {
        thL=lerpf(thL,1.72f,seated);thR=lerpf(thR,1.72f,seated);
        kL=lerpf(kL,1.05f,seated);kR=lerpf(kR,1.05f,seated);
        legYawL=lerpf(legYawL,.22f,seated);legYawR=lerpf(legYawR,-.22f,seated);
    }

    if(e.raceSeat>=0){thL=thR=1.42f;kL=kR=1.55f;legYawL=.12f;legYawR=-.12f;}

    // Pelvis height + leg pose. Walking uses a stance / swing split with 2-bone IK: the leg that carries the body (left when co < 0) is straight
    // with its foot flat on the floor, the swinging leg follows the same foot-x path (thL / thR below) while its foot rises in an arch and
    // lands exactly at the end of the swing, with the thigh lifting and the knee bending to get there. (The old rule "pelvis follows the longer
    // leg" let the front foot touch the floor ~0.2 m early and slide into its plant position, and the flexed trailing leg lifted early.)
    float pelvisY;
    {
        const float LMAX = THIGH + SHIN;
        float wb = (c.dead || crawl) ? 0.0f : smoothstepf(0.05f, 0.25f, amp);
        float dLo = THIGH * std::cos(thL) + SHIN * std::cos(thL - kL);
        float dRo = THIGH * std::cos(thR) + SHIN * std::cos(thR - kR);
        float Dold = std::max(dLo, dRo);
        if (wb > 0.0f) {
            float w = smoothstepf(-0.2f, 0.2f, co);                    // 0: left leg carries, 1: right leg carries
            float Dn = lerpf(LMAX * std::cos(thL), LMAX * std::cos(thR), w) - c.slope * lerpf(LMAX * std::sin(thL), LMAX * std::sin(thR), w);   // (slope: the stance foot stands on ground that rises / falls with its forward offset)
            float H = 0.085f + 0.040f * amp;                           // peak foot lift of the swing leg
            auto legIK = [&](float th0, float lift, float drag, float& th, float& k) {
                float X = LMAX * std::sin(th0);
                float Dy = Dn - c.slope * X - H * lift * (1.0f - 0.5f * drag);
                float L = clampf(std::sqrt(X * X + Dy * Dy), 0.2f, LMAX - 1e-4f);
                float phi = std::atan2(X, Dy);
                float al = std::acos(clampf((THIGH * THIGH + L * L - SHIN * SHIN) / (2.0f * THIGH * L), -1.0f, 1.0f));
                float be = std::acos(clampf((SHIN * SHIN + L * L - THIGH * THIGH) / (2.0f * SHIN * L), -1.0f, 1.0f));
                th = phi + al;
                k = al + be;
            };
            bool limpL = limpSide < 0.0f;
            float thLn, kLn, thRn, kRn;
            legIK(thL, std::max(0.0f, co), std::max(limpL ? limp : 0.0f, zDragL), thLn, kLn);
            legIK(thR, std::max(0.0f, -co), std::max(limpL ? 0.0f : limp, zDragR), thRn, kRn);
            thL = lerpf(thL, thLn, wb); kL = lerpf(kL, kLn, wb);
            thR = lerpf(thR, thRn, wb); kR = lerpf(kR, kRn, wb);
            pelvisY = ANKLE + lerpf(Dold, Dn, wb);
        } else {
            pelvisY = ANKLE + Dold;
        }
    }
    const float zsw = c.zombie ? (crawl ? 1.6f : zp.sway) : 1.0f;      // hip sway scale (brutes / tanks lumber)
    float sway = 0.022f * amp * s;                  // (pelvis translation / roll stay unscaled: the stance foot is attached to it and must not skate)
    float pyaw = 0.11f * amp * s * swingSign;
    float proll = 0.035f * amp * co * swingSign + 0.07f * limp * limpSide;
    float hitK = clampf(c.hit, 0.0f, 1.0f) * (c.hitAmt > 0.0f ? c.hitAmt : 0.6f);
    // push direction of the last hit in the enemy's frame (x right, z back); unknown -> a mild backwards flinch
    float hbx = c.hitAmt > 0.0f ? c.hitBx : (std::sin(c.seed * 12.9898f) < 0 ? -0.6f : 0.6f);
    float hbz = c.hitAmt > 0.0f ? c.hitBz : 0.8f;
    float startle = c.alert * (1.0f - c.alert) * 4.0f;                 // alert reaction: quick recoil as the player is noticed

    if(e.raceSeat>=0){pelvisY=.55f;sway=pyaw=proll=0;}
    Mat4 pelvisM = body * T(sway, pelvisY, 0) * RY(pyaw) * RZ(proll);
    if(graph) pelvisM = body * T(bp.pelvisX, bp.pelvisY, bp.pelvisZ) * RY(bp.hipYaw) * RX(bp.pelvisPitch) * RZ(bp.pelvisRoll);

    // legs
    struct Leg { float x, th, k, yaw, splay; };
    Leg legs[2] = {{0.105f, thR, kR, legYawR, splayR}, {-0.105f, thL, kL, legYawL, splayL}};
    if (graph) {            // two-bone IK from each hip to the foot the graph placed
        const Mat4 hips = rootBase * RY(bp.hipYaw);
        const Vec3 fwd = hips.transformDir(Vec3(0, 0, -1));
        const Mat4 limb = scaleM(L.bulk * SC, SC, L.bulk * SC);
        for (int i = 0; i < 2; i++) {
            const float sg = i == 0 ? 1.0f : -1.0f;
            const Vec3 hip = pelvisM.transformPoint(Vec3(sg * BODY_HIP_X, 0, 0));
            Vec3 K, A, bend;
            solveArm(hip, body.transformPoint(bp.foot[i].pos), THIGH * SC, SHIN * SC, fwd + hips.transformDir(Vec3(sg * 0.12f, 0, 0)), K, A, bend);
            const Mat4 th = basisBone(hip, K - hip, -fwd) * limb, knee = basisBone(K, A - K, -fwd) * limb;
            emit(th, P_THIGH);
            emit(knee, P_SHIN);
            if (plates) { emit(th, P_THIGHPLATE); emit(knee, P_SHINPLATE); }
            emit(T(A) * RY(c.yaw + bp.hipYaw) * RX(bp.foot[i].pitch) * limb, P_BOOT);
        }
    } else for (int i = 0; i < 2; i++) {
        const Leg& lg = legs[i];
        Mat4 hip = pelvisM * T(lg.x, 0, 0) * RY(-dirA + lg.yaw * (1.0f - std::min(1.0f, amp * 1.4f))) * RZ(lg.splay * (lg.x > 0 ? -1.0f : 1.0f));
        Mat4 th = hip * RX(lg.th);
        Mat4 knee = th * T(0, -THIGH, 0) * RX(-lg.k);
        float shinFwd = lg.th - lg.k;
        float toe = shinFwd * 0.0f;
        float tl = shinFwd;      // heel strike / toe-off follow the shin, which equals the thigh for a straight stance leg
        if (tl > 0) toe = tl * 0.30f * amp; else toe = tl * 0.55f * amp;
        toe += clampf(c.slope, -0.5f, 0.5f) * (c.dead ? 0.0f : 1.0f);      // foot lies flat on the slope
        if (c.dead) toe = -0.4f * ease(tD / 0.9f);
        Mat4 ankle = knee * T(0, -SHIN, 0) * RX(-shinFwd + toe);
        emit(th, P_THIGH);
        emit(knee, P_SHIN);
        if (plates) { emit(th, P_THIGHPLATE); emit(knee, P_SHINPLATE); }
        emit(ankle, P_BOOT);
    }
    emit(pelvisM, P_PELVIS);

    // torso
    float twist = -1.5f * pyaw - 0.20f * aim + hitK * 0.44f * hbx;
    float pitchT = -0.22f * crE - c.leanF * 0.9f + 0.012f * breath - c.kick * 0.04f + hitK * 0.34f * hbz + 0.04f * amp * std::cos(2 * ph + 0.4f)
                   + 0.12f * startle;
    float rollT = -c.lean + 0.012f * std::sin(time2 * 1.1f + c.seed) - proll * 0.8f - hitK * 0.26f * hbx;
    twist += c.spY;                                                    // spine counter-rotation lag on turns (spring)
    if (zb) {
        twist += 0.20f * aim;                                          // (zombies do not shoulder a rifle)
        float hunch = zp.hunch * (0.75f + 0.5f * zr0);
        pitchT -= hunch + zp.lurch * amp * std::sin(2.0f * ph + 6.0f * zr1) + 0.9f * riseU * riseU;   // lumbering forward / back surge on every step
        rollT += (zr1 - 0.5f) * 0.14f + zp.lurch * 1.2f * amp * std::sin(ph + 2.0f * zr0);
        twist += zp.lurch * 2.0f * amp * std::sin(ph + 1.0f);
        if (crawl) pitchT = -1.30f + 0.06f * std::sin(ph * 2.0f);
        if (c.swP >= 0.0f) {        // melee: rear back, slam forward, recover (same timing as the arms)
            float p = c.swP;
            float wnd = p < 0.35f ? ease(p / 0.35f) : (p < 0.60f ? 1.0f - ease((p - 0.35f) / 0.25f) : 0.0f);
            float stk = p >= 0.35f && p < 0.85f ? std::sin((p - 0.35f) / 0.50f * PI) : 0.0f;
            pitchT += 0.30f * wnd - 0.45f * stk;
            twist += 0.25f * wnd - 0.30f * stk;
        }
    }
    if (c.dead) {
        float sb = ease(tD / 0.35f);
        pitchT += 0.45f * sb * (c.dk == 1 ? -1.0f : 1.0f) * 0.0f + (c.dk == 1 ? 0.55f : -0.45f) * ease(tD / 0.5f);
        twist += 0.5f * sgnRoll * sb;
        rollT += 0.20f * sgnRoll * ease(tD / 0.7f);
    }
    if (knifeSw >= 0.0f) {          // rusher slash: coil the torso back, then lunge forward
        float wnd = knifeSw < 0.5f ? ease(knifeSw / 0.5f) : (knifeSw < 0.75f ? 1.0f - ease((knifeSw - 0.5f) / 0.25f) : 0.0f);
        float stk = knifeSw >= 0.5f && knifeSw < 0.9f ? std::sin((knifeSw - 0.5f) / 0.4f * PI) : 0.0f;
        twist += 0.45f * wnd - 0.35f * stk;
        pitchT += 0.34f * stk - 0.10f * wnd;
    }
    if(seated>0) {twist*=1-seated;pitchT=lerpf(pitchT,-.12f+.007f*breath,seated);rollT*=1-seated;}
    if(graph) {             // upper / lower split: the chest keeps facing the aim whatever the hips do
        twist = bp.torsoYaw - bp.hipYaw + hitK * 0.44f * hbx + c.spY * 0.5f;
        pitchT = bp.torsoPitch - bp.pelvisPitch + 0.012f * breath - c.kick * 0.04f + hitK * 0.34f * hbz + 0.12f * startle;
        rollT = bp.torsoRoll - bp.pelvisRoll - hitK * 0.26f * hbx;
    }
    // The chest absorbs the impact before the head follows, keeping planted feet.
    const Mat4 torsoL = T(c.dead?0.f:.025f*hitK*hbx, 0.02f-(c.dead?0.f:.018f*hitK), c.dead?0.f:.025f*hitK*hbz) * RY(twist) * RX(pitchT + (graph ? bp.spineAim : 0.f)) * RZ(rollT);
    Mat4 torsoM = pelvisM * torsoL;
    emit(torsoM, P_TORSO, (!c.zombie && c.type == ET_RUSHER) ? (1 << SL_VEST) : 0);
    if (L.pack == 1) emit(torsoM, P_PACK1);
    else if (L.pack == 2) emit(torsoM, P_PACK2);
    if (plates) emit(torsoM, P_PLATES);
    if(e.huntHunter)emit(torsoM,P_HUNT_HARNESS);
    if(e.juggernautArmor){emit(torsoM,P_JUG_HARNESS);if(e.juggernautIntegrity<.60f)emit(torsoM,P_JUG_DAMAGE);}
    if (c.zombie) {
        if (c.zk == ZK_SPITTER) emit(torsoM, P_ZSPIT);
        else if (c.zk == ZK_EXPLODER || c.zk == ZK_VOLATILE) emit(torsoM, P_ZEXPL);
    } else {
        switch (c.type) {
        case ET_SNIPER: emit(torsoM, P_BODY_SNIPER); break;
        case ET_MEDIC:  emit(torsoM, P_BODY_MEDIC); break;
        case ET_RUSHER: emit(torsoM, P_BODY_RUSHER); break;
        case ET_BOSS:   emit(torsoM, P_BODY_BOSS); break;
        default: break;
        }
    }

    // head
    float hp = -pitchT * 0.8f + 0.015f * std::sin(time2 * 0.9f + c.seed) + hitK * 0.30f * hbz
               + c.headSnap * 0.75f * clampf(hbz * 1.6f, -1.0f, 1.0f) - 0.10f * startle;
    float hy = -twist * 0.55f + 0.14f * std::sin(time2 * 0.65f + c.seed * 3.0f) * (1.0f - 0.8f * aim);
    float hr = -rollT * 0.7f - 0.06f * aim;
    if(graph) {             // neck takes its share of the aim; ADS drops the cheek to the stock
        hp += -(bp.torsoPitch - pitchT) * 0.8f + bp.neckAim + bp.headPitch;
        hy += twist * 0.55f - bp.torsoYaw * 0.8f + bp.headYaw;
        hr += bp.headRoll;
    }
    if (!c.dead) { hy += c.hdY; hp += c.hdP; }                          // head look-ahead / follow-through springs
    if (zb) {                                                           // zombie head: lolls to one side, hangs forward, bobs with the stride
        hp += 0.35f * pitchT - zp.headDrop * (0.4f + 0.9f * zr1);       // (undo most of the level-head compensation above, then droop)
        hr += (zr2 - 0.5f) * 0.55f + 0.08f * amp * std::sin(ph + zr3 * 6.0f);
        hy += (zr0 - 0.5f) * 0.35f;
        if (crawl) hp = -pitchT * 0.85f + 0.08f * std::sin(c.time * 2.0f + c.seed);   // crawler keeps its face up toward the prey
        if (c.swP >= 0.0f && c.swP > 0.4f && c.swP < 0.8f) hp -= 0.25f;   // head follows the strike
    }
    if (c.dead) {
        float lb = ease(tD / 0.6f);
        hp += (c.dk == 1 ? -0.5f : 0.55f) * lb; hr += 0.3f * sgnRoll * lb; hy += 0.35f * sgnRoll * lb;
        if (tD > 0.80f) { float sv = std::exp(-5.5f * (tD - 0.80f)) * std::sin(20.0f * (tD - 0.80f)); hp += 0.16f * sv; hr += 0.10f * sv * sgnRoll; }   // head rebounds off the ground (damped spring)
    }
    if(seated>0) {hp=lerpf(hp,-.42f,seated);hy*=1-seated;hr*=1-seated;}
    // Scale the head, helmet, type gear and face together about the neck attachment.
    Mat4 headM = torsoM * T(0, 0.51f, 0) * RX(hp) * RY(hy) * RZ(hr) * scaleM(0.78f, 0.78f, 0.78f);
    if(e.worldWarFaction>=0)emit(headM,P_WW_ALLIES+(e.worldWarFaction==1?1:0));
    else if (op >= 0 && op < SKIN_COUNT) emit(headM, P_OP_GHOST + op);
    else {
        int skip = 0;           // soft cap / bandana types drop the helmet
        if (!c.zombie && (c.type == ET_SNIPER || c.type == ET_RUSHER)) skip = (1 << SL_HELM) | (1 << SL_GEAR);
        emit(headM, P_HEAD, skip);
        if (!c.zombie) {
            switch (c.type) {
            case ET_HEAVY:  emit(headM, P_HG_HEAVY); break;
            case ET_BOSS:   emit(headM, P_HG_BOSS); break;
            case ET_SNIPER: emit(headM, P_HG_SNIPER); break;
            case ET_RUSHER: emit(headM, P_HG_RUSHER); break;
            case ET_MEDIC:  emit(headM, P_HG_MEDIC); break;
            default: break;
            }
        }
    }
    if (faceFallback && op < 0) emit(headM, P_FACEFALL);
    if(e.huntHunter)emit(headM,P_HUNT_HELMET);
    if(e.juggernautArmor)emit(headM,P_JUG_HELMET);
    if (headOut) *headOut = headM;
    if (!cb && !muzzleOut) return;

    // ---------------- weapon: rifle / SMG / shotgun / sniper rifle / minigun / knife by enemy type
    Mat4 rifleM;
    {
        Vec3 posA(0.168f, 0.355f, -0.295f), posL(0.085f, 0.175f, -0.225f);
        float yawA = 0.22f, yawL = 0.50f, pitA = 0.0f, pitL = -0.78f, rollA = 0.0f, rollL = 0.12f;
        posA += gd.aimOff;
        posL += gd.lowOff;
        float k = ease(aim);
        Vec3 rp = lerp(posL, posA, k);
        float ry = lerpf(yawL, yawA, k), rpit = lerpf(pitL, pitA, k), rrol = lerpf(rollL, rollA, k);
        if (gd.knife) {            // knife: always held forward; the swing (rusher melee) winds up, slashes and recovers
            Vec3 idle(0.20f, 0.20f, -0.27f), wind(0.30f, 0.54f, -0.04f), strike(0.03f, 0.12f, -0.64f);
            rp = idle; ry = 0.12f; rpit = 0.10f; rrol = 0.0f;
            if (knifeSw >= 0.0f) {
                if (knifeSw < 0.5f)       { float u = ease(knifeSw / 0.5f);          rp = lerp(idle, wind, u);   rpit = lerpf(0.10f, 1.25f, u);  ry = lerpf(0.12f, 0.55f, u); }
                else if (knifeSw < 0.75f) { float u = ease((knifeSw - 0.5f) / 0.25f); rp = lerp(wind, strike, u); rpit = lerpf(1.25f, -0.90f, u); ry = lerpf(0.55f, -0.25f, u); }
                else                      { float u = ease((knifeSw - 0.75f) / 0.25f); rp = lerp(strike, idle, u); rpit = lerpf(-0.90f, 0.10f, u); ry = lerpf(-0.25f, 0.12f, u); }
            }
        }
        rp.y += 0.010f * amp * std::sin(2 * ph + 0.5f) + 0.003f * breath;
        rp.x += 0.008f * amp * s;
        rp.z += 0.045f * c.kick * (gd.part == P_MINIGUN ? 0.3f : 1.0f);
        rpit += 0.07f * c.kick + hitK * 0.11f * hbz;
        rrol -= hitK * .10f * hbx;
        if(graph&&!gd.knife) {
            rp=lerp(rp,bp.gunPos,bp.gunW);ry=lerpf(ry,bp.gunYaw,bp.gunW);
            rpit=lerpf(rpit,bp.gunPitch,bp.gunW);rrol=lerpf(rrol,bp.gunRoll,bp.gunW);
        }
        if(playerWeapon) {
            rpit+=graph?bp.gunAim:e.operatorPitch*.85f;
            if(!graph&&(e.presentation.flags&WP_SPRINT)&&!(e.presentation.flags&WP_FIRE)){rpit-=.65f;rp.y-=.12f;}
            float u=e.presentation.actionU/1000.f;
            if(e.presentation.flags&WP_INSPECT){rrol+=.75f*std::sin(PI*u);ry-=.45f*std::sin(PI*u);}
            if(e.presentation.flags&WP_THROW){rp.y-=.2f;rpit-=.7f;}
            if(e.replayCut>=0) {
                const float side=e.replayCut%2?-1.f:1.f;
                const float swing=smoothstepf(.09f,.63f,u);
                const float envelope=std::sin(PI*u);
                const float overhead=e.replayCut==2?1.f:0.f;
                rp+=Vec3(side*.18f*(1-2*swing),.12f+.12f*overhead,-.15f)*envelope;
                ry+=side*lerpf(-1.12f,1.4f,swing)*envelope;
                rpit+=lerpf(.38f+.95f*overhead,-.90f,swing)*envelope;
                rrol+=side*.36f*envelope;
            } else if((e.presentation.flags&WP_MELEE)&&(!graph||gd.knife)){rpit-=1.2f*std::sin(PI*u);ry+=.8f*std::sin(PI*u);}
            if(!graph&&(e.presentation.flags&WP_EQUIP)){rp.y-=e.presentation.actionU*.0003f;}
        }
        Mat4 heldM = torsoM * T(rp) * RY(ry) * RX(rpit) * RZ(rrol);
        rifleM = heldM;
        if (c.dead) {
            Vec3 p0 = heldM.transformPoint(Vec3(0, 0, 0));
            float u = ease((tD - 0.10f) / 0.65f);
            float g = clampf((tD - 0.10f) / 0.5f, 0.0f, 1.0f);
            Vec3 rest = rootBase.transformPoint(Vec3((0.5f + 0.15f * c.roll) * SC, 0.04f, (-0.35f - 0.2f * (float)c.dk) * SC));
            Vec3 pp = lerp(p0, rest, u);
            pp.y = lerpf(p0.y, rest.y, g * g) + 0.10f * std::sin(PI * u);
            rifleM = T(pp) * RY(c.yaw + 0.5f * u + c.roll) * RX(0.2f * (1.0f - u)) * RZ(sgnRoll * 1.55f * u) * scaleM(SC, SC, SC);
        }
    }
    // Rescue leaves the weapon slung against the torso, not floating under free hands.
    if(e.rescuePose>0 || e.rescueHelp>0)rifleM=torsoM*T(.22f,.13f,.08f)*RX(-.35f)*RZ(.18f)*scaleM(SC,SC,SC);
    if(seated>0.01f)rifleM=torsoM*T(.27f,.15f,.20f)*RX(.80f)*RZ(-.20f);
    if (muzzleOut) *muzzleOut = rifleM.transformPoint(playerWeapon?wp.muzzle:Vec3(0, gd.flashY, gd.flashZ));
    if (!cb) return;
    if(e.raceSeat==DR_DRIVER) { /* hands occupy the wheel; the solo driver still displays their firing weapon */ }
    else if(!c.zombie&&playerWeapon&&!mountedDshk) {
        for(int slot=0;slot<3;slot++)(*cb)(rifleM*wp.gun,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+slot);
        if(wp.drawMagazine)(*cb)(rifleM*wp.magazine,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+3);
        Mat4 action=held==W_M134?wp.gun*T(0,0,-.70f)*RZ(c.spin):wp.action;
        (*cb)(rifleM*action,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+4);
        if(held==W_BASTION)(*cb)(rifleM*wp.cover,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+5);
        if(wp.drawLoader)(*cb)(rifleM*wp.loader,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+5);
        if(isArsenalRevolver(held))(*cb)(rifleM*wp.crane,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+6);
        if(held==W_ARSENAL_SP_04)(*cb)(rifleM*wp.gun,WORLD_WEAPON_ID+held*WORLD_WEAPON_STRIDE+6);
    } else if (!c.zombie && signature&&!mountedDshk) {
        for(int slot=0;slot<3;slot++) (*cb)(rifleM*scaleM(signatureScale,signatureScale,signatureScale)*T(0,.115f,.505f),SIGNATURE_WORLD_ID+(held-W_SPECTRE)*3+slot);
    } else if (!c.zombie&&!mountedDshk) emit(rifleM, gd.part);
    if (!c.zombie && !playerWeapon && !mountedDshk&&gd.part == P_MINIGUN) emit(rifleM * T(0, 0.030f, 0) * RZ(c.spin), P_MGBARRELS);
    if(seated>0.01f)emit(torsoM*T(0,.08f,-.36f)*RX(-.18f),P_GUNSHIP_CONTROLLER);
    if(!c.zombie&&playerWeapon) {   // the rest of the class: long gun on the back, sidearm on the hip, katana / knife
        auto carried=[&](int weapon,const Mat4& at,const armory::WeaponConfig* build) {
            WeaponPresentation rest;
            if(build){rest.configuration=*build;rest.armoryConfigured=true;}
            const WorldWeaponPose pose=worldWeaponPose(weapon,rest);
            for(int slot=0;slot<3;slot++)(*cb)(at*pose.gun,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+slot);
            if(pose.drawMagazine)(*cb)(at*pose.magazine,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+3);
            (*cb)(at*pose.action,WORLD_WEAPON_ID+weapon*WORLD_WEAPON_STRIDE+4);
        };
        const Mat4 base=torsoM*scaleM(SC,SC,SC);
        if(e.stowedWeapon>=0&&e.stowedWeapon<WEAPON_COUNT&&e.stowedWeapon!=held)
            carried(e.stowedWeapon,armory::isSidearm(e.stowedWeapon)&&e.stowedWeapon!=W_RPG?base*T(.20f,-.04f,.01f)*RX(-PI*.5f)
                :base*T(.04f,.20f,.21f)*RZ(.55f)*RX(PI*.5f)*RZ(-PI*.5f),&e.stowedBuild);
        if(e.stowedMelee==1&&held!=W_KATANA)carried(W_KATANA,base*T(.14f,.40f,.24f)*RZ(-.60f)*RX(-PI*.5f)*RZ(-PI*.5f),nullptr);
        else if(e.stowedMelee==0)emit(base*T(-.20f,-.02f,0)*RX(-PI*.5f),P_KNIFE);
    }
    if (c.flash > 0.0f && !c.dead && !gd.knife) {
        Mat4 fm = rifleM * T(0, gd.flashY, gd.flashZ) * scaleM(0.13f * gd.flashS, 0.13f * gd.flashS, 0.34f * gd.flashS);
        (*cb)(fm, ENEMY_FLASH_ID);
    }

    // ---------------- arms (2-bone IK onto the weapon; flung limp on death)
    for (int side = 0; side < 2; side++) {
        float sg = side == 0 ? 1.0f : -1.0f;   // +X = right
        Vec3 S = torsoM.transformPoint(Vec3(sg * (e.worldWarFaction>=0?.225f:op == 3 ? .210f : .245f), 0.40f, 0.0f));
        Vec3 pole = c.zombie ? torsoM.transformDir(Vec3(sg * 0.50f, -0.60f, 0.60f)) : torsoM.transformDir(Vec3(sg * 0.55f, -1.0f, 0.35f));   // (zombie elbows flare out and back: stable for overhead wind-ups and forward reaches)
        Vec3 grip, curlAxis;
        if (side == 0) {
            grip = rifleM.transformPoint(playerWeapon?wp.right:Vec3(0.0f, -0.050f, 0.0f));
            curlAxis = rifleM.transformDir(Vec3(0, 1, 0));
        } else if(playerWeapon) {
            grip=rifleM.transformPoint(wp.left);curlAxis=rifleM.transformDir(Vec3(0,0,1));
        } else if (gd.knife) {                 // free hand: guard position, comes forward on the slash
            float fwd = knifeSw >= 0.0f ? std::sin(clampf(knifeSw, 0.0f, 1.0f) * PI) : 0.0f;
            grip = torsoM.transformPoint(Vec3(-0.17f, 0.20f + 0.05f * fwd, -0.21f - 0.12f * fwd));
            curlAxis = torsoM.transformDir(Vec3(1, 0, 0));
        } else {
            grip = rifleM.transformPoint(gd.lgrip);
            curlAxis = rifleM.transformDir(gd.lcurlY ? Vec3(0, 1, 0) : Vec3(0, 0, 1));
        }
        if (c.zombie) {        // zombie arms: no rifle, the hand target lives in the pelvis frame (independent of the hunch)
            const float R = clampf(c.reach, 0.0f, 1.0f);
            const float ps = side == 0 ? 0.0f : PI;                    // arms counter-swing against each other
            float rr = clampf(R + ((side == 0 ? zr0 : zr1) - 0.5f) * 0.45f, 0.0f, 1.0f);   // each arm sits at its own height
            if (c.zk == ZK_ANCHOR || c.zk == ZK_SHAMBLER) rr = side == 0 ? rr : clampf(rr * (0.55f + 0.45f * zr2), 0.0f, 1.0f);
            // all targets are offsets from the shoulder (pelvis-frame axes): the arm never folds into the shoulder, so the 2-bone IK stays well conditioned and the elbow never flips
            const Vec3 shL = torsoL.transformPoint(Vec3(sg * (op == 3 ? .210f : .245f), 0.40f, 0.0f));
            float dx = sg * (0.015f + 0.045f * zp.splay + 0.03f * (side == 0 ? zr1 : zr0));
            Vec3 hang = shL + Vec3(dx, -0.43f - 0.03f * zr2, 0.03f + 0.10f * zp.swing * amp * std::sin(ph + ps));
            Vec3 reachP = shL + Vec3(dx * 0.25f - sg * 0.10f, zp.hand + 0.06f * (zr3 - 0.5f), -0.44f - 0.04f * zr2);   // hands forward and IN (elbows stay bent, the pair reads narrow from the front)
            Vec3 hp3 = lerp(hang, reachP, rr);
            hp3.z += zp.swing * amp * 0.9f * std::sin(ph + ps) * (1.0f - 0.7f * rr);       // arm swing
            hp3.y += 0.10f * zp.swing * amp * std::max(0.0f, std::cos(ph + ps)) + 0.012f * std::sin(c.time * 3.1f + c.seed * 5.0f + ps);
            hp3.x += sg * 0.03f * std::sin(c.time * 1.9f + c.seed * 3.0f + ps);                    // loose, grasping wobble
            if (c.zk == ZK_EXPLODER || c.zk == ZK_VOLATILE) hp3.y += 0.06f * std::sin(c.time * 17.0f + ps) * amp;   // frantic
            if (crawl) {                // hands drag / claw the ground in front of the head, alternating with the stride
                float lift = std::max(0.0f, std::cos(ph + ps));
                hp3 = Vec3(sg * 0.30f, -pelvisY * 0.92f + 0.06f + 0.20f * lift * amp, -0.80f + 0.34f * std::sin(ph + ps) * (0.3f + 0.7f * amp));
            }
            if (c.swP >= 0.0f && !crawl) {                              // wind-up overhead, slam, recover
                float p = c.swP;
                Vec3 wind = shL + Vec3(-sg * 0.04f, 0.50f, -0.05f), strike = shL + Vec3(-sg * 0.04f, -0.08f, -0.52f);
                if (p < 0.35f)      hp3 = lerp(hp3, wind, ease(p / 0.35f));
                else if (p < 0.60f) hp3 = lerp(wind, strike, ease((p - 0.35f) / 0.25f));
                else                hp3 = lerp(strike, lerp(hang, reachP, rr), ease((p - 0.60f) / 0.40f));
            } else if (c.swP >= 0.0f && crawl) {
                float p = c.swP, k = std::sin(p * PI);
                hp3.z -= 0.30f * k; hp3.y += 0.30f * k * (p < 0.5f ? 1.0f : 0.4f);
            }
            if (riseU > 0.0f) { hp3.y = lerpf(hp3.y, 0.35f, riseU); hp3.z = lerpf(hp3.z, -0.55f, riseU); }   // clawing up out of the ground
            grip = pelvisM.transformPoint(hp3);
            curlAxis = torsoM.transformDir(Vec3(1, 0, 0));
        }
        if (reloadW > 0.0f && side == 1 && !gd.knife && !c.zombie)
            grip = lerp(grip, torsoM.transformPoint(Vec3(-0.12f, 0.02f + 0.04f * std::sin(c.time * 14.0f) * reloadW, -0.20f)), reloadW);
        if (throwW > 0.0f && side == 1 && !gd.knife && !c.zombie) {
            float r = c.thr; Vec3 tp;
            if (r < 0.30f)      tp = Vec3(-0.10f, 0.10f, -0.22f);                                                       // pin at the chest
            else if (r < 0.55f) tp = lerp(Vec3(-0.10f, 0.10f, -0.22f), Vec3(-0.16f, 0.52f, 0.20f), ease((r - 0.30f) / 0.25f));   // wind back overhead
            else if (r < 0.72f) tp = lerp(Vec3(-0.16f, 0.52f, 0.20f), Vec3(-0.06f, 0.36f, -0.62f), ease((r - 0.55f) / 0.17f));   // lob forward
            else                tp = lerp(Vec3(-0.06f, 0.36f, -0.62f), Vec3(-0.10f, 0.10f, -0.22f), ease((r - 0.72f) / 0.28f));
            grip = lerp(grip, torsoM.transformPoint(tp), throwW);
        }
        if(e.rescueHelp>0) {
            Vec3 aid=torsoM.transformPoint(Vec3(sg*.16f,-.18f+.035f*std::sin(time*3.5f+side),-.43f));
            grip=lerp(grip,aid,e.rescueHelp);curlAxis=torsoM.transformDir(Vec3(1,0,0));
        }
        if(seated>0) {
            Vec3 controls=torsoM.transformPoint(Vec3(sg*.178f,.09f+(.0015f*std::sin(time*3+side)),-.34f));
            grip=lerp(grip,controls,seated);curlAxis=torsoM.transformDir(Vec3(0,0,1));
        }
        if(e.raceSeat==DR_DRIVER){const float turn=-e.raceSteer*.75f;grip=rootBase.transformPoint({sg*.22f*std::cos(turn),.88f+sg*.22f*std::sin(turn),-.50f});curlAxis=rootBase.transformDir({0,0,1});}
        if(mountedDshk) {
            const Mat4 mount=T(e.pos+Vec3(0,.98f,0))*RY(e.yaw)*T(0,0,-dshk::STANDOFF)*RX(e.operatorPitch);
            grip=mount.transformPoint({sg*.20f,0,.28f});curlAxis=mount.transformDir({0,1,0});
        }
        if(graph&&bp.handW[side]>0) {      // ledge, rungs, water or the pumping arm
            grip=lerp(grip,body.transformPoint(bp.hand[side]),bp.handW[side]);
            pole=lerp(pole,rootBase.transformDir(Vec3(sg*.95f,-.15f,.30f)),bp.handW[side]);   // elbows out: no IK flip on the arm swing
            if(bp.handW[side]>.5f)curlAxis=rootBase.transformDir(Vec3(1,0,0));
        }
        Vec3 target = grip;
        if (c.dead) {
            float w = ease(tD / 0.5f);
            Vec3 flingL(sg * (0.30f + 0.28f * w), 0.40f - 0.34f - 0.08f * w, -0.10f - 0.30f * w * (c.dk == 1 ? -0.5f : 1.0f) + 0.1f * bump);
            if (c.dk == 2 && sg * sgnRoll < 0.0f)       // lying on the side: the lower arm folds under the chest instead of reaching into the ground
                flingL = lerp(flingL, Vec3(sg * 0.17f, 0.13f, -0.24f), w);
            Vec3 fling = torsoM.transformPoint(flingL);
            fling.y += 0.10f * bump * SC;
            target = lerp(grip, fling, w);
            curlAxis = torsoM.transformDir(Vec3(1, 0, 0));
        }
        if(e.rescuePose>0) {
            // One hand guards the injury; the other braces as the body settles.
            Vec3 guarded=torsoM.transformPoint(Vec3(sg*.17f,side==0?.20f:.08f,-.18f));
            target=lerp(target,guarded,smoothstepf(.35f,1,e.rescuePose));
        }
        Vec3 E, Wp, pp;
        Vec3 aim0 = normalize(target - S);
        Vec3 w0 = target - aim0 * (0.075f * SC);
        solveArm(S, w0, UARM * SC, FARM * SC, pole, E, Wp, pp);
        Vec3 fdir = normalize(Wp - E);
        // refine: put the fist centre on the grip
        Vec3 w1 = target - fdir * (0.075f * SC);
        solveArm(S, w1, UARM * SC, FARM * SC, pole, E, Wp, pp);
        fdir = normalize(Wp - E);
        Mat4 ua = basisBone(S, E - S, pp) * scaleM(SC, SC, SC);
        Mat4 fa = basisBone(E, Wp - E, pp) * scaleM(SC, SC, SC);
        emit(ua, P_UARM);
        emit(fa, P_FARM);
        Vec3 ax = curlAxis - fdir * dot(curlAxis, fdir);
        if (length2(ax) < 1e-5f) ax = pp;
        ax = normalize(ax);
        Vec3 yH = -fdir;
        Vec3 zH = cross(ax, yH);
        // keep the palm side toward the body-facing normal consistently
        Mat4 hm = fromAxes(ax, yH, zH, Wp) * scaleM(SC, SC, SC);
        emit(hm, P_FIST);
    }
}

} // namespace

BodyInput bodyInput(const Enemy& e) {
    BodyInput in;
    in.pos=e.pos;in.yaw=e.yaw;in.verticalSpeed=e.vel.y;in.aimPitch=e.operatorPitch;
    in.weapon=e.operatorWeapon;in.flags=e.presentation.flags;in.actionU=e.presentation.actionU;
    return in;
}

// ====================================================================== public API

EnemySurface enemySurfaceForSlot(int slot) {
    switch (slot) {
    case SL_SKIN:  return {0.82f, 0.025f};
    case SL_HELM:  return {0.68f, 0.08f};
    case SL_GUN:   return {0.44f, 0.25f};
    case SL_METAL: return {0.32f, 0.46f};
    case SL_BOOT: case SL_GLOVE: return {0.90f, 0.015f};
    default: return {0.94f, 0.02f};  // cloth, webbing and painted markings stay matte
    }
}

EnemyLook enemyLookFor(int faceId, float seed) {
    EnemyLook L;
    unsigned h = hashU((unsigned)(faceId * 7919 + (int)(seed * 977.0f) + 13));
    const LookDef& d = LOOKS[h % 8];
    L.col[SL_UNI] = d.uni;
    L.col[SL_UNI2] = d.uni2;
    L.col[SL_VEST] = d.vest;
    L.col[SL_HELM] = d.helm * 0.8f;
    L.col[SL_BOOT] = d.boot;
    float sk = 0.90f + 0.20f * hashf(h * 3 + 1);
    L.col[SL_SKIN] = Vec3(0.58f * sk, 0.44f * sk, 0.34f * sk);
    L.col[SL_GEAR] = Vec3(0.065f, 0.068f, 0.07f);
    L.col[SL_GLOVE] = Vec3(0.055f, 0.055f, 0.06f);
    L.col[SL_GUN] = Vec3(0.075f, 0.078f, 0.082f);
    L.col[SL_METAL] = Vec3(0.30f, 0.31f, 0.33f);
    L.bulk = 0.95f + 0.10f * hashf(h * 5 + 2);
    L.pack = (int)((h >> 8) % 3);
    return L;
}

float enemyScaleFor(int type, bool zombie, int zKind) {
    if (zombie) {
        switch (zKind) {
        case ZK_SPITTER: return 0.97f;
        case ZK_TANK: return 1.42f;
        case ZK_EXPLODER: return 1.10f;
        case ZK_CRAWLER: return 0.62f;
        case ZK_HOST: return 1.38f;
        case ZK_VOLATILE: return 1.05f;
        case ZK_ANCHOR: return 1.05f;
        case ZK_TELEPORTER: return 1.0f;
        default: return 1.0f;
        }
    }
    switch (type) {
    case ET_HEAVY: return 1.10f;
    case ET_BOSS: return 1.55f;
    case ET_RUSHER: return 0.97f;
    default: return 1.0f;
    }
}

// Type colours: soldiers keep the random camo of their face / seed unless the type has its own uniform.
EnemyLook enemyLookForEnemy(const Enemy& e) {
    EnemyLook L = enemyLookFor(e.faceId, e.seed);
    L.col[SL_ACCENT] = Vec3(0.80f, 0.20f, 0.10f);
    if (e.zombie) {
        switch (e.zKind) {
        case ZK_SPITTER:
            L.col[SL_SKIN] = Vec3(0.44f, 0.58f, 0.18f);
            L.col[SL_UNI] = Vec3(0.17f, 0.20f, 0.12f);
            L.col[SL_ACCENT] = Vec3(0.45f, 1.55f, 0.12f);
            break;
        case ZK_TANK:
            L.col[SL_SKIN] = Vec3(0.34f, 0.35f, 0.30f);
            L.col[SL_UNI] = Vec3(0.17f, 0.14f, 0.12f);
            L.col[SL_VEST] = Vec3(0.22f, 0.17f, 0.13f);      // rusted plates
            L.col[SL_METAL] = Vec3(0.30f, 0.22f, 0.16f);
            L.col[SL_ACCENT] = Vec3(1.4f, 0.35f, 0.08f);
            L.bulk = 1.12f;
            break;
        case ZK_EXPLODER:
            L.col[SL_SKIN] = Vec3(0.62f, 0.50f, 0.20f);
            L.col[SL_UNI] = Vec3(0.24f, 0.19f, 0.10f);
            L.col[SL_ACCENT] = Vec3(2.0f, 0.62f, 0.08f);
            L.col[SL_GEAR] = Vec3(0.20f, 0.14f, 0.08f);
            break;
        case ZK_CRAWLER:
            L.col[SL_SKIN] = Vec3(0.40f, 0.36f, 0.30f);      // dark, dirt-caked skin
            L.col[SL_UNI] = Vec3(0.18f, 0.15f, 0.12f);
            L.col[SL_ACCENT] = Vec3(0.90f, 0.30f, 0.10f);
            break;
        case ZK_HOST:
            L.col[SL_SKIN] = Vec3(0.55f, 0.50f, 0.35f);      // pale swollen skin
            L.col[SL_UNI] = Vec3(0.22f, 0.20f, 0.14f);
            L.col[SL_ACCENT] = Vec3(1.60f, 0.90f, 0.20f);
            L.bulk = 1.10f;
            break;
        case ZK_VOLATILE:
            L.col[SL_SKIN] = Vec3(0.55f, 0.35f, 0.15f);
            L.col[SL_UNI] = Vec3(0.24f, 0.16f, 0.08f);
            L.col[SL_ACCENT] = Vec3(2.20f, 0.35f, 0.05f);    // redder than the exploder
            L.col[SL_GEAR] = Vec3(0.20f, 0.14f, 0.08f);
            break;
        case ZK_ANCHOR:
            L.col[SL_SKIN] = Vec3(0.30f, 0.26f, 0.36f);
            L.col[SL_UNI] = Vec3(0.12f, 0.10f, 0.16f);       // dark violet
            L.col[SL_ACCENT] = Vec3(0.80f, 0.20f, 1.60f);
            break;
        case ZK_TELEPORTER:
            L.col[SL_SKIN] = Vec3(0.45f, 0.40f, 0.62f);
            L.col[SL_UNI] = Vec3(0.20f, 0.18f, 0.28f);
            L.col[SL_ACCENT] = Vec3(1.20f, 0.50f, 2.20f);
            break;
        default: break;
        }
        return L;
    }
    switch (e.type) {
    case ET_HEAVY:
        L.col[SL_UNI] = Vec3(0.13f, 0.14f, 0.16f); L.col[SL_UNI2] = Vec3(0.10f, 0.105f, 0.12f);
        L.col[SL_VEST] = Vec3(0.20f, 0.21f, 0.23f); L.col[SL_HELM] = Vec3(0.12f, 0.125f, 0.14f);
        L.col[SL_BOOT] = Vec3(0.05f, 0.05f, 0.055f); L.col[SL_GEAR] = Vec3(0.09f, 0.085f, 0.08f);
        L.col[SL_METAL] = Vec3(0.34f, 0.35f, 0.37f); L.col[SL_ACCENT] = Vec3(1.7f, 0.80f, 0.12f);
        L.bulk = 1.10f; L.pack = 0;
        break;
    case ET_SNIPER:
        L.col[SL_UNI] = Vec3(0.20f, 0.22f, 0.12f); L.col[SL_UNI2] = Vec3(0.17f, 0.17f, 0.09f);
        L.col[SL_VEST] = Vec3(0.16f, 0.15f, 0.09f); L.col[SL_HELM] = Vec3(0.23f, 0.22f, 0.11f);
        L.col[SL_BOOT] = Vec3(0.10f, 0.08f, 0.05f); L.col[SL_ACCENT] = Vec3(3.0f, 0.15f, 0.08f);
        L.bulk = 0.96f; L.pack = 0;
        break;
    case ET_RUSHER:
        L.col[SL_UNI] = Vec3(0.30f, 0.14f, 0.11f); L.col[SL_UNI2] = Vec3(0.12f, 0.12f, 0.13f);
        L.col[SL_VEST] = Vec3(0.30f, 0.14f, 0.11f); L.col[SL_BOOT] = Vec3(0.05f, 0.05f, 0.05f);
        L.col[SL_ACCENT] = Vec3(0.85f, 0.07f, 0.05f); L.col[SL_GLOVE] = Vec3(0.045f, 0.04f, 0.04f);
        L.bulk = 0.93f; L.pack = 0;
        break;
    case ET_MEDIC:
        L.col[SL_UNI] = Vec3(0.58f, 0.60f, 0.58f); L.col[SL_UNI2] = Vec3(0.45f, 0.47f, 0.46f);
        L.col[SL_VEST] = Vec3(0.78f, 0.79f, 0.77f); L.col[SL_HELM] = Vec3(0.80f, 0.80f, 0.78f);
        L.col[SL_BOOT] = Vec3(0.13f, 0.12f, 0.11f); L.col[SL_GEAR] = Vec3(0.26f, 0.30f, 0.24f);
        L.col[SL_ACCENT] = Vec3(0.88f, 0.05f, 0.04f);
        L.pack = 2;
        break;
    case ET_BOSS:
        L.col[SL_UNI] = Vec3(0.14f, 0.055f, 0.05f); L.col[SL_UNI2] = Vec3(0.09f, 0.04f, 0.04f);
        L.col[SL_VEST] = Vec3(0.09f, 0.085f, 0.09f); L.col[SL_HELM] = Vec3(0.07f, 0.065f, 0.07f);
        L.col[SL_BOOT] = Vec3(0.04f, 0.04f, 0.04f); L.col[SL_GEAR] = Vec3(0.06f, 0.05f, 0.05f);
        L.col[SL_METAL] = Vec3(0.40f, 0.36f, 0.34f); L.col[SL_ACCENT] = Vec3(3.2f, 0.28f, 0.10f);
        L.bulk = 1.12f; L.pack = 0;
        break;
    default: break;
    }
    if(e.operatorId<0 && !e.zombie && e.creature<0)L.col[SL_SKIN]=Vec3(.42f,.23f,.16f); // match the supplied portrait skin, in linear light
    if(e.worldWarFaction>=0)worldWarLook(L,e.worldWarFaction);
    else if (e.operatorId >= 0) applySkinLook(L, e.operatorId);
    if(e.huntHunter){
        L.col[SL_UNI]={.045f,.052f,.06f};L.col[SL_UNI2]={.035f,.04f,.045f};
        L.col[SL_VEST]={.085f,.095f,.105f};L.col[SL_HELM]={.12f,.135f,.15f};
        L.col[SL_GEAR]={.075f,.07f,.06f};L.col[SL_BOOT]={.035f,.03f,.025f};
        L.col[SL_METAL]={.28f,.30f,.32f};L.col[SL_ACCENT]={1,1,1};L.bulk=1.04f;L.pack=0;
    }
    if(e.juggernautArmor){
        const float intact=clampf(e.juggernautIntegrity,0,1),scorch=.60f+.40f*intact;
        L.col[SL_UNI]={.06f,.065f,.07f};L.col[SL_UNI2]={.035f,.04f,.045f};
        L.col[SL_VEST]=Vec3(.13f,.15f,.16f)*scorch;L.col[SL_HELM]=Vec3(.20f,.22f,.23f)*scorch;
        L.col[SL_GEAR]={.065f,.06f,.05f};L.col[SL_METAL]={.40f,.42f,.43f};
        L.col[SL_ACCENT]={1,1,1};L.bulk=1;L.pack=0;
    }
    return L;
}

// Four reference operators, with independent palettes and modeled head silhouettes.
void applySkinLook(EnemyLook& L, int skin) {
    const int id = skin >= 0 && skin < SKIN_COUNT ? skin : 0;
    static const Vec3 uniform[4] = {Vec3(.035f,.040f,.045f), Vec3(.085f,.090f,.052f), Vec3(.045f,.055f,.062f), Vec3(.145f,.120f,.075f)};
    static const Vec3 skinTone[4] = {Vec3(.57f,.43f,.33f), Vec3(.62f,.46f,.34f), Vec3(.60f,.43f,.31f), Vec3(.56f,.37f,.24f)};
    L.col[SL_UNI] = uniform[id]; L.col[SL_UNI2] = uniform[id] * .85f;
    L.col[SL_VEST] = uniform[id] * .60f; L.col[SL_HELM] = uniform[id] * 1.15f;
    L.col[SL_SKIN] = skinTone[id] * .60f; L.col[SL_GEAR] = Vec3(.065f,.063f,.052f);
    L.col[SL_BOOT] = Vec3(.075f,.064f,.050f); L.col[SL_GLOVE] = Vec3(.09f,.085f,.07f);
    L.col[SL_ACCENT] = Vec3(1,1,1); // facial detail colors live in the modeled vertices
    L.bulk = id == 3 ? .94f : 1.0f; L.pack = 0;
}

Vec3 enemyMuzzleWorld(const Enemy& e, float time) {
    Vec3 m = e.pos + Vec3(0, 1.3f, 0);
    poseEmit(e, time, false, nullptr, nullptr, &m);
    return m;
}

// Critically damped (zeta = 1) or under-damped (zeta < 1) spring: implicit integration, unconditionally stable, C1 continuous, so a target that jumps never pops the pose.
static inline void springCD(float& x, float& v, float target, float omega, float dt, float zeta = 1.0f) {
    float f = 1.0f + 2.0f * dt * zeta * omega, oo = omega * omega, hoo = dt * oo, hhoo = dt * hoo;
    float inv = 1.0f / (f + hhoo);
    float nx = (f * x + dt * v + hhoo * target) * inv;
    v = (v + hoo * (target - x)) * inv;
    x = nx;
}

void enemyAnimUpdate(Enemy& e, float dt, float time) {
    dt = clampf(dt, 1.0f / 240.0f, 0.1f);
    springCD(e.gunshipSit,e.gunshipSitV,e.gunshipOperator&&e.alive?1.f:0.f,10.f,dt);
    e.gunshipSit=clampf(e.gunshipSit,0,1);
    if (!(e.pos.x == e.pos.x) || !(e.pos.y == e.pos.y) || !(e.pos.z == e.pos.z)) e.pos = e.animPos;      // NaN guard: a bad position must never reach the pose
    if (!(e.yaw == e.yaw)) e.yaw = e.animYaw;
    e.animAge += dt;
    if (!e.animInit) {
        e.animInit = true;
        e.animPos = e.pos;
        e.animYaw = e.yaw;
        e.animPhase = e.walkPhase;
        e.animHitPrev = e.hitFlash;
        e.animAim = (e.passive || e.alive) ? 1.0f : 0.0f;
    }
    Vec3 d = e.pos - e.animPos;
    d.y = 0;
    e.animPos = e.pos;
    float dist = length(d);
    if (dist > 2.0f) dist = 0.0f, d = Vec3(0, 0, 0);          // teleport / relocation: no stride
    Vec3 vel = d / dt;
    float speed = length(vel);

    // turn rate of the body (smoothed) -> turn-in-place stepping
    float dyaw = e.yaw - e.animYaw;
    while (dyaw > PI) dyaw -= 2 * PI;
    while (dyaw < -PI) dyaw += 2 * PI;
    e.animYaw = e.yaw;
    e.animTurn += (dyaw / dt - e.animTurn) * std::min(1.0f, dt * 10.0f);

    // stride amplitude follows ground speed (step length ~ 0.45 + 0.17 v, like a person), feet shuffle when turning on the spot
    float ampT = 0.0f;
    if (e.alive && speed > 0.2f) ampT = smoothstepf(0.2f, 0.75f, speed) * clampf(0.42f + 0.19f * speed, 0.0f, 1.0f);
    float turnAmp = 0.0f;
    if (e.alive && speed < 0.7f) turnAmp = 0.45f * smoothstepf(0.6f, 1.8f, std::fabs(e.animTurn));
    ampT = std::max(ampT, turnAmp);
    e.animSpd += (ampT - e.animSpd) * std::min(1.0f, dt * 10.0f);

    // foot phase is driven by the distance actually travelled: one half-cycle (a step) per stride length,
    // stride = reach of the swinging leg, so the planted foot stays put on the ground (no skating)
    if (e.alive) {
        if (e.animPhase > 6283.0f) e.animPhase -= 6283.185f;
        float p0 = e.animPhase;
        float ampS = std::max(e.animSpd, 0.3f);
        const float STRIDE_FUDGE = 1.12f;     // D1: re-tuned from 0.97 with enemyFootSlideMetric (stance-foot world speed fell from ~15% to ~8% of walking speed)
        // the body mesh is also widened / lengthened by the look's bulk in the walking plane (scaleM(bulk*SC, SC, bulk*SC)), so the foot travels bulk x further per step
        const float bulk = enemyLookForEnemy(e).bulk;
        float stride = 2.0f * (THIGH + SHIN) * std::sin(0.60f * ampS) * STRIDE_FUDGE * (e.scale > 0.05f ? e.scale : 1.0f) * (bulk > 0.5f ? bulk : 1.0f);   // D1
        e.animPhase += dist * PI / stride;
        if (speed < 0.7f) e.animPhase += std::fabs(dyaw) * 1.7f * (1.0f - smoothstepf(0.3f, 0.7f, speed));
        int i0 = (int)std::floor((p0 - PI * 0.5f) / PI), i1 = (int)std::floor((e.animPhase - PI * 0.5f) / PI);
        if (i1 > i0 && e.animSpd > 0.18f && !(e.operatorId>=0&&e.operatorWeapon>=0&&!e.zombie)) e.animSteps += std::min(i1 - i0, 2);
    }

    Vec3 f(-std::sin(e.yaw), 0, -std::cos(e.yaw));
    Vec3 r(std::cos(e.yaw), 0, -std::sin(e.yaw));
    float fv = dot(vel, f), sv = dot(vel, r);
    if (speed > 0.4f) {
        float target = std::atan2(sv, fv);
        float dd = target - e.animDir;
        while (dd > PI) dd -= 2 * PI;
        while (dd < -PI) dd += 2 * PI;
        e.animDir += dd * std::min(1.0f, dt * 12.0f);
        while (e.animDir > PI) e.animDir -= 2 * PI;
        while (e.animDir < -PI) e.animDir += 2 * PI;
    } else {
        e.animDir *= std::max(0.0f, 1.0f - dt * 8.0f);
    }
    float leanT = clampf(sv * 0.045f, -0.16f, 0.16f);
    float leanFT = clampf(fv * 0.030f, -0.12f, 0.14f);
    springCD(e.animLean, e.animLeanV, leanT, 7.0f, dt);               // lean into strafing / acceleration: critically damped (no kink at the start / end of a move)
    springCD(e.animLeanF, e.animLeanFV, leanFT, 7.0f, dt);
    float aimT = (e.alive && (e.passive || e.burstLeft > 0 || e.muzzleFlash > 0.0f || e.reaction <= 0.0f || e.alertT > 0.0f)) ? 1.0f : 0.0f;
    if(e.operatorId>=0&&e.operatorWeapon>=0)aimT=!e.alive?0.f:((e.presentation.flags&WP_SPRINT)&&!(e.presentation.flags&WP_FIRE))?0.f:(e.presentation.flags&WP_AIM)?1.f:.7f;
    springCD(e.animAim, e.animAimV, aimT, 7.5f, dt);                   // weapon raise / lower blend
    e.animAim = clampf(e.animAim, 0.0f, 1.0f);
    float kickT = e.muzzleFlash > 0.0f ? 1.0f : 0.0f;                  // recoil: snaps up with the shot, then springs home with a small overshoot
    if (kickT > e.animKick) { e.animKick = kickT; e.animKickV = 0.0f; }
    else springCD(e.animKick, e.animKickV, 0.0f, 24.0f, dt, 0.55f);
    e.animKick = clampf(e.animKick, -0.35f, 1.0f);
    // melee swing length latch (progress = 1 - swingT / animSwMax)
    if (e.swingT > e.animSwPrev + 0.001f) e.animSwMax = e.swingT;
    e.animSwPrev = e.swingT;
    // zombie arm raise: hang while idle, reach out as it moves / hunts; critically damped so a state change never snaps the arms
    {
        float reachT = 0.0f;
        if (e.zombie && e.alive) {
            static const float RB[ZK_COUNT] = {0.90f, 0.30f, 0.55f, 0.50f, 0.35f, 0.75f, 0.0f, 0.60f, 0.45f, 0.95f, 0.65f};
            float base = RB[clampInt(e.zKind, 0, ZK_COUNT - 1)];
            reachT = base * (0.45f + 0.55f * smoothstepf(0.05f, 0.5f, e.animSpd));
            if (e.swingT > 0.0f || e.attackT > -0.6f) reachT = std::max(reachT, std::min(1.0f, base + 0.2f));
            if (e.passive && e.reaction < 90.0f) reachT *= 0.6f;      // (network clients mark replicas passive with reaction 99: they still act like live zombies)
        }
        springCD(e.animReach, e.animReachV, reachT, 6.0f, dt);
        e.animReach = clampf(e.animReach, -0.2f, 1.2f);
    }
    // head leads a turn, then settles (looks ahead of the body); the spine twists against it a little later (spring lag = secondary motion)
    springCD(e.animHdY, e.animHdYV, clampf(e.animTurn * 0.14f, -0.55f, 0.55f), 11.0f, dt, 0.7f);
    springCD(e.animSpY, e.animSpYV, clampf(-e.animTurn * 0.06f, -0.25f, 0.25f), 8.0f, dt, 0.8f);
    springCD(e.animHdP, e.animHdPV, 0.0f, 13.0f, dt, 0.5f);           // head follow-through after a hit
    // ground slope (sampled by the game) and soldier crouch / reload gesture
    springCD(e.animSlope, e.animSlopeV, clampf(e.animSlopeT, -0.6f, 0.6f), 9.0f, dt);
    {
        bool coverT = e.alive && !e.zombie && !e.passive && (e.ai == AI_HIDE || (e.ai == AI_TAKE_COVER && e.animSpd < 0.25f)) && e.type != ET_HEAVY && e.type != ET_BOSS;
        const bool crouchT=e.operatorId>=0&&e.operatorWeapon>=0?e.alive&&(e.presentation.flags&WP_CROUCH):coverT;
        springCD(e.animCrouch, e.animCrouchV, crouchT ? 1.0f : 0.0f, 8.0f, dt);
        e.animCrouch = clampf(e.animCrouch, 0.0f, 1.0f);
        e.animReloadT = std::max(0.0f, e.animReloadT - dt);
    }
    if (e.hitFlash > e.animHitPrev + 0.001f) {
        const float strength=e.flinch>0?e.flinch:.6f;
        e.animHdPV=clampf(e.animHdPV+2.4f*std::cos(e.flinchDir)*strength,-4.5f,4.5f);
        e.animSpYV=clampf(e.animSpYV+1.1f*std::sin(e.flinchDir)*strength,-2.f,2.f);
    }
    e.animHdP = clampf(e.animHdP, -0.6f, 0.6f);
    if (e.hitFlash > e.animHitPrev + 0.001f) e.animHit = 1.0f;
    e.animHitPrev = e.hitFlash;
    e.animHit = std::max(0.0f, e.animHit - dt * 3.2f);
    springCD(e.animHitS, e.animHitSV, e.animHit, 30.0f, dt, .78f);
    e.animHitS=clampf(e.animHitS,-.08f,1.05f);
    springCD(e.animSnapS, e.animSnapSV, e.headSnap, 38.0f, dt);
    if (e.alive && e.staggerT > 0.0f) e.animHit = std::max(e.animHit, std::min(1.0f, e.staggerT * 2.5f));   // D2: stagger holds the flinch pose and fades it out smoothly
    e.headSnap = std::max(0.0f, e.headSnap - dt * 4.5f);
    // minigun barrels: spin up while firing, wind down afterwards
    {
        const bool playerMinigun=e.operatorId>=0&&e.operatorWeapon==W_M134;
        float want=playerMinigun?(e.alive&&(e.presentation.flags&WP_FIRE)?62.f:0.f):
            (e.type == ET_HEAVY && e.alive && (e.burstLeft > 0 || e.muzzleFlash > 0.0f)) ? 38.0f : 0.0f;
        const float accel=playerMinigun?3.5f:7.f,decel=playerMinigun?1.1f:2.2f;
        e.spinV += (want - e.spinV) * std::min(1.0f, dt * (want > e.spinV ? accel : decel));
        e.spinT += e.spinV * dt;
        if (e.spinT > 6283.0f) e.spinT -= 6283.185f;
    }
    if(e.alive&&!e.zombie&&e.operatorId>=0&&e.operatorWeapon>=0) {   // operators: the locomotion body graph
        const float before=e.body.init?e.body.senderPhase:e.body.loco.gaitPhase;
        bodyUpdate(e.body,bodyInput(e),dt);
        const LocoState& s=e.body.loco;
        if(s.grounded&&s.state!=Loco::Slide&&s.state!=Loco::Mantle&&e.body.speed>.5f)e.animSteps+=bodyFootfalls(before,e.body.senderPhase);
    }
}

// The first visible operator must not import/build the whole shared body rig or
// decode a new face texture in the middle of a match. Called with a current GL
// context while the loading card is visible; headless tests retain lazy builds.
void prepareActorAssets() {
    GLint texture=0,unpack=4,vao=0,arrayBuffer=0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack);
    glGetIntegerv(0x85B5,&vao);         // GL_VERTEX_ARRAY_BINDING
    glGetIntegerv(0x8894,&arrayBuffer); // GL_ARRAY_BUFFER_BINDING
    const float previousDetail=mp::g_detail;
    const bool timing=getenv("MW4_PERF")!=nullptr||benchActive();
    LARGE_INTEGER start{},end{},frequency{};
    if(timing){QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);}
    buildEnemyMeshes();
    if(timing) {
        QueryPerformanceCounter(&end);
        logLine("actor-assets: phase=loading rig=%.2f ms",1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart);
    }
    // Four operator heads plus Farah's separately mapped wrap; these are the
    // exact same cached surfaces used by remote players, NPCs and WWII models.
    for(int surface=0;surface<5;surface++) {
        if(timing)QueryPerformanceCounter(&start);
        const GLuint textureId=operatorHeadTexture(surface);
        if(timing) {
            QueryPerformanceCounter(&end);
            logLine("actor-assets: phase=loading surface=%d ready=%d %.2f ms",surface,textureId?1:0,
                    1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart);
        }
    }
    mp::g_detail=previousDetail;
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER,arrayBuffer);
    glBindTexture(GL_TEXTURE_2D,texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpack);
}

void enemyEmitParts(const Enemy& e, float time, bool faceFallback,
                    const std::function<void(const Mat4&, int)>& part) {
    if(e.creature>=0) {extractionEmitParts(e,time,part);return;}
    poseEmit(e, time, faceFallback, &part, nullptr);
}

Mat4 enemyHeadMatrix(const Enemy& e, float time) {
    Mat4 m;
    poseEmit(e, time, false, nullptr, &m);
    return m;
}

void enemyDrawMesh(int id) {
    if(id>=EXTRACTION_MESH_ID && id<EXTRACTION_MESH_ID+XC_COUNT*8) {extractionDrawMesh(id);return;}
    if(id>=SIGNATURE_WORLD_ID && id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3) { drawSignatureWorldMesh((id-SIGNATURE_WORLD_ID)/3,(id-SIGNATURE_WORLD_ID)%3); return; }
    if (id < 0 || id >= P_COUNT * SL_COUNT) return;
    g_parts[id / SL_COUNT][id % SL_COUNT].draw();
}
int enemyMeshSlot(int id) { if(id>=WORLD_WEAPON_ID&&id<WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE)return SL_GUN; if(id>=EXTRACTION_MESH_ID && id<EXTRACTION_MESH_ID+XC_COUNT*8) return (id-EXTRACTION_MESH_ID)%8==5?SL_ACCENT:SL_SKIN; return id>=SIGNATURE_WORLD_ID && id<SIGNATURE_WORLD_ID+SIGNATURE_COUNT*3 ? SL_GUN : id % SL_COUNT; }
GLuint operatorHeadTextureForMesh(int id) {
    int part=id/SL_COUNT;
    if(id>=0 && part==P_HEAD && id%SL_COUNT==SL_SKIN)return operatorHeadTexture(2);
    if(id>=0 && id%SL_COUNT==SL_SKIN && (part==P_WW_ALLIES||part==P_WW_AXIS))return operatorHeadTexture(2);
    if(id>=0 && part==P_OP_FARAH && id%SL_COUNT==SL_HELM) return operatorHeadTexture(4);
    return id >= 0 && id%SL_COUNT == SL_SKIN && part >= P_OP_GHOST && part <= P_OP_FARAH
        ? operatorHeadTexture(part-P_OP_GHOST) : 0;
}

// How far the resting corpse of `e` (final pose of its death animation) pokes below the ground plane through its feet
// (backpack / flung limbs). enemyDeathReact adds it to deathLift so the body lies on its gear instead of sinking in.
float enemyRestSink(const Enemy& e) {
    buildEnemyMeshes();
    Enemy t = e;
    t.alive = false;
    t.deathTime = 2.0f;
    t.deathLift = 0.0f;
    t.deathTilt = 0.0f;
    t.pos = Vec3(0, 0, 0);
    float lo = 1e9f;
    std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
        int part = id / SL_COUNT, slot = id % SL_COUNT;
        if (id >= P_COUNT * SL_COUNT || part == P_RIFLE || part == P_SMG || part == P_SHOTGUN || part == P_SNIPER || part == P_MINIGUN || part == P_MGBARRELS || part == P_KNIFE) return;
        for (const Vec3& v : g_pv[part][slot]) lo = std::min(lo, m.transformPoint(v).y);
    };
    poseEmit(t, 0.0f, false, &cb, nullptr);
    return lo < 0.0f ? -lo : 0.0f;
}

// Foot-slide metric (D1, headless): walks a body of `type` at constant `speed` through enemyAnimUpdate and returns the mean
// world speed (m/s) of a flat-planted ankle; maxOut gets the worst sample, samplesOut the number of planted samples.
static float footSlideImpl(Enemy e, float speed, float* maxOut, int* samplesOut);
static bool isBootMesh(int id) {
    if (id < 0 || id >= P_COUNT * SL_COUNT || id % SL_COUNT != SL_BOOT) return false;
    int part = id / SL_COUNT;
    return part == P_BOOT || part == P_OP_BOOT;
}
float enemyFootSlideMetric(int type, float speed, float* maxOut, int* samplesOut) {
    Enemy e;
    e.type = type;
    e.scale = enemyScaleFor(type, false, 0);
    e.seed = 2.1f;
    return footSlideImpl(e, speed, maxOut, samplesOut);
}
// Same measurement for a zombie kind (every kind walks through the same stride-matched gait; arms / torso / head personality must not skate the feet)
float enemyFootSlideMetricZ(int zKind, float speed, float seed, float* maxOut, int* samplesOut) {
    Enemy e;
    e.zombie = true;
    e.zKind = zKind;
    e.scale = enemyScaleFor(0, true, zKind);
    e.seed = seed;
    e.passive = true;
    return footSlideImpl(e, speed, maxOut, samplesOut);
}
static float footSlideImpl(Enemy e, float speed, float* maxOut, int* samplesOut) {
    buildEnemyMeshes();
    e.pos = Vec3(0, 0, 0);
    e.yaw = 0;
    e.alive = true;
    const float dt = 1.0f / 60.0f;
    // record the two ankle positions (world space) every frame
    std::vector<Vec3> ank[2];
    for (int f = 0; f < 240; f++) {
        e.pos.z -= speed * dt;
        enemyAnimUpdate(e, dt, f * dt);
        int bi = 0;
        Vec3 cur[2];
        std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
            if (!isBootMesh(id) || bi > 1) return;
            cur[bi++] = m.transformPoint(Vec3(0, 0, 0));
        };
        poseEmit(e, f * dt, false, &cb, nullptr);
        if (bi == 2) { ank[0].push_back(cur[0]); ank[1].push_back(cur[1]); }
    }
    float sum = 0, mx = 0;
    int cnt = 0;
    for (int k = 0; k < 2; k++) {
        if (ank[k].size() < 120) continue;
        // a walking foot is on the ground about half the time: the slowest 35% of frames of each foot are its stance phase,
        // and its world speed there is the slide (a perfectly planted foot reads 0)
        std::vector<float> sp;
        for (size_t i = 61; i < ank[k].size(); i++) {
            float dx = ank[k][i].x - ank[k][i - 1].x, dz = ank[k][i].z - ank[k][i - 1].z;
            sp.push_back(std::sqrt(dx * dx + dz * dz) / dt);
        }
        std::sort(sp.begin(), sp.end());
        size_t n = (size_t)(sp.size() * 0.35f);
        for (size_t i = 0; i < n; i++) { sum += sp[i]; mx = std::max(mx, sp[i]); cnt++; }
    }
    if (maxOut) *maxOut = mx;
    if (samplesOut) *samplesOut = cnt;
    return cnt ? sum / cnt : 0.0f;
}

// Ground contact self test (MW4_GROUNDTEST=1, runs in enemyDebugLineup): lowest mesh point of the body (without guns) over a walk
// cycle and for the three death poses at rest, on flat ground at y = 0. Positive = floating, negative = sunk into the floor.
void enemyPoseGroundTest() {
    buildEnemyMeshes();
    auto lowest = [&](const Enemy& e, float time) {
        float lo = 1e9f, hi = -1e9f;
        std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
            int part = id / SL_COUNT, slot = id % SL_COUNT;
            if (id >= P_COUNT * SL_COUNT || part == P_RIFLE || part == P_SMG || part == P_SHOTGUN || part == P_SNIPER || part == P_MINIGUN || part == P_MGBARRELS || part == P_KNIFE) return;
            for (const Vec3& v : g_pv[part][slot]) { float y = m.transformPoint(v).y; lo = std::min(lo, y); hi = std::max(hi, y); }
        };
        poseEmit(e, time, false, &cb, nullptr);
        return std::make_pair(lo, hi);
    };
    // foot skating: walk a body at constant speed through enemyAnimUpdate and measure how fast a planted ankle (y near the floor) moves in the world
    for (int ti = 0; ti < 3; ti++) {
        int tt = ti == 0 ? ET_RIFLEMAN : (ti == 1 ? ET_HEAVY : ET_BOSS);
        for (float v : {1.2f, 2.5f, 4.0f}) {
            Enemy e;
            e.type = tt;
            e.scale = enemyScaleFor(tt, false, 0);
            e.seed = 2.1f;
            e.pos = Vec3(0, 0, 0);
            e.yaw = 0;
            e.alive = true;
            const float dt = 1.0f / 60.0f;
            Vec3 prevA[2], curA[2];
            bool havePrev = false;
            float sumSlide = 0, maxSlide = 0;
            int cnt = 0;
            for (int f = 0; f < 240; f++) {
                e.pos.z -= v * dt;                                   // walks along -Z = its own forward
                enemyAnimUpdate(e, dt, f * dt);
                int bi = 0;
                std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
                    if (!isBootMesh(id) || bi > 1) return;
                    curA[bi++] = m.transformPoint(Vec3(0, 0, 0));
                };
                poseEmit(e, f * dt, false, &cb, nullptr);
                if (havePrev && f > 60)
                    for (int k = 0; k < 2; k++)
                        if (std::fabs(curA[k].y - ANKLE * e.scale) < 0.008f * e.scale && std::fabs(prevA[k].y - ANKLE * e.scale) < 0.008f * e.scale) {      // flat on the floor in both frames
                            float sl = std::sqrt((curA[k].x - prevA[k].x) * (curA[k].x - prevA[k].x) + (curA[k].z - prevA[k].z) * (curA[k].z - prevA[k].z)) / dt;
                            sumSlide += sl; maxSlide = std::max(maxSlide, sl); cnt++;
                        }
                prevA[0] = curA[0]; prevA[1] = curA[1]; havePrev = true;
            }
            logLine("FOOTSLIDE type %d walking %.1f m/s: planted ankle moves %.2f m/s on average (max %.2f) over %d samples", tt, v, cnt ? sumSlide / cnt : 0.0f, maxSlide, cnt);
        }
    }
    int types[4] = {ET_RIFLEMAN, ET_HEAVY, ET_RUSHER, ET_BOSS};
    for (int ti = 0; ti < 4; ti++) {
        Enemy e;
        e.type = types[ti];
        e.scale = enemyScaleFor(e.type, false, 0);
        e.seed = 1.3f;
        e.pos = Vec3(0, 0, 0);
        e.animInit = true;
        // walk cycle: lowest point per phase
        float wmin = 1e9f, wmax = -1e9f;
        for (int i = 0; i < 24; i++) {
            e.animSpd = 0.8f; e.animPhase = i * (PI * 2.0f / 24.0f);
            auto lh = lowest(e, 0.0f);
            wmin = std::min(wmin, lh.first); wmax = std::max(wmax, lh.first);
        }
        logLine("GROUNDTEST type %d walk: lowest point over the cycle %.3f .. %.3f (0 = on the floor)", e.type, wmin, wmax);
        e.animSpd = 0; e.animPhase = 0;
        auto st = lowest(e, 0.0f);
        logLine("GROUNDTEST type %d stand: lowest %.3f height %.2f", e.type, st.first, st.second);
        e.alive = false;
        for (int k = 0; k < 3; k++) {
            e.deathKind = k;
            for (int side = 0; side < 2; side++) {
                e.deathRoll = side ? -0.25f : 0.25f;
                e.deathTime = 2.0f;
                e.deathLift = 0.0f;
                auto r0 = lowest(e, 0.0f);
                e.deathLift = enemyRestSink(e);            // what enemyDeathReact applies
                auto r = lowest(e, 0.0f);
                logLine("GROUNDTEST type %d death%d roll %+.2f at rest: lowest %.3f (without fit %.3f) highest %.3f", e.type, k, e.deathRoll, r.first, r0.first, r.second);
            }
        }
    }
}

// ====================================================================== face patch
void buildFacePatch(MeshBuilder& b, float u0, float v0, float u1, float v1) {
    static MeshBuilder anatomical;
    static bool attempted=false;
    if(!attempted){attempted=true;loadOperatorHead(anatomical,2);}
    if(!anatomical.indices.empty()) {
        for(size_t t=0;t<anatomical.indices.size();t+=3) {
            Vertex tri[3]={anatomical.vertices[anatomical.indices[t]],anatomical.vertices[anatomical.indices[t+1]],anatomical.vertices[anatomical.indices[t+2]]};
            Vec3 center=(tri[0].pos+tri[1].pos+tri[2].pos)/3.f;
            if(center.z>-.025f||center.y<.005f||center.y>.34f)continue;
            uint32_t first=(uint32_t)b.vertices.size();
            for(auto& v:tri){
                float u=clampf(.5f-v.pos.x/.285f,.004f,.996f),fv=clampf((.325f-v.pos.y)/.315f,.004f,.996f);
                v.pos+=v.normal*.0018f;v.uv=Vec2(lerpf(u0,u1,u),lerpf(v0,v1,fv));v.color=Vec3(1);b.vertices.push_back(v);
            }
            b.indices.insert(b.indices.end(),{first,first+1,first+2});
        }
        return;
    }

    // Keep the expressive face inside the helmet opening instead of wrapping across its sides.
    const Vec3 center(0, 0.182f, -0.018f);
    const Vec3 R(0.163f, 0.190f, 0.190f);
    const float thMax = 0.98f, phMax = 0.87f;
    const int NU = 40, NV = 30;
    uint32_t base = (uint32_t)b.vertices.size();
    for (int j = 0; j <= NV; j++) {
        float fv = (float)j / NV;
        float ph = lerpf(phMax, -phMax, fv);     // top -> bottom
        for (int i = 0; i <= NU; i++) {
            float fu = (float)i / NU;
            float th = lerpf(thMax, -thMax, fu); // +x side first (viewer's left) -> uv.u grows toward viewer's right
            Vec3 dir(std::cos(ph) * std::sin(th), std::sin(ph), -std::cos(ph) * std::cos(th));
            Vertex v;
            v.pos = center + Vec3(dir.x * R.x, dir.y * R.y, dir.z * R.z);
            Vec3 n(dir.x / R.x, dir.y / R.y, dir.z / R.z);
            v.normal = normalize(n);
            v.uv = Vec2(lerpf(u0, u1, fu), lerpf(v0, v1, fv));
            v.color = Vec3(1, 1, 1);
            b.vertices.push_back(v);
        }
    }
    for (int j = 0; j < NV; j++)
        for (int i = 0; i < NU; i++) {
            uint32_t a = base + j * (NU + 1) + i;
            addTriFix(b, a, a + 1, a + NU + 2);
            addTriFix(b, a, a + NU + 2, a + NU + 1);
        }
}

// Expression of the enemy face sheet (assets/faces.png, ids 0..19: 0 taunt 1 shout 2 cool 3 confused 4 smile 5 aiming 6 shot 7/8/9 dead 10 rage
// 11 surprised 12 sneaky 13 laugh 14 drinking 15 sleeping 16 insult 17 scared 18 sad 19 final boss). Pure function of locally derived animation state
// plus the synced base face / health / alive flags, so host and clients pick the same face; e.faceId stays the seeded base look.
int enemyFaceFor(const Enemy& e) {
    int base = clampInt(e.faceId, 0, 19);
    if (!e.alive) return (base >= 7 && base <= 9) || base == 10 || base == 16 || base == 19 ? base : 7 + (int)(hashU((unsigned)(e.seed * 331.0f)) % 3u);
    if(e.passive)return base; // passive preview/training targets retain their authored expression
    if (!e.zombie && e.type == ET_BOSS) return e.animHit > 0.45f ? 6 : (e.alertT > 0.0f || e.atkT > 0.0f ? 10 : 19);
    if (e.animHit > 0.45f) return 6;                                             // shot / hurt
    if (e.zombie) {
        if (e.swingT > 0.0f) return 1;                                           // shouting as it strikes
        return base;
    }
    if (e.alertT > 0.0f) return 11;                                              // first sight: surprised
    float hp = e.maxHealth > 0.0f ? e.health / e.maxHealth : 1.0f;
    if (e.animKick > 0.15f) return hp < 0.3f ? 10 : 1;                           // firing: shout (rage when badly hurt)
    if (e.animAim > 0.65f) return hp < 0.3f ? 17 : 5;                            // aiming (scared when nearly dead)
    if (e.passive && e.animAim < 0.1f && e.animSpd < 0.1f) return 15 - 3 * (int)(hashU((unsigned)(e.seed * 77.0f)) & 1u);   // unaware idle: sleeping / sneaky
    return base;
}

// Pose signature for headless tests: every emitted part's origin and a point 0.3 m down its local -Y (limb direction) in world space.
// Two consecutive frames of a continuous animation differ by a bounded amount in every entry.
void enemyPoseSignature(const Enemy& e, float time, std::vector<Vec3>& out, std::vector<int>* partIds) {
    buildEnemyMeshes();
    out.clear(); if (partIds) partIds->clear();
    std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
        if (id >= P_COUNT * SL_COUNT) return;
        int part = id / SL_COUNT, slot = id % SL_COUNT;
        if (slot != SL_UNI && slot != SL_SKIN && slot != SL_BOOT) return;       // one entry per limb part is enough (skip the extra material slots)
        if (part == P_RIFLE || part == P_SMG || part == P_SHOTGUN || part == P_SNIPER || part == P_MINIGUN || part == P_MGBARRELS || part == P_KNIFE) return;
        if (partIds) { partIds->push_back(part); partIds->push_back(part); }
        out.push_back(m.transformPoint(Vec3(0, 0, 0)));
        out.push_back(m.transformPoint(Vec3(0, -0.3f, 0)));
    };
    poseEmit(e, time, false, &cb, nullptr);
}

// Headless: lowest boot ankle above a plane that rises `slope` per metre along world -Z (the walk direction of the tests); ~0 when a foot is planted.
float enemyAnkleGroundGap(const Enemy& e, float time, float slope) {
    buildEnemyMeshes();
    float lowest = 1e9f;
    int bi = 0;
    std::function<void(const Mat4&, int)> cb = [&](const Mat4& m, int id) {
        if (!isBootMesh(id) || bi > 1) return;
        bi++;
        Vec3 a = m.transformPoint(Vec3(0, 0, 0));
        lowest = std::min(lowest, a.y - ANKLE * (e.scale > 0.05f ? e.scale : 1.0f) - slope * -a.z);
    };
    poseEmit(e, time, false, &cb, nullptr);
    return lowest;
}
