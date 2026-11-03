#include "game.h"

int runArmoryTests();
int runArmoryGameTests(Game&);
int runArmoryUiTests();
int runArmoryNetTests(Game&);
int runArmoryPreviewTests(Game&);

int runArmoryIntegrationTests(Game& game) {
    int failures=0;
    auto suite=[&](const char* name,int result) {
        logLine("[armory] %s %s",result?"FAIL":"PASS",name);
        failures+=result!=0;
    };
    suite("catalog, ownership, loadouts and persistence",runArmoryTests());
    suite("configured weapons in gameplay",runArmoryGameTests(game));
    suite("native layout and navigation",runArmoryUiTests());
    suite("sender-specific network configurations",runArmoryNetTests(game));
    suite("actual-model assembly and preview bounds",runArmoryPreviewTests(game));
    return failures;
}
