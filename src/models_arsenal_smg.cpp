#include "arsenal_art.h"
#include <stdexcept>
using namespace arsenal_art;
namespace {
const Vec3 steel(.22f,.25f,.28f),edge(.34f,.37f,.39f),dark(.12f,.14f,.16f),polymer(.10f,.115f,.125f),rubber(.035f,.04f,.045f),recess(.021f,.025f,.03f);
const ArsenalGeometry definitions[]={
    {"SMG-01",{0,-.106f,-.30f},{0,-.017f,-.53f},{0,-.143f,-.43f},{0,.018f,-.68f},{0,.067f,-.30f},{-.041f,.036f,-.31f},{.039f,.029f,-.31f},.095f,-.24f,.73f,-.22f,-.57f,true,false},
    {"SMG-02",{0,-.108f,-.35f},{0,-.018f,-.57f},{0,-.145f,-.46f},{0,.018f,-.78f},{0,.091f,-.33f},{-.045f,.046f,-.34f},{.044f,.036f,-.34f},.119f,-.28f,.80f,-.23f,-.66f,true,false},
    {"SMG-03",{0,-.105f,-.29f},{0,-.017f,-.52f},{0,-.141f,-.415f},{0,.018f,-.73f},{0,.066f,-.29f},{-.037f,.034f,-.30f},{.036f,.027f,-.30f},.094f,-.235f,.81f,-.22f,-.62f,true,false},
    {"SMG-04",{0,-.107f,-.34f},{0,-.016f,-.54f},{0,-.145f,-.445f},{0,.018f,-.72f},{0,.078f,-.32f},{-.047f,.041f,-.33f},{.044f,.032f,-.33f},.106f,-.26f,.78f,-.22f,-.64f,true,false},
    {"SMG-05",{0,-.111f,-.34f},{0,-.021f,-.62f},{0,-.15f,-.46f},{0,.018f,-.80f},{0,.090f,-.34f},{-.060f,.043f,-.35f},{.058f,.033f,-.35f},.118f,-.29f,1.04f,-.25f,-.70f,false,false},
    {"SMG-06",{0,-.102f,-.33f},{0,-.016f,-.59f},{0,-.14f,-.45f},{0,.018f,-.82f},{0,.065f,-.33f},{-.033f,.03f,-.34f},{.032f,.027f,-.34f},.093f,-.27f,.67f,-.22f,-.72f,true,false},
    {"SMG-07",{0,-.11f,-.31f},{0,-.019f,-.55f},{0,-.146f,-.435f},{0,.018f,-.69f},{0,.094f,-.31f},{-.053f,.04f,-.32f},{.05f,.035f,-.32f},.122f,-.25f,.92f,-.225f,-.60f,false,false},
    {"SMG-08",{0,-.101f,-.28f},{0,-.014f,-.455f},{0,-.14f,-.39f},{0,.018f,-.56f},{0,.100f,-.28f},{-.039f,.039f,-.29f},{.036f,.03f,-.29f},.128f,-.23f,.62f,-.20f,-.50f,true,false}
};
ArsenalModel build(int number,int lod){
    const auto& g=definitions[number-1];ArsenalModel result;DetailScope detail(lod);
    const bool lumen=number==6,badger=number==7,wisp=number==8;
    const bool piper=number==1||lumen,mantis=number==2||badger,tall=number==3,smooth=number==4||wisp,heavy=number==5;
    const float width=lumen?.026f:badger?.049f:wisp?.038f:heavy?.055f:smooth?.045f:mantis?.040f:tall?.029f:.034f;
    const float rear=g.stockJoint,front=lumen?-.51f:badger?-.45f:wisp?-.42f:heavy?-.55f:mantis?-.53f:smooth?-.48f:tall?-.47f:-.40f;
    {
        auto& m=arPart(result,"Body_Main",ARS_METAL).mesh;
        if(badger){arBlock(m,{0,.027f,(rear+front)*.5f},{width*2,.105f,rear-front},dark,.008f);arBlock(m,{0,.025f,rear+.004f},{.112f,.12f,.019f},polymer,.007f);}
        else if(mantis)extrude(m,Mat4(),{Sec(rear,width,.057f,0,.032f,3),Sec(-.38f,width,.047f,0,.026f,3),Sec(front,.030f,.026f,0,.018f,3)},8,dark,.24f);
        else if(smooth)extrude(m,Mat4(),{Sec(rear,.030f,.027f,0,.020f,2.7f),Sec(rear-.045f,width,.045f,0,.022f,2.7f),Sec(front+.02f,width,.038f,0,.022f,2.7f),Sec(front,.037f,.030f,0,.018f,2.7f)},24,steel*.7f,.24f);
        else {arBlock(m,{0,.020f,(rear+front)*.5f},{width*2,heavy?.110f:tall?.063f:.073f,rear-front},dark,heavy?.005f:.008f);arBlock(m,{0,.056f,(rear+front)*.5f},{width*1.65f,heavy?.035f:.018f,rear-front-.015f},steel*.72f,.006f);}
        arBlock(m,{0,-.033f,(g.primaryGrip.z+g.magazineSeat.z)*.5f},{width*1.6f,heavy?.080f:.065f,std::fabs(g.primaryGrip.z-g.magazineSeat.z)+.09f},dark,.003f);
        arBlock(m,{-width-.001f,-.008f,g.primaryGrip.z},{.005f,.010f,.027f},edge,.001f);
        arBlock(m,{width+.001f,.032f,g.eject.z},{.003f,.021f,.066f},recess,.001f);
        if(mantis)for(int side:{-1,1})arBlock(m,{side*(width-.001f),.036f,-.34f},{.006f,.032f,.11f},{.14f,.19f,.13f},.002f,RX(side*.25f));
        if(heavy)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(width+.003f),.018f,-.29f-i*.077f},{.009f,.086f,.013f},edge*.72f,.001f);
        if(lumen)for(int side:{-1,1})arBlock(m,{side*(width+.0005f),.026f,-.36f},{.0025f,.024f,.105f},edge*.7f,.001f);
        if(lod==0&&!smooth)for(int side:{-1,1})for(int i=0;i<2;i++)cyl(m,basisZ({side*(width-.001f),.024f,rear-.04f-i*.11f},{float(side),0,0}),0,.002f,heavy?.0045f:.003f,edge,12);
    }
    {
        auto& m=arPart(result,"Handguard",smooth?ARS_POLYMER:ARS_METAL).mesh;const float nose=smooth?g.muzzle.z+.015f:g.barrelJoint+.009f;
        if(badger){
            for(int side:{-1,1})for(float y:{-.006f,.044f})arStrut(m,{side*.035f,y,front+.016f},{side*.028f,y,nose-.002f},.016f,dark);
            for(float z:{front+.008f,nose})arRing(m,{0,.018f,z},.052f,.022f,.015f,steel,8);
        }
        else if(lumen){
            for(int side:{-1,1})for(float y:{-.008f,.044f})arBlock(m,{side*.026f,y,(front+nose)*.5f},{.007f,.014f,front-nose+.008f},dark,.002f);
            for(int side:{-1,1})for(int i=0;i<4;i++)arBlock(m,{side*.027f,.018f,lerpf(nose+.006f,front-.006f,i/3.f)},{.006f,.052f,.010f},steel,.001f);
        }
        else if(mantis)extrude(m,Mat4(),{Sec(front+.01f,.040f,.036f,0,.019f,3),Sec(nose,.029f,.026f,0,.018f,3)},6,dark,.24f);
        else if(smooth)extrude(m,Mat4(),{Sec(front+.018f,.043f,.037f,0,.020f,2.7f),Sec(nose+.025f,.038f,.033f,0,.020f,2.7f),Sec(nose,.029f,.028f,0,.018f,2.7f)},24,polymer,.28f);
        else if(tall){cyl(m,T(0,.018f,0),nose,front+.015f,.031f,steel,24,.001f,.24f);arRing(m,{0,.018f,nose},.036f,.026f,.015f,edge,24);}
        else {
            float half=heavy?.055f:.033f;
            for(float y:{heavy?.063f:.044f,heavy?-.025f:-.009f})arBlock(m,{0,y,(front+nose)*.5f},{half*2,.018f,front-nose+.012f},dark,.003f);
            for(int side:{-1,1})for(int i=0;i<(heavy?4:3);i++)arBlock(m,{side*half,.019f,lerpf(nose+.01f,front-.01f,float(i)/(heavy?3:2))},{.010f,heavy?.080f:.048f,heavy?.021f:.014f},steel,.001f);
        }
        if(lod<2&&(mantis||smooth))for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(smooth?.038f:.033f),.026f,front-.035f-i*.035f},{.002f,.005f,.023f},recess,.0004f);
    }
    {
        auto& barrel=arPart(result,"Barrel_Outer",ARS_METAL).mesh;
        cyl(barrel,T(0,.018f,0),g.muzzle.z+.032f,front+.02f,heavy?.016f:.010f,steel,24,.0006f,.24f);
        auto& crown=arPart(result,"Muzzle_Device",ARS_METAL).mesh;
        arRing(crown,g.muzzle+Vec3(0,0,.022f),heavy?.029f:smooth?.023f:.017f,.0055f,.044f,dark,heavy?12:24);
        arRing(crown,g.muzzle+Vec3(0,0,.003f),heavy?.029f:smooth?.023f:.017f,.0055f,.004f,edge,24);
        auto& rail=arPart(result,"Top_Rail",ARS_METAL).mesh;
        float a=rear-.01f,b=(piper||tall)?front+.015f:g.barrelJoint+.04f;
        arBlock(rail,{0,(g.opticRail.y+.047f)*.5f,(a+b)*.5f},{.035f,g.opticRail.y-.047f,a-b},dark,.001f);
        if(lod<2){int n=piper||tall?5:lod==0?14:7;for(int i=0;i<n;i++)arBlock(rail,{0,g.opticRail.y+.001f,lerpf(a-.008f,b+.008f,float(i)/(n-1))},{.041f,.005f,.008f},edge,.0005f);}
    }
    {
        auto& stock=arPart(result,"Stock",ARS_POLYMER).mesh;const float butt=wisp?-.065f:lumen?-.045f:badger?-.035f:piper?-.035f:mantis?-.055f:tall?-.04f:-.025f;
        if(wisp){arBlock(stock,{0,.023f,(rear+butt)*.5f},{.018f,.021f,butt-rear+.013f},steel,.003f);}
        else if(heavy||badger){extrude(stock,Mat4(),{Sec(butt,.038f,.064f,0,-.008f,4),Sec(-.12f,.035f,.048f,0,.006f,4),Sec(rear-.012f,.027f,.027f,0,.021f,4)},16,polymer,.28f);arBlock(stock,{0,.056f,-.115f},{.063f,.024f,.12f},polymer,.006f);}
        else if(mantis){arBlock(stock,{0,.034f,(rear+butt)*.5f},{.022f,.027f,butt-rear+.015f},polymer,.004f);arBlock(stock,{0,.024f,rear+.008f},{.047f,.049f,.035f},polymer,.004f);}
        else if(tall){arStrut(stock,{-.024f,.027f,rear-.008f},{-.024f,.027f,butt-.005f},.011f,polymer);arStrut(stock,{-.024f,.014f,rear+.008f},{-.024f,-.048f,butt-.005f},.009f,polymer);cyl(stock,basisZ({-.039f,.020f,rear+.008f},{1,0,0}),0,.07f,.019f,edge,20,.001f,.24f);}
        else for(int side:{-1,1})arStrut(stock,{side*(smooth?.029f:.022f),.025f,rear-.009f},{side*(smooth?.029f:.022f),.025f,butt-.004f},smooth?.009f:.007f,steel);
        auto& pad=arPart(result,"Stock_Pad",ARS_RUBBER).mesh;
        arBlock(pad,{0,-.025f,butt},{heavy?.088f:tall?.053f:.065f,heavy?.15f:.12f,.022f},rubber,.005f);
        if(lod==0)for(int i=0;i<5;i++)arBlock(pad,{0,-.065f+i*.020f,butt+.011f},{heavy?.073f:.047f,.004f,.002f},rubber*.75f,.0004f);
        auto& grip=arPart(result,"Grip",ARS_POLYMER).mesh;Mat4 t=T(g.primaryGrip)*RX(mantis?-.34f:smooth?-.16f:-.22f);
        pillow(grip,t,{heavy?.059f:tall?.040f:.044f,.14f,heavy?.072f:.059f},polymer,.005f,smooth?2.7f:4.2f,18);
        if(piper)arBlock(grip,g.primaryGrip+Vec3(0,-.066f,.014f),{.052f,.013f,.073f},polymer,.003f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(grip,t.transformPoint({side*(heavy?.030f:tall?.021f:.023f),-.043f+i*.018f,0}),{.0015f,heavy?.005f:.0025f,.045f},polymer*.62f,.0004f);
    }
    {
        auto& guard=arPart(result,"Trigger_Group",ARS_METAL).mesh;float z=g.primaryGrip.z;
        for(int side:{-1,1})tube(guard,{{side*.014f,-.027f,z-.010f},{side*.014f,-.065f,z-.067f},{side*.014f,-.078f,z-.052f},{side*.014f,-.078f,z+.012f},{side*.014f,-.034f,z+.022f}},
            {.003f,.003f,.003f,.003f,.003f},steel,10);
        arBlock(guard,{0,-.077f,z-.016f},{.029f,.006f,.070f},steel,.001f);
        Vec3 trigger=g.primaryGrip+Vec3(0,.04f,-.06f);tube(guard,{trigger+Vec3(0,.035f,0),trigger+Vec3(0,.012f,-.005f),trigger+Vec3(0,-.002f,.003f)},{.003f,.003f,.002f},edge,10);
        auto& p=arPart(result,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& magazine=p.mesh;
        const float len=tall?.29f:lumen?.17f:wisp?.125f:badger?.185f:piper?.195f:mantis?.17f:smooth?.158f:.17f,hw=lumen?.018f:wisp?.022f:badger?.026f:heavy?.027f:tall?.019f:.023f,curve=badger?.067f:wisp?.023f:mantis?.046f:smooth?.039f:tall?.024f:0;
        extrude(magazine,RX(PI*.5f),{Sec(-.105f,hw*.92f,.032f,0,0,4),Sec(0,hw,.034f,0,0,4),Sec(len*.63f,hw,.035f,0,-curve*.24f,4),Sec(len,hw*1.05f,.036f,0,-curve,4)},20,steel,.23f);
        arBlock(magazine,{0,-len-.004f,-curve},{hw*(smooth?2.65f:2.45f),heavy?.020f:.013f,.086f},dark,.002f);
        if(badger)for(float y:{-.052f,-.12f})arBlock(magazine,{0,y,-curve*.35f},{hw*2.15f,.013f,.078f},polymer,.002f);
        if(lod<2&&!smooth)for(int side:{-1,1})for(int row=0;row<(tall?3:2);row++)arBlock(magazine,{side*(hw+.0006f),-len*.48f,-.025f+row*.022f},{.002f,len*.73f,.005f},edge*.7f,.0004f);
        if(number==4&&lod==0){
            for(int side:{-1,1})arBlock(magazine,{side*.0238f,-.075f,-.009f},{.003f,.084f,.049f},recess,.001f);
            auto& window=arPart(result,"Magazine_Window",ARS_GLASS);window.local=T(g.magazineSeat);
            for(int side:{-1,1}){unsigned base=unsigned(window.mesh.vertices.size());Vec3 n(float(side),0,0),c(.32f,.39f,.43f);
                for(Vec3 pos:std::array<Vec3,4>{{{side*.0255f,-.038f,-.030f},{side*.0255f,-.112f,-.030f},{side*.0255f,-.112f,.012f},{side*.0255f,-.038f,.012f}}})window.mesh.vertices.push_back({pos,n,{0,0},c});
                addTriFix(window.mesh,base,base+1,base+2);addTriFix(window.mesh,base,base+2,base+3);
            }
        }
    }
    {
        auto& action=arPart(result,"Action",ARS_METAL).mesh;
        arBlock(action,g.charge,{.013f,.013f,.043f},edge,.001f);
        arBlock(action,{(g.charge.x-width)*.5f,g.charge.y,g.charge.z},{std::fabs(g.charge.x+width)+.007f,.009f,.017f},steel,.001f);
        arBlock(action,{width+.002f,g.eject.y,g.eject.z},{.006f,.014f,.046f},steel,.001f);
        auto& sights=arPart(result,"Sights",ARS_METAL).mesh;
        const float frontSight=g.barrelJoint+.04f;
        arBlock(sights,{0,(g.ironHeight+.006f)*.5f,frontSight},{.028f,g.ironHeight-.030f,.022f},dark,.001f);
        arBlock(sights,{0,g.ironHeight-.006f,frontSight},{.003f,.012f,.004f},edge,.0004f);
        arBlock(sights,{0,g.opticRail.y+.005f,g.ironRearZ},{.030f,.010f,.026f},dark,.001f);
        for(int side:{-1,1})arBlock(sights,{side*.011f,g.ironHeight-.008f,g.ironRearZ},{.005f,.022f,.009f},steel,.0006f);
    }
    if(!piper&&!tall){
        auto& optic=arPart(result,"Optic",ARS_METAL);optic.local=T(g.opticRail);auto& m=optic.mesh;
        arBlock(m,{0,.010f,0},{.034f,.020f,.061f},dark,.003f);
        if(badger){arRing(m,{0,.044f,0},.028f,.020f,.065f,dark,24);arBlock(m,{0,.077f,0},{.064f,.010f,.058f},steel,.002f);for(int side:{-1,1})arBlock(m,{side*.029f,.049f,0},{.009f,.050f,.052f},dark,.002f);}
        else if(smooth){arRing(m,{0,.044f,-.025f},.025f,.019f,.011f,steel,24);arRing(m,{0,.044f,.026f},.025f,.019f,.011f,steel,24);arRing(m,{0,.044f,0},.023f,.019f,.05f,dark,24);}
        else {
            for(int side:{-1,1})arBlock(m,{side*.022f,.044f,0},{heavy?.010f:.007f,.045f,.055f},dark,.002f);
            for(float y:{.021f,.067f})arBlock(m,{0,y,0},{.049f,.007f,.055f},dark,.002f);
            arBlock(m,{.031f,.033f,0},{.014f,.018f,.022f},edge,.002f);
        }
        arLens(result,g,lod,smooth?.019f:.018f);
    }
    return result;
}
}
const ArsenalGeometry& arsenalSmgGeometry(int number){if(number<1||number>8)throw std::out_of_range("Unbuilt arsenal SMG");return definitions[number-1];}
ArsenalModel buildLightSmg(int number,int lod);
const ArsenalModel& arsenalSmgModel(int number,int lod){
    if(number<1||number>8||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal SMG/LOD");
    static std::array<std::array<ArsenalModel,3>,8> cache;static bool ready[8][3]={};
    if(!ready[number-1][lod]){cache[number-1][lod]=number==3||number==5||number==6?buildLightSmg(number,lod):build(number,lod);ready[number-1][lod]=true;}return cache[number-1][lod];
}
