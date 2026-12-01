#include "christmas_presentation.h"

bool christmasActorVisible(const ChristmasState& s,const ChristmasPlayer* p){
    return s.started&&p&&p->connected&&p->status==CHRISTMAS_ALIVE;
}
bool christmasSnowPoseAllowed(const ChristmasState& s,const ChristmasPlayer* p){
    return christmasActorVisible(s,p)&&p->id!=s.santaId&&s.stage!=CHRISTMAS_SIEGE&&p->cookieGun==0&&s.fighting();
}
int christmasVisibleSantaWeapon(const ChristmasState& s,int weapon){
    return s.stage==CHRISTMAS_SIEGE?0:s.stage==CHRISTMAS_KINGDOM?1:weapon;
}
void ChristmasPresentationEvents::observe(const ChristmasState& s){
    arrivals.clear();escapes.clear();
    const bool reset=epoch!=s.epoch||turn!=s.turn;
    if(reset){epoch=s.epoch;turn=s.turn;admission.clear();arrivalSerial.clear();status.clear();}
    for(auto it=admission.begin();it!=admission.end();)if(!s.find(it->first)){
        arrivalSerial.erase(it->first);status.erase(it->first);it=admission.erase(it);
    }else ++it;
    for(const auto& p:s.players){
        auto oldArrival=arrivalSerial.find(p.id),oldStatus=status.find(p.id);
        const auto oldAdmission=admission.find(p.id);
        if(!reset&&p.connected&&oldAdmission!=admission.end()&&oldAdmission->second==p.admission){
            if(oldArrival!=arrivalSerial.end()&&p.arrivalSerial>oldArrival->second)arrivals.push_back(p.id);
            if(oldStatus!=status.end()&&p.status==CHRISTMAS_ESCAPED&&oldStatus->second!=CHRISTMAS_ESCAPED)escapes.push_back(p.id);
        }
        admission[p.id]=p.admission;arrivalSerial[p.id]=p.arrivalSerial;status[p.id]=p.status;
    }
}
