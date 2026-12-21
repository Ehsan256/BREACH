#include "train_mode.h"
#include <cmath>
#include <vector>

extern void logLine(const char* fmt, ...);

// Phase 7 tombstone suite: Train simulation deleted, scenery sections stay.
int runTrainModeTests() {
    int passed = 0, failed = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? passed : failed)++;
        logLine("[train-mode-test] %s %s", ok ? "PASS" : "FAIL", name);
    };
    TrainMatch m; m.reset(9);
    TrainActor a; a.id = 1; a.team = 0; a.alive = a.present = true;
    m.tick(60.f, {a});
    check("train simulation deleted: tick never starts or finishes",
          !m.started && !m.finished() && m.clock == 0 && m.outcome == TRAIN_NO_RESULT);
    m.finish(0, TRAIN_BRAKED);
    check("finish is a tombstone no-op", !m.finished() && m.winner == -1);
    check("scenery sections still cycle for the Train map",
          trainSectionAt(0) == TRAIN_OPEN && trainSectionAt(20) == TRAIN_STATION &&
          trainSectionAt(70) == TRAIN_TUNNEL && trainSectionAt(110) == TRAIN_BRIDGE);
    check("section/outcome names stay for old saves",
          trainSectionName(TRAIN_TUNNEL)[0] == 'T' &&
          trainOutcomeName(TRAIN_BRAKED)[0] == 'E');
    logLine("[train-mode-test] %s (%d failures)", failed ? "FAIL" : "PASS", failed);
    return failed;
}
