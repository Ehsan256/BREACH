#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

int runKnockoutCombatTests(Game&) {
    int passed=0,failed=0;
    auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[knockoutcombat] %s %s",ok?"PASS":"FAIL",name);};
    const auto profile=prog::g_prof;const auto settings=g_set;
    const bool readOnly=prog::g_profReadOnly,dirty=prog::g_profDirty;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    settingsDefaultKeys();g_set.sprintToggle=g_set.crouchToggle=false;
    auto fixture=std::make_unique<Game>();Game& g=*fixture;
    auto cleanup=[&](){g.pvpStop();g.net.leave();prog::g_prof=profile;g_set=settings;prog::g_profReadOnly=readOnly;prog::g_profDirty=dirty;};
    const auto* map=mapDefByKey("knockout_stadium");
    if(!map){check("stadium registered",false);cleanup();return failed;}
    auto ready=[&](){
        g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_PRACTICE;g.resetGame();g.state=ST_PLAY;
        g.hostilesEnabled=false;g.enemies.clear();g.pvpBotCount=0;g.botRosterCustom=false;
        g.clearGameplayInput();g.pvpStart(PVP_KNOCKOUT);g.rocketRiotLoadout();
        g.ballisticWorld.clear();g.colliders.clear();g.ramps.clear();
        g.colliders.push_back({{-100,-2,-100},{100,0,100}});g.buildCollisionGrid();g.riotCover.items.clear();
        g.player=PlayerState();g.player.pos={};g.player.vel={};g.player.onGround=true;g.player.health=100;g.player.armor=0;g.player.stamina=1;
        g.player.yaw=g.player.pitch=0;g.spawnShield=0;
        for(int id:{g.pvpLocalId(),70}){
            auto& p=g.pvpm.addPlayer(id,id==70?1:0,id==70?"RED":"BLUE");
            p.team=id==70?1:0;p.life=std::max(1,p.life);p.alive=p.present=p.connected=true;
            p.health=100;p.armor=0;p.protectUntil=0;p.pos={float(id==70?25:0),0,0};
        }
        g.pvpm.t+=3;g.pvpm.riotWaiting=false;g.knockoutUpdate(0);g.knockout.waiting=false;g.knockout.kickoff=0;
        g.knockout.pos=g.knockout.renderPos={0,KNOCKOUT_BALL_RADIUS,12};g.knockout.vel={};
        g.throwTimer=g.meleeTimer=0;g.weapons[RIOT_WEAPON].switchTimer=0;
    };
    auto activate=[&](int kind){
        rocketRiotEventsBegin(g.riotEvents,g.pvpm.epoch,123);auto& e=g.riotEvents;
        e.serial=kind+1;e.kind=kind;e.waiting=false;e.warningAt=12;e.beginsAt=15;e.endsAt=33;e.nextAt=39;e.clock=16;
        g.pvpm.riotWaiting=false;g.riotMovement=RiotMovementState();
    };
    auto round=[&](Vec3 at,int owner){
        Grenade r;r.pos=r.origin=at;r.impact=r.rocket=true;r.armDist=0;r.radius=g.rocketRiotBlastRadius();
        r.dmg=RIOT_ENEMY_DAMAGE;r.selfDmg=RIOT_SELF_DAMAGE;r.throwOwner=owner;g.throwSubmit(r);return r;
    };
    ready();const int local=g.pvpLocalId();
    check("separate team mode shares RPG mechanics without becoming Rocket Riot",g.knockoutOn()&&g.rocketArenaOn()&&!g.rocketRiotOn()&&g.pvpm.teamMode());
    check("one chambered RPG and normal blast radius exactly half Riot",g.curWeapon==W_RPG&&g.weapons[W_RPG].mag==1&&g.rocketRiotBlastRadius()==RIOT_BLAST_RADIUS*.5f);
    bool onlyRpg=true;for(int w=0;w<WEAPON_COUNT;++w){g.switchWeapon(w);onlyRpg&=g.curWeapon==W_RPG&&g.pvpEvolutionAllowedWeapon(w)==(w==W_RPG);}
    check("all alternate weapons are blocked",onlyRpg);

    g.weapons[W_RPG].mag=0;g.weapons[W_RPG].reserve=0;g.rocketRiotUpdate(0);g.startReload();
    float reloadTime=0;while(g.weapons[W_RPG].reloading&&reloadTime<3){g.updateWeapons(.005f);reloadTime+=.005f;}
    check("actual reload loads one rocket in 1.13 seconds with replenishing reserve",std::fabs(reloadTime-RIOT_RELOAD_TIME)<.012f&&g.weapons[W_RPG].mag==1&&g.weapons[W_RPG].reserve>0);

    ready();g.player.pitch=-1.5f;g.tryFire();
    check("actual trigger commits a 4.5 metre projectile with unchanged damage",g.grenadesList.size()==1&&g.grenadesList[0].rocket&&g.grenadesList[0].radius==4.5f&&g.grenadesList[0].dmg==260&&g.grenadesList[0].selfDmg==12);
    for(int i=0;i<100&&!g.grenadesList.empty();++i)g.updateGrenadesStep(1.f/120);
    check("actual floor rocket provides larger launch and reduced self damage",g.riot.blasts==1&&g.riot.launches==1&&g.player.vel.y>18&&g.player.vel.y<=20&&g.player.health>=88&&g.player.health<100);
    const float health=g.player.health;float rocketApex=0;
    for(int frame=0;frame<440;++frame){g.updatePlayer(1.f/120);rocketApex=std::max(rocketApex,g.player.pos.y);}
    check("larger rocket jump clears eight metres and lands without fall damage",rocketApex>8&&rocketApex<10.5f&&g.player.onGround&&g.player.health==health);
    ready();g.rocketRiotLaunchLocal({20,24,0});
    check("oversized launch request is rejected before movement",length2(g.player.vel)==0&&g.player.onGround);
    g.rocketRiotLaunchLocal({18,24,0});g.updatePlayer(.001f);
    check("normal movement preserves increased horizontal launch cap",g.player.vel.x>15.8f&&g.player.vel.x<=16&&g.player.vel.y>19.8f&&g.player.vel.y<=20);

    auto jump=[&](int kind){
        ready();activate(kind);g.keys[g_set.key[ACT_JUMP]]=true;float apex=0;
        for(int i=0;i<500;++i){g.updatePlayer(.01f);g.keys[g_set.key[ACT_JUMP]]=false;apex=std::max(apex,g.player.pos.y);if(i>3&&g.player.onGround)break;}
        return apex;
    };
    const float normalJump=jump(RIOT_EVENT_NONE),moonJump=jump(RIOT_EVENT_LOW_GRAVITY);
    check("low gravity doubles actual ordinary jump height and lands safely",normalJump>1.9f&&normalJump<2.1f&&moonJump>normalJump*1.97f&&moonJump<normalJump*2.04f&&g.player.onGround);
    ready();activate(RIOT_EVENT_EARTHQUAKE);const Vec3 stadiumQuake=g.rocketRiotQuakeVelocity();const float stadiumRoll=g.rocketRiotQuakeRoll();
    g.pvpm.mode=PVP_ROCKET_RIOT;
    check("earthquake displacement and camera roll are precisely three times Riot",length(stadiumQuake-g.rocketRiotQuakeVelocity()*3)<.0001f&&std::fabs(stadiumRoll-g.rocketRiotQuakeRoll()*3)<.0001f);
    check("original Riot radius jump and impulse caps remain unchanged",g.rocketRiotOn()&&g.rocketRiotBlastRadius()==9&&g.rocketRiotJumpSpeed()==7);

    ready();g.pvpm.find(70)->pos={4.6f,0,0};auto out=round({0,.2f,0},local);g.throwDetonate(out);
    check("opponent outside the smaller radius takes no damage",g.pvpm.find(70)->health==100);
    ready();g.pvpm.find(70)->pos={2,0,0};auto lethal=round({0,.2f,0},local);g.throwDetonate(lethal);
    check("close splash still kills and awards an enemy kill",!g.pvpm.find(70)->alive&&g.pvpm.find(local)->kills==1);
    ready();g.pvpm.find(70)->team=0;g.pvpm.find(70)->pos={2,0,0};
    Enemy ally;ally.pvpBotId=70;ally.pos={2,0,0};ally.alive=true;ally.health=100;g.enemies.push_back(ally);
    auto friendly=round({0,.2f,0},local);g.throwDetonate(friendly);
    check("friendly blast neither damages nor launches a teammate",g.pvpm.find(70)->health==100&&length2(g.enemies[0].vel)<.00001f);
    ready();g.pvpm.find(70)->pos={2,0,0};g.colliders.push_back({{.8f,0,-3},{1.2f,4,3}});g.buildCollisionGrid();
    auto wall=round({0,.2f,0},local);g.throwDetonate(wall);
    check("solid cover still blocks lethal splash",g.pvpm.find(70)->health==100);

    ready();activate(RIOT_EVENT_DOUBLE_EXPLOSIONS);g.player.pitch=1.5f;g.tryFire();
    check("Double Explosions fires nine metre rockets with unchanged damage",g.grenadesList.size()==1&&g.grenadesList[0].radius==9&&g.grenadesList[0].dmg==260);
    if(!g.grenadesList.empty()){
        auto expanded=g.grenadesList[0];expanded.pos={0,.2f,0};g.pvpm.find(70)->pos={7,0,0};g.riotEvents.clock=34;g.throwDetonate(expanded);
        check("in-flight expanded rocket retains radius after event expiry",g.pvpm.find(70)->health<100&&g.rocketRiotBlastRadius()==4.5f);
    }
    ready();g.weapons[W_RPG].mag=0;g.startReload();activate(RIOT_EVENT_INSTANT_RELOAD);g.rocketRiotEventsUpdate(0);
    check("instant reload finishes a genuine in-progress reload",!g.weapons[W_RPG].reloading&&g.weapons[W_RPG].mag==1);
    g.tryFire();g.rocketRiotUpdate(0);g.tryFire();
    check("instant reload still prevents duplicate shots in one frame",g.grenadesList.size()==1&&std::fabs(g.weapons[W_RPG].cooldown-.18f)<.001f);
    for(int i=0;i<19;++i)g.updateWeapons(.01f);g.tryFire();
    check("instant reload can fire its second real projectile after cadence",g.grenadesList.size()==2&&!g.weapons[W_RPG].reloading);

    // Exercise the real launch/flight/sphere collision/detonation chain.
    ready();g.player.pos={0,0,-8};g.pvpm.find(local)->pos=g.player.pos;
    g.knockout.pos=g.knockout.renderPos={0,KNOCKOUT_BALL_RADIUS,0};
    const Vec3 eye=g.player.pos+Vec3(0,1.5f,0),aim=normalize(g.knockout.pos-eye);
    g.rpgFire(eye+aim*.4f,aim,eye);
    for(int i=0;i<180&&!g.grenadesList.empty();++i)g.updateGrenadesStep(1.f/120);
    check("a real rocket contacts the ball and drives it toward the opposite goal",g.riot.blasts==1&&g.knockout.vel.z>2&&g.knockout.lastTouch==local);
    const Vec3 once=g.knockout.vel;
    check("ball contact applies one authority impulse",g.knockout.blasts.size()==1&&std::isfinite(once.x+once.y+once.z));

    ready();g.knockout.pos={0,KNOCKOUT_BALL_RADIUS,0};
    g.colliders.push_back({{-4,0,-4},{4,4,-3.5f}});g.buildCollisionGrid();
    Grenade swept=round({0,KNOCKOUT_BALL_RADIUS,-6},local);swept.vel={0,0,100};swept.heading={0,0,1};
    bool impact=g.rpgStepRocket(swept,.1f,true);g.throwDetonate(swept);
    check("world contact wins over a ball behind the wall",impact&&swept.pos.z<-3.5f&&length2(g.knockout.vel)<.00001f);

    ready();g.player.pos={20,0,-20};g.pvpm.find(local)->pos=g.player.pos;
    g.knockout.pos=g.knockout.renderPos={0,KNOCKOUT_BALL_RADIUS,0};
    g.spawnPvpBot({70,1,1});
    if(g.enemies.empty())check("stadium bot body spawned",false);
    else {
        auto& bot=g.enemies.back();bot.pos={0,0,6};bot.reaction=0;bot.pvpBotLife=g.pvpm.find(70)->life;
        g.pvpm.find(70)->pos=bot.pos;g.pvpm.find(70)->protectUntil=0;g.pvpBotWeapons[70].cooldown=0;
        botAimReady(bot,g.knockout.pos);g.updatePvpBots(.01f);
        check("red bot fires an owned 4.5 metre RPG at the ball",g.grenadesList.size()==1&&g.grenadesList[0].rocket&&g.grenadesList[0].throwOwner==70&&g.grenadesList[0].radius==4.5f);
        for(int i=0;i<180&&!g.grenadesList.empty();++i)g.updateGrenadesStep(1.f/120);
        check("bot shot actually drives the ball toward blue goal",g.knockout.vel.z<-2&&g.knockout.lastTouch==70);
    }
    ready();activate(RIOT_EVENT_ROCKET_RAIN);g.riotEvents.nextRainAt=16;g.rocketRiotEventsUpdate(0);
    bool safeRain=!g.riotEvents.rain.empty();for(const auto& rain:g.riotEvents.rain)safeRain&=rain.target.x*rain.target.x+rain.target.z*rain.target.z<=35.f*35.f;
    check("rain warnings are inside the circular playable field",safeRain);
    g.riotEvents.nextRainAt=40;for(int i=0;i<6;++i)g.rocketRiotEventsUpdate(.25f);
    check("rain uses half-radius world-owned rockets",g.grenadesList.size()==1&&g.grenadesList[0].radius==4.5f&&g.grenadesList[0].owner==1);
    ready();activate(RIOT_EVENT_SPEED_DEMON);g.knockout.kickoff=3;const float clock=g.riotEvents.clock;g.rocketRiotEventsUpdate(.1f);
    check("kickoff pauses event clock and effects",g.riotEvents.clock==clock&&!g.rocketRiotEventActive(RIOT_EVENT_SPEED_DEMON));
    g.pvpm.mode=PVP_TDM;activate(RIOT_EVENT_SPEED_DEMON);
    check("normal PvP cannot inherit arena events or loadout restrictions",!g.rocketArenaOn()&&g.rocketRiotMoveScale()==1&&g.rocketRiotGravityScale()==1&&g.rocketRiotJumpSpeed()==7);

    // Reproduce the observed match deadlock exactly: the ball behind the blue
    // rear net, with a bot on the opposite side of that solid net. Each team
    // must navigate around a post and clear it using real rocket physics.
    for(int botTeam=0;botTeam<2;++botTeam){
        g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_KNOCKOUT;
        g.pvpBotCount=1;g.botRosterCustom=false;g.demo=false;g.netChoice=0;g.netMode=1;
        g.net.setPreferredTeam(1-botTeam);rnd01Seed(0);g.gameTime=0;g.state=ST_PLAY;g.clearGameplayInput();g.deploy();
        g.pvpUpdate(.01f);g.knockout.waiting=false;g.knockout.kickoff=0;g.pvpm.riotWaiting=false;
        g.knockout.pos=g.knockout.renderPos={1.71f,.85f,-38.f};g.knockout.vel={};
        g.player.pos={22,0,15};g.pvpm.find(g.pvpLocalId())->pos=g.player.pos;
        if(!g.enemies.empty()){
            auto& bot=g.enemies.back();bot.pos={2.27f,0,-36.54f};bot.vel={};bot.reaction=0;bot.wanderT=0;
            bot.path.clear();bot.pathIdx=0;bot.repathT=0;
            auto* row=g.pvpm.find(bot.pvpBotId);row->team=botTeam;row->pos=bot.pos;row->protectUntil=0;
        }
        bool touched=false,cleared=false;float recoverySeconds=0;
        for(int frame=0;frame<60*60&&!cleared;++frame){
            g.clearGameplayInput();g.update(1.f/60);recoverySeconds=(frame+1)/60.f;
            touched|=g.knockout.lastTouchTeam==botTeam;
            cleared=touched&&std::fabs(g.knockout.pos.z)<36.f;
        }
        logLine("[knockoutcombat] rear-net recovery team=%d seconds=%.2f touched=%d cleared=%d blasts=%d ball=(%.2f,%.2f,%.2f)",botTeam,recoverySeconds,int(touched),int(cleared),g.riot.blasts,g.knockout.pos.x,g.knockout.pos.y,g.knockout.pos.z);
        check(botTeam?"red bot routes around rear net and clears ball with real rockets":"blue bot routes around rear net and clears ball with real rockets",touched&&cleared&&g.riot.blasts>0);
    }

    // Run ordinary deployment and the complete update loop: no teleports,
    // fabricated goals, forced event timers or direct damage calls in this match.
    g.pvpStop();g.mapIndex=map->id;g.gameMode=MODE_DEATHMATCH;g.pvpSel=PVP_KNOCKOUT;
    g.pvpBotCount=7;g.botRosterCustom=false;g.demo=false;g.netChoice=0;g.netMode=1;
    g.net.setPreferredTeam(0);rnd01Seed(0);g.gameTime=0;g.state=ST_PLAY;g.clearGameplayInput();g.deploy();
    check("normal deployment starts the real stadium with seven team bots",g.knockoutOn()&&g.enemies.size()==7&&g.colliders.size()>100);
    std::set<int> eventsSeen;float simulated=0,ballTravel=0,maxBallSpeed=0;
    bool bodiesValid=true,ballValid=true,launcherOnly=true;int totalKills=0,lastBlasts=0;
    float quietSeconds=0,longestQuiet=0;
    Vec3 previousBall=g.knockout.pos;int resetSerial=g.knockout.resetSerial;
    for(int frame=0;frame<360*60&&!g.pvpm.over;++frame){
        g.clearGameplayInput();g.update(1.f/60);simulated=(frame+1)/60.f;
        if(g.knockoutWaiting()||g.riot.blasts!=lastBlasts)quietSeconds=0;else quietSeconds+=1.f/60;
        longestQuiet=std::max(longestQuiet,quietSeconds);lastBlasts=g.riot.blasts;
        if(g.riotEvents.phase()==2)eventsSeen.insert(g.riotEvents.kind);
        const Vec3 ball=g.knockout.pos;
        if(resetSerial==g.knockout.resetSerial)ballTravel+=length(ball-previousBall);
        previousBall=ball;resetSerial=g.knockout.resetSerial;
        maxBallSpeed=std::max(maxBallSpeed,length(g.knockout.vel));
        ballValid&=std::isfinite(ball.x+ball.y+ball.z)&&ball.x*ball.x+ball.z*ball.z<=1600.1f&&ball.y>=.749f&&ball.y<=24.1f;
        for(const auto& e:g.enemies)if(e.pvpBotId&&e.alive){
            const auto* row=g.pvpm.find(e.pvpBotId);
            bodiesValid&=row&&std::isfinite(e.pos.x+e.pos.y+e.pos.z)&&e.pos.x*e.pos.x+e.pos.z*e.pos.z<42.f*42.f&&e.pos.y>=-.1f&&e.pos.y<50&&length(e.pos-row->pos)<.02f;
            launcherOnly&=e.operatorWeapon==W_RPG&&g.pvpBotWeapons[e.pvpBotId].mag<=1;
        }
        totalKills=0;for(const auto& p:g.pvpm.pl)totalKills+=p.kills;
        if((frame+1)%3600==0){
            logLine("[knockoutcombat] match progress seconds=%.0f goals=%d:%d score=%d:%d blasts=%d kills=%d travel=%.1f events=%u overtime=%d ball=(%.2f,%.2f,%.2f) vel=(%.2f,%.2f,%.2f) waiting=%d kickoff=%.2f",simulated,g.knockout.goals[0],g.knockout.goals[1],g.pvpm.teamScore[0],g.pvpm.teamScore[1],g.riot.blasts,totalKills,ballTravel,(unsigned)eventsSeen.size(),int(g.pvpm.riotOvertime),ball.x,ball.y,ball.z,g.knockout.vel.x,g.knockout.vel.y,g.knockout.vel.z,int(g.knockoutWaiting()),g.knockout.kickoff);
            for(const auto& e:g.enemies)if(e.pvpBotId){
                const auto& w=g.pvpBotWeapons[e.pvpBotId];const auto* p=g.pvpm.find(e.pvpBotId);
                logLine("[knockoutcombat] bot=%d team=%d alive=%d hp=%.1f pos=(%.2f,%.2f,%.2f) goal=(%.2f,%.2f,%.2f) distance=%.2f los=%d mag=%d reload=%d cool=%.2f reaction=%.2f partial=%d stuck=%.2f",e.pvpBotId,p?p->team:-1,int(e.alive),e.health,e.pos.x,e.pos.y,e.pos.z,e.pathGoal.x,e.pathGoal.y,e.pathGoal.z,length(e.pos-ball),int(g.lineOfSight(e.pos+Vec3(0,1.4f,0),ball)),w.mag,int(w.reloading),w.cooldown,e.reaction,int(e.goalLevelMiss),e.stuckT);
            }
        }
    }
    logLine("[knockoutcombat] full match seconds=%.2f goals=%d:%d score=%d:%d blasts=%d kills=%d travel=%.1f maxSpeed=%.2f events=%u over=%d overtime=%d winner=%d",simulated,g.knockout.goals[0],g.knockout.goals[1],g.pvpm.teamScore[0],g.pvpm.teamScore[1],g.riot.blasts,totalKills,ballTravel,maxBallSpeed,(unsigned)eventsSeen.size(),int(g.pvpm.over),int(g.pvpm.riotOvertime),g.pvpm.winnerTeam);
    check("complete match produces real ball goals and launcher kills",g.knockout.goals[0]+g.knockout.goals[1]>0&&g.riot.blasts>20&&totalKills>0&&ballTravel>100);
    logLine("[knockoutcombat] longest active-play interval without a blast=%.2f seconds",longestQuiet);
    check("bots never enter a prolonged loaded-launcher deadlock",longestQuiet<40.f);
    check("real stadium ball and bot bodies remain finite contained and synchronized",bodiesValid&&ballValid&&launcherOnly&&maxBallSpeed<=KNOCKOUT_BALL_MAX_SPEED+.01f);
    check("complete match runs multiple shared chaos events",eventsSeen.size()>=6);
    check("team score combines actual goals and credited kills",g.pvpm.teamScore[0]+g.pvpm.teamScore[1]==totalKills+(g.knockout.goals[0]+g.knockout.goals[1])*KNOCKOUT_GOAL_POINTS);
    const bool won=g.pvpm.over&&g.pvpm.winnerTeam>=0&&g.pvpm.winnerTeam<=1&&g.pvpm.teamScore[g.pvpm.winnerTeam]>g.pvpm.teamScore[1-g.pvpm.winnerTeam];
    const bool tiedOvertime=!g.pvpm.over&&g.pvpm.riotOvertime&&g.pvpm.teamScore[0]==g.pvpm.teamScore[1]&&simulated>=359;
    check("five-minute match ends with leading team or valid tied overtime",simulated>=299&&g.pvpm.timeLeft<=0&&(won||tiedOvertime));
    cleanup();logLine("[knockoutcombat] %d passed, %d failed",passed,failed);return failed;
}
