#include "game.h"
#include "skyfall.h"
#include "models.h"
#include "level_christmas.h"
#include "wooden_palace.h"
#include "extraction_animation.h"
#include "infection_animation.h"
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
constexpr int INFECTION_PARTICIPANTS=8;   // infection snapshots carry at most eight players
int soldierBotWeapon(int slot) {
    static const int weapons[]={W_M4,W_MP7,W_AK,W_SPAS,W_M24,W_DEAGLE,W_TRIAD,W_EXP_WHIRLWIND,W_HELION,W_EXP_JACKHAMMER,W_EXP_BLACKFIN,W_VIPER9};
    return weapons[slot%(int)(sizeof(weapons)/sizeof(weapons[0]))];
}
}
// The body of an infected bot, shared by the host and LAN clients (game_net.cpp). progress is the claw swing 0..1, or -1.
// now is the match time, for the ability clips.
void infectionBotPose(Enemy& e,const PvpPlayer& role,bool alpha,float progress,float now,float dt) {
    const int kind=role.infection.kind;const float spitAge=now-role.infection.spitAt;
    const auto& form=infectionClassDef(kind);
    e.zombie=true;e.creature=form.creature<0?XC_HUNTER:form.creature;e.operatorWeapon=-1;
    e.scale=alpha?INFECTION_ALPHA_SCALE:.92f;
    e.knightmareForm=kind==INFECTION_KNIGHTMARE;e.knightmareGlow=1;e.flightForm=kind==INFECTION_HARPY;
    e.swapperForm=kind==INFECTION_SWAPPER;e.leashForm=kind==INFECTION_LEASH;e.castAge=-10;e.castHold=false;
    e.teleportForm=kind==INFECTION_TELEPORTER;e.screamForm=kind==INFECTION_SCREAMER;e.mindForm=kind==INFECTION_MIND_CONTROLLER;
    e.mindAge=now-role.infection.mind.at;e.mindRemaining=role.infection.mind.until-now;
    const auto& rope=role.infection.grapple;
    const bool airborne=e.alive&&((e.flightForm&&(e.presentation.flags&WP_HARPY_AIR))||(e.knightmareForm&&rope.serial>0&&rope.life==role.life&&rope.until>now));
    e.flightPose+=((airborne?1.f:0.f)-e.flightPose)*(1-std::exp(-12.f*dt));
    if(e.swapperForm){e.scale=1;const auto& s=role.infection.swap;if(e.alive&&role.alive&&s.until>now)e.castAge=now-s.at;}
    if(e.leashForm&&e.alive&&role.alive){
        const auto& l=role.infection.leash;
        if(l.life==role.life&&l.phase!=ILP_NONE){
            e.castAge=now-l.at; // l.at stays at the start of the wind-up through flight and hold
        }
    }
    float contact=form.windup/form.duration;
    bool striking=e.alive&&progress>=0&&progress<1;
    const bool spit=e.alive&&!striking&&kind==INFECTION_SPITTER&&spitAge>=0&&spitAge<INFECTION_SPIT_WINDUP+.65f;
    if(spit){   // the timing a human Spitter shows on other screens
        contact=.6f;striking=true;
        progress=spitAge<INFECTION_SPIT_WINDUP?.6f*spitAge/INFECTION_SPIT_WINDUP:.6f+(spitAge-INFECTION_SPIT_WINDUP)/.65f*.4f;
    }
    const float screamAge=now-role.infection.screamAt;
    const bool scream=e.alive&&!striking&&e.screamForm&&role.infection.screamSerial>0&&screamAge>=0&&screamAge<1.25f;
    if(scream){contact=.6f;striking=true;progress=screamAge<.35f?.6f*screamAge/.35f:.6f+(screamAge-.35f)/.9f*.4f;}
    e.atkKind=scream?4:spit?3:striking?1:0;e.tele=striking&&progress<contact?progress/contact:0;e.atkT=e.tele>0?.1f:0;
    e.exRecover=striking&&progress>=contact?(1-progress)/std::max(.01f,1-contact)*.65f:0;e.exRecoverMax=.65f;
    if(e.flightForm||e.knightmareForm||e.swapperForm||e.leashForm||e.teleportForm||e.mindForm)infectionAnimateRemoteBody(e,dt);else extractionAnimate(e,dt);
}
// Indexed by matchset::Skill: EASY, NORMAL, HARD, EXPERT. --botbalancetest measures what a change does to a fight.
const BotSkillDef& botSkillDef(int skill) {
    static const BotSkillDef table[]={
        //react view steps hear mem  turn spring start floor settle track maxHit melee burst  pause       lead lag  strafe
        {.95f,50,2.5f,20,2.5f, 170, 7.0f, .15f,.062f,1.30f, .12f, .42f,.50f, 2,4,  .60f,1.15f, 0.f, .20f,.35f},
        {.62f,58,3.5f,27,3.5f, 250, 9.0f, .10f,.036f, .72f, .10f, .58f,.68f, 3,5,  .36f, .75f, .30f,.14f,.60f},
        {.47f,66,4.5f,34,4.5f, 330,11.5f, .07f,.023f, .47f, .08f, .70f,.82f, 3,7,  .24f, .52f, .55f,.10f,.80f},
        {.41f,74,5.5f,40,6.0f, 400,13.5f, .065f,.0185f,.40f, .06f, .78f,.90f, 4,9,  .17f, .38f, .75f,.075f,.90f}
    };
    return table[clampInt(skill,0,3)];
}
int Game::pvpBotSkill(int id) const {
    for(const auto& b:botRoster)if(b.id==id)return matchset::clampSkill(b.skill);
    return clampInt(difficulty,0,matchset::SKILL_COUNT-1);
}
bool Game::botSoldierMode() const {
    return !worldWarOn()&&!infectionOn()&&!pvpEvolutionOn()&&!rocketArenaOn()&&!skyfallOn()&&!christmasOn()&&!huntOn()&&!deathRaceOn()&&pvpm.mode!=PVP_KNIVES;
}
// A spot within a few steps that the threat cannot see.
bool Game::botFindCover(const Enemy& e,const Vec3& threat,Vec3& out) const {
    const Vec3 watching=threat+Vec3(0,1.5f,0);float best=1e9f;
    for(int i=0;i<16;i++) {
        const float a=(i+hashf(e.netId*31u+i))*PI/8,reach=i&1?4.5f:8.f;
        Vec3 at=e.pos+Vec3(std::sin(a)*reach,0,std::cos(a)*reach);
        at.y=groundHeightAt(at.x,at.z,.34f,e.pos.y,STEP_HEIGHT);
        if(std::fabs(at.y-e.pos.y)>1.2f||circleBlocked(at.x,at.z,at.y,.36f,1.82f,STEP_HEIGHT)||lineOfSight(watching,at+Vec3(0,1.3f,0)))continue;
        Vec3 node;if(nav.ready()&&(!nav.probe(at,node)||flat(at,node)>1.f||std::fabs(at.y-node.y)>.6f))continue;
        const float score=reach-.35f*flat(at,threat);   // near, and rather away from the threat
        if(score<best){best=score;out=at;}
    }
    return best<1e8f;
}
// Every bullet leaves the eye along the way the body points, drifts with the hand and flies like a player's:
// walls, limbs, a sidestep or another body in the way all count.
bool Game::botShoot(Enemy& e,PvpPlayer& bot,const PvpPlayer& target,const Vec3& muzzle,float speed) {
    const int wi=e.operatorWeapon;const auto& def=WEAPONS[wi];auto& mind=e.mind;auto& w=pvpBotWeapons[bot.id];
    const auto& skill=botSkillDef(pvpBotSkill(bot.id));
    const Vec3 eye=e.pos+Vec3(0,1.5f,0),chest=actorPoint(target.id,target.pos,AP_CHEST);
    const bool open=lineOfSight(eye,chest);                             // else only the head is over the cover
    const Vec3 mark=open?lerp(actorPoint(target.id,target.pos,AP_CENTRE),chest,mind.height*.7f):actorPoint(target.id,target.pos,AP_HEAD);
    const float distance=length(target.pos-e.pos),size=(open?1.f:1.35f)*(def.kind==0&&def.optic==2?.6f:1.f);
    const float error=size*botAimError(skill,mind,length(mind.trackedVel),speed,distance);
    const Vec3 believed=mind.tracked==target.id?mind.aimAt:target.pos;
    const float pitch=botPitchTo(eye,mark+(believed-target.pos))+mind.errY*error*.55f+(e.operatorPitch-botPitchTo(e.pos,believed));
    const Vec3 aim(-std::sin(e.yaw)*std::cos(pitch),std::sin(pitch),-std::cos(e.yaw)*std::cos(pitch));
    const Vec3 right=normalize(Vec3(-aim.z,0,aim.x)),up=cross(right,aim);
    const float spread=weaponShotSpread(w,wi,1,1,speed,0,0);
    struct Struck { int id;float damage,crown; };std::vector<Struck> struck;
    for(int i=0,n=std::max(1,def.pellets);i<n;i++) {
        const float turn=botRoll(mind,bot.id)*2*PI,wide=std::sqrt(botRoll(mind,bot.id))*spread;
        const Vec3 dir=normalize(aim+right*(std::cos(turn)*wide)+up*(std::sin(turn)*wide));
        float reach=def.range,t=0,mult=1;Vec3 normal;int victim=0;
        if(rayBallistic(eye,dir,reach,t,normal))reach=t;
        if(botRay(bot.id,eye,dir,reach,victim,t,mult)) {
            reach=t;const float damage=def.damage*versusDamageMul(wi)*weaponPartMul(def,mult)*weaponFalloff(def,t);
            auto at=std::find_if(struck.begin(),struck.end(),[&](const Struck& s){return s.id==victim;});
            if(at==struck.end()){struck.push_back({victim,0,0});at=struck.end()-1;}
            at->damage+=damage;if(mult>2)at->crown+=damage;
        }
        if(i<4)addTracer(muzzle,eye+dir*reach,0,wi);
    }
    bool landed=false;
    for(const auto& s:struck) {
        if(s.id==pvpLocalId()){hfx.lastAttacker=bot.name;hfx.lastAttackerWeapon=def.name;}
        const bool shielded=pvpm.isProtected(s.id);const auto* victim=pvpm.find(s.id);const Vec3 at=victim?victim->pos:target.pos;
        landed|=pvpDamage(bot.id,s.id,s.damage,s.crown*2>s.damage,e.pos,wi);
        // Flint-Knock shove on the victim (host owns both bodies here).
        if(wi==W_FLINTKNOCK&&!shielded) {
            const Vec3 toT=at-e.pos;
            if(s.id<matchset::BOT_ID_BASE)flintLaunchVictim(s.id,flint::enemyKnockback(toT,flint::enemyScale(length(toT))),e.pos);   // local or remote human
            else for(auto& body:enemies)if(body.pvpBotId==s.id&&body.alive){flintKnockEnemy(body,toT,length(toT));break;}
        }
    }
    return landed;
}
// Creates the Enemy body + weapon state for a bot whose PvpPlayer already exists. Used by the match start and by the in-game
// match settings (add bot / change team), so every PvP mode shares one code path.
void Game::spawnPvpBot(const matchset::BotSlot& slot) {
    if(christmasOn()){christmas.admit(slot.id,0,true);return;}
    const int id=slot.id,i=id-matchset::BOT_ID_BASE;
    auto* bot=pvpm.find(id);if(!bot)return;
    // Frostlight's infection arena is loaded without a walking grid, because people do not need one.
    if(infectionOn()&&mapIndex==snowInfectionMapId()&&!nav.ready())buildNavGrid();
    if(infectionOn()) {
        bot->infection.selected=infectionBotFirstForm(i);   // every later life picks another one
    }
    auto rs=pvpm.spawnNow(id,[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
    if(rs.spawn.index<0&&!infectionOn()){bot->present=false;return;}   // infection retries from its own tick
    Enemy e;e.pvpBotId=id;e.pvpBotLife=bot->life;e.pos=rs.spawn.index<0?bot->pos:rs.spawn.spawn.pos;e.yaw=rs.spawn.spawn.yaw;
    e.operatorId=i%SKIN_COUNT;e.operatorWeapon=rocketArenaOn()?RIOT_WEAPON:pvpEvolutionOn()?pvpm.evolutionWeapon(0):skyfallOn()?W_FLINTKNOCK:soldierBotWeapon(i);e.type=ET_RIFLEMAN;e.passive=true;e.targetId=-2;
    if(worldWarOn()){e.worldWarFaction=bot->team;e.operatorId=2;e.operatorWeapon=worldWarWeapon(e.worldWarFaction,i%WW2_SLOTS);}
    e.seed=(i+1)*.37f;e.speed=3.4f;e.maxHealth=e.health=100;e.netId=99010+i+bot->life*100;e.reaction=botSkillDef(slot.skill).reaction;e.mind.rolls=bot->life*977u;
    enemies.push_back(e);auto& w=pvpBotWeapons[id];w=WeaponState();w.mag=rocketArenaOn()?1:WEAPONS[e.operatorWeapon].magSize;
    w.reserve=botSoldierMode()||worldWarOn()?WEAPONS[e.operatorWeapon].startReserve:1000;
}
void Game::startPvpBots() {
    if(huntOn()||!pvpOn()||(net.active()&&!net.isHost())||!pvpm.rules)return;
    const auto* local=pvpm.find(pvpLocalId());
    const int localTeam=local?local->team:0;
    // A roster edited in the match settings survives restarts / map / mode changes; otherwise it is rebuilt from the menu's bot count.
    const int first=deathRaceOn()&&botRosterCustom?(int)botRoster.size():0;       // a race always fills its seats, edited bots included
    if(!botRosterCustom||deathRaceOn()) {
        if(!first)botRoster.clear();
        int count=clampInt(pvpBotCount,0,7);
        if(deathRaceOn())count=std::max(count,2-msHumanCount());                 // and needs a rival
        for(int i=first;i<count;i++) {
            matchset::BotSlot slot;slot.id=matchset::nextBotId(botRoster);if(slot.id<0)break;slot.team=pvpm.teamMode()?(localTeam+i+1)%2:(i+1)%2;
            slot.skill=clampInt(difficulty,0,matchset::SKILL_COUNT-1);botRoster.push_back(slot);
        }
    }
    int cap=matchset::botCap(matchApplied.maxPlayers,msHumanCount());
    if(infectionOn())cap=std::min(cap,std::max(0,INFECTION_PARTICIPANTS-msHumanCount()));
    if(deathRaceOn())cap=std::max(0,4-msHumanCount());                             // four seats
    if((int)botRoster.size()>cap)botRoster.resize(cap);
    if(!deathRaceOn())pvpBotCount=(int)botRoster.size();                           // there it stays the host's wish: people come and go
    for(const auto& slot:botRoster)pvpm.addPlayer(slot.id,slot.team,"BOT "+std::to_string(slot.id-matchset::BOT_ID_BASE+1));
    for(const auto& slot:botRoster)spawnPvpBot(slot);
}
void Game::updatePvpBots(float dt) {
    if(huntOn()||!pvpOn()||(net.active()&&!net.isHost())||!pvpm.rules)return;
    auto& ms=pvpm.ms;
    for(auto& e:enemies)if(e.pvpBotId) {
        auto* bot=pvpm.find(e.pvpBotId);if(!bot||!bot->present)continue;
        e.alive=bot->alive;e.health=bot->health;ms.setUse(bot->id,false);
        auto& w=pvpBotWeapons[bot->id];
        if(rocketArenaOn()&&e.operatorWeapon!=RIOT_WEAPON){e.operatorWeapon=RIOT_WEAPON;w=WeaponState();w.mag=1;w.reserve=32;}
        if(pvpEvolutionOn()&&e.operatorWeapon!=pvpm.evolutionGun(*bot)){
            e.operatorWeapon=pvpm.evolutionGun(*bot);w=WeaponState();
            w.mag=WEAPONS[e.operatorWeapon].magSize;w.reserve=1000;e.attackT=0;e.reaction=.45f;
        }
        if(infectionOn()) {
            // The body follows the role while alive; a corpse keeps the form it died in.
            if(e.alive?bot->team==INFECTION_INFECTED:e.zombie) {
                const float duration=std::max(.01f,infectionClassDef(bot->infection.kind).duration);
                e.attackT=std::max(0.f,e.attackT-dt);
                e.zKind=bot->id==pvpm.infection.first?ZK_SHAMBLER:ZK_RUNNER;
                infectionBotPose(e,*bot,bot->id==pvpm.infection.powers.alpha,e.attackT>0?1-e.attackT/duration:-1,pvpm.t,dt);
            } else if(e.zombie||e.operatorWeapon<0) {   // cured
                e.zombie=false;e.creature=-1;e.scale=1;e.knightmareForm=e.flightForm=e.swapperForm=e.leashForm=e.teleportForm=e.screamForm=e.mindForm=e.castHold=false;e.flightPose=0;e.mind.air=false;e.castAge=-10;e.tele=e.atkT=e.exRecover=0;e.atkKind=0;
                e.operatorWeapon=soldierBotWeapon(bot->id-matchset::BOT_ID_BASE);
                w=WeaponState();w.mag=WEAPONS[e.operatorWeapon].magSize;w.reserve=1000;
            }
            e.maxHealth=std::max(1.f,pvpm.infectionHealth(bot->id));
        }
        if(e.pvpBotLife!=bot->life&&e.mind.stowed>=0){if(e.operatorWeapon>=0)e.operatorWeapon=e.mind.stowed;e.mind.stowed=-1;}
        const bool soldier=botSoldierMode()||worldWarOn();                    // ordinary ammunition: what a player's class carries
        if(soldier&&e.pvpBotLife==bot->life&&!pvpBotWeapons[bot->id].reloading&&w.mag<=0&&w.reserve<=0) {
            // Dry: the sidearm, then the blade. World War II bots pick up another magazine instead.
            if(worldWarOn())w.reserve=WEAPONS[std::max(0,e.operatorWeapon)].magSize;
            else if(e.operatorWeapon>=0&&WEAPONS[e.operatorWeapon].kind!=1) {
                if(e.mind.stowed<0)e.mind.stowed=e.operatorWeapon;
                e.operatorWeapon=e.operatorWeapon==W_DEAGLE?W_KATANA:W_DEAGLE;
                w=WeaponState();w.mag=WEAPONS[e.operatorWeapon].magSize;w.reserve=WEAPONS[e.operatorWeapon].startReserve;e.attackT=0;e.reaction=std::max(e.reaction,.7f);
            }
        }
        const int wi=std::max(0,e.operatorWeapon);const auto& def=WEAPONS[wi];   // infected bots carry no gun (-1)
        if(e.pvpBotLife!=bot->life) {
            e.pvpBotLife=bot->life;e.launch=rpg::Launch();e.flyVel={};e.netId=99010+(bot->id-matchset::BOT_ID_BASE)+bot->life*100;e.pos=bot->pos;e.deathTime=0;e.deathLift=0;e.path.clear();e.pathIdx=0;e.vel={};
            e.yaw=0;w=WeaponState();w.mag=rocketArenaOn()?1:def.magSize;w.reserve=soldier?def.startReserve:1000;e.blindT=e.stunT=0;
            e.reaction=.3f+botSkillDef(pvpBotSkill(bot->id)).reaction;e.attackT=0;e.wanderT=0;
            e.mind=BotMind();e.mind.rolls=bot->life*977u;e.mind.impact=bot->impactSeq;
        }
        if(!e.alive||pvpm.over){e.vel={};weaponBurstCancel(w);continue;}
        // Shoved or blasted bot: fly the body first; no thinking, moving or firing until touchdown.
        if(e.launch.active) {
            rpgUpdateEnemyFlight(e,dt);
            bot->pos=e.pos;e.vel={};weaponBurstCancel(w);
            e.presentation.flags=WP_LAUNCHED;e.presentation.actionU=0;
            if(e.launch.active)continue;
        } else if(rpg::launchBusy(e.launch)||e.launch.roll!=0||e.launch.pitch!=0)
            rpgUpdateEnemyFlight(e,dt);   // after touchdown: ease the tumble back upright
        if(pvpm.mode==PVP_SND&&(!ms.roundLive||pvpm.isProtected(bot->id)))continue;
        // Nobody hunts, shoots or wanders during preparation: Patient Zero is not chosen yet.
        if(infectionOn()&&pvpm.infection.phase!=INFECTION_ACTIVE){e.vel={};weaponBurstCancel(w);bot->pos=e.pos;e.presentation.flags=0;continue;}
        // A decoy can distract a grounded bot; a body already in flight must
        // finish its collision/landing update before it can stop to investigate.
        if(pvpEvolutionOn()&&std::fabs(e.vel.y)<.001f&&e.pos.y<=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,0)+.08f&&evoDecoyBot(e,w,dt))continue;
        const PvpPlayer* target=nullptr;float nearest=1e9f;
        const bool infected=infectionOn()&&e.zombie;
        const auto& skill=botSkillDef(pvpBotSkill(bot->id));auto& mind=e.mind;
        const Vec3 eye=e.pos+Vec3(0,1.5f,0);
        mind.flinch=std::max(0.f,mind.flinch-dt);mind.dazzle=std::max(0.f,mind.dazzle-dt);
        mind.coverT=std::max(0.f,mind.coverT-dt);mind.coverWait=std::max(0.f,mind.coverWait-dt);
        if(bot->impactSeq!=mind.impact)mind.flinch=.35f;
        if(e.stunT>0) {                                                       // shock grenade: the hands and legs give out for a moment
            e.stunT-=dt;weaponBurstCancel(w);mind.settle=0;aiAccelerate(e,{},dt);bot->pos=e.pos;e.presentation.flags=0;continue;
        }
        const bool blind=e.blindT>0;if(blind){mind.dazzle=1.2f;mind.settle=0;}
        // Sight needs the view cone and follows the target's stance: chest or head showing. A touching body is always felt.
        auto inSight=[&](const PvpPlayer& p) {
            if(blind&&length(p.pos-e.pos)>1.5f)return false;
            const float half=skill.viewHalf+(p.id==mind.target?20.f:0.f);   // someone already being fought is harder to lose
            if(length(p.pos-e.pos)>1.5f&&std::fabs(botWrap(botYawTo(e.pos,p.pos)-e.yaw))>deg2rad(half))return false;
            return lineOfSight(eye,actorPoint(p.id,p.pos,AP_CHEST))||lineOfSight(eye,actorPoint(p.id,p.pos,AP_HEAD));
        };
        auto suppressed=[&](int id) {
            if(id==pvpLocalId()){const auto& gun=weapons[curWeapon];return curWeapon==W_SPECTRE||(gun.armoryConfigured?armory::resolve(gun.configuration).suppressed:gun.suppressor);}
            const auto* peer=net.findById(id);
            return peer&&(peer->weapon==W_SPECTRE||(peer->armoryConfigured?armory::resolve(peer->armoryConfig).suppressed:(peer->attach&4)!=0));
        };
        auto sneaking=[&](int id) {
            if(id==pvpLocalId())return player.crouched;
            const auto* peer=net.findById(id);return peer&&(peer->presentation.flags&WP_CROUCH)!=0;
        };
        // A sound only tells a bot where to look. It still has to turn, see and react.
        auto hears=[&](const PvpPlayer& p,float d) {
            const float age=pvpm.t-p.firedAt;
            if(age>=0&&age<.25f&&d<skill.hearing) {
                const bool quiet=pvpm.mode==PVP_KNIVES||(infectionOn()&&p.team==INFECTION_INFECTED)||suppressed(p.id);
                if(d<skill.hearing*(quiet?.3f:1.f))return true;
            }
            return d<skill.footsteps&&!sneaking(p.id)&&lineOfSight(eye,p.pos+Vec3(0,1,0));
        };
        if(mind.lost&&!infectionHeartActor(mind.lost))if(const auto* p=pvpm.find(mind.lost);!p||!p->alive){mind.lost=mind.target=0;mind.memory=std::min(mind.memory,.01f);}
        // Mates already on somebody make that enemy less attractive, so a team does not gang up on one player.
        auto crowd=[&](int id){int n=0;for(const auto& o:enemies)if(o.pvpBotId&&o.pvpBotId!=bot->id&&o.alive&&o.mind.target==id)++n;return n;};
        const PvpPlayer* held=nullptr;const PvpPlayer* spotted=nullptr;float bestScore=1e9f;
        for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.id!=bot->id&&!pvpm.sameSide(*bot,p)) {
            if(infectionOn()&&(!p.connected||(!infected&&infectionShapeDeceives(bot->id,p.id))))continue;
            const float d=length(p.pos-e.pos);
            if(infected){if(d<nearest){nearest=d;target=&p;}continue;}   // the infected walk by scent, but strike by sight
            if(!inSight(p)) {
                if(mind.noiseT<0&&!mind.target&&hears(p,d)) {
                    const float blur=d*.12f;   // direction is clear, the exact spot is not
                    mind.noise=p.pos+Vec3(botRange(mind,bot->id,-blur,blur),0,botRange(mind,bot->id,-blur,blur));mind.noiseT=skill.reaction*.5f;
                }
                continue;
            }
            if(p.id==mind.target)held=&p;
            const float score=d*(p.id==mind.target?.6f:1.f)*(1+.35f*crowd(p.id));
            if(score<bestScore){bestScore=score;spotted=&p;}
        }
        PvpPlayer decoy;int decoyOwner=0; // a thrown heart draws the infected harder than a person at the same distance
        if(infected)for(const auto& p:pvpm.pl)if(p.infection.heart.human(pvpm.t)) {
            float heading;const Vec3 at=infectionHeartFeet(p.infection.heart,heading);
            const float d=length(at-e.pos),pull=d*(mind.target==INFECTION_HEART_ID+p.id?.35f:.55f); // and it does not let go easily
            if(d>45||pull>=nearest)continue;
            nearest=pull;decoyOwner=p.id;decoy.id=INFECTION_HEART_ID+p.id;decoy.pos=at;decoy.team=INFECTION_SURVIVOR;
        }
        if(decoyOwner){target=&decoy;nearest=length(decoy.pos-e.pos);}
        if(infected) {
            if(!target||!inSight(*target)){botLoseSight(mind);mind.candidate=0;}
            else botNotice(mind,target->id,bot->id,skill,dt);
            mind.memory=mind.target?skill.memory:std::max(0.f,mind.memory-dt);
        } else {
            if(!held){if(mind.target)mind.pushT=botRange(mind,bot->id,.1f,1.f)+skill.reaction;botLoseSight(mind);}
            mind.pushT=std::max(0.f,mind.pushT-dt);
            if(!spotted||spotted==held) {
                // A glimpse that got away is worth a look, like a sound.
                if(!spotted&&mind.candidate&&mind.noiseT<0)if(const auto* p=pvpm.find(mind.candidate);p&&p->alive){mind.noise=p->pos;mind.noiseT=skill.reaction*.4f;}
                mind.candidate=0;
            }
            // The edge of the view and distance slow recognition down.
            const float slow=spotted?.9f+.5f*std::fabs(botWrap(botYawTo(e.pos,spotted->pos)-e.yaw))/deg2rad(skill.viewHalf)+std::min(.5f,length(spotted->pos-e.pos)/90):1.f;
            target=spotted&&botNotice(mind,spotted->id,bot->id,skill,dt,slow)?spotted:held;
            if(target){nearest=length(target->pos-e.pos);mind.memory=skill.memory;mind.seen=target->pos;mind.noiseT=-1;}
            else {
                if(bot->impactSeq!=mind.impact&&flat(bot->impactSource,e.pos)>1){mind.noise=bot->impactSource;if(mind.noiseT<0)mind.noiseT=skill.reaction*.5f;}
                if(mind.noiseT>=0&&(mind.noiseT-=dt)<=0){mind.seen=mind.noise;mind.memory=std::max(mind.memory,std::min(2.5f,skill.memory));mind.noiseT=-1;}
                if(mind.memory>0) {
                    if(flat(e.pos,mind.seen)<2&&std::fabs(e.pos.y-mind.seen.y)<1.5f)mind.memory=std::min(mind.memory,1.3f);   // time for a full turn
                    if((mind.memory-=dt)<=0){mind.memory=0;e.path.clear();}   // nobody there: back to the ordinary route
                }
            }
            mind.impact=bot->impactSeq;
        }
        // Survivor bots stay with the nearest human survivor instead of wandering off alone.
        bool follow=false;
        if(infectionOn()&&!infected&&!target) {
            float best=1e9f;
            for(const auto& p:pvpm.pl)if(p.present&&p.alive&&p.connected&&p.team==INFECTION_SURVIVOR&&p.id<matchset::BOT_ID_BASE) {
                const float d=length(p.pos-e.pos);
                if(d<best){best=d;e.pathGoal=p.pos;follow=true;}
            }
        }
        const bool searching=!infected&&!target&&mind.memory>0;
        Vec3 goal=target?target->pos:searching&&!follow?mind.seen:e.pathGoal;
        // A distant infected is no reason to leave the Bell alone; one close by is.
        const bool ringing=infectionOn()&&!infected&&(!target||nearest>(pvpm.infection.bell.ringer==bot->id?5:14))&&infectionBellBot(*bot,e.pos,goal);
        if(ringing)follow=false;
        bool objective=follow||ringing,ballObjective=false,ballShotReady=false,busy=false;   // busy: planting or defusing
        if(skyfallOn()){goal=sky::botGoal(e.pos,target?target->pos:mind.seen,target||searching,pvpm.skyfallRadius(),bot->id);objective=true;}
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
        // Bots get the same brief radar information as humans. Between pulses
        // they resume their ordinary search rather than tracking through walls.
        if(!target&&pvpEvolutionOn()&&pvpm.evolutionPulseActive()) {
            if(const auto* leader=pvpm.find(pvpm.evolutionLeader()))if(leader->id!=bot->id){goal=leader->pos;objective=true;}
        }
        if(pvpEvolutionOn()&&evoFunBotGoal(*bot,target!=nullptr,nearest,goal))objective=true;   // mystery box, golden katana
        if(trainOn()){goal=trainBotGoal(bot->id,e.pos);objective=true;}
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
        } else if(pvpm.mode==PVP_SND) {
            auto sites=modeBombSites(*pvpm.rules);
            if(!sites.empty()) {
                bool attack=bot->team==ms.attackers;
                if(ms.planted)goal=ms.bombPos;
                else if(attack&&ms.carrier<0)goal=ms.bombPos;
                else if(attack&&ms.carrier==bot->id)goal=sites[bot->id%sites.size()];
                else goal=sites[(bot->id/2)%sites.size()];
                objective=true;
                busy=flat(e.pos,goal)<2.2f&&std::fabs(e.pos.y-goal.y)<1.3f&&(!target||nearest>10);
                ms.setUse(bot->id,busy);
            }
        }
        if(pvpm.mode==PVP_CASTEL&&mapIndex==woodenPalaceMapId())goal=castleRoute(e.pos,goal,bot->id);
        if(!target&&!objective&&!searching&&(e.path.empty()||flat(e.pos,e.pathGoal)<1.5f)) {
            // Sweep authored spawn routes rather than knowing an unseen player's position.
            const auto& spawns=pvpm.rules->ffa;
            if(!spawns.empty())goal=spawns[(bot->id+(int)(pvpm.t/12))%spawns.size()].pos;
        }
        const bool roomToFight=!knockoutOn()&&!skyfallOn()&&!infected&&!follow&&!busy&&pvpm.mode!=PVP_CASTEL&&!trainOn();
        const bool rifleman=def.kind!=1&&roomToFight&&pvpm.mode!=PVP_KNIVES;
        // Hurt, or caught with an empty gun: break contact for a few seconds, reload and recover, then come back.
        if(rifleman&&mind.coverWait<=0&&mind.memory>0&&(bot->health<38||(w.reloading&&target&&nearest<30))) {
            const bool wise=botRoll(mind,bot->id)<.35f+.6f*skill.strafe&&botFindCover(e,target?target->pos:mind.seen,mind.cover);
            mind.coverT=wise?botRange(mind,bot->id,2.5f,4.5f):0;mind.coverWait=wise?11.f:2.5f;
        }
        if(mind.coverT>0&&(target?nearest<5&&bot->health>50:flat(e.pos,mind.cover)<1.f&&bot->health>75&&!w.reloading))mind.coverT=0;
        const bool hiding=mind.coverT>0&&rifleman;
        if(hiding){goal=mind.cover;objective=true;}
        if(mind.pushT>0&&searching&&!objective)goal=e.pos;                    // listens for a moment before going after somebody
        float speed=def.kind==1?6.2f:knockoutOn()?5.4f:hiding?5.f:target?3.4f:4.5f;
        if(pvpEvolutionOn())speed*=evoFunSpeed(bot->id)*(evoFunGrip(bot->id)<1?.8f:1.f);
        speed*=rocketRiotMoveScale();
        if(infectionOn())speed=(infected?(infectionClassDef(bot->infection.kind).speed>1.5f?4.2f:4.9f):speed)*pvpm.infectionSpeed(bot->id);   // zero while stunned
        // Each gun has its distance: a shotgun walks in, a sniper stays back.
        const float ideal=def.kind==2?16.f:def.pellets>1?6.f:def.optic==2?26.f:wi==W_MP7||wi==W_DEAGLE?11.f:15.f;
        if(target&&nearest<ideal*.5f&&!objective&&def.kind!=1&&!infected) {
            Vec3 away=e.pos-target->pos;away.y=0;
            if(length2(away)>.01f)goal=e.pos+normalize(away)*3;
        }
        bool shouldMove=!target||objective||nearest>ideal||nearest<ideal*.5f||def.kind==1;
        if(infected)shouldMove=target!=nullptr;
        if(follow)shouldMove=flat(e.pos,goal)>3.5f;
        // Pickup/interaction radii are smaller than a combat stopping distance.
        // In particular a dropped bomb needs <1.5 m, so stopping at 1.6 m stalls it.
        float stop=def.kind==1?1.4f:objective?1.1f:1.6f;
        if((pvpm.mode==PVP_SND||pvpm.mode==PVP_CASTEL)&&objective)stop=.85f;
        if(infected)stop=1.2f;
        if(follow)stop=3.5f;
        // In a gunfight a player sidesteps, stops to aim, changes direction. Bots do so while they are near enough or hold their ground.
        Vec3 sidestep;bool dodging=false;
        if(target&&rifleman&&!hiding&&!ballObjective&&(!shouldMove||(objective&&flat(e.pos,goal)<=std::max(stop,1.6f))||(!objective&&nearest<ideal*1.6f&&nearest>=ideal*.5f))) {
            if((mind.strafeT-=dt)<=0) {
                mind.strafeT=botRange(mind,bot->id,.35f,1.1f);
                mind.strafeDir=botRoll(mind,bot->id)<skill.strafe?(botRoll(mind,bot->id)<.5f?-1.f:1.f):0;
            }
            Vec3 toward=target->pos-e.pos;toward.y=0;toward=length2(toward)>.01f?normalize(toward):Vec3(0,0,1);
            sidestep=(Vec3(-toward.z,0,toward.x)*mind.strafeDir+toward*(nearest>ideal?.35f:0.f))*(2.4f+1.6f*skill.strafe);
            if(pvpEvolutionOn())sidestep=sidestep*evoFunSpeed(bot->id);
            sidestep=sidestep*rocketRiotMoveScale();
            // Never sidestep off a ledge or into a wall.
            const Vec3 ahead=e.pos+(length2(sidestep)>.01f?normalize(sidestep)*.7f:Vec3());
            if(std::fabs(groundHeightAt(ahead.x,ahead.z,.34f,e.pos.y,STEP_HEIGHT)-e.pos.y)>.7f||circleBlocked(ahead.x,ahead.z,e.pos.y,.36f,1.82f,STEP_HEIGHT)) {
                sidestep={};mind.strafeDir=-mind.strafeDir;mind.strafeT=std::min(mind.strafeT,.4f);
            }
            dodging=true;
        }
        if(blind)speed*=.35f;                                                 // stumbles about while flashed
        const float floorBefore=(pvpEvolutionOn()||rocketArenaOn())?groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,0):e.pos.y;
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
        if(lift==0&&pvpEvolutionOn())lift=evoFunBotLift(*bot,grounded,shouldMove,dt);
        if(lift>0)e.vel.y=lift;
        const bool flying=(pvpEvolutionOn()||rocketArenaOn())&&(std::fabs(e.vel.y)>.001f||((evoChaos.enabled||rocketArenaOn())&&e.pos.y>floorBefore+.1f));
        if(infected&&infectionBotAir(e,*bot,target,dt)) {
            // Carried by its hook or in the middle of a leap.
        }else if(flying){
            // Do not ask the walking navigator to snap a flying body to its
            // current floor. Capsule sweeps retain wall and ceiling collision.
            Vec3 wish=goal-e.pos;wish.y=0;if(length2(wish)>.01f)wish=normalize(wish)*speed;
            if(rocketRiotEventActive(RIOT_EVENT_REVERSE_CONTROLS))wish=wish*-1.f;
            const float blend=std::min(1.f,dt*2.f);e.vel.x=lerpf(e.vel.x,shouldMove?wish.x:0,blend);e.vel.z=lerpf(e.vel.z,shouldMove?wish.z:0,blend);
            moveCircle(e.pos,.34f,Vec3(e.vel.x*dt,0,e.vel.z*dt),1.82f,AIR_STEP_HEIGHT);clampToWorld(e.pos);
            e.vel.y=std::max(rocketRiotEventActive(RIOT_EVENT_LOW_GRAVITY)?-8.5f:-40.f,e.vel.y-20.f*evoFunGravity(bot->id)*rocketRiotGravityScale()*dt);
            float y=e.pos.y+e.vel.y*dt;
            const float ceiling=ceilingHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y+.05f);
            if(e.vel.y>0&&y+1.82f>ceiling){y=std::max(e.pos.y,ceiling-1.82f);e.vel.y=0;}
            const float floor=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,AIR_STEP_HEIGHT);
            if(e.vel.y<=0&&y<=floor){const float impact=-e.vel.y;y=floor;e.vel.y=0;if(impact>FALL_SAFE_SPEED&&!rocketArenaOn()&&!evoFunSoftLanding(bot->id))pvpDamage(bot->id,bot->id,fallDamage(impact),false,e.pos,-1);}
            e.pos.y=y;
        }else{
            if(shouldMove&&(flat(e.pos,goal)>stop||std::fabs(e.pos.y-goal.y)>1.3f)) {
                if(rocketRiotEventActive(RIOT_EVENT_REVERSE_CONTROLS)) {
                    Vec3 wish=e.pos-goal;wish.y=0;
                    aiAccelerate(e,length2(wish)>.001f?normalize(wish)*speed:Vec3(),dt);
                } else if(dodging)aiAccelerate(e,sidestep,dt);
                else aiMoveTo(e,goal,speed,dt,stop);
            } else aiAccelerate(e,dodging?sidestep:Vec3(),dt);
            const Vec3 quake=rocketRiotQuakeVelocity();
            if(length2(quake)>0){moveCircle(e.pos,.34f,quake*dt,1.82f,STEP_HEIGHT);clampToWorld(e.pos);}
            const float floor=groundHeightAt(e.pos.x,e.pos.z,.34f,e.pos.y,STEP_HEIGHT);
            // Walking off a balcony starts a fall rather than snapping the bot
            // down several metres; airborne movement retains capsule sweeps.
            if(rocketArenaOn()&&e.pos.y>floor+STEP_HEIGHT)e.vel.y=-.01f;else e.pos.y=floor;
        }
        if(infectionOn()&&!infected)infectionLeashPull(bot->id,e.pos,e.vel,dt); // a chained bot is hauled like a player
        bot->pos=e.pos;
        // Look at the enemy, else at the last place one was seen or heard, else where we walk, else around.
        const float ownSpeed=std::sqrt(e.vel.x*e.vel.x+e.vel.z*e.vel.z);
        const bool tracking=target&&target->id==mind.target;       // the ball is a target too, but never an enemy
        if(tracking) {
            if(mind.tracked!=target->id){mind.tracked=target->id;mind.trackedVel={};mind.trackedPos=mind.aimAt=target->pos;}
            else if(dt>1e-4f) {
                const Vec3 v=(target->pos-mind.trackedPos)/dt;mind.trackedPos=target->pos;
                if(length2(v)<400)mind.trackedVel=lerp(mind.trackedVel,v,std::min(1.f,dt*6));   // faster is a teleport
                mind.aimAt=lerp(mind.aimAt,target->pos+mind.trackedVel*skill.lag,1-std::exp(-dt/skill.lag));
            }
        } else mind.tracked=0;
        botDrift(mind,bot->id,dt);
        // Several bots on one enemy get in each other's way.
        const float aimError=botAimError(skill,mind,length(mind.trackedVel),ownSpeed,target?nearest:0)*(target?1+.15f*crowd(target->id):1.f);
        float desiredYaw=e.yaw,desiredPitch=0;
        if(target&&(!infected||tracking||nearest<4)){
            const Vec3 at=tracking?mind.aimAt:target->pos;const bool gun=tracking&&!infected&&def.kind==0;
            mind.scanYaw=botYawTo(e.pos,at);desiredPitch=botPitchTo(e.pos,at);
            desiredYaw=mind.scanYaw+(gun?clampf(mind.errX*aimError*(def.optic==2?.85f:1.f),-.4f,.4f):0.f);
        }
        else if(!infected&&spotted&&mind.candidate==spotted->id&&mind.notice<skill.reaction*.4f){   // something moved there: turn while recognising it
            desiredYaw=mind.scanYaw=botYawTo(e.pos,spotted->pos);desiredPitch=botPitchTo(e.pos,spotted->pos);
        }
        else if(searching&&flat(e.pos,mind.seen)>1){desiredYaw=mind.scanYaw=botYawTo(e.pos,mind.seen);desiredPitch=botPitchTo(e.pos,mind.seen);}
        else if(ownSpeed>.6f)desiredYaw=mind.scanYaw=std::atan2(-e.vel.x,-e.vel.z);
        else {
            if((mind.scanT-=dt)<=0){mind.scanT=botRange(mind,bot->id,1.2f,3.f);mind.scanYaw=e.yaw+botRange(mind,bot->id,-1.9f,1.9f);}
            desiredYaw=mind.scanYaw;
        }
        const float yawOff=std::fabs(botTurn(e.yaw,mind.turnVel,desiredYaw,skill,dt));
        const float pitchStep=deg2rad(skill.turn)*.7f*dt;
        e.operatorPitch+=clampf(desiredPitch-e.operatorPitch,-pitchStep,pitchStep);
        const float tolerance=std::min(.5f,botAimTolerance(nearest)+(target?.7f*aimError:0.f));   // a hand that wanders does not know it is off
        const bool facing=target&&yawOff<.6f;                      // enough for a claw or a blade
        const bool aimed=target&&yawOff<tolerance&&std::fabs(desiredPitch-e.operatorPitch)<tolerance+.15f;
        if(tracking&&aimed)mind.settle+=dt;
        w.cooldown=std::max(0.f,w.cooldown-dt);
        if(!target){weaponBurstCancel(w);mind.burst=mind.kick=0;}
        if(rocketArenaOn())w.reserve=32;
        else if(pvpEvolutionOn()&&def.kind==2)w.reserve=weaponMaxReserve(w,wi);
        const bool instantRiot=rocketRiotEventActive(RIOT_EVENT_INSTANT_RELOAD);
        if(instantRiot) {
            if(w.reloading)reloadAdvance(w,wi,w.rl.total+1.f);
            w.mag=1;w.cooldown=std::min(w.cooldown,rocketRiotFireInterval());
        }
        if(w.reloading)reloadAdvance(w,wi,dt*(rocketArenaOn()?w.rl.total/std::max(.001f,rocketRiotReloadTime()):std::min(1.5f,evolutionChaosReloadMul()*evoFunReloadMul(bot->id)/(pvpEvolutionOn()?pvpm.evolutionReloadScale(bot->id):1.f))));
        if(rocketArenaOn()&&w.mag<=0&&!w.reloading)reloadStart(w,wi);
        // Tops the magazine up in a quiet moment, like any player.
        if(!target&&def.kind!=1&&!infected&&!w.reloading&&w.reserve>0&&w.mag<def.magSize*(mind.memory>0?.35f:.75f)&&pvpm.mode!=PVP_KNIVES&&!rocketArenaOn()) {
            reloadStart(w,wi);audio.playAt(SND_MAG_OUT,e.pos,cameraPos(),cameraRight(),.25f);
        }
        if(rocketArenaOn())w.mag=std::min(w.mag,1);
        e.reaction=std::max(0.f,e.reaction-dt);
        if(infected) {
            // Same host authority as a human infected: pvpDamage checks contact, cover,
            // protection and cadence, and applies the form's claw damage.
            const auto& form=infectionClassDef(bot->infection.kind);
            mind.spitT=std::max(0.f,mind.spitT-dt);
            if(bot->infection.kind==INFECTION_SPITTER&&tracking&&aimed&&nearest>4&&nearest<26&&e.reaction<=0&&e.attackT<=0&&
                mind.spitT<=0&&pvpm.t>=bot->infection.nextSpit) {
                // Thrown at the feet, where a near miss still leaves a pool.
                const float flight=INFECTION_SPIT_WINDUP+nearest/INFECTION_SPIT_SPEED,spread=std::min(3.f,aimError*nearest);
                Vec3 at=target->pos+Vec3(mind.trackedVel.x,0,mind.trackedVel.z)*(flight*skill.lead);
                at+=Vec3(botGauss(mind,bot->id)*spread,.1f,botGauss(mind,bot->id)*spread);
                const bool thrown=infectionLaunchSpit(bot->id,pvpm.epoch,bot->life,bot->infection.spitRequest+1,&at);
                if(thrown)e.reaction=.5f;
                mind.spitT=thrown?INFECTION_SPIT_RECHARGE+botRange(mind,bot->id,skill.pauseMin,skill.pauseMax)*2:.5f;
            }
            // A claw needs its windup, exactly as for a human infected: step back in time and it hits air.
            if(mind.strikeAt>0&&pvpm.t>=mind.strikeAt) {
                mind.strikeAt=0;
                if(!tracking||!facing||nearest>2.9f||botRoll(mind,bot->id)>=skill.meleeHit||
                    !(decoyOwner?infectionHeartStruck(decoyOwner,bot->id):pvpDamage(bot->id,target->id,1,false,e.pos,-2)))
                    bot->infection.nextStrike=std::max(bot->infection.nextStrike,pvpm.t+form.cooldown-form.windup);
            }
            if(tracking&&facing&&nearest<2.6f&&std::fabs(target->pos.y-e.pos.y)<1.6f&&e.reaction<=0&&mind.strikeAt<=0&&pvpm.t+form.windup>=bot->infection.nextStrike) {
                mind.strikeAt=pvpm.t+form.windup;e.attackT=form.duration;e.reaction=form.cooldown+botRange(mind,bot->id,skill.pauseMin,skill.pauseMax)*.4f;
                pvpm.noteFire(bot->id,false,false);
                audio.playAt(SND_KNIFE,e.pos,cameraPos(),cameraRight(),.5f);
            }
            e.presentation.flags=(e.attackT>0?WP_MELEE:0)|(mind.air&&bot->infection.kind==INFECTION_HARPY?WP_HARPY_AIR:0);
            e.presentation.actionU=(int)(1000*clampf(1-e.attackT/std::max(.01f,form.duration),0,1));
            continue;
        }
        if(pvpm.mode==PVP_KNIVES){                         // knife duel: bots carry the same three blades and regenerate them like players
            w.mag=std::min(w.mag,KNIFE_MAX_COUNT);
            if(w.mag<KNIFE_MAX_COUNT){w.reloadTimer+=dt;if(w.reloadTimer>=KNIFE_REGEN_SECONDS){w.reloadTimer=0;w.mag++;}}
            if(e.attackT>0)e.attackT=std::max(0.f,e.attackT-dt);
            if(aimed&&nearest<34&&e.reaction<=0&&w.cooldown<=0&&w.mag>0&&e.attackT<=0){
                pvpm.noteFire(bot->id,false,false);w.mag--;w.cooldown=1.0f+.9f*botRoll(mind,bot->id);
                e.attackT=.4f;knifeBotThrow(bot->id,e.pos,target->id,botGauss(mind,bot->id)*aimError*nearest);
                e.reaction=botRange(mind,bot->id,skill.pauseMin,skill.pauseMax)*.5f;
            }
            e.presentation.flags=(target?WP_AIM:0)|(e.attackT>0?WP_THROW:0);
            e.presentation.actionU=(int)(1000*clampf(1-e.attackT/.4f,0,1));
            continue;
        }
        if(skyfallOn()) {
            e.attackT=std::max(0.f,e.attackT-dt);
            if(facing&&nearest<2.4f&&e.reaction<=0&&e.attackT<=0&&!pvpm.isProtected(target->id)) {
                pvpm.noteFire(bot->id,false,false);e.attackT=.55f;w.cooldown=std::max(w.cooldown,.5f);
                audio.playAt(SND_BASH_HIT,e.pos,cameraPos(),cameraRight(),.5f);
                e.reaction=.55f+botRange(mind,bot->id,skill.pauseMin,skill.pauseMax)*.5f;
                if(botRoll(mind,bot->id)<skill.meleeHit)pvpDamage(bot->id,target->id,1,false,e.pos,-2);   // skyfallShove follows an accepted hit
            }
            if(e.attackT>0) {
                e.presentation.flags=WP_MELEE;e.presentation.actionU=(int)(1000*(1-e.attackT/.55f));
                continue;
            }
        }
        if(pvpEvolutionOn()) {
            const float size=bot->alive?evoFunBodyScale(bot->id):1.f;e.scale*=size/e.funScale;e.funScale=size;e.headScale=bot->alive?evoFunHeadScale(bot->id):1.f;
            if(evoFunFx(bot->id,EFX_AMMO)&&!w.reloading)w.mag=std::max(w.mag,2);
            if(evoFunBotSlap(e,*bot,tracking?target:nullptr,nearest,facing,skill.meleeHit,dt))continue;
        }
        if(def.kind==1){
            if(e.attackT>0){
                float before=e.attackT;e.attackT=std::max(0.f,e.attackT-dt);
                if(before>.25f&&e.attackT<=.25f&&facing&&nearest<3.1f&&botRoll(mind,bot->id)<skill.meleeHit&&lineOfSight(e.pos+Vec3(0,1.2f,0),actorPoint(target->id,target->pos,AP_CENTRE)))
                    pvpDamage(bot->id,target->id,85,false,e.pos,wi);
            }
            if(facing&&nearest<3.1f&&e.reaction<=0&&w.cooldown<=0){
                pvpm.noteFire(bot->id,false,false);e.attackT=.5f;w.cooldown=.7f;
                e.reaction=.5f+botRange(mind,bot->id,skill.pauseMin,skill.pauseMax)*.5f;
                audio.playAt(SND_KNIFE,e.pos,cameraPos(),cameraRight(),.5f);
            }
            e.presentation.flags=e.attackT>0?WP_MELEE:0;e.presentation.actionU=(int)(1000*(1-e.attackT/.5f));
            continue;
        }
        const bool scopedIn=def.kind!=0||def.optic!=2||mind.settle>.45f+.35f*skill.settle;   // a sniper needs a moment on the scope
        if(aimed&&scopedIn&&(!ballObjective||ballShotReady)&&nearest<def.range&&e.reaction<=0&&w.cooldown<=0&&!w.reloading) {
            if(w.mag<=0){if(w.reserve>0)reloadStart(w,wi);audio.playAt(SND_MAG_OUT,e.pos,cameraPos(),cameraRight(),.25f);}
            else if(!isChargeWeapon(wi)||(w.charge+=dt)>=CHARGE_FULL_TIME) {
                w.charge=0;
                pvpm.noteFire(bot->id,false,false);if(!soldier||!matchApplied.infiniteAmmo)w.mag--;w.cooldown=weaponShotCooldown(w,wi,def.rpm);
                if(rocketArenaOn()){w.cooldown=rocketRiotFireInterval();if(instantRiot)w.mag=1;}
                if(!isBurstWeapon(wi))w.cooldown=std::max(.12f,w.cooldown);
                e.muzzleFlash=.075f;e.presentation.shot++;
                const bool scoped=def.kind==0&&def.optic==2;
                const float pause=botRange(mind,bot->id,skill.pauseMin,skill.pauseMax);
                const Vec3 from=enemyMuzzleWorld(e,gameTime);
                if(def.kind!=2&&botShoot(e,*bot,*target,from,ownSpeed))bot->hits++;
                if(w.burstLeft>0)e.reaction=0;                     // the weapon's own burst is one trigger pull
                else if(!def.automatic) {                          // recover from the kick, find the mark again, pull
                    e.reaction=pause*(def.kind==2?1.6f:.6f)+(scoped?skill.reaction:0);mind.kick=0;mind.settle*=.6f;mind.height=botRoll(mind,bot->id);
                } else {
                    if(mind.burst<=0)mind.burst=skill.burstMin+(int)(botRoll(mind,bot->id)*(skill.burstMax-skill.burstMin+.99f));
                    mind.kick++;
                    if(--mind.burst<=0){e.reaction=pause;mind.kick=0;mind.height=botRoll(mind,bot->id);}
                }
                Vec3 to=(tracking?mind.aimAt+mind.trackedVel*(std::min(1.2f,nearest/40)*skill.lead):target->pos)+Vec3(0,1.2f,0);
                const Vec3 across=normalize(Vec3(to.z-from.z,0,from.x-to.x)+Vec3(1e-4f,0,0));
                // Explosives land where the aim was; the blast decides.
                const Vec3 off=across*(botGauss(mind,bot->id)*std::min(5.f,aimError*nearest*(rocketArenaOn()?1.8f:1.f)));
                to+=off;
                if(def.kind==2){
                    Vec3 mouth=from;Grenade round;round.sourceWeapon=wi;round.pos=from;round.origin=from;round.impact=true;round.armDist=LAUNCHER_ARM_DIST;
                    round.radius=7.2f;round.dmg=pvpEvolutionOn()?756.f:378.f;round.selfDmg=225*(58.f/165.f);round.fuse=4;
                    round.throwOwner=bot->id;round.throwTeam=bot->team;
                    if(rocketArenaOn()){
                        to=ballObjective?ballAim+across*(botGauss(mind,bot->id)*skill.aimFloor*nearest):to-Vec3(0,.95f,0);
                        const Vec3 eye=e.pos+Vec3(0,1.5f,0),offset=from-eye;const float span=length(offset);float wall;Vec3 normal;
                        if(span>.001f&&rayWorld(eye,offset/span,span+.06f,wall,normal))mouth=eye+offset/span*std::max(0.f,wall-.08f);
                        round.pos=round.origin=mouth;round.armDist=0;round.radius=rocketRiotBlastRadius();round.dmg=RIOT_ENEMY_DAMAGE;round.selfDmg=RIOT_SELF_DAMAGE;round.airLife=bot->life;
                    }
                    if(rocketArenaOn()) {
                        const auto config=rocketRiotRocketConfig();
                        const float flightTime=length(to-mouth)/((config.launchSpeed+config.speed)*.5f);
                        round.heading=normalize(to-mouth+Vec3(0,.5f*config.gravity*flightTime*flightTime,0));
                        rpg::Flight flight;rpg::flightLaunch(flight,mouth,round.heading,e.vel,config);
                        round.rocket=true;round.vel=flight.vel;
                    } else round.vel=normalize(to-from)*58+Vec3(0,.5f*11.f*length(to-from)/58.f,0);
                    if(!rocketArenaOn()&&wi==W_RPG){const auto& rc=rpg::config();round.rocket=true;round.heading=normalize(to-from);round.vel=round.heading*rc.launchSpeed;round.radius=rc.radius;round.dmg=rc.enemyDamage;round.selfDmg=rc.damage;round.armDist=rc.armDistance;round.fuse=std::min(4.f,rc.lifetime);}
                    if(!rocketArenaOn()&&isArsenalLauncher(wi)){const auto profile=weaponLauncherProfile(wi);round.radius=profile.radius;round.dmg=profile.damage;round.selfDmg=profile.selfDamage;round.armDist=profile.armDistance;round.fuse=profile.fuse;round.vel=normalize(to-from)*profile.speed+Vec3(0,.5f*profile.gravity*length(to-from)/profile.speed,0);}
                    if((pvpEvolutionOn()&&net.active())||rocketArenaOn())throwSubmit(round);
                    grenadesList.push_back(round);
                }
                SoundId sound=weaponFireSound(wi);
                if(infectionPhantom(bot->id)) {   // a paranoid host hears no gun from a monster
                } else if(wi==W_DEAGLE) {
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
                // Flint-Knock self-knock for bots: capped share (flint::BOT_SCALE)
                // so the kick reads without throwing their pathing off ledges.
                if(wi==W_FLINTKNOCK) {
                    const Vec3 aim = normalize(to - from);
                    e.vel = flint::selfKnockVelocity(e.vel, aim, grounded, flint::BOT_SCALE);
                    if(!pvpEvolutionOn()&&!rocketArenaOn())e.vel.y=0;   // only those modes simulate bot jumps
                }
            }
        }
        e.presentation.flags=(target?WP_AIM:0)|(w.reloading?WP_RELOAD:0)|(w.rl.empty?WP_EMPTY:0)|(w.cooldown>0?WP_FIRE:0);
        const float shotInterval=std::max(.001f,60.f/def.rpm);
        const float cooldownSpan=weaponShotSpan(wi,w.burstLeft,shotInterval);
        e.presentation.actionU=(int)(1000*clampf((cooldownSpan-w.cooldown)/shotInterval,0,1));
        e.presentation.phase=w.reloading?w.rl.phase:RP_NONE;
        if(e.presentation.phase>0)e.presentation.phaseU=(int)(1000*clampf((w.rl.t-reloadPhaseStart(w.rl,w.rl.phase))/std::max(.001f,w.rl.dur[w.rl.phase]),0,1));
        e.presentation.shellCount=w.rl.shellN;
    }
}
