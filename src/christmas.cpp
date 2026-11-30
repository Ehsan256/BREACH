#include "christmas.h"
#include "christmas_combat.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace {
bool finiteVec(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool groundBounds(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=CHRISTMAS_WORLD_HALF_X&&p.y>=-5&&p.y<=65&&p.z>=-CHRISTMAS_WORLD_HALF_Z&&p.z<=CHRISTMAS_WORLD_MAX_Z;}
bool stageBounds(int stage,const Vec3& p){return groundBounds(p)&&(stage==CHRISTMAS_KINGDOM||p.z<=CHRISTMAS_HOUSE_BACK_Z+.05f);}
bool flightBounds(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=CHRISTMAS_FLIGHT_HALF_X+.01f&&p.y>=23.99f&&p.y<=42.01f&&std::fabs(p.z)<=CHRISTMAS_FLIGHT_HALF_Z+.01f;}
unsigned randomStep(unsigned& seed){seed=hashU(seed+0x9e3779b9u);return seed;}
float randomFloat(unsigned& seed){return (randomStep(seed)&0xffffff)/16777215.f;}
void cap(Vec3& v,float maximum){const float n=length(v);if(n>maximum)v*=maximum/n;}
void award(ChristmasPlayer& p,int value){p.score=std::min(1000000,p.score+value);}
void awardTeam(ChristmasState& s,int winningTeam){
    if(winningTeam==1){if(auto* santa=s.find(s.santaId))award(*santa,100);}
    else if(winningTeam==0)for(auto& p:s.players)if(p.connected&&!s.isSanta(p.id))award(p,50);
}
Vec3 kingdomSpawn(int id){return {float(id%5-2)*2.3f,.05f,CHRISTMAS_HOUSE_BACK_Z+17.f+float(id/5%3)*2.f};}
bool sweptHit(const Vec3& a,const Vec3& b,float radius){const Vec3 d=b-a;const float n=length2(d);const float t=n>1e-8f?clampf(-dot(a,d)/n,0,1):0;return length2(a+d*t)<=radius*radius;}
void clearGuns(ChristmasPlayer& p){p.cookieGun=p.cookieOwned=p.lootMask=p.gunHit=0;p.gunCooldown=p.gunReload=0;for(int i=0;i<3;i++)p.cookieMag[i]=p.cookieReserve[i]=0;p.gunFrom=p.gunTo={};}
void equipCookieBlaster(ChristmasPlayer& p){
    if(p.cookieOwned)return;
    p.cookieGun=p.cookieOwned=1;
    p.cookieMag[0]=christmasGun(1).capacity;
    p.cookieReserve[0]=christmasGun(1).reserve;
}
void resetLife(ChristmasPlayer& p){++p.life;p.status=CHRISTMAS_ALIVE;p.respawn=0;p.snowballs=CHRISTMAS_SNOW_START;p.throwReady=p.refillReady=0;p.rushLeft=p.rushCooldown=p.guardLeft=p.guardCooldown=p.guardHealth=p.guardPulse=p.snowAwardCooldown=0;p.pos=christmasCookieSpawn(p.id);clearGuns(p);}
void respawnSiege(ChristmasState& s,ChristmasPlayer& p){
    const int owned=p.cookieOwned,selected=p.cookieGun,loot=p.lootMask;
    resetLife(p);++p.teleportSerial;
    p.pos=s.isSanta(p.id)?christmasSantaGroundSpawn():christmasHouseSpawn(p.id);
    if(s.isSanta(p.id)){s.santaHealth=CHRISTMAS_SANTA_HEALTH;s.sleighPos=s.renderSleigh=p.pos;s.sleighVel={};s.santaFreeze=s.blur=s.trapSlowLeft=0;}
    else{
        // Keep earned weapons and finite station claims; each life has a fresh
        // combat supply, including a blaster if the cookie died before looting.
        p.cookieOwned=owned?owned:1;p.cookieGun=selected;p.lootMask=loot;
        if(!p.cookieGun)for(int i=0;i<3;++i)if(p.cookieOwned&(1<<i)){p.cookieGun=i+1;break;}
        for(int i=0;i<3;++i)if(p.cookieOwned&(1<<i)){p.cookieMag[i]=christmasGun(i+1).capacity;p.cookieReserve[i]=christmasGun(i+1).reserve;}
    }
}
void tickGun(ChristmasPlayer& p,float step){p.gunCooldown=std::max(0.f,p.gunCooldown-step);if(p.gunReload>0){p.gunReload=std::max(0.f,p.gunReload-step);if(p.gunReload<=0&&p.cookieGun>=1&&p.cookieGun<=3){const int gun=p.cookieGun-1,amount=std::min(std::max(0,christmasGun(p.cookieGun).capacity-p.cookieMag[gun]),p.cookieReserve[gun]);p.cookieMag[gun]+=amount;p.cookieReserve[gun]-=amount;}}}
void flightTick(ChristmasState& s,float dt){
    s.flightTime+=dt;s.nextFlight-=dt;
    if(s.nextFlight<=0){
        std::vector<const ChristmasPlayer*> targets;
        for(const auto& p:s.players)if(p.connected&&!s.isSanta(p.id)&&p.status==CHRISTMAS_ALIVE)targets.push_back(&p);
        const float r=randomFloat(s.seed);
        if(!targets.empty()&&r<.72f){const auto* p=targets[randomStep(s.seed)%targets.size()];s.flightTarget={clampf(p->pos.x+(randomFloat(s.seed)-.5f)*140,-108,108),30+randomFloat(s.seed)*10,clampf(p->pos.z+christmasZ((randomFloat(s.seed)-.5f)*150),christmasZ(-390),christmasZ(390))};}
        else{s.flightTarget={-105+randomFloat(s.seed)*210,27+randomFloat(s.seed)*13,christmasZ(-390+randomFloat(s.seed)*780)};}
        s.nextFlight=5+randomFloat(s.seed)*4;
    }
    const Vec3 delta=s.flightTarget-s.sleighPos;
    Vec3 wanted=normalize(delta)*std::min(28.f,std::max(7.f,length(delta)*.7f));
    wanted.y=clampf(delta.y*1.5f+std::sin(s.flightTime*.7f)*1.2f,-3.5f,3.5f);
    Vec3 acceleration=wanted-s.sleighVel;cap(acceleration,10.f);s.sleighVel+=acceleration*dt;cap(s.sleighVel,28.f);
    s.sleighPos+=s.sleighVel*dt;
    if(std::fabs(s.sleighPos.x)>CHRISTMAS_FLIGHT_HALF_X){s.sleighPos.x=clampf(s.sleighPos.x,-CHRISTMAS_FLIGHT_HALF_X,CHRISTMAS_FLIGHT_HALF_X);s.sleighVel.x*=-.5f;}
    if(std::fabs(s.sleighPos.z)>CHRISTMAS_FLIGHT_HALF_Z){s.sleighPos.z=clampf(s.sleighPos.z,-CHRISTMAS_FLIGHT_HALF_Z,CHRISTMAS_FLIGHT_HALF_Z);s.sleighVel.z*=-.5f;}
    if(s.sleighPos.y<24||s.sleighPos.y>42){s.sleighPos.y=clampf(s.sleighPos.y,24,42);s.sleighVel.y*=-.5f;}
    if(s.sleighVel.x*s.sleighVel.x+s.sleighVel.z*s.sleighVel.z>.04f)s.sleighYaw=std::atan2(-s.sleighVel.x,-s.sleighVel.z);
    if(auto* p=s.find(s.santaId))p->pos=s.sleighPos;
    s.renderSleigh=s.sleighPos;
}
void snowTick(ChristmasState& s,float dt,const Vec3& santaBefore,const ChristmasLOS& los){
    for(auto& b:s.balls){
        const Vec3 previous=b.pos;b.vel.y-=CHRISTMAS_SNOW_GRAVITY*dt;b.pos+=b.vel*dt;b.age+=dt;
        const bool blocked=los&&!los(previous,b.pos);
        if(!blocked&&sweptHit(previous-(santaBefore+Vec3(0,1,0)),b.pos-(s.sleighPos+Vec3(0,1,0)),1.8f)){
            s.blur=std::min(CHRISTMAS_MAX_BLUR,s.blur+(s.stage==CHRISTMAS_HUNT?CHRISTMAS_SNOW_BLUR:1.1f));s.santaFreeze=s.stage==CHRISTMAS_HUNT?CHRISTMAS_SNOW_FREEZE:.45f;
            s.snowHitPulse=.8f;s.lastSnowHit=b.owner;++s.event;b.age=10;
            if(auto* owner=s.find(b.owner))if(owner->connected&&owner->life==b.life&&owner->snowAwardCooldown<=0&&owner->snowAwards<5){award(*owner,2);++owner->snowAwards;owner->snowAwardCooldown=2;}
        }
        if(blocked||!groundBounds(b.pos)||b.pos.y<.1f)b.age=10;
    }
    s.balls.erase(std::remove_if(s.balls.begin(),s.balls.end(),[](const ChristmasSnowball& b){return b.age>=3.5f;}),s.balls.end());
}
}

Vec3 christmasCookieSpawn(int id){return {float((id%5)-2)*2.3f,0,CHRISTMAS_START_Z-christmasZ(float((id/5)%3)*2.2f)};}
Vec3 christmasHouseSpawn(int id){return {(float(id%4)-1.5f)*2.4f,.05f,552.f+float((id/4)%3)*3};}
Vec3 christmasSantaGroundSpawn(){return {0,0,527};}
bool christmasHouseContains(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=12&&p.y>=-.1f&&p.y<=5&&p.z>=CHRISTMAS_FINISH_Z&&p.z<=CHRISTMAS_HOUSE_BACK_Z;}
bool christmasHoneyLakeContains(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=40&&p.y>=-1&&p.y<=8&&p.z>=948&&p.z<=1015;}
const char* christmasPhaseName(int phase){static const char* names[]={"WAITING FOR PLAYERS","THE SLEIGH IS COMING","RUN, LITTLE COOKIES","NEXT SANTA","CHRISTMAS CHAMPION"};return phase>=0&&phase<=CHRISTMAS_FINISHED?names[phase]:names[0];}
const char* christmasStageName(int stage){static const char* names[]={"THE HUNT","HOUSE SIEGE","MAGICAL COOKIE LAND"};return stage>=CHRISTMAS_HUNT&&stage<=CHRISTMAS_KINGDOM?names[stage]:names[0];}
const char* christmasStageSelectionName(int selection){return selection==CHRISTMAS_ALL_STAGES?"ALL 3 STAGES":christmasStageName(selection);}
ChristmasPlayer* ChristmasState::find(int id){for(auto& p:players)if(p.id==id)return &p;return nullptr;}
const ChristmasPlayer* ChristmasState::find(int id)const{for(const auto& p:players)if(p.id==id)return &p;return nullptr;}
bool ChristmasState::alive(int id)const{const auto* p=find(id);return p&&p->connected&&p->status==CHRISTMAS_ALIVE;}
bool ChristmasState::escaped(int id)const{const auto* p=find(id);return p&&p->status==CHRISTMAS_ESCAPED;}
int ChristmasState::connectedCount()const{return int(std::count_if(players.begin(),players.end(),[](const ChristmasPlayer& p){return p.connected;}));}
int ChristmasState::remainingTurns()const{int n=phase==CHRISTMAS_PREPARATION||phase==CHRISTMAS_ACTIVE?1:0;for(const auto& p:players)if(p.connected&&!p.served)++n;return n;}
int ChristmasState::liveCookies()const{int n=0;for(const auto& p:players)if(p.connected&&!isSanta(p.id)&&(p.status==CHRISTMAS_ALIVE||(stage!=CHRISTMAS_KINGDOM&&p.status==CHRISTMAS_RESPAWNING)))++n;return n;}
int ChristmasState::escapedCookies()const{int n=0;for(const auto& p:players)if(!isSanta(p.id)&&p.status==CHRISTMAS_ESCAPED)++n;return n;}
void ChristmasState::refreshDogs(){
    dogCharges=started&&stage==CHRISTMAS_HUNT&&(phase==CHRISTMAS_ACTIVE||phase==CHRISTMAS_PREPARATION)?
        std::max(0,connectedCount()-(alive(santaId)?1:0)-dogsLaunched):0;
}
void ChristmasState::reset(int e,unsigned randomSeed){*this=ChristmasState();epoch=e;seed=randomSeed?randomSeed:1;}
bool ChristmasState::admit(int id,int previousLife,bool bot){
    if(id<=0||id>1000000||previousLife<0||previousLife>=100000||phase==CHRISTMAS_FINISHED)return false;
    auto place=[&](ChristmasPlayer& p) {
        resetLife(p);
        if(stage==CHRISTMAS_HUNT)return;
        p.pos=christmasHouseSpawn(id);
        if(!bot){p.status=CHRISTMAS_ELIMINATED;return;}
        if(stage==CHRISTMAS_SIEGE){++p.teleportSerial;p.materials=2;equipCookieBlaster(p);}
        else {p.pos=kingdomSpawn(id);p.snowballs=CHRISTMAS_SNOW_MAX;}
    };
    if(auto* p=find(id)){
        if(p->connected)return false;
        p->connected=true;p->bot=bot;
        if((bot||stage==CHRISTMAS_HUNT)&&p->status!=CHRISTMAS_ESCAPED)place(*p);
        if(stage==CHRISTMAS_SIEGE&&prepLeft>0)siegeCookies=std::max(1,liveCookies());
        refreshDogs();++event;return true;
    }
    if(players.size()>=CHRISTMAS_MAX_PLAYERS){
        auto retired=players.end();
        for(auto it=players.begin();it!=players.end();++it){
            // Active Kingdom needs departed escapes to decide its team result.
            // Once committed, retaining every escape could strand a full lobby
            // with one host: no slot for the newcomer needed to unpause it.
            const bool pendingEscape=it->status==CHRISTMAS_ESCAPED&&!(phase==CHRISTMAS_INTERMISSION&&roundWinner>=0);
            if(it->connected||isSanta(it->id)||pendingEscape)continue;
            if(std::any_of(balls.begin(),balls.end(),[&](const auto& b){return b.owner==it->id;})||std::any_of(marshmallows.begin(),marshmallows.end(),[&](const auto& b){return b.owner==it->id;}))continue;
            if(retired==players.end()||it->departedTurn<retired->departedTurn||(it->departedTurn==retired->departedTurn&&it->departedAt<retired->departedAt))retired=it;
        }
        if(retired==players.end())return false;
        const int retiredId=retired->id;
        const auto queued=std::find(order.begin(),order.end(),retiredId);
        if(queued!=order.end()){if(std::distance(order.begin(),queued)<nextTurn)--nextTurn;order.erase(queued);}
        if(lastSnowHit==retiredId){lastSnowHit=-1;snowHitPulse=0;}
        players.erase(retired);
    }
    ChristmasPlayer p;p.id=id;p.life=previousLife;p.admission=event+1;p.bot=bot;p.pos=christmasCookieSpawn(id);
    if(started)place(p);
    players.push_back(p);
    if(started)order.push_back(id);
    if(stage==CHRISTMAS_SIEGE&&prepLeft>0)siegeCookies=std::max(1,liveCookies());
    refreshDogs();++event;return true;
}
bool ChristmasState::start(const std::vector<int>& roster){
    if(started||epoch<=0)return false;
    std::vector<int> ids=roster;std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    if(ids.size()<2||ids.size()>CHRISTMAS_MAX_PLAYERS||ids.front()<=0||ids.back()>1000000)return false;
    players.clear();order=ids;for(int id:ids)admit(id);
    for(size_t i=order.size();i>1;--i)std::swap(order[i-1],order[randomStep(seed)%i]);
    started=true;nextTurn=0;beginNextTurn();return true;
}
void ChristmasState::beginNextTurn(){
    if(!started||(phase!=CHRISTMAS_WAITING&&phase!=CHRISTMAS_INTERMISSION)||(phase==CHRISTMAS_INTERMISSION&&phaseLeft>.0001f))return;
    const int previousSanta=santaId;
    santaId=-1;
    while(nextTurn<int(order.size())){const int id=order[nextTurn++];auto* p=find(id);if(p&&p->connected&&!p->served){santaId=id;break;}}
    // A queued participant can reconnect after their disconnected slot was
    // skipped. Give that unserved player one later turn, without duplicating
    // the queue or replaying any Santa turn that already began.
    if(santaId<0)for(int id:order){const auto* p=find(id);if(p&&p->connected&&!p->served){santaId=id;break;}}
    if(santaId<0){
        ++cycle;nextTurn=0;for(auto& p:players)p.served=false;
        for(size_t i=order.size();i>1;--i)std::swap(order[i-1],order[randomStep(seed)%i]);
        auto next=std::find_if(order.begin(),order.end(),[&](int id){const auto* p=find(id);return p&&p->connected&&id!=previousSanta;});
        if(next!=order.end())std::iter_swap(order.begin(),next);
        while(nextTurn<int(order.size())){const int id=order[nextTurn++];const auto* p=find(id);if(p&&p->connected){santaId=id;break;}}
        if(santaId<0){santaId=previousSanta;phase=CHRISTMAS_WAITING;phaseLeft=0;paused=true;return;}
    }
    if(cycle<=0)cycle=1;
    dogs.clear();dogCharges=dogsLaunched=0;
    siegeCookies=siegeSantaKills=siegeCookieKills=0;siegeWinner=-1;
    ++turn;++stageSerial;stage=CHRISTMAS_HUNT;prepLeft=0;roundWinner=-1;santaHealth=CHRISTMAS_SANTA_HEALTH;trapsMask=trapSpentMask=0;trapSlowLeft=0;
    phase=CHRISTMAS_PREPARATION;phaseLeft=CHRISTMAS_PREP_SECONDS;blur=snowHitPulse=santaFreeze=0;lastSnowHit=-1;balls.clear();marshmallows.clear();
    for(auto& p:players){p.progressMask=p.siegeKills=0;p.snowAwards=0;p.arrived=false;p.materials=p.houseSupplyMask=0;p.lastKillAward=-100;if(p.connected)resetLife(p);else{p.pos=christmasCookieSpawn(p.id);p.status=CHRISTMAS_ELIMINATED;p.respawn=0;clearGuns(p);}}
    find(santaId)->served=true;sleighPos=christmasStretchZ({-35,32,-340});sleighVel={};flightTime=nextFlight=0;renderSleigh=sleighPos;find(santaId)->pos=sleighPos;
    paused=connectedCount()<2;
    if(stageSelection>CHRISTMAS_HUNT){phase=CHRISTMAS_ACTIVE;phaseLeft=0;beginStage(stageSelection);}
    refreshDogs();++event;
}
void ChristmasState::endTurn(int winningTeam){
    if((phase!=CHRISTMAS_ACTIVE&&phase!=CHRISTMAS_PREPARATION)||winningTeam< -1||winningTeam>1)return;
    dogs.clear();dogCharges=0;roundWinner=winningTeam;phase=CHRISTMAS_INTERMISSION;phaseLeft=CHRISTMAS_INTERVAL_SECONDS;prepLeft=0;blur=santaFreeze=0;balls.clear();marshmallows.clear();
    awardTeam(*this,winningTeam);
    if(stageSelection!=CHRISTMAS_ALL_STAGES){finish();return;}
    ++event;
}
void ChristmasState::finish(){dogs.clear();dogCharges=0;phase=CHRISTMAS_FINISHED;phaseLeft=0;prepLeft=0;paused=false;balls.clear();marshmallows.clear();blur=santaFreeze=0;winner=-1;int top=-1;for(const auto& p:players)if(p.connected){if(p.score>top){top=p.score;winner=p.id;}else if(p.score==top)winner=-1;}++event;}
bool ChristmasState::disconnect(int id){
    auto* p=find(id);if(!p||!p->connected)return false;
    p->connected=false;p->departedTurn=turn;p->departedAt=clock;++event;
    dogs.erase(std::remove_if(dogs.begin(),dogs.end(),[&](const ChristmasDog& d){return d.target==id;}),dogs.end());
    if(isSanta(id))endTurn(0);
    else if(stage==CHRISTMAS_KINGDOM&&liveCookies()==0)endTurn(escapedCookies()>0?0:1);
    if(stage==CHRISTMAS_SIEGE&&prepLeft>0)siegeCookies=std::max(1,liveCookies());
    refreshDogs();paused=phase!=CHRISTMAS_FINISHED&&connectedCount()<2;
    return true;
}
bool ChristmasState::pose(int id,const Vec3& position){auto* p=find(id);if(phase!=CHRISTMAS_ACTIVE||paused||!p||!p->connected||(isSanta(id)&&(stage==CHRISTMAS_HUNT||prepLeft>0))||p->status!=CHRISTMAS_ALIVE||!stageBounds(stage,position))return false;p->pos=position;if(isSanta(id)){sleighPos=renderSleigh=position;sleighVel={};}return true;}
void ChristmasState::beginStage(int nextStage){
    const bool standaloneStart=stageSelection==nextStage&&stage==CHRISTMAS_HUNT&&stageSelection>CHRISTMAS_HUNT;
    if(phase!=CHRISTMAS_ACTIVE||prepLeft>0||phaseLeft>.0001f||(!standaloneStart&&nextStage!=stage+1)||nextStage>CHRISTMAS_KINGDOM)return;
    dogs.clear();dogCharges=0;stage=nextStage;++stageSerial;balls.clear();marshmallows.clear();blur=snowHitPulse=santaFreeze=0;lastSnowHit=-1;
    if(stage==CHRISTMAS_SIEGE){
        phaseLeft=CHRISTMAS_SIEGE_SECONDS;prepLeft=CHRISTMAS_PREP_SECONDS;
        siegeCookies=std::max(1,connectedCount()-1);
        for(auto& p:players){
            if(!p.connected){if(p.status==CHRISTMAS_RESPAWNING){p.status=CHRISTMAS_ELIMINATED;p.respawn=0;}continue;}
            if(p.status==CHRISTMAS_RESPAWNING)resetLife(p);
            if(p.status==CHRISTMAS_ALIVE){p.pos=isSanta(p.id)?christmasSantaGroundSpawn():christmasHouseSpawn(p.id);++p.teleportSerial;
                if(!isSanta(p.id)){p.materials=std::max(2,p.materials);equipCookieBlaster(p);}}
        }
        sleighPos=renderSleigh=christmasSantaGroundSpawn();sleighVel={};
    }else{
        phaseLeft=CHRISTMAS_KINGDOM_SECONDS;prepLeft=0;
        for(auto& p:players){
            // A death at the Siege deadline must not strand a player without
            // a respawn in the no-respawn chase. Resolve that pending life now.
            if(p.status==CHRISTMAS_RESPAWNING){if(p.connected)respawnSiege(*this,p);else{p.status=CHRISTMAS_ELIMINATED;p.respawn=0;}}
            clearGuns(p);if(p.connected&&p.status==CHRISTMAS_ALIVE&&!isSanta(p.id))p.snowballs=CHRISTMAS_SNOW_MAX;
            if(standaloneStart&&p.connected&&p.status==CHRISTMAS_ALIVE){p.pos=isSanta(p.id)?Vec3(0,.05f,CHRISTMAS_HOUSE_BACK_Z-8):kingdomSpawn(p.id);++p.teleportSerial;}
        }
        if(standaloneStart){sleighPos=renderSleigh=find(santaId)->pos;sleighVel={};}
    }
    ++event;
}
void ChristmasState::endSiege(){
    if(phase!=CHRISTMAS_ACTIVE||stage!=CHRISTMAS_SIEGE)return;
    siegeWinner=siegeCookieKills>=cookieGoal()?0:siegeSantaKills>=santaGoal()?1:-1;
    if(stageSelection==CHRISTMAS_SIEGE){endTurn(siegeWinner);return;}
    awardTeam(*this,siegeWinner);
    phaseLeft=0;beginStage(CHRISTMAS_KINGDOM);
}
bool ChristmasState::fatal(int victim,int killer){
    auto* p=find(victim);if(!fighting()||!p||!p->connected||p->status!=CHRISTMAS_ALIVE||(stage==CHRISTMAS_HUNT&&(isSanta(victim)||christmasHouseContains(p->pos))))return false;
    const bool respawns=stage!=CHRISTMAS_KINGDOM;
    p->status=respawns?CHRISTMAS_RESPAWNING:CHRISTMAS_ELIMINATED;p->respawn=respawns?CHRISTMAS_RESPAWN_SECONDS:0;p->rushLeft=p->guardLeft=p->guardHealth=0;p->gunReload=0;++p->deaths;
    auto* attacker=find(killer);
    if(attacker&&attacker->connected&&killer!=victim&&isSanta(killer)!=isSanta(victim)&&
       (stage==CHRISTMAS_SIEGE||clock-p->lastKillAward>=10)){
        award(*attacker,isSanta(victim)?50:10);++attacker->kills;p->lastKillAward=clock;
        if(stage==CHRISTMAS_SIEGE){++attacker->siegeKills;if(isSanta(victim))++siegeCookieKills;else ++siegeSantaKills;}
    }
    if(isSanta(victim)){santaHealth=0;if(stage!=CHRISTMAS_SIEGE){endTurn(0);return true;}}
    ++event;
    if(stage==CHRISTMAS_SIEGE&&(siegeCookieKills>=cookieGoal()||siegeSantaKills>=santaGoal()))endSiege();
    else if(stage==CHRISTMAS_KINGDOM&&liveCookies()==0)endTurn(escapedCookies()>0?0:1);
    return true;
}
bool ChristmasState::damageSanta(float damage){if(!fighting()||stage==CHRISTMAS_HUNT||!alive(santaId)||!std::isfinite(damage)||damage<=0||damage>50000)return false;santaHealth=std::max(0.f,santaHealth-damage);++event;if(santaHealth<=0)fatal(santaId,-1);return true;}
bool ChristmasState::throwSnow(int id,int request,const Vec3& origin,const Vec3& direction,const ChristmasLOS& los){
    auto* p=find(id);if(!fighting()||stage==CHRISTMAS_SIEGE||!p||!alive(id)||isSanta(id)||p->snowballs<=0||p->throwReady>0||request<=p->lastRequest||request>10000000||balls.size()>=CHRISTMAS_MAX_SNOWBALLS||!groundBounds(origin)||!finiteVec(direction))return false;
    const Vec3 eye=p->pos+Vec3(0,1.3f,0);const float magnitude=length(direction);
    if(length(origin-eye)>1.5f||magnitude<.95f||magnitude>1.05f||(los&&!los(eye,origin)))return false;
    p->lastRequest=request;--p->snowballs;p->throwReady=.8f;
    ChristmasSnowball b;b.id=nextBall++;b.owner=id;b.life=p->life;b.pos=origin;b.vel=normalize(direction)*CHRISTMAS_SNOW_SPEED;balls.push_back(b);++event;return true;
}
bool ChristmasState::refillSnow(int id){auto* p=find(id);if(!fighting()||!p||!alive(id)||isSanta(id)||p->refillReady>0||p->snowballs>=CHRISTMAS_SNOW_MAX)return false;p->snowballs=std::min(CHRISTMAS_SNOW_MAX,p->snowballs+3);p->refillReady=1.5f;++event;return true;}
bool ChristmasState::useAbility(int id,int request,int kind){
    auto* p=find(id);
    if(!fighting()||!p||!alive(id)||isSanta(id)||(stage==CHRISTMAS_HUNT&&christmasHouseContains(p->pos))||request<=p->lastRequest||request>10000000)return false;
    if(kind==3){if(p->guardCooldown>0)return false;p->guardLeft=CHRISTMAS_GUARD_SECONDS;p->guardCooldown=CHRISTMAS_GUARD_COOLDOWN;p->guardHealth=CHRISTMAS_GUARD_HEALTH;p->guardPulse=0;}
    else return false;
    p->lastRequest=request;++event;return true;
}
bool ChristmasState::throwDog(int id,int request,const Vec3& direction){
    auto* owner=find(id);
    if(!fighting()||stage!=CHRISTMAS_HUNT||!isSanta(id)||!alive(id)||!owner||dogCharges<=0||dogs.size()>=CHRISTMAS_MAX_PLAYERS-1||request<=owner->lastRequest||request>10000000||!finiteVec(direction)||std::fabs(length2(direction)-1)>.02f)return false;
    const ChristmasPlayer* target=nullptr;float best=1e30f;
    for(const auto& p:players)if(p.connected&&!isSanta(p.id)&&p.status==CHRISTMAS_ALIVE){
        const Vec3 offset=p.pos-owner->pos;const float distance=length(offset);
        const float score=distance*(1.4f-.4f*dot(normalize(offset),direction))+(dogReveals(p.id)?10000.f:0.f);
        if(score<best){target=&p;best=score;}
    }
    if(!target)return false;
    ChristmasDog dog;dog.id=++dogsLaunched;dog.target=target->id;dog.life=target->life;dog.pos=owner->pos+Vec3(0,1.2f,0);dog.vel=direction*24+Vec3(0,4,0);dog.yaw=std::atan2(-direction.x,-direction.z);
    dog.renderPos=dog.pos;dogs.push_back(dog);refreshDogs();owner->lastRequest=request;++event;return true;
}
bool ChristmasState::dogReveals(int id)const{
    if(!fighting()||stage!=CHRISTMAS_HUNT||!alive(id))return false;
    const auto* p=find(id);for(const auto& dog:dogs)if(dog.target==id&&dog.life==p->life&&dog.age<CHRISTMAS_DOG_SECONDS)return true;return false;
}
float ChristmasState::moveScale(int id)const{const auto* p=find(id);if(!fighting()||!alive(id)||!p)return 1;if(isSanta(id))return santaFreeze>0?.35f:trapSlowLeft>0?.5f:1.f;return stage==CHRISTMAS_HUNT?CHRISTMAS_RUSH_SPEED:1.f;}
float ChristmasState::absorbGuard(int id,float damage){
    auto* p=find(id);if(!std::isfinite(damage)||damage<=0||!fighting()||!alive(id)||isSanta(id)||!p||p->guardLeft<=0||p->guardHealth<=0)return damage;
    const float absorbed=std::min(damage,p->guardHealth);p->guardHealth-=absorbed;p->guardPulse=.35f;
    if(p->guardHealth<=0)p->guardLeft=0;++event;return damage-absorbed;
}
void ChristmasState::tick(float dt,const ChristmasLOS& los){
    if(!started||phase==CHRISTMAS_FINISHED||!std::isfinite(dt)||dt<0)return;
    paused=connectedCount()<2;if(paused)return;
    dt=std::min(dt,.25f);if(dt<=0)return;
    const int steps=std::max(1,int(std::ceil(dt/.025f)));const float step=dt/steps;
    for(int i=0;i<steps&&phase!=CHRISTMAS_FINISHED;++i){
        clock+=step;blur=std::max(0.f,blur-step);snowHitPulse=std::max(0.f,snowHitPulse-step);santaFreeze=std::max(0.f,santaFreeze-step);
        if(prepLeft>0){prepLeft=std::max(0.f,prepLeft-step);for(auto& p:players)if(p.connected&&p.status==CHRISTMAS_ALIVE)tickGun(p,step);continue;}
        phaseLeft=std::max(0.f,phaseLeft-step);
        if(phase==CHRISTMAS_INTERMISSION){if(phaseLeft<=.0001f)beginNextTurn();continue;}
        const Vec3 previous=sleighPos;if(stage==CHRISTMAS_HUNT)flightTick(*this,step);
        if(phase==CHRISTMAS_PREPARATION){if(phaseLeft<=.0001f){phase=CHRISTMAS_ACTIVE;phaseLeft=CHRISTMAS_TURN_SECONDS;++event;}continue;}
        if(phase!=CHRISTMAS_ACTIVE)continue;
        for(auto& dog:dogs)dog.age+=step;
        const auto count=dogs.size();dogs.erase(std::remove_if(dogs.begin(),dogs.end(),[&](const auto& dog){const auto* target=find(dog.target);return dog.age>=CHRISTMAS_DOG_SECONDS||!target||!alive(dog.target)||target->life!=dog.life;}),dogs.end());if(dogs.size()!=count)++event;
        trapSlowLeft=std::max(0.f,trapSlowLeft-step);snowTick(*this,step,previous,los);
        for(auto& p:players){
            if(!p.connected)continue;
            if(p.status==CHRISTMAS_RESPAWNING&&stage!=CHRISTMAS_KINGDOM){p.respawn=std::max(0.f,p.respawn-step);if(p.respawn<=.0001f){if(stage==CHRISTMAS_SIEGE)respawnSiege(*this,p);else resetLife(p);++event;}}
            if(isSanta(p.id))continue;
            p.throwReady=std::max(0.f,p.throwReady-step);p.refillReady=std::max(0.f,p.refillReady-step);
            p.rushLeft=std::max(0.f,p.rushLeft-step);p.rushCooldown=std::max(0.f,p.rushCooldown-step);
            p.guardLeft=std::max(0.f,p.guardLeft-step);p.guardCooldown=std::max(0.f,p.guardCooldown-step);p.guardPulse=std::max(0.f,p.guardPulse-step);
            p.snowAwardCooldown=std::max(0.f,p.snowAwardCooldown-step);if(p.guardLeft<=0)p.guardHealth=0;
            const float beforeReload=p.gunReload;tickGun(p,step);if(beforeReload>0&&p.gunReload<=0)++event;
            if(p.status==CHRISTMAS_ALIVE){
                if(stage==CHRISTMAS_HUNT){
                    for(int checkpoint=0;checkpoint<5;++checkpoint){const Vec3 d=p.pos-CHRISTMAS_SHELTERS[checkpoint];if(d.x*d.x+d.z*d.z<=49&&std::fabs(d.y)<=5&&!(p.progressMask&(1<<checkpoint))){p.progressMask|=1<<checkpoint;award(p,10);++event;}}
                    if(!p.arrived&&christmasHouseContains(p.pos)){p.arrived=true;++p.arrivalSerial;award(p,100);++event;}
                }else if(stage==CHRISTMAS_KINGDOM&&christmasHoneyLakeContains(p.pos)){p.status=CHRISTMAS_ESCAPED;++p.escapes;award(p,100);++event;}
            }
        }
        if(stage==CHRISTMAS_KINGDOM&&santaHealth<=0){fatal(santaId,-1);continue;}
        if(stage==CHRISTMAS_KINGDOM&&liveCookies()==0){endTurn(escapedCookies()>0?0:1);continue;}
        if(stage==CHRISTMAS_HUNT&&stageSelection==CHRISTMAS_HUNT){
            int cookies=0,arrived=0;
            for(const auto& p:players)if(p.connected&&!isSanta(p.id)){++cookies;if(p.arrived)++arrived;}
            if((cookies>0&&arrived==cookies)||phaseLeft<=.0001f){endTurn(arrived>0?0:1);continue;}
        }
        if(phaseLeft<=.0001f){
            if(stage==CHRISTMAS_HUNT)beginStage(CHRISTMAS_SIEGE);
            else if(stage==CHRISTMAS_SIEGE)endSiege();
            else {for(auto& p:players)if(p.connected&&!isSanta(p.id)&&p.status==CHRISTMAS_ALIVE){p.status=CHRISTMAS_ELIMINATED;++p.deaths;p.rushLeft=p.guardLeft=p.guardHealth=0;}endTurn(escapedCookies()>0?0:1);}
        }
    }
}

std::string christmasEncode(const ChristmasState& s){
    std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"CX "<<s.epoch<<" 6 "<<s.seq<<' '<<s.phase<<' '<<s.turn<<' '<<s.santaId<<' '<<s.winner<<' '<<s.event<<' '
        <<int(s.paused)<<' '<<int(s.started)<<' '<<s.clock<<' '<<s.phaseLeft<<' '<<s.blur<<' '<<s.snowHitPulse<<' '<<s.lastSnowHit<<' '<<s.santaFreeze<<' '
        <<s.stage<<' '<<s.stageSerial<<' '<<s.prepLeft<<' '<<s.santaHealth<<' '<<s.roundWinner<<' '<<s.cycle<<' '<<s.trapsMask<<' '<<s.trapSpentMask<<' '<<s.trapSlowLeft<<' '
        <<s.stageSelection<<' '<<s.siegeCookies<<' '<<s.siegeSantaKills<<' '<<s.siegeCookieKills<<' '<<s.siegeWinner<<' '
        <<s.sleighPos.x<<' '<<s.sleighPos.y<<' '<<s.sleighPos.z<<' '<<s.sleighVel.x<<' '<<s.sleighVel.y<<' '<<s.sleighVel.z<<' '<<s.sleighYaw<<' '
        <<s.nextTurn<<' '<<s.order.size();for(int id:s.order)out<<' '<<id;
    out<<' '<<s.players.size();for(const auto& p:s.players)out<<' '<<p.id<<' '<<p.life<<' '<<p.admission<<' '<<p.status<<' '<<p.score<<' '<<p.kills<<' '<<p.escapes<<' '<<p.deaths<<' '<<p.progressMask<<' '<<p.snowballs<<' '<<int(p.connected)<<' '<<int(p.served)<<' '<<p.respawn<<' '<<p.throwReady<<' '<<p.refillReady<<' '<<p.pos.x<<' '<<p.pos.y<<' '<<p.pos.z
        <<' '<<p.rushLeft<<' '<<p.rushCooldown<<' '<<p.guardLeft<<' '<<p.guardCooldown<<' '<<p.guardHealth<<' '<<p.guardPulse<<' '<<p.snowAwardCooldown<<' '<<p.snowAwards
        <<' '<<int(p.arrived)<<' '<<p.arrivalSerial<<' '<<p.teleportSerial<<' '<<p.lastRequest<<' '<<p.cookieGun<<' '<<p.cookieOwned<<' '<<p.cookieMag[0]<<' '<<p.cookieMag[1]<<' '<<p.cookieMag[2]<<' '<<p.cookieReserve[0]<<' '<<p.cookieReserve[1]<<' '<<p.cookieReserve[2]
        <<' '<<p.lootMask<<' '<<p.gunCooldown<<' '<<p.gunReload<<' '<<p.gunShot<<' '<<p.gunHit<<' '<<p.gunFrom.x<<' '<<p.gunFrom.y<<' '<<p.gunFrom.z<<' '<<p.gunTo.x<<' '<<p.gunTo.y<<' '<<p.gunTo.z<<' '<<p.materials<<' '<<p.houseSupplyMask<<' '<<p.siegeKills<<' '<<int(p.bot);
    out<<' '<<s.balls.size();for(const auto& b:s.balls)out<<' '<<b.id<<' '<<b.owner<<' '<<b.life<<' '<<b.pos.x<<' '<<b.pos.y<<' '<<b.pos.z<<' '<<b.vel.x<<' '<<b.vel.y<<' '<<b.vel.z<<' '<<b.age;
    out<<' '<<s.marshmallows.size();for(const auto& b:s.marshmallows)out<<' '<<b.id<<' '<<b.owner<<' '<<b.life<<' '<<b.stageSerial<<' '<<b.pos.x<<' '<<b.pos.y<<' '<<b.pos.z<<' '<<b.vel.x<<' '<<b.vel.y<<' '<<b.vel.z<<' '<<b.age;
    out<<' '<<s.dogCharges<<' '<<s.dogsLaunched<<' '<<s.dogs.size();for(const auto& dog:s.dogs)out<<' '<<dog.id<<' '<<dog.target<<' '<<dog.life<<' '<<dog.age<<' '<<dog.yaw<<' '<<dog.pos.x<<' '<<dog.pos.y<<' '<<dog.pos.z<<' '<<dog.vel.x<<' '<<dog.vel.y<<' '<<dog.vel.z;
    return out.str();
}
bool christmasDecode(const std::string& line,int epoch,ChristmasState& out){
    if(epoch<=0||line.size()>14000)return false;
    ChristmasState s;std::istringstream in(line);std::string tag,extra;int version=0,paused=0,started=0,count=0;
    if(!(in>>tag>>s.epoch>>version>>s.seq>>s.phase>>s.turn>>s.santaId>>s.winner>>s.event>>paused>>started>>s.clock>>s.phaseLeft>>s.blur>>s.snowHitPulse>>s.lastSnowHit>>s.santaFreeze
        >>s.stage>>s.stageSerial>>s.prepLeft>>s.santaHealth>>s.roundWinner>>s.cycle>>s.trapsMask>>s.trapSpentMask>>s.trapSlowLeft
        >>s.stageSelection>>s.siegeCookies>>s.siegeSantaKills>>s.siegeCookieKills>>s.siegeWinner
        >>s.sleighPos.x>>s.sleighPos.y>>s.sleighPos.z>>s.sleighVel.x>>s.sleighVel.y>>s.sleighVel.z>>s.sleighYaw>>s.nextTurn>>count))return false;
    if(tag!="CX"||s.epoch!=epoch||version!=6||s.seq<=0||s.seq>10000000||s.phase<CHRISTMAS_WAITING||s.phase>CHRISTMAS_FINISHED||s.turn<0||s.turn>100000||s.event<0||s.event>10000000||paused<0||paused>1||started<0||started>1||count<0||count>16||s.nextTurn<0||s.nextTurn>count)return false;
    const auto bounded=[](float value,float maximum){return std::isfinite(value)&&value>=0&&value<=maximum+.01f;};
    if(s.stageSelection<CHRISTMAS_ALL_STAGES||s.stageSelection>CHRISTMAS_KINGDOM||
        (started&&s.stageSelection!=CHRISTMAS_ALL_STAGES&&s.stageSelection!=s.stage)||
        s.siegeCookies<0||s.siegeCookies>=CHRISTMAS_MAX_PLAYERS||
        (s.stage==CHRISTMAS_SIEGE&&s.siegeCookies==0)||s.siegeSantaKills<0||s.siegeSantaKills>s.santaGoal()||
        s.siegeCookieKills<0||s.siegeCookieKills>s.cookieGoal()||s.siegeWinner< -1||s.siegeWinner>1||
        (s.siegeWinner==0&&s.siegeCookieKills!=s.cookieGoal())||(s.siegeWinner==1&&s.siegeSantaKills!=s.santaGoal()))return false;
    if(s.stage<CHRISTMAS_HUNT||s.stage>CHRISTMAS_KINGDOM||s.stageSerial<0||s.stageSerial>1000000||s.cycle<0||s.cycle>100000||s.roundWinner< -1||s.roundWinner>1||s.trapsMask<0||s.trapsMask>3||s.trapSpentMask<0||s.trapSpentMask>3||!bounded(s.trapSlowLeft,3)||!bounded(s.prepLeft,CHRISTMAS_PREP_SECONDS)||!bounded(s.santaHealth,CHRISTMAS_SANTA_HEALTH))return false;
    if(!bounded(s.clock,36000000)||!bounded(s.phaseLeft,CHRISTMAS_TURN_SECONDS)||!bounded(s.blur,CHRISTMAS_MAX_BLUR)||!bounded(s.santaFreeze,CHRISTMAS_SNOW_FREEZE)||!bounded(s.snowHitPulse,1)||(s.stage==CHRISTMAS_HUNT?!flightBounds(s.sleighPos):!stageBounds(s.stage,s.sleighPos))||!finiteVec(s.sleighVel)||length(s.sleighVel)>28.01f||!std::isfinite(s.sleighYaw)||std::fabs(s.sleighYaw)>PI+.01f)return false;
    if((s.prepLeft>0&&(s.stage!=CHRISTMAS_SIEGE||s.phase!=CHRISTMAS_ACTIVE))||(s.roundWinner>=0&&s.phase!=CHRISTMAS_INTERMISSION&&s.phase!=CHRISTMAS_FINISHED))return false;
    if(s.phase==CHRISTMAS_PREPARATION&&s.stage!=CHRISTMAS_HUNT)return false;
    const float timerLimit=s.phase==CHRISTMAS_PREPARATION?CHRISTMAS_PREP_SECONDS:s.phase==CHRISTMAS_INTERMISSION?CHRISTMAS_INTERVAL_SECONDS:s.stage==CHRISTMAS_SIEGE?CHRISTMAS_SIEGE_SECONDS:s.stage==CHRISTMAS_KINGDOM?CHRISTMAS_KINGDOM_SECONDS:CHRISTMAS_TURN_SECONDS;
    if(s.phaseLeft>timerLimit+.01f)return false;
    s.paused=paused!=0;s.started=started!=0;std::set<int> orderIds;
    for(int i=0;i<count;i++){int id=0;if(!(in>>id)||id<=0||id>1000000||!orderIds.insert(id).second)return false;s.order.push_back(id);}
    if(!(in>>count)||count<0||count>16)return false;std::set<int> ids,admissions;
    for(int i=0;i<count;i++){
        ChristmasPlayer p;int connected=0,served=0,arrived=0,bot=0;
        if(!(in>>p.id>>p.life>>p.admission>>p.status>>p.score>>p.kills>>p.escapes>>p.deaths>>p.progressMask>>p.snowballs>>connected>>served>>p.respawn>>p.throwReady>>p.refillReady>>p.pos.x>>p.pos.y>>p.pos.z
            >>p.rushLeft>>p.rushCooldown>>p.guardLeft>>p.guardCooldown>>p.guardHealth>>p.guardPulse>>p.snowAwardCooldown>>p.snowAwards
            >>arrived>>p.arrivalSerial>>p.teleportSerial>>p.lastRequest>>p.cookieGun>>p.cookieOwned>>p.cookieMag[0]>>p.cookieMag[1]>>p.cookieMag[2]>>p.cookieReserve[0]>>p.cookieReserve[1]>>p.cookieReserve[2]
            >>p.lootMask>>p.gunCooldown>>p.gunReload>>p.gunShot>>p.gunHit>>p.gunFrom.x>>p.gunFrom.y>>p.gunFrom.z>>p.gunTo.x>>p.gunTo.y>>p.gunTo.z>>p.materials>>p.houseSupplyMask>>p.siegeKills>>bot))return false;
        if(bot<0||bot>1||p.siegeKills<0||p.siegeKills>p.kills||p.siegeKills>(p.id==s.santaId?s.siegeSantaKills:s.siegeCookieKills))return false;
        if(p.id<=0||p.id>1000000||!ids.insert(p.id).second||p.life<0||p.life>100000||p.admission<=0||p.admission>s.event||!admissions.insert(p.admission).second||p.status<CHRISTMAS_ALIVE||p.status>CHRISTMAS_ELIMINATED||p.score<0||p.score>1000000||p.kills<0||p.kills>100000||p.escapes<0||p.escapes>100000||p.deaths<0||p.deaths>100000||p.progressMask<0||p.progressMask>31||p.snowballs<0||p.snowballs>CHRISTMAS_SNOW_MAX||connected<0||connected>1||served<0||served>1)return false;
        if(!bounded(p.respawn,CHRISTMAS_RESPAWN_SECONDS)||!bounded(p.throwReady,.8f)||!bounded(p.refillReady,1.5f)||!stageBounds(s.stage,p.pos))return false;
        if(p.status!=CHRISTMAS_RESPAWNING&&p.respawn>.001f)return false;
        if(!bounded(p.rushLeft,CHRISTMAS_RUSH_SECONDS)||!bounded(p.rushCooldown,CHRISTMAS_RUSH_COOLDOWN)||!bounded(p.guardLeft,CHRISTMAS_GUARD_SECONDS)||!bounded(p.guardCooldown,CHRISTMAS_GUARD_COOLDOWN)||!bounded(p.guardHealth,CHRISTMAS_GUARD_HEALTH)||!bounded(p.guardPulse,.35f)||!bounded(p.snowAwardCooldown,2)||p.snowAwards<0||p.snowAwards>5)return false;
        if(arrived<0||arrived>1||p.arrivalSerial<0||p.arrivalSerial>1000000||p.teleportSerial<0||p.teleportSerial>1000000||p.lastRequest<0||p.lastRequest>10000000||p.cookieGun<0||p.cookieGun>3||p.cookieOwned<0||p.cookieOwned>7||(p.cookieGun&&!(p.cookieOwned&(1<<(p.cookieGun-1))))||p.lootMask<0||p.lootMask>63||!bounded(p.gunCooldown,1.2f)||!bounded(p.gunReload,2.5f)||p.gunShot<0||p.gunShot>10000000||p.gunHit<0||p.gunHit>1||!finiteVec(p.gunFrom)||!finiteVec(p.gunTo)||length2(p.gunFrom)>4000000||length2(p.gunTo)>4000000||p.materials<0||p.materials>9||p.houseSupplyMask<0||p.houseSupplyMask>7)return false;
        const int reserveCaps[]={60,80,32};for(int gun=0;gun<3;gun++)if(p.cookieMag[gun]<0||p.cookieMag[gun]>christmasGun(gun+1).capacity||p.cookieReserve[gun]<0||p.cookieReserve[gun]>reserveCaps[gun])return false;
        for(int gun=0;gun<3;gun++)if(!(p.cookieOwned&(1<<gun))&&(p.cookieMag[gun]||p.cookieReserve[gun]))return false;
        if(p.gunReload>0&&p.cookieGun==0)return false;
        if((s.stage==CHRISTMAS_KINGDOM&&p.status==CHRISTMAS_RESPAWNING)||(s.stage==CHRISTMAS_KINGDOM&&(p.cookieGun||p.cookieOwned||p.gunReload>0)))return false;
        p.connected=connected!=0;p.served=served!=0;p.arrived=arrived!=0;p.bot=bot!=0;s.players.push_back(p);
    }
    for(int id:s.order)if(!s.find(id))return false;
    if(s.started&&(s.players.size()<2||s.order.size()!=s.players.size()||s.turn<1||s.stageSerial<1||s.cycle<1||!s.find(s.santaId)||!s.find(s.santaId)->served))return false;
    if(s.winner!=-1&&(!s.find(s.winner)||s.phase!=CHRISTMAS_FINISHED))return false;
    if(s.lastSnowHit!=-1&&!s.find(s.lastSnowHit))return false;
    if(!(in>>count)||count<0||count>CHRISTMAS_MAX_SNOWBALLS)return false;std::set<int> projectiles;
    for(int i=0;i<count;i++){
        ChristmasSnowball b;if(!(in>>b.id>>b.owner>>b.life>>b.pos.x>>b.pos.y>>b.pos.z>>b.vel.x>>b.vel.y>>b.vel.z>>b.age))return false;
        const auto* p=s.find(b.owner);if(b.id<=0||b.id>10000000||!projectiles.insert(b.id).second||!p||b.owner==s.santaId||b.life<=0||b.life>p->life||!groundBounds(b.pos)||!finiteVec(b.vel)||length(b.vel)>110||!std::isfinite(b.age)||b.age<0||b.age>3.501f)return false;
        s.balls.push_back(b);
    }
    if(!(in>>count)||count<0||count>CHRISTMAS_MAX_MARSHMALLOWS)return false;projectiles.clear();
    for(int i=0;i<count;i++){
        ChristmasMarshmallow b;if(!(in>>b.id>>b.owner>>b.life>>b.stageSerial>>b.pos.x>>b.pos.y>>b.pos.z>>b.vel.x>>b.vel.y>>b.vel.z>>b.age))return false;
        const auto* p=s.find(b.owner);if(s.stage!=CHRISTMAS_SIEGE||b.id<=0||b.id>10000000||!projectiles.insert(b.id).second||!p||b.owner==s.santaId||b.life<=0||b.life>p->life||b.stageSerial!=s.stageSerial||!groundBounds(b.pos)||!finiteVec(b.vel)||length(b.vel)>60.01f||!bounded(b.age,4))return false;s.marshmallows.push_back(b);
    }
    int charges;
    if(!(in>>charges>>s.dogsLaunched>>count)||s.dogsLaunched<0||s.dogsLaunched>=CHRISTMAS_MAX_PLAYERS||
        count<0||count>s.dogsLaunched||(s.stage!=CHRISTMAS_HUNT&&count))return false;
    s.refreshDogs();if(charges!=s.dogCharges)return false;
    std::set<int> dogIds;
    for(int i=0;i<count;++i){ChristmasDog dog;
        if(!(in>>dog.id>>dog.target>>dog.life>>dog.age>>dog.yaw>>dog.pos.x>>dog.pos.y>>dog.pos.z>>dog.vel.x>>dog.vel.y>>dog.vel.z))return false;
        const auto* target=s.find(dog.target);
        if(dog.id<1||dog.id>s.dogsLaunched||!dogIds.insert(dog.id).second||!target||dog.target==s.santaId||dog.life<=0||dog.life>target->life||!bounded(dog.age,CHRISTMAS_DOG_SECONDS)||!std::isfinite(dog.yaw)||std::fabs(dog.yaw)>PI+.01f||!groundBounds(dog.pos)||!finiteVec(dog.vel)||length(dog.vel)>85)return false;
        dog.renderPos=dog.pos;
        if(out.epoch==s.epoch&&out.turn==s.turn)for(const auto& old:out.dogs)if(old.id==dog.id){if(old.target!=dog.target||old.life!=dog.life)return false;dog.renderPos=old.renderPos;dog.age=std::max(dog.age,old.age);}
        s.dogs.push_back(dog);
    }
    if(in>>extra)return false;
    const bool same=out.epoch==epoch;
    int retiredPrefix=0;if(same&&s.cycle==out.cycle)for(int i=0;i<out.nextTurn&&i<int(out.order.size());++i){const auto* next=s.find(out.order[i]);const auto* previous=out.find(out.order[i]);if(!next||(previous&&next->admission!=previous->admission))++retiredPrefix;}
    if(same&&(s.seq<=out.seq||s.clock<out.clock-.01f||s.turn<out.turn||s.event<out.event||s.stageSerial<out.stageSerial||s.cycle<out.cycle||(s.cycle==out.cycle&&s.nextTurn<out.nextTurn-retiredPrefix)||(s.turn==out.turn&&s.stage<out.stage)))return false;
    if(same&&((s.turn==out.turn&&s.santaId!=out.santaId)||((s.turn>out.turn||s.stage!=out.stage)&&s.stageSerial<=out.stageSerial)||(s.cycle>out.cycle&&s.turn<=out.turn)))return false;
    if(same&&(s.stageSelection!=out.stageSelection||(s.turn==out.turn&&(s.dogsLaunched<out.dogsLaunched||
        s.siegeSantaKills<out.siegeSantaKills||s.siegeCookieKills<out.siegeCookieKills))))return false;
    if(same)for(const auto& p:s.players)if(const auto* previous=out.find(p.id)){
        if(p.admission<previous->admission||p.life<previous->life)return false;
        if(p.admission!=previous->admission){
            // A bounded roster can retire and then readmit the same network
            // ID between two received snapshots. Only a newly created record
            // with a newer life may restart its score and input counters.
            if(p.admission<=out.event||p.life<=previous->life)return false;
            continue;
        }
        if(p.score<previous->score||p.kills<previous->kills||p.escapes<previous->escapes||p.deaths<previous->deaths||p.arrivalSerial<previous->arrivalSerial||p.teleportSerial<previous->teleportSerial||p.lastRequest<previous->lastRequest||(s.cycle==out.cycle&&previous->served&&!p.served)||(s.turn==out.turn&&previous->arrived&&!p.arrived))return false;
    }
    s.renderSleigh=same&&s.stageSerial==out.stageSerial?out.renderSleigh:s.sleighPos;s.receivedAge=0;out=std::move(s);return true;
}
