#include "game.h"

// Phase 7 tombstone suite: no Train net simulation remains.
int runTrainNetTests(Game& g) {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? pass : fail)++;
        logLine("[train-net] %s %s", ok ? "PASS" : "FAIL", name);
    };
    check("train net lines refused", !g.trainRead(2, "QR 1 1 1 1"));
    check("proto at least 106 (Phase 7)", NET_PROTO >= 106);
    logLine("[train-net] %s (%d failures)", fail ? "FAIL" : "PASS", fail);
    return fail;
}
