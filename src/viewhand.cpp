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
    float cuffLength=.05f;
};
SideData g_side[2];
struct ArmMesh { Mesh mesh; std::vector<Vertex> rest, out; std::vector<uint32_t> indices; };
ArmMesh g_arm[2];
struct CuffFrame { Vec3 axis{1,0,0}; float angle=0; };
CuffFrame g_cuff[2];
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
    float cuffEnd=0;for(const auto& v:S.rest)cuffEnd=std::max(cuffEnd,-v.pos.y);
    S.cuffLength=std::max(.025f,cuffEnd-.003f);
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
        // A fitted woven sleeve, rather than a uniformly inflated tube. The
        // cloth opens gradually from its sewn cuff into the forearm and has
        // enough elbow ease without ballooning either limb segment.
        float r=t<.055f?lerpf(.020f,.026f,t/.055f):t<.17f?lerpf(.026f,.039f,(t-.055f)/.115f):t<.31f?lerpf(.039f,.037f,(t-.17f)/.14f):lerpf(.037f,.054f,(t-.31f)/.33f);
        r*=tacticalHandsVariant()==3?.91f:tacticalHandsVariant()==2?1.025f:1.f;
        const float depth=lerpf(.76f,.88f,smoothstepf(.055f,.13f,t));
        Ring v;v.c={0,-t,0};v.u={1,0,0};v.v={0,0,1};v.a=r;v.b=r*depth;v.n=2.25f;v.shade=t<.025f?.65f:1.f;
        rings.push_back(v);
    }
    const size_t start=mb.vertices.size(),ringWidth=dseg(24)+1;loftRings(mb,rings,24,{1,1,1},.30f,false,false);
    for(size_t i=start;i<mb.vertices.size();++i){
        auto& v=mb.vertices[i];const float around=float((i-start)%ringWidth)/(ringWidth-1),a=around*2*PI,t=-v.pos.y;
        // Shallow, asymmetric fabric gathers and a longitudinal sewn seam.
        // These are millimetres of cloth relief, not rings of swollen muscle.
        const float cuffBand=.0013f*std::exp(-std::pow((t-.066f)/.008f,2));
        const float cuffFold=.0009f*std::exp(-std::pow((t-.09f)/.025f,2))*std::sin(t*155+1.5f*std::sin(a));
        const float elbowFold=.0011f*std::exp(-std::pow((t-.31f)/.055f,2))*std::sin(t*138+2*std::sin(a));
        const float seam=.0008f*std::pow(std::max(0.f,std::cos(a-.48f)),32)*smoothstepf(.06f,.11f,t);
        const float radial=std::sqrt(v.pos.x*v.pos.x+v.pos.z*v.pos.z),relief=cuffBand+cuffFold+elbowFold+seam;
        if(radial>.001f){v.pos.x*=1+relief/radial;v.pos.z*=1+relief/radial;}
        v.uv.x=(8.5f+around*495)/1024;v.uv.y=(520.5f+clampf(t/.64f,0,1)*495)/1024;
    }
}

void ViewHands::build() {
    if (built) return;
    built = true;
    buildSide(0);
    buildSide(1);
    // One continuous cloth surface over two rigid anatomical limb segments.
    for(int side=0;side<2;side++) {
        MeshBuilder mb;buildSleeveRest(mb);
        g_arm[side].rest=mb.vertices;g_arm[side].out=mb.vertices;g_arm[side].indices=mb.indices;g_arm[side].mesh=mb.build();
    }
}

static void destroyHandMeshes() {
    for (int s = 0; s < 2; s++) { g_side[s].mesh.destroy(); g_side[s].rest.clear(); g_side[s].out.clear(); g_side[s].b0.clear(); g_side[s].b1.clear(); g_side[s].w1.clear(); }
    for(auto& a:g_arm) { a.mesh.destroy();a.rest.clear();a.out.clear();a.indices.clear(); }
    g_cuff[0]=g_cuff[1]=CuffFrame();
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
        if(rp.y<0&&g_cuff[side].angle>.000001f) {
            // The original glove's cuff crosses the actual wrist joint. Bend
            // that cuff into the forearm, leaving every palm/finger vertex
            // (rest Y>=0) exactly where its established rig put it.
            const auto& cuff=g_cuff[side];const float u=clampf(-rp.y/S.cuffLength,0,1);
            // Mostly uniform bend rate avoids concentrating the fold at the
            // middle of a short cuff. Ease both ends to preserve tangent
            // continuity with the palm and the straight forearm.
            constexpr float edge=.08f;
            const float blend=u<edge?u*u/(2*edge*(1-edge)):u>1-edge?1-(1-u)*(1-u)/(2*edge*(1-edge)):(u-edge*.5f)/(1-edge);
            const float angle=cuff.angle*blend;
            const float derivative=u>0&&u<1?-std::min(1.f,std::min(u,1-u)/edge)/((1-edge)*S.cuffLength):0;
            const Vec3 jacobian=cross(cuff.axis,pp)*(cuff.angle*derivative);
            const float determinant=1+jacobian.y;
            if(std::fabs(determinant)>.00001f)nn.y-=dot(jacobian,nn)/determinant;
            auto rotate=[&](const Vec3& v){return v*std::cos(angle)+cross(cuff.axis,v)*std::sin(angle)+cuff.axis*dot(cuff.axis,v)*(1-std::cos(angle));};
            pp=rotate(pp);nn=normalize(rotate(nn));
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
    if(radius>.00001f) {
        // Select on the exact two-bone circle. Penalize actual anatomical
        // problems, not an arbitrary angular cone: a back/down elbow may need
        // a large swivel without becoming a high or cross-body elbow.
        const Vec3 lateral=cross(axis,pole);
        const float highLimit=clampf(r.wrist.y-.025f,-.28f,-.12f);
        auto cost=[&](float angle) {
            const Vec3 candidate=circle+(pole*std::cos(angle)+lateral*std::sin(angle))*radius;
            const float wrist=1-clampf(dot((r.wrist-candidate)/r.forearm,handY),-1,1);
            const float high=std::max(0.f,(candidate.y-highLimit)/.10f);
            const float across=std::max(0.f,(-sign*candidate.x-.025f)/.10f);
            const float forward=std::max(0.f,(r.wrist.z+.06f-candidate.z)/.10f);
            return 3*wrist*wrist+1.5f*high*high+2*across*across+forward*forward+.02f*(1-std::cos(angle));
        };
        constexpr int steps=32;const float step=2*PI/steps;float best=0,bestCost=cost(0);
        for(int i=0;i<steps;++i){const float angle=-PI+i*step,c=cost(angle);if(c<bestCost){bestCost=c;best=angle;}}
        float lo=best-step,hi=best+step;
        for(int i=0;i<18;++i){const float a=lo+(hi-lo)/3,b=hi-(hi-lo)/3;if(cost(a)<cost(b))hi=b;else lo=a;}
        const float angle=(lo+hi)*.5f;pole=normalize(pole*std::cos(angle)+lateral*std::sin(angle));
    }
    r.elbow=circle+pole*radius;return r;
}
ViewArmRig advanceViewArm(int side,const Mat4& hand,const ViewArmRig* previous,float dt) {
    auto rig=solveViewArm(side,hand);if(!previous)return rig;
    const Vec3 axis=normalize(rig.wrist-rig.shoulder);const float dist=length(rig.wrist-rig.shoulder);
    const float along=(rig.upper*rig.upper-rig.forearm*rig.forearm+dist*dist)/(2*std::max(.001f,dist));
    const Vec3 center=rig.shoulder+axis*along;const float radius=length(rig.elbow-center);
    Vec3 old=previous->elbow-center;old-=axis*dot(old,axis);
    if(radius<.0001f||length2(old)<.000001f)return rig;
    old=normalize(old);const Vec3 target=(rig.elbow-center)/radius;
    const float cosine=clampf(dot(old,target),-1,1),angle=std::acos(cosine);
    const float step=std::min(angle,16.f*clampf(dt,0,.05f));
    Vec3 tangent=target-old*cosine;
    if(length2(tangent)<.000001f)tangent=cross(axis,old);else tangent=normalize(tangent);
    // Preserve both bone lengths while transporting the elbow around its
    // circle. A different global IK minimum must never teleport the elbow.
    rig.elbow=center+(old*std::cos(step)+tangent*std::sin(step))*radius;
    return rig;
}
static void skinSleeve(int side,const Mat4& hand,const std::vector<Vertex>& rest,const std::vector<uint32_t>& indices,std::vector<Vertex>& out,const ViewArmRig* posed=nullptr) {
    const auto rig=posed?*posed:solveViewArm(side,hand);
    const Vec3 handY=normalize(hand.transformDir({0,1,0})),handZ=normalize(hand.transformDir({0,0,1}));
    const Vec3 foreY=normalize(rig.wrist-rig.elbow),upperY=normalize(rig.elbow-rig.shoulder);
    const float bend=std::acos(clampf(dot(foreY,upperY),-1,1)),halfTan=std::tan(bend*.5f);
    const float trim=clampf(.055f*halfTan,.012f,.12f),bendRadius=trim/std::max(.0001f,halfTan);
    Vec3 hinge=cross(foreY,upperY);if(length2(hinge)<.000001f)hinge=handZ;hinge=normalize(hinge);
    const Vec3 arcStart=rig.elbow+foreY*trim,arcCenter=arcStart+cross(hinge,-foreY)*bendRadius;
    auto turn=[](const Vec3& v,const Vec3& axis,float angle) {
        return v*std::cos(angle)+cross(axis,v)*std::sin(angle)+axis*dot(axis,v)*(1-std::cos(angle));
    };
    Vec3 y=handY,z=handZ,x=normalize(cross(y,z));float previousT=-1;Vec3 center,inward;bool atElbow=false;
    for(size_t i=0;i<rest.size();++i) {
        const auto& v=rest[i];const float t=-v.pos.y;
        if(std::fabs(t-previousT)>.00001f) {
            previousT=t;Vec3 targetY;atElbow=false;
            if(bend>.001f&&t>rig.forearm-trim&&t<rig.forearm+trim) {
                // A compact circular elbow fillet connects straight limb
                // sections. Unlike a whole-arm Bezier, it cannot bow the
                // forearm or turn its midpoint into another apparent joint.
                const float angle=bend*(t-(rig.forearm-trim))/(2*trim);
                center=arcCenter+turn(arcStart-arcCenter,hinge,angle);
                targetY=turn(foreY,hinge,angle);inward=normalize(arcCenter-center);atElbow=true;
            } else if(t<=rig.forearm) {
                center=rig.wrist-foreY*t;targetY=foreY;
            } else {
                center=rig.elbow-upperY*(t-rig.forearm);targetY=upperY;
            }
            // Transport one rigid cross-section; never linearly blend opposing
            // bone matrices, which collapses the entire elbow diameter.
            const Vec3 turn=cross(y,targetY);const float sine=length(turn),cosine=clampf(dot(y,targetY),-1,1);
            if(sine>.00001f){const Vec3 axis=turn/sine;z=z*cosine+cross(axis,z)*sine+axis*dot(axis,z)*(1-cosine);}
            y=targetY;z-=y*dot(y,z);if(length2(z)<.00001f)z=cross(x,y);z=normalize(z);x=normalize(cross(y,z));z=normalize(cross(x,y));
        }
        Vec3 radial=x*v.pos.x+z*v.pos.z;
        if(atElbow) {
            // Only inner crease cloth compresses at a very folded elbow. The
            // outer contour and lateral width retain their full volume.
            const float inner=dot(radial,inward),limit=.78f*bendRadius;
            if(inner>limit)radial-=inward*(inner-limit);
        }
        out[i].pos=center+radial;out[i].normal={};
    }
    // Cloth normals must describe the final deformed triangles, including
    // cuff gathers and the elbow crease, not a rotated straight-cylinder normal.
    for(size_t i=0;i+2<indices.size();i+=3) {
        const uint32_t a=indices[i],b=indices[i+1],c=indices[i+2];
        const Vec3 n=cross(out[b].pos-out[a].pos,out[c].pos-out[a].pos);
        out[a].normal+=n;out[b].normal+=n;out[c].normal+=n;
    }
    const size_t ringWidth=rest.size()/49;
    if(ringWidth>1)for(size_t start=0;start+ringWidth<=out.size();start+=ringWidth) {
        const Vec3 n=out[start].normal+out[start+ringWidth-1].normal;
        out[start].normal=out[start+ringWidth-1].normal=n;
    }
    for(auto& v:out)v.normal=length2(v.normal)>.000000000001f?normalize(v.normal):Vec3(0,0,1);
}
void buildPosedViewSleeve(MeshBuilder& mesh,int side,const Mat4& hand,const ViewArmRig* rig) {
    MeshBuilder rest;buildSleeveRest(rest);mesh=rest;
    skinSleeve(side,hand,rest.vertices,rest.indices,mesh.vertices,rig);
}
void ViewHands::poseArm(int side,const Mat4& hand,const ViewArmRig* posed) {
    side=clampInt(side,0,1);const auto rig=posed?*posed:solveViewArm(side,hand);
    const Vec3 foreY=normalize(rig.wrist-rig.elbow);
    const Vec3 hx=normalize(hand.transformDir({1,0,0})),hy=normalize(hand.transformDir({0,1,0})),hz=normalize(hand.transformDir({0,0,1}));
    const Vec3 localFore{dot(foreY,hx),dot(foreY,hy),dot(foreY,hz)};
    CuffFrame cuff;cuff.angle=std::acos(clampf(localFore.y,-1,1));
    const Vec3 axis=cross(Vec3(0,1,0),localFore);if(length2(axis)>.000001f)cuff.axis=normalize(axis);
    if(std::fabs(cuff.angle-g_cuff[side].angle)>1.e-6f||length2(cuff.axis-g_cuff[side].axis)>1.e-10f)g_side[side].posed=false;
    g_cuff[side]=cuff;
    // The same cuff state is required by CPU geometry tests before a GL mesh
    // exists; only the GPU sleeve upload depends on a live VBO.
    ArmMesh& a=g_arm[side];if(!a.mesh.vbo)return;
    skinSleeve(side,hand,a.rest,a.indices,a.out,&rig);
    glBindBuffer(GL_ARRAY_BUFFER,a.mesh.vbo);
    glBufferSubData(GL_ARRAY_BUFFER,0,(GLsizeiptr)(a.out.size()*sizeof(Vertex)),a.out.data());
}
