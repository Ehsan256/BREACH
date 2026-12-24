#include "arsenal_model.h"
#include "models_prims.h"
#include "models.h"
#include <stdexcept>

using namespace mp;
namespace {
const Vec3 steel(.20f,.225f,.24f),edge(.31f,.335f,.35f),graphite(.12f,.145f,.16f),
    polymer(.105f,.115f,.12f),rubber(.035f,.039f,.04f),recess(.019f,.022f,.025f);
const ArsenalGeometry definitions[]={
    {"AR-01",{0,-.115f,-.505f},{0,-.017f,-.83f},{0,-.15f,-.605f},{0,.018f,-1.18f},{0,.075f,-.45f},{-.048f,.035f,-.48f},{.045f,.025f,-.48f},.103f,-.39f,.97f,-.34f,-1.04f,false,false},
    {"AR-02",{0,-.112f,-.505f},{0,-.012f,-.83f},{0,-.15f,-.60f},{0,.018f,-1.22f},{0,.067f,-.45f},{-.041f,.030f,-.48f},{.040f,.025f,-.47f},.085f,-.35f,.83f,-.34f,-1.01f,true,false},
    {"AR-03",{0,-.12f,-.505f},{0,-.023f,-.81f},{0,-.158f,-.605f},{0,.018f,-1.15f},{0,.085f,-.45f},{-.056f,.040f,-.47f},{.055f,.030f,-.47f},.113f,-.39f,1.19f,-.31f,-1.00f,false,false},
    {"AR-04",{0,-.115f,-.57f},{0,-.017f,-.79f},{0,-.155f,-.30f},{0,.018f,-1.03f},{0,.09f,-.40f},{-.046f,.040f,-.60f},{.045f,.035f,-.28f},.118f,-.34f,.96f,-.15f,-.93f,false,true},
    {"AR-05",{0,-.112f,-.505f},{0,-.015f,-.87f},{0,-.152f,-.61f},{0,.018f,-1.20f},{0,.073f,-.45f},{-.045f,.031f,-.49f},{.044f,.027f,-.48f},.101f,-.39f,.91f,-.34f,-1.08f,true,false},
    {"AR-06",{0,-.115f,-.505f},{0,-.017f,-.88f},{0,-.16f,-.64f},{0,.018f,-1.30f},{0,.063f,-.45f},{-.047f,.035f,-.48f},{.044f,.028f,-.48f},.103f,-.39f,1.03f,-.34f,-1.08f,false,false},
    {"AR-07",{0,-.115f,-.505f},{0,-.017f,-.87f},{0,-.158f,-.60f},{0,.018f,-1.16f},{0,.086f,-.43f},{-.054f,.038f,-.47f},{.052f,.030f,-.47f},.114f,-.37f,.98f,-.34f,-1.07f,true,false},
    {"AR-08",{0,-.115f,-.54f},{0,-.015f,-.90f},{0,-.158f,-.64f},{0,.018f,-1.38f},{0,.080f,-.48f},{-.041f,.033f,-.50f},{.038f,.030f,-.49f},.108f,-.40f,1.10f,-.34f,-1.10f,false,false},
    {"AR-09",{0,-.115f,-.47f},{0,-.017f,-.70f},{0,-.155f,-.56f},{0,.018f,-.98f},{0,.083f,-.42f},{-.059f,.037f,-.44f},{.057f,.030f,-.43f},.111f,-.36f,.91f,-.32f,-.88f,true,false},
    {"AR-10",{0,-.115f,-.52f},{0,-.017f,-.86f},{0,-.16f,-.62f},{0,.018f,-1.23f},{0,.086f,-.46f},{-.060f,.040f,-.49f},{.058f,.031f,-.48f},.114f,-.38f,1.04f,-.34f,-1.05f,true,false}
};
void block(MeshBuilder& m,Vec3 p,Vec3 size,Vec3 color,float bevel=.0015f,const Mat4& rotation=Mat4()) {
    if(g_detail<.3f)m.addBoxMat(T(p)*rotation,size,color,.24f);
    else pillow(m,T(p)*rotation,size,color,bevel,6.f,12);
}
void strut(MeshBuilder& m,Vec3 a,Vec3 b,float radius,Vec3 color) {
    cyl(m,basisZ(a,b-a),0,length(b-a),radius,color,12,.001f,.24f);
}
void ring(MeshBuilder& m,Vec3 center,float outer,float inner,float depth,Vec3 color,int sides) {
    sides=dseg(sides,8);
    for(int i=0;i<sides;i++) {
        float a=2*PI*i/sides,b=2*PI*(i+1)/sides;
        auto point=[&](float radius,float angle,float z){return center+Vec3(radius*std::cos(angle),radius*std::sin(angle),z);};
        auto quad=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 normal) {
            unsigned base=unsigned(m.vertices.size());
            m.vertices.push_back({a,normal,{0,0},color});m.vertices.push_back({b,normal,{1,0},color});
            m.vertices.push_back({c,normal,{1,1},color});m.vertices.push_back({d,normal,{0,1},color});
            addTriFix(m,base,base+1,base+2);addTriFix(m,base,base+2,base+3);
        };
        float z=depth*.5f;Vec3 normal(std::cos((a+b)*.5f),std::sin((a+b)*.5f),0);
        quad(point(outer,a,-z),point(outer,b,-z),point(inner,b,-z),point(inner,a,-z),{0,0,-1});
        quad(point(outer,b,z),point(outer,a,z),point(inner,a,z),point(inner,b,z),{0,0,1});
        quad(point(outer,a,z),point(outer,b,z),point(outer,b,-z),point(outer,a,-z),normal);
        quad(point(inner,b,z),point(inner,a,z),point(inner,a,-z),point(inner,b,-z),normal*-1);
    }
}
ArsenalPart& part(ArsenalModel& model,const char* name,int material) {
    model.parts.push_back({});auto& p=model.parts.back();p.name=name;p.material=material;return p;
}
// Insert inside the models_arsenal_rifles.cpp authoring namespace after helpers.
// Original geometry for briefs AR-06..AR-10. Not registered until reviewed.
ArsenalModel buildAdditionalRifle(int number,int lod) {
    const auto& g=definitions[number-1];ArsenalModel result;
    struct Detail {float previous=g_detail;~Detail(){g_detail=previous;}} scoped;
    g_detail=lod==0?1.f:lod==1?.52f:.23f;
    const bool wood=number==6,nomad=number==7,precision=number==8,compact=number==9;
    const Vec3 walnut(.31f,.17f,.085f),blued(.19f,.22f,.26f),satin(.43f,.46f,.48f);
    const float rear=g.stockJoint,front=compact?-.59f:precision?-.69f:-.66f;
    const float width=wood?.039f:nomad?.046f:precision?.032f:compact?.051f:.052f;
    {
        auto& m=part(result,"Body_Main",ARS_METAL).mesh;
        if(wood) {
            extrude(m,Mat4(),{Sec(rear,.032f,.029f,0,.018f,2.6f),Sec(rear-.025f,width,.037f,0,.018f,2.6f),
                Sec(front+.025f,width,.036f,0,.018f,2.6f),Sec(front,.031f,.029f,0,.018f,2.6f)},24,blued,.24f);
            block(m,{0,.055f,-.475f},{.055f,.018f,.28f},blued,.008f);
        } else if(nomad) {
            extrude(m,Mat4(),{Sec(rear,width*.8f,.028f,0,.02f,3),Sec(rear-.02f,width,.045f,0,.02f,3),
                Sec(front,width,.038f,0,.027f,3)},6,graphite,.24f);
            block(m,{0,-.027f,-.49f},{.069f,.065f,.27f},graphite*.83f,.005f);
        } else if(precision) {
            extrude(m,Mat4(),{Sec(rear,.029f,.025f,0,.025f,4),Sec(-.43f,width,.031f,0,.025f,4),
                Sec(-.62f,.029f,.027f,0,.025f,4),Sec(front,.026f,.024f,0,.025f,4)},16,blued,.24f);
            extrude(m,Mat4(),{Sec(-.41f,.023f,.018f,0,-.016f,4),Sec(-.51f,.030f,.045f,0,-.022f,4),Sec(-.64f,.022f,.023f,0,-.015f,4)},12,graphite,.24f);
        } else if(compact) {
            extrude(m,Mat4(),{Sec(rear,.036f,.043f,0,.018f,3),Sec(rear-.025f,width,.056f,0,.012f,3),
                Sec(front+.025f,width,.054f,0,.012f,3),Sec(front,.039f,.040f,0,.018f,3)},8,graphite,.24f);
            for(int side:{-1,1})block(m,{side*.050f,-.006f,-.47f},{.006f,.062f,.13f},edge*.60f,.002f,RX(side*.18f));
        } else {
            extrude(m,Mat4(),{Sec(rear,.033f,.030f,0,.024f,3),Sec(rear-.035f,width,.048f,0,.024f,3),
                Sec(-.58f,width,.048f,0,.024f,3),Sec(front,.037f,.032f,0,.024f,3)},8,graphite,.24f);
            block(m,{0,.072f,-.50f},{.027f,.020f,.30f},edge*.75f,.002f);
            for(int side:{-1,1}) {
                block(m,{side*.048f,.012f,-.49f},{.009f,.051f,.20f},blued,.002f,RX(side*.12f));
                block(m,{side*.053f,.034f,-.49f},{.002f,.004f,.15f},{.36f,.26f,.14f},.0005f);
            }
        }
        block(m,{0,-.031f,(g.primaryGrip.z+g.magazineSeat.z)*.5f},{width*1.65f,precision?.060f:.075f,std::fabs(g.primaryGrip.z-g.magazineSeat.z)+.10f},wood?blued:graphite,.003f);
        // The left selector and right ejection cover remain intentionally asymmetric.
        block(m,{-width-.002f,-.012f,g.primaryGrip.z},{.005f,.011f,.032f},edge,.001f);
        block(m,{width+.001f,.030f,g.eject.z},{.003f,.024f,.078f},recess,.001f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ({side*(width-.001f),.017f,rear-.04f-i*.09f},{float(side),0,0}),0,.002f,.0033f,edge,10);
    }
    {
        auto& m=part(result,"Handguard",wood?ARS_POLYMER:ARS_METAL).mesh;
        float back=front-.007f,nose=g.barrelJoint+.012f;
        if(wood) {
            extrude(m,Mat4(),{Sec(back,.042f,.037f,0,.01f,2.5f),Sec(back-.04f,.044f,.041f,0,.01f,2.5f),
                Sec(nose+.03f,.035f,.034f,0,.015f,2.5f),Sec(nose,.032f,.030f,0,.015f,2.5f)},24,walnut,.27f);
            auto& bands=part(result,"Retaining_Bands",ARS_METAL).mesh;
            ring(bands,{0,.015f,back-.035f},.046f,.039f,.014f,blued,24);
            ring(bands,{0,.015f,nose+.025f},.038f,.032f,.014f,blued,24);
        } else if(nomad) {
            extrude(m,Mat4(),{Sec(back,.047f,.041f,0,.021f,3),Sec(nose+.025f,.049f,.043f,0,.021f,3),Sec(nose,.043f,.037f,0,.021f,3)},6,graphite,.24f);
            for(int side:{-1,1}) {
                block(m,{side*.043f,.016f,(back+nose)*.5f},{.004f,.034f,(back-nose)*.86f},graphite*.64f,.002f);
                if(lod<2)for(int i=0;i<5;i++)block(m,{side*.046f,.031f,lerpf(nose+.035f,back-.035f,i/4.f)},{.001f,.006f,.034f},recess,.0005f);
            }
        } else if(precision) {
            extrude(m,Mat4(),{Sec(back,.028f,.026f,0,.018f,3.2f),Sec(nose,.025f,.023f,0,.018f,3.2f)},12,blued,.24f);
            if(lod<2)for(int side:{-1,1})for(int row=0;row<2;row++)block(m,{side*.027f,.009f+row*.015f,(back+nose)*.5f},{.0015f,.003f,(back-nose)*.82f},recess,.0004f);
        } else if(compact) {
            for(float y:{-.019f,.059f})block(m,{0,y,(back+nose)*.5f},{.103f,.020f,back-nose},graphite,.004f);
            for(int side:{-1,1})for(int i=0;i<4;i++) {
                float z=lerpf(nose+.025f,back-.025f,i/3.f);
                strut(m,{side*.047f,-.015f,z+.016f},{side*.047f,.057f,z-.022f},.010f,steel);
            }
            ring(m,{0,.019f,nose},.066f,.043f,.022f,edge*.75f,12);
        } else {
            for(float y:{-.014f,.054f})block(m,{0,y,(back+nose)*.5f},{.087f,.017f,back-nose},graphite,.003f);
            for(int side:{-1,1})for(int i=0;i<5;i++) {
                float z=lerpf(nose+.018f,back-.018f,i/4.f);
                block(m,{side*.041f,.020f,z},{.012f,.062f,i%2?.025f:.048f},i%2?steel:graphite,.002f,RX(side*.23f));
            }
            ring(m,{0,.019f,nose},.054f,.036f,.017f,steel,8);
        }
    }
    {
        auto& m=part(result,"Barrel_Outer",ARS_METAL).mesh;
        cyl(m,T(0,.018f,0),g.muzzle.z+.032f,front+.025f,precision?.010f:compact?.016f:.012f,blued,24,.0006f,.24f);
        auto& crown=part(result,"Muzzle_Device",ARS_METAL).mesh;
        float r=wood?.014f:precision?.017f:compact?.025f:.022f;
        ring(crown,g.muzzle+Vec3(0,0,.022f),r,.006f,.044f,wood?blued:graphite,wood?24:compact?12:8);
        ring(crown,g.muzzle+Vec3(0,0,.003f),r,.006f,.004f,edge,24);
    }
    if(!wood) {
        auto& m=part(result,"Top_Rail",ARS_METAL).mesh;
        const float a=rear-.005f,b=g.barrelJoint+.045f;
        block(m,{0,(g.opticRail.y+.05f)*.5f,(a+b)*.5f},{.041f,g.opticRail.y-.05f,a-b},steel,.001f);
        if(lod<2){int n=lod==0?22:11;for(int i=0;i<n;i++)block(m,{0,g.opticRail.y+.002f,lerpf(a-.01f,b+.01f,float(i)/(n-1))},{.045f,.005f,lod==0?.009f:.014f},edge,.0005f);}
    }
    {
        auto& m=part(result,"Stock",ARS_POLYMER).mesh;float butt=nomad?-.065f:compact?-.040f:.010f;
        if(wood) {
            extrude(m,Mat4(),{Sec(butt,.039f,.077f,0,-.019f,2.8f),Sec(butt-.09f,.037f,.062f,0,-.007f,2.8f),
                Sec(-.23f,.030f,.040f,0,.009f,2.8f),Sec(rear+.007f,.024f,.026f,0,.020f,2.8f)},24,walnut,.28f);
            block(m,{0,.051f,-.13f},{.053f,.014f,.17f},walnut,.006f);
        } else if(nomad) {
            block(m,{0,.013f,rear+.015f},{.066f,.087f,.041f},polymer,.006f);
            cyl(m,basisZ({-.037f,.015f,rear+.015f},{1,0,0}),0,.074f,.021f,edge,20,.001f,.24f);
            block(m,{0,.029f,(rear+butt)*.5f},{.039f,.037f,std::fabs(butt-rear)},polymer,.006f);
            strut(m,{0,.005f,rear+.025f},{0,-.055f,butt-.010f},.017f,polymer);
        } else if(precision) {
            block(m,{0,-.017f,(rear+butt)*.5f},{.063f,.069f,butt-rear},polymer,.007f);
            block(m,{0,.051f,-.15f},{.065f,.034f,.19f},polymer,.006f);
            for(int side:{-1,1})block(m,{side*.025f,.025f,-.17f},{.011f,.028f,.16f},edge*.65f,.002f);
        } else if(compact) {
            for(int side:{-1,1}) {
                strut(m,{side*.025f,.038f,rear-.005f},{side*.025f,.035f,butt-.01f},.012f,polymer);
                strut(m,{side*.025f,.014f,rear+.005f},{side*.025f,-.065f,butt-.01f},.012f,polymer);
            }
        } else {
            for(int side:{-1,1}) {
                strut(m,{side*.027f,.025f,rear-.01f},{side*.027f,.025f,butt-.01f},.009f,steel);
                strut(m,{side*.027f,-.020f,rear-.01f},{side*.027f,-.055f,butt-.01f},.010f,polymer);
            }
            extrude(m,Mat4(),{Sec(-.06f,.035f,.025f,0,.052f,3),Sec(-.18f,.032f,.025f,0,.052f,3),Sec(-.26f,.022f,.013f,0,.042f,3)},12,polymer,.27f);
        }
        auto& pad=part(result,"Stock_Pad",ARS_RUBBER).mesh;
        block(pad,{0,-.021f,butt},{precision?.085f:.074f,precision?.17f:.148f,nomad?.032f:.022f},rubber,.006f);
        if(lod==0)for(int i=0;i<6;i++)block(pad,{0,-.078f+i*.020f,butt+(nomad?.0165f:.0115f)},{.063f,.004f,.002f},rubber*.72f,.0005f);
    }
    {
        auto& m=part(result,"Grip",ARS_POLYMER).mesh;
        const Mat4 t=T(g.primaryGrip)*RX(nomad?-.32f:wood?-.15f:-.22f);
        pillow(m,t,{precision?.041f:compact?.057f:.047f,.145f,compact?.072f:.063f},wood?walnut:polymer,.005f,wood?2.7f:4.2f,18);
        if(nomad)block(m,g.primaryGrip+Vec3(0,.061f,.024f),{.055f,.021f,.078f},polymer,.005f);
        if(lod==0&&!wood)for(int side:{-1,1})for(int i=0;i<6;i++)block(m,t.transformPoint({side*(precision?.021f:compact?.029f:.024f),-.047f+i*.017f,0}),{.0015f,.003f,.043f},polymer*.65f,.0003f);
    }
    {
        auto& m=part(result,"Trigger_Group",ARS_METAL).mesh;float z=g.primaryGrip.z;
        for(int side:{-1,1})tube(m,{{side*.014f,-.034f,z-.010f},{side*.014f,-.070f,z-.068f},{side*.014f,-.085f,z-.056f},{side*.014f,-.085f,z+.010f},{side*.014f,-.044f,z+.025f}},
            {.003f,.003f,.003f,.003f,.003f},steel,10);
        block(m,{0,-.083f,z-.018f},{.029f,.006f,.071f},steel,.001f);
        Vec3 trigger=g.primaryGrip+Vec3(0,.04f,-.06f);tube(m,{trigger+Vec3(0,.040f,0),trigger+Vec3(0,.014f,-.006f),trigger+Vec3(0,-.002f,.004f)},{.003f,.003f,.002f},edge,10);
    }
    {
        auto& p=part(result,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
        const float curve=wood?.065f:precision?.016f:compact?.030f:.036f,len=compact?.131f:wood?.19f:.176f,hw=compact?.026f:.022f;
        extrude(m,RX(PI*.5f),{Sec(-.105f,hw*.92f,.036f,0,0,4),Sec(-.015f,hw,.039f,0,0,4),Sec(len*.48f,hw,.040f,0,-curve*.30f,4),Sec(len,hw*1.08f,.042f,0,-curve,4)},20,blued,.23f);
        block(m,{0,-len-.005f,-curve},{hw*2.4f,compact?.019f:.013f,.093f},graphite,.002f);
        if(lod<2)for(int side:{-1,1})block(m,{side*(hw+.001f),-.075f,-curve*.35f},{.002f,.087f,.040f},wood?edge*.6f:blued*.8f,.001f);
    }
    {
        auto& m=part(result,"Action",ARS_METAL).mesh;
        block(m,g.charge,{.014f,.014f,.054f},edge,.001f);
        block(m,{(g.charge.x-width)*.5f,g.charge.y,g.charge.z},{std::fabs(g.charge.x+width)+.006f,.010f,.019f},steel,.001f);
        block(m,{width+.002f,g.eject.y,g.eject.z},{.006f,.016f,.056f},steel,.001f);
    }
    {
        auto& m=part(result,"Sights",ARS_METAL).mesh;
        for(float z:{g.ironRearZ,g.barrelJoint+.045f}) {
            if(wood&&z!=g.ironRearZ)block(m,{0,.050f,z},{.018f,.048f,.018f},blued,.001f);
            block(m,{0,wood?.065f:g.opticRail.y+.006f,z},{.032f,.012f,.026f},blued,.001f);
            for(int side:{-1,1})block(m,{side*.012f,g.ironHeight-.014f,z},{.005f,.023f,.008f},steel,.0007f);
        }
        block(m,{0,g.ironHeight-.006f,g.barrelJoint+.045f},{.003f,.012f,.004f},edge,.0004f);
    }
    if(!wood) {
        auto& optic=part(result,"Optic",ARS_METAL);optic.local=T(g.opticRail);auto& m=optic.mesh;
        if(precision) {
            for(float z:{-.073f,.040f})block(m,{0,.014f,z},{.040f,.028f,.019f},graphite,.002f);
            ring(m,{0,.044f,-.105f},.030f,.025f,.018f,satin,24);
            ring(m,{0,.044f,.070f},.030f,.025f,.020f,satin,24);
            ring(m,{0,.044f,-.017f},.027f,.024f,.158f,satin,24);
            cyl(m,basisZ({0,.068f,-.014f},{0,1,0}),0,.018f,.012f,graphite,16,.001f,.24f);
            cyl(m,basisZ({.024f,.044f,-.014f},{1,0,0}),0,.017f,.012f,graphite,16,.001f,.24f);
        } else {
            const float depth=nomad?.075f:compact?.052f:.070f;
            block(m,{0,.010f,0},{.037f,.020f,depth},graphite,.003f);
            for(float z:{-depth*.48f,depth*.48f}) {
                for(int side:{-1,1})block(m,{side*.024f,.044f,z},{.008f,.048f,.009f},graphite,.002f);
                for(float y:{.020f,.068f})block(m,{0,y,z},{.050f,.008f,.009f},graphite,.002f);
            }
            for(int side:{-1,1})block(m,{side*.025f,.044f,0},{.007f,.049f,depth},graphite,.002f);
            block(m,{0,.068f,0},{.051f,.007f,depth},graphite,.002f);
            block(m,{.033f,.029f,0},{.012f,.017f,.022f},edge,.002f);
        }
    }
    if(number!=6&&lod==0) {
        auto& lens=part(result,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);
        lens.mesh.addDisc({0,.044f,precision?.079f:.030f},{0,0,1},{1,0,0},{0,1,0},precision?.0245f:.020f,32,Vec3(1),.05f);
    }
    return result;
}

ArsenalModel build(int number,int lod) {
    if(number>5)return buildAdditionalRifle(number,lod);
    const auto& g=definitions[number-1];ArsenalModel result;
    struct Detail {float previous=g_detail;~Detail(){g_detail=previous;}} scoped;
    g_detail=lod==0?1.f:lod==1?.52f:.23f;
    const bool heavy=number==3,light=number==2,bull=g.bullpup,sleek=number==5;
    const float width=heavy?.052f:light?.032f:bull?.044f:.039f;
    const float rear=g.stockJoint,front=bull?-.68f:-.645f,nose=g.barrelJoint+.02f;
    {
        auto& m=part(result,"Body_Main",bull?ARS_POLYMER:ARS_METAL).mesh;
        extrude(m,Mat4(),{Sec(rear,width*.85f,.032f,0,.023f,sleek?3.1f:4.6f),
            Sec(rear-.025f,width,heavy?.052f:.039f,0,.025f,sleek?3.1f:5.2f),
            Sec(front+.022f,width*.97f,heavy?.050f:.036f,0,.025f,sleek?3.1f:5.2f),
            Sec(front,width*.82f,.029f,0,.025f,4)},20,graphite,.24f);
        block(m,{0,-.026f,(rear+front)*.5f},{width*1.74f,bull?.094f:heavy?.083f:light?.059f:.073f,(rear-front)*.91f},bull?polymer:graphite,.004f);
        for(int side:{-1,1}) {
            block(m,{side*(width+.001f),.020f,bull?-.32f:-.48f},{.004f,.035f,bull?.17f:.13f},graphite*.77f,.002f);
            if(heavy)for(int k=0;k<3;k++)block(m,{side*(width+.006f),.020f,-.40f-k*.075f},{.008f,.065f,.013f},edge,.001f);
            if(lod==0)for(int k=0;k<3;k++)cyl(m,basisZ({side*(width-.0005f),.013f,-.38f-k*.09f},{float(side),0,0}),0,.0018f,.0036f,edge,12);
        }
        // Deliberate left/right asymmetry: selector relief and an opposite port cover.
        block(m,{-width-.002f,-.012f,g.primaryGrip.z},{.006f,.011f,.039f},edge,.001f,RX(.18f));
        block(m,{width+.0005f,.027f,bull?-.28f:-.48f},{.002f,.024f,.095f},recess,.001f);
        if(bull)block(m,{width+.0035f,-.015f,-.41f},{.002f,.014f,.037f},{.50f,.38f,.12f},.0005f);
    }
    {
        auto& m=part(result,"Handguard",bull?ARS_POLYMER:ARS_METAL).mesh;
        float back=front-(light?.018f:.004f),half=heavy?.051f:light?.030f:bull?.038f:.037f;
        float height=heavy?.044f:light?.028f:.033f;
        // Open side windows are gaps between structural strips/posts, rather than black decals.
        for(float y:{height,-height*.68f})block(m,{0,.018f+y,(back+nose)*.5f},{half*1.9f,.016f,back-nose},bull?polymer:graphite,.003f);
        int windows=heavy?4:light?5:sleek?8:6;
        for(int side:{-1,1})for(int i=0;i<=windows;i++) {
            float z=lerpf(nose+.01f,back-.01f,float(i)/windows);
            block(m,{side*half,.020f,z},{.010f,height*1.65f,heavy?.024f:light?.010f:.016f},bull?polymer:steel,.001f,
                  sleek||bull?RX(side*.47f):Mat4());
        }
        ring(m,{0,.018f,nose+.006f},heavy?.062f:half*1.19f,heavy?.043f:half*.88f,.016f,bull?polymer:steel,heavy?12:16);
        if(heavy)ring(m,{0,.018f,back-.012f},.062f,.043f,.026f,edge,12);
    }
    {
        auto& m=part(result,"Barrel_Outer",ARS_METAL).mesh;
        cyl(m,T(0,.018f,0),g.muzzle.z+.035f,front+.035f,heavy?.017f:.0115f,steel,24,.0006f,.24f);
        ring(m,{0,.018f,nose-.014f},heavy?.022f:.017f,heavy?.0171f:.0116f,.022f,edge,20);
    }
    {
        auto& m=part(result,"Muzzle_Device",ARS_METAL).mesh;
        float radius=heavy?.028f:bull?.020f:.019f;
        ring(m,g.muzzle+Vec3(0,0,.022f),radius,.006f,.044f,graphite,heavy?12:light?24:16);
        // The crown and recessed inner sleeve leave an open dark bore.
        ring(m,g.muzzle+Vec3(0,0,.004f),radius*.98f,.006f,.004f,edge,24);
        ring(m,g.muzzle+Vec3(0,0,.034f),.0061f,.0059f,.024f,recess,18);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<2;i++)block(m,g.muzzle+Vec3(side*(radius+.0005f),0,.013f+i*.016f),{.001f,.014f,.005f},recess,.0002f);
    }
    {
        auto& m=part(result,"Top_Rail",ARS_METAL).mesh;
        float y=g.opticRail.y,railRear=bull?-.20f:-.34f,railFront=nose+.025f;
        block(m,{0,(y+.04f)*.5f,(railRear+railFront)*.5f},{heavy?.052f:.043f,y-.04f,railRear-railFront},steel,.001f);
        if(lod<2) {
            int teeth=lod==0?int((railRear-railFront)/.024f):int((railRear-railFront)/.048f);
            for(int i=0;i<teeth;i++)block(m,{0,y+.001f,lerpf(railFront+.008f,railRear-.008f,float(i)/std::max(1,teeth-1))},{heavy?.053f:.044f,.006f,lod==0?.009f:.013f},edge,.0006f);
        }
    }
    {
        auto& m=part(result,"Stock",ARS_POLYMER).mesh;
        float butt=bull?-.085f:heavy?.015f:-.025f;
        if(bull)block(m,{0,.010f,-.15f},{.083f,.122f,.13f},polymer,.009f);
        else if(g.skeleton) {
            // Morrow's open skeleton and Sable's spine/two supports remain open at every LOD.
            if(sleek)cyl(m,T(0,.025f,0),rear-.015f,butt-.005f,.018f,steel,20,.001f,.25f);
            for(int side:{-1,1}) {
                strut(m,{side*.026f,.024f,rear-.015f},{side*.026f,.025f,butt-.005f},light?.009f:.007f,polymer);
                strut(m,{side*.026f,-.025f,rear-.015f},{side*.026f,-.066f,butt-.005f},.009f,polymer);
            }
            block(m,{0,.041f,(rear+butt)*.5f},{.047f,.024f,.12f},polymer,.005f);
        } else {
            cyl(m,T(0,.025f,0),rear-.015f,butt-.06f,.020f,steel,20,.001f,.25f);
            extrude(m,Mat4(),{Sec(butt,.031f,heavy?.076f:.064f,0,-.013f,4),
                Sec(butt-.095f,.035f,.055f,0,.005f,4),Sec(rear+.06f,.024f,.025f,0,.021f,4)},18,polymer,.28f);
            block(m,{0,.061f,butt-.105f},{.059f,.018f,.15f},polymer*.9f,.005f);
        }
        auto& pad=part(result,"Stock_Pad",ARS_RUBBER).mesh;
        if(sleek)extrude(pad,T(0,0,butt)*RX(PI*.5f),{Sec(-.055f,.038f,.012f,0,.012f,3.5f),
            Sec(.025f,.041f,.013f,0,-.005f,3.5f),Sec(.110f,.035f,.012f,0,.014f,3.5f)},18,rubber,.24f);
        else block(pad,{0,-.025f,butt},{heavy?.086f:light?.064f:.074f,bull?.145f:heavy?.17f:light?.12f:.145f,.022f},rubber,.006f);
        if(lod==0)for(int i=0;i<6;i++)block(pad,{0,-.078f+i*.020f,butt+.0115f},{.064f,.005f,.002f},rubber*.7f,.0005f);
    }
    {
        auto& m=part(result,"Grip",ARS_POLYMER).mesh;
        Mat4 transform=T(g.primaryGrip)*RX(-.22f);
        pillow(m,transform,{heavy?.054f:light?.041f:.046f,.145f,heavy?.070f:.061f},polymer,.005f,4.2f,18);
        if(light)block(m,g.primaryGrip+Vec3(0,-.068f,.017f),{.049f,.010f,.068f},polymer,.002f,RX(-.22f));
        if(lod==0)for(int side:{-1,1})for(int i=0;i<6;i++) {
            Vec3 p=transform.transformPoint({side*(heavy?.027f:light?.021f:.023f),-.048f+i*.017f,0});
            block(m,p,{.0016f,.003f,.047f},polymer*.6f,.0004f,RX(sleek?.7f:-.22f));
        }
    }
    {
        auto& m=part(result,"Trigger_Group",ARS_METAL).mesh;
        float z=g.primaryGrip.z;
        for(int side:{-1,1})tube(m,{{side*.014f,-.035f,z-.012f},{side*.014f,-.067f,z-.068f},
            {side*.014f,-.085f,z-.058f},{side*.014f,-.085f,z+.009f},{side*.014f,-.045f,z+.026f}},
            {.003f,.003f,.003f,.003f,.003f},steel,10);
        block(m,{0,-.084f,z-.018f},{.029f,.006f,.072f},steel,.001f);
        const Vec3 trigger=g.primaryGrip+Vec3(0,.04f,-.06f);
        tube(m,{trigger+Vec3(0,.040f,0),trigger+Vec3(0,.014f,-.006f),trigger+Vec3(0,-.002f,.004f)},
            {.003f,.003f,.002f},edge,10);
    }
    {
        auto& magazine=part(result,"Magazine",ARS_METAL);magazine.local=T(g.magazineSeat);auto& m=magazine.mesh;
        float curve=sleek?.063f:bull?.008f:light?.023f:heavy?.044f:.039f;
        float length=heavy?.194f:light?.155f:.178f,halfWidth=heavy?.026f:.022f;
        extrude(m,RX(PI*.5f),{Sec(-.105f,halfWidth*.91f,.037f,0,0,4),Sec(-.018f,halfWidth,.039f,0,0,4),
            Sec(length*.48f,halfWidth,.040f,0,-curve*.30f,4),Sec(length,halfWidth*1.08f,.042f,0,-curve,4)},20,steel,.22f);
        block(m,{0,-length-.005f,-curve},{halfWidth*2.4f,.014f,.092f},graphite,.002f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<(heavy?5:2);i++)
            block(m,{side*(halfWidth+.0006f),-.033f-i*.027f,-.002f-curve*.5f},{.002f,.010f,.060f},edge*.75f,.0005f);
    }
    {
        auto& m=part(result,"Action",ARS_METAL).mesh;
        block(m,g.charge,{.014f,.014f,.055f},edge,.001f);
        block(m,{(g.charge.x-width)*.5f,g.charge.y,g.charge.z},{std::fabs(g.charge.x+width)+.006f,.010f,.020f},steel,.001f);
        block(m,{width+.002f,g.eject.y,g.eject.z},{.006f,.016f,.057f},steel,.001f);
    }
    {
        auto& m=part(result,"Sights",ARS_METAL).mesh;
        // Backup folding sights make the base complete with an optional optic removed.
        for(float z:{g.ironRearZ,nose+.04f}) {
            block(m,{0,g.opticRail.y+.006f,z},{.035f,.012f,.027f},graphite,.001f);
            for(int side:{-1,1})block(m,{side*.012f,g.opticRail.y+.016f,z},{.005f,.020f,.009f},steel,.0007f);
        }
        block(m,{0,g.ironHeight-.006f,nose+.04f},{.003f,.012f,.004f},edge,.0004f);
    }
    if(number!=2) {
        auto& optic=part(result,"Optic",ARS_METAL);optic.local=T(g.opticRail);buildRailOpticModel(optic.mesh,false,lod);
        if(lod==0){auto& lens=part(result,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);lens.mesh.addDisc({0,.044f,.030f},{0,0,1},{1,0,0},{0,1,0},.020f,32,Vec3(1),.05f);}
    }
    return result;
}
}
const ArsenalGeometry& arsenalRifleGeometry(int number) {
    if(number<1||number>10)throw std::out_of_range("Unbuilt arsenal rifle");return definitions[number-1];
}
// New shapes of the carried rifles (models_light_guns.cpp).
ArsenalModel buildLightRifle(int number,int lod);
const ArsenalModel& arsenalRifleModel(int number,int lod) {
    if(number<1||number>10||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal rifle/LOD");
    static std::array<std::array<ArsenalModel,3>,10> cache;static bool ready[10][3]={};
    if(!ready[number-1][lod]){const bool reshaped=(number>=2&&number<=4)||number==6||number==8||number==9;
        cache[number-1][lod]=reshaped?buildLightRifle(number,lod):build(number,lod);ready[number-1][lod]=true;}
    return cache[number-1][lod];
}
// The authored colours are multiplied by dark finish textures, which left these guns
// near-black. Lift only the dark tones; wood, brass and bright edges stay as authored.
static Vec3 liftedArsenalColor(Vec3 c) {
    const float light=c.x*.30f+c.y*.59f+c.z*.11f,t=clampf((light-.18f)/.27f,0.f,1.f);
    return c*(1.f+1.3f*(1.f-t*t*(3.f-2.f*t)));
}
void appendArsenalPart(MeshBuilder& output,const ArsenalPart& part,bool applyLocal) {
    const unsigned base=unsigned(output.vertices.size());
    for(auto vertex:part.mesh.vertices) {
        if(applyLocal){vertex.pos=part.local.transformPoint(vertex.pos);vertex.normal=normalize(part.local.transformDir(vertex.normal));}
        if(part.material!=ARS_GLASS)vertex.color=liftedArsenalColor(vertex.color);
        output.vertices.push_back(vertex);
    }
    for(auto index:part.mesh.indices)output.indices.push_back(base+index);
}
