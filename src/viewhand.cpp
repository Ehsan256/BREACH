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
#include <map>
#include <tuple>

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
    std::vector<uint32_t> cuffIndices, normalGroup;
    std::vector<Vec3> cuffNormals;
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
    S.cuffIndices.clear();S.normalGroup.clear();
    std::map<std::tuple<float,float,float>,uint32_t> normalGroups;
    for(const auto& vertex:S.rest) {
        const auto key=std::make_tuple(vertex.pos.x,vertex.pos.y,vertex.pos.z);
        const auto found=normalGroups.emplace(key,uint32_t(normalGroups.size()));
        S.normalGroup.push_back(found.first->second);
    }
    S.cuffNormals.resize(normalGroups.size());
    for(size_t i=0;i+2<mb.indices.size();i+=3) {
        const auto a=mb.indices[i],b=mb.indices[i+1],c=mb.indices[i+2];
        if(S.rest[a].pos.y<0||S.rest[b].pos.y<0||S.rest[c].pos.y<0) {
            S.cuffIndices.push_back(a);S.cuffIndices.push_back(b);S.cuffIndices.push_back(c);
        }
    }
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

namespace {
// Extra rings are spent at the sewn cuff and articular crease, not uniformly
// along a featureless tube. Distances are measured from the wrist on the bones.
constexpr float SLEEVE_STATIONS[] = {
    0,.008f,.016f,.024f,.032f,.040f,.048f,.056f,.066f,.080f,
    .098f,.118f,.140f,.163f,.187f,.210f,.230f,.248f,.260f,.270f,
    .280f,.289f,.297f,.304f,.310f,.316f,.323f,.331f,.340f,.350f,
    .360f,.372f,.388f,.408f,.430f,.452f,.474f,.496f,.518f,.540f,
    .560f,.578f,.594f,.607f,.617f,.625f,.632f,.637f,.640f
};
constexpr int SLEEVE_RINGS=sizeof(SLEEVE_STATIONS)/sizeof(SLEEVE_STATIONS[0]);
float bell(float v,float center,float width) { const float x=(v-center)/width;return std::exp(-x*x); }
struct SleeveSection { float t,width,depth; };
constexpr SleeveSection SLEEVE_SECTIONS[] = {
    {0,.0195f,.0155f},{.040f,.021f,.0165f},{.064f,.025f,.0195f},
    {.110f,.031f,.024f},{.180f,.041f,.030f},{.225f,.044f,.033f},
    {.275f,.039f,.031f},{.310f,.039f,.031f},{.355f,.042f,.035f},
    {.420f,.051f,.043f},{.500f,.058f,.046f},{.590f,.063f,.050f},
    {.640f,.066f,.052f}
};
}
int viewArmSleeveRingCount() { return SLEEVE_RINGS; }
float viewArmSleeveStation(int ring) { return SLEEVE_STATIONS[clampInt(ring,0,SLEEVE_RINGS-1)]; }
static void buildSleeveRest(MeshBuilder& mb) {
    std::vector<Ring> rings;rings.reserve(SLEEVE_RINGS);
    const float fit=tacticalHandsVariant()==3?.91f:tacticalHandsVariant()==2?1.025f:1.f;
    for(float t:SLEEVE_STATIONS) {
        int k=0;while(k+2<int(sizeof(SLEEVE_SECTIONS)/sizeof(SLEEVE_SECTIONS[0]))&&t>SLEEVE_SECTIONS[k+1].t)++k;
        const auto& a=SLEEVE_SECTIONS[k];const auto& b=SLEEVE_SECTIONS[k+1];
        const float w=smoothstepf(a.t,b.t,t);
        Ring ring;ring.c={0,-t,0};ring.u={1,0,0};ring.v={0,0,1};
        ring.a=lerpf(a.width,b.width,w)*fit;ring.b=lerpf(a.depth,b.depth,w)*fit;
        // An ulna-side plane and broad extensor surface read as a forearm
        // under woven cloth. The cuff is flat across the wrist, not round.
        ring.n=lerpf(2.7f,2.25f,smoothstepf(.045f,.14f,t));
        ring.shade=t<.025f?.65f:1.f;rings.push_back(ring);
    }
    const size_t start=mb.vertices.size(),ringWidth=dseg(24)+1;
    loftRings(mb,rings,24,{1,1,1},.30f,false,false);
    for(size_t i=start;i<mb.vertices.size();++i) {
        auto& v=mb.vertices[i];const float around=float((i-start)%ringWidth)/(ringWidth-1),angle=around*2*PI,t=-v.pos.y;
        const float c=std::cos(angle),sn=std::sin(angle);
        const float fore=bell(t,.215f,.073f),upper=bell(t,.49f,.11f);
        // Broad asymmetric brachioradialis / extensor mass and triceps plane;
        // these alter the silhouette before any material or normal map is used.
        const float muscle=.0028f*fore*std::pow(std::max(0.f,std::cos(angle-.55f)),4)
                         +.0021f*upper*std::cos(3*angle+.4f);
        const float cuffBand=.0012f*bell(t,.066f,.007f);
        const float gathers=.0011f*bell(t,.092f,.030f)*std::sin(t*145+1.1f*sn);
        const float seam=.0011f*std::pow(std::max(0.f,std::cos(angle-2.35f)),32)*smoothstepf(.055f,.085f,t);
        // The outer longitudinal seam and sparse oblique folds interrupt the
        // plastic highlight without making a stack of circumferential rings.
        const float drape=.0013f*upper*std::sin(t*67+2.2f*sn)*(.35f+.65f*c*c);
        const float relief=muscle+cuffBand+gathers+seam+drape;
        v.pos.x+=c*relief;v.pos.z+=sn*relief;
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
            const auto& cuff=g_cuff[side];
            auto bend=[&](const Vec3& point,float restY) {
                const float u=clampf(-restY/S.cuffLength,0,1);
                constexpr float edge=.08f;
                const float weight=u<edge?u*u/(2*edge*(1-edge)):u>1-edge?1-(1-u)*(1-u)/(2*edge*(1-edge)):(u-edge*.5f)/(1-edge);
                const float angle=cuff.angle*weight;
                return point*std::cos(angle)+cross(cuff.axis,point)*std::sin(angle)+cuff.axis*dot(cuff.axis,point)*(1-std::cos(angle));
            };
            if(rp.y<=-S.cuffLength)pp=bend(pp,rp.y);
            else {
                // The authored marching-cubes sculpt has very thin triangles
                // on a 2.8mm cage (build_tactical_hands.py). Sampling a curved
                // map independently at their vertices can turn these slivers
                // over even when the continuous deformation is invertible.
                // Interpolate deformed cage rows instead; the rest topology,
                // palm and every finger vertex remain exactly the same.
                constexpr float cageOrigin=-.070f,cageStep=.0028f;
                const float lo=cageOrigin+std::floor((rp.y-cageOrigin)/cageStep)*cageStep;
                const float hi=lo+cageStep,weight=clampf((rp.y-lo)/cageStep,0,1);
                Vec3 a=pp,b=pp;a.y+=lo-rp.y;b.y+=hi-rp.y;
                pp=lerp(bend(a,lo),bend(b,hi),weight);
            }
        }
        S.out[i].pos = pp;
        S.out[i].normal = nn;
        S.out[i].uv = S.rest[i].uv;
        S.out[i].color = S.rest[i].color;
    }
    if(g_cuff[side].angle>.000001f) {
        std::fill(S.cuffNormals.begin(),S.cuffNormals.end(),Vec3());
        for(size_t i=0;i+2<S.cuffIndices.size();i+=3) {
            const auto a=S.cuffIndices[i],b=S.cuffIndices[i+1],c=S.cuffIndices[i+2];
            const Vec3 normal=cross(S.out[b].pos-S.out[a].pos,S.out[c].pos-S.out[a].pos);
            S.cuffNormals[S.normalGroup[a]]+=normal;
            S.cuffNormals[S.normalGroup[b]]+=normal;
            S.cuffNormals[S.normalGroup[c]]+=normal;
        }
        // Weld normal sums across material islands; only cuff normals change.
        // A smooth analytic normal is not a valid substitute for the actual
        // bent triangle normal on the narrow cloth folds at this resolution.
        for(size_t i=0;i<n;++i)if(S.rest[i].pos.y<0) {
            const Vec3 normal=S.cuffNormals[S.normalGroup[i]];
            if(length2(normal)>1.e-20f)S.out[i].normal=normalize(normal);
        }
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

namespace {
Vec3 armTurn(const Vec3& v,const Vec3& axis,float angle) {
    return v*std::cos(angle)+cross(axis,v)*std::sin(angle)+axis*dot(axis,v)*(1-std::cos(angle));
}
Vec3 armSwing(const Vec3& v,const Vec3& from,const Vec3& to,const Vec3& fallback) {
    const Vec3 axis=cross(from,to);const float sine=length(axis),cosine=clampf(dot(from,to),-1,1);
    if(sine>.00001f)return armTurn(v,axis/sine,std::atan2(sine,cosine));
    return cosine<0?armTurn(v,fallback,PI):v;
}
Vec3 bodyElbow(int side,const Vec3& axis,const Vec3& center,float radius,const Vec3& pole) {
    if(radius<.00001f)return center;
    const float sign=side==0?1.f:-1.f;
    const Vec3 tangent=cross(axis,pole);
    struct Plane { float a,b,c; };
    // Clip the exact two-bone elbow circle against torso-space planes. This
    // depends only on the wrist position and body, never glove orientation.
    // A small margin keeps skin and numerical noise below the eye line and
    // on the arm's own side of the chest.
    const Plane planes[]={{radius*pole.y,radius*tangent.y,-.106f-center.y},
                          {-sign*radius*pole.x,-sign*radius*tangent.x,.034f+sign*center.x}};
    float candidates[7]={0};int count=1;
    for(const auto& plane:planes) {
        const float amplitude=std::sqrt(plane.a*plane.a+plane.b*plane.b);
        if(amplitude<.000001f)continue;
        const float angle=std::atan2(plane.b,plane.a),ratio=plane.c/amplitude;
        if(ratio>=-1&&ratio<=1) {
            const float offset=std::acos(ratio);
            candidates[count++]=angle-offset;candidates[count++]=angle+offset;
        }
        candidates[count++]=angle+PI;
    }
    float best=0,bestAngle=1.e9f,fallback=0,fallbackCost=1.e9f;
    for(int i=0;i<count;++i) {
        const float angle=candidates[i],c=std::cos(angle),s=std::sin(angle);
        float error=0;bool valid=true;
        for(const auto& plane:planes) {
            const float violation=std::max(0.f,plane.a*c+plane.b*s-plane.c);
            valid&=violation<.000002f;error+=violation*violation;
        }
        const float distance=std::fabs(std::atan2(s,c));
        if(valid&&distance<bestAngle){bestAngle=distance;best=angle;}
        const float cost=error+.000001f*(1-c);
        if(cost<fallbackCost){fallbackCost=cost;fallback=angle;}
    }
    const float angle=bestAngle<1.e8f?best:fallback;
    return center+(pole*std::cos(angle)+tangent*std::sin(angle))*radius;
}
void relieveArmWrist(int side,const Mat4& hand,ViewArmRig& rig) {
    const Vec3 handY=normalize(hand.transformDir({0,1,0}));
    const Vec3 fore=normalize(rig.wrist-rig.elbow);
    const float wristAngle=std::acos(clampf(dot(fore,handY),-1,1));
    const float amount=smoothstepf(deg2rad(65.f),deg2rad(76.f),wristAngle);
    if(amount<=0)return;
    const Vec3 delta=rig.wrist-rig.shoulder;const float distance=length(delta);
    const Vec3 axis=delta/std::max(.001f,distance);
    const float along=(rig.upper*rig.upper-rig.forearm*rig.forearm+distance*distance)/(2*std::max(.001f,distance));
    const Vec3 center=rig.shoulder+axis*along;const float radius=length(rig.elbow-center);
    if(radius<.00001f)return;
    const Vec3 pole=(rig.elbow-center)/radius,tangent=cross(axis,pole);
    const float sign=side==0?1.f:-1.f;
    struct Plane { float a,b,c; };
    const Plane planes[]={{radius*pole.y,radius*tangent.y,-.106f-center.y},
                          {-sign*radius*pole.x,-sign*radius*tangent.x,.034f+sign*center.x}};
    constexpr float limit=.30f;
    float cuts[7]={-limit,0,limit};int count=3;
    for(const auto& plane:planes) {
        const float amplitude=std::sqrt(plane.a*plane.a+plane.b*plane.b);
        if(amplitude<.000001f||std::fabs(plane.c)>amplitude)continue;
        const float phase=std::atan2(plane.b,plane.a),offset=std::acos(clampf(plane.c/amplitude,-1,1));
        for(float root:{phase-offset,phase+offset}) {
            const float angle=std::atan2(std::sin(root),std::cos(root));
            if(angle> -limit&&angle<limit)cuts[count++]=angle;
        }
    }
    std::sort(cuts,cuts+count);float lo=-limit,hi=limit;
    for(int i=0;i+1<count;++i) {
        const float mid=(cuts[i]+cuts[i+1])*.5f;bool feasible=true;
        for(const auto& plane:planes)feasible&=plane.a*std::cos(mid)+plane.b*std::sin(mid)<=plane.c+.000002f;
        if(!feasible) {
            if(mid<0)lo=std::max(lo,cuts[i+1]);
            else hi=std::min(hi,cuts[i]);
        }
    }
    // Only extreme flexion recruits a little shoulder swivel. The tangent
    // gradient is continuous, ignores axial wrist roll, and cannot select an
    // opposite IK branch when the best unconstrained angle wraps at +/-PI.
    // Normal wrist flexion and pronation leave the upper arm independent.
    const float desired=std::atan2(-dot(tangent,handY),std::max(.15f,-dot(pole,handY)));
    const float angle=clampf(desired,lo,hi)*amount;
    rig.elbow=center+(pole*std::cos(angle)+tangent*std::sin(angle))*radius;
}
float armWristTwist(int side,const Mat4& hand,const ViewArmRig& rig) {
    const Vec3 fore=normalize(rig.wrist-rig.elbow),neutralX=rig.hinge*(side==0?-1.f:1.f);
    const Vec3 handY=normalize(hand.transformDir({0,1,0}));
    Vec3 cuffX=armSwing(normalize(hand.transformDir({1,0,0})),handY,fore,neutralX);
    cuffX=normalize(cuffX-fore*dot(cuffX,fore));
    return std::atan2(dot(cross(neutralX,cuffX),fore),dot(neutralX,cuffX));
}
void armFrame(int side,const Mat4& hand,ViewArmRig& rig,const ViewArmRig* previous=nullptr,float dt=0) {
    const Vec3 fore=normalize(rig.wrist-rig.elbow),upper=normalize(rig.elbow-rig.shoulder);
    Vec3 hinge=cross(fore,upper);if(length2(hinge)>.000001f)rig.hinge=normalize(hinge);
    constexpr float twistLimit=2.0943951f;
    rig.forearmTwist=clampf(armWristTwist(side,hand,rig),-twistLimit,twistLimit);
    if(previous) {
        // A human radius cannot accumulate full turns. Keep a bounded rest
        // roll and unwind it at a finite rate when a handling track crosses
        // the angular seam, instead of winding the entire sleeve into a coil.
        const float old=clampf(previous->forearmTwist,-twistLimit,twistLimit);
        rig.forearmTwist=old+clampf(rig.forearmTwist-old,-10.f*clampf(dt,0,.05f),10.f*clampf(dt,0,.05f));
    }
}
}
Vec3 viewArmShoulder(int side) { return {side==0?.23f:-.23f,-.38f,.10f}; }
ViewArmRig solveViewArm(int side,const Mat4& hand) {
    ViewArmRig rig;const float sign=side==0?1.f:-1.f;
    rig.wrist=rig.requestedWrist=hand.transformPoint({});rig.shoulder=viewArmShoulder(side);
    Vec3 d=rig.wrist-rig.shoulder;float distance=length(d);const Vec3 axis=distance>.0001f?d/distance:Vec3(0,0,-1);
    const float reach=rig.forearm+rig.upper-.018f;
    rig.protraction=clampf(distance-reach,0,VIEW_ARM_MAX_PROTRACTION);
    rig.shoulder+=axis*rig.protraction;distance-=rig.protraction;
    if(distance>reach){rig.reachError=distance-reach;distance=reach;rig.wrist=rig.shoulder+axis*distance;}
    // A human elbow cannot fold its forearm through the upper arm. This lower
    // separation retains a small joint clearance at maximum flexion (~150deg).
    constexpr float minimumReach=.168f;
    if(distance<minimumReach){rig.reachError=minimumReach-distance;distance=minimumReach;rig.wrist=rig.shoulder+axis*distance;}
    // Keep a definite outward/downward component in the body reference.
    // A mostly rearward pole becomes antiparallel to the shoulder/wrist ray
    // on close grips; its projection then switches between distant feasible
    // elbow arcs. This reference stays on the anatomical outward branch.
    Vec3 pole={sign*3.f,-1.2f,2.f};pole-=axis*dot(pole,axis);
    if(length2(pole)<.0001f){pole=Vec3(sign,0,.35f)-axis*dot(Vec3(sign,0,.35f),axis);}
    if(length2(pole)<.0001f)pole=cross(axis,Vec3(0,1,0));
    pole=normalize(pole);
    const float along=(rig.upper*rig.upper-rig.forearm*rig.forearm+distance*distance)/(2*distance);
    const float radius=std::sqrt(std::max(0.f,rig.upper*rig.upper-along*along));
    rig.elbow=bodyElbow(side,axis,rig.shoulder+axis*along,radius,pole);
    relieveArmWrist(side,hand,rig);
    rig.hinge=normalize(cross(axis,pole));armFrame(side,hand,rig);return rig;
}
ViewArmRig advanceViewArm(int side,const Mat4& hand,const ViewArmRig* previous,float dt) {
    auto rig=solveViewArm(side,hand);if(!previous)return rig;
    // Joint positions are a single-valued function of the already smoothed
    // handling wrist. Reprojecting a historical elbow onto the constrained
    // circle can latch different arcs at 30/60/240 FPS. Only the bounded cloth
    // roll needs temporal state; it cannot change either bone or elbow branch.
    armFrame(side,hand,rig,previous,dt);return rig;
}
// Intersect a positive radial ray with the authored, closed cloth section.
// Sampling the profile periodically lets the distal outline follow the cuff
// without rotating a longitudinal row of vertices through extra full turns.
static float sleeveProfileRadius(const std::vector<Vertex>& rest,size_t start,size_t width,float rx,float rz,float fallback) {
    for(size_t j=0;j+1<width;++j) {
        const Vec3 a=rest[start+j].pos,b=rest[start+j+1].pos;
        const float ex=b.x-a.x,ez=b.z-a.z,den=rx*ez-rz*ex;
        if(std::fabs(den)<1.e-9f)continue;
        const float along=(a.x*rz-a.z*rx)/den;
        if(along<-.00001f||along>1.00001f)continue;
        const float radius=(a.x*ez-a.z*ex)/den;
        if(radius>0)return radius;
    }
    return fallback;
}
static void skinSleeve(int side,const Mat4& hand,const std::vector<Vertex>& rest,const std::vector<uint32_t>& indices,std::vector<Vertex>& out,const ViewArmRig* posed=nullptr) {
    const auto rig=posed?*posed:solveViewArm(side,hand);
    const Vec3 foreY=normalize(rig.wrist-rig.elbow),upperY=normalize(rig.elbow-rig.shoulder);
    const Vec3 hinge=normalize(rig.hinge);const float mirror=side==0?-1.f:1.f;
    const Vec3 foreX=hinge*mirror,foreZ=normalize(cross(foreX,foreY));
    const Vec3 upperX=foreX,upperZ=normalize(cross(upperX,upperY));
    const float cuffTwist=armWristTwist(side,hand,rig);
    const float bend=std::acos(clampf(dot(foreY,upperY),-1,1)),halfTan=std::tan(bend*.5f);
    const float trim=clampf(.032f*halfTan,.008f,.116f),bendRadius=trim/std::max(.0001f,halfTan);
    const Vec3 arcStart=rig.elbow+foreY*trim,arcCenter=arcStart+cross(hinge,-foreY)*bendRadius;
    // The outer articular panel stays over the real olecranon. A plain swept
    // tube cuts the corner and makes the elbow disappear inside the sleeve.
    const float jointOffset=bendRadius*(1/std::max(.1f,std::cos(bend*.5f))-1);
    const float flex=smoothstepf(.15f,1.8f,bend);
    const float creaseApron=std::min(.022f,std::max(.005f,.129f-trim));
    const size_t ringWidth=rest.size()/SLEEVE_RINGS;
    out.resize(rest.size());
    for(size_t row=0;row<SLEEVE_RINGS;++row) {
        const float t=SLEEVE_STATIONS[row];Vec3 center,x,z;
        float cuffProfile=0,profileCos=1,profileSin=0;
        Vec3 outside=normalize(cross(hinge,t<=rig.forearm?foreY:upperY));
        float joint=0,arcFraction=0;
        const float compression=1-smoothstepf(trim,trim+creaseApron,std::fabs(t-rig.forearm));
        const bool atElbow=bend>.001f&&t>rig.forearm-trim&&t<rig.forearm+trim;
        if(atElbow) {
            arcFraction=(t-(rig.forearm-trim))/(2*trim);
            const float angle=bend*arcFraction;
            center=arcCenter+armTurn(arcStart-arcCenter,hinge,angle);
            x=foreX;z=armTurn(foreZ,hinge,angle);outside=normalize(center-arcCenter);
            joint=std::sin(PI*arcFraction);joint*=joint;
        } else if(t<=rig.forearm) {
            center=rig.wrist-foreY*t;
            // The proximal ulna/elbow and the upper arm remain independent of
            // wrist pronation. Most axial roll belongs to the distal radius.
            const float twistEnd=std::min(.245f,rig.forearm-trim);
            const float twistWeight=1-smoothstepf(.055f,twistEnd,t);
            const float roll=rig.forearmTwist*twistWeight;
            cuffProfile=1-smoothstepf(.040f,std::min(.19f,twistEnd),t);
            profileCos=std::cos(cuffTwist-roll);profileSin=std::sin(cuffTwist-roll);
            x=armTurn(foreX,foreY,roll);z=normalize(cross(x,foreY));
        } else {center=rig.elbow-upperY*(t-rig.forearm);x=upperX;z=upperZ;}
        for(size_t j=0;j<ringWidth;++j) {
            const size_t i=row*ringWidth+j;const auto& vertex=rest[i];
            Vec3 radial=x*vertex.pos.x+z*vertex.pos.z;
            if(cuffProfile>0) {
                // The glove and sleeve overlap rather than sharing vertices.
                // Match the rotated cuff outline using positive radial shape
                // interpolation. Blending scalar angles here creates a 2PI
                // branch jump during ordinary reloads; unwrapping them forever
                // instead coils the sleeve after repeated handling loops.
                const float radius=std::sqrt(vertex.pos.x*vertex.pos.x+vertex.pos.z*vertex.pos.z);
                if(radius>1.e-6f) {
                    const float rx=(vertex.pos.x*profileCos-vertex.pos.z*profileSin)/radius;
                    const float rz=(vertex.pos.z*profileCos+vertex.pos.x*profileSin)/radius;
                    const float target=sleeveProfileRadius(rest,row*ringWidth,ringWidth,rx,rz,radius);
                    radial=radial*lerpf(1.f,target/radius,cuffProfile);
                }
            }
            const float inner=dot(radial,outside);
            if(inner<0&&compression>0) {
                // Blend into the straight cloth just outside the joint. A
                // hard clamp at the arc boundary pops a ring inward as flex
                // moves that boundary across it. The complete correction
                // remains within 129mm of the elbow on either rigid segment.
                const float compressed=std::min(-inner,.73f*bendRadius);
                radial+=outside*((-compressed-inner)*compression);
            }
            if(atElbow) {
                float outer=dot(radial,outside);const float lateral=dot(radial,hinge);
                const float lateralFraction=clampf(std::fabs(lateral)/.043f,0,1);
                if(outer>0) {
                    // Broad lateral epicondyles and a small posterior tip,
                    // rather than a swollen circular ball on a rubber tube.
                    const float posterior=std::pow(clampf(outer/.032f,0,1),1.35f);
                    radial+=outside*(joint*(jointOffset+.0055f*flex)*posterior);
                } else {
                    // Compression is confined to the inside of the hinge.
                    // Preserve lateral width and keep the fabric off the arc
                    // center so heavily folded poses cannot invert triangles.
                    const float crease=.0016f*flex*joint*(1-lateralFraction*lateralFraction)*std::sin((t-rig.forearm)*185+1.2f*lateral/.043f);
                    radial+=outside*crease;
                }
                radial+=hinge*(lateral*.075f*joint*flex);
            }
            out[i]=vertex;out[i].pos=center+radial;out[i].normal={};
        }
    }
    for(size_t i=0;i+2<indices.size();i+=3) {
        const uint32_t a=indices[i],b=indices[i+1],c=indices[i+2];
        const Vec3 normal=cross(out[b].pos-out[a].pos,out[c].pos-out[a].pos);
        out[a].normal+=normal;out[b].normal+=normal;out[c].normal+=normal;
    }
    if(ringWidth>1)for(size_t start=0;start+ringWidth<=out.size();start+=ringWidth) {
        const Vec3 normal=out[start].normal+out[start+ringWidth-1].normal;
        out[start].normal=out[start+ringWidth-1].normal=normal;
    }
    for(auto& vertex:out)vertex.normal=length2(vertex.normal)>1.e-12f?normalize(vertex.normal):Vec3(0,0,1);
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
