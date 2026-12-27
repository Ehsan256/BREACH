#include "evolution_fun.h"
#include "pvp.h"
#include "game.h"
#include "ui/ui_icons.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
const Vec3 GOLD(1.f,.78f,.22f),BLUE(.35f,.82f,1.f),PINK(1.f,.47f,.76f),GREEN(.50f,.93f,.55f),RED(1.f,.42f,.36f),VIOLET(.72f,.55f,1.f);
bool finite(float n,float limit=200000.f){return std::isfinite(n)&&std::fabs(n)<=limit;}
bool place(const Vec3& p){return finite(p.x,20000)&&finite(p.y,2000)&&finite(p.z,20000);}
bool living(const PvpPlayer& p){return p.present&&p.connected&&p.alive&&p.health>0&&p.life>0;}
}

const EvoFxDef& evoFxDef(int fx) {
    static const EvoFxDef def[EFX_COUNT]={
        {"ESPRESSO","25% FASTER",ICON_EVO_CUP,GREEN},{"TRIPLE JUMP","JUMP AGAIN IN THE AIR, TWICE",ICON_EVO_SPRING,BLUE},
        {"ENDLESS AMMO","HOLD THE TRIGGER",ICON_AMMO,GOLD},{"BIG HEAD","HARD TO MISS",ICON_EVO_BIGHEAD,RED},
        {"POCKET SIZE","SMALL TARGET",ICON_EVO_TINY,GREEN},{"ICE SHOES","NO BRAKES",ICON_EVO_SNOW,RED},
        {"MOON BOOTS","FLOATY JUMPS",ICON_EVO_MOON,VIOLET},{"JETPACK","HOLD JUMP TO FLY",ICON_EVO_JETPACK,GOLD},
        {"HICCUPS","HIC!",ICON_EVO_HIC,RED},{"BUBBLE","TAKES THE NEXT HITS",ICON_EVO_BUBBLE,BLUE},
        {"SPY SATELLITE","EVERYBODY IS ON YOUR RADAR",ICON_UAV,BLUE},{"LEADER TRACKER","THE LEADER IS MARKED FOR YOU",ICON_PERK_TRACKER,GOLD},
        {"FAMOUS","EVERYBODY SEES YOU",ICON_EVO_EYE,RED},{"TURBO","RUN AND RELOAD FASTER",ICON_PERK_SPRINT,GREEN},
        {"TWO FOR ONE","NEXT KILL IS WORTH TWO GUNS",ICON_MEDAL_MULTIKILL,GOLD},{"DISCO","DANCE LIKE EVERYBODY IS WATCHING",ICON_EVO_DISCO,PINK}};
    return def[fx<0||fx>=EFX_COUNT?0:fx];
}
const EvoItem& evoItem(int id) {
    static const EvoItem items[EVI_COUNT]={
        {"EXPRESS ELEVATOR","One gun up. No stairs.",ICON_ARROW,EVK_GIFT,6,-1,0},
        {"KNIGHT SCHOOL","60 armor, slightly rusty.",ICON_ARMOR,EVK_GIFT,8,-1,0},
        {"TRIPLE ESPRESSO","Your feet are awake now.",ICON_EVO_CUP,EVK_GIFT,9,EFX_SPEED,10},
        {"SPRING SOCKS","Three jumps for the price of one.",ICON_EVO_SPRING,EVK_GIFT,8,EFX_JUMPS,15},
        {"BOTTOMLESS POCKETS","Endless ammo. Aiming is optional.",ICON_AMMO,EVK_GIFT,8,EFX_AMMO,10},
        {"BUBBLE WRAP","Full health and a bubble.",ICON_EVO_BUBBLE,EVK_GIFT,8,EFX_BUBBLE,12},
        {"SPY SATELLITE","You see everybody. Wave.",ICON_UAV,EVK_GIFT,7,EFX_SPY,10},
        {"PLACE SWAP","Somebody else is standing there now.",ICON_EVO_SWAP,EVK_JOKE,6,-1,0},
        {"BIG HEAD","Great for thinking. Bad for hiding.",ICON_EVO_BIGHEAD,EVK_TRAP,6,EFX_BIGHEAD,15},
        {"POCKET SIZE","Washed too hot.",ICON_EVO_TINY,EVK_GIFT,7,EFX_TINY,15},
        {"ICE SHOES","Brakes sold separately.",ICON_EVO_SNOW,EVK_TRAP,6,EFX_ICE,10},
        {"MOON BOOTS","Gravity takes a coffee break.",ICON_EVO_MOON,EVK_JOKE,7,EFX_MOON,12},
        {"HICCUPS","Try a glass of water.",ICON_EVO_HIC,EVK_TRAP,6,EFX_HICCUP,10},
        {"RUBBER CHICKEN","It hunts the leader. It is angry.",ICON_EVO_CHICKEN,EVK_GIFT,8,-1,12},
        {"CONFETTI BOMB","Party of one.",ICON_EVO_PARTY,EVK_JOKE,5,-1,0},
        {"AN EMPTY BOX","It is the thought that counts.",ICON_EVO_GIFT,EVK_JOKE,4,-1,0},
        {"BIG HEAD DAY","Everybody gets a big head.",ICON_EVO_BIGHEAD,EVK_PARTY,6,EFX_BIGHEAD,10},
        {"GUN SHUFFLE","Everybody borrows a random gun.",ICON_EVO_DICE,EVK_PARTY,5,-1,10},
        {"DISCO TIME","Dance floor is open.",ICON_EVO_DISCO,EVK_PARTY,5,EFX_DISCO,10},
        {"MOON PARTY","Low gravity for all.",ICON_EVO_MOON,EVK_PARTY,5,EFX_MOON,8},
        {"SLIPPERY FLOOR","Somebody polished the map.",ICON_EVO_SNOW,EVK_PARTY,5,EFX_ICE,8},
        {"POCKET EDITION","Everybody shrinks.",ICON_EVO_TINY,EVK_PARTY,5,EFX_TINY,10},
        {"FAMOUS","Everybody can see you. Smile.",ICON_EVO_EYE,EVK_TRAP,5,EFX_FAMOUS,12},
        {"TAX REFUND","It went to everybody else.",ICON_HEALTH,EVK_TRAP,4,-1,0},
        {"TURBO SHOES","Faster feet, faster hands.",ICON_PERK_SPRINT,EVK_GIFT,7,EFX_TURBO,12},
        {"TREASURE MAP","X marks the leader.",ICON_PERK_TRACKER,EVK_GIFT,6,EFX_TRACK,15},
        {"BUY ONE GET ONE","Your next kill is worth two guns.",ICON_MEDAL_MULTIKILL,EVK_GIFT,5,EFX_SKIP,15},
        {"SPRING PARTY","Triple jumps all round.",ICON_EVO_SPRING,EVK_PARTY,4,EFX_JUMPS,10},
        {"AMMO RAIN","Nobody reloads. Everybody regrets it.",ICON_AMMO,EVK_PARTY,4,EFX_AMMO,8},
        {"COFFEE BREAK","Espresso for the whole lobby.",ICON_EVO_CUP,EVK_PARTY,4,EFX_SPEED,8},
        {"HICCUP EPIDEMIC","It is catching.",ICON_EVO_HIC,EVK_PARTY,4,EFX_HICCUP,8}};
    return items[id<0||id>=EVI_COUNT?EVI_EMPTY:id];
}
Vec3 evoItemColor(int kind) { return kind==EVK_GIFT?GREEN:kind==EVK_TRAP?RED:kind==EVK_PARTY?PINK:GOLD; }
const EvoBoost& evoBoost(int id) {
    static const EvoBoost boosts[EVU_COUNT]={
        {"JETPACK","Hold jump. Go get them from above.",ICON_EVO_JETPACK,EFX_JETPACK,8},
        {"RUBBER CHICKEN","It will talk to the leader for you.",ICON_EVO_CHICKEN,-1,12},
        {"TWO FOR ONE","Your next kill is worth two guns.",ICON_MEDAL_MULTIKILL,EFX_SKIP,45},
        {"TURBO","Faster feet, faster hands.",ICON_PERK_SPRINT,EFX_TURBO,12},
        {"BUBBLE","It takes the next few hits.",ICON_EVO_BUBBLE,EFX_BUBBLE,14},
        {"LEADER TRACKER","You know where the leader hides.",ICON_PERK_TRACKER,EFX_TRACK,12}};
    return boosts[id<0||id>=EVU_COUNT?0:id];
}

Vec3 EvoBox::place(float t)const {
    if(phase==EVB_FALLING){const float u=clampf((t-at)/EVB_FALL,0,1);return pos+Vec3(0,32.f*(1-u),0);}
    const float u=(t-hopAt)/EVB_HOP;
    if(hops>0&&u<1){const float k=clampf(u,0,1);return lerp(from,pos,k)+Vec3(0,1.1f*std::sin(k*PI),0);}
    return pos;
}
EvoFunPlayer* EvoFunState::find(int id){for(auto& p:players)if(p.id==id)return &p;return nullptr;}
const EvoFunPlayer* EvoFunState::find(int id)const{for(const auto& p:players)if(p.id==id)return &p;return nullptr;}
EvoFunPlayer& EvoFunState::get(int id){if(auto* p=find(id))return *p;EvoFunPlayer p;p.id=id;players.push_back(p);return players.back();}
unsigned EvoFunState::roll(unsigned n){
    rng+=0x9e3779b9u;unsigned z=rng;z=(z^(z>>16))*0x21f0aaadu;z=(z^(z>>15))*0x735a2d97u;z^=z>>15;return n?z%n:0;
}
void evoFunBegin(EvoFunState& s,int epoch,unsigned seed,int rules,float now) {
    s=EvoFunState();s.epoch=epoch;s.rules=rules;s.rng=seed*2654435761u+17u;s.dirty=true;
    s.nextBox=now+35.f+(float)s.roll(100)*.1f;
}
static bool runs(const PvpMatch& m,int id) {
    const auto* p=m.find(id);return p&&living(*p)&&m.active&&!m.over&&m.mode==PVP_EVOLUTION;
}
float evoFxLeft(const EvoFunState& s,const PvpMatch& m,int id,int fx) {
    if(fx<0||fx>=EFX_COUNT||s.epoch!=m.epoch||!runs(m,id))return 0;
    float until=s.until[fx];
    if(const auto* p=s.find(id))if(p->life==m.find(id)->life)until=std::max(until,p->until[fx]);
    return std::max(0.f,until-m.t);
}
bool evoFx(const EvoFunState& s,const PvpMatch& m,int id,int fx){return evoFxLeft(s,m,id,fx)>0;}
void evoFxGive(EvoFunState& s,const PvpMatch& m,int id,int fx,float seconds) {
    const auto* q=m.find(id);if(!q||fx<0||fx>=EFX_COUNT)return;
    auto& p=s.get(id);
    if(p.life!=q->life){p.life=q->life;p.bubble=0;for(float& u:p.until)u=0;}
    p.until[fx]=m.t+seconds;if(fx==EFX_BUBBLE)p.bubble=EVO_BUBBLE_ABSORB;
    ++p.rev;p.dirty=true;
}

int evoBoxPick(EvoFunState& s,const PvpMatch& m,int opener) {
    const auto* p=m.find(opener);const int last=m.evolutionStageCount()-1,stage=p?p->evolutionStage:0;
    int others=0;for(const auto& q:m.pl)if(q.id!=opener&&living(q))++others;
    auto allowed=[&](int i){
        if(std::find(s.recent.begin(),s.recent.end(),i)!=s.recent.end())return false;
        if(i==EVI_GUN_SKIP)return stage<last-1;                              // the katana is always earned with a kill
        if(i==EVI_ENDLESS_AMMO)return stage<last;
        if(i==EVI_CHICKEN)return evoChickenTarget(m,opener)!=0;
        if(i==EVI_BOGO)return stage<last-2;
        if(i==EVI_TRACKER)return others>0;
        if(i==EVI_SWAP||i==EVI_TAX||i==EVI_FAMOUS||i==EVI_SPY)return others>0;
        return true;
    };
    int total=0;for(int i=0;i<EVI_COUNT;i++)if(allowed(i))total+=evoItem(i).weight;
    int pick=EVI_EMPTY,left=(int)s.roll((unsigned)std::max(1,total));
    for(int i=0;i<EVI_COUNT;i++)if(allowed(i)&&(left-=evoItem(i).weight)<0){pick=i;break;}
    s.recent.push_back(pick);if(s.recent.size()>3)s.recent.erase(s.recent.begin());
    return pick;
}
int evoBoxTick(EvoFunState& s,const PvpMatch& m,const EvoHop& hop) {
    auto& b=s.box;
    auto phase=[&](int to){b.phase=to;b.at=m.t;++s.rev;s.dirty=true;};
    if(b.phase==EVB_NONE) {
        if(!(s.rules&EVO_RULE_BOX)||m.t<s.nextBox||s.spots.empty())return -1;
        int spot=(int)s.roll((unsigned)s.spots.size());
        if(spot==s.lastSpot)spot=(spot+1)%(int)s.spots.size();
        s.lastSpot=spot;const int serial=b.serial+1;b=EvoBox();b.serial=serial;b.pos=b.from=s.spots[spot];
        b.shy=s.roll(4)==0;phase(EVB_FALLING);return -1;
    }
    const float age=m.t-b.at;
    if(b.phase==EVB_FALLING){if(age>=EVB_FALL)phase(EVB_LANDED);return -1;}
    if(b.phase==EVB_LANDED) {
        const PvpPlayer* nearest=nullptr;float best=1e9f;
        for(const auto& p:m.pl)if(living(p)&&std::fabs(p.pos.y-b.pos.y)<1.7f) {
            const float dx=p.pos.x-b.pos.x,dz=p.pos.z-b.pos.z,d=std::sqrt(dx*dx+dz*dz);
            if(d<best){best=d;nearest=&p;}
        }
        const bool still=m.t-b.hopAt>=EVB_HOP;
        if(nearest&&still&&best<=EVB_REACH) {
            b.opener=nearest->id;b.openerLife=nearest->life;b.item=evoBoxPick(s,m,nearest->id);phase(EVB_ROLL);return -1;
        }
        Vec3 to;
        if(nearest&&b.shy&&b.hops<3&&best<4.5f&&m.t-b.hopAt>1.8f&&hop&&hop(b.pos,nearest->pos,to)) {
            b.from=b.pos;b.pos=to;b.hopAt=m.t;++b.hops;++s.rev;s.dirty=true;return -1;
        }
        if(age>=EVB_LIFE){s.nextBox=m.t+25.f+(float)s.roll(100)*.1f;phase(EVB_NONE);}
        return -1;
    }
    if(b.phase==EVB_ROLL&&age>=EVB_ROLL_TIME) {
        const auto* p=m.find(b.opener);
        if(!p||!living(*p)||p->life!=b.openerLife)b.openerLife=0;       // gone before the roulette stopped: nothing personal is handed out
        s.nextBox=m.t+34.f+(float)s.roll(120)*.1f;phase(EVB_RESULT);
        return b.item;
    }
    if(b.phase==EVB_RESULT&&age>=EVB_SHOW)phase(EVB_NONE);
    return -1;
}
static int evoFront(const PvpMatch& m,int except) {
    const PvpPlayer* best=nullptr;
    for(const auto& p:m.pl)if(p.id!=except&&living(p)&&(!best||p.evolutionStage>best->evolutionStage))best=&p;
    return best?best->id:0;
}
// The match leader, alive or not. 0 when the owner is out in front: the chicken never chases second place.
int evoChickenTarget(const PvpMatch& m,int owner) {
    const auto* own=m.find(owner);const PvpPlayer* best=nullptr;
    for(const auto& p:m.pl)if(p.id!=owner&&p.present&&p.connected&&(!best||p.evolutionStage>best->evolutionStage||(p.evolutionStage==best->evolutionStage&&living(p)&&!living(*best))))best=&p;
    return best&&own&&best->evolutionStage>=own->evolutionStage?best->id:0;
}
static bool evoChickenStart(EvoFunState& s,const PvpMatch& m,int owner,float seconds) {
    const int target=evoChickenTarget(m,owner);const auto* from=m.find(owner);if(!target||!from)return false;
    auto& c=s.chicken;++c.serial;c.owner=owner;c.target=target;c.at=m.t;c.until=m.t+seconds;
    c.pos=from->pos;s.route.clear();s.routeAt=-10;s.peckAt=m.t+1.f;s.chickenSent=-10;return true;
}
EvoGive evoItemGive(EvoFunState& s,PvpMatch& m,int item,int opener) {
    EvoGive out;const auto& def=evoItem(item);auto* p=m.find(opener);
    if(def.kind==EVK_PARTY) {                                                  // happens even when the opener is gone
        if(item==EVI_SHUFFLE) {
            ++s.shuffle;s.shuffleFrom=m.t;s.shuffleUntil=m.t+def.seconds;out.ladder=true;
        } else s.until[def.fx]=m.t+def.seconds;
        ++s.rev;s.dirty=true;return out;
    }
    if(!p||!living(*p)||s.box.openerLife!=p->life)return out;
    if(def.fx>=0)evoFxGive(s,m,opener,def.fx,def.seconds);
    if(item==EVI_BOGO)p->evolution.skipReady=true;
    if(item==EVI_GUN_SKIP) {
        if(p->evolutionStage<m.evolutionStageCount()-2)out.ladder=m.evolutionSetStage(*p,p->evolutionStage+1);
    } else if(item==EVI_ARMOR){p->armor+=EVO_ARMOR_GIFT;out.vitals.push_back(opener);}
    else if(item==EVI_BUBBLE){p->health=100;out.vitals.push_back(opener);}
    else if(item==EVI_CHICKEN)out.chicken=evoChickenStart(s,m,opener,def.seconds);
    else if(item==EVI_SWAP)out.swapA=opener;
    else if(item==EVI_TAX){for(auto& q:m.pl)if(q.id!=opener&&living(q)&&q.health<100){q.health=100;out.vitals.push_back(q.id);}}
    return out;
}

bool evoUnderdog(const PvpMatch& m,int id,int& gap) {
    gap=0;const auto* p=m.find(id);if(!p||!p->connected)return false;
    int present=0,below=0,lead=0;
    for(const auto& q:m.pl)if(q.present&&q.connected){++present;below+=q.evolutionStage<p->evolutionStage;if(q.id!=id)lead=std::max(lead,q.evolutionStage);}
    gap=lead-p->evolutionStage;
    return present>=2&&gap>=EVU_GAP&&below<std::max(1,present/3);
}
std::vector<int> evoBoostTick(EvoFunState& s,PvpMatch& m) {
    std::vector<int> given;if(!(s.rules&EVO_RULE_BOOST)||m.over)return given;
    for(auto& p:m.pl)if(p.present) {
        int gap=0;const bool under=evoUnderdog(m,p.id,gap);
        auto& f=s.get(p.id);
        // Starts after three steady seconds five guns behind, ends only when the gap has really closed.
        if(!f.behind){if(!under)f.behindSince=-1;else if(f.behindSince<0)f.behindSince=m.t;else if(m.t-f.behindSince>=EVU_WAIT)f.behind=true;}
        else if(gap<=EVU_CLOSE){f.behind=false;f.behindSince=-1;}
        if(!f.behind||!living(p)||m.t<f.nextBoost||m.t-p.evolution.spawnAt<1.f)continue;
        const int last=m.evolutionStageCount()-1;
        int pick=(int)s.roll(EVU_COUNT);
        for(int n=0;n<EVU_COUNT;n++,pick=(pick+1)%EVU_COUNT) {
            if(pick==s.lastBoost||(pick==EVU_SKIP&&p.evolutionStage>=last-2)||(pick==EVU_CHICKEN&&!evoChickenTarget(m,p.id))||(pick==EVU_TRACK&&!evoFront(m,p.id)))continue;
            break;
        }
        const auto& def=evoBoost(pick);const int id=p.id;
        if(def.fx>=0)evoFxGive(s,m,id,def.fx,def.seconds);
        if(pick==EVU_SKIP)p.evolution.skipReady=true;
        if(pick==EVU_CHICKEN)evoChickenStart(s,m,id,def.seconds);
        auto& own=s.get(id);own.life=p.life;own.boost=pick;++own.boostSerial;own.boostAt=m.t;own.nextBoost=m.t+EVU_EVERY;++own.rev;own.dirty=true;
        s.lastBoost=pick;given.push_back(id);
    }
    return given;
}
void evoFunPlayersTick(EvoFunState& s,PvpMatch& m) {
    for(auto it=s.players.begin();it!=s.players.end();) {
        auto* p=m.find(it->id);
        if(!p){it=s.players.erase(it);continue;}
        auto& f=*it++;
        const bool over=!living(*p)||f.life!=p->life||m.over;
        for(int fx=0;fx<EFX_COUNT;fx++)if(f.until[fx]>0&&(over||f.until[fx]<=m.t||(fx==EFX_BUBBLE&&f.bubble<=0)||(fx==EFX_SKIP&&!p->evolution.skipReady))) {
            f.until[fx]=0;if(fx==EFX_SKIP)p->evolution.skipReady=false;if(fx==EFX_BUBBLE)f.bubble=0;++f.rev;f.dirty=true;
        }
    }
    auto& c=s.chicken;
    if(c.until>m.t){const int leader=evoChickenTarget(m,c.owner);if(!leader||m.over){c.until=m.t;c.at=m.t;s.chickenSent=-10;}else if(leader!=c.target){c.target=leader;s.routeAt=-10;s.chickenSent=-10;}}
}
float evoBubbleAbsorb(EvoFunState& s,const PvpMatch& m,int victim,float damage) {
    auto* p=s.find(victim);if(!p||p->bubble<=0||!evoFx(s,m,victim,EFX_BUBBLE))return damage;
    const float taken=std::min(p->bubble,damage);p->bubble-=taken;++p->rev;p->dirty=true;return damage-taken;
}

EvoKillFact evoFunFact(EvoFunState& s,const PvpMatch& m,const PvpKillResult& kr,int event,int killer,int victim,int weapon,bool head,float metres,bool reloading) {
    EvoKillFact f;f.event=event;f.killer=std::max(0,killer);f.victim=victim;f.weapon=weapon;f.at=m.t;f.metres=clampInt((int)std::lround(metres),0,999);
    auto& dead=s.track[victim];dead.streak=dead.multi=0;
    if(!kr.credited||killer==victim||killer<=0){f.flags=EVF_SELF;f.killer=victim;dead.lastKiller=0;return f;}
    auto& k=s.track[killer];
    const auto* kp=m.find(killer);if(kp&&k.life!=kp->life){k.life=kp->life;k.streak=k.multi=0;}
    k.multi=m.t-k.lastAt<4.5f?k.multi+1:1;k.lastAt=m.t;f.multi=std::min(99,k.multi);f.streak=std::min(999,++k.streak);
    f.pair=std::min(999,++s.pairs[{killer,victim}]);
    const bool gun=weapon>=0&&weapon!=W_KATANA;
    f.flags=(head?EVF_HEAD:0)|(kr.slap?EVF_SLAP:0)|(kr.gunLost?EVF_LOST:0)|(kr.holder?EVF_HOLDER:0)|(kr.bounty?EVF_BOUNTY:0)|(kr.skipped?EVF_SKIPPED:0)|
        (gun&&f.metres>=40?EVF_LONG:0)|(gun&&metres<=2.5f?EVF_POINT:0)|(reloading?EVF_RELOADING:0)|(f.pair>=3?EVF_REPEAT:0)|(!s.first?EVF_FIRST:0)|(m.over&&m.winnerPlayer==killer?EVF_WIN:0);
    s.first=true;
    if(k.lastKiller==victim&&s.pairs[{victim,killer}]>0){f.flags|=EVF_REVENGE;s.pairs[{victim,killer}]=0;k.lastKiller=0;}
    dead.lastKiller=killer;
    return f;
}

std::string evoFunEncodeWorld(const EvoFunState& s) {
    std::ostringstream o;o<<std::fixed<<std::setprecision(2);const auto& b=s.box;
    o<<"EF S "<<s.epoch<<' '<<s.rev<<' '<<s.rules<<' '<<s.shuffle<<' '<<s.shuffleFrom<<' '<<s.shuffleUntil
     <<' '<<b.serial<<' '<<b.phase<<' '<<b.opener<<' '<<b.openerLife<<' '<<b.item<<' '<<b.hops<<' '<<(b.shy?1:0)<<' '<<b.at<<' '<<b.hopAt
     <<' '<<b.pos.x<<' '<<b.pos.y<<' '<<b.pos.z<<' '<<b.from.x<<' '<<b.from.y<<' '<<b.from.z;
    for(float u:s.until)o<<' '<<u;
    return o.str();
}
std::string evoFunEncodePlayer(const EvoFunState& s,const EvoFunPlayer& p) {
    std::ostringstream o;o<<std::fixed<<std::setprecision(2);
    o<<"EF P "<<s.epoch<<' '<<p.id<<' '<<p.life<<' '<<p.rev<<' '<<p.bubble<<' '<<p.boost<<' '<<p.boostSerial<<' '<<p.boostAt
     <<' '<<p.warp<<' '<<p.warpAt.x<<' '<<p.warpAt.y<<' '<<p.warpAt.z<<' '<<p.warpYaw<<' '<<p.warpTime;
    int mask=0;for(int i=0;i<EFX_COUNT;i++)if(p.until[i]>0)mask|=1<<i;
    o<<' '<<mask;for(int i=0;i<EFX_COUNT;i++)if(p.until[i]>0)o<<' '<<p.until[i];
    return o.str();
}
std::string evoFunEncodeChicken(const EvoFunState& s) {
    const auto& c=s.chicken;std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"EF C "<<s.epoch<<' '<<c.serial<<' '<<c.target<<' '<<c.owner
        <<' '<<c.until<<' '<<c.at<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.yaw;return o.str();
}
std::string evoFunEncodeKill(int epoch,const EvoKillFact& f) {
    std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"EF K "<<epoch<<' '<<f.event<<' '<<f.killer<<' '<<f.victim<<' '<<f.weapon<<' '<<f.flags
        <<' '<<f.metres<<' '<<f.streak<<' '<<f.multi<<' '<<f.pair<<' '<<f.at;return o.str();
}
bool evoFunDecode(EvoFunState& s,const std::string& line,EvoKillFact* kill) {
    if(line.size()>600||line.rfind("EF ",0)!=0)return false;
    std::istringstream in(line.substr(3));char kind=0;int epoch=0;std::string extra;
    if(!(in>>kind>>epoch)||epoch<=0||epoch!=s.epoch)return false;
    auto id=[](int n){return n>=0&&n<=1000000;};
    auto time=[](float t){return finite(t)&&t>=0;};
    if(kind=='S') {
        EvoFunState d;auto& b=d.box;int shy=0;
        if(!(in>>d.rev>>d.rules>>d.shuffle>>d.shuffleFrom>>d.shuffleUntil>>b.serial>>b.phase>>b.opener>>b.openerLife>>b.item>>b.hops>>shy>>b.at>>b.hopAt
            >>b.pos.x>>b.pos.y>>b.pos.z>>b.from.x>>b.from.y>>b.from.z))return false;
        for(float& u:d.until)if(!(in>>u)||!time(u))return false;
        if(in>>extra||d.rev<0||d.rules<0||d.rules>EVO_RULE_ALL||d.shuffle<0||!time(d.shuffleFrom)||!time(d.shuffleUntil)||d.shuffleUntil<d.shuffleFrom||
           b.serial<0||b.phase<EVB_NONE||b.phase>EVB_RESULT||!id(b.opener)||b.openerLife<0||b.item<-1||b.item>=EVI_COUNT||b.hops<0||b.hops>9||(shy!=0&&shy!=1)||
           !time(b.at)||!finite(b.hopAt)||!place(b.pos)||!place(b.from)||((b.phase>=EVB_ROLL)&&(b.item<0||b.opener<=0)))return false;
        if(d.rev<s.rev)return false;
        b.shy=shy!=0;s.rev=d.rev;s.rules=d.rules;s.shuffle=d.shuffle;s.shuffleFrom=d.shuffleFrom;s.shuffleUntil=d.shuffleUntil;s.box=b;
        std::copy(std::begin(d.until),std::end(d.until),std::begin(s.until));return true;
    }
    if(kind=='P') {
        EvoFunPlayer d;int mask=0;
        if(!(in>>d.id>>d.life>>d.rev>>d.bubble>>d.boost>>d.boostSerial>>d.boostAt>>d.warp>>d.warpAt.x>>d.warpAt.y>>d.warpAt.z>>d.warpYaw>>d.warpTime>>mask)||
           d.id<=0||!id(d.id)||d.life<0||d.rev<0||!finite(d.bubble,EVO_BUBBLE_ABSORB)||d.bubble<0||d.boost<-1||d.boost>=EVU_COUNT||d.boostSerial<0||!time(d.boostAt)||
           d.warp<0||!place(d.warpAt)||!finite(d.warpYaw,1000)||!time(d.warpTime)||mask<0||mask>=(1<<EFX_COUNT))return false;
        for(int i=0;i<EFX_COUNT;i++)if(mask&(1<<i))if(!(in>>d.until[i])||!time(d.until[i]))return false;
        if(in>>extra)return false;
        const auto* old=s.find(d.id);
        if(old&&d.rev<old->rev)return false;
        if(!old&&s.players.size()>=PVP_MAX_PLAYERS)return false;
        s.get(d.id)=d;return true;
    }
    if(kind=='C') {
        EvoChicken c;if(!(in>>c.serial>>c.target>>c.owner>>c.until>>c.at>>c.pos.x>>c.pos.y>>c.pos.z>>c.yaw)||in>>extra||c.serial<=0||!id(c.target)||!id(c.owner)||
           !time(c.until)||!time(c.at)||!place(c.pos)||!finite(c.yaw,1000))return false;
        if(c.serial<s.chicken.serial||(c.serial==s.chicken.serial&&c.at<s.chicken.at))return false;
        s.chicken=c;return true;
    }
    if(kind=='K') {
        EvoKillFact f;if(!(in>>f.event>>f.killer>>f.victim>>f.weapon>>f.flags>>f.metres>>f.streak>>f.multi>>f.pair>>f.at)||in>>extra||f.event<=0||f.killer<=0||!id(f.killer)||
           f.victim<=0||!id(f.victim)||f.weapon<-100||f.weapon>=WEAPON_COUNT||f.flags<0||f.flags>EVF_ALL||f.metres<0||f.metres>999||f.streak<0||f.streak>999||
           f.multi<0||f.multi>99||f.pair<0||f.pair>999||!time(f.at))return false;
        if(kill)*kill=f;return true;
    }
    return false;
}
