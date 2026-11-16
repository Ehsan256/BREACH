#include "game.h"
#include "level_kit.h"
#include "level_rocket_riot.h"
#include <cmath>

int rocketRiotMapId(){return 28;}
const std::vector<Vec3>& rocketRiotZones(){
    static const std::vector<Vec3> zones={{0,0,0},{-20,3.5f,0},{0,0,-18},{20,3.5f,0},{0,0,18}};
    return zones;
}
void buildRocketRiotLevel(Game& g) {
    LevelKit k(g.colliders,g.lamps,g.ramps);k.rngState=0xB1A57u;
    const Vec3 concrete{.48f,.51f,.52f},steel{.20f,.25f,.28f},yellow{.88f,.58f,.13f},paint{.15f,.43f,.47f};
    k.plane(MAT_ASPHALT,{0,0,0},64,64,{.38f,.40f,.41f},5,0);
    k.perimeter(MAT_CONCRETE,28,12,.6f,{.37f,.40f,.41f},{.23f,.26f,.27f},7);
    // Low, solid warehouse roofs provide readable rocket-jump landings. All
    // four ramps are six metres wide and remain intact after every cover blast.
    for(int side:{-1,1}) {
        const float x=side*20.f;
        k.box(MAT_CONCRETE,{x,1.75f,0},{10,3.5f,20},concrete,true,3);
        // Keep the visible deck above the solid slab; coplanar tops shimmer
        // during movement and make the landing surface difficult to read.
        k.box(MAT_METAL,{x,3.492f,0},{10.15f,.032f,20.1f},steel,false,3);
        for(int end:{-1,1}) {
            k.ramp(MAT_CONCRETE,{x,0,end*15.f},{6,0,10},end<0?2:3,3.5f,concrete);
            // Painted edge lines are flush; no narrow collision lips to catch
            // a landing player or to block a bot at a ramp transition.
            for(float edge:{-2.82f,2.82f}) {
                Vec3 a{x+edge,.035f,end*20.f},b{x+edge,3.535f,end*10.f};
                k.tube(MAT_WHITE,a,b,.055f,yellow,false,6);
            }
            k.box(MAT_METAL,{side*25.12f,4,end*7.2f},{.22f,1.f,5.f},paint,true);
        }
        // Outer roof parapet is short; inward edges are deliberately open for
        // blast-jumps. A rail never obstructs either ramp's full width.
        k.box(MAT_METAL,{side*25.12f,4,0},{.22f,1.f,6.f},paint,true);
        k.box(MAT_WHITE,{side*14.98f,2.65f,0},{.025f,.22f,15.f},yellow,false);
        for(float z:{-7.f,-3.5f,0.f,3.5f,7.f}) {
            k.box(MAT_METAL,{side*14.96f,1.4f,z},{.04f,2.3f,2.85f},steel,false);
            for(int slat=0;slat<7;slat++)k.box(MAT_METAL,{side*14.93f,.5f+slat*.29f,z},{.05f,.07f,2.75f},paint,false);
        }
    }
    // Permanent angled approaches shield the spawn rim but never seal a lane.
    for(int s:{-1,1}) {
        k.box(MAT_CONCRETE,{s*10,1.05f,-23},{4.4f,2.1f,1},concrete,true);
        k.box(MAT_CONCRETE,{s*10,1.05f,23},{4.4f,2.1f,1},concrete,true);
        k.box(MAT_METAL,{s*10,2.12f,-23},{4.5f,.08f,1.05f},yellow,false);
        k.box(MAT_METAL,{s*10,2.12f,23},{4.5f,.08f,1.05f},yellow,false);
    }
    // The central objective is broad and level, with two open cross lanes.
    // Dressing stays on the outer walls and above head height.
    for(int s:{-1,1}) {
        k.box(MAT_METAL,{s*26.6f,6.5f,0},{.6f,13,1.1f},yellow,true);
        k.box(MAT_METAL,{0,12.5f,s*7},{54,.65f,.7f},yellow,false);
        k.pipeRun({-27,8.5f,s*26.8f},{27,8.5f,s*26.8f},.35f,steel,9);
        for(float x:{-21.f,-7.f,7.f,21.f})k.poster({x,6,s*27.65f},s<0?2:3,3.5f,1.5f,paint,.3f);
        k.box(MAT_METAL,{s*30,7,-9},{3,14,3},steel,false);
        k.cyl(MAT_METAL,{s*30,14,-9},1.2f,5,{.34f,.36f,.37f},false,16);
    }
    k.box(MAT_METAL,{0,11.4f,0},{5.6f,1.5f,2.1f},steel,false);
    k.box(MAT_WHITE,{0,10.66f,0},{2.8f,.04f,.6f},yellow,false);
    for(float x:{-1.4f,1.4f})k.tube(MAT_METAL,{x,12.5f,-7},{x,12.5f,7},.18f,steel,false,8);
    for(int i=0;i<5;i++) {
        const Vec3 p=rocketRiotZones()[i];
        // Thin segmented markings make every future control zone legible;
        // the active animated beacon is drawn by the mode HUD/world layer.
        for(int n=0;n<24;n++) {
            float a=n*PI/12,b=a+PI/18;
            k.tube(MAT_WHITE,p+Vec3(std::sin(a)*4.4f,.024f,std::cos(a)*4.4f),
                   p+Vec3(std::sin(b)*4.4f,.024f,std::cos(b)*4.4f),.045f,yellow,false,5);
        }
        k.plane(MAT_METAL,p,1.2f,1.2f,steel,1,p.y+.018f);
        for(int digit=0;digit<=i;digit++)k.plane(MAT_WHITE,p+Vec3((digit-i*.5f)*.18f,0,0),.09f,.7f,yellow,1,p.y+.024f);
    }
    k.finish(g.levelMeshes);
}
void rocketRiotDefine(MapDef& d) {
    d.key="rocket_riot";d.name="BLAST FOUNDRY";d.build=buildRocketRiotLevel;
    d.bounds={-28,-28,28,28};d.modes=MM_FFA|MM_PRACTICE;
    d.light={{.49f,.57f,.62f},.0035f,normalize(Vec3(-.45f,.8f,.3f)),{1.14f,1.08f,.96f},{.34f,.37f,.40f},0,false,0,1,8,1};
    d.ffaSpawns={{-24,0,-24},{24,0,24},{24,0,-24},{-24,0,24},
                 {-12,0,-26},{12,0,26},{12,0,-26},{-12,0,26},
                 {-3,0,-26},{3,0,26},{3,0,-26},{-3,0,26},
                 {-23,3.5f,-7},{23,3.5f,7},{23,3.5f,-7},{-23,3.5f,7}};
    d.playerSpawn=d.ffaSpawns.front();
    for(int i=0;i<9;i++)d.lanSpawns[i]=d.ffaSpawns[i];
    d.domPoints=rocketRiotZones();
    d.meta={"amb_shipment_port_gulls_cranes","thumb_foundry","Explosive rooftop arena: four broad ramps, rotating blast zones and splintering cover.","compact|vertical|destructible"};
    PvpRules r;r.riotAuthored=true;r.modeMask=1u<<PVP_ROCKET_RIOT;r.riotVertical=1.8f;
    r.dangerRadius=7;r.losRange=50;r.protectTime=1.25f;r.respawnDelay=2;
    r.timeLimit[PVP_ROCKET_RIOT]=300;r.scoreLimit[PVP_ROCKET_RIOT]=75;
    for(const Vec3& p:d.ffaSpawns)r.ffa.push_back({p,std::atan2(p.x,p.z)});
    r.fallback=r.ffa;
    for(int i=0;i<5;i++)r.points.push_back({d.domPoints[i],4.4f,(char)('A'+i)});
    pvpRegisterRules(d.id,r);
}
