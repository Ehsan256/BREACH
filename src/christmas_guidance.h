#pragma once
#include "christmas.h"
#include "level_christmas.h"
#include <algorithm>
#include <cmath>

struct ChristmasGuidance {
    Vec3 nearest,target;
    int segment=0,shelter=0;
    float along=0,distance=0;
};
// Follow the actual walk-tested shelter route, including its bends. Recompute
// from position so a death, detour or late join cannot retain a stale waypoint.
inline ChristmasGuidance christmasGuidance(const Vec3& position){
    ChristmasGuidance g;const auto& route=christmasRoute();
    if(route.empty())return g;
    Vec3 p=position;p.y=0;if(!std::isfinite(p.x+p.z))p=route.front();
    float best=1.e20f;g.nearest=g.target=route.front();
    for(size_t i=1;i<route.size();++i){
        Vec3 delta=route[i]-route[i-1];delta.y=0;const float len2=length2(delta);
        const float t=len2>.001f?clampf(dot(p-route[i-1],delta)/len2,0,1):0;
        const Vec3 point=route[i-1]+delta*t;const float d=length2(point-p);
        if(d<best){best=d;g.nearest=point;g.segment=int(i-1);g.along=t;}
    }
    g.target=g.nearest;
    // Far off route, first guide back to the nearest safe route segment.
    float ahead=best>24*24?0.f:14.f;
    for(size_t i=size_t(g.segment)+1;i<route.size()&&ahead>0;++i){
        const Vec3 delta=route[i]-g.target;const float span=length(delta);
        if(span>ahead){g.target+=delta*(ahead/span);break;}
        g.target=route[i];ahead-=span;
    }
    g.distance=length(g.target-p);g.shelter=5;
    for(int i=0;i<5;++i)if(p.z<CHRISTMAS_SHELTERS[i].z+12){g.shelter=i;break;}
    return g;
}
