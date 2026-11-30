#pragma once

#include "math.h"
#include <vector>

constexpr int INFECTION_SURVIVOR = 0;
constexpr int INFECTION_INFECTED = 1;
enum InfectionClass { INFECTION_RUNNER, INFECTION_SPITTER, INFECTION_BRUTE, INFECTION_CLASS_COUNT };
constexpr int INFECTION_POISON_WEAPON=-24;
struct InfectionClassDef { const char* name; float health,speed,damage,cooldown,windup,duration; int creature; };
const InfectionClassDef& infectionClassDef(int kind);
float infectionCullDistance(bool infected);
struct InfectionSpit {
    int id=0,owner=0,life=0; Vec3 pos,velocity;
    float born=0,impact=-1,nextTick=0;
};

enum InfectionPhase { INFECTION_WAITING, INFECTION_PREPARING, INFECTION_ACTIVE, INFECTION_FINISHED };
enum InfectionEvent { INFECTION_NO_EVENT, INFECTION_SUPPLY_DROP, INFECTION_DOUBLE_SPEED, INFECTION_BLACKOUT, INFECTION_DOUBLE_POINTS };

struct InfectionBalance {
    float seconds, openingHealth, openingRespawn;
};

struct InfectionConfig {
    InfectionBalance lobbies[7] = {
        {180, 150, 3}, {240, 175, 2.5f}, {240, 200, 2},
        {240, 225, 2}, {240, 225, 2}, {300, 250, 1.5f}, {300, 250, 1.5f}
    };
    float preparation = 10, infectedHealth = 150, infectedRespawn = 2;
    float infectedSpeed = 1.2f, openingSpeed = 1.25f, meleeDamage = 100, meleeCooldown = .8f;
    float clawWindup = .36f, clawDuration = .58f;
    float flashlightRange = 7.5f, flashlightVisibility = 32, flashlightDownTilt = .18f;
    float lastHealth = 125, lastSpeed = 1.1f, firstDuelReveal = 40, revealInterval = 20, revealDuration = 3;
    float revealWarning = 3, bottleRange = 12, breakerDuration = 15, breakerCooldown = 35;
    float cacheRefillDelay = 45, quietFinalSeconds = 25;
    float survivorSight = 9.5f, infectedSight = 45;
    bool events = true;
    float firstEvent = 60, eventCooldown = 45;
};

const InfectionConfig& infectionConfig();
bool infectionMapSupported(int map);

struct InfectionLighting {
    float darkness, sight, fogDensity, mapLampGain;
};
InfectionLighting infectionLighting(bool infected, bool blackout);
float infectionEmergencyLamp(float clock, int site);

struct InfectionFlashlight {
    float used = 0, outage = 0;
    unsigned cycle = 0;
    float advance(bool switchedOn, float dt, unsigned seed);
};

struct InfectionRoute {
    const char* name;
    Vec3 pickup, approach[2], light;
    int pickupType;
};
const InfectionRoute* infectionRoutes(int map, int& count);
int infectionNearestRoute(int map, const Vec3& pos);
float infectionClawPose(float swingProgress, float contactPose, int kind=INFECTION_RUNNER);

struct InfectionPlayer {
    int kind=INFECTION_RUNNER,selected=INFECTION_RUNNER,spitRequest=0;
    float nextSpit=0,spitAt=-10;
    float survived = 0, infectedTime = 0, nextStrike = 0;
    int infections = 0, supplies = 0;
    bool wasFirst = false, wasLast = false;
    Vec3 bottlePos;
    float bottleAt = 0;
};

struct InfectionRound {
    std::vector<InfectionSpit> spit; int spitSerial=0; float snapshotClock=0;
    int phase = INFECTION_WAITING, first = -1, last = -1, playersAtStart = 0;
    int conversion = 0, convertedId = -1, event = INFECTION_NO_EVENT;
    int eventSerial = 0, supplySite = -1;
    int previousEvent = INFECTION_NO_EVENT, breakerSite = -1;
    float elapsed = 0, eventUntil = 0, nextEvent = 0, nextReveal = 0, revealUntil = 0;
    float breakerUntil = 0, breakerReady = 0;
    float firstConversion = -1, lastSurvivorAt = -1;
    Vec3 reveal, firstClawPos;
};
