#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>

namespace {
float flat(const Vec3& a,const Vec3& b){const Vec3 d=a-b;return std::sqrt(d.x*d.x+d.z*d.z);}
bool nearby(const Vec3& a,const Vec3& b,float radius){return flat(a,b)<=radius&&std::fabs(a.y-b.y)<1.8f;}
const char* eventName(int kind){return kind==1?"HOLD THE RELAY":kind==2?"RECOVER SUPPLIES":"RUNNER SURGE";}
}

void Game::zombieCompanionSpawn(const matchset::BotSlot& slot) {
    if(gameMode!=MODE_ZOMBIE||(net.active()&&!net.isHost()))return;
    Enemy body;body.coopBotId=slot.id;body.netId=nextEnemyNetId++;
    body.pos=player.pos;body.operatorId=(slot.id-matchset::BOT_ID_BASE)%4;
    body.operatorWeapon=slot.id%2?7:0;body.type=ET_RIFLEMAN;body.scale=1;
    body.health=body.maxHealth=150;body.speed=3.8f;body.targetId=-2;
    body.seed=slot.id*.37f;body.fireTimer=.5f;body.lastSeen=body.pos;
    // Collision-resolved spread keeps new teammates beside the squad.
    Vec3 offset(std::cos((float)slot.id)*2.f,0,std::sin((float)slot.id)*2.f);
    moveCircle(body.pos,.34f,offset,1.82f);
    enemies.push_back(body);
}

bool Game::zombieCompanionHit(int id,float damage) {
    for(auto& actor:enemies)if(actor.coopBotId==id&&actor.alive) {
        actor.health=std::max(0.f,actor.health-std::max(0.f,damage));actor.hitFlash=.15f;
        if(actor.health<=0){actor.alive=false;actor.deathTime=0;addFeed("TEAMMATE DOWN / RETURNS NEXT ROUND",{1,.65f,.3f});}
        return true;
    }
    return false;
}

void Game::zombieTargetDamage(Enemy& attacker,bool local,float damage) {
    if(local)damagePlayer(damage,attacker.pos);
    else if(attacker.targetId<=-20)zombieCompanionHit(-attacker.targetId,damage);
    else if(net.active()&&net.isHost())net.damageClient(attacker.targetId,damage,attacker.pos.x,attacker.pos.z);
}

void Game::zombieCompanionThink(Enemy& actor,float dt) {
    if(gameMode!=MODE_ZOMBIE)return;
    Vec3 leader=player.pos;float best=player.health>0?flat(actor.pos,leader):1e9f;
    if(net.active())for(const auto& peer:net.players())if(!peer.local&&peer.alive) {
        Vec3 at(peer.x,peer.y,peer.z);float d=flat(actor.pos,at);
        if(d<best){leader=at;best=d;}
    }
    const bool ordered=coopTactics.orderUntil>coopTactics.clock;
    if(ordered) {
        if(coopTactics.order==tactics::DEFEND||coopTactics.order==tactics::COVER)leader=coopTactics.destination;
        else if(net.active()&&coopTactics.owner!=net.myId()){if(const auto*p=net.findById(coopTactics.owner))leader={p->x,p->y,p->z};}
        else leader=player.pos;
        best=flat(actor.pos,leader);
    }
    Enemy* target=nullptr;float distance=32;
    for(auto& hostile:enemies)if(hostile.alive&&!hostile.coopBotId) {
        float d=flat(actor.pos,hostile.pos);
        if(d<distance&&lineOfSight(actor.pos+Vec3(0,1.5f,0),hostile.pos+Vec3(0,1.1f,0))){target=&hostile;distance=d;}
    }
    if(ordered&&coopTactics.order==tactics::FOCUS)for(auto& hostile:enemies)if(hostile.netId==coopTactics.target&&hostile.alive&&!hostile.coopBotId&&flat(actor.pos,hostile.pos)<45&&lineOfSight(actor.pos+Vec3(0,1.5f,0),hostile.pos+Vec3(0,1.1f,0))){target=&hostile;break;}
    actor.fireTimer-=dt;actor.curSpd=0;
    // Follow living humans rather than wandering alone after a distant kill.
    if(best>(ordered?2.5f:5.f)||(!target&&best>2.5f))aiMoveTo(actor,leader,actor.speed,dt,2.5f);
    if(!target)return;
    Vec3 delta=target->pos-actor.pos;actor.yaw=std::atan2(-delta.x,-delta.z);
    actor.aimPos=target->pos+Vec3(0,1.25f,0);actor.presentation.flags=WP_AIM;
    if(actor.fireTimer<=0) {
        const int skill=pvpBotSkill(actor.coopBotId);
        actor.fireTimer=.22f+.07f*(3-skill);actor.muzzleFlash=.07f;
        // Teammates soften the horde; owner progression and kill credit stay human.
        const bool previous=creditKill;creditKill=false;
        damageEnemy(*target,(32.f+skill*8.f)*(waveScaling?zbal::gunWaveScale(wave):1.f)*pveDamageMul(),false,target->pos+Vec3(0,1.1f,0),false,actor.operatorWeapon);
        creditKill=previous;
    }
}

void Game::zombieDirectorStart() {
    if(gameMode!=MODE_ZOMBIE||(net.active()&&!net.isHost()))return;
    waveSupportStart();
    zombieEventWave=wave;zombieEventProgress=0;zombieEventTime=55;
    zombieEvent=wave<2||wave%5==0?0:1+(wave-2)%3;
    // Use the nav-selected spawn registry: objectives always sit on playable ground.
    zombieEventPos=zombieEvent==1?player.pos:aiPickSpawn(8.f);
    if(zombieEvent==2&&nav.ready()) {
        std::vector<Vec3> route;
        if(!nav.findPath(player.pos,zombieEventPos,route)||route.empty()||length(route.back()-zombieEventPos)>2.f) {
            zombieEventPos=player.pos;
            for(int attempt=0;attempt<16;attempt++) {
                Vec3 candidate;
                if(nav.randomFreeNear(player.pos,18.f,candidate)&&flat(player.pos,candidate)>7.f&&nav.findPath(player.pos,candidate,route)&&!route.empty()&&length(route.back()-candidate)<2.f){zombieEventPos=candidate;break;}
            }
        }
    }
    if(zombieEvent==3){toSpawn=std::max(8,toSpawn*3/4);addFeed("RUNNER SURGE / FAST HORDE, LOWER NUMBERS",{1,.65f,.3f});}
    else if(zombieEvent)addFeed(std::string("OPTIONAL: ")+eventName(zombieEvent)+" / TEAM RESUPPLY REWARD",{.45f,.9f,1});
    // A dead teammate receives a fresh network identity: corpse tombstones cannot block its return.
    for(const auto& slot:botRoster) {
        bool alive=false;for(const auto& actor:enemies)if(actor.coopBotId==slot.id&&actor.alive)alive=true;
        if(!alive)zombieCompanionSpawn(slot);
    }
}

void Game::zombieDirectorReward() {
    if(zombieRewardWave==wave)return;
    zombieRewardWave=wave;
    if(player.health<=0)return;
    for(int i=0;i<WEAPON_COUNT;i++)weapons[i].reserve=std::min(weaponMaxReserve(weapons[i],i),weapons[i].reserve+WEAPONS[i].startReserve/2);
    player.health=std::min(100.f,player.health+35.f);
    addFeed("TEAM TRIAL COMPLETE / HEALTH + AMMO DELIVERED",{.5f,1,.65f});
}

void Game::zombieDirectorUpdate(float dt) {
    if(gameMode!=MODE_ZOMBIE||(net.active()&&!net.isHost()))return;
    msReserveHumanSlots();
    if(!zombieEvent||zombieEventWave!=wave||waveClear||zombieEventProgress>=1||zombieEventTime<=0)return;
    dt=clampf(dt,0,.1f);zombieEventTime=std::max(0.f,zombieEventTime-dt);
    if(zombieEvent==3) {
        if(toSpawn==0&&aliveEnemies()==0)zombieEventProgress=1;
    } else {
        const float radius=zombieEvent==1?5.f:2.f;
        auto canCapture=[&](const Vec3& feet){return nearby(feet,zombieEventPos,radius)&&
            lineOfSight(feet+Vec3(0,1,0),zombieEventPos+Vec3(0,1,0));};
        bool occupied=player.health>0&&canCapture(player.pos);
        if(net.active())for(const auto& peer:net.players())if(!peer.local&&peer.alive&&canCapture({peer.x,peer.y,peer.z}))occupied=true;
        // Holding is cumulative; leaving pauses it. Supply recovery needs a deliberate 2s visit.
        if(occupied)zombieEventProgress=std::min(1.f,zombieEventProgress+dt/(zombieEvent==1?18.f:2.f));
    }
    if(zombieEventProgress>=1) {
        score+=500+wave*50;zombieDirectorReward();
        for(auto& actor:enemies)if(actor.coopBotId&&actor.alive)actor.health=actor.maxHealth;
    } else if(zombieEventTime<=0)addFeed("TRIAL EXPIRED / SURVIVE TO CONTINUE",{1,.7f,.4f});
}

void Game::zombieDirectorHud(const Mat4& vp) {
    if(gameMode!=MODE_ZOMBIE||(state!=ST_PLAY&&state!=ST_DEAD)||scopeFade>.5f||wpnMenuOpen||upg.open||experience.help)return;
    waveSupportHud(vp);
    const HudLayout layout=hudLayout((float)width,(float)height);
    const float u=layout.ui,cx=width*.5f;
    const auto& objective=layout[HE_OBJECTIVE];
    if(zombieEvent&&zombieEventWave==wave) {
        std::string text=eventName(zombieEvent);
        if(zombieEventProgress>=1)text+=" / COMPLETE";
        else if(zombieEventTime<=0)text+=" / EXPIRED";
        else text+=" / "+std::to_string((int)std::ceil(zombieEventTime))+"s / "+std::to_string((int)(zombieEventProgress*100))+"%";
        if(zombieEvent!=3&&zombieEventProgress<1&&zombieEventTime>0)text+=" / "+std::to_string((int)flat(player.pos,zombieEventPos))+"m";
        hud.rect(objective.x,objective.y,objective.w,objective.h,{.015f,.03f,.04f,.9f});
        const float scale=hudFit(.39f*u,fontSmall.measure(text,.39f*u),objective.w-16*u);
        hud.centered(fontSmall,cx,objective.y+5*u,scale,{.5f,.95f,1,1},text);
        hud.rect(objective.x+5*u,objective.b()-4*u,(objective.w-10*u)*clampf(zombieEventProgress,0,1),2*u,{.45f,1,.65f,1});
        if(zombieEvent!=3&&zombieEventProgress<1&&zombieEventTime>0) {
            float x,y;bool visible;projectToScreen(vp,zombieEventPos+Vec3(0,1.2f,0),x,y,visible);
            std::string label=std::to_string((int)flat(player.pos,zombieEventPos))+"m / "+(zombieEvent==1?"RELAY":"SUPPLIES");
            const float markerTop=(bannerTimer>0?layout[HE_BANNER].b():layout[HE_BOSS].b())+5*u;
            if(visible&&x>210*u&&x<width-210*u&&y>markerTop&&y<height-160*u)hud.centered(fontSmall,x,y,.38f*u,{.5f,.95f,1,1},label);
        }
    }
    for(const auto& actor:enemies)if(actor.coopBotId&&actor.alive) {
        float x,y;bool visible;projectToScreen(vp,actor.pos+Vec3(0,2.1f,0),x,y,visible);
        const float markerTop=(bannerTimer>0?layout[HE_BANNER].b():layout[HE_BOSS].b())+5*u;
        if(visible&&y>markerTop)hud.centered(fontSmall,x,y,.34f*u,{.45f,1,.65f,1},"ALLY "+std::to_string(actor.coopBotId-19)+" / "+std::to_string((int)actor.health));
    }
}
