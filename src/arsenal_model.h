#pragma once
#include "render.h"
#include <array>
#include <string>

// Production IDs are append-only; these builders do not register gameplay IDs.
enum ArsenalMaterial {ARS_METAL=0,ARS_POLYMER=1,ARS_RUBBER=2,ARS_GLASS=3};
constexpr int ARSENAL_AUTHORED_COUNT=70;
struct ArsenalPart {
    std::string name;
    int material=ARS_METAL;
    Mat4 local;
    MeshBuilder mesh;
};
struct ArsenalModel {std::vector<ArsenalPart> parts;};
struct ArsenalGeometry {
    const char* code;
    Vec3 primaryGrip,supportGrip,magazineSeat,muzzle,opticRail,charge,eject;
    float ironHeight,ironRearZ,mass,stockJoint,barrelJoint;
    bool skeleton,bullpup;
    float opticAxisHeight=.044f,opticRearOffset=.032f;
};
const ArsenalGeometry& arsenalRifleGeometry(int specNumber);
const ArsenalModel& arsenalRifleModel(int specNumber,int lod);
const ArsenalGeometry& arsenalSmgGeometry(int number);
const ArsenalModel& arsenalSmgModel(int number,int lod);
const ArsenalGeometry& arsenalGeometry(int specNumber);
const ArsenalModel& arsenalModel(int specNumber,int lod);
Vec3 arsenalSideSocket(int specNumber);
void appendArsenalPart(MeshBuilder& output,const ArsenalPart& part,bool applyLocal=true);

const ArsenalGeometry& arsenalShotgunGeometry(int number);
const ArsenalModel& arsenalShotgunModel(int number,int lod);
const ArsenalGeometry& arsenalSniperGeometry(int number);
const ArsenalModel& arsenalSniperModel(int number,int lod);
const ArsenalGeometry& arsenalLmgGeometry(int number);
const ArsenalModel& arsenalLmgModel(int number,int lod);
const ArsenalGeometry& arsenalPistolGeometry(int number);
const ArsenalModel& arsenalPistolModel(int number,int lod);
const ArsenalGeometry& arsenalRevolverGeometry(int number);
const ArsenalModel& arsenalRevolverModel(int number,int lod);
const ArsenalGeometry& arsenalHeavyGeometry(int number);
const ArsenalModel& arsenalHeavyModel(int number,int lod);

const ArsenalGeometry& arsenalExpansionGeometry(int number);
const ArsenalModel& arsenalExpansionModel(int number,int lod);
