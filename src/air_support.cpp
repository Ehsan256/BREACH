#include "game.h"
#include "mapdef.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace {
float airRand(float a,float b){static unsigned seed=0x7a1b2c3d;seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return a+(b-a)*(seed&65535)/65535.f;}
std::string safeName(const std::string& value) {
    std::string out;for(unsigned char c:value)if(c>=32&&c<127&&out.size()<24)out+=(char)c;
    return out.empty()?"PLAYER":out;
}
}

int Game::gadgetSlots() const {return huntOn()?3:pvpEvolutionOn()?1:worldWarOn()?5:pvpOn()?7:6;}
int Game::gadgetSlot(int slot) const {
    if(huntOn())return clampInt(slot,GT_FRAG,GT_SMOKE);
    if(pvpEvolutionOn())return GT_DRONE;
    if(worldWarOn()){const int v[]={GT_FRAG,GT_SMOKE,GT_AIR,GT_GUNSHIP,GT_ANTIAIR};return v[clampInt(slot,0,4)];}
    if(!pvpOn()&&slot>=3)return slot==3?GT_AIR:slot==4?GT_GUNSHIP:GT_ANTIAIR;
    return clampInt(slot,0,GT_COUNT-1);
}
bool Game::airAvailable() const {return !huntOn()&&!pvpEvolutionOn()&&!(pvpOn()&&pvpm.over)&&!(gameMode==MODE_EXTRACTION&&ex.result);}
bool Game::airRay(const Vec3& origin,const Vec3& direction,float limit,float& distance,Vec3& normal) const {
    // GoldSource movement hulls seal the sky and the exterior as solid. Aerial
    // sensors and falling ordnance instead query its actual visible surfaces;
    // the existing triangle BVH excludes sky/clip brushes but retains roofs.
    if(std::strcmp(mapDef(mapIndex).key,"sirocco")==0&&ballisticWorld.ready())return ballisticWorld.ray(origin,direction,limit,distance,normal);
    return rayWorld(origin,direction,limit,distance,normal);
}
int Game::airLife(int owner) const {
    if(pvpOn()){const auto* p=pvpm.find(owner);return p?p->life:0;}
    // A Blackwater revive is not a new spawn and must never refill support.
    if(gameMode==MODE_EXTRACTION)return 1;
    if(net.active()){const auto* p=net.findById(owner);return p?p->deaths+1:0;}
    return netDeaths+1;
}
bool Game::airReserve(int owner,int life) {
    if(net.isHost()&&!throwEpoch)throwReset();
    if(!airAvailable()||(net.active()&&!net.isHost())||life<=0||life!=airLife(owner)||air.strikes.size()>=32)return false;
    if(pvpOn()){const auto* p=pvpm.find(owner);if(!p||!p->present||!p->alive||p->health<=0)return false;}
    else if(net.active()){const auto* p=net.findById(owner);if(!p||!p->alive||p->health<=0)return false;}
    else if(player.health<=0||state!=ST_PLAY)return false;
    if(gameMode==MODE_EXTRACTION&&!extractionActive(owner))return false;
    auto it=air.spentLife.find(owner);if(it!=air.spentLife.end()&&it->second>=life)return false;
    air.spentLife[owner]=life;return true;
}
void Game::airBegin(const Grenade& g,float age) {
    if(!airAvailable()||air.strikes.size()>=32)return;
    const int id=g.throwId?g.throwId:throwNext++;
    for(const auto& s:air.strikes)if(s.id==id)return;
    AirStrike s;s.id=id;s.owner=g.throwOwner?g.throwOwner:(net.active()?net.myId():pvpOn()?pvpLocalId():1);
    s.life=g.airLife;s.team=g.throwTeam;s.pos=g.pos;s.age=age;s.ww2=worldWarOn();
    // A marker that times out after falling out of bounds still resolves to a
    // physical surface. Roofs remain roofs; never teleport it through a ceiling.
    float hit;Vec3 normal;
    if(airRay(s.pos+Vec3(0,.15f,0),{0,-1,0},100,hit,normal))s.pos.y+=.15f-hit+.08f;
    if(!palaceAirTarget(s.pos)) {
        if(s.owner==gunshipLocalId()&&age<AIR_WARNING)addFeed("AIR SUPPORT / COURTYARD TARGETS ONLY",{1,.65f,.25f});
        return;
    }
    s.name=playerName;
    if(pvpOn()){if(const auto* p=pvpm.find(s.owner)){s.team=p->team;s.name=p->name;}}
    else if(const auto* p=net.findById(s.owner)){s.team=p->team;s.name=p->name;}
    s.name=safeName(s.name);air.strikes.push_back(s);throwDead[id]|=8;
    if(age<AIR_WARNING){audio.playAt(SND_WAVE_START,s.pos,cameraPos(),cameraRight(),.55f,1.35f);addFeed("AIR SUPPORT / "+s.name+" / PURPLE SMOKE",{.8f,.45f,1});}
}

bool Game::airExposed(const AirStrike& s,const Vec3& feet) const {
    if(!palaceAirTarget(s.pos)||!palaceAirTarget(feet))return false;
    const float dx=feet.x-s.pos.x,dz=feet.z-s.pos.z;
    if(dx*dx+dz*dz>AIR_RADIUS*AIR_RADIUS||std::fabs(feet.y-s.pos.y)>8)return false;
    float hit;Vec3 normal;
    // Solid roofs give real cover. Smoke is not solid cover and must not
    // cancel its own strike (lineOfSight intentionally includes smoke).
    return !airRay(feet+Vec3(0,1.75f,0),{0,1,0},160,hit,normal);
}
void Game::airDamage(AirStrike& s) {
    if(net.active()&&!net.isHost())return;
    const float scale=s.gunship?GUNSHIP_DAMAGE_SCALE:1.f;
    const float playerDamage=95.f*scale;
    const int weapon=s.gunship?GUNSHIP_WEAPON:AIR_WEAPON;
    if(pvpOn()) {
        for(auto& p:pvpm.pl)if(p.present&&p.alive&&p.health>0) {
            auto key=std::make_pair(p.id,p.life);
            if(s.hit.count(key)||!airExposed(s,p.pos))continue;
            // Retain the original side after a disconnect. Never convert a
            // departing teammate's marker into unowned friendly-fire damage.
            if(!s.gunship&&p.id!=s.owner&&pvpm.teamMode()&&p.team==s.team)continue;
            int owner=pvpm.find(s.owner)?s.owner:-1;
            if(pvpDamage(owner,p.id,playerDamage,false,s.pos,weapon))s.hit.insert(key);
        }
        return;
    }
    const bool saved=creditKill;creditKill=s.owner==(net.active()?net.myId():1);
    hfx.shooter=s.name;hfx.srcTag=s.gunship?"C130 GUNSHIP":"AIR SUPPORT";hfx.shooterWeapon=-1;
    for(size_t i=0;i<enemies.size();i++) {
        auto& e=enemies[i];if(!e.alive||!airExposed(s,e.pos))continue;
        // Every spawned AI has a stable spawn ID; do not key by a reusable vector slot.
        auto key=std::make_pair(-1-e.netId,0);if(s.hit.count(key))continue;
        s.hit.insert(key);damageEnemy(e,.95f*scale*e.maxHealth,false,e.pos+Vec3(0,1,0),false,weapon);
        if(!e.alive&&!creditKill&&net.isHost()){
            if(auto* owner=net.findById(s.owner)){owner->kills++;net.sendThrowable("TK "+std::to_string(throwEpoch)+" "+std::to_string(e.netId),true,s.owner);}
            if(e.creature<0)kills++; // Extraction already counts its shared campaign kills.
        }
    }
    creditKill=saved;hfx.srcTag=nullptr;hfx.shooter.clear();hfx.shooterWeapon=-1;
    // Purple support protects co-op teammates; C130 explicitly damages every exposed player.
    if(net.active()) {
        for(const auto& p:net.players())if(p.alive&&(s.gunship||net.blastEligible(s.owner,p.id,s.team))) {
            Vec3 at=p.local?player.pos:Vec3(p.x,p.y,p.z);auto key=std::make_pair(p.id,airLife(p.id));
            if(!s.hit.count(key)&&airExposed(s,at)){s.hit.insert(key);if(s.gunship)net.damageClient(p.id,playerDamage,s.pos.x,s.pos.z);else net.blastHit(s.owner,p.id,playerDamage,s.pos.x,s.pos.z,s.team,weapon);}
        }
    } else if(player.health>0&&airExposed(s,player.pos)) {
        auto key=std::make_pair(1,airLife(1));if(!s.hit.count(key)){s.hit.insert(key);damagePlayer(playerDamage,s.pos);}
    }
}

void Game::airUpdate(float dt) {
    if(!std::isfinite(dt)||dt<0)return;
    if(!airAvailable()){air.strikes.clear();return;}
    air.syncT+=dt;
    for(auto& s:air.strikes) {
        s.age+=std::min(dt,.1f);s.puff+=dt;
        if(s.age<AIR_WARNING+AIR_BARRAGE&&s.puff>=.09f&&fxRoom(48)) {
            s.puff=0;
            for(int i=0;i<3;i++) {
                Particle p;p.pos=s.pos+Vec3(airRand(-.5f,.5f),.25f,airRand(-.5f,.5f));
                p.vel={airRand(-.8f,.8f),airRand(1.1f,2.2f),airRand(-.8f,.8f)};
                p.color=s.gunship?Vec3(.82f,.035f,.018f):Vec3(.48f,.08f,.64f);p.life=p.maxLife=3.5f;p.size0=.7f;p.size1=3.5f;p.alpha=.6f;p.additive=0;p.texKind=3;p.drag=.25f;
                fx.ps.push_back(p);
            }
        }
        if(!s.flyby&&s.age>=AIR_WARNING-1.5f){s.flyby=true;audio.playAt(SND_EX_ROTORS,s.pos+Vec3(0,12,0),cameraPos(),cameraRight(),.65f,s.ww2?.8f:1.3f);}
        for(;s.impacts<7&&s.age>=AIR_WARNING+s.impacts*.34f;s.impacts++) {
            const float a=s.impacts*2.39996f,r=s.impacts?2.5f+(s.impacts%3)*2.1f:0;
            Vec3 at=s.pos+Vec3(std::cos(a)*r,0,std::sin(a)*r);float hit;Vec3 normal;
            if(!palaceAirTarget(at))continue;
            Vec3 above=at+Vec3(0,90,0);if(airRay(above,{0,-1,0},100,hit,normal))at=above+Vec3(0,-hit+.12f,0);
            palaceBlast(at,5.5f); // Gameplay must not depend on the particle budget.
            if(fxRoom(100))explodeFx(at,5.5f);else combatBlast(at,5.5f);
            audio.playAt(SND_EXPLOSION,at,cameraPos(),cameraRight(),.9f,.75f+.04f*s.impacts);
            audio.playAt(SND_EXPLODE_TAIL,at,cameraPos(),cameraRight(),.5f,.8f);
            LightFx light;light.pos=at+Vec3(0,1,0);light.color={1,.43f,.12f};light.radius=14;light.t=light.maxT=.3f;lightFx.push_back(light);
        }
        if(s.age>=AIR_WARNING&&s.age<AIR_WARNING+AIR_BARRAGE)airDamage(s);
    }
    air.strikes.erase(std::remove_if(air.strikes.begin(),air.strikes.end(),[](const AirStrike& s){return s.age>=AIR_LIFETIME;}),air.strikes.end());
    for(auto it=air.spentLife.begin();it!=air.spentLife.end();) {
        if(net.active()&&!net.findById(it->first))it=air.spentLife.erase(it);else ++it;
    }
}
void Game::airSync(bool reliable) {
    if(!reliable&&air.syncT<.25f)return;air.syncT=0;
    for(const auto& s:air.strikes) {
        std::ostringstream out;out<<std::fixed<<std::setprecision(3)<<"TX "<<throwEpoch<<' '<<s.id<<' '<<s.owner<<' '<<s.team<<' '<<s.life<<' '<<s.age<<' '<<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<((s.ww2?1:0)|(s.gunship?2:0))<<' '<<std::quoted(s.name);
        net.sendThrowable(out.str(),reliable);
    }
}
bool Game::airRead(const std::string& line) {
    if(!airAvailable()||!net.active()||net.isHost()||line.size()>256)return false;
    if(line.rfind("TK ",0)==0) {
        std::istringstream ack(line.substr(3));int epoch,id;std::string extra;
        if(!(ack>>epoch>>id)||ack>>extra||epoch!=throwEpoch||id<=0||id>10000000||!air.creditedEnemies.insert(id).second)return false;
        netKills++;hudFxHitmarker(false,true);hudFxHitConfirm(false,true,false);
        while(air.creditedEnemies.size()>1024)air.creditedEnemies.erase(air.creditedEnemies.begin());
        return true;
    }
    std::istringstream in(line);std::string tag,extra;int epoch,era;AirStrike s;
    if(!(in>>tag>>epoch>>s.id>>s.owner>>s.team>>s.life>>s.age>>s.pos.x>>s.pos.y>>s.pos.z>>era>>std::quoted(s.name))||in>>extra||tag!="TX"||epoch!=throwEpoch||s.id<=0||s.owner<=0||s.team< -1||s.team>1||s.life<1||s.life>10000000||(era<0||era>3)||!std::isfinite(s.age+s.pos.x+s.pos.y+s.pos.z)||s.age<0||s.age>=AIR_LIFETIME||length(s.pos)>100000||s.name!=safeName(s.name))return false;
    s.ww2=(era&1)!=0;s.gunship=(era&2)!=0;
    if(!palaceAirTarget(s.pos))return false;
    for(auto& current:air.strikes)if(current.id==s.id){current.age=std::max(current.age,s.age);current.pos=s.pos;current.owner=s.owner;current.team=s.team;current.life=s.life;current.name=s.name;current.ww2=s.ww2;current.gunship=s.gunship;return true;}
    if(throwDead[s.id]&8)return false; // finished strikes cannot be resurrected by a delayed snapshot
    throwDead[s.id]|=9;
    // A late observer sees current smoke/aircraft, never a replay of old impacts.
    s.impacts=s.age<AIR_WARNING?0:std::min(7,1+(int)((s.age-AIR_WARNING)/.34f));
    s.flyby=s.age>=AIR_WARNING-1.5f;
    if(air.strikes.size()>=32)return false;
    air.strikes.push_back(s);return true;
}
