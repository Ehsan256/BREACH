// Unified headless test runner (L5):  Breach.exe --alltests --mute
// Runs coltest, reloadtest, zombietest, settingstest and stairtest in one process, prints a summary to mw4.log and returns
// 0 only when every suite ran and reported zero failures. Each suite also still works on its own flag.
#include "game.h"
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <windows.h>

int runStairTests(Game& g);
int runPvpTests(Game& g);
int runUpgradeTests(Game& g);
int runHudTests();
int runLobbyTests();
int runPadTests();
int runTutorialTests();
int runBotTests(Game& g);
int runModeTests(Game& g);
int runProgTests();

namespace {
std::string logPath() {
    char p[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, p, MAX_PATH);
    char* s = strrchr(p, 92);
    if (s) s[1] = 0;
    return std::string(p) + "mw4.log";
}
long logSize() {
    FILE* f = fopen(logPath().c_str(), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fclose(f); return n;
}
// Count PASS / FAIL lines for a "[tag]" written after byte offset `from`.
void scan(long from, const char* tag, int& pass, int& fail) {
    pass = fail = 0;
    FILE* f = fopen(logPath().c_str(), "rb");
    if (!f) return;
    fseek(f, from, SEEK_SET);
    char line[2300];
    std::string t = std::string("[") + tag + "]";
    while (fgets(line, sizeof(line), f)) {
        if (!strstr(line, t.c_str())) continue;
        if (strstr(line, "PASS ")) pass++;
        else if (strstr(line, " FAIL ")) fail++;
    }
    fclose(f);
}
}

extern int runNativePolishTests(Game&);
extern int runPlayerExperienceTests(Game&);
extern int runArmoryIntegrationTests(Game&);
extern int runMatchSettingsTests(Game&);
extern int runPveBalanceTests(Game&);
extern int runPlayerRecoveryTests(Game&);
extern int runSentryTests(Game&);
extern int runDshkTests(Game&);
extern int runCoopTacticsTests(Game&);
extern int runProgressTests(Game&);
extern int runHostHandoffTests(Game&);
extern int runGraphicsTests();
extern int runEvolutionReplayTests(Game&);
extern int runClassicAkAssetTests();
extern int runOperatorHandsAssetTests();
extern int runMeleeRegressionTests(Game&);
extern int runInfectionHarpyTests(Game&);
extern int runInfectionTeleporterTests(Game&);
extern int runInfectionKnightmareTests(Game&);
extern int runInfectionPredatorTests(Game&);
extern int runInfectionTeleportFlowTests(Game&);
extern int runInfectionPoisonTests(Game&);
extern int runInfectionGrappleFlowTests(Game&);
extern int runInfectionFrameTests(Game&);
extern int runMoveTests(Game&);
extern int runDropkickTests(Game&);
extern int runFlintKnockTests(Game&);
extern int runHostConfigTests(Game&);
extern int runMutatorsTests(Game&);
extern int runNewModesTests(Game&);
extern int runPhase4Tests(Game&);
extern int runPhase5Tests(Game&);
extern int runPhase6Tests(Game&);
extern int runPhase7Tests(Game&);
int runLoadoutTests(Game&);
extern int runUiKitTests();
extern int runBodyTests(Game&);
extern int runHitPoseTests(Game&);
static const int NSUITES = 96;
int Game::runAllTests() {
    struct Suite { const char* name; int rc; int pass, fail; };
    Suite s[NSUITES] = { {"coltest", 0, 0, 0}, {"reloadtest", 0, 0, 0}, {"zombietest", 0, 0, 0}, {"settingstest", 0, 0, 0}, {"stairtest", 0, 0, 0}, {"traveltest", 0, 0, 0}, {"pvptest", 0, 0, 0}, {"hudtest", 0, 0, 0}, {"upgradetest", 0, 0, 0}, {"lobbytest", 0, 0, 0}, {"padtest", 0, 0, 0}, {"tutorialtest", 0, 0, 0}, {"bottest", 0, 0, 0}, {"modetest", 0, 0, 0}, {"progtest", 0, 0, 0}, {"extractiontest", 0, 0, 0}, {"polishtest", 0, 0, 0}, {"experiencetest", 0, 0, 0}, {"ww2", 0, 0, 0}, {"airsupport", 0, 0, 0}, {"gunship", 0, 0, 0}, {"armory", 0, 0, 0}, {"menutest", 0, 0, 0}, {"antiair", 0, 0, 0} };
    logLine("[alltests] ---- begin ----");
    s[24]={"palace-test",0,0,0};s[25]={"castel",0,0,0};
    s[26]={"palacehazards",0,0,0};s[27]={"combat",0,0,0};
    s[28]={"hunt-test",0,0,0};s[29]={"hunt-world-test",0,0,0};s[30]={"hands-test",0,0,0};
    s[31]={"air-fx-test",0,0,0};
    s[32]={"structure-test",0,0,0};
    s[33]={"train-mode-test",0,0,0};s[34]={"train-map-test",0,0,0};s[35]={"matchsettings",0,0,0};
    s[36]={"squad-test",0,0,0};s[37]={"wave-support-test",0,0,0};s[38]={"pve-balance-test",0,0,0};s[39]={"recovery-test",0,0,0};
    s[40]={"sentrytest",0,0,0};s[41]={"dshktest",0,0,0};s[42]={"coop-tactics",0,0,0};s[43]={"run-progress-test",0,0,0};s[44]={"hosthandoff",0,0,0};
    s[45]={"pvpnettest",0,0,0};
    s[46]={"evolutionarcade",0,0,0};s[47]={"evodecoy",0,0,0};s[48]={"evolutionchaos",0,0,0};s[49]={"evolutionreplay",0,0,0};
    s[50]={"juggernaut-test",0,0,0};s[51]={"juggernautgame",0,0,0};
    s[52]={"riot-test",0,0,0};s[53]={"riotgame",0,0,0};s[54]={"riotarena",0,0,0};
    s[55]={"deagletest",0,0,0};
    s[56]={"classicaktest",0,0,0};
    s[57]={"classicakassettest",0,0,0};
    s[58]={"operatorhandstest",0,0,0};
    s[59]={"operatorhandsassets",0,0,0};
    s[60]={"riotevents",0,0,0};s[61]={"riotmovement",0,0,0};
    s[62]={"graphicstest",0,0,0};
    s[63]={"knockout",0,0,0};s[64]={"knockoutcombat",0,0,0};s[65]={"knockoutintegration",0,0,0};
    s[66]={"christmas",0,0,0};s[67]={"christmasgame",0,0,0};s[68]={"christmasworld",0,0,0};s[69]={"christmasaudio",0,0,0};
    s[70]={"christmasstructure",0,0,0};
    s[71]={"melee-regression",0,0,0};s[72]={"infection-harpy",0,0,0};s[73]={"infection-teleporter",0,0,0};s[74]={"infection-knightmare",0,0,0};
    s[75]={"infection-predator",0,0,0};
    s[76]={"teleport-flow",0,0,0};
    s[77]={"infection-poison",0,0,0};
    s[78]={"grapple-flow",0,0,0};
    s[79]={"infection-frame",0,0,0};
    s[80]={"movetest",0,0,0};
    s[81]={"loadout-test",0,0,0};
    s[82]={"uitest",0,0,0};
    s[83]={"bodytest",0,0,0};
    s[84]={"hitpose",0,0,0};
    s[85]={"death-race",0,0,0};s[86]={"death-race-net",0,0,0};
    s[87]={"dropkick",0,0,0};
    s[88]={"flintknock",0,0,0};
    s[89]={"hostconfig",0,0,0};s[90]={"mutators",0,0,0};s[91]={"newmodes",0,0,0};s[92]={"phase4",0,0,0};s[93]={"phase5",0,0,0};s[94]={"phase6",0,0,0};
    s[95]={"phase7",0,0,0};
    // --list-suites logs every suite name; --suites a,b,c runs only those (run-tests.ps1 starts one process per
    // suite in parallel). Pass/fail rules are unchanged; an unknown name is an error, never a silent skip.
    const char* cl = GetCommandLineA();
    if (strstr(cl, "--list-suites")) {
        for (int i = 0; i < NSUITES; i++) logLine("[alltests] suite %s", s[i].name);
        return 0;
    }
    bool selected[NSUITES];
    for (int i = 0; i < NSUITES; i++) selected[i] = true;
    if (const char* f = strstr(cl, "--suites ")) {
        f += 9;
        while (*f == ' ') f++;
        std::string list;
        while (*f && *f != ' ' && *f != '"') list += *f++;
        for (int i = 0; i < NSUITES; i++) selected[i] = false;
        size_t at = 0;
        while (at <= list.size()) {
            size_t end = list.find(',', at);
            if (end == std::string::npos) end = list.size();
            std::string name = list.substr(at, end - at);
            if (!name.empty()) {
                bool known = false;
                for (int i = 0; i < NSUITES; i++) if (name == s[i].name) { selected[i] = known = true; }
                if (!known) { logLine("[alltests] FAIL unknown suite '%s' (see --list-suites)", name.c_str()); return 1; }
            }
            at = end + 1;
        }
    }
    for (int i = 0; i < NSUITES; i++) {
        if (!selected[i]) continue;
        long from = logSize();
        logLine("[alltests] running %s", s[i].name);
        try { switch (i) {
            case 0: runCollisionTests(); s[i].rc = 0; break;   // returns void: judged by its logged PASS/FAIL lines
            case 1: s[i].rc = runReloadTests(); break;
            case 2: s[i].rc = runZombieTests(); break;
            case 3: s[i].rc = runSettingsTests(); break;
            case 4: s[i].rc = runStairTests(*this); break;
            case 5: s[i].rc = runTraversalTests(); break;
            case 6: s[i].rc = runPvpTests(*this); break;
            case 7: s[i].rc = runHudTests(); break;
            case 8: s[i].rc = runUpgradeTests(*this); break;
            case 9: s[i].rc = runLobbyTests(); break;
            case 10: s[i].rc = runPadTests(); break;
            case 11: s[i].rc = runTutorialTests(); break;
            case 12: s[i].rc = runBotTests(*this); break;
            case 13: s[i].rc = runModeTests(*this); break;
            case 14: s[i].rc = runProgTests(); break;
            case 15: s[i].rc = runExtractionTests(*this); break;
            case 16: s[i].rc = runNativePolishTests(*this); break;
            case 17: s[i].name="experiencetest";s[i].rc=runPlayerExperienceTests(*this);break;
            case 18: s[i].name="ww2";s[i].rc=runWorldWarTests(*this);break;
            case 19: s[i].rc=runAirSupportTests(*this);break;
            case 20: s[i].rc=runGunshipTests(*this);break;
            case 21: s[i].rc=runArmoryIntegrationTests(*this);break;
            case 22: s[i].rc=runMenuTests();break;
            case 23: s[i].rc=runAntiAirTests(*this);break;
            case 32: s[i].rc=runPalaceStructureTests(*this);break;
            case 33: s[i].rc=runTrainModeTests()+runTrainGameTests(*this);break;
            case 34: s[i].rc=runTrainMapTests(*this);break;
            case 35: s[i].rc=runMatchSettingsTests(*this);break;
            case 36: s[i].rc=runSquadSupportTests(*this);break;
            case 37: s[i].rc=runWaveSupportTests(*this);break;
            case 38: s[i].rc=runPveBalanceTests(*this);break;
            case 40: s[i].rc=runSentryTests(*this);break;
            case 41: s[i].rc=runDshkTests(*this);break;
            case 42: s[i].rc=runCoopTacticsTests(*this);break;
            case 43: s[i].rc=runProgressTests(*this);break;
            case 44: s[i].rc=runHostHandoffTests(*this);break;
            case 45: s[i].rc=runPvpNetTests(*this);break;
            case 46: s[i].rc=runEvolutionArcadeTests(*this);break;
            case 47: s[i].rc=runEvolutionDecoyTests(*this);break;
            case 48: s[i].rc=runEvolutionChaosTests(*this);break;
            case 49: s[i].rc=runEvolutionReplayTests(*this);break;
            case 50: s[i].rc=runJuggernautTests();break;
            case 51: s[i].rc=runJuggernautGameTests(*this);break;
            case 52: s[i].rc=runRocketRiotTests();break;
            case 53: s[i].rc=runRocketRiotGameTests(*this);break;
            case 54: s[i].rc=runRocketRiotArenaTests(*this);break;
            case 55: s[i].rc=runDeagleTests(*this);break;
            case 56: s[i].rc=runClassicAkTests(*this);break;
            case 57: s[i].rc=runClassicAkAssetTests();break;
            case 58: s[i].rc=runOperatorHandsTests(*this);break;
            case 60: s[i].rc=runRocketRiotEventTests(*this);break;
            case 61: s[i].rc=runRocketRiotMovementTests(*this);break;
            case 59: s[i].rc=runOperatorHandsAssetTests();break;
            case 63: s[i].rc=runKnockoutTests(*this);break;
            case 64: s[i].rc=runKnockoutCombatTests(*this);break;
            case 65: s[i].rc=runKnockoutIntegrationTests(*this);break;
            case 66: s[i].rc=runChristmasTests(*this);break;
            case 67: s[i].rc=runChristmasGameTests(*this);break;
            case 68: s[i].rc=runChristmasWorldTests(*this);break;
            case 69: s[i].rc=runChristmasAudioTests();break;
            case 70: s[i].rc=runChristmasStructureTests(*this);break;
            case 71: s[i].rc=runMeleeRegressionTests(*this);break;
            case 72: s[i].rc=runInfectionHarpyTests(*this);break;
            case 74: s[i].rc=runInfectionKnightmareTests(*this);break;
            case 75: s[i].rc=runInfectionPredatorTests(*this);break;
            case 76: s[i].rc=runInfectionTeleportFlowTests(*this);break;
            case 77: s[i].rc=runInfectionPoisonTests(*this);break;
            case 78: s[i].rc=runInfectionGrappleFlowTests(*this);break;
            case 79: s[i].rc=runInfectionFrameTests(*this);break;
            case 80: s[i].rc=runMoveTests(*this);break;
            case 81: s[i].rc=runLoadoutTests(*this);break;
            case 82: s[i].rc=runUiKitTests();break;
            case 83: s[i].rc=runBodyTests(*this);break;
            case 84: s[i].rc=runHitPoseTests(*this);break;
            case 85: s[i].rc=runDeathRaceTests()+runDeathRaceGameTests(*this);break;
            case 86: s[i].rc=runDeathRaceNetTests(*this);break;
            case 87: s[i].rc=runDropkickTests(*this);break;
            case 88: s[i].rc=runFlintKnockTests(*this);break;
            case 89: s[i].rc=runHostConfigTests(*this);break;
            case 90: s[i].rc=runMutatorsTests(*this);break;
            case 91: s[i].rc=runNewModesTests(*this);break;
            case 92: s[i].rc=runPhase4Tests(*this);break;
            case 93: s[i].rc=runPhase5Tests(*this);break;
            case 94: s[i].rc=runPhase6Tests(*this);break;
            case 95: s[i].rc=runPhase7Tests(*this);break;
            case 73: s[i].rc=runInfectionTeleporterTests(*this);break;
            case 62: s[i].rc=runGraphicsTests();break;
            case 39: s[i].rc=runPlayerRecoveryTests(*this);break;
            case 24: s[i].rc=runWoodenPalaceTests(*this);break;
            case 25: s[i].rc=runCastelTests(*this);break;
            case 26: s[i].rc=runPalaceHazardTests(*this);break;
            case 27: s[i].rc=runCombatReactionTests(*this);break;
            case 28: s[i].rc=runHuntTests(*this)+runHuntGameTests(*this);break;
            case 29: s[i].rc=runHuntWorldTests(*this);break;
            case 30: s[i].rc=runHandsTests(*this);break;
            case 31: s[i].rc=runAirEffectsTests(*this);break;
        } } catch (const std::exception& error) {   // one broken suite must not hide the results of the rest
            s[i].rc = 1;
            logLine("[alltests] FAIL %s threw: %s", s[i].name, error.what());
        }
        const char* tag=i==36?"squadtest":i==37?"wave-support":i==38?"pvebalance":i==39?"recoverytest":i==79?"frame":s[i].name;   // infection-frame logs as [frame]
        scan(from,tag,s[i].pass,s[i].fail);
        if(i==85){int pass=0,fail=0;scan(from,"death-race-game",pass,fail);s[i].pass+=pass;s[i].fail+=fail;}
        if(i==33){int pass=0,fail=0;scan(from,"train-game",pass,fail);s[i].pass+=pass;s[i].fail+=fail;}
        if(i==28){int pass=0,fail=0;scan(from,"hunt-game",pass,fail);s[i].pass+=pass;s[i].fail+=fail;}
    }
    int bad = 0, ran = 0;
    for (int i = 0; i < NSUITES; i++) {
        if (!selected[i]) continue;
        ran++;
        bool ok = s[i].rc == 0 && s[i].fail == 0 && s[i].pass > 0;   // a suite that logged no PASS lines did not really run
        if (!ok) bad++;
        logLine("[alltests] %-13s %s  (%d pass, %d fail, rc=%d)", s[i].name, ok ? "OK  " : "FAIL", s[i].pass, s[i].fail, s[i].rc);
    }
    logLine("[alltests] ---- %s: %d of %d suites failed ----", bad ? "FAILED" : "ALL PASSED", bad, ran);
    return bad;
}
