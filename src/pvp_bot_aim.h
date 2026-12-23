#pragma once
// How PvP bots see, hear, react, turn and aim (pvp_bots.cpp, evolution_decoy.cpp).
// Everything a bot does better or worse with difficulty is one row of botSkillDef().
#include "math.h"

struct BotSkillDef {
    float reaction;             // seconds from first sight to acting on it (each sighting varies by 20%)
    float viewHalf;             // half of the view cone, degrees
    float footsteps, hearing;   // metres: an upright enemy close by / an unsuppressed gunshot
    float memory;               // seconds the last seen position is remembered
    float turn, turnSpring;     // top turn rate in degrees/s, and how hard the aim homes in on its mark
    float aimStart, aimFloor;   // aim error in radians on a new target / once fully settled
    float settle;               // seconds for the extra error to shrink to 37%
    float trackPenalty;         // extra error per m/s of target speed
    float maxHit, meleeHit;     // ceiling of the hit chance per shot / chance a swing in reach connects
    int burstMin, burstMax;     // automatic fire: rounds per burst
    float pauseMin, pauseMax;   // seconds between bursts
    float lead;                 // share of the target's movement a thrown spit accounts for
};
// Indexed by matchset::Skill: EASY, NORMAL, HARD, EXPERT.
inline const BotSkillDef& botSkillDef(int skill) {
    static const BotSkillDef table[]={
        //react view steps hear mem  turn spring start floor settle track maxHit melee burst  pause       lead
        {.75f,50,2.5f,20,2.5f, 160, 6.5f, .16f,.040f,1.30f, .12f, .42f,.55f, 2,4,  .55f,1.10f, 0.f},
        {.48f,58,3.5f,27,3.5f, 230, 8.5f, .12f,.024f, .85f, .10f, .58f,.72f, 3,6,  .35f, .75f, .35f},
        {.33f,66,4.5f,34,4.5f, 310,11.0f, .09f,.016f, .60f, .08f, .70f,.84f, 3,8,  .22f, .50f, .65f},
        {.23f,74,5.5f,40,6.0f, 400,13.0f, .07f,.012f, .45f, .06f, .78f,.92f, 4,10, .15f, .35f, .85f}
    };
    return table[clampInt(skill,0,3)];
}

// Host-only state of one bot life. Never replicated.
struct BotMind {
    int target=0,candidate=0,lost=0;   // enemy being fought / just spotted / out of sight; participant ids, 0 = none
    float notice=0;                    // reaction time left on the candidate
    float decoyNotice=0;               // seconds an Evolution decoy has been in view
    float settle=0;                    // seconds spent aiming at the target
    float memory=0; Vec3 seen;         // last known enemy position and how long it still matters
    float noiseT=-1; Vec3 noise;       // a sound (or a hit) that has not been acted on yet
    int impact=0;                      // last damage event felt
    float turnVel=0;                   // rad/s
    float scanT=0,scanYaw=0;           // idle look-around
    int burst=0,kick=0;                // rounds left in / fired during this burst
    int tracked=0; Vec3 trackedPos,trackedVel;   // measured target movement
    float spitT=0;
    unsigned rolls=0;                  // private dice, so bots neither share nor disturb other random streams
};

inline float botWrap(float angle){return std::atan2(std::sin(angle),std::cos(angle));}
inline float botYawTo(const Vec3& from,const Vec3& to){return std::atan2(from.x-to.x,from.z-to.z);}
inline float botPitchTo(const Vec3& from,const Vec3& to){const Vec3 d=to-from;return std::atan2(d.y,std::max(.1f,std::sqrt(d.x*d.x+d.z*d.z)));}
inline float botRoll(BotMind& m,int id){return hashf(++m.rolls*7919u+(unsigned)id*104729u);}
inline float botRange(BotMind& m,int id,float low,float high){return low+(high-low)*botRoll(m,id);}
// Bell curve cut at two deviations: a human miss, never a wild one.
inline float botGauss(BotMind& m,int id){
    const float a=std::max(1e-4f,botRoll(m,id)),b=botRoll(m,id);
    return clampf(std::sqrt(-2*std::log(a))*std::cos(2*PI*b),-2,2);
}
// Turns like a hand on a mouse: limited acceleration and top speed, a few degrees of overshoot, then a correction.
inline float botTurn(float& yaw,float& velocity,float desired,const BotSkillDef& s,float dt){
    const int steps=clampInt((int)std::ceil(dt*60-.001f),0,30);
    const float top=deg2rad(s.turn);
    for(int i=0;i<steps;i++){
        const float h=dt/steps,off=botWrap(desired-yaw);
        const float pull=s.turnSpring*s.turnSpring*off-1.2f*s.turnSpring*velocity;
        velocity=clampf(velocity+clampf(pull,-top/.12f,top/.12f)*h,-top,top);
        yaw+=velocity*h;
    }
    return botWrap(desired-yaw);
}
// How far off the mark the aim may be before a bot stops shooting: generous up close, tight at range.
inline float botAimTolerance(float distance){return clampf(std::atan2(.7f,distance)+.05f,.06f,.45f);}
// Counts down the reaction delay for an enemy in view. True once the bot has registered it as its target.
inline bool botNotice(BotMind& m,int enemy,int id,const BotSkillDef& s,float dt){
    if(enemy==m.target)return true;
    const bool known=enemy==m.lost&&m.memory>0;
    if(enemy!=m.candidate){
        m.candidate=enemy;
        m.notice=s.reaction*(known?.4f:m.memory>0?.75f:1.f)*botRange(m,id,.8f,1.2f);   // expected faces and warned bots are quicker
    }
    m.notice-=dt;if(m.notice>0)return false;
    m.settle=known?m.settle*.5f:0;m.target=m.lost=enemy;m.candidate=0;return true;
}
inline void botLoseSight(BotMind& m){if(m.target){m.lost=m.target;m.target=0;}}
// Standard deviation of the aim in radians.
inline float botAimError(const BotSkillDef& s,const BotMind& m,float targetSpeed,float ownSpeed,float distance){
    return (s.aimFloor+(s.aimStart-s.aimFloor)*std::exp(-m.settle/s.settle))*
        (1+s.trackPenalty*targetSpeed)*(1+.05f*ownSpeed)*(1+.04f*m.kick)*(1+distance/200);
}
// Chance that a shot with that error lands on a body `radius` metres wide of its centre.
inline float botHitChance(const BotSkillDef& s,float error,float distance,float radius=.38f){
    const float spread=radius/std::max(1e-4f,error*distance);
    return std::min(s.maxHit,1-std::exp(-.5f*spread*spread));
}
// Tests that check what a shot does, not how it is lined up, start from a bot that has already found its mark.
template<class Body> void botAimReady(Body& e,const Vec3& at,int enemy=0){
    e.yaw=botYawTo(e.pos,at);e.operatorPitch=botPitchTo(e.pos,at);e.mind.turnVel=0;e.mind.settle=30;
    if(enemy)e.mind.target=e.mind.lost=enemy;
}
