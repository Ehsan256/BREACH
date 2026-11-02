#pragma once
#include "mapdef.h"

struct LevelKit;
void siroccoFillDef(MapDef& def);
PvpRules siroccoRules(const MapDef& def);
int runSiroccoTests(Game& game);
