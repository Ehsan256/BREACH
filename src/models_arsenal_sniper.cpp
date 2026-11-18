#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 metal(.15f,.17f,.19f),edge(.31f,.33f,.35f),poly(.085f,.095f,.105f),rubber(.028f,.032f,.036f),wood(.28f,.145f,.065f),dark(.018f,.022f,.026f);
const ArsenalGeometry definitions[]={
 {"SR-01",{0,-.10f,-.48f},{0,-.025f,-.88f},{0,-.048f,-.60f},{0,.036f,-1.48f},{0,.087f,-.55f},{.066f,.02f,-.46f},{.040f,.035f,-.53f},.110f,-.40f,1.38f,-.34f,-1.05f,false,false,.060f,.21f},
 {"SR-02",{0,-.115f,-.49f},{0,-.024f,-.92f},{0,-.12f,-.61f},{0,.042f,-1.55f},{0,.10f,-.57f},{.070f,.027f,-.48f},{.047f,.04f,-.55f},.125f,-.40f,1.57f,-.33f,-1.13f,true,false,.065f,.23f},
 {"SR-03",{0,-.08f,-.43f},{0,-.020f,-.86f},{0,-.043f,-.58f},{0,.035f,-1.50f},{0,.075f,-.52f},{.055f,.015f,-.43f},{.036f,.032f,-.51f},.101f,-.38f,1.30f,-.31f,-1.02f,false,false,.054f,.17f},
 {"SR-04",{0,-.125f,-.43f},{0,-.025f,-.76f},{0,-.14f,-.55f},{0,.038f,-1.15f},{0,.115f,-.48f},{-.067f,.038f,-.44f},{.055f,.038f,-.48f},.140f,-.35f,1.48f,-.29f,-.96f,true,false,.064f,.18f},
 {"SR-05",{0,-.11f,-.50f},{0,-.026f,-.91f},{0,-.13f,-.64f},{0,.035f,-1.43f},{0,.087f,-.57f},{-.048f,.030f,-.49f},{.044f,.032f,-.54f},.112f,-.41f,1.25f,-.34f,-1.08f,true,false,.056f,.22f},
 {"SR-06",{0,-.15f,-.59f},{0,-.035f,-1.04f},{0,-.17f,-.74f},{0,.049f,-1.83f},{0,.145f,-.69f},{-.085f,.055f,-.58f},{.075f,.050f,-.65f},.17f,-.44f,2.25f,-.39f,-1.35f,false,false,.073f,.25f}
};

void scope(ArsenalModel& out,const ArsenalGeometry& g,int n,int lod){
 auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
 const float axis=g.opticAxisHeight,rear=g.opticRearOffset,front=n==6?-.30f:n==2?-.26f:n==3?-.17f:-.23f;
 const float tube=n==6?.030f:n==5?.022f:.025f,bell=n==6?.047f:n==2?.043f:n==4?.039f:n==3?.030f:.035f;
 // Open annuli keep the optical axis clear; the glass is a separate transparent part.
 arRing(m,{0,axis,(rear+front)*.5f},tube,.017f,rear-front,metal,32);
 arRing(m,{0,axis,front+.015f},bell,.019f,.050f,edge*.65f,32);
 arRing(m,{0,axis,rear-.017f},tube+.006f,.018f,.040f,metal,32);
 for(float z:{-.085f,.085f}){
  arBlock(m,{0,(axis-tube)*.5f,z},{.039f,axis-tube,.035f},metal,.002f);
  arRing(m,{0,axis,z},tube+.004f,tube-.001f,.022f,edge*.7f,24);
 }
 cyl(m,basisZ({0,axis+tube-.002f,-.025f},{0,1,0}),0,n==6?.027f:.019f,n==3?.010f:.015f,edge*.65f,20,.001f);
 cyl(m,basisZ({tube-.002f,axis,-.025f},{1,0,0}),0,.018f,.013f,metal,20,.001f);
 if(lod==0){
  for(int i=0;i<5;i++)arBlock(m,{-.010f+i*.005f,axis+tube+.001f,.12f},{.0015f,.0015f,.018f},edge,.0002f);
  auto& lens=arPart(out,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);
  lens.mesh.addDisc({0,axis,rear+.0031f},{0,0,1},{1,0,0},{0,1,0},.0185f,32,Vec3(1),.05f);
 }
}

ArsenalModel buildSniper(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 const bool classic=n==1||n==3,chassis=n==2,compact=n==4,marksman=n==5,heavy=n==6;
 const float rear=g.stockJoint,front=heavy?-.92f:compact?-.67f:-.73f,width=heavy?.074f:compact?.055f:chassis?.048f:.038f;
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  if(classic){cyl(m,T(0,.033f,0),front,rear,.034f,metal,32,.001f,.22f);arBlock(m,{0,.005f,(rear+front)*.5f},{.068f,.039f,rear-front},metal,.005f);}
  else extrude(m,Mat4(),{Sec(rear+.012f,width*.75f,heavy?.075f:.045f,0,.010f,4),Sec(rear-.07f,width,heavy?.088f:compact?.067f:.052f,0,.019f,4),Sec(front,width*.90f,heavy?.080f:.047f,0,.025f,4)},16,metal,.24f);
  arBlock(m,{width+.001f,.035f,g.eject.z},{.003f,.024f,.080f},dark,.001f);
  if(!classic)for(int side:{-1,1})arBlock(m,{side*(width+.002f),.012f,(rear+front)*.5f},{.005f,heavy?.115f:.063f,(rear-front)*.67f},chassis?edge*.65f:poly,.003f);
  if(heavy)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.078f,.015f,-.52f-i*.13f},{.012f,.16f,.020f},edge*.65f,.003f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ({side*(width+.004f),.027f,rear-.04f-i*.11f},{float(side),0,0}),0,.002f,.0035f,edge,12);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  extrude(m,T(0,g.muzzle.y,0),{Sec(g.muzzle.z+.03f,heavy?.025f:.012f,heavy?.025f:.012f),Sec(g.barrelJoint,heavy?.039f:.021f,heavy?.039f:.021f),Sec(front+.03f,heavy?.045f:.024f,heavy?.045f:.024f)},32,metal,.23f);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,heavy?.050f:.018f),heavy?.064f:compact?.029f:.018f,heavy?.016f:.008f,heavy?.10f:.036f,metal,heavy?8:32);
  arRing(crown,g.muzzle+Vec3(0,0,.002f),heavy?.064f:compact?.029f:.018f,heavy?.016f:.008f,.004f,edge,heavy?8:32);
  if(lod<2&&heavy)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(crown,{side*.059f,g.muzzle.y,g.muzzle.z+.025f+i*.023f},{.012f,.024f,.009f},dark,.001f);
  auto& guard=arPart(out,"Handguard",classic?ARS_POLYMER:ARS_METAL).mesh;
  if(classic)extrude(guard,Mat4(),{Sec(rear-.015f,.034f,.030f,0,-.024f,3),Sec(-.78f,n==1?.049f:.038f,.036f,0,-.025f,3),Sec(g.barrelJoint,.030f,.025f,0,-.020f,3)},24,wood,.28f);
  else if(compact||heavy)extrude(guard,T(0,g.muzzle.y,0),{Sec(front+.035f,width*.95f,heavy?.068f:.048f,0,0,4),Sec(g.barrelJoint,width*.82f,heavy?.057f:.041f,0,0,4)},heavy?12:8,metal,.23f);
  else{
   arBlock(guard,{0,-.012f,(front+g.barrelJoint)*.5f},{chassis?.080f:.064f,.052f,front-g.barrelJoint+.035f},metal,.004f);
   for(int side:{-1,1})for(float y:{-.025f,.028f})arStrut(guard,{side*(chassis?.043f:.034f),y,front+.01f},{side*(chassis?.043f:.034f),y,g.barrelJoint},.006f,chassis?edge*.7f:metal);
  }
  if(lod<2&&!classic)for(int side:{-1,1})for(int i=0;i<(heavy?6:4);i++)arBlock(guard,{side*(compact?.048f:heavy?.064f:chassis?.041f:.034f),.026f,lerpf(front-.035f,g.barrelJoint+.035f,i/float(heavy?5:3))},{.002f,.013f,.037f},dark,.001f);
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  const float top=classic?.067f:heavy?.115f:compact?.090f:.075f;
  arBlock(rail,{0,(top+g.opticRail.y)*.5f,(rear+front)*.5f},{.037f,g.opticRail.y-top,rear-front},metal,.002f);
  if(chassis||marksman)arBlock(rail,{0,.065f,(front+g.barrelJoint)*.5f},{.032f,.025f,front-g.barrelJoint},metal,.001f);
  if(lod<2&&!classic)for(int i=0;i<9;i++)arBlock(rail,{0,g.opticRail.y+.001f,lerpf(rear-.02f,front+.02f,i/8.f)},{.043f,.005f,.008f},edge*.75f,.0005f);
 }
 {
  auto& m=arPart(out,"Stock",classic?ARS_POLYMER:ARS_METAL).mesh;
  if(classic){
   extrude(m,Mat4(),{Sec(-.044f,n==1?.047f:.043f,.077f,0,-.019f,3),Sec(-.14f,.040f,.068f,0,-.004f,3),Sec(rear+.045f,.022f,.030f,0,-.034f,3),Sec(rear-.04f,.033f,.030f,0,-.024f,3)},24,wood,.30f);
   arBlock(m,{0,.047f,-.16f},{.072f,.030f,n==1?.18f:.16f},wood,.008f);
   if(n==1){arBlock(m,{0,-.005f,-.064f},{.087f,.105f,.021f},poly,.005f);for(int side:{-1,1})cyl(m,basisZ({side*.046f,-.025f,-.10f},{float(side),0,0}),0,.007f,.011f,metal,16,.001f);}
  }else if(chassis||compact){
   for(int side:{-1,1})for(float y:{.027f,-.048f})arStrut(m,{side*.025f,y,rear-.015f},{side*.033f,y,-.046f},compact?.009f:.011f,metal);
   arBlock(m,{0,.063f,-.16f},{chassis?.083f:.067f,.037f,chassis?.20f:.13f},poly,.005f);
   arBlock(m,{0,-.012f,-.052f},{.076f,.125f,.025f},metal,.003f);
   if(compact)arBlock(m,{0,0,rear},{.076f,.12f,.038f},{.13f,.16f,.11f},.003f);
  }else if(marksman){
   cyl(m,T(0,.025f,0),rear-.02f,-.05f,.018f,metal,24,.001f);
   arStrut(m,{0,-.060f,rear-.005f},{0,-.065f,-.065f},.011f,metal);
   arBlock(m,{0,.058f,-.14f},{.060f,.037f,.15f},poly,.005f);arBlock(m,{0,-.01f,-.075f},{.065f,.135f,.065f},poly,.006f);
  }else{
   extrude(m,Mat4(),{Sec(-.042f,.060f,.090f,0,-.005f,4),Sec(-.18f,.054f,.068f,0,.020f,4),Sec(rear-.02f,.042f,.051f,0,.015f,4)},16,metal,.24f);
   arBlock(m,{0,.092f,-.18f},{.12f,.048f,.23f},poly,.006f);
  }
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;arBlock(pad,{0,-.022f,-.029f},{heavy?.135f:chassis?.10f:.09f,heavy?.23f:chassis?.20f:.17f,.028f},rubber,.005f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;
  if(n==3)extrude(grip,Mat4(),{Sec(rear-.015f,.025f,.031f,0,-.030f,3),Sec(g.primaryGrip.z,.026f,.037f,0,-.055f,3),Sec(g.primaryGrip.z-.10f,.032f,.030f,0,-.031f,3)},24,wood,.30f);
  else pillow(grip,T(g.primaryGrip)*RX(classic?-.48f:compact?-.42f:-.20f),{heavy?.071f:marksman?.047f:.054f,classic?.115f:.155f,heavy?.09f:.075f},classic?wood:poly,.005f,3.5f,20);
  if(n==1)arStrut(grip,{0,-.045f,g.primaryGrip.z+.025f},{0,-.021f,rear-.025f},.025f,wood);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;
  const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.019f,-.025f,z+.02f},{side*.019f,-.083f,z+.012f},{side*.019f,-.09f,z-.083f},{side*.019f,-.025f,z-.095f}},{.0035f,.0035f,.0035f,.0035f},metal,12);
  arBlock(trigger,{0,-.088f,z-.035f},{.042f,.006f,.10f},metal,.001f);tube(trigger,{{0,-.025f,z-.063f},{0,-.053f,z-.068f},{0,-.065f,z-.054f}},{.003f,.003f,.002f},edge,12);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  if(classic){
   arBlock(m,{0,0,0},{.058f,.015f,.105f},metal,.003f);
   // Longview's short box is recessed in the stock when seated. Keep the
   // visible floorplate restrained while giving the reload a real magazine.
   if(n==1||n==3)arBlock(m,{0,.025f,0},{.045f,.050f,.085f},metal,.002f);
  }
  else{
   const float tall=heavy?.25f:marksman?.21f:.19f;
   extrude(m,RX(PI*.5f),{Sec(-.09f,heavy?.045f:.031f,heavy?.070f:.048f,0,0,4),Sec(tall*.40f,heavy?.048f:.033f,heavy?.070f:.049f,0,marksman?-.012f:0,4),Sec(tall*.60f,heavy?.048f:.034f,heavy?.070f:.050f,0,marksman?-.033f:0,4)},16,metal,.23f);
   arBlock(m,{0,-tall*.60f,marksman?-.033f:0},{heavy?.108f:.078f,.020f,heavy?.155f:.11f},poly,.003f);
   if(lod<2)for(int side:{-1,1})for(int i=0;i<2;i++)arBlock(m,{side*(heavy?.048f:.034f),-.018f,.025f-i*.052f},{.005f,tall*.75f,.012f},edge*.65f,.001f);
  }
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  arStrut(action,{classic?.020f:0,.036f,g.charge.z},{g.charge.x,g.charge.y,g.charge.z},classic?.007f:.006f,edge);
  arBlock(action,g.charge,{.023f,.021f,classic?.026f:.044f},metal,.006f);
  auto& sight=arPart(out,"Sights",ARS_METAL).mesh;
  arBlock(sight,{0,(g.ironHeight+.047f)*.5f,g.barrelJoint+.02f},{.015f,g.ironHeight-.047f,.019f},metal,.002f);
  arBlock(sight,{0,g.ironHeight-.004f,g.barrelJoint+.02f},{.003f,.008f,.005f},edge,.0005f);
  arBlock(sight,{0,g.opticRail.y+.003f,g.ironRearZ},{.035f,.009f,.024f},metal,.001f);
 }
 scope(out,g,n,lod);
 if(compact||heavy){
  auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;
  const float height=heavy?.29f:.235f,half=heavy?.066f:.047f;
  for(int side:{-1,1})for(float z:{g.opticRail.z-.10f,g.opticRail.z+.10f})arStrut(m,{side*half,heavy?.10f:.075f,z},{side*half,height,z},heavy?.010f:.007f,metal);
  for(int side:{-1,1})arBlock(m,{side*half,height,g.opticRail.z},{heavy?.025f:.018f,.022f,.23f},metal,.003f);
  arBlock(m,{0,height,g.opticRail.z+.10f},{half*2,.022f,.025f},metal,.003f);
 }
 if(heavy){auto& m=arPart(out,"Stock_Foot",ARS_RUBBER).mesh;arStrut(m,{0,-.065f,-.15f},{0,-.22f,-.15f},.022f,metal);arBlock(m,{0,-.228f,-.15f},{.082f,.025f,.11f},rubber,.004f);}
 return out;
}
}
const ArsenalGeometry& arsenalSniperGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal precision rifle");return definitions[n-1];}
const ArsenalModel& arsenalSniperModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal precision rifle/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildSniper(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
