#pragma once
#include "level_kit.h"

// Surface colours for the active circuit, shared by the road and branch builders.
struct RaceTheme {
    Vec3 road,dusting,slick;       // asphalt tint, edge dusting, low-grip patches
    int runoffMat,outerMat,bankMat;
    Vec3 runoff,outer,bank;
};
const RaceTheme& raceTheme();
void buildCircuitBranches(LevelKit&);
// Everything on top of the terrain: road, branches, signs, gates.
void buildDeathRaceRoad(LevelKit&);
void buildCanyonScenery(LevelKit&);
