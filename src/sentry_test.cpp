#include "game.h"
#include "mapdef.h"
#include <memory>
#include <limits>
#include <sstream>

bool sentryGeometryValid();
int runSentryTests(Game&) {
    int passed=0,failed=0;auto check=[&](bool ok,const char* name){(ok?passed:failed)++;logLine("[sentrytest] %s %s",ok?"PASS":"FAIL",name);};
    const auto savedSettings=g_set;const auto savedProfile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    prog::g_profReadOnly=true;g_set.skin=0;prog::g_prof.inventory.active=-1;
    check(sentryGeometryValid(),"original tripod twin rotary clusters and drums have finite detailed CPU geometry");
    ModeSentry model;model.expire=100;model.yaw=.7f;model.pitch=.3f;
    const Vec3 direction=sentryDirection(model.yaw,model.pitch),a=sentryMuzzle(model,0),b=sentryMuzzle(model,1);
    check(std::fabs(length(direction)-1)<.0001f&&direction.y>.2f&&length(a-b)>.35f,"yaw pitch and twin muzzle sockets articulate together");
    float hit;check(sentryBodyRay(model,{-4,1.1f,0},{1,0,0},10,hit)&&hit>2&&hit<5,"receiver has a traceable destructible hit volume");
    check(!sentryBodyRay(model,{-4,2.2f,0},{1,0,0},10,hit),"turret hit volume does not create an invisible shield above it");
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    const auto* map=mapDefByKey("foundry");g.mapIndex=map?map->id:7;g.gameMode=MODE_PRACTICE;g.state=ST_PLAY;g.pvpBotCount=0;
    g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();g.pvpStart(PVP_TDM);g.state=ST_PLAY;
    const int me=g.pvpLocalId();g.pvpm.addPlayer(2,1,"TURRET OWNER");
    for(auto& player:g.pvpm.pl){player.present=player.alive=true;player.health=100;player.life=1;player.protectUntil=0;}
    g.pvpm.find(me)->team=0;g.pvpm.find(2)->team=1;g.pvpm.find(2)->pos={8,0,0};
    g.player.pos={0,0,5};g.player.eye=1.6f;g.player.health=100;g.player.yaw=0;g.player.pitch=std::atan2(-.5f,5.f);g.curWeapon=W_M4;g.gameTime=20;g.throwEpoch=9001;
    g.pvpm.find(me)->pos=g.player.pos;
    check(g.pvpm.ms.deploySentry(g.pvpm,2,{},0),"enemy turret can be deployed in the real authoritative match");
    const int id=g.pvpm.ms.sentries[0].id;auto& gun=g.pvpm.ms.sentries[0];
    auto fire=[&](int sequence,int kind=0,int pellet=0,int epoch=9001,int life=1){return g.sentryShot(me,epoch,life,sequence,id,W_M4,kind,pellet,g.cameraPos(),g.cameraForward(false));};
    check(fire(1)&&gun.hp<SENTRY_MAX_HP,"real weapon ray damages an opposing sentry using derived firearm damage");
    const float after=gun.hp;check(!fire(1)&&gun.hp==after,"duplicate shot and pellet cannot double damage the turret");
    check(!fire(2)&&gun.hp==after,"host weapon cadence rejects rapid fabricated requests");
    g.gameTime+=.3f;check(!fire(2,0,0,9000)&&!fire(2,0,0,9001,2),"stale epoch and wrong-life requests cannot damage equipment");
    AABB wall{{-2,0,2},{2,3,3}};g.colliders.push_back(wall);g.buildCollisionGrid();
    check(!fire(2)&&gun.hp==after,"actual world cover blocks sentry damage");g.colliders.clear();g.buildCollisionGrid();
    g.pvpm.find(2)->pos={0,0,2.5f};check(!fire(2),"a foreground actor blocks a turret behind their body");g.pvpm.find(2)->pos={8,0,0};
    gun.team=0;check(!fire(2)&&gun.hp==after,"friendly fire off protects teammate sentries");
    g.pvpm.friendlyFire=true;g.gameTime+=.3f;check(fire(3)&&gun.hp<after,"explicit friendly-fire rules also apply to deployable equipment");
    g.pvpm.friendlyFire=false;gun.team=1;gun.hp=100;g.player.pos={0,0,2};g.pvpm.find(me)->pos=g.player.pos;g.player.pitch=std::atan2(-.5f,2.f);g.gameTime+=.5f;
    check(fire(4,1)&&gun.hp==45,"knife melee strikes use their bounded host-derived damage");
    g.gameTime+=.5f;check(fire(5,1)&&gun.hp==0,"repeated valid melee destroys the sentry without negative health");
    gun.hp=SENTRY_MAX_HP;gun.team=0;g.sentryBlast({0,1,1},4,400,me);
    check(gun.hp==SENTRY_MAX_HP,"friendly explosive splash respects the same protection policy");
    gun.team=1;g.sentryBlast({0,1,1},4,400,me);check(gun.hp==0,"authoritative explosive splash destroys an exposed enemy turret");
    gun.hp=150;const float before=gun.hp;g.pvpm.ms.damageSentry(id,std::numeric_limits<float>::quiet_NaN(),me,g.pvpm);g.pvpm.ms.damageSentry(id,-100,me,g.pvpm);
    check(gun.hp==before,"NaN and negative damage cannot corrupt or repair sentry health");
    gun.pitch=.35f;gun.ammo=37;gun.shots=143;PvpMatch copy=g.pvpm;copy.ms=ModeState();
    check(modeDecode(modeEncode(g.pvpm).c_str(),copy)&&copy.ms.sentries.size()==1&&copy.ms.sentries[0].ammo==37&&copy.ms.sentries[0].shots==143&&std::fabs(copy.ms.sentries[0].pitch-.35f)<.001f,"PvP snapshot preserves finite rounds shot serial pitch and health");
    g.pvpStop();g.gameMode=MODE_ZOMBIE;g.demo=false;g.waveScaling=false;g.wave=6;g.player.health=100;g.playerSpawn={};g.waveSupportReset();g.waveSupportStart();
    auto& paid=g.waveSupport.defense;paid=ModeSentry();paid.id=-1;paid.pos=g.waveSupport.station;paid.expire=g.waveSupport.clock+45;paid.yaw=-PI*.5f;paid.ammo=1;
    Enemy enemy;enemy.pos=paid.pos+Vec3(0,0,-8);enemy.alive=true;enemy.zombie=true;enemy.health=enemy.maxHealth=10000;g.enemies.clear();g.enemies.push_back(enemy);
    for(int i=0;i<30;i++)g.waveSupportUpdate(.1f);
    check(paid.shots==1&&paid.ammo==0&&g.enemies[0].health<10000,"paid sentry stops firing when its finite ammunition runs out");
    g.enemies[0].pos=paid.pos+Vec3(1,0,0);const float hp=paid.hp;g.waveSupportUpdate(.1f);
    check(paid.hp<hp,"zombies can damage a paid sentry even after its ammunition runs dry");
    paid.hp=63;paid.ammo=17;paid.shots=208;paid.pitch=.3f;paid.expire=g.waveSupport.clock+7;g.waveSupport.supply=g.waveSupport.appliedSupply=2;g.score=1040;
    const float clock=g.waveSupport.clock,expiry=paid.expire;const int sequence=g.waveSupport.sequence;
    const std::string snapshot=g.waveSupportEncode();check(g.waveSupport.sequence==sequence,"checkpoint encoding is read-only and does not consume a replication serial");
    paid.hp=0;paid.ammo=0;g.waveSupport.clock+=100;g.weapons[W_M4].reserve=0;
    check(g.waveSupportRestore(snapshot)&&g.waveSupport.defense.hp==63&&g.waveSupport.defense.ammo==17&&g.waveSupport.defense.shots==208&&std::fabs(g.waveSupport.clock-clock)<.002f&&std::fabs(g.waveSupport.defense.expire-expiry)<.002f&&g.waveSupport.appliedSupply==2&&g.weapons[W_M4].reserve==0,"restored paid sentry retains damage rounds and remaining lifetime without replaying supply grants");
    check(!g.waveSupportRestore(snapshot+" extra")&&g.waveSupport.defense.ammo==17,"malformed checkpoint leaves the existing equipment untouched");

    // A real reliable request proves that clients cannot choose damage values.
    Net client;g.enemies.clear();g.player.pos={8,0,0};g.player.health=100;g.throwEpoch=9012;g.matchApplied.friendlyFire=true;g.waveSupport.defense.pos={};g.waveSupport.station={};g.waveSupport.defense.hp=150;g.waveSupport.defense.expire=g.waveSupport.clock+100;
    bool opened=g.net.host(26994,true,0,"SENTRY HOST");check(opened,"equipment regression opens actual UDP host");
    if(opened) {
        g.net.setPassword("SENTRY");client.setJoinPassword("SENTRY");client.beginJoin(26994,"127.0.0.1","GUNNER");
        const float pitch=std::atan2(-.5f,5.f);client.pushLocal(0,0,5,0,pitch,100,true,W_M4,0,0);
        auto pump=[&](int duration){DWORD end=GetTickCount()+duration;do{g.net.update(0);client.update(0);g.sentryNetPump();Sleep(2);}while((int)(end-GetTickCount())>0);};pump(800);
        check(client.status()==NET_READY,"equipment shooter completes authenticated UDP handshake");
        if(client.status()==NET_READY) {
            const int sender=client.myId();auto* peer=g.net.findById(sender);const int life=peer?peer->deaths+1:0;
            const Vec3 origin(0,1.6f,5),direction(0,std::sin(pitch),-std::cos(pitch));
            std::ostringstream out;out<<"MI ST 9012 "<<life<<" 1 -1 0 0 0 "<<origin.x<<' '<<origin.y<<' '<<origin.z<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;
            client.sendModeInput(out.str());pump(350);const float damaged=g.waveSupport.defense.hp;
            check(damaged<150&&damaged>0,"authenticated client firearm request is resolved with bounded host weapon damage");
            client.sendModeInput(out.str());pump(200);check(g.waveSupport.defense.hp==damaged,"reliable request replay cannot damage the same turret twice");
            client.sendModeInput("MI ST 9012 "+std::to_string(life)+" 2 -1 -7 0 0 0 1.6 5 0 0 -1");pump(200);
            check(g.waveSupport.defense.hp==damaged,"wrong-life special-weapon claim cannot bypass shared damage validation");
        }
        client.leave();g.net.leave();
    }
    g.pvpStop();g_set=savedSettings;prog::g_prof=savedProfile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;
    logLine("[sentrytest] ---- %d pass, %d fail ----",passed,failed);return failed;
}
