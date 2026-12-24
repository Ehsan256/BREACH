#include "arsenal_hard.h"
#include <stdexcept>
using namespace arsenal_hard;
namespace {
const Vec3 metal(.20f,.215f,.23f),edge(.33f,.35f,.37f),rubber(.05f,.055f,.06f),dark(.022f,.026f,.030f);
const ArsenalGeometry definitions[]={
 {"LMG-01",{0,-.135f,-.54f},{0,-.045f,-1.02f},{0,-.16f,-.72f},{0,.040f,-1.46f},{0,.114f,-.51f},{-.066f,.040f,-.53f},{.054f,.035f,-.60f},.136f,-.40f,1.85f,-.37f,-1.26f,false,false},
 {"LMG-02",{0,-.15f,-.56f},{0,-.055f,-1.05f},{0,-.165f,-.765f},{0,.048f,-1.49f},{0,.130f,-.52f},{-.080f,.050f,-.53f},{.068f,.040f,-.62f},.152f,-.41f,2.20f,-.38f,-1.27f,false,false},
 {"LMG-03",{0,-.13f,-.39f},{0,-.045f,-.81f},{0,-.150f,-.565f},{0,.035f,-1.08f},{0,.102f,-.38f},{-.066f,.038f,-.40f},{.052f,.030f,-.46f},.124f,-.28f,1.58f,-.26f,-.96f,false,false},
 {"LMG-04",{0,-.145f,-.57f},{0,-.045f,-.98f},{0,-.16f,-.74f},{0,.040f,-1.35f},{0,.126f,-.52f},{-.074f,.045f,-.56f},{.062f,.038f,-.63f},.148f,-.41f,2.05f,-.39f,-1.22f,false,false},
 {"LMG-05",{0,-.12f,-.49f},{0,-.028f,-1.03f},{0,-.135f,-.64f},{0,.035f,-1.61f},{0,.094f,-.46f},{-.057f,.032f,-.49f},{.043f,.025f,-.56f},.116f,-.36f,1.54f,-.33f,-1.39f,true,false},
 {"LMG-06",{0,-.15f,-.55f},{0,-.050f,-.99f},{0,-.165f,-.735f},{0,.035f,-1.33f},{0,.112f,-.52f},{-.082f,.036f,-.54f},{.070f,.030f,-.61f},.134f,-.40f,2.18f,-.37f,-1.19f,false,false}
};
ArsenalModel buildLmg(int n,int lod){
 const auto& g=definitions[n-1];ArsenalModel out;DetailScope detail(lod);
 const bool atlas=n==1,goliath=n==2,drum=n==3,forge=n==4,mobile=n==5,bulwark=n==6,box=!drum&&!mobile;
 const float rear=g.stockJoint,front=drum?-.65f:mobile?-.73f:forge?-.90f:-.86f,nose=g.barrelJoint;
 const float w=goliath?.054f:bulwark?.055f:forge?.050f:mobile?.032f:.041f;
 const float top=g.opticRail.y-.012f,axis=g.muzzle.y,low=g.supportGrip.y-.004f,hw=w*(goliath||bulwark?.86f:.92f);
 const float bore=goliath?.021f:forge||bulwark?.019f:.0155f,roof=std::max(axis+bore*1.25f+.006f,top-.030f);
 // Furniture gives each gun its own colour; receivers stay gunmetal.
 const Vec3 kit=atlas?Vec3(.23f,.25f,.17f):goliath?Vec3(.30f,.27f,.18f):drum?Vec3(.39f,.32f,.21f):forge?Vec3(.24f,.25f,.26f):mobile?Vec3(.19f,.22f,.25f):Vec3(.21f,.26f,.21f);
 {
  auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
  slab(m,{{rear+.010f,.034f},{rear+.010f,-.012f},{rear-.030f,-.044f},{front+.045f,-.044f},{front+.005f,-.018f},{front+.005f,.034f}},-w*.88f,w*.88f,metal*.80f,.006f);
  slab(m,{{rear+.014f,.022f},{rear+.014f,top-.034f},{rear-.022f,top-.014f},{front+.022f,top-.014f},{front-.004f,top-.034f},{front-.004f,.022f}},-w,w,metal,.007f);
  // feed cover: lower and narrower than the receiver, so its slope reads from behind
  const float mid=drum||mobile?rear-.16f:rear-.27f;
  slab(m,{{rear-.028f,top-.018f},{rear-.046f,top},{mid,top},{mid-.030f,top-.007f},{front+.040f,top-.010f},{front+.026f,top-.020f}},-w*.74f,w*.74f,metal*1.22f,.005f);
  plate(m,{0,top-.005f,rear-.022f},{w*1.05f,.012f,.018f},edge,.003f);
  for(int side:{-1,1}){
   plate(m,{side*(w+.001f),top*.5f+.004f,front+.090f},{.006f,top*.62f,.11f},metal*1.25f,.003f);
   if(lod<2)plate(m,{side*(w*.88f+.001f),-.022f,g.primaryGrip.z-.02f},{.004f,.026f,.13f},metal*1.15f,.002f);
   if(lod<2)plate(m,{side*(w+.001f),-.002f+top*.5f,rear-.075f},{.004f,.030f,.080f},metal*.68f,.002f);
  }
  plate(m,{w+.001f,.036f,g.eject.z},{.004f,.030f,.092f},dark,.001f);
  if(lod<2)plate(m,{w+.004f,.055f,g.eject.z},{.008f,.006f,.100f},edge,.002f);
  plate(m,{-w-.001f,.055f,g.magazineSeat.z},{.004f,.026f,.080f},dark,.001f);
  if(box)plate(m,{0,-.052f,g.magazineSeat.z},{w*1.7f,.026f,goliath?.13f:.15f},metal*.75f,.004f);
  else plate(m,{0,-.050f,g.magazineSeat.z},{w*1.6f,.030f,drum?.098f:.150f},metal*.75f,.004f);
  if(bulwark)for(int side:{-1,1})plate(m,{side*(w+.006f),.022f,(rear+front)*.5f-.06f},{.010f,.080f,.21f},kit,.005f);
  if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)pin(m,float(side),w*.88f+(i==1?.003f:.001f),-.018f,rear-.045f-i*(rear-front-.12f)/2,.0055f,edge);
 }
 {
  auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
  const float r=bore;
  extrude(m,T(0,axis,0),{Sec(g.muzzle.z+.030f,r*.82f,r*.82f),Sec(nose,r,r),Sec(front+.02f,r*1.25f,r*1.25f)},28,metal*.92f,.23f);
  cyl(m,T(0,axis-.040f,0),nose+.030f,front+.02f,.010f,metal*1.2f,16,.001f);                          // gas tube
  if(lod<2&&(goliath||bulwark||forge))for(int i=0;i<4;i++)arRing(m,{0,axis,nose-.030f-i*.020f},r*1.22f,r*.80f,.008f,metal*.75f,20);
  auto& crown=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
  const float mr=goliath?.034f:forge||bulwark?.030f:drum?.027f:.023f;
  arRing(crown,g.muzzle+Vec3(0,0,.034f),mr,.011f,.032f,metal*.70f,goliath||bulwark?8:28);
  arRing(crown,g.muzzle+Vec3(0,0,.006f),mr,.011f,.012f,edge*.80f,goliath||bulwark?8:28);
  arRing(crown,g.muzzle+Vec3(0,0,.020f),mr*.72f,.011f,.030f,metal*.50f,20);
  auto& guard=arPart(out,"Handguard",ARS_METAL).mesh;
  // lower fore-end in the furniture colour, bevelled up to the nose
  slab(guard,{{front+.010f,.014f},{front+.010f,low+.006f},{front-.012f,low},{nose+.055f,low},{nose+.008f,low+.022f},{nose+.008f,.014f}},-hw,hw,kit,mobile?.009f:.012f);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<4;i++)plate(guard,{side*(hw+.0002f),(low+.014f)*.5f+.002f,lerpf(front-.045f,nose+.075f,i/3.f)},{.003f,.012f,.045f},kit*.38f,.001f);
  // barrel shroud: a slim roof on posts, open at the sides so the barrel is visible
  const float half=w*.62f;
  slab(guard,{{front+.010f,roof+.012f},{front+.010f,roof},{nose+.020f,roof},{nose+.020f,roof+.006f},{nose+.050f,roof+.012f}},-half,half,metal*1.10f,.004f);
  for(int side:{-1,1})for(int i=0;i<(mobile?6:5);i++)plate(guard,{side*(half-.004f),(roof+.012f)*.5f,lerpf(front-.012f,nose+.034f,i/float(mobile?5:4))},{.008f,roof-.004f,.022f},metal,.002f);
  if(lod<2)for(int i=0;i<(drum?5:7);i++)plate(guard,{0,roof+.0125f,lerpf(front-.030f,nose+.055f,i/float(drum?4:6))},{half*1.1f,.002f,.016f},dark,.0008f);
  plate(guard,{0,axis-.005f,nose+.012f},{half*2,.060f,.022f},metal*.85f,.005f);
  auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
  const float a=g.ironRearZ+.020f,b=g.opticRail.z-.090f;
  plate(rail,{0,(top+g.opticRail.y)*.5f-.001f,(a+b)*.5f},{.030f,g.opticRail.y-top,a-b},metal*.85f,.002f);
  if(lod<2)for(int i=0;i<11;i++)plate(rail,{0,g.opticRail.y-.001f,lerpf(a-.008f,b+.008f,i/10.f)},{.040f,.006f,.009f},metal*1.15f,.0012f);
 }
 {
  auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
  if(mobile||drum){
   cyl(m,T(0,.030f,0),-.045f,rear-.002f,.017f,metal,20,.001f);
   slab(m,{{-.036f,.052f},{-.036f,-.095f},{-.066f,-.105f},{-.130f,-.030f},{rear+.075f,-.004f},{rear+.050f,.052f}},-.021f,.021f,kit,.008f);
   plate(m,{0,.056f,-.115f},{.040f,.014f,.110f},kit*.75f,.005f);
  }else{
   slab(m,{{-.036f,.064f},{-.036f,-.112f},{-.062f,-.120f},{-.165f,-.052f},{rear-.004f,-.036f},{rear-.004f,.044f},{-.255f,.050f},{-.215f,.064f}},-.027f,.027f,kit,.009f);
   plate(m,{0,.068f,-.135f},{.046f,.018f,.150f},kit*.70f,.006f);
   if(lod<2)for(int side:{-1,1})plate(m,{side*.0265f,.002f,-.135f},{.003f,.036f,.10f},kit*.55f,.0015f);
  }
  auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;plate(pad,{0,-.026f,-.024f},{goliath||bulwark?.066f:.056f,.178f,.026f},rubber,.007f);
  auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 gripFrame=T(g.primaryGrip)*RX(mobile?-.24f:forge?-.12f:-.20f);
  pillow(grip,gripFrame,{goliath||bulwark?.062f:.054f,goliath?.168f:.156f,.076f},kit*.80f,.008f,3.f,20);
  if(lod<2)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,gripFrame.transformPoint({side*(goliath||bulwark?.0305f:.0265f),-.05f+i*.024f,0}),{.002f,.005f,.050f},kit*.45f,.001f);
  auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
  for(int side:{-1,1})tube(trigger,{{side*.016f,-.035f,z+.02f},{side*.016f,-.096f,z+.012f},{side*.016f,-.106f,z-.075f},{side*.016f,-.035f,z-.100f}},{.004f,.004f,.004f,.004f},metal,12);
  plate(trigger,{0,-.104f,z-.032f},{.036f,.007f,.092f},metal,.002f);tube(trigger,{{0,-.04f,z-.07f},{0,-.07f,z-.076f},{0,-.084f,z-.061f}},{.004f,.004f,.003f},edge,12);
 }
 {
  auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
  if(drum){
   cyl(m,basisZ({-.052f,0,0},{1,0,0}),0,.104f,.116f,metal*.85f,40,.006f,.25f);
   for(int side:{-1,1}){
    cyl(m,basisZ({side*.050f,0,0},{float(side),0,0}),0,.010f,.094f,kit*.75f,40,.002f,.25f);
    cyl(m,basisZ({side*.058f,0,0},{float(side),0,0}),0,.010f,.026f,edge,24,.002f,.22f);
    if(lod<2)for(int i=0;i<8;i++){const float a=i*PI/4;plate(m,{side*.0605f,std::sin(a)*.060f,std::cos(a)*.060f},{.004f,.010f,.046f},kit*.48f,.001f,RX(-a));}
   }
   plate(m,{0,.112f,0},{.054f,.060f,.082f},metal,.004f);
  }else if(box){
   const float half=goliath?.080f:bulwark?.088f:.064f,depth=goliath?.078f:bulwark?.090f:.088f,h=goliath||bulwark?.095f:.100f;
   slab(m,{{depth,h},{depth,-h+.018f},{depth-.018f,-h},{-depth+.018f,-h},{-depth,-h+.018f},{-depth,h}},-half,half,kit,.009f);
   plate(m,{0,h+.004f,0},{half*2+.008f,.014f,depth*2+.008f},metal*.80f,.004f);
   for(int side:{-1,1})for(float z:{-depth*.52f,depth*.52f})plate(m,{side*(half+.001f),-.004f,z},{.008f,h*1.55f,.016f},kit*.78f,.003f);
   if(lod<2)plate(m,{0,-.010f,depth+.001f},{half*1.1f,h*1.0f,.006f},kit*.78f,.002f);
   if(lod<2)plate(m,{0,h-.012f,depth+.005f},{.034f,.026f,.012f},edge,.003f);
   // belt from the lid up into the feed way on the left
   std::vector<Vec3> rounds;const float rise=.055f-g.magazineSeat.y-h;
   for(int i=0;i<7;i++){const float t=i/6.f;rounds.push_back({-w-.004f-.024f*std::sin(PI*std::min(1.f,t*1.08f)),h+.010f+t*(rise-.012f),.005f});}
   belt(m,rounds,.062f,.0072f,lod);
  }else{
   extrude(m,RX(PI*.5f),{Sec(-.105f,.036f,.066f,0,0,5),Sec(.02f,.036f,.066f,0,-.006f,5),Sec(.11f,.036f,.064f,0,-.025f,5)},20,metal*.95f,.24f);
   plate(m,{0,-.116f,-.025f},{.082f,.018f,.142f},kit*.60f,.004f);
   if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)plate(m,{side*.0365f,-.012f,-.044f+i*.038f},{.005f,.165f,.010f},metal*.62f,.0015f,RX(.10f));
  }
  auto& action=arPart(out,"Action",ARS_METAL).mesh;
  arStrut(action,{-w*.5f,g.charge.y,g.charge.z},g.charge,.0055f,edge);plate(action,g.charge,{.020f,.020f,.044f},edge*.55f,.005f);
  auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
  slab(sights,{{nose+.040f,roof+.004f},{nose+.004f,roof+.004f},{nose+.014f,g.ironHeight},{nose+.022f,g.ironHeight}},-.0035f,.0035f,metal*.80f,.001f);
  plate(sights,{0,g.opticRail.y+.004f,g.ironRearZ},{.036f,.008f,.024f},metal,.002f);
  for(int side:{-1,1})plate(sights,{side*.011f,g.ironHeight-.006f,g.ironRearZ},{.006f,.016f,.014f},metal,.0015f);
 }
 reflexSight(out,g,lod,metal*.75f,edge);
 if(atlas||forge){auto& m=arPart(out,"Carry_Handle",ARS_METAL).mesh;foldedHandle(m,w,.052f,front+.110f,.070f,metal,kit*.6f);}
 if(goliath||bulwark){
  // bipod folded back under the shroud, outside the support hand
  auto& m=arPart(out,"Support_Legs",ARS_METAL).mesh;plate(m,{0,axis-.036f,nose-.012f},{.062f,.020f,.030f},metal,.003f);
  for(int side:{-1,1}){arStrut(m,{side*.026f,axis-.040f,nose-.012f},{side*(hw+.012f),-.030f,nose+.180f},.0075f,metal*1.15f);plate(m,{side*(hw+.012f),-.030f,nose+.185f},{.018f,.022f,.050f},rubber,.004f);}
 }
 return out;
}
}
const ArsenalGeometry& arsenalLmgGeometry(int n){if(n<1||n>6)throw std::out_of_range("Unbuilt arsenal LMG");return definitions[n-1];}
const ArsenalModel& arsenalLmgModel(int n,int lod){if(n<1||n>6||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal LMG/LOD");static std::array<std::array<ArsenalModel,3>,6> cache;static bool ready[6][3]={};if(!ready[n-1][lod]){cache[n-1][lod]=buildLmg(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];}
