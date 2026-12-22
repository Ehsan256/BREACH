#include "game.h"
#include "menu_layout.h"
#include "menu_navigation.h"
#include "mapdef.h"
#include "menu_internal.h"
#include "ui/ui_core.h"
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
        t.mu=MenuUi(); t.msUi=MatchUi(); t.mu.page=page; t.state=ST_MENU; t.clicked=false; t.screens.reset();
        t.net.leave(); t.netChoice=0; t.gameMode=MODE_SURVIVAL; t.mapIndex=0;
        std::memset(t.pressed,0,sizeof(t.pressed)); std::memset(t.keys,0,sizeof(t.keys)); g_setDirty=false;
    };
    auto rows=[&]() { std::vector<MenuRow> r; t.menuBuildRows(r); return r; };
    auto select=[&](int id) {
        auto r=rows();
        for(int i=0;i<(int)r.size();i++)if(r[i].id==id) { if(t.state==ST_PAUSE&&t.mu.pausePage==0)t.mu.row=i; else t.menuFocus(id); return true; }
        return false;
    };
    auto focused=[&]() { return t.screens&&t.screens->top()?t.screens->top()->state.focusAction:0; };
    auto asking=[&]() { return t.screens->top()->state.dialog.open; };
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

    reset(PG_MAIN); select(RID_ZOMBIE);
    t.menuSection(5); key(VK_ESCAPE);
    check("Settings returns to its originating home selection",t.mu.page==PG_MAIN && focused()==RID_ZOMBIE);
    t.menuSection(2); t.armoryBack();
    check("Loadouts returns to the selected home entry",t.mu.page==PG_MAIN && focused()==RID_ZOMBIE);
    t.menuSection(4); key(VK_ESCAPE);
    check("Profile returns to the selected home entry",t.mu.page==PG_MAIN && focused()==RID_ZOMBIE);
    key('E'); const bool onMultiplayer=t.mu.page==PG_NETWORK;
    reset(PG_MAIN); select(RID_PLAY); key('Q');
    check("Q / E move along the top navigation",onMultiplayer&&t.mu.page==PG_SETTINGS);
    key('Q'); const bool onProfile=t.mu.page==PG_PROFILE; key('Q');
    check("Profile and Operators are reachable from the top navigation",onProfile&&t.mu.page==PG_OPERATORS);
    reset(PG_OPERATORS); g_set.skin=0; select(RID_OPERATOR0+2); key(VK_RETURN);
    check("Operators screen equips the chosen operator",g_set.skin==2); g_set.skin=saved.skin;
    reset(PG_MAIN); select(RID_PLAY); key(VK_ESCAPE);
    const bool quitAsked=asking(); key(VK_ESCAPE);
    check("Escape on home asks before quitting and cancels safely",quitAsked&&!asking()&&t.running);
    {
        g_set.quickModes=1u<<PVP_TDM; g_set.quickMaps=0; int mode=-1,map=-1;
        const bool any=t.menuQuickPick(12345,mode,map);
        check("Quick Play picks a ticked mode on a suitable map",any&&mode==PVP_TDM&&menuMapAllowed(map,MODE_DEATHMATCH,mode));
        g_set.quickMaps=1ull<<map; int mode2=-1,map2=-1;
        check("Quick Play respects the ticked maps",t.menuQuickPick(7,mode2,map2)&&map2==map);
        g_set.quickMaps=0; g_set.quickModes=1u<<PVP_HUNT;
        check("Quick Play fills Hunt now that bots fill it (Phase 4)",menuQuickMode(PVP_HUNT)&&menuQuickMode(PVP_DEATH_RACE));
        // Evolution is bot-filled, so Quick Play offers it and fresh configs tick it by default.
        // Infection bot-fills now, so both fun modes are Quick Play eligible.
        check("Quick Play includes Evolution and Infection (bot-filled)",menuQuickMode(PVP_EVOLUTION)&&menuQuickMode(PVP_INFECTION));
        Settings fresh;
        check("Fresh configs tick Evolution for Quick Play",(fresh.quickModes>>PVP_EVOLUTION&1)!=0);
        check("Stop-bleeding: Quick Play pool is polished modes only, new modes excluded",
              fresh.quickModes==Settings::QUICK_MODES_DEFAULT &&
              (fresh.quickModes>>PVP_DOM&1)&&(fresh.quickModes>>PVP_INFECTION&1)&&(fresh.quickModes>>PVP_DEATH_RACE&1) &&
              !(fresh.quickModes>>PVP_SKYFALL&1)&&!(fresh.quickModes>>PVP_PROP&1)&&!(fresh.quickModes>>PVP_DERBY&1) &&
              !(fresh.quickModes>>PVP_LOOT&1)&&!(fresh.quickModes>>PVP_EVOLVE&1)&&!(fresh.quickModes>>PVP_BLACKBOX&1)&&
              !(fresh.quickModes>>PVP_CONVOY&1) &&
              !menuQuickMode(PVP_SKYFALL)&&!menuQuickMode(PVP_PROP)&&!menuQuickMode(PVP_DERBY)&&
              !menuQuickMode(PVP_LOOT)&&!menuQuickMode(PVP_EVOLVE)&&!menuQuickMode(PVP_BLACKBOX)&&!menuQuickMode(PVP_CONVOY));
        g_set.quickModes=1u<<PVP_EVOLUTION; mode=-1; map=-1;
        check("Quick Play picks Evolution on a suitable map",t.menuQuickPick(99,mode,map)&&mode==PVP_EVOLUTION&&menuMapAllowed(map,MODE_DEATHMATCH,mode));
        check("Infection card briefs objective, win condition and infected controls",
            t.menuHelp(500+PVP_INFECTION).find("Patient Zero")!=std::string::npos&&
            t.menuHelp(500+PVP_INFECTION).find("surviving the")!=std::string::npos&&
            t.menuHelp(500+PVP_INFECTION).find("tap fire to claw")!=std::string::npos);
        check("Evolution card briefs the ladder, katana win and stage keeping",
            t.menuHelp(500+PVP_EVOLUTION).find("final katana kill wins")!=std::string::npos&&
            t.menuHelp(500+PVP_EVOLUTION).find("Death keeps your stage")!=std::string::npos);
        check("Quick Play tick help reuses the Evolution briefing",
            t.menuHelp(RID_QMODE0+PVP_EVOLUTION).find("Ticked modes")!=std::string::npos&&
            t.menuHelp(RID_QMODE0+PVP_EVOLUTION).find("katana")!=std::string::npos);
        g_set.quickModes=saved.quickModes; g_set.quickMaps=saved.quickMaps; g_setDirty=false;
    }
    {
        reset(PG_MAIN); const bool offered=select(RID_TRAINING); key(VK_RETURN);
        const MapDef* course=mapDefByKey("tutorial");
        check("Training is on the home screen and deploys the tutorial course",offered&&course&&t.state==ST_PLAY&&t.gameMode==MODE_PRACTICE&&(int)t.mapIndex==course->id);
        t.state=ST_PAUSE; t.mu.confirm=0; t.menuActivate(RID_TOMENU); t.menuActivate(RID_CONFIRM_YES);
        check("Leaving training restores the previous mode and battlefield",t.state==ST_MENU&&t.gameMode==MODE_SURVIVAL&&(int)t.mapIndex==0);
    }
    reset(PG_MAIN); select(RID_PLAY); t.gameMode=MODE_SURVIVAL;
    select(RID_PLAY); key(VK_RETURN);
    check("Custom Match opens the mode browser without deploying",t.mu.page==PG_MODES && t.state==ST_MENU);
    select(RID_MODE0+MODE_PRACTICE); key(VK_RETURN);
    check("Mode selection opens its setup",t.mu.page==PG_PLAY && t.gameMode==MODE_PRACTICE && t.state==ST_MENU);
    select(RID_DIFF); auto diff=t.difficulty; key(VK_RETURN);
    check("Enter adjusts a selected setup choice without deploying",t.state==ST_MENU && t.difficulty!=diff);
    select(RID_MODE); key(VK_RETURN); key(VK_ESCAPE);
    check("Cancelling mode selection returns to setup",t.mu.page==PG_PLAY && focused()==RID_MODE);
    select(RID_MAP); key(VK_RETURN);
    check("Enter on Map opens the browser",t.mu.page==PG_MAPS);
    select(RID_MAP0+1); key(VK_RETURN);
    check("Map selection returns to the same setup control",t.mu.page==PG_PLAY && t.mapIndex==1 && focused()==RID_MAP);
    t.menuActivate(RID_BACK);
    check("Solo setup returns to the mode list",t.mu.page==PG_MODES);

    reset(PG_MAIN); t.menuSection(1);
    check("Multiplayer gateway does not open a host socket",t.mu.page==PG_NETWORK && !t.net.active() && t.netChoice==0);
    select(RID_JOIN); key(VK_RETURN); const bool browsing=t.mu.page==PG_LOBBY; key(VK_ESCAPE);
    check("Leaving Join restores gateway without starting a host",browsing && t.mu.page==PG_NETWORK && focused()==RID_JOIN && !t.net.active() && t.netChoice==0);

    auto pickMode=[&](int pvp) { reset(PG_MODES);t.mu.modeReturn=PG_PLAY;t.menuActivate(500+pvp); };
    // Removed modes (Phase 1): no cards, activation refused, Quick Play never offers them.
    reset(PG_MODES);t.mu.modeReturn=PG_PLAY;
    check("Removed S&D/Castel/Train cards are gone from the mode list",
          !select(500+PVP_SND)&&!select(500+PVP_CASTEL)&&!select(500+PVP_TRAIN)&&select(500+PVP_TDM)&&select(500+PVP_INFECTION));
    t.pvpSel=PVP_TDM;t.menuActivate(500+PVP_CASTEL);
    check("Activating a removed mode card is refused",t.mu.page==PG_MODES&&t.pvpSel==PVP_TDM);
    check("Quick Play never offers removed modes",
          !menuQuickMode(PVP_SND)&&!menuQuickMode(PVP_CASTEL)&&!menuQuickMode(PVP_TRAIN)&&menuQuickMode(PVP_TDM));
    reset(PG_QUICK);
    check("Quick Play page has no removed-mode ticks",
          !select(RID_QMODE0+PVP_SND)&&!select(RID_QMODE0+PVP_CASTEL)&&!select(RID_QMODE0+PVP_TRAIN)&&select(RID_QMODE0+PVP_TDM));
    // The Wooden Palace and Train maps remain selectable for surviving modes.
    reset(PG_MAPS);t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;
    check("Wooden Palace and Train maps stay available for Team Deathmatch",
          select(RID_MAP0+woodenPalaceMapId())&&select(RID_MAP0+trainMapId()));

    pickMode(PVP_JUGGERNAUT);
    check("Juggernaut card selects a compact compatible arena without a team selector",t.mu.page==PG_PLAY&&t.pvpSel==PVP_JUGGERNAUT&&t.mapIndex==menuJuggernautMap()&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->supports(PVP_JUGGERNAUT)&&!select(RID_TEAM)&&select(RID_BOTS));
    check("Juggernaut card explains scoring and unrestricted equipment",t.menuHelp(500+PVP_JUGGERNAUT).find("+25")!=std::string::npos&&t.menuHelp(500+PVP_JUGGERNAUT).find("every gadget")!=std::string::npos);
    t.mu.page=PG_MULTI;t.netMode=0;t.menuAdjust(RID_LANMODE,-1);
    bool relayLocked=false;for(const auto& row:rows())if(row.id==RID_LANMODE)relayLocked=!row.enabled;
    check("Juggernaut locks competitive LAN and hides team selection",relayLocked&&t.netMode==1&&!select(RID_TEAM));
    t.netMode=0;const bool relayBound=isolatedHost(true);if(relayBound)t.menuSetRole(1);
    check("Juggernaut host repairs stale co-op configuration",relayBound&&t.net.isHost()&&!t.net.coop()&&t.netMode==1);t.net.leave();

    pickMode(PVP_ROCKET_RIOT);
    check("Rocket Riot card selects its authored arena and fixed RPG-7",t.mu.page==PG_PLAY&&t.pvpSel==PVP_ROCKET_RIOT&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->riotAuthored&&!select(RID_TEAM));
    bool fixedRiotMap=false,fixedRiotGun=false;
    for(const auto& row:rows()){if(row.id==RID_MAP)fixedRiotMap=!row.enabled;if(row.id==RID_WEAPON)fixedRiotGun=!row.enabled&&row.value.find("RPG-7")!=std::string::npos;}
    const int riotMap=t.mapIndex;t.menuActivate(RID_MAP);t.menuAdjust(RID_WEAPON,1);
    check("Rocket Riot protects map and loadout from stale selector input",fixedRiotMap&&fixedRiotGun&&t.mapIndex==riotMap);
    check("Rocket Riot help explains kill scoring and timed arena events",t.menuHelp(500+PVP_ROCKET_RIOT).find("Most kills")!=std::string::npos&&t.menuHelp(500+PVP_ROCKET_RIOT).find("arena events")!=std::string::npos&&t.menuHelp(500+PVP_ROCKET_RIOT).find("sudden death")!=std::string::npos);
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
    t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;t.mu.page=PG_MAPS;
    check("ordinary PvP map browser excludes the Riot-only arena",!select(RID_MAP0+riotMap));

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
    t.menuAdjust(RID_DIFF,1);t.menuActivate(RID_MAP);
    for(int m=0;m<mapDefCount();m++)if(m!=(int)t.mapIndex&&menuMapAllowed(m,MODE_DEATHMATCH,PVP_TDM)){t.menuActivate(RID_MAP0+m);break;}
    check("Host setup edits preserve the isolated open network session",setupBound&&t.net.isHost()&&t.net.generation==stableGeneration&&!t.net.sessionStarted);
    check("Host rules can be edited before starting",t.msSettingsEditable());
    t.menuActivate(RID_MATCHSET);
    check("Lobby match rules open without deployment",t.msUi.open&&t.state==ST_MENU);
    t.matchModalClose();
    {
        auto hostReady=[&](){for(const auto& p:t.net.players())if(p.local)for(const auto& q:t.net.lobbyCtl.p)if(q.id==p.id)return q.ready;return false;};
        t.net.lobbySetReady(true); key(0);
        const bool readyBefore=hostReady();
        key(g_set.key[ACT_CHANGE_CLASS]);
        const bool opened=t.armoryVisible()&&t.net.isHost()&&t.armoryUi.returnPage==PG_MULTI;
        const MenuRect home=menuSectionRect(1280,720,0);
        click(home.x+home.w*.5f,home.y+home.h*.5f);
        const bool held=t.armoryVisible()&&t.net.isHost();
        t.mu.mx=t.mu.my=0;
        t.inputKey(VK_ESCAPE,true,false); key(0);
        check("Lobby Loadouts opens and returns to the same lobby",opened&&!t.armoryVisible()&&t.mu.page==PG_MULTI&&t.net.isHost()&&t.net.generation==stableGeneration&&!t.net.sessionStarted);
        check("The top bar cannot drop a live lobby from Loadouts",held);
        check("Opening Loadouts keeps the ready flag",readyBefore&&hostReady());
        t.menuFocus(RID_SCREEN0+18); key(VK_RETURN);
        check("The lobby's Loadouts button opens the editor",t.armoryVisible());
        t.armoryBack(); key(0);
    }
    key(VK_ESCAPE); const bool closeAsked=asking()&&t.net.isHost(); key(VK_ESCAPE);
    check("Back from a hosted lobby asks first and cancel keeps it open",closeAsked&&t.net.isHost()&&t.mu.page==PG_MULTI);
    key('E');
    check("Changing section from a hosted lobby asks first",asking()&&t.net.isHost()); key(VK_ESCAPE);
    key(VK_ESCAPE); key(VK_RIGHT); key(VK_RETURN);
    check("Confirming closes the lobby and goes back",!t.net.active()&&t.mu.page!=PG_MULTI);
    t.net.leave();
    reset(PG_MODES);t.mu.modeReturn=PG_PLAY;
    check("Direct competitive modes are visible before choosing a map",select(500+PVP_DOM)&&select(500+PVP_KC)&&!select(500+PVP_SND));
    t.menuActivate(500+PVP_DOM);
    check("Direct mode selection selects compatible authored map",t.gameMode==MODE_DEATHMATCH&&t.pvpSel==PVP_DOM&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->supports(PVP_DOM)&&t.state==ST_MENU);

    reset(PG_MULTI); t.netChoice=1; select(RID_LOBBYNAME); t.lobbyName="TEAM";
    key(VK_RETURN); key('S'); key(VK_SPACE); key('A'); key(VK_RETURN);
    check("Lobby name supports navigation letters and Enter only finishes editing",t.lobbyName=="TEAMS A" && !t.screens->top()->state.editing && t.state==ST_MENU);

    reset(PG_SETTINGS);
    bool tabs=true; std::set<int> ids;
    for(int tab=0;tab<MENU_TAB_COUNT;tab++) {
        t.mu.tab=tab;
        for(auto& r:rows())if(r.id!=RID_BACK)tabs=tabs && ids.insert(r.id).second && !t.menuHelp(r.id).empty();
    }
    for(int a=0;a<ACT_COUNT;a++)tabs=tabs && ids.count(RID_KEY0+a);
    check("Seven settings sections expose each option once and retain all bindings",tabs&&ids.count(RID_PADSENS)&&ids.count(RID_HUDPRESET));
    t.mu.tab=0; select(RID_SENS); key(VK_NEXT);
    check("Page Down moves down the bindings without switching sections",t.mu.tab==0 && t.mu.page==PG_SETTINGS && focused()!=RID_SENS);
    select(RID_SENS);
    {
        const auto& area=t.screens->top()->state.regions[0];
        const float before=area.offset; t.mu.mx=area.view.x+10; t.mu.my=area.view.y+10; t.mu.wheel=-3; key(0);
        check("Mouse wheel scrolls the binding list",t.screens->top()->state.regions[0].offset>before && t.mu.wheel==0);
        t.mu.mx=t.mu.my=0;
    }
    t.menuFocus(RID_SECTION0+1); key(VK_RETURN);
    check("Choosing a section shows its settings",t.mu.tab==1 && t.menuFocus(RID_MASTER));
    t.menuFocus(RID_SCREEN0+9); key(VK_RETURN); for(char c:std::string("COMPASS"))key(c); key(VK_RETURN);
    check("Search finds a setting from another section",t.menuFocus(RID_HUDCOMPASS) && t.mu.tab==1);
    key(VK_ESCAPE);
    check("Back clears the search before leaving",t.mu.page==PG_SETTINGS && !t.menuFocus(RID_HUDCOMPASS));
    {
        t.menuFocus(RID_MASTER);
        uikit::Frame frame; t.screens->top()->build(frame,1280,720);
        const int at=uikit::findControl(frame.controls,RID_MASTER,0);
        if(at>=0) { const auto& r=frame.controls[at].rect; click(r.x+r.w*.5f,r.y+r.h*.5f); }
        check("Slider click uses the rendered track",at>=0&&g_set.master==0);
        t.mu.mx=t.mu.my=0; g_set.master=saved.master; g_setDirty=false;
    }
    t.menuAdjust(RID_HUDPRESET,1); t.menuAdjust(RID_HUDPRESET,1);
    {
        const int preset=settingsHudPresetIndex();
        t.menuAdjust(RID_HUDCOMPASS,1);
        check("HUD presets set the element toggles and a manual change reads Custom",preset>=0&&settingsHudPresetIndex()!=preset);
        settingsApplyHudPreset(HUDPRESET_HARDCORE);
        check("Hardcore preset turns every HUD element off",!hudMinimapOn()&&!hudCompassOn()&&!hudKillFeedOn()&&!hudHitmarkersOn()&&!hudDamageNumbersOn());
        g_set=saved; g_setDirty=false;
    }
    g_set.quality=2; t.menuAdjust(RID_QUALITY,1);
    check("Graphics quality can select Ultra",g_set.quality==3); g_set=saved; g_setDirty=false;


    {
        // Mode help: every PvP card briefs objective/win and bots; Gauntlet
        // no longer falls through to the Extraction text.
        auto lower=[](std::string v){for(char& c:v)if(c>='A'&&c<='Z')c=char(c+32);return v;};
        bool helpOk=true;
        for(int mode=0;mode<PVP_COUNT;mode++){
            if(!pvpModeSelectable(mode))continue;   // removed modes keep stable ids but have no cards
            const std::string h=lower(t.menuHelp(500+mode));
            helpOk&=h.size()>150&&h.find("win")!=std::string::npos&&h.find("bot")!=std::string::npos;
        }
        check("every PvP mode help is rich and mentions winning and bots",helpOk);
        check("Gauntlet help is the boss rush, not Extraction",
            t.menuHelp(RID_MODE0+MODE_GAUNTLET).find("seven waves")!=std::string::npos&&
            t.menuHelp(RID_MODE0+MODE_GAUNTLET)!=t.menuHelp(RID_MODE0+MODE_EXTRACTION));
        check("Hunt and HVT help say Quick Play never picks them",
            t.menuHelp(500+PVP_HUNT).find("not in Quick Play")!=std::string::npos&&
            t.menuHelp(500+PVP_HVT).find("Quick Play never picks it")!=std::string::npos);
    }
    {
        // Shelf: favourites + recents on PG_MAIN, garbage pruned, activate
        // loads setup (not instant deploy), left/right stars.
        int tdmMap=-1;
        for(int m=0;m<mapDefCount();m++)if(!mapDef(m).hidden&&menuMapAllowed(m,MODE_DEATHMATCH,PVP_TDM)){tdmMap=m;break;}
        g_set.recentMatchCount=0;g_set.favoriteMatchCount=0;
        settingsRecordRecentMatch(1,PVP_TDM,mapDef(tdmMap).key);
        g_set.recentMatches[g_set.recentMatchCount++]={1,PVP_FFA,"no_such_map_key"};
        g_set.recentMatches[g_set.recentMatchCount++]={0,MODE_PRACTICE,mapDef(tdmMap).key};   // legacy mis-recorded shelf row
        settingsToggleFavoriteMatch(1,PVP_TDM,mapDef(tdmMap).key);
        reset(PG_MAIN);
        const auto shelfRows=rows();
        bool shelfShown=false, practiceShown=false;
        for(const auto& r:shelfRows) {
            if(r.id==RID_SHELF0)shelfShown=r.label.rfind("FAV ",0)==0&&r.value==mapDisplayName(tdmMap);
            if(r.label.find("PRACTICE")!=std::string::npos)practiceShown=true;
        }
        check("shelf shows the favourite with FAV label and map value, garbage and Practice pruned",
            shelfShown&&!practiceShown&&g_set.recentMatchCount==1);
        t.menuActivate(RID_SHELF0);
        check("shelf row loads match setup focused on DEPLOY without deploying",
            t.mu.page==PG_PLAY&&focused()==RID_DEPLOY&&t.state==ST_MENU&&
            t.gameMode==MODE_DEATHMATCH&&t.pvpSel==PVP_TDM&&(int)t.mapIndex==tdmMap);
        reset(PG_MAIN);
        t.menuAdjust(RID_SHELF0,1);
        check("left/right on a shelf row unstars it",!settingsIsFavoriteMatch(1,PVP_TDM,mapDef(tdmMap).key));
        t.mapIndex=(MapId)tdmMap;
        t.menuAdjust(500+PVP_TDM,1);
        check("left/right on a mode card stars it on the current map",
            settingsIsFavoriteMatch(1,PVP_TDM,mapDef(tdmMap).key));
        g_set.recentMatchCount=0;g_set.favoriteMatchCount=0;g_setDirty=false;
    }
    {
        // Rejoin rows + locked password prompt + Direct IP prefill.
        g_set.lastHostCount=0;
        settingsRecordRecentHost({"192.168.1.5",25900,"BOB","DEATH RACE","CIRCUIT",true});
        reset(PG_NETWORK);
        bool rowShown=false;
        for(const auto& r:rows())if(r.id==RID_REJOIN0)rowShown=r.label=="REJOIN BOB"&&r.value.find("LOCKED")!=std::string::npos;
        check("network page shows a REJOIN row for the last host",rowShown);
        t.menuActivate(RID_REJOIN0);
        check("locked rejoin opens the password prompt and prefills Direct IP",
            t.lobbyPwOpen&&t.lobbyPwIp=="192.168.1.5"&&t.lobbyAddr=="192.168.1.5");
        t.lobbyPwOpen=false;t.lobby.close();g_set.lastHostCount=0;g_setDirty=false;
    }
    {
        reset(PG_SETTINGS);t.mu.tab=0;
        bool vehicleRows=false;
        for(const auto& r:rows())
            if(r.id==RID_KEY0+ACT_VEHICLE_SWAP)vehicleRows=r.label.find("SWAP SEAT")!=std::string::npos;
        check("controls list includes the vehicle actions",vehicleRows);
    }

    bool bounds=true,reachable=true;
    const int sizes[][2]={{1280,720},{1920,1080},{1024,768},{800,600},{2560,1080}};
    for(auto& size:sizes)for(int page:{PG_MAIN,PG_QUICK,PG_MODES,PG_NETWORK,PG_PLAY,PG_MULTI,PG_MAPS,PG_LOBBY,PG_OPERATORS,PG_PROFILE,PG_SETTINGS}) {
        reset(page); t.netChoice=page==PG_MULTI?1:0; t.width=size[0]; t.height=size[1];
        for(int tab=0;tab<(page==PG_SETTINGS?MENU_TAB_COUNT:1);tab++) {
            t.mu.tab=tab; t.menuSync(false);
            uikit::Frame frame; t.screens->top()->build(frame,(float)size[0],(float)size[1]);
            reachable=reachable && !frame.controls.empty();
            for(const auto& c:frame.controls) {
                bounds=bounds && c.rect.x>=0 && c.rect.x+c.rect.w<=size[0]+.5f && c.rect.w>0 && c.rect.h>0;
                if(c.region<0)bounds=bounds && c.rect.y>=0 && c.rect.bottom()<=size[1]+.5f;
            }
        }
    }
    t.width=1280; t.height=720;
    check("Every screen control fits at five supported aspect ratios and sizes",bounds);
    check("Every screen offers controls",reachable);
    reset(PG_MAIN); t.state=ST_PAUSE; select(RID_SETTINGS); const int pauseSettingsRow=t.mu.row; key(VK_RETURN);
    const bool openedPauseSettings=t.mu.pausePage==1; key(VK_ESCAPE);
    check("Pause settings return to Settings without resuming",openedPauseSettings && t.state==ST_PAUSE && t.mu.pausePage==0 && t.mu.row==pauseSettingsRow && rows()[t.mu.row].id==RID_SETTINGS);
    select(RID_ARSENAL); const int pauseArmoryRow=t.mu.row; key(VK_RETURN);
    const bool openedPauseArmory=t.mu.pausePage==2; t.armoryBack();
    check("Pause Loadouts returns to its original action after optional checkpoint rows",openedPauseArmory && t.state==ST_PAUSE && t.mu.pausePage==0 && t.mu.row==pauseArmoryRow && rows()[t.mu.row].id==RID_ARSENAL);
    select(RID_TOMENU); const int leaveRow=t.mu.row; key(VK_RETURN);
    const bool cancelDefault=t.mu.confirm==RID_TOMENU && rows()[t.mu.row].id==RID_CONFIRM_NO; key(VK_ESCAPE);
    check("Leaving a match defaults to cancellation and restores focus",cancelDefault && t.state==ST_PAUSE && !t.mu.confirm && t.mu.row==leaveRow && rows()[t.mu.row].id==RID_TOMENU);
    t.lobby.close(); t.net.leave(); g_set=saved; g_setDirty=dirty;
    logLine("[menutest] %d passed, %d failed",pass,fail); return fail;
}
