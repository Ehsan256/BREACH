#pragma once
#include "netx.h"
#include <string>

// The existing lobby controller supplies ready-up, voting and tie resolution.
// This round-scoped instance leaves dedicated-server rotation independent.
struct PvpPostMatch {
    bool open=false;
    bool loadouts=false;   // this player has the Loadouts screen over the results; local only, never sent
    int epoch=0,sequence=0,seen=-1,request=0,page=0;
    float sync=0,age=0;
    NetLobbyCtl lobby;
    std::vector<std::pair<int,int>> requests;
    // Phase 4 party lobby (#7): next-mode queue votes + per-player handicaps.
    std::vector<std::pair<int,int>> queueVotes;              // player id -> mode id
    int queuedMode = -1;                                     // host-resolved winner
    struct PartyHandicap { int id; float hp=1,dmg=1,respawn=1; };
    std::vector<PartyHandicap> handicaps;
};
std::string pvpEncodePost(const PvpPostMatch&);
bool pvpDecodePost(const char*,PvpPostMatch&);
struct PvpPostLayout {
    float x=0,y=0,w=0,h=0,ui=1,row=0,tableY=0,progY=0,voteY=0,teamY=0,readyY=0;
    int rows=8;
};
PvpPostLayout pvpPostLayout(int width,int height);
class Game;
int runPvpPostMatchTests(Game&);
