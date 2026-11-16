#include "models_arsenal.h"
#include "arsenal_model.h"
#include "game.h"
#include <stdexcept>

static_assert(ARS_METAL==VMM_METAL&&ARS_POLYMER==VMM_TAN&&ARS_RUBBER==VMM_BLACK,"Native material bucket adaptation changed");
const ArsenalGeometry& arsenalGeometry(int number) {
    if(number>=1&&number<=10)return arsenalRifleGeometry(number);
    if(number>=11&&number<=15)return arsenalSmgGeometry(number-10);
    throw std::out_of_range("Unbuilt arsenal geometry");
}
const ArsenalModel& arsenalModel(int number,int lod) {
    if(number>=1&&number<=10)return arsenalRifleModel(number,lod);
    if(number>=11&&number<=15)return arsenalSmgModel(number-10,lod);
    throw std::out_of_range("Unbuilt arsenal model");
}
namespace {
const ArsenalModel& model(int weapon,int lod) {
    if(!isArsenalWeapon(weapon))throw std::out_of_range("Not an authored arsenal weapon");
    return arsenalModel(arsenalWeaponSpec(weapon),lod);
}
}
void buildArsenalWeapon(int weapon,MeshBuilder* slots,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.material!=ARS_GLASS&&part.name!="Magazine"&&part.name!="Action")appendArsenalPart(slots[part.material],part);
}
void buildArsenalMagazine(MeshBuilder& mesh,int weapon,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.name=="Magazine")appendArsenalPart(mesh,part,false);
}
void buildArsenalAction(MeshBuilder& mesh,int weapon,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.name=="Action")appendArsenalPart(mesh,part);
}
void buildArsenalComplete(int weapon,MeshBuilder* slots,int lod) {
    for(const auto& part:model(weapon,lod).parts)if(part.material!=ARS_GLASS)appendArsenalPart(slots[part.material],part);
}
