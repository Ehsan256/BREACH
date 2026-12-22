#include "death_race_rush.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <istream>
#include <ostream>
#include <iomanip>
#include <sstream>
#include "phase5.h"
#include "death_race_arcade.h"

// The existing text protocol has a 1,400 byte payload ceiling. Use a fixed
// width printable suffix, including all four oil patches even at full load.
// Positions use centimetres. Timers are milliseconds except oil life (10 ms).
namespace circuit {
static constexpr size_t DATA_SIZE=97+DeathRaceState::TRAPS*4+2*13;
static constexpr char digits[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-_";
void encode(const DeathRaceState& s,std::ostream& out){
    out<<' ';
    auto put=[&](int v,int count){
        if(v<0||v>=(1<<(6*count))){out<<'!';return;}
        while(count--)out<<digits[(v>>(count*6))&63];
    };
    auto ms=[&](float v,int width){put(int(std::lround(v*1000)),width);};
    const auto& p=s.potato;
    put(s.finalAt<0?0:int(std::lround(s.finalAt*1000))+1,4);
    put(p.carrier+1,1);put(p.lastBlast+1,1);put(p.blasts,2);ms(p.fuse,3);ms(p.lock,2);
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];   // Phase 5: rush state is 2-car Death Race only; derby FFA cars ride DB2
        const auto& r=c.rush;
        ms(r.hook,3);ms(r.hookCooldown,3);ms(r.oilCooldown,2);
        ms(r.skid+2,2);ms(r.revenge,3);
        put(r.oils,1);put(r.route+1,1);put(r.planks,1);put(r.trainStop,1);
        for(const auto& slick:r.slicks){
            for(float v:{slick.pos.x,slick.pos.y,slick.pos.z})put(int(std::lround(v*100))+60000,3);
            put(int(std::lround(slick.life*100)),2);
        }
        // Launcher ammo + fair-reset cooldown (protocol 98): clients used to
        // guess both, so the HUD lied and the host silently rejected rockets.
        put(c.launchers,1);put(int(std::lround(r.resetCd*100)),2);
    }
    // Traps: 0 armed, 1 spent, else trigger time in milliseconds + 2.
    for(int i=0;i<DeathRaceState::TRAPS;++i)
        put(s.trapAt[i]>=0?int(std::lround(s.trapAt[i]*1000))+2:s.trapSpent[i]?1:0,4);
    for(int ci=0;ci<2;++ci){const auto& st=s.cars[ci].stats;
        put(int(std::lround(st.topSpeed*10)),2);put(int(std::lround(st.damage)),3);
        put(st.hits,2);put(st.overtakes,2);put(int(std::lround(st.bestLap*1000)),4);
    }
}
bool decode(DeathRaceState& s,std::istream& in){
    std::string data;
    if(!(in>>data)||data.size()!=DATA_SIZE)return false;
    size_t at=0;bool valid=true;
    auto get=[&](int count,int limit){
        int v=0;
        while(count--){
            if(at==data.size()){valid=false;return 0;}
            const char* p=std::strchr(digits,data[at++]);
            if(!p||!*p){valid=false;return 0;}
            v=(v<<6)|int(p-digits);
        }
        if(v>limit)valid=false;
        return v;
    };
    auto ms=[&](int width,float limit){return get(width,int(std::lround(limit*1000)))/1000.f;};
    auto& p=s.potato;
    // The text clock and integer start stamp can round half a millisecond
    // in opposite directions on the exact frame of a lap transition.
    const int stamp=get(4,int(std::lround(s.time*1000))+2);
    s.finalAt=stamp?std::min(s.time,(stamp-1)/1000.f):-1.f;
    p.carrier=get(1,2)-1;p.lastBlast=get(1,2)-1;p.blasts=get(2,4095);
    p.fuse=ms(3,hotSeconds);p.lock=ms(2,1);
    if(p.carrier<0&&(p.fuse>0||p.lock>0))return false;
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];
        auto& r=c.rush;
        r.hook=ms(3,hookSeconds);r.hookCooldown=ms(3,hookRecharge);r.oilCooldown=ms(2,oilWait);
        r.skid=ms(2,3.45f)-2;r.revenge=ms(3,revengeTime);
        if(r.skid< -1.451f)return false;
        r.oils=get(1,2);r.route=get(1,routeCount)-1;r.planks=get(1,7);r.trainStop=get(1,1)!=0;
        r.finalLap=stamp!=0;
        c.arcade.trackEvent=s.phase==DR_RACING?window(s).active:DR_NORMAL;
        for(auto& slick:r.slicks){
            auto position=[&](){return (get(3,120000)-60000)*.01f;};
            slick.pos={position(),position(),position()};
            if(std::fabs(slick.pos.x)>170||slick.pos.y< -5||slick.pos.y>50)return false;
            slick.life=get(2,int(oilSeconds*100))*.01f;
        }
        c.launchers=get(1,DEATH_RACE_LAUNCHERS_PER_LAP);
        r.resetCd=get(2,int(resetCooldown*100))*.01f;
    }
    for(int i=0;i<DeathRaceState::TRAPS;++i){
        const int v=get(4,int(std::lround(s.time*1000))+4);
        s.trapAt[i]=v>=2?(v-2)/1000.f:-1.f;s.trapSpent[i]=v==1;
    }
    for(int ci=0;ci<2;++ci){auto& st=s.cars[ci].stats;
        st.topSpeed=get(2,480)*.1f;st.damage=float(get(3,99999));
        st.hits=get(2,4000);st.overtakes=get(2,4000);st.bestLap=get(4,1200000)*.001f;
    }
    return valid&&at==data.size();
}
}

std::string deathRaceEncode(const DeathRaceState& s){
    std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"DRS "<<s.epoch<<' '<<s.sequence<<' '<<s.phase<<' '<<s.winner<<' '<<s.event<<' '<<s.time<<' '<<s.left<<' '<<s.countdown<<' '<<s.config.laps<<' '<<s.config.health<<' '<<s.config.seconds<<' '<<s.config.respawn<<' '<<s.config.topSpeed<<' '<<s.config.reverseSpeed<<' '<<s.config.acceleration<<' '<<s.config.braking<<' '<<s.config.grip<<' '<<s.config.gravity<<' '<<s.config.protection<<' '<<s.config.inputLease<<' '<<s.config.swapSeconds<<' '<<s.config.recoveryHold;
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.vel.x<<' '<<c.vel.y<<' '<<c.vel.z<<' '<<c.yaw<<' '<<c.pitch<<' '<<c.roll<<' '<<c.speed<<' '<<c.steer<<' '<<c.wheels<<' '<<c.health<<' '<<c.respawn<<' '<<c.protect<<' '<<c.swap<<' '<<c.driver<<' '<<c.gunner<<' '<<c.revision<<' '<<c.passed<<' '<<c.destructions<<' '<<c.event<<' '<<int(c.driverAlive)<<' '<<int(c.gunnerAlive)<<' '<<int(c.grounded)<<' '<<c.lastDamager;}
    o<<std::setprecision(2);
    for(const auto& setting:deathRaceTuning())o<<' '<<s.config.*setting.value;
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.nitro<<' '<<c.boostCooldown<<' '<<c.driftTime<<' '<<c.slip<<' '<<c.acceleration<<' '<<int(c.boosting)<<' '<<int(c.drifting)<<' '<<int(c.braking);}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];{for(float health:c.tires)o<<' '<<health;for(float health:c.zones)o<<' '<<health;}
        o<<' '<<c.shield<<' '<<c.collisionCooldown<<' '<<c.impact<<' '<<c.rollover<<' '<<c.rollDirection<<' '<<c.hitEvent<<' '<<c.lastHitPart<<' '<<c.impactEvent;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];for(float timer:c.pickupTimers)o<<' '<<timer;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.pickupEvent<<' '<<c.lastPickup<<' '<<c.landingEvent<<' '<<c.landing<<' '<<c.surface;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.acceleratorPedal<<' '<<c.brakePedal;}
    // Keep each snapshot in one datagram. Host-only input edges and lap
    // rewards stay local. Clients derive the current event from race time.
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];{
        const auto& a=c.arcade;
        for(float v:{a.pursuit,a.draft,a.burst,a.pulseCooldown,a.guardCooldown,a.warning,a.jam})
            o<<' '<<std::lround(v*1000);
        o<<' '<<a.cue<<' '<<a.serial<<' '<<a.launchArmed;
    }}
    circuit::encode(s,o);
    // Phase 5 DB2: derby flag, car count, FFA flag, credited scores, and
    // compact state for cars past the legacy two (pos/vel/yaw/health/...).
    o<<" DB 2 "<<(s.derby?1:0)<<' '<<s.carCount<<' '<<(s.derbyFfa?1:0);
    for(int ci=0;ci<s.carCount;++ci)o<<' '<<s.cars[ci].score;
    for(int ci=2;ci<s.carCount;++ci){const auto& c=s.cars[ci];
        o<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.vel.x<<' '<<c.vel.y<<' '<<c.vel.z
         <<' '<<c.yaw<<' '<<c.speed<<' '<<c.steer<<' '<<c.wheels<<' '<<c.health<<' '<<c.respawn
         <<' '<<c.protect<<' '<<c.driver<<' '<<c.revision<<' '<<c.destructions<<' '<<c.event
         <<' '<<int(c.driverAlive)<<' '<<c.lastDamager<<' '<<c.nitro<<' '<<c.launchers
         <<' '<<c.hitEvent<<' '<<c.lastHitPart<<' '<<c.rollover<<' '<<c.rollDirection;}
    return o.str();
}
bool deathRaceDecode(const std::string& wire,DeathRaceState& out){
    if(wire.size()>2600)return false;DeathRaceState s;   // Phase 5: N-car derby snapshots are larger
    std::istringstream in(wire);std::string tag,extra;
    if(!(in>>tag>>s.epoch>>s.sequence>>s.phase>>s.winner>>s.event>>s.time>>s.left>>s.countdown>>s.config.laps>>s.config.health>>s.config.seconds>>s.config.respawn>>s.config.topSpeed>>s.config.reverseSpeed>>s.config.acceleration>>s.config.braking>>s.config.grip>>s.config.gravity>>s.config.protection>>s.config.inputLease>>s.config.swapSeconds>>s.config.recoveryHold)||tag!="DRS")return false;
    auto finite=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(s.epoch<1||s.sequence<0||s.phase<DR_WAITING||s.phase>DR_FINISHED||s.winner< -1||s.winner>7||s.event<0||!finite(s.time,0,1201)||!finite(s.left,0,1200)||!finite(s.countdown,0,15)||s.config.laps<1||s.config.laps>5||!finite(s.config.health,100,20000)||!finite(s.config.seconds,60,1200)||!finite(s.config.respawn,2,20)||!finite(s.config.topSpeed,12,40)||(s.phase!=DR_FINISHED&&s.winner!=-1))return false;
    if(!finite(s.config.reverseSpeed,3,12)||!finite(s.config.acceleration,4,25)||!finite(s.config.braking,10,40)||!finite(s.config.grip,3,18)||!finite(s.config.gravity,10,30)||!finite(s.config.protection,.5f,4)||!finite(s.config.inputLease,.1f,.6f)||!finite(s.config.swapSeconds,.2f,1)||!finite(s.config.recoveryHold,1,5))return false;
    std::vector<int> seats;
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];int driverAlive,gunnerAlive,grounded;
        if(!(in>>c.pos.x>>c.pos.y>>c.pos.z>>c.vel.x>>c.vel.y>>c.vel.z>>c.yaw>>c.pitch>>c.roll>>c.speed>>c.steer>>c.wheels>>c.health>>c.respawn>>c.protect>>c.swap>>c.driver>>c.gunner>>c.revision>>c.passed>>c.destructions>>c.event>>driverAlive>>gunnerAlive>>grounded>>c.lastDamager))return false;
        if(!finite(c.pos.x,-170,170)||!finite(c.pos.y,-5,50)||!finite(c.pos.z,-600,600)||!finite(c.vel.x,-60,60)||!finite(c.vel.y,-60,60)||!finite(c.vel.z,-60,60)||!finite(c.yaw,-PI-.01f,PI+.01f)||!finite(c.pitch,-.65f,.65f)||!finite(c.roll,-.5f,.5f)||!finite(c.speed,-20,48.01f)||!finite(c.steer,-1,1)||!finite(c.wheels,-100000,100000)||!finite(c.health,0,s.config.health)||!finite(c.respawn,0,20)||!finite(c.protect,0,10)||!finite(c.swap,0,1)||c.driver<0||c.driver>1000000||c.gunner<0||c.gunner>1000000||c.revision<1||c.passed<0||c.passed>s.config.laps*DEATH_RACE_GATES||c.event<0||c.destructions<0||driverAlive<0||driverAlive>1||gunnerAlive<0||gunnerAlive>1||grounded<0||grounded>1||c.lastDamager<0||c.lastDamager>1000000)return false;
        for(int id:{c.driver,c.gunner})if(id){if(std::find(seats.begin(),seats.end(),id)!=seats.end())return false;seats.push_back(id);}
        if((driverAlive&&!c.driver)||(gunnerAlive&&!c.gunner)||(c.gunner&&!c.driver))return false;
        c.driverAlive=driverAlive;c.gunnerAlive=gunnerAlive;c.grounded=grounded;
    }
    for(const auto& setting:deathRaceTuning()){float value;if(!(in>>value)||!finite(value,setting.minimum,setting.maximum))return false;s.config.*setting.value=value;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];int boost,drift,brake;
        if(!(in>>c.nitro>>c.boostCooldown>>c.driftTime>>c.slip>>c.acceleration>>boost>>drift>>brake)||!finite(c.nitro,0,s.config.nitroCapacity)||!finite(c.boostCooldown,0,5)||!finite(c.driftTime,0,4)||!finite(c.slip,-3.15f,3.15f)||!finite(c.acceleration,-30,30)||boost<0||boost>1||drift<0||drift>1||brake<0||brake>1)return false;
        c.boosting=boost;c.drifting=drift;c.braking=brake;
    }
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];for(float& health:c.tires)if(!(in>>health)||!finite(health,0,s.config.tireHealth))return false;
        for(float& health:c.zones)if(!(in>>health)||!finite(health,0,s.config.zoneHealth))return false;
        if(!(in>>c.shield>>c.collisionCooldown>>c.impact>>c.rollover>>c.rollDirection>>c.hitEvent>>c.lastHitPart>>c.impactEvent)||!finite(c.shield,0,8)||!finite(c.collisionCooldown,0,1)||!finite(c.impact,0,1)||!finite(c.rollover,0,5)||!finite(c.rollDirection,-1,1)||c.hitEvent<0||c.lastHitPart< -1||c.lastHitPart>DR_BODY||c.impactEvent<0)return false;
    }
    for(int ci=0;ci<2;++ci)for(float& timer:s.cars[ci].pickupTimers)if(!(in>>timer)||!finite(timer,0,std::max(20.f,s.config.pickupSeconds)))return false;
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];if(!(in>>c.pickupEvent>>c.lastPickup>>c.landingEvent>>c.landing>>c.surface)||c.pickupEvent<0||c.lastPickup< -1||c.lastPickup>DR_SHIELD||c.landingEvent<0||!finite(c.landing,0,1)||c.surface<0||c.surface>2)return false;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];if(!(in>>c.acceleratorPedal>>c.brakePedal)||!finite(c.acceleratorPedal,0,1)||!finite(c.brakePedal,0,1))return false;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];
        auto& a=c.arcade;
        auto readTimer=[&](float& value,float maximum){
            int n;if(!(in>>n)||n<0||n>std::lround(maximum*1000))return false;
            value=n*.001f;return true;
        };
        int armed;
        if(!readTimer(a.pursuit,1)||!readTimer(a.draft,1)||!readTimer(a.burst,raceArcade::maxBurst)||
           !readTimer(a.pulseCooldown,raceArcade::pulseRecharge)||!readTimer(a.guardCooldown,raceArcade::guardRecharge)||
           !readTimer(a.warning,raceArcade::warningTime)||!readTimer(a.jam,raceArcade::jamTime)||
           !(in>>a.cue>>a.serial>>armed)||a.cue<DR_QUIET||a.cue>DR_GUARDED||
           a.serial<0||armed<0||armed>1)return false;
        a.launchArmed=armed!=0;
    }
    if(!circuit::decode(s,in))return false;
    std::string dbTag;int dbVersion=0,dbFlag=-1;
    if(!(in>>dbTag>>dbVersion>>dbFlag)||dbTag!="DB"||dbVersion!=2||dbFlag<0||dbFlag>1)return false;
    s.derby=dbFlag!=0;
    if(s.derby)for(auto& c:s.cars)c.arcade.trackEvent=DR_NORMAL;   // circuit events never run in the arena
    int ffaFlag=0;
    if(!(in>>s.carCount>>ffaFlag)||s.carCount<2||s.carCount>DeathRaceState::MAX_CARS||ffaFlag<0||ffaFlag>1)return false;
    s.derbyFfa=ffaFlag!=0;
    if(s.derbyFfa&&(!s.derby||s.carCount<p5::DERBY_FFA_MIN_CARS))return false;
    if(!s.derbyFfa&&s.carCount!=2)return false;
    if(s.winner>=s.carCount)return false;
    for(int ci=0;ci<s.carCount;++ci){if(!(in>>s.cars[ci].score)||s.cars[ci].score<0||s.cars[ci].score>1000)return false;}
    for(int ci=2;ci<s.carCount;++ci){auto& c=s.cars[ci];int driverAlive=0;
        if(!(in>>c.pos.x>>c.pos.y>>c.pos.z>>c.vel.x>>c.vel.y>>c.vel.z>>c.yaw>>c.speed>>c.steer>>c.wheels
             >>c.health>>c.respawn>>c.protect>>c.driver>>c.revision>>c.destructions>>c.event
             >>driverAlive>>c.lastDamager>>c.nitro>>c.launchers>>c.hitEvent>>c.lastHitPart
             >>c.rollover>>c.rollDirection))return false;
        if(!finite(c.pos.x,-170,170)||!finite(c.pos.y,-5,50)||!finite(c.pos.z,-170,170)
           ||!finite(c.vel.x,-60,60)||!finite(c.vel.y,-60,60)||!finite(c.vel.z,-60,60)
           ||!finite(c.yaw,-PI-.01f,PI+.01f)||!finite(c.speed,-20,48.01f)||!finite(c.steer,-1,1)
           ||!finite(c.wheels,-100000,100000)||!finite(c.health,0,s.config.health)
           ||!finite(c.respawn,0,20)||!finite(c.protect,0,10)||c.driver<0||c.driver>1000000
           ||c.revision<1||c.destructions<0||c.event<0||driverAlive<0||driverAlive>1
           ||(driverAlive&&!c.driver)||c.lastDamager<0||c.lastDamager>1000000
           ||!finite(c.nitro,0,s.config.nitroCapacity)||c.launchers<0||c.launchers>16
           ||c.hitEvent<0||c.lastHitPart< -1||c.lastHitPart>DR_BODY
           ||!finite(c.rollover,0,5)||!finite(c.rollDirection,-1,1))return false;
        if(c.driver){if(std::find(seats.begin(),seats.end(),c.driver)!=seats.end())return false;seats.push_back(c.driver);}
        c.driverAlive=driverAlive!=0;c.grounded=true;
        c.tires.fill(s.config.tireHealth);c.zones.fill(s.config.zoneHealth);
    }
    if(in>>extra)return false;out=s;return true;
}
