#pragma once
#include "mapdef.h"

struct LevelKit;
std::vector<GeoItem> siroccoManifest();
void siroccoGeometry(LevelKit& kit);
void siroccoFillDef(MapDef& def);
PvpRules siroccoRules(const MapDef& def);
int runSiroccoTests(Game& game);
