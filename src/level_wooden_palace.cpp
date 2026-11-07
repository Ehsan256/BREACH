#include "wooden_palace.h"
#include "level_kit.h"
#include "mapdef.h"
#include <algorithm>

namespace {
const Vec3 stone(.55f,.52f,.45f), oak(.40f,.25f,.14f), darkOak(.19f,.115f,.065f);
const Vec3 boards(.58f,.42f,.26f), plaster(.75f,.70f,.59f), iron(.23f,.25f,.25f);
const Vec3 blue(.17f,.32f,.65f), red(.64f,.16f,.12f);

void palaceStairs(LevelKit& k,const Vec3& foot,int dir) {
    // Thin structural treads are essential for stacked flights. The kit's
    // default solid-to-base steps would fill the headroom above the flight below.
    const Vec3 along(dir==0?1.f:-1.f,0,0);
    const float rise=5.f,riser=rise/WoodenPalace::stairSteps;
    for(int i=1;i<=WoodenPalace::stairSteps;i++) {
        Vec3 p=foot+along*(WoodenPalace::stairTread*(i-.5f));
        p.y=foot.y+i*riser-.17f;
        k.box(MAT_WOOD,p,{WoodenPalace::stairTread,.34f,WoodenPalace::stairWidth},boards,true,1.2f);
        k.box(MAT_METAL,p+Vec3(-along.x*.16f,.176f,0),{.055f,.012f,3.9f},iron,false,1.f);
    }
    Vec3 landing=foot+along*(WoodenPalace::stairRun+WoodenPalace::stairLanding*.5f);
    landing.y=foot.y+rise-.18f;
    k.box(MAT_WOOD,landing,{WoodenPalace::stairLanding,.36f,WoodenPalace::stairWidth},boards,true,1.2f);
    for(int side:{-1,1}) {
        Vec3 a=foot+Vec3(0,.1f,side*1.95f),b=a+along*WoodenPalace::stairRun+Vec3(0,rise,0);
        k.tube(MAT_WOOD,a,b,.11f,darkOak,false,5);
        k.tube(MAT_WOOD,a+Vec3(0,1.1f,0),b+Vec3(0,1.1f,0),.065f,oak,false,6);
        k.tube(MAT_WOOD,b+Vec3(0,1.1f,0),b+along*WoodenPalace::stairLanding+Vec3(0,1.1f,0),.065f,oak,false,6);
        for(int i=0;i<=WoodenPalace::stairSteps;i+=2) {
            Vec3 p=foot+along*(i*WoodenPalace::stairTread)+Vec3(0,i*riser,side*1.95f);
            k.tube(MAT_METAL,p,p+Vec3(0,1.13f,0),.032f,iron,false,6);
        }
    }
    g_stairRecs.push_back({foot,dir,WoodenPalace::stairWidth,rise,WoodenPalace::stairRun,
        WoodenPalace::stairLanding,0,WoodenPalace::stairSteps,WoodenPalace::stairTread});
}

void slab(LevelKit& k,float xa,float xb,float za,float zb,float y) {
    if(xb<=xa||zb<=za)return;
    k.box(MAT_WOOD,{(xa+xb)*.5f,y-.18f,(za+zb)*.5f},{xb-xa,.36f,zb-za},boards,true,1.4f);
}

void upperFloor(LevelKit& k,int team,float y) {
    // Cut only the real staircase footprints. The adjacent gallery returns from
    // each top landing to the next flight, making all four floors traversable.
    float xa=team?42.f:-96.f, xb=team?96.f:-42.f;
    float holeA=team?WoodenPalace::stairEndX:-WoodenPalace::stairFootX;
    float holeB=team?WoodenPalace::stairFootX:-WoodenPalace::stairEndX;
    slab(k,xa,holeA,-46,46,y); slab(k,holeB,xb,-46,46,y);
    slab(k,holeA,holeB,-46,-32,y); slab(k,holeA,holeB,-28,28,y); slab(k,holeA,holeB,32,46,y);
    // Solid gallery guards around the open side of each stairwell; the end
    // landings and the low end of the next flight remain completely open.
    for(int route=0;route<2;route++) {
        const float z=route?30.f:-30.f;
        for(int s:{-1,1}) {
            Vec3 a(holeA,y,z+s*2.08f),b(holeB,y,z+s*2.08f);
            k.railing(a,b,1.08f,iron,true);
        }
    }
}

void timberFacade(LevelKit& k,int team) {
    const float s=WoodenPalace::side(team), front=s*42.f, back=s*96.f;
    for(int floor=0;floor<4;floor++) {
        float y=floor*5.f;
        // Join the fourth-floor walls to the roof rather than leaving a narrow
        // sealed ledge. Besides closing the seam, this avoids a redundant sixth
        // nav surface above the ground doorways (the nav grid stores 5 layers).
        const float wallTop=floor==3?WoodenPalace::roofY:y+4.82f;
        std::vector<Opening> frontOpen;
        if(!floor) {
            for(float z:{-30.f,0.f,30.f}) frontOpen.push_back({z-3.f,z+3.f,y,y+3.7f});
            for(float z:{-15.f,15.f}) frontOpen.push_back({z-2.2f,z+2.2f,y+1.05f,y+3.65f});
        } else for(float z:{-36.f,-24.f,-12.f,0.f,12.f,24.f,36.f})
            frontOpen.push_back({z-2.5f,z+2.5f,y+1.05f,y+3.8f});
        for(const auto& part:palaceStructureLayout())if(part.team==team&&part.kind==PS_WALL&&
            std::fabs(part.center.x-front)<.01f&&std::fabs(part.center.y-(y+1.85f))<.01f)
            frontOpen.push_back({part.center.z-part.size.z*.5f,part.center.z+part.size.z*.5f,y,y+part.size.y});
        k.wall(floor?MAT_WOOD:MAT_CONCRETE,false,front,-46,46,.8f,y,wallTop,
               floor?plaster:stone,frontOpen,2.4f,true,darkOak);
        std::vector<Opening> backOpen;
        if(floor) for(float z:{-36.f,-20.f,20.f,36.f})backOpen.push_back({z-1.6f,z+1.6f,y+1.2f,y+3.65f});
        k.wall(MAT_CONCRETE,false,back,-46,46,.8f,y,wallTop,stone,backOpen,2.5f,true,darkOak);
        for(int edge:{-1,1}) {
            std::vector<Opening> openings;
            for(float x:{50.f,68.f,88.f}) openings.push_back({s*x-1.8f,s*x+1.8f,y+1.05f,y+3.7f});
            // Ground flank entrances make either stairwell reachable from an
            // independent courtyard route; upper floors have firing windows.
            if(!floor)openings.push_back({s*58.f-2.f,s*58.f+2.f,y,y+3.5f});
            for(const auto& part:palaceStructureLayout())if(part.team==team&&part.kind==PS_WALL&&
                std::fabs(part.center.z-edge*46.f)<.01f&&std::fabs(part.center.y-(y+1.85f))<.01f)
                openings.push_back({part.center.x-part.size.x*.5f,part.center.x+part.size.x*.5f,y,y+part.size.y});
            k.wall(MAT_WOOD,true,edge*46.f,std::min(front,back),std::max(front,back),.8f,y,wallTop,plaster,openings,2.2f,true,darkOak);
        }
        for(float z:{-45.f,-40.f,-28.f,-16.f,-4.f,4.f,16.f,28.f,40.f,45.f}) {
            k.box(MAT_WOOD,{front-s*.46f,y+2.4f,z},{.30f,4.8f,.38f},darkOak,false,1.2f);
            // Short diagonal braces live on masonry piers, never over an open window.
            if(std::fabs(z)==40.f||std::fabs(z)==4.f)
                k.tube(MAT_WOOD,{front-s*.48f,y+.5f,z-.9f},{front-s*.48f,y+2.f,z+.9f},.12f,oak,false,4);
        }
        k.box(MAT_WOOD,{front-s*.48f,y+4.65f,0},{.34f,.32f,92.f},darkOak,false,1.3f);
        for(int edge:{-1,1}) {
            k.box(MAT_WOOD,{s*69.f,y+4.65f,edge*46.43f},{54.f,.30f,.3f},darkOak,false,1.4f);
            for(float x:{44.f,58.f,77.f,94.f})k.box(MAT_WOOD,{s*x,y+2.4f,edge*46.44f},{.35f,4.8f,.3f},darkOak,false,1.3f);
        }
        if(floor) for(float z:{-36.f,-24.f,-12.f,0.f,12.f,24.f,36.f}) {
            // Recessed sill and split oak shutters frame a genuinely open aperture.
            k.box(MAT_WOOD,{front-s*.12f,y+1.02f,z},{1.1f,.14f,5.3f},oak,false,1.f);
            for(int edge:{-1,1})k.box(MAT_WOOD,{front-s*.65f,y+2.35f,z+edge*3.05f},{.2f,2.6f,.9f},boards,false,1.f);
        }
    }
    // Structural edge beams frame a destructible, tiled oak roof. The runtime
    // supplies both its visible deck and its matching removable collision.
    for(float z:{-47.15f,47.15f})k.box(MAT_WOOD,{s*69,20.2f,z},{56.5f,.8f,.35f},darkOak,true,1.2f);
    for(float x:{40.9f,97.1f})k.box(MAT_WOOD,{s*x,20.2f,0},{.35f,.8f,94.6f},darkOak,true,1.2f);
    // Team heraldry and carved entry frames give each palace a recognizable side.
    for(float z:{-42.f,42.f}) {
        k.box(MAT_WOOD,{front-s*.6f,9.f,z},{.28f,5.f,2.4f},team?red:blue,false,1.f);
        k.box(MAT_METAL,{front-s*.8f,11.5f,z},{.18f,.12f,2.9f},iron,false,1.f);
    }
    for(float z:{-30.f,0.f,30.f}) {
        for(int edge:{-1,1})k.box(MAT_WOOD,{front-s*.55f,2.f,z+edge*3.3f},{.65f,4.f,.42f},oak,true,1.f);
        k.box(MAT_WOOD,{front-s*.55f,4.05f,z},{.8f,.38f,7.1f},darkOak,false,1.f);
    }
}

void interior(LevelKit& k,int team) {
    float s=WoodenPalace::side(team); Vec3 herald=team?red:blue;
    k.box(MAT_CONCRETE,{s*69.f,-.28f,0},{54.f,.56f,92.f},stone,true,3.f);
    for(int floor=0;floor<4;floor++) {
        float y=floor*5.f;
        if(floor)upperFloor(k,team,y);
        // Rear sanctuary: ground spawn room has two shielded side exits. On the
        // fourth floor the flag room has two separated doors and two approaches.
        std::vector<Opening> rearDoors;
        if(floor)rearDoors={{-10.f,-5.f,y,y+3.3f},{5.f,10.f,y,y+3.3f}};
        k.wall(MAT_WOOD,false,s*82.f,-12,12,.42f,y,y+4.5f,oak,rearDoors,1.4f,true,darkOak);
        for(int edge:{-1,1}) {
            float a=std::min(s*95.6f,s*82.f),b=std::max(s*95.6f,s*82.f);
            k.wall(MAT_WOOD,true,edge*12.f,a,b,.4f,y,y+4.5f,oak,{{s*89.f-2.5f,s*89.f+2.5f,y,y+3.3f}},1.4f,true,darkOak);
        }
        k.wall(MAT_WOOD,false,s*61.f,-23,23,.4f,y,y+3.7f,boards,
               {{-15,-10,y,y+3.2f},{-9.25f,-3.75f,y,y+3.7f},{-3,3,y,y+3.2f},
                {3.75f,9.25f,y,y+3.7f},{10,15,y,y+3.2f}},1.6f,true,darkOak);
        for(float x:{50.f,83.f})for(float z:{-39.f,-20.f,20.f,39.f}) {
            k.box(MAT_WOOD,{s*x,y+2.3f,z},{.5f,4.6f,.5f},darkOak,true,1.3f);
            k.box(MAT_CONCRETE,{s*x,y+.12f,z},{.85f,.24f,.85f},stone,true,1.f);
        }
        // Overhead structure is above standing head height, not invisible cover.
        for(float z:{-20.f,0.f,20.f})k.box(MAT_WOOD,{s*69.f,y+4.37f,z},{53.f,.3f,.4f},darkOak,false,1.3f);
        // Wooden barricades, benches and crates are runtime destructibles.
        // Floor-level heraldic runner keeps both teams and return routes legible.
        k.plane(MAT_WHITE,{s*87.f,y,0},8.f,18.f,herald*.62f,1.f,y+.018f);
        for(float z:{-22.f,22.f}) {
            k.lamps.push_back({{s*69.f,y+3.6f,z},{1.f,.78f,.48f}});
            k.box(MAT_METAL,{s*69.f,y+4.07f,z},{.35f,.45f,.35f},iron,false,1.f);
            k.box(MAT_WHITE,{s*69.f,y+3.8f,z},{.26f,.24f,.26f},{1.f,.8f,.48f},false,1.f);
        }
        if(floor<3)for(int route=0;route<2;route++) {
            Vec3 foot=WoodenPalace::stairFoot(team,route,floor);
            palaceStairs(k,foot,team?1:0);
            // Pale approach stripes make the two ascent routes readable in combat.
            k.plane(MAT_WHITE,{s*79.f,y,foot.z},1.2f,3.f,herald,1.f,y+.025f);
        }
    }
}

void courtyardShelter(LevelKit& k,const Vec3& foot) {
    // Solid end walls face both castles. Wide side entrances and interior
    // baffles give runners a sheltered pocket without sealing the assault lane.
    k.plane(MAT_CONCRETE,foot,12.f,10.f,stone,2.f,.026f);
    for(int edge:{-1,1}) {
        k.box(MAT_CONCRETE,foot+Vec3(edge*5.25f,1.6f,0),{.5f,3.2f,9.f},stone,true,2.f);
        k.wall(MAT_CONCRETE,true,foot.z+edge*4.25f,foot.x-5.5f,foot.x+5.5f,.5f,0,3.2f,stone,
               {{foot.x-1.7f,foot.x+1.7f,0,2.7f}},2.f,true,darkOak);
        k.box(MAT_CONCRETE,foot+Vec3(0,1.375f,edge*2.4f),{4.2f,2.75f,.55f},stone,true,2.f);
        k.box(MAT_CONCRETE,foot+Vec3(0,2.82f,edge*2.4f),{4.4f,.14f,.7f},plaster,true,1.5f);
        for(int corner:{-1,1})
            k.box(MAT_CONCRETE,foot+Vec3(corner*5.25f,1.6f,edge*4.25f),{.7f,3.2f,.7f},stone,true,2.f);
        k.box(MAT_WOOD,foot+Vec3(0,3.07f,edge*4.35f),{11.4f,.26f,.3f},darkOak,false,1.3f);
    }
    // A real collision roof, not a visual canopy: overhead windows and aerial
    // bombardment must use the same shelter as the visible timber deck.
    k.box(MAT_WOOD,foot+Vec3(0,3.4f,0),{12.f,.4f,10.f},darkOak,true,1.4f);
    for(int board=-7;board<=7;board++)
        k.box(MAT_WOOD,foot+Vec3(board*.78f,3.61f,0),{.74f,.04f,9.8f},oak*(board%3?1.f:1.12f),false,1.3f);
}

void courtyardCorner(LevelKit& k,const Vec3& foot,int side) {
    // Standing-height masonry casts useful cover even from the fourth floor
    // when a player stays close behind it. The short return protects a flank.
    const float edge=foot.z<0?-1.f:1.f;
    k.box(MAT_CONCRETE,foot+Vec3(0,1.4f,0),{1.1f,2.8f,7.f},stone,true,2.f);
    k.box(MAT_CONCRETE,foot+Vec3(0,2.88f,0),{1.35f,.16f,7.3f},plaster,true,1.5f);
    k.box(MAT_CONCRETE,foot+Vec3(side*2.f,1.4f,edge*3.f),{4.8f,2.8f,.9f},stone,true,2.f);
    k.box(MAT_CONCRETE,foot+Vec3(side*2.f,2.88f,edge*3.f),{5.f,.16f,1.15f},plaster,true,1.5f);
}

// Protected courtyard routes use shallow masonry barrel vaults. Their flat
// upper coping remains below first-floor windows; the curved soffit gives the
// player a recognizable covered passage instead of a box with a low ceiling.
void serviceVaultUv(LevelKit& k,size_t first,bool alongX,float fixed,float half,float scale) {
    auto& vertices=k.mb[MAT_CONCRETE].vertices;
    for(size_t i=first;i<vertices.size();i++) {
        auto& v=vertices[i];const Vec3& p=v.pos;const Vec3& n=v.normal;
        if(n.y<-.001f) {
            const float across=alongX?fixed-p.z:p.x-fixed;
            v.uv={half*std::asin(clampf(across/half,-1.f,1.f))/scale,(alongX?p.x:p.z)/scale};
        } else v.uv=std::fabs(n.y)>.5f?Vec2(p.x/scale,-p.z/scale):
            std::fabs(n.z)>.5f?Vec2((n.z>0?p.x:-p.x)/scale,p.y/scale):Vec2((n.x>0?-p.z:p.z)/scale,p.y/scale);
    }
}

void serviceVault(LevelKit& k,bool alongX,float fixed,float a,float b,float half,float rise,float top) {
    const float center=(a+b)*.5f;
    const Mat4 frame=matTY(alongX?Vec3(center,0,fixed):Vec3(fixed,0,center),alongX?PI*.5f:0.f);
    const int slices=64;
    for(int i=0;i<slices;i++) {
        const float t0=-PI*.5f+PI*i/slices,t1=-PI*.5f+PI*(i+1)/slices;
        const float q0=half*std::sin(t0),q1=half*std::sin(t1);
        const float y0=3.3f+rise*std::cos(t0),y1=3.3f+rise*std::cos(t1);
        const size_t first=k.mb[MAT_CONCRETE].vertices.size();
        k.prism(MAT_CONCRETE,frame,{{q0,y0},{q1,y1},{q1,top},{q0,top}},b-a,stone*.92f,1.7f);
        // A prism normally restarts its texture on every strip. Use one shared
        // arch coordinate and world-length coordinate for continuous masonry.
        serviceVaultUv(k,first,alongX,fixed,half,1.7f);
        // A 64-strip conservative hull follows the visible arch to within 5cm.
        // Both overhead strike rays and ordinary bullets meet actual masonry.
        Vec3 p0=frame.transformPoint({q0,std::min(y0,y1),-(b-a)*.5f});
        Vec3 p1=frame.transformPoint({q1,top,(b-a)*.5f});
        k.col.push_back({minv(p0,p1),maxv(p0,p1),MAT_CONCRETE});
    }
    // A half-metre shoulder joins the wall to the curved shell without cracks.
    for(int edge:{-1,1}) {
        Vec3 p=alongX?Vec3(center,(3.3f+top)*.5f,fixed+edge*(half+.25f)):
            Vec3(fixed+edge*(half+.25f),(3.3f+top)*.5f,center);
        k.box(MAT_CONCRETE,p,alongX?Vec3(b-a,top-3.3f,.5f):Vec3(.5f,top-3.3f,b-a),stone,true,1.8f);
    }
}

void serviceRib(LevelKit& k,bool alongX,float fixed,float at,float half,float rise) {
    const Mat4 frame=matTY(alongX?Vec3(at,0,fixed):Vec3(fixed,0,at),alongX?PI*.5f:0.f);
    // Shallow voussoirs sit on the soffit, inside the same conservative roof
    // collision. Their contrast and mortar joints outline the vault rhythm.
    for(int i=0;i<20;i++) {
        const float a0=-PI*.5f+PI*i/20.f,a1=-PI*.5f+PI*(i+1)/20.f;
        const float q0=half*std::sin(a0),q1=half*std::sin(a1);
        const float y0=std::max(3.3f,3.3f+rise*std::cos(a0)-.012f);
        const float y1=std::max(3.3f,3.3f+rise*std::cos(a1)-.012f);
        const size_t first=k.mb[MAT_CONCRETE].vertices.size();
        k.prism(MAT_CONCRETE,frame,{{q0,y0},{q1,y1},{q1,y1+.11f},{q0,y0+.11f}},.29f,
            plaster*(i%2?.85f:.92f),.8f);
        serviceVaultUv(k,first,alongX,fixed,half,.8f);
    }
}

void serviceLantern(LevelKit& k,Vec3 p,float anchorY=4.35f) {
    const Vec3 warm(1.f,.69f,.35f);
    k.box(MAT_METAL,p+Vec3(0,.26f,0),{.34f,.10f,.34f},iron,false,.5f);
    k.box(MAT_METAL,p-Vec3(0,.25f,0),{.30f,.08f,.30f},iron,false,.5f);
    k.box(MAT_WHITE,p,{.22f,.39f,.22f},warm*2.4f,false,.6f);
    for(int x:{-1,1})for(int z:{-1,1})
        k.tube(MAT_METAL,p+Vec3(x*.13f,-.25f,z*.13f),p+Vec3(x*.13f,.26f,z*.13f),.017f,iron,false,5);
    k.tube(MAT_METAL,p+Vec3(0,.3f,0),{p.x,anchorY,p.z},.035f,iron,false,6);
    k.lamps.push_back({p,warm*.82f});
    k.glowPool({p.x,.025f,p.z},3.2f,warm*.16f,16);
    k.glowHalo(p,.30f,warm*.16f);
}

void serviceGrate(LevelKit& k,Vec3 p,bool alongX,float width,float length) {
    k.box(MAT_METAL,p,alongX?Vec3(length,.018f,width):Vec3(width,.018f,length),iron*.55f,false,.6f);
    const int count=std::max(2,(int)(length/.19f));
    for(int i=0;i<count;i++) {
        const float v=-length*.5f+(i+.5f)*length/count;
        Vec3 q=p+(alongX?Vec3(v,.013f,0):Vec3(0,.013f,v));
        k.box(MAT_METAL,q,alongX?Vec3(.045f,.018f,width):Vec3(width,.018f,.045f),iron*1.5f,false,.5f);
    }
}

void coveredCourtyard(LevelKit& k) {
    constexpr float end=42.35f,half=3.6f,wall=3.85f;
    // Both long routes are mirror images, including cover and side exits.
    for(int route:{-1,1}) {
        const float z=route*30.f;
        // Castle floors begin at x=+/-42; meet them instead of laying a second
        // coplanar surface over their entry strips.
        k.box(MAT_CONCRETE,{0,-.12f,z},{84.f,.24f,8.2f},stone*.86f,true,1.9f);
        for(int edge:{-1,1}) {
            std::vector<Opening> exits;
            if(edge==route)exits={{-11.8f,-8.2f,0,3.3f},{8.2f,11.8f,0,3.3f}};
            else exits={{-4.f,4.f,0,3.3f}};
            k.wall(MAT_CONCRETE,true,z+edge*wall,-end,end,.5f,0,3.3f,stone,exits,1.9f,false);
            // The continuous coping and recessed lower course articulate the
            // masonry without adding protrusions in a doorway or flank route.
            for(float y:{.18f,1.10f,2.15f}) {
                const float visible=z+edge*3.593f;
                float cursor=-end;
                for(const Opening& o:exits) {
                    if(o.a>cursor)k.box(MAT_CONCRETE,{(cursor+o.a)*.5f,y,visible},{o.a-cursor,.035f,.025f},stone*.74f,false,1.f);
                    cursor=o.b;
                }
                if(cursor<end)k.box(MAT_CONCRETE,{(cursor+end)*.5f,y,visible},{end-cursor,.035f,.025f},stone*.74f,false,1.f);
            }
        }
        serviceVault(k,true,z,-end,end,half,.85f,4.4f);
        for(float x:{-38.f,-30.f,-14.f,0.f,14.f,30.f,38.f})serviceRib(k,true,z,x,half,.85f);
        // Each baffle reaches just across the old centerline. The opposite side
        // retains a 3.45m clear gap, so squads can pass without a jump or squeeze.
        for(int side:{-1,1}) {
            const float x=side*22.f,offset=side*route*1.725f;
            k.box(MAT_CONCRETE,{x,1.65f,z+offset},{.65f,3.3f,3.75f},stone*.94f,true,1.6f);
            k.box(MAT_CONCRETE,{x,3.31f,z+offset},{.75f,.06f,3.85f},plaster*.86f,false,1.f);
            k.box(MAT_WHITE,{x-side*.335f,1.65f,z+offset},{.018f,.16f,2.6f},(side<0?blue:red)*.68f,false,1.f);
        }
        for(float x:{-34.f,-14.f,14.f,34.f}) {
            serviceLantern(k,{x,2.65f,z-route*3.35f});
            const Vec3 herald=x<0?blue:red;
            // Inlaid route markers are flush with the floor and remain useful
            // after a player turns around while carrying the enemy flag.
            for(float dx:{-.42f,0.f,.42f})
                k.box(MAT_WHITE,{x+dx,.018f,z+route*2.8f},{.17f,.016f,.7f},herald*.68f,false,.6f);
        }
        for(float x:{-37.f,-6.f,6.f,37.f})serviceGrate(k,{x,.015f,z},false,1.2f,5.4f);

        for(float x:{-10.f,10.f}) {
            // The main shell already roofs/floors the threshold through34.1m.
            const float a=route>0?34.1f:-40.5f,b=route>0?40.5f:-34.1f;
            k.box(MAT_CONCRETE,{x,-.12f,(a+b)*.5f},{4.6f,.24f,b-a},stone*.86f,true,1.6f);
            for(int edge:{-1,1})k.box(MAT_CONCRETE,{x+edge*2.05f,1.65f,(a+b)*.5f},
                {.5f,3.3f,b-a},stone,true,1.7f);
            serviceVault(k,false,x,a,b,1.8f,.45f,4.1f);
            serviceRib(k,false,x,route*39.5f,1.8f,.45f);
            serviceLantern(k,{x,2.7f,route*39.f},3.95f);
            serviceGrate(k,{x,.015f,route*40.1f},true,.6f,3.2f);
            for(int edge:{-1,1})k.box(MAT_CONCRETE,{x+edge*2.07f,1.7f,route*40.3f},
                {.58f,3.4f,.36f},plaster*.82f,true,1.f);
        }
    }

    // A broad covered cross-link lets attackers switch lanes out of sight of
    // the opposing sniper galleries. Its center expands into a dry cistern hall.
    for(int endSign:{-1,1}) {
        // Join the lane and chamber envelopes edge-to-edge. The union is the
        // same covered route, with no coincident floor or flat roof-cap faces.
        const float a=endSign<0?-25.9f:7.5f,b=endSign<0?-7.5f:25.9f;
        k.box(MAT_CONCRETE,{0,-.12f,(a+b)*.5f},{9.f,.24f,b-a},stone*.86f,true,1.8f);
        for(int edge:{-1,1})k.box(MAT_CONCRETE,{edge*4.25f,1.65f,(a+b)*.5f},{.5f,3.3f,b-a},stone,true,1.9f);
        serviceVault(k,false,0,a,b,4.f,.85f,4.4f);
    }
    for(float z:{-23.f,-15.f,15.f,23.f}) {
        serviceRib(k,false,0,z,4.f,.85f);
        for(int edge:{-1,1})serviceLantern(k,{edge*3.72f,2.65f,z});
    }
    k.box(MAT_CONCRETE,{0,-.14f,0},{15.f,.28f,15.f},stone*.85f,true,1.8f);
    for(int edge:{-1,1}) {
        // These are end walls across the barrel vault, so their solid shoulders
        // must meet the crown as well as the springline. Stop inside the roof
        // cap to close sky gaps without a coplanar top surface; retain the full
        // 8m-wide, 3.3m-high doorway and all existing walking routes.
        k.wall(MAT_CONCRETE,true,edge*7.25f,-7.5f,7.5f,.5f,0,4.38f,stone,
            {{-4.f,4.f,0,3.3f}},1.8f,false);
        k.wall(MAT_CONCRETE,false,edge*7.25f,-7.f,7.f,.5f,0,3.3f,stone,
            {{-1.9f,1.9f,0,3.3f}},1.8f,false);
    }
    serviceVault(k,false,0,-7.5f,7.5f,7.f,.85f,4.4f);
    for(float z:{-5.3f,0.f,5.3f})serviceRib(k,false,0,z,7.f,.85f);
    for(int side:{-1,1})for(int end:{-1,1}) {
        serviceLantern(k,{side*5.6f,2.65f,end*5.6f});
        // Small dry cistern recesses flank a completely clear central crossing.
        k.box(MAT_CONCRETE,{side*6.25f,.36f,end*4.65f},{1.15f,.72f,2.2f},plaster*.76f,true,1.f);
        serviceGrate(k,{side*6.25f,.73f,end*4.65f},false,.86f,1.8f);
    }
    serviceGrate(k,{0,.015f,0},true,2.1f,3.5f);
    // The old fountain's low ornament now sits above the hall. Its highest point
    // is 4.95m, below every first-floor firing window (sill6.05m).
    k.cyl(MAT_CONCRETE,{0,4.4f,0},3.3f,.20f,stone,true,12,1.6f);
    k.cyl(MAT_CONCRETE,{0,4.6f,0},2.4f,.18f,plaster,true,12,1.3f);
    k.cyl(MAT_CONCRETE,{0,4.78f,0},.65f,.17f,stone,true,12,1.f);
}

void courtyard(LevelKit& k) {
    k.box(MAT_GROUND,{0,-.46f,0},{210.f,.9f,158.f},{.37f,.39f,.29f},true,4.f);
    for(float z:{-57.f,57.f})k.plane(MAT_CONCRETE,{0,0,z},205.f,9.f,{.52f,.50f,.43f},2.5f,.015f);
    // Outdoor paving stops at the new stone thresholds rather than bleeding
    // through interior floors and their flush drainage grates.
    for(int side:{-1,1}) {
        k.plane(MAT_CONCRETE,{side*55.f,0,0},95.f,9.f,{.52f,.50f,.43f},2.5f,.015f);
        k.plane(MAT_CONCRETE,{0,0,side*55.55f},10.f,42.9f,{.52f,.50f,.43f},2.5f,.02f);
    }
    for(float x:{-29.f,29.f}) {
        k.plane(MAT_CONCRETE,{x,0,0},6.f,51.8f,{.45f,.43f,.36f},2.f,.022f);
        for(int side:{-1,1})k.plane(MAT_CONCRETE,{x,0,side*53.3f},6.f,38.4f,{.45f,.43f,.36f},2.f,.022f);
    }
    // Outer gardens remain exposed. The former inner return walls at z=+/-22
    // overlapped the new protected corridors and are intentionally removed.
    for(int side:{-1,1})for(float z:{-43.f,43.f}) {
        float x=side*18.f;
        k.box(MAT_CONCRETE,{x,.62f,z},{9.f,1.24f,1.4f},stone,true,2.f);
        k.box(MAT_CONCRETE,{x,1.29f,z},{9.4f,.13f,1.8f},plaster,false,1.5f);
        k.box(MAT_CONCRETE,{x-side*4.2f,.65f,z+2.8f},{.9f,1.3f,5.3f},stone,true,2.f);
        k.bush({x,.6f,z+1.6f},1.3f,{.26f,.30f,.16f});
    }
    coveredCourtyard(k);
    // Keep the vaulted lanes, cistern and sallyports intact. Extra hiding
    // pockets live in the outer gardens and beside the central castle doors;
    // the open midfield, castle thresholds and optional hazards stay clear.
    for(int side:{-1,1}) {
        for(float z:{-55.f,55.f})courtyardShelter(k,{side*24.f,0,z});
        courtyardShelter(k,{side*33.f,0,0});
        for(float z:{-49.f,-15.f,15.f,49.f})courtyardCorner(k,{side*11.f,0,z},side);
    }
    for(int side:{-1,1})for(float z:{-61.f,61.f}) {
        k.lampPost({side*33.f,0,z-8.f},5.f,{1.f,.86f,.62f},false);
    }
    // Boundary stone and squared watchtowers enclose the huge play area.
    for(int side:{-1,1}) {
        k.box(MAT_CONCRETE,{side*103.5f,2.f,0},{1.f,4.f,156.f},stone,true,3.f);
        k.box(MAT_CONCRETE,{0,2.f,side*77.5f},{208.f,4.f,1.f},stone,true,3.f);
        for(float z=-73.f;z<=73.f;z+=8.f)k.box(MAT_CONCRETE,{side*103.5f,4.45f,z},{1.4f,.9f,2.f},stone,true,1.8f);
        for(float x=-96.f;x<=96.f;x+=8.f)k.box(MAT_CONCRETE,{x,4.45f,side*77.5f},{2.f,.9f,1.4f},stone,true,1.8f);
        for(int edge:{-1,1}) {
            Vec3 c(side*99.6f,5.f,edge*72.7f);
            k.box(MAT_CONCRETE,c,{6.5f,10.f,6.5f},stone,true,2.f);
            k.box(MAT_WOOD,c+Vec3(0,5.2f,0),{7.2f,.4f,7.2f},darkOak,false,1.f);
            k.prism(MAT_WOOD,Mat4::translation(c+Vec3(0,5.4f,0)),{{-4,0},{4,0},{0,3}},8.f,oak,1.2f);
        }
    }
}
}

int woodenPalaceMapId() { const MapDef* d=mapDefByKey("wooden_palace");return d?d->id:-1; }

void woodenPalaceDefine(MapDef& d) {
    d.key="wooden_palace";d.name="WOODEN PALACE";d.build=buildWoodenPalaceLevel;
    d.bounds={WoodenPalace::minX,WoodenPalace::minZ,WoodenPalace::maxX,WoodenPalace::maxZ};
    d.light={{.64f,.67f,.66f},.0022f,normalize(Vec3(-.45f,.72f,.40f)),
             {1.15f,1.05f,.86f},{.38f,.40f,.42f},0,false,8,1.f,11.f,1.2f};
    d.meta={"amb_street_wind_distant_fire","thumb_wooden_palace",
        "Twin four-storey palaces, vaulted assault tunnels, a cistern junction and cover-lined sniper gardens.","large|vertical|castle|courtyard|covered-routes"};
    d.modes=MM_COOP_ALL|MM_TDM|MM_FFA|MM_DOM;
    for(int team=0;team<2;team++)for(float x:{87.f,92.f})for(float z:{-7.f,-2.5f,2.5f,7.f})
        (team?d.teamB:d.teamA).push_back({WoodenPalace::side(team)*x,0,z});
    d.playerSpawn=d.teamA.front();
    for(int i=0;i<9;i++)d.lanSpawns[i]=i%2?d.teamB[i/2]:d.teamA[i/2];
    // The first twelve are ground-accessible survival spawn points; FFA also
    // receives upper-floor candidates to make the complete palace useful.
    d.ffaSpawns={{-35,0,-66},{35,0,66},{-35,0,66},{35,0,-66},{-55,0,-38},{55,0,38},
                 {-55,0,38},{55,0,-38},{-87,0,20},{87,0,-20},{-8,0,-66},{8,0,66}};
    for(int team=0;team<2;team++)for(int floor=1;floor<4;floor++)for(float z:{-40.f,40.f})
        d.ffaSpawns.push_back({WoodenPalace::side(team)*79.f,floor*5.f,z});
    d.domPoints={{-53,0,0},{0,0,-12},{53,0,0}};
    PvpRules r;r.modeMask=(1u<<PVP_COUNT)-1u;r.dangerRadius=12.f;r.losRange=120.f;
    for(auto& p:d.teamA)r.team[0].push_back({p,-PI*.5f});
    for(auto& p:d.teamB)r.team[1].push_back({p,PI*.5f});
    for(auto& p:d.ffaSpawns){r.ffa.push_back({p,p.x<0?-PI*.5f:PI*.5f});r.fallback.push_back(r.ffa.back());}
    for(int i=0;i<3;i++)r.points.push_back({d.domPoints[i],4.f,char('A'+i)});
    r.sites={{{-53,0,-15},4.f,'A'},{{53,0,15},4.f,'B'}};
    r.castleAuthored=true;
    for(int team=0;team<2;team++) {
        r.castleFlag[team]=WoodenPalace::flag(team);
        r.castleHomeMin[team]={team?42.f:-96.f,0,-46};
        r.castleHomeMax[team]={team?96.f:-42.f,19,46};
    }
    pvpRegisterRules(d.id,r);
}

void buildWoodenPalaceLevel(Game& g) {
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=0x50414c41u;
    courtyard(k);
    for(int team=0;team<2;team++){interior(k,team);timberFacade(k,team);}
    g.trav.addSafetyFloor(-105,-79,105,79,-.48f);
    k.finish(g.levelMeshes);
    k.finishGlow(g.glowMesh);
    logLine("[wooden-palace] 208x156m, two four-floor castles, vaulted tunnels, 6 courtyard shelters, 8 stone corners, %d stair flights, %d colliders",(int)g_stairRecs.size(),(int)g.colliders.size());
}
