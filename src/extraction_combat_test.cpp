#include "game.h"
#include "mapdef.h"
#include "extraction_assets.h"
#include "extraction_combat.h"
#include <cmath>
#include <limits>
#include <memory>
#include <sstream>

namespace {
struct CombatChecks {
    int pass=0,fail=0;
    void check(const char* label,bool ok){(ok?pass:fail)++;logLine("[excombat-test] %s %s",ok?"PASS":"FAIL",label);}
    int finish(const char* suite){logLine("[excombat-test] %s: %d pass, %d fail",suite,pass,fail);return fail;}
};
Enemy spitterAt(Vec3 pos,Vec3 aim){Enemy e;e.creature=XC_SPITTER;e.pos=pos;e.scale=EX_CREATURES[XC_SPITTER].scale;e.atkAim=aim;e.yaw=std::atan2(pos.x-aim.x,pos.z-aim.z);e.atkKind=3;e.tele=1;return e;}
bool close(Vec3 a,Vec3 b,float tolerance=.025f){return length(a-b)<tolerance;}
}

int runExtractionCombatTests(Game&) {
    CombatChecks test;
    // Wire validation is independent of sockets; rejected messages must not
    // partially replace a prior authoritative snapshot.
    ExAttackEvent original;original.id=19;original.kind=EX_FX_POISON_IMPACT;original.source=XC_SPITTER;original.pos={1,1,27};original.radius=2.8f;original.intensity=1;
    ExAttackEvent decoded;
    test.check("XE round trip preserves authoritative impact fields",exAttackDecode(exAttackEncode(41,original),41,decoded)&&decoded.id==19&&decoded.kind==EX_FX_POISON_IMPACT&&close(decoded.pos,original.pos)&&decoded.source==XC_SPITTER);
    const char* invalidEvents[]={"XE 40 20 3 4 1 1 27 2.8 1","XE 41 0 3 4 1 1 27 2.8 1","XE 41 20 99 4 1 1 27 2.8 1",
        "XE 41 20 3 99 1 1 27 2.8 1","XE 41 20 3 4 128 1 27 2.8 1","XE 41 20 3 4 1 -4 27 2.8 1",
        "XE 41 20 3 4 nan 1 27 2.8 1","XE 41 20 3 4 1 1 27 99 1","XE 41 20 3 4 1 1 27 2.8 inf","XE 41 20 3 4 1 1 27 2.8 1 extra","XE 41"};
    bool atomic=true;for(const char* line:invalidEvents){auto before=decoded;atomic&=!exAttackDecode(line,41,decoded)&&decoded.id==before.id&&decoded.kind==before.kind&&close(decoded.pos,before.pos);}
    test.check("malformed/out-of-epoch XE packets are rejected atomically",atomic);
    ExToxicProjectile p;p.id=8;p.source=XC_SPITTER;p.pos={1,1,24};p.vel={2,-1,17};p.life=2;p.radius=2.8f;
    std::vector<ExToxicProjectile> replica;int seq=0;
    test.check("XP round trip preserves projectile id position velocity and lifetime",exProjectilesDecode(exProjectilesEncode(41,7,{p}),41,seq,replica)&&seq==7&&replica.size()==1&&replica[0].id==p.id&&close(replica[0].pos,p.pos)&&close(replica[0].vel,p.vel)&&replica[0].life==2);
    const char* invalidProjectiles[]={"XP 40 8 0","XP 41 7 0","XP 41 6 0","XP 41 10000001 0","XP 41 8 9","XP 41 8 -1","XP 41 8 1 1 4 0 1 27 0 0 101 2 2.8",
        "XP 41 8 1 1 4 0 1 27 0 0 10 5 2.8","XP 41 8 1 1 4 0 1 27 0 0 10 2 6","XP 41 8 1 1 4 nan 1 27 0 0 10 2 2.8",
        "XP 41 8 1 1 4 0 1 27 0 0 10 2 2.8 trailing","XP 41 8 1","XP 41 8 2 1 4 0 1 27 0 0 10 2 2.8 1 4 0 1 27 0 0 10 2 2.8"};
    atomic=true;for(const char* line:invalidProjectiles){std::string before=exProjectilesEncode(41,seq,replica);atomic&=!exProjectilesDecode(line,41,seq,replica)&&exProjectilesEncode(41,seq,replica)==before;}
    test.check("malformed stale duplicated and oversized XP packets preserve prior state",atomic);
    std::vector<ExToxicProjectile> maximum;
    for(int i=0;i<8;i++){auto x=p;x.id=10000000-i;x.pos={-127.9f,63.9f,-399.9f};x.vel={-99.9f,99.9f,-99.9f};maximum.push_back(x);}
    auto wire=exProjectilesEncode(41,8,maximum);
    test.check("eight-projectile snapshot fits actual 1000-byte transport bound",wire.size()<=1000&&exProjectilesDecode(wire,41,seq,replica)&&replica.size()==8);
    test.check("newer empty XP snapshot retires every old projectile",exProjectilesDecode("XP 41 9 0",41,seq,replica)&&replica.empty());

    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.gameMode=MODE_EXTRACTION;g.mapIndex=mapDefByKey("blackwater")->id;g.difficulty=DIFF_REGULAR;g.demo=false;
    g.buildLevel();g.resetGame();g.state=ST_PLAY;g.extractionStart();
    const auto mapColliders=g.colliders;
    auto reset=[&](){
        g.colliders=mapColliders;g.buildCollisionGrid();g.extractionStart();g.state=ST_PLAY;g.clearGameplayInput();g.exSeenStage=0;g.exSpawnT=1000;
        g.player.pos={0,0,27};g.player.vel={};g.player.health=100;g.player.armor=0;g.spawnShield=0;
        auto& life=g.exLife.slots[1];life.present=true;life.status=XL_ACTIVE;life.health=100;life.armor=0;life.shield=0;life.pos=g.player.pos;
    };
    auto advanceProjectile=[&](){for(int i=0;i<160&&!g.exCombat.projectiles.empty();i++)g.extractionCombatUpdate(.02f);};
    reset();Enemy enemy=spitterAt({0,0,13},g.player.pos);Vec3 mouth=extractionAttackMouth(enemy);g.extractionLaunchToxic(enemy);
    test.check("actual launch starts at animated mouth without immediate pool or damage",g.exCombat.projectiles.size()==1&&close(g.exCombat.projectiles[0].pos,mouth,.001f)&&g.exHazards.empty()&&g.player.health==100);
    if(!g.exCombat.projectiles.empty()) {
        auto start=g.exCombat.projectiles[0];g.extractionCombatUpdate(.1f);
        Vec3 expected=start.pos+start.vel*.1f+Vec3(0,-.025f,0);
        test.check("toxic projectile follows the actual gravity trajectory",g.exCombat.projectiles.size()==1&&close(g.exCombat.projectiles[0].pos,expected,.002f)&&std::fabs(g.exCombat.projectiles[0].vel.y-(start.vel.y-.5f))<.002f);
    } else test.check("toxic projectile follows the actual gravity trajectory",false);
    advanceProjectile();
    test.check("body collision consumes projectile and creates one impact pool",g.exCombat.projectiles.empty()&&g.exHazards.size()==1&&length(g.exHazards[0].pos-g.player.pos)<.2f&&g.exCombat.presented==2);
    test.check("normal poison pool retains weapon-independent thirteen damage",g.exHazards.size()==1&&std::fabs(g.exHazards[0].damage-13)<.001f);
    g.extractionUpdate(.01f);
    test.check("real poison pool applies first authoritative tick once",std::fabs(g.player.health-87)<.01f&&std::fabs(g.exLife.slots[1].health-87)<.01f);
    for(int i=0;i<10;i++)g.extractionUpdate(.05f);
    test.check("spent projectile and sub-second pool updates cannot duplicate damage",g.exCombat.projectiles.empty()&&g.exHazards.size()==1&&std::fabs(g.player.health-87)<.01f&&g.exCombat.presented==2);
    for(int i=0;i<11;i++)g.extractionUpdate(.05f);
    test.check("lingering poison schedules exactly one subsequent one-second tick",std::fabs(g.player.health-74)<.01f);
    reset();enemy=spitterAt({0,0,13},g.player.pos);g.extractionLaunchToxic(enemy);g.player.pos={8,0,27};advanceProjectile();g.extractionUpdate(.01f);
    test.check("dodging launched poison leaves old target point without secret player hit",g.exCombat.projectiles.empty()&&g.exHazards.size()==1&&g.player.health==100&&length(g.exHazards[0].pos-g.player.pos)>6);
    reset();g.colliders.push_back({{-3,0,21.8f},{3,5,22.2f}});g.buildCollisionGrid();enemy=spitterAt({0,0,13},g.player.pos);g.extractionLaunchToxic(enemy);advanceProjectile();g.extractionUpdate(.01f);
    test.check("solid wall stops the actual toxic projectile on its near side",g.exCombat.projectiles.empty()&&g.exHazards.size()==1&&g.exHazards[0].pos.z<21.8f&&g.player.health==100);
    const ExEffectPulse* wallSplash=nullptr;
    for(const auto& pulse:g.exEffects.pulses)if(pulse.active()&&pulse.kind==EX_FX_POISON_IMPACT)wallSplash=&pulse;
    test.check("wall splash stays at contact while its damage pool settles onto the visible floor",g.exHazards.size()==1&&wallSplash&&g.exHazards[0].pos.y>=0&&g.exHazards[0].pos.y<.1f&&wallSplash->pos.y>g.exHazards[0].pos.y+.5f&&g.lineOfSight(wallSplash->pos,g.exHazards[0].pos));
    reset();g.colliders.push_back({{-3,0,21.8f},{3,8,22.2f}});g.buildCollisionGrid();
    p.id=1;p.pos={0,5.5f,20};p.vel={0,0,20};p.life=1;p.radius=2.8f;p.damage=13;g.exCombat.projectiles.push_back(p);advanceProjectile();
    test.check("high wall contact cannot create a floating or excessive-drop poison pool",g.exCombat.projectiles.empty()&&g.exHazards.empty()&&g.exCombat.presented==1);
    reset();p.id=1;p.pos={5,1,25};p.vel={0,-8,0};p.life=1;p.radius=2.8f;p.damage=13;g.exCombat.projectiles.push_back(p);advanceProjectile();
    test.check("descending poison collides with the actual map floor",g.exCombat.projectiles.empty()&&g.exHazards.size()==1&&g.exHazards[0].pos.y>=0&&g.exHazards[0].pos.y<.6f);
    reset();p.pos=g.player.pos+Vec3(.42f,2.1f,.42f);p.vel={0,-15,0};p.life=1;g.exCombat.projectiles.push_back(p);g.extractionCombatUpdate(.03f);
    test.check("diagonal corner outside the player capsule is a grazing miss",g.exCombat.projectiles.size()==1&&g.exHazards.empty());
    reset();for(int i=0;i<40;i++)g.extractionLaunchToxic(spitterAt({0,0,13},g.player.pos));
    test.check("actual launch path enforces eight-projectile limit and finite event count",g.exCombat.projectiles.size()==8&&g.exCombat.presented==8&&g.exCombat.nextProjectile==9);
    reset();enemy=spitterAt({0,0,13},g.player.pos);mouth=extractionAttackMouth(enemy);g.colliders.push_back({mouth-Vec3(.35f),mouth+Vec3(.35f)});g.buildCollisionGrid();g.extractionLaunchToxic(enemy);
    test.check("mouth embedded in cover cannot launch from the far side",g.exCombat.projectiles.empty()&&g.exCombat.presented==0);
    reset();float health=g.player.health;for(int kind=0;kind<EX_FX_COUNT;kind++)g.extractionAttackEvent(kind,g.player.pos,3,XC_SPITTER,1);
    test.check("every presentation event kind leaves gameplay health untouched",g.player.health==health&&g.exLife.slots[1].health==health&&g.exHazards.empty());
    bool resultsClean=true;
    for(int result:{1,2}) {
        reset();g.extractionLaunchToxic(spitterAt({0,0,13},g.player.pos));
        g.extractionAttackEvent(EX_FX_SLAM,g.player.pos,3,XC_WARDEN,1);
        const unsigned events=g.exCombat.presented;g.ex.result=result;
        g.extractionUpdate(.1f);
        resultsClean&=g.exCombat.projectiles.empty();
        for(int frame=0;frame<20;frame++)g.extractionUpdate(.1f);
        for(const auto& pulse:g.exEffects.pulses)resultsClean&=!pulse.active();
        for(const auto& trail:g.exEffects.trails)resultsClean&=trail.id==0;
        resultsClean&=g.exCombat.presented==events&&g.exHazards.empty()&&g.player.health==100;
    }
    test.check("victory and failure retire live projectiles and expire their effects through real mission updates",resultsClean);
    auto beginSlam=[&](){
        reset();g.extractionSpawn(XC_WARDEN,{0,0,23});
        if(g.enemies.empty())return false;
        // Warden alternates charge then slam; arrange the previous charge,
        // allowing the real AI to choose and execute its follow-up attack.
        g.enemies.back().atkKind=2;g.enemies.back().atkCd=0;g.extractionEnemies(.01f);
        return g.enemies.back().atkKind==5&&g.enemies.back().atkT>1.5f;
    };
    auto finishWindup=[&](){for(int frame=0;frame<110&&!g.enemies.empty()&&g.enemies[0].atkT>.05f;frame++)g.extractionEnemies(.02f);};
    bool slamStarted=beginSlam();finishWindup();
    test.check("actual Warden AI selects a long slam windup without early damage",slamStarted&&g.player.health==100&&g.exHazards.empty()&&g.exCombat.presented==1);
    g.extractionEnemies(.08f);
    const float slamHealth=100-EX_CREATURES[XC_WARDEN].damage;
    test.check("actual slam deals one radius hit exactly when the windup completes",std::fabs(g.player.health-slamHealth)<.01f&&g.exCombat.presented==2&&!g.enemies.empty()&&g.enemies[0].exRecover>2);
    for(int i=0;i<10;i++)g.extractionEnemies(.05f);
    test.check("boss recovery frames cannot repeat the completed slam hit",std::fabs(g.player.health-slamHealth)<.01f&&g.exCombat.presented==2);
    // These are the eruptions authored by that real slam, not separately
    // injected explosion callbacks. Move onto exactly one marked patch.
    const size_t patches=g.exHazards.size();unsigned beforeEruption=g.exCombat.presented;
    g.enemies.clear();g.player.health=g.exLife.slots[1].health=100;
    if(patches)g.player.pos=g.exHazards[0].pos;
    for(int i=0;i<100&&!g.exHazards.empty()&&g.exHazards[0].delay>.05f;i++)g.extractionUpdate(.02f);
    test.check("slam-created ground eruptions warn before dealing damage",patches==3&&g.player.health==100&&g.exCombat.presented==beforeEruption);
    g.extractionUpdate(.08f);
    test.check("one eruption at the occupied patch applies one eighteen-damage hit",patches==3&&std::fabs(g.player.health-82)<.01f&&g.exCombat.presented==beforeEruption+patches);
    for(int i=0;i<15;i++)g.extractionUpdate(.1f);
    test.check("eruption aftermath expires without repeated damage or event replay",g.exHazards.empty()&&std::fabs(g.player.health-82)<.01f&&g.exCombat.presented==beforeEruption+patches);
    slamStarted=beginSlam();g.player.pos={8.6f,0,23};finishWindup();g.extractionEnemies(.08f);
    test.check("moving outside the actual eight-metre boss radius dodges its slam",slamStarted&&g.player.health==100&&g.exCombat.presented==2);
    slamStarted=beginSlam();g.colliders.push_back({{-3,0,24.8f},{3,4,25.2f}});g.buildCollisionGrid();finishWindup();g.extractionEnemies(.08f);
    test.check("solid cover acquired during windup blocks the boss slam damage",slamStarted&&g.player.health==100&&g.exCombat.presented==2);
    g.net.leave();return test.finish("solo combat");
}

int runExtractionCombatNetTests(Game&) {
    CombatChecks test;auto host=std::make_unique<Game>(),client=std::make_unique<Game>();Game& g=*host;Game& c=*client;
    for(Game* game:{&g,&c}){game->gameMode=MODE_EXTRACTION;game->mapIndex=mapDefByKey("blackwater")->id;game->difficulty=DIFF_REGULAR;game->demo=false;game->buildLevel();game->resetGame();game->state=ST_PLAY;}
    constexpr int port=25946;
    if(!g.net.host(port,true,g.mapIndex,"COMBAT_HOST")){test.check("bind real UDP combat host",false);return test.finish("UDP combat");}
    // Match callbacks belong to this connection, not the prior/offline session.
    g.extractionStart();test.check("combat host binds extraction damage authority after transport startup",bool(g.net.damageAuthority));
    g.net.setZombieMode(2);c.net.beginJoin(port,"127.0.0.1","COMBAT_CLIENT");
    auto pump=[&](int ms){DWORD end=GetTickCount()+ms;do{g.net.update(0);c.net.update(0);Sleep(2);}while((int)(end-GetTickCount())>0);};
    pump(700);test.check("real UDP handshake selects Blackwater",c.net.status()==NET_READY&&c.net.zombieMode()==2);
    if(c.net.status()!=NET_READY){g.net.leave();c.net.leave();return test.finish("UDP combat");}
    c.extractionStart();
    auto tick=[&](float dt){g.frameTime=c.frameTime=dt;g.gameTime+=dt;c.gameTime+=dt;g.netPushLocal();c.netPushLocal();pump(6);g.netHandleEvents();c.netHandleEvents();g.extractionUpdate(dt);pump(6);c.extractionUpdate(dt);};
    for(int i=0;i<25;i++)tick(.05f);
    const int hid=g.net.myId(),cid=c.net.myId();
    test.check("host mission epoch and client life slot converge",c.exReceived&&c.ex.epoch==g.ex.epoch&&g.exLife.slots[cid].present);
    g.player.pos={-10,0,27};c.player.pos={0,0,27};g.player.vel=c.player.vel={};g.spawnShield=c.spawnShield=0;
    for(int id:{hid,cid}){auto& s=g.exLife.slots[id];s.health=100;s.armor=0;s.shield=0;s.quiet=0;s.status=XL_ACTIVE;}
    g.exLife.dirty=true;g.exSpawnT=c.exSpawnT=1000;g.clearGameplayInput();c.clearGameplayInput();
    for(int i=0;i<12;i++)tick(.05f);
    Enemy enemy=spitterAt({0,0,13},c.player.pos);
    c.extractionLaunchToxic(enemy);c.extractionAttackEvent(EX_FX_SLAM,c.player.pos,3,XC_CHOIR,1);
    test.check("LAN client cannot author projectiles or combat events",c.exCombat.projectiles.empty()&&c.exCombat.presented==0);
    ExToxicProjectile fake;fake.id=50;fake.pos=c.player.pos+Vec3(0,.3f,0);fake.vel={0,-10,0};fake.life=1;c.exCombat.projectiles.push_back(fake);
    c.extractionCombatUpdate(.1f);
    test.check("client extrapolation cannot create impact hazards or damage",c.exHazards.empty()&&c.player.health==100&&g.exLife.slots[cid].health==100);
    c.exCombat.reset();c.exEffects.reset();g.exCombat.reset();g.exEffects.reset();
    g.net.setTestImpairment(.12f,.10f,9041);c.net.setTestImpairment(.10f,.08f,9042);
    g.extractionLaunchToxic(enemy);
    for(int i=0;i<35&&(c.exCombat.projectiles.empty()||c.exCombat.presented==0);i++){g.exCombat.syncT=0;g.extractionCombatUpdate(0);pump(40);c.extractionUpdate(0);}
    test.check("real launch event reaches client once under loss and duplication",g.exCombat.presented==1&&c.exCombat.presented==1);
    test.check("host and client share the same live projectile id position and velocity",g.exCombat.projectiles.size()==1&&c.exCombat.projectiles.size()==1&&g.exCombat.projectiles[0].id==c.exCombat.projectiles[0].id&&close(g.exCombat.projectiles[0].pos,c.exCombat.projectiles[0].pos)&&close(g.exCombat.projectiles[0].vel,c.exCombat.projectiles[0].vel));
    test.check("replicated launch applies no early damage on either peer",g.exHazards.empty()&&c.exHazards.empty()&&g.exLife.slots[cid].health==100&&c.player.health==100);
    for(int i=0;i<100&&g.exCombat.projectiles.size();i++)tick(.02f);
    // Advance a quarter-second of game time while allowing reliable resends in
    // wall time. This also exercises periodic empty-XP retries after packet loss,
    // without crossing the pool's next one-second damage boundary.
    for(int i=0;i<50;i++){tick(.005f);pump(20);}
    float expected=100-13*extractionDamageScale(2);
    test.check("real projectile impact retires on host and client",g.exCombat.projectiles.empty()&&c.exCombat.projectiles.empty()&&g.exHazards.size()==1);
    test.check("impact effect is delivered exactly once to both peers",g.exCombat.presented==2&&c.exCombat.presented==2);
    test.check("remote poison health equals the single authoritative tick",std::fabs(g.exLife.slots[cid].health-expected)<.02f&&std::fabs(c.player.health-expected)<.02f&&g.player.health==100);
    // Replay the same authoritative event through real sockets; duplicate visual
    // packets must not replay particles or reapply health on the remote client.
    ExAttackEvent replay;replay.id=2;replay.kind=EX_FX_POISON_IMPACT;replay.source=XC_SPITTER;replay.pos=c.player.pos;replay.radius=2.8f;replay.intensity=1;
    auto encoded=exAttackEncode(g.ex.epoch,replay);size_t particles=c.fx.ps.size();unsigned presented=c.exCombat.presented;
    for(int i=0;i<6;i++)g.net.sendExtraction(encoded,true);
    for(int i=0;i<35;i++){tick(.005f);pump(20);}
    test.check("duplicate UDP impact events cannot replay effects or health",c.exCombat.presented==presented&&c.fx.ps.size()==particles&&std::fabs(c.player.health-expected)<.02f&&std::fabs(g.exLife.slots[cid].health-expected)<.02f);
    // Continue on the same impaired connection through a real boss AI windup,
    // authoritative slam and replicated health; no direct damage injection.
    g.exHazards.clear();c.exHazards.clear();g.enemies.clear();c.enemies.clear();
    g.player.pos={-10,0,27};c.player.pos={0,0,27};
    for(int id:{hid,cid}){auto& s=g.exLife.slots[id];s.health=100;s.armor=0;s.shield=0;s.quiet=0;}
    g.exLife.dirty=true;for(int i=0;i<40;i++){tick(.005f);pump(15);}
    unsigned hostBefore=g.exCombat.presented,clientBefore=c.exCombat.presented;
    g.extractionSpawn(XC_WARDEN,{0,0,23});int bossId=g.enemies.empty()?-1:g.enemies[0].netId;
    if(!g.enemies.empty()){g.enemies[0].atkKind=2;g.enemies[0].atkCd=0;}
    auto bossTick=[&](float dt){g.extractionEnemies(dt);g.netSendBots();tick(dt);c.syncNetBots();c.extractionEnemies(dt);};
    bossTick(.01f);for(int i=0;i<110&&!g.enemies.empty()&&g.enemies[0].atkT>.05f;i++)bossTick(.02f);
    const Enemy* remoteBoss=nullptr;for(const auto& actor:c.enemies)if(actor.netId==bossId)remoteBoss=&actor;
    test.check("LAN boss windup replicates before either peer takes slam damage",remoteBoss&&remoteBoss->atkKind==5&&remoteBoss->tele>0&&g.exCombat.presented==hostBefore+1&&c.exCombat.presented==clientBefore+1&&g.exLife.slots[cid].health==100&&c.player.health==100);
    bossTick(.08f);for(int i=0;i<40;i++){tick(.005f);pump(20);}
    float bossExpected=100-EX_CREATURES[XC_WARDEN].damage*extractionDamageScale(2);
    test.check("real LAN boss slam event and single health result agree under loss",g.exCombat.presented==hostBefore+2&&c.exCombat.presented==clientBefore+2&&std::fabs(g.exLife.slots[cid].health-bossExpected)<.02f&&std::fabs(c.player.health-bossExpected)<.02f&&g.player.health==100);
    replay.id=g.exCombat.nextEvent-1;replay.kind=EX_FX_SLAM;replay.source=XC_WARDEN;replay.pos={0,0,23};replay.radius=8;replay.intensity=1.8f;
    for(int i=0;i<4;i++)g.net.sendExtraction(exAttackEncode(g.ex.epoch,replay),true);
    for(int i=0;i<30;i++){tick(.005f);pump(20);}
    test.check("replayed LAN slam cannot duplicate its event or damage",g.exCombat.presented==hostBefore+2&&c.exCombat.presented==clientBefore+2&&std::fabs(c.player.health-bossExpected)<.02f&&std::fabs(g.exLife.slots[cid].health-bossExpected)<.02f);
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);
    // Hold an actual received snapshot while wall time advances. Cosmetic pose
    // clocks must move even when game time is frozen, without advancing combat.
    NetBot pose;pose.id=9001;pose.creature=XC_SPITTER;pose.attack=3;pose.tele=.25f;
    pose.hp=pose.maxhp=100;pose.x=6;pose.z=27;
    NetBot ordinary;ordinary.id=9002;ordinary.type=ET_BOSS;ordinary.tele=2.4f;ordinary.x=-6;ordinary.z=27;
    auto actor=[&](int id)->Enemy*{for(auto& e:c.enemies)if(e.netId==id)return &e;return nullptr;};
    auto snapshot=[&](){g.net.sendBots({pose,ordinary});pump(25);c.syncNetBots();};
    float unchangedHealth=c.player.health;unsigned unchangedEvents=c.exCombat.presented;
    snapshot();Enemy* visual=actor(pose.id);float initial=visual?visual->tele:0;
    Sleep(45);c.syncNetBots();visual=actor(pose.id);
    bool rawUnchanged=false;for(const auto& b:c.net.replBots())if(b.id==pose.id)rawUnchanged=b.tele==pose.tele;
    test.check("one received UDP snapshot animates between packets without changing authority",
        visual&&visual->tele>initial+.01f&&visual->atkT==visual->tele&&rawUnchanged&&
        c.player.health==unchangedHealth&&c.exCombat.presented==unchangedEvents);
    Sleep(210);c.syncNetBots();visual=actor(pose.id);
    float capped=pose.tele+.20f/EX_CREATURES[pose.creature].windup;
    test.check("stale UDP pose extrapolation is bounded to two snapshot intervals",visual&&std::fabs(visual->tele-capped)<.002f);
    pose.tele=.99f;snapshot();Sleep(25);c.syncNetBots();visual=actor(pose.id);
    test.check("windup gaps hold before impact and cannot invent a release",
        visual&&visual->tele>0&&visual->tele<1&&visual->chargeT==0&&visual->exRecover==0&&c.exCombat.presented==unchangedEvents);
    pose.tele=0;pose.attack=2;pose.charge=.05f;pose.recover=.05f;pose.recoverMax=2.8f;
    snapshot();Sleep(65);c.syncNetBots();visual=actor(pose.id);
    test.check("charge and recovery gaps cannot invent host state transitions",
        visual&&visual->tele==0&&visual->atkT==0&&visual->chargeT>0&&visual->chargeT<.01f&&visual->exRecover>0&&visual->exRecover<.01f);
    pose.attack=0;pose.charge=0;pose.recover=.25f;snapshot();visual=actor(pose.id);
    test.check("authoritative interruption immediately clears predicted attack clocks",
        visual&&visual->atkKind==0&&visual->tele==0&&visual->atkT==0&&visual->chargeT==0&&visual->exRecover>0);
    pose.recover=pose.recoverMax=0;snapshot();visual=actor(pose.id);Enemy* soldier=actor(ordinary.id);
    test.check("idle reset has no residual pose and ordinary boss telegraphs are unchanged",
        visual&&visual->exRecover==0&&visual->atkKind==0&&soldier&&soldier->atkKind==3&&std::fabs(soldier->tele-.4f)<.001f);
    // Exercise the larger encounter budget through the actual packet packer,
    // lossy UDP transport and replica; no synthetic replica insertion.
    g.enemies.clear();
    for(int i=0;i<28;i++)g.extractionSpawn(i%XC_COUNT,{float(i%7-3)*3,0,27.f-float(i/7)*3});
    g.net.setTestImpairment(.12f,.10f,9201);c.net.setTestImpairment(.10f,.08f,9202);
    bool complete=false;
    for(int attempt=0;attempt<60&&!complete;attempt++) {
        g.netBotT=0;g.netSendBots();pump(30);c.syncNetBots();complete=g.enemies.size()==28;
        for(const auto& hostActor:g.enemies) {
            Enemy* replicated=actor(hostActor.netId);
            complete&=replicated&&replicated->creature==hostActor.creature&&replicated->alive==hostActor.alive&&
                std::fabs(replicated->health-hostActor.health)<.02f&&std::fabs(replicated->maxHealth-hostActor.maxHealth)<.02f;
        }
    }
    test.check("28 real creatures converge across packed UDP snapshots under loss and duplication",complete);
    g.net.setTestImpairment(0,0);c.net.setTestImpairment(0,0);g.net.leave();c.net.leave();
    return test.finish("real UDP combat loss/duplication");
}
