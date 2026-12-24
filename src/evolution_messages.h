#pragma once
// Evolution message cards: what is said, how often, and in which order. Pure (no Game, no GL).
// At most one large card and three small feed lines are on screen; everything else waits, or is dropped when it got old.
#include "evolution_fun.h"
#include <deque>

enum EvoMsgKind {
    EVM_PROMOTED, EVM_FIRST_BLOOD, EVM_DOUBLE, EVM_TRIPLE, EVM_MULTI, EVM_STREAK, EVM_LONG_SHOT, EVM_POINT_BLANK, EVM_HEADSHOT,
    EVM_SLAP, EVM_SLAP_SOFT, EVM_SLAP_BACK, EVM_SLAPPED, EVM_SLAPPED_SOFT, EVM_BOUNTY, EVM_LEAD, EVM_LEAD_LOST, EVM_COMEBACK,
    EVM_STUCK, EVM_ONE_AWAY, EVM_GOLD_ME, EVM_GOLD_OTHER, EVM_GOLD_KILL, EVM_GOLD_STILL, EVM_REVENGE, EVM_REPEAT, EVM_KILLED_AGAIN,
    EVM_RELOADING, EVM_SELF, EVM_BOX_LOST, EVM_VICTORY, EVM_DEFEAT,
    EVM_CARDS,                                                        // above: large cards with text pools; below: small feed lines
    EVM_F_FIRST=EVM_CARDS, EVM_F_SLAP, EVM_F_GOLD, EVM_F_MULTI, EVM_F_BOX_DROP, EVM_F_BOX_OPEN, EVM_F_BOX_ITEM, EVM_F_BOX_GONE, EVM_F_BOOST, EVM_F_LEAD,
    EVM_COUNT,
    EVM_BOX=EVM_COUNT, EVM_BOOST                                      // large cards whose text comes from the item
};
enum EvoSound { EVS_NONE=-1, EVS_POP, EVS_SLAP, EVS_FANFARE, EVS_GOLD, EVS_SAD, EVS_TICK, EVS_JINGLE, EVS_CLUCK, EVS_SQUEAK, EVS_HIC, EVS_WHISTLE,
                EVS_LAND, EVS_CONFETTI, EVS_BOING, EVS_JET, EVS_DISCO, EVS_WIN, EVS_LOSE, EVS_BUBBLE, EVS_COUNT };
struct EvoMsgText { const char* head; const char* line; };
struct EvoMsgDef { const char* label; int icon; Vec3 color; int priority, sound; const EvoMsgText* text; int count; };
const EvoMsgDef& evoMsgDef(int kind);                                 // kind < EVM_COUNT

struct EvoMsg {
    int kind=-1, icon=0, priority=0, sound=EVS_NONE;
    Vec3 color{1,1,1};
    std::string label, head, line, tag;                               // tag: the useful part, e.g. "+25 HP / NOW M4A1"
    float at=0, seconds=2.6f;
};
struct EvoMsgVars { std::string name, gun; int n=0; };
struct EvoStageWatch { int epoch=0, stage=-1, struggle=0; bool leads=false, passed=false, last=false; std::map<int,int> stages; };
struct EvoMsgBoard {
    EvoMsg card; float cardAt=-10;                                    // cardAt: when it appeared
    std::vector<EvoMsg> queue, feed;                                  // newest feed line last
    std::map<int,int> lastText;
    unsigned rng=0x51f15e;
    std::deque<int> heard;                                            // kill events already told
    EvoStageWatch watch;
    bool showing(float now)const{return card.kind>=0&&now<cardAt+card.seconds;}
};
constexpr float EVM_MIN_SHOW=.75f, EVM_STALE=3.5f, EVM_FEED_SECONDS=5.f;
std::string evoMsgName(const std::string& raw);                       // printable, at most 16 letters
EvoMsg evoMsgMake(EvoMsgBoard& b,int kind,const EvoMsgVars& v);       // never the same text twice in a row
void evoMsgPush(EvoMsgBoard& b,EvoMsg m,float now);                   // large card
void evoMsgFeed(EvoMsgBoard& b,EvoMsg m,float now);
bool evoMsgTick(EvoMsgBoard& b,float now);                            // true when a new card came up (play its sound)
int evoMsgForKill(const EvoKillFact& f,int me);                       // card kind, or -1
int evoMsgFeedForKill(const EvoKillFact& f,int me);                   // feed kind, or -1
// Lead changes, comebacks, being stuck and the katana, read from the ladder itself. Returns the kinds that just happened to `me`.
struct EvoStageNews { std::vector<int> mine; int goldOther=0, passedBy=0, newLeader=0; };
EvoStageNews evoMsgStages(EvoStageWatch& w,const PvpMatch& m,int me);

// What this screen remembers between frames. Never sent.
struct EvoPing { Vec3 pos; float at=-10; };
struct EvoFunLocal {
    int epoch=0, airJumps=0, warp=0, boxSerial=0, boxPhase=0, hops=0, tick=-1;
    bool started=false, overTold=false;
    float hiccupAt=0, softUntil=-1, jetFloor=1e9f, jetSound=0, cluckAt=0, discoAt=-100, sparkAt=0, shuffleSeen=0, confettiAt=-10, squash=0;
    Vec3 chicken; float chickenYaw=0; int chickenSerial=0;
    std::map<int,int> boosts; std::map<int,EvoPing> pings;
    EvoMsg verdict;
};

// ---- synthesized sounds (22050 Hz mono, built once) ----
const std::vector<short>& evoSoundPcm(int id);
constexpr int EVO_SOUND_RATE=22050;
