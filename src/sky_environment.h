#pragma once
#include <string>
#include <vector>

struct Shader;
// A periodic, deterministic linear noise field for the sky's four-octave cloud
// density. Coordinates repeat every 16 units; no simulation RNG is consumed.
float skyNoiseAt(float x,float y);
std::vector<unsigned char> makeSkyNoise(int size);
std::string loadSkyFragment(const char* legacy);
void prepareSkyEnvironment();
void bindSkyEnvironment(Shader& shader);
void releaseSkyEnvironment();
