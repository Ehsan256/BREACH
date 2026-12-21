#include "game.h"
#include "level_kit.h"
#include "level_knockout.h"
#include "knockout.h"
#include <cmath>

int knockoutMapId(){return 29;}

namespace {
const Vec3 blue(.12f,.43f,.90f),red(.88f,.18f,.12f),steel(.19f,.24f,.29f),white(.92f,.94f,.89f);
void ring(LevelKit& k,int mat,float radius,float width,float y,Vec3 color,int segments=128) {
    for(int i=0;i<segments;++i){
        const float a=2*PI*i/segments,b=2*PI*(i+1)/segments;
        const Vec3 p(std::sin(a),0,std::cos(a)),q(std::sin(b),0,std::cos(b));
        k.mesh(mat).addQuad(p*(radius-width/2)+Vec3(0,y,0),p*(radius+width/2)+Vec3(0,y,0),
                           q*(radius+width/2)+Vec3(0,y,0),q*(radius-width/2)+Vec3(0,y,0),{0,1,0},{0,0},{0,1},{1,1},{1,0},color);
    }
}
void line(LevelKit& k,Vec3 a,Vec3 b,float width,Vec3 color) {
    Vec3 side=normalize(cross(b-a,Vec3(0,1,0)))*width*.5f;
    k.mesh(MAT_WHITE).addQuad(a-side,a+side,b+side,b-side,{0,1,0},{0,0},{1,0},{1,1},{0,1},color);
}
void goal(LevelKit& k,int side) {
    const float z=side*33.f,back=side*37.f;const Vec3 color=side<0?blue:red;
    const Vec3 net(.30f,.35f,.37f);
    // Round posts have matching conservative capsule/AABB collision. Nets are
    // geometrically open but have a physical rear/side backing, so a scored
    // ball cannot roll out through the stadium while the goal animation plays.
    for(int s:{-1,1}){
        k.cyl(MAT_PAINTED_METAL,{s*7.f,0,z},.16f,5.16f,white,true,16);
        k.tube(MAT_METAL,{s*7.f,5,z},{s*7.f,3.9f,back},.10f,steel);
        k.tube(MAT_METAL,{s*7.f,0,back},{s*7.f,3.9f,back},.10f,steel);
        k.box(MAT_RUBBER,{s*7.f,.46f,z},{.39f,.92f,.39f},color,false);
        k.addCol({s<0?-7.17f:6.97f,0,std::min(z,back)},{s<0?-6.97f:7.17f,5.16f,std::max(z,back)});
    }
    k.tube(MAT_PAINTED_METAL,{-7,5,z},{7,5,z},.16f,white);
    k.addCol({-7.16f,4.84f,z-.16f},{7.16f,5.16f,z+.16f});
    k.addCol({-7.18f,0,back-.12f},{7.18f,4.2f,back+.12f});
    k.tube(MAT_METAL,{-7,3.9f,back},{7,3.9f,back},.10f,steel);
    for(float x=-7;x<7.01f;x+=.55f){
        k.tube(MAT_RUBBER,{x,.1f,back},{x,3.9f,back},.022f,net,false,4);
        k.tube(MAT_RUBBER,{x,5,z},{x,3.9f,back},.022f,net,false,4);
    }
    for(float y=.4f;y<4;y+=.45f){
        k.tube(MAT_RUBBER,{-7,y,back},{7,y,back},.022f,net,false,4);
        for(int s:{-1,1})k.tube(MAT_RUBBER,{s*7.f,y,z},{s*7.f,y,back},.022f,net,false,4);
    }
    for(int s:{-1,1})for(float t=.5f;t<4;t+=.55f)k.tube(MAT_RUBBER,{s*7.f,.1f,z+side*t},{s*7.f,5-1.1f*t/4,z+side*t},.022f,net,false,4);
    k.box(MAT_WHITE,{0,5.65f,z+.1f*side},{15.4f,.7f,.42f},color,false);
    for(int s:{-1,1})k.box(MAT_WHITE,{s*6.6f,5.65f,z-side*.14f},{.15f,.36f,.035f},white,false);
    line(k,{-7,.021f,z},{7,.021f,z},.24f,color);
}
}

void buildKnockoutLevel(Game& g) {
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=0x57AD10u;
    k.plane(MAT_ASPHALT,{0,0,0},112,112,{.35f,.39f,.43f},7,-.04f);
    // Alternating real turf strips, with markings lifted only a few millimetres
    // to avoid z-fighting without introducing collision lips into the field.
    for(int i=0;i<20;i++)k.plane(MAT_GRASS_DIRT,{0,0,-38.f+i*4},80,4,i%2?Vec3(.34f,.98f,.37f):Vec3(.24f,.79f,.27f),5,.002f);
    const Vec3 stripe(.83f,.91f,.84f);
    for(int s:{-1,1}){
        line(k,{s*26.f,.018f,-33},{s*26.f,.018f,33},.15f,stripe);
        line(k,{-26,.018f,s*33.f},{26,.018f,s*33.f},.15f,stripe);
        line(k,{-12,.019f,s*24.f},{12,.019f,s*24.f},.15f,stripe);
        for(int x:{-1,1})line(k,{x*12.f,.019f,s*24.f},{x*12.f,.019f,s*33.f},.15f,stripe);
        line(k,{-8.8f,.020f,s*28.4f},{8.8f,.020f,s*28.4f},.13f,stripe);
        for(int x:{-1,1})line(k,{x*8.8f,.020f,s*28.4f},{x*8.8f,.020f,s*33.f},.13f,stripe);
        k.plane(MAT_WHITE,{0,0,s*26.4f},.22f,.22f,stripe,1,.023f);
        goal(k,s);
    }
    line(k,{-26,.018f,0},{26,.018f,0},.15f,stripe);ring(k,MAT_WHITE,7,.15f,.020f,stripe);
    ring(k,MAT_WHITE,.48f,.13f,.025f,{.95f,.76f,.31f});
    ring(k,MAT_RUBBER,39.35f,.65f,.008f,{.15f,.19f,.22f});

    // A continuous 40m retaining circle keeps the ball in play. Above the
    // rounded lower wall, a visible containment net rises beyond the highest
    // normal blast jump. The bounded ball simulation shares the same radius.
    constexpr int sections=96;
    for(int i=0;i<sections;i++){
        const float a=2*PI*i/sections,b=2*PI*(i+1)/sections,mid=(a+b)*.5f;
        const Vec3 p(std::sin(a),0,std::cos(a)),q(std::sin(b),0,std::cos(b)),out(std::sin(mid),0,std::cos(mid));
        const Vec3 color=out.z<0?blue:red;
        const float chord=2*41.f*std::sin(PI/sections)+.06f;
        const Mat4 m=matTY(out*41.f+Vec3(0,2.1f,0),mid);
        k.boxM(MAT_PAINTED_METAL,m,{chord,4.2f,2.f},{.31f,.37f,.42f},2);
        k.colYawChunks(out*41.f+Vec3(0,13,0),{chord,26,2.f},mid,2,0);
        k.boxM(MAT_WHITE,matTY(out*39.98f+Vec3(0,2.7f,0),mid),{chord-.025f,.72f,.035f},color,1);
        k.boxM(MAT_METAL,matTY(out*39.96f+Vec3(0,.45f,0),mid),{chord-.025f,.64f,.055f},steel,1);
        k.tube(MAT_METAL,p*40.f+Vec3(0,4.2f,0),q*40.f+Vec3(0,4.2f,0),.13f,steel,false,6);
        k.tube(MAT_RUBBER,p*40.5f+Vec3(0,4.2f,0),p*40.5f+Vec3(0,26,0),.040f,{.13f,.17f,.19f},false,4);
        for(float y=7;y<=26;y+=3.4f)k.tube(MAT_RUBBER,p*40.5f+Vec3(0,y,0),q*40.5f+Vec3(0,y,0),.030f,{.13f,.17f,.19f},false,4);
        // Tiered seating is outside collision and play space: repeated colored
        // chairs are batched into the static material mesh, never actors.
        for(int tier=0;tier<6;tier++){
            const float radius=43.8f+tier*1.85f,y=4.3f+tier*1.25f;
            k.boxM(MAT_CONCRETE,matTY(out*radius+Vec3(0,y-.36f,0),mid),{chord*radius/41+.08f,.60f,1.85f},{.46f,.49f,.50f},3);
            for(int seat=0;seat<2;seat++){
                const float angle=mid+(seat?1:-1)*.012f;
                const Vec3 radial(std::sin(angle),0,std::cos(angle));
                const Vec3 seatColor=(i+tier)%7==0?Vec3(.72f,.75f,.72f):color*(.7f+.045f*tier);
                const Mat4 sm=matTY(radial*radius+Vec3(0,y+.06f,0),angle);
                k.boxM(MAT_WHITE,sm,{.62f,.12f,.64f},seatColor,1);
                k.boxM(MAT_WHITE,sm*Mat4::translation({0,.35f,.30f}),{.62f,.64f,.10f},seatColor,1);
            }
        }
    }
    // Side platforms and broad ramps are optional combat routes. Neither
    // narrows the central ball lane or creates a dead end behind the goals.
    for(int s:{-1,1}){
        const float x=s*32.f;
        k.box(MAT_CONCRETE,{x,1.6f,0},{6,3.2f,14},{.42f,.48f,.52f},true,3);
        k.box(MAT_RUBBER,{x,3.205f,0},{6.1f,.04f,14.1f},{.18f,.24f,.27f},false,2);
        for(int end:{-1,1}){
            k.ramp(MAT_CONCRETE,{x,0,end*11.f},{6,0,8},end<0?2:3,3.2f,{.46f,.51f,.52f});
            for(float dx:{-2.8f,2.8f})line(k,{x+dx,.025f,end*15.f},{x+dx,3.225f,end*7.f},.12f,{.94f,.65f,.20f});
            k.box(MAT_PAINTED_METAL,{s*16.f,.75f,end*28.f},{3,1.5f,1.25f},end<0?blue:red,true,1);
        }
    }
    // Eight floodlight masts and an open roof ring frame the stadium without
    // hiding rocket rain or creating a low ceiling over the jump routes.
    for(int i=0;i<8;i++){
        const float a=PI/4*i+PI/8;const Vec3 radial(std::sin(a),0,std::cos(a));
        const Vec3 base=radial*52.f;
        k.tube(MAT_METAL,base,base+Vec3(0,22,0),.32f,steel,false,10);
        k.boxM(MAT_METAL,matTY(base+Vec3(0,22,0),a),{7,2.2f,.7f},steel,2);
        for(int j=0;j<5;j++)k.boxM(MAT_WHITE,matTY(base+Vec3(0,22,0),a)*Mat4::translation({(j-2)*1.25f,0,-.38f}),{.95f,1.55f,.05f},{1.4f,1.35f,1.20f},1);
        const Vec3 hanging=radial*35.f+Vec3(0,15,0);
        k.tube(MAT_METAL,base+Vec3(0,22,0),hanging+Vec3(0,.5f,0),.13f,steel,false,6);
        k.boxM(MAT_METAL,matTY(hanging+Vec3(0,.22f,0),a),{3.6f,.42f,1.1f},steel,1);
        k.boxM(MAT_WHITE,matTY(hanging+Vec3(0,-.02f,0),a),{3.25f,.045f,.85f},{1.2f,1.14f,.98f},1);
        k.lamps.push_back({hanging,{1.0f,.92f,.75f}});
    }
    for(int i=0;i<32;i++){
        const float a=2*PI*i/32,b=2*PI*(i+1)/32;
        Vec3 p(std::sin(a)*55,14,std::cos(a)*55),q(std::sin(b)*55,14,std::cos(b)*55);
        k.tube(MAT_METAL,p,q,.24f,steel,false,8);
        k.tube(MAT_METAL,p+Vec3(0,2,0),q+Vec3(0,2,0),.16f,steel,false,6);
        k.tube(MAT_METAL,p,q+Vec3(0,2,0),.10f,steel,false,6);
    }
    // Scoreboard housings; their lit seven-segment scores are dynamic meshes.
    for(int s:{-1,1}){
        k.box(MAT_METAL,{0,11.6f,s*39.5f},{21,6.4f,1.0f},steel,false,2);
        k.box(MAT_RUBBER,{0,11.6f,s*38.95f},{20.5f,5.9f,.10f},{.04f,.06f,.075f},false,1);
        k.box(MAT_WHITE,{s*4.8f,11.6f,s*38.85f},{.23f,5.4f,.08f},blue,false);
        k.box(MAT_WHITE,{-s*4.8f,11.6f,s*38.85f},{.23f,5.4f,.08f},red,false);
        k.addCol({-10.5f,8.4f,std::min(s*38.85f,s*40.f)},{10.5f,14.8f,std::max(s*38.85f,s*40.f)});
        for(int x:{-1,1})k.tube(MAT_METAL,{x*9.5f,4.2f,s*39.7f},{x*9.5f,8.4f,s*39.7f},.22f,steel,false,8);
    }
    k.finish(g.levelMeshes);
}

void knockoutDefine(MapDef& d) {
    d.key="knockout_stadium";d.name="THUNDERDOME STADIUM";d.build=buildKnockoutLevel;
    d.bounds={-40,-40,40,40};d.modes=MM_TDM|MM_PRACTICE;
    d.light={{.38f,.48f,.60f},.0018f,normalize(Vec3(-.46f,.69f,.40f)),{1.05f,.93f,.78f},{.29f,.35f,.42f},0,false,6,1,18,1};
    d.meta={"amb_highrise_wind_height","thumb_knockout","A circular stadium of rocket jumps, giant-ball goals and nonstop red-versus-blue combat.","stadium|team|ball|rocket-jump"};
    for(int side:{-1,1})for(float x:{-22.f,-11.f,0.f,11.f,22.f}){
        Vec3 p{x,0,side*(std::fabs(x)>20?25.f:23.f)};
        (side<0?d.teamA:d.teamB).push_back(p);d.ffaSpawns.push_back(p);
    }
    d.playerSpawn=d.teamA[2];for(int i=0;i<9;i++)d.lanSpawns[i]=d.ffaSpawns[i];
    PvpRules r;r.knockoutAuthored=true;r.derbyAuthored=true;r.modeMask=(1u<<PVP_KNOCKOUT)|(1u<<PVP_DERBY);   // stadium also hosts DEMOLITION DERBY
    r.dangerRadius=8;r.losRange=60;r.protectTime=1.25f;r.respawnDelay=2;
    r.timeLimit[PVP_KNOCKOUT]=300;r.scoreLimit[PVP_KNOCKOUT]=0;r.timeLimit[PVP_DERBY]=240;r.scoreLimit[PVP_DERBY]=5;
    for(const auto& p:d.teamA)r.team[0].push_back({p,PI});
    for(const auto& p:d.teamB)r.team[1].push_back({p,0});
    for(const auto& p:d.ffaSpawns)r.ffa.push_back({p,p.z<0?PI:0});
    r.fallback=r.ffa;pvpRegisterRules(d.id,r);
}
