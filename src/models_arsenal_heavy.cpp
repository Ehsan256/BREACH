#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
ArsenalModel buildArsenalRotary(const ArsenalGeometry& g,int lod);   // models_arsenal_power.cpp
ArsenalModel buildArsenalEnergy(const ArsenalGeometry& g,int lod);
namespace {
const Vec3 metal(.145f,.165f,.185f),edge(.30f,.33f,.35f),poly(.08f,.09f,.10f),rubber(.027f,.032f,.038f),dark(.014f,.018f,.023f),olive(.14f,.18f,.115f);
const ArsenalGeometry definitions[]={
 {"SP-01",{0,-.15f,-.49f},{0,-.135f,-.96f},{0,.054f,-1.32f},{0,.054f,-1.47f},{0,.155f,-.48f},{.105f,.060f,-.47f},{.09f,.04f,-.55f},.183f,-.40f,2.35f,-.34f,-1.12f,false,false},
 {"SP-02",{0,-.15f,-.54f},{0,-.15f,-.91f},{.133f,-.018f,-.63f},{0,.035f,-1.28f},{0,.118f,-.50f},{-.092f,.050f,-.53f},{.075f,.050f,-.46f},.140f,-.40f,2.70f,-.37f,-1.02f,false,false},
 {"SP-03",{0,-.14f,-.43f},{0,-.13f,-.82f},{0,-.14f,-.56f},{0,.035f,-1.06f},{0,.130f,-.40f},{-.09f,.050f,-.43f},{.08f,.028f,-.49f},.158f,-.33f,2.05f,-.27f,-.94f,false,false},
 {"SP-04",{0,-.135f,-.51f},{0,-.065f,-.96f},{-.092f,-.020f,-.66f},{0,.036f,-1.30f},{0,.112f,-.47f},{.070f,.045f,-.50f},{.050f,.030f,-.56f},.134f,-.37f,2.15f,-.34f,-1.10f,false,false}
};
ArsenalModel buildHeavy(int n,int lod){
 const auto& g=definitions[n-1];
 if(n==2)return buildArsenalRotary(g,lod);
 if(n==4)return buildArsenalEnergy(g,lod);
 ArsenalModel out;DetailScope detail(lod);
 const bool launcher=n==1,rotary=n==2,drum=n==3,energy=n==4;
 const float rear=g.stockJoint,front=launcher?-.77f:rotary?-.80f:drum?-.70f:-.86f,width=rotary?.12f:launcher?.098f:drum?.085f:.08f;
 {
  auto& m=arPart(out,"Body_Main",launcher||energy?ARS_POLYMER:ARS_METAL).mesh;
  const Vec3 finish=launcher?olive:energy?poly:metal;
  extrude(m,Mat4(),{Sec(rear+.01f,width*.75f,rotary?.11f:.08f,0,.015f,rotary?2.6f:4),Sec(rear-.10f,width,rotary?.125f:launcher?.115f:.09f,0,.025f,rotary?2.6f:4),Sec(front,width*.92f,rotary?.11f:.075f,0,.028f,rotary?2.6f:4)},rotary?12:16,finish,.25f);
  if(energy){
   for(int side:{-1,1}){
    for(float y:{.048f,-.045f})arBlock(m,{side*.086f,y,(rear+front)*.5f},{.020f,y>0?.052f:.064f,rear-front-.05f},poly,.004f);
    for(int i=0;i<4;i++)arBlock(m,{side*.086f,.004f,lerpf(rear-.055f,front+.055f,i/3.f)},{.020f,.038f,.020f},metal,.002f);
   }
  }else for(int side:{-1,1})arBlock(m,{side*(width+.003f),.020f,(rear+front)*.5f},{.014f,rotary?.17f:.13f,(rear-front)*.75f},launcher?olive*.8f:poly,.005f);
  if(lod<2&&!energy)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(width+.012f),.020f,rear-.06f-i*(rear-front-.12f)/2},{.015f,rotary?.18f:.14f,.023f},edge*.65f,.003f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ({side*(width+.014f),.051f,rear-.06f-i*(rear-front-.12f)/2},{float(side),0,0}),0,.003f,.005f,edge,12,.0007f);
  if(launcher)arBlock(m,{-.115f,.035f,-.53f},{.006f,.045f,.095f},{.36f,.28f,.08f},.002f);
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  const float top=rotary?.151f:launcher?.142f:energy?.115f:.112f;
  arBlock(rail,{0,(top+g.opticRail.y)*.5f,(rear+front)*.5f},{.049f,g.opticRail.y-top,rear-front-.03f},metal,.002f);
  for(float z:{rear-.105f,front+.055f})arBlock(rail,{0,(.085f+g.opticRail.y)*.5f,z},{.049f,g.opticRail.y-.085f,.032f},metal,.002f);
  if(lod<2)for(int i=0;i<9;i++)arBlock(rail,{0,g.opticRail.y+.002f,lerpf(rear-.03f,front+.03f,i/8.f)},{.055f,.005f,.010f},edge*.7f,.0007f);
 }
 {
  const size_t barrelIndex=out.parts.size();arPart(out,"Barrel_Outer",ARS_METAL);
  const size_t muzzleIndex=out.parts.size();arPart(out,"Muzzle_Device",ARS_METAL);
  if(rotary){
   arRing(out.parts[barrelIndex].mesh,{0,g.muzzle.y,-.88f},.115f,.070f,.10f,metal,24);
   arRing(out.parts[muzzleIndex].mesh,g.muzzle+Vec3(0,0,.025f),.086f,.065f,.030f,edge*.7f,24);
  }else if(launcher||drum){
   const float begin=g.muzzle.z+.035f,end=front+.055f;
   arRing(out.parts[barrelIndex].mesh,{0,g.muzzle.y,(begin+end)*.5f},launcher?.066f:.069f,launcher?.048f:.025f,end-begin,metal,32);
   arRing(out.parts[muzzleIndex].mesh,g.muzzle+Vec3(0,0,.035f),launcher?.087f:.079f,launcher?.048f:.025f,.070f,metal,launcher?12:32);
   arRing(out.parts[muzzleIndex].mesh,g.muzzle+Vec3(0,0,.003f),launcher?.087f:.079f,launcher?.048f:.025f,.006f,edge*.7f,24);
  }else{
   cyl(out.parts[barrelIndex].mesh,T(0,g.muzzle.y,0),g.muzzle.z+.080f,front+.025f,.030f,metal,24,.001f,.23f);
   for(int i=0;i<3;i++)arRing(out.parts[muzzleIndex].mesh,g.muzzle+Vec3(0,0,i==0?.015f:i==1?.045f:.085f),i==0?.065f:i==1?.075f:.060f,.024f,i==0?.030f:i==1?.034f:.050f,i==1?edge*.7f:metal,12);
  }
  auto& guard=arPart(out,"Handguard",energy?ARS_POLYMER:ARS_METAL).mesh;
  if(energy){
   for(float y:{.083f,-.043f})arBlock(guard,{0,y,(front+g.barrelJoint)*.5f},{.125f,.023f,front-g.barrelJoint+.035f},poly,.004f);
   for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(guard,{side*.059f,.020f,lerpf(front-.02f,g.barrelJoint+.02f,i/2.f)},{.020f,.13f,.025f},metal,.003f);
  }else arBlock(guard,{0,-.035f,(front+g.barrelJoint)*.5f},{rotary?.15f:.11f,rotary?.10f:.07f,front-g.barrelJoint+.06f},launcher?olive:metal,.006f);
  auto& support=arPart(out,"Foregrip",ARS_POLYMER).mesh;
  if(energy)pillow(support,T(g.supportGrip),{.11f,.065f,.17f},poly,.007f,3.5f,20);
  else{arBlock(support,{0,-.047f,g.supportGrip.z},{.10f,.040f,.085f},poly,.004f);pillow(support,T(g.supportGrip)*RX(-.10f),{.066f,.17f,.085f},poly,.006f,3.5f,20);}
 }
 {
  auto& stock=arPart(out,"Stock",ARS_POLYMER).mesh;
  extrude(stock,Mat4(),{Sec(-.042f,rotary?.069f:launcher?.060f:.051f,rotary?.10f:.087f,0,-.010f,4),Sec(-.15f,rotary?.061f:.049f,energy?.075f:.067f,0,energy?.024f:.016f,4),Sec(rear-.015f,.036f,.049f,0,.021f,4)},20,launcher?olive:poly,.26f);
  arBlock(stock,{0,rotary?.105f:energy?.093f:.085f,-.17f},{rotary?.13f:launcher?.11f:.098f,.040f,drum?.15f:.23f},launcher?olive:poly,.006f);
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;arBlock(pad,{0,-.022f,-.026f},{rotary?.155f:launcher?.135f:.12f,rotary?.25f:.23f,.031f},rubber,.006f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 basis=T(g.primaryGrip)*RX(-.18f);
  pillow(grip,basis,{rotary?.082f:.072f,.18f,.098f},poly,.006f,3.5f,20);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,basis.transformPoint({side*(rotary?.042f:.037f),-.055f+i*.025f,0}),{.003f,.006f,.073f},rubber,.001f);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.025f,-.045f,z+.025f},{side*.025f,-.11f,z+.01f},{side*.025f,-.125f,z-.10f},{side*.025f,-.040f,z-.12f}},{.005f,.005f,.005f,.005f},metal,12);
  arBlock(trigger,{0,-.12f,z-.045f},{.055f,.010f,.115f},metal,.002f);tube(trigger,{{0,-.040f,z-.08f},{0,-.075f,z-.088f},{0,-.091f,z-.069f}},{.004f,.004f,.003f},edge,12);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& mag=p.mesh;
  if(launcher){cyl(mag,Mat4(),-.080f,.12f,.032f,metal,24,.001f,.23f);arRing(mag,{0,0,.10f},.037f,.026f,.025f,edge,24);}
  else if(drum){cyl(mag,basisZ({-.070f,0,0},{1,0,0}),0,.14f,.132f,metal,40,.003f,.24f);for(int side:{-1,1})cyl(mag,basisZ({side*.071f,0,0},{float(side),0,0}),0,.005f,.110f,poly,40,.001f,.25f);arBlock(mag,{0,.115f,0},{.11f,.06f,.13f},metal,.004f);if(lod<2)for(int i=0;i<8;i++){float a=2*PI*i/8;arBlock(mag,{.074f,.092f*std::sin(a),.092f*std::cos(a)},{.006f,.012f,.012f},edge*.65f,.001f);}}
  else{
   arBlock(mag,{0,0,0},{rotary?.12f:.085f,rotary?.18f:.13f,rotary?.25f:.31f},rotary?metal:poly,.008f);
   arBlock(mag,{rotary?.061f:-.044f,0,0},{.012f,rotary?.15f:.10f,rotary?.22f:.27f},edge*.55f,.003f);
   for(float z:{-.09f,.09f})arBlock(mag,{0,0,z},{rotary?.132f:.098f,rotary?.19f:.14f,.018f},metal,.003f);
  }
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  if(rotary){
   for(int i=0;i<6;i++){float a=2*PI*i/6;Vec3 offset(std::cos(a)*.055f,g.muzzle.y+std::sin(a)*.055f,0);cyl(action,T(offset),g.muzzle.z,front-.035f,.017f,metal,24,.0008f,.23f);}
   arRing(action,g.muzzle+Vec3(0,0,.028f),.083f,.065f,.026f,metal,24);
  }else{arStrut(action,{0,g.charge.y,g.charge.z},g.charge,.008f,metal);arBlock(action,g.charge,{.028f,.026f,.070f},edge,.004f);}
  auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
  arBlock(sights,{0,(g.ironHeight+.085f)*.5f,rotary?-.88f:g.barrelJoint+.03f},{.025f,g.ironHeight-.085f,.024f},metal,.002f);
  arBlock(sights,{0,g.opticRail.y+.004f,g.ironRearZ},{.049f,.012f,.033f},metal,.002f);
 }
 {
  auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
  arBlock(m,{0,.010f,0},{.049f,.020f,.080f},metal,.003f);
  for(int side:{-1,1})arBlock(m,{side*.029f,.046f,0},{.013f,.054f,.072f},metal,.003f);
  for(float y:{.022f,.074f})arBlock(m,{0,y,0},{.072f,.012f,.072f},metal,.002f);
  arLens(out,g,lod,.023f,.035f);
 }
 if(launcher||rotary){
  auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;const float height=rotary?.305f:.29f,z=rotary?-.66f:-.59f,half=rotary?.078f:.067f;
  for(int side:{-1,1})for(float end:{z-.12f,z+.12f})arStrut(m,{side*half,.105f,end},{side*half,height,end},.012f,metal);
  for(int side:{-1,1})arBlock(m,{side*half,height,z},{.030f,.030f,.28f},poly,.005f);
  arBlock(m,{0,height,z+.12f},{half*2,.030f,.030f},poly,.004f);
 }
 if(energy){auto& m=arPart(out,"Indicators",ARS_GLASS).mesh;for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.082f,.004f,lerpf(rear-.10f,front+.10f,i/2.f)},{.020f,.012f,.080f},{.12f,.26f,.29f},.001f);}
 return out;
}
}
const ArsenalGeometry& arsenalHeavyGeometry(int n){if(n<1||n>4)throw std::out_of_range("Unbuilt arsenal specialty weapon");return definitions[n-1];}
const ArsenalModel& arsenalHeavyModel(int n,int lod){if(n<1||n>4||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal specialty weapon/LOD");static std::array<std::array<ArsenalModel,3>,4> cache;static bool ready[4][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildHeavy(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
