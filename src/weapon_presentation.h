#pragma once
#include "render.h"
#include "weapon_logic.h"
#include "armory.h"

// Cosmetic state only; never used to grant ammunition, hits or movement.
enum WeaponPoseFlag { WP_AIM=1, WP_CROUCH=2, WP_SPRINT=4, WP_RELOAD=8, WP_EMPTY=16, WP_THROW=32, WP_MELEE=64, WP_INSPECT=128, WP_EQUIP=256, WP_FIRE=512, WP_LAUNCHED=1024, WP_FLASHLIGHT=2048, WP_SLIDE=4096, WP_HARPY_AIR=8192, WP_CLAW_LUNGE=16384, WP_SPARE_PRIMARY=32768, WP_SPARE_SIDEARM=65536, WP_DROPKICK=131072, WP_KNOCKDOWN=262144 };
struct WeaponPresentation {
    int flags=0, camo=0;
    int phase=0, phaseU=0, shellCount=0;
    int actionU=0, shot=0;
    armory::WeaponConfig configuration;
    bool armoryConfigured=false;
};
bool validWeaponPresentation(const WeaponPresentation& p);
struct WorldWeaponPose {
    Mat4 gun, magazine, action, cover, loader, crane;
    Vec3 right, left, muzzle;
    bool drawMagazine=false,drawLoader=false;
};
WorldWeaponPose worldWeaponPose(int weapon, const WeaponPresentation& state);
struct GunMaterial { GLuint albedo=0, normal=0; float rough=.5f, metal=0; GLuint orm=0;bool physical=false,normalRG=false; };
GunMaterial gunMaterial(int weapon, int slot, bool action=false);
void releaseArsenalMaterials();
void setGunMaterialQuality(int quality);
static const int WORLD_WEAPON_ID=90000, WORLD_WEAPON_STRIDE=7;
