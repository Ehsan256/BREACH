#include "death_race_rush.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <istream>
#include <ostream>

// The existing text protocol has a 1,400 byte payload ceiling. Use a fixed
// width printable suffix, including all four oil patches even at full load.
// Positions use centimetres. Timers are milliseconds except oil life (10 ms).
namespace circuit {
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
}
bool decode(DeathRaceState& s,std::istream& in){
    std::string data;
    if(!(in>>data)||data.size()!=97)return false;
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
    return valid&&at==data.size();
}
}
