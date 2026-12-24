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
#include "mapdef.h"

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

    // ---- human-like senses and aim ----
    {
        bool limited=true,overshoots=true,ordered=true,fallible=true,improves=true;
        for(int s=0;s<matchset::SKILL_COUNT;s++) {
            const auto& d=botSkillDef(s);
            float yaw=0,velocity=0,peak=0;
            for(int i=0;i<240;i++){const float before=yaw;botTurn(yaw,velocity,PI*.5f,d,1/60.f);limited&=std::fabs(yaw-before)<=deg2rad(d.turn)/60+.0001f;peak=std::max(peak,yaw);}
            overshoots&=peak>PI*.5f+deg2rad(.5f)&&peak<PI*.5f+deg2rad(8)&&std::fabs(yaw-PI*.5f)<.01f;
            BotMind fresh,settled;settled.settle=30;
            BotMind shaken=settled,recoil=settled;shaken.flinch=.3f;recoil.kick=4;
            const float still=botAimError(d,settled,0,0,15);                     // radians
            improves&=botAimError(d,fresh,0,0,15)>still*1.5f&&botAimError(d,settled,6,0,15)>still*1.2f&&botAimError(d,settled,0,3.4f,15)>still*1.1f&&
                botAimError(d,settled,0,0,40)>still&&botAimError(d,shaken,0,0,15)>still*1.4f&&botAimError(d,recoil,0,0,15)>still*1.2f;
            fallible&=botHitChance(d,botAimError(d,settled,0,0,1),1)<.8f&&d.meleeHit<1;
            if(s){const auto& e=botSkillDef(s-1);ordered&=d.reaction<e.reaction&&d.turn>e.turn&&d.aimFloor<e.aimFloor&&d.settle<e.settle&&d.maxHit>e.maxHit&&d.viewHalf>e.viewHalf;}
        }
        check(limited&&overshoots,"turn rate is capped and settles after a slight overshoot");
        check(improves,"aim settles over time and suffers from target speed, own movement, distance, recoil and being hit");
        check(ordered&&fallible,"every skill level is better than the last and even the hardest misses");
    }
    // The bot is pinned in place, so only its senses, turning and trigger decide.
    auto duel=[&](int skill,Vec3 at,Vec3 rival) {
        const bool ok=begin(PVP_TDM);if(!g.botRoster.empty())g.botRoster[0].skill=skill;
        if(auto* e=bot()){place(at);e->reaction=0;e->yaw=0;e->operatorPitch=0;e->mind=BotMind();}
        g.player.pos=rival;return ok&&bot();
    };
    auto pinned=[&](float seconds,Vec3 at,Vec3 rival){for(int i=0,n=(int)std::ceil(seconds/.05f);i<n;i++) {
        g.player.pos=rival;g.player.health=100;if(auto* q=g.pvpm.find(g.pvpLocalId())){q->health=100;q->protectUntil=0;}
        if(auto* e=bot()){e->pos=at;e->vel={};}
        tick(.05f);}};
    auto shots=[&](){return g.pvpm.find(20)->shots;};
    const Vec3 post(0,0,0),front(0,0,-10),behind(0,0,15);
    started=duel(matchset::SKILL_NORMAL,post,behind);bot()->mind.scanT=99;pinned(1.5f,post,behind);
    check(started&&bot()->mind.target==0&&shots()==0,"an enemy standing behind the bot is not seen");
    g.pvpm.noteFire(g.pvpLocalId(),false,false);pinned(2.5f,post,behind);
    check(bot()->mind.target==g.pvpLocalId()&&shots()>0,"a gunshot behind the bot makes it turn, see and fight");
    started=duel(matchset::SKILL_EASY,post,front);const float easyDelay=botSkillDef(matchset::SKILL_EASY).reaction*.8f;
    pinned(easyDelay-.1f,post,front);const bool waited=shots()==0;pinned(3,post,front);
    check(started&&waited&&shots()>0,"the first shot waits for the reaction delay");
    // Sight blocked: the last position is remembered for a while, then dropped.
    g.colliders.push_back({{-6,0,-6},{6,4,-5.5f}});g.buildCollisionGrid();const int beforeWall=shots();
    pinned(.5f,post,front);const bool recalled=bot()->mind.target==0&&bot()->mind.memory>0&&length(bot()->mind.seen-front)<.5f&&shots()<=beforeWall+1;
    pinned(4,post,front);
    check(recalled&&bot()->mind.memory==0,"a lost enemy is remembered briefly and never shot through the wall");
    g.colliders.clear();g.buildCollisionGrid();
    float accuracy[matchset::SKILL_COUNT]={};int landed[matchset::SKILL_COUNT]={};
    for(int s=0;s<matchset::SKILL_COUNT;s++) {
        duel(s,post,front);const int shotsBefore=shots(),hitsBefore=g.pvpm.find(20)->hits;pinned(25,post,front);
        landed[s]=g.pvpm.find(20)->hits-hitsBefore;accuracy[s]=landed[s]/(float)std::max(1,shots()-shotsBefore);
        logLine("[experiencetest] bot skill %d at 10 m: %d hits, accuracy %.2f",s,landed[s],accuracy[s]);
    }
    check(landed[0]>0&&landed[0]*2<landed[3]&&landed[0]<landed[1]&&landed[1]<landed[3]&&accuracy[0]<.5f&&accuracy[1]<.75f&&accuracy[3]<.93f,
        "easy bots land far fewer shots than experts and nobody is perfect");

    // Human respawns require an explicit request; bots retain automatic lifecycle.
    started=begin(PVP_TDM);g.player.deathTimer=0;
    if(auto* localState=g.pvpm.find(g.pvpLocalId()))localState->protectUntil=0;
    bool humanKilled=g.pvpDamage(20,g.pvpLocalId(),500,false,{10,0,0});
    tick(2.2f);
    auto* human=g.pvpm.find(g.pvpLocalId());
    check(humanKilled&&human&&!human->alive&&!human->respawnRequested,"human stays dead after delay until Space is requested");
    g.player.deathTimer=3;g.pressed[VK_SPACE]=true;g.pvpUpdate(.05f);g.pressed[VK_SPACE]=false;
    check(human&&human->alive&&g.state!=ST_DEAD,"Space requests and consumes an authoritative human spawn");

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

    // An infected Spitter bot throws at a visible human from range and claws up close.
    {
        auto outbreak=std::make_unique<Game>();Game& h=*outbreak;const auto* map=mapDefByKey("foundry");
        bool ready=map!=nullptr;
        if(ready) {
            h.mapIndex=map->id;h.gameMode=MODE_PRACTICE;h.buildLevel();h.resetGame();h.state=ST_PLAY;h.hostilesEnabled=false;h.demo=false;h.clearGameplayInput();
            h.pvpBotCount=3;h.botRosterCustom=false;
            ready=h.net.host(0,false,map->id,"SPIT_HOST")&&h.pvpStart(PVP_INFECTION);
        }
        const int me=h.pvpLocalId(),id=22;Enemy* body=nullptr;
        if(ready) {
            h.startPvpBots();h.pvpm.infectionStarters={me,20,21};
            for(int i=0;i<400&&h.pvpm.infection.phase!=INFECTION_ACTIVE;i++){h.gameTime+=.05f;h.pvpUpdate(.05f);}
            h.msRemoveBot(20);h.msRemoveBot(21);
            h.colliders={{{-100,-2,-100},{100,0,100}}};h.ballisticWorld.clear();h.ramps.clear();h.trav.clear();h.bounds={-40,40,-40,40};h.buildCollisionGrid();h.buildNavGrid();
            for(auto& e:h.enemies)if(e.pvpBotId==id)body=&e;
        }
        auto* role=h.pvpm.find(id);auto* human=h.pvpm.find(me);
        const bool cast=body&&role&&human&&role->alive&&role->team==INFECTION_INFECTED&&role->infection.kind==INFECTION_SPITTER&&human->team==INFECTION_SURVIVOR;
        check(cast,"one infected bot form is the Spitter");
        if(cast) {
            auto stand=[&](Vec3 at,float seconds,auto&& done){body->reaction=0;role->protectUntil=0;
                for(int i=0;i<int(seconds*20)&&!done();i++){h.player.pos=at;h.player.health=human->health=100;human->protectUntil=0;h.gameTime+=.05f;h.pvpUpdate(.05f);}};
            body->pos=role->pos={0,0,12};body->yaw=0;body->vel={};body->mind=BotMind();body->path.clear();role->infection.nextSpit=0;
            stand({0,0,-6},6,[&](){return !h.pvpm.infection.spit.empty();});
            const bool thrown=!h.pvpm.infection.spit.empty()&&h.pvpm.infection.spit[0].owner==id;
            check(thrown&&length(h.pvpm.infection.spit[0].pos-h.player.pos)<9,"a Spitter bot winds up a throw near a human in view");
            h.pvpUpdate(.05f);check(thrown&&body->atkKind==3,"the throw plays the spit animation");
            h.pvpm.infection.spit.clear();const int struck=role->shots;body->pos=role->pos={0,0,0};body->yaw=0;role->infection.nextStrike=0;role->infection.nextSpit=h.pvpm.t+100;
            bool clawed=false;stand({0,0,-1.6f},6,[&](){return clawed=human->health<100||body->attackT>0;});
            check(clawed&&role->shots>struck,"a Spitter bot still claws up close");
        }
        h.pvpStop();h.net.leave();
    }

    g.pvpStop();if(original)pvpRegisterRules(0,savedRules);else pvpClearRules(0);
    prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;
    return failures;
}
