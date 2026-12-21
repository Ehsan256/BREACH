#include "train_mode.h"
#include <algorithm>
#include <cmath>

// Phase 7 tombstone: The Train mode (PVP_TRAIN, id 10) was removed in
// Phase 1 and its brake/route simulation is deleted here. The enum value,
// mode name, TrainMatch fields and QS/QR wire shapes stay so old saves and
// net lines decode safely; trainOn() can never be true again. The Train
// *map* and its passing-scenery sections below stay playable in the
// surviving modes. See docs/PHASE7.md.
TrainSection trainSectionAt(double seconds){
    if(!std::isfinite(seconds)||seconds<0)return TRAIN_OPEN;
    const double phase=std::fmod(seconds,120.0);
    if(phase>=16&&phase<38)return TRAIN_STATION;
    if(phase>=58&&phase<82)return TRAIN_TUNNEL;
    if(phase>=100&&phase<116)return TRAIN_BRIDGE;
    return TRAIN_OPEN;
}
const char* trainSectionName(int section){
    switch(section){case TRAIN_STATION:return "STATION PASS";case TRAIN_TUNNEL:return "TUNNEL";case TRAIN_BRIDGE:return "VIADUCT";default:return "OPEN COUNTRY";}
}
const char* trainOutcomeName(int result){
    switch(result){case TRAIN_BRAKED:return "EMERGENCY BRAKES ENGAGED";case TRAIN_CRASHED:return "DEAD-END IMPACT";
        case TRAIN_DIVERTED:return "SAFE ROUTE REACHED";case TRAIN_FORFEIT:return "OPPOSING TEAM DISCONNECTED";
        case TRAIN_ABORTED:return "MATCH ABORTED";default:return "TRAIN IN MOTION";}
}
void TrainMatch::reset(int newEpoch){*this=TrainMatch();epoch=std::max(0,newEpoch);}
void TrainMatch::finish(int,int) {}                 // simulation deleted
float TrainMatch::nextTunnel()const{
    const double phase=std::fmod(std::max(0.0,clock),120.0);
    return phase>=58&&phase<82?0.f:float(phase<58?58-phase:178-phase);
}
void TrainMatch::tick(float,const std::vector<TrainActor>&) {}   // deleted
