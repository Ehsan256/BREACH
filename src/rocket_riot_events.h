#pragma once
#include "math.h"
#include <string>
#include <vector>

enum RiotEventKind {
    RIOT_EVENT_NONE=0, RIOT_EVENT_BLACKOUT, RIOT_EVENT_LOW_GRAVITY,
    RIOT_EVENT_SPEED_DEMON, RIOT_EVENT_EARTHQUAKE, RIOT_EVENT_REVERSE_CONTROLS,
    RIOT_EVENT_BOUNCY_WORLD, RIOT_EVENT_DOUBLE_EXPLOSIONS, RIOT_EVENT_ROCKET_RAIN,
    RIOT_EVENT_SLOW_MOTION, RIOT_EVENT_INSTANT_RELOAD, RIOT_EVENT_COUNT
};
constexpr float RIOT_EVENT_WARNING=3.f, RIOT_EVENT_DURATION=18.f, RIOT_EVENT_BREAK=6.f;
constexpr float RIOT_INSTANT_FIRE_INTERVAL=.18f;
struct RiotRainStrike { int id=0; Vec3 target; float launchAt=0; bool launched=false; };
struct RiotEventState {
    int epoch=0,serial=0,kind=RIOT_EVENT_NONE;
    unsigned seed=1;
    bool enabled=false,waiting=true;
    float clock=0,warningAt=0,beginsAt=0,endsAt=0,nextAt=12.f;
    std::vector<RiotRainStrike> rain;
    // Local transport/presentation and host rain scheduling, never client authority.
    float sendAt=0,receivedClock=-1,syncAge=0,nextRainAt=0;
    int rainSerial=0;
    int phase() const;
};
const char* rocketRiotEventName(int kind);
const char* rocketRiotEventHint(int kind);
void rocketRiotEventsBegin(RiotEventState&,int epoch,unsigned seed);
bool rocketRiotEventsTick(RiotEventState&,float dt,bool waiting);
std::string rocketRiotEventsEncode(const RiotEventState&);
bool rocketRiotEventsDecode(const std::string&,int epoch,RiotEventState&);
class Game;
int runRocketRiotEventTests(Game&);
int runRocketRiotEventNetTests(Game&);
