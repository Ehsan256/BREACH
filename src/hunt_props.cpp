#include "hunt_props.h"
#include "hunt_world.h"
#include <algorithm>
#include <cmath>

namespace {
void buildExtraPropGeometry(MeshBuilder* b){
    const Vec3 iron(.17f,.19f,.20f),dark(.045f,.05f,.052f),steel(.36f,.39f,.40f),
        wood(.34f,.23f,.13f),edge(.23f,.145f,.075f),olive(.23f,.265f,.17f),
        red(.43f,.09f,.055f),paper(.47f,.36f,.23f),cream(.54f,.52f,.43f);
    auto slat=[&](MeshBuilder& m,Vec3 at,Vec3 size,int n){m.addBox(at,size,wood*(.86f+.065f*(n%4)));};
    auto feet=[&](MeshBuilder& m,float x,float z,float h){
        for(int sx:{-1,1})for(int sz:{-1,1})m.addBox({sx*x,h*.5f,sz*z},{.055f,h,.055f},dark);
    };
    auto handle=[&](MeshBuilder& m,Vec3 at,float width,Vec3 color){
        for(int sx:{-1,1})m.addBox(at+Vec3(sx*width*.5f,0,0),{.025f,.045f,.035f},color);
        m.addBox(at+Vec3(0,-.027f,-.015f),{width+.025f,.023f,.025f},color);
    };
    auto ring=[&](MeshBuilder& m,Vec3 at,float radius,float thickness,float height,Vec3 color){
        m.addLathe({{radius-thickness,0},{radius,0},{radius,height},{radius-thickness,height},{radius-thickness,0}},24,color,at,false);
    };

    // Shipping crate: individual planks, raised battens, bracing and nail heads.
    {
        auto& m=b[HD_CRATE];
        m.addBox({0,.32f,0},{.72f,.64f,.48f},edge);
        for(int i=0;i<5;i++)for(int s:{-1,1})slat(m,{0,.067f+i*.125f,s*.251f},{.75f,.117f,.03f},i);
        for(int i=0;i<4;i++)for(int s:{-1,1})slat(m,{s*.369f,.32f,-.18f+i*.12f},{.026f,.64f,.11f},i);
        for(int i=0;i<5;i++)slat(m,{-.30f+i*.15f,.655f,0},{.14f,.03f,.50f},i);
        for(int s:{-1,1})for(int x:{-1,1}){
            m.addBox({x*.29f,.32f,s*.28f},{.075f,.67f,.035f},wood*.7f);
            for(float y:{.07f,.59f})m.addCylinderMat(Mat4::translation({x*.29f,y,s*.302f})*Mat4::rotationX(PI*.5f),.009f,.008f,8,iron);
        }
        m.addBoxMat(Mat4::translation({0,.32f,-.30f})*Mat4::rotationZ(.59f),{.067f,.73f,.026f},wood*.84f);
    }
    // Closed industrial drum: rolled rims, stiffening ribs, inset lid and bung.
    {
        auto& m=b[HD_DRUM];
        m.addLathe({{.29f,0},{.32f,.025f},{.32f,.055f},{.30f,.075f},{.30f,.83f},{.32f,.85f},{.32f,.89f},{.28f,.91f}},28,Vec3(.16f,.235f,.255f));
        for(float y:{.27f,.63f})ring(m,{0,y,0},.316f,.018f,.035f,iron);
        m.addCylinder({0,.91f,0},.277f,.012f,28,steel*.6f);
        m.addCylinder({.16f,.923f,.03f},.042f,.018f,14,dark);
        m.addBox({0,.47f,-.302f},{.20f,.19f,.009f},cream*.74f);
        for(int s:{-1,1})m.addBox({s*.112f,.47f,-.309f},{.012f,.19f,.012f},dark);
    }
    // Pedal bin, with a rimmed lid, vertical pressed ribs and foot pedal.
    {
        auto& m=b[HD_BIN];
        m.addLathe({{.22f,0},{.27f,.06f},{.29f,.64f},{.30f,.67f},{.30f,.70f},{.22f,.73f}},24,iron);
        for(int i=0;i<12;i++){const float a=i*2*PI/12;m.addBoxMat(Mat4::translation({std::sin(a)*.28f,.36f,std::cos(a)*.28f})*Mat4::rotationY(a),{.016f,.52f,.018f},steel*.7f);}
        ring(m,{0,.665f,0},.311f,.017f,.025f,steel);
        handle(m,{0,.76f,0},.14f,dark);
        m.addBox({0,.045f,-.31f},{.14f,.045f,.11f},dark);
    }
    // Jerrycan: flattened fuel body, embossed ribs and an open carrying grip.
    {
        auto& m=b[HD_JERRYCAN];
        m.addRoundedBox({0,.27f,0},{.38f,.54f,.23f},.035f,olive);
        for(int s:{-1,1}){
            for(int r:{-1,1})m.addBoxMat(Mat4::translation({0,.28f,s*.124f})*Mat4::rotationZ(r*.48f),{.026f,.40f,.016f},olive*.64f);
            m.addBox({s*.115f,.585f,0},{.035f,.12f,.065f},olive*.66f);
        }
        m.addRoundedBox({0,.65f,0},{.27f,.045f,.07f},.015f,olive*.7f);
        m.addCylinder({-.12f,.54f,-.045f},.055f,.045f,16,dark);
        m.addBox({.09f,.42f,-.127f},{.10f,.075f,.008f},cream*.75f);
    }
    // Floor extinguisher: formed shoulder, gauge, lever and curved black hose.
    {
        auto& m=b[HD_EXTINGUISHER];
        m.addLathe({{.13f,0},{.15f,.035f},{.15f,.50f},{.13f,.55f},{.065f,.60f},{.04f,.65f}},24,red);
        ring(m,{0,.015f,0},.157f,.018f,.05f,dark);
        m.addCylinder({0,.64f,0},.038f,.065f,12,steel);
        m.addBox({-.035f,.72f,0},{.23f,.023f,.05f},iron);
        m.addBoxMat(Mat4::translation({-.04f,.755f,0})*Mat4::rotationZ(-.12f),{.22f,.018f,.045f},red*.8f);
        m.addCylinderMat(Mat4::translation({0,.65f,-.055f})*Mat4::rotationX(PI*.5f),.037f,.025f,16,cream);
        for(int i=0;i<6;i++)m.addCapsule({.085f+.055f*std::sin(i*.35f),.64f-i*.062f,.055f},{.085f+.055f*std::sin((i+1)*.35f),.64f-(i+1)*.062f,.055f},.017f,8,dark);
        m.addBox({0,.31f,-.151f},{.17f,.24f,.006f},cream);
        for(int j=0;j<3;j++)m.addBox({0,.28f+j*.035f,-.156f},{.12f,.009f,.004f},iron);
    }
    // Wheeled tool chest; each drawer is separate with recessed rails and pulls.
    {
        auto& m=b[HD_TOOLCHEST];
        for(int x:{-1,1})for(int z:{-1,1})m.addCylinderMat(Mat4::translation({x*.26f,.085f,z*.17f})*Mat4::rotationZ(PI*.5f),.085f,.045f,16,dark);
        m.addRoundedBox({0,.43f,0},{.68f,.62f,.43f},.025f,red*.73f);
        m.addBox({0,.76f,0},{.72f,.055f,.46f},dark);
        for(int j=0;j<4;j++){
            m.addBox({0,.23f+j*.135f,-.223f},{.59f,.118f,.024f},red*(.88f-j*.04f));
            m.addBox({0,.27f+j*.135f,-.245f},{.39f,.024f,.028f},steel);
        }
        for(int s:{-1,1})handle(m,{s*.32f,.65f,0},.08f,iron);
    }
    // Portable tool box, with a real gap beneath the carrying handle.
    {
        auto& m=b[HD_TOOLBOX];
        m.addRoundedBox({0,.16f,0},{.60f,.32f,.30f},.025f,Vec3(.22f,.29f,.30f));
        m.addBox({0,.33f,0},{.62f,.05f,.32f},iron);
        for(int s:{-1,1}){m.addBox({s*.13f,.39f,0},{.026f,.10f,.035f},dark);m.addBox({s*.21f,.27f,-.17f},{.045f,.085f,.025f},steel);}
        m.addRoundedBox({0,.445f,0},{.285f,.04f,.05f},.012f,dark);
        m.addBox({.02f,.16f,-.154f},{.19f,.07f,.008f},cream*.6f);
    }
    // Stacked cartons have different proportions and visible packing tape.
    {
        auto& m=b[HD_CARTONS];
        m.addBox({0,.20f,0},{.66f,.40f,.49f},paper);
        m.addBox({-.06f,.60f,.015f},{.49f,.40f,.40f},paper*.83f);
        for(float y:{.401f,.801f})m.addBox({y<.5f?0.f:-.06f,y,.015f},{.085f,.006f,y<.5f?.50f:.41f},cream*.86f);
        m.addBox({0,.20f,-.249f},{.085f,.40f,.006f},cream*.86f);
        m.addBox({-.06f,.60f,-.188f},{.085f,.40f,.006f},cream*.8f);
        m.addBox({-.20f,.24f,-.255f},{.16f,.09f,.006f},cream);
        for(int j=0;j<5;j++)m.addBox({-.26f+j*.024f,.24f,-.261f},{.008f,.065f,.004f},iron);
    }
    // Three pallets retain the fork openings and open gaps between deck boards.
    {
        auto& m=b[HD_PALLETS];
        for(int level=0;level<3;level++){
            const float y=level*.145f;
            for(int s:{-1,0,1})slat(m,{s*.26f,y+.055f,0},{.08f,.11f,.53f},level+s+2);
            for(int j=0;j<5;j++)slat(m,{0,y+.1275f,-.22f+j*.11f},{.78f,.035f,.095f},j+level);
            for(int j=0;j<3;j++)slat(m,{0,y+.0175f,-.20f+j*.20f},{.78f,.035f,.07f},j);
        }
    }
    // Wooden cable reel with flanges, coiled cable and drilled bolt heads.
    {
        auto& m=b[HD_CABLE_REEL];
        m.addCylinder({0,0,0},.37f,.075f,28,wood);
        m.addCylinder({0,.075f,0},.205f,.40f,24,dark);
        for(int j=0;j<11;j++)ring(m,{0,.075f+j*.035f,0},.245f,.04f,.027f,iron*.6f);
        m.addCylinder({0,.475f,0},.37f,.075f,28,wood*.83f);
        m.addCylinder({0,.551f,0},.06f,.009f,16,dark);
        for(int j=0;j<5;j++){float a=j*2*PI/5;m.addCylinder({std::cos(a)*.27f,.551f,std::sin(a)*.27f},.017f,.007f,10,steel);}
        for(int j=-2;j<=2;j++)m.addBox({j*.11f,.551f,0},{.008f,.004f,std::sqrt(.34f*.34f-j*j*.0121f)*2},edge);
    }
    // Tires are hollow rings with sidewalls and individual angled tread blocks.
    {
        auto& m=b[HD_TIRES];
        for(int level=0;level<3;level++){
            float y=level*.20f;
            m.addLathe({{.20f,y},{.29f,y},{.34f,y+.035f},{.35f,y+.10f},{.34f,y+.165f},{.29f,y+.20f},{.20f,y+.20f},{.19f,y+.17f},{.19f,y+.03f},{.20f,y}},28,dark,{},false);
            for(int j=0;j<18;j++){float a=j*2*PI/18;m.addBoxMat(Mat4::translation({std::sin(a)*.344f,y+.10f,std::cos(a)*.344f})*Mat4::rotationY(a)*Mat4::rotationZ(.2f),{.052f,.11f,.018f},iron*.44f);}
        }
    }
    // A low interlocked sandbag bundle, with tied ends and stitched seams.
    {
        auto& m=b[HD_SANDBAGS];
        for(int level=0;level<3;level++)for(int side:{-1,1}){
            const float x=(level%2?side*.16f:0),z=(level%2?0:side*.15f),y=.085f+level*.17f;
            const Vec3 size=level%2?Vec3(.27f,.17f,.63f):Vec3(.65f,.17f,.26f);
            m.addRoundedBox({x,y,z},size,.065f,olive*(.87f+.07f*level),4);
            m.addBox({x,y,z-size.z*.5f-.003f},{size.x*.78f,.008f,.006f},wood*.7f);
        }
    }
    // Metal-framed chair with a slatted seat and curved-width backrest.
    {
        auto& m=b[HD_CHAIR];
        feet(m,.23f,.22f,.47f);
        for(int j=0;j<4;j++)slat(m,{0,.49f,-.20f+j*.13f},{.54f,.045f,.115f},j);
        for(int s:{-1,1})m.addBox({s*.23f,.72f,.22f},{.037f,.58f,.035f},iron);
        for(int j=0;j<3;j++)slat(m,{0,.74f+j*.105f,.22f},{.54f,.085f,.045f},j+1);
        for(int s:{-1,1})m.addBox({s*.23f,.23f,0},{.025f,.026f,.47f},iron);
    }
    // Four-legged wooden stool, with open braces below its solid round seat.
    {
        auto& m=b[HD_STOOL];
        for(int x:{-1,1})for(int z:{-1,1})slat(m,{x*.16f,.28f,z*.16f},{.055f,.56f,.055f},x+z+2);
        for(int s:{-1,1}){slat(m,{s*.16f,.19f,0},{.035f,.04f,.36f},1);slat(m,{0,.24f,s*.16f},{.36f,.04f,.035f},2);}
        m.addCylinder({0,.55f,0},.29f,.075f,24,wood);
        m.addCylinder({0,.625f,0},.278f,.008f,24,wood*.88f);
    }
    // Compact store cupboard with inset panels and a raised plinth.
    {
        auto& m=b[HD_CABINET];
        m.addBox({0,.06f,0},{.64f,.12f,.40f},edge);
        m.addBox({0,.52f,0},{.66f,.92f,.42f},wood*.72f);
        for(int s:{-1,1}){
            m.addBox({s*.163f,.53f,-.222f},{.313f,.84f,.025f},wood);
            m.addBox({s*.163f,.53f,-.239f},{.237f,.67f,.015f},wood*.82f);
            m.addBox({s*.055f,.55f,-.265f},{.024f,.12f,.026f},iron);
        }
        m.addBox({0,.995f,0},{.70f,.045f,.45f},wood*.87f);
    }
    // Filing cabinet has four drawers, label holders, keyhole and recessed base.
    {
        auto& m=b[HD_FILING_CABINET];
        m.addBox({0,.055f,0},{.46f,.11f,.44f},dark);
        m.addRoundedBox({0,.71f,0},{.54f,1.30f,.49f},.018f,Vec3(.31f,.34f,.32f));
        for(int j=0;j<4;j++){
            const float y=.235f+j*.30f;
            m.addBox({0,y,-.252f},{.485f,.275f,.022f},Vec3(.37f,.39f,.36f));
            handle(m,{0,y+.04f,-.278f},.17f,steel);
            m.addBox({0,y-.065f,-.269f},{.17f,.058f,.012f},iron);
            m.addBox({0,y-.065f,-.277f},{.135f,.035f,.006f},cream);
        }
        m.addCylinderMat(Mat4::translation({.20f,1.29f,-.27f})*Mat4::rotationX(PI*.5f),.013f,.01f,10,steel);
    }
    // Freestanding radiator: repeated cast fins, floor brackets and side valve.
    {
        auto& m=b[HD_RADIATOR];
        for(int s:{-1,1})m.addBox({s*.24f,.055f,0},{.075f,.11f,.27f},iron);
        for(int j=0;j<8;j++){
            const float x=-.28f+j*.08f;
            m.addRoundedBox({x,.43f,0},{.057f,.67f,.21f},.025f,cream*.74f);
            m.addBox({x,.43f,-.115f},{.028f,.50f,.022f},cream*.61f);
        }
        for(float y:{.17f,.68f})m.addCapsule({-.34f,y,0},{.34f,y,0},.025f,10,iron);
        m.addCylinder({.36f,.65f,0},.04f,.07f,12,dark);
    }
    // Low ventilation fan housing with grille, service cover and four brackets.
    {
        auto& m=b[HD_VENT];
        feet(m,.28f,.20f,.08f);
        m.addRoundedBox({0,.36f,0},{.66f,.57f,.43f},.025f,steel*.68f);
        m.addCylinderMat(Mat4::translation({0,.36f,-.227f})*Mat4::rotationX(PI*.5f),.225f,.012f,24,dark);
        for(int j=-3;j<=3;j++)m.addBox({0,.36f+j*.056f,-.25f},{.44f-std::abs(j)*.025f,.012f,.016f},steel);
        for(int s:{-1,1})m.addBox({s*.27f,.36f,-.233f},{.065f,.46f,.025f},iron);
        m.addBox({0,.66f,0},{.69f,.035f,.46f},steel*.82f);
    }
    // Paper cement sacks are distinct from rounded cloth sandbags: squared seams,
    // printed bands and two offset layers tied on a short wooden skid.
    {
        auto& m=b[HD_CEMENT_BAGS];
        for(int s:{-1,1})slat(m,{s*.24f,.035f,0},{.07f,.07f,.51f},1);
        for(int j=0;j<3;j++)slat(m,{0,.085f,-.18f+j*.18f},{.72f,.03f,.15f},j);
        for(int level=0;level<3;level++){
            const float y=.19f+level*.18f;
            m.addRoundedBox({level%2?.025f:-.025f,y,0},{.65f,.18f,.44f},.045f,paper*(.93f+.04f*level),3);
            m.addBox({0,y,-.224f},{.29f,.115f,.007f},cream);
            m.addBox({0,y,-.229f},{.18f,.032f,.004f},Vec3(.18f,.25f,.25f));
            for(int s:{-1,1})m.addBox({s*.29f,y,-.222f},{.014f,.10f,.01f},edge);
        }
    }
    // Cluster of three paint tins, each with a rolled rim and an arched bail.
    {
        auto& m=b[HD_PAINT_CANS];
        for(int i=0;i<3;i++){
            const Vec3 at(i==0?-.15f:i==1?.15f:0,i==2?.34f:0,i==2?0:.015f);
            m.addCylinder(at,.14f,.33f,20,i==1?cream*.75f:Vec3(.25f,.30f,.29f));
            ring(m,at,.145f,.015f,.02f,steel);ring(m,at+Vec3(0,.31f,0),.148f,.012f,.025f,steel);
            m.addCylinder(at+Vec3(0,.335f,0),.132f,.008f,20,iron);
            m.addBox(at+Vec3(0,.17f,-.143f),{.18f,.14f,.006f},cream);
            m.addBox(at+Vec3(0,.17f,-.148f),{.18f,.037f,.006f},red*.7f);
            for(int j=0;j<8;j++){
                float a=j*PI/8,na=(j+1)*PI/8;
                m.addCapsule(at+Vec3(std::cos(a)*.15f,.26f+std::sin(a)*.16f,0),at+Vec3(std::cos(na)*.15f,.26f+std::sin(na)*.16f,0),.007f,6,steel);
            }
        }
    }
}
void buildPropGeometry(MeshBuilder* b){
    const Vec3 dark(.055f,.065f,.07f),steel(.22f,.25f,.27f),olive(.18f,.22f,.12f);
    for(int kind:{HD_SUPPLY,HD_MEDICAL}){
        Vec3 body=kind==HD_MEDICAL?Vec3(.48f,.50f,.44f):olive;
        b[kind].addRoundedBox({0,.22f,0},{.86f,.42f,.52f},.035f,body);
        b[kind].addBox({0,.46f,0},{.88f,.075f,.54f},body*.7f);
        for(int s:{-1,1}){b[kind].addBox({s*.27f,.25f,-.275f},{.05f,.20f,.025f},steel);b[kind].addBox({s*.27f,.25f,.275f},{.05f,.20f,.025f},steel);}
        b[kind].addBox({0,.50f,0},{.28f,.035f,.10f},dark);
        if(kind==HD_MEDICAL){b[kind].addBox({0,.25f,-.273f},{.19f,.055f,.015f},{.72f,.06f,.035f});b[kind].addBox({0,.25f,-.275f},{.055f,.19f,.017f},{.72f,.06f,.035f});}
        else for(int j=-2;j<=2;j++)b[kind].addCylinder({j*.075f,.49f,-.12f},.018f,.08f,10,{.45f,.31f,.10f});
    }
    b[HD_GENERATOR].addRoundedBox({0,.57f,0},{.8f,1.12f,.55f},.045f,steel);
    b[HD_GENERATOR].addBox({0,.88f,-.285f},{.56f,.26f,.03f},dark);
    for(int i=0;i<8;i++)b[HD_GENERATOR].addBox({0,.14f+i*.065f,-.286f},{.59f,.022f,.035f},dark);
    b[HD_GENERATOR].addBox({-.16f,.9f,-.31f},{.12f,.06f,.018f},{.13f,.25f,.18f});
    b[HD_GENERATOR].addCylinderMat(Mat4::translation({.18f,.89f,-.32f})*Mat4::rotationX(PI*.5f),.055f,.02f,16,{.65f,.15f,.04f});
    for(int s:{-1,1})b[HD_GENERATOR].addBox({s*.32f,1.18f,0},{.06f,.1f,.25f},dark);
    for(int kind:{HD_ALARM,HD_LAMP}){
        const float h=kind==HD_ALARM?1.15f:2.25f;
        b[kind].addCylinder({},.035f,h,12,steel);
        for(int j=0;j<3;j++){float a=j*PI*2/3;b[kind].addCapsule({0,.35f,0},{std::cos(a)*.32f,.03f,std::sin(a)*.32f},.023f,10,dark);}
        b[kind].addRoundedBox({0,h+.1f,0},{kind==HD_LAMP?.38f:.27f,.25f,.12f},.025f,dark);
        b[kind].addBox({0,h+.1f,-.07f},{kind==HD_LAMP?.30f:.19f,.16f,.025f},kind==HD_LAMP?Vec3(.6f,.7f,.7f):Vec3(.5f,.08f,.04f));
    }
    b[HD_POWDER].addLathe({{.20f,0},{.30f,.08f},{.32f,.72f},{.23f,.86f},{.09f,.9f}},24,{.3f,.13f,.075f});
    b[HD_POWDER].addCylinder({0,.88f,0},.055f,.08f,16,steel);
    b[HD_POWDER].addBox({0,.96f,0},{.19f,.035f,.035f},dark);
    b[HD_POWDER].addBox({0,.47f,-.324f},{.23f,.23f,.015f},{.65f,.39f,.08f});
    b[HD_PRESSURE].addRoundedBox({0,.07f,0},{.52f,.12f,.52f},.025f,dark);
    b[HD_PRESSURE].addBox({0,.14f,0},{.31f,.025f,.31f},olive);
    for(int s:{-1,1})b[HD_PRESSURE].addBox({s*.20f,.145f,0},{.025f,.025f,.38f},{.35f,.12f,.045f});
    buildExtraPropGeometry(b);
}
bool allowedKind(int kind){return kind==HD_SUPPLY||kind==HD_MEDICAL||kind==HD_GENERATOR||kind==HD_POWDER||(kind>=HD_CRATE&&kind<HD_COUNT);}
struct PropLibrary {
    MeshBuilder geometry[HD_COUNT],indicator,emptyGeometry;Mesh mesh[HD_COUNT],empty,light;AABB bounds[HD_COUNT];bool uploaded=false;
    PropLibrary(){
        buildPropGeometry(geometry);
        indicator.addBox({0,.88f,-.32f},{.07f,.04f,.018f},{1,1,1});
        for(int kind=0;kind<HD_COUNT;kind++) {
            if(geometry[kind].vertices.empty())continue;
            Vec3 low=geometry[kind].vertices.front().pos,high=low;
            for(const auto& v:geometry[kind].vertices){low=minv(low,v.pos);high=maxv(high,v.pos);}
            // Every movable disguise rests at its authoritative feet position.
            // Ground the shared mesh once, rather than adding a render-only
            // offset that could drift away from its hit bounds.
            if(allowedKind(kind)){
                for(auto& vertex:geometry[kind].vertices)vertex.pos.y-=low.y;
                high.y-=low.y;low.y=0;
            }
            bounds[kind]={low,high};
        }
    }
};
PropLibrary& library(){static PropLibrary props;return props;}
}

std::vector<int> huntPropKinds(int map){
    std::vector<int> kinds;
    for(const auto& fixture:huntFixtures(map))if(allowedKind(fixture.kind)&&
       std::find(kinds.begin(),kinds.end(),fixture.kind)==kinds.end())kinds.push_back(fixture.kind);
    return kinds;
}
bool huntPropValid(int map,int kind){
    if(!allowedKind(kind))return false;
    for(const auto& fixture:huntFixtures(map))if(fixture.kind==kind)return true;
    return false;
}
const char* huntPropName(int kind){
    switch(kind){case HD_SUPPLY:return "AMMUNITION CASE";case HD_MEDICAL:return "MEDICAL CASE";
        case HD_GENERATOR:return "POWER GENERATOR";case HD_POWDER:return "PRESSURE CYLINDER";
        case HD_CRATE:return "WOODEN SHIPPING CRATE";case HD_DRUM:return "STEEL DRUM";
        case HD_BIN:return "METAL PEDAL BIN";case HD_JERRYCAN:return "FUEL JERRYCAN";
        case HD_EXTINGUISHER:return "FIRE EXTINGUISHER";case HD_TOOLCHEST:return "ROLLING TOOL CHEST";
        case HD_TOOLBOX:return "PORTABLE TOOLBOX";case HD_CARTONS:return "PACKING CARTONS";
        case HD_PALLETS:return "STACKED WOODEN PALLETS";case HD_CABLE_REEL:return "WOODEN CABLE REEL";
        case HD_TIRES:return "STACKED TIRES";case HD_SANDBAGS:return "SANDBAG BUNDLE";
        case HD_CHAIR:return "WORKSHOP CHAIR";case HD_STOOL:return "WOODEN STOOL";
        case HD_CABINET:return "WOODEN CUPBOARD";case HD_FILING_CABINET:return "FILING CABINET";
        case HD_RADIATOR:return "CAST IRON RADIATOR";case HD_VENT:return "VENTILATION UNIT";
        case HD_CEMENT_BAGS:return "CEMENT SACKS";case HD_PAINT_CANS:return "PAINT TINS";default:return "HUMAN";}
}
const MeshBuilder& huntPropGeometry(int kind){auto& props=library();return allowedKind(kind)?props.geometry[kind]:props.emptyGeometry;}
float huntPropHeight(int kind){return allowedKind(kind)?library().bounds[kind].mx.y:1.8f;}
float huntPropRadius(int kind){
    if(!allowedKind(kind))return .36f;
    const auto& b=library().bounds[kind];
    const float hx=std::max(std::fabs(b.mn.x),std::fabs(b.mx.x)),hz=std::max(std::fabs(b.mn.z),std::fabs(b.mx.z));
    return clampf(std::sqrt(hx*hx+hz*hz),.18f,.53f);   // tiny props fit tiny gaps; biggest keep the old .53 hull
}
AABB huntPropBounds(int kind,const Vec3& pos,float yaw){
    if(!allowedKind(kind))return {pos,pos};
    const auto& bounds=library().bounds[kind];const Mat4 rotation=Mat4::rotationY(yaw);
    Vec3 low(1e9f),high(-1e9f);
    for(int corner=0;corner<8;corner++) {
        Vec3 point(corner&1?bounds.mx.x:bounds.mn.x,corner&2?bounds.mx.y:bounds.mn.y,corner&4?bounds.mx.z:bounds.mn.z);
        point=pos+rotation.transformPoint(point);low=minv(low,point);high=maxv(high,point);
    }
    return {low,high};
}
bool huntPlayerDisguised(const HuntState& state,int id){
    const auto* p=state.find(id);
    return p&&p->connected&&p->admitted&&p->status==HUNT_ALIVE&&!state.hunter(id)&&
        state.started&&state.phase<HUNT_FINISHED&&allowedKind(p->prop);
}
Mesh& huntFixtureMesh(int kind){
    auto& props=library();if(kind<0||kind>=HD_COUNT)return props.empty;
    if(!props.uploaded&&glGenVertexArrays) {
        for(int i=0;i<HD_COUNT;i++)if(!props.geometry[i].indices.empty())props.mesh[i]=props.geometry[i].build();
        props.light=props.indicator.build();
        props.uploaded=true;
    }
    return props.mesh[kind];
}
void huntDrawGeneratorLight(Shader& shader,const Mat4& pose,bool powered){
    huntFixtureMesh(HD_GENERATOR);
    shader.setMat4("uModel",pose);shader.set1f("uEmissive",powered?1.f:0.f);
    shader.set3f("uBaseColor",powered?Vec3(.3f,.65f,.68f):Vec3(.03f,.025f,.02f));
    library().light.draw();shader.set1f("uEmissive",0);shader.set3f("uBaseColor",1,1,1);
}
void huntDrawProp(Shader& shader,const HuntPlayer& player,const Vec3& pos,float clock,bool shadow){
    if(!allowedKind(player.prop))return;
    const float age=clampf(clock-player.propChangedAt,0,.3f);
    const float settle=1.f-.055f*std::sin(PI*age/.3f);
    // The accepted actor root stays fixed; a brief compression settles the new
    // object onto its feet. No humanoid, weapon or identifying marker remains.
    const float yaw=player.propVisualValid?player.propVisualYaw:player.propYaw;
    const Mat4 pose=Mat4::translation(pos)*Mat4::rotationY(yaw)*Mat4::scaling({1,settle,1});
    shader.setMat4("uModel",pose);
    if(!shadow){
        shader.set1i("uUseTex",0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1i("uOperatorSurface",0);
        shader.set3f("uBaseColor",1,1,1);shader.set1f("uHeat",0);shader.set1f("uEmissive",0);
        shader.set1f("uRoughness",.72f);shader.set1f("uSpecular",.15f);
    }
    huntFixtureMesh(player.prop).draw();
    if(player.prop==HD_GENERATOR&&!shadow)huntDrawGeneratorLight(shader,pose,true);
}
void huntDrawFixtureShadows(Shader& shader,int map,const HuntWorld& world){
    const auto& fixtures=huntFixtures(map);if(fixtures.size()!=world.items.size())return;
    for(size_t i=0;i<fixtures.size();i++) {
        if(world.items[i].used||world.items[i].broken)continue;
        const auto& fixture=fixtures[i];if(fixture.kind==HD_DOOR||fixture.kind==HD_GLASS)continue;
        shader.setMat4("uModel",Mat4::translation(fixture.pos)*Mat4::rotationY(fixture.yaw));
        huntFixtureMesh(fixture.kind).draw();
    }
}
