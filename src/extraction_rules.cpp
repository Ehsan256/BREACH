#include "extraction.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <cstring>

const ExtractCreatureDef EX_CREATURES[XC_COUNT]={
    {"THE STALKER",130,5.6f,.85f,24,.65f,2.6f},
    {"IRONHIDE",420,2.5f,1.35f,48,1.35f,4.2f},
    {"THE SIREN",110,2.1f,1.15f,16,2.3f,9},
    {"CEILING LURKER",165,4.8f,.8f,34,.9f,3.5f},
    {"BILEWEAVER",180,2.0f,1.0f,13,1.5f,5.5f},
    {"THE HUNTER",260,4.3f,1.15f,36,1.0f,3.4f},
    {"THE FURNACE WARDEN",1800,2.5f,2.0f,82,1.7f,4.3f},
    {"THE CHOIR BELOW",2100,2.2f,1.85f,68,2.0f,5.0f},
    {"HARROW / PATIENT ZERO",2600,4.0f,2.15f,92,1.4f,3.8f}
};
const ExtractChapter EX_CHAPTERS[7]={
    {"01 / DEAD AIR","HOLD E AT THE FIELD RADIO TO BEGIN", "ECHO: Blackwater is silent. Find the records. Follow the amber lamps north.",{0,0,17},-12,-1},
    {"02 / THE EMPTY VILLAGE","RECOVER THE EVACUATION MANIFEST", "ECHO: They were taken to the pumping station. Check the houses for supplies.",{-8,0,-39},-66,-1},
    {"03 / THE DROWNED WORKS","RESTORE POWER AT THE PUMP BREAKER", "ECHO: Keep out of the green pools. Something is calling from the culvert.",{8,0,-88},-112,-1},
    {"04 / THE FURNACE","KILL THE WARDEN / RELEASE THE BLAST DOOR", "ECHO: Its shell opens after a strike. Bait the charge, then hit the exposed core.",{-8,0,-144},-166,XC_WARDEN},
    {"05 / CONTAINMENT","SILENCE THE CHOIR / RECOVER THE SAMPLE", "ECHO: Break line of sight when it sings. Its light marks where the floor will erupt.",{8,0,-202},-224,XC_CHOIR},
    {"06 / PATIENT ZERO","KILL HARROW / UNLOCK THE RESCUE CORRIDOR", "ECHO: It is tracking you. Dodge the marked strike. The core opens while it recovers.",{-8,0,-258},-280,XC_HARROW},
    {"07 / LAST LIGHT","HOLD E AT THE BEACON TO CALL RESCUE", "ECHO: Fuel line is damaged. Hold the landing zone while we reroute. Nobody gets left behind.",{0,0,-310},-342,-1}
};
const ExtractCache EX_CACHES[10]={
    {{-25,0,-28},0,"CIVIL DEFENCE STORES"},{{25,0,-51},2,"EVACUATION TAPE"},
    {{-27,0,-92},1,"SEALED MEDICAL LOCKER"},{{26,0,-106},3,"LOST PATROL ARMORY"},
    {{-25,0,-134},0,"WORKSHOP RESERVE"},{{26,0,-153},2,"FURNACE INCIDENT LOG"},
    {{-26,0,-190},1,"QUARANTINE MEDICINE"},{{26,0,-211},2,"PATIENT ZERO RECORD"},
    {{-26,0,-252},3,"EMERGENCY ARMORY"},{{23,0,-299},0,"FLIGHT CREW SUPPLIES"}
};
float extractionHpScale(int n,bool boss) { n=std::max(1,std::min(n,8));return 1+(n-1)*(boss?.60f:.18f); }
float extractionDamageScale(int n) { return 1+std::min(7,std::max(0,n-1))*.025f; }
int extractionEncounterCount(int stage,int n) {
    const int solo[]={0,14,18,20,22,24,24,42,12};
    return std::min(96,solo[std::max(0,std::min(stage,8))]+std::max(0,std::min(n,8)-1)*(stage>=7?10:5));
}
void ExtractionState::reset(int run) { *this=ExtractionState();epoch=std::max(1,run); }
Vec3 ExtractionState::objective() const { return stage>=8?Vec3(0,0,-326):EX_CHAPTERS[std::min(6,stage)].terminal; }
float ExtractionState::gate() const { return EX_CHAPTERS[std::min(6,stage)].gateZ; }
void ExtractionState::fail(int why) { if(!result) {result=2;reason=why;hold=0;} }
void ExtractionState::tick(float dt,const std::vector<ExtractParticipant>& team) {
    if(result || !std::isfinite(dt) || dt<=0) return;
    dt=std::min(dt,.1f);participants=std::max(1,(int)team.size());peakPlayers=std::max(peakPlayers,participants);
    int alive=0,nearCount=0;bool use=false;Vec3 o=objective();
    for(auto& p:team) if(p.alive) { alive++;float d=length(p.pos-o);if(d<(stage==8?6.0f:3.2f)) {nearCount++;use|=p.use;} }
    wipe=alive?0:wipe+dt;if(wipe>2.5f) {fail(1);return;}
    if(stage>0) elapsed+=dt;
    stageTime+=dt;if(elapsed>=1800) {fail(4);return;}
    if(stage==7) { timer=std::max(0.0f,timer-dt);if(timer<=0) {stage=8;stageTime=hold=0;timer=45;}return; }
    if(stage==8) {
        timer=std::max(0.0f,timer-dt);boarded=nearCount;
        hold=nearCount==alive && alive>0 ? hold+dt : 0;
        if(hold>=2) {result=1;return;}
        if(timer<=0) fail(2);
        return;
    }
    bool rally=true;if(stage==0) for(auto& p:team) if(p.alive && length(p.pos-o)>18) rally=false;
    bool gateReady=EX_CHAPTERS[stage].boss<0 || bossDefeated;
    hold=use && rally && gateReady ? hold+dt : std::max(0.0f,hold-dt*2);
    float need=stage==0?2.0f:(stage==6?5.0f:3.0f);
    if(hold>=need) {
        stage++;hold=stageTime=0;bossId=0;bossStarted=bossDefeated=false;
        if(stage==7) timer=90+std::min(4,participants-1)*5-std::min(3,intel)*5;
    }
}
std::string extractionEncode(const ExtractionState& s) {
    char b[512];snprintf(b,sizeof b,"XR %d %d %d %d %d %d %d %d %d %d %d %d %d %u %.2f %.2f %.2f %.2f %d %d",
        s.epoch,s.seq,s.stage,s.result,s.reason,s.participants,s.peakPlayers,s.bossId,s.bosses,s.slain,s.caches,s.intel,s.boarded,s.lootMask,s.elapsed,s.stageTime,s.hold,s.timer,s.bossStarted?1:0,s.bossDefeated?1:0);return b;
}
bool extractionDecode(const char* line,ExtractionState& s) {
    if(!line || strncmp(line,"XR ",3))return false;ExtractionState n;int started,dead,used=0;
    if(sscanf(line,"XR %d %d %d %d %d %d %d %d %d %d %d %d %d %u %f %f %f %f %d %d %n",
        &n.epoch,&n.seq,&n.stage,&n.result,&n.reason,&n.participants,&n.peakPlayers,&n.bossId,&n.bosses,&n.slain,&n.caches,&n.intel,&n.boarded,&n.lootMask,&n.elapsed,&n.stageTime,&n.hold,&n.timer,&started,&dead,&used)!=20 || line[used])return false;
    if(n.epoch<=0||n.seq<0||n.stage<0||n.stage>8||n.result<0||n.result>2||n.reason<0||n.reason>4||n.participants<1||n.participants>8||n.peakPlayers<n.participants||n.peakPlayers>8||n.bossId<0||n.bosses<0||n.bosses>3||n.slain<0||n.slain>100000||n.caches<0||n.caches>10||n.intel<0||n.intel>3||n.boarded<0||n.boarded>8||n.lootMask>1023||started<0||started>1||dead<0||dead>1)return false;
    for(float f:{n.elapsed,n.stageTime,n.hold,n.timer})if(!std::isfinite(f)||f<0||f>3600)return false;
    if(n.epoch<s.epoch || (n.epoch==s.epoch && n.seq<=s.seq))return false;
    n.bossStarted=started!=0;n.bossDefeated=dead!=0;s=n;return true;
}
std::string extractionHazardsEncode(int epoch,int seq,const std::vector<ExtractHazard>& h) {
    std::ostringstream s;s.setf(std::ios::fixed);s.precision(2);s<<"XH "<<epoch<<' '<<seq<<' '<<h.size();
    for(auto& p:h)s<<' '<<p.id<<' '<<p.kind<<' '<<p.pos.x<<' '<<p.pos.z<<' '<<p.radius<<' '<<p.delay<<' '<<p.life<<' '<<p.pos.y;
    return s.str();
}
bool extractionHazardsDecode(const char* line,int epoch,int& seq,std::vector<ExtractHazard>& h) {
    if(!line)return false;std::istringstream s(line);std::string tag;int e,q,n;
    if(!(s>>tag>>e>>q>>n)||tag!="XH"||e!=epoch||q<=seq||n<0||n>12)return false;
    std::vector<ExtractHazard> out;
    for(int i=0;i<n;i++){ExtractHazard p;if(!(s>>p.id>>p.kind>>p.pos.x>>p.pos.z>>p.radius>>p.delay>>p.life>>p.pos.y))return false;
        if(p.kind<0||p.kind>3||p.id<=0)return false;
        for(float f:{p.pos.x,p.pos.y,p.pos.z,p.radius,p.delay,p.life})if(!std::isfinite(f)||std::fabs(f)>1000)return false;
        if(p.radius<.1f||p.radius>15||p.delay<0||p.life<0)return false;out.push_back(p);}
    if(s>>tag)return false;seq=q;h=out;return true;
}
