#include "render.h"
#include <algorithm>
#include <cmath>

// UV derivatives are accumulated per vertex, then orthogonalised against its normal.
// The sign retains mirrored UV islands; degenerate islands use the shader's derivative path.
void buildMeshTangents(std::vector<Vertex>& vertices,const std::vector<uint32_t>& indices) {
    std::vector<Vec3> tangent(vertices.size()),bitangent(vertices.size());
    for(size_t i=0;i+2<indices.size();i+=3) {
        uint32_t ia=indices[i],ib=indices[i+1],ic=indices[i+2];
        if(ia>=vertices.size()||ib>=vertices.size()||ic>=vertices.size())continue;
        const auto &a=vertices[ia],&b=vertices[ib],&c=vertices[ic];
        Vec3 e1=b.pos-a.pos,e2=c.pos-a.pos;
        Vec2 d1(b.uv.x-a.uv.x,b.uv.y-a.uv.y),d2(c.uv.x-a.uv.x,c.uv.y-a.uv.y);
        float determinant=d1.x*d2.y-d1.y*d2.x;
        if(!std::isfinite(determinant)||std::fabs(determinant)<1e-10f)continue;
        float weight=length(cross(e1,e2));
        Vec3 t=(e1*d2.y-e2*d1.y)*(weight/determinant);
        Vec3 bt=(e2*d1.x-e1*d2.x)*(weight/determinant);
        for(auto index:{ia,ib,ic}){tangent[index]+=t;bitangent[index]+=bt;}
    }
    for(size_t i=0;i<vertices.size();i++) {
        auto& v=vertices[i];Vec3 n=normalize(v.normal);
        Vec3 t=tangent[i]-n*dot(n,tangent[i]);float magnitude=length2(t);
        if(!std::isfinite(magnitude)||magnitude<1e-12f){v.tangent=Vec4(0,0,0,0);continue;}
        t=t/std::sqrt(magnitude);
        float sign=dot(cross(n,t),bitangent[i])<0?-1.f:1.f;
        v.tangent=Vec4(t.x,t.y,t.z,sign);
    }
}
