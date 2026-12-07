#include "render.h"
#include "ui/ui_atlas.h"
#include "gfx_perf.h"
#include "material_loader.h"
#include "depth_mesh.h"
#include "frame_constants.h"
#include "game_shaders.h"
#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>

// ------------------------------------------------------------------ shaders / mesh

// graphics overhaul (Phase 0): upload / compile accounting for the [gfx] and [load] reports.
long long gfxTextureBytes = 0;   // cumulative texture bytes uploaded (deletions not subtracted; compare deltas)
long long gfxMeshBytes = 0;      // cumulative VBO+IBO bytes uploaded
double gfxShaderCompileMs = 0;   // cumulative Shader::compile wall time
void logLine(const char* fmt, ...);

static long long texAllocBytes(int w, int h, int channels, bool mip) {
    // one level plus the standard mip chain (about 1/3 of the base level); GL driver may allocate more
    long long base = (long long)w * h * (channels == 1 ? 1 : 4);
    return mip ? base + base / 3 : base;
}

bool Shader::compile(const char* vsSrc, const char* fsSrc, std::string& err) {
    const char* originalFragment=fsSrc;
    std::string preparedFragment=frameConstantsShaderSource(fsSrc);
    const bool framed=preparedFragment!=(fsSrc?fsSrc:"");
    fsSrc=preparedFragment.c_str();
    LARGE_INTEGER t0, t1, freq;
    QueryPerformanceCounter(&t0);
    QueryPerformanceFrequency(&freq);
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vsSrc, nullptr);
    glCompileShader(vs);
    GLint ok = 0;
    glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {0};
        glGetShaderInfoLog(vs, 4095, nullptr, log);
        err = std::string("Vertex shader:\n") + log;
        glDeleteShader(vs);
        QueryPerformanceCounter(&t1);
        gfxShaderCompileMs += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        if(framed){logLine("[frame-ubo] vertex compile fallback: %s",err.c_str());frameConstantsDisable();return compile(vsSrc,originalFragment,err);}
        return false;
    }
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fsSrc, nullptr);
    glCompileShader(fs);
    glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = {0};
        glGetShaderInfoLog(fs, 4095, nullptr, log);
        err = std::string("Fragment shader:\n") + log;
        glDeleteShader(fs);
        glDeleteShader(vs);
        QueryPerformanceCounter(&t1);
        gfxShaderCompileMs += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        if(framed){logLine("[frame-ubo] fragment compile fallback: %s",err.c_str());frameConstantsDisable();return compile(vsSrc,originalFragment,err);}
        return false;
    }
    cache.clear();uniformLocations.clear();uniformValues.reset();
    prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = {0};
        glGetProgramInfoLog(prog, 4095, nullptr, log);
        err = std::string("Link:\n") + log;
        glDeleteProgram(prog);
        prog = 0;
        glDeleteShader(vs);
        glDeleteShader(fs);
        QueryPerformanceCounter(&t1);
        gfxShaderCompileMs += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
        if(framed){logLine("[frame-ubo] link fallback: %s",err.c_str());frameConstantsDisable();return compile(vsSrc,originalFragment,err);}
        return false;
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    QueryPerformanceCounter(&t1);
    gfxShaderCompileMs += (t1.QuadPart - t0.QuadPart) * 1000.0 / freq.QuadPart;
    bool bound=frameConstantsAttach(prog);
    if(framed&&!bound){logLine("[frame-ubo] program %u has no compatible active frame block",prog);frameConstantsDisable();destroy();return compile(vsSrc,originalFragment,err);}
    if(!getenv("MW4_NOUNIFORMVALUECACHE")){uniformValues=std::make_shared<UniformState>();uniformValues->program=prog;}
    return true;
}

void Shader::destroy() {
    frameConstantsForget(prog);
    if (prog) glDeleteProgram(prog);
    prog = 0;
    cache.clear();
    uniformLocations.clear();
    uniformValues.reset();
}

void Mesh::upload(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx) {
    if (!glGenVertexArrays) return;      // headless (--zombietest / --reloadtest): no GL context, nothing to upload
    if (!vao) glGenVertexArrays(1, &vao);
    if (!vbo) glGenBuffers(1, &vbo);
    if (!ebo) glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    std::vector<Vertex> uploadVertices=v;
    if(!getenv("MW4_NOTANGENTS"))buildMeshTangents(uploadVertices,idx);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(uploadVertices.size() * sizeof(Vertex)), uploadVertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(uint32_t)), idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,tangent));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),(void*)offsetof(Vertex,bakedAO));
    glBindVertexArray(0);
    indexCount = (int)idx.size();
    depthMeshUploaded(*this,v);
    gfxMeshBytes += (long long)v.size() * sizeof(Vertex) + (long long)idx.size() * 4;
}

void Mesh::draw() const {
    if (!vao || !indexCount) return;
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    gfxCount(indexCount);
}

void Mesh::destroy() {
    depthMeshReleased(vao);
    if (ebo) glDeleteBuffers(1, &ebo);
    if (vbo) glDeleteBuffers(1, &vbo);
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = vbo = ebo = 0;
    indexCount = 0;
}

void MeshBuilder::addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                          const Vec3& n, const Vec2& u0, const Vec2& u1, const Vec2& u2,
                          const Vec2& u3, const Vec3& color) {
    uint32_t base = (uint32_t)vertices.size();
    vertices.push_back({a, n, u0, color});
    vertices.push_back({b, n, u1, color});
    vertices.push_back({c, n, u2, color});
    vertices.push_back({d, n, u3, color});
    indices.push_back(base + 0); indices.push_back(base + 1); indices.push_back(base + 2);
    indices.push_back(base + 0); indices.push_back(base + 2); indices.push_back(base + 3);
}

void MeshBuilder::addBox(const Vec3& center, const Vec3& size, const Vec3& color, float uvWorld) {
    Vec3 h = size * 0.5f;
    float wx = size.x / uvWorld, wy = size.y / uvWorld, wz = size.z / uvWorld;
    Vec2 z0(0, 0), z1(wx, 0), z2(wx, wy), z3(0, wy);
    Vec2 x0(0, 0), x1(wz, 0), x2(wz, wy), x3(0, wy);
    Vec2 y0(0, 0), y1(wx, 0), y2(wx, wz), y3(0, wz);
    Vec3 c = center;
    addQuad({c.x-h.x,c.y-h.y,c.z+h.z},{c.x+h.x,c.y-h.y,c.z+h.z},{c.x+h.x,c.y+h.y,c.z+h.z},{c.x-h.x,c.y+h.y,c.z+h.z},
            {0,0,1}, z0,z1,z2,z3, color);
    addQuad({c.x+h.x,c.y-h.y,c.z-h.z},{c.x-h.x,c.y-h.y,c.z-h.z},{c.x-h.x,c.y+h.y,c.z-h.z},{c.x+h.x,c.y+h.y,c.z-h.z},
            {0,0,-1}, z0,z1,z2,z3, color);
    addQuad({c.x+h.x,c.y-h.y,c.z+h.z},{c.x+h.x,c.y-h.y,c.z-h.z},{c.x+h.x,c.y+h.y,c.z-h.z},{c.x+h.x,c.y+h.y,c.z+h.z},
            {1,0,0}, x0,x1,x2,x3, color);
    addQuad({c.x-h.x,c.y-h.y,c.z-h.z},{c.x-h.x,c.y-h.y,c.z+h.z},{c.x-h.x,c.y+h.y,c.z+h.z},{c.x-h.x,c.y+h.y,c.z-h.z},
            {-1,0,0}, x0,x1,x2,x3, color);
    addQuad({c.x-h.x,c.y+h.y,c.z+h.z},{c.x+h.x,c.y+h.y,c.z+h.z},{c.x+h.x,c.y+h.y,c.z-h.z},{c.x-h.x,c.y+h.y,c.z-h.z},
            {0,1,0}, y0,y1,y2,y3, color);
    addQuad({c.x-h.x,c.y-h.y,c.z-h.z},{c.x+h.x,c.y-h.y,c.z-h.z},{c.x+h.x,c.y-h.y,c.z+h.z},{c.x-h.x,c.y-h.y,c.z+h.z},
            {0,-1,0}, y0,y1,y2,y3, color);
}

void MeshBuilder::addBoxMat(const Mat4& m, const Vec3& size, const Vec3& color, float uvWorld) {
    Vec3 h = size * 0.5f;
    Vec3 p[8] = {
        {-h.x,-h.y,-h.z},{ h.x,-h.y,-h.z},{ h.x, h.y,-h.z},{-h.x, h.y,-h.z},
        {-h.x,-h.y, h.z},{ h.x,-h.y, h.z},{ h.x, h.y, h.z},{-h.x, h.y, h.z}
    };
    Vec3 wp[8];
    for (int i = 0; i < 8; i++) wp[i] = m.transformPoint(p[i]);
    float wx = size.x / uvWorld, wy = size.y / uvWorld, wz = size.z / uvWorld;
    Vec2 z0(0,0), z1(wx,0), z2(wx,wy), z3(0,wy);
    Vec2 x0(0,0), x1(wz,0), x2(wz,wy), x3(0,wy);
    Vec2 y0(0,0), y1(wx,0), y2(wx,wz), y3(0,wz);
    Vec3 nx = normalize(m.transformDir({1,0,0}));
    Vec3 ny = normalize(m.transformDir({0,1,0}));
    Vec3 nz = normalize(m.transformDir({0,0,1}));
    addQuad(wp[4], wp[5], wp[6], wp[7], nz, z0,z1,z2,z3, color);
    addQuad(wp[1], wp[0], wp[3], wp[2], -nz, z0,z1,z2,z3, color);
    addQuad(wp[5], wp[1], wp[2], wp[6], nx, x0,x1,x2,x3, color);
    addQuad(wp[0], wp[4], wp[7], wp[3], -nx, x0,x1,x2,x3, color);
    addQuad(wp[7], wp[6], wp[2], wp[3], ny, y0,y1,y2,y3, color);
    addQuad(wp[0], wp[1], wp[5], wp[4], -ny, y0,y1,y2,y3, color);
}

// ---- smooth / rounded primitives -------------------------------------------------
// Appends a (rows x cols) grid of vertices as triangles; winding is auto-corrected so
// the geometric normal agrees with the vertex normals (outward-facing CCW).
void MeshBuilder::addGrid(const std::vector<Vertex>& g, int rows, int cols) {
    if (rows < 2 || cols < 2) return;
    float agree = 0.0f;
    for (int r = 0; r + 1 < rows; r++)
        for (int c = 0; c + 1 < cols; c++) {
            const Vertex& a = g[r * cols + c];
            const Vertex& b = g[r * cols + c + 1];
            const Vertex& d = g[(r + 1) * cols + c];
            Vec3 gn = cross(b.pos - a.pos, d.pos - a.pos);
            agree += dot(gn, a.normal + b.normal + d.normal);
        }
    bool flip = agree < 0.0f;
    uint32_t base = (uint32_t)vertices.size();
    vertices.insert(vertices.end(), g.begin(), g.end());
    for (int r = 0; r + 1 < rows; r++)
        for (int c = 0; c + 1 < cols; c++) {
            uint32_t i0 = base + r * cols + c, i1 = i0 + 1;
            uint32_t i2 = base + (r + 1) * cols + c + 1, i3 = i2 - 1;
            if (!flip) { indices.push_back(i0); indices.push_back(i1); indices.push_back(i2);
                         indices.push_back(i0); indices.push_back(i2); indices.push_back(i3); }
            else       { indices.push_back(i0); indices.push_back(i2); indices.push_back(i1);
                         indices.push_back(i0); indices.push_back(i3); indices.push_back(i2); }
        }
}

// Revolve a run of (radial, axial) points around the frame axis (ey). Shared smooth vertices.
void MeshBuilder::revolveRun(const Vec3& origin, const Vec3& ex, const Vec3& ey, const Vec3& ez,
                             const std::vector<Vec2>& pts, const std::vector<Vec2>& nrm,
                             int segs, const Vec3& color, float uvWorld) {
    int n = (int)pts.size();
    if (n < 2) return;
    segs = std::max(segs, 3);
    float rMax = 0.0f;
    for (auto& p : pts) rMax = std::max(rMax, p.x);
    float circ = 2.0f * PI * std::max(rMax, 0.01f) / uvWorld;
    std::vector<float> arc(n, 0.0f);
    for (int i = 1; i < n; i++) {
        float dx = pts[i].x - pts[i - 1].x, dy = pts[i].y - pts[i - 1].y;
        arc[i] = arc[i - 1] + std::sqrt(dx * dx + dy * dy) / uvWorld;
    }
    std::vector<Vertex> g((size_t)n * (segs + 1));
    for (int j = 0; j <= segs; j++) {
        float a = (float)j / segs * 2.0f * PI;
        Vec3 rad = ex * std::cos(a) + ez * std::sin(a);
        for (int i = 0; i < n; i++) {
            Vertex v;
            v.pos = origin + rad * pts[i].x + ey * pts[i].y;
            v.normal = normalize(rad * nrm[i].x + ey * nrm[i].y);
            v.uv = Vec2((float)j / segs * circ, arc[i]);
            v.color = color;
            g[(size_t)i * (segs + 1) + j] = v;
        }
    }
    addGrid(g, n, segs + 1);
}

void MeshBuilder::addDisc(const Vec3& center, const Vec3& n, const Vec3& ex, const Vec3& ez, float radius,
                          int segs, const Vec3& color, float uvWorld) {
    if (radius <= 1e-5f) return;
    uint32_t base = (uint32_t)vertices.size();
    vertices.push_back({center, n, Vec2(0.5f, 0.5f) * (radius * 2.0f / uvWorld), color});
    for (int j = 0; j <= segs; j++) {
        float a = (float)j / segs * 2.0f * PI;
        float c = std::cos(a), s = std::sin(a);
        vertices.push_back({center + (ex * c + ez * s) * radius, n,
                            Vec2(0.5f + 0.5f * c, 0.5f + 0.5f * s) * (radius * 2.0f / uvWorld), color});
    }
    // choose winding so the triangle faces along n
    Vec3 gn = cross(vertices[base + 1].pos - center, vertices[base + 2].pos - center);
    bool flip = dot(gn, n) < 0.0f;
    for (int j = 0; j < segs; j++) {
        indices.push_back(base);
        if (!flip) { indices.push_back(base + 1 + j); indices.push_back(base + 2 + j); }
        else       { indices.push_back(base + 2 + j); indices.push_back(base + 1 + j); }
    }
}

void MeshBuilder::addCylinderSmooth(const Vec3& base, float radius, float height, int seg, const Vec3& color, float uvWorld) {
    seg = std::max(seg, 14);
    std::vector<Vec2> pts = { Vec2(radius, 0.0f), Vec2(radius, height) };
    std::vector<Vec2> nrm = { Vec2(1, 0), Vec2(1, 0) };
    revolveRun(base, Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1), pts, nrm, seg, color, uvWorld);
    addDisc(base + Vec3(0, height, 0), Vec3(0, 1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1), radius, seg, color, uvWorld);
    addDisc(base, Vec3(0, -1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1), radius, seg, color, uvWorld);
}

void MeshBuilder::addCylinder(const Vec3& base, float radius, float height, int seg, const Vec3& color, float uvWorld) {
    addCylinderSmooth(base, radius, height, seg, color, uvWorld);
}

void MeshBuilder::addCylinderMat(const Mat4& m, float radius, float height, int seg, const Vec3& color, float uvWorld) {
    size_t v0 = vertices.size();
    addCylinderSmooth(Vec3(0, 0, 0), radius, height, seg, color, uvWorld);
    for (size_t i = v0; i < vertices.size(); i++) {
        vertices[i].pos = m.transformPoint(vertices[i].pos);
        vertices[i].normal = normalize(m.transformDir(vertices[i].normal));
    }
}

void MeshBuilder::addSphere(const Vec3& center, const Vec3& radii, const Vec3& color, int segs, int rings) {
    segs = std::max(segs, 6);
    rings = std::max(rings, 4);
    Vec3 ir2(1.0f / (radii.x * radii.x), 1.0f / (radii.y * radii.y), 1.0f / (radii.z * radii.z));
    float circ = PI * (radii.x + radii.z) / 2.0f;
    std::vector<Vertex> g((size_t)(rings + 1) * (segs + 1));
    for (int r = 0; r <= rings; r++) {
        float t = (float)r / rings * PI;
        float st = std::sin(t), ct = std::cos(t);
        for (int j = 0; j <= segs; j++) {
            float p = (float)j / segs * 2.0f * PI;
            Vec3 d(st * std::cos(p), ct, st * std::sin(p));
            Vertex v;
            v.pos = center + Vec3(d.x * radii.x, d.y * radii.y, d.z * radii.z);
            v.normal = normalize(Vec3(d.x * radii.x * ir2.x, d.y * radii.y * ir2.y, d.z * radii.z * ir2.z));
            v.uv = Vec2((float)j / segs * circ / 2.0f, (1.0f - (float)r / rings) * radii.y * PI / 2.0f);
            v.color = color;
            g[(size_t)r * (segs + 1) + j] = v;
        }
    }
    addGrid(g, rings + 1, segs + 1);
}

void MeshBuilder::addCapsule(const Vec3& base, const Vec3& top, float radius, int segs, const Vec3& color) {
    Vec3 axis = top - base;
    float L = length(axis);
    Vec3 ey = L > 1e-6f ? axis / L : Vec3(0, 1, 0);
    Vec3 ref = std::fabs(ey.y) < 0.95f ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
    Vec3 ex = normalize(cross(ref, ey));
    Vec3 ez = cross(ey, ex);
    segs = std::max(segs, 8);
    int hr = std::max(3, segs / 3);
    std::vector<Vec2> pts, nrm;
    for (int i = 0; i <= hr; i++) {   // bottom hemisphere: pole -> equator
        float p = (float)i / hr * (PI * 0.5f);
        Vec2 nn(std::sin(p), -std::cos(p));
        pts.push_back(Vec2(nn.x * radius, nn.y * radius));
        nrm.push_back(nn);
    }
    for (int i = 0; i <= hr; i++) {   // top hemisphere: equator -> pole
        float p = (float)i / hr * (PI * 0.5f);
        Vec2 nn(std::cos(p), std::sin(p));
        pts.push_back(Vec2(nn.x * radius, L + nn.y * radius));
        nrm.push_back(nn);
    }
    revolveRun(base, ex, ey, ez, pts, nrm, segs, color, 1.0f);
}

void MeshBuilder::addRoundedBox(const Vec3& center, const Vec3& size, float radius, const Vec3& color, int segs, float uvWorld) {
    Vec3 h = size * 0.5f;
    float r = std::min(radius, std::min(h.x, std::min(h.y, h.z)) * 0.999f);
    if (r <= 1e-5f) { addBox(center, size, color, uvWorld); return; }
    Vec3 hi(h.x - r, h.y - r, h.z - r);
    int half = std::max(1, (segs + 1) / 2);
    // 1D sample lists per axis: offsets from -H..-hi (rounded zone), -hi..hi (flat), hi..H
    auto samples = [&](float hiA) {
        std::vector<float> s;
        for (int i = 0; i <= half; i++) {                 // -H .. -hi, angle 45deg .. 0
            float a = (1.0f - (float)i / half) * (PI * 0.25f);
            s.push_back(-hiA - r * std::tan(a));
        }
        for (int i = 0; i <= half; i++) {                 // hi .. H
            float a = ((float)i / half) * (PI * 0.25f);
            s.push_back(hiA + r * std::tan(a));
        }
        return s;
    };
    // face axes (n, t1, t2) with t1 x t2 = n
    const int faces[6][3] = { {0, 1, 2}, {0, 2, 1}, {1, 2, 0}, {1, 0, 2}, {2, 0, 1}, {2, 1, 0} };
    const float sgn[6] = { 1, -1, 1, -1, 1, -1 };
    for (int f = 0; f < 6; f++) {
        int an = faces[f][0], a1 = faces[f][1], a2 = faces[f][2];
        float H[3] = { h.x, h.y, h.z }, HI[3] = { hi.x, hi.y, hi.z };
        std::vector<float> s1 = samples(HI[a1]), s2 = samples(HI[a2]);
        int cols = (int)s1.size(), rows = (int)s2.size();
        std::vector<Vertex> g((size_t)rows * cols);
        for (int j = 0; j < rows; j++)
            for (int i = 0; i < cols; i++) {
                float pc[3], in[3];
                pc[an] = sgn[f] * H[an];
                pc[a1] = s1[i];
                pc[a2] = s2[j];
                for (int k = 0; k < 3; k++) in[k] = clampf(pc[k], -HI[k], HI[k]);
                Vec3 d(pc[0] - in[0], pc[1] - in[1], pc[2] - in[2]);
                Vec3 n = normalize(d);
                if (length2(n) < 0.5f) { float tn[3] = {0, 0, 0}; tn[an] = sgn[f]; n = Vec3(tn[0], tn[1], tn[2]); }
                Vec3 p = center + Vec3(in[0], in[1], in[2]) + n * r;
                Vertex v;
                v.pos = p;
                v.normal = n;
                v.uv = Vec2(((&p.x)[a1] - (&center.x)[a1]) / uvWorld + 0.5f, ((&p.x)[a2] - (&center.x)[a2]) / uvWorld + 0.5f);
                v.color = color;
                g[(size_t)j * cols + i] = v;
            }
        addGrid(g, rows, cols);
    }
}

void MeshBuilder::addLathe(const std::vector<Vec2>& profile, int segs, const Vec3& color, const Vec3& origin, bool capEnds, float uvWorld) {
    int n = (int)profile.size();
    if (n < 2) return;
    segs = std::max(segs, 8);
    // per-segment outward normals (profile runs bottom -> top, outside is +radius side)
    std::vector<Vec2> sn(n - 1);
    std::vector<bool> ok(n - 1, false);
    for (int i = 0; i + 1 < n; i++) {
        float dr = profile[i + 1].x - profile[i].x, dy = profile[i + 1].y - profile[i].y;
        float l = std::sqrt(dr * dr + dy * dy);
        if (l > 1e-6f) { sn[i] = Vec2(dy / l, -dr / l); ok[i] = true; }
    }
    const float creaseCos = std::cos(deg2rad(48.0f));
    auto smoothN = [&](int seg, int nb) {   // normal of `seg` at the shared point with neighbour `nb`
        Vec2 a = sn[seg];
        if (nb < 0 || nb >= n - 1 || !ok[nb]) return a;
        Vec2 b = sn[nb];
        if (a.x * b.x + a.y * b.y < creaseCos) return a;
        Vec2 s(a.x + b.x, a.y + b.y);
        float l = std::sqrt(s.x * s.x + s.y * s.y);
        return l > 1e-6f ? Vec2(s.x / l, s.y / l) : a;
    };
    float vbase = 0.0f;
    for (int i = 0; i + 1 < n; i++) {
        if (!ok[i]) continue;
        // find previous / next valid segment (skipping zero-length duplicates)
        int prev = i - 1; while (prev >= 0 && !ok[prev]) prev--;
        int next = i + 1; while (next < n - 1 && !ok[next]) next++;
        std::vector<Vec2> pts = { profile[i], profile[i + 1] };
        std::vector<Vec2> nrm = { smoothN(i, prev), smoothN(i, next) };
        revolveRun(origin, Vec3(1, 0, 0), Vec3(0, 1, 0), Vec3(0, 0, 1), pts, nrm, segs, color, uvWorld);
        (void)vbase;
    }
    if (capEnds) {
        if (profile[0].x > 1e-5f)
            addDisc(origin + Vec3(0, profile[0].y, 0), Vec3(0, -1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1), profile[0].x, segs, color, uvWorld);
        if (profile[n - 1].x > 1e-5f)
            addDisc(origin + Vec3(0, profile[n - 1].y, 0), Vec3(0, 1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1), profile[n - 1].x, segs, color, uvWorld);
    }
}

void MeshBuilder::addPlaneXZ(const Vec3& center, float sx, float sz, const Vec3& color, float uvWorld, float y) {
    float ux = sx / uvWorld, uz = sz / uvWorld;
    addQuad({center.x-sx*0.5f, y, center.z+sz*0.5f}, {center.x+sx*0.5f, y, center.z+sz*0.5f},
            {center.x+sx*0.5f, y, center.z-sz*0.5f}, {center.x-sx*0.5f, y, center.z-sz*0.5f},
            {0,1,0}, {0,0}, {ux,0}, {ux,uz}, {0,uz}, color);
}

Mesh MeshBuilder::build() const {
    Mesh m;
    if (!vertices.empty()) m.upload(vertices, indices);
    return m;
}

// ------------------------------------------------------------------ textures

static float hash2(int x, int y, int seed) {
    unsigned int h = hashU((unsigned int)(x * 374761393 + y * 668265263 + seed * 1442695041));
    return (h & 0xffffff) / 16777215.0f;
}

static float vnoise(float x, float y, int period, int seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi;
    float u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    int x0 = ((xi % period) + period) % period;
    int y0 = ((yi % period) + period) % period;
    int x1 = (x0 + 1) % period, y1 = (y0 + 1) % period;
    float a = hash2(x0, y0, seed), b = hash2(x1, y0, seed);
    float c = hash2(x0, y1, seed), d = hash2(x1, y1, seed);
    return lerpf(lerpf(a, b, u), lerpf(c, d, u), v);
}

static float fbm(float x, float y, int period, int seed, int oct = 4) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        sum += vnoise(x, y, period, seed + i * 17) * amp;
        norm += amp;
        x *= 2; y *= 2; period *= 2; amp *= 0.5f;
    }
    return sum / norm;
}

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef GL_TEXTURE_COMPARE_MODE
#define GL_TEXTURE_COMPARE_MODE 0x884C
#endif
#ifndef GL_TEXTURE_COMPARE_FUNC
#define GL_TEXTURE_COMPARE_FUNC 0x884D
#endif
#ifndef GL_COMPARE_REF_TO_TEXTURE
#define GL_COMPARE_REF_TO_TEXTURE 0x884E
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#define GL_TEXTURE_LOD_BIAS 0x8501
#endif

// max anisotropy supported by the driver (0 = unsupported); queried once
static float maxAnisotropy() {
    static float cached = -1.0f;
    if (cached >= 0.0f) return cached;
    cached = 0.0f;
    if (gfxHasExtension("GL_EXT_texture_filter_anisotropic")) {
        float m = 0.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &m);
        glGetError();
        if (m > 1.0f) cached = std::min(m, 4.0f);   // 4x is plenty and much cheaper on integrated GPUs
    }
    return cached;
}

GLuint createTextureRGBA(int w, int h, const unsigned char* rgba, bool repeat, bool mip) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    if (mip) glGenerateMipmap(GL_TEXTURE_2D);
    gfxTextureBytes += texAllocBytes(w, h, 4, mip);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    if (mip) {
        float an = maxAnisotropy();
        if (an > 1.0f) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, an);
    }
    return id;
}

// channels: 1 = single-channel R8 (roughness), 4 = RGBA8, or sRGB8_ALPHA8 when srgb (hardware linearises on sample)
GLuint createTextureEx(int w, int h, const unsigned char* data, int channels, bool srgb) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (channels == 1) glTexImage2D(GL_TEXTURE_2D, 0, 0x8229 /*GL_R8*/, w, h, 0, 0x1903 /*GL_RED*/, GL_UNSIGNED_BYTE, data);
    else glTexImage2D(GL_TEXTURE_2D, 0, srgb ? 0x8C43 /*GL_SRGB8_ALPHA8*/ : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    gfxTextureBytes += texAllocBytes(w, h, channels, true);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    float an = maxAnisotropy();
    if (an > 1.0f) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, an);
    return id;
}

Texture makeWhiteTexture() {
    unsigned char px[4] = {255, 255, 255, 255};
    Texture t;
    t.id = createTextureRGBA(1, 1, px, true, false);
    t.w = t.h = 1;
    return t;
}

static Texture makeTex(int size, const std::vector<unsigned char>& data) {
    Texture t;
    t.id = createTextureRGBA(size, size, data.data(), true, true);
    t.w = t.h = size;
    return t;
}

Texture makeTexBytes(int size, const std::vector<unsigned char>& data) {
    return makeTex(size, data);
}

void MatMaps::destroy() {
    if (albedo.id) glDeleteTextures(1, &albedo.id);
    if (normal.id) glDeleteTextures(1, &normal.id);
    if (rough.id) glDeleteTextures(1, &rough.id);
    gfxMaterialResidentBytes-=static_cast<long long>(residentBytes);
    *this=MatMaps();
}

Texture texGround(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = (float)x / size, fy = (float)y / size;
            float n = fbm(fx * 16, fy * 16, 16, 3, 5);
            float n2 = fbm(fx * 64, fy * 64, 64, 9, 3);
            float patch = smoothstepf(0.52f, 0.7f, fbm(fx * 4, fy * 4, 4, 21, 3));
            float r = 0.37f + n * 0.18f + n2 * 0.06f;
            float g = 0.32f + n * 0.15f + n2 * 0.05f;
            float b = 0.23f + n * 0.11f + n2 * 0.03f;
            r = lerpf(r, 0.25f, patch * 0.5f);
            g = lerpf(g, 0.27f, patch * 0.5f);
            b = lerpf(b, 0.18f, patch * 0.5f);
            float stone = hashf((unsigned)(x * 73856093 ^ y * 19349663));
            if (stone > 0.994f) { r += 0.16f; g += 0.15f; b += 0.13f; }
            if (stone < 0.008f) { r *= 0.65f; g *= 0.65f; b *= 0.65f; }
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(r,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(g,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(b,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texConcrete(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = (float)x / size, fy = (float)y / size;
            float n = fbm(fx * 32, fy * 32, 32, 5, 4);
            float stain = smoothstepf(0.55f, 0.8f, fbm(fx * 6, fy * 6, 6, 31, 4));
            float base = 0.44f + n * 0.13f - stain * 0.12f;
            float r = base * 1.02f, g = base, b = base * 0.95f;
            int seamX = x % (size / 4), seamY = y % (size / 4);
            if (seamX < 2 || seamY < 2) { r *= 0.62f; g *= 0.62f; b *= 0.62f; }
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(r,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(g,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(b,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texMetal(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = (float)x / size, fy = (float)y / size;
            float brush = vnoise(fx * 256, fy * 8, 256, 7);
            float n = fbm(fx * 16, fy * 16, 16, 11, 4);
            float rust = smoothstepf(0.58f, 0.78f, fbm(fx * 5, fy * 5, 5, 41, 4));
            float base = 0.27f + brush * 0.07f + n * 0.05f;
            float r = base + rust * 0.24f, g = base + rust * 0.10f, b = base * 0.96f;
            float scratch = hashf((unsigned)(x * 92837111 ^ y * 689287499));
            if (scratch > 0.9968f) { r += 0.22f; g += 0.22f; b += 0.22f; }
            if (scratch < 0.0025f) { r *= 0.6f; g *= 0.6f; b *= 0.6f; }
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(r,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(g,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(b,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texWood(int size) {
    std::vector<unsigned char> d(size * size * 4);
    int plankH = size / 5;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int row = y / plankH;
            float offset = hashf((unsigned)row * 991) * 37.0f;
            float fx = (float)x / size, fy = (float)y / size;
            float grain = std::sin((fx * 18.0f + offset) * 6.2831f + vnoise(fx * 8, fy * 64, 8, 51) * 5.0f);
            float n = fbm(fx * 24, fy * 24, 24, 19, 3);
            float base = 0.37f + grain * 0.035f + n * 0.09f + hashf((unsigned)row * 77) * 0.06f;
            float gap = (y % plankH);
            if (gap < 2) base *= 0.45f;
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(base * 1.35f,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(base * 0.95f,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(base * 0.6f,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texSandbag(int size) {
    std::vector<unsigned char> d(size * size * 4);
    int bagH = size / 5;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int row = y / bagH;
            float offset = hashf((unsigned)row * 313) * 40.0f;
            float fx = (float)x / size, fy = (float)y / size;
            float n = fbm((fx * size + offset) / 48.0f, (fy * size) / 48.0f, 16, 23, 4);
            float base = 0.47f + n * 0.13f;
            float v = (float)(y % bagH) / bagH;
            base *= 0.82f + 0.18f * std::sin(v * PI);
            int seam = (y % bagH);
            if (seam < 2) base *= 0.55f;
            if ((x + (int)offset) % 24 < 2) base *= 0.86f;
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(base * 1.08f,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(base * 0.98f,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(base * 0.62f,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texAsphalt(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = (float)x / size, fy = (float)y / size;
            float n = fbm(fx * 32, fy * 32, 32, 29, 4);
            float base = 0.115f + n * 0.055f;
            float grit = hashf((unsigned)(x * 83492791 ^ y * 283749283));
            if (grit > 0.972f) base += 0.12f;
            if (grit < 0.02f) base *= 0.7f;
            int i = (y * size + x) * 4;
            unsigned char v = (unsigned char)(clampf(base,0,1) * 255);
            d[i+0] = v; d[i+1] = v; d[i+2] = (unsigned char)(v * 0.97f); d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texCamo(int size) {
    std::vector<unsigned char> d(size * size * 4);
    Vec3 cols[4] = {{0.20f,0.21f,0.15f},{0.31f,0.30f,0.21f},{0.12f,0.14f,0.11f},{0.38f,0.35f,0.25f}};
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float fx = (float)x / size, fy = (float)y / size;
            float n = fbm(fx * 6, fy * 6, 6, 61, 4);
            int idx = (int)(n * 4.99f); idx = std::min(idx, 3);
            float detail = fbm(fx * 64, fy * 64, 64, 67, 2) * 0.16f;
            Vec3 c = cols[idx];
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(clampf(c.x + detail,0,1) * 255);
            d[i+1] = (unsigned char)(clampf(c.y + detail,0,1) * 255);
            d[i+2] = (unsigned char)(clampf(c.z + detail,0,1) * 255);
            d[i+3] = 255;
        }
    }
    return makeTex(size, d);
}

Texture texSoftParticle(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float dx = (x + 0.5f) / size * 2 - 1, dy = (y + 0.5f) / size * 2 - 1;
        float r = std::sqrt(dx*dx + dy*dy);
        float a = clampf(1.0f - r, 0.0f, 1.0f);
        a = a * a * (3 - 2 * a);
        a = std::pow(a, 1.35f);
        int i = (y * size + x) * 4;
        d[i+0] = 255; d[i+1] = 255; d[i+2] = 255;
        d[i+3] = (unsigned char)(a * 255);
    }
    return makeTex(size, d);
}

Texture texMuzzle(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float dx = (x + 0.5f) / size * 2 - 1, dy = (y + 0.5f) / size * 2 - 1;
        float r = std::sqrt(dx*dx + dy*dy);
        float ang = std::atan2(dy, dx);
        float spikes = std::pow(std::fabs(std::cos(ang * 2.5f)), 6.0f) * 0.85f;
        float core = clampf(1.0f - r * 1.7f, 0, 1);
        float streak = spikes * clampf(1.0f - r, 0, 1);
        float a = clampf(core * core + streak, 0, 1);
        int i = (y * size + x) * 4;
        d[i+0] = 255;
        d[i+1] = (unsigned char)(210 + 45 * core);
        d[i+2] = (unsigned char)(110 + 145 * core * core);
        d[i+3] = (unsigned char)(clampf(a,0,1) * 255);
    }
    return makeTex(size, d);
}

Texture texFlashBurst(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float dx = (x + 0.5f) / size * 2 - 1, dy = (y + 0.5f) / size * 2 - 1;
        float r = std::sqrt(dx*dx + dy*dy);
        float ang = std::atan2(dy, dx);
        float rays = 0.5f + 0.5f * std::sin(ang * 9.0f + hashf((unsigned)(ang * 1000)));
        float a = clampf(1.0f - r * (0.75f + 0.3f * rays), 0, 1);
        a = std::pow(a, 2.0f);
        int i = (y * size + x) * 4;
        d[i+0] = 255;
        d[i+1] = (unsigned char)(150 + 105 * a);
        d[i+2] = (unsigned char)(70 + 100 * a);
        d[i+3] = (unsigned char)(a * 255);
    }
    return makeTex(size, d);
}

Texture texBulletHole(int size) {
    std::vector<unsigned char> d(size * size * 4);
    float cx = size * 0.5f, cy = size * 0.5f;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float dx = x - cx, dy = y - cy;
            float r = std::sqrt(dx*dx + dy*dy) / (size * 0.5f);
            float ang = std::atan2(dy, dx);
            float crack = 0;
            for (int k = 0; k < 7; k++) {
                float aa = hashf((unsigned)(k * 131 + 7)) * 6.2831f;
                float da = std::fabs(std::atan2(std::sin(ang - aa), std::cos(ang - aa)));
                crack = std::max(crack, std::exp(-da * da * 900.0f) * (1.0f - smoothstepf(0.1f, 0.9f, r)) * 0.6f);
            }
            float core = 1.0f - smoothstepf(0.15f, 0.27f, r);                    // dark centre (about a quarter of the quad)
            float ring = (1.0f - smoothstepf(0.24f, 0.80f, r)) * 0.50f;          // soft scorch / chipped halo around it
            float a = clampf(core + ring + crack, 0, 1);
            int i = (y * size + x) * 4;
            d[i+0] = (unsigned char)(38 + 20 * crack);
            d[i+1] = (unsigned char)(30 + 15 * crack);
            d[i+2] = (unsigned char)(24 + 10 * crack);
            d[i+3] = (unsigned char)(a * 235);
        }
    }
    return makeTex(size, d);
}

Texture texVignette(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float nx = (x + 0.5f) / size * 2 - 1;
        float ny = (y + 0.5f) / size * 2 - 1;
        float r = std::sqrt(nx*nx + ny*ny);
        float a = smoothstepf(0.55f, 1.35f, r);
        int i = (y * size + x) * 4;
        unsigned char g = (unsigned char)(a * 255);
        d[i+0] = g; d[i+1] = g; d[i+2] = g;
        d[i+3] = 255;
    }
    return makeTex(size, d);
}

Texture texScope(int size) {
    std::vector<unsigned char> d(size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float nx = (x + 0.5f) / size * 2 - 1;
        float ny = (y + 0.5f) / size * 2 - 1;
        float r = std::sqrt(nx * nx + ny * ny);
        // opaque black outside the tube, clear inside the aperture, thin dark rim just inside it
        float a = smoothstepf(0.452f, 0.472f, r);
        float rim = (1.0f - smoothstepf(0.400f, 0.452f, r)) * smoothstepf(0.345f, 0.400f, r);
        a = std::max(a, rim * 0.55f);
        int i = (y * size + x) * 4;
        d[i + 0] = 0; d[i + 1] = 0; d[i + 2] = 0;
        d[i + 3] = (unsigned char)(a * 255.0f);
    }
    return makeTex(size, d);
}

// ------------------------------------------------------------------ font (GDI)

void Font::loadSdf() {
    sdfTex = 0;
    SdfAtlas atlas;
    if (!uiLoadSdfAtlas("assets/ui/font", atlas)) return;
    const GLuint id = uiUploadSdfAtlas(atlas);
    if (!id) return;
    for (const auto& e : atlas.entries) {
        const int code = std::atoi(e.name.c_str()) - FONT_FIRST;
        if (code < 0 || code >= FONT_GLYPHS) continue;
        sdf[code] = {e.x / atlas.w, e.y / atlas.h, (e.x + e.w) / atlas.w, (e.y + e.h) / atlas.h,
                     e.ox / atlas.em, e.oy / atlas.em, e.w / atlas.em, e.h / atlas.em};
    }
    sdfTex = id;
}

bool Font::create(const char* face, int pixels) {
    const int pixelHeight = pixels;
    this->pixelHeight = pixels;
    texW = 1024;
    texH = pixels > 40 ? 2048 : 1024;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = texW;
    bi.bmiHeader.biHeight = texH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) { DeleteDC(dc); ReleaseDC(nullptr, screen); return false; }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    memset(bits, 0, (size_t)texW * texH * 4);
    HFONT font = CreateFontA(-pixelHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TEXTMETRICA metrics = {};
    GetTextMetricsA(dc, &metrics);
    int penX = 2, penY = 2;
    // GDI's full line height includes leading/descenders and can exceed the
    // requested character height. Isolate cells so neighbouring glyphs cannot
    // leak above headings when the atlas is scaled with linear filtering.
    int rowH = std::max(pixelHeight + 10, (int)metrics.tmHeight + 4);
    for (int i = 0; i < FONT_GLYPHS; i++) {
        const wchar_t c = (wchar_t)(FONT_FIRST + i);       // Latin-1 code points are their own UTF-16 units
        if (c >= 127 && c < 160) continue;                 // control range
        SIZE sz = {};
        GetTextExtentPoint32W(dc, &c, 1, &sz);
        int cw = sz.cx + 4;
        if (penX + cw >= texW - 2) { penX = 2; penY += rowH + 2; }
        if (penY + rowH >= texH) break;
        RECT cell = {penX, penY, penX + cw, penY + rowH};
        ExtTextOutW(dc, penX + 1, penY + 1, ETO_CLIPPED, &cell, &c, 1, nullptr);
        glyphs[i].x = (float)penX;
        glyphs[i].y = (float)penY;
        glyphs[i].w = (float)cw;
        glyphs[i].h = (float)rowH;
        glyphs[i].advance = (float)(sz.cx + 2);
        penX += cw + 2;
    }
    SelectObject(dc, oldFont);
    DeleteObject(font);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, texW, texH, 0, GL_BGRA, GL_UNSIGNED_BYTE, bits);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    loadSdf();
    return true;
}

int fontNextCode(const std::string& s, size_t& i) {
    const unsigned char c = (unsigned char)s[i++];
    if ((c == 0xC2 || c == 0xC3) && i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80)
        return ((c & 0x1F) << 6) | ((unsigned char)s[i++] & 0x3F);
    return c;
}

float Font::measure(const std::string& text, float scale) const {
    float w = 0;
    for (size_t i = 0; i < text.size();) {
        const int c = fontNextCode(text, i);
        if (c >= FONT_FIRST && c < FONT_FIRST + FONT_GLYPHS) w += glyphs[c - FONT_FIRST].advance * scale;
    }
    return w * g_hudTextScale;
}

// ------------------------------------------------------------------ HUD

static const char* HUD_VS = R"(#version 330 core
layout(location=0) in vec2 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aColor;
layout(location=3) in float aEdge;
uniform mat4 uProj;
out vec2 vUV; out vec4 vColor; out float vEdge;
void main(){ vUV=aUV; vColor=aColor; vEdge=aEdge; gl_Position=uProj*vec4(aPos,0,1); }
)";

static const char* HUD_FS = R"(#version 330 core
in vec2 vUV; in vec4 vColor; in float vEdge;
uniform sampler2D uTex;
uniform int uUseTex;
out vec4 frag;
void main(){
  if(uUseTex==3){ float d=texture(uTex,vUV).r; float w=clamp(fwidth(d)*0.7,0.004,0.25); float a=smoothstep(0.5-vEdge-w,0.5-vEdge+w,d); if(a<0.004) discard; frag=vec4(vColor.rgb, vColor.a*a); }
  else if(uUseTex==2){ vec4 t=texture(uTex,vUV); if(t.a<0.004) discard; frag=vec4(t.rgb*vColor.rgb, t.a*vColor.a); }
  else if(uUseTex==1){ float a=texture(uTex,vUV).r; if(a<0.004) discard; frag=vec4(vColor.rgb, vColor.a*a); }
  else frag=vColor;
}
)";

bool HUD::init() {
    std::string err;
    if (!shader.compile(HUD_VS, HUD_FS, err)) { OutputDebugStringA(err.c_str()); return false; }
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(HudVertex), (void*)8);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(HudVertex), (void*)16);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(HudVertex), (void*)32);
    glBindVertexArray(0);
    whiteTex = makeWhiteTexture().id;
    currentTex = whiteTex;
    initialized = true;
    return true;
}

void HUD::begin(int w, int h) {
    width = w; height = h;
    verts.clear();
    currentTex = whiteTex;
    colorTex = sdfTex = false;
    clips.clear();
    applyClip();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader.use();
    Mat4 p = Mat4::ortho(0, (float)w, (float)h, 0, -1, 1);
    shader.setMat4("uProj", p);
    glUniform1i(shader.u("uTex"), 0);
}

void HUD::setTexture(GLuint tex) {
    if (tex == currentTex && !colorTex && !sdfTex) return;
    flush();
    currentTex = tex;
    colorTex = sdfTex = false;
}

// full-colour RGBA texture (logos); setTexture() switches back to mask mode
void HUD::setTextureRGBA(GLuint tex) {
    if (tex == currentTex && colorTex) return;
    flush();
    currentTex = tex;
    colorTex = true;
    sdfTex = false;
}

void HUD::setTextureSDF(GLuint tex) {
    if (tex == currentTex && sdfTex) return;
    flush();
    currentTex = tex;
    sdfTex = true;
    colorTex = false;
}

void HUD::rect(float x, float y, float w, float h, const Vec4& c) {
    setTexture(whiteTex);
    uint32_t b = (uint32_t)verts.size();
    verts.push_back({x, y, 0, 0, c.x, c.y, c.z, c.w});
    verts.push_back({x+w, y, 0, 0, c.x, c.y, c.z, c.w});
    verts.push_back({x+w, y+h, 0, 0, c.x, c.y, c.z, c.w});
    verts.push_back({x, y+h, 0, 0, c.x, c.y, c.z, c.w});
    (void)b;
}

void HUD::rectTex(float x, float y, float w, float h, float u0, float v0, float u1, float v1, const Vec4& c, float edge) {
    verts.push_back({x, y, u0, v0, c.x, c.y, c.z, c.w, edge});
    verts.push_back({x+w, y, u1, v0, c.x, c.y, c.z, c.w, edge});
    verts.push_back({x+w, y+h, u1, v1, c.x, c.y, c.z, c.w, edge});
    verts.push_back({x, y+h, u0, v1, c.x, c.y, c.z, c.w, edge});
}

// One pass of a string in the current font mode. edge grows SDF glyphs (outline).
static void hudGlyphRun(HUD& hud, const Font& f, float x, float y, float scale, const Vec4& color, const std::string& s, float edge) {
    const float em = f.pixelHeight * scale;
    // Unhinted SDF glyphs look thin when small: embolden by a fraction of a screen pixel below ~28 px text.
    if (f.sdfTex) edge = std::min(0.45f, edge + uiSdfEdge(0.18f * clampf((28.0f - em) / 14.0f, 0.0f, 1.0f), em / UI_SDF_FONT_EM));
    for (size_t i = 0; i < s.size();) {
        const int code = fontNextCode(s, i) - FONT_FIRST;
        if (code < 0 || code >= FONT_GLYPHS) continue;
        const Font::Glyph& g = f.glyphs[code];
        if (f.sdfTex) {
            const Font::SdfGlyph& d = f.sdf[code];
            // +scale: the GDI atlas draws its ink one atlas pixel inside the cell; keep both paths aligned.
            if (d.w > 0) hud.rectTex(x + scale + d.ox * em, y + scale + d.oy * em, d.w * em, d.h * em, d.u0, d.v0, d.u1, d.v1, color, edge);
        } else if (g.w > 0) {
            hud.rectTex(x, y, g.w * scale, g.h * scale, g.x / f.texW, 1.0f - g.y / f.texH, (g.x + g.w) / f.texW, 1.0f - (g.y + g.h) / f.texH, color);
        }
        x += g.advance * scale;
    }
}

// Applies HUD TEXT SIZE to one draw; the line keeps its vertical middle so panel padding absorbs the growth.
static void hudTextSized(const Font& f, float& y, float& scale) {
    y -= f.pixelHeight * scale * (g_hudTextScale - 1.0f) * 0.5f;
    scale *= g_hudTextScale;
}

void HUD::text(const Font& f, float x, float y, float scale, const Vec4& color, const std::string& s, bool shadow) {
    if (!f.tex) return;
    hudTextSized(f, y, scale);
    if (f.sdfTex) setTextureSDF(f.sdfTex); else setTexture(f.tex);
    if (shadow) hudGlyphRun(*this, f, x + 2.0f * scale, y + 2.0f * scale, scale, Vec4(0, 0, 0, color.w * 0.72f), s, 0);
    hudGlyphRun(*this, f, x, y, scale, color, s, 0);
}

void HUD::textOutlined(const Font& f, float x, float y, float scale, const Vec4& color, const std::string& s, float outlinePx, const Vec4& oc) {
    if (!f.tex) return;
    hudTextSized(f, y, scale);
    const Vec4 under(oc.x, oc.y, oc.z, oc.w * color.w);
    if (f.sdfTex) {
        setTextureSDF(f.sdfTex);
        hudGlyphRun(*this, f, x, y, scale, under, s, uiSdfEdge(outlinePx, f.pixelHeight * scale / UI_SDF_FONT_EM));
    } else {
        setTexture(f.tex);
        for (int ox = -1; ox <= 1; ox++) for (int oy = -1; oy <= 1; oy++)
            if (ox || oy) hudGlyphRun(*this, f, x + ox * outlinePx, y + oy * outlinePx, scale, under, s, 0);
    }
    hudGlyphRun(*this, f, x, y, scale, color, s, 0);
}

void HUD::centered(const Font& f, float cx, float y, float scale, const Vec4& color, const std::string& s, bool shadow) {
    float w = f.measure(s, scale);
    text(f, cx - w * 0.5f, y, scale, color, s, shadow);
}

void HUD::quad(const Vec2 p[4], const Vec4 c[4]) {
    setTexture(whiteTex);
    for (int k = 0; k < 4; k++) verts.push_back({p[k].x, p[k].y, 0, 0, c[k].x, c[k].y, c[k].z, c[k].w});
}

void HUD::gradientV(float x, float y, float w, float h, const Vec4& top, const Vec4& bottom) {
    const Vec2 p[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    const Vec4 c[4] = {top, top, bottom, bottom};
    quad(p, c);
}

void HUD::gradientH(float x, float y, float w, float h, const Vec4& left, const Vec4& right) {
    const Vec2 p[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    const Vec4 c[4] = {left, right, right, left};
    quad(p, c);
}

void HUD::outline(float x, float y, float w, float h, float t, const Vec4& c) {
    t = std::min(t, std::min(w, h) * 0.5f);
    if (t <= 0) return;
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y + t, t, h - 2 * t, c);
    rect(x + w - t, y + t, t, h - 2 * t, c);
}

// Annular sector with a one pixel feather on both edges (inner <= 0: a solid disc).
static void hudSector(HUD& hud, float cx, float cy, float inner, float outer, float start, float sweep, const Vec4& c) {
    sweep = clampf(sweep, -6.2831853f, 6.2831853f);
    if (outer <= 0 || c.w <= 0 || sweep == 0) return;
    const int full = std::max(16, std::min(96, (int)(outer * 0.8f) + 12));
    const int n = std::max(1, (int)std::ceil(full * std::fabs(sweep) / 6.2831853f));
    const Vec4 clear(c.x, c.y, c.z, 0);
    const float aa = std::min(1.0f, outer * 0.5f);
    auto band = [&](float r0, float r1, const Vec4& c0, const Vec4& c1) {
        for (int i = 0; i < n; i++) {
            const float a = start + sweep * i / n, b = start + sweep * (i + 1) / n;
            const float ax = std::sin(a), ay = -std::cos(a), bx = std::sin(b), by = -std::cos(b);
            const Vec2 p[4] = {{cx + ax * r1, cy + ay * r1}, {cx + bx * r1, cy + by * r1}, {cx + bx * r0, cy + by * r0}, {cx + ax * r0, cy + ay * r0}};
            const Vec4 col[4] = {c1, c1, c0, c0};
            hud.quad(p, col);
        }
    };
    const float solidOuter = outer - aa * 0.5f, solidInner = inner > 0 ? std::min(inner + aa * 0.5f, solidOuter) : 0.0f;
    band(solidInner, solidOuter, c, c);
    band(solidOuter, outer + aa * 0.5f, c, clear);
    if (inner > 0) band(std::max(0.0f, inner - aa * 0.5f), solidInner, clear, c);
}

void HUD::circle(float cx, float cy, float radius, const Vec4& c) { hudSector(*this, cx, cy, 0, radius, 0, 6.2831853f, c); }

void HUD::arc(float cx, float cy, float radius, float thickness, float start, float sweep, const Vec4& c) {
    hudSector(*this, cx, cy, std::max(0.0f, radius - thickness), radius, start, sweep, c);
}

void HUD::pushClip(float x, float y, float w, float h) {
    if (!verts.empty()) flush();
    Clip c{x, y, x + std::max(0.0f, w), y + std::max(0.0f, h)};
    if (!clips.empty()) {
        const Clip& p = clips.back();
        c.x0 = std::max(c.x0, p.x0); c.y0 = std::max(c.y0, p.y0);
        c.x1 = std::max(c.x0, std::min(c.x1, p.x1)); c.y1 = std::max(c.y0, std::min(c.y1, p.y1));
    }
    clips.push_back(c);
    applyClip();
}

void HUD::popClip() {
    if (clips.empty()) return;
    if (!verts.empty()) flush();
    clips.pop_back();
    applyClip();
}

void HUD::applyClip() {
    if (!initialized) return;                      // headless tests build vertices without a GL context
    if (clips.empty()) { glDisable(GL_SCISSOR_TEST); return; }
    const Clip& c = clips.back();
    const int x0 = (int)std::floor(c.x0), x1 = (int)std::ceil(c.x1), y0 = (int)std::floor(c.y0), y1 = (int)std::ceil(c.y1);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, height - y1, std::max(0, x1 - x0), std::max(0, y1 - y0));
}

void HUD::line(float x0, float y0, float x1, float y1, float th, const Vec4& c) {
    setTexture(whiteTex);
    float dx = x1 - x0, dy = y1 - y0;
    float len = std::sqrt(dx*dx + dy*dy);
    if (len < 0.001f) return;
    float nx = -dy / len * th * 0.5f, ny = dx / len * th * 0.5f;
    uint32_t b = (uint32_t)verts.size();
    verts.push_back({x0+nx, y0+ny, 0,0, c.x,c.y,c.z,c.w});
    verts.push_back({x1+nx, y1+ny, 0,0, c.x,c.y,c.z,c.w});
    verts.push_back({x1-nx, y1-ny, 0,0, c.x,c.y,c.z,c.w});
    verts.push_back({x0-nx, y0-ny, 0,0, c.x,c.y,c.z,c.w});
    (void)b;
}

void HUD::flush() {
    if (verts.empty()) return;
    if (userAlpha != 1.0f) {   // per quad, skip full-screen overlays (damage flash, vignette)
        const float W = (float)width, H = (float)height;
        for (size_t i = 0; i + 3 < verts.size(); i += 4) {
            float x0 = verts[i].x, x1 = verts[i].x, y0 = verts[i].y, y1 = verts[i].y;
            for (int k = 1; k < 4; k++) { x0 = std::min(x0, verts[i + k].x); x1 = std::max(x1, verts[i + k].x); y0 = std::min(y0, verts[i + k].y); y1 = std::max(y1, verts[i + k].y); }
            if (x1 - x0 >= W * 0.9f && y1 - y0 >= H * 0.9f) continue;
            for (int k = 0; k < 4; k++) verts[i + k].a *= userAlpha;
        }
    }
    std::vector<HudVertex> tris;
    tris.reserve(verts.size() / 4 * 6);
    for (size_t i = 0; i + 3 < verts.size(); i += 4) {
        tris.push_back(verts[i + 0]);
        tris.push_back(verts[i + 1]);
        tris.push_back(verts[i + 2]);
        tris.push_back(verts[i + 0]);
        tris.push_back(verts[i + 2]);
        tris.push_back(verts[i + 3]);
    }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(tris.size() * sizeof(HudVertex)), tris.data(), GL_DYNAMIC_DRAW);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, currentTex);
    shader.set1i("uUseTex", currentTex == whiteTex ? 0 : sdfTex ? 3 : colorTex ? 2 : 1);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)tris.size());
    verts.clear();
}

void HUD::end() {
    flush();
    clips.clear();
    applyClip();
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ------------------------------------------------------------------ particles

static const char* PART_VS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec4 aColor;
uniform mat4 uVP;
out vec2 vUV; out vec4 vColor;
void main(){ vUV=aUV; vColor=aColor; gl_Position=uVP*vec4(aPos,1); }
)";

static const char* PART_FS = R"(#version 330 core
in vec2 vUV; in vec4 vColor;
uniform sampler2D uTex;
out vec4 frag;
void main(){ vec4 t=texture(uTex,vUV); frag=vec4(vColor.rgb, vColor.a*t.a); }
)";

// ---- small procedural sprites (alpha only; the particle colour does the tinting)
static float fxNoise(float x, float y, unsigned seed) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    auto h = [&](int a, int b) { return hashf((unsigned)(a * 73856093) ^ (unsigned)(b * 19349663) ^ (seed * 83492791u)); };
    float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
    return lerpf(lerpf(h(ix, iy), h(ix + 1, iy), sx), lerpf(h(ix, iy + 1), h(ix + 1, iy + 1), sx), sy);
}
static float fxFbm(float x, float y, unsigned seed) {
    return fxNoise(x, y, seed) * 0.5f + fxNoise(x * 2.0f, y * 2.0f, seed + 1) * 0.3f + fxNoise(x * 4.0f, y * 4.0f, seed + 2) * 0.2f;
}

template <class F>
static GLuint fxSprite(int size, F alphaFn) {
    std::vector<unsigned char> d((size_t)size * size * 4);
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float u = (x + 0.5f) / size * 2.0f - 1.0f, v = (y + 0.5f) / size * 2.0f - 1.0f;
        float a = clampf(alphaFn(u, v), 0.0f, 1.0f);
        size_t i = ((size_t)y * size + x) * 4;
        d[i] = d[i + 1] = d[i + 2] = 255;
        d[i + 3] = (unsigned char)(a * 255.0f);
    }
    return createTextureRGBA(size, size, d.data(), false, true);
}

bool ParticleSystem::init() {
    std::string err;
    if (!shader.compile(PART_VS, PART_FS, err)) { OutputDebugStringA(err.c_str()); return false; }

    // soft billowy smoke / dust puff
    puffTex = fxSprite(64, [](float u, float v) {
        float r = std::sqrt(u * u + v * v);
        float n = fxFbm(u * 2.6f + 5.0f, v * 2.6f + 9.0f, 11);
        float e = r + (n - 0.5f) * 0.62f;
        float a = 1.0f - smoothstepf(0.32f, 1.00f, e);
        // Noise can push density onto the texture border. Fade to transparent
        // before that border so nearby smoke never reveals rectangular cards.
        return a * (1.0f - smoothstepf(0.80f, 0.98f, r));
    });
    // fireball blob: dense core, ragged edge
    fireTex = fxSprite(64, [](float u, float v) {
        float r = std::sqrt(u * u + v * v);
        float n = fxFbm(u * 3.2f + 17.0f, v * 3.2f + 3.0f, 23);
        float e = r + (n - 0.5f) * 0.55f;
        float a = 1.0f - smoothstepf(0.0f, 0.95f, e);
        return std::pow(a, 0.75f);
    });
    // shockwave ring (drawn flat on the ground)
    ringTex = fxSprite(128, [](float u, float v) {
        float r = std::sqrt(u * u + v * v);
        float ang = std::atan2(v, u);
        float d = (r - 0.80f) / 0.085f;
        float n = 0.65f + 0.35f * fxNoise(ang * 3.0f + 20.0f, 1.0f, 5);
        return std::exp(-d * d) * n + 0.10f * (1.0f - smoothstepf(0.0f, 0.80f, r)) * (r < 0.82f ? 1.0f : 0.0f);
    });
    // cross flare: hot core + horizontal / vertical rays + faint diagonals (muzzle flash)
    crossTex = fxSprite(128, [](float u, float v) {
        float r2 = u * u + v * v;
        float core = std::exp(-r2 * 26.0f);
        float rx = std::exp(-v * v * 900.0f) * std::exp(-std::fabs(u) * 2.4f);
        float ry = std::exp(-u * u * 900.0f) * std::exp(-std::fabs(v) * 2.4f);
        float du = (u + v) * 0.7071f, dv = (u - v) * 0.7071f;
        float d1 = std::exp(-dv * dv * 700.0f) * std::exp(-std::fabs(du) * 5.0f) * 0.45f;
        float d2 = std::exp(-du * du * 700.0f) * std::exp(-std::fabs(dv) * 5.0f) * 0.45f;
        float halo = std::exp(-r2 * 7.0f) * 0.14f;
        return core + rx + ry + d1 + d2 + halo;
    });
    // scorch mark: ragged dark blob
    scorchTex = fxSprite(128, [](float u, float v) {
        float r = std::sqrt(u * u + v * v);
        float n = fxFbm(u * 2.4f + 31.0f, v * 2.4f + 7.0f, 41);
        float e = r + (n - 0.5f) * 0.75f;
        float a = (1.0f - smoothstepf(0.30f, 0.95f, e)) * (0.45f + 0.55f * (1.0f - r));
        return a * 0.92f;
    });
    // material bullet-hole atlas (2x2 cells, alpha only): 0 concrete crater with radial chips, 1 metal dent (tight hole + ring), 2 wood splinter star, 3 dirt puff
    holeAtlasTex = fxSprite(256, [](float U, float V) {
        int cx = U > 0 ? 1 : 0, cy = V > 0 ? 1 : 0;
        float u = (U - (cx ? 0.5f : -0.5f)) * 2.0f, v = (V - (cy ? 0.5f : -0.5f)) * 2.0f;
        float r = std::sqrt(u * u + v * v), ang = std::atan2(v, u);
        int s = cy * 2 + cx;
        if (s == 0) {
            float n = fxNoise(ang * 3.0f + 3.0f, 1.0f, 17);
            float crater = 1.0f - smoothstepf(0.22f + n * 0.30f, 0.30f + n * 0.34f, r);
            float spokes = std::pow(std::fabs(std::sin(ang * 5.0f + n * 4.0f)), 6.0f) * (1.0f - smoothstepf(0.35f, 0.95f, r)) * 0.45f;
            float halo = (1.0f - smoothstepf(0.30f, 0.90f, r)) * 0.25f * fxFbm(u * 4.0f, v * 4.0f, 5);
            return std::max(crater, std::max(spokes, halo));
        } else if (s == 1) {
            float hole = 1.0f - smoothstepf(0.10f, 0.16f, r);
            float ring = std::exp(-std::pow((r - 0.30f) / 0.07f, 2.0f)) * 0.55;
            float smear = (1.0f - smoothstepf(0.25f, 0.8f, r)) * 0.18f;
            return std::max(hole, std::max(ring, smear));
        } else if (s == 2) {
            float n = fxNoise(ang * 4.0f + 9.0f, 2.0f, 7);
            float core = 1.0f - smoothstepf(0.10f, 0.16f, r);
            float spl = std::pow(std::fabs(std::cos(ang * 3.0f + n * 3.0f)), 10.0f) * (1.0f - smoothstepf(0.25f, 0.95f, r)) * 0.85f;
            return std::max(core, spl);
        } else {
            float n = fxFbm(u * 3.0f + 9.0f, v * 3.0f + 2.0f, 29);
            float e = r + (n - 0.5f) * 0.5f;
            return std::max((1.0f - smoothstepf(0.08f, 0.14f, r)), (1.0f - smoothstepf(0.25f, 0.85f, e)) * 0.55f);
        }
    });

    // blood splat: blob with spiky arms and a few satellite drops
    splatTex = fxSprite(128, [](float u, float v) {
        float r = std::sqrt(u * u + v * v);
        float ang = std::atan2(v, u);
        float arm = fxNoise(ang * 2.2f + 40.0f, 3.0f, 9);
        arm = arm * arm;
        float rad = 0.22f + arm * 0.55f;
        float a = 1.0f - smoothstepf(rad - 0.07f, rad, r);
        for (int k = 0; k < 9; k++) {
            float ka = hashf(k * 977 + 13) * 6.2832f, kd = 0.42f + hashf(k * 331 + 7) * 0.5f, kr = 0.025f + hashf(k * 71 + 3) * 0.06f;
            float dx = u - std::cos(ka) * kd, dy = v - std::sin(ka) * kd;
            a = std::max(a, 1.0f - smoothstepf(kr * 0.6f, kr, std::sqrt(dx * dx + dy * dy)));
        }
        return a;
    });

    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 9 * sizeof(float), (void*)(5 * sizeof(float)));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    {   // static quad index buffer: only vertices are re-uploaded per frame
        const int MAXQ = 6144;
        std::vector<uint32_t> ii((size_t)MAXQ * 6);
        for (int q = 0; q < MAXQ; q++) {
            uint32_t b = (uint32_t)q * 4, j = (uint32_t)q * 6;
            ii[j] = b; ii[j + 1] = b + 1; ii[j + 2] = b + 2;
            ii[j + 3] = b; ii[j + 4] = b + 2; ii[j + 5] = b + 3;
        }
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(ii.size() * sizeof(uint32_t)), ii.data(), GL_STATIC_DRAW);
    }
    glBindVertexArray(0);
    return true;
}

void ParticleSystem::update(float dt) {
    for (auto& p : ps) {
        if (p.life <= 0) continue;
        if (p.delay > 0) { p.delay -= dt; continue; }
        p.life -= dt;
        p.vel.y -= p.gravity * dt;
        p.vel *= (1.0f - p.drag * dt);
        p.pos += p.vel * dt;
        p.rot += p.rotVel * dt;
        if (p.gravity > 0) {
            float gy = 0.0f;
            if (p.bounce == 1 && groundFn) gy = groundFn(groundCtx, p.pos.x, p.pos.z, p.pos.y);
            if (p.pos.y < gy + 0.02f && p.vel.y < 0.0f) {
                p.pos.y = gy + 0.02f;
                p.vel.y *= -0.25f;
                p.vel.x *= 0.62f;
                p.vel.z *= 0.62f;
            }
        }
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(), [](const Particle& p){ return p.life <= 0; }), ps.end());
    if (ps.size() > 2000) ps.erase(ps.begin(), ps.begin() + (ps.size() - 2000));
}

void ParticleSystem::draw(const Mat4& vp, const Vec3& camRight, const Vec3& camUp,
                          GLuint softTex, GLuint muzzleTex, GLuint flashTex, GLuint whiteTex) {
    (void)whiteTex;
    if (ps.empty()) return;
    GLuint texs[7] = {
        softTex, muzzleTex ? muzzleTex : softTex, flashTex ? flashTex : softTex, puffTex ? puffTex : softTex,
        ringTex ? ringTex : softTex, fireTex ? fireTex : softTex, crossTex ? crossTex : softTex };

    for (auto& b : vbuf) b.clear();
    const Vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (auto& p : ps) {
        if (p.life <= 0 || p.delay > 0) continue;
        bool additive = p.additive == 1;
        float t = 1.0f - clampf(p.life / p.maxLife, 0, 1);
        float s = lerpf(p.size0, p.size1, t);
        float a = p.alpha * (1.0f - t) * (1.0f - t * 0.25f);
        if (p.texKind == 3 || p.texKind == 5) a *= clampf(t * 14.0f, 0.0f, 1.0f);   // smoke / fire billow in instead of popping
        if (p.streak <= 0.0f && s > (additive ? 1.0f : 0.25f)) {   // big soft sprites fade out when the camera is inside them (fill-rate and clarity)
            float d = length(p.pos - camPos);
            a *= smoothstepf(0.25f, 1.6f, d - s * 0.30f);
        }
        if (a < 0.004f) continue;
        Vec3 pp[4];
        float va[4] = {a, a, a, a};          // per-vertex alpha (streaks fade out toward the tail)
        if (p.streak > 0.0f) {
            float sp = length(p.vel);
            Vec3 ax = sp > 1e-3f ? p.vel / sp : camUp;
            Vec3 side = cross(ax, camPos - p.pos);
            float sl = length(side);
            side = sl > 1e-5f ? side / sl : camRight;
            float L = p.streak * (1.0f - 0.5f * t);
            Vec3 head = p.pos, tail = p.pos - ax * L;
            side = side * (s * 0.5f);
            pp[0] = tail - side; pp[1] = head - side; pp[2] = head + side; pp[3] = tail + side;
            float ta = additive ? 0.0f : 0.5f;
            va[0] = va[3] = a * ta;
        } else {
            float cr = std::cos(p.rot), sr = std::sin(p.rot);
            Vec3 r = (p.orient == 1 ? Vec3(1, 0, 0) : camRight) * s * 0.5f;
            Vec3 u = (p.orient == 1 ? Vec3(0, 0, 1) : camUp) * s * 0.5f;
            Vec3 rx = r * cr + u * sr;
            Vec3 uy = u * cr - r * sr;
            pp[0] = p.pos - rx - uy; pp[1] = p.pos + rx - uy; pp[2] = p.pos + rx + uy; pp[3] = p.pos - rx + uy;
        }
        int kind = clampInt(p.texKind, 0, 6);
        std::vector<float>& vv = vbuf[(additive ? 7 : 0) + kind];
        for (int k = 0; k < 4; k++) {
            vv.push_back(pp[k].x); vv.push_back(pp[k].y); vv.push_back(pp[k].z);
            vv.push_back(uvs[k].x); vv.push_back(uvs[k].y);
            vv.push_back(p.color.x); vv.push_back(p.color.y); vv.push_back(p.color.z); vv.push_back(va[k]);
        }
    }

    static std::vector<float> all;
    all.clear();
    size_t quadStart[14], quadCount[14];
    size_t q = 0;
    for (int i = 0; i < 14; i++) {
        quadStart[i] = q;
        size_t n = vbuf[i].size() / 36;
        if (q + n > 6144) n = 6144 - q;
        quadCount[i] = n;
        all.insert(all.end(), vbuf[i].begin(), vbuf[i].begin() + n * 36);
        q += n;
    }
    if (q == 0) return;

    shader.use();
    shader.setMat4("uVP", vp);
    shader.set1i("uTex", 0);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(all.size() * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);   // orphan
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(all.size() * sizeof(float)), all.data(), GL_DYNAMIC_DRAW);
    glActiveTexture(GL_TEXTURE0);
    for (int pass = 0; pass < 2; pass++) {
        glBlendFunc(GL_SRC_ALPHA, pass == 1 ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        for (int kind = 0; kind < 7; kind++) {
            int i = pass * 7 + kind;
            if (!quadCount[i]) continue;
            glBindTexture(GL_TEXTURE_2D, texs[kind]);
            glDrawElements(GL_TRIANGLES, (GLsizei)(quadCount[i] * 6), GL_UNSIGNED_INT, (void*)(quadStart[i] * 6 * sizeof(uint32_t))); gfxCount(quadCount[i] * 6);
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void ParticleSystem::updateDecals(float dt) {
    for (auto& d : decals) d.life -= dt;
    decals.erase(std::remove_if(decals.begin(), decals.end(), [](const Decal& d){ return d.life <= 0; }), decals.end());
    // ring buffer: total cap = decalCap (oldest first), plus per-kind sub-caps so blood / scorch cannot starve the bullet holes
    int cap[3] = {decalCap, std::max(4, decalCap / 24), std::max(8, decalCap / 5)}, cnt[3] = {0, 0, 0};
    for (auto& d : decals) cnt[clampInt(d.kind, 0, 2)]++;
    for (int k = 1; k < 3; k++) {
        int extra = cnt[k] - cap[k];
        if (extra <= 0) continue;
        decals.erase(std::remove_if(decals.begin(), decals.end(), [&](const Decal& d) {
            if (clampInt(d.kind, 0, 2) != k || extra <= 0) return false;
            extra--;
            return true;
        }), decals.end());
    }
    if ((int)decals.size() > decalCap) decals.erase(decals.begin(), decals.begin() + (decals.size() - decalCap));
}

void ParticleSystem::drawDecals(const Mat4& vp, GLuint tex) {
    if (decals.empty()) return;
    GLuint texs[4] = {tex, scorchTex ? scorchTex : tex, splatTex ? splatTex : tex, holeAtlasTex ? holeAtlasTex : tex};
    std::vector<float> bat[4];
    const Vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (auto& d : decals) {
        float a = d.alpha * clampf(d.life / d.maxLife * 3.0f, 0, 1);
        if (a < 0.004f) continue;
        Vec3 n = normalize(d.normal);
        Vec3 up = std::fabs(n.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
        Vec3 t = normalize(cross(up, n));
        Vec3 b = cross(n, t);
        float cr = std::cos(d.rot), sr = std::sin(d.rot);
        Vec3 tt = t * cr + b * sr, bb = b * cr - t * sr;
        float dist = length(d.pos - camPos);
        Vec3 c = d.pos + n * (0.010f + dist * 0.0009f + (d.kind == 0 ? 0.0f : 0.003f));   // lift grows with distance (depth precision)
        Vec3 p0 = c - tt * d.size * 0.5f - bb * d.size * 0.5f;
        Vec3 p1 = c + tt * d.size * 0.5f - bb * d.size * 0.5f;
        Vec3 p2 = c + tt * d.size * 0.5f + bb * d.size * 0.5f;
        Vec3 p3 = c - tt * d.size * 0.5f + bb * d.size * 0.5f;
        Vec3 pp[4] = {p0, p1, p2, p3};
        bool atl = d.kind == 0 && d.sub >= 0 && holeAtlasTex;
        std::vector<float>& vv = bat[atl ? 3 : clampInt(d.kind, 0, 2)];
        for (int k = 0; k < 4; k++) {
            vv.push_back(pp[k].x); vv.push_back(pp[k].y); vv.push_back(pp[k].z);
            if (atl) { vv.push_back((uvs[k].x + (d.sub & 1)) * 0.5f); vv.push_back((uvs[k].y + (d.sub >> 1)) * 0.5f); }
            else { vv.push_back(uvs[k].x); vv.push_back(uvs[k].y); }
            vv.push_back(d.color.x); vv.push_back(d.color.y); vv.push_back(d.color.z); vv.push_back(a);
        }
    }
    static std::vector<float> all;
    all.clear();
    size_t quadStart[4], quadCount[4], q = 0;
    for (int i = 0; i < 4; i++) {
        quadStart[i] = q;
        size_t n = bat[i].size() / 36;
        if (q + n > 6144) n = 6144 - q;
        quadCount[i] = n;
        all.insert(all.end(), bat[i].begin(), bat[i].begin() + n * 36);
        q += n;
    }
    if (q == 0) return;
    shader.use();
    shader.setMat4("uVP", vp);
    shader.set1i("uTex", 0);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(all.size() * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(all.size() * sizeof(float)), all.data(), GL_DYNAMIC_DRAW);
    glActiveTexture(GL_TEXTURE0);
    for (int i = 0; i < 4; i++) {
        if (!quadCount[i]) continue;
        glBindTexture(GL_TEXTURE_2D, texs[i]);
        glDrawElements(GL_TRIANGLES, (GLsizei)(quadCount[i] * 6), GL_UNSIGNED_INT, (void*)(quadStart[i] * 6 * sizeof(uint32_t))); gfxCount(quadCount[i] * 6);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// ------------------------------------------------------------------ shadow map

bool ShadowMap::create(int sz) {
    if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
    if (tex) { glDeleteTextures(1, &tex); tex = 0; }
    size = sz;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    float border[4] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return st == GL_FRAMEBUFFER_COMPLETE;
}

void ShadowMap::begin() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, size, size);
    glClear(GL_DEPTH_BUFFER_BIT);
    glCullFace(GL_FRONT);
}

void ShadowMap::end(int screenW, int screenH) const {
    glCullFace(GL_BACK);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, screenW, screenH);
}


bool loadImagePixels(const char* path, std::vector<unsigned char>& px, int& w, int& h) {
    bool ok = false;
    Gdiplus::GdiplusStartupInput si;
    ULONG_PTR tok = 0;
    if (Gdiplus::GdiplusStartup(&tok, &si, nullptr) != Gdiplus::Ok) return false;

    WCHAR wpath[512];
    if (MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, 512) <= 0) { Gdiplus::GdiplusShutdown(tok); return false; }

    {
        Gdiplus::Bitmap bmp(wpath);
        if (bmp.GetLastStatus() == Gdiplus::Ok && bmp.GetWidth() > 0) {
            w = (int)bmp.GetWidth(); h = (int)bmp.GetHeight();
            Gdiplus::Rect r(0, 0, w, h);
            Gdiplus::BitmapData bd;
            if (bmp.LockBits(&r, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bd) == Gdiplus::Ok) {
                px.assign((size_t)w * h * 4, 0);
                const unsigned char* src = (const unsigned char*)bd.Scan0;
                for (int y = 0; y < h; y++) {
                    const unsigned char* row = src + (size_t)y * bd.Stride;
                    unsigned char* dst = px.data() + (size_t)y * w * 4;
                    for (int x = 0; x < w; x++) {
                        dst[x * 4 + 0] = row[x * 4 + 2];
                        dst[x * 4 + 1] = row[x * 4 + 1];
                        dst[x * 4 + 2] = row[x * 4 + 0];
                        dst[x * 4 + 3] = row[x * 4 + 3];
                    }
                }
                bmp.UnlockBits(&bd);
                ok = true;
            }
        }
    }
    Gdiplus::GdiplusShutdown(tok);
    return ok;
}

Texture loadTextureFile(const char* path, bool repeat, bool mip) {
    Texture t;
    std::vector<unsigned char> px;
    int w = 0, h = 0;
    if (!loadImagePixels(path, px, w, h)) return t;
    t.id = createTextureRGBA(w, h, px.data(), repeat, mip);
    t.w = w;
    t.h = h;
    return t;
}

void checkGLError(const char* where) {
    GLenum e = glGetError();
    if (e != GL_NO_ERROR) {
        char buf[256];
        sprintf(buf, "GL error 0x%x at %s\n", e, where);
        OutputDebugStringA(buf);
    }
}

// ------------------------------------------------------------------ post pipeline
// Scene colour / depth, the bloom chain and the LDR upscale source are allocated ONCE at the output size. The dynamic-resolution
// governor only changes the render rect (rw x rh, a sub-viewport of those targets), so a scale step costs nothing: no FBO churn.
static GLuint makeColorTarget(int w, int h, bool hdr) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    // R11F_G11F_B10F: HDR range at half the memory bandwidth of RGBA16F (no alpha needed)
    glTexImage2D(GL_TEXTURE_2D, 0, hdr ? GL_R11F_G11F_B10F : GL_RGBA8, w, h, 0, GL_RGBA,
                 hdr ? GL_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

static GLuint makeFbo(GLuint colorTex, GLuint depthTex) {
    GLuint f = 0;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    if (depthTex) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTex, 0);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (st != GL_FRAMEBUFFER_COMPLETE) { glDeleteFramebuffers(1, &f); return 0; }
    return f;
}

bool PostPipeline::init(int width, int height) {
    std::string err;
    if (std::getenv("MW4_NOVSYNC")) {   // benchmarking aid: MW4_NOVSYNC=1 disables vsync
        typedef BOOL (WINAPI *SwapIntFn)(int);
        SwapIntFn fn = (SwapIntFn)wglGetProcAddress("wglSwapIntervalEXT");
        if (fn) fn(0);
    }
    if (!brightShader.compile(FULLSCREEN_VS, BRIGHT_FS, err)) { OutputDebugStringA(err.c_str()); return false; }
    if (!downShader.compile(FULLSCREEN_VS, BLOOM_DOWN_FS, err)) { OutputDebugStringA(err.c_str()); return false; }
    if (!upShader.compile(FULLSCREEN_VS, BLOOM_UP_FS, err)) { OutputDebugStringA(err.c_str()); return false; }
    std::string compSrc = COMPOSITE_FS;
    if (const char* cf = std::getenv("MW4_COMPFS")) { FILE* f = fopen(cf, "rb"); if (f) { std::string t; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) t.append(b, n); fclose(f); compSrc = t; } }   // shader iteration aid
    if (!compositeShader.compile(FULLSCREEN_VS, compSrc.c_str(), err)) { OutputDebugStringA(err.c_str()); return false; }
    if (!upscaleShader.compile(FULLSCREEN_VS, UPSCALE_FS, err)) { OutputDebugStringA(err.c_str()); return false; }

    float quad[] = {-1, -1, 1, -1, 1, 1, -1, 1};
    glGenVertexArrays(1, &quadVao);
    GLuint vbo = 0;
    glGenBuffers(1, &vbo);
    glBindVertexArray(quadVao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindVertexArray(0);
    glDeleteBuffers(1, &vbo);

    if (!resize(width, height)) return false;
    enabled = true;
    return true;
}

void PostPipeline::releaseTargets() {
    if (sceneColor) glDeleteTextures(1, &sceneColor);
    if (sceneDepth) glDeleteTextures(1, &sceneDepth);
    if (sceneFbo) glDeleteFramebuffers(1, &sceneFbo);
    if (ldrTex) glDeleteTextures(1, &ldrTex);
    if (ldrFbo) glDeleteFramebuffers(1, &ldrFbo);
    for (int i = 0; i < BLOOM_MAX; i++) {
        if (bloomTex[i]) glDeleteTextures(1, &bloomTex[i]);
        if (bloomFbo[i]) glDeleteFramebuffers(1, &bloomFbo[i]);
        bloomTex[i] = bloomFbo[i] = 0;
    }
    sceneColor = sceneDepth = sceneFbo = ldrTex = ldrFbo = 0;
}

// (re)allocate every target at the OUTPUT size; called on start and when the window size changes, never by the governor
bool PostPipeline::resize(int width, int height) {
    if (w == width && h == height && sceneFbo) return true;
    releaseTargets();
    w = width; h = height;
    if (rw <= 0 || rw > w) rw = w;
    if (rh <= 0 || rh > h) rh = h;

    sceneColor = makeColorTarget(w, h, true);
    glGenTextures(1, &sceneDepth);
    glBindTexture(GL_TEXTURE_2D, sceneDepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    sceneFbo = makeFbo(sceneColor, sceneDepth);
    if (!sceneFbo) return false;

    ldrTex = makeColorTarget(w, h, false);
    ldrFbo = makeFbo(ldrTex, 0);
    if (!ldrFbo) return false;

    for (int i = 0; i < BLOOM_MAX; i++) {          // dual-filter chain: level i is (w, h) >> (i + 1)
        bloomW[i] = std::max(1, w >> (i + 1));
        bloomH[i] = std::max(1, h >> (i + 1));
        bloomTex[i] = makeColorTarget(bloomW[i], bloomH[i], true);
        bloomFbo[i] = makeFbo(bloomTex[i], 0);
        if (!bloomFbo[i]) return false;
    }
    return true;
}

void PostPipeline::setRect(int renderW, int renderH) {
    rw = std::max(16, std::min(renderW, w));
    rh = std::max(16, std::min(renderH, h));
}

void PostPipeline::begin() {
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glViewport(0, 0, rw, rh);
}

static void postQuad(GLuint vao) {
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    gfxCount(6);
}

void PostPipeline::end(const Vec4& grade, const Vec3& vignetteColor, float vignetteAmt, float time, float exposure) {
    (void)vignetteColor;
    static int dbg = std::getenv("MW4_DBG") ? std::atoi(std::getenv("MW4_DBG")) : 0;
    bool doBloom = quality >= 1 && !(dbg & 2);
    const float fw = (float)w, fh = (float)h;
    int rwL[BLOOM_MAX], rhL[BLOOM_MAX];                 // bloom rect per level
    for (int i = 0; i < BLOOM_MAX; i++) { rwL[i] = std::max(1, rw >> (i + 1)); rhL[i] = std::max(1, rh >> (i + 1)); }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    if(quality==0) {
        // LOW still renders its original display-referred colors in the scene,
        // sky and weapon shaders. This target exists only for render scaling;
        // compositing it again would add a second tonemap and change LOW's look.
        // Keep the HUD at output resolution and use one plain bilinear resolve,
        // with no bloom, grading, vignette, grain, FXAA or sharpening passes.
        const int ow=outW>0?outW:w,oh=outH>0?outH:h;
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glViewport(0,0,ow,oh);
        upscaleShader.use();
        glBindTexture(GL_TEXTURE_2D,sceneColor);
        upscaleShader.set1i("uTex",0);
        upscaleShader.set2f("uScale",(float)rw/fw,(float)rh/fh);
        upscaleShader.set2f("uTexel",1.f/fw,1.f/fh);
        upscaleShader.set2f("uMax",(rw-.5f)/fw,(rh-.5f)/fh);
        upscaleShader.set1f("uSharp",0.f);
        postQuad(quadVao);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);
        return;
    }
    const int first = quality >= 2 ? 0 : 1;            // MEDIUM starts the chain at quarter res (cheaper, same look as the old 1/4-res blur)
    if (doBloom) {
        const int levels = quality >= 2 ? BLOOM_MAX : first + 3;   // chain = levels [first, levels): 5 levels on HIGH / ULTRA, 3 on MEDIUM

        // prefilter + 4-tap box downsample: scene (rw x rh sub-rect) -> first level, soft-knee threshold
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[first]);
        glViewport(0, 0, rwL[first], rhL[first]);
        brightShader.use();
        glBindTexture(GL_TEXTURE_2D, sceneColor);
        brightShader.set1i("uScene", 0);
        brightShader.set2f("uSrcScale", (float)rw / fw, (float)rh / fh);
        brightShader.set2f("uSrcTexel", 1.0f / fw, 1.0f / fh);
        brightShader.set1f("uTap", first == 0 ? 0.5f : 1.0f);
        brightShader.set1f("uThreshold", quality >= 2 ? 1.20f : 1.40f);
        brightShader.set1f("uKnee", 0.50f);
        postQuad(quadVao);

        // dual-filter downsample chain
        downShader.use();
        downShader.set1i("uTex", 0);
        for (int i = first + 1; i < levels; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[i]);
            glViewport(0, 0, rwL[i], rhL[i]);
            glBindTexture(GL_TEXTURE_2D, bloomTex[i - 1]);
            float tw = (float)bloomW[i - 1], th = (float)bloomH[i - 1];
            downShader.set2f("uSrcScale", rwL[i - 1] / tw, rhL[i - 1] / th);
            downShader.set2f("uSrcTexel", 1.0f / tw, 1.0f / th);
            downShader.set2f("uSrcMax", (rwL[i - 1] - 0.5f) / tw, (rhL[i - 1] - 0.5f) / th);
            postQuad(quadVao);
        }

        // upsample: each level adds the blurrier one above it (tent filter, additive)
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        upShader.use();
        upShader.set1i("uTex", 0);
        for (int i = levels - 2; i >= first; i--) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[i]);
            glViewport(0, 0, rwL[i], rhL[i]);
            glBindTexture(GL_TEXTURE_2D, bloomTex[i + 1]);
            float tw = (float)bloomW[i + 1], th = (float)bloomH[i + 1];
            upShader.set2f("uSrcScale", rwL[i + 1] / tw, rhL[i + 1] / th);
            upShader.set2f("uSrcTexel", 1.0f / tw, 1.0f / th);
            upShader.set2f("uSrcMax", (rwL[i + 1] - 0.5f) / tw, (rhL[i + 1] - 0.5f) / th);
            upShader.set1f("uWeight", i == first ? bloomUpW0 : bloomUpW);
            postQuad(quadVao);
        }
        glDisable(GL_BLEND);
    }

    // composite (ACES + grade + FXAA + dither): to the screen, or to the render-res LDR target when the image is upscaled afterwards
    const int ow = outW > 0 ? outW : w, oh = outH > 0 ? outH : h;
    const bool upscale = upscaleOn && (rw < ow - 2 || rh < oh - 2 || sharpenNative);
    if (upscale) { glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo); glViewport(0, 0, rw, rh); }
    else { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, ow, oh); }
    compositeShader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneColor);
    compositeShader.set1i("uScene", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTex[first]);
    compositeShader.set1i("uBloom", 1);
    compositeShader.set1f("uBloomAmount", doBloom ? bloomAmt : 0.0f);
    compositeShader.set1f("uExposure", exposure);
    compositeShader.set1f("uTime", time);
    compositeShader.set1f("uVignette", vignetteAmt);
    compositeShader.set1f("uGrain", grain);
    compositeShader.set1f("uSat", 1.14f * grade.w);   // grade.w = saturation weight (1 = normal; the low-health effect lowers it)
    compositeShader.set1f("uContrast", 0.30f);
    compositeShader.set1f("uFxaa", (quality >= 1 && !(dbg & 1)) ? 1.0f : 0.0f);
    compositeShader.set3f("uGradeTint", Vec3(grade.x, grade.y, grade.z));
    compositeShader.set2f("uTexel", 1.0f / (float)rw, 1.0f / (float)rh);          // one scene texel in render-rect uv units
    compositeShader.set2f("uSceneScale", (float)rw / fw, (float)rh / fh);
    compositeShader.set2f("uSceneMax", (rw - 0.5f) / fw, (rh - 0.5f) / fh);
    compositeShader.set2f("uBloomScale", rwL[first] / (float)bloomW[first], rhL[first] / (float)bloomH[first]);
    compositeShader.set1f("uSharp", upscale ? 0.0f : ((rw < ow - 2 || rh < oh - 2) ? sharpen : (sharpenNative ? sharpen * 0.5f : 0.0f)));   // upscaled / ULTRA output is sharpened inside the composite
    postQuad(quadVao);

    if (upscale) {      // edge-adaptive upscale: bilinear + contrast-adaptive sharpening (FSR1-style, one cheap pass)
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, ow, oh);
        upscaleShader.use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ldrTex);
        upscaleShader.set1i("uTex", 0);
        upscaleShader.set2f("uScale", (float)rw / fw, (float)rh / fh);
        upscaleShader.set2f("uTexel", 1.0f / fw, 1.0f / fh);
        upscaleShader.set2f("uMax", (rw - 0.5f) / fw, (rh - 0.5f) / fh);
        upscaleShader.set1f("uSharp", sharpen);
        postQuad(quadVao);
    }
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
}

void PostPipeline::destroy() {
    releaseTargets();
    if (quadVao) glDeleteVertexArrays(1, &quadVao);
    brightShader.destroy();
    downShader.destroy();
    upShader.destroy();
    compositeShader.destroy();
    upscaleShader.destroy();
    quadVao = 0;
    enabled = false;
}
