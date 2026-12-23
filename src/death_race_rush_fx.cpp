#include "game.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

void Game::deathRaceRushHud(){
    using namespace circuit;
    const int own=race.teamOf(pvpLocalId());
    if(own<0)return;
    const auto& c=race.cars[own];const auto& r=c.rush;
    const auto& p=race.potato;
    int hooker=race.rivalOf(own);
    for(int u=0;u<race.carCount;++u)if(u!=own&&race.cars[u].rush.hook>0&&circuit::hookRival(race,u)==own)hooker=u;
    const auto& enemy=race.cars[hooker];
    const float s=std::min(width/1280.f,height/720.f);
    const Vec4 dark(.015f,.028f,.05f,.91f),amber(1,.74f,.16f,1),red(1,.27f,.10f,1),cyan(.28f,.89f,1,1),white(.95f,.98f,1,1);
    auto badge=[&](float center,float y,float w,const std::string& text,Vec4 color,float fill=1){
        const float scale=std::min(.49f*s,(w-15)*s/std::max(1.f,fontSmall.measure(text,1)));
        hud.rect(center-w*.5f*s,y*s,w*s,28*s,dark);
        hud.rect(center-w*.5f*s,(y+25)*s,w*s*clampf(fill,0,1),3*s,color);
        hud.centered(fontSmall,center,(y+6)*s,scale,color,text);
    };
    if(hazard::enabled(race)&&race.phase==DR_RACING){
        const float here=deathRaceProject(c.pos).distance,len=deathRaceTrackLength();
        if(hazard::inStorm(race.time,here))badge(width*.5f,150,270,"SANDSTORM / NITRO CHARGING",amber);
        else{const float behind=std::fmod(here-hazard::stormHead(race.time)+len*2,len);
            if(behind<200)badge(width*.5f,150,270,"STORM FRONT "+std::to_string(int(behind))+" M BEHIND",amber,1-behind/200);}
        for(int i=0;i<DeathRaceState::TRAPS;++i){
            const float ahead=std::fmod(hazard::zone(i).distance-here+len,len);
            if(ahead>190)continue;
            const std::string name=hazard::trap(i).name;
            if(race.trapAt[i]>=0)badge(width*.5f,182,270,name+" AHEAD / "+std::to_string(int(ahead))+" M",red);
            else if(hazard::armed(race,i)&&ahead<110)badge(width*.5f,182,270,name+" / SHOOT THE RED TARGET",cyan);
        }
    }
    if(r.finalLap){
        const float u=clampf(raceRt.finalBanner/3,0,1);
        badge(width*.5f,48,218+64*u,u>0?"FINAL LAP MADNESS  /  HALF COOLDOWNS":"FINAL LAP MADNESS",amber);
        if(u>0)for(int side:{-1,1})for(int j=0;j<4;++j){
            const float x=width*.5f+side*(159+j*9+(g_set.reduceMotion?0:18*(1-u)))*s;
            hud.line(x,51*s,x-8*s,72*s,5*s,{1,.65f,.1f,u});
        }
    }
    const float box=width-163*s;
    if(p.carrier>=0){
        const bool mine=p.carrier==own;
        const float beat=std::sin(race.time*(p.fuse<3?22:9));
        const Vec4 accent=mine?red:amber;
        const float x=width-307*s;
        hud.rect(x,18*s,289*s,79*s,dark);
        hud.rect(x,18*s,5*s,79*s,accent);
        hud.text(fontSmall,x+14*s,27*s,.56f*s,accent,"HOT POTATO");
        char digits[24];std::snprintf(digits,sizeof digits,"%04.1f",p.fuse);
        hud.centered(fontBig,x+232*s,22*s,.49f*s,p.fuse<3&&beat>0?red:white,digits);
        const std::string action=p.lock>0?"TRANSFER LOCK  /  1 S":mine?"RAM A RIVAL OR SHOOT IT OFF":"KEEP CLEAR OF RIVAL";
        hud.text(fontSmall,x+14*s,60*s,.47f*s,white,action);
        hud.rect(x+14*s,85*s,260*s*p.fuse/hotSeconds,4*s,accent);
        hud.rect(x+14*s,91*s,260*s*clampf(p.health/DEATH_RACE_POTATO_HEALTH,0,1),3*s,white);
        hud.text(fontSmall,x+118*s,27*s,.47f*s,white,std::to_string(int(std::ceil(p.health)))+" HP");
        if(mine&&!g_set.reduceMotion)for(int side:{0,1})
            hud.rect(side?width-6*s:0,0,6*s,float(height),{1,.18f,.03f,.4f+.3f*beat});
    }
    if(r.revenge>0){
        const auto label=raceRt.revengeBanner>0?"REVENGE ACTIVATED":"REVENGE  /  FREE NITRO";
        badge(box,101,286,std::string(label)+"  "+std::to_string(int(std::ceil(r.revenge)))+" S",red,r.revenge/revengeTime);
    }
    if(enemy.rush.hook>0&&(race.carCount==2||circuit::hookRival(race,hooker)==own))badge(box,134,286,"HOOKED  /  SHARP TURN OR GUARD",red,enemy.rush.hook/hookSeconds);
    else if(r.hook>0)badge(box,134,286,"CABLE ATTACHED",cyan,r.hook/hookSeconds);
    if(r.skid!=0)badge(box,166,286,r.skid>0?"OIL  /  STEER LEFT":"OIL  /  STEER RIGHT",amber,std::fabs(r.skid)/1.45f);

    const float d=deathRaceProject(c.pos).distance;
    const float left=291*s;
    if(r.route>=0){
        const auto& path=routes()[r.route];
        badge(left,58,213,path.name,cyan,(d-path.begin)/(path.end-path.begin));
    }else for(const auto& path:routes()){
        const float gap=path.begin-d;
        if(gap<=0||gap>200)continue;
        if(r.finalLap&&&path==&routes()[timber]){badge(left,58,213,"BRIDGE OUT / STAY ON ROAD",red);continue;}
        badge(left,58,213,std::string(path.side<0?"LEFT  /  ":"RIGHT  /  ")+path.name,amber);
        badge(left,88,213,"GOLD LANE  "+std::to_string(int(std::ceil(gap)))+" M",white,1-gap/200);
    }
    if(race.phase==DR_RACING&&!race.weaponsLive(own)){
        const float liveIn=race.weaponsLiveIn(own);
        badge(width*.5f,268,260,liveIn>0?"WEAPONS LIVE IN "+std::to_string(int(std::ceil(liveIn))):"WEAPONS LIVE AT GATE 2",amber);
    }
    {
        const auto guide=circuit::guidance(race,own);
        const char* arrow=guide.heading>.35f?"<- ":guide.heading<-.35f?"-> ":"^ ";
        if(guide.wrongWay)badge(left,154,213,"WRONG WAY / GATE "+std::to_string(int(std::fabs(guide.distance)))+" M",red);
        else if(guide.missed)badge(left,154,213,"MISSED GATE "+std::to_string(int(std::fabs(guide.distance)))+" M",amber);
        else badge(left,154,213,std::string(arrow)+"NEXT GATE "+std::to_string(int(std::ceil(std::max(0.f,guide.distance))))+" M",cyan);
        if(guide.canReset&&std::fabs(c.speed)<2.5f)badge(left,184,213,"HOLD "+keyName(g_set.key[ACT_VEHICLE_RESET])+" TO RESET",amber);
        else if(guide.cooldown>0)badge(left,184,213,"RESET IN "+std::to_string(int(std::ceil(guide.cooldown)))+" S",white,1-guide.cooldown/circuit::resetCooldown);
        badge(left,214,213,"ROCKETS "+std::to_string(c.launchers)+"/"+std::to_string(DEATH_RACE_LAUNCHERS_PER_LAP),
              c.launchers>0?cyan:red,float(c.launchers)/DEATH_RACE_LAUNCHERS_PER_LAP);
    }
    for(int j=0;j<circuit::def().crossings;++j){
        const auto tr=circuit::train(j,race.time);
        const float gap=tr.rail.distance-d;
        if(gap< -5||gap>175)continue;
        if(r.route>=0){
            if(tr.blocked)badge(left,121,213,"UNDERPASS OPEN",cyan);
        }else if(tr.approach||tr.blocked){
            badge(left,121,213,std::string(tr.blocked?"TRACK CLOSED  ":"TRAIN IN  ")+std::to_string(int(std::ceil(tr.until)))+" S",red,tr.until/5.5f);
        }
    }
}

void Game::deathRaceRushEffects(float dt){
    using namespace circuit;
    if(race.phase!=DR_RACING||!raceRt.ready){raceRt.storm=0;return;}
    const int own=race.teamOf(pvpLocalId());
    if(own<0)return;
    dt=clampf(dt,0,.1f);
    const auto eye=cameraPos();const bool first=!raceRt.effectsReady;
    const auto& p=race.potato;
    raceRt.finalBanner=std::max(0.f,raceRt.finalBanner-dt);
    raceRt.revengeBanner=std::max(0.f,raceRt.revengeBanner-dt);
    if(p.carrier!=raceRt.lastCarrier){
        if(!first&&raceRt.lastCarrier>=0&&p.carrier<0&&p.health<=0){audio.play(SND_RACE_TIRE,.7f,0,1.3f);deathRaceNotice("HOT POTATO SHOT OFF");}
        raceRt.lastCarrier=p.carrier;raceRt.beep=0;
        if(p.carrier>=0)audio.play(SND_RACE_HOOK,.46f,0,.82f);
    }
    if(p.carrier>=0){
        raceRt.beep-=dt;
        if(raceRt.beep<=0){
            audio.play(SND_RACE_BEEP,p.carrier==own?.60f:.33f,0,1+.55f*(1-p.fuse/hotSeconds));
            raceRt.beep=p.fuse<3?.12f+.09f*p.fuse:.44f+.035f*p.fuse;
        }
    }
    if(hazard::collapsed(race)!=raceRt.collapsed){
        raceRt.collapsed=hazard::collapsed(race);
        if(raceRt.collapsed){audio.play(SND_EXPLOSION,.7f,0,.6f);deathRaceNotice("BRIDGE OUT / ROCKS ON THE ROAD");}
    }
    if(p.blasts!=raceRt.lastBlasts){
        raceRt.lastBlasts=p.blasts;
        if(!first&&p.lastBlast>=0){
            const auto& c=race.cars[p.lastBlast];
            if(c.respawn<=0){
                audio.playAt(SND_EXPLOSION,c.pos,eye,cameraRight(),.76f);
                rpgBlastFx(c.pos+Vec3(0,2,0),3,{0,1,0},false);
            }
            deathRaceNotice(p.lastBlast==own?"HOT POTATO / NITRO LOST":"RIVAL LOST NITRO");
        }
    }
    for(int i=0;i<circuit::def().crossings;++i){
        const auto tr=circuit::train(i,race.time);
        const int phase=tr.approach?1:tr.blocked?2:0;
        const bool audible=length2(tr.rail.pos-eye)<170*170;
        if(audible&&phase&&phase!=raceRt.trainPhase[i])
            audio.playAt(SND_RACE_HORN,tr.rail.pos,eye,cameraRight(),.75f,phase==1?1:.86f);
        raceRt.trainPhase[i]=audible?phase:-1;
        raceRt.trainSound[i]-=dt;
        if(audible&&tr.blocked&&raceRt.trainSound[i]<=0){
            audio.playAt(SND_RACE_RAIL,tr.rail.pos,eye,cameraRight(),.60f);
            raceRt.trainSound[i]=.46f;
        }
    }
    auto particle=[&](Vec3 pos,Vec3 velocity,Vec3 color,float life,float size,bool flame){
        if(!fxRoom(10)||length2(pos-eye)>90*90)return;
        Particle fxp;fxp.pos=pos;fxp.vel=velocity;fxp.color=color;fxp.life=fxp.maxLife=life;
        fxp.size0=size;fxp.size1=size*2.2f;fxp.texKind=flame?5:3;fxp.alpha=flame?.82f:.56f;
        fxp.additive=flame;fxp.drag=1.4f;fxp.gravity=flame?0:.45f;fx.ps.push_back(fxp);
    };
    if(hazard::enabled(race)){
        const bool inside=hazard::inStorm(race.time,deathRaceProject(eye).distance);
        raceRt.storm=clampf(raceRt.storm+(inside?dt:-dt)*1.4f,0,1);
        if(raceRt.storm>.1f&&raceRt.fxClock<=dt)for(int j=0;j<4;++j){
            const float a=gameTime*9+j*1.7f;
            particle(eye+Vec3(std::sin(a)*9,std::sin(a*.6f)*2.5f,std::cos(a*1.3f)*9),{14,.3f,6},{.74f,.52f,.28f},.6f,.45f,false);
        }
        for(int i=0;i<DeathRaceState::TRAPS;++i){
            const bool on=hazard::active(race,i);const auto zone=hazard::zone(i);
            if(on&&!raceRt.trapWasActive[i]){
                audio.playAt(SND_EXPLOSION,zone.pos,eye,cameraRight(),.9f);
                deathRaceNotice(std::string(hazard::trap(i).name)+" SPRUNG");
            }
            raceRt.trapWasActive[i]=on;
            if(on&&raceRt.fxClock<=dt){
                const Vec3 right(-zone.tangent.z,0,zone.tangent.x);
                const bool water=hazard::trap(i).kind==hazard::WATER_TOWER;
                for(int j=0;j<4;++j){const float a=gameTime*13+j*2.4f;
                    particle(zone.pos+zone.tangent*(std::sin(a)*13)+right*(std::cos(a*1.6f)*zone.halfWidth)+Vec3(0,water?3.f:.6f,0),
                        {0,water?-4.f:2.5f,0},water?Vec3(.45f,.65f,.85f):Vec3(.62f,.45f,.28f),.8f,.7f,false);}
            }
        }
    }else raceRt.storm=0;
    for(int t=0;t<race.carCount;++t){
        const auto& c=raceRt.visual[t];const auto& r=c.rush;const auto& before=raceRt.effects[t].rush;
        if(!first){
            if(t==own&&r.finalLap&&!before.finalLap){raceRt.finalBanner=3;audio.play(SND_WAVE_START,.63f,0,1.18f);}
            if(t==own&&r.revenge>0&&before.revenge<=0){raceRt.revengeBanner=2;audio.play(SND_POWERUP,.58f,0,.77f);}
            if(r.hook>0){
                raceRt.cableSound[t]-=dt;
                if(before.hook<=0||raceRt.cableSound[t]<=0){
                    const int towed=circuit::hookRival(race,t);
                    const float tension=clampf(length(c.pos-raceRt.visual[towed>=0?towed:race.rivalOf(t)].pos)/hookRange,0,1);
                    audio.play(SND_RACE_HOOK,before.hook<=0?.55f:.13f,0,.86f+tension*.36f);
                    raceRt.cableSound[t]=.84f-.3f*tension;
                }
            }
            if(r.hook<=0&&before.hook>0)audio.play(SND_RACE_HOOK,.36f,0,.59f);
            if(r.skid!=0&&before.skid==0)audio.playAt(SND_RACE_SKID,c.pos,eye,cameraRight(),.7f,.76f);
            if(t==own&&r.oils<before.oils)audio.play(SND_RACE_TIRE,.27f,0,.75f);
            if(r.route==timber&&(r.planks&~before.planks)){
                audio.playAt(SND_RACE_WOOD,c.pos,eye,cameraRight(),.82f);
                for(int j=0;j<13;++j)particle(c.pos+Vec3(0,1.25f,0),{std::sin(j*2.f)*6,1.f+j*.35f,std::cos(j*2.f)*4},
                    {.72f,.39f,.16f},.52f,.13f,false);
            }
        }
        if(c.respawn>0||raceRt.fxClock>dt||dt<=0)continue;
        const auto xf=deathRaceTransform(c);
        for(int side:{-1,1}){
            if(r.skid!=0)particle(xf.transformPoint({side*1.06f,.25f,1.66f}),xf.transformDir({side*1.8f,2.1f,4}),
                {.57f,.56f,.65f},.65f,.34f,false);
            if(r.revenge>0)particle(xf.transformPoint({side*.68f,.68f,2.6f}),xf.transformDir({0,.52f,7}),
                {1.6f,.09f,.02f},.36f,.24f,true);
        }
    }
}
