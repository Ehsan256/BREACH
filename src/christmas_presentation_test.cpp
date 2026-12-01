#include "christmas_presentation.h"
#include <algorithm>
extern void logLine(const char*,...);

int runChristmasPresentationTests(){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[christmaspresentation] %s %s",ok?"PASS":"FAIL",name);};
    ChristmasState s;s.reset(4);s.start({1,2,3});s.phase=CHRISTMAS_ACTIVE;s.paused=false;s.prepLeft=0;
    auto* santa=s.find(s.santaId);auto* cookie=s.find(s.santaId==1?2:1);
    check("living Santa and cookie bodies remain visible",christmasActorVisible(s,santa)&&christmasActorVisible(s,cookie));
    santa->status=CHRISTMAS_ELIMINATED;
    check("killed Santa has neither a standing body nor a shadow",!christmasActorVisible(s,santa));
    santa->status=CHRISTMAS_ALIVE;santa->connected=false;
    check("disconnected Santa cannot leave a target-looking ghost",!christmasActorVisible(s,santa));
    santa->connected=true;cookie->status=CHRISTMAS_RESPAWNING;
    check("respawning cookie has no stale body",!christmasActorVisible(s,cookie));
    cookie->status=CHRISTMAS_ESCAPED;
    check("escaped cookie is represented by its splash instead of an invulnerable body",!christmasActorVisible(s,cookie));
    cookie->status=CHRISTMAS_ALIVE;
    check("live Hunt cookie can animate an accepted snow throw",christmasSnowPoseAllowed(s,cookie));
    s.stage=CHRISTMAS_SIEGE;
    check("Siege suppresses a snow animation left over from Hunt",!christmasSnowPoseAllowed(s,cookie));
    check("Siege shows the rifle despite a stale launcher snapshot",christmasVisibleSantaWeapon(s,5)==0);
    s.stage=CHRISTMAS_KINGDOM;
    check("Kingdom shows the pistol despite a stale rifle snapshot",christmasVisibleSantaWeapon(s,0)==1);
    s.phase=CHRISTMAS_INTERMISSION;
    check("frozen result cannot keep throwing snow",!christmasSnowPoseAllowed(s,cookie));
    s.phase=CHRISTMAS_ACTIVE;s.stage=CHRISTMAS_HUNT;
    ChristmasPresentationEvents events;cookie->arrivalSerial=3;cookie->status=CHRISTMAS_ESCAPED;events.observe(s);
    check("late join seeds historical arrivals and escapes silently",events.arrivals.empty()&&events.escapes.empty());
    cookie->status=CHRISTMAS_ALIVE;events.observe(s);++cookie->arrivalSerial;events.observe(s);
    check("one actual arrival queues its individual player once",events.arrivals==std::vector<int>{cookie->id});
    events.observe(s);
    check("duplicate snapshots cannot repeat arrival speech",events.arrivals.empty());
    cookie->status=CHRISTMAS_ESCAPED;events.observe(s);
    check("one actual escape emits one splash event",events.escapes==std::vector<int>{cookie->id});
    events.observe(s);
    check("duplicate escape snapshots cannot repeat splash audio",events.escapes.empty());
    cookie->status=CHRISTMAS_ALIVE;events.observe(s);
    ++cookie->admission;cookie->arrivalSerial=0;cookie->status=CHRISTMAS_ESCAPED;events.observe(s);
    check("reused identity seeds a new admission without replaying an old splash",events.escapes.empty()&&events.arrivals.empty());
    cookie->status=CHRISTMAS_ALIVE;events.observe(s);++cookie->arrivalSerial;events.observe(s);
    check("new admission arrivals are not suppressed by retired counters",events.arrivals==std::vector<int>{cookie->id});
    events.admission[999999]=1;events.arrivalSerial[999999]=5;events.status[999999]=CHRISTMAS_ESCAPED;events.observe(s);
    check("retired presentation records cannot accumulate across joins",!events.admission.count(999999)&&!events.arrivalSerial.count(999999)&&!events.status.count(999999));
    ++s.turn;events.observe(s);
    check("new round discards previous result events",events.escapes.empty()&&events.arrivals.empty());
    ++s.epoch;events.observe(s);
    check("new match cannot replay the previous match history",events.escapes.empty()&&events.arrivals.empty());
    s.phase=CHRISTMAS_WAITING;s.started=false;
    check("waiting lobby has no stale airborne Santa",!christmasActorVisible(s,santa));
    logLine("[christmaspresentation] %d pass, %d fail",passed,failed);return failed;
}
