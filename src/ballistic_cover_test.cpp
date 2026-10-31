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
    g.smokes=savedSmoke;g.mapIndex=savedMap;g.buildLevel();
    logLine("[ballistic-cover-test] ---- %d failed ----",failures);
    return failures;
}
