// Original anatomical tactical hands: each variant is one baked connected skin
// surface with shared wrist, palm, thumb web and finger topology. The common
// 16-bone rig preserves every weapon contact while bounded two-bone weights
// smoothly deform the sculpted knuckles. Materials and cuffs follow operator art.
#include "viewhand.h"
#include "models_prims.h"
#include "gl_loader.h"
#include "tactical_hands.h"

#include <vector>
#include <cmath>
#include <algorithm>

void logLine(const char* fmt, ...);

using namespace mp;

ViewHands g_viewHands;

namespace {

enum { B_PALM = 0, B_THUMB = 1, B_INDEX = 4, B_MIDDLE = 7, B_RING = 10, B_PINKY = 13, NBONES = 16 };

struct Digit { Vec3 base; float splay; float len[3]; float rad; };
// right-hand layout (thumb side = +X). Heights are along +Y from the wrist. rad = proximal half-width of the finger.
const Digit DIGITS[4] = {
    {Vec3(0.031f, 0.097f, 0), -0.07f, {0.042f, 0.024f, 0.020f}, 0.0088f},   // index
    {Vec3(0.011f, 0.100f, 0), -0.01f, {0.046f, 0.027f, 0.021f}, 0.0092f},   // middle (longest)
    {Vec3(-0.010f, 0.097f, 0), 0.05f, {0.042f, 0.025f, 0.020f}, 0.0086f},   // ring
    {Vec3(-0.029f, 0.090f, 0), 0.13f, {0.033f, 0.019f, 0.017f}, 0.0078f}};  // pinky (shortest)
const float THUMB_LEN[3] = {0.040f, 0.034f, 0.028f};     // metacarpal, proximal phalanx, distal phalanx
const Vec3 THUMB_BASE(0.036f, 0.014f, 0.0f);

struct SideData {
    std::vector<Vertex> rest;
    std::vector<uint8_t> b0, b1;
    std::vector<float> w1;          // weight of the second bone (the first gets 1 - w1)
    std::vector<Vertex> out;
    Mesh mesh;
    HandPose last{};
    bool posed=false;
};
SideData g_side[2];
struct ArmMesh { Mesh mesh; std::vector<Vertex> rest, out; };
ArmMesh g_arm[2];
Mat4 g_invBind[2][NBONES];

Mat4 Rz(float a) { return Mat4::rotationZ(a); }
Mat4 Rx(float a) { return Mat4::rotationX(a); }
Mat4 Ry(float a) { return Mat4::rotationY(a); }


// rigid (rotation + translation) inverse
Mat4 rigidInv(const Mat4& a) {
    Mat4 r;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[j * 4 + i] = a.m[i * 4 + j];
    r.m[3] = r.m[7] = r.m[11] = 0.0f; r.m[15] = 1.0f;
    Vec3 t(a.m[12], a.m[13], a.m[14]);
    r.m[12] = -(r.m[0] * t.x + r.m[4] * t.y + r.m[8] * t.z);
    r.m[13] = -(r.m[1] * t.x + r.m[5] * t.y + r.m[9] * t.z);
    r.m[14] = -(r.m[2] * t.x + r.m[6] * t.y + r.m[10] * t.z);
    return r;
}

// Joint limits (radians): finger MCP / PIP / DIP flexion with a little hyperextension; thumb CMC (opposition) / MCP / IP.
const float FLEX_LO[3] = {-0.30f, 0.0f, 0.0f}, FLEX_HI[3] = {1.50f, 1.85f, 1.25f};
const float TFLEX_LO[3] = {-0.10f, -0.05f, -0.05f}, TFLEX_HI[3] = {0.80f, 1.05f, 1.15f};

void computeBones(int side, const HandPose& p, Mat4* B) {
    const float sz = side == 0 ? 1.0f : -1.0f;
    B[B_PALM] = Mat4();
    const float curl[4] = {p.index, p.middle, p.ring, p.pinky};
    for (int d = 0; d < 4; d++) {
        float c = clampf(curl[d], -0.3f, 1.1f);
        float th[3] = {1.45f * c, 1.70f * c, 1.10f * c};
        if(d==0) {
            if(p.indexMcp>=FLEX_LO[0])th[0]=p.indexMcp;
            if(p.indexPip>=0)th[1]=p.indexPip;
            if(p.indexDip>=0)th[2]=p.indexDip;
        }
        for (int k = 0; k < 3; k++) th[k] = clampf(th[k], FLEX_LO[k], FLEX_HI[k]);
        float spl = DIGITS[d].splay * (0.6f + 1.6f * p.spread);
        if(d==0)spl=clampf(spl+p.indexSplay,-.65f,.65f);
        Mat4 m = T(DIGITS[d].base) * Rz(spl) * Rx(sz * th[0]);
        B[B_INDEX + d * 3] = m;
        for (int k = 1; k < 3; k++) {
            m = m * T(0, DIGITS[d].len[k - 1], 0) * Rx(sz * th[k]);
            B[B_INDEX + d * 3 + k] = m;
        }
    }
    {
        float c = clampf(p.thumb, -0.2f, 1.1f);
        float yaw = 0.44f + 0.60f * p.thumbOut;
        float th[3] = {0.55f * c, 0.95f * c, 0.95f * c};
        for (int k = 0; k < 3; k++) th[k] = clampf(th[k], TFLEX_LO[k], TFLEX_HI[k]);
        Mat4 m = T(THUMB_BASE.x, THUMB_BASE.y, sz * 0.004f) * Rz(-yaw) * Ry(-sz * 0.95f) * Rx(sz * th[0]);
        B[B_THUMB] = m;
        for (int k = 1; k < 3; k++) {
            m = m * T(0, THUMB_LEN[k - 1], 0) * Rx(sz * th[k]);
            B[B_THUMB + k] = m;
        }
    }
}

void buildSide(int side,bool upload=true) {
    SideData& S = g_side[side];
    const float sz = side == 0 ? 1.0f : -1.0f;      // palm side of the mesh
    MeshBuilder mb;
    S.b0.clear(); S.b1.clear(); S.w1.clear();
    const HandPose rp = {0, 0, 0, 0, 0, 0.45f, 0.30f};
    Mat4 Brest[NBONES];
    computeBones(side, rp, Brest);
    for (int b = 0; b < NBONES; b++) g_invBind[side][b] = rigidInv(Brest[b]);

    tacticalHandsMesh(side,mb,S.b0,S.b1,S.w1);

    S.rest = mb.vertices;
    S.out = mb.vertices;
    logLine("hand glove side %d: %d verts, %d tris", side, (int)mb.vertices.size(), (int)mb.indices.size() / 3);
    S.posed=false;
    if(upload)S.mesh=mb.build(); // headless geometry checks use the exact same rest mesh
}

} // namespace

HandPose handPreset(int id) {
    //                     thumb index middle ring  pinky spread thumbOut
    static const HandPose P[HP_COUNT] = {
        {0.05f, 0.05f, 0.05f, 0.06f, 0.08f, 0.60f, 0.90f},   // OPEN
        {0.30f, 0.28f, 0.32f, 0.36f, 0.42f, 0.20f, 0.30f},   // RELAXED (sprint / spare hand)
        {0.18f, 0.06f, 0.78f, 0.82f, 0.86f, 0.00f, 0.05f},   // PISTOL: index along the frame, three fingers wrap the grip
        {0.18f, 0.42f, 0.78f, 0.82f, 0.86f, 0.00f, 0.05f},   // TRIGGER: index on the trigger
        {0.40f, 0.62f, 0.66f, 0.68f, 0.70f, 0.00f, 0.10f},   // WRAP: C-grip under a handguard
        {0.45f, 0.76f, 0.78f, 0.80f, 0.82f, 0.00f, 0.10f},   // VGRIP: vertical foregrip
        {0.55f, 0.58f, 0.66f, 0.70f, 0.74f, 0.00f, 0.15f},   // PINCH: holding a magazine / round
        {0.45f, 0.70f, 0.72f, 0.74f, 0.76f, 0.00f, 0.10f},   // PUMP: fore-end
        {0.55f, 0.55f, 0.80f, 0.85f, 0.90f, 0.00f, 0.10f},   // BOLT: thumb + index on the bolt knob
        {0.75f, 0.85f, 0.88f, 0.88f, 0.90f, 0.00f, 0.05f},   // KATANA: tsuka wrap
        {0.45f, 0.62f, 0.66f, 0.68f, 0.70f, 0.05f, 0.20f},   // GRENADE
        {0.45f, 0.70f, 0.74f, 0.76f, 0.78f, 0.00f, 0.10f},   // CUP: support hand over the pistol grip
    };
    return P[std::max(0, std::min(id, (int)HP_COUNT - 1))];
}

HandPose handLerp(const HandPose& a, const HandPose& b, float t) {
    HandPose r;
    r.thumb = lerpf(a.thumb, b.thumb, t); r.index = lerpf(a.index, b.index, t); r.middle = lerpf(a.middle, b.middle, t);
    r.ring = lerpf(a.ring, b.ring, t); r.pinky = lerpf(a.pinky, b.pinky, t);
    r.spread = lerpf(a.spread, b.spread, t); r.thumbOut = lerpf(a.thumbOut, b.thumbOut, t);
    auto joint=[&](float av,float bv,float factor){return av<-1&&bv<-1?-10.f:lerpf(av<-1?factor*a.index:av,bv<-1?factor*b.index:bv,t);};
    r.indexMcp=joint(a.indexMcp,b.indexMcp,1.45f);r.indexPip=joint(a.indexPip,b.indexPip,1.70f);r.indexDip=joint(a.indexDip,b.indexDip,1.10f);
    r.indexSplay=lerpf(a.indexSplay,b.indexSplay,t);
    return r;
}

HandPose fitViewTrigger(const HandPose& rest,const Vec3& target) {
    HandPose best=rest;Vec3 d=target-DIGITS[0].base;
    const float baseSplay=DIGITS[0].splay*(.6f+1.6f*rest.spread);
    const float splay=clampf(-std::atan2(d.x,d.y),-.65f,.65f);
    const float y=-d.x*std::sin(splay)+d.y*std::cos(splay),z=d.z;
    const float* len=DIGITS[0].len;float error=1.e9f;
    // This bounded fit runs once when a profile is created, not each frame.
    // Independent interphalangeal angles allow the pad to reach a short trigger
    // without bending the wrist or growing/shrinking the finger.
    for(int p=0;p<=74;p++)for(int q=0;q<=50;q++) {
        float pip=p*.025f,dip=q*.025f;
        float fy=len[0]+len[1]*std::cos(pip)+len[2]*std::cos(pip+dip);
        float fz=len[1]*std::sin(pip)+len[2]*std::sin(pip+dip);
        float mcp=clampf(std::atan2(z,y)-std::atan2(fz,fy),FLEX_LO[0],FLEX_HI[0]);
        float yy=std::cos(mcp)*fy-std::sin(mcp)*fz,zz=std::sin(mcp)*fy+std::cos(mcp)*fz;
        float e=(yy-y)*(yy-y)+(zz-z)*(zz-z)+1.e-8f*(mcp*mcp+pip*pip+dip*dip);
        if(e<error){error=e;best.indexMcp=mcp;best.indexPip=pip;best.indexDip=dip;}
    }
    best.indexSplay=splay-baseSplay;return best;
}

static void buildSleeveRest(MeshBuilder& mb) {
    std::vector<Ring> rings;
    for(int i=0;i<=48;i++) {
        float t=i*.64f/48;
        float r=t<.065f?lerpf(.018f,.025f,t/.065f):t<.19f?lerpf(.025f,.045f,(t-.065f)/.125f):t<.30f?lerpf(.045f,.039f,(t-.19f)/.11f):lerpf(.039f,.062f,(t-.30f)/.34f);
        float fold=1+.022f*std::sin(t*97+.35f)*std::sin(t*27);
        r*=tacticalHandsVariant()==3?.91f:tacticalHandsVariant()==2?1.025f:1.f;
        const float depth=lerpf(.72f,.84f,smoothstepf(.06f,.14f,t));
        Ring v;v.c={0,-t,0};v.u={1,0,0};v.v={0,0,1};v.a=r*fold;v.b=r*depth*fold;v.n=2.15f;v.shade=t<.025f?.48f:.9f;
        rings.push_back(v);
    }
    const size_t start=mb.vertices.size(),ringWidth=dseg(24)+1;loftRings(mb,rings,24,{1,1,1},.30f,false,false);
    for(size_t i=start;i<mb.vertices.size();++i){auto& v=mb.vertices[i];const float around=float((i-start)%ringWidth)/(ringWidth-1);v.uv.x=(8.5f+around*495)/1024;v.uv.y=(520.5f+clampf(-v.pos.y/.64f,0,1)*495)/1024;}
}

void ViewHands::build() {
    if (built) return;
    built = true;
    buildSide(0);
    buildSide(1);
    // Continuous sleeve, densely sampled around the elbow and cuff. Rest pose is
    // straight; wrist, forearm and upper-arm skin weights deform it at draw time.
    for(int side=0;side<2;side++) {
        MeshBuilder mb;buildSleeveRest(mb);
        g_arm[side].rest=mb.vertices;g_arm[side].out=mb.vertices;g_arm[side].mesh=mb.build();
    }
}

static void destroyHandMeshes() {
    for (int s = 0; s < 2; s++) { g_side[s].mesh.destroy(); g_side[s].rest.clear(); g_side[s].out.clear(); g_side[s].b0.clear(); g_side[s].b1.clear(); g_side[s].w1.clear(); }
    for(auto& a:g_arm) { a.mesh.destroy();a.rest.clear();a.out.clear(); }
    g_viewHands.built=false;
}
void ViewHands::destroy() {
    destroyHandMeshes();
    tacticalHandsDestroyTextures();
}

static void skinGlove(int side,const HandPose& p) {
    SideData& S=g_side[side];
    Mat4 B[NBONES], K[NBONES];
    computeBones(side, p, B);
    for (int b = 0; b < NBONES; b++) K[b] = B[b] * g_invBind[side][b];
    const size_t n = S.rest.size();
    for (size_t i = 0; i < n; i++) {
        const Vec3& rp = S.rest[i].pos;
        const Vec3& rn = S.rest[i].normal;
        const Mat4& m0 = K[S.b0[i]];
        const float w = S.w1[i];
        Vec3 pp = m0.transformPoint(rp), nn = m0.transformDir(rn);
        if (w > 0.0f) {
            const Mat4& m1 = K[S.b1[i]];
            pp = pp * (1.0f - w) + m1.transformPoint(rp) * w;
            nn = normalize(nn * (1.0f - w) + m1.transformDir(rn) * w);
        }
        S.out[i].pos = pp;
        S.out[i].normal = nn;
        S.out[i].uv = S.rest[i].uv;
        S.out[i].color = S.rest[i].color;
    }
}

HandLandmarks viewHandLandmarks(int side,const HandPose& p,const Mat4& wrist) {
    HandLandmarks out;out.wrist=wrist.transformPoint({});
    Mat4 bones[NBONES];computeBones(side,p,bones);
    for(int d=0;d<5;d++) {
        int first=d==0?B_THUMB:B_INDEX+(d-1)*3;
        const float* lengths=d==0?THUMB_LEN:DIGITS[d-1].len;
        for(int j=0;j<3;j++)out.joints[d][j]=(wrist*bones[first+j]).transformPoint({});
        out.joints[d][3]=(wrist*bones[first+2]).transformPoint({0,lengths[2],0});
    }
    return out;
}
void viewHandSkinCpu(int side,const HandPose& p,std::vector<Vertex>& vertices) {
    side=clampInt(side,0,1);
    if(g_side[side].rest.empty())buildSide(side,false);
    skinGlove(side,p);vertices=g_side[side].out;
    // A test/readback must not leave the upload cache describing other data.
    g_side[side].posed=false;
}

void ViewHands::pose(int side, const HandPose& p) {
    if (!built) build();
    SideData& S = g_side[side];
    if (!S.mesh.vbo) return;
    auto same=[](const HandPose& a,const HandPose& b){return std::fabs(a.thumb-b.thumb)+std::fabs(a.index-b.index)+std::fabs(a.middle-b.middle)+std::fabs(a.ring-b.ring)+std::fabs(a.pinky-b.pinky)+std::fabs(a.spread-b.spread)+std::fabs(a.thumbOut-b.thumbOut)+std::fabs(a.indexMcp-b.indexMcp)+std::fabs(a.indexPip-b.indexPip)+std::fabs(a.indexDip-b.indexDip)+std::fabs(a.indexSplay-b.indexSplay)<.00008f;};
    if(S.posed&&same(S.last,p))return;
    S.last=p;S.posed=true;
    skinGlove(side,p);
    const size_t n=S.out.size();
    glBindBuffer(GL_ARRAY_BUFFER, S.mesh.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(n * sizeof(Vertex)), S.out.data());
}

const Mesh& ViewHands::glove(int side) const { return g_side[side].mesh; }
const Mesh& ViewHands::sleeve(int side) const { return g_arm[side].mesh; }
void viewHandSelect(int skin) {
    skin=clampInt(skin,0,4);if(skin==tacticalHandsVariant())return;
    const bool rebuild=g_viewHands.built;
    if(rebuild)destroyHandMeshes();
    else for(auto& side:g_side){side.rest.clear();side.out.clear();side.b0.clear();side.b1.clear();side.w1.clear();side.posed=false;}
    tacticalHandsSetVariant(skin);if(rebuild)g_viewHands.build();
}
GLuint viewHandGloveTex(){return tacticalHandsTexture(0);}
int viewHandSelected(){return tacticalHandsVariant();}
bool viewHandAssetsReady(int skin){return tacticalHandsAssetsReady(skin);}
GLuint viewHandGloveNormal(){return tacticalHandsTexture(1);}
GLuint viewHandArmTex(){return tacticalHandsTexture(0);}
GLuint viewHandArmNormal(){return tacticalHandsTexture(1);}
GLuint viewHandRoughTex(){return tacticalHandsTexture(2);}
float viewHandFingerLength(int,int digit,int segment){digit=clampInt(digit,0,4);segment=clampInt(segment,0,2);return digit?DIGITS[digit-1].len[segment]:THUMB_LEN[segment];}

// Fixed human dimensions. A bounded clavicle reach is allowed, but changing
// gun scale / FOV / ADS never changes arm length. Invalid targets are reported
// and clamped instead of stretching the forearm or teleporting the shoulder.
ViewArmRig solveViewArm(int side,const Mat4& hand) {
    ViewArmRig r;float sign=side==0?1.f:-1.f;
    r.wrist=r.requestedWrist=hand.transformPoint({});r.shoulder={sign*.23f,-.38f,.10f};
    Vec3 d=r.wrist-r.shoulder;float dist=length(d);Vec3 axis=dist>.0001f?d/dist:Vec3(0,0,-1);
    float reach=r.forearm+r.upper-.018f;
    r.protraction=clampf(dist-reach,0,.22f);r.shoulder+=axis*r.protraction;dist-=r.protraction;
    if(dist>reach){r.reachError=dist-reach;dist=reach;r.wrist=r.shoulder+axis*dist;}
    if(dist<.065f){r.reachError=.065f-dist;dist=.065f;r.wrist=r.shoulder+axis*dist;}
    Vec3 pole={sign*.64f,-1.f,.18f};pole-=axis*dot(pole,axis);
    if(length2(pole)<.0001f){pole=cross(axis,Vec3(1,0,0));if(length2(pole)<.0001f)pole=cross(axis,Vec3(0,0,1));}
    pole=normalize(pole);const float along=(r.upper*r.upper-r.forearm*r.forearm+dist*dist)/(2*dist);
    const Vec3 circle=r.shoulder+axis*along;const float radius=std::sqrt(std::max(0.f,r.upper*r.upper-along*along));
    const Vec3 handY=normalize(hand.transformDir({0,1,0}));
    Vec3 cuffPole=-handY+axis*dot(handY,axis);const float available=length(cuffPole);
    if(available>.0001f) {
        cuffPole=cuffPole/available;
        const Vec3 defaultFore=normalize(r.wrist-(circle+pole*radius));
        const float weight=smoothstepf(.18f,.75f,1-dot(defaultFore,handY))*smoothstepf(.08f,.30f,available);
        // Select the elbow on the same exact two-bone circle that minimizes
        // wrist flexion. Keep the normal outward pole for already natural
        // grips, and use a small lateral bias to avoid antipodal pole flips.
        Vec3 adjusted=pole*(1-weight)+cuffPole*weight+cross(axis,pole)*(sign*.15f*weight*(1-weight));
        if(length2(adjusted)>.000001f)pole=normalize(adjusted);
    }
    r.elbow=circle+pole*radius;return r;
}
static void skinSleeve(int side,const Mat4& hand,const std::vector<Vertex>& rest,std::vector<Vertex>& out) {
    const auto rig=solveViewArm(side,hand);const float cuff=.064f;
    const Vec3 handY=normalize(hand.transformDir({0,1,0})),handZ=normalize(hand.transformDir({0,0,1}));
    const Vec3 foreY=normalize(rig.wrist-rig.elbow),upperY=normalize(rig.elbow-rig.shoulder);
    Vec3 elbowTangent=-(foreY+upperY);if(length2(elbowTangent)<.001f)elbowTangent=-upperY;elbowTangent=normalize(elbowTangent);
    const Vec3 cuffEnd=hand.transformPoint({0,-cuff,0});const float foreSpan=length(rig.elbow-cuffEnd);
    auto bezier=[](const Vec3& a,const Vec3& b,const Vec3& c,const Vec3& d,float t,Vec3& tangent) {
        const float u=1-t;tangent=(b-a)*(3*u*u)+(c-b)*(6*u*t)+(d-c)*(3*t*t);
        return a*(u*u*u)+b*(3*u*u*t)+c*(3*u*t*t)+d*(t*t*t);
    };
    Vec3 y=handY,z=handZ,x=normalize(cross(y,z));float previousT=-1;Vec3 center;
    for(size_t i=0;i<rest.size();++i) {
        const auto& v=rest[i];const float t=-v.pos.y;
        if(std::fabs(t-previousT)>.00001f) {
            previousT=t;Vec3 targetY;
            if(t<=cuff){center=hand.transformPoint({0,-t,0});targetY=handY;}
            else {
                Vec3 tangent;
                if(t<rig.forearm)center=bezier(cuffEnd,cuffEnd-handY*(foreSpan*.28f),rig.elbow-elbowTangent*(foreSpan*.23f),rig.elbow,(t-cuff)/(rig.forearm-cuff),tangent);
                else center=bezier(rig.elbow,rig.elbow+elbowTangent*(rig.upper*.25f),rig.shoulder+upperY*(rig.upper*.25f),rig.shoulder,clampf((t-rig.forearm)/rig.upper,0,1),tangent);
                targetY=length2(tangent)>.000001f?-normalize(tangent):y;
            }
            // Parallel transport preserves a rigid cross section through the
            // wrist and elbow. Blending two transformed vertices used to
            // collapse opposing forearm/upper-arm frames into a thin crease.
            const Vec3 turn=cross(y,targetY);const float sine=length(turn),cosine=clampf(dot(y,targetY),-1,1);
            if(sine>.00001f){const Vec3 axis=turn/sine;z=z*cosine+cross(axis,z)*sine+axis*dot(axis,z)*(1-cosine);}
            y=targetY;z-=y*dot(y,z);if(length2(z)<.00001f)z=cross(x,y);z=normalize(z);x=normalize(cross(y,z));z=normalize(cross(x,y));
        }
        out[i].pos=center+x*v.pos.x+z*v.pos.z;
        out[i].normal=normalize(x*v.normal.x+y*v.normal.y+z*v.normal.z);
    }
}
void buildPosedViewSleeve(MeshBuilder& mesh,int side,const Mat4& hand) {
    MeshBuilder rest;buildSleeveRest(rest);mesh=rest;
    skinSleeve(side,hand,rest.vertices,mesh.vertices);
}
void ViewHands::poseArm(int side,const Mat4& hand) {
    ArmMesh& a=g_arm[side];if(!a.mesh.vbo)return;
    skinSleeve(side,hand,a.rest,a.out);
    glBindBuffer(GL_ARRAY_BUFFER,a.mesh.vbo);
    glBufferSubData(GL_ARRAY_BUFFER,0,(GLsizeiptr)(a.out.size()*sizeof(Vertex)),a.out.data());
}
