#include "dds.h"
#include "material_loader.h"
#include "material_ids.h"
#include "level_kit.h"
#include "models_arsenal.h"
#include "screen_ao.h"
#include <cmath>
#include <fstream>
#include <iterator>

void logLine(const char*,...);
int runStaticModelTests();
int runVegetationTests();
int runSkyEnvironmentTests();
int runWeatherGraphicsTests();

int runGraphicsTests() {
    int failed=0,passed=0;
    auto check=[&](bool result,const char* name){
        logLine("[graphicstest] %s %s",result?"PASS":"FAIL",name);
        result?passed++:failed++;
    };
    std::vector<unsigned char> valid;
    bool assets=true;
    for(int id=MAT_DESERT_SAND;id<MAT_COUNT;id++)for(const char* map:{"color.dds","normal.dds","orm.dds"}) {
        auto path=graphicsAssetPath(std::string("pbr/")+materialDesc(id).name+"/"+map);
        std::ifstream file(path,std::ios::binary);
        std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
        DdsImage image;std::string error;
        bool ok=parseDds(bytes,image,error)&&image.mips.size()==11&&image.mips.front().width==1024&&image.mips.back().width==1;
        if(!ok)logLine("[graphicstest] asset error %s: %s",path.c_str(),error.c_str());
        assets&=ok;if(valid.empty()&&ok)valid=bytes;
    }
    check(assets,"all shipped compressed material maps have validated complete 1K mip chains");
    bool weaponMaps=true;
    for(const char* finish:{"metal_black","metal_blued","aluminum","polymer_black","polymer_tan","rubber","wood","glass","painted_color","worn_edges"})
    for(const char* map:{"color.dds","normal.dds","orm.dds"}) {
        auto path=graphicsAssetPath(std::string("weapons/materials/")+finish+"/"+map);
        std::ifstream file(path,std::ios::binary);std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file),{}};
        DdsImage image;std::string error;
        bool ok=parseDds(bytes,image,error)&&image.mips.size()==9&&image.mips.front().width==256&&image.mips.back().width==1&&
            image.format==(std::string(map)=="normal.dds"?DdsFormat::BC5:DdsFormat::BC1);
        if(!ok)logLine("[graphicstest] weapon finish error %s: %s",path.c_str(),error.c_str());weaponMaps&=ok;
    }
    check(weaponMaps,"all ten original arsenal finishes have validated 256-square BC1/BC5 semantic mip chains");
    if(!valid.empty()) {
        auto rejects=[&](std::vector<unsigned char> bytes){DdsImage image;std::string error;return !parseDds(bytes,image,error)&&image.mips.empty()&&!error.empty();};
        auto truncated=valid;truncated.pop_back();check(rejects(truncated),"truncated final mip is rejected before upload");
        auto huge=valid;huge[16]=0;huge[17]=0;huge[18]=1;check(rejects(huge),"oversized DDS dimensions are rejected");
        auto cube=valid;cube[113]=2;check(rejects(cube),"cubemap DDS cannot be mistaken for a 2D material");
        auto trailing=valid;trailing.push_back(0);check(rejects(trailing),"unexpected trailing surface data is rejected");
        auto count=valid;count[28]=32;check(rejects(count),"impossible mip count is rejected");
        bool shortRejected=true;
        for(size_t length=0;length<128;length++){std::vector<unsigned char> bytes(valid.begin(),valid.begin()+length);shortRejected&=rejects(bytes);}
        check(shortRejected,"every truncated header length is rejected safely");
    }
    MeshBuilder mesh;
    mesh.addQuad({0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{0,0},{1,0},{1,1},{0,1},{1,1,1});
    buildMeshTangents(mesh.vertices,mesh.indices);
    const auto& t=mesh.vertices[0].tangent;
    check(std::fabs(t.x-1)<1e-5f&&std::fabs(t.y)+std::fabs(t.z)<1e-5f&&t.w==1,"UV tangent is orthogonal and right handed");
    for(auto& v:mesh.vertices)v.uv.x=-v.uv.x;
    buildMeshTangents(mesh.vertices,mesh.indices);
    check(mesh.vertices[0].tangent.x<-.99f&&mesh.vertices[0].tangent.w==-1,"mirrored UV island preserves bitangent handedness");
    for(auto& v:mesh.vertices)v.uv={0,0};
    buildMeshTangents(mesh.vertices,mesh.indices);
    check(mesh.vertices[0].tangent.w==0,"degenerate UVs choose the derivative fallback without NaNs");
    bool parents=true;
    for(int id=0;id<MAT_COUNT;id++)parents&=materialDesc(id).physicalParent>=0&&materialDesc(id).physicalParent<=MAT_WHITE&&materialDesc(id).repeatMeters>0;
    check(parents,"all visual materials retain a valid original physical surface");
    {
        std::vector<AABB> originalCols,pbrCols;std::vector<Lamp> lamps;std::vector<Ramp> originalRamps,pbrRamps;
        LevelKit original(originalCols,lamps,originalRamps),pbr(pbrCols,lamps,pbrRamps);pbr.desertPalette=true;
        for(auto* kit:{&original,&pbr}) {
            kit->box(MAT_CONCRETE,{2,1,3},{4,2,6},{1,1,1},true);
            kit->cyl(MAT_WOOD,{-3,0,0},.3f,4,{1,1,1},true);
            kit->ramp(MAT_CONCRETE,{0,0,0},{2,1,3},2,1,{1,1,1});
        }
        bool equal=originalCols.size()==pbrCols.size()&&originalRamps.size()==pbrRamps.size();
        for(size_t i=0;equal&&i<originalCols.size();i++)equal=length2(originalCols[i].mn-pbrCols[i].mn)<1e-10f&&length2(originalCols[i].mx-pbrCols[i].mx)<1e-10f&&originalCols[i].mat==pbrCols[i].mat;
        check(equal&&pbrRamps[0].mat==MAT_CONCRETE&&!pbr.mb[MAT_STUCCO].indices.empty(),"visual palette changes geometry buckets while preserving collider bounds and ramp materials");
        std::vector<AABB> newCols;std::vector<Ramp> newRamps;LevelKit explicitMaterial(newCols,lamps,newRamps);
        explicitMaterial.box(MAT_BRICK,{0,1,0},{2,2,2},{1,1,1},true);
        check(newCols[0].mat==MAT_CONCRETE,"explicit scanned brick retains concrete ballistic and footstep classification");
    }
    try {
        auto source=loadSceneFragment("");
        check(!source.empty()&&source.find("#include")==std::string::npos&&source.find("pbrBrdf")!=std::string::npos,"runtime PBR shader includes resolve completely (run without shader A/B overrides)");
        auto weapon=loadGraphicsShader("shaders/weapon.frag.glsl"),brdf=loadGraphicsShader("shaders/brdf.glsl");
        check(weapon.find("#include")==std::string::npos&&weapon.find("uViewToWorld")!=std::string::npos&&weapon.find("uNormalRG")!=std::string::npos,
              "physical viewmodel shader assembles with world-space probe and BC5-normal contracts");
        check(source.find(brdf)!=std::string::npos&&weapon.find(brdf)!=std::string::npos,"world surfaces and viewmodels use the identical shared GGX BRDF source");
    } catch(const std::exception& error){logLine("[graphicstest] FAIL shader assembly: %s",error.what());failed++;}
    {
        extern int arsenalMaterialFinish(int number,int slot);
        bool bounded=true;
        for(int number=1;number<=ARSENAL_SPEC_COUNT;number++)for(int slot=0;slot<3;slot++) {
            int finish=arsenalMaterialFinish(number,slot);bounded&=finish>=0&&finish<10;
        }
        check(bounded&&arsenalMaterialFinish(0,0)==-1&&arsenalMaterialFinish(ARSENAL_SPEC_COUNT+1,0)==-1&&
              arsenalMaterialFinish(1,3)==-1,"all authored arsenal briefs map to bounded shared finish/fallback indices");
        check(arsenalMaterialFinish(6,1)==6&&arsenalMaterialFinish(19,1)==6&&arsenalMaterialFinish(41,1)==6&&arsenalMaterialFinish(46,1)==6&&arsenalMaterialFinish(39,0)==1&&arsenalMaterialFinish(15,2)==5,
              "wood furniture and rubber retain their material roles in procedural fallback");
    }
    {
        bool complete=true;
        for(int w=PRE_ARSENAL_WEAPON_COUNT;w<WEAPON_COUNT;w++)if(isArsenalWeapon(w)) {
            MeshBuilder body[3],whole[3],magazine,action,crane;
            buildArsenalWeapon(w,body);buildArsenalComplete(w,whole);buildArsenalMagazine(magazine,w);buildArsenalAction(action,w);buildArsenalCrane(crane,w);
            size_t assembled=(isTubeFedShotgun(w)?0:magazine.indices.size())+action.indices.size()+crane.indices.size(),authored=0;
            for(int slot=0;slot<3;slot++){assembled+=body[slot].indices.size();authored+=whole[slot].indices.size();}
            complete&=assembled==authored;
        }
        check(complete,"native body, magazine, moving action and crane own every authored opaque triangle exactly once");
    }
    logLine("[graphicstest] done: %d passed, %d failed",passed,failed);
    extern int runEnvironmentProbeTests();
    extern int runTerrainTests();
    extern int runMaterialArrayTests();
    extern int runWaterSurfaceTests();
    extern int runFrameConstantsTests();
    extern int runCascadedShadowTests();
    extern int runArsenalModelTests();
    return failed+runStaticModelTests()+runVegetationTests()+runSkyEnvironmentTests()+runWeatherGraphicsTests()+runEnvironmentProbeTests()+runTerrainTests()+runMaterialArrayTests()+runWaterSurfaceTests()+runFrameConstantsTests()+runCascadedShadowTests()+runArsenalModelTests()+runScreenAoTests();
}
