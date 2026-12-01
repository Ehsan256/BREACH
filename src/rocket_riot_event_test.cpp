// Production event scheduling/validation, followed by actual localhost UDP
// clients. These tests do not substitute for separate-computer LAN playtesting.
#include "game.h"
#include "mapdef.h"
#include "rocket_riot_events.h"
#include "rocket_riot_game.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <set>
#include <string>

int runRocketRiotEventTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[riotevents] %s %s",ok?"PASS":"FAIL",name.c_str());};
    RiotEventState s;
    rocketRiotEventsBegin(s,71,12345);
    rocketRiotEventsTick(s,180,true);
    check("an empty or single-player lobby cannot consume the event countdown",s.enabled&&s.waiting&&s.clock==0&&s.serial==0&&s.phase()==0&&s.nextAt==12);
    rocketRiotEventsTick(s,11.99f,false);
    check("the opening grace period has no active arena effect",s.serial==0&&s.phase()==0);
    rocketRiotEventsTick(s,.01f,false);
    check("first event begins with a three-second warning",s.serial==1&&s.phase()==1&&s.warningAt==12&&s.beginsAt==15&&s.endsAt==33&&s.nextAt==39);
    rocketRiotEventsTick(s,2.99f,false);
    check("warning cannot activate an effect early",s.phase()==1);
    rocketRiotEventsTick(s,.01f,false);
    check("effect activates at the warning boundary",s.phase()==2);
    const auto pausedAt=s.clock;
    rocketRiotEventsTick(s,25,true);
    check("losing the second participant pauses both time and active effects",s.clock==pausedAt&&s.phase()==0&&s.waiting);
    rocketRiotEventsTick(s,0,false);
    check("a returning participant resumes the same remaining event",s.clock==pausedAt&&s.phase()==2&&s.serial==1);
    rocketRiotEventsTick(s,s.endsAt-s.clock,false);
    check("effects expire exactly after eighteen active seconds",s.phase()==0&&s.clock==33&&s.serial==1);
    rocketRiotEventsTick(s,5.99f,false);
    check("the six-second recovery gap is free of arena effects",s.phase()==0&&s.serial==1);
    // Land on the exact float boundary; 33 + 5.99f + .01f rounds below 39.
    rocketRiotEventsTick(s,s.nextAt-s.clock,false);
    check("the next event starts with its own warning after the full gap",s.serial==2&&s.phase()==1&&s.clock==39);
    const auto stable=rocketRiotEventsEncode(s);
    rocketRiotEventsTick(s,-1,false);rocketRiotEventsTick(s,std::numeric_limits<float>::quiet_NaN(),false);rocketRiotEventsTick(s,std::numeric_limits<float>::infinity(),false);
    check("invalid simulation deltas cannot change the schedule",rocketRiotEventsEncode(s)==stable);

    RiotEventState a,b,other;rocketRiotEventsBegin(a,9,4531);rocketRiotEventsBegin(b,9,4531);rocketRiotEventsBegin(other,9,99017);
    bool fair=true,deterministic=true,different=false;
    for(int bag=0;bag<2;bag++) {
        std::set<int> kinds;
        for(int i=0;i<10;i++) {
            rocketRiotEventsTick(a,a.nextAt-a.clock,false);rocketRiotEventsTick(b,b.nextAt-b.clock,false);rocketRiotEventsTick(other,other.nextAt-other.clock,false);
            kinds.insert(a.kind);deterministic&=a.kind==b.kind&&a.serial==b.serial&&a.beginsAt==b.beginsAt;different|=a.kind!=other.kind;
            fair&=a.phase()==1&&a.beginsAt-a.warningAt==3&&a.endsAt-a.beginsAt==18&&a.nextAt-a.endsAt==6;
        }
        fair&=kinds.size()==10&&*kinds.begin()==RIOT_EVENT_BLACKOUT&&*kinds.rbegin()==RIOT_EVENT_INSTANT_RELOAD;
    }
    check("each shuffle bag includes all ten events exactly once",fair);
    check("shared seed yields a deterministic schedule while different seeds vary",deterministic&&different);
    rocketRiotEventsBegin(s,71,12345);
    while(s.kind!=RIOT_EVENT_ROCKET_RAIN)rocketRiotEventsTick(s,s.nextAt-s.clock,false);
    rocketRiotEventsTick(s,s.beginsAt-s.clock+.5f,false);
    s.rain={{1,{3,.07f,-8},s.beginsAt+1.75f,false},{2,{-5,3.57f,9},s.beginsAt+.2f,true}};
    const auto good=rocketRiotEventsEncode(s);RiotEventState peer;
    check("late snapshot carries exact phase and bounded rocket-rain warnings",rocketRiotEventsDecode(good,71,peer)&&peer.serial==s.serial&&peer.kind==s.kind&&peer.phase()==2&&peer.rain.size()==2&&peer.rain[1].launched&&length2(peer.rain[0].target-s.rain[0].target)<.00001f);
    check("duplicate delivery is idempotent and cannot duplicate rain warnings",rocketRiotEventsDecode(good,71,peer)&&peer.rain.size()==2&&peer.rain[0].id==1&&peer.rain[1].id==2);
    const auto preserved=rocketRiotEventsEncode(peer);
    auto reject=[&](const std::string& name,const std::string& wire,int epoch=71){check(name,!rocketRiotEventsDecode(wire,epoch,peer)&&rocketRiotEventsEncode(peer)==preserved);};
    reject("previous match epoch is rejected without altering live state",good,72);
    auto version=good;version.replace(0,std::string("REVT 71 1 ").size(),"REVT 71 2 ");reject("unknown event protocol is rejected",version);
    reject("trailing event payload is rejected",good+" EXTRA");
    reject("truncated event payload is rejected",good.substr(0,good.size()-3));
    reject("oversized event payload is rejected",good+std::string(950,' '));
    reject("non-finite clocks are rejected","REVT 71 1 12345 1 1 0 nan 12 15 33 39 0");
    reject("non-finite rain target is rejected","REVT 71 1 12345 1 8 0 16 12 15 33 39 1 1 nan 0 0 17 0");
    auto bad=s;bad.serial--;reject("older event serial cannot replace a newer event",rocketRiotEventsEncode(bad));
    bad=s;bad.clock-=.05f;reject("an older authoritative clock cannot rewind a received event",rocketRiotEventsEncode(bad));
    bad=s;bad.seed++;reject("same-match seed changes are rejected",rocketRiotEventsEncode(bad));
    bad=s;bad.kind=RIOT_EVENT_BLACKOUT;bad.rain.clear();reject("same serial cannot mutate into another event",rocketRiotEventsEncode(bad));
    bad=s;bad.beginsAt+=1;reject("invalid warning duration is rejected",rocketRiotEventsEncode(bad));
    bad=s;bad.rain.push_back(bad.rain.front());reject("duplicate rocket-rain identities are rejected",rocketRiotEventsEncode(bad));
    bad=s;bad.rain[0].launchAt=bad.beginsAt-1;reject("rain cannot launch before its active event",rocketRiotEventsEncode(bad));
    bad=s;bad.rain[0].target={100000,0,0};reject("unbounded rain target positions are rejected",rocketRiotEventsEncode(bad));
    bad=s;bad.rain[0].target.x+=1;reject("same-clock rain packet cannot move a committed warning",rocketRiotEventsEncode(bad));
    bad=s;bad.rain[0].launchAt+=.1f;reject("same-clock rain packet cannot retime a committed warning",rocketRiotEventsEncode(bad));
    bad=s;bad.rain[1].launched=false;reject("reordered heartbeat cannot unlaunch a known rocket",rocketRiotEventsEncode(bad));
    {
        RiotEventState progressed=peer;auto newer=s;newer.clock+=1;newer.rain[0].launched=true;newer.rain.erase(newer.rain.begin()+1);
        check("new authoritative snapshots can launch pending warnings and remove expired markers",rocketRiotEventsDecode(rocketRiotEventsEncode(newer),71,progressed)&&progressed.rain.size()==1&&progressed.rain[0].launched);
    }
    bad=s;bad.kind=RIOT_EVENT_BLACKOUT;RiotEventState fresh;
    check("non-rain events reject embedded rocket warnings",!rocketRiotEventsDecode(rocketRiotEventsEncode(bad),71,fresh));
    peer.clock=s.clock+1;rocketRiotEventsDecode(good,71,peer);
    check("delayed duplicate heartbeat cannot rewind client prediction",peer.clock==s.clock+1&&peer.receivedClock==s.clock);
    bad=s;bad.waiting=true;check("authoritative pause corrects bounded client prediction",rocketRiotEventsDecode(rocketRiotEventsEncode(bad),71,peer)&&peer.waiting&&peer.clock==s.clock&&peer.phase()==0);
    rocketRiotEventsBegin(peer,72,77);
    check("rematch clears rain serial and countdown before accepting its own epoch",peer.serial==0&&peer.rain.empty()&&peer.clock==0&&peer.receivedClock<0&&!rocketRiotEventsDecode(good,72,peer));
    rocketRiotEventsBegin(peer,0,0);rocketRiotEventsTick(peer,500,false);
    check("uninitialized epochs never schedule events",!peer.enabled&&peer.serial==0&&peer.clock==0);

    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readonly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto game=std::make_unique<Game>();auto& g=*game;
    auto cleanup=[&](){g.pvpStop();prog::g_prof=profile;g_set=settings;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;};
    const auto* map=mapDefByKey("rocket_riot");
    if(!map){check("Blast Foundry fixture exists",false);cleanup();return failed;}
    g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;g.demo=false;g.clearGameplayInput();
    check("production match starts with event scheduler",g.pvpStart(PVP_ROCKET_RIOT));
    for(int i=0;i<20;i++)g.pvpUpdate(.1f);
    check("production single-player waiting state pauses event and round clocks",g.pvpm.riotWaiting&&g.riotEvents.waiting&&g.riotEvents.clock==0&&g.pvpm.timeLeft==300);
    g.pvpm.addPlayer(989,1,"EVENT FIXTURE");g.pvpm.spawnNow(989,[](const Vec3&,const Vec3&){return false;});g.pvpUpdate(.1f);
    check("a second spawned participant enables the real event scheduler",!g.pvpm.riotWaiting&&!g.riotEvents.waiting&&g.riotEvents.clock>.09f);
    g.pvpm.find(989)->connected=false;const float clock=g.riotEvents.clock;g.pvpUpdate(.1f);
    check("disconnect immediately pauses the production scheduler",g.pvpm.riotWaiting&&g.riotEvents.clock==clock&&g.riotEvents.phase()==0);
    auto activate=[&](int kind){auto& e=g.riotEvents;e.enabled=true;e.waiting=false;e.epoch=g.pvpm.epoch;e.kind=kind;e.serial=1;e.clock=16;e.warningAt=12;e.beginsAt=15;e.endsAt=33;e.nextAt=39;};
    bool isolated=true;
    for(int mode=0;mode<PVP_COUNT;mode++)if(!pvpRocketArenaMode(mode)) {
        g.pvpm.mode=mode;
        for(int kind=RIOT_EVENT_BLACKOUT;kind<RIOT_EVENT_COUNT;kind++){activate(kind);isolated&=!g.rocketRiotEventActive(kind);}
        activate(RIOT_EVENT_BLACKOUT);isolated&=g.rocketRiotBlackoutBlend()==0;
        activate(RIOT_EVENT_DOUBLE_EXPLOSIONS);isolated&=g.rocketRiotBlastRadius()==RIOT_BLAST_RADIUS;
        activate(RIOT_EVENT_INSTANT_RELOAD);isolated&=g.rocketRiotReloadTime()==RIOT_RELOAD_TIME&&g.rocketRiotFireInterval()==RIOT_RELOAD_TIME;
    }
    check("stale events cannot affect any other PvP mode",isolated);
    g.pvpm.mode=PVP_ROCKET_RIOT;activate(RIOT_EVENT_BLACKOUT);g.pvpm.active=false;
    check("solo campaign and inactive matches cannot inherit a blackout",!g.rocketRiotEventActive(RIOT_EVENT_BLACKOUT)&&g.rocketRiotBlackoutBlend()==0);
    g.pvpm.active=true;g.pvpm.over=true;g.rocketRiotEventsUpdate(.1f);
    check("match completion clears all active event effects",!g.riotEvents.enabled&&g.riotEvents.rain.empty()&&!g.rocketRiotEventActive(RIOT_EVENT_BLACKOUT));
    cleanup();logLine("[riotevents] %d passed %d failed",passed,failed);return failed;
}

int runRocketRiotEventNetTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const std::string& name,bool ok){(ok?passed:failed)++;logLine("[rioteventnet] %s %s",ok?"PASS":"FAIL",name.c_str());};
    const auto profile=prog::g_prof;const auto settings=g_set;const bool dirty=prog::g_profDirty,readonly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;prog::g_prof.activeClass=-1;prog::g_prof.inventory.active=-1;
    auto host=std::make_unique<Game>(),client=std::make_unique<Game>(),late=std::make_unique<Game>();auto& h=*host;auto& c=*client;auto& l=*late;
    bool joinedClient=false,joinedLate=false;
    auto cleanup=[&](){for(auto* g:{&h,&c,&l}){g->pvpStop();g->net.leave();}prog::g_prof=profile;g_set=settings;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;};
    const auto* map=mapDefByKey("rocket_riot");if(!map){check("Blast Foundry fixture exists",false);cleanup();return failed;}
    for(auto* g:{&h,&c,&l}){g->mapIndex=map->id;g->gameMode=MODE_PRACTICE;g->buildLevel();g->resetGame();g->hostilesEnabled=false;g->pvpBotCount=0;g->demo=false;g->state=ST_PLAY;g->clearGameplayInput();}
    constexpr int port=25996;
    if(!h.net.host(port,false,map->id,"EVENT HOST")){check("localhost UDP host binds",false);cleanup();return failed;}
    h.net.configureSession(map->id,false,0,MODE_DEATHMATCH,PVP_ROCKET_RIOT,1,0,false,h.matchApplied);
    auto step=[&](float dt){h.frameTime=dt;h.update(dt);if(joinedClient){c.frameTime=dt;c.update(dt);}if(joinedLate){l.frameTime=dt;l.update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD until=GetTickCount()+ms;do{step(.005f);}while((int)(until-GetTickCount())>0);};
    check("authority starts the real Riot match",h.pvpStart(PVP_ROCKET_RIOT));drain(300);
    check("one-person native lobby keeps the event clock paused",h.riotEvents.clock==0&&h.riotEvents.waiting&&h.pvpm.timeLeft==300);
    c.net.beginJoin(port,"127.0.0.1","EVENT CLIENT");joinedClient=true;drain(1400);
    const bool ready=c.net.status()==NET_READY&&c.rocketRiotOn()&&c.pvpm.epoch==h.pvpm.epoch&&c.pvpAppliedLife>0;
    check("real UDP challenger joins and adopts the match epoch",ready);
    if(!ready){cleanup();return failed;}
    check("both peers resume the same event countdown",!h.riotEvents.waiting&&!c.riotEvents.waiting&&c.riotEvents.epoch==h.pvpm.epoch&&std::fabs(c.riotEvents.clock-h.riotEvents.clock)<.15f);
    auto publish=[&](){h.riotEvents.sendAt=0;h.net.sendPvp(rocketRiotEventsEncode(h.riotEvents),true);drain(180);};
    auto force=[&](int kind){auto& e=h.riotEvents;e.enabled=true;e.waiting=false;e.serial++;e.kind=kind;e.clock+=5;e.warningAt=e.clock;e.beginsAt=e.clock+3;e.endsAt=e.clock+21;e.nextAt=e.clock+27;e.rain.clear();e.nextRainAt=e.endsAt;publish();};
    bool allEvents=true;
    for(int kind=RIOT_EVENT_BLACKOUT;kind<RIOT_EVENT_COUNT;kind++) {
        force(kind);
        const bool warning=h.riotEvents.phase()==1&&c.riotEvents.phase()==1&&c.riotEvents.kind==kind&&c.riotEvents.serial==h.riotEvents.serial&&std::fabs(c.riotEvents.beginsAt-h.riotEvents.beginsAt)<.002f&&std::fabs(c.riotEvents.clock-h.riotEvents.clock)<.15f;
        check(std::string(rocketRiotEventName(kind))+" warning reaches the real client",warning);
        h.riotEvents.clock=h.riotEvents.beginsAt+.1f;publish();
        const bool active=h.rocketRiotEventActive(kind)&&c.rocketRiotEventActive(kind)&&std::fabs(c.riotEvents.clock-h.riotEvents.clock)<.15f;
        check(std::string(rocketRiotEventName(kind))+" activates on host and client",active);
        allEvents&=warning&&active;
        h.riotEvents.clock=h.riotEvents.endsAt+.05f;publish();
        check(std::string(rocketRiotEventName(kind))+" expires on both peers",h.riotEvents.phase()==0&&c.riotEvents.phase()==0&&!h.rocketRiotEventActive(kind)&&!c.rocketRiotEventActive(kind));
    }
    check("all ten event kinds completed authenticated warning and active phases",allEvents);
    force(RIOT_EVENT_LOW_GRAVITY);h.riotEvents.clock=h.riotEvents.beginsAt+.1f;publish();
    const float previousClock=c.riotEvents.clock;auto older=h.riotEvents;older.clock=older.warningAt;
    h.net.sendPvp(rocketRiotEventsEncode(older),true);drain(180);
    check("out-of-order native heartbeat cannot rewind the active event into warning",c.riotEvents.phase()==2&&c.riotEvents.clock>=previousClock&&c.rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY));
    c.riotEvents.syncAge=3;
    check("a client stops trusting event effects after heartbeat loss",!c.rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY));
    publish();check("fresh authenticated heartbeat restores the current event",c.rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)&&c.riotEvents.syncAge<.5f);
    auto spoof=h.riotEvents;spoof.serial+=100;spoof.kind=RIOT_EVENT_BLACKOUT;
    const int authoritativeSerial=h.riotEvents.serial;c.net.sendModeInput(rocketRiotEventsEncode(spoof));drain(200);
    check("a client cannot forge an authoritative event through native transport",h.riotEvents.serial==authoritativeSerial&&h.riotEvents.kind==RIOT_EVENT_LOW_GRAVITY&&c.riotEvents.kind==RIOT_EVENT_LOW_GRAVITY);
    l.net.beginJoin(port,"127.0.0.1","EVENT LATE");joinedLate=true;drain(1400);
    check("late join receives active event timing without restarting it",l.net.status()==NET_READY&&l.rocketRiotOn()&&l.rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)&&l.riotEvents.serial==h.riotEvents.serial&&std::fabs(l.riotEvents.endsAt-h.riotEvents.endsAt)<.002f&&std::fabs(l.riotEvents.clock-h.riotEvents.clock)<.15f);
    const auto stale=rocketRiotEventsEncode(h.riotEvents);const int oldEpoch=h.pvpm.epoch;
    h.pvpStop();check("host can start a clean rematch",h.pvpStart(PVP_ROCKET_RIOT));drain(1400);
    h.net.sendPvp(stale,true);drain(180);
    check("rematch rejects previous-epoch events on both UDP clients",h.pvpm.epoch>oldEpoch&&c.pvpm.epoch==h.pvpm.epoch&&l.pvpm.epoch==h.pvpm.epoch&&c.riotEvents.epoch==h.pvpm.epoch&&l.riotEvents.epoch==h.pvpm.epoch&&h.riotEvents.serial==0&&c.riotEvents.serial==0&&l.riotEvents.serial==0);
    force(RIOT_EVENT_BLACKOUT);h.riotEvents.clock=h.riotEvents.beginsAt+1;publish();
    h.pvpm.over=true;h.rocketRiotEventsUpdate(0);drain(300);
    check("round completion removes active effects on every connected peer",h.rocketRiotBlackoutBlend()==0&&c.rocketRiotBlackoutBlend()==0&&l.rocketRiotBlackoutBlend()==0&&!h.riotEvents.enabled&&!c.riotEvents.enabled&&!l.riotEvents.enabled);
    cleanup();logLine("[rioteventnet] %d passed %d failed",passed,failed);return failed;
}
