#include "terrain.h"
#include "nav.h"
#include <cmath>
#include <limits>
#include <stdexcept>

void logLine(const char*,...);
int runTerrainTests() {
    int failed=0;
    auto check=[&](bool ok,const char* name){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",name);if(!ok)failed++;};
    TerrainDefinition def;auto field=generateTerrainHeightfield(def),again=generateTerrainHeightfield(def);
    bool flat=true,relief=false,finite=true;
    for(float z=-35;z<=35;z+=.5f)for(float x=-35;x<=35;x+=.5f)flat&=field.heightAt(x,z)==0;
    for(float h:field.heights){finite&=std::isfinite(h)&&h>=0&&h<150;relief|=h>20;}
    check(flat&&finite&&relief&&field.heights==again.heights,"generated terrain is deterministic, finite and exactly flat across the original compound");
    TerrainHeightfield saddle;saddle.resolution=2;saddle.spacing=1;saddle.heights={0,0,0,1};
    check(std::fabs(saddle.heightAt(.25f,.25f))<1e-6f&&std::fabs(saddle.heightAt(.75f,.75f)-.5f)<1e-6f,
        "terrain height queries follow the mesh triangles instead of bilinear saddles");
    auto fine=buildTerrainPatch(field,5,5,1),coarse=buildTerrainPatch(field,5,5,4);
    bool lod=true;
    for(int z=0;z<=8;z++)for(int x=0;x<=8;x++)lod&=length2(coarse.mesh.vertices[size_t(z)*9+x].pos-fine.mesh.vertices[size_t(z*4)*33+x*4].pos)<1e-10f;
    for(size_t i=0;i<32*32*6;i+=3) {
        auto& a=fine.mesh.vertices[fine.mesh.indices[i]];auto& b=fine.mesh.vertices[fine.mesh.indices[i+1]];auto& c=fine.mesh.vertices[fine.mesh.indices[i+2]];
        lod&=cross(b.pos-a.pos,c.pos-a.pos).y>0;
    }
    check(lod&&coarse.mesh.indices.size()<fine.mesh.indices.size()&&fine.low.y==-2,"three-LOD terrain grids share sampled vertices, face upward and include crack-covering skirts");
    bool layers=true;
    for(int z=-150;z<=150;z+=7)for(int x=-150;x<=150;x+=7) {
        Vec4 w=terrainLayerWeights(field,float(x),float(z));
        layers&=w.x>=0&&w.y>=0&&w.z>=0&&w.w>=0&&std::fabs(w.x+w.y+w.z+w.w-1)<1e-5f;
    }
    check(layers&&terrainGroundCover(24,24)==0&&terrainGroundCover(24,32)>0,"four terrain layer weights stay normalized and ground cover excludes the pond");
    std::vector<AABB> occluders={{{-1,0,-1},{1,2,1}}};
    check(terrainContactOcclusion({1.05f,0,0},occluders)<.8f&&terrainContactOcclusion({10,0,0},occluders)==1&&
          terrainContactOcclusion({0,3,0},occluders)==1&&terrainContactOcclusion({0,0,0},std::vector<AABB>(20,occluders[0]))>=.35f,
        "terrain contact occlusion darkens nearby ground, preserves clear sky and stays bounded under overlapping props");
    bool rays=true;float t=0;Vec3 normal;
    for(int z=-180;z<=180;z+=29)for(int x=-180;x<=180;x+=31) {
        Vec3 origin(float(x)+.37f,150,float(z)+.23f);
        rays&=rayTerrainHeightfield(field,origin,{0,-1,0},200,t,normal)&&
            std::fabs(t-(150-field.heightAt(origin.x,origin.z)))<.002f&&normal.y>0;
    }
    for(int i=0;i<20;i++) {
        Vec3 origin(-120+i*12.f,90,-80+i*5.f),direction=normalize(Vec3(.3f,-1,.2f));
        bool hit=rayTerrainHeightfield(field,origin,direction,200,t,normal);Vec3 p=origin+direction*t;
        rays&=hit&&std::fabs(p.y-field.heightAt(p.x,p.z))<.003f;
    }
    check(rays&&!rayTerrainHeightfield(field,{0,2,0},{1,0,0},30,t,normal),
        "heightfield DDA rays match vertical/oblique triangle surfaces while flat compound visibility remains unobstructed");
    check(terrainHeightForMap(0,80,80)==0&&terrainHeightForMap(3,-80,-80)==0&&terrainHeightForMap(2,20,20)==0,
        "terrain ground lookup leaves other maps and the compound floor unchanged");
    float planeDistance=0;Vec3 planeNormal;
    check(!terrainRayForMap(2,{0,-1,0},{0,1,0},10,planeDistance,planeNormal,.01f)&&
           terrainRayForMap(2,{0,2,0},{0,-1,0},10,planeDistance,planeNormal,.01f)&&std::fabs(planeDistance-1.99f)<1e-5f,
        "compound world rays retain the native one-sided ground plane and exact offset");
    check(terrainSupportHeight(2,0,0,.34f)==0&&!terrainWalkBlocked(2,0,0,0,.34f,.5f)&&
          terrainSupportHeight(2,70,60,.4f)>=terrainHeightForMap(2,70,60),
        "terrain support covers the walker radius without changing flat compound movement");
    {
        NavGrid nav;nav.ext={-8,8,-8,8};
        auto floor=[](float x,float z){return 10+x*.1f+z*.05f;};
        nav.build({}, {},.34f,.5f,1.82f,[&](float x,float z,float){return floor(x,z);},
                  [](float,float,float){return false;},floor);
        std::vector<Vec3> path;
        bool route=nav.findPath({-5,floor(-5,-5),-5},{5,floor(5,5),5},path);
        check(route&&!path.empty()&&std::fabs(nav.heightAt(3.25f,4.25f)-floor(3.25f,4.25f))<1e-4f&&
              !nav.blockedAt(3.25f,4.25f),"navigation samples elevated terrain floors and routes with their real heights");
    }
    bool rejects=false;try{def.resolution=4097;generateTerrainHeightfield(def);}catch(const std::invalid_argument&){rejects=true;}
    check(rejects&&field.heightAt(std::numeric_limits<float>::quiet_NaN(),0)==0,"invalid terrain allocations and nonfinite height coordinates fail safely");
    return failed;
}
