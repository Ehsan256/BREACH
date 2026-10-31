#pragma once
#include "math.h"
#include <vector>
struct UnityVehicle { Vec3 position,color;float yaw,width,length,height;int kind,wreck;unsigned start[7]{},count[7]{}; };
extern std::vector<UnityVehicle> g_unityVehicles;
