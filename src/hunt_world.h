#pragma once
#include "hunt_maps.h"
#include <map>
#include <string>

struct HuntWorldItem {
    int seq=0,collider=-1,lamp=-1;
    float health=0,disabledUntil=0;
    bool used=false,open=false,broken=false,on=true;
};
struct HuntWorld {
    int map=-1,epoch=-1,sequence=0,seen=-1,audioPhase=-1,audioEvent=-1;
    float sync=0,heartbeat=0,ambient=0,messageUntil=0,lastEmp=-1,footstep=0;
    std::string message;
    std::vector<HuntWorldItem> items;
    std::map<int,int> requests;
    unsigned trapSignature=0;
    int trapSeen=-1,trapPending=-1;
    std::vector<HuntTrap> incomingTraps;
    std::vector<bool> incomingPresent;
};
std::vector<std::string> huntWorldPackets(int epoch,int sequence,const HuntWorld&,const std::vector<HuntTrap>&);
bool huntWorldDecode(HuntWorld&,std::vector<HuntTrap>&,int epoch,const std::string&);
class Game;
int runHuntWorldTests(Game&);
