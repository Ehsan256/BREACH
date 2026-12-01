#pragma once
#include "math.h"
#include <map>
#include <string>

constexpr float KNOCKOUT_ARENA_RADIUS=40.f;
constexpr float KNOCKOUT_BALL_RADIUS=.85f;
constexpr float KNOCKOUT_BALL_CEILING=24.f;
constexpr float KNOCKOUT_BALL_MAX_SPEED=30.f;
constexpr float KNOCKOUT_GOAL_Z=33.f;
constexpr float KNOCKOUT_GOAL_HALF_WIDTH=7.f;
constexpr float KNOCKOUT_GOAL_HEIGHT=5.f;
constexpr float KNOCKOUT_GOAL_BACK=37.f;
constexpr float KNOCKOUT_KICKOFF_TIME=3.f;
constexpr int KNOCKOUT_GOAL_POINTS=5;

struct KnockoutState {
    int epoch=0,seq=0,resetSerial=0,goalSerial=0;
    int projectileFloor=1; // host-only: pre-goal rockets cannot strike the next kickoff
    int goals[2]={0,0},teamScore[2]={0,0};
    int lastGoalTeam=-1,lastScorer=-1,lastTouch=-1,lastTouchTeam=-1;
    Vec3 pos={0,KNOCKOUT_BALL_RADIUS,0},vel,renderPos={0,KNOCKOUT_BALL_RADIUS,0},spin;
    bool waiting=true;
    float clock=0,kickoff=KNOCKOUT_KICKOFF_TIME,goalPulse=0;
    // Transport and presentation fields are not client authority.
    float sendTimer=0,receiveAge=0,touchAge=999,unstickTime=0,bounceSound=0;
    Vec3 receivedPos={0,KNOCKOUT_BALL_RADIUS,0},receivedVel;
    std::map<int,int> blasts; // projectile -> throwable epoch; bounded and reset each round
};

std::string knockoutEncode(const KnockoutState&);
bool knockoutDecode(const std::string&,int epoch,KnockoutState&);
class Game;
int runKnockoutTests(Game&);
int runKnockoutNetTests(Game&);
int runKnockoutCombatTests(Game&);
int runKnockoutIntegrationTests(Game&);
void knockoutNativeProbe(Game&,float);
