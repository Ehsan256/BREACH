#pragma once
// ---------------------------------------------------------------------------
// traversal.h / traversal.cpp - ladders, kill / fall volumes, per-collider pass-through flags, water planes, low debris.
// Everything is data on Game::trav (cleared by buildLevel next to colliders/ramps); a level builder fills it after
// colliders.clear() and before buildCollisionGrid(). With nothing registered every hook is a no-op, so the existing maps
// behave exactly as before.
//
// COLLIDER FLAGS (AABB::flags, ColFlag in math.h). A SET bit means the collider does NOT stop that thing; 0 = solid for all.
//   CF_NO_PLAYER  walkers (player + AI) walk through it (moveCircle / circleBlocked / groundHeightAt / ceilingHeightAt)
//   CF_NO_BULLET  rayWorld (bullets, melee traces, grenade-free hitscan) passes through
//   CF_NO_VISION  lineOfSight (AI sight) passes through
//   CF_NO_NAV     the nav planner ignores the box when it builds the graph
//   CF_DEBRIS     with a box up to DEBRIS_MAX_H (0.45 m) tall: never blocks a capsule, on the ground or in the air
// Presets (use `box.flags = CFP_...`):
//   CFP_GLASS_SOLID    see-through, stops player + bullets (default window pane)
//   CFP_GLASS_SHOOT    see-through, stops the player, bullets fly through (shatter-free "shoot through" glass)
//   CFP_CHAINLINK      stops the player (and the nav), bullets and sight pass
//   CFP_VISION_ONLY    stops sight only (e.g. a hanging tarp / foliage screen that the player walks through)
//   CFP_DEBRIS         low clutter (use Traversal::addDebris)
//
// LADDERS: Traversal::addLadder(base, top, dir, width, lip)
//   base.x/z = point on the wall face the ladder hangs on, base.y = bottom rung height, top = height of the top landing,
//   dir = direction the climber FACES (towards the wall): 0 +X, 1 -X, 2 +Z, 3 -Z, lip = wall thickness at the top (m).
//   The wall itself is an ordinary collider. Mount: face the ladder, within ~0.8 m of the wall, hold FORWARD (or from the
//   top landing: back off the edge with BACK facing the wall / walk onto it with FORWARD facing away). W/S climb, jump kicks
//   off backwards, crouch halves the speed. Reaching the top eases the player onto the landing (first free spot behind the
//   lip, checked with the real capsule) so there is nothing to snag on; with no valid landing the climber just stops at the top.
// KILL VOLUMES: addKillVolume(box, dps) dps <= 0 kills instantly; death cause "FELL" (kill feed). Players and enemies.
//   addSafetyFloor(region, y): kills anything whose feet are below y inside the xz region (open edge / void under catwalks).
// SWIMMING (water.cpp): water deeper than SWIM_DEPTH (surfaceY - floorY >= 1.3) is swum: buoyancy holds the head above the surface, jump = up, crouch = dive,
//   sprint drains stamina, 20 s of air under the surface, then drowning damage. Splash on entry / exit. Nav treats deep cells as blocked.
// WATER: addWater(x0,z0,x1,z1, surfaceY, floorY, slow, stepSnd) - visual-only plane (never collides, rays ignore it).
//   Feet below surfaceY: walk speed * slow (1 = off), footsteps use stepSnd (SoundId, -1 = normal surface sound).
//   Renderers read Traversal::waters to draw the surface.
// ---------------------------------------------------------------------------
#include "math.h"
#include <vector>
#include <algorithm>
#include <string>

enum ColFlagPreset : unsigned char {
    CFP_NONE = 0,
    CFP_GLASS_SOLID = CF_NO_VISION,
    CFP_GLASS_SHOOT = CF_NO_VISION | CF_NO_BULLET,
    CFP_CHAINLINK = CF_NO_VISION | CF_NO_BULLET,
    CFP_VISION_ONLY = CF_NO_PLAYER | CF_NO_BULLET | CF_NO_NAV,
    CFP_DEBRIS = CF_DEBRIS
};

struct Ladder {
    Vec3 pos;                // wall-face point, y = bottom of the climb
    float top = 3.0f;        // height of the top landing
    int dir = 0;             // direction the climber faces: 0 +X, 1 -X, 2 +Z, 3 -Z
    float width = 0.9f;
    float lip = 0.3f;        // wall thickness at the top (landing starts behind it)
};

struct KillVolume {
    AABB box;
    float dps = 0.0f;        // <= 0: instant kill
};

struct WaterPlane {
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0;
    float surfaceY = 0.0f, floorY = 0.0f;
    float slow = 1.0f;       // walk speed multiplier while the feet are under the surface
    int stepSnd = -1;        // SoundId for footsteps in it, -1 = keep the surface sound
};

struct Traversal {
    std::vector<Ladder> ladders;
    std::vector<KillVolume> kills;
    std::vector<WaterPlane> waters;

    // runtime state
    int onLadder = -1;
    float mountCd = 0.0f, forceDown = 0.0f, killTick = 0.0f;
    float speedMul = 1.0f;
    std::string cause;       // pending death cause for killPlayer ("FELL")
    std::string lastCause;   // last cause that killed / hurt something (tests, HUD)

    void clear() { ladders.clear(); kills.clear(); waters.clear(); onLadder = -1; mountCd = forceDown = killTick = 0.0f; speedMul = 1.0f; cause.clear(); lastCause.clear(); }
    std::string takeCause() { std::string s; s.swap(cause); return s; }

    int addLadder(const Vec3& base, float top, int dir, float width = 0.9f, float lip = 0.3f) {
        Ladder l; l.pos = base; l.top = top; l.dir = dir; l.width = width; l.lip = lip;
        ladders.push_back(l);
        return (int)ladders.size() - 1;
    }
    void addKillVolume(const AABB& box, float dps = 0.0f) { KillVolume k; k.box = box; k.dps = dps; kills.push_back(k); }
    // anything whose feet are below `y` inside the xz rectangle dies ("FELL"): put it under an unfinished edge / outside the map
    void addSafetyFloor(float x0, float z0, float x1, float z1, float y) {
        addKillVolume(AABB{Vec3(std::min(x0, x1), -1000.0f, std::min(z0, z1)), Vec3(std::max(x0, x1), y, std::max(z0, z1))});
    }
    void addWater(float x0, float z0, float x1, float z1, float surfaceY, float floorY, float slow = 1.0f, int stepSnd = -1) {
        WaterPlane w; w.x0 = std::min(x0, x1); w.x1 = std::max(x0, x1); w.z0 = std::min(z0, z1); w.z1 = std::max(z0, z1);
        w.surfaceY = surfaceY; w.floorY = floorY; w.slow = slow; w.stepSnd = stepSnd;
        waters.push_back(w);
    }
    const WaterPlane* waterAt(const Vec3& feet) const {
        for (const WaterPlane& w : waters)
            if (feet.x >= w.x0 && feet.x <= w.x1 && feet.z >= w.z0 && feet.z <= w.z1 && feet.y < w.surfaceY - 0.02f && feet.y >= w.floorY - 0.5f) return &w;
        return nullptr;
    }
    // deep water volume (surface - floor >= 1.3 m): swimming territory, the nav planner treats every level below surface + 0.6 m inside it as blocked
    static constexpr float SWIM_DEPTH = 1.0f;
    bool deepAt(float x, float z, float feetY) const {
        for (const WaterPlane& w : waters)
            if (x >= w.x0 && x <= w.x1 && z >= w.z0 && z <= w.z1 && feetY < w.surfaceY + 0.6f && w.surfaceY - w.floorY >= SWIM_DEPTH + 0.3f) return true;   // any walkable level up to the surface (the nav grid assumes a y = 0 ground plane everywhere)
        return false;
    }
    // the ground under a deep water volume is its floorY (groundHeightAt's base plane is y = 0 everywhere else)
    float sunkenFloorAt(float x, float z) const {
        float f = 0.0f;
        for (const WaterPlane& w : waters)
            if (x >= w.x0 && x <= w.x1 && z >= w.z0 && z <= w.z1 && w.surfaceY - w.floorY >= SWIM_DEPTH + 0.3f) f = std::min(f, w.floorY);
        return f;
    }
    bool waterStepSound(const Vec3& feet, int& snd) const {
        const WaterPlane* w = waterAt(feet);
        if (!w || w->stepSnd < 0) return false;
        snd = w->stepSnd;
        return true;
    }
};

// low clutter that never snags: sets CF_DEBRIS (honoured for boxes <= DEBRIS_MAX_H tall; taller ones stay solid)
inline AABB debrisBox(const Vec3& mn, const Vec3& mx, int mat = -1) { AABB b{mn, mx}; b.mat = mat; b.flags = CF_DEBRIS; return b; }
