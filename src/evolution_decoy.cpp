#include "game.h"
#include "evolution_decoy.h"
#include "models.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace {
bool finite(Vec3 v) {return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length2(v)<1.e10f;}
bool authority(const Net& n) {return !n.active()||n.isHost();}
Vec3 forward(float yaw) {return {-std::sin(yaw),0,-std::cos(yaw)};}
}

std::string evoDecoyEncode(int epoch,const EvoDecoyOwner& d) {
    std::ostringstream out;out.setf(std::ios::fixed);out.precision(3);
    out<<"ED S "<<epoch<<' '<<d.owner<<' '<<d.life<<' '<<d.revision<<' '<<d.request<<' '<<d.charges<<' '
       <<d.serial<<' '<<d.skin<<' '<<d.weapon<<' '<<int(d.active)<<' '<<d.brokenBy<<' '
       <<d.started<<' '<<d.until<<' '<<d.ended<<' '<<d.yaw<<' '
       <<d.origin.x<<' '<<d.origin.y<<' '<<d.origin.z<<' '<<d.pos.x<<' '<<d.pos.y<<' '<<d.pos.z;
    return out.str();
}
bool evoDecoyDecode(const char* line,int& epoch,EvoDecoyOwner& out) {
    if(!line||std::strncmp(line,"ED S ",5)||std::strlen(line)>700)return false;
    std::istringstream in(line+5);EvoDecoyOwner d;int e,on;std::string extra;
    if(!(in>>e>>d.owner>>d.life>>d.revision>>d.request>>d.charges>>d.serial>>d.skin>>d.weapon>>on>>d.brokenBy
        >>d.started>>d.until>>d.ended>>d.yaw>>d.origin.x>>d.origin.y>>d.origin.z>>d.pos.x>>d.pos.y>>d.pos.z)||in>>extra)return false;
    if(e<=0||d.owner<=0||d.owner>100000||d.life<1||d.revision<1||d.revision>100000000||d.request<0||d.request>10000000||
       d.charges<0||d.charges>1||d.serial<0||d.serial>10000000||d.skin<0||d.skin>3||d.weapon<0||d.weapon>=WEAPON_COUNT||
       on<0||on>1||d.brokenBy<0||d.brokenBy>100000||!finite(d.origin)||!finite(d.pos)||
       !std::isfinite(d.started+d.until+d.ended+d.yaw)||d.started<0||d.until<0||d.ended<0||d.until>1000000||std::fabs(d.yaw)>10000)return false;
    if(d.serial&&(d.charges!=0||std::fabs(d.until-d.started-EVO_DECOY_SECONDS)>.003f||d.request<1||length2(d.pos-d.origin)>45.f*45.f))return false;
    if(!d.serial&&(on||d.brokenBy||d.started||d.until||d.ended))return false;
    if(on&&(d.ended||!d.serial||d.brokenBy))return false;
    if(d.ended&&(d.ended<d.started||d.ended>d.until+.01f))return false;
    d.active=on!=0;epoch=e;out=d;return true;
}
bool evoDecoyRay(const EvoDecoyOwner& d,const Vec3& ro,const Vec3& rd,float maxDistance,float& hit,float expansion) {
    if(!d.active||!finite(ro)||!finite(rd)||!std::isfinite(maxDistance)||maxDistance<=0)return false;
    float lo=0,hi=0;const float r=.38f+clampf(expansion,0,.35f);
    const AABB body{d.pos+Vec3(-r,.04f,-r),d.pos+Vec3(r,1.94f,r)};
    if(!rayAABB(ro,rd,body,lo,hi)||hi<.025f||lo>maxDistance)return false;
    hit=std::max(.025f,lo);return true;
}

struct EvolutionDecoyAccess {
    static void publish(Game& g,EvoDecoyOwner& d,bool reliable) {
        ++d.revision;
        if(g.net.isHost())g.net.sendPvp(evoDecoyEncode(g.pvpm.epoch,d),reliable);
    }
    static void sync(Game& g) {
        if(g.evoDecoy.epoch!=g.pvpm.epoch){g.evoDecoy=EvoDecoyState();g.evoDecoy.epoch=g.pvpm.epoch;}
        if(!authority(g.net))return;
        for(const auto& p:g.pvpm.pl)if(p.present&&p.life>0) {
            auto found=g.evoDecoy.owners.find(p.id);
            if(found==g.evoDecoy.owners.end()||found->second.life<p.life) {
                auto& d=g.evoDecoy.owners[p.id];d=EvoDecoyOwner();d.owner=p.id;d.life=p.life;
                publish(g,d,true);
            }
        }
    }
    static void end(Game& g,EvoDecoyOwner& d,int shooter=0) {
        if(!d.active)return;
        d.active=false;d.ended=clampf(g.pvpm.t,d.started,d.until);d.brokenBy=shooter;
        // A deployment at clock zero may be broken on the first tick.
        if(d.ended==0)d.ended=.001f;
        publish(g,d,true);
    }
    static bool shot(Game& g,int id,int life,int weapon,int request,int pellet,Vec3 ro,Vec3 rd,float distance) {
        if(!(g.pvpEvolutionOn()||g.juggernautOn())||g.pvpm.over||!authority(g.net)||request<1||request>10000000||
           weapon<0||weapon>=WEAPON_COUNT||!finite(ro)||!finite(rd)||!std::isfinite(distance)||distance<=0||distance>2000)return false;
        auto* p=g.pvpm.find(id);auto it=g.evoDecoy.owners.find(id);
        if(!p||!p->present||!p->alive||p->health<=0||p->life!=life||it==g.evoDecoy.owners.end()||it->second.life!=life)return false;
        const auto& def=WEAPONS[weapon];
        // The same bullet can pass through the projection and kill a real
        // enemy behind it. Its normal hit may promote the shooter before this
        // cosmetic input is dequeued; retain that just-fired ladder weapon.
        const bool justPromoted=p->evolutionStage>0&&p->evolution.event>0&&g.pvpm.t>=p->evolution.eventAt&&
            g.pvpm.t-p->evolution.eventAt<.45f&&weapon==g.pvpm.evolutionWeapon(p->evolutionStage-1);
        if(def.kind||(g.pvpEvolutionOn()&&weapon!=g.pvpm.evolutionWeapon(p->evolutionStage)&&!justPromoted)||pellet<0||pellet>=std::max(1,std::min(32,def.pellets)))return false;
        if(length2(ro-(p->pos+Vec3(0,1.5f,0)))>2.8f*2.8f||std::fabs(length2(rd)-1.f)>.03f||
           !g.lineOfSight(p->pos+Vec3(0,1.5f,0),ro))return false;
        if(id!=g.pvpLocalId())if(const auto* peer=g.net.findById(id)) {
            const Vec3 aim(-std::sin(peer->yaw)*std::cos(peer->pitch),std::sin(peer->pitch),-std::cos(peer->yaw)*std::cos(peer->pitch));
            if(dot(rd,aim)<.62f)return false;
        }
        auto& gate=it->second;
        if(request<gate.shotRequest)return false;
        if(request>gate.shotRequest) {
            if(g.pvpm.t-gate.shotAt<std::max(.018f,60.f/std::max(1.f,def.rpm)*.65f))return false;
            gate.shotRequest=request;gate.shotWeapon=weapon;gate.shotPellets=0;gate.shotAt=g.pvpm.t;
        } else if(gate.shotWeapon!=weapon||g.pvpm.t-gate.shotAt>.30f)return false;
        const std::uint32_t bit=std::uint32_t(1)<<pellet;if(gate.shotPellets&bit)return false;
        gate.shotPellets|=bit;
        float maxT=std::min(distance,def.range),worldT=0;Vec3 normal;
        if(g.rayBallistic(ro,rd,maxT,worldT,normal))maxT=std::min(maxT,worldT);
        EvoDecoyOwner* found=nullptr;float nearest=maxT;
        for(auto& pair:g.evoDecoy.owners) {
            auto& d=pair.second;float hit=0;if(d.owner==id||g.pvpm.t<d.started+.12f||g.pvpm.t>=d.until)continue;
            if(g.juggernautOn())if(const auto* owner=g.pvpm.find(d.owner))if(g.pvpm.sameSide(*p,*owner))continue;
            if(evoDecoyRay(d,ro,rd,maxT,hit,id==g.pvpLocalId()?0:.20f)&&hit<=nearest){nearest=hit;found=&d;}
        }
        if(!found)return false;
        end(g,*found,id);
        // A hologram has no health and cannot award a kill, hit marker, damage
        // XP, bounty, promotion or drone resupply. The real bullet continues.
        return true;
    }
};

void Game::evoDecoyReset() {evoDecoy=EvoDecoyState();}
int Game::evoDecoyCharges() const {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over)return 0;
    const auto* p=pvpm.find(pvpLocalId());const auto it=evoDecoy.owners.find(pvpLocalId());
    if(!p||!p->alive||p->life!=pvpAppliedLife||it==evoDecoy.owners.end()||it->second.life!=p->life)return 0;
    return evoDecoy.pending&&evoDecoy.pendingLife==p->life?0:it->second.charges;
}
bool Game::evoDecoyActivate(int id,int life,int request) {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over||!authority(net)||request<1||request>10000000)return false;
    EvolutionDecoyAccess::sync(*this);
    auto* p=pvpm.find(id);auto it=evoDecoy.owners.find(id);
    if(!p||!p->present||!p->alive||p->health<=0||p->life!=life||it==evoDecoy.owners.end()||it->second.life!=life)return false;
    auto& d=it->second;if(request<=d.request)return false;
    d.request=request;
    if(d.charges<1){EvolutionDecoyAccess::publish(*this,d,true);return false;}
    const auto* peer=net.findById(id);float yaw=id==pvpLocalId()?player.yaw:peer?peer->yaw:0;int skin=peer?peer->skin:0;
    for(const auto& enemy:enemies)if(enemy.pvpBotId==id){yaw=enemy.yaw;skin=enemy.operatorId;break;}
    Vec3 at;bool clear=false;
    // A wall directly in front must not spawn the copy through the wall. A
    // sideways exit is allowed, provided the full standing capsule can fit.
    for(float turn:{0.f,.58f,-.58f,1.12f,-1.12f}) {
        at=p->pos+forward(yaw+turn)*.90f;
        at.y=groundHeightAt(at.x,at.z,.36f,p->pos.y,STEP_HEIGHT);
        if(at.x<bounds.minX+.4f||at.x>bounds.maxX-.4f||at.z<bounds.minZ+.4f||at.z>bounds.maxZ-.4f||
           std::fabs(at.y-p->pos.y)>.65f||circleBlocked(at.x,at.z,at.y,.36f,1.85f,0)||
           !lineOfSight(p->pos+Vec3(0,.8f,0),at+Vec3(0,.8f,0)))continue;
        yaw+=turn;clear=true;break;
    }
    if(!clear){EvolutionDecoyAccess::publish(*this,d,true);return false;}
    d.charges=0;d.serial=++evoDecoy.sequence;d.active=true;d.brokenBy=0;d.ended=0;
    d.started=pvpm.t;d.until=pvpm.t+EVO_DECOY_SECONDS;d.nextStep=pvpm.t+.45f;
    d.origin=d.pos=d.previous=d.visualPos=at;d.yaw=yaw;d.visualInit=true;
    d.skin=clampInt(id==pvpLocalId()?g_set.skin:skin,0,3);d.weapon=juggernautOn()?(id==pvpLocalId()?curWeapon:net.findById(id)?net.findById(id)->weapon:W_M4):pvpm.evolutionWeapon(p->evolutionStage);
    d.actor.reset();EvolutionDecoyAccess::publish(*this,d,true);return true;
}
void Game::evoDecoyRelease() {
    cooking=false;cookT=0;
    if(!(pvpEvolutionOn()||juggernautOn())||state!=ST_PLAY||evoDecoyCharges()<1||evoDecoy.pending||evoDecoy.launchT>0)return;
    cancelReload();aiming=adsLatch=false;adsT=scopeFade=0;throwTimer=.58f;evoDecoy.launchT=.58f;
    const int request=++evoDecoy.request;
    if(net.active()&&!net.isHost()) {
        evoDecoy.pending=request;evoDecoy.pendingLife=pvpAppliedLife;
        net.sendModeInput("MI ED L "+std::to_string(pvpm.epoch)+" "+std::to_string(pvpAppliedLife)+" "+std::to_string(request));
    } else if(!evoDecoyActivate(pvpLocalId(),pvpAppliedLife,request)) {
        evoDecoy.launchT=0;addFeed("DECOY NEEDS A CLEAR EXIT",{.9f,.73f,.4f});
    }
}
bool Game::evoDecoyRead(const char* line) {
    if(!(pvpEvolutionOn()||juggernautOn())||!line)return false;
    int epoch=0;EvoDecoyOwner incoming;if(!evoDecoyDecode(line,epoch,incoming)||epoch!=pvpm.epoch)return false;
    if(evoDecoy.epoch!=epoch){evoDecoy=EvoDecoyState();evoDecoy.epoch=epoch;}
    const auto* p=pvpm.find(incoming.owner);
    if(!p||p->life<incoming.life) {
        if(evoDecoy.deferred.size()<32&&std::find(evoDecoy.deferred.begin(),evoDecoy.deferred.end(),line)==evoDecoy.deferred.end())evoDecoy.deferred.emplace_back(line);
        return true;
    }
    if(p->life!=incoming.life)return false;
    auto& d=evoDecoy.owners[incoming.owner];
    if(d.life>incoming.life||(d.life==incoming.life&&d.revision>=incoming.revision))return false;
    // Even a newer forged/reordered snapshot cannot refund an already spent
    // charge within one life. A real respawn is the only grant boundary.
    if(d.life==incoming.life)incoming.charges=std::min(d.charges,incoming.charges);
    if(d.life==incoming.life&&d.serial==incoming.serial) {
        incoming.actor=d.actor;incoming.visualPos=d.visualPos;incoming.visualInit=d.visualInit;
        incoming.launchHeard=d.launchHeard;incoming.breakHeard=d.breakHeard;incoming.nextStep=d.nextStep;
    }
    d=std::move(incoming);
    if(d.owner==pvpLocalId()&&d.life==pvpAppliedLife) {
        evoDecoy.request=std::max(evoDecoy.request,d.request);
        if(evoDecoy.pending&&d.request>=evoDecoy.pending) {
            if(d.charges>0){evoDecoy.launchT=0;addFeed("DECOY NEEDS A CLEAR EXIT",{.9f,.73f,.4f});}
            evoDecoy.pending=0;
        }
    }
    return true;
}
void Game::evoDecoyShot(const Vec3& ro,const Vec3& rd,float distance,int weapon,int request,int pellet) {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over)return;
    bool candidate=false;for(const auto& pair:evoDecoy.owners) {
        float hit=0;if(pair.first!=pvpLocalId()&&evoDecoyRay(pair.second,ro,rd,distance,hit)){candidate=true;break;}
    }
    if(!candidate)return;
    if(authority(net))EvolutionDecoyAccess::shot(*this,pvpLocalId(),pvpAppliedLife,weapon,request,pellet,ro,rd,distance);
    else {
        std::ostringstream out;out.setf(std::ios::fixed);out.precision(4);
        out<<"MI ED H "<<pvpm.epoch<<' '<<pvpAppliedLife<<' '<<request<<' '<<weapon<<' '<<pellet<<' '
           <<ro.x<<' '<<ro.y<<' '<<ro.z<<' '<<rd.x<<' '<<rd.y<<' '<<rd.z<<' '<<distance;
        net.sendModeInput(out.str());
    }
}
void Game::evoDecoyUpdate(float dt) {
    if(!(pvpEvolutionOn()||juggernautOn())){if(evoDecoy.epoch)evoDecoyReset();return;}
    EvolutionDecoyAccess::sync(*this);const bool auth=authority(net);
    const auto* me=pvpm.find(pvpLocalId());
    if(me&&me->life==pvpAppliedLife&&evoDecoy.localLife!=me->life) {
        evoDecoy.localLife=me->life;evoDecoy.pending=evoDecoy.pendingLife=0;evoDecoy.launchT=0;
    }
    const auto own=evoDecoy.owners.find(pvpLocalId());
    if(!me||!me->alive||pvpm.over||(own!=evoDecoy.owners.end()&&own->second.active&&own->second.weapon!=curWeapon)) {
        evoDecoy.launchT=0;
        if(grenadeType==GT_DECOY){cooking=false;cookT=0;vm.handling.droneOn=false;}
    }
    evoDecoy.launchT=std::max(0.f,evoDecoy.launchT-std::max(0.f,dt));
    if(auth)for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(it->line.rfind("MI ED ",0)!=0){++it;continue;}
        std::istringstream in(it->line.substr(6));std::string op,extra;int epoch=0,life=0,request=0;
        if(in>>op>>epoch>>life>>request)if(epoch==pvpm.epoch) {
            if(op=="L"&&!(in>>extra)) {
                evoDecoyActivate(it->player,life,request);
                const auto owner=evoDecoy.owners.find(it->player);
                if(owner!=evoDecoy.owners.end()&&owner->second.life==life)EvolutionDecoyAccess::publish(*this,owner->second,true);
            } else if(op=="H") {
                int weapon,pellet;Vec3 ro,rd;float distance;
                if((in>>weapon>>pellet>>ro.x>>ro.y>>ro.z>>rd.x>>rd.y>>rd.z>>distance)&&!(in>>extra))
                    EvolutionDecoyAccess::shot(*this,it->player,life,weapon,request,pellet,ro,rd,distance);
            } else if(op=="Q"&&!(in>>extra)) {
                // Repair inventory for a joining observer using the same host
                // state; do not reconstruct charges from snapshot arrival.
                const auto* who=pvpm.find(it->player);
                if(who&&who->life==life)for(auto& pair:evoDecoy.owners)net.sendToPlayer(it->player,evoDecoyEncode(pvpm.epoch,pair.second));
            }
        }
        it=net.evModeIn.erase(it);
    }
    auto pending=std::move(evoDecoy.deferred);evoDecoy.deferred.clear();
    for(const auto& line:pending)evoDecoyRead(line.c_str());
    const bool send=auth&&pvpm.t>=evoDecoy.nextSnapshot;
    if(send)evoDecoy.nextSnapshot=pvpm.t+.12f;
    for(auto& pair:evoDecoy.owners) {
        auto& d=pair.second;const auto* p=pvpm.find(d.owner);
        if(auth&&d.active) {
            if(pvpm.over||!p||!p->present||!p->alive||p->health<=0||p->life!=d.life||pvpm.t>=d.until)EvolutionDecoyAccess::end(*this,d);
            else if(pvpm.t>d.started+.28f) {
                float remaining=clampf(dt,0,.20f);d.previous=d.pos;
                while(remaining>.0001f) {
                    const float step=std::min(.035f,remaining);remaining-=step;
                    const Vec3 old=d.pos;Vec3 next=old;
                    moveCircle(next,.36f,forward(d.yaw)*(EVO_DECOY_SPEED*step),1.85f,STEP_HEIGHT);
                    clampToWorld(next);
                    const float floor=groundHeightAt(next.x,next.z,.36f,old.y,STEP_HEIGHT);
                    if(std::fabs(floor-old.y)<.65f&&!circleBlocked(next.x,next.z,floor,.36f,1.85f,0))next.y=floor;else next=old;
                    if(length2(next-old)<step*step*EVO_DECOY_SPEED*EVO_DECOY_SPEED*.15f) {
                        // Bounce along a clear corridor, never tunnel through
                        // scenery or climb an invalid step to keep running.
                        const float side=(d.owner&1)?1.f:-1.f;bool turned=false;
                        for(float turn:{side*PI*.5f,-side*PI*.5f,PI}) {
                            const Vec3 probe=old+forward(d.yaw+turn)*.60f;
                            if(probe.x>bounds.minX+1.1f&&probe.x<bounds.maxX-1.1f&&probe.z>bounds.minZ+1.1f&&probe.z<bounds.maxZ-1.1f&&
                               !circleBlocked(probe.x,probe.z,old.y,.36f,1.85f,0)&&lineOfSight(old+Vec3(0,1,0),probe+Vec3(0,1,0))) {d.yaw+=turn;turned=true;break;}
                        }
                        if(!turned){EvolutionDecoyAccess::end(*this,d);break;}
                    } else d.pos=next;
                }
            }
        }
        if(send&&(d.active||(d.ended>0&&pvpm.t<d.ended+EVO_DECOY_DISSOLVE)))EvolutionDecoyAccess::publish(*this,d,false);
        if(!d.visualInit){d.visualPos=d.pos;d.visualInit=true;}
        const float blend=auth?1.f:1.f-std::exp(-clampf(dt,0,.2f)*22.f);
        d.visualPos=lerp(d.visualPos,d.pos,blend);
        if(d.serial&&d.launchHeard!=d.serial&&pvpm.t<d.until) {
            d.launchHeard=d.serial;audio.playAt(SND_SLIDE,d.origin+Vec3(0,.4f,0),cameraPos(),cameraRight(),.42f,1.45f);
            if(d.owner==pvpLocalId())evoDecoy.bannerUntil=pvpm.t+1.8f;
        }
        if(d.brokenBy&&d.breakHeard!=d.serial&&pvpm.t<d.ended+EVO_DECOY_DISSOLVE) {
            d.breakHeard=d.serial;audio.playAt(SND_IMPACT_METAL,d.pos+Vec3(0,1,0),cameraPos(),cameraRight(),.42f,1.65f);
            if(d.brokenBy==pvpLocalId())evoDecoy.disruptedUntil=pvpm.t+1.4f;
        }
        if(d.active&&pvpm.t>=d.nextStep&&pvpm.t>d.started+.3f&&pvpm.t<d.until) {
            d.nextStep=pvpm.t+.34f;
            if(length2(d.visualPos-cameraPos())<28.f*28.f)audio.playAt((SoundId)stepSoundAt(d.visualPos),d.visualPos+Vec3(0,.08f,0),cameraPos(),cameraRight(),.28f,1.f,
                lineOfSight(cameraPos(),d.visualPos+Vec3(0,1,0))?0:.7f);
        }
    }
    // Clock-zero joins also need a repair path before simulation starts.
    if(!auth&&me&&me->life==pvpAppliedLife&&gameTime>=evoDecoy.nextSync&&
       (evoDecoy.owners.find(me->id)==evoDecoy.owners.end()||evoDecoy.pending)) {
        evoDecoy.nextSync=gameTime+.75f;
        net.sendModeInput("MI ED Q "+std::to_string(pvpm.epoch)+" "+std::to_string(me->life)+" 0");
    }
}

bool Game::evoDecoyBot(Enemy& e,WeaponState& w,float dt) {
    if(!(pvpEvolutionOn()||juggernautOn())||pvpm.over||!authority(net)||!e.alive||std::fabs(e.vel.y)>.001f)return false;
    if(e.pos.y-groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,0)>.08f)return false;
    auto* bot=pvpm.find(e.pvpBotId);if(!bot||!bot->alive)return false;
    const auto& def=WEAPONS[e.operatorWeapon];if(def.kind)return false;
    float nearest=40.f;const Vec3 eye=e.pos+Vec3(0,1.45f,0);
    for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.id!=bot->id&&!pvpm.sameSide(*bot,p)) {
        const float distance=length(p.pos-e.pos);
        if(distance<nearest&&lineOfSight(eye,p.pos+Vec3(0,1.35f,0)))nearest=distance;
    }
    if(nearest<18&&bot->id%3==0&&pvpm.t>4&&int(pvpm.t*2+bot->id)%13==0) {
        auto own=evoDecoy.owners.find(bot->id);
        if(own!=evoDecoy.owners.end()&&own->second.charges)evoDecoyActivate(bot->id,bot->life,own->second.request+1);
    }
    const auto& skill=botSkillDef(pvpBotSkill(bot->id));
    EvoDecoyOwner* target=nullptr;
    for(auto& pair:evoDecoy.owners) {
        auto& d=pair.second;const float distance=length(d.pos-e.pos);
        if(d.owner==bot->id||!d.active||pvpm.t<d.started+.25f||pvpm.t>=d.until||distance>=nearest)continue;
        if(juggernautOn())if(const auto* owner=pvpm.find(d.owner))if(pvpm.sameSide(*bot,*owner))continue;
        if(std::fabs(botWrap(botYawTo(e.pos,d.pos)-e.yaw))>deg2rad(skill.viewHalf))continue;
        if(lineOfSight(eye,d.pos+Vec3(0,1.35f,0))){target=&d;nearest=distance;}
    }
    e.mind.decoyNotice=target?e.mind.decoyNotice+dt:0;
    if(!target||e.mind.decoyNotice<skill.reaction)return false;   // same first-sight delay as a real enemy
    const Vec3 aim=target->pos+Vec3(0,1.35f,0);
    const bool aimed=std::fabs(botTurn(e.yaw,e.mind.turnVel,botYawTo(eye,aim),skill,dt))<botAimTolerance(nearest);
    e.operatorPitch=botPitchTo(eye,aim);
    aiAccelerate(e,{},dt);bot->pos=e.pos;e.reaction=std::max(0.f,e.reaction-dt);
    w.cooldown=std::max(0.f,w.cooldown-dt);if(w.reloading)reloadAdvance(w,e.operatorWeapon,dt*std::min(1.5f,evolutionChaosReloadMul()/pvpm.evolutionReloadScale(bot->id)));
    if(w.mag<=0&&!w.reloading)reloadStart(w,e.operatorWeapon);
    if(aimed&&e.reaction<=0&&w.cooldown<=0&&!w.reloading&&w.mag>0&&nearest<def.range) {
        --w.mag;w.cooldown=weaponShotCooldown(w,e.operatorWeapon,def.rpm);e.reaction=skill.pauseMin;
        e.muzzleFlash=.075f;++e.presentation.shot;pvpm.noteFire(bot->id,false,false);
        addTracer(enemyMuzzleWorld(e,gameTime),aim,0,e.operatorWeapon);
        audio.playAt(def.pellets>1?SND_SHOTGUN:SND_RIFLE,eye,cameraPos(),cameraRight(),.4f);
        EvolutionDecoyAccess::end(*this,*target,bot->id);
    }
    e.presentation.flags=WP_AIM|(w.reloading?WP_RELOAD:0)|(w.cooldown>0?WP_FIRE:0);
    e.presentation.phase=w.reloading?w.rl.phase:RP_NONE;return true;
}
