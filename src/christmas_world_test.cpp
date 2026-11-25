#include "game.h"
#include "level_christmas.h"
#include "mapdef.h"
#include "level_kit.h"
#include <cmath>
#include <memory>
extern size_t g_kitLastIndices;

int runChristmasWorldTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[christmasworld] %s %s",ok?"PASS":"FAIL",name);};
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mute=true;
    const auto* d=mapDefByKey("christmas_valley");
    check("dedicated winter valley registered without replacing existing map ids",d&&d->id==30&&std::string(mapDef(29).key)=="knockout_stadium");
    if(!d)return failed;
    check("journey has genuine three-hundred by nine-hundred metre bounds",d->bounds.maxX-d->bounds.minX==300&&d->bounds.maxZ-d->bounds.minZ==900);
    const auto* r=pvpRulesForMap(d->id);std::string error;
    check("authored Christmas rules validate",r&&r->christmasAuthored&&pvpValidateRules(*r,error));
    if(!error.empty())logLine("[christmasworld] rules: %s",error.c_str());
    bool isolated=r!=nullptr;for(int m=0;m<PVP_COUNT;m++)isolated&=r&&r->supports(m)==(m==PVP_CHRISTMAS);
    check("valley only permits the dedicated PvP objective",isolated);
    g.mapIndex=d->id;g.buildLevel();
    bool valid=true;for(const auto& b:g.colliders)valid&=std::isfinite(b.mn.x+b.mn.y+b.mn.z+b.mx.x+b.mx.y+b.mx.z)&&b.mn.x<b.mx.x&&b.mn.y<b.mx.y&&b.mn.z<b.mx.z;
    check("all physical collision boxes finite with positive extents",valid);
    check("enormous map avoids allocating the generic half-metre navigation grid",!g.nav.ready());
    bool spawns=true;for(const auto& p:d->ffaSpawns)spawns&=!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.45f)&&p.z< -410;
    check("all sixteen start positions have capsule clearance and return to the beginning",spawns&&d->ffaSpawns.size()==16);
    check("five distinct shelter checkpoints cover the journey",christmasShelters().size()==5&&christmasShelters().front().z== -300&&christmasShelters().back().z==300);
    for(int i=0;i<(int)christmasShelters().size();i++){
        const Vec3 p=christmasShelters()[i];char label[180];
        snprintf(label,sizeof label,"shelter %d has grounded body clearance and real overhead ballistic cover",i+1);
        check(label,!g.circleBlocked(p.x,p.z,0,.34f,1.8f,.45f)&&!g.lineOfSight(p+Vec3(0,32,0),p+Vec3(0,1,0)));
        bool pile=false;for(auto q:christmasSnowPiles())if(length(q-p)<8&&!g.circleBlocked(q.x,q.z,0,.34f,1.8f,.45f))pile=true;
        snprintf(label,sizeof label,"shelter %d has accessible visible snowball replenishment within eight metres",i+1);check(label,pile);
    }
    Vec3 body=christmasRoute().front();float travelled=0;bool route=true;
    for(size_t i=1;i<christmasRoute().size();i++){
        const Vec3 target=christmasRoute()[i];int steps=0;
        while(length(Vec3(target.x-body.x,0,target.z-body.z))>.13f&&steps++<2000){
            Vec3 delta=target-body;delta.y=0;const float distance=length(delta);delta=delta/std::max(.001f,distance)*std::min(.18f,distance);
            const Vec3 before=body;g.moveCircle(body,.34f,delta,1.8f,.45f);travelled+=length(body-before);
            if(length(body-before)<.004f){route=false;logLine("[christmasworld] route blocked segment=%zu at=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f)",i,body.x,body.y,body.z,target.x,target.y,target.z);break;}
        }
        if(steps>=2000||!route){route=false;break;}
    }
    check("real player capsule can traverse the entire authored shelter route into the final house",route&&christmasInsideHouse(body)&&travelled>840);
    check("the arrival house blocks real overhead fire",!g.lineOfSight({0,35,426},{0,1,426}));
    check("the warm house has a clear walk-in doorway",g.lineOfSight({0,1,405},{0,1,426})&&!g.circleBlocked(0,426,0,.34f,1.8f,.45f));
    check("open crossing remains vulnerable to the flying hunter",g.lineOfSight({0,32,-225},{0,1,-225}));
    check("safe interior volume rejects outside and invalid coordinates",christmasInsideHouse({0,0,426})&&!christmasInsideHouse({0,0,413})&&!christmasInsideHouse({13,0,426})&&!christmasInsideHouse({0,24,426}));
    bool contained=true;for(int side:{-1,1}){
        Vec3 x(side*145.f,0,0),z(0,0,side*445.f);
        for(int i=0;i<70;i++){g.moveCircle(x,.34f,{side*.2f,0,0},1.8f,.45f);g.moveCircle(z,.34f,{0,0,side*.2f},1.8f,.45f);}
        contained&=std::fabs(x.x)<150&&std::fabs(z.z)<450;
    }
    check("snowbank perimeter keeps grounded players in the map",contained);
    bool chunks=g_levelChunks.size()>30;for(const auto& c:g_levelChunks)chunks&=std::fabs(c.mn.x)<10000&&std::fabs(c.mx.z)<10000;
    check("warm point lighting and finite spatial chunk bounds are actually built",g.lamps.size()>=12&&chunks);
    // GPU upload is intentionally absent in headless mode; use the author's
    // actual CPU index count instead of empty GPU mesh handles.
    const size_t triangles=g_kitLastIndices/3;
    logLine("[christmasworld] world metrics: %zu colliders, %zu lights, %zu chunks, %zu authored triangles, route %.1fm",g.colliders.size(),g.lamps.size(),g_levelChunks.size(),triangles,travelled);
    check("authored world remains below the two-million-triangle safety ceiling",triangles>20000&&triangles<2000000&&g.colliders.size()<1800);
    logLine("[christmasworld] %d pass, %d fail",passed,failed);return failed;
}
