#pragma once
#include "christmas.h"
#include <map>
#include <string>
#include <vector>

// Fragmented mode snapshots travel through the existing authenticated PvP
// channel. Only a complete, current sequence may replace playable state.
struct ChristmasAssembly {
    int epoch=0,seq=0,total=0;
    float age=0;
    std::vector<std::string> pieces;
    bool accept(const std::string&,int currentEpoch,std::string& completed);
};
struct ChristmasRuntime {
    ChristmasAssembly assembly;
    int request=0,appliedTurn=-1,appliedLife=-1,lastEvent=-1;
    int appliedStage=-1;
    std::map<int,int> admissions,teleports,shotsSeen;
    std::map<int,bool> teleportPending;
    std::map<int,unsigned> teleportMoveSeq;
    float triggerWait=0;
    unsigned lastCritical=0;
    float send=0,throwAnim=0,refillHold=0,botShot=0,announcement=0;
    int botTarget=0,botBurst=0;unsigned botDice=0;float botSettle=0;   // a bot Santa finding its aim
    bool botShotLands(int target,int skill,float distance,float interval);              // also sets the pause to the next shot
    std::map<int,int> botWaypoint;
    std::map<int,float> botWait;
    std::map<int,float> remoteShotReady;
    std::map<int,Vec3> renderPositions;
    std::string announcementText;
};
std::vector<std::string> christmasPackets(const ChristmasState&);
class Game;
int runChristmasGameTests(Game&);
int runChristmasNetTests(Game&);
int runChristmasAudioTests();
void christmasNativeProbe(Game&,float);
