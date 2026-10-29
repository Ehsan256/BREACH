#include "game.h"
#include "models.h"
#include "extraction.h"
#include <cmath>
#include <algorithm>

namespace {
Mesh meshes[XC_COUNT][8];bool built=false;
bool low(int k){return k==XC_STALKER||k==XC_LURKER;}
Vec3 flesh(int k){return k==XC_SPITTER?Vec3(.27f,.36f,.18f):k==XC_CHOIR?Vec3(.49f,.44f,.37f):k==XC_HARROW?Vec3(.25f,.18f,.20f):Vec3(.31f,.34f,.29f);}
Vec3 core(int k){return k==XC_SPITTER?Vec3(.65f,1.4f,.10f):k==XC_CHOIR?Vec3(.22f,1.1f,1.3f):Vec3(1.45f,.27f,.08f);}
Mat4 base(const Enemy& e) {
    float fall=e.alive?0:clampf(e.deathTime/1.1f,0,1);
    float lift=e.alive && e.chargeT>0?std::sin(clampf(e.chargeT,0,1)*PI)*.35f:0;
    return Mat4::translation(e.pos+Vec3(0,lift+fall*.3f,0))*Mat4::rotationY(e.yaw)*Mat4::rotationZ(fall*1.48f)*Mat4::scaling(Vec3(e.scale));
}
Vec3 bodyCenter(int k){return low(k)?Vec3(0,.65f,.04f):Vec3(0,1.12f,.12f);}
Vec3 headCenter(int k){return low(k)?Vec3(0,.79f,-.57f):Vec3(0,1.72f,-.24f);}
}

// These meshes are authored from continuous smooth surfaces: shell plates,
// segmented vertebrae, exposed tendons, mandibles and articulated limbs. There
// are no zombie face billboards or soldier bodies in this roster.
void extractionBuildMesh(int k,int part,MeshBuilder& b) {
    if(k<0||k>=XC_COUNT||part<0||part>7)return;
    Vec3 skin=flesh(k),shell=skin*.38f,bone(.42f,.38f,.26f),glow=core(k);
    bool crawl=low(k),heavy=k==XC_BRUTE||k==XC_WARDEN;
    if(part==0) {
        b.addSphere({0,0,0},crawl?Vec3(.40f,.24f,.60f):Vec3(heavy?.58f:.40f,.57f,.30f),skin,20,14);
        b.addSphere({0,-.25f,.10f},{.29f,.33f,.29f},shell,16,10);
        // Exposed rib arches and longitudinal tendons break up the smooth torso.
        if(!crawl)for(int j=0;j<6;j++)for(int s:{-1,1}) {
            float y=-.32f+j*.12f,w=(heavy?.50f:.34f)*(1-std::fabs(j-3)*.09f);
            b.addCapsule({s*.07f,y,-.30f},{s*w,y+.06f,-.22f},.026f,8,bone*.70f);
            b.addCapsule({s*w,y+.06f,-.22f},{s*w*1.1f,y+.07f,.03f},.023f,8,shell);
        }
        for(int i=0;i<7;i++) {
            float y=crawl?.15f:-.35f+i*.13f,z=crawl?-.42f+i*.15f:.24f;
            b.addSphere({0,y,z},{.15f,.085f,.13f},bone*.7f,12,6);
            for(int s:{-1,1}) {
                b.addCapsule({s*.10f,y,z},{s*(.34f+(i%2)*.035f),y-.04f,z-.15f},.055f,8,shell);
                if(k>=XC_WARDEN||k==XC_HUNTER)b.addCapsule({s*.28f,y,z},{s*.55f,y+.2f,z+.06f},.045f,8,bone);
            }
        }
        if(k==XC_SPITTER)for(int i=0;i<5;i++)b.addSphere({(i%2?1:-1)*.26f,-.28f+i*.12f,.25f},{.19f,.18f,.16f},glow*.45f,14,10);
        if(k==XC_SIREN||k==XC_CHOIR)for(int i=0;i<3;i++) {
            float x=(i-1)*.25f;b.addCapsule({x,-.15f,-.22f},{x,.48f,-.27f},.08f,10,bone*.7f);
        }
    } else if(part==1) {
        if(k==XC_SIREN||k==XC_CHOIR) {
            // A hollow horn with a visible dark throat; separate teeth around its rim.
            b.addLathe({{.09f,-.22f},{.11f,-.10f},{.18f,.1f},{.32f,.25f},{.29f,.29f},{.23f,.12f},{.10f,-.1f}},20,skin,Vec3(),false);
            b.addSphere({0,-.10f,0},{.09f,.07f,.09f},Vec3(.025f),12,6);
            for(int i=0;i<12;i++){float a=i*PI/6;b.addCapsule({std::cos(a)*.29f,.25f,std::sin(a)*.29f},{std::cos(a)*.22f,.34f,std::sin(a)*.22f},.022f,6,bone);}
        } else {
            b.addSphere({0,0,0},{.245f,.23f,.32f},skin,20,14);
            b.addSphere({0,.08f,.02f},{.25f,.18f,.27f},shell,18,12);
            b.addSphere({0,-.08f,-.24f},{.16f,.11f,.10f},Vec3(.018f,.015f,.013f),16,8);
            for(int s:{-1,1}) {
                b.addCapsule({s*.15f,-.03f,-.20f},{s*.21f,-.21f,-.36f},.065f,10,bone);
                b.addCapsule({s*.21f,-.21f,-.36f},{s*.07f,-.20f,-.47f},.035f,8,bone);
                for(int i=0;i<3;i++)b.addSphere({s*(.11f+i*.037f),.06f,-.27f+i*.022f},{.027f,.018f,.035f},glow,10,6);
                if(heavy||k==XC_HARROW)b.addCapsule({s*.16f,.17f,.06f},{s*.37f,.5f,.20f},.055f,8,bone);
            }
            for(int i=0;i<7;i++)b.addCapsule({(i-3)*.035f,-.04f,-.32f},{(i-3)*.035f,-.14f,-.34f},.014f,6,bone);
        }
    } else if(part==2||part==3) {
        float r=part==2?(heavy?.18f:.105f):.07f;
        b.addCapsule({0,0,0},{0,-.49f,0},r,12,skin);
        b.addSphere({0,-.08f,.02f},{r*1.3f,.20f,r*1.1f},shell,14,8);
        for(int i=0;i<3;i++)b.addCapsule({-.025f+i*.024f,-.12f,-r},{-.025f+i*.024f,-.42f,-r*.75f},.016f,6,bone*.65f);
    } else if(part==4) {
        b.addSphere({0,0,0},{.12f,.09f,.16f},shell,12,8);
        for(int i=0;i<3;i++){float x=(i-1)*.09f;b.addCapsule({x,0,-.06f},{x*1.3f,-.04f,-.32f},.03f,8,bone);}
    } else if(part==5) {
        b.addSphere({0,0,0},{.18f,.22f,.08f},glow,18,12);
        for(int i=0;i<5;i++)b.addCapsule({-.16f,-.16f+i*.08f,-.035f},{.16f,-.16f+i*.08f,-.035f},.012f,6,bone*.6f);
    } else if(part==6) {
        b.addSphere({0,0,0},{heavy?.27f:.23f,.40f,.10f},shell,18,12);
        for(int j=0;j<5;j++)b.addCapsule({-.18f,-.28f+j*.13f,-.06f},{.18f,-.20f+j*.13f,-.06f},.018f,8,bone*.45f);
        for(int s:{-1,1})b.addCapsule({s*.15f,.1f,0},{s*.34f,.40f,.05f},.055f,8,bone*.8f);
    } else { // long tail / sensory antenna
        b.addCapsule({0,0,0},{0,0,.45f},.07f,10,skin);
        b.addCapsule({0,0,.45f},{0,.18f,.8f},.035f,8,bone);
    }
    // Deterministic mottling and small surface irregularities, without extra textures.
    if(part!=5)for(auto& v:b.vertices) {
        float n=std::sin(v.pos.x*37+v.pos.z*19)*std::sin(v.pos.y*43-v.pos.z*31);
        float vein=std::pow(std::max(0.f,std::sin(v.pos.y*58+std::sin(v.pos.x*27)*2)),10.f);
        v.color=v.color*(.86f+n*.12f-vein*.16f);
        v.pos+=v.normal*(n*.006f);
    }
}

void extractionEmitParts(const Enemy& e,float time,const std::function<void(const Mat4&,int)>& emit) {
    int k=e.creature;if(k<0||k>=XC_COUNT)return;
    Mat4 root=base(e);bool crawl=low(k),heavy=k==XC_BRUTE||k==XC_WARDEN;
    float gait=e.walkPhase,bob=e.alive?std::sin(gait*2)*std::min(.035f,e.animSpd*.007f):0;
    float breath=e.alive?std::sin(time*2.2f+e.seed)*.012f:0;
    float wind=e.tele,hit=e.hitFlash>0?std::sin(e.hitFlash*35)*.10f:0;
    auto part=[&](int p,const Mat4& m){emit(root*m,EXTRACTION_MESH_ID+k*8+p);};
    Vec3 torso=bodyCenter(k)+Vec3(0,bob+breath,0);
    part(0,Mat4::translation(torso)*Mat4::rotationX(-wind*.17f+hit));
    Vec3 head=headCenter(k)+Vec3(0,bob,0);
    part(1,Mat4::translation(head)*Mat4::rotationX((k==XC_SIREN||k==XC_CHOIR?-1.0f:0)-wind*.4f));
    if(k==XC_CHOIR)for(int s:{-1,1})part(1,Mat4::translation(head+Vec3(s*.37f,-.19f,.13f))*Mat4::rotationZ(-s*.5f)*Mat4::rotationX(-.8f));
    int pairs=crawl||k>=XC_WARDEN?3:2;
    for(int p=0;p<pairs;p++)for(int s:{-1,1}) {
        float phase=gait+p*2.1f+(s>0?PI:0);float swing=e.alive?std::sin(phase)*.55f:0;
        float py=crawl?.65f:(p==0?1.38f:1.01f),pz=crawl?(-.35f+p*.35f):(p==0?0:p==1?.16f:.48f);
        Mat4 hip=Mat4::translation({s*(heavy?.52f:.33f),py,pz})*Mat4::rotationZ(s*(crawl?1.0f:(p==0?.7f:.12f)))*Mat4::rotationX(swing+(p==0?-wind*.85f:0));
        part(2,hip);Mat4 knee=hip*Mat4::translation({0,-.48f,0})*Mat4::rotationX(-.35f-std::max(0.0f,-swing)*.6f);
        part(3,knee);part(4,knee*Mat4::translation({0,-.49f,-.06f}));
    }
    if(k==XC_STALKER||k==XC_HUNTER||k==XC_HARROW)for(int j=0;j<2;j++)part(7,Mat4::translation(torso+Vec3(0,-.1f,.3f+j*.35f))*Mat4::rotationY(std::sin(gait*.5f+j)*.25f));
    part(5,Mat4::translation(torso+Vec3(0,.04f,crawl?-.44f:-.31f)));
    if(heavy||k==XC_HARROW)for(int s:{-1,1}) {
        float open=e.exRecover>0?.85f:(e.exArmor<=0?.55f:.08f);
        part(6,Mat4::translation(torso+Vec3(s*(.18f+open*.25f),.05f,-.34f))*Mat4::rotationY(s*open));
    }
}
void extractionDrawMesh(int id) {
    int n=id-EXTRACTION_MESH_ID;if(n<0||n>=XC_COUNT*8)return;
    if(!built){for(int k=0;k<XC_COUNT;k++)for(int p=0;p<8;p++){MeshBuilder b;extractionBuildMesh(k,p,b);meshes[k][p]=b.build();}built=true;}
    meshes[n/8][n%8].draw();
}
void extractionDestroyMeshes(){for(auto& m:meshes)for(auto& p:m)p.destroy();built=false;}
bool extractionRay(const Enemy& e,const Vec3& ro,const Vec3& rd,float maxT,float& t,float& mult) {
    float s=std::sin(e.yaw),c=std::cos(e.yaw);Vec3 q=ro-e.pos;
    Vec3 o(c*q.x-s*q.z,q.y,s*q.x+c*q.z),d(c*rd.x-s*rd.z,rd.y,s*rd.x+c*rd.z);
    o=o/e.scale;d=d/e.scale;float best=maxT;bool found=false;int k=e.creature;
    auto ellipsoid=[&](Vec3 mid,Vec3 r,float m) {
        Vec3 a((o.x-mid.x)/r.x,(o.y-mid.y)/r.y,(o.z-mid.z)/r.z),b(d.x/r.x,d.y/r.y,d.z/r.z);
        float A=dot(b,b),B=dot(a,b),C=dot(a,a)-1,disc=B*B-A*C;
        if(disc<0||A<1e-9f)return;float v=(-B-std::sqrt(disc))/A;if(v<.001f)v=(-B+std::sqrt(disc))/A;
        if(v>.001f&&v<best){best=v;mult=m;found=true;}
    };
    ellipsoid(bodyCenter(k),low(k)?Vec3(.45f,.3f,.66f):Vec3(k==XC_WARDEN||k==XC_BRUTE?.63f:.46f,.63f,.37f),1);
    ellipsoid(headCenter(k),Vec3(.27f,.27f,.34f),2.6f);
    // Bright vent on the chest is also a precision weak point while exposed.
    if(e.exRecover>0||e.exArmor<=0)ellipsoid(bodyCenter(k)+Vec3(0,.04f,low(k)?-.45f:-.34f),Vec3(.18f,.22f,.09f),2.6f);
    if(found)t=best;return found;
}
