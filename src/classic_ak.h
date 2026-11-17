#pragma once
#include "render.h"

// Socket positions are in BREACH gun space. The magazine mesh is local to its
// seated origin; every other part is already in the common gun frame.
struct ClassicAkGeometry {
    Vec3 muzzle, eject, primary, support, magazineSeat, magazineContact, charge;
    Vec3 ironRear, ironFront, optic, trigger, primaryAxis, supportAxis;
    float magazineTilt=0, boltTravel=0;
};

// CPU-only, cached local import. Missing or rejected assets leave the built-in
// AK usable. Install or replace assets while the game is closed, then restart.
bool classicAkAvailable();
const ClassicAkGeometry* classicAkGeometry();
// 0 metal body, 1 wooden furniture, 2 black body, 3 magazine, 4 bolt/handle.
bool classicAkBuildPart(int part, MeshBuilder& output);
bool classicAkValidateBytes(const std::vector<uint8_t>& bytes, std::string* error=nullptr);
Vec3 classicAkSampleColor(const Vec2& uv); // CPU icon rasterizer, original atlas

// GL context required only by these texture lifetime functions.
GLuint classicAkTexture();
void classicAkDestroyTexture();
