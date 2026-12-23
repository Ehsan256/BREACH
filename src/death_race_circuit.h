#pragma once
#include "math.h"
#include <array>
#include <vector>

// Everything that differs between Death Race maps. The vehicle rules read the
// active circuit; it is chosen from the map (level build and match reset), so
// every PC derives the same one and nothing extra goes over the network.
// All "fraction" values are positions along the lap, 0..1.
namespace circuit {
// Route ids double as behaviour: every circuit provides all five, in this order.
constexpr int lake=0,timber=1,pass=2,roof=3,tunnel=4,routeCount=5;
//   lake   = low-grip surface      timber = plank barriers to smash
//   pass   = elevated lane         roof   = jump with a lower deck
//   tunnel = covered service road
struct Route { const char* name;float begin,end,side,offset,halfWidth; };
struct Span { float from,to; };
struct BoostPad { float distance,side; };
constexpr int CHRISTMAS=0,CANYON=1,circuitCount=2;
struct Def {
    const char* name;
    std::vector<Vec3> control;          // closed Catmull-Rom centreline
    Span narrow,wide;                   // 4.8 m and 9 m half-width stretches (else 7)
    std::array<float,2> ramps;
    std::array<float,2> rails;int crossings;   // level crossings with trains
    std::array<Route,routeCount> lanes;        // begin/end as fractions
    std::array<float,9> pickups;
    std::array<Span,2> slippery,drifted;       // low grip / deep edge drift
    std::array<BoostPad,4> pads;               // distance as fraction
    bool hazards;                              // living sandstorm + shootable traps
    const char* slipperyNotice,*driftNotice;
};
const Def& def(int id);
const Def& def();       // the active circuit
int active();
void activate(int id);
// Scoped switch for code that must build one circuit without disturbing another.
struct Scope { int previous;explicit Scope(int id):previous(active()){activate(id);}~Scope(){activate(previous);} };
}
