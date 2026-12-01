#include "christmas_models.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <string>

namespace {
enum Part { COOKIE_BODY,COOKIE_HEAD,COOKIE_ARM,COOKIE_LEG,COOKIE_ICING,COOKIE_FACE,COOKIE_SMILE,COOKIE_MOUTH,
    SANTA_COAT,SANTA_FACE,SANTA_BEARD,SANTA_HAT,SANTA_FUR,SANTA_ARMS,SANTA_GLOVES,SANTA_CUFF,SANTA_BOOTS,SANTA_BELT,
    SLEIGH_WOOD,SLEIGH_GOLD,SLEIGH_SEAT,SLEIGH_REINS,DEER_BODY,DEER_HEAD,DEER_HORN,DEER_UPPER,DEER_LOWER,DEER_HOOF,DEER_HARNESS,SNOWBALL,
    SANTA_LEG,BLASTER_BODY,BLASTER_MAG,BLASTER_ACTION,REPEATER_BODY,REPEATER_MAG,REPEATER_ACTION,MALLOW_BODY,MALLOW_MAG,MALLOW_ACTION,DOG_BODY,DOG_HEAD,DOG_LEG,DOG_LOWER,DOG_PAW,DOG_HARNESS,DOG_TAIL,PART_COUNT };
std::array<Mesh,PART_COUNT> parts;
std::array<MeshBuilder,PART_COUNT> source;
bool authored=false,uploaded=false,textureAttempted=false;
Texture atlas;
const Vec3 white(.98f,.96f,.87f),dark(.055f,.024f,.015f),gold(.92f,.61f,.16f);

void triangle(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,Vec3 normal,Vec3 color,Vec2 uv0={},Vec2 uv1={},Vec2 uv2={}){
    if(dot(cross(c-a,d-a),normal)<0)std::swap(c,d),std::swap(uv1,uv2);
    const uint32_t n=(uint32_t)b.vertices.size();
    b.vertices.push_back({a,normal,uv0,color});b.vertices.push_back({c,normal,uv1,color});b.vertices.push_back({d,normal,uv2,color});
    b.indices.insert(b.indices.end(),{n,n+1,n+2});
}
// A closed convex silhouette extruded through six bevel rings. Unlike spheres
// or intersecting cylinders, this keeps a baked cookie's flat face/thick edge.
void biscuit(MeshBuilder& b,const std::vector<Vec2>& outline,float depth,Vec3 color){
    const int count=(int)outline.size();
    const float z[6]={-depth*.5f,-depth*.46f,-depth*.28f,depth*.28f,depth*.46f,depth*.5f};
    const float scale[6]={.88f,.97f,1,1,.97f,.88f};
    for(int r=0;r<5;r++)for(int i=0;i<count;i++){
        const Vec2 a=outline[i],c=outline[(i+1)%count];
        Vec3 p(a.x*scale[r],a.y*scale[r],z[r]),q(c.x*scale[r],c.y*scale[r],z[r]);
        Vec3 t(c.x*scale[r+1],c.y*scale[r+1],z[r+1]),s(a.x*scale[r+1],a.y*scale[r+1],z[r+1]);
        Vec3 n=normalize(Vec3(a.x+c.x,a.y+c.y,r<2?-.6f:r>2?.6f:0));
        b.addQuad(p,q,t,s,n,{i/float(count),r/5.f},{(i+1)/float(count),r/5.f},{(i+1)/float(count),(r+1)/5.f},{i/float(count),(r+1)/5.f},color*(r==2?.70f:.9f));
    }
    for(int side:{0,5})for(int i=0;i<count;i++){
        Vec3 a(outline[i].x*.88f,outline[i].y*.88f,z[side]);Vec3 c(outline[(i+1)%count].x*.88f,outline[(i+1)%count].y*.88f,z[side]);
        triangle(b,{0,0,z[side]},a,c,{0,0,side?1.f:-1.f},color,{.5f,.5f},{a.x+.5f,a.y+.5f},{c.x+.5f,c.y+.5f});
    }
}
std::vector<Vec2> oval(float rx,float ry,int count=40){std::vector<Vec2> r;for(int i=0;i<count;i++){float t=2*PI*i/count;const float crumb=1+.012f*std::sin(t*13)+.005f*std::cos(t*19);r.push_back({std::cos(t)*rx*crumb,std::sin(t)*ry*crumb});}return r;}
void tube(MeshBuilder& b,const std::vector<Vec3>& path,float radius,Vec3 color,int sides=8){
    if(path.size()<2)return;std::vector<Vertex> grid;
    for(size_t i=0;i<path.size();i++){
        const Vec3 tangent=normalize(path[std::min(i+1,path.size()-1)]-path[i?i-1:0]);
        const Vec3 right=normalize(cross(tangent,std::fabs(tangent.y)<.9f?Vec3(0,1,0):Vec3(1,0,0))),up=normalize(cross(right,tangent));
        for(int j=0;j<=sides;j++){float a=2*PI*j/sides;Vec3 n=right*std::cos(a)+up*std::sin(a);grid.push_back({path[i]+n*radius,n,{j/float(sides),i/float(path.size()-1)},color});}
    }b.addGrid(grid,(int)path.size(),sides+1);
}
struct Ring {float y,rx,rz,cx=0,cz=0;};
void loft(MeshBuilder& b,const std::vector<Ring>& rings,Vec3 color,int sides=32,float wrinkle=0){
    std::vector<Vertex> grid;
    for(size_t i=0;i<rings.size();i++)for(int j=0;j<=sides;j++){
        float a=2*PI*j/sides;const auto r=rings[i];const auto before=rings[i?i-1:0],after=rings[std::min(i+1,rings.size()-1)];
        float fold=1+wrinkle*std::sin(a*11+r.y*7);Vec3 p(r.cx+r.rx*std::cos(a)*fold,r.y,r.cz+r.rz*std::sin(a)*fold);
        Vec3 around(-r.rx*std::sin(a),0,r.rz*std::cos(a));
        Vec3 vertical(after.cx-before.cx+(after.rx-before.rx)*std::cos(a),std::max(.001f,after.y-before.y),after.cz-before.cz+(after.rz-before.rz)*std::sin(a));
        Vec3 n=normalize(cross(vertical,around));grid.push_back({p,n,{j/float(sides),i/float(rings.size()-1)},color*(.95f+.05f*std::cos(a*3))});
    }b.addGrid(grid,(int)rings.size(),sides+1);
    for(size_t k:{size_t(0),rings.size()-1}){const Ring r=rings[k];for(int j=0;j<sides;j++){float a=2*PI*j/sides,c=2*PI*(j+1)/sides;triangle(b,{r.cx,r.y,r.cz},{r.cx+r.rx*std::cos(a),r.y,r.cz+r.rz*std::sin(a)},{r.cx+r.rx*std::cos(c),r.y,r.cz+r.rz*std::sin(c)},{0,k?1.f:-1.f,0},color);}}
}
void transformed(MeshBuilder& dst,const MeshBuilder& src,const Mat4& m){uint32_t off=(uint32_t)dst.vertices.size();for(auto v:src.vertices){v.pos=m.transformPoint(v.pos);v.normal=normalize(m.transformDir(v.normal));dst.vertices.push_back(v);}for(auto i:src.indices)dst.indices.push_back(off+i);}
Mat4 alongY(const Vec3& from,const Vec3& to){
    const Vec3 up=normalize(to-from),right=normalize(cross(up,std::fabs(up.z)<.9f?Vec3(0,0,1):Vec3(1,0,0))),front=cross(right,up);
    Mat4 m;for(int i=0;i<3;i++){m.m[i]=(&right.x)[i];m.m[4+i]=(&up.x)[i];m.m[8+i]=(&front.x)[i];m.m[12+i]=(&from.x)[i];}return m;
}
void uvTile(MeshBuilder& b,int tile){for(auto& v:b.vertices){float x=v.uv.x-std::floor(v.uv.x),y=v.uv.y-std::floor(v.uv.y);v.uv={(tile%2)*.5f+.025f+x*.45f,(tile/2)*.5f+.025f+y*.45f};}}
void author(){
    if(authored)return;authored=true;
    biscuit(source[COOKIE_BODY],{{-.23f,-.36f},{.23f,-.36f},{.30f,-.20f},{.25f,.26f},{.17f,.36f},{-.17f,.36f},{-.25f,.26f},{-.30f,-.20f}},.27f,Vec3(1));
    biscuit(source[COOKIE_HEAD],oval(.275f,.285f),.27f,Vec3(1));
    biscuit(source[COOKIE_ARM],oval(.125f,.29f),.23f,Vec3(.96f));biscuit(source[COOKIE_LEG],oval(.155f,.32f),.25f,Vec3(.94f));
    for(int side:{-1,1}){std::vector<Vec3> icing;for(int i=0;i<22;i++){float t=-.7f+1.4f*i/21;icing.push_back({side*(.22f+.025f*std::cos(t*3)),t*.35f,-.145f});}tube(source[COOKIE_ICING],icing,.013f,white,7);}
    source[COOKIE_ICING].addSphere({0,.18f,-.155f},{.047f,.047f,.026f},{.65f,.025f,.035f},14,8);
    source[COOKIE_ICING].addSphere({0,0,-.155f},{.047f,.047f,.026f},{.06f,.38f,.15f},14,8);
    source[COOKIE_ICING].addSphere({0,-.18f,-.155f},{.047f,.047f,.026f},{.75f,.47f,.06f},14,8);
    for(int side:{-1,1}){
        source[COOKIE_FACE].addSphere({side*.09f,.055f,-.145f},{.047f,.064f,.019f},white,16,10);
        source[COOKIE_FACE].addSphere({side*.09f,.05f,-.164f},{.020f,.031f,.009f},dark,12,8);
        source[COOKIE_FACE].addSphere({side*.082f,.067f,-.173f},Vec3(.006f),Vec3(1),8,6);
        tube(source[COOKIE_FACE],{{side*.045f,.15f,-.143f},{side*.11f,.175f,-.138f},{side*.16f,.15f,-.135f}},.016f,white);
    }
    std::vector<Vec3> smile;for(int i=0;i<20;i++){float a=PI*.13f+PI*.74f*i/19;smile.push_back({std::cos(a)*.12f,-.025f-std::sin(a)*.09f,-.145f});}tube(source[COOKIE_SMILE],smile,.018f,white);
    source[COOKIE_MOUTH].addSphere({0,-.075f,-.146f},{.055f,.07f,.014f},dark,16,10);
    // Thick tailored coat: controlled torso cross-sections, cloth folds and
    // a shaped neck/shoulder silhouette, rather than overlapping body spheres.
    loft(source[SANTA_COAT],{{.45f,.30f,.25f},{.55f,.43f,.33f},{.85f,.47f,.37f},{1.10f,.43f,.34f},{1.32f,.34f,.27f},{1.43f,.27f,.20f},{1.49f,.14f,.13f}},Vec3(1),40,.027f);
    loft(source[SANTA_FACE],{{1.43f,.12f,.11f,0,-.01f},{1.51f,.17f,.15f,0,-.025f},{1.65f,.19f,.17f,0,-.03f},{1.78f,.17f,.155f},{1.87f,.12f,.12f},{1.91f,.015f,.02f}},{.74f,.44f,.31f},36);
    source[SANTA_FACE].addSphere({0,1.64f,-.215f},{.066f,.06f,.09f},{.77f,.36f,.25f},20,12);
    for(int side:{-1,1}){
        source[SANTA_FACE].addSphere({side*.092f,1.725f,-.164f},{.046f,.024f,.013f},{.94f,.77f,.30f},16,8);
        source[SANTA_FACE].addSphere({side*.092f,1.725f,-.176f},{.012f,.021f,.008f},dark,12,8);
        tube(source[SANTA_BEARD],{{side*.035f,1.775f,-.165f},{side*.10f,1.80f,-.16f},{side*.16f,1.76f,-.13f}},.029f,white);
        tube(source[SANTA_BEARD],{{0,1.59f,-.23f},{side*.09f,1.59f,-.225f},{side*.17f,1.55f,-.18f}},.047f,white);
    }
    loft(source[SANTA_BEARD],{{1.14f,.015f,.025f,0,-.21f},{1.25f,.095f,.065f,0,-.245f},{1.40f,.18f,.075f,0,-.21f},{1.51f,.20f,.075f,0,-.15f}},white,40,.13f);
    loft(source[SANTA_HAT],{{1.84f,.20f,.17f},{1.99f,.18f,.15f,.01f},{2.13f,.13f,.12f,.06f},{2.20f,.08f,.08f,.16f},{2.17f,.025f,.035f,.25f}},Vec3(1),32,.025f);
    source[SANTA_FUR].addSphere({.27f,2.145f,0},Vec3(.085f),white,18,12);
    for(float y:{.51f,1.88f}){std::vector<Vec3> rim;for(int i=0;i<=48;i++){float a=i*2*PI/48;rim.push_back({(y<1?.36f:.20f)*std::cos(a),y+(y<1?.008f:.004f)*std::cos(a*15),(y<1?.29f:.17f)*std::sin(a)});}tube(source[SANTA_FUR],rim,y<1?.06f:.043f,white,8);}
    tube(source[SANTA_FUR],{{0,.55f,-.335f},{0,.85f,-.38f},{0,1.12f,-.345f},{0,1.36f,-.245f}},.045f,white,8);
    loft(source[SANTA_ARMS],{{0,.14f,.14f},{.14f,.15f,.145f},{.33f,.12f,.11f},{.52f,.09f,.09f},{.57f,.08f,.08f}},Vec3(1),24,.035f);
    loft(source[SANTA_GLOVES],{{-.07f,.070f,.055f},{.02f,.087f,.068f},{.11f,.075f,.058f},{.16f,.025f,.025f}},Vec3(.55f),24,.02f);
    MeshBuilder thumb;loft(thumb,{{0,.037f,.035f},{.08f,.035f,.034f},{.13f,.016f,.02f}},Vec3(.50f),16);
    transformed(source[SANTA_GLOVES],thumb,Mat4::translation({.065f,-.01f,.01f})*Mat4::rotationZ(-.65f));
    loft(source[SANTA_CUFF],{{-.045f,.09f,.085f},{-.025f,.11f,.105f},{.025f,.11f,.105f},{.045f,.09f,.085f}},white,24,.06f);
    loft(source[SANTA_BOOTS],{{-.05f,.16f,.27f,0,-.1f},{.04f,.17f,.30f,0,-.12f},{.13f,.13f,.23f,0,-.05f},{.43f,.12f,.12f},{.49f,.12f,.12f}},Vec3(.7f),24);
    loft(source[SANTA_BELT],{{.79f,.475f,.38f},{.89f,.47f,.375f}},Vec3(.12f,.075f,.04f),40);
    for(int side:{-1,1})source[SANTA_BELT].addRoundedBox({side*.09f,.84f,-.392f},{.028f,.15f,.023f},.008f,gold,2);
    for(float y:{.775f,.905f})source[SANTA_BELT].addRoundedBox({0,y,-.392f},{.20f,.025f,.023f},.008f,gold,2);
    // Swept sleigh panels, curved runners and scrolls, all actual geometry.
    source[SLEIGH_WOOD].addRoundedBox({0,-.38f,.22f},{2.15f,.23f,3.3f},.10f,{.27f,.025f,.018f},4);
    for(int side:{-1,1}){
        std::vector<Vec3> runner,trim;
        for(int i=0;i<=32;i++){float t=i/32.f,z=-2.35f+t*4.45f;float y=-.88f+.65f*std::pow(std::max(0.f,(-z-1.5f)/.85f),2)+.18f*std::pow(std::max(0.f,(z-1.65f)/.45f),2);runner.push_back({side*.94f,y,z});trim.push_back({side*1.10f,.10f+.45f*std::pow(std::fabs(z)/2.35f,2),z*.8f});}
        tube(source[SLEIGH_GOLD],runner,.055f,gold,10);tube(source[SLEIGH_GOLD],trim,.045f,gold,10);
        for(float z:{-.9f,.9f})tube(source[SLEIGH_GOLD],{{side*.94f,-.80f,z},{side*.88f,-.30f,z}},.04f,gold);
        MeshBuilder panel;loft(panel,{{0,.055f,1.65f},{.17f,.055f,1.72f},{.40f,.045f,1.62f},{.55f,.03f,1.45f}},{.33f,.025f,.018f},36);transformed(source[SLEIGH_WOOD],panel,Mat4::translation({side*1.08f,-.28f,.12f}));
    }
    source[SLEIGH_SEAT].addRoundedBox({0,.24f,.9f},{1.42f,.26f,.82f},.12f,{.18f,.025f,.018f},5);
    source[SLEIGH_SEAT].addRoundedBox({0,.67f,1.30f},{1.5f,1.0f,.22f},.15f,{.24f,.035f,.025f},5);
    for(int i=0;i<7;i++){float x=(i%3-1)*.49f,z=1.47f+(i/3)*.27f;source[SLEIGH_WOOD].addRoundedBox({x,.2f+(i/3)*.19f,z},{.40f,.36f,.35f},.025f,i%2?Vec3(.055f,.28f,.16f):Vec3(.55f,.07f,.04f),2);source[SLEIGH_GOLD].addBox({x,.39f+(i/3)*.19f,z},{.06f,.014f,.37f},gold);}
    for(int side:{-1,1}){
        std::vector<Vec3> rein;
        for(int segment=0;segment<2;segment++)for(int i=0;i<=24;i++){
            if(segment&&i==0)continue;const float t=i/24.f;
            const Vec3 a=segment?Vec3(side*1.22f,1.20f,-4.85f):Vec3(side*.76f,.70f,-.72f),b=segment?Vec3(side*1.22f,1.20f,-7.90f):Vec3(side*1.22f,1.20f,-4.85f);
            Vec3 p=lerp(a,b,t);p.y-=std::sin(t*PI)*(segment?.16f:.28f);rein.push_back(p);
        }
        tube(source[SLEIGH_REINS],rein,.026f,{.15f,.065f,.027f},8);
    }
    // Reindeer: continuous chest/barrel and sculpted tapering muzzle, articulated
    // hocks, bifurcating antlers and harnesses. No humanoid mesh reuse.
    MeshBuilder barrel;loft(barrel,{{-.95f,.02f,.02f},{-.78f,.25f,.29f},{-.40f,.39f,.42f},{.12f,.42f,.44f},{.62f,.30f,.34f},{.85f,.08f,.12f}}, {.37f,.22f,.11f},32,.025f);
    transformed(source[DEER_BODY],barrel,Mat4::translation({0,1.05f,0})*Mat4::rotationX(PI*.5f));
    loft(source[DEER_BODY],{{1.02f,.25f,.28f,0,-.62f},{1.28f,.23f,.25f,0,-.72f},{1.58f,.18f,.20f,0,-.84f},{1.8f,.15f,.18f,0,-.95f}},{.40f,.25f,.13f},28);
    loft(source[DEER_HEAD],{{1.66f,.09f,.17f,0,-1.18f},{1.75f,.145f,.30f,0,-1.12f},{1.89f,.17f,.29f,0,-1.06f},{2.03f,.14f,.18f,0,-.94f},{2.08f,.06f,.08f,0,-.93f}},{.40f,.25f,.14f},30);
    source[DEER_HEAD].addSphere({0,1.78f,-1.42f},{.12f,.085f,.07f},dark,16,10);
    for(int side:{-1,1}){
        MeshBuilder ear;biscuit(ear,{{0,-.13f},{.075f,0},{0,.24f},{-.075f,0}},.06f,{.46f,.29f,.18f});transformed(source[DEER_HEAD],ear,Mat4::translation({side*.22f,2.06f,-.92f})*Mat4::rotationZ(side*-.65f));
        source[DEER_HEAD].addSphere({side*.154f,1.93f,-1.12f},{.018f,.031f,.033f},dark,12,8);
        const std::vector<Vec3> stem={{side*.11f,2.05f,-.9f},{side*.20f,2.32f,-.85f},{side*.38f,2.60f,-.72f},{side*.55f,2.78f,-.82f}};tube(source[DEER_HORN],stem,.035f,{.69f,.54f,.33f});
        for(int k=0;k<3;k++)tube(source[DEER_HORN],{{side*(.17f+k*.12f),2.28f+k*.16f,-.84f+k*.05f},{side*(.30f+k*.13f),2.44f+k*.18f,-1.05f},{side*(.35f+k*.14f),2.58f+k*.17f,-1.1f}},.022f,{.75f,.60f,.40f});
    }
    loft(source[DEER_UPPER],{{-.46f,.06f,.065f},{-.24f,.12f,.13f},{0,.10f,.12f}}, {.32f,.18f,.08f},18);
    loft(source[DEER_LOWER],{{-.43f,.045f,.055f},{-.22f,.042f,.05f},{0,.055f,.065f}}, {.28f,.15f,.07f},16);
    source[DEER_HOOF].addRoundedBox({0,-.035f,-.025f},{.13f,.12f,.20f},.035f,dark,3);
    for(float z:{-.55f,.48f}){std::vector<Vec3> strap;for(int i=0;i<=32;i++){float a=2*PI*i/32;strap.push_back({.41f*std::cos(a),1.05f+.43f*std::sin(a),z});}tube(source[DEER_HARNESS],strap,.037f,{.43f,.035f,.025f},8);}
    source[DEER_HARNESS].addSphere({0,.63f,-.64f},Vec3(.08f),gold,16,10);
    source[SNOWBALL].addSphere({},Vec3(.17f),{.86f,.94f,1},24,16);
    for(auto& v:source[SNOWBALL].vertices){float n=1+.025f*std::sin(v.pos.x*83)*std::cos(v.pos.z*67+v.pos.y*31);v.pos=v.pos*n;}
    loft(source[SANTA_LEG],{{-.42f,.11f,.12f},{-.22f,.12f,.13f},{0,.14f,.15f}}, {.35f,.025f,.035f},24,.016f);
    // Three original readable silhouettes: a short iced biscuit pistol, a
    // striped long-barrel repeater and a drum-fed confectionery launcher.
    // Body, feed and action are separate cached meshes for real reload motion.
    for(int gun=0;gun<3;++gun){
        const int body=BLASTER_BODY+gun*3,mag=body+1,action=body+2;
        const float barrel=gun==0?.42f:gun==1?.72f:.57f;
        const Vec3 finish=gun==0?Vec3(.60f,.29f,.09f):gun==1?Vec3(.80f,.035f,.055f):Vec3(.20f,.39f,.40f);
        source[body].addRoundedBox({0,0,-.12f},{gun==2?.25f:.17f,.19f,barrel},.035f,finish,4);
        source[body].addRoundedBox({0,-.17f,.08f},{.13f,.28f,.15f},.023f,{.30f,.12f,.045f},3);
        source[body].addRoundedBox({0,-.10f,-.10f},{.16f,.025f,.24f},.008f,gold,2);
        tube(source[body],{{-.07f,-.1f,.0f},{-.07f,-.24f,-.04f},{-.07f,-.23f,-.18f},{-.07f,-.1f,-.20f}},.015f,gold,8);
        tube(source[body],{{0,.02f,-barrel*.5f},{0,.02f,-barrel*.5f-.17f}},gun==2?.095f:.038f,{.10f,.07f,.05f},20);
        source[body].addRoundedBox({0,.12f,-.10f},{.13f,.018f,barrel*.82f},.007f,white,2);
        for(float end:{.07f,-barrel*.5f})source[body].addRoundedBox({0,.16f,end},{.035f,.07f,.035f},.008f,gold,2);
        if(gun==1){
            source[body].addRoundedBox({0,-.02f,.33f},{.13f,.22f,.40f},.035f,white,4);
            for(int i=0;i<8;++i){float z=-.46f+i*.084f;source[body].addRoundedBox({0,.015f,z},{.185f,.205f,.032f},.009f,i%2?white:Vec3(.65f,.015f,.025f),2);}
        }
        if(gun==2){
            MeshBuilder drum;loft(drum,{{-.16f,.15f,.15f},{-.14f,.18f,.18f},{.14f,.18f,.18f},{.16f,.15f,.15f}},white,32);
            transformed(source[mag],drum,Mat4::translation({0,-.13f,-.17f})*Mat4::rotationZ(PI*.5f));
            for(int i=0;i<6;++i){float a=i*PI/3;source[mag].addSphere({.165f,-.13f+std::cos(a)*.105f,-.17f+std::sin(a)*.105f},{.018f,.04f,.04f},i%2?gold:Vec3(.85f,.32f,.42f),12,8);}
        }else source[mag].addRoundedBox({0,-.30f,-.04f},{.115f,gun==1?.37f:.23f,.15f},.022f,gun==1?white:Vec3(.35f,.16f,.05f),3);
        source[action].addRoundedBox({.09f,.06f,-.04f},{.04f,.045f,.16f},.009f,gold,3);
        // Icing edging and tiny raised rivets remain geometry from every angle.
        for(int side:{-1,1}){
            tube(source[body],{{side*.091f,.07f,.04f},{side*.091f,.07f,-barrel*.42f}},.009f,white,8);
            for(int i=0;i<3;++i)source[body].addSphere({side*(gun==2?.13f:.091f),-.02f,-.05f-i*.085f},{.009f,.018f,.018f},gold,10,7);
        }
    }
    // A compact working dog with a tapered chest, muzzle, pointed ears,
    // articulated legs and a red tracking harness. Cached with the other rigs.
    const Vec3 fur(.28f,.17f,.085f),saddle(.075f,.052f,.036f);
    loft(source[DOG_BODY],{{.40f,.12f,.37f},{.50f,.22f,.52f},{.72f,.24f,.53f},{.90f,.17f,.43f},{.96f,.07f,.28f}},fur,24,.025f);
    loft(source[DOG_BODY],{{.72f,.16f,.19f,0,-.38f},{.97f,.18f,.20f,0,-.44f},{1.16f,.13f,.13f,0,-.48f}},saddle,20);
    source[DOG_HARNESS].addRoundedBox({0,.82f,-.18f},{.49f,.16f,.40f},.04f,{.65f,.65f,.65f},3);
    for(int side:{-1,1}){
        tube(source[DOG_HARNESS],{{side*.19f,.84f,-.40f},{side*.25f,.63f,-.38f},{side*.16f,.46f,-.35f}},.026f,{.35f,.36f,.32f},10);
        source[DOG_HARNESS].addRoundedBox({side*.253f,.72f,-.26f},{.025f,.07f,.09f},.008f,{.70f,.72f,.68f},2);
        tube(source[DOG_BODY],{{side*.12f,.88f,.27f},{side*.21f,.77f,.34f},{side*.18f,.54f,.38f}},.045f,saddle,10);
    }
    source[DOG_HARNESS].addRoundedBox({0,.93f,-.17f},{.13f,.09f,.15f},.018f,{.12f,.14f,.13f},3);
    loft(source[DOG_HEAD],{{-.10f,.12f,.19f},{0,.18f,.24f},{.17f,.15f,.18f},{.22f,.08f,.11f}},fur,24);
    source[DOG_HEAD].addRoundedBox({0,-.025f,-.24f},{.21f,.17f,.34f},.065f,fur,3);
    source[DOG_HEAD].addRoundedBox({0,-.015f,-.405f},{.16f,.10f,.075f},.025f,dark,3);
    for(int side:{-1,1}){
        loft(source[DOG_HEAD],{{.11f,.07f,.085f,side*.12f,.015f},{.24f,.065f,.055f,side*.13f,.02f},{.42f,.008f,.008f,side*.14f,.01f}},saddle,12);
        source[DOG_HEAD].addSphere({side*.132f,.10f,-.16f},{.025f,.024f,.018f},dark,10,6);
        source[DOG_HEAD].addSphere({side*.142f,.105f,-.17f},{.012f,.011f,.009f},{.38f,.23f,.07f},10,6);
        tube(source[DOG_HEAD],{{side*.075f,-.09f,-.36f},{side*.105f,-.08f,-.22f},{side*.12f,-.06f,-.13f}},.008f,dark,8);
    }
    loft(source[DOG_LEG],{{-.30f,.055f,.065f,0,.035f},{-.16f,.075f,.080f},{0,.09f,.095f}},fur,16);
    loft(source[DOG_LOWER],{{-.27f,.038f,.05f,0,-.025f},{-.10f,.042f,.052f},{0,.055f,.065f}},fur,14);
    source[DOG_PAW].addRoundedBox({0,-.025f,-.045f},{.105f,.09f,.17f},.035f,fur,3);
    for(int toe=-1;toe<=1;toe++)source[DOG_PAW].addRoundedBox({toe*.03f,-.02f,-.123f},{.018f,.027f,.03f},.008f,dark,2);
    tube(source[DOG_TAIL],{{0,0,0},{0,.06f,.18f},{0,.02f,.40f},{0,-.13f,.58f}},.045f,saddle,10);
    for(int p:{COOKIE_BODY,COOKIE_HEAD,COOKIE_ARM,COOKIE_LEG})uvTile(source[p],0);
    for(int p:{SANTA_COAT,SANTA_HAT,SANTA_ARMS,SANTA_LEG})uvTile(source[p],1);
    for(int p:{SANTA_BEARD,SANTA_FUR,SANTA_CUFF})uvTile(source[p],2);
    for(int p:{SANTA_BOOTS,SANTA_GLOVES})uvTile(source[p],3);
}
void init(){author();if(uploaded||!glGenVertexArrays)return;uploaded=true;for(int i=0;i<PART_COUNT;i++)parts[i]=source[i].build();
    if(!textureAttempted){textureAttempted=true;for(const char* p:{"assets/christmas/surface-atlas.png","../assets/christmas/surface-atlas.png"}){atlas=loadTextureFile(p,false,true);if(atlas.id)break;}}
}
bool textured(int p){return p==COOKIE_BODY||p==COOKIE_HEAD||p==COOKIE_ARM||p==COOKIE_LEG||p==SANTA_COAT||p==SANTA_HAT||p==SANTA_ARMS||p==SANTA_BEARD||p==SANTA_FUR||p==SANTA_CUFF||p==SANTA_BOOTS||p==SANTA_GLOVES;}
void emit(Shader& shader,int part,const Mat4& m,bool shadow){if(!shadow){shader.set1i("uUseTex",atlas.id&&textured(part)?1:0);shader.set1i("uUseNormal",0);shader.set1i("uUseRough",0);shader.set1f("uRoughness",part==SLEIGH_GOLD?.3f:.84f);shader.set1f("uSpecular",part==SLEIGH_GOLD?.5f:.035f);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,atlas.id);}shader.setMat4("uModel",m);parts[part].draw();}
}

void christmasCookieModel(Shader& s,const Mat4& base,float phase,float stride,float throwing,int variant,bool shadow){
    init();if(!uploaded)return;stride=clampf(stride,0,1);float bounce=std::fabs(std::sin(phase))*.035f*stride;
    const Mat4 body=base*Mat4::translation({0,.94f+bounce,0})*Mat4::rotationZ(std::sin(phase)*.035f*stride);
    if(!shadow){s.set3f("uBaseColor",1,1,1);s.set1f("uEmissive",0);s.set1f("uHeat",1);}
    emit(s,COOKIE_BODY,body,shadow);emit(s,COOKIE_ICING,body,shadow);
    const Mat4 head=body*Mat4::translation({0,.52f,0})*Mat4::rotationZ(std::sin(phase*.5f+variant)*.035f);
    emit(s,COOKIE_HEAD,head,shadow);emit(s,COOKIE_FACE,head,shadow);emit(s,stride>.65f?COOKIE_MOUTH:COOKIE_SMILE,head,shadow);
    for(int side:{-1,1}){
        const float step=std::sin(phase+(side>0?PI:0))*stride;
        const Mat4 arm=body*Mat4::translation({side*.32f,.15f,0})*Mat4::rotationZ(side*(.25f+throwing*.2f))*Mat4::rotationX(step*.65f+(side>0?throwing*1.7f:0))*Mat4::translation({0,-.21f,0});
        emit(s,COOKIE_ARM,arm,shadow);
        const Mat4 leg=base*Mat4::translation({side*.17f,.55f+bounce,0})*Mat4::rotationX(-step*.70f)*Mat4::translation({0,-.27f,0});emit(s,COOKIE_LEG,leg,shadow);
    }
    if(!shadow)s.set1i("uUseTex",0);
}
void christmasSantaRig(Shader& s,const Mat4& root,float t,float aimYaw,float aimPitch,bool body,bool shadow){
    init();if(!uploaded)return;if(!shadow){s.set3f("uBaseColor",1,1,1);s.set1f("uEmissive",0);s.set1f("uHeat",1);}
    // A local rider must be able to aim down into the valley. Keep the full
    // hull for other players and shadows, but cut it away from its FPS camera.
    if(body||shadow)for(int p:{SLEIGH_WOOD,SLEIGH_GOLD,SLEIGH_SEAT})emit(s,p,root,shadow);
    emit(s,SLEIGH_REINS,root,shadow);
    if(body){Mat4 santa=root*Mat4::rotationY(aimYaw)*Mat4::rotationZ(std::sin(t*1.3f)*.025f);
        for(int p:{SANTA_COAT,SANTA_FACE,SANTA_BEARD,SANTA_HAT,SANTA_FUR,SANTA_BELT})emit(s,p,santa,shadow);
        for(int side:{-1,1}){
            emit(s,SANTA_BOOTS,santa*Mat4::translation({side*.22f,.02f,-.21f})*Mat4::rotationX(-.12f),shadow);
            const Vec3 shoulder(side*.33f,1.35f,0),elbow(side>0?Vec3(.42f,1.03f,0):Vec3(-.30f,1.10f,-.26f));
            const Vec3 pivot(0,1.25f,0),neutralGrip=side>0?Vec3(.16f,1.18f,-.30f):Vec3(.04f,1.20f,-.58f);
            const Vec3 grip=pivot+Mat4::rotationX(aimPitch).transformDir(neutralGrip-pivot);
            emit(s,SANTA_ARMS,santa*alongY(shoulder,elbow)*Mat4::scaling({1,length(elbow-shoulder)/.57f,1}),shadow);
            emit(s,SANTA_ARMS,santa*alongY(elbow,grip)*Mat4::scaling({.72f,length(grip-elbow)/.57f,.72f}),shadow);
            const Mat4 wrist=santa*alongY(grip,grip+(grip-elbow));
            emit(s,SANTA_CUFF,wrist,shadow);emit(s,SANTA_GLOVES,wrist*Mat4::translation({0,.055f,0}),shadow);
        }
    }
    for(int n=0;n<4;n++){
        const float phase=t*7.f+n*.9f;const int side=(n%2)?1:-1;const float front=(n/2)*3.05f;
        Mat4 deer=root*Mat4::translation({side*1.22f,.15f+std::sin(phase)*.10f,-4.3f-front})*Mat4::rotationX(std::cos(phase)*.035f);
        for(int p:{DEER_BODY,DEER_HEAD,DEER_HORN,DEER_HARNESS})emit(s,p,deer,shadow);
        for(int leg=0;leg<4;leg++){
            const float swing=std::sin(phase+(leg<2?0:2.2f)+(leg%2)*.7f);
            Mat4 upper=deer*Mat4::translation({leg%2?.24f:-.24f,.94f,leg<2?-.58f:.57f})*Mat4::rotationX(swing*.9f);emit(s,DEER_UPPER,upper,shadow);
            Mat4 lower=upper*Mat4::translation({0,-.44f,0})*Mat4::rotationX(.25f+std::max(0.f,-swing)*.95f);emit(s,DEER_LOWER,lower,shadow);emit(s,DEER_HOOF,lower*Mat4::translation({0,-.43f,0}),shadow);
        }
    }
    if(!shadow)s.set1i("uUseTex",0);
}
void christmasCookieHands(Shader& s,float t,float speed,float throwing,bool holding){
    init();if(!uploaded)return;const float bob=std::sin(t*9)*.01f*speed;
    for(int side:{-1,1}){Mat4 hand=Mat4::translation({side*.22f,-.32f+bob+throwing*.15f,-.48f-throwing*.23f})*Mat4::rotationX(-1.25f+throwing)*Mat4::rotationZ(side*-.15f)*Mat4::scaling({.7f,.9f,.8f});emit(s,COOKIE_ARM,hand,false);}
    if(holding)emit(s,SNOWBALL,Mat4::translation({.13f,-.20f+bob+throwing*.2f,-.59f-throwing*.3f})*Mat4::scaling(Vec3(.65f)),false);
    s.set1i("uUseTex",0);
}
void christmasSantaWalker(Shader& s,const Mat4& base,float phase,float stride,float pitch,bool shadow){
    init();if(!uploaded)return;stride=clampf(stride,0,1);
    // A full-size runner takes longer strides than the short cookie legs.
    phase*=.48f;
    if(!shadow){s.set3f("uBaseColor",1,1,1);s.set1f("uEmissive",0);s.set1f("uHeat",1);}
    const float bounce=std::fabs(std::sin(phase))*.025f*stride;
    const Mat4 body=base*Mat4::translation({0,bounce+.12f,0})*Mat4::rotationZ(std::sin(phase)*.02f*stride);
    for(int p:{SANTA_COAT,SANTA_FACE,SANTA_BEARD,SANTA_HAT,SANTA_FUR,SANTA_BELT})emit(s,p,body,shadow);
    for(int side:{-1,1}){
        const float step=std::sin(phase+(side>0?PI:0))*stride;
        const Mat4 thigh=base*Mat4::translation({side*.19f,.70f+bounce,0})*Mat4::rotationX(step*.55f);
        emit(s,SANTA_LEG,thigh,shadow);
        const Mat4 boot=thigh*Mat4::translation({0,-.42f,0})*Mat4::rotationX(std::max(0.f,-step)*.45f)*Mat4::translation({0,-.22f,0})*Mat4::scaling({.85f,.60f,.85f});
        emit(s,SANTA_BOOTS,boot,shadow);
        const Vec3 shoulder(side*.33f,1.45f,0),elbow(side>0?Vec3(.40f,1.15f,0):Vec3(-.29f,1.20f,-.22f));
        const Vec3 pivot(0,1.37f,0),grip=pivot+Mat4::rotationX(pitch).transformDir((side>0?Vec3(.16f,1.30f,-.30f):Vec3(.04f,1.32f,-.58f))-pivot);
        emit(s,SANTA_ARMS,base*alongY(shoulder,elbow)*Mat4::scaling({1,length(elbow-shoulder)/.57f,1}),shadow);
        emit(s,SANTA_ARMS,base*alongY(elbow,grip)*Mat4::scaling({.72f,length(grip-elbow)/.57f,.72f}),shadow);
        const Mat4 wrist=base*alongY(grip,grip+(grip-elbow));emit(s,SANTA_CUFF,wrist,shadow);emit(s,SANTA_GLOVES,wrist*Mat4::translation({0,.055f,0}),shadow);
    }
    if(!shadow)s.set1i("uUseTex",0);
}
void christmasCookieGun(Shader& s,const Mat4& base,int gun,float reload,float recoil,bool shadow){
    init();if(!uploaded||gun<1||gun>3)return;
    const int part=BLASTER_BODY+(gun-1)*3;const float lift=std::sin(clampf(reload,0,1)*PI);
    emit(s,part,base,shadow);
    emit(s,part+1,base*Mat4::translation({-.025f*lift,-.23f*lift,.06f*lift})*Mat4::rotationZ(-lift*.2f),shadow);
    emit(s,part+2,base*Mat4::translation({0,0,.06f*recoil}),shadow);
    if(!shadow)s.set1i("uUseTex",0);
}
void christmasCookieGunHands(Shader& s,int gun,float t,float speed,float reload,float recoil,bool aiming){
    init();if(!uploaded)return;
    const float lift=std::sin(clampf(reload,0,1)*PI),bob=std::sin(t*9)*.012f*speed;
    const Mat4 base=Mat4::translation({(aiming?0.f:.24f)-.10f*lift,(aiming?-.144f:-.22f)+bob+.14f*lift,-.82f+.05f*recoil})*Mat4::rotationX(-recoil*.09f+lift*.13f)*Mat4::rotationY(-lift*.25f)*Mat4::rotationZ(-lift*.45f)*Mat4::scaling(Vec3(.80f));
    christmasCookieGun(s,base,gun,reload,recoil);
    // The support hand follows the moving feed, then returns beneath the
    // barrel. The trigger hand stays attached to the grip throughout.
    const Mat4 trigger=base*Mat4::translation({.045f,-.26f,.12f})*Mat4::rotationX(-.35f)*Mat4::rotationZ(-.12f)*Mat4::scaling({.56f,.68f,.65f});
    const Mat4 support=base*Mat4::translation({-.10f-.025f*lift,-.22f-.22f*lift,-.23f+.26f*lift})*Mat4::rotationX(-1.16f+lift*.65f)*Mat4::rotationZ(.2f)*Mat4::scaling({.55f,.64f,.65f});
    emit(s,COOKIE_ARM,trigger,false);emit(s,COOKIE_ARM,support,false);s.set1i("uUseTex",0);
}
void christmasDogModel(Shader& s,const Mat4& base,float age,bool airborne,bool shadow,float stride,bool tactical){
    init();if(!uploaded)return;stride=clampf(stride,0,1);
    const float phase=age*18,bob=airborne?0:std::sin(phase*2)*.022f*stride;
    const Mat4 root=base*Mat4::translation({0,bob,0});
    emit(s,DOG_BODY,root,shadow);
    if(!shadow)s.set3f("uBaseColor",tactical?.45f:.90f,tactical?.58f:.10f,tactical?.42f:.09f);
    emit(s,DOG_HARNESS,root,shadow);
    if(!shadow)s.set3f("uBaseColor",1,1,1);
    emit(s,DOG_HEAD,root*Mat4::translation({0,1.10f,-.53f})*Mat4::rotationX(airborne?.13f:std::sin(phase)*.03f),shadow);
    for(int leg=0;leg<4;++leg){const float swing=airborne?.50f:std::sin(phase+(leg==0||leg==3?0:PI))*.60f*stride;
        const Mat4 hip=root*Mat4::translation({leg%2?.17f:-.17f,.59f,leg<2?-.34f:.35f})*Mat4::rotationX(swing);
        const float knee=airborne?.6f:std::max(0.f,-swing)*1.3f;
        const Mat4 shin=hip*Mat4::translation({0,-.30f,.035f})*Mat4::rotationX(knee);
        emit(s,DOG_LEG,hip,shadow);emit(s,DOG_LOWER,shin,shadow);
        emit(s,DOG_PAW,shin*Mat4::translation({0,-.27f,-.025f})*Mat4::rotationX(-swing-knee),shadow);
    }
    emit(s,DOG_TAIL,root*Mat4::translation({0,.70f,.47f})*Mat4::rotationY(std::sin(age*9)*.25f),shadow);
    if(!shadow)s.set1i("uUseTex",0);
}
const Mesh& christmasSnowballMesh(){init();return parts[SNOWBALL];}
bool christmasValidateModels(int& vertices,int& triangles){author();vertices=triangles=0;for(const auto& b:source){if(b.vertices.empty()||b.indices.empty()||b.indices.size()%3)return false;vertices+=(int)b.vertices.size();triangles+=(int)b.indices.size()/3;for(auto i:b.indices)if(i>=b.vertices.size())return false;for(const auto& v:b.vertices)if(!std::isfinite(v.pos.x+v.pos.y+v.pos.z+v.normal.x+v.normal.y+v.normal.z)||length2(v.normal)<.1f)return false;}return true;}
void christmasDestroyModels(){for(auto& m:parts)m.destroy();if(atlas.id)glDeleteTextures(1,&atlas.id);atlas=Texture();uploaded=textureAttempted=false;}
