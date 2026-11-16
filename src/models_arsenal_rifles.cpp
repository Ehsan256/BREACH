#include "arsenal_model.h"
#include "models_prims.h"
#include "models.h"
#include <stdexcept>

using namespace mp;
namespace {
const Vec3 steel(.20f,.225f,.24f),edge(.31f,.335f,.35f),graphite(.12f,.145f,.16f),
    polymer(.105f,.115f,.12f),rubber(.035f,.039f,.04f),recess(.019f,.022f,.025f);
const ArsenalRifleGeometry definitions[]={
    {"AR-01",{0,-.115f,-.505f},{0,-.017f,-.83f},{0,-.15f,-.605f},{0,.018f,-1.18f},{0,.075f,-.45f},{-.048f,.035f,-.48f},{.045f,.025f,-.48f},.103f,-.39f,.97f,-.34f,-1.04f,false,false},
    {"AR-02",{0,-.112f,-.505f},{0,-.012f,-.83f},{0,-.15f,-.60f},{0,.018f,-1.22f},{0,.067f,-.45f},{-.041f,.030f,-.48f},{.040f,.025f,-.47f},.085f,-.35f,.83f,-.34f,-1.01f,true,false},
    {"AR-03",{0,-.12f,-.505f},{0,-.023f,-.81f},{0,-.158f,-.605f},{0,.018f,-1.15f},{0,.085f,-.45f},{-.056f,.040f,-.47f},{.055f,.030f,-.47f},.113f,-.39f,1.19f,-.31f,-1.00f,false,false},
    {"AR-04",{0,-.115f,-.57f},{0,-.017f,-.79f},{0,-.155f,-.30f},{0,.018f,-1.03f},{0,.09f,-.40f},{-.046f,.040f,-.60f},{.045f,.035f,-.28f},.118f,-.34f,.96f,-.15f,-.93f,false,true},
    {"AR-05",{0,-.112f,-.505f},{0,-.015f,-.87f},{0,-.152f,-.61f},{0,.018f,-1.20f},{0,.073f,-.45f},{-.045f,.031f,-.49f},{.044f,.027f,-.48f},.101f,-.39f,.91f,-.34f,-1.08f,true,false}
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
ArsenalModel build(int number,int lod) {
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
    }
    return result;
}
}
const ArsenalRifleGeometry& arsenalRifleGeometry(int number) {
    if(number<1||number>5)throw std::out_of_range("Unbuilt arsenal rifle");return definitions[number-1];
}
const ArsenalModel& arsenalRifleModel(int number,int lod) {
    if(number<1||number>5||lod<0||lod>2)throw std::out_of_range("Unbuilt arsenal rifle/LOD");
    static std::array<std::array<ArsenalModel,3>,5> cache;static bool ready[5][3]={};
    if(!ready[number-1][lod]){cache[number-1][lod]=build(number,lod);ready[number-1][lod]=true;}
    return cache[number-1][lod];
}
void appendArsenalPart(MeshBuilder& output,const ArsenalPart& part,bool applyLocal) {
    const unsigned base=unsigned(output.vertices.size());
    for(auto vertex:part.mesh.vertices) {
        if(applyLocal){vertex.pos=part.local.transformPoint(vertex.pos);vertex.normal=normalize(part.local.transformDir(vertex.normal));}
        output.vertices.push_back(vertex);
    }
    for(auto index:part.mesh.indices)output.indices.push_back(base+index);
}
