#include "net_motion.h"
#include <algorithm>
#include <cmath>

static float angleMix(float a,float b,float t) { return a+std::remainder(b-a,2*PI)*t; }
bool NetMotion::push(const Sample& s) {
    if(!std::isfinite(s.time)||!std::isfinite(s.arrival)||!std::isfinite(s.pos.x)||!std::isfinite(s.pos.y)||!std::isfinite(s.pos.z)||!std::isfinite(s.yaw)||!std::isfinite(s.pitch))return false;
    if(!samples.empty()) {
        const auto& prev=samples.back();
        if((int32_t)(s.seq-prev.seq)<=0 || s.time<prev.time){stale++;return false;}
        float dt=(float)(s.time-prev.time),gap=(float)(s.arrival-prev.arrival);
        if(dt>0 && dt<.5f){interval=lerpf(interval,dt/(uint32_t)(s.seq-prev.seq),.1f);jitter=lerpf(jitter,std::fabs(gap-dt),.12f);}
        const float travelLimit=maximumSpeed>24.f&&dt>0&&dt<=.35f?std::max(8.f,clampf(maximumSpeed,15.f,320.f)*dt*1.5f+1.f):8.f;
        if(length(s.pos-prev.pos)>travelLimit || s.alive!=prev.alive || gap>1) {samples.clear();resets++;}
    }
    if(samples.empty()) {offset=s.arrival-s.time;pos=s.pos;yaw=s.yaw;pitch=s.pitch;lastRender=0;cursor=s.time;}
    else offset=std::min(offset,s.arrival-s.time);
    samples.push_back(s);while(samples.size()>32)samples.pop_front();accepted++;return true;
}
void NetMotion::render(double now) {
    if(samples.empty())return;
    float dt=lastRender>0?(float)std::max(0.0,std::min(.1,now-lastRender)):0;lastRender=now;
    float want=clampf(interval*1.5f+jitter*2,.06f,.15f);
    delay+=clampf(want-delay,-dt*.12f,dt*.12f);
    double at=now-offset-delay;
    cursor=std::max(cursor,at);at=cursor;extrapolated=0;
    while(samples.size()>2 && samples[1].time<=at)samples.pop_front();
    if(at<=samples.front().time){pos=samples.front().pos;yaw=samples.front().yaw;pitch=samples.front().pitch;return;}
    if(at<samples.back().time) {
        for(size_t i=1;i<samples.size();i++)if(samples[i].time>=at){auto& a=samples[i-1];auto& b=samples[i];float t=(float)((at-a.time)/std::max(.00001,b.time-a.time));pos=lerp(a.pos,b.pos,t);yaw=angleMix(a.yaw,b.yaw,t);pitch=lerpf(a.pitch,b.pitch,t);return;}
    }
    auto& b=samples.back();Vec3 velocity;
    if(samples.size()>1 && b.alive){auto& a=samples[samples.size()-2];float gap=(float)(b.time-a.time);if(gap>.001f){velocity=(b.pos-a.pos)/gap;float speed=length(velocity),limit=clampf(maximumSpeed,15.f,320.f);if(speed>limit)velocity=velocity*(limit/speed);}}
    extrapolated=(float)std::min(maximumSpeed>90.f?.025:.1,std::max(0.0,at-b.time));
    pos=b.pos+velocity*extrapolated;yaw=b.yaw;pitch=b.pitch;
}
