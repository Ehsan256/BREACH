#include "cascaded_shadow_math.h"
#include "depth_mesh.h"
#include "graphics_capture.h"
#include <algorithm>
#include <array>
#include <limits>

void logLine(const char*,...);
int runCascadedShadowTests() {
    int failed=0;
    auto check=[&](bool ok,const char* text){logLine("[graphicstest] %s %s",ok?"PASS":"FAIL",text);if(!ok)failed++;};
    bool valid=true;
    for(int q=0;q<4;q++){auto l=shadowAtlasLayout(q);valid&=shadowAtlasLayoutValid(l)&&l.count==q+1;}
    auto broken=shadowAtlasLayout(2);broken.tiles[2]=broken.tiles[0];valid&=!shadowAtlasLayoutValid(broken);
    broken=shadowAtlasLayout(2);broken.tiles[1].x=8192;valid&=!shadowAtlasLayoutValid(broken);
    check(valid,"cascade atlas tiles stay within bounded non-overlapping tier layouts");
    bool coverage=true,splits=true,rotation=true;
    for(int q=0;q<4;q++)for(Vec3 sun:{Vec3(.4f,.8f,.3f),Vec3(0,1,0),Vec3(0,-1,0)}) {
        auto layout=shadowAtlasLayout(q);Vec3 camera(13,4,-7),f=normalize(Vec3(.2f,-.1f,-1)),right=normalize(cross(f,Vec3(0,1,0))),up=cross(right,f);
        CascadedShadowFrame frame,turned;
        coverage&=buildCascadedShadowFrame(layout,camera,f,up,1.3f,.75f,sun,130,frame);
        rotation&=buildCascadedShadowFrame(layout,camera,{1,0,0},{0,1,0},1.3f,.75f,sun,130,turned);
        float begin=.1f,previous=.1f;
        for(int i=0;i<frame.count;i++) {
            float end=(&frame.splits.x)[i];splits&=end>previous&&frame.sampling[i].z>=previous&&frame.sampling[i].z<end;
            rotation&=frame.sampling[i].x==turned.sampling[i].x;
            for(float d:{begin,end})for(float x:{-1.f,1.f})for(float y:{-1.f,1.f}) {
                Vec3 p=camera+f*d+right*(x*d*1.3f)+up*(y*d*.75f);
                Vec4 clip=frame.matrices[i]*Vec4(p,1);
                coverage&=std::isfinite(clip.x)&&std::fabs(clip.x)<=1.0001f&&std::fabs(clip.y)<=1.0001f&&std::fabs(clip.z)<=1.0001f;
            }
            begin=frame.sampling[i].z;previous=end;
        }
        splits&=std::fabs(previous-130)<1e-5f;
    }
    check(coverage&&splits,"overlapping cascade frusta cover all eight slice corners including vertical sun directions");
    check(rotation,"turning the camera preserves cascade world texel scale");
    auto layout=shadowAtlasLayout(2);CascadedShadowFrame a,b;
    buildCascadedShadowFrame(layout,{}, {0,0,-1},{0,1,0},1,.6f,{0,1,0},130,a);
    float shift=a.sampling[0].x*.1f;
    buildCascadedShadowFrame(layout,{shift,0,0},{0,0,-1},{0,1,0},1,.6f,{0,1,0},130,b);
    Vec4 pa=a.matrices[0]*Vec4(1,2,3,1),pb=b.matrices[0]*Vec4(1,2,3,1);
    check(std::fabs(pa.x-pb.x)<1e-6f&&std::fabs(pa.y-pb.y)<1e-6f,"subtexel camera translation preserves snapped shadow projection");
    b.count=42;
    bool rejected=!buildCascadedShadowFrame(layout,{}, {0,1,0},{0,1,0},1,.6f,{0,1,0},130,b)&&b.count==42;
    rejected&=!buildCascadedShadowFrame(layout,{}, {0,0,-1},{0,1,0},std::numeric_limits<float>::quiet_NaN(),.6f,{0,1,0},130,b)&&b.count==42;
    check(rejected,"invalid cascade inputs leave the previous complete frame untouched");
    MeshBuilder meshes[2];
    const Vec3 points[]={{-17,0,-1},{17,0,-1},{0,3,1},{18,0,18},{20,0,18},{18,2,20},{-3,1,-3},{-2,1,-3},{-3,2,-2}};
    for(int i=0;i<9;i++){int m=i<6?0:1;Vertex v;v.pos=points[i];meshes[m].indices.push_back(unsigned(meshes[m].vertices.size()));meshes[m].vertices.push_back(v);}
    auto batches=buildShadowDepthBatches(meshes,2);std::vector<std::array<float,9>> original,batched;
    for(int i=0;i<9;i+=3)original.push_back({points[i].x,points[i].y,points[i].z,points[i+1].x,points[i+1].y,points[i+1].z,points[i+2].x,points[i+2].y,points[i+2].z});
    bool bounded=true;
    for(const auto& batch:batches)for(size_t i=0;i<batch.triangles.size();i+=3) {
        std::array<float,9> triangle;
        for(int k=0;k<3;k++){auto p=batch.triangles[i+k];triangle[k*3]=p.x;triangle[k*3+1]=p.y;triangle[k*3+2]=p.z;
            bounded&=p.x>=batch.low.x&&p.y>=batch.low.y&&p.z>=batch.low.z&&p.x<=batch.high.x&&p.y<=batch.high.y&&p.z<=batch.high.z;}
        batched.push_back(triangle);
    }
    std::sort(original.begin(),original.end());std::sort(batched.begin(),batched.end());
    check(bounded&&original==batched&&batches.size()>1,"static depth batches preserve every oriented triangle and bound triangles crossing spatial cells");
    bool badIndex=false;meshes[0].indices[0]=999;
    try{buildShadowDepthBatches(meshes,2);}catch(...){badIndex=true;}
    check(badIndex,"invalid static shadow indices are rejected before GPU upload");
    auto sequence=parseGraphicsCaptureSequence("24,2,.01,0,-.02,.002,0");
    check(sequence.valid&&sequence.count==24&&sequence.step==2&&sequence.movement.z==-.02f&&sequence.yaw==.002f&&
          !parseGraphicsCaptureSequence("49,1,0,0,0,0,0").valid&&!parseGraphicsCaptureSequence("24,1,nan,0,0,0,0").valid&&
          !parseGraphicsCaptureSequence("24,1,0,0,0,0,0 trailing").valid,
          "continuous capture accepts bounded camera paths and rejects malformed or non-finite motion");
    CascadedShadowFrame selection;selection.count=2;selection.forward={0,0,-1,0};selection.splits={20,80,0,0};selection.sampling[0].z=18;
    check(!cascadedShadowCasterVisible(selection,1,{}, {0,1,0},{-1,0,-4},{1,2,-2},-2)&&
          cascadedShadowCasterVisible(selection,1,{}, {0,1,0},{-1,0,-21},{1,2,-17},-2)&&
          cascadedShadowCasterVisible(selection,1,{},normalize(Vec3(0,1,1)),{-1,0,-16},{1,5,-14},-2)&&
          cascadedShadowCasterVisible(selection,1,{},normalize(Vec3(0,.01f,1)),{-1,0,-4},{1,2,-2},-2),
          "caster depth culling keeps split overlap and swept off-slice blockers, with conservative horizon fallback");
    return failed;
}
