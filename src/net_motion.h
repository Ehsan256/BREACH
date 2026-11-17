#pragma once
#include "math.h"
#include <deque>
#include <cstdint>

// Remote presentation only. The owning player still simulates input immediately.
struct NetMotion {
    struct Sample { uint32_t seq=0; double time=0, arrival=0; Vec3 pos; float yaw=0,pitch=0; bool alive=true; };
    std::deque<Sample> samples;
    Vec3 pos; float yaw=0,pitch=0;
    double offset=0, lastRender=0, cursor=0;
    float interval=.05f,jitter=0,delay=.075f,extrapolated=0;
    float maximumSpeed=15.f;
    int accepted=0,stale=0,resets=0;
    bool push(const Sample& s);
    void render(double now);
};
