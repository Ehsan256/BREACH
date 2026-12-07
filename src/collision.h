#pragma once
// ---------------------------------------------------------------------------
// collision.h / collision.cpp - world collision, vertical world, hitboxes.
//
// WORLD MODEL
//   * Game::colliders (std::vector<AABB>) - solid boxes, walkable on their top face.
//   * Game::ramps     (std::vector<Ramp>)  - solid wedges, walkable on the slope.
//   * The ground plane is y = 0 (rays use y = 0.01 as before).
//   After the level geometry is filled, Game::buildLevel() calls buildCollisionGrid()
//   (a 2D uniform grid used by rayWorld / lineOfSight / moveCircle / groundHeightAt).
//   If you add/remove colliders or ramps afterwards, call buildCollisionGrid() again.
//   NOTE FOR THE LEVEL AGENT: buildLevel() must clear `ramps` together with
//   `colliders` (ramps.clear()) before the level builders run.
//
// RAMPS (level agent)
//   Game::ramps.push_back(Ramp{ pos, size, dir, rise })   - or Game::addRamp(...)
//     pos  : x/z = centre of the footprint, y = height of the LOW edge (usually 0)
//     size : size.x = footprint extent along world X, size.z = along world Z
//            (size.y is ignored)
//     dir  : direction of ASCENT:  0 = +X, 1 = -X, 2 = +Z, 3 = -Z
//     rise : height gained from the low edge to the high edge (metres)
//   The solid is a wedge (vertical walls on the 3 sides + the vertical high end,
//   sloped top). Players/enemies walk up the slope, rays hit the wedge.
//   The MESH is NOT generated here: draw the slope yourself (e.g. a rotated box)
//   in the level builder using the same numbers. Max walkable slope is
//   about rise/length < 1.2 (step height 0.5 m over a 0.36 m radius).
//
// STAIRS / CRATES
//   Any collider whose top is within STEP_HEIGHT (0.5 m) of the feet can be walked
//   onto (stairs = a row of boxes each <= 0.5 m higher than the previous one).
//   Taller boxes block; jump onto them (jump apex ~1.05 m, locomotion.h) or mantle.
//
// ENEMY AI AGENT
//   Enemy y must follow the ground:  after moving an enemy call
//       settleOnGround(e.pos, 0.34f, dt);      // smooth snap up / fall down
//   (or  e.pos.y = groundHeightAt(e.pos.x, e.pos.z, 0.34f, e.pos.y);  for an instant snap)
//   instead of  e.pos.y = 0;  - both in enemyThink and in updateEnemies.
//
// HITBOXES
//   rayEnemy tests head sphere, neck, chest, abdomen, upper/lower arms, thighs and
//   shins in the enemy's local frame (feet at e.pos, forward = -z rotated by e.yaw,
//   same as drawEnemyParts). Multipliers: head 2.6, neck 1.5, chest/abdomen 1.0,
//   limbs 0.7. Dead enemies are skipped.
// ---------------------------------------------------------------------------
#include "math.h"
#include <vector>
#include <cstdint>

static const float STEP_HEIGHT = 0.5f;        // max step-up for walking entities
static const float AIR_STEP_HEIGHT = 0.12f;   // mantle tolerance while airborne
static const float DEBRIS_MAX_H = 0.45f;      // CF_DEBRIS colliders up to this tall never block a walker, grounded or airborne (traversal.h)
static const float DEBRIS_STEP = 0.46f;

struct Ramp {
    Vec3 pos;            // x/z centre of the footprint, y = low edge height
    Vec3 size;           // x/z footprint extents (y ignored)
    int dir = 0;         // ascent direction: 0 +X, 1 -X, 2 +Z, 3 -Z
    float rise = 1.0f;   // height gain low edge -> high edge
    int mat = -1;        // surface material (MatId) for step / impact sounds, -1 = unknown

    float length() const { return (dir < 2) ? size.x : size.z; }
    // footprint box (y from low edge to top of the high end)
    AABB bounds() const {
        return { Vec3(pos.x - size.x * 0.5f, pos.y, pos.z - size.z * 0.5f),
                 Vec3(pos.x + size.x * 0.5f, pos.y + (rise > 0 ? rise : 0.0f), pos.z + size.z * 0.5f) };
    }
    // ascent unit vector in xz
    void ascent(float& dx, float& dz) const {
        dx = dir == 0 ? 1.0f : (dir == 1 ? -1.0f : 0.0f);
        dz = dir == 2 ? 1.0f : (dir == 3 ? -1.0f : 0.0f);
    }
    // parameter along ascent for a world xz point (0 at low edge .. length at high edge)
    float along(float x, float z) const {
        float dx, dz; ascent(dx, dz);
        return (x - pos.x) * dx + (z - pos.z) * dz + length() * 0.5f;
    }
    // surface height at a point inside the footprint
    float heightAtAlong(float s) const { return pos.y + rise * (s / length()); }
};

// SURFACES (footsteps / bullet impacts): AABB::mat and Ramp::mat carry the level material of every collider the
// LevelKit builds; ground planes register zones (surfZoneAdd, called by LevelKit::plane). Game::surfaceKindAt()
// resolves a point to a SurfKind; Game::surfaceAt() / stepSoundAt() map that to SND_IMPACT_* / SND_STEP_* ids.
enum SurfKind { SURF_GROUND = 0, SURF_ASPHALT, SURF_CONCRETE, SURF_METAL, SURF_WOOD, SURF_SAND, SURF_COUNT };
void surfZonesReset();
void surfZoneAdd(float cx, float cz, float sx, float sz, int mat, float y = 0.0f);

// Ray vs wedge. Entry distance > 0 (like rayAABB with tmin = 0). Returns normal at entry.
bool rayRamp(const Vec3& ro, const Vec3& rd, const Ramp& r, float& tEnter, Vec3& normal);

// Uniform 2D grid over colliders (ids 0..nBoxes-1) and ramps (ids nBoxes..).
struct CollisionGrid {
    bool valid = false;
    float minX = 0, minZ = 0, maxX = 0, maxZ = 0;
    float cell = 2.0f, inv = 0.5f;
    int nx = 0, nz = 0;
    int nBoxes = 0;
    std::vector<int> cellStart;   // CSR, size nx*nz+1
    std::vector<int> items;
    mutable std::vector<uint32_t> mark;   // per item mailbox (avoid retesting multi-cell items)
    mutable uint32_t stamp = 0;
    mutable std::vector<int> scratch;
    // Moving geometry is tested on every query; its x/z cell membership can
    // change without rebuilding the static map's grid or triangle BVH.
    std::vector<int> dynamic;
};

// ---- C6: fall damage, tuned against the level geometry ----
// Landing speed v = sqrt(2 * g * drop), g = 20 m/s^2 (game_update.cpp). Safe up to FALL_SAFE_SPEED = 13 m/s = 4.2 m drop, so:
//   a full indoor floor (4.0 m), every stair flight (max rise 3.2 m) and a mezzanine / container jump (2.6-2.8 m) are free,
//   a 5.2 m roof drop = 14.3 m/s = 10 hp, 6 m = 15.5 m/s = 20 hp, 8 m (indoor roof slab) = 17.9 m/s = 39 hp, 10 m = 56 hp, 12 m = 71 hp,
//   and 100 hp needs 25.5 m/s = 16 m: no walkable spot in any map is that high, so a fall never kills outright from a roof.
// Unchanged from the shipped values; the numbers above are asserted in settings_test.cpp against the real map geometry.
static const float FALL_SAFE_SPEED = 13.0f;
static const float FALL_DMG_PER_MS = 8.0f;
inline float fallDamage(float impactSpeed) { return impactSpeed > FALL_SAFE_SPEED ? (impactSpeed - FALL_SAFE_SPEED) * FALL_DMG_PER_MS : 0.0f; }

// ---- C2: mantle / vault ----
static const float MANTLE_MAX_H = 1.25f;      // highest ledge (above the feet) that can be mantled: waist-high cover, car trunks / hoods (~1 m)
static const float MANTLE_TIME = 0.50f;       // seconds the climb takes (legacy constant; Game uses mantleDuration)
static const float MANTLE_HIGH_H = 2.0f;      // M5: modern movement only, and only onto a ledge wide enough to stand on
inline float mantleDuration(float rise) { float k = rise < 0.0f ? 0.0f : (rise > 1.25f ? 1.0f : rise / 1.25f); return 0.36f + 0.16f * k; }   // faster than the old flat 0.5 s, scales with the ledge height
