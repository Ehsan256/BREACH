// Measures PvP bots and keeps them beatable.   Breach.exe --botbalancetest --mute   (also a suite of --alltests)
// Everything runs through the real updatePvpBots / pvpDamage / rayEnemy code at 60 steps per second, without rendering:
//  1. bullets to kill: the same gun against a bot and against a player.
//  2. time to kill: one bot against a target that stands, strafes or stands behind a waist-high wall at 8, 20 and 40 m.
//  3. duels: a modelled human (below) against a bot that moves freely.
//  4. whole matches in every bot mode: how long an unarmed walking player survives three bots.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
#include "menu_internal.h"

namespace {
int s_pass=0,s_fail=0;
void check(bool ok,const char* name,const char* detail=""){ok?++s_pass:++s_fail;logLine("[botbalance] %s  %s  (%s)",ok?"PASS":"FAIL",name,detail);}
const float DT=1/60.f;
const char* SKILLS[]={"EASY","NORMAL","HARD","EXPERT"};
enum Motion { STANDING, STRAFING, IN_COVER, MOTIONS };
const char* MOTION_NAMES[]={"standing","strafing","in cover"};
const int GUNS[]={W_M4,W_MP7,W_AK,W_SPAS,W_M24,W_DEAGLE};
const float RANGES[]={8,20,40};

struct Dice {   // private and fixed, so every run measures the same thing
    unsigned s;
    float operator()(){s=s*1664525u+1013904223u;return ((s>>8)&0xffffff)/16777216.f;}
    float between(float a,float b){return a+(b-a)*(*this)();}
    float gauss(){return std::sqrt(-2*std::log(std::max(1e-6f,(*this)())))*std::cos(2*PI*(*this)());}
};
// Sidesteps at walking speed inside a 5 m lane and changes direction like a player under fire does.
struct Strafe { float x=0,dir=1,left=0;float step(Dice& d,float speed=5.3f){
    if((left-=DT)<=0){left=d.between(.35f,1.1f);dir=-dir;}
    x+=dir*speed*DT;if(std::fabs(x)>2.5f){x=x>0?2.5f:-2.5f;dir=-dir;left=d.between(.35f,1.1f);}
    return x;} };
struct Tally { int runs=0,kills=0,shots=0,hits=0,heads=0,fired=0,quick=0;float ttk=0,first=0;
    void add(const Tally& o){runs+=o.runs;kills+=o.kills;shots+=o.shots;hits+=o.hits;heads+=o.heads;ttk+=o.ttk;first+=o.first;fired+=o.fired;quick+=o.quick;}
    float seconds()const{return runs?ttk/runs:0;}float reaction()const{return fired?first/fired:0;}
    float accuracy()const{return shots?100.f*hits/shots:0;}float headShare()const{return hits?100.f*heads/hits:0;} };

struct Range {
    std::unique_ptr<Game> game=std::make_unique<Game>();Game& g=*game;
    PvpRules saved,rules;bool had=false;
    Range() {
        if(const auto* r=pvpRulesForMap(0)){saved=*r;had=true;}
        for(int i=0;i<6;i++) {
            rules.team[0].push_back({{-28,0,-15.f+i*5},0});rules.team[1].push_back({{28,0,-15.f+i*5},PI});
            rules.ffa.push_back({{-25.f+i*10,0,-24},0});rules.ffa.push_back({{-25.f+i*10,0,24},PI});
        }
        rules.fallback=rules.ffa;pvpRegisterRules(0,rules);
        g.mapIndex=0;g.demo=false;g.pvpBotCount=1;g.bounds={-40,40,-40,40};world(false);
    }
    ~Range(){g.pvpStop();if(had)pvpRegisterRules(0,saved);else pvpClearRules(0);}
    void world(bool cover,Vec3 at={}) {
        g.colliders.clear();g.ballisticWorld.clear();g.ramps.clear();
        if(cover)g.colliders.push_back({at+Vec3(-1.5f,0,.55f),at+Vec3(1.5f,1.15f,.8f)});
        g.buildCollisionGrid();g.buildNavGrid();
    }
    Enemy* bot(){for(auto& e:g.enemies)if(e.pvpBotId==20)return &e;return nullptr;}
    PvpPlayer* me(){return g.pvpm.find(g.pvpLocalId());}
    bool begin(int skill,int gun,Vec3 at,Vec3 rival) {
        g.pvpStop();g.enemies.clear();g.state=ST_PLAY;g.gameMode=MODE_PRACTICE;g.player.health=100;g.botRosterCustom=false;
        g.difficulty=(Difficulty)skill;g.applyDifficulty();
        if(!g.pvpStart(PVP_TDM))return false;
        g.startPvpBots();g.pvpUpdate(DT);g.updatePvpBots(0);
        for(auto& p:g.pvpm.pl)p.protectUntil=0;
        auto* e=bot();auto* q=g.pvpm.find(20);if(!e||!q)return false;
        e->operatorWeapon=gun;auto& w=g.pvpBotWeapons[20];const int reserve=w.reserve;w=WeaponState();w.mag=WEAPONS[gun].magSize;w.reserve=std::max(reserve,WEAPONS[gun].magSize);
        e->pos=q->pos=at;e->vel={};e->path.clear();e->pathIdx=0;e->reaction=0;e->yaw=botYawTo(at,rival);e->operatorPitch=0;e->pvpBotLife=q->life;
        e->mind=BotMind();e->mind.rolls=(unsigned)(++serial*7717);
        g.player.pos=rival;g.player.yaw=botYawTo(rival,at);g.player.vel={};
        return true;
    }
    int serial=0;
    void tick(){g.gameTime+=DT;g.updateEnemies(DT);g.pvpUpdate(DT);}
};

// 2. One bot, kept within 1.5 m of its post, against a passive target.
Tally timeToKill(Range& r,int skill,int gun,Motion motion,float range,unsigned seed,float limit=20) {
    Tally t;t.runs=1;Dice dice{seed};Strafe lane;
    const Vec3 post(0,0,range*.5f),mark(0,0,-range*.5f);
    r.world(motion==IN_COVER,mark);
    if(!r.begin(skill,gun,post,mark))return t;
    auto* bot=r.g.pvpm.find(20);auto* me=r.me();const int shots0=bot->shots,hits0=bot->hits;int seq=me->impactSeq;float clock=0;
    for(;clock<limit&&me->alive;clock+=DT) {
        Vec3 at=mark;if(motion==STRAFING){const float x=lane.step(dice);r.g.player.vel={lane.dir*5.3f,0,0};at.x=x;}
        r.g.player.pos=at;
        if(auto* e=r.bot()){Vec3 d=e->pos-post;d.y=0;const float l=length(d);if(l>1.5f)e->pos=post+d*(1.5f/l);}
        r.tick();
        if(me->impactSeq!=seq){seq=me->impactSeq;t.heads+=me->impactHead?1:0;t.hits++;}
        if(!t.fired&&bot->shots>shots0){t.fired=1;t.first=clock+DT;}
    }
    t.shots=bot->shots-shots0;t.hits=std::max(t.hits,bot->hits-hits0);t.kills=me->alive?0:1;t.quick=!me->alive&&clock<1.2f?1:0;t.ttk=clock;
    return t;
}

// 3. The human: reaction, a hand that lags the target by 0.1 s, wandering aim error in degrees, bursts and reloads.
// Set so that casual, average and good land about 12, 20 and 33% of their shots on a sidestepping, shooting opponent,
// which is what shooters publish for their players. It is a model, not a play-test.
struct Shooter { const char* name;float reaction,error,settle;int burst;float pause; };
const Shooter SHOOTERS[]={{"casual",.65f,3.8f,.9f,6,.45f},{"average",.48f,2.5f,.6f,7,.32f},{"good",.32f,1.5f,.4f,9,.22f}};
struct Duel { int wins=0,losses=0,draws=0,shots=0,hits=0;float time=0; };
void duel(Range& r,int skill,const Shooter& human,int botGun,int gun,float range,unsigned seed,Duel& out) {
    Dice dice{seed};Strafe lane;const Vec3 post(0,0,range*.5f),mark(0,0,-range*.5f);r.world(false);
    if(!r.begin(skill,botGun,post,mark))return;
    auto* bot=r.g.pvpm.find(20);auto* me=r.me();const auto& def=WEAPONS[gun];
    float cooldown=0,ex=0,ey=0,seen=0;int mag=def.magSize,burst=human.burst;std::deque<Vec3> trail;float clock=0;
    r.g.curWeapon=gun;
    for(;clock<30&&me->alive&&bot->alive;clock+=DT) {
        const float x=lane.step(dice,4.6f);r.g.player.pos=mark+Vec3(x,0,0);r.g.player.vel={lane.dir*4.6f,0,0};
        auto* e=r.bot();if(!e)break;
        const Vec3 eye=r.g.player.pos+Vec3(0,1.6f,0);trail.push_back(r.g.actorPoint(20,e->pos,Game::AP_CHEST));if(trail.size()>7)trail.pop_front();
        r.g.player.yaw=botYawTo(r.g.player.pos,e->pos);
        seen+=DT;cooldown-=DT;
        const float sigma=deg2rad(human.error)*(1+1.5f*std::exp(-std::max(0.f,seen-human.reaction)/human.settle)),keep=std::exp(-DT/.18f),fresh=std::sqrt(1-keep*keep);
        ex=ex*keep+dice.gauss()*sigma*fresh;ey=ey*keep+dice.gauss()*sigma*.7f*fresh;
        if(seen>human.reaction+.2f&&cooldown<=0) {
            Vec3 dir=normalize(trail.front()-eye);const Vec3 side=normalize(Vec3(-dir.z,0,dir.x)),up=cross(side,dir);
            dir=normalize(dir+side*ex+up*ey);
            float t=0,mult=1;int hit=-1;++out.shots;
            if(r.g.rayEnemy(eye,dir,def.range,t,hit,mult)&&hit>=0) {
                ++out.hits;r.g.damageEnemy(r.g.enemies[hit],def.damage*weaponPartMul(def,mult)*weaponFalloff(def,t)*r.g.gunDamageMul(),mult>2,eye+dir*t,false,gun);
            }
            r.g.pvpm.noteFire(r.g.pvpLocalId(),false,false);
            cooldown=60/def.rpm;if(--mag<=0){mag=def.magSize;cooldown=def.reloadTime;}else if(--burst<=0){burst=human.burst;cooldown=human.pause*dice.between(.7f,1.3f);}
        }
        r.tick();
    }
    out.time+=clock;if(!me->alive&&bot->alive)++out.losses;else if(me->alive&&!bot->alive)++out.wins;else ++out.draws;
}

// 4. An unarmed player walks from spawn to spawn on the mode's own map.
struct ModeRun { bool ran=false;int deaths=0,botDeaths=0,shots=0;float minutes=0;float score=0; };
ModeRun walkMatch(int mode,int skill,float seconds) {
    ModeRun out;auto owned=std::make_unique<Game>();Game& g=*owned;
    int map=-1;
    if(pvpFixedArenaMode(mode))map=menuFixedArenaMap(mode,0);
    else for(int m=0;m<mapDefCount()&&map<0;m++)if(menuMapAllowed(m,MODE_DEATHMATCH,mode))map=m;
    if(map<0)return out;
    g.mapIndex=map;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.clearGameplayInput();
    g.difficulty=(Difficulty)skill;g.applyDifficulty();g.pvpBotCount=3;g.botRosterCustom=false;
    if(mode==PVP_INFECTION&&!g.net.host(0,false,map,"WALKER"))return out;
    if(!g.pvpStart(mode)){g.net.leave();return out;}
    g.startPvpBots();
    const int id=g.pvpLocalId();Dice dice{4242u+skill};std::vector<Vec3> path;size_t step=0;int deaths0=-1;
    const float dt=1/30.f;float left=0;
    for(float t=0;t<seconds;t+=dt) {
        g.frameTime=dt;g.gameTime+=0;
        auto* me=g.pvpm.find(id);if(!me)break;
        if(deaths0<0)deaths0=me->deaths;
        if(!me->alive||g.state==ST_DEAD){g.pressed[VK_SPACE]=true;path.clear();}
        else if(!g.pvpm.over&&mode!=PVP_CHRISTMAS) {
            const auto& spawns=g.pvpm.rules->ffa.empty()?g.pvpm.rules->team[0]:g.pvpm.rules->ffa;
            left-=dt;
            if((path.empty()||step>=path.size()||left<=0)&&!spawns.empty()&&g.nav.ready()) {
                path.clear();step=0;left=12;g.nav.findPath(g.player.pos,spawns[(size_t)(dice()*spawns.size())%spawns.size()].pos,path);
            }
            if(step<path.size()) {
                Vec3 d=path[step]-g.player.pos;d.y=0;const float l=length(d);
                if(l<.5f)++step;
                else {const Vec3 before=g.player.pos;g.moveCircle(g.player.pos,.34f,d*(std::min(l,5.3f*dt)/l),1.8f);g.player.pos.y=g.groundHeightAt(g.player.pos.x,g.player.pos.z,.34f,g.player.pos.y,STEP_HEIGHT);
                    if(length2(g.player.pos-before)<1e-5f)left=0;}
            }
        }
        const float health=me->health;(void)health;
        g.update(dt);g.pressed[VK_SPACE]=false;out.minutes+=dt/60;
        if(g.pvpm.over)break;
    }
    if(const auto* me=g.pvpm.find(id))out.deaths=me->deaths-std::max(0,deaths0);
    for(const auto& p:g.pvpm.pl)if(p.id!=id){out.botDeaths+=p.deaths;out.shots+=p.shots;out.score+=p.score;}
    out.ran=true;g.pvpStop();g.net.leave();
    return out;
}
// 5. The real trigger, in the mode's own match: hold fire on the chest of a pinned bot 9 m away.
struct Trigger { bool ran=false,died=false;float seconds=0;int shots=0;std::string why; };
bool knockoutWait(Game& g){return g.knockoutOn()&&g.knockoutWaiting();}
Trigger holdFire(int mode,int skill) {
    Trigger out;auto owned=std::make_unique<Game>();Game& g=*owned;int map=-1;
    if(pvpFixedArenaMode(mode))map=menuFixedArenaMap(mode,0);
    else for(int m=0;m<mapDefCount()&&map<0;m++)if(menuMapAllowed(m,MODE_DEATHMATCH,mode))map=m;
    if(map<0)return out;
    g.mapIndex=map;g.gameMode=MODE_PRACTICE;g.buildLevel();g.resetGame();g.state=ST_PLAY;g.hostilesEnabled=false;g.demo=false;g.clearGameplayInput();
    g.difficulty=(Difficulty)skill;g.applyDifficulty();g.pvpBotCount=3;g.botRosterCustom=false;
    if(mode==PVP_INFECTION&&!g.net.host(0,false,map,"SHOOTER"))return out;
    if(!g.pvpStart(mode)){g.net.leave();return out;}
    g.startPvpBots();const float dt=1/60.f;const int id=g.pvpLocalId();
    if(mode==PVP_INFECTION)g.pvpm.infectionStarters={20};                    // the shooter stays a survivor
    auto* me=g.pvpm.find(id);PvpPlayer* foe=nullptr;
    for(int i=0;i<60*60&&!foe;i++) {
        g.frameTime=dt;g.player.health=100;if((me=g.pvpm.find(id)))me->health=100;g.update(dt);g.pressed[VK_SPACE]=g.state==ST_DEAD;me=g.pvpm.find(id);
        if(i>60*8&&me->alive&&!(knockoutWait(g)))for(auto& p:g.pvpm.pl)if(p.id!=id&&p.alive&&!g.pvpm.sameSide(*me,p)){foe=&p;break;}
    }
    g.pressed[VK_SPACE]=false;
    if(!foe||!me->alive){out.why="nobody to shoot";g.pvpStop();g.net.leave();return out;}
    const int target=foe->id;Vec3 at=g.player.pos,stand;bool open=false;
    for(int k=0;k<96&&!open;k++){const float a=k*PI/16,reach=k<32?9.f:k<64?6.f:4.f;stand=at+Vec3(std::sin(a)*reach,0,std::cos(a)*reach);stand.y=g.groundHeightAt(stand.x,stand.z,.34f,at.y,STEP_HEIGHT);
        open=std::fabs(stand.y-at.y)<1&&!g.circleBlocked(stand.x,stand.z,stand.y,.36f,1.8f,STEP_HEIGHT)&&g.lineOfSight(at+Vec3(0,1.6f,0),stand+Vec3(0,1.3f,0));}
    if(!open){out.why="no open spot";g.pvpStop();g.net.leave();return out;}
    out.ran=true;foe->protectUntil=0;const int life=foe->life,shots=me->shots;
    for(int i=0;i<60*8;i++) {
        foe=g.pvpm.find(target);me=g.pvpm.find(id);if(!foe->alive||foe->life!=life){out.died=true;break;}
        if(!me->alive){out.why="shooter died";break;}
        me->health=100;g.player.health=100;
        for(auto& e:g.enemies)if(e.pvpBotId==target){e.pos=foe->pos=stand;e.vel={};e.reaction=9;}
        g.player.pos=at;g.player.vel={};
        const Vec3 aim=normalize(g.actorPoint(target,stand,Game::AP_CHEST)-g.cameraPos());
        g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::asin(clampf(aim.y,-1,1));
        g.frameTime=dt;g.mouseDown[1]=true;g.aiming=true;g.adsT=1;
        auto& w=g.weapons[g.curWeapon];
        if(w.cooldown<=0&&!w.reloading&&w.switchTimer<=0){if(w.mag>0){++out.shots;g.tryFire();}else g.startReload();}
        g.update(dt);out.seconds+=dt;
    }
    (void)shots;if(!out.died&&out.why.empty()){char b[90];snprintf(b,sizeof b,"alive with %.0f hp, holding %s",g.pvpm.find(target)->health,WEAPONS[g.curWeapon].name);out.why=b;}
    g.pvpStop();g.net.leave();return out;
}
}

int runBotBalanceTests(Game&) {
    s_pass=s_fail=0;logLine("[botbalance] ---- begin ----");char text[300];
    const auto profile=prog::g_prof;const bool dirty=prog::g_profDirty,readOnly=prog::g_profReadOnly;const Settings settings=g_set;
    prog::g_profReadOnly=true;prog::g_prof.inventory.active=-1;
    const DWORD began=GetTickCount();
    {
        Range r;
        // 1. bullets to kill, on every bot skill: chest hits through the local player's own damage path
        bool fair=true;
        for(int gun:{(int)W_M4,(int)W_AK,(int)W_MP7,(int)W_DEAGLE,(int)W_SPECTRE,(int)W_M24}) {
            std::string line;const auto& def=WEAPONS[gun];
            const int player=(int)std::ceil(100/(def.damage*weaponFalloff(def,15))-1e-4f);
            for(int s=0;s<4;s++) {
                r.world(false);if(!r.begin(s,gun,{0,0,7.5f},{0,0,-7.5f}))continue;
                r.g.curWeapon=gun;int n=0;const auto* bot=r.g.pvpm.find(20);
                while(bot->alive&&n<50){r.g.damageEnemy(*r.bot(),def.damage*weaponFalloff(def,15)*r.g.gunDamageMul(),false,r.bot()->pos,false,gun);++n;}
                snprintf(text,sizeof text," %s %d",SKILLS[s],n);line+=text;fair&=n==player;
            }
            logLine("[botbalance] bullets to kill at 15 m, %-14s player %d, bot%s",def.name,player,line.c_str());
        }
        check(fair,"a bot needs exactly as many bullets as a player on every skill");
        // 2. time to kill
        Tally cell[4][MOTIONS][3],skillAll[4];
        const int repeats=getenv("MW4_BOT_REPEATS")?atoi(getenv("MW4_BOT_REPEATS")):3;
        for(int s=0;s<4;s++)for(int m=0;m<MOTIONS;m++)for(int d=0;d<3;d++) {
            std::string guns;
            for(int gun:GUNS){Tally one;for(int i=0;i<repeats;i++)one.add(timeToKill(r,s,gun,(Motion)m,RANGES[d],unsigned(gun*131+i*7919+d*17+m*3+1)));
                cell[s][m][d].add(one);snprintf(text,sizeof text,"  %.1f",one.seconds());guns+=text;}
            const auto& c=cell[s][m][d];skillAll[s].add(c);
            logLine("[botbalance] TTK %-6s %-8s %2.0f m: %5.2f s  killed %2d/%2d  first shot %.2f s  accuracy %3.0f%%  head %2.0f%%   by gun M4 MP7 AK SPAS M24 DEAGLE:%s",
                SKILLS[s],MOTION_NAMES[m],RANGES[d],c.seconds(),c.kills,c.runs,c.reaction(),c.accuracy(),c.headShare(),guns.c_str());
        }
        for(int s=0;s<4;s++)logLine("[botbalance] SKILL %-6s: mean TTK %.2f s, killed within 1.2 s of being seen %d/%d, first shot %.2f s, accuracy %.0f%%, headshots %.0f%% of hits",SKILLS[s],skillAll[s].seconds(),skillAll[s].quick,skillAll[s].runs,skillAll[s].reaction(),skillAll[s].accuracy(),skillAll[s].headShare());
        // 3. duels
        float odds[4][3]={};
        for(int s=0;s<4;s++)for(int h=0;h<3;h++) {
            Duel d;const int guns[]={W_M4,W_AK,W_MP7};
            for(int i=0;i<72;i++)duel(r,s,SHOOTERS[h],GUNS[i%6],guns[i/6%3],8+(i*7%5)*5.f,unsigned(i*1009+h*31+7),d);
            odds[s][h]=100.f*(d.wins+.5f*d.draws)/std::max(1,d.wins+d.losses+d.draws);
            logLine("[botbalance] DUEL %-6s against a %-7s player: player wins %3.0f%%  (%d/%d/%d, %.1f s each, player accuracy %.0f%%)",SKILLS[s],SHOOTERS[h].name,odds[s][h],d.wins,d.losses,d.draws,d.time/72,100.f*d.hits/std::max(1,d.shots));
        }
        // Bounds, wide enough for tuning and tight enough to stop a drift back to aimbots (or to targets that never hit).
        bool misses=true,moving=true,covered=true,falloff=true,heads=true,order=true;
        for(int s=0;s<4;s++) {
            const auto& c=cell[s];misses&=c[STANDING][0].accuracy()<85&&skillAll[s].accuracy()<40;
            moving&=c[STRAFING][0].accuracy()<c[STANDING][0].accuracy()*.85f&&c[STRAFING][0].seconds()>c[STANDING][0].seconds();
            covered&=c[IN_COVER][0].seconds()>c[STANDING][0].seconds()&&c[IN_COVER][1].accuracy()<c[STANDING][1].accuracy();
            falloff&=c[STANDING][0].seconds()<c[STANDING][1].seconds()&&c[STANDING][1].seconds()<c[STANDING][2].seconds();
            heads&=skillAll[s].headShare()<17;
            if(s)order&=skillAll[s].seconds()<skillAll[s-1].seconds()&&skillAll[s].reaction()<skillAll[s-1].reaction()&&skillAll[s].accuracy()>skillAll[s-1].accuracy();
        }
        check(misses,"every skill misses, even a standing player at 8 m");
        check(moving,"sidestepping makes every bot miss more");
        check(covered,"standing behind a low wall makes every bot miss more");
        check(falloff,"range makes every bot slower to kill");
        check(heads,"headshots stay a matter of chance");
        check(order,"each skill reacts faster, hits more and kills sooner than the one below");
        check(skillAll[0].quick<=6&&skillAll[1].quick<=8&&skillAll[2].quick<=20&&skillAll[3].quick<=32,"kills within 1.2 s of being seen are rare (of 162, a third against a target that stands still)");
        check(skillAll[0].reaction()>.8f&&skillAll[1].reaction()>.55f&&skillAll[2].reaction()>.42f&&skillAll[3].reaction()>.32f,"no bot shoots before a human could");
        check(odds[0][0]>=72,"EASY is clearly beatable by a casual player");
        check(odds[1][0]>=35&&odds[1][0]<=72&&odds[1][1]>=50&&odds[1][1]<=90,"NORMAL is a fair fight");
        check(odds[2][0]<=50&&odds[2][1]>=30&&odds[2][1]<=75,"HARD is tough but winnable");
        check(odds[3][1]>=12&&odds[3][1]<=60&&odds[3][2]>=40,"EXPERT is strong and still loses to good players");
    }
    // 4. modes
    const int modes[]={PVP_TDM,PVP_FFA,PVP_DOM,PVP_SND,PVP_HP,PVP_EVOLUTION,PVP_WW2,PVP_CASTEL,PVP_TRAIN,PVP_KNIVES,PVP_ROCKET_RIOT,PVP_KNOCKOUT,PVP_CHRISTMAS,PVP_INFECTION,PVP_SKYFALL};
    // The suite of --alltests checks one skill and leaves the long walks to --botbalancetest.
    const bool brief=strstr(GetCommandLineA(),"--alltests")!=nullptr;std::string immortal;
    for(int mode:modes) {
        std::string line;
        for(int s=0;s<4;s++){if(brief&&s!=1)continue;const auto h=holdFire(mode,s);
            if(h.ran&&!h.died&&h.shots>0&&mode!=PVP_KNIVES&&mode!=PVP_CHRISTMAS&&mode!=PVP_SKYFALL)immortal+=std::string(" ")+PVP_MODE_NAMES[mode];   // those three have their own weapons
            if(!h.ran||!h.died)snprintf(text,sizeof text,"  %s NOT KILLED (%s, %d shots)",SKILLS[s],h.why.c_str(),h.shots);else snprintf(text,sizeof text,"  %s %.1f s / %d shots",SKILLS[s],h.seconds,h.shots);line+=text;}
        logLine("[botbalance] TRIGGER %-16s%s",PVP_MODE_NAMES[mode],line.c_str());
    }
    check(immortal.empty(),"four rifle hits kill a bot in every mode that uses guns, on the player's own trigger",immortal.c_str());
    if(!brief&&!getenv("MW4_BOT_NOMODES"))for(int mode:modes) {
        std::string line;
        for(int s=0;s<4;s++){const auto m=walkMatch(mode,s,45);
            if(!m.ran){line+="  not started";continue;}
            snprintf(text,sizeof text,"  %s %.1f/min (bots %.1f, %d shots)",SKILLS[s],m.deaths/std::max(.01f,m.minutes),m.botDeaths/std::max(.01f,m.minutes),m.shots);line+=text;}
        logLine("[botbalance] MODE %-16s player deaths:%s",PVP_MODE_NAMES[mode],line.c_str());
    }
    prog::g_prof=profile;prog::g_profDirty=dirty;prog::g_profReadOnly=readOnly;g_set=settings;
    logLine("[botbalance] ---- %d pass, %d fail, %.0f s ----",s_pass,s_fail,(GetTickCount()-began)/1000.f);
    return s_fail;
}
