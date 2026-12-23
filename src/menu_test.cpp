#include "game.h"
#include "guide.h"
#include "match_settings.h"
#include <fstream>
#include "match_stats.h"
#include <array>
#include "menu_layout.h"
#include "menu_navigation.h"
#include "mapdef.h"
#include "menu_internal.h"
#include "mode_catalog.h"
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
        for(int mode=0;mode<PVP_COUNT;mode++)if(!pvpModeRetired(mode)) {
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
        check("Infection withholds Cookie Land, Wooden Palace and The Train",!select(RID_MAP0+cookieLandMapId())&&!select(RID_MAP0+25)&&!select(RID_MAP0+26));
        t.pvpSel=PVP_CHRISTMAS;
        check("Christmas still offers its campaign map, not the arena",select(RID_MAP0+christmasMapId())&&!select(RID_MAP0+cookieLandMapId()));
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
        g_set.quickMaps=0; g_set.quickModes=(1u<<PVP_INFECTION)|PVP_RETIRED_MASK;
        check("Quick Play never fills a human-only or withdrawn mode",!t.menuQuickPick(1,mode,map));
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
    select(RID_MODE0+MODE_ZOMBIE); key(VK_RETURN);
    check("Mode selection opens its setup",t.mu.page==PG_PLAY && t.gameMode==MODE_ZOMBIE && t.state==ST_MENU);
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
    pickMode(PVP_CASTEL);
    check("Castel card selects its authored map and exposes team selection",t.mu.page==PG_PLAY&&t.pvpSel==PVP_CASTEL&&t.mapIndex==woodenPalaceMapId()&&select(RID_TEAM));
    reset(PG_MULTI);t.netChoice=1;t.mu.modeReturn=PG_MULTI;t.mu.page=PG_MODES;
    select(500+PVP_CASTEL);key(VK_RETURN);
    check("Castel mode selection preserves multiplayer setup",t.mu.page==PG_MULTI&&t.netChoice==1&&t.netMode==1&&t.pvpSel==PVP_CASTEL);
    bool coopLocked=true;for(const auto& row:rows())if(row.id==RID_LANMODE)coopLocked=false;
    t.menuAdjust(RID_LANMODE,1);
    check("a competitive mode never offers the co-op selector",coopLocked&&t.netMode==1);
    t.netMode=0;t.menuAdjust(RID_LANMODE,-1);
    check("Castel rejects a stale co-op choice through direct menu input",t.netMode==1);
    t.netMode=0;const bool castelBound=isolatedHost(true);if(castelBound)t.menuSetRole(1);
    check("configuring an isolated Castel host repairs stale co-op configuration",castelBound&&t.net.isHost()&&!t.net.coop()&&t.netMode==1&&t.net.netMap()==woodenPalaceMapId());
    t.net.leave();

    pickMode(PVP_TRAIN);
    check("Train card selects team mode and its moving battlefield",t.mu.page==PG_PLAY&&t.pvpSel==PVP_TRAIN&&t.mapIndex==trainMapId()&&select(RID_TEAM));
    bool mapLocked=false;for(const auto& row:rows())if(row.id==RID_MAP)mapLocked=!row.enabled;
    check("Train map is fixed while ordinary practice can browse it",mapLocked);
    t.netMode=0;const bool trainBound=isolatedHost(true);if(trainBound)t.menuSetRole(1);
    check("configuring an isolated Train host repairs stale co-op settings",trainBound&&t.net.isHost()&&!t.net.coop()&&t.net.netMap()==trainMapId());t.net.leave();

    {
        reset(PG_MODES);t.mu.modeReturn=PG_PLAY;t.gameMode=MODE_SURVIVAL;t.pvpSel=PVP_TDM;
        bool listed=select(RID_MODE0+MODE_PRACTICE);for(int mode=0;mode<PVP_COUNT;++mode)if(pvpModeRetired(mode)){listed|=select(500+mode);t.menuActivate(500+mode);}
        t.menuActivate(RID_MODE0+MODE_PRACTICE);
        check("Practice and every withdrawn mode are neither listed nor selectable",!listed&&t.gameMode==MODE_SURVIVAL&&t.pvpSel==PVP_TDM&&t.mu.page==PG_MODES);
        bool offered=false;for(int map=0;map<mapDefCount();++map)for(int mode=0;mode<PVP_COUNT;++mode)if(pvpModeRetired(mode)){const auto* r=pvpRulesForMap(map);offered|=menuMapAllowed(map,MODE_DEATHMATCH,mode)||(r&&r->supports(mode));}
        check("no map offers a withdrawn mode",!offered);
        bool cycled=true;for(int dir:{1,-1})for(int i=0;i<MODE_COUNT*2;++i){t.menuAdjust(RID_MODE,dir);cycled&=t.gameMode!=MODE_PRACTICE;}
        check("cycling modes skips the internal practice state",cycled);
        t.gameMode=MODE_PRACTICE;t.pvpSel=PVP_TDM;t.state=ST_MENU;rows();
        check("the menu never stays on practice after a match",t.gameMode==MODE_DEATHMATCH);
        reset(PG_MODES);
    }
    {   // what is picked is what is set up: every mode, on every map it supports, whatever was selected before
        bool exact=true,kept=true,fits=true,clean=true;std::string wrong;
        std::vector<std::pair<int,int>> all;
        for(int mode=0;mode<PVP_COUNT;++mode)if(!pvpModeRetired(mode))all.push_back({MODE_DEATHMATCH,mode});
        for(int mode:{MODE_SURVIVAL,MODE_ZOMBIE,MODE_EXTRACTION})all.push_back({mode,-1});
        for(const auto& to:all)for(int before=0;before<mapDefCount();++before) {     // the rule, from every map
            const int map=modeMapFor(before,to.first,to.second);
            exact&=menuMapAllowed(map,to.first,to.second);kept&=!menuMapAllowed(before,to.first,to.second)||map==before;
        }
        t.mute=true;
        for(const auto& to:all) {                                                     // the menu itself, one mode after another
            const int before=t.mapIndex;
            t.menuSelectMode(to.first,to.second);
            const bool ok=t.gameMode==to.first&&(to.second<0||t.pvpSel==to.second)&&(int)t.mapIndex==modeMapFor(before,to.first,to.second);
            if(!ok)wrong=modeName(to.first,to.second);
            exact&=ok;fits&=to.first!=MODE_DEATHMATCH||t.netMode==1;
        }
        for(int page:{PG_PLAY,PG_MULTI})for(const auto& to:all) {
            reset(page);t.gameMode=(GameMode)to.first;if(to.second>=0)t.pvpSel=to.second;t.mapIndex=(MapId)modeMapFor(0,to.first,to.second);
            std::set<int> ids;const ModeUse use=modeUse(to.first,to.second);
            for(const auto& row:rows()){clean&=ids.insert(row.id).second;}
            clean&=ids.count(RID_MODE)&&ids.count(RID_MAP)&&ids.count(RID_DEPLOY)&&ids.count(RID_BACK);
            clean&=(ids.count(RID_SKIN)>0)==use.character&&(ids.count(RID_INFECTION_CLASS)>0)==use.infectedForm&&ids.count(RID_MATCHSET);
            clean&=(ids.count(RID_LANMODE)>0)==(page==PG_MULTI&&to.first==MODE_SURVIVAL)&&(to.first!=MODE_DEATHMATCH||!ids.count(RID_HOSTILES));
        }
        check(("picking a mode always sets up that mode on a map it supports "+wrong).c_str(),exact&&fits);
        check("picking a mode keeps the current map whenever it can",kept);
        check("setup shows each choice once and only what the mode uses",clean);
        g_set.quickModes=1u<<PVP_CASTEL;g_set.quickMaps=0;reset(PG_QUICK);
        int listed=0;for(const auto& row:rows())if(row.id>=RID_QMAP0&&row.id<RID_QMAP0+64)++listed;
        check("Quick Play lists only maps the ticked modes can use",listed==(int)modeMaps(MODE_DEATHMATCH,PVP_CASTEL).size());
        g_set.quickModes=saved.quickModes;g_set.quickMaps=saved.quickMaps;g_setDirty=false;
        t.netMode=0;t.pvpBotCount=0;t.mapIndex=0;t.buildLevel();
    }
    pickMode(PVP_ROCKET_RIOT);
    check("Rocket Riot card selects its authored arena and fixed RPG-7",t.mu.page==PG_PLAY&&t.pvpSel==PVP_ROCKET_RIOT&&pvpRulesForMap(t.mapIndex)&&pvpRulesForMap(t.mapIndex)->riotAuthored&&!select(RID_TEAM));
    bool fixedRiotMap=false,fixedRiotGun=false;
    for(const auto& row:rows()){if(row.id==RID_MAP)fixedRiotMap=!row.enabled;if(row.id==RID_WEAPON)fixedRiotGun=!row.enabled&&row.value.find("RPG-7")!=std::string::npos;}
    const int riotMap=t.mapIndex;t.menuActivate(RID_MAP);t.menuAdjust(RID_WEAPON,1);
    check("Rocket Riot protects map and loadout from stale selector input",fixedRiotMap&&fixedRiotGun&&t.mapIndex==riotMap);
    check("Rocket Riot help explains kill scoring and timed arena events",t.menuHelp(500+PVP_ROCKET_RIOT).find("most kills")!=std::string::npos&&t.menuHelp(500+PVP_ROCKET_RIOT).find("events such as")!=std::string::npos&&t.menuHelp(500+PVP_ROCKET_RIOT).find("Wooden cover")!=std::string::npos);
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
    t.menuAdjust(RID_MODE,MODE_DEATHMATCH-(int)t.gameMode);
    check("returning from survival to Riot retains the selected authored arena",t.gameMode==MODE_DEATHMATCH&&t.pvpSel==PVP_ROCKET_RIOT&&t.mapIndex==riotMap&&t.riotCover.items.size()==16&&t.ramps.size()==4);
    t.menuActivate(RID_MAP0+ordinaryMap);
    check("stale direct map selection cannot override a fixed Riot arena",t.mapIndex==riotMap);
    t.pvpm.active=true;t.pvpm.mode=PVP_ROCKET_RIOT;t.pvpm.rules=pvpRulesForMap(riotMap);t.pvpm.over=false;
    check("rematch rejects unsupported modes before stopping the current Riot match",!t.pvpLaunchRematch(riotMap,PVP_TDM,{})&&t.pvpm.active&&t.pvpm.mode==PVP_ROCKET_RIOT);
    t.pvpm.timeLeft=0;t.pvpm.riotOvertime=true;t.matchApplied=matchset::Config();t.matchDraft=t.matchApplied;t.matchDraft.roundSeconds=120;
    t.msApplyDraft();
    check("irrelevant round-time override cannot revive the Riot clock during sudden death",t.pvpm.timeLeft==0&&t.pvpm.riotOvertime&&t.pvpm.rules->timeLimit[PVP_ROCKET_RIOT]==300);
    t.pvpm.active=false;t.matchApplied=t.matchDraft=matchset::Config();
    reset(PG_MODES);t.mu.modeReturn=PG_PLAY;t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_INFECTION;t.pvpBotCount=0;
    t.menuActivate(500+PVP_ROCKET_RIOT);
    check("offline gallery entry supplies opponents after a human-only selection",t.pvpSel==PVP_ROCKET_RIOT&&t.mapIndex==riotMap&&t.pvpBotCount>=3&&t.mu.page==PG_PLAY);
    t.gameMode=MODE_DEATHMATCH;t.pvpSel=PVP_TDM;t.mu.page=PG_MAPS;
    check("ordinary PvP map browser excludes the Riot-only arena",!select(RID_MAP0+riotMap));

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
    check("Direct competitive modes are visible before choosing a map",select(500+PVP_DOM)&&select(500+PVP_SND));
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
    check("Eight settings sections expose each option once and retain all bindings",tabs&&ids.count(RID_PADSENS)&&ids.count(RID_HUDPRESET));
    t.mu.tab=TAB_CONTROLS; select(RID_KEY0); key(VK_NEXT);
    check("Page Down moves down the bindings without switching sections",t.mu.tab==0 && t.mu.page==PG_SETTINGS && focused()!=RID_KEY0);
    select(RID_KEY0);
    {
        const auto& area=t.screens->top()->state.regions[0];
        const float before=area.offset; t.mu.mx=area.view.x+10; t.mu.my=area.view.y+10; t.mu.wheel=-3; key(0);
        check("Mouse wheel scrolls the binding list",t.screens->top()->state.regions[0].offset>before && t.mu.wheel==0);
        t.mu.mx=t.mu.my=0;
    }
    t.menuFocus(RID_SECTION0+TAB_AUDIO); key(VK_RETURN);
    check("Choosing a section shows its settings",t.mu.tab==TAB_AUDIO && t.menuFocus(RID_MASTER));
    t.menuFocus(RID_SCREEN0+9); key(VK_RETURN); for(char c:std::string("COMPASS"))key(c); key(VK_RETURN);
    check("Search finds a setting from another section",t.menuFocus(RID_HUDCOMPASS) && t.mu.tab==TAB_AUDIO);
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
    // ---- the winner: the same standings give the same answer however the match ends
    {
        static PvpRules open=[]{PvpRules r;for(int i=0;i<PVP_COUNT;i++){r.scoreLimit[i]=1000;r.timeLimit[i]=60;}return r;}();
        auto match=[&](int mode,std::vector<std::array<int,4>> rows,int blue,int red) {   // score, kills, deaths, team
            PvpMatch m;m.mode=mode;m.active=true;m.rules=&open;m.teamScore[0]=blue;m.teamScore[1]=red;m.timeLeft=30;
            int id=0;for(const auto& r:rows){PvpPlayer p;p.id=id++;p.name="P"+std::to_string(id);p.score=r[0];p.kills=r[1];p.deaths=r[2];p.team=r[3];m.pl.push_back(p);}
            return m;
        };
        PvpMatch ffa=match(PVP_FFA,{{10,10,5,0},{10,10,3,1},{4,4,9,0}},0,0);ffa.forceEnd();
        check("Ending a free-for-all early breaks a tie like the clock does",ffa.over&&ffa.winnerPlayer==1);
        PvpMatch riot=match(PVP_ROCKET_RIOT,{{10,10,5,0},{10,10,3,1}},0,0);riot.forceEnd();
        check("Rocket Riot leaders level on kills are a draw",riot.over&&riot.winnerPlayer==-1);
        PvpMatch even=match(PVP_TDM,{{5,5,5,0},{5,5,5,1}},7,7);even.forceEnd();
        PvpMatch lead=match(PVP_DOM,{{5,5,5,0},{5,5,5,1}},7,9);lead.forceEnd();
        check("Team matches go to the higher score and level scores are a draw",even.winnerTeam==-1&&lead.winnerTeam==1);
        check("Results name why the match ended",lead.summary().reason=="ENDED BY THE HOST");
        bool columns=true;
        for(int m=0;m<PVP_COUNT;m++){const auto list=matchColumns(m);std::set<int> once;for(const auto& c:list)columns=columns&&once.insert(c.stat).second&&c.label&&*c.label;columns=columns&&!list.empty();}
        PvpRow blank;
        check("Every mode has its own result columns and unmeasured accuracy is a dash",columns&&matchStat(blank,STAT_ACCURACY)=="-");
        check("Placings read naturally",placeText(1)=="1ST"&&placeText(2)=="2ND"&&placeText(3)=="3RD"&&placeText(11)=="11TH"&&placeText(12)=="12TH");
    }
    {
        extern int skyfallMapId(),snowInfectionMapId(),cookieLandMapId(),christmasMapId(),knockoutMapId(),rocketRiotMapId(),poolMapId();
        const std::pair<int,const char*> named[]={{skyfallMapId(),"skyfall"},{snowInfectionMapId(),"frostlight_infected"},{cookieLandMapId(),"cookie_land"},{christmasMapId(),"christmas_valley"},
            {knockoutMapId(),"knockout_stadium"},{rocketRiotMapId(),"rocket_riot"},{poolMapId(),"pool_day"}};
        bool ids=true,art=true;
        for(const auto& n:named)ids=ids&&n.first>=0&&n.first<mapDefCount()&&std::string(mapDef(n.first).key)==n.second;
        auto onDisk=[](const std::string& name){const std::string file="assets/ui/"+name+".jpg";return bool(std::ifstream(file,std::ios::binary))||bool(std::ifstream("../"+file,std::ios::binary));};
        bool mapWords=true,modeWords=true,modeArt=true;
        for(int m=0;m<mapDefCount();m++)if(!mapDef(m).hidden){
            art=art&&onDisk("maps/"+std::to_string(m));
            const MapGuide& text=mapGuide(m);
            mapWords=mapWords&&*text.look&&*text.places&&*text.tip&&*text.range&&!mapFacts(m).empty();
        }
        for(int row=0;row<MODE_COUNT+PVP_COUNT;row++){
            const int game=row<MODE_COUNT?row:(int)MODE_DEATHMATCH,pvp=std::max(0,row-MODE_COUNT);
            if(row==MODE_DEATHMATCH||(row>=MODE_COUNT&&pvpModeRetired(pvp)))continue;
            const ModeGuide text=modeGuide(game,pvp);
            modeWords=modeWords&&!text.goal.empty()&&!text.play.empty()&&!text.tip.empty();
            modeArt=modeArt&&*modeArtKey(game,pvp)&&onDisk(std::string("modes/")+modeArtKey(game,pvp));
            if(row>=MODE_COUNT)modeWords=modeWords&&!matchLimits(pvp,modeMapFor(0,game,pvp),matchset::Config()).empty();
        }
        check("Every selectable map explains itself: the place, where to go, a tip and its size",mapWords);
        check("Every mode explains its goal, how it plays, a tip and its limits",modeWords);
        check("Every mode has its own picture",modeArt);
        matchset::Config longer;longer.roundSeconds=900;
        check("Limits follow the round time the host set",matchLimits(PVP_TDM,modeMapFor(0,MODE_DEATHMATCH,PVP_TDM),longer).find("15 MINUTES")!=std::string::npos&&matchLimits(PVP_CASTEL,modeMapFor(0,MODE_DEATHMATCH,PVP_CASTEL),longer).find("15 MINUTES")==std::string::npos);
        check("Christmas can be filled with bots",modeUse(MODE_DEATHMATCH,PVP_CHRISTMAS).bots);
        check("Every named arena resolves to itself",ids);
        check("Every selectable map has a picture",art);
    }
    // ---- choosing a mode starts that mode on a map it supports, from any other mode
    {
        t.net.leave();t.netChoice=0;t.state=ST_MENU;t.msUi.open=false;t.pvpBotCount=2;
        std::string wrong;
        for(int mode=0;mode<PVP_COUNT;mode++) {
            if(pvpModeRetired(mode)||mode==PVP_INFECTION||modeUse(MODE_DEATHMATCH,mode).needsPlayers)continue;
            const int map=modeMapFor((int)t.mapIndex,MODE_DEATHMATCH,mode);
            const bool started=t.msChangeMatch(mode,0,map);
            if(!started||!t.pvpOn()||t.pvpm.mode!=mode||(int)t.mapIndex!=map||t.pvpSel!=mode)wrong+=std::string(wrong.empty()?"":", ")+PVP_MODE_NAMES[mode];
        }
        if(!wrong.empty())logLine("[menutest] did not start as chosen: %s",wrong.c_str());
        check("Every mode chosen in Match Settings is the mode that runs, on the chosen map",wrong.empty());
        // Infection against bots hosts its own local session.
        const int outbreak=modeMapFor((int)t.mapIndex,MODE_DEATHMATCH,PVP_INFECTION);
        const bool infected=t.msChangeMatch(PVP_INFECTION,0,outbreak);
        check("Infection chosen offline starts Infection with bots",infected&&t.infectionOn()&&(int)t.mapIndex==outbreak&&t.msBotCount()>0);
        t.pvpStop();t.net.leave();t.netChoice=0;t.state=ST_PLAY;
        const int home=modeMapFor((int)t.mapIndex,MODE_SURVIVAL,0);
        check("Match Settings can go from a versus mode to Survival",t.msChangeMatch(-1,MODE_SURVIVAL,home)&&!t.pvpOn()&&t.gameMode==MODE_SURVIVAL&&(int)t.mapIndex==home);
        t.state=ST_MENU;
    }
    t.lobby.close(); t.net.leave(); g_set=saved; g_setDirty=dirty;
    logLine("[menutest] %d passed, %d failed",pass,fail); return fail;
}
