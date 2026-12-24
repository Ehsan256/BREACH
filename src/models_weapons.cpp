// First-person weapon + hand models (smooth lathe/loft geometry, CS-style proportions).
// Coordinates are gun-local: +X right, +Y up, muzzle toward -Z (same as the old box models).
#include "game.h"
#include "models.h"
#include "models_evolution.h"
#include "models_arsenal.h"
#include "models_prims.h"
#include "arsenal_hard.h"
#include "classic_ak.h"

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
// Forearm foreshortening: arm length along its axis is scaled by this (the profile is compressed, not cut) so the visible
// sleeve reads as a short forearm instead of a full-length arm; the elbow stays off-screen.
static const float ARM_FORE = 1.0f;
static bool g_skipFist = false;     // viewmodel gun builders skip the baked right hand (the articulated viewhand.cpp hand replaces it)

void addFist(MeshBuilder& G, MeshBuilder& S, const Vec3& wrist, const Vec3& curl, const Vec3& armDir, float s,
             const Vec3& sleeveDir, float sleeveLen, bool trigger = false, bool flipX = false, bool thumbFwd = false) {
    if (g_skipFist) return;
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
        r.c = base + sd * (t * k * ARM_FORE) - vz * (0.16f * u * u * k) + ux * (0.05f * u * u * k);     // gentle bend toward the elbow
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
    const Vec3 parker(0.23f, 0.25f, 0.27f), rubber(0.075f, 0.078f, 0.080f);
    // Adjustable stock: exposed buffer tube, cheek rest, open lower brace and ribbed buttpad.
    cylz(MT, 0, 0.025f, -0.065f, -0.325f, 0.023f, parker, 20, 0.002f);
    exz(TN, {Sec(0.035f, .031f, .037f, 0, 0.018f, 3.5f), Sec(0.08f, .034f, .039f, 0, 0.020f, 3.5f),
             Sec(0.19f, .031f, .032f, 0, 0.022f, 3.5f), Sec(0.23f, .026f, .025f, 0, 0.024f, 3.5f)}, tan, 20);
    pil(BK, Vec3(0, -0.022f, -0.030f), Vec3(0.071f, 0.150f, 0.025f), rubber, 0.007f, 4.0f);
    for (int i = 0; i < 7; i++)
        pil(BK, Vec3(0, -0.084f + i * 0.020f, -0.014f), Vec3(0.064f, 0.006f, 0.006f), black, 0.002f);
    for (int side : {-1, 1}) {
        tube(TN, {Vec3(side * .025f, -.085f, -.042f), Vec3(side * .025f, -.052f, -.14f), Vec3(side * .025f, .002f, -.205f)},
             {.012f, .010f, .011f}, tan, 10);
        pil(TN, Vec3(side * .034f, .025f, -.13f), Vec3(.008f, .026f, .13f), tan * .86f, .003f);
    }
    pil(BK, Vec3(0, -.052f, -.18f), Vec3(.028f, .018f, .060f), rubber, .004f);
    cylz(MT, 0, .025f, -.292f, -.310f, .029f, parker, 18, .002f);
    // Forged upper: the right-side skin leaves an actual opening for the moving bolt carrier.
    exz(BK, {Sec(.300f, .031f, .035f, 0, .030f, 4.0f), Sec(.335f, .033f, .040f, 0, .030f, 4.0f),
             Sec(.620f, .033f, .040f, 0, .030f, 4.0f), Sec(.665f, .030f, .034f, 0, .030f, 4.0f)}, black, 20);
    pil(BK, Vec3(-.036f, .030f, -.485f), Vec3(.008f, .070f, .310f), black, .004f);
    pil(BK, Vec3(.037f, .063f, -.485f), Vec3(.010f, .014f, .310f), black, .003f);
    pil(BK, Vec3(.037f, .004f, -.485f), Vec3(.010f, .018f, .310f), black, .003f);
    pil(BK, Vec3(.037f, .033f, -.380f), Vec3(.010f, .048f, .085f), black, .003f);
    pil(BK, Vec3(.037f, .033f, -.590f), Vec3(.010f, .048f, .095f), black, .003f);
    pil(BK, Vec3(.0335f, .034f, -.480f), Vec3(.002f, .036f, .120f), rubber, .001f);
    // lower receiver, magwell, grip
    pil(BK, Vec3(0, -0.038f, -0.46f), Vec3(0.071f, 0.076f, 0.27f), black, 0.012f, 3.6f);
    pil(BK, Vec3(0, -0.082f, -0.585f), Vec3(0.062f, 0.058f, 0.105f), black, 0.010f, 3.6f);
    pil(BK, Vec3(0, -0.125f, -0.495f), Vec3(0.044f, 0.135f, 0.060f), black, 0.014f, 3.2f, RX(-0.28f));
    pil(BK, Vec3(0, -0.075f, -0.435f), Vec3(0.040f, 0.04f, 0.05f), black, 0.01f, 3.4f);
    tube(BK, {Vec3(0, -0.078f, -0.585f), Vec3(0, -0.112f, -0.572f), Vec3(0, -0.118f, -0.545f), Vec3(0, -0.090f, -0.522f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    pil(BK, Vec3(0, -0.092f, -0.552f), Vec3(0.008f, 0.026f, 0.008f), black, 0.003f, 3.0f, RX(0.25f));
    // Receiver pins, selector and the left-side bolt catch reached during an empty reload.
    for (float z : {-.365f, -.535f}) cylX(MT, -.025f, z, -.038f, .038f, .0045f, parker, 10);
    cylX(MT, -.037f, -.435f, -.043f, -.036f, .009f, parker, 12);
    pil(BK, Vec3(-.043f, -.032f, -.448f), Vec3(.008f, .009f, .030f), black, .002f, 3.5f, RX(-.30f));
    pil(MT, Vec3(-.042f, .016f, -.550f), Vec3(.009f, .025f, .017f), parker, .003f);
    // top rail + ribs
    pil(BK, Vec3(0, 0.078f, -0.535f), Vec3(0.040f, 0.014f, 0.46f), black, 0.004f, 4.0f);
    pil(BK, Vec3(0, 0.063f, -0.84f), Vec3(0.032f, 0.012f, 0.30f), black, 0.004f, 4.0f);
    for (int i = 0; i < 20; i++)
        pil(MT, Vec3(0, 0.088f, -0.300f - i * 0.0285f), Vec3(0.045f, 0.007f, 0.013f), parker, 0.002f, 3.0f);
    // charging handle, port cover, forward assist
    pil(BK, Vec3(0, 0.073f, -0.325f), Vec3(0.050f, 0.018f, 0.052f), black, 0.006f, 3.2f);
    pil(BK, Vec3(0.032f, 0.073f, -0.305f), Vec3(0.018f, 0.014f, 0.022f), black, 0.004f, 3.0f);
    pil(MT, Vec3(.047f, -.008f, -.480f), Vec3(.006f, .028f, .115f), parker, .002f, 3.8f, RZ(-.70f));   // open dust cover
    cylX(MT, 0.034f, -0.52f, 0.038f, 0.054f, 0.0085f, metal, 10, 0.002f);
    pil(BK, Vec3(0.0405f, -0.030f, -0.52f), Vec3(0.008f, 0.020f, 0.032f), black, 0.003f, 3.0f);   // mag release
    // Quad-rail handguard with a barrel visible through the gaps and removable tan side panels.
    cylz(MT, 0, .012f, -.655f, -1.135f, .012f, parker, 16);
    cylz(BK, 0, .012f, -.650f, -.683f, .044f, black, 20, .003f);
    for (int side : {-1, 1}) {
        pil(BK, Vec3(side * .031f, .012f, -.822f), Vec3(.014f, .052f, .292f), black, .005f);
        pil(TN, Vec3(side * .041f, .011f, -.825f), Vec3(.012f, .040f, .220f), tan, .004f);
        for (int i = 0; i < 9; i++)
            pil(TN, Vec3(side * .048f, .011f, -.735f - i * .022f), Vec3(.005f, .034f, .008f), tan * .72f, .0015f);
    }
    for (int i = 0; i < 6; i++) {
        float z = -0.715f - i * 0.043f;
        pil(BK, Vec3(0, .048f, z), Vec3(.061f, .015f, .023f), black, .002f);
        pil(BK, Vec3(0, -.025f, z), Vec3(.061f, .014f, .023f), black, .002f);
    }
    pil(BK, Vec3(0, -0.040f, -0.83f), Vec3(0.030f, 0.012f, 0.25f), black, 0.004f, 4.0f);
    // Stepped barrel, A-frame gas block/front sight and a recessed birdcage flash hider.
    cylz(MT, 0, 0.012f, -0.975f, -1.135f, 0.0135f, steel, 14);
    cylz(BK, 0, 0.012f, -0.985f, -1.025f, 0.0215f, black, 16, 0.003f);
    pil(BK, Vec3(0, 0.043f, -1.003f), Vec3(0.011f, 0.056f, 0.014f), black, 0.003f, 3.0f);
    pil(BK, Vec3(0, 0.032f, -1.003f), Vec3(0.026f, 0.014f, 0.030f), black, 0.004f, 3.0f);
    for (float z : {-1.020f, -.988f})
        tube(BK, {Vec3(0, .024f, z), Vec3(0, .071f, -1.003f)}, {.007f, .005f}, black, 8);
    cylY(BK, 0, -1.003f, .070f, .090f, .0035f, black, 10);
    cylz(BK, 0, 0.012f, -1.135f, -1.215f, 0.0235f, black, 18, 0.004f);
    cylz(MT, 0, 0.012f, -1.125f, -1.140f, 0.026f, metal, 18, 0.003f);
    for (int i = 0; i < 3; i++)
        pil(BK, Vec3(0.0, 0.012f, -1.155f - i * 0.022f), Vec3(0.048f, 0.007f, 0.009f), rubber, 0.002f, 3.0f);
    cylz(BK, 0, .012f, -1.216f, -1.219f, .0145f, rubber * .20f, 16);
    // Rail-mounted 3x prism optic: a continuous hollow bore, annular rims and
    // a compact ocular around the sight line at y .150. Glass is rendered separately.
    pil(BK, Vec3(0, .100f, -.492f), Vec3(.040f, .022f, .110f), black, .004f);
    for (float z : {-.455f, -.530f}) {
        pil(MT, Vec3(0, .113f, z), Vec3(.044f, .014f, .022f), parker, .003f);
        cylX(MT, .104f, z, -.027f, .027f, .0045f, metal, 12);
    }
    MeshBuilder housing;
    housing.addLathe({Vec2(.046f,-.360f), Vec2(.049f,-.378f), Vec2(.049f,-.417f),
        Vec2(.047f,-.447f), Vec2(.052f,-.495f), Vec2(.059f,-.525f), Vec2(.059f,-.550f),
        Vec2(.050f,-.550f), Vec2(.044f,-.495f), Vec2(.038f,-.447f),
        Vec2(.037f,-.417f), Vec2(.037f,-.360f), Vec2(.046f,-.360f)}, 48, black, Vec3(), false, .08f);
    const float slim = .70f;   // radius; the length behind the ocular is shortened too
    uint32_t base = (uint32_t)BK.vertices.size();
    for (Vertex v : housing.vertices) {
        v.pos = Vec3(v.pos.x*slim, .150f-v.pos.z*slim, -.360f+(v.pos.y+.360f)*.82f);
        v.normal = Vec3(v.normal.x, -v.normal.z, v.normal.y);
        BK.vertices.push_back(v);
    }
    for (uint32_t index : housing.indices) BK.indices.push_back(base+index);
    // Windage/elevation turrets stay outside the sight picture.
    cylY(BK, 0, -.470f, .181f, .199f, .010f, black, 20, .002f);
    cylX(BK, .150f, -.470f, .031f, .049f, .010f, black, 20, .002f);
    tube(TN,{Vec3(0,.183f,-.420f),Vec3(0,.185f,-.455f)}, {.0018f,.0018f},Vec3(.45f,.12f,.08f),10);
    // right hand on the pistol grip + camo forearm
    Vec3 hole(0.002f, -0.115f, -0.505f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.28f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// ---------------------------------------------------------------- M134 minigun
// The shallow reflex hood has a real open aperture. Its separate blended lens
// shares these chamfered corners, so no opaque disc can hide the sight picture.
Vec3 m134SightCorner(int index,float border,float z) {
    const float x=.037f+border,y=.030f+border,c=.006f;
    const Vec2 corners[]={{x,y-c},{x-c,y},{-x+c,y},{-x,y-c},
                          {-x,-y+c},{-x+c,-y},{x-c,-y},{x,-y+c}};
    const auto& p=corners[index&7];return {p.x,.225f+p.y,z};
}
void m134SightHood(MeshBuilder& b) {
    const Vec3 edge(.25f,.27f,.28f),inside(.085f,.090f,.092f);
    auto quad=[&](Vec3 a,Vec3 c,Vec3 d,Vec3 e,Vec3 tint){
        b.addQuad(a,c,d,e,normalize(cross(c-a,d-a)),{0,0},{1,0},{1,1},{0,1},tint);
    };
    for(int i=0;i<8;i++) {
        const Vec3 ir=m134SightCorner(i,0,-.330f),jr=m134SightCorner(i+1,0,-.330f);
        const Vec3 fr=m134SightCorner(i,.005f,-.330f),gr=m134SightCorner(i+1,.005f,-.330f);
        const Vec3 ia=m134SightCorner(i,0,-.348f),ja=m134SightCorner(i+1,0,-.348f);
        const Vec3 fa=m134SightCorner(i,.005f,-.348f),ga=m134SightCorner(i+1,.005f,-.348f);
        quad(fr,gr,jr,ir,edge);quad(ga,fa,ia,ja,BLACK);
        quad(fa,ga,gr,fr,BLACK);quad(ir,jr,ja,ia,inside);
    }
}
void buildM134(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 metal = METAL, black = BLACK, steel = STEEL;
    // Gear housing: a slim drum with a stepped rear cover, so the gun reads as a
    // machine from behind instead of one fat cylinder.
    cylz(MT, 0, 0.0f, -0.315f, -0.68f, 0.066f, metal, 32, 0.006f);
    cylz(BK, 0, 0.0f, -0.290f, -0.32f, 0.057f, black * 1.35f, 32, 0.005f);
    cylz(MT, 0, 0.0f, -0.268f, -0.295f, 0.034f, metal * 1.1f, 24, 0.005f);                       // rear bearing cap
    for (int i = 0; i < 6; i++) { float a = i * PI / 3 + PI / 6; cylz(MT, std::cos(a) * .0465f, std::sin(a) * .0465f, -.285f, -.294f, .0055f, steel * .8f, 12, .001f); }
    for (int i = 0; i < 4; i++) cylz(BK, 0, 0.0f, -0.36f - i * 0.065f, -0.372f - i * 0.065f, 0.0700f, black, 32, 0.002f);   // cooling rings
    cylz(MT, 0, 0.0f, -0.68f, -0.715f, 0.075f, metal * 0.9f, 32, 0.006f);                       // front bulkhead
    // electric motor housing under the receiver
    pil(BK, Vec3(0, -0.080f, -0.47f), Vec3(0.096f, 0.068f, 0.24f), black, 0.014f, 3.6f);
    // One machined pedestal carries the reflex sight. It replaces the carry handle and
    // its four-legged bridge, which stood in the view like a table.
    arsenal_hard::slab(MT,{{-.330f,.046f},{-.338f,.168f},{-.350f,.184f},{-.418f,.184f},{-.436f,.150f},{-.480f,.080f},{-.500f,.046f}},-.013f,.013f,metal*.80f,.004f);
    arsenal_hard::slab(BK,{{-.352f,.074f},{-.356f,.150f},{-.402f,.150f},{-.436f,.074f}},-.0142f,.0142f,black,.001f);
    arsenal_hard::plate(MT,{0,.062f,-.410f},{.044f,.018f,.190f},metal,.004f);
    arsenal_hard::plate(BK,{0,.186f,-.380f},{.052f,.012f,.086f},black,.003f);
    for(int side:{-1,1})cylX(MT,.186f,-.380f,side*.024f,side*.032f,.007f,steel*.55f,14);
    m134SightHood(BK);
    // Battery, windage screw and brightness buttons sit outside the window.
    cylX(BK,.221f,-.340f,.040f,.064f,.010f,black,16,.002f);
    cylX(MT,.221f,-.340f,.062f,.066f,.007f,metal,12);
    for(float y:{.212f,.230f})pil(MT,{-.046f,y,-.340f},{.008f,.007f,.010f},metal*.75f,.001f);
    // ammo box + feed chute
    // (the box itself is the separate magazine mesh, see buildViewMagazine)
    tube(TN, {Vec3(0.048f, -0.130f, -0.46f), Vec3(0.088f, -0.080f, -0.455f), Vec3(0.098f, -0.015f, -0.445f),
              Vec3(0.082f, 0.040f, -0.435f), Vec3(0.044f, 0.058f, -0.43f)},
         {0.018f, 0.018f, 0.018f, 0.018f, 0.017f}, TANC * 1.1f, 12);
    for (int i = 0; i < 9; i++) {
        float f = i / 8.0f;
        Vec3 c = lerp(Vec3(0.090f, -0.075f, -0.455f), Vec3(0.082f, 0.040f, -0.435f), f);
        c.x += .010f * std::sin(f * PI);
        pil(MT, c + Vec3(0.014f, 0, 0), Vec3(0.008f, 0.010f, 0.044f), BRASS * 0.8f, 0.002f, 3.0f);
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
    const float R = 0.043f;
    cylz(m, 0, 0, 0.0f, -0.60f, 0.022f, dark, 16);
    for (int i = 0; i < 6; i++) {
        float a = (float)i / 6.0f * 2.0f * PI;
        float bx = std::cos(a) * R, by = std::sin(a) * R;
        cylz(m, bx, by, -0.01f, -0.62f, 0.0130f, steel, 16);
        cylz(m, bx, by, -0.60f, -0.635f, 0.0160f, dark, 16, 0.003f);
        cylz(m, bx, by, -0.634f, -0.6355f, 0.0085f, Vec3(0.03f, 0.03f, 0.03f), 10);
    }
    float zs[3] = {-0.02f, -0.30f, -0.58f};
    for (int i = 0; i < 3; i++) cylz(m, 0, 0, zs[i], zs[i] - (i == 0 ? 0.040f : 0.022f), 0.0605f, i == 2 ? blue : dark, 28, 0.004f);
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
    for (int i = 0; i < 4; i++)                                                                          // muzzle brake ports + barrel fluting
        for (int sd : {-1, 1}) pil(BK, Vec3(sd * 0.0212f, 0.022f, -1.234f - i * 0.010f), Vec3(0.004f, 0.012f, 0.005f), Vec3(0.02f, 0.02f, 0.02f), 0.0005f, 3.0f);
    for (int i = 0; i < 5; i++) pil(MT, Vec3(0, 0.0402f, -0.70f - i * 0.04f), Vec3(0.004f, 0.003f, 0.025f), steel * 0.6f, 0.0005f, 3.0f);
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
    // (both hands are separate meshes now - buildViewHand for the pommel hand, buildViewHandKatanaR for the guard hand - so the arms follow with IK)
    (void)GL; (void)SL;
}

// right hand of the katana: on the tsuka just behind the tsuba. Hole centre at the origin; viewmodel.cpp places it at KATANA_RIGHT_Z.
// The fist is smaller than the rifle hand (s 0.82 instead of 1.22): the finger ring has to close around a ~4 cm handle, not a 10 cm handguard.
void katanaRightHandImpl(MeshBuilder& glove, MeshBuilder& sleeve) {
    float s = 0.82f;
    Vec3 armD = normalize(Vec3(0.55f, -0.78f, 0.0f));
    addFist(glove, sleeve, armD * (0.075f * s), Vec3(0, 0, 1), armD, s, normalize(Vec3(0.30f, -0.80f, 0.50f)), 1.05f);
}

// ================================================================ additional weapons (5..9)
const Vec3 WOOD(0.34f, 0.18f, 0.085f), OLIVE(0.30f, 0.33f, 0.20f), SHELLRED(0.62f, 0.10f, 0.08f);

// ---------------------------------------------------------------- SPAS-12 (pump; fore-end slide is vmExtra[5], muzzle z -1.10)
void buildSPAS(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 steel = STEEL, metal = METAL, black = BLACK;
    // folding skeleton stock: butt plate, cheek tube, strut
    exz(BK, {Sec(0.02f, .030f, .066f, 0, -0.014f, 3.0f), Sec(0.06f, .024f, .052f, 0, -0.010f, 3.0f), Sec(0.14f, .018f, .036f, 0, 0.0f, 3.0f),
             Sec(0.22f, .020f, .040f, 0, 0.0f, 3.0f)}, black, 20);
    pil(BK, Vec3(0, -0.014f, -0.014f), Vec3(0.060f, 0.118f, 0.018f), black, 0.008f, 3.4f);
    tube(BK, {Vec3(0, -0.030f, -0.04f), Vec3(0, -0.050f, -0.13f), Vec3(0, -0.040f, -0.22f)}, {0.011f, 0.010f, 0.010f}, black, 10);
    // receiver, heat shield, barrel, tube magazine
    exz(BK, {Sec(0.20f, .034f, .046f, 0, 0.010f, 3.2f), Sec(0.23f, .038f, .050f, 0, 0.010f, 3.2f), Sec(0.56f, .038f, .050f, 0, 0.010f, 3.2f),
             Sec(0.60f, .030f, .042f, 0, 0.008f, 3.2f)}, black, 22);
    pil(MT, Vec3(0.0385f, 0.028f, -0.42f), Vec3(0.008f, 0.030f, 0.090f), metal, 0.003f, 3.4f);       // ejection port
    pil(BK, Vec3(0, -0.044f, -0.42f), Vec3(0.032f, 0.012f, 0.090f), DARK, 0.004f, 3.2f);               // loading port
    cylz(MT, 0, 0.034f, -0.58f, -1.05f, 0.0160f, steel, 16);
    cylz(BK, 0, 0.034f, -0.60f, -0.90f, 0.0205f, black, 18, 0.004f);                                    // vented heat shield
    for (int i = 0; i < 8; i++) pil(MT, Vec3(0, 0.0545f, -0.64f - i * 0.034f), Vec3(0.020f, 0.004f, 0.016f), metal * 0.5f, 0.001f, 3.0f);
    cylz(MT, 0, -0.006f, -0.60f, -1.00f, 0.0155f, metal, 16);                                           // tube magazine
    cylz(BK, 0, -0.006f, -0.99f, -1.015f, 0.0185f, black, 16, 0.002f);
    cylz(BK, 0, 0.034f, -1.05f, -1.10f, 0.0215f, black, 18, 0.004f);                                    // muzzle
    for (int i = 0; i < 4; i++)                                                                          // muzzle teeth + heat-shield side vents
        pil(BK, Vec3(0, 0.0545f, -1.055f - i * 0.011f), Vec3(0.012f, 0.004f, 0.005f), Vec3(0.02f, 0.02f, 0.02f), 0.0004f, 3.0f);
    for (int i = 0; i < 6; i++) for (int sd : {-1, 1})
        pil(MT, Vec3(sd * 0.0208f, 0.034f, -0.64f - i * 0.04f), Vec3(0.003f, 0.012f, 0.020f), metal * 0.4f, 0.0006f, 3.0f);
    // iron sights: ghost ring rear, post between two ears in front (sight line y .100)
    pil(BK, Vec3(0, .062f, -.28f), Vec3(.030f, .012f, .034f), black, .003f, 3.2f);
    pil(BK, Vec3(0, .074f, -.28f), Vec3(.010f, .022f, .012f), black, .002f, 3.0f);
    for (int i = 0; i < 20; i++) {
        const float t = i * PI / 10, u = (i + 1) * PI / 10;
        tube(BK, {Vec3(std::cos(t) * .0150f, .100f + std::sin(t) * .0150f, -.28f), Vec3(std::cos(u) * .0150f, .100f + std::sin(u) * .0150f, -.28f)},
             {.0030f, .0030f}, black, 8);
    }
    pil(BK, Vec3(0, .058f, -1.03f), Vec3(.022f, .012f, .030f), black, .003f, 3.0f);
    pil(MT, Vec3(0, .078f, -1.03f), Vec3(.0042f, .040f, .006f), metal, .001f, 3.0f);      // front post (top y .098)
    for (int sd : {-1, 1}) pil(BK, Vec3(sd * .0115f, .082f, -1.03f), Vec3(.0035f, .044f, .016f), black, .001f, 3.0f, RZ(sd * -.14f));
    // receiver detail: top ridges, side rails, pins and the charging handle
    for (int i = 0; i < 9; i++) pil(MT, Vec3(0, .0615f, -.33f - i * .024f), Vec3(.026f, .004f, .011f), metal * .8f, .001f, 3.0f);
    for (int sd : {-1, 1}) {
        pil(MT, Vec3(sd * .0372f, .030f, -.33f), Vec3(.004f, .006f, .16f), metal * .9f, .001f, 3.4f);
        pil(MT, Vec3(sd * .0372f, -.012f, -.40f), Vec3(.004f, .005f, .30f), metal * .55f, .001f, 3.4f);
        for (float z : {-.25f, -.36f, -.54f}) cylX(MT, -.022f, z, sd * .035f, sd * .0395f, .0050f, steel * 1.3f, 10);
    }
    cylX(MT, .030f, -.47f, .036f, .060f, .0070f, steel * 1.4f, 10, .002f);
    // pistol grip + trigger guard
    pil(BK, Vec3(0, -0.100f, -0.405f), Vec3(0.040f, 0.140f, 0.062f), black, 0.014f, 3.2f, RX(-0.28f));
    pil(BK, Vec3(0, -0.060f, -0.45f), Vec3(0.036f, 0.030f, 0.12f), black, 0.008f, 3.2f);
    tube(BK, {Vec3(0, -0.060f, -0.52f), Vec3(0, -0.098f, -0.505f), Vec3(0, -0.104f, -0.462f), Vec3(0, -0.070f, -0.43f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    // right hand on the grip, index on the trigger
    Vec3 hole(0.002f, -0.110f, -0.395f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.28f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// pump fore-end, origin at its rear end; slides back (+Z) when racked
void buildSPASForend(MeshBuilder& m) {
    Vec3 black = BLACK;
    exz(m, {Sec(0.0f, .034f, .033f, 0, -0.012f, 2.8f), Sec(0.01f, .0385f, .0375f, 0, -0.012f, 2.8f), Sec(0.22f, .0385f, .0375f, 0, -0.012f, 2.8f),
            Sec(0.235f, .034f, .033f, 0, -0.012f, 2.8f)}, black, 22);
    for (int i = 0; i < 9; i++) cylz(m, 0, -0.012f, -(0.025f + i * 0.020f), -(0.032f + i * 0.020f), 0.0398f, BLACK * 0.55f, 22);   // grip ribs
    cylz(m, 0, -0.012f, -0.0f, -0.012f, 0.0405f, METAL * 0.8f, 22);
}

// RPG-7 tube and exposed HEAT rocket, with full gun-space action coordinates.
void buildRpgRocket(MeshBuilder& m) {
    const Vec3 olive(.33f,.39f,.16f);
    exz(m,{Sec(.59f,.019f,.019f,0,.04f),Sec(.70f,.020f,.020f,0,.04f),
           Sec(.76f,.066f,.066f,0,.04f),Sec(.81f,.074f,.074f,0,.04f),
           Sec(.91f,.050f,.050f,0,.04f),Sec(1.025f,.008f,.008f,0,.04f)},olive,28);
    cylz(m,0,.04f,-1.025f,-1.045f,.009f,METAL,16);
    cylz(m,0,.04f,-.78f,-.792f,.075f,olive*.67f,28);
}
void buildRpg(MeshBuilder* b) {
    auto& mt=b[VMM_METAL];auto& wood=b[VMM_TAN];auto& bk=b[VMM_BLACK];
    const Vec3 steel(.32f,.35f,.30f), walnut(.46f,.26f,.12f);
    cylz(mt,0,.04f,.32f,-.68f,.032f,steel,28);
    exz(mt,{Sec(-.32f,.066f,.066f,0,.04f),Sec(-.25f,.040f,.040f,0,.04f),Sec(-.17f,.033f,.033f,0,.04f)},steel,28);
    cylz(bk,0,.04f,.321f,.324f,.052f,BLACK*.45f,28);
    cylz(wood,0,.04f,.08f,-.35f,.040f,walnut,24);
    for(float z:{.075f,-.35f,-.65f})cylz(bk,0,.04f,z,z-.013f,.043f,DARK,24);
    pil(wood,{0,-.110f,-.385f},{.042f,.150f,.064f},walnut,.009f,3.2f,RX(-.28f));
    pil(wood,{0,-.09f,-.64f},{.040f,.13f,.05f},walnut,.009f);
    tube(bk,{{0,-.035f,-.46f},{0,-.105f,-.46f},{0,-.105f,-.405f},{0,-.04f,-.39f}},
         {.004f,.004f,.004f,.004f},DARK,8);
    for(float z:{-.34f,-.65f}) {
        pil(bk,{-.016f,.103f,z},{.009f,.065f,.014f},DARK,.001f);
        pil(bk,{.016f,.103f,z},{.009f,.065f,.014f},DARK,.001f);
        pil(bk,{0,.135f,z},{.040f,.008f,.014f},DARK,.001f);
    }
    pil(mt,{0,.118f,-.65f},{.003f,.027f,.006f},STEEL,.001f);
    for(int i=0;i<5;i++)pil(mt,{.0405f,.04f,-.10f-i*.026f},{.001f,.004f,.018f},walnut*1.8f,.0003f);
}

// ---------------------------------------------------------------- M320 launcher (break-open barrel is vmExtra[6], hinge at z -0.52)
void buildM320(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 black = BLACK, metal = METAL;
    // stock + receiver
    // The stock stays low: it lies right under the eye when aiming.
    exz(TN, {Sec(0.02f, .024f, .052f, 0, -0.034f, 3.0f), Sec(0.10f, .024f, .046f, 0, -0.026f, 3.0f), Sec(0.22f, .026f, .042f, 0, -0.008f, 3.0f),
             Sec(0.32f, .028f, .044f, 0, 0.0f, 3.0f)}, TANC * 0.85f, 20);
    pil(BK, Vec3(0, -0.034f, -0.012f), Vec3(0.050f, 0.108f, 0.020f), black, 0.008f, 3.4f);
    exz(BK, {Sec(0.30f, .036f, .050f, 0, 0.004f, 3.2f), Sec(0.33f, .040f, .054f, 0, 0.004f, 3.2f), Sec(0.50f, .040f, .054f, 0, 0.004f, 3.2f),
             Sec(0.535f, .036f, .050f, 0, 0.004f, 3.2f)}, black, 22);
    pil(MT, Vec3(0.041f, 0.010f, -0.43f), Vec3(0.008f, 0.040f, 0.060f), metal, 0.003f, 3.2f);          // latch
    // hinge block at the front of the receiver
    cylX(MT, 0.004f, -0.52f, -0.045f, 0.045f, 0.012f, metal, 14, 0.002f);
    // pistol grip + guard
    pil(BK, Vec3(0, -0.110f, -0.385f), Vec3(0.042f, 0.150f, 0.064f), black, 0.014f, 3.2f, RX(-0.28f));
    pil(BK, Vec3(0, -0.062f, -0.43f), Vec3(0.038f, 0.034f, 0.12f), black, 0.008f, 3.2f);
    tube(BK, {Vec3(0, -0.064f, -0.50f), Vec3(0, -0.100f, -0.488f), Vec3(0, -0.108f, -0.440f), Vec3(0, -0.074f, -0.412f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    // flip-up leaf sight on the receiver (rear of the sight line, top y 0.126)
    pil(BK, Vec3(0, 0.060f, -0.36f), Vec3(0.030f, 0.012f, 0.050f), black, 0.003f, 3.2f);
    pil(BK, Vec3(0.011f, 0.092f, -0.36f), Vec3(0.006f, 0.068f, 0.010f), black, 0.002f, 3.0f);
    pil(BK, Vec3(-0.011f, 0.092f, -0.36f), Vec3(0.006f, 0.068f, 0.010f), black, 0.002f, 3.0f);
    // right hand on the pistol grip
    Vec3 hole(0.002f, -0.112f, -0.380f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.28f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// break-open barrel assembly, origin at the hinge (0, 0.004, -0.52); extends toward -Z, muzzle at -0.40 (world z -0.92)
void buildM320Barrel(MeshBuilder& m) {
    Vec3 black = BLACK, metal = METAL, steel = STEEL;
    cylz(m, 0, 0.006f, -0.01f, -0.40f, 0.0285f, steel * 0.8f, 24, 0.004f);                    // 40mm tube
    cylz(m, 0, 0.006f, -0.01f, -0.06f, 0.0345f, metal, 24, 0.004f);                           // breech block
    cylz(m, 0, 0.006f, -0.395f, -0.42f, 0.0320f, black, 24, 0.004f);                           // muzzle collar
    pil(m, Vec3(0, 0.036f, -0.20f), Vec3(0.016f, 0.010f, 0.30f), black, 0.003f, 3.4f);        // top rail
    pil(m, Vec3(0, 0.079f, -0.385f), Vec3(0.007f, 0.086f, 0.012f), black, 0.002f, 3.0f);      // front post (top y ~0.126)
    // vertical foregrip under the barrel (the left hand holds it)
    pil(m, Vec3(0, -0.062f, -0.20f), Vec3(0.034f, 0.090f, 0.040f), black, 0.010f, 3.2f);
    pil(m, Vec3(0, -0.020f, -0.20f), Vec3(0.030f, 0.020f, 0.07f), metal, 0.005f, 3.2f);
}

// ---------------------------------------------------------------- MP7 (red dot, folded stock; muzzle z -0.76)
void buildMP7(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 black = BLACK, metal = METAL, steel = STEEL;
    // retracted stock
    tube(BK, {Vec3(0, 0.014f, -0.02f), Vec3(0, 0.014f, -0.12f), Vec3(0, 0.014f, -0.19f)}, {0.0085f, 0.0085f, 0.0085f}, black, 10);
    pil(BK, Vec3(0, -0.004f, -0.014f), Vec3(0.034f, 0.074f, 0.016f), black, 0.006f, 3.4f);
    // body (top rail + slab sides)
    exz(BK, {Sec(0.19f, .024f, .034f, 0, 0.004f, 3.4f), Sec(0.22f, .030f, .040f, 0, 0.004f, 3.4f), Sec(0.52f, .030f, .040f, 0, 0.004f, 3.4f),
             Sec(0.55f, .025f, .034f, 0, 0.004f, 3.4f)}, black, 20);
    pil(BK, Vec3(0, 0.048f, -0.37f), Vec3(0.032f, 0.010f, 0.34f), black, 0.003f, 4.0f);
    for (int i = 0; i < 12; i++) pil(MT, Vec3(0, 0.056f, -0.22f - i * 0.026f), Vec3(0.034f, 0.005f, 0.011f), metal * 0.5f, 0.001f, 3.0f);
    pil(MT, Vec3(0.0305f, 0.020f, -0.30f), Vec3(0.005f, 0.014f, 0.040f), metal, 0.002f, 3.0f);        // ejection port
    // grip, trigger guard, foregrip
    pil(BK, Vec3(0, -0.090f, -0.285f), Vec3(0.038f, 0.130f, 0.056f), black, 0.012f, 3.2f, RX(-0.20f));
    pil(BK, Vec3(0, -0.032f, -0.31f), Vec3(0.034f, 0.026f, 0.10f), black, 0.006f, 3.2f);
    tube(BK, {Vec3(0, -0.034f, -0.37f), Vec3(0, -0.066f, -0.358f), Vec3(0, -0.070f, -0.325f), Vec3(0, -0.046f, -0.305f)},
         {0.0040f, 0.0040f, 0.0040f, 0.0040f}, black, 8);
    pil(BK, Vec3(0, -0.062f, -0.50f), Vec3(0.028f, 0.090f, 0.034f), black, 0.010f, 3.2f);
    // Exposed barrel and threaded collar; the selected suppressor is a separate shared part.
    cylz(MT, 0, 0.010f, -0.55f, -0.744f, 0.0105f, steel, 14);
    cylz(BK, 0, 0.010f, -0.738f, -0.76f, 0.014f, black, 18, 0.002f);
    for (int i = 0; i < 4; i++) pil(BK, Vec3(0, -0.078f, -0.510f + i * 0.0 - 0.0f + (i - 1.5f) * 0.012f), Vec3(0.030f, 0.004f, 0.005f), Vec3(0.05f, 0.05f, 0.055f), 0.0008f, 3.0f);   // foregrip ribs
    // Hollow red-dot housing: continuous outer wall, annular lips and an inward-facing bore.
    // The mount stays below the opening; glass is drawn separately from vmExtra[7].
    pil(BK, Vec3(0, 0.057f, -0.30f), Vec3(0.036f, 0.008f, 0.10f), black, 0.003f, 3.4f);
    MeshBuilder housing;
    housing.addLathe({Vec2(.028f, -.378f), Vec2(.0305f, -.364f), Vec2(.0305f, -.222f),
                      Vec2(.028f, -.205f), Vec2(.0245f, -.205f), Vec2(.0245f, -.378f), Vec2(.028f, -.378f)},
                     32, black, Vec3(), false, .08f);
    uint32_t base = (uint32_t)BK.vertices.size();
    for (Vertex v : housing.vertices) {
        v.pos = Vec3(v.pos.x, .087f - v.pos.z, v.pos.y);
        v.normal = Vec3(v.normal.x, -v.normal.z, v.normal.y);
        BK.vertices.push_back(v);
    }
    for (uint32_t index : housing.indices) BK.indices.push_back(base + index);
    // right hand
    Vec3 hole(0.002f, -0.082f, -0.282f);
    Vec3 armD = normalize(Vec3(0.38f, -0.34f, 0.86f));
    float s = 1.14f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.20f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// ---------------------------------------------------------------- AK-47 (wood furniture, irons; muzzle z -1.21)
void buildAK(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    Vec3 black = BLACK, metal = METAL, steel = STEEL;
    // wood stock + butt plate
    exz(TN, {Sec(0.02f, .028f, .064f, 0, -0.016f, 3.0f), Sec(0.10f, .028f, .058f, 0, -0.014f, 3.0f), Sec(0.22f, .026f, .046f, 0, -0.008f, 3.0f),
             Sec(0.30f, .027f, .040f, 0, 0.0f, 3.0f)}, WOOD, 22);
    pil(BK, Vec3(0, -0.016f, -0.012f), Vec3(0.058f, 0.128f, 0.018f), black, 0.008f, 3.4f);
    // stamped receiver with dust cover ribs
    exz(BK, {Sec(0.29f, .026f, .028f, 0, 0.008f, 4.0f), Sec(0.32f, .028f, .030f, 0, 0.008f, 4.0f), Sec(0.69f, .028f, .030f, 0, 0.008f, 4.0f),
             Sec(0.70f, .026f, .028f, 0, 0.008f, 4.0f)}, black, 22);
    exz(MT, {Sec(0.34f, .018f, .016f, 0, 0.042f, 2.2f), Sec(0.37f, .0225f, .021f, 0, 0.040f, 2.2f), Sec(0.63f, .0225f, .021f, 0, 0.040f, 2.2f),
             Sec(0.66f, .019f, .017f, 0, 0.040f, 2.2f)}, metal * .85f, 22);                                   // dust cover
    for (int i = 0; i < 4; i++) pil(MT, Vec3(0, 0.0610f, -0.39f - i * 0.065f), Vec3(0.030f, 0.0035f, 0.010f), metal * 1.25f, 0.001f, 3.0f);
    for (int sd : {-1, 1}) for (float z : {-.34f, -.45f, -.60f, -.66f}) cylX(MT, -.004f, z, sd * .026f, sd * .0295f, .0040f, steel * 1.3f, 8);
    pil(BK, Vec3(0, -0.030f, -0.47f), Vec3(0.052f, 0.054f, 0.34f), black, 0.010f, 3.6f);          // lower receiver
    pil(BK, Vec3(0, -0.078f, -0.575f), Vec3(0.048f, 0.062f, 0.100f), black, 0.010f, 3.6f);        // magwell
    pil(TN, Vec3(0, -0.118f, -0.455f), Vec3(0.040f, 0.135f, 0.058f), WOOD, 0.014f, 3.2f, RX(-0.30f));   // grip
    tube(BK, {Vec3(0, -0.060f, -0.535f), Vec3(0, -0.098f, -0.52f), Vec3(0, -0.104f, -0.49f), Vec3(0, -0.076f, -0.465f)},
         {0.0045f, 0.0045f, 0.0045f, 0.0045f}, black, 8);
    pil(MT, Vec3(0.0285f, 0.020f, -0.46f), Vec3(0.006f, 0.030f, 0.100f), metal, 0.003f, 3.4f);    // ejection port / charging slot
    cylX(MT, 0.030f, -0.50f, 0.028f, 0.052f, 0.0085f, metal, 10, 0.002f);                          // charging handle
    // handguards (wood), gas tube, barrel
    exz(TN, {Sec(0.70f, .034f, .029f, 0, -0.004f, 3.2f), Sec(0.99f, .031f, .026f, 0, -0.004f, 3.2f)}, WOOD, 20);
    pil(TN, Vec3(0, 0.040f, -0.855f), Vec3(0.054f, 0.020f, 0.29f), WOOD, 0.008f, 3.2f);
    cylz(MT, 0, 0.050f, -0.70f, -1.02f, 0.0115f, metal, 14);
    cylz(MT, 0, 0.012f, -0.97f, -1.15f, 0.0128f, steel, 14);
    pil(BK, Vec3(0, 0.034f, -1.00f), Vec3(0.030f, 0.030f, 0.040f), black, 0.004f, 3.2f);         // gas block
    pil(BK, Vec3(0, 0.066f, -1.015f), Vec3(0.009f, 0.052f, 0.012f), black, 0.003f, 3.0f);        // front post (top y 0.092)
    cylz(BK, 0, 0.012f, -1.15f, -1.21f, 0.0185f, black, 18, 0.004f);                              // muzzle brake
    for (int i = 0; i < 7; i++) {                       // handguard cooling slots (dark recesses on both flanks) + muzzle brake ports
        float z = -0.74f - i * 0.036f;
        for (int sd : {-1, 1}) pil(BK, Vec3(sd * 0.0285f, -0.004f, z), Vec3(0.003f, 0.016f, 0.020f), black * 0.5f, 0.0008f, 3.0f);
    }
    for (int i = 0; i < 3; i++) {
        float z = -1.163f - i * 0.016f;
        for (int sd : {-1, 1}) pil(BK, Vec3(sd * 0.0188f, 0.012f, z), Vec3(0.003f, 0.016f, 0.006f), Vec3(0.02f, 0.02f, 0.02f), 0.0005f, 3.0f);
    }
    pil(MT, Vec3(0, 0.0455f, -1.00f), Vec3(0.012f, 0.004f, 0.030f), metal, 0.001f, 3.0f);                // gas block sight base
    // rear tangent sight with ears (top y ~0.090)
    pil(BK, Vec3(0, 0.068f, -0.62f), Vec3(0.036f, 0.020f, 0.070f), black, 0.004f, 3.2f);
    pil(BK, Vec3(0.012f, 0.082f, -0.64f), Vec3(0.008f, 0.016f, 0.014f), black, 0.002f, 3.0f);
    pil(BK, Vec3(-0.012f, 0.082f, -0.64f), Vec3(0.008f, 0.016f, 0.014f), black, 0.002f, 3.0f);
    // right hand
    Vec3 hole(0.002f, -0.125f, -0.452f);
    Vec3 armD = normalize(Vec3(0.40f, -0.36f, 0.84f));
    float s = 1.22f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.96f, -0.28f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true);
}

// Machined octagonal sections keep broad planar reflections and narrow bevels.
// The handgun's upper must not use the smooth squircle loft used for soft grips.
void deaglePrism(MeshBuilder& m, const Vec3& center, const Vec3& size, float corner,
                 const Vec3& color, float endBevel = .0012f) {
    const float w=size.x*.5f, h=size.y*.5f, z=size.z*.5f;
    const float e=std::min(endBevel,std::min(w,h)*.3f);
    const float zs[]={center.z-z,center.z-z+e,center.z+z-e,center.z+z};
    Vec3 p[4][8];
    for(int k=0;k<4;k++) {
        const float inset=(k==0||k==3)?e:0;
        const float a=w-inset,b=h-inset,c=std::min(corner,std::min(a,b)*.8f);
        const Vec2 ring[]={{-a+c,-b},{a-c,-b},{a,-b+c},{a,b-c},{a-c,b},{-a+c,b},{-a,b-c},{-a,-b+c}};
        for(int i=0;i<8;i++)p[k][i]=center+Vec3(ring[i].x,ring[i].y,zs[k]-center.z);
    }
    for(int k=0;k<3;k++)for(int i=0;i<8;i++) {
        const int j=(i+1)%8;
        const Vec3 n=normalize(cross(p[k][j]-p[k][i],p[k+1][i]-p[k][i]));
        const uint32_t base=(uint32_t)m.vertices.size();
        const float u=i*.125f,v=j==0?1.f:j*.125f;
        m.vertices.push_back({p[k][i],n,{u,zs[k]/.35f},color});
        m.vertices.push_back({p[k][j],n,{v,zs[k]/.35f},color});
        m.vertices.push_back({p[k+1][j],n,{v,zs[k+1]/.35f},color});
        m.vertices.push_back({p[k+1][i],n,{u,zs[k+1]/.35f},color});
        addTriFix(m,base,base+1,base+2);addTriFix(m,base,base+2,base+3);
    }
    for(int k : {0,3}) {
        const Vec3 n(0,0,k==0?-1.f:1.f);
        const uint32_t base=(uint32_t)m.vertices.size();
        m.vertices.push_back({{center.x,center.y,zs[k]},n,{.5f,.5f},color});
        for(int i=0;i<8;i++)m.vertices.push_back({p[k][i],n,{.5f+(p[k][i].x-center.x)/.35f,.5f+(p[k][i].y-center.y)/.35f},color});
        for(int i=0;i<8;i++)addTriFix(m,base,base+1+i,base+1+(i+1)%8);
    }
}

// Desert Eagle: the polygonal barrel/front sight are fixed; only the breech,
// rear sight and lower slide rails reciprocate in vmExtra[9]. Muzzle z=-.575.
void buildDeagle(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    const Vec3 steel(.65f,.69f,.74f), polished(.82f,.86f,.91f), dark(.035f,.039f,.044f), grip(.14f,.145f,.15f);
    deaglePrism(MT,{0,-.005f,-.306f},{.050f,.039f,.320f},.006f,steel);
    pil(MT,{0,-.019f,-.162f},{.050f,.044f,.062f},steel,.005f,4.f);
    // Stainless grip frame and backstrap remain visible around the black panels.
    pil(MT,{0,-.073f,-.192f},{.045f,.111f,.078f},steel,.008f,3.8f,RX(-.34f));
    for(int side : {-1,1}) {
        pil(BK,{side*.0233f,-.075f,-.191f},{.006f,.095f,.065f},grip,.004f,3.8f,RX(-.34f));
        for(int screw=0;screw<2;screw++) {
            const float y=-.044f-screw*.058f,z=-.181f+screw*.020f;
            cylX(MT,y,z,side*.0246f,side*.0274f,.0034f,polished,12);
            pil(BK,{side*.0275f,y,z},{.001f,.0012f,.0045f},dark,.0003f,3.f);
        }
        // A small inset medallion; the surrounding texture supplies fine checkering.
        cylX(MT,-.073f,-.188f,side*.026f,side*.027f,.0060f,steel*.74f,16);
        pil(BK,{side*.0275f,-.073f,-.188f},{.0008f,.0032f,.0075f},dark,.0005f,3.f);
    }
    // Squared guard with a genuine open trigger space, and a curved metal trigger.
    tube(MT,{{0,-.021f,-.307f},{0,-.053f,-.298f},{0,-.059f,-.281f},{0,-.059f,-.244f},{0,-.037f,-.220f}},
         {.0045f,.0045f,.0045f,.0045f,.0045f},steel,10);
    tube(MT,{{0,-.022f,-.257f},{0,-.036f,-.260f},{0,-.043f,-.252f}},
         {.0034f,.0034f,.0030f},polished,10);
    // Fixed, faceted barrel shroud: the characteristic long upper and raised rib.
    deaglePrism(MT,{0,.0425f,-.4415f},{.056f,.057f,.259f},.0085f,polished);
    deaglePrism(MT,{0,.0768f,-.441f},{.016f,.011f,.240f},.0022f,steel,.0008f);
    for(int i=0;i<3;i++)pil(BK,{0,.0825f,-.372f-i*.027f},{.0165f,.0012f,.0032f},dark,.0003f,3.f);
    // Fixed chamber is revealed when the rear slide recoils; its recess has depth.
    deaglePrism(MT,{0,.0425f,-.292f},{.037f,.038f,.040f},.005f,steel*.86f);
    deaglePrism(BK,{0,.040f,-.269f},{.032f,.024f,.009f},.003f,dark,.0005f);
    deaglePrism(MT,{0,-.0015f,-.475f},{.033f,.016f,.175f},.004f,steel*.86f);
    // Muzzle crown is an actual annulus with a recessed, dark bore, not a white cap.
    const int boreSegments=24;
    for(int i=0;i<boreSegments;i++) {
        const float a=i*2*PI/boreSegments,b=(i+1)*2*PI/boreSegments;
        const Vec3 oa(std::cos(a)*.0128f,.0425f+std::sin(a)*.0128f,-.575f);
        const Vec3 ob(std::cos(b)*.0128f,.0425f+std::sin(b)*.0128f,-.575f);
        const Vec3 ia(std::cos(a)*.0094f,.0425f+std::sin(a)*.0094f,-.575f);
        const Vec3 ib(std::cos(b)*.0094f,.0425f+std::sin(b)*.0094f,-.575f);
        MT.addQuad(oa,ia,ib,ob,{0,0,-1},{0,0},{0,1},{1,1},{1,0},polished);
        const Vec3 n=-normalize(Vec3(std::cos((a+b)*.5f),std::sin((a+b)*.5f),0));
        // Join the projecting crown to the shroud, including its outer wall.
        MT.addQuad(ob,ob+Vec3(0,0,.0045f),oa+Vec3(0,0,.0045f),oa,-n,{0,0},{0,1},{1,1},{1,0},polished);
        BK.addQuad(ia,ia+Vec3(0,0,.003f),ib+Vec3(0,0,.003f),ib,n,{0,0},{0,1},{1,1},{1,0},dark);
    }
    cylz(BK,0,.0425f,-.5715f,-.5718f,.0094f,dark*.3f,24);
    // Front sight remains on the fixed barrel. Top/axis preserve the existing ADS socket.
    pil(BK,{0,.0805f,-.50f},{.0072f,.012f,.014f},dark,.001f,4.f);
    pil(BK,{0,.0812f,-.4927f},{.0025f,.0034f,.0007f},{.90f,.88f,.76f},.0002f,3.f);
    // Raised controls and machined pins catch light independently of the frame.
    pil(MT,{-.027f,-.002f,-.268f},{.007f,.009f,.043f},polished,.0017f,4.f);
    for(int i=0;i<4;i++)pil(BK,{-.031f,-.001f,-.255f-i*.006f},{.0008f,.006f,.0015f},dark,.0002f,3.f);
    cylX(MT,-.010f,-.307f,-.027f,.027f,.004f,polished,14);
    cylX(MT,-.024f,-.230f,-.0285f,-.0235f,.0044f,polished,14);
    pil(BK,{-.0286f,-.024f,-.230f},{.0008f,.005f,.0012f},dark,.0002f,3.f);
    // Cocked hammer remains below the rear slide's swept volume, on the frame.
    pil(BK,{0,.001f,-.129f},{.012f,.024f,.022f},dark,.002f,4.f,RX(-.4f));
    // Restrained barrel engraving, kept behind the muzzle and below the sight line.
    for(int side : {-1,1})for(int i=0;i<4;i++)
        pil(BK,{side*.0281f,.044f,-.380f-i*.018f},{.0007f,.0016f,.011f+(i%2)*.004f},grip,.0002f,3.f);
    Vec3 hole(0.002f, -0.092f, -0.182f);
    Vec3 armD = normalize(Vec3(0.38f, -0.30f, 0.87f));
    float s = 1.14f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.95f, -0.34f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true, false, true);
}

void buildDeagleSlide(MeshBuilder& m) {
    const Vec3 steel(.75f,.79f,.84f), edge(.84f,.88f,.93f), dark(.025f,.029f,.034f);
    deaglePrism(m,{0,.0425f,-.201f},{.059f,.059f,.118f},.0075f,steel);
    // Three walls frame a real, open right-side ejection window around the fixed chamber.
    deaglePrism(m,{-.026f,.0425f,-.287f},{.007f,.055f,.057f},.0016f,steel,.0007f);
    deaglePrism(m,{0,.0678f,-.287f},{.054f,.008f,.057f},.002f,steel,.0007f);
    deaglePrism(m,{.026f,.022f,-.287f},{.007f,.012f,.057f},.0016f,steel,.0007f);
    deaglePrism(m,{.026f,.044f,-.313f},{.007f,.042f,.007f},.0016f,edge,.0007f);
    // Slide rails flank the barrel's underside without moving the muzzle or front sight.
    for(int side : {-1,1}) {
        deaglePrism(m,{side*.024f,.0100f,-.417f},{.009f,.009f,.235f},.0017f,steel,.0007f);
        for(int i=0;i<7;i++) {
            const float z=-.174f-i*.0105f;
            pil(m,{side*.0297f,.0415f,z},{.0018f,.035f,.0035f},dark,.0004f,4.f);
            pil(m,{side*.0300f,.0415f,z-.0022f},{.0011f,.033f,.0012f},edge,.0003f,4.f);
        }
        pil(m,{side*.032f,.058f,-.166f},{.007f,.009f,.023f},steel*.7f,.0018f,4.f);
        pil(m,{side*.0358f,.058f,-.164f},{.001f,.003f,.010f},dark,.0003f,3.f);
    }
    // Dovetail base and two separate ears leave a clear, correctly centred rear notch.
    deaglePrism(m,{0,.0755f,-.165f},{.033f,.007f,.020f},.002f,dark,.0008f);
    for(int side : {-1,1}) {
        pil(m,{side*.0130f,.0865f,-.165f},{.009f,.014f,.013f},dark,.001f,4.f);
        pil(m,{side*.0130f,.088f,-.1582f},{.0027f,.0032f,.0007f},{.88f,.87f,.80f},.0002f,3.f);
    }
    pil(m,{0,.047f,-.1407f},{.024f,.030f,.0035f},steel*.63f,.002f,4.f);
    cylz(m,0,.0425f,-.139f,-.1387f,.0030f,dark,12);
}

// Flint-Knock: a long-barrelled flintlock pistol. Barrel axis y=.038, muzzle
// z=-.62, grip hole matches the Marshal hand rig (0,-.105,-.19). The cock is
// drawn at full cock with the flint in its jaws over the priming pan; there
// is no moving action part (the reload profile cocks it by hand pose).
void buildFlintKnock(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    const Vec3 steel(.52f,.55f,.60f), polished(.72f,.76f,.82f), dark(.05f,.05f,.055f);
    const Vec3 wood(.36f,.20f,.095f), woodDark(.26f,.14f,.065f), brass(.78f,.58f,.24f), flint(.16f,.17f,.19f);
    // Faceted barrel with a brass muzzle ring and a dark bore.
    cylz(MT, 0, .038f, -.62f, -.20f, .0165f, steel, 12, .001f);
    cylz(MT, 0, .038f, -.62f, -.595f, .019f, brass, 12);
    cylz(BK, 0, .038f, -.621f, -.617f, .009f, dark, 16);
    for (float z : {-.34f, -.48f}) cylz(MT, 0, .038f, z - .006f, z + .006f, .0185f, brass, 12);   // barrel bands
    // Breech plug and the tang running back over the wrist.
    pil(MT, {0,.038f,-.185f}, {.034f,.040f,.050f}, steel, .005f, 3.6f);
    pil(MT, {0,.054f,-.140f}, {.014f,.008f,.075f}, polished, .002f, 3.4f, RX(.16f));
    // Wooden fore-stock under the barrel, brass nose cap, ramrod in its pipes.
    pil(TN, {0,.006f,-.42f}, {.038f,.046f,.42f}, wood, .010f, 3.2f);
    pil(TN, {0,.010f,-.605f}, {.040f,.042f,.032f}, brass, .006f, 3.4f);
    cylz(MT, 0, -.010f, -.60f, -.25f, .0045f, woodDark, 10);
    cylz(MT, 0, -.010f, -.615f, -.60f, .006f, brass, 10);
    for (float z : {-.30f, -.45f}) cylz(MT, 0, -.010f, z - .008f, z + .008f, .007f, brass, 10);
    // Lock plates both sides; pan, frizzen and cock on the right.
    pil(MT, {.021f,.018f,-.235f}, {.006f,.046f,.115f}, polished, .003f, 3.6f);
    pil(MT, {-.021f,.018f,-.235f}, {.005f,.042f,.105f}, steel, .003f, 3.6f);
    pil(MT, {.030f,.040f,-.252f}, {.020f,.006f,.032f}, brass, .002f, 3.4f);                        // priming pan
    pil(MT, {.030f,.063f,-.268f}, {.005f,.042f,.020f}, steel, .002f, 3.6f, RX(-.18f));             // frizzen, closed
    tube(MT, {{.028f,.028f,-.202f},{.028f,.062f,-.190f},{.028f,.086f,-.178f},{.028f,.092f,-.198f}},
         {.007f,.006f,.0055f,.005f}, polished, 10);                                                // cock at full cock
    pil(BK, {.028f,.089f,-.208f}, {.013f,.015f,.020f}, flint, .002f, 3.0f, RX(.25f));              // the flint
    cylX(MT, .028f, -.202f, .020f, .034f, .006f, brass, 12);                                       // cock screw
    // Brass trigger guard and the trigger inside it.
    tube(MT, {{0,-.006f,-.305f},{0,-.046f,-.295f},{0,-.056f,-.242f},{0,-.040f,-.192f}},
         {.0042f,.0042f,.0042f,.0042f}, brass, 10);
    tube(MT, {{0,-.014f,-.258f},{0,-.034f,-.262f},{0,-.042f,-.254f}}, {.0032f,.003f,.0028f}, polished, 8);
    // Curved wooden grip (saw-handle) with a brass pommel cap and medallion.
    loftPath(TN, {{0,-.018f,-.172f},{0,-.078f,-.166f},{0,-.138f,-.150f},{0,-.182f,-.126f}},
             {.021f,.023f,.022f,.019f}, {.030f,.032f,.030f,.026f}, wood, 3.0f, 16, true);
    ellipsoid(MT, {0,-.190f,-.120f}, {.024f,.020f,.030f}, brass, 14, 9);
    for (int side : {-1, 1}) cylX(MT, -.105f, -.160f, side * .021f, side * .0235f, .007f, brass, 14);
    // Sights: front post and rear notch ears, both tops at y=.072 (the ADS axis).
    pil(BK, {0,.0565f,-.565f}, {.0055f,.017f,.008f}, dark, .001f, 3.4f);
    for (int side : {-1, 1}) pil(BK, {side * .0135f,.064f,-.160f}, {.007f,.016f,.010f}, dark, .001f, 3.4f);
    Vec3 hole(0.0f, -0.105f, -0.172f);
    Vec3 armD = normalize(Vec3(0.38f, -0.30f, 0.87f));
    float s = 1.08f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0.95f, -0.34f), armD, s, normalize(Vec3(0.20f, -0.80f, 0.56f)), 1.05f, true, false, true);
}

// ---------------------------------------------------------------- magazines / rounds for the new weapons
void buildNewMag(MeshBuilder& m, int which) {
    if (which == W_RPG) which = W_M320;   // RPG-7 shares the M320 launcher model
    if (which == W_SPAS) {              // 12 gauge shell, tip toward +Z (the hand's ring axis), brass head at -Z
        cylz(m, 0, 0, -0.030f, -0.004f, 0.0125f, BRASS * 0.9f, 14, 0.001f);
        cylz(m, 0, 0, -0.004f, 0.034f, 0.0120f, SHELLRED, 14, 0.002f);
        cylz(m, 0, 0, 0.034f, 0.038f, 0.0105f, SHELLRED * 0.8f, 12);
    } else if (which == W_M320) {       // 40mm round, projectile tip toward -Z (inserted forward), brass case behind
        cylz(m, 0, 0, 0.004f, 0.062f, 0.0200f, BRASS * 0.85f, 16, 0.002f);
        cylz(m, 0, 0, -0.030f, 0.004f, 0.0188f, OLIVE, 16, 0.002f);
        ellipsoid(m, Vec3(0, 0, -0.034f), Vec3(0.0186f, 0.0186f, 0.026f), OLIVE * 0.9f, 14, 9);
    } else if (which == W_MP7) {       // MP7: long straight 40 round box, origin at its seated centre (tilt as the grip)
        Vec3 dk(0.12f, 0.125f, 0.13f);
        pil(m, Vec3(0, 0, 0), Vec3(0.032f, 0.205f, 0.050f), dk, 0.008f, 3.2f);
        for (int i = 0; i < 6; i++) pil(m, Vec3(0, 0.07f - i * 0.026f, 0), Vec3(0.034f, 0.004f, 0.052f), dk * 0.55f, 0.001f, 3.0f);   // mag ribs
        pil(m, Vec3(0, -0.108f, 0), Vec3(0.038f, 0.012f, 0.058f), METAL, 0.004f, 3.2f);
        pil(m, Vec3(0.0165f, 0.0f, 0), Vec3(0.002f, 0.14f, 0.010f), METAL * 1.2f, 0.001f, 3.0f);
    } else if (which == W_AK) {       // AK: strongly curved steel magazine, origin at the middle of the straight part
        Vec3 steel(0.22f, 0.22f, 0.24f);
        std::vector<Vec3> p; std::vector<float> a, h;
        int N = 10;
        for (int i = 0; i <= N; i++) {
            float f = (float)i / N;
            p.push_back(Vec3(0, lerpf(0.090f, -0.110f, f), -0.075f * f * f));
            a.push_back(0.0235f); h.push_back(0.0450f - 0.004f * f);
        }
        loftPath(m, p, a, h, steel, 3.4f, 16, true);
        for (int i = 0; i < 3; i++) {
            float f = 0.20f + 0.22f * i;
            pil(m, Vec3(0, lerpf(0.090f, -0.110f, f), -0.075f * f * f), Vec3(0.050f, 0.005f, 0.092f), METAL * 0.7f, 0.002f, 3.0f);
        }
        pil(m, Vec3(0, -0.113f, -0.080f), Vec3(0.052f, 0.012f, 0.096f), METAL * 0.8f, 0.004f, 3.4f);
    } else if (which == W_FLINTKNOCK) {   // powder horn and a lead ball, carried to the muzzle
        const Vec3 horn(.48f,.36f,.20f), hornDark(.34f,.24f,.13f);
        ellipsoid(m, Vec3(0, 0, 0.012f), Vec3(0.027f, 0.033f, 0.056f), horn, 16, 10);
        ellipsoid(m, Vec3(0, -0.004f, 0.052f), Vec3(0.023f, 0.028f, 0.020f), hornDark, 14, 9);
        cylz(m, 0, 0.012f, -0.078f, -0.038f, 0.008f, BRASS * 0.85f, 12, 0.001f);   // brass spout
        cylz(m, 0, 0.012f, -0.046f, -0.036f, 0.011f, BRASS * 0.7f, 12);           // spout collar
        ellipsoid(m, Vec3(0.030f, -0.040f, -0.018f), Vec3(0.013f, 0.013f, 0.013f), Vec3(0.42f,0.44f,0.48f), 12, 8); // the ball
    } else if (which == W_DEAGLE) {       // Desert Eagle magazine (same axes as the G22 one)
        const Vec3 steel(.47f,.50f,.54f),dark(.035f,.038f,.042f);
        pil(m,{0,0,0},{.0415f,.122f,.066f},steel,.004f,4.f);
        pil(m,{0,-.0655f,0},{.049f,.014f,.082f},dark,.003f,4.f);
        for(int side : {-1,1}) {
            pil(m,{side*.0208f,0,-.021f},{.0012f,.105f,.002f},steel*.67f,.0004f,3.f);
            for(int i=0;i<4;i++)cylX(m,.037f-i*.024f,0,side*.0205f,side*.0216f,.0023f,dark,10);
            pil(m,{side*.015f,.062f,-.006f},{.009f,.007f,.046f},steel,.001f,4.f);
        }
        // Visible top cartridge during magazine exchange, with a separate copper tip.
        cylz(m,0,.062f,-.019f,.024f,.0075f,BRASS*.65f,16,.0008f);
        ellipsoid(m,{0,.062f,-.024f},{.0075f,.0075f,.011f},{.58f,.31f,.18f},14,8);
    }
}

} // namespace

void buildM134Glass(MeshBuilder& m) {
    // One glass plane, drawn only by the transparent viewmodel pass. Eight
    // perimeter vertices match the physical hood; no stacked lenses darken ADS.
    const uint32_t first=(uint32_t)m.vertices.size();
    m.vertices.push_back({{0,.225f,-.334f},{0,0,1},{.5f,.5f},{1,1,1}});
    for(int i=0;i<8;i++) {
        const Vec3 p=m134SightCorner(i,0,-.334f);
        m.vertices.push_back({p,{0,0,1},{.5f+p.x/.074f,.5f+(p.y-.225f)/.060f},{1,1,1}});
    }
    for(int i=0;i<8;i++){m.indices.push_back(first);m.indices.push_back(first+1+i);m.indices.push_back(first+1+(i+1)%8);}
}

// ---------------------------------------------------------------- commando knife (V melee viewmodel)
// Fighting knife in the style of the classic commando dagger: black-coated single-edge blade with a
// clip point and a ground fuller, a bright cutting edge, an oval crossguard, a stacked-leather ringed
// grip and a steel butt cap. Blade toward -Z, grip toward +Z, origin at the guard. The right fist and
// sleeve are baked in exactly like the katana viewmodel so one matrix animates hand + knife together.
static void buildViewKnifeImpl(MeshBuilder* b) {
    auto& MT = b[VMM_METAL]; auto& TN = b[VMM_TAN]; auto& BK = b[VMM_BLACK]; auto& GL = b[VMM_GLOVE]; auto& SL = b[VMM_SLEEVE];
    const Vec3 coat(0.24f, 0.26f, 0.30f), black(0.10f, 0.10f, 0.105f), leather(0.30f, 0.20f, 0.115f);
    // ---- blade: spine dips toward the clip point, the edge runs along the bottom flat
    {
        struct BS { float z, th, ht, dy; };
        const BS s[] = {
            {-0.018f, 0.0054f, 0.0195f,  0.0000f},
            {-0.090f, 0.0050f, 0.0175f,  0.0000f},
            {-0.175f, 0.0046f, 0.0148f, -0.0005f},
            {-0.260f, 0.0038f, 0.0102f, -0.0022f},
            {-0.335f, 0.0026f, 0.0056f, -0.0042f},
            {-0.398f, 0.0014f, 0.0020f, -0.0054f},
            {-0.438f, 0.0005f, 0.0005f, -0.0059f},
        };
        int N = (int)(sizeof(s) / sizeof(s[0])) - 1;
        std::vector<Vec3> pts; std::vector<float> a, h;
        for (int i = 0; i <= N; i++) { pts.push_back(Vec3(0, s[i].dy, s[i].z)); a.push_back(s[i].th); h.push_back(s[i].ht); }
        loftPath(MT, pts, a, h, coat, 2.2f, 12, true);
        // bright cutting edge strip along the bottom flat
        std::vector<Vec3> ep; std::vector<float> ea, eh;
        for (int i = 0; i <= N - 1; i++) {
            Vec3 q = pts[i]; q.y -= h[i] * 0.72f;
            ep.push_back(q); ea.push_back(a[i] * 1.05f); eh.push_back(0.0035f);
        }
        loftPath(MT, ep, ea, eh, Vec3(1.25f, 1.30f, 1.38f), 1.6f, 8, true);
        // ground fuller: darker inset strip on each flat, from the guard two thirds down the blade
        for (int side : {-1, 1}) {
            std::vector<Vec3> fp; std::vector<float> fa, fh;
            for (int i = 0; i <= N - 2; i++) {
                if (s[i].z < -0.30f) break;
                Vec3 q = pts[i]; q.x = side * a[i] * 0.55f;
                fp.push_back(q); fa.push_back(0.0012f); fh.push_back(h[i] * 0.42f);
            }
            loftPath(MT, fp, fa, fh, coat * 0.62f, 1.8f, 6, true);
        }
    }
    // ---- oval crossguard
    exz(BK, {Sec(0.020f, .0165f, .0125f, 0, -0.002f, 2.6f), Sec(0.014f, .0205f, .0135f, 0, -0.002f, 2.6f),
             Sec(-0.020f, .0205f, .0135f, 0, -0.002f, 2.6f), Sec(-0.030f, .0165f, .0120f, 0, -0.002f, 2.6f)}, black, 18);
    // ---- stacked-leather grip washers
    exz(TN, {Sec(0.016f, .0128f, .0170f, 0, 0.001f, 2.4f), Sec(0.032f, .0148f, .0200f, 0, 0.001f, 2.4f),
             Sec(0.096f, .0148f, .0200f, 0, 0.001f, 2.4f), Sec(0.114f, .0126f, .0172f, 0, 0.001f, 2.4f)}, leather, 16, true, true);
    for (int i = 0; i < 6; i++) {           // leather washer ridges
        float z = 0.030f + i * 0.0132f;
        exz(BK, {Sec(z, .0150f, .0202f, 0, 0.001f, 2.4f), Sec(z - 0.0045f, .0138f, .0188f, 0, 0.001f, 2.4f)}, black, 16);
    }
    // ---- steel butt cap with a rounded pommel
    exz(MT, {Sec(0.112f, .0134f, .0182f, 0, 0.001f, 2.4f), Sec(0.128f, .0128f, .0174f, 0, 0.001f, 2.4f),
             Sec(0.140f, .0095f, .0130f, 0, 0.001f, 2.4f), Sec(0.148f, .0040f, .0058f, 0, 0.001f, 2.4f)}, STEEL, 14);
    // ---- right fist gripping the handle, elbow down-right behind the hip
    Vec3 hole(0.0f, 0.002f, 0.052f);
    Vec3 armD = normalize(Vec3(0.62f, -0.74f, 0.26f));
    float s = .86f;
    addFist(GL, SL, hole + armD * (0.075f * s), Vec3(0, 0, 1), armD, s, normalize(Vec3(0.34f, -0.80f, 0.48f)), 1.05f);
}

void buildRailOpticModel(MeshBuilder& b,bool magnified,int lod) {
    const Vec3 dark(.16f,.18f,.20f),metal(.32f,.35f,.38f);MeshBuilder housing;
    if(lod>=2)b.addBox({0,.010f,0},{.036f,.020f,magnified?.10f:.065f},dark);
    else b.addRoundedBox({0,.010f,0},{.036f,.020f,magnified?.10f:.065f},.004f,dark,lod==0?3:2);
    const float r=magnified?.030f:.025f,z0=magnified?-.083f:-.040f,z1=magnified?.060f:.032f;
    housing.addLathe({{r,z0},{r,z1},{r-.005f,z1},{r-.005f,z0},{r,z0}},lod==0?32:lod==1?20:12,dark,Vec3(),false,.10f);
    for(auto v:housing.vertices){v.pos={v.pos.x,.044f-v.pos.z,v.pos.y};v.normal={v.normal.x,-v.normal.z,v.normal.y};b.vertices.push_back(v);}
    uint32_t base=uint32_t(b.vertices.size())-uint32_t(housing.vertices.size());
    for(auto index:housing.indices)b.indices.push_back(base+index);
    if(lod>=2)b.addBox({r+.006f,.044f,-.008f},{.016f,.019f,.024f},metal);
    else b.addRoundedBox({r+.006f,.044f,-.008f},{.016f,.019f,.024f},.004f,metal,lod==0?3:2);
}

void buildWeaponModel(int which, MeshBuilder* b) {
    if(isArsenalWeapon(which)){buildArsenalWeapon(which,b);return;}
    if(which==W_AK&&classicAkAvailable()) {
        for(int part=0;part<3;++part)classicAkBuildPart(part,b[part]);
        return;
    }
    if (isEvolutionWeapon(which)) { buildEvolutionWeapon(which,b); return; }
    if (which == W_RPG) { buildRpg(b); return; }
    if (isWorldWarWeapon(which)) { buildWorldWarWeapon(which,b); return; }
    if (isSignatureWeapon(which)) { buildSignatureWeapon(which,b); return; }
    g_skipFist = true;
    switch (which) {
        case W_M4: buildM4(b); break;
        case W_M134: buildM134(b); break;
        case W_M24: buildM24(b); break;
        case W_SPAS: buildSPAS(b); break;
        case W_M320: buildM320(b); break;
        case W_MP7: buildMP7(b); break;
        case W_AK: buildAK(b); break;
        case W_DEAGLE: buildDeagle(b); break;
        case W_FLINTKNOCK: buildFlintKnock(b); break;
        default: buildKatana(b); break;
    }
    g_skipFist = false;
}

// left hand: hole centre at origin, curling around the Z axis (handguard / hilt); arm comes from the lower left
void buildViewHand(MeshBuilder& glove, MeshBuilder& sleeve) {
    float s = 1.22f;
    Vec3 armD = normalize(Vec3(-0.80f, -0.60f, 0.0f));
    addFist(glove, sleeve, armD * (0.075f * s), Vec3(0, 0, 1), armD, s, normalize(Vec3(-0.28f, -0.84f, 0.46f)), 1.05f);
}

static void buildM4Magazine(MeshBuilder& m) {
        Vec3 body(0.26f, 0.28f, 0.29f), base(0.23f, 0.20f, 0.15f);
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
        loftPath(m, p, a, h, body, 3.4f, 16, true);
        for (int side : {-1, 1}) for (int flute = -1; flute <= 1; flute++) {
            std::vector<Vec3> groove;
            for (int i = 0; i <= 6; i++) {
                float f = .20f + .115f * i;
                groove.push_back(Vec3(side * .0248f, lerpf(.090f, -.098f, f), -.026f * f * f + flute * .021f));
            }
            tube(m, groove, std::vector<float>(groove.size(), .0018f), body * .48f, 6);
        }
        pil(m, Vec3(0, -0.100f, -0.027f), Vec3(0.054f, 0.014f, 0.088f), base, 0.004f, 3.4f);
        pil(m, Vec3(0, .085f, 0), Vec3(.048f, .012f, .080f), body * .65f, .002f);
}

// Moving parts: M4 bolt carrier, G22 slide, M134 barrels, M24 bolt.
void buildViewMag(MeshBuilder& m, int which) {
    if(isArsenalWeapon(which)){buildArsenalAction(m,which);return;}
    if(which==W_AK&&classicAkBuildPart(4,m))return;
    if (isEvolutionWeapon(which)) { buildEvolutionAction(m,which); return; }
    if (which == W_RPG) { buildRpgRocket(m); return; }
    if (isWorldWarWeapon(which)) { buildWorldWarAction(m,which); return; }
    if (isSignatureWeapon(which)) { buildSignatureAction(m,which); return; }
    if (which == W_M4) {
        const Vec3 carrier(.30f, .32f, .34f);
        cylz(m, .019f, .033f, -.538f, -.425f, .017f, carrier, 14);
        pil(m, Vec3(.035f, .033f, -.482f), Vec3(.0015f, .028f, .098f), carrier, .001f);
        pil(m, Vec3(.036f, .033f, -.510f), Vec3(.001f, .006f, .016f), BLACK, .001f);
    } else if (which == W_M134) {
        buildM134Barrels(m);
    } else if (which == W_M24) {
        buildM24Bolt(m);
    } else if (which == W_SPAS) {
        buildSPASForend(m);
    } else if (which == W_M320) {
        buildM320Barrel(m);
    } else if (which == W_MP7) {
        // One thin glass surface avoids double-darkening the world through two overlapping lenses.
        m.addDisc(Vec3(0, .087f, -.207f), Vec3(0, 0, 1), Vec3(1, 0, 0), Vec3(0, 1, 0),
                  .0244f, 32, Vec3(1, 1, 1), .05f);
    } else if (which == W_DEAGLE) {
        buildDeagleSlide(m);
    }
}

// the knife's baked fist is skipped: viewhand.cpp's articulated right hand grips the handle
void buildViewKnife(MeshBuilder* b) { g_skipFist = true; buildViewKnifeImpl(b); g_skipFist = false; }

// left (support) hand of the pistol: hole centre at the origin, same fist as the old baked one
void buildViewHandKatanaR(MeshBuilder& glove, MeshBuilder& sleeve) { katanaRightHandImpl(glove, sleeve); }

void buildViewHandPistol(MeshBuilder& glove, MeshBuilder& sleeve) {
    float s = 0.95f;       // support hand a bit smaller than the shooting hand (keeps the two-hand grip from becoming a blob)
    Vec3 armL = normalize(Vec3(-0.42f, -0.30f, 0.86f));
    addFist(glove, sleeve, armL * (0.075f * s), Vec3(0, -0.95f, 0.34f), armL, s, normalize(Vec3(-0.20f, -0.80f, 0.56f)), 1.05f, false, true, true);
}

// detachable magazines, each built around its own seated centre (seat transforms live in viewmodel.cpp):
// M4 STANAG, M134 ammo box, M24 rounds on a stripper clip; SPAS and later use buildNewMag
void buildViewMagazine(MeshBuilder& m, int which) {
    if(isArsenalWeapon(which)){buildArsenalMagazine(m,which);return;}
    if(which==W_AK&&classicAkBuildPart(3,m))return;
    if (isEvolutionWeapon(which)) { buildEvolutionMagazine(m,which); return; }
    if (which == W_RPG) return;
    if (isWorldWarWeapon(which)) { buildWorldWarMagazine(m,which); return; }
    if (isSignatureWeapon(which)) { buildSignatureMagazine(m,which); return; }
    if (which >= W_SPAS) { buildNewMag(m, which); return; }
    if (which == W_M4) {
        buildM4Magazine(m);
    } else if (which == W_M134) {
        pil(m, Vec3(0, 0, 0), Vec3(0.17f, 0.15f, 0.21f), BLACK, 0.030f, 3.0f);
        pil(m, Vec3(0, 0, 0), Vec3(0.175f, 0.04f, 0.215f), METAL, 0.012f, 3.4f);
        pil(m, Vec3(0, 0.080f, 0), Vec3(0.15f, 0.012f, 0.19f), METAL * 0.8f, 0.004f, 3.2f);          // lid
        tube(m, {Vec3(-0.080f, 0.0f, -0.045f), Vec3(-0.117f, 0.0f, -0.034f), Vec3(-0.117f, 0.0f, 0.034f), Vec3(-0.080f, 0.0f, 0.045f)},
             {0.0085f, 0.0085f, 0.0085f, 0.0085f}, DARK, 8);                                         // side carry handle (the left hand grips it)
    } else if (which == W_M24) {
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


// ====================================================================================================
//  Weapon thumbnails (plan 1.6): tiny z-buffered software rasteriser over the viewmodel meshes
// ====================================================================================================
int renderWeaponIcon(int weapon, int cw, int ch, unsigned char* rgba) {
    for (int i = 0; i < cw * ch * 4; i++) rgba[i] = 0;
    MeshBuilder mb[VMM_COUNT];
    if(isArsenalWeapon(weapon))buildArsenalComplete(weapon,mb);
    else if(isEvolutionWeapon(weapon)) buildEvolutionComplete(weapon,mb);
    else if(isSignatureWeapon(weapon)) buildSignatureComplete(weapon,mb); else buildWeaponModel(weapon, mb);
    const bool originalAk=weapon==W_AK&&classicAkAvailable();
    if(originalAk) {
        const auto& geometry=*classicAkGeometry();
        MeshBuilder magazine;classicAkBuildPart(3,magazine);
        const Mat4 seat=Mat4::translation(geometry.magazineSeat)*Mat4::rotationX(geometry.magazineTilt);
        auto& out=mb[0];const uint32_t base=uint32_t(out.vertices.size());
        for(auto v:magazine.vertices){v.pos=seat.transformPoint(v.pos);v.normal=seat.transformDir(v.normal);out.vertices.push_back(v);}
        for(auto index:magazine.indices)out.indices.push_back(base+index);
        classicAkBuildPart(4,out);
    }
    if(weapon==W_RPG) buildRpgRocket(mb[VMM_METAL]);
    if(isWorldWarWeapon(weapon)) {
        buildWorldWarAction(mb[0],weapon);
        if(weapon!=W_GARAND&&weapon!=W_KAR98){
            MeshBuilder mag;buildWorldWarMagazine(mag,weapon);
            Mat4 seat=Mat4::translation(Vec3(0,-.15f,weapon==W_MP40?-.70f:-.67f))*Mat4::rotationX(0);
            auto& out=mb[2];unsigned base=(unsigned)out.vertices.size();
            for(auto v:mag.vertices){v.pos=seat.transformPoint(v.pos);v.normal=seat.transformDir(v.normal);out.vertices.push_back(v);}
            for(auto i:mag.indices)out.indices.push_back(base+i);
        }
    }
    const int SS = 3, W = cw * SS, H = ch * SS;
    struct Tri { Vec3 p[3]; Vec3 n[3]; Vec3 c[3]; Vec2 uv[3]; };
    std::vector<Tri> tris;
    // camera: from the front-right and a bit above; the muzzle ends up on the right of the picture
    const Vec3 eyeDir = normalize(Vec3(0.90f, 0.30f, -0.34f));
    const Vec3 fwd = eyeDir * -1.0f;
    const Vec3 sideV = normalize(cross(fwd, Vec3(0, 1, 0)));
    const Vec3 upV = cross(sideV, fwd);
    static const Vec3 slotTint[3] = {Vec3(1.00f, 1.02f, 1.06f), Vec3(1.15f, 1.00f, 0.80f), Vec3(0.90f, 0.92f, 0.95f)};
    double lum = 0; long lumN = 0;
    for (int s = 0; s < 3; s++) {                    // metal / tan / black only: the gloves and sleeves are not part of the picture
        const MeshBuilder& m = mb[s];
        for (const Vertex& v : m.vertices) { lum += (v.color.x + v.color.y + v.color.z) / 3.0; lumN++; }
    }
    float colK = lumN ? (float)clampf((float)(0.46 / std::max(lum / (double)lumN, 0.02)), 0.8f, 4.0f) : 1.0f;
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (int s = 0; s < 3; s++) {
        const MeshBuilder& m = mb[s];
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            Tri t;
            for (int k = 0; k < 3; k++) {
                const Vertex& v = m.vertices[m.indices[i + k]];
                t.p[k] = v.pos; t.n[k] = v.normal; t.uv[k]=v.uv;
                Vec3 c = v.color * colK;
                t.c[k] = Vec3(c.x * slotTint[s].x, c.y * slotTint[s].y, c.z * slotTint[s].z);
                float sx = dot(v.pos, sideV), sy = dot(v.pos, upV);
                minX = std::min(minX, sx); maxX = std::max(maxX, sx); minY = std::min(minY, sy); maxY = std::max(maxY, sy);
            }
            tris.push_back(t);
        }
    }
    if (tris.empty() || maxX <= minX || maxY <= minY) return 0;
    const float pad = 0.07f;
    float sc = std::min(W * (1.0f - 2.0f * pad) / (maxX - minX), H * (1.0f - 2.0f * pad) / (maxY - minY));
    float ox = W * 0.5f - 0.5f * (minX + maxX) * sc, oy = H * 0.5f + 0.5f * (minY + maxY) * sc;
    std::vector<float> zbuf((size_t)W * H, -1e9f);
    std::vector<float> col((size_t)W * H * 3, 0.0f);
    std::vector<unsigned char> cov((size_t)W * H, 0);
    const Vec3 keyL = normalize(Vec3(0.55f, 0.85f, 0.35f)), fillL = normalize(Vec3(-0.6f, 0.2f, -0.5f));
    for (const Tri& t : tris) {
        float sx[3], sy[3], sz[3];
        for (int k = 0; k < 3; k++) {
            sx[k] = ox + dot(t.p[k], sideV) * sc;
            sy[k] = oy - dot(t.p[k], upV) * sc;
            sz[k] = dot(t.p[k], eyeDir);              // bigger = closer to the camera
        }
        float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (std::fabs(area) < 1e-6f) continue;
        int x0 = std::max(0, (int)std::floor(std::min(sx[0], std::min(sx[1], sx[2]))));
        int x1 = std::min(W - 1, (int)std::ceil(std::max(sx[0], std::max(sx[1], sx[2]))));
        int y0 = std::max(0, (int)std::floor(std::min(sy[0], std::min(sy[1], sy[2]))));
        int y1 = std::min(H - 1, (int)std::ceil(std::max(sy[0], std::max(sy[1], sy[2]))));
        float inv = 1.0f / area;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((sx[1] - px) * (sy[2] - py) - (sx[2] - px) * (sy[1] - py)) * inv;
            float w1 = ((sx[2] - px) * (sy[0] - py) - (sx[0] - px) * (sy[2] - py)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -0.001f || w1 < -0.001f || w2 < -0.001f) continue;
            float z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
            size_t idx = (size_t)y * W + x;
            if (z <= zbuf[idx]) continue;
            zbuf[idx] = z;
            Vec3 n = normalize(t.n[0] * w0 + t.n[1] * w1 + t.n[2] * w2);
            if (dot(n, eyeDir) < 0.0f) n = n * -1.0f;           // double sided
            Vec3 c = t.c[0] * w0 + t.c[1] * w1 + t.c[2] * w2;
            if(originalAk)c=classicAkSampleColor(Vec2(t.uv[0].x*w0+t.uv[1].x*w1+t.uv[2].x*w2,t.uv[0].y*w0+t.uv[1].y*w1+t.uv[2].y*w2));
            float diff = 0.34f + 0.66f * std::max(0.0f, dot(n, keyL)) + 0.20f * std::max(0.0f, dot(n, fillL));
            float rim = std::pow(1.0f - std::max(0.0f, dot(n, eyeDir)), 3.0f) * 0.22f;
            col[idx * 3 + 0] = clampf(c.x * diff + rim, 0.0f, 1.0f);
            col[idx * 3 + 1] = clampf(c.y * diff + rim, 0.0f, 1.0f);
            col[idx * 3 + 2] = clampf(c.z * diff + rim, 0.0f, 1.0f);
            cov[idx] = 1;
        }
    }
    int covered = 0;
    for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) {
        float r = 0, g = 0, b = 0; int n = 0;
        for (int sy2 = 0; sy2 < SS; sy2++) for (int sx2 = 0; sx2 < SS; sx2++) {
            size_t idx = (size_t)(y * SS + sy2) * W + (x * SS + sx2);
            if (!cov[idx]) continue;
            r += col[idx * 3]; g += col[idx * 3 + 1]; b += col[idx * 3 + 2]; n++;
        }
        if (!n) continue;
        unsigned char* o = rgba + ((size_t)y * cw + x) * 4;
        o[0] = (unsigned char)(255.0f * r / n); o[1] = (unsigned char)(255.0f * g / n); o[2] = (unsigned char)(255.0f * b / n);
        o[3] = (unsigned char)(255.0f * n / (SS * SS));
        if (n * 2 >= SS * SS) covered++;
    }
    return covered;
}
