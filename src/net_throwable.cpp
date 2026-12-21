#include "game.h"
#include "hunt_props.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>

namespace {
// Only fully formed, bounded host state may wait for its dependency. The real
// airRead parser remains responsible for applying geometry and gameplay state.
struct DeferredAirKey { int epoch=0,id=0,index=-1,seq=0; };
bool deferredAirKey(const std::string& line,DeferredAirKey& key) {
    if(line.size()>700)return false;
    std::istringstream in(line);std::string tag,extra;
    if(!(in>>tag>>key.epoch>>key.id)||key.epoch<=0||key.id<1||key.id>10000000)return false;
    auto point=[&](Vec3& p){return bool(in>>p.x>>p.y>>p.z)&&std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&length2(p)<100000000;};
    if(tag=="TU") {Vec3 at;if(!(in>>key.index)||key.index<0||key.index>=7||!point(at)||in>>extra)return false;key.index+=AIR_BOMB_COUNT;return true;}
    if(tag=="TP"||tag=="TQ") {
        int flight=0,valid=0;AirBomb b;
        if(!(in>>flight>>key.index))return false;
        if(tag=="TQ"&&(!(in>>key.seq)||key.seq<1||key.seq>8))return false;
        if(!(in>>valid)||flight<1||flight>10000000||key.index<0||key.index>=AIR_BOMB_COUNT||(valid!=0&&valid!=1))return false;
        for(Vec3* p:{&b.release,&b.velocity,&b.target,&b.impact,&b.normal})if(!point(*p))return false;
        if(!(in>>b.releaseAt>>b.flightTime>>b.impactAt>>b.radius)||in>>extra||!std::isfinite(b.releaseAt+b.flightTime+b.impactAt+b.radius)||b.releaseAt<.5f||b.releaseAt>2||b.flightTime<0||b.flightTime>20||b.impactAt<0||b.impactAt>30||std::fabs(b.radius-AIR_BOMB_RADIUS)>.01f)return false;
        if(valid&&(b.flightTime<.1f||b.impactAt<b.releaseAt||b.impactAt>b.releaseAt+b.flightTime+.01f||length(b.normal)<.9f||length(b.normal)>1.1f||length(b.velocity)>100))return false;
        return true;
    }
    if(tag!="TX")return false;
    int owner=0,team=0,life=0,era=0,flight=0,impact=0,cancel=0;float age=0,flightAge=0;Vec3 p;std::string name;
    if(!(in>>owner>>team>>life>>age)||!point(p)||!(in>>era>>std::quoted(name))||owner<1||team< -1||team>1||life<1||life>10000000||era<0||era>3||!std::isfinite(age)||age<0||age>=((era&2)?40:AIR_LIFETIME)||name.empty()||name.size()>24)return false;
    for(unsigned char c:name)if(c<32||c>=127)return false;
    if(era&2)if(!(in>>key.seq>>flight>>flightAge>>impact>>cancel)||key.seq<1||key.seq>10000000||flight<1||flight>10000000||!std::isfinite(flightAge)||flightAge<0||flightAge>GUNSHIP_DURATION||impact<0||impact>7||cancel<0||cancel>7||(impact&cancel))return false;
    in>>std::ws;if((era&2)&&!in.eof())for(int i=0;i<AIR_BOMB_COUNT;i++){int revision;if(!(in>>revision)||revision<0||revision>8)return false;}
    return !(in>>extra);
}
}

// Client requests share the authenticated throwable transport; snapshots are host-owned.
int Net::reliablePendingMax() const {
    int pending=0;for(const auto& peer:m_rel)pending=std::max(pending,peer.tx.pending());return pending;
}
void Net::sendThrowable(const std::string& line,bool reliable,int recipient) {
    if(!active() || line.size()>(line.rfind("DR",0)==0?1400u:700u))return;
    if(!isHost()) {
        if(line.rfind("DRI ",0)==0||line.rfind("DRA ",0)==0||line.rfind("DRH ",0)==0){if(reliable)sendRel(m_hostAddr,line);else sendTo(m_hostAddr,line);return;}
        if(line.compare(0,3,"TR ")==0||line.compare(0,3,"GR ")==0||line.compare(0,3,"WR ")==0||line.compare(0,3,"DR ")==0||line.compare(0,3,"CR ")==0||line.compare(0,3,"CQ ")==0)sendRel(m_hostAddr,line);
        else if(line.compare(0,3,"AR ")==0||line.compare(0,3,"QR ")==0){if(reliable)sendRel(m_hostAddr,line);else sendTo(m_hostAddr,line);}
        return;
    }
    for(auto& p:m_players)if(!p.local && (!recipient || p.id==recipient)) {
        const auto message=huntActive&&huntFilter?huntFilter(p.id,line):line;if(message.empty())continue;
        if(reliable)sendRel(p.addr,message);else sendTo(p.addr,message);
    }
}
bool Net::blastEligible(int owner,int target,int ownerTeam) const {
    const NetPlayer *a=nullptr,*b=nullptr;
    for(auto& p:m_players){if(p.id==owner)a=&p;if(p.id==target)b=&p;}
    if(!b || !b->alive)return false;
    if(owner==0 || owner==target)return true;
    int team=a?a->team:ownerTeam;
    return team>=0 && (m_ffa || (!m_coop && team!=b->team)); // an explicit PvP FFA match overrides lobby team protection
}
void Net::blastHit(int owner,int target,float damage,float x,float z,int ownerTeam,int weapon) {
    if(!isHost() || !blastEligible(owner,target,ownerTeam) || !std::isfinite(damage) || damage<=0)return;
    if(!owner || owner==target){damageClient(target,damage,x,z);return;}
    // Blast radius/cover have already been checked by the simulation, not a hitscan aim ray.
    if(hitGate && !hitGate(owner,target,damage,false,weapon))return;
    auto p=find(target);auto shooter=find(owner);if(!p)return;
    damageClient(target,damage,x,z);p->health=std::max(0.0f,p->health-damage);
    if(p->health<=0 && p->alive){p->alive=false;p->deaths++;if(shooter)shooter->kills++;noteDeath(target);if(killHook)killHook(owner,target,false);}
}

static std::string throwLine(const char* op,int epoch,const Grenade& g,bool dud=false) {
    char b[512];
    snprintf(b,sizeof b,"%s %d %d %d %d %d %d %d %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.2f %.2f %.2f %d %d %d",
        op,epoch,g.throwId,g.throwOwner,g.owner,g.type,g.rocket?2:(int)g.impact,g.throwSeq,g.requestId,
        g.pos.x,g.pos.y,g.pos.z,g.vel.x,g.vel.y,g.vel.z,g.fuse,g.radius,g.dmg,g.selfDmg,(int)dud,g.airLife,g.sourceWeapon);
    return b;
}
static bool readThrow(const std::string& line,int& epoch,Grenade& g,int& dud,float arenaRadius) {
    int impact=0;
    const int fields=sscanf(line.c_str()+3,"%d %d %d %d %d %d %d %d %f %f %f %f %f %f %f %f %f %f %d %d %d",
       &epoch,&g.throwId,&g.throwOwner,&g.owner,&g.type,&impact,&g.throwSeq,&g.requestId,
       &g.pos.x,&g.pos.y,&g.pos.z,&g.vel.x,&g.vel.y,&g.vel.z,&g.fuse,&g.radius,&g.dmg,&g.selfDmg,&dud,&g.airLife,&g.sourceWeapon);
    if(fields<20||g.sourceWeapon< -1||g.sourceWeapon>=WEAPON_COUNT||(g.sourceWeapon>=0&&(!impact||WEAPONS[g.sourceWeapon].kind!=2)))return false;
    g.impact=impact!=0;g.rocket=impact==2;g.origin=g.pos;g.armDist=g.rocket?0:(g.impact?weaponLauncherProfile(grenadeWeaponId(g)).armDistance:0);
    if(g.rocket&&length2(g.vel)>1e-4f)g.heading=normalize(g.vel);
    return std::isfinite(g.pos.x+g.pos.y+g.pos.z+g.vel.x+g.vel.y+g.vel.z+g.fuse+g.radius+g.dmg+g.selfDmg)
        && length(g.pos)<100000 && length(g.vel)<120 && g.type>=0 && g.type<GT_COUNT && g.type!=GT_DECOY && g.type!=GT_DRONE && g.type!=GT_GUNSHIP && g.type!=GT_ANTIAIR && g.type!=GT_SENTRY && g.type!=GT_DSHK && g.airLife>=0 && g.airLife<=10000000 && g.radius>0 && g.radius<=(g.rocket?(arenaRadius>0?arenaRadius:20.f):10.f) && g.dmg>=0 && g.dmg<=1.e10f;
}
void Game::throwReset() {
    static int epoch=0;
    if(net.isHost()) {epoch=std::max(epoch+1,(int)(GetTickCount64()&0x3fffffff));throwEpoch=epoch;}
    else throwEpoch=0;
    air=AirSupport();airEffectsReset();gunshipReset();palaceReset();combatReset();riotCoverReset();
    throwNext=1;throwRequest=0;throwJoined=-1;throwSync=0;throwDetonations=0;
    throwDead.clear();throwRequests.clear();throwRate.clear();launcherFireRate.clear();throwSmoke.clear();
    // A client's authenticated snapshots can precede its initial/new PvP
    // snapshot. They were already ACKed by the transport and must survive this
    // local initialization; throwPump applies only the accepted host epoch.
    // Hosts never preserve client requests across a round reset.
    if(!net.active()||net.isHost())net.evThrowable.clear();
    remoteAnimations.clear();remoteGeneration=net.generation;
}
void Game::throwSubmit(Grenade& g) {
    if(!net.active()){if(!g.throwOwner&&!(rocketArenaOn()&&g.owner))g.throwOwner=pvpOn()?pvpLocalId():1;if(g.type==GT_AIR||rocketArenaOn())g.throwId=throwNext++;return;}
    if(net.isHost()) {
        if(!throwEpoch)throwReset();
        // Only host-created Evolution bots may retain a non-human owner here.
        // Remote TR requests are authenticated and overwritten in throwPump.
        const bool botRound=(pvpEvolutionOn()||rocketArenaOn()||infectionOn())&&!g.owner&&pvpBotWeapons.count(g.throwOwner)&&pvpm.find(g.throwOwner);   // Phase 4: survivor bot gadgets
        if(!botRound){g.throwOwner=g.owner?0:net.myId();g.throwTeam=net.myTeam();}
        g.throwId=throwNext++;g.throwSeq=1;
        net.sendThrowable("TY "+std::to_string(throwEpoch));
        net.sendThrowable(throwLine("TS",throwEpoch,g));
    } else {
        g.throwOwner=net.myId();g.requestId=++throwRequest;g.mirror=true;g.netPos=g.pos;g.netVel=g.vel;
        net.sendThrowable(throwLine("TR",throwEpoch,g));
    }
}
void Game::throwPresent(const Grenade& source,bool dud,float smokeAge) {
    if(dud){audio.playAt(SND_BOUNCE,source.pos,cameraPos(),cameraRight(),.6f,.6f);return;}
    if(source.rocket){rpgBlastFx(source.pos,source.radius,length2(source.vel)>1e-4f?normalize(source.vel):Vec3(),false);return;}   // effects only; damage + RK impulses come from the host
    Grenade g=source;g.owner=0;
    throwEffectsOnly=true;
    bool eh=explodeHurtEnemies,ph=explodeHurtPlayer;const int previousWeapon=explodeWeapon;explodeWeapon=grenadeWeaponId(g);
    explodeHurtEnemies=explodeHurtPlayer=false;explodeIsLauncher=g.impact;
    detonateGrenade(g);
    explodeIsLauncher=false;explodeWeapon=previousWeapon;explodeHurtEnemies=eh;explodeHurtPlayer=ph;throwEffectsOnly=false;
    if(g.type==GT_SMOKE && !smokes.empty())smokes.back().age=smokeAge;
}
void Game::throwDetonate(Grenade& g,bool dud) {
    if(rocketArenaOn()) {
        if(!g.alive)return;
        g.alive=false;
        if(net.active()&&!net.isHost())return;
        if(!g.throwId)throwSubmit(g);
        if(throwDead.count(g.throwId))return;
        throwDead[g.throwId]=1;throwDetonations++;
        if(net.isHost())net.sendThrowable(throwLine("TD",throwEpoch,g,dud));
        throwPresent(g,dud);
        if(!dud)rocketRiotBlast(g);
        return;
    }
    g.alive=false;
    if(g.rocket) {       // RPG rocket: the authority broadcasts TD once, then rpgBlast applies damage + knockback once
        if(net.active()) {
            if(!net.isHost() || throwDead.count(g.throwId))return;
            if(!g.throwId)throwSubmit(g);
            throwDead[g.throwId]=1;throwDetonations++;
            net.sendThrowable(throwLine("TD",throwEpoch,g,dud));
        }
        if(dud){audio.playAt(SND_BOUNCE,g.pos,cameraPos(),cameraRight(),.6f,.6f);return;}
        rpgBlast(g,g.pos);
        return;
    }
    if(pvpOn()&&!net.active()) {
        if(!dud&&g.type==GT_FLASH){flashBang(g.pos);return;}
        if(!dud&&(g.type==GT_SHOCK||g.type==GT_EMP)) {
            throwPresent(g,false);
            int owner=g.throwOwner?g.throwOwner:pvpLocalId();
            const float radius=g.radius*.875f;
            const float base=g.type==GT_SHOCK?55.f:18.f;
            for(auto& p:pvpm.pl)if(p.present&&p.alive){
                Vec3 at=p.pos,exposed=actorPoint(p.id,at,AP_CENTRE);
                float d=length(at-g.pos);
                if(d<radius&&lineOfSight(g.pos+Vec3(0,.18f,0),exposed))
                    pvpDamage(owner,p.id,base*(1-d/radius),false,g.pos);
            }
            if(g.type==GT_SHOCK)for(auto& e:enemies)if(e.alive&&length(e.pos-g.pos)<6.4f)e.stunT=std::max(e.stunT,2.0f);
            else sentryBlast(g.pos,radius,400.f,owner);
            return;
        }
        throwPresent(g,dud);if(dud||g.type!=GT_FRAG)return;
        int owner=g.throwOwner?g.throwOwner:pvpLocalId();
        float radius=g.radius*.875f;
        float base=g.selfDmg>=0?g.selfDmg:g.dmg*(58.f/165.f);
        if(!g.impact)base*=PVP_FRAG_DAMAGE_MULTIPLIER;
        for(auto& p:pvpm.pl)if(p.present&&p.alive){
            Vec3 at=p.pos,exposed=actorPoint(p.id,at,AP_CENTRE);
            if(huntOn())if(const auto* h=hunt.find(p.id)){at=h->pos;exposed=at+Vec3(0,1,0);if(h->prop>=0){const auto box=huntPropBounds(h->prop,at,h->propYaw);exposed=(box.mn+box.mx)*.5f;}}
            float d=length(at-g.pos);
            if(d<radius&&lineOfSight(g.pos+Vec3(0,.18f,0),exposed))
                pvpDamage(owner,p.id,base*(1-d/radius),false,g.pos,g.impact?grenadeWeaponId(g):PVP_FRAG_WEAPON);
        }
        deathRaceBlast(g.pos,g.radius,g.dmg,owner);
        evoDogsBlast(g.pos,radius,base,g.impact?grenadeWeaponId(g):PVP_FRAG_WEAPON,owner);
        structureBlast(g.pos,g.radius,g.dmg*(g.impact?1.f:PVP_FRAG_DAMAGE_MULTIPLIER),owner,g.impact?grenadeWeaponId(g):-2);
        sentryBlast(g.pos,g.radius,g.dmg*(g.impact?1.f:PVP_FRAG_DAMAGE_MULTIPLIER),owner);
        return;
    }
    if(!net.isHost() || throwDead.count(g.throwId))return;
    if(!g.throwId)throwSubmit(g);
    throwDead[g.throwId]=1;throwDetonations++;
    net.sendThrowable(throwLine("TD",throwEpoch,g,dud));
    throwPresent(g,dud);
    if(dud)return;
    if(g.type==GT_AIR)return;
    if(g.type==GT_SMOKE){throwSmoke[g.throwId]={g,0};if(throwSmoke.size()>6){auto oldest=std::max_element(throwSmoke.begin(),throwSmoke.end(),[](const auto& a,const auto& b){return a.second.second<b.second.second;});throwSmoke.erase(oldest);}return;}
    if(g.type==GT_FLASH) {
        for(auto& p:net.players())if(p.alive) {
            Vec3 eye=p.local?cameraPos():Vec3(p.x,p.y+1.65f,p.z);
            if(huntOn()&&!p.local)if(const auto* h=hunt.find(p.id))eye=h->pos+Vec3(0,h->prop>=0?huntPropHeight(h->prop)+.12f:1.65f,0);
            Vec3 fw=p.local?cameraForward(false):Vec3(-std::sin(p.yaw)*std::cos(p.pitch),std::sin(p.pitch),-std::cos(p.yaw)*std::cos(p.pitch));
            float dist=length(eye-g.pos);
            float blind=flashPlayerBlind(dist,dot(normalize(g.pos-eye),fw),dist<.6f || lineOfSight(g.pos+Vec3(0,.15f,0),eye));
            if(blind<=0)continue;
            if(p.local){blind*=perkFlashScale(hasPerk(PERK_HARDENED)?PERK_HARDENED:0);flashBlind=std::max(flashBlind,blind);flashBlindTotal=flashBlind;audio.playTinnitus(std::min(blind,4.5f));}
            else {char b[96];snprintf(b,sizeof b,"TF %d %d %.4f",throwEpoch,g.throwId,blind);net.sendThrowable(b,true,p.id);}
        }
        if(!g.owner)for(auto& e:enemies)if(e.alive){Vec3 head=e.pos+Vec3(0,1.6f,0);e.blindT=std::max(e.blindT,flashEnemyBlind(length(head-g.pos),lineOfSight(g.pos+Vec3(0,.15f,0),head)));}
        return;
    }
    float radius=g.radius*.875f,damage=g.owner?g.dmg:(g.selfDmg>=0?g.selfDmg:g.dmg*(58.0f/165.0f));
    // Evolution humans and bots use the same authoritative blast budget.
    if(pvpOn()&&g.type==GT_FRAG&&!g.impact&&!g.owner)damage*=PVP_FRAG_DAMAGE_MULTIPLIER;
    if(!g.owner) {
        bool savedCredit=creditKill;creditKill=g.throwOwner==net.myId();
        NetPlayer* shooter=net.findById(g.throwOwner);hfx.shooter=shooter?shooter->name:std::string();hfx.shooterWeapon=g.impact?grenadeWeaponId(g):shooter?shooter->weapon:-1;hfx.srcTag=g.impact?WEAPON_SHORT[grenadeWeaponId(g)]:"FRAG";
        for(auto& e:enemies)if(e.alive){
            const bool pvpBot=pvpEvolutionOn()&&e.pvpBotId;
            const float range=pvpBot?radius:g.radius,base=pvpBot?damage:g.dmg;
            const float d=length(e.pos-g.pos);
            if(d<range&&lineOfSight(g.pos+Vec3(0,.18f,0),e.pos+Vec3(0,1,0))) {
                if(pvpBot) {
                    pvpDamage(g.throwOwner>0?g.throwOwner:-1,e.pvpBotId,base*(1-d/range),false,g.pos,g.impact?grenadeWeaponId(g):PVP_FRAG_WEAPON);
                    if(const auto* target=pvpm.find(e.pvpBotId)){e.health=target->health;e.alive=target->alive;}
                } else damageEnemy(e,base*(1-d/range),false,e.pos+Vec3(0,1,0),false,g.impact?grenadeWeaponId(g):-2);
            }
        }
        creditKill=savedCredit;hfx.shooter.clear();hfx.shooterWeapon=-1;hfx.srcTag=nullptr;
        if(g.type==GT_SHOCK)for(auto& e:enemies)if(e.alive&&length(e.pos-g.pos)<6.4f)e.stunT=std::max(e.stunT,2.0f);
    }
    for(auto& p:net.players())if(net.blastEligible(g.throwOwner,p.id,g.throwTeam)) {
        Vec3 at=p.local?player.pos:Vec3(p.x,p.y,p.z),exposed=actorPoint(p.id,at,AP_CENTRE);
        if(huntOn())if(const auto* h=hunt.find(p.id)){at=h->pos;exposed=at+Vec3(0,1,0);if(h->prop>=0){const auto box=huntPropBounds(h->prop,at,h->propYaw);exposed=(box.mn+box.mx)*.5f;}}
        float d=length(at-g.pos);
        if(d<radius && lineOfSight(g.pos+Vec3(0,.18f,0),exposed)){
            if(pvpOn())pvpDamage(g.throwOwner>0?g.throwOwner:-1,p.id,damage*(1-d/radius),false,g.pos,g.impact?grenadeWeaponId(g):PVP_FRAG_WEAPON);
            else net.blastHit(g.throwOwner,p.id,damage*(1-d/radius),g.pos.x,g.pos.z,g.throwTeam,g.impact?grenadeWeaponId(g):-2);
        }
    }
    deathRaceBlast(g.pos,g.radius,g.dmg,g.throwOwner);
    evoDogsBlast(g.pos,radius,damage,g.impact?grenadeWeaponId(g):PVP_FRAG_WEAPON,g.throwOwner);
    structureBlast(g.pos,g.radius,g.dmg*((pvpOn()&&!g.impact&&!g.owner)?PVP_FRAG_DAMAGE_MULTIPLIER:1.f),g.throwOwner,g.impact?grenadeWeaponId(g):-2);
    sentryBlast(g.pos,g.radius,g.dmg*((pvpOn()&&!g.impact&&!g.owner)?PVP_FRAG_DAMAGE_MULTIPLIER:1.f),g.owner?-1:g.throwOwner);
}
void Game::throwPump() {
    if(net.active()&&!net.isHost()&&!net.coop()&&gameMode!=MODE_EXTRACTION) {
        // updateTimers adopts PvP after netHandleEvents. Consuming immutable
        // plans now would let pvpStart immediately erase their accepted state.
        // Keep the already bounded transport queue until that adoption finishes.
        for(const auto& line:net.evPvp){PvpSnapshot snapshot;if(pvpDecodeState(line.c_str(),snapshot)&&snapshot.epoch>pvpm.epoch)return;}
        // Legacy transport-only human matches also use this pump without a
        // PvpMatch lifecycle. Do not hold their ordinary grenades or smoke.
        if(!pvpOn())for(const auto& event:net.evThrowable)if(event.line.compare(0,3,"TP ")==0||event.line.compare(0,3,"TQ ")==0){DeferredAirKey key;if(deferredAirKey(event.line,key))return;}
        // A new throwable epoch itself can beat the lossy PvP snapshot. Wait
        // for pvpStart to reset throwEpoch before accepting the new round.
        if(pvpOn()&&throwEpoch>0)for(const auto& event:net.evThrowable)if(event.line.compare(0,3,"TY ")==0){int epoch=0;if(sscanf(event.line.c_str()+3,"%d",&epoch)==1&&epoch>throwEpoch)return;}
    }
    // Reliable events may be delivered after a later lossy header, or before
    // the round's TY. Retain their dependency in this Game's existing queue;
    // never use process-global state shared by host/client test instances.
    std::vector<Net::ThrowableEvent> deferred;
    std::vector<Net::ThrowableEvent> structureDeferred;
    std::vector<Net::ThrowableEvent> riotDeferred;
    // A reliable blast impulse can precede TY or its owner's reliable spawn.
    // ACKing and discarding it would leave a live player anchored in the zone.
    // Retain only fully validated, host-authored future dependencies in this
    // Game's existing bounded queue, never in process-global state.
    auto pendingRiot=[&](const Net::ThrowableEvent& event,std::string& key) {
        if(net.isHost()||event.sender!=0||event.line.size()>200)return false;
        int match=0,round=0,projectile=0,victim=0,life=0,seq=0;Vec3 push;std::string tag,extra;
        std::istringstream in(event.line);
        if(!(in>>tag>>match>>round>>projectile>>victim>>life>>seq>>push.x>>push.y>>push.z)||in>>extra||tag!="RI")return false;
        if(match<1||round<1||projectile<1||projectile>10000000||victim!=net.myId()||life<1||life>10000000||seq<1||seq>10000000||
           !std::isfinite(push.x)||!std::isfinite(push.y)||!std::isfinite(push.z)||length2(push)>900||push.y<0||push.y>16.5f)return false;
        const auto* recipient=pvpm.find(victim);
        // An assigned life is not playable until its body/loadout is applied.
        const bool awaitingSpawn=life==pvpAppliedLife&&pvpGrantLife==life&&recipient&&recipient->alive&&recipient->life==life&&
            (state==ST_DEAD||riot.life!=life);
        const bool future=match>pvpm.epoch||(match==pvpm.epoch&&round>=throwEpoch&&life>=pvpAppliedLife&&(round>throwEpoch||life>pvpAppliedLife||awaitingSpawn));
        if(!future)return false;
        key=std::to_string(match)+":"+std::to_string(round)+":"+std::to_string(projectile)+":"+std::to_string(victim)+":"+std::to_string(life);
        return true;
    };
    auto deferRiot=[&](const Net::ThrowableEvent& event) {
        std::string key;if(!pendingRiot(event,key))return;
        for(const auto& old:riotDeferred){std::string prior;if(pendingRiot(old,prior)&&prior==key)return;}
        if(riotDeferred.size()<32)riotDeferred.push_back(event);
    };
    auto defer=[&](const Net::ThrowableEvent& event,const DeferredAirKey& key){
        for(auto& old:deferred){DeferredAirKey prior;if(deferredAirKey(old.line,prior)&&prior.epoch==key.epoch&&prior.id==key.id&&prior.index==key.index){if(key.seq>prior.seq)old=event;return;}}
        if(deferred.size()>=128)deferred.erase(deferred.begin());
        deferred.push_back(event);
    };
    auto refund=[&](Grenade& g){
        if(!g.alive || !g.requestId || g.throwId || g.throwOwner!=net.myId())return;
        if(g.rocket)weapons[W_RPG].mag=std::min(weaponMagSize(weapons[W_RPG],W_RPG),weapons[W_RPG].mag+1);
        else if(g.impact){const int weapon=grenadeWeaponId(g);weapons[weapon].mag=std::min(weaponMagSize(weapons[weapon],weapon),weapons[weapon].mag+1);}
        else if(g.type==GT_AIR){if(g.airLife==airLife(net.myId()))air.charges=std::min(1,air.charges+1);}
        else if(g.type==GT_FLASH)flashGren++;else if(g.type==GT_SMOKE)smokeGren++;else grenades++;
        g.alive=false;
    };
    for(auto& ev:net.evThrowable) {
        const std::string& s=ev.line;int epoch=0,id=0;
        if(s.rfind("DRS ",0)==0||s.rfind("DRI ",0)==0||s.rfind("DRA ",0)==0||s.rfind("DRH ",0)==0){deathRaceRead(ev.sender,s);continue;}
        if(s.compare(0,3,"CR ")==0||s.compare(0,3,"CD ")==0||s.compare(0,3,"CB ")==0||s.compare(0,3,"CQ ")==0){christmasStructureRead(ev.sender,s);continue;}
        if(s.rfind("RI ",0)==0){if(!rocketRiotRead(ev.sender,s))deferRiot(ev);continue;}
        if(s.rfind("RCV ",0)==0){riotCoverRead(ev.sender,s);continue;}
        if(s.compare(0,3,"RK ")==0){rpgRead(ev.sender,s);continue;}
        if(s.compare(0,3,"DK ")==0){dropkickRead(ev.sender,s);continue;}
        if(s.compare(0,3,"QR ")==0||s.compare(0,3,"QS ")==0){trainRead(ev.sender,s);continue;}
        if(s.compare(0,3,"HV ")==0||s.compare(0,3,"HR ")==0){hvtRead(ev.sender,s);continue;}
        if(s.compare(0,3,"DR ")==0||s.compare(0,3,"DS ")==0){
            if(!structureRead(ev.sender,s)&&!net.isHost()&&ev.sender==0&&s.compare(0,3,"DS ")==0&&s.size()<=700&&
               sscanf(s.c_str()+3,"%d",&epoch)==1&&epoch>throwEpoch&&structureDeferred.size()<32)structureDeferred.push_back(ev);
            continue;
        }
        if(s.compare(0,3,"WR ")==0||s.compare(0,3,"WS ")==0||s.compare(0,3,"WX ")==0){palaceRead(ev.sender,s);continue;}
        if(s.compare(0,3,"AR ")==0||s.compare(0,3,"AS ")==0||s.compare(0,3,"AM ")==0){antiAirRead(ev.sender,s);continue;}
        if(s.compare(0,3,"GR ")==0||s.compare(0,3,"GS ")==0||s.compare(0,3,"GA ")==0){gunshipRead(ev.sender,s);continue;}
        if(s.compare(0,3,"TY ")==0) {
            if(sscanf(s.c_str()+3,"%d",&epoch)==1 && epoch>throwEpoch){throwEpoch=epoch;for(auto& g:grenadesList)refund(g);grenadesList.clear();smokes.clear();throwDead.clear();throwSmoke.clear();air.strikes.clear();air.creditedEnemies.clear();airEffectsReset();gunshipReset();palaceReset();riotCoverReset();flashBlind=flashBlindTotal=0;}
            continue;
        }
        if(s.compare(0,3,"TJ ")==0){int life=0,charges=-1;int fields=sscanf(s.c_str()+3,"%d %d %d %d",&epoch,&id,&life,&charges);if(fields>=2&&epoch==throwEpoch)for(auto& g:grenadesList)if(g.requestId==id){refund(g);if(g.type==GT_AIR&&fields==4&&life==airLife(net.myId())&&charges>=0&&charges<=1)air.charges=charges;}continue;}
        if(s.compare(0,3,"TB ")==0){Vec3 pos;int seq=0;if(sscanf(s.c_str()+3,"%d %d %d %f %f %f",&epoch,&id,&seq,&pos.x,&pos.y,&pos.z)==6 && epoch==throwEpoch && std::isfinite(pos.x+pos.y+pos.z))for(auto& g:grenadesList)if(g.throwId==id && seq>g.netId){g.netId=seq;audio.playAt(SND_BOUNCE,pos,cameraPos(),cameraRight(),.4f);}continue;}
        if(s.compare(0,3,"TF ")==0){float blind=0;if(sscanf(s.c_str()+3,"%d %d %f",&epoch,&id,&blind)==3 && epoch==throwEpoch && std::isfinite(blind) && blind>0 && blind<=10 && !(throwDead[id]&2)) {throwDead[id]|=2;blind*=perkFlashScale(hasPerk(PERK_HARDENED)?PERK_HARDENED:0);flashBlind=std::max(flashBlind,blind);flashBlindTotal=flashBlind;audio.playTinnitus(std::min(blind,4.5f));}continue;}
        if(s.compare(0,3,"TO ")==0){Vec3 pos;float age=0;if(sscanf(s.c_str()+3,"%d %d %f %f %f %f",&epoch,&id,&pos.x,&pos.y,&pos.z,&age)==6 && epoch==throwEpoch && std::isfinite(pos.x+pos.y+pos.z+age) && age>=0 && age<SMOKE_LIFE && !(throwDead[id]&1)) {Grenade g;g.type=GT_SMOKE;g.pos=pos;throwPresent(g,false,age);throwDead[id]|=1;}continue;}
        if(s.compare(0,3,"TX ")==0||s.compare(0,3,"TP ")==0||s.compare(0,3,"TQ ")==0||s.compare(0,3,"TU ")==0||s.compare(0,3,"TK ")==0){
            if(!net.isHost()&&!airRead(s)&&airAvailable()) {
                DeferredAirKey key;
                if(deferredAirKey(s,key)&&key.epoch>=throwEpoch){
                    const bool known=std::any_of(air.strikes.begin(),air.strikes.end(),[&](const AirStrike& strike){return strike.id==key.id;});
                    const auto dead=throwDead.find(key.id);const bool retired=dead!=throwDead.end()&&(dead->second&8);
                    if(key.epoch>throwEpoch||(key.index>=0&&!known&&!retired))defer(ev,key);
                }
            }
            continue;
        }
        Grenade g;int dud=0;if(!readThrow(s,epoch,g,dud,rocketArenaOn()?(knockoutOn()?KNOCKOUT_RPG_RADIUS:RIOT_BLAST_RADIUS)*2:0))continue;
        if(net.isHost()) {
            NetPlayer* p=net.findById(ev.sender);
            auto reject=[&](){std::string answer="TJ "+std::to_string(throwEpoch)+" "+std::to_string(g.requestId);if(g.type==GT_AIR){auto spent=air.spentLife.find(ev.sender);int remaining=spent!=air.spentLife.end()&&spent->second>=airLife(ev.sender)?0:1;answer+=" "+std::to_string(g.airLife)+" "+std::to_string(remaining);}net.sendThrowable(answer,true,ev.sender);};
            if(!p || !p->alive || (gunshipOperator(ev.sender)||antiAirOperator(ev.sender)) || (gameMode==MODE_EXTRACTION&&!extractionActive(p->id)) || epoch!=throwEpoch){reject();continue;}
            if(g.requestId<=throwRequests[ev.sender])continue;
            throwRequests[ev.sender]=g.requestId;
            if(christmasOn()&&(christmas.stage!=CHRISTMAS_HUNT||!christmasCanFire(ev.sender)||!g.impact||g.type!=GT_FRAG)){reject();continue;}
            if(deathRaceOn()&&(!g.impact||g.type!=GT_FRAG||!deathRaceCanFire(ev.sender))){reject();continue;}
            if(deathRaceOn()&&g.impact&&WEAPONS[p->weapon].kind==2&&!race.consumeLauncher(ev.sender)){reject();continue;}
            if(rocketArenaOn()) {
                const auto* shooter=pvpm.find(p->id);
                const Vec3 eye(p->x,p->y+1.6f,p->z);const float speed=length(g.vel);
                const auto config=rocketRiotRocketConfig();
                if(!shooter||!shooter->alive||pvpm.over||(knockoutOn()&&knockoutWaiting())||g.requestId<1||g.requestId>10000000||g.airLife!=shooter->life||p->weapon!=RIOT_WEAPON||!g.impact||!g.rocket||g.type!=GT_FRAG||speed<config.launchSpeed-12||speed>config.launchSpeed+12||length(g.pos-eye)>2.4f||!lineOfSight(eye,g.pos)){reject();continue;}
            }
            if(worldWarOn()&&(g.impact||(g.type!=GT_FRAG&&g.type!=GT_SMOKE&&g.type!=GT_AIR))){reject();continue;}
            if(pvpEvolutionOn()) {
                const auto* assigned=pvpm.find(p->id);
                if(!assigned||!assigned->alive||pvpm.over||!g.impact||g.type!=GT_FRAG||pvpm.evolutionWeapon(assigned->evolutionStage)!=p->weapon||WEAPONS[p->weapon].kind!=2){reject();continue;}
            }
            if(length(g.pos-Vec3(p->x,p->y+1.6f,p->z))>4 || g.fuse<.001f || g.fuse>4.01f || (g.impact && (WEAPONS[p->weapon].kind!=2 || g.type!=GT_FRAG || g.rocket!=(p->weapon==W_RPG))) || (g.rocket && rpgs.shotRate[ev.sender]>0) || throwRate[ev.sender]>0 || grenadesList.size()>=64){reject();continue;}
            if(g.type==GT_AIR&&(g.impact||length(g.vel)>25||!airReserve(ev.sender,g.airLife))){reject();continue;}
            if(huntOn()){
                Vec3 eye(p->x,p->y+1.6f,p->z);
                if(g.impact||g.type>GT_SMOKE||length(g.vel)>26||!lineOfSight(eye,g.pos)||!huntConsumeGrenade(ev.sender,g.type)){reject();continue;}
                g.fuse=g.type==GT_FRAG?std::max(grenadeFuse(g.type)-GRENADE_COOK_MAX,g.fuse):grenadeFuse(g.type);
            }
            if(g.impact&&((g.sourceWeapon>=0&&g.sourceWeapon!=p->weapon)||(isArsenalLauncher(p->weapon)&&g.sourceWeapon!=p->weapon))){reject();continue;}
            if(g.impact&&isArsenalLauncher(p->weapon)&&launcherFireRate[{ev.sender,p->weapon}]>0){reject();continue;}
            g.sourceWeapon=g.impact?p->weapon:-1;
            g.owner=0;g.throwOwner=ev.sender;g.throwTeam=p->team;g.throwId=throwNext++;g.throwSeq=1;g.mirror=false;
            // Radius and player damage are fixed gameplay rules, never chosen by a request.
            g.radius=g.impact?7.2f:8;g.selfDmg=g.impact?150*(58.0f/165.0f):58;
            if(!g.impact)g.dmg=165*powerupDamageMul();
            else {
                float scale=gameMode==MODE_EXTRACTION?1.f:gunDamageMul()/upgDamageMul(curWeapon);
                int level=upg.table[ev.sender].lvl[W_M320];
                g.dmg=(pvpEvolutionOn()?504.f:252.f)*scale*(gameMode==MODE_EXTRACTION?1.f:upgEffect(level,2).damage);
            }
            if(g.impact&&isArsenalLauncher(g.sourceWeapon)) {
                const auto profile=weaponLauncherProfile(g.sourceWeapon);
                const float scale=gameMode==MODE_EXTRACTION?1.f:gunDamageMul()/upgDamageMul(curWeapon);
                const int level=upg.table[ev.sender].lvl[g.sourceWeapon];
                g.radius=profile.radius;g.selfDmg=profile.selfDamage;
                g.dmg=profile.damage*scale*(gameMode==MODE_EXTRACTION?1.f:upgEffect(level,2).damage);
                g.armDist=profile.armDistance;g.origin=g.pos;
                const float speed=length(g.vel);if(speed>profile.speed+12)g.vel=g.vel*((profile.speed+12)/speed);
            }
            if(g.type==GT_SHOCK){g.radius=6.2f;g.dmg=55.f;g.selfDmg=12.f;}
            else if(g.type==GT_EMP){g.radius=9.f;g.dmg=18.f;g.selfDmg=4.f;}
            else if(g.type!=GT_FRAG)g.dmg=g.selfDmg=0;
            if(g.type==GT_AIR)g.fuse=grenadeFuse(GT_AIR);
            if(g.rocket) {   // RPG: every blast number comes from the host's rpg.cfg, the request only chooses the aim
                const rpg::Config rc=rocketArenaOn()?rocketRiotRocketConfig():rpg::config();
                g.radius=rc.radius;g.selfDmg=rc.damage;g.dmg=rc.enemyDamage*(gameMode==MODE_EXTRACTION?1.f:gunDamageMul());
                g.armDist=rc.armDistance;g.origin=g.pos;g.rocketAge=0;g.restT=-1;
                float sp=length(g.vel);if(sp>rc.launchSpeed+12)g.vel=g.vel*((rc.launchSpeed+12)/sp);
                if(sp>1e-3f)g.heading=normalize(g.vel);
                rpgs.shotRate[ev.sender]=rocketArenaOn()?std::max(.10f,rocketRiotFireInterval()-(rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)?.02f:.08f)):rc.reloadTime*.7f;
            }
            if(g.impact&&isArsenalLauncher(g.sourceWeapon))launcherFireRate[{ev.sender,g.sourceWeapon}]=60.f/(WEAPONS[g.sourceWeapon].rpm*upgEffect(upg.table[ev.sender].lvl[g.sourceWeapon],2).rpm)*.90f;
            if(rocketArenaOn()){
                g.radius=rocketRiotBlastRadius();g.dmg=RIOT_ENEMY_DAMAGE;g.selfDmg=RIOT_SELF_DAMAGE;g.armDist=0;g.origin=g.pos;g.fuse=4;
                pvpm.noteFire(g.throwOwner,false,false);
            }
            throwRate[ev.sender]=rocketArenaOn()?std::max(.10f,rocketRiotFireInterval()-(rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD)?.02f:.08f)):.2f;grenadesList.push_back(g);net.sendThrowable(throwLine("TS",throwEpoch,g));
        } else {
            if(epoch!=throwEpoch || g.throwId<=0)continue;
            if(s.compare(0,3,"TD ")==0) {
                if(!(throwDead[g.throwId]&4)){throwDead[g.throwId]|=4;throwDetonations++;if(!(throwDead[g.throwId]&1))throwPresent(g,dud!=0);throwDead[g.throwId]|=1;}
                for(auto& old:grenadesList)if(old.throwId==g.throwId || (g.throwOwner==net.myId() && old.requestId && old.requestId==g.requestId))old.alive=false;
            } else if(s.compare(0,3,"TS ")==0 && !(throwDead[g.throwId]&1)) {
                Grenade* found=nullptr;
                for(auto& old:grenadesList)if(old.throwId==g.throwId || (g.throwOwner==net.myId() && old.requestId && old.requestId==g.requestId)){found=&old;break;}
                if(found && g.throwSeq<=found->throwSeq)continue;
                Vec3 shown=found?found->pos:g.pos;g.netId=found?found->netId:0;g.mirror=true;g.netPos=g.pos;g.netVel=g.vel;g.netAge=0;g.pos=length(shown-g.pos)<5?shown:g.pos;
                if(found)*found=g;else if(grenadesList.size()<64)grenadesList.push_back(g);
            }
        }
    }
    // Apply a dependency that arrived later in this same frame before retaining
    // anything. Headers precede geometry here regardless of receive order.
    std::stable_sort(deferred.begin(),deferred.end(),[](const Net::ThrowableEvent& a,const Net::ThrowableEvent& b){return a.line.compare(0,3,"TX ")==0&&b.line.compare(0,3,"TX ")!=0;});
    deferred.erase(std::remove_if(deferred.begin(),deferred.end(),[&](const Net::ThrowableEvent& event){
        DeferredAirKey key;if(!deferredAirKey(event.line,key)||key.epoch<throwEpoch)return true;
        if(key.epoch>throwEpoch)return false;
        if(airRead(event.line))return true;
        if(key.index<0)return true;
        const bool known=std::any_of(air.strikes.begin(),air.strikes.end(),[&](const AirStrike& strike){return strike.id==key.id;});
        const auto dead=throwDead.find(key.id);return known||(dead!=throwDead.end()&&(dead->second&8));
    }),deferred.end());
    net.evThrowable.swap(deferred);
    for(const auto& event:riotDeferred)if(!rocketRiotRead(event.sender,event.line)){
        std::string key;if(pendingRiot(event,key))net.evThrowable.push_back(event);
    }
    for(const auto& event:structureDeferred) {
        int epoch=0;sscanf(event.line.c_str()+3,"%d",&epoch);
        if(epoch==throwEpoch)structureRead(event.sender,event.line);
        else if(epoch>throwEpoch)net.evThrowable.push_back(event);
    }
    // Keep enough tombstones to cover the reliable resend window, bounded even in long matches.
    while(throwDead.size()>1024)throwDead.erase(throwDead.begin());
}
void Game::throwSyncState(float dt) {
    if(!net.active() || !net.isHost())return;
    if(!throwEpoch)throwReset();
    for(auto it=throwRate.begin();it!=throwRate.end();){if(!net.findById(it->first)){throwRequests.erase(it->first);it=throwRate.erase(it);}else{it->second=std::max(0.0f,it->second-dt);++it;}}
    for(auto it=launcherFireRate.begin();it!=launcherFireRate.end();){it->second=std::max(0.f,it->second-dt);if(!net.findById(it->first.first)||it->second==0)it=launcherFireRate.erase(it);else ++it;}
    for(auto& r:rpgs.shotRate)r.second=std::max(0.0f,r.second-dt);
    for(auto it=throwSmoke.begin();it!=throwSmoke.end();){it->second.second+=dt;if(it->second.second>=SMOKE_LIFE)it=throwSmoke.erase(it);else ++it;}
    throwSync+=dt;bool joined=throwJoined!=net.peersJoinedCount();
    if(throwSync<1.0f/15 && !joined)return;
    throwSync=std::fmod(throwSync,1.0f/15);throwJoined=net.peersJoinedCount();
    net.sendThrowable("TY "+std::to_string(throwEpoch),joined);
    airSync(joined,joined);gunshipSync(joined);antiAirSync(joined);palaceSync(joined);structureSync(joined,joined);
    for(auto& g:grenadesList)if(g.alive && g.throwId){g.throwSeq++;net.sendThrowable(throwLine("TS",throwEpoch,g),joined);}
    for(auto& pair:throwSmoke){auto& g=pair.second.first;char b[128];snprintf(b,sizeof b,"TO %d %d %.3f %.3f %.3f %.3f",throwEpoch,pair.first,g.pos.x,g.pos.y,g.pos.z,pair.second.second);net.sendThrowable(b,joined);}
}
void Game::updateGrenades(float dt) {
    palaceUpdate(dt);
    structureUpdate(dt);
    riotCoverUpdate(dt);
    airUpdate(dt);
    updateSmoke(dt);
    for(auto& e:enemies)e.blindT=std::max(0.0f,e.blindT-dt);
    p4TrophyTick(dt);   // Phase 4 Trophy intercept (host/offline)
    if(!net.active()){updateGrenadesStep(dt);return;} // retain solo trajectories and its existing simulation/RNG cadence
    if(net.active() && !net.isHost()) {
        for(auto& g:grenadesList)if(g.alive){g.netAge+=dt;float t=std::min(.1f,g.netAge);Vec3 target=g.netPos+g.netVel*t+Vec3(0,-.5f*(g.rocket?0.f:(g.impact?weaponLauncherProfile(grenadeWeaponId(g)).gravity:15.f))*t*t,0);g.pos=lerp(g.pos,target,1-std::exp(-30*dt));if(g.rocket){if(length2(g.netVel)>.01f)g.heading=normalize(g.netVel);rpgTrail(g,dt);}if(g.netAge>3&&g.type!=GT_BREACH_CHARGE&&g.type!=GT_TROPHY)g.alive=false;}
        grenadesList.erase(std::remove_if(grenadesList.begin(),grenadesList.end(),[](const Grenade& g){return !g.alive;}),grenadesList.end());
        return;
    }
    if(net.active())for(auto& g:grenadesList)if(!g.throwId)throwSubmit(g);
    // Bounded LAN substeps stop fast throws tunnelling through thin obstacles at low frame rates.
    float left=std::min(dt,.1f);while(left>.00001f){float step=std::min(left,1.0f/120);updateGrenadesStep(step);left-=step;}
    throwSyncState(dt);
}

void Game::drawNetDiagnostics() {
    if(!netOverlay || !net.active())return;
    auto s=net.stats();float x=18,y=110;char b[256];
    hud.rect(x-8,y-8,std::min(1000,width-28),100+net.players().size()*18,Vec4(0,0,0,.82f));
    auto line=[&](const std::string& text){hud.text(fontSmall,x,y,.42f,Vec4(.6f,.95f,1,1),text);y+=18;};
    line("LAN DIAGNOSTICS [F4] - target: movement 20 Hz / throwables 15 Hz");
    if(net.isHost())line("HOST: RTT / jitter / probe loss N/A (peer RTT reported below)");
    else {snprintf(b,sizeof b,"RTT %dms  jitter %dms  unanswered ping probes %.1f%% (-1 = unknown)",s.ping,s.jitter,s.lossPct);line(b);}
    snprintf(b,sizeof b,"TX %.0f packets/s %.0f bytes/s | RX %.0f packets/s %.0f bytes/s",s.txPkts,s.txBytes,s.rxPkts,s.rxBytes);line(b);
    snprintf(b,sizeof b,"Reliable pending %d  resends %d  dropped %d | throws %u  detonations %d",s.relPending,s.relResent,s.relDropped,(unsigned)grenadesList.size(),throwDetonations);line(b);
    line("Connection: "+net.statusText());
    for(auto& p:net.players())if(!p.local){auto& m=p.motion;snprintf(b,sizeof b,"%s RTT %d: source %.1f Hz buffer %u delay %.0fms jitter %.1fms extrap %.0fms stale %d resets %d",p.name.c_str(),p.ping,m.accepted>1?1/std::max(.001f,m.interval):0,(unsigned)m.samples.size(),m.delay*1000,m.jitter*1000,m.extrapolated*1000,m.stale,m.resets);line(b);}
}
