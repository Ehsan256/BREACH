#pragma once
#include "math.h"
struct ExperienceState {
    bool help=false,practiceOpen=false,moving=false;
    int range=1,armor=0,map=-1,run=-1,wave=-1;
    Vec3 anchor,forward,right,rally;
    bool rangeReady=false,rallyActive=false,rallyDone=false;
    bool scavenger=false,rallyInZone=false,rallyContested=false;
    int rallyStage=0;
    Vec3 rallyStops[3];
    float rallyLeft=60;
    float rallyProgress=0,threatSound=0,bombSound=0,elapsed=0;
    int shotsBase=0,hitsBase=0,killsBase=0;
    int practiceHits=0,lastHitShot=-1;
    float recoilPeak=0;
};
