// First-person weapon handling: reload animation (hand / magazine keyframe tracks driven by the reload phase
// machine in weapon_logic.cpp), critically-damped viewmodel springs (sway, kick, bob, sprint, landing, wall),
// muzzle / ejection port transforms, dropped magazines and the viewmodel draw call.
#include "game.h"
#include "models.h"
#include "weapon_logic.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

namespace {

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

// ------------------------------------------------------------------ per weapon geometry
struct Tune { Vec3 hip, ads; float scale, rotY, rotZ, rotX; };

Tune tuneFor(int w) {
    // ADS positions put the sight line on the view axis: x = 0, y = -(sight height * scale), z = eye relief - sight z * scale
    //   M4  red dot lens centre y 0.130, rear lens z -0.4225        G22 top of front/rear sight y 0.0715, rear sight z -0.150
    //   M134 front blade (0.030, 0.101, -0.58)                      M24 scope axis y 0.125, ocular z -0.325
    Tune t{Vec3(0.345f, -0.30f, -0.63f), Vec3(0.0f, -0.1144f, 0.072f), 0.88f, 0.30f, -0.045f, 0.0f};
    if (w == 1) t = {Vec3(0.27f, -0.26f, -0.47f), Vec3(0.0f, -0.0715f, -0.150f), 1.0f, 0.20f, -0.02f, 0.0f};
    else if (w == 2) t = {Vec3(0.40f, -0.36f, -0.74f), Vec3(-0.0306f, -0.1030f, 0.142f), 1.02f, 0.26f, -0.03f, 0.0f};
    else if (w == 3) t = {Vec3(0.35f, -0.30f, -0.66f), Vec3(0.0f, -0.1150f, 0.139f), 0.92f, 0.30f, -0.04f, 0.0f};
    else if (w == 4) t = {Vec3(0.30f, -0.36f, -0.58f), Vec3(0.30f, -0.36f, -0.58f), 1.0f, 0.55f, 1.55f, 0.55f};
    return t;
}

struct Geo {
    Vec3 gripL;                 // left hand rest (gun space)
    Vec3 muzzle, eject;         // gun space
    bool leftHand, pistolHand, hasMag, roundsMag;
    Vec3 seat; float seatTilt;  // magazine seated transform (gun space)
    Vec3 grabP, grabR;          // left-hand pose that holds the magazine when it is seated
    float reach;                // wall probe length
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
        g[4].gripL = Vec3(0.0f, 0.0f, 0.066f);
        g[4].reach = 0.95f;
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

    if (wi == 0) {
        // ---------------- M4A1: STANAG mag, charging handle on empty
        Vec3 grabP = G.grabP, grabR = G.grabR;
        add(K(RP_MAG_OUT, 0.0f));
        add(K(RP_MAG_OUT, 0.30f).g(-0.02f, -0.04f, 0.02f).gr(0.03f, -0.06f, -0.12f).h(0.01f, -0.07f, -0.74f).hr(-0.75f, 0, 0));
        add(K(RP_MAG_OUT, GRAB_U).g(-0.04f, -0.07f, 0.03f).gr(0.05f, -0.10f, -0.20f).h(grabP).hr(grabR));
        add(K(RP_MAG_OUT, 1.0f).g(-0.05f, -0.09f, 0.04f).gr(0.07f, -0.14f, -0.25f).h(0.0f, -0.345f, -0.60f).hr(grabR));
        add(K(RP_MAG_SWAP, 0.22f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.17f, -0.28f).h(-0.05f, -0.43f, -0.55f).hr(-1.50f, 0.2f, 0));
        add(K(RP_MAG_SWAP, 0.62f).g(-0.06f, -0.11f, 0.05f).gr(0.09f, -0.18f, -0.30f).h(-0.20f, -0.62f, -0.30f).hr(-1.30f, 0.5f, 0.2f));
        add(K(RP_MAG_SWAP, 1.0f).g(-0.055f, -0.10f, 0.045f).gr(0.08f, -0.16f, -0.28f).h(-0.01f, -0.42f, -0.60f).hr(-1.5708f, 0.05f, 0));
        add(K(RP_MAG_IN, 0.55f).g(-0.05f, -0.095f, 0.04f).gr(0.075f, -0.15f, -0.26f).h(0.0f, -0.30f, -0.60f).hr(grabR));
        add(K(RP_MAG_IN, 0.88f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        add(K(RP_MAG_IN, 1.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
        if (empty) {
            add(K(RP_CHARGE, 0.0f).g(-0.05f, -0.09f, 0.045f).gr(0.07f, -0.14f, -0.25f).h(grabP).hr(grabR));
            add(K(RP_CHARGE, 0.40f).g(-0.03f, -0.05f, 0.03f).gr(0.08f, -0.08f, -0.12f).h(0.02f, 0.06f, -0.47f).hr(-0.5f, 0, 0));
            add(K(RP_CHARGE, 0.58f).g(-0.02f, -0.04f, 0.03f).gr(0.08f, -0.06f, -0.08f).h(0.0f, 0.105f, -0.33f).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 0.74f).g(-0.02f, -0.04f, 0.045f).gr(0.09f, -0.06f, -0.08f).h(0.0f, 0.105f, -0.24f).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 0.88f).g(-0.02f, -0.04f, 0.02f).gr(0.06f, -0.06f, -0.08f).h(0.0f, 0.105f, -0.31f).hr(-0.15f, 0, 0));
            add(K(RP_CHARGE, 1.0f).g(-0.015f, -0.03f, 0.015f).gr(0.04f, -0.05f, -0.06f).h(0.0f, 0.075f, -0.42f).hr(-0.25f, 0, 0));
        }
        add(K(RP_RETURN, 0.5f).g(-0.01f, -0.02f, 0.01f).gr(0.02f, -0.03f, -0.04f).h(0.0f, 0.03f, -0.66f).hr(-0.12f, 0, 0));
        add(K(RP_RETURN, 1.0f));
    } else if (wi == 1) {
        // ---------------- G22: support hand pulls the mag from the base of the grip, racks the slide when empty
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
            add(K(RP_CHARGE, 0.45f).g(0.0f, 0.04f, 0.045f).gr(0.20f, -0.06f, -0.22f).h(-0.05f, 0.03f, -0.19f).hr(0.8f, 0, 0).b(1, 0));
            add(K(RP_CHARGE, 0.62f).g(0.0f, 0.04f, 0.05f).gr(0.20f, -0.06f, -0.22f).h(-0.05f, 0.03f, -0.15f).hr(0.8f, 0, 0).b(1.25f, 0));
            add(K(RP_CHARGE, 0.76f).g(0.0f, 0.04f, 0.04f).gr(0.19f, -0.06f, -0.2f).h(-0.05f, 0.03f, -0.19f).hr(0.8f, 0, 0).b(0, 0));
            add(K(RP_CHARGE, 1.0f).g(0.0f, 0.035f, 0.035f).gr(0.15f, -0.05f, -0.15f).h(-0.04f, -0.05f, -0.2f).hr(0.6f, 0, 0).b(0, 0));
        }
        add(K(RP_RETURN, 0.5f).g(0.0f, 0.02f, 0.02f).gr(0.08f, -0.03f, -0.08f).h(G.gripL + Vec3(0.0f, 0.02f, 0.0f)).b(0, 0));
        add(K(RP_RETURN, 1.0f));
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

enum { MM_SEATED = 0, MM_HAND, MM_HIDDEN };

int magMode(int wi, const WeaponState& w) {
    const Geo& g = geoFor(wi);
    int seated = g.roundsMag ? MM_HIDDEN : MM_SEATED;
    if (!w.reloading) return seated;
    const ReloadProfile& p = reloadProfile(wi);
    const ReloadState& r = w.rl;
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

} // namespace

// ====================================================================================================
//  Game methods
// ====================================================================================================

static const float VM_FOV = 80.0f;   // fixed viewmodel FOV: zooming the world must not stretch the gun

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
    for (int w = 0; w < 4; w++) {
        MeshBuilder m;
        buildViewMagazine(m, w);
        vmMag[w] = m.build();
    }
    MeshBuilder g, s;
    buildViewHandPistol(g, s);
    vmHandG22 = g.build();
    vmHandG22Sleeve = s.build();
}

// ---------------------------------------------------------------- reload control
void Game::cancelReload() {
    for (int i = 0; i < WEAPON_COUNT; i++)
        if (weapons[i].reloading || weapons[i].rl.phase != RP_NONE) reloadCancel(weapons[i]);
}

void Game::handleReloadEvents(int ev) {
    if (!ev) return;
    int wi = curWeapon;
    float pitch = 1.0f;
    if (ev & RE_BOLT_OPEN) audio.play(SND_BOLT, 0.55f, 0.0f, 0.95f);
    if (ev & RE_MAG_CLEAR) audio.play(SND_MAG_OUT, wi == 2 ? 0.70f : 0.55f, 0.0f, wi == 2 ? 0.8f : 1.0f);
    if (ev & RE_DROP_MAG) spawnDroppedMag();
    if (ev & RE_COMMIT) {
        if (reloadProfile(wi).magKind == 1) { audio.play(SND_MAG_IN, 0.5f, 0.0f, 1.25f); }
        else audio.play(SND_MAG_IN, wi == 2 ? 0.70f : 0.60f, 0.0f, wi == 2 ? 0.8f : pitch);
    }
    if (ev & RE_CHARGE) {
        if (wi == 1) audio.play(SND_SLIDE, 0.55f);
        else audio.play(SND_BOLT, 0.55f, 0.0f, wi == 3 ? 1.0f : 1.05f);
    }
}

void Game::startReload() {
    WeaponState& w = weapons[curWeapon];
    if (state != ST_PLAY) return;
    if (w.switchTimer > 0.2f || throwTimer > 0.0f || meleeTimer > 0.0f) return;   // hands are busy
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
    if (idx < 0 || idx >= WEAPON_COUNT || idx == curWeapon) return;
    if (weapons[curWeapon].switchTimer > 0.28f) return;
    cancelReload();                     // ammo stays exactly as it was (or as committed)
    curWeapon = idx;
    weapons[curWeapon].switchTimer = 0.42f;      // aiming turns false (switchTimer > 0): ADS and the scope ease out on their own
    vm.tailT = 0;
    audio.play(SND_EQUIP, 0.5f);
}

// ---------------------------------------------------------------- recoil
void Game::vmFire(float strength) {
    float k = 0.55f + 0.45f * strength;
    float adsK = 1.0f - 0.45f * adsT;
    vm.kickZv += 1.9f * k * adsK;
    vm.kickRXv += 1.5f * k * adsK;
    vm.kickRYv += rndRange(-1.0f, 1.0f) * 0.55f * k;
    vm.kickRZv += rndRange(-1.0f, 1.0f) * 0.9f * k;
    if (curWeapon == 0 || curWeapon == 3) vm.tailT = 0.11f;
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
    const WeaponDef& def = WEAPONS[wi];
    WeaponState& w = weapons[wi];
    const Geo& geo = geoFor(wi);
    const Tune tune = tuneFor(wi);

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
    spring(vm.kickZ, vm.kickZv, 0.0f, 22.0f, dt);
    spring(vm.kickRX, vm.kickRXv, 0.0f, 20.0f, dt);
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
    float ampT = moving ? clampf(hspeed / 5.3f, 0.25f, 1.5f) : 0.0f;
    spring(vm.bobAmp, vm.bobAmpV, ampT, 7.0f, dt);
    if (moving) vm.bobPhase += hspeed * dt * 1.45f;

    // ---- sprint blend
    bool sprintNow = player.sprinting && !w.reloading;
    spring(vm.sprint, vm.sprintV, sprintNow ? 1.0f : 0.0f, 9.0f, dt);
    vm.sprint = clampf(vm.sprint, -0.05f, 1.05f);
    float sp = sm01(vm.sprint);

    // ---- wall avoidance: probe along the view direction, pull the gun back / down smoothly
    {
        float target = 0.0f;
        if (!freecam && state == ST_PLAY) {
            float tHit; Vec3 n;
            Vec3 ro = cameraPos(), rd = cameraForward(false);
            if (rayWorld(ro, rd, geo.reach, tHit, n))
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

    pos.x += vm.swayX; pos.y += vm.swayY + vm.landY;
    rotY += vm.swayRY; rotX += vm.swayRX + vm.landYv * -0.004f;
    rotZ += -vm.swayX * 1.2f;

    pos.z += vm.kickZ;
    rotX += vm.kickRX + player.recoilPitch * 0.10f * (1.0f - adsE);
    rotY += vm.kickRY; rotZ += vm.kickRZ;

    pos.y -= 0.16f * sp; pos.z += 0.05f * sp; rotX += 0.42f * sp; rotZ += -0.34f * sp;

    {   // wall pull-back
        float k = vm.wall * (1.0f - 0.5f * adsE);
        pos.z += 0.20f * k; pos.y -= 0.045f * k; pos.x += 0.03f * k;
        rotX += -0.40f * k; rotY += 0.18f * k;
    }

    // ---- reload track
    Pose P = restPose(wi);
    if (w.reloading && def.kind == 0 && w.rl.phase != RP_NONE)
        P = evalTrack(trackFor(wi, w.rl.empty), w.rl, wi);
    pos.x += P.v[GPX]; pos.y += P.v[GPY]; pos.z += P.v[GPZ];
    rotX += P.v[GRX]; rotY += P.v[GRY]; rotZ += P.v[GRZ];

    // ---- equip: rises from below with a roll, tiny overshoot
    float sw = w.switchTimer;
    if (sw > 0.0f) {
        float u = clampf(1.0f - sw / 0.42f, 0.0f, 1.0f);
        float k = 1.0f - easeOutBack(u);
        pos.y -= k * 0.42f; pos.x += k * 0.10f; rotX += k * 0.80f; rotZ += k * 0.35f; rotY -= k * 0.20f;
    }
    if (throwTimer > 0.0f) {
        float u = clampf(1.0f - throwTimer / 0.62f, 0.0f, 1.0f);
        float k = sm01(u / 0.22f) * (1.0f - sm01((u - 0.55f) / 0.45f));
        pos.y -= k * 0.26f; rotZ += k * 0.5f; rotX += k * 0.15f;
    }
    if (meleeTimer > 0.0f) {
        float k = 1.0f - meleeTimer / 0.5f;
        float s = std::sin(clampf(k, 0.0f, 1.0f) * PI);
        pos.x -= s * 0.18f; pos.y += s * 0.04f; rotZ += s * 1.15f; rotX -= s * 0.25f;
    }

    vm.model = Mat4::translation(pos) * Mat4::rotationX(rotX) * Mat4::rotationY(rotY) * Mat4::rotationZ(rotZ) *
               Mat4::scaling(Vec3(tune.scale, tune.scale, tune.scale));

    // ---- extras: slide / bolt
    vm.slideBack = 0; vm.boltBack = 0; vm.boltRot = 0;
    bool trackOn = w.reloading && def.kind == 0;
    if (wi == 1) {
        if (trackOn) vm.slideBack = P.v[B0] * 0.036f;
        else if (w.mag == 0) vm.slideBack = 0.036f;
        else vm.slideBack = clampf(vmKick * 0.06f, 0.0f, 0.04f);
    } else if (wi == 3) {
        if (trackOn) { vm.boltBack = P.v[B0]; vm.boltRot = P.v[B1]; }
        else if (w.cooldown > 0.0f) {
            float total = 60.0f / std::max(def.rpm, 1.0f);
            float u = clampf(1.0f - w.cooldown / total, 0.0f, 1.0f);
            vm.boltRot = smoothstepf(0.10f, 0.22f, u) * (1.0f - smoothstepf(0.64f, 0.78f, u));
            vm.boltBack = smoothstepf(0.22f, 0.40f, u) * (1.0f - smoothstepf(0.46f, 0.64f, u));
        }
    }

    // ---- left hand + sleeve
    vm.drawHand = geo.leftHand;      // (drawViewmodel skips weapons that have no model)
    if (vm.drawHand) {
        Vec3 hp(P.v[HPX], P.v[HPY], P.v[HPZ]), hrot(P.v[HRX], P.v[HRY], P.v[HRZ]);
        Mat4 Hg = handMat(hp, hrot);
        vm.handM = vm.model * Hg;
        // elbow anchor: fixed in view space, derived from the rest pose, so the forearm bends toward it
        Mat4 restModel = Mat4::translation(lerp(tune.hip, tune.ads, 0.0f)) * Mat4::rotationX(tune.rotX) *
                         Mat4::rotationY(tune.rotY) * Mat4::rotationZ(tune.rotZ) * Mat4::scaling(Vec3(tune.scale, tune.scale, tune.scale));
        Mat4 restHand = restModel * Mat4::translation(geo.gripL);
        // the bare forearm is part of the (rigid) hand mesh; the camo sleeve bends at its rolled cuff, so pivot there
        Vec3 cuffLocal = geo.wristLocal * 1.3f + geo.sleeveLocal * geo.cuffT;       // 1.3 = HAND_Q (models_weapons.cpp)
        Vec3 restDir = normalize(restHand.transformDir(geo.sleeveLocal));
        // anchor below-left and close to the camera: the arm enters from the lower screen corner and leaves the screen quickly
        Vec3 anchor = restHand.transformPoint(cuffLocal) + restDir * 0.8f;
        Vec3 wrist = vm.handM.transformPoint(cuffLocal);
        Vec3 dRigid = normalize(vm.handM.transformDir(geo.sleeveLocal));
        Vec3 dAnch = normalize(anchor - wrist);
        Vec3 dFin = normalize(lerp(dRigid, dAnch, 0.60f));
        Vec3 ax = cross(dRigid, dFin);
        float sn = length(ax), cs = clampf(dot(dRigid, dFin), -1.0f, 1.0f);
        Mat4 Rsl;
        if (sn > 1e-5f) Rsl = rotAxisAngle(ax, std::atan2(sn, cs));
        vm.sleeveM = Mat4::translation(wrist) * Rsl * Mat4::translation(-wrist) * vm.handM;
    }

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

    vm.muzzleV = vm.model.transformPoint(geo.muzzle);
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
    const WeaponDef& def = WEAPONS[wi];
    const Geo& geo = geoFor(wi);
    // debug orbit view (MW4_VMVIEW): everything is re-posed around the gun's middle
    Mat4 DV;
    if (vm.dbgView) {
        Vec3 piv = vm.model.transformPoint(Vec3(0.0f, -0.05f, geo.muzzle.z * 0.5f));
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
    vmShader.set3f("uFlashPos", vm.muzzleV);
    vmShader.set3f("uFlashColor", Vec3(1.0f, 0.62f, 0.24f));
    vmShader.set1f("uFlashIntensity", vmFlash > 0.0f ? clampf(vmFlash / 0.055f, 0.0f, 1.0f) * 0.22f : 0.0f);

    Texture* vmTex[VMM_COUNT] = {&texMetal, &texMetal, &texMetal, &texWhite, &texCamo};   // hands/gloves/skin use a flat albedo
    static const int vmMap[VMM_COUNT] = {MAT_METAL, MAT_METAL, MAT_METAL, MAT_WOOD, MAT_WHITE};
    static const float vmRough[VMM_COUNT] = {0.30f, 0.62f, 0.46f, 0.50f, 0.78f};
    const Mesh* meshes = vmGun[wi];
    for (int i = 0; i < VMM_COUNT; i++) {
        if (!meshes[i].indexCount) continue;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, vmTex[i]->id);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, matMaps[vmMap[i]].normal.id);
        vmShader.set1i("uUseNormal", matMaps[vmMap[i]].normal.id ? 1 : 0);
        vmShader.set1f("uRough", vmRough[i]);
        meshes[i].draw();
    }

    bool gunMeshOk = false;
    for (int i = 0; i < VMM_COUNT; i++) if (meshes[i].indexCount) gunMeshOk = true;
    auto drawPart = [&](const Mesh& mesh, const Mat4& m, GLuint tex, float rough) {
        if (!mesh.indexCount) return;
        vmShader.setMat4("uModel", m);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, matMaps[MAT_METAL].normal.id);
        vmShader.set1i("uUseNormal", 0);
        vmShader.set1f("uRough", rough);
        mesh.draw();
    };

    if (vm.drawHand && gunMeshOk) {
        drawPart(geo.pistolHand ? vmHandG22 : vmHandMesh, handM, texWhite.id, 0.50f);
        drawPart(geo.pistolHand ? vmHandG22Sleeve : vmHandSleeve, sleeveM, texCamo.id, 0.70f);
    }
    if (vm.drawMag) drawPart(vmMag[wi], magM, texMetal.id, 0.55f);

    // ---- moving weapon parts
    float dtf = clampf(frameTime, 0.0f, 0.05f);
    if (wi == 1) {
        drawPart(vmExtra[1], model * Mat4::translation(Vec3(0, 0, vm.slideBack)), texMetal.id, 0.35f);
    } else if (wi == 2) {
        static float spin = 0.0f, spinSpeed = 0.0f;
        bool firing = mouseDown[0] && weapons[2].mag > 0 && !weapons[2].reloading && state == ST_PLAY;
        float target = firing ? 62.0f : 0.0f;
        spinSpeed += (target - spinSpeed) * std::min(1.0f, dtf * (target > spinSpeed ? 3.5f : 1.1f));
        spin += spinSpeed * dtf;
        drawPart(vmExtra[2], model * Mat4::translation(Vec3(0, 0, -0.70f)) * Mat4::rotationZ(spin), texMetal.id, 0.30f);
    } else if (wi == 3) {
        Mat4 bm = model * Mat4::translation(Vec3(0.0f, 0.022f, -0.50f + vm.boltBack * 0.10f)) * Mat4::rotationZ(vm.boltRot * 1.25f);
        drawPart(vmExtra[3], bm, texMetal.id, 0.30f);
    }
    (void)def;
}


// ====================================================================================================
//  Aim down sights: progress, scope state, FOV, breathing sway, overlay
// ====================================================================================================

float Game::adsDuration(int w) const {
    switch (w) {
        case 1: return 0.18f;     // pistol
        case 2: return 0.28f;     // minigun
        case 3: return 0.28f;     // sniper
        default: return 0.22f;
    }
}

float Game::sensScale() const {
    float r = std::tan(deg2rad(fovNow) * 0.5f) / std::tan(deg2rad(vm.fovBase) * 0.5f);
    return clampf(r, 0.05f, 1.5f);
}

// called from updateWeapons after `aiming` has been decided (aiming keeps its old meaning: RMB held and allowed)
void Game::updateAds(float dt) {
    const WeaponDef& def = WEAPONS[curWeapon];
    WeaponState& w = weapons[curWeapon];
    if (vm.rechamberT > 0.0f) vm.rechamberT = std::max(0.0f, vm.rechamberT - dt);

    // progress runs on a fixed time (0.18-0.28 s); pose, FOV and crosshair all read the same eased value
    float target = aiming ? 1.0f : 0.0f;
    if (aiming && def.optic == 2 && vm.rechamberT > 0.0f) target = 0.45f;     // bolt cycle: scope view drops, then re-enters
    float step = dt / adsDuration(curWeapon);
    if (adsT < target) adsT = std::min(target, adsT + step);
    else adsT = std::max(target, adsT - step * 1.25f);
    bool dbg = vm.dbgAds >= 0.0f && def.kind == 0;
    if (dbg) { adsT = vm.dbgAds; aiming = adsT > 0.001f; }
    float adsE = adsCurve(adsT);

    // scope view (sniper): enters at ~78 % of the transition, leaves below 60 %
    bool was = vm.scoped;
    int style = (def.kind == 0 && curWeapon == 0) ? 1 : (def.kind == 0 && def.optic == 2 ? 2 : 0);   // M4 = 2.4x ACOG lens, M24 = sniper scope
    vm.scoped = style > 0 && aiming && !w.reloading && w.switchTimer <= 0.0f &&
                vm.rechamberT <= 0.0f && adsE >= (was ? 0.60f : 0.78f);
    if (vm.scoped) vm.scopeStyle = style;
    float tgt = vm.scoped ? 1.0f : 0.0f;
    if (dbg) scopeFade = tgt;
    else if (scopeFade < tgt) scopeFade = std::min(tgt, scopeFade + dt / 0.07f);
    else scopeFade = std::max(tgt, scopeFade - dt / 0.10f);
    if (adsT <= 0.001f && !aiming) vm.zoomStep = 0;

    // FOV: hip value keeps the sprint kick, zoom value is per weapon (8x step on the sniper)
    float baseT = 80.0f + (player.sprinting ? 4.0f : 0.0f);
    float zt = def.adsFov;
    if (curWeapon == 0) zt = 34.0f;                         // M4 ACOG: ~2.5x narrower than hip
    if (def.optic == 2 && vm.zoomStep) zt *= 0.5f;
    if (dbg) { vm.fovBase = 80.0f; vm.zoomFov = zt; }
    else {
        vm.fovBase += (baseT - vm.fovBase) * std::min(1.0f, dt * 9.0f);
        vm.zoomFov += (zt - vm.zoomFov) * std::min(1.0f, dt * (style > 0 ? 14.0f : 30.0f));
    }

    // breathing sway of the aim through the scope (applied to the real view, so the reticle stays honest); Shift holds breath
    float hspeed = std::sqrt(player.vel.x * player.vel.x + player.vel.z * player.vel.z);
    bool hold = vm.scoped && style == 2 && keys[VK_SHIFT] && vm.breath > 0.0f && vm.breathLock <= 0.0f;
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
    if (scopeFade <= 0.001f) return;
    float f = scopeFade;

    if (vm.scopeStyle == 1) {
        // ---------------- M4: ACOG-style lens. Zoomed world stays visible, the surround is dimmed, rim + lit chevron reticle.
        if (!vm.acogTex) {
            vm.acogTex = makeMaskTex(1024, [](float nx, float ny) {
                float r = std::sqrt(nx * nx + ny * ny);
                float edge = smoothstepf(0.992f, 0.998f, r);
                float v = smoothstepf(0.70f, 0.99f, r);
                return v * v * 0.30f + (1.0f - v * v * 0.30f) * edge;
            });
            vm.ringTex = makeMaskTex(1024, [](float nx, float ny) {
                float r = std::sqrt(nx * nx + ny * ny);
                return smoothstepf(0.955f, 0.962f, r) * (1.0f - smoothstepf(0.992f, 0.998f, r));
            });
            vm.discTex = makeMaskTex(256, [](float nx, float ny) {
                float r = std::sqrt(nx * nx + ny * ny);
                return 1.0f - smoothstepf(0.96f, 0.99f, r);
            });
            vm.dotTex = makeMaskTex(64, [](float nx, float ny) {
                float r = std::sqrt(nx * nx + ny * ny);
                float core = 1.0f - smoothstepf(0.10f, 0.16f, r);
                float glow = std::exp(-(r * r) / (0.20f * 0.20f)) * 0.55f;
                return std::max(core, glow) * (1.0f - smoothstepf(0.85f, 1.0f, r));
            });
        }
        float R = H * 0.40f;
        Vec4 dim(0.0f, 0.0f, 0.0f, 0.58f * f);
        hud.rect(0, 0, cx - R, H, dim);
        hud.rect(cx + R, 0, W - cx - R, H, dim);
        hud.rect(cx - R, 0, 2 * R, cy - R, dim);
        hud.rect(cx - R, cy + R, 2 * R, H - cy - R, dim);
        hud.setTexture(vm.acogTex);
        hud.rectTex(cx - R, cy - R, 2 * R, 2 * R, 0, 0, 1, 1, dim);
        // glass: faint cool tint + a soft reflection near the upper left of the lens
        hud.setTexture(vm.discTex);
        hud.rectTex(cx - R, cy - R, 2 * R, 2 * R, 0, 0, 1, 1, Vec4(0.35f, 0.62f, 0.60f, 0.05f * f));
        hud.setTexture(texSoft.id);
        hud.rectTex(cx - R * 0.72f, cy - R * 0.80f, R * 0.60f, R * 0.40f, 0, 0, 1, 1, Vec4(0.80f, 0.92f, 1.0f, 0.07f * f));
        // metal rim
        hud.setTexture(vm.ringTex);
        hud.rectTex(cx - R, cy - R, 2 * R, 2 * R, 0, 0, 1, 1, Vec4(0.05f, 0.05f, 0.055f, 1.0f * f));

        // reticle: thin black stadia, lit red chevron whose tip is the exact aim point, dot at the tip
        Vec4 ink(0.02f, 0.02f, 0.02f, 0.80f * f);
        float th = 1.3f, in0 = 0.09f * R, out0 = 0.93f * R;
        hud.rect(cx - out0, cy - th * 0.5f, out0 - in0, th, ink);
        hud.rect(cx + in0, cy - th * 0.5f, out0 - in0, th, ink);
        hud.rect(cx - th * 0.5f, cy - out0, th, out0 - in0, ink);
        hud.rect(cx - th * 0.5f, cy + 0.42f * R, th, out0 - 0.42f * R, ink);
        for (int i = 0; i < 3; i++) {                                                // range ticks under the chevron
            float yy = cy + (0.46f + i * 0.14f) * R, hw = (0.06f - i * 0.012f) * R;
            hud.rect(cx - hw, yy - th * 0.5f, 2 * hw, th, ink);
        }
        Vec4 red(1.0f, 0.13f, 0.09f, 0.95f * f), glow(1.0f, 0.10f, 0.06f, 0.22f * f);
        float lx = 0.13f * R, ly = 0.17f * R;
        hud.line(cx, cy, cx - lx, cy + ly, 8.0f, glow);
        hud.line(cx, cy, cx + lx, cy + ly, 8.0f, glow);
        hud.line(cx, cy, cx - lx, cy + ly, 2.8f, red);
        hud.line(cx, cy, cx + lx, cy + ly, 2.8f, red);
        hud.setTexture(vm.dotTex);
        hud.rectTex(cx - 8, cy - 8, 16, 16, 0, 0, 1, 1, Vec4(1.0f, 0.18f, 0.12f, 0.95f * f));
        return;
    }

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
