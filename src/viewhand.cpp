// Articulated first-person hands (see viewhand.h). The glove is built once per side in its rest pose (fingers straight), every vertex
// belongs to one bone (palm / 3 thumb bones / 3 bones per finger); each frame the 16 bone matrices come from a curl table and the
// vertices are re-skinned on the CPU into a dynamic buffer. Segment tubes have rounded caps that overlap at the joints, which hides
// the cracks a rigid-per-bone skin would otherwise leave.
#include "viewhand.h"
#include "models_prims.h"
#include "gl_loader.h"

#include <vector>
#include <cmath>
#include <algorithm>

using namespace mp;

ViewHands g_viewHands;

namespace {

enum { B_PALM = 0, B_THUMB = 1, B_INDEX = 4, B_MIDDLE = 7, B_RING = 10, B_PINKY = 13, NBONES = 16 };

struct Digit { Vec3 base; float splay; float len[3]; float rad[3]; };
// right-hand layout (thumb side = +X). Heights are along +Y from the wrist.
const Digit DIGITS[4] = {
    {Vec3(0.031f, 0.097f, 0), -0.07f, {0.044f, 0.026f, 0.021f}, {0.0105f, 0.0095f, 0.0085f}},   // index
    {Vec3(0.011f, 0.100f, 0), -0.01f, {0.048f, 0.029f, 0.022f}, {0.0108f, 0.0098f, 0.0088f}},   // middle
    {Vec3(-0.010f, 0.097f, 0), 0.05f, {0.044f, 0.027f, 0.021f}, {0.0104f, 0.0094f, 0.0084f}},   // ring
    {Vec3(-0.029f, 0.090f, 0), 0.13f, {0.035f, 0.021f, 0.018f}, {0.0095f, 0.0085f, 0.0078f}}};  // pinky
const float THUMB_LEN[3] = {0.040f, 0.034f, 0.028f};
const float THUMB_RAD[3] = {0.0135f, 0.0120f, 0.0105f};
const Vec3 THUMB_BASE(0.036f, 0.014f, 0.0f);

struct SideData {
    std::vector<Vertex> rest;
    std::vector<uint8_t> bone;
    std::vector<Vertex> out;
    Mesh mesh;
};
SideData g_side[2];
Mesh g_sleeve;

void buildSide(int side) {
    SideData& S = g_side[side];
    const float sz = side == 0 ? 1.0f : -1.0f;      // palm side of the mesh
    MeshBuilder mb;
    std::vector<uint8_t> bone;
    auto mark = [&](int b, size_t start) { for (size_t i = start; i < mb.vertices.size(); i++) bone.push_back((uint8_t)b); };
    const Vec3 glove(0.105f, 0.105f, 0.110f), pads(0.17f, 0.165f, 0.16f), guard(0.40f, 0.31f, 0.20f), dark(0.06f, 0.06f, 0.065f);

    // palm bone: back of the hand, knuckle guard, thenar and palm pads, gauntlet
    size_t s0 = mb.vertices.size();
    pillow(mb, T(0.002f, 0.050f, 0.0f), Vec3(0.084f, 0.104f, 0.030f), glove, 0.012f, 3.0f);
    pillow(mb, T(0.004f, 0.084f, -sz * 0.0135f), Vec3(0.068f, 0.030f, 0.010f), guard, 0.004f, 3.0f);              // knuckle guard on the back
    ellipsoid(mb, T(0.026f, 0.036f, sz * 0.012f), Vec3(0.019f, 0.030f, 0.011f), glove * 1.1f, 10, 8);              // thenar
    ellipsoid(mb, T(-0.006f, 0.040f, sz * 0.013f), Vec3(0.030f, 0.030f, 0.008f), pads, 10, 8);                      // palm pad
    {
        std::vector<Ring> R;
        const float t[5] = {0.0f, 0.016f, 0.040f, 0.050f, 0.056f}, a[5] = {0.0300f, 0.0345f, 0.0345f, 0.0300f, 0.0f}, b[5] = {0.0235f, 0.0270f, 0.0270f, 0.0235f, 0.0f};
        for (int i = 0; i < 5; i++) { Ring r; r.c = Vec3(0.002f, -t[i], 0); r.u = Vec3(1, 0, 0); r.v = Vec3(0, 0, 1); r.a = a[i]; r.b = b[i]; r.n = 2.4f; R.push_back(r); }
        loftRings(mb, R, 14, glove * 0.9f, 0.3f, true, false);
        pillow(mb, T(0.002f, -0.024f, -sz * 0.0275f), Vec3(0.050f, 0.020f, 0.007f), dark, 0.002f, 3.0f);            // strap on the back
    }
    mark(B_PALM, s0);

    for (int d = 0; d < 4; d++) {
        for (int k = 0; k < 3; k++) {
            size_t st = mb.vertices.size();
            float r0 = DIGITS[d].rad[k], r1 = k < 2 ? DIGITS[d].rad[k + 1] : DIGITS[d].rad[k] * 0.88f;
            tube(mb, {Vec3(0, 0, 0), Vec3(0, DIGITS[d].len[k], 0)}, {r0, r1}, (d & 1) ? glove * 1.08f : glove, 8);
            if (k == 0) ellipsoid(mb, T(0.0f, 0.0f, -sz * r0 * 0.8f), Vec3(r0 * 1.0f, r0 * 0.8f, r0 * 0.7f), guard * 0.8f, 8, 6);    // knuckle bump on the back
            mark(B_INDEX + d * 3 + k, st);
        }
    }
    for (int k = 0; k < 3; k++) {
        size_t st = mb.vertices.size();
        float r0 = THUMB_RAD[k], r1 = k < 2 ? THUMB_RAD[k + 1] : THUMB_RAD[k] * 0.88f;
        tube(mb, {Vec3(0, 0, 0), Vec3(0, THUMB_LEN[k], 0)}, {r0, r1}, glove * 1.1f, 8);
        mark(B_THUMB + k, st);
    }
    S.rest = mb.vertices;
    S.bone = bone;
    S.out = mb.vertices;
    S.mesh = mb.build();            // indices are static; the vertex buffer is rewritten every frame
    // the topology comes from MeshBuilder; keep a copy of the index buffer count only (mesh already holds it)
}

Mat4 Rz(float a) { return Mat4::rotationZ(a); }
Mat4 Rx(float a) { return Mat4::rotationX(a); }
Mat4 Ry(float a) { return Mat4::rotationY(a); }

void computeBones(int side, const HandPose& p, Mat4* B) {
    const float sz = side == 0 ? 1.0f : -1.0f;
    B[B_PALM] = Mat4();
    const float curl[4] = {p.index, p.middle, p.ring, p.pinky};
    for (int d = 0; d < 4; d++) {
        float c = clampf(curl[d], -0.2f, 1.1f);
        float th[3] = {1.45f * c, 1.70f * c, 1.10f * c};
        float spl = DIGITS[d].splay * (0.6f + 1.6f * p.spread);
        Mat4 m = T(DIGITS[d].base) * Rz(spl) * Rx(sz * th[0]);
        B[B_INDEX + d * 3] = m;
        for (int k = 1; k < 3; k++) {
            m = m * T(0, DIGITS[d].len[k - 1], 0) * Rx(sz * th[k]);
            B[B_INDEX + d * 3 + k] = m;
        }
    }
    {
        float c = clampf(p.thumb, -0.2f, 1.1f);
        float yaw = 0.22f + 0.60f * p.thumbOut;
        float th[3] = {0.55f * c, 0.95f * c, 0.95f * c};
        Mat4 m = T(THUMB_BASE.x, THUMB_BASE.y, sz * 0.004f) * Rz(-yaw) * Ry(-sz * 0.95f) * Rx(sz * th[0]);
        B[B_THUMB] = m;
        for (int k = 1; k < 3; k++) {
            m = m * T(0, THUMB_LEN[k - 1], 0) * Rx(sz * th[k]);
            B[B_THUMB + k] = m;
        }
    }
}

} // namespace

HandPose handPreset(int id) {
    //                     thumb index middle ring  pinky spread thumbOut
    static const HandPose P[HP_COUNT] = {
        {0.05f, 0.05f, 0.05f, 0.06f, 0.08f, 0.60f, 0.90f},   // OPEN
        {0.30f, 0.28f, 0.32f, 0.36f, 0.42f, 0.20f, 0.30f},   // RELAXED (sprint / spare hand)
        {0.18f, 0.06f, 0.78f, 0.82f, 0.86f, 0.00f, 0.05f},   // PISTOL: index along the frame, three fingers wrap the grip
        {0.18f, 0.42f, 0.78f, 0.82f, 0.86f, 0.00f, 0.05f},   // TRIGGER: index on the trigger
        {0.40f, 0.62f, 0.66f, 0.68f, 0.70f, 0.00f, 0.10f},   // WRAP: C-grip under a handguard
        {0.45f, 0.76f, 0.78f, 0.80f, 0.82f, 0.00f, 0.10f},   // VGRIP: vertical foregrip
        {0.55f, 0.58f, 0.66f, 0.70f, 0.74f, 0.00f, 0.15f},   // PINCH: holding a magazine / round
        {0.45f, 0.70f, 0.72f, 0.74f, 0.76f, 0.00f, 0.10f},   // PUMP: fore-end
        {0.55f, 0.55f, 0.80f, 0.85f, 0.90f, 0.00f, 0.10f},   // BOLT: thumb + index on the bolt knob
        {0.75f, 0.85f, 0.88f, 0.88f, 0.90f, 0.00f, 0.05f},   // KATANA: tsuka wrap
        {0.45f, 0.62f, 0.66f, 0.68f, 0.70f, 0.05f, 0.20f},   // GRENADE
        {0.45f, 0.70f, 0.74f, 0.76f, 0.78f, 0.00f, 0.10f},   // CUP: support hand over the pistol grip
    };
    return P[std::max(0, std::min(id, (int)HP_COUNT - 1))];
}

HandPose handLerp(const HandPose& a, const HandPose& b, float t) {
    HandPose r;
    r.thumb = lerpf(a.thumb, b.thumb, t); r.index = lerpf(a.index, b.index, t); r.middle = lerpf(a.middle, b.middle, t);
    r.ring = lerpf(a.ring, b.ring, t); r.pinky = lerpf(a.pinky, b.pinky, t);
    r.spread = lerpf(a.spread, b.spread, t); r.thumbOut = lerpf(a.thumbOut, b.thumbOut, t);
    return r;
}

void ViewHands::build() {
    if (built) return;
    built = true;
    buildSide(0);
    buildSide(1);
    // forearm sleeve: a camo tube that extends from the wrist along -Y (toward the elbow, which is off screen)
    MeshBuilder mb;
    const Vec3 cam(0.62f, 0.66f, 0.58f);
    struct SR { float t, a, sh; };
    const SR sr[] = {{0.006f, 0.0260f, 0.40f}, {0.020f, 0.0385f, 0.40f}, {0.040f, 0.0398f, 0.40f}, {0.052f, 0.0392f, 1.0f}, {0.110f, 0.0420f, 0.95f}, {0.170f, 0.0455f, 1.0f},
                     {0.250f, 0.0480f, 0.85f}, {0.360f, 0.0500f, 1.0f}, {0.500f, 0.0520f, 0.9f}, {0.700f, 0.0540f, 1.0f}, {0.900f, 0.0560f, 1.0f}};
    std::vector<Ring> R;
    for (const SR& s : sr) {
        Ring r; r.c = Vec3(0.002f, -s.t, 0); r.u = Vec3(1, 0, 0); r.v = Vec3(0, 0, 1); r.a = s.a; r.b = s.a * 0.88f; r.n = 2.3f; r.shade = s.sh;
        R.push_back(r);
    }
    loftRings(mb, R, 16, cam, 0.35f, true, false);
    g_sleeve = mb.build();
}

void ViewHands::destroy() {
    for (int s = 0; s < 2; s++) { g_side[s].mesh.destroy(); g_side[s].rest.clear(); g_side[s].out.clear(); g_side[s].bone.clear(); }
    g_sleeve.destroy();
    built = false;
}

void ViewHands::pose(int side, const HandPose& p) {
    if (!built) build();
    SideData& S = g_side[side];
    if (!S.mesh.vbo) return;
    Mat4 B[NBONES];
    computeBones(side, p, B);
    const size_t n = S.rest.size();
    for (size_t i = 0; i < n; i++) {
        const Mat4& m = B[S.bone[i]];
        S.out[i].pos = m.transformPoint(S.rest[i].pos);
        S.out[i].normal = m.transformDir(S.rest[i].normal);
        S.out[i].uv = S.rest[i].uv;
        S.out[i].color = S.rest[i].color;
    }
    glBindBuffer(GL_ARRAY_BUFFER, S.mesh.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(n * sizeof(Vertex)), S.out.data());
}

const Mesh& ViewHands::glove(int side) const { return g_side[side].mesh; }
const Mesh& ViewHands::sleeve() const { return g_sleeve; }
