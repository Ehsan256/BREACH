#include "pvp.h"
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

// " XT" follows the powers section: the host switches, then one mask per player naming
// the parts that are in use, so an unused feature costs two characters a player.
namespace {
enum { XT_WARP=1, XT_SWAP=2, XT_LEASH=4, XT_BOX=8, XT_CAMP=16, XT_HEART=32, XT_LIT=64, XT_ALL=127 };
constexpr long long XT_ID=1000000, XT_CLOCK=10000000, XT_POS=200000;

long long milli(float v){return std::llround(v*1000.0);}
// Round each struct's time origin once and send its deadlines relative to it, so
// independent rounding cannot push a valid deadline past the strict checks. 0 = unset.
long long after(long long at,float origin,float time){return time>0?at+milli(time-origin):0;}
void writePos(std::ostream& out,const Vec3& v){out<<' '<<std::llround(v.x*100.0)<<' '<<std::llround(v.y*100.0)<<' '<<std::llround(v.z*100.0);}
bool number(std::istream& in,long long& v,long long low,long long high){return (in>>v)&&v>=low&&v<=high;}
bool integer(std::istream& in,int& v,int low,int high){long long n;if(!number(in,n,low,high))return false;v=int(n);return true;}
bool readPos(std::istream& in,Vec3& v,float scale=.01f,long long limit=XT_POS){
    long long x,y,z;
    if(!number(in,x,-limit,limit)||!number(in,y,-limit,limit)||!number(in,z,-limit,limit))return false;
    v={x*scale,y*scale,z*scale};return true;
}
bool moment(std::istream& in,float& v,float latest){
    long long n,high=milli(latest);if(high>XT_CLOCK)high=XT_CLOCK;
    if(!number(in,n,0,high))return false;
    v=n*.001f;return true;
}
int usedParts(const InfectionPlayer& p){
    const auto& s=p.swap;const auto& l=p.leash;const auto& b=p.box;
    int mask=0;
    if(p.warp.serial)mask|=XT_WARP;
    if(s.request||s.serial||s.used||s.life||s.result!=ISW_READY||s.until>0||s.ready>0||s.doneAt>0)mask|=XT_SWAP;
    if(l.request||l.serial||l.life||l.phase!=ILP_NONE||l.result!=ILR_READY||l.ready>0||l.first||l.second)mask|=XT_LEASH;
    if(b.used||b.live||b.carrier||b.flashes)mask|=XT_BOX;
    if(p.campSince>=0)mask|=XT_CAMP;
    if(p.heart.used)mask|=XT_HEART;
    if(p.litUntil>0)mask|=XT_LIT;
    return mask;
}
}

void infectionExtrasEncode(std::ostream& out,const PvpSnapshot& snapshot){
    out<<" XT "<<(snapshot.infection.extras&INFECTION_EXTRAS_MASK);
    for(const auto& player:snapshot.pl){
        const auto& p=player.infection;const int mask=usedParts(p);
        out<<' '<<mask;
        if(mask&XT_WARP){
            const auto& w=p.warp;
            out<<' '<<w.serial<<' '<<w.life<<' '<<milli(std::max(0.f,w.at));writePos(out,w.pos);
        }
        if(mask&XT_SWAP){
            const auto& s=p.swap;const long long at=milli(std::max(0.f,s.at));const float origin=std::max(0.f,s.at);
            out<<' '<<s.request<<' '<<s.result<<' '<<s.used<<' '<<s.life<<' '<<s.target<<' '<<s.targetLife<<' '<<s.serial
               <<' '<<at<<' '<<after(at,origin,s.until)<<' '<<after(at,origin,s.ready)<<' '<<after(at,origin,s.doneAt);
            writePos(out,s.from);writePos(out,s.to);
        }
        if(mask&XT_LEASH){
            const auto& l=p.leash;const long long at=milli(std::max(0.f,l.at));const float origin=std::max(0.f,l.at);
            out<<' '<<l.request<<' '<<l.result<<' '<<l.serial<<' '<<l.life<<' '<<l.phase
               <<' '<<l.first<<' '<<l.firstLife<<' '<<l.second<<' '<<l.secondLife
               <<' '<<at<<' '<<after(at,origin,l.until)<<' '<<after(at,origin,l.ready)
               <<' '<<std::llround(clampf(l.health,0,INFECTION_LEASH_HEALTH)*100.0)<<' '<<std::llround(std::max(0.f,l.reach)*100.0);
            writePos(out,l.from);writePos(out,l.anchor);
            // The aim is a direction: centimetre steps would bend a 12 m throw.
            out<<' '<<std::llround(l.aim.x*10000.0)<<' '<<std::llround(l.aim.y*10000.0)<<' '<<std::llround(l.aim.z*10000.0);
        }
        if(mask&XT_BOX){
            const auto& b=p.box;
            out<<' '<<int(b.used)<<' '<<int(b.live)<<' '<<b.carrier<<' '<<b.flashes
               <<' '<<milli(std::max(0.f,b.path.born))<<' '<<milli(b.path.flight)<<' '<<milli(b.path.arc);
            writePos(out,b.path.start);writePos(out,b.path.end);writePos(out,b.rest);
            out<<' '<<milli(std::remainder(b.yaw,2*PI));
        }
        if(mask&XT_CAMP)out<<' '<<milli(p.campSince);
        if(mask&XT_HEART){
            const auto& h=p.heart;const float origin=std::max(0.f,h.path.born);const long long at=milli(origin);
            out<<' '<<h.used<<' '<<h.legs<<' '<<h.hitBy<<' '<<at<<' '<<milli(h.path.flight)<<' '<<milli(h.path.arc)
               <<' '<<after(at,origin,h.ends)<<' '<<after(at,origin,h.hitAt)<<' '<<milli(std::remainder(h.yaw,2*PI));
            writePos(out,h.path.start);writePos(out,h.path.end);
            for(int i=0;i<h.legs;++i)writePos(out,h.route[i]);
        }
        if(mask&XT_LIT)out<<' '<<milli(p.litUntil);
    }
    const auto& bell=snapshot.infection.bell;const auto& hour=snapshot.infection.hour;
    out<<" SV "<<int(bell.placed)<<' '<<bell.uses<<' '<<bell.ringer<<' '<<bell.serial<<' '<<milli(clampf(bell.progress,0,1))<<' '<<milli(std::max(0.f,bell.until));
    writePos(out,bell.pos);
    out<<' '<<milli(std::max(0.f,hour.calm))<<' '<<milli(std::max(0.f,hour.until))<<' '<<hour.serial;
}

bool infectionExtrasDecode(std::istream& in,PvpSnapshot& snapshot){
    std::string tag;
    if(!(in>>tag)||tag!="XT"||!integer(in,snapshot.infection.extras,0,INFECTION_EXTRAS_MASK))return false;
    const float now=snapshot.t;
    const int ids=int(XT_ID);
    for(auto& player:snapshot.pl){
        auto& p=player.infection;int mask=0;
        if(!integer(in,mask,0,XT_ALL))return false;
        p.warp={};p.swap={};p.leash={};p.box={};p.campSince=-1;p.heart={};p.litUntil=0;
        if(mask&XT_WARP){
            auto& w=p.warp;
            if(!integer(in,w.serial,1,ids)||!integer(in,w.life,1,ids)||!moment(in,w.at,now+.2f)||!readPos(in,w.pos))return false;
        }
        if(mask&XT_SWAP){
            auto& s=p.swap;
            if(!integer(in,s.request,0,ids)||!integer(in,s.result,ISW_READY,ISW_UNAVAILABLE)||!integer(in,s.used,0,INFECTION_SWAP_CHARGES)||
               !integer(in,s.life,0,ids)||!integer(in,s.target,0,ids)||!integer(in,s.targetLife,0,ids)||!integer(in,s.serial,0,ids)||
               !moment(in,s.at,now+.2f)||!moment(in,s.until,now+INFECTION_SWAP_WINDUP+.3f)||!moment(in,s.ready,now+60)||
               !moment(in,s.doneAt,now+.2f)||!readPos(in,s.from)||!readPos(in,s.to)||(s.until>0&&(!s.target||!s.serial)))return false;
        }
        if(mask&XT_LEASH){
            auto& l=p.leash;int health=0,reach=0;
            if(!integer(in,l.request,0,ids)||!integer(in,l.result,ILR_READY,ILR_UNAVAILABLE)||!integer(in,l.serial,0,ids)||
               !integer(in,l.life,0,ids)||!integer(in,l.phase,ILP_NONE,ILP_HELD)||!integer(in,l.first,0,ids)||!integer(in,l.firstLife,0,ids)||
               !integer(in,l.second,0,ids)||!integer(in,l.secondLife,0,ids)||!moment(in,l.at,now+.2f)||!moment(in,l.until,now+60)||
               !moment(in,l.ready,now+60)||!integer(in,health,0,int(INFECTION_LEASH_HEALTH*100))||!integer(in,reach,0,int(XT_POS))||
               !readPos(in,l.from)||!readPos(in,l.anchor)||!readPos(in,l.aim,.0001f,XT_POS*100)||(l.phase==ILP_HELD&&l.first<=0))return false;
            l.health=health*.01f;l.reach=reach*.01f;
        }
        if(mask&XT_BOX){
            auto& b=p.box;int used=0,live=0,flight=0,arc=0,yaw=0;
            if(!integer(in,used,0,1)||!integer(in,live,0,1)||!integer(in,b.carrier,0,ids)||!integer(in,b.flashes,0,INFECTION_BOX_FLASHES)||
               !moment(in,b.path.born,now+.2f)||!integer(in,flight,0,10000)||!integer(in,arc,0,100000)||
               !readPos(in,b.path.start)||!readPos(in,b.path.end)||!readPos(in,b.rest)||!integer(in,yaw,-3142,3142)||(b.carrier&&!live))return false;
            b.used=used!=0;b.live=live!=0;b.path.flight=flight*.001f;b.path.arc=arc*.001f;b.yaw=yaw*.001f;
        }
        if((mask&XT_CAMP)&&!moment(in,p.campSince,now+.1f))return false;
        if(mask&XT_HEART){
            auto& h=p.heart;int flight=0,arc=0,yaw=0;
            if(!integer(in,h.used,1,INFECTION_HEARTS)||!integer(in,h.legs,1,int(h.route.size()))||!integer(in,h.hitBy,0,ids)||
               !moment(in,h.path.born,now+.2f)||!integer(in,flight,0,10000)||!integer(in,arc,0,100000)||
               !moment(in,h.ends,now+10+INFECTION_HEART_RISE+INFECTION_HEART_SECONDS)||!moment(in,h.hitAt,now+.2f)||
               !integer(in,yaw,-3142,3142)||!readPos(in,h.path.start)||!readPos(in,h.path.end))return false;
            for(int i=0;i<h.legs;++i)if(!readPos(in,h.route[i]))return false;
            h.path.flight=flight*.001f;h.path.arc=arc*.001f;h.yaw=yaw*.001f;
        }
        if((mask&XT_LIT)&&!moment(in,p.litUntil,now+INFECTION_HEART_LIT+.2f))return false;
    }
    auto& bell=snapshot.infection.bell;auto& hour=snapshot.infection.hour;int placed=0,progress=0;bell={};hour={};
    if(!(in>>tag)||tag!="SV"||!integer(in,placed,0,1)||!integer(in,bell.uses,0,INFECTION_BELL_USES)||!integer(in,bell.ringer,0,ids)||
       !integer(in,bell.serial,0,INFECTION_BELL_USES)||!integer(in,progress,0,1000)||!moment(in,bell.until,now+INFECTION_BELL_SILENCE+.2f)||
       !readPos(in,bell.pos)||!moment(in,hour.calm,now+INFECTION_HOUR_SECONDS+1)||!moment(in,hour.until,now+INFECTION_HOUR_SECONDS+.2f)||
       !integer(in,hour.serial,0,ids))return false;
    bell.placed=placed!=0;bell.progress=progress*.001f;
    return true;
}
