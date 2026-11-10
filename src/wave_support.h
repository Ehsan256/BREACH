#pragma once
#include "math.h"
#include "modes.h"
#include <map>
#include <string>
#include <cstdint>

enum WaveSupportAction { WSA_DEFENSE=1, WSA_AMMO=2, WSA_REPAIR=3 };
struct WaveSupportState {
    int epoch=0,sequence=0,seen=0,wave=0,modifier=0;
    uint32_t seed=0;
    float clock=0,sync=0,ready=0,ammoReady=0,eliteAt=0;
    int joined=-1,eliteKind=-1,eliteNet=0,supply=0,appliedSupply=0;
    bool placed=false,elitePending=false,open=false,received=false;
    Vec3 station;
    ModeSentry defense;
    std::map<int,int> requests;
    int request=0,selected=0;
    float messageTime=0;
    std::string message;
};
inline uint32_t waveEncounterHash(uint32_t seed,int wave) {
    uint32_t h=seed^(uint32_t)wave*2654435761u;h^=h>>16;h*=2246822519u;h^=h>>13;h*=3266489917u;return h^(h>>16);
}
inline int waveSupportCost(int action){return action==WSA_DEFENSE?1000:action==WSA_AMMO?600:action==WSA_REPAIR?300:0;}
class Game;
int runWaveSupportTests(Game&);
