#pragma once
// MapDef registry + geometry manifest.
//  * MapDef: one entry per map (id, name, bounds, build function, lighting preset, spawn lists, objectives, modes, meta).
//  * GeoItem manifest: small data table (id / category / transform / dims / MAT_* + colour / collision flags / notes)
//    emitted through LevelKit by buildManifest(); mirror helpers make symmetric maps from one half.
// Manifest coordinates are ENGINE coordinates: x east, y up, z south. yawDeg: facing d = (cos yaw, sin yaw) in (x,z), 0 = +x, 90 = +z.
// Wall / fence / sandbag-wall items run along d, centred on pos, length = dim.x. Stairs: pos = foot, d = ascent direction.
#include "game.h"
#include <vector>
#include <string>

struct MapMeta { const char* ambienceId; const char* thumbKey; const char* blurb; const char* tags; };

enum MapModeBits { MM_SURVIVAL = 1, MM_DEATHMATCH = 2, MM_PRACTICE = 4, MM_ZOMBIE = 8, MM_TDM = 16, MM_FFA = 32, MM_DOM = 64,
                   MM_EXTRACTION = 256, MM_COOP_ALL = 15 };

struct MapLighting {
    Vec3 fog; float fogDensity; Vec3 sunDir; Vec3 sunColor; Vec3 ambient;
    float skyNight; bool noSun; int pointLimit; float vmLightScale, lampRadius, lampGain;
};
struct MapBounds { float minX, minZ, maxX, maxZ; };

struct MapDef {
    int id = 0;
    const char* key = "";          // stable string id (--map accepts the number)
    const char* name = "";         // display name
    bool hidden = false;           // not offered by the menu selector
    MapBounds bounds{-35, -35, 35, 35};
    void (*build)(Game&) = nullptr;
    MapLighting light{};
    Vec3 playerSpawn{0, 0, 25};
    Vec3 lanSpawns[9];             // raw LAN / co-op spawns (applyLanSpawnOverrides may still nudge the legacy maps)
    std::vector<Vec3> ffaSpawns;   // free-for-all / survival enemy candidates (first 12 are used by Game::enemySpawns)
    std::vector<Vec3> teamA, teamB;     // PvP team spawn candidates (empty on the legacy maps)
    std::vector<Vec3> domPoints;        // domination points A, B, C
    unsigned modes = MM_COOP_ALL;
    MapMeta meta{};
};

const MapDef& mapDef(int id);                 // clamps to a valid id
int mapDefCount();                            // every registered map including hidden ones
const MapDef* mapDefByKey(const char* key);
// Hook for the 'world' agent: called from Game::buildLevel with the map's playable bounds (null until that exists).
extern void (*g_setMapBoundsHook)(Game&, float minX, float minZ, float maxX, float maxZ);

// ------------------------------------------------------------------ geometry manifest
enum GeoCat { GC_WALL, GC_FLOOR, GC_DOOR, GC_WINDOW, GC_STAIRS, GC_COVER, GC_PROP, GC_VOLUME, GC_COUNT };
enum GeoKind {
    GK_WALL, GK_SLAB, GK_DOOR, GK_WINDOW, GK_STAIRS,
    GK_BOX, GK_CRATE, GK_CONTAINER, GK_CAR, GK_JERSEY, GK_SANDBAG_WALL, GK_SANDBAG_CLUSTER, GK_FENCE, GK_CHAINLINK,
    GK_HOUSE, GK_FUSELAGE, GK_SCAFFOLD,
    GK_PROP_BOX, GK_BARREL, GK_AWNING, GK_LADDER,
    GK_VOL_KILL, GK_VOL_LADDER, GK_VOL_WATER, GK_VOL_SAFE, GK_VOL_DOM, GK_COUNT
};
enum GeoFlags { GF_COLLIDE = 1, GF_BLOCK_BULLETS = 2, GF_BLOCK_AI_VISION = 4, GF_VISUAL_ONLY = 8, GF_TEMP_MATERIAL = 16 };
struct GeoOpening { float a, b, y0, y1; int side = 0; };   // wall: along-wall interval from the wall start; house: side 0:z0 1:z1 2:x0 3:x1, interval from the min corner
struct GeoItem {
    std::string id;
    GeoCat cat = GC_PROP; GeoKind kind = GK_BOX;
    Vec3 pos{0, 0, 0};          // base position (floor level); slab: centre of the TOP face
    float yawDeg = 0;
    Vec3 dim{1, 1, 1};          // wall: length,height,thickness | box/slab: x,y,z | stairs: width,rise,landing | house: footprint w, wall h, footprint d
    int mat = MAT_CONCRETE;     // existing MAT_* id
    Vec3 color{0.6f, 0.6f, 0.6f};
    unsigned flags = GF_COLLIDE | GF_BLOCK_BULLETS | GF_BLOCK_AI_VISION;
    std::vector<GeoOpening> ops;
    int param = 0;              // car kind / sandbag rows or preset / barrel variant / house roof (1)
    std::string notes;
};
struct GeoVolume { std::string id; GeoKind kind; Vec3 mn, mx; };
struct GeoBuildResult { std::vector<int> colAdded; int stairs = 0; int volumes = 0; };

struct LevelKit;
GeoBuildResult buildManifest(LevelKit& k, const std::vector<GeoItem>& items);
const std::vector<GeoVolume>& geoVolumes();           // volumes recorded by the last buildManifest (kill / ladder / water / safe / dom)
// static checks: unique ids, finite transforms, positive dims, valid MAT ids, solid-vs-visual flags. Returns problem count.
int validateManifest(const std::vector<GeoItem>& items, std::vector<std::string>* problems = nullptr);

enum MirrorMode { MIR_X, MIR_Z, ROT180 };
GeoItem mirrorItem(const GeoItem& it, MirrorMode m, const std::string& idSuffix);
// appends mirrored copies of items[from, to) (ids get idSuffix)
void mirrorRange(std::vector<GeoItem>& items, size_t from, size_t to, MirrorMode m, const std::string& idSuffix);
std::vector<GeoItem> greyboxManifest();               // the TEST_GREYBOX layout (also used by --maptest)

// --exportgeo capture: while enabled, buildManifest copies the item list it was given into g_geoCapture
// (one manifest per map build, so assignment is enough). Off by default; gameplay never touches this.
extern bool g_geoExportCapture;
extern std::vector<GeoItem> g_geoCapture;
