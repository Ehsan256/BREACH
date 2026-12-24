#include "game.h"
#include "death_race_rush.h"
#include <cmath>
#include <memory>

int runDeathRaceNetTests(Game&){
    int pass=0,fail=0;auto check=[&](const char* label,bool ok){(ok?pass:fail)++;logLine("[death-race-net] %s %s",ok?"PASS":"FAIL",label);};
    const auto settings=g_set;const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readonly=prog::g_profReadOnly;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    g_set.adsToggle=false;
    std::array<std::unique_ptr<Game>,4> storage;std::vector<Game*> peers;
    for(auto& ptr:storage){ptr=std::make_unique<Game>();auto& g=*ptr;g.mapIndex=deathRaceMapId();g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.pvpBotCount=0;g.clearGameplayInput();}
    auto& h=*storage[0];auto& a=*storage[1];auto& b=*storage[2];auto& c=*storage[3];
    auto cleanup=[&](){for(auto& g:storage){g->pvpStop();g->net.leave();}g_set=settings;prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readonly;};
    const char* names[]={"BLUE DRIVER","RED DRIVER","RED GUNNER","BLUE GUNNER"};
    for(int i=0;i<4;i++){storage[i]->playerName=names[i];storage[i]->net.setPreferredTeam(i==0||i==3?0:1);}
    const int port=25992;check("real UDP host starts",h.net.host(port,false,deathRaceMapId(),h.playerName.c_str()));if(!h.net.active()){cleanup();return fail;}
    h.net.setMaxPlayers(4);peers={&h,&a,&b,&c};for(auto* g:{&a,&b,&c})g->net.beginJoin(port,"127.0.0.1",g->playerName.c_str());
    DWORD until=GetTickCount()+2500;do{for(auto* g:peers)g->net.update(0);Sleep(2);}while((int)(until-GetTickCount())>0&&(a.net.status()!=NET_READY||b.net.status()!=NET_READY||c.net.status()!=NET_READY));
    check("four players complete the actual handshake",a.net.status()==NET_READY&&b.net.status()==NET_READY&&c.net.status()==NET_READY);if(a.net.status()!=NET_READY||b.net.status()!=NET_READY||c.net.status()!=NET_READY){cleanup();return fail;}
    const bool started=h.pvpStart(PVP_DEATH_RACE);check("host starts mode through normal PvP lifecycle",started);if(!started){cleanup();return fail;}
    auto step=[&](float dt){for(auto* g:peers){g->frameTime=dt;g->update(dt);}Sleep(2);};
    auto drain=[&](int ms){DWORD end=GetTickCount()+ms;do{step(0);}while((int)(end-GetTickCount())>0);};
    auto advance=[&](float seconds){for(int i=0;i<int(std::ceil(seconds/.02f));i++)step(.02f);drain(150);};
    drain(900);advance(5.3f);const int hid=h.net.myId(),aid=a.net.myId(),bid=b.net.myId();
    check("four-player round pairs two crews on every peer",h.race.carCount==2&&h.race.roleOf(c.net.myId())==DR_GUNNER&&c.race.phase==DR_RACING&&a.deathRaceOn()&&b.deathRaceOn()&&h.race.roleOf(bid)==DR_GUNNER&&a.race.phase==DR_RACING&&b.race.phase==DR_RACING);
    check("fair start locks weapons and spawn protection replicates at green",!h.race.weaponsLive(0)&&!a.race.weaponsLive(1)&&
        h.race.cars[0].protect>0&&a.race.cars[0].protect>0&&!h.deathRaceCanFire(hid));
    h.keys['W']=a.keys['W']=true;advance(1.1f);h.keys['W']=a.keys['W']=false;
    check("local and remote driving inputs move authoritative cars",h.race.cars[0].speed>5&&h.race.cars[1].speed>5);
    check("remote occupants remain attached to authoritative seats",length(h.pvpm.find(bid)->pos-h.deathRaceBody(bid))<.01f&&length(b.player.pos-b.deathRaceBody(bid,true))<.02f);
    const float charge=h.race.cars[1].nitro;a.keys['W']=a.keys[g_set.key[ACT_SPRINT]]=true;advance(.7f);
    check("remote nitro input accelerates and spends host-owned charge in a shared-crew race",h.race.cars[1].boosting&&h.race.cars[1].nitro<charge-10&&a.race.cars[1].boosting&&b.race.cars[1].boosting&&std::fabs(a.race.cars[1].nitro-h.race.cars[1].nitro)<2);
    check("held accelerator animation replicates to the rear gunner",h.race.cars[1].acceleratorPedal>.95f&&b.raceRt.visual[1].acceleratorPedal>.90f);
    check("speed camera responds without changing gunner aim",a.raceRt.viewFov>1&&std::fabs(b.player.pitch)<.1f);
    a.keys['W']=a.keys[g_set.key[ACT_SPRINT]]=false;advance(.3f);
    const int oldDriver=h.race.cars[1].driver;b.pressed[g_set.key[ACT_VEHICLE_SWAP]]=true;step(.02f);b.pressed[g_set.key[ACT_VEHICLE_SWAP]]=false;advance(.6f);
    check("remote F swaps roles exactly once and replicates them",h.race.cars[1].driver==bid&&h.race.cars[1].gunner==oldDriver&&a.race.cars[1].driver==bid&&b.race.cars[1].driver==bid);
    // Owner P messages cannot drag a visible seat or its hitbox across the map.
    b.player.pos={130,30,400};b.netPushLocal();drain(220);
    check("host rejects detached owner body coordinates while preserving aim",length(h.pvpm.find(bid)->pos-h.deathRaceBody(bid))<.01f&&length(h.pvpm.find(bid)->pos-Vec3(130,30,400))>50);
    advance(.2f);
    check("both rear seats stay replicated mid-race",h.race.cars[0].gunner==c.net.myId()&&c.deathRaceOn()&&c.race.cars[1].driver==bid&&h.race.time>1);
    // Fire real player weapons from the moving-seat path over UDP. No direct
    // vehicle damage calls are used for the driver and gunner weapon assertions.
    // Shooting fixtures run mid-race: past the 8s + gate-2 weapons lock on
    // the host, then drained so every client's clock/gates agree.
    h.race.time=DEATH_RACE_WEAPONS_GRACE;
    for(int t=0;t<2;++t){const auto point=deathRaceTrackAt(200+t*16);auto& car=h.race.cars[t];car.pos=point.pos;car.yaw=std::atan2(-point.tangent.x,-point.tangent.z);car.speed=0;car.vel={};car.protect=0;car.passed=DEATH_RACE_WEAPONS_GATE;}
    h.raceRt.visual=h.race.cars;h.deathRaceAnchor();advance(.1f);drain(250);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    auto aim=[&](Game& shooter,int weapon,Vec3 target){
        shooter.curWeapon=shooter.lastWeapon=weapon;auto& w=shooter.weapons[weapon];reloadCancel(w);w.mag=WEAPONS[weapon].magSize;w.reserve=WEAPONS[weapon].startReserve;w.cooldown=w.switchTimer=0;
        // Hold the real aim input: assigning aiming alone is undone by update,
        // turning a precision headshot assertion into a random hip-fire miss.
        shooter.mouseDown[1]=true;shooter.aiming=true;shooter.adsT=1;shooter.bloom=0;shooter.player.vel={};shooter.player.recoilPitch=shooter.player.recoilYaw=0;
        Vec3 dir=normalize(target-shooter.cameraPos());shooter.player.yaw=std::atan2(-dir.x,-dir.z);shooter.player.pitch=std::asin(dir.y);shooter.netPushLocal();drain(220);
    };
    const auto parked=h.race.cars;
    aim(h,W_M4,h.race.cars[1].pos+Vec3(0,.7f,0));float targetHealth=h.race.cars[1].health;h.tryFire();drain(240);
    check("host driver fires a real rifle with an occupied rear gunner seat",h.race.cars[1].health<targetHealth&&std::fabs(a.race.cars[1].health-h.race.cars[1].health)<.1f);
    aim(b,W_M4,h.race.cars[0].pos+Vec3(0,.7f,0));const float aimYaw=b.player.yaw;const float roadYaw=h.race.cars[1].yaw;
    b.keys['W']=b.keys['D']=true;advance(.28f);targetHealth=h.race.cars[0].health;b.tryFire();drain(240);
    check("remote paired driver can drive steer and shoot without steering the weapon aim",h.race.cars[1].speed>1&&std::fabs(h.race.cars[1].yaw-roadYaw)>.01f&&std::fabs(b.player.yaw-aimYaw)<.001f&&h.race.cars[0].health<targetHealth&&std::fabs(c.race.cars[0].health-h.race.cars[0].health)<.1f);
    b.keys['D']=false;b.weapons[W_M4].mag=0;b.startReload();const bool reloadStarted=b.weapons[W_M4].reloading;const Vec3 reloadStart=h.race.cars[1].pos;advance(4);
    check("driver reload completes while accelerating with a rear passenger",reloadStarted&&!b.weapons[W_M4].reloading&&b.weapons[W_M4].mag>0&&length(h.race.cars[1].pos-reloadStart)>10&&h.race.cars[1].acceleratorPedal>.9f);
    b.keys['W']=false;b.keys[VK_SPACE]=true;advance(.3f);
    check("brake pedal input reaches every cockpit",h.race.cars[1].brakePedal>.95f&&a.raceRt.visual[1].brakePedal>.9f&&c.race.cars[1].brakePedal>.9f);
    b.keys[VK_SPACE]=false;h.race.cars=parked;advance(.1f);drain(200);
    aim(b,W_M320,h.race.cars[0].pos+Vec3(0,.9f,0));targetHealth=h.race.cars[0].health;b.tryFire();advance(1.2f);
    check("remote driver launcher flight damages the enemy car within the blast cap",h.race.cars[0].health<targetHealth&&
        targetHealth-h.race.cars[0].health<=DEATH_RACE_BLAST_HULL_CAP+.1f&&std::fabs(c.race.cars[0].health-h.race.cars[0].health)<.1f);
    check("race stats and a sprung trap replicate to every client",
        h.race.cars[0].stats.hits+h.race.cars[1].stats.hits>0&&a.race.cars[0].stats.hits==h.race.cars[0].stats.hits&&c.race.cars[1].stats.hits==h.race.cars[1].stats.hits&&
        std::fabs(b.race.cars[0].stats.damage-h.race.cars[0].stats.damage)<=1);
    h.race.trapAt[1]=h.race.time;h.race.trapSpent[2]=true;advance(.14f);
    check("trap trigger and spent state reach every client",a.race.trapAt[1]>0&&b.race.trapSpent[2]&&c.race.trapAt[0]<0);
    h.race.trapAt[1]=-1;h.race.trapSpent[2]=false;
    advance(2.3f); // Allow crew killed by the launcher to respawn before the next fixture.
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}
    h.race.cars=parked;h.race.cars[1].launchers=DEATH_RACE_LAUNCHERS_PER_LAP-1;   // the restore must not refund the rocket already fired
    advance(.1f);drain(200);
    aim(a,W_M4,h.race.cars[0].pos+Vec3(0,.7f,0));const float carHealth=h.race.cars[0].health;
    a.tryFire();drain(230);
    check("remote rifle trigger damages vehicle and converges on all peers",h.race.cars[0].health<carHealth&&std::fabs(a.race.cars[0].health-h.race.cars[0].health)<.1f&&std::fabs(c.race.cars[0].health-h.race.cars[0].health)<.1f);
    check("remote shooter receives a confirmed vehicle hit marker",a.hitmarker>0);
    a.hitmarker=0;++h.race.sequence;h.net.sendThrowable(deathRaceEncode(h.race),true);drain(120);
    check("a newer snapshot of the same hit does not repeat hit feedback",a.hitmarker==0);
    const float priorYaw=h.race.cars[0].yaw;h.race.cars[0].yaw+=PI*.5f;advance(.2f);
    int chosen=-1;Vec3 target;for(int i=0;i<4;++i){const auto at=deathRaceTransform(h.race.cars[0]).transformPoint(deathRaceWheel(i));int part=-1;float distance;
        if(h.deathRaceRayCar(a.cameraPos(),normalize(at-a.cameraPos()),100,distance,1,false,&part)==0&&part==DR_TIRE_FL+i){chosen=i;target=at;break;}}
    if(chosen>=0){aim(a,W_M4,target);advance(.2f);a.tryFire();drain(250);}
    check("remote rifle hits a specific tire and all four peers receive its health",chosen>=0&&h.race.cars[0].tires[chosen]<h.race.config.tireHealth&&std::fabs(c.race.cars[0].tires[chosen]-h.race.cars[0].tires[chosen])<.1f&&std::fabs(b.race.cars[0].tires[chosen]-h.race.cars[0].tires[chosen])<.1f);
    h.race.cars[0].yaw=priorYaw;advance(.2f);
    const float humanHealth=h.pvpm.find(c.net.myId())->health;
    aim(a,W_M4,h.deathRaceBody(c.net.myId())+Vec3(0,1.32f,0));advance(.2f);a.tryFire();drain(250);
    // Launcher splash leaves fractional health; wire vitals are rounded.
    const bool humanHit=h.pvpm.find(c.net.myId())->health<humanHealth&&std::fabs(c.player.health-h.pvpm.find(c.net.myId())->health)<.002f;
    if(!humanHit){const auto* victim=h.pvpm.find(c.net.myId());const Vec3 forward(-std::sin(a.player.yaw)*std::cos(a.player.pitch),std::sin(a.player.pitch),-std::cos(a.player.yaw)*std::cos(a.player.pitch));float hit=0;bool head=false;
        const bool ray=h.deathRaceRayPlayer(c.net.myId(),a.cameraPos(),forward,100,hit,head);
        logLine("[death-race-net] head fixture before=%.3f host=%.3f client=%.3f alive=%d protect=%.2f ray=%d head=%d range=%.2f car-pitch=%.3f roll=%.3f shooter-can-fire=%d",humanHealth,victim->health,c.player.health,victim->alive,victim->protectUntil-h.pvpm.t,ray,head,hit,h.race.cars[0].pitch,h.race.cars[0].roll,a.deathRaceCanFire());}
    check("actual gunner head hit lowers the remote player's authoritative health",humanHit);
    advance(2.2f);
    aim(a,W_M320,h.race.cars[0].pos+Vec3(0,.9f,0));const float launcherHealth=h.race.cars[0].health;
    a.tryFire();advance(1.2f);
    check("remote launcher flight and impact damage vehicle armor within the blast cap",h.race.cars[0].health<launcherHealth&&
        launcherHealth-h.race.cars[0].health<=DEATH_RACE_BLAST_HULL_CAP+.1f&&std::fabs(a.race.cars[0].health-h.race.cars[0].health)<.1f);
    // Both red seats have now fired one rocket each: the host budget of two
    // per lap is exhausted even though launcher ammo is not on the wire.
    check("host launcher budget is exhausted after two remote rockets",
        h.race.launcherAmmo(1)==0&&!h.race.consumeLauncher(bid)&&h.race.launcherAmmo(0)==DEATH_RACE_LAUNCHERS_PER_LAP);
    for(auto& p:h.pvpm.pl){p.protectUntil=0;p.armor=0;}h.spawnShield=0;
    h.race.cars[1].speed=18;h.race.cars[1].vel=deathRaceTrackAt(216).tangent*18;
    const int life=b.pvpAppliedLife;check("ordinary host damage kills the remote driver",h.pvpDamage(hid,bid,150,false,h.player.pos,W_M4));drain(250);advance(.1f);
    check("all peers observe driver death while the car coasts",b.state==ST_DEAD&&!h.race.cars[1].driverAlive&&
        h.race.cars[1].speed>0&&h.race.cars[1].speed<18&&!c.race.cars[1].driverAlive);
    advance(1.7f);check("driver cannot respawn early",b.state==ST_DEAD&&b.pvpAppliedLife==life);
    advance(.5f);check("two-second automatic respawn preserves driver's role",b.state==ST_PLAY&&b.pvpAppliedLife>life&&h.race.cars[1].driver==bid&&h.race.cars[1].driverAlive);
    h.deathRaceDamageCar(1,h.race.config.health+1,hid);advance(.1f);check("destruction and crew deaths replicate to all four peers",h.race.cars[1].destructions==1&&a.race.cars[1].health==0&&b.race.cars[1].respawn>0&&c.race.cars[1].destructions==1);
    advance(5.3f);check("vehicle and both players recover after the five-second respawn without losing roles",h.race.cars[1].health==h.race.config.health&&a.state==ST_PLAY&&b.state==ST_PLAY&&a.race.cars[1].driver==bid&&b.race.cars[1].gunner==aid);
    check("wreck revenge and protection reach driver, gunner and opposition",
        b.race.cars[1].rush.revenge>7&&a.race.cars[1].protect>2&&c.race.cars[1].rush.revenge>7);
    // The host simulates a hard obstacle collision; clients consume the same
    // extended snapshot and keep all occupants attached during the roll.
    h.race.cars[0].protect=0;h.race.cars[0].speed=30;h.race.cars[0].vel=deathRaceTrackAt(2).tangent*30;
    std::vector<DeathRaceActor> roster;for(const auto& p:h.pvpm.pl)roster.push_back({p.id,p.team,p.life,p.alive,p.present&&p.connected});
    h.race.tick(.02f,roster,std::array<DeathRaceInput,DeathRaceState::MAX_CARS>{},[](const Vec3&,float){return true;});advance(.7f);
    check("crash damage replicates without detaching the gunner",h.race.cars[0].health<h.race.config.health&&std::fabs(b.race.cars[0].health-h.race.cars[0].health)<.1f&&length(c.player.pos-c.deathRaceBody(c.net.myId(),true))<.02f);
    bool repaired=false;for(int index=0;index<3;++index){auto& car=h.race.cars[0];car.pos=deathRacePickups()[index].pos;car.speed=0;car.vel={};car.nitro=0;car.tires[0]=0;car.health=700;car.protect=0;advance(.12f);
        if(index==1)repaired=car.tires[0]==h.race.config.tireHealth&&a.race.cars[0].tires[0]==car.tires[0]&&std::fabs(c.race.cars[0].health-car.health)<.1f&&car.health>=700+h.race.config.repairHealth;}
    check("repair health and restored tire converge on remote crews",repaired);
    check("host overlap collects nitro repair and shield with four-player replication",h.race.cars[0].pickupEvent>=3&&a.race.cars[0].shield>0&&b.race.cars[0].pickupTimers[1]>0&&c.race.cars[0].lastPickup==DR_SHIELD&&h.race.cars[0].pickupTimers[0]>0);
    const int collections=h.race.cars[0].pickupEvent;advance(.2f);
    check("remaining in a pickup cannot award duplicate resources",h.race.cars[0].pickupEvent==collections&&a.race.cars[0].pickupEvent==collections&&b.race.cars[0].pickupEvent==collections&&c.race.cars[0].pickupEvent==collections);
    auto& blueCar=h.race.cars[0];auto& redCar=h.race.cars[1];
    // Use the far straight. The earlier shooting fixture parks red beside
    // pickup zero, where a magnet event can already have spent its charge.
    constexpr int bottle=6;
    const auto at=deathRacePickups()[bottle].pos;
    blueCar.pos=at;blueCar.speed=0;blueCar.vel={};blueCar.nitro=0;
    advance(.20f);
    check("leader taking nitro leaves the trailing crew's copy visible",
        a.race.cars[0].pickupTimers[bottle]>0&&a.race.cars[1].pickupTimers[bottle]==0&&blueCar.nitro>=h.race.config.pickupNitro);
    blueCar.pos=deathRaceTrackAt(deathRaceProject(at).distance+19).pos;
    redCar.pos=at;redCar.speed=0;redCar.vel={};redCar.nitro=0;redCar.protect=0;
    advance(.16f);
    logLine("[death-race-net] bottle timers %.2f %.2f, red nitro %.2f %.2f",a.race.cars[0].pickupTimers[bottle],
        a.race.cars[1].pickupTimers[bottle],redCar.nitro,c.race.cars[1].nitro);
    check("red collects the same nitro on every peer",
        redCar.nitro>=h.race.config.pickupNitro&&a.race.cars[1].pickupTimers[bottle]>a.race.cars[0].pickupTimers[bottle]&&
        b.race.cars[0].pickupTimers[bottle]>0&&std::fabs(c.race.cars[1].nitro-redCar.nitro)<.01f);
    h.race.recover(0,false);h.race.recover(1,false);
    blueCar.shield=redCar.shield=0;h.race.time=16.2f;
    blueCar.passed=redCar.passed=0;
    const auto road=deathRaceTrackAt(20);
    blueCar.pos=road.pos;redCar.pos=deathRaceTrackAt(42).pos;
    blueCar.yaw=redCar.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
    h.keys['W']=true;advance(.25f);h.keys['W']=false;
    check("both crews receive chase assist and synchronized track event",
        a.race.cars[0].arcade.pursuit>0&&b.race.cars[1].arcade.pursuit==0&&
        c.race.cars[0].arcade.trackEvent!=DR_NORMAL&&a.race.cars[1].arcade.trackEvent==blueCar.arcade.trackEvent);
    auto activate=[&](Game& player,int binding){
        player.pressed[g_set.key[binding]]=true;step(.02f);player.pressed[g_set.key[binding]]=false;advance(.14f);
    };
    activate(a,ACT_GRENADE);
    check("remote crew pulse warns both defenders and charges both attackers",
        blueCar.arcade.warning>0&&c.race.cars[0].arcade.warning>0&&a.race.cars[1].arcade.pulseCooldown>17&&b.race.cars[1].arcade.pulseCooldown>17);
    activate(c,ACT_GRENADE_TYPE);advance(1.12f);
    check("remote guard intercepts the pulse on all four peers",
        blueCar.arcade.cue==DR_COUNTER&&c.race.cars[0].arcade.cue==DR_COUNTER&&a.race.cars[0].arcade.burst>0&&b.race.cars[0].arcade.jam==0);
    activate(h,ACT_GRENADE);advance(1.26f);
    check("unopposed host pulse jams only the opposing crew",
        redCar.arcade.jam>2&&a.race.cars[1].arcade.jam>2&&b.race.cars[1].arcade.jam>2&&c.race.cars[0].arcade.jam==0);
    auto stage=[&](DeathRaceCar& car,float d,float speed=0){
        const auto road=deathRaceTrackAt(d);
        car.pos=road.pos;car.vel=road.tangent*speed;car.speed=speed;car.grounded=true;
        car.yaw=std::atan2(-road.tangent.x,-road.tangent.z);
        car.passed=int(d*DEATH_RACE_GATES/deathRaceTrackLength());car.shield=car.protect=0;
    };
    auto press=[&](Game& player,int key){
        player.pressed[key]=true;step(.02f);player.pressed[key]=false;advance(.14f);
    };
    h.race.potato={};h.race.potato.next=200;
    stage(blueCar,510);stage(redCar,545);advance(.12f);
    press(h,'H');
    check("paired driver cannot steal the rear gunner's hook",blueCar.rush.hook==0&&blueCar.rush.hookCooldown==0);
    press(c,g_set.key[ACT_GRIP]);
    check("remote gunner pulls the authoritative car and all peers see the cable",
        blueCar.speed>0&&blueCar.rush.hook>3&&a.race.cars[0].rush.hook>3&&b.race.cars[0].rush.hook>3&&c.race.cars[0].rush.hookCooldown>24);
    press(b,g_set.key[ACT_GRENADE_TYPE]);
    check("opposing remote guard cuts the cable everywhere",!blueCar.rush.hook&&!c.race.cars[0].rush.hook&&!a.race.cars[0].rush.hook&&redCar.shield>0);
    stage(blueCar,510,23);stage(redCar,535,21);
    b.keys['W']=h.keys['W']=true;advance(.14f);
    // Issue both requests on the same update, before either seat has seen
    // the host acknowledge the other seat's request.
    a.pressed[g_set.key[ACT_VEHICLE_OIL]]=b.pressed[g_set.key[ACT_VEHICLE_OIL]]=true;step(.02f);
    a.pressed[g_set.key[ACT_VEHICLE_OIL]]=b.pressed[g_set.key[ACT_VEHICLE_OIL]]=false;advance(.30f);
    check("simultaneous seat requests spend one oil charge and publish one slick",
        redCar.rush.oils==1&&a.race.cars[1].rush.oils==1&&b.race.cars[1].rush.slicks[0].life>0&&c.race.cars[1].rush.slicks[1].life==0);
    advance(.74f);h.keys['W']=b.keys['W']=false;
    check("only the following car skids and the slick disappears on all four peers",
        blueCar.rush.skid!=0&&redCar.rush.skid==0&&b.race.cars[0].rush.skid!=0&&c.race.cars[1].rush.slicks[0].life==0&&a.race.cars[1].rush.slicks[0].life==0);
    stage(blueCar,510);stage(redCar,535);
    h.race.potato.next=h.race.time+.02f;advance(.14f);
    check("hot potato leader and fuse replicate",h.race.potato.carrier==1&&a.race.potato.carrier==1&&c.race.potato.fuse>29);
    stage(redCar,514);advance(.14f);
    check("contact changes carrier once on every peer",h.race.potato.carrier==0&&a.race.potato.carrier==0&&b.race.potato.carrier==0&&c.race.potato.lock>0);
    stage(redCar,535);h.race.potato.fuse=.1f;blueCar.health=h.race.config.health;blueCar.nitro=60;
    advance(.22f);
    check("hot potato expiry converges on one health and nitro result",
        h.race.potato.blasts==1&&a.race.potato.blasts==1&&b.race.cars[0].nitro==0&&std::fabs(c.race.cars[0].health-blueCar.health)<.05f);
    const auto crossing=circuit::train(0,9.5f);h.race.time=9.5f;
    stage(blueCar,crossing.rail.distance-10,30);h.keys['W']=true;advance(.3f);h.keys['W']=false;
    check("host barrier holds the same car for every crew",blueCar.rush.trainStop&&a.race.cars[0].rush.trainStop&&b.race.cars[0].speed==0&&c.race.cars[0].rush.trainStop);
    h.race.time=15;advance(.14f);
    check("crossing reopens on remote peers",!blueCar.rush.trainStop&&!a.race.cars[0].rush.trainStop);
    const auto& lane=circuit::routes()[circuit::timber];
    stage(redCar,lane.begin-1,30);redCar.pos+=Mat4::rotationY(redCar.yaw).transformDir({-6.4f,0,0});
    b.keys['W']=true;advance(.22f);b.keys['W']=false;
    check("driving onto a side road replicates the accepted branch",redCar.rush.route==circuit::timber&&
        c.race.cars[1].rush.route==circuit::timber&&b.race.cars[1].rush.route==circuit::timber);
    stage(blueCar,510);blueCar.launchers=0;blueCar.rush.resetCd=6;advance(.22f);
    check("clients see spent launcher ammo and the fair-reset cooldown, not a guessed refill",
        a.race.cars[0].launchers==0&&b.race.cars[0].launchers==0&&a.race.cars[0].rush.resetCd>5&&
        circuit::guidance(a.race,0).cooldown>5&&!circuit::guidance(a.race,0).canReset);
    blueCar.rush.resetCd=0;
    stage(blueCar,deathRaceTrackLength()-1,20);blueCar.rush.oils=0;blueCar.launchers=0;redCar.launchers=1;advance(.22f);
    check("lap transition gives one oil and launcher refill and synchronizes madness for everyone",blueCar.rush.oils==2&&redCar.rush.oils==1&&
        blueCar.launchers==DEATH_RACE_LAUNCHERS_PER_LAP&&redCar.launchers==1&&
        a.race.cars[0].launchers==DEATH_RACE_LAUNCHERS_PER_LAP&&b.race.cars[1].launchers==1&&
        a.race.cars[0].rush.finalLap&&b.race.cars[1].rush.finalLap&&c.race.finalAt==a.race.finalAt);
    blueCar.passed=redCar.passed=0;
    h.race.recover(0,false);h.race.recover(1,false);advance(.1f);
    const auto oldWire=deathRaceEncode(h.race);const auto oldEpoch=h.pvpm.epoch;
    for(auto* g:peers)g->net.setTestImpairment(.15f,.25f,200+g->net.myId());
    b.keys['W']=true;advance(1.1f);b.keys['W']=false;advance(.5f);
    check("movement and snapshot convergence survive packet loss and duplicates",h.race.cars[1].speed>1&&std::abs(a.race.cars[1].passed-h.race.cars[1].passed)==0&&length(a.race.cars[1].pos-h.race.cars[1].pos)<6);
    for(auto* g:peers)g->net.setTestImpairment(0,0);
    h.race.cars[0].passed=3;h.race.recover(0,false);h.race.time=h.race.config.seconds-.05f;advance(.15f);
    check("deadline produces identical winner and completion on all four peers",h.pvpm.over&&a.pvpm.over&&b.pvpm.over&&c.pvpm.over&&h.pvpm.winnerTeam==0&&a.pvpm.winnerTeam==0&&b.pvpm.winnerTeam==0&&c.pvpm.winnerTeam==0);
    check("same lobby starts a clean rematch",h.pvpStart(PVP_DEATH_RACE));drain(950);advance(.2f);h.net.sendThrowable(oldWire,true);drain(200);
    check("stale prior-round state cannot overwrite rematch",h.pvpm.epoch>oldEpoch&&a.race.epoch==h.pvpm.epoch&&a.race.cars[0].passed==0&&!a.pvpm.over&&c.race.cars[1].destructions==0);
    check("rematch resets pickups and component damage on every peer",a.race.cars[0].pickupTimers[0]==0&&b.race.cars[0].tires[0]==h.race.config.tireHealth&&c.race.cars[0].shield==0);
    check("rematch clears pulse, guard and jam on both teams",a.race.cars[1].arcade.jam==0&&b.race.cars[0].arcade.pulseCooldown==0&&c.race.cars[0].arcade.guardCooldown==0);
    check("rematch clears new crew equipment, hazards and final-lap state",
        a.race.cars[0].rush.hookCooldown==0&&b.race.cars[1].rush.oils==2&&c.race.potato.blasts==0&&!c.race.cars[0].rush.finalLap);
    check("rematch restores the fair-start lock, protection and launcher budget",
        !a.race.weaponsLive(0)&&a.race.cars[0].protect>0&&h.race.launcherAmmo(0)==DEATH_RACE_LAUNCHERS_PER_LAP&&
        h.race.launcherAmmo(1)==DEATH_RACE_LAUNCHERS_PER_LAP);
    h.keys[g_set.key[ACT_FORWARD]]=true;
    advance(std::max(0.f,h.race.countdown-.39f));
    a.keys[g_set.key[ACT_FORWARD]]=b.keys[g_set.key[ACT_FORWARD]]=true;
    advance(.20f);
    check("remote late throttle arms a launch before green",redCar.arcade.launchArmed&&c.race.cars[1].arcade.launchArmed&&!blueCar.arcade.launchArmed);
    advance(.40f);
    check("both crews see the remote launch and only its car gains speed",
        redCar.arcade.burst>0&&blueCar.arcade.burst==0&&redCar.speed>blueCar.speed&&
        a.race.cars[1].arcade.cue==DR_LAUNCH&&b.race.cars[1].arcade.burst>0&&c.race.cars[0].arcade.burst==0);
    h.keys[g_set.key[ACT_FORWARD]]=false;
    // Three people: three solo cars, sent to clients as a two-part snapshot.
    c.net.leave();peers={&h,&a,&b};drain(600);h.pvpStop();drain(100);
    check("three-player rematch starts",h.pvpStart(PVP_DEATH_RACE));drain(950);advance(5.6f);
    check("three people get three solo cars on every peer",h.race.carCount==3&&a.race.carCount==3&&b.race.carCount==3&&
        a.race.phase==DR_RACING&&h.race.solo(0)&&a.race.solo(1)&&b.race.solo(2)&&a.pvpm.raceSolo&&!b.pvpm.teamMode());
    b.keys['W']=true;advance(1.1f);b.keys['W']=false;
    check("the third driver's input moves the third car everywhere",h.race.cars[2].speed>3&&a.race.cars[2].speed>3);
    h.race.time=h.race.config.seconds-.05f;h.race.cars[2].passed=3;h.race.recover(2,false);advance(.2f);
    check("a solo winner is a person, not a team",a.pvpm.over&&a.pvpm.winnerTeam==-1&&a.pvpm.winnerPlayer==h.race.cars[2].driver&&b.race.winner==2);
    // A LAN host alone races bots; a person who joins gets one of their seats and leaves it to a bot again.
    for(auto* g:{&a,&b,&c})g->net.leave();
    peers={&h};drain(600);h.pvpStop();drain(100);h.pvpBotCount=3;h.botRosterCustom=false;
    const bool aloneStart=h.pvpStart(PVP_DEATH_RACE);h.startPvpBots();advance(6);
    check("a LAN host alone starts with bots in the three empty seats",aloneStart&&h.botRoster.size()==3&&h.pvpm.pl.size()==4&&h.race.phase==DR_RACING&&h.race.carCount==2&&h.race.cars[0].gunner&&h.race.cars[1].gunner);
    advance(4);const auto& rivalCar=h.race.cars[1-h.race.teamOf(hid)];
    check("the bot crew drives off on its own",rivalCar.driver>=matchset::BOT_ID_BASE&&deathRaceProgress(rivalCar)>25);
    peers={&h,&a};a.net.beginJoin(port,"127.0.0.1","LATE DRIVER");drain(1200);advance(1.5f);
    const bool joined=a.net.status()==NET_READY&&a.deathRaceOn();const int seat=h.race.teamOf(a.net.myId());
    int bots=0;for(const auto& p:h.pvpm.pl)bots+=p.present&&p.id>=matchset::BOT_ID_BASE;
    check("a person who joins takes one bot's seat, in the car without a person",joined&&seat>=0&&seat!=h.race.teamOf(hid)&&bots==2&&h.race.cars[0].driver&&h.race.cars[0].gunner&&h.race.cars[1].driver&&h.race.cars[1].gunner);
    int seen=0;std::vector<NetPlayer> crew;for(int i=0;i<40;++i){h.netSendBots();advance(.05f);a.syncNetBots();}a.deathRaceBotSeats(crew);for(const auto& p:crew)seen+=a.race.roleOf(p.id)>=0&&p.weapon==h.botBody(p.id)->operatorWeapon;
    check("the joined person sees both bots in their seats with their weapons",crew.size()==2&&seen==2);
    a.net.leave();peers={&h};drain(600);advance(1.5f);
    bots=0;for(const auto& p:h.pvpm.pl)bots+=p.present&&p.connected&&p.id>=matchset::BOT_ID_BASE;
    check("a bot takes over the seat of a person who left",bots==3&&h.race.cars[0].driver&&h.race.cars[0].gunner&&h.race.cars[1].driver&&h.race.cars[1].gunner&&h.race.phase==DR_RACING);
    cleanup();logLine("[death-race-net] %d passed %d failed (localhost UDP, not a physical LAN)",pass,fail);return fail;
}
