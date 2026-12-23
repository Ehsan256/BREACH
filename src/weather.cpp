// Weather is removed: no rain, snow or dust over the screen, no wet shine and no extra haze, on any map or graphics
// quality. These stay as neutral stubs so the renderer keeps one place for them. Foliage and cloud drift is weather_dust.cpp.
#include "weather.h"

float weatherFogMul(int, int) { return 1.0f; }
float weatherWet(int, int) { return 0.0f; }
void weatherPrepare(int, int) {}
void weatherDraw(int, int, float, float, const Vec3&, const WeatherView&) {}
void weatherRelease() {}
