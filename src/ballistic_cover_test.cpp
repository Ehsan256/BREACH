// Visible cover versus its deliberately conservative movement envelope.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <functional>
#define private public
#include "game.h"
#undef private
#include "level_kit.h"
#include "level_audit.h"
#include "level_pool.h"
#include "level_shipment_source.h"

int runBallisticCoverTests(Game& g) {
    int failures=0;
    auto check=[&](bool ok,const char* name){logLine("[ballistic-cover-test] %s %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    const int savedMap=g.mapIndex;
    const auto savedSmoke=g.smokes;g.smokes.clear();
    auto clear=[&]() {
        for(auto& mesh:g.levelMeshes)mesh.destroy();
        g.colliders.clear();g.ramps.clear();g.lamps.clear();g.trav.clear();
    };
    auto shot=[&](const Vec3& origin,const Vec3& direction,float distance) {
        float t=0;Vec3 normal;return g.rayBallistic(origin,direction,distance,t,normal);
    };
    auto proxyShot=[&](const Vec3& origin,const Vec3& direction,float distance) {
        float t=0;Vec3 normal;return g.rayWorldBrute(origin,direction,distance,t,normal);
    };
    // Independent dimensions of the five civilian cabs; APC view slits are armour.
    struct Cab { float width,sill,roof,z,len; };
    const Cab cabs[]={{1.82f,.96f,1.41f,-.25f,2.f},{1.95f,1.12f,1.64f,-.55f,1.7f},
        {2.f,1.35f,2.376f,1.425f,1.95f},{1.82f,1.12f,1.71f,-.2f,1.6f},{2.5f,1.62f,2.57f,2.3f,1.9f}};
    for(int kind=0;kind<5;kind++)for(bool wreck:{false,true})for(float yaw:{0.f,.37f,PI*.5f,PI*1.23f}) {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        const Vec3 base(3,2,-5);const Mat4 m=matTY(base,yaw),r=Mat4::rotationY(yaw);const auto& c=cabs[kind];
        k.car(base,yaw,Vec3(.5f),wreck,kind);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        const float y=(c.sill+c.roof)*.5f;
        bool open=true;
        for(float z:{c.z-c.len*.23f,c.z+c.len*.23f})for(int side:{-1,1})
            open&=!shot(m.transformPoint({side*(c.width*.5f+.06f),y,z}),r.transformPoint({(float)-side,0,0}),c.width+.12f);
        // Windscreen to the empty cab centre, without extending into a van/truck's cargo.
        open&=!shot(m.transformPoint({0,y,c.z+c.len*.5f+.1f}),r.transformPoint({0,0,-1}),c.len*.5f);
        const Vec3 oblique(c.width+.12f,.04f,-c.len*.1f);
        open&=!shot(m.transformPoint({-c.width*.5f-.06f,y,c.z+c.len*.28f}),r.transformDir(normalize(oblique)),length(oblique));
        char name[160];snprintf(name,sizeof name,"vehicle %d wreck=%d yaw=%.2f: side windows and windscreen pass bullets",kind,wreck,yaw);
        check(open,name);
        const bool cover=shot(m.transformPoint({0,c.roof+.15f,c.z}),{0,-1,0},.3f)&&
            shot(m.transformPoint({c.width*.5f+.1f,c.sill-.2f,c.z}),r.transformPoint({-1,0,0}),c.width+.2f)&&
            shot(m.transformPoint({c.width*.5f+.1f,y,c.z+c.len*.5f-.06f}),r.transformDir({-1,0,0}),c.width+.2f);
        snprintf(name,sizeof name,"vehicle %d wreck=%d yaw=%.2f: roof, body and pillars remain cover",kind,wreck,yaw);check(cover,name);
    }
    for(float yaw:{0.f,90.f,37.f})for(bool solid:{false,true}) {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);GeoItem window;
        window.id="window_regression";window.kind=GK_WINDOW;window.pos={3,1,4};window.dim={2,1.4f,.3f};window.yawDeg=yaw;
        if(!solid)window.flags=0;
        buildManifest(k,{window});g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        const Vec3 along(std::cos(yaw*PI/180),0,std::sin(yaw*PI/180)),normal(-along.z,0,along.x);
        const Vec3 center=window.pos+Vec3(0,.7f,0);
        check(shot(center+normal, -normal,2)==solid,"manifest window centre obeys open-frame / solid-pane authoring at every yaw");
        check(shot(center+along+normal,-normal,2),"manifest window jamb remains solid cover at every yaw");
    }
    {
        MeshBuilder mesh;mesh.addBox({0,0,0},{2,2,2},{1,1,1});
        BallisticWorld world;world.build(&mesh,1,{});
        float t=0;Vec3 normal;
        check(world.ray({0,0,0},{1,0,0},3,t,normal)&&std::fabs(t-1)<.0001f&&normal.x<-.99f,
            "a ray starting inside visible cover hits its exit surface with an opposing normal");
    }
    {
        MeshBuilder mesh;mesh.addBox({0,0,-6},{2,2,2},{1,1,1});mesh.addBox({0,0,-2},{2,2,2},{1,1,1});
        BallisticWorld world;world.build(&mesh,1,{});float t=0;Vec3 normal;
        check(world.ray({0,0,0},{0,0,-1},20,t,normal)&&std::fabs(t-1)<.0001f&&
            !world.ray({0,0,0},{0,0,-1},.9f,t,normal),
            "closest visible cover wins regardless of insertion order and obeys the ray limit");
    }
    {
        MeshBuilder mesh;mesh.addBox({100,0,0},{1,1,.2f},{1,1,1});
        BallisticWorld world;world.build(&mesh,1,{});float t=0;Vec3 normal;
        const Vec3 direction=normalize(Vec3(1,-.005f,.0001f));
        check(world.ray({-100,1.5f,0},direction,300,t,normal)&&t>199&&t<201&&normal.y>.99f,
            "a long sniper ray grazing a thin visible surface retains its hit");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        k.railing({-2,0,0},{2,0,0},1.05f,{.4f,.4f,.4f},true);
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        check(proxyShot({.35f,.35f,2},{0,0,-1},4)&&!shot({.35f,.35f,2},{0,0,-1},4),"a bullet passes between visible railing posts and bars despite the movement envelope");
        check(shot({2.f/3.f,.35f,2},{0,0,-1},4),"a visible railing post still stops the bullet");
        check(shot({.35f,1.05f,2},{0,0,-1},4),"a visible railing top bar still stops the bullet");
        Vec3 walker(.35f,0,2);g.moveCircle(walker,.36f,{0,0,-4},1.8f,.5f);
        check(walker.z>.4f,"the same open railing still safely blocks the walker");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        const Vec3 center(0,1,0),size(2,2,2);
        k.rbox(MAT_METAL,Mat4::translation(center),size,.35f,{.5f,.5f,.5f},4,1.f);
        k.colYaw(center,size,0);
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        check(proxyShot({.95f,1.95f,3},{0,0,-1},6)&&!shot({.95f,1.95f,3},{0,0,-1},6),"a rounded prop's absent top corner does not become an invisible bullet wall");
        check(shot({0,1,3},{0,0,-1},6),"the rounded prop's actual solid body remains cover");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        const float yaw=PI*.25f;
        k.car({0,0,0},yaw,{.55f,.55f,.55f},false,1);
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        // This point lies in the corner of the yawed cab's enclosing AABB,
        // but over the visible low hood, ahead of the actual cab.
        const Vec3 cab=Mat4::rotationY(yaw).transformPoint({0,0,-.55f});
        Vec3 point=cab+Vec3(1.15f,2.f,1.15f);
        check(proxyShot(point,{0,-1,0},.75f)&&!shot(point,{0,-1,0},.75f),"a rotated pickup cab envelope does not block air over the hood");
        Vec3 roof=cab+Vec3(0,2.f,0);
        check(shot(roof,{0,-1,0},.75f),"the rotated pickup's visible cab roof still stops the bullet");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        k.chainlink({-2,0,0},{2,0,0},2.4f,{},true);
        bool flags=!g.colliders.empty();
        for(const auto& b:g.colliders)flags&=(b.flags&(CF_NO_BULLET|CF_NO_VISION))==(CF_NO_BULLET|CF_NO_VISION);
        check(flags,"authored chainlink colliders carry their bullet/vision pass-through policy");
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        check(!shot({.35f,.2f,2},{0,0,-1},4)&&g.lineOfSight({.35f,.2f,2},{.35f,.2f,-2}),"chainlink wire visuals preserve the authored bullet and sight pass-through rule");
        Vec3 walker(.35f,0,2);g.moveCircle(walker,.36f,{0,0,-4},1.8f,.5f);
        check(walker.z>.38f,"shoot-through chainlink still stops walkers");
    }
    for(int flags:{(int)CFP_GLASS_SHOOT,(int)CFP_GLASS_SOLID}) {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        k.box(MAT_WHITE,{0,1.5f,0},{4,3,.06f},{.4f,.6f,.7f},true,1.f);
        k.col.back().flags=(unsigned char)flags;
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        const bool hit=shot({0,1.4f,2},{0,0,-1},4);
        check(hit==(flags==CFP_GLASS_SOLID),flags==CFP_GLASS_SHOOT?
            "shoot-through glass remains shoot-through despite its visible tint mesh":
            "solid glass still blocks bullets despite being transparent to sight");
        check(g.lineOfSight({0,1.4f,2},{0,1.4f,-2}),"both authored glass types retain their vision-pass rule");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        g.trav.addWater(-2,-2,2,2,1,0,.7f,-1);
        k.plane(MAT_METAL,{0,0,0},4,4,{.2f,.4f,.6f},1,.96f);
        k.plane(MAT_CONCRETE,{0,0,0},4,4,{.5f,.5f,.5f},1,0);
        k.finish(g.levelMeshes);g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        float t=0;Vec3 normal;
        check(g.rayBallistic({0,2,0},{0,-1,0},4,t,normal)&&std::fabs(t-2)<.001f,
            "water's visual surface does not stop a bullet before the visible floor beneath it");
    }
    {
        clear();LevelKit k(g.colliders,g.lamps,g.ramps);
        k.forklift({0,0,0},0,Vec3(.5f));k.shelf({5,0,0},0,2,3,1);
        k.fenceLine({8,0,0},{12,0,0},2,Vec3(.5f));k.pallet({15,0,0},0);
        g.buildCollisionGrid();g.buildBallisticWorld(k.mb,MAT_COUNT);
        check(!shot({2,1.5f,0},{-1,0,0},4)&&shot({0,2.2f,-.1f},{0,-1,0},.4f),"forklift cab is open between its solid roof supports");
        check(!shot({5,2.65f,1},{0,0,-1},2)&&shot({5.96f,2.65f,1},{0,0,-1},2),"shelf gaps pass bullets while the uprights remain cover");
        check(!shot({9,.6f,1},{0,0,-1},2)&&shot({10,1,1},{0,0,-1},2),"fence gaps pass bullets while visible rails remain cover");
        check(!shot({15.2f,.065f,1},{0,0,-1},2)&&shot({15.24f,.5f,0},{0,-1,0},.5f),"pallet openings pass bullets while wooden slats remain cover");
    }
    struct PlacedCar { Vec3 base;float yaw;int kind; };
    std::vector<PlacedCar> cars;std::vector<GeoItem> windows;
    auto savedCars=std::move(g_carAuditHook);auto savedManifest=std::move(g_manifestAuditHook);
    g_carAuditHook=[&](Vec3 base,float yaw,int kind){cars.push_back({base,yaw,kind});};
    g_manifestAuditHook=[&](const GeoItem& it){if(it.kind==GK_WINDOW)windows.push_back(it);};
    int totalCars=0,totalWindows=0,totalGlass=0,auditedMaps=0;
    for(int map=0;map<mapDefCount();map++) {
        if(map==poolMapId()&&!poolAssetsAvailable()) {
            logLine("[ballistic-cover-test] SKIP Pool Day: optional original assets not installed");
            continue;
        }
        if(std::string(mapDef(map).key)=="mp_shipment"&&!shipmentSourceAssetsAvailable()) {
            logLine("[ballistic-cover-test] SKIP Shipment Source: optional original assets not installed");
            continue;
        }
        cars.clear();windows.clear();g.mapIndex=map;g.buildLevel();
        ++auditedMaps;
        int bad=0,probes=0,glass=0;
        auto probe=[&](const char* label,Vec3 from,Vec3 dir,float dist,bool wantHit) {
            probes++;if(shot(from,dir,dist)==wantHit)return;
            bad++;logLine("[ballistic-cover-test] map=%s %s at (%.2f,%.2f,%.2f) dir (%.2f,%.2f,%.2f) expected %s",
                mapDef(map).key,label,from.x,from.y,from.z,dir.x,dir.y,dir.z,wantHit?"cover":"opening");
        };
        for(const auto& car:cars) {
            const Mat4 m=matTY(car.base,car.yaw),r=Mat4::rotationY(car.yaw);
            if(car.kind==5) {
                probe("APC armour",m.transformPoint({2,1.5f,0}),r.transformDir({-1,0,0}),4,true);continue;
            }
            const auto& c=cabs[car.kind];const float y=(c.sill+c.roof)*.5f;
            for(float z:{c.z-c.len*.23f,c.z+c.len*.23f})for(int side:{-1,1})
                probe("vehicle side window",m.transformPoint({side*(c.width*.5f+.06f),y,z}),r.transformDir({(float)-side,0,0}),c.width+.12f,false);
            probe("vehicle windscreen",m.transformPoint({0,y,c.z+c.len*.5f+.1f}),r.transformDir({0,0,-1}),c.len*.5f,false);
            probe("vehicle roof",m.transformPoint({0,c.roof+.15f,c.z}),{0,-1,0},.3f,true);
            probe("vehicle body",m.transformPoint({c.width*.5f+.1f,c.sill-.2f,c.z}),r.transformDir({-1,0,0}),c.width+.2f,true);
        }
        for(const auto& window:windows) {
            const float yaw=window.yawDeg*PI/180;
            const Vec3 along(std::cos(yaw),0,std::sin(yaw)),normal(-along.z,0,along.x);
            const float depth=window.dim.z*.5f+.08f;
            for(float side:{-.25f,0.f,.25f}) {
                const Vec3 center=window.pos+Vec3(0,window.dim.y*.5f,0)+along*(side*window.dim.x);
                probe(window.id.c_str(),center+normal*depth,-normal,2*depth,(window.flags&GF_BLOCK_BULLETS)!=0);
                probe(window.id.c_str(),center-normal*depth,normal,2*depth,(window.flags&GF_BLOCK_BULLETS)!=0);
            }
        }
        for(const auto& pane:g.colliders)if(pane.mat==MAT_WHITE&&(pane.flags&CF_NO_VISION)) {
            const Vec3 size=pane.size(),center=pane.center();
            const Vec3 normal=size.x<size.z?Vec3(1,0,0):Vec3(0,0,1);
            if(std::min(size.x,size.z)>.1f)continue;
            glass++;probe("authored glass",center+normal*.12f,-normal,.24f,!(pane.flags&CF_NO_BULLET));
        }
        char name[180];snprintf(name,sizeof name,"map %d %s: %d vehicles, %d manifest windows, %d glass panes, %d probes",map,mapDef(map).key,(int)cars.size(),(int)windows.size(),glass,probes);
        check(g.ballisticWorld.ready()&&bad==0,name);
        totalCars+=(int)cars.size();totalWindows+=(int)windows.size();totalGlass+=glass;
    }
    g_carAuditHook=std::move(savedCars);g_manifestAuditHook=std::move(savedManifest);
    logLine("[ballistic-cover-test] audited %d maps, %d vehicles, %d manifest windows, %d glass panes",auditedMaps,totalCars,totalWindows,totalGlass);
    g.smokes=savedSmoke;g.mapIndex=savedMap;g.buildLevel();
    logLine("[ballistic-cover-test] ---- %d failed ----",failures);
    return failures;
}
