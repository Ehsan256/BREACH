#pragma once
// Presentation-only Blackwater effects. Fixed storage and independent budgets;
// these helpers never change health, projectiles, mission rules or networking.
#include "math.h"
#include <array>
#include <algorithm>
#include <cmath>

struct ExEffectPulse {
    int id=0,kind=0;
    Vec3 pos;
    float radius=1,intensity=1,age=0,duration=0;
    bool active() const {return duration>0&&age<duration;}
};
struct ExEffectTrail {
    int id=0;
    Vec3 previous;
    float age=0,emit=0;
};
struct ExCombatEffects {
    static const int PULSE_CAP=32,TRAIL_CAP=32,HISTORY_CAP=64;
    std::array<ExEffectPulse,PULSE_CAP> pulses{};
    std::array<ExEffectTrail,TRAIL_CAP> trails{};
    std::array<int,HISTORY_CAP> seen{};
    int newest=0;
    float soundTokens=4,particleTokens=96,voiceCooldown=0;
    void reset() {*this=ExCombatEffects();}
    void advance(float dt) {
        if(!std::isfinite(dt)||dt<=0)return;
        // Full elapsed time expires stale visuals after a hitch; replenishment is
        // capped by the bucket size, so a long frame cannot cause a catch-up burst.
        soundTokens=std::min(4.f,soundTokens+dt*7.f);
        particleTokens=std::min(96.f,particleTokens+dt*125.f);
        voiceCooldown=std::max(0.f,voiceCooldown-dt);
        for(auto& p:pulses)if(p.active())p.age+=dt;
        for(auto& t:trails)if(t.id){t.age+=dt;if(t.age>.30f)t=ExEffectTrail();}
    }
    bool claim(int id) {
        if(id<=0||id<=newest-HISTORY_CAP||seen[id%HISTORY_CAP]==id)return false;
        newest=std::max(newest,id);seen[id%HISTORY_CAP]=id;return true;
    }
    ExEffectPulse& pulse(int id,int kind,Vec3 pos,float radius,float intensity,float duration) {
        auto* slot=&pulses[0];
        for(auto& p:pulses){if(!p.active()){slot=&p;break;}if(p.age/p.duration>slot->age/slot->duration)slot=&p;}
        *slot=ExEffectPulse{id,kind,pos,radius,intensity,0,duration};return *slot;
    }
    ExEffectTrail& trail(int id,Vec3 pos) {
        auto* slot=&trails[0];
        for(auto& t:trails)if(t.id==id){t.age=0;return t;}
        for(auto& t:trails){if(!t.id){slot=&t;break;}if(t.age>slot->age)slot=&t;}
        *slot=ExEffectTrail{id,pos,0,0};return *slot;
    }
    int particles(int wanted,int existing,int cap) {
        int n=std::max(0,std::min({wanted,cap-existing,(int)particleTokens}));
        particleTokens-=n;return n;
    }
    bool sound(bool vocal=false) {
        // Reserve the final token for an impact rather than another wind-up.
        if(soundTokens<1||(vocal&&(voiceCooldown>0||soundTokens<2)))return false;
        soundTokens-=1;if(vocal)voiceCooldown=.22f;return true;
    }
};

class Game;
int runExtractionEffectsTests(Game& game);
