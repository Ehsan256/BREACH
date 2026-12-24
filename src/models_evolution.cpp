#include "game.h"
#include "models.h"
#include "models_evolution.h"
#include "models_prims.h"
#include <cmath>

using namespace mp;

namespace {
const Vec3 steel(.16f,.185f,.20f), edge(.31f,.34f,.35f), blue(.105f,.135f,.16f),
    black(.043f,.049f,.052f), rubber(.030f,.033f,.034f), polymer(.115f,.13f,.135f),
    fde(.39f,.32f,.225f), walnut(.25f,.117f,.052f), darkWood(.15f,.061f,.025f),
    brass(.62f,.40f,.15f), recess(.019f,.022f,.023f);

void block(MeshBuilder& m,Vec3 p,Vec3 size,Vec3 c,float bevel=.0012f,const Mat4& rot=Mat4()) {
    pillow(m,T(p)*rot,size,c,bevel,7.f,12);
}
void shape(MeshBuilder& m,const std::vector<Sec>& sections,Vec3 c,int segments=18) {
    extrude(m,Mat4(),sections,segments,c,.24f);
}
void rod(MeshBuilder& m,Vec3 p,float end,float radius,Vec3 c,int seg=18) {
    cyl(m,T(p),0,end-p.z,radius,c,seg,.0007f,.22f);
}
void strut(MeshBuilder& m,Vec3 a,Vec3 b,float r,Vec3 c) {
    cyl(m,basisZ(a,b-a),0,length(b-a),r,c,12,.001f,.24f);
}
void ring(MeshBuilder& m,Vec3 p,float outer,float inner,float depth,Vec3 c,int seg=24) {
    // Model the bore/peep as an annulus; neither end is capped across the hole.
    seg=dseg(seg,12);
    for(int i=0;i<seg;i++) {
        float a=2*PI*i/seg,b=2*PI*(i+1)/seg,h=depth*.5f;
        auto pt=[&](float r,float q,float z){return p+Vec3(r*std::cos(q),r*std::sin(q),z);};
        auto quad=[&](Vec3 a,Vec3 b,Vec3 c0,Vec3 d,Vec3 n){
            unsigned base=(unsigned)m.vertices.size();
            m.vertices.push_back({a,n,{0,0},c});m.vertices.push_back({b,n,{1,0},c});
            m.vertices.push_back({c0,n,{1,1},c});m.vertices.push_back({d,n,{0,1},c});
            addTriFix(m,base,base+1,base+2);addTriFix(m,base,base+2,base+3);
        };
        Vec3 n(std::cos((a+b)*.5f),std::sin((a+b)*.5f),0);
        quad(pt(outer,a,-h),pt(outer,b,-h),pt(inner,b,-h),pt(inner,a,-h),{0,0,-1});
        quad(pt(outer,b,h),pt(outer,a,h),pt(inner,a,h),pt(inner,b,h),{0,0,1});
        quad(pt(outer,a,h),pt(outer,b,h),pt(outer,b,-h),pt(outer,a,-h),n);
        quad(pt(inner,b,h),pt(inner,a,h),pt(inner,a,-h),pt(inner,b,-h),-n);
    }
}
void bore(MeshBuilder& m,float x,float y,float muzzle,float breech,float outer,float inner,Vec3 c) {
    extrude(m,T(x,y,0),{Sec(muzzle,outer*.97f,outer*.97f),Sec(muzzle+.003f,outer,outer),
        Sec(breech,outer*1.10f,outer*1.10f)},24,c,.24f,false,false);
    ring(m,{x,y,muzzle+.001f},outer*.97f,inner,.002f,edge);
    ring(m,{x,y,muzzle+.022f},inner*1.03f,inner*.97f,.042f,recess);
    // The shadowed bore ends well behind the crown, never on its front plane.
    cyl(m,T(x,y,0),muzzle+.045f,muzzle+.047f,inner,recess,20);
}
void pin(MeshBuilder& m,Vec3 p,float radius=.0035f) {
    float s=p.x<0?-1.f:1.f;
    cyl(m,basisZ(p,{s,0,0}),0,.0012f,radius,edge,12,.0002f,.15f);
    block(m,p+Vec3(s*.0013f,0,0),{.0006f,.0008f,radius*1.30f},recess,.0001f);
}
void guard(MeshBuilder& m,float y,float z,float wide=.012f) {
    for(float side:{-1.f,1.f}) {
        tube(m,{{side*wide,y,z-.035f},{side*wide,y-.029f,z-.041f},{side*wide,y-.048f,z-.020f},
            {side*wide,y-.046f,z+.028f},{side*wide,y-.010f,z+.041f}},
            {.0026f,.0026f,.0026f,.0026f,.0026f},steel,8);
    }
    block(m,{0,y-.046f,z},{wide*2,.004f,.045f},steel,.0006f);
    tube(m,{{0,y,z-.012f},{0,y-.018f,z-.016f},{0,y-.030f,z-.008f}},
        {.003f,.003f,.002f},edge,10);
}
void grip(MeshBuilder& m,Vec3 p,Vec3 c,float rake=.24f,float height=.145f) {
    Mat4 x=T(p)*RX(-rake);
    pillow(m,x,{.045f,height,.058f},c,.005f,4.3f,16);
    for(int s:{-1,1})for(int i=0;i<5;i++) {
        Vec3 q=x.transformPoint({s*.023f,-height*.31f+i*height*.13f,.002f});
        block(m,q,{.0018f,.004f,.043f},c*.72f,.0004f,RX(-rake));
    }
    pillow(m,x*T(0,-height*.48f,0),{.049f,.010f,.063f},rubber,.002f,5,16);
}
void rail(MeshBuilder& m,float rear,float front,float y,float width=.044f) {
    block(m,{0,y-.004f,(front+rear)*.5f},{width,.009f,rear-front},steel,.0006f);
    int count=(int)((rear-front)/.022f);
    for(int i=0;i<count;i++)block(m,{0,y+.003f,front+.011f+i*.022f},{width+.008f,.006f,.009f},steel,.0005f);
}
void irons(MeshBuilder& m,float y,float rear,float front,bool peep=true) {
    block(m,{0,y-.026f,rear},{.050f,.011f,.030f},steel);
    if(peep) {
        ring(m,{0,y,rear},.0145f,.010f,.007f,steel,24);
        block(m,{0,y-.015f,rear},{.014f,.017f,.009f},steel,.0005f);
        for(int s:{-1,1})block(m,{s*.025f,y-.007f,rear},{.006f,.031f,.022f},steel);
    } else {
        // Wide open U notch: aiming down these sights never fills the screen.
        block(m,{0,y-.013f,rear},{.040f,.005f,.016f},steel,.0005f);
        for(int s:{-1,1})block(m,{s*.013f,y-.005f,rear},{.010f,.012f,.012f},steel,.0005f);
    }
    block(m,{0,y-.032f,front},{.041f,.012f,.033f},steel);
    block(m,{0,y-.012f,front},{.0037f,.024f,.009f},black,.0003f);
    for(int s:{-1,1})block(m,{s*.021f,y-.009f,front},{.004f,.032f,.020f},steel,.0006f,RZ(s*-.12f));
}
void port(MeshBuilder& m,Vec3 p,float len) {
    block(m,p,{.0018f,.023f,len},recess,.002f);
    block(m,p+Vec3(.0012f,-.015f,0),{.003f,.006f,len+.008f},steel,.0008f);
}
void vents(MeshBuilder& m,float x,float y,float front,int count,float gap,Vec3 c=black) {
    for(int s:{-1,1})for(int i=0;i<count;i++)
        block(m,{s*x,y,front+i*gap},{.0016f,.012f,.024f},c,.002f);
}
void stockWood(MeshBuilder& m,float gripZ,float buttZ,Vec3 c,float cheek=.015f) {
    // Continuous shaped wrist, cheek comb and flared butt rather than boxes.
    shape(m,{Sec(gripZ,.022f,.031f,0,-.035f,3),Sec(gripZ+.055f,.027f,.032f,0,-.050f,3),
        Sec(gripZ+.12f,.032f,.046f,0,-.051f,3),Sec(buttZ-.08f,.039f,.079f,0,-.060f+cheek,3.5f),
        Sec(buttZ-.012f,.040f,.091f,0,-.068f+cheek,3.7f),Sec(buttZ,.037f,.088f,0,-.068f+cheek,3.7f)},c,20);
}
void pad(MeshBuilder& m,float z,float y,float width=.079f,float height=.182f) {
    block(m,{0,y,z},{width,height,.018f},rubber,.005f);
    for(int j=0;j<8;j++)block(m,{0,y-height*.36f+j*height*.102f,z+.010f},{width*.84f,.003f,.002f},black,.0002f);
}

void kestrel(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    shape(M,{Sec(-.31f,.031f,.037f,0,.012f,6),Sec(-.38f,.036f,.041f,0,.012f,6),
        Sec(-.69f,.033f,.038f,0,.012f,6),Sec(-.77f,.027f,.027f,0,.012f,5)},blue);
    block(P,{0,-.039f,-.46f},{.067f,.070f,.29f},polymer,.004f);
    grip(P,{0,-.107f,-.395f},polymer,.24f,.148f);
    guard(M,-.030f,-.46f);
    block(B,{0,-.080f,-.53f},{.058f,.050f,.080f},black,.003f);
    shape(P,{Sec(-.61f,.033f,.034f,0,-.009f,6),Sec(-.65f,.035f,.036f,0,-.009f,6),
        Sec(-.80f,.031f,.029f,0,-.009f,6),Sec(-.82f,.025f,.024f,0,-.009f,6)},polymer);
    vents(B,.035f,.002f,-.79f,5,.035f);
    for(int s:{-1,1})strut(M,{s*.024f,.009f,-.32f},{s*.024f,-.004f,.006f},.010f,steel);
    shape(P,{Sec(-.245f,.020f,.020f,0,.002f,4),Sec(-.17f,.028f,.030f,0,-.004f,4),Sec(-.04f,.030f,.040f,0,-.018f,4),Sec(.014f,.030f,.052f,0,-.030f,4)},polymer,18);
    shape(M,{Sec(-.77f,.029f,.031f,0,.008f,4),Sec(-.80f,.030f,.032f,0,.008f,4),Sec(-.875f,.025f,.027f,0,.008f,4)},blue,18);
    vents(B,.0292f,.012f,-.86f,3,.030f);
    pad(B,.023f,-.040f,.066f,.153f);
    bore(M,0,.012f,-.94f,-.77f,.0138f,.0063f,steel);
    ring(M,{0,.012f,-.905f},.019f,.014f,.041f,blue);
    for(int s:{-1,1})for(int i=0;i<3;i++)block(B,{s*.0191f,.012f,-.92f+i*.010f},{.001f,.009f,.005f},recess,.0001f);
    rail(M,-.32f,-.80f,.057f);irons(M,.105f,-.35f,-.84f);
    port(B,{.037f,.020f,-.438f},.087f);
    for(int s:{-1,1})for(float z:{-.355f,-.565f,-.746f})pin(M,{s*.035f,-.019f,z});
    block(M,{-.037f,-.030f,-.407f},{.007f,.006f,.031f},edge,.001f,RX(.25f));
}

void trident(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    const Vec3 olive(.215f,.25f,.205f);
    shape(P,{Sec(.010f,.031f,.060f,0,-.012f,5),Sec(-.09f,.035f,.064f,0,-.012f,5),
        Sec(-.34f,.038f,.060f,0,-.006f,5),Sec(-.59f,.034f,.040f,0,.003f,5),
        Sec(-.83f,.030f,.033f,0,.003f,5)},olive,20);
    pad(B,.018f,-.012f,.063f,.124f);
    block(M,{0,.037f,-.42f},{.061f,.041f,.66f},steel,.002f);
    // Elevated carry handle has open daylight under the rail and open sights.
    for(float z:{-.25f,-.71f})block(M,{0,.079f,z},{.035f,.047f,.039f},steel,.002f,RX(z<-.5f?-.15f:.15f));
    rail(M,-.20f,-.79f,.105f,.036f);
    grip(P,{0,-.105f,-.53f},olive,.18f,.147f);
    guard(M,-.033f,-.593f,.014f);
    block(P,{0,-.075f,-.27f},{.067f,.046f,.095f},olive,.003f);
    block(B,{0,-.100f,-.27f},{.061f,.007f,.086f},black,.001f);
    // Molded fingerstop and vented fore-end are distinct from the rear magazine.
    block(B,{0,-.028f,-.76f},{.060f,.025f,.16f},polymer,.004f);
    block(P,{0,-.047f,-.85f},{.054f,.036f,.028f},olive,.003f);
    vents(B,.033f,.011f,-.83f,6,.030f);
    bore(M,0,.012f,-1.03f,-.82f,.014f,.0048f,steel);
    ring(M,{0,.012f,-1.008f},.021f,.014f,.040f,steel);
    irons(M,.132f,-.25f,-.82f);
    port(B,{.041f,.018f,-.23f},.100f);
    for(int s:{-1,1})for(float z:{-.09f,-.34f,-.55f,-.78f})pin(M,{s*.039f,-.020f,z});
    block(M,{-.040f,-.031f,-.49f},{.005f,.011f,.025f},edge,.001f);
    block(B,{0,.056f,-.11f},{.075f,.013f,.17f},polymer,.003f);
}

void atlas(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    shape(M,{Sec(-.30f,.032f,.033f,0,.016f,6),Sec(-.34f,.038f,.043f,0,.016f,6),
        Sec(-.67f,.038f,.043f,0,.016f,6),Sec(-.73f,.031f,.032f,0,.016f,6)},steel);
    block(P,{0,-.037f,-.50f},{.070f,.069f,.34f},fde,.003f);
    grip(B,{0,-.115f,-.43f},polymer,.25f,.156f);guard(M,-.037f,-.497f);
    block(P,{0,-.084f,-.59f},{.069f,.050f,.108f},fde,.003f);
    // Octagonal free-floating handguard; dark recessed M-LOK openings on both faces.
    shape(P,{Sec(-.69f,.039f,.040f,0,.010f,6),Sec(-.74f,.040f,.041f,0,.010f,6),
        Sec(-1.04f,.036f,.036f,0,.010f,6),Sec(-1.06f,.031f,.031f,0,.010f,6)},fde,16);
    vents(B,.0403f,.015f,-1.02f,8,.039f);
    vents(B,.034f,-.020f,-1.02f,7,.044f);
    rail(M,-.31f,-1.055f,.065f);
    rod(M,{0,.008f,-.32f},-.065f,.020f,steel);
    shape(P,{Sec(-.18f,.036f,.035f,0,.002f,5),Sec(-.09f,.042f,.048f,0,-.008f,5),
        Sec(.010f,.032f,.064f,0,-.028f,5),Sec(.025f,.030f,.062f,0,-.028f,5)},fde,18);
    block(B,{0,.036f,-.04f},{.074f,.015f,.17f},polymer,.004f);
    pad(B,.032f,-.028f,.064f,.128f);
    bore(M,0,.012f,-1.22f,-1.04f,.016f,.0065f,steel);
    ring(M,{0,.012f,-1.195f},.024f,.016f,.045f,steel);
    for(int s:{-1,1})for(int i=0;i<3;i++)block(B,{s*.024f,.012f,-1.21f+i*.012f},{.0015f,.013f,.006f},recess,.0003f);
    irons(M,.108f,-.34f,-1.02f);port(B,{.039f,.024f,-.455f},.102f);
    for(int s:{-1,1})for(float z:{-.335f,-.55f,-.69f,-1.045f})pin(M,{s*.040f,-.016f,z},.004f);
    block(M,{-.040f,-.024f,-.433f},{.007f,.008f,.030f},edge,.001f);
    block(B,{.041f,-.040f,-.55f},{.006f,.013f,.014f},black,.001f);
}

void frontier(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    shape(M,{Sec(-.35f,.026f,.035f,0,.003f,5),Sec(-.40f,.031f,.041f,0,.003f,5),
        Sec(-.59f,.031f,.041f,0,.003f,5),Sec(-.64f,.021f,.026f,0,.012f,5)},blue,18);
    // Slim straight-wrist stock: it swings past the eye during the reload, so it stays shallow and short.
    shape(P,{Sec(-.36f,.020f,.029f,0,-.033f,3),Sec(-.305f,.022f,.027f,0,-.048f,3),Sec(-.22f,.025f,.035f,0,-.052f,3),
        Sec(-.09f,.027f,.048f,0,-.060f,3.4f),Sec(-.015f,.028f,.056f,0,-.066f,3.6f),Sec(-.005f,.026f,.053f,0,-.066f,3.6f)},walnut,20);
    pad(B,.002f,-.066f,.054f,.110f);
    shape(P,{Sec(-.65f,.022f,.022f,0,-.007f,3),Sec(-.70f,.029f,.027f,0,-.010f,3),
        Sec(-.91f,.028f,.026f,0,-.009f,3),Sec(-.97f,.023f,.021f,0,-.006f,3)},walnut,20);
    bore(M,0,.012f,-1.23f,-.61f,.0137f,.0065f,blue);
    rod(M,{0,-.018f,-1.19f},-.62f,.011f,blue);
    for(float z:{-.687f,-.962f,-1.157f}) {
        ring(M,{0,.012f,z},.016f,.0138f,.018f,steel);
        block(M,{0,-.013f,z},{.037f,.031f,.018f},steel,.003f);
    }
    // Deep U notch and brass blade match the classic low sightline.
    irons(M,.068f,-.55f,-1.13f,false);
    block(M,{0,.064f,-1.13f},{.0036f,.007f,.009f},brass,.0003f);
    block(B,{.032f,-.006f,-.52f},{.0015f,.014f,.063f},recess,.004f);
    block(M,{.0332f,-.005f,-.515f},{.002f,.009f,.050f},blue,.002f);
    for(int s:{-1,1})for(float z:{-.394f,-.458f,-.59f})pin(M,{s*.032f,-.012f,z});
    for(int s:{-1,1})pin(M,{s*.027f,-.041f,-.29f},.0045f);
    tube(M,{{0,.030f,-.37f},{0,.054f,-.355f},{0,.056f,-.34f}},
        {.007f,.006f,.008f},steel,10); // exposed hammer
    tube(M,{{0,-.028f,-.468f},{0,-.051f,-.471f},{0,-.072f,-.455f}},
        {.003f,.003f,.002f},edge,10);
    // Diamond checkering is actual low profile relief on the wrist panels.
    for(int s:{-1,1})for(int j=0;j<5;j++)
        block(P,{s*.029f,-.050f,-.31f+j*.017f},{.001f,.041f,.002f},darkWood,.0002f,RX(.45f));
}

void coach(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    // A slim field stock that drops away from the eye and ends well short of the camera.
    shape(P,{Sec(-.35f,.019f,.027f,0,-.031f,3),Sec(-.295f,.021f,.026f,0,-.047f,3),Sec(-.23f,.023f,.033f,0,-.056f,3),
        Sec(-.12f,.026f,.046f,0,-.070f,3.4f),Sec(-.055f,.027f,.055f,0,-.078f,3.6f),Sec(-.045f,.025f,.052f,0,-.078f,3.6f)},walnut,20);
    pad(B,-.038f,-.078f,.052f,.108f);
    shape(M,{Sec(-.34f,.021f,.030f,0,-.001f,5),Sec(-.40f,.034f,.035f,0,-.001f,5),
        Sec(-.55f,.037f,.036f,0,-.001f,5),Sec(-.565f,.035f,.033f,0,-.001f,5)},blue,20);
    guard(M,-.033f,-.423f,.014f);
    tube(M,{{.005f,-.033f,-.444f},{.005f,-.052f,-.448f},{.005f,-.069f,-.44f}},
        {.0025f,.0025f,.002f},edge,10);
    block(M,{0,.042f,-.40f},{.013f,.006f,.065f},steel,.001f,RY(.21f));
    // Tang safety, hinge pins and engraved sideplates give the breech definition.
    block(B,{0,.039f,-.353f},{.012f,.005f,.022f},black,.001f);
    for(int s:{-1,1}) {
        pin(M,{s*.037f,-.022f,-.56f},.008f);
        block(M,{s*.0362f,.004f,-.46f},{.002f,.036f,.108f},steel,.006f);
        for(int i=0;i<4;i++)block(M,{s*.0377f,.005f,-.49f+i*.020f},{.0007f,.022f,.0013f},edge*.66f,.0002f,RX(.4f));
        pin(M,{s*.0377f,.004f,-.425f},.003f);
    }
    // A wide shallow rear notch lines up with the action assembly's bead.
    for(int s:{-1,1})block(M,{s*.013f,.055f,-.43f},{.012f,.008f,.014f},steel,.0006f);
}

void marshal(MeshBuilder* b) {
    auto& M=b[VMM_METAL];auto& P=b[VMM_TAN];auto& B=b[VMM_BLACK];
    // Open frame surrounds a separate six-chamber cylinder, never a solid box.
    shape(M,{Sec(-.154f,.022f,.033f,0,.006f,5),Sec(-.20f,.026f,.037f,0,.006f,5),
        Sec(-.247f,.026f,.032f,0,.006f,5)},blue,18);
    block(M,{0,.055f,-.293f},{.045f,.014f,.117f},blue,.002f);
    block(M,{0,-.031f,-.290f},{.032f,.014f,.112f},blue,.002f);
    block(M,{0,.014f,-.353f},{.046f,.069f,.024f},blue,.003f);
    strut(M,{0,-.025f,-.295f},{0,-.025f,-.354f},.008f,steel);
    strut(M,{0,-.025f,-.354f},{0,.009f,-.354f},.007f,steel);
    bore(M,0,.038f,-.56f,-.35f,.0155f,.0058f,blue);
    // Full underlug, low top rib and raised front blade.
    shape(M,{Sec(-.361f,.018f,.018f,0,.010f,5),Sec(-.50f,.016f,.017f,0,.010f,5),
        Sec(-.551f,.014f,.015f,0,.010f,5)},blue,16);
    block(M,{0,.055f,-.446f},{.018f,.006f,.195f},steel,.001f);
    grip(P,{0,-.105f,-.185f},walnut,.33f,.155f);
    for(int s:{-1,1}) {
        pin(M,{s*.0245f,-.103f,-.184f},.0043f);
        block(M,{s*.027f,.009f,-.213f},{.006f,.013f,.022f},steel,.002f);
    }
    guard(M,-.023f,-.258f,.012f);
    tube(M,{{0,.027f,-.167f},{0,.054f,-.157f},{0,.063f,-.147f}},
        {.007f,.006f,.008f},edge,10);
    for(int i=0;i<4;i++)block(M,{0,.065f,-.153f+i*.004f},{.014f,.0015f,.001f},blue,.0001f);
    irons(M,.086f,-.19f,-.51f,false);
    // A red insert is on the blade itself, not an obstructing glowing optic.
    block(B,{0,.081f,-.503f},{.004f,.007f,.0015f},{.45f,.095f,.025f},.0002f);
}

void cartridge(MeshBuilder& m,Vec3 p,float radius,float length0,bool shell=false) {
    cyl(m,T(p),-.006f,length0,radius,shell?Vec3(.35f,.065f,.055f):brass,16,.0004f,.15f);
    cyl(m,T(p),length0-.009f,length0+.002f,radius*1.06f,brass,16,.0005f,.15f);
    if(!shell)extrude(m,T(p),{Sec(-.006f,radius*.87f,radius*.87f),Sec(-.022f,radius*.73f,radius*.73f),
        Sec(-.027f,radius*.18f,radius*.18f)},16,{.49f,.31f,.19f},.15f,true,true);
}
void boxMag(MeshBuilder& m,int w) {
    float width=w==W_KESTREL?.023f:w==W_ATLAS?.030f:.026f;
    float depth=w==W_KESTREL?.032f:w==W_ATLAS?.047f:.041f;
    float bottom=w==W_ATLAS?-.096f:-.125f;
    std::vector<Ring> rings;
    for(int j=0;j<=6;j++) {
        float f=j/6.f;Ring r;r.c={0,lerpf(.080f,bottom,f),-.014f*f*f};
        r.u={1,0,0};r.v={0,0,1};r.a=width;r.b=depth;r.n=5; rings.push_back(r);
    }
    loftRings(m,rings,16,w==W_TRIDENT?polymer:steel,.24f);
    block(m,{0,bottom,-.014f},{width*2+.005f,.010f,depth*2+.006f},black,.002f);
    for(int s:{-1,1})for(int i=-1;i<=1;i++) {
        block(m,{s*(width+.0005f),(bottom+.065f)*.5f,i*depth*.55f-.004f},
            {.0015f,.135f,.003f},black,.0005f,RX(-.06f));
    }
    if(w==W_TRIDENT)for(int s:{-1,1}) {
        block(m,{s*(width+.001f),-.022f,.006f},{.0016f,.075f,.021f},recess,.002f);
        for(int j=0;j<4;j++)block(m,{s*(width+.002f),.005f-j*.017f,.006f},{.0008f,.005f,.017f},brass*.55f,.001f);
    }
    cartridge(m,{0,.074f,0},.005f,.027f);
}

void cylinderFace(MeshBuilder& m,float z,bool rear) {
    // Six disk sectors, each triangulated around a real chamber hole. The face
    // is a continuous steel plate, not six disconnected washers or capped bores.
    auto cross2=[](Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;};
    for(int chamber=0;chamber<6;chamber++) {
        const float a=PI*.5f+chamber*PI/3;
        Vec2 c(std::cos(a)*.029f,std::sin(a)*.029f);
        auto rim=[&](float angle) {
            Vec2 d(std::cos(angle),std::sin(angle));
            float cd=c.x*d.x+c.y*d.y;
            float reach=-cd+std::sqrt(cd*cd+.037f*.037f-.029f*.029f);
            for(float side:{-1.f,1.f}) {
                float e=a+side*PI/6;Vec2 v(std::cos(e),std::sin(e));
                float denominator=cross2(d,v);
                if(std::fabs(denominator)>.00001f) {
                    float t=-cross2(c,v)/denominator;
                    Vec2 hit(c.x+d.x*t,c.y+d.y*t);
                    if(t>.00001f&&hit.x*v.x+hit.y*v.y>=-.00001f)reach=std::min(reach,t);
                }
            }
            return Vec3(c.x+d.x*reach,.009f+c.y+d.y*reach,z);
        };
        auto hole=[&](float angle){return Vec3(c.x+std::cos(angle)*.0064f,.009f+c.y+std::sin(angle)*.0064f,z);};
        for(int j=0;j<36;j++) {
            float p=j*2*PI/36,q=(j+1)*2*PI/36;unsigned base=(unsigned)m.vertices.size();
            for(Vec3 point:{hole(p),rim(p),rim(q),hole(q)})
                m.vertices.push_back({point,{0,0,rear?1.f:-1.f},{point.x*10,point.y*10},steel});
            addTriFix(m,base,base+1,base+2);addTriFix(m,base,base+2,base+3);
        }
    }
}
} // namespace

Vec3 evolutionMagazineSeat(int w) {
    switch(w) {
    case W_KESTREL:return {0,-.15f,-.53f};
    case W_TRIDENT:return {0,-.15f,-.27f};
    case W_ATLAS:return {0,-.155f,-.59f};
    default:return {};
    }
}

void buildEvolutionWeapon(int w,MeshBuilder* b) {
    switch(w) {
    case W_KESTREL:kestrel(b);break;
    case W_TRIDENT:trident(b);break;
    case W_ATLAS:atlas(b);break;
    case W_FRONTIER:frontier(b);break;
    case W_COACH:coach(b);break;
    case W_MARSHAL:marshal(b);break;
    default:break;
    }
}

void buildEvolutionAction(MeshBuilder& m,int w) {
    if(w==W_KESTREL||w==W_TRIDENT||w==W_ATLAS) {
        float z=w==W_TRIDENT?-.23f:w==W_ATLAS?-.455f:-.438f;
        float x=w==W_KESTREL?.038f:.042f;
        block(m,{x,.020f,z},{.006f,.019f,.061f},edge,.001f);
        Vec3 charging=w==W_TRIDENT?Vec3(-.052f,.044f,-.60f):
            w==W_ATLAS?Vec3(-.056f,.022f,-.47f):Vec3(-.052f,.026f,-.46f);
        block(m,charging,{.031f,.014f,.020f},steel,.002f);
        for(int j=0;j<3;j++)block(m,charging+Vec3(-.013f,0,-.007f+j*.006f),
            {.001f,.014f,.0015f},black,.0001f);
    } else if(w==W_FRONTIER) {
        // This entire lever loop rotates about the front receiver pin.
        for(int s:{-1,1})tube(m,{{s*.012f,-.025f,-.52f},{s*.012f,-.085f,-.53f},
            {s*.012f,-.117f,-.494f},{s*.012f,-.121f,-.40f},{s*.012f,-.099f,-.347f},
            {s*.012f,-.060f,-.354f},{s*.012f,-.041f,-.40f}},
            {.0035f,.0035f,.0035f,.0035f,.0035f,.0035f,.0035f},blue,10);
        block(m,{0,-.120f,-.443f},{.028f,.006f,.085f},steel,.002f);
        pin(m,{.032f,-.025f,-.52f},.006f);
    } else if(w==W_COACH) {
        // Both bores, rib, fore-end and extractor open as one hinged assembly.
        for(float x:{-.024f,.024f}) {
            bore(m,x,.012f,-1.08f,-.55f,.022f,.017f,blue);
            ring(m,{x,.012f,-.556f},.023f,.017f,.012f,steel);
        }
        block(m,{0,.036f,-.815f},{.017f,.008f,.526f},steel,.001f);
        for(int i=0;i<15;i++)block(m,{0,.0405f,-1.04f+i*.029f},{.015f,.001f,.002f},black,.0002f);
        shape(m,{Sec(-.60f,.039f,.024f,0,-.018f,4),Sec(-.67f,.044f,.030f,0,-.022f,4),
            Sec(-.84f,.040f,.027f,0,-.021f,4),Sec(-.91f,.026f,.015f,0,-.018f,3)},walnut,20);
        for(int s:{-1,1})for(int j=0;j<8;j++)block(m,{s*.040f,-.023f,-.68f-j*.021f},
            {.001f,.030f,.0015f},darkWood,.0002f,RX(.55f));
        block(m,{0,-.041f,-.70f},{.021f,.004f,.050f},steel,.002f);
        rod(m,{0,.053f,-.996f},-.986f,.006f,brass,16);
        block(m,{0,-.022f,-.557f},{.040f,.015f,.022f},steel,.002f);
    } else if(w==W_MARSHAL) {
        // Six fluted chambers with separate recessed mouths, and a visible crane.
        // Rings run around the real cylinder axis (Z), so the chambers open sideways.
        const Vec3 center(0,.009f,-.295f);
        const int seg=72;
        // Explicit angular cross section cuts the six characteristic flutes.
        for(int k=0;k<3;k++) {
            float z=k==0?-.250f:k==1?-.257f:-.338f;
            for(int j=0;j<seg;j++) {
                float a=2*PI*j/seg,bb=2*PI*(j+1)/seg;
                auto radius=[](float a,float z){float flute=(z<-.251f&&z>-.342f)?1.f:0.f;
                    return .037f-.0035f*flute*std::pow(std::max(0.f,std::cos(a*6)),4.f);};
                float za=z,zb=k==0?-.257f:k==1?-.338f:-.343f;
                Vec3 p0=center+Vec3(std::cos(a)*radius(a,za),std::sin(a)*radius(a,za),za-center.z);
                Vec3 p1=center+Vec3(std::cos(bb)*radius(bb,za),std::sin(bb)*radius(bb,za),za-center.z);
                Vec3 p2=center+Vec3(std::cos(bb)*radius(bb,zb),std::sin(bb)*radius(bb,zb),zb-center.z);
                Vec3 p3=center+Vec3(std::cos(a)*radius(a,zb),std::sin(a)*radius(a,zb),zb-center.z);
                Vec3 n=normalize(Vec3(std::cos((a+bb)*.5f),std::sin((a+bb)*.5f),0));
                unsigned q=(unsigned)m.vertices.size();
                for(Vec3 p:{p0,p1,p2,p3})m.vertices.push_back({p,n,{a,.2f*(p.z+.35f)},blue});
                addTriFix(m,q,q+1,q+2);addTriFix(m,q,q+2,q+3);
            }
        }
        cylinderFace(m,-.250f,true);cylinderFace(m,-.343f,false);
        for(int i=0;i<6;i++) {
            float a=PI*.5f+2*PI*i/6;Vec3 p=center+Vec3(std::cos(a)*.029f,std::sin(a)*.029f,0);
            ring(m,{p.x,p.y,-.341f},.0065f,.0063f,.004f,steel,18);
            ring(m,{p.x,p.y,-.252f},.0065f,.0063f,.004f,steel,18);
            cyl(m,T(p.x,p.y,0),-.263f,-.260f,.006f,brass,14);
            ring(m,{p.x,p.y,-.327f},.0064f,.0059f,.026f,recess,14);
        }
        rod(m,{0,.009f,-.350f},-.244f,.009f,steel);
        rod(m,{0,.009f,-.352f},-.423f,.004f,edge);
    }
}

void buildEvolutionMagazine(MeshBuilder& m,int w) {
    if(w==W_KESTREL||w==W_TRIDENT||w==W_ATLAS)boxMag(m,w);
    else if(w==W_FRONTIER)cartridge(m,{},.006f,.050f);
    else if(w==W_COACH)for(float x:{-.024f,.024f})cartridge(m,{x,0,0},.0145f,.056f,true);
    else if(w==W_MARSHAL) {
        for(int i=0;i<6;i++) {
            float a=PI*.5f+2*PI*i/6;cartridge(m,{std::cos(a)*.029f,std::sin(a)*.029f,0},.0058f,.026f);
        }
        cyl(m,Mat4(),.032f,.040f,.037f,black,24,.002f);
        cyl(m,Mat4(),.040f,.056f,.011f,steel,16,.001f);
    }
}

void buildEvolutionComplete(int w,MeshBuilder* slots) {
    buildEvolutionWeapon(w,slots);buildEvolutionAction(slots[VMM_METAL],w);
    if(w==W_KESTREL||w==W_TRIDENT||w==W_ATLAS) {
        MeshBuilder mag;buildEvolutionMagazine(mag,w);auto& out=slots[VMM_BLACK];
        unsigned base=(unsigned)out.vertices.size();Vec3 seat=evolutionMagazineSeat(w);
        for(auto v:mag.vertices){v.pos+=seat;out.vertices.push_back(v);}
        for(auto i:mag.indices)out.indices.push_back(base+i);
    }
}
