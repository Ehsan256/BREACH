#pragma once
// Evolution fun rules: golden katana, mystery box, underdog boosts and the facts behind the message cards.
// Everything here is pure state owned by the host. Clients only mirror it: every line repeats the full state,
// so lost, repeated and reordered packets, late joiners and reconnects all end up with the same picture.
//   EF S  world: switches, box, effects for everybody, gun shuffle      (reliable on change, repeated)
//   EF P  one player: running effects, bubble, boost, place swap        (reliable on change, repeated)
//   EF C  the rubber chicken                                            (unreliable, 8 times a second)
//   EF K  one kill, with everything a message needs to know about it    (reliable once, repeated once)
// Times are match-clock seconds. Weapon definitions, collision and other modes are never touched.
#include "math.h"
#include "pvp_evolution.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

struct PvpMatch;
struct PvpPlayer;
struct PvpKillResult;

enum EvoFx { EFX_SPEED, EFX_JUMPS, EFX_AMMO, EFX_BIGHEAD, EFX_TINY, EFX_ICE, EFX_MOON, EFX_JETPACK, EFX_HICCUP, EFX_BUBBLE,
             EFX_SPY, EFX_TRACK, EFX_FAMOUS, EFX_TURBO, EFX_SKIP, EFX_DISCO, EFX_COUNT };
struct EvoFxDef { const char* name; const char* hint; int icon; Vec3 color; };
const EvoFxDef& evoFxDef(int fx);

// ---- mystery box ----
enum EvoItemId { EVI_GUN_SKIP, EVI_ARMOR, EVI_COFFEE, EVI_TRIPLE_JUMP, EVI_ENDLESS_AMMO, EVI_BUBBLE, EVI_SPY, EVI_SWAP, EVI_BIG_HEAD, EVI_TINY,
                 EVI_ICE, EVI_MOON, EVI_HICCUPS, EVI_CHICKEN, EVI_CONFETTI, EVI_EMPTY,
                 EVI_ALL_HEADS, EVI_SHUFFLE, EVI_DISCO, EVI_MOON_PARTY, EVI_SLIPPERY, EVI_ALL_TINY, EVI_FAMOUS, EVI_TAX,
                 EVI_TURBO, EVI_TRACKER, EVI_BOGO, EVI_SPRING_PARTY, EVI_AMMO_PARTY, EVI_ESPRESSO_PARTY, EVI_HICCUP_PARTY, EVI_COUNT };
enum EvoItemKind { EVK_GIFT, EVK_JOKE, EVK_TRAP, EVK_PARTY };   // helps the opener / harmless / against the opener / happens to everybody
struct EvoItem { const char* name; const char* line; int icon, kind, weight, fx; float seconds; };
const EvoItem& evoItem(int id);
Vec3 evoItemColor(int kind);

enum EvoBoxPhase { EVB_NONE, EVB_FALLING, EVB_LANDED, EVB_ROLL, EVB_RESULT };
constexpr float EVB_FALL=4.f, EVB_LIFE=25.f, EVB_ROLL_TIME=2.2f, EVB_SHOW=3.5f, EVB_REACH=1.3f, EVB_HOP=.7f;
constexpr float EVO_BUBBLE_ABSORB=60.f, EVO_ARMOR_GIFT=60.f;
struct EvoBox {
    int serial=0, phase=EVB_NONE, opener=0, openerLife=0, item=-1, hops=0;
    bool shy=false;
    float at=0, hopAt=-10;
    Vec3 pos, from;                 // a shy box hops from -> pos
    Vec3 place(float t) const;      // where it is drawn and touched now
};

// ---- underdog boosts ----
enum EvoBoostId { EVU_JETPACK, EVU_CHICKEN, EVU_SKIP, EVU_TURBO, EVU_BUBBLE, EVU_TRACK, EVU_COUNT };
struct EvoBoost { const char* name; const char* line; int icon, fx; float seconds; };
const EvoBoost& evoBoost(int id);
constexpr int EVU_GAP=5, EVU_CLOSE=2;                        // guns behind the leader: starts / ends
constexpr float EVU_WAIT=3.f, EVU_EVERY=40.f;

struct EvoFunPlayer {
    int id=0, life=0, rev=0;
    float until[EFX_COUNT]={};
    float bubble=0;                                          // damage the bubble still takes
    int boost=-1, boostSerial=0; float boostAt=0;
    int warp=0; Vec3 warpAt; float warpYaw=0, warpTime=0;    // place swap, applied once by the owner of the body
    // Host only.
    bool behind=false, dirty=false;
    float behindSince=-1, nextBoost=0, sentAt=-10;
};
struct EvoChicken { int serial=0, target=0, owner=0; float until=0, at=0; Vec3 pos; float yaw=0; };

enum EvoKillFlag { EVF_HEAD=1, EVF_SLAP=2, EVF_LOST=4, EVF_HOLDER=8, EVF_BOUNTY=16, EVF_REVENGE=32, EVF_LONG=64, EVF_POINT=128,
                   EVF_RELOADING=256, EVF_SKIPPED=512, EVF_SELF=1024, EVF_FIRST=2048, EVF_REPEAT=4096, EVF_WIN=8192, EVF_ALL=16383 };
struct EvoKillFact { int event=0, killer=0, victim=0, weapon=-1, flags=0, metres=0, streak=0, multi=0, pair=0; float at=0; };

struct EvoKillTrack { int life=0, streak=0, multi=0, lastKiller=0; float lastAt=-100; };
struct EvoFunState {
    int epoch=0, rules=0, rev=0;
    float until[EFX_COUNT]={};                               // effects for everybody
    int shuffle=0; float shuffleFrom=0, shuffleUntil=0;
    EvoBox box;
    std::vector<EvoFunPlayer> players;
    EvoChicken chicken;
    // Host only.
    bool dirty=false, first=false;
    unsigned rng=1; float nextBox=0, sentAt=-10, chickenSent=-10, peckAt=0;
    std::vector<int> recent; int lastBoost=-1;
    std::vector<Vec3> spots, route; int lastSpot=-1; float routeAt=-10;
    std::map<int,EvoKillTrack> track; std::map<std::pair<int,int>,int> pairs;
    std::vector<EvoKillFact> repeat;
    EvoFunPlayer* find(int id); const EvoFunPlayer* find(int id) const;
    EvoFunPlayer& get(int id);
    unsigned roll(unsigned n);                               // 0..n-1
};

void evoFunBegin(EvoFunState& s,int epoch,unsigned seed,int rules,float now);
// True while the effect runs on this player (their own or a shared one). Ends with the life, the match and the clock.
bool evoFx(const EvoFunState& s,const PvpMatch& m,int id,int fx);
float evoFxLeft(const EvoFunState& s,const PvpMatch& m,int id,int fx);
void evoFxGive(EvoFunState& s,const PvpMatch& m,int id,int fx,float seconds);

int evoChickenTarget(const PvpMatch& m,int owner);
int evoBoxPick(EvoFunState& s,const PvpMatch& m,int opener);           // weighted, never one of the last three
// One authority step. hop(from,away,out) finds a safe place next to a shy box. Returns the item that opened this step, or -1.
using EvoHop=std::function<bool(const Vec3&,const Vec3&,Vec3&)>;
int evoBoxTick(EvoFunState& s,const PvpMatch& m,const EvoHop& hop);
struct EvoGive { std::vector<int> vitals; int swapA=0, swapB=0; bool ladder=false, chicken=false; };
EvoGive evoItemGive(EvoFunState& s,PvpMatch& m,int item,int opener);
bool evoUnderdog(const PvpMatch& m,int id,int& gap);                    // five guns behind and in the bottom third
std::vector<int> evoBoostTick(EvoFunState& s,PvpMatch& m);             // ids boosted this step
void evoFunPlayersTick(EvoFunState& s,PvpMatch& m);                     // expiry, deaths, skips
float evoBubbleAbsorb(EvoFunState& s,const PvpMatch& m,int victim,float damage); // damage left

// Call right after PvpMatch::kill() accepted a kill.
EvoKillFact evoFunFact(EvoFunState& s,const PvpMatch& m,const PvpKillResult& kr,int event,int killer,int victim,int weapon,bool head,float metres,bool reloading);

std::string evoFunEncodeWorld(const EvoFunState& s);
std::string evoFunEncodePlayer(const EvoFunState& s,const EvoFunPlayer& p);
std::string evoFunEncodeChicken(const EvoFunState& s);
std::string evoFunEncodeKill(int epoch,const EvoKillFact& f);
// Rejects malformed and stale lines as a whole. `kill` receives an EF K line.
bool evoFunDecode(EvoFunState& s,const std::string& line,EvoKillFact* kill=nullptr);

class Game;
int runEvolutionFunTests(Game&);
int runEvolutionFunNetTests(Game&);
void evolutionFunNativeProbe(Game&,float dt);
