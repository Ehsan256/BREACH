#include "game.h"
#include "death_race_rush.h"
#include <cstdio>
#include <algorithm>
#include <cmath>

void Game::deathRaceNotice(const std::string& message){
    const bool urgent=message.find("DESTROYED")!=std::string::npos||message.find("PUNCTURED")!=std::string::npos||message.find("CRITICAL")!=std::string::npos||message.find("CRASH")!=std::string::npos||message.find("WRONG WAY")!=std::string::npos||message.find("MISSED GATE")!=std::string::npos;
    if(raceRt.noticeTime>1.2f&&(!urgent||raceRt.notice==message))return;raceRt.notice=message;raceRt.noticeTime=1.8f;
}
void Game::deathRaceEffects(float dt){
    if(!deathRaceOn()||!raceRt.ready)return;
    dt=clampf(dt,0,.1f);raceRt.noticeTime=std::max(0.f,raceRt.noticeTime-dt);raceRt.fxClock-=dt;
    const bool emit=dt>0&&raceRt.fxClock<=0;if(emit)raceRt.fxClock=gfxQuality? .05f:.1f;
    const int own=race.teamOf(pvpLocalId());const Vec3 eye=cameraPos();
    raceRt.passBanner=std::max(0.f,raceRt.passBanner-dt);
    if(own>=0&&race.phase==DR_RACING){
        const float lead=deathRaceProgress(race.cars[0])-deathRaceProgress(race.cars[1]);
        if(std::fabs(lead)>2){
            const int ahead=lead>0?0:1;
            if(raceRt.leader>=0&&raceRt.leader!=ahead){
                raceRt.passBanner=1.5f;
                if(ahead==own)audio.play(SND_POWERUP,.38f,0,1.22f);
            }
            raceRt.leader=ahead;
        }
        // Road-recovery guidance on the existing notice line: wrong way,
        // missed gate, and a reset prompt when genuinely stuck. The 3D
        // beacon/arrow (death_race_rush_render.cpp) shows where to go.
        {
            static float warnAt=-9,stuckSince=-1;
            static int warnEpoch=-1;
            if(warnEpoch!=race.epoch){warnEpoch=race.epoch;warnAt=-9;stuckSince=-1;}
            const auto& me=race.cars[own];
            const auto guide=circuit::guidance(race,own);
            const bool stuck=me.driverAlive&&me.respawn<=0&&me.finishAt<0&&
                             std::fabs(me.speed)<2.5f&&race.time>6;
            if(!stuck)stuckSince=-1;
            else if(stuckSince<0)stuckSince=race.time;
            if(race.time-warnAt>=3){
                char line[96];
                if(guide.wrongWay){
                    std::snprintf(line,sizeof line,"WRONG WAY / GATE %.0f M",std::fabs(guide.distance));
                    deathRaceNotice(line);warnAt=race.time;
                }else if(guide.missed){
                    std::snprintf(line,sizeof line,"MISSED GATE / FOLLOW THE ARROW %.0f M",std::fabs(guide.distance));
                    deathRaceNotice(line);warnAt=race.time;
                }else if(stuckSince>=0&&race.time-stuckSince>2.5f){
                    if(guide.cooldown>0)
                        std::snprintf(line,sizeof line,"RESET READY IN %.0f S",std::ceil(guide.cooldown));
                    else
                        std::snprintf(line,sizeof line,"HOLD %s TO RESET",keyName(g_set.key[ACT_VEHICLE_RESET]).c_str());
                    deathRaceNotice(line);warnAt=race.time;
                }
            }
        }
        const int active=race.cars[own].arcade.trackEvent;
        if(active!=DR_NORMAL&&active!=raceRt.lastTrackEvent)audio.play(SND_WAVE_START,.38f,0,1.25f);
        raceRt.lastTrackEvent=active;
    }
    auto particle=[&](Vec3 pos,Vec3 vel,Vec3 color,float life,float size,int kind,bool glow=false,bool event=false){
        if((!emit&&!event)||!fxRoom(12)||length2(pos-eye)>85*85)return;
        Particle p;p.pos=pos;p.vel=vel;p.color=color;p.life=p.maxLife=life;p.size0=size;p.size1=size*2;p.alpha=glow?.75f:.3f;p.additive=glow;p.texKind=kind;p.drag=1.5f;p.gravity=glow?0:1;p.streak=kind==0?.12f:0;fx.ps.push_back(p);
    };
    for(int t=0;t<race.carCount;++t){const auto& c=raceRt.visual[t];const auto& before=raceRt.effects[t];
        const float speed=std::fabs(c.speed),rate=clampf(speed/race.config.topSpeed,0,1.6f);const bool live=c.driver&&c.respawn<=0&&race.phase!=DR_FINISHED;
        const Mat4 model=deathRaceTransform(c);const Vec3 back=model.transformDir({0,0,1});
        if(raceRt.effectsReady){
            const auto& action=c.arcade;
            if(t==own&&action.warning>0&&before.arcade.warning<=0)audio.play(SND_EMPTY,.58f,0,.68f);
            if(t==own&&action.serial!=before.arcade.serial){
                const char* messages[]={"","PERFECT LAUNCH","SLIPSTREAM / PASS NOW","DRIFT BURST",
                    "FAST LANE / BURST","PIT LANE / HULL AND TIRE","AIR RING / +15 NITRO",
                    "PULSE COUNTERED / BURST","PULSE EVADED","NITRO JAMMED","PULSE SENT","GUARD ACTIVE"};
                deathRaceNotice(messages[action.cue]);
                if(action.cue==DR_JAMMED)audio.play(SND_EMPTY,.6f,0,.54f);
                else if(action.cue==DR_GUARDED||action.cue==DR_SERVICE)audio.play(SND_PICKUP_ARMOR,.48f);
                else audio.play(action.burst>0?SND_RACE_NITRO:SND_POWERUP,.47f,0,1.18f);
            }
            if(c.hitEvent!=before.hitEvent){const bool tire=c.lastHitPart>=DR_TIRE_FL&&c.lastHitPart<=DR_TIRE_RR;
                const Vec3 component=c.lastHitPart==DR_FRONT?Vec3(0,1,-2.2f):c.lastHitPart==DR_REAR?Vec3(0,1,2.2f):Vec3(c.lastHitPart==DR_LEFT?-1.1f:1.1f,1,0);
                const Vec3 at=model.transformPoint(tire?deathRaceWheel(c.lastHitPart-DR_TIRE_FL):component);
                if(emit)audio.playAt(tire?SND_RACE_TIRE:SND_IMPACT_METAL,at,eye,cameraRight(),.32f);
                for(int i=0;i<5;++i)particle(at,{std::sin(i*2.f)*3,1.f+i*.4f,std::cos(i*2.f)*3},{1,.6f,.15f},.22f,.035f,0,true,true);
                for(int i=0;i<4;++i)if(c.tires[i]==0&&before.tires[i]>0){audio.playAt(SND_RACE_TIRE,at,eye,cameraRight(),.6f,.7f);deathRaceNotice(t==own?"TIRE PUNCTURED / FIND REPAIR":"ENEMY TIRE PUNCTURED");}
            }
            if(c.impactEvent!=before.impactEvent){audio.playAt(SND_IMPACT_METAL,c.pos,eye,cameraRight(),.35f+c.impact*.4f,.65f);}
            if(c.rollover>0&&before.rollover==0&&t==own)deathRaceNotice("CRASH / "+keyName(g_set.key[ACT_VEHICLE_RESET])+" TO RECOVER FASTER");
            if(c.health<race.config.health*.3f&&before.health>=race.config.health*.3f&&t==own)deathRaceNotice("CRITICAL ARMOR / FIND REPAIR");
            if(c.respawn==0&&before.respawn>0&&t==own){audio.play(SND_PICKUP_ARMOR,.4f);deathRaceNotice("VEHICLE RESTORED");}
            if(c.driverAlive!=before.driverAlive&&!c.driverAlive&&t!=own)deathRaceNotice("ENEMY DRIVER DOWN");
            if(c.destructions!=before.destructions&&t!=own)deathRaceNotice("ENEMY VEHICLE DESTROYED");
            if(c.pickupEvent!=before.pickupEvent&&t==own){audio.play(c.lastPickup==DR_REPAIR?SND_PICKUP_HEALTH:c.lastPickup==DR_SHIELD?SND_PICKUP_ARMOR:SND_POWERUP,.5f);
                deathRaceNotice(c.lastPickup==DR_NITRO?"NITRO PICKUP / CHARGE RESTORED":c.lastPickup==DR_REPAIR?"REPAIR / TIRE AND HULL RESTORED":"SHIELD ACTIVE");}
            if(c.landingEvent!=before.landingEvent){audio.playAt(SND_LAND,c.pos,eye,cameraRight(),.25f+c.landing*.5f,.7f);
                for(int i=0;i<10;++i)particle(c.pos+Vec3(std::sin(i*2.f)*1.2f,.3f,std::cos(i*2.f)*1.7f),{std::sin(i*2.f)*3,1.4f,std::cos(i*2.f)*3},{.7f,.79f,.87f},.55f,.18f,3,false,true);}
            if(t==own&&c.surface!=before.surface&&c.surface>0)deathRaceNotice(c.surface==1?"ICE / REDUCED TRACTION":"DEEP SNOW / KEEP TO THE ROAD");
        }
        if(live&&c.health<race.config.health*.3f)particle(model.transformPoint({0,1.3f,-1.6f}),{0,1.6f,0},{.16f,.18f,.20f},1.3f,.22f,3);
        if(live&&c.zones[DR_REAR]<race.config.zoneHealth*.3f)particle(model.transformPoint({.7f,.7f,2.5f}),back*2+Vec3(0,.4f,0),{.22f,.23f,.25f},.7f,.16f,3);
        if(live&&speed>3)for(int i=0;i<4;++i)if(c.tires[i]==0)particle(model.transformPoint(deathRaceWheel(i)-Vec3(0,.45f,0)),back*4+Vec3(0,1,0),{1,.5f,.1f},.22f,.035f,0,true);
        if(live&&c.shield>0)for(int side:{-1,1})for(int end:{-1,1})particle(model.transformPoint({side*1.22f,1.25f,end*2.1f}),{0,.5f,0},{.12f,.8f,1.3f},.35f,.065f,5,true);
        const int gear=std::min(4,int(speed/8));const float pitch=.65f+.17f*gear+.30f*std::fmod(speed,8.f)/8+(c.boosting?.18f:0);
        raceRt.rpm[t]=lerpf(raceRt.rpm[t],pitch,1-std::exp(-dt*7));raceRt.engineClock[t]-=dt;
        if(dt>0&&live&&raceRt.engineClock[t]<=0&&length2(c.pos-eye)<100*100){
            const float rpm=std::max(.55f,raceRt.rpm[t]);raceRt.engineClock[t]=.18f/rpm;
            audio.playAt(SND_RACE_ENGINE,c.pos,eye,cameraRight(),.12f+rate*.18f+(c.boosting?.12f:0),rpm);
            if(c.drifting)audio.playAt(SND_RACE_SKID,c.pos,eye,cameraRight(),.20f,.9f+rate*.12f);
            if(t==own&&rate>.4f)audio.play(SND_RACE_WIND,(rate-.4f)*.12f,0,1);
        }
        if(raceRt.effectsReady&&live&&c.boosting&&!before.boosting){audio.playAt(SND_RACE_NITRO,c.pos,eye,cameraRight(),.6f);if(t==own)deathRaceNotice("NITRO ENGAGED");}
        if(raceRt.effectsReady&&t==own&&before.boosting&&!c.boosting&&c.nitro<15){audio.play(SND_EMPTY,.35f,.0f,.7f);deathRaceNotice("NITRO RECHARGING");}
        if(raceRt.effectsReady&&t==own&&before.nitro<race.config.nitroCapacity-.01f&&c.nitro>=race.config.nitroCapacity-.01f){audio.play(SND_POWERUP,.25f);deathRaceNotice("NITRO FULL");}
        if(live&&speed>5&&c.grounded)for(int side:{-1,1})particle(model.transformPoint({side*1.1f,.35f,1.7f}),back*(2+rate*2)+Vec3(0,.8f,0),{.70f,.80f,.88f},.40f,c.drifting?.25f:.12f,3);
        if(live&&emit&&(c.arcade.warning>0||c.arcade.jam>0)){
            for(int i=0;i<4;++i){
                const float theta=gameTime*5+i*PI*.5f;
                particle(model.transformPoint({1.5f*std::sin(theta),.75f,2.6f*std::cos(theta)}),
                    {0,1.2f,0},{1,.17f,.03f},.32f,.065f,0,true);
            }
        }
        if(live&&c.arcade.burst>0&&speed>4)for(int side:{-1,1})
            particle(model.transformPoint({side*1.05f,.56f,2.35f}),back*12,{.13f,1.2f,.78f},.28f,.09f,0,true);
        if(live&&c.boosting)for(int side:{-1,1}){
            const Vec3 tail=model.transformPoint({side*.68f,.68f,2.55f});particle(tail,back*5,{.1f,.45f,1.3f},.20f,.18f,5,true);
            particle(tail+back*.22f,back*7,{1,.4f,.06f},.15f,.12f,1,true);
            particle(tail,back*9+Vec3(0,.4f,0),{1,.65f,.15f},.15f,.025f,0,true);
        }
        raceRt.effects[t]=c;
    }
    raceRt.effectsReady=true;
    if(own>=0&&state==ST_PLAY&&!freecam){const auto& c=raceRt.visual[own];const float speed=clampf(std::fabs(c.speed)/race.config.topSpeed,0,1.5f);
        const float motion=g_set.reduceMotion?0:g_set.fxScale;
        raceRt.viewFov=lerpf(raceRt.viewFov,(speed*4+(c.boosting?6:c.arcade.burst>0?4:0))*motion,1-std::exp(-dt*5));
        raceRt.viewRoll=lerpf(raceRt.viewRoll,clampf(c.slip*.09f,-.035f,.035f)*motion*(1-adsT),1-std::exp(-dt*7));
        Vec3 offset=deathRaceTransform(c).transformDir({-c.slip*.04f,-std::min(.045f,std::fabs(c.acceleration)*.0013f),clampf(c.acceleration*.002f,-.05f,.05f)});
        offset.y+=std::sin(gameTime*32)*.006f*speed*(c.boosting?1.8f:1.f);
        offset+=Vec3(std::sin(gameTime*43),std::cos(gameTime*37),0)*(.045f*c.impact);offset.y-=c.landing*.06f;
        raceRt.viewOffset=lerp(raceRt.viewOffset,offset*motion*(1-.8f*adsT),1-std::exp(-dt*9));
        if(emit&&speed>.5f&&motion>0){const auto right=cameraRight(),forward=cameraForward(false);for(int side:{-1,1})
            particle(eye+forward*4+right*(side*(2.6f+.3f*std::sin(gameTime*11)))+Vec3(0,std::sin(gameTime*8)*1.4f,0),-forward*18,{.55f,.70f,.85f},.15f,.025f,0);}
    }else{raceRt.viewFov=raceRt.viewRoll=0;raceRt.viewOffset={};}
}
