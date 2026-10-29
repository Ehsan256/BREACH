#include "game.h"
#include "extraction_assets.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
bool validPosition(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::fabs(p.x)<128&&p.y>=-3&&p.y<64&&p.z>-400&&p.z<80;}
bool validFloat(float n,float lo,float hi){return std::isfinite(n)&&n>=lo&&n<=hi;}
constexpr float GRAVITY=5.f;
bool toxicBodyHit(Vec3 from,Vec3 dir,Vec3 feet,float limit,float& hit) {
    // Swept projectile sphere against the physical rounded operator silhouette.
    // A box's diagonal corners would turn a clear near-miss into a body impact.
    Vec3 a=feet+Vec3(0,.43f,0),b=feet+Vec3(0,1.37f,0);const float r=.48f;
    Vec3 closest(from.x,clampf(from.y,a.y,b.y),from.z);
    if(length2(from-Vec3(feet.x,closest.y,feet.z))<=r*r){hit=0;return true;}
    float best=limit,dx=from.x-feet.x,dz=from.z-feet.z;
    float aa=dir.x*dir.x+dir.z*dir.z,bb=dx*dir.x+dz*dir.z,cc=dx*dx+dz*dz-r*r;
    if(aa>1e-8f&&bb*bb-aa*cc>=0){float t=(-bb-std::sqrt(bb*bb-aa*cc))/aa;float y=from.y+dir.y*t;if(t>=0&&t<best&&y>=a.y&&y<=b.y)best=t;}
    for(Vec3 end:{a,b}){float t;if(raySphere(from,dir,end,r,t)&&t>=0&&t<best)best=t;}
    if(best>=limit)return false;hit=best;return true;
}
}
std::string exAttackEncode(int epoch,const ExAttackEvent& e) {
    std::ostringstream s;s.setf(std::ios::fixed);s.precision(3);
    s<<"XE "<<epoch<<' '<<e.id<<' '<<e.kind<<' '<<e.source<<' '<<e.pos.x<<' '<<e.pos.y<<' '<<e.pos.z<<' '<<e.radius<<' '<<e.intensity;return s.str();
}
bool exAttackDecode(const std::string& line,int epoch,ExAttackEvent& e) {
    std::istringstream s(line);std::string tag,extra;int run;ExAttackEvent next;
    if(!(s>>tag>>run>>next.id>>next.kind>>next.source>>next.pos.x>>next.pos.y>>next.pos.z>>next.radius>>next.intensity)||tag!="XE"||run!=epoch||s>>extra)return false;
    if(next.id<=0||next.id>10000000||next.kind<0||next.kind>=EX_FX_COUNT||next.source<0||next.source>=XC_COUNT||!validPosition(next.pos)||!validFloat(next.radius,.1f,20)||!validFloat(next.intensity,.1f,3))return false;
    e=next;return true;
}
std::string exProjectilesEncode(int epoch,int seq,const std::vector<ExToxicProjectile>& projectiles) {
    std::ostringstream s;s.setf(std::ios::fixed);s.precision(2);s<<"XP "<<epoch<<' '<<seq<<' '<<projectiles.size();
    for(const auto& p:projectiles)s<<' '<<p.id<<' '<<p.source<<' '<<p.pos.x<<' '<<p.pos.y<<' '<<p.pos.z<<' '<<p.vel.x<<' '<<p.vel.y<<' '<<p.vel.z<<' '<<p.life<<' '<<p.radius;
    return s.str();
}
bool exProjectilesDecode(const std::string& line,int epoch,int& seq,std::vector<ExToxicProjectile>& projectiles) {
    std::istringstream s(line);std::string tag,extra;int run,q,n;
    if(!(s>>tag>>run>>q>>n)||tag!="XP"||run!=epoch||q<=seq||q>10000000||n<0||n>8)return false;
    std::vector<ExToxicProjectile> next;next.reserve(n);
    for(int i=0;i<n;i++) {
        ExToxicProjectile p;
        if(!(s>>p.id>>p.source>>p.pos.x>>p.pos.y>>p.pos.z>>p.vel.x>>p.vel.y>>p.vel.z>>p.life>>p.radius))return false;
        if(p.id<=0||p.id>10000000||p.source<0||p.source>=XC_COUNT||!validPosition(p.pos)||!validFloat(p.life,0,4)||!validFloat(p.radius,.1f,5))return false;
        for(float v:{p.vel.x,p.vel.y,p.vel.z})if(!validFloat(v,-100,100))return false;
        for(const auto& old:next)if(old.id==p.id)return false;
        next.push_back(p);
    }
    if(s>>extra)return false;seq=q;projectiles=std::move(next);return true;
}
void Game::extractionAttackEvent(int kind,const Vec3& pos,float radius,int source,float intensity) {
    if(net.active()&&!net.isHost())return;
    ExAttackEvent event;event.id=exCombat.nextEvent++;event.kind=kind;event.pos=pos;event.radius=radius;event.source=source;event.intensity=intensity;
    extractionPresentAttack(event);exCombat.presented++;
    if(net.active())net.sendExtraction(exAttackEncode(ex.epoch,event),true);
}
void Game::extractionCombatLine(const std::string& line) {
    if(!net.active()||net.isHost())return;
    if(line.rfind("XP ",0)==0){exProjectilesDecode(line,ex.epoch,exCombat.projectileSeq,exCombat.projectiles);return;}
    ExAttackEvent e;if(!exAttackDecode(line,ex.epoch,e))return;
    if(std::find(exCombat.seenEvents.begin(),exCombat.seenEvents.end(),e.id)!=exCombat.seenEvents.end())return;
    if(e.id+256<exCombat.nextEvent)return;
    exCombat.nextEvent=std::max(exCombat.nextEvent,e.id+1);
    exCombat.seenEvents.push_back(e.id);if(exCombat.seenEvents.size()>256)exCombat.seenEvents.pop_front();
    extractionPresentAttack(e);exCombat.presented++;
}
void Game::extractionLaunchToxic(const Enemy& enemy) {
    if((net.active()&&!net.isHost())||exCombat.projectiles.size()>=8)return;
    Vec3 origin=extractionAttackMouth(enemy),target=enemy.atkAim+Vec3(0,.08f,0);
    // A mouth clipped into cover must not launch from its far side.
    if(!lineOfSight(enemy.pos+Vec3(0,.6f,0),origin)||circleBlocked(origin.x,origin.z,origin.y,.12f,.12f,0))return;
    float flight=clampf(length(target-origin)/17.f,.45f,1.65f);
    ExToxicProjectile p;p.id=exCombat.nextProjectile++;p.source=enemy.creature;p.pos=origin;
    p.vel=(target-origin)/flight+Vec3(0,.5f*GRAVITY*flight,0);p.life=2.4f;p.radius=2.8f+enemy.exPhase*.5f;p.damage=EX_CREATURES[enemy.creature].damage;
    exCombat.projectiles.push_back(p);exCombat.syncT=0;
    extractionAttackEvent(EX_FX_POISON_LAUNCH,origin,.5f,enemy.creature,1);
}
void Game::extractionCombatUpdate(float dt) {
    dt=clampf(dt,0,.1f);bool authority=!net.active()||net.isHost();
    if(ex.result){exCombat.projectiles.clear();extractionUpdateCombatEffects(dt);return;}
    auto team=extractionTeam();
    for(auto& p:exCombat.projectiles) {
        if(p.life<=0)continue;
        // Cosmetic client extrapolation never performs a hit or damage event.
        if(!authority){float h=std::min(dt,p.life);p.pos+=p.vel*h+Vec3(0,-.5f*GRAVITY*h*h,0);p.vel.y-=GRAVITY*h;p.life-=h;continue;}
        for(float remaining=dt;remaining>.00001f&&p.life>0;) {
            float h=std::min(.02f,remaining);remaining-=h;
            Vec3 from=p.pos,to=from+p.vel*h+Vec3(0,-.5f*GRAVITY*h*h,0),delta=to-from;
            float distance=length(delta),best=distance;Vec3 normal;bool hit=false;int targetId=0;
            Vec3 dir=distance>.00001f?delta/distance:Vec3(0,-1,0);
            for(Vec3 offset:{Vec3(),Vec3(.13f,0,0),Vec3(-.13f,0,0),Vec3(0,.13f,0),Vec3(0,-.13f,0)}) {
                float t;Vec3 n;if(rayWorld(from+offset,dir,distance,t,n)&&t<best){best=t;normal=n;hit=true;targetId=0;}
            }
            for(const auto& player:team)if(player.alive) {
                float t;if(toxicBodyHit(from,dir,player.pos,best,t)){best=t;normal=-dir;hit=true;targetId=player.id;}
            }
            float ground=groundHeightAt(to.x,to.z,.13f,from.y)+.12f;
            if(to.y<=ground&&from.y>=ground){float t=distance*clampf((from.y-ground)/std::max(.0001f,from.y-to.y),0,1);if(t<best){best=t;normal={0,1,0};hit=true;targetId=0;}}
            p.vel.y-=GRAVITY*h;p.life=std::max(0.f,p.life-h);
            p.pos=hit?from+dir*best:to;
            if(hit) {
                Vec3 impact=p.pos+normal*.18f;
                if(targetId)for(const auto& pl:team)if(pl.id==targetId)impact=pl.pos+Vec3(0,.04f,0);
                // A wall splash stays at the real contact point, while its toxic
                // runoff settles on the first floor below. Never render a flat
                // damage pool floating at mouth height or behind solid cover.
                Vec3 pool=impact;pool.y=groundHeightAt(pool.x,pool.z,.13f,impact.y,0)+.04f;
                if(impact.y-pool.y<=4.f&&pool.y<=impact.y+.05f&&lineOfSight(impact,pool))
                    extractionHazard(pool,p.radius,p.damage,0,5,0);
                extractionAttackEvent(EX_FX_POISON_IMPACT,impact,p.radius,p.source,1);
                p.life=0;exCombat.syncT=0;
            }
            if(!validPosition(p.pos))p.life=0;
        }
    }
    exCombat.projectiles.erase(std::remove_if(exCombat.projectiles.begin(),exCombat.projectiles.end(),[](const ExToxicProjectile& p){return p.life<=0;}),exCombat.projectiles.end());
    if(authority&&net.active()) {
        exCombat.syncT-=dt;
        if(exCombat.syncT<=0){net.sendExtraction(exProjectilesEncode(ex.epoch,++exCombat.projectileSeq,exCombat.projectiles),false);exCombat.syncT=.10f;}
    }
    extractionUpdateCombatEffects(dt);
}
