#include "level_kit.h"
#include "depth_mesh.h"
#include "level_audit.h"
#include "vegetation.h"
#include "interactive_world.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <functional>

// ------------------------------------------------------------------ helpers

Mat4 matTY(const Vec3& t, float yaw) { return Mat4::translation(t) * Mat4::rotationY(yaw); }

float lvNoise3(float x, float y, float z, unsigned seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y), zi = (int)std::floor(z);
    float xf = x - xi, yf = y - yi, zf = z - zi;
    auto h = [&](int a, int b, int c) {
        return hashf((unsigned)(a * 73856093) ^ (unsigned)(b * 19349663) ^ (unsigned)(c * 83492791) ^ (seed * 2654435761u));
    };
    float u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf), w = zf * zf * (3 - 2 * zf);
    float c000 = h(xi, yi, zi), c100 = h(xi + 1, yi, zi), c010 = h(xi, yi + 1, zi), c110 = h(xi + 1, yi + 1, zi);
    float c001 = h(xi, yi, zi + 1), c101 = h(xi + 1, yi, zi + 1), c011 = h(xi, yi + 1, zi + 1), c111 = h(xi + 1, yi + 1, zi + 1);
    return lerpf(lerpf(lerpf(c000, c100, u), lerpf(c010, c110, u), v),
                 lerpf(lerpf(c001, c101, u), lerpf(c011, c111, u), v), w);
}

float LevelKit::rnd() {
    rngState = rngState * 1664525u + 1013904223u;
    return ((rngState >> 8) & 0xffffff) / 16777215.0f;
}

std::function<void(const MeshBuilder*,int)> g_buildBallisticHook;
size_t g_kitLastIndices = 0, g_kitLastVerts = 0; int g_kitLastDraws = 0;   // perf proxy of the last finish() (rust_test.cpp)
void LevelKit::finish(Mesh* out) {
    g_kitLastIndices = g_kitLastVerts = 0; g_kitLastDraws = 0;
    for (int i = 0; i < MAT_COUNT; i++) { g_kitLastIndices += mb[i].indices.size(); g_kitLastVerts += mb[i].vertices.size(); if (!mb[i].indices.empty()) g_kitLastDraws++; out[i] = mb[i].build(); }   // plain meshes: shadow pass + tests
    auditLevelMeshes(mb,MAT_COUNT);
    if(desertPalette)uploadShadowDepthBatches(mb,MAT_COUNT);else releaseShadowDepthBatches();
    vegetationPhysicsProxy(naturePhysics);
    if(g_buildBallisticHook) {
        // Only the CPU bullet world sees the retained primitive triangles. Never
        // upload them into the visible world or its opaque shadow/depth streams.
        auto& proxy=mb[MAT_WHITE];
        const auto vertices=proxy.vertices.size(),indices=proxy.indices.size();
        proxy.vertices.insert(proxy.vertices.end(),naturePhysics.vertices.begin(),naturePhysics.vertices.end());
        for(auto index:naturePhysics.indices)proxy.indices.push_back(static_cast<uint32_t>(vertices)+index);
        auto staticBase=static_cast<uint32_t>(proxy.vertices.size());
        proxy.vertices.insert(proxy.vertices.end(),retainedStaticPhysics.vertices.begin(),retainedStaticPhysics.vertices.end());
        for(auto index:retainedStaticPhysics.indices)proxy.indices.push_back(staticBase+index);
        try {g_buildBallisticHook(mb,MAT_COUNT);}
        catch(...) {proxy.vertices.resize(vertices);proxy.indices.resize(indices);throw;}
        proxy.vertices.resize(vertices);proxy.indices.resize(indices);
    }
    levelBakeAO(mb, col);          // then a split + AO-shaded copy for the depth pre-pass and colour pass (g_levelChunks)
    levelBuildChunks(mb);
    logLine("bake: ao %.0f ms (verts %zu -> %zu), chunks %zu in %.0f ms", g_bakeAoMs, g_bakeAoVertsBefore, g_bakeAoVertsAfter, g_levelChunks.size(), g_bakeChunkMs);
}

void LevelKit::colYaw(const Vec3& c, const Vec3& s, float yaw) {
    float ca = std::fabs(std::cos(yaw)), sa = std::fabs(std::sin(yaw));
    Vec3 e(s.x * 0.5f * ca + s.z * 0.5f * sa, s.y * 0.5f, s.x * 0.5f * sa + s.z * 0.5f * ca);
    col.push_back({c - e, c + e});
    col.back().mat = tagMat;
}

// A single AABB around a yawed box leaves big empty corners (a 4.5 m car at 20 deg gets a
// 5.2 m wide box), so shots and footsteps hit air beside the body. Splitting into chunks
// along the local length keeps each AABB tight against the visible mesh.
void LevelKit::colYawChunks(const Vec3& c, const Vec3& s, float yaw, int chunks, int axis) {
    if (chunks < 1) chunks = 1;
    float sy = std::sin(yaw), cy = std::cos(yaw);
    float len = axis == 0 ? s.x : s.z;
    float seg = len / (float)chunks;
    for (int i = 0; i < chunks; i++) {
        float off = -len * 0.5f + (i + 0.5f) * seg;
        Vec3 cc = c, cs = s;
        if (axis == 0) { cc.x += cy * off; cc.z -= sy * off; cs.x = seg; }
        else           { cc.x += sy * off; cc.z += cy * off; cs.z = seg; }
        colYaw(cc, cs, yaw);
    }
}

// oriented triangle emit (fixes winding so the geometric normal agrees with the vertex normals)
static void emitTri(MeshBuilder& B, const Vertex& a, const Vertex& b, const Vertex& c) {
    Vec3 g = cross(b.pos - a.pos, c.pos - a.pos);
    if (length2(g) < 1e-12f) return;
    Vec3 n = a.normal + b.normal + c.normal;
    uint32_t base = (uint32_t)B.vertices.size();
    B.vertices.push_back(a); B.vertices.push_back(b); B.vertices.push_back(c);
    if (dot(g, n) >= 0) { B.indices.push_back(base); B.indices.push_back(base + 1); B.indices.push_back(base + 2); }
    else { B.indices.push_back(base); B.indices.push_back(base + 2); B.indices.push_back(base + 1); }
}
static void emitQuad(MeshBuilder& B, const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
    emitTri(B, a, b, c);
    emitTri(B, a, c, d);
}
static Vertex mkv(const Vec3& p, const Vec3& n, float u, float v, const Vec3& col) {
    Vertex x; x.pos = p; x.normal = n; x.uv = Vec2(u, v); x.color = col; return x;
}

// ------------------------------------------------------------------ basic primitives
static float materialUV(const LevelKit& kit,int mat,float authored) {
    int visual=kit.visualMaterial(mat);
    return visual>=MAT_DESERT_SAND?materialDesc(visual).repeatMeters:authored;
}

void LevelKit::box(int mat, Vec3 c, Vec3 s, Vec3 color, bool collide, float uv) {
    uv=materialUV(*this,mat,uv);
    uv=std::isfinite(uv)&&uv>0?uv:2.0f;
    size_t first=mesh(mat).vertices.size();mesh(mat).addBox(c, s, color, uv);
    // World-anchored UVs keep adjoining wall segments/floors continuous around openings.
    for(size_t i=first;i<mesh(mat).vertices.size();i++){auto& v=mesh(mat).vertices[i];const auto& p=v.pos;const auto& n=v.normal;
        v.uv=std::fabs(n.y)>.5f?Vec2(p.x/uv,(n.y>0?-p.z:p.z)/uv):std::fabs(n.z)>.5f?Vec2((n.z>0?p.x:-p.x)/uv,p.y/uv):Vec2((n.x>0?-p.z:p.z)/uv,p.y/uv);}

    if (collide) { colBox(c, s); col.back().mat = materialDesc(mat).physicalParent; }
}
void LevelKit::boxM(int mat, const Mat4& m, Vec3 s, Vec3 color, float uv) {
    uv=materialUV(*this,mat,uv);
    mesh(mat).addBoxMat(m, s, color, uv);
}
void LevelKit::plane(int mat, Vec3 c, float sx, float sz, Vec3 color, float uv, float y) {
    uv=materialUV(*this,mat,uv);
    uv=std::isfinite(uv)&&uv>0?uv:2.0f;
    size_t first=mesh(mat).vertices.size();mesh(mat).addPlaneXZ(c, sx, sz, color, uv, y);
    for(size_t i=first;i<mesh(mat).vertices.size();i++){auto& v=mesh(mat).vertices[i];v.uv=Vec2(v.pos.x/uv,-v.pos.z/uv);}
    if (mat != MAT_WHITE) surfZoneAdd(c.x, c.z, sx, sz, materialDesc(mat).physicalParent, y);   // ground surface zone (footstep sounds)
    // graphics detail: deterministic splat patches (dirt, stains, worn areas) on
    // large ground planes so lands stop reading as one flat texture. Visual only.
    if (sx > 14.0f && sz > 14.0f && mat != MAT_WHITE) {
        unsigned seed = (unsigned)(std::fabs(c.x) * 131.0f + std::fabs(c.z) * 197.0f + sx * 17.0f) + 12345u;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
        int patches = (int)std::min(90.0f, sx * sz / 220.0f);
        for (int i = 0; i < patches; i++) {
            float px = c.x + (rnd() - 0.5f) * sx * 0.92f;
            float pz = c.z + (rnd() - 0.5f) * sz * 0.92f;
            float pr = 1.2f + rnd() * 3.6f;
            float tone = 0.62f + rnd() * 0.5f;
            Vec3 pc = color * tone;
            if (rnd() < 0.3f) pc = Vec3(pc.x * 1.05f, pc.y * 0.92f, pc.z * 0.78f);  // dirt-brown shift
            MeshBuilder& B = mesh(mat);
            B.addPlaneXZ(Vec3(px, 0, pz), pr * 2.0f, pr * (1.2f + rnd()), pc, uv, y + 0.012f + rnd() * 0.01f);
        }
    }
}

void LevelKit::cylM(int mat, const Mat4& m, float r, float h, Vec3 color, int seg, float uv, bool caps) {
    uv=materialUV(*this,mat,uv);
    std::vector<LP> p;
    if (caps) p.push_back(LP(0, 0, true));
    p.push_back(LP(r, 0, true));
    p.push_back(LP(r, h, true));
    if (caps) p.push_back(LP(0, h, true));
    // side normals must be smooth across the seam, so build explicitly without hard sides
    MeshBuilder& B = mesh(mat);
    float circ = 2.0f * PI * r / uv;
    for (int i = 0; i < seg; i++) {
        float a0 = (float)i / seg * 2.0f * PI, a1 = (float)(i + 1) / seg * 2.0f * PI;
        Vec3 n0(std::cos(a0), 0, std::sin(a0)), n1(std::cos(a1), 0, std::sin(a1));
        Vec3 p0 = m.transformPoint(n0 * r), p1 = m.transformPoint(n1 * r);
        Vec3 p2 = m.transformPoint(n1 * r + Vec3(0, h, 0)), p3 = m.transformPoint(n0 * r + Vec3(0, h, 0));
        Vec3 w0 = normalize(m.transformDir(n0)), w1 = normalize(m.transformDir(n1));
        float u0 = (float)i / seg * circ, u1 = (float)(i + 1) / seg * circ, hv = h / uv;
        emitQuad(B, mkv(p0, w0, u0, 0, color), mkv(p1, w1, u1, 0, color), mkv(p2, w1, u1, hv, color), mkv(p3, w0, u0, hv, color));
        if (caps) {
            Vec3 up = normalize(m.transformDir(Vec3(0, 1, 0)));
            Vec3 c0 = m.transformPoint(Vec3(0, 0, 0)), c1 = m.transformPoint(Vec3(0, h, 0));
            emitTri(B, mkv(c0, -up, 0.5f, 0.5f, color), mkv(p0, -up, 0.5f + 0.5f * n0.x, 0.5f + 0.5f * n0.z, color), mkv(p1, -up, 0.5f + 0.5f * n1.x, 0.5f + 0.5f * n1.z, color));
            emitTri(B, mkv(c1, up, 0.5f, 0.5f, color), mkv(p3, up, 0.5f + 0.5f * n0.x, 0.5f + 0.5f * n0.z, color), mkv(p2, up, 0.5f + 0.5f * n1.x, 0.5f + 0.5f * n1.z, color));
        }
    }
}

void LevelKit::cyl(int mat, Vec3 base, float r, float h, Vec3 color, bool collide, int seg, float uv) {
    uv=materialUV(*this,mat,uv);
    cylM(mat, Mat4::translation(base), r, h, color, seg, uv, true);
    if (collide) { col.push_back({base - Vec3(r, 0, r), base + Vec3(r, h, r)}); col.back().mat = materialDesc(mat).physicalParent; }
}

// ------------------------------------------------------------------ smooth primitives

void LevelKit::lathe(int mat, const Mat4& m, const std::vector<LP>& prof, int segs, Vec3 color, float uv) {
    uv=materialUV(*this,mat,uv);
    int n = (int)prof.size();
    if (n < 2) return;
    MeshBuilder& B = mesh(mat);
    std::vector<Vec2> sn(n - 1);
    std::vector<char> deg(n - 1, 0);
    std::vector<float> arc(n, 0.0f);
    float rmax = 0.001f;
    for (int i = 0; i < n; i++) rmax = std::max(rmax, prof[i].r);
    for (int i = 0; i < n - 1; i++) {
        float dr = prof[i + 1].r - prof[i].r, dy = prof[i + 1].y - prof[i].y;
        float l = std::sqrt(dr * dr + dy * dy);
        if (l < 1e-6f) { deg[i] = 1; sn[i] = Vec2(1, 0); arc[i + 1] = arc[i]; continue; }
        sn[i] = Vec2(dy / l, -dr / l);
        arc[i + 1] = arc[i] + l;
    }
    auto nrm2 = [](Vec2 a) { float l = std::sqrt(a.x * a.x + a.y * a.y); return l > 1e-6f ? Vec2(a.x / l, a.y / l) : Vec2(1, 0); };
    float circ = 2.0f * PI * rmax / uv;
    for (int i = 0; i < n - 1; i++) {
        if (deg[i]) continue;
        Vec2 n0 = sn[i], n1 = sn[i];
        if (!prof[i].hard && i > 0 && !deg[i - 1]) n0 = nrm2(Vec2(sn[i - 1].x + sn[i].x, sn[i - 1].y + sn[i].y));
        if (!prof[i + 1].hard && i + 2 < n && !deg[i + 1]) n1 = nrm2(Vec2(sn[i].x + sn[i + 1].x, sn[i].y + sn[i + 1].y));
        bool planar = std::fabs(sn[i].y) > 0.75f;
        Vec3 c0 = color * prof[i].shade, c1 = color * prof[i + 1].shade;
        for (int j = 0; j < segs; j++) {
            float a0 = (float)j / segs * 2.0f * PI, a1 = (float)(j + 1) / segs * 2.0f * PI;
            float ca0 = std::cos(a0), sa0 = std::sin(a0), ca1 = std::cos(a1), sa1 = std::sin(a1);
            Vec3 p00(prof[i].r * ca0, prof[i].y, prof[i].r * sa0), p01(prof[i].r * ca1, prof[i].y, prof[i].r * sa1);
            Vec3 p10(prof[i + 1].r * ca0, prof[i + 1].y, prof[i + 1].r * sa0), p11(prof[i + 1].r * ca1, prof[i + 1].y, prof[i + 1].r * sa1);
            Vec3 nn00(n0.x * ca0, n0.y, n0.x * sa0), nn01(n0.x * ca1, n0.y, n0.x * sa1);
            Vec3 nn10(n1.x * ca0, n1.y, n1.x * sa0), nn11(n1.x * ca1, n1.y, n1.x * sa1);
            float u0 = (float)j / segs * circ, u1 = (float)(j + 1) / segs * circ;
            Vec2 t00(u0, arc[i] / uv), t01(u1, arc[i] / uv), t10(u0, arc[i + 1] / uv), t11(u1, arc[i + 1] / uv);
            if (planar) {
                t00 = Vec2(0.5f + p00.x / uv, 0.5f + p00.z / uv); t01 = Vec2(0.5f + p01.x / uv, 0.5f + p01.z / uv);
                t10 = Vec2(0.5f + p10.x / uv, 0.5f + p10.z / uv); t11 = Vec2(0.5f + p11.x / uv, 0.5f + p11.z / uv);
            }
            auto V = [&](Vec3 p, Vec3 nv, Vec2 t, Vec3 cc) {
                return mkv(m.transformPoint(p), normalize(m.transformDir(nv)), t.x, t.y, cc);
            };
            Vertex a = V(p00, nn00, t00, c0), b = V(p01, nn01, t01, c0), c = V(p11, nn11, t11, c1), d = V(p10, nn10, t10, c1);
            if (prof[i].r < 1e-5f) emitTri(B, a, c, d);
            else if (prof[i + 1].r < 1e-5f) emitTri(B, a, b, c);
            else emitQuad(B, a, b, c, d);
        }
    }
}

// generic grid -> mesh with smooth normals from neighbours
static void emitGrid(MeshBuilder& B, const std::vector<Vec3>& P, const std::vector<Vec2>& UV, int nu, int nv,
                     bool wrapU, const Vec3& color, const std::function<Vec3(int, int)>& fallbackN,
                     const std::function<Vec3(int, int)>& outward, const std::vector<Vec3>* colors = nullptr) {
    // P is (nv+1) rows x (nu+1) columns
    auto at = [&](int i, int j) -> const Vec3& { return P[i * (nu + 1) + j]; };
    std::vector<Vec3> N(P.size());
    for (int i = 0; i <= nv; i++) for (int j = 0; j <= nu; j++) {
        int jm = j - 1, jp = j + 1;
        if (wrapU) { if (jm < 0) jm = nu - 1; if (jp > nu) jp = 1; }
        else { jm = std::max(jm, 0); jp = std::min(jp, nu); }
        int im = std::max(i - 1, 0), ip = std::min(i + 1, nv);
        Vec3 du = at(i, jp) - at(i, jm), dv = at(ip, j) - at(im, j);
        Vec3 nn = cross(dv, du);
        if (length2(nn) < 1e-10f) nn = fallbackN(i, j);
        nn = normalize(nn);
        if (outward && dot(nn, outward(i, j)) < 0) nn = -nn;
        N[i * (nu + 1) + j] = nn;
    }
    for (int i = 0; i < nv; i++) for (int j = 0; j < nu; j++) {
        int k00 = i * (nu + 1) + j, k01 = k00 + 1, k10 = (i + 1) * (nu + 1) + j, k11 = k10 + 1;
        auto cc = [&](int k) { return colors ? (*colors)[k] : color; };
        emitQuad(B, mkv(P[k00], N[k00], UV[k00].x, UV[k00].y, cc(k00)), mkv(P[k01], N[k01], UV[k01].x, UV[k01].y, cc(k01)),
                    mkv(P[k11], N[k11], UV[k11].x, UV[k11].y, cc(k11)), mkv(P[k10], N[k10], UV[k10].x, UV[k10].y, cc(k10)));
    }
}

void LevelKit::ellipsoid(int mat, const Mat4& m, Vec3 radii, Vec3 color, int segs, int rings, float noise, unsigned seed, float uv) {
    uv=materialUV(*this,mat,uv);
    std::vector<Vec3> P((rings + 1) * (segs + 1)), C((rings + 1) * (segs + 1));
    std::vector<Vec2> UV(P.size());
    float avgR = (radii.x + radii.y + radii.z) / 3.0f;
    for (int i = 0; i <= rings; i++) {
        float t = (float)i / rings * PI;
        for (int j = 0; j <= segs; j++) {
            float ph = (float)j / segs * 2.0f * PI;
            Vec3 d(std::sin(t) * std::cos(ph), std::cos(t), std::sin(t) * std::sin(ph));
            float f = 1.0f;
            float shade = 1.0f;
            if (noise > 0) {
                float nv = lvNoise3(d.x * 1.9f + 7.0f, d.y * 1.9f + 3.0f, d.z * 1.9f + 5.0f, seed) * 0.65f +
                           lvNoise3(d.x * 4.3f + 1.0f, d.y * 4.3f, d.z * 4.3f, seed + 9) * 0.35f;
                f += noise * (nv * 2.0f - 1.0f);
                shade = 0.85f + 0.3f * nv;
            }
            int k = i * (segs + 1) + j;
            P[k] = m.transformPoint(Vec3(d.x * radii.x * f, d.y * radii.y * f, d.z * radii.z * f));
            C[k] = color * shade;
            UV[k] = Vec2((float)j / segs * 2.0f * PI * avgR / uv, (float)i / rings * PI * avgR / uv);
        }
    }
    Vec3 cen = m.transformPoint(Vec3(0, 0, 0));
    emitGrid(mesh(mat), P, UV, segs, rings, true, color,
             [&](int i, int j) { return P[i * (segs + 1) + j] - cen; },
             [&](int i, int j) { return P[i * (segs + 1) + j] - cen; }, &C);
}

void LevelKit::torus(int mat, const Mat4& m, float R, float r, Vec3 color, int segs, int sides, float uv) {
    uv=materialUV(*this,mat,uv);
    MeshBuilder& B = mesh(mat);
    auto pos = [&](int i, int j) {
        float u = (float)i / segs * 2 * PI, v = (float)j / sides * 2 * PI;
        Vec3 c(R * std::cos(u), 0, R * std::sin(u));
        Vec3 n(std::cos(v) * std::cos(u), std::sin(v), std::cos(v) * std::sin(u));
        return std::make_pair(c + n * r, n);
    };
    for (int i = 0; i < segs; i++) for (int j = 0; j < sides; j++) {
        auto a = pos(i, j), b = pos(i + 1, j), c = pos(i + 1, j + 1), d = pos(i, j + 1);
        auto V = [&](std::pair<Vec3, Vec3>& pp, float u, float v) {
            return mkv(m.transformPoint(pp.first), normalize(m.transformDir(pp.second)), u, v, color);
        };
        float u0 = (float)i / segs * uv * 6.0f, u1 = (float)(i + 1) / segs * uv * 6.0f;
        float v0 = (float)j / sides * uv, v1 = (float)(j + 1) / sides * uv;
        emitQuad(B, V(a, u0, v0), V(b, u1, v0), V(c, u1, v1), V(d, u0, v1));
    }
}

void LevelKit::rbox(int mat, const Mat4& m, Vec3 size, float rad, Vec3 color, int segs, float uv) {
    uv=materialUV(*this,mat,uv);
    MeshBuilder& B = mesh(mat);
    Vec3 h = size * 0.5f;
    rad = std::min(rad, std::min(h.x, std::min(h.y, h.z)) * 0.98f);
    auto samples = [&](float hh) {
        std::vector<float> s;
        for (int i = 0; i <= segs; i++) s.push_back(-hh + rad * i / segs);
        for (int i = 0; i <= segs; i++) s.push_back(hh - rad + rad * i / segs);
        return s;
    };
    std::vector<float> sm[3] = {samples(h.x), samples(h.y), samples(h.z)};
    float hv[3] = {h.x, h.y, h.z};
    for (int a = 0; a < 3; a++) for (int sg = -1; sg <= 1; sg += 2) {
        int b = (a + 1) % 3, c = (a + 2) % 3;
        int nb = (int)sm[b].size(), nc = (int)sm[c].size();
        std::vector<Vertex> vs((size_t)nb * nc);
        for (int ib = 0; ib < nb; ib++) for (int ic = 0; ic < nc; ic++) {
            float p[3];
            p[a] = sg * hv[a]; p[b] = sm[b][ib]; p[c] = sm[c][ic];
            float in[3], d[3];
            for (int k = 0; k < 3; k++) { in[k] = clampf(p[k], -hv[k] + rad, hv[k] - rad); d[k] = p[k] - in[k]; }
            Vec3 n = normalize(Vec3(d[0], d[1], d[2]));
            Vec3 pos(in[0] + n.x * rad, in[1] + n.y * rad, in[2] + n.z * rad);
            vs[(size_t)ib * nc + ic] = mkv(m.transformPoint(pos), normalize(m.transformDir(n)),
                                           p[b] / uv + 3.0f * a, p[c] / uv + 5.0f * sg, color);
        }
        for (int ib = 0; ib + 1 < nb; ib++) for (int ic = 0; ic + 1 < nc; ic++) {
            emitQuad(B, vs[(size_t)ib * nc + ic], vs[(size_t)(ib + 1) * nc + ic], vs[(size_t)(ib + 1) * nc + ic + 1], vs[(size_t)ib * nc + ic + 1]);
        }
    }
}

void LevelKit::tube(int mat, Vec3 a, Vec3 b, float r, Vec3 color, bool collide, int seg, bool caps) {
    Vec3 d = b - a;
    float L = length(d);
    if (L < 1e-4f) return;
    Vec3 y = d / L;
    Vec3 ref = std::fabs(y.y) > 0.95f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
    Vec3 x = normalize(cross(ref, y));
    Vec3 z = cross(x, y);
    Mat4 m;
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z;
    m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z;
    m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = a.x; m.m[13] = a.y; m.m[14] = a.z;
    cylM(mat, m, r, L, color, seg, 2.0f, caps);
    if (collide) {
        Vec3 mn = minv(a, b) - Vec3(r), mx = maxv(a, b) + Vec3(r);
        col.push_back({mn, mx});
    }
}

void LevelKit::vault(int mat, const Mat4& m, float halfSpan, float rise, float len, Vec3 color, int segs, float uv) {
    uv=materialUV(*this,mat,uv);
    MeshBuilder& B = mesh(mat);
    float th = 0.14f;
    for (int layer = 0; layer < 2; layer++) {
        float hs = layer == 0 ? halfSpan : halfSpan - th, rs = layer == 0 ? rise : rise - th;
        float sgn = layer == 0 ? 1.0f : -1.0f;
        for (int i = 0; i < segs; i++) {
            float a0 = (float)i / segs * PI, a1 = (float)(i + 1) / segs * PI;
            Vec3 p0(hs * std::cos(a0), rs * std::sin(a0), -len * 0.5f), p1(hs * std::cos(a1), rs * std::sin(a1), -len * 0.5f);
            Vec3 q0 = p0 + Vec3(0, 0, len), q1 = p1 + Vec3(0, 0, len);
            Vec3 n0 = normalize(Vec3(std::cos(a0) / hs, std::sin(a0) / rs, 0)) * sgn;
            Vec3 n1 = normalize(Vec3(std::cos(a1) / hs, std::sin(a1) / rs, 0)) * sgn;
            auto V = [&](Vec3 p, Vec3 n, float u, float v) { return mkv(m.transformPoint(p), normalize(m.transformDir(n)), u, v, color); };
            float u0 = (float)i / segs * PI * hs / uv, u1 = (float)(i + 1) / segs * PI * hs / uv;
            emitQuad(B, V(p0, n0, u0, 0), V(p1, n1, u1, 0), V(q1, n1, u1, len / uv), V(q0, n0, u0, len / uv));
        }
    }
}

void LevelKit::corrugated(int mat, Vec3 origin, Vec3 uDir, Vec3 upDir, Vec3 outN, float width, float height,
                          float pitch, float depth, Vec3 color, float uv) {
    uv=materialUV(*this,mat,uv);
    MeshBuilder& B = mesh(mat);
    int periods = std::max(1, (int)std::round(width / pitch));
    float p = width / periods;
    float q = p * 0.25f;
    // profile points along u with offsets along outN
    for (int i = 0; i < periods; i++) {
        float u[5] = {i * p, i * p + q, i * p + 2 * q, i * p + 3 * q, (i + 1) * p};
        float o[5] = {0, 0, depth, depth, 0};
        for (int s = 0; s < 4; s++) {
            Vec3 a = origin + uDir * u[s] + outN * o[s], b = origin + uDir * u[s + 1] + outN * o[s + 1];
            Vec3 n = outN;
            if (s == 1) n = normalize(outN * q + uDir * (-depth));
            if (s == 3) n = normalize(outN * q + uDir * depth);
            emitQuad(B, mkv(a, n, u[s] / uv, 0, color), mkv(b, n, u[s + 1] / uv, 0, color),
                     mkv(b + upDir * height, n, u[s + 1] / uv, height / uv, color), mkv(a + upDir * height, n, u[s] / uv, height / uv, color));
        }
    }
}

// prism: profile (x across, y up) extruded along local z in [-len/2, len/2]; convex profile expected
static void prismImpl(LevelKit& k, int mat, const Mat4& m, const std::vector<Vec2>& prof, float len, Vec3 color, float uv, float smoothCos) {
    MeshBuilder& B = k.mesh(mat);
    int n = (int)prof.size();
    std::vector<Vec2> en(n);
    for (int i = 0; i < n; i++) {
        Vec2 a = prof[i], b = prof[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
        en[i] = l > 1e-6f ? Vec2(dy / l, -dx / l) : Vec2(0, 1);    // outward for CCW profile
    }
    float z0 = -len * 0.5f, z1 = len * 0.5f;
    float perim = 0;
    std::vector<float> acc(n + 1, 0.0f);
    for (int i = 0; i < n; i++) {
        Vec2 a = prof[i], b = prof[(i + 1) % n];
        perim += std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        acc[i + 1] = perim;
    }
    for (int i = 0; i < n; i++) {
        int ip = (i + n - 1) % n, in = (i + 1) % n;
        Vec2 e = en[i];
        Vec2 s0 = e, s1 = e;
        if (en[ip].x * e.x + en[ip].y * e.y > smoothCos) s0 = Vec2(en[ip].x + e.x, en[ip].y + e.y);
        if (en[in].x * e.x + en[in].y * e.y > smoothCos) s1 = Vec2(en[in].x + e.x, en[in].y + e.y);
        auto nz = [](Vec2 a) { float l = std::sqrt(a.x * a.x + a.y * a.y); return l > 1e-6f ? Vec2(a.x / l, a.y / l) : Vec2(0, 1); };
        s0 = nz(s0); s1 = nz(s1);
        Vec2 a = prof[i], b = prof[in];
        auto V = [&](Vec2 p, float z, Vec2 nn, float u, float v) {
            return mkv(m.transformPoint(Vec3(p.x, p.y, z)), normalize(m.transformDir(Vec3(nn.x, nn.y, 0))), u, v, color);
        };
        emitQuad(B, V(a, z0, s0, acc[i] / uv, 0), V(b, z0, s1, acc[i + 1] / uv, 0), V(b, z1, s1, acc[i + 1] / uv, len / uv), V(a, z1, s0, acc[i] / uv, len / uv));
    }
    for (int cap = 0; cap < 2; cap++) {
        float z = cap ? z1 : z0;
        Vec3 nn = normalize(m.transformDir(Vec3(0, 0, cap ? 1.0f : -1.0f)));
        for (int i = 1; i + 1 < n; i++) {
            auto V = [&](Vec2 p) { return mkv(m.transformPoint(Vec3(p.x, p.y, z)), nn, p.x / uv, p.y / uv, color); };
            emitTri(B, V(prof[0]), V(prof[i]), V(prof[i + 1]));
        }
    }
}

void LevelKit::prism(int mat, const Mat4& m, const std::vector<Vec2>& prof, float len, Vec3 color, float uv, float smoothCos) {
    uv=materialUV(*this,mat,uv);
    prismImpl(*this, mat, m, prof, len, color, uv, smoothCos);
}

void LevelKit::wedge(int mat, Vec3 c, Vec3 size, int dirAxis, Vec3 color, float uv) {
    uv=materialUV(*this,mat,uv);
    // triangle profile in (x along ascent, y), extruded across; rise towards dirAxis
    std::vector<Vec2> prof = {Vec2(-size.x * 0.5f, -size.y * 0.5f), Vec2(size.x * 0.5f, -size.y * 0.5f), Vec2(size.x * 0.5f, size.y * 0.5f)};
    float yaw = 0;
    float len = size.z;
    if (dirAxis == 1) yaw = PI;
    else if (dirAxis == 2) { yaw = -PI * 0.5f; }
    else if (dirAxis == 3) { yaw = PI * 0.5f; }
    if (dirAxis >= 2) len = size.z;
    // for z-ascending ramps the 'across' dimension is size.x and the run is size.z
    if (dirAxis >= 2) {
        prof = {Vec2(-size.z * 0.5f, -size.y * 0.5f), Vec2(size.z * 0.5f, -size.y * 0.5f), Vec2(size.z * 0.5f, size.y * 0.5f)};
        len = size.x;
    }
    prism(mat, matTY(c, yaw), prof, len, color, uv, 0.5f);
}

// ------------------------------------------------------------------ structure

void LevelKit::wall(int mat, bool alongX, float fixed, float from, float to, float thick, float y0, float y1,
                    Vec3 color, const std::vector<Opening>& opsIn, float uv, bool trim, Vec3 trimColor) {
    uv=materialUV(*this,mat,uv);
    std::vector<Opening> ops = opsIn;
    std::sort(ops.begin(), ops.end(), [](const Opening& a, const Opening& b) { return a.a < b.a; });
    auto seg = [&](float a, float b, float ya, float yb) {
        if (b - a < 0.02f || yb - ya < 0.02f) return;
        float ca = (a + b) * 0.5f, cy = (ya + yb) * 0.5f;
        if (alongX) box(mat, Vec3(ca, cy, fixed), Vec3(b - a, yb - ya, thick), color, true, uv);
        else box(mat, Vec3(fixed, cy, ca), Vec3(thick, yb - ya, b - a), color, true, uv);
    };
    float cur = from;
    for (auto& o : ops) {
        seg(cur, o.a, y0, y1);
        seg(o.a, o.b, y0, o.y0);
        seg(o.a, o.b, o.y1, y1);
        cur = o.b;
    }
    seg(cur, to, y0, y1);
    // Interactive sweep: every wall opening on every map becomes real glass
    // or a real door (previously only GK_WINDOW/GK_DOOR manifest items did,
    // so LevelKit/GK_WALL/GK_HOUSE buildings had open holes). Doorway =
    // floor-level, person-height, door-width; raised/tall glazing = window.
    // Wide/tall passages (arches, garages, breaches, full-height gaps) stay
    // open. Dedupe against manifest panes/doors already registered nearby.
    for (auto& o : ops) {
        float w = o.b - o.a, h = o.y1 - o.y0, sill = o.y0 - y0;
        if (w < 0.4f || h < 0.4f) continue;
        float ca = (o.a + o.b) * 0.5f;
        Vec3 base = alongX ? Vec3(ca, o.y0, fixed) : Vec3(fixed, o.y0, ca);
        float yaw = alongX ? 0.0f : 90.0f;
        auto nearExisting = [&](const Vec3& b, float bw, float bh) {
            return std::fabs(b.x - base.x) < 0.7f && std::fabs(b.z - base.z) < 0.7f &&
                   std::fabs(b.y - base.y) < 0.7f && std::fabs(bw - w) < 1.2f && std::fabs(bh - h) < 1.2f;
        };
        bool dup = false;
        for (auto& p : iwPanes()) if (nearExisting(p.base, p.w, p.h)) { dup = true; break; }
        if (!dup) for (auto& d : iwDoors()) if (nearExisting(d.base, d.w, d.h)) { dup = true; break; }
        if (dup) continue;
        bool doorway = sill <= 0.15f && h >= 1.7f && h <= 3.4f && w >= 0.75f && w <= 3.4f;
        // floor-level wide/tall passages (bays, arches, cabin mouths) stay open;
        // only raised openings or tall glass walls (terminal concourse) glaze.
        bool glazing = !doorway && w <= 6.0f && h <= 5.0f && (sill > 0.15f || h > 3.4f) && !(sill <= 0.15f && o.y1 >= y1 - 0.01f);
        if (doorway) {
            // wide doorways get two leaves; normal doors one
            int leaves = w > 2.6f ? 2 : 1;
            for (int li = 0; li < leaves; li++) {
                Vec3 dirv = alongX ? Vec3(1,0,0) : Vec3(0,0,1);
                Vec3 lb = base + dirv * (leaves == 2 ? (li ? w * 0.25f : -w * 0.25f) : 0.0f);
                float lw = w / leaves;
                IwDoor probe; probe.base = lb; probe.dir = dirv;
                probe.nrm = Vec3(-dirv.z, 0, dirv.x); probe.w = lw; probe.h = h;
                col.push_back(iwDoorBox(probe)); col.back().mat = MAT_WOOD; col.back().flags = CF_NO_NAV;
                iwAddDoor(lb, yaw, lw, h, color * 0.72f, MAT_WOOD, (int)col.size() - 1);
            }
        } else if (glazing) {
            IwPane probe; probe.base = base; probe.dir = alongX ? Vec3(1,0,0) : Vec3(0,0,1);
            probe.nrm = Vec3(-probe.dir.z, 0, probe.dir.x); probe.w = w; probe.h = h;
            col.push_back(iwPaneBox(probe)); col.back().mat = MAT_WHITE;
            col.back().flags = (unsigned char)(CF_NO_VISION | CF_NO_BULLET | CF_NO_NAV);
            iwAddWindow(base, yaw, w, h, Vec3(0.75f, 0.85f, 0.9f), (int)col.size() - 1);
        }
    }
    if (!trim) return;
    float tt = thick + 0.10f, fw = 0.12f;
    for (auto& o : ops) {
        auto tb = [&](float a, float b, float ya, float yb) {
            if (alongX) boxM(MAT_CONCRETE, Mat4::translation(Vec3((a + b) * 0.5f, (ya + yb) * 0.5f, fixed)), Vec3(b - a, yb - ya, tt), trimColor, 1.0f);
            else boxM(MAT_CONCRETE, Mat4::translation(Vec3(fixed, (ya + yb) * 0.5f, (a + b) * 0.5f)), Vec3(tt, yb - ya, b - a), trimColor, 1.0f);
        };
        tb(o.a - fw, o.a, o.y0 > y0 + 0.01f ? o.y0 - fw : y0, o.y1 + fw);
        tb(o.b, o.b + fw, o.y0 > y0 + 0.01f ? o.y0 - fw : y0, o.y1 + fw);
        tb(o.a - fw, o.b + fw, o.y1, o.y1 + fw);
        if (o.y0 > y0 + 0.01f) tb(o.a, o.b, o.y0 - fw, o.y0);
    }
}

std::vector<StairRec> g_stairRecs;

float LevelKit::stairs(int mat, Vec3 foot, int dir, float width, float rise, Vec3 color, bool rails, float tread, float maxRiser,
                       float landing, float landingBottom) {
    int n = std::max(1, (int)std::ceil(rise / maxRiser - 1e-4f));
    float riser = rise / n;
    Vec3 along = dir == 0 ? Vec3(1, 0, 0) : dir == 1 ? Vec3(-1, 0, 0) : dir == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
    Vec3 across(-along.z, 0, along.x);
    bool alongX = dir <= 1;
    for (int k = 1; k <= n; k++) {
        float top = foot.y + riser * k;
        float bottom = foot.y;
        Vec3 cen = foot + along * (tread * (k - 0.5f));
        Vec3 sz(alongX ? tread : width, top - bottom, alongX ? width : tread);
        Vec3 shade = color * (0.92f + 0.08f * ((k & 1) ? 1.0f : 0.0f));
        box(mat, Vec3(cen.x, bottom + (top - bottom) * 0.5f, cen.z), sz, shade, true, 1.2f);
    }
    float run = tread * n;
    float topY = foot.y + rise;
    const float slabT = 0.3f, lip = 0.003f;       // landings sit a hair above the floor they meet (no z-fight), well under any step tolerance
    // top landing: collider + visual slab, top flush with the upper floor
    if (landing > 0.01f) {
        Vec3 cen = foot + along * (run + landing * 0.5f);
        Vec3 sz(alongX ? landing : width, slabT, alongX ? width : landing);
        box(mat, Vec3(cen.x, topY + lip - slabT * 0.5f, cen.z), sz, color * 0.97f, true, 1.2f);
    }
    if (landingBottom > 0.01f && foot.y > 0.05f) {          // on the ground the floor itself is the landing
        Vec3 cen = foot - along * (landingBottom * 0.5f);
        Vec3 sz(alongX ? landingBottom : width, slabT, alongX ? width : landingBottom);
        box(mat, Vec3(cen.x, foot.y + lip - slabT * 0.5f, cen.z), sz, color * 0.97f, true, 1.2f);
    }
    // readability: worn white nosing on the last tread (concrete), dark grating bands every 6 steps (metal)
    if (mat == MAT_METAL) {
        for (int k = 6; k < n; k += 6) {
            Vec3 cen = foot + along * (tread * (k - 0.5f));
            Vec3 sz(alongX ? tread * 0.7f : width * 0.9f, 0.012f, alongX ? width * 0.9f : tread * 0.7f);
            box(MAT_WHITE, Vec3(cen.x, foot.y + riser * k + 0.006f, cen.z), sz, Vec3(0.14f, 0.15f, 0.16f), false, 1.0f);
        }
    } else {
        Vec3 cen = foot + along * (tread * (n - 1) + 0.05f);
        Vec3 sz(alongX ? 0.09f : width, 0.012f, alongX ? width : 0.09f);
        box(MAT_WHITE, Vec3(cen.x, topY + 0.006f, cen.z), sz, Vec3(0.85f, 0.84f, 0.78f), false, 1.0f);
    }
    if (rails) {
        Vec3 rc(0.36f, 0.38f, 0.40f);
        float endRun = run + (landing > 0.01f ? landing - 0.04f : -tread * 0.5f);   // rail runs on across the landing
        for (int s = -1; s <= 1; s += 2) {
            Vec3 off = across * (s * (width * 0.5f - 0.04f));
            Vec3 a = foot + off + Vec3(0, 1.0f + riser * 0.5f, 0) + along * (tread * 0.5f);
            Vec3 b = foot + off + along * (run - tread * 0.5f) + Vec3(0, 1.0f + rise, 0);
            tube(MAT_METAL, a, b, 0.03f, rc, false, 8);
            for (int k = 0; k <= n; k += 3) {
                Vec3 pb = foot + off + along * (tread * (std::max(k, 1) - 0.5f));
                float top = foot.y + riser * std::max(k, 1);
                tube(MAT_METAL, Vec3(pb.x, top, pb.z), Vec3(pb.x, top + 1.0f, pb.z), 0.025f, rc, false, 6);
            }
            if (landing > 0.01f) {
                Vec3 p0 = foot + off + along * (run - tread * 0.5f) + Vec3(0, rise, 0);       // last tread rail post
                Vec3 p1 = foot + off + along * endRun + Vec3(0, rise, 0);
                float L = endRun - (run - tread * 0.5f);
                tube(MAT_METAL, p0 + Vec3(0, 1.0f, 0), p1 + Vec3(0, 1.0f, 0), 0.03f, rc, false, 8);
                int posts = std::max(1, (int)std::ceil(L / 1.4f));
                for (int i = 1; i <= posts; i++) {
                    Vec3 pp = p0 + (p1 - p0) * ((float)i / posts);
                    tube(MAT_METAL, pp, pp + Vec3(0, 1.0f, 0), 0.025f, rc, false, 6);
                }
                // return: the rail turns 0.4 m inward at the far end of the landing (middle stays open to walk off)
                Vec3 pr = p1 - across * (s * 0.4f);
                tube(MAT_METAL, p1 + Vec3(0, 1.0f, 0), pr + Vec3(0, 1.0f, 0), 0.03f, rc, false, 8);
                tube(MAT_METAL, pr, pr + Vec3(0, 1.0f, 0), 0.025f, rc, false, 6);
            }
        }
    }
    g_stairRecs.push_back({foot, dir, width, rise, run, landing, landingBottom, n, tread});
    return run + std::max(0.0f, landing);
}

void LevelKit::railing(Vec3 a, Vec3 b, float h, Vec3 color, bool collide) {
    Vec3 d = b - a;
    float L = std::sqrt(d.x * d.x + d.z * d.z);
    if (L < 0.05f) return;
    int posts = std::max(2, (int)std::ceil(L / 1.4f) + 1);
    for (int i = 0; i < posts; i++) {
        Vec3 p = a + d * ((float)i / (posts - 1));
        tube(MAT_METAL, p, p + Vec3(0, h, 0), 0.03f, color, false, 6);
    }
    tube(MAT_METAL, a + Vec3(0, h, 0), b + Vec3(0, h, 0), 0.035f, color, false, 8);
    tube(MAT_METAL, a + Vec3(0, h * 0.55f, 0), b + Vec3(0, h * 0.55f, 0), 0.022f, color, false, 6);
    tube(MAT_METAL, a + Vec3(0, 0.12f, 0), b + Vec3(0, 0.12f, 0), 0.022f, color, false, 6);
    if (collide) {
        Vec3 mn = minv(a, b) - Vec3(0.05f, 0, 0.05f), mx = maxv(a, b) + Vec3(0.05f, h, 0.05f);
        col.push_back({mn, mx});
    }
}

void LevelKit::catwalk(Vec3 a, Vec3 b, float width, Vec3 color, bool railA, bool railB) {
    Vec3 d = b - a;
    bool alongX = std::fabs(d.x) > std::fabs(d.z);
    Vec3 cen = (a + b) * 0.5f;
    Vec3 sz = alongX ? Vec3(std::fabs(d.x), 0.14f, width) : Vec3(width, 0.14f, std::fabs(d.z));
    box(MAT_METAL, Vec3(cen.x, a.y - 0.07f, cen.z), sz, color, true, 0.9f);
    Vec3 rc(0.78f, 0.62f, 0.14f);
    // underside beams
    if (alongX) {
        for (int s = -1; s <= 1; s += 2) boxM(MAT_METAL, Mat4::translation(Vec3(cen.x, a.y - 0.26f, cen.z + s * (width * 0.5f - 0.06f))), Vec3(sz.x, 0.24f, 0.08f), color * 0.8f, 1.0f);
        if (railA) railing(Vec3(a.x, a.y, a.z - width * 0.5f + 0.04f), Vec3(b.x, a.y, a.z - width * 0.5f + 0.04f), 1.05f, rc, true);
        if (railB) railing(Vec3(a.x, a.y, a.z + width * 0.5f - 0.04f), Vec3(b.x, a.y, a.z + width * 0.5f - 0.04f), 1.05f, rc, true);
    } else {
        for (int s = -1; s <= 1; s += 2) boxM(MAT_METAL, Mat4::translation(Vec3(cen.x + s * (width * 0.5f - 0.06f), a.y - 0.26f, cen.z)), Vec3(0.08f, 0.24f, sz.z), color * 0.8f, 1.0f);
        if (railA) railing(Vec3(a.x - width * 0.5f + 0.04f, a.y, a.z), Vec3(a.x - width * 0.5f + 0.04f, a.y, b.z), 1.05f, rc, true);
        if (railB) railing(Vec3(a.x + width * 0.5f - 0.04f, a.y, a.z), Vec3(a.x + width * 0.5f - 0.04f, a.y, b.z), 1.05f, rc, true);
    }
}

void LevelKit::slabTrim(int mat, Vec3 c, Vec3 s, Vec3 color, Vec3 trimColor, float lip) {
    box(mat, c, s, color, true, 2.4f);
    float t = 0.22f, ph = 0.45f;
    float top = c.y + s.y * 0.5f;
    // parapet on the 4 edges (low wall; cover for the rooftop)
    box(MAT_CONCRETE, Vec3(c.x, top + ph * 0.5f, c.z - s.z * 0.5f + t * 0.5f), Vec3(s.x, ph, t), trimColor, true, 1.6f);
    box(MAT_CONCRETE, Vec3(c.x, top + ph * 0.5f, c.z + s.z * 0.5f - t * 0.5f), Vec3(s.x, ph, t), trimColor, true, 1.6f);
    box(MAT_CONCRETE, Vec3(c.x - s.x * 0.5f + t * 0.5f, top + ph * 0.5f, c.z), Vec3(t, ph, s.z - 2 * t), trimColor, true, 1.6f);
    box(MAT_CONCRETE, Vec3(c.x + s.x * 0.5f - t * 0.5f, top + ph * 0.5f, c.z), Vec3(t, ph, s.z - 2 * t), trimColor, true, 1.6f);
    (void)lip;
}

// ------------------------------------------------------------------ loft along a polyline (round cross-section, varying radius)
void LevelKit::loft(int mat, const std::vector<Vec3>& pts, const std::vector<float>& radii, int sides, Vec3 color, bool collideBox, float uv) {
    uv=materialUV(*this,mat,uv);
    int n = (int)pts.size();
    if (n < 2) return;
    MeshBuilder& B = mesh(mat);
    std::vector<Vec3> ring((size_t)n * (sides + 1)), nrm(ring.size());
    Vec3 prevX(0, 0, 0);
    float acc = 0;
    std::vector<float> vv(n, 0.0f);
    for (int i = 0; i < n; i++) {
        Vec3 t = (i == 0) ? pts[1] - pts[0] : (i == n - 1) ? pts[n - 1] - pts[n - 2] : pts[i + 1] - pts[i - 1];
        t = normalize(t);
        Vec3 ref = std::fabs(t.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
        Vec3 x = normalize(cross(ref, t));
        Vec3 z = cross(x, t);
        if (i > 0) acc += length(pts[i] - pts[i - 1]);
        vv[i] = acc / uv;
        for (int j = 0; j <= sides; j++) {
            float a = (float)j / sides * 2.0f * PI;
            Vec3 d = x * std::cos(a) + z * std::sin(a);
            ring[(size_t)i * (sides + 1) + j] = pts[i] + d * radii[i];
            nrm[(size_t)i * (sides + 1) + j] = d;
        }
    }
    float circ = 2.0f * PI * radii[0] / uv;
    for (int i = 0; i + 1 < n; i++) for (int j = 0; j < sides; j++) {
        size_t k00 = (size_t)i * (sides + 1) + j, k01 = k00 + 1, k10 = (size_t)(i + 1) * (sides + 1) + j, k11 = k10 + 1;
        float u0 = (float)j / sides * circ, u1 = (float)(j + 1) / sides * circ;
        Vec3 c0 = color * (0.9f + 0.1f * (i & 1)), c1 = color * (0.9f + 0.1f * ((i + 1) & 1));
        emitQuad(B, mkv(ring[k00], nrm[k00], u0, vv[i], c0), mkv(ring[k01], nrm[k01], u1, vv[i], c0),
                    mkv(ring[k11], nrm[k11], u1, vv[i + 1], c1), mkv(ring[k10], nrm[k10], u0, vv[i + 1], c1));
    }
    // end caps
    for (int e = 0; e < 2; e++) {
        int i = e ? n - 1 : 0;
        Vec3 t = normalize(e ? pts[n - 1] - pts[n - 2] : pts[0] - pts[1]);
        for (int j = 0; j < sides; j++)
            emitTri(B, mkv(pts[i], t, 0.5f, 0.5f, color), mkv(ring[(size_t)i * (sides + 1) + j], t, 0, 0, color), mkv(ring[(size_t)i * (sides + 1) + j + 1], t, 1, 0, color));
    }
    if (collideBox) {
        Vec3 mn = pts[0], mx = pts[0];
        float rmax = 0;
        for (int i = 0; i < n; i++) { mn = minv(mn, pts[i]); mx = maxv(mx, pts[i]); rmax = std::max(rmax, radii[i]); }
        col.push_back({mn - Vec3(rmax, 0, rmax), mx + Vec3(rmax, 0, rmax)});
    }
}

void LevelKit::ramp(int mat, Vec3 pos, Vec3 size, int dir, float rise, Vec3 color) {
    wedge(mat, Vec3(pos.x, pos.y + rise * 0.5f, pos.z), Vec3(dir < 2 ? size.x : size.x, rise, size.z), dir, color, 1.6f);
    ramps.push_back(Ramp{pos, size, dir, rise});
    ramps.back().mat = materialDesc(mat).physicalParent;
}

// E17 / E18: per-map ambience loop ids (not yet wired to audio: guess names) and map-select thumbnail keys + blurbs.
// mapMeta() now lives in mapdef.cpp (MapDef registry)

// E13 LAN spawn audit: per-map nudges of spawn points that sat inside colliders / in view of the other team / right next to the player.
// Called at the end of Game::applyMapSettings. Guessed replacement coordinates, validated by --maptest (inside bounds, free, reachable).
void applyLanSpawnOverrides(int map, Vec3* lan /*[9]*/, Vec3* enemy /*[12]*/) {
    if (map == MAP_STREET) {
        lan[2] = Vec3(-33, 0, -2); lan[3] = Vec3(33, 0, 12); lan[5] = Vec3(-29, 0, 27);
        enemy[11] = Vec3(-14, 0, 31);
    } else if (map == MAP_DOCK) {
        lan[1] = Vec3(27, 0, -28); lan[3] = Vec3(30, 0, 14); lan[8] = Vec3(10, 0, -33);
    } else if (map == MAP_DESERT) {
        enemy[11] = Vec3(-14, 0, 31);
    } else if (map == MAP_TOWER) {
        lan[1] = Vec3(18, 0, 18);
    }
}

void LevelKit::sightWall(bool alongX, float fixed, float a, float b, Vec3 color) {
    wall(MAT_METAL, alongX, fixed, a, b, 0.3f, 0.0f, 2.8f, color, {}, 2.0f, true, Vec3(0.40f, 0.42f, 0.43f));
}
