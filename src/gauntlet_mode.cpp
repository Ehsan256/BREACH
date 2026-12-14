#include "gauntlet_mode.h"
#include <cmath>
#include <algorithm>

void GauntletState::reset() {
    epoch++;
    phase = GAUNTLET_WAITING;
    currentWave = 0;
    waveTimer = 0;
    gameClock = 0;
    spawnDelay = 0;
    totalWaves = GAUNTLET_MAX_WAVES;
    bossesKilled = 0;
    supportsKilled = 0;
    totalScore = 0;
    wave = GauntletWave();
}

void GauntletState::startWave(int waveNum) {
    currentWave = waveNum;
    wave.waveNum = waveNum;
    wave.timer = GAUNTLET_WAVE_TIME;
    wave.bossAlive = 1 + (waveNum >= 4 ? 1 : 0);  // double bosses at wave 4+
    wave.supportsTotal = GAUNTLET_MIN_SUPPORTS + waveNum;
    wave.supportsAlive = 0;
    wave.bossSpawned = false;
    wave.supportsSpawned = false;
    wave.complete = false;
    waveTimer = GAUNTLET_WAVE_TIME + GAUNTLET_BOSS_SPAWN_DELAY;
    spawnDelay = GAUNTLET_BOSS_SPAWN_DELAY;
    phase = GAUNTLET_ACTIVE;
}

void GauntletState::tick(float dt, bool bossAlive, int supportCount) {
    if (finished()) return;
    if (!std::isfinite(dt) || dt < 0) return;

    gameClock += dt;

    if (phase == GAUNTLET_WAITING) {
        // Waiting for first wave to be triggered
        return;
    }

    if (phase == GAUNTLET_ACTIVE) {
        waveTimer -= dt;
        wave.timer = std::max(0.f, waveTimer);

        if (spawnDelay > 0) {
            spawnDelay -= dt;
        }

        // Track alive boss/supports
        if (bossAlive) {
            wave.bossAlive = 1 + (currentWave >= 4 ? 1 : 0);
        } else {
            wave.bossAlive = 0;
        }
        wave.supportsAlive = supportCount;

        // Check wave completion: all bosses dead and no more active bosses pending
        if (!bossAlive && supportCount == 0 && spawnDelay <= 0) {
            completeWave();
            return;
        }

        // Time out: fail
        if (waveTimer <= 0) {
            fail();
            return;
        }
    }
}

void GauntletState::completeWave() {
    wave.complete = true;
    bossesKilled += wave.bossAlive > 0 ? 1 + (currentWave >= 4 ? 1 : 0) : 0;
    totalScore += 100 * currentWave;

    if (currentWave >= totalWaves) {
        phase = GAUNTLET_COMPLETE;
    } else {
        // Brief pause before next wave
        waveTimer = 3.0f;
        phase = GAUNTLET_WAITING;
    }
}

void GauntletState::fail() {
    phase = GAUNTLET_FAILED;
}

const char* GauntletState::phaseName() const {
    switch (phase) {
        case GAUNTLET_WAITING: return "PREPARE";
        case GAUNTLET_ACTIVE: return "BOSS WAVE";
        case GAUNTLET_COMPLETE: return "VICTORY";
        case GAUNTLET_FAILED: return "FAILED";
        default: return "UNKNOWN";
    }
}
