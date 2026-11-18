// Build-time level bake: contact ambient occlusion in vertex colours + spatial chunking of the level meshes (frustum culling).
#include "level_kit.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <unordered_map>
#include <chrono>

std::vector<LevelChunk> g_levelChunks;
double g_bakeAoMs = 0, g_bakeChunkMs = 0; size_t g_bakeAoVertsBefore = 0, g_bakeAoVertsAfter = 0;

void levelChunksClear() { for (auto& c : g_levelChunks) c.m.destroy(); g_levelChunks.clear(); }

namespace {
const float AO_R = 1.4f;        // reach of the contact darkening (m)
const float AO_MAX = 0.42f;     // strongest darkening
const float SPLIT_L = 3.0f;     // triangles with a longer edge are split so the AO has something to interpolate

struct AoGrid {
    float x0 = 0, z0 = 0, cell = 4.0f; int nx = 1, nz = 1;
    std::vector<std::vector<int>> cells;
    const std::vector<AABB>* boxes = nullptr;
    const std::vector<int>* at(float x, float z) const {
        int ix = (int)std::floor((x - x0) / cell), iz = (int)std::floor((z - z0) / cell);
        if (ix < 0 || iz < 0 || ix >= nx || iz >= nz) return nullptr;
        return &cells[(size_t)iz * nx + ix];
    }
};

float boxDist(const AABB& b, const Vec3& q, Vec3& c) {
    c = Vec3(std::min(std::max(q.x, b.mn.x), b.mx.x), std::min(std::max(q.y, b.mn.y), b.mx.y), std::min(std::max(q.z, b.mn.z), b.mx.z));
    return length(q - c);
}

float aoAt(const AoGrid& g, const Vec3& p, const Vec3& n) {
    const Vec3 q = p + n * 0.12f;
    float sum = 0;
    if (const std::vector<int>* L = g.at(q.x, q.z)) {
        for (int bi : *L) {
            const AABB& b = (*g.boxes)[bi];
            const float e = 0.04f;
            if (p.x >= b.mn.x - e && p.x <= b.mx.x + e && p.y >= b.mn.y - e && p.y <= b.mx.y + e && p.z >= b.mn.z - e && p.z <= b.mx.z + e) {
                // p sits on this box: skip it when the vertex lies on a face that points the same way (its own surface)
                float dm[6] = { std::fabs(p.x - b.mn.x), std::fabs(p.x - b.mx.x), std::fabs(p.y - b.mn.y), std::fabs(p.y - b.mx.y), std::fabs(p.z - b.mn.z), std::fabs(p.z - b.mx.z) };
                static const Vec3 fn[6] = { Vec3(-1,0,0), Vec3(1,0,0), Vec3(0,-1,0), Vec3(0,1,0), Vec3(0,0,-1), Vec3(0,0,1) };
                int bf = 0; for (int i = 1; i < 6; i++) if (dm[i] < dm[bf]) bf = i;
                if (std::fabs(dot(n, fn[bf])) > 0.5f) continue;
            }
            Vec3 c; float d = boxDist(b, q, c);
            if (d >= AO_R) continue;
            if (d > 0.001f && dot(c - p, n) < 0.0f) continue;   // box is behind the surface
            float o = 1.0f - d / AO_R; sum += o * o;
        }
    }
    // implicit ground plane (y = 0) for walls and props rising from it
    if (n.y < 0.6f && p.y >= -0.05f && p.y < AO_R) { float o = 1.0f - std::max(p.y, 0.0f) / AO_R; sum += 0.7f * o * o; }
    return 1.0f - std::min(AO_MAX, sum * 0.5f);
}

// any (visual-relevant) collider within AO reach of the triangle's bounds? Triangles far from everything are left alone (no extra vertices).
bool nearBox(const AoGrid& g, const Vertex& a, const Vertex& b, const Vertex& c) {
    Vec3 mn(std::min(a.pos.x, std::min(b.pos.x, c.pos.x)), std::min(a.pos.y, std::min(b.pos.y, c.pos.y)), std::min(a.pos.z, std::min(b.pos.z, c.pos.z)));
    Vec3 mx(std::max(a.pos.x, std::max(b.pos.x, c.pos.x)), std::max(a.pos.y, std::max(b.pos.y, c.pos.y)), std::max(a.pos.z, std::max(b.pos.z, c.pos.z)));
    if (mn.y < AO_R && (a.normal.y < 0.6f || b.normal.y < 0.6f)) return true;    // walls near the ground
    int ix0 = (int)std::floor((mn.x - AO_R - g.x0) / g.cell), ix1 = (int)std::floor((mx.x + AO_R - g.x0) / g.cell);
    int iz0 = (int)std::floor((mn.z - AO_R - g.z0) / g.cell), iz1 = (int)std::floor((mx.z + AO_R - g.z0) / g.cell);
    ix0 = std::max(ix0, 0); iz0 = std::max(iz0, 0); ix1 = std::min(ix1, g.nx - 1); iz1 = std::min(iz1, g.nz - 1);
    if ((ix1 - ix0 + 1) * (iz1 - iz0 + 1) > 400) return true;
    for (int iz = iz0; iz <= iz1; iz++) for (int ix = ix0; ix <= ix1; ix++)
        for (int bi : g.cells[(size_t)iz * g.nx + ix]) {
            const AABB& bx = (*g.boxes)[bi];
            if (bx.mx.x < mn.x - AO_R || bx.mn.x > mx.x + AO_R || bx.mx.y < mn.y - AO_R || bx.mn.y > mx.y + AO_R || bx.mx.z < mn.z - AO_R || bx.mn.z > mx.z + AO_R) continue;
            // the triangle's own box has it at distance ~0 too; a flat ground slab under an up-facing triangle does not count
            if (bx.mx.y - bx.mn.y < 0.3f && a.normal.y > 0.9f) continue;
            return true;
        }
    return false;
}

void splitTri(const AoGrid& g, const Vertex& a, const Vertex& b, const Vertex& c, int depth, std::vector<Vertex>& vo, std::vector<uint32_t>& io) {
    float e0 = length(b.pos - a.pos), e1 = length(c.pos - b.pos), e2 = length(a.pos - c.pos);
    if (depth < 3 && std::max(e0, std::max(e1, e2)) > SPLIT_L && nearBox(g, a, b, c)) {
        auto mid = [](const Vertex& x, const Vertex& y) {
            Vertex m; m.pos = (x.pos + y.pos) * 0.5f; m.normal = (x.normal + y.normal) * 0.5f;
            float l = length(m.normal); if (l > 1e-6f) m.normal = m.normal * (1.0f / l);
            m.uv = Vec2((x.uv.x + y.uv.x) * 0.5f, (x.uv.y + y.uv.y) * 0.5f); m.color = (x.color + y.color) * 0.5f; return m;
        };
        Vertex ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
        splitTri(g, a, ab, ca, depth + 1, vo, io); splitTri(g, ab, b, bc, depth + 1, vo, io);
        splitTri(g, ca, bc, c, depth + 1, vo, io); splitTri(g, ab, bc, ca, depth + 1, vo, io);
        return;
    }
    uint32_t base = (uint32_t)vo.size(); vo.push_back(a); vo.push_back(b); vo.push_back(c);
    io.push_back(base); io.push_back(base + 1); io.push_back(base + 2);
}
}

void levelBakeAO(MeshBuilder* mb, const std::vector<AABB>& cols) {
    static const bool off = getenv("MW4_NOAO") != nullptr;
    g_bakeAoMs = 0; g_bakeAoVertsBefore = g_bakeAoVertsAfter = 0;
    if (off || cols.empty()) return;
    auto t0 = std::chrono::steady_clock::now();
    AoGrid g; g.boxes = &cols;
    float mnx = 1e9f, mnz = 1e9f, mxx = -1e9f, mxz = -1e9f;
    for (auto& b : cols) { if (b.flags) continue; mnx = std::min(mnx, b.mn.x); mnz = std::min(mnz, b.mn.z); mxx = std::max(mxx, b.mx.x); mxz = std::max(mxz, b.mx.z); }
    if (mnx > mxx) return;
    mnx -= AO_R; mnz -= AO_R; mxx += AO_R; mxz += AO_R;
    g.x0 = mnx; g.z0 = mnz; g.cell = 4.0f;
    g.nx = std::min(400, (int)std::ceil((mxx - mnx) / g.cell) + 1); g.nz = std::min(400, (int)std::ceil((mxz - mnz) / g.cell) + 1);
    g.cells.assign((size_t)g.nx * g.nz, {});
    for (size_t i = 0; i < cols.size(); i++) {
        const AABB& b = cols[i]; if (b.flags) continue;
        int ix0 = std::max(0, (int)std::floor((b.mn.x - AO_R - g.x0) / g.cell)), ix1 = std::min(g.nx - 1, (int)std::floor((b.mx.x + AO_R - g.x0) / g.cell));
        int iz0 = std::max(0, (int)std::floor((b.mn.z - AO_R - g.z0) / g.cell)), iz1 = std::min(g.nz - 1, (int)std::floor((b.mx.z + AO_R - g.z0) / g.cell));
        for (int iz = iz0; iz <= iz1; iz++) for (int ix = ix0; ix <= ix1; ix++) g.cells[(size_t)iz * g.nx + ix].push_back((int)i);
    }
    for (int m = 0; m < MAT_COUNT; m++) {
        if (m == MAT_WHITE) continue;                 // flat / emissive colours: leave untouched
        MeshBuilder& B = mb[m];
        g_bakeAoVertsBefore += B.vertices.size();
        std::vector<Vertex> nv; std::vector<uint32_t> ni;
        nv.reserve(B.vertices.size() * 2); ni.reserve(B.indices.size() * 2);
        for (size_t i = 0; i + 2 < B.indices.size(); i += 3)
            splitTri(g, B.vertices[B.indices[i]], B.vertices[B.indices[i + 1]], B.vertices[B.indices[i + 2]], 0, nv, ni);
        for (auto& v : nv) { float ao=aoAt(g,v.pos,v.normal); v.bakedAO*=ao; v.color=v.color*ao; }
        g_bakeAoVertsAfter += nv.size();
        B.vertices.swap(nv); B.indices.swap(ni);
    }
    g_bakeAoMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void levelBuildChunks(MeshBuilder* mb) {
    levelChunksClear();
    g_bakeChunkMs=0;
    static const bool noChunk = getenv("MW4_NOCHUNK") != nullptr;
    if (noChunk) return;
    const float CELL = 28.0f;
    {   // Sparse/compact worlds are cheaper as material batches. Dense, broad
        // worlds benefit from dropping offscreen triangles in both color/depth
        // passes (measured on Foundry and Wooden Palace). Use source geometry,
        // not previous-map AO counters: imported lightmapped maps skip AO.
        float ex = 0, ez = 0, mnx = 1e9f, mxx = -1e9f, mnz = 1e9f, mxz = -1e9f;
        size_t indices=0;
        for(int m=0;m<MAT_COUNT;m++)indices+=mb[m].indices.size();
        for (int m = 0; m < MAT_COUNT; m++) for (size_t t = 0; t + 2 < mb[m].indices.size(); t += 3) {      // triangle centroids: a huge ground quad must not count as level extent
            Vec3 c = (mb[m].vertices[mb[m].indices[t]].pos + mb[m].vertices[mb[m].indices[t + 1]].pos + mb[m].vertices[mb[m].indices[t + 2]].pos) * (1.0f / 3.0f);
            if (std::fabs(c.x) > 400 || std::fabs(c.z) > 400) continue;
            mnx = std::min(mnx, c.x); mxx = std::max(mxx, c.x); mnz = std::min(mnz, c.z); mxz = std::max(mxz, c.z); }
        ex = mxx - mnx; ez = mxz - mnz;
        static const bool force = getenv("MW4_CHUNK") != nullptr;
        const bool denseWorld=indices>=300000&&std::max(ex,ez)>=3*CELL&&std::min(ex,ez)>=2*CELL;
        logLine("chunks: %s triangles=%zu extent=%.1fx%.1f",force?"forced-spatial":denseWorld?"spatial":"material",indices/3,std::max(0.f,ex),std::max(0.f,ez));
        if (!force&&!denseWorld) {      // keep inexpensive worlds, including classic Dust II, in material batches
            for (int m = 0; m < MAT_COUNT; m++) {
                if (mb[m].indices.empty()) continue;
                LevelChunk ch; ch.mat = m; ch.mn = Vec3(-1e8f, -1e8f, -1e8f); ch.mx = Vec3(1e8f, 1e8f, 1e8f);
                ch.m.upload(mb[m].vertices, mb[m].indices);
                g_levelChunks.push_back(ch);
            }
            return;
        }
    }
    auto t0 = std::chrono::steady_clock::now();
    for (int m = 0; m < MAT_COUNT; m++) {
        const MeshBuilder& B = mb[m];
        if (B.indices.empty()) continue;
        struct Acc { std::vector<Vertex> v; std::vector<uint32_t> i; std::unordered_map<uint32_t, uint32_t> remap; Vec3 mn{1e9f,1e9f,1e9f}, mx{-1e9f,-1e9f,-1e9f}; };
        std::unordered_map<uint64_t, Acc> cells;
        for (size_t t = 0; t + 2 < B.indices.size(); t += 3) {
            Vec3 c = (B.vertices[B.indices[t]].pos + B.vertices[B.indices[t + 1]].pos + B.vertices[B.indices[t + 2]].pos) * (1.0f / 3.0f);
            // Preserve both signed cell coordinates without shifting a negative
            // signed integer (undefined behavior for the western half of maps).
            const uint64_t key=(uint64_t(uint32_t((int)std::floor(c.x/CELL)))<<32)|uint32_t((int)std::floor(c.z/CELL));
            Acc& a = cells[key];
            for (int k = 0; k < 3; k++) {
                uint32_t oi = B.indices[t + k];
                auto it = a.remap.find(oi);
                if (it == a.remap.end()) {
                    const Vertex& v = B.vertices[oi];
                    it = a.remap.emplace(oi, (uint32_t)a.v.size()).first; a.v.push_back(v);
                    a.mn = Vec3(std::min(a.mn.x, v.pos.x), std::min(a.mn.y, v.pos.y), std::min(a.mn.z, v.pos.z));
                    a.mx = Vec3(std::max(a.mx.x, v.pos.x), std::max(a.mx.y, v.pos.y), std::max(a.mx.z, v.pos.z));
                }
                a.i.push_back(it->second);
            }
        }
        for (auto& kv : cells) {
            LevelChunk ch; ch.mat = m; ch.mn = kv.second.mn; ch.mx = kv.second.mx;
            ch.m.upload(kv.second.v, kv.second.i);
            g_levelChunks.push_back(ch);
        }
    }
    g_bakeChunkMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}
