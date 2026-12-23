// Original 1170m winter journey, a house protected during the Hunt, then a
// destructible siege and an extended golden kingdom beyond its rear portal.
#include "game.h"
#include "level_kit.h"
#include "level_christmas.h"
#include "level_christmas_structures.h"
#include "christmas_structure.h"
#include <algorithm>
#include <cmath>

namespace {
std::vector<int> portalColliders;
bool snowArena=false;
bool snowRace=false;
const std::vector<Vec3>& authoredShelters(){
    static const std::vector<Vec3> p={{-28,0,-300},{35,0,-150},{-38,0,0},{30,0,150},{-20,0,300}};
    return p;
}
const std::vector<Vec3>& authoredSnowPiles(){
    static const std::vector<Vec3> p={{-9,0,-412},{-33,0,-304},{40,0,-145},{-43,0,4},{35,0,154},{-25,0,304},{9,0,400},
        {16,0,-365},{-8,0,-230},{14,0,-78},{-18,0,77},{9,0,225},{-8,0,362},
        {-48,0,-360},{86,0,-265},{50,0,52},{-78,0,185},{71,0,244},{68,0,346},
        {-19,0,500},{29,0,560},{-19,0,620},{27,0,690}};
    return p;
}}
int christmasMapId(){return 30;}
int cookieLandMapId(){return 31;}
int snowInfectionMapId(){static const int id=mapDefByKey("frostlight_infected")->id;return id;}
bool christmasSnowMap(int map){return map==christmasMapId()||map==snowInfectionMapId();}
const std::vector<int>& christmasPortalColliders(){return portalColliders;}
const std::vector<Vec3>& christmasKingdomRoute(){
    static const std::vector<Vec3> route={{0,0,558},{0,0,572},{0,0,600},{-23,0,633},{-23,0,662},{25,0,672},{25,0,703},{25,0,738},{-23,0,784},{-23,0,819},{-23,0,850},{24,0,864},{24,0,906},{0,0,954}};
    return route;
}
const std::vector<Vec3>& christmasKingdomSideRoute(int side){
    static const std::vector<Vec3> paths[2]={[](){std::vector<Vec3> p={{-23,0,502},{-65,0,508},{-65,0,550},{-65,0,620},{-65,0,665},{-65,0,698},{0,0,737}};for(auto& v:p)v=christmasStretchZ(v);return p;}(),
        [](){std::vector<Vec3> p={{-23,0,502},{65,0,508},{65,0,550},{65,0,620},{65,0,665},{65,0,698},{0,0,737}};for(auto& v:p)v=christmasStretchZ(v);return p;}()};
    return paths[side<0?0:1];
}
const std::vector<Vec3>& christmasShelters(){static const std::vector<Vec3> p=[](){auto v=authoredShelters();for(auto& p:v)p=christmasStretchZ(p);return v;}();return p;}
const std::vector<Vec3>& christmasSnowPiles(){static const std::vector<Vec3> p=[](){auto v=authoredSnowPiles();for(auto& p:v)p=christmasStretchZ(p);return v;}();return p;}
const std::vector<Vec3>& christmasDistricts(){static const std::vector<Vec3> p=[](){std::vector<Vec3> v={{-48,0,-365},{86,0,-267},{51,0,52},{-79,0,184},{71,0,243},{69,0,345}};for(auto& p:v)p=christmasStretchZ(p);return v;}();return p;}
const std::vector<Vec3>& christmasRoute(){
    static const std::vector<Vec3> p=[](){std::vector<Vec3> v={{0,0,-420}};for(const auto& c:authoredShelters()){
        v.push_back(c+Vec3(0,0,-28));v.push_back(c);v.push_back(c+Vec3(0,0,28));}
        v.push_back({0,0,400});v.push_back({0,0,426});for(auto& p:v)p=christmasStretchZ(p);return v;}();
    return p;
}
bool christmasInsideHouse(const Vec3& p){return std::isfinite(p.x+p.y+p.z)&&std::fabs(p.x)<11.5f&&p.z>christmasZ(415)&&p.z<christmasZ(439.5f)&&p.y>=-.15f&&p.y<7.5f;}

namespace {
const Vec3 snow(.87f,.94f,1.0f),snowShade(.72f,.82f,.93f),rock(.37f,.43f,.52f),pine(.075f,.17f,.13f),
    bark(.35f,.24f,.17f),wood(.55f,.30f,.14f),red(.66f,.075f,.055f),cream(.89f,.80f,.61f),gold(1.2f,.68f,.13f),warm(1.5f,.80f,.28f);

void triangle(MeshBuilder& b,Vec3 a,Vec3 c,Vec3 d,Vec3 normal,Vec3 color){
    const unsigned start=(unsigned)b.vertices.size();
    const Vec3 points[]={a,c,d};const Vec2 uv[]={{.5f,0},{0,1},{1,1}};
    for(int i=0;i<3;i++){Vertex v;v.pos=points[i];v.normal=normal;v.uv=uv[i];v.color=color;b.vertices.push_back(v);}
    if(dot(cross(c-a,d-a),normal)>0)b.indices.insert(b.indices.end(),{start,start+1,start+2});
    else b.indices.insert(b.indices.end(),{start,start+2,start+1});
}

float pathX(float z){
    // Routes curve naturally between shelters; every section also offers
    // exposed flank crossings rather than forcing a single-file corridor.
    static const Vec3 p[]={{0,0,-440},{-28,0,-300},{35,0,-150},{-38,0,0},{30,0,150},{-20,0,300},{0,0,420}};
    for(int i=0;i<6;i++)if(z<=p[i+1].z){const float t=clampf((z-p[i].z)/(p[i+1].z-p[i].z),0,1);return lerpf(p[i].x,p[i+1].x,t*t*(3-2*t));}
    return 0;
}
void ground(LevelKit& k){
    // Small terrain tiles keep chunk bounds local. Micro-relief stays below
    // a centimetre so the game's flat grounded collision remains accurate.
    for(float z=-474;z<474;z+=12)for(float x=-174;x<174;x+=12){
        Vec3 c=snow*(.92f+.07f*lvNoise3(x*.021f,0,z*.021f,81));
        // The shared plaster scan has beige albedo. Neutral geometry keeps
        // fresh snow white under the blue moon rather than tinting it brown.
        k.plane(MAT_WHITE,{x+6,0,z+6},12,12,c,2.7f,-.018f);
    }
    for(float z=-440;z<414;z+=6){
        const float x=pathX(z),nx=pathX(z+6);Vec3 a(x-5.5f,.007f,z),b(x+5.5f,.007f,z),c(nx+5.5f,.007f,z+6),d(nx-5.5f,.007f,z+6);
        k.mesh(MAT_WHITE).addQuad(a,d,c,b,{0,1,0},{0,0},{0,2},{2,2},{2,0},{.64f,.75f,.88f});
        for(int s:{-1,1}){
            const float off=s*2.3f;k.plane(MAT_WHITE,{x+off,0,z+3},.36f,5.8f,{.57f,.66f,.76f},1,.012f);
        }
    }
}
void drift(LevelKit& k,Vec3 p,Vec3 radii,unsigned seed){
    // Buried lower hemisphere gives the drifts a continuous snow bank edge.
    k.ellipsoid(MAT_WHITE,Mat4::translation(p-Vec3(0,radii.y*.55f,0)),radii,snow,12,6,.09f,seed,2.7f);
}
void fir(LevelKit& k,Vec3 p,float h,unsigned seed,bool collide=true){
    k.cyl(MAT_BARK,p,h*.035f,h*.79f,bark,collide,8);
    const int levels=6;const int spokes=12;
    for(int tier=0;tier<levels;tier++){
        const float t=tier/float(levels),y=h*(.14f+.125f*tier),radius=h*(.29f-.037f*tier),rise=h*.27f;
        std::vector<LP> profile={{.03f,y+.045f},{radius*.82f,y+.025f},{radius,y},{radius*.79f,y+rise*.23f},{radius*.35f,y+rise*.62f},{.03f,y+rise}};
        k.lathe(MAT_WHITE,Mat4::translation(p),profile,spokes,pine*(.85f+.22f*t),1);
        // Broken, faceted snow fans follow the branches instead of uniform
        // white cones. The shadowed needles remain visible below each tier.
        for(int j=0;j<spokes;j++){
            float a=2*PI*j/spokes,b=2*PI*(j+1)/spokes;
            // Stay outside the actual curved needle profile; a smaller cone
            // was entirely buried inside it and hid every snow fan in-game.
            const float r=radius*(1.015f+.025f*hashf(seed+tier*47+j));
            Vec3 root=p+Vec3(0,y+rise*1.045f,0),q=p+Vec3(std::cos(a)*r,y+.075f,std::sin(a)*r),v=p+Vec3(std::cos(b)*r,y+.075f,std::sin(b)*r);
            const Vec3 normal=normalize(cross(v-root,q-root));
            triangle(k.mesh(MAT_WHITE),root,v,q,normal,snow*(.87f+.10f*hashf(seed+j)));
        }
    }
}
void ridge(LevelKit& k,Vec3 p,float w,float h,float depth,unsigned seed){
    const int seg=12;std::vector<Vec3> top;
    for(int i=0;i<seg;i++){
        float a=2*PI*i/seg;top.push_back(p+Vec3(std::cos(a)*w*(.85f+.2f*hashf(seed+i)),h*(.06f+.12f*hashf(seed+3*i)),std::sin(a)*depth));
    }
    Vec3 peak=p+Vec3(w*.15f,h,depth*.12f);
    const float base=std::min(-4.f,p.y-2.f);
    christmasMountainAdd(top,peak,base);
    for(int i=0;i<seg;i++){
        Vec3 a=top[i],b=top[(i+1)%seg];const Vec3 n=normalize(cross(b-peak,a-peak));
        const Vec3 midA=lerp(a,peak,.56f),midB=lerp(b,peak,.56f);
        k.mesh(MAT_ROCK).addQuad(a,midA,midB,b,n,{0,0},{0,h*.56f},{w,h*.56f},{w,0},rock);
        triangle(k.mesh(MAT_WHITE),midA,midB,peak,n,snowShade);
        // Close the elevated irregular rim down into the snow. These skirts
        // use the same triangles as the solid movement/vision mountain hull.
        const Vec3 bottomA(a.x,base,a.z),bottomB(b.x,base,b.z);
        const Vec3 outward=normalize(Vec3((a.x+b.x)*.5f-p.x,0,(a.z+b.z)*.5f-p.z));
        triangle(k.mesh(MAT_ROCK),a,b,bottomB,outward,rock);
        triangle(k.mesh(MAT_ROCK),a,bottomB,bottomA,outward,rock);
    }
}
void snowRoof(LevelKit& k,Vec3 c,float w,float d,float eave,float rise,bool solid=true){
    ChristmasStructureCapture destructible(k);
    k.prism(MAT_ROOF_TILES,Mat4::translation(c),{{-w/2,eave},{w/2,eave},{0,eave+rise}},d,red,2.5f);
    // A thin cap follows the roof planes; the underside remains dark timber.
    const Vec3 p=c+Vec3(0,eave+rise+.15f,0);
    for(int side:{-1,1}){
        Vec3 a=p+Vec3(0,0,-d/2-.18f),b=p+Vec3(side*(w/2+.22f),-rise, -d/2-.18f),
             q=p+Vec3(side*(w/2+.22f),-rise,d/2+.18f),v=p+Vec3(0,0,d/2+.18f);
        Vec3 n=normalize(Vec3(side*rise,w/2,0));
        if(side>0)k.mesh(MAT_WHITE).addQuad(a,v,q,b,n,{0,0},{0,d/3},{w/6,d/3},{w/6,0},snow);
        else k.mesh(MAT_WHITE).addQuad(a,b,q,v,n,{0,0},{w/6,0},{w/6,d/3},{0,d/3},snow);
    }
    if(solid)k.box(MAT_WOOD_PLANKS,c+Vec3(0,eave-.10f,0),{w,.24f,d},wood*.58f,true,2);
    for(int side:{-1,1})k.tube(MAT_WOOD_PLANKS,c+Vec3(side*w/2,eave,-d/2),c+Vec3(side*w/2,eave,d/2),.12f,wood,false,6);
}
void bulb(LevelKit& k,Vec3 p,Vec3 color,float size=.10f){
    k.ellipsoid(MAT_WHITE,Mat4::translation(p),{size,size*1.3f,size},color*1.8f,6,4,0,0,1);
}
void lightString(LevelKit& k,Vec3 a,Vec3 b,int n,float sag=0.4f){
    Vec3 previous=a;const Vec3 colors[]={{1.7f,.28f,.14f},{.22f,1.2f,.45f},{1.5f,1.1f,.43f},{.28f,.65f,1.6f}};
    for(int i=0;i<=n;i++){
        float t=i/float(n);Vec3 p=lerp(a,b,t)-Vec3(0,std::sin(t*PI)*sag,0);
        if(i)k.tube(MAT_RUBBER,previous,p,.025f,{.08f,.10f,.10f},false,4);
        if(i&&i<n)bulb(k,p-Vec3(0,.11f,0),colors[i%4]);previous=p;
    }
}
void lantern(LevelKit& k,Vec3 base,float h,bool actual=true){
    k.cyl(MAT_PAINTED_METAL,base,.09f,h,{.07f,.11f,.14f},true,8);
    k.cyl(MAT_PAINTED_METAL,base,.22f,.35f,{.07f,.11f,.14f},false,8);
    k.box(MAT_WHITE,base+Vec3(0,h,0),{.34f,.55f,.34f},warm*1.4f,false);
    for(int x:{-1,1})for(int z:{-1,1})k.tube(MAT_METAL,base+Vec3(x*.21f,h-.32f,z*.21f),base+Vec3(x*.21f,h+.32f,z*.21f),.035f,{.06f,.08f,.10f},false,4);
    k.prism(MAT_PAINTED_METAL,Mat4::translation(base+Vec3(0,h+.32f,0)),{{-.37f,0},{.37f,0},{0,.30f}},.64f,{.07f,.10f,.12f});
    if(actual)k.lamps.push_back({base+Vec3(0,h,0),warm});
    k.glowPool(base+Vec3(0,.026f,0),4,{.17f,.065f,.016f},10);
    k.glowHalo(base+Vec3(0,h,0),.6f,{.14f,.058f,.016f});
}
void window(LevelKit& k,Vec3 p,float w,float h,int facing,bool lit=true){
    Mat4 m=matTY(p,facing*PI*.5f);const Vec3 trim=cream*.70f;
    if(!snowArena)k.boxM(MAT_WHITE,m,{w,h,.07f},lit?Vec3(1.45f,.67f,.19f):Vec3(.12f,.20f,.26f),1);
    for(int side:{-1,1}){
        k.boxM(MAT_WOOD_PLANKS,m*Mat4::translation({side*w*.5f,0,-.07f}),{.16f,h+.23f,.18f},trim,1);
        k.boxM(MAT_WOOD_PLANKS,m*Mat4::translation({0,side*h*.5f,-.07f}),{w+.22f,.16f,.18f},trim,1);
    }
    if(!snowArena)k.boxM(MAT_WOOD_PLANKS,m*Mat4::translation({0,0,-.08f}),{.095f,h,.18f},trim,1);
    if(!snowArena)k.boxM(MAT_WOOD_PLANKS,m*Mat4::translation({0,0,-.08f}),{w,.095f,.18f},trim,1);
    k.boxM(MAT_WHITE,m*Mat4::translation({0,-h*.5f+.025f,-.17f}),{w+.32f,.14f,.38f},snow,1);
}
void wreath(LevelKit& k,Vec3 p,float radius){
    const Mat4 m=Mat4::translation(p)*Mat4::rotationX(PI*.5f);
    k.torus(MAT_WHITE,m,radius,radius*.19f,{.04f,.21f,.10f},20,6);
    for(int i=0;i<16;i++){
        float a=2*PI*i/16;k.ellipsoid(MAT_WHITE,Mat4::translation(p+Vec3(std::sin(a)*radius,std::cos(a)*radius,-.04f)),{.06f,.06f,.06f},i%3?red:gold,6,4,0,0,1);
    }
    k.rbox(MAT_WHITE,Mat4::translation(p+Vec3(-.13f,radius*.76f,-.10f))*Mat4::rotationZ(-.25f),{.26f,.18f,.075f},.035f,red);
    k.rbox(MAT_WHITE,Mat4::translation(p+Vec3(.13f,radius*.76f,-.10f))*Mat4::rotationZ(.25f),{.26f,.18f,.075f},.035f,red);
}
void cabin(LevelKit& k,Vec3 c,float w,float d,float h,Vec3 paint,bool rearDoor=true){
    ChristmasStructureCapture destructible(k);
    const float x0=c.x-w/2,x1=c.x+w/2,z0=c.z-d/2,z1=c.z+d/2;
    std::vector<LevelKit::ShellOpening> openings={{0,c.x-2.2f,c.x+2.2f,0,3.1f}};
    if(rearDoor)openings.push_back({1,c.x-2.2f,c.x+2.2f,0,3.1f});
    if(snowArena) {
        for(int side:{-1,1})openings.push_back({0,c.x+side*w*.31f-w*.09f,c.x+side*w*.31f+w*.09f,h*.35f,h*.77f});
        for(int side:{2,3})openings.push_back({side,c.z-d*.16f,c.z+d*.16f,h*.335f,h*.765f});
    }
    k.houseShell(x0,z0,x1,z1,h,.36f,paint,openings,false);
    snowRoof(k,c,w+1.2f,d+1.2f,h,h*.55f);
    k.plane(MAT_WOOD_PLANKS,c,w-.5f,d-.5f,wood,2,.02f);
    for(int side:{-1,1}){
        k.box(MAT_WOOD_PLANKS,{c.x+side*w*.5f,h*.5f,c.z-d*.5f-.04f},{.35f,h,.35f},cream,false);
        window(k,{c.x+side*w*.31f,h*.56f,z0-.23f},w*.18f,h*.42f,0,true);
        if(!snowArena)k.box(MAT_WOOD_PLANKS,{c.x+side*w*.5f-.01f,h*.48f,c.z},{.08f,.10f,d},cream*.65f,false);
    }
    for(int side:{-1,1})window(k,{c.x+side*(w*.5f+.21f),h*.55f,c.z},d*.32f,h*.43f,side<0?1:3,true);
    if(!snowArena)for(float y=.55f;y<h;y+=.65f)for(int side:{-1,1})k.box(MAT_WOOD_PLANKS,{c.x+side*w*.5f,y,c.z},{.06f,.07f,d},paint*.55f,false);
    lightString(k,{x0-.15f,h-.12f,z0-.45f},{x1+.15f,h-.12f,z0-.45f},12,.25f);
    wreath(k,{c.x,h+.65f,z0-.70f},.6f);
    k.box(MAT_BRICK,c+Vec3(w*.27f,h+1.9f,d*.15f),{1.2f,3.6f,1.3f},{.40f,.24f,.20f},false);
    drift(k,{x0-.5f,0,z1-1},{2.5f,.9f,3},51);
    drift(k,{x1+.3f,0,z0+2},{2.3f,.9f,3.5f},62);
}
void shelter(LevelKit& k,Vec3 c,float w,float d,float h,int style){
    ChristmasStructureCapture destructible(k);
    const Vec3 paint=style%2?Vec3(.18f,.27f,.26f):Vec3(.39f,.21f,.13f);
    snowRoof(k,c,w,d,h,h*.47f);
    for(int x:{-1,1})for(int z:{-1,1}){
        Vec3 p=c+Vec3(x*(w*.5f-.5f),0,z*(d*.5f-.5f));
        k.cyl(MAT_BARK,p,.25f,h,paint,true,10);
        k.tube(MAT_WOOD_PLANKS,p+Vec3(0,h-1.4f,0),p+Vec3(-x*1.2f,h-.05f,0),.12f,wood,false,6);
    }
    for(int side:{-1,1}){
        k.box(MAT_WOOD_PLANKS,c+Vec3(side*(w*.5f-.35f),1.35f,0),{.28f,2.7f,d*.58f},paint,true);
        k.box(MAT_WHITE,c+Vec3(side*(w*.5f-.35f),2.78f,0),{.40f,.18f,d*.58f+.12f},snow,false);
    }
    lantern(k,c+Vec3(w*.5f-1,0,d*.5f-1),3.0f);
    lightString(k,c+Vec3(-w*.5f,h-.18f,-d*.5f-.1f),c+Vec3(w*.5f,h-.18f,-d*.5f-.1f),12);
}
void gift(LevelKit& k,Vec3 p,float s,int color){
    const Vec3 colors[]={{.66f,.045f,.055f},{.055f,.39f,.21f},{.13f,.24f,.62f},{.79f,.57f,.13f}};
    k.rbox(MAT_WHITE,Mat4::translation(p+Vec3(0,s*.45f,0)),{s,s*.9f,s*.78f},.045f,colors[color%4],2);
    k.box(MAT_WHITE,p+Vec3(0,s*.455f,0),{s*.12f,s*.92f,s*.80f},cream,false);
    k.box(MAT_WHITE,p+Vec3(0,s*.455f,0),{s*1.01f,s*.92f,s*.10f},cream,false);
    for(int side:{-1,1})k.torus(MAT_WHITE,Mat4::translation(p+Vec3(side*s*.14f,s*.96f,0))*Mat4::rotationZ(side*.4f),s*.14f,s*.025f,gold,12,5);
}
void tree(LevelKit& k,Vec3 p,float h){
    fir(k,p,h,82,false);
    k.cyl(MAT_PAINTED_METAL,p,.62f,.35f,red,false,10);
    for(int i=0;i<85;i++){
        float t=(i+.5f)/85,a=t*PI*12,r=h*(.28f*(1-t)+.02f);
        Vec3 q=p+Vec3(std::sin(a)*r,h*(.17f+.78f*t),std::cos(a)*r);
        bulb(k,q,i%3?Vec3(1.3f,.65f,.12f):Vec3(.95f,.13f,.07f),.07f);
    }
    // Five-point crown: filled double-sided gold geometry, not a billboard.
    Vec3 crown=p+Vec3(0,h*1.04f,0);std::vector<Vec2> star;
    for(int i=0;i<10;i++){float a=PI*.5f+i*PI/5,r=i%2?.19f:.45f;star.push_back({std::cos(a)*r,std::sin(a)*r});}
    // A star is concave: triangulate around its interior centre, not the
    // convex-profile prism helper's first corner, which would fill its notches.
    for(int i=0;i<10;i++){
        const Vec2 a=star[i],b=star[(i+1)%10];
        for(int face:{-1,1})triangle(k.mesh(MAT_WHITE),crown+Vec3(0,0,face*.06f),crown+Vec3(a.x,a.y,face*.06f),crown+Vec3(b.x,b.y,face*.06f),{0,0,float(face)},gold*1.8f);
        const Vec3 n=normalize(Vec3(b.y-a.y,a.x-b.x,0));
        k.mesh(MAT_WHITE).addQuad(crown+Vec3(a.x,a.y,-.06f),crown+Vec3(b.x,b.y,-.06f),crown+Vec3(b.x,b.y,.06f),crown+Vec3(a.x,a.y,.06f),n,{0,0},{1,0},{1,1},{0,1},gold);
    }
    for(int i=0;i<10;i++){float a=i*2.4f;gift(k,p+Vec3(std::sin(a)*(1+i%2),0,std::cos(a)*(1+i%2)),.45f+.16f*(i%3),i);}
    k.lamps.push_back({p+Vec3(0,h*.50f,0),{1.20f,.70f,.28f}});
}
void person(LevelKit& k,Vec3 p,float scale,float yaw,int costume,bool seated){
    // Seamless profiled wool coat, bent sleeves, mittened hands, shaped face,
    // hair and knitted cap. These are decorative family members, never actors.
    Mat4 m=matTY(p,yaw)*Mat4::scaling(Vec3(scale));
    const Vec3 coats[]={{.30f,.10f,.075f},{.08f,.20f,.30f},{.35f,.19f,.29f},{.13f,.31f,.20f}};
    const Vec3 coat=coats[costume%4],skin(.73f,.48f,.31f),boots(.07f,.065f,.055f);
    auto at=[&](Vec3 v){return m.transformPoint(v);};
    const float hip=seated?.72f:.88f;
    k.lathe(MAT_CANVAS,m,{{.16f,hip},{.25f,hip+.12f},{.24f,hip+.43f},{.30f,hip+.66f},{.17f,hip+.77f}},14,coat,1);
    for(int side:{-1,1}){
        Vec3 a(side*.27f,hip+.62f,0),b(side*.36f,hip+.35f,seated?-.17f:.04f),c(side*.22f,hip+.20f,seated?-.34f:-.03f);
        k.loft(MAT_CANVAS,{at(a),at(b),at(c)},{scale*.115f,scale*.10f,scale*.075f},8,coat,false,1);
        k.ellipsoid(MAT_WHITE,Mat4::translation(at(c+Vec3(0,-.04f,-.015f))),Vec3(.085f,.11f,.07f)*scale,skin,8,5,0,0,1);
        Vec3 pelvis(side*.13f,hip+.10f,0),knee(side*.15f,seated?.62f:.45f,seated?-.4f:0),ankle(side*.15f,.13f,seated?-.42f:0);
        k.loft(MAT_CANVAS,{at(pelvis),at(knee),at(ankle)},{scale*.11f,scale*.095f,scale*.07f},8,{.15f,.18f,.22f},false,1);
        k.rbox(MAT_RUBBER,m*Mat4::translation(ankle+Vec3(0,-.07f,-.08f)),{.19f,.17f,.38f},.045f,boots,2);
    }
    k.ellipsoid(MAT_WHITE,m*Mat4::translation({0,hip+.98f,-.015f}),{.18f,.24f,.17f},skin,12,8,.01f,12,1);
    k.ellipsoid(MAT_WHITE,m*Mat4::translation({0,hip+.97f,-.18f}),{.055f,.06f,.075f},skin*.93f,8,5,0,0,1);
    for(int side:{-1,1})k.ellipsoid(MAT_WHITE,m*Mat4::translation({side*.065f,hip+1.025f,-.17f}),{.019f,.025f,.015f},{.045f,.035f,.026f},6,4,0,0,1);
    k.lathe(MAT_CANVAS,m,{{.19f,hip+1.10f},{.19f,hip+1.19f},{.15f,hip+1.28f},{.03f,hip+1.36f}},12,coat*1.5f,1);
    k.ellipsoid(MAT_WHITE,m*Mat4::translation({0,hip+1.37f,0}),{.07f,.07f,.07f},cream,8,5,.07f,12,1);
    k.torus(MAT_CANVAS,m*Mat4::translation({0,hip+.79f,0}),.18f,.055f,red,12,5);
}
void trail(LevelKit& k,Vec3 a,Vec3 b,float width=5){
    Vec3 direction=normalize(b-a),side(-direction.z,0,direction.x);a.y=b.y=.018f;
    k.mesh(MAT_WHITE).addQuad(a-side*width*.5f,b-side*width*.5f,b+side*width*.5f,a+side*width*.5f,{0,1,0},{0,0},{0,length(b-a)/4},{1,length(b-a)/4},{1,0},{.69f,.79f,.90f});
}
void freightDistrict(LevelKit& k){
    // A genuine alternate route: freight cars break long sightlines, while
    // loading platforms and their covered gantry connect to the main trail.
    trail(k,{0,0,-410},{-68,0,-400},6);trail(k,{-68,0,-400},{-68,0,-335},7);trail(k,{-68,0,-335},{-30,0,-320},6);
    for(float x:{snowRace?-102.f:-92.f,-68.f}){
        for(int side:{-1,1})k.box(MAT_METAL,{x+side*1.2f,.08f,-370},{.12f,.16f,81},{.24f,.28f,.30f},false);
        for(int i=0;i<36;i++)k.box(MAT_WOOD_PLANKS,{x,.04f,-410+i*2.3f},{3.2f,.08f,.30f},wood*.55f,false);
    }
    for(int i=0;i<4;i++){
        ChristmasStructureCapture carriage(k);const Vec3 c(i%2?(snowRace?-102.f:-92.f):-68.f,0,-395+(i/2)*33.f);
        if(i%2)k.flatcar(c,0,{.30f,.17f,.10f});else k.boxcar(c,0,{.18f,.32f,.28f});
        for(int j=0;j<3;j++)k.crate(c+Vec3(0,1.7f,-3.4f+j*3.1f),1.4f,.12f*j,true);
        drift(k,c+Vec3(0,i%2?1.16f:3.1f,0),{1.5f,.32f,5.7f},421+i);
    }
    {ChristmasStructureCapture loading(k);shelter(k,{-48,0,-365},11,22,4.8f,1);
        for(int i=0;i<3;i++){k.crate({-51,.6f,-371+i*5.f},1.2f,.1f*i,true);gift(k,{-45,0,-371+i*5.f},.85f,i);}
        k.box(MAT_WOOD_PLANKS,{-48,.18f,-365},{10,.36f,22},wood,true);
    }
    for(int i=0;i<5;i++){ChristmasStructureCapture cargo(k);const Vec3 at(snowRace?-38.f:-84.f,.8f,snowRace?-375+i*5.f:-410+i*15.f);k.crate(at,1.6f,.15f*i,true);drift(k,at+Vec3(0,.85f,0),{1,.25f,1},221+i);}
}
void millDistrict(LevelKit& k){
    trail(k,{-15,0,-268},{70,0,-268},7);trail(k,{70,0,-268},{74,0,-207},5);trail(k,{74,0,-207},{35,0,-182},5);
    {ChristmasStructureCapture mill(k);cabin(k,{86,0,-267},27,27,6.2f,{.36f,.29f,.22f});
        // Mill wheel: hub, rim, spokes and scoops share the building's cells.
        const Mat4 wheel=Mat4::translation({101,4.1f,-267})*Mat4::rotationZ(PI*.5f);
        k.torus(MAT_WOOD_PLANKS,wheel,3.6f,.24f,wood,24,6);
        k.cylM(MAT_METAL,wheel,.40f,1.0f,{.20f,.24f,.24f},12,1,true);
        for(int i=0;i<12;i++){
            const float a=i*2*PI/12;Vec3 tip(101,4.1f+std::cos(a)*3.5f,-267+std::sin(a)*3.5f);
            k.tube(MAT_WOOD_PLANKS,{101,4.1f,-267},tip,.10f,wood,false,6);
            k.boxM(MAT_WOOD_PLANKS,Mat4::translation(tip)*Mat4::rotationX(a),{1.2f,.16f,.55f},wood*.7f,1);
        }
        k.box(MAT_STONE_BLOCKS,{101,.5f,-267},{1.4f,1,8.5f},rock,true);
        lightString(k,{73,5,-281},{99,5,-281},18,.5f);
    }
    {ChristmasStructureCapture sawing(k);shelter(k,{67,0,-235},12,17,4.1f,0);
        for(int i=0;i<3;i++){k.box(MAT_WOOD_PLANKS,{64+i*2.2f,1.1f,-235},{1.8f,.25f,13},wood,true);k.tube(MAT_BARK,{64+i*2.2f,1.65f,-239},{64+i*2.2f,1.65f,-231},.42f,bark,true,10);}
    }
}
void marketDistrict(LevelKit& k){
    trail(k,{-30,0,18},{28,0,38},6);trail(k,{28,0,38},{78,0,80},6);trail(k,{78,0,80},{20,0,112},6);
    for(int row=0;row<2;row++)for(int i=0;i<3;i++){
        ChristmasStructureCapture stall(k);Vec3 c(29+i*22.f,0,32+row*41.f);shelter(k,c,9,10,3.6f,i+row);
        k.box(MAT_WOOD_PLANKS,c+Vec3(0,.8f,2.5f),{7,1.6f,1.2f},wood,true);
        for(int j=0;j<5;j++)gift(k,c+Vec3(-2.6f+j*1.3f,1.6f,2.5f),.48f+(j%2)*.12f,i+j);
        wreath(k,c+Vec3(0,3.9f,-5.6f),.55f);
    }
    {ChristmasStructureCapture bakery(k);cabin(k,{snowRace?87.f:100.f,0,50},16,20,4.8f,{.48f,.25f,.18f});
        k.box(MAT_STONE_BLOCKS,{96,1.5f,57},{4,3,3},rock,true);snowRoof(k,{96,0,57},4.8f,3.8f,3,1.3f);
    }
    for(int side:{-1,1}){ChristmasStructureCapture fence(k);k.fenceLine({24,0,52+side*7.f},{82,0,52+side*7.f},1.4f,wood,{{24,34}},true);}
    {ChristmasStructureCapture streetLights(k);lightString(k,{24,5,51},{81,5,51},28,.8f);
    for(float x:{24.f,81.f})k.cyl(MAT_BARK,{x,0,51},.22f,5.3f,bark,true,8);}
}
void lakeDistrict(LevelKit& k){
    trail(k,{30,0,130},{-65,0,116},6);trail(k,{-65,0,116},{-76,0,188},5);trail(k,{-76,0,188},{12,0,215},6);
    {ChristmasStructureCapture boathouse(k);cabin(k,{-79,0,184},21,25,5.1f,{.19f,.29f,.35f});
        for(int i=0;i<3;i++){
            Vec3 c(-85+i*6.f,.30f,172);k.ellipsoid(MAT_WOOD_PLANKS,Mat4::translation(c),{1.1f,.38f,3.4f},wood,12,5,0,0,1);
            k.box(MAT_WOOD_PLANKS,c+Vec3(0,.25f,0),{1.6f,.12f,.35f},cream,false);
        }
    }
    {ChristmasStructureCapture dock(k);k.box(MAT_WOOD_PLANKS,{-70,.14f,143},{5,.28f,36},wood,true);
        for(int i=0;i<7;i++)for(int side:{-1,1}){Vec3 p(-70+side*2.2f,0,128+i*5.f);k.cyl(MAT_BARK,p,.13f,1.4f,bark,true,8);drift(k,p+Vec3(0,1.42f,0),{.2f,.12f,.2f},110+i);}
        shelter(k,{-70,0,131},8,10,3.4f,1);
    }
    for(int i=0;i<6;i++){ChristmasStructureCapture iceFishing(k);const Vec3 p(-45+(i%3)*11.f,0,135+(i/3)*24.f);k.box(MAT_WOOD_PLANKS,p+Vec3(0,.65f,0),{1.6f,1.3f,1.1f},wood,true);k.cyl(MAT_WHITE,p+Vec3(2,.02f,0),.8f,.025f,{.09f,.18f,.24f},false,14);}
}
void gardenDistrict(LevelKit& k){
    trail(k,{14,0,218},{71,0,220},5);trail(k,{71,0,220},{71,0,273},6);trail(k,{71,0,273},{-12,0,281},6);
    for(int row=0;row<2;row++)for(int i=0;i<3;i++){
        ChristmasStructureCapture bed(k);Vec3 p(59+i*14.f,0,225+row*35.f);
        k.box(MAT_STONE_BLOCKS,p+Vec3(0,.48f,0),{9,.96f,16},rock,true);
        k.box(MAT_WHITE,p+Vec3(0,1.02f,0),{9.2f,.16f,16.2f},snow,false);
        for(int j=0;j<4;j++)k.bush(p+Vec3(0,1.1f,-5+j*3.1f),.6f,{.20f,.31f,.25f});
    }
    {ChristmasStructureCapture gazebo(k);shelter(k,{71,0,243},12,12,4.5f,1);wreath(k,{71,4.5f,236.8f},.7f);}
    {ChristmasStructureCapture gate(k);k.arch({71,0,280},0,12,4.4f,.8f,.8f,wood);lightString(k,{65,4.2f,280},{77,4.2f,280},12,.25f);}
    {ChristmasStructureCapture greenhouse(k);cabin(k,{snowRace?90.f:108.f,0,245},13,22,4.2f,{.25f,.34f,.26f});}
    // Last alternative lane has readable snow walls and a festive covered
    // tram stop, joining the destination avenue before the invulnerable home.
    trail(k,{-15,0,335},{68,0,340},6);trail(k,{68,0,340},{20,0,394},6);
    {ChristmasStructureCapture tram(k);shelter(k,{69,0,345},13,21,4.7f,0);for(int i=0;i<3;i++)k.box(MAT_WOOD_PLANKS,{73,.55f,338+i*5.f},{1.3f,1.1f,3},wood,true);}
    for(int side:{-1,1}){ChristmasStructureCapture lane(k);k.fenceLine({54+side*10.f,0,362},{35+side*10.f,0,386},1.6f,wood,{},true);}
}
void house(LevelKit& k){
    ChristmasStructureCapture sanctuary(k,false,CHS_HOUSE);
    const Vec3 c(0,0,427);const float x0=-12,x1=12,z0=414,z1=440;
    // Broad open doorway and full solid ceiling make arrival visually clear,
    // accessible to every cookie, and protected from any overhead weapon.
    // The back opening is physically sealed by a separate stage-owned portal.
    // Windows retain low sills so breached panels become real entry routes.
    std::vector<LevelKit::ShellOpening> openings={{0,-3,3,0,4.6f},{1,-3.7f,3.7f,0,5.3f}};
    if(snowArena) {
        for(int side:{-1,1})openings.push_back({0,side*7.4f-2.05f,side*7.4f+2.05f,1.4f,5.6f});
        for(int side:{2,3}) {openings.push_back({side,423.5f,428.5f,1.3f,5.9f});openings.push_back({side,433,437,1.3f,5.9f});}
    }
    k.houseShell(x0,z0,x1,z1,8,.48f,{.57f,.30f,.17f},openings,false);
    k.plane(MAT_WOOD_PLANKS,c,23.4f,25.4f,{.65f,.40f,.21f},2,.015f);
    snowRoof(k,c,26,29,8,5.8f);
    k.box(MAT_WOOD_PLANKS,{0,5.0f,413.7f},{6.6f,.30f,.5f},cream,false);
    for(int side:{-1,1}){
        k.box(MAT_WOOD_PLANKS,{side*3.3f,2.5f,413.7f},{.30f,5,.50f},cream,false);
        window(k,{side*7.4f,3.5f,413.72f},4.1f,4.2f,0,true);
        window(k,{side*12.29f,3.6f,426},5.0f,4.6f,side<0?1:3,true);
        window(k,{side*12.29f,3.6f,435},4.0f,4.6f,side<0?1:3,true);
        k.cyl(MAT_WOOD_PLANKS,{side*8,0,407},.32f,5.0f,cream,true,10);
    }
    snowRoof(k,{0,0,409.8f},18,9.0f,5.1f,2.4f);
    k.plane(MAT_STONE_BLOCKS,{0,0,409.8f},18,9,{.61f,.60f,.55f},2,.025f);
    for(float z=400;z<414;z+=2.0f)k.plane(MAT_STONE_BLOCKS,{0,0,z},5.8f,1.7f,{.56f,.49f,.39f},2,.029f);
    for(int side:{-1,1})for(int i=snowRace?3:0;i<5;i++)lantern(k,{side*6.5f,0,398+i*3.f},1.4f,i==1||i==4);
    lightString(k,{-12.5f,8,412.4f},{0,13.8f,412.4f},18,.1f);
    lightString(k,{0,13.8f,412.4f},{12.5f,8,412.4f},18,.1f);
    lightString(k,{-12.5f,7.8f,412.5f},{12.5f,7.8f,412.5f},32,.55f);
    lightString(k,{-9,5.1f,405.1f},{9,5.1f,405.1f},24,.42f);
    for(int side:{-1,1})lightString(k,{side*12.6f,7.8f,414},{side*12.6f,7.8f,440},28,.5f);
    wreath(k,{0,10.1f,412.3f},1.1f);
    k.box(MAT_BRICK,{-8,10,433},{2.4f,10,2.4f},{.47f,.25f,.17f},false);
    k.box(MAT_WHITE,{-8,15.15f,433},{2.8f,.4f,2.8f},snow,false);

    tree(k,{7,0,435},6.3f);
    // Fireplace is recessed in the west wall, with authored logs and flames.
    k.box(MAT_STONE_BLOCKS,{-10.0f,2.0f,433},{2.5f,4.0f,5.2f},{.50f,.43f,.35f},true);
    k.box(MAT_RUBBER,{-8.71f,1.35f,433},{.05f,2.4f,3.8f},{.025f,.018f,.014f},false);
    k.box(MAT_WOOD_PLANKS,{-9.6f,3.65f,433},{3.1f,.32f,6.0f},wood,false);
    for(int i=0;i<4;i++)k.tube(MAT_BARK,{-8.5f,.32f,431.7f+i*.65f},{-8.4f,.43f,432.4f+i*.40f},.16f,bark,false,8);
    for(int i=0;i<7;i++){
        Vec3 p(-8.5f,.38f,431.7f+i*.43f);float h=.8f+.55f*hashf(992+i);
        k.loft(MAT_WHITE,{p,p+Vec3(.05f,h*.45f,0),p+Vec3(-.10f,h,.08f)},{.22f,.15f,.005f},7,i%2?Vec3(2.3f,.56f,.06f):Vec3(2.7f,1.15f,.14f),false,1);
    }
    k.lamps.push_back({{-7.6f,2.0f,433},{1.8f,.62f,.16f}});
    k.glowPool({-6,.025f,433},7,{.28f,.074f,.013f},12);
    // Christmas stockings, candles and toys make the interior a destination.
    for(int i=0;i<4;i++){
        Vec3 p(-7.98f,3.2f,431.2f+i*1.1f);
        k.rbox(MAT_CANVAS,Mat4::translation(p),{.16f,.65f,.34f},.08f,i%2?red:pine,2);
        k.rbox(MAT_CANVAS,Mat4::translation(p+Vec3(.13f,-.23f,-.04f)),{.42f,.24f,.36f},.08f,red,2);
        k.box(MAT_WHITE,p+Vec3(0,.28f,0),{.19f,.16f,.38f},cream,false);
    }
    k.plane(MAT_CANVAS,{0,0,430},10,12,{.50f,.13f,.075f},2,.038f);
    for(int side:{-1,1})k.box(MAT_WHITE,{side*4.75f,.042f,430},{.12f,.01f,11.5f},gold*.55f,false);
    // A sofa, a reading armchair, two adults and two children gathered safely
    // around the decorated tree. None receives a collision/hitbox or AI id.
    // Keep the family visible beside the fireplace, clear of the rear escape.
    k.rbox(MAT_CANVAS,matTY({-5.8f,.47f,436.8f},0),{4.3f,.72f,1.25f},.16f,{.16f,.27f,.21f},3);
    k.rbox(MAT_CANVAS,matTY({-5.8f,1.10f,437.3f},0),{4.3f,1.2f,.35f},.15f,{.16f,.27f,.21f},3);
    for(int side:{-1,1})k.rbox(MAT_CANVAS,Mat4::translation({-5.8f+side*2.0f,.85f,436.8f}),{.38f,.75f,1.4f},.13f,{.16f,.27f,.21f},3);
    person(k,{-6.75f,.15f,436.55f},1.0f,.13f,0,true);
    person(k,{-4.75f,.15f,436.55f},.92f,-.10f,1,true);
    person(k,{3.6f,0,434.9f},.63f,-.9f,2,false);
    person(k,{3.1f,0,432.1f},.70f,-1.5f,3,true);
    gift(k,{2.3f,0,432.7f},.75f,2);gift(k,{-4.5f,0,435},.9f,1);
    k.box(MAT_WOOD_PLANKS,{-2.6f,.6f,432},{2.7f,.16f,1.6f},wood,false);
    for(int x:{-1,1})for(int z:{-1,1})k.box(MAT_WOOD_PLANKS,{-2.6f+x*1.05f,.29f,432+z*.55f},{.14f,.58f,.14f},wood,false);
    k.cyl(MAT_WHITE,{-2.2f,.69f,432},.14f,.32f,cream,false,10);
    k.cyl(MAT_WHITE,{-3.2f,.69f,432},.14f,.32f,red,false,10);
    for(int x:{-1,1})k.lamps.push_back({{x*5.f,5.7f,422},{1.35f,.82f,.40f}});
    k.glowRect({0,.024f,421},18,14,{.10f,.045f,.016f});
}
void houseDefenses(LevelKit& k){
    {ChristmasStructureCapture door(k,false,CHS_DOOR);
        k.box(MAT_WOOD_PLANKS,{0,2.25f,413.85f},{6,4.5f,.44f},{.32f,.15f,.075f},true,2);
        for(int side:{-1,1}){k.box(MAT_PAINTED_METAL,{side*1.4f,2.1f,413.57f},{2.3f,.16f,.12f},{.32f,.23f,.12f},false);k.cylM(MAT_METAL,Mat4::translation({side*.35f,2.05f,413.5f})*Mat4::rotationX(PI*.5f),.10f,.16f,gold,8,1,true);}
    }
    {ChristmasStructureCapture portal(k,false,CHS_PORTAL);
        k.box(MAT_WOOD_PLANKS,{0,2.65f,440},{7.4f,5.3f,.35f},{.27f,.10f,.30f},true,2);
        k.torus(MAT_WHITE,Mat4::translation({0,2.7f,439.78f})*Mat4::rotationX(PI*.5f),1.55f,.12f,{1.6f,.69f,.12f},32,6);
        for(int i=0;i<8;i++){float a=i*PI*.25f;k.box(MAT_WHITE,{std::sin(a)*1.55f,2.7f+std::cos(a)*1.55f,439.76f},{.18f,.18f,.04f},warm,false);}
    }
    const Vec3 defenses[]={{0,0,414.1f},{-11.45f,0,424.6f},{11.45f,0,424.6f}};
    for(int point=0;point<3;point++){ChristmasStructureCapture barrier(k,false,CHS_BARRICADE,point);const Vec3 c=defenses[point];
        // Front panels overlap the doorway jambs in the wall plane. The old
        // narrow fence sat inside the room with walkable gaps around both ends.
        const float height=point==0?4.8f:2.8f,width=point==0?6.6f:4.6f,thickness=.40f;
        const int rows=point==0?8:5;
        for(int row=0;row<rows;row++)k.box(MAT_WOOD_PLANKS,c+Vec3(0,(row+.5f)*height/rows,0),point==0?Vec3(width,height/rows,thickness):Vec3(thickness,height/rows,width),{.64f,.38f,.18f},false,2);
        const Vec3 size=point==0?Vec3(width,height,thickness):Vec3(thickness,height,width);
        k.addCol(c+Vec3(0,height*.5f,0)-size*.5f,c+Vec3(0,height*.5f,0)+size*.5f);k.col.back().mat=MAT_WOOD_PLANKS;
        for(int sign:{-1,1})k.box(MAT_PAINTED_METAL,c+(point==0?Vec3(sign*2.6f,height*.5f,-.23f):Vec3(sign*.23f,height*.5f,1.55f)),point==0?Vec3(.14f,height,.09f):Vec3(.09f,height,.14f),{.25f,.18f,.12f},false);
    }
    const Vec3 supplies[]={{-7,0,549/CHRISTMAS_Z_SCALE},{7,0,556/CHRISTMAS_Z_SCALE},{-5,0,565/CHRISTMAS_Z_SCALE}};
    for(int i=0;i<3;i++){auto p=supplies[i];k.crate(p+Vec3(0,.45f,0),.9f,.08f*i,true);k.box(MAT_WHITE,p+Vec3(0,.96f,0),{.55f,.08f,.7f},{.25f,.95f,.65f},false);for(int j=0;j<4;j++)k.box(MAT_WOOD_PLANKS,p+Vec3(.08f*j,1.05f+j*.08f,0),{1.1f,.06f,.23f},wood,false);}
    for(float z:{543.f,560.f}){const Vec3 p(0,.045f,z/CHRISTMAS_Z_SCALE);k.torus(MAT_WHITE,Mat4::translation(p),.82f,.045f,{.40f,.76f,.82f},20,5);for(int arm=0;arm<3;arm++){const float a=arm*PI/3;const Vec3 offset(std::cos(a)*.65f,0,std::sin(a)*.65f);k.tube(MAT_WHITE,p-offset,p+offset,.027f,{.40f,.76f,.82f},false,4);}}
}
void kingdom(LevelKit& k){
    // One static fantasy world; keep the existing destructible-cell budget
    // focused on the winter shelters and the house siege.
    ChristmasStructureCapture staticRealm(k,true);
    const Vec3 biscuit(.69f,.37f,.12f),icing(.95f,.85f,.64f),honey(.62f,.36f,.12f),amber(.48f,.29f,.12f);
    for(float z=442;z<815;z+=10)for(float x=-145;x<145;x+=10){
        const float shade=.83f+.12f*lvNoise3(x*.03f,0,z*.03f,416);
        k.plane(MAT_SAND,{x+5,0,z+5},10,10,biscuit*shade,3,.002f);
    }
    auto path=[&](Vec3 a,Vec3 b,float width){
        const float entrance=442.f,shore=948.f/CHRISTMAS_Z_SCALE;
        if(b.z<=entrance||a.z>=shore)return;
        if(a.z<entrance)a=lerp(a,b,(entrance-a.z)/(b.z-a.z));
        if(b.z>shore)b=lerp(a,b,(shore-a.z)/(b.z-a.z));
        const Vec3 d=b-a;const float lengthXZ=length(d),yaw=std::atan2(d.x,d.z);
        k.boxM(MAT_WOOD_PLANKS,matTY((a+b)*.5f+Vec3(0,.025f,0),yaw),{width,.035f,lengthXZ},{.70f,.49f,.27f},3);
        for(int side:{-1,1}){const Vec3 edge(std::cos(yaw)*width*.55f*side,0,-std::sin(yaw)*width*.55f*side);k.tube(MAT_WHITE,a+edge+Vec3(0,.12f,0),b+edge+Vec3(0,.12f,0),.07f,icing*1.08f,false,5);}
    };
    const auto& route=christmasKingdomRoute();for(size_t i=1;i<route.size();i++){Vec3 a=route[i-1],b=route[i];a.z/=CHRISTMAS_Z_SCALE;b.z/=CHRISTMAS_Z_SCALE;path(a,b,7);}
    for(int side:{-1,1}){
        const auto& alternate=christmasKingdomSideRoute(side);
        for(size_t i=1;i<alternate.size();i++){Vec3 a=alternate[i-1],b=alternate[i];a.z/=CHRISTMAS_Z_SCALE;b.z/=CHRISTMAS_Z_SCALE;path(a,b,5);}
        k.addCol({side<0?-153.f:148.f,-2,440},{side<0?-148.f:153.f,60,818});
        for(int i=0;i<13;i++){
            Vec3 c(side*(135.f+(i%3)*4),0,452+i*28.f);const float h=12+(i%4)*3;
            k.cyl(MAT_SAND,c,11,h,biscuit,true,12,2);
            k.torus(MAT_WHITE,Mat4::translation(c+Vec3(0,h+.1f,0)),9.5f,1.3f,icing,20,6);
            for(int j=0;j<8;j++){float a=j*PI*.25f;k.ellipsoid(MAT_WHITE,Mat4::translation(c+Vec3(std::sin(a)*8,h+.5f,std::cos(a)*8)),{.75f,.36f,.7f},{.20f,.075f,.025f},8,5,0,0,1);}
        }
    }
    k.addCol({-153,-2,815},{153,60,820});
    // Alternating cookie castles break long sight lines; two side gardens
    // and their covered lanes let hunted players choose a different route.
    for(int i=0;i<6;i++){
        const float z=490+i*39.f;const int side=i%2?1:-1;Vec3 c(side*46.f,0,z);
        cabin(k,c,22,18,7+(i%2)*2,biscuit);
        for(int edge:{-1,1}){
            Vec3 tower=c+Vec3(edge*8.f,0,0);k.cyl(MAT_SAND,tower,4.3f,11+(i%2)*2,biscuit,true,12,2);
            k.torus(MAT_WHITE,Mat4::translation(tower+Vec3(0,11.3f+(i%2)*2,0)),4.0f,.6f,icing,20,6);
            for(int tooth=0;tooth<8;tooth++){float a=tooth*PI*.25f;k.box(MAT_WHITE,tower+Vec3(std::sin(a)*3.7f,12+(i%2)*2,std::cos(a)*3.7f),{1.2f,1.6f,1.2f},icing,true);}
        }
        k.box(MAT_WOOD_PLANKS,{-side*83.f,1.7f,z+10},{20,3.4f,.7f},biscuit,true,2);
        for(int cap=0;cap<6;cap++)k.ellipsoid(MAT_WHITE,Mat4::translation({-side*83.f-9+cap*3.6f,3.5f,z+10}),{1.8f,.35f,.6f},icing,8,4,0,0,1);
        k.lamps.push_back({c+Vec3(0,5,-8),{1.3f,.67f,.17f}});
        k.glowPool(c+Vec3(0,.04f,-11),9,{.22f,.095f,.015f},16);
        shelter(k,{-side*85.f,0,z+6},11,15,4.3f,0);
    }
    // Lollipop groves, sugar obelisks and giant suspended candy arches.
    for(int i=0;i<78;i++){
        const float z=467+(i/6)*22.3f,x=(i%6-2.5f)*39.f+std::sin(i*2.4f)*6;
        if(std::fabs(x)<20)continue;Vec3 p(x,0,z);bool routeClear=true;
        const Vec3 world=christmasStretchZ(p);
        for(const auto* lane:{&route,&christmasKingdomSideRoute(-1),&christmasKingdomSideRoute(1)})for(size_t j=1;j<lane->size();j++){const Vec3 d=(*lane)[j]-(*lane)[j-1];const float t=clampf(dot(world-(*lane)[j-1],d)/std::max(.01f,length2(d)),0,1);if(length(world-((*lane)[j-1]+d*t))<5)routeClear=false;}
        if(!routeClear)continue;float h=5.5f+(i%4)*1.1f;
        k.cyl(MAT_WHITE,p,.28f,h,icing,true,8);
        const Vec3 candy=i%3==0?Vec3(.84f,.17f,.13f):i%3==1?Vec3(1.45f,.70f,.08f):Vec3(.36f,.68f,.38f);
        k.cylM(MAT_WHITE,matTY(p+Vec3(0,h,0),i*.31f)*Mat4::rotationX(PI*.5f),2.1f,.65f,candy,20,1,true);
        k.torus(MAT_WHITE,matTY(p+Vec3(0,h,-.37f),i*.31f)*Mat4::rotationX(PI*.5f),1.55f,.18f,icing,20,6);
    }
    for(int i=0;i<22;i++){Vec3 p((i%2?1:-1)*(92.f+(i%3)*12),0,475+i*13.5f);float h=3+(i%5);
        k.prism(MAT_WHITE,Mat4::translation(p),{{-1.0f,0},{1.0f,0},{1.4f,h*.65f},{0,h},{-1.4f,h*.65f}},1.7f,honey*1.4f,1);
        k.addCol(p+Vec3(-1,0,-.7f),p+Vec3(1,h*.75f,.7f));k.glowPool(p+Vec3(0,.04f,0),4,{.22f,.09f,.01f},8);
    }
    for(float z:{468.f,570.f,680.f}){
        k.arch({0,0,z},0,19,13,1.3f,1.6f,biscuit);
        for(int side:{-1,1})k.tube(MAT_WHITE,{side*10.f,0,z-.9f},{side*10.f,12,z-.9f},.25f,icing,false,8);
        k.torus(MAT_WHITE,Mat4::translation({0,12.5f,z})*Mat4::rotationX(PI*.5f),2.0f,.4f,honey*1.4f,24,6);
    }
    for(int river=0;river<2;river++){
        const float z=530+river*112.f;k.plane(MAT_WHITE,{0,0,z},240,12,honey,4,.018f);
        for(float bx:{-65.f,-23.f,25.f,65.f}){
            k.box(MAT_WOOD_PLANKS,{bx,.15f,z},{5,.30f,17},icing,true,2);
            for(int side:{-1,1}){k.fenceLine({bx+side*2.6f,0,z-9},{bx+side*2.6f,0,z+9},1.7f,biscuit,{},true);k.tube(MAT_WHITE,{bx+side*2.6f,1.75f,z-9},{bx+side*2.6f,1.75f,z+9},.13f,honey*1.2f,false,6);}
        }
        for(int side:{-1,1}){Vec3 start(side*115.f,18,z);k.box(MAT_WHITE,start-Vec3(0,9,0),{7,18,1.0f},honey,false);k.glowPool({side*110.f,.04f,z},12,{.3f,.12f,.02f},16);}
    }
    // The amber shore surrounds a real escape lake. Its visible water matches
    // the exact authoritative x/z escape bounds, so touching water is enough.
    k.plane(MAT_SAND,{0,0,755},184,76,amber,3,.004f);
    const float lakeZ=(948.f+1015.f)*.5f/CHRISTMAS_Z_SCALE,lakeDepth=67.f/CHRISTMAS_Z_SCALE;
    // Shallow amber edges deepen to brown honey, with a low rippled surface.
    // The smooth vertex gradient is cheap static geometry, not an opaque glow
    // rectangle, and every point remains inside the physical escape region.
    auto& water=k.mesh(MAT_WHITE);const uint32_t first=(uint32_t)water.vertices.size();
    constexpr int nx=40,nz=28;
    for(int z=0;z<=nz;z++)for(int x=0;x<=nx;x++){
        const float px=-40+x*80.f/nx,pz=lakeZ-lakeDepth*.5f+z*lakeDepth/nz;
        const float edge=std::min(40-std::fabs(px),std::min(pz-(lakeZ-lakeDepth*.5f),(lakeZ+lakeDepth*.5f)-pz)*CHRISTMAS_Z_SCALE);
        const float deep=clampf(edge/15.f,0,1),ripple=std::sin(px*.53f+pz*.64f)*std::cos(px*.13f-pz*.31f);
        Vertex v;v.pos={px,.026f+.006f*ripple,pz};v.normal={0,1,0};v.uv={px*.12f,pz*.12f};
        v.color=lerp(Vec3(.68f,.43f,.16f),Vec3(.30f,.16f,.075f),deep)*(1+.065f*ripple);water.vertices.push_back(v);
    }
    for(int z=0;z<nz;z++)for(int x=0;x<nx;x++){const uint32_t a=first+z*(nx+1)+x,b=a+1,c=a+nx+1,d=c+1;water.indices.insert(water.indices.end(),{a,c,b,b,c,d});}
    for(int band=0;band<17;band++)for(int segment=0;segment<22;segment++){
        const float x0=-35+segment*3.15f,x1=x0+2.5f,z0=lakeZ-lakeDepth*.5f+2+band*(lakeDepth-4)/17;
        const float wave0=.28f*std::sin(x0*.21f+band),wave1=.28f*std::sin(x1*.21f+band);
        const Vec3 a(x0,.038f,z0+wave0),b(x1,.038f,z0+wave1),edge(0,0,.035f+.015f*(band%3));
        water.addQuad(a,a+edge,b+edge,b,{0,1,0},{0,0},{0,1},{1,1},{1,0},{.69f,.50f,.25f});
    }
    for(int side:{-1,1}){
        k.tube(MAT_WHITE,{side*40.f,.07f,948/CHRISTMAS_Z_SCALE},{side*40.f,.07f,1015/CHRISTMAS_Z_SCALE},.12f,icing*1.08f,false,6);
        k.tube(MAT_WHITE,{-40,.07f,lakeZ+side*lakeDepth*.5f},{40,.07f,lakeZ+side*lakeDepth*.5f},.12f,icing*1.08f,false,6);
    }
    for(int i=0;i<10;i++){float a=i*2*PI/10;Vec3 p(std::sin(a)*104,0,752+std::cos(a)*47);
        k.cyl(MAT_SAND,p,4.0f,7+(i%3)*2,biscuit,true,12,2);k.torus(MAT_WHITE,Mat4::translation(p+Vec3(0,7.4f+(i%3)*2,0)),3.8f,.6f,icing,18,6);
        if(i%2==0)k.lamps.push_back({p+Vec3(0,8,0),{1.5f,.8f,.2f}});
    }
    k.arch({0,0,730},0,24,11,1.2f,1.8f,icing);k.glowRect({0,.045f,730},24,3,{.06f,.032f,.012f});
}
}

void buildChristmasSnowLayout(LevelKit& k,bool arena,bool race){
    struct RaceScope {bool previous;RaceScope(bool value):previous(snowRace){snowRace=value;}~RaceScope(){snowRace=previous;}} raceScope(race);
    struct ArenaScope { bool previous; ArenaScope(bool value):previous(snowArena){snowArena=value;} ~ArenaScope(){snowArena=previous;} } scope(arena);
    ChristmasStaticLayout keepBuildings(arena);
    christmasStructureLayoutReset();christmasMountainsReset();portalColliders.clear();k.rngState=0xDEC251u;ground(k);
    // Actual ridge faces own their sloped collision. The outer perimeter is
    // only a last boundary behind those visible, solid mountains.
    for(int side:{-1,1}){
        k.addCol({side<0?-156.f:149.f,-1,-456},{side<0?-149.f:156.f,48,456});
        for(int i=0;i<30;i++){
            float z=-450+i*30.5f,x=side*((snowRace?162:153)+k.rr(0,9));
            ridge(k,{x,-2,z},k.rr(14,22),k.rr(14,26),k.rr(15,24),104+i);
        }
        for(int i=0;i<10;i++)ridge(k,{side*(210.f+k.rr(0,35)),-5,-440+i*100.f},k.rr(45,68),k.rr(60,120),k.rr(50,90),232+i);
    }
    k.addCol({-156,-1,-456},{156,45,-449});k.addCol({-156,-1,449},{-16,45,456});k.addCol({16,-1,449},{156,45,456});
    for(int i=0;i<6;i++)for(int side:{-1,1})if(side<0||i<2||i>3)ridge(k,{-145+i*58.f,-2,side*459.f},40,25,16,541+i);
    // Mixed forest clumps leave broad, deliberate crossing lanes. Vary trunk,
    // height and branch phase, rather than repeating an asset on a grid.
    for(int i=0;i<260;i++){
        float z=k.rr(-438,435),x=k.rr(-137,137);
        if(std::fabs(x-pathX(z))<19||(race&&deathRaceNearTrack(christmasStretchZ({x,0,z}),23)))continue;
        bool close=false;for(auto& p:authoredShelters())if(length(Vec3(x,0,z)-p)<29)close=true;
        if((x<-45&&z<-310)||(x>50&&z>-305&&z<-235)||(x>15&&z>10&&z<100)||(x<-45&&z>115&&z<215)||(x>50&&z>205&&z<375))close=true;
        if(z>380&&std::fabs(x)<36)close=true;
        if(!close)fir(k,{x,0,z},k.rr(7,15),731+i,true);
    }
    // Cookie station: protective departure hall with a mouth toward the route.
    {ChristmasStructureCapture departure(k);shelter(k,{0,0,-421},24,25,6,0);
    for(int side:{-1,1}){
        ChristmasStructureCapture destructible(k);
        k.box(MAT_WOOD_PLANKS,{side*15,2.5f,-430},{5,5,18},{.36f,.18f,.10f},true);
        snowRoof(k,{side*15.f,0,-430},7,20,5,2);
        lantern(k,{side*10.f,0,-407},4);
    }
    lightString(k,{-11,5,-407},{11,5,-407},22,.8f);
    }

    // 1: logging refuge. Split log ends, working gantry and low timber cover.
    Vec3 p=authoredShelters()[0];shelter(k,p,19,26,6.2f,0);
    {ChristmasStructureCapture timberYard(k);
    for(int side:{-1,1})for(int row=0;row<3;row++)for(int i=0;i<4-row;i++){
        Vec3 a=p+Vec3(side*(13.f+i*.90f),.47f+row*.78f,-7),b=a+Vec3(0,0,14);
        k.tube(MAT_BARK,a,b,.46f,bark,true,10);
        k.cylM(MAT_WOOD_PLANKS,Mat4::translation(a-Vec3(0,0,.015f))*Mat4::rotationX(PI*.5f),.40f,.028f,{.70f,.47f,.24f},10,1,true);
        if(row==2)drift(k,a+Vec3(0,.55f,7),{.6f,.25f,7},817+i);
    }
    k.tube(MAT_METAL,p+Vec3(15,0,7),p+Vec3(15,12,7),.22f,{.24f,.29f,.31f},true,10);
    k.tube(MAT_METAL,p+Vec3(15,12,7),p+Vec3(3,12,7),.18f,{.24f,.29f,.31f},false,8);
    k.tube(MAT_RUBBER,p+Vec3(3,12,7),p+Vec3(3,7.3f,7),.045f,{.08f,.09f,.10f},false,5);
    }
    cabin(k,{-80,0,-320},16,13,4.8f,{.25f,.31f,.28f});

    // 2: covered bridge through a frozen stream. Crossing beneath the snow
    // roof is safe overhead; going around it is shorter but visibly exposed.
    p=authoredShelters()[1];
    for(float x=-145;x<145;x+=10)k.plane(MAT_WHITE,{x+5,0,-150+5*std::sin(x*.025f)},10,28,{.30f,.37f,.43f},2,.022f);
    {ChristmasStructureCapture bridge(k);shelter(k,p,15,36,5.6f,1);
    k.plane(MAT_WOOD_PLANKS,p,14,36,wood*.8f,2,.04f);
    for(int side:{-1,1})for(int i=0;i<6;i++){
        Vec3 q=p+Vec3(side*6.9f,0,-15+i*6.f);
        k.cyl(MAT_WOOD_PLANKS,q,.18f,5.6f,wood,true,8);
        if(i<5)k.tube(MAT_WOOD_PLANKS,q+Vec3(0,1.0f,0),q+Vec3(0,4.8f,6),.11f,wood,false,6);
    }
    }
    for(int side:{-1,1})cabin(k,{side*76.f,0,-140},12,14,4.3f,side<0?Vec3(.26f,.30f,.35f):Vec3(.39f,.18f,.12f));

    // 3: village refuge. A snow-covered chapel with side aisles and a bell
    // tower, surrounded by differently proportioned enterable homes.
    p=authoredShelters()[2];cabin(k,p,23,31,7.0f,{.50f,.47f,.40f});
    {ChristmasStructureCapture bellTower(k);
    k.box(MAT_STONE_BLOCKS,p+Vec3(-9,8,-13),{5,16,5},{.43f,.46f,.47f},true);
    snowRoof(k,p+Vec3(-9,0,-13),6.3f,6.3f,16,7);
    k.torus(MAT_WHITE,Mat4::translation(p+Vec3(-9,12,-15.53f))*Mat4::rotationX(PI*.5f),1.25f,.10f,gold,24,6);
    k.box(MAT_WHITE,p+Vec3(-9,12.4f,-15.65f),{.07f,.8f,.06f},cream,false);
    k.box(MAT_WHITE,p+Vec3(-8.65f,12,-15.65f),{.7f,.07f,.06f},cream,false);
    }
    for(int i=0;i<4;i++){
        float x=i%2?65.f:-91.f,z=-35+(i/2)*68.f;
        cabin(k,{x,0,z},15+i%2*4.f,14+i%3*3.f,4.2f+i%2,{.30f+i*.035f,.23f+i*.025f,.18f+i*.025f});
    }
    for(int i=0;i<3;i++)lantern(k,{-8,0,-28+i*27.f},4.5f);
    {ChristmasStructureCapture villageLights(k);lightString(k,{-30,5,-23},{17,5,-23},30,1.3f);
        for(float x:{-30.f,17.f})k.cyl(MAT_BARK,{x,0,-23},.17f,5.5f,bark,true,8);}

    // 4: ice grotto. A genuine overhead rock roof, with an open tunnel and
    // flanking glacier fins. The frozen lake is solid and cannot drown players.
    p=authoredShelters()[3];
    for(int i=0;i<18;i++){
        float a=i*2*PI/18;k.plane(MAT_WHITE,{-48+std::cos(a)*22,0,148+std::sin(a)*26},21,21,{.31f,.39f,.46f},3,.025f);
    }
    {ChristmasStructureCapture grotto(k);k.box(MAT_ROCK,p+Vec3(0,7.2f,0),{22,2.8f,30},rock,true,3);
    drift(k,p+Vec3(0,9.1f,0),{14,3.5f,18},481);
    for(int side:{-1,1}){
        k.box(MAT_ROCK,p+Vec3(side*10,3.7f,0),{4,7.4f,30},rock,true,3);
        for(int i=0;i<4;i++)k.ellipsoid(MAT_ROCK,Mat4::translation(p+Vec3(side*11,4,-12+i*8.f)),{4.2f,5.3f,5},rock,10,7,.18f,931+i,3);
        for(int i=0;i<6;i++)k.lathe(MAT_WHITE,Mat4::translation(p+Vec3(side*9,6.1f,-12+i*5.f)),{{.06f,-2.1f-k.rr(0,.8f)},{.22f,-.3f},{.36f,0}},6,{.53f,.77f,.94f},1);
    }
    lantern(k,p+Vec3(6,0,-11),3.4f);lantern(k,p+Vec3(-6,0,11),3.4f);}
    for(int i=0;i<7;i++){
        Vec3 q(-51+i*6.f,.035f,143+3*std::sin(i));
        k.tube(MAT_WHITE,q,q+Vec3(8,0,6),.025f,{.74f,.86f,.95f},false,4);
        k.tube(MAT_WHITE,q+Vec3(4,0,3),q+Vec3(1,0,8),.02f,{.74f,.86f,.95f},false,4);
    }

    // 5: the last market pavilion, with an enormous lit tree and gift stalls.
    p=authoredShelters()[4];shelter(k,p,24,26,7.2f,1);
    for(int side:{-1,1}){
        cabin(k,{p.x+side*28,0,298},14,11,4.4f,side<0?red:Vec3(.09f,.30f,.21f));
        for(int i=0;i<5;i++)gift(k,p+Vec3(side*9,0,-8+i*3.f),.7f+.18f*(i%2),i);
    }
    tree(k,{36,0,316},11);
    for(float z:{282.f,326.f}){ChristmasStructureCapture marketLights(k);lightString(k,{-52,6,z},{35,6,z},45,1.6f);for(float x:{-52.f,35.f})k.cyl(MAT_BARK,{x,0,z},.19f,6.4f,bark,true,8);}
    // Intermediate roofs make every leg a series of risky, readable dashes.
    // Alternating offsets support different routes without repeating all hubs.
    for(int i=0;i<12;i++){
        ChristmasStructureCapture waystation(k);
        float z=-372+i*66.f;float x=pathX(z)+(i%2?13.f:-13.f);
        if(i%3==0){shelter(k,{x,0,z},9,12,3.6f,i);}
        else if(i%3==1){
            k.box(MAT_ROCK,{x,4.5f,z},{11,2,13},rock,true,3);
            for(int side:{-1,1})k.box(MAT_ROCK,{x+side*4.8f,2,z},{1.6f,4,13},rock,true,3);
            drift(k,{x,5.5f,z},{6.6f,2,7.5f},819+i);
        }else{
            snowRoof(k,{x,0,z},10,13,4.2f,2.3f);
            for(int side:{-1,1})k.cyl(MAT_BARK,{x+side*4,0,z},.28f,4.3f,bark,true,8);
            k.box(MAT_WOOD_PLANKS,{x,1.1f,z+6},{10,2.2f,.3f},wood,true);
        }
        lantern(k,{pathX(z)+7,0,z+9},2.8f,false);
    }
    for(int i=0;i<(int)authoredSnowPiles().size();i++){
        const Vec3 q=authoredSnowPiles()[i];drift(k,q,{1.55f,.75f,1.2f},122+i);
        k.cyl(MAT_WOOD_PLANKS,q+Vec3(1.65f,0,0),.06f,1.4f,wood,false,6);
        k.box(MAT_WHITE,q+Vec3(1.65f,1.45f,0),{.65f,.40f,.08f},{.22f,.72f,.88f},false);
        for(int s:{-1,1})k.tube(MAT_WHITE,q+Vec3(1.65f+s*.18f,1.45f,-.055f),q+Vec3(1.65f-s*.18f,1.45f,-.055f),.017f,snow,false,4);
    }
    freightDistrict(k);millDistrict(k);marketDistrict(k);lakeDistrict(k);gardenDistrict(k);
    house(k);
    if(!arena){houseDefenses(k);kingdom(k);}
    else {
        k.box(MAT_STONE_BLOCKS,{0,4,443},{300,8,2},{.32f,.39f,.46f},true,3);
        k.box(MAT_WHITE,{0,8.15f,443},{300,.3f,2.4f},snow,false,3);
    }
    // Destination avenue: warm lights become denser as safety approaches.
    for(int side:{-1,1}){
        fir(k,{side*24.f,0,388},14,762+side,false);
        lightString(k,{side*24.f,6,388},{side*8.f,5,407},24,.7f);
    }
    // The phase gate spans the whole back boundary, not only the visible door:
    // cookies cannot reach the kingdom by going around or jumping the house.
    if(!arena){portalColliders.push_back((int)k.col.size());k.addCol({-160,-4,440.45f},{160,150,441.05f});}
    // Stretch static and dynamic authored coordinates through the same one
    // metre contract. Dynamic slices were already transformed when captured.
    for(auto& mesh:k.mb)for(auto& v:mesh.vertices){v.pos=christmasStretchZ(v.pos);v.normal.z/=CHRISTMAS_Z_SCALE;v.normal=normalize(v.normal);}
    for(auto& v:k.glowMb.vertices){v.pos=christmasStretchZ(v.pos);v.normal.z/=CHRISTMAS_Z_SCALE;v.normal=normalize(v.normal);}
    for(auto& c:k.col){c.mn=christmasStretchZ(c.mn);c.mx=christmasStretchZ(c.mx);}
    for(auto& lamp:k.lamps)lamp.pos=christmasStretchZ(lamp.pos);
    for(auto& r:k.ramps){r.pos=christmasStretchZ(r.pos);r.size.z*=CHRISTMAS_Z_SCALE;}
    surfZonesReset();surfZoneAdd(0,0,300,1170,MAT_GROUND);
    surfZoneAdd(0,christmasZ(427),23.4f,christmasZ(25.4f),MAT_WOOD,.015f);
}

void buildChristmasLevel(Game& g){
    LevelKit k(g.colliders,g.lamps,g.ramps);buildChristmasSnowLayout(k,g.mapIndex==snowInfectionMapId());k.finish(g.levelMeshes);k.finishGlow(g.glowMesh);
}
void buildSnowInfectionLevel(Game& g){
    buildChristmasLevel(g);
}
void snowInfectionDefine(MapDef& d){
    d.key="frostlight_infected";d.name="FROSTLIGHT VALLEY - SNOW";d.build=buildSnowInfectionLevel;
    d.bounds={-148,-christmasZ(448),148,christmasZ(442)};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.075f,.12f,.20f},.0020f,normalize(Vec3(-.35f,.79f,-.42f)),{.36f,.48f,.66f},{.24f,.30f,.39f},.98f,false,6,1.0f,19,1.2f};
    d.meta={"amb_highrise_wind_height","thumb_christmas","Infection in the snowy Christmas valley: forests, freight yards and open-window cabins.","infection|snow|forest|village"};
    PvpRules r;r.modeMask=1u<<PVP_INFECTION;r.protectTime=2;r.respawnDelay=2;r.dangerRadius=16;r.losRange=100;
    for(float z:{-405.f,-335.f,-250.f,-190.f,-100.f,-35.f,65.f,130.f,210.f,270.f,350.f,390.f})for(float side:{-1.f,1.f}){
        Vec3 p=christmasStretchZ({pathX(z)+side*9.f,0,z});
        d.ffaSpawns.push_back(p);r.ffa.push_back({p,side<0?-PI*.5f:PI*.5f});
        (side<0?d.teamA:d.teamB).push_back(p);r.team[side<0?0:1].push_back(r.ffa.back());
    }
    d.playerSpawn=d.ffaSpawns[10];for(int i=0;i<9;i++)d.lanSpawns[i]=d.ffaSpawns[(i*7)%d.ffaSpawns.size()];
    r.fallback=r.ffa;pvpRegisterRules(d.id,r);
}

void christmasDefine(MapDef& d){
    d.key="christmas_valley";d.name="CHRISTMAS NIGHTMARE - FROSTLIGHT VALLEY";d.build=buildChristmasLevel;
    d.bounds={-150,-CHRISTMAS_WORLD_HALF_Z,150,CHRISTMAS_WORLD_MAX_Z};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.075f,.12f,.20f},.0020f,normalize(Vec3(-.35f,.79f,-.42f)),{.36f,.48f,.66f},{.24f,.30f,.39f},.98f,false,6,1.0f,19,1.2f};
    d.meta={"amb_highrise_wind_height","thumb_christmas","A 1.17-kilometre winter escape through collapsing shelters, freight sidings and festive villages.","christmas|snow|journey|asymmetric|rotation|destruction"};
    for(int i=0;i<16;i++){
        Vec3 p=christmasStretchZ({(i%4-1.5f)*2.4f,0,-424+(i/4)*2.6f});d.ffaSpawns.push_back(p);d.teamA.push_back(p);d.teamB.push_back(p);
        if(i<9)d.lanSpawns[i]=p;
    }
    d.playerSpawn={0,0,CHRISTMAS_START_Z};
    PvpRules r;r.christmasAuthored=true;r.modeMask=1u<<PVP_CHRISTMAS;r.timeLimit[PVP_CHRISTMAS]=0;r.scoreLimit[PVP_CHRISTMAS]=0;
    r.protectTime=2;r.respawnDelay=2;r.losRange=60;r.dangerRadius=5;
    for(auto& p:d.ffaSpawns){r.ffa.push_back({p,PI});r.team[0].push_back({p,PI});r.team[1].push_back({p,PI});}
    r.fallback=r.ffa;pvpRegisterRules(d.id,r);
}

void buildCookieLandLayout(LevelKit& k){
    // Reuse the actual golden realm, without the winter journey, house,
    // campaign gates or destructible siege state. This layout is also tested
    // without a renderer so every spawn can be checked against real geometry.
    christmasStructureLayoutReset();christmasMountainsReset();portalColliders.clear();
    k.rngState=0xDEC251u;
    kingdom(k);
    // Seal the former campaign entrance with a visible biscuit wall.
    k.box(MAT_SAND,{0,7,442},{300,14,2},{.69f,.37f,.12f},true,3);
    k.box(MAT_WHITE,{0,14.2f,442},{300,.6f,2.4f},{.95f,.85f,.64f},false,3);
    k.addCol({-153,-2,440},{153,60,443});
    for(auto& mesh:k.mb)for(auto& v:mesh.vertices){v.pos=christmasStretchZ(v.pos);v.normal.z/=CHRISTMAS_Z_SCALE;v.normal=normalize(v.normal);}
    for(auto& v:k.glowMb.vertices){v.pos=christmasStretchZ(v.pos);v.normal.z/=CHRISTMAS_Z_SCALE;v.normal=normalize(v.normal);}
    for(auto& c:k.col){c.mn=christmasStretchZ(c.mn);c.mx=christmasStretchZ(c.mx);}
    for(auto& lamp:k.lamps)lamp.pos=christmasStretchZ(lamp.pos);
    for(auto& r:k.ramps){r.pos=christmasStretchZ(r.pos);r.size.z*=CHRISTMAS_Z_SCALE;}
    surfZonesReset();surfZoneAdd(0,christmasZ(628.5f),296,christmasZ(373),MAT_SAND);
}

void buildCookieLandLevel(Game& g){
    LevelKit k(g.colliders,g.lamps,g.ramps);
    buildCookieLandLayout(k);
    k.finish(g.levelMeshes);k.finishGlow(g.glowMesh);
}

const std::vector<Vec3>& cookieLandSpawns(){
    static const std::vector<Vec3> spawns=[](){std::vector<Vec3> out;
    for(int i=0;i<6;i++){
        const float z=490+i*39.f,side=i%2?1.f:-1.f;
        // Both ends of each castle and its opposite covered garden form
        // separated spawn pockets; all use the normal enemy-aware selector.
        const Vec3 pockets[]={{side*46,0,z-14},{side*46,0,z+14},{-side*85,0,z-6},{-side*85,0,z+18}};
        for(const auto& p:pockets)out.push_back(christmasStretchZ(p));
    }
    return out;}();return spawns;
}

void cookieLandDefine(MapDef& d){
    d.key="cookie_land";d.name="MAGICAL COOKIE LAND";d.build=buildCookieLandLevel;
    d.bounds={-148,christmasZ(443),148,christmasZ(815)};d.modes=MM_FFA|MM_PRACTICE;
    d.light={{.34f,.23f,.095f},.0042f,normalize(Vec3(-.35f,.79f,-.42f)),{1.15f,.82f,.39f},{.24f,.19f,.105f},0,false,6,1.f,19,1.2f};
    d.meta={"amb_highrise_wind_height","thumb_cookie_land","Evolution among biscuit castles, candy gardens and the golden honey lake.","cookie|candy|evolution|arena"};
    PvpRules r;r.modeMask=(1u<<PVP_EVOLUTION)|(1u<<PVP_INFECTION);r.protectTime=2;r.respawnDelay=2;r.dangerRadius=16;r.losRange=100;
    d.ffaSpawns=cookieLandSpawns();
    for(const auto& p:d.ffaSpawns){r.ffa.push_back({p,p.x<0?-PI*.5f:PI*.5f});(p.x<0?d.teamA:d.teamB).push_back(p);}
    d.playerSpawn=d.ffaSpawns[12];
    for(int i=0;i<9;i++)d.lanSpawns[i]=d.ffaSpawns[(i*7)%d.ffaSpawns.size()];
    for(const auto& s:r.ffa)r.team[s.pos.x<0?0:1].push_back(s);
    r.fallback=r.ffa;pvpRegisterRules(d.id,r);
}
