#include "game.h"

// Phase 7 tombstone suite: Train mode glue deleted, map stays registered.
int runTrainGameTests(Game& g) {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? pass : fail)++;
        logLine("[train-game] %s %s", ok ? "PASS" : "FAIL", name);
    };
    check("Train mode id is tombstoned and removed",
          PVP_TRAIN == 10 && pvpModeRemoved(PVP_TRAIN) && !pvpModeSelectable(PVP_TRAIN));
    check("trainOn can never be true", !g.trainOn() && !g.trainCanUseControl(1));
    check("QS/QR train lines are refused",
          !g.trainRead(0, "QS 1 1 0 0 0 0 0 0 0 -1 -1 0") && g.trainSnapshot().empty());
    check("saved Train selection migrates to TDM",
          pvpSanitizeMode(PVP_TRAIN) == PVP_TDM);
    check("The Train map is still registered", trainMapId() >= 0);
    logLine("[train-game] %s (%d failures)", fail ? "FAIL" : "PASS", fail);
    return fail;
}
