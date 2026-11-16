#pragma once
#include "hunt.h"
#include "collision.h"

enum HuntDeviceKind {
    HD_SUPPLY, HD_MEDICAL, HD_GENERATOR, HD_ALARM, HD_GLASS, HD_DOOR, HD_POWDER, HD_PRESSURE, HD_LAMP,
    HD_CRATE, HD_DRUM, HD_BIN, HD_JERRYCAN, HD_EXTINGUISHER, HD_TOOLCHEST, HD_TOOLBOX,
    HD_CARTONS, HD_PALLETS, HD_CABLE_REEL, HD_TIRES, HD_SANDBAGS, HD_CHAIR, HD_STOOL,
    HD_CABINET, HD_FILING_CABINET, HD_RADIATOR, HD_VENT, HD_CEMENT_BAGS, HD_PAINT_CANS,
    HD_COUNT
};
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
