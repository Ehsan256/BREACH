#include "level_kit.h"
#include "world_war.h"
#include <cmath>

namespace {
const Vec3 stone(.57f,.53f,.45f),trim(.69f,.65f,.55f),slate(.23f,.26f,.27f),timber(.27f,.19f,.12f);
// Open ground-floor shells provide cross streets and flank routes. Upper windows
// are dressed recesses; only the church balcony is an accessible elevated perch.
void house(LevelKit& k,float x,float z,Vec3 plaster,bool ruined){
    float a=x-5,b=x+5,c=z-6,d=z+6;
    k.houseShell(a,c,b,d,6.5f,.42f,plaster,{
        {0,x-1.4f,x+1.4f,0,2.8f},{1,x-1.4f,x+1.4f,0,2.8f},
        {2,z-1.3f,z+1.3f,0,2.8f},{3,z-1.3f,z+1.3f,0,2.8f}},false);
    k.box(MAT_CONCRETE,{x,3.2f,z},{9.2f,.22f,11.2f},stone);
    // Four facades: stone lintels, timber shutters, inset dark glass, drainpipes.
    for(int side:{-1,1})for(int i:{-1,1}){
        float wx=x+i*2.7f,wz=z+side*6.23f;
        k.box(MAT_WHITE,{wx,4.7f,wz},{1.55f,1.7f,.13f},trim,false);
        k.box(MAT_METAL,{wx,4.7f,wz+side*.08f},{1.25f,1.42f,.08f},{.065f,.08f,.08f},false);
        k.box(MAT_WOOD,{wx,4.7f,wz+side*.13f},{.055f,1.45f,.06f},timber,false);
        k.box(MAT_WOOD,{wx,4.7f,wz+side*.13f},{1.25f,.055f,.06f},timber,false);
        for(int s:{-1,1}){
            k.box(MAT_WOOD,{wx+s*1.02f,4.7f,wz},{.52f,1.6f,.12f},timber,false);
            for(int j=0;j<6;j++)k.box(MAT_WOOD,{wx+s*1.02f,4.1f+j*.22f,wz+side*.07f},{.48f,.035f,.025f},timber*.65f,false);
        }
        k.box(MAT_CONCRETE,{wx,3.76f,wz},{1.8f,.16f,.28f},stone,false);
    }
    for(int side:{-1,1}){
        k.box(MAT_CONCRETE,{x,2.86f,z+side*6.02f},{3.25f,.28f,.65f},trim,false);
        k.box(MAT_CONCRETE,{x,6.38f,z+side*6.05f},{10.5f,.21f,.6f},trim,false);
    }
    for(float xx:{a+.2f,b-.2f})k.tube(MAT_METAL,{xx,.1f,d+.3f},{xx,6.6f,d+.3f},.055f,slate);
    if(!ruined){
        k.prism(MAT_CONCRETE,Mat4::translation({x,6.45f,z}),{{-5.45f,0},{5.45f,0},{0,3.0f}},12.7f,slate,2.5f);
        for(int i=0;i<13;i++)k.tube(MAT_CONCRETE,{x-5.44f,6.47f,z-6.2f+i},{x,9.47f,z-6.2f+i},.025f,slate*.7f);
        k.box(MAT_CONCRETE,{x+2.6f,8.7f,z+3.5f},{.85f,2.8f,1.0f},stone,false);
        k.box(MAT_CONCRETE,{x+2.6f,10.15f,z+3.5f},{1.05f,.2f,1.2f},trim,false);
    }else{
        for(int i=0;i<6;i++){
            k.boxM(MAT_WOOD,Mat4::translation({x-4+i*1.5f,6.75f,z})*Mat4::rotationX(.08f*i),{.17f,.19f,11.7f},timber);
            k.box(MAT_CONCRETE,{x-4.3f+i*1.7f,6.6f+(i%3)*.22f,z+5.8f},{1.2f,.5f+(i%3)*.4f,.5f},stone,false);
        }
    }
    // Wainscot and broken plaster bands add age without collision clutter.
    for(int side:{-1,1})for(int j=0;j<8;j++)k.box(MAT_CONCRETE,{x-4.6f+j*1.3f,.25f,z+side*6.24f},{.96f,.46f,.045f},stone*(.8f+.06f*(j%3)),false);
    k.crate({x+3, .6f,z+3},1.2f,.1f);
    k.box(MAT_WOOD,{x-3,.75f,z-4},{2,.12f,.9f},timber);
    for(int s:{-1,1})k.box(MAT_WOOD,{x-3+s*.75f,.35f,z-4},{.12f,.7f,.7f},timber,false);
}
void tank(LevelKit& k,Vec3 p){
    // Disabled tracked medium tank: one solid hull collider, all wheel detail visual.
    const Vec3 olive(.26f,.29f,.18f),iron(.12f,.13f,.12f);
    k.rbox(MAT_METAL,Mat4::translation(p+Vec3(0,1.15f,0)),{3.0f,1.1f,5.2f},.16f,olive);
    k.colBox(p+Vec3(0,1,0),{3.6f,2.0f,5.3f});
    for(int side:{-1,1}){
        k.box(MAT_METAL,p+Vec3(side*1.53f,.67f,0),{.55f,1.18f,5.15f},iron,false);
        for(int i=0;i<6;i++)k.cylM(MAT_METAL,Mat4::translation(p+Vec3(side*1.82f,.64f,-2.08f+i*.83f))*Mat4::rotationZ(PI*.5f),.42f,.14f,olive,18);
        for(int i=0;i<22;i++)k.box(MAT_METAL,p+Vec3(side*1.53f,1.28f,-2.5f+i*.24f),{.59f,.06f,.07f},iron*.8f,false);
    }
    k.ellipsoid(MAT_METAL,Mat4::translation(p+Vec3(0,1.95f,-.15f)),{1.24f,.68f,1.40f},olive,24,12,0,19);
    k.tube(MAT_METAL,p+Vec3(0,2.1f,-1.1f),p+Vec3(0,2.1f,-4.1f),.11f,olive,false,18);
    k.cyl(MAT_METAL,p+Vec3(0,2.52f,.1f),.42f,.1f,iron,false,20);
}
} // namespace
void buildWorldWarLevel(Game& g){
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=19440606;
    k.plane(MAT_GROUND,{},88,88,{.42f,.40f,.32f},4,0);
    k.perimeter(MAT_CONCRETE,43,5,.7f,stone,trim,9);
    // Broad central cobbled street and two lateral garden lanes.
    k.plane(MAT_CONCRETE,{},12,84,{.46f,.45f,.41f},.8f,.012f);
    k.plane(MAT_CONCRETE,{},82,10,{.45f,.44f,.40f},.8f,.018f);
    for(int side:{-1,1}){
        k.plane(MAT_CONCRETE,{side*28.f,0,0},7,82,{.45f,.42f,.36f},1.4f,.012f);
        for(int end:{-1,1})house(k,side*16.f,end*21.f,side<0?Vec3(.65f,.59f,.45f):Vec3(.62f,.57f,.51f),side*end<0);
        // Protected spawn courts with three independent exits.
        k.wall(MAT_CONCRETE,true,side*33.f,-10,10,.6f,0,2.6f,stone,{{-7,-4,0,2.6f},{4,7,0,2.6f}},2);
        k.wall(MAT_CONCRETE,true,side*30.f,-10,10,.6f,0,2.3f,stone,{{-1.5f,1.5f,0,2.3f}},2);
        for(int x:{-1,1})k.wall(MAT_CONCRETE,false,x*8.f,side<0?-42.7f:33.5f,side<0?-33.5f:42.7f,.5f,0,2.3f,stone,{},2);
        for(int x:{-1,1})k.sandbagWall({x*25.f,0,side*33.f},{x*32.f,0,side*33.f},3);
        for(int end:{-1,1}){
            k.sandbagWall({side*29.f,0,end*9.f},{side*35.f,0,end*9.f},3);
            k.crateStack({side*32.f,0,end*18.f},1.2f,0,2);
        }
        // Garden wall with openings around the central courtyard.
        k.wall(MAT_CONCRETE,false,side*37.f,-33,33,.45f,0,2.0f,stone,{{-5,5,0,2.0f}},2);
    }
    // Remnants of the square's garden walls divide exposed cross-map sightlines.
    // Staggered openings retain the central street and both diagonal flanks.
    for(int side:{-1,1}) {
        k.wall(MAT_CONCRETE,false,0,side<0?-33.f:12.f,side<0?-12.f:33.f,.55f,0,2.1f,stone,
            side<0?std::vector<Opening>{{-26,-22,0,2.1f},{-20,-16,0,2.1f}}:std::vector<Opening>{{16,20,0,2.1f},{22,26,0,2.1f}},2);
        k.wall(MAT_CONCRETE,false,2,side<0?-12.f:4.f,side<0?-4.f:12.f,.55f,0,2.1f,stone,{},2);
    }
    // Fountain square and a disabled armored vehicle break up the main sightline.
    k.cyl(MAT_CONCRETE,{3,0,1},2.7f,.42f,stone,true,32);
    k.cyl(MAT_CONCRETE,{3,.42f,1},.48f,1.35f,trim,true,24);
    k.cyl(MAT_CONCRETE,{3,1.7f,1},1.25f,.22f,stone,false,32);
    k.box(MAT_CONCRETE,{3,1,-1},{1.2f,2,8},stone);
    tank(k,{-6,0,-9});
    // Ruined church, recognisable bell tower, and accessible stone choir balcony.
    k.houseShell(-35,-5,-23,5,7,.55f,stone,{{2,-2,2,0,3.4f},{3,-2,2,0,3.4f},{0,-31,-27,0,3.2f},{1,-31,-27,0,3.2f}},false);
    k.box(MAT_CONCRETE,{-33,3,0},{3.2f,.28f,8},stone);
    k.stairs(MAT_CONCRETE,{-25.4f,0,3.2f},1,2.3f,3.14f,stone,true,.50f,.285f,.4f);
    k.railing({-31.35f,3.14f,-3.8f},{-31.35f,3.14f,1.8f},1,trim);
    k.tower({-36,0,0},2,14,stone,false);
    for(int side:{-1,1}){
        k.arch({-36,10,side*1.8f},0,2.1f,3.0f,.35f,.25f,trim);
        k.box(MAT_WOOD,{-36,11.1f,side*1.65f},{1.0f,1.6f,.1f},timber,false);
    }
    k.prism(MAT_CONCRETE,Mat4::translation({-36,14,0}),{{-2.4f,0},{2.4f,0},{0,3.5f}},4.8f,slate);
    // Opposite courtyard: covered market stalls and rubble cover.
    for(int end:{-1,1}){
        k.box(MAT_WOOD,{29,1,end*3.5f},{4,.15f,1.6f},timber);
        for(int sx:{-1,1})k.box(MAT_WOOD,{29+sx*1.8f,1.5f,end*3.5f},{.12f,3,.12f},timber);
        k.box(MAT_WOOD,{29,3.0f,end*3.5f},{4.4f,.15f,2},timber);
        k.crate({26,.55f,end*5.f},1.1f,.1f);
    }
    for(int i=0;i<60;i++){
        // Rubble stays at the walls; no tiny solid pebbles to snag a player.
        float x=(i%2?1:-1)*(21.8f+k.rr(0,1.7f)),z=(i%4<2?-1:1)*k.rr(16,26);
        k.boxM(MAT_CONCRETE,Mat4::translation({x,k.rr(.08f,.24f),z})*Mat4::rotationY(k.rr(0,PI)),{k.rr(.2f,.6f),k.rr(.12f,.4f),k.rr(.2f,.5f)},stone*.75f);
    }
    for(int side:{-1,1})for(int z:{-30,30}){
        k.tube(MAT_WOOD,{side*39.f,0,(float)z},{side*39.f,9,(float)z},.12f,timber);
        k.tube(MAT_METAL,{side*39.f,8,(float)z},{side*39.f,7,0},.018f,slate);
        k.bush({side*40.f,.6f,z+4.f},1.4f,{.28f,.32f,.18f});
    }
    k.finish(g.levelMeshes);
}
void worldWarDefine(MapDef& d){
    d.key="saint_martin";d.name="SAINT-MARTIN 1944";d.build=buildWorldWarLevel;d.bounds={-43,-43,43,43};
    d.light={{.62f,.62f,.56f},.0045f,normalize(Vec3(-.5f,.8f,.3f)),{1.15f,1.04f,.83f},{.26f,.28f,.29f},0,false,0,1,9,1};
    d.meta={"amb_street_wind_distant_fire","thumb_saint_martin","1944 French village: church, ruined houses, tank square and garden flanks.","wwii|village|three-lane"};
    d.modes=MM_DEATHMATCH|MM_PRACTICE|MM_TDM|MM_FFA|MM_DOM;
    for(int t=0;t<2;t++)for(float x:{-20.f,-12.f,-4.f,4.f,12.f,20.f}){
        Vec3 p(x,0,t?-38.f:38.f);(t?d.teamB:d.teamA).push_back(p);d.ffaSpawns.push_back(p);
    }
    d.playerSpawn={0,0,25};
    for(int i=0;i<9;i++)d.lanSpawns[i]=i%2?d.teamB[i/2]:d.teamA[i/2];
    d.domPoints={{0,0,25},{14,0,0},{0,0,-25}};
    PvpRules r;r.modeMask=255;r.dangerRadius=10;r.losRange=75;
    for(auto& p:d.teamA)r.team[0].push_back({p,0});
    for(auto& p:d.teamB)r.team[1].push_back({p,PI});
    for(auto& p:d.ffaSpawns){r.ffa.push_back({p,0});r.fallback.push_back({p,0});}
    for(int i=0;i<3;i++)r.points.push_back({d.domPoints[i],3.5f,char('A'+i)});
    r.sites={{d.domPoints[0],3.5f,'A'},{d.domPoints[2],3.5f,'B'}};
    pvpRegisterRules(d.id,r);
}
