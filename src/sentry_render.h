#pragma once
#include "modes.h"
#include <map>
#include <string>

constexpr float SENTRY_MAX_HP=150.f;
constexpr int SENTRY_ROUNDS=180,PAID_SENTRY_ROUNDS=225;
struct SentryShooter {
    int epoch=0,life=0,sequence=0,weapon=-1,kind=-1;
    unsigned pellets=0;
    float firedAt=-1000;
};
struct SentryVisual {int shots=0;float flashUntil=0,spin=0,last=0;};
struct SentryDeployment {int epoch=0,life=0,request=0,charges=2;};
struct SentryRuntime {
    std::map<int,SentryShooter> shooters;
    std::map<int,SentryVisual> visuals;
    std::map<int,SentryDeployment> deployments;
    int request=0;
};
Vec3 sentryDirection(float yaw,float pitch);
Vec3 sentryMuzzle(const ModeSentry&,int barrel=0);
bool sentryBodyRay(const ModeSentry&,const Vec3& origin,const Vec3& direction,float maximum,float& hit);
bool sentryDamageAllowed(const ModeSentry&,float damage,int attacker,const PvpMatch&);
void sentryRenderRelease();
class Game;
int runSentryTests(Game&);
