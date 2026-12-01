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
enum InfectionEvent { INFECTION_NO_EVENT, INFECTION_SUPPLY_DROP, INFECTION_HUNT_SURGE, INFECTION_BLACKOUT,
    INFECTION_DOUBLE_POINTS, INFECTION_QUIET_STEPS, INFECTION_RESTOCK, INFECTION_EVENT_COUNT };
enum InfectionDevice { INFECTION_DEVICE_NONE, INFECTION_DEVICE_FLARE, INFECTION_DEVICE_HOWL };
enum InfectionOutcome { INFECTION_OUTCOME_NONE, INFECTION_OUTCOME_CONVERTED, INFECTION_OUTCOME_HELD,
    INFECTION_OUTCOME_EXHAUSTED, INFECTION_OUTCOME_DISCONNECTED, INFECTION_OUTCOME_RESCUED };
enum InfectionPreset { INFECTION_BALANCED, INFECTION_SURVIVOR_FAVORED, INFECTION_HORDE_FAVORED, INFECTION_PRESET_COUNT };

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
    float lungeCharge = .27f, lungeCooldown = 1.35f;
    float rescueWindow = 60, rescueWait = 12, rescueBoard = 2.5f;
    float lastHealth = 125, lastSpeed = 1.1f, firstDuelReveal = 40, revealInterval = 20, revealDuration = 3;
    float revealWarning = 3, bottleRange = 12, breakerDuration = 15, breakerCooldown = 35;
    float cacheRefillDelay = 22, medkitRefillDelay = 55, quietFinalSeconds = 25;
    int flaresPerRound = 3;
    float flareThrowSpeed = 17, flareGravity = 12;
    float flareDuration = 15, howlDuration = 3.5f, howlCooldown = 32;
    int primaryReserves = 4, secondaryReserves = 5, cacheMagazines = 3;
    float survivorSight = 9.5f, infectedSight = 45;
    bool events = true;
    float firstEvent = 60, eventCooldown = 45;
};

const InfectionConfig& infectionConfig();
bool infectionMapSupported(int map);
constexpr int INFECTION_MAX_RESPAWNS = 20;
const char* infectionEventName(int event);
const char* infectionPresetName(int preset);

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
struct InfectionArenaCue {
    const char* name;
    int site;
    float warning, active;
};
InfectionArenaCue infectionArenaCue(int map, float elapsed);
bool infectionSurgeAllowed(float now, float duration, float nextReveal, float revealUntil, int players);
float infectionClawPose(float swingProgress, float contactPose, int kind=INFECTION_RUNNER);

struct InfectionPlayer {
    int kind=INFECTION_RUNNER,selected=INFECTION_RUNNER,spitRequest=0;
    float nextSpit=0,spitAt=-10;
    float survived = 0, infectedTime = 0, nextStrike = 0;
    int infections = 0, supplies = 0, ammoGrants = 0;
    bool wasFirst = false, wasLast = false;
    Vec3 bottlePos;
    float bottleAt = 0;
    Vec3 devicePos;
    float deviceUntil = 0;
    int device = INFECTION_DEVICE_NONE;
    int entrance = 0;
    bool reinforcement = false;
    int respawnsUsed = 0;           // this zombie's own respawns, out of InfectionRound::respawnLimit
    int flares = 3;                 // throws left this round
    Vec3 flareFrom;                 // throw origin; devicePos is where it lands
    float flareThrownAt = 0, flareLandAt = 0;
};

// Position of a thrown flare at match time t: a gravity arc that ends at devicePos.
inline Vec3 infectionFlarePos(const InfectionPlayer& p, float t) {
    const float flight = p.flareLandAt - p.flareThrownAt;
    if (flight <= 0 || t >= p.flareLandAt) return p.devicePos;
    const float u = t <= p.flareThrownAt ? 0.f : (t - p.flareThrownAt) / flight;
    Vec3 at = p.flareFrom + (p.devicePos - p.flareFrom) * u;
    at.y += .5f * infectionConfig().flareGravity * u * (1-u) * flight * flight;
    return at;
}

struct InfectionRound {
    std::vector<InfectionSpit> spit; int spitSerial=0; float snapshotClock=0;
    int phase = INFECTION_WAITING, first = -1, last = -1, playersAtStart = 0;
    int conversion = 0, convertedId = -1, event = INFECTION_NO_EVENT;
    int eventSerial = 0, supplySite = -1;
    int previousEvent = INFECTION_NO_EVENT, breakerSite = -1;
    bool deferredSurge = false;
    int respawnLimit = 5, ticketsUsed = 0, outcome = INFECTION_OUTCOME_NONE, preset = INFECTION_BALANCED;
    float elapsed = 0, eventUntil = 0, nextEvent = 0, nextReveal = 0, revealUntil = 0;
    float breakerUntil = 0, breakerReady = 0;
    float firstConversion = -1, lastSurvivorAt = -1;
    Vec3 reveal, firstClawPos;
};

struct InfectionMark {
    Vec3 pos;
    float until = 0;
    int ammoMask = 0;
};

struct InfectionGearTransfer {
    int request = 0, life = 0, weapon = -1, rounds = 0;
};

struct InfectionField {
    int sequence = 0, received = 0;
    int alarm = -1, spoiled = -1, rescueSite = -1, bracer = -1;
    int doorHealth = 3;
    bool alarmUsed = false, spoilUsed = false, rescueEnabled = false;
    float braceUntil = 0, rescueAt = 0, boardingSince = 0;
    InfectionMark noise;
    int noiseKind = 0, noiseSerial = 0, noiseSeen = 0;
    float nextTrailAt = 0, nextCueAt = 0, publishAt = 0;
    std::vector<InfectionMark> droppedAmmo, blood;
};
