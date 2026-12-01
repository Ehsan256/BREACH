// SHIPMENT - SOURCE: the original mp_shipment Radiant brush work, converted to
// engine data by tools/import_shipment.js (see level_shipment_source.h).
//
// Coordinate mapping performed by the converter: source inches * 0.0254, with
// the yard floor at y = 0, so the engine's implicit ground plane is the yard.
#include "level_shipment_source.h"
#include "level_kit.h"
#include "vegetation.h"
#include "pvp.h"
#include <fstream>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace {
// The imported payload is third-party data: it is git-ignored and optional.
const char* const kDir = "assets/maps/mp_shipment/";
const float kDeg = 3.14159265f / 180.0f;

// Source entity XY, converted. Y is the yard floor: the yard surface is the
// engine ground plane.
Vec3 XZ(float x, float z) { return Vec3(x, 0.0f, z); }

// The source archive ships two 1980s saloons as untextured `script_model`
// prefabs: the converter drops their box proxies, and these modelled wrecks
// take their place. `base` is the authored footprint centre, `yaw` is the
// source yaw + 90 degrees (the car mesh points down local +z, the prefab down
// source +x), and both bodies rest on the yard rather than the authored origin
// heights (0.05 m and 0.36 m), which floated them. The hatchback body is
// slightly longer than its source box, so it is nudged ~0.28 m to keep both
// authored ALPHA starts at (-16.62, 5.90) and (-12.20, 10.32) clear of it.
struct CornerCar { Vec3 base; float yaw; Vec3 body; };
const CornerCar kCornerCars[] = {
    { XZ(14.044f, 12.179f), 150.0f, Vec3(0.24f, 0.36f, 0.22f) },   // green sedan, +x/+z corner
    { XZ(-13.942f, 8.040f), 61.1f, Vec3(0.58f, 0.50f, 0.20f) },   // yellow hatch, -x corner
};

// Authored spawn tables, emitted by `node tools/import_shipment.js` (meta.json
// `spawns`). Yaw is the source entity yaw: 0 = +x, 90 = +z (south). Two FFA
// points were nudged a few decimetres by the converter: the engine collides
// axis-aligned boxes, so a yawed container's AABB is fatter than the container
// and covered the original point.
const Vec3 kTeamA[] = {
    XZ(-9.510f, 10.523f), XZ(-10.831f, 9.355f), XZ(-10.577f, 11.488f), XZ(-12.202f, 10.320f),
    XZ(-16.622f, 5.900f), XZ(-14.742f, 5.494f), XZ(-11.999f, 12.758f), XZ(-13.421f, 11.082f),
};
const Vec3 kTeamB[] = {
    XZ(9.703f, -15.687f), XZ(10.719f, -13.858f), XZ(11.938f, -12.741f), XZ(13.564f, -11.623f),
    XZ(14.986f, -10.201f), XZ(17.018f, -9.794f), XZ(14.859f, -18.278f), XZ(11.735f, -15.890f),
};
const Vec3 kFfa[] = {
    XZ(3.886f, 14.910f), XZ(-5.343f, 13.485f), XZ(-18.085f, 2.337f), XZ(-17.577f, -6.604f),
    XZ(16.967f, 2.134f), XZ(16.866f, -7.823f), XZ(-2.616f, -15.672f), XZ(4.013f, -18.669f),
};
const Vec3 kPlayer = XZ(0.0f, 6.909f);
const float kTeamAYaw = 42.0f * kDeg, kTeamBYaw = 220.0f * kDeg;
const float kFfaYaw[] = { 90.0f * kDeg, 180.0f * kDeg, 0.0f, 0.0f, 180.0f * kDeg, 180.0f * kDeg,
                          180.0f * kDeg, 0.0f };

// ------------------------------------------------------------------ binary reader
struct DiskVertex { Vec3 pos, normal; Vec2 uv; Vec3 color; };

template <class T> void read(std::ifstream& f, T& v) {
    if (!f.read(reinterpret_cast<char*>(&v), sizeof(T))) throw std::runtime_error("Truncated shipment world data");
}

template <class T> void readArray(std::ifstream& f, T* v, size_t n) {
    if (n && !f.read(reinterpret_cast<char*>(v), (std::streamsize)(n * sizeof(T))))
        throw std::runtime_error("Truncated shipment world data");
}

void loadWorld(LevelKit& k) {
    std::string dir = kDir;
    std::ifstream file(dir + "world.bin", std::ios::binary);
    if (!file) { dir = "../" + dir; file.open(dir + "world.bin", std::ios::binary); }
    if (!file)
        throw std::runtime_error("SHIPMENT SOURCE is not installed. Import the Radiant source with "
                                 "`node tools/import_shipment.js` into assets/maps/mp_shipment.");

    char magic[8];
    readArray(file, magic, 8);
    if (std::memcmp(magic, "SHIPW001", 8) != 0) throw std::runtime_error("Invalid " + dir + "world.bin (bad magic)");
    uint32_t materials = 0, revision = 0;
    read(file, materials);
    read(file, revision);
    if (revision != 1) throw std::runtime_error("Unsupported SHIPW revision " + std::to_string(revision));
    if (materials != MAT_COUNT) throw std::runtime_error("SHIPW material table does not match this build");

    static_assert(sizeof(DiskVertex) == 44, "SHIPW on-disk vertex layout must stay 44 bytes");
    std::vector<DiskVertex> disk;
    for (uint32_t m = 0; m < materials; m++) {
        uint32_t nv = 0, ni = 0;
        read(file, nv);
        read(file, ni);
        if (nv > 4000000u || ni > 12000000u || ni % 3u) throw std::runtime_error("Invalid SHIPW mesh size");
        MeshBuilder& b = k.mb[m];
        b.vertices.resize(nv);
        b.indices.resize(ni);
        disk.resize(nv);
        readArray(file, disk.data(), nv);
        readArray(file, b.indices.data(), ni);
        for (uint32_t v = 0; v < nv; v++) {
            const DiskVertex& d = disk[v];
            for (float value : { d.pos.x, d.pos.y, d.pos.z, d.normal.x, d.normal.y, d.normal.z,
                                 d.uv.x, d.uv.y, d.color.x, d.color.y, d.color.z })
                if (!std::isfinite(value) || std::fabs(value) > 1.0e6f)
                    throw std::runtime_error("Invalid SHIPW vertex");
            b.vertices[v] = { d.pos, d.normal, d.uv, d.color };
        }
        for (uint32_t index : b.indices)
            if (index >= nv) throw std::runtime_error("Invalid SHIPW triangle index");
    }

    uint32_t colliders = 0;
    read(file, colliders);
    if (colliders > 20000u) throw std::runtime_error("Invalid SHIPW collider count");
    for (uint32_t i = 0; i < colliders; i++) {
        float c[6];
        readArray(file, c, 6);
        for (float value : c)
            if (!std::isfinite(value) || std::fabs(value) > 1.0e6f) throw std::runtime_error("Invalid SHIPW collider");
        k.addCol({ std::min(c[0], c[3]), std::min(c[1], c[4]), std::min(c[2], c[5]) },
                 { std::max(c[0], c[3]), std::max(c[1], c[4]), std::max(c[2], c[5]) });
    }
    if (file.peek() != std::ifstream::traits_type::eof()) throw std::runtime_error("Trailing SHIPW data");
}

// Yard grass. The source floor is me_ground_drygrass_dec, so the imported map
// gets a deterministic field of straw tufts instead of the engine's bare
// ground plane. Everything here is decorative: it never enters collision,
// navigation or ballistics. The builder runs after loadWorld, so every tuft can
// skip the imported collider footprints and the authored spawn points.
void scatterYardGrass(const std::vector<AABB>& colliders) {
    if (!vegetationUseInstances()) return;
    const float x0 = -19.2f, x1 = 18.6f, z0 = -19.5f, z1 = 16.0f;   // arena interior, inset from the walls
    const float spacing = 1.15f, colPad = 0.18f, spawnClear = 1.35f;
    const Vec3* spawnSets[] = { kTeamA, kTeamB, kFfa, &kPlayer };
    const size_t spawnCounts[] = { std::size(kTeamA), std::size(kTeamB), std::size(kFfa), 1 };
    for (int ix = 0; x0 + ix * spacing <= x1; ix++) {
        for (int iz = 0; z0 + iz * spacing <= z1; iz++) {
            const unsigned seed = hashU(unsigned(ix) * 73856093u ^ unsigned(iz) * 19349663u ^ 0x5A17B00Du);
            // Thin the grid into irregular patches rather than a lawn.
            if (hashf(seed + 3) > 0.78f) continue;
            const float px = x0 + ix * spacing + (hashf(seed + 1) - 0.5f) * spacing * 0.85f;
            const float pz = z0 + iz * spacing + (hashf(seed + 2) - 0.5f) * spacing * 0.85f;
            bool skip = false;
            for (int s = 0; s < 4 && !skip; s++)
                for (size_t i = 0; i < spawnCounts[s]; i++) {
                    const float dx = px - spawnSets[s][i].x, dz = pz - spawnSets[s][i].z;
                    if (dx * dx + dz * dz < spawnClear * spawnClear) { skip = true; break; }
                }
            for (const AABB& c : colliders) {
                if (skip) break;
                if (c.mx.y > 0.25f && c.mn.y < 2.6f
                    && px > c.mn.x - colPad && px < c.mx.x + colPad
                    && pz > c.mn.z - colPad && pz < c.mx.z + colPad) skip = true;
            }
            if (skip) continue;
            const float pick = hashf(seed + 4);
            const VegetationKind kind = pick < 0.60f ? VEG_DRY_GRASS : (pick < 0.88f ? VEG_GRASS : VEG_TALL_GRASS);
            const float size = 0.34f + 0.42f * hashf(seed + 5);
            vegetationAdd(kind, Vec3(px, 0.0f, pz), size, seed + 6);
        }
    }
}
}   // namespace

bool shipmentSourceAssetsAvailable() {
    for (const char* prefix : { "assets/maps/mp_shipment/", "../assets/maps/mp_shipment/" })
        if (std::ifstream(std::string(prefix) + "world.bin", std::ios::binary)) return true;
    return false;
}

int shipmentSourceMapId() {
    const MapDef* def = mapDefByKey("mp_shipment");
    return def ? def->id : -1;
}

void shipmentSourceFillDef(MapDef& d) {
    d.key = "mp_shipment";
    d.name = "SHIPMENT - SOURCE";
    d.hidden = !shipmentSourceAssetsAvailable();
    // Arena walls: x -19.4..18.8, z -19.7..16.2. Kept a hair inside the collision
    // hull so the maptest 1 m spawn inset passes for the corner FFA points.
    d.bounds = { -19.5f, -19.9f, 18.9f, 16.3f };
    // Bright overcast dockside: soft sun, cool haze over the harbour.
    d.light = { Vec3(0.68f, 0.72f, 0.76f), 0.0045f, normalize(Vec3(-0.45f, 0.80f, 0.40f)),
                Vec3(1.10f, 1.07f, 1.00f), Vec3(0.30f, 0.32f, 0.35f), 0.0f, false, 4, 1.0f, 6.0f, 0.8f };
    d.playerSpawn = kPlayer;
    d.teamA.assign(std::begin(kTeamA), std::end(kTeamA));
    d.teamB.assign(std::begin(kTeamB), std::end(kTeamB));
    d.ffaSpawns.assign(std::begin(kFfa), std::end(kFfa));
    // LAN pairs ALPHA/BRAVO and then alternates the same authored starts.
    for (int i = 0; i < 9; i++) d.lanSpawns[i] = (i % 2) ? d.teamB[i / 2] : d.teamA[i / 2];
    d.lanSpawns[1] = d.teamB[0];      // primary opposition: the enemies' own start
    d.modes = MM_DEATHMATCH | MM_PRACTICE | MM_TDM | MM_FFA;
    d.meta = { "amb_shipment_port_gulls_cranes", "thumb_shipment_source",
               "The original mp_shipment brush work: container lanes, tight corners and a walled perimeter.",
               "source|container|yard|day|pvp" };
}

void shipmentSourceBuild(Game& g) {
    LevelKit k(g.colliders, g.lamps, g.ramps);
    loadWorld(k);
    for (const CornerCar& c : kCornerCars)
        k.car(c.base, c.yaw * kDeg, c.body, true, 0);
    scatterYardGrass(g.colliders);   // after the colliders load, before AO/chunk baking
    k.finish(g.levelMeshes);      // uploads meshes, bakes AO, builds chunks and the ballistic world
}

PvpRules shipmentSourceRules(const MapDef& d) {
    PvpRules r;
    r.modeMask = (1u << PVP_TDM) | (1u << PVP_FFA) | (1u << PVP_KC) | (1u << PVP_KNIVES);
    r.scoreLimit[PVP_TDM] = 75; r.scoreLimit[PVP_FFA] = 30;
    r.timeLimit[PVP_TDM] = 600; r.timeLimit[PVP_FFA] = 600;
    r.protectTime = 2.0f; r.respawnDelay = 2.0f; r.dangerRadius = 7.0f; r.losRange = 55.0f;
    for (const Vec3& p : d.teamA) r.team[0].push_back({ p, kTeamAYaw });
    for (const Vec3& p : d.teamB) r.team[1].push_back({ p, kTeamBYaw });
    for (size_t i = 0; i < d.ffaSpawns.size(); i++)
        r.ffa.push_back({ d.ffaSpawns[i], i < std::size(kFfaYaw) ? kFfaYaw[i] : 0.0f });
    r.fallback = r.ffa;
    std::string err;
    if (!pvpValidateRules(r, err)) logLine("[shipment-source] PvpRules check FAILED: %s", err.c_str());
    else logLine("[shipment-source] PvpRules check ok (id %d)", d.id);
    return r;
}
