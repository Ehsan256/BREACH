#pragma once
#include "arsenal_model.h"
#include "models_prims.h"

namespace arsenal_art {
using namespace mp;
struct DetailScope {float old=g_detail;explicit DetailScope(int lod){g_detail=lod==0?1.f:lod==1?.52f:.23f;}~DetailScope(){g_detail=old;}};
inline ArsenalPart& arPart(ArsenalModel& model,const char* name,int material){model.parts.push_back({});auto& p=model.parts.back();p.name=name;p.material=material;return p;}
inline void arBlock(MeshBuilder& m,Vec3 p,Vec3 size,Vec3 color,float bevel=.002f,const Mat4& rotation=Mat4()){
    if(g_detail<.3f)m.addBoxMat(T(p)*rotation,size,color,.24f);else pillow(m,T(p)*rotation,size,color,bevel,4.5f,12);
}
inline void arStrut(MeshBuilder& m,Vec3 a,Vec3 b,float radius,Vec3 color){cyl(m,basisZ(a,b-a),0,length(b-a),radius,color,12,.0008f,.24f);}
inline void arRing(MeshBuilder& m,Vec3 center,float outer,float inner,float depth,Vec3 color,int segments=20){
    MeshBuilder ring;ring.addLathe({{outer,0},{outer,depth},{inner,depth},{inner,0},{outer,0}},dseg(segments,8),color,{},false,.10f);
    const unsigned base=unsigned(m.vertices.size());
    for(auto v:ring.vertices){v.pos=center+Vec3(v.pos.x,v.pos.z,depth*.5f-v.pos.y);v.normal={v.normal.x,v.normal.z,-v.normal.y};m.vertices.push_back(v);}
    for(auto i:ring.indices)m.indices.push_back(base+i);
}
inline void arLens(ArsenalModel& model,const ArsenalGeometry& g,int lod,float radius=.018f,float rear=.026f){
    if(lod!=0)return;auto& p=arPart(model,"Optic_Lens",ARS_GLASS);p.local=T(g.opticRail);
    p.mesh.addDisc({0,.044f,rear},{0,0,1},{1,0,0},{0,1,0},radius,32,Vec3(1),.05f);
}
}
