#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runZombieCoopChecks(Game&) {
    int failures=0;
    auto check=[&](bool ok,const char* name){logLine("[zombietest] %s coop director: %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    g.bounds={-35,35,-35,35};g.gameMode=MODE_ZOMBIE;g.state=ST_PLAY;g.demo=false;
    g.player.pos={0,0,0};g.player.health=100;g.player.armor=0;g.wave=2;g.waveScaling=false;
    g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();g.buildNavGrid();
    g.matchApplied.maxPlayers=3;g.matchApplied.autoBalance=false;
    const int id=g.msAddBot(0,2);const int second=g.msAddBot(1,1);
    check(id==20&&second==21&&g.msBotCount()==2&&g.msAddBot(0,1)<0,"companions share the human/bot capacity and stable roster slots");
    check(g.aliveEnemies()==0,"friendly teammates never keep a zombie wave alive");
    auto ally=[&]()->Enemy*{for(auto& a:g.enemies)if(a.coopBotId==id&&a.alive)return &a;return nullptr;};
    const float hp=ally()?ally()->health:0;
    if(ally())g.damageEnemy(*ally(),1000,false,ally()->pos);
    check(ally()&&ally()->health==hp,"player fire and blast callbacks cannot damage a teammate");
    Enemy zombie=g.makeZombie(ZK_SHAMBLER,{0,0,-6});zombie.health=zombie.maxHealth=1000;
    g.enemies.push_back(zombie);const int zombieId=zombie.netId;
    if(ally()){ally()->fireTimer=0;g.zombieCompanionThink(*ally(),.1f);}
    float remaining=1000;for(const auto& a:g.enemies)if(a.netId==zombieId)remaining=a.health;
    check(remaining<1000&&g.player.health==100,"companion fires at a visible zombie without shooting the human");
    if(ally()){ally()->pos={0,0,-5.9f};ally()->health=100;}
    g.player.pos={0,0,10};
    for(auto& a:g.enemies)if(a.netId==zombieId){a.attackT=0;a.passive=false;g.zombieThink(a,.01f);break;}
    check(ally()&&ally()->health<100&&g.player.health==100,"nearby zombies can target and hurt the friendly squadmate");
    int oldNet=ally()?ally()->netId:0;g.zombieCompanionHit(id,10000);
    g.wave=3;g.zombieDirectorStart();
    check(ally()&&ally()->netId!=oldNet&&ally()->health>0,"a downed ally returns next round with a fresh network identity");
    g.wave=2;g.player.pos={0,0,0};g.player.health=40;g.zombieDirectorStart();g.zombieEventPos=g.player.pos;
    for(int i=0;i<190;i++)g.zombieDirectorUpdate(.1f);
    check(g.zombieEvent==1&&g.zombieEventProgress>=1&&g.zombieRewardWave==2&&g.player.health==75,"optional hold trial awards health and ammo once");
    int earned=g.score;g.zombieDirectorUpdate(.1f);
    check(g.score==earned,"completed trial cannot award score twice");
    g.zombieEventProgress=0;g.zombieEventTime=30;g.zombieEventPos={2,0,0};
    g.colliders={{{.9f,0,-5},{1.1f,3,5}}};g.buildCollisionGrid();g.zombieDirectorUpdate(.1f);
    check(g.zombieEventProgress==0,"trial progress cannot be captured through a solid wall");
    g.colliders.clear();g.buildCollisionGrid();
    g.wave=3;g.zombieDirectorStart();g.zombieEventPos=g.player.pos;
    for(int i=0;i<21;i++)g.zombieDirectorUpdate(.1f);
    check(g.zombieEvent==2&&g.zombieEventProgress>=1,"supply recovery rotates into the next non-boss wave");
    g.wave=4;g.toSpawn=20;g.zombieDirectorStart();
    check(g.zombieEvent==3&&g.toSpawn==15,"runner surge changes composition and lowers horde count");
    g.wave=5;g.zombieDirectorStart();check(g.zombieEvent==0,"boss rounds leave room for the existing boss encounter");

    NetBot wire;wire.id=701;wire.coopId=20;wire.pvpWeapon=W_MP7;wire.pvpSkin=2;wire.hp=150;wire.x=4;
    NetBotRepl replica;check(replica.onLine(netEncodeB(wire).c_str(),1)&&replica.bots.size()==1&&replica.bots[0].coopId==20&&replica.bots[0].pvpWeapon==W_MP7,"companion identity and held weapon survive the real snapshot codec");
    replica.markDead(701,2);check(!replica.onLine(netEncodeB(wire).c_str(),3),"late snapshots cannot resurrect the companion corpse");
    wire.id=702;check(replica.onLine(netEncodeB(wire).c_str(),3),"a new companion life bypasses the old corpse tombstone");
    NetMatch match;match.wave=3;match.mode=MODE_ZOMBIE;match.zEvent=2;match.zProgress=650;match.zTime=430;match.zReward=2;match.zx=12.25f;match.zz=-9;
    NetMatch decoded;check(netDecodeM(netEncodeM(match).c_str(),decoded)&&decoded.zEvent==2&&decoded.zProgress==650&&decoded.zReward==2&&std::fabs(decoded.zx-12.25f)<.01f,"shared trial position, time, progress and reward survive the match codec");
    g.net.m_role=NET_CLIENT;g.net.m_id=2;g.net.m_bots=replica;g.frameTime=.1f;g.net.repMatch=match;g.net.repMatchFresh=true;
    g.syncNetBots();bool replicaBody=false;for(const auto& actor:g.enemies)if(actor.netId==702)replicaBody=actor.coopBotId==20&&actor.operatorWeapon==W_MP7&&actor.operatorId==2;
    check(replicaBody&&g.zombieEvent==2&&std::fabs(g.zombieEventProgress-.65f)<.001f,"joining clients reconstruct the friendly operator and current objective");
    std::string why;check(g.msAddBot(0,1,&why)<0&&!g.msRemoveBot(id)&&why.find("HOST")!=std::string::npos,"clients cannot add or remove companions");
    g.net.m_role=NET_OFF;check(g.msRemoveBot(id)&&g.msBotCount()==1,"host/offline roster removal removes its bodies and slot");
    g.enemies.clear();g.botRoster.clear();g.player.pos={0,0,0};
    g.enemySpawnCount=1;g.enemySpawns[0]={0,0,-20};
    Enemy trapped=g.makeZombie(ZK_SHAMBLER,{0,0,-20});trapped.wdPos=trapped.pos;trapped.wdT=7.99f;trapped.passive=false;
    g.zombieThink(trapped,.02f);
    check(length(Vec3(trapped.pos.x,0,trapped.pos.z+20))>6.f,"watchdog escapes the original jam pocket even when it is the only authored spawn");

    // Exercise real admission, reliable/unreliable packets and reconstruction on
    // two independent clients, including a late join and a missed reward wave.
    auto host=std::make_unique<Game>(),first=std::make_unique<Game>(),late=std::make_unique<Game>();
    Game& h=*host;Game& c=*first;Game& l=*late;
    for(Game* peer:{&h,&c,&l}) {
        peer->gameMode=MODE_ZOMBIE;peer->state=ST_PLAY;peer->demo=false;peer->hostilesEnabled=false;
        peer->player.health=100;peer->player.pos={0,0,0};peer->player.armor=0;peer->wave=2;
        peer->bounds={-35,35,-35,35};peer->buildCollisionGrid();peer->matchApplied.maxPlayers=4;
    }
    int port=25981;bool bound=false;
    for(;port<25991&&!bound;port++)bound=h.net.host(port,true,0,"ZOMBIE_HOST");port--;
    check(bound,"real UDP zombie host binds");
    if(bound) {
        c.net.beginJoin(port,"127.0.0.1","ZOMBIE_ONE");
        auto pump=[&](int milliseconds) {
            ULONGLONG end=GetTickCount64()+milliseconds,prior=GetTickCount64();
            do {
                Sleep(2);const ULONGLONG now=GetTickCount64();const float dt=(now-prior)*.001f;prior=now;
                for(Game* peer:{&h,&c,&l}){peer->frameTime=dt;peer->gameTime+=dt;if(peer->net.active()){peer->netPushLocal();peer->net.update(0);}}
                h.msReserveHumanSlots();h.netSendBots();
                c.syncNetBots();l.syncNetBots();
            }while(GetTickCount64()<end);
        };
        pump(450);check(c.net.status()==NET_READY&&h.msHumanCount()==2,"first human joins the actual UDP zombie session");
        if(c.net.status()==NET_READY) {
            const int firstId=h.msAddBot(0,2),newest=h.msAddBot(0,1);
            h.zombieDirectorStart();for(int i=0;i<36;i++)h.zombieDirectorUpdate(.1f);
            pump(400);
            auto friendly=[&](Game& peer,int wanted){for(const auto& actor:peer.enemies)if(actor.coopBotId==wanted&&actor.alive&&actor.operatorWeapon>=0)return true;return false;};
            check(firstId==20&&newest==21&&friendly(c,firstId)&&friendly(c,newest)&&c.zombieEvent==1&&c.zombieEventProgress>.19f,"real snapshots deliver both friendly operators and accumulated trial progress");
            l.net.beginJoin(port,"127.0.0.1","ZOMBIE_LATE");pump(600);
            check(l.net.status()==NET_READY&&h.msHumanCount()==3&&h.msBotCount()==1&&friendly(l,firstId)&&l.zombieEventProgress>.19f,"late join reconstructs objective and reserves the human slot by removing newest bot");
            bool gone=true;for(const auto& actor:c.enemies)if(actor.coopBotId==newest&&actor.alive)gone=false;
            check(gone,"authoritative removal reaches the already-connected client");
            c.player.health=l.player.health=40;
            h.zombieDirectorReward();h.wave=3;h.zombieDirectorStart();pump(650);
            check(c.wave==3&&l.wave==3&&c.zombieRewardWave==2&&l.zombieRewardWave==2&&c.player.health==75&&l.player.health==75,"both clients receive a missed-wave trial reward after the host already advanced");
            pump(350);check(c.player.health==75&&l.player.health==75,"repeated UDP snapshots never grant trial health twice");
            std::string denial;check(c.msAddBot(0,1,&denial)<0&&!c.msRemoveBot(firstId),"a connected client cannot manage the host companion roster");
            int previousBody=0;for(const auto& actor:h.enemies)if(actor.coopBotId==firstId&&actor.alive)previousBody=actor.netId;
            h.zombieCompanionHit(firstId,10000);pump(180);h.wave=4;h.zombieDirectorStart();pump(400);
            int nextBody=0;for(const auto& actor:c.enemies)if(actor.coopBotId==firstId&&actor.alive)nextBody=actor.netId;
            check(nextBody>0&&nextBody!=previousBody&&friendly(l,firstId),"real UDP recovery restores a new live companion on both peers after its death tombstone");
        }
        for(Game* peer:{&h,&c,&l})peer->net.leave();
    }
    return failures;
}
