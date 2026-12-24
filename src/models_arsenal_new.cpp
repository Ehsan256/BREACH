#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
// The four guns of the 2026 roster: VIPER 9, TRIAD 5.56, HELION and SKIPJACK 40.
namespace {
const Vec3 steel(.20f,.23f,.26f),edge(.36f,.39f,.41f),dark(.070f,.080f,.090f),polymer(.095f,.105f,.115f),rubber(.035f,.04f,.045f),recess(.013f,.017f,.021f);
const Vec3 sand(.36f,.30f,.21f),slate(.16f,.20f,.23f),olive(.20f,.23f,.15f),amber(.62f,.34f,.07f),cyan(.12f,.50f,.62f),brass(.52f,.38f,.14f);
const Vec3 RAKE(0,-.943f,.333f);                 // handgun grip axis, shared with the handgun hands and reload
const ArsenalGeometry definitions[]={
    {"VP-09",{0,-.092f,-.182f},{-.012f,-.158f,-.214f},{0,-.127f,-.1723f},{0,.030f,-.515f},{0,.064f,-.215f},{-.034f,-.006f,-.265f},{.020f,.044f,-.285f},.0785f,-.150f,.72f,-.125f,-.44f,false,false},
    {"TR-56",{0,-.112f,-.420f},{0,-.024f,-.730f},{0,-.142f,-.560f},{0,.018f,-1.050f},{0,.076f,-.420f},{-.048f,.038f,-.430f},{.037f,.030f,-.460f},.104f,-.325f,.93f,-.250f,-.880f,false,false},
    {"HL-04",{0,-.114f,-.430f},{0,-.040f,-.750f},{0,-.150f,-.585f},{0,.020f,-1.085f},{0,.096f,-.430f},{-.056f,.046f,-.440f},{.044f,.034f,-.470f},.124f,-.330f,1.10f,-.240f,-.900f,false,false},
    {"SJ-40",{0,-.120f,-.370f},{0,-.118f,-.700f},{0,-.140f,-.535f},{0,.026f,-.900f},{0,.092f,-.380f},{-.062f,.046f,-.390f},{.050f,.036f,-.430f},.120f,-.290f,1.28f,-.225f,-.760f,false,false}
};

// ---- shared details ----
void bolt(MeshBuilder& m,Vec3 at,float side,float r){cyl(m,basisZ(at,{side,0,0}),0,.0022f,r,edge,12);cyl(m,basisZ(at+Vec3(side*.0022f,0,0),{side,0,0}),0,.0005f,r*.45f,recess,6);}
// One wide guard bow and a curved trigger where the handling profile puts the finger.
void triggerGroup(ArsenalModel& out,const ArsenalGeometry& g,float top,float front,float drop){
    auto& m=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
    for(int side:{-1,1})tube(m,{{side*.007f,top,front+.004f},{side*.007f,drop+.016f,front},{side*.007f,drop,front+.014f},{side*.007f,drop,z-.030f},{side*.007f,drop+.012f,z-.012f}},{.0036f,.0036f,.0036f,.0036f,.0036f},steel,10);
    arBlock(m,{0,drop,(front+z)*.5f-.008f},{.018f,.0066f,z-front-.044f},steel,.0016f);
    const Vec3 t=g.primaryGrip+Vec3(0,.04f,-.06f);
    tube(m,{t+Vec3(0,.034f,.004f),t+Vec3(0,.014f,-.004f),t+Vec3(0,-.004f,-.001f),t+Vec3(0,-.014f,-.007f)},{.0038f,.0036f,.0032f,.0024f},edge,10);
}
// Moulded long-gun grip: swelling, finger shelf, stippled side panels and a rubber-look base.
void pistolGrip(ArsenalModel& out,const ArsenalGeometry& g,int lod,float half,Vec3 color){
    auto& m=arPart(out,"Grip",ARS_POLYMER).mesh;const Vec3 axis=normalize(Vec3(0,-.955f,.296f));
    const Mat4 M=basisZ(g.primaryGrip-axis*.070f,axis,{0,0,-1});
    extrude(m,M,{Sec(-.016f,half*.92f,.030f,0,-.004f,3.2f),Sec(.020f,half,.028f,0,0,3.f),Sec(.055f,half*1.08f,.0275f,0,.001f,2.8f),Sec(.095f,half*1.04f,.029f,0,-.001f,2.8f),Sec(.128f,half*1.10f,.033f,0,-.002f,3.2f),Sec(.138f,half*1.02f,.031f,0,-.002f,3.2f)},22,color,.26f);
    arBlock(m,M.transformPoint({0,.0285f,.046f}),{half*1.3f,.006f,.014f},color,.002f);
    if(lod<2)for(int side:{-1,1})for(int row=0;row<(lod==0?6:3);row++)arBlock(m,M.transformPoint({side*half*1.045f,-.003f,.030f+row*(lod==0?.015f:.030f)}),{.0022f,.0050f,.036f},color*.62f,.0006f,RX(-.30f));
}
void rail(MeshBuilder& m,float y0,float y,float back,float front,int lod){
    arBlock(m,{0,(y0+y)*.5f,(back+front)*.5f},{.030f,y-y0,back-front},dark,.001f);
    const int n=lod==0?std::max(6,int((back-front)/.020f)):lod==1?8:3;
    for(int i=0;i<n;i++)arBlock(m,{0,y+.0004f,lerpf(back-.008f,front+.008f,float(i)/(n-1))},{.040f,.0056f,lod==2?.020f:.0095f},steel*.75f,.0009f);
}
void ironSights(ArsenalModel& out,const ArsenalGeometry& g,float frontZ,float base){
    auto& m=arPart(out,"Sights",ARS_METAL).mesh;const float h=g.ironHeight;
    arBlock(m,{0,(base+h-.010f)*.5f,frontZ},{.024f,h-.010f-base,.018f},dark,.0015f);
    arBlock(m,{0,h-.007f,frontZ},{.0032f,.014f,.004f},edge,.0004f);
    for(int side:{-1,1})arBlock(m,{side*.0115f,h-.009f,frontZ},{.0035f,.018f,.012f},dark,.0008f);
    arBlock(m,{0,g.opticRail.y+.006f,g.ironRearZ},{.032f,.012f,.022f},dark,.0015f);
    for(int side:{-1,1})arBlock(m,{side*.0115f,h-.008f,g.ironRearZ},{.006f,.022f,.009f},steel,.0008f);
}
void actionHandle(ArsenalModel& out,const ArsenalGeometry& g,float wall,Vec3 color){
    auto& m=arPart(out,"Action",ARS_METAL).mesh;
    cyl(m,basisZ({-wall+.003f,g.charge.y,g.charge.z},{-1,0,0}),0,-g.charge.x-wall+.004f,.0055f,steel,14,.0006f,.24f);
    cyl(m,basisZ(g.charge+Vec3(.006f,0,0),{-1,0,0}),0,.014f,.0090f,color,18,.0016f,.24f);
    arBlock(m,{-wall-.0015f,g.charge.y,g.charge.z-.010f},{.005f,.012f,.052f},steel,.001f);
    arBlock(m,{wall+.0012f,g.eject.y,g.eject.z},{.0045f,.017f,.058f},edge,.0012f);
}
// Low closed reflex sight: a hood with a real window, clamp and brightness knob.
void reflexSight(ArsenalModel& out,const ArsenalGeometry& g,int lod,Vec3 color){
    auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
    arBlock(m,{0,.009f,0},{.036f,.018f,.064f},color,.0025f);
    for(int side:{-1,1})arBlock(m,{side*.0225f,.043f,-.001f},{.0060f,.046f,.052f},color,.0022f);
    arBlock(m,{0,.0675f,-.003f},{.050f,.0060f,.056f},color,.0022f);arBlock(m,{0,.0195f,-.001f},{.050f,.0060f,.052f},color,.0022f);
    arBlock(m,{.021f,.008f,.006f},{.010f,.014f,.024f},edge,.002f);
    if(lod<2){cyl(m,basisZ({.0252f,.040f,.006f},{1,0,0}),0,.0065f,.0085f,steel,16,.001f,.2f);for(int i=0;i<4;i++)arBlock(m,{0,.0710f,-.022f+i*.011f},{.034f,.0014f,.0035f},recess,.0004f);}
    arLens(out,g,lod,.0185f);
}
void boxMagazine(ArsenalModel& out,const ArsenalGeometry& g,int lod,float half,float depth,float length,float curve,Vec3 color,Vec3 base){
    auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
    extrude(m,RX(PI*.5f),{Sec(-.100f,half*.90f,depth*.94f,0,0,5),Sec(-.010f,half,depth,0,0,5),Sec(length*.45f,half,depth,0,-curve*.22f,5),Sec(length*.80f,half,depth,0,-curve*.68f,5),Sec(length,half,depth,0,-curve,5)},20,color,.24f);
    arBlock(m,{0,-length-.004f,-curve},{half*2.35f,.016f,depth*2.16f},base,.003f);
    arBlock(m,{0,-length+.010f,-curve-depth*.99f},{half*1.3f,.012f,.006f},base,.002f);
    if(lod<2)for(int side:{-1,1})for(int i=0;i<(lod==0?4:2);i++){const float u=.20f+.22f*i*(lod==0?1.f:2.f);arBlock(m,{side*(half+.0004f),-length*u,-curve*u*u},{.0022f,.0050f,depth*1.45f},color*.62f,.0006f);}
}

// ---- VIPER 9: compact slide pistol with a ported compensator and a long raked magazine ----
void buildViper(ArsenalModel& out,const ArsenalGeometry& g,int lod){
    const float top=.0615f;
    {
        auto& m=arPart(out,"Body_Main",ARS_POLYMER).mesh;
        extrude(m,Mat4(),{Sec(-.140f,.0135f,.0130f,0,-.0080f,4),Sec(-.155f,.0150f,.0170f,0,-.0110f,4),Sec(-.300f,.0155f,.0190f,0,-.0130f,4),Sec(-.318f,.0150f,.0150f,0,-.0090f,4),Sec(-.425f,.0145f,.0140f,0,-.0080f,4),Sec(-.440f,.0125f,.0115f,0,-.0070f,4)},20,polymer,.24f);
        for(int i=0;i<3;i++)arBlock(m,{0,-.0235f,-.350f-i*.026f},{.024f,.0060f,.013f},polymer*.8f,.0010f);      // accessory rail
        arBlock(m,{0,.006f,-.290f},{.021f,.014f,.270f},steel,.0015f);                                           // frame rails the slide runs on
        arBlock(m,{0,-.006f,-.139f},{.026f,.010f,.022f},polymer,.004f);                                         // beavertail
        arBlock(m,{g.charge.x+.018f,g.charge.y,g.charge.z},{.006f,.0085f,.034f},edge,.0015f);                   // slide stop
        arBlock(m,{g.charge.x+.0135f,g.charge.y+.0012f,g.charge.z+.012f},{.007f,.0055f,.010f},edge,.0012f);
        cyl(m,basisZ({-.0150f,-.030f,-.226f},{-1,0,0}),0,.0040f,.0060f,steel,14,.001f,.2f);                     // magazine catch
        if(lod==0)for(int side:{-1,1})for(float z:{-.200f,-.300f})bolt(m,{side*.0148f,-.016f,z},float(side),.0026f);
        for(int side:{-1,1})arBlock(m,{side*.0150f,-.013f,-.368f},{.0016f,.0050f,.070f},amber,.0005f);         // amber inlay
    }
    {
        auto& m=arPart(out,"Grip",ARS_POLYMER).mesh;const Mat4 M=basisZ({0,-.012f,-.2110f},RAKE,{0,0,-1});
        extrude(m,M,{Sec(-.004f,.0145f,.0290f,0,-.006f,3.4f),Sec(.022f,.0150f,.0265f,0,-.002f,3.2f),Sec(.050f,.0162f,.0265f,0,-.003f,3.f),Sec(.082f,.0166f,.0270f,0,-.004f,3.f),Sec(.108f,.0160f,.0280f,0,-.003f,3.2f),Sec(.126f,.0172f,.0305f,0,-.001f,3.6f),Sec(.133f,.0165f,.0290f,0,-.001f,3.6f)},24,polymer,.24f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<(lod==0?8:4);i++)arBlock(m,M.transformPoint({side*.0163f,-.003f,.030f+i*(lod==0?.0105f:.021f)}),{.0020f,.0034f,.032f},polymer*.60f,.0005f,RX(-.34f));
        if(lod==0)for(int i=0;i<3;i++)arBlock(m,M.transformPoint({0,.0245f,.048f+i*.023f}),{.021f,.0070f,.0050f},polymer*.8f,.0018f,RX(-.34f));
    }
    {
        auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
        cyl(m,T(0,.030f,0),-.482f,-.420f,.0088f,edge,24,.0006f,.2f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;                                                    // ported compensator
        arRing(c,g.muzzle+Vec3(0,0,.021f),.0135f,.0056f,.042f,steel,24);
        arRing(c,g.muzzle+Vec3(0,0,.002f),.0145f,.0056f,.004f,edge,24);
        for(int side:{-1,1})arBlock(c,{side*.0128f,.030f,-.491f},{.0050f,.034f,.042f},dark,.0012f);
        arBlock(c,{0,.0145f,-.491f},{.028f,.0050f,.042f},dark,.0012f);
        for(float z:{-.4735f,-.4905f,-.5080f})arBlock(c,{0,.0455f,z},{.028f,.0050f,.0070f},dark,.0009f);
    }
    triggerGroup(out,g,-.026f,-.300f,-.082f);
    {
        auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
        const Mat4 M=basisZ({},RAKE,{0,0,-1});
        extrude(m,M,{Sec(-.085f,.0105f,.0180f,0,0,4),Sec(-.010f,.0115f,.0190f,0,0,4),Sec(.062f,.0115f,.0190f,0,0,4)},16,steel,.2f);
        extrude(m,M,{Sec(.058f,.0135f,.0215f,0,0,4),Sec(.064f,.0150f,.0235f,0,0,4),Sec(.074f,.0150f,.0235f,0,.001f,4),Sec(.079f,.0130f,.0215f,0,.001f,4)},16,dark,.2f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ(M.transformPoint({side*.0112f,-.009f,.034f+i*.010f}),{float(side),0,0}),0,.0006f,.0021f,brass,8);
    }
    {
        auto& m=arPart(out,"Action",ARS_METAL).mesh;const float c=(top+.008f)*.5f,h=(top-.008f)*.5f;            // the slide
        extrude(m,Mat4(),{Sec(-.128f,.0135f,h*.93f,0,c,5),Sec(-.131f,.0150f,h,0,c,5),Sec(-.440f,.0150f,h,0,c,5),Sec(-.455f,.0142f,h*.94f,0,c,5),Sec(-.4585f,.0125f,h*.84f,0,c,5)},24,steel,.2f);
        for(int side:{-1,1}){
            arBlock(m,{side*.0140f,top-.0032f,-.292f},{.0060f,.0075f,.316f},steel*.72f,.0024f,RZ(side*.55f));    // bevelled top flats
            const int cuts=lod==0?7:3;
            for(int i=0;i<cuts;i++)arBlock(m,{side*.0148f,.035f,-.142f-i*(lod==0?.0078f:.018f)},{.0014f,.034f,.0036f},recess,.0004f,RX(.18f));
            if(lod<2)for(int i=0;i<(lod==0?5:2);i++)arBlock(m,{side*.0148f,.034f,-.398f-i*(lod==0?.0078f:.016f)},{.0014f,.030f,.0036f},recess,.0004f,RX(.18f));
            if(lod<2)arBlock(m,{side*.0148f,.0125f,-.300f},{.0012f,.0022f,.250f},recess,.0003f);
        }
        arBlock(m,{.0145f,.0475f,g.eject.z},{.0030f,.0190f,.058f},recess,.0008f);                              // ejection port and chamber
        arBlock(m,{.0135f,.0460f,g.eject.z+.002f},{.0058f,.0130f,.050f},brass*.9f,.0012f);
        if(lod==0){arBlock(m,{0,.032f,-.1275f},{.016f,.022f,.0025f},dark,.0008f);cyl(m,T(0,.040f,0),-.1275f,-.1255f,.0035f,edge,12);}
    }
    {
        auto& m=arPart(out,"Top_Rail",ARS_METAL).mesh;
        arBlock(m,{0,top+.0004f,-.290f},{.0100f,.0030f,.250f},dark,.0006f);
        if(lod==0)for(int i=0;i<12;i++)arBlock(m,{0,top+.0020f,-.178f-i*.0205f},{.0100f,.0012f,.0030f},recess,.0003f);
        auto& s=arPart(out,"Sights",ARS_METAL).mesh;const float h=g.ironHeight;
        arBlock(s,{0,top+.0010f,-.432f},{.0100f,.0060f,.0180f},dark,.0010f);
        arBlock(s,{0,(top+h)*.5f,-.434f},{.0034f,h-top,.0090f},dark,.0005f);
        cyl(s,T(0,h-.0034f,0),-.4300f,-.4286f,.0014f,{.95f,.42f,.08f},10);
        arBlock(s,{0,top+.0030f,g.ironRearZ},{.0250f,.0080f,.0150f},dark,.0012f);
        for(int side:{-1,1})arBlock(s,{side*.0082f,h-.0060f,g.ironRearZ},{.0086f,.0120f,.0110f},dark,.0008f);
        if(lod==0)for(int side:{-1,1})cyl(s,T(side*.0076f,h-.0034f,0),g.ironRearZ+.0050f,g.ironRearZ+.0060f,.0012f,{.85f,.85f,.80f},10);
    }
}

// ---- TRIAD 5.56: slim burst rifle, sand furniture, three marks for three rounds ----
void buildTriad(ArsenalModel& out,const ArsenalGeometry& g,int lod){
    const float w=.0300f,rear=g.stockJoint,front=-.600f,nose=-.905f;
    {
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        extrude(m,Mat4(),{Sec(rear,w*.90f,.0250f,0,.030f,4.5f),Sec(rear-.012f,w,.0290f,0,.031f,4.5f),Sec(front+.012f,w,.0290f,0,.031f,4.5f),Sec(front,w*.94f,.0270f,0,.030f,4.5f)},24,dark,.24f);
        extrude(m,Mat4(),{Sec(-.335f,.0230f,.0130f,0,-.0080f,4),Sec(-.360f,.0250f,.0230f,0,-.0170f,4),Sec(-.505f,.0250f,.0230f,0,-.0170f,4),Sec(-.520f,.0290f,.0330f,0,-.0230f,4),Sec(-.606f,.0290f,.0330f,0,-.0210f,4),Sec(-.614f,.0260f,.0230f,0,-.0100f,4)},20,dark,.24f);
        arBlock(m,{0,-.058f,-.562f},{.064f,.012f,.094f},steel,.004f);                                           // flared magazine well
        arBlock(m,{w+.0006f,g.eject.y,g.eject.z-.010f},{.0024f,.0230f,.088f},recess,.001f);
        arBlock(m,{w+.0010f,.052f,g.eject.z+.040f},{.0070f,.0130f,.0180f},steel,.002f);                         // case deflector
        for(int side:{-1,1}){
            for(int i=0;i<3;i++)arBlock(m,{side*.0288f,-.022f,-.545f-i*.0145f},{.0024f,.0280f,.0052f},amber,.0006f,RX(.32f));
            cyl(m,basisZ({side*.0248f,-.010f,-.392f},{float(side),0,0}),0,.0042f,.0080f,edge,16,.001f,.2f);
            arBlock(m,{side*.0282f,-.013f,-.386f},{.0032f,.0065f,.0240f},edge,.0012f,RX(.30f));                 // selector
            if(lod==0)for(float z:{-.345f,-.500f})bolt(m,{side*.0245f,-.014f,z},float(side),.0032f);
        }
    }
    {
        auto& m=arPart(out,"Handguard",ARS_POLYMER).mesh;
        extrude(m,Mat4(),{Sec(front+.010f,.0290f,.0310f,0,.022f,2.6f),Sec(front-.030f,.0300f,.0320f,0,.021f,2.6f),Sec(nose+.030f,.0265f,.0285f,0,.021f,2.6f),Sec(nose,.0235f,.0255f,0,.021f,2.6f)},lod==0?28:16,sand,.26f);
        const int slots=lod==0?5:lod==1?3:0;
        for(int i=0;i<slots;i++){
            const float z=lerpf(front-.040f,nose+.040f,float(i)/(slots-1)),k=lerpf(1.f,.90f,float(i)/(slots-1));
            for(int side:{-1,1}){arBlock(m,{side*.0296f*k,.024f,z},{.0030f,.0110f,.0340f},recess,.0028f);arBlock(m,{side*.0205f*k,-.0035f,z},{.0030f,.0090f,.0340f},recess,.0022f,RZ(side*.85f));}
            arBlock(m,{0,.021f-.0317f*k,z},{.0110f,.0030f,.0340f},recess,.0012f);
        }
        arBlock(m,{0,-.0135f,nose+.030f},{.022f,.012f,.018f},sand*.8f,.003f);                                    // hand stop
    }
    {
        auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
        cyl(m,T(0,.018f,0),-1.018f,front+.02f,.0098f,steel,24,.0006f,.24f);cyl(m,T(0,.018f,0),nose-.050f,nose+.010f,.0165f,dark,20,.002f,.24f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;                                                     // three-chamber brake
        arRing(c,g.muzzle+Vec3(0,0,.022f),.0125f,.0056f,.044f,dark,24);arRing(c,g.muzzle+Vec3(0,0,.003f),.0165f,.0056f,.005f,edge,24);
        for(int i=0;i<3;i++)arRing(c,g.muzzle+Vec3(0,0,.014f+i*.0115f),.0165f,.0056f,.0052f,steel,24);
    }
    rail(arPart(out,"Top_Rail",ARS_METAL).mesh,.052f,g.opticRail.y,rear-.010f,nose+.030f,lod);
    {
        auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
        cyl(m,T(0,.024f,0),rear-.012f,-.070f,.0155f,steel,20,.001f,.24f);
        extrude(m,Mat4(),{Sec(-.012f,.0220f,.0190f,0,.030f,4),Sec(-.090f,.0230f,.0200f,0,.031f,4),Sec(-.178f,.0210f,.0190f,0,.029f,4),Sec(-.190f,.0190f,.0170f,0,.028f,4)},18,sand,.26f);
        extrude(m,Mat4(),{Sec(-.012f,.0165f,.0580f,0,-.028f,4),Sec(-.034f,.0165f,.0560f,0,-.026f,4),Sec(-.050f,.0150f,.0500f,0,-.022f,4)},16,sand,.26f);
        arStrut(m,{0,-.066f,-.040f},{0,.012f,-.168f},.0090f,sand);
        arBlock(m,{0,.050f,-.100f},{.034f,.012f,.110f},sand*.8f,.004f);                                         // cheek riser
        if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.0222f,.030f,-.075f-i*.026f},{.0022f,.0120f,.0110f},recess,.0010f);
        auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;
        arBlock(pad,{0,-.018f,-.006f},{.040f,.136f,.018f},rubber,.006f);if(lod==0)for(int i=0;i<6;i++)arBlock(pad,{0,-.066f+i*.019f,.0036f},{.032f,.0045f,.0020f},rubber*.7f,.0005f);
    }
    pistolGrip(out,g,lod,.0205f,sand);triggerGroup(out,g,-.030f,-.512f,-.092f);
    boxMagazine(out,g,lod,.0125f,.0330f,.128f,.026f,dark,sand);
    actionHandle(out,g,w,edge);ironSights(out,g,nose+.055f,g.opticRail.y);reflexSight(out,g,lod,dark);
}

// ---- HELION: a coil barrel between two rails, a glowing capacitor ladder and a side cell ----
void buildHelion(ArsenalModel& out,const ArsenalGeometry& g,int lod){
    const float w=.0360f,rear=g.stockJoint,front=-.640f;
    {
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        extrude(m,Mat4(),{Sec(rear,.0300f,.0320f,0,.030f,3.4f),Sec(rear-.020f,w,.0400f,0,.032f,3.4f),Sec(front+.050f,w,.0420f,0,.032f,3.4f),Sec(front,.0320f,.0370f,0,.028f,3.4f)},24,slate,.24f);
        extrude(m,Mat4(),{Sec(-.335f,.0250f,.0140f,0,-.0100f,4),Sec(-.360f,.0290f,.0260f,0,-.0200f,4),Sec(-.520f,.0290f,.0260f,0,-.0200f,4),Sec(-.532f,.0330f,.0370f,0,-.0280f,4),Sec(-.636f,.0330f,.0370f,0,-.0260f,4),Sec(-.646f,.0290f,.0270f,0,-.0120f,4)},20,dark,.24f);
        for(int side:{-1,1}){
            arBlock(m,{side*(w-.0005f),.034f,-.535f},{.0040f,.0300f,.112f},recess,.0015f);                        // capacitor window frame
            for(int i=0;i<2;i++)arBlock(m,{side*(w+.0010f),.0515f-.035f*i,-.535f},{.0050f,.0050f,.124f},edge*.8f,.0012f);
            for(float z:{-.4730f,-.5970f})arBlock(m,{side*(w+.0010f),.034f,z},{.0050f,.0400f,.0060f},edge*.8f,.0012f);
            tube(m,{{side*.030f,.004f,-.345f},{side*.0385f,-.004f,-.400f},{side*.0385f,-.006f,-.500f},{side*.0330f,-.004f,-.545f}},{.0048f,.0048f,.0048f,.0048f},rubber*1.3f,10);   // cable
            if(lod==0)for(float z:{-.290f,-.420f})bolt(m,{side*(w-.0014f),.046f,z},float(side),.0036f);
        }
        arBlock(m,{w+.0004f,g.eject.y,g.eject.z+.045f},{.0030f,.0220f,.060f},dark,.0012f);
    }
    {
        auto& m=arPart(out,"Handguard",ARS_POLYMER).mesh;                                                       // lower shroud, the coils stay open above it
        extrude(m,Mat4(),{Sec(front+.014f,.0330f,.0200f,0,-.020f,3.2f),Sec(front-.040f,.0320f,.0215f,0,-.021f,3.2f),Sec(-.850f,.0285f,.0195f,0,-.019f,3.2f),Sec(-.884f,.0230f,.0130f,0,-.014f,3.2f)},22,polymer,.26f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<(lod==0?7:3);i++)arBlock(m,{side*.0305f,-.020f,-.672f-i*(lod==0?.025f:.058f)},{.0030f,.0230f,.0060f},polymer*.6f,.0010f,RX(.35f));
    }
    {
        auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
        cyl(m,T(0,g.muzzle.y,0),-1.050f,front+.02f,.0125f,steel,24,.0006f,.24f);
        for(int side:{-1,1}){                                                                                    // accelerator rails
            arBlock(m,{side*.0300f,g.muzzle.y+.004f,-.860f},{.0090f,.0190f,.460f},dark,.0024f);
            if(lod<2)arBlock(m,{side*.0350f,g.muzzle.y+.004f,-.850f},{.0020f,.0060f,.400f},edge*.8f,.0006f);
        }
        for(float z:{-.685f,-.775f,-.865f,-.955f})arRing(m,{0,g.muzzle.y,z},.0285f,.0110f,.014f,steel,24);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
        arRing(c,g.muzzle+Vec3(0,0,.020f),.0170f,.0056f,.040f,dark,24);arRing(c,g.muzzle+Vec3(0,0,.036f),.0300f,.0056f,.010f,steel,24);
        arRing(c,g.muzzle+Vec3(0,0,.002f),.0130f,.0056f,.004f,edge,24);
        for(int side:{-1,1})extrude(c,Mat4(),{Sec(g.muzzle.z+.044f,.0056f,.0120f,side*.0290f,g.muzzle.y+.002f,4),Sec(g.muzzle.z+.016f,.0050f,.0105f,side*.0275f,g.muzzle.y+.002f,4),Sec(g.muzzle.z+.001f,.0030f,.0060f,side*.0225f,g.muzzle.y+.002f,4)},12,edge,.2f);
    }
    {
        auto& m=arPart(out,"Top_Rail",ARS_METAL).mesh;rail(m,.068f,g.opticRail.y,rear-.014f,-.625f,lod);
        arBlock(m,{0,.070f,-.440f},{.044f,.012f,.330f},slate*.8f,.004f);
    }
    {
        auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
        extrude(m,Mat4(),{Sec(-.014f,.0220f,.0640f,0,-.012f,4),Sec(-.060f,.0230f,.0560f,0,-.004f,4),Sec(-.150f,.0270f,.0380f,0,.018f,4),Sec(-.252f,.0290f,.0290f,0,.028f,4)},22,polymer,.28f);
        arBlock(m,{0,.056f,-.115f},{.038f,.016f,.130f},slate,.005f);
        if(lod<2)for(int side:{-1,1})arBlock(m,{side*.0245f,.008f,-.100f},{.0040f,.0300f,.0700f},recess,.0040f,RX(-.25f));
        auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;
        arBlock(pad,{0,-.013f,-.006f},{.047f,.138f,.018f},rubber,.006f);if(lod==0)for(int i=0;i<6;i++)arBlock(pad,{0,-.062f+i*.019f,.0036f},{.036f,.0045f,.0020f},rubber*.7f,.0005f);
    }
    pistolGrip(out,g,lod,.0215f,polymer);triggerGroup(out,g,-.034f,-.522f,-.094f);
    {
        auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;                       // energy cell
        extrude(m,RX(PI*.5f),{Sec(-.100f,.0200f,.0360f,0,0,5),Sec(-.010f,.0225f,.0385f,0,0,5),Sec(.055f,.0225f,.0385f,0,0,5),Sec(.066f,.0195f,.0350f,0,0,5)},20,slate,.24f);
        extrude(m,RX(PI*.5f),{Sec(.064f,.0245f,.0405f,0,0,5),Sec(.069f,.0260f,.0425f,0,0,5),Sec(.083f,.0260f,.0425f,0,0,5),Sec(.088f,.0235f,.0395f,0,0,5)},20,dark,.24f);
        for(int side:{-1,1})arBlock(m,{side*.0226f,-.028f,0},{.0024f,.0300f,.0420f},cyan*.7f,.0010f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.0236f,-.018f-i*.010f,0},{.0030f,.0022f,.0460f},dark,.0005f);
    }
    actionHandle(out,g,w,cyan);ironSights(out,g,-.612f,g.opticRail.y);reflexSight(out,g,lod,dark);
    {
        auto& m=arPart(out,"Indicators",ARS_GLASS).mesh;                                                         // brightness follows the charge
        for(float z:{-.730f,-.820f,-.910f,-1.000f})arRing(m,{0,g.muzzle.y,z},.0225f,.0110f,lod==2?.020f:.026f,cyan,lod==0?24:12);
        for(int side:{-1,1})for(int i=0;i<4;i++)arBlock(m,{side*(w+.0016f),.034f,-.4920f-i*.0286f},{.0030f,.0220f,.0190f},cyan,.0010f);
    }
}

// ---- SKIPJACK 40: short box-fed launcher with a fat ribbed barrel ----
void buildSkipjack(ArsenalModel& out,const ArsenalGeometry& g,int lod){
    const float w=.0420f,rear=g.stockJoint,front=-.610f,y=g.muzzle.y;
    {
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        extrude(m,Mat4(),{Sec(rear,.0340f,.0370f,0,.030f,4),Sec(rear-.018f,w,.0460f,0,.032f,4),Sec(front+.020f,w,.0460f,0,.032f,4),Sec(front,.0390f,.0430f,0,.030f,4)},24,olive,.26f);
        extrude(m,Mat4(),{Sec(-.285f,.0260f,.0150f,0,-.0120f,4),Sec(-.310f,.0300f,.0270f,0,-.0210f,4),Sec(-.455f,.0300f,.0270f,0,-.0210f,4),Sec(-.472f,.0400f,.0400f,0,-.0320f,4),Sec(-.598f,.0400f,.0400f,0,-.0320f,4),Sec(-.607f,.0360f,.0310f,0,-.0200f,4)},20,dark,.24f);
        arBlock(m,{0,-.071f,-.535f},{.092f,.013f,.138f},steel,.005f);
        arBlock(m,{w+.0006f,g.eject.y,-.480f},{.0030f,.0400f,.110f},recess,.0015f);
        for(int side:{-1,1}){
            arBlock(m,{side*(w+.0002f),.058f,-.400f},{.0050f,.0110f,.300f},steel,.002f);
            for(int i=0;i<2;i++)arBlock(m,{side*.0400f,-.028f,-.515f-i*.030f},{.0030f,.0320f,.0100f},amber,.0008f,RX(.32f));
            cyl(m,basisZ({side*.0295f,-.012f,-.342f},{float(side),0,0}),0,.0045f,.0085f,edge,16,.001f,.2f);
            if(lod==0)for(float z:{-.262f,-.580f})bolt(m,{side*(w-.001f),.014f,z},float(side),.0040f);
        }
    }
    {
        auto& m=arPart(out,"Handguard",ARS_POLYMER).mesh;
        extrude(m,Mat4(),{Sec(front+.014f,.0390f,.0270f,0,-.006f,3.4f),Sec(front-.030f,.0390f,.0290f,0,-.008f,3.4f),Sec(-.752f,.0370f,.0270f,0,-.006f,3.4f),Sec(-.770f,.0330f,.0220f,0,-.003f,3.4f)},22,polymer,.26f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*.0385f,-.004f,-.650f-i*.040f},{.0036f,.0200f,.0240f},recess,.0030f);
        auto& f=arPart(out,"Foregrip",ARS_POLYMER).mesh;const float z=g.supportGrip.z;
        arBlock(f,{0,-.038f,z},{.046f,.020f,.060f},dark,.004f);
        extrude(f,basisZ({0,-.040f,z},{0,-1,0},{0,0,-1}),{Sec(-.004f,.0215f,.0260f,0,0,3),Sec(.020f,.0195f,.0220f,0,0,2.6f),Sec(.090f,.0200f,.0225f,0,0,2.6f),Sec(.128f,.0215f,.0245f,0,0,3),Sec(.136f,.0195f,.0225f,0,0,3)},20,polymer,.26f);
        if(lod<2)for(int i=0;i<(lod==0?6:3);i++)arBlock(f,{0,-.066f-i*(lod==0?.014f:.028f),z-.0215f},{.026f,.0060f,.0050f},polymer*.7f,.0016f);
    }
    {
        auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
        arRing(m,{0,y,(-.878f+front+.02f)*.5f},.0290f,.0210f,.878f+front+.02f,steel,32);
        for(int i=0;i<(lod==0?5:3);i++)arRing(m,{0,y,-.785f-i*(lod==0?.016f:.032f)},.0335f,.0270f,.0070f,dark,28);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
        arRing(c,g.muzzle+Vec3(0,0,.016f),.0350f,.0210f,.032f,dark,32);arRing(c,g.muzzle+Vec3(0,0,.0025f),.0370f,.0215f,.005f,edge,32);
        if(lod<2)for(int i=0;i<8;i++){const float a=i*PI*.25f;arBlock(c,{std::cos(a)*.0352f,y+std::sin(a)*.0352f,g.muzzle.z+.017f},{.0040f,.0090f,.0160f},recess,.0012f,RZ(a));}
    }
    rail(arPart(out,"Top_Rail",ARS_METAL).mesh,.070f,g.opticRail.y,rear-.012f,-.600f,lod);
    {
        auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;
        for(int side:{-1,1}){arStrut(m,{side*.0170f,.040f,rear-.020f},{side*.0170f,.030f,-.022f},.0095f,steel);}
        arStrut(m,{0,.006f,rear-.012f},{0,-.066f,-.030f},.0105f,steel);
        extrude(m,Mat4(),{Sec(-.012f,.0240f,.0640f,0,-.014f,4),Sec(-.036f,.0240f,.0620f,0,-.013f,4),Sec(-.050f,.0200f,.0560f,0,-.010f,4)},18,polymer,.26f);
        arBlock(m,{0,.047f,-.110f},{.042f,.018f,.098f},polymer,.006f);
        auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;
        arBlock(pad,{0,-.014f,-.004f},{.051f,.138f,.022f},rubber,.008f);if(lod==0)for(int i=0;i<6;i++)arBlock(pad,{0,-.062f+i*.019f,.0076f},{.040f,.0050f,.0020f},rubber*.7f,.0005f);
    }
    pistolGrip(out,g,lod,.0220f,polymer);triggerGroup(out,g,-.036f,-.462f,-.100f);
    {
        auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;                       // three 40 mm rounds
        extrude(m,RX(PI*.5f),{Sec(-.095f,.0300f,.0500f,0,0,5),Sec(-.010f,.0330f,.0540f,0,0,5),Sec(.112f,.0330f,.0540f,0,0,5),Sec(.122f,.0300f,.0510f,0,0,5)},22,olive,.26f);
        arBlock(m,{0,-.126f,0},{.074f,.016f,.116f},dark,.005f);
        for(int side:{-1,1}){
            arBlock(m,{side*.0332f,-.052f,0},{.0024f,.0920f,.0420f},recess,.0010f);                             // window with the rounds behind it
            for(int i=0;i<3;i++)cyl(m,basisZ({side*.0300f,-.022f-i*.030f,-.019f},{0,0,1}),0,.036f,.0125f,i==0?amber:brass,lod==0?16:10,.0030f,.2f);
        }
    }
    actionHandle(out,g,w,edge);ironSights(out,g,-.585f,g.opticRail.y);reflexSight(out,g,lod,dark);
}

ArsenalModel build(int number,int lod){
    ArsenalModel result;DetailScope detail(lod);const auto& g=definitions[number-1];
    if(number==1)buildViper(result,g,lod);else if(number==2)buildTriad(result,g,lod);else if(number==3)buildHelion(result,g,lod);else buildSkipjack(result,g,lod);
    return result;
}
}
const ArsenalGeometry& arsenalNewGeometry(int number){if(number<1||number>4)throw std::out_of_range("Unbuilt new arsenal weapon");return definitions[number-1];}
const ArsenalModel& arsenalNewModel(int number,int lod){
    if(number<1||number>4||lod<0||lod>2)throw std::out_of_range("Unbuilt new arsenal weapon/LOD");
    static std::array<std::array<ArsenalModel,3>,4> cache;static bool ready[4][3]={};
    if(!ready[number-1][lod]){cache[number-1][lod]=build(number,lod);ready[number-1][lod]=true;}return cache[number-1][lod];
}
