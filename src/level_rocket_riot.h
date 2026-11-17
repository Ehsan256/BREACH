#pragma once
#include "math.h"
#include <vector>
struct MapDef;
class Game;
int rocketRiotMapId();
void rocketRiotDefine(MapDef&);
const std::vector<Vec3>& rocketRiotZones();
int runRocketRiotArenaTests(Game&);
