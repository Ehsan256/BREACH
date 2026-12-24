#include "models_arsenal.h"
#include "arsenal_model.h"
#include "game.h"
#include "models_evolution.h"
#include <stdexcept>

static_assert(ARS_METAL==VMM_METAL&&ARS_POLYMER==VMM_TAN&&ARS_RUBBER==VMM_BLACK,"Native material bucket adaptation changed");
const ArsenalGeometry& arsenalGeometry(int number) {
    if(number>=1&&number<=10)return arsenalRifleGeometry(number);
    if(number>=11&&number<=18)return arsenalSmgGeometry(number-10);
    if(number>=19&&number<=24)return arsenalShotgunGeometry(number-18);
    if(number>=25&&number<=30)return arsenalSniperGeometry(number-24);
    if(number>=31&&number<=36)return arsenalLmgGeometry(number-30);
    if(number>=43&&number<=46)return arsenalRevolverGeometry(number-42);
    if(number>=47&&number<=50)return arsenalHeavyGeometry(number-46);
    if(number>=51&&number<=70)return arsenalExpansionGeometry(number-50);
    if(number>=71&&number<=74)return arsenalNewGeometry(number-70);
    throw std::out_of_range("Unbuilt arsenal geometry");
}
const ArsenalModel& arsenalModel(int number,int lod) {
    if(number>=1&&number<=10)return arsenalRifleModel(number,lod);
    if(number>=11&&number<=18)return arsenalSmgModel(number-10,lod);
    if(number>=19&&number<=24)return arsenalShotgunModel(number-18,lod);
    if(number>=25&&number<=30)return arsenalSniperModel(number-24,lod);
    if(number>=31&&number<=36)return arsenalLmgModel(number-30,lod);
    if(number>=43&&number<=46)return arsenalRevolverModel(number-42,lod);
    if(number>=47&&number<=50)return arsenalHeavyModel(number-46,lod);
    if(number>=51&&number<=70)return arsenalExpansionModel(number-50,lod);
    if(number>=71&&number<=74)return arsenalNewModel(number-70,lod);
    throw std::out_of_range("Unbuilt arsenal model");
}
namespace {
const ArsenalModel& model(int weapon,int lod) {
    if(!isArsenalWeapon(weapon))throw std::out_of_range("Not an authored arsenal weapon");
    return arsenalModel(arsenalWeaponSpec(weapon),lod);
}
}
Vec3 arsenalSideSocket(int number) {
    const auto& g=arsenalGeometry(number);Vec3 socket(-.05f,.01f,g.primaryGrip.z-.025f);
    if(number>=37&&number<=42){const float width[]={.026f,.022f,.034f,.027f,.026f,.030f};socket.x=-width[number-37]-.001f;socket.y=-.02f;}
    if(number>=43&&number<=46){const float width[]={.030f,.036f,.043f,.030f};socket.x=-width[number-43]-.001f;socket.y=.015f;}
    if(number==71)socket={-.017f,-.010f,-.330f};
    return socket;
}
bool arsenalPartIsAction(int number,const std::string& name) {
    return name=="Action"||(number>=37&&number<=42&&(name=="Sights"||name=="Top_Rail"||name=="Optic"))||(number==71&&(name=="Sights"||name=="Top_Rail"));   // the VIPER 9 sights ride its slide
}
void buildArsenalWeapon(int weapon,MeshBuilder* slots,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.material!=ARS_GLASS&&part.name!="Magazine"&&part.name!="Cylinder_Crane"&&!arsenalPartIsAction(arsenalWeaponSpec(weapon),part.name))appendArsenalPart(slots[part.material],part);
}
void buildArsenalMagazine(MeshBuilder& mesh,int weapon,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.name=="Magazine")appendArsenalPart(mesh,part,false);
}
void buildArsenalAction(MeshBuilder& mesh,int weapon,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.material!=ARS_GLASS&&arsenalPartIsAction(arsenalWeaponSpec(weapon),part.name))appendArsenalPart(mesh,part);
}
void buildArsenalComplete(int weapon,MeshBuilder* slots,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.material!=ARS_GLASS&&!(part.name=="Magazine"&&isTubeFedShotgun(weapon)))appendArsenalPart(slots[part.material],part);   // a tube gun's shell is only in the hand while loading
}

void buildArsenalLoader(MeshBuilder& mesh,int weapon) {
    buildEvolutionMagazine(mesh,W_MARSHAL);
    const float radius=weapon==W_ARSENAL_RV_03?.053f:weapon==W_ARSENAL_RV_04?.035f:.034f;
    const float xy=radius*.59f/.029f,z=weapon==W_ARSENAL_RV_03?1.4f:1.f;
    for(auto& vertex:mesh.vertices){vertex.pos.x*=xy;vertex.pos.y*=xy;vertex.pos.z*=z;vertex.normal=normalize(Vec3(vertex.normal.x/xy,vertex.normal.y/xy,vertex.normal.z/z));}
}

void buildArsenalCrane(MeshBuilder& mesh,int weapon,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.name=="Cylinder_Crane")appendArsenalPart(mesh,part,false);
}
