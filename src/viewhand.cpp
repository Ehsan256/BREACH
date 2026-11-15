// Articulated first-person hands (see viewhand.h). The glove is built once per side in a neutral rest pose; every vertex is skinned to one or
// two of the 16 bones (palm / 3 thumb bones / 3 bones per finger). Each digit is ONE continuous loft (rounded 10-vertex cross-section, tapering to a
// rounded tip) with extra rings concentrated at the joints, weighted with a smooth 2-bone blend so knuckles bend without candy-wrapper collapse.
// Each frame the bone matrices come from the curl table (with joint limits) and the vertices are re-skinned on the CPU into a dynamic buffer.
#include "viewhand.h"
#include "models_prims.h"
#include "gl_loader.h"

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
GLuint g_gloveTex = 0;
GLuint g_gloveNormal = 0;
Mat4 g_invBind[2][NBONES];

Mat4 Rz(float a) { return Mat4::rotationZ(a); }
Mat4 Rx(float a) { return Mat4::rotationX(a); }
Mat4 Ry(float a) { return Mat4::rotationY(a); }

float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
float hash1(int x, int y) { unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (float)((h ^ (h >> 16)) & 1023) / 1023.0f; }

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

// Original stitched nylon / suede atlas. The normal map is derived from the
// same height function, so seams and weave respond to the actual viewmodel light.
static float gloveHeight(int x,int y,int w,int h) {
    x=(x+w)%w;y=(y+h)%h;bool palm=x>=w/2;int local=x%(w/2);
    float u=local/float(w/2),v=y/float(h);
    float fiber=std::sin(u*PI*160)*std::sin(v*PI*128);
    float crosshatch=.5f+.5f*std::sin(u*PI*32+std::sin(v*PI*32)*.9f);
    float pores=hash1(x/2,y/2)*.07f+hash1(x,y)*.025f;
    int edge=std::min(std::min(local,w/2-local),std::abs(local-w/4));
    float seam=edge<4?-.12f:edge<8?.04f:0;
    float stitch=edge>=4&&edge<=7&&y%24<14?.13f:0;
    return palm?.45f+fiber*.015f+pores:.45f+fiber*.035f+crosshatch*.025f+pores+seam+stitch;
}
GLuint makeGloveTex() {
    const int W=512,H=512;std::vector<unsigned char> px(W*H*4);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
        float height=gloveHeight(x,y,W,H),wear=hash1(x/17,y/13)*.025f;
        float shade=clampf(.80f+(height-.45f)*.8f+wear,.55f,.96f);
        int at=(y*W+x)*4;px[at]=(unsigned char)(shade*247);px[at+1]=(unsigned char)(shade*246);px[at+2]=(unsigned char)(shade*239);px[at+3]=255;
    }
    return createTextureRGBA(W,H,px.data(),true,true);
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

    const Vec3 knit(.24f,.25f,.23f), palmCol(.17f,.16f,.14f), guard(.28f,.27f,.22f), dark(.075f,.075f,.07f), tab(.27f,.28f,.24f);
    auto mark = [&](size_t start, int b0, int b1 = 0, float w = 0.0f) {
        for (size_t i = start; i < mb.vertices.size(); i++) { S.b0.push_back((uint8_t)b0); S.b1.push_back((uint8_t)b1); S.w1.push_back(w); }
    };
    auto planarUV = [&](size_t start) {     // palm half of the texture atlas
        for (size_t i = start; i < mb.vertices.size(); i++) {
            Vertex& v = mb.vertices[i];
            v.uv = Vec2(0.5f + 0.5f * (v.pos.x / 0.08f + 0.5f), v.pos.y / 0.06f + (v.pos.z * sz) * 3.0f);
        }
    };

    // ---- palm body (bone palm): flat-ish squircle loft; back plate, knuckle ridges, grip panel, thenar, cuff, strap
    {
        size_t s0 = mb.vertices.size();
        std::vector<Ring> R;
        const float y[5] = {0.000f, 0.020f, 0.050f, 0.076f, 0.100f}, a[5] = {.025f,.031f,.036f,.038f,.0355f}, b[5] = {.0155f,.018f,.019f,.0175f,.014f};
        for (int i = 0; i < 5; i++) { Ring r; r.c = Vec3(0.002f, y[i], 0); r.u = Vec3(1, 0, 0); r.v = Vec3(0, 0, 1); r.a = a[i]; r.b = b[i]; r.n = 2.7f; R.push_back(r); }
        loftRings(mb, R, 20, knit, 0.055f, false, true);
        for (size_t i = s0; i < mb.vertices.size(); i++) {      // palmar side = leather colour, blended to knit on the flanks
            Vertex& v = mb.vertices[i];
            float pz = clampf(v.pos.z * sz / 0.016f, 0.0f, 1.0f);
            v.color = knit * (1.0f - pz) + palmCol * pz;
        }
        planarUV(s0); mark(s0, B_PALM);
    }
    {   // back-of-hand protective plate + knuckle ridges (coyote TPR)
        size_t s0 = mb.vertices.size();
        // Four separate flexible knuckle protectors follow the corresponding
        // metacarpals, instead of one broad plastic-looking back plate.
        for(int d=0;d<4;d++) {
            s0=mb.vertices.size();
            pillow(mb,T(DIGITS[d].base.x,.079f,-sz*.018f),Vec3(.0155f,.029f,.0032f),guard,.002f,3.2f,12);
            planarUV(s0);mark(s0,B_PALM,B_INDEX+d*3,.20f);
        }
        for (int d = 0; d < 4; d++) {
            s0 = mb.vertices.size();
            ellipsoid(mb, Vec3(DIGITS[d].base.x, DIGITS[d].base.y - 0.002f, -sz * 0.0148f), Vec3(DIGITS[d].rad * .88f, .0065f, .0032f), guard * .85f, 12, 6);
            mark(s0, B_PALM, B_INDEX + d * 3, 0.45f);
        }
    }
    {   // grip panel on the palm + thenar pad
        size_t s0 = mb.vertices.size();
        pillow(mb,T(-.005f,.052f,sz*.0195f),Vec3(.043f,.043f,.0028f),palmCol*.80f,.002f,3.2f,16);
        planarUV(s0); mark(s0, B_PALM);
        s0 = mb.vertices.size();
        ellipsoid(mb,T(.024f,.034f,sz*.012f),Vec3(.017f,.028f,.008f),palmCol*1.06f,16,10);
        planarUV(s0); mark(s0, B_PALM);
    }
    {   // cuff (gauntlet) that overlaps the sleeve end, binding edge, velcro strap + tab
        size_t s0 = mb.vertices.size();
        struct CR { float y, a, b, sh; };
        const CR cr[]={{0,.026f,.019f,1},{-.01f,.030f,.023f,1},{-.033f,.032f,.025f,1},{-.043f,.032f,.025f,.7f},{-.049f,.031f,.024f,.7f}};
        std::vector<Ring> R;
        for (const CR& c : cr) { Ring r; r.c = Vec3(0.002f, c.y, 0); r.u = Vec3(1, 0, 0); r.v = Vec3(0, 0, 1); r.a = c.a; r.b = c.b; r.n = 2.5f; r.shade = c.sh; R.push_back(r); }
        loftRings(mb,R,20,knit*.8f,.055f,false,false);
        planarUV(s0); mark(s0, B_PALM);
        s0 = mb.vertices.size();
        std::vector<Ring> Q;
        for(float yy:{-.017f,-.029f}){Ring r;r.c={.002f,yy,0};r.u={1,0,0};r.v={0,0,1};r.a=.0325f;r.b=.0255f;r.n=2.5f;Q.push_back(r);}
        loftRings(mb, Q, 12, dark, 0.055f, false, false);
        planarUV(s0); mark(s0, B_PALM);
        s0 = mb.vertices.size();
        pillow(mb,T(.008f,-.024f,-sz*.026f),Vec3(.028f,.014f,.002f),tab,.0015f,4.f,12);
        mark(s0, B_PALM);
    }

    // ---- digits: one continuous loft per digit, rings concentrated around the joints, 2-bone smooth skin blend
    const float ZONE = 0.0065f;
    auto digitLoft = [&](int bone0, const float* len, float rad, const Mat4& rest, float ca, float cb, float tipR) {
        const float J1 = len[0], J2 = len[0] + len[1], L = J2 + len[2];
        struct RR { float y, r; };
        std::vector<RR> rr;
        rr.push_back({-0.005f, 1.00f});
        rr.push_back({len[0] * 0.45f, 0.96f});
        rr.push_back({J1 - ZONE, 1.00f}); rr.push_back({J1, 1.07f}); rr.push_back({J1 + ZONE, 1.00f});   // knuckle ridge at the joints
        rr.push_back({J1 + len[1] * 0.5f, 0.93f});
        rr.push_back({J2 - ZONE, 0.95f}); rr.push_back({J2, 1.01f}); rr.push_back({J2 + ZONE, 0.93f});
        rr.push_back({J2 + len[2] * 0.5f, 0.90f});
        const int nTip = 3;
        const float rTip = rad * 0.80f * tipR;                       // fingertip radius (after taper)
        for (int t = 1; t <= nTip; t++) {                           // rounded fingertip: quarter ellipse
            float ang = (float)t / nTip * 1.5708f;
            rr.push_back({L - rTip + rTip * std::sin(ang), 0.80f * tipR * (t == nTip ? 0.0f : std::cos(ang))});
        }
        std::vector<Ring> R;
        for (size_t i = 0; i < rr.size(); i++) {
            Ring r; r.c = Vec3(0, rr[i].y, 0); r.u = Vec3(1, 0, 0); r.v = Vec3(0, 0, 1);
            float taper = 1.0f - 0.20f * clampf(rr[i].y / L, 0.0f, 1.0f);
            r.a = rad * ca * rr[i].r * taper; r.b = rad * cb * rr[i].r * taper; r.n = 2.5f;
            R.push_back(r);
        }
        const int segs = 14;
        size_t s0 = mb.vertices.size();
        loftRings(mb, R, segs, knit, 0.02f, false, false);
        const int Wd = mp::dseg(segs) + 1, nseg = Wd - 1;
        for (size_t i = s0; i < mb.vertices.size(); i++) {
            int k = (int)((i - s0) / Wd), j = (int)((i - s0) % Wd);
            Vertex& v = mb.vertices[i];
            float y = rr[k].y;
            float w1 = sstep(J1 - ZONE, J1 + ZONE, y), w2 = sstep(J2 - ZONE, J2 + ZONE, y);
            if (y < J1 + ZONE) { S.b0.push_back((uint8_t)bone0); S.b1.push_back((uint8_t)(bone0 + 1)); S.w1.push_back(w1); }
            else { S.b0.push_back((uint8_t)(bone0 + 1)); S.b1.push_back((uint8_t)(bone0 + 2)); S.w1.push_back(w2); }
            float wpalm = 0.55f * (1.0f - sstep(-0.005f, len[0] * 0.45f, y));
            if (wpalm > 0.001f) { S.b0.back() = (uint8_t)B_PALM; S.b1.back() = (uint8_t)bone0; S.w1.back() = 1.0f - wpalm; }   // digit base follows the palm partly
            // colour: palmar half = leather pad, dorsal = knit, darker flanks = seam, lighter worn tip pad, slight per-vertex variation
            float th = 6.2832f * (float)j / nseg;
            float zc = std::sin(th) * sz;
            float pal = sstep(0.15f, 0.55f, zc);
            Vec3 col = knit * (1.0f - pal) + palmCol * pal;
            col = col * (1.0f - 0.45f * (1.0f - sstep(0.0f, 0.30f, std::fabs(zc))));
            if (y > L - 0.012f && pal > 0.0f) col = col * (1.0f + 0.35f * pal);
            v.color = col * (0.94f + 0.12f * hash1(k * 7 + j, bone0));
            v.uv = Vec2(0.5f * (float)j / nseg, y / 0.03f);
            v.pos = rest.transformPoint(v.pos); v.normal = rest.transformDir(v.normal);
        }
    };
    for (int d = 0; d < 4; d++) digitLoft(B_INDEX + d * 3, DIGITS[d].len, DIGITS[d].rad, Brest[B_INDEX + d * 3], 1.0f, 0.93f, 1.0f);
    digitLoft(B_THUMB, THUMB_LEN, 0.0115f, Brest[B_THUMB], 1.05f, 1.0f, 1.0f);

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
        float r=t<.04f?lerpf(.031f,.038f,t/.04f):t<.19f?lerpf(.038f,.057f,(t-.04f)/.15f):t<.30f?lerpf(.057f,.047f,(t-.19f)/.11f):lerpf(.047f,.073f,(t-.30f)/.32f);
        float fold=1+.035f*std::sin(t*175)*std::sin(t*39);
        Ring v;v.c={0,-t,0};v.u={1,0,0};v.v={0,0,1};v.a=r*fold;v.b=r*.86f*fold;v.n=2.15f;v.shade=t<.025f?.48f:.9f;
        rings.push_back(v);
    }
    loftRings(mb,rings,24,{.51f,.55f,.46f},.30f,false,false);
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

void ViewHands::destroy() {
    for (int s = 0; s < 2; s++) { g_side[s].mesh.destroy(); g_side[s].rest.clear(); g_side[s].out.clear(); g_side[s].b0.clear(); g_side[s].b1.clear(); g_side[s].w1.clear(); }
    for(auto& a:g_arm) { a.mesh.destroy();a.rest.clear();a.out.clear(); }
    built = false;
    if(g_gloveTex){glDeleteTextures(1,&g_gloveTex);g_gloveTex=0;}
    if(g_gloveNormal){glDeleteTextures(1,&g_gloveNormal);g_gloveNormal=0;}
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
GLuint viewHandGloveTex() { if (!g_gloveTex) g_gloveTex = makeGloveTex(); return g_gloveTex; }

GLuint viewHandGloveNormal() {
    if(g_gloveNormal)return g_gloveNormal;
    const int W=512,H=512;std::vector<unsigned char> px(W*H*4);
    for(int y=0;y<H;y++)for(int x=0;x<W;x++) {
        float dx=gloveHeight(x+1,y,W,H)-gloveHeight(x-1,y,W,H);
        float dy=gloveHeight(x,y+1,W,H)-gloveHeight(x,y-1,W,H);
        Vec3 n=normalize(Vec3(-dx*2.2f,-dy*2.2f,1));int at=(y*W+x)*4;
        px[at]=(unsigned char)((n.x*.5f+.5f)*255);px[at+1]=(unsigned char)((n.y*.5f+.5f)*255);px[at+2]=(unsigned char)((n.z*.5f+.5f)*255);px[at+3]=245;
    }
    g_gloveNormal=createTextureRGBA(W,H,px.data(),true,true);return g_gloveNormal;
}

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
    pole=normalize(pole);float along=(r.upper*r.upper-r.forearm*r.forearm+dist*dist)/(2*dist);
    r.elbow=r.shoulder+axis*along+pole*std::sqrt(std::max(0.f,r.upper*r.upper-along*along));return r;
}
static void skinSleeve(int side,const Mat4& hand,const std::vector<Vertex>& rest,std::vector<Vertex>& out) {
    auto r=solveViewArm(side,hand);float scale=1.f;
    Vec3 fy=normalize(r.wrist-r.elbow),uy=normalize(r.elbow-r.shoulder);
    Vec3 ref=normalize(hand.transformDir({0,0,1}));
    auto frame=[&](Vec3 y,Vec3 origin,Vec3 reference) {
        Vec3 z=reference-y*dot(reference,y);if(length2(z)<.001f)z=cross(y,Vec3(1,0,0));if(length2(z)<.001f)z=cross(y,Vec3(0,0,1));z=normalize(z);
        Vec3 x=normalize(cross(y,z));z=normalize(cross(x,y));
        Mat4 m;Vec3 v[3]={x*scale,y*scale,z*scale};
        for(int j=0;j<3;j++){m.m[j*4]=v[j].x;m.m[j*4+1]=v[j].y;m.m[j*4+2]=v[j].z;}
        m.m[12]=origin.x;m.m[13]=origin.y;m.m[14]=origin.z;return m;
    };
    Mat4 fore=frame(fy,r.wrist,ref),upper=frame(uy,r.elbow+uy*r.forearm,{0,0,1});
    for(size_t i=0;i<rest.size();i++) {
        const Vertex& v=rest[i];float t=-v.pos.y;
        float elbow=smoothstepf(.265f,.355f,t),wrist=1-smoothstepf(.008f,.075f,t);
        Vec3 pos=lerp(fore.transformPoint(v.pos),upper.transformPoint(v.pos),elbow);
        Vec3 normal=lerp(fore.transformDir(v.normal),upper.transformDir(v.normal),elbow);
        out[i].pos=lerp(pos,hand.transformPoint(v.pos),wrist);
        out[i].normal=normalize(lerp(normal,hand.transformDir(v.normal),wrist));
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
