#include "game.h"
#include "evolution_dogs.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <sstream>

namespace {
bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&length2(v)<1.e10f;}
bool active(const EvoDog& d){return d.phase==DOG_CHASING||d.phase==DOG_REVEALING;}
Vec3 forward(float y){return {-std::sin(y),0,-std::cos(y)};}
}
std::string evoDogsEncode(int epoch,const EvoDogOwner& o){
    std::ostringstream s;s.setf(std::ios::fixed);s.precision(3);
    s<<"KD S "<<epoch<<' '<<o.owner<<' '<<o.life<<' '<<o.revision<<' '<<o.request<<' '<<o.charges<<' '<<o.dogs.size();
    for(const auto& d:o.dogs)s<<' '<<d.serial<<' '<<d.target<<' '<<d.targetLife<<' '<<d.phase<<' '<<d.health<<' '<<d.started<<' '<<d.reached<<' '<<d.ended<<' '<<d.yaw<<' '<<d.gait<<' '<<d.pos.x<<' '<<d.pos.y<<' '<<d.pos.z;
    return s.str();
}
bool evoDogsDecode(const char* text,int& epoch,EvoDogOwner& out){
    if(!text||std::strncmp(text,"KD S ",5)||std::strlen(text)>990)return false;
    std::istringstream s(text+5);int e,n;EvoDogOwner o;std::string extra;
    if(!(s>>e>>o.owner>>o.life>>o.revision>>o.request>>o.charges>>n)||e<1||o.owner<1||o.owner>100000||o.life<1||o.revision<1||o.revision>100000000||o.request<0||o.request>10000000||o.charges<0||o.charges>3||n<0||n>3||n!=3-o.charges)return false;
    std::set<int> ids;
    for(int i=0;i<n;i++){
        EvoDog d;
        if(!(s>>d.serial>>d.target>>d.targetLife>>d.phase>>d.health>>d.started>>d.reached>>d.ended>>d.yaw>>d.gait>>d.pos.x>>d.pos.y>>d.pos.z))return false;
        if(d.serial<1||d.serial>o.request||!ids.insert(d.serial).second||d.target<1||d.target>100000||d.target==o.owner||d.targetLife<1||d.phase<DOG_CHASING||d.phase>DOG_EXPIRED||!finite(d.pos)||
           !std::isfinite(d.health+d.started+d.reached+d.ended+d.yaw+d.gait)||d.health<0||d.health>EVO_DOG_HEALTH||d.started<0||d.started>1000000||d.reached<0||d.reached>d.started+EVO_DOG_LIFETIME+.01f||d.ended<0||d.ended>d.started+EVO_DOG_LIFETIME+EVO_DOG_REVEAL+1||std::fabs(d.yaw)>100||d.gait<0||d.gait>100000)return false;
        if((active(d)&&d.health<=0)||(d.phase==DOG_DOWN&&d.health!=0)||(d.phase==DOG_CHASING&&d.reached!=0)||(d.phase==DOG_REVEALING&&(d.reached<d.started||d.ended!=0)))return false;
        d.visual=d.pos;o.dogs.push_back(d);
    }
    if(s>>extra)return false;epoch=e;out=std::move(o);return true;
}
bool evoDogRay(const EvoDog& d,Vec3 ro,Vec3 rd,float range,float& hit,float padding){
    if(!active(d)||!finite(ro)||!finite(rd)||!std::isfinite(range)||range<=0)return false;
    // Oriented body/head bounds follow the exact small model, not a standing player capsule.
    const auto inv=Mat4::rotationY(-d.yaw);ro=inv.transformDir(ro-d.pos);rd=inv.transformDir(rd);
    const float p=clampf(padding,0,.12f);float a,b;bool found=false;hit=range;
    for(const AABB box:{AABB{{-.22f-p,.16f,-.40f-p},{.22f+p,.76f,.43f+p}},AABB{{-.17f-p,.65f,-.79f-p},{.17f+p,1.10f,-.25f+p}}})
        if(rayAABB(ro,rd,box,a,b)&&b>.01f&&a<hit){hit=std::max(.01f,a);found=true;}
    return found;
}
struct EvolutionDogAccess {
    static void publish(Game& g,EvoDogOwner& o,bool reliable){++o.revision;if(g.net.isHost())g.net.sendPvp(evoDogsEncode(g.pvpm.epoch,o),reliable);}
    static void sync(Game& g){
        if(g.evoDogs.epoch!=g.pvpm.epoch){g.evoDogs=EvoDogState();g.evoDogs.epoch=g.pvpm.epoch;}
        if(g.net.active()&&!g.net.isHost())return;
        for(const auto& p:g.pvpm.pl)if(p.present&&p.life>0){
            auto& o=g.evoDogs.owners[p.id];if(o.life!=p.life){o=EvoDogOwner();o.owner=p.id;o.life=p.life;publish(g,o,true);}
        }
    }
    static void end(Game& g,EvoDog& d,int phase){d.phase=phase;d.ended=g.pvpm.t;d.path.clear();}
    static bool damage(Game& g,EvoDogOwner& o,EvoDog& d,float amount){
        if(!active(d)||!std::isfinite(amount)||amount<=0)return false;
        d.health=std::max(0.f,d.health-amount);if(d.health<=0){end(g,d,DOG_DOWN);if(o.owner==g.pvpLocalId())g.addFeed("TRACKER LOST",{1,.58f,.30f});}
        publish(g,o,true);return true;
    }
};
bool Game::evoDogsOn()const{return pvpEvolutionOn()&&matchApplied.evolutionDogs;}
void Game::evoDogsReset(){evoDogs=EvoDogState();}
int Game::evoDogsCharges()const{
    if(!evoDogsOn()||pvpm.over)return 0;
    const auto* p=pvpm.find(pvpLocalId());const auto i=evoDogs.owners.find(pvpLocalId());
    if(!p||!p->alive||p->life!=pvpAppliedLife||i==evoDogs.owners.end()||i->second.life!=p->life)return 0;
    return std::max(0,i->second.charges-(evoDogs.pending?1:0));
}
bool Game::evoDogsReveal(int owner,int target)const{
    if(!evoDogsOn()||pvpm.over)return false;
    const auto* p=pvpm.find(owner);const auto* q=pvpm.find(target);const auto it=evoDogs.owners.find(owner);
    if(!p||!q||!p->present||!p->alive||!q->present||!q->alive||it==evoDogs.owners.end()||it->second.life!=p->life)return false;
    for(const auto& d:it->second.dogs)if(d.target==target&&d.targetLife==q->life&&d.phase==DOG_REVEALING&&d.health>0&&pvpm.t>=d.reached&&pvpm.t<d.reached+EVO_DOG_REVEAL)return true;
    return false;
}
bool Game::evoDogsActivate(int id,int life,int request){
    if(!evoDogsOn()||pvpm.over||(net.active()&&!net.isHost())||request<1||request>10000000)return false;
    EvolutionDogAccess::sync(*this);auto* p=pvpm.find(id);auto it=evoDogs.owners.find(id);
    if(!p||!p->present||!p->alive||p->health<=0||p->life!=life||it==evoDogs.owners.end()||it->second.life!=life)return false;
    auto& o=it->second;if(request<=o.request)return false;o.request=request;
    const PvpPlayer* target=nullptr;float nearest=1.e10f;
    for(const auto& q:pvpm.pl)if(q.present&&q.alive&&q.health>0&&q.life>0&&q.id!=id){const float distance=length2(q.pos-p->pos);if(distance<nearest||(distance==nearest&&target&&q.id<target->id)){nearest=distance;target=&q;}}
    if(o.charges<1||!target){EvolutionDogAccess::publish(*this,o,true);return false;}
    const auto* peer=net.findById(id);float yaw=id==pvpLocalId()?player.yaw:peer?peer->yaw:0;
    Vec3 at;bool clear=false;
    for(float turn:{0.f,.8f,-.8f,1.6f,-1.6f,PI}){
        at=p->pos+forward(yaw+turn)*.95f;at.y=groundHeightAt(at.x,at.z,.27f,p->pos.y,STEP_HEIGHT);
        if(at.x<bounds.minX+.3f||at.x>bounds.maxX-.3f||at.z<bounds.minZ+.3f||at.z>bounds.maxZ-.3f||std::fabs(at.y-p->pos.y)>.65f||circleBlocked(at.x,at.z,at.y,.27f,1.1f,0)||!lineOfSight(p->pos+Vec3(0,.55f,0),at+Vec3(0,.55f,0)))continue;
        clear=true;break;
    }
    if(!clear){EvolutionDogAccess::publish(*this,o,true);return false;}
    EvoDog d;d.serial=request;d.target=target->id;d.targetLife=target->life;d.started=pvpm.t;d.pos=d.visual=at;d.yaw=yaw;
    o.dogs.push_back(d);--o.charges;EvolutionDogAccess::publish(*this,o,true);return true;
}
void Game::evoDogsRelease(){
    cooking=false;cookT=0;if(state!=ST_PLAY||!evoDogsOn()||evoDogsCharges()<1||evoDogs.pending||evoDogs.launchT>0)return;
    cancelReload();aiming=adsLatch=false;adsT=scopeFade=0;throwTimer=evoDogs.launchT=.42f;
    const int request=++evoDogs.request;audio.play(SND_SLIDE,.35f,0,.8f);
    if(net.active()&&!net.isHost()){evoDogs.pending=request;net.sendModeInput("MI KD L "+std::to_string(pvpm.epoch)+" "+std::to_string(pvpAppliedLife)+" "+std::to_string(request));}
    else if(!evoDogsActivate(pvpLocalId(),pvpAppliedLife,request)){evoDogs.launchT=0;addFeed("DOG NEEDS A CLEAR EXIT AND A LIVING TARGET",{.9f,.7f,.4f});}
}
bool Game::evoDogsRead(const char* line){
    if(!evoDogsOn())return false;int epoch;EvoDogOwner o;if(!evoDogsDecode(line,epoch,o)||epoch!=pvpm.epoch)return false;
    if(evoDogs.epoch!=epoch){evoDogsReset();evoDogs.epoch=epoch;}
    const auto* p=pvpm.find(o.owner);
    if(!p||p->life<o.life){if(evoDogs.deferred.size()<48)evoDogs.deferred.emplace_back(line);return true;}
    if(p->life!=o.life)return false;
    auto& old=evoDogs.owners[o.owner];
    if(old.life==o.life){
        if(o.revision<=old.revision||o.request<old.request||o.charges>old.charges||o.dogs.size()<old.dogs.size())return false;
        for(auto& d:o.dogs)for(const auto& prev:old.dogs)if(d.serial==prev.serial){
            if(d.target!=prev.target||d.targetLife!=prev.targetLife||d.started!=prev.started||d.health>prev.health+.001f||d.phase<prev.phase)return false;
            if(prev.phase==DOG_REVEALING&&std::fabs(d.reached-prev.reached)>.001f)return false;
            d.visual=prev.visual;d.stepSound=prev.stepSound;d.gait=std::max(d.gait,prev.gait);
            if(d.phase==DOG_DOWN&&prev.phase!=DOG_DOWN)audio.playAt(SND_HIT,d.pos,cameraPos(),cameraRight(),.45f,.85f);
        }
    }
    const bool rejected=o.owner==pvpLocalId()&&evoDogs.pending&&o.request>=evoDogs.pending&&std::none_of(o.dogs.begin(),o.dogs.end(),[&](const auto& d){return d.serial==evoDogs.pending;});
    old=std::move(o);
    if(rejected)addFeed("DOG NEEDS A CLEAR EXIT AND A LIVING TARGET",{.9f,.7f,.4f});
    if(old.owner==pvpLocalId()&&old.life==pvpAppliedLife){evoDogs.request=std::max(evoDogs.request,old.request);if(evoDogs.pending&&old.request>=evoDogs.pending)evoDogs.pending=0;}
    return true;
}
bool Game::evoDogsHit(int id,int life,int weapon,int request,int pellet,Vec3 ro,Vec3 rd,float range){
    if(!evoDogsOn()||pvpm.over||(net.active()&&!net.isHost())||weapon<0||weapon>=WEAPON_COUNT||request<1||request>10000000||!finite(ro)||!finite(rd)||!std::isfinite(range)||range<=0||range>2000||std::fabs(length2(rd)-1)>.03f)return false;
    auto* shooter=pvpm.find(id);auto it=evoDogs.owners.find(id);const auto& def=WEAPONS[weapon];
    if(!shooter||!shooter->present||!shooter->alive||shooter->health<=0||shooter->life!=life||it==evoDogs.owners.end()||it->second.life!=life)return false;
    // A pellet or delayed UDP hit from the just-fired gun can arrive after
    // another pellet promoted its owner. Match the existing decoy grace window.
    const bool justPromoted=shooter->evolutionStage>0&&shooter->evolution.event>0&&pvpm.t>=shooter->evolution.eventAt&&
        pvpm.t-shooter->evolution.eventAt<.45f&&weapon==pvpm.evolutionWeapon(shooter->evolutionStage-1);
    if(def.kind==2||(weapon!=pvpm.evolutionWeapon(shooter->evolutionStage)&&!justPromoted)||pellet<0||pellet>=std::max(1,std::min(32,def.pellets))||length2(ro-(shooter->pos+Vec3(0,1.5f,0)))>2.8f*2.8f||!lineOfSight(shooter->pos+Vec3(0,1.5f,0),ro))return false;
    if(id!=pvpLocalId())if(const auto* peer=net.findById(id)){Vec3 aim(-std::sin(peer->yaw)*std::cos(peer->pitch),std::sin(peer->pitch),-std::cos(peer->yaw)*std::cos(peer->pitch));if(dot(aim,rd)<.62f)return false;}
    auto& gate=it->second;if(request<gate.shotRequest)return false;
    if(request>gate.shotRequest){const float delay=weapon==W_KATANA?.25f:isBurstWeapon(weapon)?.035f:std::max(.018f,60.f/std::max(1.f,def.rpm)*.65f);if(pvpm.t-gate.shotAt<delay)return false;gate.shotRequest=request;gate.shotAt=pvpm.t;gate.shotWeapon=weapon;gate.pellets=0;}
    else if(gate.shotWeapon!=weapon||pvpm.t-gate.shotAt>.30f)return false;
    const auto bit=std::uint32_t(1)<<pellet;if(gate.pellets&bit)return false;gate.pellets|=bit;
    float distance=std::min(range,weapon==W_KATANA?3.9f:def.range),world;Vec3 normal;
    if(rayBallistic(ro,rd,distance,world,normal))distance=std::min(distance,world);
    for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.id!=id){
        float a,b;const AABB body{p.pos+Vec3(-.38f,0,-.38f),p.pos+Vec3(.38f,1.94f,.38f)};
        if(rayAABB(ro,rd,body,a,b)&&a>.025f)distance=std::min(distance,a);
    }
    EvoDogOwner* owner=nullptr;EvoDog* found=nullptr;
    for(auto& pair:evoDogs.owners)if(pair.first!=id)for(auto& d:pair.second.dogs){float hit;if(evoDogRay(d,ro,rd,distance,hit,id==pvpLocalId()?0:.09f)){distance=hit;owner=&pair.second;found=&d;}}
    if(!found)return false;
    const float damage=(weapon==W_KATANA?85.f:def.damage*chargeShotMul(id,weapon)*weaponFalloff(def,distance))*pvpEvolutionDamageMultiplier(weapon,distance);
    return EvolutionDogAccess::damage(*this,*owner,*found,damage);
}
bool Game::evoDogsShot(Vec3 ro,Vec3 rd,float range,int weapon,int request,int pellet,float& hit){
    if(!evoDogsOn()||pvpm.over)return false;bool found=false;hit=range;
    for(const auto& pair:evoDogs.owners)if(pair.first!=pvpLocalId())for(const auto& d:pair.second.dogs){float distance;if(evoDogRay(d,ro,rd,hit,distance)){hit=distance;found=true;}}
    if(!found)return false;
    if(!net.active()||net.isHost())evoDogsHit(pvpLocalId(),pvpAppliedLife,weapon,request,pellet,ro,rd,range);
    else{std::ostringstream s;s.precision(6);s<<"MI KD H "<<pvpm.epoch<<' '<<pvpAppliedLife<<' '<<request<<' '<<weapon<<' '<<pellet<<' '<<ro.x<<' '<<ro.y<<' '<<ro.z<<' '<<rd.x<<' '<<rd.y<<' '<<rd.z<<' '<<range;net.sendModeInput(s.str());}
    addImpact(ro+rd*hit,-rd,true);audio.playAt(SND_HIT,ro+rd*hit,cameraPos(),cameraRight(),.45f);return true;
}
void Game::evoDogsBlast(Vec3 origin,float radius,float damage,int weapon,int owner){
    if(!evoDogsOn()||pvpm.over||(net.active()&&!net.isHost())||!finite(origin)||!std::isfinite(radius+damage)||radius<=0||damage<=0)return;
    for(auto& pair:evoDogs.owners)for(auto& d:pair.second.dogs)if(active(d)){
        const float distance=length(d.pos-origin);if(distance>=radius||!lineOfSight(origin+Vec3(0,.18f,0),d.pos+Vec3(0,.5f,0)))continue;
        EvolutionDogAccess::damage(*this,pair.second,d,damage*(1-distance/radius)*pvpEvolutionDamageMultiplier(weapon,distance));
    }
}
void Game::evoDogsUpdate(float dt){
    if(!evoDogsOn()){if(evoDogs.epoch)evoDogsReset();return;}
    EvolutionDogAccess::sync(*this);const bool authority=!net.active()||net.isHost();dt=clampf(dt,0,.1f);
    const auto* me=pvpm.find(pvpLocalId());if(me&&me->life==pvpAppliedLife&&evoDogs.localLife!=me->life){evoDogs.localLife=me->life;evoDogs.pending=0;evoDogs.launchT=0;}
    evoDogs.launchT=std::max(0.f,evoDogs.launchT-dt);
    if(authority)for(auto i=net.evModeIn.begin();i!=net.evModeIn.end();){
        if(i->line.rfind("MI KD ",0)!=0){++i;continue;}
        std::istringstream s(i->line.substr(6));std::string op,extra;int epoch,life,request;
        if(s>>op>>epoch>>life>>request)if(epoch==pvpm.epoch){
            if(op=="L"&&!(s>>extra))evoDogsActivate(i->player,life,request);
            else if(op=="H"){int weapon,pellet;Vec3 ro,rd;float range;if((s>>weapon>>pellet>>ro.x>>ro.y>>ro.z>>rd.x>>rd.y>>rd.z>>range)&&!(s>>extra))evoDogsHit(i->player,life,weapon,request,pellet,ro,rd,range);}
            else if(op=="Q"&&!(s>>extra)){const auto* p=pvpm.find(i->player);if(p&&p->life==life&&pvpm.t>=evoDogs.queryAt){evoDogs.queryAt=pvpm.t+.25f;for(const auto& pair:evoDogs.owners)net.sendToPlayer(i->player,evoDogsEncode(pvpm.epoch,pair.second));}}
        }
        i=net.evModeIn.erase(i);
    }
    auto deferred=std::move(evoDogs.deferred);evoDogs.deferred.clear();for(const auto& s:deferred)evoDogsRead(s.c_str());
    if(!authority&&me&&pvpm.t>=evoDogs.queryAt){evoDogs.queryAt=pvpm.t+2;net.sendModeInput("MI KD Q "+std::to_string(pvpm.epoch)+" "+std::to_string(me->life)+" 0");}
    int pathBudget=2;
    for(auto& pair:evoDogs.owners){auto& o=pair.second;const auto* p=pvpm.find(o.owner);bool changed=false;
        for(auto& d:o.dogs){
            const auto* target=pvpm.find(d.target);
            if(authority&&active(d)){
                if(pvpm.over||!p||!p->present||!p->alive||p->life!=o.life||!target||!target->present||!target->alive||target->life!=d.targetLife||pvpm.t>=d.started+EVO_DOG_LIFETIME+EVO_DOG_REVEAL||
                   (d.phase==DOG_REVEALING&&pvpm.t>=d.reached+EVO_DOG_REVEAL)||(d.phase==DOG_CHASING&&pvpm.t>=d.started+EVO_DOG_LIFETIME)){
                    EvolutionDogAccess::end(*this,d,DOG_EXPIRED);changed=true;
                }else if(d.phase==DOG_CHASING&&dt>0){
                    Vec3 goal=target->pos;const bool direct=lineOfSight(d.pos+Vec3(0,.45f,0),goal+Vec3(0,.45f,0))&&std::fabs(goal.y-d.pos.y)<.65f;
                    if(!direct&&nav.ready()){
                        if(pvpm.t>=d.nextPath&&pathBudget>0){--pathBudget;d.nextPath=pvpm.t+.8f+(d.serial%3)*.12f;d.path.clear();d.waypoint=0;nav.findPath(d.pos,goal,d.path);}
                        while(d.waypoint<d.path.size()&&length2(d.path[d.waypoint]-d.pos)<.55f*.55f)++d.waypoint;
                        if(d.waypoint<d.path.size())goal=d.path[d.waypoint];
                    }
                    Vec3 direction=goal-d.pos;direction.y=0;const float distance=length(direction);if(distance>.01f)direction=direction/distance;
                    const Vec3 previous=d.pos;const int steps=std::max(1,(int)std::ceil(dt/.02f));
                    for(int sub=0;sub<steps;sub++){
                        Vec3 best=d.pos;float gain=-1.e20f;
                        for(float turn:{0.f,.65f,-.65f,1.2f,-1.2f}){Vec3 trial=d.pos;moveCircle(trial,.27f,Mat4::rotationY(turn).transformDir(direction)*std::min(distance,EVO_DOG_SPEED*dt/steps),1.1f,STEP_HEIGHT);const float progress=dot(trial-d.pos,direction);if(progress>gain){best=trial;gain=progress;}}
                        d.pos=best;const float ground=groundHeightAt(d.pos.x,d.pos.z,.27f,d.pos.y,STEP_HEIGHT);d.pos.y=std::max(ground,d.pos.y-10.f*dt/steps);
                    }
                    const Vec3 movement=d.pos-previous;const float moved=length(movement);d.gait+=moved/EVO_DOG_SPEED;
                    if(moved>.001f)d.yaw=std::atan2(-movement.x,-movement.z);
                    // Only contact on the same floor and an unobstructed nose-to-body ray starts the timer.
                    if(length2(target->pos-d.pos)<1.35f*1.35f&&std::fabs(target->pos.y-d.pos.y)<.65f&&lineOfSight(d.pos+Vec3(0,.6f,0),target->pos+Vec3(0,.8f,0))){d.phase=DOG_REVEALING;d.reached=pvpm.t;d.path.clear();changed=true;}
                }
            }
            if(!authority&&d.phase==DOG_CHASING&&length2(d.visual-d.pos)>.002f)d.gait+=dt;
            d.visual=authority?d.pos:lerp(d.visual,d.pos,1-std::exp(-dt*18));
            if(active(d)&&dt>0&&pvpm.t>=d.stepSound){d.stepSound=pvpm.t+(d.phase==DOG_CHASING?.22f:.7f);if(length2(d.visual-cameraPos())<30*30)audio.playAt(d.phase==DOG_CHASING?SND_FOOTSTEP:SND_UI_CLICK,d.visual,cameraPos(),cameraRight(),d.phase==DOG_CHASING?.22f:.35f,d.phase==DOG_CHASING?1.35f:.7f);}
        }
        if(authority&&changed)EvolutionDogAccess::publish(*this,o,true);
    }
    for(auto it=evoDogs.owners.begin();it!=evoDogs.owners.end();){
        const auto* p=pvpm.find(it->first);bool retired=!p||!p->present;
        for(const auto& d:it->second.dogs)if(active(d)||pvpm.t<d.ended+1)retired=false;
        if(retired)it=evoDogs.owners.erase(it);else ++it;
    }
    if(authority&&pvpm.t>=evoDogs.nextSync){evoDogs.nextSync=pvpm.t+.10f;for(auto& pair:evoDogs.owners)EvolutionDogAccess::publish(*this,pair.second,false);}
}
