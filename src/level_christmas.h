#pragma once
#include "math.h"
#include <vector>
struct MapDef;
struct LevelKit;
class Game;
int christmasMapId();
int cookieLandMapId();
int snowInfectionMapId();
bool christmasSnowMap(int map);
void snowInfectionDefine(MapDef&);
void buildChristmasSnowLayout(LevelKit&,bool arena,bool race=false);
void buildSnowInfectionLevel(Game&);
void cookieLandDefine(MapDef&);
void buildCookieLandLayout(LevelKit&);
void buildCookieLandLevel(Game&);
const std::vector<Vec3>& cookieLandSpawns();
void christmasDefine(MapDef&);
void buildChristmasLevel(Game&);
const std::vector<Vec3>& christmasShelters();
const std::vector<Vec3>& christmasSnowPiles();
const std::vector<Vec3>& christmasRoute();
const std::vector<Vec3>& christmasKingdomRoute();
const std::vector<int>& christmasPortalColliders();
const std::vector<Vec3>& christmasDistricts();
bool christmasInsideHouse(const Vec3&);
// The visible mountain faces also own movement, ground and sight collision.
void christmasMountainsReset();
void christmasMountainAdd(const std::vector<Vec3>& rim,const Vec3& peak,float base);
float christmasMountainSupport(float x,float z,float radius=0,Vec3* normal=nullptr);
bool christmasMountainBlocked(float x,float z,float feetY,float radius,float stepHeight);
bool christmasMountainRay(const Vec3& origin,const Vec3& direction,float range,float& distance,Vec3& normal);
int runChristmasWorldTests(Game&);
