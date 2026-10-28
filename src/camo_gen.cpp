// Procedural weapon camo textures (progression.h: camo ids 1..11). Own tiny noise so tex_gen.cpp stays untouched.
// Albedo is deliberately bright: the gun's vertex colour multiplies it in the viewmodel shader.
#include "game.h"
#include <cmath>
#include <vector>

namespace {
inline float h2(int x, int y, int seed) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
inline int wr(int v, int m) { int r = v % m; return r < 0 ? r + m : r; }
// tileable value noise, `per` cells across
float vnoise(float x, float y, int per, int seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = h2(wr(xi, per), wr(yi, per), seed), b = h2(wr(xi + 1, per), wr(yi, per), seed);
    float c = h2(wr(xi, per), wr(yi + 1, per), seed), d = h2(wr(xi + 1, per), wr(yi + 1, per), seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
float fbm(float u, float v, int per, int seed, int oct) {
    float s = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < oct; o++) {
        s += vnoise(u * per, v * per, per, seed + o * 17) * amp; norm += amp;
        per *= 2; amp *= 0.5f;
    }
    return s / norm;
}
struct C3 { float r, g, b; };
inline C3 mix(C3 a, C3 b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline float sat(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float ss(float a, float b, float x) { float t = sat((x - a) / (b - a)); return t * t * (3 - 2 * t); }

C3 camoPixel(int camo, float u, float v, int N) {
    switch (camo) {
        case 1: case 2: case 5: {                // woodland / desert / arctic: layered blotches
            C3 pal[3][4] = {
                {{0.30f, 0.38f, 0.16f}, {0.46f, 0.36f, 0.20f}, {0.16f, 0.22f, 0.10f}, {0.07f, 0.08f, 0.05f}},
                {{0.78f, 0.66f, 0.46f}, {0.62f, 0.50f, 0.32f}, {0.88f, 0.78f, 0.58f}, {0.46f, 0.36f, 0.24f}},
                {{0.90f, 0.93f, 0.96f}, {0.70f, 0.76f, 0.82f}, {0.80f, 0.86f, 0.92f}, {0.50f, 0.56f, 0.64f}}};
            C3* p = pal[camo == 1 ? 0 : (camo == 2 ? 1 : 2)];
            float a = fbm(u, v, 4, 11 + camo, 4), b = fbm(u, v, 5, 41 + camo, 3), c = fbm(u, v, 6, 71 + camo, 3);
            C3 col = p[0];
            col = mix(col, p[1], ss(0.50f, 0.54f, a));
            col = mix(col, p[2], ss(0.55f, 0.59f, b));
            col = mix(col, p[3], ss(0.60f, 0.64f, c));
            return col;
        }
        case 3: case 6: {                        // urban / digital: pixel blocks
            int cells = camo == 3 ? 48 : 64;
            int cx = (int)(u * cells), cy = (int)(v * cells);
            float n = fbm((cx + 0.5f) / cells, (cy + 0.5f) / cells, 4, 90 + camo, 4);
            float j = h2(cx, cy, 5) * 0.12f;
            n += j - 0.06f;
            C3 pal[4];
            if (camo == 3) { pal[0] = {0.60f, 0.62f, 0.64f}; pal[1] = {0.40f, 0.42f, 0.45f}; pal[2] = {0.24f, 0.26f, 0.29f}; pal[3] = {0.82f, 0.84f, 0.86f}; }
            else { pal[0] = {0.30f, 0.42f, 0.22f}; pal[1] = {0.16f, 0.26f, 0.14f}; pal[2] = {0.52f, 0.50f, 0.30f}; pal[3] = {0.08f, 0.12f, 0.08f}; }
            return n < 0.40f ? pal[2] : (n < 0.50f ? pal[1] : (n < 0.62f ? pal[0] : pal[3]));
        }
        case 4: {                                // tiger stripes
            float w = fbm(u, v, 4, 101, 3);
            float s = std::sin((u * 11.0f + w * 4.0f) * 6.2831853f * 0.5f + v * 3.0f);
            float band = ss(0.15f, 0.35f, s);
            float edge = ss(0.60f, 0.85f, s);
            C3 base = mix({0.86f, 0.52f, 0.14f}, {0.95f, 0.70f, 0.30f}, fbm(u, v, 6, 3, 3));
            return mix(mix(base, {0.05f, 0.04f, 0.03f}, band * 0.55f), {0.03f, 0.02f, 0.02f}, edge);
        }
        case 7: {                                // blood: dark red with splatter
            float n = fbm(u, v, 5, 131, 4);
            float spl = ss(0.62f, 0.68f, fbm(u, v, 9, 151, 3));
            C3 base = mix({0.22f, 0.02f, 0.03f}, {0.42f, 0.03f, 0.04f}, n);
            return mix(base, {0.80f, 0.05f, 0.06f}, spl);
        }
        case 8: {                                // neon grid
            float gx = std::fabs(std::fmod(u * 16.0f, 1.0f) - 0.5f), gy = std::fabs(std::fmod(v * 16.0f, 1.0f) - 0.5f);
            float line = ss(0.44f, 0.5f, std::max(gx, gy));
            float pulse = 0.5f + 0.5f * std::sin(u * 6.2831853f * 2.0f + v * 6.2831853f * 3.0f);
            C3 glow = mix({0.10f, 0.95f, 1.00f}, {1.0f, 0.15f, 0.85f}, pulse);
            return mix({0.04f, 0.03f, 0.10f}, glow, line);
        }
        case 9: {                                // ocean: flowing blue waves
            float w = fbm(u, v, 4, 171, 3);
            float s = std::sin((v * 14.0f + w * 5.0f) * 3.14159265f);
            return mix({0.04f, 0.20f, 0.42f}, {0.15f, 0.62f, 0.85f}, ss(-0.3f, 0.9f, s));
        }
        case 10: {                               // gold, brushed
            float st = vnoise(u * 300.0f, v * 4.0f, 300, 191);
            float n = fbm(u, v, 6, 193, 4);
            float t = sat(0.55f + (st - 0.5f) * 0.3f + (n - 0.5f) * 0.6f);
            return mix({0.66f, 0.46f, 0.10f}, {1.00f, 0.84f, 0.38f}, t);
        }
        case 11: {                               // diamond: cyan facets
            float a = std::fmod((u + v) * 12.0f, 1.0f), b = std::fmod((u - v + 1.0f) * 12.0f, 1.0f);
            float ta = 1 - std::fabs(a * 2 - 1), tb = 1 - std::fabs(b * 2 - 1);
            float f = std::min(ta, tb);
            float sparkle = h2((int)(u * 12), (int)(v * 12), 7);
            C3 c = mix({0.30f, 0.68f, 0.82f}, {0.92f, 0.99f, 1.00f}, f * 0.8f + sparkle * 0.2f);
            return c;
        }
    }
    (void)N;
    return {1, 1, 1};
}
}

Texture genCamoPattern(int camo, int size) {
    std::vector<unsigned char> d((size_t)size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float u = (x + 0.5f) / size, v = (y + 0.5f) / size;
            C3 c = camoPixel(camo, u, v, size);
            size_t i = ((size_t)y * size + x) * 4;
            d[i] = (unsigned char)(sat(c.r) * 255.0f); d[i + 1] = (unsigned char)(sat(c.g) * 255.0f); d[i + 2] = (unsigned char)(sat(c.b) * 255.0f);
            d[i + 3] = 255;
        }
    }
    return makeTexBytes(size, d);
}

// cached per camo id; created lazily on the GL thread
GLuint camoTextureId(int c) {
    if (c <= 0 || c >= prog::CAMO_COUNT) return 0;
    static Texture cache[prog::CAMO_COUNT];
    if (!cache[c].id) cache[c] = genCamoPattern(c, 256);
    return cache[c].id;
}
GLuint Game::progCamoTexture(int weapon) {
    if (weapon < 0 || weapon >= prog::WPN_MAX) return 0;
    return camoTextureId(prog::g_prof.camo[weapon]);
}
