#pragma once
#include "math.h"
#include <algorithm>
#include <cmath>

// Feet describe the collision body, never a chest point with another height
// added to it. Test the capsule's reachable surface so jumping exposes legs
// and crouching exposes the lower torso instead of deleting the melee target.
inline bool meleeCapsuleContact(const Vec3& eye,const Vec3& forward,const Vec3& feet,
                                float height,float reach,float halfCos,Vec3& contact) {
    constexpr float radius=.36f;
    const float low=feet.y+radius,high=feet.y+std::max(radius,height-radius);
    const float dx=feet.x-eye.x,dz=feet.z-eye.z;
    const float flat=std::sqrt(dx*dx+dz*dz);
    const float aimFlat=std::sqrt(forward.x*forward.x+forward.z*forward.z);
    const float aimedY=eye.y+forward.y*flat/std::max(.01f,aimFlat);
    const float samples[]={clampf(eye.y,low,high),clampf(aimedY,low,high),low,(low+high)*.5f,high};
    float nearest=reach+.001f;bool hit=false;
    for(float y:samples) {
        const Vec3 delta=Vec3(feet.x,y,feet.z)-eye;
        const float distance=length(delta),surface=std::max(0.f,distance-radius);
        if(surface>reach || surface>=nearest)continue;
        if(distance>radius && dot(delta/distance,forward)+radius/distance<halfCos)continue;
        contact=eye+delta*(surface/std::max(.001f,distance));nearest=surface;hit=true;
    }
    return hit;
}
