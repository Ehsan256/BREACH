#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
std::pair<int,int> key(int a,int b){return {std::min(a,b),std::max(a,b)};}
bool idOk(int id){return id>0&&id<=1000000;}
bool duelOk(const EvoDuel& d){return idOk(d.a)&&idOk(d.b)&&d.a<d.b&&d.ak>=0&&d.bk>=0&&d.ak<=100000&&d.bk<=100000&&
    (d.owner==d.a||d.owner==d.b)&&d.run>0&&d.run<=std::max(d.ak,d.bk)&&d.seq>0&&d.seq<=10000000;}
std::string cleanName(const PvpMatch& match,int id){
    const auto* p=match.find(id);std::string s;
    if(p)for(unsigned char c:p->name)if(c>=32&&c<127){s.push_back((char)c);if(s.size()==18)break;}
    return s.empty()?"PLAYER":s;
}
void writeDuel(std::ostream& out,const EvoDuel& d){out<<d.a<<' '<<d.b<<' '<<d.ak<<' '<<d.bk<<' '<<d.owner<<' '<<d.run;}
bool readDuel(std::istream& in,EvoDuel& d){return bool(in>>d.a>>d.b>>d.ak>>d.bk>>d.owner>>d.run)&&duelOk(d);}
}

void evoRivalryTrack(EvoRivalryState& s,const PvpMatch& m){
    if(!m.active||m.mode!=PVP_EVOLUTION||m.epoch<=0)return;
    if(s.epoch!=m.epoch){s=EvoRivalryState();s.epoch=m.epoch;}
    int lead=0;for(const auto& p:m.pl)if(p.present)lead=std::max(lead,p.evolutionStage);
    for(const auto& p:m.pl)if(p.present){
        auto& a=s.awards[p.id];a.id=p.id;a.seq=s.seq;
        const int gap=lead-p.evolutionStage;
        a.peakGap=std::max(a.peakGap,gap);a.comeback=std::max(a.comeback,a.peakGap-gap);
        if(a.stage!=p.evolutionStage){a.stage=p.evolutionStage;a.stageDeaths=0;}
        if(a.life!=p.life){a.life=p.life;a.finalAt=-1;}
        if(p.alive&&p.evolutionStage==m.evolutionStageCount()-1&&a.finalAt<0)a.finalAt=m.t;
        if(!p.alive&&a.finalAt>=0){const float duration=std::max(.001f,m.t-a.finalAt);
            if(a.shortestFinal<0||duration<a.shortestFinal)a.shortestFinal=duration;a.finalAt=-1;}
    }
}
bool evoRivalryKill(EvoRivalryState& s,const PvpMatch& m,int killer,int victim,int event,EvoRivalryEvent& out){
    if(!m.active||m.mode!=PVP_EVOLUTION||killer==victim||event<=s.seq||!idOk(killer)||!idOk(victim)||!m.find(killer)||!m.find(victim))return false;
    if(s.epoch!=m.epoch){s=EvoRivalryState();s.epoch=m.epoch;}
    auto pair=key(killer,victim);if(!s.duels.count(pair)&&s.duels.size()>=120)return false;
    auto& d=s.duels[pair];d.a=pair.first;d.b=pair.second;
    const bool revenge=d.owner==victim&&d.run>=3;
    if(killer==d.a)++d.ak;else ++d.bk;
    d.run=d.owner==killer?d.run+1:1;d.owner=killer;d.seq=event;s.seq=event;
    out={event,killer,victim,revenge?2:d.run==3?1:0,m.t,d};
    auto& award=s.awards[victim];const int stage=m.find(victim)->evolutionStage;
    if(award.stage!=stage){award.stage=stage;award.stageDeaths=0;}
    award.stageDeaths=std::min(100000,award.stageDeaths+1);award.struggle=std::max(award.struggle,award.stageDeaths);
    evoRivalryTrack(s,m);return true;
}
std::string evoRivalryEncodeEvent(int epoch,const EvoRivalryEvent& e){
    std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"EVR E "<<epoch<<' '<<e.seq<<' '<<e.killer<<' '<<e.victim<<' '<<e.kind<<' '<<e.at<<' ';writeDuel(o,e.duel);return o.str();
}
std::vector<std::string> evoRivalryEncodeState(const EvoRivalryState& s){
    std::vector<std::string> lines;
    for(const auto& kv:s.duels){std::ostringstream o;o<<"EVR P "<<s.epoch<<' '<<kv.second.seq<<' ';writeDuel(o,kv.second);lines.push_back(o.str());}
    for(const auto& kv:s.awards){const auto& a=kv.second;std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"EVR A "<<s.epoch<<' '<<s.seq<<' '<<a.id<<' '<<a.peakGap<<' '<<a.comeback<<' '<<a.struggle<<' '<<a.shortestFinal;lines.push_back(o.str());}
    return lines;
}
bool evoRivalryDecode(EvoRivalryState& s,const std::string& line,EvoRivalryEvent* event){
    if(event)*event=EvoRivalryEvent();
    if(line.size()>250||line.rfind("EVR ",0))return false;
    std::istringstream in(line.substr(4));char kind;int epoch,seq;std::string extra;
    if(!(in>>kind>>epoch>>seq)||epoch<=0||epoch!=s.epoch||seq<0||seq>10000000)return false;
    if(kind=='A'){
        EvoAward a;a.seq=seq;if(!(in>>a.id>>a.peakGap>>a.comeback>>a.struggle>>a.shortestFinal)||in>>extra||!idOk(a.id)||a.peakGap<0||a.peakGap>=PVP_EVOLUTION_MAX_STAGES||a.comeback<0||a.comeback>a.peakGap||a.struggle<0||a.struggle>100000||!std::isfinite(a.shortestFinal)||a.shortestFinal< -1||a.shortestFinal>86400)return false;
        if(!s.awards.count(a.id)&&s.awards.size()>=PVP_MAX_PLAYERS)return false;
        auto& old=s.awards[a.id];if(seq<old.seq)return false;
        old.id=a.id;old.seq=seq;old.peakGap=std::max(old.peakGap,a.peakGap);old.comeback=std::max(old.comeback,a.comeback);old.struggle=std::max(old.struggle,a.struggle);
        if(a.shortestFinal>=0&&(old.shortestFinal<0||a.shortestFinal<old.shortestFinal))old.shortestFinal=a.shortestFinal;return true;
    }
    EvoRivalryEvent e;e.seq=seq;e.duel.seq=seq;
    if(kind=='E'){
        if(!(in>>e.killer>>e.victim>>e.kind>>e.at)||!idOk(e.killer)||!idOk(e.victim)||e.killer==e.victim||e.kind<0||e.kind>2||!std::isfinite(e.at)||e.at<0||e.at>86400)return false;
    }else if(kind!='P')return false;
    if(!readDuel(in,e.duel)||in>>extra)return false;
    const auto pair=key(e.duel.a,e.duel.b);
    if(kind=='E'&&(key(e.killer,e.victim)!=pair||e.duel.owner!=e.killer||(e.kind==1&&e.duel.run!=3)||(e.kind==2&&e.duel.run!=1)))return false;
    if(!s.duels.count(pair)&&s.duels.size()>=120)return false;
    auto& old=s.duels[pair];const bool fresh=seq>=old.seq;if(fresh)old=e.duel;
    s.seq=std::max(s.seq,seq);
    if(kind=='E'&&seq>s.seenEvent){s.seenEvent=seq;if(fresh&&event)*event=e;}
    return true;
}
void Game::evoRivalryReset(){evoRivalry=EvoRivalryState();evoRivalry.epoch=pvpEvolutionOn()?pvpm.epoch:0;}
void Game::evoRivalryPresent(const EvoRivalryEvent& e){
    if(e.killer!=pvpLocalId()&&e.victim!=pvpLocalId())return;
    if(pvpm.t-e.at>3||e.at-pvpm.t>1)return;
    evoRivalry.rival=e.killer==pvpLocalId()?e.victim:e.killer;
    if(!e.kind)return;
    evoRivalry.card=e;evoRivalry.cardUntil=gameTime+2.6f;
    audio.play(e.kind==2?SND_POWERUP:SND_UI,.48f,0,e.kind==2?.85f:1.15f);
    audio.play(SND_EQUIP,.3f,0,.75f);
}
void Game::evoRivalryOnKill(int killer,int victim,int event){
    if(!pvpEvolutionOn()||(net.active()&&!net.isHost()))return;
    EvoRivalryEvent e;if(!evoRivalryKill(evoRivalry,pvpm,killer,victim,event,e))return;
    evoRivalry.seenEvent=event;evoRivalryPresent(e);evoRivalry.sync=0;
    if(net.isHost())net.sendPvp(evoRivalryEncodeEvent(pvpm.epoch,e),true);
}
bool Game::evoRivalryRead(const char* line){
    if(!line||std::string(line).rfind("EVR ",0))return false;
    if(!pvpEvolutionOn()||net.isHost())return true;
    if(evoRivalry.epoch!=pvpm.epoch)evoRivalryReset();
    EvoRivalryEvent e;if(evoRivalryDecode(evoRivalry,line,&e)&&e.seq>0)evoRivalryPresent(e);return true;
}
void Game::evoRivalryUpdate(float dt){
    if(!pvpEvolutionOn())return;
    if(evoRivalry.epoch!=pvpm.epoch)evoRivalryReset();
    if(!net.active()||net.isHost()){
        evoRivalryTrack(evoRivalry,pvpm);evoRivalry.sync-=dt;
        if(net.isHost()&&evoRivalry.sync<=0){
            evoRivalry.sync=1.25f;
            evoRivalry.outgoing=evoRivalryEncodeState(evoRivalry);evoRivalry.sendCursor=0;
        }
        // Spread repair traffic across frames, including a full 16-player
        // matrix, so replay chunks and vital health messages keep their slots.
        if(net.isHost())for(int n=0;n<8&&evoRivalry.sendCursor<evoRivalry.outgoing.size();++n)
            net.sendPvp(evoRivalry.outgoing[evoRivalry.sendCursor++],false);
    }
}
void Game::evoRivalryDrawHud(){
    if(!pvpEvolutionOn()||pvpm.over)return;
    const float u=hudUi((float)width,(float)height),cx=width*.5f;
    const auto pair=evoRivalry.duels.find(key(pvpLocalId(),evoRivalry.rival));
    if(pair!=evoRivalry.duels.end()){
        const auto& d=pair->second;const auto layout=hudLayout((float)width,(float)height);
        const float x=layout[HE_TEAMMATES].x,y=layout[HE_TEAMMATES].y+112*u,w=layout[HE_TEAMMATES].w;
        const int us=d.a==pvpLocalId()?d.ak:d.bk,them=d.a==pvpLocalId()?d.bk:d.ak;
        hud.rect(x,y,w,47*u,{.025f,.035f,.06f,.84f});hud.rect(x,y,3*u,47*u,{1,.32f,.44f,.8f});
        const std::string label="RIVAL / "+cleanName(pvpm,evoRivalry.rival);
        hud.text(fontSmall,x+10*u,y+6*u,hudFit(.31f*u,fontSmall.measure(label,.31f*u),w-18*u),{.94f,.65f,.7f,1},label);
        hud.text(fontSmall,x+10*u,y+23*u,.43f*u,{.95f,.96f,1,1},std::to_string(us)+"  :  "+std::to_string(them)+"   HEAD TO HEAD");
    }
    const float left=evoRivalry.cardUntil-gameTime;if(left<=0)return;
    const auto& e=evoRivalry.card;const bool won=e.killer==pvpLocalId();
    const float age=2.6f-left,alpha=clampf(left/.4f,0,1),entrance=1-std::exp(-age*14);
    const Vec4 tint=e.kind==2?Vec4(1,.19f,.35f,alpha):Vec4(1,.67f,.16f,alpha);
    const float y=height*.25f-22*u*(1-entrance),w=360*u*entrance;
    hud.rect(cx-w*.5f,y,w,72*u,{.025f,.009f,.025f,.88f*alpha});
    hud.line(cx-w*.5f,y,cx+w*.5f,y,3*u,tint);hud.line(cx-w*.5f,y+72*u,cx+w*.5f,y+72*u,1*u,tint);
    for(int i=0;i<12;i++){
        const float side=i&1?1.f:-1.f,x=cx+side*(184+age*(27+i*7))*u,yy=y+8*u+(i/2)*10*u;
        hud.line(x,yy,x+side*12*u,yy-6*u,2*u,{tint.x,tint.y,tint.z,alpha*clampf(1-age,0,1)});
    }
    const std::string title=e.kind==2?(won?"REVENGE":"RIVAL STRIKES BACK"):(won?"DOMINATION":"NEMESIS ALERT");
    const float scale=hudFit(.60f*u,fontBig.measure(title,.60f*u),332*u);
    hud.text(fontBig,cx-fontBig.measure(title,scale)*.5f,y+8*u,scale,tint,title);
    const std::string label=cleanName(pvpm,evoRivalry.rival)+"  /  "+(e.kind==2?"STREAK BROKEN":"3 UNANSWERED KILLS");
    const float small=hudFit(.34f*u,fontSmall.measure(label,.34f*u),330*u);
    hud.text(fontSmall,cx-fontSmall.measure(label,small)*.5f,y+55*u,small,{1,.92f,.88f,alpha},label);
}
void Game::evoRivalryDrawAwards(){
    if(!pvpEvolutionOn()||!pvpm.over)return;
    const auto l=pvpPostLayout(width,height);const float u=l.ui;
    int comeback=0,struggle=0,final=0;
    for(const auto& kv:evoRivalry.awards){const auto& a=kv.second;
        if(a.comeback>0&&(!comeback||a.comeback>evoRivalry.awards.at(comeback).comeback))comeback=a.id;
        if(a.struggle>0&&(!struggle||a.struggle>evoRivalry.awards.at(struggle).struggle))struggle=a.id;
        if(a.shortestFinal>=0&&(!final||a.shortestFinal<evoRivalry.awards.at(final).shortestFinal))final=a.id;
    }
    const int ids[]={comeback,struggle,final};
    const char* titles[]={"BIGGEST COMEBACK","WEAPON STRUGGLE","BRIEFEST FINALIST"};
    for(int i=0;i<3;i++){
        const float x=l.x+(20+i*280)*u,y=l.teamY-2*u,w=270*u;
        hud.rect(x,y,w,53*u,{.085f,.065f,.11f,1});hud.rect(x,y,w,2*u,{.92f,.35f,.55f,.8f});
        hud.text(fontSmall,x+8*u,y+7*u,.29f*u,{.96f,.6f,.7f,1},titles[i]);
        std::string value="NO QUALIFYING MOMENT";
        if(ids[i]){const auto& a=evoRivalry.awards.at(ids[i]);value=cleanName(pvpm,ids[i])+" / ";
            if(i==0)value+=std::to_string(a.comeback)+" STAGES";
            else if(i==1)value+=std::to_string(a.struggle)+" DEATHS";
            else{char n[30];snprintf(n,sizeof(n),"%.2f SECONDS",a.shortestFinal);value+=n;}}
        hud.text(fontSmall,x+8*u,y+28*u,hudFit(.33f*u,fontSmall.measure(value,.33f*u),w-16*u),{.92f,.94f,1,1},value);
    }
}
