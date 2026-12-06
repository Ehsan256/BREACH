#pragma once
#include "math.h"

// The quadrupedal body follows feet/yaw, including the replicated airborne
// pose. Shared by bullets, knives and host melee validation; never a stale
// standing proxy left behind the moving creature.
inline float infectionHarpyEye(bool airborne){return airborne?1.31f:1.03f;}
inline float infectionHarpyHeight(bool airborne){return airborne?1.50f:1.23f;}
inline void infectionHarpyBoxes(Vec3 feet,float yaw,bool airborne,AABB& body,AABB& head) {
    const float lift=airborne?.27f:0.f;
    const Mat4 root=Mat4::translation(feet)*Mat4::rotationY(yaw);
    auto box=[&](Vec3 lo,Vec3 hi){
        AABB out{{1e9f,1e9f,1e9f},{-1e9f,-1e9f,-1e9f}};
        for(int bits=0;bits<8;++bits){
            Vec3 p=root.transformPoint({bits&1?hi.x:lo.x,bits&2?hi.y:lo.y,bits&4?hi.z:lo.z});
            out.mn={std::min(out.mn.x,p.x),std::min(out.mn.y,p.y),std::min(out.mn.z,p.z)};
            out.mx={std::max(out.mx.x,p.x),std::max(out.mx.y,p.y),std::max(out.mx.z,p.z)};
        }
        return out;
    };
    body=box({-.39f,.02f,-.51f},{.39f,.94f+lift,.57f});
    head=box({-.16f,.91f+lift,-.52f},{.16f,1.19f+lift,-.20f});
}
