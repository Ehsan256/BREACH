// Operator weapons. These are separate meshes, not skins of the standard arsenal.
// Gun frame: +X right, +Y up, forward -Z. All detachable parts share the handling sockets.
#include "game.h"
#include "models.h"
#include "models_prims.h"
#include <cmath>
using namespace mp;
namespace {
const Vec3 steel(.29f,.31f,.34f), dark(.10f,.115f,.13f), rubber(.065f,.07f,.075f);
Vec3 furniture(int w) {
    if(w==W_BASTION) return Vec3(.28f,.31f,.19f);
    if(w==W_THUNDER) return Vec3(.13f,.18f,.23f);
    if(w==W_SANDSTORM) return Vec3(.52f,.42f,.28f);
    return Vec3(.14f,.15f,.16f);
}
void box(MeshBuilder& m, Vec3 p, Vec3 s, Vec3 c, float b=.004f) { m.addRoundedBox(p,s,b,c,3,.18f); }
void bar(MeshBuilder& m, Vec3 a, Vec3 b, float r, Vec3 c) { m.addCapsule(a,b,r,12,c); }
void barrel(MeshBuilder& m,float y,float a,float b,float r,Vec3 c) {
    cyl(m,basisZ(Vec3(0,y,0),Vec3(0,0,1)),a,b,r,c,28,.002f,.18f);
}
// Open annular wall, including inner surface and rim; no solid end cap can obscure the aim.
void tubeZ(MeshBuilder& m,float y,float z0,float z1,float r,float wall,Vec3 c) {
    // A closed annulus cannot use loftRings: that helper intentionally points
    // all normals away from its centerline, including what would be this
    // tube's inner wall. Separate surfaces also keep the rim sharply defined.
    const float nearZ=std::max(z0,z1),farZ=std::min(z0,z1),inner=std::max(.001f,r-wall);
    const int segments=48;
    auto quad=[&](const Vec3* p,const Vec3* normals,const Vec2* uv) {
        uint32_t first=(uint32_t)m.vertices.size();
        for(int k=0;k<4;k++){Vertex v;v.pos=p[k];v.normal=normals[k];v.uv=uv[k];v.color=c;m.vertices.push_back(v);}
        addTriFix(m,first,first+1,first+2);addTriFix(m,first,first+2,first+3);
    };
    for(int j=0;j<segments;j++) {
        const float a0=2*PI*j/segments,a1=2*PI*(j+1)/segments;
        Vec3 d[2]={{std::cos(a0),std::sin(a0),0},{std::cos(a1),std::sin(a1),0}};
        auto point=[&](int corner,float radius,float z){return Vec3(0,y,z)+d[corner]*radius;};
        const float u0=a0*r/.12f,u1=a1*r/.12f,v1=(nearZ-farZ)/.12f;
        Vec2 uv[4]={{u0,0},{u1,0},{u1,v1},{u0,v1}};
        Vec3 p[4]={point(0,r,farZ),point(1,r,farZ),point(1,r,nearZ),point(0,r,nearZ)};
        Vec3 n[4]={d[0],d[1],d[1],d[0]};quad(p,n,uv);
        Vec3 inside[4]={point(0,inner,farZ),point(1,inner,farZ),point(1,inner,nearZ),point(0,inner,nearZ)};
        Vec3 inNormal[4]={-d[0],-d[1],-d[1],-d[0]};quad(inside,inNormal,uv);
        for(int end=0;end<2;end++) {
            const float z=end?nearZ:farZ;
            Vec3 rim[4]={point(0,r,z),point(1,r,z),point(1,inner,z),point(0,inner,z)};
            Vec3 normal(0,0,end?1.f:-1.f),rimNormal[4]={normal,normal,normal,normal};
            Vec2 rimUv[4]={{u0,0},{u1,0},{u1,wall/.12f},{u0,wall/.12f}};quad(rim,rimNormal,rimUv);
        }
    }
}
void screw(MeshBuilder& m,float side,float y,float z,float r=.004f) {
    cyl(m,basisZ(Vec3(0,y,z),Vec3(side<0?-1:1,0,0)),std::fabs(side),std::fabs(side)+.002f,r,steel*1.35f,12,.001f);
    box(m,Vec3(side+(side<0?-.0025f:.0025f),y,z),Vec3(.001f,.0014f,r*1.2f),rubber,.0003f);
}
void rail(MeshBuilder& m,float y,float z0,float z1) {
    box(m,Vec3(0,y,(z0+z1)*.5f),Vec3(.035f,.009f,std::fabs(z1-z0)),dark);
    for(float z=z0;z>z1;z-=.018f) box(m,Vec3(0,y+.007f,z),Vec3(.046f,.008f,.009f),steel,.001f);
}
void reflex(MeshBuilder& m) {
    box(m,Vec3(0,.096f,-.445f),Vec3(.060f,.025f,.115f),dark);
    // Three separate hood bars leave a genuine see-through glass aperture.
    for(int s:{-1,1}) box(m,Vec3(s*.039f,.145f,-.445f),Vec3(.009f,.082f,.055f),steel);
    box(m,Vec3(0,.185f,-.445f),Vec3(.080f,.010f,.055f),steel);
    box(m,Vec3(0,.108f,-.445f),Vec3(.078f,.010f,.055f),steel);
    for(int s:{-1,1}) screw(m,s*.044f,.122f,-.445f,.005f);
}
// Pocket reflex for the rifles and shotguns: same sight line (y .145), about two thirds of the box.
void compactReflex(MeshBuilder& m) {
    box(m,Vec3(0,.094f,-.445f),Vec3(.040f,.040f,.070f),dark,.006f);
    for(int s:{-1,1}) box(m,Vec3(s*.0262f,.146f,-.445f),Vec3(.0062f,.058f,.034f),steel);
    box(m,Vec3(0,.1755f,-.445f),Vec3(.0586f,.0068f,.034f),steel);
    box(m,Vec3(0,.1175f,-.445f),Vec3(.0570f,.0075f,.042f),steel);
    for(int s:{-1,1}) screw(m,s*.030f,.104f,-.445f,.0042f);
}
void stock(MeshBuilder* b,int w) {
    Vec3 f=furniture(w);
    barrel(b[0],.008f,-.39f,-.16f,.019f,dark);
    for(int s:{-1,1}) {
        if(w==W_SANDSTORM) {   // closed triangle from the buffer tube to the foot of the butt pad
            bar(b[1],Vec3(s*.024f,.006f,-.30f),Vec3(s*.024f,-.108f,-.046f),.013f,f);
            bar(b[1],Vec3(s*.024f,-.108f,-.046f),Vec3(s*.024f,.006f,-.050f),.011f,f);
            continue;
        }
        bar(b[1],Vec3(s*.024f,.008f,-.30f),Vec3(s*.024f,-.075f,-.07f),.014f,f);
        bar(b[1],Vec3(s*.024f,-.075f,-.07f),Vec3(s*.024f,-.115f,-.31f),.012f,f);
    }
    box(b[1],Vec3(0,.016f,-.135f),Vec3(.068f,.050f,.23f),f,.012f);
    box(b[2],Vec3(0,-.040f,-.025f),Vec3(.075f,.19f,.024f),rubber,.009f);
    for(int i=0;i<10;i++) box(b[2],Vec3(0,-.12f+i*.016f,-.010f),Vec3(.065f,.003f,.003f),steel*.55f,.0007f);
    if(w==W_SANDSTORM) box(b[1],Vec3(0,.055f,-.16f),Vec3(.078f,.042f,.20f),f*1.1f,.012f);
    if(w==W_BASTION) {
        pillow(b[1],T(0,-.022f,-.185f),Vec3(.075f,.115f,.29f),f,.018f,3.2f);
        box(b[1],Vec3(0,.036f,-.22f),Vec3(.071f,.025f,.19f),f*1.1f,.008f);
    }
    // Raked pistol grip with real finger clearance inside the trigger guard.
    pillow(b[1],T(0,-.125f,-.495f)*RX(-.28f),Vec3(.045f,.16f,.064f),f,.009f,3.2f);
    for(int i=0;i<7;i++) box(b[2],Vec3(0,-.072f-i*.016f,-.468f-i*.004f),Vec3(.046f,.003f,.004f),rubber,.001f);
    tube(b[0],{Vec3(0,-.055f,-.51f),Vec3(0,-.097f,-.54f),Vec3(0,-.098f,-.60f),Vec3(0,-.055f,-.62f)},
         {.005f,.005f,.005f,.005f},steel,10);
    bar(b[0],Vec3(0,-.055f,-.565f),Vec3(0,-.079f,-.553f),.0035f,steel*1.4f);
}
void handguard(MeshBuilder* b,int w,float end) {
    const Vec3 f=furniture(w); float start=-.72f;
    // Upper/lower rails and spaced side ribs form actual slots with the barrel visible inside.
    for(int s:{-1,1}) for(int y:{-1,1})
        box(b[1],Vec3(s*.042f,y*.034f,(start+end)*.5f),Vec3(.011f,.016f,start-end),f);
    for(float z=start;z>end;z-=.065f) for(int s:{-1,1}) {
        box(b[1],Vec3(s*.045f,0,z),Vec3(.009f,.068f,.020f),f);
        screw(b[0],s*.051f,0,z,.0032f);
    }
    if(w==W_SANDSTORM) {       // cover plate and riser carry the top rail
        box(b[1],Vec3(0,.041f,(start+end)*.5f),Vec3(.088f,.012f,start-end),f);
        box(b[0],Vec3(0,.055f,(start+end)*.5f),Vec3(.032f,.024f,start-end),dark);
    }
    rail(b[0],.069f,-.71f,end);
    box(b[2],Vec3(0,-.045f,(start+end)*.5f),Vec3(.046f,.014f,start-end),rubber);
}
void brake(MeshBuilder& m,float y,float end,bool large) {
    const float r=large?.036f:.028f;
    tubeZ(m,y,end+.10f,end,r,.013f,dark);
    for(int i=0;i<3;i++) for(int s:{-1,1})
        box(m,Vec3(s*(r+.001f),y,end+.02f+i*.031f),Vec3(.003f,r*1.3f,.014f),rubber,.001f);
    tubeZ(m,y,end+.006f,end-.003f,r+.002f,.007f,steel);
}
void insignia(MeshBuilder& m,int w,float side) {
    Vec3 ink=w==W_THUNDER?Vec3(.55f,.12f,.10f):Vec3(.65f,.64f,.55f);
    float x=side, z=-.665f;
    if(w==W_SPECTRE) {
        m.addSphere(Vec3(x,-.008f,z),Vec3(.0015f,.013f,.011f),ink,16,10);
        for(int s:{-1,1}) m.addSphere(Vec3(x+(x>0?.001f:-.001f),-.007f,z+s*.005f),Vec3(.0016f,.004f,.003f),rubber,10,6);
        box(m,Vec3(x,-.022f,z),Vec3(.003f,.012f,.013f),ink,.001f);
    } else {
        bar(m,Vec3(x,.008f,z-.014f),Vec3(x,-.008f,z),.0025f,ink);
        bar(m,Vec3(x,-.008f,z),Vec3(x,.008f,z+.014f),.0025f,ink);
        if(w==W_THUNDER) bar(m,Vec3(x,-.008f,z),Vec3(x,-.024f,z-.010f),.0025f,ink);
    }
}
void receiver(MeshBuilder* b,int w,float width) {
    Vec3 finish=w==W_SANDSTORM?furniture(w):dark*1.25f;
    float a=width*.47f;
    // Stepped forged receiver, narrowed at the buffer and barrel extension.
    // Separate upper and lower contours avoid a single rectangular housing.
    std::vector<Sec> upper={
        Sec(.387f,a*.62f,.024f,0,.018f,3.2f), Sec(.414f,a,.032f,0,.020f,3.6f),
        Sec(.47f,a,.032f,0,.020f,3.6f), Sec(.49f,a*1.06f,.034f,0,.020f,4),
        Sec(.58f,a*1.06f,.034f,0,.020f,4), Sec(.62f,a,.034f,0,.020f,4),
        Sec(.69f,a,.031f,0,.018f,3.6f), Sec(.725f,a*.83f,.027f,0,.016f,3.2f)};
    extrudeAxis(b[0],Vec3(),Vec3(0,0,-1),Vec3(1,0,0),Vec3(0,1,0),upper,28,finish,.15f,true,true);
    std::vector<Sec> lower={
        Sec(.40f,a*.60f,.016f,0,-.018f,4), Sec(.44f,a*.83f,.025f,0,-.030f,4),
        Sec(.52f,a*.83f,.025f,0,-.030f,4), Sec(.56f,a*.90f,.028f,0,-.033f,4),
        Sec(.575f,a*.98f,.043f,0,-.045f,4), Sec(.68f,a*.98f,.043f,0,-.045f,4),
        Sec(.705f,a*.83f,.028f,0,-.030f,4)};
    extrudeAxis(b[1],Vec3(),Vec3(0,0,-1),Vec3(1,0,0),Vec3(0,1,0),lower,24,furniture(w),.15f,true,true);
    for(int side:{-1,1}) {
        float x=side*(a*1.06f+.0015f);
        // Recessed port and its raised machined rim, with the separate carrier visible inside.
        box(b[2],Vec3(x,.021f,-.535f),Vec3(.002f,.028f,.114f),rubber,.003f);
        for(int y:{-1,1}) box(b[0],Vec3(x+side*.001f,.021f+y*.017f,-.535f),Vec3(.003f,.004f,.126f),finish*1.35f,.001f);
        for(float z:{-.599f,-.472f}) box(b[0],Vec3(x,.021f,z),Vec3(.004f,.034f,.004f),finish*1.2f,.001f);
        // Receiver split line, takedown pin bosses, ambidextrous selector and assist housing.
        box(b[2],Vec3(side*(a+.001f),-.013f,-.55f),Vec3(.002f,.002f,.26f),rubber,.0005f);
        for(float z:{-.434f,-.678f}) {
            cyl(b[0],basisZ(Vec3(0,-.018f,z),Vec3(side,0,0)),a*.85f,a+.007f,.009f,finish,20,.002f);
            screw(b[0],side*(a+.008f),-.018f,z,.004f);
        }
        bar(b[0],Vec3(side*(a+.006f),-.031f,-.488f),Vec3(side*(a+.010f),-.022f,-.51f),.004f,steel*.8f);
        cyl(b[0],basisZ(Vec3(0,.022f,-.446f),normalize(Vec3(side,.1f,.4f))),a*.70f,a+.016f,.009f,finish,20,.002f);
        box(b[0],Vec3(side*.051f,.044f,-.402f),Vec3(.041f,.011f,.023f),finish);
        for(int i=0;i<4;i++) box(b[2],Vec3(side*.058f,.050f,-.41f+i*.005f),Vec3(.025f,.002f,.002f),rubber,.0004f);
        // A subtle two-tone reinforcing plate around the magazine release.
        box(b[0],Vec3(side*(a*.98f+.002f),-.043f,-.632f),Vec3(.003f,.040f,.065f),finish*.85f,.006f);
        box(b[2],Vec3(side*(a+.004f),-.033f,-.607f),Vec3(.006f,.012f,.026f),rubber,.002f);
    }
    for(int i=0;i<5;i++) barrel(b[0],.008f,-.385f+i*.013f,-.380f+i*.013f,.022f,dark);
}
}

Vec3 signatureMagazineSeat(int w) {
    if(w==W_BASTION) return Vec3(-.018f,-.165f,-.605f);
    if(w==W_THUNDER) return Vec3(0,-.186f,-.625f);
    if(w==W_SANDSTORM) return Vec3(0,-.139f,-.615f);
    return Vec3(0,-.161f,-.625f);
}
void buildSignatureMagazine(MeshBuilder& m,int w) {
    if(w==W_THUNDER) {
        cyl(m,basisZ(Vec3(0,0,0),Vec3(1,0,0)),-.053f,.053f,.099f,dark,48,.006f);
        for(int s:{-1,1}) {
            cyl(m,basisZ(Vec3(0,0,0),Vec3(1,0,0)),s>0?.053f:-.057f,s>0?.057f:-.053f,.078f,steel,40,.001f);
            for(int i=0;i<12;i++) { float a=2*PI*i/12;
                box(m,Vec3(s*.057f,.063f*std::cos(a),.063f*std::sin(a)),Vec3(.003f,.008f,.008f),rubber,.001f);
            }
        }
        box(m,Vec3(0,.095f,0),Vec3(.050f,.075f,.074f),dark);
    } else if(w==W_BASTION) {
        Vec3 f=furniture(w);
        box(m,Vec3(0,0,0),Vec3(.15f,.15f,.18f),f,.012f);
        box(m,Vec3(0,.074f,0),Vec3(.16f,.017f,.19f),dark);
        for(int s:{-1,1}) for(int i=0;i<5;i++) box(m,Vec3(s*.077f,0,-.065f+i*.032f),Vec3(.004f,.12f,.007f),f*.75f);
        // Attached belt travels with the ammunition box during its reload.
        for(int i=0;i<7;i++) {
            float x=-.075f-i*.013f, y=.09f+.030f*std::sin(i*PI/6);
            cyl(m,basisZ(Vec3(x,y,0),Vec3(0,0,1)),-.050f,.018f,.005f,Vec3(.70f,.50f,.22f),12,.001f);
            box(m,Vec3(x,y,-.012f),Vec3(.015f,.004f,.008f),dark,.001f);
        }
    } else {
        float h=w==W_SANDSTORM?.12f:.19f;
        std::vector<Ring> rings;
        for(int i=0;i<=8;i++) { float u=i/8.0f; Ring r;
            r.c=Vec3(0,h*(.5f-u),w==W_SPECTRE?-.023f*u*u:0); r.u=Vec3(1,0,0);r.v=Vec3(0,0,1);
            r.a=w==W_SANDSTORM?.033f:.023f; r.b=w==W_SANDSTORM?.057f:.039f;r.n=5;rings.push_back(r);
        }
        loftRings(m,rings,24,steel*.78f,.15f,true,true);
        box(m,Vec3(0,-h*.5f,-.01f),Vec3(w==W_SANDSTORM?.075f:.054f,.013f,w==W_SANDSTORM?.125f:.087f),dark);
        for(int s:{-1,1}) for(int i=0;i<3;i++) box(m,Vec3(s*(w==W_SANDSTORM?.034f:.024f),-.005f,-.023f+i*.022f),Vec3(.002f,h*.75f,.004f),dark,.001f);
    }
}
void buildSignatureAction(MeshBuilder& m,int w) {
    const float x=w==W_SPECTRE?.040f:.051f;
    box(m,Vec3(x,.024f,-.535f),Vec3(.006f,.026f,.105f),steel);
    bar(m,Vec3(x,.019f,-.54f),Vec3(x+.034f,.019f,-.54f),.005f,dark);
    box(m,Vec3(x+.034f,.019f,-.54f),Vec3(.014f,.016f,.026f),steel);
}
void buildSignatureGlass(MeshBuilder& m,int w) {
    m.addDisc(Vec3(0,w==W_SANDSTORM?.170f:.145f,w==W_SANDSTORM?-.345f:-.415f),Vec3(0,0,1),Vec3(1,0,0),Vec3(0,1,0),w==W_SANDSTORM?.0275f:w==W_BASTION?.033f:.0232f,48,Vec3(1,1,1),.08f);
}
void buildSignatureWeapon(int w,MeshBuilder* b) {
    if(!isSignatureWeapon(w)) return;
    const Vec3 f=furniture(w); const bool heavy=w==W_BASTION, sniper=w==W_SANDSTORM;
    const float width=heavy?.11f:(sniper?.105f:.086f);
    stock(b,w);
    receiver(b,w,width);
    // Recessed ejection port, pins, selector, bolt catch and rail attachment hardware.
    for(int s:{-1,1}) {
        for(float z:{-.43f,-.62f,-.69f}) screw(b[0],s*(width*.5f+.002f),-.025f,z);
        box(b[0],Vec3(s*(width*.5f+.004f),-.037f,-.48f),Vec3(.008f,.012f,.030f),dark);
        insignia(b[0],w,s*(width*.5f+.004f));
    }
    rail(b[0],.069f,-.40f,-.71f);
    float end=sniper?-1.15f:(heavy?-1.02f:-1.01f);
    handguard(b,w,end);
    if(w==W_SPECTRE) {
        barrel(b[0],.010f,-.72f,-1.17f,.014f,dark);
        barrel(b[0],.010f,-1.01f,-1.375f,.035f,dark);
        for(int i=0;i<12;i++) tubeZ(b[0],.010f,-1.30f-i*.005f,-1.302f-i*.005f,.036f,.003f,steel*.65f);
        tubeZ(b[0],.010f,-1.37f,-1.39f,.035f,.022f,steel);
        compactReflex(b[0]);
    } else if(heavy) {
        barrel(b[0],.010f,-.72f,-1.36f,.020f,dark);
        for(int i=0;i<15;i++) barrel(b[0],.010f,-1.06f-i*.015f,-1.066f-i*.015f,.026f,steel);
        brake(b[0],.010f,-1.45f,false); reflex(b[0]);
        // Carry handle folded onto the left of the hand guard, below the sight line.
        for(float z:{-.77f,-.95f})bar(b[0],Vec3(-.046f,.052f,z),Vec3(-.070f,.040f,z),.006f,dark);
        bar(b[1],Vec3(-.070f,.040f,-.765f),Vec3(-.070f,.040f,-.955f),.010f,f);
        box(b[0],Vec3(0,.061f,-.58f),Vec3(.105f,.015f,.22f),dark);
    } else if(w==W_THUNDER) {
        barrel(b[0],.010f,-.71f,-1.10f,.025f,dark); brake(b[0],.010f,-1.20f,true);compactReflex(b[0]);
        bar(b[1],Vec3(0,-.052f,-.79f),Vec3(0,-.115f,-.90f),.018f,f);
        bar(b[1],Vec3(0,-.115f,-.90f),Vec3(0,-.058f,-.98f),.014f,f);
    } else {
        barrel(b[0],.010f,-.74f,-1.73f,.020f,dark);brake(b[0],.010f,-1.85f,true);
        for(int s:{-1,1}) for(int i=0;i<5;i++) box(b[0],Vec3(s*.019f,.01f,-1.30f-i*.075f),Vec3(.002f,.009f,.050f),steel*.55f,.001f);
        for(float z:{-.48f,-.72f}) { box(b[0],Vec3(0,.103f,z),Vec3(.052f,.070f,.035f),dark); tubeZ(b[0],.170f,z-.020f,z+.020f,.031f,.006f,steel); }
        tubeZ(b[0],.170f,-.35f,-.78f,.027f,.004f,dark);
        // Eyepiece and objective step out of the tube instead of flaring into a funnel.
        tubeZ(b[0],.170f,-.340f,-.395f,.0325f,.004f,dark);tubeZ(b[0],.170f,-.337f,-.342f,.0335f,.005f,steel);
        tubeZ(b[0],.170f,-.395f,-.425f,.0300f,.005f,steel*.8f);
        tubeZ(b[0],.170f,-.755f,-.785f,.0315f,.007f,dark);
        tubeZ(b[0],.170f,-.78f,-.885f,.0375f,.005f,dark);tubeZ(b[0],.170f,-.882f,-.888f,.0385f,.006f,steel);
        cyl(b[0],basisZ(Vec3(0,0,-.60f),Vec3(0,1,0)),.196f,.217f,.0155f,steel,24,.002f);
        cyl(b[0],basisZ(Vec3(0,.170f,-.60f),Vec3(1,0,0)),.026f,.047f,.0145f,steel,24,.002f);
    }
    if(heavy||sniper) for(int s:{-1,1}) {
        bar(b[0],Vec3(s*.034f,-.045f,end+.04f),Vec3(s*.045f,-.074f,end-.20f),.009f,steel);
        box(b[2],Vec3(s*.045f,-.074f,end-.21f),Vec3(.025f,.022f,.045f),rubber);
    }
}

namespace {
void appendPart(MeshBuilder& dst,const MeshBuilder& src,const Vec3& offset) {
    uint32_t base=(uint32_t)dst.vertices.size();
    for(auto v:src.vertices) { v.pos+=offset; dst.vertices.push_back(v); }
    for(auto i:src.indices) dst.indices.push_back(base+i);
}
}
void buildSignatureComplete(int w,MeshBuilder* b) {
    buildSignatureWeapon(w,b);
    MeshBuilder mag,action; buildSignatureMagazine(mag,w);buildSignatureAction(action,w);
    appendPart(b[VMM_BLACK],mag,signatureMagazineSeat(w));
    appendPart(b[VMM_METAL],action,Vec3());
    if(w==W_BASTION) box(b[0],Vec3(0,.074f,-.56f),Vec3(.105f,.022f,.19f),steel);
}
void drawSignatureWorldMesh(int op,int slot) {
    if(op<0||op>=SIGNATURE_COUNT||slot<0||slot>=3) return;
    static Mesh mesh[SIGNATURE_COUNT][3]; static bool built[SIGNATURE_COUNT]={};
    if(!built[op]) { MeshBuilder b[VMM_COUNT];buildSignatureComplete(signatureWeapon(op),b);
        for(int i=0;i<3;i++) mesh[op][i]=b[i].build(); built[op]=true;
    }
    mesh[op][slot].draw();
}
