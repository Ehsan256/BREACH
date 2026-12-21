#include "game.h"

// Phase 7 tombstone suite: Castel simulation deleted, ids/wire/saves safe.
int runCastelTests(Game& g) {
    int pass = 0, fail = 0;
    auto check = [&](const char* name, bool ok) {
        (ok ? pass : fail)++;
        logLine("[castel] %s %s", ok ? "PASS" : "FAIL", name);
    };
    check("Castel retains its tombstoned mode ID",
          PVP_WW2 == 7 && PVP_CASTEL == 8 && pvpModeRemoved(PVP_CASTEL) &&
          !pvpModeSelectable(PVP_CASTEL));
    PvpRules r; r.modeMask |= 1u << PVP_CASTEL; r.castleAuthored = true;
    check("no map offers removed Castel, even explicitly authored ones",
          !r.supports(PVP_CASTEL) && !PvpRules().supports(PVP_CASTEL));
    PvpMatch m;
    m.addPlayer(1, 0, "BLUE"); m.addPlayer(2, 1, "RED");
    check("Castel match cannot start", !m.start(r, PVP_CASTEL) && !m.active);
    m.castleCarrier[0] = 1;
    m.castleRelease(1);
    m.tickCastel([](const Vec3&, const Vec3&) { return true; });
    check("flag simulation deleted: carriers pinned to -1",
          m.castleCarrier[0] == -1 && m.castleCarrier[1] == -1 && !m.over);
    check("castelOn can never be true", !g.castelOn());
    check("saved Castel selection migrates to TDM",
          pvpSanitizeMode(PVP_CASTEL) == PVP_TDM);
    PvpSnapshot snap; snap.mode = PVP_TDM;
    PvpSnapshot decoded;
    check("PV wire still carries tombstone castleCarrier fields",
          pvpDecodeState(pvpEncodeState(snap).c_str(), decoded) &&
          decoded.castleCarrier[0] == -1 && decoded.castleCarrier[1] == -1);
    logLine("[castel] %s (%d failures)", fail ? "FAIL" : "PASS", fail);
    return fail;
}
