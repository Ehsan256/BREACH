#pragma once
#include "math.h"
#include <array>
#include <string>

struct VegetationFrame;
// All members use complete 16-byte slots; avoid driver-dependent vec3 padding.
struct alignas(16) FrameConstants {
    Vec4 lightDirection,lightColor,ambient,viewTime,fog;
    Mat4 shadowVP;
    Vec4 shadowInfo;
    std::array<int,4> flags{},counts{};
    std::array<Vec4,12> pointPositions{},pointColors{};
    Vec4 spotPositionIntensity,spotDirection;
    Vec4 iblParameters;
    std::array<Vec4,9> iblCoefficients{};
    std::array<Mat4,4> cascadeMatrices{};
    std::array<Vec4,4> cascadeRectangles{},cascadeSampling{};
    Vec4 cascadeSplits,cascadeForward;
};
FrameConstants buildFrameConstants(const VegetationFrame& frame);
std::string frameConstantsShaderSource(const char* source);
bool frameConstantsAttach(unsigned program);
bool frameConstantsBound(unsigned program);
bool frameConstantsReady();
void frameConstantsDisable();
void frameConstantsForget(unsigned program);
void frameConstantsUpdate(const VegetationFrame& frame);
void frameConstantsRelease();
