#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <iomanip>

namespace {
bool finiteVector(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length2(v)<1.e10f;}
std::string requestLine(int epoch,int life,int request,int op,bool aim) {
    return "AR "+std::to_string(epoch)+" "+std::to_string(life)+" "+std::to_string(request)+" "+std::to_string(op)+" "+std::to_string(aim?1:0);
}
float segmentDistance(const Vec3& a,const Vec3& b,const Vec3& p) {
    Vec3 d=b-a;const float n=length2(d);return length(p-(a+d*(n>.00001f?clampf(dot(p-a,d)/n,0,1):0)));
}
}

bool Game::antiAirAvailable() const {return airAvailable()&&!pvpEvolutionOn();}
bool Game::antiAirActor(int owner,Vec3& eye,Vec3& forward) const {
    if(owner<=0||!antiAirAvailable()||gunshipOperator(owner))return false;
    if(pvpOn()){const auto* p=pvpm.find(owner);if(!p||!p->present||!p->alive||p->health<=0)return false;}
    if(gameMode==MODE_EXTRACTION&&!extractionActive(owner))return false;
    float yaw=0,pitch=0;
    if(owner==gunshipLocalId()) {
        if(player.health<=0||freecam||prt.camOn||(state!=ST_PLAY&&state!=ST_PAUSE))return false;
        eye=cameraPos();yaw=player.yaw;pitch=player.pitch;
    } else {
        const auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0)return false;
        eye={p->x,p->y+((p->presentation.flags&WP_CROUCH)?1.1f:1.7f),p->z};yaw=p->yaw;pitch=p->pitch;
    }
    forward={-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch)};
    return finiteVector(eye)&&finiteVector(forward);
}
bool Game::antiAirOperator(int owner) const {
    const auto it=antiAir.units.find(owner);Vec3 eye,forward;
    return it!=antiAir.units.end()&&it->second.equipped&&it->second.life==airLife(owner)&&antiAirActor(owner,eye,forward);
}
bool Game::antiAirActive() const {return antiAirOperator(gunshipLocalId());}
bool Game::antiAirHandsBusy() const {return antiAirActive()||antiAir.equipPending;}
int Game::antiAirCount(int owner) const {
    if(!antiAirAvailable())return 0;
    if(!owner)owner=gunshipLocalId();const int life=airLife(owner);if(life<=0)return 0;
    const auto it=antiAir.units.find(owner);
    if(it==antiAir.units.end()||it->second.life<life)return ANTIAIR_AMMO;
    return it->second.life==life?it->second.ammo:0;
}
int Game::antiAirTarget(int owner) const {
    Vec3 eye,forward;if(!antiAirActor(owner,eye,forward))return 0;
    int best=0;float bestDot=std::cos(deg2rad(8.f));
    for(const auto& entry:gunship.flights) {
        const auto& f=entry.second;if(f.owner==owner||!f.active||f.destroyed||f.health<=0)continue;
        Vec3 d=gunshipPlanePosition(f)-eye;float distance=length(d);if(distance<8||distance>ANTIAIR_RANGE)continue;
        const float alignment=dot(forward,d/distance);if(alignment<bestDot)continue;
        float hit;Vec3 normal;
        if(airRay(eye,d/distance,std::max(0.f,distance-4.f),hit,normal))continue;
        best=entry.first;bestDot=alignment;
    }
    return best;
}
void Game::antiAirReset() {
    for(auto& p:net.players())p.antiAirEquipped=false;
    antiAir=AntiAirState();
}
bool Game::antiAirRequest(int owner,int life,int request,int op,bool aim) {
    if((net.active()&&!net.isHost())||owner<=0||life<=0||life!=airLife(owner)||request<=0||request>10000000||op<0||op>3)return false;
    if(net.active()&&!net.findById(owner))return false;
    auto it=antiAir.units.find(owner);
    if(it==antiAir.units.end()) {
        if(antiAir.units.size()>=NET_MAX_PLAYERS)return false;
        it=antiAir.units.emplace(owner,AntiAirUnit()).first;it->second.owner=owner;it->second.life=life;
    }
    auto& unit=it->second;
    if(unit.life>life)return false;
    if(unit.life<life){unit=AntiAirUnit();unit.owner=owner;unit.life=life;}
    // Aim heartbeats have their own ordering. An unreliable heartbeat must not
    // invalidate an earlier reliable fire/equip message in flight.
    if(op==3) {
        if(request<=unit.aimSeq)return false;unit.aimSeq=request;
        if(!unit.equipped)return false;
        Vec3 eye,forward;if(!antiAirActor(owner,eye,forward))return false;
        unit.aiming=aim;unit.lease=.35f;
        if(!aim){unit.lock=0;unit.target=unit.targetFlight=0;}
        return true;
    }
    if(request<=unit.request)return false;unit.request=request;
    bool accepted=false;const bool wasEquipped=unit.equipped;Vec3 eye,forward;
    const bool actor=antiAirActor(owner,eye,forward);
    if(op==1) {
        unit.equipped=unit.aiming=false;unit.lock=unit.lease=0;unit.target=unit.targetFlight=0;accepted=true;
    } else if(op==0&&actor&&unit.ammo>0) {
        // Toggling an already equipped launcher never refills its ammunition.
        unit.equipped=true;unit.aiming=false;unit.lock=unit.lease=0;unit.target=unit.targetFlight=0;accepted=true;
    } else if(op==2&&actor&&unit.equipped&&unit.aiming&&unit.lease>0&&unit.ammo>0&&unit.cooldown<=0&&unit.lock>=ANTIAIR_LOCK_TIME-.001f) {
        int target=antiAirTarget(owner);auto flight=gunship.flights.find(target);
        if(target&&target==unit.target&&flight!=gunship.flights.end()&&flight->second.id==unit.targetFlight&&antiAir.missiles.size()<64) {
            AntiAirMissile missile;missile.id=throwNext++;missile.owner=owner;missile.target=target;missile.flight=flight->second.id;
            missile.pos=missile.previous=eye+forward*.72f;missile.vel=forward*55.f;
            // The tube cannot fire through nearby scenery; no ammo is spent if
            // the launcher muzzle is obstructed.
            float hit;Vec3 normal;
            if(!airRay(eye,forward,.85f,hit,normal)) {
                antiAir.missiles.push_back(missile);unit.ammo--;unit.cooldown=ANTIAIR_COOLDOWN;unit.lock=0;accepted=true;
                audio.playAt(SND_RIFLE,missile.pos,cameraPos(),cameraRight(),.6f,.5f);
                if(owner==gunshipLocalId())antiAir.recoil=1;
            }
        }
    }
    if(auto* p=net.findById(owner))p->antiAirEquipped=unit.equipped;
    if(owner==gunshipLocalId()){
        antiAir.request=std::max(antiAir.request,request);antiAir.equipPending=false;antiAir.pending=0;
        if(accepted&&op==1&&wasEquipped){vm.poseValid=false;weapons[curWeapon].switchTimer=std::max(weapons[curWeapon].switchTimer,.25f);}
    }
    antiAirSync(true);return accepted;
}
void Game::antiAirToggle() {
    if(!antiAirAvailable()||gunshipActive()||state!=ST_PLAY||player.health<=0)return;
    const bool leaving=antiAirActive()||antiAir.equipPending;
    if(!leaving&&antiAirCount()<=0){audio.play(SND_EMPTY,.4f);addFeed("ANTI-AIR / NO MISSILES",{1,.55f,.3f});return;}
    const int request=++antiAir.request,life=airLife(gunshipLocalId());
    cancelReload();actQueue=ActionQueue();aiming=adsLatch=cooking=false;scopeFade=adsT=0;vm.scoped=false;vm.inspectT=0;
    player.recoilYaw=player.recoilPitch=0;
    wpnMenuOpen=wpnMenuSticky=false;katanaDashT=0;katanaDashHits.clear();throwTimer=meleeTimer=0;
    antiAir.fireHeld=mouseDown[0];antiAir.sendT=0;
    if(net.active()&&!net.isHost()) {
        antiAir.pending=request;antiAir.pendingT=0;antiAir.equipPending=!leaving;
        net.sendThrowable(requestLine(throwEpoch,life,request,leaving?1:0,false),true);
    } else antiAirRequest(gunshipLocalId(),life,request,leaving?1:0);
    updateRevive(0);
    if(leaving){antiAir.blockFire=true;mousePressed[0]=false;}
    audio.play(SND_EQUIP,.5f,0,.8f);
}
void Game::antiAirInput(float dt) {
    aiming=adsLatch=cooking=false;scopeFade=adsT=0;vm.scoped=false;wheelQueue=0;vm.inspectT=0;
    flashBlind=std::max(0.f,flashBlind-dt);
    if(state!=ST_PLAY)return;
    if(actPressed(ACT_GRENADE_TYPE)||actPressed(ACT_GRENADE)||actPressed(ACT_FIELD_UPGRADE)) {
        antiAirToggle();pressed[g_set.key[ACT_GRENADE_TYPE]]=pressed[g_set.key[ACT_GRENADE]]=pressed[g_set.key[ACT_FIELD_UPGRADE]]=false;return;
    }
    if(!antiAirActive())return;
    const int owner=gunshipLocalId(),life=airLife(owner);
    const bool hold=actDown(ACT_AIM)||mouseDown[1];
    auto& unit=antiAir.units.at(owner);
    antiAir.sendT-=std::max(0.f,dt);
    if(antiAir.sendT<=0||hold!=unit.aiming) {
        const int request=++antiAir.request;antiAir.sendT=.1f;
        if(net.active()&&!net.isHost())net.sendThrowable(requestLine(throwEpoch,life,request,3,hold),false);
        else antiAirRequest(owner,life,request,3,hold);
        // Local optic movement is immediate; the host still owns lock duration.
        if(net.active()&&!net.isHost())unit.aiming=hold;
    }
    if(mouseDown[0]&&!antiAir.fireHeld&&!antiAir.pending) {
        if(unit.lock>=ANTIAIR_LOCK_TIME-.01f&&unit.ammo>0&&unit.cooldown<=0) {
            const int request=++antiAir.request;
            if(net.active()&&!net.isHost()) {
                antiAir.pending=request;antiAir.pendingT=0;
                net.sendThrowable(requestLine(throwEpoch,life,request,2,hold),true);
            } else antiAirRequest(owner,life,request,2,hold);
        } else audio.play(SND_EMPTY,.3f,0,1.4f);
    }
    antiAir.fireHeld=mouseDown[0];
}
void Game::antiAirUpdate(float dt) {
    if(!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.1f);
    if(state==ST_PAUSE&&!net.active())return;
    const bool authority=!net.active()||net.isHost();const int me=gunshipLocalId();
    if(!mouseDown[0])antiAir.blockFire=false;
    if(antiAir.pending) {
        antiAir.pendingT+=dt;
        if(antiAir.pendingT>3){antiAir.pending=0;antiAir.equipPending=false;antiAir.pendingT=0;addFeed("ANTI-AIR / COMMAND TIMED OUT",{1,.6f,.3f});}
    }
    if(player.health<=0||state==ST_MENU||!antiAirAvailable()){antiAir.equipPending=false;antiAir.pending=0;}
    antiAir.equipBlend=lerpf(antiAir.equipBlend,antiAirHandsBusy()?1.f:0.f,std::min(1.f,dt*10));
    auto local=antiAir.units.find(me);
    const bool localAim=antiAirActive()&&local!=antiAir.units.end()&&local->second.aiming;
    antiAir.aimBlend=lerpf(antiAir.aimBlend,localAim?1.f:0.f,std::min(1.f,dt*12));
    antiAir.recoil=std::max(0.f,antiAir.recoil-dt*5);
    antiAir.syncT+=dt;
    if(authority)for(auto& item:gunship.flights){item.second.lockCount=0;item.second.incoming=0;}
    for(auto it=antiAir.units.begin();it!=antiAir.units.end();) {
        auto& unit=it->second;
        if(authority&&net.active()&&!net.findById(unit.owner)){it=antiAir.units.erase(it);continue;}
        if(authority&&unit.life<airLife(unit.owner)){int owner=unit.owner,seq=unit.seq;unit=AntiAirUnit();unit.owner=owner;unit.life=airLife(owner);unit.seq=seq;}
        unit.cooldown=std::max(0.f,unit.cooldown-dt);
        if(authority) {
            Vec3 eye,forward;
            if(!antiAirActor(unit.owner,eye,forward)){unit.equipped=unit.aiming=false;unit.lock=0;unit.target=unit.targetFlight=0;}
            unit.lease=std::max(0.f,unit.lease-dt);
            if(unit.lease<=0)unit.aiming=false;
            const int target=unit.equipped&&unit.aiming?antiAirTarget(unit.owner):0;
            if(target!=unit.target){unit.lock=0;unit.target=target;unit.targetFlight=target?gunship.flights.at(target).id:0;}
            if(target) {
                const auto& f=gunship.flights.at(target);
                if(unit.targetFlight!=f.id){unit.targetFlight=f.id;unit.lock=0;}
                unit.lock=std::min(ANTIAIR_LOCK_TIME,unit.lock+dt);
                gunship.flights.at(target).lockCount++;
            } else {unit.lock=0;unit.targetFlight=0;}
            if(auto* p=net.findById(unit.owner))p->antiAirEquipped=unit.equipped;
        }
        ++it;
    }
    for(auto& missile:antiAir.missiles) {
        if(!missile.active){missile.ended=std::min(2.f,missile.ended+dt);continue;}
        missile.previous=missile.pos;
        if(!authority) {
            missile.age=std::min(ANTIAIR_MISSILE_LIFETIME,missile.age+dt);missile.pos+=missile.vel*dt;
            // Snapshot loss must not leave a permanent projectile in the sky.
            // The authoritative terminal update is still accepted afterward.
            if(missile.age>=ANTIAIR_MISSILE_LIFETIME){missile.active=false;missile.ended=0;throwDead[missile.id]|=16;}
            continue;
        }
        float left=dt;
        while(left>0&&missile.active) {
            const float step=std::min(left,.02f);left-=step;missile.age+=step;
            auto target=gunship.flights.find(missile.target);
            const bool tracked=target!=gunship.flights.end()&&target->second.id==missile.flight&&!target->second.destroyed&&(target->second.active||target->second.depart<5);
            if(!tracked||missile.age>=ANTIAIR_MISSILE_LIFETIME){missile.active=false;break;}
            Vec3 destination=gunshipPlanePosition(target->second),delta=destination-missile.pos;
            const float speed=std::min(145.f,55.f+missile.age*60.f);
            missile.vel=normalize(lerp(normalize(missile.vel),normalize(delta),std::min(1.f,step*7)))*speed;
            const Vec3 next=missile.pos+missile.vel*step;Vec3 travel=next-missile.pos;float distance=length(travel),wall;Vec3 normal;
            if(distance>.0001f&&airRay(missile.pos,travel/distance,distance,wall,normal)){missile.pos+=travel/distance*wall;missile.active=false;break;}
            if(segmentDistance(missile.pos,next,destination)<3.2f) {
                missile.pos=destination;missile.active=false;
                missile.hit=gunshipDamage(missile.owner,missile.target,missile.flight,ANTIAIR_DAMAGE);break;
            }
            missile.pos=next;
        }
        if(!missile.active){missile.ended=0;throwDead[missile.id]|=16;audio.playAt(SND_EXPLOSION,missile.pos,cameraPos(),cameraRight(),.75f,.9f);antiAirSync(true);}
        else if(auto f=gunship.flights.find(missile.target);f!=gunship.flights.end()&&f->second.id==missile.flight)f->second.incoming++;
    }
    antiAir.missiles.erase(std::remove_if(antiAir.missiles.begin(),antiAir.missiles.end(),[](const AntiAirMissile& m){return !m.active&&m.ended>=2;}),antiAir.missiles.end());
    local=antiAir.units.find(me);
    antiAir.toneT-=dt;
    if(localAim&&local!=antiAir.units.end()&&local->second.target&&antiAir.toneT<=0) {
        const bool locked=local->second.lock>=ANTIAIR_LOCK_TIME-.01f;audio.play(SND_UI_HOVER,.24f,0,locked?1.85f:1.2f);antiAir.toneT=locked?.18f:.35f;
    }
    gunship.warningT-=dt;
    if(const auto* f=gunshipLocalFlight();gunshipActive()&&f&&(f->incoming||f->lockCount)&&gunship.warningT<=0) {
        audio.play(SND_UI,.45f,0,f->incoming?1.75f:1.3f);gunship.warningT=f->incoming?.23f:.65f;
    }
    if(authority&&net.active())antiAirSync(false);
}
void Game::antiAirSync(bool reliable) {
    if(!net.active()||!net.isHost()||(!reliable&&antiAir.syncT<.1f))return;
    antiAir.syncT=0;
    for(auto& entry:antiAir.units) {
        auto& u=entry.second;u.seq++;
        std::ostringstream out;out<<std::fixed<<std::setprecision(4)<<"AS "<<throwEpoch<<' '<<u.owner<<' '<<u.life<<' '<<u.seq<<' '<<u.request<<' '<<u.ammo<<' '<<u.equipped<<' '<<u.aiming<<' '<<u.target<<' '<<u.targetFlight<<' '<<u.lock<<' '<<u.cooldown;
        net.sendThrowable(out.str(),reliable);
    }
    for(auto& m:antiAir.missiles) {
        m.seq++;std::ostringstream out;out<<std::fixed<<std::setprecision(4)<<"AM "<<throwEpoch<<' '<<m.id<<' '<<m.seq<<' '<<m.owner<<' '<<m.target<<' '<<m.flight<<' '<<m.active<<' '<<m.hit<<' '<<m.age<<' '<<m.ended<<' '<<m.pos.x<<' '<<m.pos.y<<' '<<m.pos.z<<' '<<m.vel.x<<' '<<m.vel.y<<' '<<m.vel.z;
        net.sendThrowable(out.str(),reliable);
    }
}
bool Game::antiAirRead(int sender,const std::string& line) {
    if(!net.active()||line.size()>400)return false;
    std::istringstream in(line);std::string tag,extra;int epoch;
    if(!(in>>tag>>epoch)||epoch!=throwEpoch)return false;
    if(tag=="AR"&&net.isHost()) {
        int life,request,op,aim;
        if(!(in>>life>>request>>op>>aim)||in>>extra||(aim!=0&&aim!=1)||!net.findById(sender))return false;
        return antiAirRequest(sender,life,request,op,aim!=0);
    }
    if(net.isHost()||sender!=0)return false;
    if(tag=="AS") {
        AntiAirUnit u;int equipped,aiming;
        if(!(in>>u.owner>>u.life>>u.seq>>u.request>>u.ammo>>equipped>>aiming>>u.target>>u.targetFlight>>u.lock>>u.cooldown)||in>>extra)return false;
        if(u.owner<=0||u.life<=0||u.life>10000000||u.seq<=0||u.request<0||u.request>10000000||u.ammo<0||u.ammo>ANTIAIR_AMMO||(equipped!=0&&equipped!=1)||(aiming!=0&&aiming!=1)||u.target<0||u.targetFlight<0||!std::isfinite(u.lock+u.cooldown)||u.lock<0||u.lock>ANTIAIR_LOCK_TIME||u.cooldown<0||u.cooldown>ANTIAIR_COOLDOWN||!net.findById(u.owner)||u.life<airLife(u.owner))return false;
        auto previous=antiAir.units.find(u.owner);
        if(previous!=antiAir.units.end()&&(u.life<previous->second.life||(u.life==previous->second.life&&(u.seq<=previous->second.seq||u.ammo>previous->second.ammo))))return false;
        if(previous==antiAir.units.end()&&antiAir.units.size()>=NET_MAX_PLAYERS)return false;
        u.equipped=equipped!=0;u.aiming=aiming!=0;
        if(u.owner==gunshipLocalId()) {
            if(previous!=antiAir.units.end()&&u.life==previous->second.life&&u.ammo<previous->second.ammo)antiAir.recoil=1;
            if(u.request>=antiAir.pending){antiAir.pending=0;antiAir.pendingT=0;antiAir.equipPending=false;}
            if(previous!=antiAir.units.end()&&previous->second.equipped&&!u.equipped){
                antiAir.blockFire=true;vm.poseValid=false;weapons[curWeapon].switchTimer=std::max(weapons[curWeapon].switchTimer,.25f);
            }
        }
        antiAir.units[u.owner]=u;
        if(auto* p=net.findById(u.owner))p->antiAirEquipped=u.equipped;
        if(u.owner==gunshipLocalId()&&u.equipped)updateRevive(0);
        return true;
    }
    if(tag!="AM")return false;
    AntiAirMissile m;int active,hit;
    if(!(in>>m.id>>m.seq>>m.owner>>m.target>>m.flight>>active>>hit>>m.age>>m.ended>>m.pos.x>>m.pos.y>>m.pos.z>>m.vel.x>>m.vel.y>>m.vel.z)||in>>extra)return false;
    if(m.id<=0||m.id>10000000||m.seq<=0||m.owner<=0||m.target<=0||m.owner==m.target||m.flight<=0||(active!=0&&active!=1)||(hit!=0&&hit!=1)||(active&&hit)||!std::isfinite(m.age+m.ended)||m.age<0||m.age>ANTIAIR_MISSILE_LIFETIME+.01f||m.ended<0||m.ended>2||!finiteVector(m.pos)||!finiteVector(m.vel)||length(m.vel)>150)return false;
    auto old=std::find_if(antiAir.missiles.begin(),antiAir.missiles.end(),[&](const AntiAirMissile& v){return v.id==m.id;});
    if((throwDead[m.id]&16)&&(active||old==antiAir.missiles.end()))return false;
    if(old!=antiAir.missiles.end()&&(m.seq<=old->seq||(!old->active&&active)||m.owner!=old->owner||m.flight!=old->flight))return false;
    m.active=active!=0;m.hit=hit!=0;m.previous=old==antiAir.missiles.end()?m.pos:old->pos;
    if(!m.active)throwDead[m.id]|=16;
    if(m.active&&old==antiAir.missiles.end())audio.playAt(SND_RIFLE,m.pos,cameraPos(),cameraRight(),.6f,.5f);
    if(!m.active&&(old==antiAir.missiles.end()||old->active))audio.playAt(SND_EXPLOSION,m.pos,cameraPos(),cameraRight(),.75f,.9f);
    if(old==antiAir.missiles.end()){if(antiAir.missiles.size()>=64)return false;antiAir.missiles.push_back(m);}else *old=m;
    return true;
}
