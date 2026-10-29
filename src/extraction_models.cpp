#include "game.h"
#include "models.h"
#include "extraction.h"
#include "extraction_animation.h"
#include "extraction_assets.h"
#include <cmath>
#include <algorithm>

namespace {
Mesh meshes[XC_COUNT][8];bool built=false;
bool low(int k){return k==XC_STALKER||k==XC_LURKER;}
Vec3 flesh(int k){return k==XC_SPITTER?Vec3(.21f,.24f,.15f):k==XC_CHOIR?Vec3(.30f,.28f,.25f):k==XC_HARROW?Vec3(.23f,.15f,.16f):Vec3(.25f,.24f,.20f);}
Vec3 core(int k){return k==XC_SPITTER?Vec3(.48f,.70f,.13f):k==XC_CHOIR?Vec3(.20f,.60f,.63f):Vec3(.83f,.25f,.10f);}
float ease(float x){x=clampf(x,0,1);return x*x*(3-2*x);}
Mat4 base(const Enemy& e) {
    float fall=e.alive?0:ease(e.deathTime/(e.creature>=XC_WARDEN?1.25f:.95f));
    float side=std::sin(e.seed*7.3f)>=0?1.f:-1.f;
    float lift=e.animLeanF*.12f;
    // Crouch into the fall, settle on one shoulder, then hold the corpse still.
    float sink=std::sin(fall*PI)*.13f;
    float resting=low(e.creature)?.22f:.40f;
    return Mat4::translation(e.pos+Vec3(0,(lift*(1-fall)+fall*resting-sink)*e.scale,0))*
        Mat4::rotationY(e.yaw)*Mat4::rotationZ(side*fall*1.49f)*
        Mat4::rotationX(fall*.13f)*Mat4::scaling(Vec3(e.scale));
}
Vec3 bodyCenter(int k){return low(k)?Vec3(0,.65f,.04f):Vec3(0,1.12f,.12f);}
Vec3 headCenter(int k){return low(k)?Vec3(0,.79f,-.57f):Vec3(0,1.72f,-.24f);}

// Align a bone built along local -Y to its two joint centres.
Mat4 segment(const Vec3& from,const Vec3& to) {
    Vec3 y=normalize(from-to),hint=std::fabs(y.z)<.9f?Vec3(0,0,1):Vec3(1,0,0);
    Vec3 x=normalize(cross(y,hint)),z=cross(x,y);Mat4 m;
    m.m[0]=x.x;m.m[1]=x.y;m.m[2]=x.z;m.m[4]=y.x;m.m[5]=y.y;m.m[6]=y.z;
    m.m[8]=z.x;m.m[9]=z.y;m.m[10]=z.z;m.m[12]=from.x;m.m[13]=from.y;m.m[14]=from.z;
    return m;
}
void thorn(MeshBuilder& b,Vec3 from,Vec3 to,float radius,Vec3 color) {
    size_t first=b.vertices.size();float len=length(to-from);
    b.addLathe({{.002f,-len},{radius*.25f,-len*.78f},{radius*.66f,-len*.38f},{radius,0}},8,color);
    Mat4 m=segment(from,to);
    for(size_t i=first;i<b.vertices.size();i++){b.vertices[i].pos=m.transformPoint(b.vertices[i].pos);b.vertices[i].normal=m.transformDir(b.vertices[i].normal);}
}
}

void extractionAnimate(Enemy& e,float dt) {
    if(e.creature<0||e.creature>=XC_COUNT)return;
    dt=clampf(dt,0,.1f);
    auto follow=[&](float& x,float target,float rate){x+=(target-x)*(1-std::exp(-rate*dt));};
    // Extraction owns these otherwise-unused render channels. No combat state,
    // hit volume or network data depends on them.
    // LAN actors are passive to local AI, but still animate their replicated travel.
    float travel=e.alive?smoothstepf(.08f,2.5f,std::max(0.f,e.animSpd)):0;
    follow(e.animReach,travel,10);
    follow(e.animAim,e.alive?ease(e.tele):0,18);
    follow(e.animLean,e.alive?ease(e.exRecover/.45f):0,9);
    follow(e.animLeanF,e.alive?ease(e.chargeT/.12f):0,15);
    float opening=e.alive?(e.exRecover>0?.85f:(e.exArmor<=0?.55f:.08f)):.55f;
    follow(e.animCrouch,opening,9);
    follow(e.animHitS,e.alive?clampf(e.hitFlash/.18f,0,1):0,22);
}

// These meshes are authored from continuous smooth surfaces: shell plates,
// segmented vertebrae, exposed tendons, mandibles and articulated limbs. There
// are no zombie face billboards or soldier bodies in this roster.
void extractionBuildMesh(int k,int part,MeshBuilder& b) {
    if(k<0||k>=XC_COUNT||part<0||part>7)return;
    Vec3 skin=flesh(k),shell=skin*.36f,bone(.30f,.27f,.20f),glow=core(k);
    bool crawl=low(k),heavy=k==XC_BRUTE||k==XC_WARDEN;
    if(part==0) {
        b.addSphere({0,0,0},crawl?Vec3(.40f,.24f,.60f):Vec3(heavy?.58f:.40f,.57f,.30f),skin,20,14);
        if(!crawl)for(auto& v:b.vertices) {
            // Rib cage into a narrow abdomen, rather than a uniform oval toy body.
            float waist=lerpf(.69f,1.f,smoothstepf(-.42f,.20f,v.pos.y));
            v.pos.x*=waist;v.normal=normalize(Vec3(v.normal.x/waist,v.normal.y,v.normal.z));
        }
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
                if(k>=XC_WARDEN||k==XC_HUNTER)thorn(b,{s*.28f,y,z},{s*(.46f+(i%2)*.045f),y+.2f,z+.06f},.054f,bone);
            }
        }
        if(k==XC_SPITTER)for(int i=0;i<5;i++)b.addSphere({(i%2?1:-1)*.26f,-.28f+i*.12f,.25f},{.15f,.19f,.13f},glow*(.29f+i*.025f),14,10);
        if(k==XC_SIREN||k==XC_CHOIR)for(int i=0;i<3;i++) {
            float x=(i-1)*.25f;b.addCapsule({x,-.15f,-.22f},{x,.48f,-.27f},.08f,10,bone*.7f);
        }
    } else if(part==1) {
        if(k==XC_SIREN||k==XC_CHOIR) {
            // A hollow horn with a visible dark throat; separate teeth around its rim.
            b.addLathe({{.09f,-.22f},{.11f,-.10f},{.18f,.1f},{.32f,.25f},{.29f,.29f},{.23f,.12f},{.10f,-.1f}},20,skin,Vec3(),false);
            b.addSphere({0,-.10f,0},{.09f,.07f,.09f},Vec3(.025f),12,6);
            for(int i=0;i<12;i++){float a=i*PI/6;thorn(b,{std::cos(a)*.29f,.25f,std::sin(a)*.29f},{std::cos(a)*.22f,.34f,std::sin(a)*.22f},.023f,bone);}
        } else {
            b.addSphere({0,0,0},{.225f,.24f,.32f},skin,20,14);
            b.addSphere({0,.08f,.02f},{.235f,.17f,.29f},shell,18,12);
            b.addSphere({0,-.08f,-.26f},{.14f,.12f,.095f},Vec3(.018f,.015f,.013f),16,8);
            for(int s:{-1,1}) {
                b.addCapsule({s*.15f,-.03f,-.20f},{s*.19f,-.20f,-.34f},.040f,10,skin*.65f);
                thorn(b,{s*.19f,-.20f,-.34f},{s*.07f,-.23f,-.44f},.036f,bone);
                for(int i=0;i<3;i++)b.addSphere({s*(.10f+i*.034f),.035f,-.28f+i*.026f},{.017f,.012f,.022f},glow,10,6);
                if(heavy||k==XC_HARROW)thorn(b,{s*.16f,.17f,.06f},{s*.27f,.45f,.20f},.073f,bone*.8f);
            }
            for(int i=0;i<7;i++)thorn(b,{(i-3)*.035f,-.04f,-.32f},{(i-3)*.035f,-.12f-(i%2)*.025f,-.34f},.015f,bone);
        }
    } else if(part==2||part==3) {
        float r=part==2?(heavy?.18f:.105f):.07f;
        b.addLathe({{r*.60f,-.49f},{r*.66f,-.40f},{r*.88f,-.28f},{r*1.16f,-.16f},{r*.92f,-.05f},{r*.62f,.025f}},12,skin);
        b.addSphere({0,-.08f,.02f},{r*1.17f,.16f,r*1.02f},shell,14,8);
        for(int i=0;i<3;i++)b.addCapsule({-.025f+i*.024f,-.12f,-r},{-.025f+i*.024f,-.42f,-r*.75f},.016f,6,bone*.65f);
    } else if(part==4) {
        b.addSphere({0,0,0},{.12f,.09f,.16f},shell,12,8);
        for(int i=0;i<3;i++){float x=(i-1)*.09f;thorn(b,{x,0,-.06f},{x*1.3f,-.04f,-.29f-(i==1?.04f:0)},.032f,bone);}
    } else if(part==5) {
        // A recessed cleft with separate muted sacs and tendons, not a neon disk.
        // The entire authored weak-point area stays inside the original hit volume.
        b.addSphere({0,0,.025f},{.18f,.22f,.065f},shell*.55f,18,12);
        for(int i=0;i<3;i++) {
            float y=-.13f+i*.13f,x=i==1?-.026f:.020f;
            b.addSphere({x,y,-.012f},{i==1?.083f:.067f,.078f,.055f},glow*(i==1?.90f:.65f),12,8);
        }
        for(int s:{-1,1})for(int i=0;i<4;i++)
            b.addCapsule({s*.15f,-.15f+i*.10f,-.018f},{s*.075f,-.12f+i*.10f,-.055f},.014f,6,skin*.85f);
    } else if(part==6) {
        b.addSphere({0,0,0},{heavy?.27f:.23f,.40f,.10f},shell,18,12);
        for(int j=0;j<5;j++)b.addCapsule({-.18f,-.28f+j*.13f,-.06f},{.18f,-.20f+j*.13f,-.06f},.018f,8,bone*.45f);
        for(int s:{-1,1})thorn(b,{s*.15f,.1f,0},{s*.28f,.40f,.05f},.066f,bone*.65f);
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
    float gait=e.walkPhase,travel=clampf(e.animReach,0,1);
    float fall=e.alive?0:ease(e.deathTime/.95f);
    float bob=std::sin(gait*2)*.022f*travel;
    float breath=e.alive?std::sin(time*(heavy?1.45f:1.95f)+e.seed)*.009f:0;
    float wind=e.animAim,recover=e.animLean,charge=e.animLeanF;
    float hit=e.animHitS*.055f;
    auto part=[&](int p,const Mat4& m){emit(root*m,EXTRACTION_MESH_ID+k*8+p);};
    Vec3 torso=bodyCenter(k)+Vec3(0,bob+breath-recover*.028f,0);
    part(0,Mat4::translation(torso)*Mat4::rotationX(-wind*.13f+hit+charge*.09f)*
        Mat4::rotationY(std::sin(gait)*.025f*travel));
    Vec3 head=headCenter(k)+Vec3(0,bob+breath*.45f,-charge*.025f);
    float headPitch=(k==XC_SIREN||k==XC_CHOIR?-1.f:0)-wind*.30f+recover*.12f+hit;
    part(1,Mat4::translation(head)*Mat4::rotationX(headPitch)*Mat4::rotationY(e.alive?std::sin(time*.55f+e.seed)*.035f*(1-travel):0));
    if(k==XC_CHOIR)for(int s:{-1,1})part(1,Mat4::translation(head+Vec3(s*.37f,-.19f,.13f))*Mat4::rotationZ(-s*(.5f+wind*.13f))*Mat4::rotationX(-.8f-wind*.25f));
    int pairs=crawl||k>=XC_WARDEN?3:2;
    for(int p=0;p<pairs;p++)for(int side:{-1,1}) {
        bool arm=!crawl&&p==0;
        float phase=gait+p*2.1f+(side>0?PI:0);
        float py=crawl?.65f:(arm?1.38f:.92f),pz=crawl?(-.35f+p*.35f):(arm?0:p==1?.16f:.48f);
        Vec3 hip(side*(heavy?.52f:.33f),py+bob*.6f,pz),end,bend;
        if(arm) {
            // Shoulder anticipation, strike follow-through, then a weighted recovery.
            float swing=std::sin(phase)*.20f*travel;
            float reach=(e.atkKind==1?recover*.65f:recover*.22f)*(1-wind);
            end={side*(heavy?.70f:.52f),.56f+wind*.48f+reach*.12f,
                -.12f+swing-wind*.26f-reach*.50f-charge*.23f};
            end.y-=fall*.13f;
            bend={side*.6f,0,.8f};
        } else {
            // Feet stay at floor height during stance; only the returning foot lifts.
            // Stopping eases the stride into a planted neutral stance.
            float u=std::fmod(phase/(2*PI),1.f);if(u<0)u+=1;
            float step=u<.60f?lerpf(-.25f,.25f,u/.60f):lerpf(.25f,-.25f,ease((u-.60f)/.40f));
            float lift=u<.60f?0:std::sin((u-.60f)/.40f*PI)*.15f;
            float splay=crawl?.30f:heavy?.16f:.11f;
            end={hip.x+side*splay,.065f+lift*travel,pz+step*travel};
            end.y+=fall*.16f;end.z+=fall*.16f;
            bend=crawl?Vec3(side*.85f,.12f,-.30f):Vec3(side*.20f,.02f,-1);
        }
        // Equal two-bone IK: keep the authored .49 m segments joined without stretch.
        Vec3 delta=end-hip;float distance=clampf(length(delta),.08f,.965f);
        Vec3 axis=normalize(delta);end=hip+axis*distance;
        Vec3 kneeDir=bend-axis*dot(bend,axis);
        if(length2(kneeDir)<.0001f)kneeDir=cross(axis,Vec3(0,1,0));
        kneeDir=normalize(kneeDir);
        Vec3 knee=(hip+end)*.5f+kneeDir*std::sqrt(std::max(0.f,.49f*.49f-distance*distance*.25f));
        part(2,segment(hip,knee));part(3,segment(knee,end));
        part(4,Mat4::translation(end)*Mat4::rotationX(arm?-.25f+wind*.28f:-std::sin(phase)*.08f*travel));
    }
    if(k==XC_STALKER||k==XC_HUNTER||k==XC_HARROW)for(int j=0;j<2;j++)
        part(7,Mat4::translation(torso+Vec3(0,-.1f,.3f+j*.35f))*
            Mat4::rotationY((std::sin(gait*.5f+j)*.16f*travel+(e.alive?std::sin(time*.9f+e.seed+j)*.04f:0))*(1-fall)));
    float pulse=e.alive?1+std::sin(time*2.4f+e.seed)*.025f:1;
    part(5,Mat4::translation(torso+Vec3(0,.04f,crawl?-.44f:-.31f))*Mat4::scaling(Vec3(pulse)));
    if(heavy||k==XC_HARROW)for(int side:{-1,1}) {
        float open=clampf(e.animCrouch,.08f,.85f);
        part(6,Mat4::translation(torso+Vec3(side*(.18f+open*.25f),.05f,-.34f))*Mat4::rotationY(side*open));
    }
}
void extractionDrawMesh(int id) {
    int n=id-EXTRACTION_MESH_ID;if(n<0||n>=XC_COUNT*8)return;
    if(!built){for(int k=0;k<XC_COUNT;k++)for(int p=0;p<8;p++){MeshBuilder b;extractionBuildMesh(k,p,b);meshes[k][p]=b.build();}built=true;}
    meshes[n/8][n%8].draw();
}
void extractionDestroyMeshes(){for(auto& m:meshes)for(auto& p:m)p.destroy();built=false;extractionDestroyAssets();}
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
    Vec3 torso=bodyCenter(k),head=headCenter(k);
    extractionAttackHitCenters(e,torso,head);
    ellipsoid(torso,low(k)?Vec3(.45f,.3f,.66f):Vec3(k==XC_WARDEN||k==XC_BRUTE?.63f:.46f,.63f,.37f),1);
    ellipsoid(head,Vec3(.27f,.27f,.34f),2.6f);
    // Bright vent on the chest is also a precision weak point while exposed.
    if(e.exRecover>0||e.exArmor<=0)ellipsoid(torso+Vec3(0,.04f,low(k)?-.45f:-.34f),Vec3(.18f,.22f,.09f),2.6f);
    if(found)t=best;return found;
}
