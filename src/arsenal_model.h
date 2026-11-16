#pragma once
#include "render.h"
#include <array>
#include <string>

// Production IDs are append-only; these builders do not register gameplay IDs.
enum ArsenalMaterial {ARS_METAL=0,ARS_POLYMER=1,ARS_RUBBER=2};
struct ArsenalPart {
    std::string name;
    int material=ARS_METAL;
    Mat4 local;
    MeshBuilder mesh;
};
struct ArsenalModel {std::vector<ArsenalPart> parts;};
struct ArsenalRifleGeometry {
    const char* code;
    Vec3 primaryGrip,supportGrip,magazineSeat,muzzle,opticRail,charge,eject;
    float ironHeight,ironRearZ,mass,stockJoint,barrelJoint;
    bool skeleton,bullpup;
};
const ArsenalRifleGeometry& arsenalRifleGeometry(int specNumber);
const ArsenalModel& arsenalRifleModel(int specNumber,int lod);
void appendArsenalPart(MeshBuilder& output,const ArsenalPart& part,bool applyLocal=true);
