// Rifles, SMGs and shotguns of the arsenal that are carried in both hands without a bipod.
// Shapes are cut from side profiles (slab) and cross-sections (prism) so receivers, magazine
// wells, stocks and ports read as separate machined or moulded pieces from behind the gun.
#include "arsenal_art.h"
#include <algorithm>
#include <stdexcept>
using namespace arsenal_art;
namespace {
struct P2 {float z,y;};   // side profile: z along the bore (muzzle is negative), y up
using Outline=std::vector<P2>;

// Colours below are the tones seen on the gun. appendArsenalPart lifts dark tones, so undo that here.
Vec3 ink(float r,float g,float b) {
    const Vec3 c(r,g,b);const float light=r*.30f+g*.59f+b*.11f;
    return light<.414f?c*(1.f/2.3f):light<.45f?c*(.45f/light):c;
}
const Vec3 black=ink(.13f,.135f,.145f),charcoal=ink(.20f,.21f,.225f),gunmetal=ink(.27f,.285f,.305f),
    slate=ink(.34f,.36f,.385f),bright=ink(.52f,.54f,.56f),hole=ink(.035f,.038f,.042f),
    earth=ink(.43f,.345f,.235f),olive=ink(.245f,.27f,.175f),ash=ink(.39f,.405f,.41f),
    brass=ink(.62f,.47f,.20f),walnut=ink(.36f,.195f,.095f),
    shellRed=ink(.55f,.10f,.07f),ember=ink(.60f,.27f,.07f),rubberTone=ink(.09f,.093f,.10f);

void face(MeshBuilder& m,Vec3 a,Vec3 b,Vec3 c,Vec3 n,Vec3 color) {
    if(length2(cross(b-a,c-a))<1e-13f)return;
    const unsigned base=unsigned(m.vertices.size());
    for(Vec3 p:{a,b,c})m.vertices.push_back({p,n,{(p.z+p.x)/.3f,(p.y+p.x*.5f)/.3f},color});
    addTriFix(m,base,base+1,base+2);
}
// Straight-sided piece: the outline lies in the local z/y plane and is extruded over x = -half..half.
void slab(MeshBuilder& m,Outline p,float half,Vec3 color,float bevel=.003f,const Mat4& M=Mat4()) {
    const int n=int(p.size());float area=0;
    for(int i=0;i<n;i++){const P2 a=p[i],b=p[(i+1)%n];area+=a.z*b.y-b.z*a.y;}
    if(area<0)std::reverse(p.begin(),p.end());
    if(g_detail<.3f)bevel=0;
    auto side=[&](int i){P2 d{p[(i+1)%n].z-p[i].z,p[(i+1)%n].y-p[i].y};const float l=std::max(1e-6f,std::sqrt(d.z*d.z+d.y*d.y));return P2{d.y/l,-d.z/l};};
    Outline q=p;
    for(int i=0;i<n;i++){
        const P2 a=side((i+n-1)%n),b=side(i);const float k=std::min(2.f,1.f/std::max(.05f,1+a.z*b.z+a.y*b.y));
        q[i]={p[i].z-(a.z+b.z)*bevel*k,p[i].y-(a.y+b.y)*bevel*k};
    }
    auto at=[&](P2 v,float x){return M.transformPoint({x,v.y,v.z});};
    auto dir=[&](Vec3 v){return normalize(M.transformDir(v));};
    auto turn=[&](P2 a,P2 b,P2 c){return (b.z-a.z)*(c.y-a.y)-(b.y-a.y)*(c.z-a.z);};
    std::vector<int> left(n);for(int i=0;i<n;i++)left[i]=i;
    while(left.size()>2) {
        bool cut=false;const int count=int(left.size());
        for(int i=0;i<count&&!cut;i++) {
            const int a=left[(i+count-1)%count],b=left[i],c=left[(i+1)%count];const float bend=turn(p[a],p[b],p[c]);
            if(std::fabs(bend)<=1e-10f){left.erase(left.begin()+i);cut=true;continue;}
            if(bend<0)continue;
            bool inside=false;
            for(int k:left)if(k!=a&&k!=b&&k!=c&&turn(p[a],p[b],p[k])>=0&&turn(p[b],p[c],p[k])>=0&&turn(p[c],p[a],p[k])>=0)inside=true;
            if(inside)continue;
            for(int s:{-1,1})face(m,at(q[a],s*half),at(q[b],s*half),at(q[c],s*half),dir({float(s),0,0}),color);
            left.erase(left.begin()+i);cut=true;
        }
        if(!cut)break;
    }
    for(int i=0;i<n;i++) {
        const int j=(i+1)%n;const P2 o=side(i);const Vec3 rim=dir({0,o.y,o.z});const float x=half-bevel;
        const Vec3 a=at(p[i],-x),b=at(p[j],-x),c=at(p[j],x),d=at(p[i],x);
        face(m,a,b,c,rim,color);face(m,a,c,d,rim,color);
        if(bevel>0)for(int s:{-1,1}) {
            const Vec3 slope=dir({s*.7f,o.y*.7f,o.z*.7f}),e=at(p[i],s*x),f=at(p[j],s*x),g=at(q[j],s*half),h=at(q[i],s*half);
            face(m,e,f,g,slope,color);face(m,e,g,h,slope,color);
        }
    }
}
// Same piece extruded along the bore: the outline is the cross-section (first value = x, second = y).
void prism(MeshBuilder& m,const Outline& section,float z0,float z1,Vec3 color,float bevel=.002f) {
    slab(m,section,std::fabs(z1-z0)*.5f,color,bevel,T(0,0,(z0+z1)*.5f)*RY(PI*.5f));
}
void box(MeshBuilder& m,Vec3 p,Vec3 size,Vec3 color,float bevel=.0012f,const Mat4& turn=Mat4()) {
    const float z=size.z*.5f,y=size.y*.5f;bevel=std::min(bevel,std::min(size.x,std::min(size.y,size.z))*.3f);
    slab(m,{{-z,-y},{z,-y},{z,y},{-z,y}},size.x*.5f,color,bevel,T(p)*turn);
}
Outline octagon(float width,float bottom,float top,float cut,float lowCut=-1) {
    if(lowCut<0)lowCut=cut;const float w=width*.5f;
    return {{-w+lowCut,bottom},{w-lowCut,bottom},{w,bottom+lowCut},{w,top-cut},{w-cut,top},{-w+cut,top},{-w,top-cut},{-w,bottom+lowCut}};
}
void pin(MeshBuilder& m,int side,float x,float y,float z,float r=.0032f,Vec3 color=bright) {
    cyl(m,basisZ({side*(x-.001f),y,z},{float(side),0,0}),0,.0022f,r,color,12);
}
void rail(MeshBuilder& m,float y,float bottom,float z0,float z1,int lod,Vec3 color=charcoal,float width=.028f) {
    const float w=width*.5f;
    prism(m,{{-w*.62f,bottom},{w*.62f,bottom},{w*.62f,y-.006f},{w,y-.003f},{w*.80f,y},{-w*.80f,y},{-w,y-.003f},{-w*.62f,y-.006f}},z0,z1,color,0);
    if(lod>1)return;
    const float pitch=lod==0?.0165f:.033f;const int count=std::max(2,int(std::fabs(z0-z1)/pitch));
    for(int i=0;i<count;i++)box(m,{0,y+.0008f,lerpf(z0-.006f,z1+.006f,float(i)/(count-1))},{width*.98f,.0036f,pitch*.52f},color*1.18f,.0006f);
}
void slots(MeshBuilder& m,float x,float y,float z0,float z1,int count,float height,Vec3 color=hole,float fill=.66f) {
    const float pitch=(z1-z0)/count;
    for(int side:{-1,1})for(int i=0;i<count;i++)box(m,{side*x,y,z0+pitch*(i+.5f)},{.0016f,height,std::fabs(pitch)*fill},color,.0004f);
}
void pistolGrip(MeshBuilder& m,Vec3 at,float tilt,float width,float depth,Vec3 color,int lod,float length=.145f) {
    const Mat4 M=T(at)*RX(tilt)*RX(PI*.5f);const float w=width*.5f,d=depth*.5f,h=length*.5f;
    extrude(m,M,{Sec(-h-.008f,w*.80f,d*1.02f,0,.004f,3.2f),Sec(-h*.62f,w*.88f,d*.93f,0,.001f,3),Sec(-h*.15f,w,d*.98f,0,0,3),
        Sec(h*.40f,w*.97f,d*.93f,0,-.001f,3),Sec(h*.86f,w*.98f,d*1.03f,0,.001f,3.2f),Sec(h,w*.92f,d*.98f,0,.001f,3.2f)},20,color,.25f);
    if(lod<2)for(int side:{-1,1})for(int i=0;i<(lod==0?7:4);i++) {
        const float v=lod==0?-.040f+i*.013f:-.038f+i*.024f;
        box(m,M.transformPoint({side*(w*.985f),0,-v}),{.0024f,.0045f,d*1.15f},color*.62f,.0005f,RX(tilt));
    }
}
void triggerGroup(ArsenalModel& out,const ArsenalGeometry& g,Vec3 color=charcoal) {
    auto& m=arPart(out,"Trigger_Group",ARS_METAL).mesh;const float z=g.primaryGrip.z;
    for(int side:{-1,1})tube(m,{{side*.0085f,-.034f,z-.078f},{side*.0085f,-.070f,z-.074f},{side*.0085f,-.083f,z-.060f},{side*.0085f,-.085f,z+.002f},{side*.0085f,-.060f,z+.018f}},
        {.0032f,.0032f,.0034f,.0034f,.0032f},color,10);
    box(m,{0,-.0835f,z-.030f},{.020f,.0055f,.060f},color,.0015f);
    const Vec3 t=g.primaryGrip+Vec3(0,.04f,-.06f);
    tube(m,{t+Vec3(0,.045f,.002f),t+Vec3(0,.016f,-.006f),t+Vec3(0,.002f,-.002f),t+Vec3(0,-.008f,.006f)},{.0036f,.0036f,.0032f,.0026f},bright,10);
}
// Box magazine hanging from the magazine well; local origin is the seat used by the reload animation.
void boxMagazine(ArsenalModel& out,const ArsenalGeometry& g,float half,float depth,float length,float curve,Vec3 color,int lod,int ribs,Vec3 plate) {
    auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);auto& m=p.mesh;
    auto bend=[&](float y){const float u=clampf((-y+.02f)/(length+.02f),0,1);return -curve*u*u;};
    std::vector<Sec> s;for(float v:{-.105f,-.02f,length*.28f,length*.55f,length*.80f,length})s.push_back(Sec(v,half,depth,0,bend(-v),5.5f));
    extrude(m,RX(PI*.5f),s,20,color,.23f);
    if(lod<2)for(int side:{-1,1}) {
        for(int i=0;i<ribs;i++){const float y=-.030f-(length-.055f)*i/std::max(1,ribs-1);box(m,{side*(half+.0002f),y,bend(y)},{.0030f,.0055f,depth*1.55f},color*.72f,.0008f);}
        box(m,{side*(half+.0002f),-length*.45f,bend(-length*.45f)+depth*.62f},{.0028f,length*.72f,.0050f},color*1.22f,.0006f);
    }
    box(m,{0,-length-.004f,bend(-length)},{half*2.35f,.013f,depth*2.16f},plate,.003f);
}
void muzzle(ArsenalModel& out,const ArsenalGeometry& g,float radius,float inner,float length,Vec3 color,int lod,int ports,int sides=20) {
    auto& m=arPart(out,"Muzzle_Device",ARS_METAL).mesh;
    arRing(m,g.muzzle+Vec3(0,0,length*.5f),radius,inner,length,color,sides);
    arRing(m,g.muzzle+Vec3(0,0,.0020f),radius*.90f,inner*.98f,.0040f,bright,20);
    arRing(m,g.muzzle+Vec3(0,0,length-.004f),radius*1.08f,inner,.007f,color*.8f,20);
    if(lod<2)for(int i=0;i<ports;i++) {
        const float z=.012f+i*.0115f;
        for(int side:{-1,1})box(m,g.muzzle+Vec3(side*(radius-.0006f),0,z),{.0030f,radius*.95f,.0052f},hole,.0003f);
        box(m,g.muzzle+Vec3(0,radius-.0006f,z),{radius*.8f,.0030f,.0052f},hole,.0003f);
    }
}
void barrel(ArsenalModel& out,const ArsenalGeometry& g,float radius,float rear,float muzzleLength,Vec3 color) {
    auto& m=arPart(out,"Barrel_Outer",ARS_METAL).mesh;
    cyl(m,T(0,g.muzzle.y,0),g.muzzle.z+muzzleLength-.006f,rear,radius,color,24,.0006f,.24f);
}
// Folding iron sights: rear ghost ring and front post between two ears. The post ends just below the sight line.
void ironSights(MeshBuilder& m,const ArsenalGeometry& g,float base,float front,float frontBase,Vec3 color=charcoal,float opening=.0100f) {
    const float h=g.ironHeight,z=g.ironRearZ;
    box(m,{0,base+.004f,z},{.030f,.010f,.026f},color,.002f);
    const float neck=std::max(.006f,h-opening-.002f-base);
    box(m,{0,base+neck*.5f,z},{.011f,neck,.0080f},color,.001f);
    arRing(m,{0,h,z},opening+.0032f,opening,.0065f,color*.8f,24);
    pin(m,1,.0155f,base+.005f,z,.0045f,slate);
    box(m,{0,frontBase+.004f,front},{.028f,.010f,.024f},color,.002f);
    box(m,{0,(frontBase+h)*.5f-.001f,front},{.0034f,h-frontBase-.002f,.0045f},slate,.0004f);
    for(int side:{-1,1})slab(m,{{front-.007f,frontBase+.006f},{front+.007f,frontBase+.006f},{front+.004f,h-.001f},{front-.004f,h-.001f}},.0016f,color,.0004f,T(side*.0125f,0,0));
}
void pane(ArsenalModel& out,const ArsenalGeometry& g,int lod,float width,float low,float high,float z) {
    if(lod)return;
    auto& p=arPart(out,"Optic_Lens",ARS_GLASS);p.local=T(g.opticRail);const float w=width*.5f;
    p.mesh.vertices={{{-w,low,z},{0,0,1},{0,0},Vec3(1)},{{w,low,z},{0,0,1},{1,0},Vec3(1)},{{w,high,z},{0,0,1},{1,1},Vec3(1)},{{-w,high,z},{0,0,1},{0,1},Vec3(1)}};
    addTriFix(p.mesh,0,1,2);addTriFix(p.mesh,0,2,3);
}
// Micro tube dot, .044 above the rail like every arsenal optic.
void tubeDot(ArsenalModel& out,const ArsenalGeometry& g,int lod,Vec3 color=charcoal) {
    auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;const float y=g.opticAxisHeight;
    slab(m,{{-.026f,.001f},{.026f,.001f},{.024f,.010f},{.013f,y-.017f},{-.013f,y-.017f},{-.024f,.010f}},.0115f,color,.002f);
    box(m,{0,.005f,0},{.034f,.009f,.046f},color*.85f,.002f);
    box(m,{.0185f,.006f,0},{.006f,.010f,.016f},slate,.001f);
    arRing(m,{0,y,0},.0218f,.0190f,.056f,color,28);
    for(float z:{-.028f,.027f})arRing(m,{0,y,z},.0232f,.0190f,.007f,color*.75f,28);
    cyl(m,basisZ({.021f,y,-.004f},{1,0,0}),0,.0095f,.0078f,slate,14,.001f);
    cyl(m,basisZ({0,y+.021f,-.004f},{0,1,0}),0,.0060f,.0065f,color,14,.001f);
    arLens(out,g,lod,.0190f,.022f);
}
// Open holographic window with a thin protective hood.
void holoSight(ArsenalModel& out,const ArsenalGeometry& g,int lod,Vec3 color=charcoal) {
    auto& p=arPart(out,"Optic",ARS_METAL);p.local=T(g.opticRail);auto& m=p.mesh;const float y=g.opticAxisHeight;
    box(m,{0,.004f,-.002f},{.034f,.008f,.074f},color*.85f,.002f);
    slab(m,{{-.040f,.007f},{.036f,.007f},{.036f,.019f},{.004f,.021f},{-.040f,.021f}},.0185f,color,.0025f);
    for(int side:{-1,1})slab(m,{{-.030f,.018f},{.010f,.018f},{.002f,y+.019f},{-.030f,y+.019f}},.0016f,color,.0005f,T(side*.0222f,0,0));
    box(m,{0,y+.0200f,-.014f},{.046f,.0034f,.033f},color,.001f);
    for(int side:{-1,1})cyl(m,basisZ({side*.0180f,.0135f,.020f},{float(side),0,0}),0,.004f,.0050f,slate,12,.0006f);
    for(int i=0;i<2;i++)box(m,{-.007f+i*.014f,.0140f,.0365f},{.008f,.0050f,.002f},slate,.0004f);
    pane(out,g,lod,.0415f,.0205f,y+.0185f,-.020f);
}
void buttPad(ArsenalModel& out,float z,float low,float high,float width,int lod,float thick=.016f) {
    auto& m=arPart(out,"Stock_Pad",ARS_RUBBER).mesh;
    slab(m,{{z-thick,low+.002f},{z-.003f,low},{z,low+.008f},{z,high-.008f},{z-.003f,high},{z-thick,high-.002f}},width*.5f,rubberTone,.003f);
    if(lod==0)for(int i=0;i<6;i++)box(m,{0,lerpf(low+.016f,high-.016f,i/5.f),z},{width*.78f,.0040f,.0016f},rubberTone*.6f,.0003f);
}
void actionHandle(MeshBuilder& m,const ArsenalGeometry& g,float half) {
    const float side=g.charge.x<0?-1.f:1.f;
    box(m,g.charge,{.013f,.012f,.030f},slate,.002f);
    box(m,{(g.charge.x+side*(half-.006f))*.5f,g.charge.y,g.charge.z},{std::max(.008f,std::fabs(g.charge.x)-half+.012f),.0075f,.014f},gunmetal,.001f);
    box(m,{half+.0004f,g.eject.y,g.eject.z},{.0024f,.0150f,.050f},bright,.0006f);
}
void ejectionPort(MeshBuilder& m,const ArsenalGeometry& g,float half,Vec3 color) {
    box(m,{half-.0002f,g.eject.y,g.eject.z},{.0026f,.0250f,.074f},color*.7f,.0006f);
    box(m,{half+.0002f,g.eject.y,g.eject.z},{.0026f,.0190f,.064f},hole,.0004f);
    slab(m,{{g.eject.z+.037f,g.eject.y-.012f},{g.eject.z+.056f,g.eject.y-.010f},{g.eject.z+.040f,g.eject.y+.013f},{g.eject.z+.037f,g.eject.y+.013f}},.0040f,color,.001f,T(half+.001f,0,0));
}
// AR-pattern lower: magazine well, trigger housing and stock lug, narrower than the upper receiver.
void rifleLower(MeshBuilder& m,const ArsenalGeometry& g,float half,Vec3 color,int lod,float depth=.041f) {
    const float gz=g.primaryGrip.z,mz=g.magazineSeat.z,rear=g.stockJoint;
    slab(m,{{rear,.014f},{mz-depth-.008f,.014f},{mz-depth-.008f,-.030f},{mz+depth,-.030f},{gz+.030f,-.040f},{gz+.050f,-.030f},{rear+.004f,-.012f}},half,color,.003f);
    slab(m,{{mz-depth-.010f,.004f},{mz+depth+.004f,.004f},{mz+depth+.004f,-.052f},{mz+depth+.010f,-.064f},{mz-depth-.016f,-.064f},{mz-depth-.010f,-.052f}},half+.0035f,color*1.08f,.003f);
    if(lod<2)for(int side:{-1,1}) {
        for(int i=0;i<3;i++)box(m,{side*(half+.0036f),-.030f,mz-.022f+i*.022f},{.0018f,.034f,.0070f},color*.72f,.0004f);
        pin(m,side,half+.0005f,-.010f,gz-.045f);pin(m,side,half+.0005f,-.012f,gz+.012f);pin(m,side,half+.0005f,.004f,rear-.020f,.0042f);pin(m,side,half+.0040f,.000f,mz-depth+.004f,.0042f);
    }
    // Safety on the left, magazine catch on the right.
    cyl(m,basisZ({-half+.001f,-.018f,gz+.004f},{-1,0,0}),0,.0045f,.0065f,slate,12,.0006f);
    box(m,{-half-.0040f,-.0165f,gz-.006f},{.0040f,.0055f,.022f},slate,.001f,RX(.25f));
    box(m,{half+.0015f,-.016f,mz+depth+.016f},{.0050f,.0120f,.016f},slate,.001f);
}

ArsenalModel rifle(int number,int lod) {
    const auto& g=arsenalRifleGeometry(number);ArsenalModel out;out.parts.reserve(16);DetailScope detail(lod);
    const float rear=g.stockJoint,bore=g.muzzle.y,top=g.opticRail.y,gz=g.primaryGrip.z,mz=g.magazineSeat.z,nose=g.barrelJoint;
    if(number==2) {   // AR-02 Morrow: feather-weight carbine, trussed fore-end and open skeleton stock
        const float half=.0215f,front=-.655f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        prism(m,octagon(.043f,.006f,.056f,.012f,.004f),rear,front,ash*.85f,.003f);
        rifleLower(m,g,.0170f,charcoal,lod,.036f);ejectionPort(m,g,half,gunmetal);
        slab(m,{{rear+.006f,.030f},{rear-.030f,.030f},{rear-.030f,.046f},{rear+.006f,.046f}},.0175f,black,.002f);
        if(lod<2)for(int side:{-1,1}){box(m,{side*half,.032f,-.60f},{.0018f,.0045f,.085f},black,.0004f);box(m,{side*(half-.0004f),.014f,-.50f},{.0018f,.0030f,.28f},black,.0003f);}
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        for(float y:{.046f,-.012f})box(h,{0,y,(front+nose)*.5f},{y>0?.034f:.026f,.011f,front-nose+.012f},gunmetal,.003f);
        for(int side:{-1,1})for(int i=0;i<5;i++) {
            const float a=lerpf(front-.004f,nose+.010f,i/5.f),b=lerpf(front-.004f,nose+.010f,(i+1)/5.f);
            arStrut(h,{side*.0145f,-.010f,a},{side*.0170f,.044f,(a+b)*.5f},.0042f,ash*.85f);
            arStrut(h,{side*.0170f,.044f,(a+b)*.5f},{side*.0145f,-.010f,b},.0042f,ash*.85f);
        }
        prism(h,octagon(.041f,-.018f,.054f,.013f),nose+.012f,nose-.006f,gunmetal,.002f);
        prism(h,octagon(.043f,-.018f,.056f,.012f),front+.006f,front-.016f,gunmetal,.002f);
        barrel(out,g,.0100f,front+.03f,.046f,slate);muzzle(out,g,.0155f,.006f,.052f,charcoal,lod,3);
        auto& r=arPart(out,"Top_Rail",ARS_METAL).mesh;rail(r,top,.050f,rear-.004f,front-.004f,lod);rail(r,top,.048f,nose+.075f,nose+.004f,lod);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        cyl(s,T(0,.024f,0),rear-.012f,-.085f,.0130f,charcoal,20,.001f);
        slab(s,{{rear+.055f,.036f},{-.040f,.034f},{-.040f,.016f},{rear+.055f,.012f}},.0125f,black,.003f);
        slab(s,{{-.052f,.030f},{-.030f,.030f},{-.030f,-.078f},{-.052f,-.074f}},.0125f,black,.003f);
        slab(s,{{rear+.100f,.014f},{rear+.128f,.014f},{-.044f,-.058f},{-.044f,-.076f}},.0085f,black,.002f);
        buttPad(out,-.018f,-.082f,.036f,.038f,lod);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.039f,.054f,black,lod);
        triggerGroup(out,g);boxMagazine(out,g,.0165f,.033f,.150f,.020f,gunmetal,lod,4,black);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.035f,top);
        return out;
    }
    if(number==3) {   // AR-03 Bastion: heavy battle rifle, earth upper over a black lower
        const float half=.0285f,front=-.735f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        prism(m,octagon(.057f,.002f,.070f,.015f,.006f),rear,front,earth,.004f);
        rifleLower(m,g,.0210f,charcoal,lod,.044f);ejectionPort(m,g,half,earth*.85f);
        box(m,{0,.036f,rear+.004f},{.049f,.052f,.016f},earth*.75f,.004f);
        if(lod<2)for(int side:{-1,1}) {
            box(m,{side*half,.048f,-.55f},{.0020f,.0045f,.33f},earth*.55f,.0004f);
            for(int i=0;i<4;i++)pin(m,side,half,.013f,rear-.03f-i*.105f,.0038f,charcoal);
            box(m,{side*half,.024f,-.655f},{.0024f,.020f,.090f},charcoal,.0008f);
        }
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        prism(h,octagon(.054f,-.026f,.008f,.012f),front+.12f,nose+.045f,charcoal,.003f);
        prism(h,octagon(.050f,.004f,.064f,.014f,.002f),front+.01f,nose+.045f,earth*.92f,.003f);
        if(lod<2){slots(h,.0252f,.036f,front-.010f,nose+.055f,4,.010f);slots(h,.0272f,-.008f,front+.105f,nose+.06f,6,.008f);}
        box(h,{0,.040f,nose+.018f},{.026f,.052f,.030f},charcoal,.004f);   // gas block
        cyl(h,T(0,.047f,0),nose-.030f,nose+.05f,.0090f,slate,16,.001f);
        barrel(out,g,.0135f,front+.03f,.060f,gunmetal);muzzle(out,g,.0200f,.007f,.066f,charcoal,lod,4);
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.062f,rear-.002f,nose+.050f,lod,charcoal,.031f);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        slab(s,{{rear+.004f,.052f},{rear+.045f,.046f},{-.030f,.040f},{-.030f,-.094f},{-.052f,-.094f},{-.115f,-.056f},{rear+.075f,-.030f},{rear+.004f,-.012f}},.0205f,earth,.005f);
        slab(s,{{rear+.065f,.050f},{-.070f,.046f},{-.070f,.028f},{rear+.065f,.028f}},.0235f,charcoal,.004f);
        if(lod<2)for(int side:{-1,1}){box(s,{side*.0205f,-.020f,-.115f},{.0022f,.030f,.085f},earth*.55f,.001f);pin(s,side,.0210f,.005f,rear+.028f,.0070f,charcoal);}
        buttPad(out,-.012f,-.100f,.042f,.047f,lod,.020f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.045f,.062f,black,lod);
        triggerGroup(out,g);boxMagazine(out,g,.0205f,.040f,.165f,.030f,earth*.9f,lod,5,charcoal);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.070f,top);tubeDot(out,g,lod);
        return out;
    }
    if(number==4) {   // AR-04 Kestrel: olive bullpup, magazine behind the grip
        const float half=.0265f,front=-.700f;
        auto& m=arPart(out,"Body_Main",ARS_POLYMER).mesh;
        slab(m,{{-.090f,.050f},{-.300f,.056f},{front+.03f,.056f},{front,.044f},{front,-.004f},{front+.05f,-.020f},{gz-.085f,-.024f},{gz+.040f,-.036f},{mz-.062f,-.040f},{mz-.052f,-.082f},{mz+.050f,-.082f},{mz+.062f,-.060f},{-.090f,-.076f}},half,olive,.007f);
        prism(m,octagon(.044f,.046f,.068f,.010f,.002f),-.165f,front+.02f,charcoal,.003f);
        ejectionPort(m,g,half,charcoal);
        if(lod<2)for(int side:{-1,1}) {
            box(m,{side*half,.030f,-.50f},{.0022f,.0040f,.34f},olive*.5f,.0004f);
            for(int i=0;i<3;i++)box(m,{side*half,-.030f+i*.012f,-.165f},{.0026f,.0050f,.070f},olive*.6f,.0006f);
            for(float z:{-.125f,-.385f,-.640f})pin(m,side,half+.0005f,.014f,z,.0042f,charcoal);
            box(m,{side*half,-.062f,mz},{.0030f,.028f,.070f},olive*.72f,.001f);
        }
        cyl(m,basisZ({-half+.001f,.002f,gz-.010f},{-1,0,0}),0,.005f,.0070f,slate,12,.0006f);
        box(m,{-half-.0045f,.004f,gz-.020f},{.0040f,.0055f,.020f},slate,.001f);
        auto& h=arPart(out,"Handguard",ARS_POLYMER).mesh;
        slab(h,{{front+.012f,.052f},{nose+.010f,.044f},{nose+.004f,.030f},{nose+.004f,-.006f},{nose+.030f,-.022f},{front+.012f,-.030f}},.0235f,olive*.92f,.007f);
        if(lod<2)slots(h,.0236f,.010f,front-.012f,nose+.030f,5,.020f,hole,.5f);
        prism(h,octagon(.036f,-.004f,.040f,.010f),nose+.008f,nose-.012f,charcoal,.003f);
        barrel(out,g,.0110f,front+.03f,.050f,gunmetal);muzzle(out,g,.0165f,.006f,.056f,charcoal,lod,3);
        auto& r=arPart(out,"Top_Rail",ARS_METAL).mesh;rail(r,top,.062f,-.205f,front+.035f,lod);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        slab(s,{{-.115f,.051f},{-.075f,.044f},{-.075f,-.084f},{-.115f,-.078f}},.0290f,black,.005f);
        buttPad(out,-.060f,-.088f,.044f,.050f,lod,.018f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.043f,.060f,black,lod);
        triggerGroup(out,g,black);boxMagazine(out,g,.0185f,.037f,.150f,.022f,gunmetal,lod,4,black);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,front+.060f,top);tubeDot(out,g,lod);
        return out;
    }
    if(number==6) {   // AR-06 Redwood: blued steel and oiled walnut
        const float half=.0230f,front=-.665f;const Vec3 blued=ink(.215f,.235f,.27f);
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        slab(m,{{rear,.030f},{front,.030f},{front,-.018f},{mz-.046f,-.030f},{mz+.046f,-.030f},{gz+.040f,-.034f},{rear+.004f,-.012f}},half,blued,.003f);
        extrude(m,Mat4(),{Sec(rear+.002f,.0175f,.014f,0,.036f,2.4f),Sec(rear-.018f,.0212f,.024f,0,.036f,2.4f),Sec(front+.09f,.0212f,.024f,0,.036f,2.4f),Sec(front+.075f,.0195f,.020f,0,.036f,2.4f)},24,blued*1.12f,.24f);
        slab(m,{{mz-.045f,-.012f},{mz+.045f,-.012f},{mz+.042f,-.066f},{mz-.043f,-.066f}},.0212f,blued,.004f);   // magazine well: the magazine sits in it
        box(m,{0,.041f,front+.034f},{.036f,.040f,.078f},blued,.004f);   // rear sight block
        ejectionPort(m,g,half,blued);
        if(lod<2)for(int side:{-1,1}) {
            for(int i=0;i<3;i++)pin(m,side,half,-.012f+i%2*.004f,rear-.025f-i*.095f,.0036f);
            for(int i=0;i<4;i++)box(m,{side*.0205f,.040f,rear-.050f-i*.030f},{.0030f,.018f,.0050f},blued*.7f,.0005f);
            slab(m,{{mz-.034f,-.024f},{mz+.034f,-.024f},{mz+.026f,.004f},{mz-.026f,.004f}},.0012f,blued*.75f,.0003f,T(side*half,0,0));
        }
        box(m,{half+.0030f,-.006f,gz+.010f},{.0036f,.0070f,.060f},blued*1.3f,.001f,RX(-.12f));   // safety lever
        auto& h=arPart(out,"Handguard",ARS_POLYMER).mesh;
        extrude(h,Mat4(),{Sec(front+.002f,.0245f,.0230f,0,.000f,2.7f),Sec(front-.03f,.0275f,.0270f,0,-.002f,2.7f),Sec(-.86f,.0265f,.0245f,0,.000f,2.7f),Sec(nose+.10f,.0220f,.0205f,0,.003f,2.7f)},28,walnut,.28f);
        extrude(h,Mat4(),{Sec(front+.002f,.0175f,.0140f,0,.040f,2.4f),Sec(front-.03f,.0200f,.0170f,0,.040f,2.4f),Sec(nose+.10f,.0165f,.0145f,0,.040f,2.4f)},24,walnut*1.08f,.28f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<3;i++)box(h,{side*.0268f,.000f,-.735f-i*.040f},{.0022f,.0060f,.026f},walnut*.45f,.0005f);
        auto& b=arPart(out,"Retaining_Bands",ARS_METAL).mesh;
        prism(b,octagon(.0500f,-.026f,.056f,.016f),front-.010f,front-.024f,blued,.002f);
        prism(b,octagon(.0430f,-.021f,.055f,.014f),nose+.108f,nose+.094f,blued,.002f);
        cyl(b,T(0,.042f,0),nose+.02f,nose+.10f,.0082f,blued,16,.001f);
        barrel(out,g,.0105f,front+.03f,.046f,blued);muzzle(out,g,.0145f,.006f,.050f,blued,lod,2);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        extrude(s,Mat4(),{Sec(rear-.012f,.0165f,.0190f,0,.006f,2.7f),Sec(rear+.045f,.0165f,.0205f,0,.000f,2.7f),Sec(-.22f,.0190f,.0310f,0,-.013f,2.8f),
            Sec(-.10f,.0225f,.0520f,0,-.036f,2.9f),Sec(-.018f,.0235f,.0620f,0,-.046f,3)},28,walnut,.28f);
        buttPad(out,-.004f,-.112f,.018f,.045f,lod,.016f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.20f,.041f,.056f,walnut,lod);
        triggerGroup(out,g,blued);boxMagazine(out,g,.0180f,.037f,.180f,.062f,blued*.95f,lod,4,blued*.8f);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        auto& i=arPart(out,"Sights",ARS_METAL).mesh;const float z=g.ironRearZ,y=g.ironHeight,f=nose+.045f;
        slab(i,{{z+.050f,.050f},{z+.050f,.064f},{z-.004f,y-.010f},{z-.004f,y-.020f},{z-.040f,.050f}},.0085f,blued,.001f);
        for(int side:{-1,1})box(i,{side*.0082f,y-.0065f,z},{.0075f,.0130f,.0080f},blued,.001f);
        box(i,{0,y-.0125f,z},{.0200f,.0070f,.0080f},blued,.001f);
        slab(i,{{f-.016f,.014f},{f+.016f,.014f},{f+.009f,y-.028f},{f-.009f,y-.028f}},.0075f,blued,.0015f);
        box(i,{0,y-.0145f,f},{.0034f,.0275f,.0045f},slate,.0004f);
        for(int side:{-1,1})slab(i,{{f-.010f,y-.032f},{f+.010f,y-.032f},{f+.005f,y+.002f},{f-.005f,y+.002f}},.0014f,blued,.0004f,T(side*.0085f,0,0));
        return out;
    }
    if(number==8) {   // AR-08 Halcyon: long precision rifle on a pale chassis
        const float half=.0225f,front=-.700f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        prism(m,octagon(.045f,.004f,.060f,.013f,.004f),rear,front,charcoal,.003f);
        rifleLower(m,g,.0185f,ash*.84f,lod,.038f);ejectionPort(m,g,half,gunmetal);
        if(lod<2)for(int side:{-1,1}){box(m,{side*half,.040f,-.545f},{.0018f,.0035f,.27f},hole,.0003f);box(m,{side*half,.020f,-.655f},{.0022f,.016f,.050f},gunmetal,.0006f);}
        cyl(m,basisZ({.018f,.030f,g.eject.z+.062f},{.8f,0,.6f}),0,.016f,.0068f,slate,14,.001f);
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        prism(h,octagon(.047f,-.016f,.056f,.015f),front+.004f,nose+.004f,ash*.80f,.003f);
        if(lod<2){slots(h,.0236f,.020f,front-.02f,nose+.02f,8,.0085f);for(int i=0;i<7;i++)box(h,{0,-.0160f,lerpf(front-.04f,nose+.04f,i/6.f)},{.0085f,.0014f,.030f},hole,.0004f);}
        prism(h,octagon(.050f,-.018f,.058f,.016f),front+.012f,front-.012f,charcoal,.002f);
        barrel(out,g,.0125f,front+.03f,.070f,slate);muzzle(out,g,.0190f,.007f,.076f,charcoal,lod,5,8);
        if(lod==0)for(int i=0;i<6;i++){const float a=i*PI/3;box(h,{std::cos(a)*.0118f,bore+std::sin(a)*.0118f,(nose+g.muzzle.z)*.5f+.03f},{.0030f,.0030f,std::fabs(nose-g.muzzle.z)*.55f},hole,.0004f);}
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.054f,rear-.004f,nose+.03f,lod);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        cyl(s,T(0,.022f,0),rear-.012f,-.10f,.0150f,charcoal,20,.001f);
        slab(s,{{rear+.090f,.038f},{-.030f,.034f},{-.030f,-.090f},{-.056f,-.090f},{-.075f,-.048f},{rear+.110f,-.026f},{rear+.090f,-.004f}},.0165f,ash*.80f,.004f);
        slab(s,{{rear+.105f,.046f},{-.065f,.043f},{-.070f,.030f},{rear+.105f,.030f}},.0190f,black,.004f);
        if(lod<2)for(int side:{-1,1}){box(s,{side*.0166f,-.004f,-.140f},{.0020f,.020f,.085f},hole,.0008f);cyl(s,basisZ({side*.017f,.026f,-.105f},{float(side),0,0}),0,.0050f,.0080f,charcoal,14,.001f);}
        buttPad(out,-.006f,-.098f,.036f,.042f,lod,.022f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.17f,.041f,.060f,black,lod);
        triggerGroup(out,g);boxMagazine(out,g,.0175f,.037f,.125f,.012f,charcoal,lod,3,black);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        auto& i=arPart(out,"Sights",ARS_METAL).mesh;   // folded back-up sights under the scope
        for(float z:{rear-.022f,nose+.050f}){box(i,{0,top+.004f,z},{.028f,.008f,.026f},charcoal,.002f);box(i,{0,top+.009f,z-.004f},{.016f,.005f,.030f},gunmetal,.001f);}
        auto& o=arPart(out,"Optic",ARS_METAL);o.local=T(g.opticRail);auto& q=o.mesh;const float y=g.opticAxisHeight;
        for(float z:{-.060f,.026f}) {
            slab(q,{{z-.010f,.000f},{z+.010f,.000f},{z+.007f,y-.021f},{z-.007f,y-.021f}},.0105f,black,.002f);
            box(q,{0,.004f,z},{.034f,.009f,.024f},black,.002f);arRing(q,{0,y,z},.0245f,.0212f,.012f,black,28);
        }
        arRing(q,{0,y,-.016f},.0222f,.0208f,.150f,charcoal,32);arRing(q,{0,y,.064f},.0246f,.0212f,.022f,black,32);
        arRing(q,{0,y,-.098f},.0258f,.0212f,.034f,black,32);
        cyl(q,basisZ({0,y+.0215f,-.016f},{0,1,0}),0,.012f,.0092f,black,18,.001f);cyl(q,basisZ({.0215f,y,-.016f},{1,0,0}),0,.012f,.0092f,black,18,.001f);
        cyl(q,basisZ({0,y+.0325f,-.016f},{0,1,0}),0,.0020f,.0070f,slate,18,.0004f);
        if(lod==0){auto& lens=arPart(out,"Optic_Lens",ARS_GLASS);lens.local=T(g.opticRail);lens.mesh.addDisc({0,y,.070f},{0,0,1},{1,0,0},{0,1,0},.0212f,32,Vec3(1),.05f);}
        return out;
    }
    // AR-09 Cinder: short carbine with a vented blast shroud and wire stock
    const float half=.0245f,front=-.600f;
    auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
    prism(m,octagon(.049f,.004f,.066f,.014f,.005f),rear,front,gunmetal,.004f);
    rifleLower(m,g,.0190f,black,lod,.036f);ejectionPort(m,g,half,charcoal);
    box(m,{0,.034f,rear+.004f},{.040f,.046f,.018f},black,.003f);
    if(lod<2)for(int side:{-1,1}){box(m,{side*half,.046f,-.46f},{.0020f,.0040f,.24f},ember,.0004f);box(m,{side*half,.012f,-.52f},{.0022f,.0030f,.13f},hole,.0003f);}
    auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
    prism(h,octagon(.052f,-.018f,.062f,.017f),front+.004f,nose+.004f,charcoal,.003f);
    if(lod<2) {
        slots(h,.0262f,.030f,front-.012f,nose+.018f,6,.011f,hole,.58f);slots(h,.0262f,.010f,front-.030f,nose+.032f,5,.011f,hole,.58f);
        for(int side:{-1,1})for(int i=0;i<5;i++)box(h,{side*.0180f,-.0095f,lerpf(front-.04f,nose+.045f,i/4.f)},{.0016f,.0090f,.026f},hole,.0004f,RZ(side*-.78f));
    }
    prism(h,octagon(.055f,-.020f,.064f,.018f),nose+.014f,nose-.004f,gunmetal,.002f);
    barrel(out,g,.0125f,front+.03f,.060f,slate);muzzle(out,g,.0215f,.007f,.070f,black,lod,4,12);
    rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.060f,rear-.002f,nose+.020f,lod);
    auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
    for(int side:{-1,1})arStrut(s,{side*.0165f,.022f,rear-.02f},{side*.0165f,.014f,-.070f},.0048f,slate);
    box(s,{0,.018f,-.066f},{.044f,.020f,.016f},black,.003f);
    slab(s,{{-.074f,.026f},{-.056f,.026f},{-.056f,-.066f},{-.070f,-.066f}},.0110f,black,.003f);
    buttPad(out,-.046f,-.074f,.030f,.042f,lod,.014f);
    pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.043f,.060f,black,lod);
    triggerGroup(out,g);boxMagazine(out,g,.0190f,.035f,.120f,.018f,gunmetal,lod,4,black);
    actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
    ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.045f,top);holoSight(out,g,lod);
    return out;
}

ArsenalModel submachineGun(int number,int lod) {
    const auto& g=arsenalSmgGeometry(number);ArsenalModel out;out.parts.reserve(16);DetailScope detail(lod);
    const float rear=g.stockJoint,bore=g.muzzle.y,top=g.opticRail.y,gz=g.primaryGrip.z,mz=g.magazineSeat.z,nose=g.barrelJoint;
    if(number==3) {   // SMG-03 Switchback: tube receiver, perforated barrel jacket, long curved magazine
        const float half=.0240f,front=-.475f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        cyl(m,T(0,.024f,0),front,rear,.0235f,gunmetal,32,.002f,.24f);
        cyl(m,T(0,.024f,0),rear-.010f,rear+.012f,.0250f,charcoal,32,.003f,.24f);
        slab(m,{{rear-.004f,.012f},{front+.010f,.012f},{front+.010f,-.012f},{mz-.040f,-.028f},{mz+.040f,-.028f},{gz+.036f,-.030f},{rear-.004f,-.014f}},.0180f,charcoal,.003f);
        slab(m,{{mz-.038f,-.006f},{mz+.038f,-.006f},{mz+.038f,-.058f},{mz-.042f,-.058f}},.0205f,charcoal*1.15f,.003f);
        ejectionPort(m,g,half,charcoal);
        if(lod<2)for(int side:{-1,1}){box(m,{side*.0225f,.034f,-.345f},{.0024f,.0060f,.19f},hole,.0004f);for(float z:{rear-.018f,gz-.030f,front+.030f})pin(m,side,.0185f,-.004f,z);}
        cyl(m,basisZ({-.017f,-.014f,gz+.002f},{-1,0,0}),0,.0045f,.0060f,slate,12,.0006f);
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        cyl(h,T(0,bore,0),nose,front+.006f,.0225f,charcoal,28,.002f,.24f);
        arRing(h,{0,bore,front-.004f},.0265f,.0190f,.014f,gunmetal,28);arRing(h,{0,bore,nose+.004f},.0250f,.0150f,.012f,gunmetal,28);
        if(lod<2)for(int ring=0;ring<5;ring++)for(int i=0;i<8;i++) {
            const float a=(i+(ring%2)*.5f)*PI*.25f;const Vec3 d(std::cos(a),std::sin(a),0);
            cyl(h,basisZ(Vec3(0,bore,lerpf(front-.024f,nose+.020f,ring/4.f))+d*.0215f,d),0,.0015f,.0062f,hole,lod==0?12:6);
        }
        barrel(out,g,.0095f,front+.02f,.036f,slate);muzzle(out,g,.0150f,.0055f,.042f,charcoal,lod,2);
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.042f,rear-.012f,front+.02f,lod,charcoal,.026f);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;   // under-folding steel stock: two straight arms and a hinged butt
        box(s,{0,-.002f,rear+.010f},{.046f,.026f,.028f},charcoal,.004f);
        for(int side:{-1,1}){arStrut(s,{side*.0195f,-.002f,rear+.006f},{side*.0195f,-.024f,-.112f},.0046f,slate);pin(s,side,.0235f,-.002f,rear+.012f,.0068f,bright);}
        box(s,{0,-.024f,-.108f},{.045f,.012f,.012f},slate,.003f);
        buttPad(out,-.090f,-.066f,.008f,.040f,lod,.015f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.20f,.039f,.054f,black,lod,.138f);
        triggerGroup(out,g);boxMagazine(out,g,.0155f,.029f,.235f,.034f,slate,lod,6,black);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.012f,.036f);
        return out;
    }
    if(number==5) {   // SMG-05 Rook: big-bore, moulded lower with a square steel upper
        const float half=.0265f,front=-.545f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        prism(m,octagon(.053f,.008f,.074f,.012f,.003f),rear,front,charcoal,.004f);
        slab(m,{{rear+.002f,.014f},{front,.014f},{front,-.022f},{mz-.046f,-.034f},{mz-.046f,-.070f},{mz+.046f,-.070f},{mz+.050f,-.036f},{gz+.040f,-.040f},{rear+.002f,-.020f}},.0235f,earth*.78f,.005f);
        ejectionPort(m,g,half,gunmetal);
        if(lod<2)for(int side:{-1,1}) {
            for(int i=0;i<5;i++)box(m,{side*half,.052f,rear-.028f-i*.014f},{.0026f,.018f,.0055f},black,.0005f);
            for(int i=0;i<3;i++)box(m,{side*.0236f,-.050f,mz-.024f+i*.024f},{.0024f,.026f,.0080f},earth*.5f,.0005f);
            for(float z:{rear-.022f,gz-.030f,front+.024f})pin(m,side,.0240f,-.006f,z,.0040f,slate);
        }
        cyl(m,basisZ({-.0225f,-.014f,gz+.006f},{-1,0,0}),0,.0050f,.0070f,slate,12,.0006f);
        box(m,{-.0285f,-.0125f,gz-.004f},{.0040f,.0055f,.022f},shellRed,.001f,RX(.25f));
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        prism(h,octagon(.049f,-.028f,.012f,.012f,.010f),front+.006f,nose+.010f,earth*.70f,.004f);
        prism(h,octagon(.047f,.006f,.068f,.013f,.002f),front+.006f,nose+.010f,charcoal,.004f);
        if(lod<2){slots(h,.0236f,.036f,front-.008f,nose+.020f,4,.013f,hole,.6f);for(int side:{-1,1})for(int i=0;i<5;i++)box(h,{side*.0245f,-.009f,lerpf(front-.02f,nose+.035f,i/4.f)},{.0024f,.014f,.010f},earth*.45f,.0005f);}
        barrel(out,g,.0125f,front+.02f,.050f,gunmetal);muzzle(out,g,.0185f,.007f,.056f,black,lod,3);
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.070f,rear-.004f,nose+.020f,lod);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        box(s,{0,.020f,rear+.010f},{.040f,.054f,.026f},black,.004f);
        slab(s,{{rear+.016f,.038f},{-.046f,.028f},{-.046f,.004f},{rear+.016f,.014f}},.0120f,black,.004f);
        slab(s,{{rear+.016f,.010f},{rear+.036f,.010f},{-.050f,-.056f},{-.050f,-.078f},{rear+.016f,-.012f}},.0095f,black,.003f);
        slab(s,{{-.060f,.029f},{-.036f,.028f},{-.036f,-.084f},{-.060f,-.078f}},.0135f,black,.004f);
        buttPad(out,-.022f,-.090f,.030f,.042f,lod,.018f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.045f,.062f,earth*.70f,lod,.140f);
        triggerGroup(out,g,black);boxMagazine(out,g,.0195f,.035f,.165f,.004f,gunmetal,lod,3,black);
        actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.040f,top);holoSight(out,g,lod);
        return out;
    }
    // SMG-06 Lumen: slim pale upper, skeletal vented fore-end, single folding arm
    const float half=.0205f,front=-.525f;
    auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
    prism(m,octagon(.041f,.004f,.056f,.012f,.003f),rear,front,ash*.96f,.003f);
    slab(m,{{rear,.010f},{front+.006f,.010f},{front+.006f,-.012f},{mz-.038f,-.026f},{mz-.040f,-.060f},{mz+.036f,-.060f},{mz+.036f,-.030f},{gz+.036f,-.034f},{rear,-.014f}},.0180f,black,.004f);
    ejectionPort(m,g,half,charcoal);
    if(lod<2)for(int side:{-1,1}) {
        box(m,{side*half,.040f,-.375f},{.0020f,.0050f,.20f},black,.0004f);
        for(int i=0;i<4;i++)box(m,{side*half,.024f,rear-.022f-i*.011f},{.0024f,.016f,.0045f},charcoal,.0004f);
        for(float z:{rear-.018f,gz-.030f,front+.030f})pin(m,side,.0185f,-.006f,z,.0034f,slate);
    }
    cyl(m,basisZ({-.0170f,-.014f,gz+.004f},{-1,0,0}),0,.0048f,.0060f,slate,12,.0006f);
    auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
    prism(h,octagon(.040f,-.020f,.052f,.013f),front+.006f,nose+.006f,charcoal,.003f);
    if(lod<2){slots(h,.0202f,.030f,front-.010f,nose+.018f,5,.0100f,hole,.55f);slots(h,.0202f,.004f,front-.010f,nose+.018f,5,.0100f,hole,.55f);}
    prism(h,octagon(.043f,-.022f,.054f,.014f),nose+.012f,nose-.004f,ash*.9f,.002f);
    barrel(out,g,.0095f,front+.02f,.050f,slate);muzzle(out,g,.0145f,.0055f,.056f,charcoal,lod,3);
    rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.050f,rear-.004f,nose+.015f,lod,charcoal,.026f);
    auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
    box(s,{0,.014f,rear+.008f},{.034f,.044f,.022f},black,.004f);
    slab(s,{{rear+.014f,.030f},{-.046f,.020f},{-.046f,.002f},{rear+.014f,.010f}},.0085f,charcoal,.003f);
    slab(s,{{-.060f,.022f},{-.040f,.021f},{-.040f,-.066f},{-.056f,-.062f}},.0110f,black,.003f);
    slab(s,{{rear+.070f,.012f},{rear+.090f,.012f},{-.052f,-.034f},{-.052f,-.050f}},.0060f,charcoal,.002f);
    buttPad(out,-.028f,-.072f,.024f,.038f,lod,.014f);
    pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.039f,.054f,black,lod,.138f);
    triggerGroup(out,g,black);boxMagazine(out,g,.0150f,.029f,.170f,.022f,charcoal,lod,5,ash*.8f);
    actionHandle(arPart(out,"Action",ARS_METAL).mesh,g,half);
    ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.032f,top);
    return out;
}

void shell(ArsenalModel& out,const ArsenalGeometry& g) {
    auto& p=arPart(out,"Magazine",ARS_METAL);p.local=T(g.magazineSeat);
    cyl(p.mesh,Mat4(),-.027f,.017f,.0098f,shellRed,20,.0010f,.22f);cyl(p.mesh,Mat4(),.012f,.0255f,.0101f,brass,20,.0005f,.22f);cyl(p.mesh,Mat4(),.0245f,.0272f,.0112f,brass,20,.0004f,.22f);
}
void shellCarrier(MeshBuilder& m,float x,float y,float z0,int count,int lod) {
    box(m,{x+.004f,y,z0-(count-1)*.0125f},{.006f,.030f,count*.025f+.004f},charcoal,.001f);
    for(int i=0;i<count;i++) {
        const Mat4 M=T(x-.0065f,y,z0-i*.025f)*RX(PI*.5f);
        cyl(m,M,-.030f,.020f,.0098f,shellRed,14,.001f);cyl(m,M,.016f,.031f,.0102f,brass,14,.0006f);
        if(lod<2)box(m,{x-.0065f,y+.002f,z0-i*.025f},{.0215f,.013f,.0240f},charcoal,.002f);
    }
}
ArsenalModel shotgun(int number,int lod) {
    const auto& g=arsenalShotgunGeometry(number);ArsenalModel out;out.parts.reserve(16);DetailScope detail(lod);
    const float rear=g.stockJoint,bore=g.muzzle.y,top=g.opticRail.y,gz=g.primaryGrip.z,nose=g.barrelJoint;
    auto tubeMagazine=[&](MeshBuilder& m,float front,float end,float radius,Vec3 color){cyl(m,T(0,-.030f,0),end,front+.02f,radius,color,24,.001f,.22f);cyl(m,T(0,-.030f,0),end-.010f,end+.014f,radius+.0022f,color*.8f,24,.003f,.22f);};
    if(number==2) {   // SG-02 Breach: short door gun, heat shield, toothed muzzle, shells on the receiver
        const float half=.0280f,front=-.585f;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        slab(m,{{rear,.052f},{rear-.020f,.062f},{front,.062f},{front,-.046f},{gz-.090f,-.046f},{gz+.040f,-.040f},{rear,-.014f}},half,charcoal,.008f);
        ejectionPort(m,g,half,gunmetal);box(m,{0,-.0465f,g.magazineSeat.z+.02f},{.026f,.0024f,.050f},hole,.0006f);
        if(lod<2)for(int side:{-1,1}){pin(m,side,half,-.026f,gz+.010f);pin(m,side,half,-.026f,gz-.095f);box(m,{side*half,.048f,-.44f},{.0018f,.0032f,.24f},hole,.0003f);}
        for(int side:{-1,1})cyl(m,basisZ({side*.012f,-.034f,gz+.030f},{float(side),0,0}),0,.020f,.0060f,slate,12,.001f);
        auto& b=arPart(out,"Barrel_Outer",ARS_METAL).mesh;cyl(b,T(0,bore,0),g.muzzle.z+.050f,front+.03f,.0165f,gunmetal,28,.001f,.22f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;arRing(c,g.muzzle+Vec3(0,0,.032f),.0225f,.0105f,.052f,slate,28);
        for(int i=0;i<8;i++){const float a=i*PI*.25f;box(c,g.muzzle+Vec3(std::cos(a)*.0175f,std::sin(a)*.0175f,.005f),{.0070f,.0070f,.010f},bright,.0010f,RZ(a));}
        if(lod<2)for(int i=0;i<8;i++){const float a=(i+.5f)*PI*.25f;const Vec3 d(std::cos(a),std::sin(a),0);cyl(c,basisZ(g.muzzle+Vec3(0,0,.030f)+d*.0216f,d),0,.0014f,.0055f,hole,10);}
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        tubeMagazine(h,front,nose-.01f,.0165f,gunmetal);
        prism(h,{{-.024f,.024f},{.024f,.024f},{.022f,.044f},{.012f,.054f},{-.012f,.054f},{-.022f,.044f}},front+.004f,nose+.060f,charcoal,.002f);   // heat shield
        if(lod<2)for(int i=0;i<6;i++){const float z=lerpf(front-.03f,nose+.085f,i/5.f);box(h,{0,.0540f,z},{.0110f,.0016f,.022f},hole,.0004f);for(int side:{-1,1})box(h,{side*.0232f,.034f,z},{.0016f,.0095f,.022f},hole,.0004f,RZ(side*.10f));}
        prism(h,octagon(.050f,-.050f,.050f,.018f),nose+.050f,nose+.032f,charcoal,.003f);
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.058f,rear-.030f,front+.03f,lod);
        shell(out,g);
        auto& a=arPart(out,"Action",ARS_POLYMER).mesh;const float cz=g.supportGrip.z;
        prism(a,octagon(.062f,-.066f,.006f,.018f,.016f),cz+.080f,cz-.080f,black,.005f);
        if(lod<2)for(int i=0;i<7;i++){const float z=cz-.060f+i*.020f;for(int side:{-1,1})box(a,{side*.0312f,-.030f,z},{.0030f,.032f,.0080f},black*.55f,.0008f);box(a,{0,-.0660f,z},{.030f,.0030f,.0080f},black*.55f,.0008f);}
        for(int side:{-1,1})box(a,{side*.0190f,-.026f,cz+.105f},{.0040f,.012f,.070f},slate,.001f);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        slab(s,{{rear-.012f,.044f},{rear+.030f,.030f},{-.050f,.026f},{-.050f,-.092f},{-.074f,-.092f},{rear+.075f,-.040f},{rear-.012f,-.026f}},.0195f,black,.006f);
        if(lod<2)for(int side:{-1,1})box(s,{side*.0196f,-.026f,-.125f},{.0024f,.022f,.080f},black*.5f,.001f);
        buttPad(out,-.030f,-.100f,.028f,.044f,lod,.022f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.044f,.060f,black,lod,.140f);
        triggerGroup(out,g);
        auto& i=arPart(out,"Sights",ARS_METAL).mesh;ironSights(i,g,top,nose+.045f,.046f,charcoal,.0110f);
        shellCarrier(i,-half-.004f,.012f,-.372f,5,lod);
        return out;
    }
    if(number==3) {   // SG-03 Riptide: twin-tube bullpup layout with a vertical grip
        const float half=.0285f,front=-.655f;const Vec3 sea=ink(.225f,.29f,.31f);
        auto& m=arPart(out,"Body_Main",ARS_POLYMER).mesh;
        slab(m,{{-.105f,.052f},{-.30f,.062f},{front+.02f,.062f},{front,.046f},{front,-.026f},{gz-.090f,-.034f},{gz+.040f,-.042f},{-.42f,-.052f},{-.31f,-.052f},{-.20f,-.076f},{-.105f,-.086f}},half,sea,.008f);
        prism(m,octagon(.046f,.052f,.080f,.012f,.002f),-.175f,front+.03f,charcoal,.004f);
        ejectionPort(m,g,half,charcoal);box(m,{0,-.053f,-.335f},{.028f,.0030f,.050f},hole,.0008f);
        if(lod<2)for(int side:{-1,1}) {
            box(m,{side*half,.036f,-.50f},{.0022f,.0045f,.26f},sea*.5f,.0004f);
            for(int i=0;i<4;i++)box(m,{side*half,-.050f+i*.014f,-.165f},{.0028f,.0060f,.075f},sea*.6f,.0006f);
            for(float z:{-.130f,-.385f,-.615f})pin(m,side,half+.0005f,.012f,z,.0044f,slate);
            box(m,{side*half,.000f,-.42f},{.0024f,.030f,.050f},charcoal,.001f);
        }
        cyl(m,basisZ({-half+.001f,.002f,gz+.012f},{-1,0,0}),0,.005f,.0070f,slate,12,.0006f);
        cyl(arPart(out,"Barrel_Outer",ARS_METAL).mesh,T(0,bore,0),g.muzzle.z+.036f,front+.03f,.0165f,gunmetal,28,.001f,.22f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;arRing(c,g.muzzle+Vec3(0,0,.020f),.0215f,.0105f,.040f,slate,28);arRing(c,g.muzzle+Vec3(0,0,.002f),.0200f,.0103f,.004f,bright,28);
        auto& h=arPart(out,"Handguard",ARS_POLYMER).mesh;
        prism(h,octagon(.050f,.004f,.066f,.014f,.004f),front+.006f,nose+.020f,charcoal,.004f);
        for(int side:{-1,1})cyl(h,T(side*.0150f,-.012f,0),nose-.022f,front+.03f,.0140f,gunmetal,20,.002f,.22f);
        box(h,{0,.006f,nose-.004f},{.050f,.062f,.018f},charcoal,.005f);
        if(lod<2)slots(h,.0252f,.036f,front-.012f,nose+.03f,4,.016f,hole,.55f);
        auto& r=arPart(out,"Top_Rail",ARS_METAL).mesh;rail(r,top-.004f,.076f,-.205f,front+.035f,lod,charcoal,.030f);
        box(r,{0,top-.002f,g.opticRail.z},{.028f,.0044f,.070f},charcoal,.001f);
        shell(out,g);actionHandle(arPart(out,"Action",ARS_POLYMER).mesh,g,half);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;slab(s,{{-.130f,.054f},{-.098f,.046f},{-.098f,-.094f},{-.130f,-.088f}},.0315f,black,.006f);
        buttPad(out,-.082f,-.098f,.046f,.054f,lod,.020f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.044f,.062f,black,lod);
        triggerGroup(out,g,black);
        ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top-.002f,front+.055f,top-.004f);
        auto& f=arPart(out,"Foregrip",ARS_POLYMER).mesh;box(f,{0,-.032f,g.supportGrip.z},{.044f,.030f,.062f},black,.004f);pistolGrip(f,g.supportGrip+Vec3(0,.004f,0),.06f,.040f,.048f,black,lod,.130f);
        holoSight(out,g,lod);
        return out;
    }
    if(number==4) {   // SG-04 Ironclad: magazine-fed, riveted steel receiver and wire stock
        const float half=.0310f,front=-.710f,mz=g.magazineSeat.z;
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        slab(m,{{rear,.060f},{rear-.015f,.070f},{front,.070f},{front,-.020f},{mz-.060f,-.034f},{gz+.045f,-.042f},{rear,-.022f}},half,gunmetal,.007f);
        slab(m,{{mz-.056f,.000f},{mz+.056f,.000f},{mz+.056f,-.068f},{mz-.062f,-.068f}},.0385f,charcoal,.005f);
        prism(m,octagon(.050f,.064f,.082f,.010f,.002f),rear-.015f,front+.01f,charcoal,.003f);
        ejectionPort(m,g,half,charcoal);
        if(lod<2)for(int side:{-1,1}) {
            for(int i=0;i<4;i++)pin(m,side,half+.0008f,.052f,rear-.035f-i*.100f,.0046f,bright);
            for(int i=0;i<3;i++)pin(m,side,half+.0008f,-.012f,rear-.030f-i*.085f,.0046f,bright);
            box(m,{side*half,.020f,rear-.055f},{.0026f,.040f,.060f},charcoal,.001f);
        }
        cyl(m,basisZ({-half+.001f,-.022f,gz+.012f},{-1,0,0}),0,.005f,.0075f,slate,12,.0006f);
        cyl(arPart(out,"Barrel_Outer",ARS_METAL).mesh,T(0,bore,0),g.muzzle.z+.050f,front+.03f,.0175f,charcoal,28,.001f,.22f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;arRing(c,g.muzzle+Vec3(0,0,.030f),.0260f,.0110f,.060f,gunmetal,8);arRing(c,g.muzzle+Vec3(0,0,.002f),.0225f,.0107f,.004f,bright,28);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)box(c,g.muzzle+Vec3(side*.0242f,0,.014f+i*.016f),{.0040f,.020f,.0075f},hole,.0004f);
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;
        prism(h,octagon(.060f,-.024f,.074f,.018f),front+.006f,nose+.020f,charcoal,.004f);
        if(lod<2){slots(h,.0302f,.046f,front-.015f,nose+.035f,5,.014f,hole,.62f);slots(h,.0302f,.016f,front-.015f,nose+.035f,5,.014f,hole,.62f);}
        prism(h,octagon(.064f,-.027f,.077f,.019f),nose+.030f,nose+.010f,gunmetal,.003f);
        rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.078f,rear-.020f,nose+.03f,lod,charcoal,.030f);
        auto& q=arPart(out,"Magazine",ARS_METAL);q.local=T(g.magazineSeat);auto& b=q.mesh;
        extrude(b,RX(PI*.5f),{Sec(-.11f,.0300f,.046f,0,0,6),Sec(.02f,.0300f,.046f,0,0,6),Sec(.140f,.0305f,.047f,0,-.012f,6)},20,slate,.24f);
        if(lod<2)for(int side:{-1,1})for(int i=0;i<4;i++)box(b,{side*.0302f,-.022f-i*.030f,-.004f},{.0030f,.012f,.074f},charcoal,.001f);
        box(b,{0,-.146f,-.012f},{.069f,.016f,.102f},black,.004f);
        actionHandle(arPart(out,"Action",ARS_POLYMER).mesh,g,half);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        box(s,{0,.016f,rear+.008f},{.052f,.066f,.024f},charcoal,.004f);
        for(int side:{-1,1}){arStrut(s,{side*.0200f,.034f,rear},{side*.0200f,.022f,-.055f},.0060f,slate);arStrut(s,{side*.0200f,.000f,rear+.006f},{side*.0200f,-.070f,-.055f},.0060f,slate);}
        slab(s,{{-.070f,.032f},{-.048f,.032f},{-.048f,-.084f},{-.070f,-.084f}},.0230f,black,.005f);
        slab(s,{{rear+.070f,.041f},{-.100f,.036f},{-.100f,.024f},{rear+.070f,.028f}},.0210f,black,.004f);
        buttPad(out,-.032f,-.092f,.036f,.052f,lod,.020f);
        pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.046f,.064f,black,lod);
        triggerGroup(out,g);ironSights(arPart(out,"Sights",ARS_METAL).mesh,g,top,nose+.055f,top);tubeDot(out,g,lod);
        return out;
    }
    if(number==5) {   // SG-05 Undertow: slim field gun, ventilated rib, dark walnut
        const float half=.0225f,front=-.690f;const Vec3 blued=ink(.23f,.25f,.285f);
        auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
        slab(m,{{rear,.030f},{rear-.030f,.052f},{rear-.060f,.057f},{front,.057f},{front,-.044f},{gz-.090f,-.044f},{gz+.010f,-.036f},{rear,-.010f}},half,ash*.88f,.009f);
        ejectionPort(m,g,half,blued);box(m,{0,-.0445f,g.magazineSeat.z+.01f},{.024f,.0024f,.050f},hole,.0006f);
        if(lod<2)for(int side:{-1,1}) {   // engraved border on the bright receiver
            for(float y:{.044f,-.030f})box(m,{side*half,y,-.545f},{.0016f,.0020f,.23f},charcoal,.0003f);
            for(float z:{-.430f,-.660f})box(m,{side*half,.007f,z},{.0016f,.074f,.0020f},charcoal,.0003f);
            pin(m,side,half,-.022f,gz+.004f,.0032f);pin(m,side,half,-.022f,gz-.095f,.0032f);
        }
        auto& b=arPart(out,"Barrel_Outer",ARS_METAL).mesh;cyl(b,T(0,bore,0),g.muzzle.z+.030f,front+.03f,.0150f,blued,28,.001f,.22f);
        auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;arRing(c,g.muzzle+Vec3(0,0,.018f),.0172f,.0105f,.036f,blued,28);arRing(c,g.muzzle+Vec3(0,0,.0015f),.0162f,.0103f,.003f,bright,28);
        auto& h=arPart(out,"Handguard",ARS_METAL).mesh;tubeMagazine(h,front,nose+.080f,.0150f,blued);
        box(h,{0,-.004f,nose+.090f},{.014f,.040f,.014f},blued,.002f);
        auto& r=arPart(out,"Top_Rail",ARS_METAL).mesh;
        box(r,{0,top-.0025f,(rear-.055f+g.muzzle.z+.02f)*.5f},{.0095f,.005f,rear-.055f-g.muzzle.z-.02f},blued,.001f);
        for(int i=0;i<(lod==0?12:lod==1?7:4);i++)box(r,{0,(top+bore+.012f)*.5f-.002f,lerpf(front-.02f,g.muzzle.z+.03f,i/float(lod==0?11:lod==1?6:3))},{.0065f,top-bore-.010f,.010f},blued,.0008f);
        box(r,{0,.058f,rear-.13f},{.0095f,.010f,.15f},blued,.001f);
        shell(out,g);
        auto& a=arPart(out,"Action",ARS_POLYMER).mesh;const float cz=g.supportGrip.z+.06f;
        extrude(a,T(0,-.028f,cz),{Sec(-.150f,.0190f,.0165f,0,.001f,2.6f),Sec(-.130f,.0235f,.0215f,0,0,2.6f),Sec(0,.0270f,.0250f,0,-.001f,2.6f),Sec(.125f,.0250f,.0225f,0,0,2.6f),Sec(.145f,.0210f,.0180f,0,0,2.6f)},28,walnut,.27f);
        if(lod==0)for(int side:{-1,1})for(int i=0;i<9;i++)box(a,{side*.0258f,-.028f,cz-.075f+i*.0165f},{.0026f,.022f,.0040f},walnut*.5f,.0005f,RX(.35f));
        for(int side:{-1,1})box(a,{side*.0150f,-.028f,cz+.170f},{.0030f,.009f,.075f},blued,.0008f);
        auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
        extrude(s,Mat4(),{Sec(rear-.012f,.0185f,.0225f,0,.008f,2.7f),Sec(rear+.045f,.0165f,.0200f,0,-.002f,2.6f),Sec(-.20f,.0190f,.0330f,0,-.018f,2.7f),Sec(-.10f,.0215f,.0500f,0,-.036f,2.8f),Sec(-.040f,.0225f,.0590f,0,-.044f,2.9f)},28,walnut,.27f);
        buttPad(out,-.026f,-.104f,.016f,.044f,lod,.016f);
        auto& p=arPart(out,"Grip",ARS_POLYMER).mesh;pistolGrip(p,g.primaryGrip,-.48f,.038f,.054f,walnut,lod,.118f);
        arStrut(p,{0,-.050f,gz+.020f},{0,-.012f,rear+.010f},.0165f,walnut);
        triggerGroup(out,g,blued);
        auto& i=arPart(out,"Sights",ARS_METAL).mesh;const float f=g.muzzle.z+.040f;
        box(i,{0,(top+g.ironHeight)*.5f-.004f,f},{.0045f,g.ironHeight-top,.010f},blued,.0008f);
        cyl(i,T(0,g.ironHeight-.0045f,f),-.006f,.006f,.0036f,ember,12,.0006f);
        for(int side:{-1,1})box(i,{side*.0085f,g.ironHeight-.0120f,g.ironRearZ},{.0050f,.0160f,.0090f},blued,.0008f);
        box(i,{0,.0700f,g.ironRearZ},{.0230f,.0180f,.0140f},blued,.001f);
        return out;
    }
    // SG-06 Thunderhead: wide-bore pump with an armoured shroud and a saddle of shells
    const float half=.0330f,front=-.680f;
    auto& m=arPart(out,"Body_Main",ARS_METAL).mesh;
    slab(m,{{rear,.056f},{rear-.030f,.078f},{front,.078f},{front,-.050f},{gz-.090f,-.050f},{gz+.045f,-.046f},{rear,-.022f}},half,gunmetal,.010f);
    prism(m,octagon(.050f,.070f,.092f,.012f,.002f),rear-.045f,front+.01f,charcoal,.004f);
    ejectionPort(m,g,half,charcoal);box(m,{0,-.0505f,g.magazineSeat.z+.02f},{.030f,.0026f,.050f},hole,.0008f);
    if(lod<2)for(int side:{-1,1}){pin(m,side,half,-.028f,gz+.008f,.0050f);pin(m,side,half,-.028f,gz-.110f,.0050f);pin(m,side,half,.052f,rear-.060f,.0050f);box(m,{side*half,.062f,-.52f},{.0022f,.0045f,.26f},ember,.0005f);}
    cyl(m,basisZ({-half+.001f,-.026f,gz+.036f},{-1,0,0}),0,.006f,.0075f,slate,12,.0006f);
    cyl(arPart(out,"Barrel_Outer",ARS_METAL).mesh,T(0,bore,0),g.muzzle.z+.060f,front+.03f,.0205f,charcoal,28,.001f,.22f);
    auto& c=arPart(out,"Muzzle_Device",ARS_METAL).mesh;arRing(c,g.muzzle+Vec3(0,0,.034f),.0300f,.0125f,.068f,gunmetal,8);arRing(c,g.muzzle+Vec3(0,0,.002f),.0260f,.0122f,.004f,bright,28);
    if(lod<2)for(int side:{-1,1})for(int i=0;i<3;i++)box(c,g.muzzle+Vec3(side*.0280f,0,.016f+i*.018f),{.0040f,.022f,.0085f},hole,.0004f);
    auto& h=arPart(out,"Handguard",ARS_METAL).mesh;tubeMagazine(h,front,nose-.02f,.0185f,slate);
    prism(h,{{-.031f,.016f},{.031f,.016f},{.031f,.050f},{.018f,.072f},{-.018f,.072f},{-.031f,.050f}},front+.006f,nose+.030f,charcoal,.004f);
    if(lod<2){slots(h,.0312f,.034f,front-.02f,nose+.045f,6,.016f,hole,.58f);for(int i=0;i<6;i++)box(h,{0,.0721f,lerpf(front-.04f,nose+.07f,i/5.f)},{.0150f,.0018f,.028f},hole,.0005f);}
    prism(h,octagon(.066f,-.054f,.074f,.022f),nose+.044f,nose+.018f,gunmetal,.004f);
    rail(arPart(out,"Top_Rail",ARS_METAL).mesh,top,.088f,rear-.050f,front+.02f,lod,charcoal,.031f);
    shell(out,g);
    auto& a=arPart(out,"Action",ARS_POLYMER).mesh;const float cz=g.supportGrip.z;
    prism(a,octagon(.070f,-.074f,.010f,.020f,.018f),cz+.095f,cz-.095f,black,.006f);
    if(lod<2)for(int i=0;i<8;i++){const float z=cz-.074f+i*.021f;for(int side:{-1,1})box(a,{side*.0352f,-.032f,z},{.0036f,.036f,.0090f},black*.5f,.0010f);}
    for(int side:{-1,1})box(a,{side*.0215f,-.028f,cz+.125f},{.0045f,.014f,.080f},slate,.001f);
    auto& s=arPart(out,"Stock",ARS_POLYMER).mesh;
    slab(s,{{rear-.014f,.050f},{rear+.030f,.034f},{-.040f,.030f},{-.040f,-.104f},{-.068f,-.104f},{rear+.080f,-.046f},{rear-.014f,-.032f}},.0230f,black,.007f);
    if(lod<2)for(int side:{-1,1}){box(s,{side*.0231f,-.030f,-.120f},{.0028f,.028f,.100f},black*.5f,.001f);pin(s,side,.0235f,.010f,rear+.040f,.0060f,slate);}
    buttPad(out,-.018f,-.112f,.032f,.052f,lod,.026f);
    pistolGrip(arPart(out,"Grip",ARS_POLYMER).mesh,g.primaryGrip,-.22f,.047f,.066f,black,lod);
    triggerGroup(out,g);
    auto& i=arPart(out,"Sights",ARS_METAL).mesh;ironSights(i,g,top,front+.040f,top);shellCarrier(i,-half-.004f,.008f,-.400f,6,lod);
    holoSight(out,g,lod);
    return out;
}
}

ArsenalModel buildLightRifle(int number,int lod){return rifle(number,lod);}
ArsenalModel buildLightSmg(int number,int lod){return submachineGun(number,lod);}
ArsenalModel buildLightShotgun(int number,int lod){return shotgun(number,lod);}
