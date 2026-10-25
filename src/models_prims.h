#pragma once
// Smooth-shaded organic primitives used by models.cpp / models_weapons.cpp.
// Everything is a "loft": a stack of rings (squircle cross-sections) swept along a path.
// Normals come from finite differences of the ring grid, so any shape is smooth-shaded
// and winding is auto-corrected against those normals.
#include "render.h"
#include "math.h"
#include <vector>
#include <cmath>

namespace mp {
inline float g_detail = 1.0f;   // mesh density multiplier (enemy meshes are built with a reduced value)
inline int dseg(int n, int lo = 6) { return std::max(lo, (int)(n * g_detail + 0.5f)); }

struct Ring {
    Vec3 c, u, v;     // centre and the two in-plane axes
    float a = 0, b = 0; // half extents along u / v
    float n = 2.0f;   // squircle exponent (2 = ellipse, 4 = rounded rect)
    float shade = 1.0f;
};

// section for an extrusion along a local axis
struct Sec {
    float z, a, b;
    float ox = 0, oy = 0;
    float n = 2.0f;
    float shade = 1.0f;
    Sec(float z_, float a_, float b_, float ox_ = 0, float oy_ = 0, float n_ = 2.0f, float sh = 1.0f)
        : z(z_), a(a_), b(b_), ox(ox_), oy(oy_), n(n_), shade(sh) {}
};

inline Mat4 fromAxes(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& p) {
    Mat4 r;
    r.m[0] = x.x; r.m[1] = x.y; r.m[2] = x.z;
    r.m[4] = y.x; r.m[5] = y.y; r.m[6] = y.z;
    r.m[8] = z.x; r.m[9] = z.y; r.m[10] = z.z;
    r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z;
    return r;
}
// frame whose local +Z points along zdir
inline Mat4 basisZ(const Vec3& p, const Vec3& zdir, Vec3 upHint = Vec3(0, 1, 0)) {
    Vec3 z = normalize(zdir);
    Vec3 x = cross(upHint, z);
    if (length2(x) < 1e-6f) x = cross(Vec3(1, 0, 0), z);
    if (length2(x) < 1e-6f) x = cross(Vec3(0, 0, 1), z);
    x = normalize(x);
    Vec3 y = cross(z, x);
    return fromAxes(x, y, z, p);
}
// frame whose local -Y points along dir (bones that hang down their local Y axis), local Z = zHint orthogonalised
inline Mat4 basisBone(const Vec3& p, const Vec3& dir, const Vec3& zHint) {
    Vec3 y = -normalize(dir);
    Vec3 z = zHint - y * dot(zHint, y);
    if (length2(z) < 1e-6f) z = Vec3(0, 0, 1) - y * y.z;
    if (length2(z) < 1e-6f) z = Vec3(1, 0, 0);
    z = normalize(z);
    Vec3 x = cross(y, z);
    return fromAxes(x, y, z, p);
}
inline Mat4 T(float x, float y, float z) { return Mat4::translation(Vec3(x, y, z)); }
inline Mat4 T(const Vec3& v) { return Mat4::translation(v); }
inline Mat4 RX(float a) { return Mat4::rotationX(a); }
inline Mat4 RY(float a) { return Mat4::rotationY(a); }
inline Mat4 RZ(float a) { return Mat4::rotationZ(a); }

inline float sqpow(float x, float n) {
    if (n == 2.0f) return x;
    float s = x < 0 ? -1.0f : 1.0f;
    return s * std::pow(std::fabs(x), 2.0f / n);
}

inline void addTriFix(MeshBuilder& mb, uint32_t a, uint32_t b, uint32_t c) {
    const Vertex& va = mb.vertices[a];
    const Vertex& vb = mb.vertices[b];
    const Vertex& vc = mb.vertices[c];
    Vec3 g = cross(vb.pos - va.pos, vc.pos - va.pos);
    if (length2(g) < 1e-14f) return;
    Vec3 ns = va.normal + vb.normal + vc.normal;
    if (dot(g, ns) < 0) std::swap(b, c);
    mb.indices.push_back(a); mb.indices.push_back(b); mb.indices.push_back(c);
}

inline void loftRings(MeshBuilder& mb, const std::vector<Ring>& R, int segs, const Vec3& col,
                      float uvW = 0.3f, bool capS = true, bool capE = true) {
    int K = (int)R.size();
    if (K < 2) return;
    segs = dseg(segs);
    int W = segs + 1;
    std::vector<Vec3> P((size_t)K * W);
    std::vector<float> arc(K, 0.0f);
    for (int k = 1; k < K; k++) arc[k] = arc[k - 1] + length(R[k].c - R[k - 1].c);
    for (int k = 0; k < K; k++) {
        for (int j = 0; j <= segs; j++) {
            float th = 2.0f * PI * (float)(j % segs) / segs;
            float ex = sqpow(std::cos(th), R[k].n), ey = sqpow(std::sin(th), R[k].n);
            P[k * W + j] = R[k].c + R[k].u * (R[k].a * ex) + R[k].v * (R[k].b * ey);
        }
    }
    uint32_t base = (uint32_t)mb.vertices.size();
    for (int k = 0; k < K; k++) {
        float perim = 2.0f * PI * std::max(R[k].a, R[k].b);
        for (int j = 0; j <= segs; j++) {
            int jm = (j - 1 + segs) % segs, jp = (j + 1) % segs;
            Vec3 dth = P[k * W + jp] - P[k * W + jm];
            Vec3 dk = P[std::min(k + 1, K - 1) * W + j] - P[std::max(k - 1, 0) * W + j];
            Vec3 n = cross(dth, dk);
            float l = length(n);
            Vec3 out = P[k * W + j] - R[k].c;
            if (l < 1e-9f) {
                Vec3 dir = (k == 0) ? (R[0].c - R[1].c) : (k == K - 1 ? (R[K - 1].c - R[K - 2].c) : out);
                n = normalize(dir);
            } else {
                n = n / l;
                if (length2(out) > 1e-10f && dot(n, out) < 0) n = -n;
            }
            Vertex v;
            v.pos = P[k * W + j];
            v.normal = n;
            v.uv = Vec2((float)j / segs * perim / uvW, arc[k] / uvW);
            v.color = col * R[k].shade;
            mb.vertices.push_back(v);
        }
    }
    for (int k = 0; k < K - 1; k++)
        for (int j = 0; j < segs; j++) {
            uint32_t i0 = base + k * W + j, i1 = base + k * W + j + 1;
            uint32_t i2 = base + (k + 1) * W + j + 1, i3 = base + (k + 1) * W + j;
            addTriFix(mb, i0, i1, i2);
            addTriFix(mb, i0, i2, i3);
        }
    auto cap = [&](int k, const Vec3& nrm) {
        if (R[k].a < 1e-4f || R[k].b < 1e-4f) return;
        uint32_t cb = (uint32_t)mb.vertices.size();
        Vertex cv; cv.pos = R[k].c; cv.normal = nrm; cv.uv = Vec2(0.5f, 0.5f); cv.color = col * R[k].shade;
        mb.vertices.push_back(cv);
        for (int j = 0; j < segs; j++) {
            Vertex v = mb.vertices[base + k * W + j];
            v.normal = nrm;
            v.uv = Vec2(0.5f + 0.5f * std::cos(2 * PI * j / segs), 0.5f + 0.5f * std::sin(2 * PI * j / segs));
            mb.vertices.push_back(v);
        }
        for (int j = 0; j < segs; j++) addTriFix(mb, cb, cb + 1 + j, cb + 1 + (j + 1) % segs);
    };
    if (capS) cap(0, normalize(R[0].c - R[1].c));
    if (capE) cap(K - 1, normalize(R[K - 1].c - R[K - 2].c));
}

// Extrude sections along the local +Z of frame M. u = local X, v = local Y.
inline void extrude(MeshBuilder& mb, const Mat4& M, const std::vector<Sec>& s, int segs,
                    const Vec3& col, float uvW = 0.3f, bool capS = true, bool capE = true) {
    Vec3 u = normalize(M.transformDir(Vec3(1, 0, 0)));
    Vec3 v = normalize(M.transformDir(Vec3(0, 1, 0)));
    std::vector<Ring> R;
    for (auto& q : s) {
        Ring r;
        r.c = M.transformPoint(Vec3(q.ox, q.oy, q.z));
        r.u = u; r.v = v; r.a = q.a; r.b = q.b; r.n = q.n; r.shade = q.shade;
        R.push_back(r);
    }
    loftRings(mb, R, segs, col, uvW, capS, capE);
}

// Extrude with explicit axes (centre line along axisDir from origin; sections' z = distance along axis)
inline void extrudeAxis(MeshBuilder& mb, const Vec3& origin, const Vec3& axisDir, const Vec3& uDir, const Vec3& vDir,
                        const std::vector<Sec>& s, int segs, const Vec3& col, float uvW = 0.3f,
                        bool capS = true, bool capE = true) {
    Vec3 ax = normalize(axisDir);
    std::vector<Ring> R;
    for (auto& q : s) {
        Ring r;
        r.c = origin + ax * q.z + uDir * q.ox + vDir * q.oy;
        r.u = uDir; r.v = vDir; r.a = q.a; r.b = q.b; r.n = q.n; r.shade = q.shade;
        R.push_back(r);
    }
    loftRings(mb, R, segs, col, uvW, capS, capE);
}

// Ellipsoid centred at M * 0 with radii r (local axes), poles along local Z.
inline void ellipsoid(MeshBuilder& mb, const Mat4& M, const Vec3& r, const Vec3& col,
                      int segs = 20, int rings = 12, float shadeLo = 1.0f, float shadeHi = 1.0f) {
    std::vector<Sec> s;
    rings = dseg(rings, 6);
    for (int i = 0; i <= rings; i++) {
        float f = (float)i / rings;
        float ph = f * PI;
        s.push_back(Sec(-r.z * std::cos(ph), r.x * std::sin(ph), r.y * std::sin(ph), 0, 0, 2.0f, lerpf(shadeLo, shadeHi, f)));
    }
    extrude(mb, M, s, segs, col, 0.3f, false, false);
}
inline void ellipsoid(MeshBuilder& mb, const Vec3& c, const Vec3& r, const Vec3& col, int segs = 20, int rings = 12) {
    ellipsoid(mb, T(c), r, col, segs, rings);
}

// Tapered capsule from p0 to p1; ex/ey scale the cross-section (elliptical limbs). bulge widens the middle.
inline void capsule(MeshBuilder& mb, const Vec3& p0, const Vec3& p1, float r0, float r1, const Vec3& col,
                    int segs = 14, float bulge = 0.0f, float ex = 1.0f, float ey = 1.0f,
                    const Vec3& upHint = Vec3(0, 1, 0), float shade0 = 1.0f, float shade1 = 1.0f) {
    Vec3 d = p1 - p0;
    float len = length(d);
    if (len < 1e-5f) return;
    Mat4 M = basisZ(p0, d, upHint);
    std::vector<Sec> s;
    int cs = dseg(5, 3);
    for (int i = 0; i < cs; i++) {
        float ph = (PI * 0.5f) * (float)i / cs;
        s.push_back(Sec(-r0 * std::cos(ph), r0 * std::sin(ph) * ex, r0 * std::sin(ph) * ey, 0, 0, 2.0f, shade0));
    }
    int mid = dseg(4, 2);
    for (int i = 0; i <= mid; i++) {
        float f = (float)i / mid;
        float rr = lerpf(r0, r1, f) * (1.0f + bulge * std::sin(f * PI));
        s.push_back(Sec(len * f, rr * ex, rr * ey, 0, 0, 2.0f, lerpf(shade0, shade1, f)));
    }
    for (int i = 1; i <= cs; i++) {
        float ph = (PI * 0.5f) * (1.0f - (float)i / cs);
        s.push_back(Sec(len + r1 * std::cos(ph), r1 * std::sin(ph) * ex, r1 * std::sin(ph) * ey, 0, 0, 2.0f, shade1));
    }
    extrude(mb, M, s, segs, col, 0.3f, false, false);
}

// Rounded box (squircle pillow) centred at M*0, size = full extents (x,y,z); extruded along local Z.
inline void pillow(MeshBuilder& mb, const Mat4& M, const Vec3& size, const Vec3& col,
                   float bevel = 0.012f, float n = 3.6f, int segs = 20) {
    float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
    float bv = std::min(bevel, hz * 0.9f);
    float m = std::min(bevel, std::min(hx, hy) * 0.9f);
    float s0 = 1.0f - m / std::max(hx, 1e-4f) * 0.9f;
    float s1 = 1.0f - m / std::max(hx, 1e-4f) * 0.35f;
    std::vector<Sec> s;
    s.push_back(Sec(-hz, hx * s0, hy * s0, 0, 0, n));
    s.push_back(Sec(-hz + bv * 0.35f, hx * s1, hy * s1, 0, 0, n));
    s.push_back(Sec(-hz + bv, hx, hy, 0, 0, n));
    s.push_back(Sec(hz - bv, hx, hy, 0, 0, n));
    s.push_back(Sec(hz - bv * 0.35f, hx * s1, hy * s1, 0, 0, n));
    s.push_back(Sec(hz, hx * s0, hy * s0, 0, 0, n));
    extrude(mb, M, s, segs, col, 0.3f, true, true);
}
inline void pillow(MeshBuilder& mb, const Vec3& c, const Vec3& size, const Vec3& col, float bevel = 0.012f, float n = 3.6f) {
    pillow(mb, T(c), size, col, bevel, n);
}

// Circular tube along a polyline with per-point radius; rounded ends.
inline void tube(MeshBuilder& mb, const std::vector<Vec3>& pts, const std::vector<float>& radii, const Vec3& col,
                 int segs = 10, float uvW = 0.3f) {
    int K = (int)pts.size();
    if (K < 2) return;
    std::vector<Vec3> tan(K);
    for (int k = 0; k < K; k++) {
        Vec3 a = pts[std::max(k - 1, 0)], b = pts[std::min(k + 1, K - 1)];
        tan[k] = normalize(b - a);
    }
    Vec3 u = cross(tan[0], Vec3(0, 1, 0));
    if (length2(u) < 1e-6f) u = cross(tan[0], Vec3(1, 0, 0));
    u = normalize(u);
    std::vector<Ring> R;
    auto mk = [&](const Vec3& c, const Vec3& uu, const Vec3& vv, float r) {
        Ring q; q.c = c; q.u = uu; q.v = vv; q.a = r; q.b = r; R.push_back(q);
    };
    std::vector<Vec3> us(K), vs(K);
    for (int k = 0; k < K; k++) {
        u = u - tan[k] * dot(u, tan[k]);
        u = normalize(u);
        us[k] = u;
        vs[k] = cross(tan[k], u);
    }
    // start cap
    mk(pts[0] - tan[0] * radii[0], us[0], vs[0], 0.0f);
    mk(pts[0] - tan[0] * radii[0] * 0.7f, us[0], vs[0], radii[0] * 0.72f);
    for (int k = 0; k < K; k++) mk(pts[k], us[k], vs[k], radii[k]);
    mk(pts[K - 1] + tan[K - 1] * radii[K - 1] * 0.7f, us[K - 1], vs[K - 1], radii[K - 1] * 0.72f);
    mk(pts[K - 1] + tan[K - 1] * radii[K - 1], us[K - 1], vs[K - 1], 0.0f);
    loftRings(mb, R, segs, col, uvW, false, false);
}

// Cylinder along local Z of M (from z0 to z1), with optional end chamfer.
inline void cyl(MeshBuilder& mb, const Mat4& M, float z0, float z1, float r, const Vec3& col, int segs = 16,
                float chamfer = 0.0f, float uvW = 0.3f, float shade = 1.0f) {
    std::vector<Sec> s;
    float ch = std::min(chamfer, std::fabs(z1 - z0) * 0.4f);
    float zs = z1 >= z0 ? 1.0f : -1.0f;
    if (ch > 0) {
        s.push_back(Sec(z0, r - ch, r - ch, 0, 0, 2.0f, shade));
        s.push_back(Sec(z0 + zs * ch * 0.4f, r - ch * 0.25f, r - ch * 0.25f, 0, 0, 2.0f, shade));
        s.push_back(Sec(z0 + zs * ch, r, r, 0, 0, 2.0f, shade));
        s.push_back(Sec(z1 - zs * ch, r, r, 0, 0, 2.0f, shade));
        s.push_back(Sec(z1 - zs * ch * 0.4f, r - ch * 0.25f, r - ch * 0.25f, 0, 0, 2.0f, shade));
        s.push_back(Sec(z1, r - ch, r - ch, 0, 0, 2.0f, shade));
    } else {
        s.push_back(Sec(z0, r, r, 0, 0, 2.0f, shade));
        s.push_back(Sec(z1, r, r, 0, 0, 2.0f, shade));
    }
    extrude(mb, M, s, segs, col, uvW, true, true);
}

} // namespace mp
