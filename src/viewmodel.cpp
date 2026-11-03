// First-person weapon handling: reload animation (hand / magazine keyframe tracks driven by the reload phase
// machine in weapon_logic.cpp), critically-damped viewmodel springs (sway, kick, bob, sprint, landing, wall),
// muzzle / ejection port transforms, dropped magazines and the viewmodel draw call.
#include "game.h"
#include "models.h"
#include "weapon_logic.h"
#include "viewhand.h"
#include "pvp_drone_model.h"
#include "armory_preview.h"
#include "armory_game.h"
GLuint viewHandGloveTex();
GLuint camoTextureId(int);

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

namespace {

const float INSPECT_TIME = 2.8f;   // weapon inspect (I) length in seconds
// Katana hands (gun space, handle axis = Z, tsuba at z -0.15, kashira cap at z +0.09..+0.11). Fist width along the handle is ~5 cm.
const float KATANA_LEFT_Z = 0.062f;      // pommel hand: covers z 0.035..0.09, flush with the cap
const float KATANA_RIGHT_Z = -0.112f;    // guard hand: covers z -0.14..-0.085, a finger-width behind the tsuba
const float KATANA_HAND_S = 0.82f;       // finger ring sized for the ~4 cm tsuka (rifle hands are 1.22)
const float KATANA_LEFT_SCALE = 0.82f / 1.22f;   // the shared left-hand mesh is built at 1.22
// ------------------------------------------------------------------ math helpers
inline float sm01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

// exact critically damped spring step
void spring(float& x, float& v, float target, float omega, float dt) {
    float dx = x - target;
    float e = std::exp(-omega * dt);
    float b = v + omega * dx;
    x = target + (dx + b * dt) * e;
    v = (v - omega * b * dt) * e;
}

Mat4 rotAxisAngle(const Vec3& ax, float a) {
    Vec3 n = normalize(ax);
    float c = std::cos(a), s = std::sin(a), t = 1.0f - c;
    Mat4 r;
    r.m[0] = t * n.x * n.x + c;       r.m[4] = t * n.x * n.y - s * n.z; r.m[8]  = t * n.x * n.z + s * n.y;
    r.m[1] = t * n.x * n.y + s * n.z; r.m[5] = t * n.y * n.y + c;       r.m[9]  = t * n.y * n.z - s * n.x;
    r.m[2] = t * n.x * n.z - s * n.y; r.m[6] = t * n.y * n.z + s * n.x; r.m[10] = t * n.z * n.z + c;
    return r;
}

// inverse of a rotation + translation matrix
Mat4 rigidInv(const Mat4& a) {
    Mat4 r;
    r.m[0] = a.m[0]; r.m[1] = a.m[4]; r.m[2] = a.m[8];
    r.m[4] = a.m[1]; r.m[5] = a.m[5]; r.m[6] = a.m[9];
    r.m[8] = a.m[2]; r.m[9] = a.m[6]; r.m[10] = a.m[10];
    float tx = a.m[12], ty = a.m[13], tz = a.m[14];
    r.m[12] = -(a.m[0] * tx + a.m[1] * ty + a.m[2] * tz);
    r.m[13] = -(a.m[4] * tx + a.m[5] * ty + a.m[6] * tz);
    r.m[14] = -(a.m[8] * tx + a.m[9] * ty + a.m[10] * tz);
    return r;
}

Mat4 handMat(const Vec3& p, const Vec3& r) {
    return Mat4::translation(p) * Mat4::rotationZ(r.z) * Mat4::rotationY(r.y) * Mat4::rotationX(r.x);
}

Mat4 stripTranslationScale(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 3; c++) {
        Vec3 col(a.m[c * 4], a.m[c * 4 + 1], a.m[c * 4 + 2]);
        col = normalize(col);
        r.m[c * 4] = col.x; r.m[c * 4 + 1] = col.y; r.m[c * 4 + 2] = col.z;
    }
    return r;
}

float easeOutBack(float u) {
    const float c1 = 1.05f, c3 = c1 + 1.0f;
    float x = u - 1.0f;
    return 1.0f + c3 * x * x * x + c1 * x * x;
}

// keyframed view pose (position + euler rotation), used by the melee knife animation
struct VmPose { Vec3 p; float rx, ry, rz; };
VmPose lerpPose(const VmPose& a, const VmPose& b, float t) {
    VmPose r;
    r.p = lerp(a.p, b.p, t);
    r.rx = lerpf(a.rx, b.rx, t);
    r.ry = lerpf(a.ry, b.ry, t);
    r.rz = lerpf(a.rz, b.rz, t);
    return r;
}

// ------------------------------------------------------------------ articulated hands: sockets + IK
Mat4 axesMat(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& p) {
    Mat4 r;
    r.m[0] = x.x; r.m[1] = x.y; r.m[2] = x.z;
    r.m[4] = y.x; r.m[5] = y.y; r.m[6] = y.z;
    r.m[8] = z.x; r.m[9] = z.y; r.m[10] = z.z;
    r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z;
    return r;
}

// A hand socket: the grip bar axis `a` (= thumb direction, gun space), the palm normal hint `n0` (points from the palm to the bar),
// a yaw of the palm about the bar, a wrist tilt about the palm normal and the hand scale. The finger direction follows from the
// handedness (right: f = n x a, left: f = a x n) so palms always face the bar and fingers wrap around it.
struct HandSock { Vec3 a, n0; float yaw, tilt, scale; int preset; };
struct RightSock { Vec3 H; HandSock s; };     // H = point on the grip axis the fist closes around (gun space)

const RightSock& rightSock(int w) {
    static RightSock t[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        const Vec3 n0(-1, 0, 0);
        for (int i = 0; i < WEAPON_COUNT; i++) t[i] = {Vec3(0.002f, -0.115f, -0.505f), {normalize(Vec3(0, 0.96f, -0.28f)), n0, 0.0f, 0.0f, 1.1f, HP_PISTOL}};
        t[0].H = Vec3(0.002f, -0.115f, -0.505f);
        t[1].H = Vec3(0.002f, -0.092f, -0.182f); t[1].s.a = normalize(Vec3(0, 0.95f, -0.34f)); t[1].s.scale = 1.0f;
        t[2].H = Vec3(0.014f, -0.178f, -0.495f); t[2].s.a = normalize(Vec3(0, 0.97f, -0.25f)); t[2].s.scale = 1.25f;
        t[3].H = Vec3(0.002f, -0.098f, -0.438f); t[3].s.a = normalize(Vec3(0, 0.975f, -0.22f));
        t[4].H = Vec3(0.0f, 0.0f, KATANA_RIGHT_Z); t[4].s = {Vec3(0, 0, -1), normalize(Vec3(0.78f, 0.55f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
        t[5].H = Vec3(0.002f, -0.110f, -0.395f);
        t[6].H = Vec3(0.002f, -0.112f, -0.380f);
        t[7].H = Vec3(0.002f, -0.082f, -0.282f); t[7].s.a = normalize(Vec3(0, 0.96f, -0.20f)); t[7].s.scale = 1.0f;
        t[8].H = Vec3(0.002f, -0.125f, -0.452f);
        t[9].H = Vec3(0.002f, -0.092f, -0.182f); t[9].s.a = normalize(Vec3(0, 0.95f, -0.34f)); t[9].s.scale = 1.1f;
        t[W_M1911]=t[W_P38]=t[1];
        t[W_GARAND]=t[W_KAR98]=t[3];
        t[W_GARAND].H=t[W_KAR98].H={.002f,-.062f,-.425f};
        t[W_THOMPSON].H={.002f,-.118f,-.49f};t[W_MP40].H={.002f,-.12f,-.47f};
    }
    return t[clampInt(w, 0, WEAPON_COUNT - 1)];
}

const HandSock& leftSock(int w) {
    static HandSock t[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        for (int i = 0; i < WEAPON_COUNT; i++) t[i] = {Vec3(0, 0, -1), normalize(Vec3(-0.6f, 0.8f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_WRAP};
        t[1] = {normalize(Vec3(0, 0.95f, -0.34f)), Vec3(1, 0, 0), 0.0f, 0.0f, 1.0f, HP_CUP};
        t[9] = t[1]; t[9].scale = 1.1f;
        t[W_M1911]=t[W_P38]=t[1];
        t[5].preset = HP_PUMP;
        t[6] = {Vec3(0, 1, 0), Vec3(1, 0, 0), -0.35f, 0.0f, 1.1f, HP_VGRIP};
        t[7] = t[6]; t[7].scale = 1.0f;
        t[4] = {Vec3(0, 0, -1), normalize(Vec3(-0.6f, 0.8f, 0.0f)), 0.0f, 0.0f, 1.1f, HP_KATANA};
    }
    return t[clampInt(w, 0, WEAPON_COUNT - 1)];
}

// hand frame (mesh space -> gun space) with the grip-bar point `ring` mapped to the wrist-relative bar position; ring = origin when called with 0
Mat4 handFrame(int side, const HandSock& k, const Vec3& ring) {
    Vec3 a = normalize(k.a);
    Vec3 n = k.n0 - a * dot(k.n0, a);
    n = length2(n) < 1e-6f ? Vec3(0, 1, 0) : normalize(n);
    if (k.yaw != 0.0f) n = rotAxisAngle(a, k.yaw).transformDir(n);
    Vec3 f = side == 0 ? cross(n, a) : cross(a, n);
    if (k.tilt != 0.0f) { Mat4 R = rotAxisAngle(n, k.tilt); a = R.transformDir(a); f = R.transformDir(f); }
    Vec3 zd = side == 0 ? n : -n;
    Vec3 W = ring - f * (HAND_BAR_Y * k.scale) - n * (HAND_BAR_Z * k.scale);
    return axesMat(a * k.scale, f * k.scale, zd * k.scale, W);
}

struct HandDraw { bool on = false; Mat4 glove, sleeve; HandPose pose; };
HandDraw g_hd[2];
HandDraw g_throwHand, g_throwHandL, g_knifeHand; Mat4 g_grenM, g_pinM; bool g_grenOn = false, g_pinOn = false;
Mat4 g_droneM; bool g_droneOn=false;
float g_boltK = 0.0f;     // grenade throw: free right hand + the grenade
float g_trig = 0.0f, g_inspK = 0.0f;                 // trigger-finger blend (smoothed)
float g_dbgInspect = -2.0f, g_dbgThrow = -2.0f;   // MW4_VMDBG=inspect:0..1 / throw:0..1 freeze these states for screenshots

// Arm skinning is evaluated from the final weapon-anchored wrist transform.
// ------------------------------------------------------------------ per weapon geometry
struct Tune { Vec3 hip, ads; float scale, rotY, rotZ, rotX; };

Tune tuneFor(int w) {
    // ADS positions put the sight line on the view axis: x = 0, y = -(sight height * scale), z = eye relief - sight z * scale
    //   M4  3x ocular centre y 0.150, rear lens z -0.362        G22 top of front/rear sight y 0.0715, rear sight z -0.150
    //   M134 front blade (0.030, 0.101, -0.58)                      M24 scope axis y 0.125, ocular z -0.325
    Tune t{Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.1320f, 0.105f), 0.88f, 0.30f, -0.045f, 0.0f};
    if (w == 1) t = {Vec3(0.27f, -0.285f, -0.47f), Vec3(0.0f, -0.0715f, -0.150f), 1.0f, 0.20f, -0.02f, 0.0f};
    else if (w == 2) t = {Vec3(0.40f, -0.39f, -0.74f), Vec3(0.14f, -0.265f, -0.36f), 1.02f, 0.26f, -0.03f, 0.0f};
    else if (w == 3) t = {Vec3(0.35f, -0.33f, -0.66f), Vec3(0.0f, -0.1150f, 0.139f), 0.92f, 0.30f, -0.04f, 0.0f};
    // katana: two-handed ready stance, blade angled up and forward (about 40 deg up, tip slightly left of centre), edge down.
    // The model origin sits between the hands; pos is chosen so the pommel hand is low right and the tip clears the crosshair.
    else if (w == 4) t = {Vec3(0.25f, -0.36f, -0.46f), Vec3(0.25f, -0.36f, -0.46f), 1.0f, 0.20f, 0.12f, 0.70f};   // (Tune order: scale, rotY, rotZ, rotX)
    else if (w == 5) t = {Vec3(0.35f, -0.33f, -0.62f), Vec3(0.0f, -0.0730f, -0.054f), 0.88f, 0.30f, -0.04f, 0.0f};     // SPAS-12: post top y 0.082
    else if (w == 6) t = {Vec3(0.35f, -0.33f, -0.64f), Vec3(0.0f, -0.0790f, 0.024f), 0.90f, 0.30f, -0.04f, 0.0f};      // M320: leaf sight top y 0.088
    else if (w == 7) t = {Vec3(0.30f, -0.295f, -0.50f), Vec3(0.0f, -0.0870f, -0.070f), 1.0f, 0.24f, -0.03f, 0.0f};      // MP7: enlarged red dot axis y 0.087
    else if (w == 8) t = {Vec3(0.345f, -0.33f, -0.63f), Vec3(0.0f, -0.0810f, 0.263f), 0.88f, 0.30f, -0.045f, 0.0f};    // AK-47: post top y 0.092
    else if (w == 9) t = {Vec3(0.27f, -0.285f, -0.47f), Vec3(0.0f, -0.0935f, -0.135f), 1.0f, 0.20f, -0.02f, 0.0f};      // Deagle: sight tops y 0.0935
    else if (w == W_SPECTRE) t = {Vec3(.34f,-.33f,-.66f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_BASTION) t = {Vec3(.39f,-.36f,-.73f),Vec3(0,-.1305f,.110f),.90f,.28f,-.045f,0};
    else if (w == W_THUNDER) t = {Vec3(.36f,-.34f,-.65f),Vec3(0,-.1305f,.110f),.90f,.30f,-.04f,0};
    else if (w == W_SANDSTORM) t = {Vec3(.38f,-.35f,-.74f),Vec3(0,-.1326f,.110f),.78f,.27f,-.04f,0};
    if(isWorldWarWeapon(w)) {
        bool pistol=w==W_M1911||w==W_P38;
        const auto sight=worldWarSight(w);
        float scale=pistol?1.f:.88f;
        Vec3 ads(0,-sight.height*scale,-sight.eyeRelief-sight.rearZ*scale);
        t=pistol?Tune{Vec3(.27f,-.285f,-.47f),ads,scale,.20f,-.02f,0}:
            Tune{Vec3(.34f,-.32f,-.62f),ads,scale,.27f,-.035f,0};
    }
    // big, close framing (CoD / Battlefield style): gun pulled toward the camera and into the lower right; the ADS pose is untouched
    if (w == 4) t.hip.z += 0.05f;
    else t.hip += Vec3(-0.05f, (w == 1 || w == 9 || w==W_M1911 || w==W_P38) ? 0.085f : 0.03f, 0.17f);
    return t;
}

struct Geo {
    Vec3 gripL;                 // left hand rest (gun space)
    Vec3 muzzle, eject;         // gun space
    bool leftHand, pistolHand, hasMag, roundsMag;
    Vec3 seat; float seatTilt;  // magazine seated transform (gun space)
    Vec3 grabP, grabR;          // left-hand pose that holds the magazine when it is seated
    float reach;                // wall probe length
    Vec3 restR;                 // left-hand rest rotation (vertical grips need the ring axis vertical)
    Vec3 chargeP;               // charging handle / bolt spot the left hand reaches for
    float slideTravel = 0.0f;   // pistols: slide travel (gun units); slideP = where the support hand racks it
    Vec3 slideP;
    float cuffT = 0.0f;         // distance from the wrist to the rolled cuff along sleeveLocal (hand-space units)
    Vec3 wristLocal, sleeveLocal;   // hand mesh frame (see buildViewHand / buildViewHandPistol)
};

const Geo& geoFor(int w) {
    static Geo g[WEAPON_COUNT];
    static bool init = false;
    if (!init) {
        init = true;
        Vec3 armD = normalize(Vec3(-0.80f, -0.60f, 0.0f));
        Vec3 slvD = normalize(Vec3(-0.28f, -0.84f, 0.46f));
        Vec3 armP = normalize(Vec3(-0.42f, -0.30f, 0.86f));
        Vec3 slvP = normalize(Vec3(-0.20f, -0.80f, 0.56f));
        for (int i = 0; i < WEAPON_COUNT; i++) {
            Geo& q = g[i];
            q.gripL = Vec3(0.0f, 0.012f, -0.80f);
            q.muzzle = Vec3(0.0f, 0.012f, -1.225f);
            q.eject = Vec3(0.042f, 0.030f, -0.47f);
            q.leftHand = true; q.pistolHand = false; q.hasMag = false; q.roundsMag = false;
            q.seat = Vec3(0, 0, 0); q.seatTilt = 0;
            q.grabP = Vec3(0, 0, 0); q.grabR = Vec3(0, 0, 0);
            q.reach = 1.0f;
            q.wristLocal = armD * (0.075f * 1.22f);
            q.sleeveLocal = slvD;
            q.cuffT = 0.060f * (1.22f / 1.22f);        // sleeve start along sleeveLocal: t * k (k = s / 1.22)
        }
        // M4A1
        g[0].hasMag = true;
        g[0].seat = Vec3(0.0f, -0.155f, -0.600f);
        g[0].grabP = Vec3(0.0f, -0.175f, -0.600f); g[0].grabR = Vec3(-1.5708f, 0, 0);
        g[0].reach = 1.05f;
        // G22
        g[1].gripL = Vec3(-0.012f, -0.158f, -0.214f);
        g[1].muzzle = Vec3(0.0f, 0.0345f, -0.472f);
        g[1].eject = Vec3(0.026f, 0.047f, -0.285f);
        g[1].pistolHand = true; g[1].hasMag = true;
        g[1].seat = Vec3(0.0f, -0.127f, -0.1723f); g[1].seatTilt = -0.34f;
        g[1].grabP = g[1].gripL + Vec3(0.0f, -0.943f, 0.333f) * 0.045f; g[1].grabR = Vec3(0, 0, 0);
        g[1].reach = 0.70f;
        g[1].wristLocal = armP * (0.075f * 0.95f);
        g[1].sleeveLocal = slvP;
        g[1].cuffT = 0.060f * (0.95f / 1.22f);
        // M134
        g[2].gripL = Vec3(0.0f, -0.125f, -0.71f);
        g[2].muzzle = Vec3(0.0f, 0.0f, -1.335f);
        g[2].eject = Vec3(0.05f, -0.10f, -0.50f);
        g[2].hasMag = true;
        g[2].seat = Vec3(0.0f, -0.205f, -0.43f);
        g[2].grabP = Vec3(-0.117f, -0.205f, -0.43f); g[2].grabR = Vec3(0, 0, 0);
        g[2].reach = 1.15f;
        // M24
        g[3].gripL = Vec3(0.0f, -0.034f, -0.78f);
        g[3].muzzle = Vec3(0.0f, 0.022f, -1.275f);
        g[3].eject = Vec3(0.035f, 0.024f, -0.49f);
        g[3].hasMag = true; g[3].roundsMag = true;
        g[3].grabP = Vec3(-0.075f, 0.02f, -0.55f); g[3].grabR = Vec3(0.0f, 1.5708f, 0.0f);
        g[3].reach = 1.25f;
        // katana
        g[4].gripL = Vec3(0.0f, 0.0f, KATANA_LEFT_Z);      // pommel hand, snug against the kashira
        g[4].reach = 0.95f;
        // M4 bolt catch on the left receiver; G22 slide.
        g[0].chargeP = Vec3(-0.052f, 0.018f, -0.550f);
        g[1].slideTravel = 0.036f; g[1].slideP = Vec3(-0.05f, 0.03f, -0.19f);
        // SPAS-12: left hand pumps the fore-end; shells (vmMag[5]) are loaded through the port under the receiver
        g[5].gripL = Vec3(0.0f, -0.005f, -0.735f);
        g[5].muzzle = Vec3(0.0f, 0.034f, -1.10f);
        g[5].eject = Vec3(0.0385f, 0.028f, -0.42f);
        g[5].hasMag = true; g[5].roundsMag = true;
        g[5].reach = 1.15f;
        // M320: foregrip on the break-open barrel, rounds go into the chamber just behind the hinge
        g[6].gripL = Vec3(0.0f, -0.095f, -0.72f); g[6].restR = Vec3(-1.5708f, 0, 0);
        g[6].muzzle = Vec3(0.0f, 0.006f, -0.92f);
        g[6].eject = Vec3(0.0f, 0.02f, -0.50f);
        g[6].hasMag = true; g[6].roundsMag = true;
        g[6].grabP = Vec3(0.0f, 0.03f, -0.47f); g[6].grabR = Vec3(0, 0, 0);
        g[6].reach = 1.15f;
        // MP7: vertical foregrip, mag in the grip
        g[7].gripL = Vec3(0.0f, -0.075f, -0.50f); g[7].restR = Vec3(-1.5708f, 0, 0);
        g[7].muzzle = Vec3(0.0f, 0.010f, -0.76f);
        g[7].eject = Vec3(0.031f, 0.020f, -0.30f);
        g[7].hasMag = true;
        g[7].seat = Vec3(0.0f, -0.205f, -0.292f); g[7].seatTilt = -0.20f;
        g[7].grabP = Vec3(0.0f, -0.249f, -0.283f); g[7].grabR = Vec3(-1.7708f, 0, 0);
        g[7].chargeP = Vec3(0.0f, 0.075f, -0.23f);
        g[7].reach = 0.80f;
        // AK-47
        g[8].gripL = Vec3(0.0f, 0.0f, -0.85f);
        g[8].muzzle = Vec3(0.0f, 0.012f, -1.21f);
        g[8].eject = Vec3(0.0405f, 0.020f, -0.46f);
        g[8].hasMag = true;
        g[8].seat = Vec3(0.0f, -0.165f, -0.580f);
        g[8].grabP = Vec3(0.0f, -0.185f, -0.580f); g[8].grabR = Vec3(-1.5708f, 0, 0);
        g[8].chargeP = Vec3(0.02f, 0.10f, -0.45f);
        g[8].reach = 1.10f;
        // Desert Eagle (same hand rig as the G22)
        g[9].gripL = g[1].gripL;
        g[9].muzzle = Vec3(0.0f, 0.0425f, -0.575f);
        g[9].eject = Vec3(0.030f, 0.045f, -0.30f);
        g[9].pistolHand = true; g[9].hasMag = true;
        g[9].seat = g[1].seat; g[9].seatTilt = g[1].seatTilt;
        g[9].grabP = g[1].grabP; g[9].grabR = g[1].grabR;
        g[9].reach = 0.75f;
        g[9].wristLocal = g[1].wristLocal; g[9].sleeveLocal = g[1].sleeveLocal; g[9].cuffT = g[1].cuffT;
        for (int w = W_SPECTRE; w < MODERN_WEAPON_COUNT; w++) {
            g[w] = g[0]; g[w].seat = signatureMagazineSeat(w);
            g[w].grabP = g[w].seat + Vec3(0,-.018f,0); g[w].grabR = Vec3(-1.5708f,0,0);
            g[w].chargeP = Vec3(.079f,.019f,-.54f);
            g[w].eject = Vec3(w==W_SPECTRE?.045f:.057f,.024f,-.54f);
        }
        g[W_SPECTRE].muzzle = Vec3(0,.010f,-1.393f); g[W_SPECTRE].reach = 1.20f;
        g[W_BASTION].muzzle = Vec3(0,.010f,-1.455f); g[W_BASTION].gripL = Vec3(0,-.018f,-.89f); g[W_BASTION].reach = 1.35f;
        g[W_THUNDER].muzzle = Vec3(0,.010f,-1.205f); g[W_THUNDER].gripL = Vec3(0,-.09f,-.90f); g[W_THUNDER].reach = 1.15f;
        g[W_SANDSTORM].muzzle = Vec3(0,.010f,-1.855f); g[W_SANDSTORM].gripL = Vec3(0,-.018f,-.98f); g[W_SANDSTORM].reach = 1.55f;
        for(int w=W_GARAND;w<WEAPON_COUNT;w++) {
            bool pistol=w==W_M1911||w==W_P38;
            g[w]=g[pistol?1:0];
            g[w].muzzle={0,pistol?.032f:.012f,w==W_GARAND?-1.29f:w==W_KAR98?-1.34f:w==W_THOMPSON?-1.13f:w==W_MP40?-1.08f:w==W_P38?-.53f:-.466f};
            g[w].gripL=pistol?g[1].gripL:Vec3(0,-.025f,w==W_MP40?-.67f:-.83f);
            g[w].eject=pistol?g[1].eject:Vec3(.04f,.035f,-.52f);
            g[w].seat=pistol?g[1].seat:Vec3(0,-.15f,w==W_MP40?-.70f:-.67f);
            g[w].grabP=g[w].seat;
            g[w].chargeP=w==W_THOMPSON?Vec3(.060f,.010f,-.57f):w==W_GARAND?Vec3(.048f,.020f,-.48f):Vec3(-.056f,.020f,-.50f);
            g[w].slideTravel=pistol?.043f:0;
            g[w].slideP=g[1].slideP;
            if(w==W_GARAND||w==W_KAR98){
                g[w].roundsMag=true;g[w].seat={};g[w].grabP={0,.09f,-.52f};g[w].grabR={};
            }
        }
        g[9].slideTravel = 0.05f; g[9].slideP = Vec3(-0.06f, 0.04f, -0.21f);
    }
    return g[clampInt(w, 0, WEAPON_COUNT - 1)];
}

// ------------------------------------------------------------------ reload tracks
enum { GPX = 0, GPY, GPZ, GRX, GRY, GRZ, HPX, HPY, HPZ, HRX, HRY, HRZ, B0, B1, NP };
struct Pose { float v[NP]; };
struct Key { int phase; float u; Pose p; };
typedef std::vector<Key> Track;

Pose restPose(int wi) {
    Pose p;
    for (int i = 0; i < NP; i++) p.v[i] = 0;
    const Geo& g = geoFor(wi);
    p.v[HPX] = g.gripL.x; p.v[HPY] = g.gripL.y; p.v[HPZ] = g.gripL.z;
    p.v[HRX] = g.restR.x; p.v[HRY] = g.restR.y; p.v[HRZ] = g.restR.z;
    return p;
}

struct KB {
    Key k;
    KB(int ph, float u, const Pose& rest) { k.phase = ph; k.u = u; k.p = rest; }
    KB& g(float x, float y, float z) { k.p.v[GPX] = x; k.p.v[GPY] = y; k.p.v[GPZ] = z; return *this; }
    KB& gr(float x, float y, float z) { k.p.v[GRX] = x; k.p.v[GRY] = y; k.p.v[GRZ] = z; return *this; }
    KB& h(float x, float y, float z) { k.p.v[HPX] = x; k.p.v[HPY] = y; k.p.v[HPZ] = z; return *this; }
    KB& h(const Vec3& v) { return h(v.x, v.y, v.z); }
    KB& hr(float x, float y, float z) { k.p.v[HRX] = x; k.p.v[HRY] = y; k.p.v[HRZ] = z; return *this; }
    KB& hr(const Vec3& v) { return hr(v.x, v.y, v.z); }
    KB& b(float b0, float b1) { k.p.v[B0] = b0; k.p.v[B1] = b1; return *this; }
};

const float GRAB_U = 0.58f;   // fraction of MAG_OUT at which the hand closes on the magazine

Track buildTrack(int wi, bool empty) {
    Track T;
    Pose R = restPose(wi);
    const Geo& G = geoFor(wi);
    auto add = [&](const KB& k) { T.push_back(k.k); };
    auto K = [&](int ph, float u) { return KB(ph, u, R); };

    if(wi==W_GARAND||wi==W_KAR98) {
        // Clip held above the open receiver, rounds pressed down, bolt returned.
        Vec3 feed=G.grabP,bolt=wi==W_GARAND?G.chargeP:Vec3(.075f,-.016f,-.49f);
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.45f).gr(.05f,-.08f,.12f).h(bolt).b(0,1));
        add(K(RP_MAG_OUT,1).gr(.06f,-.10f,.16f).h(bolt+Vec3(0,0,.10f)).b(1,1));
        add(K(RP_MAG_SWAP,.55f).gr(.06f,-.10f,.16f).h(-.25f,-.42f,-.25f).b(1,1));
        add(K(RP_MAG_SWAP,1).gr(.06f,-.10f,.16f).h(feed+Vec3(0,.17f,0)).b(1,1));
        add(K(RP_MAG_IN,.5f).gr(.06f,-.10f,.16f).h(feed+Vec3(0,.07f,0)).b(1,1));
        add(K(RP_MAG_IN,1).gr(.06f,-.10f,.16f).h(feed).b(1,1));
        add(K(RP_CHARGE,.35f).h(bolt+Vec3(0,0,.08f)).b(1,1));
        add(K(RP_CHARGE,.8f).h(bolt).b(0,0));
        add(K(RP_RETURN,1));
    } else if (wi == 0) {
        // M4: cant the magwell into view, strip the STANAG, seat it firmly, then tap the bolt catch only when empty.
        const float locked = empty ? 1.0f : 0.0f;
        const ReloadProfile& profile = reloadProfile(wi);
        auto M = [&](int ph, float u) { KB k(ph, u, R); k.b(locked, 0); return k; };
        const Vec3 grab = G.grabP, hold = G.grabR;
        const Vec3 belt(-.18f, -.58f, -.35f);
        add(M(RP_MAG_OUT, 0));
        add(M(RP_MAG_OUT, .28f).g(-.015f, .012f, .025f).gr(.02f, -.06f, .10f)
            .h(lerp(G.gripL, grab, .40f)).hr(-.62f, 0, 0));
        add(M(RP_MAG_OUT, GRAB_U).g(-.040f, .025f, .060f).gr(.05f, -.15f, .25f).h(grab).hr(hold));
        add(M(RP_MAG_OUT, 1).g(-.055f, .030f, .080f).gr(.07f, -.21f, .34f).h(grab + Vec3(-.012f, -.17f, .015f)).hr(hold));
        add(M(RP_MAG_SWAP, profile.dropAt).g(-.060f, .025f, .090f).gr(.08f, -.23f, .37f)
            .h(grab + Vec3(-.055f, -.25f, .035f)).hr(-1.48f, .12f, -.08f));
        add(M(RP_MAG_SWAP, profile.grabAt).g(-.060f, .025f, .090f).gr(.08f, -.23f, .37f).h(belt).hr(-1.25f, .22f, -.10f));
        add(M(RP_MAG_SWAP, 1).g(-.055f, .030f, .080f).gr(.07f, -.21f, .34f)
            .h(grab + Vec3(-.018f, -.21f, .025f)).hr(hold));
        add(M(RP_MAG_IN, .56f).g(-.050f, .032f, .075f).gr(.06f, -.20f, .32f)
            .h(grab + Vec3(0, -.09f, 0)).hr(hold));
        add(M(RP_MAG_IN, .88f).g(-.045f, .040f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
        add(M(RP_MAG_IN, 1).g(-.045f, .032f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
        if (empty) {
            add(M(RP_CHARGE, 0).g(-.045f, .032f, .070f).gr(.055f, -.18f, .30f).h(grab).hr(hold));
            add(M(RP_CHARGE, .48f).g(-.040f, .025f, .065f).gr(.05f, -.17f, .28f)
                .h(G.chargeP + Vec3(-.040f, -.015f, .005f)).hr(-.62f, -.08f, .18f));
            add(M(RP_CHARGE, .60f).g(-.040f, .025f, .065f).gr(.05f, -.17f, .28f)
                .h(G.chargeP).hr(-.55f, -.08f, .18f));
            add(M(RP_CHARGE, .76f).g(-.038f, .022f, .060f).gr(.045f, -.16f, .26f)
                .h(G.chargeP + Vec3(.008f, 0, 0)).hr(-.55f, -.08f, .18f).b(0, 0));
            add(M(RP_CHARGE, 1).g(-.030f, .018f, .045f).gr(.035f, -.12f, .20f)
                .h(G.chargeP + Vec3(-.025f, -.018f, -.020f)).hr(-.45f, 0, .10f).b(0, 0));
        }
        add(K(RP_RETURN, .50f).g(-.012f, .008f, .018f).gr(.015f, -.05f, .08f)
            .h(G.gripL + Vec3(-.025f, -.015f, .075f)).hr(-.14f, 0, .035f));
        add(K(RP_RETURN, 1));
    } else if (wi == W_THOMPSON || wi == W_MP40 || wi == 7 || wi == 8 || wi == W_SPECTRE || wi == W_THUNDER || wi == W_SANDSTORM) {
        // ---------------- magazine rifles / SMG: mag out of the well, swap from the belt, charging handle on empty
        Vec3 grabP = G.grabP, grabR = G.grabR;
        Vec3 pulled = grabP + Vec3(0.0f, -0.17f, 0.0f);
        Vec3 appr = lerp(G.gripL, grabP, 0.45f) + Vec3(0.01f, 0.0f, -0.03f);
        Vec3 chP = G.chargeP;
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_MAG_OUT, 0.30f).g(-0.02f, -0.04f, 0.02f).gr(0.03f, -0.06f, -0.12f).h(appr).hr(-0.75f, 0, 0));
        add(K(RP_MAG_OUT, GRAB_U).g(-0.04f, -0.07f, 0.03f).gr(0.05f, -0.10f, -0.20f).h(grabP).hr(grabR));
        add(K(RP_MAG_OUT, 1.0f).g(-0.05f, -0.09f, 0.04f).gr(0.07f, -0.14f, -0.25f).h(pulled).hr(grabR));
        add(K(RP_MAG_SWAP, 0.22f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.17f, -0.28f).h(grabP + Vec3(-0.05f, -0.255f, 0.05f)).hr(-1.50f, 0.2f, 0));
        add(K(RP_MAG_SWAP, 0.62f).g(-0.06f, -0.11f, 0.05f).gr(0.09f, -0.18f, -0.30f).h(Vec3(-0.20f, grabP.y - 0.445f, grabP.z + 0.30f)).hr(-1.30f, 0.5f, 0.2f));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.16f, -0.28f).h(grabP + Vec3(-0.01f, -0.245f, 0.0f)).hr(grabR.x, 0.05f, 0));
        add(K(RP_MAG_IN, 0.55f).g(-0.05f, -0.095f, 0.04f).gr(0.075f, -0.15f, -0.26f).h(grabP + Vec3(0.0f, -0.125f, 0.0f)).hr(grabR));
        add(K(RP_MAG_IN, 0.88f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        add(K(RP_MAG_IN, 1.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        if (empty) {
            add(K(RP_CHARGE, 0.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
            add(K(RP_CHARGE, 0.40f).g(-0.03f, -0.05f, 0.03f).gr(0.08f, -0.08f, -0.12f).h(chP + Vec3(0.02f, -0.045f, -0.14f)).hr(-0.5f, 0, 0));
            add(K(RP_CHARGE, 0.58f).g(-0.02f, -0.04f, 0.03f).gr(0.08f, -0.06f, -0.08f).h(chP).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 0.74f).g(-0.02f, -0.04f, 0.045f).gr(0.09f, -0.06f, -0.08f).h(chP + Vec3(0.0f, 0.0f, 0.09f)).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 0.88f).g(-0.02f, -0.04f, 0.02f).gr(0.06f, -0.06f, -0.08f).h(chP + Vec3(0.0f, 0.0f, 0.02f)).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 1.0f).g(-0.015f, -0.03f, 0.015f).gr(0.04f, -0.05f, -0.06f).h(chP + Vec3(0.0f, -0.03f, -0.09f)).hr(-0.25f, 0, 0));
        }
        add(K(RP_RETURN, 0.5f).g(-0.01f, -0.02f, 0.01f).gr(0.02f, -0.03f, -0.04f).h(G.gripL + Vec3(0.0f, 0.02f, 0.14f)).hr(-0.12f, 0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == 1 || wi == 9 || wi == W_M1911 || wi == W_P38) {
        // ---------------- pistols (G22, Deagle): support hand pulls the mag from the base of the grip, racks the slide when empty
        Vec3 down(0.0f, -0.943f, 0.333f);
        Vec3 grabP = G.grabP;
        float s0 = empty ? 1.0f : 0.0f;      // slide locked back on an empty pistol
        add(K(RP_MAG_OUT, 0.0f).b(s0, 0));
        add(K(RP_MAG_OUT, 0.30f).g(0.0f, 0.03f, 0.03f).gr(0.14f, -0.05f, -0.16f).h(G.gripL + down * 0.02f).b(s0, 0));
        add(K(RP_MAG_OUT, GRAB_U).g(0.0f, 0.045f, 0.05f).gr(0.22f, -0.08f, -0.26f).h(grabP).b(s0, 0));
        add(K(RP_MAG_OUT, 1.0f).g(0.0f, 0.05f, 0.055f).gr(0.26f, -0.09f, -0.30f).h(grabP + down * 0.115f).b(s0, 0));
        add(K(RP_MAG_SWAP, 0.22f).g(0.0f, 0.05f, 0.055f).gr(0.27f, -0.09f, -0.32f).h(-0.06f, -0.40f, -0.10f).hr(0, 0.2f, 0.3f).b(s0, 0));
        add(K(RP_MAG_SWAP, 0.62f).g(0.0f, 0.05f, 0.055f).gr(0.27f, -0.09f, -0.32f).h(-0.24f, -0.52f, -0.08f).hr(0, 0.3f, 0.4f).b(s0, 0));
        add(K(RP_MAG_SWAP, 1.0f).g(0.0f, 0.05f, 0.055f).gr(0.26f, -0.09f, -0.30f).h(grabP + down * 0.12f).b(s0, 0));
        add(K(RP_MAG_IN, 0.55f).g(0.0f, 0.05f, 0.055f).gr(0.25f, -0.08f, -0.28f).h(grabP + down * 0.05f).b(s0, 0));
        add(K(RP_MAG_IN, 0.88f).g(0.0f, 0.045f, 0.05f).gr(0.22f, -0.08f, -0.26f).h(grabP).b(s0, 0));
        add(K(RP_MAG_IN, 1.0f).g(0.0f, 0.045f, 0.05f).gr(0.22f, -0.08f, -0.26f).h(grabP).b(s0, 0));
        if (empty) {
            add(K(RP_CHARGE, 0.0f).g(0.0f, 0.045f, 0.05f).gr(0.22f, -0.08f, -0.26f).h(grabP).b(1, 0));
            add(K(RP_CHARGE, 0.45f).g(0.0f, 0.04f, 0.045f).gr(0.20f, -0.06f, -0.22f).h(G.slideP).hr(0.8f, 0, 0).b(1, 0));
            add(K(RP_CHARGE, 0.62f).g(0.0f, 0.04f, 0.05f).gr(0.20f, -0.06f, -0.22f).h(G.slideP + Vec3(0, 0, 0.04f)).hr(0.8f, 0, 0).b(1.25f, 0));
            add(K(RP_CHARGE, 0.76f).g(0.0f, 0.04f, 0.04f).gr(0.19f, -0.06f, -0.2f).h(G.slideP).hr(0.8f, 0, 0).b(0, 0));
            add(K(RP_CHARGE, 1.0f).g(0.0f, 0.035f, 0.035f).gr(0.15f, -0.05f, -0.15f).h(G.slideP + Vec3(0.01f, -0.08f, -0.01f)).hr(0.6f, 0, 0).b(0, 0));
        }
        add(K(RP_RETURN, 0.5f).g(0.0f, 0.02f, 0.02f).gr(0.08f, -0.03f, -0.08f).h(G.gripL + Vec3(0.0f, 0.02f, 0.0f)).b(0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == W_BASTION) {
        // Support gun: unlatch cover, lower the box, feed a fresh belt, shut cover and rack the action.
        Vec3 grab=G.grabP, top(-.055f,.12f,-.58f);
        add(K(RP_MAG_OUT,0));
        add(K(RP_MAG_OUT,.22f).g(-.025f,-.025f,.04f).gr(.08f,-.12f,.20f).h(top).hr(-.3f,.2f,0));
        add(K(RP_MAG_OUT,.42f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(top+Vec3(0,.08f,0)).b(0,1));
        add(K(RP_MAG_OUT,GRAB_U).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab).hr(G.grabR).b(0,1));
        add(K(RP_MAG_OUT,1).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab+Vec3(-.03f,-.20f,.03f)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,.20f).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(grab+Vec3(-.10f,-.32f,.08f)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,.62f).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(-.32f,-.65f,-.28f).hr(G.grabR).b(0,1));
        add(K(RP_MAG_SWAP,1).g(-.05f,-.04f,.06f).gr(.12f,-.15f,.28f).h(grab+Vec3(0,-.22f,0)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,.55f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab+Vec3(0,-.10f,0)).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,.88f).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(grab).hr(G.grabR).b(0,1));
        add(K(RP_MAG_IN,1).g(-.04f,-.03f,.05f).gr(.10f,-.14f,.25f).h(top).hr(-.3f,0,0).b(0,1));
        add(K(RP_CHARGE,.20f).h(top).b(0,0));
        add(K(RP_CHARGE,.45f).h(G.chargeP).b(0,0));
        add(K(RP_CHARGE,.65f).h(G.chargeP+Vec3(0,0,.09f)).b(1,0));
        add(K(RP_CHARGE,1).h(G.chargeP).b(0,0));
        add(K(RP_RETURN,.50f).h(G.gripL+Vec3(0,-.04f,.08f)));
        add(K(RP_RETURN,1));
    } else if (wi == 2) {
        // ---------------- M134: ammo box with a side handle is swapped
        Vec3 grabP = G.grabP;
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_MAG_OUT, 0.30f).g(-0.015f, -0.03f, 0.02f).gr(0.02f, -0.04f, -0.06f).h(-0.07f, -0.16f, -0.58f));
        add(K(RP_MAG_OUT, GRAB_U).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_MAG_OUT, 1.0f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.117f, -0.42f, -0.43f));
        add(K(RP_MAG_SWAP, 0.20f).g(-0.03f, -0.08f, 0.045f).gr(0.04f, -0.10f, -0.14f).h(-0.20f, -0.62f, -0.40f));
        add(K(RP_MAG_SWAP, 0.64f).g(-0.03f, -0.08f, 0.045f).gr(0.04f, -0.10f, -0.14f).h(-0.34f, -0.82f, -0.20f));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.15f, -0.55f, -0.43f));
        add(K(RP_MAG_IN, 0.55f).g(-0.03f, -0.07f, 0.04f).gr(0.04f, -0.09f, -0.12f).h(-0.117f, -0.38f, -0.43f));
        add(K(RP_MAG_IN, 0.88f).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_MAG_IN, 1.0f).g(-0.025f, -0.05f, 0.03f).gr(0.03f, -0.07f, -0.10f).h(grabP));
        add(K(RP_RETURN, 0.5f).g(-0.01f, -0.02f, 0.01f).gr(0.01f, -0.03f, -0.04f).h(-0.05f, -0.15f, -0.60f));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == 3) {
        // ---------------- M24: open bolt, take rounds from the pouch, load from the left, close bolt
        Vec3 grabP = G.grabP, grabR = G.grabR;
        add(K(RP_MAG_OUT, 0.0f).b(0, 0));
        add(K(RP_MAG_OUT, 0.35f).g(0.0f, -0.02f, 0.015f).gr(0.02f, -0.04f, -0.10f).h(0.0f, -0.05f, -0.76f).b(0, 1));
        add(K(RP_MAG_OUT, 1.0f).g(-0.01f, -0.03f, 0.02f).gr(0.03f, -0.06f, -0.14f).h(-0.03f, -0.10f, -0.72f).b(1, 1));
        add(K(RP_MAG_SWAP, 0.25f).g(-0.015f, -0.04f, 0.025f).gr(0.04f, -0.08f, -0.18f).h(-0.15f, -0.30f, -0.60f).hr(-0.4f, 0.4f, 0).b(1, 1));
        add(K(RP_MAG_SWAP, 0.62f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.30f, -0.52f, -0.35f).hr(-0.6f, 0.8f, 0).b(1, 1));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.18f, -0.14f, -0.56f).hr(-0.3f, 1.2f, 0).b(1, 1));
        add(K(RP_MAG_IN, 0.5f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(-0.115f, 0.0f, -0.55f).hr(0, 1.5708f, 0).b(1, 1));
        add(K(RP_MAG_IN, 0.88f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_MAG_IN, 1.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_CHARGE, 0.0f).g(-0.02f, -0.05f, 0.03f).gr(0.04f, -0.09f, -0.20f).h(grabP).hr(grabR).b(1, 1));
        add(K(RP_CHARGE, 0.40f).g(-0.015f, -0.04f, 0.025f).gr(0.03f, -0.07f, -0.14f).h(-0.15f, -0.04f, -0.64f).hr(-0.2f, 0.8f, 0).b(0.6f, 1));
        add(K(RP_CHARGE, 1.0f).g(-0.01f, -0.03f, 0.02f).gr(0.02f, -0.05f, -0.08f).h(-0.04f, -0.05f, -0.74f).hr(0, 0.2f, 0).b(0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == 6) {
        // ---------------- M320: break the barrel open (hand on the foregrip rides down with it), take a round, load, close
        Vec3 grabP = G.grabP, grabR = G.grabR;
        add(K(RP_MAG_OUT, 0.0f).b(0, 0));
        add(K(RP_MAG_OUT, 0.55f).g(-0.01f, -0.02f, 0.015f).gr(0.03f, -0.04f, -0.10f).h(0.0f, -0.15f, -0.72f).b(0, 0.55f));
        add(K(RP_MAG_OUT, 1.0f).g(-0.02f, -0.03f, 0.02f).gr(0.04f, -0.06f, -0.14f).h(0.0f, -0.205f, -0.71f).b(0, 1));
        add(K(RP_MAG_SWAP, 0.30f).g(-0.03f, -0.05f, 0.025f).gr(0.05f, -0.08f, -0.18f).h(-0.12f, -0.34f, -0.55f).hr(-0.9f, 0.3f, 0).b(0, 1));
        add(K(RP_MAG_SWAP, 0.60f).g(-0.03f, -0.06f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(-0.24f, -0.50f, -0.30f).hr(-0.5f, 0.5f, 0.2f).b(0, 1));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP + Vec3(0.01f, -0.14f, 0.12f)).hr(-0.15f, 0, 0).b(0, 1));
        add(K(RP_MAG_IN, 0.60f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP + Vec3(0.0f, -0.04f, 0.07f)).hr(0, 0, 0).b(0, 1));
        add(K(RP_MAG_IN, 0.90f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_MAG_IN, 1.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_CHARGE, 0.0f).g(-0.03f, -0.05f, 0.03f).gr(0.05f, -0.09f, -0.20f).h(grabP).hr(grabR).b(0, 1));
        add(K(RP_CHARGE, 0.45f).g(-0.02f, -0.04f, 0.025f).gr(0.04f, -0.07f, -0.14f).h(0.0f, -0.17f, -0.66f).hr(-0.9f, 0, 0).b(0, 0.6f));
        add(K(RP_CHARGE, 0.80f).g(-0.01f, -0.02f, 0.01f).gr(0.02f, -0.03f, -0.06f).h(0.0f, -0.10f, -0.72f).hr(G.restR).b(0, 0));
        add(K(RP_CHARGE, 1.0f).h(G.gripL).hr(G.restR).b(0, 0));
        add(K(RP_RETURN, 1.0f));
    } else {
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_RETURN, 1.0f));
    }
    return T;
}

const Track& trackFor(int wi, bool empty) {
    static Track tr[WEAPON_COUNT][2];
    static bool built[WEAPON_COUNT][2] = {};
    int w = clampInt(wi, 0, WEAPON_COUNT - 1), e = empty ? 1 : 0;
    if (!built[w][e]) { tr[w][e] = buildTrack(w, empty); built[w][e] = true; }
    return tr[w][e];
}

Pose evalTrack(const Track& tr, const ReloadState& r, int wi) {
    float tt[64]; const Pose* pp[64]; int n = 0;
    for (const Key& k : tr) {
        float d = r.dur[k.phase];
        if (d <= 0.0f || n >= 64) continue;
        float t = reloadPhaseStart(r, k.phase) + k.u * d;
        if (n > 0 && t < tt[n - 1] + 1e-4f) t = tt[n - 1] + 1e-4f;
        tt[n] = t; pp[n] = &k.p; n++;
    }
    if (n == 0) return restPose(wi);
    if (r.t <= tt[0]) return *pp[0];
    if (r.t >= tt[n - 1]) return *pp[n - 1];
    int i = 0;
    while (i < n - 2 && r.t >= tt[i + 1]) i++;
    float h = tt[i + 1] - tt[i];
    float s = clampf((r.t - tt[i]) / h, 0.0f, 1.0f);
    float s2 = s * s, s3 = s2 * s;
    float h00 = 2 * s3 - 3 * s2 + 1, h10 = s3 - 2 * s2 + s, h01 = -2 * s3 + 3 * s2, h11 = s3 - s2;
    Pose out;
    for (int c = 0; c < NP; c++) {
        auto tangent = [&](int k) {
            if (k <= 0 || k >= n - 1) return 0.0f;
            float a = pp[k]->v[c] - pp[k - 1]->v[c], b = pp[k + 1]->v[c] - pp[k]->v[c];
            if (a * b <= 0.0f) return 0.0f;                           // plateau / extremum: no overshoot
            return 0.85f * (pp[k + 1]->v[c] - pp[k - 1]->v[c]) / (tt[k + 1] - tt[k - 1]);
        };
        float m0 = tangent(i), m1 = tangent(i + 1);
        out.v[c] = h00 * pp[i]->v[c] + h10 * h * m0 + h01 * pp[i + 1]->v[c] + h11 * h * m1;
    }
    return out;
}

// Shell loading uses the same per-reload cadence as its ammunition commits.
bool shellCycle(const ReloadState& r, float& c) {
    float t0 = r.dur[RP_MAG_OUT], t1 = t0 + r.dur[RP_MAG_SWAP];
    if (r.t < t0 || r.t >= t1) return false;
    c = (r.t - t0) / std::max(r.shellTime,.001f);
    c -= std::floor(c);
    return true;
}

Pose evalShell(const ReloadState& r, int wi) {
    Pose p = restPose(wi);
    const Geo& G = geoFor(wi);
    Vec3 port(0.01f, -0.10f, -0.42f), pouch(-0.22f, -0.46f, -0.25f), foreEnd = G.gripL;
    float tOut = r.dur[RP_MAG_OUT], tSw = tOut + r.dur[RP_MAG_SWAP], tCh = tSw + r.dur[RP_CHARGE];
    float k = 0;                       // 0 = rest pose, 1 = full loading pose (gun tilt)
    Vec3 hp = foreEnd, hr(0, 0, 0);
    float pump = 0;
    if (r.t < tOut) {
        float u = sm01(r.t / std::max(tOut, 1e-4f));
        k = u; hp = lerp(foreEnd, port, u); hr = Vec3(-1.2f * u, 0, 0);
    } else if (r.t < tSw) {
        k = 1;
        float c; shellCycle(r, c);
        float d = 0.5f - 0.5f * std::cos(2.0f * PI * c);                   // 0 at the port, 1 at the pouch
        hp = lerp(port, pouch, d); hr = Vec3(-1.2f + 0.6f * d, 0.4f * d, 0.2f * d);
    } else if (r.t < tCh) {            // rack the pump (empty reloads)
        float u = clampf((r.t - tSw) / std::max(r.dur[RP_CHARGE], 1e-4f), 0.0f, 1.0f);
        float mv = sm01(u / 0.35f);                                         // hand travels from the port to the fore-end
        k = 1.0f - 0.6f * mv;
        pump = sm01((u - 0.35f) / 0.25f) * (1.0f - sm01((u - 0.65f) / 0.25f));
        hp = lerp(port, foreEnd, mv); hp.z += pump * 0.14f; hr = Vec3(-1.2f * (1.0f - mv), 0, 0);
    } else {
        float tot = r.total;
        float u = clampf((r.t - tCh) / std::max(tot - tCh, 1e-4f), 0.0f, 1.0f);
        float e = sm01(u);
        bool afterRack = r.dur[RP_CHARGE] > 0;
        Vec3 from = afterRack ? foreEnd : port;
        k = afterRack ? 0.4f * (1.0f - e) : 1.0f - e;
        hp = lerp(from, foreEnd, e); hr = Vec3(afterRack ? 0.0f : -1.2f * (1.0f - e), 0, 0);
    }
    float kk = sm01(k);
    p.v[GPX] = -0.05f * kk; p.v[GPY] = -0.07f * kk; p.v[GPZ] = 0.04f * kk;
    p.v[GRX] = 0.12f * kk; p.v[GRY] = -0.12f * kk; p.v[GRZ] = -0.42f * kk;     // gun canted so the port faces the camera
    p.v[HPX] = hp.x; p.v[HPY] = hp.y; p.v[HPZ] = hp.z;
    p.v[HRX] = hr.x; p.v[HRY] = hr.y; p.v[HRZ] = hr.z;
    p.v[B0] = pump;
    return p;
}

enum { MM_SEATED = 0, MM_HAND, MM_HIDDEN };

int magMode(int wi, const WeaponState& w) {
    const Geo& g = geoFor(wi);
    int seated = g.roundsMag ? MM_HIDDEN : MM_SEATED;
    if (!w.reloading) return seated;
    const ReloadProfile& p = reloadProfile(wi);
    const ReloadState& r = w.rl;
    if (p.shell) {                      // a shell is in the hand on the way from the pouch to the port
        float c;
        return (shellCycle(r, c) && shellInHandPhase(c) == 1) ? MM_HAND : MM_HIDDEN;
    }
    switch (r.phase) {
        case RP_MAG_OUT: {
            if (g.roundsMag) return MM_HIDDEN;
            float u = r.dur[RP_MAG_OUT] > 0 ? r.t / r.dur[RP_MAG_OUT] : 1.0f;
            return u >= GRAB_U ? MM_HAND : MM_SEATED;
        }
        case RP_MAG_SWAP: {
            float u = (r.t - reloadPhaseStart(r, RP_MAG_SWAP)) / std::max(r.dur[RP_MAG_SWAP], 1e-4f);
            if (g.roundsMag) return u >= p.grabAt ? MM_HAND : MM_HIDDEN;
            if (u < p.dropAt) return MM_HAND;
            return u < p.grabAt ? MM_HIDDEN : MM_HAND;
        }
        case RP_MAG_IN: return MM_HAND;
        default: return seated;
    }
}


// finger pose of the support (left) hand: the weapon's grip preset, opened / pinched / released per reload phase
HandPose leftFingerPose(int wi, const WeaponState& w, bool trackOn, float relax) {
    const HandPose base = handPreset(leftSock(wi).preset);
    const HandPose open = handPreset(HP_OPEN), pinch = handPreset(HP_PINCH), bolt = handPreset(HP_BOLT);
    if (!trackOn || w.rl.phase == RP_NONE) return handLerp(base, handPreset(HP_RELAXED), relax);
    const ReloadProfile& pr = reloadProfile(wi);
    const ReloadState& r = w.rl;
    float u = (r.t - reloadPhaseStart(r, r.phase)) / std::max(r.dur[r.phase], 1e-4f);
    u = clampf(u, 0.0f, 1.0f);
    const int mm = magMode(wi, w);
    if (pr.shell) return handLerp(mm == MM_HAND ? pinch : open, base, mm == MM_HAND ? 0.0f : 0.25f);
    switch (r.phase) {
        case RP_MAG_OUT:
            if (u < 0.30f) return handLerp(base, open, sm01(u / 0.30f));
            return handLerp(open, pinch, sm01((u - 0.30f) / std::max(GRAB_U - 0.30f, 0.05f)));
        case RP_MAG_SWAP: return mm == MM_HAND ? pinch : open;
        case RP_MAG_IN: return handLerp(pinch, open, sm01((u - 0.82f) / 0.18f));
        case RP_CHARGE: return u < 0.55f ? handLerp(open, bolt, sm01((u - 0.35f) / 0.20f)) : handLerp(bolt, open, sm01((u - 0.78f) / 0.22f));
        case RP_RETURN: return handLerp(open, base, sm01(u));
        default: return base;
    }
}

} // namespace

ArmorySockets armoryWeaponSockets(int w) {
    w=clampInt(w,0,WEAPON_COUNT-1);
    const Geo& g=geoFor(w);ArmorySockets s;
    s.muzzle=g.muzzle;s.grip={0,-.035f,g.gripL.z};
    // The mount is the receiver rail, not the top of the baked optic housing.
    s.optic={0,.077f,-.46f};
    if(w==0)s.optic={0,.092f,-.49f};
    if(w==7)s.optic={0,.059f,-.30f};
    if(w==1||w==9)s.optic={0,w==1?.0715f:.0935f,-.20f};
    if(w==5)s.optic={0,.069f,-.40f};
    if(w==8)s.optic={0,.085f,-.47f};
    s.stockZ=w==7?-.19f:isSignatureWeapon(w)?-.38f:-.30f;
    s.barrelZ=g.muzzle.z+(w==1||w==9?.10f:w==7?.17f:.28f);
    s.charm={isSignatureWeapon(w)?-.061f:-.046f,-.012f,(w==1||w==9)?-.26f:w==7?-.36f:-.53f};
    return s;
}

WorldWeaponPose worldWeaponPose(int wi,const WeaponPresentation& state) {
    wi=clampInt(wi,0,WEAPON_COUNT-1);
    const Geo& g=geoFor(wi);WorldWeaponPose out;
    WeaponState w;Pose p=restPose(wi);
    if(state.armoryConfigured&&state.configuration.weapon==wi){w.configuration=state.configuration;w.armoryConfigured=true;}
    if((state.flags&WP_RELOAD)&&state.phase>RP_NONE) {
        w.mag=(state.flags&WP_EMPTY)?0:1;w.reserve=100;
        auto config=state.armoryConfigured?w.configuration:armory::WeaponConfig();config.weapon=wi;
        w.rl=weaponBuildReloadState(config,w.mag==0);w.reloading=true;
        if(reloadProfile(wi).shell&&state.shellCount>0){
            w.rl.shellN=state.shellCount;w.rl.dur[RP_MAG_SWAP]=w.rl.shellTime*state.shellCount;
            w.rl.total=0;for(float duration:w.rl.dur)w.rl.total+=duration;
        }
        w.rl.phase=state.phase;w.rl.empty=(state.flags&WP_EMPTY)!=0;
        w.rl.t=reloadPhaseStart(w.rl,state.phase)+w.rl.dur[state.phase]*clampf(state.phaseU/1000.f,0,1);
        p=reloadProfile(wi).shell?evalShell(w.rl,wi):evalTrack(trackFor(wi,w.rl.empty),w.rl,wi);
    }
    if(!(state.flags&WP_RELOAD)&&(state.flags&WP_FIRE)) {
        float u=clampf(state.actionU/1000.f,0,1);
        p.v[B0]=std::sin(PI*clampf(u/.6f,0,1));
        if(wi==5){p.v[B0]=smoothstepf(.12f,.32f,u)*(1-smoothstepf(.4f,.62f,u));p.v[HPZ]+=p.v[B0]*.14f;}
        if(wi==3||wi==W_KAR98){p.v[B0]=smoothstepf(.22f,.4f,u)*(1-smoothstepf(.46f,.64f,u));p.v[B1]=smoothstepf(.1f,.22f,u)*(1-smoothstepf(.64f,.78f,u));}
    }
    Vec3 grip=rightSock(wi).H;
    out.gun=Mat4::translation(Vec3(p.v[GPX],p.v[GPY],p.v[GPZ]))*
        Mat4::rotationX(p.v[GRX])*Mat4::rotationY(p.v[GRY])*Mat4::rotationZ(p.v[GRZ])*Mat4::translation(-grip+Vec3(0,-.05f,0));
    out.right=out.gun.transformPoint(grip);out.left=out.gun.transformPoint({p.v[HPX],p.v[HPY],p.v[HPZ]});
    out.muzzle=out.gun.transformPoint(state.armoryConfigured&&state.configuration.weapon==wi?armoryMuzzle(state.configuration):g.muzzle);
    int mode=magMode(wi,w);out.drawMagazine=g.hasMag&&mode!=MM_HIDDEN;
    Mat4 seat=Mat4::translation(g.seat)*Mat4::rotationX(g.seatTilt);
    Mat4 link=g.roundsMag?Mat4():rigidInv(handMat(g.grabP,g.grabR))*seat;
    out.magazine=out.gun*(mode==MM_HAND?handMat({p.v[HPX],p.v[HPY],p.v[HPZ]},{p.v[HRX],p.v[HRY],p.v[HRZ]})*link:seat);
    float slide=p.v[B0]*(g.slideTravel>0?g.slideTravel:.066f);
    out.action=out.gun*Mat4::translation({0,0,slide});
    out.cover=out.gun*Mat4::translation({0,.062f,-.47f})*Mat4::rotationX(-p.v[B1]*1.25f);
    if(wi==5)out.action=out.gun*Mat4::translation({0,0,-.62f+p.v[B0]*.14f});
    if(wi==6)out.action=out.gun*Mat4::translation({0,.004f,-.52f})*Mat4::rotationX(-p.v[B1]*.55f);
    if(wi==3)out.action=out.gun*Mat4::translation({0,.022f,-.50f+p.v[B0]*.10f})*Mat4::rotationZ(p.v[B1]*1.25f);
    if(wi==W_KAR98)out.action=out.gun*Mat4::translation({0,0,p.v[B0]*.10f})*Mat4::translation({0,.03f,-.49f})*Mat4::rotationZ(p.v[B1]*1.25f)*Mat4::translation({0,-.03f,.49f});
    if(wi==2)out.action=out.gun*Mat4::translation({0,0,-.70f})*Mat4::rotationZ(state.shot*.6f);
    return out;
}

// ====================================================================================================
//  Game methods
// ====================================================================================================

#define VM_FOV (g_set.vmFov)   // separate viewmodel FOV (settings): zooming the world must not stretch the gun

Vec3 Game::vmToWorld(const Vec3& p) const {
    Vec3 eye = cameraPos(), f = cameraForward();
    Vec3 s = normalize(cross(f, Vec3(0, 1, 0)));
    Vec3 u = cross(s, f);
    float r = std::tan(deg2rad(fovNow) * 0.5f) / std::tan(deg2rad(VM_FOV) * 0.5f);   // same screen position under the zoomed world projection
    return eye + (s * p.x + u * p.y) * r - f * p.z;
}

Vec3 Game::vmDirToWorld(const Vec3& d) const {
    Vec3 f = cameraForward();
    Vec3 s = normalize(cross(f, Vec3(0, 1, 0)));
    Vec3 u = cross(s, f);
    float r = std::tan(deg2rad(fovNow) * 0.5f) / std::tan(deg2rad(VM_FOV) * 0.5f);
    return (s * d.x + u * d.y) * r - f * d.z;
}

void Game::buildViewmodelExtras() {
    if (vm.extrasBuilt) return;
    vm.extrasBuilt = true;
    for (int w = 0; w < WEAPON_COUNT; w++) {
        MeshBuilder m;
        buildViewMagazine(m, w);
        vmMag[w] = m.build();
    }
    for(int w=W_SPECTRE;w<MODERN_WEAPON_COUNT;w++) { MeshBuilder b; buildSignatureGlass(b,w); vmSignatureGlass[w-W_SPECTRE]=b.build(); }
    { MeshBuilder lid; lid.addRoundedBox(Vec3(0,.012f,-.09f),Vec3(.105f,.022f,.19f),.006f,Vec3(.20f,.22f,.23f),3); vmBastionCover=lid.build(); }
    MeshBuilder glass;
    glass.addDisc(Vec3(0,.150f,-.362f),Vec3(0,0,1),Vec3(1,0,0),Vec3(0,1,0),.0369f,48,Vec3(1,1,1),.05f);
    vmM4Glass = glass.build();
    MeshBuilder g, s;
    buildViewHandPistol(g, s);
    vmHandG22 = g.build();
    vmHandG22Sleeve = s.build();
    MeshBuilder kg, ks;
    buildViewHandKatanaR(kg, ks);
    vmHandKR = kg.build();
    vmHandKRSleeve = ks.build();
    {
        MeshBuilder kb[VMM_COUNT];
        buildViewKnife(kb);              // models_weapons.cpp: commando knife + baked right fist
        for (int i = 0; i < VMM_COUNT; i++) vmKnife[i] = kb[i].build();
    }
}

// ---------------------------------------------------------------- reload control
// B2: the pump "chunk": the fore-end slamming back / forward is a layered knock (bolt clack + low thud + a short body rattle)
static void pumpChunkSnd(Audio& a, bool forward) {
    if (!forward) {                                         // draw back: lighter clack
        a.play(SND_BOLT, 0.60f, 0.0f, 0.72f);
        a.play(SND_MAG_IN, 0.30f, 0.0f, 0.55f);
    } else {                                                // push forward: the heavy "chunk"
        a.play(SND_SLIDE, 0.62f, 0.0f, 0.74f);
        a.play(SND_MAG_IN, 0.55f, 0.0f, 0.50f);
        a.play(SND_BOUNCE, 0.22f, 0.0f, 0.45f);
    }
}

void Game::cancelReload() {
    for (int i = 0; i < WEAPON_COUNT; i++)
        if (weapons[i].reloading || weapons[i].rl.phase != RP_NONE) reloadCancel(weapons[i]);
}

void Game::ejectCasing() {
    if (!vm.poseValid) return;
    Vec3 gr = normalize(vmDirToWorld(vm.model.transformDir(Vec3(1, 0, 0))));
    Vec3 gu = normalize(vmDirToWorld(vm.model.transformDir(Vec3(0, 1, 0))));
    const EjectProfile ep = weaponEjectProfile(curWeapon);          // B23: per-weapon direction (weapon_logic.cpp)
    Vec3 gf = normalize(cross(gu, gr));
    spawnCasing(vmToWorld(vm.ejectV), gr * (ep.right * rndRange(0.75f, 1.25f)) + gu * (ep.up * rndRange(0.7f, 1.3f)) + gf * ep.fwd + player.vel * 0.5f, curWeapon);   // fx code, game_update.cpp
}

void Game::handleReloadEvents(int ev) {
    if (!ev) return;
    int wi = curWeapon;
    bool shell = reloadProfile(wi).shell;
    if (ev & RE_BOLT_OPEN) audio.play(SND_BOLT, 0.55f, 0.0f, 0.95f);
    if (ev & RE_MAG_CLEAR) {
        audio.play(SND_MAG_OUT, wi == 2 ? 0.70f : 0.55f, 0.0f, (wi == 2 || wi == 6) ? 0.8f : (shell ? 1.2f : 1.0f));
        if (wi == 6) ejectCasing();            // break-open: the spent 40mm case pops out
    }
    if (ev & RE_DROP_MAG) spawnDroppedMag();
    if (ev & RE_SHELL) audio.play(SND_MAG_IN, 0.45f, 0.0f, 1.35f);
    if (ev & RE_COMMIT) {
        if (shell) {}
        else if (reloadProfile(wi).magKind == 1) audio.play(SND_MAG_IN, 0.5f, 0.0f, wi == 6 ? 0.8f : 1.25f);
        else audio.play(SND_MAG_IN, wi == 2 ? 0.70f : 0.60f, 0.0f, wi == 2 ? 0.8f : (wi == 7 ? 1.15f : 1.0f));
    }
    if (ev & RE_CHARGE) {
        if (wi == 1 || wi == 9 || wi == W_M1911 || wi == W_P38 || wi == 6) audio.play(SND_SLIDE, 0.55f, 0.0f, wi == 9 ? 0.8f : (wi == 6 ? 0.7f : 1.0f));
        else audio.play(SND_BOLT, 0.55f, 0.0f, wi == 3 ? 1.0f : (shell ? 0.75f : 1.05f));
        if (shell) { pumpChunkSnd(audio, true); ejectCasing(); }
    }
}

void Game::startReload() {
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY) return;
    if (w.switchTimer > 0.2f || throwTimer > 0.0f || meleeTimer > 0.0f) {         // hands are busy: B6 buffers the request
        const WeaponDef& d = WEAPONS[curWeapon];
        if ((d.kind == 0 || d.kind == 2) && d.magSize > 0 && !w.reloading && w.mag < weaponMagSize(w,curWeapon) && w.reserve > 0) queuePush(actQueue, QA_RELOAD);
        return;
    }
    int ev = reloadStart(w, curWeapon);
    if (!ev) return;                    // refused: already reloading, full mag, no reserve, melee/launcher
    aiming = false;
    handleReloadEvents(ev);
}

void Game::finishReload() {
    // forced completion (not used by the game loop; kept for API compatibility)
    WeaponState& w = weapons[curWeapon];
    int guard = 0;
    while (w.reloading && guard++ < 8) handleReloadEvents(reloadAdvance(w, curWeapon, 10.0f));
}

void Game::switchWeapon(int idx) {
    if (pvpEvolutionOn()) return; // Only an authoritative promotion can change the assigned weapon.
    if (!pvpEvolutionAllowedWeapon(idx) || idx == curWeapon) return;
    if (meleeTimer > 0 || weapons[curWeapon].switchTimer > 0.28f) {      // B6: hands busy - remember the request for a moment
        if (state == ST_PLAY) queuePush(actQueue, QA_SWITCH, idx);
        return;
    }
    bloom = 0.0f;
    cancelReload();                     // ammo stays exactly as it was (or as committed)
    lastWeapon = curWeapon;
    curWeapon = idx;
    katanaChain = 0;                    // a weapon change drops the katana chain
    katanaChainT = 0.0f;
    weapons[curWeapon].switchTimer = 0.42f;      // aiming turns false (switchTimer > 0): ADS and the scope ease out on their own
    vm.tailT = 0;
    vm.inspectT = 0.0f;                          // an inspect ends with the gun
    vm.inspectBlend = vm.inspectBlendV = vm.inspectPoseT = 0.0f;
    vm.reloadBlend = 0.0f;
    recoilShot = 0;                              // every gun starts its own pattern at shot 0
    sprintOutT = 0.0f; fireBufT = 0.0f;
    wpnSlotFlash = 0.6f;                         // slot bar highlight flash after any switch
    audio.play(SND_EQUIP, 0.5f);
}

// ---------------------------------------------------------------- recoil
void Game::vmFire(float strength) {
    float k = 0.55f + 0.45f * strength;
    float adsK = 1.0f - 0.45f * adsT;
    const bool m4 = curWeapon == 0;
    vm.kickZv += (m4 ? 2.15f : 1.9f) * k * adsK;
    vm.kickRXv += (m4 ? 1.10f : 1.5f) * k * adsK;
    vm.kickRYv += rndRange(-1.0f, 1.0f) * (m4 ? .20f : .55f) * k;
    vm.kickRZv += rndRange(-1.0f, 1.0f) * (m4 ? .30f : .9f) * k;
    if ((curWeapon == 0 || curWeapon == 3) && !(weapons[curWeapon].suppressor && weaponCanSuppress(curWeapon))) vm.tailT = 0.11f;
}

// ---------------------------------------------------------------- dropped magazines
void Game::spawnDroppedMag() {
    int wi = curWeapon;
    if (!geoFor(wi).hasMag || geoFor(wi).roundsMag) return;
    DropMag d;
    d.weapon = wi;
    d.pos = vmToWorld(vm.magPosV);
    Vec3 f = cameraForward();
    Vec3 s = normalize(cross(f, Vec3(0, 1, 0)));
    // orientation: view-space rotation of the mag in the hand -> world
    Mat4 R = stripTranslationScale(vm.magM);
    Mat4 B;   // view -> world basis (columns s, u, -f)
    Vec3 u = cross(s, f);
    B.m[0] = s.x; B.m[1] = s.y; B.m[2] = s.z;
    B.m[4] = u.x; B.m[5] = u.y; B.m[6] = u.z;
    B.m[8] = -f.x; B.m[9] = -f.y; B.m[10] = -f.z;
    d.orient = B * R;
    d.vel = vmDirToWorld(vm.magVelV) * 0.7f + player.vel * 0.8f + Vec3(0, 0.4f, 0) - s * 0.5f;
    d.spin = Vec3(rndRange(-4.0f, 4.0f), rndRange(-3.0f, 3.0f), rndRange(-4.0f, 4.0f));
    d.life = 7.0f;
    if (droppedMags.size() > 5) droppedMags.erase(droppedMags.begin());
    droppedMags.push_back(d);
}

void Game::updateDroppedMags(float dt) {
    for (auto& d : droppedMags) {
        d.life -= dt;
        if (d.still) continue;
        d.vel.y -= 14.0f * dt;
        d.pos += d.vel * dt;
        float sp = length(d.spin);
        if (sp > 1e-3f) d.orient = rotAxisAngle(d.spin, sp * dt) * d.orient;
        float gy = groundHeightAt(d.pos.x, d.pos.z, 0.05f, d.pos.y + 0.3f, 0.6f);
        float rest = gy + 0.045f;
        if (d.pos.y < rest) {
            d.pos.y = rest;
            if (d.vel.y < -1.2f) {
                audio.playAt(SND_BOUNCE, d.pos, cameraPos(), cameraRight(), 0.30f, 0.8f);
                d.vel.y *= -0.28f;
                d.vel.x *= 0.55f; d.vel.z *= 0.55f;
                d.spin = d.spin * 0.45f + Vec3(rndRange(-2, 2), 0, rndRange(-2, 2));
            } else {
                d.vel = Vec3(0, 0, 0);
                d.spin = Vec3(0, 0, 0);
                d.still = true;
            }
        }
    }
    droppedMags.erase(std::remove_if(droppedMags.begin(), droppedMags.end(), [](const DropMag& d) { return d.life <= 0; }),
                      droppedMags.end());
}

void Game::drawDroppedMags() {
    if (droppedMags.empty()) return;
    sceneShader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texMetal.id);
    sceneShader.set1i("uUseTex", 1);
    sceneShader.set1i("uUseNormal", 0);
    sceneShader.set3f("uBaseColor", Vec3(1, 1, 1));
    for (auto& d : droppedMags) {
        const Mesh& mesh = vmMag[clampInt(d.weapon, 0, WEAPON_COUNT - 1)];
        if (!mesh.indexCount) continue;
        float sc = 0.80f * sm01(d.life / 0.8f);          // shrinks away over the last 0.8 s
        sceneShader.setMat4("uModel", Mat4::translation(d.pos) * d.orient * Mat4::scaling(Vec3(sc, sc, sc)));
        mesh.draw();
    }
}

// ---------------------------------------------------------------- main viewmodel update
void Game::updateViewmodel(float dtIn) {
    float dt = clampf(dtIn, 0.0f, 0.05f);
    const int wi = curWeapon;
    const WeaponDef def = armoryWeaponDef(weapons[wi],wi);
    WeaponState& w = weapons[wi];
    const Geo& geo = geoFor(wi);
    Tune tune = tuneFor(wi);
    const auto appearance=armoryAppearance(w,wi);
    const auto* optic=armory::attachmentDef(appearance.attachments[armory::OPTIC]);
    if(optic&&optic->optic!=weaponStockOptic(wi)) {
        ArmorySockets sockets=armoryWeaponSockets(wi);
        tune.ads.y=-(optic->optic==OPT_IRON?sockets.optic.y:sockets.optic.y+.044f)*tune.scale;
    }
    {   // MW4_VMTUNE="dx,dy,dz,scaleMul": global hip-pose experiment for composing the framing (screenshots only)
        static float tv[4] = {0, 0, 0, 1}; static bool tin = false;
        if (!tin) { tin = true; const char* e = getenv("MW4_VMTUNE"); if (e) sscanf(e, "%f,%f,%f,%f", &tv[0], &tv[1], &tv[2], &tv[3]); }
        tune.hip.x += tv[0]; tune.hip.y += tv[1]; tune.hip.z += tv[2]; tune.scale *= tv[3];
    }
    {   // settings: framing preset + X/Y/Z offsets (hip pose only: the ADS sight line stays on the view axis)
        const VmPresetDef& pr = vmPresetDef(g_set.vmPreset);
        tune.hip += Vec3(pr.dx + g_set.vmOffX, pr.dy + g_set.vmOffY, pr.dz + g_set.vmOffZ);
        tune.scale *= pr.scale;
        if(isWorldWarWeapon(wi)) {
            const auto sight=worldWarSight(wi);
            tune.ads.y=-sight.height*tune.scale;
            tune.ads.z=-sight.eyeRelief-sight.rearZ*tune.scale;
        }
        // the projection keeps a fixed vertical FOV, so the same view-space x lands at a different screen fraction per aspect ratio:
        // scale the hip x with the aspect (16:9 = 1) and keep the gun at the same place across 4:3, 16:10 and 21:9
        float asp = height > 0 ? (float)width / (float)height : 16.0f / 9.0f;
        tune.hip.x *= clampf(asp / (16.0f / 9.0f), 0.6f, 1.6f);
    }

    if (!vm.lastInit) {
        vm.lastInit = true;
        vm.lastYaw = player.yaw; vm.lastPitch = player.pitch;
        vm.prevLandDip = player.landDip;
    }

    // ---- view rotation -> weapon lag (springs recover; the aim itself is untouched)
    float dYaw = player.yaw - vm.lastYaw;
    if (dYaw > PI) dYaw -= 2 * PI; else if (dYaw < -PI) dYaw += 2 * PI;
    float dPitch = player.pitch - vm.lastPitch;
    vm.lastYaw = player.yaw; vm.lastPitch = player.pitch;
    float adsE = adsCurve(adsT);
    float lagK = 1.0f - 0.65f * adsE;
    vm.swayX = clampf(vm.swayX + dYaw * 0.75f * lagK, -0.045f, 0.045f);
    vm.swayY = clampf(vm.swayY - dPitch * 0.60f * lagK, -0.035f, 0.035f);
    vm.swayRY = clampf(vm.swayRY - dYaw * 0.90f * lagK, -0.06f, 0.06f);
    vm.swayRX = clampf(vm.swayRX - dPitch * 0.80f * lagK, -0.05f, 0.05f);
    spring(vm.swayX, vm.swayXv, 0.0f, 11.0f, dt);
    spring(vm.swayY, vm.swayYv, 0.0f, 11.0f, dt);
    spring(vm.swayRY, vm.swayRYv, 0.0f, 9.0f, dt);
    spring(vm.swayRX, vm.swayRXv, 0.0f, 9.0f, dt);

    // ---- recoil springs
    spring(vm.kickZ, vm.kickZv, 0.0f, wi == 0 ? 28.0f : 22.0f, dt);
    spring(vm.kickRX, vm.kickRXv, 0.0f, wi == 0 ? 24.0f : 20.0f, dt);
    spring(vm.kickRY, vm.kickRYv, 0.0f, 16.0f, dt);
    spring(vm.kickRZ, vm.kickRZv, 0.0f, 16.0f, dt);
    vm.kickZ = clampf(vm.kickZ, -0.02f, 0.07f);
    vm.kickRX = clampf(vm.kickRX, -0.03f, 0.08f);

    // ---- landing impact: player.landDip jumps on touch-down
    if (player.landDip > vm.prevLandDip + 0.02f) vm.landYv -= player.landDip * 7.0f;
    vm.prevLandDip = player.landDip;
    spring(vm.landY, vm.landYv, 0.0f, 13.0f, dt);

    // ---- smoothed, phase-continuous walk bob
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    bool moving = player.onGround && hspeed > 0.6f;
    float ampT = moving ? smoothstepf(.15f,1.0f,hspeed)*clampf(hspeed / 5.3f, 0.0f, 1.5f) : 0.0f;
    spring(vm.bobAmp, vm.bobAmpV, ampT, 7.0f, dt);
    vm.bobPhase = player.bobPhase;   // camera, arms and footsteps share one distance-driven stride
    Vec3 forward(-std::sin(player.yaw), 0, -std::cos(player.yaw));
    Vec3 right(std::cos(player.yaw), 0, -std::sin(player.yaw));
    spring(vm.moveForward, vm.moveForwardV, clampf(dot(player.vel, forward) / 7.9f, -1.0f, 1.0f), 10.0f, dt);
    spring(vm.moveSide, vm.moveSideV, clampf(dot(player.vel, right) / 5.3f, -1.0f, 1.0f), 10.0f, dt);

    // ---- sprint blend
    bool sprintNow = player.sprinting && !w.reloading && !aiming && throwTimer <= 0 && meleeTimer <= 0;
    float sprintTarget = sprintNow ? smoothstepf(.6f, 4.5f, hspeed) * (player.onGround ? 1.0f : .25f) : 0.0f;
    if ((vm.dbgFlags & 2) && !w.reloading && !aiming) sprintTarget = 1.0f;     // MW4_VMDBG=sprint: hold the full sprint pose without moving
    spring(vm.sprint, vm.sprintV, sprintTarget, sprintTarget > vm.sprint ? 9.0f : 14.0f, dt);
    vm.sprint = clampf(vm.sprint, -0.05f, 1.05f);
    float sp = sm01(vm.sprint) * (1.0f - adsE);
    float reloadTarget=(w.reloading&&(def.kind==0||def.kind==2)&&wi!=4)?1.f:0.f;
    vm.reloadBlend+=(reloadTarget-vm.reloadBlend)*(1-std::exp(-dt*7));

    // ---- wall avoidance: probe along the view direction, pull the gun back / down smoothly
    {
        float target = 0.0f;
        if (!freecam && state == ST_PLAY) {
            float tHit; Vec3 n;
            Vec3 ro = cameraPos(), rd = cameraForward(false);
            if (rayBallistic(ro, rd, geo.reach, tHit, n))
                target = sm01(1.0f - clampf((tHit - 0.30f) / (geo.reach - 0.30f), 0.0f, 1.0f));
        }
        if (vm.dbgFlags & 4) target = 0.85f;      // MW4_VMDBG=wall : preview the pull-back pose
        spring(vm.wall, vm.wallV, target, 13.0f, dt);
        vm.wall = clampf(vm.wall, 0.0f, 1.0f);
    }

    // ---- compose
    Vec3 pos = lerp(tune.hip, tune.ads, adsE);
    float rotX = tune.rotX, rotY = lerpf(tune.rotY, 0.0f, adsE), rotZ = lerpf(tune.rotZ, 0.0f, adsE);

    float breathK = 1.0f - adsE * 0.85f;
    pos.x += std::sin(gameTime * 1.15f) * 0.0016f * breathK;
    pos.y += std::sin(gameTime * 1.70f) * 0.0022f * breathK;
    rotZ += std::sin(gameTime * 0.9f) * 0.004f * breathK;

    float bobK = vm.bobAmp * (1.0f - 0.9f * adsE);
    pos.x += std::cos(vm.bobPhase) * 0.009f * bobK;
    pos.y += std::sin(vm.bobPhase * 2.0f) * 0.012f * bobK;
    rotZ += std::cos(vm.bobPhase) * 0.012f * bobK;
    rotX += std::sin(vm.bobPhase * 2.0f) * 0.008f * bobK;

    // A figure-eight shoulder swing, with a smaller recoil of the arms at each planted foot.
    // Heavy weapons stay closer to the chest; pistols and the SMG move more freely.
    float weight = (wi == 2 || wi == W_BASTION || wi == W_SANDSTORM) ? .55f : ((wi == 1 || wi == 7 || wi == 9) ? 1.10f : .85f);
    float run = sp * vm.bobAmp * (1.0f-sm01(vm.reloadBlend)) * weight;
    float stride = vm.bobPhase;
    float sway = std::cos(stride), bounce = std::sin(stride * 2.0f);
    float plant = std::pow(.5f - .5f * std::sin(stride * 2.0f), 3.0f);
    pos.x += sway * .022f * run;
    pos.y += (bounce * .016f - plant * .008f) * run;
    pos.z += (std::sin(stride * 2.0f + .55f) * .014f + plant * .006f) * run;
    rotX += (bounce * .018f - plant * .012f) * run;
    rotY += sway * .026f * run;
    rotZ += std::sin(stride) * .035f * run;
    // Momentum lags into a turn and tips forward slightly when braking, without moving the aim.
    float travel = (1.0f - adsE) * (1.0f-.85f*sm01(vm.reloadBlend));
    pos.z += clampf(vm.moveForwardV, -3.0f, 3.0f) * .004f * travel;
    rotX -= vm.moveForward * .025f * travel;
    rotZ -= vm.moveSide * .035f * travel;

    pos.x += vm.swayX; pos.y += vm.swayY + vm.landY;
    rotY += vm.swayRY; rotX += vm.swayRX + vm.landYv * -0.004f;
    rotZ += -vm.swayX * 1.2f;

    pos.z += vm.kickZ;
    rotX += vm.kickRX + player.recoilPitch * 0.10f * (1.0f - adsE);
    rotY += vm.kickRY; rotZ += vm.kickRZ;

    if (wi == 1 || wi == 7 || wi == 9) {  // compact weapons: compressed ready position
        pos.y -= .020f * sp; pos.x -= .030f * sp; pos.z += .040f * sp;
        rotX -= .12f * sp; rotY += .08f * sp; rotZ -= .30f * sp;
    } else if (wi == 4) {  // keep the blade angled clear of the centre of the view
        pos.y -= .10f * sp; pos.z += .05f * sp; rotZ -= .20f * sp;
    } else {  // rifles: stock tucked against the shoulder, muzzle lowered across the chest
        pos.y -= .025f * sp; pos.x += .015f * sp; pos.z += .060f * sp;
        rotX -= .16f * sp; rotY += .10f * sp; rotZ -= (wi == 2 ? .22f : .42f) * sp;
    }

    {   // wall pull-back
        float k = vm.wall * (1.0f - 0.5f * adsE);
        pos.z += 0.20f * k; pos.y -= 0.045f * k; pos.x += 0.03f * k;
        rotX += -0.40f * k; rotY += 0.18f * k;
    }

    // ---- reload track
    Pose P = restPose(wi);
    bool shellRl = reloadProfile(wi).shell;
    if (w.reloading && (def.kind == 0 || def.kind == 2) && w.rl.phase != RP_NONE)
        P = shellRl ? evalShell(w.rl, wi) : evalTrack(trackFor(wi, w.rl.empty), w.rl, wi);
    {   // the weapon rises / pushes out while reloading so the magwell and the sweeping support hand stay inside the window
        float k = sm01(vm.reloadBlend);
        bool compact = (wi == 1 || wi == 9 || wi == W_M1911 || wi == W_P38);
        const bool periodClip=wi==W_GARAND||wi==W_KAR98;
        pos.x -= 0.03f * k; pos.y += (periodClip?.04f:compact ? 0.05f : 0.10f) * k;
        // Bring the clip receiver within arm reach instead of exposing the shoulder cap.
        pos.z += (periodClip?.20f:compact?-.06f:-.12f)*k;
        rotX += 0.06f * k;
    }
    pos.x += P.v[GPX]; pos.y += P.v[GPY]; pos.z += P.v[GPZ];
    rotX += P.v[GRX]; rotY += P.v[GRY]; rotZ += P.v[GRZ];

    // ---- equip: rises from below with a roll, tiny overshoot
    float sw = w.switchTimer;
    if (sw > 0.0f) {
        float u = clampf(1.0f - sw / 0.42f, 0.0f, 1.0f);
        float k = 1.0f - easeOutBack(u);
        pos.y -= k * 0.42f; pos.x += k * 0.10f; rotX += k * 0.80f; rotZ += k * 0.35f; rotY -= k * 0.20f;
    }
    {   // staging hooks: MW4_VMDBG=inspect:0..1 / throw:0..1 hold those states for screenshots
        static bool dbgInit = false;
        if (!dbgInit) {
            dbgInit = true;
            const char* f = getenv("MW4_VMDBG");
            if (f) {
                const char* q = strstr(f, "inspect:"); if (q) g_dbgInspect = (float)atof(q + 8);
                q = strstr(f, "throw:"); if (q) g_dbgThrow = (float)atof(q + 6);
            }
        }
        if (g_dbgThrow > -1.0f) throwTimer = 0.62f * (1.0f - clampf(g_dbgThrow, 0.0f, 0.999f));
    }
    const bool droneHeld=pvpOn()&&cooking&&grenadeType==GT_DRONE&&pvpDroneCharges>0;
    const bool droneDeploy=pvpOn()&&pvpDroneLaunchT>0;
    if (throwTimer > 0.0f && !droneDeploy) {
        float u = clampf(1.0f - throwTimer / 0.62f, 0.0f, 1.0f);
        float k = sm01(u / 0.22f) * (1.0f - sm01((u - 0.55f) / 0.45f));
        pos.y -= k * 0.26f; rotZ += k * 0.5f; rotX += k * 0.15f;
    }
    if(droneHeld||droneDeploy) {
        float u=droneHeld?0:clampf(1-pvpDroneLaunchT/PVP_DRONE_LAUNCH_SECONDS,0,1);
        float lower=droneHeld?1:1-sm01((u-.55f)/.45f);
        pos.y-=.23f*lower;pos.x+=.07f*lower;rotZ+=.24f*lower;rotX+=.10f*lower;
    }

    vm.knifeVis = 0.0f;
    if (vm.dbgFlags & (16 | 32)) vm.knifeSlash = (vm.dbgFlags & 32) != 0;
    if (vm.dbgFlags & 16)                                   // frozen stab preview (MW4_VMDBG=knife[:0..1])
        meleeTimer = MELEE_TIME * (1.0f - (vm.dbgMeleeF >= 0.0f ? vm.dbgMeleeF : 0.48f));
    if (vm.dbgFlags & 32)                                   // frozen slash preview (MW4_VMDBG=knife2)
        meleeTimer = MELEE_TIME * (1.0f - (vm.dbgMeleeF >= 0.0f ? vm.dbgMeleeF : 0.58f));
    if (meleeTimer > 0.0f && wi == 4 && meleeStage <= 2) {
        // Katana swings: both hands ride the handle, so everything below moves the whole sword. Each swing = a short wind-up (blade
        // goes back / up), the strike (peak at ~50 % of the swing) and a slow settle back to the ready stance (recovery).
        float u = clampf(1.0f - meleeTimer / std::max(meleeDur, 0.01f), 0.0f, 1.0f);
        float wind = u < 0.30f ? std::sin(clampf(u / 0.30f, 0.0f, 1.0f) * PI) : 0.0f;
        float strike = sm01((u - 0.16f) / 0.34f) * (1.0f - sm01((u - 0.55f) / 0.45f));
        float roll = 0.0f;
        if (meleeStage == 0) {            // diagonal: from the upper right across to the lower left
            pos.x += 0.07f * wind - 0.20f * strike; pos.y += 0.06f * wind - 0.03f * strike; pos.z += 0.04f * wind - 0.14f * strike;
            rotX += 0.30f * wind - 1.45f * strike; rotY += -0.20f * wind + 0.85f * strike; rotZ += -0.50f * wind + 0.90f * strike;
            roll = 1.0f;
        } else if (meleeStage == 1) {     // reverse: from the lower left back up to the right
            pos.x += -0.10f * wind + 0.24f * strike; pos.y += -0.04f * wind + 0.05f * strike; pos.z += 0.04f * wind - 0.12f * strike;
            rotX += -0.30f * wind + 0.35f * strike; rotY += 0.55f * wind - 1.30f * strike; rotZ += 0.45f * wind - 0.95f * strike;
            roll = -1.0f;
        } else {                          // overhead finisher: the blade goes back over the shoulder, then chops straight down
            pos.x += 0.0f; pos.y += 0.10f * wind - 0.16f * strike; pos.z += 0.09f * wind - 0.18f * strike;
            rotX += 0.60f * wind - 1.95f * strike; rotZ += 0.04f * strike;
            roll = 0.5f;
        }
        P.v[HRZ] += roll * 0.30f * strike;                    // wrist roll of the pommel hand (rotation about the handle axis keeps it on the tsuka)
        vm.katanaStrike = strike; vm.katanaRoll = roll;
    } else if (meleeTimer > 0.0f) {
        // commando knife: the equipped gun dips out of the way, the knife hand slashes / stabs
        float k = clampf(1.0f - meleeTimer / MELEE_TIME, 0.0f, 1.0f);
        // equipped gun lowered off screen while the knife is up
        float drop = sm01(k / 0.16f) * (1.0f - sm01((k - 0.72f) / 0.26f));
        pos.x += drop * 0.36f; pos.y -= drop * 0.68f; pos.z += drop * 0.20f;
        rotZ += drop * 0.55f; rotX += drop * 0.75f; rotY += drop * 0.30f;
        // knife keyframes: hide -> cocked -> strike -> follow-through -> hide
        static const VmPose hide{Vec3(0.52f, -0.80f, -0.38f), 1.25f, -0.55f, -2.30f};
        VmPose cock, strike, follow;
        if (vm.knifeSlash) {     // diagonal slash: raised high right, sweeping down across to the left
            cock   = {Vec3(0.40f, 0.06f, -0.34f), -0.55f, -0.45f, -0.55f};
            strike = {Vec3(-0.14f, -0.26f, -0.48f), 0.30f, 0.15f, -2.05f};
            follow = {Vec3(-0.22f, -0.34f, -0.42f), 0.44f, 0.24f, -2.45f};
        } else {                 // straight stab: cocked at the shoulder, thrust into the centre
            cock   = {Vec3(0.35f, -0.15f, -0.32f), 0.42f, -0.30f, -1.15f};
            strike = {Vec3(0.05f, -0.13f, -0.56f), -0.12f, -0.16f, -1.35f};
            follow = {Vec3(-0.03f, -0.19f, -0.50f), 0.02f, -0.28f, -1.52f};
        }
        VmPose kp;
        if (k < 0.26f)      kp = lerpPose(hide, cock, sm01(k / 0.26f));
        else if (k < 0.42f) kp = cock;                                      // hold the wind-up
        else if (k < 0.56f) kp = lerpPose(cock, strike, sm01((k - 0.42f) / 0.14f));
        else if (k < 0.74f) kp = lerpPose(strike, follow, sm01((k - 0.56f) / 0.18f));
        else                kp = lerpPose(follow, hide, sm01((k - 0.74f) / 0.26f));
        vm.knifeVis = 1.0f;
        vm.knifeM = Mat4::translation(kp.p) * Mat4::rotationX(kp.rx) * Mat4::rotationY(kp.ry) *
                    Mat4::rotationZ(kp.rz) * Mat4::scaling(Vec3(1.0f, 1.0f, 1.0f));

    }

    // ---- weapon inspect (I): the gun turns in the hand, nothing else. Any action ends it.
    if (vm.inspectT > 0.0f) {
        bool busy = w.reloading || aiming || player.sprinting || throwTimer > 0.0f || meleeTimer > 0.0f || w.switchTimer > 0.0f ||
                    mouseDown[0] || wpnMenuOpen || state != ST_PLAY;
        if (busy) vm.inspectT = 0.0f;
        else { vm.inspectT += dt; if (vm.inspectT > INSPECT_TIME) vm.inspectT = 0.0f; }
    }
    if (g_dbgInspect > -1.0f) vm.inspectT = std::max(0.001f, g_dbgInspect * INSPECT_TIME);
    g_inspK = 0.0f;
    if(vm.inspectT>0)vm.inspectPoseT=vm.inspectT;
    float inspectTarget=vm.inspectT>0?1.f:0.f;
    spring(vm.inspectBlend,vm.inspectBlendV,inspectTarget,inspectTarget>0?22.f:30.f,dt);
    if (vm.inspectBlend > .0001f) {
        float u = vm.inspectPoseT / INSPECT_TIME;
        // Hold the last inspection pose while returning to ready. Firing/reload
        // still cancel immediately; the cosmetic turn settles instead of popping.
        float k = sm01(u / 0.16f) * (1.0f - sm01((u - 0.84f) / 0.16f))*
            clampf(vm.inspectBlend,0,1)*(1-adsE);
        g_inspK = k;
        float turn = std::sin(clampf((u - 0.16f) / 0.68f, 0.0f, 1.0f) * PI * 2.0f);   // slow rotate one way, back, ...
        pos.x -= 0.045f * k; pos.y += 0.025f * k; pos.z += 0.04f * k;
        rotY += k * (0.35f + 0.85f * turn);
        rotX += k * 0.18f;
        rotZ += k * (0.28f + 0.22f * turn);
    }

    if(gameMode==MODE_EXTRACTION) {
        int local=extractionLocalId();const auto& s=exLife.slots[local];
        bool aid=false;
        if(s.status==XL_ACTIVE&&!ex.result) {
            aid=s.heal>0||(keys['H']&&s.kits>0&&s.health<100)||(keys['F']&&reviveNearIdx()>=0);
            for(const auto& casualty:exLife.slots)
                if(casualty.present&&casualty.status==XL_DOWN&&casualty.reviver==local&&casualty.progress>0)aid=true;
        }
        spring(vm.aidBlend,vm.aidVelocity,aid?1.f:0.f,12,dt);
        pos.y-=.20f*vm.aidBlend;rotX-=.35f*vm.aidBlend;
    }
    vm.model = Mat4::translation(pos) * Mat4::rotationX(rotX) * Mat4::rotationY(rotY) * Mat4::rotationZ(rotZ) *
               Mat4::scaling(Vec3(tune.scale, tune.scale, tune.scale));

    // ---- extras: slide / bolt
    vm.slideBack = 0; vm.boltBack = 0; vm.boltRot = 0;
    bool trackOn = w.reloading && (def.kind == 0 || def.kind == 2);
    vm.pumpBack = 0;
    if (isSignatureWeapon(wi) || wi==W_GARAND || wi==W_THOMPSON || wi==W_MP40) {
        if(trackOn) { vm.slideBack=P.v[B0]*.075f; vm.boltRot=P.v[B1]; }
        else if(w.mag==0) vm.slideBack=.075f;
        else if(w.cooldown>0) {
            float since=60.0f/def.rpm-w.cooldown;
            vm.slideBack=.075f*std::sin(PI*clampf(since/.065f,0,1));
        }
    } else if (wi == 0) {
        if (trackOn) vm.slideBack = P.v[B0] * .066f;
        else if (w.mag == 0) vm.slideBack = .066f;
        else if (w.cooldown > 0.0f) {
            float sinceShot = 60.0f / def.rpm - w.cooldown;
            vm.slideBack = .066f * std::sin(PI * clampf(sinceShot / .045f, 0.0f, 1.0f));
        }
    } else if (geo.slideTravel > 0.0f) {
        if (trackOn) vm.slideBack = P.v[B0] * geo.slideTravel;
        else if (w.mag == 0) vm.slideBack = geo.slideTravel;
        else vm.slideBack = clampf(vmKick * 0.06f, 0.0f, geo.slideTravel + 0.004f);
    } else if (wi == 5) {
        if (trackOn) vm.pumpBack = P.v[B0];
        else if (w.cooldown > 0.0f && !w.reloading) {          // pump rack after every shot: back, eject the shell, forward
            float total = 60.0f / std::max(def.rpm, 1.0f);
            float u = clampf(1.0f - w.cooldown / total, 0.0f, 1.0f);
            vm.pumpBack = smoothstepf(0.12f, 0.32f, u) * (1.0f - smoothstepf(0.40f, 0.62f, u));
            if (!vm.pumpSnd1 && u > 0.24f) { vm.pumpSnd1 = true; pumpChunkSnd(audio, false); ejectCasing(); }
            if (!vm.pumpSnd2 && u > 0.52f) { vm.pumpSnd2 = true; pumpChunkSnd(audio, true); }
        }
        if (w.cooldown <= 0.0f) { vm.pumpSnd1 = vm.pumpSnd2 = false; }
        if (!trackOn) P.v[HPZ] += vm.pumpBack * 0.14f;          // the left hand rides the fore-end
    } else if (wi == 6) {
        if (trackOn) vm.boltRot = P.v[B1];
    } else if (wi == 3 || wi==W_KAR98) {
        if (trackOn) { vm.boltBack = P.v[B0]; vm.boltRot = P.v[B1]; }
        else if (w.cooldown > 0.0f) {
            float total = 60.0f / std::max(def.rpm, 1.0f);
            float u = clampf(1.0f - w.cooldown / total, 0.0f, 1.0f);
            vm.boltRot = smoothstepf(0.10f, 0.22f, u) * (1.0f - smoothstepf(0.64f, 0.78f, u));
            vm.boltBack = smoothstepf(0.22f, 0.40f, u) * (1.0f - smoothstepf(0.46f, 0.64f, u));
            if (!vm.pumpSnd1 && u > 0.30f) { vm.pumpSnd1 = true; audio.play(SND_BOLT, 0.50f, 0.0f, 1.0f); ejectCasing(); }     // B23: the case leaves when the bolt is drawn back
            if (!vm.pumpSnd2 && u > 0.60f) { vm.pumpSnd2 = true; audio.play(SND_BOLT, 0.45f, 0.0f, 0.85f); }                // ... and the bolt closes
        }
        if (w.cooldown <= 0.0f) { vm.pumpSnd1 = vm.pumpSnd2 = false; }
    }

    // ---- hands: articulated gloves on per-weapon sockets, forearms from two-bone IK (elbows are always off screen)
    vm.drawHand = geo.leftHand; vm.drawHandR = (wi == 4);      // (flags only: the draw uses g_hd[])
    {
        const RightSock& rs = rightSock(wi);
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        // right (shooting) hand rides the gun: wrist from the grip point, fingers wrap the grip, index on the frame until the shot
        bool trigNow = (mouseDown[0] && !w.reloading) || w.cooldown > 0.0f || adsE > 0.6f;
        { static const bool ft = getenv("MW4_VMTRIG") != nullptr; if (ft) trigNow = true; }     // debug: hold the trigger finger on the trigger
        g_trig += ((trigNow ? 1.0f : 0.0f) - g_trig) * (1.0f - std::exp(-dt * 16.0f));
        HandDraw& R = g_hd[0];
        R.on = true;
        HandSock rsk = rs.s; if (wi == 1 || wi == 9 || wi == W_M1911 || wi == W_P38) rsk.scale *= 1.0f - 0.28f * adsE;
        // sniper: while the bolt cycles the right hand leaves the grip, grabs the bolt knob and rides it back and forward
        Vec3 ringR = rs.H; float boltEase = 0.0f;
        if (wi == 3 || wi==W_KAR98) {
            bool eng = vm.boltRot > 0.02f || vm.boltBack > 0.02f;
            g_boltK += ((eng ? 1.0f : 0.0f) - g_boltK) * (1.0f - std::exp(-dt * 14.0f));
            boltEase = sm01(g_boltK);
            if (boltEase > 0.001f) {
                Mat4 Bm = Mat4::translation(Vec3(0.0f, 0.022f, -0.50f + vm.boltBack * 0.10f)) * Mat4::rotationZ(vm.boltRot * 1.25f);
                Vec3 knob = Bm.transformPoint(Vec3(0.090f, -0.050f, 0.022f));
                Vec3 stem = Bm.transformDir(normalize(Vec3(0.082f, -0.040f, 0.020f)));
                ringR = lerp(rs.H, knob, boltEase);
                rsk.a = normalize(lerp(rs.s.a, stem, boltEase));
                rsk.n0 = normalize(lerp(rs.s.n0, normalize(Vec3(0.2f, 0.9f, -0.1f)), boltEase));
            }
        } else g_boltK = 0.0f;
        R.glove = vm.model * handFrame(0, rsk, ringR);
        if (wi == 4) R.pose = handPreset(HP_KATANA);
        else R.pose = handLerp(handPreset(HP_PISTOL), handPreset(HP_TRIGGER), clampf(g_trig, 0.0f, 1.0f));
        if (boltEase > 0.001f) R.pose = handLerp(R.pose, handPreset(HP_BOLT), boltEase);
        // left (support) hand: socket at the rest grip, reload tracks move / rotate it about the grip point
        HandDraw& L = g_hd[1];
        L.on = geo.leftHand;
        if (L.on) {
            const HandSock& ls = leftSock(wi);
            Mat4 Rd = handMat(Vec3(0, 0, 0), hrot) * rigidInv(handMat(Vec3(0, 0, 0), geo.restR));
            HandSock lsk = ls; if (wi == 1 || wi == 9 || wi == W_M1911 || wi == W_P38) lsk.scale *= 1.0f - 0.28f * adsE;
            L.glove = vm.model * Mat4::translation(hp) * Rd * handFrame(1, lsk, Vec3(0, 0, 0));
            float relax = clampf(sp * 0.35f + g_inspK * 0.8f, 0.0f, 1.0f);
            L.pose = leftFingerPose(wi, w, trackOn, relax);
        }
    }
    // ---- commando knife: the same articulated right hand grips the knife handle
    g_knifeHand.on = vm.knifeVis > 0.0f;
    if (g_knifeHand.on) {
        HandSock ks = {Vec3(0, 0, -1), normalize(Vec3(0.74f, 0.62f, 0.0f)), 0.0f, 0.0f, 1.05f, HP_KATANA};
        g_knifeHand.glove = vm.knifeM * handFrame(0, ks, Vec3(0.0f, 0.002f, 0.052f));
        g_knifeHand.pose = handPreset(HP_KATANA);
        g_hd[0].on = false;                      // the gun (and its hands) is lowered out of view while the knife is up
    }

    // ---- grenade throw: the gun hand leaves the gun, takes the grenade (pin pulled), winds back, throws and opens
    g_grenOn = false; g_throwHand.on = false; g_throwHandL.on = false; g_pinOn = false;
    if (throwTimer > 0.0f && !droneDeploy) {
        float u = clampf(1.0f - throwTimer / 0.62f, 0.0f, 1.0f);
        struct K { float u; Vec3 p; };
        static const K ks[] = {{0.0f, Vec3(0.32f, -0.42f, -0.34f)}, {0.20f, Vec3(0.20f, -0.17f, -0.45f)}, {0.50f, Vec3(0.30f, -0.10f, -0.28f)},
                               {0.66f, Vec3(0.08f, -0.06f, -0.75f)}, {1.0f, Vec3(0.14f, -0.30f, -0.60f)}};
        Vec3 ring = ks[4].p;
        for (int i = 0; i < 4; i++) if (u <= ks[i + 1].u) { ring = lerp(ks[i].p, ks[i + 1].p, sm01((u - ks[i].u) / (ks[i + 1].u - ks[i].u))); break; }
        HandSock hs = {Vec3(0, 1, 0), Vec3(-1, 0, 0), 0.0f, -0.45f + 0.9f * sm01((u - 0.5f) / 0.2f), 1.0f, HP_GRENADE};
        g_throwHand.on = true;
        g_throwHand.glove = handFrame(0, hs, ring);
        float rel = sm01((u - 0.62f) / 0.10f);
        g_throwHand.pose = handLerp(handPreset(HP_GRENADE), handPreset(HP_OPEN), rel);
        g_grenOn = u < 0.66f;
        g_grenM = Mat4::translation(ring + Vec3(-0.004f, 0.004f, 0.0f));
        g_hd[0].on = false; g_hd[1].on = false;
        // pin pull: the other hand reaches the pin, pinches it and pulls it away before the wind-up
        g_throwHandL.on = u < 0.62f; g_pinOn = false;
        if (g_throwHandL.on) {
            Vec3 pinP = ks[1].p + Vec3(-0.040f, 0.050f, 0.0f);
            Vec3 from = pinP + Vec3(-0.34f, -0.30f, 0.14f), away = pinP + Vec3(-0.20f, 0.00f, 0.16f);
            Vec3 lp = u < 0.20f ? lerp(from, pinP, sm01(u / 0.20f)) : (u < 0.40f ? lerp(pinP, away, sm01((u - 0.20f) / 0.20f)) : lerp(away, away + Vec3(-0.10f, -0.40f, 0.10f), sm01((u - 0.40f) / 0.22f)));
            HandSock ls = {Vec3(0, 1, 0), Vec3(1, 0, 0), 0.25f, 0.0f, 1.0f, HP_PINCH};
            g_throwHandL.glove = handFrame(1, ls, lp);
            g_throwHandL.pose = handLerp(handPreset(HP_OPEN), handPreset(HP_PINCH), sm01((u - 0.10f) / 0.10f));
            if (u > 0.42f) g_throwHandL.pose = handLerp(handPreset(HP_PINCH), handPreset(HP_OPEN), sm01((u - 0.42f) / 0.08f));
            if (u > 0.18f && u < 0.46f) { g_pinOn = true; g_pinM = Mat4::translation(lp + Vec3(0.012f, 0.0f, 0.0f)); }
        }
    }
    // Recon device: an open supporting palm lifts and releases the quadcopter.
    // It never borrows the frag's pin or clenched throwing hand.
    g_droneOn=false;
    if(droneHeld||droneDeploy) {
        float age=droneHeld?0:PVP_DRONE_LAUNCH_SECONDS-pvpDroneLaunchT;
        float lift=sm01(age/.34f),withdraw=sm01((age-.36f)/.44f);
        Vec3 palm=lerp(Vec3(-.18f,-.24f,-.47f),Vec3(-.10f,-.13f,-.68f),lift);
        palm+=Vec3(-.14f,-.40f,.18f)*withdraw;
        if(droneHeld)palm.y+=std::sin(gameTime*4.f)*.002f;
        HandSock support={Vec3(-1,0,0),Vec3(0,1,0),0,.08f,1.0f,HP_CUP};
        g_throwHandL.on=true;g_throwHandL.glove=handFrame(1,support,palm);
        g_throwHandL.pose=handLerp(handPreset(HP_CUP),handPreset(HP_OPEN),sm01((age-.12f)/.20f));
        g_hd[1].on=false;g_throwHand.on=false;g_grenOn=g_pinOn=false;
        g_droneOn=droneHeld||age<.30f;
        g_droneM=Mat4::translation(palm+Vec3(0,.066f,-.035f))*Mat4::rotationX(-.04f)*Mat4::scaling(Vec3(.64f));
    }
    // Finger contact changes blend independently of the wrist anchor, so ADS
    // remains exact while fingers settle naturally around a new grip or magazine.
    { static HandPose last[2]={handPreset(HP_RELAXED),handPreset(HP_RELAXED)};
      HandDraw* draw[2]={g_throwHand.on?&g_throwHand:g_knifeHand.on?&g_knifeHand:&g_hd[0],g_throwHandL.on?&g_throwHandL:&g_hd[1]};
      float blend=1-std::exp(-32.f*dt);
      for(int i=0;i<2;i++)if(draw[i]->on) {last[i]=handLerp(last[i],draw[i]->pose,blend);draw[i]->pose=last[i];}
    }
    {   // (kept for the headless tests: grip-point frames of the two hands, rigid with the gun / the reload tracks)
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        vm.handM = vm.model * Mat4::translation(hp) * handMat(Vec3(0, 0, 0), hrot);
        vm.handMR = vm.model * Mat4::translation(rightSock(wi).H);
        vm.sleeveM = g_hd[1].sleeve; vm.sleeveMR = g_hd[0].sleeve;
    }
    if (meleeTimer <= 0.0f) vm.katanaStrike = 0.0f;

    // ---- magazine
    vm.drawMag = false; vm.drawRounds = false;
    if (geo.hasMag) {
        int mode = magMode(wi, w);
        Mat4 seatG = Mat4::translation(geo.seat) * Mat4::rotationX(geo.seatTilt);
        Mat4 Hgrab = handMat(geo.grabP, geo.grabR);
        Mat4 L = geo.roundsMag ? Mat4() : rigidInv(Hgrab) * seatG;
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        if (mode == MM_SEATED) { vm.magM = vm.model * seatG; vm.drawMag = true; }
        else if (mode == MM_HAND) { vm.magM = vm.model * handMat(hp, hrot) * L; vm.drawMag = true; }
        vm.drawRounds = vm.drawMag && geo.roundsMag;
        if (vm.drawMag) {
            Vec3 np = Vec3(vm.magM.m[12], vm.magM.m[13], vm.magM.m[14]);
            vm.magVelV = dt > 1e-4f ? (np - vm.magPosV) * (1.0f / dt) : Vec3(0, 0, 0);
            vm.magPosV = np;
        }
    }

    vm.muzzleV = vm.model.transformPoint(armoryMuzzle(appearance));
    vm.ejectV = vm.model.transformPoint(geo.eject);
    vm.poseValid = true;

    updateDroppedMags(dtIn);

    if (vm.tailT > 0.0f) {
        vm.tailT -= dtIn;
        if (vm.tailT <= 0.0f) { vm.tailT = 0; audio.play(SND_RIFLE_TAIL, 0.30f, 0.0f, wi == 3 ? 0.85f : 1.0f); }
    }
}

// ---------------------------------------------------------------- draw
void Game::drawViewmodel(const Mat4& proj) {
    if (!vm.extrasBuilt) buildViewmodelExtras();
    if (!vm.poseValid) updateViewmodel(0.0f);
    const int wi = curWeapon;
    const armory::WeaponConfig appearance=armoryAppearance(weapons[wi],wi);
    const WeaponDef& def = WEAPONS[wi];
    const Geo& geo = geoFor(wi);
    // debug orbit view (MW4_VMVIEW): everything is re-posed around the gun's middle
    Mat4 DV;
    if (vm.dbgView) {
        Vec3 piv = vm.model.transformPoint(Vec3(0.0f, -0.05f, geo.muzzle.z * 0.5f));
        static const char* pv = getenv("MW4_VMPIV");      // debug: orbit around the right grip ('r') or the support hand ('l') instead of the gun middle
        if (pv && *pv == 'r') piv = vm.model.transformPoint(rightSock(wi).H);
        else if (pv && *pv == 'l') piv = Vec3(g_hd[1].glove.m[12], g_hd[1].glove.m[13], g_hd[1].glove.m[14]);
        DV = Mat4::translation(Vec3(0.0f, 0.0f, -vm.dbgViewDist)) * Mat4::rotationY(vm.dbgViewAng) * Mat4::translation(-piv);
    }
    const Mat4 model = DV * vm.model;
    const Mat4 handM = DV * vm.handM, sleeveM = DV * vm.sleeveM, magM = DV * vm.magM;

    glClear(GL_DEPTH_BUFFER_BIT);
    if (scopeFade > 0.5f) return;                      // full-screen scope: no gun model
    (void)proj;
    Mat4 vmProj = Mat4::perspective(deg2rad(VM_FOV), (float)width / (float)height, 0.02f, 20.0f);
    vmShader.use();
    vmShader.setMat4("uVP", vmProj);
    vmShader.setMat4("uModel", model);
    vmShader.set1i("uTex", 0);
    vmShader.set1i("uNormalMap", 2);
    vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
    vmShader.set1i("uUseTex", 1);
    vmShader.set1i("uUseNormal", 0);
    vmShader.set1f("uRough", 0.4f);
    vmShader.set1i("uTonemap", postEnabled ? 0 : 1);
    vmShader.set1i("uGlass", 0);
    vmShader.set3f("uFlashPos", vm.muzzleV);
    vmShader.set3f("uFlashColor", Vec3(1.0f, 0.62f, 0.24f));
    vmShader.set1f("uFlashIntensity", vmFlash > 0.0f ? clampf(vmFlash / 0.055f, 0.0f, 1.0f) * 0.22f : 0.0f);
    vmShader.set1f("uLightScale", vmLightScale + flashLevel * 0.30f);      // dark maps (night / indoor) dim the gun; the flashlight lights it back up

    Texture* vmTex[VMM_COUNT] = {&texMetal, &texMetal, &texMetal, &texWhite, &texCamo};   // hands/gloves/skin use a flat albedo
    static const int vmMap[VMM_COUNT] = {MAT_METAL, MAT_METAL, MAT_METAL, MAT_WOOD, MAT_WHITE};
    static const float vmRoughBase[VMM_COUNT] = {0.30f, 0.62f, 0.46f, 0.50f, 0.78f};
    float vmRough[VMM_COUNT]; for (int i = 0; i < VMM_COUNT; i++) vmRough[i] = vmRoughBase[i];
    // every gun: own generated materials per slot (METAL / TAN / BLACK), textures generated once per kind and shared
    float slotMetal[VMM_COUNT] = {};
    GLuint gunNormal[VMM_COUNT] = {};
    for(int i=0;i<3;i++) {
        GunMaterial material=gunMaterial(wi,i);
        static Texture shared[3];shared[i].id=material.albedo;
        vmTex[i]=&shared[i];gunNormal[i]=material.normal;vmRough[i]=material.rough;slotMetal[i]=material.metal;
    }
    GunMaterial actionMaterial=gunMaterial(wi,0,true);
    GLuint pistolSlideTex=actionMaterial.albedo,pistolSlideN=actionMaterial.normal;
    float pistolSlideRough=actionMaterial.rough,pistolSlideMetal=actionMaterial.metal;
    GLuint pistolMagTex = vmTex[VMM_BLACK]->id, pistolMagN = gunNormal[VMM_BLACK]; float pistolMagRough = vmRough[VMM_BLACK];
    vmShader.set1f("uMetal", 0.0f);
    const Mesh* meshes = vmGun[wi];
    Texture camoTex; camoTex.id = isWorldWarWeapon(wi)?0:camoTextureId(appearance.skin);
    if (camoTex.id) for (int i = 0; i < 3; i++) vmTex[i] = &camoTex;
    const Vec3 gunTint(1, 1, 1);   // guns never change colour (upgrades included)
    static const bool hideGun = getenv("MW4_VMHIDE") && strstr(getenv("MW4_VMHIDE"), "gun");      // debug: gloves only
    for (int i = 0; i < VMM_COUNT; i++) {
        if (!meshes[i].indexCount || (hideGun && i < 3)) continue;
        if(i<3){drawArmoryWeaponPart(*this,vmShader,model,appearance,i);continue;}
        vmShader.set3f("uBaseColor", i < 3 ? gunTint : Vec3(1, 1, 1));       // metal/wood parts only, hands and sleeves keep their colour
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, vmTex[i]->id);
        glActiveTexture(GL_TEXTURE2);
        GLuint nid = gunNormal[i] ? gunNormal[i] : matMaps[vmMap[i]].normal.id;
        glBindTexture(GL_TEXTURE_2D, nid);
        vmShader.set1i("uUseNormal", nid ? 1 : 0);
        vmShader.set1f("uRough", vmRough[i]);
        vmShader.set1f("uMetal", slotMetal[i]);
        meshes[i].draw();
    }

    bool gunMeshOk = false;
    for (int i = 0; i < VMM_COUNT; i++) if (meshes[i].indexCount) gunMeshOk = true;
    auto drawPart = [&](const Mesh& mesh, const Mat4& m, GLuint tex, float rough, GLuint nrm = 0) {
        if (!mesh.indexCount) return;
        if(&mesh==&vmExtra[wi]){drawArmoryWeaponPart(*this,vmShader,m,appearance,4);return;}
        if(&mesh==&vmMag[wi]){drawArmoryWeaponPart(*this,vmShader,m,appearance,3);return;}
        if(&mesh==&vmBastionCover){drawArmoryWeaponPart(*this,vmShader,m,appearance,5);return;}
        vmShader.setMat4("uModel", m);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, nrm ? nrm : matMaps[MAT_METAL].normal.id);
        vmShader.set1i("uUseNormal", nrm ? 1 : 0);
        vmShader.set1f("uRough", rough);
        mesh.draw();
    };

    vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
    if (gunMeshOk) {          // articulated hands (skinned glove + forearm sleeve = 2 draws each)
        vmShader.set1f("uMetal",0.0f);
        g_viewHands.build();
        auto drawHand = [&](int side, const HandDraw& h) {
            if (!h.on) return;
            { static const char* hv2 = getenv("MW4_VMHIDE"); if (hv2 && ((side == 1 && strstr(hv2, "left")) || (side == 0 && strstr(hv2, "right")))) return; }     // debug: hide one hand
            g_viewHands.pose(side, h.pose);
            drawPart(g_viewHands.glove(side), DV * h.glove, viewHandGloveTex(), 0.55f);
            static const char* hv = getenv("MW4_VMHIDE");          // debug: MW4_VMHIDE=sleeve hides the forearms so the gloves can be judged
            if (!(hv && strstr(hv, "sleeve"))) { g_viewHands.poseArm(side,h.glove);vmShader.set3f("uBaseColor",worldWarOn()?(worldWarTeam()==1?Vec3(.16f,.21f,.18f):Vec3(.28f,.25f,.14f)):Vec3(1));drawPart(g_viewHands.sleeve(side), DV, worldWarOn()?texWhite.id:texCamo.id, 0.78f);vmShader.set3f("uBaseColor",Vec3(1)); }
        };
        drawHand(0, g_hd[0]);
        drawHand(1, g_hd[1]);
        if (g_throwHand.on) drawHand(0, g_throwHand);
        if (g_throwHandL.on) drawHand(1, g_throwHandL);
        if (g_knifeHand.on) drawHand(0, g_knifeHand);
        if (g_pinOn) {
            static Mesh pm;
            if (!pm.indexCount) {
                MeshBuilder pb;
                // pull ring (a loop of short capsules, 16 segments) + the cotter pin it hangs off (two parallel shafts and a bent tip)
                const Vec3 mc(0.62f, 0.62f, 0.66f);
                const float rr = 0.0135f, th = 0.0017f;
                for (int i = 0; i < 16; i++) {
                    float a0 = i * (2.0f * PI / 16.0f), a1 = (i + 1) * (2.0f * PI / 16.0f);
                    pb.addCapsule(Vec3(std::cos(a0) * rr, std::sin(a0) * rr, 0.0f), Vec3(std::cos(a1) * rr, std::sin(a1) * rr, 0.0f), th, 6, mc);
                }
                pb.addCapsule(Vec3(-rr, 0.0015f, 0.0f), Vec3(-rr - 0.040f, 0.0015f, 0.0f), 0.0015f, 6, mc);
                pb.addCapsule(Vec3(-rr, -0.0015f, 0.0f), Vec3(-rr - 0.036f, -0.0015f, 0.0f), 0.0015f, 6, mc);
                pb.addCapsule(Vec3(-rr - 0.036f, -0.0015f, 0.0f), Vec3(-rr - 0.046f, -0.0075f, 0.0f), 0.0013f, 6, mc);
                pm = pb.build();
            }
            drawPart(pm, DV * g_pinM, texWhite.id, 0.35f);
        }
        if (g_grenOn) {
            static Mesh gm;
            if (!gm.indexCount) {
                MeshBuilder gb;
                gb.addSphere(Vec3(0, 0, 0), Vec3(0.030f, 0.040f, 0.030f), Vec3(0.20f, 0.26f, 0.15f), 14, 9);
                gb.addCylinder(Vec3(0, 0.036f, 0), 0.010f, 0.016f, 10, Vec3(0.30f, 0.30f, 0.30f));
                gb.addBox(Vec3(0.030f, 0.012f, 0), Vec3(0.006f, 0.060f, 0.014f), Vec3(0.35f, 0.33f, 0.25f));
                gm = gb.build();
            }
            if(grenadeType==GT_AIR){static Mesh marker;if(!marker.indexCount){MeshBuilder b;buildAirMarker(b);marker=b.build();}drawPart(marker,DV*g_grenM,texWhite.id,.55f);}
            else drawPart(gm, DV * g_grenM, texWhite.id, 0.45f);
        }
    }
    if(g_droneOn) {
        pvpDrawDroneModel(vmShader,DV*g_droneM,gameTime*(pvpDroneLaunchT>0?136.f:17.f),1.15f);
        vmShader.set1i("uUseTex",1);
    }
    vmShader.set3f("uBaseColor", gunTint);
    vmShader.set1f("uMetal", isWorldWarWeapon(wi)?slotMetal[VMM_BLACK]:0.0f);
    if (vm.drawMag) drawPart(vmMag[wi], magM, pistolMagTex, pistolMagRough, pistolMagN);
    vmShader.set1f("uMetal",0.0f);

    // ---- commando knife (V melee): drawn with the same slot materials while the gun is lowered away
    if (vm.knifeVis > 0.0f) {
        vmShader.set3f("uBaseColor", 1, 1, 1);
        for (int i = 0; i < VMM_COUNT; i++) {
            if (!vmKnife[i].indexCount) continue;
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, i < 3 ? texMetal.id : vmTex[i]->id);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, matMaps[vmMap[i]].normal.id);
            vmShader.set1i("uUseNormal", matMaps[vmMap[i]].normal.id ? 1 : 0);
            vmShader.set1f("uRough", vmRoughBase[i]);
            vmShader.setMat4("uModel", DV * vm.knifeM);
            vmKnife[i].draw();
        }
    }

    vmShader.set3f("uBaseColor", gunTint);

    // ---- moving weapon parts
    float dtf = clampf(frameTime, 0.0f, 0.05f);
    if(isWorldWarWeapon(wi)) {
        vmShader.set1f("uMetal",pistolSlideMetal);
        Mat4 action=model*Mat4::translation(Vec3(0,0,vm.slideBack));
        if(wi==W_KAR98)action=model*Mat4::translation(Vec3(0,0,vm.boltBack*.10f))*Mat4::translation(Vec3(0,.03f,-.49f))*Mat4::rotationZ(vm.boltRot*1.25f)*Mat4::translation(Vec3(0,-.03f,.49f));
        drawPart(vmExtra[wi],action,pistolSlideTex,pistolSlideRough,pistolSlideN);
    } else if (isSignatureWeapon(wi)) {
        vmShader.set1f("uMetal",pistolSlideMetal);
        drawPart(vmExtra[wi],model*Mat4::translation(Vec3(0,0,vm.slideBack)),pistolSlideTex,pistolSlideRough,pistolSlideN);
        if(wi==W_BASTION) drawPart(vmBastionCover,model*Mat4::translation(Vec3(0,.062f,-.47f))*Mat4::rotationX(-vm.boltRot*1.25f),pistolSlideTex,.50f,pistolSlideN);
    } else if (wi == 0) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[0], model * Mat4::translation(Vec3(0, 0, vm.slideBack)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (geo.slideTravel > 0.0f) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[wi], model * Mat4::translation(Vec3(0, 0, vm.slideBack)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == 5) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[5], model * Mat4::translation(Vec3(0, 0, -0.62f + vm.pumpBack * 0.14f)), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == 6) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[6], model * Mat4::translation(Vec3(0, 0.004f, -0.52f)) * Mat4::rotationX(-vm.boltRot * 0.55f), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == 2) {
        static float spin = 0.0f, spinSpeed = 0.0f;
        bool firing = mouseDown[0] && weapons[2].mag > 0 && !weapons[2].reloading && state == ST_PLAY;
        float target = firing ? 62.0f : 0.0f;
        spinSpeed += (target - spinSpeed) * std::min(1.0f, dtf * (target > spinSpeed ? 3.5f : 1.1f));
        spin += spinSpeed * dtf;
        vmShader.set1f("uMetal", pistolSlideMetal);
        drawPart(vmExtra[2], model * Mat4::translation(Vec3(0, 0, -0.70f)) * Mat4::rotationZ(spin), pistolSlideTex, pistolSlideRough, pistolSlideN);
    } else if (wi == 3) {
        vmShader.set1f("uMetal", pistolSlideMetal);
        Mat4 bm = model * Mat4::translation(Vec3(0.0f, 0.022f, -0.50f + vm.boltBack * 0.10f)) * Mat4::rotationZ(vm.boltRot * 1.25f);
        drawPart(vmExtra[3], bm, pistolSlideTex, pistolSlideRough, pistolSlideN);
    }
    vmShader.set1f("uMetal", 0.0f);
    const Mesh& opticGlass = isSignatureWeapon(wi) ? vmSignatureGlass[wi-W_SPECTRE] : (wi == 0 ? vmM4Glass : vmExtra[7]);
    if ((wi == 0 || wi == 7 || isSignatureWeapon(wi)) && opticGlass.indexCount && armory::resolve(appearance).optic==weaponStockOptic(wi)) {
        // Blend the glass over the already-rendered world and weapon without hiding geometry behind it.
        GLboolean wasBlend = glIsEnabled(GL_BLEND), wasCull = glIsEnabled(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        vmShader.set1i("uGlass", 1);
        // MP7's glass is stored in vmExtra[7], so bypass the opaque action dispatch.
        vmShader.setMat4("uModel",model);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texWhite.id);opticGlass.draw();
        vmShader.set1i("uGlass", 0);
        glDepthMask(GL_TRUE);
        if (wasCull) glEnable(GL_CULL_FACE);
        if (!wasBlend) glDisable(GL_BLEND);
    }
    (void)def;
}


// ====================================================================================================
//  Aim down sights: progress, scope state, FOV, breathing sway, overlay
// ====================================================================================================

float Game::adsDuration(int w) const {
    return weaponAdsDuration(weapons[w],w);
}

float Game::adsDurationBase(int w) const {
    switch (w) {
        case 1: return 0.18f;     // pistol
        case 2: return 0.28f;     // minigun
        case 3: return 0.28f;     // sniper
        case 5: return 0.26f;     // shotgun
        case 6: return 0.30f;     // launcher
        case 7: return 0.17f;     // SMG
        case W_SPECTRE: return .20f; case W_BASTION: return .32f; case W_THUNDER: return .25f; case W_SANDSTORM: return .35f;
        case 9: return 0.14f;     // hand cannon: quick to raise
        default: return 0.22f;
    }
}

float Game::sensScale() const {
    float r = std::tan(deg2rad(fovNow) * 0.5f) / std::tan(deg2rad(vm.fovBase) * 0.5f);
    return clampf(r, 0.05f, 1.5f);
}

// called from updateWeapons after `aiming` has been decided (aiming keeps its old meaning: RMB held and allowed)
void Game::updateAds(float dt) {
    const WeaponDef def = armoryWeaponDef(weapons[curWeapon],curWeapon);
    WeaponState& w = weapons[curWeapon];
    if (vm.rechamberT > 0.0f) vm.rechamberT = std::max(0.0f, vm.rechamberT - dt);

    // progress runs on a fixed time (0.18-0.28 s); pose, FOV and crosshair all read the same eased value
    float target = aiming ? 1.0f : 0.0f;
    if (aiming && def.optic == 2 && vm.rechamberT > 0.0f) target = 0.45f;     // bolt cycle: scope view drops, then re-enters
    float step = dt / adsDuration(curWeapon);
    if (adsT < target) adsT = std::min(target, adsT + step);
    else adsT = std::max(target, adsT - step * 1.25f);
    bool dbg = vm.dbgAds >= 0.0f && (def.kind == 0 || def.kind == 2);
    if (dbg) { adsT = vm.dbgAds; aiming = adsT > 0.001f; }
    float adsE = adsCurve(adsT);

    // scope view (sniper): enters at ~78 % of the transition, leaves below 60 %
    bool was = vm.scoped;
    const int optic = opticNow();
    int style = def.kind == 0 && optic == OPT_SCOPE ? 2 : 0;   // only the M24 scope is a full-screen overlay; the M4 ACOG is a mounted 3x optic
    vm.scoped = style > 0 && aiming && !w.reloading && w.switchTimer <= 0.0f &&
                vm.rechamberT <= 0.0f && adsE >= (was ? 0.60f : 0.78f);
    if (vm.scoped) vm.scopeStyle = style;
    float tgt = vm.scoped ? 1.0f : 0.0f;
    if (dbg) scopeFade = tgt;
    else if (scopeFade < tgt) scopeFade = std::min(tgt, scopeFade + dt / 0.07f);
    else scopeFade = std::max(tgt, scopeFade - dt / 0.10f);
    if (adsT <= 0.001f && !aiming) vm.zoomStep = 0;

    // FOV: hip value keeps the sprint kick, zoom value is per weapon (8x step on the sniper)
    float baseT = g_set.fov + (player.sprinting ? 4.0f * g_set.fxScale : 0.0f);   // C13: FOV kick scales with the camera effects slider   // hip FOV from the settings
    float zt = def.adsFov;
    if (def.kind == 0 && optic == OPT_ACOG && curWeapon == 0) zt = rad2deg(2.0f * std::atan(std::tan(deg2rad(g_set.fov)*.5f) / 3.0f)); // true 3x angular magnification (mounted optic)
    else if (def.kind == 0 && optic == OPT_ACOG) zt = 34.0f;
    if (def.optic == 2 && vm.zoomStep) zt *= 0.5f;
    if (dbg) { vm.fovBase = 80.0f; vm.zoomFov = zt; }
    else {
        vm.fovBase += (baseT - vm.fovBase) * std::min(1.0f, dt * 9.0f);
        vm.zoomFov += (zt - vm.zoomFov) * std::min(1.0f, dt * (style > 0 ? 14.0f : 30.0f));
    }

    // breathing sway of the aim through the scope (applied to the real view, so the reticle stays honest); Shift holds breath
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    bool hold = vm.scoped && style == 2 && actDown(ACT_SPRINT) && vm.breath > 0.0f && vm.breathLock <= 0.0f;
    if (hold) {
        vm.breath -= dt / 4.0f;
        if (vm.breath <= 0.0f) { vm.breath = 0.0f; vm.breathLock = 2.0f; hold = false; }
    } else {
        if (vm.breathLock > 0.0f) vm.breathLock = std::max(0.0f, vm.breathLock - dt);
        vm.breath = std::min(1.0f, vm.breath + dt / 6.0f);
    }
    vm.breathK += ((hold ? 0.10f : 1.0f) - vm.breathK) * std::min(1.0f, dt * 6.0f);
    float amp = dbg ? 0.0f : 0.0030f * (player.crouched ? 0.55f : 1.0f) * vm.breathK * scopeFade * (vm.scopeStyle == 2 ? 1.0f : 0.35f) * (1.0f + std::min(hspeed, 6.0f) * 0.25f);
    float t = gameTime;
    float sx = amp * (0.7f * std::sin(t * 1.7f) + 0.5f * std::sin(t * 0.83f + 1.3f));
    float sy = amp * (0.9f * std::sin(t * 1.25f + 0.4f) + 0.2f * std::sin(t * 2.9f));
    player.yaw += sx - vm.swayPX;
    player.pitch += sy - vm.swayPY;
    vm.swayPX = sx; vm.swayPY = sy;
}

// mask texture helper: value goes to the red channel (the HUD shader reads alpha from .r)
static unsigned makeMaskTex(int N, float (*fn)(float nx, float ny)) {
    std::vector<unsigned char> d((size_t)N * N * 4);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        float v = clampf(fn((x + 0.5f) / N * 2 - 1, (y + 0.5f) / N * 2 - 1), 0.0f, 1.0f);
        size_t i = ((size_t)y * N + x) * 4;
        d[i] = d[i + 1] = d[i + 2] = (unsigned char)(v * 255.0f);
        d[i + 3] = 255;
    }
    return createTextureRGBA(N, N, d.data(), false, false);
}

void Game::drawAdsOverlay() {
    float W = (float)width, H = (float)height, cx = W * 0.5f, cy = H * 0.5f;
    float adsE = adsCurve(adsT);

    // mild peripheral darkening that grows with the transition (not on top of a lens, which has its own surround)
    if (adsE > 0.01f) {
        hud.setTexture(texVignette.id);
        hud.rectTex(0, 0, W, H, 0, 0, 1, 1, Vec4(0.01f, 0.015f, 0.02f, adsE * 0.24f * (1.0f - scopeFade)));
    }
    if (!vm.dotTex) {
        vm.dotTex = makeMaskTex(64, [](float nx, float ny) {
            float r = std::sqrt(nx * nx + ny * ny);
            float core = 1.0f - smoothstepf(0.10f, 0.16f, r);
            float glow = std::exp(-(r * r) / (0.20f * 0.20f)) * 0.55f;
            return std::max(core, glow) * (1.0f - smoothstepf(0.85f, 1.0f, r));
        });
    }
    // red-dot optic on the MP7: lit dot at the exact view centre (the sight axis is on the view axis)
    if (WEAPONS[curWeapon].kind == 0 && opticNow() == OPT_REDDOT && adsE > 0.5f && scopeFade < 0.01f) {
        float a = adsCurve((adsE - 0.5f) / 0.4f);
        hud.setTexture(vm.dotTex);
        hud.rectTex(cx - 9, cy - 9, 18, 18, 0, 0, 1, 1, Vec4(1.0f, 0.18f, 0.12f, 0.95f * a));
    }
    // The M4 reticle sits inside its physical ocular; the receiver and optic remain visible.
    if (opticNow()==OPT_ACOG && adsE > .90f && scopeFade < .01f) {
        float alpha=adsCurve((adsE-.90f)/.10f), r=H*.010f;
        Vec4 red(1,.13f,.08f,alpha*.95f), ink(.025f,.025f,.025f,alpha*.8f);
        hud.line(cx,cy,cx-r,cy+r,1.7f,red);
        hud.line(cx,cy,cx+r,cy+r,1.7f,red);
        for(int i=0;i<3;i++) {
            float y=cy+r*(2.0f+i*1.3f), half=r*(.75f-i*.17f);
            hud.line(cx-half,y,cx+half,y,1.1f,ink);
        }
        hud.line(cx,cy+r*1.8f,cx,cy+r*5.0f,1.1f,ink);
    }
    if (scopeFade <= 0.001f) return;
    float f = scopeFade;

    // ---------------- M24: full-screen sniper scope
    float R = H * 0.49f;                               // lens circle fitted to the screen height
    if (!vm.scopeTex) {
        vm.scopeTex = makeMaskTex(1024, [](float nx, float ny) {
            float r = std::sqrt(nx * nx + ny * ny);
            float edge = smoothstepf(0.992f, 0.998f, r);                     // hard lens edge
            float v = smoothstepf(0.60f, 0.99f, r);
            float inner = v * v * 0.60f;                                      // lens vignette / edge darkening
            return inner + (1.0f - inner) * edge;
        });
    }
    Vec4 blk(0, 0, 0, f);
    hud.rect(0, 0, cx - R, H, blk);
    hud.rect(cx + R, 0, W - cx - R, H, blk);
    hud.rect(cx - R, 0, 2 * R, cy - R, blk);
    hud.rect(cx - R, cy + R, 2 * R, H - cy - R, blk);
    hud.setTexture(vm.scopeTex);
    hud.rectTex(cx - R, cy - R, 2 * R, 2 * R, 0, 0, 1, 1, blk);

    // reticle: thin crosshair near the centre, thick outer bars, mil dots
    Vec4 ink(0.02f, 0.02f, 0.02f, 0.93f * f);
    float thin = 1.3f, thick = 5.0f, innerR = 0.30f * R, gap = 3.0f, outerR = R * 0.985f;
    hud.rect(cx - outerR, cy - thick * 0.5f, outerR - innerR, thick, ink);           // thick outer bars
    hud.rect(cx + innerR, cy - thick * 0.5f, outerR - innerR, thick, ink);
    hud.rect(cx - thick * 0.5f, cy - outerR, thick, outerR - innerR, ink);
    hud.rect(cx - thick * 0.5f, cy + innerR, thick, outerR - innerR, ink);
    hud.rect(cx - innerR, cy - thin * 0.5f, innerR - gap, thin, ink);                // thin inner lines with a centre gap
    hud.rect(cx + gap, cy - thin * 0.5f, innerR - gap, thin, ink);
    hud.rect(cx - thin * 0.5f, cy - innerR, thin, innerR - gap, ink);
    hud.rect(cx - thin * 0.5f, cy + gap, thin, innerR - gap, ink);
    for (int i = 1; i <= 5; i++) {                                                   // mil-dot ticks on the thin part
        float o = i * 0.05f * R;
        if (o > innerR - 4) break;
        hud.rect(cx - 1.7f + o, cy - 1.7f, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f - o, cy - 1.7f, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f, cy - 1.7f + o, 3.4f, 3.4f, ink);
        hud.rect(cx - 1.7f, cy - 1.7f - o, 3.4f, 3.4f, ink);
    }
    // zoom step + breath reserve
    float ratio = std::tan(deg2rad(80.0f) * 0.5f) / std::tan(deg2rad(vm.zoomFov) * 0.5f);
    char zb[16];
    snprintf(zb, sizeof(zb), "%dX", (int)(ratio + 0.5f));
    hud.text(fontSmall, cx - R * 0.72f, cy + R * 0.40f, 0.50f, Vec4(0.85f, 0.88f, 0.85f, 0.75f * f), zb);
    if (vm.breath < 0.999f) {
        hud.rect(cx - 60, cy + R * 0.80f, 120, 3, Vec4(0, 0, 0, 0.5f * f));
        hud.rect(cx - 60, cy + R * 0.80f, 120 * vm.breath, 3, Vec4(0.85f, 0.88f, 0.85f, 0.8f * f));
    }
}


// ====================================================================================================
//  Attachments (plan 1.3): B cycles the optic, N the suppressor, H the foregrip. The state lives in WeaponState
//  (optic / suppressor / grip); everything else is derived from it (weapon_logic.cpp has the rules).
// ====================================================================================================
int Game::opticNow() const {
    return weaponOpticOf(curWeapon, weapons[curWeapon].optic);
}

void Game::cycleOptic() {
    if (pvpEvolutionOn()) return;
    WeaponState& w = weapons[curWeapon];
    const WeaponDef& def = WEAPONS[curWeapon];
    if (state != ST_PLAY || def.kind != 0 || w.reloading || w.switchTimer > 0.0f) return;
    if (curWeapon == 3 || curWeapon == W_SANDSTORM) {          // the sniper keeps its scope: B steps the magnification (4x / 8x), like the wheel
        vm.zoomStep ^= 1;
        float z=def.adsFov*(vm.zoomStep?.5f:1.0f);
        int zoom=(int)(std::tan(deg2rad(g_set.fov)*.5f)/std::tan(deg2rad(z)*.5f)+.5f);
        addFeed("SCOPE: "+std::to_string(zoom)+"X", Vec3(0.75f, 0.9f, 1.0f));
        return;
    }
    if (!weaponOpticMask(curWeapon)) { addFeed("NO OPTIC RAIL ON THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    if(w.armoryConfigured){addFeed("EDIT BUILD IN ARMORY / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    int nx = weaponNextOptic(curWeapon, opticNow());
    w.optic = nx;
    static const char* N[OPT_COUNT] = {"IRON SIGHTS", "RED DOT", "ACOG 2.4X", "SCOPE"};
    addFeed(std::string("OPTIC: ") + N[nx], Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 1.6f);
}

void Game::toggleSuppressor() {
    if (pvpEvolutionOn()) return;
    if(weapons[curWeapon].armoryConfigured){addFeed("EDIT BUILD IN ARMORY / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    if(gameMode==MODE_EXTRACTION) {addFeed("FIELD LOADOUT / ATTACHMENTS LOCKED",{.8f,.75f,.5f});return;}
    if(curWeapon==W_SPECTRE) { addFeed("INTEGRAL SUPPRESSOR - ALWAYS QUIET",Vec3(.75f,.9f,1)); return; }
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY || WEAPONS[curWeapon].kind != 0 || w.reloading || w.switchTimer > 0.0f) return;
    if (!weaponCanSuppress(curWeapon)) { addFeed("NO SUPPRESSOR FOR THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    w.suppressor = !w.suppressor;
    addFeed(w.suppressor ? "SUPPRESSOR ON  (-8% DAMAGE, QUIET)" : "SUPPRESSOR OFF", Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 0.8f);
}

void Game::toggleGrip() {
    if (pvpEvolutionOn()) return;
    if(weapons[curWeapon].armoryConfigured){addFeed("EDIT BUILD IN ARMORY / APPLIES NEXT SPAWN",{.9f,.75f,.45f});return;}
    if(gameMode==MODE_EXTRACTION) {addFeed("FIELD LOADOUT / ATTACHMENTS LOCKED",{.8f,.75f,.5f});return;}
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY || WEAPONS[curWeapon].kind != 0 || w.reloading || w.switchTimer > 0.0f) return;
    if (!weaponCanGrip(curWeapon)) { addFeed("NO FOREGRIP FOR THIS WEAPON", Vec3(0.9f, 0.7f, 0.4f)); return; }
    w.grip = !w.grip;
    addFeed(w.grip ? "FOREGRIP ON  (-20% RECOIL, SLOWER ADS)" : "FOREGRIP OFF", Vec3(0.75f, 0.9f, 1.0f));
    audio.play(SND_EQUIP, 0.30f, 0.0f, 1.1f);
}

// small rail sights + a suppressor can, built once from the same gun models the viewmodel uses (mount points are measured on the meshes)
void Game::buildAttachmentMeshes() {
    if (vm.attBuilt) return;
    vm.attBuilt = true;
    const Vec3 dark(.16f,.18f,.20f), metal(.32f,.35f,.38f);
    for(int optic=0;optic<2;optic++) {
        MeshBuilder b,housing;
        b.addRoundedBox({0,.010f,0},{.036f,.020f,optic?.10f:.065f},.004f,dark,3);
        const float r=optic?.030f:.025f,z0=optic?-.083f:-.040f,z1=optic?.060f:.032f;
        // Open annular housing: the centre stays genuinely transparent through ADS.
        housing.addLathe({{r,z0},{r,z1},{r-.005f,z1},{r-.005f,z0},{r,z0}},32,dark,Vec3(),false,.10f);
        for(auto v:housing.vertices){v.pos={v.pos.x,.044f-v.pos.z,v.pos.y};v.normal={v.normal.x,-v.normal.z,v.normal.y};b.vertices.push_back(v);}
        uint32_t base=(uint32_t)b.vertices.size()-(uint32_t)housing.vertices.size();
        for(auto index:housing.indices)b.indices.push_back(base+index);
        b.addRoundedBox({r+.006f,.044f,-.008f},{.016f,.019f,.024f},.004f,metal,3);
        vm.attOptic[optic]=b.build();
    }
    {   // Folding rear iron, used when a baked optical sight is removed.
        MeshBuilder b;
        b.addBox({0,.003f,0},{.034f,.006f,.018f},metal);
        for(int side:{-1,1})b.addBox({side*.011f,.010f,0},{.007f,.016f,.007f},dark);
        vm.attOptic[2]=b.build();
    }
    {   // suppressor can: a capsule from the muzzle forward (-Z)
        MeshBuilder b;
        b.addCapsule(Vec3(0, 0, -0.012f), Vec3(0, 0, -SUPPRESSOR_CAN_LEN + 0.020f), 0.0225f, 14, metal * 0.8f);
        vm.attSupp = b.build();
    }
    for (int w = 0; w < WEAPON_COUNT; w++) {
        vm.attOk[w] = false;
        vm.attMuzzleP[w] = geoFor(w).muzzle;
        vm.attGripP[w]=Vec3(0,-.035f,geoFor(w).gripL.z);
        if (!weaponOpticMask(w) && !weaponCanSuppress(w)) continue;
        vm.attMountP[w] = armoryWeaponSockets(w).optic;
        vm.attOk[w] = true;
    }
    {
        MeshBuilder b;b.addRoundedBox({0,-.045f,0},{.035f,.09f,.04f},.008f,dark,2);
        b.addBox({0,0,0},{.045f,.018f,.06f},metal);vm.attGrip=b.build();
    }
}

void Game::drawAttachments(const Mat4& model) {
    if (!vm.attBuilt) buildAttachmentMeshes();
    const int wi = curWeapon;
    if (WEAPONS[wi].kind != 0 || !vm.attOk[wi]) return;
    const WeaponState& w = weapons[wi];
    auto part = [&](const Mesh& m, const Mat4& mm, float rough) {
        if (!m.indexCount) return;
        vmShader.setMat4("uModel", mm);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texMetal.id);
        vmShader.set1i("uUseNormal", 0);
        vmShader.set1f("uRough", rough);
        vmShader.set3f("uBaseColor", Vec3(1, 1, 1));
        m.draw();
    };
    // optic on the rail: only when it differs from the sight the model already carries, and not while looking through it (it would fill the view)
    int o = opticNow();
    if (o != weaponStockOptic(wi) && (o == OPT_REDDOT || o == OPT_ACOG) && adsT < 0.12f)
        part(vm.attOptic[o == OPT_REDDOT ? 0 : 1], model * Mat4::translation(vm.attMountP[wi]), 0.45f);
    if (w.suppressor && weaponCanSuppress(wi))
        part(vm.attSupp, model * Mat4::translation(vm.attMuzzleP[wi]), 0.40f);
    if(w.grip&&weaponCanGrip(wi))part(vm.attGrip,model*Mat4::translation(vm.attGripP[wi]),.65f);
}
