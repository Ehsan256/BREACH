#pragma once
// Presentation state only. Confirmation/credit and respawn grants stay with the
// authoritative PvP match; none of these helpers can award score or revive.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <deque>

struct PvpMedalFeedback {
    struct Card {int kind=0,points=0;};
    std::deque<Card> cards;
    float age=0;
    void add(int kind,int points) {if(cards.size()<8)cards.push_back({kind,points});}
    void update(float dt) {
        if(!std::isfinite(dt)||dt<=0||cards.empty())return;
        age+=dt;if(age>=1.8f){cards.pop_front();age=0;}
    }
};

inline float pvpFeedbackUnit(float x) { return std::max(0.f,std::min(1.f,x)); }
inline float pvpFeedbackEase(float x) { x=pvpFeedbackUnit(x);return x*x*(3.f-2.f*x); }

struct PvpKillVisual {
    float alpha=0,scale=1,slide=0,burst=0;
};
struct PvpKillFeedback {
    static constexpr int HISTORY=128;
    std::array<int,HISTORY> seen{};
    int newest=0,combo=0;
    float age=0,duration=0,sinceKill=99;
    bool head=false;
    std::string victim;
    void reset() {*this=PvpKillFeedback();}
    void breakCombo() {combo=0;sinceKill=99;}
    bool active() const {return duration>0&&age<duration;}
    bool confirm(int id,const std::string& name,bool headshot,bool credited) {
        if(!credited||id<=0||id<=newest-HISTORY||seen[id%HISTORY]==id)return false;
        seen[id%HISTORY]=id;newest=std::max(newest,id);
        combo=sinceKill<=3.25f?std::min(16,combo+1):1;
        sinceKill=age=0;head=headshot;duration=combo>1?2.05f:head?1.90f:1.65f;
        victim.clear();
        // Network display names cannot inject new lines or grow the HUD state.
        for(unsigned char c:name)if(c>=32&&c<127){victim.push_back((char)c);if(victim.size()==24)break;}
        if(victim.empty())victim="OPPONENT";
        return true;
    }
    void update(float dt) {
        if(!std::isfinite(dt)||dt<=0)return;
        sinceKill=std::min(99.f,sinceKill+dt);
        age=std::min(duration,age+dt);
    }
    PvpKillVisual visual() const {
        PvpKillVisual v;if(!active())return v;
        v.alpha=pvpFeedbackEase(age/.085f)*pvpFeedbackEase((duration-age)/.38f);
        float enter=1-pvpFeedbackEase(age/.24f);
        v.scale=1+.18f*enter;v.slide=18*enter;
        v.burst=1-pvpFeedbackEase(age/.34f);
        return v;
    }
};

enum PvpRespawnStatus {PVP_RESPAWN_HIDDEN,PVP_RESPAWN_COUNTDOWN,PVP_RESPAWN_DEPLOYING,PVP_RESPAWN_ROUND,PVP_RESPAWN_WAIT};
struct PvpRespawnVisual {int status=PVP_RESPAWN_HIDDEN,seconds=0;float remaining=0,progress=0;};
inline PvpRespawnVisual pvpRespawnVisual(bool active,bool over,bool dead,bool roundMode,float remaining,float duration) {
    PvpRespawnVisual v;if(!active||over||!dead)return v;
    if(roundMode){v.status=PVP_RESPAWN_ROUND;return v;}
    if(!std::isfinite(remaining)||remaining<0){v.status=PVP_RESPAWN_WAIT;return v;}
    v.remaining=std::min(99.f,remaining);v.seconds=(int)std::ceil(v.remaining);
    v.progress=std::isfinite(duration)&&duration>0?1-pvpFeedbackUnit(v.remaining/duration):0;
    v.status=v.remaining>0?PVP_RESPAWN_COUNTDOWN:PVP_RESPAWN_DEPLOYING;
    return v;
}

int runPvpFeedbackTests();
