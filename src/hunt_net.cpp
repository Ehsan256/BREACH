#include "game.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
bool sane(const Vec3& p){return std::isfinite(p.x+p.y+p.z)&&length2(p)<100000000;}
Vec3 direction(float yaw,float pitch){return {-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};}
WeaponState loadAmmo(const HuntAmmo& a,int w){WeaponState s;s.mag=a.mag;s.reserve=a.reserve;s.reloading=a.reloading;s.rl=a.reload;return s;}
void saveAmmo(HuntAmmo& a,const WeaponState& s){a.mag=s.mag;a.reserve=s.reserve;a.reloading=s.reloading;a.reload=s.rl;}
float random01(unsigned& state){state^=state<<13;state^=state>>17;state^=state<<5;return (state&0xffffff)/16777216.f;}
}

void Game::huntNetReset(){huntNet=HuntNetRuntime();net.huntActive=false;net.huntMoveGate=nullptr;net.huntVisibility=nullptr;net.huntVoiceGate=nullptr;net.huntFilter=nullptr;}
void Game::huntBindNet(){
    net.huntActive=huntOn();
    if(!huntOn())return;
    net.huntMoveGate=[this](int id,Vec3& p,float& y,float& a,int& f){return huntMoveAccept(id,p,y,a,f);};
    net.huntVisibility=[this](int a,int b){return huntCanObserve(a,b);};
    net.huntVoiceGate=[this](int a,int b){return huntVoiceAllowed(a,b);};
    net.huntFilter=[this](int id,const std::string& line){return huntFilterMessage(id,line);};
}
bool Game::huntWeaponAllowed(int id,int weapon)const{
    if(!huntOn())return true;
    // This also validates the equipment descriptor carried by movement P
    // packets. A disguised player keeps that inventory, but cannot fire it.
    const auto* p=hunt.find(id);if(!p||p->status>HUNT_DOWNED||!p->admitted)return false;
    const auto kit=huntKit(hunt.hunter(id),p->klass);return weapon==kit.primary||weapon==kit.secondary;
}
void Game::huntWeaponReset(int id){
    if(net.active()&&!net.isHost())return;
    const auto* p=hunt.find(id);const auto* v=pvpm.find(id);if(!p||!v)return;
    const auto kit=huntKit(hunt.hunter(id),p->klass);
    HuntShooter s;auto prior=huntNet.shooters.find(id);if(prior!=huntNet.shooters.end()){s.ammoSeq=prior->second.ammoSeq;s.shotSeq=prior->second.shotSeq;s.weaponSeq=prior->second.weaponSeq;}s.life=v->life;s.selected=kit.primary;s.accepted=v->pos;s.positioned=true;s.lastMove=gameTime;
    s.ammo[kit.primary].mag=kit.primaryMag;s.ammo[kit.primary].reserve=kit.primaryReserve;
    s.ammo[kit.secondary].mag=kit.secondaryMag;s.ammo[kit.secondary].reserve=kit.secondaryReserve;
    s.grenades[0]=kit.frag;s.grenades[1]=kit.flash;s.grenades[2]=kit.smoke;
    huntNet.shooters[id]=s;huntSendAmmo(id);
}
void Game::huntAuthorityTeleport(int id,const Vec3& position){
    auto& s=huntNet.shooters[id];s.accepted=position;s.positioned=true;s.lastMove=gameTime;s.moveBudget=.15f;s.airSince=-1;
    if(const auto* p=pvpm.find(id))s.life=p->life;
    // Teleports and revives are discontinuities. Rendering an old interpolation
    // queue after the authoritative body moved leaves a shootable ghost behind.
    if(auto* peer=net.findById(id)){
        peer->motion=NetMotion();peer->motion.pos=position;
        peer->x=peer->rx=position.x;peer->y=peer->ry=position.y;peer->z=peer->rz=position.z;
    }
}
bool Game::huntConsumeGrenade(int id,int type){
    if(!huntOn())return true;
    const auto* actor=hunt.find(id);
    if(type<0||type>2||!huntCanAct(id)||!actor||actor->prop>=0||hunt.clock<actor->propChangedAt+.3f)return false;
    auto it=huntNet.shooters.find(id);if(it==huntNet.shooters.end()||it->second.grenades[type]<=0)return false;
    hunt.find(id)->classLocked=true;--it->second.grenades[type];huntEvidence(id,HUNT_NOISE_DEVICE,hunt.find(id)->pos);return true;
}
bool Game::huntAddSupply(int id,int kind){
    if(!huntOn()||(net.active()&&!net.isHost())||!huntCanAct(id))return false;
    auto* p=hunt.find(id);auto* v=pvpm.find(id);if(!p||!v||hunt.hunter(id))return false;
    if(kind==1){if(v->health>=huntMaxHealth(id))return false;p->classLocked=true;v->health=std::min(huntMaxHealth(id),v->health+35);pvpSyncVitals(id);return true;}
    auto it=huntNet.shooters.find(id);if(it==huntNet.shooters.end())return false;
    const auto kit=huntKit(false,p->klass);bool granted=false;
    for(int w:{kit.primary,kit.secondary}){
        auto& ammo=it->second.ammo[w];int amount=std::max(1,WEAPONS[w].magSize/2);
        int cap=w==kit.primary?kit.primaryReserve:kit.secondaryReserve;
        int previous=ammo.reserve;ammo.reserve=std::min(cap,ammo.reserve+amount);granted|=ammo.reserve>previous;
    }
    if(granted){p->classLocked=true;huntSendAmmo(id);}return granted;
}
void Game::huntSendAmmo(int id){
    auto it=huntNet.shooters.find(id);const auto* p=hunt.find(id);if(it==huntNet.shooters.end()||!p)return;
    auto& s=it->second;const auto kit=huntKit(hunt.hunter(id),p->klass);
    std::ostringstream out;out<<"HA "<<hunt.epoch<<' '<<id<<' '<<s.life<<' '<<++s.ammoSeq<<' '<<s.shotSeq<<' '<<s.weaponSeq;
    for(int w:{kit.primary,kit.secondary})out<<' '<<w<<' '<<s.ammo[w].mag<<' '<<s.ammo[w].reserve;
    for(int i=0;i<3;++i)out<<' '<<s.grenades[i];
    if(net.active()&&id!=pvpLocalId())net.sendHunt(out.str(),false,id);
    else for(int w:{kit.primary,kit.secondary}){weapons[w].mag=s.ammo[w].mag;weapons[w].reserve=s.ammo[w].reserve;}
}
bool Game::huntMoveAccept(int id,Vec3& proposed,float& yaw,float& pitch,int& flags){
    if(!huntOn())return true;
    auto* p=hunt.find(id);auto* v=pvpm.find(id);if(!p||!v||!sane(proposed)||!std::isfinite(yaw+pitch))return false;
    if(p->prop>=0)flags&=~WP_CROUCH;
    auto& s=huntNet.shooters[id];
    if(!s.positioned||s.life!=v->life)huntAuthorityTeleport(id,v->pos);
    const float elapsed=clampf(gameTime-s.lastMove,0,.25f);s.lastMove=gameTime;
    WeaponState equipped;const int weapon=clampInt(s.selected,0,WEAPON_COUNT-1);
    // Same table as the controller (movement.json). WP_SPRINT covers tactical sprint, so budget for the faster one.
    const LocoProfile gait=refinedMotionEnabled()?locoProfile(weapon):LocoProfile{LC_AR,5.3f,7.9f,7.9f,3.2f,2.6f};
    const float base=(p->status==HUNT_DOWNED||(flags&WP_CROUCH))?gait.crouch:(flags&WP_SPRINT)?std::max(gait.sprint,gait.tac):(flags&WP_AIM)?gait.ads:gait.walk;
    const float target=base*huntMoveScale(id)*weaponMovementMul(equipped,weapon);
    // A cancelled sprint still brakes for a few tenths of a second.
    const float speed=target+std::max(0.f,s.moveCarry-target)*std::exp(-locoTuning().friction*elapsed);
    s.moveCarry=speed;
    s.moveBudget=std::min(speed*.25f+.15f,s.moveBudget+elapsed*speed);
    Vec3 accepted=s.accepted;const Vec3 delta=proposed-accepted;
    float planar=length(Vec3(delta.x,0,delta.z));bool valid=planar<=s.moveBudget+.005f;
    if(!hunt.participant(id)||p->status==HUNT_ELIMINATED||p->status==HUNT_SPECTATOR)valid=length2(delta)<.0001f;
    if(hunt.hunter(id)&&hunt.phase==HUNT_PREPARATION){
        const auto* map=huntMapFor(mapIndex);
        valid=valid&&map&&proposed.x>=map->prisonMin.x&&proposed.x<=map->prisonMax.x&&proposed.z>=map->prisonMin.z&&proposed.z<=map->prisonMax.z&&std::fabs(proposed.y-map->prison.pos.y)<.1f;
    }
    const float radius=p->prop>=0?.53f:.36f;
    const float hull=(flags&WP_CROUCH)?1.25f:1.8f;
    if(valid){
        Vec3 swept=accepted;
        const int steps=std::max(1,(int)std::ceil(planar/.15f));
        for(int i=0;i<steps;++i){moveCircle(swept,radius,{delta.x/steps,0,delta.z/steps},hull,STEP_HEIGHT);swept.y=groundHeightAt(swept.x,swept.z,radius,swept.y,STEP_HEIGHT);}
        valid=length(Vec3(swept.x-proposed.x,0,swept.z-proposed.z))<.07f;
        float floor=groundHeightAt(proposed.x,proposed.z,radius,accepted.y,STEP_HEIGHT);
        float ceiling=ceilingHeightAt(proposed.x,proposed.z,radius,std::max(proposed.y,floor)+.05f);
        if(proposed.y>floor+.12f){
            if(s.airSince<0){s.airSince=gameTime;s.airBase=accepted.y;}
            valid=valid&&proposed.y<=std::max(s.airBase,floor)+1.4f&&gameTime-s.airSince<2.2f;
        }else s.airSince=-1;
        valid=valid&&proposed.y>=floor-.15f&&proposed.y+hull<=ceiling+.08f&&std::fabs(delta.y)<=std::max(.55f,elapsed*22+.15f);
        if(p->status==HUNT_DOWNED){flags=WP_CROUCH;valid=valid&&std::fabs(proposed.y-floor)<.2f;}
    }
    if(!valid){
        if(getenv("MW4_HUNT_NET_TRACE"))logLine("[huntmove] reject id=%d local=%d clock=%.3f elapsed=%.3f from=(%.3f,%.3f,%.3f) proposed=(%.3f,%.3f,%.3f) planar=%.3f budget=%.3f speed=%.3f flags=%d life=%d",
            id,id==pvpLocalId(),gameTime,elapsed,accepted.x,accepted.y,accepted.z,proposed.x,proposed.y,proposed.z,planar,s.moveBudget,speed,flags,v->life);
        proposed=accepted;
        if(id==pvpLocalId()){player.pos=accepted;player.vel=Vec3();}
        else {std::ostringstream out;out<<"HC "<<hunt.epoch<<' '<<id<<' '<<v->life<<' '<<++hunt.event<<' '<<accepted.x<<' '<<accepted.y<<' '<<accepted.z;net.sendHunt(out.str(),false,id);}
    }else{s.moveBudget=std::max(0.f,s.moveBudget-planar);s.accepted=proposed;}
    yaw=std::remainder(yaw,2*PI);pitch=clampf(pitch,-1.5f,1.5f);
    p->previousPos=p->pos;p->pos=proposed;p->moving=planar>.02f&&valid;p->sprinting=p->status==HUNT_ALIVE&&((flags&WP_SPRINT)||(valid&&elapsed>.001f&&planar/elapsed>std::max(5.6f,gait.walk*1.08f)*huntMoveScale(id)));
    v->pos=proposed;return true;
}
bool Game::huntCanObserve(int viewer,int subject)const{
    if(!huntOn()||viewer==subject)return true;
    const auto* a=hunt.find(viewer);const auto* b=hunt.find(subject);
    if(!a||!b||!a->connected||!b->connected)return false;
    // Dead clients receive allied poses only. A listen host necessarily owns the full simulation.
    if(a->status==HUNT_ELIMINATED||a->status==HUNT_SPECTATOR)return !hunt.hunter(subject)&&b->status==HUNT_ALIVE;
    if(!hunt.hunter(viewer)&&!hunt.hunter(subject))return true;
    if(!hunt.fighting()||b->status==HUNT_SPECTATOR||b->status==HUNT_ELIMINATED)return false;
    const float distance=length(a->pos-b->pos);if(distance>150)return false;
    const Vec3 eye=a->pos+Vec3(0,a->prop>=0?huntPropHeight(a->prop)+.12f:a->status==HUNT_DOWNED?.65f:1.6f,0);
    if(b->prop>=0){const auto box=huntPropBounds(b->prop,b->pos,b->propYaw);return lineOfSight(eye,(box.mn+box.mx)*.5f)||lineOfSight(eye,{b->pos.x,box.mx.y-.05f,b->pos.z});}
    return lineOfSight(eye,b->pos+Vec3(0,1.55f,0))||lineOfSight(eye,b->pos+Vec3(0,.75f,0));
}
bool Game::huntVoiceAllowed(int speaker,int viewer)const{
    if(!huntOn()||pvpm.over)return true;
    const auto* a=hunt.find(speaker);const auto* b=hunt.find(viewer);if(!a||!b)return false;
    const bool dead=a->status==HUNT_ELIMINATED||a->status==HUNT_SPECTATOR;
    const bool live=b->status==HUNT_ALIVE||b->status==HUNT_DOWNED;
    return !(dead&&live)&&hunt.hunter(speaker)==hunt.hunter(viewer);
}
std::string Game::huntFilterMessage(int viewer,const std::string& line)const{
    if(!huntOn())return line;
    if(line.rfind("CAM ",0)==0||line.rfind("PG ",0)==0||line.rfind("PE ",0)==0)return {};
    if(line.size()>3&&line[0]=='T'&&(line[1]=='S'||line[1]=='D')) {
        std::istringstream event(line);std::string op;int ep,throwId,owner,team,type,impact,seq,request;Vec3 at;
        if(!(event>>op>>ep>>throwId>>owner>>team>>type>>impact>>seq>>request>>at.x>>at.y>>at.z))return {};
        const auto* observer=hunt.find(viewer);
        if(!observer||(!hunt.live(viewer)&&observer->status!=HUNT_DOWNED))return {};
        if(owner!=viewer&&(length(observer->pos-at)>100||!lineOfSight(observer->pos+Vec3(0,1.5f,0),at)))return {};
    }
    std::istringstream in(line);std::string tag;int epoch,id;in>>tag>>epoch>>id;
    if(tag=="PS"){
        // PS has player, then position; only its owner needs the spawn assignment.
        int playerId=0;std::istringstream spawn(line.substr(3));spawn>>playerId;return playerId==viewer?line:std::string();
    }
    if(tag=="PH"){
        if(id!=viewer&&(hunt.hunter(viewer)||hunt.hunter(id)))return {}; // Allies share health, never a hidden attacker position.
        int life,seq;float hp,armor,x,z,damage;int head,impact;
        if(!(in>>life>>seq>>hp>>armor>>x>>z>>damage>>head>>impact))return {};
        const auto* self=hunt.find(id);if(!self)return {};
        Vec3 dir=normalize(Vec3(x-self->pos.x,0,z-self->pos.z));
        std::ostringstream out;out<<"PH "<<epoch<<' '<<id<<' '<<life<<' '<<seq<<' '<<hp<<' '<<armor<<' '<<self->pos.x+dir.x*2<<' '<<self->pos.z+dir.z*2<<' '<<damage<<' '<<head<<' '<<impact;
        return out.str();
    }
    if(tag=="PF"&&id!=viewer)return {};
    return line;
}
void Game::huntWeaponIntent(int action,int weapon){
    if(!huntOn())return;
    const auto* me=pvpm.find(pvpLocalId());if(!me)return;
    const auto* actor=hunt.find(me->id);if(!actor||actor->prop>=0||hunt.clock<actor->propChangedAt+.3f)return;
    std::ostringstream out;out<<"MI HW "<<hunt.epoch<<' '<<me->life<<' '<<++huntNet.weaponRequest<<' '<<action<<' '<<weapon;
    if(net.active()&&!net.isHost())net.sendModeInput(out.str());else huntCombatInput(me->id,out.str());
}
void Game::huntShotIntent(){
    if(!huntOn())return;
    const auto* me=pvpm.find(pvpLocalId());if(!me)return;
    const auto* actor=hunt.find(me->id);if(!actor||actor->prop>=0||hunt.clock<actor->propChangedAt+.3f)return;
    std::ostringstream out;out<<"MI HF "<<hunt.epoch<<' '<<me->life<<' '<<++huntNet.shotRequest<<' '<<curWeapon<<' '<<player.yaw+player.recoilYaw<<' '<<player.pitch+player.recoilPitch<<' '<<(aiming?1:0);
    if(net.active()&&!net.isHost()){huntNet.pendingShots.push_back({huntNet.shotRequest,curWeapon});if(huntNet.pendingShots.size()>128)huntNet.pendingShots.erase(huntNet.pendingShots.begin());net.sendModeInput(out.str());}
    else huntCombatInput(me->id,out.str());
}
void Game::huntCombatInput(int id,const std::string& line){
    if(!huntOn()||(net.active()&&!net.isHost())||pvpm.over)return;
    std::istringstream in(line);std::string mi,op,extra;int epoch,life,request;
    if(!(in>>mi>>op>>epoch>>life>>request)||mi!="MI"||epoch!=hunt.epoch||request<=0||request>10000000)return;
    auto* p=hunt.find(id);auto* v=pvpm.find(id);auto it=huntNet.shooters.find(id);
    if(!p||!v||life!=v->life||!huntCanAct(id)||it==huntNet.shooters.end())return;
    auto& s=it->second;
    const bool formLocked=p->prop>=0||hunt.clock<p->propChangedAt+.3f;
    if(formLocked&&op!="HF")return;
    if(op=="HO") {int index;if((in>>index)&&!(in>>extra))huntWorldUse(id,index,request);return;}
    if(op=="HW"){
        int action,w;if(!(in>>action>>w)||in>>extra||request<=s.weaponSeq||!huntWeaponAllowed(id,w))return;s.weaponSeq=request;
        auto& ammo=s.ammo[w];WeaponState ws=loadAmmo(ammo,w);
        if(action==1&&s.selected==w)reloadStart(ws,w);
        else if(action==2)reloadCancel(ws);
        else if(action==3){reloadCancel(ws);for(auto& a:s.ammo){a.reloading=false;a.reload=ReloadState();}s.selected=w;s.equipUntil=hunt.clock+.42f;}
        else if(action==4&&hunt.fighting()&&hunt.clock>=s.meleeAt){
            s.meleeAt=hunt.clock+.75f;
            const auto* peer=net.findById(id);float yaw=id==pvpLocalId()?player.yaw:peer?peer->yaw:0;
            Vec3 eye=p->pos+Vec3(0,1.4f,0),forward=direction(yaw,0);
            int victim=-1;float best=2.1f;
            for(const auto& b:hunt.players)if(b.id!=id&&hunt.participant(b.id)&&hunt.hunter(id)!=hunt.hunter(b.id)){
                Vec3 target=b.pos+Vec3(0,1.0f,0);
                if(b.prop>=0){const auto box=huntPropBounds(b.prop,b.pos,b.propYaw);target={clampf(eye.x,box.mn.x,box.mx.x),clampf(eye.y,box.mn.y,box.mx.y),clampf(eye.z,box.mn.z,box.mx.z)};}
                Vec3 d=target-eye;float dist=length(d);
                if(dist<best&&dot(normalize(d),forward)>.6f&&lineOfSight(eye,target)){best=dist;victim=b.id;}
            }
            if(victim>0)pvpDamage(id,victim,55,false,eye,-2);
            huntEvidence(id,HUNT_NOISE_SHOT,p->pos);
        }
        saveAmmo(ammo,ws);return;
    }
    int w,ads;float yaw,pitch;
    if(op!="HF"||!(in>>w>>yaw>>pitch>>ads)||in>>extra||request<=s.shotSeq||!std::isfinite(yaw+pitch)||std::fabs(pitch)>1.7f||std::fabs(yaw)>1000||ads<0||ads>1)return;
    s.shotSeq=request;
    // X and a predicted shot can be queued before the client receives its new
    // form. Acknowledge the well-formed request against the unchanged host ammo
    // ledger, so its prediction cannot subtract a round forever. Earlier real
    // shots remain spent; no local refill or blanket prediction reset is used.
    if(formLocked){huntSendAmmo(id);return;}
    if(!hunt.fighting()||!huntWeaponAllowed(id,w)||w!=s.selected||hunt.clock+.001f<s.fireAt||hunt.clock<s.equipUntil)return;
    auto& ammo=s.ammo[w];if(ammo.mag<=0||ammo.reloading)return;
    const auto& def=WEAPONS[w];if(def.kind!=0)return;
    p->classLocked=true;p->holdTarget=-1;p->holdLease=0;ammo.mag--;s.fireAt=hunt.clock+60.f/def.rpm;
    pvpm.noteFire(id,false,false);huntEvidence(id,HUNT_NOISE_SHOT,p->pos);
    const auto* peer=net.findById(id);bool crouch=peer&&((peer->presentation.flags&(WP_CROUCH|WP_SLIDE))||(peer->hasLoco&&peer->loco.state==Loco::Slide));
    Vec3 eye=p->pos+Vec3(0,crouch?1.05f:1.62f,0);Vec3 f=direction(yaw,pitch),right(std::cos(yaw),0,-std::sin(yaw)),up=normalize(cross(right,f));
    const bool aimingAllowed=id==pvpLocalId()?aiming:peer&&(peer->presentation.flags&WP_AIM);
    float spread=ads&&aimingAllowed?def.spreadAds:def.spreadHip;
    for(int pellet=0;pellet<std::max(1,def.pellets);++pellet){
        float a=random01(huntNet.random)*2*PI,r=std::sqrt(random01(huntNet.random))*spread;
        Vec3 ray=normalize(f+right*(std::cos(a)*r)+up*(std::sin(a)*r));
        float best=def.range,wall=0;Vec3 normal;if(rayBallistic(eye,ray,best,wall,normal))best=wall;
        float objectDistance=best+.002f;int object=huntWorldRay(eye,ray,best+.002f,objectDistance);if(object>=0)best=objectDistance;
        int victim=-1;bool head=false;
        for(const auto& b:hunt.players)if(b.id!=id&&hunt.participant(b.id)&&hunt.hunter(id)!=hunt.hunter(b.id)){
            PosedActor posed;
            if(b.prop<0&&b.status!=HUNT_DOWNED&&posedActor(b.id,posed)) {
                posed.feet=b.pos;float t=0;bool crown=false;
                if(rayActor(posed,eye,ray,best,t,crown)){best=t;victim=b.id;head=crown;object=-1;}
                continue;
            }
            const auto* bp=net.findById(b.id);bool low=b.status==HUNT_DOWNED||(bp&&(bp->presentation.flags&WP_CROUCH));
            float top=b.status==HUNT_DOWNED?.65f:low?1.25f:1.9f;
            AABB body=b.prop>=0?huntPropBounds(b.prop,b.pos,b.propYaw):AABB{b.pos+Vec3(-.36f,0,-.36f),b.pos+Vec3(.36f,top,.36f)};
            float t,exit;if(rayAABB(eye,ray,body,t,exit)&&t>=0&&t<best){best=t;victim=b.id;head=b.prop<0&&(eye+ray*t).y>b.pos.y+top-.28f;object=-1;}
        }
        if(victim>0)pvpDamage(id,victim,def.damage*weaponFalloff(def,best)*(head?def.headMul:1.f),head,eye,w);
        else if(object>=0)huntWorldHit(id,object,def.damage);
    }
}

void Game::huntNetUpdate(float dt){
    if(!huntOn())return;huntBindNet();
    if(!net.active()||net.isHost()){
        for(auto& pair:huntNet.shooters){
            auto& s=pair.second;for(int w=0;w<WEAPON_COUNT;++w)if(s.ammo[w].reloading){
                WeaponState state=loadAmmo(s.ammo[w],w);reloadAdvance(state,w,std::max(0.f,dt));saveAmmo(s.ammo[w],state);
            }
        }
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){
            if(it->line.rfind("MI U ",0)==0){huntInput(it->player,it->line);it=net.evModeIn.erase(it);}
            else if(it->line.rfind("MI H",0)==0){huntCombatInput(it->player,it->line);it=net.evModeIn.erase(it);}
            else if(it->line.rfind("MI L ",0)==0||it->line.rfind("MI PD ",0)==0||it->line.rfind("MI GR ",0)==0||it->line.rfind("MI EV ",0)==0||it->line.rfind("MI MD ",0)==0||it->line.rfind("MI EM ",0)==0)++it; // lobby + Phase 5/6/7 consumers run later
            else it=net.evModeIn.erase(it);
        }
        huntNet.noise-=dt;if(huntNet.noise<=0){huntNet.noise=.65f;for(const auto& p:hunt.players)if(hunt.live(p.id)&&p.moving&&p.sprinting)huntEvidence(p.id,HUNT_NOISE_SPRINT,p.pos);}
        huntNet.sync-=dt;if(huntNet.sync<=0){huntNet.sync=.1f;for(const auto& pair:huntNet.shooters)huntSendAmmo(pair.first);}
    }else{
        std::vector<std::string> future;
        for(const auto& line:net.evHunt){
            std::istringstream header(line);std::string tag;int pendingEpoch=0;
            if((header>>tag>>pendingEpoch)&&pendingEpoch>hunt.epoch){if(future.size()<128)future.push_back(line);continue;}
            if(line.rfind("HU ",0)==0||line.rfind("HT ",0)==0||line.rfind("HR ",0)==0||line.rfind("HK ",0)==0){huntReceive(line.c_str());continue;}
            if((line.rfind("HW ",0)==0||line.rfind("HJ ",0)==0)){huntWorldRead(0,line);continue;}
            std::istringstream in(line);std::string op,extra;int epoch,id,life;
            if(!(in>>op>>epoch>>id>>life)||epoch!=hunt.epoch||id!=pvpLocalId())continue;
            const auto* me=pvpm.find(id);if(!me||life!=me->life)continue;
            if(op=="HC") {
                // A roster snapshot can announce a life before its reliable HT
                // grant. Corrections cannot acknowledge that unapplied life or
                // suppress its grant by advancing the shared event sequence.
                const auto* owner=net.findById(id);
                if(pvpAppliedLife!=life||!owner||owner->pvpLife!=life)continue;
                Vec3 p;int sequence;
                if((in>>sequence>>p.x>>p.y>>p.z)&&!(in>>extra)&&sequence>hunt.teleportSeen&&sane(p)){hunt.teleportSeen=sequence;player.pos=p;player.vel=Vec3();if(auto* own=pvpm.find(id))own->pos=p;if(auto* own=hunt.find(id))own->pos=p;}
                continue;
            }
            if(op!="HA")continue;
            int seq,ack,wa,w[2],mag[2],reserve[2],gren[3];
            if(!(in>>seq>>ack>>wa>>w[0]>>mag[0]>>reserve[0]>>w[1]>>mag[1]>>reserve[1]>>gren[0]>>gren[1]>>gren[2])||in>>extra||seq<=huntNet.seenAmmo)continue;
            bool valid=true;for(int i=0;i<2;++i)valid=valid&&w[i]>=0&&w[i]<WEAPON_COUNT&&mag[i]>=0&&mag[i]<=200&&reserve[i]>=0&&reserve[i]<=600;
            for(int i=0;i<3;++i)valid=valid&&gren[i]>=0&&gren[i]<=6;
            if(!valid)continue;huntNet.seenAmmo=seq;grenades=gren[0];flashGren=gren[1];smokeGren=gren[2];
            auto& pending=huntNet.pendingShots;pending.erase(std::remove_if(pending.begin(),pending.end(),[&](const auto& item){return item.first<=ack;}),pending.end());
            for(int i=0;i<2;++i){int unacked=0;for(const auto& shot:pending)if(shot.second==w[i])++unacked;weapons[w[i]].mag=std::max(0,mag[i]-unacked);weapons[w[i]].reserve=reserve[i];}
        }
        net.evHunt.swap(future);
        for(auto& person:hunt.players){if(person.id==pvpLocalId())person.pos=player.pos;else if(const auto* peer=net.findById(person.id)){if(peer->huntVisible)person.pos={peer->x,peer->y,peer->z};else person.pos={};}}
    }
    for(auto& p:net.players())if(!p.local){if(net.isHost())p.huntVisible=huntCanObserve(pvpLocalId(),p.id);else if(netSnapshotAge(p.huntSeen)>.6f)p.huntVisible=false;}
}

int huntAimedPropKind(int map,const Vec3& eye,const Vec3& dir,float maxDist){
    // Aim-to-copy: nearest authored prop fixture under the crosshair.
    // -1 = X rolls a random disguise (or returns to human).
    int best=-1;float bestT=maxDist;
    for(const auto& f:huntFixtures(map)){
        if(f.kind<HD_CRATE||!huntPropValid(map,f.kind))continue;
        float t0,t1;if(!rayAABB(eye,dir,huntFixtureBounds(f),t0,t1))continue;
        if(t0>.1f&&t0<bestT){bestT=t0;best=f.kind;}
    }
    return best;
}
void Game::huntLocalControls(float dt){
    if(!huntOn())return;
    const int id=pvpLocalId();const auto* p=hunt.find(id);
    vm.handling.context.heavy=hunt.hunter(id)?1.f:0.f;
    vm.handling.context.downed=p&&p->status==HUNT_DOWNED?1.f:0.f;
    vm.handling.context.aid=p&&p->holdTarget>0?1.f:0.f;
    vm.handling.context.device=clampf((huntNet.deviceUntil-hunt.clock)*3,0,1);
    if(!p||!p->admitted||pvpm.over)return;
    if(p->status==HUNT_DOWNED){player.crouched=true;player.sprinting=false;aiming=false;}
    if(!huntCanAct(id))return;
    if(!hunt.propPanic&&hunt.phase==HUNT_PREPARATION&&!hunt.hunter(id))for(int klass=0;klass<HUNT_CLASS_COUNT;++klass)if(pressed[VK_F1+klass])huntSendInput(HUNT_SELECT_CLASS,klass);
    // Hunt replaces portable thermal and the legacy Hunter powers with E scan.
    const bool hunter=hunt.hunter(id);
    if(hunter&&pressed['E']){huntSendInput(HUNT_SCAN);huntNet.deviceUntil=hunt.clock+.75f;pressed['E']=false;}
    if(!hunter&&pressed['X']){
        float wall=6.f;Vec3 normal;const Vec3 eye=cameraPos(),dir=cameraForward(false);
        if(rayWorld(eye,dir,6.f,wall,normal))wall=std::max(0.f,wall-.02f);else wall=6.f;
        huntSendInput(HUNT_DISGUISE,huntAimedPropKind(mapIndex,eye,dir,wall));   // aim at an object to copy it; aim at nothing for random/human
    }
    if(!hunter&&p->prop<0&&!hunt.propPanic){   // no class ability / heal / interact in Prop Panic
        if(pressed['Q']){huntSendInput(HUNT_CLASS_ABILITY);huntNet.deviceUntil=hunt.clock+.75f;}
        if(pressed['H']){int target=-1;float nearest=hunt.rules.reviveRange;for(const auto& ally:hunt.players)if(ally.id!=id&&!hunt.hunter(ally.id)&&ally.status==HUNT_ALIVE){Vec3 delta=ally.pos-player.pos;float distance=length(delta);if(distance<nearest&&dot(normalize(delta),cameraForward(false))>.55f){nearest=distance;target=ally.id;}}huntSendInput(HUNT_HEAL,target);}
        if(pressed['E'])huntWorldUseNearby();
    }
    for(int key:{'Q','Z','X','H'})pressed[key]=false;
    if(hunter)pressed['C']=false;
    int target=-1;float nearest=hunt.rules.reviveRange;
    if(keys['F']&&!hunter&&p->prop<0&&!hunt.propPanic)for(const auto& b:hunt.players)if(b.id!=id&&!hunt.hunter(b.id)&&b.status==HUNT_DOWNED&&b.connected){float d=length(b.pos-player.pos);if(d<nearest&&lineOfSight(player.pos+Vec3(0,.8f,0),b.pos+Vec3(0,.5f,0))){target=b.id;nearest=d;}}
    if(target>0)pressed['F']=false; // Rescue shares F with the flashlight; consume it on every valid rescue frame.
    huntNet.lease-=dt;
    if(huntNet.lease<=0){
        huntNet.lease=.1f;
        if(target>0)huntSendInput(HUNT_HOLD_REVIVE,target);
        else if(p->holdTarget>0)huntSendInput(HUNT_CANCEL_HOLD);
    }
}
void Game::huntSpectate(float){
    prt.kc.active=false;prt.kcPending.clear();prt.camOn=true;prt.spec.free=false;
    std::vector<int> targets;for(const auto& p:hunt.players)if(p.connected&&p.status==HUNT_ALIVE&&!hunt.hunter(p.id)&&p.id!=pvpLocalId())targets.push_back(p.id);
    if(pressed['Q'])prt.spec.target=prog::specCycle(targets,prt.spec.target,-1);
    if(pressed['E'])prt.spec.target=prog::specCycle(targets,prt.spec.target,1);
    if(std::find(targets.begin(),targets.end(),prt.spec.target)==targets.end())prt.spec.target=targets.empty()?-1:targets.front();
    // Authoritative bodies first: bot props (solo) and LAN props the hunter
    // may not observe have no usable net peer pose, which used to drop the
    // spectate camera to y=-100. Peer pose only refines yaw/pitch when fresh.
    const auto* body=hunt.find(prt.spec.target);
    const auto* vital=pvpm.find(prt.spec.target);
    if(body||vital){
        const Vec3 at=body?body->pos:vital->pos;
        const float eye=body&&body->prop>=0?huntPropHeight(body->prop)+.45f:1.6f;
        prt.camX=at.x;prt.camY=at.y+eye;prt.camZ=at.z;
        prt.camYaw=body&&body->prop>=0?body->propYaw:0;prt.camPitch=0;
        if(const auto* peer=net.findById(prt.spec.target);peer&&peer->huntVisible){
            prt.camX=peer->rx;prt.camY=peer->ry+eye;prt.camZ=peer->rz;prt.camYaw=peer->rYaw;prt.camPitch=peer->pitch;
        }
    }else{   // nobody left to watch: hold over the arena, never under the world
        const HuntMap* map=huntMapFor(mapIndex);
        const Vec3 at=map?map->release.pos:player.pos;
        prt.camX=at.x;prt.camY=at.y+6.f;prt.camZ=at.z;prt.camYaw=0;prt.camPitch=-.5f;
    }
}
