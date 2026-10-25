// Procedural soldier model: smooth capsule/loft body parts, a small skeleton with IK arms,
// walk / aim / strafe / hit / death animation, and a curved face patch for the face sheet.
#include "game.h"
#include "models.h"
#include "models_prims.h"

#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>

using namespace mp;

namespace {

enum Part {
    P_PELVIS = 0, P_TORSO, P_HEAD, P_FACEFALL, P_UARM, P_FARM, P_THIGH, P_SHIN, P_BOOT,
    P_FIST, P_RIFLE, P_PACK1, P_PACK2, P_COUNT
};

const float THIGH = 0.43f, SHIN = 0.415f, ANKLE = 0.085f;
const float UARM = 0.29f, FARM = 0.265f;

Mesh g_parts[P_COUNT][SL_COUNT];
bool g_built = false;

void buildEnemyMeshes() {
    mp::g_detail = 0.6f;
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
            ellipsoid(U, T(sgn * 0.245f, 0.40f, 0), Vec3(0.072f, 0.078f, 0.072f), W, 16, 10);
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
        capsule(mb[P_THIGH][SL_UNI2], Vec3(0, 0, 0), Vec3(0, -THIGH, 0), 0.090f, 0.062f, W, 16, 0.04f, 1.0f, 1.0f, Vec3(0, 0, 1));
        pillow(mb[P_THIGH][SL_UNI2], T(0, -0.19f, -0.07f), Vec3(0.085f, 0.11f, 0.04f), W, 0.012f, 4.0f);
        capsule(mb[P_SHIN][SL_UNI2], Vec3(0, 0, 0), Vec3(0, -SHIN, 0), 0.064f, 0.052f, W, 16, 0.03f, 1.0f, 1.0f, Vec3(0, 0, 1));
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
        capsule(mb[P_UARM][SL_UNI], Vec3(0, 0, 0), Vec3(0, -UARM, 0), 0.058f, 0.047f, W, 14, 0.05f, 1.0f, 1.0f, Vec3(0, 0, 1));
        capsule(mb[P_FARM][SL_UNI], Vec3(0, 0, 0), Vec3(0, -FARM, 0), 0.048f, 0.037f, W, 14, 0.03f, 1.0f, 1.0f, Vec3(0, 0, 1));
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
            Sec(0.115f, .184f, .200f, 0, 0.025f, 2.0f, 0.8f), Sec(0.17f, .198f, .212f, 0, 0.022f, 2.0f),
            Sec(0.27f, .202f, .218f, 0, 0.019f, 2.0f), Sec(0.36f, .186f, .202f, 0, 0.014f, 2.0f),
            Sec(0.415f, .140f, .150f, 0, 0.010f), Sec(0.445f, .080f, .088f, 0, 0.009f),
            Sec(0.458f, .035f, .040f, 0, 0.008f), Sec(0.462f, .0012f, .0012f, 0, 0.008f)}, 28, W, 0.3f, false, false);
        auto& G = mb[P_HEAD][SL_GEAR];
        extrudeAxis(G, Vec3(0, 0, 0), Y, X, Z, {
            Sec(0.117f, .190f, .206f, 0, 0.025f), Sec(0.148f, .202f, .218f, 0, 0.023f)}, 28, W, 0.3f, true, true);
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

    for (int p = 0; p < P_COUNT; p++)
        for (int s = 0; s < SL_COUNT; s++)
            if (!mb[p][s].indices.empty()) g_parts[p][s] = mb[p][s].build();
    mp::g_detail = 1.0f;
    {
        int mult[P_COUNT] = {1, 1, 1, 0, 2, 2, 2, 2, 2, 2, 1, 0, 0};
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
            static const char* names[] = {"walk", "aim", "low", "hit", "strafe", "back", "death", "death1", "death2", "run"};
            for (int i = 0; i < 10; i++) if (!strcmp(p, names[i])) d.mode = i;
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
};

Ctl makeCtl(const Enemy& e, float time) {
    Ctl c;
    c.dead = !e.alive;
    c.t = e.deathTime;
    c.amp = e.animSpd; c.phase = e.animPhase; c.dirA = e.animDir;
    c.lean = e.animLean; c.leanF = e.animLeanF; c.aim = e.animAim; c.kick = e.animKick; c.hit = e.animHit;
    c.time = time; c.seed = e.seed; c.roll = e.deathRoll;
    if (e.deathKind >= 0) {
        c.dk = e.deathKind % 3;
    } else {
        c.dk = ((int)(e.seed * 5.3f + e.deathRoll * 11.0f + 7.0f)) % 3;
        if (c.dk < 0) c.dk = -c.dk;
    }
    c.hitAmt = e.flinch; c.hitBx = std::sin(e.flinchDir); c.hitBz = std::cos(e.flinchDir);
    c.headSnap = e.headSnap;
    c.limp = clampf(e.legHitT * 2.2f, 0.0f, 1.0f);
    c.alert = clampf(e.alertT / 0.34f, 0.0f, 1.0f);
    c.dLift = e.deathLift; c.dTilt = e.deathTilt;
    if (e.alive == false && e.deathTime > 26.0f) c.sink = smoothstepf(26.0f, 39.0f, e.deathTime) * 0.95f;
    c.flash = e.muzzleFlash;
    c.pos = e.pos; c.yaw = e.yaw;
    c.pos.y -= c.sink;
    DebugPose& d = dbg();
    if (d.mode >= 0) {
        c.dead = false;
        switch (d.mode) {
            case 0: c.amp = 0.8f; c.phase = time * 6.0f + e.seed * 2.0f; c.aim = 0.0f; break;   // walk
            case 9: c.amp = 1.0f; c.phase = time * 8.0f + e.seed * 2.0f; c.aim = 1.0f; break;   // run + aim
            case 1: c.amp = 0.0f; c.aim = 1.0f; break;
            case 2: c.amp = 0.0f; c.aim = 0.0f; break;
            case 3: c.amp = 0.0f; c.aim = 1.0f; c.hit = d.t; c.hitAmt = 1.0f; c.hitBz = 1.0f; break;
            case 4: c.amp = 0.7f; c.phase = time * 6.0f; c.dirA = 1.5f; c.lean = 0.14f; c.aim = 1.0f; break;
            case 5: c.amp = 0.7f; c.phase = time * 6.0f; c.dirA = 3.14f; c.aim = 1.0f; c.leanF = -0.1f; break;
            default: c.dead = true; c.t = d.t; c.dk = d.mode - 6; break;
        }
    }
    return c;
}

Mat4 scaleM(float x, float y, float z) { return Mat4::scaling(Vec3(x, y, z)); }

struct Fn { const std::function<void(const Mat4&, int)>* cb; };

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

void poseEmit(const Enemy& e, float time, bool faceFallback, const std::function<void(const Mat4&, int)>* cb,
              Mat4* headOut) {
    buildEnemyMeshes();
    Ctl c = makeCtl(e, time);
    EnemyLook L = enemyLookFor(e.faceId, e.seed);
    float sgnRoll = c.roll < 0 ? -1.0f : 1.0f;

    auto emit = [&](const Mat4& m, int part) {
        if (!cb) return;
        for (int s = 0; s < SL_COUNT; s++)
            if (g_parts[part][s].indexCount) (*cb)(m, part * SL_COUNT + s);
    };

    // ---------------- root (death: pivot about the feet)
    Mat4 rootBase = T(c.pos) * RY(c.yaw);
    Mat4 deathXf;
    float tD = c.t;
    float deathK = 0.0f;
    if (c.dead) {
        float u = clampf(tD / 0.80f, 0.0f, 1.0f);
        // the body comes to rest along the ground it lands on: dTilt > 0 = head end higher (ramp / stairs), dLift raises it clear of steps
        float thMax = PI * 0.5f - c.dTilt;
        float th = thMax * std::pow(u, 1.7f);
        if (tD > 0.80f) th += 0.07f * std::exp(-9.0f * (tD - 0.80f)) * std::sin((tD - 0.80f) * 22.0f);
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
            deathXf = T(0, lift, 0) * RY(sgnRoll * 1.1f * ease(u)) * RZ(sgnRoll * th);
        }
    }
    Mat4 body = rootBase * deathXf * scaleM(L.bulk, 1.0f, L.bulk);

    // ---------------- locomotion parameters
    float amp = c.dead ? 0.0f : c.amp;
    float aim = c.dead ? 0.0f : c.aim;
    float ph = c.phase;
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

    float bump = 0.0f;
    if (c.dead) {
        bump = std::sin(PI * clampf(tD / 0.95f, 0.0f, 1.0f));
        float settle = ease(tD / 1.0f);
        thL = (0.55f + 0.2f * (float)(c.dk == 1)) * bump - 0.10f * settle;
        thR = -0.25f * bump + 0.05f * settle * sgnRoll;
        kL = 0.10f + 1.05f * bump + 0.25f * settle;
        kR = 0.10f + 0.65f * bump + 0.10f * settle;
        dirA = 0.0f;
        splayL = 0.10f * settle; splayR = -0.12f * settle;
    }

    float dL = THIGH * std::cos(thL) + SHIN * std::cos(thL - kL);
    float dR = THIGH * std::cos(thR) + SHIN * std::cos(thR - kR);
    float pelvisY = ANKLE + std::max(dL, dR);
    float sway = 0.022f * amp * s;
    float pyaw = 0.11f * amp * s * swingSign;
    float proll = 0.035f * amp * co * swingSign + 0.07f * limp * limpSide;
    float hitK = c.hit * (c.hitAmt > 0.0f ? c.hitAmt : 0.6f);          // flinch strength (damage dependent)
    // push direction of the last hit in the enemy's frame (x right, z back); unknown -> a mild backwards flinch
    float hbx = c.hitAmt > 0.0f ? c.hitBx : (std::sin(c.seed * 12.9898f) < 0 ? -0.6f : 0.6f);
    float hbz = c.hitAmt > 0.0f ? c.hitBz : 0.8f;
    float startle = c.alert * (1.0f - c.alert) * 4.0f;                 // alert reaction: quick recoil as the player is noticed

    Mat4 pelvisM = body * T(sway, pelvisY, 0) * RY(pyaw) * RZ(proll);

    // legs
    struct Leg { float x, th, k, yaw, splay; };
    Leg legs[2] = {{0.105f, thR, kR, legYawR, splayR}, {-0.105f, thL, kL, legYawL, splayL}};
    for (int i = 0; i < 2; i++) {
        const Leg& lg = legs[i];
        Mat4 hip = pelvisM * T(lg.x, 0, 0) * RY(-dirA + lg.yaw * (1.0f - std::min(1.0f, amp * 1.4f))) * RZ(lg.splay * (lg.x > 0 ? -1.0f : 1.0f));
        Mat4 th = hip * RX(lg.th);
        Mat4 knee = th * T(0, -THIGH, 0) * RX(-lg.k);
        float shinFwd = lg.th - lg.k;
        float toe = shinFwd * 0.0f;
        float tl = lg.th;
        if (tl > 0) toe = tl * 0.30f * amp; else toe = tl * 0.55f * amp;
        if (c.dead) toe = -0.4f * ease(tD / 0.9f);
        Mat4 ankle = knee * T(0, -SHIN, 0) * RX(-shinFwd + toe);
        emit(th, P_THIGH);
        emit(knee, P_SHIN);
        emit(ankle, P_BOOT);
    }
    emit(pelvisM, P_PELVIS);

    // torso
    float twist = -1.5f * pyaw - 0.20f * aim + hitK * 0.38f * hbx;
    float pitchT = -c.leanF * 0.9f + 0.012f * breath - c.kick * 0.04f + hitK * 0.34f * hbz + 0.04f * amp * std::cos(2 * ph + 0.4f)
                   + 0.12f * startle;
    float rollT = -c.lean + 0.012f * std::sin(time2 * 1.1f + c.seed) - proll * 0.8f - hitK * 0.26f * hbx;
    if (c.dead) {
        float sb = ease(tD / 0.35f);
        pitchT += 0.45f * sb * (c.dk == 1 ? -1.0f : 1.0f) * 0.0f + (c.dk == 1 ? 0.55f : -0.45f) * ease(tD / 0.5f);
        twist += 0.5f * sgnRoll * sb;
        rollT += 0.20f * sgnRoll * ease(tD / 0.7f);
    }
    Mat4 torsoM = pelvisM * T(0, 0.02f, 0) * RY(twist) * RX(pitchT) * RZ(rollT);
    emit(torsoM, P_TORSO);
    if (L.pack == 1) emit(torsoM, P_PACK1);
    else if (L.pack == 2) emit(torsoM, P_PACK2);

    // head
    float hp = -pitchT * 0.8f + 0.015f * std::sin(time2 * 0.9f + c.seed) + hitK * 0.30f * hbz
               + c.headSnap * 0.75f * clampf(hbz * 1.6f, -1.0f, 1.0f) - 0.10f * startle;
    float hy = -twist * 0.55f + 0.14f * std::sin(time2 * 0.65f + c.seed * 3.0f) * (1.0f - 0.8f * aim);
    float hr = -rollT * 0.7f - 0.06f * aim;
    if (c.dead) {
        float lb = ease(tD / 0.6f);
        hp += (c.dk == 1 ? -0.5f : 0.55f) * lb; hr += 0.3f * sgnRoll * lb; hy += 0.35f * sgnRoll * lb;
    }
    Mat4 headM = torsoM * T(0, 0.51f, 0) * RX(hp) * RY(hy) * RZ(hr);
    emit(headM, P_HEAD);
    if (faceFallback) emit(headM, P_FACEFALL);
    if (headOut) *headOut = headM;
    if (!cb) return;

    // ---------------- rifle
    Mat4 rifleM;
    {
        Vec3 posA(0.168f, 0.355f, -0.295f), posL(0.085f, 0.175f, -0.225f);
        float yawA = 0.22f, yawL = 0.50f, pitA = 0.0f, pitL = -0.78f, rollA = 0.0f, rollL = 0.12f;
        float k = ease(aim);
        Vec3 rp = lerp(posL, posA, k);
        float ry = lerpf(yawL, yawA, k), rpit = lerpf(pitL, pitA, k), rrol = lerpf(rollL, rollA, k);
        rp.y += 0.010f * amp * std::sin(2 * ph + 0.5f) + 0.003f * breath;
        rp.x += 0.008f * amp * s;
        rp.z += 0.045f * c.kick;
        rpit += 0.07f * c.kick + hitK * 0.15f;
        Mat4 heldM = torsoM * T(rp) * RY(ry) * RX(rpit) * RZ(rrol);
        rifleM = heldM;
        if (c.dead) {
            Vec3 p0 = heldM.transformPoint(Vec3(0, 0, 0));
            float u = ease((tD - 0.10f) / 0.65f);
            float g = clampf((tD - 0.10f) / 0.5f, 0.0f, 1.0f);
            Vec3 rest = rootBase.transformPoint(Vec3(0.5f + 0.15f * c.roll, 0.04f, -0.35f - 0.2f * (float)c.dk));
            Vec3 pp = lerp(p0, rest, u);
            pp.y = lerpf(p0.y, 0.04f, g * g) + 0.10f * std::sin(PI * u);
            rifleM = T(pp) * RY(c.yaw + 0.5f * u + c.roll) * RX(0.2f * (1.0f - u)) * RZ(sgnRoll * 1.55f * u);
        }
    }
    emit(rifleM, P_RIFLE);
    if (c.flash > 0.0f && !c.dead && cb) {
        Mat4 fm = rifleM * T(0, 0.040f, -0.74f) * scaleM(0.13f, 0.13f, 0.34f);
        (*cb)(fm, ENEMY_FLASH_ID);
    }

    // ---------------- arms (2-bone IK onto the rifle; flung limp on death)
    for (int side = 0; side < 2; side++) {
        float sg = side == 0 ? 1.0f : -1.0f;   // +X = right
        Vec3 S = torsoM.transformPoint(Vec3(sg * 0.245f, 0.40f, 0.0f));
        Vec3 pole = torsoM.transformDir(Vec3(sg * 0.55f, -1.0f, 0.35f));
        Vec3 grip, curlAxis;
        if (side == 0) {
            grip = rifleM.transformPoint(Vec3(0.0f, -0.050f, 0.0f));
            curlAxis = rifleM.transformDir(Vec3(0, 1, 0));
        } else {
            grip = rifleM.transformPoint(Vec3(-0.002f, 0.032f, -0.305f));
            curlAxis = rifleM.transformDir(Vec3(0, 0, 1));
        }
        Vec3 target = grip;
        if (c.dead) {
            float w = ease(tD / 0.5f);
            Vec3 fling = torsoM.transformPoint(Vec3(sg * (0.30f + 0.28f * w), 0.40f - 0.34f - 0.08f * w, -0.10f - 0.30f * w * (c.dk == 1 ? -0.5f : 1.0f) + 0.1f * bump));
            fling.y += 0.10f * bump;
            target = lerp(grip, fling, w);
            curlAxis = torsoM.transformDir(Vec3(1, 0, 0));
        }
        Vec3 E, Wp, pp;
        Vec3 aim0 = normalize(target - S);
        Vec3 w0 = target - aim0 * 0.075f;
        solveArm(S, w0, UARM, FARM, pole, E, Wp, pp);
        Vec3 fdir = normalize(Wp - E);
        // refine: put the fist centre on the grip
        Vec3 w1 = target - fdir * 0.075f;
        solveArm(S, w1, UARM, FARM, pole, E, Wp, pp);
        fdir = normalize(Wp - E);
        Mat4 ua = basisBone(S, E - S, pp);
        Mat4 fa = basisBone(E, Wp - E, pp);
        emit(ua, P_UARM);
        emit(fa, P_FARM);
        Vec3 ax = curlAxis - fdir * dot(curlAxis, fdir);
        if (length2(ax) < 1e-5f) ax = pp;
        ax = normalize(ax);
        Vec3 yH = -fdir;
        Vec3 zH = cross(ax, yH);
        // keep the palm side toward the body-facing normal consistently
        Mat4 hm = fromAxes(ax, yH, zH, Wp);
        emit(hm, P_FIST);
    }
}

} // namespace

// ====================================================================== public API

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

void enemyAnimUpdate(Enemy& e, float dt, float time) {
    dt = clampf(dt, 1.0f / 240.0f, 0.1f);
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
        const float STRIDE_FUDGE = 0.97f;
        float stride = 2.0f * (THIGH + SHIN) * std::sin(0.60f * ampS) * STRIDE_FUDGE;
        e.animPhase += dist * PI / stride;
        if (speed < 0.7f) e.animPhase += std::fabs(dyaw) * 1.7f * (1.0f - smoothstepf(0.3f, 0.7f, speed));
        int i0 = (int)std::floor((p0 - PI * 0.5f) / PI), i1 = (int)std::floor((e.animPhase - PI * 0.5f) / PI);
        if (i1 > i0 && e.animSpd > 0.18f) e.animSteps += std::min(i1 - i0, 2);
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
    e.animLean += (leanT - e.animLean) * std::min(1.0f, dt * 6.0f);
    e.animLeanF += (leanFT - e.animLeanF) * std::min(1.0f, dt * 6.0f);
    float aimT = (e.alive && (e.passive || e.burstLeft > 0 || e.muzzleFlash > 0.0f || e.reaction <= 0.0f || e.alertT > 0.0f)) ? 1.0f : 0.0f;
    e.animAim += (aimT - e.animAim) * std::min(1.0f, dt * 5.0f);
    float kickT = e.muzzleFlash > 0.0f ? 1.0f : 0.0f;
    if (kickT > e.animKick) e.animKick = kickT;
    else e.animKick = std::max(0.0f, e.animKick - dt * 9.0f);
    if (e.hitFlash > e.animHitPrev + 0.001f) e.animHit = 1.0f;
    e.animHitPrev = e.hitFlash;
    e.animHit = std::max(0.0f, e.animHit - dt * 3.2f);
    e.headSnap = std::max(0.0f, e.headSnap - dt * 4.5f);
}

void enemyEmitParts(const Enemy& e, float time, bool faceFallback,
                    const std::function<void(const Mat4&, int)>& part) {
    poseEmit(e, time, faceFallback, &part, nullptr);
}

Mat4 enemyHeadMatrix(const Enemy& e, float time) {
    Mat4 m;
    poseEmit(e, time, false, nullptr, &m);
    return m;
}

void enemyDrawMesh(int id) {
    if (id < 0 || id >= P_COUNT * SL_COUNT) return;
    g_parts[id / SL_COUNT][id % SL_COUNT].draw();
}
int enemyMeshSlot(int id) { return id % SL_COUNT; }

// ====================================================================== face patch
void buildFacePatch(MeshBuilder& b, float u0, float v0, float u1, float v1) {
    const Vec3 center(0, 0.232f, -0.002f);
    const Vec3 R(0.228f, 0.254f, 0.220f);
    const float thMax = 1.00f, phMax = 0.90f;
    const int NU = 28, NV = 22;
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
