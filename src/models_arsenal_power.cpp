#include "arsenal_hard.h"
using namespace arsenal_hard;
// SP-02 CYCLONE (rotary) and SP-04 ASTERION (energy rifle). Both keep every part below the sight line.
namespace {
const Vec3 metal(.20f,.215f,.23f),edge(.34f,.36f,.38f),rubber(.05f,.055f,.06f),dark(.022f,.026f,.030f);

void gripAndTrigger(ArsenalModel& out,const ArsenalGeometry& g,int lod,float width,Vec3 color){
 auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 basis=T(g.primaryGrip)*RX(-.18f);
 pillow(grip,basis,{width,.170f,.082f},color,.008f,3.f,20);
 if(lod<2)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,basis.transformPoint({side*(width*.5f-.001f),-.055f+i*.025f,0}),{.003f,.006f,.056f},color*.5f,.001f);
 auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
 for(int side:{-1,1})tube(trigger,{{side*.017f,-.040f,z+.025f},{side*.017f,-.108f,z+.01f},{side*.017f,-.120f,z-.090f},{side*.017f,-.036f,z-.115f}},{.0045f,.0045f,.0045f,.0045f},metal,12);
 plate(trigger,{0,-.117f,z-.040f},{.038f,.008f,.104f},metal,.002f);tube(trigger,{{0,-.040f,z-.08f},{0,-.075f,z-.088f},{0,-.091f,z-.069f}},{.004f,.004f,.003f},edge,12);
}
void sights(ArsenalModel& out,const ArsenalGeometry& g,float z,float foot){
 auto& m=arPart(out,"Sights",ARS_METAL).mesh;
 slab(m,{{z+.026f,foot},{z-.010f,foot},{z,g.ironHeight},{z+.008f,g.ironHeight}},-.0035f,.0035f,metal,.001f);
 plate(m,{0,g.opticRail.y+.004f,g.ironRearZ},{.038f,.008f,.026f},metal,.002f);
 for(int side:{-1,1})plate(m,{side*.0115f,g.ironHeight-.006f,g.ironRearZ},{.006f,.016f,.014f},metal,.0015f);
}
void rail(ArsenalModel& out,const ArsenalGeometry& g,int lod,float top){
 auto& m=arPart(out,"Top_Rail",ARS_METAL).mesh;const float a=g.ironRearZ+.022f,b=g.opticRail.z-.090f;
 plate(m,{0,(top+g.opticRail.y)*.5f-.002f,(a+b)*.5f},{.032f,g.opticRail.y-top+.004f,a-b},metal*.85f,.002f);
 if(lod<2)for(int i=0;i<11;i++)plate(m,{0,g.opticRail.y-.001f,lerpf(a-.008f,b+.008f,i/10.f)},{.042f,.006f,.009f},metal*1.15f,.0012f);
}
}

ArsenalModel buildArsenalRotary(const ArsenalGeometry& g,int lod){
 ArsenalModel out;DetailScope detail(lod);
 const Vec3 kit(.26f,.28f,.20f),amber(.50f,.34f,.08f);
 const float rear=g.stockJoint,front=-.80f,axis=g.muzzle.y,r=.062f;
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  // gear housing, then the slimmer drive section that carries the bearing plates
  cyl(m,T(0,axis,0),rear-.110f,rear+.012f,r*.88f,kit,36,.012f,.24f);
  cyl(m,T(0,axis,0),front+.060f,rear-.106f,r,metal,36,.004f,.24f);
  for(int i=0;i<4;i++)arRing(m,{0,axis,rear-.150f-i*.052f},r+.0045f,r-.003f,.013f,metal*.62f,36);
  arRing(m,{0,axis,front+.044f},r+.012f,.030f,.042f,metal*1.15f,12);
  arRing(m,{0,axis,front+.070f},r+.0085f,r-.004f,.009f,amber,12);
  if(lod==0)for(int i=0;i<6;i++){const float a=i*PI/3+PI/6;cyl(m,T(std::cos(a)*(r+.004f),axis+std::sin(a)*(r+.004f),0),rear+.006f,rear+.0115f,.0055f,edge,12,.001f);}
  // spine under the rail and the lower receiver around grip and feed
  slab(m,{{rear-.004f,axis+r*.70f},{rear-.012f,g.opticRail.y-.012f},{front+.110f,g.opticRail.y-.012f},{front+.070f,axis+r*.70f}},-.022f,.022f,metal*1.15f,.004f);
  slab(m,{{rear+.004f,axis-r*.55f},{rear-.004f,-.056f},{front+.050f,-.056f},{front+.036f,axis-r*.55f}},-.046f,.046f,kit,.008f);
  // feed throat reaches the side drum of ammunition
  plate(m,{.058f,.020f,g.magazineSeat.z},{.036f,.070f,.120f},metal*.80f,.006f);
  plate(m,{-.0465f,-.022f,rear-.17f},{.004f,.030f,.12f},kit*.55f,.0015f);
  arStrut(m,{-r*.8f,g.charge.y,g.charge.z},g.charge,.006f,edge);plate(m,g.charge,{.020f,.022f,.048f},metal*.6f,.005f);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;arRing(m,{0,axis,-.905f},.0745f,.064f,.024f,metal*.80f,24);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.024f),.0715f,.0630f,.022f,metal*.70f,28);arRing(crown,g.muzzle+Vec3(0,0,.006f),.0715f,.0630f,.012f,edge*.80f,28);
  auto& guard=arPart(out,"Handguard",ARS_METAL).mesh;
  slab(guard,{{front+.060f,-.030f},{front+.060f,-.066f},{g.barrelJoint+.010f,-.066f},{g.barrelJoint-.010f,-.052f},{g.barrelJoint-.010f,-.030f}},-.030f,.030f,kit,.007f);
  for(float z:{-.845f,-.905f,-.965f})plate(guard,{0,-.036f,z},{.046f,.024f,.022f},metal,.004f);
  auto& support=arPart(out,"Foregrip",ARS_POLYMER).mesh;
  plate(support,{0,-.072f,g.supportGrip.z},{.052f,.020f,.076f},kit*.6f,.004f);
  pillow(support,T(g.supportGrip)*RX(-.10f),{.056f,.150f,.066f},kit*.75f,.008f,3.f,20);
 }
 {
  auto& stock=arPart(out,"Stock",ARS_POLYMER).mesh;
  slab(stock,{{-.036f,.058f},{-.036f,-.112f},{-.064f,-.120f},{-.150f,-.052f},{rear+.006f,-.030f},{rear+.006f,.046f},{-.215f,.058f}},-.026f,.026f,kit,.009f);
  plate(stock,{0,.063f,-.125f},{.044f,.016f,.140f},kit*.60f,.006f);
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;plate(pad,{0,-.026f,-.024f},{.066f,.182f,.026f},rubber,.007f);
 }
 gripAndTrigger(out,g,lod,.062f,kit*.75f);
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  slab(m,{{.105f,.062f},{.105f,-.075f},{.088f,-.092f},{-.088f,-.092f},{-.105f,-.075f},{-.105f,.062f},{-.085f,.084f},{.085f,.084f}},-.056f,.058f,kit,.010f);
  for(float z:{-.055f,.055f})plate(m,{.001f,-.004f,z},{.124f,.182f,.016f},kit*.70f,.004f);
  plate(m,{.059f,.018f,0},{.006f,.050f,.070f},amber,.002f);
  if(lod<2)plate(m,{0,.086f,0},{.030f,.012f,.090f},metal,.004f);
  if(lod<2)plate(m,{0,.010f,.106f},{.060f,.060f,.006f},kit*.70f,.002f);
 }
 {
  auto& m=arPart(out,"Action",ARS_METAL).mesh;
  cyl(m,T(0,axis,0),g.muzzle.z+.055f,front+.026f,.017f,metal*.55f,16,.001f);
  for(int i=0;i<6;i++){const float a=2*PI*i/6;const Vec3 at(std::cos(a)*.044f,axis+std::sin(a)*.044f,0);
   cyl(m,T(at),g.muzzle.z,front+.026f,.0130f,metal*1.15f,20,.001f,.23f);cyl(m,T(at),g.muzzle.z-.0008f,g.muzzle.z+.003f,.0075f,dark,12);}
  for(float z:{-.985f,-1.140f})arRing(m,{0,axis,z},.0610f,.018f,.016f,metal*.75f,28);
  arRing(m,g.muzzle+Vec3(0,0,.024f),.0635f,.018f,.018f,metal*.65f,28);
 }
 sights(out,g,front+.050f,axis+r);
 rail(out,g,lod,g.opticRail.y-.013f);
 reflexSight(out,g,lod,metal*.75f,edge);
 {auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;foldedHandle(m,-r+.003f,axis+.020f,-.665f,.050f,metal,rubber);}
 return out;
}

ArsenalModel buildArsenalEnergy(const ArsenalGeometry& g,int lod){
 ArsenalModel out;DetailScope detail(lod);
 const Vec3 shell(.52f,.55f,.57f),core(.15f,.17f,.19f),accent(.12f,.34f,.40f);
 const float rear=g.stockJoint,front=-.86f,axis=g.muzzle.y,w=.043f,nose=g.barrelJoint,top=g.opticRail.y-.012f;
 {
  auto& m=arPart(out,"Body_Main",ARS_POLYMER).mesh;
  slab(m,{{rear+.010f,.050f},{rear+.010f,-.020f},{rear-.040f,-.046f},{front+.030f,-.046f},{front,-.026f},{front,.050f}},-w*.86f,w*.86f,core,.006f);
  // pale shell over a dark core: upper cowl and a raked lower panel with the light strip between them
  slab(m,{{rear+.012f,.022f},{rear+.012f,top-.026f},{rear-.030f,top},{front+.090f,top},{front-.004f,top-.030f},{front-.004f,.034f},{front+.060f,.022f}},-w,w,shell,.010f);
  slab(m,{{rear-.055f,-.012f},{rear-.100f,-.052f},{front+.060f,-.052f},{front+.004f,-.026f},{front+.004f,-.012f}},-w*.98f,w*.98f,shell*.82f,.007f);
  plate(m,{0,top-.001f,rear-.050f},{w*1.1f,.006f,.050f},core,.002f);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<4;i++)plate(m,{side*(w+.0002f),top*.5f+.018f,rear-.075f-i*.022f},{.003f,.030f,.008f},core,.001f,RX(-.45f));
  plate(m,{-w*.90f,-.018f,g.magazineSeat.z},{.030f,.075f,.150f},core,.005f);
  if(lod==0)for(int side:{-1,1})for(float z:{rear-.030f,front+.040f})pin(m,float(side),w+.001f,.052f,z,.005f,edge);
 }
 rail(out,g,lod,top);
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  arRing(m,{0,axis,(g.muzzle.z+.080f+front)*.5f},.0235f,.012f,front-g.muzzle.z-.080f+.03f,metal,28);
  for(int i=0;i<4;i++)arRing(m,{0,axis,nose+.010f-i*.026f},.031f,.022f,.010f,i==1?accent:metal*.8f,28);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.045f),.034f,.014f,.090f,core*1.2f,12);
  arRing(crown,g.muzzle+Vec3(0,0,.004f),.036f,.014f,.008f,edge,12);arRing(crown,g.muzzle+Vec3(0,0,.060f),.0365f,.030f,.012f,accent,12);
  auto& guard=arPart(out,"Handguard",ARS_POLYMER).mesh;
  slab(guard,{{front+.006f,top-.032f},{front+.006f,axis+.026f},{nose+.040f,axis+.026f},{nose+.006f,axis+.030f},{nose+.030f,top-.040f}},-w*.70f,w*.70f,shell,.007f);
  slab(guard,{{front+.012f,.010f},{front+.012f,-.046f},{nose+.050f,-.046f},{nose+.004f,-.020f},{nose+.004f,.010f}},-w*.82f,w*.82f,core,.009f);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<4;i++)plate(guard,{side*w*.82f,-.016f,lerpf(front-.040f,nose+.060f,i/3.f)},{.003f,.022f,.036f},shell*.8f,.001f);
  plate(guard,{0,axis,nose+.016f},{w*1.36f,.058f,.020f},core,.004f);
  auto& support=arPart(out,"Foregrip",ARS_POLYMER).mesh;
  slab(support,{{g.supportGrip.z+.085f,-.040f},{g.supportGrip.z+.070f,-.078f},{g.supportGrip.z-.055f,-.078f},{g.supportGrip.z-.085f,-.040f}},-.030f,.030f,rubber*1.6f,.008f);
 }
 {
  auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
  slab(m,{{-.036f,.060f},{-.036f,.010f},{rear-.006f,-.006f},{rear-.006f,.056f}},-.024f,.024f,shell,.008f);
  slab(m,{{-.036f,.016f},{-.036f,-.112f},{-.066f,-.118f},{-.200f,-.034f},{rear-.006f,-.030f},{rear-.006f,.006f},{-.215f,.000f},{-.095f,-.050f},{-.082f,.014f}},-.018f,.018f,core,.007f);
  plate(m,{0,.063f,-.150f},{.042f,.014f,.140f},core,.005f);
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;plate(pad,{0,-.024f,-.024f},{.056f,.178f,.026f},rubber,.007f);
 }
 gripAndTrigger(out,g,lod,.052f,core);
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  // side power cell: rounded housing with bright end caps
  slab(m,{{.105f,.044f},{.105f,-.040f},{.085f,-.056f},{-.085f,-.056f},{-.105f,-.040f},{-.105f,.044f},{-.088f,.056f},{.088f,.056f}},-.042f,.040f,core*1.25f,.010f);
  for(float z:{-.078f,.078f})plate(m,{-.001f,0,z},{.092f,.120f,.018f},shell,.005f);
  plate(m,{-.0435f,.004f,0},{.012f,.046f,.105f},accent,.003f);
  auto& action=arPart(out,"Action",ARS_METAL).mesh;arStrut(action,{w*.5f,g.charge.y,g.charge.z},g.charge,.0055f,edge);plate(action,g.charge,{.018f,.020f,.046f},core,.005f);
 }
 sights(out,g,nose+.030f,axis+.028f);
 reflexSight(out,g,lod,core*1.1f,shell);
 {auto& m=arPart(out,"Indicators",ARS_GLASS).mesh;for(int side:{-1,1})for(int i=0;i<3;i++)plate(m,{side*(w*.86f+.0035f),.005f,lerpf(rear-.110f,front+.090f,i/2.f)},{.010f,.010f,.090f},{.12f,.26f,.29f},.002f);}
 return out;
}
