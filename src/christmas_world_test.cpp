#include "game.h"
#include "level_christmas.h"
#include "mapdef.h"
#include "level_kit.h"
#include "christmas_structure.h"
#include <cmath>
#include <memory>
extern size_t g_kitLastIndices;
const std::vector<Vec3>& christmasKingdomSideRoute(int side);

int runChristmasWorldTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[christmasworld] %s %s",ok?"PASS":"FAIL",name);};
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mute=true;
    const auto* d=mapDefByKey("christmas_valley");
    check("dedicated winter valley registered without replacing existing map ids",d&&d->id==30&&std::string(mapDef(29).key)=="knockout_stadium");
    if(!d)return failed;
    check("winter journey remains intact with northern kingdom extension",d->bounds.maxX-d->bounds.minX==300&&d->bounds.minZ==-585&&d->bounds.maxZ==1060);
    const auto* r=pvpRulesForMap(d->id);std::string error;
    check("authored Christmas rules validate",r&&r->christmasAuthored&&pvpValidateRules(*r,error));
    if(!error.empty())logLine("[christmasworld] rules: %s",error.c_str());
    bool isolated=r!=nullptr;for(int m=0;m<PVP_COUNT;m++)isolated&=r&&r->supports(m)==(m==PVP_CHRISTMAS);
    check("valley only permits the dedicated PvP objective",isolated);
    g.mapIndex=d->id;g.buildLevel();
    bool valid=true;for(const auto& b:g.colliders)valid&=std::isfinite(b.mn.x+b.mn.y+b.mn.z+b.mx.x+b.mx.y+b.mx.z)&&b.mn.x<b.mx.x&&b.mn.y<b.mx.y&&b.mn.z<b.mx.z;
    check("all physical collision boxes finite with positive extents",valid);
    check("enormous map avoids allocating the generic half-metre navigation grid",!g.nav.ready());
    bool spawns=true;for(const auto& p:d->ffaSpawns)spawns&=!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.45f)&&p.z<christmasZ(-410);
    check("all sixteen start positions have capsule clearance and return to the beginning",spawns&&d->ffaSpawns.size()==16);
    check("five shelter checkpoints use the same expanded coordinate contract",christmasShelters().size()==5&&christmasShelters().front().z==christmasZ(-300)&&christmasShelters().back().z==christmasZ(300));
    for(int i=0;i<(int)christmasShelters().size();i++){
        const Vec3 p=christmasShelters()[i];char label[180];
        snprintf(label,sizeof label,"shelter %d has grounded body clearance and real overhead ballistic cover",i+1);
        check(label,!g.circleBlocked(p.x,p.z,0,.34f,1.8f,.45f)&&!g.lineOfSight(p+Vec3(0,32,0),p+Vec3(0,1,0)));
        bool pile=false;for(auto q:christmasSnowPiles())if(length(q-p)<9&&!g.circleBlocked(q.x,q.z,0,.34f,1.8f,.45f))pile=true;
        snprintf(label,sizeof label,"shelter %d has accessible visible snowball replenishment within nine metres",i+1);check(label,pile);
    }
    // Trace directly across the authored snow surface at every representative
    // roof joint. Neither endpoint reaches the old flat ceiling below, so a
    // misplaced or separated stepped collision slab cannot hide the failure.
    bool roofSeams=true;const Vec3 logging=CHRISTMAS_SHELTERS[0];
    const float roofHalf=9.5f,rise=6.2f*.47f;
    for(int i=1;i<16;i++){
        float x=-roofHalf+i*(19.f/16.f);const float y=6.2f+rise*(1-std::fabs(x)/roofHalf)+.15f;
        const Vec3 seam=logging+Vec3(x,y,3.17f);
        roofSeams&=!g.lineOfSight(seam+Vec3(-.8f,.42f,-.6f),seam+Vec3(.8f,-.42f,.6f));
    }
    check("pristine sloped roof cells block oblique rays across every sampled width seam",roofSeams);
    roofSeams=true;for(int i=3;i<25;i++){
        const float z=-christmasZ(13)+i*(christmasZ(26)/28.f),x=2.17f;
        const Vec3 seam=logging+Vec3(x,6.2f+rise*(1-std::fabs(x)/roofHalf)+.15f,z);
        roofSeams&=!g.lineOfSight(seam+Vec3(-.1f,.35f,-.8f),seam+Vec3(.1f,-.35f,.8f));
    }
    check("pristine sloped roof cells block oblique rays across every sampled length seam",roofSeams);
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
    check("real player capsule traverses over1100m through all shelters into the final house",route&&christmasInsideHouse(body)&&travelled>1100);
    check("the arrival house blocks real overhead fire",!g.lineOfSight(christmasStretchZ({0,35,426}),christmasStretchZ({0,1,426})));
    check("the warm house has a clear walk-in doorway",g.lineOfSight(christmasStretchZ({0,1,405}),christmasStretchZ({0,1,426}))&&!g.circleBlocked(0,christmasZ(426),0,.34f,1.8f,.45f));
    check("open crossing remains vulnerable to the flying hunter",g.lineOfSight(christmasStretchZ({0,32,-225}),christmasStretchZ({0,1,-225})));
    check("safe interior volume rejects old house and outside coordinates",christmasInsideHouse(christmasStretchZ({0,0,426}))&&!christmasInsideHouse({0,0,426})&&!christmasInsideHouse(christmasStretchZ({0,0,413}))&&!christmasInsideHouse(christmasStretchZ({13,0,426}))&&!christmasInsideHouse(christmasStretchZ({0,24,426})));
    bool contained=true;for(int side:{-1,1}){
        Vec3 x(side*145.f,0,0),z(0,0,side<0?-christmasZ(445.f):christmasZ(436.5f));
        for(int i=0;i<70;i++){g.moveCircle(x,.34f,{side*.2f,0,0},1.8f,.45f);g.moveCircle(z,.34f,{0,0,side*.2f},1.8f,.45f);}
        contained&=std::fabs(x.x)<150&&std::fabs(z.z)<CHRISTMAS_WORLD_HALF_Z;
    }
    check("snowbank perimeter keeps grounded players in the map",contained);
    // Previously the mountains were only visual triangle fans, with a box
    // behind their foothills. Test the actual rendered slopes inside that old
    // boundary, not just whether players eventually stop at the map edge.
    bool slopes=true,raySlopes=true,solidInterior=true;int slopeSamples=0;
    for(int side:{-1,1})for(float z=-570;z<=570;z+=11.3f)for(float x=132;x<=148;x+=3.1f){
        Vec3 normal;const float h=christmasMountainSupport(side*x,z,0,&normal);if(h<2||h>38)continue;
        ++slopeSamples;slopes&=g.circleBlocked(side*x,z,0,.34f,1.8f,.45f);
        float t=100;Vec3 n;const Vec3 at(side*x,h,z);
        raySlopes&=christmasMountainRay({side*x,100,z},{0,-1,0},100,t,n)&&std::fabs(t-(100-h))<.015f;
        t=1;raySlopes&=christmasMountainRay(at+normal*.4f,-normal,1,t,n)&&std::fabs(t-.4f)<.03f;
        t=100;raySlopes&=g.rayWorld({side*x,100,z},{0,-1,0},100,t,n)&&t<=100-h+.03f;
        t=100;raySlopes&=g.rayBallistic({side*x,100,z},{0,-1,0},100,t,n)&&t<=100-h+.03f;
        solidInterior&=!g.lineOfSight(at+Vec3(0,4,0),{side*x,.7f,z});
    }
    check("visible mountain interiors before the old perimeter wall block cookie capsules",slopeSamples>200&&slopes);
    check("mountain ground and oblique rays agree with rendered faces and ballistic cover",slopeSamples>200&&raySlopes);
    check("Santa line of sight cannot pass into solid mountain interiors",slopeSamples>200&&solidInterior);
    bool sweeps=true;int sweepSamples=0;
    for(int side:{-1,1})for(float z=-565;z<=565;z+=13.7f){
        Vec3 body(side*123.f,0,z);if(g.circleBlocked(body.x,body.z,0,.34f,1.8f,.45f))continue;
        ++sweepSamples;
        for(int i=0;i<85;i++){
            const float previousY=body.y;g.moveCircle(body,.34f,{side*.45f,0,(i%2?.12f:-.12f)},1.8f,.45f);
            const float support=christmasMountainSupport(body.x,body.z,.34f);
            sweeps&=support<=previousY+.451f;
            body.y=g.groundHeightAt(body.x,body.z,.34f,body.y,.45f);
            sweeps&=body.y+.002f>=support;
        }
    }
    check("grounded diagonal sweeps across both mountain flanks never enter hidden geometry",sweepSamples>100&&sweeps);
    bool endRidges=true;int endSamples=0;
    for(int side:{-1,1})for(float x=-142;x<=142;x+=5.3f)for(float z=575;z<=590;z+=2.1f){
        const float h=christmasMountainSupport(x,side*z);if(h<1.8f)continue;
        ++endSamples;endRidges&=g.circleBlocked(x,side*z,0,.34f,1.8f,.45f);
        float t=70;Vec3 n;endRidges&=g.rayWorld({x,70,side*z},{0,-1,0},70,t,n)&&t<=70-h+.02f;
    }
    check("north south ridges and corner overlaps are solid after the map stretch",endSamples>100&&endRidges);
    bool openRoute=true;for(auto p:christmasRoute())openRoute&=christmasMountainSupport(p.x,p.z,1)==0;
    for(auto p:christmasDistricts())openRoute&=christmasMountainSupport(p.x,p.z,1)==0;
    check("mountain collision leaves every route district and final house entrance clear",openRoute&&christmasMountainSupport(0,christmasZ(415),2)==0);
    bool chunks=g_levelChunks.size()>30;for(const auto& c:g_levelChunks)chunks&=std::fabs(c.mn.x)<10000&&std::fabs(c.mx.z)<10000;
    check("warm point lighting and finite spatial chunk bounds are actually built",g.lamps.size()>=12&&chunks);
    // GPU upload is intentionally absent in headless mode; use the author's
    // actual CPU index count instead of empty GPU mesh handles.
    size_t triangles=g_kitLastIndices/3;const auto& defs=christmasStructureLayout();
    for(const auto& d:defs)for(const auto& s:d.surfaces)triangles+=s.mesh.indices.size()/3;
    bool districts=christmasDistricts().size()==6;for(auto p:christmasDistricts())districts&=!g.circleBlocked(p.x,p.z,p.y,.34f,1.8f,.45f);
    check("six new usable districts have grounded player clearance",districts);
    check("house walls and doors are captured for stage-specific siege destruction",!g.christmasStructures.house.empty()&&!g.christmasStructures.doors.empty()&&g.christmasHouseIntegrity()==1);
    bool sealed=true;for(float x:{-110.f,-45.f,0.f,45.f,110.f}){Vec3 p(x,0,570);for(int i=0;i<80;i++)g.moveCircle(p,.34f,{0,0,.2f},1.8f,.45f);sealed&=p.z<574;}
    check("Hunt portal cannot be bypassed through exterior flanks",sealed&&!g.lineOfSight({0,1,568},{0,1,600}));
    g.christmas.stage=CHRISTMAS_SIEGE;++g.christmas.stageSerial;g.christmasSiegeWorldUpdate(0);
    check("Siege keeps kingdom sealed and activates the front door",!g.lineOfSight({0,1,568},{0,1,600})&&!g.lineOfSight({0,1,532},{0,1,545}));
    g.christmas.stage=CHRISTMAS_KINGDOM;++g.christmas.stageSerial;g.christmasSiegeWorldUpdate(0);
    check("Kingdom opens both entry doors for the chase",g.lineOfSight({0,1,568},{0,1,600})&&g.lineOfSight({0,1,532},{0,1,545}));
    Vec3 runner=christmasKingdomRoute().front();bool escapeRoute=true;float kingdomDistance=0;
    for(size_t i=1;i<christmasKingdomRoute().size();i++){
        const auto target=christmasKingdomRoute()[i];int steps=0;
        while(length(Vec3(target.x-runner.x,0,target.z-runner.z))>.13f&&steps++<2200){
            Vec3 delta=target-runner;delta.y=0;const float distance=length(delta);delta=delta/std::max(.001f,distance)*std::min(.18f,distance);
            const Vec3 before=runner;g.moveCircle(runner,.34f,delta,1.8f,.45f);runner.y=g.groundHeightAt(runner.x,runner.z,.34f,runner.y,.45f);kingdomDistance+=length(runner-before);
            if(length(runner-before)<.004f){escapeRoute=false;logLine("[christmasworld] kingdom blocked segment=%zu at=(%.2f,%.2f,%.2f) target=(%.2f,%.2f,%.2f)",i,runner.x,runner.y,runner.z,target.x,target.y,target.z);break;}
        }if(steps>=2200||!escapeRoute){escapeRoute=false;break;}
    }
    check("real cookie capsule traverses kingdom turns bridges and the lake shore",escapeRoute&&christmasHoneyLakeContains(runner)&&kingdomDistance>400&&kingdomDistance<650);
    bool sideRoutes=true;
    for(int side:{-1,1}){
        const auto& lane=christmasKingdomSideRoute(side);Vec3 at=lane.front();
        for(size_t i=1;i<lane.size();i++){
            int steps=0;while(length(Vec3(lane[i].x-at.x,0,lane[i].z-at.z))>.13f&&steps++<2200){
                Vec3 delta=lane[i]-at;delta.y=0;const float distance=length(delta);delta=delta/std::max(.001f,distance)*std::min(.18f,distance);
                const Vec3 before=at;g.moveCircle(at,.34f,delta,1.8f,.45f);at.y=g.groundHeightAt(at.x,at.z,.34f,at.y,.45f);
                if(length(at-before)<.004f){sideRoutes=false;logLine("[christmasworld] side route blocked side=%d segment=%zu at=(%.2f,%.2f,%.2f)",side,i,at.x,at.y,at.z);break;}
            }if(steps>=2200||!sideRoutes){sideRoutes=false;break;}
        }sideRoutes&=christmasHoneyLakeContains(at);
    }
    check("both covered flank routes cross their real bridges and reach the lake",sideRoutes);
    check("honey lake trigger matches the authored luminous final shoreline",christmasHoneyLakeContains({0,0,954})&&!christmasHoneyLakeContains({0,0,920})&&!christmasHoneyLakeContains({90,0,960}));
    logLine("[christmasworld] world metrics: %zu colliders, %zu cells, %zu lights, %zu chunks, %zu total authored triangles, route %.1fm",g.colliders.size(),defs.size(),g.lamps.size(),g_levelChunks.size(),triangles,travelled);
    check("static plus dynamic geometry stays under two million triangles and bounded cells",triangles>20000&&triangles<2000000&&defs.size()<=CHRISTMAS_STRUCTURE_LIMIT&&g.colliders.size()<CHRISTMAS_STRUCTURE_LIMIT+1800);
    logLine("[christmasworld] %d pass, %d fail",passed,failed);return failed;
}
