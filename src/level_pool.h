#pragma once
#include "mapdef.h"

bool poolAssetsAvailable();
int poolMapId();
void poolFillDef(MapDef& def);
void poolAddWater(Traversal& traversal);
PvpRules poolRules(const MapDef& def);
int runPoolTests(Game& game);
