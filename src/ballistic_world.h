#pragma once
#include "render.h"
#include <cstddef>
#include <cstdint>
#include <vector>

// CPU collision against the visible static level, independent of broad walker
// hulls and OpenGL buffers. Triangle winding does not affect bullet occlusion.
class BallisticWorld {
public:
    void clear();
    void build(const MeshBuilder* meshes,int count,const std::vector<AABB>& colliders,const std::vector<AABB>& surfaceExclusions={});
    bool ready() const { return !nodes.empty(); }
    bool ray(const Vec3& origin,const Vec3& direction,float maxT,float& t,Vec3& normal) const;
    bool sphereSweep(const Vec3& origin,const Vec3& direction,float radius,float maxT,float& t,Vec3& normal) const;
    std::size_t staticColliderCount() const { return colliderCount; }

private:
    struct Triangle {
        Vec3 a,e1,e2,normal,mn,mx,center;
        float determinantEpsilon=0;
    };
    struct Node {
        Vec3 mn,mx;
        std::uint32_t first=0,count=0,left=0,right=0;
    };
    std::vector<Triangle> triangles;
    std::vector<Node> nodes;
    std::vector<AABB> transparentPolicies;
    std::size_t colliderCount=0;
    std::uint32_t buildNode(std::uint32_t first,std::uint32_t count);
};
