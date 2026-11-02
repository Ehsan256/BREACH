// Period weapons share their first-person, held-world and inventory geometry.
#include "game.h"
#include "models.h"
#include "models_prims.h"
#include "world_war.h"
using namespace mp;

WorldWarSight worldWarSight(int w) {
    switch(w) {
    case W_GARAND:   return {.079f,-.44f,-1.23f,.33f,true};
    case W_THOMPSON: return {.081f,-.43f,-1.09f,.34f,true};
    case W_KAR98:    return {.070f,-.73f,-1.28f,.43f,false};
    case W_MP40:     return {.080f,-.38f,-1.04f,.33f,false};
    case W_P38:      return {.0715f,-.171f,-.506f,.34f,false};
    default:        return {.0715f,-.171f,-.446f,.34f,false};
    }
}

namespace {
const Vec3 steel(.062f,.070f,.073f),park(.080f,.086f,.077f),edge(.14f,.15f,.15f),
    dark(.016f,.019f,.019f),walnut(.18f,.088f,.039f),laminate(.24f,.135f,.065f),
    bakelite(.095f,.048f,.031f),brass(.54f,.34f,.10f);
void block(MeshBuilder& b,Vec3 p,Vec3 s,Vec3 c,float bevel=.001f) {
    // Machined/stamped steel has flat planes and small chamfers, not inflated edges.
    pillow(b,T(p),s,c,bevel,7.f,24);
}
void rod(MeshBuilder& b,float z0,float z1,float r,Vec3 c,float y=.012f) {
    cyl(b,T(0,y,0),z0,z1,r,c,28,.0008f,.22f);
}
void ring(MeshBuilder& b,Vec3 p,float outer,float inner,float depth,Vec3 c,int segments=32) {
    // A real annulus: no polygon covers the aperture or muzzle bore.
    for(int j=0;j<segments;j++) {
        float a=2*PI*j/segments,d=2*PI*(j+1)/segments;
        auto pt=[&](float r,float t,float z){return p+Vec3(std::cos(t)*r,std::sin(t)*r,z);};
        Vec3 ro(std::cos((a+d)*.5f),std::sin((a+d)*.5f),0);
        auto quad=[&](Vec3 a,Vec3 d,Vec3 e,Vec3 f,Vec3 n){
            unsigned k=(unsigned)b.vertices.size();
            b.vertices.push_back({a,n,{0,0},c});b.vertices.push_back({d,n,{1,0},c});
            b.vertices.push_back({e,n,{1,1},c});b.vertices.push_back({f,n,{0,1},c});
            addTriFix(b,k,k+1,k+2);addTriFix(b,k,k+2,k+3);
        };
        float h=depth*.5f;
        quad(pt(outer,a,-h),pt(outer,d,-h),pt(inner,d,-h),pt(inner,a,-h),{0,0,-1});
        quad(pt(outer,d,h),pt(outer,a,h),pt(inner,a,h),pt(inner,d,h),{0,0,1});
        quad(pt(outer,a,h),pt(outer,d,h),pt(outer,d,-h),pt(outer,a,-h),ro);
        quad(pt(inner,d,h),pt(inner,a,h),pt(inner,a,-h),pt(inner,d,-h),-ro);
    }
}
void barrel(MeshBuilder& b,float muzzle,float breech,float r,Vec3 c,float y=.012f) {
    extrude(b,T(0,y,0),{Sec(muzzle,r*.94f,r*.94f),Sec(muzzle+.003f,r,r),Sec(breech,r*1.12f,r*1.12f)},32,c,.22f,false,true);
    ring(b,{0,y,muzzle+.001f},r*.94f,r*.47f,.002f,edge);
    ring(b,{0,y,muzzle+.012f},r*.49f,r*.45f,.022f,dark);
    rod(b,muzzle+.025f,muzzle+.026f,r*.45f,dark,y);
}
void screw(MeshBuilder& b,Vec3 p,float r=.004f) {
    cyl(b,basisZ(p,{1,0,0}),-.0008f,.0008f,r,edge,14,.0003f,.20f);
    block(b,p+Vec3(p.x>0?.001f:-.001f,0,0),{.0005f,.001f,r*1.5f},dark,.0001f);
}
void lever(MeshBuilder& b,Vec3 p,float length) {
    screw(b,p,.004f);block(b,p+Vec3(0,0,-length*.4f),{.003f,.005f,length},steel);
}
void trigger(MeshBuilder& b,float z,float y) {
    // Both sides of the stamped guard, centered around the trigger finger.
    for(int side:{-1,1})tube(b,{{side*.009f,y,z-.036f},{side*.009f,y-.031f,z-.042f},
        {side*.009f,y-.046f,z-.020f},{side*.009f,y-.043f,z+.021f},{side*.009f,y,z+.030f}},
        {.002f,.002f,.002f,.002f,.002f},steel,8);
    block(b,{0,y-.044f,z},{.020f,.003f,.038f},steel);
    tube(b,{{0,y,z-.015f},{0,y-.018f,z-.010f},{0,y-.028f,z-.002f}},{.003f,.003f,.002f},edge,10);
}
void frontSight(MeshBuilder& b,int w) {
    const auto s=worldWarSight(w);
    if(w==W_M1911||w==W_P38) {
        float base=w==W_P38?.0545f:.0575f;
        if(w==W_P38)block(b,{0,.0485f,s.frontZ},{.013f,.012f,.019f},steel,.001f);
        block(b,{0,(s.height+base)*.5f,s.frontZ},{.0036f,s.height-base,.013f},dark,.0004f);return;
    }
    block(b,{0,.040f,s.frontZ},{.036f,.012f,.027f},steel);
    block(b,{0,(s.height+.044f)*.5f,s.frontZ},{.0032f,s.height-.044f,.009f},dark,.0003f);
    if(w==W_KAR98||w==W_MP40) {
        // Hood protects the post, with a visible air gap around its tip.
        ring(b,{0,s.height-.005f,s.frontZ},.019f,.017f,.015f,steel);
        block(b,{0,(s.height-.024f+.020f)*.5f,s.frontZ},{.026f,s.height-.044f,.031f},steel);
    } else for(int side:{-1,1}) {
        pillow(b,T(side*.020f,(s.height+.013f+.044f)*.5f,s.frontZ)*RZ(side*-.13f),{.004f,s.height-.031f,.023f},steel,.001f,6,20);
    }
}
void rearSight(MeshBuilder& b,int w) {
    const auto s=worldWarSight(w);
    if(w==W_M1911||w==W_P38) {
        block(b,{0,s.height-.013f,s.rearZ},{.036f,.005f,.018f},steel);
        for(int side:{-1,1})block(b,{side*.0115f,s.height-.005f,s.rearZ},{.012f,.010f,.014f},dark,.0004f);
        return;
    }
    if(s.aperture) {
        block(b,{0,s.height-.027f,s.rearZ},{.045f,.010f,.040f},steel);
        block(b,{0,s.height-.017f,s.rearZ},{.011f,.014f,.007f},steel);
        ring(b,{0,s.height,s.rearZ},.011f,.0085f,.004f,dark);
        for(int side:{-1,1}) {
            block(b,{side*.024f,s.height-.006f,s.rearZ},{.005f,.038f,.033f},steel);
            if(w==W_GARAND) {
                cyl(b,basisZ({side*.035f,s.height-.020f,s.rearZ},{1,0,0}),-.005f,.005f,.015f,steel,24,.0007f);
                for(int i=0;i<16;i++){float a=i*2*PI/16;block(b,{side*.041f,s.height-.020f+std::sin(a)*.012f,s.rearZ+std::cos(a)*.012f},{.001f,.002f,.002f},edge,.0001f);}
            }
        }
    } else {
        // Open notch: the front post top and both rear shoulders share a height.
        block(b,{0,s.height-.014f,s.rearZ},{.039f,.008f,.023f},steel);
        for(int side:{-1,1})block(b,{side*.012f,s.height-.005f,s.rearZ},{.014f,.010f,.012f},dark,.0004f);
        if(w==W_KAR98) {
            block(b,{0,.045f,s.rearZ-.027f},{.031f,.012f,.102f},steel);
            for(int i=0;i<9;i++)for(int side:{-1,1})block(b,{side*.010f,.052f,s.rearZ-.065f+i*.009f},{i%2?.004f:.007f,.0006f,.0009f},edge,.0001f);
            block(b,{0,.052f,s.rearZ-.033f},{.042f,.009f,.013f},steel);
        } else block(b,{0,.046f,s.rearZ},{.043f,.013f,.043f},steel);
    }
}
void stock(MeshBuilder& wood,MeshBuilder& m,int w) {
    const bool kar=w==W_KAR98,thompson=w==W_THOMPSON;
    const Vec3 color=kar?laminate:walnut;
    const float end=thompson?.08f:.12f,front=thompson?.46f:kar?1.07f:1.12f;
    std::vector<Sec> s={Sec(end,.029f,.074f,0,-.082f,2.8f),Sec(end+.018f,.033f,.077f,0,-.082f,2.8f),
        Sec(.25f,.031f,.067f,0,-.070f,2.6f),Sec(.33f,.025f,.044f,0,-.048f,2.4f),
        Sec(.39f,.020f,.025f,0,-.048f),Sec(.44f,.021f,.025f,0,-.050f)};
    if(thompson)s.push_back(Sec(front,.024f,.024f,0,-.038f));
    else {
        s.push_back(Sec(.50f,kar?.026f:.031f,.028f,0,-.029f,2.8f));
        s.push_back(Sec(.61f,kar?.027f:.033f,.029f,0,-.025f,3.f));
        s.push_back(Sec(.80f,kar?.025f:.029f,.025f,0,-.020f,2.8f));
        s.push_back(Sec(front-.03f,.022f,.021f,0,-.013f,2.5f));
        s.push_back(Sec(front,.020f,.018f,0,-.012f,2.5f));
    }
    extrudeAxis(wood,{}, {0,0,-1},{1,0,0},{0,1,0},s,32,color,.32f,true,true);
    pillow(m,T(0,-.082f,-end),{.067f,.156f,.010f},steel,.002f,2.8f,28);
    for(int i=0;i<12;i++)block(m,{0,-.145f+i*.011f,-end+.0054f},{.040f,.001f,.0008f},dark,.0001f);
    if(!thompson) {
        // Separate metal bands; the original bands accidentally used the wood material.
        for(float z:{kar?-.85f:-.97f,kar?-1.055f:-1.09f}) {
            std::vector<Sec> band={Sec(z-.009f,.027f,.032f,0,-.002f,2.6f),Sec(z+.009f,.027f,.032f,0,-.002f,2.6f)};
            extrude(m,Mat4(),band,28,steel,.24f,false,false);
        }
        for(int side:{-1,1})block(wood,{side*(kar?.025f:.030f),-.016f,-.78f},{.001f,.004f,.19f},color*.55f);
    }
    for(float z:{-.23f,thompson?-.87f:-.96f}) {
        tube(m,{{-.014f,-.068f,z},{-.020f,-.087f,z},{.020f,-.087f,z},{.014f,-.068f,z}}, {.002f,.002f,.002f,.002f},steel,8);
    }
}
void receiverRails(MeshBuilder& b,float z,float length,float width,float y,Vec3 c) {
    for(int side:{-1,1})block(b,{side*width*.5f,y,z},{.010f,.032f,length},c);
    block(b,{0,y-.019f,z},{width+.010f,.008f,length},dark);
}
void pistolSlide(MeshBuilder& b,float z0,float z1,bool bore) {
    // Period slides have a rounded crown over flat sides, not a modern square slab.
    std::vector<Vec2> outline={{-.024f,.010f},{.024f,.010f},{.024f,.034f}};
    for(int i=1;i<=24;i++){float a=i*PI/24;outline.push_back({std::cos(a)*.024f,.034f+std::sin(a)*.024f});}
    auto vertex=[&](Vec3 p,Vec3 n){b.vertices.push_back({p,n,{p.x*5,p.z*5},steel});return (unsigned)b.vertices.size()-1;};
    auto quad=[&](Vec3 a,Vec3 d,Vec3 e,Vec3 f,Vec3 n){
        unsigned k=vertex(a,n);vertex(d,n);vertex(e,n);vertex(f,n);
        addTriFix(b,k,k+1,k+2);addTriFix(b,k,k+2,k+3);
    };
    for(size_t i=0;i<outline.size();i++) {
        Vec2 p=outline[i],q=outline[(i+1)%outline.size()];
        Vec3 a(p.x,p.y,z0),d(q.x,q.y,z0),e(q.x,q.y,z1),f(p.x,p.y,z1);
        if(i>=2&&i+1<outline.size()) {
            Vec3 np=normalize(Vec3(p.x,p.y-.034f,0)),nq=normalize(Vec3(q.x,q.y-.034f,0));
            unsigned k=vertex(a,np);vertex(d,nq);vertex(e,nq);vertex(f,np);
            addTriFix(b,k,k+1,k+2);addTriFix(b,k,k+2,k+3);
        } else quad(a,d,e,f,normalize(Vec3(q.y-p.y,p.x-q.x,0)));
        Vec3 pa=normalize(Vec3(p.x,p.y-.031f,0))*.012f,qa=normalize(Vec3(q.x,q.y-.031f,0))*.012f;
        for(float z:{z0,z1}) {
            Vec3 n(0,0,z==z0?-1.f:1.f),aa(p.x,p.y,z),bb(q.x,q.y,z);
            if(bore)quad(aa,bb,Vec3(qa.x,.031f+qa.y,z),Vec3(pa.x,.031f+pa.y,z),n);
            else {unsigned k=vertex({0,.031f,z},n);vertex(aa,n);vertex(bb,n);addTriFix(b,k,k+1,k+2);}
        }
        if(bore)quad({pa.x,.031f+pa.y,z0},{qa.x,.031f+qa.y,z0},{qa.x,.031f+qa.y,z1},{pa.x,.031f+pa.y,z1},-normalize(pa+qa));
    }
}
void finish(MeshBuilder& b,int slot,int w) {
    // Stable world/model-space UVs keep grain lengthwise and small parts at the same texel scale.
    for(auto& v:b.vertices) {
        if(slot==1) {
            bool grip=w==W_P38||w==W_M1911||(w==W_THOMPSON&&v.pos.y<-.052f&&v.pos.z<-.44f&&v.pos.z>-.54f);
            v.uv=grip?Vec2(v.pos.z*5.f,v.pos.y*5.f):std::fabs(v.normal.z)>.8f?
                Vec2(v.pos.x*4.f,v.pos.y*4.f):Vec2((v.pos.y+v.pos.x*.35f)*4.f,-v.pos.z*2.f);
        } else {
            const Vec3 n=v.normal;
            v.uv=std::fabs(n.z)>std::max(std::fabs(n.x),std::fabs(n.y))?Vec2(v.pos.x*5.f,v.pos.y*5.f):
                std::fabs(n.x)>std::fabs(n.y)?Vec2(v.pos.y*5.f,v.pos.z*5.f):Vec2(v.pos.x*5.f,v.pos.z*5.f);
        }
    }
}
}

void buildWorldWarWeapon(int w,MeshBuilder* b) {
    auto& m=b[VMM_METAL];auto& wood=b[VMM_TAN];auto& black=b[VMM_BLACK];
    if(w==W_GARAND||w==W_KAR98) {
        bool kar=w==W_KAR98;stock(wood,m,w);
        barrel(m,kar?-1.34f:-1.29f,-.62f,kar?.0115f:.013f,kar?steel:park);
        receiverRails(m,-.535f,.19f,kar?.043f:.052f,.015f,kar?steel:park);
        if(kar) {
            rod(m,-.665f,-.601f,.028f,steel,.019f);
            rod(m,-.477f,-.444f,.025f,steel,.019f);
            block(m,{0,-.054f,-.54f},{.049f,.009f,.155f},steel);
            lever(m,{-.030f,.014f,-.47f},.029f);
            // Slender top handguard, stepped barrel and cleaning rod.
            extrudeAxis(wood,{}, {0,0,-1},{1,0,0},{0,1,0},{Sec(.67f,.026f,.014f,0,.019f),Sec(.78f,.025f,.014f,0,.019f),Sec(.85f,.023f,.012f,0,.018f)},28,laminate,.3f);
            rod(m,-1.20f,-.91f,.0028f,edge,-.018f);
            screw(m,{.029f,-.020f,-.56f},.006f);
        } else {
            block(m,{0,.025f,-.425f},{.065f,.030f,.041f},park,.002f);
            block(m,{0,-.060f,-.515f},{.059f,.018f,.155f},park,.002f);
            for(auto span:{Vec2(.65f,.83f),Vec2(.855f,1.085f)})
                extrudeAxis(wood,{}, {0,0,-1},{1,0,0},{0,1,0},{Sec(span.x,.028f,.018f,0,.013f),Sec(span.y-.015f,.025f,.016f,0,.013f),Sec(span.y,.023f,.014f,0,.013f)},28,walnut,.3f);
            rod(m,-1.25f,-1.075f,.015f,park,-.023f);
            rod(m,-1.26f,-1.24f,.017f,steel,-.023f);
            block(m,{.035f,-.006f,-.79f},{.009f,.013f,.43f},park);
            lever(m,{-.037f,.010f,-.53f},.025f); // clip latch
            block(m,{0,-.063f,-.482f},{.006f,.020f,.019f},steel); // safety
        }
        trigger(m,-.445f,-.061f);rearSight(m,w);frontSight(m,w);
    } else if(w==W_THOMPSON) {
        stock(wood,m,w);
        block(m,{0,.007f,-.57f},{.066f,.060f,.31f},park,.002f);
        block(m,{0,-.030f,-.56f},{.052f,.018f,.28f},steel);
        block(black,{.0335f,.012f,-.597f},{.001f,.019f,.084f},dark);
        block(m,{.034f,.018f,-.661f},{.003f,.029f,.012f},edge);
        barrel(m,-1.13f,-.71f,.014f,steel);
        rod(m,-.76f,-.71f,.023f,steel);
        extrudeAxis(wood,{}, {0,0,-1},{1,0,0},{0,1,0},{Sec(.755f,.030f,.026f,0,-.019f,3),Sec(.78f,.034f,.030f,0,-.021f,3),Sec(.93f,.031f,.027f,0,-.02f,3),Sec(.97f,.024f,.022f,0,-.016f,3)},28,walnut,.3f);
        pillow(wood,T(0,-.128f,-.49f)*RX(-.18f),{.049f,.17f,.068f},walnut,.007f,2.8f,28);
        for(int side:{-1,1})screw(m,{side*.025f,-.12f,-.49f});
        trigger(m,-.56f,-.047f);rearSight(m,w);frontSight(m,w);
        block(m,{0,-.054f,-.67f},{.047f,.025f,.065f},steel);
        lever(m,{-.035f,-.014f,-.48f},.026f);lever(m,{-.035f,-.014f,-.52f},.022f);
        block(m,{-.033f,-.043f,-.63f},{.008f,.027f,.012f},steel);
        for(int i=0;i<3;i++)screw(m,{-.034f,.009f,-.57f-i*.024f},.0028f);
    } else if(w==W_MP40) {
        // Split tubular receiver leaves a real charging slot for the moving bolt.
        rod(m,-.73f,-.565f,.030f,steel);rod(m,-.455f,-.31f,.030f,steel);
        block(m,{0,.012f,-.51f},{.045f,.048f,.115f},steel,.002f);
        block(black,{-.025f,.019f,-.51f},{.003f,.012f,.12f},dark);
        rod(m,-.326f,-.31f,.033f,steel);
        barrel(m,-1.08f,-.73f,.012f,steel);
        pillow(wood,T(0,-.040f,-.49f),{.067f,.064f,.32f},bakelite,.004f,4.5f,28);
        pillow(wood,T(0,-.13f,-.47f)*RX(-.15f),{.049f,.16f,.070f},bakelite,.007f,3.4f,28);
        for(int side:{-1,1}) {
            for(int i=0;i<11;i++)block(wood,{side*.0245f,-.076f-i*.010f,-.47f},{.001f,.0018f,.046f},bakelite*.6f,.0003f);
            screw(m,{side*.027f,-.126f,-.468f});screw(m,{side*.035f,-.035f,-.37f});
            cyl(m,basisZ({side*.040f,-.042f,-.32f},{1,0,0}),-.006f,.006f,.015f,steel,20,.001f);
            tube(m,{{side*.042f,-.048f,-.32f},{side*.055f,-.075f,-.12f},{side*.055f,-.095f,.09f}}, {.006f,.006f,.006f},steel,12);
            block(m,{side*.054f,-.15f,.085f},{.009f,.115f,.020f},steel,.001f);
        }
        block(m,{0,-.207f,.085f},{.112f,.012f,.023f},steel,.001f);
        block(m,{0,-.070f,-.70f},{.056f,.125f,.064f},steel,.002f);
        for(int side:{-1,1})for(int i=0;i<4;i++)block(m,{side*.0282f,-.041f-i*.020f,-.70f},{.0008f,.002f,.046f},edge*.7f,.0002f);
        screw(m,{.030f,-.038f,-.70f},.007f);
        rearSight(m,w);frontSight(m,w);trigger(m,-.53f,-.055f);
        rod(m,-.79f,-.74f,.022f,steel);
        for(int i=0;i<7;i++)rod(m,-.786f+i*.006f,-.784f+i*.006f,.0225f,dark);
        block(wood,{0,-.010f,-.93f},{.025f,.034f,.048f},bakelite,.002f);
    } else {
        bool p38=w==W_P38;
        pillow(m,T(0,-.093f,-.182f)*RX(-.34f),{.043f,.143f,.071f},steel,.004f,4,28);
        for(int side:{-1,1}) {
            pillow(wood,T(side*.024f,-.095f,-.182f)*RX(-.34f),{.008f,.126f,.061f},p38?bakelite:walnut,.002f,4,24);
            for(float y:{-.056f,-.137f})screw(m,{side*.029f,y,-.182f+(y+.095f)*.35f},.004f);
            if(p38)for(int i=0;i<14;i++)block(wood,{side*.0284f,-.053f-i*.006f,-.182f+(.042f-i*.006f)*.35f},{.0008f,.0018f,.047f},bakelite*.6f,.0002f);
        }
        block(m,{0,-.010f,-.256f},{.046f,.029f,p38?.19f:.205f},steel,.001f);
        if(p38) {barrel(m,-.53f,-.26f,.012f,steel,.032f);frontSight(m,w);}
        else {
            // Barrel/bushing stay on the frame while the slide cycles.
            barrel(m,-.466f,-.30f,.0105f,edge,.031f);
            rod(m,-.457f,-.33f,.007f,steel,.009f);
            block(m,{0,-.042f,-.147f},{.033f,.018f,.040f},steel);
        }
        trigger(m,-.267f,-.026f);
        lever(m,{-.026f,.006f,-.227f},.044f);lever(m,{-.029f,.006f,-.168f},.023f);
        block(m,{0,.021f,-.135f},{.016f,.031f,.018f},steel);
        for(int i=0;i<5;i++)block(m,{0,.038f,-.13f+i*.002f},{.014f,.001f,.0008f},edge,.0001f);
        block(m,{0,-.025f,-.139f},{.025f,.011f,.025f},steel);
    }
    for(int slot=0;slot<3;slot++)finish(b[slot],slot,w);
}

void buildWorldWarMagazine(MeshBuilder& b,int w) {
    if(w==W_GARAND||w==W_KAR98) {
        bool garand=w==W_GARAND;
        if(garand) {
            // Eight cartridges in two staggered columns inside the en-bloc clip.
            for(int side:{-1,1})block(b,{side*.010f,-.007f,-.013f},{.002f,.035f,.025f},steel);
            block(b,{0,-.025f,-.013f},{.022f,.003f,.025f},steel);
        } else block(b,{0,0,-.022f},{.054f,.008f,.009f},steel);
        int n=garand?8:5;
        for(int i=0;i<n;i++) {
            float x=garand?(i%2?1:-1)*.0047f:(i-2)*.010f,y=garand?.010f-(i/2)*.009f-(i%2)*.003f:.007f;
            cyl(b,T(x,y,0),-.027f,.014f,.0042f,brass,12,.0006f,.2f);
            extrude(b,T(x,y,0),{Sec(.014f,.0034f,.0034f),Sec(.024f,.0025f,.0025f),Sec(.030f,.0003f,.0003f)},12,Vec3(.38f,.19f,.09f),.2f);
            cyl(b,T(x,y,0),-.028f,-.026f,.0046f,brass,12);
        }
    } else {
        bool pistol=w==W_M1911||w==W_P38;float h=pistol?.13f:.23f,depth=pistol?.050f:.059f;
        block(b,{0,0,0},{pistol?.030f:.032f,h,depth},steel,.001f);
        block(b,{0,-h*.5f,0},{.038f,.006f,depth+.006f},edge*.65f);
        for(int side:{-1,1}) {
            if(pistol)for(int i=0;i<6;i++) {
                cyl(b,basisZ({side*.0153f,.043f-i*.017f,0},{1,0,0}),-.0002f,.0002f,.0023f,dark,10);
            } else for(float z:{-depth*.30f,depth*.30f})block(b,{side*.0162f,-.005f,z},{.001f,h*.85f,.002f},edge*.7f,.0003f);
            block(b,{side*.013f,h*.5f+.001f,0},{.004f,.006f,depth*.7f},steel,.0004f);
        }
        cyl(b,T(0,h*.5f-.002f,0),-.017f,.017f,.004f,brass,12,.001f,.2f);
    }
    finish(b,0,w);
}

void buildWorldWarAction(MeshBuilder& b,int w) {
    if(w==W_M1911||w==W_P38) {
        bool p38=w==W_P38;
        // Split slide rails around the open ejection port; P38 has its characteristic open top.
        pistolSlide(b,p38?-.264f:-.2795f,p38?-.144f:-.1425f,false);
        if(p38) {
            for(int side:{-1,1})block(b,{side*.019f,.023f,-.312f},{.012f,.028f,.10f},steel);
            block(b,{0,.025f,-.365f},{.045f,.031f,.025f},steel,.002f);
        } else {
            pistolSlide(b,-.460f,-.336f,true);
            block(b,{-.019f,.034f,-.307f},{.011f,.047f,.061f},steel);
            block(b,{.019f,.018f,-.307f},{.011f,.015f,.061f},steel);
            block(b,{0,.010f,-.307f},{.039f,.008f,.061f},steel);
            frontSight(b,w);
        }
        rearSight(b,w);
        for(int side:{-1,1})for(int i=0;i<9;i++)block(b,{side*.0246f,.033f,-.165f-i*.006f},{.0007f,.031f,.0016f},dark,.0002f);
        if(p38)lever(b,{-.026f,.038f,-.19f},.020f);
        // Narrow wear line on the machined lower slide rail.
        for(int side:{-1,1})block(b,{side*.0247f,.013f,p38?-.204f:-.211f},{.0005f,.001f,.11f},edge,.0001f);
    } else if(w==W_KAR98) {
        rod(b,-.61f,-.455f,.018f,edge*.85f,.019f);
        block(b,{.016f,.031f,-.55f},{.006f,.008f,.095f},steel);
        rod(b,-.457f,-.422f,.016f,steel,.019f);
        block(b,{.007f,.041f,-.434f},{.019f,.006f,.013f},steel);
        tube(b,{{.015f,.030f,-.49f},{.052f,.030f,-.49f},{.071f,.012f,-.49f},{.075f,-.016f,-.49f}}, {.005f,.005f,.006f,.006f},steel,14);
        ellipsoid(b,T(.075f,-.016f,-.49f),{.011f,.011f,.011f},steel,20,14);
    } else if(w==W_GARAND) {
        block(b,{0,.032f,-.542f},{.043f,.027f,.105f},park,.002f);
        for(int i=0;i<7;i++)block(b,{-.008f+i*.003f,.046f,-.542f},{.0007f,.0005f,.087f},dark,.0001f);
        block(b,{.034f,.016f,-.50f},{.014f,.019f,.065f},park);
        block(b,{.048f,.020f,-.48f},{.023f,.009f,.021f},steel);
    } else if(w==W_THOMPSON) {
        block(b,{.0345f,.012f,-.61f},{.002f,.017f,.06f},edge*.75f);
        cyl(b,basisZ({.047f,.010f,-.57f},{1,0,0}),-.012f,.012f,.005f,steel,16,.0005f);
        block(b,{.060f,.010f,-.57f},{.007f,.018f,.025f},steel);
    } else {
        block(b,{-.025f,.019f,-.52f},{.003f,.010f,.062f},edge*.65f);
        cyl(b,basisZ({-.040f,.020f,-.50f},{1,0,0}),-.015f,.015f,.005f,steel,16,.0005f);
        cyl(b,basisZ({-.056f,.020f,-.50f},{1,0,0}),-.004f,.004f,.009f,steel,20,.0007f);
    }
    finish(b,0,w);
}
