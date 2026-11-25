#include "christmas.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace {
bool finiteVec(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool groundBounds(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=CHRISTMAS_WORLD_HALF_X&&p.y>=-5&&p.y<=65&&std::fabs(p.z)<=CHRISTMAS_WORLD_HALF_Z;}
bool flightBounds(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=CHRISTMAS_FLIGHT_HALF_X+.01f&&p.y>=23.99f&&p.y<=42.01f&&std::fabs(p.z)<=CHRISTMAS_FLIGHT_HALF_Z+.01f;}
unsigned randomStep(unsigned& seed){seed=hashU(seed+0x9e3779b9u);return seed;}
float randomFloat(unsigned& seed){return (randomStep(seed)&0xffffff)/16777215.f;}
void cap(Vec3& v,float maximum){const float n=length(v);if(n>maximum)v*=maximum/n;}
void award(ChristmasPlayer& p,int value){p.score=std::min(1000000,p.score+value);}
bool sweptHit(const Vec3& a,const Vec3& b,float radius){const Vec3 d=b-a;const float n=length2(d);const float t=n>1e-8f?clampf(-dot(a,d)/n,0,1):0;return length2(a+d*t)<=radius*radius;}
void resetLife(ChristmasPlayer& p){++p.life;p.status=CHRISTMAS_ALIVE;p.respawn=0;p.snowballs=CHRISTMAS_SNOW_START;p.throwReady=p.refillReady=0;p.rushLeft=p.rushCooldown=p.guardLeft=p.guardCooldown=p.guardHealth=p.guardPulse=p.snowAwardCooldown=0;p.pos=christmasCookieSpawn(p.id);}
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
            s.blur=std::min(CHRISTMAS_MAX_BLUR,s.blur+CHRISTMAS_SNOW_BLUR);s.santaFreeze=CHRISTMAS_SNOW_FREEZE;
            s.snowHitPulse=.8f;s.lastSnowHit=b.owner;++s.event;b.age=10;
            if(auto* owner=s.find(b.owner))if(owner->connected&&owner->life==b.life&&owner->snowAwardCooldown<=0&&owner->snowAwards<5){award(*owner,2);++owner->snowAwards;owner->snowAwardCooldown=2;}
        }
        if(blocked||!groundBounds(b.pos)||b.pos.y<.1f)b.age=10;
    }
    s.balls.erase(std::remove_if(s.balls.begin(),s.balls.end(),[](const ChristmasSnowball& b){return b.age>=3.5f;}),s.balls.end());
}
}

Vec3 christmasCookieSpawn(int id){return {float((id%5)-2)*2.3f,0,CHRISTMAS_START_Z-christmasZ(float((id/5)%3)*2.2f)};}
bool christmasHouseContains(const Vec3& p){return finiteVec(p)&&std::fabs(p.x)<=12&&p.y>=-.1f&&p.y<=5&&p.z>=CHRISTMAS_FINISH_Z&&p.z<=CHRISTMAS_HOUSE_BACK_Z;}
const char* christmasPhaseName(int phase){static const char* names[]={"WAITING FOR PLAYERS","THE SLEIGH IS COMING","RUN, LITTLE COOKIES","NEXT SANTA","CHRISTMAS CHAMPION"};return phase>=0&&phase<=CHRISTMAS_FINISHED?names[phase]:names[0];}
ChristmasPlayer* ChristmasState::find(int id){for(auto& p:players)if(p.id==id)return &p;return nullptr;}
const ChristmasPlayer* ChristmasState::find(int id)const{for(const auto& p:players)if(p.id==id)return &p;return nullptr;}
bool ChristmasState::alive(int id)const{const auto* p=find(id);return p&&p->connected&&p->status==CHRISTMAS_ALIVE;}
bool ChristmasState::escaped(int id)const{const auto* p=find(id);return p&&p->status==CHRISTMAS_ESCAPED;}
int ChristmasState::connectedCount()const{return int(std::count_if(players.begin(),players.end(),[](const ChristmasPlayer& p){return p.connected;}));}
int ChristmasState::remainingTurns()const{int n=phase==CHRISTMAS_PREPARATION||phase==CHRISTMAS_ACTIVE?1:0;for(const auto& p:players)if(p.connected&&!p.served)++n;return n;}
void ChristmasState::reset(int e,unsigned randomSeed){*this=ChristmasState();epoch=e;seed=randomSeed?randomSeed:1;}
bool ChristmasState::admit(int id){
    if(id<=0||id>1000000||phase==CHRISTMAS_FINISHED)return false;
    if(auto* p=find(id)){if(p->connected)return false;p->connected=true;if(p->status!=CHRISTMAS_ESCAPED)resetLife(*p);++event;return true;}
    if(players.size()>=CHRISTMAS_MAX_PLAYERS)return false;
    ChristmasPlayer p;p.id=id;p.pos=christmasCookieSpawn(id);if(started)resetLife(p);players.push_back(p);
    if(started)order.push_back(id);++event;return true;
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
    if(!started||phase==CHRISTMAS_FINISHED)return;
    const int previousSanta=santaId;
    santaId=-1;
    while(nextTurn<int(order.size())){const int id=order[nextTurn++];auto* p=find(id);if(p&&p->connected&&!p->served){santaId=id;break;}}
    // A queued participant can reconnect after their disconnected slot was
    // skipped. Give that unserved player one later turn, without duplicating
    // the queue or replaying any Santa turn that already began.
    if(santaId<0)for(int id:order){const auto* p=find(id);if(p&&p->connected&&!p->served){santaId=id;break;}}
    if(santaId<0){santaId=previousSanta;finish();return;}
    ++turn;phase=CHRISTMAS_PREPARATION;phaseLeft=CHRISTMAS_PREP_SECONDS;blur=snowHitPulse=santaFreeze=0;lastSnowHit=-1;balls.clear();
    for(auto& p:players){p.progressMask=0;p.snowAwards=0;p.lastKillAward=-100;if(p.connected)resetLife(p);}
    find(santaId)->served=true;sleighPos=christmasStretchZ({-35,32,-340});sleighVel={};flightTime=nextFlight=0;renderSleigh=sleighPos;find(santaId)->pos=sleighPos;
    paused=connectedCount()<2;++event;
}
void ChristmasState::endTurn(){if(phase!=CHRISTMAS_ACTIVE&&phase!=CHRISTMAS_PREPARATION)return;phase=CHRISTMAS_INTERMISSION;phaseLeft=CHRISTMAS_INTERVAL_SECONDS;blur=santaFreeze=0;balls.clear();++event;}
void ChristmasState::finish(){phase=CHRISTMAS_FINISHED;phaseLeft=0;paused=false;balls.clear();blur=santaFreeze=0;winner=-1;int top=-1;for(const auto& p:players)if(p.connected){if(p.score>top){top=p.score;winner=p.id;}else if(p.score==top)winner=-1;}++event;}
bool ChristmasState::disconnect(int id){auto* p=find(id);if(!p||!p->connected)return false;p->connected=false;++event;if(isSanta(id))endTurn();paused=connectedCount()<2;return true;}
bool ChristmasState::pose(int id,const Vec3& position){auto* p=find(id);if(!p||!p->connected||isSanta(id)||p->status!=CHRISTMAS_ALIVE||!groundBounds(position))return false;p->pos=position;return true;}
bool ChristmasState::fatal(int victim,int killer){
    auto* p=find(victim);if(!fighting()||!p||!p->connected||p->status!=CHRISTMAS_ALIVE||isSanta(victim)||christmasHouseContains(p->pos))return false;
    p->status=CHRISTMAS_RESPAWNING;p->respawn=CHRISTMAS_RESPAWN_SECONDS;p->rushLeft=p->guardLeft=p->guardHealth=0;++p->deaths;
    auto* attacker=find(killer);if(attacker&&attacker->connected&&killer==santaId&&clock-p->lastKillAward>=10){award(*attacker,10);++attacker->kills;p->lastKillAward=clock;}
    ++event;return true;
}
bool ChristmasState::throwSnow(int id,int request,const Vec3& origin,const Vec3& direction,const ChristmasLOS& los){
    auto* p=find(id);if(!fighting()||!p||!alive(id)||isSanta(id)||p->snowballs<=0||p->throwReady>0||request<=p->lastRequest||request>10000000||balls.size()>=CHRISTMAS_MAX_SNOWBALLS||!finiteVec(origin)||!finiteVec(direction))return false;
    const Vec3 eye=p->pos+Vec3(0,1.3f,0);const float magnitude=length(direction);
    if(length(origin-eye)>1.5f||magnitude<.95f||magnitude>1.05f||(los&&!los(eye,origin)))return false;
    p->lastRequest=request;--p->snowballs;p->throwReady=.8f;
    ChristmasSnowball b;b.id=nextBall++;b.owner=id;b.life=p->life;b.pos=origin;b.vel=normalize(direction)*CHRISTMAS_SNOW_SPEED;balls.push_back(b);++event;return true;
}
bool ChristmasState::refillSnow(int id){auto* p=find(id);if(!fighting()||!p||!alive(id)||isSanta(id)||p->refillReady>0||p->snowballs>=CHRISTMAS_SNOW_MAX)return false;p->snowballs=std::min(CHRISTMAS_SNOW_MAX,p->snowballs+3);p->refillReady=1.5f;++event;return true;}
bool ChristmasState::useAbility(int id,int request,int kind){
    auto* p=find(id);
    if(!fighting()||!p||!alive(id)||isSanta(id)||christmasHouseContains(p->pos)||request<=p->lastRequest||request>10000000)return false;
    if(kind==2){if(p->rushCooldown>0)return false;p->rushLeft=CHRISTMAS_RUSH_SECONDS;p->rushCooldown=CHRISTMAS_RUSH_COOLDOWN;}
    else if(kind==3){if(p->guardCooldown>0)return false;p->guardLeft=CHRISTMAS_GUARD_SECONDS;p->guardCooldown=CHRISTMAS_GUARD_COOLDOWN;p->guardHealth=CHRISTMAS_GUARD_HEALTH;p->guardPulse=0;}
    else return false;
    p->lastRequest=request;++event;return true;
}
float ChristmasState::moveScale(int id)const{const auto* p=find(id);return fighting()&&alive(id)&&!isSanta(id)&&p&&p->rushLeft>0?CHRISTMAS_RUSH_SPEED:1.f;}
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
        clock+=step;phaseLeft=std::max(0.f,phaseLeft-step);blur=std::max(0.f,blur-step);snowHitPulse=std::max(0.f,snowHitPulse-step);santaFreeze=std::max(0.f,santaFreeze-step);
        if(phase==CHRISTMAS_INTERMISSION){if(phaseLeft<=.0001f)beginNextTurn();continue;}
        const Vec3 previous=sleighPos;flightTick(*this,step);
        if(phase==CHRISTMAS_PREPARATION){if(phaseLeft<=.0001f){phase=CHRISTMAS_ACTIVE;phaseLeft=CHRISTMAS_TURN_SECONDS;++event;}continue;}
        if(phase!=CHRISTMAS_ACTIVE)continue;
        snowTick(*this,step,previous,los);
        int remaining=0;
        for(auto& p:players){
            if(!p.connected||isSanta(p.id))continue;
            p.throwReady=std::max(0.f,p.throwReady-step);p.refillReady=std::max(0.f,p.refillReady-step);
            p.rushLeft=std::max(0.f,p.rushLeft-step);p.rushCooldown=std::max(0.f,p.rushCooldown-step);
            p.guardLeft=std::max(0.f,p.guardLeft-step);p.guardCooldown=std::max(0.f,p.guardCooldown-step);p.guardPulse=std::max(0.f,p.guardPulse-step);
            p.snowAwardCooldown=std::max(0.f,p.snowAwardCooldown-step);if(p.guardLeft<=0)p.guardHealth=0;
            if(p.status==CHRISTMAS_RESPAWNING){p.respawn=std::max(0.f,p.respawn-step);if(p.respawn<=.0001f){resetLife(p);++event;}}
            if(p.status==CHRISTMAS_ALIVE){
                for(int checkpoint=0;checkpoint<5;++checkpoint){const Vec3 d=p.pos-CHRISTMAS_SHELTERS[checkpoint];if(d.x*d.x+d.z*d.z<=49&&std::fabs(d.y)<=5&&!(p.progressMask&(1<<checkpoint))){p.progressMask|=1<<checkpoint;award(p,10);++event;}}
                if(christmasHouseContains(p.pos)){p.status=CHRISTMAS_ESCAPED;++p.escapes;award(p,100);++event;}
            }
            if(p.status!=CHRISTMAS_ESCAPED)++remaining;
        }
        if(phaseLeft<=.0001f||remaining==0)endTurn();
    }
}

std::string christmasEncode(const ChristmasState& s){
    std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"CX "<<s.epoch<<" 2 "<<s.seq<<' '<<s.phase<<' '<<s.turn<<' '<<s.santaId<<' '<<s.winner<<' '<<s.event<<' '
        <<int(s.paused)<<' '<<int(s.started)<<' '<<s.clock<<' '<<s.phaseLeft<<' '<<s.blur<<' '<<s.snowHitPulse<<' '<<s.lastSnowHit<<' '<<s.santaFreeze<<' '
        <<s.sleighPos.x<<' '<<s.sleighPos.y<<' '<<s.sleighPos.z<<' '<<s.sleighVel.x<<' '<<s.sleighVel.y<<' '<<s.sleighVel.z<<' '<<s.sleighYaw<<' '
        <<s.nextTurn<<' '<<s.order.size();for(int id:s.order)out<<' '<<id;
    out<<' '<<s.players.size();for(const auto& p:s.players)out<<' '<<p.id<<' '<<p.life<<' '<<p.status<<' '<<p.score<<' '<<p.kills<<' '<<p.escapes<<' '<<p.deaths<<' '<<p.progressMask<<' '<<p.snowballs<<' '<<int(p.connected)<<' '<<int(p.served)<<' '<<p.respawn<<' '<<p.throwReady<<' '<<p.refillReady<<' '<<p.pos.x<<' '<<p.pos.y<<' '<<p.pos.z
        <<' '<<p.rushLeft<<' '<<p.rushCooldown<<' '<<p.guardLeft<<' '<<p.guardCooldown<<' '<<p.guardHealth<<' '<<p.guardPulse<<' '<<p.snowAwardCooldown<<' '<<p.snowAwards;
    out<<' '<<s.balls.size();for(const auto& b:s.balls)out<<' '<<b.id<<' '<<b.owner<<' '<<b.life<<' '<<b.pos.x<<' '<<b.pos.y<<' '<<b.pos.z<<' '<<b.vel.x<<' '<<b.vel.y<<' '<<b.vel.z<<' '<<b.age;
    return out.str();
}
bool christmasDecode(const std::string& line,int epoch,ChristmasState& out){
    if(epoch<=0||line.size()>12000)return false;
    ChristmasState s;std::istringstream in(line);std::string tag,extra;int version=0,paused=0,started=0,count=0;
    if(!(in>>tag>>s.epoch>>version>>s.seq>>s.phase>>s.turn>>s.santaId>>s.winner>>s.event>>paused>>started>>s.clock>>s.phaseLeft>>s.blur>>s.snowHitPulse>>s.lastSnowHit>>s.santaFreeze
        >>s.sleighPos.x>>s.sleighPos.y>>s.sleighPos.z>>s.sleighVel.x>>s.sleighVel.y>>s.sleighVel.z>>s.sleighYaw>>s.nextTurn>>count))return false;
    if(tag!="CX"||s.epoch!=epoch||version!=2||s.seq<=0||s.seq>10000000||s.phase<CHRISTMAS_WAITING||s.phase>CHRISTMAS_FINISHED||s.turn<0||s.turn>16||s.event<0||s.event>10000000||paused<0||paused>1||started<0||started>1||count<0||count>16||s.nextTurn<0||s.nextTurn>count)return false;
    if(!std::isfinite(s.clock)||s.clock<0||s.clock>36000||!std::isfinite(s.phaseLeft)||s.phaseLeft<0||s.phaseLeft>CHRISTMAS_TURN_SECONDS+.01f||!std::isfinite(s.blur)||s.blur<0||s.blur>CHRISTMAS_MAX_BLUR+.01f||!std::isfinite(s.santaFreeze)||s.santaFreeze<0||s.santaFreeze>CHRISTMAS_SNOW_FREEZE+.01f||!std::isfinite(s.snowHitPulse)||s.snowHitPulse<0||s.snowHitPulse>1||!flightBounds(s.sleighPos)||!finiteVec(s.sleighVel)||length(s.sleighVel)>28.01f||!std::isfinite(s.sleighYaw)||std::fabs(s.sleighYaw)>PI+.01f)return false;
    s.paused=paused!=0;s.started=started!=0;std::set<int> orderIds;
    for(int i=0;i<count;i++){int id=0;if(!(in>>id)||id<=0||id>1000000||!orderIds.insert(id).second)return false;s.order.push_back(id);}
    if(!(in>>count)||count<0||count>16)return false;std::set<int> ids;
    for(int i=0;i<count;i++){
        ChristmasPlayer p;int connected=0,served=0;
        if(!(in>>p.id>>p.life>>p.status>>p.score>>p.kills>>p.escapes>>p.deaths>>p.progressMask>>p.snowballs>>connected>>served>>p.respawn>>p.throwReady>>p.refillReady>>p.pos.x>>p.pos.y>>p.pos.z
            >>p.rushLeft>>p.rushCooldown>>p.guardLeft>>p.guardCooldown>>p.guardHealth>>p.guardPulse>>p.snowAwardCooldown>>p.snowAwards))return false;
        if(p.id<=0||p.id>1000000||!ids.insert(p.id).second||p.life<0||p.life>100000||p.status<CHRISTMAS_ALIVE||p.status>CHRISTMAS_ESCAPED||p.score<0||p.score>1000000||p.kills<0||p.kills>100000||p.escapes<0||p.escapes>16||p.deaths<0||p.deaths>100000||p.progressMask<0||p.progressMask>31||p.snowballs<0||p.snowballs>CHRISTMAS_SNOW_MAX||connected<0||connected>1||served<0||served>1)return false;
        if(!std::isfinite(p.respawn)||p.respawn<0||p.respawn>CHRISTMAS_RESPAWN_SECONDS+.01f||!std::isfinite(p.throwReady)||p.throwReady<0||p.throwReady>.81f||!std::isfinite(p.refillReady)||p.refillReady<0||p.refillReady>1.51f||!groundBounds(p.pos))return false;
        if(p.status!=CHRISTMAS_RESPAWNING&&p.respawn>.001f)return false;
        const auto bounded=[](float value,float maximum){return std::isfinite(value)&&value>=0&&value<=maximum+.01f;};
        if(!bounded(p.rushLeft,CHRISTMAS_RUSH_SECONDS)||!bounded(p.rushCooldown,CHRISTMAS_RUSH_COOLDOWN)||!bounded(p.guardLeft,CHRISTMAS_GUARD_SECONDS)||!bounded(p.guardCooldown,CHRISTMAS_GUARD_COOLDOWN)||!bounded(p.guardHealth,CHRISTMAS_GUARD_HEALTH)||!bounded(p.guardPulse,.35f)||!bounded(p.snowAwardCooldown,2)||p.snowAwards<0||p.snowAwards>5)return false;
        p.connected=connected!=0;p.served=served!=0;s.players.push_back(p);
    }
    for(int id:s.order)if(!s.find(id))return false;
    if(s.started&&(s.players.size()<2||s.order.size()!=s.players.size()||s.turn<1||!s.find(s.santaId)||!s.find(s.santaId)->served))return false;
    if(s.winner!=-1&&(!s.find(s.winner)||s.phase!=CHRISTMAS_FINISHED))return false;
    if(s.lastSnowHit!=-1&&!s.find(s.lastSnowHit))return false;
    if(!(in>>count)||count<0||count>CHRISTMAS_MAX_SNOWBALLS)return false;std::set<int> projectiles;
    for(int i=0;i<count;i++){
        ChristmasSnowball b;if(!(in>>b.id>>b.owner>>b.life>>b.pos.x>>b.pos.y>>b.pos.z>>b.vel.x>>b.vel.y>>b.vel.z>>b.age))return false;
        const auto* p=s.find(b.owner);if(b.id<=0||b.id>10000000||!projectiles.insert(b.id).second||!p||b.owner==s.santaId||b.life<=0||b.life>p->life||!groundBounds(b.pos)||!finiteVec(b.vel)||length(b.vel)>110||!std::isfinite(b.age)||b.age<0||b.age>3.501f)return false;
        s.balls.push_back(b);
    }
    if(in>>extra)return false;
    const bool same=out.epoch==epoch;
    if(same&&(s.seq<=out.seq||s.clock<out.clock-.01f||s.turn<out.turn||s.event<out.event||s.nextTurn<out.nextTurn))return false;
    if(same)for(const auto& p:s.players)if(const auto* previous=out.find(p.id)){if(p.score<previous->score||p.life<previous->life||p.kills<previous->kills||p.escapes<previous->escapes||p.deaths<previous->deaths||(previous->served&&!p.served))return false;}
    s.renderSleigh=same&&s.turn==out.turn?out.renderSleigh:s.sleighPos;s.receivedAge=0;out=std::move(s);return true;
}
