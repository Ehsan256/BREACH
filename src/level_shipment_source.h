#pragma once
// mp_shipment: the original Call of Duty / Radiant map SOURCE, converted locally
// into BREACH-native geometry by tools/import_shipment.js.
//
// The public archive carries the Radiant brush work only — no BSP, no textures,
// no models — so the converter emits triangles tagged with BREACH MAT_* ids plus
// AABB collision, and this loader draws them with the engine's procedural PBR
// set. Like Pool Day, the imported data lives in assets/maps/mp_shipment/ and is
// not distributed: without it the map stays hidden and the registry skips it.
#include "mapdef.h"

bool shipmentSourceAssetsAvailable();
int shipmentSourceMapId();                 // registry id, or -1 when absent
void shipmentSourceFillDef(MapDef& def);
void shipmentSourceBuild(Game& game);
PvpRules shipmentSourceRules(const MapDef& def);
