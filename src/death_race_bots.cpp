// Bot crews for Death Race. A bot driver works the same pedals and wheel as a player (DeathRaceInput through the driver's lease),
// a bot gunner fires the same host-checked shots, so neither can go faster, hit through rock or skip a rule.
#include "game.h"
#include "death_race_arcade.h"
#include "death_race_cockpit.h"
#include "death_race_hazards.h"
#include "death_race_rush.h"
#include <algorithm>
#include <cmath>

namespace {
// Everything that separates a Sunday driver from a racer.
struct DriverSkill {
    float pace;          // share of the car's speed used on the straight
    float corner;        // share of the full steering lock a corner may need before the driver lifts
    float wobble;        // drifting hand on the wheel
    float mistakeMin,mistakeMax,mistakeSeconds;   // seconds between lapses, and how long one lasts
    float nitroRest;     // average wait before the next boost
    float branch;        // chance to take a side road
    float actionMin,actionMax;                    // seconds between oil, pulse, hook ideas
    float recoverAfter;  // seconds stuck before doing something about it
};
const DriverSkill DRIVERS[]={
    {.80f,.70f,.16f, 7,14,1.1f, 7,.15f,14,24,1.6f},
    {.89f,.80f,.09f,10,20, .9f, 5,.30f, 9,16,1.2f},
    {.95f,.88f,.05f,14,28, .7f, 3,.45f, 6,11, .9f},
    {1.0f,.94f,.03f,20,40, .5f, 2,.55f, 4, 8, .7f}
};
constexpr int GUNS[]={W_M4,W_AK,W_MP7,W_M4};
float wrapLap(float d){const float n=deathRaceTrackLength();d=std::fmod(d,n);if(d<-n*.5f)d+=n;if(d>n*.5f)d-=n;return d;}
Vec3 rightOf(const DeathRaceTrackPoint& p){return {-p.tangent.z,0,p.tangent.x};}
}
struct DeathRaceBotMind {
    int life=-1,rolls=0;
    // driving
    float lane=0,habit=0,wobble=0,mistakeIn=0,mistake=0,mistakeBias=0,nitroIn=0,nitro=0,actionIn=0,stuck=0,backwards=0,reverse=0,recoverHold=0,launchAt=.4f,guardIn=-1,progress=0,noProgress=0;
    int branch=-1,fork=-1,passed=-1;bool chosen=false;
    // shooting
    BotMind aim;int request=0,car=-1,heat=0;float rest=0,cooldown=0,notice=0,repair=0,repairIn=3,swapIn=0;
    Vec3 mark;
};
struct DeathRaceBotCrew { std::map<int,DeathRaceBotMind> minds;int seats=0; };

struct DeathRaceBots {
    static float roll(DeathRaceBotMind& m,int id){return hashf((unsigned)(++m.rolls)*7919u+(unsigned)id*104729u);}
    static float between(DeathRaceBotMind& m,int id,float a,float b){return a+(b-a)*roll(m,id);}

    static DeathRaceInput drive(Game& g,int id,int team,DeathRaceBotMind& m,float dt) {
        DeathRaceInput in;const auto& race=g.race;const auto& c=race.cars[team];
        const int level=clampInt(g.pvpBotSkill(id),0,3);const auto& s=DRIVERS[level];
        if(race.phase==DR_COUNTDOWN) {   // the launch burst needs the pedal in the last half second: timing, not certainty
            if(race.countdown>race.config.countdown-.3f)m.launchAt=between(m,id,.12f,1.15f-.2f*level);
            in.throttle=race.countdown<m.launchAt?1.f:0.f;return in;
        }
        if(race.phase!=DR_RACING||!c.driverAlive||c.respawn>0)return in;
        if(m.habit==0){m.habit=between(m,id,-1,1);m.mistakeIn=between(m,id,s.mistakeMin,s.mistakeMax);m.nitroIn=between(m,id,1,s.nitroRest);m.actionIn=between(m,id,s.actionMin,s.actionMax);}
        float side=0;const auto here=deathRaceProject(c.pos,&side);const float d=here.distance,length=deathRaceTrackLength(),speed=std::fabs(c.speed);
        // ---- which road
        const int route=c.rush.route;
        if(route<0) {
            int fork=-1;
            for(int i=0;i<circuit::routeCount;++i){const float to=wrapLap(circuit::routes()[i].begin-d);if(to>-circuit::branchEntryMeters&&to<75)fork=i;}
            if(fork<0)m.fork=m.branch=-1;
            else if(fork!=m.fork) {
                m.fork=fork;
                m.branch=roll(m,id)<s.branch?fork:-1;
            }
        } else m.branch=route;
        auto road=[&](float at) {
            at=std::fmod(at+length,length);
            if(m.branch>=0){const auto& r=circuit::routes()[m.branch];if(at>=r.begin&&at<r.end)return circuit::branch(m.branch,at);}
            return deathRaceTrackAt(at);
        };
        // ---- where on the road
        const float look=9+.60f*speed;const auto ahead=road(d+look);
        const auto bend=[&](float from,float to){const Vec3 a=road(d+from).tangent,b=road(d+to).tangent;return std::atan2(a.z*b.x-a.x*b.z,a.x*b.x+a.z*b.z);};   // + = the road turns left
        const float turnSoon=bend(4,look+16);
        const float room=std::max(0.f,ahead.halfWidth-2.4f);
        float wish=m.habit*std::min(1.6f,room);
        const float inside=(turnSoon>0?-1.f:1.f)*std::min(1.f,std::fabs(turnSoon)*2.2f)*room*(.35f+.18f*level);   // cuts corners, better drivers more of them
        wish=lerpf(wish,inside,std::min(1.f,std::fabs(turnSoon)*3));
        const bool main=route<0&&m.branch<0;
        if(main) {
            // A pad or a pickup that needs only a small detour.
            for(const auto& pad:circuit::boostPads()){const float to=wrapLap(pad.distance-d);if(to>4&&to<55&&level>0&&int(hashf(id*31u+int(pad.distance)+c.passed/DEATH_RACE_GATES*7u)*4)<level+1)wish=pad.side;}
            for(int i=0;i<DEATH_RACE_PICKUPS;++i) {
                if(c.pickupTimers[i]>0)continue;const auto& item=deathRacePickups()[i];float itemSide=0;
                const float to=wrapLap(deathRaceProject(item.pos,&itemSide).distance-d);if(to<4||to>50||length2(item.pos-c.pos)>70*70)continue;
                const float worst=*std::min_element(c.tires.begin(),c.tires.end());
                const bool useful=item.kind==DR_NITRO?c.nitro<70:item.kind==DR_REPAIR?c.health<race.config.health*.8f||worst<race.config.tireHealth*.6f:true;
                if(useful)wish=itemSide;
            }
        }
        // Obstacles: rival oil and slower cars. Each pushes the wished lane to the nearer free side.
        const auto avoid=[&](const Vec3& at,float radius,float reach) {
            float offset=0;const float to=wrapLap(deathRaceProject(at,&offset).distance-d);
            if(to<1||to>reach||std::fabs(at.y-c.pos.y)>2)return;
            const float centre=m.branch>=0||route>=0?0.f:offset;if(std::fabs(wish-centre)>=radius)return;
            const float left=centre-radius,right=centre+radius;const bool leftFits=left>-room,rightFits=right<room;
            wish=leftFits&&(!rightFits||std::fabs(left-m.lane)<std::fabs(right-m.lane))?left:rightFits?right:wish;
        };
        for(int u=0;u<race.carCount;++u)if(u!=team) {
            const auto& other=race.cars[u];
            if(level>0)for(const auto& slick:other.rush.slicks)if(slick.life>0)avoid(slick.pos,3.1f,10+12*level);
            const bool chasing=race.potato.carrier==team;                       // the hot potato is passed on by touching
            if(other.respawn<=0&&!chasing&&other.speed<c.speed-1&&(level>1||m.habit<.4f))avoid(other.pos,2.9f,18);
        }
        wish=clampf(wish,-std::max(room,0.f),std::max(room,0.f));
        m.lane+=clampf(wish-m.lane,-dt*(3.5f+speed*.12f),dt*(3.5f+speed*.12f));
        // ---- lapses: looks away, turns in late, holds the wheel a little wrong
        if((m.mistakeIn-=dt)<=0){m.mistakeIn=between(m,id,s.mistakeMin,s.mistakeMax);m.mistake=s.mistakeSeconds*between(m,id,.6f,1.2f);m.mistakeBias=between(m,id,-.42f,.42f);}
        m.mistake=std::max(0.f,m.mistake-dt);
        const float keep=std::exp(-dt/.7f);m.wobble=m.wobble*keep+between(m,id,-1,1)*1.7f*std::sqrt(1-keep*keep);
        // ---- wheel
        const Vec3 target=ahead.pos+rightOf(ahead)*m.lane;
        const float yawOff=std::fabs(botWrap(std::atan2(-here.tangent.x,-here.tangent.z)-c.yaw));const bool facingRoad=yawOff<.7f;
        const float error=botWrap(botYawTo(c.pos,target)-c.yaw);
        in.steer=clampf(-error*2.6f+m.wobble*s.wobble+(m.mistake>0?m.mistakeBias:0),-1,1);
        // ---- pedals: the speed at which the corners ahead still fit the steering lock
        // `limit` is what the road allows, `allowed` the pace this driver likes to cruise at.
        float limit=1e3f,allowed=race.config.topSpeed*s.pace*1.05f;
        for(float at=6;at<20+speed*1.5f;at+=9) {
            const float curve=std::fabs(bend(at,at+12))/12;const float corner=1.05f*s.corner/std::max(.004f,curve);
            limit=std::min(limit,std::sqrt(corner*corner+2*11.f*std::max(0.f,at-6)));   // room left to brake
        }
        if(m.mistake>0){limit*=1.12f;allowed*=1.12f;}                                          // carries too much speed into it
        if(route<0)for(int i=0;i<circuit::def().crossings;++i) {
            const auto train=circuit::train(i,race.time);const Vec3 rail=train.rail.pos-c.pos;const float to=dot(rail,here.tangent);
            if((train.blocked||(train.approach&&to>speed*1.1f))&&to>0&&length2(rail)<60*60&&m.branch<0)limit=std::min(limit,std::max(0.f,(to-9)*.7f));
        }
        // A light pull towards a close race: a bot well ahead of the humans eases off a little, one far behind pushes. Never beyond the car.
        int rival=-1;for(int u=0;u<race.carCount;++u)if(u!=team&&(race.cars[u].driver&&(race.cars[u].driver<matchset::BOT_ID_BASE||(race.cars[u].gunner&&race.cars[u].gunner<matchset::BOT_ID_BASE))))rival=u;
        const bool ownHuman=c.gunner&&c.gunner<matchset::BOT_ID_BASE;
        const float gap=rival>=0?deathRaceProgress(race.cars[rival])-deathRaceProgress(c):0;   // + = the human's car leads
        if(!ownHuman)allowed*=1+clampf(gap/900,-.09f,.06f);
        allowed=std::min(allowed,limit);
        const bool straight=std::fabs(bend(6,30+speed))<.30f;
        if(c.speed>limit+4&&speed>9)in.throttle=-1;else if(c.speed>allowed)in.throttle=0;else in.throttle=1;
        // ---- nitro: a burst is held with the throttle down until it is spent or the road closes up.
        // Lifting for one frame would end it and start the car's boost cooldown.
        m.nitroIn-=dt;
        const bool freeNitro=c.arcade.trackEvent==DR_FRENZY||c.rush.revenge>0;
        if(m.nitro>0) {
            m.nitro-=dt;
            if(c.speed>limit+1||!facingRoad||(!freeNitro&&c.nitro<1))m.nitro=0;else{in.nitro=true;in.throttle=1;}
        } else if(straight&&facingRoad&&speed>6&&limit>speed+6&&(freeNitro||(m.nitroIn<=0&&c.nitro>30&&c.boostCooldown<=0))) {
            m.nitro=between(m,id,1.2f,1.9f+.4f*level);m.nitroIn=m.nitro+s.nitroRest*between(m,id,.5f,1.5f)*(gap>40&&!ownHuman?.6f:1.f);
            in.nitro=true;in.throttle=1;
        }
        // ---- stuck, spun round or beaten back: reverse out first, then call the recovery everyone has
        const float progress=deathRaceProgress(c);
        if(progress>m.progress+3||progress<m.progress-60){m.progress=progress;m.noProgress=0;}else m.noProgress+=dt;
        const bool facing=yawOff<1.9f;
        const bool waiting=c.rush.trainStop||allowed<3;
        if(waiting)m.noProgress=0;   // standing at a barrier is not being stuck
        m.stuck=speed<1.5f&&!waiting?m.stuck+dt:std::max(0.f,m.stuck-dt*2);
        m.backwards=facing?0:m.backwards+dt;
        if(m.reverse>0) {
            m.reverse-=dt;in.throttle=-1;in.steer=-in.steer;in.nitro=false;
        } else if(m.stuck>s.recoverAfter){m.stuck=0;m.reverse=between(m,id,.7f,1.2f);}
        if(!waiting&&(m.backwards>2||m.noProgress>5)&&c.rush.resetCd<=0){in.recover=true;in.throttle=speed>7?-std::copysign(1.f,c.speed):0;in.brake=speed>7;in.nitro=false;}
        else if(!facing&&speed>9){in.throttle=0;in.brake=true;}
        // ---- tricks
        if(c.arcade.warning>0) {   // an EMP pulse is coming in: a guard in time, if the driver notices
            if(m.guardIn<0)m.guardIn=roll(m,id)<.25f+.2f*level?between(m,id,.25f,1.1f-.15f*level):99;
            else if((m.guardIn-=dt)<=0){g.race.use(id,DR_GUARD);m.guardIn=99;}
        } else m.guardIn=-1;
        if((m.actionIn-=dt)<=0) {
            m.actionIn=between(m,id,s.actionMin,s.actionMax);
            float behind=1e9f;for(int u=0;u<race.carCount;++u)if(u!=team&&race.cars[u].respawn<=0){const float lead=progress-deathRaceProgress(race.cars[u]);if(lead>4)behind=std::min(behind,lead);}
            if(behind<32&&roll(m,id)<.75f)g.race.use(id,DR_OIL);
            else if(circuit::hookTarget(race,team)&&roll(m,id)<.6f)g.race.use(id,DR_GRAPPLE);
            else if(roll(m,id)<.6f)g.race.use(id,DR_PULSE);
            else g.race.use(id,roll(m,id)<.3f&&progress>10?DR_TAUNT:DR_HORN);
        }
        if(m.passed!=c.passed)m.passed=c.passed;
        return in;
    }

    // The gunner (or a driver who is alone in the car, forwards only) at the rival cars.
    static void shoot(Game& g,int id,int team,bool driving,Enemy& body,DeathRaceBotMind& m,float dt) {
        const auto& race=g.race;const auto& c=race.cars[team];const auto& skill=botSkillDef(g.pvpBotSkill(id));auto& aim=m.aim;
        const auto& def=WEAPONS[body.operatorWeapon];
        m.cooldown=std::max(0.f,m.cooldown-dt);m.rest=std::max(0.f,m.rest-dt);body.muzzleFlash=std::max(0.f,body.muzzleFlash-dt);
        aim.flinch=std::max(0.f,aim.flinch-dt);
        const auto* me=g.pvpm.find(id);if(me->impactSeq!=aim.impact){aim.impact=me->impactSeq;aim.flinch=.35f;}
        const Vec3 eye=g.deathRaceBody(id)+Vec3(0,deathRaceEyeOffset(race.roleOf(id)),0);
        const bool potato=race.potato.carrier==team&&race.potato.fuse<24&&!driving;    // first notices the thing on the deck
        int target=-1;float best=95;
        if(!potato)for(int u=0;u<race.carCount;++u) {
            const auto& foe=race.cars[u];if(u==team||foe.respawn>0||!foe.driver||foe.protect>0)continue;
            const Vec3 to=foe.pos-c.pos;const float d=length(to);if(d>best||(driving&&std::fabs(botWrap(botYawTo(c.pos,foe.pos)-c.yaw))>.75f))continue;
            if(!g.lineOfSight(eye,foe.pos+Vec3(0,1.1f,0)))continue;
            best=d;target=u;
        }
        const bool have=potato||target>=0;const int seen=potato?-2:target;
        if(!have){m.car=-1;m.heat=0;}
        else if(seen!=m.car){m.car=seen;m.notice=skill.reaction*botRange(aim,id,1.f,1.8f);aim.settle=0;aim.trackedVel={};m.mark=potato?eye:race.cars[target].pos;}
        m.notice=std::max(0.f,m.notice-dt);
        float wantedYaw=c.yaw+(driving?0.f:std::sin(g.gameTime*.5f+id)*.5f),wantedPitch=0,distance=1,relative=0;Vec3 at;
        if(have) {
            if(potato){at=deathRaceTransform(c).transformPoint(deathRacePotatoLocal());m.mark=at;}
            else {
                const auto& foe=race.cars[target];relative=length(foe.vel-c.vel);
                // The mark trails the rival's real movement and the own car's bumps.
                m.mark=lerp(m.mark+c.vel*dt,foe.pos+(foe.vel-c.vel)*(skill.lag*.5f),1-std::exp(-dt/(skill.lag*1.2f)));
                at=m.mark+Vec3(0,lerpf(.55f,1.05f,aim.height),0);              // bodywork and wheels, not faces
            }
            distance=length(at-eye);wantedYaw=botYawTo(eye,at);wantedPitch=std::atan2(at.y-eye.y,std::max(.3f,std::sqrt((at.x-eye.x)*(at.x-eye.x)+(at.z-eye.z)*(at.z-eye.z))));
        }
        botDrift(aim,id,dt);
        const float off=std::fabs(botTurn(body.yaw,aim.turnVel,wantedYaw,skill,dt));const float step=deg2rad(skill.turn)*.7f*dt;
        body.operatorPitch+=clampf(wantedPitch-body.operatorPitch,-step,step);
        const bool on=have&&off<botAimTolerance(distance)+.05f&&std::fabs(wantedPitch-body.operatorPitch)<.2f;if(on)aim.settle+=dt;
        aim.kick=m.heat;
        const float error=botAimError(skill,aim,std::min(12.f,relative),std::min(6.f,std::fabs(c.speed)*.2f),distance)*(driving?1.7f:1.f)*(potato?.8f:1.f);
        body.presentation.flags=(have?WP_AIM:0)|(m.cooldown>0?WP_FIRE:0);
        if(on&&m.notice<=0&&m.rest<=0&&m.cooldown<=0&&g.deathRaceCanFire(id)) {
            const float yaw=body.yaw+aim.errX*error,pitch=body.operatorPitch+aim.errY*error*.45f;
            const Vec3 dir(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
            g.pvpm.noteFire(id,false,false);m.cooldown=60/def.rpm;body.muzzleFlash=.075f;++body.presentation.shot;++m.heat;
            float reach=def.range,world,hit;Vec3 normal;int part=0;if(g.rayBallistic(eye,dir,reach,world,normal))reach=world;
            const int car=g.deathRaceRayCar(eye,dir,reach,hit,team,false,&part);if(car>=0)reach=hit;
            int crew=0;bool head=false;
            for(const auto& p:g.pvpm.pl)if(p.present&&p.alive&&race.teamOf(p.id)>=0&&race.teamOf(p.id)!=team){float t;bool crown;if(g.deathRaceRayPlayer(p.id,eye,dir,reach,t,crown)){reach=t;crew=p.id;head=crown;}}
            (void)head;   // a head seen over a bouncing car is luck: it counts as a body hit, so nobody is picked off at speed
            if(crew){if(g.pvpDamage(id,crew,def.damage*weaponFalloff(def,reach),false,eye,body.operatorWeapon))if(auto* q=g.pvpm.find(id))++q->hits;}
            else g.deathRaceShot(id,race.epoch,me->life,++m.request,body.operatorWeapon,0,eye,dir);
            g.addTracer(eye+dir*.9f-Vec3(0,.12f,0),eye+dir*reach,0,body.operatorWeapon);
            {   // like the people's guns theirs never empty: only the rhythm of bursts paces them
                if(aim.burst<=0)aim.burst=skill.burstMin+1+int(botRoll(aim,id)*(skill.burstMax-skill.burstMin+.99f));
                if(--aim.burst<=0){m.rest=botRange(aim,id,skill.pauseMin,skill.pauseMax)*(potato?.4f:1.2f);m.heat=0;aim.height=botRoll(aim,id);}
            }
        }
    }
    // Four seats: humans first, bots in the rest. A human who joins gets a bot's seat, one who leaves is replaced for the rest of the race.
    static void seats(Game& g,DeathRaceBotCrew& crew) {
        if(g.pvpm.over||!g.msBotsAvailable())return;
        int humans=0;for(const auto& p:g.pvpm.pl)humans+=p.present&&p.connected&&p.id<matchset::BOT_ID_BASE;
        const int bots=g.msBotCount();
        if(!bots&&g.pvpBotCount<=0){crew.seats=0;return;}                       // the host wants people only
        if(!crew.seats)crew.seats=std::min(4,humans+std::max(bots,std::min(g.pvpBotCount,4-humans)));
        const bool balance=g.matchApplied.autoBalance;g.matchApplied.autoBalance=false;
        if(bots&&humans+bots>crew.seats) {
            // The seat to give up: in a car without a human if there is one, and rather the gunner's.
            int leave=0,score=-1;
            for(const auto& slot:g.botRoster)if(g.pvpm.find(slot.id)) {
                const int team=g.race.teamOf(slot.id);int value=team<0?9:g.race.roleOf(slot.id)==DR_GUNNER?1:0;
                if(team>=0){const auto& c=g.race.cars[team];const int mate=c.driver==slot.id?c.gunner:c.driver;if(!mate||mate>=matchset::BOT_ID_BASE)value+=2;}
                if(value>=score){score=value;leave=slot.id;}
            }
            if(leave)g.msRemoveBot(leave);
        } else if(humans+bots<crew.seats&&g.race.phase>=DR_COUNTDOWN) {
            int n[2]={0,0};for(const auto& p:g.pvpm.pl)if(p.present&&p.connected)++n[p.team?1:0];
            g.msAddBot(g.pvpm.teamMode()?(n[1]<n[0]?1:0):0,g.botRoster.empty()?clampInt(g.difficulty,0,3):g.botRoster[0].skill);
        }
        g.matchApplied.autoBalance=balance;
    }
};

const Enemy* Game::botBody(int id) const {for(const auto& e:enemies)if(e.pvpBotId==id)return &e;return nullptr;}

void Game::deathRaceBots(float dt) {
    if(!raceRt.bots)raceRt.bots=std::make_shared<DeathRaceBotCrew>();
    auto& crew=*raceRt.bots;
    for(auto& e:enemies)if(e.pvpBotId) {
        auto* bot=pvpm.find(e.pvpBotId);if(!bot||!bot->present)continue;
        const int team=race.teamOf(bot->id);auto& m=crew.minds[bot->id];
        if(m.life!=bot->life) {
            m=DeathRaceBotMind();m.life=bot->life;m.rolls=bot->life*977+race.epoch*131;m.aim.rolls=(unsigned)m.rolls;m.aim.impact=bot->impactSeq;
            e.pvpBotLife=bot->life;e.netId=99010+(bot->id-matchset::BOT_ID_BASE)+bot->life*100;e.deathTime=0;e.launch=rpg::Launch();e.presentation=WeaponPresentation();
            e.operatorWeapon=GUNS[(bot->id+race.epoch)%4];
        }
        e.alive=bot->alive;e.health=bot->health;e.vel={};e.launch.active=false;
        if(team<0)continue;
        const auto& c=race.cars[team];const int role=race.roleOf(bot->id);
        e.pos=bot->pos=deathRaceBody(bot->id);
        auto& lease=raceRt.leases[bot->id];lease.life=bot->life;lease.revision=c.revision;lease.until=raceRt.age+race.config.inputLease;lease.input=DeathRaceInput();
        if(!e.alive||pvpm.over||race.phase==DR_FINISHED){e.presentation.flags=0;continue;}
        if(role==DR_DRIVER)lease.input=DeathRaceBots::drive(*this,bot->id,team,m,dt);
        else {
            // Mends the car while nobody is near enough to shoot at, and takes the wheel from a dead driver.
            float worst=std::min(c.health/race.config.health,*std::min_element(c.tires.begin(),c.tires.end())/race.config.tireHealth);
            if(m.repair>0)m.repair-=dt;else if((m.repairIn-=dt)<=0&&worst<.6f&&c.respawn<=0){m.repair=DeathRaceBots::between(m,bot->id,2,4);m.repairIn=DeathRaceBots::between(m,bot->id,6,12);}
            if(m.car>=0&&worst>.25f)m.repair=0;
            lease.input.repair=m.repair>0;
            if(!c.driverAlive&&c.respawn<=0){if((m.swapIn+=dt)>1.6f){m.swapIn=0;race.use(bot->id,DR_EXCHANGE);}}else m.swapIn=0;
        }
        if(role==DR_GUNNER||race.solo(team))DeathRaceBots::shoot(*this,bot->id,team,role==DR_DRIVER,e,m,dt);
        else {e.yaw=c.yaw;e.operatorPitch=0;e.presentation.flags=0;}
    }
    DeathRaceBots::seats(*this,crew);
}
// Bot crews drawn in their seats, on the host and on clients alike (the body carries the replicated aim and weapon).
void Game::deathRaceBotSeats(std::vector<NetPlayer>& out) const {
    for(const auto& e:enemies)if(e.pvpBotId) {
        const auto* bot=pvpm.find(e.pvpBotId);if(!bot||!bot->present||race.roleOf(bot->id)<0||!deathRaceVehicle(bot->id,true))continue;
        NetPlayer seat;seat.id=bot->id;seat.team=bot->team;seat.alive=bot->alive;seat.skin=std::max(0,e.operatorId);seat.weapon=std::max(0,e.operatorWeapon);seat.name=bot->name;
        const Vec3 at=deathRaceBody(bot->id,true);seat.x=seat.rx=at.x;seat.y=seat.ry=at.y;seat.z=seat.rz=at.z;seat.yaw=seat.rYaw=e.yaw;
        seat.presentation=e.presentation;seat.motion.pitch=e.operatorPitch;seat.health=(int)bot->health;out.push_back(seat);
    }
}
