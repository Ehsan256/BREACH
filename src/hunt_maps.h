#pragma once
#include "hunt.h"
#include "collision.h"

enum HuntDeviceKind { HD_SUPPLY, HD_MEDICAL, HD_GENERATOR, HD_ALARM, HD_GLASS, HD_DOOR, HD_POWDER, HD_PRESSURE, HD_LAMP };
struct HuntFixture {
    Vec3 pos, size;
    int kind=HD_SUPPLY, group=0;
    float yaw=0;
    const char* label="SUPPLIES";
};
const std::vector<HuntFixture>& huntFixtures(int map);
const char* huntScenarioName(int map);
const char* huntScenarioDescription(int map);
bool huntFixtureSolid(const HuntFixture&,bool open,bool broken);
AABB huntFixtureBounds(const HuntFixture&);
