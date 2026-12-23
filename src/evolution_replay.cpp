#include "game.h"
#include "evolution_replay.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace {
constexpr float aftermathSpeed=.8f;
constexpr float cutTimes[]={0.f,.21f,.43f,.69f};
constexpr float cutDuration=.25f;

float aftermathTime(const EvoReplayClip& clip,float playhead) {
    return (playhead-clip.impact)/aftermathSpeed;
}

int replayCutAt(float time) {
    for(int i=3;i>=0;--i)if(time>=cutTimes[i])
        return time<cutTimes[i]+cutDuration?i:-1;
    return -1;
}

bool finite(float f,float limit=20000.f){return std::isfinite(f)&&std::fabs(f)<=limit;}
float angle(float a,float b,float u){return a+std::remainder(b-a,2*PI)*u;}
std::string hexName(const std::string& name){
    const char* hex="0123456789ABCDEF";std::string out;
    for(unsigned char c:name.substr(0,32)){if(c<32||c>126)continue;out+=hex[c>>4];out+=hex[c&15];}
    return out.empty()?"504C41594552":out;
}
bool unhex(const std::string& in,std::string& out){
    if(in.empty()||in.size()>64||in.size()%2)return false;out.clear();
    auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;};
    for(size_t n=0;n<in.size();n+=2){int a=digit(in[n]),b=digit(in[n+1]);if(a<0||b<0)return false;char c=(char)(a*16+b);if(c<32||c>126)return false;out+=c;}return true;
}
bool validPose(const EvoReplayPose& p){
    return p.id>0&&p.id<1000000&&p.life>0&&p.life<1000000&&p.skin>=0&&p.skin<SKIN_COUNT&&p.weapon>=0&&p.weapon<WEAPON_COUNT&&
        p.attach>=0&&p.attach<65536&&finite(p.pos.x)&&finite(p.pos.y)&&finite(p.pos.z)&&finite(p.yaw,1000)&&finite(p.pitch,1.6f)&&
        validWeaponPresentation(p.weaponPose)&&finite(p.phase,10000)&&finite(p.speed,2)&&finite(p.direction,10)&&finite(p.aim,2)&&
        finite(p.crouch,2)&&finite(p.kick,2)&&finite(p.lean,2)&&finite(p.leanF,2)&&finite(p.hit,2)&&finite(p.death,30)&&
        p.deathKind>=-1&&p.deathKind<=2&&finite(p.deathSide,1);
}
void writePose(std::ostream& o,const EvoReplayPose& p){
    const auto& w=p.weaponPose;
    o<<' '<<p.id<<' '<<p.life<<' '<<p.skin<<' '<<p.weapon<<' '<<p.attach<<' '<<(p.alive?1:0)<<' '<<p.pos.x<<' '<<p.pos.y<<' '<<p.pos.z<<' '<<p.yaw<<' '<<p.pitch
     <<' '<<w.flags<<' '<<w.camo<<' '<<w.phase<<' '<<w.phaseU<<' '<<w.shellCount<<' '<<w.actionU<<' '<<w.shot
     <<' '<<p.phase<<' '<<p.speed<<' '<<p.direction<<' '<<p.aim<<' '<<p.crouch<<' '<<p.kick<<' '<<p.lean<<' '<<p.leanF<<' '<<p.hit<<' '<<p.death<<' '<<p.deathKind<<' '<<p.deathSide;
}
bool readPose(std::istream& i,EvoReplayPose& p){
    int alive=0;auto& w=p.weaponPose;
    if(!(i>>p.id>>p.life>>p.skin>>p.weapon>>p.attach>>alive>>p.pos.x>>p.pos.y>>p.pos.z>>p.yaw>>p.pitch
        >>w.flags>>w.camo>>w.phase>>w.phaseU>>w.shellCount>>w.actionU>>w.shot>>p.phase>>p.speed>>p.direction>>p.aim>>p.crouch>>p.kick>>p.lean>>p.leanF>>p.hit>>p.death>>p.deathKind>>p.deathSide))return false;
    p.alive=alive==1;return (alive==0||alive==1)&&validPose(p);
}
bool end(std::istream& i){std::string more;return !(i>>more);}
std::string frameLine(const EvoReplayClip& c,int n){
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::fixed<<std::setprecision(3)<<"ER F "<<c.epoch<<' '<<c.event<<' '<<n<<' '<<c.frames[n].time;
    for(const auto& p:c.frames[n].actors)writePose(o,p);return o.str();
}
unsigned clipHash(const EvoReplayClip& c){unsigned h=2166136261u;for(int n=0;n<(int)c.frames.size();n++)for(unsigned char b:frameLine(c,n)){h^=b;h*=16777619u;}return h;}
// On clients outbound is unused for sending. Reuse it as a bounded dependency
// inbox: at most one immutable packet per frame, one checksum and one start,
// all for one epoch/event. Reliable delivery does not imply these application
// prerequisites arrived first; acknowledging a packet must not discard it.
bool queueReplayDependency(EvoReplayState& s,const char* line,int epoch,int event,const std::string& kind,int frame=-1){
    if(event<s.event)return false;
    if(!s.outbound.empty()){
        std::istringstream old(s.outbound.front());std::string prefix,type;int e=0,serial=0;old>>prefix>>type>>e>>serial;
        if(e!=epoch||serial<event)s.outbound.clear();
        else if(serial>event)return false;
    }
    for(const auto& pending:s.outbound){
        std::istringstream old(pending);std::string prefix,type;int e=0,serial=0,index=-1;old>>prefix>>type>>e>>serial;if(type=="F")old>>index;
        if(type==kind&&(kind!="F"||index==frame))return pending==line;
    }
    if(s.outbound.size()>=EVO_REPLAY_FRAMES+2)return false;
    s.outbound.emplace_back(line);return true;
}
void startQueuedReplay(EvoReplayState& s,int epoch){
    if(!s.ready)return;
    auto pending=std::move(s.outbound);s.outbound.clear();
    for(const auto& line:pending)evoReplayReceive(s,line.c_str(),epoch);
}
void readAnimation(EvoReplayPose& p,const Enemy& e){
    p.phase=e.animPhase;p.speed=e.animSpd;p.direction=e.animDir;p.aim=e.animAim;p.crouch=e.animCrouch;p.kick=e.animKick;p.lean=e.animLean;p.leanF=e.animLeanF;
    p.hit=e.animHitS;p.death=e.deathTime;p.deathKind=e.deathKind;p.deathSide=e.deathSide;
}
Enemy poseEnemy(const EvoReplayPose& p){
    Enemy e;e.pos=p.pos;e.yaw=p.yaw;e.operatorPitch=p.pitch;e.operatorId=p.skin;e.operatorWeapon=p.weapon;e.presentation=p.weaponPose;
    e.alive=p.alive;e.passive=true;e.seed=(float)(p.id%10)+.37f;e.animInit=true;e.animPos=p.pos;e.animYaw=p.yaw;e.animAge=10;
    e.animPhase=p.phase;e.animSpd=p.speed;e.animDir=p.direction;e.animAim=p.aim;e.animCrouch=p.crouch;e.animKick=p.kick;e.animLean=p.lean;e.animLeanF=p.leanF;
    e.animHit=e.animHitS=p.hit;e.deathTime=p.death;e.deathKind=p.deathKind;e.deathSide=p.deathSide;
    e.animThrowT=(p.weaponPose.flags&WP_THROW)?.95f*(1-p.weaponPose.actionU/1000.f):0;
    e.muzzleFlash=(p.weaponPose.flags&WP_FIRE)&&p.weaponPose.actionU<100?.05f:0;return e;
}
}
EvoReplayFrame Game::evoReplayCapture(){
    Game& g=*this;
    EvoReplayFrame f;f.time=g.gameTime;
    for(const auto& q:g.pvpm.pl){
        if(!q.present||q.life<=0||f.actors.size()>=PVP_MAX_PLAYERS)continue;
        EvoReplayPose p;p.id=q.id;p.life=q.life;p.pos=q.pos;p.alive=q.alive;p.weapon=g.pvpm.evolutionWeapon(q.evolutionStage);
        const Enemy* animated=nullptr;
        if(q.id==g.pvpLocalId()){
            p.pos=g.player.pos;p.yaw=g.player.yaw;p.pitch=g.player.pitch;p.skin=g_set.skin;p.weapon=g.curWeapon;
            const auto& ws=g.weapons[p.weapon];auto& w=p.weaponPose;
            w.flags=(g.aiming?WP_AIM:0)|(g.player.crouched?WP_CROUCH:0)|(g.player.sprinting?WP_SPRINT:0)|(ws.reloading?WP_RELOAD:0)|
                ((ws.rl.empty||(p.weapon==W_DEAGLE&&!ws.reloading&&ws.mag==0))?WP_EMPTY:0)|(g.throwTimer>0?WP_THROW:0)|(g.meleeTimer>0?WP_MELEE:0)|(ws.cooldown>0?WP_FIRE:0);
            w.phase=ws.reloading?ws.rl.phase:RP_NONE;
            if(w.phase>0)w.phaseU=(int)(1000*clampf((ws.rl.t-reloadPhaseStart(ws.rl,w.phase))/std::max(.001f,ws.rl.dur[w.phase]),0,1));
            w.shellCount=clampInt(ws.rl.shellN,0,64);w.shot=std::max(0,g.hfx.stats.shotsFired);
            const float interval=std::max(.001f,60.f/std::max(1.f,WEAPONS[p.weapon].rpm));
            w.actionU=(int)(1000*clampf(g.throwTimer>0?1-g.throwTimer/.62f:g.meleeTimer>0?1-g.meleeTimer/std::max(.001f,g.meleeDur):1-ws.cooldown/interval,0,1));
        }else{
            for(const auto& e:g.enemies)if(e.pvpBotId==q.id&&e.pvpBotLife==q.life){animated=&e;p.pos=e.pos;p.yaw=e.yaw;p.pitch=e.operatorPitch;p.skin=std::max(0,e.operatorId);p.weapon=e.operatorWeapon;p.weaponPose=e.presentation;break;}
            if(!animated){
                const auto* peer=g.net.findById(q.id);if(!peer||peer->ownerLife!=q.life)continue;
                p.pos={peer->x,peer->y,peer->z};p.yaw=peer->yaw;p.pitch=peer->pitch;p.skin=peer->skin;p.weapon=peer->weapon;p.attach=peer->attach;p.weaponPose=peer->presentation;
                auto a=g.remoteAnimations.find(q.id);if(a!=g.remoteAnimations.end())animated=&a->second;
            }
        }
        // Local first-person players do not have a live third-person mesh. Derive
        // its articulated pose from recorded motion using the SAME animation code.
        if(animated)readAnimation(p,*animated);
        else {
            Enemy e=poseEnemy(p);float dt=.05f;
            if(!g.evoReplay.history.empty())for(const auto& previous:g.evoReplay.history.back().actors)if(previous.id==p.id&&previous.life==p.life){
                e=poseEnemy(previous);e.pos=p.pos;e.yaw=p.yaw;e.presentation=p.weaponPose;e.alive=p.alive;e.operatorWeapon=p.weapon;
                dt=std::max(.001f,f.time-g.evoReplay.history.back().time);break;
            }
            enemyAnimUpdate(e,dt,g.gameTime);readAnimation(p,e);
        }
        p.weaponPose.armoryConfigured=false;
        if(validPose(p))f.actors.push_back(p);
    }return f;
}
namespace {
const EvoReplayPose* findPose(const EvoReplayFrame& f,int id,int life){for(const auto& p:f.actors)if(p.id==id&&p.life==life)return &p;return nullptr;}
}

bool evoReplayValid(const EvoReplayClip& c){
    if(c.epoch<=0||c.event<=0||c.killer==c.victim||c.killer<=0||c.victim<=0||c.killerLife<=0||c.victimLife<=0||
        c.frames.size()<2||c.frames.size()>EVO_REPLAY_FRAMES||!finite(c.impact,3.2f)||c.impact<.04f||c.killerName.size()>32||c.victimName.size()>32)return false;
    float prev=-1;
    for(const auto& f:c.frames){if(!finite(f.time,3.2f)||f.time<0||f.time<=prev||f.time>c.impact+.002f)return false;prev=f.time;
        if(!validPose(f.actors[0])||!validPose(f.actors[1])||f.actors[0].id!=c.killer||f.actors[1].id!=c.victim||
            f.actors[0].life!=c.killerLife||f.actors[1].life!=c.victimLife||!f.actors[0].alive)return false;
    }
    return c.frames.front().time<=.002f&&std::fabs(c.frames.back().time-c.impact)<.003f&&c.frames.back().actors[0].weapon==W_KATANA&&!c.frames.back().actors[1].alive;
}
std::vector<std::string> evoReplayEncode(const EvoReplayClip& c){
    if(!evoReplayValid(c))return {};
    std::ostringstream h;h.imbue(std::locale::classic());h<<std::fixed<<std::setprecision(3)<<"ER B "<<c.epoch<<' '<<c.event<<' '<<c.frames.size()<<' '<<c.killer<<' '<<c.victim<<' '<<c.killerLife<<' '<<c.victimLife<<' '<<c.impact<<' '<<hexName(c.killerName)<<' '<<hexName(c.victimName);
    std::vector<std::string> out={h.str()};for(int i=0;i<(int)c.frames.size();i++){out.push_back(frameLine(c,i));if(out.back().size()>900)return {};}
    out.push_back("ER E "+std::to_string(c.epoch)+" "+std::to_string(c.event)+" "+std::to_string(clipHash(c)));return out;
}
bool evoReplayReceive(EvoReplayState& s,const char* line,int epoch){
    if(!line)return false;size_t size=0;while(line[size]&&size<=900)++size;if(size>900)return false;
    std::istringstream in(line);in.imbue(std::locale::classic());std::string prefix,kind;int e=0,event=0;
    if(!(in>>prefix>>kind>>e>>event)||prefix!="ER"||e!=epoch||e<=0||event<=0||event<=s.finishedEvent)return false;
    if(kind=="N"){
        if(!end(in)||event<s.event)return false;
        if(!s.outbound.empty()){
            std::istringstream old(s.outbound.front());std::string p,k;int ep=0,serial=0;old>>p>>k>>ep>>serial;
            if(ep==e&&serial>event)return false;
        }
        s.event=s.finishedEvent=event;s.ended=true;s.collecting=false;s.outbound.clear();return true;
    }
    if(kind=="B"){
        EvoReplayClip c;c.epoch=e;c.event=event;int count=0;std::string kn,vn;
        if(!(in>>count>>c.killer>>c.victim>>c.killerLife>>c.victimLife>>c.impact>>kn>>vn)||!end(in)||count<2||count>EVO_REPLAY_FRAMES||
            c.killer<=0||c.victim<=0||c.killer==c.victim||c.killerLife<=0||c.victimLife<=0||!finite(c.impact,3.2f)||c.impact<.04f||!unhex(kn,c.killerName)||!unhex(vn,c.victimName))return false;
        if(s.event==event)return s.expected==count&&s.clip.killer==c.killer&&s.clip.victim==c.victim&&s.clip.killerLife==c.killerLife&&s.clip.victimLife==c.victimLife&&std::fabs(s.clip.impact-c.impact)<.0001f&&s.clip.killerName==c.killerName&&s.clip.victimName==c.victimName; // retransmission cannot erase received frames
        if(s.event>event)return false;
        if(!s.outbound.empty()){
            std::istringstream old(s.outbound.front());std::string p,k;int ep=0,serial=0;old>>p>>k>>ep>>serial;
            if(ep==e&&serial>event)return false;
        }
        auto pending=std::move(s.outbound);s.outbound.clear();
        s.event=event;s.clip=c;s.expected=count;s.incoming.assign(count,{});s.received.assign(count,false);s.collecting=true;s.hasEnd=false;s.ready=s.started=false;s.age=0;
        for(const auto& dependency:pending)evoReplayReceive(s,dependency.c_str(),epoch);
        return true;
    }
    if(event<s.event)return false;
    const bool haveHeader=s.event==event&&s.clip.epoch==e&&s.expected>=2;
    if(kind=="F"){
        int n=0;EvoReplaySample f;
        if(!(in>>n>>f.time)||n<0||n>=EVO_REPLAY_FRAMES||!finite(f.time,3.2f)||f.time<0||!readPose(in,f.actors[0])||!readPose(in,f.actors[1])||!end(in)||f.actors[0].id==f.actors[1].id)return false;
        if(!haveHeader)return queueReplayDependency(s,line,e,event,kind,n);
        if(n>=s.expected||f.time>s.clip.impact+.002f)return false;
        if(f.actors[0].id!=s.clip.killer||f.actors[1].id!=s.clip.victim||f.actors[0].life!=s.clip.killerLife||f.actors[1].life!=s.clip.victimLife)return false;
        if(s.received[n])return true;s.incoming[n]=f;s.received[n]=true;
    }else if(kind=="E"){
        unsigned sum=0;if(!(in>>sum)||!end(in))return false;
        if(!haveHeader)return queueReplayDependency(s,line,e,event,kind);
        s.checksum=sum;s.hasEnd=true;
    }else if(kind=="S"){
        float age=0;if(!(in>>age)||!end(in)||!finite(age,12)||age<0)return false;
        if(!haveHeader||!s.ready)return queueReplayDependency(s,line,e,event,kind);
        if(!s.started){s.started=true;s.age=age;}return true;
    }else return false;
    if(s.hasEnd&&std::all_of(s.received.begin(),s.received.end(),[](bool b){return b;})){
        EvoReplayClip c=s.clip;c.frames=s.incoming;
        if(!evoReplayValid(c)||clipHash(c)!=s.checksum)return false;
        s.clip=std::move(c);s.ready=true;s.collecting=false;startQueuedReplay(s,epoch);
    }return true;
}
float evoReplayDuration(const EvoReplayClip& c){return std::max(0.f,c.impact-.45f)+std::min(c.impact,.45f)/.28f+1.85f;}
float evoReplayTime(const EvoReplayClip& c,float age){const float slow=std::max(0.f,c.impact-.45f),impactAge=slow+std::min(c.impact,.45f)/.28f;return age<=slow?age:age<=impactAge?slow+(age-slow)*.28f:c.impact+(age-impactAge)*aftermathSpeed;}
bool evoReplaySampleAt(const EvoReplayClip& c,float t,std::array<EvoReplayPose,2>& out){
    if(c.frames.empty())return false;
    const auto& last=c.frames.back();
    if(t>=c.impact){out=last.actors;out[1].death=std::max(last.actors[1].death,t-c.impact);out[1].speed=0;out[1].aim=0;return true;}
    size_t hi=1;while(hi<c.frames.size()&&c.frames[hi].time<t)++hi;if(hi>=c.frames.size())hi=c.frames.size()-1;
    const auto& a=c.frames[hi-1];const auto& b=c.frames[hi];const float u=clampf((t-a.time)/std::max(.001f,b.time-a.time),0,1);
    for(int n=0;n<2;n++){
        const auto& p=a.actors[n];const auto& q=b.actors[n];out[n]=p;auto& r=out[n];
        // Never interpolate across a teleport; the history contains the actual cut.
        if(length(q.pos-p.pos)>4.f){if(u>=1)r=q;continue;}
        r.pos=lerp(p.pos,q.pos,u);r.yaw=angle(p.yaw,q.yaw,u);r.pitch=lerpf(p.pitch,q.pitch,u);
        r.phase=angle(p.phase,q.phase,u);r.speed=lerpf(p.speed,q.speed,u);r.direction=angle(p.direction,q.direction,u);r.aim=lerpf(p.aim,q.aim,u);r.crouch=lerpf(p.crouch,q.crouch,u);
        r.kick=lerpf(p.kick,q.kick,u);r.lean=lerpf(p.lean,q.lean,u);r.leanF=lerpf(p.leanF,q.leanF,u);r.hit=lerpf(p.hit,q.hit,u);
        if(p.weapon==q.weapon&&p.weaponPose.flags==q.weaponPose.flags&&p.weaponPose.actionU<=q.weaponPose.actionU)r.weaponPose.actionU=(int)lerpf((float)p.weaponPose.actionU,(float)q.weaponPose.actionU,u);
    }return true;
}

void Game::evoReplayReset(){evoReplay=EvoReplayState();}
bool Game::evoReplayActive() const {
    if(!pvpEvolutionOn()||!pvpm.over||!evoReplay.sawLive||evoReplay.ended)return false;
    const auto* winner=pvpm.find(pvpm.winnerPlayer);
    if(!winner||winner->score<pvpm.evolutionStageCount()||winner->evolutionStage!=pvpm.evolutionStageCount()-1)return false;
    if((!net.active()||net.isHost())&&!evoReplay.ready)return false;
    const float waitLimit=net.active()&&!net.isHost()&&(evoReplay.collecting||evoReplay.ready||!evoReplay.outbound.empty())?10.f:4.f;
    return (evoReplay.ready&&evoReplay.started)||evoReplay.wait<waitLimit;
}
void Game::evoReplayOnKill(int killer,int victim,int weapon,int event){
    if(!pvpEvolutionOn()||!pvpm.over||pvpm.winnerPlayer!=killer||weapon!=W_KATANA||(net.active()&&!net.isHost())||event<=evoReplay.event)return;
    const auto* k=pvpm.find(killer);const auto* v=pvpm.find(victim);if(!k||!v||!k->alive||v->alive)return;
    auto unavailable=[&](){evoReplay.event=evoReplay.finishedEvent=event;evoReplay.ended=true;if(net.isHost())net.sendPvp("ER N "+std::to_string(pvpm.epoch)+" "+std::to_string(event),true);};
    auto terminal=evoReplayCapture();const auto* kp=findPose(terminal,killer,k->life);const auto* vp=findPose(terminal,victim,v->life);if(!kp||!vp){unavailable();return;}
    EvoReplayClip c;c.epoch=pvpm.epoch;c.event=event;c.killer=killer;c.victim=victim;c.killerLife=k->life;c.victimLife=v->life;c.killerName=k->name.substr(0,32);c.victimName=v->name.substr(0,32);
    for(const auto& f:evoReplay.history){
        if(f.time<terminal.time-EVO_REPLAY_SECONDS||f.time>=terminal.time-.001f)continue;
        const auto* a=findPose(f,killer,k->life);const auto* b=findPose(f,victim,v->life);
        if(!a||!b||!a->alive||!b->alive){c.frames.clear();continue;}
        c.frames.push_back({f.time,{{*a,*b}}});
    }
    if(c.frames.empty()){unavailable();return;} // No fabricated trajectory when the match ended before any history existed.
    c.frames.push_back({terminal.time,{{*kp,*vp}}});while(c.frames.size()>EVO_REPLAY_FRAMES)c.frames.erase(c.frames.begin());
    float origin=c.frames.front().time;for(auto& f:c.frames)f.time-=origin;c.impact=c.frames.back().time;
    auto wire=evoReplayEncode(c);if(wire.empty()){unavailable();return;}
    evoReplay.epoch=pvpm.epoch;evoReplay.sawLive=true;evoReplay.event=event;evoReplay.clip=std::move(c);evoReplay.ready=true;evoReplay.started=false;evoReplay.ended=false;
    evoReplay.outbound=std::move(wire);evoReplay.sendIndex=0;evoReplay.sendClock=.05f;evoReplay.wait=evoReplay.age=0;evoReplay.history.clear();
}
bool Game::evoReplayRead(const char* line){
    if(!pvpEvolutionOn()||!net.active()||net.isHost())return false;
    if(evoReplay.epoch!=pvpm.epoch){evoReplayReset();evoReplay.epoch=pvpm.epoch;}
    return evoReplayReceive(evoReplay,line,pvpm.epoch);
}
void Game::evoReplayUpdate(float dt){
    if(!pvpEvolutionOn()){if(evoReplay.epoch)evoReplayReset();return;}
    if(evoReplay.epoch!=pvpm.epoch){evoReplayReset();evoReplay.epoch=pvpm.epoch;}
    auto& r=evoReplay;dt=clampf(dt,0,.1f);
    if(!pvpm.over){
        r.sawLive=true;
        if((!net.active()||net.isHost())&&gameTime>=r.nextSample){
            r.nextSample=gameTime+.05f;r.history.push_back(evoReplayCapture());
            while(r.history.size()>EVO_REPLAY_FRAMES||(!r.history.empty()&&r.history.front().time<gameTime-EVO_REPLAY_SECONDS))r.history.pop_front();
        }return;
    }
    if(!r.sawLive)return;
    const auto* winner=pvpm.find(pvpm.winnerPlayer);
    if(!winner||winner->score<pvpm.evolutionStageCount()){r.ended=true;return;}
    r.wait+=dt;
    if(r.ready&&!r.started&&(!net.active()||net.isHost())){
        // Rate is wall-time bounded, not render-FPS bounded: preserve space in
        // the existing 48-message reliable window for match/results messages.
        r.sendClock+=dt;
        if(net.isHost()&&r.sendClock>=.05f){r.sendClock=0;for(int n=0;n<4&&r.sendIndex<(int)r.outbound.size();n++)net.sendPvp(r.outbound[r.sendIndex++],true);}
        if(!net.active()||r.sendIndex>=(int)r.outbound.size()){
            r.started=true;r.age=0;
            if(net.isHost())net.sendPvp("ER S "+std::to_string(r.epoch)+" "+std::to_string(r.event)+" 0",true);
        }
    }
    // Host upload belongs to the match, not the host's local replay controls.
    // A host skipping at 0.35s must still finish every chunk for the clients.
    if(r.ended)return;
    if(!r.ready||!r.started){
        // Give an actual in-flight clip time for reliable retransmissions. A
        // completely absent clip still leaves the receiving screen after 4s.
        const float waitLimit=net.active()&&!net.isHost()&&(r.collecting||r.ready||!r.outbound.empty())?10.f:4.f;
        if(r.wait>=waitLimit){r.ended=true;r.finishedEvent=std::max(r.event,1);r.outbound.clear();}return;
    }
    // Only the local presentation clock advances. Health, score and the match
    // clock are never rewound; spectators may skip without affecting anyone.
    const auto previous=r.display;
    const float beforeCut=r.age>0?aftermathTime(r.clip,r.playhead):-1.f;
    r.age+=dt;r.playhead=evoReplayTime(r.clip,r.age);
    if(!evoReplaySampleAt(r.clip,r.playhead,r.display)){r.ended=true;return;}
    if(r.age>dt+.001f&&r.playhead<r.clip.impact)for(int n=0;n<2;n++){
        const auto& was=previous[n];const auto& now=r.display[n];
        const bool slow=r.playhead>=std::max(0.f,r.clip.impact-.45f);const float pan=n?.25f:-.25f;
        if(now.weaponPose.shot>was.weaponPose.shot&&now.weapon!=W_KATANA){
            const WeaponAudioProfile aprof=weaponAudioProfile(now.weapon);
            audio.play(aprof.fire,.35f*aprof.volume,pan,aprof.pitch*(slow?.74f:1.f));
        }
        if((now.weaponPose.flags&WP_MELEE)&&!(was.weaponPose.flags&WP_MELEE))audio.play(SND_KNIFE,.38f,pan,slow?.7f:.9f);
        if(now.speed>.25f&&(int)std::floor(now.phase/PI)>(int)std::floor(was.phase/PI))audio.play(SND_ENEMY_STEP,.16f,pan,slow?.7f:.92f);
    }
    const float cutTime=aftermathTime(r.clip,r.playhead);
    const auto& a=r.display[0];const auto& b=r.display[1];
    Vec3 focus=lerp(a.pos,b.pos,.55f)+Vec3(0,1.15f,0),axis=normalize(b.pos-a.pos);axis.y=0;if(length(axis)<.1f)axis={-std::sin(a.yaw),0,-std::cos(a.yaw)};axis=normalize(axis);
    Vec3 side=normalize(cross(axis,Vec3(0,1,0)));
    const float push=smoothstepf(0,.6f,cutTime);
    const float orbit=.16f*std::sin(r.age*.55f)+.54f*push;
    float best=-1;Vec3 chosen=focus+Vec3(0,.8f,0);
    // Select the clearer shoulder, then shorten ALL candidate rays before cover.
    // Near-plane clearance prevents a camera sitting inside a wall at knife range.
    for(int candidate=0;candidate<4;candidate++){
        const float sign=candidate%2?1.f:-1.f;
        Vec3 offset=candidate<2?side*(sign*(3.6f-.5f*push))+axis*(-1.8f+orbit)+Vec3(0,.9f-.22f*push,0):axis*(sign*3.5f)+side*.6f+Vec3(0,1.6f,0);
        float distance=length(offset),hit=distance;Vec3 normal,dir=offset/distance;if(rayWorld(focus,dir,distance,hit,normal))distance=std::max(.12f,hit-.35f);
        Vec3 at=focus+dir*distance;
        // Prefer a side-on view of both actors during the cuts when clear.
        float score=distance+(candidate<2?1.3f*push:0.f);
        for(const auto& actor:r.display){Vec3 d=actor.pos+Vec3(0,1.2f,0)-at;float len=length(d),t=len;Vec3 nn;if(len>.01f&&rayWorld(at,d/len,len-.2f,t,nn))score-=3.f;}
        if(score>best){best=score;chosen=at;}
    }
    if(r.age>dt+.001f)chosen=lerp(r.camera,chosen,1-std::exp(-dt*7.f));
    Vec3 cameraRay=chosen-focus;float cameraDistance=length(cameraRay),cameraHit=cameraDistance;Vec3 cameraNormal;
    if(cameraDistance>.001f&&rayWorld(focus,cameraRay/cameraDistance,cameraDistance,cameraHit,cameraNormal))chosen=focus+cameraRay/cameraDistance*std::max(.12f,cameraHit-.35f);
    r.camera=chosen;r.forward=normalize(focus-chosen);
    for(int i=0;i<4;++i)if(beforeCut<cutTimes[i]&&cutTime>=cutTimes[i]) {
        constexpr float pitches[]={.75f,1.14f,.98f,.59f};
        audio.play(SND_KNIFE,i==3?.79f:.58f,i%2?.23f:-.23f,pitches[i]);
        if(i==3)audio.play(SND_KILL,.55f,0,.78f);
    }
    if(r.age>=evoReplayDuration(r.clip)){r.ended=true;r.finishedEvent=r.event;evolutionVictoryT=0;}
}
bool Game::evoReplaySkip(){
    if(!evoReplayActive())return false;
    if((pressed[VK_SPACE]||pressed[VK_RETURN]||pressed[VK_ESCAPE])&&evoReplay.wait>.35f){pressed[VK_SPACE]=pressed[VK_RETURN]=pressed[VK_ESCAPE]=false;evoReplay.ended=true;evoReplay.finishedEvent=std::max(evoReplay.event,1);evolutionVictoryT=0;}
    return true;
}
void Game::evoReplayDrawActors(bool shadow){
    if(!evoReplayActive()||!evoReplay.ready||!evoReplay.started)return;
    if(shadow)shadowShader.use();else {sceneShader.use();sceneShader.setMat4("uVP",sceneFrame.vp);sceneShader.set1f("uDetail",0.f);sceneShader.set1f("uEmissive",0.f);sceneShader.set1i("uUseRough",0);}
    for(const auto& p:evoReplay.display){
        Enemy e=poseEnemy(p);EnemyLook look=enemyLookFor(0,e.seed);applySkinLook(look,p.skin);
        const float time=aftermathTime(evoReplay.clip,evoReplay.playhead);
        if(time>=0) {
            if(p.id==evoReplay.clip.killer) {
                e.operatorWeapon=W_KATANA;
                e.presentation.flags=0;
                e.animSpd=0;
                e.replayCut=replayCutAt(time);
                if(e.replayCut>=0)e.presentation.actionU=int(1000*clampf((time-cutTimes[e.replayCut])/cutDuration,0,1));
            } else {
                // Hold the impact pose briefly, then let the final cut resolve the fall.
                e.deathTime=std::max(.04f,(time-cutTimes[3])*.94f);
            }
        }
        enemyEmitParts(e,evoReplay.playhead,false,[&](const Mat4& model,int id){
            if(shadow){
                if(id==ENEMY_FLASH_ID)return;shadowShader.setMat4("uModel",model);
                if(id>=WORLD_WEAPON_ID&&id<WORLD_WEAPON_ID+WEAPON_COUNT*WORLD_WEAPON_STRIDE){int w=(id-WORLD_WEAPON_ID)/WORLD_WEAPON_STRIDE,s=(id-WORLD_WEAPON_ID)%WORLD_WEAPON_STRIDE;if(s<3)vmGun[w][s].draw();else if(s==3)vmMag[w].draw();else if(s==4)vmExtra[w].draw();else vmBastionCover.draw();}
                else enemyDrawMesh(id);return;
            }
            if(drawHeldWeaponPart(model,id,p.weaponPose,p.attach))return;
            sceneShader.setMat4("uModel",model);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uHeat",0);
            if(id==ENEMY_FLASH_ID){sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set3f("uBaseColor",Vec3(4,2.8f,1.2f));sphereMesh.draw();return;}
            const int slot=enemyMeshSlot(id);const GLuint head=operatorHeadTextureForMesh(id);const bool cloth=slot==SL_UNI||slot==SL_UNI2||slot==SL_VEST||slot==SL_HELM;
            GLuint texture=head?head:cloth?texCamo.id:0;sceneShader.set1i("uUseTex",texture?1:0);if(texture){glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);}
            sceneShader.set1i("uUseNormal",cloth&&matMaps[MAT_SAND].normal.id?1:0);if(cloth){glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,matMaps[MAT_SAND].normal.id);}
            sceneShader.set1i("uOperatorSurface",head&&slot==SL_HELM?3:slot==SL_ACCENT?0:slot==SL_SKIN?1:2);
            auto surface=enemySurfaceForSlot(slot);sceneShader.set1f("uRoughness",surface.roughness);sceneShader.set1f("uSpecular",surface.specular);sceneShader.set3f("uBaseColor",head?Vec3(1):look.col[slot]);enemyDrawMesh(id);
        });
    }
    if(!shadow){sceneShader.set1i("uOperatorSurface",0);sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1f("uHeat",0);}
}
void Game::evoReplayDrawCuts(float bars) {
    const auto& r=evoReplay;
    const float time=aftermathTime(r.clip,r.playhead);
    if(time<0||time>1.30f)return;
    const Vec3 impact=lerp(r.display[0].pos,r.display[1].pos,.62f)+Vec3(0,1.24f,0);
    const Vec4 screen=sceneFrame.vp*Vec4(impact,1);
    const float cx=screen.w>.05f?width*clampf(.5f+.5f*screen.x/screen.w,.26f,.74f):width*.5f;
    const float cy=screen.w>.05f?height*clampf(.5f-.5f*screen.y/screen.w,.33f,.67f):height*.5f;
    const float radius=std::min(width*.37f,height*.56f);
    const float strength=clampf(g_set.fxScale,0.f,1.f);
    const float angles[]={-.41f,.59f,-1.07f,-.07f};
    const Vec3 colors[]={{1.f,.16f,.31f},{.60f,.47f,1.f},{1.f,.20f,.43f},{1.f,.59f,.34f}};
    for(int i=0;i<4;++i) {
        const float age=time-cutTimes[i];
        if(age<=0||age>.60f)continue;
        const float alpha=1-smoothstepf(.22f,.60f,age);
        const float reach=smoothstepf(0,.15f,age);
        const float span=radius*(i==3?1.f:.78f);
        const float dx=std::cos(angles[i]),dy=std::sin(angles[i]),sign=i%2?-1.f:1.f;
        auto point=[&](float u) {
            const float t=2*u-1;
            const float along=t*span*sign,curve=(1-t*t)*span*.24f*sign;
            return Vec2(cx+along*dx-curve*dy,clampf(cy+along*dy+curve*dx,bars+3,height-bars-3));
        };
        Vec2 previous=point(0);
        for(int step=1;step<=24;++step) {
            const float u=std::min(reach,step/24.f);
            const Vec2 next=point(u);
            const float taper=.17f+.83f*std::sin(PI*u);
            const float stroke=std::max(1.f,taper*radius*(i==3?.024f:.015f));
            hud.line(previous.x,previous.y,next.x,next.y,stroke*2.9f,{colors[i],alpha*.27f*strength});
            hud.line(previous.x,previous.y,next.x,next.y,stroke*1.5f,{colors[i],alpha*.85f});
            hud.line(previous.x,previous.y,next.x,next.y,stroke*.55f,{1.f,.96f,.91f,alpha});
            previous=next;
            if(u>=reach)break;
        }
        if(i==3&&strength>0)for(int spark=0;spark<16;++spark) {
            const float a=spark*2.39996f,d=radius*(.12f+age*(1.35f+.15f*(spark%4)));
            const float sx=std::cos(a),sy=std::sin(a);
            const float y=cy+sy*d,tipY=cy+sy*(d+radius*.09f);
            if(y>bars&&y<height-bars&&tipY>bars&&tipY<height-bars)
                hud.line(cx+sx*d,y,cx+sx*(d+radius*.09f),tipY,1.4f,{1,.66f,.43f,alpha*.88f*strength});
        }
    }
}

void Game::evoReplayDrawHud(){
    const auto& r=evoReplay;const float ui=std::max(.65f,std::min(width/1600.f,height/900.f)),cx=width*.5f;
    const bool playing=r.ready&&r.started;const float bars=height*.115f;
    if(playing)evoReplayDrawCuts(bars);
    hud.rect(0,0,(float)width,bars,{.005f,.008f,.015f,.97f});hud.rect(0,height-bars,(float)width,bars,{.005f,.008f,.015f,.97f});
    hud.rect(0,bars-3*ui,(float)width,3*ui,{.85f,.07f,.13f,1});
    const std::string title=playing?"FINAL CUT  /  MATCH-WINNING KATANA":"FINAL CUT  /  RECEIVING REPLAY";
    hud.centered(fontBig,cx,bars*.23f,.58f*ui,{1,.22f,.28f,1},title);
    if(playing){
        std::string names=r.clip.killerName+"  >  "+r.clip.victimName;
        hud.centered(fontSmall,cx,height-bars+12*ui,1.f*ui,{.97f,.94f,.91f,1},names);
        hud.centered(fontSmall,cx,height-bars+43*ui,.75f*ui,{.75f,.8f,.88f,1},"FINAL KILL REPLAY  /  SPACE OR ENTER TO SKIP");
        const float progress=clampf(r.age/evoReplayDuration(r.clip),0,1);hud.rect(width*.18f,height-15*ui,width*.64f,3*ui,{.16f,.2f,.25f,1});hud.rect(width*.18f,height-15*ui,width*.64f*progress,3*ui,{1,.18f,.24f,1});
        const bool slow=r.playhead>=std::max(0.f,r.clip.impact-.45f)&&r.playhead<r.clip.impact;
        if(slow)hud.text(fontSmall,28*ui,bars+18*ui,.75f*ui,{1,.65f,.62f,1},"0.28x   FINAL STRIKE");
        if(aftermathTime(r.clip,r.playhead)>.99f){
            hud.centered(fontBig,cx,height*.72f,.64f*ui,{1,.24f,.3f,1},"EVOLUTION COMPLETE");
        }
    }else hud.centered(fontSmall,cx,height-bars+25*ui,.75f*ui,{.8f,.84f,.9f,1},"PREPARING THE WINNING MOMENT  /  SPACE TO SKIP");
}
