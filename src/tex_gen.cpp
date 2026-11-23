// High-detail procedural material generation: albedo + normal + roughness/AO maps.
#include "game.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "stb_image.h"
#include <string>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <algorithm>

// material kinds (mirrors MatId order in game.h)
enum { MI_GROUND = 0, MI_ASPHALT, MI_CONCRETE, MI_METAL, MI_WOOD, MI_SAND, MI_WHITE, MI_COUNT };

// ---------------------------------------------------------------- noise helpers
static inline int wrapi(int v, int m) { int r = v % m; return r < 0 ? r + m : r; }

static float hashCell(int x, int y, int seed) {
    unsigned int h = (unsigned int)x * 374761393u
                   + (unsigned int)y * 668265263u
                   + (unsigned int)seed * 1442695041u;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return (h & 0xffffff) / 16777215.0f;
}

static float pnoise(float x, float y, int per, int seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi;
    float u = xf * xf * (3.0f - 2.0f * xf), v = yf * yf * (3.0f - 2.0f * yf);
    int x0 = wrapi(xi, per), y0 = wrapi(yi, per);
    int x1 = wrapi(xi + 1, per), y1 = wrapi(yi + 1, per);
    float a = hashCell(x0, y0, seed), b = hashCell(x1, y0, seed);
    float c = hashCell(x0, y1, seed), d = hashCell(x1, y1, seed);
    return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}

static float pfbm(float x, float y, int per, int seed, int oct) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        sum += pnoise(x, y, per, seed + i * 37) * amp;
        norm += amp;
        x *= 2.0f; y *= 2.0f; per *= 2; amp *= 0.5f;
    }
    return sum / norm;
}

static float pridge(float x, float y, int per, int seed, int oct) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        float n = pnoise(x, y, per, seed + i * 51);
        n = 1.0f - std::fabs(n * 2.0f - 1.0f);
        sum += n * n * amp;
        norm += amp;
        x *= 2.0f; y *= 2.0f; per *= 2; amp *= 0.5f;
    }
    return sum / norm;
}

static inline float sat(float v) { return clampf(v, 0.0f, 1.0f); }
static inline float sstep(float a, float b, float x) { return smoothstepf(a, b, x); }

// ---------------------------------------------------------------- scratch buffers
struct Surf {
    int size;
    std::vector<float> h;    // height, for normal map
    std::vector<float> r, g, b;
    std::vector<float> rough;
    std::vector<float> ao;
    explicit Surf(int s) : size(s), h(s * s), r(s * s), g(s * s), b(s * s),
                           rough(s * s, 0.7f), ao(s * s, 1.0f) {}
    inline int idx(int x, int y) const { return y * size + x; }
};

// roughness/ao -> height-derived ambient occlusion (contact darkening in cavities)
static void bakeAO(Surf& s) {
    int n = s.size;
    // blurred height (bring neighbourhoods down to a chebyshev distance)
    std::vector<float> blur(n * n, 0.0f), tmp(n * n, 0.0f);
    const int R = 6;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float acc = 0; int cnt = 0;
            for (int k = -R; k <= R; k++) { acc += s.h[s.idx(wrapi(x + k, n), y)]; cnt++; }
            tmp[s.idx(x, y)] = acc / (float)cnt;
        }
    }
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float acc = 0; int cnt = 0;
            for (int k = -R; k <= R; k++) { acc += tmp[s.idx(x, wrapi(y + k, n))]; cnt++; }
            blur[s.idx(x, y)] = acc / (float)cnt;
        }
    }
    for (int i = 0; i < n * n; i++) {
        float d = blur[i] - s.h[i];
        s.ao[i] = sat(1.0f - sstep(0.010f, 0.085f, d) * 0.62f);
    }
}

static void heightToNormal(const Surf& s, float strength, std::vector<unsigned char>& out) {
    int n = s.size;
    out.assign(n * n * 4, 255);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float hl = s.h[s.idx(wrapi(x - 1, n), y)];
            float hr = s.h[s.idx(wrapi(x + 1, n), y)];
            float hd = s.h[s.idx(x, wrapi(y - 1, n))];
            float hu = s.h[s.idx(x, wrapi(y + 1, n))];
            float dx = (hr - hl) * strength;
            float dy = (hu - hd) * strength;
            Vec3 nrm = normalize(Vec3(-dx, -dy, 1.0f));
            int i = (y * n + x) * 4;
            out[i + 0] = (unsigned char)(sat(nrm.x * 0.5f + 0.5f) * 255);
            out[i + 1] = (unsigned char)(sat(nrm.y * 0.5f + 0.5f) * 255);
            out[i + 2] = (unsigned char)(sat(nrm.z * 0.5f + 0.5f) * 255);
            out[i + 3] = (unsigned char)(sat(s.ao[s.idx(x, y)]) * 255);
        }
    }
}

static void flushAlbedo(const Surf& s, std::vector<unsigned char>& out) {
    int n = s.size;
    out.assign(n * n * 4, 255);
    for (int i = 0; i < n * n; i++) {
        out[i * 4 + 0] = (unsigned char)(sat(s.r[i]) * 255);
        out[i * 4 + 1] = (unsigned char)(sat(s.g[i]) * 255);
        out[i * 4 + 2] = (unsigned char)(sat(s.b[i]) * 255);
        out[i * 4 + 3] = 255;
    }
}

static void flushRough(const Surf& s, std::vector<unsigned char>& out) {
    int n = s.size;
    out.assign(n * n * 4, 255);
    for (int i = 0; i < n * n; i++) {
        unsigned char v = (unsigned char)(sat(s.rough[i]) * 255);
        out[i * 4 + 0] = v; out[i * 4 + 1] = v; out[i * 4 + 2] = v; out[i * 4 + 3] = 255;
    }
}

// ---------------------------------------------------------------- materials
static void genGround(Surf& s) {
    int n = s.size;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            float wx = fx * 6.0f + pfbm(fx * 3, fy * 3, 3, 91, 3) * 1.4f;
            float wy = fy * 6.0f + pfbm(fx * 3, fy * 3, 3, 92, 3) * 1.4f;
            float patches = pfbm(wx, wy, 6, 3, 5);
            float grain = pfbm(fx * 96, fy * 96, 96, 9, 3);
            float gravel = pfbm(fx * 220, fy * 220, 220, 15, 2);
            float dry = sstep(0.52f, 0.78f, patches);
            float mud = sstep(0.55f, 0.80f, pfbm(fx * 4 + 11, fy * 4, 4, 21, 4));
            float rr = 0.355f + patches * 0.16f + grain * 0.09f;
            float gg = 0.310f + patches * 0.14f + grain * 0.08f;
            float bb = 0.225f + patches * 0.10f + grain * 0.055f;
            // dry dusty patches
            rr = lerpf(rr, 0.46f + grain * 0.10f, dry * 0.55f);
            gg = lerpf(gg, 0.42f + grain * 0.09f, dry * 0.55f);
            bb = lerpf(bb, 0.33f + grain * 0.08f, dry * 0.55f);
            // damp mud patches
            rr = lerpf(rr, 0.20f, mud * 0.45f);
            gg = lerpf(gg, 0.165f, mud * 0.45f);
            bb = lerpf(bb, 0.125f, mud * 0.45f);
            // pebbles
            float peb = (gravel > 0.80f) ? sstep(0.80f, 0.92f, gravel) : 0.0f;
            float pebShade = (peb > 0.0f) ? 1.0f + (hashCell(x, y, 71) - 0.5f) * 0.5f : 0.0f;
            rr += peb * 0.24f * pebShade; gg += peb * 0.23f * pebShade; bb += peb * 0.20f * pebShade;
            // small stones / scattered debris (dark specks)
            float sp = hashCell(x, y, 133);
            if (sp > 0.9955f) { rr *= 0.55f; gg *= 0.55f; bb *= 0.58f; }
            if (sp < 0.0035f) { rr += 0.16f; gg += 0.15f; bb += 0.12f; }
            int i = s.idx(x, y);
            s.r[i] = rr; s.g[i] = gg; s.b[i] = bb;
            s.rough[i] = clampf(0.93f - peb * 0.20f, 0.55f, 1.0f);
            s.h[i] = 0.30f + patches * 0.22f + grain * 0.16f + gravel * 0.10f + peb * 0.55f + sp * 0.05f;
        }
    }
}

static void genAsphalt(Surf& s) {
    int n = s.size;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            float agg = pfbm(fx * 300, fy * 300, 300, 29, 2);
            float base = pfbm(fx * 22, fy * 22, 22, 33, 5);
            float wear = sstep(0.45f, 0.75f, pfbm(fx * 5 + 31, fy * 5, 5, 37, 4));
            float v = 0.085f + base * 0.045f + agg * 0.035f + wear * 0.045f;
            // tar / patch repair blobs
            float patch = sstep(0.70f, 0.86f, pfbm(fx * 7 + 5, fy * 7, 7, 43, 4));
            v = lerpf(v, v * 0.70f + 0.012f, patch);
            // cracks: thin dark lines along a ridged field
            float crack = pridge(fx * 9, fy * 9, 9, 61, 4);
            float crackMask = sstep(0.055f, 0.0f, crack) * sstep(0.35f, 0.62f, pfbm(fx * 3, fy * 3, 3, 63, 3));
            v -= crackMask * 0.07f;
            // oil stains
            float oil = sstep(0.72f, 0.88f, pfbm(fx * 4 + 17, fy * 4, 4, 67, 4));
            v = lerpf(v, 0.028f, oil * 0.85f);
            float r = v * 1.03f, g = v, bb = v * 0.99f;
            // exposed aggregate highlights
            if (agg > 0.86f) { r += 0.10f; g += 0.10f; bb += 0.095f; }
            int i = s.idx(x, y);
            s.r[i] = r; s.g[i] = g; s.b[i] = bb;
            s.rough[i] = clampf(0.62f + agg * 0.25f + oil * 0.25f, 0.35f, 1.0f);
            s.h[i] = 0.55f + agg * 0.35f + base * 0.10f - crackMask * 0.55f + oil * 0.05f;
        }
    }
}

static void genConcrete(Surf& s) {
    int n = s.size;
    const int panel = 4;            // panels across the texture
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            float speck = pfbm(fx * 260, fy * 260, 260, 5, 2);
            float nz = pfbm(fx * 26, fy * 26, 26, 11, 5);
            float base = 0.46f + nz * 0.10f + speck * 0.06f;
            // water stains: vertical streaks
            float streak = pfbm(fx * 18, fy * 2.0f, 18, 17, 4);
            float stain = sstep(0.55f, 0.80f, streak) * sstep(0.75f, 0.15f, fy);
            base -= stain * 0.13f;
            // rust / water run-off from ties
            float rust = sstep(0.72f, 0.92f, pfbm(fx * 9 + 3, fy * 9, 9, 23, 4));
            float r = base * 1.02f + rust * 0.10f;
            float g = base + rust * 0.045f;
            float bb = base * 0.95f;
            // seams between panels
            int sx = x % (n / panel), sy = y % (n / panel);
            float seam = 0.0f;
            if (sx < 3 || sy < 3) seam = 0.55f;
            if (sx < 1 || sy < 1) seam = 0.72f;
            // form-tie holes: periodic small recesses
            float holeR = 0.0f;
            {
                int hx = x % (n / panel), hy = y % (n / panel);
                float dx = (hx - n / (panel * 2)) / (float)n, dy = (hy - n / (panel * 2)) / (float)n;
                holeR = sstep(0.0075f, 0.0035f, std::sqrt(dx * dx + dy * dy));
            }
            // chips along the edges
            float chip = sstep(0.80f, 0.94f, pfbm(fx * 60, fy * 60, 60, 29, 3)) * (seam > 0.0f ? 1.0f : 0.0f);
            float shade = 1.0f - seam * 0.45f - holeR * 0.55f - chip * 0.25f;
            // hairline cracks
            float crack = pridge(fx * 13 + 2, fy * 13, 13, 31, 4);
            float cm = sstep(0.045f, 0.0f, crack);
            shade -= cm * 0.20f;
            // graffiti tag (a few coloured strokes)
            float tag = 0.0f;
            {
                float gx = fx * 8.0f, gy = fy * 8.0f;
                float wave = 0.5f + 0.5f * std::sin(gx * 3.1f + pfbm(gx, gy, 8, 77, 3) * 6.0f);
                float band = sstep(0.055f, 0.0f, std::fabs(gy - (0.55f + 0.10f * wave)));
                tag = band * sstep(0.25f, 0.55f, fx) * sstep(0.85f, 0.55f, fx);
            }
            Vec3 gc(0.62f, 0.14f, 0.20f);
            r = lerpf(r * shade, gc.x, tag * 0.75f);
            g = lerpf(g * shade, gc.y, tag * 0.75f);
            bb = lerpf(bb * shade, gc.z, tag * 0.75f);
            int i = s.idx(x, y);
            s.r[i] = r; s.g[i] = g; s.b[i] = bb;
            s.rough[i] = clampf(0.90f - rust * 0.10f + stain * 0.06f, 0.6f, 1.0f);
            s.h[i] = 0.60f + nz * 0.14f + speck * 0.08f - seam * 0.60f - holeR * 0.75f - cm * 0.30f - chip * 0.20f;
        }
    }
}

static void genMetal(Surf& s) {
    int n = s.size;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            float brush = pnoise(fx * 420, fy * 9, 420, 7);
            float nz = pfbm(fx * 18, fy * 18, 18, 11, 4);
            float base = 0.235f + brush * 0.055f + nz * 0.045f;
            // panel seams + rivets
            int seamX = x % (n / 3), seamY = y % (n / 3);
            float seam = (seamX < 2 || seamY < 2) ? 1.0f : 0.0f;
            float rivet = 0.0f;
            {
                int rx = x % (n / 3), ry = y % (n / 3);
                int step = n / 12;
                int cx = (rx / step) * step + step / 2;
                int cy = (ry / step) * step + step / 2;
                float dx = (rx - cx) / (float)n, dy = (ry - cy) / (float)n;
                float d = std::sqrt(dx * dx + dy * dy);
                rivet = sstep(0.0060f, 0.0032f, d);
            }
            // dents
            float dent = sstep(0.80f, 0.93f, pfbm(fx * 11 + 9, fy * 11, 11, 19, 3));
            // rust patches (rough, orange)
            float rust = sstep(0.60f, 0.82f, pfbm(fx * 6 + 41, fy * 6, 6, 41, 4));
            float rustEdge = sstep(0.50f, 0.70f, pfbm(fx * 26, fy * 26, 26, 47, 3));
            rust *= (0.35f + rustEdge * 0.65f);
            // paint chips revealing bare metal
            float chip = sstep(0.86f, 0.95f, pfbm(fx * 70, fy * 70, 70, 53, 3));
            float scratch = 0.0f;
            {
                float sc = pnoise(fx * 260, fy * 3.0f, 260, 59);
                scratch = sstep(0.86f, 0.96f, sc) * (hashCell(x, y, 61) > 0.4f ? 1.0f : 0.0f);
            }
            float shade = 1.0f - seam * 0.35f - dent * 0.18f;
            float r = base * shade, g = base * shade, b = base * 0.98f * shade;
            r += rivet * 0.10f; g += rivet * 0.10f; b += rivet * 0.10f;
            // rust colour
            r = lerpf(r, 0.42f + nz * 0.14f, rust);
            g = lerpf(g, 0.22f + nz * 0.08f, rust);
            b = lerpf(b, 0.11f + nz * 0.04f, rust);
            // chips reveal brighter steel
            r = lerpf(r, 0.58f, chip); g = lerpf(g, 0.60f, chip); b = lerpf(b, 0.62f, chip);
            r += scratch * 0.16f; g += scratch * 0.16f; b += scratch * 0.16f;
            // stencil marking
            float stencil = 0.0f;
            {
                float sx = fx * 10.0f, sy = fy * 10.0f;
                float inside = sstep(0.0f, 0.06f, sx - 2.0f) * sstep(4.6f, 4.5f, sx) *
                               sstep(0.0f, 0.06f, sy - 6.0f) * sstep(1.1f, 1.0f, sy);
                float bars = sstep(0.35f, 0.5f, std::fabs(std::sin(sx * 2.3f + sy * 0.7f)));
                stencil = inside * (1.0f - bars * 0.85f);
            }
            r = lerpf(r, 0.86f, stencil * 0.7f);
            g = lerpf(g, 0.82f, stencil * 0.7f);
            b = lerpf(b, 0.55f, stencil * 0.7f);
            int i = s.idx(x, y);
            s.r[i] = r; s.g[i] = g; s.b[i] = b;
            s.rough[i] = clampf(0.34f + rust * 0.55f + dent * 0.20f + chip * 0.30f + nz * 0.08f, 0.18f, 1.0f);
            s.h[i] = 0.60f + brush * 0.04f + nz * 0.06f + rivet * 0.55f - seam * 0.60f - dent * 0.30f + rust * 0.10f;
        }
    }
}

static void genWood(Surf& s) {
    int n = s.size;
    const int planks = 6;
    int plankH = n / planks;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            int row = y / plankH;
            float rowSeed = hashCell(row, 7, 991);
            float offset = rowSeed * 41.0f;
            float fx = (float)x / n, fy = (float)y / n;
            float xw = fx * 26.0f + offset;
            float wobble = pfbm(fx * 9, fy * 70, 9, 51, 3) * 4.0f;
            float rings = 0.5f + 0.5f * std::sin((xw + wobble) * 6.2831f * 0.35f);
            float grain = pfbm(fx * 140, fy * 26, 140, 19, 3);
            float base = 0.30f + rings * 0.075f + grain * 0.075f + rowSeed * 0.07f;
            // knots
            float knot = 0.0f;
            {
                float kx = hashCell(row, 13, 313) * 0.8f + 0.1f;
                float ky = (float)(y % plankH) / plankH;
                float dx = (fx - kx) * 1.6f, dy = (ky - 0.5f) * 0.55f;
                float d = std::sqrt(dx * dx + dy * dy);
                knot = sstep(0.055f, 0.012f, d);
            }
            // plank gaps
            float gap = 0.0f;
            int gpos = y % plankH;
            if (gpos < 3) gap = 1.0f;
            // split / splinter cracks
            float split = pridge(fx * 30 + offset, fy * 30, 30, 33, 3);
            float sm = sstep(0.05f, 0.0f, split) * sstep(0.20f, 0.6f, pfbm(fx * 5, fy * 5, 5, 35, 3));
            // nail heads near plank ends
            float nail = 0.0f;
            {
                int gx = x % n;
                int cy = (gpos / (plankH / 4)) * (plankH / 4) + plankH / 8;
                float dx = (gx - n / 8) / (float)n, dy = (gpos - cy) / (float)n;
                float d0 = std::sqrt(dx * dx + dy * dy);
                float dx2 = (gx - (n - n / 8)) / (float)n;
                float d1 = std::sqrt(dx2 * dx2 + dy * dy);
                nail = std::max(sstep(0.0070f, 0.0032f, d0), sstep(0.0070f, 0.0032f, d1));
            }
            float shade = 1.0f - gap * 0.60f - sm * 0.35f;
            float r = base * 1.42f * shade;
            float g = base * 0.97f * shade;
            float b = base * 0.60f * shade;
            r = lerpf(r, 0.145f, knot); g = lerpf(g, 0.095f, knot); b = lerpf(b, 0.055f, knot);
            r = lerpf(r, 0.55f, nail); g = lerpf(g, 0.56f, nail); b = lerpf(b, 0.58f, nail);
            // weathering: sun-bleached tops
            float bleach = sstep(0.5f, 0.9f, pfbm(fx * 4, fy * 4, 4, 71, 3)) * 0.35f;
            r = lerpf(r, 0.58f, bleach); g = lerpf(g, 0.48f, bleach); b = lerpf(b, 0.36f, bleach);
            int i = s.idx(x, y);
            s.r[i] = r; s.g[i] = g; s.b[i] = b;
            s.rough[i] = clampf(0.62f + grain * 0.22f + sm * 0.15f + nail * 0.2f, 0.35f, 1.0f);
            s.h[i] = 0.55f + rings * 0.05f + grain * 0.06f + nail * 0.60f - gap * 0.75f - sm * 0.45f - knot * 0.30f;
        }
    }
}

static void genSand(Surf& s) {
    int n = s.size;
    const int bags = 5;
    int bagH = n / bags;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            int row = y / bagH;
            float rowSeed = hashCell(row, 3, 313);
            float offset = rowSeed * 47.0f;
            float fx = (float)x / n, fy = (float)y / n;
            float bx = fx * n + offset;
            // bag body: bulbous shading with a dip between bags
            float v = (float)(y % bagH) / bagH;
            float bulge = 0.80f + 0.24f * std::sin(sat(v) * PI);
            // woven canvas weave
            float weaveU = 0.5f + 0.5f * std::sin((bx) * 1.9f);
            float weaveV = 0.5f + 0.5f * std::sin((y + offset * 0.3f) * 1.9f);
            float weave = std::max(weaveU, weaveV) * 0.10f - 0.03f;
            // roughness/fuzz
            float fuzz = pfbm(bx * 3.0f, fy * 60, 60, 23, 4);
            float dirt = sstep(0.60f, 0.85f, pfbm(bx * 0.9f, fy * 5, 5, 29, 4)) * sstep(0.5f, 0.0f, v);
            float base = 0.50f + fuzz * 0.13f + weave * 0.5f;
            base *= bulge;
            base = lerpf(base, base * 0.72f, dirt);
            // stitches along the top of each bag
            float stitch = 0.0f;
            {
                int sp = (int)(bx) % 26;
                int sv = y % bagH;
                if (sv < 3 && sp < 2) stitch = 1.0f;
            }
            base *= (1.0f - stitch * 0.35f);
            // seam between rows
            int seam = y % bagH;
            if (seam < 2) base *= 0.62f;
            int i = s.idx(x, y);
            s.r[i] = base * 1.06f; s.g[i] = base * 0.99f; s.b[i] = base * 0.66f;
            s.rough[i] = clampf(0.92f + fuzz * 0.06f, 0.7f, 1.0f);
            s.h[i] = 0.45f + weave * 0.30f + fuzz * 0.10f + bulge * 0.25f - (seam < 2 ? 0.45f : 0.0f) - stitch * 0.15f;
        }
    }
}

static void genCamo(Surf& s) {
    int n = s.size;
    Vec3 cols[4] = {{0.21f, 0.22f, 0.15f}, {0.33f, 0.31f, 0.21f}, {0.12f, 0.14f, 0.11f}, {0.40f, 0.37f, 0.26f}};
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            float warp = pfbm(fx * 4, fy * 4, 4, 81, 3) * 1.5f;
            float b1 = pfbm(fx * 7 + warp, fy * 7, 7, 61, 4);
            float b2 = pfbm(fx * 15 + warp * 0.4f, fy * 15, 15, 67, 4);
            float v = b1 * 0.65f + b2 * 0.35f;
            int idx = std::min((int)(v * 4.99f), 3);
            Vec3 c = cols[idx];
            float fabric = 0.5f + 0.5f * std::sin((fx * n * 1.7f + fy * n * 0.4f));
            float thread = pfbm(fx * 300, fy * 300, 300, 71, 2);
            float shade = 0.84f + fabric * 0.14f + thread * 0.10f;
            int i = s.idx(x, y);
            s.r[i] = c.x * shade; s.g[i] = c.y * shade; s.b[i] = c.z * shade;
            s.rough[i] = clampf(0.88f + thread * 0.10f, 0.6f, 1.0f);
            s.h[i] = 0.5f + fabric * 0.30f + thread * 0.20f;
        }
    }
}

// finishing pass: unsharp-mask + local contrast + saturation + micro grain => crisp, readable albedo
static void crispAlbedo(Surf& s, float sharpen, float contrast, float satBoost, float grain, int seed) {
    int n = s.size;
    std::vector<float>* ch[3] = { &s.r, &s.g, &s.b };
    std::vector<float> tmp(n * n), blur(n * n);
    float mean[3] = {0, 0, 0};
    for (int c = 0; c < 3; c++) {
        std::vector<float>& src = *ch[c];
        for (int i = 0; i < n * n; i++) mean[c] += src[i];
        mean[c] /= (float)(n * n);
        const int R = 2;
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float a = 0; for (int k = -R; k <= R; k++) a += src[s.idx(wrapi(x + k, n), y)];
                tmp[s.idx(x, y)] = a / (2 * R + 1);
            }
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                float a = 0; for (int k = -R; k <= R; k++) a += tmp[s.idx(x, wrapi(y + k, n))];
                blur[s.idx(x, y)] = a / (2 * R + 1);
            }
        for (int i = 0; i < n * n; i++) src[i] = std::max(0.0f, src[i] + (src[i] - blur[i]) * sharpen);
    }
    float meanL = mean[0] * 0.3f + mean[1] * 0.59f + mean[2] * 0.11f;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int i = s.idx(x, y);
            float g = 1.0f + (hashCell(x, y, seed) - 0.5f) * 2.0f * grain;
            float l = s.r[i] * 0.3f + s.g[i] * 0.59f + s.b[i] * 0.11f;
            float lc = meanL + (l - meanL) * contrast;
            float k = (l > 1e-4f) ? std::max(lc, 0.0f) / l : 1.0f;
            float r = s.r[i] * k, gg = s.g[i] * k, b = s.b[i] * k;
            float l2 = r * 0.3f + gg * 0.59f + b * 0.11f;
            s.r[i] = (l2 + (r - l2) * satBoost) * g;
            s.g[i] = (l2 + (gg - l2) * satBoost) * g;
            s.b[i] = (l2 + (b - l2) * satBoost) * g;
        }
}

// ---------------------------------------------------------------- real-world PBR sets (assets\pbr\<name>\{color,normal,rough,ao}.jpg)
// Pipeline layout (must match SCENE_FS): albedo rgb (sampled linear), normal.xyz = GL tangent-space normal and
// normal.a = ambient occlusion, rough.r = roughness. Albedo is stored as sRGB8 so the hardware linearises it.
struct PbrDef {
    const char* dir;
    float targetLum;   // mean linear luminance the set is exposed to (matches the old procedural albedo so lighting stays tuned)
    float nmScale;     // < 1 flattens the normal map
    float roughMul;    // roughness multiplier
    float desat;       // 0..1 pull of the albedo toward grey (tames strongly tinted photo sets)
};
static const PbrDef kPbr[6] = {
    {"ground",   0.30f, 0.85f, 1.08f, 0.25f},
    {"asphalt",  0.11f, 0.80f, 1.05f, 0.45f},
    {"concrete", 0.40f, 0.65f, 1.12f, 0.78f},
    {"metal",    0.25f, 0.75f, 0.72f, 0.55f},
    {"wood",     0.32f, 0.85f, 1.05f, 0.12f},
    {"sand",     0.40f, 0.65f, 1.08f, 0.12f},
};

static bool fileExists(const std::string& p) {
    DWORD a = GetFileAttributesA(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// asset root is resolved relative to the exe/dll location first (cwd independent), then cwd
static const std::string& pbrRoot() {
    static std::string root;
    static bool done = false;
    if (done) return root;
    done = true;
    if (getenv("MW4_NOPBR")) return root;
    char buf[MAX_PATH] = {0};
    std::string exeDir;
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
        exeDir = buf;
        size_t sl = exeDir.find_last_of("\\/");
        exeDir = (sl == std::string::npos) ? "" : exeDir.substr(0, sl + 1);
    }
    const std::string cands[] = { exeDir + "assets\\pbr\\", exeDir + "..\\assets\\pbr\\", "assets\\pbr\\", "..\\assets\\pbr\\" };
    for (const auto& c : cands)
        if (fileExists(c + "ground\\color.jpg")) { root = c; break; }
    return root;
}

static float g_s2l[256];
static void initS2L() {
    static bool init = false;
    if (init) return;
    init = true;
    for (int i = 0; i < 256; i++) {
        float c = i / 255.0f;
        g_s2l[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
}
static unsigned char linToSrgb8(float l) {
    static unsigned char lut[4097];
    static bool init = false;
    if (!init) {
        init = true;
        for (int i = 0; i <= 4096; i++) {
            float v = i / 4096.0f;
            float c = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
            lut[i] = (unsigned char)(sat(c) * 255.0f + 0.5f);
        }
    }
    return lut[(int)(sat(l) * 4096.0f + 0.5f)];
}

// load a decoded, vertically flipped (GL orientation) image; returns pixels (ch interleaved) or null
static unsigned char* loadPbrImage(const std::string& path, int ch, int& w, int& h) {
    int n = 0;
    stbi_set_flip_vertically_on_load(1);
    return stbi_load(path.c_str(), &w, &h, &n, ch);
}

// box-resample src (sw x sw, ch channels, byte values mapped through lut if non-null) down to size x size, as floats
static void boxDown(const unsigned char* src, int sw, int ch, int size, const float* lut, std::vector<float>& out) {
    out.assign((size_t)size * size * ch, 0.0f);
    for (int y = 0; y < size; y++) {
        int y0 = (int)((long long)y * sw / size), y1 = std::max(y0 + 1, (int)((long long)(y + 1) * sw / size));
        for (int x = 0; x < size; x++) {
            int x0 = (int)((long long)x * sw / size), x1 = std::max(x0 + 1, (int)((long long)(x + 1) * sw / size));
            float acc[4] = {0, 0, 0, 0};
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++) {
                    const unsigned char* p = src + ((size_t)yy * sw + xx) * ch;
                    for (int c = 0; c < ch; c++) acc[c] += lut ? lut[p[c]] : p[c] * (1.0f / 255.0f);
                }
            float inv = 1.0f / ((y1 - y0) * (x1 - x0));
            for (int c = 0; c < ch; c++) out[((size_t)y * size + x) * ch + c] = acc[c] * inv;
        }
    }
}

static bool loadPbrMaps(int kind, int size, MatMaps& out) {
    if (kind < 0 || kind >= 6) return false;
    const std::string& root = pbrRoot();
    if (root.empty()) return false;
    const PbrDef& d = kPbr[kind];
    std::string base = root + d.dir + "\\";
    initS2L();

    int cw = 0, ch = 0, nw = 0, nh = 0, rw = 0, rh = 0, aw = 0, ah = 0;
    unsigned char* col = loadPbrImage(base + "color.jpg", 3, cw, ch);
    unsigned char* nrm = loadPbrImage(base + "normal.jpg", 3, nw, nh);
    unsigned char* rgh = loadPbrImage(base + "rough.jpg", 1, rw, rh);
    unsigned char* ao = fileExists(base + "ao.jpg") ? loadPbrImage(base + "ao.jpg", 1, aw, ah) : nullptr;
    bool ok = col && nrm && rgh && cw == ch && nw == nh && rw == rh && cw >= size && nw >= size && rw >= size && (!ao || (aw == ah && aw >= size));
    if (ok) {
        std::vector<float> fc, fn, fr, fa;
        boxDown(col, cw, 3, size, g_s2l, fc);
        boxDown(nrm, nw, 3, size, nullptr, fn);
        boxDown(rgh, rw, 1, size, nullptr, fr);
        if (ao) boxDown(ao, aw, 1, size, nullptr, fa);
        size_t np = (size_t)size * size;
        double lum = 0;
        if (d.desat > 0.0f)
            for (size_t i = 0; i < np; i++) {
                float l = fc[i * 3] * 0.2126f + fc[i * 3 + 1] * 0.7152f + fc[i * 3 + 2] * 0.0722f;
                for (int c = 0; c < 3; c++) fc[i * 3 + c] = lerpf(fc[i * 3 + c], l, d.desat);
            }
        for (size_t i = 0; i < np; i++) lum += fc[i * 3] * 0.2126 + fc[i * 3 + 1] * 0.7152 + fc[i * 3 + 2] * 0.0722;
        lum /= (double)np;
        float gain = d.targetLum / std::max((float)lum, 1e-4f);
        logLine("pbr %s: %dx%d mean lum %.3f gain %.2f", d.dir, cw, ch, lum, gain);
        std::vector<unsigned char> alb(np * 4), nmb(np * 4), rb(np);
        for (size_t i = 0; i < np; i++) {
            alb[i * 4 + 0] = linToSrgb8(fc[i * 3 + 0] * gain);
            alb[i * 4 + 1] = linToSrgb8(fc[i * 3 + 1] * gain);
            alb[i * 4 + 2] = linToSrgb8(fc[i * 3 + 2] * gain);
            alb[i * 4 + 3] = 255;
            float nx = (fn[i * 3 + 0] * 2.0f - 1.0f) * d.nmScale;
            float ny = (fn[i * 3 + 1] * 2.0f - 1.0f) * d.nmScale;
            float nz = fn[i * 3 + 2] * 2.0f - 1.0f;
            float il = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz + 1e-8f);
            nmb[i * 4 + 0] = (unsigned char)(sat((nx * il) * 0.5f + 0.5f) * 255.0f + 0.5f);
            nmb[i * 4 + 1] = (unsigned char)(sat((ny * il) * 0.5f + 0.5f) * 255.0f + 0.5f);
            nmb[i * 4 + 2] = (unsigned char)(sat((nz * il) * 0.5f + 0.5f) * 255.0f + 0.5f);
            nmb[i * 4 + 3] = ao ? (unsigned char)(sat(fa[i]) * 255.0f + 0.5f) : 255;
            rb[i] = (unsigned char)(sat(fr[i] * d.roughMul) * 255.0f + 0.5f);
        }
        out.albedo.id = createTextureEx(size, size, alb.data(), 4, true);
        out.albedo.w = out.albedo.h = size;
        out.normal.id = createTextureEx(size, size, nmb.data(), 4, false);
        out.normal.w = out.normal.h = size;
        out.rough.id = createTextureEx(size, size, rb.data(), 1, false);
        out.rough.w = out.rough.h = size;
    } else {
        logLine("pbr %s: missing/invalid files in %s - using procedural", d.dir, base.c_str());
    }
    if (col) stbi_image_free(col);
    if (nrm) stbi_image_free(nrm);
    if (rgh) stbi_image_free(rgh);
    if (ao) stbi_image_free(ao);
    return ok;
}

// ---------------------------------------------------------------- public API
MatMaps genMaterialMaps(int kind, int size) {
    {
        MatMaps pbr;
        if (!graphicsVeryLow() && loadPbrMaps(kind, size, pbr)) return pbr;
    }
    if (size > 512) size = 512;   // procedural fallback is O(n^2) noise: keep it at the old size
    Surf s(size);
    switch (kind) {
        case MI_GROUND:   genGround(s);   break;
        case MI_ASPHALT:  genAsphalt(s);  break;
        case MI_CONCRETE: genConcrete(s); break;
        case MI_METAL:    genMetal(s);    break;
        case MI_WOOD:     genWood(s);     break;
        case MI_SAND:     genSand(s);     break;
        default:
            for (int i = 0; i < size * size; i++) { s.r[i] = s.g[i] = s.b[i] = 1.0f; s.rough[i] = 0.8f; s.h[i] = 0.5f; }
            break;
    }
    bakeAO(s);
    switch (kind) {
        case MI_GROUND:   crispAlbedo(s, 0.9f, 1.22f, 1.12f, 0.07f, 201); break;
        case MI_ASPHALT:  crispAlbedo(s, 1.1f, 1.30f, 1.00f, 0.09f, 202); break;
        case MI_CONCRETE: crispAlbedo(s, 0.9f, 1.18f, 1.10f, 0.05f, 203); break;
        case MI_METAL:    crispAlbedo(s, 0.8f, 1.18f, 1.10f, 0.04f, 204); break;
        case MI_WOOD:     crispAlbedo(s, 0.8f, 1.15f, 1.10f, 0.05f, 205); break;
        case MI_SAND:     crispAlbedo(s, 0.9f, 1.15f, 1.10f, 0.05f, 206); break;
        default: break;
    }

    float normalStrength = 3.4f;
    if (kind == MI_METAL) normalStrength = 3.0f;
    if (kind == MI_WOOD) normalStrength = 3.6f;
    if (kind == MI_GROUND) normalStrength = 3.0f;

    std::vector<unsigned char> alb, nrm, rgh;
    flushAlbedo(s, alb);
    heightToNormal(s, normalStrength, nrm);
    flushRough(s, rgh);

    MatMaps out;
    out.albedo = makeTexBytes(size, alb);
    out.normal = makeTexBytes(size, nrm);
    out.rough = makeTexBytes(size, rgh);
    return out;
}


// ---------------------------------------------------------------- handgun materials (viewmodel pistols)
// kind: 0 nitrided slide (G22), 1 brushed steel (Deagle), 2 stippled polymer, 3 diamond-checkered rubber grip.
// UV runs around (x) / along (y) the part. Albedo RGB is a ~0.9-centred tint (the mesh vertex colour sets the base colour);
// albedo ALPHA is a specular/metal mask (worn, oily areas shinier), the normal map alpha is cavity AO.
Texture genGunMaps(int kind, int size, Texture* normalOut) {
    Surf s(size);
    int n = size;
    std::vector<float> alpha((size_t)n * n, 1.0f);
    const int P = n / 128 < 4 ? 4 : n / 128;            // stipple / checker cell in texels
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            float fx = (float)x / n, fy = (float)y / n;
            int i = s.idx(x, y);
            float grain = hashCell(x, y, 91 + kind) - 0.5f;
            float mott = pfbm(fx * 7, fy * 7, 7, 120 + kind, 4);
            float scrA = sstep(0.90f, 0.985f, pnoise(fx * 360, fy * 5, 360, 131 + kind)) * (hashCell(x / 9, y / 70, 133) > 0.55f ? 1.0f : 0.0f);
            float scrB = sstep(0.93f, 0.99f, pnoise(fx * 12, fy * 400, 12, 137)) * (hashCell(x / 80, y / 7, 139) > 0.7f ? 1.0f : 0.0f);
            float scratch = scrA > scrB ? scrA : scrB;
            float fleck = sstep(0.985f, 1.0f, hashCell(x / 2, y / 2, 141 + kind));
            float v = 0.9f, a = 0.5f, h = 0.5f, ao = 1.0f;
            if (kind == 0) {            // nitrided / parkerized: matte, fine grain, worn highlights
                v = 0.86f + grain * 0.10f + (mott - 0.5f) * 0.18f;
                a = 0.30f + (mott - 0.5f) * 0.25f + scratch * 0.55f + fleck * 0.4f;
                v += scratch * 0.55f + fleck * 0.30f;
                h = 0.5f + grain * 0.06f - scratch * 0.10f;
            } else if (kind == 1) {     // brushed steel: long streaks, oil smears, faint tarnish
                float streak = pnoise(fx * 420, fy * 7, 420, 151) - 0.5f;
                float smear = pfbm(fx * 5, fy * 3, 5, 155, 3);
                float tarn = sstep(0.60f, 0.80f, pfbm(fx * 9 + 3, fy * 9, 9, 157, 3));
                v = 0.92f + streak * 0.20f + grain * 0.05f + (mott - 0.5f) * 0.14f - tarn * 0.12f + scratch * 0.22f;
                a = 0.74f + streak * 0.30f + (smear - 0.5f) * 0.40f - tarn * 0.30f + scratch * 0.20f;
                h = 0.5f + streak * 0.10f - scratch * 0.12f;
            } else if (kind == 2) {     // stippled polymer
                int cx = x / P, cy = y / P;
                float jx = hashCell(cx, cy, 161) - 0.5f, jy = hashCell(cx, cy, 163) - 0.5f;
                float dx = (x - cx * P) / (float)P - 0.5f - jx * 0.45f, dy = (y - cy * P) / (float)P - 0.5f - jy * 0.45f;
                float d = std::sqrt(dx * dx + dy * dy);
                float dot = sstep(0.46f, 0.12f, d) * (0.6f + 0.4f * hashCell(cx, cy, 165));
                float dirt = pfbm(fx * 6, fy * 6, 6, 167, 4);
                v = 0.80f + grain * 0.08f + dot * 0.07f - dirt * 0.14f + scratch * 0.18f;
                a = 0.10f + dot * 0.10f + scratch * 0.35f + sstep(0.62f, 0.8f, dirt) * 0.12f;
                h = 0.2f + dot * 0.8f; ao = 0.62f + 0.38f * dot;
            } else if (kind == 4) {     // anodised aluminium: bead-blast grain, bare-alloy wear on edges
                v = 0.84f + grain * 0.09f + (mott - 0.5f) * 0.12f + scratch * 0.50f + fleck * 0.35f;
                a = 0.55f + grain * 0.10f + scratch * 0.40f + fleck * 0.3f;
                h = 0.5f + grain * 0.14f - scratch * 0.10f;
            } else if (kind == 5) {     // blued steel: deep dark, fine polish lines, oily highlights
                float streak = pnoise(fx * 380, fy * 6, 380, 181) - 0.5f;
                float oil = pfbm(fx * 4, fy * 4, 4, 183, 3);
                v = 0.78f + streak * 0.16f + (oil - 0.5f) * 0.20f + scratch * 0.60f + fleck * 0.2f;
                a = 0.80f + streak * 0.25f + (oil - 0.5f) * 0.30f + scratch * 0.15f;
                h = 0.5f + streak * 0.08f - scratch * 0.10f;
            } else if (kind == 6) {     // wood: long grain, growth rings, oil sheen
                float warp = pfbm(fx * 3, fy * 2, 3, 191, 3);
                float ring = std::fabs(std::fmod(fx * 38.0f + warp * 7.0f + 64.0f, 1.0f) * 2.0f - 1.0f);
                float fiber = pnoise(fx * 260, fy * 9, 260, 193) - 0.5f;
                v = 0.62f + ring * 0.40f + fiber * 0.20f + (mott - 0.5f) * 0.22f + scratch * 0.2f;
                a = 0.22f + ring * 0.08f + (warp - 0.5f) * 0.18f + scratch * 0.2f;
                h = 0.5f + fiber * 0.12f + ring * 0.05f;
            } else if (kind == 7) {     // katana blade: polished steel, hazy hamon temper line, tiny fold lines
                // ring UV: x runs around the blade section, y along its length; the cutting edge sits at x ~ 0.75 (spine 0.25)
                float wob = pfbm(fy * 10, 1.0f, 10, 201, 3);
                float ex = fx - (0.64f + (wob - 0.5f) * 0.05f);            // distance from the hamon line on the edge-side face
                float exm = (1.0f - fx) - (0.64f + (wob - 0.5f) * 0.05f);  // same on the other face (mirror)
                float e = std::min(std::fabs(ex), std::fabs(exm));
                bool edgeSide = (fx > 0.64f - 0.03f && fx < 0.75f) || (fx > 0.25f && fx < 0.36f + 0.03f);
                float ham = edgeSide ? 0.0f : 0.0f;
                float band = sstep(0.06f, 0.0f, e);                          // thin bright temper line
                float misty = (fx > 0.5f ? (fx < 0.75f ? 1.0f : 0.0f) : (fx > 0.25f ? 1.0f : 0.0f)) * 0.0f;
                float hard = ((fx > 0.64f && fx < 0.86f) || (fx < 0.36f && fx > 0.14f)) ? 1.0f : 0.0f;   // hardened edge zone: brighter, slightly matte
                float fold = pnoise(fx * 8, fy * 300, 8, 203) - 0.5f;
                (void)ham; (void)misty;
                v = 0.80f + hard * 0.16f + band * 0.18f + fold * 0.10f + scratch * 0.25f;
                a = 0.92f - hard * 0.28f + band * 0.06f + fold * 0.10f;
                h = 0.5f + fold * 0.05f;
            } else if (kind == 8 || kind == 9 || kind == 11) {
                // Period stocks: fine longitudinal pores, restrained grain, no oversized orange rings.
                float warp=pnoise(fx*5,fy*2,5,211)*.7f+pnoise(fx*11,fy*3,11,213)*.12f;
                float fiber=pnoise(fx*180+warp,fy*5,180,215);
                float line=std::pow(.5f+.5f*std::sin((fx*80+warp)*6.2831853f),12.f);
                float pore=sstep(.70f,.88f,pnoise(fx*270,fy*19,270,217));
                float laminate=kind==9?std::sin((fx*34+warp*.25f)*6.2831853f)*.055f:0;
                v=.78f+(fiber-.5f)*.15f+(mott-.5f)*.12f-line*.07f-pore*.10f+laminate;
                a=.18f+(mott-.5f)*.10f;
                h=.5f+(fiber-.5f)*.035f-pore*.06f;
                if(kind==11) {
                    float u=std::fmod((x+y)/8.f+512.f,1.f),v1=std::fmod((x-y)/8.f+512.f,1.f);
                    float diamond=std::min(1-std::fabs(2*u-1),1-std::fabs(2*v1-1));
                    v*=.82f+diamond*.18f;h=.3f+diamond*.24f;ao=.82f+diamond*.18f;
                }
            } else if (kind == 10) {
                // Marbled phenolic resin, with shallow wear rather than metallic wood grain.
                float swirl=pfbm(fx*13+pfbm(fx*3,fy*3,3,221,3),fy*13,13,223,4);
                v=.78f+(swirl-.5f)*.26f+grain*.035f+scratch*.06f;
                a=.17f+(swirl-.5f)*.09f;h=.5f+grain*.018f;
            } else if (kind == 12) {
                // Matte phosphate finish: fine machining, dark oil, sparse bright handling wear.
                float oil=pfbm(fx*8,fy*5,8,227,3);
                v=.77f+grain*.10f+(mott-.5f)*.17f-oil*.06f+scratch*.28f+fleck*.14f;
                a=.24f+oil*.13f+scratch*.28f;h=.5f+grain*.045f-scratch*.05f;
            } else {                    // diamond checkering
                float a1 = std::fmod((x + y) / (float)P + 512.0f, 1.0f), b1 = std::fmod((x - y) / (float)P + 512.0f, 1.0f);
                float ta = 1.0f - std::fabs(a1 * 2.0f - 1.0f), tb = 1.0f - std::fabs(b1 * 2.0f - 1.0f);
                float pyr = std::min(ta, tb);
                float dirt = pfbm(fx * 6, fy * 6, 6, 171, 4);
                v = 0.78f + grain * 0.06f + pyr * 0.10f - dirt * 0.14f + scratch * 0.14f;
                a = 0.12f + pyr * 0.14f + scratch * 0.25f;
                h = 0.1f + pyr * 0.9f; ao = 0.58f + 0.42f * pyr;
            }
            v = sat(v);
            float tintR = 1.0f, tintG = 1.0f, tintB = 1.0f;
            if (kind == 1) { tintR = 0.99f; tintG = 1.0f; tintB = 1.03f; }
            if (kind == 0) { tintR = 1.0f;  tintG = 1.0f; tintB = 1.02f; }
            if (kind == 4) { tintR = 0.97f; tintG = 1.0f; tintB = 1.05f; }
            if (kind == 5) { tintR = 0.93f; tintG = 0.98f; tintB = 1.10f; }
            if (kind == 6) { tintR = 1.02f; tintG = 0.92f; tintB = 0.80f; }
            s.r[i] = sat(v * tintR); s.g[i] = sat(v * tintG); s.b[i] = sat(v * tintB);
            s.h[i] = h; s.ao[i] = ao;
            alpha[i] = sat(a);
        }
    }
    std::vector<unsigned char> alb, nrm;
    flushAlbedo(s, alb);
    for (int i = 0; i < n * n; i++) alb[i * 4 + 3] = (unsigned char)(alpha[i] * 255.0f);
    heightToNormal(s, kind>=8 ? (kind==11?2.4f:1.5f) : (kind == 2 || kind == 3) ? 5.0f : (kind == 6 ? 3.5f : 2.6f), nrm);
    if (normalOut) *normalOut = makeTexBytes(size, nrm);
    return makeTexBytes(size, alb);
}

Texture genCamoTexture(int size) {
    Surf s(size);
    genCamo(s);
    std::vector<unsigned char> alb;
    flushAlbedo(s, alb);
    return makeTexBytes(size, alb);
}
