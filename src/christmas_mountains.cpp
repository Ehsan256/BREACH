#include "level_christmas.h"
#include "christmas.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
struct MountainFace {Vec3 a,b,c,n;};
struct MountainHull {AABB bounds;std::vector<MountainFace> caps,sides;};
std::vector<MountainHull> mountains;
MountainFace face(Vec3 a,Vec3 b,Vec3 c){Vec3 n=normalize(cross(b-a,c-a));return {a,b,c,n};}
bool pointHeight(const MountainFace& f,float x,float z,float& y){
    const double ax=f.b.x-f.a.x,az=f.b.z-f.a.z,bx=f.c.x-f.a.x,bz=f.c.z-f.a.z;
    const double determinant=ax*bz-az*bx;if(std::fabs(determinant)<1e-10)return false;
    const double px=x-f.a.x,pz=z-f.a.z,u=(px*bz-pz*bx)/determinant,v=(ax*pz-az*px)/determinant;
    if(u<-.000001||v<-.000001||u+v>1.000001)return false;
    y=f.a.y+float(u)*(f.b.y-f.a.y)+float(v)*(f.c.y-f.a.y);return true;
}
// Maximum of the actual sloped face over a circular capsule footprint. The
// extrema lie on a face vertex, a circle/edge intersection, or the uphill
// point of the circle. This avoids both stair-step boxes and corner gaps.
float support(const MountainFace& f,float x,float z,float radius){
    float result=-1e10f,y=0;
    if(pointHeight(f,x,z,y))result=y;
    if(radius<=0)return result;
    const Vec3 vertices[]={f.a,f.b,f.c};const double rr=double(radius)*radius;
    for(int i=0;i<3;i++){
        const Vec3 a=vertices[i],b=vertices[(i+1)%3];
        const double ox=a.x-x,oz=a.z-z,dx=b.x-a.x,dz=b.z-a.z;
        if(ox*ox+oz*oz<=rr)result=std::max(result,a.y);
        const double aa=dx*dx+dz*dz,bb=ox*dx+oz*dz,cc=ox*ox+oz*oz-rr;
        const double determinant=bb*bb-aa*cc;if(aa<1e-12||determinant<0)continue;
        const double root=std::sqrt(determinant);
        for(double t:{(-bb-root)/aa,(-bb+root)/aa})if(t>=0&&t<=1)result=std::max(result,lerpf(a.y,b.y,float(t)));
    }
    const Vec3 uphill(-f.n.x,0,-f.n.z);const float lengthXZ=length(uphill);
    if(lengthXZ>.00001f&&pointHeight(f,x+radius*uphill.x/lengthXZ,z+radius*uphill.z/lengthXZ,y))result=std::max(result,y);
    return result;
}
bool rayFace(const MountainFace& f,const Vec3& origin,const Vec3& direction,float limit,float& distance){
    const Vec3 edge1=f.b-f.a,edge2=f.c-f.a;
    const double px=double(direction.y)*edge2.z-double(direction.z)*edge2.y;
    const double py=double(direction.z)*edge2.x-double(direction.x)*edge2.z;
    const double pz=double(direction.x)*edge2.y-double(direction.y)*edge2.x;
    const double determinant=edge1.x*px+edge1.y*py+edge1.z*pz;
    if(std::fabs(determinant)<1e-10)return false;
    const double inverse=1/determinant,tx=double(origin.x)-f.a.x,ty=double(origin.y)-f.a.y,tz=double(origin.z)-f.a.z;
    const double u=(tx*px+ty*py+tz*pz)*inverse;if(u<-1e-7||u>1+1e-7)return false;
    const double qx=ty*edge1.z-tz*edge1.y,qy=tz*edge1.x-tx*edge1.z,qz=tx*edge1.y-ty*edge1.x;
    const double v=(direction.x*qx+direction.y*qy+direction.z*qz)*inverse;
    if(v<-1e-7||u+v>1+1e-7)return false;
    const double t=(edge2.x*qx+edge2.y*qy+edge2.z*qz)*inverse;
    if(t<=.001f||t>=limit||!std::isfinite(t))return false;distance=float(t);return true;
}
}

void christmasMountainsReset(){mountains.clear();}
void christmasMountainAdd(const std::vector<Vec3>& rim,const Vec3& authoredPeak,float base){
    if(rim.size()<3)return;MountainHull hull;const Vec3 peak=christmasStretchZ(authoredPeak);
    hull.bounds={peak,peak};hull.bounds.mn.y=base;
    for(size_t i=0;i<rim.size();i++){
        const Vec3 a=christmasStretchZ(rim[i]),b=christmasStretchZ(rim[(i+1)%rim.size()]);
        auto cap=face(a,b,peak);if(cap.n.y<0)cap.n=-cap.n;hull.caps.push_back(cap);
        const Vec3 bottomA(a.x,base,a.z),bottomB(b.x,base,b.z);
        hull.sides.push_back(face(a,b,bottomB));hull.sides.push_back(face(a,bottomB,bottomA));
        hull.bounds.mn=minv(hull.bounds.mn,a);hull.bounds.mx=maxv(hull.bounds.mx,a);
    }
    mountains.push_back(std::move(hull));
}
float christmasMountainSupport(float x,float z,float radius,Vec3* normal){
    float height=0;if(normal)*normal={0,1,0};if(!std::isfinite(x+z+radius)||radius<0)return 0;
    for(const auto& hull:mountains){
        if(x+radius<hull.bounds.mn.x||x-radius>hull.bounds.mx.x||z+radius<hull.bounds.mn.z||z-radius>hull.bounds.mx.z)continue;
        for(const auto& cap:hull.caps){const float candidate=support(cap,x,z,radius);if(candidate>height){height=candidate;if(normal)*normal=cap.n;}}
    }
    return height;
}
bool christmasMountainBlocked(float x,float z,float feetY,float radius,float stepHeight){
    Vec3 normal;const float height=christmasMountainSupport(x,z,radius,&normal);
    return height>feetY+stepHeight+.001f||(height>feetY+.03f&&normal.y<.55f);
}
bool christmasMountainRay(const Vec3& origin,const Vec3& direction,float range,float& distance,Vec3& normal){
    if(range<=.002f||!std::isfinite(origin.x+origin.y+origin.z+direction.x+direction.y+direction.z+range))return false;
    if(origin.y>=0&&origin.y<christmasMountainSupport(origin.x,origin.z)-.001f){distance=.002f;normal=-direction;return true;}
    bool hit=false;float best=range;
    for(const auto& hull:mountains){
        float enter,leave;if(!rayAABB(origin,direction,hull.bounds,enter,leave)||leave<.001f||enter>=best)continue;
        auto test=[&](const MountainFace& face){float t;if(rayFace(face,origin,direction,best,t)){best=t;normal=dot(face.n,direction)>0?-face.n:face.n;hit=true;}};
        for(const auto& cap:hull.caps)test(cap);for(const auto& side:hull.sides)test(side);
    }
    if(hit)distance=best;return hit;
}
