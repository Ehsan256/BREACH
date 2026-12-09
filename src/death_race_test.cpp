#include "game.h"
#include "mapdef.h"
#include "models.h"
#include "death_race_cockpit.h"
#include <cmath>
#include <limits>
#include <memory>

int runDeathRaceTests(){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[death-race] %s %s",ok?"PASS":"FAIL",label);};
    std::vector<DeathRaceActor> actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};
    DeathRaceState s;s.reset(10);s.roster(actors);std::array<DeathRaceInput,2> inputs;
    check("four players receive unique front/rear seats",s.cars[0].driver==1&&s.cars[0].gunner==2&&s.cars[1].driver==3&&s.cars[1].gunner==4);
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));i++)s.tick(.02f,actors,inputs);};
    advance(5.1f);check("countdown enters racing once both teams exist",s.phase==DR_RACING);
    inputs[0].throttle=1;advance(1);check("driver acceleration actually moves the car",s.cars[0].speed>5&&length(s.cars[0].vel)>4);
    const float speed=s.cars[0].speed;check("F atomically exchanges both roles without stopping",s.swap(2)&&s.roleOf(2)==DR_DRIVER&&s.roleOf(1)==DR_GUNNER&&s.cars[0].speed==speed&&!s.swap(1));
    advance(.5f);actors[1].alive=false;const Vec3 stopped=s.cars[0].pos;advance(.3f);check("dead driver disables car and living gunner cannot swap",s.cars[0].speed==0&&length(s.cars[0].pos-stopped)<.001f&&!s.swap(1)&&s.cars[0].driver==2);
    actors[1].alive=true;actors[1].life++;advance(.4f);check("same driver's respawn restores control",s.cars[0].driver==2&&s.cars[0].speed>0);
    actors[0].alive=false;advance(.2f);check("gunner death leaves the driver in control",s.cars[0].speed>0&&s.cars[0].gunner==1);
    actors[0].connected=false;s.roster(actors);check("three players make one car solo",s.solo(0)&&!s.solo(1));
    actors[1].connected=false;s.roster(actors);check("empty car has no stale owner",s.cars[0].driver==0&&s.cars[0].gunner==0);
    s.reset(11);actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};s.roster(actors);s.phase=DR_RACING;
    check("damage lowers vehicle health and rejects invalid values",s.damage(0,100,3)&&s.cars[0].health==1300&&!s.damage(0,std::numeric_limits<float>::quiet_NaN(),3));
    check("vehicle destruction occurs once",s.damage(0,1500,3)&&s.cars[0].destructions==1&&s.cars[0].respawn==6&&!s.damage(0,10,3));
    inputs={};advance(6.1f);check("wreck respawns with armor and short protection",s.cars[0].health==s.config.health&&s.cars[0].respawn==0&&s.cars[0].protect>0&&!s.damage(0,10,3));
    auto wire=deathRaceEncode(s);DeathRaceState decoded;
    check("bounded snapshot roundtrip carries cars, roles, health and gates",wire.size()<1400&&deathRaceDecode(wire,decoded)&&decoded.cars[0].driver==1&&decoded.cars[0].destructions==1&&decoded.phase==s.phase);
    auto duplicate=s;duplicate.cars[1].driver=1;check("duplicate occupants and trailing data are rejected",!deathRaceDecode(deathRaceEncode(duplicate),decoded)&&!deathRaceDecode(wire+" garbage",decoded));
    DeathRaceConfig config;std::string error;check("bounded tuning rejects unknown and malformed settings",deathRaceParseConfig("{\"laps\":3,\"topSpeed\":900}",config,&error)&&config.laps==3&&config.topSpeed==40&&!deathRaceParseConfig("{\"typo\":5}",config)&&!deathRaceParseConfig("{\"laps\":\"oops\"}",config));
    s.reset(20);s.phase=DR_RACING;s.roster(actors);inputs={};
    auto crossGate=[&](int team,int index){auto point=deathRaceTrackAt(index*deathRaceTrackLength()/DEATH_RACE_GATES);auto& c=s.cars[team];c.pos=point.pos-point.tangent*.25f+Vec3(-point.tangent.z,0,point.tangent.x)*(team?2.6f:-2.6f);c.yaw=std::atan2(-point.tangent.x,-point.tangent.z);c.speed=15;c.vel=point.tangent*15;s.tick(.05f,actors,inputs);};
    crossGate(0,8);check("skipping directly to a distant gate cannot award progress",s.cars[0].passed==0);
    for(int gate=1;gate<=s.config.laps*DEATH_RACE_GATES;gate++)crossGate(0,gate%DEATH_RACE_GATES);
    check("all ordered checkpoints and both laps produce a finish",s.phase==DR_FINISHED&&s.winner==0&&s.cars[0].passed==40);
    s.reset(21);s.phase=DR_RACING;s.roster(actors);s.cars[1].passed=3;s.recover(1,false);s.time=s.config.seconds-.01f;s.tick(.02f,actors,inputs);
    check("deadline awards greatest validated race progress",s.phase==DR_FINISHED&&s.winner==1);
    s.reset(22);s.phase=DR_RACING;s.roster(actors);actors[0].connected=actors[1].connected=false;advance(15.1f);check("team disconnect produces a graceful forfeit",s.phase==DR_FINISHED&&s.winner==1);
    auto carAt=[&](float d){DeathRaceCar c;const auto road=deathRaceTrackAt(d);c.pos=road.pos;c.yaw=std::atan2(-road.tangent.x,-road.tangent.z);c.speed=15;c.vel=road.tangent*15;return c;};
    DeathRaceConfig cfg;auto normal=carAt(300),boost=normal;DeathRaceInput pedal;pedal.throttle=1;
    for(int i=0;i<100;++i){deathRaceDrive(normal,pedal,.02f,cfg);pedal.nitro=true;deathRaceDrive(boost,pedal,.02f,cfg);pedal.nitro=false;}
    check("nitro gives real acceleration while spending bounded charge",boost.speed>normal.speed+4&&boost.nitro<15&&boost.nitro>=0&&boost.speed<=48);
    pedal.nitro=true;for(int i=0;i<160;++i)deathRaceDrive(boost,pedal,.02f,cfg);
    check("holding nitro cannot sustain an unlimited boost",!boost.boosting&&boost.nitro<15&&boost.speed<cfg.topSpeed+1);
    auto idle=carAt(300);idle.speed=0;idle.vel={};idle.nitro=0;DeathRaceInput spin;spin.brake=true;spin.steer=1;
    for(int i=0;i<200;++i)deathRaceDrive(idle,spin,.02f,cfg);
    check("stationary steering and handbrake cannot farm charge",idle.nitro==0&&!idle.drifting);
    auto drift=carAt(300);drift.speed=25;drift.vel=deathRaceTrackAt(300).tangent*25;drift.nitro=10;DeathRaceInput slide;slide.throttle=1;slide.steer=.35f;slide.brake=true;
    for(int i=0;i<50;++i)deathRaceDrive(drift,slide,.02f,cfg);
    check("controlled drift slides the rear and charges faster than cruising",drift.drifting&&std::fabs(drift.slip)>.08f&&drift.nitro>10+cfg.driveCharge*2);
    s.cars[0]=drift;s.cars[0].driver=1;s.cars[0].gunner=0;s.cars[1].driver=3;s.cars[1].gunner=4;
    check("snapshot carries nitro and effective host tuning",deathRaceDecode(deathRaceEncode(s),decoded)&&std::fabs(decoded.cars[0].nitro-drift.nitro)<.01f&&decoded.config.driftCharge==cfg.driftCharge);
    s.reset(30);s.phase=DR_RACING;actors={{1,0,1,true,true},{2,0,1,true,true},{3,1,1,true,true},{4,1,1,true,true}};s.roster(actors);
    const float reward=s.cars[1].nitro;for(int i=0;i<4;++i)s.damage(0,40,3,DR_TIRE_FL);
    check("rifle-sized hits progressively puncture only the targeted tire",s.cars[0].tires[0]==0&&s.cars[0].tires[1]==cfg.tireHealth&&s.cars[0].health>cfg.health-40&&s.cars[1].nitro==reward+cfg.tireReward);
    s.damage(0,40,3,DR_TIRE_FL);check("already punctured tire cannot farm nitro rewards",s.cars[1].nitro==reward+cfg.tireReward);
    normal=carAt(300);auto damaged=normal;damaged.tires[0]=damaged.tires[2]=0;pedal.nitro=false;
    for(int i=0;i<80;++i){deathRaceDrive(normal,pedal,.02f,cfg);deathRaceDrive(damaged,pedal,.02f,cfg);}
    check("punctured tires reduce speed and pull toward the damaged side",damaged.speed<normal.speed-1&&std::fabs(damaged.yaw-normal.yaw)>.04f);
    s.damage(0,100,3,DR_REAR);check("body zones record damage independently of tire health",s.cars[0].zones[DR_REAR]<cfg.zoneHealth&&s.cars[0].zones[DR_FRONT]==cfg.zoneHealth);
    s.cars[0]=carAt(300);s.cars[0].driver=1;s.cars[0].gunner=2;s.cars[0].speed=32;s.cars[0].vel=deathRaceTrackAt(300).tangent*32;s.cars[0].passed=2;inputs={};
    s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
    const float crashed=s.cars[0].health;const int impacts=s.cars[0].impactEvent;
    check("hard obstacle collision damages a zone and starts a recoverable rollover",crashed<cfg.health&&s.cars[0].zones[DR_FRONT]<cfg.zoneHealth&&s.cars[0].rollover>0&&impacts==1);
    for(int i=0;i<60;++i)s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
    wire=deathRaceEncode(s);check("upside-down state and component health fit one UDP snapshot",wire.size()<1400&&deathRaceDecode(wire,decoded)&&std::fabs(decoded.cars[0].roll)>2&&decoded.cars[0].zones[DR_FRONT]<cfg.zoneHealth);
    advance(2);check("automatic recovery keeps health and gates without duplicate crash damage",s.cars[0].rollover==0&&std::fabs(s.cars[0].roll)<.01f&&s.cars[0].health==crashed&&s.cars[0].passed==2&&s.cars[0].impactEvent==impacts);
    s.cars[0]=carAt(300);s.cars[0].driver=1;s.cars[0].gunner=2;s.cars[0].speed=3;s.cars[0].vel=deathRaceTrackAt(300).tangent*3;s.tick(.02f,actors,inputs,[](const Vec3&,float){return true;});
    check("parking-speed obstacle contact is not a damaging crash",s.cars[0].health==cfg.health&&s.cars[0].rollover==0);
    s.cars[0].tires.fill(0);s.cars[0].zones.fill(0);s.recover(0,true);
    check("wreck recovery repairs all tires and armor zones",s.cars[0].tires[3]==cfg.tireHealth&&s.cars[0].zones[0]==cfg.zoneHealth);
    s.reset(31);s.phase=DR_RACING;s.roster(actors);const auto& loot=deathRacePickups();
    s.cars[0].pos=s.cars[1].pos=loot[0].pos;s.cars[0].nitro=s.cars[1].nitro=0;
    check("one shared pickup awards nitro once across competing teams",s.collect(0,0)&&!s.collect(1,0)&&s.cars[0].nitro==cfg.pickupNitro&&s.cars[1].nitro==0&&s.pickupTimers[0]==cfg.pickupSeconds);
    s.cars[0].pos=loot[1].pos;s.cars[0].health=600;s.cars[0].tires[2]=0;s.cars[0].zones[0]=100;
    check("repair pickup restores bounded hull health and the worst tire",s.collect(0,1)&&s.cars[0].health==600+cfg.repairHealth&&s.cars[0].tires[2]==cfg.tireHealth&&s.cars[0].zones[0]>100);
    s.cars[0].pos=loot[2].pos;const bool shield=s.collect(0,2);const float hp=s.cars[0].health;s.damage(0,100,3);
    check("temporary shield reduces incoming vehicle damage without invulnerability",shield&&std::fabs(hp-s.cars[0].health-100*(1-cfg.shieldReduction))<.01f&&s.cars[0].shield==cfg.shieldSeconds);
    s.cars[0].pos=deathRaceTrackAt(300).pos;s.cars[1].pos=deathRaceTrackAt(200).pos;inputs={};advance(cfg.shieldSeconds+.1f);const float unshielded=s.cars[0].health;s.damage(0,100,3);
    check("shield expires and normal damage resumes",s.cars[0].shield==0&&s.cars[0].health==unshielded-100);
    advance(cfg.pickupSeconds);s.cars[0].pos=loot[0].pos;s.cars[0].nitro=0;
    check("shared pickup reappears after its configured cooldown",s.pickupTimers[0]==0&&s.collect(0,0));
    check("pickup visibility and collection events survive snapshot roundtrip",deathRaceDecode(deathRaceEncode(s),decoded)&&decoded.pickupTimers[0]>0&&decoded.cars[0].pickupEvent==s.cars[0].pickupEvent&&decoded.cars[0].lastPickup==DR_NITRO);
    auto ice=deathRaceTrackAt(deathRaceTrackLength()*.25f),snow=deathRaceTrackAt(deathRaceTrackLength()*.37f);
    check("ice and snow hazards match their authored track positions",deathRaceSurface(ice.pos)==1&&deathRaceSurface(snow.pos+Vec3(-snow.tangent.z,0,snow.tangent.x)*4.6f)==2&&deathRaceSurface(snow.pos)==0);
    auto falling=carAt(300);falling.pos.y+=5;falling.vel.y=-7;falling.grounded=false;falling.nitro=0;DeathRaceConfig jumpConfig=cfg;jumpConfig.driveCharge=0;
    for(int i=0;i<45;++i)deathRaceDrive(falling,pedal,.02f,jumpConfig);
    const float jumpCharge=falling.nitro;const int landings=falling.landingEvent;
    check("traveling jump lands with a bounded nitro reward",falling.grounded&&landings==1&&jumpCharge>0&&jumpCharge<=cfg.jumpReward*1.5f);
    falling.pos.y+=5;falling.vel.y=-7;falling.grounded=false;for(int i=0;i<45;++i)deathRaceDrive(falling,pedal,.02f,jumpConfig);
    check("repeating a jump at the same checkpoint cannot farm nitro",falling.landingEvent==landings+1&&falling.nitro==jumpCharge);
    s.reset(32);check("new round clears shared pickup cooldowns",s.pickupTimers[0]==0&&s.pickupTimers[1]==0&&s.cars[0].pickupEvent==0);
    DeathRaceState stress;stress.reset(2147483647);stress.sequence=999999;stress.event=999999;stress.config.health=20000;
    for(const auto& setting:deathRaceTuning())stress.config.*setting.value=setting.maximum;
    for(int i=0;i<2;++i){auto& c=stress.cars[i];c.driver=999990+i*2;c.gunner=c.driver+1;c.health=20000;c.pos={-148,49.9f,-579.9f};c.vel={-48,-50,-48};c.wheels=99999;c.hitEvent=c.pickupEvent=c.landingEvent=c.impactEvent=999999;c.nitro=stress.config.nitroCapacity;c.tires.fill(stress.config.tireHealth);c.zones.fill(stress.config.zoneHealth);}
    stress.pickupTimers.fill(stress.config.pickupSeconds);wire=deathRaceEncode(stress);
    logLine("[death-race-wire] stressed snapshot %u bytes / 1400-byte payload limit",unsigned(wire.size()));
    check("complete state at tuning limits stays below the fragmentation budget",wire.size()<1400&&deathRaceDecode(wire,decoded));
    auto controlsCar=carAt(300);controlsCar.driverAlive=true;DeathRaceInput controls;controls.throttle=1;
    for(int i=0;i<20;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("accelerator pedal follows held throttle even at speed",controlsCar.acceleratorPedal>.99f&&controlsCar.brakePedal==0);
    controls.throttle=-1;for(int i=0;i<15;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("opposite throttle presses brake before selecting reverse",controlsCar.brakePedal>.99f&&controlsCar.acceleratorPedal<.01f&&controlsCar.speed>0);
    controls={};for(int i=0;i<20;++i)deathRaceDrive(controlsCar,controls,.02f,cfg);
    check("both pedals release smoothly after input ends",controlsCar.brakePedal<.001f&&controlsCar.acceleratorPedal<.001f);
    bool hinges=true;for(int i=0;i<2;++i){Vec3 rest=deathRacePedal(i,0).transformPoint({0,.25f,0}),pressed=deathRacePedal(i,1).transformPoint({0,.25f,0});hinges&=pressed.z<rest.z-.13f&&std::fabs(pressed.x-rest.x)<.001f;}
    check("independent pedal plates pivot away from the driver",hinges);
    const auto leftWheel=deathRaceSteering(-1).transformPoint({0,.245f,0}),rightWheel=deathRaceSteering(1).transformPoint({0,.245f,0});
    check("steering rim turns in both directions around its mounted column",leftWheel.x<-.65f&&rightWheel.x>-.25f);
    controlsCar.speed=-4;controlsCar.nitro=25;controlsCar.health=700;auto instruments=deathRaceInstruments(controlsCar,cfg);
    check("dashboard reads actual reverse speed nitro and armor",std::fabs(instruments.speed-14.4f)<.01f&&instruments.gear==-1&&instruments.rpm>=850&&instruments.nitro==.25f&&instruments.armor==.5f);
    controlsCar.speed=39;const auto fifth=deathRaceInstruments(controlsCar,cfg);controlsCar.speed=41;instruments=deathRaceInstruments(controlsCar,cfg);
    check("tachometer does not invent a sixth gear under nitro",fifth.gear==5&&instruments.gear==5&&instruments.rpm>fifth.rpm);
    controlsCar.respawn=1;instruments=deathRaceInstruments(controlsCar,cfg);check("disabled vehicles turn off ignition and tachometer",!instruments.powered&&instruments.rpm==0&&instruments.gear==0);
    stress.cars[0].acceleratorPedal=.47f;stress.cars[1].brakePedal=.83f;
    check("both pedal controls survive a complete network snapshot",deathRaceDecode(deathRaceEncode(stress),decoded)&&std::fabs(decoded.cars[0].acceleratorPedal-.47f)<.001f&&std::fabs(decoded.cars[1].brakePedal-.83f)<.001f);
    stress.cars[0].acceleratorPedal=2;check("snapshot rejects invalid pedal travel",!deathRaceDecode(deathRaceEncode(stress),decoded));
    auto sound=std::make_unique<Audio>();check("vehicle audio bank initializes without a sound device",sound->initOffline(false,false));
    bool audible=true;for(int id=SND_RACE_ENGINE;id<=SND_RACE_TIRE;++id){audible&=sound->variationCount((SoundId)id)>0;const auto& pcm=sound->variationData((SoundId)id,0);int peak=0;for(short sample:pcm)peak=std::max(peak,std::abs(int(sample)));audible&=peak>1000&&peak<32767;}
    check("engine nitro wind skid and tire cues contain bounded non-silent audio",audible);
    logLine("[death-race] %d passed %d failed",pass,fail);return fail;
}

int runDeathRaceGameTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[death-race-game] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const bool readOnly=prog::g_profReadOnly;prog::g_profReadOnly=true;
    auto fixture=std::make_unique<Game>();auto& g=*fixture;g.mapIndex=deathRaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;g.clearGameplayInput();
    check("appended map and mode preserve old identifiers",PVP_DEATH_RACE==17&&PVP_INFECTION==16&&deathRaceMapId()==mapDefCount()-1&&std::string(mapDef(deathRaceMapId()).key)=="death_race");
    check("race circuit supports only its authored vehicle mode",pvpRulesForMap(g.mapIndex)&&pvpRulesForMap(g.mapIndex)->supports(PVP_DEATH_RACE)&&!pvpRulesForMap(g.mapIndex)->supports(PVP_TDM));
    const bool started=g.pvpStart(PVP_DEATH_RACE);check("normal PvP lifecycle starts Death Race",started);
    if(!started){g_set=settings;prog::g_profReadOnly=readOnly;return fail;}
    const int me=g.pvpLocalId();g.pvpm.addPlayer(20,1,"RED DRIVER");g.pvpm.spawnNow(20,{});g.pvpm.addPlayer(21,1,"RED GUNNER");g.pvpm.spawnNow(21,{});g.deathRaceUpdate(.02f);g.race.phase=DR_RACING;
    check("solo driver paired driver and rear gunner can all fire",g.deathRaceCanFire(me)&&g.deathRaceCanFire(20)&&g.deathRaceCanFire(21));
    g.pvpm.addPlayer(22,0,"BLUE GUNNER");g.pvpm.spawnNow(22,{});g.deathRaceUpdate(0);g.meleeTimer=0;g.race.phase=DR_COUNTDOWN;g.melee();
    check("countdown still prevents driver shooting and melee",g.meleeTimer==0&&!g.deathRaceCanFire(me));g.race.phase=DR_RACING;
    int blocked=0;for(float d=0;d<deathRaceTrackLength();d+=3){const auto point=deathRaceTrackAt(d);for(float lane:{-2.6f,0.f,2.6f}){const Vec3 at=point.pos+Vec3(-point.tangent.z,0,point.tangent.x)*lane;
        if(g.circleBlocked(at.x,at.z,at.y+.65f,1.18f,1.1f,0)){if(blocked<12)logLine("[death-race-map] blocked at %.2f %.2f %.2f distance %.2f lane %.1f",at.x,at.y,at.z,d,lane);blocked++;}
    }}check("entire circuit has a clear physical driving corridor",blocked==0);
    DeathRaceState driving;DeathRaceConfig oneLap;oneLap.laps=1;driving.reset(99,oneLap);driving.phase=DR_RACING;
    const std::vector<DeathRaceActor> drivers={{1,0,1,true,true},{2,1,1,true,true}};driving.roster(drivers);
    int airFrames=0;float maximumStep=0;const float step=.02f;
    for(int i=0;i<15000&&driving.phase==DR_RACING;++i){
        auto& car=driving.cars[0];const auto road=deathRaceProject(car.pos),ahead=deathRaceTrackAt(road.distance+12+std::fabs(car.speed)*.3f);
        const Vec3 goal=ahead.pos+Vec3(-ahead.tangent.z,0,ahead.tangent.x)*-2.6f;
        const Vec3 direction=goal-car.pos;float error=std::atan2(-direction.x,-direction.z)-car.yaw;
        while(error>PI)error-=2*PI;while(error< -PI)error+=2*PI;
        std::array<DeathRaceInput,2> input;input[0].steer=clampf(-error*3,-1,1);
        const float desired=std::fabs(error)>.20f?16.f:28.f;input[0].throttle=car.speed<desired?1.f:0.f;
        const Vec3 before=car.pos;driving.tick(step,drivers,input,[&](const Vec3& p,float radius){return g.circleBlocked(p.x,p.z,p.y,radius,1.1f,0);});
        maximumStep=std::max(maximumStep,length(car.pos-before));airFrames+=!car.grounded;
    }
    logLine("[death-race-driving] gates=%d time=%.2f position=%.2f %.2f %.2f airFrames=%d maximumStep=%.3f",driving.cars[0].passed,driving.time,driving.cars[0].pos.x,driving.cars[0].pos.y,driving.cars[0].pos.z,airFrames,maximumStep);
    check("continuous driving completes all gates against actual map collision",driving.phase==DR_FINISHED&&driving.winner==0&&driving.cars[0].passed==20);
    check("ramps launch and land without position discontinuities",airFrames>0&&driving.cars[0].grounded&&maximumStep<1.5f);
    check("both circuit ramps trigger landing feedback and valid jump progress",driving.cars[0].landingEvent>=2&&driving.cars[0].jumpRewardGate>=0);
    check("all existing weapons remain selectable and utility gadgets stay disabled",g.weaponRows()==WEAPON_COUNT&&g.pvpEvolutionAllowedWeapon(W_GARAND)&&g.pvpEvolutionAllowedWeapon(W_SPECTRE)&&g.grenadeCount(GT_FRAG)==0&&g.gadgetSlots()==0);
    auto& car=g.race.cars[1];g.raceRt.visual=g.race.cars;g.raceRt.ready=true;g.deathRaceAnchor();
    const Vec3 body=g.deathRaceBody(21);float hit;bool head;
    check("exposed gunner head hitbox follows the vehicle seat",g.deathRaceRayPlayer(21,body+Vec3(0,1.45f,-8),{0,0,1},20,hit,head)&&head);
    const Vec3 old=body;car.pos.x+=6;g.raceRt.visual=g.race.cars;g.deathRaceAnchor();
    check("old world-space body cannot be shot after car movement",!g.deathRaceRayPlayer(21,old+Vec3(0,1.45f,-8),{0,0,1},20,hit,head));
    bool wheelsHit=true;for(int i=0;i<4;++i){const Mat4 transform=deathRaceTransform(car);const Vec3 wheel=deathRaceWheel(i),outside=wheel+Vec3(i%2?4.f:-4.f,0,0);int part=-1;
        const Vec3 origin=transform.transformPoint(outside),dir=normalize(transform.transformPoint(wheel)-origin);
        wheelsHit&=g.deathRaceRayCar(origin,dir,10,hit,0,false,&part)==1&&part==DR_TIRE_FL+i;}
    check("each of four actual wheel hitboxes is separately targetable",wheelsHit);
    const auto upright=car;bool seatedHits=true,driverWeapon=false;const auto peerCount=g.net.players().size();
    for(int id:{20,21}){NetPlayer peer;peer.id=id;peer.rYaw=peer.yaw=car.yaw+.8f;g.net.players().push_back(peer);}
    for(float roll:{0.f,.7f,PI})for(int id:{20,21}){car.pitch=.2f;car.roll=roll;car.rollover=roll>1?1.2f:0;g.raceRt.visual=g.race.cars;
        Enemy actor;actor.alive=true;actor.scale=1;actor.operatorId=0;actor.operatorWeapon=W_M4;actor.raceSeat=g.race.roleOf(id);actor.racePitch=car.pitch;actor.raceRoll=car.roll;actor.pos=g.deathRaceBody(id,true);actor.yaw=car.yaw+.8f;
        if(id==20&&roll==0){int parts=0;enemyEmitParts(actor,0,false,[&](const Mat4&,int mesh){if(enemyMeshSlot(mesh)==SL_GUN)++parts;});driverWeapon=parts>=3;}
        // Head matrices attach at the neck; the face itself is .20 above it.
        const Vec3 headPoint=enemyHeadMatrix(actor,0).transformPoint({0,.20f,0});const Vec3 across=(Mat4::rotationY(actor.yaw)*Mat4::rotationX(car.pitch)*Mat4::rotationZ(car.roll)).transformDir({1,0,0});
        const bool valid=g.deathRaceRayPlayer(id,headPoint+across*8,-across,10,hit,head)&&head;
        if(!valid)logLine("[death-race-pose] id=%d roll=%.2f head=%.3f %.3f %.3f body=%.3f %.3f %.3f",id,roll,headPoint.x,headPoint.y,headPoint.z,actor.pos.x,actor.pos.y,actor.pos.z);
        seatedHits&=valid;}
    check("seated operator head geometry and hitboxes stay aligned during free aim roll and pitch",seatedHits);
    check("paired driver renders the actual weapon instead of empty steering hands",driverWeapon);
    g.net.players().resize(peerCount);car=upright;g.raceRt.visual=g.race.cars;
    // Resolve a genuine seat-to-armor shot through world and car geometry.
    g.race.cars[1].pos=g.race.cars[0].pos+deathRaceTrackAt(2).tangent*14;g.raceRt.visual=g.race.cars;g.deathRaceAnchor();
    g.curWeapon=W_M4;const Vec3 origin=g.player.pos+Vec3(0,1.45f,0),direction=normalize(g.race.cars[1].pos+Vec3(0,.7f,0)-origin);
    g.player.yaw=std::atan2(-direction.x,-direction.z);g.player.pitch=std::asin(direction.y);
    const float armor=g.race.cars[1].health;
    const bool shot=g.deathRaceShot(me,g.race.epoch,g.airLife(me),501,W_M4,0,origin,direction);
    check("existing rifle damage reaches visible car armor",shot&&g.race.cars[1].health<armor);
    const float after=g.race.cars[1].health;
    check("duplicate bullet cannot damage vehicle twice",!g.deathRaceShot(me,g.race.epoch,g.airLife(me),501,W_M4,0,origin,direction)&&g.race.cars[1].health==after);
    const Vec3 middle=origin+direction*6;const int cover=(int)g.colliders.size();
    g.colliders.push_back({middle-Vec3(1,1,1),middle+Vec3(1,1,1)});g.colGrid.dynamic.push_back(cover);g.gameTime+=.5f;
    check("solid cover blocks both vehicle shots and explosion visibility",!g.deathRaceShot(me,g.race.epoch,g.airLife(me),502,W_M4,0,origin,direction)&&g.race.cars[1].health==after&&!g.lineOfSight(origin,origin+direction*12));
    g.colGrid.dynamic.pop_back();g.colliders.pop_back();
    for(auto& p:g.pvpm.pl){p.protectUntil=0;p.armor=0;}g.spawnShield=0;
    check("ordinary PvP damage kills a driver",g.pvpDamage(me,20,150,false,g.player.pos,W_M4)&&!g.pvpm.find(20)->alive);
    g.deathRaceUpdate(.02f);check("driver death locks the actual car and cannot be bypassed by F",!g.race.cars[1].driverAlive&&!g.race.swap(21)&&g.race.cars[1].speed==0);
    auto advance=[&](float dt){auto spawns=g.pvpm.tick(dt,{});g.deathRaceUpdate(std::min(.1f,dt));};advance(1.9f);check("driver remains dead before two seconds",!g.pvpm.find(20)->alive);advance(.11f);check("driver automatically respawns in the same role",g.pvpm.find(20)->alive&&g.race.cars[1].driver==20&&g.race.cars[1].driverAlive);
    g.deathRaceDamageCar(1,2000,me);check("vehicle destruction kills crew once and starts recovery",g.race.cars[1].destructions==1&&!g.pvpm.find(20)->alive&&!g.pvpm.find(21)->alive&&g.race.cars[1].respawn>0);
    g.race.cars[1].passed=2;check("host end-match action uses race progress rather than kill scores",g.msEndMatch()&&g.pvpm.over&&g.pvpm.winnerTeam==1);
    g.pvpStop();check("mode exit removes host seat ownership",!g.deathRaceOn()&&!g.net.vehiclePose);g_set=settings;prog::g_profReadOnly=readOnly;
    logLine("[death-race-game] %d passed %d failed",pass,fail);return fail;
}
