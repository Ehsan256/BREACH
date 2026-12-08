#include "infection.h"
#include <istream>
#include <ostream>
#include <cmath>

void infectionMindEncode(std::ostream& out,const InfectionMind& m) {
    out<<' '<<m.request;if(!m.request)return;
    out<<' '<<m.result<<' '<<m.serial;
    if(!m.serial)return;
    // Round the shared origin once. Independently rounding float deadlines
    // near half a millisecond can otherwise extend a valid lock by 1ms
    // and make the strict snapshot decoder reject the rest of the match.
    const auto at=std::lround(m.at*1000);
    out<<' '<<m.life<<' '<<m.target<<' '<<m.targetLife<<' '<<at
       <<' '<<(m.until>0?at+std::lround((m.until-m.at)*1000):0)<<' '<<at+std::lround((m.ready-m.at)*1000)
       <<' '<<std::lround(m.yaw*1000)<<' '<<std::lround(m.pitch*1000);
    out<<' '<<std::lround(m.anchor.x*100)<<' '<<std::lround(m.anchor.y*100)<<' '<<std::lround(m.anchor.z*100);
    out<<' '<<m.lift<<' '<<std::lround(m.liftHeight*1000);
}
bool infectionMindDecode(std::istream& in,InfectionMind& m,int life,float now) {
    m={};if(!(in>>m.request)||m.request<0||m.request>1000000)return false;
    if(!m.request)return true;
    if(!(in>>m.result>>m.serial)||m.result<IM_LOCKED||m.result>IM_UNAVAILABLE||m.serial<0||m.serial>m.request)return false;
    if(!m.serial)return m.result!=IM_LOCKED;
    int at,until,ready,yaw,pitch,x,y,z,liftHeight;
    if(!(in>>m.life>>m.target>>m.targetLife>>at>>until>>ready>>yaw>>pitch>>x>>y>>z>>m.lift>>liftHeight)||
       m.life<1||m.life>life||m.target<1||m.target>1000000||m.targetLife<1||m.targetLife>1000000||
       at<0||at>(now+.1f)*1000||at>10000000||
       (until!=0&&until!=at+std::lround(INFECTION_MIND_SECONDS*1000))||ready!=at+std::lround(INFECTION_MIND_RECHARGE*1000)||
       yaw< -3142||yaw>3142||pitch< -1520||pitch>1520||
       x< -200000||x>200000||y< -200000||y>200000||z< -200000||z>200000||
       m.lift< -1||m.lift>1||liftHeight<0||liftHeight>12000||(m.lift<0&&liftHeight!=0))return false;
    m.at=at*.001f;m.until=until*.001f;m.ready=ready*.001f;m.yaw=yaw*.001f;m.pitch=pitch*.001f;
    m.anchor={x*.01f,y*.01f,z*.01f};m.liftHeight=liftHeight*.001f;return true;
}
