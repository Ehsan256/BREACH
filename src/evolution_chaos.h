#pragma once
#include "math.h"
#include <string>
#include <vector>

// Optional, host-owned Evolution rules. All times are match-clock seconds;
// never modify weapon definitions, the global gravity constant or map collision.
enum EvoChaosKind { EVO_CHAOS_NONE=0, EVO_CHAOS_GRAVITY, EVO_CHAOS_PADS, EVO_CHAOS_OVERCLOCK };
constexpr float EVO_CHAOS_WARNING=4.f, EVO_CHAOS_DURATION=14.f;
constexpr float EVO_CHAOS_PAD_RADIUS=1.25f, EVO_CHAOS_PAD_IMPULSE=9.8f;
struct EvoChaosPadLease { int id=0,life=0; float until=0; };
struct EvoChaosState {
    int epoch=0,serial=0,kind=EVO_CHAOS_NONE;
    unsigned seed=0;
    bool enabled=false;
    float clock=0,warningAt=0,beginsAt=0,endsAt=0,nextAt=0;
    std::vector<Vec3> pads;
    // Presentation and per-body pad cooldowns are local; never transmitted.
    float sendAt=0,receivedAt=-1;
    int heardSerial=-1,heardPhase=-1;
    std::vector<EvoChaosPadLease> leases;
    int phase() const; // 0 waiting/off, 1 warning, 2 active
    bool active(int event) const { return enabled&&kind==event&&phase()==2; }
};
const char* evolutionChaosName(int kind);
const char* evolutionChaosHint(int kind);
void evolutionChaosBegin(EvoChaosState& state,int epoch,unsigned seed,bool enabled,float now=0);
bool evolutionChaosTick(EvoChaosState& state,float now); // authority only; true on a schedule change
std::string evolutionChaosEncode(const EvoChaosState& state);
bool evolutionChaosDecode(const std::string& line,int epoch,EvoChaosState& state);

// Regression entry points used by --evolutionchaostest / --evolutionchaosnettest.
class Game;
int runEvolutionChaosTests(Game&);
int runEvolutionChaosNetTests(Game&);
