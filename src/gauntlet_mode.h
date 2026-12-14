#pragma once
#include "math.h"
#include <string>
#include <vector>

// GAUNTLET - boss rush PvE mode.
// Players face escalating boss waves. Each wave spawns a boss with support
// enemies. Clear the wave within the time limit or the game ends.

constexpr float GAUNTLET_WAVE_TIME = 120.f;     // 2 minutes per wave
constexpr int   GAUNTLET_MAX_WAVES = 7;          // waves 1..7
constexpr float GAUNTLET_BOSS_SPAWN_DELAY = 3.f; // delay before boss spawns
constexpr int   GAUNTLET_MIN_SUPPORTS = 2;       // support enemies per wave

struct GauntletWave {
    int waveNum = 0;
    float timer = 0;
    int bossAlive = 0;       // how many bosses remain in this wave
    int supportsAlive = 0;
    int supportsTotal = 0;
    bool bossSpawned = false;
    bool supportsSpawned = false;
    bool complete = false;
};

enum GauntletPhase { GAUNTLET_WAITING, GAUNTLET_ACTIVE, GAUNTLET_COMPLETE, GAUNTLET_FAILED };

struct GauntletState {
    int epoch = 0;
    GauntletPhase phase = GAUNTLET_WAITING;
    int currentWave = 0;
    float waveTimer = 0;
    float gameClock = 0;
    float spawnDelay = 0;
    int totalWaves = GAUNTLET_MAX_WAVES;
    int bossesKilled = 0;
    int supportsKilled = 0;
    int totalScore = 0;
    GauntletWave wave;

    void reset();
    void tick(float dt, bool bossAlive, int supportCount);
    void startWave(int waveNum);
    void completeWave();
    void fail();
    bool finished() const { return phase == GAUNTLET_COMPLETE || phase == GAUNTLET_FAILED; }
    float remaining() const { return std::max(0.f, waveTimer); }
    const char* phaseName() const;
};
