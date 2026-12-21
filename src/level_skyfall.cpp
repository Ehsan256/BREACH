// SKYFALL arena: a small railless platform high above a kill fog.
// Ring-outs are host-checked in new_modes_game.cpp (pos.y < platformY - 4);
// the fog plane below is visual only, nobody lands on it.
#include "game.h"
#include "level_kit.h"
#include "level_skyfall.h"
#include "new_modes.h"
#include <cmath>

int skyfallMapId() { return 36; }   // appended at the end of the map registry

void buildSkyfallLevel(Game& g) {
    LevelKit k(g.colliders, g.lamps, g.ramps);
    k.rngState = 0x51F411u;
    const float top = newmodes::SKY_PLATFORM_Y;
    const Vec3 steel(.32f, .38f, .46f), deck(.45f, .52f, .60f), trim(.95f, .62f, .18f);
    // Main slab: 28x28, top face at platform height, no rails.
    k.box(MAT_PAINTED_METAL, {0, top - .5f, 0}, {28, 1, 28}, deck, true, 3);
    // Edge trim so the rim reads at speed (visual only, flush with the deck).
    for (int s : {-1, 1}) {
        k.box(MAT_WHITE, {0, top + .01f, s * 13.7f}, {28, .04f, .6f}, trim, false, 1);
        k.box(MAT_WHITE, {s * 13.7f, top + .01f, 0}, {.6f, .04f, 28}, trim, false, 1);
    }
    // Centre ring marking.
    k.box(MAT_WHITE, {0, top + .01f, 0}, {6, .04f, .5f}, Vec3(.9f, .92f, .9f), false, 1);
    k.box(MAT_WHITE, {0, top + .01f, 0}, {.5f, .04f, 6}, Vec3(.9f, .92f, .9f), false, 1);
    // Four low cover blocks: break Flint-Knock lines, give the dropkick
    // something to pin people against - and something to be knocked off.
    for (int sx : {-1, 1}) for (int sz : {-1, 1})
        k.box(MAT_CONCRETE, {sx * 7.f, top + .6f, sz * 7.f}, {3.2f, 1.2f, 1.2f}, steel, true, 2);
    // Support spire below the deck and a hanging keel (visual only).
    k.cyl(MAT_METAL, {0, 0, 0}, 1.6f, top - 1, steel, false, 12);
    k.box(MAT_PAINTED_METAL, {0, top - 2.2f, 0}, {10, 1.4f, 10}, steel, false, 2);
    // Kill fog far below: a dark sea the platform floats over.
    k.plane(MAT_ASPHALT, {0, 0, 0}, 320, 320, Vec3(.10f, .13f, .20f), 6, 1.5f);
    // Corner beacons so the rim is visible in peripheral vision.
    for (int sx : {-1, 1}) for (int sz : {-1, 1}) {
        k.cyl(MAT_METAL, {sx * 13.4f, top, sz * 13.4f}, .12f, 2.2f, steel, false, 8);
        k.box(MAT_WHITE, {sx * 13.4f, top + 2.35f, sz * 13.4f}, {.34f, .3f, .34f},
              Vec3(2.2f, 1.1f, .35f), false, 1);
        k.lamps.push_back({{sx * 13.4f, top + 2.4f, sz * 13.4f}, {1.0f, .72f, .42f}});
    }
    k.finish(g.levelMeshes);
}

void skyfallDefine(MapDef& d) {
    d.key = "skyfall"; d.name = "SKYFALL PLATFORM"; d.build = buildSkyfallLevel;
    d.bounds = {-16, -16, 16, 16}; d.modes = MM_TDM | MM_PRACTICE;
    d.light = {{.42f, .52f, .68f}, .0022f, normalize(Vec3(-.4f, .8f, .35f)),
               {1.05f, .95f, .82f}, {.32f, .38f, .46f}, 0, false, 6, 1, 16, 1};
    d.meta = {"amb_highrise_wind_height", "thumb_skyfall",
              "A railless platform over the fog. Flint-Knock, dropkick, ring-out.",
              "skyfall|ring-out|platform"};
    const float top = newmodes::SKY_PLATFORM_Y;
    for (int i = 0; i < 12; i++) {
        const float a = 2 * PI * i / 12.f;
        Vec3 p{std::sin(a) * 10.5f, top, std::cos(a) * 10.5f};
        d.ffaSpawns.push_back(p);
        (i % 2 ? d.teamB : d.teamA).push_back(p);
    }
    d.playerSpawn = d.ffaSpawns[0];
    for (int i = 0; i < 9; i++) d.lanSpawns[i] = d.ffaSpawns[i];
    PvpRules r;
    r.skyfallAuthored = true;
    r.modeMask = 1u << PVP_SKYFALL;
    r.dangerRadius = 6; r.losRange = 60; r.protectTime = 2.0f; r.respawnDelay = 2;
    r.timeLimit[PVP_SKYFALL] = newmodes::SKY_TIME;
    r.scoreLimit[PVP_SKYFALL] = newmodes::SKY_TARGET;
    for (int i = 0; i < 12; i++) {
        const Vec3& p = d.ffaSpawns[i];
        const float yaw = std::atan2(p.x, p.z);   // face the centre
        r.ffa.push_back({p, yaw});
        r.team[i % 2].push_back({p, yaw});
    }
    r.fallback = r.ffa;
    pvpRegisterRules(d.id, r);
}
