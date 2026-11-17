#pragma once
#include "math.h"
#include <vector>
struct RocketRiotCoverDef {
    Vec3 center,size;
    float health=180;
    Vec3 tint={.56f,.40f,.23f};
};
const std::vector<RocketRiotCoverDef>& rocketRiotCoverLayout();
struct RocketRiotCoverPiece {
    float health=180;
    int seq=0,stage=0,collider=-1;
    bool dirty=false;
};
struct RocketRiotCover {
    std::vector<RocketRiotCoverPiece> items;
    int map=-1,epoch=0;
    unsigned generation=0,revision=0;
    float sync=0,baseline=0,navDelay=0,soundTime=-100;
    bool navDirty=false;
};
