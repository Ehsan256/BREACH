#include "level_audit.h"
#include <cmath>

LevelMeshAudit* g_levelMeshAudit=nullptr;
std::function<void(Vec3,float,int)> g_carAuditHook;
std::function<void(const GeoItem&)> g_manifestAuditHook;
void auditLevelMeshes(const MeshBuilder* meshes,int count) {
    if(!g_levelMeshAudit)return;
    *g_levelMeshAudit=LevelMeshAudit();
    for(int m=0;m<count&&m<MAT_COUNT;m++) {
        const auto& mesh=meshes[m];auto& out=g_levelMeshAudit->material[m];
        out.vertices=mesh.vertices.size();out.triangles=mesh.indices.size()/3;
        for(const auto& v:mesh.vertices) {
            if(!std::isfinite(v.pos.x)||!std::isfinite(v.pos.y)||!std::isfinite(v.pos.z)||
               !std::isfinite(v.normal.x)||!std::isfinite(v.normal.y)||!std::isfinite(v.normal.z)||length2(v.normal)<1e-10f||
               !std::isfinite(v.uv.x)||!std::isfinite(v.uv.y)||
               !std::isfinite(v.color.x)||!std::isfinite(v.color.y)||!std::isfinite(v.color.z))out.invalid++;
        }
        if(mesh.indices.size()%3)out.invalid++;
        for(size_t t=0;t+2<mesh.indices.size();t+=3) {
            auto ai=mesh.indices[t],bi=mesh.indices[t+1],ci=mesh.indices[t+2];
            if(ai>=mesh.vertices.size()||bi>=mesh.vertices.size()||ci>=mesh.vertices.size()){out.invalid++;continue;}
            const auto& a=mesh.vertices[ai];const auto& b=mesh.vertices[bi];const auto& c=mesh.vertices[ci];
            auto normal=cross(b.pos-a.pos,c.pos-a.pos);float twiceArea=length(normal);
            if(twiceArea<1e-8f){out.degenerate++;continue;}
            out.area+=twiceArea*.5;
            if(dot(normal,a.normal+b.normal+c.normal)<-1e-6f)out.reversed++;
            float uvArea=std::fabs((b.uv.x-a.uv.x)*(c.uv.y-a.uv.y)-(b.uv.y-a.uv.y)*(c.uv.x-a.uv.x));
            if(uvArea<1e-10f)out.unmapped++;
        }
    }
}
