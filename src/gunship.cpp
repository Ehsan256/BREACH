#include "game.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
bool finitePoint(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length(v)<100000;}
std::string callSign(const std::string& name){std::string out;for(unsigned char c:name)if(c>=32&&c<127&&out.size()<24)out+=(char)c;return out.empty()?"PLAYER":out;}
std::string command(int epoch,int life,int request,int op,int flight,Vec3 p={}) {
    std::ostringstream s;s<<std::fixed<<std::setprecision(4)<<"GR "<<epoch<<' '<<life<<' '<<request<<' '<<op<<' '<<flight<<' '<<p.x<<' '<<p.y<<' '<<p.z;return s.str();
}
void rememberUsage(GunshipState& state,int owner,int life,int remaining) {
    auto& use=state.usage[owner];
    if(life<use.life)return;
    if(life>use.life){use.life=life;use.used=0;}
    // A reordered acknowledgement or flight snapshot can consume inventory,
    // but only an actual new life may restore it.
    use.used=std::max(use.used,GUNSHIP_SORTIES-clampInt(remaining,0,GUNSHIP_SORTIES));
}
bool releasesPending(const AirSupport& air,const GunshipFlight& f){
    if(f.destroyed)return false;
    for(const auto& s:air.strikes)if(s.planned&&s.owner==f.owner&&s.flight==f.id)
        for(int i=0;i<AIR_BOMB_COUNT;i++)if(s.bombs[i].valid&&!(s.cancelMask&(1<<i))&&f.age<s.flightAge+s.bombs[i].releaseAt)return true;
    return false;
}
constexpr float ORBIT_RADIUS=64.f,ORBIT_RATE=.22f;
}

int gunshipRemaining(const GunshipState& state,int owner,int life) {
    if(owner<=0||life<=0||state.disabled.count(owner))return 0;
    const auto it=state.usage.find(owner);
    if(it==state.usage.end()||it->second.life<life)return GUNSHIP_SORTIES;
    if(it->second.life>life)return 0;
    return clampInt(GUNSHIP_SORTIES-it->second.used,0,GUNSHIP_SORTIES);
}
Vec3 gunshipPlanePosition(const GunshipFlight& f) {
    const float a=f.age*ORBIT_RATE+(f.owner%8)*.785398f;
    Vec3 p=f.center+Vec3(std::cos(a)*ORBIT_RADIUS,f.altitude,std::sin(a)*ORBIT_RADIUS);
    if(f.destroyed)p+=Vec3(-std::sin(a),0,std::cos(a))*f.depart*18-Vec3(0,f.depart*8+f.depart*f.depart*7,0);
    else if(!f.active)p+=Vec3(-std::sin(a),.22f,std::cos(a))*f.depart*24;
    return p;
}
float gunshipPlaneYaw(const GunshipFlight& f){return PI-f.age*ORBIT_RATE-(f.owner%8)*.785398f+(f.destroyed?f.depart*.20f:0);}
Mat4 gunshipPlaneTransform(const GunshipFlight& f){const float crash=f.destroyed?f.depart:0;return Mat4::translation(gunshipPlanePosition(f))*Mat4::rotationY(gunshipPlaneYaw(f))*Mat4::rotationX(-std::min(1.f,crash*.30f))*Mat4::rotationZ(-.09f-crash*.72f);}
Vec3 gunshipPlaneVelocity(const GunshipFlight& f){const float a=f.age*ORBIT_RATE+(f.owner%8)*.785398f;return Vec3(-std::sin(a),0,std::cos(a))*(ORBIT_RADIUS*ORBIT_RATE);}
Vec3 gunshipBombRelease(const GunshipFlight& f,int index){return gunshipPlaneTransform(f).transformPoint({index%2?1.f:-1.f,-2.8f,1.5f});}
Vec3 gunshipColor(int slot) {
    static const Vec3 colors[]={{.16f,.70f,1},{1,.40f,.12f},{.42f,.90f,.24f},{.94f,.25f,.68f},{1,.82f,.17f},{.56f,.40f,1},{.12f,.90f,.80f},{.94f,.94f,.92f}};
    return colors[clampInt(slot,0,NET_MAX_PLAYERS-1)];
}
int Game::gunshipLocalId() const {return net.active()?net.myId():pvpOn()?pvpLocalId():1;}
bool Game::gunshipAvailable() const {return airAvailable()&&!pvpEvolutionOn();}
bool Game::gunshipBroken(int owner) const {return gunship.disabled.count(owner)!=0;}
const GunshipFlight* Game::gunshipLocalFlight() const {
    auto it=gunship.flights.find(gunshipLocalId());return it==gunship.flights.end()?nullptr:&it->second;
}
bool Game::gunshipOperator(int id) const {
    auto it=gunship.flights.find(id);
    if(it==gunship.flights.end()||!it->second.active||it->second.destroyed||it->second.health<=0||gunshipBroken(id)||!gunshipAvailable()||it->second.life!=airLife(id))return false;
    if(pvpOn()){const auto* p=pvpm.find(id);return p&&p->present&&p->alive&&p->health>0;}
    if(gameMode==MODE_EXTRACTION&&!extractionActive(id))return false;
    if(net.active()){const auto* p=net.findById(id);return p&&p->alive&&p->health>0;}
    return id==gunshipLocalId()&&player.health>0&&(state==ST_PLAY||state==ST_PAUSE);
}
bool Game::gunshipActive() const {return !gunship.exitPending&&player.health>0&&(state==ST_PLAY||state==ST_PAUSE)&&gunshipOperator(gunshipLocalId());}
void Game::gunshipReset() {
    for(auto& p:net.players())p.gunshipLocked=false;
    antiAirReset();
    gunship=GunshipState();
}
bool Game::gunshipDamage(int attacker,int owner,int flight,float damage) {
    if((net.active()&&!net.isHost())||attacker<=0||attacker==owner||!std::isfinite(damage)||damage<=0||damage>1000)return false;
    auto it=gunship.flights.find(owner);
    if(it==gunship.flights.end())return false;
    auto& f=it->second;
    if(f.id!=flight||f.destroyed||f.health<=0||(!f.active&&f.depart>=5))return false;
    f.health=std::max(0.f,f.health-damage);f.damageFlash=1;
    if(f.health<=0) {
        f.destroyed=true;f.shots=0;f.remaining=0;f.lockCount=f.incoming=0;gunship.disabled.insert(owner);
        rememberUsage(gunship,owner,std::max(f.life,airLife(owner)),0);
        if(f.active)gunshipEnd(owner);else f.depart=0;
        if(auto* p=net.findById(owner))p->gunshipLocked=false;
        if(owner==gunshipLocalId()) {
            gunship.charges=0;gunship.pending=0;gunship.pendingT=0;gunship.exitPending=false;gunship.blockFire=true;
            gunship.link=0;aiming=adsLatch=false;mousePressed[0]=false;wheelQueue=0;
        }
        addFeed("C130 / "+f.name+" / AIRCRAFT DESTROYED",{1,.35f,.18f});
        if(owner==gunshipLocalId())addFeed("C130 / LOST FOR THE REST OF THIS MATCH",{1,.35f,.18f});
        audio.playAt(SND_EXPLOSION,gunshipPlanePosition(f),cameraPos(),cameraRight(),1,.65f);
    }
    gunshipSync(true);return true;
}
bool Game::gunshipBegin(int owner,int life,int request) {
    if(net.isHost()&&!throwEpoch)throwReset();
    if(!gunshipAvailable()||(net.active()&&!net.isHost())||owner<=0||life<=0||life!=airLife(owner)||request<=0||request>10000000||antiAirOperator(owner)||(owner==gunshipLocalId()&&antiAirHandsBusy()))return false;
    const int available=gunshipRemaining(gunship,owner,life);
    if(!available)return false;
    if(auto old=gunship.flights.find(owner);old!=gunship.flights.end()&&
       ((old->second.life==life&&old->second.active)||releasesPending(air,old->second)||request<=old->second.request))return false;
    if(gunship.flights.size()>=NET_MAX_PLAYERS&&!gunship.flights.count(owner))return false;
    GunshipFlight f;f.owner=owner;f.life=life;f.request=request;f.name=callSign(playerName);
    if(pvpOn()) {
        const auto* p=pvpm.find(owner);if(!p||!p->present||!p->alive||p->health<=0)return false;
        f.body=p->pos;f.team=p->team;f.name=callSign(p->name);
    } else if(net.active()) {
        const auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0)return false;
        f.body={p->x,p->y,p->z};f.team=p->team;f.name=callSign(p->name);
    } else if(player.health<=0||state!=ST_PLAY)return false;
    if(gameMode==MODE_EXTRACTION&&!extractionActive(owner))return false;
    if(owner==gunshipLocalId()) {
        if(!player.onGround||player.mantleT>0||katanaDashT>0||throwTimer>0||meleeTimer>0)return false;
        f.body=player.pos;f.bodyYaw=player.yaw;
    } else if(const auto* p=net.findById(owner))f.bodyYaw=p->yaw;
    const float floor=groundHeightAt(f.body.x,f.body.z,.3f,f.body.y+.3f,.6f);
    if(!finitePoint(f.body)||std::fabs(f.body.y-floor)>.65f)return false;
    f.center={bounds.cx(),0,bounds.cz()};f.altitude=std::max(80.f,.60f*std::max(bounds.width(),bounds.depth()))+std::max(0.f,f.body.y);
    auto color=gunship.colors.find(owner);
    if(color==gunship.colors.end()) {
        bool used[NET_MAX_PLAYERS]={};
        for(auto it=gunship.colors.begin();it!=gunship.colors.end();) {
            if(net.active()&&!net.findById(it->first)){it=gunship.colors.erase(it);continue;}
            used[clampInt(it->second,0,NET_MAX_PLAYERS-1)]=true;++it;
        }
        int slot=0;while(slot<NET_MAX_PLAYERS&&used[slot])slot++;
        if(slot>=NET_MAX_PLAYERS)return false;
        gunship.colors[owner]=slot;f.colorSlot=slot;
    } else f.colorSlot=color->second;
    if(!openKit()&&!streakConsume(owner,armory::SS_GUNSHIP))return false;
    f.id=throwNext++;f.remaining=available-1;rememberUsage(gunship,owner,life,f.remaining);
    gunship.flights[owner]=f;gunship.wasNetwork=net.active();
    if(auto* p=net.findById(owner)){p->gunshipLocked=true;p->presentation.flags=WP_CROUCH;p->pitch=-.55f;}
    if(owner==gunshipLocalId()) {
        gunship.request=std::max(gunship.request,request);gunship.charges=f.remaining;gunship.localLife=life;gunship.link=0;gunship.exitPending=false;gunship.zoom=0;
        Vec3 d=(gameMode==MODE_EXTRACTION?f.body:f.center)-gunshipPlanePosition(f);gunship.yaw=std::atan2(-d.x,-d.z);gunship.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
        cancelReload();actQueue=ActionQueue();aiming=adsLatch=cooking=false;cookT=0;katanaDashT=0;katanaDashHits.clear();updateRevive(0);
        wpnMenuOpen=wpnMenuSticky=false;vm.inspectT=0;player.vel={};
        audio.play(SND_UI,.55f,.1f,.75f);addFeed("C130 LINK / TWO STRIKES / FRIENDLY FIRE",{1,.5f,.30f});
    }
    gunshipSync(true);return true;
}
void Game::gunshipLaunch() {
    if(!gunshipAvailable()||gunshipOperator(gunshipLocalId())||gunship.exitPending||gunship.pending||antiAirHandsBusy()||state!=ST_PLAY||player.health<=0)return;
    if(gunshipBroken(gunshipLocalId())){audio.play(SND_EMPTY,.4f);addFeed("C130 / DESTROYED UNTIL MATCH RESTART",{1,.35f,.18f});return;}
    if(grenadeCount(GT_GUNSHIP)<=0)return;
    if(!player.onGround||player.mantleT>0||katanaDashT>0||throwTimer>0||meleeTimer>0){addFeed("C130 / STAND ON SOLID GROUND TO LINK",{1,.7f,.3f});return;}
    const int request=++gunship.request;
    if(net.active()&&!net.isHost()) {
        gunship.pending=request;gunship.pendingT=0;
        net.sendThrowable(command(throwEpoch,airLife(gunshipLocalId()),request,0,0),true);
        addFeed("C130 / CONNECTING",{.65f,.85f,1});
    } else gunshipBegin(gunshipLocalId(),airLife(gunshipLocalId()),request);
}
void Game::gunshipEnd(int owner) {
    auto it=gunship.flights.find(owner);if(it==gunship.flights.end()||!it->second.active)return;
    it->second.active=false;it->second.depart=0;
    if(auto* p=net.findById(owner))p->gunshipLocked=false;
    if(owner==gunshipLocalId()) {
        gunship.link=0;gunship.blockFire=true;gunship.fireHeld=mouseDown[0];gunship.exitPending=false;aiming=adsLatch=false;
        mousePressed[0]=false;wheelQueue=0;player.vel={};
    }
    if(!net.active()||net.isHost())gunshipSync(true);
}
void Game::gunshipExit() {
    const auto* f=gunshipLocalFlight();if(!f||!f->active)return;
    if(net.active()&&!net.isHost()) {
        if(!gunship.exitPending)net.sendThrowable(command(throwEpoch,f->life,++gunship.request,2,f->id),true);
        gunship.exitPending=true;gunship.pendingT=0;
    } else gunshipEnd(gunshipLocalId());
    // Swallow the exit click/key so it cannot also select/fire a ground weapon.
    gunship.blockFire=true;gunship.fireHeld=mouseDown[0];mousePressed[0]=false;wheelQueue=0;
    audio.play(SND_UI,.4f,0,.7f);
}
bool Game::gunshipStrike(int owner,int life,int flight,int request,const Vec3& target) {
    if((net.active()&&!net.isHost())||!gunshipOperator(owner)||!finitePoint(target)||request<=0||request>10000000)return false;
    auto& f=gunship.flights.at(owner);
    if(f.life!=life||f.id!=flight||f.shots<=0||f.age<GUNSHIP_LINK_TIME||f.cooldown>0||request<=f.request||air.strikes.size()>=32)return false;
    if(target.x<bounds.minX||target.x>bounds.maxX||target.z<bounds.minZ||target.z>bounds.maxZ)return false;
    if(!palaceAirTarget(target))return false;
    const Vec3 plane=gunshipPlanePosition(f)+Vec3(0,-3,0),delta=target-plane;
    if(delta.y>=-5||length(delta)>500)return false;
    float hit;Vec3 normal;
    // The target must be on a real visible surface, never inside a room or below a roof.
    if(!airRay(target+Vec3(0,1,0),{0,-1,0},2,hit,normal)||std::fabs(hit-1)>.8f||normal.y<.3f)return false;
    if(airRay(plane,normalize(delta),length(delta),hit,normal)&&hit<length(delta)-.8f)return false;
    AirStrike s;s.id=throwNext++;s.owner=owner;s.life=life;s.team=f.team;s.name=f.name;s.pos=target;s.ww2=worldWarOn();s.gunship=true;
    if(!airPrepareStrike(s,f))return false;
    air.strikes.push_back(s);throwDead[s.id]|=8;
    f.request=request;f.shots--;f.cooldown=GUNSHIP_SHOT_DELAY;
    if(owner==gunshipLocalId())gunship.request=std::max(gunship.request,request);
    audio.playAt(SND_WAVE_START,target,cameraPos(),cameraRight(),.65f,.8f);
    addFeed("C130 / "+f.name+" / RED SMOKE / CLEAR THE AREA",{1,.30f,.18f});
    if(net.active())airSync(true);
    if(!f.shots)gunshipEnd(owner);else gunshipSync(true);
    return true;
}
void Game::gunshipFire() {
    const auto* f=gunshipLocalFlight();if(!gunshipActive()||!f||f->cooldown>0||gunship.link<GUNSHIP_LINK_TIME||gunship.pending)return;
    Vec3 target;if(!gunshipTarget(target)){audio.play(SND_UI_HOVER,.25f);return;}
    const int request=++gunship.request;
    if(net.active()&&!net.isHost()) {
        gunship.pending=request;gunship.pendingT=0;
        net.sendThrowable(command(throwEpoch,f->life,request,1,f->id,target),true);
    } else gunshipStrike(f->owner,f->life,f->id,request,target);
}

Vec3 Game::gunshipCameraPos() const {const auto* f=gunshipLocalFlight();return f?gunshipPlanePosition(*f)+Vec3(0,-3,0):cameraPos();}
Vec3 Game::gunshipCameraForward() const {return {-std::sin(gunship.yaw)*std::cos(gunship.pitch),std::sin(gunship.pitch),-std::cos(gunship.yaw)*std::cos(gunship.pitch)};}
Vec3 Game::gunshipCameraRight() const {return normalize(cross(gunshipCameraForward(),Vec3(0,1,0)));}
float Game::gunshipFov() const {return lerpf(56.f,20.f,clampf(gunship.zoom,0,1));}
bool Game::gunshipTarget(Vec3& target) const {
    if(!gunshipActive())return false;
    float hit;Vec3 normal;Vec3 eye=gunshipCameraPos(),fwd=gunshipCameraForward();
    if(!airRay(eye,fwd,500,hit,normal)||normal.y<.3f)return false;
    target=eye+fwd*hit+Vec3(0,.12f,0);
    return palaceAirTarget(target)&&target.x>=bounds.minX&&target.x<=bounds.maxX&&target.z>=bounds.minZ&&target.z<=bounds.maxZ;
}
void Game::gunshipUpdate(float dt) {
    if(!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.1f);
    if(state==ST_PAUSE&&!net.active())return;
    const bool authority=!net.active()||net.isHost();
    const int me=gunshipLocalId(),life=airLife(me);
    if(life!=gunship.localLife) {
        gunship.localLife=life;gunship.pending=0;gunship.pendingT=0;gunship.exitPending=false;
        gunship.charges=gunshipAvailable()?gunshipRemaining(gunship,me,life):0;
    }
    if(!mouseDown[0])gunship.blockFire=false;
    gunship.syncT+=dt;
    for(auto& pair:gunship.flights) {
        auto& f=pair.second;
        f.damageFlash=std::max(0.f,f.damageFlash-dt*2);
        if(f.active) {
            f.age=std::min(GUNSHIP_DURATION,f.age+dt);f.cooldown=std::max(0.f,f.cooldown-dt);
            if((authority&&(!gunshipOperator(f.owner)||f.age>=GUNSHIP_DURATION||state==ST_MENU||(gunship.wasNetwork&&!net.active())))||(!authority&&(f.age>=GUNSHIP_DURATION||!net.findById(f.owner))))gunshipEnd(f.owner);   // the host's end notice is refused once the pilot has left the roster
            if(authority&&f.active) {
                if(auto* p=net.findById(f.owner)){p->gunshipLocked=true;p->x=f.body.x;p->y=f.body.y;p->z=f.body.z;p->yaw=f.bodyYaw;p->pitch=-.55f;p->presentation.flags=WP_CROUCH;}
                if(pvpOn())if(auto* p=pvpm.find(f.owner))p->pos=f.body;
            }
        } else if(releasesPending(air,f)){f.age=std::min(GUNSHIP_DURATION+2.f,f.age+dt);f.depart=0;}
        else f.depart=std::min(6.f,f.depart+dt);
    }
    // Disconnected roster IDs cannot accumulate flights forever. Old packets
    // cannot recreate them: GS accepts only current authenticated roster IDs.
    for(auto it=gunship.flights.begin();it!=gunship.flights.end();) {
        if(!it->second.active&&it->second.depart>=5&&net.active()&&!net.findById(it->first)) {
            gunship.usage.erase(it->first);gunship.lastRequest.erase(it->first);gunship.colors.erase(it->first);it=gunship.flights.erase(it);
        } else ++it;
    }
    if(gunship.pending||gunship.exitPending) {
        gunship.pendingT+=dt;
        if(gunship.pendingT>3) {
            gunship.pending=0;gunship.pendingT=0;
            if(gunship.exitPending){gunship.exitPending=false;gunshipExit();}
            else addFeed("C130 / LINK REQUEST TIMED OUT",{1,.65f,.3f});
        }
    }
    // An acknowledged departure must not leave the player's input latched.
    if(const auto* f=gunshipLocalFlight();f&&!f->active)gunship.exitPending=false;
    if(gunshipActive()) {
        gunship.link=std::min(GUNSHIP_LINK_TIME,gunship.link+dt);
        if(state==ST_PLAY) {
            const float sens=.0022f*g_set.sens*(gunshipFov()/56.f);
            gunship.yaw-=mouseDX*sens;gunship.pitch=clampf(gunship.pitch-mouseDY*sens*(g_set.invertY?-1:1),-1.48f,-.40f);
            mouseDX=mouseDY=0;
            if(wheelQueue){gunship.zoom=clampf(gunship.zoom+wheelQueue*.2f,0,1);wheelQueue=0;}
            if(mousePressed[1])gunship.zoom=gunship.zoom>.5f?0:1;
            if(actPressed(ACT_GRENADE_TYPE)) {gunshipExit();pressed[g_set.key[ACT_GRENADE_TYPE]]=false;}
            else if(mouseDown[0]&&!gunship.fireHeld)gunshipFire();
        }
    }
    gunship.fireHeld=mouseDown[0];
    if(authority&&net.active())gunshipSync(false);
}
void Game::gunshipSync(bool reliable) {
    if(!net.active()||!net.isHost()||(!reliable&&gunship.syncT<.25f))return;
    gunship.syncT=0;
    for(auto& pair:gunship.flights) {
        auto& f=pair.second;if(!f.active&&f.depart>=6&&!f.destroyed&&!reliable)continue;f.seq++;
        std::ostringstream s;s<<std::fixed<<std::setprecision(4)<<"GS "<<throwEpoch<<' '<<f.owner<<' '<<f.life<<' '<<f.id<<' '<<f.seq<<' '<<f.request<<' '<<(f.active?1:0)<<' '<<f.shots<<' '<<f.age<<' '<<f.body.x<<' '<<f.body.y<<' '<<f.body.z<<' '<<f.bodyYaw<<' '<<f.center.x<<' '<<f.center.y<<' '<<f.center.z<<' '<<f.altitude<<' '<<std::quoted(f.name)<<' '<<f.team<<' '<<f.depart<<' '<<f.remaining;
        s<<' '<<f.health<<' '<<(f.destroyed?1:0)<<' '<<f.colorSlot<<' '<<f.lockCount<<' '<<f.incoming<<' '<<f.damageFlash;
        net.sendThrowable(s.str(),reliable);
    }
}
bool Game::gunshipRead(int sender,const std::string& line) {
    if(!net.active()||line.size()>400)return false;
    std::istringstream in(line);std::string tag,extra;int epoch;
    if(!(in>>tag>>epoch)||epoch!=throwEpoch)return false;
    if(tag=="GR"&&net.isHost()) {
        int life,request,op,id;Vec3 target;
        if(!(in>>life>>request>>op>>id>>target.x>>target.y>>target.z)||in>>extra||!net.findById(sender)||request<=0||request>10000000||op<0||op>2||!finitePoint(target))return false;
        bool accepted=false;
        if(request>gunship.lastRequest[sender]&&life==airLife(sender)) {
            gunship.lastRequest[sender]=request;
            if(op==0)accepted=gunshipBegin(sender,life,request);
            else if(op==1)accepted=gunshipStrike(sender,life,id,request,target);
            else {auto f=gunship.flights.find(sender);if(f!=gunship.flights.end()&&f->second.id==id&&f->second.life==life){gunshipEnd(sender);accepted=true;}}
        }
        int remaining=gunshipAvailable()?gunshipRemaining(gunship,sender,airLife(sender)):0;
        net.sendThrowable("GA "+std::to_string(throwEpoch)+" "+std::to_string(life)+" "+std::to_string(request)+" "+std::to_string(remaining)+" "+std::to_string(accepted?1:0),true,sender);
        return accepted;
    }
    if(net.isHost()||sender!=0)return false;
    if(tag=="GA") {
        int life,request,remaining,accepted;
        if(!(in>>life>>request>>remaining>>accepted)||in>>extra||life!=airLife(gunshipLocalId())||request<=0||request!=gunship.pending||remaining<0||remaining>GUNSHIP_SORTIES||(accepted!=0&&accepted!=1))return false;
        rememberUsage(gunship,gunshipLocalId(),life,remaining);
        gunship.charges=gunshipRemaining(gunship,gunshipLocalId(),life);gunship.pending=0;gunship.pendingT=0;
        if(!accepted)addFeed("C130 / COMMAND REJECTED / CHECK TARGET",{1,.6f,.3f});
        return true;
    }
    if(tag!="GS")return false;
    GunshipFlight f;int active,destroyed;
    if(!(in>>f.owner>>f.life>>f.id>>f.seq>>f.request>>active>>f.shots>>f.age>>f.body.x>>f.body.y>>f.body.z>>f.bodyYaw>>f.center.x>>f.center.y>>f.center.z>>f.altitude>>std::quoted(f.name)>>f.team>>f.depart>>f.remaining>>f.health>>destroyed>>f.colorSlot>>f.lockCount>>f.incoming>>f.damageFlash)||in>>extra)return false;
    if(f.owner<=0||f.life<=0||f.life>10000000||f.id<=0||f.id>10000000||f.seq<=0||f.request<=0||f.request>10000000||(active!=0&&active!=1)||f.shots<0||f.shots>GUNSHIP_STRIKES||(active&&!f.shots)||f.remaining<0||f.remaining>=GUNSHIP_SORTIES||!finitePoint(f.body)||!finitePoint(f.center)||!std::isfinite(f.age+f.altitude+f.depart+f.bodyYaw)||f.age<0||f.age>GUNSHIP_DURATION+(active?0.f:2.f)||f.depart<0||f.depart>6||f.altitude<40||f.altitude>1000||f.team< -1||f.team>1||f.name!=callSign(f.name))return false;
    if(!std::isfinite(f.health+f.damageFlash)||f.health<0||f.health>GUNSHIP_HEALTH||(destroyed!=0&&destroyed!=1)||f.colorSlot<0||f.colorSlot>=NET_MAX_PLAYERS||f.lockCount<0||f.lockCount>NET_MAX_PLAYERS||f.incoming<0||f.incoming>64||f.damageFlash<0||f.damageFlash>1)return false;
    if((destroyed&&(active||f.health!=0||f.shots||f.remaining))||(!destroyed&&f.health<=0))return false;
    // A destroyed aircraft is a match-wide loss, including after its owner
    // respawns and for peers joining after the visible wreck has disappeared.
    if(!net.findById(f.owner)||(!destroyed&&f.life<airLife(f.owner))||(gunshipBroken(f.owner)&&!destroyed))return false;
    auto old=gunship.flights.find(f.owner);bool newFlight=old==gunship.flights.end()||f.id>old->second.id;
    const bool newlyDestroyed=destroyed&&(old==gunship.flights.end()||!old->second.destroyed);
    if(old!=gunship.flights.end()) {
        if(f.id<old->second.id||f.life<old->second.life||(!newFlight&&(f.seq<=old->second.seq||(!old->second.active&&active)||(!destroyed&&f.remaining!=old->second.remaining)||f.health>old->second.health||f.colorSlot!=old->second.colorSlot)))return false;
        if(newFlight&&f.life==old->second.life&&f.remaining>=old->second.remaining)return false;
        if(!newFlight){f.age=std::max(f.age,old->second.age);f.cooldown=old->second.shots!=f.shots?GUNSHIP_SHOT_DELAY:old->second.cooldown;}
    } else if(gunship.flights.size()>=NET_MAX_PLAYERS)return false;
    const bool wasActive=old!=gunship.flights.end()&&old->second.active;
    f.active=active!=0;f.destroyed=destroyed!=0;gunship.flights[f.owner]=f;gunship.colors[f.owner]=f.colorSlot;
    if(f.destroyed)gunship.disabled.insert(f.owner);
    rememberUsage(gunship,f.owner,f.life,f.remaining);gunship.wasNetwork=true;
    if(auto* p=net.findById(f.owner))p->gunshipLocked=f.active&&!f.destroyed;
    if(newlyDestroyed) {
        addFeed("C130 / "+f.name+" / AIRCRAFT DESTROYED",{1,.35f,.18f});
        if(f.owner==gunshipLocalId())addFeed("C130 / LOST FOR THE REST OF THIS MATCH",{1,.35f,.18f});
        if(f.depart<2)audio.playAt(SND_EXPLOSION,gunshipPlanePosition(f),cameraPos(),cameraRight(),1,.65f);
    }
    if(f.owner==gunshipLocalId()&&(f.life==airLife(f.owner)||f.destroyed)) {
        gunship.charges=gunshipRemaining(gunship,f.owner,f.life);gunship.localLife=f.life;
        if(newFlight&&f.active) {
            Vec3 d=(gameMode==MODE_EXTRACTION?f.body:f.center)-gunshipPlanePosition(f);gunship.yaw=std::atan2(-d.x,-d.z);gunship.pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
            gunship.link=0;gunship.zoom=0;gunship.exitPending=false;cancelReload();actQueue=ActionQueue();aiming=adsLatch=cooking=false;cookT=0;katanaDashT=0;katanaDashHits.clear();updateRevive(0);vm.inspectT=0;wpnMenuOpen=wpnMenuSticky=false;
            audio.play(SND_UI,.5f,0,.75f);
        }
        // Finished flights are resent for seconds (destroyed ones for the whole match): only the real end of the
        // flight may swallow the trigger, or every resend would jam the owner's ground weapon again.
        if(!f.active){gunship.exitPending=false;gunship.link=0;if(wasActive){gunship.blockFire=true;mousePressed[0]=false;}}
        if(f.request>=gunship.pending){gunship.pending=0;gunship.pendingT=0;}
    }
    return true;
}
