#include "game.h"
#include "nav.h"
#include "classic_dust2.h"
#include "terrain.h"

#include <cmath>
#include <queue>
#include <algorithm>

constexpr int NavGrid::MAXL;

static const int NDX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int NDZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

void NavGrid::configure(const WorldBounds& b) {
    ext = b;
    originX = std::floor((b.minX - 1.0f) / CELL) * CELL;
    originZ = std::floor((b.minZ - 1.0f) / CELL) * CELL;
    dimX = std::max(8, (int)std::ceil((b.maxX + 1.0f - originX) / CELL - 1e-4f));
    dimZ = std::max(8, (int)std::ceil((b.maxZ + 1.0f - originZ) / CELL - 1e-4f));
}

void NavGrid::build(const std::vector<AABB>& boxes, const std::vector<NavRamp>& rampList, float inflate, float stepHeight,
                    float bodyHeight, GroundFn groundFn, BlockFn blockFn, BaseGroundFn baseGroundFn) {
    configure(ext);
    const int NC = dimX * dimZ;
    baseGround.assign(size_t(NC),0);
    blk.assign((size_t)NC, 1);
    nLay.assign((size_t)NC, 0);
    lay.assign((size_t)NC * MAXL, 0.0f);
    eDest.assign((size_t)NC * MAXL * 8, 255);
    nearWall.assign((size_t)NC * MAXL, 0);
    gScore.assign((size_t)NC * MAXL, 0.0f);
    parent.assign((size_t)NC * MAXL, -1);
    stamp.assign((size_t)NC * MAXL, 0);
    closedV.assign((size_t)NC * MAXL, 0);
    curStamp = 0;
    totalNodes = 0;
    gfn = groundFn;
    bfn = blockFn;

    auto cellX = [&](int cx) { return originX + (cx + 0.5f) * CELL; };
    auto cellZ = [&](int cz) { return originZ + (cz + 0.5f) * CELL; };
    // center-in-rect cell range
    auto crange = [&](float lo, float hi, int& c0, int& c1) {
        c0 = std::max(0, (int)std::ceil((lo - originX) / CELL - 0.5f));
        c1 = std::min(dimX - 1, (int)std::floor((hi - originX) / CELL - 0.5f));
    };
    auto crangeZ = [&](float lo, float hi, int& c0, int& c1) {
        c0 = std::max(0, (int)std::ceil((lo - originZ) / CELL - 0.5f));
        c1 = std::min(dimZ - 1, (int)std::floor((hi - originZ) / CELL - 0.5f));
    };
    std::vector<unsigned char> outer((size_t)NC, 0);   // keep clear of the ring clampToWorld forbids (world is bounds -1.1)
    for (int cz = 0; cz < dimZ; cz++)
        for (int cx = 0; cx < dimX; cx++) {
            float x = cellX(cx), z = cellZ(cz);
            if (x < ext.minX + 1.4f || x > ext.maxX - 1.4f || z < ext.minZ + 1.4f || z > ext.maxZ - 1.4f) outer[idx(cx, cz)] = 1;
        }

    // ---- 1. candidate surface heights per cell: ground, box tops under the cell centre, ramp surfaces
    const int CAND = 12;
    std::vector<float> cand((size_t)NC * CAND);
    std::vector<unsigned char> nc((size_t)NC, 0);
    auto addCand = [&](int cell, float h) { if (nc[cell] < CAND) cand[(size_t)cell * CAND + nc[cell]++] = h; };
    if(dust2Active()) {
        std::vector<float> heights;
        for(int c=0;c<NC;c++)if(!outer[c]) {
            dust2Floors(cellX(c%dimX),cellZ(c/dimX),heights);
            for(float h:heights)addCand(c,h);
        }
    } else for (int c = 0; c < NC; c++) if (!outer[c]) {
        float h=baseGroundFn?baseGroundFn(cellX(c%dimX),cellZ(c/dimX)):0;
        if(!std::isfinite(h))continue;
        baseGround[size_t(c)]=h;addCand(c,h);
    }
    const float SUPPORT_SHRINK = 0.0f;   // (>0 keeps nodes off stair sides but opens holes where treads abut slabs)
    for (const AABB& b : boxes) {
        if (b.mx.y < 0.05f) continue;
        int cx0, cx1, cz0, cz1;
        // support = cell centres a little inside the box edge (long axes only: a stair tread is 0.4 deep but 1.5 wide), so a
        // walker standing on the node is really over the tread, not hanging off its side
        float shx = (b.mx.x - b.mn.x) >= 0.9f ? SUPPORT_SHRINK : 0.0f, shz = (b.mx.z - b.mn.z) >= 0.9f ? SUPPORT_SHRINK : 0.0f;
        crange(b.mn.x + shx, b.mx.x - shx, cx0, cx1);
        crangeZ(b.mn.z + shz, b.mx.z - shz, cz0, cz1);
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) if (!outer[idx(cx, cz)]) addCand(idx(cx, cz), b.mx.y);
    }
    auto rampSurf = [](const NavRamp& r, float x, float z) {
        float len = (r.dir < 2) ? (r.bounds.mx.x - r.bounds.mn.x) : (r.bounds.mx.z - r.bounds.mn.z);
        float s = r.dir == 0 ? x - r.bounds.mn.x : r.dir == 1 ? r.bounds.mx.x - x : r.dir == 2 ? z - r.bounds.mn.z : r.bounds.mx.z - z;
        return r.lowY + r.rise * clampf(s / std::max(len, 0.01f), 0.0f, 1.0f);
    };
    for (const NavRamp& r : rampList) {
        int cx0, cx1, cz0, cz1;
        float rsx = (r.dir < 2) ? 0.0f : SUPPORT_SHRINK, rsz = (r.dir < 2) ? SUPPORT_SHRINK : 0.0f;       // keep ramp nodes off the side walls (across axis only)
        crange(r.bounds.mn.x + rsx, r.bounds.mx.x - rsx, cx0, cx1);
        crangeZ(r.bounds.mn.z + rsz, r.bounds.mx.z - rsz, cz0, cz1);
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) if (!outer[idx(cx, cz)]) addCand(idx(cx, cz), rampSurf(r, cellX(cx), cellZ(cz)));
    }

    // ---- 2. merge candidates within one step of each other (a walker takes the highest reachable) and store ascending
    int overflow = 0;
    for (int c = 0; c < NC; c++) {
        int n = nc[c];
        if (!n) continue;
        float* a = &cand[(size_t)c * CAND];
        std::sort(a, a + n, std::greater<float>());
        float kept[CAND];
        int k = 0;
        for (int i = 0; i < n; i++) {
            if (k > 0 && kept[k - 1] - a[i] <= stepHeight) continue;
            kept[k++] = a[i];
        }
        // Closely stacked lintels and removable panels can contribute more
        // surfaces than layers. Discard physically unusable tops before the
        // limit, otherwise a valid ground doorway is lost below them.
        if(k>MAXL&&blockFn) {
            int usable=0;for(int j=0;j<k;j++)if(!blockFn(cellX(c%dimX),cellZ(c/dimX),kept[j]))kept[usable++]=kept[j];
            k=usable;
        }
        if (k > MAXL) { overflow++; k = MAXL; }
        for (int i = 0; i < k; i++) lay[(size_t)c * MAXL + i] = kept[k - 1 - i];   // ascending
        nLay[c] = (unsigned char)k;
    }

    // ---- 3. drop layers whose body volume is blocked (box inflated by the walker radius + margin)
    std::vector<unsigned char> okL((size_t)NC * MAXL, 1);
    // An OVERHEAD obstacle (parapet / beam / slab edge whose underside is above step height) only ever hits the walker's head, and the
    // hull's head clearance is where walkers actually jam (a ramp passing under a parapet: the hull's top touches it as soon as the lane
    // is 0.1 m too narrow). Keep those lanes wider: such boxes block a little further out than wall-like obstacles.
    const float OVERHEAD_EXTRA = 0.16f;
    for (const AABB& b : boxes) {
        if (b.mx.y < 0.05f) continue;
        int cx0, cx1, cz0, cz1;
        crange(b.mn.x - inflate - OVERHEAD_EXTRA, b.mx.x + inflate + OVERHEAD_EXTRA, cx0, cx1);
        crangeZ(b.mn.z - inflate - OVERHEAD_EXTRA, b.mx.z + inflate + OVERHEAD_EXTRA, cz0, cz1);
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) {
                int c = idx(cx, cz);
                float px = cellX(cx), pz = cellZ(cz);
                float dx = std::max(b.mn.x - px, std::max(0.0f, px - b.mx.x));       // distance from the cell centre to the box (0 inside)
                float dz = std::max(b.mn.z - pz, std::max(0.0f, pz - b.mx.z));
                for (int l = 0; l < nLay[c]; l++) {
                    float h = lay[(size_t)c * MAXL + l];
                    if (b.mx.y > h + stepHeight + 1e-3f && b.mn.y < h + bodyHeight) {
                        float inf = b.mn.y > h + stepHeight + 1e-3f ? inflate + OVERHEAD_EXTRA : inflate;
                        if (dx <= inf && dz <= inf) okL[(size_t)c * MAXL + l] = 0;
                    }
                }
            }
    }
    for (const NavRamp& r : rampList) {
        int cx0, cx1, cz0, cz1;
        crange(r.bounds.mn.x - inflate, r.bounds.mx.x + inflate, cx0, cx1);
        crangeZ(r.bounds.mn.z - inflate, r.bounds.mx.z + inflate, cz0, cz1);
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) {
                int c = idx(cx, cz);
                float px = clampf(cellX(cx), r.bounds.mn.x, r.bounds.mx.x), pz = clampf(cellZ(cz), r.bounds.mn.z, r.bounds.mx.z);
                float surf = rampSurf(r, px, pz);
                for (int l = 0; l < nLay[c]; l++) {
                    float h = lay[(size_t)c * MAXL + l];
                    if (surf > h + stepHeight + 1e-3f && r.lowY < h + bodyHeight) okL[(size_t)c * MAXL + l] = 0;
                }
            }
    }
    // 3b. the physical hull must really fit at the node: a walker standing on a cell centre may not overlap the world (slab edge over a
    // stair landing, rail post ...). The box tests above are conservative approximations; this is the same test moveCircle uses.
    if (blockFn) {
        int dropped = 0;
        for (int c = 0; c < NC; c++)
            for (int l = 0; l < nLay[c]; l++) {
                size_t li = (size_t)c * MAXL + l;
                if (!okL[li]) continue;
                if (blockFn(cellX(c % dimX), cellZ(c / dimX), lay[li])) { okL[li] = 0; dropped++; }
            }
        logLine("NavGrid: %d nodes dropped because the physical hull does not fit there", dropped);
    }
    // compact
    for (int c = 0; c < NC; c++) {
        int k = 0;
        float tmp[MAXL];
        for (int l = 0; l < nLay[c]; l++) if (okL[(size_t)c * MAXL + l]) tmp[k++] = lay[(size_t)c * MAXL + l];
        for (int l = 0; l < k; l++) lay[(size_t)c * MAXL + l] = tmp[l];
        nLay[c] = (unsigned char)k;
        totalNodes += k;
    }
    for (int c = 0; c < NC; c++) blk[c] = layerNear(c, baseGround[size_t(c)], 1.3f) < 0 ? 1 : 0;

    // ---- 4. edges
    auto computeEdge = [&](int cell, int l, int k) -> unsigned char {
        int cx = cell % dimX, cz = cell / dimX;
        int nx = cx + NDX[k], nz = cz + NDZ[k];
        if (nx < 0 || nz < 0 || nx >= dimX || nz >= dimZ) return 255;
        int nc2 = idx(nx, nz);
        int cnt = nLay[nc2];
        if (!cnt) return 255;
        float h = lay[(size_t)cell * MAXL + l];
        // destination = the highest surface of the neighbour a walker can get onto. One cell can hold two stair
        // risers (0.6 m), so up to 0.66 m is allowed when the physical walk below confirms it.
        bool phys = groundFn && blockFn;
        // The classic BSP has 16-unit (0.4 m) risers: a 0.5 m grid edge
        // can span two. The replay below still enforces each physical step.
        float up = phys ? (dust2Active()?1.01f:0.66f) : stepHeight + 1e-3f;
        int best = -1;
        for (int j = 0; j < cnt; j++) if (lay[(size_t)nc2 * MAXL + j] <= h + up) best = j;
        if (best < 0) return 255;
        float hd = lay[(size_t)nc2 * MAXL + best];
        if (h - hd > MAX_DROP) return 255;
        if (phys && (std::fabs(hd - h) > 0.01f || dust2Active())) {
            // slopes / steps: replay the walk with the real collision tests (blocked by a tall tread beside the path,
            // a stair side wall, ... is exactly what stalls an enemy); flat moves between free cells need no check
            float y = h;
            float ax = cellX(cx), az = cellZ(cz), bx = cellX(nx), bz = cellZ(nz);
            int ns = (NDX[k] != 0 && NDZ[k] != 0) ? 9 : 6;           // ~8 cm steps, like a few frames of walking
            for (int s = 1; s <= ns; s++) {
                float t = (float)s / ns;
                float px = ax + (bx - ax) * t, pz = az + (bz - az) * t;
                if (blockFn(px, pz, y)) return 255;
                y = groundFn(px, pz, y);
            }
            if (y < hd - stepHeight - 1e-3f) return 255;      // never got up onto it
        }
        return (unsigned char)best;
    };
    for (int cell = 0; cell < NC; cell++) {
        for (int l = 0; l < nLay[cell]; l++) {
            size_t node = (size_t)cell * MAXL + l;
            for (int k = 0; k < 4; k++) eDest[node * 8 + k] = computeEdge(cell, l, k);
            for (int k = 4; k < 8; k++) {
                int ox = NDX[k] > 0 ? 0 : 1, oz = NDZ[k] > 0 ? 2 : 3;
                if (eDest[node * 8 + ox] == 255 || eDest[node * 8 + oz] == 255) continue;   // no corner cutting
                eDest[node * 8 + k] = computeEdge(cell, l, k);
            }
            for (int k = 0; k < 4; k++) if (eDest[node * 8 + k] == 255) { nearWall[node] = 1; break; }
        }
    }
    // ---- 5. connected components (union over edges): lets goals snap to a surface reachable from the walker
    {
        size_t NN = (size_t)NC * MAXL;
        comp.assign(NN, -1);
        std::vector<int> uf(NN);
        for (size_t i = 0; i < NN; i++) uf[i] = (int)i;
        auto find = [&](int a) { while (uf[a] != a) { uf[a] = uf[uf[a]]; a = uf[a]; } return a; };
        for (int cell = 0; cell < NC; cell++)
            for (int l = 0; l < nLay[cell]; l++) {
                int n = nodeOf(cell, l);
                for (int k = 0; k < 8; k++) {
                    unsigned char d = eDest[(size_t)n * 8 + k];
                    if (d == 255) continue;
                    int m = nodeOf(idx(cell % dimX + NDX[k], cell / dimX + NDZ[k]), d);
                    int a = find(n), b = find(m);
                    if (a != b) uf[a] = b;
                }
            }
        for (int cell = 0; cell < NC; cell++)
            for (int l = 0; l < nLay[cell]; l++) comp[nodeOf(cell, l)] = find(nodeOf(cell, l));
    }
}

int NavGrid::blockedCount() const {
    int n = 0;
    for (unsigned char v : blk) n += v;
    return n;
}

size_t NavGrid::memoryBytes() const {
    return baseGround.capacity()*sizeof(float)+blk.capacity() + nLay.capacity() + lay.capacity() * sizeof(float) + eDest.capacity() + nearWall.capacity() +
           gScore.capacity() * sizeof(float) + parent.capacity() * sizeof(int) + stamp.capacity() * sizeof(unsigned) +
           closedV.capacity() + comp.capacity() * sizeof(int);
}

int NavGrid::upperNodeCount() const {
    int n = 0;
    for (size_t c = 0; c < nLay.size(); c++)
        for (int l = 0; l < nLay[c]; l++) if (lay[c * MAXL + l] > 1.0f) n++;
    return n;
}

bool NavGrid::cellOf(float x, float z, int& cx, int& cz) const {
    cx = (int)std::floor((x - originX) / CELL);
    cz = (int)std::floor((z - originZ) / CELL);
    return cx >= 0 && cz >= 0 && cx < dimX && cz < dimZ;
}

Vec3 NavGrid::cellCenter(int cx, int cz) const {
    float h=cx>=0&&cz>=0&&cx<dimX&&cz<dimZ&&size_t(idx(cx,cz))<baseGround.size()?baseGround[size_t(idx(cx,cz))]:0;
    return Vec3(originX + (cx + 0.5f) * CELL, h, originZ + (cz + 0.5f) * CELL);
}

bool NavGrid::blockedCell(int cx, int cz) const {
    if (cx < 0 || cz < 0 || cx >= dimX || cz >= dimZ) return true;
    return blk[idx(cx, cz)] != 0;
}

int NavGrid::layerFor(int cell, float y) const {
    int best = -1;
    for (int l = 0; l < nLay[cell]; l++) if (lay[(size_t)cell * MAXL + l] <= y + 0.65f) best = l;
    return best;
}

int NavGrid::layerNear(int cell, float y, float tol) const {
    int best = -1;
    float bd = tol;
    for (int l = 0; l < nLay[cell]; l++) {
        float d = std::fabs(lay[(size_t)cell * MAXL + l] - y);
        if (d <= bd) { bd = d; best = l; }
    }
    return best;
}

float NavGrid::heightAt(float x, float z) const {
    int cx, cz;
    if (!cellOf(x, z, cx, cz) || lay.empty()) return 0.0f;
    int c = idx(cx, cz);
    float ground=baseGround.empty()?0:baseGround[size_t(c)];
    int l = layerNear(c, ground, 1.3f);
    return l < 0 ? ground : lay[(size_t)c * MAXL + l];
}

bool NavGrid::blockedAt(float x, float z, float y) const {
    int cx, cz;
    if (!cellOf(x, z, cx, cz) || lay.empty()) return true;
    return layerNear(idx(cx, cz), y, 1.3f) < 0;
}

bool NavGrid::nearestFree(const Vec3& p, Vec3& out, int maxRing) const {
    int cx, cz;
    if (!cellOf(p.x, p.z, cx, cz)) {
        cx = clampInt((int)std::floor((p.x - originX) / CELL), 0, dimX - 1);
        cz = clampInt((int)std::floor((p.z - originZ) / CELL), 0, dimZ - 1);
    }
    if (!blk.empty()) {
        int l = layerNear(idx(cx, cz), p.y, 1.3f);
        if (l >= 0 && !blockedAt(p.x, p.z, p.y)) { out = Vec3(p.x, lay[(size_t)idx(cx, cz) * MAXL + l], p.z); return true; }
    }
    float best = 1e30f;
    bool found = false;
    for (int r = 0; r <= maxRing; r++) {
        for (int dz = -r; dz <= r; dz++) {
            for (int dx = -r; dx <= r; dx++) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                int x = cx + dx, z = cz + dz;
                if (x < 0 || z < 0 || x >= dimX || z >= dimZ) continue;
                int l = layerNear(idx(x, z), p.y, 1.3f);
                if (l < 0) continue;
                Vec3 c = cellCenter(x, z);
                float d = (c.x - p.x) * (c.x - p.x) + (c.z - p.z) * (c.z - p.z);
                if (d < best) { best = d; out = Vec3(c.x, lay[(size_t)idx(x, z) * MAXL + l], c.z); found = true; }
            }
        }
        if (found) return true;
    }
    return false;
}

bool NavGrid::randomFreeNear(const Vec3& c, float radius, Vec3& out) const {
    for (int i = 0; i < 12; i++) {
        float a = rnd01() * 2.0f * PI;
        float r = std::sqrt(rnd01()) * radius;
        float x = c.x + std::cos(a) * r, z = c.z + std::sin(a) * r;
        int cx, cz;
        if (!cellOf(x, z, cx, cz)) continue;
        int l = layerNear(idx(cx, cz), c.y, 1.3f);
        if (l >= 0) { out = Vec3(x, lay[(size_t)idx(cx, cz) * MAXL + l], z); return true; }
    }
    return false;
}

bool NavGrid::losRaw(const Vec3& a, const Vec3& b, bool* heightChanged) const {
    float dx = b.x - a.x, dz = b.z - a.z;
    float len = std::sqrt(dx * dx + dz * dz);
    int steps = len < 0.001f ? 0 : (int)std::ceil(len / 0.2f);
    float inv = steps > 0 ? 1.0f / steps : 0.0f;
    float curH = a.y;
    for (int i = 0; i <= steps; i++) {
        float t = i * inv;
        float x = a.x + dx * t, z = a.z + dz * t;
        int cx, cz;
        if (!cellOf(x, z, cx, cz)) return false;
        int cell = idx(cx, cz);
        int best = -1;
        for (int l = 0; l < nLay[cell]; l++) if (lay[(size_t)cell * MAXL + l] <= curH + 0.55f) best = l;
        if (best < 0) return false;
        float nh = lay[(size_t)cell * MAXL + best];
        if (curH - nh > 0.6f) return false;      // never sweep over a ledge
        if (std::fabs(nh - curH) > 0.02f && heightChanged) *heightChanged = true;
        curH = nh;
    }
    return std::fabs(curH - b.y) < 0.75f;     // the sweep must END on b's surface (a goal on a deck above open ground is not "straight ahead")
}

bool NavGrid::los(const Vec3& a, const Vec3& b) const {
    if (lay.empty()) return false;
    float dx = b.x - a.x, dz = b.z - a.z;
    float len = std::sqrt(dx * dx + dz * dz);
    if (std::fabs(b.y - a.y) > 1.2f * len + 0.7f) return false;     // no straight walk climbs / drops more than the steepest ramp allows
    if (len < 0.001f) return !blockedAt(a.x, a.z, a.y);
    // sweep a ~0.4m wide corridor: centre line plus two lateral lines
    float nx = -dz / len * 0.2f, nz = dx / len * 0.2f;
    bool changed = false;
    if (!losRaw(a, b, &changed)) return false;
    if (changed && gfn && bfn) {            // stairs / ramps on the way: replay the walk with the real collision tests
        float y = a.y;
        int ns = (int)std::ceil(len / 0.1f);
        for (int i = 1; i <= ns; i++) {
            float t = (float)i / ns;
            float px = a.x + dx * t, pz = a.z + dz * t;
            if (bfn(px, pz, y)) return false;
            y = gfn(px, pz, y);
        }
    }
    Vec3 a1(a.x + nx, a.y, a.z + nz), b1(b.x + nx, b.y, b.z + nz);
    Vec3 a2(a.x - nx, a.y, a.z - nz), b2(b.x - nx, b.y, b.z - nz);
    if (!losRaw(a1, b1)) return false;
    if (!losRaw(a2, b2)) return false;
    return true;
}

float NavGrid::pathLength(const Vec3& from, const std::vector<Vec3>& path, int fromIdx) const {
    float L = 0;
    Vec3 p = from;
    for (size_t i = (size_t)std::max(0, fromIdx); i < path.size(); i++) {
        L += std::sqrt((path[i].x - p.x) * (path[i].x - p.x) + (path[i].z - p.z) * (path[i].z - p.z));
        p = path[i];
    }
    return L;
}

// Map a world point (with its surface height in p.y) to a graph node: its own cell if it has a surface
// at that height, otherwise the nearest cell (ring search) that does. wantComp >= 0 restricts the result to
// that connected component (so goals snap to a surface the enemy can actually reach, not a crate top on the roof).
bool NavGrid::resolve(const Vec3& p, int maxRing, int& node, Vec3& pt, int wantComp) const {
    int cx, cz;
    bool inside = cellOf(p.x, p.z, cx, cz);
    if (!inside) {
        cx = clampInt((int)std::floor((p.x - originX) / CELL), 0, dimX - 1);
        cz = clampInt((int)std::floor((p.z - originZ) / CELL), 0, dimZ - 1);
    }
    for (int pass = 0; pass < (wantComp >= 0 ? 2 : 1); pass++) {
        bool useComp = wantComp >= 0 && pass == 0;
        if (inside) {
            int c = idx(cx, cz);
            int l = layerFor(c, p.y);
            if (l >= 0 && p.y - lay[(size_t)c * MAXL + l] < 6.0f && (!useComp || comp[nodeOf(c, l)] == wantComp)) {
                node = nodeOf(c, l);
                pt = Vec3(p.x, lay[(size_t)c * MAXL + l], p.z);
                return true;
            }
        }
        float best = 1e30f;
        bool found = false;
        for (int r = 0; r <= maxRing && !found; r++) {
            for (int dz = -r; dz <= r; dz++) {
                for (int dx = -r; dx <= r; dx++) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                    int x = cx + dx, z = cz + dz;
                    if (x < 0 || z < 0 || x >= dimX || z >= dimZ) continue;
                    int c = idx(x, z);
                    int l = -1;
                    float bd = 1.3f;
                    for (int k = 0; k < nLay[c]; k++) {
                        float d = std::fabs(lay[(size_t)c * MAXL + k] - p.y);
                        if (d <= bd && (!useComp || comp[nodeOf(c, k)] == wantComp)) { bd = d; l = k; }
                    }
                    if (l < 0) continue;
                    Vec3 cc = cellCenter(x, z);
                    float d = (cc.x - p.x) * (cc.x - p.x) + (cc.z - p.z) * (cc.z - p.z);
                    if (d < best) { best = d; node = nodeOf(c, l); pt = Vec3(cc.x, lay[(size_t)c * MAXL + l], cc.z); found = true; }
                }
            }
        }
        if (found) return true;
    }
    return false;
}

int NavGrid::reachableUpper(const Vec3& from) const {
    int s;
    Vec3 pt;
    if (!resolve(from, 10, s, pt)) return 0;
    std::vector<unsigned char> seen((size_t)dimX * dimZ * MAXL, 0);
    std::vector<int> stack;
    stack.push_back(s);
    seen[s] = 1;
    int upper = 0;
    while (!stack.empty()) {
        int n = stack.back();
        stack.pop_back();
        int cell = n / MAXL;
        if (lay[n] > 1.0f) upper++;
        int cx = cell % dimX, cz = cell / dimX;
        for (int k = 0; k < 8; k++) {
            unsigned char d = eDest[(size_t)n * 8 + k];
            if (d == 255) continue;
            int ni = nodeOf(idx(cx + NDX[k], cz + NDZ[k]), d);
            if (seen[ni]) continue;
            seen[ni] = 1;
            stack.push_back(ni);
        }
    }
    return upper;
}

std::vector<NavGrid::Spot> NavGrid::reachableSpots(const Vec3& from) const {
    std::vector<Spot> res;
    int s;
    Vec3 pt;
    if (!resolve(from, 10, s, pt)) return res;
    std::vector<unsigned char> seen((size_t)dimX * dimZ * MAXL, 0);
    std::vector<int> stack;
    stack.push_back(s);
    seen[s] = 1;
    struct Acc { float x = 0, y = 0, z = 0; int n = 0; };
    std::vector<Acc> acc((size_t)(dimX / 8 + 1) * (dimZ / 8 + 1) * 24);
    while (!stack.empty()) {
        int n = stack.back();
        stack.pop_back();
        int cell = n / MAXL;
        int cx = cell % dimX, cz = cell / dimX;
        float h = lay[n];
        if (h > 1.0f) {
            int hb = std::min(23, (int)(h * 2.0f));
            Acc& a = acc[((size_t)(cz / 8) * (dimX / 8 + 1) + (cx / 8)) * 24 + hb];
            Vec3 c = cellCenter(cx, cz);
            a.x += c.x; a.z += c.z; a.y += h; a.n++;
        }
        for (int k = 0; k < 8; k++) {
            unsigned char d = eDest[(size_t)n * 8 + k];
            if (d == 255) continue;
            int ni = nodeOf(idx(cx + NDX[k], cz + NDZ[k]), d);
            if (seen[ni]) continue;
            seen[ni] = 1;
            stack.push_back(ni);
        }
    }
    for (const Acc& a : acc) if (a.n >= 6) res.push_back({Vec3(a.x / a.n, a.y / a.n, a.z / a.n), a.n});
    std::sort(res.begin(), res.end(), [](const Spot& a, const Spot& b) { return a.n > b.n; });
    return res;
}

bool NavGrid::findPath(const Vec3& from, const Vec3& to, std::vector<Vec3>& out, int* outExpanded, const SweepFn& fits) const {
    out.clear();
    if (outExpanded) *outExpanded = 0;
    partialPath = false;
    if (blk.empty()) return false;

    int startI, goalI;
    Vec3 sp, gp;
    if (!resolve(from, 6, startI, sp)) return false;
    if (!resolve(to, 12, goalI, gp, comp[startI])) return false;
    if(fits&&!fits(sp,sp))return false;
    if(fits&&!fits(gp,gp)) {
        // The ordinary nav node may fit a standard walker while the exact
        // requested point is too close to a wall for this larger body.
        const int cell=goalI/MAXL;Vec3 center=cellCenter(cell%dimX,cell/dimX);center.y=lay[goalI];
        if(fits(center,center)){gp=center;partialPath=true;}
    }
    Vec3 startPt = sp, endPt = gp;

    // trivial case: straight sweep is clear
    float flatD = std::sqrt((startPt.x - endPt.x) * (startPt.x - endPt.x) + (startPt.z - endPt.z) * (startPt.z - endPt.z));
    bool sameLevel = std::fabs(startPt.y - endPt.y) < 0.6f || flatD > 1.5f;      // (a goal right above / below us needs the stairs)
    auto clear=[&](const Vec3& a,const Vec3& b){return los(a,b)&&(!fits||fits(a,b));};
    if (sameLevel && clear(startPt, endPt)) {
        out.push_back(endPt);
        return true;
    }

    int gcell = goalI / MAXL;
    int gx = gcell % dimX, gz = gcell / dimX;

    curStamp++;
    if (curStamp == 0xFFFFFFFFu) { std::fill(stamp.begin(), stamp.end(), 0u); curStamp = 1; }
    std::fill(closedV.begin(), closedV.end(), 0);

    typedef std::pair<float, int> QN;
    std::priority_queue<QN, std::vector<QN>, std::greater<QN>> open;

    auto heur = [&](int cx, int cz) {
        float dx = (float)std::abs(cx - gx), dz = (float)std::abs(cz - gz);
        float mn = std::min(dx, dz), mx = std::max(dx, dz);
        return mx + 0.41421356f * mn;
    };

    int scell = startI / MAXL;
    int sx = scell % dimX, sz = scell / dimX;
    gScore[startI] = 0;
    parent[startI] = -1;
    stamp[startI] = curStamp;
    open.push({heur(sx, sz), startI});

    int expanded = 0;
    bool found = false;
    const int LIMIT = 30000;
    int bestNode = -1;                                // closest node to the goal seen so far (fallback if the goal is unreachable)
    float bestScore = 1e30f;
    float goalH = lay[goalI];

    while (!open.empty()) {
        QN top = open.top();
        open.pop();
        int cur = top.second;
        if (closedV[cur]) continue;
        closedV[cur] = 1;
        expanded++;
        if (cur == goalI) { found = true; break; }
        {
            int cc0 = cur / MAXL;
            float sc = heur(cc0 % dimX, cc0 / dimX) + 0.5f * std::fabs(lay[cur] - goalH);
            if (sc < bestScore) { bestScore = sc; bestNode = cur; }
        }
        if (expanded > LIMIT) break;
        int cell = cur / MAXL;
        int cx = cell % dimX, cz = cell / dimX;
        float ch = lay[cur];
        for (int k = 0; k < 8; k++) {
            unsigned char d = eDest[(size_t)cur * 8 + k];
            if (d == 255) continue;
            int nx = cx + NDX[k], nz = cz + NDZ[k];
            int ni = nodeOf(idx(nx, nz), d);
            if (closedV[ni]) continue;
            if(fits) {
                Vec3 a=cellCenter(cx,cz),b=cellCenter(nx,nz);a.y=ch;b.y=lay[ni];
                if(!fits(a,b))continue;
            }
            float step = k >= 4 ? 1.41421356f : 1.0f;
            if (nearWall[ni]) step += 0.35f;
            float dh = lay[ni] - ch;
            if (dh > 0.05f) step += dh * 0.4f;
            else if (dh < -0.6f) step += -dh * 1.5f;
            float ng = gScore[cur] + step;
            if (stamp[ni] != curStamp || ng < gScore[ni]) {
                stamp[ni] = curStamp;
                gScore[ni] = ng;
                parent[ni] = cur;
                open.push({ng + heur(nx, nz), ni});
            }
        }
    }
    if (outExpanded) *outExpanded = expanded;
    if (!found) {
        if (bestNode < 0 || bestNode == startI) return false;
        goalI = bestNode;                              // unreachable goal: walk to the closest reachable point instead
        int bc = goalI / MAXL;
        Vec3 cc = cellCenter(bc % dimX, bc / dimX);
        endPt = Vec3(cc.x, lay[goalI], cc.z);
        partialPath = true;
    }

    // reconstruct cell centres (goal -> start)
    std::vector<Vec3> pts;
    for (int c = goalI; c != -1; c = parent[c]) {
        int cell = c / MAXL;
        Vec3 cc = cellCenter(cell % dimX, cell / dimX);
        pts.push_back(Vec3(cc.x, lay[c], cc.z));
    }
    std::reverse(pts.begin(), pts.end());
    pts[0] = startPt;                    // true start position
    pts.back() = endPt;                  // true end position

    // string pulling (height-aware sweeps never cut across a stair edge, ledge or wall)
    int n = (int)pts.size() - 1;
    int i = 0;
    while (i < n) {
        int j = n;
        if (!clear(pts[i], pts[n])) {
            j = std::max(i + 1, std::min(n - 1, i + 40));
            while (j > i + 1 && !clear(pts[i], pts[j])) j--;
        }
        // Adjacent graph centres were checked during A*, but true start/goal
        // positions replace those centres when reconstructing the path.
        if(fits&&!clear(pts[i],pts[j])){out.clear();return false;}
        out.push_back(pts[j]);
        i = j;
    }
    return true;
}

void Game::buildNavGrid() {
    std::vector<NavRamp> rb;
    for (const Ramp& r : ramps) rb.push_back(NavRamp{r.bounds(), r.pos.y, r.rise, r.dir});
    nav.ext = bounds;
    const std::vector<AABB>* navBoxes = &colliders;
    std::vector<AABB> navFiltered;
    for (const AABB& b : colliders) if (b.flags & CF_NO_NAV) { for (const AABB& c : colliders) if (!(c.flags & CF_NO_NAV)) navFiltered.push_back(c); navBoxes = &navFiltered; break; }   // traversal.h: CF_NO_NAV colliders are invisible to the planner (zero cost when none is flagged)
    std::vector<AABB> withBuilds=*navBoxes;coopBuildNav(withBuilds);
    nav.build(withBuilds, rb, 0.42f, 0.5f, 2.1f,       // body height 2.1: hull 1.82 + margin for the next riser / ramp slope under the circle
              [this](float x, float z, float y) { return groundHeightAt(x, z, 0.34f, y, 0.5f); },
              [this](float x, float z, float y) { return circleBlocked(x, z, y, 0.34f, 1.82f, 0.5f) || (!trav.waters.empty() && trav.deepAt(x, z, y)); },
              [this](float x,float z){return terrainHeightForMap(mapIndex,x,z);});
    int upReach = nav.reachableUpper(playerSpawn);
    logLine("NavGrid built: %dx%d cells (%.2fm), %d ground-blocked, %d nodes (%d above 1m, %d reachable from spawn), %d colliders",
            nav.dimX, nav.dimZ, NavGrid::CELL, nav.blockedCount(), nav.nodeCount(), nav.upperNodeCount(), upReach,
            (int)colliders.size());
}

// debug: layers + outgoing edges of the cells in a world rectangle
void NavGrid::dumpRect(float x0, float z0, float x1, float z1) const {
    int c0, r0, c1, r1;
    cellOf(x0, z0, c0, r0);
    cellOf(x1, z1, c1, r1);
    for (int cz = r0; cz <= r1; cz++) {
        for (int cx = c0; cx <= c1; cx++) {
            int c = idx(cx, cz);
            Vec3 cc = cellCenter(cx, cz);
            char buf[256];
            int n = snprintf(buf, sizeof(buf), "cell (%.2f,%.2f):", cc.x, cc.z);
            for (int l = 0; l < nLay[c]; l++) {
                n += snprintf(buf + n, sizeof(buf) - n, " [h%.2f e=", lay[(size_t)c * MAXL + l]);
                for (int k = 0; k < 8; k++) {
                    unsigned char d = eDest[((size_t)c * MAXL + l) * 8 + k];
                    n += snprintf(buf + n, sizeof(buf) - n, "%c", d == 255 ? '.' : (char)('0' + d));
                }
                n += snprintf(buf + n, sizeof(buf) - n, "]");
            }
            if (!nLay[c]) snprintf(buf + n, sizeof(buf) - n, " (none)");
            logLine("%s", buf);
        }
    }
}
