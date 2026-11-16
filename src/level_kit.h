#pragma once
// Level construction kit: smooth primitives (lathe, ellipsoid, rounded box, torus, tube),
// structural helpers (walls with openings, stairs, catwalks) and a library of rounded props.
// Used by buildLevelStreet / buildLevelDock / buildLevelDesert.
#include "game.h"
#include "mapdef.h"
#include <vector>

struct LP {                 // lathe profile point
    float r, y;
    bool hard;              // hard crease at this point (no normal smoothing across it)
    float shade;            // multiplies the lathe color at this point
    LP(float r_, float y_, bool h = false, float s = 1.0f) : r(r_), y(y_), hard(h), shade(s) {}
};

// every flight built through LevelKit::stairs, in build order; cleared by each new LevelKit (stair_test.cpp reads it)
struct StairRec { Vec3 foot; int dir; float width, rise, run, landing, landingBottom; int steps; float tread; };
extern std::vector<StairRec> g_stairRecs;

// spatial chunks of the level meshes (level_bake.cpp): one Mesh per (material, 28 m cell) with bounds, frustum-culled by the renderer.
// Filled by LevelKit::finish; empty when a map builds its meshes another way (the renderer then falls back to Game::levelMeshes).
struct LevelChunk { Mesh m; Vec3 mn, mx; int mat = 0; };
extern std::vector<LevelChunk> g_levelChunks;
extern double g_bakeAoMs, g_bakeChunkMs; extern size_t g_bakeAoVertsBefore, g_bakeAoVertsAfter;
extern std::function<void(const MeshBuilder*,int)> g_buildBallisticHook;
void levelChunksClear();
void levelBakeAO(MeshBuilder* mb, const std::vector<AABB>& cols);
void levelBuildChunks(MeshBuilder* mb);

struct Opening { float a, b, y0, y1; };   // along-wall interval + vertical range

struct LevelKit {
    MeshBuilder mb[MAT_COUNT];
    // Original nature triangles remain available to ballistics and the render fallback.
    MeshBuilder naturePhysics;
    MeshBuilder retainedStaticPhysics;
    MeshBuilder* meshOverride=nullptr;
    std::vector<AABB>& col;
    std::vector<Lamp>& lamps;
    std::vector<Ramp>& ramps;
    unsigned rngState = 0x1234567u;
    int tagMat = -1;          // material stamped on colliders added through colYaw / colYawChunks
    bool desertPalette=false;
    int visualMaterial(int mat) const {
        if(!desertPalette)return mat;
        return mat==MAT_GROUND?MAT_DESERT_SAND:mat==MAT_ASPHALT?MAT_DRY_SOIL:mat==MAT_CONCRETE?MAT_STUCCO:
            mat==MAT_METAL?MAT_PAINTED_METAL:mat==MAT_WOOD?MAT_WOOD_PLANKS:mat==MAT_SAND?MAT_CANVAS:mat;
    }
    MeshBuilder& mesh(int mat) { return meshOverride?*meshOverride:mb[visualMaterial(mat)]; }

    LevelKit(std::vector<AABB>& c, std::vector<Lamp>& l, std::vector<Ramp>& r) : col(c), lamps(l), ramps(r) { surfZonesReset(); g_stairRecs.clear(); }

    float rnd();
    float rr(float a, float b) { return a + (b - a) * rnd(); }
    void finish(Mesh* out);                           // build all MAT_COUNT meshes

    // ---------- colliders
    void addCol(const Vec3& mn, const Vec3& mx) { col.push_back({mn, mx}); }
    void colBox(const Vec3& c, const Vec3& s) { col.push_back({c - s * 0.5f, c + s * 0.5f}); }
    void colYaw(const Vec3& c, const Vec3& s, float yaw);      // AABB of a yawed box
    void colYawChunks(const Vec3& c, const Vec3& s, float yaw, int chunks = 4, int axis = 2);   // hug a yawed box with several AABBs

    // ---------- basic primitives (world space)
    void box(int mat, Vec3 c, Vec3 s, Vec3 color, bool collide = true, float uv = 2.4f);
    void boxM(int mat, const Mat4& m, Vec3 s, Vec3 color, float uv = 2.4f);      // visual only
    void plane(int mat, Vec3 c, float sx, float sz, Vec3 color, float uv, float y);
    void cyl(int mat, Vec3 base, float r, float h, Vec3 color, bool collide = true, int seg = 18, float uv = 2.0f);
    void cylM(int mat, const Mat4& m, float r, float h, Vec3 color, int seg = 16, float uv = 2.0f, bool caps = true);

    // ---------- smooth primitives (local space transformed by m)
    void lathe(int mat, const Mat4& m, const std::vector<LP>& prof, int segs, Vec3 color, float uv = 2.0f);
    void ellipsoid(int mat, const Mat4& m, Vec3 radii, Vec3 color, int segs, int rings, float noise, unsigned seed, float uv = 2.0f);
    void rbox(int mat, const Mat4& m, Vec3 size, float rad, Vec3 color, int segs = 2, float uv = 2.0f);
    void torus(int mat, const Mat4& m, float R, float r, Vec3 color, int segs = 18, int sides = 8, float uv = 1.0f);
    void tube(int mat, Vec3 a, Vec3 b, float r, Vec3 color, bool collide = false, int seg = 10, bool caps = true);
    // vault: half-cylinder shell extruded along local X (width), spanning z in [-len/2,len/2]; apex at y=rise
    void vault(int mat, const Mat4& m, float halfSpan, float rise, float len, Vec3 color, int segs = 14, float uv = 2.0f);
    void loft(int mat, const std::vector<Vec3>& pts, const std::vector<float>& radii, int sides, Vec3 color, bool collideBox = false, float uv = 2.0f);
    void corrugated(int mat, Vec3 origin, Vec3 uDir, Vec3 upDir, Vec3 outN, float width, float height,
                    float pitch, float depth, Vec3 color, float uv = 2.0f);
    // prism: convex CCW profile (x across, y up) extruded along local z in [-len/2, len/2]
    void prism(int mat, const Mat4& m, const std::vector<Vec2>& prof, float len, Vec3 color, float uv = 2.0f, float smoothCos = 0.7f);
    void wedge(int mat, Vec3 c, Vec3 size, int dirAxis /*0:+x 1:-x 2:+z 3:-z rises towards*/, Vec3 color, float uv = 2.4f);

    // walkable ramp: draws the wedge mesh AND registers a collision Ramp (pos.y = low edge, size.x/z footprint)
    void ramp(int mat, Vec3 pos, Vec3 size, int dir, float rise, Vec3 color);

    // ---------- structure
    void wall(int mat, bool alongX, float fixed, float from, float to, float thick, float y0, float y1,
              Vec3 color, const std::vector<Opening>& ops, float uv = 2.4f, bool trim = true, Vec3 trimColor = Vec3(0.5f));
    // dir: 0:+x 1:-x 2:+z 3:-z (direction of ascent). foot = (x, baseY, z) at the START of the lowest step.
    // landing: top landing depth (slab flush with the upper floor, rails continue across it with returns); 0 = bare flight.
    // landingBottom: optional slab in front of the first step (flights that open onto a narrow sidewalk). Returns run + landing.
    float stairs(int mat, Vec3 foot, int dir, float width, float rise, Vec3 color, bool rails = true, float tread = 0.42f, float maxRiser = 0.30f,
                 float landing = 1.2f, float landingBottom = 0.0f);
    void railing(Vec3 a, Vec3 b, float h, Vec3 color, bool collide = true);   // a->b horizontal rail at floor y=a.y
    void catwalk(Vec3 a, Vec3 b, float width, Vec3 color, bool railA = true, bool railB = true);  // a,b centerline ends, floor top y=a.y
    void slabTrim(int mat, Vec3 c, Vec3 s, Vec3 color, Vec3 trimColor, float lip = 0.12f);  // collide box with a parapet lip on top

    // ---------- decor / props (see level_props.cpp)
    void barrel(Vec3 pos, int variant, bool collide = true);
    void barrelStack(Vec3 pos, int n, float yaw);
    void drumLying(Vec3 pos, float yaw, Vec3 color);
    void pipeRun(Vec3 a, Vec3 b, float r, Vec3 color, int brackets = 0);
    void tankV(Vec3 base, float r, float h, Vec3 color, bool ladder = true);
    void tankH(Vec3 base, float r, float len, float yaw, Vec3 color);
    void sandbagWall(Vec3 a, Vec3 b, int rows, bool collide = true);
    void sandbagRing(Vec3 c, float radius, int rows, float gapAngle, float gapWidth);
    void tire(Vec3 pos, float r, bool upright, float yaw);
    void tireStack(Vec3 pos, int n);
    void crate(Vec3 c, float size, float yaw, bool collide = true);         // c = box center
    void crateStack(Vec3 base, float size, float yaw, int n);
    void pallet(Vec3 c, float yaw);
    void container(Vec3 c, float yaw, Vec3 color, bool collide = true);     // c = box center (y=1.35 when on ground)
    void jersey(Vec3 base, float yaw, float len = 3.2f);                    // concrete barrier with rounded top
    void bollard(Vec3 base, float h, Vec3 color);
    void streetLamp(Vec3 base, float yaw, float h, Vec3 lampColor, bool registerLight = true);
    void lampPost(Vec3 base, float h, Vec3 lampColor, bool registerLight = true);   // short mast with downlight
    void bush(Vec3 c, float s, Vec3 color);
    void palm(Vec3 base, float h, float lean, float yaw);
    void rock(Vec3 c, Vec3 radii, Vec3 color, bool collide);
    void cactus(Vec3 base, float h);
    void dryShrub(Vec3 c, float s);
    void puddle(Vec3 c, float rx, float rz, float yaw);
    void manhole(Vec3 c, float r);
    void trashBin(Vec3 base);
    void dumpster(Vec3 c, float yaw, Vec3 color);
    void sign(Vec3 base, float yaw, float h, Vec3 panelColor, Vec3 stripeColor);
    void hydrant(Vec3 base);
    void car(Vec3 base, float yaw, Vec3 color, bool wreck, int kind /*0 sedan 1 pickup 2 van 3 jeep 4 truck 5 apc*/);
    void arch(Vec3 c, float yaw, float width, float height, float depth, float thick, Vec3 color);
    void tower(Vec3 base, float r, float h, Vec3 color, bool crenel);
    void tent(Vec3 c, float yaw, float w, float l, float h, Vec3 color);
    void netCanopy(Vec3 c, float w, float l, float h, Vec3 color);
    void poster(Vec3 c, int axis /*0:+x 1:-x 2:+z 3:-z facing*/, float w, float h, Vec3 color, float emis = 1.0f);
    void windowGrid(Vec3 origin, int facing, int cols, int rows, float cw, float ch, unsigned seed, float litChance, Vec3 lit);
    void crane(Vec3 base, float yaw, float span, float height, float reach, Vec3 color);
    void forklift(Vec3 base, float yaw, Vec3 color);
    void shelf(Vec3 base, float yaw, float w, float h, float d);
    void cableSpool(Vec3 base);

    // E2 sightline breaker: 2.8 m painted hoarding / barrier wall (collider) that blocks eye-height lines of sight (guess dimensions)
    void sightWall(bool alongX, float fixed, float a, float b, Vec3 color = Vec3(0.55f, 0.57f, 0.56f));

    void perimeter(int mat, float half, float h, float thick, Vec3 color, Vec3 trim, float pilasterEvery);

    // ---------- additive "fake light" geometry (level_night.cpp): drawn in an unlit additive pass after the level.
    // Colours are HDR radiance multipliers baked into the vertices (falloff to black at the edges = no alpha needed).
    MeshBuilder glowMb;
    void glowPool(Vec3 c, float radius, Vec3 color, int segs = 18);                    // soft round light pool on a horizontal surface (c.y = surface + 0.02)
    void glowRect(Vec3 c, float sx, float sz, Vec3 color);                              // soft rectangular pool (fluorescent strip)
    void glowCone(Vec3 apex, float height, float radius, Vec3 color, int segs = 14);    // faint light cone from a lamp down to the ground (3 nested shells)
    void glowHalo(Vec3 c, float radius, Vec3 color);                                    // glow orb round a bulb (3 crossed radial discs)
    void glowShaft(Vec3 top, Vec3 bottom, float rTop, float rBot, Vec3 color, int segs = 14);   // volumetric-looking beam (skylight, spotlight)
    void finishGlow(Mesh& out) { out.destroy(); out = glowMb.build(); }

    // ---------- night depot / indoor props (level_night.cpp, level_indoor.cpp)
    void depotLamp(Vec3 base, float yaw, float h, Vec3 color, float poolR = 5.5f);       // street lamp + registered light + pool + cone + halo
    void floodMast(Vec3 base, float h, float yaw, Vec3 color);                           // tall mast with a bank of flood panels
    void boxcar(Vec3 base, float yaw, Vec3 color);                                       // 12 m freight boxcar on a track (base = track centre at ground)
    void flatcar(Vec3 base, float yaw, Vec3 color);                                      // 12 m flat wagon, deck 1.1 m
    void tankcar(Vec3 base, float yaw, Vec3 color);                                      // 12 m tank wagon (solid)
    void railTrack(float x, float z0, float z1, bool alongZ = true);                     // two rails + sleepers + ballast strip
    void signalMast(Vec3 base, float h, bool red);                                       // trackside signal with red/green emissive heads
    void fireBarrel(Vec3 base);                                                          // burning barrel: orange glow, pool, halo
    void fluoStrip(Vec3 c, float len, bool alongX, float floorY, bool lit = true, bool registerLight = false, float poolW = 3.2f);   // ceiling fluorescent fixture at c (emissive when lit) + soft floor pool at floorY
    void desk(Vec3 base, float yaw, bool monitor = true);
    void chair(Vec3 base, float yaw);
    void serverRack(Vec3 base, float yaw);                                               // 0.8 x 2.0 x 1.0 rack with blinking-look LEDs
    void ventGrille(Vec3 c, int facing, float w, float h);                               // decorative wall vent (axis facing like poster)
    void ductRun(Vec3 a, Vec3 b, float w, float h, Vec3 color);                          // rectangular HVAC duct under a ceiling (visual)
    void plantPot(Vec3 base, float s);
    void column(Vec3 base, float h, float w, Vec3 color);                                // square concrete column with collider
    void slabWithHoles(int mat, float x0, float x1, float z0, float z1, float yTop, float thick, const std::vector<Vec4>& holes, Vec3 color, float uv = 3.0f);   // holes: x0,z0,x1,z1

    // ---------- pack helpers (level_kit_ext.cpp). Yaw args use the matTY convention (same as crate / container / car).
    struct Gap { float a, b; };                                   // run interval in metres from the start point
    struct ShellOpening { int side; float a, b, y0, y1; };        // side 0:z0 edge 1:z1 edge 2:x0 edge 3:x1 edge; a,b = world coords along the edge
    void fenceLine(Vec3 a, Vec3 b, float h, Vec3 color, const std::vector<Gap>& gaps = {}, bool collide = true);   // posts + rails (see-through look, solid collider per segment)
    void chainlink(Vec3 a, Vec3 b, float h, const std::vector<Gap>& gaps = {}, bool collide = true);               // posts + top rail + wire lattice
    void houseShell(float x0, float z0, float x1, float z1, float h, float thick, Vec3 color, const std::vector<ShellOpening>& ops, bool roof = false);
    void awning(Vec3 base, int facing /*0:+x 1:-x 2:+z 3:-z, away from the wall*/, float w, float depth, float h, Vec3 color);   // visual only
    void fuselage(Vec3 base, float yaw, float len, float dia, Vec3 color);                                          // hard-cover mass: several boxes, tight colliders
    void scaffoldWalk(Vec3 a, Vec3 b, float width, Vec3 color);                                                     // a.y = deck top; poles to the ground, deck, rails
    void sandbagCluster(Vec3 c, float yaw, int preset /*0 L-corner 1 U-nest 2 double straight*/);
    void ladderVisual(Vec3 base, float height, int facing /*0:+x 1:-x 2:+z 3:-z: side the climber stands*/);        // rails + rungs, no collider

    // ---------- debug: flood-fill reachability from spawn (logs result)
    void validate(const char* name, const Vec3& spawn, const Vec3* enemySpawns, int enemyCount);
};

Mat4 matTY(const Vec3& t, float yaw);                    // translation * rotationY
float lvNoise3(float x, float y, float z, unsigned seed);

// Per-map metadata (E17 ambience ids, E18 map-select data). Ids only: the audio / menu code maps them to sounds and thumbnails.
const MapMeta& mapMeta(int mapIndex);
