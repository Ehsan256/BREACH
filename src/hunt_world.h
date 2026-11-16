#pragma once
#include "hunt_maps.h"
#include <map>
#include <string>

struct HuntWorldItem {
    int seq=0,collider=-1,lamp=-1;
    float health=0,disabledUntil=0;
    bool used=false,open=false,broken=false,on=true;
};
enum HuntAudioCue { HA_THERMAL, HA_SCAN, HA_EMP, HA_SHOCK, HA_OVERDRIVE, HA_CLASS, HA_HEAL, HA_INTERRUPTED, HA_EXPIRED, HA_DISGUISE, HA_COUNT };
struct HuntAudioState {
    int epoch=-1,local=-1,klass=-1;
    float ready[6]={},intensity=0,feedbackUntil=0,propChangedAt=0;
    int heals=0,feedback=-1;
    unsigned active=0;
};
unsigned huntAudioAdvance(const HuntState&,int local,float healthFraction,bool visibleHunterNear,HuntAudioState&);
class Audio;
void huntPlayAbilityCues(Audio&,unsigned cues,int klass);
int runHuntAudioTests();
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
    HuntAudioState audio;
};
std::vector<std::string> huntWorldPackets(int epoch,int sequence,const HuntWorld&,const std::vector<HuntTrap>&);
bool huntWorldDecode(HuntWorld&,std::vector<HuntTrap>&,int epoch,const std::string&);
class Game;
int runHuntWorldTests(Game&);
