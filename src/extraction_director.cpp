#include "game.h"
#include <algorithm>
#include <cmath>

namespace {
float nextRoll(unsigned& seed){seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;}
int living(const std::vector<ExtractParticipant>& team){int n=0;for(const auto& p:team)n+=p.alive;return std::max(1,n);}
}
int extractionActiveCap(int stage,int participants) {
    // The 390m campaign has 45–60m sectors. Small groups arrive while the team
    // travels between buildings; bosses retain room for dodging their attacks.
    const int solo[]={0,9,11,10,11,12,12,15,14};
    return std::min(28,solo[clampInt(stage,0,8)]+std::max(0,participants-1)*3);
}
bool Game::extractionSpawnSafe(int kind,const Vec3& candidate,const std::vector<ExtractParticipant>& team) {
    if(kind<0||kind>=XC_COUNT||enemies.size()>=72)return false;
    Vec3 at=candidate;
    if(nav.ready()&&(!nav.nearestFree(candidate,at,6)||length(at-candidate)>3.5f))return false;
    if(at.z<ex.gate()+2||at.z>34||std::fabs(at.x)>41)return false;
    float scale=EX_CREATURES[kind].scale;
    if(circleBlocked(at.x,at.z,at.y,.45f*scale,1.8f*scale,STEP_HEIGHT))return false;
    const ExtractParticipant* target=nullptr;float nearest=1e9f;
    for(const auto& p:team)if(p.alive) {
        float d=length(p.pos-at);
        if(d<12)return false;
        // Do not materialize a pack in the operator's immediate visible lane.
        if(d<25&&lineOfSight(p.pos+Vec3(0,1.65f,0),at+Vec3(0,1,0)))return false;
        if(d<nearest){nearest=d;target=&p;}
    }
    if(!target||nearest>55)return false;
    for(const auto& e:enemies)if(e.alive&&length(e.pos-at)<2.2f)return false;
    if(nav.ready()) {
        std::vector<Vec3> path;
        if(!nav.findPath(at,target->pos,path)||nav.lastPathPartial()||nav.pathLength(at,path)>85)return false;
    }
    size_t before=enemies.size();extractionSpawn(kind,at);
    if(enemies.size()==before)return false;
    // Some early contacts hold an ambush while the rest roam toward sounds.
    Enemy& e=enemies.back();e.alerted=kind!=XC_LURKER;
    e.atkCd=2.2f;e.hearT=kind==XC_LURKER?0.f:4.f;
    exDirector.spawned++;return true;
}
void Game::extractionDirectorUpdate(float dt,const std::vector<ExtractParticipant>& team) {
    if(ex.result||ex.stage==0||team.empty())return;
    // Explicit isolated-combat fixtures can suspend the director. Normal play
    // only ever schedules seconds, never this diagnostic sentinel interval.
    if(exSpawnT>90){exSpawnT-=dt;return;}
    const int players=living(team),stage=clampInt(ex.stage,1,8);
    if(exDirector.stage!=stage) {
        exDirector.stage=stage;exDirector.waves=0;exDirector.quiet=0;exDirector.idle=0;
        exDirector.pressure=0;exDirector.seed=unsigned(ex.epoch)^unsigned(stage*0x9e3779b9u);
        exBudget=extractionEncounterCount(stage,players);exSpawnT=1.0f;
    }
    int active=0,nearby=0;float nearestObjective=1e9f;bool threatened=false;
    for(const auto& p:team)if(p.alive) {
        nearestObjective=std::min(nearestObjective,length(p.pos-ex.objective()));
        for(const auto& e:enemies)if(e.alive&&e.creature>=0&&length(e.pos-p.pos)<22){threatened=true;break;}
    }
    for(const auto& e:enemies)if(e.alive&&e.creature>=0){active++;for(const auto& p:team)if(p.alive&&length(e.pos-p.pos)<38){nearby++;break;}}
    exDirector.idle=threatened?0:exDirector.idle+dt;
    // Once-only side-room visits create a small reinforcement reserve. Opening
    // and revisiting the same room cannot continually create enemies or loot.
    for(int i=0;i<10;i++)if(!(exDirector.visited&(1u<<i))&&EX_CACHES[i].pos.z>=ex.gate()+2) {
        bool visit=false;for(const auto& p:team)visit|=p.alive&&length(p.pos-EX_CACHES[i].pos)<11;
        if(visit){exDirector.visited|=1u<<i;exBudget=std::min(64,exBudget+2+std::min(players-1,2));exSpawnT=std::min(exSpawnT,2.5f);}
    }
    exDirector.lootSeen=ex.lootMask;
    exDirector.quiet=std::max(0.f,exDirector.quiet-dt);
    exSpawnT-=dt;
    if(exSpawnT>0||exDirector.quiet>0)return;
    int cap=extractionActiveCap(stage,players);
    if(active>=cap||nearby>=cap){exSpawnT=2;return;}
    bool allDry=true;
    for(const auto& p:team)if(p.alive){auto a=exAmmo.accounts.find(p.id);if(a==exAmmo.accounts.end()||exAmmoCombatPower(a->second)>120)allDry=false;}
    if(allDry&&nearby>=2){exSpawnT=4;return;} // leave room to reach the finite emergency crate
    bool finale=stage>=7,objective=nearestObjective<22;
    if(exBudget<=0&&!finale){exSpawnT=4;return;}
    // A finite finale allocation prevents infinite stationary farming. Its
    // budget covers the fixed rescue countdown plus the boarding window.
    if(exBudget<=0){exSpawnT=4;return;}
    std::vector<const ExtractParticipant*> alive;
    for(const auto& p:team)if(p.alive)alive.push_back(&p);
    if(alive.empty())return;
    const Vec3 anchor=alive[exDirector.waves%alive.size()]->pos;
    int pack=std::min(cap-active,2+(players>1?1:0)+(finale||objective?1:0));
    pack=std::min(pack,exBudget);
    int spawned=0;
    // Door approaches, the outer service route and both flanks are sampled
    // around the actual team, rather than only around the far sector terminal.
    for(int attempt=0;attempt<18&&spawned<pack;attempt++) {
        float side=(attempt+exDirector.waves)%2?1.f:-1.f;
        float reach=16+nextRoll(exDirector.seed)*16;
        Vec3 at=anchor+Vec3(side*reach,0,(nextRoll(exDirector.seed)*2-1)*24);
        if(attempt%3==0)at=anchor+Vec3(side*(8+nextRoll(exDirector.seed)*12),0,-28-nextRoll(exDirector.seed)*9);
        if(finale&&attempt%3==1)at={side*26.f,0,-315+nextRoll(exDirector.seed)*25};
        at.x=clampf(at.x,-39,39);at.z=clampf(at.z,ex.gate()+3,33);
        float r=nextRoll(exDirector.seed);int kind=XC_STALKER;
        if(stage==1)kind=r<.20f?XC_LURKER:r>.88f?XC_HUNTER:XC_STALKER;
        else kind=r<.20f?XC_LURKER:r<.40f?XC_HUNTER:r<.58f?XC_SPITTER:r<.68f?XC_SIREN:r>.89f?XC_BRUTE:XC_STALKER;
        if(ex.bossStarted&&!ex.bossDefeated&&kind==XC_BRUTE)kind=XC_HUNTER;
        int callers=0;for(const auto& e:enemies)callers+=e.alive&&e.creature==XC_SIREN;
        if(kind==XC_SIREN&&callers>=1+players/3)kind=XC_STALKER;
        int ambushers=0;for(const auto& e:enemies)ambushers+=e.alive&&e.creature==XC_LURKER;
        if(kind==XC_LURKER&&ambushers>=2+players/3)kind=XC_STALKER;
        if(extractionSpawnSafe(kind,at,team)){spawned++;exBudget--;}
        else exDirector.rejected++;
    }
    if(!spawned){exSpawnT=2.0f;return;}
    exDirector.waves++;exDirector.pressure+=spawned;
    exSpawnT=(finale?5.5f:objective?6.5f:9.f)+nextRoll(exDirector.seed)*3;
    // Every third pack grants a short tension/looting window. Heavy ongoing
    // combat also slows reinforcement, while a cleared exploration lane recovers.
    if(exDirector.waves%3==0&&!finale){exDirector.quiet=10+nextRoll(exDirector.seed)*5;exDirector.quietWindows++;}
    if(nearby>cap/2)exSpawnT+=4;
    logLine("[exdirector] stage=%d pack=%d active=%d budget=%d next=%.1f quiet=%.1f",stage,spawned,active+spawned,exBudget,exSpawnT,exDirector.quiet);
}
