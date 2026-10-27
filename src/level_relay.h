#pragma once
// RELAY TOWER (level_relay.cpp / level_relay_test.cpp): build statistics and the manifest accessor shared with the map test.
#include "mapdef.h"
#include <vector>
struct RelayStats { int items = 0, colliders = 0, verts = 0, indices = 0, drawCalls = 0, stairFlights = 0, volumes = 0, ladders = 0; };
extern RelayStats g_relayStats;
std::vector<GeoItem> relayManifest();
