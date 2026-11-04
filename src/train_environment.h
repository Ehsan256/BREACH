#pragma once
// Shared moving scenery geometry. Train-local movement stays stable while the
// world travels towards +Z. Rendering, cover and authoritative rays use exactly
// these same spans; tunnel protection never depends on a cosmetic scene label.
#include "math.h"
#include <array>
#include <cmath>

struct TrainEnvironmentSpan {
    float lo=0,hi=0;
    float center() const { return (lo+hi)*.5f; }
    bool visibleNear(float z,float radius=300) const { return hi>=z-radius&&lo<=z+radius; }
};
inline double trainEnvironmentPhase(double clock) {
    return std::fmod(std::max(0.0,clock),120.0);
}
inline TrainEnvironmentSpan trainTunnelRange(double clock) {
    const float center=float((trainEnvironmentPhase(clock)-70.0)*24.0);
    return {center-432.f,center+432.f};
}
inline TrainEnvironmentSpan trainStationRange(double clock) {
    const float center=float((trainEnvironmentPhase(clock)-27.0)*24.0);
    return {center-280.f,center+280.f};
}
inline void trainTunnelRange(double clock,float& lo,float& hi) {
    const auto s=trainTunnelRange(clock);lo=s.lo;hi=s.hi;
}
inline void trainStationRange(double clock,float& lo,float& hi) {
    const auto s=trainStationRange(clock);lo=s.lo;hi=s.hi;
}
// Ceiling bottom is 10 m; playable roofs are 6.2 m. Side walls leave a 16 m
// opening around the 12 m-wide train. Station canopies cover only the platforms.
inline int trainEnvironmentSolids(double clock,std::array<AABB,5>& boxes) {
    const auto tunnel=trainTunnelRange(clock),station=trainStationRange(clock);
    boxes[0]={{-10,10,tunnel.lo},{10,11,tunnel.hi}};
    boxes[1]={{-10,-1,tunnel.lo},{-8,10,tunnel.hi}};
    boxes[2]={{8,-1,tunnel.lo},{10,10,tunnel.hi}};
    boxes[3]={{-22,9.2f,station.lo},{-8,9.6f,station.hi}};
    boxes[4]={{8,9.2f,station.lo},{22,9.6f,station.hi}};
    return int(boxes.size());
}
