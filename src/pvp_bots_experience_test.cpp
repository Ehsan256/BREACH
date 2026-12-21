// Integrated offline bot objectives use the actual Game update, movement,
// authoritative PvP health and mode rules, in an unobstructed synthetic arena.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#define private public
#include "game.h"
#undef private

int runPvpBotExperienceTests(Game&) {
    int failures=0;
    auto check=[&](bool ok,const char* name){logLine("[experiencetest] %s offline bots: %s",ok?"PASS":"FAIL",name);if(!ok)failures++;};
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;
    const Settings settings=g_set;prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    const PvpRules* original=pvpRulesForMap(0);PvpRules savedRules;if(original)savedRules=*original;
    PvpRules rules;rules.captureTime=1.5f;rules.domTickSec=1;rules.sndFreeze=.1f;
    rules.sndPlant=1.2f;rules.sndDefuse=1.5f;rules.sndInter=1;rules.hpRotate=60;
    for(int i=0;i<6;i++) {
        rules.team[0].push_back({{-28,0,-15.f+i*5},0});rules.team[1].push_back({{28,0,-15.f+i*5},PI});
        rules.ffa.push_back({{-25.f+i*10,0,-24},0});rules.ffa.push_back({{-25.f+i*10,0,24},PI});
    }
    rules.fallback=rules.ffa;
    for(int i=0;i<3;i++){PvpPoint p;p.pos={-12.f+i*12,0,0};p.radius=3;p.name=char('A'+i);rules.points.push_back(p);}
    pvpRegisterRules(0,rules);
    auto fixture=std::make_unique<Game>();Game& g=*fixture;g.mapIndex=0;g.demo=false;g.pvpBotCount=1;
    g.bounds={-40,40,-40,40};g.playerSpawn={-28,0,-28};g.colliders.clear();g.ramps.clear();g.buildCollisionGrid();g.buildNavGrid();
    auto bot=[&]()->Enemy*{for(auto& e:g.enemies)if(e.pvpBotId==20)return &e;return nullptr;};
    auto tick=[&](float seconds){for(int i=0,n=(int)std::ceil(seconds/.05f);i<n;i++){g.gameTime+=.05f;g.updateEnemies(.05f);g.pvpUpdate(.05f);}};
    auto begin=[&](int mode){g.pvpStop();g.enemies.clear();g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.player.health=100;
        bool started=g.pvpStart(mode);if(started)g.startPvpBots();g.pvpUpdate(.05f);g.updatePvpBots(0);
        g.player.pos={-28,0,-28};if(auto* e=bot())e->reaction=10000;
        for(auto& p:g.pvpm.pl)p.protectUntil=0;return started&&bot()!=nullptr;};
    auto place=[&](Vec3 p){if(auto* e=bot()){e->pos=p;e->vel={};e->path.clear();e->pathIdx=0;e->repathT=0;e->reaction=10000;if(auto* q=g.pvpm.find(20)){q->pos=p;e->pvpBotLife=q->life;}}};

    bool started=begin(PVP_DOM);place(rules.points[0].pos+Vec3(0,0,5));tick(6);
    check(started&&!g.pvpm.pts.empty()&&g.pvpm.pts[0].owner==1&&g.pvpm.find(20)->objective>0,
        "walks into and captures an unowned Domination point");

    started=begin(PVP_HP);auto order=modeHillOrder(*g.pvpm.rules);
    if(!order.empty())place(g.pvpm.rules->points[order[0]].pos+Vec3(0,0,5));tick(4);
    check(started&&g.pvpm.teamScore[1]>0&&g.pvpm.find(20)->objective>0,"enters the active Hardpoint and earns hold score");

    started=begin(PVP_KC);place({10,0,0});ModeTag tag;tag.id=100;tag.team=0;tag.pos={10,0,-4};tag.expire=30;
    g.pvpm.ms.tags.push_back(tag);tick(3);
    check(started&&g.pvpm.ms.tags.empty()&&g.pvpm.teamScore[1]==1&&g.pvpm.find(20)->objective==1,"approaches and confirms an enemy dog tag");
    place({10,0,0});tag.id=101;tag.team=1;tag.pos={10,0,-4};tag.expire=g.pvpm.t+30;
    int score=g.pvpm.find(20)->score;g.pvpm.ms.tags.push_back(tag);tick(3);
    check(g.pvpm.ms.tags.empty()&&g.pvpm.teamScore[1]==1&&g.pvpm.find(20)->score==score+10,"denies a friendly dog tag without awarding a confirm");

    started=begin(PVP_SND);
    auto* b=g.pvpm.find(20);auto* local=g.pvpm.find(g.pvpLocalId());
    if(b&&local){b->team=0;local->team=1;g.pvpm.ms.attackers=0;g.pvpm.ms.startCount[0]=g.pvpm.ms.startCount[1]=1;}
    auto sites=modeBombSites(*g.pvpm.rules);
    if(sites.size()>=2){g.pvpm.ms.carrier=-1;g.pvpm.ms.bombPos=sites[0];place(sites[0]+Vec3(0,0,4));}
    bool picked=false;for(int i=0;i<400&&!g.pvpm.ms.planted;i++){tick(.05f);picked|=g.pvpm.ms.carrier==20;}
    check(started&&picked,"closes inside the dropped-bomb pickup radius");
    check(g.pvpm.ms.planted&&g.pvpm.find(20)->objective>0,"carries the bomb to a site and completes planting");
    if(g.pvpm.ms.planted&&b&&local){b->team=1;local->team=0;place(g.pvpm.ms.bombPos+Vec3(0,0,4));}
    int previousWins=g.pvpm.ms.wins[1];
    for(int i=0;i<160&&g.pvpm.ms.roundLive;i++)tick(.05f);
    check(g.pvpm.ms.wins[1]==previousWins+1&&g.pvpm.ms.roundReason==2,"defender approaches a planted bomb and completes defusing");

    started=begin(PVP_TDM);place({10,0,0});b=g.pvpm.find(20);int life=b?b->life:0;
    bool killed=g.pvpDamage(g.pvpLocalId(),20,200,false,g.player.pos);tick(.5f);
    check(started&&killed&&b&&!b->alive&&bot()&&!bot()->alive,"death remains authoritative before the respawn delay");
    tick(1.65f);
    check(b&&b->alive&&b->life==life+1&&bot()&&bot()->pvpBotLife==b->life&&bot()->alive&&
        g.pvpBotWeapons[20].mag==WEAPONS[bot()->operatorWeapon].magSize,
        "respawn restores one matching body/life and replenishes its magazine");

    // Human respawns require an explicit request; bots retain automatic lifecycle.
    started=begin(PVP_TDM);g.player.deathTimer=0;
    if(auto* localState=g.pvpm.find(g.pvpLocalId()))localState->protectUntil=0;
    bool humanKilled=g.pvpDamage(20,g.pvpLocalId(),500,false,{10,0,0});
    tick(2.2f);
    auto* human=g.pvpm.find(g.pvpLocalId());
    check(humanKilled&&human&&!human->alive&&!human->respawnRequested,"human stays dead after delay until Space is requested");
    g.player.deathTimer=3;g.pressed[VK_SPACE]=true;g.pvpUpdate(.05f);g.pressed[VK_SPACE]=false;
    check(human&&human->alive&&g.state!=ST_DEAD,"Space requests and consumes an authoritative human spawn");

    // Infection bot fill: three bots pad a solo host into a real round.
    rules.modeMask|=1u<<PVP_INFECTION;pvpRegisterRules(0,rules);
    g.pvpBotCount=3;g.botRosterCustom=false;
    started=begin(PVP_INFECTION);
    check(started&&g.pvpm.find(20)&&g.pvpm.find(21)&&g.pvpm.find(22),
        "infection bot fill seats three bots beside a solo host");
    tick(11); // preparation (10s) plus the opening grace
    check(g.pvpm.infection.phase==INFECTION_ACTIVE&&g.pvpm.infection.playersAtStart==4,
        "filled infection round activates with four participants");
    // Force bot 20 infected beside the human: body reads as a creature and
    // the claw lands through host authority.
    auto* infBot=g.pvpm.find(20);auto* prey=g.pvpm.find(g.pvpLocalId());
    if(infBot&&prey) {
        for(auto& p:g.pvpm.pl){p.team=p.id==20?INFECTION_INFECTED:INFECTION_SURVIVOR;p.alive=true;p.protectUntil=0;}
        g.pvpm.infection.first=20;g.pvpm.infection.last=-1;
        infBot->infection.kind=infBot->infection.selected=INFECTION_RUNNER;
        infBot->health=g.pvpm.infectionHealth(20);infBot->infection.nextStrike=0;
        prey->health=100;g.player.health=100;g.player.pos={0,0,0};prey->pos={0,0,0};
        if(auto* other=g.pvpm.find(21))other->pos={28,0,28};
        if(auto* other=g.pvpm.find(22))other->pos={-28,0,28};
        place({1.2f,0,0});if(bot())bot()->reaction=0;
        tick(.3f);
        check(bot()&&bot()->zombie&&bot()->operatorWeapon<0,
            "infected bot body replicates as a creature, not a rifleman");
        check(prey->health<100||prey->team==INFECTION_INFECTED,
            "infected bot claws the survivor through host damage authority");
    }
    // A survivor bot follows the human instead of wandering alone.
    if(infBot&&prey) {
        for(auto& p:g.pvpm.pl){p.team=p.id==21?INFECTION_INFECTED:INFECTION_SURVIVOR;p.alive=true;p.protectUntil=0;}
        g.pvpm.infection.first=21;g.pvpm.infection.last=-1;
        prey->health=100;g.player.health=100;g.player.pos={-20,0,20};prey->pos={-20,0,20};
        if(auto* farPtr=g.pvpm.find(21))farPtr->pos={28,0,-28};
        place({10,0,-10});if(bot())bot()->reaction=10000;
        const float before=length(bot()->pos-g.player.pos);
        tick(4);
        check(bot()&&length(bot()->pos-g.player.pos)<before-5,
            "survivor bot closes on the human survivor it follows");
    }
    g.pvpBotCount=1;

    // Real host session proves LAN bots survive participant cleanup and replicate identity.
    g.pvpStop();g.enemies.clear();g.state=ST_PLAY;g.player.health=100;g.pvpBotCount=1;g.botRosterCustom=false;
    bool hosting=g.net.host(25961,false,0,"BOT_HOST");
    started=hosting&&g.pvpStart(PVP_TDM);if(started)g.startPvpBots();
    g.pvpUpdate(.05f);
    check(started&&bot()&&g.pvpm.find(20)&&g.pvpm.find(20)->present,"host starts a LAN bot that survives human disconnect cleanup");
    if(started&&bot()) {
        NetBot wire;wire.id=bot()->netId;wire.pvpId=20;wire.pvpTeam=g.pvpm.find(20)->team;
        wire.pvpWeapon=bot()->operatorWeapon;wire.pvpSkin=bot()->operatorId;wire.pvpLife=bot()->pvpBotLife;
        NetBotRepl replica;bool decoded=replica.onLine(netEncodeB(wire).c_str(),0);
        check(decoded&&replica.bots.size()==1&&replica.bots[0].pvpId==20&&replica.bots[0].pvpWeapon==wire.pvpWeapon&&replica.bots[0].pvpLife==wire.pvpLife,
            "LAN bot wire preserves participant, team, weapon, operator and life");
        int oldNetId=bot()->netId;auto* peerBot=g.pvpm.find(20);peerBot->protectUntil=0;
        bool down=g.pvpDamage(g.pvpLocalId(),20,500,false,g.player.pos);tick(2.2f);
        check(down&&peerBot->alive&&bot()->netId!=oldNetId,"LAN bot respawns with a new replication identity after a death tombstone");
        check(g.msAddBot(matchset::PICK_B,matchset::SKILL_NORMAL)>=20,"host can add a bot during LAN play");
        auto remoteFixture=std::make_unique<Game>();Game& remote=*remoteFixture;
        remote.net.beginJoin(25961,"127.0.0.1","BOT_CLIENT");
        for(int i=0;i<100&&remote.net.status()!=NET_READY;i++){Sleep(2);g.net.update(g.gameTime);remote.net.update(g.gameTime);}
        g.frameTime=.11f;g.netBotT=0;g.netSendBots();
        for(int i=0;i<30;i++){Sleep(2);g.net.update(g.gameTime);remote.net.update(g.gameTime);}
        remote.frameTime=.05f;remote.syncNetBots();
        bool visible=false;for(const auto& actor:remote.enemies)if(actor.pvpBotId==20&&actor.pvpBotLife==g.pvpm.find(20)->life&&actor.operatorWeapon==bot()->operatorWeapon)visible=true;
        check(remote.net.status()==NET_READY&&visible,"real UDP client receives the host bot body, equipment and respawn life");
        remote.net.leave();
    }
    g.net.leave();

    g.pvpStop();if(original)pvpRegisterRules(0,savedRules);else pvpClearRules(0);
    prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;
    return failures;
}
