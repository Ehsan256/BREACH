#pragma once
#include "math.h"
#include <vector>

struct WeatherView {Mat4 vp;Vec3 camera,right,up;bool tonemap=false;};
struct WeatherMote {Vec3 position;float radius=0,opacity=0;};
float weatherFogMul(int mapIdx,int quality);
float weatherWet(int mapIdx,int quality);
Vec3 weatherWind(int mapIdx,float time);
Vec3 weatherWindTravel(int mapIdx,float time);
std::vector<WeatherMote> weatherDustMotes(int mapIdx,int quality,float time,const Vec3& camera,float amount);
void weatherPrepare(int mapIdx,int quality);
void weatherDraw(int mapIdx,int quality,float time,float aspect,const Vec3& ambient,const WeatherView& view);
void weatherRelease();
