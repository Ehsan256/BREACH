#pragma once
// CLAMP YARD (key "shipment") entry points. The Game members are private (MapDefAccess is the friend), so the builder works on references.
#include "game.h"
#include "mapdef.h"
#include "traversal.h"
#include <functional>
#include <vector>

struct ShipmentCtx {
    std::vector<AABB>& colliders; std::vector<Lamp>& lamps; std::vector<Ramp>& ramps; Mesh* meshes; Traversal& trav;
    const Vec3& playerSpawn; const Vec3* enemySpawns; int enemyCount;
    std::function<void(int)> rebuild;      // perf baseline helper: rebuild(map) / rebuild(-1) = back to this map
};
void buildLevelShipment(ShipmentCtx& c);
void shipmentMapDef(MapDef& d, int id, void (*build)(Game&));
