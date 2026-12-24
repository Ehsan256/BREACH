#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 metal(.17f,.18f,.20f),edge(.34f,.35f,.37f),poly(.085f,.09f,.10f),rubber(.035f,.039f,.045f),wood(.27f,.135f,.06f),dark(.014f,.017f,.022f);
const ArsenalGeometry definitions[]={
 {"RV-01",{0,-.11f,-.12f},{-.017f,-.13f,-.14f},{0,.028f,-.225f},{0,.065f,-.49f},{0,.084f,-.17f},{0,.076f,-.077f},{-.055f,.025f,-.225f},.095f,-.151f,.87f,-.075f,-.32f,false,false},
 {"RV-03",{0,-.13f,-.145f},{-.023f,-.15f,-.165f},{0,.034f,-.255f},{0,.074f,-.585f},{0,.109f,-.19f},{0,.105f,-.085f},{-.071f,.03f,-.255f},.124f,-.168f,1.16f,-.075f,-.35f,false,false},
 {"RV-04",{0,-.105f,-.12f},{-.016f,-.125f,-.14f},{0,.027f,-.215f},{0,.065f,-.43f},{0,.084f,-.16f},{0,.071f,-.074f},{-.05f,.025f,-.215f},.094f,-.141f,.78f,-.067f,-.30f,false,false}
};
// Revolver catalog numbers 1, 3, 4 (RV-02 was deleted).
int revolverIndex(int n){return n==1?0:n-2;}
void flutedCylinder(MeshBuilder& m,float radius,float half,float depth,int lod){
 const int segments=dseg(72,24);const unsigned base=unsigned(m.vertices.size());
 for(int ring=0;ring<2;ring++)for(int i=0;i<=segments;i++){
  const float a=2*PI*i/segments,c=std::cos(a),s=std::sin(a),flute=std::max(0.f,std::cos(a*6));
  const float f2=flute*flute,f4=f2*f2,r=radius-depth*f4*f4;
  const float derivative=flute>0?depth*48*std::sin(a*6)*f4*f2*flute:0;
  Vec3 normal=normalize(Vec3(r*c+derivative*s,r*s-derivative*c,0));
  m.vertices.push_back({{r*c,r*s,ring?half:-half},normal,{float(i)/segments,float(ring)},metal});
 }
 for(int i=0;i<segments;i++){
  unsigned a=base+i,b=a+1,c=a+segments+1,d=c+1;
  for(unsigned index:{a,b,c,b,d,c})m.indices.push_back(index);
 }
 for(int end:{-1,1}){
  unsigned centre=unsigned(m.vertices.size());m.vertices.push_back({{0,0,end*half},{0,0,float(end)},{.5f,.5f},metal});
  unsigned start=unsigned(m.vertices.size());
  for(int i=0;i<=segments;i++){float a=2*PI*i/segments,f=std::max(0.f,std::cos(a*6)),r=radius-depth*std::pow(f,8.f);m.vertices.push_back({{r*std::cos(a),r*std::sin(a),end*half},{0,0,float(end)},{.5f+.5f*std::cos(a),.5f+.5f*std::sin(a)},metal});}
  for(int i=0;i<segments;i++){m.indices.push_back(centre);m.indices.push_back(start+i+(end>0?0:1));m.indices.push_back(start+i+(end>0?1:0));}
 }
 if(lod==0)for(int face:{-1,1})for(int i=0;i<6;i++){
  float a=2*PI*i/6;Vec3 p(std::cos(a)*radius*.59f,std::sin(a)*radius*.59f,face*(half+.0006f));
  arRing(m,p,radius*.18f,radius*.115f,.001f,edge*.7f,16);
  m.addDisc(p+Vec3(0,0,face*.00015f),{0,0,float(face)},{1,0,0},{0,float(face),0},radius*.115f,16,dark,.30f);
 }
}
ArsenalModel buildRevolver(int n,int lod){
 const auto& g=definitions[revolverIndex(n)];ArsenalModel out;DetailScope detail(lod);
 const bool heavy=n==3,heritage=n==4;const float rear=g.stockJoint,cy=g.magazineSeat.y,cz=g.magazineSeat.z,radius=heavy?.041f:heritage?.035f:.034f,half=heavy?.064f:.060f,width=heavy?.030f:.030f;
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  // The exterior frame surrounds the cosmetic cylinder; no internal action is modelled.
  arBlock(m,{0,cy+radius+.010f,cz},{width*2,.024f,half*2+.055f},metal,heavy?.006f:.004f);
  arBlock(m,{0,cy-radius-.010f,cz},{width*2,.024f,half*2+.055f},metal,.004f);
  for(float z:{cz-half-.014f,cz+half+.014f})arBlock(m,{0,cy,z},{width*2,radius*2+.035f,.034f},metal,heavy?.006f:.004f);
  extrude(m,Mat4(),{Sec(rear+.030f,width*.95f,.0275f,0,-.017f,3.5f),Sec(cz+half+.020f,width*.95f,.020f,0,-.023f,3.5f),Sec(cz+half-.020f,width*.80f,.010f,0,cy-radius-.022f,3.5f)},16,metal,.24f);
  arBlock(m,{0,.030f,rear-.018f},{width*1.6f,.055f,.045f},metal,.004f);
  if(heavy)for(int side:{-1,1})arBlock(m,{side*(width+.001f),cy,cz+half+.015f},{.006f,.076f,.034f},edge*.7f,.002f);
  // Fixed exterior hinge bracket meets the articulated crane, without an internal mechanism.
  arStrut(m,{-width,cy-.045f,cz+half+.010f},{-.055f,cy-.045f,cz+half+.010f},.008f,metal);
  cyl(m,T(-.055f,cy-.045f,cz+half+.010f),-.013f,.013f,.009f,edge*.7f,16,.001f);

  if(lod==0)for(int side:{-1,1})for(float z:{rear-.015f,cz-half-.014f})cyl(m,basisZ({side*(width+.001f),.019f,z},{float(side),0,0}),0,.002f,.0035f,edge,12,.0005f);
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  if(heritage)cyl(rail,T(0,g.opticRail.y-.006f,0),cz-half-.02f,cz+half+.02f,.011f,metal,32,.001f,.23f);
  else arBlock(rail,{0,g.opticRail.y-.005f,cz},{width*(heavy?.9f:1.7f),.012f,half*2+.04f},metal,.002f);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  const float barrelRear=cz-half-.012f;
  arRing(m,g.muzzle+Vec3(0,0,.045f),heavy?.026f:.018f,heavy?.011f:.008f,.090f,metal,heavy?8:32);
  if(barrelRear>g.muzzle.z+.075f)cyl(m,T(0,g.muzzle.y,0),g.muzzle.z+.075f,barrelRear+.02f,heavy?.022f:.018f,metal,heavy?16:32,.001f,.23f);
  if(heavy){
   const float mid=(g.muzzle.z+.09f+barrelRear)*.5f,len=barrelRear-g.muzzle.z-.07f;
   arBlock(m,{0,.029f,mid},{.036f,.046f,len},metal,.005f);                                  // under-lug
   arBlock(m,{0,g.muzzle.y+.028f,mid-.03f},{.014f,.010f,len+.08f},edge*.8f,.001f);          // vented rib
   for(int side:{-1,1})for(int i=0;i<4;i++)arBlock(m,{side*.0182f,.030f,mid-len*.36f+i*len*.24f},{.0015f,.012f,len*.14f},dark,.0004f);
  }
  else arStrut(m,{0,g.muzzle.y-.018f,g.muzzle.z+.07f},{0,g.muzzle.y-.018f,barrelRear+.01f},.006f,metal);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  arRing(crown,g.muzzle+Vec3(0,0,.002f),heavy?.028f:.020f,heavy?.011f:.008f,.004f,edge*.8f,heavy?8:32);
  auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
  const float stem=g.muzzle.y+(heavy?.035f:.017f);
  arBlock(sights,{0,(stem+g.ironHeight)*.5f-(heavy?.004f:0),g.muzzle.z+.032f},{heavy?.007f:.007f,g.ironHeight-stem+(heavy?-.001f:.004f),heavy?.022f:.016f},metal,.001f);
  if(heritage&&lod==0){
   MeshBuilder bead;bead.addSphere({0,g.ironHeight,g.muzzle.z+.032f},Vec3(.0035f),edge,12,8);
   unsigned base=unsigned(sights.vertices.size());sights.vertices.insert(sights.vertices.end(),bead.vertices.begin(),bead.vertices.end());
   for(size_t i=0;i+2<bead.indices.size();i+=3){unsigned a=bead.indices[i],b=bead.indices[i+1],c=bead.indices[i+2];if(length2(cross(bead.vertices[b].pos-bead.vertices[a].pos,bead.vertices[c].pos-bead.vertices[a].pos))>1e-20f)for(unsigned index:{a,b,c})sights.indices.push_back(base+index);}
  }
  for(int side:{-1,1})arBlock(sights,{side*(heavy?.0145f:.012f),(g.ironHeight+g.opticRail.y)*.5f,g.ironRearZ},{.006f,g.ironHeight-g.opticRail.y+.006f,.016f},metal,.001f);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);
  flutedCylinder(p.mesh,radius,half,heavy?.006f:heritage?.0015f:.0025f,lod);
  auto& crane=arPart(out,"Cylinder_Crane",ARS_METAL);crane.local=T(g.magazineSeat);
  arStrut(crane.mesh,{-.055f,-.045f,half+.010f},{0,-radius*.65f,half+.010f},.007f,metal);
  arStrut(crane.mesh,{0,-radius*.65f,half+.010f},{0,0,half+.010f},.007f,metal);
  cyl(crane.mesh,T(0,0,half+.010f),-.016f,.008f,.009f,edge*.75f,16,.001f);

  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;
  const Vec3 furniture=heavy?poly:wood;
  extrude(grip,T(g.primaryGrip)*RX(PI*.5f),{Sec(-.095f,heavy?.028f:heritage?.020f:.023f,heritage?.026f:.030f,0,heritage?-.024f:-.020f,2.8f),Sec(-.025f,heavy?.035f:heritage?.021f:.028f,heritage?.031f:.040f,0,heritage?.008f:0,2.8f),Sec(.085f,heavy?.039f:.030f,heavy?.050f:.043f,0,heritage?-.038f:-.018f,2.8f)},24,furniture,.29f);
  if(lod<2)for(int side:{-1,1}){
   arBlock(grip,{side*(heavy?.036f:.029f),g.primaryGrip.y-.007f,g.primaryGrip.z+.004f},{.004f,.11f,.047f},furniture*.78f,.003f);
   if(lod==0)cyl(grip,basisZ({side*(heavy?.0375f:.0305f),g.primaryGrip.y-.015f,g.primaryGrip.z+.004f},{float(side),0,0}),0,.002f,.004f,edge,12,.0005f);
  }
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;
  const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.015f,-.027f,z-.026f},{side*.015f,-.077f,z-.040f},{side*.015f,-.092f,z-.085f},{side*.015f,-.065f,z-.125f},{side*.015f,-.025f,z-.115f}},{.004f,.004f,.004f,.004f,.004f},metal,12);
  arBlock(trigger,{0,-.085f,z-.075f},{.033f,.007f,.070f},metal,.002f);tube(trigger,{{0,-.025f,z-.080f},{0,-.052f,z-.086f},{0,-.066f,z-.071f}},{.0035f,.0035f,.0025f},edge,12);
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  arStrut(action,{0,.007f,rear-.010f},g.charge,heavy?.011f:.008f,metal);
  arBlock(action,g.charge+Vec3(0,.003f,.004f),{heavy?.033f:.025f,.014f,.025f},edge,.002f);
 }
 return out;
}
}
const ArsenalGeometry& arsenalRevolverGeometry(int n){if(n<1||n>4||n==2)throw std::out_of_range("Unbuilt arsenal revolver");return definitions[revolverIndex(n)];}
const ArsenalModel& arsenalRevolverModel(int n,int lod){if(n<1||n>4||n==2||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal revolver/LOD");static std::array<std::array<ArsenalModel,3>,4> cache;static bool ready[4][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildRevolver(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
