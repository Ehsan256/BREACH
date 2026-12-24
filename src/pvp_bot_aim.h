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
    float maxHit, meleeHit;     // ceiling of the hit chance of a scripted shot (Christmas) / chance a swing in reach connects
    int burstMin, burstMax;     // automatic fire: rounds per burst
    float pauseMin, pauseMax;   // seconds between bursts
    float lead;                 // share of the target's movement a thrown spit or a rocket accounts for
    float lag;                  // seconds the eye needs to follow a target that changes its movement
    float strafe;               // share of a gunfight spent sidestepping rather than standing
};
const BotSkillDef& botSkillDef(int skill);   // matchset::Skill: EASY, NORMAL, HARD, EXPERT; the table is in pvp_bots.cpp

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
    Vec3 aimAt;                        // where the eye believes the target is: a moment behind a sidestep
    float errX=0,errY=0,height=.5f;    // drifting hand (in deviations of botAimError) and this burst's height on the body
    float flinch=0,dazzle=0;           // seconds left of the aim being thrown off by a hit / by a flash
    float strafeT=0,strafeDir=0;       // sidestep under way: seconds left, -1 left, 0 standing, 1 right
    float coverT=0,coverWait=0; Vec3 cover;   // retreat to cover: seconds left, seconds until the next one, where
    float pushT=0;                     // hesitation before following an enemy that left the view
    float airWait=0,airStall=0; bool air=false;   // infected bots: off the ground on a hook or a leap, seconds until the next leap
    float strikeAt=0;                  // match time an infected claw already swinging lands, 0 = none
    int stowed=-1;                     // the gun that ran dry; it returns with the next life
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
inline float botAimTolerance(float distance){return clampf(std::atan2(.8f,distance)+.11f,.11f,.45f);}
// Counts down the reaction delay for an enemy in view. True once the bot has registered it as its target.
inline bool botNotice(BotMind& m,int enemy,int id,const BotSkillDef& s,float dt,float slow=1){
    if(enemy==m.target)return true;
    const bool known=enemy==m.lost&&m.memory>0;
    if(enemy!=m.candidate){
        m.candidate=enemy;
        m.notice=s.reaction*slow*(known?.4f:m.memory>0?.75f:1.f)*botRange(m,id,.8f,1.2f);   // expected faces and warned bots are quicker
    }
    m.notice-=dt;if(m.notice>0)return false;
    m.settle=known?m.settle*.5f:0;m.target=m.lost=enemy;m.candidate=0;return true;
}
inline void botLoseSight(BotMind& m){if(m.target){m.lost=m.target;m.target=0;}}
// Standard deviation of the aim in radians.
inline float botAimError(const BotSkillDef& s,const BotMind& m,float targetSpeed,float ownSpeed,float distance){
    return (s.aimFloor+(s.aimStart-s.aimFloor)*std::exp(-m.settle/s.settle))*
        (1+s.trackPenalty*targetSpeed)*(1+.05f*ownSpeed)*(1+.09f*m.kick)*(1+distance/200)*
        (m.flinch>0?1.6f:1.f)*(1+1.5f*std::min(1.f,m.dazzle));
}
// The hand never sits still: a slow drift that keeps its strength whatever the frame rate.
inline void botDrift(BotMind& m,int id,float dt){
    const float keep=std::exp(-dt/.32f),fresh=std::sqrt(1-keep*keep);
    m.errX=m.errX*keep+botGauss(m,id)*fresh;m.errY=m.errY*keep+botGauss(m,id)*fresh;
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
