#pragma once
#include "christmas.h"
#include <map>

// The visible body and its shadow use the same authoritative life policy.
// Escape is represented by the lake splash, never by an invulnerable target.
bool christmasActorVisible(const ChristmasState&,const ChristmasPlayer*);
bool christmasSnowPoseAllowed(const ChristmasState&,const ChristmasPlayer*);
int christmasVisibleSantaWeapon(const ChristmasState&,int reportedWeapon);

struct ChristmasPresentationEvents {
    int epoch=-1,turn=-1;
    std::map<int,int> admission,arrivalSerial,status;
    std::vector<int> arrivals,escapes;
    // First observation is a baseline. Later repeated snapshots must not
    // replay arrivals, splashes or speech; a new round starts a new baseline.
    void observe(const ChristmasState&);
};
int runChristmasPresentationTests();
