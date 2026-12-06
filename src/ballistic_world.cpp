#include "ballistic_world.h"
#include "swept_sphere.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
bool finite(const Vec3& p) {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
}
float axis(const Vec3& p,int i) { return i==0?p.x:i==1?p.y:p.z; }

bool rayBounds(const Vec3& origin,const Vec3& direction,const Vec3& mn,const Vec3& mx,float limit,float& entry) {
    float lo=0,hi=limit;
    for(int i=0;i<3;i++) {
        const float o=axis(origin,i),d=axis(direction,i);
        const float low=axis(mn,i)-.00001f,high=axis(mx,i)+.00001f;
        if(std::fabs(d)<1e-12f) { if(o<low||o>high)return false; }
        else {
            float a=(low-o)/d,b=(high-o)/d;if(a>b)std::swap(a,b);
            lo=std::max(lo,a);hi=std::min(hi,b);if(lo>hi)return false;
        }
    }
    entry=lo;return true;
}

// Moller-Trumbore in double precision. Inputs stay compact floats, but long
// surfaces and grazing rays do not lose their barycentric edge tests to rounding.
bool rayTriangle(const Vec3& origin,const Vec3& direction,const Vec3& a,const Vec3& e1,const Vec3& e2,
                 float epsilon,float directionLength,float limit,float& distance) {
    const double px=(double)direction.y*e2.z-(double)direction.z*e2.y;
    const double py=(double)direction.z*e2.x-(double)direction.x*e2.z;
    const double pz=(double)direction.x*e2.y-(double)direction.y*e2.x;
    const double determinant=e1.x*px+e1.y*py+e1.z*pz;
    if(std::fabs(determinant)<(double)epsilon*directionLength)return false;
    const double inverse=1.0/determinant;
    const double tx=(double)origin.x-a.x,ty=(double)origin.y-a.y,tz=(double)origin.z-a.z;
    const double u=(tx*px+ty*py+tz*pz)*inverse;
    constexpr double edgeTolerance=1e-8;
    if(u<-edgeTolerance||u>1+edgeTolerance)return false;
    const double qx=ty*e1.z-tz*e1.y,qy=tz*e1.x-tx*e1.z,qz=tx*e1.y-ty*e1.x;
    const double v=(direction.x*qx+direction.y*qy+direction.z*qz)*inverse;
    if(v<-edgeTolerance||u+v>1+edgeTolerance)return false;
    const double hit=(e2.x*qx+e2.y*qy+e2.z*qz)*inverse;
    if(hit<=.0001||hit>=limit||!std::isfinite(hit))return false;
    distance=(float)hit;return true;
}
}

void BallisticWorld::clear() {
    triangles.clear();nodes.clear();transparentPolicies.clear();colliderCount=0;
}

void BallisticWorld::build(const MeshBuilder* meshes,int count,const std::vector<AABB>& colliders,const std::vector<AABB>& surfaceExclusions) {
    clear();colliderCount=colliders.size();
    if(!meshes||count<=0)return;
    for(const auto& collider:colliders)if((collider.flags&CF_NO_BULLET)&&finite(collider.mn)&&finite(collider.mx)) {
        AABB box=collider;box.mn-=Vec3(.002f);box.mx+=Vec3(.002f);transparentPolicies.push_back(box);
    }
    std::size_t capacity=0;
    for(int i=0;i<count;i++)capacity+=meshes[i].indices.size()/3;
    triangles.reserve(capacity);
    for(int i=0;i<count;i++) {
        const auto& mesh=meshes[i];
        for(std::size_t index=0;index+2<mesh.indices.size();index+=3) {
            const auto ia=mesh.indices[index],ib=mesh.indices[index+1],ic=mesh.indices[index+2];
            if(ia>=mesh.vertices.size()||ib>=mesh.vertices.size()||ic>=mesh.vertices.size())continue;
            const Vec3 a=mesh.vertices[ia].pos,b=mesh.vertices[ib].pos,c=mesh.vertices[ic].pos;
            if(!finite(a)||!finite(b)||!finite(c))continue;
            Triangle triangle;triangle.a=a;triangle.e1=b-a;triangle.e2=c-a;
            const Vec3 crossNormal=cross(triangle.e1,triangle.e2);const float areaSquared=length2(crossNormal);
            if(!finite(crossNormal)||!std::isfinite(areaSquared)||areaSquared<=1e-16f)continue;
            const float area=std::sqrt(areaSquared);
            triangle.normal=crossNormal/area;triangle.determinantEpsilon=area*1e-10f;
            triangle.mn=minv(a,minv(b,c));triangle.mx=maxv(a,maxv(b,c));triangle.center=a+(triangle.e1+triangle.e2)/3.f;
            bool excluded=false;
            for(const auto& box:transparentPolicies) {
                if(triangle.mn.x>=box.mn.x&&triangle.mn.y>=box.mn.y&&triangle.mn.z>=box.mn.z&&
                   triangle.mx.x<=box.mx.x&&triangle.mx.y<=box.mx.y&&triangle.mx.z<=box.mx.z){excluded=true;break;}
            }
            // Water is a visible surface rather than a volume-wide permission
            // to fire through geometry. Only its contained flat horizontal faces
            // are omitted; a wall crossing the same water band remains solid.
            if(!excluded&&std::fabs(triangle.normal.y)>.99f&&triangle.mx.y-triangle.mn.y<.01f)for(const auto& box:surfaceExclusions) {
                if(triangle.mn.x>=box.mn.x&&triangle.mn.y>=box.mn.y&&triangle.mn.z>=box.mn.z&&
                   triangle.mx.x<=box.mx.x&&triangle.mx.y<=box.mx.y&&triangle.mx.z<=box.mx.z){excluded=true;break;}
            }
            if(!excluded)triangles.push_back(triangle);
        }
    }
    if(triangles.empty())return;
    nodes.reserve(triangles.size()/4+1);
    buildNode(0,(std::uint32_t)triangles.size());
}

std::uint32_t BallisticWorld::buildNode(std::uint32_t first,std::uint32_t count) {
    Node node;node.first=first;node.count=count;
    node.mn=triangles[first].mn;node.mx=triangles[first].mx;
    Vec3 centerMin=triangles[first].center,centerMax=centerMin;
    for(std::uint32_t i=first+1;i<first+count;i++) {
        node.mn=minv(node.mn,triangles[i].mn);node.mx=maxv(node.mx,triangles[i].mx);
        centerMin=minv(centerMin,triangles[i].center);centerMax=maxv(centerMax,triangles[i].center);
    }
    const std::uint32_t id=(std::uint32_t)nodes.size();nodes.push_back(node);
    if(count<=8)return id;
    Vec3 extent=centerMax-centerMin;int split=extent.y>extent.x?1:0;if(extent.z>axis(extent,split))split=2;
    const std::uint32_t middle=first+count/2;
    std::nth_element(triangles.begin()+first,triangles.begin()+middle,triangles.begin()+first+count,
        [split](const Triangle& a,const Triangle& b){return axis(a.center,split)<axis(b.center,split);});
    // Keep indices rather than references across recursive vector growth.
    const auto left=buildNode(first,middle-first),right=buildNode(middle,first+count-middle);
    nodes[id].left=left;nodes[id].right=right;nodes[id].count=0;
    return id;
}

bool BallisticWorld::ray(const Vec3& origin,const Vec3& direction,float maxT,float& t,Vec3& normal) const {
    if(nodes.empty()||!finite(origin)||!finite(direction)||!std::isfinite(maxT)||maxT<=.0001f)return false;
    const float directionSquared=length2(direction);
    if(!std::isfinite(directionSquared)||directionSquared<=1e-20f)return false;
    const float directionLength=std::sqrt(directionSquared);
    float entry=0,best=maxT;if(!rayBounds(origin,direction,nodes[0].mn,nodes[0].mx,best,entry))return false;
    bool hit=false;Vec3 hitNormal;
    // Median splits over a uint32_t triangle count have depth <= 32. Visiting the
    // nearer child first needs at most one deferred sibling per depth.
    std::uint32_t stack[64];int pending=0;stack[pending++]=0;
    while(pending) {
        const auto id=stack[--pending];const auto& node=nodes[id];
        if(!rayBounds(origin,direction,node.mn,node.mx,best,entry))continue;
        if(node.count) {
            for(std::uint32_t i=node.first;i<node.first+node.count;i++) {
                const auto& triangle=triangles[i];float distance;
                if(rayTriangle(origin,direction,triangle.a,triangle.e1,triangle.e2,triangle.determinantEpsilon,directionLength,best,distance)) {
                    const Vec3 point=origin+direction*distance;bool transparent=false;
                    // A wire can span several small chain-link collider chunks.
                    // Test the actual contact, not whether all three vertices
                    // happened to fit inside one of those authored chunks.
                    for(const auto& box:transparentPolicies)if(point.x>=box.mn.x&&point.x<=box.mx.x&&
                        point.y>=box.mn.y&&point.y<=box.mx.y&&point.z>=box.mn.z&&point.z<=box.mx.z){transparent=true;break;}
                    if(transparent)continue;
                    best=distance;hitNormal=dot(triangle.normal,direction)>0?-triangle.normal:triangle.normal;hit=true;
                }
            }
        } else {
            float leftEntry=0,rightEntry=0;
            const auto& left=nodes[node.left];const auto& right=nodes[node.right];
            bool leftHit=rayBounds(origin,direction,left.mn,left.mx,best,leftEntry),rightHit=rayBounds(origin,direction,right.mn,right.mx,best,rightEntry);
            if(leftHit&&rightHit) {
                if(leftEntry<rightEntry){stack[pending++]=node.right;stack[pending++]=node.left;}
                else {stack[pending++]=node.left;stack[pending++]=node.right;}
            } else if(leftHit)stack[pending++]=node.left;
            else if(rightHit)stack[pending++]=node.right;
        }
    }
    if(hit){t=best;normal=hitNormal;}return hit;
}

bool BallisticWorld::sphereSweep(const Vec3& origin,const Vec3& direction,float radius,float maxT,float& t,Vec3& normal) const {
    if(nodes.empty()||!finite(origin)||!finite(direction)||!std::isfinite(maxT)||maxT<0||radius<=0||std::fabs(length2(direction)-1)>.01f)return false;
    float best=maxT,entry;bool found=false;std::uint32_t stack[64];int pending=0;stack[pending++]=0;
    while(pending){
        const auto& node=nodes[stack[--pending]];
        if(!rayBounds(origin,direction,node.mn-Vec3(radius),node.mx+Vec3(radius),best,entry))continue;
        if(!node.count){stack[pending++]=node.left;stack[pending++]=node.right;continue;}
        for(std::uint32_t i=node.first;i<node.first+node.count;++i){
            const auto& face=triangles[i];float distance;Vec3 n;
            if(!sweep::triangle(origin,direction,radius,best,face.a,face.a+face.e1,face.a+face.e2,distance,n))continue;
            const Vec3 contact=origin+direction*distance-n*radius;bool transparent=false;
            for(const auto& policy:transparentPolicies)if(policy.contains(contact)){transparent=true;break;}
            if(!transparent){best=distance;normal=n;found=true;}
        }
    }
    if(found)t=best;return found;
}
