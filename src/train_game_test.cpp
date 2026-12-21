#include "game.h"
#include "train_environment.h"
#include <cmath>
#include <memory>

// The Train mode was removed in Phase 1 (single-map-locked to the Train map). This suite
// now pins: pvpStart refusal, stale-selection migration, the Train MAP staying playable in
// surviving modes, and Train objectives never activating outside the tombstoned mode.
// Dormant train simulation coverage lives in train_mode_test / train_map_test.
int runTrainGameTests(Game&){
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok){(ok?pass:fail)++;logLine("[train-game] %s %s",ok?"PASS":"FAIL",name);};
    struct Restore {prog::Profile profile=prog::g_prof;Settings settings=g_set;bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;~Restore(){prog::g_prof=profile;g_set=settings;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;}} restore;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const int map=trainMapId();check("The Train map is registered for real Game integration",map>=0);
    if(map<0)return fail;
    g.mapIndex=map;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.pvpBotCount=0;g.clearGameplayInput();
    check("Train mode id is tombstoned and removed",PVP_TRAIN==10&&pvpModeRemoved(PVP_TRAIN)&&!pvpModeSelectable(PVP_TRAIN));
    check("full Game refuses removed Train mode",!g.pvpStart(PVP_TRAIN)&&!g.trainOn()&&!g.pvpOn());
    const PvpRules* rules=pvpRulesForMap(map);
    check("Train map rules offer surviving modes, never Train/S&D",
          rules&&rules->supports(PVP_TDM)&&rules->supports(PVP_FFA)&&!rules->supports(PVP_TRAIN)&&!rules->supports(PVP_SND)&&
          (rules->modeMask&pvpRemovedModeMask())==0);
    check("the Train map supports ordinary Team Deathmatch",g.pvpStart(PVP_TDM)&&g.pvpOn()&&!g.trainOn());
    g.trainUpdate(30);check("Train objectives never activate in another PvP mode",!g.train.started&&g.train.clock==0);
    g.pvpStop();check("stopping clears objective state and leaves no active match",!g.trainOn()&&!g.train.started&&g.train.clock==0&&g.trainRt.leases.empty());
    // A stale selection (old save / shelf / config) must migrate, never start Train.
    g.gameMode=MODE_DEATHMATCH;g.pvpSel=pvpSanitizeMode(PVP_TRAIN);g.netMode=0;g.netChoice=0;g.mapIndex=map;
    check("stale Train selection migrates to Team Deathmatch",g.pvpSel==PVP_TDM);
    g.deploy();
    check("deployment starts the migrated mode on the Train map, not Train mode",
          g.pvpOn()&&g.pvpm.mode==PVP_TDM&&!g.trainOn()&&(int)g.mapIndex==map);
    g.pvpStop();g.net.leave();
    logLine("[train-game] ---- %d pass, %d fail ----",pass,fail);return fail;
}
