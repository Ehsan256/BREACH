#include "infection.h"
#include <istream>
#include <ostream>
#include <cmath>

void infectionStalkerEncode(std::ostream& out,const InfectionStalker& s){
    out<<' '<<s.request;
    if(!s.request)return;
    out<<' '<<s.serial<<' '<<s.life<<' '<<s.result<<' '<<s.phase<<' '<<s.count<<' '<<s.pounce
       <<' '<<std::lround(s.at*1000)<<' '<<std::lround(s.until*1000)<<' '<<std::lround(s.ready*1000)<<' '<<int(s.frame)<<' '<<int(s.hit);
    for(const auto& v:{s.normal,s.from,s.velocity})out<<' '<<std::lround(v.x*100)<<' '<<std::lround(v.y*100)<<' '<<std::lround(v.z*100);
    for(int i=0;i<s.count;++i){const auto& v=s.route[i];out<<' '<<std::lround(v.x*100)<<' '<<std::lround(v.y*100)<<' '<<std::lround(v.z*100);}
}
bool infectionStalkerDecode(std::istream& in,InfectionStalker& s,int life,float now){
    s={};if(!(in>>s.request)||s.request<0||s.request>1000000)return false;
    if(!s.request)return true;
    int at,until,ready,frame,hit;
    if(!(in>>s.serial>>s.life>>s.result>>s.phase>>s.count>>s.pounce>>at>>until>>ready>>frame>>hit)||
       s.serial<0||s.serial>1000000||s.life<0||s.life>life||s.result<IS_OK||s.result>IS_UNAVAILABLE||
       s.phase<IS_GROUND||s.phase>IS_RECOVERY||s.count<0||s.count>4||s.pounce<0||s.pounce>100000||
       at<0||at>(now+.1f)*1000||until<0||until>(now+8.f)*1000||ready<0||ready>(now+7.1f)*1000||frame<0||frame>1||hit<0||hit>1||
       (s.phase!=IS_GROUND&&(!s.serial||s.life!=life))||(s.phase==IS_APPROACH&&s.count<1)||(frame&&s.count!=4))return false;
    s.at=at*.001f;s.until=until*.001f;s.ready=ready*.001f;s.frame=frame!=0;s.hit=hit!=0;
    auto vec=[&](Vec3& v){int x,y,z;if(!(in>>x>>y>>z)||std::abs(x)>200000||std::abs(y)>200000||std::abs(z)>200000)return false;v={x*.01f,y*.01f,z*.01f};return true;};
    if(!vec(s.normal)||!vec(s.from)||!vec(s.velocity)||length2(s.normal)<.8f||length2(s.normal)>1.2f||length(s.velocity)>18.2f)return false;
    Vec3 from=s.from;float path=0;
    for(int i=0;i<s.count;++i){if(!vec(s.route[i]))return false;path+=length(s.route[i]-from);from=s.route[i];}
    if(path>72||((s.phase==IS_WINDUP||s.phase==IS_POUNCE)&&(!s.pounce||s.ready<s.at+INFECTION_STALKER_RECHARGE-.01f||s.until>s.at+1.5f)))return false;
    // A migrated host seeds contact history from a newly accepted owner pose.
    // It never sweeps from an old snapshot position to the current player.
    s.previousAt=0;return true;
}
