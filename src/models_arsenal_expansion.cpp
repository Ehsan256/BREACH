#include "arsenal_art.h"
#include "weapon_roster.h"
#include <stdexcept>

using namespace arsenal_art;
namespace {
enum Shape { FORGED, STAMPED, BULLPUP, TUBULAR, OPEN_FRAME };
enum Stock { TELESCOPIC, WALNUT, FOLDER, INTEGRAL, WIRE, PRECISION };
enum Feed { CURVED, STRAIGHT, DRUM, TWIN_DRUM, TOP, SHELL, ROUND, BELT };
struct Design {
    const char* code;
    Shape receiver;Stock stock;Feed feed;
    float length,primary,support,seat,width,mass,magLength;
    Vec3 finish;
};
// Each entry defines its own silhouette and measured mechanical contacts.
// Coordinates remain in metres; no reshaping of an existing weapon mesh.
const Design designs[]={
    {"AR-11",FORGED,TELESCOPIC,CURVED,.94f,-.40f,-.67f,-.54f,.034f,1.00f,.17f,{.19f,.24f,.21f}},
    {"BR-12",STAMPED,WALNUT,STRAIGHT,1.14f,-.43f,-.79f,-.59f,.038f,1.35f,.16f,{.36f,.23f,.12f}},
    {"BP-13",BULLPUP,INTEGRAL,CURVED,.88f,-.48f,-.70f,-.24f,.048f,1.12f,.18f,{.13f,.17f,.19f}},
    {"CAR-14",OPEN_FRAME,FOLDER,CURVED,.80f,-.36f,-.57f,-.49f,.032f,.88f,.14f,{.32f,.28f,.20f}},
    {"AR-15",FORGED,PRECISION,STRAIGHT,1.08f,-.44f,-.76f,-.59f,.037f,1.25f,.145f,{.17f,.19f,.23f}},
    {"SM-09",TUBULAR,WIRE,STRAIGHT,.62f,-.27f,-.45f,-.36f,.026f,.68f,.21f,{.19f,.23f,.25f}},
    {"SM-10",FORGED,FOLDER,CURVED,.73f,-.31f,-.52f,-.43f,.040f,.82f,.16f,{.22f,.20f,.18f}},
    {"PDW-11",BULLPUP,INTEGRAL,TOP,.70f,-.36f,-.53f,-.34f,.044f,.88f,.26f,{.25f,.30f,.22f}},
    {"SM-12",TUBULAR,WIRE,TWIN_DRUM,.81f,-.33f,-.59f,-.45f,.035f,1.08f,.15f,{.15f,.18f,.22f}},
    {"SG-07",FORGED,TELESCOPIC,SHELL,1.03f,-.40f,-.71f,-.52f,.041f,1.24f,.055f,{.25f,.28f,.24f}},
    {"SG-08",BULLPUP,INTEGRAL,DRUM,.88f,-.43f,-.68f,-.24f,.052f,1.44f,.16f,{.26f,.23f,.20f}},
    {"SG-09",STAMPED,WALNUT,SHELL,.79f,-.34f,-.55f,-.44f,.041f,1.08f,.055f,{.40f,.24f,.11f}},
    {"DMR-07",FORGED,PRECISION,STRAIGHT,1.22f,-.44f,-.81f,-.59f,.037f,1.38f,.12f,{.22f,.26f,.22f}},
    {"SR-08",OPEN_FRAME,PRECISION,STRAIGHT,1.35f,-.43f,-.83f,-.57f,.037f,1.60f,.085f,{.64f,.66f,.63f}},
    {"SR-09",BULLPUP,INTEGRAL,STRAIGHT,1.06f,-.52f,-.80f,-.24f,.046f,1.48f,.10f,{.11f,.15f,.17f}},
    {"LM-07",STAMPED,TELESCOPIC,BELT,1.18f,-.44f,-.81f,-.58f,.055f,1.85f,.18f,{.27f,.30f,.23f}},
    {"LM-08",OPEN_FRAME,FOLDER,BELT,1.14f,-.43f,-.79f,-.60f,.062f,2.00f,.21f,{.17f,.20f,.22f}},
    {"LM-09",TUBULAR,WALNUT,TOP,1.28f,-.43f,-.82f,-.58f,.047f,1.70f,.20f,{.35f,.23f,.13f}},
    {"SP-05",TUBULAR,INTEGRAL,ROUND,1.30f,-.46f,-.91f,-1.17f,.076f,2.12f,.23f,{.26f,.30f,.17f}},
    {"SP-06",FORGED,FOLDER,ROUND,.86f,-.36f,-.60f,-.74f,.061f,1.45f,.10f,{.31f,.26f,.17f}}
};
const Vec3 steel(.20f,.23f,.26f),edge(.36f,.39f,.41f),dark(.055f,.065f,.075f),rubber(.035f,.04f,.045f),recess(.013f,.017f,.021f);

ArsenalGeometry geometry(int n){
    const auto& d=designs[n-1];const bool scope=n>=13&&n<=15,launcher=n>=19;
    const float rail=d.feed==TOP?.18f:launcher?.18f:.085f;
    ArsenalGeometry g{d.code,{0,-.107f,d.primary},{0,-.020f,d.support},
        {0,d.feed==TOP?.123f:d.feed==ROUND?.030f:d.feed==SHELL?-.070f:-.130f,d.seat},{0,.030f,-d.length},
        {0,rail,d.primary+.015f},{-.045f,.040f,d.primary-.015f},{d.width+.003f,.036f,d.primary-.06f},
        rail+.028f,d.primary+.065f,d.mass,d.receiver==BULLPUP?-.105f:d.primary+.14f,-d.length+(launcher?.22f:.18f),
        d.stock==WIRE||d.receiver==OPEN_FRAME,d.receiver==BULLPUP};
    g.opticAxisHeight=scope?.065f:.044f;g.opticRearOffset=scope?.080f:.032f;
    if(n==14||n==15)g.charge={d.width+.029f,.036f,d.primary-.01f};
    if(n==17)g.supportGrip.y=-.12f;
    if(launcher){g.primaryGrip.y=-.16f;g.supportGrip.y=-.12f;g.charge.x=-d.width-.018f;g.charge.y=.07f;}
    return g;
}

void magazine(ArsenalModel& out,const Design& d,const ArsenalGeometry& g,int lod){
    auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
    if(d.feed==ROUND||d.feed==SHELL){
        const float r=d.feed==SHELL?.010f:d.width*.63f;
        cyl(m,Mat4(),-.035f,d.magLength,r,{.32f,.28f,.14f},24,.001f);
        arRing(m,{0,0,d.magLength},r*1.09f,r*.65f,.008f,edge,20);
        return;
    }
    if(d.feed==DRUM||d.feed==TWIN_DRUM){
        const float r=d.feed==DRUM?.083f:.062f;
        arBlock(m,{0,-.025f,0},{.039f,.16f,.063f},steel,.004f);
        for(int side:{-1,1}){if(d.feed==DRUM&&side>0)continue;
            const float x=d.feed==DRUM?0:side*.055f;
            cyl(m,T(x,-.095f,0),-.043f,.043f,r,steel,32,.002f);
            arRing(m,{x,-.095f,.044f},r*.88f,r*.77f,.006f,edge,28);
            if(lod<2)for(int i=0;i<10;i++){float a=i*2*PI/10;arStrut(m,{x+std::sin(a)*r*.45f,-.095f+std::cos(a)*r*.45f,.049f},{x+std::sin(a)*r*.74f,-.095f+std::cos(a)*r*.74f,.049f},.002f,dark);}
        }
    }else if(d.feed==BELT){
        arBlock(m,{0,-.04f,0},{d.width*2.3f,d.magLength,.18f},d.finish,.008f);
        arBlock(m,{0,.055f,0},{d.width*2.5f,.025f,.19f},steel,.003f);
        if(lod<2)for(int i=0;i<7;i++){
            const Vec3 a(-.075f+i*.018f,.075f,.005f);
            cyl(m,T(a),-.035f,.035f,.006f,{.40f,.32f,.13f},12);
            arBlock(m,a+Vec3(0,0,.015f),{.019f,.005f,.008f},steel,.001f);
        }
    }else if(d.feed==TOP){
        const bool horizontal=d.code==std::string("PDW-11");
        if(horizontal){
            arBlock(m,{0,.017f,-.055f},{.074f,.045f,d.magLength},d.finish*.75f,.006f);
            if(lod==0)for(int i=0;i<9;i++)arBlock(m,{-.038f,.019f,-.16f+i*.023f},{.002f,.022f,.009f},edge*.65f,.0005f);
        }else{
            extrude(m,RX(-PI*.5f),{Sec(-.045f,.023f,.039f,0,0,4),Sec(d.magLength*.65f,.025f,.040f,0,-.022f,4),Sec(d.magLength,.025f,.042f,0,-.042f,4)},20,steel,.22f);
            arBlock(m,{0,d.magLength,-.042f},{.059f,.016f,.091f},dark,.003f);
        }
        if(!horizontal){
            // A canted top feed leaves the optic axis clear. Bake the cant
            // into the mesh so the shared reload pivot stays at the feed lip.
            const Mat4 cant=RZ(-.72f);
            for(auto& v:m.vertices){v.pos=cant.transformPoint(v.pos);v.normal=normalize(cant.transformDir(v.normal));}
        }
    }else{
        const float curve=d.feed==CURVED?.045f:0,hw=d.width*.65f;
        extrude(m,RX(PI*.5f),{Sec(-.075f,hw,.035f,0,0,4),Sec(0,hw,.036f,0,0,4),Sec(d.magLength*.60f,hw,.035f,0,-curve*.25f,4),Sec(d.magLength,hw,.034f,0,-curve,4)},20,steel,.22f);
        arBlock(m,{0,-d.magLength,-curve},{hw*2.4f,.014f,.083f},dark,.003f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)arBlock(m,{side*(hw+.001f),-.06f-i*.034f,-.008f},{.002f,.008f,.052f},edge*.6f,.001f);
    }
}

ArsenalModel build(int n,int lod){
    DetailScope detail(lod);ArsenalModel out;out.parts.reserve(20);
    const auto& d=designs[n-1];const auto g=geometry(n);
    const bool pump=d.feed==SHELL,scope=n>=13&&n<=15,launcher=n>=19,lmg=n>=16&&n<=18;
    const float rear=g.stockJoint,front=d.primary-(launcher?.22f:.19f),nose=g.barrelJoint,w=d.width;
    {
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        if(d.receiver==TUBULAR||launcher)cyl(m,T(0,.03f,0),front,rear,w,steel,32,.002f);
        else if(d.receiver==STAMPED){arBlock(m,{0,.025f,(rear+front)*.5f},{w*2,.095f,rear-front},steel,.006f);arBlock(m,{0,.073f,(rear+front)*.5f},{w*1.65f,.016f,rear-front-.018f},edge*.7f,.003f);}
        else extrude(m,Mat4(),{Sec(rear,w*.8f,.041f,0,.025f,4),Sec(rear-.045f,w,.053f,0,.025f,4),Sec(front+.04f,w,.046f,0,.025f,4),Sec(front,w*.8f,.035f,0,.025f,4)},16,steel,.24f);
        arBlock(m,{0,-.033f,d.primary-.020f},{w*1.6f,.095f,.18f},d.finish*.7f,.005f);
        if(d.feed!=ROUND&&d.feed!=SHELL&&d.feed!=TOP)arBlock(m,{0,-.068f,d.seat},{w*1.8f,.100f,.095f},steel,.005f);
        if(d.receiver==BULLPUP)arBlock(m,{0,-.005f,-.22f},{w*2,.16f,.25f},d.finish,.009f);
        if(d.feed==TOP)arBlock(m,{0,.104f,d.seat},{.065f,.055f,.085f},steel,.004f);
        arBlock(m,{w+.001f,.036f,g.eject.z},{.003f,.024f,.074f},recess,.001f);
        arBlock(m,{-w-.002f,-.012f,d.primary+.035f},{.006f,.009f,.029f},edge,.002f,RX(-.3f));
        if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)cyl(m,basisZ({side*w,.024f,lerpf(rear-.025f,front+.025f,i*.5f)},{float(side),0,0}),0,.002f,.0035f,edge,12);
    }
    {
        auto& m=arPart(out,"Handguard",ARS_POLYMER).mesh;
        const float half=launcher?w*.78f:w*.97f,centre=(front+nose)*.5f;
        if(pump){cyl(m,T(0,.008f,0),nose,front,.019f,steel,24);}
        else if(d.receiver==OPEN_FRAME){
            for(int side:{-1,1})for(float y:{-.014f,.074f})arStrut(m,{side*half,y,front+.015f},{side*half*.8f,y,nose},.009f,steel);
            for(float z:{nose,centre,front})arRing(m,{0,.030f,z},half*1.5f,half*.9f,.015f,steel,8);
        }else{
            extrude(m,Mat4(),{Sec(front+.014f,half,.048f,0,.027f,3.8f),Sec(centre,half*.98f,.045f,0,.027f,3.8f),Sec(nose,half*.78f,.037f,0,.027f,3.8f)},20,d.finish,.25f);
            if(lod<2)for(int side:{-1,1})for(int i=0;i<5;i++)arBlock(m,{side*half,.025f,lerpf(front-.025f,nose+.025f,i/4.f)},{.002f,.012f,.025f},recess,.002f);
        }
        auto& barrel=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
        const float radius=launcher?w*.7f:pump?.018f:scope?.017f:lmg?.017f:.011f;
        // A hollow bore: the muzzle is open from every LOD, including launchers.
        arRing(barrel,{0,.030f,(front+g.muzzle.z)*.5f+.018f},radius,launcher?radius*.82f:radius*.48f,front-g.muzzle.z-.036f,steel,32);
        if(pump)cyl(barrel,T(0,-.018f,0),nose+.015f,front+.045f,.014f,steel,24);
        auto& muzzle=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
        const float outer=launcher?radius*1.18f:n==1?.035f:scope?.027f:radius*1.65f;
        const float depth=n==1?.14f:launcher?.035f:.045f;
        arRing(muzzle,g.muzzle+Vec3(0,0,depth*.5f),outer,launcher?radius*.82f:radius*.48f,depth,dark,32);
        arRing(muzzle,g.muzzle+Vec3(0,0,.004f),outer,launcher?radius*.82f:radius*.48f,.008f,edge,32);
        if(lod<2&&n!=1)for(int side:{-1,1})arBlock(muzzle,{side*outer,.030f,g.muzzle.z+.024f},{.002f,.010f,.014f},recess,.001f);
    }
    {
        auto& m=arPart(out,"Stock",ARS_POLYMER).mesh;const float butt=-.025f;
        if(d.stock==WALNUT||d.stock==INTEGRAL){extrude(m,Mat4(),{Sec(butt,.039f,.075f,0,-.015f,3.5f),Sec(-.11f,.035f,.054f,0,.006f,3.5f),Sec(rear-.02f,.026f,.029f,0,.025f,3.5f)},20,d.finish,.27f);}
        else if(d.stock==WIRE||d.stock==FOLDER){
            for(int side:{-1,1})arStrut(m,{side*.026f,.030f,rear-.015f},{side*.026f,.015f,butt},d.stock==WIRE?.006f:.011f,steel);
            arStrut(m,{-.026f,.030f,rear-.015f},{-.026f,-.062f,butt},.008f,d.finish);
            if(d.stock==FOLDER)cyl(m,basisZ({-.04f,.02f,rear},{1,0,0}),0,.08f,.022f,edge,24);
        }else{
            cyl(m,T(0,.027f,0),rear-.018f,-.065f,.021f,steel,24);
            arBlock(m,{0,.005f,-.095f},{.068f,.079f,.14f},d.finish,.007f);
            arStrut(m,{0,-.046f,-.19f},{0,-.065f,butt},.014f,d.finish);
            if(d.stock==PRECISION){arBlock(m,{0,.067f,-.12f},{.062f,.027f,.15f},d.finish,.006f);for(int side:{-1,1})cyl(m,basisZ({side*.038f,.024f,-.115f},{float(side),0,0}),0,.008f,.012f,edge,20);}
        }
        auto& pad=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;
        arBlock(pad,{0,-.023f,butt},{.077f,.155f,.021f},rubber,.006f);
        if(lod==0)for(int i=0;i<6;i++)arBlock(pad,{0,-.078f+i*.022f,butt+.012f},{.058f,.004f,.002f},rubber*.65f,.0005f);
        auto& grip=arPart(out,"Grip",ARS_POLYMER).mesh;
        const float angle=d.stock==WALNUT?-.30f:n==7?-.10f:-.20f;
        const Mat4 basis=T(g.primaryGrip)*RX(angle);
        pillow(grip,basis,{launcher?.062f:.049f,launcher?.165f:.145f,.066f},d.finish,.006f,3.7f,20);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<6;i++)arBlock(grip,basis.transformPoint({side*(launcher?.032f:.025f),-.052f+i*.019f,0}),{.002f,.003f,.046f},d.finish*.65f,.0005f);
        auto& trigger=arPart(out,"Trigger_Group",ARS_METAL).mesh;
        const float y=g.primaryGrip.y+.055f,z=d.primary;
        tube(trigger,{{-.016f,y+.022f,z+.021f},{-.016f,y-.038f,z+.015f},{-.016f,y-.046f,z-.068f},{-.016f,y+.025f,z-.086f}}, {.004f,.004f,.004f,.004f},steel,12);
        tube(trigger,{{.016f,y+.022f,z+.021f},{.016f,y-.038f,z+.015f},{.016f,y-.046f,z-.068f},{.016f,y+.025f,z-.086f}}, {.004f,.004f,.004f,.004f},steel,12);
        arBlock(trigger,{0,y-.043f,z-.027f},{.036f,.009f,.087f},steel,.002f);
        arStrut(trigger,{0,y+.025f,z-.055f},{0,y-.019f,z-.065f},.004f,edge);
    }
    magazine(out,d,g,lod);
    // SM-12 and SG-08: two-tone furniture, ribs and a vented top so neither reads as one black slab.
    if(n==9||n==11){
        auto& m=arPart(out,"Body_Panels",ARS_METAL).mesh;
        const Vec3 tone=n==11?Vec3(.27f,.215f,.13f):Vec3(.17f,.20f,.23f),light(.25f,.27f,.30f);
        for(int side:{-1,1}){
            arBlock(m,{side*(w+.002f),.044f,(rear+front)*.5f},{.004f,.030f,(rear-front)*.86f},tone,.002f);
            arBlock(m,{side*(w+.001f),.010f,(rear+front)*.5f},{.004f,.008f,(rear-front)*.92f},light,.001f);
            if(lod<2)for(int i=0;i<6;i++)arBlock(m,{side*(w+.0045f),.044f,lerpf(front+.035f,rear-.035f,i/5.f)},{.002f,.020f,.012f},recess,.001f);
            arBlock(m,{side*(w*.62f),.076f,(rear+front)*.5f},{.006f,.006f,(rear-front)*.80f},light,.001f);
            if(n==11&&lod<2)for(int i=0;i<4;i++)arBlock(m,{side*(w+.001f),-.012f-i*.017f,-.17f},{.005f,.008f,.11f},tone*.8f,.001f);
        }
        arBlock(m,{0,.079f,front+.055f},{w*.9f,.008f,.055f},tone,.002f);
        arRing(m,{0,.030f,nose},w*.92f,w*.45f,.022f,light,16);
    }
    {
        auto& m=arPart(out,"Action",pump?ARS_POLYMER:ARS_METAL).mesh;
        if(pump){
            pillow(m,T(g.supportGrip+Vec3(0,.018f,0)),{.074f,.065f,n==12?.13f:.19f},d.finish,.007f,3.3f,24);
            if(lod<2)for(int i=0;i<7;i++)arRing(m,{0,-.002f,g.supportGrip.z-.075f+i*.025f},.039f,.032f,.008f,d.finish*.75f,16);
        }else{
            cyl(m,T(0,.036f,0),g.charge.z-.055f,g.charge.z+.060f,.019f,edge,24);
            arStrut(m,{0,.036f,g.charge.z},g.charge,.006f,edge);
            arBlock(m,g.charge,{.028f,.022f,.035f},dark,.005f);
        }
        auto& rail=arPart(out,"Top_Rail",ARS_METAL).mesh;
        const float a=g.ironRearZ,b=(d.feed==TOP?g.opticRail.z-.10f:front-.06f);
        arBlock(rail,{0,(g.opticRail.y+.060f)*.5f,(a+b)*.5f},{.035f,g.opticRail.y-.060f,a-b},steel,.002f);
        if(lod<2)for(int i=0;i<(lod==0?12:6);i++)arBlock(rail,{0,g.opticRail.y+.001f,lerpf(a-.007f,b+.007f,float(i)/(lod==0?11:5))},{.044f,.006f,.008f},edge,.001f);
        auto& sights=arPart(out,"Sights",ARS_METAL).mesh;
        for(int side:{-1,1})arBlock(sights,{side*.014f,g.ironHeight-.010f,g.ironRearZ},{.007f,.027f,.021f},dark,.002f);
        arBlock(sights,{0,g.opticRail.y+.004f,g.ironRearZ},{.039f,.009f,.027f},steel,.002f);
        const float frontSight=nose+.025f;
        arBlock(sights,{0,(g.ironHeight+.050f)*.5f,frontSight},{.016f,g.ironHeight-.050f,.018f},steel,.002f);
        arBlock(sights,{0,g.ironHeight-.003f,frontSight},{.003f,.007f,.005f},edge,.0005f);
    }
    if(!pump){
        auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;
        if(scope){
            for(float z:{-.09f,.02f}){arBlock(m,{0,.023f,z},{.043f,.046f,.025f},steel,.003f);arRing(m,{0,g.opticAxisHeight,z},.026f,.019f,.024f,edge,32);}
            arRing(m,{0,g.opticAxisHeight,-.07f},.023f,.0185f,.27f,dark,40);
            arRing(m,{0,g.opticAxisHeight,-.205f},.037f,.031f,.065f,dark,40);
            arRing(m,{0,g.opticAxisHeight,.065f},.030f,.024f,.030f,edge,32);
            cyl(m,basisZ({0,.090f,-.065f},{0,1,0}),0,.028f,.016f,steel,24);
            cyl(m,basisZ({.022f,g.opticAxisHeight,-.065f},{1,0,0}),0,.025f,.014f,steel,24);
        }else{
            arBlock(m,{0,.009f,0},{.041f,.018f,.077f},steel,.003f);
            for(int side:{-1,1})arBlock(m,{side*.027f,.046f,0},{.009f,.052f,.064f},dark,.003f);
            for(float y:{.022f,.072f})arBlock(m,{0,y,0},{.063f,.009f,.064f},steel,.002f);
        }
        if(lod==0){auto& lens=arPart(out,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);lens.mesh.addDisc({0,g.opticAxisHeight,g.opticRearOffset},{0,0,1},{1,0,0},{0,1,0},scope?.023f:.020f,32,Vec3(1),.05f);}
    }
    if(lmg||n==14){
        auto& legs=arPart(out,"Support_Legs",ARS_METAL).mesh;
        for(int side:{-1,1}){arStrut(legs,{side*.028f,-.015f,nose},{side*.039f,-.048f,nose+.24f},.007f,steel);arBlock(legs,{side*.039f,-.048f,nose+.24f},{.023f,.019f,.045f},rubber,.003f);}
    }
    if(n==17||launcher){
        auto& fore=arPart(out,"Foregrip",ARS_POLYMER).mesh;
        arBlock(fore,{0,-.045f,g.supportGrip.z},{.065f,.12f,.082f},d.finish,.005f);
        pillow(fore,T(g.supportGrip),{.046f,.14f,.058f},rubber,.005f,3.5f,20);
    }
    // The finish lift turns these two pale; tone them down to gunmetal.
    if(n==9||n==11)for(auto& part:out.parts)if(part.material!=ARS_GLASS)for(auto& v:part.mesh.vertices)v.color=v.color*.62f;
    return out;
}
}

const ArsenalGeometry& arsenalExpansionGeometry(int n){
    if(n<1||n>20)throw std::out_of_range("Unknown Evolution expansion geometry");
    static const auto data=[](){std::array<ArsenalGeometry,20> out;for(int i=0;i<20;i++)out[i]=geometry(i+1);return out;}();return data[n-1];
}
const ArsenalModel& arsenalExpansionModel(int n,int lod){
    if(n<1||n>20||lod<0||lod>2)throw std::out_of_range("Unknown Evolution expansion model/LOD");
    static std::array<std::array<ArsenalModel,3>,20> cache;static bool ready[20][3]={};
    if(!ready[n-1][lod]){cache[n-1][lod]=build(n,lod);ready[n-1][lod]=true;}return cache[n-1][lod];
}
