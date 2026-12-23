// Native BSP movement, water and ballistics regressions. No replacement geometry.
#include <vector>
#include <string>
#include <map>
#include <set>
#include <deque>
#include <array>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <windows.h>
#define private public
#include "game.h"
#undef private
#include "level_pool.h"
#include "classic_dust2.h"
#include "level_kit.h"
#include "settings.h"

extern bool swimIsSwimming();
extern float swimAirFraction();
extern void swimReset();

namespace { Vec3 P(float x,float y,float z=0){return dust2Point(x,y,z)+Vec3(0,.002f,0);} }

int runPoolTests(Game& g) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[pool] %s %s",ok?"PASS":"FAIL",name);};
    const MapDef* d=mapDefByKey("pool_day");
    check("Pool Day has its own appended stable map ID",d&&d->id==27&&poolMapId()==27);
    check("pool and fy_pool_day aliases resolve to the same map",d&&mapDefByKey("pool")==d&&mapDefByKey("fy_pool_day")==d);
    check("optional map is hidden only while source assets are absent",d&&d->hidden==!poolAssetsAvailable());
    if(!d||!poolAssetsAvailable()){
        check("original Pool Day assets are installed for the dedicated test",false);
        logLine("[pool] %d pass, %d fail",pass,fail);return fail;
    }
    const int oldMap=g.mapIndex;const PlayerState oldPlayer=g.player;
    const auto oldState=g.state;const auto oldMode=g.gameMode;const bool oldMute=g.mute;
    g.net.leave();g.pvpStop();g.mute=true;g.mapIndex=d->id;g.buildLevel();
    check("original BSP hulls and translated door hulls loaded",dust2Active()&&dust2NodeCount()==3049);
    check("source water and glass retain their separate transparent surfaces",dust2TranslucentCount()==202);
    check("original textures and sky loaded",dust2Atlas(0).w==4096&&dust2Sky().w==1560&&dust2Sky().h==260);
    check("original horizontal map bounds retained",std::fabs(d->bounds.minX+22.4f)<.001f&&std::fabs(d->bounds.maxX-16.f)<.001f&&std::fabs(d->bounds.minZ+38.4f)<.001f&&std::fabs(d->bounds.maxZ-12.8f)<.001f);
    // setPlayableBounds adds the engine's existing one-metre boundary padding.
    // Source geometry and MapDef coordinates stay unchanged inside that margin.
    const bool padded=std::fabs(g.bounds.minX-(d->bounds.minX-1.f))<.001f&&std::fabs(g.bounds.maxX-(d->bounds.maxX+1.f))<.001f&&
        std::fabs(g.bounds.minZ-(d->bounds.minZ-1.f))<.001f&&std::fabs(g.bounds.maxZ-(d->bounds.maxZ+1.f))<.001f;
    check("native world bounds apply the normal one-metre padding",padded);
    if(!padded)logLine("[pool] runtime bounds %.3f %.3f %.3f %.3f; source %.3f %.3f %.3f %.3f",
        g.bounds.minX,g.bounds.minZ,g.bounds.maxX,g.bounds.maxZ,d->bounds.minX,d->bounds.minZ,d->bounds.maxX,d->bounds.maxZ);
    check("all original sixteen starts per team retained",d->teamA.size()==16&&d->teamB.size()==16&&d->ffaSpawns.size()==32);
    const bool sourceA=std::any_of(d->teamA.begin(),d->teamA.end(),[&](const Vec3& p){return length(p-g.spawnPoints[0])<.001f;});
    const bool sourceB=std::any_of(d->teamB.begin(),d->teamB.end(),[&](const Vec3& p){return length(p-g.spawnPoints[1])<.001f;});
    check("primary opposing LAN starts use sheltered original spawn positions",sourceA&&sourceB&&
        !g.lineOfSight(g.spawnPoints[0]+Vec3(0,1.6f,0),g.spawnPoints[1]+Vec3(0,1.6f,0)));
    const PvpRules* rules=pvpRulesForMap(d->id);
    std::string error;
    check("native spawn rules validate",rules&&pvpValidateRules(*rules,error));
    if(!error.empty())logLine("[pool] rules: %s",error.c_str());
    check("hardpoint rotation has valid floor areas",rules&&rules->points.size()==3&&modeHillOrder(*rules)==std::vector<int>({0,2,1}));
    check("casual PvP, Evolution and knives supported",rules&&rules->supports(PVP_TDM)&&rules->supports(PVP_FFA)&&!rules->supports(PVP_KC)&&rules->supports(PVP_HP)&&rules->supports(PVP_EVOLUTION)&&rules->supports(PVP_KNIVES));
    check("modes requiring incompatible objectives stay unavailable",rules&&!rules->supports(PVP_SND)&&!rules->supports(PVP_DOM)&&!rules->supports(PVP_CASTEL)&&!rules->supports(PVP_TRAIN)&&!rules->supports(PVP_HUNT)&&!rules->supports(PVP_WW2));
    if(rules)for(int mode:{PVP_SND,PVP_DOM,PVP_CASTEL,PVP_TRAIN,PVP_HUNT,PVP_WW2})
        if(rules->supports(mode))logLine("[pool] unexpected mode %s enabled by registered mask %u",PVP_MODE_NAMES[mode],rules->modeMask);
    if(!rules){g.mapIndex=oldMap;g.buildLevel();return fail;}

    std::vector<Vec3> positions=d->ffaSpawns;
    for(const auto& point:rules->points)positions.push_back(point.pos);
    int blocked=0,floating=0,unreachable=0;
    for(const Vec3& p:positions) {
        const bool collision=g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,0);
        const float ground=g.groundHeightAt(p.x,p.z,.34f,p.y);
        std::vector<Vec3> route;
        const bool reachable=g.nav.findPath(d->teamA[0],p,route)&&!g.nav.lastPathPartial()&&!route.empty()&&length(route.back()-p)<1.2f;
        blocked+=collision;floating+=std::fabs(ground-p.y)>.06f;unreachable+=!reachable;
        if(collision||!reachable||std::fabs(ground-p.y)>.06f)
            logLine("[pool] position %.3f %.3f %.3f blocked=%d floor=%.3f reachable=%d",p.x,p.y,p.z,collision,ground,reachable);
    }
    check("all source spawns and native objectives have standing clearance",blocked==0);
    check("all source spawn feet settle on original floors",floating==0);
    check("every source spawn and dry objective is reachable by bots",unreachable==0);
    check("navigation graph covers the original compact arena",g.nav.nodeCount()>600);

    auto walk=[&](const char* name,Vec3 start,const std::vector<Vec3>& goals) {
        Vec3 p=start;bool ok=true;
        for(const Vec3& goal:goals) {
            std::vector<Vec3> route;
            if(!g.nav.findPath(p,goal,route)||g.nav.lastPathPartial()){ok=false;break;}
            for(const Vec3& target:route) {
                for(int n=0;ok&&n<1200;n++) {
                    Vec3 delta=target-p;delta.y=0;float distance=length(delta);if(distance<.045f)break;
                    const Vec3 before=p;g.moveCircle(p,.34f,delta*(std::min(.06f,distance)/distance),1.8f);
                    p.y=g.groundHeightAt(p.x,p.z,.34f,p.y);
                    if(length(p-before)<.00001f){ok=false;break;}
                }
                if(length(p-target)>.3f){ok=false;break;}
            }
            if(length(p-goal)>1.2f){ok=false;break;}
        }
        check(name,ok);
        if(!ok)logLine("[pool] walk stopped %.3f %.3f %.3f",p.x,p.y,p.z);
    };
    walk("standing player crosses through the west pool-side passage",d->teamA[0],{P(-448,512),d->teamB[0]});
    walk("standing player crosses through the east pool-side passage",d->teamA[0],{P(160,544),d->teamB[0]});
    walk("return route crosses the same original map without teleporting",d->teamB[0],{P(160,544),d->teamA[0]});

    const Vec3 eye=P(-32,320)+Vec3(0,1.6f,0);float hit=0;Vec3 normal;
    check("pool-side open floor has a clear sight ray",g.lineOfSight(eye,eye+Vec3(3,0,0)));
    check("original outer wall blocks bullets",g.rayWorld(eye,{-1,0,0},30,hit,normal)&&hit>1&&hit<20);
    check("rendered original wall also blocks triangle ballistics",g.rayBallistic(eye,{-1,0,0},30,hit,normal)&&hit>1&&hit<20);
    bool doorsAligned=true;
    for(const auto& hinge:std::vector<Vec3>{{237,30,52},{237,-36,52},{237,-99,52},
                                           {230,1183,52},{230,1123,52},{230,1053,52}}) {
        const Vec3 origin=P(hinge.x-20,hinge.y-30,hinge.z);
        float hull=0,mesh=0;Vec3 n;
        const bool aligned=g.rayWorld(origin,{1,0,0},.7f,hull,n)&&
            g.rayBallistic(origin,{1,0,0},.7f,mesh,n)&&std::fabs(hull-.5f)<.03f&&std::fabs(mesh-hull)<.03f;
        doorsAligned&=aligned;
        if(!aligned)logLine("[pool] door %.0f %.0f hull=%.3f mesh=%.3f",hinge.x,hinge.y,hull,mesh);
    }
    check("all six original stall-door meshes align with their translated solid hulls",doorsAligned);
    Vec3 pushed=P(-32,320);g.moveCircle(pushed,.34f,{-40,0,0},1.8f);
    check("large movement cannot tunnel through original solid geometry",pushed.x>-18.f&&!g.circleBlocked(pushed.x,pushed.z,pushed.y,.34f,1.8f,0));

    check("both original water volumes are registered",g.trav.waters.size()==2);
    const WaterPlane* deep=g.trav.waterAt(Vec3(-3.2f,6.f,-13.6f));
    const WaterPlane* shallow=g.trav.waterAt(Vec3(10.4f,7.f,-15.2f));
    check("main pool retains its exact source depth",deep&&std::fabs(deep->surfaceY-7.8f)<.001f&&std::fabs(deep->floorY-5.6f)<.001f);
    check("small pool remains shallow water",shallow&&std::fabs(shallow->surfaceY-shallow->floorY-1.f)<.001f&&!g.trav.deepAt(10.4f,-15.2f,7.f));
    int swimmingNodes=0;
    for(int cell=0;cell<g.nav.dimX*g.nav.dimZ;cell++)for(int layer=0;layer<g.nav.nLay[cell];layer++) {
        Vec3 p=g.nav.cellCenter(cell%g.nav.dimX,cell/g.nav.dimX);p.y=g.nav.lay[cell*NavGrid::MAXL+layer];
        if(p.x>-7.9f&&p.x<1.5f&&p.z>-16.7f&&p.z<-10.5f&&p.y<8.4f)swimmingNodes++;
    }
    check("bot navigation contains no deep-water walking nodes",swimmingNodes==0);
    float underwaterHit=0;Vec3 underwaterNormal;
    check("water surface does not become an invisible bullet wall",!g.rayWorld(Vec3(-3.2f,9.f,-13.6f),{0,-1,0},2.f,underwaterHit,underwaterNormal));

    auto resetPlayer=[&](Vec3 position,float yaw) {
        std::memset(g.keys,0,sizeof(g.keys));std::memset(g.pressed,0,sizeof(g.pressed));
        g.player=PlayerState();g.player.health=100;g.player.pos=position;g.player.yaw=yaw;
        g.player.vel={0,0,0};g.player.onGround=false;g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;swimReset();
    };
    auto step=[&](int n){for(int frame=0;frame<n;frame++){g.updatePlayer(1.f/60.f);std::memset(g.pressed,0,sizeof(g.pressed));}};
    resetPlayer({-3.2f,6.f,-13.6f},0);step(180);
    check("main pool produces stable swimming and buoyancy",swimIsSwimming()&&g.player.pos.y>6.3f&&g.player.pos.y<6.8f&&g.player.health==100);
    g.keys[g_set.key[ACT_CROUCH]]=true;step(90);g.keys[g_set.key[ACT_CROUCH]]=false;
    check("diving stays above the original basin floor and drains air",g.player.pos.y>=5.59f&&g.player.pos.y<6.1f&&swimAirFraction()<.99f);
    step(180);
    check("releasing dive returns the swimmer to the surface",g.player.pos.y>6.3f&&swimAirFraction()>.95f);

    // This is actual input through the movement path, not a direct position
    // assignment to the landing. A usable pool must let a swimmer return to play.
    resetPlayer({1.05f,6.8f,-13.6f},-PI*.5f);
    g.keys[g_set.key[ACT_FORWARD]]=true;g.keys[g_set.key[ACT_JUMP]]=true;g.pressed[g_set.key[ACT_JUMP]]=true;
    for(int frame=0;frame<240;frame++) {
        step(1);
        if(g.player.pos.x>2.1f&&g.player.pos.y>7.95f&&!swimIsSwimming())break;
    }
    check("forward and jump climb out onto the original pool rim",g.player.pos.x>2.1f&&g.player.pos.y>7.95f&&!swimIsSwimming());
    if(g.player.pos.x<=2.1f||g.player.pos.y<=7.95f)logLine("[pool] exit stopped %.3f %.3f %.3f swimming=%d",g.player.pos.x,g.player.pos.y,g.player.pos.z,swimIsSwimming());
    std::memset(g.keys,0,sizeof(g.keys));std::memset(g.pressed,0,sizeof(g.pressed));swimReset();

    g.mapIndex=23;g.buildLevel();
    check("switching to Dust II restores its original hulls and clears pool water",dust2Active()&&dust2NodeCount()==11087&&g.trav.waters.empty());
    g.mapIndex=MAP_STREET;g.buildLevel();
    check("switching to a native map clears imported geometry and pool volumes",!dust2Active()&&!dust2Atlas(0).id&&g.trav.waters.empty());
    g.player=oldPlayer;g.gameMode=oldMode;g.state=oldState;g.mute=oldMute;
    if(oldMap!=MAP_STREET){g.mapIndex=oldMap;g.buildLevel();}
    logLine("[pool] %d pass, %d fail",pass,fail);return fail;
}
