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
