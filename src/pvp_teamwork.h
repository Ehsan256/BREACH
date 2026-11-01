#pragma once
#include <vector>

enum PvpMedalKind { PVP_ASSIST, PVP_RECON_ASSIST, PVP_REVENGE, PVP_SAVIOR, PVP_MEDAL_COUNT };
struct PvpContribution { int attacker=0; float damage=0,time=0; };
struct PvpMedal { int player=0,victim=0,kind=0; };
struct PvpTeamwork {
    int assists=0,recon=0,revenge=0,savior=0,bonus=0,lastKiller=0,sequence=0;
    std::vector<PvpContribution> incoming;
};
int pvpMedalPoints(int kind);
const char* pvpMedalName(int kind);
struct PvpMatch;
void pvpRecordContribution(PvpMatch&,int attacker,int victim,float damage);
std::vector<PvpMedal> pvpAwardTeamwork(PvpMatch&,int killer,int victim);
class Game;
int runPvpTeamworkTests(Game&);
int runPvpSocialNetTests(Game&);
