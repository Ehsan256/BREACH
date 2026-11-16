#pragma once
#include "math.h"
#include "weapon_presentation.h"
#include <array>
#include <deque>
#include <map>
#include <string>
#include <vector>

// A bounded recording of authoritative actor transforms, never a second simulation.
constexpr int EVO_REPLAY_FRAMES=64;
constexpr float EVO_REPLAY_SECONDS=3.f;
struct EvoReplayPose {
    int id=0,life=0,skin=0,weapon=0,attach=0;
    bool alive=true;
    Vec3 pos;
    float yaw=0,pitch=0;
    WeaponPresentation weaponPose;
    // Actual pose channels used by the existing articulated operator renderer.
    float phase=0,speed=0,direction=0,aim=.7f,crouch=0,kick=0,lean=0,leanF=0;
    float hit=0,death=0;
    int deathKind=-1;
    float deathSide=1;
};
struct EvoReplayFrame { float time=0;std::vector<EvoReplayPose> actors; };
struct EvoReplaySample { float time=0;std::array<EvoReplayPose,2> actors; };
struct EvoReplayClip {
    int epoch=0,event=0,killer=0,victim=0,killerLife=0,victimLife=0;
    std::string killerName,victimName;
    float impact=0;
    std::vector<EvoReplaySample> frames;
};
struct EvoReplayState {
    int epoch=0,event=0,finishedEvent=0;
    bool sawLive=false,ready=false,started=false,ended=false,impactSound=false;
    bool collecting=false,hasEnd=false;
    float nextSample=0,age=0,playhead=0,wait=0,sendClock=0,nextSync=0;
    int sendIndex=0,expected=0;
    unsigned checksum=0;
    std::deque<EvoReplayFrame> history;
    EvoReplayClip clip;
    std::vector<EvoReplaySample> incoming;
    std::vector<bool> received;
    std::vector<std::string> outbound;
    Vec3 camera,forward={0,0,-1};
    std::array<EvoReplayPose,2> display;
};

// Strict wire codec shared by the actual receive path and regression tests.
std::vector<std::string> evoReplayEncode(const EvoReplayClip& clip);
bool evoReplayReceive(EvoReplayState& state,const char* line,int epoch);
bool evoReplayValid(const EvoReplayClip& clip);
bool evoReplaySampleAt(const EvoReplayClip& clip,float time,std::array<EvoReplayPose,2>& out);
float evoReplayDuration(const EvoReplayClip& clip);
float evoReplayTime(const EvoReplayClip& clip,float playbackAge);
