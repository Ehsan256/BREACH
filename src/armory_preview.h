#pragma once
#include "armory.h"
#include "render.h"
#include <map>
#include <vector>

class Game;
struct WeaponState;

// Gun-local sockets measured from the existing authored meshes/handling metadata.
struct ArmorySockets {
    Vec3 muzzle, grip, optic, charm;
    float stockZ = -.30f, barrelZ = -.95f;
};
ArmorySockets armoryWeaponSockets(int weapon);
Vec3 armoryMuzzle(const armory::WeaponConfig&); // Gun-local flash/tracer origin including barrel and muzzle device.
armory::WeaponConfig armoryAppearance(const WeaponState&, int weapon);

struct ArmoryBounds {
    Vec3 lo{1e9f}, hi{-1e9f};
    void add(const Vec3& p);
    bool valid() const;
};
struct ArmoryGeometry {
    // Exact base geometry partitioned at the stock/barrel joints, plus removable baked optic.
    Mesh body[3], stock[3], barrel[3], optic[3];
    Mesh actionBody, actionBarrel, actionOptic;
    Mesh magazineFull,actionFull,loader,crane,indicators;
    Mesh glass,magazineGlass;
    ArmoryBounds bounds, magazine;
    bool built = false;
    bool glassBuilt = false;
};
struct ArmoryPreview {
    Shader shader; // Same VM material shader, separate uniforms from live first-person rendering.
    GLuint fbo = 0, color = 0, depth = 0;
    int width = 0, height = 0;
    float yaw = 0, pitch = 0, zoom = 0;
    armory::WeaponConfig configuration;
    bool valid = false;
    unsigned renders = 0;
    struct Picture { armory::WeaponConfig configuration; GLuint texture = 0; unsigned used = 0; };
    std::vector<Picture> pictures;       // armoryThumbnail cache, least recently used first out
    unsigned pictureClock = 0;
    double pictureAt = 0;
    ArmoryGeometry geometry[armory::WEAPON_CAP];
    std::map<std::pair<int,int>,ArmoryGeometry> arsenalLods;
    Mesh barrelSleeve, compensator, cheekRest, charms[8];
    bool accessoriesBuilt = false;
    void destroy(); // Call before destroying the owning Game's GL context.
};

// Explicit configuration and pose: no player camera, progression or live ammunition mutation.
GLuint armoryPreviewTexture(Game&, const armory::WeaponConfig&, float yaw, float pitch, float zoom, int width, int height);
// The same render as a side view on a transparent background: RGBA rows from the top, framed on the gun and smoothed. False without a renderer.
bool armoryPicture(Game&, const armory::WeaponConfig&, int width, int height, std::vector<unsigned char>& rgba);
// Cached 2:1 picture of a build for lists and cards. 0 until it is drawn: new ones are spread over frames.
GLuint armoryThumbnail(Game&, HUD&, const armory::WeaponConfig&);
void drawArmoryWeaponPart(Game&, Shader&, const Mat4& model, const armory::WeaponConfig&, int slot, bool scene = false);
void drawArmoryWeaponShadow(Game&,Shader&,const Mat4&,const armory::WeaponConfig&,int slot);
void prepareArsenalWorldLods(Game&);
void drawArmoryWeaponGlass(Game&,Shader&,const Mat4&,const armory::WeaponConfig&,bool magazine=false);
void beginArmoryGlassFrame(Game&);
void drawArmoryGlassFrame(Game&);
int runArmoryPreviewTests(Game&);
