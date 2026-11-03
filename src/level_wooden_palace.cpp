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
    // The roof collider spans every stairwell and room; decorative pitched
    // shingles sit above it. There are no unprotected holes above the flags.
    k.box(MAT_WOOD,{s*69.f,20.2f,0},{55.6f,.6f,93.6f},darkOak,true,1.2f);
    k.prism(MAT_WOOD,Mat4::translation({s*69.f,20.5f,0}),{{-29.f,0},{29.f,0},{0,5.2f}},96.f,oak*.8f,1.5f);
    for(float z=-47.f;z<=47.f;z+=5.9f) {
        k.tube(MAT_WOOD,{s*69.f-29.f,20.55f,z},{s*69.f,25.75f,z},.16f,darkOak,false,5);
        k.tube(MAT_WOOD,{s*69.f,25.75f,z},{s*69.f+29.f,20.55f,z},.16f,darkOak,false,5);
    }
    k.tube(MAT_WOOD,{s*69.f,25.76f,-48.f},{s*69.f,25.76f,48.f},.24f,darkOak,false,6);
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
               {{-15,-10,y,y+3.2f},{-3,3,y,y+3.2f},{10,15,y,y+3.2f}},1.6f,true,darkOak);
        for(float x:{50.f,83.f})for(float z:{-39.f,-20.f,20.f,39.f}) {
            k.box(MAT_WOOD,{s*x,y+2.3f,z},{.5f,4.6f,.5f},darkOak,true,1.3f);
            k.box(MAT_CONCRETE,{s*x,y+.12f,z},{.85f,.24f,.85f},stone,true,1.f);
        }
        // Overhead structure is above standing head height, not invisible cover.
        for(float z:{-20.f,0.f,20.f})k.box(MAT_WOOD,{s*69.f,y+4.37f,z},{53.f,.3f,.4f},darkOak,false,1.3f);
        for(float z:{-38.f,38.f}) {
            for(float offset:{-.85f,.85f})k.crate({s*87.f+offset,y+.8f,z},1.6f,0,true);
            k.box(MAT_WOOD,{s*55.f,y+.58f,z},{4.5f,1.16f,1.2f},oak,true,1.5f);
            k.box(MAT_WOOD,{s*55.f,y+1.22f,z},{4.8f,.13f,1.5f},boards,false,1.2f);
        }
        for(float z:{-7.f,7.f}) {
            k.box(MAT_WOOD,{s*53.f,y+.64f,z},{4.f,1.28f,1.1f},darkOak,true,1.4f);
            k.box(MAT_WOOD,{s*71.f,y+.9f,z},{1.1f,1.8f,4.f},boards,true,1.3f);
        }
        for(float z:{-24.f,24.f}) {
            k.box(MAT_WOOD,{s*45.1f,y+.46f,z},{1.f,.92f,4.4f},boards,true,1.f);
            k.box(MAT_METAL,{s*45.1f,y+.95f,z},{1.1f,.06f,4.5f},iron,false,1.f);
        }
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

void courtyard(LevelKit& k) {
    k.box(MAT_GROUND,{0,-.46f,0},{210.f,.9f,158.f},{.37f,.39f,.29f},true,4.f);
    for(float z:{-57.f,0.f,57.f})k.plane(MAT_CONCRETE,{0,0,z},205.f,9.f,{.52f,.50f,.43f},2.5f,.015f);
    k.plane(MAT_CONCRETE,{0,0,0},10.f,154.f,{.52f,.50f,.43f},2.5f,.02f);
    for(float x:{-29.f,29.f})k.plane(MAT_CONCRETE,{x,0,0},6.f,145.f,{.45f,.43f,.36f},2.f,.022f);
    // Low broken garden walls leave three broad assault routes and exposed air
    // support space; upper windows can still fire over every courtyard obstacle.
    for(int side:{-1,1})for(float z:{-43.f,-22.f,22.f,43.f}) {
        float x=side*18.f;
        k.box(MAT_CONCRETE,{x,.62f,z},{9.f,1.24f,1.4f},stone,true,2.f);
        k.box(MAT_CONCRETE,{x,1.29f,z},{9.4f,.13f,1.8f},plaster,false,1.5f);
        k.box(MAT_CONCRETE,{x-side*4.2f,.65f,z+2.8f},{.9f,1.3f,5.3f},stone,true,2.f);
        k.bush({x,.6f,z+1.6f},1.3f,{.26f,.30f,.16f});
    }
    // Octagonal dry fountain, with a solid plinth (no accidental water pit).
    k.cyl(MAT_CONCRETE,{0,0,0},5.3f,.55f,stone,true,8,2.f);
    k.cyl(MAT_CONCRETE,{0,.55f,0},3.6f,.55f,plaster,true,8,2.f);
    k.cyl(MAT_CONCRETE,{0,1.1f,0},.85f,1.25f,stone,true,8,1.f);
    for(int side:{-1,1})for(float z:{-61.f,61.f}) {
        for(float offset:{-1.45f,0.f,1.45f})k.crate({side*15.f+offset,.7f,z},1.4f,0,true);
        k.crate({side*35.f,1.f,z+3.f},2.f,0,true);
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
        "Two four-storey oak palaces, sniper galleries, twin stairwells and a vast exposed courtyard.","large|vertical|castle|courtyard"};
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
    logLine("[wooden-palace] 208x156m, two four-floor castles, %d stair flights, %d colliders",(int)g_stairRecs.size(),(int)g.colliders.size());
}
