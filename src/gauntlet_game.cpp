#include "game.h"
#include "gauntlet_mode.h"
#include <cmath>

void Game::gauntletInitialize() {
    gauntlet.reset();
    gauntlet.startWave(1);
    // Set up wave state for initial spawn
    wave = 1;
    toSpawn = GAUNTLET_MIN_SUPPORTS + wave;
    spawnTimer = GAUNTLET_BOSS_SPAWN_DELAY;
    waveClear = false;
    waveClearTimer = 0;
    bossPending = true;
    bossSpawns = 0; // Reset boss spawn count
}

void Game::gauntletUpdate(float dt) {
    if (!gauntletOn()) return;
    if (!std::isfinite(dt) || dt < 0) return;
    if (gauntlet.finished()) return;

    // Count alive bosses by checking enemies with bossTier > 0
    int bossAlive = 0;
    int supportCount = 0;
    for (const auto& e : enemies) {
        if (e.alive) {
            if (e.bossTier > 0) {
                bossAlive++;
            } else {
                supportCount++;
            }
        }
    }

    gauntlet.tick(dt, bossAlive > 0, supportCount);

    // Wave transitions are handled by updateWaves() in game_update.cpp.
    // This function only updates the gauntlet timer/state and detects
    // wave-start changes for banner display.
    static int lastWave = 0;
    if (gauntlet.currentWave != lastWave) {
        lastWave = gauntlet.currentWave;
        if (lastWave > 1) {
            addFeed(std::string("GAUNTLET WAVE ") + std::to_string(lastWave) + " - BRING IT ON", Vec3(1.0f, 0.6f, 0.25f));
        }
        bannerTimer = 4.8f;
    }
}
