#include "game.h"
#include "rocket_riot_events.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
unsigned mix(unsigned x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
int eventFor(unsigned seed,int serial){
    std::array<int,10> bag{{1,2,3,4,5,6,7,8,9,10}};
    unsigned rng=mix(seed+unsigned((serial-1)/10)*0x9e3779b9u);
    for(int i=9;i>0;--i){rng=mix(rng+unsigned(i));std::swap(bag[i],bag[rng%unsigned(i+1)]);}
    return bag[(serial-1)%10];
}
bool number(float v){return std::isfinite(v)&&v>=0&&v<=36000;}
}
int RiotEventState::phase()const {
    if(!enabled||waiting||kind==RIOT_EVENT_NONE)return 0;
    return clock>=warningAt&&clock<beginsAt?1:clock>=beginsAt&&clock<endsAt?2:0;
}
const char* rocketRiotEventName(int kind){
    static const char* names[]={"NEXT EVENT","BLACKOUT","LOW GRAVITY","SPEED DEMON","EARTHQUAKE","REVERSE CONTROLS","BOUNCY WORLD","DOUBLE EXPLOSIONS","ROCKET RAIN","SLOW MOTION","INSTANT RELOAD"};
    return names[clampInt(kind,0,RIOT_EVENT_COUNT-1)];
}
const char* rocketRiotEventHint(int kind){
    static const char* hints[]={"MOST KILLS WINS / WATCH THE EVENT COUNTDOWN","LIGHTS OUT / EXPLOSIONS LIGHT THE ARENA","HIGH JUMPS / SLOW FALLS","DOUBLE MOVEMENT SPEED","UNSTEADY GROUND / KEEP MOVING","WASD MOVEMENT IS REVERSED","LAND / BOUNCE / REPEAT","18 METRE BLASTS / FIND SOLID COVER","WATCH THE WARNING CIRCLES / ROCKETS INCOMING","HALF MOVEMENT SPEED","ROCKETS CHAMBER INSTANTLY"};
    return hints[clampInt(kind,0,RIOT_EVENT_COUNT-1)];
}
void rocketRiotEventsBegin(RiotEventState& s,int epoch,unsigned seed){s=RiotEventState();s.epoch=epoch;s.seed=seed?seed:1;s.enabled=epoch>0;}
bool rocketRiotEventsTick(RiotEventState& s,float dt,bool waiting){
    if(!s.enabled||!std::isfinite(dt)||dt<0)return false;
    const int oldPhase=s.phase();const bool oldWaiting=s.waiting;s.waiting=waiting;
    if(!waiting)s.clock=std::min(36000.f,s.clock+dt);
    bool changed=oldWaiting!=waiting;
    while(s.clock>=s.nextAt&&s.serial<100000){
        const float at=s.nextAt;++s.serial;s.kind=eventFor(s.seed,s.serial);
        s.warningAt=at;s.beginsAt=at+RIOT_EVENT_WARNING;s.endsAt=s.beginsAt+RIOT_EVENT_DURATION;
        s.nextAt=s.endsAt+RIOT_EVENT_BREAK;s.rain.clear();s.nextRainAt=s.beginsAt+.25f;changed=true;
    }
    return changed||oldPhase!=s.phase();
}
std::string rocketRiotEventsEncode(const RiotEventState& s){
    std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"REVT "<<s.epoch<<" 1 "<<s.seed<<' '<<s.serial<<' '<<s.kind<<' '<<int(s.waiting)<<' '
        <<s.clock<<' '<<s.warningAt<<' '<<s.beginsAt<<' '<<s.endsAt<<' '<<s.nextAt<<' '<<s.rain.size();
    for(const auto& r:s.rain)out<<' '<<r.id<<' '<<r.target.x<<' '<<r.target.y<<' '<<r.target.z<<' '<<r.launchAt<<' '<<int(r.launched);
    return out.str();
}
bool rocketRiotEventsDecode(const std::string& line,int epoch,RiotEventState& s){
    if(line.size()>900||epoch<=0)return false;
    RiotEventState d;std::string tag,extra;int version=0,waiting=0,count=0;
    std::istringstream in(line);
    if(!(in>>tag>>d.epoch>>version>>d.seed>>d.serial>>d.kind>>waiting>>d.clock>>d.warningAt>>d.beginsAt>>d.endsAt>>d.nextAt>>count)||tag!="REVT"||d.epoch!=epoch||version!=1||waiting<0||waiting>1||d.serial<0||d.serial>100000||d.kind<0||d.kind>=RIOT_EVENT_COUNT||count<0||count>4)return false;
    for(float v:{d.clock,d.warningAt,d.beginsAt,d.endsAt,d.nextAt})if(!number(v))return false;
    if((d.serial==0)!=(d.kind==0))return false;
    if(d.serial&&(std::fabs(d.beginsAt-d.warningAt-RIOT_EVENT_WARNING)>.01f||std::fabs(d.endsAt-d.beginsAt-RIOT_EVENT_DURATION)>.01f||std::fabs(d.nextAt-d.endsAt-RIOT_EVENT_BREAK)>.01f))return false;
    if(!d.serial&&(d.warningAt!=0||d.beginsAt!=0||d.endsAt!=0||std::fabs(d.nextAt-12.f)>.01f))return false;
    if(count&&d.kind!=RIOT_EVENT_ROCKET_RAIN)return false;
    for(int i=0;i<count;++i){RiotRainStrike r;int launched=0;
        if(!(in>>r.id>>r.target.x>>r.target.y>>r.target.z>>r.launchAt>>launched)||r.id<1||r.id>100000||!std::isfinite(r.target.x+r.target.y+r.target.z)||length2(r.target)>100000000||!number(r.launchAt)||r.launchAt<d.beginsAt||r.launchAt>d.endsAt+1.35f||launched<0||launched>1)return false;
        for(const auto& old:d.rain)if(old.id==r.id)return false;
        r.launched=launched!=0;d.rain.push_back(r);
    }
    if(in>>extra)return false;
    const float received=d.clock;
    if(s.epoch==epoch&&s.receivedClock>=0){
        if(d.serial<s.serial||d.clock<s.receivedClock-.001f||d.seed!=s.seed)return false;
        if(d.serial==s.serial&&(d.kind!=s.kind||std::fabs(d.beginsAt-s.beginsAt)>.01f||std::fabs(d.endsAt-s.endsAt)>.01f))return false;
        // A strike's warning commits its target and launch time. Reordered
        // heartbeats can share a rounded clock but cannot move that warning or
        // make an already launched rocket appear pending again.
        if(d.serial==s.serial)for(const auto& incoming:d.rain)for(const auto& prior:s.rain)if(incoming.id==prior.id)
            if(length2(incoming.target-prior.target)>.000004f||std::fabs(incoming.launchAt-prior.launchAt)>.002f||(prior.launched&&!incoming.launched))return false;
        // Do not resurrect an expired event with an older heartbeat. A paused
        // match can correct a client's small prediction overshoot explicitly.
        if(!waiting)d.clock=std::max(d.clock,s.clock);
    }
    d.enabled=true;d.waiting=waiting!=0;d.receivedClock=received;d.syncAge=0;s=std::move(d);return true;
}

bool Game::rocketRiotEventActive(int kind) const {
    return rocketArenaOn()&&!pvpm.over&&riotEvents.epoch==pvpm.epoch&&riotEvents.kind==kind&&riotEvents.phase()==2&&(!net.active()||net.isHost()||riotEvents.syncAge<=2.5f);
}
float Game::rocketRiotBlackoutBlend()const {
    if(!rocketRiotEventActive(RIOT_EVENT_BLACKOUT))return 0;
    return smoothstepf(riotEvents.beginsAt,riotEvents.beginsAt+.65f,riotEvents.clock)*(1-smoothstepf(riotEvents.endsAt-.8f,riotEvents.endsAt,riotEvents.clock));
}
float Game::rocketRiotBlastRadius()const {return (knockoutOn()?KNOCKOUT_RPG_RADIUS:RIOT_BLAST_RADIUS)*(rocketRiotEventActive(RIOT_EVENT_DOUBLE_EXPLOSIONS)?2.f:1.f);}
float Game::rocketRiotReloadTime()const {return rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)?0.f:RIOT_RELOAD_TIME;}
float Game::rocketRiotFireInterval()const {return rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)?RIOT_INSTANT_FIRE_INTERVAL:RIOT_RELOAD_TIME;}
bool Game::rocketRiotEventsRead(const std::string& line){
    if(line.rfind("REVT ",0)!=0)return false;
    if(net.isHost()||!rocketArenaOn()||pvpm.over)return true;
    rocketRiotEventsDecode(line,pvpm.epoch,riotEvents);return true;
}
void Game::rocketRiotEventsUpdate(float dt){
    if(!rocketArenaOn()||pvpm.over){riotEvents.enabled=false;riotEvents.rain.clear();return;}
    const bool authority=!net.active()||net.isHost();
    if(riotEvents.epoch!=pvpm.epoch)rocketRiotEventsBegin(riotEvents,pvpm.epoch,mix(unsigned(pvpm.epoch)));
    bool changed=false;
    if(authority){
        changed=rocketRiotEventsTick(riotEvents,std::max(0.f,std::min(dt,.25f)),pvpm.riotWaiting||(knockoutOn()&&knockout.kickoff>0));
        if(rocketRiotEventActive(RIOT_EVENT_ROCKET_RAIN)){
            auto& s=riotEvents;
            if(s.clock>=s.nextRainAt&&s.clock<s.endsAt-1.8f&&s.rain.size()<4){
                s.nextRainAt=s.clock+2.15f;
                for(int attempt=0;attempt<16;++attempt){
                    const unsigned key=mix(s.seed+unsigned(s.serial)*701u+unsigned(s.rainSerial+1)*97u+unsigned(attempt));
                    const float x=lerpf(bounds.minX+4,bounds.maxX-4,float(key%10000)/9999.f);
                    const float z=lerpf(bounds.minZ+4,bounds.maxZ-4,float(mix(key)%10000)/9999.f);
                    Vec3 top(x,35,z),normal;float hit=0;
                    const float y=rayWorld(top,{0,-1,0},45,hit,normal)?top.y-hit:groundHeightAt(x,z,.1f,35,0);
                    Vec3 target(x,y+.07f,z);bool safe=std::isfinite(y)&&y>=-1&&y<15;
                    if(knockoutOn()&&x*x+z*z>35.f*35.f)safe=false;
                    // Avoid dropping a hazard directly onto a fresh spawn.
                    for(const auto& p:pvpm.pl)if(p.present&&p.alive&&pvpm.isProtected(p.id)&&length2(p.pos-target)<100)safe=false;
                    if(!safe)continue;
                    s.rain.push_back({++s.rainSerial,target,s.clock+1.35f,false});changed=true;break;
                }
            }
            for(auto& strike:s.rain)if(!strike.launched&&s.clock>=strike.launchAt){
                strike.launched=true;changed=true;
                if(grenadesList.size()>=60)continue;
                Grenade g;g.owner=1;g.throwOwner=0;g.rocket=g.impact=true;g.type=GT_FRAG;
                g.pos=g.origin=strike.target+Vec3(0,24,0);g.vel={0,-30,0};g.heading={0,-1,0};g.fuse=4;
                g.radius=knockoutOn()?KNOCKOUT_RPG_RADIUS:RIOT_BLAST_RADIUS;g.dmg=RIOT_ENEMY_DAMAGE;g.selfDmg=RIOT_ENEMY_DAMAGE;g.armDist=0;
                throwSubmit(g);grenadesList.push_back(g);
            }
            const auto old=s.rain.size();s.rain.erase(std::remove_if(s.rain.begin(),s.rain.end(),[&](const auto& r){return s.clock>r.launchAt+1.2f;}),s.rain.end());changed|=old!=s.rain.size();
        }else if(!riotEvents.rain.empty()){riotEvents.rain.clear();changed=true;}
        if(net.isHost()&&(changed||gameTime>=riotEvents.sendAt)){net.sendPvp(rocketRiotEventsEncode(riotEvents),changed);riotEvents.sendAt=gameTime+.5f;}
    }else{
        const float step=std::max(0.f,std::min(dt,.25f));riotEvents.syncAge+=step;
        if(!riotEvents.waiting&&riotEvents.receivedClock>=0)riotEvents.clock=std::min(riotEvents.clock+step,riotEvents.receivedClock+1.25f);
    }
    // Expired fast-reload effects never leave a persistent modified weapon.
    if(rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)){
        auto& w=weapons[RIOT_WEAPON];if(w.reloading)reloadCancel(w);
        w.mag=1;w.reserve=32;w.cooldown=std::min(w.cooldown,RIOT_INSTANT_FIRE_INTERVAL);
        if(authority)for(auto& pair:rpgs.shotRate)pair.second=std::min(pair.second,RIOT_INSTANT_FIRE_INTERVAL);
        if(authority)for(auto& pair:throwRate)pair.second=std::min(pair.second,RIOT_INSTANT_FIRE_INTERVAL);
    }
}
