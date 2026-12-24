#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 metal(.16f,.18f,.20f),edge(.30f,.32f,.34f),poly(.095f,.105f,.115f),rubber(.032f,.037f,.042f),wood(.28f,.16f,.085f),recess(.018f,.022f,.026f);
const ArsenalGeometry definitions[]={
 {"SG-01",{0,-.105f,-.49f},{0,-.056f,-.90f},{.012f,-.10f,-.60f},{0,.027f,-1.34f},{0,.066f,-.46f},{.045f,.022f,-.48f},{.042f,.025f,-.49f},.090f,-.39f,1.24f,-.34f,-1.23f,false,false},
 {"SG-02",{0,-.115f,-.43f},{0,-.052f,-.73f},{.012f,-.10f,-.54f},{0,.027f,-1.04f},{0,.080f,-.40f},{.05f,.026f,-.44f},{.05f,.031f,-.43f},.108f,-.34f,1.21f,-.29f,-.94f,false,false},
 {"SG-03",{0,-.115f,-.55f},{0,-.120f,-.76f},{.055f,-.04f,-.28f},{0,.027f,-.99f},{0,.110f,-.40f},{-.055f,.045f,-.55f},{.054f,.038f,-.28f},.138f,-.35f,1.30f,-.15f,-.91f,false,true},
 {"SG-04",{0,-.12f,-.51f},{0,-.033f,-.85f},{0,-.16f,-.62f},{0,.027f,-1.22f},{0,.098f,-.46f},{-.06f,.044f,-.49f},{.058f,.034f,-.49f},.126f,-.39f,1.52f,-.32f,-1.10f,true,false},
 {"SG-05",{0,-.095f,-.49f},{0,-.040f,-1.00f},{.012f,-.10f,-.60f},{0,.027f,-1.39f},{0,.065f,-.45f},{.043f,.026f,-.49f},{.042f,.024f,-.48f},.093f,-.39f,1.12f,-.34f,-1.28f,false,false},
 {"SG-06",{0,-.127f,-.52f},{0,-.066f,-.85f},{.012f,-.10f,-.63f},{0,.027f,-1.25f},{0,.115f,-.47f},{-.070f,.049f,-.49f},{.064f,.039f,-.49f},.143f,-.40f,1.66f,-.31f,-1.13f,false,false}
};
ArsenalModel buildShotgun(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 bool classic=n==1,tactical=n==2,bull=n==3,box=n==4,sleek=n==5,heavy=n==6;
 float rear=g.stockJoint,front=bull?-.70f:tactical?-.60f:heavy?-.70f:-.70f;
 float width=heavy?.065f:box?.058f:bull?.057f:tactical?.050f:.040f;
 {
  auto& m=arPart(out,"Body_Main",bull?ARS_POLYMER:ARS_METAL).mesh;
  if(bull)extrude(m,Mat4(),{Sec(-.105f,.041f,.068f,0,-.005f,3.5f),Sec(-.22f,width,.090f,0,.002f,3.5f),Sec(-.52f,width,.075f,0,.015f,3.5f),Sec(front,.041f,.037f,0,.025f,3.5f)},16,poly,.25f);
  else {arBlock(m,{0,.015f,(rear+front)*.5f},{width*2,heavy?.15f:box?.135f:tactical?.115f:sleek?.070f:.095f,rear-front+.015f},metal,classic||sleek?.012f:.005f);arBlock(m,{0,sleek?.050f:.061f,(rear+front)*.5f},{width*1.6f,heavy?.046f:sleek?.018f:.024f,rear-front-.015f},metal*1.14f,.005f);}
  arBlock(m,{width+.001f,.027f,g.eject.z},{.003f,.026f,.085f},recess,.001f);
  arBlock(m,{width+.003f,.023f,g.eject.z+.008f},{.005f,.017f,.062f},edge*.8f,.001f);
  if(heavy||box)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(width+.003f),.010f,rear-.04f-i*.075f},{.010f,heavy?.116f:.092f,.018f},edge*.65f,.002f);
  if(heavy)arBlock(m,{-.071f,.030f,-.52f},{.005f,.032f,.067f},{.42f,.20f,.055f},.002f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<2;i++)cyl(m,basisZ({side*width,.032f,rear-.045f-i*.14f},{float(side),0,0}),0,.002f,heavy?.005f:.003f,edge,12);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  cyl(m,T(0,g.muzzle.y,0),g.muzzle.z+.035f,front+.035f,heavy?.023f:.017f,metal,32,.0008f,.22f);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.020f),heavy?.038f:tactical?.031f:.023f,.010f,.040f,metal,heavy?12:32);
  arRing(crown,g.muzzle+Vec3(0,0,.002f),heavy?.038f:tactical?.031f:.023f,.010f,.004f,edge,32);
  auto& guard=arPart(out,"Handguard",bull?ARS_POLYMER:ARS_METAL).mesh;
  if(heavy||box) {
   for(float y:{.073f,-.025f})arBlock(guard,{0,y,(front+g.barrelJoint)*.5f},{width*1.75f,.018f,front-g.barrelJoint+.025f},metal,.003f);
   for(int side:{-1,1})for(int i=0;i<4;i++)arBlock(guard,{side*(width-.01f),.025f,lerpf(g.barrelJoint+.01f,front-.01f,i/3.f)},{.015f,.092f,.025f},edge*.65f,.002f);
  }else if(bull)extrude(guard,Mat4(),{Sec(front+.02f,.044f,.044f,0,.012f,3),Sec(g.barrelJoint,.033f,.028f,0,.026f,3)},12,poly,.25f);
  else for(int side:{-1,1})arStrut(guard,{side*.026f,-.024f,front+.02f},{side*.026f,-.024f,g.barrelJoint+.035f},.006f,edge);
  if(!box&&!bull){cyl(guard,T(0,-.037f,0),g.muzzle.z+.14f,front+.035f,.021f,metal,24,.001f,.22f);arRing(guard,{0,-.037f,g.muzzle.z+.14f},.024f,.014f,.025f,edge,24);}
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  float railFront=classic||sleek?g.muzzle.z+.045f:front;
  arBlock(rail,{0,(g.opticRail.y+.047f)*.5f,(rear+railFront)*.5f},{classic||sleek?.011f:.036f,g.opticRail.y-.047f,rear-railFront},metal,.001f);
  if(lod<2&&!classic&&!sleek)for(int i=0;i<9;i++)arBlock(rail,{0,g.opticRail.y+.001f,lerpf(rear-.01f,front+.01f,i/8.f)},{.043f,.005f,.009f},edge,.0005f);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  if(box){extrude(m,RX(PI*.5f),{Sec(-.11f,.032f,.047f,0,0,4),Sec(.16f,.038f,.047f,0,-.012f,4)},16,metal,.24f);arBlock(m,{0,-.167f,-.012f},{.09f,.022f,.112f},poly,.003f);for(int side:{-1,1})arBlock(m,{side*.037f,-.068f,-.006f},{.005f,.105f,.07f},edge*.65f,.002f);}
  else if(bull){cyl(m,Mat4(),-.025f,.025f,.010f,{.36f,.22f,.08f},20,.0005f,.22f);}
  else {cyl(m,Mat4(),-.025f,.025f,.010f,{.36f,.22f,.08f},20,.0005f,.22f);cyl(m,Mat4(),.021f,.026f,.011f,edge,20,.0005f,.22f);}
 }
 {
  auto& p=arPart(out,"Action",classic?ARS_POLYMER:ARS_POLYMER);auto& m=p.mesh;
  if(box||bull){arBlock(m,g.charge,{.020f,.017f,.053f},edge,.002f);arBlock(m,{g.charge.x*.5f,g.charge.y,g.charge.z},{std::fabs(g.charge.x)+.01f,.012f,.018f},metal,.001f);}
  else {
   float len=classic?.25f:tactical?.18f:sleek?.44f:.25f;Vec3 center(0,sleek?-.028f:-.036f,g.supportGrip.z);
   if(sleek)extrude(m,T(center),{Sec(-len*.5f,.025f,.020f,0,0,2.5f),Sec(0,.033f,.027f,0,0,2.5f),Sec(len*.5f,.027f,.023f,0,0,2.5f)},24,poly,.26f);
   else arBlock(m,center,{heavy?.125f:tactical?.106f:.083f,heavy?.095f:.075f,len},classic?wood:poly,classic?.013f:.006f);
   if(sleek&&lod<2)for(int side:{-1,1})for(int i=0;i<3;i++){
    std::vector<Vec3> groove;const float y=-.012f+i*.012f;
    for(int j=0;j<9;j++){
     float z=-len*.39f+len*.78f*j/8.f,u=std::fabs(z)/(len*.5f);
     float a=lerpf(.033f,z<0?.025f:.027f,u),b=lerpf(.027f,z<0?.020f:.023f,u);
     float x=a*std::pow(std::max(0.f,1-std::pow(std::fabs(y/b),2.5f)),.4f)-.0005f;
     groove.push_back(center+Vec3(side*x,y,z));
    }
    tube(m,groove,std::vector<float>(groove.size(),.0012f),poly*.7f,12);
   }
   else if(lod<2)for(int i=0;i<(lod==0?9:5);i++){float z=center.z-len*.43f+len*.86f*i/float((lod==0?9:5)-1);for(int side:{-1,1})arBlock(m,{side*(heavy?.064f:tactical?.054f:.043f),center.y,z},{.004f,heavy?.065f:.046f,.007f},classic?wood*.7f:poly*.72f,.0006f);}
  }
 }
 {
  auto& m=arPart(out,"Stock",classic?ARS_POLYMER:ARS_POLYMER).mesh;
  if(bull)arBlock(m,{0,-.012f,-.12f},{.085f,.125f,.06f},poly,.009f);
  else if(box){for(int side:{-1,1})arStrut(m,{side*.025f,.026f,rear-.006f},{side*.03f,.022f,-.043f},.013f,metal);arBlock(m,{0,.055f,-.14f},{.076f,.035f,.17f},poly,.006f);}
  else if(sleek)extrude(m,Mat4(),{Sec(-.045f,.031f,.050f,0,-.005f,3),Sec(-.14f,.031f,.032f,0,.025f,3),Sec(rear+.020f,.020f,.022f,0,.030f,3),Sec(rear-.015f,.023f,.024f,0,.012f,3)},24,poly,.26f);
  else extrude(m,Mat4(),{Sec(-.045f,.040f,heavy?.086f:.071f,0,-.014f,3.5f),Sec(-.12f,.038f,.056f,0,.008f,3.5f),Sec(rear-.015f,.025f,.032f,0,.012f,3.5f)},20,classic?wood:poly,classic?.30f:.25f);
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;arBlock(pad,{0,sleek?-.005f:-.024f,bull?-.098f:sleek?-.036f:-.035f},{heavy?.105f:sleek?.075f:.091f,heavy?.19f:sleek?.115f:.16f,sleek?.016f:.027f},rubber,.005f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;Mat4 t=T(g.primaryGrip)*RX(sleek?-.48f:classic?-.38f:-.22f);pillow(grip,t,{heavy?.068f:sleek?.041f:.05f,sleek?.12f:.14f,heavy?.087f:sleek?.061f:.071f},classic?wood:poly,.005f,3.5f,20);
  if(classic||sleek)arStrut(grip,{0,-.066f,g.primaryGrip.z+.012f},{0,-.018f,rear-.01f},sleek?.017f:.024f,classic?wood:poly);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,t.transformPoint({side*(heavy?.035f:sleek?.0215f:.026f),-.045f+i*.019f,0}),{.002f,.004f,sleek?.045f:.055f},classic?wood*.75f:poly*.7f,.0005f);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.017f,-.028f,z+.016f},{side*.017f,-.081f,z+.012f},{side*.017f,-.087f,z-.068f},{side*.017f,-.027f,z-.082f}}, {.0035f,.0035f,.0035f,.0035f},metal,12);
  arBlock(trigger,{0,-.085f,z-.025f},{.037f,.007f,.085f},metal,.001f);tube(trigger,{{0,-.025f,z-.054f},{0,-.050f,z-.06f},{0,-.062f,z-.049f}}, {.003f,.003f,.002f},edge,12);
 }
 {
  auto& m=arPart(out,"Sights",ARS_METAL).mesh;
  float frontSight=g.barrelJoint+.025f;arBlock(m,{0,(g.ironHeight+.045f)*.5f,frontSight},{.017f,g.ironHeight-.045f,.017f},metal,.002f);
  if(classic||sleek){
   MeshBuilder bead;bead.addSphere({0,g.ironHeight,frontSight},Vec3(.0035f),edge,12,8);
   const unsigned base=unsigned(m.vertices.size());m.vertices.insert(m.vertices.end(),bead.vertices.begin(),bead.vertices.end());
   for(size_t i=0;i+2<bead.indices.size();i+=3){unsigned a=bead.indices[i],b=bead.indices[i+1],c=bead.indices[i+2];if(length2(cross(bead.vertices[b].pos-bead.vertices[a].pos,bead.vertices[c].pos-bead.vertices[a].pos))>1e-20f){m.indices.push_back(base+a);m.indices.push_back(base+b);m.indices.push_back(base+c);}}
  }
  else {arBlock(m,{0,g.ironHeight-.004f,frontSight},{.003f,.008f,.005f},edge,.0005f);for(int side:{-1,1})arBlock(m,{side*.013f,g.ironHeight-.006f,g.ironRearZ},{.006f,.021f,.017f},metal,.001f);arBlock(m,{0,g.opticRail.y+.003f,g.ironRearZ},{.035f,.009f,.028f},metal,.001f);}
 }
 if(bull){auto& m=arPart(out,"Foregrip",ARS_POLYMER).mesh;arBlock(m,{0,-.038f,g.supportGrip.z},{.055f,.065f,.075f},poly,.004f);pillow(m,T(g.supportGrip),{.042f,.145f,.055f},poly,.005f,3.5f,20);}
 if(bull||box||heavy){auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;arBlock(m,{0,.01f,0},{.04f,.02f,.07f},metal,.003f);for(int side:{-1,1})arBlock(m,{side*.025f,.045f,0},{heavy?.013f:.009f,.049f,.064f},metal,.003f);for(float y:{.021f,.071f})arBlock(m,{0,y,0},{.061f,.009f,.064f},edge*.65f,.002f);arLens(out,g,lod,.020f);}
 return out;
}
}
const ArsenalGeometry& arsenalShotgunGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal shotgun");return definitions[n-1];}
ArsenalModel buildLightShotgun(int number,int lod);
const ArsenalModel& arsenalShotgunModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal shotgun/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=n==1?buildShotgun(n,lod):buildLightShotgun(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
