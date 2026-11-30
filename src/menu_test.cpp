#include "game.h"
#include "menu_layout.h"
#include "mapdef.h"
#include <cstring>
#include <memory>
#include <set>
int menuArtworkMap(int row,int current);

int Game::runMenuTests() {
    auto fixture=std::make_unique<Game>(); Game& t=*fixture;
    t.mute=true; t.state=ST_MENU; t.width=1280; t.height=720;
    Settings saved=g_set; bool dirty=g_setDirty; g_setDirty=false;
    int pass=0,fail=0;
    auto check=[&](const char* name,bool ok) { logLine("[menutest] %s %s",ok?"PASS":"FAIL",name); ok?++pass:++fail; };
    {
        std::set<int> competitiveArt;bool stable=true;
        for(int mode=0;mode<PVP_COUNT;mode++) {
            const int art=menuArtworkMap(500+mode,0);
            competitiveArt.insert(art);
            stable&=art>=0&&art<mapDefCount()&&art==menuArtworkMap(500+mode,mapDefCount()-1);
        }
        check("Mode cards and previews share stable distinct representative battlefields",stable&&competitiveArt.size()>=10);
        bool mapArt=true;for(int map=0;map<mapDefCount();map++)mapArt&=menuArtworkMap(RID_MAP0+map,0)==map;
        check("Map card and highlighted preview use the exact selected battlefield",mapArt);
        check("Practice preview matches its desert card rather than the current match",menuArtworkMap(RID_MODE0+MODE_PRACTICE,0)==2&&menuArtworkMap(RID_MODE0+MODE_PRACTICE,3)==2);
    }
    auto reset=[&](int page) {
        t.mu=MenuUi(); t.msUi=MatchUi(); t.mu.page=page; t.state=ST_MENU; t.clicked=false;
        t.net.leave(); t.netChoice=0; t.gameMode=MODE_SURVIVAL; t.mapIndex=0;
        std::memset(t.pressed,0,sizeof(t.pressed)); std::memset(t.keys,0,sizeof(t.keys)); g_setDirty=false;
    };
    auto rows=[&]() { std::vector<MenuRow> r; t.menuBuildRows(r); return r; };
    auto select=[&](int id) { auto r=rows(); for(int i=0;i<(int)r.size();i++)if(r[i].id==id) { t.mu.row=i; return true; } return false; };
    {
        reset(PG_MAPS);t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_EVOLUTION;
        check("Evolution offers the standalone Cookie Land arena",select(RID_MAP0+cookieLandMapId()));
        check("Evolution does not offer the gated Christmas campaign",!select(RID_MAP0+christmasMapId()));
        const auto* rule=pvpRulesForMap(cookieLandMapId());std::string error;
        check("Cookie Land has valid Evolution rules and 24 FFA spawn pockets",rule&&rule->modeMask==((1u<<PVP_EVOLUTION)|(1u<<PVP_INFECTION))&&rule->ffa.size()==24&&pvpValidateRules(*rule,error));
        t.pvpSel=PVP_INFECTION;
        check("Infection offers Cookie Land, Wooden Palace and The Train",select(RID_MAP0+cookieLandMapId())&&select(RID_MAP0+25)&&select(RID_MAP0+26));
        t.pvpSel=PVP_CHRISTMAS;
        check("Christmas still offers its campaign map, not the arena",select(RID_MAP0+christmasMapId())&&!select(RID_MAP0+cookieLandMapId()));
        t.gameMode=MODE_PRACTICE;
        check("Cookie Land is available for practice",select(RID_MAP0+cookieLandMapId()));
        reset(PG_MAPS);
    }
    auto key=[&](int vk) {
        std::memset(t.pressed,0,sizeof(t.pressed)); t.pressed[vk]=true;
        t.menuFrame(.016f,t.state==ST_PAUSE); std::memset(t.pressed,0,sizeof(t.pressed));
    };
    auto click=[&](float x,float y) { t.mu.mx=x; t.mu.my=y; t.mu.pmx=x; t.mu.pmy=y; t.clicked=true; t.menuFrame(.016f,t.state==ST_PAUSE); t.clicked=false; };
    // Configuration checks use a real ephemeral UDP host. A developer's live
    // game can own the normal menu port (25900); these fixtures must neither
    // compete for it nor close it. Host creation itself is covered by nettest.
    auto isolatedHost=[&](bool coop) { return t.net.host(0,coop,t.mapIndex,t.playerName); };

    reset(PG_MAIN); select(RID_SETTINGS); int settingsRow=t.mu.row;
    key(VK_RETURN); key(VK_ESCAPE);
    check("Settings returns to its originating home selection",t.mu.page==PG_MAIN && t.mu.row==settingsRow);
    select(RID_ARSENAL); int armoryRow=t.mu.row; key(VK_RETURN); t.armoryBack();
    check("Armory restores the selected home entry",t.mu.page==PG_MAIN && t.mu.row==armoryRow);
    select(RID_PROFILE); int profileRow=t.mu.row; key(VK_RETURN); key(VK_ESCAPE);
    check("Profile restores the selected home entry",t.mu.page==PG_MAIN && t.mu.row==profileRow);
    select(RID_PLAY); key(VK_RETURN);
    check("Solo opens the mode browser without deploying",t.mu.page==PG_MODES && t.state==ST_MENU);
    select(RID_MODE0+MODE_PRACTICE); key(VK_RETURN);
    check("Mode selection opens its setup",t.mu.page==PG_PLAY && t.gameMode==MODE_PRACTICE && t.state==ST_MENU);
    select(RID_DIFF); auto diff=t.difficulty; key(VK_RETURN);
    check("Enter adjusts a selected setup choice without deploying",t.state==ST_MENU && t.difficulty!=diff);
    select(RID_MODE); int modeRow=t.mu.row; key(VK_RETURN); key(VK_ESCAPE);
    check("Cancelling mode selection returns to setup",t.mu.page==PG_PLAY && t.mu.row==modeRow);
    select(RID_MAP); int mapRow=t.mu.row; key(VK_RETURN);
    check("Enter on Map opens the browser",t.mu.page==PG_MAPS);
    select(RID_MAP0+1); key(VK_RETURN);
    check("Map selection returns to the same setup control",t.mu.page==PG_PLAY && t.mapIndex==1 && t.mu.row==mapRow);
    t.menuActivate(RID_BACK);
    check("Solo setup returns to the mode list",t.mu.page==PG_MODES);

    reset(PG_MAIN); select(RID_MULTI); key(VK_RETURN);
    check("Multiplayer gateway does not open a host socket",t.mu.page==PG_NETWORK && !t.net.active() && t.netChoice==0);
    select(RID_JOIN); int joinRow=t.mu.row; key(VK_RETURN); key(VK_ESCAPE);
    check("Leaving Join restores gateway without starting a host",t.mu.page==PG_NETWORK && t.mu.row==joinRow && !t.net.active() && t.netChoice==0);

    reset(PG_MAIN);select(RID_CASTEL);key(VK_RETURN);
    check("Castel shortcut selects its authored map and exposes team selection",t.mu.page==PG_PLAY&&t.pvpSel==PVP_CASTEL&&t.mapIndex==woodenPalaceMapId()&&select(RID_TEAM));
    reset(PG_MULTI);t.netChoice=1;t.mu.modeReturn=PG_MULTI;t.mu.page=PG_MODES;
    select(500+PVP_CASTEL);key(VK_RETURN);
    check("Castel mode selection preserves multiplayer setup",t.mu.page==PG_MULTI&&t.netChoice==1&&t.netMode==1&&t.pvpSel==PVP_CASTEL);
    bool coopLocked=false;for(const auto& row:rows())if(row.id==RID_LANMODE)coopLocked=!row.enabled&&row.value=="PVP VS PLAYERS";
    t.menuAdjust(RID_LANMODE,1);
    check("Castel multiplayer disables the incompatible co-op selector",coopLocked&&t.netMode==1);
    t.netMode=0;t.menuAdjust(RID_LANMODE,-1);
    check("Castel rejects a stale co-op choice through direct menu input",t.netMode==1);
    t.netMode=0;const bool castelBound=isolatedHost(true);if(castelBound)t.menuSetRole(1);
    check("configuring an isolated Castel host repairs stale co-op configuration",castelBound&&t.net.isHost()&&!t.net.coop()&&t.netMode==1&&t.net.netMap()==woodenPalaceMapId());
    t.net.leave();

    reset(PG_MAIN);select(RID_TRAIN);key(VK_RETURN);
    check("Train shortcut selects team mode and its moving battlefield",t.mu.page==PG_PLAY&&t.pvpSel==PVP_TRAIN&&t.mapIndex==trainMapId()&&select(RID_TEAM)&&t.pvpBotCount==5);
    bool mapLocked=false;for(const auto& row:rows())if(row.id==RID_MAP)mapLocked=!row.enabled;
    check("Train map is fixed while ordinary practice can browse it",mapLocked);
    t.netMode=0;const bool trainBound=isolatedHost(true);if(trainBound)t.menuSetRole(1);
    check("configuring an isolated Train host repairs stale co-op settings",trainBound&&t.net.isHost()&&!t.net.coop()&&t.net.netMap()==trainMapId());t.net.leave();

    reset(PG_MAIN);select(RID_JUGGERNAUT);key(VK_RETURN);
    check("Juggernaut shortcut selects a compact compatible arena without a team selector",t.mu.page==PG_PLAY&&t.pvpSel==PVP_JUGGERNAUT&&t.mapIndex==menuJuggernautMap()&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->supports(PVP_JUGGERNAUT)&&!select(RID_TEAM)&&select(RID_BOTS));
    check("Juggernaut card explains scoring and unrestricted equipment",t.menuHelp(RID_JUGGERNAUT).find("+25")!=std::string::npos&&t.menuHelp(RID_JUGGERNAUT).find("every gadget")!=std::string::npos);
    t.mu.page=PG_MULTI;t.netMode=0;t.menuAdjust(RID_LANMODE,-1);
    bool relayLocked=false;for(const auto& row:rows())if(row.id==RID_LANMODE)relayLocked=!row.enabled;
    check("Juggernaut locks competitive LAN and hides team selection",relayLocked&&t.netMode==1&&!select(RID_TEAM));
    t.netMode=0;const bool relayBound=isolatedHost(true);if(relayBound)t.menuSetRole(1);
    check("Juggernaut host repairs stale co-op configuration",relayBound&&t.net.isHost()&&!t.net.coop()&&t.netMode==1);t.net.leave();

    reset(PG_MAIN);select(RID_ROCKET_RIOT);key(VK_RETURN);
    check("Rocket Riot shortcut selects its authored arena and fixed RPG-7",t.mu.page==PG_PLAY&&t.pvpSel==PVP_ROCKET_RIOT&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->riotAuthored&&!select(RID_TEAM));
    bool fixedRiotMap=false,fixedRiotGun=false;
    for(const auto& row:rows()){if(row.id==RID_MAP)fixedRiotMap=!row.enabled;if(row.id==RID_WEAPON)fixedRiotGun=!row.enabled&&row.value.find("RPG-7")!=std::string::npos;}
    const int riotMap=t.mapIndex;t.menuAdjust(RID_MAP,1);t.menuAdjust(RID_WEAPON,1);
    check("Rocket Riot protects map and loadout from stale selector input",fixedRiotMap&&fixedRiotGun&&t.mapIndex==riotMap);
    check("Rocket Riot help explains kill scoring and timed arena events",t.menuHelp(RID_ROCKET_RIOT).find("Most kills")!=std::string::npos&&t.menuHelp(RID_ROCKET_RIOT).find("arena events")!=std::string::npos&&t.menuHelp(RID_ROCKET_RIOT).find("sudden death")!=std::string::npos);
    t.mu.page=PG_MULTI;t.netMode=0;t.menuAdjust(RID_LANMODE,1);
    const bool riotBound=isolatedHost(true);if(riotBound)t.menuSetRole(1);
    check("Rocket Riot keeps LAN competitive without a team selector",riotBound&&t.net.isHost()&&!t.net.coop()&&t.netMode==1&&!select(RID_TEAM)&&t.net.netMap()==riotMap);t.net.leave();
    t.menuAdjust(RID_MODE,MODE_SURVIVAL-(int)t.gameMode);
    check("leaving Riot for survival rebuilds an ordinary map and removes Riot cover",t.gameMode==MODE_SURVIVAL&&t.mapIndex!=riotMap&&t.riotCover.items.empty());
    t.mu.page=PG_MAPS;
    check("survival map browser excludes the dedicated Riot arena",!select(RID_MAP0+riotMap));
    const int ordinaryMap=t.mapIndex;t.menuActivate(RID_MAP0+riotMap);
    check("stale map activation cannot place survival on the Riot arena",t.mapIndex==ordinaryMap);
    check("match settings cannot place survival on the Riot arena",!t.msChangeMap(riotMap)&&t.mapIndex==ordinaryMap);
    t.gameMode=MODE_PRACTICE;t.mu.page=PG_MAPS;
    const bool practiceRiot=select(RID_MAP0+riotMap);t.menuActivate(RID_MAP0+riotMap);
    check("practice can explore the complete Riot arena",practiceRiot&&t.mapIndex==riotMap);
    t.menuAdjust(RID_MODE,MODE_DEATHMATCH-(int)t.gameMode);
    check("returning from practice to Riot retains the selected authored arena",t.gameMode==MODE_DEATHMATCH&&t.pvpSel==PVP_ROCKET_RIOT&&t.mapIndex==riotMap&&t.riotCover.items.size()==16&&t.ramps.size()==4);
    t.menuActivate(RID_MAP0+ordinaryMap);
    check("stale direct map selection cannot override a fixed Riot arena",t.mapIndex==riotMap);
    t.pvpm.active=true;t.pvpm.mode=PVP_ROCKET_RIOT;t.pvpm.rules=pvpRulesForMap(riotMap);t.pvpm.over=false;
    check("rematch rejects unsupported modes before stopping the current Riot match",!t.pvpLaunchRematch(riotMap,PVP_TDM,{})&&t.pvpm.active&&t.pvpm.mode==PVP_ROCKET_RIOT);
    t.pvpm.timeLeft=0;t.pvpm.riotOvertime=true;t.matchApplied=matchset::Config();t.matchDraft=t.matchApplied;t.matchDraft.roundSeconds=120;
    t.msApplyDraft();
    check("irrelevant round-time override cannot revive the Riot clock during sudden death",t.pvpm.timeLeft==0&&t.pvpm.riotOvertime&&t.pvpm.rules->timeLimit[PVP_ROCKET_RIOT]==300);
    t.pvpm.active=false;t.matchApplied=t.matchDraft=matchset::Config();
    reset(PG_MODES);t.mu.modeReturn=PG_PLAY;t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_HUNT;t.pvpBotCount=0;
    t.menuActivate(500+PVP_ROCKET_RIOT);
    check("offline gallery entry supplies opponents after a human-only Hunt selection",t.pvpSel==PVP_ROCKET_RIOT&&t.mapIndex==riotMap&&t.pvpBotCount>=3&&t.mu.page==PG_PLAY);
    t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;t.mapIndex=riotMap-1;t.menuAdjust(RID_MAP,1);
    check("ordinary PvP arrow navigation skips the Riot-only arena",t.mapIndex!=riotMap);

    reset(PG_MULTI);t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;t.mapIndex=huntDefaultMap();t.buildLevel();t.netMode=0;
    const bool huntBound=isolatedHost(true);if(huntBound)t.menuSetRole(1);
    check("Hunt transition fixture binds an isolated previous co-op lobby",huntBound&&t.net.isHost()&&t.net.coop());
    const unsigned huntGeneration=t.net.generation;
    t.mu.modeReturn=PG_MULTI;t.menuActivate(500+PVP_HUNT);
    check("selecting Hunt repairs co-op configuration without resetting the session",t.pvpSel==PVP_HUNT&&t.net.isHost()&&!t.net.coop()&&t.netMode==1&&t.net.netMap()==huntDefaultMap()&&t.net.generation==huntGeneration);
    t.netMode=0;t.menuAdjust(RID_LANMODE,-1);
    check("Hunt refuses stale co-op settings through direct menu input",t.netMode==1&&!t.net.coop());t.net.leave();

    reset(PG_MULTI);t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;t.netMode=1;
    const bool setupBound=isolatedHost(false);if(setupBound)t.menuSetRole(1);
    const unsigned stableGeneration=t.net.generation;
    t.menuAdjust(RID_DIFF,1);t.menuAdjust(RID_MAP,1);
    check("Host setup edits preserve the isolated open network session",setupBound&&t.net.isHost()&&t.net.generation==stableGeneration&&!t.net.sessionStarted);
    check("Host rules can be edited before starting",t.msSettingsEditable());
    t.menuActivate(RID_MATCHSET);
    check("Lobby match rules open without deployment",t.msUi.open&&t.state==ST_MENU);
    t.matchModalClose();t.net.leave();
    reset(PG_MODES);t.mu.modeReturn=PG_PLAY;
    check("Direct competitive modes are visible before choosing a map",select(500+PVP_DOM)&&select(500+PVP_SND));
    t.menuActivate(500+PVP_DOM);
    check("Direct mode selection selects compatible authored map",t.gameMode==MODE_DEATHMATCH&&t.pvpSel==PVP_DOM&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->supports(PVP_DOM)&&t.state==ST_MENU);

    reset(PG_MULTI); t.netChoice=1; select(RID_LOBBYNAME); t.lobbyName="TEAM";
    key('S'); key(VK_SPACE); key('A'); key(VK_RETURN);
    check("Lobby name supports navigation letters and Enter only finishes editing",t.lobbyName=="TEAMS A" && !t.lobbyNameSel && t.state==ST_MENU);

    reset(PG_SETTINGS);
    bool tabs=true; std::set<int> ids;
    for(int tab=0;tab<MENU_TAB_COUNT;tab++) {
        t.mu.tab=tab;
        for(auto& r:rows())if(r.id!=RID_BACK)tabs=tabs && ids.insert(r.id).second && !t.menuHelp(r.id).empty();
    }
    for(int a=0;a<ACT_COUNT;a++)tabs=tabs && ids.count(RID_KEY0+a);
    check("Six settings sections expose each option once and retain all bindings",tabs);
    t.mu.tab=0; t.mu.row=0; key(VK_NEXT);
    check("Page Down scrolls bindings without switching sections",t.mu.tab==0 && t.mu.row>0 && t.mu.scroll>0);
    t.mu.wheel=-3; key(0);
    check("Mouse wheel advances the visible binding list",t.mu.scroll>=9 && t.mu.wheel==0);
    int selected=t.mu.row; key('E');
    check("Section changes reset scroll and focus",t.mu.tab==1 && t.mu.row==0 && t.mu.scroll==0);
    key('Q'); key('Q');
    check("Section navigation wraps across all six tabs",t.mu.tab==5);
    t.mu.tab=0; t.mu.row=0; t.mu.scroll=0;
    auto r=rows(); auto layout=menuLayout(2,1280,720,(int)r.size(),true,false,0);
    click(layout.px+layout.pw+10,layout.py+layout.capacity*layout.rh-1);
    check("Scrollbar reaches the final binding rows",t.mu.scroll==layout.body-layout.capacity);
    layout=menuLayout(2,1280,720,(int)r.size(),true,false,t.mu.scroll);
    auto first=layout.row(t.mu.scroll,(int)r.size()); int binding=r[t.mu.scroll].id;
    click(first.x+first.w*.7f,first.y+first.h*.5f);
    check("Scrolled mouse target activates the visible binding",t.mu.capturing && t.mu.capRow==binding);
    key(VK_ESCAPE);
    click(layout.back.x+10,layout.back.y+10);
    check("Pinned Back works after scrolling",t.mu.page==PG_MAIN);

    reset(PG_SETTINGS); t.mu.tab=1; r=rows(); layout=menuLayout(2,1280,720,(int)r.size(),true,false,0);
    click(layout.trackX0,layout.py+layout.rh*.5f);
    check("Slider click uses the rendered track",g_set.master==0 && t.mu.drag==0);
    g_setDirty=false; t.mu.drag=-1;
    g_set.quality=2; t.menuAdjust(RID_QUALITY,1);
    check("Graphics quality can select Ultra",g_set.quality==3); g_setDirty=false;

    bool bounds=true,reachable=true;
    const int sizes[][2]={{1280,720},{1920,1080},{1024,768},{800,600},{2560,1080}};
    for(auto& size:sizes)for(int page:{PG_MAIN,PG_MODES,PG_NETWORK,PG_PLAY,PG_MULTI,PG_MAPS,PG_SETTINGS}) {
        reset(page); t.netChoice=page==PG_MULTI?1:0;
        for(int tab=0;tab<(page==PG_SETTINGS?MENU_TAB_COUNT:1);tab++) {
            t.mu.tab=tab; r=rows(); int n=(int)r.size(); bool setup=page==PG_PLAY || page==PG_MULTI;
            int style=page==PG_SETTINGS?2:setup?1:(page==PG_MAPS||page==PG_MODES)?3:0;
            for(int i=0;i<n;i++) {
                auto l=menuLayout(style,(float)size[0],(float)size[1],n,r.back().id==RID_BACK,setup,0);
                l.first=menuVisibleScroll(l,i); auto box=l.row(i,n);
                bounds=bounds && box.x>=0 && box.y>=0 && box.x+box.w<=size[0]+.1f && box.y+box.h<=size[1]+.1f;
                reachable=reachable && box.contains(box.x+box.w*.5f,box.y+box.h*.5f);
                if(i<l.body)bounds=bounds && box.y+box.h<=l.bottom+.1f;
                if(setup)bounds=bounds && l.deploy.y>=l.bottom;
            }
        }
    }
    check("Every menu control fits at five supported aspect ratios and sizes",bounds);
    check("Every control becomes visible and mouse-reachable through focus scrolling",reachable);
    reset(PG_MAIN); t.state=ST_PAUSE; select(RID_SETTINGS); const int pauseSettingsRow=t.mu.row; key(VK_RETURN);
    const bool openedPauseSettings=t.mu.pausePage==1; key(VK_ESCAPE);
    check("Pause settings return to Settings without resuming",openedPauseSettings && t.state==ST_PAUSE && t.mu.pausePage==0 && t.mu.row==pauseSettingsRow && rows()[t.mu.row].id==RID_SETTINGS);
    select(RID_ARSENAL); const int pauseArmoryRow=t.mu.row; key(VK_RETURN);
    const bool openedPauseArmory=t.mu.pausePage==2; t.armoryBack();
    check("Pause Armory returns to its original action after optional checkpoint rows",openedPauseArmory && t.state==ST_PAUSE && t.mu.pausePage==0 && t.mu.row==pauseArmoryRow && rows()[t.mu.row].id==RID_ARSENAL);
    select(RID_TOMENU); const int leaveRow=t.mu.row; key(VK_RETURN);
    const bool cancelDefault=t.mu.confirm==RID_TOMENU && rows()[t.mu.row].id==RID_CONFIRM_NO; key(VK_ESCAPE);
    check("Leaving a match defaults to cancellation and restores focus",cancelDefault && t.state==ST_PAUSE && !t.mu.confirm && t.mu.row==leaveRow && rows()[t.mu.row].id==RID_TOMENU);
    t.lobby.close(); t.net.leave(); g_set=saved; g_setDirty=dirty;
    logLine("[menutest] %d passed, %d failed",pass,fail); return fail;
}
