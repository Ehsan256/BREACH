#pragma once
#include "math.h"
#include <array>

struct ShadowAtlasTile {int x=0,y=0,size=0;};
struct ShadowAtlasLayout {
    int count=0,width=0,height=0;
    std::array<ShadowAtlasTile,4> tiles{};
};
struct CascadedShadowFrame {
    int count=0;
    std::array<Mat4,4> matrices{};
    std::array<Vec4,4> rectangles{},sampling{}; // atlas scale/offset; world texel, depth scale, blend start, inverse resolution
    Vec4 splits,forward;
};
ShadowAtlasLayout shadowAtlasLayout(int quality);
bool shadowAtlasLayoutValid(const ShadowAtlasLayout& layout);
bool buildCascadedShadowFrame(const ShadowAtlasLayout& layout,const Vec3& camera,const Vec3& forward,const Vec3& up,
                             float tanHalfX,float tanHalfY,const Vec3& light,float farDistance,CascadedShadowFrame& output);
bool cascadedShadowCasterVisible(const CascadedShadowFrame& frame,int cascade,const Vec3& camera,const Vec3& light,
                                const Vec3& low,const Vec3& high,float receiverFloor);
