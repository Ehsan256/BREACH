#pragma once
#include <cmath>
#include <algorithm>

constexpr float PI = 3.14159265358979323846f;
constexpr float deg2rad(float d) { return d * (PI / 180.0f); }
inline float rad2deg(float r) { return r * (180.0f / PI); }
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline int clampInt(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float signf(float v) { return v < 0.0f ? -1.0f : 1.0f; }
inline float fractf(float v) { return v - std::floor(v); }
inline unsigned int hashU(unsigned int x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hashf(unsigned int x) { return (hashU(x) & 0xffffff) / 16777215.0f; }

struct Vec2 {
    float x = 0, y = 0;
    Vec2() {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    explicit Vec3(float s) : x(s), y(s), z(s) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline float length2(const Vec3& v) { return dot(v, v); }
inline Vec3 normalize(const Vec3& v) {
    float l = length(v);
    return l > 1e-8f ? v / l : Vec3(0, 0, 0);
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 minv(const Vec3& a, const Vec3& b) { return {std::min(a.x,b.x), std::min(a.y,b.y), std::min(a.z,b.z)}; }
inline Vec3 maxv(const Vec3& a, const Vec3& b) { return {std::max(a.x,b.x), std::max(a.y,b.y), std::max(a.z,b.z)}; }

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() {}
    Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    Vec4(const Vec3& v, float w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
};

// Column-major 4x4 matrix (OpenGL layout).
struct Mat4 {
    float m[16];
    Mat4() { for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f; }
    static Mat4 identity() { return Mat4(); }
    static Mat4 zero() { Mat4 r; for (int i = 0; i < 16; i++) r.m[i] = 0; return r; }
    static Mat4 perspective(float fovyRad, float aspect, float zn, float zf) {
        Mat4 r = zero();
        float f = 1.0f / std::tan(fovyRad * 0.5f);
        r.m[0] = f / aspect;
        r.m[5] = f;
        r.m[10] = (zf + zn) / (zn - zf);
        r.m[11] = -1.0f;
        r.m[14] = (2.0f * zf * zn) / (zn - zf);
        return r;
    }
    static Mat4 ortho(float l, float r_, float b, float t, float zn, float zf) {
        Mat4 r = zero();
        r.m[0] = 2.0f / (r_ - l);
        r.m[5] = 2.0f / (t - b);
        r.m[10] = -2.0f / (zf - zn);
        r.m[12] = -(r_ + l) / (r_ - l);
        r.m[13] = -(t + b) / (t - b);
        r.m[14] = -(zf + zn) / (zf - zn);
        r.m[15] = 1.0f;
        return r;
    }
    static Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
        Vec3 f = normalize(center - eye);
        Vec3 s = normalize(cross(f, up));
        Vec3 u = cross(s, f);
        Mat4 r;
        r.m[0] = s.x; r.m[4] = s.y; r.m[8]  = s.z;  r.m[12] = -dot(s, eye);
        r.m[1] = u.x; r.m[5] = u.y; r.m[9]  = u.z;  r.m[13] = -dot(u, eye);
        r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z; r.m[14] = dot(f, eye);
        r.m[3] = 0;  r.m[7] = 0;  r.m[11] = 0;  r.m[15] = 1;
        return r;
    }
    static Mat4 translation(const Vec3& t) {
        Mat4 r; r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
    }
    static Mat4 scaling(const Vec3& s) {
        Mat4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r;
    }
    static Mat4 rotationX(float a) {
        Mat4 r; float c = std::cos(a), s = std::sin(a);
        r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r;
    }
    static Mat4 rotationY(float a) {
        Mat4 r; float c = std::cos(a), s = std::sin(a);
        r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r;
    }
    static Mat4 rotationZ(float a) {
        Mat4 r; float c = std::cos(a), s = std::sin(a);
        r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r;
    }
    Mat4 operator*(const Mat4& o) const {
        Mat4 r = zero();
        for (int c = 0; c < 4; c++)
            for (int cc = 0; cc < 4; cc++) {
                float s = 0;
                for (int k = 0; k < 4; k++) s += m[k * 4 + c] * o.m[cc * 4 + k];
                r.m[cc * 4 + c] = s;
            }
        return r;
    }
    Vec4 operator*(const Vec4& v) const {
        return {m[0]*v.x + m[4]*v.y + m[8]*v.z + m[12]*v.w,
                m[1]*v.x + m[5]*v.y + m[9]*v.z + m[13]*v.w,
                m[2]*v.x + m[6]*v.y + m[10]*v.z + m[14]*v.w,
                m[3]*v.x + m[7]*v.y + m[11]*v.z + m[15]*v.w};
    }
    Vec3 transformPoint(const Vec3& p) const {
        Vec4 v = (*this) * Vec4(p, 1.0f);
        return {v.x, v.y, v.z};
    }
    Vec3 transformDir(const Vec3& d) const {
        Vec4 v = (*this) * Vec4(d, 0.0f);
        return {v.x, v.y, v.z};
    }
};

// Per-collider pass-through flags (traversal.h): a set bit means "this collider does NOT stop that thing". 0 = solid for everything (default).
enum ColFlag : unsigned char { CF_NO_PLAYER = 1, CF_NO_BULLET = 2, CF_NO_VISION = 4, CF_NO_NAV = 8, CF_DEBRIS = 16 };
struct AABB {
    Vec3 mn, mx;
    int mat = -1;        // surface material (MatId) tag for footstep / impact sounds; -1 = unknown
    unsigned char flags = 0;   // ColFlag bits (0 = blocks walkers, bullets, vision and nav)
    Vec3 center() const { return (mn + mx) * 0.5f; }
    Vec3 size() const { return mx - mn; }
    bool contains(const Vec3& p) const {
        return p.x >= mn.x && p.x <= mx.x && p.y >= mn.y && p.y <= mx.y && p.z >= mn.z && p.z <= mx.z;
    }
};

inline bool rayAABB(const Vec3& ro, const Vec3& rd, const AABB& b, float& tmin, float& tmax) {
    tmin = 0.0f; tmax = 1e30f;
    for (int i = 0; i < 3; i++) {
        float o = (&ro.x)[i], d = (&rd.x)[i], mn = (&b.mn.x)[i], mx = (&b.mx.x)[i];
        if (std::fabs(d) < 1e-8f) {
            if (o < mn || o > mx) return false;
        } else {
            float inv = 1.0f / d;
            float t1 = (mn - o) * inv, t2 = (mx - o) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    return true;
}

inline bool raySphere(const Vec3& ro, const Vec3& rd, const Vec3& c, float r, float& t) {
    Vec3 oc = ro - c;
    float a = dot(rd, rd);
    float b = dot(oc, rd);
    float cc = dot(oc, oc) - r * r;
    float disc = b * b - a * cc;
    if (disc < 0) return false;
    float s = std::sqrt(disc);
    float t0 = (-b - s) / a;
    float t1 = (-b + s) / a;
    t = t0 >= 0 ? t0 : t1;
    return t >= 0;
}
