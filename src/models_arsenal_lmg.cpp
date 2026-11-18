#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 metal(.15f,.17f,.19f),edge(.29f,.31f,.33f),poly(.080f,.090f,.10f),rubber(.03f,.035f,.04f),dark(.018f,.022f,.026f);
const ArsenalGeometry definitions[]={
 {"LMG-01",{0,-.135f,-.54f},{0,-.045f,-1.02f},{0,-.16f,-.70f},{0,.040f,-1.46f},{0,.125f,-.51f},{-.073f,.046f,-.53f},{.066f,.035f,-.60f},.153f,-.43f,1.85f,-.37f,-1.26f,false,false},
 {"LMG-02",{0,-.16f,-.56f},{0,-.055f,-1.05f},{.102f,.135f,-.66f},{0,.048f,-1.49f},{0,.170f,-.50f},{-.090f,.055f,-.53f},{-.085f,.015f,-.60f},.198f,-.42f,2.20f,-.38f,-1.27f,false,false},
 {"LMG-03",{0,-.13f,-.39f},{0,-.045f,-.81f},{0,-.15f,-.55f},{0,.035f,-1.08f},{0,.110f,-.36f},{-.068f,.042f,-.40f},{.058f,.03f,-.44f},.138f,-.29f,1.58f,-.26f,-.96f,false,false},
 {"LMG-04",{0,-.145f,-.57f},{0,-.045f,-.98f},{0,-.16f,-.73f},{0,.040f,-1.35f},{0,.150f,-.51f},{-.080f,.055f,-.56f},{.073f,.038f,-.63f},.178f,-.43f,2.05f,-.39f,-1.22f,false,false},
 {"LMG-05",{0,-.12f,-.49f},{0,-.028f,-1.03f},{0,-.135f,-.64f},{0,.035f,-1.61f},{0,.103f,-.45f},{-.057f,.037f,-.49f},{.051f,.025f,-.56f},.131f,-.38f,1.54f,-.33f,-1.39f,true,false},
 {"LMG-06",{0,-.15f,-.55f},{0,-.060f,-.99f},{0,-.13f,-.70f},{0,.027f,-1.33f},{0,.105f,-.51f},{-.095f,.023f,-.54f},{.089f,.010f,-.61f},.133f,-.43f,2.18f,-.37f,-1.19f,false,false}
};
ArsenalModel buildLmg(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 const bool atlas=n==1,goliath=n==2,drum=n==3,forge=n==4,mobile=n==5,bulwark=n==6;
 const float rear=g.stockJoint,front=drum?-.65f:mobile?-.73f:forge?-.90f:-.86f;
 const float width=goliath?.084f:bulwark?.087f:forge?.070f:atlas?.062f:drum?.055f:.044f;
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  extrude(m,Mat4(),{Sec(rear+.012f,width*.75f,goliath?.091f:forge?.083f:.057f,0,.015f,4),Sec(rear-.075f,width,goliath?.105f:forge?.095f:drum?.078f:.068f,0,.022f,drum?2.8f:4),Sec(front,width*.94f,goliath?.092f:forge?.080f:.061f,0,.026f,4)},drum?24:16,metal,.23f);
  for(int side:{-1,1})arBlock(m,{side*(width+.003f),.018f,(rear+front)*.5f},{.009f,goliath?.14f:forge?.125f:.085f,(rear-front)*.75f},goliath?edge*.62f:poly,.004f);
  arBlock(m,{g.eject.x,.030f,g.eject.z},{.006f,.030f,.095f},dark,.001f);
  arBlock(m,{0,goliath?.125f:forge?.115f:.090f,(rear+front)*.5f},{width*1.85f,.025f,rear-front-.015f},metal*1.13f,.004f);
  if(lod<2&&!mobile)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(width+.009f),.018f,rear-.075f-i*(rear-front-.12f)/2},{.013f,goliath?.15f:.10f,.018f},edge*.65f,.002f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ({side*(width+.011f),.046f,rear-.07f-i*(rear-front-.13f)/2},{float(side),0,0}),0,.003f,mobile?.0035f:.005f,edge,12,.0006f);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  extrude(m,T(0,g.muzzle.y,0),{Sec(g.muzzle.z+.030f,goliath?.027f:forge?.025f:.018f,goliath?.027f:forge?.025f:.018f),Sec(g.barrelJoint,.030f,.030f),Sec(front+.025f,.035f,.035f)},32,metal,.23f);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.025f),goliath?.044f:forge?.040f:drum?.039f:.029f,.011f,.050f,metal,goliath||forge?12:32);
  arRing(crown,g.muzzle+Vec3(0,0,.002f),goliath?.044f:forge?.040f:drum?.039f:.029f,.011f,.004f,edge,24);
  auto& guard=arPart(out,"Handguard",ARS_METAL).mesh;
  if(mobile)extrude(guard,T(0,.026f,0),{Sec(front+.02f,.043f,.049f,0,0,2.6f),Sec(g.barrelJoint,.036f,.040f,0,0,2.6f)},12,metal,.24f);
  else if(drum)arBlock(guard,{0,.005f,(front+g.barrelJoint)*.5f},{.11f,.09f,front-g.barrelJoint+.025f},poly,.008f);
  else if(forge)extrude(guard,T(0,.026f,0),{Sec(front+.025f,.074f,.078f,0,0,4),Sec(g.barrelJoint,.060f,.062f,0,0,4)},8,metal,.24f);
  else if(bulwark){arBlock(guard,{0,.010f,(front+g.barrelJoint)*.5f},{.18f,.115f,front-g.barrelJoint+.025f},metal,.010f);for(int side:{-1,1})arBlock(guard,{side*.093f,-.006f,(front+g.barrelJoint)*.5f},{.014f,.075f,front-g.barrelJoint-.035f},poly,.004f);}
  else{
   for(float y:{goliath?.105f:.083f,-.042f})arBlock(guard,{0,y,(front+g.barrelJoint)*.5f},{width*1.8f,.023f,front-g.barrelJoint+.025f},metal,.003f);
   for(int side:{-1,1})for(int i=0;i<(forge?6:4);i++)arBlock(guard,{side*(width-.008f),.029f,lerpf(front-.01f,g.barrelJoint+.01f,i/float(forge?5:3))},{.020f,goliath?.15f:.11f,.026f},metal,.003f);
   arRing(guard,{0,g.muzzle.y,g.barrelJoint+.015f},goliath?.077f:forge?.069f:.059f,.031f,.045f,metal,goliath||forge?8:24);
  }
  if(lod<2)for(int side:{-1,1})for(int i=0;i<(mobile?9:drum?6:4);i++)arBlock(guard,{side*(mobile?.039f:drum?.056f:width),.015f,lerpf(front-.035f,g.barrelJoint+.04f,i/float(mobile?8:drum?5:3))},{.003f,mobile?.019f:drum?.055f:.035f,mobile?.040f:drum?.012f:.034f},dark,.001f);
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  const float bodyTop=goliath?.138f:forge?.128f:drum?.093f:.097f;
  arBlock(rail,{0,(bodyTop+g.opticRail.y)*.5f,(rear+front)*.5f},{.041f,std::max(.012f,g.opticRail.y-bodyTop),rear-front},metal,.002f);
  if(mobile)arBlock(rail,{0,.081f,(front+g.barrelJoint)*.5f},{.034f,.023f,front-g.barrelJoint},metal,.001f);
  if(lod<2)for(int i=0;i<10;i++)arBlock(rail,{0,g.opticRail.y+.002f,lerpf(rear-.02f,front+.02f,i/9.f)},{.045f,.005f,.008f},edge*.75f,.0005f);
 }
 {
  auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
  if(mobile){
   arStrut(m,{0,.025f,rear-.012f},{0,.025f,-.046f},.014f,metal);
   for(int side:{-1,1})arStrut(m,{side*.022f,.018f,rear-.01f},{side*.028f,-.045f,-.047f},.008f,metal);
   arBlock(m,{0,.055f,-.15f},{.065f,.035f,.14f},poly,.005f);arBlock(m,{0,-.010f,-.047f},{.069f,.13f,.025f},poly,.004f);
  }else{
   extrude(m,Mat4(),{Sec(-.043f,goliath?.058f:.047f,goliath?.09f:.077f,0,-.012f,4),Sec(-.13f,goliath?.053f:.043f,goliath?.080f:.062f,0,.012f,4),Sec(rear-.015f,.032f,.045f,0,.014f,4)},20,poly,.26f);
   arBlock(m,{0,goliath?.092f:forge?.081f:.067f,-.17f},{goliath?.113f:forge?.095f:.083f,.035f,drum?.15f:.21f},poly,.007f);
  }
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;arBlock(pad,{0,-.022f,-.027f},{goliath?.13f:forge?.116f:.096f,goliath?.23f:forge?.21f:.18f,.029f},rubber,.005f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 gripFrame=T(g.primaryGrip)*RX(mobile?-.24f:forge?-.12f:-.20f);
  pillow(grip,gripFrame,{goliath?.077f:forge?.070f:mobile?.050f:.062f,goliath?.18f:.16f,goliath?.095f:.083f},poly,.006f,3.5f,20);
  if(drum||goliath)arBlock(grip,gripFrame.transformPoint({0,-.075f,0}),{goliath?.087f:.074f,.025f,.095f},poly,.004f);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,gripFrame.transformPoint({side*(goliath?.040f:forge?.036f:mobile?.026f:.032f),-.05f+i*.024f,0}),{.002f,.005f,.060f},rubber,.001f);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.023f,-.035f,z+.02f},{side*.023f,-.100f,z+.012f},{side*.023f,-.11f,z-.09f},{side*.023f,-.035f,z-.105f}},{.0045f,.0045f,.0045f,.0045f},metal,12);
  arBlock(trigger,{0,-.107f,z-.043f},{.049f,.008f,.106f},metal,.001f);tube(trigger,{{0,-.04f,z-.07f},{0,-.07f,z-.076f},{0,-.084f,z-.061f}},{.004f,.004f,.003f},edge,12);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  if(drum){
   cyl(m,basisZ({-.060f,0,0},{1,0,0}),0,.12f,.143f,metal,40,.003f,.25f);
   for(int side:{-1,1}){
    cyl(m,basisZ({side*.061f,0,0},{float(side),0,0}),0,.004f,.120f,poly,40,.001f,.25f);
    cyl(m,basisZ({side*.065f,0,0},{float(side),0,0}),0,.003f,.032f,edge,24,.001f,.22f);
   }
   arBlock(m,{0,.130f,0},{.09f,.045f,.09f},metal,.003f);
  }else if(goliath){
   arBlock(m,{0,0,0},{.115f,.175f,.27f},metal,.008f);arBlock(m,{0,.087f,0},{.124f,.018f,.285f},poly,.003f);
   for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.059f,0,-.09f+i*.09f},{.007f,.145f,.015f},edge*.65f,.002f);
  }else if(bulwark){
   arBlock(m,{0,0,0},{.185f,.19f,.25f},metal,.008f);arBlock(m,{0,.094f,0},{.198f,.018f,.265f},poly,.003f);
   for(int side:{-1,1})for(int i=0;i<2;i++)arBlock(m,{side*.095f,0,-.085f+i*.17f},{.010f,.18f,.023f},edge*.65f,.002f);
  }else{
   extrude(m,RX(PI*.5f),{Sec(-.105f,mobile?.047f:.065f,mobile?.068f:.090f,0,0,4),Sec(.11f,mobile?.046f:.068f,mobile?.068f:.090f,0,mobile?-.025f:0,4)},16,metal,.24f);
   arBlock(m,{0,-.12f,mobile?-.025f:0},{mobile?.104f:.148f,.023f,mobile?.15f:.20f},poly,.003f);
   if(forge)arBlock(m,{0,-.151f,-.025f},{.108f,.050f,.15f},metal,.004f);
   if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(mobile?.048f:.069f),0,-.055f+i*.055f},{.006f,.18f,.012f},edge*.65f,.002f);
  }
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  arStrut(action,{0,g.charge.y,g.charge.z},g.charge,.007f,metal);arBlock(action,g.charge,{.023f,.023f,.060f},edge,.003f);
  auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
  arBlock(sights,{0,(g.ironHeight+.055f)*.5f,g.barrelJoint+.025f},{.022f,g.ironHeight-.055f,.024f},metal,.002f);
  arBlock(sights,{0,g.opticRail.y+.005f,g.ironRearZ},{.043f,.012f,.028f},metal,.002f);
  for(int side:{-1,1})arBlock(sights,{side*.015f,g.ironHeight-.003f,g.ironRearZ},{.007f,.025f,.019f},metal,.001f);
 }
 {
  auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
  arBlock(m,{0,.011f,0},{.044f,.022f,.077f},metal,.003f);
  for(int side:{-1,1})arBlock(m,{side*.027f,.046f,0},{goliath?.016f:.010f,.052f,.070f},metal,.003f);
  for(float y:{.023f,.073f})arBlock(m,{0,y,0},{goliath?.072f:.063f,.011f,.070f},metal,.002f);
  if(forge)arBlock(m,{-.036f,.046f,0},{.006f,.045f,.045f},{.22f,.16f,.10f},.001f);
  arLens(out,g,lod,.021f,.034f);
 }
 if(atlas||forge){
  auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;const float z=atlas?-.89f:-.71f,y=forge?.235f:.215f;
  for(float end:{z-.10f,z+.10f})arStrut(m,{0,.085f,end},{0,y,end},.012f,metal);
  arBlock(m,{0,y,z},{.034f,.030f,.22f},poly,.005f);
 }
 if(goliath||bulwark){auto& m=arPart(out,"Support_Legs",ARS_METAL).mesh;for(int side:{-1,1}){arStrut(m,{side*.055f,-.02f,g.barrelJoint+.035f},{side*(bulwark?.095f:.065f),-.11f,front-.015f},bulwark?.016f:.012f,metal);arBlock(m,{side*(bulwark?.095f:.065f),-.11f,front-.015f},{bulwark?.060f:.040f,.028f,.060f},rubber,.003f);}}
 return out;
}
}
const ArsenalGeometry& arsenalLmgGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal LMG");return definitions[n-1];}
const ArsenalModel& arsenalLmgModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal LMG/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildLmg(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
