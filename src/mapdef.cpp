// MapDef registry, geometry-manifest builder, mirror helpers and the TEST_GREYBOX map.
#include "level_kit.h"
#include "level_audit.h"
#include "mapdef.h"
#include "level_shipment.h"
#include "level_sirocco.h"
#include "level_pool.h"
#include "level_rocket_riot.h"
#include "level_knockout.h"
#include "level_skyfall.h"
#include "level_christmas.h"
#include "classic_dust2.h"
#include "wooden_palace.h"
#include "train_layout.h"
#include "interactive_world.h"
#include <stdexcept>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <set>

void buildLevelFiringRange(Game&); void firingRangeDef(MapDef&);   // level_firingrange.cpp
MapDef rustMapDef(void (*)(Game&), int); void rustRegisterPvp(int, const MapDef&);   // level_rust.cpp
void (*g_setMapBoundsHook)(Game&, float, float, float, float) = nullptr;
MapDef makeStandoffMapDef(int);   // level_standoff.cpp
void shoothouseDefine(MapDef&);   // level_shoothouse.cpp
void mazeFillMapDef(MapDef&);   // level_maze.cpp
void nuketownFill(MapDef&);   // level_nuketown.cpp
void foundryBuild(std::vector<AABB>&, std::vector<Lamp>&, std::vector<Ramp>&, Mesh*, Mesh&, Traversal&, std::vector<MapPickup>&, const Vec3&, const Vec3*, int);
void foundryFillDef(MapDef&); PvpRules foundryRules(const MapDef&);   // level_foundry.cpp
void oldQuarterBuild(Game&); void oldQuarterFillDef(MapDef&); void oldQuarterRegisterRules(int);   // level_oldquarter.cpp
void relayDefine(MapDef&, int);   // level_relay.cpp
void skyworksBuild(Game&); void skyworksFillDef(MapDef&); void skyworksRegisterRules(int);   // level_skyworks.cpp
void highriseFillDef(MapDef&);   // level_highrise.cpp
void terminalBuild(Game&); void terminalFillDef(MapDef&); void terminalRegisterRules(int);   // level_terminal.cpp
void raidDefine(MapDef&, int);   // level_raid.cpp
void summitBuild(Game&); void summitFillDef(MapDef&); void summitRegisterRules(int);   // level_summit.cpp

// ============================================================================== registry
struct MapDefAccess {
    static void pool(Game& g) {
        LevelKit k(g.colliders,g.lamps,g.ramps);
        poolAddWater(g.trav);
        if(!dust2Load(g.levelMeshes,"assets/maps/pool_day/",mapDef(g.mapIndex).bounds,"Pool Day"))
            throw std::runtime_error("Pool Day is not installed. Import the original fy_pool_day map with tools/import_pool.py.");
    }
    static void sirocco(Game& g) {
        LevelKit k(g.colliders,g.lamps,g.ramps);
        if(!dust2Load(g.levelMeshes))throw std::runtime_error("Dust II assets are missing or damaged. Restore assets/maps/dust2.");
    }
    static void extraction(Game& g) { g.buildExtractionLevel(); }
    static void street(Game& g) { g.buildLevelStreet(); }
    static void dock(Game& g) { g.buildLevelDock(); }
    static void desert(Game& g) { g.buildLevelDesert(); }
    static void night(Game& g) { g.buildLevelNight(); }
    static void tower(Game& g) { g.buildLevelTower(); }
    static void nuketown(Game& g) { extern void buildLevelNuketown(std::vector<AABB>&, std::vector<Lamp>&, std::vector<Ramp>&, Traversal&, Mesh*, const Vec3&, const Vec3*, int); buildLevelNuketown(g.colliders, g.lamps, g.ramps, g.trav, g.levelMeshes, g.playerSpawn, g.enemySpawns, g.enemySpawnCount); }
    static void rust(Game& g) { extern void rustYardBuild(std::vector<AABB>&, std::vector<Lamp>&, std::vector<Ramp>&, Mesh*, Traversal&); rustYardBuild(g.colliders, g.lamps, g.ramps, g.levelMeshes, g.trav); }
    static void foundry(Game& g) { foundryBuild(g.colliders, g.lamps, g.ramps, g.levelMeshes, g.glowMesh, g.trav, g.mapPickups, g.playerSpawn, g.enemySpawns, g.enemySpawnCount); }
    static void shipment(Game& g) {
        ShipmentCtx c{ g.colliders, g.lamps, g.ramps, g.levelMeshes, g.trav, g.playerSpawn, g.enemySpawns, g.enemySpawnCount, nullptr };
        const int self = g.mapIndex;
        c.rebuild = [&g, self](int m) { g.mapIndex = m < 0 ? self : m; g.buildLevel(); };
        buildLevelShipment(c);
    }
    static void greybox(Game& g) {
        LevelKit k(g.colliders, g.lamps, g.ramps);
        k.rngState = 0x6A3B0u;
        buildManifest(k, greyboxManifest());
        for (const GeoVolume& gv : geoVolumes()) if (gv.kind == GK_VOL_WATER) {      // test pool: wading volume + a flat surface quad (water.cpp / traversal.h)
            g.trav.addWater(gv.mn.x, gv.mn.z, gv.mx.x, gv.mx.z, gv.mx.y, 0.0f, 0.7f, -1);
            k.plane(MAT_METAL, Vec3((gv.mn.x + gv.mx.x) * 0.5f, 0, (gv.mn.z + gv.mx.z) * 0.5f), gv.mx.x - gv.mn.x, gv.mx.z - gv.mn.z, Vec3(0.18f, 0.40f, 0.55f), 4.0f, gv.mx.y - 0.04f);
        }
        k.finish(g.levelMeshes);
        Vec3 es[12];
        for (int i = 0; i < g.enemySpawnCount && i < 12; i++) es[i] = g.enemySpawns[i];
        k.validate("greybox", g.playerSpawn, es, g.enemySpawnCount);
    }
};

namespace {
std::vector<MapDef>& registry() {
    static std::vector<MapDef> R;
    if (!R.empty()) return R;
    static const Vec3 defLan[9] = { {-26, 0, -25}, {26, 0, -25}, {-30, 0, 5}, {30, 0, 3}, {0, 0, -31}, {-24, 0, 21}, {24, 0, 23}, {-15, 0, -31}, {15, 0, -31} };
    auto setLan = [](MapDef& d, const Vec3* p) { for (int i = 0; i < 9; i++) d.lanSpawns[i] = p[i]; };
    auto setFfa = [](MapDef& d, std::initializer_list<Vec3> l) { d.ffaSpawns.assign(l.begin(), l.end()); };

    {   // BLACKOUT STREET
        MapDef d; d.id = MAP_STREET; d.key = "street"; d.name = "BLACKOUT STREET"; d.build = MapDefAccess::street;
        d.light = { Vec3(0.59f, 0.63f, 0.67f), 0.0085f, normalize(Vec3(-0.55f, 0.42f, 0.62f)), Vec3(1.22f, 1.14f, 1.02f), Vec3(0.23f, 0.25f, 0.28f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
        d.playerSpawn = Vec3(0, 0, 25); setLan(d, defLan);
        setFfa(d, { {-26, 0, -25}, {26, 0, -25}, {-30, 0, 0}, {29, 0, -8}, {0, 0, -31}, {-30, 0, 24}, {24, 0, 23}, {-15, 0, -31}, {15, 0, -31}, {-32, 0, -10}, {32, 0, -12}, {0, 0, 30} });
        d.meta = { "amb_street_wind_distant_fire", "thumb_street", "Dusk compound: hangar, barracks, garage and a long road.", "medium|vertical|day" };
        R.push_back(d);
    }
    {   // DOCKYARD
        MapDef d; d.id = MAP_DOCK; d.key = "dock"; d.name = "DOCKYARD"; d.build = MapDefAccess::dock;
        d.light = { Vec3(0.57f, 0.63f, 0.67f), 0.0105f, normalize(Vec3(-0.45f, 0.66f, 0.35f)), Vec3(1.12f, 1.10f, 1.02f), Vec3(0.22f, 0.24f, 0.27f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
        d.playerSpawn = Vec3(0, 0, 27); setLan(d, defLan);
        setFfa(d, { {-29, 0, -27}, {22, 0, -23}, {-31, 0, 8}, {22, 0, 4}, {0, 0, -33}, {-21, 0, 19}, {22, 0, 22}, {-14, 0, -30}, {3, 0, -30}, {-32, 0, -1}, {15, 0, 27}, {-8, 0, 29} });
        d.meta = { "amb_dock_water_gulls_cranes", "thumb_dock", "Container yard on the water with cranes and warehouses.", "large|vertical|day" };
        R.push_back(d);
    }
    {   // DESERT OUTPOST
        MapDef d; d.id = MAP_DESERT; d.key = "desert"; d.name = "DESERT OUTPOST"; d.build = MapDefAccess::desert;
        d.light = { Vec3(0.72f, 0.67f, 0.57f), 0.0075f, normalize(Vec3(-0.52f, 0.62f, 0.58f)), Vec3(1.38f, 1.26f, 1.04f), Vec3(0.25f, 0.26f, 0.28f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
        d.playerSpawn = Vec3(0, 0, 28); setLan(d, defLan);
        setFfa(d, { {-28, 0, -25}, {27, 0, -24}, {-30, 0, 10}, {31, 0, 9}, {0, 0, -32}, {-20, 0, 28}, {24, 0, 23}, {-12, 0, -31}, {16, 0, -30}, {-33, 0, -3}, {31, 0, -5}, {0, 0, 30} });
        d.meta = { "amb_desert_wind_sand", "thumb_desert", "Open outpost with walls, towers and long sightlines.", "large|open|day" };
        R.push_back(d);
    }
    {   // NIGHT DEPOT
        MapDef d; d.id = MAP_NIGHT; d.key = "night"; d.name = "NIGHT DEPOT"; d.build = MapDefAccess::night;
        d.light = { Vec3(0.045f, 0.058f, 0.080f), 0.0130f, normalize(Vec3(-0.38f, 0.52f, 0.46f)), Vec3(0.18f, 0.22f, 0.30f), Vec3(0.105f, 0.115f, 0.140f), 1.0f, false, 3, 0.48f, 11.0f, 0.75f };
        d.playerSpawn = Vec3(0, 0, 28);
        const Vec3 sp[9] = { {-22, 0, 28}, {22, 0, 28}, {-6, 0, 30}, {6, 0, 30}, {0, 0, 24}, {-14, 0, 24}, {14, 0, 24}, {-30, 0, 24}, {30, 0, 24} };
        setLan(d, sp);
        setFfa(d, { {-30, 0, -33}, {-6, 0, -33}, {33, 0, -33}, {33, 0, 6}, {32, 0, 18}, {-24, 0, 6.5f}, {-33, 0, 30}, {32, 0, 26}, {-14, 0, 14}, {17, 0, 31}, {-4, 0, -14}, {-20, 0, -18} });
        d.meta = { "amb_depot_hum_rail_wind", "thumb_night", "Night rail depot lit by lamps and fires.", "medium|vertical|night" };
        R.push_back(d);
    }
    {   // BREACH TOWER
        MapDef d; d.id = MAP_TOWER; d.key = "tower"; d.name = "BREACH TOWER"; d.build = MapDefAccess::tower;
        d.light = { Vec3(0.020f, 0.024f, 0.032f), 0.0100f, normalize(Vec3(0.0f, 1.0f, 0.0f)), Vec3(0, 0, 0), Vec3(0.155f, 0.153f, 0.145f), 0.0f, true, 6, 0.55f, 8.0f, 1.0f };
        d.playerSpawn = Vec3(0, 0, 3.2f);
        const Vec3 sp[9] = { {0, 0, -18}, {0, 0, 18}, {-1.8f, 0, 3.5f}, {1.8f, 0, 3.5f}, {-2, 0, -3}, {2, 0, -3}, {-1.5f, 0, 0}, {1.5f, 0, 0}, {0, 0, -5.5f} };
        setLan(d, sp);
        setFfa(d, { {0, 0, -30}, {0, 0, 30}, {-30, 0, 0}, {30, 0, 0}, {-22.7f, 0, -24.2f}, {21.4f, 0, 18}, {25.5f, 0, -21}, {-20, 0, 20}, {-16, 4, -22}, {16, 4, 22}, {22, 4, -16}, {-22, 4, 16} });
        d.meta = { "amb_tower_hvac_hum", "thumb_tower", "Two-floor indoor close-quarters tower.", "small|indoor|cqb" };
        R.push_back(d);
    }
    {   // TEST_GREYBOX: manifest-builder test map, hidden from the menu (--map 5)
        MapDef d; d.id = MAP_GREYBOX; d.key = "greybox"; d.name = "TEST_GREYBOX"; d.hidden = true; d.build = MapDefAccess::greybox;
        d.bounds = { -29, -21, 29, 21 };
        d.light = { Vec3(0.62f, 0.66f, 0.70f), 0.0080f, normalize(Vec3(-0.50f, 0.60f, 0.45f)), Vec3(1.15f, 1.10f, 1.00f), Vec3(0.28f, 0.29f, 0.31f), 0.0f, false, 0, 1.0f, 9.0f, 1.0f };
        d.modes = MM_COOP_ALL | MM_TDM | MM_FFA | MM_DOM;
        d.teamA = { {-26, 0, 0}, {-26, 0, -2.4f}, {-26, 0, 2.4f}, {-24, 0, -1.2f}, {-24, 0, 1.2f}, {-28, 0, 0} };
        for (auto& p : d.teamA) d.teamB.push_back(Vec3(-p.x, p.y, p.z));
        d.playerSpawn = d.teamA[0];
        d.lanSpawns[0] = d.teamA[0]; d.lanSpawns[1] = d.teamB[0];
        d.lanSpawns[2] = d.teamA[1]; d.lanSpawns[3] = d.teamB[1]; d.lanSpawns[4] = d.teamA[2]; d.lanSpawns[5] = d.teamB[2];
        d.lanSpawns[6] = d.teamA[3]; d.lanSpawns[7] = d.teamB[3]; d.lanSpawns[8] = d.teamA[4];
        setFfa(d, { {-25, 0, -14}, {25, 0, 14}, {-25, 0, 14}, {25, 0, -14}, {-15, 0, -19}, {15, 0, 19}, {15, 0, -19}, {-15, 0, 19}, {0, 0, -19}, {0, 0, 18} });
        d.domPoints = { Vec3(-15, 0, 0), Vec3(0, 0, 9), Vec3(15, 0, 0) };
        d.meta = { "amb_greybox_none", "thumb_greybox", "Manifest-builder test arena (greybox).", "test|greybox|tdm" };
        R.push_back(d);
    }
    {   // CARGO KNOT (key "maze"): level_maze.cpp
        MapDef d; d.id = (int)R.size(); mazeFillMapDef(d); R.push_back(d);
    }
    {   // CLAMP YARD (key "shipment"): level_shipment.cpp
        MapDef d; shipmentMapDef(d, (int)R.size(), MapDefAccess::shipment); R.push_back(d);
    }
    {   // SALT FLAT DERRICK (key "rust"): level_rust.cpp
        MapDef d = rustMapDef(MapDefAccess::rust, (int)R.size()); R.push_back(d); rustRegisterPvp(d.id, d);
    }
    {   // THREE LANES YARD (key "shoothouse"): level_shoothouse.cpp
        MapDef d; d.id = (int)R.size(); shoothouseDefine(d); R.push_back(d);
    }
    {   // DUSTLINE RANGE (key "firingrange"): level_firingrange.cpp
        MapDef d; d.id = (int)R.size(); d.key = "firingrange"; d.build = buildLevelFiringRange; firingRangeDef(d); R.push_back(d);
    }
    {   // FOUNDRY CROSSING (key "foundry"): level_foundry.cpp
        MapDef d; d.id = (int)R.size(); d.build = MapDefAccess::foundry; foundryFillDef(d); R.push_back(d); pvpRegisterRules(d.id, foundryRules(d));
    }
    {   // ELM COURT (key "nuketown"): level_nuketown.cpp
        MapDef d; d.id = (int)R.size(); d.build = MapDefAccess::nuketown; nuketownFill(d); R.push_back(d);
    }
    {   // ASHFORD JUNCTION (key "standoff"): level_standoff.cpp
        R.push_back(makeStandoffMapDef((int)R.size()));
    }
    {   // HALDEN ROW (key "oldquarter"): level_oldquarter.cpp
        MapDef d; d.id = (int)R.size(); d.build = oldQuarterBuild; oldQuarterFillDef(d); R.push_back(d); oldQuarterRegisterRules(d.id);
    }
    {   // RELAY TOWER (key "relay"): level_relay.cpp
        MapDef d; relayDefine(d, (int)R.size()); R.push_back(d);
    }
    {   // HALVERN GATES (key "terminal"): level_terminal.cpp
        MapDef d; d.id = (int)R.size(); d.build = terminalBuild; terminalFillDef(d); R.push_back(d); terminalRegisterRules(d.id);
    }
    {   // SALTWIND VILLA (key "raid"): level_raid.cpp
        MapDef d; raidDefine(d, (int)R.size()); R.push_back(d);
    }
    {   // SKYLINE SPAN (key "highrise"): level_highrise.cpp
        MapDef d; d.id = (int)R.size(); highriseFillDef(d); R.push_back(d);
    }
    {   // GIRDERLINE (key "skyworks"): level_skyworks.cpp
        MapDef d; d.id = (int)R.size(); d.build = skyworksBuild; skyworksFillDef(d); R.push_back(d); skyworksRegisterRules(d.id);
    }
    {   // HOARFROST STATION (key "summit"): level_summit.cpp
        MapDef d; d.id = (int)R.size(); d.build = summitBuild; summitFillDef(d); R.push_back(d); summitRegisterRules(d.id);
    }
    {   // TRAINING GROUNDS (key "tutorial", hidden): the DUSTLINE RANGE geometry with the guided tutorial (tutorial.cpp); start with --map <id> (practice)
        MapDef d; d.id = (int)R.size(); d.key = "tutorial"; d.build = buildLevelFiringRange; firingRangeDef(d); d.key = "tutorial"; d.name = "TRAINING GROUNDS";
        d.hidden = true; d.modes = MM_PRACTICE; R.push_back(d);
    }
    { MapDef d; d.id=(int)R.size(); extractionMapDef(d); d.build=MapDefAccess::extraction; R.push_back(d); }
    {   // SIROCCO: desert PvP lanes, elevated short and two bomb sites.
        MapDef d; d.id=(int)R.size(); d.build=MapDefAccess::sirocco; siroccoFillDef(d);
        R.push_back(d); pvpRegisterRules(d.id,siroccoRules(d));
    }
    { MapDef d;d.id=(int)R.size();worldWarDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();woodenPalaceDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();trainDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();d.build=MapDefAccess::pool;poolFillDef(d);R.push_back(d);pvpRegisterRules(d.id,poolRules(d)); }
    { MapDef d;d.id=(int)R.size();rocketRiotDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();knockoutDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();christmasDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();cookieLandDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();snowInfectionDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();nightCityDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();deathRaceDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();skyfallDefine(d);R.push_back(d); }
    { MapDef d;d.id=(int)R.size();deathRaceCanyonDefine(d);R.push_back(d); }
    return R;
}
}

const MapDef& mapDef(int id) { auto& R = registry(); return R[id < 0 ? 0 : id >= (int)R.size() ? (int)R.size() - 1 : id]; }
int mapDefCount() { return (int)registry().size(); }
const MapDef* mapDefByKey(const char* key) { if(!key)return nullptr;if(!strcmp(key,"dust2"))key="sirocco";if(!strcmp(key,"pool")||!strcmp(key,"fy_pool_day"))key="pool_day";for (auto& d : registry()) if (!strcmp(d.key, key)) return &d; return nullptr; }
const char* mapDisplayName(int id) { return mapDef(id).name; }
int mapMenuStep(int cur, int dir) {
    int n = mapDefCount();
    int c = cur;
    for (int i = 0; i < n; i++) {
        c = ((c + (dir < 0 ? -1 : 1)) % n + n) % n;
        if (!mapDef(c).hidden) return c;
    }
    return cur;
}
const MapMeta& mapMeta(int m) { return mapDef(m).meta; }

// ============================================================================== manifest builder
namespace {
std::vector<GeoVolume> g_vols;

const float DEG = 3.14159265358979f / 180.0f;
bool axisAligned(float yawDeg) { float q = yawDeg / 90.0f; return std::fabs(q - std::round(q)) < 1e-3f; }
int quarter(float yawDeg) { int k = (int)std::lround(yawDeg / 90.0f); return ((k % 4) + 4) % 4; }
int dirIdx(float yawDeg) { static const int m[4] = { 0, 2, 1, 3 }; return m[quarter(yawDeg)]; }   // LevelKit dir: 0:+x 1:-x 2:+z 3:-z
Vec3 dirOf(float yawDeg) { float r = yawDeg * DEG; return Vec3(std::cos(r), 0, std::sin(r)); }
float engYaw(float yawDeg) { return -yawDeg * DEG; }     // matTY convention
bool finite3(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
}

const std::vector<GeoVolume>& geoVolumes() { return g_vols; }

GeoBuildResult buildManifest(LevelKit& k, const std::vector<GeoItem>& items) {
    GeoBuildResult res;
    g_vols.clear();
    for (const GeoItem& it : items) {
        if(g_manifestAuditHook)g_manifestAuditHook(it);
        size_t before = k.col.size();
        size_t panesBefore = iwPanes().size(), doorsBefore = iwDoors().size();
        const float yawR = it.yawDeg * DEG;
        const Vec3 d = dirOf(it.yawDeg);
        const int q = quarter(it.yawDeg);
        const bool swapXZ = (q & 1) != 0;
        const bool alongX = std::fabs(d.x) > 0.5f;
        const float e = engYaw(it.yawDeg);
        auto boxAt = [&](Vec3 c, Vec3 s, bool collide, float uv) {
            if (axisAligned(it.yawDeg)) k.box(it.mat, c, swapXZ ? Vec3(s.z, s.y, s.x) : s, it.color, collide, uv);
            else { k.boxM(it.mat, matTY(c, e), s, it.color, uv); if (collide) k.colYaw(c, s, e); }
        };
        switch (it.kind) {
        case GK_WALL: {
            float len = it.dim.x;
            if (!axisAligned(it.yawDeg)) { boxAt(it.pos + Vec3(0, it.dim.y * 0.5f, 0), Vec3(len, it.dim.y, it.dim.z), true, 2.4f); break; }
            Vec3 s = it.pos - d * (len * 0.5f), en = it.pos + d * (len * 0.5f);
            float s1 = alongX ? s.x : s.z, e1 = alongX ? en.x : en.z, dd = alongX ? d.x : d.z;
            std::vector<Opening> ops;
            for (auto& o : it.ops) { float p1 = s1 + dd * o.a, p2 = s1 + dd * o.b; ops.push_back({ std::min(p1, p2), std::max(p1, p2), it.pos.y + o.y0, it.pos.y + o.y1 }); }
            k.wall(it.mat, alongX, alongX ? it.pos.z : it.pos.x, std::min(s1, e1), std::max(s1, e1), it.dim.z, it.pos.y, it.pos.y + it.dim.y, it.color, ops, 2.4f, false);
            // graphics detail: dark grime skirting at the base + lighter cap trim on top
            if (it.dim.y > 1.2f && it.ops.empty()) {
                Vec3 trim = it.color * 1.18f, grime = it.color * 0.55f;
                k.boxM(it.mat, matTY(it.pos + Vec3(0, 0.22f, 0), e), Vec3(len, 0.44f, it.dim.z + 0.04f), grime, 2.4f);
                k.boxM(it.mat, matTY(it.pos + Vec3(0, it.dim.y - 0.09f, 0), e), Vec3(len, 0.18f, it.dim.z + 0.10f), trim, 2.4f);
            }
            break;
        }
        case GK_SLAB:
            if (it.flags & GF_VISUAL_ONLY) k.plane(it.mat, it.pos, swapXZ ? it.dim.z : it.dim.x, swapXZ ? it.dim.x : it.dim.z, it.color, 4.0f, it.pos.y);
            else boxAt(it.pos - Vec3(0, it.dim.y * 0.5f, 0), it.dim, true, 3.0f);
            break;
        case GK_DOOR: {
            float w = it.dim.x, h = it.dim.y, t = it.dim.z;
            Vec3 jambS = alongX ? Vec3(0.2f, h, t) : Vec3(t, h, 0.2f);
            for (int s = -1; s <= 1; s += 2) k.box(MAT_METAL, it.pos + d * (s * (w * 0.5f + 0.1f)) + Vec3(0, h * 0.5f, 0), jambS, it.color, true, 1.0f);
            k.box(MAT_METAL, it.pos + Vec3(0, h + 0.15f, 0), alongX ? Vec3(w + 0.4f, 0.3f, t) : Vec3(t, 0.3f, w + 0.4f), it.color, true, 1.0f);
            // hinged leaf: dynamic collider + registry (E opens/closes, see interactive_world.cpp).
            // Wide doorways get double leaves via two registry doors is overkill; one leaf spans it.
            int colIdx = -1;
            bool dupDoor = false;
            for (auto& ed : iwDoors()) if (std::fabs(ed.base.x-it.pos.x)<0.9f && std::fabs(ed.base.z-it.pos.z)<0.9f && std::fabs(ed.base.y-it.pos.y)<0.9f) dupDoor = true;
            if (dupDoor) { /* wall sweep already registered leaf+collider for this opening */ }
            else if ((it.flags & GF_COLLIDE) && !(it.flags & GF_VISUAL_ONLY)) {
                IwDoor probe; probe.base = it.pos; probe.dir = d; probe.nrm = Vec3(-d.z, 0, d.x);
                probe.w = std::clamp(w, 0.7f, 3.2f); probe.h = std::clamp(h, 1.6f, 3.4f);
                AABB box = iwDoorBox(probe);
                k.col.push_back(box); k.col.back().mat = it.mat; k.col.back().flags = CF_NO_NAV;
                colIdx = (int)k.col.size() - 1;
            }
            if (!dupDoor) iwAddDoor(it.pos, it.yawDeg, w, h, it.color, it.mat, colIdx);
            break;
        }
        case GK_WINDOW: {
            float w = it.dim.x, h = it.dim.y, t = it.dim.z;
            Vec3 c = it.pos + Vec3(0, h * 0.5f, 0);
            // Transparent breakable glass (interactive_world.cpp draws it in the
            // transparent pass; no opaque pane in the level mesh any more).
            {
                int colIdx = -1;
                bool dupPane = false;
                for (auto& ep : iwPanes()) if (std::fabs(ep.base.x-it.pos.x)<0.9f && std::fabs(ep.base.z-it.pos.z)<0.9f && std::fabs(ep.base.y-it.pos.y)<0.9f) dupPane = true;
                if (dupPane) { /* wall sweep already registered pane+collider */ }
                else if ((it.flags & GF_COLLIDE) && !(it.flags & GF_VISUAL_ONLY)) {
                    IwPane probe; probe.base = it.pos; probe.dir = d; probe.nrm = Vec3(-d.z, 0, d.x);
                    probe.w = std::max(0.3f, w); probe.h = std::max(0.3f, h);
                    AABB box = iwPaneBox(probe);
                    k.col.push_back(box); k.col.back().mat = MAT_WHITE;
                    k.col.back().flags = (unsigned char)(CF_NO_VISION | CF_NO_BULLET | CF_NO_NAV);
                    colIdx = (int)k.col.size() - 1;
                }
                if (!dupPane) iwAddWindow(it.pos, it.yawDeg, w, h, it.color, colIdx);
            }
            // exterior sill ledge with drip edge (visual detail)
            {
                Vec3 nrm(-d.z, 0, d.x);
                k.boxM(MAT_CONCRETE, matTY(it.pos + nrm * (t * 0.5f + 0.05f) + Vec3(0, -0.03f, 0), e),
                       Vec3(w + 0.24f, 0.07f, 0.22f), Vec3(0.55f, 0.55f, 0.53f), 1.f);
            }
            Vec3 fc(0.35f, 0.36f, 0.38f);
            k.boxM(MAT_METAL,matTY(it.pos+Vec3(0,.04f,0),e),Vec3(w+.1f,.08f,t),fc,1.f);
            k.boxM(MAT_METAL,matTY(it.pos+Vec3(0,h-.04f,0),e),Vec3(w+.1f,.08f,t),fc,1.f);
            for(int s:{-1,1})k.boxM(MAT_METAL,matTY(c+d*(s*w*.5f),e),Vec3(.08f,h,t),fc,1.f);
            break;
        }
        case GK_STAIRS:
            k.stairs(it.mat, it.pos, dirIdx(it.yawDeg), it.dim.x, it.dim.y, it.color, true, 0.42f, 0.30f, it.dim.z, 0.0f);
            res.stairs++;
            break;
        case GK_BOX: case GK_PROP_BOX:
            boxAt(it.pos + Vec3(0, it.dim.y * 0.5f, 0), it.dim, (it.flags & GF_COLLIDE) != 0, 2.4f);
            break;
        case GK_CRATE: k.crate(it.pos + Vec3(0, it.dim.x * 0.5f, 0), it.dim.x, e, true); break;
        case GK_CONTAINER: k.container(it.pos + Vec3(0, 1.35f, 0), e, it.color, true); break;
        case GK_CAR: k.car(it.pos, e, it.color, false, it.param); break;
        case GK_JERSEY: k.jersey(it.pos, e, it.dim.x); break;
        case GK_SANDBAG_WALL: k.sandbagWall(it.pos - d * (it.dim.x * 0.5f), it.pos + d * (it.dim.x * 0.5f), std::max(1, it.param), true); break;
        case GK_SANDBAG_CLUSTER: k.sandbagCluster(it.pos, e, it.param); break;
        case GK_FENCE: case GK_CHAINLINK: {
            std::vector<LevelKit::Gap> gaps;
            for (auto& o : it.ops) gaps.push_back({ o.a, o.b });
            Vec3 a = it.pos - d * (it.dim.x * 0.5f), b = it.pos + d * (it.dim.x * 0.5f);
            if (it.kind == GK_FENCE) k.fenceLine(a, b, it.dim.y, it.color, gaps, true);
            else k.chainlink(a, b, it.dim.y, gaps, true);
            break;
        }
        case GK_HOUSE: {
            float x0 = it.pos.x - it.dim.x * 0.5f, x1 = it.pos.x + it.dim.x * 0.5f, z0 = it.pos.z - it.dim.z * 0.5f, z1 = it.pos.z + it.dim.z * 0.5f;
            std::vector<LevelKit::ShellOpening> ops;
            for (auto& o : it.ops) {
                float base = o.side <= 1 ? x0 : z0;
                ops.push_back({ o.side, base + o.a, base + o.b, o.y0, o.y1 });
            }
            k.houseShell(x0, z0, x1, z1, it.dim.y, 0.3f, it.color, ops, it.param == 1);
            break;
        }
        case GK_FUSELAGE: k.fuselage(it.pos, e, it.dim.x, it.dim.y, it.color); break;
        case GK_SCAFFOLD: {
            Vec3 a = it.pos - d * (it.dim.x * 0.5f), b = it.pos + d * (it.dim.x * 0.5f);
            k.scaffoldWalk(a, b, it.dim.z, it.color);
            break;
        }
        case GK_BARREL: k.barrel(it.pos, it.param, true); break;
        case GK_AWNING: k.awning(it.pos, dirIdx(it.yawDeg), it.dim.x, it.dim.z, it.dim.y, it.color); break;
        case GK_LADDER: {
            int f = dirIdx(it.yawDeg);
            k.ladderVisual(it.pos, it.dim.y, f);
            Vec3 out = f == 0 ? Vec3(1, 0, 0) : f == 1 ? Vec3(-1, 0, 0) : f == 2 ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            Vec3 c = it.pos + out * 0.4f + Vec3(0, it.dim.y * 0.5f, 0);
            g_vols.push_back({ it.id, GK_VOL_LADDER, c - Vec3(0.4f, it.dim.y * 0.5f, 0.4f), c + Vec3(0.4f, it.dim.y * 0.5f, 0.4f) });
            res.volumes++;
            break;
        }
        case GK_VOL_KILL: case GK_VOL_LADDER: case GK_VOL_WATER: case GK_VOL_SAFE: case GK_VOL_DOM:
            g_vols.push_back({ it.id, it.kind, it.pos - it.dim * 0.5f, it.pos + it.dim * 0.5f });
            res.volumes++;
            break;
        default: break;
        }
        (void)yawR;
        if (!(it.flags & GF_COLLIDE) || (it.flags & GF_VISUAL_ONLY)) {
            k.col.resize(before);       // visual-only items never leave colliders behind
            // ...nor interactive panes/doors pointing at truncated colliders,
            // except explicit GK_WINDOW/GK_DOOR (registered colliderless).
            if (it.kind != GK_WINDOW && it.kind != GK_DOOR) {
                iwPanes().resize(panesBefore); iwDoors().resize(doorsBefore);
            }
        }
        res.colAdded.push_back((int)(k.col.size() - before));
    }
    return res;
}

int validateManifest(const std::vector<GeoItem>& items, std::vector<std::string>* problems) {
    int n = 0;
    auto bad = [&](const GeoItem& it, const char* why) { n++; if (problems) problems->push_back(it.id + ": " + why); };
    std::set<std::string> seen;
    for (const GeoItem& it : items) {
        if (it.id.empty()) bad(it, "empty id");
        else if (!seen.insert(it.id).second) bad(it, "duplicate id");
        if (!finite3(it.pos) || !std::isfinite(it.yawDeg) || !finite3(it.dim)) { bad(it, "non-finite transform"); continue; }
        bool landingOk = it.kind == GK_STAIRS;
        if (it.dim.x <= 0 || it.dim.y <= 0 || (it.dim.z <= 0 && !landingOk)) bad(it, "non-positive dimension");
        if (it.dim.z < 0) bad(it, "negative dimension");
        if (it.mat < 0 || it.mat >= MAT_COUNT) bad(it, "unknown material id");
        if ((it.flags & GF_VISUAL_ONLY) && (it.flags & GF_COLLIDE)) bad(it, "visual-only item flagged to collide");
        if (it.kind == GK_WALL) for (auto& o : it.ops) if (!(o.a < o.b) || o.a < 0 || o.b > it.dim.x + 1e-3f || !(o.y0 < o.y1)) bad(it, "bad wall opening");
        if (it.kind == GK_HOUSE) for (auto& o : it.ops) if (!(o.a < o.b) || o.side < 0 || o.side > 3 || !(o.y0 < o.y1)) bad(it, "bad house opening");
        if (!axisAligned(it.yawDeg) && (it.kind == GK_STAIRS || it.kind == GK_DOOR || it.kind == GK_WINDOW || it.kind == GK_FENCE || it.kind == GK_CHAINLINK
            || it.kind == GK_SCAFFOLD || it.kind == GK_AWNING || it.kind == GK_LADDER)) bad(it, "needs a yaw that is a multiple of 90");
    }
    return n;
}

// ============================================================================== mirror helpers
GeoItem mirrorItem(const GeoItem& in, MirrorMode m, const std::string& suffix) {
    GeoItem it = in;
    it.id += suffix;
    const bool fx = m != MIR_Z, fz = m != MIR_X;      // which axes flip
    if (fx) it.pos.x = -it.pos.x;
    if (fz) it.pos.z = -it.pos.z;
    float r = in.yawDeg * DEG, dx = std::cos(r), dz = std::sin(r);
    if (fx) dx = -dx;
    if (fz) dz = -dz;
    float y = std::atan2(dz, dx) / DEG;
    if (y < 0) y += 360.0f;
    float q = std::round(y / 90.0f) * 90.0f;
    if (std::fabs(y - q) < 1e-3f) y = std::fmod(q, 360.0f);
    it.yawDeg = y;
    if (it.kind == GK_HOUSE) {          // axis-aligned footprint: swap the mirrored sides and flip the along-edge intervals
        float W = it.dim.x, D = it.dim.z;
        for (auto& o : it.ops) {
            float a = o.a, b = o.b;
            if (o.side <= 1) {            // edges run along x
                if (fx) { o.a = W - b; o.b = W - a; }
                if (fz) o.side = 1 - o.side;
            } else {                      // edges run along z
                if (fz) { o.a = D - b; o.b = D - a; }
                if (fx) o.side = 5 - o.side;
            }
        }
    }
    return it;
}
void mirrorRange(std::vector<GeoItem>& items, size_t from, size_t to, MirrorMode m, const std::string& suffix) {
    to = std::min(to, items.size());
    std::vector<GeoItem> add;
    for (size_t i = from; i < to; i++) add.push_back(mirrorItem(items[i], m, suffix));
    items.insert(items.end(), add.begin(), add.end());
}

// ============================================================================== TEST_GREYBOX layout
// 58 x 42 m arena, x = west/east (team A west, team B east), mirrored about x = 0. Three lanes: north (scaffold bridge + stairs),
// middle (fuselage mass, jersey, crates) and south (houses, fences, car). Walls with doors/windows, stairs, ladder, volumes.
std::vector<GeoItem> greyboxManifest() {
    std::vector<GeoItem> V;
    const Vec3 conc(0.62f, 0.63f, 0.62f), dark(0.40f, 0.42f, 0.44f), tan(0.70f, 0.62f, 0.48f), rust(0.62f, 0.34f, 0.24f), steel(0.45f, 0.50f, 0.55f), glass(0.55f, 0.75f, 0.85f);
    auto mk = [&](const char* id, GeoCat c, GeoKind k, Vec3 pos, float yaw, Vec3 dim, int mat, Vec3 col) {
        GeoItem g; g.id = id; g.cat = c; g.kind = k; g.pos = pos; g.yawDeg = yaw; g.dim = dim; g.mat = mat; g.color = col; V.push_back(g); return &V.back();
    };
    // ---- central / unique items first
    { auto* g = mk("gb_ground", GC_FLOOR, GK_SLAB, Vec3(0, 0, 0), 0, Vec3(64, 0.2f, 48), MAT_GROUND, Vec3(0.70f, 0.72f, 0.68f)); g->flags = GF_VISUAL_ONLY; g->notes = "ground plane, no collider"; }
    mk("gb_wall_n", GC_WALL, GK_WALL, Vec3(0, 0, -22), 0, Vec3(60, 4, 0.5f), MAT_CONCRETE, dark);
    mk("gb_wall_s", GC_WALL, GK_WALL, Vec3(0, 0, 22), 0, Vec3(60, 4, 0.5f), MAT_CONCRETE, dark);
    mk("gb_fuselage", GC_COVER, GK_FUSELAGE, Vec3(0, 0, 0), 90, Vec3(8, 2.6f, 2.6f), MAT_METAL, steel)->notes = "blocks the spawn-to-spawn line";
    mk("gb_pylon_n", GC_WALL, GK_WALL, Vec3(0, 0, -8.5f), 90, Vec3(3.4f, 2.8f, 0.5f), MAT_CONCRETE, dark);
    mk("gb_service_cabinet", GC_COVER, GK_BOX, Vec3(0,0,12.1f),0,Vec3(1.2f,2.3f,2.0f),MAT_METAL,steel*.85f)->notes="solid maintenance cabinet breaks the south service-lane view; both sides remain open";
    mk("gb_pool_pump",GC_COVER,GK_BOX,Vec3(0,0,20),0,Vec3(1.6f,2.3f,2.6f),MAT_METAL,steel*.75f)->notes="solid pump cabinet between the shallow wading areas breaks the rear service lane; both sides remain open";
    mk("gb_bridge", GC_FLOOR, GK_SCAFFOLD, Vec3(0, 3.0f, -15), 0, Vec3(15.2f, 0.12f, 2.4f), MAT_WOOD, rust)->notes = "service bridge, central third only";
    mk("gb_ladder_n", GC_PROP, GK_LADDER, Vec3(0, 0, -13.5f), 90, Vec3(0.5f, 3.0f, 0.1f), MAT_METAL, tan)->flags = 0;
    mk("gb_dom_b", GC_VOLUME, GK_VOL_DOM, Vec3(0, 1, 9), 0, Vec3(4, 2, 4), MAT_WHITE, Vec3(1, 1, 1))->flags = 0;
    mk("gb_kill_floor", GC_VOLUME, GK_VOL_KILL, Vec3(0, -3, 0), 0, Vec3(80, 6, 60), MAT_WHITE, Vec3(1, 0, 0))->flags = 0;
    { auto* g = mk("gb_mark_mid", GC_PROP, GK_PROP_BOX, Vec3(0, 0.02f, 8), 0, Vec3(10, 0.02f, 0.3f), MAT_WHITE, Vec3(1.2f, 1.0f, 0.5f)); g->flags = 0; g->notes = "painted line, must not collide"; }
    // ---- west half (mirrored to the east afterwards)
    size_t h0 = V.size();
    mk("gb_wall_w", GC_WALL, GK_WALL, Vec3(-29.75f, 0, 0), 90, Vec3(44, 4, 0.5f), MAT_CONCRETE, dark);
    mk("gb_spawn_wall_n", GC_WALL, GK_WALL, Vec3(-25.5f, 0, -7), 0, Vec3(9, 3.2f, 0.4f), MAT_CONCRETE, conc);
    mk("gb_spawn_wall_s", GC_WALL, GK_WALL, Vec3(-25.5f, 0, 7), 0, Vec3(9, 3.2f, 0.4f), MAT_CONCRETE, conc);
    {
        auto* g = mk("gb_spawn_wall_e", GC_WALL, GK_WALL, Vec3(-21, 0, 0), 90, Vec3(14, 3.2f, 0.4f), MAT_CONCRETE, conc);
        g->ops = { { 2, 4, 0, 2.4f }, { 10, 12, 0, 2.4f } };
        g->notes = "two door-width exits, solid middle: no straight shot out of the spawn";
    }
    mk("gb_door_n", GC_DOOR, GK_DOOR, Vec3(-21, 0, -4), 90, Vec3(2, 2.4f, 0.4f), MAT_METAL, steel);
    mk("gb_door_s", GC_DOOR, GK_DOOR, Vec3(-21, 0, 4), 90, Vec3(2, 2.4f, 0.4f), MAT_METAL, steel);
    mk("gb_safe_a", GC_VOLUME, GK_VOL_SAFE, Vec3(-25.5f, 1.6f, 0), 0, Vec3(9, 3.2f, 14), MAT_WHITE, Vec3(0, 1, 0))->flags = 0;
    mk("gb_water", GC_VOLUME, GK_VOL_WATER, Vec3(-3, 0.25f, 21), 0, Vec3(8, 0.5f, 6), MAT_WHITE, Vec3(0.2f, 0.5f, 0.8f))->flags = 0;   // test pool: 0.5 m wading depth
    mk("gb_dom_a", GC_VOLUME, GK_VOL_DOM, Vec3(-15, 1, 0), 0, Vec3(4, 2, 4), MAT_WHITE, Vec3(1, 1, 1))->flags = 0;
    mk("gb_container_n", GC_COVER, GK_CONTAINER, Vec3(-14, 0, -10), 0, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, rust);
    mk("gb_container_s", GC_COVER, GK_CONTAINER, Vec3(-14, 0, 10), 0, Vec3(6.1f, 2.6f, 2.44f), MAT_METAL, steel);
    mk("gb_crate_n", GC_COVER, GK_CRATE, Vec3(-9, 0, -4.5f), 20, Vec3(1.2f, 1.2f, 1.2f), MAT_WOOD, tan);
    mk("gb_crate_s", GC_COVER, GK_CRATE, Vec3(-9, 0, 4.5f), -15, Vec3(1.2f, 1.2f, 1.2f), MAT_WOOD, tan);
    mk("gb_pylon_s", GC_WALL, GK_WALL, Vec3(-3.5f, 0, 8), 90, Vec3(3.2f, 2.8f, 0.5f), MAT_CONCRETE, dark);
    mk("gb_housing_n", GC_COVER, GK_BOX, Vec3(-5, 0, -5.4f), 0, Vec3(2, 2.4f, 2.8f), MAT_METAL, steel)->notes = "machine housing, breaks the mid-lane sightline";
    mk("gb_housing_s", GC_COVER, GK_BOX, Vec3(-5, 0, 5.4f), 0, Vec3(2, 2.4f, 2.8f), MAT_METAL, rust);
    mk("gb_jersey", GC_COVER, GK_JERSEY, Vec3(-11, 0, 0), 90, Vec3(3.2f, 1.0f, 0.6f), MAT_CONCRETE, conc);
    { auto* g = mk("gb_sandbags_n", GC_COVER, GK_SANDBAG_CLUSTER, Vec3(-5, 0, -10.5f), 180, Vec3(3, 1, 3), MAT_WHITE, Vec3(0.6f, 0.55f, 0.4f)); g->param = 0; }
    { auto* g = mk("gb_sandwall", GC_COVER, GK_SANDBAG_WALL, Vec3(-6, 0, 10.6f), 0, Vec3(3.5f, 0.8f, 0.4f), MAT_WHITE, Vec3(0.6f, 0.55f, 0.4f)); g->param = 3; }
    { auto* g = mk("gb_fence_n", GC_COVER, GK_FENCE, Vec3(-18, 0, -16.5f), 90, Vec3(10, 1.8f, 0.1f), MAT_METAL, steel); g->ops = { { 5, 7, 0, 1.8f } }; g->notes = "fence with a gap"; }
    { auto* g = mk("gb_chain_s", GC_COVER, GK_CHAINLINK, Vec3(-18, 0, 16.75f), 90, Vec3(9.5f, 2.2f, 0.06f), MAT_METAL, steel); g->ops = { { 4, 6, 0, 2.2f } }; }
    mk("gb_car", GC_COVER, GK_CAR, Vec3(-24, 0, -17), 0, Vec3(4.5f, 1.5f, 1.9f), MAT_METAL, Vec3(0.55f, 0.20f, 0.18f))->param = 0;
    mk("gb_barrel", GC_PROP, GK_BARREL, Vec3(-20, 0, -18.5f), 0, Vec3(0.6f, 0.9f, 0.6f), MAT_METAL, rust);
    {
        auto* g = mk("gb_house", GC_WALL, GK_HOUSE, Vec3(-8, 0, 15.5f), 0, Vec3(8, 3, 6), MAT_CONCRETE, tan);
        g->param = 1;
        g->ops = { { 2.0f, 3.4f, 0, 2.2f, 0 }, { 2.0f, 3.4f, 0, 2.2f, 3 }, { 1.6f, 3.0f, 1.0f, 2.2f, 2 }, { 3.0f, 5.0f, 1.0f, 2.2f, 1 } };
        g->notes = "footprint x -12..-4, z 12.5..18.5; 2 doors, 2 windows, roof";
    }
    mk("gb_win_w", GC_WINDOW, GK_WINDOW, Vec3(-12, 1.0f, 14.8f), 90, Vec3(1.4f, 1.2f, 0.3f), MAT_WHITE, glass);
    mk("gb_awning", GC_PROP, GK_AWNING, Vec3(-9.3f, 0, 12.5f), 270, Vec3(3, 2.5f, 1.4f), MAT_METAL, Vec3(0.30f, 0.45f, 0.35f))->flags = 0;
    { auto* g = mk("gb_stairs_w", GC_STAIRS, GK_STAIRS, Vec3(-13, 0, -15), 0, Vec3(2.4f, 3.0f, 1.2f), MAT_CONCRETE, conc); g->notes = "ground to bridge, 10 risers"; }
    size_t h1 = V.size();
    mirrorRange(V, h0, h1, MIR_X, "_m");
    // dom C is the mirror of A; nothing else to do. Cleanup: the mirrored ladder-less items are fine.
    return V;
}
