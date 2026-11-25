#pragma once
#include "math.h"
#include <vector>
struct MapDef;
class Game;
int christmasMapId();
void christmasDefine(MapDef&);
void buildChristmasLevel(Game&);
const std::vector<Vec3>& christmasShelters();
const std::vector<Vec3>& christmasSnowPiles();
const std::vector<Vec3>& christmasRoute();
const std::vector<Vec3>& christmasDistricts();
bool christmasInsideHouse(const Vec3&);
int runChristmasWorldTests(Game&);
