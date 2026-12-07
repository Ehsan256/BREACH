#pragma once
#include "math.h"
#include <array>
#include <map>
#include <string>

struct MapDef;
class Game;
constexpr int NC_LIFTS=2,NC_FLOORS=4,NC_PARTS=18,NC_ROOMS=3;
constexpr float NC_FLOOR_HEIGHT=4.f,NC_DOOR_TIME=.7f,NC_DWELL=2.f;
constexpr float NC_LIGHT_ON=5.f,NC_LIGHT_OFF=40.f;
enum NightLiftPhase { NC_OPEN, NC_CLOSING, NC_MOVING, NC_OPENING };
struct NightLift {
    int phase=NC_OPEN,floor=0,target=0,queue=0,trip=0;
    float began=0,from=0;
};
struct NightCityState {
    int map=-1,epoch=-1,sequence=0,seen=-1,firstCollider=-1;
    float clock=0,sync=0;
    std::array<float,NC_ROOMS> roomStarted{{-1,-1,-1}};
    std::array<int,NC_ROOMS> heardPower{{-1,-1,-1}};
    int vaultLift=-1,vaultLife=0;
    float vaultTime=0;
    Vec3 vaultFrom;
    std::array<NightLift,NC_LIFTS> lifts{};
    std::array<float,NC_LIFTS> previousHeight{},motorAt{};
    std::array<int,NC_LIFTS> heardPhase{{-1,-1}};
    struct Request { int life=0,serial=0;float at=-10; };
    std::map<int,Request> requests;
    int localRequest=0;
};
int nightCityMapId();
Vec3 nightCityLiftOrigin(int lift);
Vec3 nightCityLanding(int lift,int floor);
float nightCityLiftHeight(const NightLift& lift,float clock);
float nightCityLiftDoor(const NightLift& lift,float clock);
bool nightCityInCab(const Vec3& feet,int lift,float height,float margin=0);
const std::array<AABB,3>& nightCityLightRooms();
bool nightCityLightContains(const Vec3& feet);
int nightCityRoomAt(const Vec3& feet);
bool nightCityRoomPowered(float started,float clock);
float nightCityRoomRemaining(float started,float clock);
struct NightCityFlare { Vec3 pos,color;float radius; };
const std::array<NightCityFlare,17>& nightCityFlares();
void nightCityDefine(MapDef&);
void buildLevelNightCity(Game&);
