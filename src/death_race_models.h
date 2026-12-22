#pragma once
#include "game.h"
// The Ravager / Warden meshes (death_race_models.cpp).
struct RaceModel { Mesh body,roof,headrest,trim,rubber,lights,tail,wheel,rim,seat,panels[4],scars[4];bool ready=false; };
RaceModel& deathRaceModel(int team);
// Shared pickup silhouettes and colours (death_race_render.cpp / death_race_hud.cpp).
Vec3 deathRacePickupColor(int kind);
