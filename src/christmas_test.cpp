#include "christmas.h"
#include "christmas_guidance.h"
#include "christmas_combat.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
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
    auto frozenPose=make({1,2,3});const int frozenCookie=cookie(frozenPose);const Vec3 frozenSpawn=frozenPose.find(frozenCookie)->pos;
    check("authoritative movement cannot bypass the initial preparation freeze",!frozenPose.pose(frozenCookie,christmasHouseSpawn(frozenCookie))&&length(frozenPose.find(frozenCookie)->pos-frozenSpawn)<.001f);
    advance(frozenPose,8.1f);frozenPose.endTurn(0);const Vec3 frozenResult=frozenPose.find(frozenCookie)->pos;
    check("delayed owner movement cannot move a frozen round-result body",!frozenPose.pose(frozenCookie,{0,0,530})&&length(frozenPose.find(frozenCookie)->pos-frozenResult)<.001f);
    frozenPose.finish();check("finished campaigns reject further body movement",!frozenPose.pose(frozenCookie,{0,0,530}));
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
    check("reaching the warm house awards arrival while keeping the cookie alive",s.find(firstCookie)->arrived&&s.alive(firstCookie)&&s.find(firstCookie)->score==150&&s.find(firstCookie)->escapes==0&&s.find(firstCookie)->arrivalSerial==1);
    advance(s,.2f);check("arrivals cannot receive arrival points twice",s.find(firstCookie)->score==150&&s.find(firstCookie)->arrivalSerial==1);
    check("arrivals stay mobile and never shorten the Hunt",s.pose(firstCookie,{0,0,520})&&s.fighting()&&s.stage==CHRISTMAS_HUNT);
    check("leaving the house removes Hunt protection",s.fatal(firstCookie,firstSanta));advance(s,2.1f);s.pose(firstCookie,{0,0,CHRISTMAS_FINISH_Z+1});s.tick(.025f);
    check("death and another arrival cannot farm the house reward",s.find(firstCookie)->score==150&&s.find(firstCookie)->arrivalSerial==1);

    ChristmasState rotation=make({1,2,3,4});std::set<int> turns;int previousSanta=-1;
    for(int i=0;i<4;i++){turns.insert(rotation.santaId);previousSanta=rotation.santaId;rotation.endTurn();advance(rotation,CHRISTMAS_INTERVAL_SECONDS+.1f);}
    check("every initial participant receives exactly one turn before automatic cycling",turns.size()==4&&rotation.turn==5&&rotation.cycle==2&&rotation.phase==CHRISTMAS_PREPARATION);
    check("a fresh fair rotation avoids immediately repeating Santa",rotation.santaId!=previousSanta&&std::count_if(rotation.players.begin(),rotation.players.end(),[](const ChristmasPlayer& p){return p.served;})==1);
    rotation.finish();check("explicitly ending all-zero scores produces a draw",rotation.winner==-1&&rotation.phase==CHRISTMAS_FINISHED);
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
    auto boundaryThrow=make();advance(boundaryThrow,8.1f);const int boundaryCookie=cookie(boundaryThrow);boundaryThrow.pose(boundaryCookie,{0,64,0});
    check("a legal boundary body cannot launch a snowball above snapshot limits",!boundaryThrow.throwSnow(boundaryCookie,1,{0,65.3f,0},{0,1,0})&&boundaryThrow.balls.empty());
    boundaryThrow.pose(boundaryCookie,{CHRISTMAS_WORLD_HALF_X,0,0});
    check("a nearby launch origin outside the map is rejected before publication",!boundaryThrow.throwSnow(boundaryCookie,2,{CHRISTMAS_WORLD_HALF_X+.1f,1.3f,0},{0,1,0})&&boundaryThrow.balls.empty());
    boundaryThrow.seq=1;ChristmasState boundaryRead;check("boundary throw rejection leaves an immediately valid network snapshot",christmasDecode(christmasEncode(boundaryThrow),boundaryThrow.epoch,boundaryRead));
    auto abilities=make({1,2,3});const int ac=cookie(abilities);
    check("cookie abilities cannot activate during preparation",!abilities.useAbility(ac,1,2)&&!abilities.useAbility(ac,1,3));
    advance(abilities,8.1f);
    check("Santa cannot borrow cookie abilities",!abilities.useAbility(abilities.santaId,1,2)&&!abilities.useAbility(abilities.santaId,1,3));
    check("Hunt has permanent rush speed without activating an ability",!abilities.useAbility(ac,1,2)&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED&&abilities.find(ac)->rushLeft==0&&abilities.find(ac)->rushCooldown==0);
    check("removed rush requests cannot change speed or consume a cooldown",!abilities.useAbility(ac,1,2)&&!abilities.useAbility(ac,2,2)&&abilities.find(ac)->rushLeft==0);
    check("icing guard can combine with a rush but does not multiply speed",abilities.useAbility(ac,2,3)&&abilities.find(ac)->guardHealth==45&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED);
    check("guard absorbs actual damage and preserves its remaining budget",abilities.absorbGuard(ac,30)==0&&abilities.find(ac)->guardHealth==15&&abilities.find(ac)->guardPulse>0);
    check("a stronger hit breaks icing and passes excess damage through",abilities.absorbGuard(ac,40)==25&&abilities.find(ac)->guardHealth==0&&abilities.find(ac)->guardLeft==0&&abilities.absorbGuard(ac,12)==12);
    check("guard cannot be instantly refreshed by another request",!abilities.useAbility(ac,3,3)&&abilities.find(ac)->guardCooldown==20);
    advance(abilities,3.1f);check("Hunt speed stays boosted beyond the old rush duration",abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED&&abilities.find(ac)->rushLeft==0&&abilities.find(ac)->rushCooldown==0);
    advance(abilities,17.1f);check("icing cooldown recovers while Hunt speed remains permanent",!abilities.useAbility(ac,3,2)&&abilities.useAbility(ac,4,3)&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED);
    advance(abilities,4.1f);check("unused icing expires without becoming permanent armor",abilities.find(ac)->guardLeft==0&&abilities.find(ac)->guardHealth==0&&abilities.absorbGuard(ac,20)==20);
    abilities.find(ac)->snowAwards=5;abilities.fatal(ac,abilities.santaId);
    check("death cancels active abilities and rejects dead inputs",abilities.find(ac)->rushLeft==0&&abilities.find(ac)->guardHealth==0&&!abilities.useAbility(ac,5,2));
    advance(abilities,2.1f);check("respawn restores abilities without resetting per-turn snow reward cap",abilities.find(ac)->rushCooldown==0&&abilities.find(ac)->guardCooldown==0&&abilities.find(ac)->snowAwards==5&&abilities.moveScale(ac)==CHRISTMAS_RUSH_SPEED);
    abilities.endTurn();advance(abilities,6.1f);check("Santa rotation clears all ability effects and snow reward caps",abilities.find(ac)->rushLeft==0&&abilities.find(ac)->guardHealth==0&&abilities.find(ac)->snowAwards==0&&abilities.santaFreeze==0);
    auto tracking=make({1,2,3});const int handler=tracking.santaId,tracked=cookie(tracking);
    check("dogs cannot deploy during preparation",!tracking.throwDog(handler,1,{0,0,1})&&tracking.dogCharges==2);
    advance(tracking,8.1f);
    check("cookies cannot deploy Santa's dogs",!tracking.throwDog(tracked,1,{0,0,1}));
    check("invalid launch vectors cannot spend a dog",!tracking.throwDog(handler,1,{0,0,10})&&tracking.dogCharges==2);
    check("Santa's first throw creates one five-second tracker",tracking.throwDog(handler,1,{0,0,1})&&tracking.dogCharges==1&&tracking.dogs.size()==1&&tracking.dogReveals(tracking.dogs[0].target));
    check("reliable duplicate dog input cannot spend another charge",!tracking.throwDog(handler,1,{0,0,1})&&tracking.dogCharges==1);
    tracking.seq=1;ChristmasState dogObserver;
    check("tracker positions and target life replicate through CX",christmasDecode(christmasEncode(tracking),71,dogObserver)&&dogObserver.dogs.size()==1&&dogObserver.dogReveals(tracking.dogs[0].target));
    check("the second dog prefers a different living cookie",tracking.throwDog(handler,2,{0,0,1})&&tracking.dogCharges==0&&tracking.dogs.size()==2&&tracking.dogs[0].target!=tracking.dogs[1].target);
    check("Santa cannot throw a third dog",!tracking.throwDog(handler,3,{0,0,1}));
    tracking.seq=2;check("two concurrent dogs fit a valid snapshot",christmasDecode(christmasEncode(tracking),71,dogObserver)&&dogObserver.dogs.size()==2);
    auto badDog=tracking;badDog.seq=3;badDog.dogCharges=1;badDog.dogs.pop_back();
    check("later snapshots cannot refund a spent dog",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    badDog=tracking;badDog.seq=3;badDog.dogs[1].id=badDog.dogs[0].id;
    check("duplicate dog identifiers are rejected",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    badDog=tracking;badDog.seq=3;badDog.dogs[0].target=handler;
    check("dogs cannot expose Santa as a cookie",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    badDog=tracking;badDog.seq=3;badDog.dogs[0].vel={100,0,0};
    check("unbounded dog velocity is rejected atomically",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    badDog=tracking;badDog.seq=3;badDog.dogs[0].age=6;
    check("a tracker cannot extend its five-second lifetime",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    badDog=tracking;badDog.seq=3;badDog.dogs[0].target=tracking.dogs[1].target;
    check("a running dog cannot silently switch to a different target",!christmasDecode(christmasEncode(badDog),71,dogObserver));
    advance(tracking,4.9f);check("dog reveal lasts almost five seconds",tracking.dogs.size()==2&&tracking.dogReveals(tracking.dogs[0].target));
    advance(tracking,.11f);check("dogs and all reveals expire after five seconds without refund",tracking.dogs.empty()&&!tracking.dogReveals(tracked)&&tracking.dogCharges==0);
    tracking.endTurn();advance(tracking,6.1f);check("the next Santa receives exactly two fresh dogs",tracking.dogCharges==2&&tracking.dogs.empty());
    advance(tracking,8.1f);tracking.throwDog(tracking.santaId,1,{0,0,1});const int prey=tracking.dogs[0].target;
    tracking.fatal(prey,tracking.santaId);check("death immediately removes a cookie's reveal",!tracking.dogReveals(prey));advance(tracking,2.1f);check("a respawn cannot inherit an old-life tracker",tracking.dogs.empty()&&!tracking.dogReveals(prey)&&tracking.dogCharges==1);
    tracking.throwDog(tracking.santaId,2,{0,0,1});tracking.disconnect(tracking.dogs[0].target);tracking.tick(.025f);check("departed targets cannot leave tracking ghosts",tracking.dogs.empty());
    tracking.phaseLeft=.025f;tracking.tick(.025f);advance(tracking,8.1f);
    check("Phase 2 removes dogs and restores ordinary cookie speed",tracking.stage==CHRISTMAS_SIEGE&&tracking.dogCharges==0&&tracking.dogs.empty()&&!tracking.throwDog(tracking.santaId,3,{0,0,1})&&tracking.moveScale(cookie(tracking))==1);
    auto flight=make({1,2,3});advance(flight,8.1f);bool bounds=true,smooth=true,expandedFlight=false;float travel=0;Vec3 previous=flight.sleighPos;
    for(int i=0;i<8000;i++){flight.tick(.025f);const auto p=flight.sleighPos;bounds&=std::fabs(p.x)<=CHRISTMAS_FLIGHT_HALF_X+.01f&&std::fabs(p.z)<=CHRISTMAS_FLIGHT_HALF_Z+.01f&&p.y>=23.99f&&p.y<=42.01f&&length(flight.sleighVel)<=28.01f;expandedFlight|=std::fabs(p.z)>400;const float d=length(p-previous);smooth&=d<=.701f;travel+=d;previous=p;}
    check("autonomous sleigh stays within authored flight limits",bounds);
    check("autonomous sleigh patrols the extended ends of the route",expandedFlight);
    check("autonomous flight has continuous movement rather than teleports",smooth&&travel>1000);
    check("Santa's damage body follows the sleigh",length(flight.find(flight.santaId)->pos-flight.sleighPos)<.001f);

    auto campaign=make({1,2,3});advance(campaign,8.1f);const int cc=cookie(campaign),cs=campaign.santaId;
    int other=-1;for(const auto& p:campaign.players)if(p.id!=cc&&p.id!=cs)other=p.id;
    campaign.pose(cc,christmasHouseSpawn(cc));campaign.tick(.025f);auto* inventory=campaign.find(cc);
    inventory->cookieGun=1;inventory->cookieOwned=1;inventory->cookieMag[0]=2;inventory->cookieReserve[0]=15;inventory->gunReload=1.5f;inventory->lootMask=1;inventory->materials=3;inventory->houseSupplyMask=1;
    const int aliveLife=inventory->life,oldTeleport=inventory->teleportSerial,oldStage=campaign.stageSerial;
    campaign.fatal(other,cs);const int deadLife=campaign.find(other)->life;
    campaign.phaseLeft=.025f;campaign.tick(.025f);
    check("Hunt timeout enters a separate protected house preparation",campaign.stage==CHRISTMAS_SIEGE&&campaign.stageSerial==oldStage+1&&campaign.phaseLeft==180&&campaign.prepLeft==8&&!campaign.fighting());
    check("living cookies preserve their life and supplies during the house teleport",campaign.find(cc)->life==aliveLife&&campaign.find(cc)->teleportSerial==oldTeleport+1&&campaign.find(cc)->arrived&&campaign.find(cc)->materials==3&&campaign.find(cc)->cookieMag[0]==2&&length(campaign.find(cc)->pos-christmasHouseSpawn(cc))<.001f);
    check("a pending Hunt respawn is restored once without an arrival bonus",campaign.alive(other)&&campaign.find(other)->life==deadLife+1&&!campaign.find(other)->arrived&&campaign.find(other)->score==0&&christmasHouseContains(campaign.find(other)->pos));
    check("Santa becomes a grounded thousand-health siege opponent",campaign.santaHealth==1000&&length(campaign.sleighPos-christmasSantaGroundSpawn())<.001f);
    check("Santa cannot bypass protected preparation with a remote walking pose",!campaign.pose(cs,{0,0,552})&&length(campaign.find(cs)->pos-christmasSantaGroundSpawn())<.001f);
    check("cookies can still move around the house during siege preparation",campaign.pose(cc,christmasHouseSpawn(cc)+Vec3(0,0,1)));
    check("protected siege preparation blocks all fatal hits and stage skipping",!campaign.fatal(cc,cs)&&!campaign.damageSanta(20));campaign.beginStage(CHRISTMAS_KINGDOM);
    check("stage transitions cannot be invoked early or duplicated",campaign.stage==CHRISTMAS_SIEGE&&campaign.stageSerial==oldStage+1);
    advance(campaign,7.9f);check("siege preparation does not consume its combat timer",campaign.prepLeft>0&&campaign.phaseLeft==180&&!campaign.fighting());
    check("house preparation completes magazines using each gun's actual capacity",campaign.find(cc)->cookieMag[0]==10&&campaign.find(cc)->cookieReserve[0]==7&&campaign.find(cc)->gunReload==0);
    advance(campaign,.2f);check("the three-minute siege begins only after protection ends",campaign.fighting()&&campaign.phaseLeft<180&&campaign.phaseLeft>179.8f);
    check("siege death queues a two-second respawn",campaign.fatal(other,cs)&&campaign.find(other)->status==CHRISTMAS_RESPAWNING&&campaign.find(other)->respawn==2);
    campaign.disconnect(other);campaign.admit(other);advance(campaign,2.1f);
    check("reconnecting preserves the scheduled siege respawn",campaign.find(other)->status==CHRISTMAS_ALIVE&&campaign.find(other)->life==deadLife+2&&christmasHouseContains(campaign.find(other)->pos));
    check("joining after the Hunt spectates until the next Santa",campaign.admit(9)&&campaign.find(9)->status==CHRISTMAS_ELIMINATED);
    check("the magical realm stays sealed before kingdom and siege has no snow attacks",!campaign.pose(cc,{0,0,600})&&!campaign.throwSnow(cc,100,campaign.find(cc)->pos+Vec3(0,1.3f,0),{0,0,-1}));
    campaign.damageSanta(20);campaign.trapSlowLeft=2;check("a house trap slows grounded Santa without granting invulnerability",campaign.santaHealth==980&&campaign.moveScale(cs)==.5f);
    const Vec3 heldPose=campaign.find(cc)->pos;campaign.phaseLeft=.025f;campaign.tick(.025f);
    check("siege timeout opens the two-minute kingdom with health and poses preserved",campaign.stage==CHRISTMAS_KINGDOM&&campaign.phaseLeft==120&&campaign.santaHealth==980&&campaign.find(cc)->life==aliveLife&&length(campaign.find(cc)->pos-heldPose)<.001f&&campaign.find(cc)->teleportSerial==oldTeleport+1);
    check("kingdom removes every cookie firearm and restores eight snowballs",campaign.find(cc)->cookieGun==0&&campaign.find(cc)->cookieOwned==0&&campaign.find(cc)->cookieMag[0]==0&&campaign.find(cc)->cookieReserve[0]==0&&campaign.find(cc)->snowballs==8);
    check("kingdom permits movement through the opened realm",campaign.pose(cc,{0,0,700})&&campaign.pose(cs,{0,0,690}));
    ChristmasSnowball kingdomBall;kingdomBall.id=campaign.nextBall++;kingdomBall.owner=cc;kingdomBall.life=aliveLife;kingdomBall.pos=campaign.sleighPos+Vec3(0,1,0);campaign.balls.push_back(kingdomBall);campaign.tick(.025f);
    check("grounded Santa receives a brief readable snow stagger rather than Hunt stun",campaign.santaFreeze<=.451f&&campaign.santaFreeze>.4f&&campaign.blur<=1.11f&&campaign.moveScale(cs)==.35f);
    campaign.fatal(other,cs);campaign.pose(cc,{0,0,960});campaign.tick(.025f);
    check("Honey Lake completes a real escape and awards a single round victory",campaign.escaped(cc)&&campaign.find(cc)->escapes==1&&campaign.roundWinner==0&&campaign.phase==CHRISTMAS_INTERMISSION&&campaign.find(cc)->score>=250);
    const int escapeScore=campaign.find(cc)->score;campaign.endTurn(0);campaign.fatal(cc,cs);
    check("escaped cookies cannot move or be damaged and victory cannot score twice",!campaign.pose(cc,{0,0,900})&&campaign.find(cc)->score==escapeScore);
    const int completedTurn=campaign.turn;advance(campaign,5.9f);check("round results freeze for the complete intermission",campaign.turn==completedTurn&&campaign.phase==CHRISTMAS_INTERMISSION);
    advance(campaign,.2f);check("the next Santa resets the campaign and all house inventories",campaign.turn==completedTurn+1&&campaign.stage==CHRISTMAS_HUNT&&campaign.roundWinner==-1&&campaign.find(cc)->materials==0&&campaign.find(cc)->houseSupplyMask==0&&!campaign.find(cc)->arrived&&campaign.santaHealth==1000);
    auto siegeState=[&](){auto state=make({1,2,3});advance(state,8.1f);state.phaseLeft=.025f;state.tick(.025f);advance(state,8.1f);return state;};
    auto departedRespawn=make({1,2,3});advance(departedRespawn,8.1f);const int departedCookie=cookie(departedRespawn),departedLife=departedRespawn.find(departedCookie)->life;
    departedRespawn.fatal(departedCookie,departedRespawn.santaId);departedRespawn.disconnect(departedCookie);departedRespawn.phaseLeft=.025f;departedRespawn.tick(.025f);
    check("siege transition cancels a departed cookie's pending Hunt respawn",departedRespawn.stage==CHRISTMAS_SIEGE&&departedRespawn.find(departedCookie)->status==CHRISTMAS_ELIMINATED&&departedRespawn.find(departedCookie)->respawn==0&&departedRespawn.find(departedCookie)->life==departedLife);
    departedRespawn.seq=1;ChristmasState departedRead;
    check("departed Hunt respawns cannot poison every client's siege snapshot",christmasDecode(christmasEncode(departedRespawn),71,departedRead)&&departedRead.stage==CHRISTMAS_SIEGE&&departedRead.find(departedCookie)->status==CHRISTMAS_ELIMINATED);
    departedRespawn.admit(departedCookie);departedRespawn.seq=2;
    check("reconnecting after a departed Hunt death cannot gain a siege revival",departedRespawn.find(departedCookie)->status==CHRISTMAS_ELIMINATED&&departedRespawn.find(departedCookie)->life==departedLife&&christmasDecode(christmasEncode(departedRespawn),71,departedRead)&&departedRead.find(departedCookie)->connected);
    auto santaDefeat=siegeState();const int defeatCookie=cookie(santaDefeat),sl=santaDefeat.find(santaDefeat.santaId)->life;
    for(int i=0;i<16;i++)santaDefeat.damageSanta(CHRISTMAS_COOKIE_DAMAGE);
    check("sixteen cookie hits leave Santa on forty health",santaDefeat.santaHealth==40&&santaDefeat.fighting());
    santaDefeat.fatal(santaDefeat.santaId,defeatCookie);const float siegeClock=santaDefeat.phaseLeft;
    check("Santa death scores once without ending Siege",santaDefeat.roundWinner==-1&&santaDefeat.fighting()&&santaDefeat.find(defeatCookie)->score==50&&santaDefeat.find(defeatCookie)->kills==1&&!santaDefeat.fatal(santaDefeat.santaId,defeatCookie));
    advance(santaDefeat,1.9f);check("Santa cannot respawn before two seconds",!santaDefeat.alive(santaDefeat.santaId)&&santaDefeat.find(santaDefeat.santaId)->life==sl);
    advance(santaDefeat,.2f);check("Santa respawns outside with full health and the same ticking Siege",santaDefeat.alive(santaDefeat.santaId)&&santaDefeat.find(santaDefeat.santaId)->life==sl+1&&santaDefeat.santaHealth==1000&&length(santaDefeat.find(santaDefeat.santaId)->pos-christmasSantaGroundSpawn())<.001f&&santaDefeat.phaseLeft<siegeClock-2&&santaDefeat.stage==CHRISTMAS_SIEGE);
    auto wipe=siegeState();const int wipeSanta=wipe.santaId;for(const auto& p:wipe.players)if(p.id!=wipeSanta)wipe.fatal(p.id,wipeSanta);
    check("a cookie wipe keeps the Siege running",wipe.roundWinner==-1&&wipe.fighting()&&wipe.liveCookies()==2);
    advance(wipe,2.1f);bool restored=true;for(const auto& p:wipe.players)if(p.id!=wipeSanta)restored&=p.status==CHRISTMAS_ALIVE&&christmasHouseContains(p.pos)&&p.cookieGun==1&&p.cookieMag[0]==10;
    check("all cookies respawn inside with a usable weapon",restored&&wipe.find(wipeSanta)->score==20&&wipe.find(wipeSanta)->kills==2);
    auto* hands=wipe.find(cookie(wipe));hands->cookieOwned=2;hands->cookieGun=0;hands->lootMask=2;hands->lastRequest=123;
    wipe.fatal(hands->id,wipeSanta);advance(wipe,2.1f);wipe.seq=1;ChristmasState gearWire;
    check("respawning from empty hands selects an owned gun and preserves pickup replay guards",hands->cookieGun==2&&hands->cookieMag[1]==16&&hands->cookieReserve[1]==32&&hands->lootMask==2&&hands->lastRequest==123&&christmasDecode(christmasEncode(wipe),71,gearWire));
    auto* gear=wipe.find(cookie(wipe));gear->cookieOwned=7;gear->cookieGun=3;gear->lootMask=63;gear->houseSupplyMask=7;gear->materials=2;
    wipe.fatal(gear->id,wipeSanta);wipe.fatal(wipeSanta,gear->id);wipe.phaseLeft=.025f;wipe.tick(.025f);
    check("deaths at the Siege deadline restore pending lives before Kingdom",wipe.stage==CHRISTMAS_KINGDOM&&wipe.alive(gear->id)&&wipe.alive(wipeSanta)&&wipe.santaHealth==1000&&gear->cookieOwned==0&&gear->snowballs==8&&gear->materials==2&&gear->houseSupplyMask==7);
    auto timeout=siegeState();timeout.phaseLeft=.025f;timeout.tick(.025f);const int rescued=cookie(timeout);timeout.pose(rescued,{0,0,960});timeout.tick(.025f);
    check("one lake arrival leaves remaining kingdom cookies time to escape",timeout.escaped(rescued)&&timeout.fighting());
    for(int cookies=1;cookies<=3;++cookies){
        std::vector<int> roster;for(int id=1;id<=cookies+1;++id)roster.push_back(id);
        ChristmasState hunt;hunt.reset(71,123);hunt.stageSelection=CHRISTMAS_HUNT;hunt.start(roster);advance(hunt,8.1f);
        bool tracked=hunt.dogCharges==cookies;
        for(int request=1;request<=cookies;++request)tracked=tracked&&hunt.throwDog(hunt.santaId,request,{0,0,1});
        hunt.seq=1;ChristmasState dogWire;
        check("standalone Hunt supplies one dog per Cookie and can sync every active tracker",tracked&&hunt.dogCharges==0&&
            christmasDecode(christmasEncode(hunt),71,dogWire)&&int(dogWire.dogs.size())==cookies);
        check("a new Hunt bot earns one additional tracker charge",hunt.admit(cookies+2,0,true)&&hunt.dogCharges==1);
        for(auto& p:hunt.players)if(!hunt.isSanta(p.id))hunt.pose(p.id,{0,0,552});
        hunt.tick(.025f);check("standalone Hunt ends when the Cookies all reach the house",hunt.phase==CHRISTMAS_FINISHED&&hunt.roundWinner==0);

        for(int winningTeam:{0,1}){
            ChristmasState race;race.reset(71,123);race.stageSelection=CHRISTMAS_SIEGE;race.start(roster);
            const int defender=cookie(race),hunter=race.santaId;
            bool valid=race.stage==CHRISTMAS_SIEGE&&race.prepLeft>0&&race.cookieGoal()==cookies+2&&race.santaGoal()==(cookies==1?5:10)&&race.find(defender)->cookieGun==1;
            advance(race,8.1f);
            const int goal=winningTeam==0?race.cookieGoal():race.santaGoal();
            for(int score=0;score<goal;++score){
                const int victim=winningTeam==0?hunter:defender,killer=winningTeam==0?defender:hunter;
                valid=valid&&race.fatal(victim,killer)&&!race.fatal(victim,killer);
                if(score+1<goal){valid=valid&&race.fighting();advance(race,2.1f);}
            }
            race.seq=1;ChristmasState raceWire;
            check("standalone Siege awards either team an early win at its exact target and replicates the result",valid&&
                race.phase==CHRISTMAS_FINISHED&&race.roundWinner==winningTeam&&race.siegeWinner==winningTeam&&
                christmasDecode(christmasEncode(race),71,raceWire)&&raceWire.roundWinner==winningTeam);
        }
    }
    ChristmasState soloKingdom;soloKingdom.reset(71,123);soloKingdom.stageSelection=CHRISTMAS_KINGDOM;soloKingdom.start({1,2});
    const int runner=cookie(soloKingdom);
    check("standalone Cookie Land starts at the gate and active bot slots can enter the pursuit",soloKingdom.stage==CHRISTMAS_KINGDOM&&
        soloKingdom.find(runner)->pos.z>CHRISTMAS_HOUSE_BACK_Z&&soloKingdom.admit(3,0,true)&&soloKingdom.alive(3));
    soloKingdom.pose(runner,{0,0,960});soloKingdom.pose(3,{0,0,960});soloKingdom.tick(.025f);
    check("standalone Cookie Land ends with the escape result",soloKingdom.phase==CHRISTMAS_FINISHED&&soloKingdom.roundWinner==0);

    ChristmasState drawSiege;drawSiege.reset(71,123);drawSiege.stageSelection=CHRISTMAS_SIEGE;drawSiege.start({1,2});advance(drawSiege,8.1f);
    drawSiege.phaseLeft=.025f;drawSiege.tick(.025f);
    check("a standalone Siege with neither target reached is a draw",drawSiege.phase==CHRISTMAS_FINISHED&&drawSiege.roundWinner==-1);
    timeout.phaseLeft=.025f;timeout.tick(.025f);bool unresolvedGone=true;for(const auto& p:timeout.players)if(p.id!=timeout.santaId)unresolvedGone&=p.status==CHRISTMAS_ESCAPED||p.status==CHRISTMAS_ELIMINATED;
    check("kingdom timeout eliminates unresolved cookies but honors successful escapes",unresolvedGone&&timeout.roundWinner==0&&timeout.phase==CHRISTMAS_INTERMISSION);
    auto departedEscape=siegeState();departedEscape.phaseLeft=.025f;departedEscape.tick(.025f);const int departedWinner=cookie(departedEscape);
    departedEscape.pose(departedWinner,{0,0,960});departedEscape.tick(.025f);departedEscape.disconnect(departedWinner);
    check("a disconnected lake escape remains a completed team achievement",departedEscape.escapedCookies()==1&&departedEscape.fighting()&&departedEscape.connectedCount()==2);
    departedEscape.phaseLeft=.025f;departedEscape.tick(.025f);
    check("remaining-cookie timeout still awards victory after an escaped player leaves",departedEscape.phase==CHRISTMAS_INTERMISSION&&departedEscape.roundWinner==0&&departedEscape.liveCookies()==0);
    advance(departedEscape,6.1f);
    check("the next Santa clears departed escapes so they cannot win a later turn",departedEscape.stage==CHRISTMAS_HUNT&&departedEscape.escapedCookies()==0&&departedEscape.find(departedWinner)->status==CHRISTMAS_ELIMINATED);
    auto noEscape=siegeState();noEscape.phaseLeft=.025f;noEscape.tick(.025f);noEscape.phaseLeft=.025f;noEscape.tick(.025f);
    check("kingdom timeout with no escape awards Santa the round",noEscape.roundWinner==1&&noEscape.liveCookies()==0);

    std::vector<int> churnRoster;for(int id=1;id<=16;++id)churnRoster.push_back(id);
    auto churn=make(churnRoster);const int retiredSanta=churn.santaId;churn.endTurn();advance(churn,6.1f);
    const int retainedSanta=churn.santaId;churn.find(retainedSanta)->score=27;churn.disconnect(retiredSanta);churn.seq=1;ChristmasState churnRead;
    christmasDecode(christmasEncode(churn),churn.epoch,churnRead);const int oldCursor=churn.nextTurn;churn.lastSnowHit=retiredSanta;
    check("a seventeenth historical identity can use a departed player's roster slot",churn.admit(17)&&churn.players.size()==16&&churn.order.size()==16&&!churn.find(retiredSanta)&&churn.find(17));
    check("reclaiming a served prefix preserves the current Santa and fair queue",churn.santaId==retainedSanta&&churn.find(retainedSanta)->score==27&&churn.find(retainedSanta)->served&&churn.nextTurn==oldCursor-1&&churn.lastSnowHit==-1);
    churn.seq=2;check("clients accept a bounded roster retirement without rolling back rotation",christmasDecode(christmasEncode(churn),churn.epoch,churnRead)&&!churnRead.find(retiredSanta)&&churnRead.find(17));
    auto badCursor=churn;badCursor.seq=3;--badCursor.nextTurn;
    check("queue retirement cannot conceal an unexplained rotation cursor rollback",!christmasDecode(christmasEncode(badCursor),churn.epoch,churnRead)&&churnRead.seq==2);
    bool churnBounded=true;for(int newcomer=18;newcomer<=64;++newcomer){int leavingId=-1;for(const auto& p:churn.players)if(p.id!=churn.santaId&&p.connected){leavingId=p.id;break;}churn.disconnect(leavingId);churnBounded&=churn.admit(newcomer)&&churn.players.size()==16&&churn.order.size()==16;++churn.seq;churnBounded&=christmasDecode(christmasEncode(churn),churn.epoch,churnRead);}
    check("repeated join and leave cycles cannot exhaust or grow the campaign roster",churnBounded&&churn.find(retainedSanta)&&churn.find(retainedSanta)->score==27);
    auto escapedChurn=make(churnRoster);advance(escapedChurn,8.1f);escapedChurn.phaseLeft=.025f;escapedChurn.tick(.025f);advance(escapedChurn,8.1f);escapedChurn.phaseLeft=.025f;escapedChurn.tick(.025f);
    const int savedEscape=cookie(escapedChurn);int departedOther=-1;for(const auto& p:escapedChurn.players)if(p.id!=escapedChurn.santaId&&p.id!=savedEscape){departedOther=p.id;break;}
    escapedChurn.pose(savedEscape,{0,0,960});escapedChurn.tick(.025f);escapedChurn.disconnect(savedEscape);escapedChurn.disconnect(departedOther);
    check("roster reclamation retains a departed current-round escape over other records",escapedChurn.admit(17)&&escapedChurn.find(savedEscape)&&!escapedChurn.find(departedOther)&&escapedChurn.escapedCookies()==1);
    escapedChurn.endTurn(0);advance(escapedChurn,6.1f);
    check("completed prior-round escapes become reclaimable without leaking victory",escapedChurn.admit(18)&&!escapedChurn.find(savedEscape)&&escapedChurn.escapedCookies()==0&&escapedChurn.roundWinner==-1);
    auto departedTeam=make(churnRoster);advance(departedTeam,8.1f);departedTeam.phaseLeft=.025f;departedTeam.tick(.025f);advance(departedTeam,8.1f);departedTeam.phaseLeft=.025f;departedTeam.tick(.025f);
    const int remainingHost=departedTeam.santaId,wonTurn=departedTeam.turn;departedTeam.find(remainingHost)->score=42;
    for(const auto& p:departedTeam.players)if(p.id!=remainingHost)departedTeam.pose(p.id,{0,0,960});departedTeam.tick(.025f);
    for(const auto& p:departedTeam.players)if(p.id!=remainingHost)departedTeam.disconnect(p.id);
    departedTeam.seq=1;ChristmasState departedTeamRead;
    check("a full escaped team may depart with the round result committed",departedTeam.phase==CHRISTMAS_INTERMISSION&&departedTeam.roundWinner==0&&departedTeam.escapedCookies()==15&&departedTeam.connectedCount()==1&&departedTeam.paused&&christmasDecode(christmasEncode(departedTeam),departedTeam.epoch,departedTeamRead));
    check("a newcomer can replace a departed escape after the result is committed",departedTeam.admit(17)&&departedTeam.players.size()==16&&departedTeam.order.size()==16&&departedTeam.roundWinner==0&&departedTeam.find(remainingHost)->score==42);
    departedTeam.seq=2;
    check("clients accept post-result escape retirement without changing the winner",christmasDecode(christmasEncode(departedTeam),departedTeam.epoch,departedTeamRead)&&departedTeamRead.find(17)&&departedTeamRead.roundWinner==0);
    advance(departedTeam,6.1f);departedTeam.seq=3;
    check("a new teammate releases the paused result and starts the next Santa turn",!departedTeam.paused&&departedTeam.turn==wonTurn+1&&departedTeam.stage==CHRISTMAS_HUNT&&departedTeam.phase==CHRISTMAS_PREPARATION&&departedTeam.santaId==17&&christmasDecode(christmasEncode(departedTeam),departedTeam.epoch,departedTeamRead));
    int freeSlot=-1;for(const auto& p:churn.players)if(p.id!=retainedSanta){freeSlot=p.id;break;}churn.disconnect(freeSlot);
    check("an evicted identity restarts above its retained PvP life",churn.admit(retiredSanta,37)&&churn.find(retiredSanta)->life==38&&churn.find(retiredSanta)->score==0);
    auto* retained=churn.find(retiredSanta);retained->score=19;retained->lastRequest=812;retained->served=true;churn.disconnect(retiredSanta);churn.admit(retiredSanta,38);
    check("a retained reconnect preserves earned score consumed inputs and served status",churn.find(retiredSanta)->score==19&&churn.find(retiredSanta)->lastRequest==812&&churn.find(retiredSanta)->served&&churn.find(retiredSanta)->life==39);
    auto projectileChurn=make(churnRoster);advance(projectileChurn,8.1f);const int projectileDeparted=cookie(projectileChurn);int otherDeparted=-1;
    for(const auto& p:projectileChurn.players)if(p.id!=projectileChurn.santaId&&p.id!=projectileDeparted){otherDeparted=p.id;break;}
    check("a genuinely full live campaign rejects an extra participant atomically",!projectileChurn.admit(17)&&projectileChurn.players.size()==16&&projectileChurn.order.size()==16);
    projectileChurn.throwSnow(projectileDeparted,1,projectileChurn.find(projectileDeparted)->pos+Vec3(0,1.3f,0),{0,1,0});projectileChurn.disconnect(projectileDeparted);projectileChurn.disconnect(otherDeparted);
    check("retirement keeps in-flight projectile owners until their references expire",projectileChurn.admit(17)&&projectileChurn.find(projectileDeparted)&&!projectileChurn.find(otherDeparted)&&projectileChurn.balls.size()==1);

    // Reproduce asynchronous combinations rather than mirroring individual
    // branches: joins, deaths, freezes, results and phase boundaries followed
    // immediately by both a fresh decoder and an existing client's decoder.
    bool sequenceInvariant=true;int sequenceSteps=0;
    for(unsigned scenario=1;scenario<=12&&sequenceInvariant;++scenario){
        ChristmasState randomState,randomRead;unsigned randomSeed=scenario;std::map<int,int> knownLives;
        randomState.reset(500+scenario,scenario);randomState.start({1,2,3,4});
        for(int step=0;step<300&&sequenceInvariant;++step){
            randomSeed=hashU(randomSeed+0x9e3779b9u);const int id=1+randomSeed%24,action=(randomSeed>>8)%12;const auto* participant=randomState.find(id);
            switch(action){
                case 0:randomState.tick(.25f);break;
                case 1:randomState.disconnect(id);break;
                case 2:randomState.admit(id,knownLives[id]);break;
                case 3:randomState.fatal(id,randomState.santaId);break;
                case 4:if(randomState.phase==CHRISTMAS_ACTIVE||randomState.phase==CHRISTMAS_PREPARATION||randomState.phase==CHRISTMAS_INTERMISSION){if(randomState.prepLeft>0)randomState.prepLeft=.025f;else randomState.phaseLeft=.025f;}randomState.tick(.025f);break;
                case 5:randomState.pose(id,(randomSeed&1)?christmasHouseSpawn(id):Vec3(0,0,randomState.stage==CHRISTMAS_KINGDOM?960:-100));break;
                case 6:if(participant)randomState.throwSnow(id,participant->lastRequest+1,participant->pos+Vec3(0,1.3f,0),{0,1,0});break;
                case 7:if(participant)randomState.useAbility(id,participant->lastRequest+1,2+((randomSeed>>16)&1));break;
                case 8:randomState.refillSnow(id);break;
                case 9:if((randomSeed&7)==0)randomState.endTurn((randomSeed>>16)%2);else randomState.tick(.1f);break;
                case 10:if((randomSeed&31)==0){randomState.finish();randomState.reset(randomState.epoch+100,randomSeed);randomState.start({1,2,3,4});randomRead=ChristmasState();knownLives.clear();}break;
                case 11:randomState.pose(id,{float(int((randomSeed>>16)%301)-150),0,float(int((randomSeed>>2)%1101)-550)});break;
            }
            for(const auto& p:randomState.players)knownLives[p.id]=p.life;
            ++randomState.seq;++sequenceSteps;ChristmasState freshRead;const auto current=christmasEncode(randomState);
            sequenceInvariant=randomState.players.size()<=16&&randomState.order.size()<=16&&current.size()<=14000&&christmasDecode(current,randomState.epoch,freshRead)&&christmasDecode(current,randomState.epoch,randomRead);
            if(!sequenceInvariant)logLine("[christmas] invariant scenario=%u step=%d action=%d id=%d stage=%d phase=%d turn=%d cycle=%d connected=%d",scenario,step,action,id,randomState.stage,randomState.phase,randomState.turn,randomState.cycle,randomState.connectedCount());
        }
    }
    check("3600 seeded lifecycle operations retain valid bounded incremental snapshots",sequenceInvariant&&sequenceSteps==3600);

    // Exercise full clocks through repeated respawning Sieges and fair roles.
    for(int count:{2,4,8}){
        std::vector<int> roster;for(int id=1;id<=count;++id)roster.push_back(id);
        auto repeat=make(roster);ChristmasState observer;bool ok=true;std::set<int> served;
        auto until=[&](const std::function<bool()>& pending){int n=0;while(pending()&&n++<24000)repeat.tick(.025f);ok&=!pending();};
        auto publish=[&](){++repeat.seq;ok&=christmasDecode(christmasEncode(repeat),repeat.epoch,observer);};
        for(int round=0;round<count*6&&ok;++round){
            const int santa=repeat.santaId,ck=cookie(repeat);ok&=served.insert(santa).second;publish();
            until([&](){return repeat.stage==CHRISTMAS_HUNT||repeat.prepLeft>0;});
            for(int fight=0;fight<std::min(3,repeat.cookieGoal()-1);++fight){
                const int sl=repeat.find(santa)->life,cl=repeat.find(ck)->life,ss=repeat.find(santa)->score,cs=repeat.find(ck)->score;
                ok&=repeat.fatal(santa,ck)&&repeat.fatal(ck,santa);publish();
                ok&=repeat.fighting()&&repeat.roundWinner==-1;advance(repeat,2.1f);publish();
                ok&=repeat.find(santa)->life==sl+1&&repeat.find(ck)->life==cl+1&&repeat.find(santa)->score==ss+10&&repeat.find(ck)->score==cs+50&&christmasHouseContains(repeat.find(ck)->pos)&&!christmasHouseContains(repeat.find(santa)->pos);
            }
            until([&](){return repeat.stage==CHRISTMAS_SIEGE;});publish();
            for(int id:roster)if(id!=santa)repeat.pose(id,{0,0,960});repeat.tick(.025f);publish();
            ok&=repeat.phase==CHRISTMAS_INTERMISSION&&repeat.roundWinner==0;
            until([&](){return repeat.phase==CHRISTMAS_INTERMISSION;});publish();
            if((round+1)%count==0){ok&=served.size()==size_t(count);served.clear();}
        }
        check(count==2?"two players complete six full cycles with repeated Siege respawns":count==4?"four players complete six full cycles with repeated Siege respawns":"eight players complete six full cycles with repeated Siege respawns",ok);
    }

    auto skippedRetirement=make(churnRoster);advance(skippedRetirement,8.1f);
    const int reappearing=cookie(skippedRetirement);int replacement=-1;for(const auto& p:skippedRetirement.players)if(p.id!=skippedRetirement.santaId&&p.id!=reappearing){replacement=p.id;break;}
    skippedRetirement.pose(reappearing,CHRISTMAS_SHELTERS[0]);skippedRetirement.tick(.025f);const int priorLife=skippedRetirement.find(reappearing)->life;
    skippedRetirement.seq=1;ChristmasState missedRemoval;christmasDecode(christmasEncode(skippedRetirement),71,missedRemoval);
    skippedRetirement.disconnect(reappearing);skippedRetirement.admit(17);skippedRetirement.disconnect(replacement);skippedRetirement.admit(reappearing,priorLife);skippedRetirement.seq=4;
    check("a client missing retirement accepts the returning identity without freezing CX",christmasDecode(christmasEncode(skippedRetirement),71,missedRemoval)&&missedRemoval.find(reappearing)->life==priorLife+1&&missedRemoval.find(reappearing)->score==0);
    const int reappearedAdmission=skippedRetirement.find(reappearing)->admission;
    skippedRetirement.find(reappearing)->score=18;skippedRetirement.find(reappearing)->lastRequest=57;skippedRetirement.disconnect(reappearing);skippedRetirement.admit(reappearing);skippedRetirement.seq=5;
    check("retained reconnects preserve their admission and accumulated replay counters",skippedRetirement.find(reappearing)->admission==reappearedAdmission&&skippedRetirement.find(reappearing)->score==18&&skippedRetirement.find(reappearing)->lastRequest==57&&christmasDecode(christmasEncode(skippedRetirement),71,missedRemoval));
    auto rollback=skippedRetirement;rollback.seq=6;++rollback.find(reappearing)->life;rollback.find(reappearing)->score=0;rollback.find(reappearing)->lastRequest=0;
    check("ordinary new lives cannot disguise score or input counter rollback",!christmasDecode(christmasEncode(rollback),71,missedRemoval)&&missedRemoval.find(reappearing)->score==18&&missedRemoval.find(reappearing)->lastRequest==57);
    rollback=skippedRetirement;rollback.seq=6;--rollback.find(reappearing)->admission;
    check("an older roster admission cannot replace a rejoined identity",!christmasDecode(christmasEncode(rollback),71,missedRemoval));
    rollback=skippedRetirement;rollback.seq=6;rollback.find(reappearing)->admission=++rollback.event;
    check("a new admission requires a genuinely newer player life",!christmasDecode(christmasEncode(rollback),71,missedRemoval));
    auto prefixReturn=make(churnRoster);const int formerSanta=prefixReturn.santaId;prefixReturn.endTurn(1);advance(prefixReturn,6.1f);
    prefixReturn.seq=1;ChristmasState prefixObserver;christmasDecode(christmasEncode(prefixReturn),71,prefixObserver);const int prefixLife=prefixReturn.find(formerSanta)->life,previousCursor=prefixReturn.nextTurn;
    prefixReturn.disconnect(formerSanta);prefixReturn.admit(17);int nextRetired=-1;for(const auto& p:prefixReturn.players)if(p.id!=prefixReturn.santaId&&p.id!=17){nextRetired=p.id;break;}
    prefixReturn.disconnect(nextRetired);prefixReturn.admit(formerSanta,prefixLife);prefixReturn.seq=4;
    check("a retired and rejoined served prefix can move to the back between snapshots",prefixReturn.nextTurn==previousCursor-1&&prefixReturn.order.back()==formerSanta&&!prefixReturn.find(formerSanta)->served&&christmasDecode(christmasEncode(prefixReturn),71,prefixObserver)&&prefixObserver.nextTurn==prefixReturn.nextTurn);

    auto wire=make({1,2,3});advance(wire,8.1f);wire.seq=1;wire.players[0].lastRequest=47;ChristmasState decoded;
    const auto packet=christmasEncode(wire);
    check("full multiplayer state round-trips rotation roles and transforms",christmasDecode(packet,71,decoded)&&decoded.order==wire.order&&decoded.santaId==wire.santaId&&decoded.phase==wire.phase&&length(decoded.sleighPos-wire.sleighPos)<.002f);
    check("rejoining owners receive their last accepted request serial",decoded.players[0].lastRequest==47);
    check("duplicate network snapshots are rejected",!christmasDecode(packet,71,decoded));
    check("previous-match packets cannot enter the current rotation",!christmasDecode(packet,72,decoded));
    check("trailing snapshot data is rejected",!christmasDecode(packet+" garbage",71,decoded));
    auto invalid=[&](ChristmasState bad){bad.seq=2;const int old=decoded.seq;const auto count=decoded.players.size();return !christmasDecode(christmasEncode(bad),71,decoded)&&decoded.seq==old&&decoded.players.size()==count;};
    auto bad=wire;bad.players[1].id=bad.players[0].id;check("duplicate player identifiers are rejected atomically",invalid(bad));
    bad=wire;bad.players[1].admission=bad.players[0].admission;check("duplicate roster admission serials are rejected atomically",invalid(bad));
    bad=wire;bad.players[0].admission=0;check("uninitialized roster admissions are rejected atomically",invalid(bad));
    bad=wire;bad.players[0].admission=wire.event+1;check("future admissions cannot exceed the authoritative event serial",invalid(bad));
    bad=wire;bad.order[1]=bad.order[0];check("duplicate Santa turns are rejected",invalid(bad));
    bad=wire;bad.sleighPos.y=100;check("forged aircraft altitude is rejected",invalid(bad));
    bad=wire;bad.sleighPos.z=CHRISTMAS_FLIGHT_HALF_Z+1;check("snapshots reject aircraft outside the extended flight corridor",invalid(bad));
    bad=wire;bad.players[0].pos.z=CHRISTMAS_WORLD_HALF_Z+1;check("snapshots reject players outside the extended map",invalid(bad));
    bad=wire;bad.players[0].snowballs=99;check("unbounded snowball inventories are rejected",invalid(bad));
    bad=wire;bad.blur=100;check("unbounded screen impairment is rejected",invalid(bad));
    bad=wire;bad.players[0].guardHealth=500;check("forged icing health is rejected atomically",invalid(bad));
    bad=wire;bad.players[0].rushLeft=500;check("unbounded movement boosts are rejected atomically",invalid(bad));
    bad=wire;bad.santaFreeze=500;check("unbounded weapon freeze is rejected atomically",invalid(bad));
    bad=wire;bad.stage=3;check("unknown campaign stages are rejected atomically",invalid(bad));
    bad=wire;bad.santaHealth=1001;check("Santa health is bounded to the configured thousand health",invalid(bad));
    bad=wire;bad.prepLeft=8;check("siege preparation cannot appear during Hunt",invalid(bad));
    bad=wire;bad.players[0].cookieOwned=1;bad.players[0].cookieMag[0]=11;check("weapon magazines use real gun capacities in network validation",invalid(bad));
    bad=wire;bad.players[0].cookieReserve[1]=1;check("unowned weapons cannot carry ammunition",invalid(bad));
    bad=wire;bad.players[0].cookieOwned=2;bad.players[0].cookieReserve[1]=81;check("weapon-specific reserve limits reject unlimited ammunition",invalid(bad));
    bad=wire;bad.players[0].materials=10;check("house materials remain bounded against duplicated supplies",invalid(bad));
    bad=wire;bad.players[0].lastRequest=10000001;check("mode input serials remain within their replay guard bounds",invalid(bad));
    bad=wire;bad.players[0].lastRequest=46;check("snapshots cannot roll back a consumed mode input serial",invalid(bad));
    bad=wire;bad.players[0].pos.x=std::numeric_limits<float>::infinity();check("infinite player geometry is rejected",invalid(bad));
    bad=wire;bad.sleighVel={100,0,0};check("unbounded sleigh velocity is rejected",invalid(bad));
    bad=wire;bad.phase=CHRISTMAS_ACTIVE;bad.winner=wire.players[0].id;check("an unfinished rotation cannot announce a winner",invalid(bad));
    wire.seq=2;wire.players[0].score=10;check("new valid scores apply",christmasDecode(christmasEncode(wire),71,decoded)&&decoded.players[0].score==10);
    bad=wire;bad.seq=3;bad.players[0].score=0;check("a later snapshot cannot roll back earned points",!christmasDecode(christmasEncode(bad),71,decoded));
    auto phaseWire=siegeState();phaseWire.seq=20;ChristmasState phaseRead;
    check("grounded siege snapshots preserve stage and life metadata",christmasDecode(christmasEncode(phaseWire),71,phaseRead)&&phaseRead.stage==CHRISTMAS_SIEGE&&phaseRead.stageSerial==2&&phaseRead.find(cookie(phaseWire))->teleportSerial==1);
    auto phaseBad=phaseWire;phaseBad.seq=21;phaseBad.stageSerial=1;
    check("newer packets cannot roll back stage serials",!christmasDecode(christmasEncode(phaseBad),71,phaseRead));
    phaseBad=phaseWire;phaseBad.seq=21;phaseBad.find(cookie(phaseBad))->teleportSerial=0;
    check("newer packets cannot undo a completed player teleport",!christmasDecode(christmasEncode(phaseBad),71,phaseRead));
    phaseWire.phaseLeft=.025f;phaseWire.tick(.025f);phaseWire.seq=21;
    check("kingdom stage changes preserve grounded state through the wire",christmasDecode(christmasEncode(phaseWire),71,phaseRead)&&phaseRead.stage==CHRISTMAS_KINGDOM);
    phaseBad=phaseWire;phaseBad.seq=22;phaseBad.find(cookie(phaseBad))->cookieGun=1;phaseBad.find(cookie(phaseBad))->cookieOwned=1;
    check("kingdom snapshots reject firearms left behind after phase transition",!christmasDecode(christmasEncode(phaseBad),71,phaseRead));
    std::vector<int> maximumRoster;for(int i=1;i<=CHRISTMAS_MAX_PLAYERS;i++)maximumRoster.push_back(100000-i);
    auto maximum=make(maximumRoster);advance(maximum,8.1f);maximum.phaseLeft=.025f;maximum.tick(.025f);maximum.prepLeft=0;
    for(auto& p:maximum.players){p.cookieGun=3;p.cookieOwned=7;p.cookieMag[0]=10;p.cookieMag[1]=16;p.cookieMag[2]=4;p.cookieReserve[0]=60;p.cookieReserve[1]=80;p.cookieReserve[2]=32;p.lootMask=63;p.gunFrom={-149,64,-584};p.gunTo={149,64,1059};p.gunShot=9999999;p.gunHit=1;p.materials=9;p.houseSupplyMask=7;}
    const int projectileOwner=cookie(maximum);
    for(int i=0;i<CHRISTMAS_MAX_SNOWBALLS;i++){ChristmasSnowball b;b.id=i+1;b.owner=projectileOwner;b.life=maximum.find(projectileOwner)->life;b.pos={-149,64,-584};b.vel={40,40,40};b.age=3;maximum.balls.push_back(b);}
    for(int i=0;i<CHRISTMAS_MAX_MARSHMALLOWS;i++){ChristmasMarshmallow b;b.id=i+1;b.owner=projectileOwner;b.life=maximum.find(projectileOwner)->life;b.stageSerial=maximum.stageSerial;b.pos={-149,64,-584};b.vel={30,30,30};b.age=3.9f;maximum.marshmallows.push_back(b);}
    maximum.seq=1;ChristmasState maximumRead;const auto maximumPacket=christmasEncode(maximum);
    check("sixteen inventories and both full projectile pools fit the bounded snapshot",maximumPacket.size()<=14000&&christmasDecode(maximumPacket,71,maximumRead)&&maximumRead.players.size()==16&&maximumRead.balls.size()==32&&maximumRead.marshmallows.size()==8);
    auto marshBad=maximum;marshBad.seq=2;marshBad.marshmallows[1].id=marshBad.marshmallows[0].id;
    check("duplicate marshmallow projectiles are rejected atomically",!christmasDecode(christmasEncode(marshBad),71,maximumRead));
    marshBad=maximum;marshBad.seq=2;--marshBad.marshmallows[0].stageSerial;
    check("marshmallow projectiles cannot survive an old campaign stage",!christmasDecode(christmasEncode(marshBad),71,maximumRead));
    marshBad=maximum;marshBad.seq=2;marshBad.marshmallows[0].vel={61,0,0};
    check("marshmallow speeds are bounded independently of snowballs",!christmasDecode(christmasEncode(marshBad),71,maximumRead));
    auto ended=make({1,2});ended.find(1)->score=30;ended.finish();ended.seq=1;ChristmasState endRead;
    check("final overall winner and scores survive the wire codec",christmasDecode(christmasEncode(ended),71,endRead)&&endRead.phase==CHRISTMAS_FINISHED&&endRead.winner==1);
    auto empty=make();const auto beforeClock=empty.clock;empty.tick(std::numeric_limits<float>::quiet_NaN());empty.tick(-1);
    check("invalid frame durations cannot corrupt the campaign clock",empty.clock==beforeClock);
    logLine("[christmas] ---- %d pass, %d fail ----",passed,failed);return failed;
}
