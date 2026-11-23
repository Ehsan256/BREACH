#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 metal(.16f,.18f,.20f),edge(.34f,.36f,.38f),poly(.075f,.085f,.095f),rubber(.03f,.035f,.04f),dark(.015f,.019f,.023f);
const ArsenalGeometry definitions[]={
 {"HG-01",{0,-.095f,-.145f},{-.016f,-.12f,-.165f},{0,-.125f,-.14f},{0,.028f,-.360f},{0,.068f,-.12f},{-.026f,.027f,-.12f},{.026f,.030f,-.20f},.078f,-.10f,.65f,-.075f,-.30f,false,false},
 {"HG-02",{0,-.104f,-.13f},{-.014f,-.125f,-.15f},{0,-.135f,-.125f},{0,.027f,-.315f},{0,.064f,-.11f},{-.023f,.025f,-.11f},{.023f,.027f,-.18f},.074f,-.09f,.57f,-.065f,-.27f,false,false},
 {"HG-03",{0,-.102f,-.16f},{-.020f,-.13f,-.18f},{0,-.14f,-.155f},{0,.036f,-.430f},{0,.086f,-.13f},{-.035f,.035f,-.12f},{.035f,.034f,-.23f},.101f,-.10f,.94f,-.065f,-.36f,false,false},
 {"HG-04",{0,-.095f,-.14f},{-.016f,-.12f,-.16f},{0,-.125f,-.135f},{0,.030f,-.340f},{0,.075f,-.105f},{-.028f,.030f,-.11f},{.028f,.030f,-.19f},.085f,-.09f,.63f,-.058f,-.29f,false,false},
 {"HG-05",{0,-.098f,-.145f},{-.016f,-.12f,-.165f},{0,-.132f,-.14f},{0,.028f,-.390f},{0,.064f,-.115f},{-.026f,.028f,-.11f},{.026f,.030f,-.21f},.076f,-.09f,.73f,-.065f,-.33f,false,false},
 {"HG-06",{0,-.108f,-.16f},{-.019f,-.13f,-.18f},{0,-.145f,-.155f},{0,.033f,-.455f},{0,.088f,-.125f},{-.031f,.034f,-.12f},{.031f,.033f,-.23f},.102f,-.10f,.90f,-.058f,-.39f,false,false}
};
ArsenalModel buildPistol(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 const bool slim=n==2,heavy=n==3,shell=n==4,classic=n==5,competition=n==6;const float width=heavy?.034f:competition?.030f:slim?.022f:shell?.027f:.026f;
 const float rear=g.stockJoint,front=g.muzzle.z+.003f,top=heavy?.073f:competition?.071f:shell?.063f:.055f;
 {
  auto& frame=arPart(out,"Body_Main",classic?ARS_METAL:ARS_POLYMER).mesh;
  extrude(frame,Mat4(),{Sec(rear+.004f,width*.80f,.018f,0,-.022f,3.5f),Sec(g.primaryGrip.z,width,.025f,0,-.018f,3.5f),Sec(front+.025f,width*.88f,shell?.025f:.020f,0,-.018f,3.5f)},20,poly,.27f);
  arBlock(frame,{0,-.004f,rear-.012f},{width*1.95f,.024f,.055f},poly,.005f);
  // The rear tang joins the grip/frame and extends the silhouette behind the slide.
  arBlock(frame,{0,-.009f,rear+.010f},{width*1.65f,.016f,shell?.067f:.045f},poly,.005f);
  if(heavy)arBlock(frame,{0,-.034f,-.275f},{.071f,.039f,.13f},metal,.004f);
  if(competition){extrude(frame,Mat4(),{Sec(front+.018f,.027f,.022f,0,-.023f,3.5f),Sec(-.28f,.032f,.036f,0,-.027f,3.5f),Sec(-.21f,.029f,.028f,0,-.020f,3.5f)},16,poly,.26f);arBlock(frame,{0,.002f,rear+.014f},{.062f,.026f,.070f},poly,.005f);for(int side:{-1,1})arBlock(frame,{side*.031f,-.024f,-.26f},{.004f,.027f,.075f},{.27f,.22f,.14f},.002f);}
  if(shell){for(int side:{-1,1})arBlock(frame,{side*(width+.001f),-.022f,-.225f},{.004f,.026f,.070f},edge*.55f,.002f);}
  if(lod==0)for(int side:{-1,1})for(float z:{g.primaryGrip.z-.032f,g.primaryGrip.z+.035f})cyl(frame,basisZ({side*(width+.001f),-.028f,z},{float(side),0,0}),0,.002f,.0023f,edge,12,.0004f);
 }
 {
  auto& slide=arPart(out,"Action",ARS_METAL).mesh;
  // Open front shell: the bore is never filled by the cap of a solid slide box.
  const float centre=(front+rear)*.5f,len=rear-front;
  if(classic)extrude(slide,Mat4(),{Sec(front,.025f,.014f,0,top-.007f,2),Sec(rear,.025f,.014f,0,top-.007f,2)},24,metal,.24f);
  else arBlock(slide,{0,top-.009f,centre},{width*2,.020f,len},metal,shell?.007f:heavy?.005f:.003f);
  for(int side:{-1,1})arBlock(slide,{side*(width-.0045f),.029f,centre},{.009f,heavy?.055f:.044f,len},metal,shell?.005f:.002f);
  arBlock(slide,{0,.009f,centre},{width*2,.012f,len},metal,.002f);
  arBlock(slide,{0,.030f,rear-.033f},{width*1.95f,heavy?.055f:.047f,.070f},metal,.004f);
  if(heavy)arBlock(slide,{0,top+.003f,centre},{.024f,.011f,len-.020f},edge*.65f,.002f);
  if(competition)for(int side:{-1,1})arBlock(slide,{side*.012f,top+.003f,centre},{.007f,.010f,len-.018f},edge*.65f,.001f);
  if(shell)extrude(slide,Mat4(),{Sec(front+.005f,.019f,.007f,0,top+.002f,3),Sec(rear-.025f,.016f,.013f,0,top+.005f,3)},12,metal,.24f);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<(heavy?4:slim?4:6);i++){
   float z=rear-.018f-i*(slim?.008f:.010f);
   arBlock(slide,{side*(width+.001f),.030f,z},{.002f,heavy?.038f:.027f,.003f},dark,.0006f,RX(-.18f));
  }
  if(shell&&lod<2)for(int side:{-1,1})for(int i=0;i<2;i++)arBlock(slide,{side*(width+.001f),.034f,front+.055f+i*.025f},{.002f,.012f,.015f},dark,.001f);
  auto& barrel=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  arRing(barrel,g.muzzle+Vec3(0,0,.039f),heavy?.014f:.011f,heavy?.010f:.008f,.062f,edge*.65f,32);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.006f),heavy?.019f:.015f,heavy?.010f:.008f,.012f,metal,32);
  // The exterior ring provides the visible dark muzzle edge without internals.
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  arBlock(rail,{0,(top+g.opticRail.y)*.5f,rear-.055f},{width*1.6f,std::max(.006f,g.opticRail.y-top),.047f},metal,.001f);
  auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
  arBlock(sights,{0,(top+g.ironHeight-.013f)*.5f,front+.025f},{.008f,g.ironHeight-.013f-top+.006f,.014f},metal,.001f);
  arBlock(sights,{0,g.ironHeight-.006f,front+.025f},{heavy?.007f:.004f,.013f,.009f},metal,.001f);
  for(int side:{-1,1})arBlock(sights,{side*(heavy?.014f:.011f),g.ironHeight-.006f,g.ironRearZ},{.006f,.013f,.016f},metal,.001f);
  arBlock(sights,{0,(top+.006f+g.ironHeight-.013f)*.5f,g.ironRearZ},{heavy?.035f:.029f,std::max(.010f,g.ironHeight-.013f-top-.006f+.008f),.016f},metal,.001f);
 }
 {
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 basis=T(g.primaryGrip)*RX(slim?-.16f:heavy||classic?-.28f:-.22f);
  const Vec3 furniture=classic?Vec3(.25f,.13f,.060f):poly;
  pillow(grip,basis,{width*1.85f,slim?.171f:heavy||competition?.172f:.155f,heavy?.085f:.073f},furniture,shell?.010f:.006f,classic?2.8f:3.3f,24);
  if(!slim)arBlock(grip,basis.transformPoint({0,-.065f,0}),{width*2.12f,.027f,heavy?.093f:.079f},poly,.005f);
  if(lod<2)for(int side:{-1,1}){
   arBlock(grip,basis.transformPoint({side*(width-.001f),-.010f,0}),{.005f,heavy?.115f:.10f,heavy?.066f:.052f},classic?furniture*.8f:shell?edge*.45f:rubber,.003f);
   if(classic&&lod==0)for(float y:{-.047f,.034f})cyl(grip,basis*basisZ({side*(width+.002f),y,0},{float(side),0,0}),0,.002f,.003f,edge,12,.0005f);
   if(lod==0)for(int row=0;row<7;row++)for(int col=0;col<3;col++)arBlock(grip,basis.transformPoint({side*(width+.002f),-.05f+row*.014f,-.016f+col*.016f}),{.0015f,.003f,.003f},poly*.65f,.0003f);
  }
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& mag=p.mesh;
  pillow(mag,RX(slim?-.16f:heavy?-.28f:-.22f),{width*1.25f,slim?.12f:.11f,.053f},metal,.002f,4,16);
  arBlock(mag,{0,slim?-.058f:-.051f,.010f},{width*1.95f,heavy?.022f:.017f,heavy?.080f:.070f},poly,.003f);
  if(competition)arBlock(mag,{0,-.056f,.012f},{.080f,.028f,.090f},poly,.004f);
  auto& trigger=arPart(out,"Trigger_Group",ARS_POLYMER).mesh;const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.014f,-.025f,z-.032f},{side*.014f,-.076f,z-.043f},{side*.014f,-.085f,z-.09f},{side*.014f,-.067f,z-.13f},{side*.014f,-.020f,z-.13f}},{.004f,.004f,.004f,.004f,.004f},poly,12);
  arBlock(trigger,{0,-.080f,z-.08f},{.031f,.008f,.075f},poly,.002f);
  tube(trigger,{{0,-.029f,z-.09f},{0,-.053f,z-.10f},{0,-.066f,z-.085f}},{.0035f,.0035f,.0025f},metal,12);
 }
 if(heavy||classic){auto& m=arPart(out,"Hammer",ARS_METAL).mesh;arStrut(m,{0,-.005f,rear+.008f},{0,classic?.028f:.042f,rear+.027f},classic?.006f:.008f,metal);arBlock(m,{0,classic?.031f:.044f,rear+.030f},{.025f,.012f,.025f},edge,.002f);}
 if(competition){auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;arBlock(m,{0,.009f,0},{.045f,.018f,.065f},metal,.002f);for(int side:{-1,1})arBlock(m,{side*.022f,.044f,0},{.008f,.046f,.055f},metal,.002f);for(float y:{.022f,.067f})arBlock(m,{0,y,0},{.052f,.008f,.055f},metal,.002f);arLens(out,g,lod,.017f,.028f);}
 return out;
}
}
const ArsenalGeometry& arsenalPistolGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal pistol");return definitions[n-1];}
const ArsenalModel& arsenalPistolModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal pistol/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildPistol(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
