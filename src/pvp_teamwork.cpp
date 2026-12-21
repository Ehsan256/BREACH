#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <cstring>

int pvpMedalPoints(int kind) { static const int points[]={50,25,50,75};return kind>=0&&kind<PVP_MEDAL_COUNT?points[kind]:0; }
const char* pvpMedalName(int kind) { static const char* names[]={"ASSIST","RECON ASSIST","REVENGE","SAVIOR"};return kind>=0&&kind<PVP_MEDAL_COUNT?names[kind]:""; }

void pvpRecordContribution(PvpMatch& m,int attacker,int victim,float damage) {
    if(!m.active||m.over||attacker==victim||!std::isfinite(damage)||damage<=0)return;
    auto* a=m.find(attacker);auto* v=m.find(victim);
    if(!a||!v||m.sameSide(*a,*v))return;
    auto& entries=v->teamwork.incoming;
    entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& c){return m.t-c.time>8.f;}),entries.end());
    for(auto& c:entries)if(c.attacker==attacker){c.damage=std::min(350.f,c.damage+damage);c.time=m.t;return;}
    if(entries.size()<PVP_MAX_PLAYERS)entries.push_back({attacker,std::min(350.f,damage),m.t});
}

std::vector<PvpMedal> pvpAwardTeamwork(PvpMatch& m,int killer,int victim) {
    std::vector<PvpMedal> awards;
    auto* k=m.find(killer);auto* v=m.find(victim);
    // Evolution racers earn assist/revenge recognition like FFA; the bonus
    // never feeds stage progression, which stays assigned-weapon kills only.
    if(!k||!v||m.sameSide(*k,*v))return awards;
    auto award=[&](PvpPlayer& p,int kind){
        auto& s=p.teamwork;
        if(kind==PVP_ASSIST)++s.assists;
        if(kind==PVP_RECON_ASSIST)++s.recon;
        if(kind==PVP_REVENGE)++s.revenge;
        if(kind==PVP_SAVIOR)++s.savior;
        s.bonus+=pvpMedalPoints(kind);awards.push_back({p.id,victim,kind});
    };
    for(auto& p:m.pl) {
        if(!p.present||p.id==killer||p.id==victim||(m.teamMode()&&!m.sameSide(p,*k)))continue;
        for(const auto& c:v->teamwork.incoming)
            if(c.attacker==p.id&&c.damage>=20&&m.t-c.time<=8.f&&m.t>=c.time){award(p,PVP_ASSIST);break;}
        // Recon assists are team-only, tied to an active scan and the scanned
        // victim's life. No award for a previous life or a scan after expiry.
        if(m.teamMode()&&p.alive&&p.droneLife==p.life&&m.t>=p.droneStarted&&m.t<p.droneUntil)
            for(const auto& target:p.droneTargets)if(target.id==victim&&target.life==v->life){award(p,PVP_RECON_ASSIST);break;}
    }
    if(k->teamwork.lastKiller==victim){award(*k,PVP_REVENGE);k->teamwork.lastKiller=0;}
    if(m.teamMode())for(const auto& teammate:m.pl) {
        if(!teammate.present||!teammate.alive||teammate.id==killer||teammate.health>40||!m.sameSide(teammate,*k))continue;
        bool threatened=false;
        for(const auto& c:teammate.teamwork.incoming)if(c.attacker==victim&&m.t-c.time<=3.f&&m.t>=c.time)threatened=true;
        if(threatened){award(*k,PVP_SAVIOR);break;}
    }
    return awards;
}

void Game::pvpTeamworkMedals(const std::vector<PvpMedal>& medals) {
    for(const auto& medal:medals) {
        const int event=++pvpMedalSeq;
        if(medal.player==pvpLocalId()) {
            if(hfx.pvpMedals.cards.empty())audio.play(SND_UI,.22f,0,1.25f);
            hfx.pvpMedals.add(medal.kind,pvpMedalPoints(medal.kind));
        }
        if(net.isHost())net.sendPvp("PTM "+std::to_string(pvpm.epoch)+" "+std::to_string(event)+" "+std::to_string(medal.player)+" "+std::to_string(medal.kind),true);
    }
    pvpTeamworkSync=0;
}

void Game::pvpTeamworkRead(const char* line) {
    if(!pvpOn()||net.isHost()||!line)return;
    std::istringstream in(line);std::string tag,extra;int epoch,seq,id;
    if(!(in>>tag>>epoch>>seq>>id)||epoch!=pvpm.epoch||seq<=0||seq>10000000)return;
    if(tag=="PTM") {
        int kind;if(!(in>>kind)||in>>extra||kind<0||kind>=PVP_MEDAL_COUNT||seq<=pvpSeenMedal)return;
        pvpSeenMedal=seq;
        if(id==pvpLocalId()&&pvpm.mode!=PVP_EVOLUTION) {
            if(hfx.pvpMedals.cards.empty())audio.play(SND_UI,.22f,0,1.25f);
            hfx.pvpMedals.add(kind,pvpMedalPoints(kind));
        }
    } else if(tag=="PT") {
        PvpTeamwork s;int damage,objective,headshots,shots,hits;
        if(!(in>>s.assists>>s.recon>>s.revenge>>s.savior>>s.bonus>>damage>>objective>>headshots>>shots>>hits)||in>>extra)return;
        for(int n:{s.assists,s.recon,s.revenge,s.savior,s.bonus,damage,objective,headshots,shots,hits})if(n<0||n>100000000)return;
        if(s.bonus!=50LL*s.assists+25LL*s.recon+50LL*s.revenge+75LL*s.savior)return;
        auto* p=pvpm.find(id);if(!p||seq<=p->teamwork.sequence)return;
        s.sequence=seq;p->teamwork=s;p->damage=(float)damage;p->objective=objective;p->headshots=headshots;p->shots=shots;p->hits=hits;
    }
}

void Game::pvpTeamworkUpdate(float dt) {
    hfx.pvpMedals.update(dt);
    if(!net.isHost())return;
    pvpTeamworkSync-=dt;
    if(pvpTeamworkSync>0&&!(pvpm.over&&!pvpLastEnd))return;
    pvpTeamworkSync=1.f;int sequence=++pvpTeamworkSeq;
    for(const auto& p:pvpm.pl)if(p.present) {
        const auto& s=p.teamwork;std::ostringstream out;
        out<<"PT "<<pvpm.epoch<<' '<<sequence<<' '<<p.id<<' '<<s.assists<<' '<<s.recon<<' '<<s.revenge<<' '<<s.savior<<' '<<s.bonus
           <<' '<<(int)std::lround(p.damage)<<' '<<p.objective<<' '<<p.headshots<<' '<<p.shots<<' '<<p.hits;
        net.sendPvp(out.str(),pvpm.over&&!pvpLastEnd);
    }
}

