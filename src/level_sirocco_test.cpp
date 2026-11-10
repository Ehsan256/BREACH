// Actual built-world checks, including collision movement up each A approach.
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
#include "level_sirocco.h"
#include "level_kit.h"

#include "classic_dust2.h"
int runSiroccoTests(Game& g) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[dust2] %s %s",ok?"PASS":"FAIL",name);};
    const MapDef* def=mapDefByKey("sirocco");
    check("stable map slot and visible classic name",def&&def->id==23&&!def->hidden&&strstr(def->name,"DUST II"));
    if(!def)return fail;
    int oldMap=g.mapIndex;g.mapIndex=def->id;g.buildLevel();
    check("original compiled collision hulls loaded",dust2Active()&&dust2NodeCount()==11087);
    extern size_t g_kitLastIndices,g_kitLastVerts;
    check("source face triangulation retained",g_kitLastVerts==17936&&g_kitLastIndices==29796);
    check("original texture/lightmap atlas pages loaded",dust2Atlas(0).w==4096&&dust2Atlas(1).w==4096&&dust2Atlas(2).w==4096);
    const PvpRules* rules=pvpRulesForMap(def->id);
    check("all seven modern PvP modes supported",rules&&[&](){for(int m=0;m<=PVP_EVOLUTION;m++)if(!rules->supports(m))return false;return true;}());
    std::string err;bool valid=rules&&pvpValidateRules(*rules,err);
    check("spawn and objective rules valid",valid);if(!valid)logLine("[dust2] %s",err.c_str());
    check("bomb sites and hardpoint rotation valid",rules&&modeValidate(*rules,err));
    std::vector<Vec3> positions=def->teamA;
    positions.insert(positions.end(),def->teamB.begin(),def->teamB.end());
    positions.insert(positions.end(),def->ffaSpawns.begin(),def->ffaSpawns.end());
    positions.insert(positions.end(),def->domPoints.begin(),def->domPoints.end());
    for(auto& s:rules->sites)positions.push_back(s.pos);
    int blocked=0,floating=0,unreachable=0;
    for(const Vec3& p:positions) {
        bool b=g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,0);
        float floor=g.groundHeightAt(p.x,p.z,.34f,p.y);
        std::vector<Vec3> path;bool reachable=g.nav.findPath(def->teamA[0],p,path)&&!g.nav.lastPathPartial()&&!path.empty()&&length(path.back()-p)<1.2f;
        blocked+=b;floating+=std::fabs(floor-p.y)>.08f;unreachable+=!reachable;
        if(b||!reachable||std::fabs(floor-p.y)>.08f)logLine("[dust2] location %.2f %.2f %.2f blocked=%d floor=%.3f reachable=%d",p.x,p.y,p.z,b,floor,reachable);
    }
    check("all spawns and objectives have standing clearance",blocked==0);
    check("all spawn/objective feet rest on source floors",floating==0);
    check("bots can reach every spawn and objective",unreachable==0);
    check("multi-level navigation built",g.nav.nodeCount()>5000);
    auto walk=[&](const char* name,Vec3 start,Vec3 end,float maxLength=1000.f) {
        std::vector<Vec3> route;bool ok=g.nav.findPath(start,end,route)&&!g.nav.lastPathPartial();Vec3 p=start;
        ok=ok&&g.nav.pathLength(start,route)<maxLength;
        for(const Vec3& target:route) {
            for(int n=0;ok&&n<4000;n++) {
                Vec3 d=target-p;d.y=0;float len=length(d);if(len<.045f)break;
                Vec3 before=p;g.moveCircle(p,.34f,d*(std::min(.06f,len)/len),1.8f);
                p.y=g.groundHeightAt(p.x,p.z,.34f,p.y);
                if(length(p-before)<.00001f){ok=false;break;}
            }
            if(length(p-target)>.25f){ok=false;break;}
        }
        check(name,ok&&length(p-end)<1.2f);
        if(!ok)logLine("[dust2] walk stopped %.3f %.3f %.3f goal %.3f %.3f %.3f",p.x,p.y,p.z,end.x,end.y,end.z);
    };
    walk("player hull walks from CT spawn to A",def->teamA[0],rules->sites[0].pos);
    walk("player hull walks from CT spawn to B",def->teamA[0],rules->sites[1].pos);
    walk("player hull walks from T spawn to A",def->teamB[0],rules->sites[0].pos);
    walk("player hull walks from T spawn to B",def->teamB[0],rules->sites[1].pos);
    walk("player hull returns from B to T spawn",rules->sites[1].pos,def->teamB[0]);
    walk("short stairs connect catwalk to the A approach without detour",Vec3(8,8.002f,-39),Vec3(8,10.402f,-48),20);
    walk("upper and lower tunnel stairs work in both height layers",Vec3(-43,8.802f,-29),Vec3(-30,5.202f,-35),30);
    walk("long approach reaches the A platform",Vec3(36,8.002f,-37.5f),rules->sites[0].pos,45);
    // Direct regression at mid: an actual stone wall must stop both a player
    // and a bullet, while the corridor itself must remain open.
    Vec3 mid(-10,4.802f,-32),eye=mid+Vec3(0,1.6f,0);
    float hit=0;Vec3 normal;
    check("mid corridor admits a sight ray",g.lineOfSight(eye,eye+Vec3(0,0,-5)));
    check("stone wall blocks world rays",g.rayWorld(eye,Vec3(1,0,0),12,hit,normal)&&hit<8);
    check("same stone wall blocks firearm triangles",g.rayBallistic(eye,Vec3(1,0,0),12,hit,normal)&&hit<8);
    Vec3 wallMove=mid;g.moveCircle(wallMove,.34f,Vec3(12,0,0),1.8f);
    check("large movement cannot tunnel through the mid wall",wallMove.x<-5);
    {
        Vec3 edge=wallMove;
        // Reproduce tiny hull overlap after sliding/ground adjustment at a
        // compiled wall boundary. Moving away must not require a new life.
        for(int i=0;i<12&&!dust2Blocked(edge.x,edge.z,edge.y,1.8f,0);i++)edge.x+=.002f;
        const Vec3 embedded=edge;
        g.moveCircle(edge,.34f,Vec3(-.15f,0,0),1.8f,0);
        check("a shallow wall overlap recovers locally when moving away",!dust2Blocked(edge.x,edge.z,edge.y,1.8f,0)&&edge.x<embedded.x-.05f&&length(edge-embedded)<.4f);
        int inside=0,trials=0;
        const int stride=std::max(1,g.nav.dimX*g.nav.dimZ/128);
        for(int cell=0;cell<g.nav.dimX*g.nav.dimZ;cell+=stride)for(int layer=0;layer<g.nav.nLay[cell];layer++) {
            Vec3 start=g.nav.cellCenter(cell%g.nav.dimX,cell/g.nav.dimX);start.y=g.nav.lay[cell*NavGrid::MAXL+layer];
            if(dust2Blocked(start.x,start.z,start.y,1.8f,0))continue;
            for(int direction=0;direction<8;direction++) {
                Vec3 p=start,delta(std::cos(direction*PI*.25f)*.12f,0,std::sin(direction*PI*.25f)*.12f);
                for(int step=0;step<16;step++){g.moveCircle(p,.34f,delta,1.8f);p.y=g.groundHeightAt(p.x,p.z,.34f,p.y);}
                if(dust2Blocked(p.x,p.z,p.y,1.8f,0)){if(inside<4)logLine("[dust2] stuck sweep %.4f %.4f %.4f from %.3f %.3f %.3f",p.x,p.y,p.z,start.x,start.y,start.z);inside++;}
                trials++;
            }
        }
        check("sampled repeated wall slides never leave a standing hull embedded",trials>100&&inside==0);
    }
    Vec3 tunnel(-43,8.802f,-29);
    check("tunnel ceiling blocks upward fire",g.rayWorld(tunnel+Vec3(0,1.6f,0),Vec3(0,1,0),20,hit,normal)&&hit<10);
    check("crouched hull has clearance in the tunnel",!g.circleBlocked(tunnel.x,tunnel.z,tunnel.y,.34f,1.0f,0));
    {
        g.net.leave();g.pvpStop();g.player.pos=mid;g.grenadesList.clear();g.casings.clear();g.pickups.clear();
        Grenade grenade;grenade.pos=eye;grenade.vel={60,0,0};grenade.fuse=5;
        g.grenadesList.push_back(grenade);g.updateGrenadesStep(.1f);
        check("offline frag bounces off imported stone instead of crossing the wall",
            g.grenadesList.size()==1&&g.grenadesList[0].pos.x<-5&&g.grenadesList[0].vel.x<0);
        g.grenadesList.clear();
        Casing casing;casing.pos=mid+Vec3(0,.06f,0);casing.vel={0,-1,0};casing.life=10;
        g.casings.push_back(casing);
        for(int frame=0;frame<150;frame++)g.updateCasings(.01f);
        check("shell casing rests on the elevated mid floor",
            g.casings.size()==1&&g.casings[0].rest&&std::fabs(g.casings[0].pos.y-mid.y-.0085f)<.03f);
        g.casings.clear();
        g.player.pos=rules->sites[1].pos;
        bool nearby=true;
        for(int sample=0;sample<12;sample++) {
            g.spawnSupplyDrop();
            if(g.pickups.empty()){nearby=false;continue;}
            Vec3 p=g.pickups.back().pos-Vec3(0,.28f,0),delta=p-g.player.pos;delta.y=0;
            std::vector<Vec3> route;
            nearby&=length(delta)<=14.01f&&g.nav.findPath(g.player.pos,p,route)&&!g.nav.lastPathPartial()&&
                !g.circleBlocked(p.x,p.z,p.y,.36f,1.82f,0)&&std::fabs(p.y-g.groundHeightAt(p.x,p.z,.36f,p.y,0))<.08f;
            g.pickups.clear();
        }
        check("B-site supplies stay nearby and reachable beyond the old 32 m bounds",nearby);
    }
    if(getenv("MW4_DUST2_DUMP")) {
        FILE* f=fopen("dust2-nav.csv","w");
        if(f){fprintf(f,"x,y,z\n");for(int c=0;c<g.nav.dimX*g.nav.dimZ;c++)for(int l=0;l<g.nav.nLay[c];l++){
            Vec3 p=g.nav.cellCenter(c%g.nav.dimX,c/g.nav.dimX);p.y=g.nav.lay[c*NavGrid::MAXL+l];fprintf(f,"%.3f,%.3f,%.3f\n",p.x,p.y,p.z);
        }fclose(f);}
    }
    g.mapIndex=MAP_STREET;g.buildLevel();
    check("switching maps clears imported hulls and textures",!dust2Active()&&!dust2Atlas(0).id);
    if(oldMap!=MAP_STREET){g.mapIndex=oldMap;g.buildLevel();}
    logLine("[dust2] %d pass, %d fail",pass,fail);return fail;
}
