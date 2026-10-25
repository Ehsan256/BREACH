// First-person weapon + hand models (smooth lathe/loft geometry, CS-style proportions).
// Coordinates are gun-local: +X right, +Y up, muzzle toward -Z (same as the old box models).
#include "game.h"
#include "models.h"
#include "models_prims.h"

#include <cmath>
#include <algorithm>

using namespace mp;

namespace {

const Vec3 STEEL(0.95f, 1.00f, 1.08f), METAL(0.38f, 0.40f, 0.43f), DARK(0.16f, 0.17f, 0.19f);
const Vec3 TANC(0.46f, 0.37f, 0.24f), BLACK(0.14f, 0.145f, 0.15f), LENS(0.16f, 0.52f, 0.66f);
const Vec3 GLOVEC(0.17f, 0.16f, 0.15f), SLEEVEC(0.62f, 0.66f, 0.58f), BRASS(1.30f, 0.95f, 0.40f);

// extrusion toward -Z; sections' z = distance from the origin toward the muzzle
void exz(MeshBuilder& mb, const std::vector<Sec>& s, const Vec3& col, int segs = 22, bool cs = true, bool ce = true) {
    extrudeAxis(mb, Vec3(0, 0, 0), Vec3(0, 0, -1), Vec3(1, 0, 0), Vec3(0, 1, 0), s, segs, col, 0.35f, cs, ce);
}
void cylz(MeshBuilder& mb, float x, float y, float z0, float z1, float r, const Vec3& col, int segs = 18, float ch = 0.0f) {
    cyl(mb, fromAxes(Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1), Vec3(x, y, 0)), z0, z1, r, col, segs, ch, 0.35f);
}
void cylY(MeshBuilder& mb, float x, float z, float y0, float y1, float r, const Vec3& col, int segs = 16, float ch = 0.0f) {
    cyl(mb, basisZ(Vec3(x, 0, z), Vec3(0, 1, 0), Vec3(0, 0, 1)), y0, y1, r, col, segs, ch, 0.35f);
}
void cylX(MeshBuilder& mb, float y, float z, float x0, float x1, float r, const Vec3& col, int segs = 16, float ch = 0.0f) {
    cyl(mb, basisZ(Vec3(0, y, z), Vec3(1, 0, 0), Vec3(0, 1, 0)), x0, x1, r, col, segs, ch, 0.35f);
}
void pil(MeshBuilder& mb, const Vec3& c, const Vec3& size, const Vec3& col, float bevel = 0.008f, float n = 3.4f,
         const Mat4& rot = Mat4()) {
    pillow(mb, T(c) * rot, size, col, bevel, n);
}

// loft along a polyline: ring i centred on pts[i], u = X axis, v = perpendicular to the path
void loftPath(MeshBuilder& mb, const std::vector<Vec3>& pts, const std::vector<float>& a, const std::vector<float>& bb,
              const Vec3& col, float n = 3.0f, int segs = 18, bool caps = true) {
    int K = (int)pts.size();
    std::vector<Ring> R;
    for (int k = 0; k < K; k++) {
        Vec3 t = normalize(pts[std::min(k + 1, K - 1)] - pts[std::max(k - 1, 0)]);
        Vec3 u(1, 0, 0);
        Vec3 v = normalize(cross(t, u));
        Ring r; r.c = pts[k]; r.u = u; r.v = v; r.a = a[k]; r.b = bb[k]; r.n = n;
        R.push_back(r);
    }
    loftRings(mb, R, segs, col, 0.35f, caps, caps);
}

// ---------------------------------------------------------------- hands
// Gloved fist. Frame: wrist at `wrist`, fist hangs from the wrist away from the arm, curling around `curl`.
// armDir = direction from the wrist toward the elbow. The sleeve is a separate builder (camo texture).
Mat4 fistFrame(const Vec3& wrist, const Vec3& curl, const Vec3& armDir) {
    Vec3 Y = normalize(armDir);
    Vec3 X = curl - Y * dot(curl, Y);
    if (length2(X) < 1e-6f) X = Vec3(1, 0, 0);
    X = normalize(X);
    Vec3 Z = cross(X, Y);
    return fromAxes(X, Y, Z, wrist);
}

// Tactical operator hand, pass 2: ~1.3x bigger gloved hand (charcoal leather-look glove, tan knuckle guard, four separate
// fingers + thumb), glove gauntlet, and a full tactical camo sleeve with a strong taper (slim wrist -> forearm flexor bulge ->
// elbow pad), a gentle bend, cloth folds and a forearm strap. No bare skin.
// Contact conventions unchanged: the finger ring is centred on `wrist - armDir * 0.075 * s`, its axis is the frame X axis.
// The hand is scaled by HAND_Q about that ring centre (viewmodel.cpp uses the same constant for the sleeve pivot).
static const float HAND_Q = 1.3f;

void addFist(MeshBuilder& G, MeshBuilder& S, const Vec3& wrist, const Vec3& curl, const Vec3& armDir, float s,
             const Vec3& sleeveDir, float sleeveLen, bool trigger = false, bool flipX = false, bool thumbFwd = false) {
    Mat4 F = fistFrame(wrist, curl, armDir);
    const float q = HAND_Q, qr = 1.12f, Cy = -0.075f, sx = flipX ? -1.0f : 1.0f;   // flipX: mirrored hand (thumb / index on the -X side)           // overall hand scale, finger-ring scale, ring centre (frame Y)
    auto PQ = [&](float x, float y, float z) { return F.transformPoint(Vec3(x * sx * q, Cy + (y - Cy) * q, z * q) * s); };
    auto PR = [&](float x, float y, float z) { return F.transformPoint(Vec3(x * sx * q, Cy + (y - Cy) * qr, z * qr) * s); };
    Vec3 fx = F.transformDir(Vec3(1, 0, 0)), fz = F.transformDir(Vec3(0, 0, 1));
    const Vec3 glove(0.105f, 0.105f, 0.110f), pads(0.17f, 0.165f, 0.16f), guard(0.40f, 0.31f, 0.20f), dark(0.06f, 0.06f, 0.065f);
    float k = s / 1.22f;

    // ---- back of the hand + palm
    {
        struct HR { float y, z, a, b; };
        const HR hr[] = {{0.014f, 0.000f, 0.0235f, 0.0150f}, {-0.010f, 0.003f, 0.0300f, 0.0170f}, {-0.032f, 0.008f, 0.0350f, 0.0185f},
                         {-0.050f, 0.013f, 0.0365f, 0.0175f}, {-0.061f, 0.014f, 0.0345f, 0.0140f}};
        std::vector<Ring> R;
        for (const HR& h : hr) { Ring r; r.c = PQ(0, h.y, h.z); r.u = fx; r.v = fz; r.a = h.a * q * s; r.b = h.b * q * s; r.n = 2.6f; R.push_back(r); }
        loftRings(G, R, 14, glove, 0.3f, true, true);
    }
    ellipsoid(G, F * T(Vec3(0.0f, Cy + (-0.030f - Cy) * q, -0.011f * q) * s), Vec3(0.030f, 0.027f, 0.008f) * (q * s), pads, 12, 8);   // palm pad
    ellipsoid(G, F * T(Vec3(0.030f * sx * q, Cy + (-0.026f - Cy) * q, -0.003f * q) * s), Vec3(0.015f, 0.024f, 0.014f) * (q * s), glove * 1.1f, 12, 8);  // thenar
    // tan knuckle guard plate across the back of the hand
    pillow(G, fromAxes(fx, normalize(cross(fz, fx)), fz, PQ(0, -0.047f, 0.0315f)), Vec3(0.064f, 0.017f, 0.0095f) * (q * s), guard, 0.003f * s, 3.0f);

    // ---- fingers: pinky (-x) .. index (+x), separate rounded tubes + knuckle bumps
    const float lenF[4] = {0.88f, 0.97f, 1.0f, 0.96f};
    for (int i = 0; i < 4; i++) {
        float x = -0.0255f + i * 0.017f, l = lenF[i];
        std::vector<Vec3> p;
        std::vector<float> r;
        if (trigger && i == 3) {            // index finger straight along the frame, tip on the trigger
            p = {PQ(x, -0.055f, 0.028f), PR(x, -0.080f, 0.034f), PR(x, -0.100f, 0.034f), PR(x, -0.112f, 0.031f)};
            r = {0.0088f * q * s, 0.0082f * q * s, 0.0077f * q * s, 0.0070f * q * s};
        } else {
            p = {PQ(x, -0.052f, 0.029f), PR(x, -0.086f * l, 0.034f), PR(x, -0.106f * l, 0.008f), PR(x, -0.093f * l, -0.022f), PR(x, -0.066f, -0.030f)};
            r = {0.0088f * q * s, 0.0083f * q * s, 0.0077f * q * s, 0.0072f * q * s, 0.0067f * q * s};
        }
        tube(G, p, r, (i % 2) ? glove * 1.08f : glove, 9);
        ellipsoid(G, F * T(Vec3(x * sx * q, Cy + (-0.058f - Cy) * q, 0.0345f * q) * s), Vec3(0.0088f, 0.0074f, 0.0068f) * (q * s), guard * 0.8f, 8, 6);   // knuckle bump
    }
    // ---- thumb
    if (thumbFwd)     // pistol grip: thumb laid forward along the frame / slide side
        tube(G, {PQ(0.034f, -0.032f, 0.012f), PQ(0.041f, -0.066f, 0.004f), PQ(0.042f, -0.100f, 0.000f), PQ(0.040f, -0.124f, -0.004f)},
             {0.0125f * q * s, 0.0112f * q * s, 0.0100f * q * s, 0.0086f * q * s}, glove * 1.1f, 9);
    else
        tube(G, {PQ(0.034f, -0.038f, 0.020f), PR(0.036f, -0.066f, -0.018f), PR(0.014f, -0.077f, -0.038f)},
             {0.0120f * q * s, 0.0105f * q * s, 0.0088f * q * s}, glove * 1.1f, 9);

    // ---- glove gauntlet + sleeve share one bent centre line that starts at the (scaled) wrist
    Vec3 sd = normalize(sleeveDir);
    Vec3 base = F.transformPoint(Vec3(0, Cy + (0.0f - Cy) * q, 0) * s);
    Vec3 ux = normalize(fx - sd * dot(fx, sd));
    Vec3 vz = cross(sd, ux);
    if (dot(vz, fz) < 0) vz = -vz;
    const float ARM = 1.0f;                                  // arm length in hand units (the rest is off screen anyway)
    auto ringAt = [&](float t, float a, float b, float shade = 1.0f, float n = 2.4f) {
        float u = t / ARM;
        Ring r;
        r.c = base + sd * (t * k) - vz * (0.16f * u * u * k) + ux * (0.05f * u * u * k);     // gentle bend toward the elbow
        float th = lerpf(1.15f, 1.56f, smoothstepf(0.05f, 0.20f, t));      // slim wrist/gauntlet -> muscular forearm
        r.u = ux; r.v = vz; r.a = a * k * th; r.b = b * k * th; r.n = n; r.shade = shade;
        return r;
    };
    {   // glove gauntlet with a strap
        std::vector<Ring> R = {ringAt(0.0f, 0.0310f, 0.0250f), ringAt(0.022f, 0.0385f, 0.0310f), ringAt(0.064f, 0.0400f, 0.0325f),
                               ringAt(0.072f, 0.0385f, 0.0315f)};
        loftRings(G, R, 16, glove * 0.9f, 0.3f, true, true);
        pillow(G, fromAxes(ux, vz, sd, base + sd * (0.040f * k) + vz * (0.0335f * k)), Vec3(0.026f, 0.006f, 0.024f) * k, dark, 0.002f, 3.0f);
    }
    {   // sleeve: wrist -> flexor bulge -> narrowing -> elbow pad -> upper arm; fold rings are slightly pinched and darker
        float Lend = std::min(sleeveLen, ARM);
        struct SR { float t, a, b, sh; };
        const SR sr[] = {
            {0.060f, 0.0408f, 0.0332f, 1.0f},  {0.100f, 0.0420f, 0.0345f, 0.90f}, {0.126f, 0.0465f, 0.0385f, 0.28f},   // forearm strap
            {0.136f, 0.0470f, 0.0390f, 0.28f}, {0.150f, 0.0450f, 0.0372f, 1.0f},  {0.185f, 0.0540f, 0.0450f, 1.05f}, {0.225f, 0.0575f, 0.0475f, 1.0f},
            {0.262f, 0.0500f, 0.0420f, 0.80f}, {0.300f, 0.0455f, 0.0390f, 1.0f},  {0.335f, 0.0470f, 0.0405f, 0.84f}, {0.372f, 0.0495f, 0.0430f, 1.0f},
            {0.410f, 0.0520f, 0.0460f, 0.82f}, {0.450f, 0.0545f, 0.0490f, 1.0f},  {0.490f, 0.0580f, 0.0530f, 0.38f}, {0.560f, 0.0595f, 0.0545f, 0.38f},   // elbow pad
            {0.585f, 0.0570f, 0.0520f, 1.0f},  {0.650f, 0.0585f, 0.0540f, 0.92f}, {0.750f, 0.0600f, 0.0555f, 1.0f}, {0.880f, 0.0620f, 0.0575f, 1.0f}, {0.990f, 0.0630f, 0.0585f, 1.0f}};
        std::vector<Ring> R;
        for (const SR& r : sr) { if (r.t > Lend) break; R.push_back(ringAt(r.t, r.a, r.b, r.sh, 2.5f)); }
        R.push_back(ringAt(Lend + 0.015f, 0.052f, 0.048f));
        R.push_back(ringAt(Lend + 0.030f, 0.0f, 0.0f));
        loftRings(S, R, 16, SLEEVEC, 0.35f, false, false);
    }
}

// ---------------------------------------------------------------- M4A1 carbine
void buildM4(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 steel = STEEL, metal = METAL, tan = TANC, black = BLACK;
    // stock + buffer tube
    exz(TN, {Sec(0.035f, .031f, .060f, 0, -0.010f, 3.0f), Sec(0.10f, .031f, .052f, 0, -0.008f, 3.0f),
             Sec(0.20f, .030f, .044f, 0, -0.004f, 3.0f), Sec(0.298f, .027f, .038f, 0, 0.002f, 3.0f)}, tan, 22);
    pil(BK, Vec3(0, -0.008f, -0.026f), Vec3(0.068f, 0.126f, 0.022f), black, 0.008f, 3.4f);
    pil(TN, Vec3(0, 0.050f, -0.17f), Vec3(0.040f, 0.018f, 0.20f), tan, 0.008f, 3.2f);
    pil(BK, Vec3(0.0f, -0.068f, -0.20f), Vec3(0.022f, 0.016f, 0.05f), black, 0.005f, 3.0f);   // sling swivel plate
    // upper receiver
    exz(BK, {Sec(0.292f, .035f, .038f, 0, 0.030f, 3.3f), Sec(0.32f, .0395f, .041f, 0, 0.030f, 3.3f),
             Sec(0.62f, .0395f, .041f, 0, 0.030f, 3.3f), Sec(0.665f, .035f, .037f, 0, 0.030f, 3.3f)}, black, 22);
    // lower receiver, magwell, grip
    pil(BK, Vec3(0, -0.038f, -0.46f), Vec3(0.071f, 0.076f, 0.27f), black, 0.012f, 3.6f);
    pil(BK, Vec3(0, -0.082f, -0.585f), Vec3(0.062f, 0.058f, 0.105f), black, 0.010f, 3.6f);
    pil(BK, Vec3(0, -0.125f, -0.495f), Vec3(0.044f, 0.135f, 0.060f), black, 0.014f, 3.2f, RX(-0.28f));
    pil(BK, Vec3(0, -0.075f, -0.435f), Vec3(0.040f, 0.04f, 0.05f), black, 0.01f, 3.4f);
    tube(BK, {Vec3(0, -0.078f, -0.585f), Vec3(0, -0.112f, -0.572f), Vec3(0, -0.118f, -0.545f), Vec3(0, -0.090f, -0.522f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    pil(BK, Vec3(0, -0.092f, -0.552f), Vec3(0.008f, 0.026f, 0.008f), black, 0.003f, 3.0f, RX(0.25f));
    // top rail + ribs
    pil(BK, Vec3(0, 0.078f, -0.535f), Vec3(0.040f, 0.014f, 0.46f), black, 0.004f, 4.0f);
    pil(BK, Vec3(0, 0.063f, -0.84f), Vec3(0.032f, 0.012f, 0.30f), black, 0.004f, 4.0f);
    for (int i = 0; i < 20; i++)
        pil(MT, Vec3(0, 0.088f, -0.300f - i * 0.0285f), Vec3(0.045f, 0.007f, 0.013f), metal, 0.002f, 3.0f);
    // charging handle, port cover, forward assist
    pil(BK, Vec3(0, 0.073f, -0.325f), Vec3(0.050f, 0.018f, 0.052f), black, 0.006f, 3.2f);
    pil(BK, Vec3(0.032f, 0.073f, -0.305f), Vec3(0.018f, 0.014f, 0.022f), black, 0.004f, 3.0f);
    pil(MT, Vec3(0.0405f, 0.024f, -0.465f), Vec3(0.008f, 0.032f, 0.085f), metal, 0.003f, 3.4f);
    cylX(MT, 0.034f, -0.52f, 0.038f, 0.054f, 0.0085f, metal, 10, 0.002f);
    pil(BK, Vec3(0.0405f, -0.030f, -0.52f), Vec3(0.008f, 0.020f, 0.032f), black, 0.003f, 3.0f);   // mag release
    // handguard (round, tan) with vents, delta ring, bottom rail
    cylz(TN, 0, 0.012f, -0.668f, -0.975f, 0.0375f, tan, 22, 0.007f);
    cylz(MT, 0, 0.012f, -0.650f, -0.672f, 0.0455f, metal, 22, 0.004f);
    for (int i = 0; i < 6; i++) {
        float z = -0.715f - i * 0.043f;
        pil(BK, Vec3(0.0365f, 0.014f, z), Vec3(0.006f, 0.030f, 0.026f), black, 0.003f, 3.0f);
        pil(BK, Vec3(-0.0365f, 0.014f, z), Vec3(0.006f, 0.030f, 0.026f), black, 0.003f, 3.0f);
    }
    pil(BK, Vec3(0, -0.040f, -0.83f), Vec3(0.030f, 0.012f, 0.25f), black, 0.004f, 4.0f);
    // barrel, gas block, sight, flash hider
    cylz(MT, 0, 0.012f, -0.975f, -1.135f, 0.0135f, steel, 14);
    cylz(BK, 0, 0.012f, -0.985f, -1.025f, 0.0215f, black, 16, 0.003f);
    pil(BK, Vec3(0, 0.043f, -1.003f), Vec3(0.011f, 0.056f, 0.014f), black, 0.003f, 3.0f);
    pil(BK, Vec3(0, 0.032f, -1.003f), Vec3(0.026f, 0.014f, 0.030f), black, 0.004f, 3.0f);
    cylz(BK, 0, 0.012f, -1.135f, -1.215f, 0.0235f, black, 18, 0.004f);
    cylz(MT, 0, 0.012f, -1.125f, -1.140f, 0.026f, metal, 18, 0.003f);
    for (int i = 0; i < 3; i++)
        pil(MT, Vec3(0.0, 0.012f, -1.155f - i * 0.022f), Vec3(0.052f, 0.006f, 0.008f), METAL * 0.4f, 0.002f, 3.0f);
    // red-dot optic with round lenses
    pil(BK, Vec3(0, 0.097f, -0.50f), Vec3(0.040f, 0.018f, 0.13f), black, 0.005f, 3.4f);
    exz(BK, {Sec(0.425f, .0235f, .0245f, 0, 0.130f, 3.0f), Sec(0.44f, .0275f, .0285f, 0, 0.130f, 3.0f),
             Sec(0.585f, .0275f, .0285f, 0, 0.130f, 3.0f), Sec(0.60f, .0235f, .0245f, 0, 0.130f, 3.0f)}, black, 22);
    cylz(MT, 0, 0.130f, -0.598f, -0.606f, 0.0245f, metal, 20);
    cylz(TN, 0, 0.130f, -0.604f, -0.607f, 0.0205f, LENS, 20);
    cylz(TN, 0, 0.130f, -0.4225f, -0.426f, 0.0185f, LENS * 0.4f, 20);
    cylY(BK, 0.0, -0.51f, 0.150f, 0.168f, 0.0055f, black, 10);
    // right hand on the pistol grip + camo forearm
    Vec3 hole(0.002f, -0.115f, -0.505f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.28f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// ---------------------------------------------------------------- G22 pistol (slide is in vmExtra[1])
void buildG22(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 black = BLACK;
    // frame
    pil(BK, Vec3(0, -0.006f, -0.30f), Vec3(0.043f, 0.034f, 0.285f), black, 0.010f, 3.4f);
    // grip frame (its lower part is the separate magazine mesh, see buildViewMagazine)
    pil(BK, Vec3(0, -0.0728f, -0.1915f), Vec3(0.042f, 0.105f, 0.072f), black, 0.014f, 3.2f, RX(-0.34f));
    pil(BK, Vec3(0, -0.018f, -0.16f), Vec3(0.046f, 0.045f, 0.06f), black, 0.010f, 3.2f);
    tube(BK, {Vec3(0, -0.022f, -0.285f), Vec3(0, -0.048f, -0.272f), Vec3(0, -0.054f, -0.238f), Vec3(0, -0.036f, -0.214f)},
         {0.0038f, 0.0038f, 0.0038f, 0.0038f}, black, 8);
    pil(BK, Vec3(0, -0.034f, -0.245f), Vec3(0.007f, 0.022f, 0.008f), black, 0.003f, 3.0f, RX(0.3f));
    pil(MT, Vec3(0.022f, -0.004f, -0.265f), Vec3(0.004f, 0.012f, 0.040f), METAL, 0.002f, 3.0f);   // slide stop
    pil(BK, Vec3(0, -0.012f, -0.43f), Vec3(0.030f, 0.020f, 0.080f), black, 0.006f, 3.4f);          // rail dust cover tip
    // right hand
    Vec3 hole(0.002f, -0.092f, -0.182f);
    Vec3 armD = normalize(Vec3(0.38f, -0.30f, 0.87f));
    float s = 1.12f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.95f, -0.34f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true, false, true);
    // the support (left) hand is a separate mesh (buildViewHandPistol) so the reload can move it
}

void buildG22Slide(MeshBuilder& m) {
    Vec3 steel(0.30f, 0.31f, 0.33f);
    exz(m, {Sec(0.138f, .0225f, .0235f, 0, 0.0345f, 3.8f), Sec(0.152f, .0252f, .0268f, 0, 0.0345f, 3.8f),
            Sec(0.40f, .0252f, .0268f, 0, 0.0345f, 3.8f), Sec(0.44f, .0238f, .0255f, 0, 0.0345f, 3.8f),
            Sec(0.458f, .0185f, .0210f, 0, 0.0345f, 3.8f)}, steel, 22);
    Vec3 dk(0.13f, 0.135f, 0.14f);
    for (int i = 0; i < 6; i++) {
        float z = -0.158f - i * 0.0125f;
        pil(m, Vec3(0.0252f, 0.034f, z), Vec3(0.004f, 0.036f, 0.0055f), dk, 0.001f, 3.0f);
        pil(m, Vec3(-0.0252f, 0.034f, z), Vec3(0.004f, 0.036f, 0.0055f), dk, 0.001f, 3.0f);
    }
    pil(m, Vec3(0.0245f, 0.047f, -0.285f), Vec3(0.004f, 0.016f, 0.060f), dk * 0.5f, 0.001f, 3.0f);   // ejection port
    pil(m, Vec3(0, 0.0655f, -0.436f), Vec3(0.009f, 0.012f, 0.014f), dk, 0.003f, 3.0f);             // front sight
    pil(m, Vec3(0, 0.0655f, -0.150f), Vec3(0.022f, 0.012f, 0.014f), dk, 0.003f, 3.0f);             // rear sight
    cylz(m, 0, 0.0345f, -0.455f, -0.470f, 0.0115f, Vec3(0.9f, 0.95f, 1.0f), 14);                    // barrel crown
}

// ---------------------------------------------------------------- M134 minigun
void buildM134(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 metal = METAL, black = BLACK, steel = STEEL;
    // main housing (rounded) and rear cap
    cylz(MT, 0, 0.0f, -0.30f, -0.68f, 0.082f, metal, 28, 0.012f);
    cylz(BK, 0, 0.0f, -0.24f, -0.31f, 0.072f, black, 24, 0.010f);
    for (int i = 0; i < 4; i++) cylz(BK, 0, 0.0f, -0.36f - i * 0.065f, -0.375f - i * 0.065f, 0.0865f, black, 28, 0.002f);   // cooling rings
    cylz(MT, 0, 0.0f, -0.68f, -0.72f, 0.092f, metal * 0.9f, 28, 0.008f);                        // front bulkhead
    // electric motor housing under the receiver
    pil(BK, Vec3(0, -0.092f, -0.47f), Vec3(0.120f, 0.075f, 0.24f), black, 0.022f, 3.2f);
    // carry handle arch
    tube(BK, {Vec3(0, 0.070f, -0.31f), Vec3(0, 0.150f, -0.335f), Vec3(0, 0.178f, -0.40f), Vec3(0, 0.150f, -0.465f), Vec3(0, 0.070f, -0.49f)},
         {0.0155f, 0.0145f, 0.0145f, 0.0145f, 0.0155f}, black, 10);
    pil(MT, Vec3(0, 0.082f, -0.40f), Vec3(0.050f, 0.020f, 0.20f), metal, 0.008f, 3.2f);
    // top rail / sight
    pil(BK, Vec3(0.030f, 0.088f, -0.58f), Vec3(0.012f, 0.026f, 0.05f), black, 0.004f, 3.2f);
    // ammo box + feed chute
    // (the box itself is the separate magazine mesh, see buildViewMagazine)
    tube(TN, {Vec3(0.050f, -0.130f, -0.46f), Vec3(0.105f, -0.075f, -0.455f), Vec3(0.115f, 0.0f, -0.435f),
              Vec3(0.090f, 0.062f, -0.41f), Vec3(0.050f, 0.088f, -0.40f)},
         {0.020f, 0.020f, 0.020f, 0.020f, 0.018f}, TANC * 1.1f, 12);
    for (int i = 0; i < 9; i++) {
        float f = i / 8.0f;
        Vec3 c = lerp(Vec3(0.105f, -0.075f, -0.455f), Vec3(0.09f, 0.062f, -0.41f), f);
        pil(MT, c + Vec3(0.012f, 0, 0), Vec3(0.008f, 0.012f, 0.044f), BRASS * 0.8f, 0.002f, 3.0f);
    }
    // rear pistol grip (right hand) and trigger guard
    pil(BK, Vec3(0.012f, -0.185f, -0.50f), Vec3(0.050f, 0.125f, 0.072f), black, 0.016f, 3.2f, RX(-0.25f));
    tube(BK, {Vec3(0.012f, -0.112f, -0.545f), Vec3(0.012f, -0.145f, -0.535f), Vec3(0.012f, -0.150f, -0.505f), Vec3(0.012f, -0.126f, -0.478f)},
         {0.005f, 0.005f, 0.005f, 0.005f}, black, 8);
    // front grip under the housing (left hand)
    cylz(BK, 0, -0.125f, -0.60f, -0.82f, 0.021f, black, 14, 0.004f);
    pil(BK, Vec3(0.0f, -0.092f, -0.625f), Vec3(0.032f, 0.060f, 0.040f), black, 0.008f, 3.2f);
    pil(BK, Vec3(0.0f, -0.092f, -0.795f), Vec3(0.032f, 0.060f, 0.040f), black, 0.008f, 3.2f);
    // right hand
    Vec3 hole(0.014f, -0.178f, -0.495f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.30f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.97f, -0.25f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f);
}

// spinning barrel cluster; origin at the muzzle face of the housing, barrels extend toward -Z
void buildM134Barrels(MeshBuilder& m) {
    Vec3 steel(0.62f, 0.64f, 0.68f), dark(0.20f, 0.21f, 0.23f), blue(0.28f, 0.30f, 0.34f);
    const float R = 0.050f;
    cylz(m, 0, 0, 0.0f, -0.62f, 0.030f, dark, 16);
    for (int i = 0; i < 6; i++) {
        float a = (float)i / 6.0f * 2.0f * PI;
        float bx = std::cos(a) * R, by = std::sin(a) * R;
        cylz(m, bx, by, -0.01f, -0.62f, 0.0158f, steel, 14);
        cylz(m, bx, by, -0.60f, -0.635f, 0.0205f, dark, 14, 0.004f);
        cylz(m, bx, by, -0.62f, -0.625f, 0.0090f, Vec3(0.03f, 0.03f, 0.03f), 10);
    }
    float zs[3] = {-0.02f, -0.30f, -0.58f};
    for (int i = 0; i < 3; i++) cylz(m, 0, 0, zs[i], zs[i] - (i == 0 ? 0.045f : 0.030f), 0.073f, i == 2 ? blue : dark, 24, 0.006f);
}

// ---------------------------------------------------------------- M24 sniper
void buildM24(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 steel = STEEL, metal = METAL, tan = TANC, black = BLACK;
    // stock: butt, cheek, wrist, long fore-end
    exz(TN, {Sec(0.008f, .029f, .064f, 0, -0.016f, 3.0f), Sec(0.07f, .031f, .070f, 0, -0.022f, 3.0f),
             Sec(0.17f, .030f, .056f, 0, -0.022f, 3.0f), Sec(0.28f, .031f, .046f, 0, -0.030f, 3.0f),
             Sec(0.38f, .033f, .050f, 0, -0.040f, 3.0f), Sec(0.50f, .035f, .046f, 0, -0.040f, 3.0f),
             Sec(0.72f, .031f, .036f, 0, -0.038f, 3.0f), Sec(0.96f, .027f, .030f, 0, -0.034f, 3.0f)}, tan, 22);
    pil(TN, Vec3(0, 0.060f, -0.135f), Vec3(0.046f, 0.030f, 0.16f), tan, 0.012f, 3.0f);                 // cheek riser
    pil(BK, Vec3(0, -0.020f, -0.008f), Vec3(0.066f, 0.140f, 0.020f), black, 0.008f, 3.4f);           // recoil pad
    pil(BK, Vec3(0, -0.062f, -0.455f), Vec3(0.040f, 0.026f, 0.16f), black, 0.008f, 3.4f);            // floorplate / mag
    // receiver, barrel
    cylz(MT, 0, 0.022f, -0.34f, -0.66f, 0.0275f, metal, 22, 0.004f);
    cylz(MT, 0, 0.022f, -0.60f, -0.64f, 0.0295f, steel * 0.8f, 22, 0.004f);
    cylz(MT, 0, 0.022f, -0.66f, -0.90f, 0.0185f, steel, 18);
    cylz(MT, 0, 0.022f, -0.90f, -1.25f, 0.0150f, steel, 16);
    cylz(BK, 0, 0.022f, -1.225f, -1.270f, 0.0215f, black, 18, 0.004f);
    pil(BK, Vec3(0, 0.040f, -0.36f), Vec3(0.054f, 0.020f, 0.06f), black, 0.006f, 3.2f);               // rear bridge
    pil(MT, Vec3(0.032f, 0.024f, -0.49f), Vec3(0.010f, 0.020f, 0.09f), metal * 0.7f, 0.004f, 3.2f);    // ejection port
    // trigger guard, trigger, wrist grip
    tube(BK, {Vec3(0, -0.062f, -0.56f), Vec3(0, -0.100f, -0.545f), Vec3(0, -0.106f, -0.505f), Vec3(0, -0.078f, -0.472f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    pil(BK, Vec3(0, -0.082f, -0.512f), Vec3(0.007f, 0.026f, 0.008f), black, 0.003f, 3.0f, RX(0.25f));
    pil(TN, Vec3(0, -0.105f, -0.435f), Vec3(0.045f, 0.125f, 0.062f), tan, 0.016f, 3.2f, RX(-0.22f));
    // scope: ocular bell, tube, objective bell, rings, turrets, round lenses
    float sy = 0.125f;
    exz(BK, {Sec(0.325f, .0205f, .0205f, 0, sy, 2.0f), Sec(0.345f, .0280f, .0280f, 0, sy), Sec(0.385f, .0235f, .0235f, 0, sy),
             Sec(0.42f, .0178f, .0178f, 0, sy), Sec(0.60f, .0178f, .0178f, 0, sy), Sec(0.64f, .0200f, .0200f, 0, sy),
             Sec(0.67f, .0300f, .0300f, 0, sy), Sec(0.78f, .0375f, .0375f, 0, sy), Sec(0.795f, .0360f, .0360f, 0, sy)}, black, 26);
    cylz(MT, 0, sy, -0.78f, -0.796f, 0.0385f, metal, 26, 0.003f);
    cylz(TN, 0, sy, -0.792f, -0.797f, 0.0335f, LENS, 26);
    cylz(TN, 0, sy, -0.322f, -0.327f, 0.0185f, LENS * 0.4f, 20);
    cylz(MT, 0, sy, -0.45f, -0.485f, 0.0235f, metal, 20, 0.004f);
    cylz(MT, 0, sy, -0.55f, -0.585f, 0.0235f, metal, 20, 0.004f);
    pil(MT, Vec3(0, 0.0785f, -0.467f), Vec3(0.040f, 0.060f, 0.040f), metal, 0.008f, 3.4f);
    pil(MT, Vec3(0, 0.0785f, -0.567f), Vec3(0.040f, 0.060f, 0.040f), metal, 0.008f, 3.4f);
    cylY(MT, 0, -0.51f, sy + 0.015f, sy + 0.048f, 0.0155f, black, 16, 0.003f);                          // elevation turret
    cylY(MT, 0, -0.51f, sy + 0.048f, sy + 0.054f, 0.0120f, metal, 16);
    cylX(BK, sy, -0.51f, 0.015f, 0.048f, 0.0155f, black, 16, 0.003f);                                    // windage turret
    cylX(MT, sy, -0.51f, 0.048f, 0.054f, 0.0120f, metal, 16);
    cylX(BK, sy, -0.40f, 0.015f, 0.040f, 0.0105f, black, 12, 0.002f);                                    // parallax knob
    // right hand on the wrist grip
    Vec3 hole(0.002f, -0.098f, -0.438f);
    Vec3 armD = normalize(Vec3(0.40f, -0.34f, 0.85f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.975f, -0.22f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// bolt: origin on the bolt axis at the handle; extends back along +Z a little; handle sweeps out to +X
void buildM24Bolt(MeshBuilder& m) {
    Vec3 steel(0.80f, 0.82f, 0.88f), dark(0.16f, 0.16f, 0.17f);
    cylz(m, 0, 0, 0.06f, -0.06f, 0.0125f, steel, 14, 0.002f);
    cylz(m, 0, 0, 0.14f, 0.06f, 0.0145f, dark, 14, 0.003f);
    tube(m, {Vec3(0.008f, 0, 0.0f), Vec3(0.045f, -0.010f, 0.012f), Vec3(0.082f, -0.040f, 0.020f)}, {0.0085f, 0.0075f, 0.0070f}, steel, 10);
    ellipsoid(m, Vec3(0.090f, -0.050f, 0.022f), Vec3(0.0165f, 0.0165f, 0.0165f), dark, 14, 9);
}

// ---------------------------------------------------------------- katana
void buildKatana(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 steel = STEEL, tan = TANC, black = BLACK;
    // curved blade (sori toward the spine), tapering to a kissaki tip
    {
        std::vector<Vec3> pts; std::vector<float> a, h;
        int N = 18;
        for (int i = 0; i <= N; i++) {
            float f = (float)i / N;
            float z = lerpf(-0.205f, -1.245f, f);
            float y = 0.050f * f * f;               // curvature
            pts.push_back(Vec3(0, y, z));
            float th = lerpf(0.0048f, 0.0032f, f);
            float ht = lerpf(0.0175f, 0.0145f, f);
            if (i == N) { th = 0.0006f; ht = 0.0010f; }
            else if (i == N - 1) { th *= 0.7f; ht *= 0.75f; }
            a.push_back(th); h.push_back(ht);
        }
        loftPath(MT, pts, a, h, steel, 1.75f, 14, true);
        // polished hamon highlight: thin brighter strip along the cutting edge
        std::vector<Vec3> p2; std::vector<float> a2, h2;
        for (int i = 0; i <= N - 2; i++) {
            Vec3 q = pts[i]; q.y -= 0.0095f * (1.0f - 0.2f * i / N);
            p2.push_back(q);
            a2.push_back(a[i] * 1.06f); h2.push_back(0.0052f);
        }
        loftPath(MT, p2, a2, h2, Vec3(1.15f, 1.18f, 1.25f), 1.8f, 10, true);
    }
    // habaki, tsuba, fuchi
    exz(MT, {Sec(0.190f, .0105f, .0210f, 0, 0, 3.0f), Sec(0.215f, .0115f, .0225f, 0, 0, 3.0f)}, BRASS, 16);
    exz(BK, {Sec(0.148f, .046f, .042f, 0, 0, 2.6f, 0.9f), Sec(0.152f, .052f, .047f, 0, 0, 2.6f), Sec(0.160f, .052f, .047f, 0, 0, 2.6f),
             Sec(0.166f, .046f, .042f, 0, 0, 2.6f, 0.9f)}, black, 28);
    exz(MT, {Sec(0.142f, .0185f, .0225f, 0, 0, 2.4f), Sec(0.150f, .0195f, .0235f, 0, 0, 2.4f)}, BRASS, 18);
    // tsuka: oval handle with ito wrap ribs
    exz(TN, {Sec(-0.092f, .0165f, .0200f, 0, 0, 2.4f), Sec(-0.060f, .0170f, .0207f, 0, 0, 2.4f), Sec(0.020f, .0182f, .0220f, 0, 0, 2.4f),
             Sec(0.100f, .0170f, .0207f, 0, 0, 2.4f), Sec(0.142f, .0175f, .0212f, 0, 0, 2.4f)}, tan, 20, true, true);
    for (int i = 0; i < 9; i++) {
        float z = 0.130f - i * 0.026f;
        exz(BK, {Sec(z, .0184f, .0222f, 0, 0, 2.4f), Sec(z - 0.0085f, .0187f, .0226f, 0, 0, 2.4f)}, black, 20);
    }
    // kashira (pommel cap)
    exz(MT, {Sec(-0.088f, .0185f, .0225f, 0, 0, 2.4f), Sec(-0.098f, .0190f, .0228f, 0, 0, 2.4f), Sec(-0.108f, .0150f, .0185f, 0, 0, 2.4f),
             Sec(-0.113f, .0070f, .0090f, 0, 0, 2.4f)}, BRASS, 18);
    // right hand on the tsuka (near the tsuba)
    Vec3 hole(0.0f, 0.0f, -0.085f);
    Vec3 armD = normalize(Vec3(0.55f, -0.78f, 0.0f));
    float s = 1.25f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0, 1), armD, s, normalize(Vec3(0.30f, -0.80f, 0.50f)), 1.05f);
}

} // namespace

void buildWeaponModel(int which, MeshBuilder* b) {
    switch (which) {
        case 0: buildM4(b); break;
        case 1: buildG22(b); break;
        case 2: buildM134(b); break;
        case 3: buildM24(b); break;
        default: buildKatana(b); break;
    }
}

// left hand: hole centre at origin, curling around the Z axis (handguard / hilt); arm comes from the lower left
void buildViewHand(MeshBuilder& glove, MeshBuilder& sleeve) {
    float s = 1.22f;
    Vec3 armD = normalize(Vec3(-0.80f, -0.60f, 0.0f));
    addFist(glove, sleeve, armD * (0.075f * s), Vec3(0, 0, 1), armD, s, normalize(Vec3(-0.28f, -0.84f, 0.46f)), 1.05f);
}

// moving parts: 0 = M4 magazine, 1 = G22 slide, 2 = M134 barrels, 3 = M24 bolt
void buildViewMag(MeshBuilder& m, int which) {
    if (which == 0) {
        Vec3 tan(0.31f, 0.26f, 0.17f), steel(0.30f, 0.31f, 0.33f);
        // curved STANAG-style magazine, origin at the centre of its straight section, top at +0.09
        std::vector<Vec3> p; std::vector<float> a, h;
        int N = 8;
        for (int i = 0; i <= N; i++) {
            float f = (float)i / N;
            float y = lerpf(0.090f, -0.098f, f);
            float z = -0.026f * f * f;
            p.push_back(Vec3(0, y, z));
            a.push_back(0.0245f); h.push_back(0.0405f - 0.003f * f);
        }
        loftPath(m, p, a, h, tan, 3.4f, 16, true);
        for (int i = 0; i < 4; i++) {
            float f = (0.22f + 0.18f * i);
            float y = lerpf(0.090f, -0.098f, f), z = -0.026f * f * f;
            pil(m, Vec3(0, y, z), Vec3(0.0525f, 0.006f, 0.084f), steel, 0.002f, 3.0f);
        }
        pil(m, Vec3(0, -0.100f, -0.027f), Vec3(0.054f, 0.014f, 0.088f), steel, 0.004f, 3.4f);
    } else if (which == 1) {
        buildG22Slide(m);
    } else if (which == 2) {
        buildM134Barrels(m);
    } else if (which == 3) {
        buildM24Bolt(m);
    }
}

// left (support) hand of the pistol: hole centre at the origin, same fist as the old baked one
void buildViewHandPistol(MeshBuilder& glove, MeshBuilder& sleeve) {
    float s = 0.95f;       // support hand a bit smaller than the shooting hand (keeps the two-hand grip from becoming a blob)
    Vec3 armL = normalize(Vec3(-0.42f, -0.30f, 0.86f));
    addFist(glove, sleeve, armL * (0.075f * s), Vec3(0, -0.95f, 0.34f), armL, s, normalize(Vec3(-0.20f, -0.80f, 0.56f)), 1.05f, false, true, true);
}

// detachable magazines, each built around its own seated centre (seat transforms live in viewmodel.cpp):
// 0 = M4 STANAG, 1 = G22 pistol mag (long axis = local Y), 2 = M134 ammo box, 3 = M24 rounds on a stripper clip
void buildViewMagazine(MeshBuilder& m, int which) {
    if (which == 0) {
        buildViewMag(m, 0);
    } else if (which == 1) {
        Vec3 dk(0.12f, 0.125f, 0.13f);
        pil(m, Vec3(0, 0, 0), Vec3(0.0385f, 0.122f, 0.0625f), dk, 0.010f, 3.2f);
        pil(m, Vec3(0, -0.0655f, 0), Vec3(0.0455f, 0.014f, 0.0785f), METAL, 0.005f, 3.2f);
        pil(m, Vec3(0.0196f, 0.012f, 0), Vec3(0.002f, 0.05f, 0.012f), METAL * 1.2f, 0.001f, 3.0f);   // follower window strip
    } else if (which == 2) {
        pil(m, Vec3(0, 0, 0), Vec3(0.17f, 0.15f, 0.21f), BLACK, 0.030f, 3.0f);
        pil(m, Vec3(0, 0, 0), Vec3(0.175f, 0.04f, 0.215f), METAL, 0.012f, 3.4f);
        pil(m, Vec3(0, 0.080f, 0), Vec3(0.15f, 0.012f, 0.19f), METAL * 0.8f, 0.004f, 3.2f);          // lid
        tube(m, {Vec3(-0.080f, 0.0f, -0.045f), Vec3(-0.117f, 0.0f, -0.034f), Vec3(-0.117f, 0.0f, 0.034f), Vec3(-0.080f, 0.0f, 0.045f)},
             {0.0085f, 0.0085f, 0.0085f, 0.0085f}, DARK, 8);                                         // side carry handle (the left hand grips it)
    } else if (which == 3) {
        // five rounds on a stripper clip, bullets toward +Z (the hand's ring axis), centred on the origin
        Vec3 brass = BRASS * 0.85f, tip(0.75f, 0.74f, 0.72f);
        for (int i = 0; i < 5; i++) {
            float x = -0.0275f + i * 0.0138f;
            cylz(m, x, 0, -0.040f, 0.012f, 0.0072f, brass, 10, 0.001f);
            cylz(m, x, 0, 0.012f, 0.034f, 0.0058f, tip, 10, 0.002f);
        }
        pil(m, Vec3(0, 0.0f, -0.020f), Vec3(0.074f, 0.016f, 0.012f), METAL, 0.002f, 3.0f);            // stripper clip
    }
}
