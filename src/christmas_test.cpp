#include "christmas.h"
#include "christmas_guidance.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

void logLine(const char*,...);
int runChristmasTests(Game&){
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[christmas] %s %s",ok?"PASS":"FAIL",name);};
    auto advance=[](ChristmasState& s,float seconds,const ChristmasLOS& los=ChristmasLOS()){
        while(seconds>0){const float dt=std::min(.025f,seconds);s.tick(dt,los);seconds-=dt;}
    };
    auto make=[&](std::vector<int> roster=std::vector<int>{1,2}){ChristmasState s;s.reset(71,8652);s.start(roster);return s;};
    auto cookie=[](const ChristmasState& s){for(const auto& p:s.players)if(!s.isSanta(p.id)&&p.connected)return p.id;return -1;};
    check("the journey is thirty percent longer without changing its width",std::fabs(CHRISTMAS_WORLD_HALF_Z*2-1170)<.001f&&CHRISTMAS_WORLD_HALF_X*2==300&&std::fabs((CHRISTMAS_FINISH_Z-CHRISTMAS_START_Z)-1085.5f)<.001f);
    check("the shared stretch changes only longitudinal positions",length(christmasStretchZ({7,8,100})-Vec3(7,8,130))<.001f);
    const auto startGuide=christmasGuidance(christmasCookieSpawn(1));
    check("cookie guidance starts toward the first shelter and forward route",startGuide.shelter==0&&startGuide.target.z>CHRISTMAS_START_Z&&startGuide.distance>0);
    const Vec3 detour(110,0,christmasZ(-225));const auto detourGuide=christmasGuidance(detour);
    check("a wide detour guides back to the nearest walkable route",length(detourGuide.target-detourGuide.nearest)<.001f&&detourGuide.target.x<detour.x&&detourGuide.distance>24);
    const auto finishGuide=christmasGuidance({0,0,CHRISTMAS_FINISH_Z});
    check("the final approach guides to the warm house",finishGuide.shelter==5&&finishGuide.target.z>=CHRISTMAS_FINISH_Z);
    const auto respawnGuide=christmasGuidance(christmasCookieSpawn(1));
    check("route guidance recomputes after death without stale waypoints",respawnGuide.shelter==0&&length(respawnGuide.target-startGuide.target)<.001f);
    ChristmasState s;s.reset(71,123);
    check("a single player cannot consume a Santa rotation",!s.start({1})&&!s.started&&s.phase==CHRISTMAS_WAITING);
    check("invalid player identities cannot start a rotation",!s.start({0,1})&&!s.start({-2,1})&&!s.start({1,1000001}));
    std::vector<int> tooMany;for(int i=1;i<=17;i++)tooMany.push_back(i);
    check("rotation roster respects its maximum capacity",!s.start(tooMany));
    check("initial roster is deduplicated before fair rotation",s.start({1,2,2,3})&&s.players.size()==3&&s.order.size()==3);
    check("rotation begins with eight seconds of protection",s.phase==CHRISTMAS_PREPARATION&&s.phaseLeft==8&&s.turn==1&&s.remainingTurns()==3);
    const int firstSanta=s.santaId,firstCookie=cookie(s);
    check("Santa begins on the sleigh and cookies begin at the route entrance",s.find(firstSanta)->pos.y>=24&&s.find(firstCookie)->pos.z<=CHRISTMAS_START_Z);
    check("preparation blocks deaths and snowball attacks",!s.fatal(firstCookie,firstSanta)&&!s.throwSnow(firstCookie,1,s.find(firstCookie)->pos+Vec3(0,1.3f,0),{0,1,0}));
    advance(s,7.9f);check("preparation cannot finish early",s.phase==CHRISTMAS_PREPARATION);
    advance(s,.2f);check("five-minute survival turn starts after preparation",s.fighting()&&s.phaseLeft>299.8f&&s.phaseLeft<=300);
    check("Santa cannot accept a walking position supplied by a client",!s.pose(firstSanta,{0,0,0})&&s.find(firstSanta)->pos.y>=24);
    check("cookie body rejects non-finite and out-of-world poses",!s.pose(firstCookie,{CHRISTMAS_WORLD_HALF_X+1,0,0})&&!s.pose(firstCookie,{0,0,CHRISTMAS_WORLD_HALF_Z+1})&&!s.pose(firstCookie,{0,std::numeric_limits<float>::quiet_NaN(),0}));
    check("the expanded corridor accepts positions outside the former boundary",s.pose(firstCookie,{0,0,500})&&s.find(firstCookie)->pos.z==500);

    s.pose(firstCookie,{0,0,-250});s.tick(.025f);
    check("crossing progress coordinates outside shelters cannot farm points",s.find(firstCookie)->score==0);
    s.pose(firstCookie,CHRISTMAS_SHELTERS[0]);s.tick(.025f);
    check("reaching a real shelter grants ten points",s.find(firstCookie)->score==10&&s.find(firstCookie)->progressMask==1);
    advance(s,.2f);check("standing in a shelter cannot repeat its reward",s.find(firstCookie)->score==10);
    s.pose(firstCookie,CHRISTMAS_SHELTERS[1]+Vec3(0,6,0));s.tick(.025f);
    check("flying above a shelter cannot collect its checkpoint",s.find(firstCookie)->score==10);
    for(int i=1;i<5;i++){s.pose(firstCookie,CHRISTMAS_SHELTERS[i]);s.tick(.025f);}
    check("all five distinct shelters can be rewarded",s.find(firstCookie)->score==50&&s.find(firstCookie)->progressMask==31);
    const int life=s.find(firstCookie)->life;
    check("Santa elimination starts a two-second respawn and awards ten points",s.fatal(firstCookie,firstSanta)&&s.find(firstCookie)->status==CHRISTMAS_RESPAWNING&&s.find(firstCookie)->respawn==2&&s.find(firstSanta)->score==10);
    check("duplicate fatal callbacks cannot award another kill",!s.fatal(firstCookie,firstSanta)&&s.find(firstSanta)->score==10&&s.find(firstSanta)->kills==1);
    advance(s,1.9f);check("cookie stays dead until the respawn deadline",s.find(firstCookie)->status==CHRISTMAS_RESPAWNING&&s.find(firstCookie)->life==life);
    advance(s,.2f);check("respawn restores a new life at the start with snowballs",s.find(firstCookie)->status==CHRISTMAS_ALIVE&&s.find(firstCookie)->life==life+1&&s.find(firstCookie)->pos.z<=CHRISTMAS_START_Z&&s.find(firstCookie)->snowballs==5);
    s.pose(firstCookie,CHRISTMAS_SHELTERS[0]);s.tick(.025f);
    check("death does not permit repeated shelter score farming",s.find(firstCookie)->score==50&&s.find(firstCookie)->progressMask==31);
    s.fatal(firstCookie,firstSanta);
    check("rapid spawn farming cannot award Santa another ten points",s.find(firstSanta)->score==10&&s.find(firstCookie)->deaths==2);
    advance(s,10.1f);s.fatal(firstCookie,firstSanta);
    check("a later valid elimination can score again",s.find(firstSanta)->score==20&&s.find(firstSanta)->kills==2);
    advance(s,2.1f);s.pose(firstCookie,{0,0,420});s.tick(.025f);
    check("the old house location no longer completes the longer journey",!s.escaped(firstCookie)&&s.find(firstCookie)->score==50);
    s.pose(firstCookie,{0,0,CHRISTMAS_FINISH_Z+1});
    check("house threshold protects arrivals before the next update",!s.fatal(firstCookie,firstSanta));s.tick(.025f);
    check("reaching the warm house wins the individual escape",s.escaped(firstCookie)&&s.find(firstCookie)->score==150&&s.find(firstCookie)->escapes==1);
    advance(s,.2f);check("arrivals cannot receive escape points twice",s.find(firstCookie)->score==150&&s.find(firstCookie)->escapes==1);
    check("escaped cookies cannot move back into combat",!s.pose(firstCookie,{0,0,0})&&!s.fatal(firstCookie,firstSanta));

    ChristmasState rotation=make({1,2,3,4});std::set<int> turns;int total=0;
    while(rotation.phase!=CHRISTMAS_FINISHED&&total<5){turns.insert(rotation.santaId);++total;advance(rotation,CHRISTMAS_PREP_SECONDS+CHRISTMAS_TURN_SECONDS+.1f);if(rotation.phase==CHRISTMAS_INTERMISSION)advance(rotation,CHRISTMAS_INTERVAL_SECONDS+.1f);}
    check("every initial participant receives exactly one Santa turn",turns.size()==4&&total==4&&rotation.turn==4&&rotation.phase==CHRISTMAS_FINISHED);
    check("all-zero final scores produce a draw",rotation.winner==-1);
    check("finished rotations cannot admit extra scoring participants",!rotation.admit(5));
    auto sameA=make({1,2,3,4}),sameB=make({4,3,2,1});
    check("seeded role selection is deterministic and independent of roster order",sameA.order==sameB.order&&sameA.santaId==sameB.santaId);
    auto late=make({1,2});const int oldTurn=late.turn,oldSanta=late.santaId;
    check("late join adds one cookie and one future Santa opportunity",late.admit(9)&&late.turn==oldTurn&&late.santaId==oldSanta&&late.order.back()==9&&late.find(9)->life==1);
    check("repeated joins cannot duplicate rotation entries",!late.admit(9)&&std::count(late.order.begin(),late.order.end(),9)==1);
    late.disconnect(9);check("disconnected future Santa is skipped without a free score",late.remainingTurns()==2&&late.find(9)->score==0);
    check("reconnect restores the same participant without a second queued turn",late.admit(9)&&std::count(late.order.begin(),late.order.end(),9)==1);
    auto paused=make();const int missing=cookie(paused);paused.disconnect(missing);const float pausedTime=paused.clock;
    advance(paused,25);check("one remaining participant pauses clock and phase",paused.paused&&paused.clock==pausedTime&&paused.phase==CHRISTMAS_PREPARATION&&paused.phaseLeft==8);
    paused.admit(missing);advance(paused,.1f);check("a returning cookie resumes the same Santa turn",!paused.paused&&paused.clock>pausedTime&&paused.turn==1);
    auto leaving=make({1,2,3});const int leaver=leaving.santaId;leaving.disconnect(leaver);
    check("Santa departure ends the current turn safely",leaving.phase==CHRISTMAS_INTERMISSION&&leaving.balls.empty());advance(leaving,6.1f);
    check("connected contestants continue after Santa disconnects",leaving.phase==CHRISTMAS_PREPARATION&&leaving.santaId!=leaver&&leaving.turn==2);
    auto returning=make({1,2,3});const int skipped=returning.order[1];returning.disconnect(skipped);returning.endTurn();advance(returning,6.1f);
    const int playing=returning.santaId;returning.admit(skipped);returning.endTurn();advance(returning,6.1f);
    check("a skipped player who reconnects still receives one Santa turn",returning.santaId==skipped&&returning.santaId!=playing&&returning.turn==3&&returning.find(skipped)->served);

    auto snow=make();advance(snow,8.1f);const int thrower=cookie(snow);snow.pose(thrower,{0,0,0});snow.sleighPos={0,32,0};snow.sleighVel={};snow.flightTarget=snow.sleighPos;snow.nextFlight=100;
    const Vec3 hand{0,1.3f,0};
    check("snowballs reject a forged distant origin",!snow.throwSnow(thrower,1,{50,1.3f,0},{0,1,0}));
    check("snowballs reject non-unit and invalid aim vectors",!snow.throwSnow(thrower,1,hand,{0,5,0})&&!snow.throwSnow(thrower,1,hand,{std::numeric_limits<float>::quiet_NaN(),0,0}));
    check("a blocked hand-to-launch path cannot throw through cover",!snow.throwSnow(thrower,1,hand,{0,1,0},[](const Vec3&,const Vec3&){return false;}));
    check("a legitimate throw creates one authoritative projectile",snow.throwSnow(thrower,1,hand,{0,1,0})&&snow.balls.size()==1&&snow.find(thrower)->snowballs==4);
    check("a repeated request cannot duplicate projectiles or spend stock twice",!snow.throwSnow(thrower,1,hand,{0,1,0})&&snow.balls.size()==1&&snow.find(thrower)->snowballs==4);
    check("rapid new throw requests respect the attack cooldown",!snow.throwSnow(thrower,2,hand,{0,1,0}));
    advance(snow,.65f);
    check("swept snowballs blur Santa for longer and briefly freeze his weapon",snow.blur>3.1f&&snow.santaFreeze>.6f&&snow.lastSnowHit==thrower&&snow.balls.empty());
    check("a useful snow hit earns two distraction points",snow.find(thrower)->score==2&&snow.find(thrower)->snowAwards==1);
    advance(snow,3.7f);check("Santa blur and weapon freeze both expire",snow.blur==0&&snow.santaFreeze==0&&snow.fighting());
    check("accepted request IDs stay consumed after cooldown",!snow.throwSnow(thrower,1,hand,{0,1,0}));
    check("collecting snow replenishes weapon-specific stock",snow.refillSnow(thrower)&&snow.find(thrower)->snowballs==7);
    check("collection cooldown prevents instant repeated pickups",!snow.refillSnow(thrower));advance(snow,1.6f);snow.refillSnow(thrower);
    check("snowball stock caps at eight",snow.find(thrower)->snowballs==8&&!snow.refillSnow(thrower));
    const auto impact=[&](){ChristmasSnowball b;b.id=snow.nextBall++;b.owner=thrower;b.life=snow.find(thrower)->life;b.pos=snow.sleighPos+Vec3(0,1,0);b.vel={};snow.balls.push_back(b);snow.tick(.025f);};
    impact();const int scoreAfterHit=snow.find(thrower)->score;impact();
    check("simultaneous snow hits cannot farm repeated point rewards",snow.find(thrower)->score==scoreAfterHit&&snow.blur<=CHRISTMAS_MAX_BLUR);
    for(int i=0;i<7;i++){advance(snow,2.1f);impact();}
    check("snow distraction rewards cap at ten per turn",snow.find(thrower)->snowAwards==5&&snow.find(thrower)->score==10);
    auto wall=make();advance(wall,8.1f);const int wc=cookie(wall);wall.pose(wc,{0,0,0});wall.sleighPos={0,32,0};wall.flightTarget=wall.sleighPos;wall.nextFlight=100;wall.throwSnow(wc,1,hand,{0,1,0});
    advance(wall,.7f,[](const Vec3&,const Vec3& b){return b.y<5;});
    check("shelter roofs intercept snowballs before Santa",wall.blur==0&&wall.balls.empty());
    auto abilities=make({1,2,3});const int ac=cookie(abilities);
    check("cookie abilities cannot activate during preparation",!abilities.useAbility(ac,1,2)&&!abilities.useAbility(ac,1,3));
    advance(abilities,8.1f);
    check("Santa cannot borrow cookie abilities",!abilities.useAbility(abilities.santaId,1,2)&&!abilities.useAbility(abilities.santaId,1,3));
    check("sugar rush grants a bounded three-second speed boost",abilities.useAbility(ac,1,2)&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED&&abilities.find(ac)->rushLeft==3&&abilities.find(ac)->rushCooldown==12);
    check("ability replay and cooldown cannot refresh an active rush",!abilities.useAbility(ac,1,2)&&!abilities.useAbility(ac,2,2)&&abilities.find(ac)->rushLeft==3);
    check("icing guard can combine with a rush but does not multiply speed",abilities.useAbility(ac,2,3)&&abilities.find(ac)->guardHealth==45&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED);
    check("guard absorbs actual damage and preserves its remaining budget",abilities.absorbGuard(ac,30)==0&&abilities.find(ac)->guardHealth==15&&abilities.find(ac)->guardPulse>0);
    check("a stronger hit breaks icing and passes excess damage through",abilities.absorbGuard(ac,40)==25&&abilities.find(ac)->guardHealth==0&&abilities.find(ac)->guardLeft==0&&abilities.absorbGuard(ac,12)==12);
    check("guard cannot be instantly refreshed by another request",!abilities.useAbility(ac,3,3)&&abilities.find(ac)->guardCooldown==20);
    advance(abilities,3.1f);check("rush expires into an ordinary walking speed",abilities.moveScale(ac)==1&&abilities.find(ac)->rushLeft==0&&abilities.find(ac)->rushCooldown>8);
    advance(abilities,17.1f);check("both ability cooldowns recover without pickup farming",abilities.useAbility(ac,3,2)&&abilities.useAbility(ac,4,3));
    advance(abilities,4.1f);check("unused icing expires without becoming permanent armor",abilities.find(ac)->guardLeft==0&&abilities.find(ac)->guardHealth==0&&abilities.absorbGuard(ac,20)==20);
    abilities.find(ac)->snowAwards=5;abilities.fatal(ac,abilities.santaId);
    check("death cancels active abilities and rejects dead inputs",abilities.find(ac)->rushLeft==0&&abilities.find(ac)->guardHealth==0&&!abilities.useAbility(ac,5,2));
    advance(abilities,2.1f);check("respawn restores abilities without resetting per-turn snow reward cap",abilities.find(ac)->rushCooldown==0&&abilities.find(ac)->guardCooldown==0&&abilities.find(ac)->snowAwards==5&&abilities.useAbility(ac,5,2));
    abilities.endTurn();advance(abilities,6.1f);check("Santa rotation clears all ability effects and snow reward caps",abilities.find(ac)->rushLeft==0&&abilities.find(ac)->guardHealth==0&&abilities.find(ac)->snowAwards==0&&abilities.santaFreeze==0);
    auto flight=make({1,2,3});advance(flight,8.1f);bool bounds=true,smooth=true,expandedFlight=false;float travel=0;Vec3 previous=flight.sleighPos;
    for(int i=0;i<8000;i++){flight.tick(.025f);const auto p=flight.sleighPos;bounds&=std::fabs(p.x)<=CHRISTMAS_FLIGHT_HALF_X+.01f&&std::fabs(p.z)<=CHRISTMAS_FLIGHT_HALF_Z+.01f&&p.y>=23.99f&&p.y<=42.01f&&length(flight.sleighVel)<=28.01f;expandedFlight|=std::fabs(p.z)>400;const float d=length(p-previous);smooth&=d<=.701f;travel+=d;previous=p;}
    check("autonomous sleigh stays within authored flight limits",bounds);
    check("autonomous sleigh patrols the extended ends of the route",expandedFlight);
    check("autonomous flight has continuous movement rather than teleports",smooth&&travel>1000);
    check("Santa's damage body follows the sleigh",length(flight.find(flight.santaId)->pos-flight.sleighPos)<.001f);

    auto wire=make({1,2,3});advance(wire,8.1f);wire.seq=1;ChristmasState decoded;
    const auto packet=christmasEncode(wire);
    check("full multiplayer state round-trips rotation roles and transforms",christmasDecode(packet,71,decoded)&&decoded.order==wire.order&&decoded.santaId==wire.santaId&&decoded.phase==wire.phase&&length(decoded.sleighPos-wire.sleighPos)<.002f);
    check("duplicate network snapshots are rejected",!christmasDecode(packet,71,decoded));
    check("previous-match packets cannot enter the current rotation",!christmasDecode(packet,72,decoded));
    check("trailing snapshot data is rejected",!christmasDecode(packet+" garbage",71,decoded));
    auto invalid=[&](ChristmasState bad){bad.seq=2;const int old=decoded.seq;const auto count=decoded.players.size();return !christmasDecode(christmasEncode(bad),71,decoded)&&decoded.seq==old&&decoded.players.size()==count;};
    auto bad=wire;bad.players[1].id=bad.players[0].id;check("duplicate player identifiers are rejected atomically",invalid(bad));
    bad=wire;bad.order[1]=bad.order[0];check("duplicate Santa turns are rejected",invalid(bad));
    bad=wire;bad.sleighPos.y=100;check("forged aircraft altitude is rejected",invalid(bad));
    bad=wire;bad.sleighPos.z=CHRISTMAS_FLIGHT_HALF_Z+1;check("snapshots reject aircraft outside the extended flight corridor",invalid(bad));
    bad=wire;bad.players[0].pos.z=CHRISTMAS_WORLD_HALF_Z+1;check("snapshots reject players outside the extended map",invalid(bad));
    bad=wire;bad.players[0].snowballs=99;check("unbounded snowball inventories are rejected",invalid(bad));
    bad=wire;bad.blur=100;check("unbounded screen impairment is rejected",invalid(bad));
    bad=wire;bad.players[0].guardHealth=500;check("forged icing health is rejected atomically",invalid(bad));
    bad=wire;bad.players[0].rushLeft=500;check("unbounded movement boosts are rejected atomically",invalid(bad));
    bad=wire;bad.santaFreeze=500;check("unbounded weapon freeze is rejected atomically",invalid(bad));
    bad=wire;bad.players[0].pos.x=std::numeric_limits<float>::infinity();check("infinite player geometry is rejected",invalid(bad));
    bad=wire;bad.sleighVel={100,0,0};check("unbounded sleigh velocity is rejected",invalid(bad));
    bad=wire;bad.phase=CHRISTMAS_ACTIVE;bad.winner=wire.players[0].id;check("an unfinished rotation cannot announce a winner",invalid(bad));
    wire.seq=2;wire.players[0].score=10;check("new valid scores apply",christmasDecode(christmasEncode(wire),71,decoded)&&decoded.players[0].score==10);
    bad=wire;bad.seq=3;bad.players[0].score=0;check("a later snapshot cannot roll back earned points",!christmasDecode(christmasEncode(bad),71,decoded));
    auto ended=make({1,2});ended.find(1)->score=30;ended.finish();ended.seq=1;ChristmasState endRead;
    check("final overall winner and scores survive the wire codec",christmasDecode(christmasEncode(ended),71,endRead)&&endRead.phase==CHRISTMAS_FINISHED&&endRead.winner==1);
    auto empty=make();const auto beforeClock=empty.clock;empty.tick(std::numeric_limits<float>::quiet_NaN());empty.tick(-1);
    check("invalid frame durations cannot corrupt the campaign clock",empty.clock==beforeClock);
    logLine("[christmas] ---- %d pass, %d fail ----",passed,failed);return failed;
}
