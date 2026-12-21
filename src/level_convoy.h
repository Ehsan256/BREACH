#pragma once
// CONVOY AMBUSH dedicated map ("convoy" / AMBUSH PASS): the only map
// that authors a truck route. PvpRules::convoyAuthored + convoyRoute
// carry the smoothed centreline; the level builder paints the road
// ribbon from the same points, so the truck, the asphalt and the
// clearance test can never disagree about where the route runs.
struct MapDef;
class Game;
struct Vec3;
#include <vector>

int convoyMapId();
void convoyDefine(MapDef&);
void buildConvoyLevel(Game&);
// Authored waypoints (start depot -> finish depot) and the Catmull-Rom
// smoothed centreline the truck actually follows (~1,112 m).
const std::vector<Vec3>& convoyWaypoints();
std::vector<Vec3> convoySmoothedRoute();
float convoyRouteLength();
// Position at a route fraction, offset laterally (ambush zones/spawns).
Vec3 convoyRouteAt(float frac, float lateral);
// Checkpoint positions at 1/3 and 2/3 of the route (repair + marker).
Vec3 convoyCheckpointPos(int index);   // 0, 1
