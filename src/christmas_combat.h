#pragma once
#include "math.h"
#include <array>

// Christmas firearms use the existing authenticated mode-input transport.
// Their ammunition is deliberately separate from the unrestricted Hunt kit.
constexpr int CHRISTMAS_COOKIE_WEAPON=-30;
constexpr float CHRISTMAS_COOKIE_DAMAGE=60.f;
struct ChristmasGunDef { const char* name; int capacity,reserve; float interval,reload,spread; };
inline const ChristmasGunDef& christmasGun(int gun){
    static const ChristmasGunDef guns[3]={
        {"GINGERBREAD BLASTER",10,30,.34f,1.5f,.007f},
        {"CANDY CANE REPEATER",16,32,.14f,1.9f,.024f},
        {"MARSHMALLOW LAUNCHER",4,12,1.1f,2.25f,.004f}};
    return guns[gun>=1&&gun<=3?gun-1:0];
}
struct ChristmasGunPickup { Vec3 pos; int gun; };
inline const std::array<ChristmasGunPickup,6>& christmasGunPickups(){
    static const std::array<ChristmasGunPickup,6> pickups={{{{-7,0,544},1},{{7,0,549},2},{{-5,0,559},3},{{6,0,565},1},{{-5,0,568},2},{{7,0,555},3}}};
    return pickups;
}
