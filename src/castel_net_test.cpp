#include "game.h"

// Phase 7 tombstone suite: no Castel net simulation remains to test; the
// wire fields decode and a forged Castel snapshot cannot start a match.
int runCastelNetTests(Game&) {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? pass : fail)++;
        logLine("[castel-net] %s %s", ok ? "PASS" : "FAIL", name);
    };
    PvpSnapshot snap; snap.mode = PVP_CASTEL; snap.castleCarrier[0] = 5;
    PvpSnapshot decoded;
    check("forged Castel carrier snapshot is rejected",
          !pvpDecodeState(pvpEncodeState(snap).c_str(), decoded));
    snap.castleCarrier[0] = -1;
    check("empty Castel tombstone snapshot decodes",
          pvpDecodeState(pvpEncodeState(snap).c_str(), decoded) &&
          decoded.mode == PVP_CASTEL);
    check("proto at least 106 (Phase 7)", NET_PROTO >= 106);
    logLine("[castel-net] %s (%d failures)", fail ? "FAIL" : "PASS", fail);
    return fail;
}
