#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

struct EvoDuel {
    int a=0,b=0,ak=0,bk=0,owner=0,run=0,seq=0;
};
struct EvoAward {
    int id=0,seq=0,peakGap=0,comeback=0,struggle=0,life=0;
    int stage=-1,stageDeaths=0;
    float finalAt=-1,shortestFinal=-1;
};
struct EvoRivalryEvent { int seq=0,killer=0,victim=0,kind=0;float at=0;EvoDuel duel; };
struct EvoRivalryState {
    int epoch=0,seq=0,seenEvent=0,rival=0;
    float sync=0,cardUntil=0;
    size_t sendCursor=0;
    std::vector<std::string> outgoing;
    EvoRivalryEvent card;
    std::map<std::pair<int,int>,EvoDuel> duels;
    std::map<int,EvoAward> awards;
};
struct PvpMatch;
void evoRivalryTrack(EvoRivalryState&,const PvpMatch&);
bool evoRivalryKill(EvoRivalryState&,const PvpMatch&,int killer,int victim,int event,EvoRivalryEvent&);
std::string evoRivalryEncodeEvent(int epoch,const EvoRivalryEvent&);
std::vector<std::string> evoRivalryEncodeState(const EvoRivalryState&);
bool evoRivalryDecode(EvoRivalryState&,const std::string&,EvoRivalryEvent* event=nullptr);
class Game;
int runEvolutionArcadeTests(Game&);
int runEvolutionArcadeNetTests(Game&);
void evolutionArcadeNativeProbe(Game&,float);
