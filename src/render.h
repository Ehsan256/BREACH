#pragma once
/*
 * ===== MeshBuilder rounded-primitive API (smooth vertex normals, outward CCW winding) =====
 *  All positions are in the mesh's local space; color is a per-vertex tint (multiplies material).
 *  uvWorld = world units per texture repeat (like addBox).  segs = segments around the circumference.
 *
 *  addSphere(center, radii [Vec3 ellipsoid radii], color, segs=16, rings=10)
 *      Ellipsoid; pass Vec3(r,r,r) for a ball.
 *  addCapsule(base, top, radius, segs, color)
 *      Cylinder from base to top with hemispherical caps centred ON base and top (total length = |top-base|+2r).
 *      Any axis direction.
 *  addRoundedBox(center, size [full extents], radius, color, segs=4, uvWorld=2)
 *      Box with filleted edges/corners (radius is clamped to half the smallest extent). segs = facets per 90deg edge.
 *  addLathe(profile, segs, color, origin=(0,0,0), capEnds=true, uvWorld=2)
 *      Surface of revolution about the +Y axis. profile = vector<Vec2>(radius, y), ordered BOTTOM -> TOP
 *      (outside surface on the +radius side). Sharp corners (> ~48deg) get hard edges automatically, gentler
 *      bends are smoothed; repeat a point to force a crisp edge. capEnds adds flat discs when the first/last
 *      radius > 0. Example barrel: {{0.0,0},{0.18,0},{0.2,0.02},{0.2,0.5},{0.14,0.52},{0.14,0.6}}.
 *  addCylinderSmooth(base, radius, height, seg, color, uvWorld=2)
 *      Upright (+Y) cylinder with smooth side normals and flat caps. addCylinder/addCylinderMat now do the same.
 *  Existing addBox/addBoxMat/addQuad/addPlaneXZ unchanged.
 * ===========================================================================================
 */
#include "gl_loader.h"
#include "math.h"
#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>
#include <string_view>
#include <cstdlib>
#include <array>
#include <memory>
#include <cstring>
#include <cstdint>

struct Shader {
    struct UniformValue {int kind=0;uint64_t epoch=0;std::array<unsigned char,16> bytes{};};
    struct UniformState {GLuint program=0;uint64_t epoch=1;std::unordered_map<GLint,UniformValue> values;};
    // Aliases of one GL program must share its actual uniform state.
    std::shared_ptr<UniformState> uniformValues;
    GLuint prog = 0;
    std::unordered_map<std::string, GLint> cache;
    // Own names in each hash bucket: copies/moves remain safe, including the
    // temporary scene-program swap used by physical third-person weapons.
    std::unordered_map<size_t,std::vector<std::pair<std::string,GLint>>> uniformLocations;
    bool compile(const char* vsSrc, const char* fsSrc, std::string& err);
    void use() const { glUseProgram(prog); }
    GLint location(const char* name) {
        static const bool oldLookup=std::getenv("MW4_OLDUNIFORMLOOKUP")!=nullptr;
        if(!oldLookup) {
            const size_t hash=std::hash<std::string_view>{}(std::string_view(name));
            auto found=uniformLocations.find(hash);
            if(found!=uniformLocations.end())for(const auto& item:found->second)if(item.first==name)return item.second;
            const GLint location=glGetUniformLocation(prog,name);
            uniformLocations[hash].emplace_back(name,location);
            return location;
        }
        auto it = cache.find(name);
        if (it != cache.end()) return it->second;
        GLint l = glGetUniformLocation(prog, name);
        cache[name] = l;
        return l;
    }
    GLint u(const char* name) {
        // Public location access may precede a raw array write. Invalidate all
        // cached scalars, including locations covered by that array's tail.
        if(uniformValues)++uniformValues->epoch;
        return location(name);
    }
    bool writeUniform(GLint loc,int kind,const void* bytes,size_t size) {
        if(loc==-1)return false;
        if(!uniformValues||uniformValues->program!=prog)return true;
        auto& value=uniformValues->values[loc];
        if(value.epoch==uniformValues->epoch&&value.kind==kind&&!std::memcmp(value.bytes.data(),bytes,size))return false;
        value.epoch=uniformValues->epoch;value.kind=kind;std::memcpy(value.bytes.data(),bytes,size);return true;
    }
    void set1i(const char* n,int v){GLint l=location(n);if(writeUniform(l,1,&v,sizeof v))glUniform1i(l,v);}
    void set1f(const char* n,float v){GLint l=location(n);if(writeUniform(l,2,&v,sizeof v))glUniform1f(l,v);}
    void set2f(const char* n,float a,float b){float v[]={a,b};GLint l=location(n);if(writeUniform(l,3,v,sizeof v))glUniform2f(l,a,b);}
    void set3f(const char* n,float a,float b,float c){float v[]={a,b,c};GLint l=location(n);if(writeUniform(l,4,v,sizeof v))glUniform3f(l,a,b,c);}
    void set3f(const char* n,const Vec3& v){set3f(n,v.x,v.y,v.z);}
    void set4f(const char* n,float a,float b,float c,float d){float v[]={a,b,c,d};GLint l=location(n);if(writeUniform(l,5,v,sizeof v))glUniform4f(l,a,b,c,d);}
    void setMat4(const char* n,const Mat4& m){GLint l=location(n);if(l!=-1)glUniformMatrix4fv(l,1,GL_FALSE,m.m);}
    void destroy();
};

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
    Vec3 color;
    Vec4 tangent = {0,0,0,0};
    float bakedAO = 1.0f;
};
static_assert(sizeof(Vertex)==64,"Keep the expanded vertex layout explicit");
void buildMeshTangents(std::vector<Vertex>& vertices,const std::vector<uint32_t>& indices);

struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    int indexCount = 0;
    void upload(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx);
    void draw() const;
    void destroy();
};

struct MeshBuilder {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                 const Vec3& n, const Vec2& uv0, const Vec2& uv1, const Vec2& uv2,
                 const Vec2& uv3, const Vec3& color);
    void addBox(const Vec3& center, const Vec3& size, const Vec3& color, float uvWorld = 2.0f);
    void addBoxMat(const Mat4& m, const Vec3& size, const Vec3& color, float uvWorld = 2.0f);
    // addCylinder / addCylinderMat now produce SMOOTH side normals + flat caps (seg is raised to >= 14).
    void addCylinder(const Vec3& base, float radius, float height, int seg, const Vec3& color, float uvWorld = 2.0f);
    void addCylinderMat(const Mat4& m, float radius, float height, int seg, const Vec3& color, float uvWorld = 2.0f);
    void addPlaneXZ(const Vec3& center, float sx, float sz, const Vec3& color, float uvWorld = 4.0f, float y = 0.0f);

    // ---- rounded / smooth primitives (all emit smooth normals, outward CCW) ----
    void addSphere(const Vec3& center, const Vec3& radii, const Vec3& color, int segs = 16, int rings = 10);
    void addCapsule(const Vec3& base, const Vec3& top, float radius, int segs, const Vec3& color);
    void addRoundedBox(const Vec3& center, const Vec3& size, float radius, const Vec3& color, int segs = 4, float uvWorld = 2.0f);
    void addLathe(const std::vector<Vec2>& profile, int segs, const Vec3& color,
                  const Vec3& origin = Vec3(0, 0, 0), bool capEnds = true, float uvWorld = 2.0f);
    void addCylinderSmooth(const Vec3& base, float radius, float height, int seg, const Vec3& color, float uvWorld = 2.0f);
    // internal helpers
    void addGrid(const std::vector<Vertex>& g, int rows, int cols);
    void addDisc(const Vec3& center, const Vec3& n, const Vec3& ex, const Vec3& ez, float radius, int segs,
                 const Vec3& color, float uvWorld);
    void revolveRun(const Vec3& origin, const Vec3& ex, const Vec3& ey, const Vec3& ez,
                    const std::vector<Vec2>& pts, const std::vector<Vec2>& nrm, int segs, const Vec3& color, float uvWorld);
    Mesh build() const;
};

struct Texture {
    GLuint id = 0;
    int w = 0, h = 0;
};

GLuint createTextureRGBA(int w, int h, const unsigned char* rgba, bool repeat = true, bool mip = true);
GLuint createTextureEx(int w, int h, const unsigned char* data, int channels, bool srgb);   // PBR maps: R8 or sRGB RGBA8, mipmapped + anisotropic

// graphics overhaul (Phase 0): upload / compile accounting (see gl_loader.h glLogEnvironment note)
extern long long gfxTextureBytes;
extern long long gfxMeshBytes;
extern double gfxShaderCompileMs;
Texture makeWhiteTexture();
Texture makeTexBytes(int size, const std::vector<unsigned char>& data);
bool loadImagePixels(const char* path, std::vector<unsigned char>& px, int& w, int& h);   // decoded RGBA8, top row first
Texture loadTextureFile(const char* path, bool repeat = false, bool mip = true);

// ---- material map set (albedo + normal + roughness/AO) ----
struct MatMaps {
    Texture albedo, normal, rough;
    // Physical materials store AO/roughness/metallic in rough.rgb. Legacy sets keep rough.r.
    bool physical=false,normalRG=false;
    size_t residentBytes=0;
    void destroy();
};
MatMaps genMaterialMaps(int kind, int size);
Texture genCamoTexture(int size);
Texture genGunMaps(int kind, int size, Texture* normalOut);   // handgun materials: 0 nitride/parkerised, 1 brushed steel, 2 stippled polymer, 3 checkered, 4 anodised alu, 5 blued steel, 6 wood, 7 katana blade

// ---- procedural texture generators ----
Texture texGround(int size = 512);
Texture texConcrete(int size = 512);
Texture texMetal(int size = 512);
Texture texWood(int size = 256);
Texture texSandbag(int size = 256);
Texture texAsphalt(int size = 256);
Texture texCamo(int size = 256);
Texture texSoftParticle(int size = 64);
Texture texMuzzle(int size = 128);
Texture texFlashBurst(int size = 128);
Texture texBulletHole(int size = 64);
Texture texVignette(int size = 256);
Texture texScope(int size = 512);   // RGBA: black outside, clear circular aperture, soft rim

// ---- font via GDI (+ optional signed distance field atlas, see tools/bake-ui.ps1) ----
// Text bytes are read as UTF-8 (Latin-1 range), a lone high byte as Latin-1. Metrics always come from GDI, so layout
// is identical with or without the SDF atlas; the atlas only changes how glyphs are drawn (sharp at every size, outline).
constexpr int FONT_FIRST = 32, FONT_GLYPHS = 224;       // code points 32..255
struct Font {
    GLuint tex = 0;
    int texW = 0, texH = 0, pixelHeight = 0;
    struct Glyph { float x, y, w, h, advance; };
    Glyph glyphs[FONT_GLYPHS] = {};                      // indexed by code point - FONT_FIRST
    struct SdfGlyph { float u0, v0, u1, v1, ox, oy, w, h; };   // offsets / size in em (multiples of pixelHeight)
    GLuint sdfTex = 0;                                   // 0: atlas missing, the GDI bitmap is drawn instead
    SdfGlyph sdf[FONT_GLYPHS] = {};
    bool create(const char* face, int pixelHeight);
    void loadSdf();
    float measure(const std::string& text, float scale) const;
};
int fontNextCode(const std::string& s, size_t& i);       // next code point of s (advances i)
// Player's HUD TEXT SIZE (0.8..1.4). Set by Game::render around the gameplay HUD only. Font::measure and HUD text both
// apply it (about the line's middle), so right aligned, centred and width fitted text follow without extra code.
inline float g_hudTextScale = 1.0f;

// ---- HUD ----
// edge: SDF quads only, how far (in distance field units, 0..0.45) the glyph / icon is grown, for outlines.
struct HudVertex { float x, y, u, v, r, g, b, a, edge = 0; };

struct HUD {
    Shader shader;
    GLuint vao = 0, vbo = 0;
    GLuint whiteTex = 0, fontTex = 0;
    int width = 1, height = 1;
    std::vector<HudVertex> verts;                        // 4 per quad
    GLuint currentTex = 0;
    bool initialized = false;

    bool init();
    void begin(int w, int h);
    bool colorTex = false, sdfTex = false;
    float userAlpha = 1.0f;   // HUD opacity, applied in flush() (HUD scale is part of the layout: hud_layout.h g_hudScale)
    void setTexture(GLuint tex);                         // coverage mask
    void setTextureRGBA(GLuint tex);                     // full colour
    void setTextureSDF(GLuint tex);                      // signed distance field (fonts, icons)
    void rect(float x, float y, float w, float h, const Vec4& color);
    void rectTex(float x, float y, float w, float h, float u0, float v0, float u1, float v1, const Vec4& color, float edge = 0);
    void text(const Font& f, float x, float y, float scale, const Vec4& color, const std::string& s, bool shadow = true);
    void centered(const Font& f, float cx, float y, float scale, const Vec4& color, const std::string& s, bool shadow = true);
    // Text with an outline of outlinePx screen pixels (readable over any background).
    void textOutlined(const Font& f, float x, float y, float scale, const Vec4& color, const std::string& s,
                      float outlinePx, const Vec4& outline);
    void line(float x0, float y0, float x1, float y1, float thickness, const Vec4& color);
    // ---- primitives. Angles are radians, 0 = up, clockwise. ----
    void quad(const Vec2 p[4], const Vec4 c[4]);         // any convex quad, per corner colour, corners clockwise
    void gradientV(float x, float y, float w, float h, const Vec4& top, const Vec4& bottom);
    void gradientH(float x, float y, float w, float h, const Vec4& left, const Vec4& right);
    void outline(float x, float y, float w, float h, float thickness, const Vec4& color);   // drawn inside the rect
    void circle(float cx, float cy, float radius, const Vec4& color);
    void arc(float cx, float cy, float radius, float thickness, float start, float sweep, const Vec4& color);   // radius = outer edge
    void ring(float cx, float cy, float radius, float thickness, const Vec4& color) { arc(cx, cy, radius, thickness, 0, 6.2831853f, color); }
    // Nested clip rectangles in screen pixels (each intersects its parent). begin() / end() reset the stack.
    struct Clip { float x0, y0, x1, y1; };
    std::vector<Clip> clips;
    void pushClip(float x, float y, float w, float h);
    void popClip();
    void applyClip();
    void flush();
    void end();
};

// ---- particles ----
struct Particle {
    Vec3 pos, vel;
    Vec3 color;
    float life = 0, maxLife = 1;
    float size0 = 0.1f, size1 = 0.1f;
    float alpha = 1.0f;
    float gravity = 0.0f, drag = 0.0f;
    float rot = 0.0f, rotVel = 0.0f;
    int additive = 1;
    // sprite shape (alpha only; colour comes from `color`): 0 soft, 1 star flare, 2 flash burst, 3 smoke puff, 4 ring, 5 fire blob, 6 cross flare
    int texKind = 0;
    float delay = 0.0f;   // seconds before the particle starts (staggered explosions); not drawn / not simulated while > 0
    float streak = 0.0f;  // > 0: stretched sprite along its velocity, head at pos, this long (sparks, splinters, flame tongues)
    int orient = 0;       // 0 camera-facing, 1 flat on the XZ plane (shock ring)
    int bounce = 0;       // 1: collide with the real ground height (debris, chips, casings-like bits) instead of y = 0
    bool alive() const { return life > 0.0f; }
};

struct Decal {
    Vec3 pos, normal;
    float size = 0.15f;
    float rot = 0.0f;
    float life = 25.0f, maxLife = 25.0f;
    Vec3 color = {0.05f, 0.045f, 0.04f};
    int kind = 0;         // 0 bullet hole, 1 scorch, 2 blood splat
    int sub = -1;         // kind 0 only: material look from the hole atlas (0 concrete chips, 1 metal dent, 2 wood splinters, 3 dirt puff); -1 = the generic hole texture
    float alpha = 1.0f;
};

struct ParticleSystem {
    std::vector<Particle> ps;
    std::vector<Decal> decals;
    GLuint vao = 0, vbo = 0, ebo = 0;
    Shader shader;
    GLuint holeAtlasTex = 0;                                         // 2x2 material bullet-hole atlas (init)
    int decalCap = 256;                                              // decal ring size (oldest dropped first); set per quality preset by the game
    GLuint puffTex = 0, ringTex = 0, fireTex = 0, crossTex = 0, scorchTex = 0, splatTex = 0;   // own procedural sprites (init)
    Vec3 camPos;                                                    // set before draw(): near-fade for big smoke sprites
    float (*groundFn)(void* ctx, float x, float z, float y) = nullptr;   // real ground height for bounce==1 particles
    void* groundCtx = nullptr;
    std::vector<float> vbuf[14];                                    // per (blend, sprite kind) scratch batches
    bool init();
    void update(float dt);
    void updateDecals(float dt);
    void draw(const Mat4& viewProj, const Vec3& camRight, const Vec3& camUp,
              GLuint softTex, GLuint muzzleTex, GLuint flashTex, GLuint whiteTex);
    void drawDecals(const Mat4& viewProj, GLuint tex);
    void clear() { ps.clear(); decals.clear(); }
};

// ---- shadow map ----
struct ShadowMap {
    GLuint fbo = 0, tex = 0;
    int size = 0;
    bool create(int sz);
    void begin() const;
    void end(int screenW, int screenH) const;
};

// ---- post-processing (scene FBO -> bloom -> composite to screen) ----
struct PostPipeline {
    static const int BLOOM_MAX = 5;     // dual-filter bloom chain: level i is the output size >> (i + 1)
    GLuint sceneFbo = 0, sceneColor = 0, sceneDepth = 0;
    GLuint ldrFbo = 0, ldrTex = 0;      // render-resolution tonemapped image (source of the upscale pass)
    GLuint bloomFbo[BLOOM_MAX] = {0}, bloomTex[BLOOM_MAX] = {0};
    int bloomW[BLOOM_MAX] = {0}, bloomH[BLOOM_MAX] = {0};
    GLuint quadVao = 0;
    int w = 0, h = 0;                   // allocated size of every target = window (output) size; only resize() changes it
    int rw = 0, rh = 0;                 // render rect used this frame (window size x render scale): a sub-viewport, set per frame with setRect()
    int outW = 0, outH = 0;             // window size the composite / upscale is drawn at
    Shader brightShader, downShader, upShader, compositeShader, upscaleShader;
    bool enabled = false;
    int quality = 2;   // 0 low, 1 medium, 2 high, 3 ultra
    float bloomAmt = 0.6f;
    float bloomUpW = 0.60f, bloomUpW0 = 0.60f;   // weight of each blurrier bloom level added back (tuned against the old 9-tap gaussian look)
    float grain = 0.0f;                 // film grain amplitude (0..~0.02)
    bool upscaleOn = false;             // separate bilinear + CAS upscale pass at output size (one extra full-screen pass, ~1 ms at 1080p on a UHD iGPU: off, the composite sharpens in place)
    bool sharpenNative = false;         // ULTRA: run the CAS pass even at native resolution
    float sharpen = 0.45f;              // sharpening strength (composite / upscale pass); applied when the image is upscaled and, halved, on ULTRA
    bool init(int width, int height);
    bool resize(int width, int height); // (re)allocate all targets at the output size; no-op when unchanged
    void setRect(int renderW, int renderH);
    void releaseTargets();
    void begin();
    void end(const Vec4& grade, const Vec3& vignetteColor, float vignetteAmt, float time, float exposure);
    void destroy();
};

void checkGLError(const char* where);
