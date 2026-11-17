#include "vegetation.h"
#include "level_kit.h"
#include "ballistic_world.h"
#include "instance_batch.h"
#include "material_loader.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
using Triangle=std::array<float,9>;
std::vector<Triangle> triangles(const LevelKit& kit) {
    std::vector<Triangle> result;
    auto append=[&](const MeshBuilder& mesh) {
        for(size_t i=0;i+2<mesh.indices.size();i+=3) {
            Triangle t;
            for(int k=0;k<3;k++) {
                const auto& p=mesh.vertices[mesh.indices[i+k]].pos;
                t[k*3]=p.x;t[k*3+1]=p.y;t[k*3+2]=p.z;
            }
            result.push_back(t);
        }
    };
    for(const auto& mesh:kit.mb)append(mesh);
    append(kit.naturePhysics);
    append(kit.retainedStaticPhysics);
    std::sort(result.begin(),result.end());return result;
}
void natureFixture(LevelKit& kit,bool retainGround=false) {
    kit.desertPalette=true;
    if(retainGround)kit.meshOverride=&kit.retainedStaticPhysics;
    kit.plane(MAT_GROUND,{0,0,0},14,14,{1,1,1},2,0);
    kit.puddle({2,0,2},1,.8f,.3f);
    kit.cylM(MAT_WHITE,Mat4::translation({2,.02f,2}),1.4f,.015f,{.12f,.36f,.42f},22,3,true);
    kit.meshOverride=nullptr;
    kit.box(MAT_CONCRETE,{8,1,8},{1,2,1},{1,1,1},true);
    kit.bush({0,0,0},1.4f,{.22f,.4f,.16f});
    kit.palm({4,0,0},8,.15f,2.4f);
    kit.dryShrub({-4,0,0},1.1f);
    kit.rock({0,0,4},{1,.8f,1},{.6f,.5f,.4f},true);
    kit.cactus({-3,0,3},2.1f);
}
}

int runVegetationTests() {
    int failed=0,passed=0;
    auto check=[&](bool ok,const char* name){logLine("[vegetationtest] %s %s",ok?"PASS":"FAIL",name);ok?passed++:failed++;};
    check(instanceBoundsVisible(Mat4(),{-.5f,-.5f,-.5f},{.5f,.5f,.5f})&&
        instanceBoundsVisible(Mat4(),{.9f,0,0},{1.2f,.1f,.1f})&&
        !instanceBoundsVisible(Mat4(),{2,0,0},{3,.1f,.1f})&&
        !instanceBoundsVisible(Mat4(),{0,0,-3},{.1f,.1f,-2}),
        "cell bounds retain intersecting cells and reject both clipped sides");
    try {
        auto source=loadGraphicsShader("shaders/foliage.frag.glsl");
        auto shadow=loadGraphicsShader("shaders/foliage_shadow.frag.glsl");
        check(source.find("#include")==std::string::npos&&shadow.find("#include")==std::string::npos&&
            source.find("void foliageCoverage")!=std::string::npos&&shadow.find("void foliageCoverage")!=std::string::npos,
            "color and shadow variants resolve the shared alpha/LOD coverage source");
    } catch(const std::exception& e){logLine("[vegetationtest] FAIL shader assembly: %s",e.what());failed++;}
    std::vector<AABB> originalCols,instanceCols;std::vector<Lamp> lamps;std::vector<Ramp> ramps;
    vegetationBeginMap(false);
    LevelKit original(originalCols,lamps,ramps);natureFixture(original);
    const auto reference=triangles(original);
    vegetationBeginMap(true);
    const size_t decorative=vegetationCount();
    LevelKit instanced(instanceCols,lamps,ramps);natureFixture(instanced,true);
    check(vegetationUseInstances()&&vegetationCount()==decorative+9&&
        !instanced.naturePhysics.indices.empty()&&instanced.meshOverride==nullptr,
        "bush clump, palm, dry shrub, rock and cactus queue independently of decorative grass and restore the mesh target");
    check(original.rngState==instanced.rngState&&reference==triangles(instanced),
        "visual replacement preserves every original bullet triangle and subsequent map RNG state");
    bool same=originalCols.size()==instanceCols.size();
    for(size_t i=0;same&&i<originalCols.size();i++)same=
        length2(originalCols[i].mn-instanceCols[i].mn)==0&&length2(originalCols[i].mx-instanceCols[i].mx)==0&&
        originalCols[i].mat==instanceCols[i].mat&&originalCols[i].flags==instanceCols[i].flags;
    check(same,"placed model changes preserve walker bounds, flags and physical materials");
    BallisticWorld nativeWorld,instanceWorld;
    nativeWorld.build(original.mb,MAT_COUNT,originalCols);
    auto previous=std::move(g_buildBallisticHook);
    g_buildBallisticHook=[&](const MeshBuilder* meshes,int count){instanceWorld.build(meshes,count,instanceCols);};
    Mesh output[MAT_COUNT];instanced.finish(output);
    g_buildBallisticHook=std::move(previous);
    bool sameRays=true;int hits=0;
    for(unsigned i=0;i<300;i++) {
        Vec3 origin(-6+12*hashf(i+17),.15f+9*hashf(i+83),-7);
        Vec3 direction=normalize(Vec3(-5+10*hashf(i+151),5*hashf(i+229),0)-origin);
        float first=0,second=0;Vec3 a,b;
        bool x=nativeWorld.ray(origin,direction,30,first,a),y=instanceWorld.ray(origin,direction,30,second,b);
        if(x)hits++;
        sameRays&=x==y&&(!x||(std::fabs(first-second)<1e-5f&&length2(a-b)<1e-6f));
    }
    check(sameRays&&hits>30,"finish publishes the retained geometry to ballistics with identical sampled hits and normals");
    bool restored=true;
    for(int mat=0;mat<MAT_COUNT;mat++)if(mat!=MAT_STUCCO)restored&=instanced.mb[mat].indices.empty();
    check(restored&&instanced.mb[MAT_WHITE].indices.empty(),"retained nature triangles are removed before visible AO/chunk baking");
    for(auto& mesh:output)mesh.destroy();levelChunksClear();
    const size_t beforeTrees=vegetationCount();
    vegetationAdd(VEG_TREE,{-3,0,0},9.5f,19);vegetationAdd(VEG_TREE,{3,0,0},7.8f,20);
    check(vegetationCount()==beforeTrees+2&&original.rngState==instanced.rngState,
        "temperate trees queue independently without consuming the map construction RNG");
    vegetationAdd(VEG_DEAD_TREE,{-3,0,0},8.6f,19);vegetationAdd(VEG_DEAD_TREE,{3,0,0},5.6f,20);
    check(vegetationCount()==beforeTrees+4&&original.rngState==instanced.rngState,
        "dead trees preserve the live pine selection and queue without consuming map RNG");
    vegetationAdd(VEG_BROADLEAF,{-3,0,0},6.6f,19);vegetationAdd(VEG_BROADLEAF,{3,0,0},8.2f,20);
    check(vegetationCount()==beforeTrees+6&&original.rngState==instanced.rngState,
        "broadleaf trees preserve live and dead tree selections without consuming map RNG");
    vegetationBeginMap(false);
    check(!vegetationUseInstances()&&vegetationCount()==0,"map switch clears placements and restores native geometry routing");
    vegetationRelease();
    logLine("[vegetationtest] done: %d passed, %d failed",passed,failed);
    return failed;
}
