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

int runSiroccoTests(Game& g) {
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok) {
        (ok?pass:fail)++;logLine("[sirocco] %s %s",ok?"PASS":"FAIL",name);
    };
    const MapDef* def=mapDefByKey("sirocco");
    check("registered visible PvP map",def&&!def->hidden&&(def->modes&MM_DEATHMATCH));
    if(!def)return fail;
    std::vector<std::string> problems;
    check("manifest geometry has unique ids and valid dimensions",validateManifest(siroccoManifest(),&problems)==0);
    for(const auto& p:problems)logLine("[sirocco] manifest: %s",p.c_str());
    int oldMap=g.mapIndex;g.mapIndex=def->id;g.buildLevel();
    const PvpRules* rules=pvpRulesForMap(def->id);
    check("all PvP modes have rules",rules&&[&](){for(int m=0;m<PVP_COUNT;m++)if(!rules->supports(m))return false;return true;}());
    std::string err;
    bool validRules=rules&&pvpValidateRules(*rules,err);
    check("spawn/objective rules valid",validRules);if(!validRules)logLine("[sirocco] rules: %s",err.c_str());
    check("bomb sites and hardpoint rotation valid",rules&&modeValidate(*rules,err));
    std::vector<Vec3> positions=def->teamA;
    positions.insert(positions.end(),def->teamB.begin(),def->teamB.end());
    positions.insert(positions.end(),def->ffaSpawns.begin(),def->ffaSpawns.end());
    positions.insert(positions.end(),def->domPoints.begin(),def->domPoints.end());
    if(rules)for(auto& s:rules->sites)positions.push_back(s.pos);
    int blocked=0,floating=0,out=0,unreachable=0;
    for(const Vec3& p:positions) {
        bool b=g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.0f);
        float ground=g.groundHeightAt(p.x,p.z,.34f,p.y);
        bool o=p.x<def->bounds.minX+1||p.x>def->bounds.maxX-1||p.z<def->bounds.minZ+1||p.z>def->bounds.maxZ-1;
        std::vector<Vec3> path;
        bool reachable=g.nav.findPath(def->teamA[0],p,path)&&!g.nav.lastPathPartial()&&!path.empty()&&length(path.back()-p)<1.2f;
        if(b)blocked++;if(std::fabs(ground-p.y)>.08f)floating++;if(o)out++;if(!reachable)unreachable++;
        if(b||o||!reachable||std::fabs(ground-p.y)>.08f)
            logLine("[sirocco] bad location (%.1f,%.1f,%.1f) blocked=%d floor=%.2f out=%d reachable=%d",p.x,p.y,p.z,b,ground,o,reachable);
    }
    check("all 33 spawn and objective positions have player clearance",blocked==0);
    check("spawn and objective feet are on real floors",floating==0);
    check("all authored positions are inside the playfield",out==0);
    check("all spawn and objective positions are reachable",unreachable==0);
    int exposed=0;
    for(auto& a:def->teamA)for(auto& b:def->teamB)
        if(g.lineOfSight(a+Vec3(0,1.6f,0),b+Vec3(0,1.6f,0)))exposed++;
    check("no cross-team spawn sightline",exposed==0);

    // Drive the same capsule mover and grounded surface query used by players,
    // in 8 cm increments. No teleporting over a wall or snapping onto a roof.
    auto walk=[&](const char* name,std::initializer_list<Vec3> waypoints) {
        Vec3 p=*waypoints.begin();bool ok=true;
        for(auto target=waypoints.begin()+1;target!=waypoints.end();target++) {
            for(int n=0;n<2000;n++) {
                Vec3 d=*target-p;d.y=0;float dist=length(d);
                if(dist<.06f)break;
                Vec3 before=p;
                g.moveCircle(p,.34f,d*(std::min(.08f,dist)/dist),1.8f);
                p.y=g.groundHeightAt(p.x,p.z,.34f,p.y);
                if(length(p-before)<.0001f){ok=false;break;}
            }
            if(length(p-*target)>.16f){ok=false;break;}
        }
        check(name,ok);
        if(!ok)logLine("[sirocco] walk stopped at %.2f %.2f %.2f",p.x,p.y,p.z);
    };
    walk("mid double doors are traversable",{{0,0,-25},{0,0,-19}});
    walk("B doors are traversable",{{-24,0,-30},{-16,0,-30}});
    walk("B tunnel arch is traversable",{{-33,0,-21},{-33,0,-13}});
    walk("lower tunnel connects to mid",{{-28,0,6.5f},{-3,0,6.5f}});
    walk("long doors are traversable",{{41,0,25},{41,0,18}});
    walk("short stairs reach catwalk and A site",{{10.8f,0,18},{10.8f,2.4f,10},{10.8f,2.4f,-21},{23,2.4f,-21},{26,2.4f,-24},{26,2.4f,-29},{30,2.4f,-31}});
    walk("long ramp reaches A site",{{46.8f,0,-11},{46.8f,2.4f,-28}});
    walk("blue ramp reaches A site",{{12.3f,0,-34},{26,2.4f,-34}});
    walk("pit has a walkable exit",{{41,0,17},{41,0,23}});
    walk("pit steps reach the corner lookout",{{35.6f,0,17.5f},{38.5f,1.2f,17.5f}});

    check("tunnel wall blocks bullets",!g.lineOfSight(Vec3(-32,1.6f,-7),Vec3(-18,1.6f,-7)));
    check("tunnel connector admits bullets",g.lineOfSight(Vec3(-28,1.6f,6.5f),Vec3(-5,1.6f,6.5f)));
    check("long duel has a clear readable lane",g.lineOfSight(Vec3(48,1.6f,17),Vec3(48,1.6f,-1)));
    check("catwalk has a genuine elevated floor",std::fabs(g.groundHeightAt(11,0,.34f,2.4f)-2.4f)<.01f);
    check("tunnel roof is solid except skylight",!g.lineOfSight(Vec3(-33,1.6f,-11),Vec3(-33,8,-11))&&g.lineOfSight(Vec3(-33,1.6f,-1),Vec3(-33,8,-1)));
    check("two slopes and two stair flights exist",g.ramps.size()==2&&g_stairRecs.size()==2);
    // Loose budget protects against accidental high-poly skyline multiplication.
    extern size_t g_kitLastIndices,g_kitLastVerts;
    check("native geometry stays inside a practical draw/vertex budget",g_kitLastVerts<500000&&g_kitLastIndices<1500000&&g.colliders.size()<500);
    logLine("[sirocco] geometry verts=%zu indices=%zu colliders=%zu nav=%d",g_kitLastVerts,g_kitLastIndices,g.colliders.size(),g.nav.nodeCount());
    if(getenv("MW4_SIROCCO_DUMP"))for(float z=-49.5f;z<50;z+=1) {
        std::string row;for(float x=-51.5f;x<52;x+=1)row+=g.circleBlocked(x,z,0,.34f,1.8f,.5f)?'#':'.';
        logLine("[sirocco-plan] %s",row.c_str());
    }
    g.mapIndex=oldMap;g.buildLevel();
    logLine("[sirocco] %d pass, %d fail",pass,fail);
    return fail;
}
