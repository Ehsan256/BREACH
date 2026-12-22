#include "game.h"
#include "phase5.h"
#include "phase4.h"
#include "models.h"
#include "wooden_palace.h"
#include <algorithm>
#include <cmath>

namespace {
float flat(const Vec3& a,const Vec3& b){Vec3 d=a-b;return std::sqrt(d.x*d.x+d.z*d.z);}
Vec3 castleRoute(const Vec3& from,const Vec3& destination,int id) {
    int home=-1,target=-1;
    for(int team=0;team<2;team++) {
        if(WoodenPalace::insideCastle(from,team))home=team;
        if(WoodenPalace::insideCastle(destination,team))target=team;
    }
    const int route=id%2;const float z=route?WoodenPalace::stairZ:-WoodenPalace::stairZ;
    // Constrain each A* search to an architectural leg. A single flag-to-flag
    // search can exceed the navigation expansion budget on this huge four-level
    // map. Every intermediate goal is on real walkable geometry, never a warp.
    if(home>=0 && from.y>1.4f && (home!=target || from.y>destination.y+1.4f)) {
        int below=clampInt((int)std::ceil((from.y-.15f)/WoodenPalace::floorHeight)-1,0,2);
        return {WoodenPalace::side(home)*(WoodenPalace::stairFootX+1.8f),below*WoodenPalace::floorHeight,z};
    }
    if(target>=0 && from.y<1.4f && from.x*WoodenPalace::side(target)<46.f &&
       (home!=target || destination.y>from.y+.8f)) {
        // Use the covered courtyard lane assigned to this bot. Each successive
        // X coordinate advances toward the destination; stopping just short of
        // a waypoint cannot make the next update select the previous doorway.
        // Keep routing until well beyond the facade's insideCastle boundary,
        // so capsule motion across that boundary never alternates yard/stairs.
        const float toward=WoodenPalace::side(target),laneSide=z>0?1.f:-1.f;
        const float progress=from.x*toward;
        const float xs[]={-47.f,-38.f,-24.f,-20.f,0.f,20.f,24.f,38.f,47.f};
        for(int step=0;step<9;step++) {
            const float x=xs[toward>0?step:8-step];
            if(x*toward<=progress+1.05f)continue;
            const float offset=(std::fabs(x)==24.f||std::fabs(x)==20.f)?(x<0?laneSide:-laneSide)*1.8f:0.f;
            return {x,0,z+offset};
        }
        return {toward*47.f,0,z};
    }
    if(target>=0 && home!=target)return {WoodenPalace::side(target)*47.f,0,z};
    if(target>=0 && from.y<destination.y-.8f) {
        int above=clampInt((int)std::floor((from.y+.15f)/WoodenPalace::floorHeight)+1,1,3);
        return {WoodenPalace::side(target)*(WoodenPalace::stairEndX-.6f),above*WoodenPalace::floorHeight,z};
    }
    return destination;
}
}
int Game::pvpBotSkill(int id) const {
    for(const auto& b:botRoster)if(b.id==id)return matchset::clampSkill(b.skill);
    return clampInt(difficulty,0,matchset::SKILL_COUNT-1);
}
// Creates the Enemy body + weapon state for a bot whose PvpPlayer already exists. Used by the match start and by the in-game
// match settings (add bot / change team), so every PvP mode shares one code path.
void Game::spawnPvpBot(const matchset::BotSlot& slot) {
    if(christmasOn()){christmas.admit(slot.id,0,true);return;}
    static const int weapons[]={W_M4,W_MP7,W_AK,W_SPAS,W_M24,W_DEAGLE};
    const int id=slot.id,i=id-matchset::BOT_ID_BASE;
    auto* bot=pvpm.find(id);if(!bot)return;
    auto rs=pvpm.spawnNow(id,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
    if(rs.spawn.index<0){bot->present=false;return;}
    const float reactionScale[matchset::SKILL_COUNT]={1.6f,1.f,.75f,.5f};
    Enemy e;e.pvpBotId=id;e.pvpBotLife=bot->life;e.pos=rs.spawn.spawn.pos;e.yaw=rs.spawn.spawn.yaw;
    e.operatorId=i%SKIN_COUNT;e.operatorWeapon=rocketArenaOn()?RIOT_WEAPON:pvpEvolutionOn()?pvpm.evolutionWeapon(0):skyfallOn()?W_FLINTKNOCK:evolveOn()?-1:weapons[i%(int)(sizeof(weapons)/sizeof(weapons[0]))];e.type=ET_RIFLEMAN;e.passive=true;e.targetId=-2;
    // Mutators: bots carry the same restricted/random kit as humans.
    if(mutatorOn(mutators::FLINT_KNOCK_ONLY))e.operatorWeapon=W_FLINTKNOCK;
    else if(mutatorOn(mutators::PISTOLS_ONLY))e.operatorWeapon=W_DEAGLE;
    else if(mutatorOn(mutators::RANDOM_LOADOUTS)){static const int pool[]={W_M4,W_MP7,W_AK,W_SPAS,W_M24,W_DEAGLE};e.operatorWeapon=pool[(i+bot->life)%6];}
    if(worldWarOn()){e.worldWarFaction=bot->team;e.operatorId=2;e.operatorWeapon=worldWarWeapon(e.worldWarFaction,i%WW2_SLOTS);}
    if(evolveOn()){e.zombie=true;e.creature=infectionClassDef(bot->infection.kind).creature;e.maxHealth=e.health=newmodes::evolveHealth(bot->evolutionStage);}
    if(skyfallOn())e.maxHealth=e.health=newmodes::SKY_HEALTH;
    e.seed=(i+1)*.37f;e.speed=3.4f;e.maxHealth=e.health=100;e.netId=99010+i+bot->life*100;e.reaction=.4f*reactionScale[matchset::clampSkill(slot.skill)];
    enemies.push_back(e);auto& w=pvpBotWeapons[id];w=WeaponState();w.mag=rocketArenaOn()?1:e.operatorWeapon>=0?WEAPONS[e.operatorWeapon].magSize:0;w.reserve=1000;
}
void Game::startPvpBots() {
    if (deathRaceOn() && !derbyOn() && !matchApplied.huntRaceBots) return;   // Phase 4: race bots fill seats
    if((huntOn()&&!propPanicOn()&&!matchApplied.huntRaceBots)||!pvpOn()||(net.active()&&!net.isHost())||!pvpm.rules)return;
    const auto* local=pvpm.find(pvpLocalId());
    const int localTeam=local?local->team:0;
    // A roster edited in the match settings survives restarts / map / mode changes; otherwise it is rebuilt from the menu's bot count.
    if(!botRosterCustom) {
        botRoster.clear();
        const int count=clampInt(pvpBotCount,0,7);
        for(int i=0;i<count;i++) {
            matchset::BotSlot slot;slot.id=matchset::BOT_ID_BASE+i;slot.team=pvpm.teamMode()?(localTeam+i+1)%2:(i+1)%2;
            slot.skill=clampInt(difficulty,0,matchset::SKILL_COUNT-1);botRoster.push_back(slot);
        }
    }
    int cap=matchset::botCap(matchApplied.maxPlayers,msHumanCount());
    // Infection snapshots carry at most eight participants; bot fill pads
    // a small lobby toward that ceiling and never past it.
    if(infectionOn())cap=std::min(cap,std::max(0,8-msHumanCount()));
    if(derbyOn()&&matchApplied.derbyFfa){
        // Phase 5 N-car FFA: bot-fill the grid to at least 4 cars, cap 8.
        cap=std::min(cap,std::max(0,8-msHumanCount()));
        const int need=std::max(0,4-msHumanCount());
        while((int)botRoster.size()<need&&(int)botRoster.size()<cap){
            matchset::BotSlot slot;slot.id=matchset::BOT_ID_BASE+(int)botRoster.size();
            slot.team=(int)botRoster.size()%2;
            slot.skill=clampInt(difficulty,0,matchset::SKILL_COUNT-1);botRoster.push_back(slot);}
    }
    else if(derbyOn()||deathRaceOn())cap=std::min(cap,std::max(0,4-msHumanCount()));
    if(huntOn())cap=std::min(cap,std::max(0,8-msHumanCount()));
    if(propPanicOn())cap=std::min(cap,std::max(0,8-msHumanCount()));
    if((int)botRoster.size()>cap)botRoster.resize(cap);
    pvpBotCount=(int)botRoster.size();
    for(const auto& slot:botRoster)pvpm.addPlayer(slot.id,slot.team,"BOT "+std::to_string(slot.id-matchset::BOT_ID_BASE+1));
    if(infectionOn()) {
        // Bots only claw, so give them forms whose melee carries the role
        // (no ability-dependent Screamer/Teleporter/Shifter bots). The
        // selected form is what they hunt as after conversion.
        // Phase 4/5 (#5/#4): with bot abilities ON, bots also take the
        // ability forms, now including Stalker and Mind Controller.
        static const int forms[]={INFECTION_RUNNER,INFECTION_KNIGHTMARE,INFECTION_RUNNER,INFECTION_HARPY};
        static const int abilityForms[]={INFECTION_SPITTER,INFECTION_SCREAMER,INFECTION_TELEPORTER,
                                         INFECTION_SHAPE_SHIFTER,INFECTION_STALKER,INFECTION_MIND_CONTROLLER,
                                         INFECTION_RUNNER,INFECTION_KNIGHTMARE};
        for(const auto& slot:botRoster)if(auto* bot=pvpm.find(slot.id))
            bot->infection.selected=matchApplied.botAbilities
                ? abilityForms[(slot.id-matchset::BOT_ID_BASE)%8]
                : forms[(slot.id-matchset::BOT_ID_BASE)%4];
    }
    if(convoyOn())for(const auto& slot:botRoster)if(auto* bot=pvpm.find(slot.id))
        if(bot->team==1)bot->infection.selected=p6::convoyClass(-1,slot.id-matchset::BOT_ID_BASE);
    if(!derbyOn()&&!deathRaceOn())for(const auto& slot:botRoster)spawnPvpBot(slot);   // derby/race bots are seated crew, no Enemy body
}
void Game::updatePvpBots(float dt) {
    if((huntOn()&&!propPanicOn()&&!matchApplied.huntRaceBots)||derbyOn()||deathRaceOn()||!pvpOn()||(net.active()&&!net.isHost())||!pvpm.rules)return;
    auto& ms=pvpm.ms;
    for(auto& e:enemies)if(e.pvpBotId) {
        auto* bot=pvpm.find(e.pvpBotId);if(!bot||!bot->present)continue;
        e.alive=bot->alive;e.health=bot->health;ms.setUse(bot->id,false);
        auto& w=pvpBotWeapons[bot->id];
        const bool infBot=(infectionOn()&&bot->team==INFECTION_INFECTED)||evolveOn()||(convoyOn()&&bot->team==1);
        if(infectionOn()) {
            // The replicated body must read as the infected form, not as a
            // rifleman: clients draw creature/zombie from these fields.
            e.zombie=infBot;
            e.creature=infBot?infectionClassDef(bot->infection.kind).creature:-1;
            e.zKind=bot->id==pvpm.infection.first?ZK_SHAMBLER:ZK_RUNNER;
            e.maxHealth=std::max(1.f,pvpm.infectionHealth(bot->id));
            if(infBot)e.operatorWeapon=-1;
            else if(e.operatorWeapon<0)e.operatorWeapon=W_M4;
            // Nobody hunts or shoots during preparation / after the round:
            // survivors are still finding cover, Patient Zero is not out.
            if(pvpm.infection.phase!=INFECTION_ACTIVE){e.vel={};weaponBurstCancel(w);continue;}
        }
        if(evolveOn()){e.zombie=true;e.creature=infectionClassDef(bot->infection.kind).creature;e.operatorWeapon=-1;e.maxHealth=std::max(1.f,newmodes::evolveHealth(bot->evolutionStage));}
        if(convoyOn()&&bot->team==1){e.zombie=true;e.creature=infectionClassDef(bot->infection.kind).creature;e.operatorWeapon=-1;e.maxHealth=std::max(1.f,infectionClassDef(bot->infection.kind).health);}
        if(blackBoxOn()&&pvpm.p6Carrier(bot->id)&&e.operatorWeapon!=W_DEAGLE){e.operatorWeapon=W_DEAGLE;w=WeaponState();w.mag=WEAPONS[W_DEAGLE].magSize;w.reserve=1000;}   // carrier pistol-only
        if(skyfallOn()&&e.operatorWeapon!=W_FLINTKNOCK){e.operatorWeapon=W_FLINTKNOCK;w=WeaponState();w.mag=WEAPONS[W_FLINTKNOCK].magSize;w.reserve=1000;}
        if(rocketArenaOn()&&e.operatorWeapon!=RIOT_WEAPON){e.operatorWeapon=RIOT_WEAPON;w=WeaponState();w.mag=1;w.reserve=32;}
        if(mutatorOn(mutators::FLINT_KNOCK_ONLY)&&e.operatorWeapon!=W_FLINTKNOCK){e.operatorWeapon=W_FLINTKNOCK;w=WeaponState();w.mag=WEAPONS[W_FLINTKNOCK].magSize;w.reserve=1000;}
        else if(mutatorOn(mutators::PISTOLS_ONLY)&&!mutatorWeaponAllowed(e.operatorWeapon)){e.operatorWeapon=W_DEAGLE;w=WeaponState();w.mag=WEAPONS[W_DEAGLE].magSize;w.reserve=1000;}
        if(pvpEvolutionOn()&&e.operatorWeapon!=pvpm.evolutionWeapon(bot->evolutionStage)){
            e.operatorWeapon=pvpm.evolutionWeapon(bot->evolutionStage);w=WeaponState();
            w.mag=WEAPONS[e.operatorWeapon].magSize;w.reserve=1000;e.attackT=0;e.reaction=.45f;
        }
        const int wi=std::max(0,e.operatorWeapon);const auto& def=WEAPONS[wi]; // infected bots carry no gun (operatorWeapon -1)
        if(e.pvpBotLife!=bot->life) {
            e.pvpBotLife=bot->life;e.launch=rpg::Launch();e.flyVel={};e.netId=99010+(bot->id-matchset::BOT_ID_BASE)+bot->life*100;e.pos=bot->pos;e.deathTime=0;e.deathLift=0;e.path.clear();e.pathIdx=0;e.vel={};
            e.yaw=0;w=WeaponState();w.mag=rocketArenaOn()?1:def.magSize;w.reserve=1000;e.reaction=.4f;e.attackT=0;e.wanderT=0;
            if(mutatorOn(mutators::RANDOM_LOADOUTS)&&!rocketArenaOn()&&!pvpEvolutionOn()){static const int pool[]={W_M4,W_MP7,W_AK,W_SPAS,W_M24,W_DEAGLE};e.operatorWeapon=pool[(bot->id+bot->life)%6];w.mag=WEAPONS[e.operatorWeapon].magSize;}
        }
        if(!e.alive||pvpm.over){e.vel={};weaponBurstCancel(w);continue;}
        // Launched bot (dropkick / blast): fly the body first; no thinking,
        // moving or firing until touchdown, when the knockdown starts.
        if(e.launch.active){
            rpgUpdateEnemyFlight(e,dt);
            bot->pos=e.pos;e.vel={};weaponBurstCancel(w);
            e.presentation.flags=WP_LAUNCHED;e.presentation.actionU=0;
            if(e.launch.active)continue;
        } else if(rpg::launchBusy(e.launch)||e.launch.roll!=0||e.launch.pitch!=0) {
            rpgUpdateEnemyFlight(e,dt);   // after touchdown: ease the tumble back upright
        }
        // Knocked down: on the ground, no move/fire/melee until the get-up
        // ends. The fallen pose replicates through the bot snapshot pose.
        if(e.knock.down()||(e.knock.pending()&&!e.launch.active)){
            e.vel={};weaponBurstCancel(w);bot->pos=e.pos;
            e.presentation.flags=WP_KNOCKDOWN;
            e.presentation.actionU=(int)(1000*e.knock.pose());
            e.rescuePose=infBot?e.knock.pose():0;   // infected forms have no operator graph
            continue;
        }
        if(e.rescuePose>0)e.rescuePose=0;
        if(pvpm.mode==PVP_SND&&(!ms.roundLive||pvpm.isProtected(bot->id)))continue;
        // A decoy can distract a grounded bot; a body already in flight must
        // finish its collision/landing update before it can stop to investigate.
        if((pvpEvolutionOn()||juggernautOn())&&std::fabs(e.vel.y)<.001f&&e.pos.y<=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,0)+.08f&&evoDecoyBot(e,w,dt))continue;
        const PvpPlayer* target=nullptr;float nearest=1e9f;
        for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.id!=bot->id&&!pvpm.sameSide(*bot,p)) {
            float d=length(p.pos-e.pos);
            const Vec3 eye=e.pos+Vec3(0,1.5f,0);        // sight follows the target's stance: chest or head showing
            if(d<nearest&&(lineOfSight(eye,actorPoint(p.id,p.pos,AP_CHEST))||lineOfSight(eye,actorPoint(p.id,p.pos,AP_HEAD)))){nearest=d;target=&p;}
        }
        if(target&&pvpm.p6.evKind==p6::EV_BLACKOUT&&pvpm.t<pvpm.p6.evUntil&&nearest>34.f*p6::eventBotSightScale(p6::EV_BLACKOUT)&&!infBot){target=nullptr;nearest=1e9f;}   // blackout blinds bots
        bool follow=false;
        if(infBot) {
            // Infected bots hunt by scent like the zombie AI in Infection.
            // EVOLVE!/Convoy get sanity instead: no wallhack scent across
            // the map, hunt the leader, spread off a crowded target, and
            // ambushers only fight escorts they can actually see nearby
            // (otherwise the truck is the objective).
            target=nullptr;nearest=1e9f;
            float bestScore=1e9f;
            for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.id!=bot->id&&(evolveOn()||(convoyOn()&&p.team==0)||(p.connected&&p.team==INFECTION_SURVIVOR))) {
                float d=length(p.pos-e.pos);
                if(infectionOn()){ if(d<nearest){nearest=d;target=&p;} continue; }
                if(pvpm.isProtected(p.id))continue;
                const bool los=lineOfSight(e.pos+Vec3(0,1.5f,0),actorPoint(p.id,p.pos,AP_CHEST));
                float score=d;
                if(evolveOn()){
                    const bool known=los||d<30.f||pvpm.nmRevealed(p.id)||p.evolutionStage>=3;
                    if(!known)continue;
                    score-=p.evolutionStage*7.f;   // hunt the leader/finalist
                    for(const auto& other:enemies)
                        if(other.pvpBotId&&other.pvpBotId!=bot->id&&other.alive&&length(p.pos-other.pos)<d-2.f)
                            {score+=9.f;break;}    // don't pile onto one prey
                }else{   // convoy ambusher
                    if(!los||d>20.f)continue;
                }
                if(score<bestScore){bestScore=score;nearest=d;target=&p;}
            }
        } else if(infectionOn()&&!target) {
            // Survivor bots stick with the nearest human survivor instead of
            // wandering off alone; with no human left they sweep spawns.
            float best=1e9f;
            for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.connected&&p.team==INFECTION_SURVIVOR&&
                p.id<matchset::BOT_ID_BASE) {
                float d=length(p.pos-e.pos);
                if(d<best){best=d;e.pathGoal=p.pos;follow=true;}
            }
        }
        Vec3 goal=target?target->pos:e.pathGoal;
        bool objective=follow,ballObjective=false,ballShotReady=false;
        PvpPlayer ballTarget;
        Vec3 ballAim;
        if(knockoutOn()) {
            if(knockoutWaiting()) {
                // Keep both teams on their own half while the kickoff countdown runs.
                target=nullptr;nearest=1e9f;goal=e.pos;objective=true;
            } else {
                const float ballDistance=flat(e.pos,knockout.pos);
                // Defend against a nearby challenger when far from the ball; otherwise
                // build an actual shooting angle behind the ball toward the enemy goal.
                if(!target || nearest>6.f || ballDistance<13.f) {
                    const float attack=bot->team==0?1.f:-1.f;
                    Vec3 toward=Vec3(0,0,attack*KNOCKOUT_GOAL_Z)-knockout.pos;toward.y=0;
                    toward=length2(toward)>.01f?normalize(toward):Vec3(0,0,attack);
                    Vec3 lead=knockout.vel*.12f;lead.y=0;
                    if(length2(lead)>4.f)lead=normalize(lead)*2.f;
                    ballAim=knockout.pos+lead;
                    const Vec3 side(toward.z,0,-toward.x);
                    // A single clamped point can lie inside the goal's back net,
                    // freezing every bot beside an occluded ball. Find an actual
                    // walkable shooting position, including the rear-goal lane.
                    // Cache the small search so moving balls do not run many rays
                    // and navigation probes for every bot on every frame.
                    e.wanderT-=dt;
                    if(e.wanderT<=0||length2(knockout.pos-e.lastSeen)>36.f) {
                        e.wanderT=.35f;e.lastSeen=knockout.pos;
                        Vec3 chosen=e.pos;float best=-1e9f;
                        const float angles[]={0,.45f,-.45f,.9f,-.9f,1.35f,-1.35f,PI*.5f,-PI*.5f,1.8f,-1.8f,2.35f,-2.35f,PI};
                        const float lane=((bot->id%3)-1)*.45f;
                        for(float angle:angles) {
                            const Vec3 outward=toward*(-std::cos(angle))+side*std::sin(angle);
                            Vec3 candidate=ballAim+outward*5.6f+side*lane;
                            const float radius=std::sqrt(candidate.x*candidate.x+candidate.z*candidate.z);
                            if(radius>39.2f){candidate.x*=39.2f/radius;candidate.z*=39.2f/radius;}
                            if(flat(candidate,knockout.pos)<3.8f)continue;
                            candidate.y=groundHeightAt(candidate.x,candidate.z,.34f,7.f,0);
                            if(!std::isfinite(candidate.y)||circleBlocked(candidate.x,candidate.z,candidate.y,.36f,1.82f,STEP_HEIGHT))continue;
                            Vec3 node;
                            if(nav.ready()&&(!nav.probe(candidate,node)||flat(candidate,node)>.9f||std::fabs(candidate.y-node.y)>.5f))continue;
                            if(!lineOfSight(candidate+Vec3(0,1.4f,0),knockout.pos))continue;
                            Vec3 angleToBall=knockout.pos-candidate;angleToBall.y=0;
                            const float quality=dot(normalize(angleToBall),toward)*6.f-flat(e.pos,candidate)*.055f;
                            if(quality>best){best=quality;chosen=candidate;}
                        }
                        e.flankPos=chosen;
                    }
                    goal=e.flankPos;objective=true;
                    Vec3 shooting=knockout.pos-e.pos;shooting.y=0;
                    const bool behind=length2(shooting)>.01f&&dot(normalize(shooting),toward)>.55f;
                    const bool clearance=flat(e.pos,goal)<2.f;
                    ballShotReady=(behind||clearance)&&ballDistance>2.8f&&ballDistance<23.f&&
                        lineOfSight(e.pos+Vec3(0,1.4f,0),knockout.pos);
                    // Fight visible challengers while repositioning. An occluded
                    // ball must never make everyone holster loaded RPGs forever.
                    if(ballShotReady) {
                        ballTarget.id=-1;ballTarget.pos=knockout.pos;
                        target=&ballTarget;nearest=length(knockout.pos-e.pos);
                        ballObjective=true;
                    }
                }
            }
        }
        if(!target&&juggernautOn()&&bot->id!=pvpm.juggernautId)if(const auto* owner=pvpm.find(pvpm.juggernautId)){goal=owner->pos;objective=true;}
        // Bots get the same brief radar information as humans. Between pulses
        // they resume their ordinary search rather than tracking through walls.
        if(!target&&pvpEvolutionOn()&&pvpm.evolutionPulseActive()) {
            if(const auto* leader=pvpm.find(pvpm.evolutionLeader()))if(leader->id!=bot->id){goal=leader->pos;objective=true;}
        }
        // The katana warning mark is continuous for humans, so bots also
        // converge on the nearest marked finalist instead of wandering off
        // while a human finalist closes on the win unopposed.
        if(!target&&pvpEvolutionOn()) {
            const PvpPlayer* finalist=nullptr;float nearestFinalist=1e9f;
            for(const auto& p:pvpm.pl)if(p.id!=bot->id&&pvpEvolutionKatanaMarked(pvpm,p)) {
                const float d=length(p.pos-e.pos);
                if(d<nearestFinalist){nearestFinalist=d;finalist=&p;}
            }
            if(finalist){goal=finalist->pos;objective=true;}
        }
        if(propPanicOn()||huntOn()){   // Phase 4: Hunt bots share the prop/hunter logic; hunter engages on contacts only
            objective=true;
            const bool hunterBot=hunt.hunter(bot->id);
            e.operatorWeapon=hunterBot?W_M4:-1;
            if(hunterBot&&w.mag<=0&&!w.reloading)w.mag=WEAPONS[W_M4].magSize;
            if(!hunterBot)w.mag=0;
            const HuntMap* hmap=huntMapFor(mapIndex);
            auto disguise=[&](){
                const auto* hp=hunt.find(bot->id);
                if(!hp)return;
                huntInput(bot->id,"MI U "+std::to_string(pvpm.epoch)+" "+std::to_string(bot->life)+" "+
                          std::to_string(hp->request+1)+" "+std::to_string(HUNT_DISGUISE)+" -1");
            };
            if(hmap&&!hmap->survivors.empty()){
                if(hunterBot){
                    if(hunt.phase==HUNT_PREPARATION){target=nullptr;nearest=1e9f;goal=e.pos;}   // locked in during the hide, like a human hunter
                    else{
                    // Taunt investigate: a revealed prop is a destination, not
                    // just a target if it happens to be in the generic LOS set.
                    const PvpPlayer* taunt=nullptr;float tauntDist=1e9f;
                    for(const auto& pp:pvpm.pl)if(pp.present&&pp.alive&&pp.team==0&&pvpm.nmRevealed(pp.id)){
                        const float d=flat(e.pos,pp.pos);if(d<tauntDist){tauntDist=d;taunt=&pp;}
                    }
                    if(taunt&&lineOfSight(e.pos+Vec3(0,1.5f,0),taunt->pos+Vec3(0,.5f,0))){target=taunt;nearest=length(taunt->pos-e.pos);}
                    // Spend scan charges on a slow cadence while searching.
                    if(!target&&hunt.fighting()&&hunt.scanCharges>0&&hunt.scanUntil<=hunt.clock){
                        static std::map<int,std::pair<int,float>> scanNext;   // id -> (epoch, next clock)
                        auto& scanSlot=scanNext[bot->id];
                        if(scanSlot.first!=pvpm.epoch)scanSlot={pvpm.epoch,0};
                        if(hunt.clock>=scanSlot.second){
                            scanSlot.second=hunt.clock+25.f;
                            if(const auto* hp=hunt.find(bot->id))
                                huntInput(bot->id,"MI U "+std::to_string(pvpm.epoch)+" "+std::to_string(bot->life)+" "+
                                          std::to_string(hp->request+1)+" "+std::to_string(HUNT_SCAN)+" -1");
                        }
                    }
                    // Dumb LOS search: sweep survivor spawns; only engage a
                    // prop that is undisguised, moving, or taunt-revealed.
                    if(target){
                        const auto* tp=hunt.find(target->id);
                        bool contact=false;
                        if(huntOn()&&!propPanicOn())
                            for(const auto& c:huntContacts(bot->id))if(c.id==target->id)contact=true;
                        const bool obvious=tp&&p4::huntBotEngage(true,tp->prop<0,tp->moving,
                            pvpm.nmRevealed(target->id),contact,nearest);
                        if(!obvious){target=nullptr;nearest=1e9f;}
                    }
                    if(!target)goal=taunt?taunt->pos:hmap->survivors[(bot->id+(int)(hunt.clock/9))%hmap->survivors.size()].pos;
                    else goal=target->pos;
                    }
                }else{
                    const auto* hp=hunt.find(bot->id);
                    const auto* hunter=hunt.find(hunt.hunterId);
                    // Hide at a survivor spawn away from the hunter, disguise
                    // there, then sit still. Flee only if the hunter closes in.
                    size_t pick=(size_t)(bot->id)%hmap->survivors.size();
                    goal=hmap->survivors[pick].pos;
                    const bool threatened=hunter&&hunt.fighting()&&flat(e.pos,hunter->pos)<9&&
                        lineOfSight(hunter->pos+Vec3(0,1.6f,0),e.pos+Vec3(0,1,0));
                    if(threatened){
                        if(hp&&hp->prop>=0)disguise();   // shed the disguise and run
                        goal=hmap->survivors[(pick+2)%hmap->survivors.size()].pos;
                    }else if(hp&&hp->prop<0&&flat(e.pos,goal)<2.2f&&hunt.phase>=HUNT_PREPARATION){
                        disguise();
                    }else if(hp&&hp->prop<0&&hunt.phase==HUNT_PREPARATION&&hunt.phaseLeft<3.f){
                        disguise();   // hide is ending: transform where you stand rather than be caught undisguised
                    }
                    if(hp&&hp->prop>=0&&!threatened){
                        // Phase 5: leave a decoy of this disguise, then
                        // relocate to another hiding spot.
                        auto& q=pvpm.nm.ensure(bot->id);
                        if(pvpm.nm.hidePhase&&q.decoys>0&&p5PropDecoy(bot->id))
                            goal=hmap->survivors[(pick+3)%hmap->survivors.size()].pos;
                        else goal=e.pos;   // sit still as a prop
                    }
                    target=nullptr;nearest=1e9f;
                }
            }
        }
        else if((lootRunOn()||skyfallOn())&&pvpm.nmBotGoal(bot->id,goal))objective=true;
        else if((blackBoxOn()||convoyOn()||pvpm.p6.evKind==p6::EV_AIRDROP)&&pvpm.p6BotGoal(bot->id,goal)){
            objective=true;
            // Convoy: fight a close visible opponent instead of ringing
            // the truck past them; otherwise hold the objective ring.
            if(convoyOn()&&target&&nearest<(bot->team==1?10.f:12.f))goal=target->pos;
        }
        else if(trainOn()){goal=trainBotGoal(bot->id,e.pos);objective=true;}
        else if(pvpm.mode==PVP_CASTEL) {
            const int enemy=1-bot->team;
            goal=pvpm.rules->castleFlag[pvpm.castleCarrier[enemy]==bot->id?bot->team:enemy];
            // Escort our flag runner; intercept an enemy runner when visible.
            if(pvpm.castleCarrier[enemy]>=0 && pvpm.castleCarrier[enemy]!=bot->id)
                if(const auto* carrier=pvpm.find(pvpm.castleCarrier[enemy]))goal=carrier->pos;
            if(pvpm.castleCarrier[bot->team]>=0)
                if(const auto* carrier=pvpm.find(pvpm.castleCarrier[bot->team]))
                    if(lineOfSight(e.pos+Vec3(0,1.5f,0),carrier->pos+Vec3(0,1.4f,0)))goal=carrier->pos;
            objective=true;
        } else if(pvpm.mode==PVP_DOM&&!pvpm.rules->points.empty()) {
            float best=1e9f;
            for(size_t i=0;i<pvpm.rules->points.size();i++) {
                const auto& p=pvpm.rules->points[i];float score=flat(e.pos,p.pos);
                if(i<pvpm.pts.size()&&pvpm.pts[i].owner==bot->team)score+=20;
                if(i==(size_t)(bot->id%pvpm.rules->points.size()))score-=8;
                if(score<best){best=score;goal=p.pos;objective=true;}
            }
        } else if(pvpm.mode==PVP_HP) {
            auto order=modeHillOrder(*pvpm.rules);
            if(!order.empty()){int hill=ms.hpIndex+(ms.hpLeft<8&&bot->id%2==0?1:0);goal=pvpm.rules->points[order[hill%order.size()]].pos;objective=true;}
        } else if(pvpm.mode==PVP_KC&&!ms.tags.empty()) {
            float best=1e9f;for(const auto& tag:ms.tags){float d=flat(e.pos,tag.pos);if(d<best){best=d;goal=tag.pos;objective=true;}}
        } else if(pvpm.mode==PVP_SND) {
            auto sites=modeBombSites(*pvpm.rules);
            if(!sites.empty()) {
                bool attack=bot->team==ms.attackers;
                if(ms.planted)goal=ms.bombPos;
                else if(attack&&ms.carrier<0)goal=ms.bombPos;
                else if(attack&&ms.carrier==bot->id)goal=sites[bot->id%sites.size()];
                else goal=sites[(bot->id/2)%sites.size()];
                objective=true;
                ms.setUse(bot->id,flat(e.pos,goal)<2.2f&&std::fabs(e.pos.y-goal.y)<1.3f&&(!target||nearest>10));
            }
        }
        if(pvpm.mode==PVP_CASTEL&&mapIndex==woodenPalaceMapId())goal=castleRoute(e.pos,goal,bot->id);
        if(!target&&!objective&&(e.path.empty()||flat(e.pos,e.pathGoal)<1.5f)) {
            // Sweep authored spawn routes rather than knowing an unseen player's position.
            const auto& spawns=pvpm.rules->ffa;
            if(!spawns.empty())goal=spawns[(bot->id+(int)(pvpm.t/12))%spawns.size()].pos;
        }
        float speed=def.kind==1?6.2f:bot->health<30?2.6f:knockoutOn()?5.4f:3.4f;
        // Infected bots run at their form's pace (Runner ~7.6 m/s, Harpy
        // ~4.9, Knightmare ~4.4): catchable, but a survivor cannot simply
        // out-walk the horde. No lunge/teleport/grapple abilities.
        if(infBot)speed=4.2f*(evolveOn()?newmodes::evolveSpeed(bot->evolutionStage):convoyOn()?infectionClassDef(bot->infection.kind).speed:pvpm.infectionSpeed(bot->id));
        if(blackBoxOn())speed*=p6::bbSpeedScale(pvpm.p6Carrier(bot->id));
        if(pvpm.p6.evKind!=p6::EV_NONE&&pvpm.t<pvpm.p6.evUntil)speed*=p6::eventSpeedScale(pvpm.p6.evKind);
        if(lootRunOn())speed*=newmodes::lootSpeedScale(pvpm.nmCarry(bot->id));
        if(pvpEvolutionOn())speed*=pvpm.evolutionRushScale(bot->id);
        speed*=rocketRiotMoveScale();
        speed*=mutators::speedScale(matchApplied,pvpm.mode);   // SPEED mutator
        if(target&&nearest<8&&!objective&&def.kind!=1&&!infBot) {
            Vec3 away=e.pos-target->pos;away.y=0;
            if(length2(away)>.01f)goal=e.pos+normalize(away)*3;
        }
        bool shouldMove=!target||objective||nearest>14||nearest<7||def.kind==1;
        if(infBot)shouldMove=target!=nullptr||convoyOn();
        if(follow)shouldMove=flat(e.pos,goal)>3.5f;
        // Pickup/interaction radii are smaller than a combat stopping distance.
        // In particular a dropped bomb needs <1.5 m, so stopping at 1.6 m stalls it.
        float stop=def.kind==1?1.4f:objective?1.1f:1.6f;
        if(infBot)stop=1.2f;
        if(follow)stop=3.5f;
        if(pvpm.mode==PVP_KC&&objective)stop=std::min(stop,pvpm.rules->tagRadius*.65f);
        if((pvpm.mode==PVP_SND||pvpm.mode==PVP_CASTEL)&&objective)stop=.85f;
        const float floorBefore=(pvpEvolutionOn()||rocketArenaOn()||mutatorOn(mutators::LOW_GRAVITY))?groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,0):e.pos.y;
        const bool grounded=std::fabs(e.vel.y)<.001f&&e.pos.y<=floorBefore+.08f;
        float lift=evolutionChaosPadImpulse(bot->id,bot->life,e.pos,grounded);
        // Bots join the low-gravity event using ordinary jumps, with the same
        // clearance and physics as humans. Their cadence is deterministic.
        if(pvpEvolutionOn()&&evolutionChaosGravityScale()<1&&grounded&&lift==0&&shouldMove&&
            (int)((pvpm.t+bot->id)*.16f)!=(int)((pvpm.t-dt+bot->id)*.16f)&&
            ceilingHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y+.05f)>e.pos.y+3.9f)lift=7.f;
        if(lift==0)lift=rocketRiotBounceImpulse(bot->id,bot->life,e.pos,grounded);
        if(rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)&&grounded&&lift==0&&shouldMove&&
            (int)((pvpm.t+bot->id)*.25f)!=(int)((pvpm.t-dt+bot->id)*.25f)&&
            ceilingHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y+.05f)>e.pos.y+3.9f)lift=rocketRiotJumpSpeed();
        if(mutatorOn(mutators::LOW_GRAVITY)&&grounded&&lift==0&&shouldMove&&
            (int)((pvpm.t+bot->id)*.25f)!=(int)((pvpm.t-dt+bot->id)*.25f)&&
            ceilingHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y+.05f)>e.pos.y+3.9f)lift=7.f*mutators::jumpScale(matchApplied,pvpm.mode);
        if(lift>0)e.vel.y=lift;
        const bool flying=((pvpEvolutionOn()||rocketArenaOn()||mutatorOn(mutators::LOW_GRAVITY))&&(std::fabs(e.vel.y)>.001f||((evoChaos.enabled||rocketArenaOn()||mutatorOn(mutators::LOW_GRAVITY))&&e.pos.y>floorBefore+.1f)))
            ||(infBot&&(evolveOn()||convoyOn())&&std::fabs(e.vel.y)>.001f);   // dash/leap/lunge keep vertical velocity
        if(flying){
            // Do not ask the walking navigator to snap a flying body to its
            // current floor. Capsule sweeps retain wall and ceiling collision.
            Vec3 wish=goal-e.pos;wish.y=0;if(length2(wish)>.01f)wish=normalize(wish)*speed;
            if(rocketRiotEventActive(RIOT_EVENT_REVERSE_CONTROLS))wish=wish*-1.f;
            const float blend=std::min(1.f,dt*2.f);e.vel.x=lerpf(e.vel.x,shouldMove?wish.x:0,blend);e.vel.z=lerpf(e.vel.z,shouldMove?wish.z:0,blend);
            moveCircle(e.pos,.34f,Vec3(e.vel.x*dt,0,e.vel.z*dt),1.82f,AIR_STEP_HEIGHT);clampToWorld(e.pos);
            e.vel.y=std::max(rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)?-8.5f:mutators::terminalVelocity(matchApplied,pvpm.mode),e.vel.y-20.f*evolutionChaosGravityScale()*rocketRiotGravityScale()*mutators::gravityScale(matchApplied,pvpm.mode)*dt);
            float y=e.pos.y+e.vel.y*dt;
            const float ceiling=ceilingHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y+.05f);
            if(e.vel.y>0&&y+1.82f>ceiling){y=std::max(e.pos.y,ceiling-1.82f);e.vel.y=0;}
            const float floor=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,AIR_STEP_HEIGHT);
            if(e.vel.y<=0&&y<=floor){const float impact=-e.vel.y;y=floor;e.vel.y=0;if(impact>FALL_SAFE_SPEED&&!rocketArenaOn())pvpDamage(bot->id,bot->id,fallDamage(impact),false,e.pos,-1);}
            e.pos.y=y;
        }else{
            if(shouldMove&&(flat(e.pos,goal)>stop||std::fabs(e.pos.y-goal.y)>1.3f)) {
                if(rocketRiotEventActive(RIOT_EVENT_REVERSE_CONTROLS)) {
                    Vec3 wish=e.pos-goal;wish.y=0;
                    aiAccelerate(e,length2(wish)>.001f?normalize(wish)*speed:Vec3(),dt);
                } else aiMoveTo(e,goal,speed,dt,stop);
            } else aiAccelerate(e,{},dt);
            const Vec3 quake=rocketRiotQuakeVelocity();
            if(length2(quake)>0){moveCircle(e.pos,.34f,quake*dt,1.82f,STEP_HEIGHT);clampToWorld(e.pos);}
            const float floor=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,STEP_HEIGHT);
            // Walking off a balcony starts a fall rather than snapping the bot
            // down several metres; airborne movement retains capsule sweeps.
            if((rocketArenaOn()||mutatorOn(mutators::LOW_GRAVITY))&&e.pos.y>floor+STEP_HEIGHT)e.vel.y=-.01f;else e.pos.y=floor;
        }
        bot->pos=e.pos;
        if(target) {
            Vec3 d=target->pos-e.pos;float desired=std::atan2(-d.x,-d.z);
            e.yaw+=std::atan2(std::sin(desired-e.yaw),std::cos(desired-e.yaw))*std::min(1.f,dt*8);
            e.operatorPitch=std::atan2(d.y,std::max(.1f,flat(e.pos,target->pos)));
        }
        w.cooldown=std::max(0.f,w.cooldown-dt);
        if(def.kind!=1)e.attackT=std::max(0.f,e.attackT-dt);
        if(!target)weaponBurstCancel(w);
        if(rocketArenaOn())w.reserve=32;
        else if(pvpEvolutionOn()&&def.kind==2)w.reserve=weaponMaxReserve(w,wi);
        const bool instantRiot=rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD);
        if(instantRiot) {
            if(w.reloading)reloadAdvance(w,wi,w.rl.total+1.f);
            w.mag=1;w.cooldown=std::min(w.cooldown,rocketRiotFireInterval());
        }
        if(w.reloading)reloadAdvance(w,wi,dt*(rocketArenaOn()?w.rl.total/std::max(.001f,rocketRiotReloadTime()):std::min(1.5f,evolutionChaosReloadMul()/(pvpEvolutionOn()?pvpm.evolutionReloadScale(bot->id):1.f))));
        if(rocketArenaOn()&&w.mag<=0&&!w.reloading)reloadStart(w,wi);
        if(rocketArenaOn())w.mag=std::min(w.mag,1);
        e.reaction=std::max(0.f,e.reaction-dt);
        if(infBot && infectionOn() && matchApplied.botAbilities && target && !pvpm.infectionStunned(bot->id)) {
            // Phase 4 (#5): class abilities through the same host entry
            // points humans use; replication already exists, no wire change.
            static std::map<int,float> abilityNext;
            float& nextAt = abilityNext[bot->id];
            if (pvpm.t >= nextAt) {
                int nearSurvivors = 0;
                for (const auto& p : pvpm.pl)
                    if (p.present && p.alive && p.team == INFECTION_SURVIVOR &&
                        length(p.pos - e.pos) <= 30.f) nearSurvivors++;
                p4::BotAbilityInput in;
                in.kind = bot->infection.kind;
                in.dist = nearest;
                in.los = lineOfSight(e.pos + Vec3(0,1.5f,0), target->pos + Vec3(0,1.2f,0));
                in.survivorsNear = nearSurvivors;
                in.disguised = bot->infection.shape.human;
                in.seenBySurvivor = in.los && nearest < 18.f;
                in.onSurface = bot->infection.stalker.phase == IS_SURFACE;
                const int req = (int)(pvpm.t * 10) + bot->id;
                switch (p4::infectionBotAbility(in)) {
                    case p4::BA_SPIT: infectionLaunchSpit(bot->id, pvpm.epoch, bot->life, req); nextAt = pvpm.t + 6.f; break;
                    case p4::BA_SCREAM: infectionScream(bot->id, pvpm.epoch, bot->life); nextAt = pvpm.t + 12.f; break;
                    case p4::BA_TELEPORT: infectionTeleportRequest(bot->id, pvpm.epoch, bot->life, req); nextAt = pvpm.t + 8.f; break;
                    case p4::BA_SHAPE: infectionShapeAction(bot->id, pvpm.epoch, bot->life, req); nextAt = pvpm.t + 5.f; break;
                    case p4::BA_STALK: case p4::BA_POUNCE: {
                        // Aim at the survivor; the host plans the surface
                        // route (G) or validates the pounce (P) itself.
                        Vec3 d = target->pos + Vec3(0,1.2f,0) - (e.pos + Vec3(0,1.2f,0));
                        const int yaw = (int)std::lround(std::atan2(-d.x,-d.z)*1000);
                        const int pitch = (int)std::lround(std::atan2(d.y,std::max(.1f,flat(e.pos,target->pos)))*1000);
                        const int sreq = std::max(req, bot->infection.stalker.request + 1);
                        infectionStalkerAction(bot->id, pvpm.epoch, bot->life, sreq,
                            p4::infectionBotAbility(in) == p4::BA_POUNCE ? 'P' : 'G', yaw, pitch);
                        nextAt = pvpm.t + 7.f; break; }
                    case p4::BA_MIND: {
                        Vec3 d = target->pos + Vec3(0,1.2f,0) - (e.pos + Vec3(0,1.5f,0));
                        const int yaw = (int)std::lround(std::atan2(-d.x,-d.z)*1000);
                        const int pitch = (int)std::lround(std::atan2(d.y,std::max(.1f,flat(e.pos,target->pos)))*1000);
                        const int mreq = std::max(req, bot->infection.mind.request + 1);
                        infectionMindAction(bot->id, pvpm.epoch, bot->life, yaw, pitch, mreq);
                        nextAt = pvpm.t + 12.f; break; }
                    default: nextAt = pvpm.t + 0.7f; break;
                }
            }
        }
        if(infBot && evolveOn() && matchApplied.evolveAbilities && target) {
            // Phase 5: form ability through the host entry point; movement
            // forms impulse the bot body, scream/slam are host AoE.
            static std::map<int,float> evoNext;
            float& nextAt = evoNext[bot->id];
            const auto& def = p5::evolveAbility(bot->evolutionStage);
            const bool inRange = def.radius > 0 ? nearest <= def.radius
                                                : nearest >= 4.f && nearest <= 14.f;
            if (pvpm.t >= nextAt && inRange &&
                p5EvolveAbility(bot->id, pvpm.epoch, bot->life, 0, 0)) {
                Vec3 to = target->pos - e.pos; to.y = 0;
                if (length2(to) > .01f) to = normalize(to);
                if (def.kind == p5::EA_DASH) { e.vel.x = to.x*13.f; e.vel.z = to.z*13.f; e.vel.y = std::max(e.vel.y,2.f); }
                else if (def.kind == p5::EA_LEAP) { e.vel.x = to.x*8.f; e.vel.z = to.z*8.f; e.vel.y = 10.5f; }
                else if (def.kind == p5::EA_LUNGE) { e.vel.x = to.x*16.f; e.vel.z = to.z*16.f; e.vel.y = std::max(e.vel.y,3.f); }
                nextAt = pvpm.t + def.cooldown;
            }
        }
        if(infBot) {
            // Claw through the same host authority as a human infected:
            // pvpDamage checks contact range/cover, spawn protection and
            // the form's cooldown, and applies the form's claw damage.
            if(e.attackT>0)e.attackT=std::max(0.f,e.attackT-dt);
            if(convoyOn()&&bot->team==1&&target&&nearest>=5.f&&nearest<13.f&&e.reaction<=0){
                // Ambusher lunge/leap to close on a visible escort.
                static std::map<int,float> lungeNext;
                if(pvpm.t>=lungeNext[bot->id]){
                    lungeNext[bot->id]=pvpm.t+8.f;
                    Vec3 to=target->pos-e.pos;to.y=0;
                    if(length2(to)>.01f){to=normalize(to);
                        const bool harpy=bot->infection.kind==INFECTION_HARPY;
                        e.vel.x=to.x*(harpy?8.f:12.f);e.vel.z=to.z*(harpy?8.f:12.f);
                        e.vel.y=std::max(e.vel.y,harpy?9.f:2.5f);}
                }
            }
            if(convoyOn()&&bot->team==1&&e.reaction<=0&&pvpm.t>=bot->infection.nextStrike&&
               length(pvpm.p6.truckPos-e.pos)<6.5f&&(!target||nearest>=2.6f)){
                // Swing at the truck/cars (host box+cadence in phase6).
                bot->pos=e.pos;
                if(p6::convoyTruckClaw(pvpm,bot->id)>0){
                    e.attackT=infectionClassDef(bot->infection.kind).duration;
                    e.reaction=infectionClassDef(bot->infection.kind).cooldown;
                    audio.playAt(SND_BASH_HIT,e.pos,cameraPos(),cameraRight(),.5f,.8f);
                }
            }
            if(target&&nearest<2.6f&&std::fabs(target->pos.y-e.pos.y)<1.6f&&e.reaction<=0&&
                pvpm.t>=bot->infection.nextStrike) {
                bot->pos=e.pos;
                if(pvpDamage(bot->id,target->id,1,false,e.pos,-2)) {
                    e.attackT=infectionClassDef(bot->infection.kind).duration;
                    e.reaction=infectionClassDef(bot->infection.kind).cooldown;
                    audio.playAt(SND_KNIFE,e.pos,cameraPos(),cameraRight(),.5f);
                } else e.reaction=.25f; // protected / no contact: retry shortly, never spin
            }
            e.presentation.flags=e.attackT>0?WP_MELEE:0;
            e.presentation.actionU=(int)(1000*(1-e.attackT/std::max(.01f,infectionClassDef(bot->infection.kind).duration)));
            continue;
        }
        if(pvpm.mode==PVP_KNIVES){                         // knife duel: bots carry the same three blades and regenerate them like players
            w.mag=std::min(w.mag,KNIFE_MAX_COUNT);
            if(w.mag<KNIFE_MAX_COUNT){w.reloadTimer+=dt;if(w.reloadTimer>=KNIFE_REGEN_SECONDS){w.reloadTimer=0;w.mag++;}}
            if(e.attackT>0)e.attackT=std::max(0.f,e.attackT-dt);
            if(target&&nearest<34&&e.reaction<=0&&w.cooldown<=0&&w.mag>0&&e.attackT<=0){
                const int skill=bot->id%4;                        // fixed per-bot aim quality, 0 rusty .. 3 sharp
                const float err=(hashf((unsigned)(gameTime*97+bot->id*13))-.5f)*2*nearest*.035f*(1.5f-.3f*skill);
                pvpm.noteFire(bot->id,false,false);w.mag--;w.cooldown=1.0f+.9f*hashf((unsigned)(gameTime*31+bot->id));
                e.attackT=.4f;knifeBotThrow(bot->id,e.pos,target->id,err);
                e.reaction=.25f*(skill==0?1.6f:skill==3?.5f:1.f);
            }
            e.presentation.flags=(target?WP_AIM:0)|(e.attackT>0?WP_THROW:0);
            e.presentation.actionU=(int)(1000*clampf(1-e.attackT/.4f,0,1));
            continue;
        }
        if(def.kind==1){
            // Phase 4 (#6): bot katana dash — 3.5-8 m, LOS, cooldown,
            // impulse toward the target, swept strike stays the 85 branch.
            if (pvpEvolutionOn() && matchApplied.evoAssist && target && e.attackT <= 0) {
                static std::map<int,float> dashNext;
                const bool los = lineOfSight(e.pos + Vec3(0,1.4f,0), target->pos + Vec3(0,1.2f,0));
                const auto dash = p4::katanaDash(nearest, los, dashNext[bot->id] - pvpm.t);
                if (dash.dash) {
                    Vec3 to = target->pos - e.pos; to.y = 0;
                    if (length2(to) > 0.01f) {
                        to = normalize(to);
                        e.vel.x = to.x * dash.impulse;
                        e.vel.z = to.z * dash.impulse;
                        e.vel.y = std::max(e.vel.y, 2.2f);
                    }
                    dashNext[bot->id] = pvpm.t + p4::KATANA_DASH_COOLDOWN;
                    pvpm.noteFire(bot->id,false,false);
                    e.attackT = 0.5f; w.cooldown = 0.7f;
                    e.presentation.flags = WP_MELEE;
                    audio.playAt(SND_KNIFE,e.pos,cameraPos(),cameraRight(),.5f);
                }
            }
            if(e.attackT>0){
                float before=e.attackT;e.attackT=std::max(0.f,e.attackT-dt);
                if(before>.25f&&e.attackT<=.25f&&target&&nearest<3.1f&&lineOfSight(e.pos+Vec3(0,1.2f,0),actorPoint(target->id,target->pos,AP_CENTRE)))
                    pvpDamage(bot->id,target->id,85,false,e.pos,wi);
            }
            if(target&&nearest<3.1f&&e.reaction<=0&&w.cooldown<=0){
                pvpm.noteFire(bot->id,false,false);e.attackT=.5f;w.cooldown=.7f;
                audio.playAt(SND_KNIFE,e.pos,cameraPos(),cameraRight(),.5f);
            }
            e.presentation.flags=e.attackT>0?WP_MELEE:0;e.presentation.actionU=(int)(1000*(1-e.attackT/.5f));
            continue;
        }
        // Point-blank bots gun-bash like humans: 55 damage, and a kill demotes
        // the victim one stage instead of advancing the bot. A bot finalist
        // keeps swinging the katana through the melee branch above.
        if(target&&pvpEvolutionOn()&&def.kind!=1&&nearest<2.4f&&e.reaction<=0&&e.attackT<=0&&!pvpm.isProtected(target->id)) {
            pvpm.noteFire(bot->id,false,false);e.attackT=.55f;w.cooldown=std::max(w.cooldown,.45f);
            e.muzzleFlash=.075f;e.presentation.flags=WP_MELEE;e.presentation.actionU=0;
            audio.playAt(SND_BASH_HIT,e.pos,cameraPos(),cameraRight(),.5f);
            pvpDamage(bot->id,target->id,55,false,e.pos,PVP_EVOLUTION_MELEE_WEAPON);
            continue;
        }
        if(propPanicOn()&&!hunt.hunter(bot->id)){e.presentation.flags=0;continue;}   // props never shoot
        if(target&&(skyfallOn()||lootRunOn())&&nearest<2.4f&&e.reaction<=0&&e.attackT<=0&&!pvpm.isProtected(target->id)){
            // Skyfall bots shove at the rim; Loot bots bash to snatch.
            pvpm.noteFire(bot->id,false,false);e.attackT=.55f;w.cooldown=std::max(w.cooldown,.5f);
            e.presentation.flags=WP_MELEE;e.presentation.actionU=0;
            audio.playAt(SND_BASH_HIT,e.pos,cameraPos(),cameraRight(),.5f);
            if(skyfallOn()){
                pvpm.nmNoteKnock(bot->id,target->id,-2);
                const Vec3 toT=target->pos-e.pos;
                if(target->id==pvpLocalId())rpgLaunchLocal(flint::enemyKnockback(toT,flint::enemyScale(length(toT))),e.pos);
                else for(auto& body:enemies)if(body.pvpBotId==target->id&&body.alive){flintKnockEnemy(body,toT,length(toT));break;}
                pvpDamage(bot->id,target->id,1,false,e.pos,-2);
            }else pvpDamage(bot->id,target->id,55,false,e.pos,-2);   // snatch rides the bash
            continue;
        }
        if(target && infectionOn() && matchApplied.botAbilities && bot->team == INFECTION_SURVIVOR) {
            // Phase 4 (#5): survivor bots throw frag/flash/smoke, own
            // per-life counters (2/1/1), through throwSubmit like humans.
            static std::map<int,std::array<int,4>> gadgetState;   // life, frags, flashes, smokes
            auto& gs = gadgetState[bot->id];
            if (gs[0] != bot->life) gs = {bot->life, 2, 1, 1};
            static std::map<int,float> gadgetNext;
            if (pvpm.t >= gadgetNext[bot->id]) {
                int grouped = 0;
                for (const auto& p : pvpm.pl)
                    if (p.present && p.alive && p.team == INFECTION_INFECTED &&
                        length(p.pos - target->pos) < 6.f) grouped++;
                const bool los = lineOfSight(e.pos + Vec3(0,1.5f,0), target->pos + Vec3(0,1.2f,0));
                const int pick = p4::survivorBotGadget(nearest, los, gs[1], gs[2], gs[3],
                                                       grouped >= 2, bot->health < 35.f);
                if (pick) {
                    Grenade g;
                    g.type = pick == 1 ? GT_FRAG : pick == 2 ? GT_FLASH : GT_SMOKE;
                    g.pos = e.pos + Vec3(0, 1.5f, 0);
                    Vec3 to = target->pos - e.pos;
                    const float dist = std::max(1.f, length(to));
                    g.vel = to / dist * std::min(16.f, 6.f + dist * 0.55f) + Vec3(0, 3.2f, 0);
                    g.fuse = grenadeFuse(g.type);
                    g.throwOwner = bot->id; g.throwTeam = bot->team;
                    throwSubmit(g);
                    grenadesList.push_back(g);
                    gs[pick]--;
                    gadgetNext[bot->id] = pvpm.t + 7.f;
                    e.presentation.flags = WP_THROW;
                } else gadgetNext[bot->id] = pvpm.t + 1.5f;
            }
        }
        if(target&&(!ballObjective||ballShotReady)&&nearest<def.range&&e.reaction<=0&&w.cooldown<=0&&!w.reloading) {
            if(w.mag<=0){reloadStart(w,wi);audio.playAt(SND_MAG_OUT,e.pos,cameraPos(),cameraRight(),.25f);}
            else {
                pvpm.noteFire(bot->id,false,false);w.mag--;w.cooldown=weaponShotCooldown(w,wi,def.rpm);
                if(rocketArenaOn()){w.cooldown=rocketRiotFireInterval();if(instantRiot)w.mag=1;}
                if(wi!=W_TRIDENT)w.cooldown=std::max(.12f,w.cooldown);
                e.muzzleFlash=.075f;e.presentation.shot++;
                e.reaction=w.burstLeft>0?0:hashf((unsigned)(e.presentation.shot*31+bot->id))>.72f?.28f*(pvpBotSkill(bot->id)==0?1.6f:pvpBotSkill(bot->id)==2?.75f:pvpBotSkill(bot->id)==3?.5f:1.f):0;
                float chance=clampf((.65f+.06f*pvpBotSkill(bot->id))/(1+nearest*.035f),.15f,.85f);
                bool hit=hashf((unsigned)(e.presentation.shot*127+bot->id*17))<chance;
                Vec3 from=enemyMuzzleWorld(e,gameTime),to=actorPoint(target->id,target->pos,AP_CHEST);
                if(hit&&def.kind!=2&&!lineOfSight(from,to))to=actorPoint(target->id,target->pos,AP_HEAD);   // only the head is over the cover
                if(!hit)to.x+=.8f;
                if(def.kind==2){
                    Grenade round;round.sourceWeapon=wi;round.pos=from;round.origin=from;round.impact=true;round.armDist=LAUNCHER_ARM_DIST;
                    round.radius=7.2f;round.dmg=pvpEvolutionOn()?756.f:378.f;round.selfDmg=225*(58.f/165.f);round.fuse=4;
                    round.throwOwner=bot->id;round.throwTeam=bot->team;
                    if(rocketArenaOn()){
                        to=ballObjective?ballAim:target->pos+Vec3(hit?0:1.3f,.25f,hit?0:-.8f);
                        const Vec3 eye=e.pos+Vec3(0,1.5f,0),offset=from-eye;const float span=length(offset);float wall;Vec3 normal;
                        if(span>.001f&&rayWorld(eye,offset/span,span+.06f,wall,normal))from=eye+offset/span*std::max(0.f,wall-.08f);
                        round.pos=round.origin=from;round.armDist=0;round.radius=rocketRiotBlastRadius();round.dmg=RIOT_ENEMY_DAMAGE;round.selfDmg=RIOT_SELF_DAMAGE;round.airLife=bot->life;
                    }
                    if(rocketArenaOn()) {
                        const auto config=rocketRiotRocketConfig();
                        const float flightTime=length(to-from)/((config.launchSpeed+config.speed)*.5f);
                        round.heading=normalize(to-from+Vec3(0,.5f*config.gravity*flightTime*flightTime,0));
                        rpg::Flight flight;rpg::flightLaunch(flight,from,round.heading,e.vel,config);
                        round.rocket=true;round.vel=flight.vel;
                    } else round.vel=normalize(to-from)*58+Vec3(0,.5f*11.f*length(to-from)/58.f,0);
                    if(!rocketArenaOn()&&wi==W_RPG){const auto& rc=rpg::config();round.rocket=true;round.heading=normalize(to-from);round.vel=round.heading*rc.launchSpeed;round.radius=rc.radius;round.dmg=rc.enemyDamage;round.selfDmg=rc.damage;round.armDist=rc.armDistance;round.fuse=std::min(4.f,rc.lifetime);}
                    if(!rocketArenaOn()&&isArsenalLauncher(wi)){const auto profile=weaponLauncherProfile(wi);round.radius=profile.radius;round.dmg=profile.damage;round.selfDmg=profile.selfDamage;round.armDist=profile.armDistance;round.vel=normalize(to-from)*profile.speed+Vec3(0,.5f*profile.gravity*length(to-from)/profile.speed,0);}
                    if((pvpEvolutionOn()&&net.active())||rocketArenaOn())throwSubmit(round);
                    grenadesList.push_back(round);
                }else addTracer(from,to,0,wi);
                SoundId sound=weaponFireSound(wi);
                if(wi==W_DEAGLE) {
                    const Vec3 report=e.pos+Vec3(0,1.3f,0);
                    const bool suppressed=w.armoryConfigured?armory::resolve(w.configuration).suppressed:w.suppressor;
                    const float volume=suppressed?.4f:1.f,rate=suppressed?1.22f:1.f;
                    const float cover=lineOfSight(cameraPos(),report)?0.f:.55f;
                    audio.playAt(SND_PISTOL,report,cameraPos(),cameraRight(),.4f*volume,.76f*rate,cover);
                    audio.playAt(SND_RIFLE,report,cameraPos(),cameraRight(),.12f*volume,.57f*rate,cover);
                    audio.playAt(SND_SLIDE,report,cameraPos(),cameraRight(),.068f,.83f,cover);
                } else if(rocketArenaOn()) {
                    audio.playAt(SND_EXPLOSION,from,cameraPos(),cameraRight(),.42f,1.65f);
                    audio.playAt(SND_AIR_RELEASE,from,cameraPos(),cameraRight(),.55f,1.25f);
                } else audio.playAt(sound,e.pos+Vec3(0,1.3f,0),cameraPos(),cameraRight(),.4f);
                if(def.kind!=2&&hit&&lineOfSight(from,to)) {if(target->id==pvpLocalId()){hfx.lastAttacker=bot->name;hfx.lastAttackerWeapon=def.name;}
                    if(pvpDamage(bot->id,target->id,def.damage*versusDamageMul(wi)*std::min(4,def.pellets)*weaponFalloff(def,nearest),false,e.pos,wi))bot->hits++;
                    // Flint-Knock shove on the victim (host owns both bodies here).
                    if(wi==W_FLINTKNOCK&&!pvpm.isProtected(target->id)) {
                        const Vec3 toT = target->pos - e.pos;
                        const Vec3 imp = flint::enemyKnockback(toT, flint::enemyScale(length(toT)));
                        if(target->id==pvpLocalId()) rpgLaunchLocal(imp, e.pos);
                        else for(auto& body:enemies) if(body.pvpBotId==target->id && body.alive) { flintKnockEnemy(body, toT, length(toT)); break; }
                    }}
                // Flint-Knock self-knock for bots: capped share (flint::BOT_SCALE)
                // so the kick reads without throwing their pathing off ledges.
                if(wi==W_FLINTKNOCK) {
                    const Vec3 aim = normalize(to - from);
                    e.vel = flint::selfKnockVelocity(e.vel, aim, grounded, flint::BOT_SCALE);
                }
            }
        }
        e.presentation.flags=(target?WP_AIM:0)|(w.reloading?WP_RELOAD:0)|(w.rl.empty?WP_EMPTY:0)|(w.cooldown>0?WP_FIRE:0);
        const float shotInterval=std::max(.001f,60.f/def.rpm);
        const float cooldownSpan=wi==W_TRIDENT&&w.burstLeft==0?std::max(.24f,shotInterval):shotInterval;
        e.presentation.actionU=(int)(1000*clampf((cooldownSpan-w.cooldown)/shotInterval,0,1));
        e.presentation.phase=w.reloading?w.rl.phase:RP_NONE;
        if(e.presentation.phase>0)e.presentation.phaseU=(int)(1000*clampf((w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]),0,1));
        e.presentation.shellCount=w.rl.shellN;
    }
}
