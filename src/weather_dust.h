#pragma once
#include "weather.h"
bool weatherDustPrepare();
bool weatherDustDraw(int mapIdx,int quality,float time,float amount,const Vec3& tint,const WeatherView& view);
void weatherDustRelease();
