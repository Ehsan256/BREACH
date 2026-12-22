#include "game.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

int runHuntTests(Game&){
    int failures=0;auto check=[&](const char* name,bool ok){logLine("[hunt-test] %s %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    const HuntMap* map=huntMapFor(huntDefaultMap());std::string error;check("default authored Hunt map exists and validates",map&&huntMapValid(*map,error));if(!map)return failures;
    HuntRules rules;check("approved ten-minute phase schedule",rules.total()==600&&rules.preparation==60&&rules.active==300&&rules.escalation==180&&rules.extraction==60);
    check("default rules validate",huntValidateRules(rules,error));auto invalid=rules;invalid.hunterHealth=std::numeric_limits<float>::infinity();check("nonfinite configuration rejected",!huntValidateRules(invalid,error));invalid=rules;invalid.extractionHold=100;check("extraction cannot require longer than its phase",!huntValidateRules(invalid,error));
    HuntRotation rotation;std::vector<int> roster={1,2,3,4,5,6,7,8};std::set<int> hunters;int previous=-1;bool repeat=false;
    for(int round=0;round<24;round++){int chosen=rotation.choose(roster);if(round%8==0)hunters.clear();repeat|=chosen==previous;hunters.insert(chosen);previous=chosen;if(round%8==7)check("all eight players receive one Hunter turn per cycle",hunters.size()==8);}
    check("Hunter never repeats on consecutive rounds",!repeat);
    auto make=[&](){HuntState h;HuntRotation deterministic;deterministic.random=111;h.reset(77,rules);h.start(roster,deterministic,*map);return h;};
    auto h=make();check("exactly one Hunter and seven active Survivors",h.hunterId>0&&h.players.size()==8&&std::count_if(h.players.begin(),h.players.end(),[&](const HuntPlayer& p){return !h.hunter(p.id)&&h.live(p.id);})==7);
    HuntState waiting;waiting.reset(1,rules);check("one participant waits instead of starting unwinnable round",!waiting.start({1},rotation,*map)&&!waiting.started);
    h.tick(59.9f,{});check("Hunter remains in preparation until sixty seconds",h.phase==HUNT_PREPARATION);h.tick(.2f,{});check("active Hunt follows preparation",h.phase==HUNT_ACTIVE);h.tick(300,{});check("escalation starts after five minutes hunting",h.phase==HUNT_ESCALATION);h.tick(180,{});check("last minute opens extraction",h.phase==HUNT_EXTRACTION);
    h=make();check("every new match grants exactly six area scans",h.scanCharges==6&&h.scanUntil==0&&h.scanContacts.empty());h.scanCharges=0;h.tick(359,{});h.tick(1,{});check("escalation cannot replenish the Hunter scanner",h.phase==HUNT_ESCALATION&&h.scanCharges==0);h.tick(180,{});check("extraction does not replenish spent scan charges",h.phase==HUNT_EXTRACTION&&h.scanCharges==0);
    h=make();int survivor=-1,ally=-1;for(auto& p:h.players)if(!h.hunter(p.id)){if(survivor<0)survivor=p.id;else if(ally<0)ally=p.id;}h.tick(61,{});auto* s=h.find(survivor);auto* a=h.find(ally);s->pos={0,0,0};a->pos={1,0,0};
    s->prop=s->lastProp=huntPropKinds(map->id).front();s->propReady=h.clock+.8f;s->propChangedAt=h.clock;s->propYaw=1;h.scanContacts.push_back({survivor,HUNT_NOISE_SCAN+1,{12,0,12},h.clock+6,12});h.scanCharges=1;
    check("first lethal hit downs a Survivor",h.fatal(survivor)&&s->status==HUNT_DOWNED&&s->revivesUsed==0);
    check("downing removes disguise and its scan contact without refunding a scan",s->prop==-1&&s->lastProp==-1&&s->propReady==0&&s->propYaw==0&&h.scanContacts.empty()&&h.scanCharges==1);
    s->bleed=2;for(int n=0;n<60;n++){a->holdTarget=survivor;a->holdLease=.35f;h.tick(.1f,[](const Vec3&,const Vec3&){return true;});}
    check("any Survivor can complete one rescue; active rescue pauses bleed",s->status==HUNT_ALIVE&&s->revivesUsed==1&&a->revives==1);
    check("revival returns a human without a scan charge refill",s->prop==-1&&s->lastProp==-1&&s->propReady==0&&h.scanCharges==1);
    check("second lethal hit permanently eliminates revived Survivor",!h.fatal(survivor)&&s->status==HUNT_ELIMINATED);
    h=make();s=h.find(survivor);a=h.find(ally);h.tick(61,{});s->pos={};a->pos={1,0,0};h.fatal(survivor);a->holdTarget=survivor;a->holdLease=.35f;h.tick(.1f,[](const Vec3&,const Vec3&){return false;});check("revive cannot progress through a wall",s->reviveProgress==0&&s->bleed<rules.bleedSeconds);
    h=make();h.tick(61,{});h.fatal(survivor);h.fatal(survivor);check("Hunter can finish a downed Survivor",h.find(survivor)->status==HUNT_ELIMINATED);
    h=make();h.tick(61,{});h.fatal(survivor);h.tick(31,{});check("unassisted bleed permanently eliminates",h.find(survivor)->status==HUNT_ELIMINATED);
    h=make();h.tick(61,{});for(auto& p:h.players)if(!h.hunter(p.id)){h.fatal(p.id);h.fatal(p.id);}h.fatal(h.hunterId);h.tick(0,{});check("Hunter death takes precedence over simultaneous Survivor wipe",h.winner==0&&h.outcome==HUNT_HUNTER_DEAD);
    h=make();h.tick(61,{});for(auto& p:h.players)if(!h.hunter(p.id)){h.fatal(p.id);h.fatal(p.id);}h.tick(.1f,{});check("permanent Survivor wipe grants Hunter victory",h.winner==1&&h.outcome==HUNT_ALL_ELIMINATED);
    h=make();h.tick(540,{});s=h.find(survivor);s->pos=h.extractionPoint+Vec3(0,5,0);h.tick(9,[](const Vec3&,const Vec3&){return true;});check("wrong-floor extraction does not progress",s->extractProgress==0&&!h.outcome);s->pos=h.extractionPoint;h.tick(8,[](const Vec3&,const Vec3&){return false;});check("extraction cannot complete through cover",s->extractProgress==0&&!h.outcome);h.tick(8,[](const Vec3&,const Vec3&){return true;});check("one eligible Survivor extraction wins for the team",h.winner==0&&h.outcome==HUNT_EXTRACTED);
    h=make();h.tick(592,{});h.find(survivor)->pos=h.extractionPoint;h.tick(8,[](const Vec3&,const Vec3&){return true;});check("valid dwell reaching exact deadline beats timeout",h.outcome==HUNT_EXTRACTED);
    h=make();h.tick(593,{});h.find(survivor)->pos=h.extractionPoint;h.tick(20,[](const Vec3&,const Vec3&){return true;});check("post-deadline dwell receives no extra time",h.outcome==HUNT_TIMEOUT);
    h=make();h.disconnect(h.hunterId);check("Hunter disconnect forfeits to Survivors",h.outcome==HUNT_HUNTER_LEFT&&h.winner==0);int outcome=h.outcome;h.finish(1,HUNT_TIMEOUT);check("match end is atomic and idempotent",h.outcome==outcome);
    h=make();for(auto& p:h.players)if(!h.hunter(p.id))h.disconnect(p.id);h.tick(.1f,{});check("all Survivors disconnected ends round predictably",h.outcome==HUNT_SURVIVORS_LEFT);
    h=make();h.admit(19,true);check("a full eight-player round cannot admit a ninth active participant",h.find(19)&&!h.find(19)->admitted&&h.find(19)->status==HUNT_SPECTATOR);
    HuntState joining;joining.reset(91,rules);joining.start({1,2},rotation,*map);
    const int originalHunter=joining.hunterId,originalExtraction=joining.extractionIndex;
    joining.tick(10,{});joining.admit(3,true);
    check("third player joins preparation as a living escaper without replacing the Hunter",
          joining.live(3)&&!joining.hunter(3)&&joining.hunterId==originalHunter&&joining.phase==HUNT_PREPARATION&&joining.clock==10&&joining.find(3)->abilityCharges==rules.scoutCharges);
    joining.tick(51,{});joining.admit(4,true);
    check("fourth player joins the active hunt with the same round clock and extraction",
          joining.live(4)&&!joining.hunter(4)&&joining.hunterId==originalHunter&&joining.clock==61&&joining.extractionIndex==originalExtraction&&joining.phase==HUNT_ACTIVE);
    joining.find(4)->abilityCharges=1;joining.find(4)->revivesUsed=1;joining.admit(4,true);
    check("repeated admission does not replenish equipment or erase used revives",
          joining.find(4)->abilityCharges==1&&joining.find(4)->revivesUsed==1&&joining.players.size()==4);
    joining.fatal(4);joining.admit(4,true);
    check("an eliminated escaper cannot rejoin the same participant identity to resurrect",
          joining.find(4)->status==HUNT_ELIMINATED&&joining.find(4)->revivesUsed==1);
    joining.tick(480,{});joining.admit(5,true);
    check("new escaper may join extraction without restarting its timer",
          joining.live(5)&&!joining.hunter(5)&&joining.phase==HUNT_EXTRACTION&&joining.clock==541&&joining.hunterId==originalHunter);
    joining.finish(1,HUNT_TIMEOUT);joining.admit(6,true);
    check("joining a completed round cannot reopen gameplay or replace the result",
          joining.find(6)&&!joining.find(6)->admitted&&joining.find(6)->status==HUNT_SPECTATOR&&joining.phase==HUNT_FINISHED&&joining.outcome==HUNT_TIMEOUT);
    h=make();h.tick(61,{});for(int kind=HUNT_NOISE_SHOT;kind<=HUNT_NOISE_RECON;kind++)h.evidenceAt(survivor,kind,{3,0,7});check("gunfire sprinting and devices cannot create extra Hunter map contacts",h.evidence.empty()&&h.scanContacts.empty());
    h.scanCharges=2;h.scanUntil=h.clock+6;h.scanContacts.push_back({survivor,HUNT_NOISE_SCAN+1,{12,0,12},h.scanUntil,12});h.tick(5.9f,{});check("area snapshots remain for their six-second window",h.scanContacts.size()==1&&h.scanUntil>h.clock);h.tick(.2f,{});check("area snapshots expire without refunding their charge",h.scanContacts.empty()&&h.scanUntil==0&&h.scanCharges==2);
    h.reset(78,rules);check("rematch clears disguise and snapshot history and grants exactly six fresh scans",h.players.empty()&&h.scanContacts.empty()&&h.contacts.empty()&&h.scanCharges==6&&h.scanUntil==0);
    bool propsValid=true;for(int mapId:{4,11,22,24}){
        const auto kinds=huntPropKinds(mapId);std::set<int> unique(kinds.begin(),kinds.end());std::set<std::string> names;
        propsValid&=kinds.size()>=24&&unique.size()==kinds.size();
        for(int kind:kinds){const auto box=huntPropBounds(kind,{},0);names.insert(huntPropName(kind));
            const float rx=std::max(std::fabs(box.mn.x),std::fabs(box.mx.x)),rz=std::max(std::fabs(box.mn.z),std::fabs(box.mx.z));
            propsValid&=huntPropValid(mapId,kind)&&box.mx.y>.15f&&box.mx.y<=1.8f&&box.mn.y>=-.02f&&box.mn.y<=.025f&&rx*rx+rz*rz<=.53f*.53f+.001f;
        }
        propsValid&=names.size()==kinds.size();
    }check("all four Hunt maps offer24 distinct named grounded props within the player collision capsule",propsValid&&huntPropKinds(0).empty()&&!huntPropValid(0,HD_SUPPLY));
    bool kits=true;for(int c=0;c<HUNT_CLASS_COUNT;c++){auto k=huntKit(false,c);kits&=k.primary>=0&&k.primary<WEAPON_COUNT&&k.secondary==W_DEAGLE&&k.primaryReserve>0&&k.primaryMag==WEAPONS[k.primary].magSize;}auto k=huntKit(true,0);check("all six class kits and Hunter kit use existing finite weapon definitions",kits&&k.primary==W_BASTION&&k.primaryMag==90&&k.primaryReserve==192);
    logLine("[hunt-test] RESULT failures=%d",failures);return failures;
}
