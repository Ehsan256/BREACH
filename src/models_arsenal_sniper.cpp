#include "arsenal_hard.h"
#include <stdexcept>
using namespace arsenal_hard;
namespace {
const Vec3 metal(.20f,.215f,.23f),edge(.34f,.36f,.38f),rubber(.05f,.055f,.06f),wood(.30f,.155f,.070f),dark(.022f,.026f,.030f);
const ArsenalGeometry definitions[]={
 {"SR-01",{0,-.10f,-.48f},{0,-.025f,-.88f},{0,-.048f,-.60f},{0,.036f,-1.48f},{0,.087f,-.55f},{.066f,.02f,-.46f},{.040f,.035f,-.53f},.110f,-.40f,1.38f,-.34f,-1.05f,false,false,.050f,.17f},
 {"SR-02",{0,-.115f,-.49f},{0,-.024f,-.92f},{0,-.12f,-.61f},{0,.040f,-1.55f},{0,.088f,-.57f},{.070f,.027f,-.48f},{.040f,.038f,-.55f},.112f,-.40f,1.57f,-.33f,-1.13f,true,false,.052f,.18f},
 {"SR-03",{0,-.08f,-.43f},{0,-.020f,-.86f},{0,-.043f,-.58f},{0,.035f,-1.50f},{0,.075f,-.52f},{.055f,.015f,-.43f},{.036f,.032f,-.51f},.101f,-.38f,1.30f,-.31f,-1.02f,false,false,.048f,.15f},
 {"SR-04",{0,-.125f,-.43f},{0,-.025f,-.76f},{0,-.14f,-.55f},{0,.036f,-1.15f},{0,.092f,-.48f},{-.062f,.036f,-.44f},{.044f,.036f,-.48f},.116f,-.35f,1.48f,-.29f,-.96f,true,false,.050f,.15f},
 {"SR-05",{0,-.11f,-.50f},{0,-.026f,-.91f},{0,-.13f,-.64f},{0,.035f,-1.43f},{0,.084f,-.57f},{-.048f,.030f,-.49f},{.036f,.032f,-.54f},.108f,-.41f,1.25f,-.34f,-1.08f,true,false,.048f,.17f},
 {"SR-06",{0,-.15f,-.59f},{0,-.035f,-1.04f},{0,-.17f,-.74f},{0,.045f,-1.83f},{0,.114f,-.69f},{-.068f,.045f,-.58f},{.054f,.042f,-.65f},.140f,-.44f,2.25f,-.39f,-1.35f,false,false,.056f,.19f}
};

void scope(ArsenalModel& out,const ArsenalGeometry& g,int n,int lod){
 auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
 const float axis=g.opticAxisHeight,rear=g.opticRearOffset,front=n==6?-.24f:n==2?-.21f:n==3?-.15f:-.19f;
 const float tube=n==6?.022f:n==5?.0175f:.019f,bell=n==6?.034f:n==2?.032f:n==4?.030f:n==3?.025f:.028f;
 const Vec3 body=metal*.62f;
 // Open annuli keep the optical axis clear; the glass is a separate transparent part.
 arRing(m,{0,axis,(rear+front)*.5f-.012f},tube,.014f,rear-front-.050f,body,32);
 arRing(m,{0,axis,front+.030f},bell*.86f,.0145f,.028f,body,32);
 arRing(m,{0,axis,front},bell,bell-.0035f,.056f,body,36);
 arRing(m,{0,axis,front-.029f},bell+.0012f,bell-.0045f,.005f,edge*.75f,36);
 // eyepiece: thin rim around a wide lens, stepped down to the tube
 arRing(m,{0,axis,rear-.052f},tube+.003f,.0145f,.034f,metal,32);
 arRing(m,{0,axis,rear-.018f},tube+.0065f,tube+.002f,.040f,body,36);
 arRing(m,{0,axis,rear},tube+.0072f,tube+.0025f,.006f,edge*.75f,36);
 for(float z:{-.075f,.055f}){
  plate(m,{0,(axis-tube)*.5f,z},{.030f,axis-tube+.006f,.026f},metal,.003f);
  arRing(m,{0,axis,z},tube+.0042f,tube-.001f,.024f,metal,28);
  if(lod<2)for(int side:{-1,1})plate(m,{side*(tube+.003f),axis,z},{.009f,.010f,.022f},edge*.8f,.002f);
 }
 cyl(m,basisZ({0,axis+tube-.002f,-.012f},{0,1,0}),0,n==6?.021f:.017f,n==3?.009f:.0125f,metal,24,.0015f);
 cyl(m,basisZ({tube-.002f,axis,-.012f},{1,0,0}),0,.016f,.0115f,metal,24,.0015f);
 if(lod==0){
  cyl(m,basisZ({0,axis+tube+(n==6?.019f:.015f),-.012f},{0,1,0}),0,.0025f,.0095f,edge,24,.0005f);
  auto& lens=arPart(out,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);
  lens.mesh.addDisc({0,axis,rear-.004f},{0,0,1},{1,0,0},{0,1,0},tube+.002f,32,Vec3(1),.05f);
 }
}

ArsenalModel buildSniper(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 const bool classic=n==1||n==3,chassis=n==2,compact=n==4,marksman=n==5,heavy=n==6;
 const float rear=g.stockJoint,front=heavy?-.92f:compact?-.67f:-.73f,nose=g.barrelJoint,axis=g.muzzle.y;
 const float w=heavy?.046f:compact?.038f:chassis?.034f:marksman?.030f:.034f;
 const float top=g.opticRail.y-.012f,low=g.supportGrip.y-(heavy?.012f:.008f);
 // Each rifle has its own furniture colour over the same gunmetal.
 const Vec3 kit=chassis?Vec3(.56f,.60f,.63f):compact?Vec3(.24f,.27f,.19f):marksman?Vec3(.40f,.33f,.23f):heavy?Vec3(.37f,.35f,.28f):wood;
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  if(classic){cyl(m,T(0,.033f,0),front,rear,.031f,metal,32,.002f,.22f);arBlock(m,{0,.005f,(rear+front)*.5f},{.062f,.039f,rear-front},metal*.85f,.005f);
   cyl(m,T(0,.033f,0),rear-.006f,rear+.022f,.021f,metal*1.2f,24,.004f,.22f);
   plate(m,{0,.066f,front+.045f},{.030f,.012f,.060f},metal,.003f);plate(m,{0,.066f,rear-.045f},{.030f,.012f,.060f},metal,.003f);}
  else{
   slab(m,{{rear+.010f,.030f},{rear+.010f,-.014f},{rear-.026f,-.038f},{front+.040f,-.038f},{front+.004f,-.016f},{front+.004f,.030f}},-w*.90f,w*.90f,kit*.88f,.006f);
   slab(m,{{rear+.012f,.020f},{rear+.012f,top-.026f},{rear-.024f,top-.002f},{front+.030f,top-.002f},{front-.004f,top-.022f},{front-.004f,.020f}},-w,w,heavy?kit:metal,heavy?.010f:.007f);
   plate(m,{0,-.044f,g.magazineSeat.z},{w*1.7f,.030f,heavy?.165f:.118f},kit*.80f,.004f);
   if(heavy)for(int side:{-1,1}){plate(m,{side*(w+.001f),.040f,front+.105f},{.006f,.050f,.150f},kit*.72f,.003f);plate(m,{side*(w+.001f),.040f,rear-.060f},{.006f,.050f,.070f},kit*.72f,.003f);}
   if(lod<2)for(int side:{-1,1})plate(m,{side*(w*.90f+.001f),-.018f,g.primaryGrip.z+.020f},{.004f,.018f,.080f},kit*.60f,.002f);
  }
  const float wall=classic?.031f:w;
  plate(m,{wall+.0005f,.038f,g.eject.z},{.004f,.024f,heavy?.110f:.080f},dark,.001f);
  if(lod<2&&!classic)plate(m,{-wall-.0005f,.040f,g.eject.z},{.003f,.006f,.150f},dark,.0008f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)pin(m,float(side),wall*(classic?.96f:.90f)+.001f,classic?.010f:-.012f,rear-.04f-i*(heavy?.17f:.11f),.0045f,edge);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  const float r0=heavy?.0195f:compact?.019f:chassis?.0145f:.0115f,r1=heavy?.030f:compact?.019f:.019f;
  extrude(m,T(0,axis,0),{Sec(g.muzzle.z+.03f,r0,r0),Sec(nose,r1*.86f,r1*.86f),Sec(front+.03f,r1,r1)},32,metal*.90f,.23f);
  if(lod<2&&(heavy||chassis))for(int i=0;i<6;i++){const float a=i*PI/3+PI/6,r=(r0+r1*.86f)*.5f;plate(m,{std::cos(a)*(r-.0005f),axis+std::sin(a)*(r-.0005f),(nose+g.muzzle.z)*.5f},{.004f,.004f,(nose-g.muzzle.z)*.62f},metal*.42f,.001f,RZ(a));}
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  if(heavy){
   // arrowhead brake: two baffles with an open port between them
   for(float z:{.020f,.074f})arRing(crown,g.muzzle+Vec3(0,0,z),z<.05f?.045f:.040f,.015f,.034f,metal*.75f,8);
   arRing(crown,g.muzzle+Vec3(0,0,.047f),.024f,.015f,.030f,metal*.45f,16);
   arRing(crown,g.muzzle+Vec3(0,0,.0025f),.046f,.015f,.005f,edge*.75f,8);
  }else{
   const float mr=compact?.029f:chassis?.024f:.0165f,len=compact?.110f:chassis?.060f:.036f;
   arRing(crown,g.muzzle+Vec3(0,0,len*.5f),mr,.008f,len,metal*.72f,32);
   arRing(crown,g.muzzle+Vec3(0,0,.002f),mr+.0006f,.008f,.004f,edge,32);
   if(lod<2&&chassis)for(int side:{-1,1})for(int i=0;i<2;i++)plate(crown,{side*(mr-.001f),axis,g.muzzle.z+.016f+i*.020f},{.004f,.020f,.010f},dark,.001f);
  }
  auto& guard=arPart(out,"Handguard",classic?ARS_POLYMER:ARS_METAL).mesh;
  if(classic)extrude(guard,Mat4(),{Sec(rear-.015f,.034f,.030f,0,-.024f,3),Sec(-.78f,n==1?.042f:.036f,.034f,0,-.024f,3),Sec(nose,.027f,.023f,0,-.018f,3)},24,wood,.28f);
  else{
   const float hw=w*(marksman?.94f:.92f),high=std::min(top-.010f,axis+r1+(heavy?.014f:.012f));
   slab(guard,{{front+.012f,high},{front+.012f,low+.010f},{front-.012f,low},{nose+.060f,low},{nose+.004f,low+.026f},{nose+.004f,high-.012f},{nose+.030f,high}},-hw,hw,kit,heavy?.013f:.010f);
   if(lod<2)for(int side:{-1,1})for(int i=0;i<(compact?3:5);i++)plate(guard,{side*(hw+.0002f),(low+high)*.5f+.006f,lerpf(front-.040f,nose+.055f,i/float(compact?2:4))},{.003f,.013f,compact?.042f:.044f},kit*.30f,.001f);
   if(lod<2)for(int i=0;i<(compact?3:5);i++)plate(guard,{0,high+.0002f,lerpf(front-.040f,nose+.060f,i/float(compact?2:4))},{.014f,.003f,.036f},kit*.30f,.001f);
   if(marksman||chassis)plate(guard,{0,high+.004f,nose+.060f},{.026f,.010f,.090f},metal,.002f);
  }
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  const float a=classic?rear-.020f:rear-.030f,b=classic?front+.020f:front+.040f;
  plate(rail,{0,(top+g.opticRail.y)*.5f-.002f,(a+b)*.5f},{.030f,g.opticRail.y-top+.004f,a-b},metal*.85f,.002f);
  if(lod<2&&!classic)for(int i=0;i<13;i++)plate(rail,{0,g.opticRail.y,lerpf(a-.010f,b+.010f,i/12.f)},{.038f,.006f,.009f},metal*1.15f,.0012f);
 }
 {
  auto& m=arPart(out,"Stock",classic?ARS_POLYMER:ARS_METAL).mesh;
  if(classic){
   extrude(m,Mat4(),{Sec(-.044f,n==1?.036f:.035f,.074f,0,-.019f,3),Sec(-.14f,.033f,.064f,0,-.006f,3),Sec(rear+.045f,.023f,.030f,0,-.032f,3),Sec(rear-.04f,.033f,.030f,0,-.024f,3)},24,wood,.30f);
   arBlock(m,{0,.043f,-.16f},{.050f,.026f,n==1?.17f:.15f},wood*.9f,.008f);
   if(n==1&&lod==0)for(int side:{-1,1})cyl(m,basisZ({side*.034f,-.025f,-.10f},{float(side),0,0}),0,.004f,.009f,metal,16,.001f);
  }else if(chassis||compact||marksman){
   // open skeleton: straight top beam, raked lower beam and an upright butt plate
   slab(m,{{-.036f,.044f},{-.036f,.012f},{rear-.010f,.002f},{rear-.010f,.044f}},-.017f,.017f,kit,.007f);
   slab(m,{{-.036f,-.062f},{-.036f,-.100f},{-.080f,-.100f},{rear+.030f,-.036f},{rear-.012f,-.036f},{rear-.012f,.000f},{rear+.040f,-.006f},{-.085f,-.062f}},-.014f,.014f,kit*.82f,.006f);
   slab(m,{{-.034f,.046f},{-.034f,-.102f},{-.058f,-.102f},{-.058f,.046f}},-.020f,.020f,kit,.006f);
   plate(m,{0,.054f,-.140f},{.038f,.020f,compact?.110f:.145f},kit*.62f,.006f);
   if(lod<2)for(int side:{-1,1})cyl(m,basisZ({side*.017f,.030f,-.110f},{float(side),0,0}),0,.006f,.009f,edge,20,.001f);
  }else{
   slab(m,{{-.036f,.066f},{-.036f,-.105f},{-.075f,-.112f},{-.190f,-.050f},{rear-.006f,-.036f},{rear-.006f,.056f},{-.300f,.060f},{-.270f,.066f}},-.026f,.026f,kit,.009f);
   plate(m,{0,.071f,-.155f},{.044f,.018f,.170f},kit*.55f,.006f);
   if(lod<2)for(int side:{-1,1})plate(m,{side*.0255f,.004f,-.145f},{.003f,.040f,.13f},kit*.52f,.0015f);
  }
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;plate(pad,{0,-.024f,-.024f},{classic?.064f:heavy?.062f:.048f,heavy?.185f:.158f,.026f},rubber,.007f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;
  if(n==3)extrude(grip,Mat4(),{Sec(rear-.015f,.025f,.031f,0,-.030f,3),Sec(g.primaryGrip.z,.026f,.037f,0,-.055f,3),Sec(g.primaryGrip.z-.10f,.032f,.030f,0,-.031f,3)},24,wood,.30f);
  else pillow(grip,T(g.primaryGrip)*RX(classic?-.48f:compact?-.42f:-.20f),{heavy?.058f:marksman?.046f:.050f,classic?.115f:.150f,heavy?.080f:.068f},classic?wood:chassis?Vec3(.16f,.175f,.19f):kit*.72f,.006f,3.2f,20);
  if(n==1)arStrut(grip,{0,-.045f,g.primaryGrip.z+.025f},{0,-.021f,rear-.025f},.023f,wood);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;
  const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.015f,-.025f,z+.02f},{side*.015f,-.083f,z+.012f},{side*.015f,-.09f,z-.083f},{side*.015f,-.025f,z-.095f}},{.0035f,.0035f,.0035f,.0035f},metal,12);
  plate(trigger,{0,-.088f,z-.035f},{.034f,.006f,.10f},metal,.001f);tube(trigger,{{0,-.025f,z-.063f},{0,-.053f,z-.068f},{0,-.065f,z-.054f}},{.003f,.003f,.002f},edge,12);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  if(classic){
   arBlock(m,{0,0,0},{.058f,.015f,.105f},metal,.003f);
   // Longview's short box is recessed in the stock when seated. Keep the
   // visible floorplate restrained while giving the reload a real magazine.
   arBlock(m,{0,.025f,0},{.045f,.050f,.085f},metal,.002f);
  }
  else{
   const float tall=heavy?.23f:marksman?.20f:.17f,half=heavy?.036f:.025f,depth=heavy?.068f:.047f,lean=marksman?.030f:0;
   slab(m,{{depth,.090f},{depth-lean*.30f,-tall*.20f},{depth-lean,-tall*.60f},{-depth-lean,-tall*.60f},{-depth-lean*.30f,-tall*.20f},{-depth,.090f}},-half,half,metal*.95f,.006f);
   plate(m,{0,-tall*.60f,-lean},{half*2+.010f,.018f,depth*2+.012f},kit*.55f,.004f);
   if(lod<2)for(int side:{-1,1})for(int i=0;i<2;i++)plate(m,{side*(half+.0004f),-.022f,(i?-.42f:.42f)*depth-lean*.30f},{.004f,tall*.62f,.010f},metal*.60f,.001f,RX(marksman?.16f:0));
  }
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  arStrut(action,{classic?.020f:0,.036f,g.charge.z},{g.charge.x,g.charge.y,g.charge.z},classic?.0065f:.0055f,edge);
  if(classic||chassis)ellipsoid(action,g.charge,{.0125f,.0125f,.0135f},metal*.7f,18,10);
  else plate(action,g.charge,{.022f,.018f,.040f},metal*.7f,.005f);
  auto& sight=arPart(out,"Sights",ARS_METAL).mesh;
  slab(sight,{{nose+.038f,axis+.010f},{nose+.006f,axis+.010f},{nose+.016f,g.ironHeight},{nose+.022f,g.ironHeight}},-.003f,.003f,metal,.0008f);
  plate(sight,{0,g.opticRail.y+.003f,g.ironRearZ},{.032f,.008f,.020f},metal,.001f);
  for(int side:{-1,1})plate(sight,{side*.010f,g.ironHeight-.008f,g.ironRearZ},{.005f,.018f,.012f},metal,.001f);
 }
 scope(out,g,n,lod);
 if(compact||heavy){auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;foldedHandle(m,w,heavy?.066f:.058f,heavy?-.80f:-.585f,heavy?.080f:.055f,metal,rubber);}
 if(heavy){auto& m=arPart(out,"Stock_Foot",ARS_RUBBER).mesh;arStrut(m,{0,-.065f,-.115f},{0,-.150f,-.115f},.011f,metal);plate(m,{0,-.154f,-.115f},{.050f,.016f,.060f},rubber,.004f);}
 return out;
}
}
const ArsenalGeometry& arsenalSniperGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal precision rifle");return definitions[n-1];}
const ArsenalModel& arsenalSniperModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal precision rifle/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildSniper(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
