#include "death_race_models.h"
#include "hud_layout.h"
#include "death_race_cockpit.h"
#include "death_race_arcade.h"
#include "death_race_rush.h"
#include "death_race_hazards.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

const char* deathRaceCarName(int car){return car==0?"BLUE":car==1?"RED":"GREEN";}
Vec4 deathRaceCarColor(int car){return car<2?pvpTeamColor(car):Vec4(.35f,.86f,.46f,1);}

void Game::deathRaceHud(){
    if(!deathRaceOn()||state==ST_PAUSE)return;const auto* p=pvpm.find(pvpLocalId());if(!p)return;const auto* car=deathRaceVehicle(p->id,true);if(!car)return;
    const int own=race.teamOf(p->id);
    if(own<0)return;
    if(raceRt.photo>0){
        const float k=std::min(width/1280.f,height/720.f);
        char margin[64];std::snprintf(margin,sizeof margin,"%s WINS BY %.2f S",race.winner>=0?deathRaceCarName(race.winner):"",raceRt.margin);
        hud.rect(0,0,float(width),64*k,{0,0,0,.92f});hud.rect(0,height-64*k,float(width),64*k,{0,0,0,.92f});
        hud.centered(fontBig,width*.5f,12*k,.5f*k,{1,.82f,.3f,1},"PHOTO FINISH");
        hud.centered(fontSmall,width*.5f,height-44*k,.6f*k,{1,1,1,1},margin);
        return;
    }
    const bool driver=race.roleOf(p->id)==DR_DRIVER;
    const auto& crew=race.cars[own];
    const auto& rival=race.cars[race.rivalOf(own)];
    const auto& a=crew.arcade;
    const float s=std::min(width/1280.f,height/720.f),w=360*s;
    // The driver's physical instruments occupy the lower center of the view.
    const float x=driver?width-w-24*s:width*.5f-w*.5f,y=driver?height-330*s:height-168*s;
    const Vec4 ink(.9f,.95f,1,1),gold(1,.77f,.25f,1),dim(.48f,.58f,.68f,1),team=deathRaceCarColor(own);
    if(!wpnMenuOpen){
        const float left=18*s,top=18*s,mw=154*s,mh=166*s;
        hud.rect(left,top,mw,mh,{.025f,.045f,.06f,.90f});
        auto map=[&](Vec3 point){return Vec2(left+mw*.5f+point.x*.48f*s,top+mh*.5f+point.z*.125f*s);};
        const auto& points=deathRaceTrack();
        for(size_t i=0;i+1<points.size();++i){const auto a=map(points[i].pos),b=map(points[i+1].pos);hud.line(a.x,a.y,b.x,b.y,5*s,{.28f,.35f,.40f,1});}
        for(int route=0;route<circuit::routeCount;++route){
            const auto& path=circuit::routes()[route];
            for(float d=path.begin;d<path.end;d+=14){
                const auto a=map(circuit::branch(route,d).pos),b=map(circuit::branch(route,std::min(path.end,d+14)).pos);
                hud.line(a.x,a.y,b.x,b.y,1.6f*s,crew.rush.route==route?gold:dim);
            }
        }
        for(int t=0;t<race.carCount;++t){
            const auto at=map(raceRt.visual[t].pos);
            if(race.potato.carrier==t)hud.rect(at.x-5*s,at.y-5*s,10*s,10*s,gold);
            hud.rect(at.x-3*s,at.y-3*s,6*s,6*s,deathRaceCarColor(t));
        }
        for(int i=0;i<DEATH_RACE_PICKUPS;++i)if(crew.pickupTimers[i]<=0){const auto& item=deathRacePickups()[i];const auto at=map(item.pos);const Vec3 color=deathRacePickupColor(item.kind);hud.rect(at.x-1.5f*s,at.y-1.5f*s,3*s,3*s,{color.x,color.y,color.z,1});}
        const auto start=map(deathRaceGate(0));hud.rect(start.x-5*s,start.y-1*s,10*s,2*s,gold);
        hud.text(fontSmall,left+8*s,top+7*s,.36f*s,ink,circuit::def().name);
        if(hazard::enabled(race)){
            for(float d=0;d<hazard::stormLength;d+=18){const auto at=map(deathRaceTrackAt(hazard::stormHead(race.time)-d).pos);hud.rect(at.x-3*s,at.y-3*s,6*s,6*s,{.93f,.66f,.30f,.75f});}
            for(int i=0;i<DeathRaceState::TRAPS;++i){const auto at=map(hazard::zone(i).pos);hud.ring(at.x,at.y,4*s,1.6f*s,hazard::armed(race,i)?Vec4(1,.2f,.12f,1):dim);}
        }
        hud.text(fontSmall,left+8*s,top+mh-18*s,.34f*s,pvpTeamColor(0),"BLUE");
        hud.text(fontSmall,left+mw-40*s,top+mh-18*s,.34f*s,pvpTeamColor(1),"RED");
        if(race.carCount==3)hud.text(fontSmall,left+mw*.5f-18*s,top+mh-18*s,.34f*s,deathRaceCarColor(2),"GREEN");
    }
    auto text=[&](float ox,float oy,const std::string& str,float size,Vec4 color){const float scale=std::min(size*s/24,(w-ox*s)/std::max(1.f,fontSmall.measure(str,1)));hud.text(fontSmall,x+ox*s,y+oy*s,scale,color,str);};
    const float charge=clampf(car->nitro/race.config.nitroCapacity,0,1);
    const Vec4 nitro=charge<.15f?Vec4(1,.4f,.18f,1):car->boosting?Vec4(.25f,.82f,1,1):Vec4(.2f,.65f,.95f,1);
    hud.rect(x-12*s,y-49*s,w+24*s,33*s,{.025f,.045f,.06f,.9f});
    hud.rect(x,y-27*s,w,6*s,{.10f,.15f,.2f,1});hud.rect(x,y-27*s,w*charge,6*s,nitro);
    if(charge>.99f||car->boosting){const float pulse=.15f+.18f*(.5f+.5f*std::sin(gameTime*(car->boosting?12:4)));hud.rect(x,y-30*s,w*charge,12*s,{nitro.x,nitro.y,nitro.z,pulse});}
    else if(car->speed>4&&charge>.02f){const float streak=std::fmod(gameTime*.35f,charge);hud.rect(x+w*streak,y-27*s,std::min(14*s,w*(charge-streak)),6*s,{.7f,.92f,1,.7f});}
    const Vec4 cyan(.23f,.86f,1,1),mint(.32f,1,.63f,1),orange(1,.44f,.18f,1),panel(.021f,.042f,.063f,.91f);
    const std::string sprint=keyName(g_set.key[ACT_SPRINT]);
    const std::string guard=keyName(g_set.key[ACT_GRENADE_TYPE]);
    if(a.jam>0)text(0,-45,"NITRO JAMMED  /  "+std::to_string(int(std::ceil(a.jam)))+" S",11,orange);
    else if(a.trackEvent==DR_FRENZY||crew.rush.revenge>0)text(0,-45,"FREE NITRO  /  HOLD "+sprint,11,gold);
    else if(a.burst>0)text(0,-45,"BURST  /  "+std::to_string(int(charge*100))+"% NITRO IN RESERVE",11,mint);
    else text(0,-45,std::string(car->boosting?"NITRO ACTIVE":car->drifting?"DRIFT / CHARGING":charge>.99f?"NITRO FULL":"NITRO")+"  "+std::to_string(int(charge*100))+"%  / "+sprint,11,nitro);
    const float mid=width*.5f;
    const float noticeScale=std::min(.50f*s,258*s/std::max(1.f,fontSmall.measure(raceRt.notice,1)));
    if(raceRt.noticeTime>0&&race.phase==DR_RACING&&!wpnMenuOpen&&a.warning<=0)
        hud.centered(fontSmall,mid,245*s,noticeScale,ink,raceRt.notice);
    hud.rect(x-12*s,y-10*s,w+24*s,138*s,{.025f,.045f,.06f,.90f});hud.rect(x-12*s,y-10*s,4*s,138*s,team);
    char line[180];const char* role=race.solo(own)?"SOLO / DRIVER + GUNNER":race.roleOf(p->id)==DR_DRIVER?"DRIVER":"REAR GUNNER";
    snprintf(line,sizeof line,"%s  /  %s",race.carCount==3?deathRaceCarName(own):p->team==0?"WARDEN":"RAVAGER",role);text(0,0,line,12,team);
    snprintf(line,sizeof line,"%03.0f KM/H     LAP %d / %d     GATE %02d / %d",std::fabs(car->speed)*3.6f,std::min(race.config.laps,car->passed/DEATH_RACE_GATES+1),race.config.laps,car->passed%DEATH_RACE_GATES,DEATH_RACE_GATES);text(0,21,line,12,ink);
    hud.rect(x,y+43*s,w,7*s,{.13f,.16f,.19f,1});hud.rect(x,y+43*s,w*clampf(car->health/race.config.health,0,1),7*s,car->health<race.config.health*.3f?Vec4(1,.22f,.13f,1):team);
    snprintf(line,sizeof line,"ARMOR %04.0f / %.0f",car->health,race.config.health);text(0,54,line,11,ink);
    auto name=[&](int id){const auto* q=pvpm.find(id);return q?q->name:std::string("SOLO");};
    text(0,73,"DRIVE: "+name(car->driver)+"   GUN: "+name(car->gunner),10,dim);
    text(0,94,sprint+" NITRO  "+keyName(g_set.key[ACT_JUMP])+" DRIFT  "+keyName(g_set.key[ACT_VEHICLE_SWAP])+" SWAP  "+keyName(g_set.key[ACT_KNIFE])+" CAMERA ("+(deathRaceViewState().chase?"CHASE":"COCKPIT")+")  HOLD "+keyName(g_set.key[ACT_PING])+" LOOK BACK  "+keyName(g_set.key[ACT_VEHICLE_RESET])+" RECOVER",9,dim);
    text(0,108,keyName(g_set.key[ACT_SLIDE])+" HORN   "+keyName(g_set.key[ACT_STREAK])+" TAUNT"+
         (!driver||race.solo(own)?"   HOLD "+keyName(g_set.key[ACT_CROUCH])+" REPAIR (NO SHOOTING)":std::string()),9,gold);
    if(!wpnMenuOpen){const float dx=x-100*s,dy=y+10*s;hud.rect(dx-13*s,dy-20*s,84*s,120*s,{.025f,.045f,.06f,.9f});
        auto condition=[](float hp,float maximum){const float u=clampf(hp/maximum,0,1);return u>.65f?Vec4(.3f,.85f,.66f,1):u>.2f?Vec4(1,.7f,.25f,1):Vec4(1,.23f,.16f,1);};
        hud.text(fontSmall,dx-5*s,dy-14*s,.32f*s,ink,"CONDITION");hud.rect(dx+8*s,dy+8*s,28*s,57*s,{.15f,.22f,.26f,1});
        hud.rect(dx+9*s,dy+8*s,26*s,8*s,condition(car->zones[DR_FRONT],race.config.zoneHealth));hud.rect(dx+9*s,dy+57*s,26*s,8*s,condition(car->zones[DR_REAR],race.config.zoneHealth));
        hud.rect(dx+8*s,dy+22*s,5*s,29*s,condition(car->zones[DR_LEFT],race.config.zoneHealth));hud.rect(dx+31*s,dy+22*s,5*s,29*s,condition(car->zones[DR_RIGHT],race.config.zoneHealth));
        for(int i=0;i<4;++i)hud.rect(dx+(i%2?39.f:-4.f)*s,dy+(i<2?13.f:49.f)*s,9*s,14*s,condition(car->tires[i],race.config.tireHealth));
        const std::string label=car->shield>0?"SHIELD "+std::to_string(int(std::ceil(car->shield)))+"s":car->health<race.config.health*.3f?"CRITICAL":"TIRES / HULL";
        hud.text(fontSmall,dx-7*s,dy+78*s,.30f*s,car->shield>0?nitro:ink,label);
    }
    const char* status=race.phase==DR_WAITING?"WAITING FOR BOTH TEAMS":car->respawn>0?"VEHICLE DESTROYED / RECOVERING":!car->driverAlive?"DRIVER DOWN / VEHICLE DISABLED":car->swap>0?"SWAPPING SEATS":car->repairing?"PIT CREW / REPAIRING":car->recover>0?"RECOVERING TO CHECKPOINT":race.phase==DR_COUNTDOWN?"START YOUR ENGINES":"";
    if(*status){snprintf(line,sizeof line,"%s%s",status,car->protect>0?" / SHIELDED":"");std::string message=line;if(car->respawn>0)message+=" / "+std::to_string(int(std::ceil(car->respawn)))+" S";hud.text(fontSmall,width*.5f-fontSmall.measure(message,16*s/24)*.5f,height*.28f,16*s/24,gold,message);}
    if(race.phase==DR_COUNTDOWN){
        const bool now=race.countdown<=raceArcade::launchWindow;
        const Vec4 light=now?mint:gold;
        hud.rect(width*.5f-138*s,height*.32f,276*s,98*s,panel);
        snprintf(line,sizeof line,"%d",int(std::ceil(race.countdown)));
        hud.centered(fontBig,width*.5f,height*.325f,.69f*s,light,line);
        for(int i=0;i<3;++i)hud.rect(width*.5f+(-83+58*i)*s,height*.32f+59*s,50*s,5*s,
            race.countdown<=3-i?light:Vec4(.22f,.26f,.31f,1));
        const auto gas=keyName(g_set.key[ACT_FORWARD]);
        const bool early=driver&&actDown(ACT_FORWARD)&&!a.launchArmed&&!now;
        hud.centered(fontSmall,width*.5f,height*.32f+74*s,.50f*s,light,
            a.launchArmed?"LAUNCH ARMED":!driver?"DRIVER LAUNCH":early?"RELEASE "+gas+" UNTIL GREEN":now?"PRESS "+gas+" NOW":"PRESS "+gas+" ON GREEN");
    }
    // Full-course strip: progress comes from validated checkpoints, never just
    // the nearest road segment. Two independent rows remain readable on ties.
    for(int t=0;t<race.carCount;t++){const float yy=125*s+t*(race.carCount==3?16:22)*s,bar=280*s,xx=width*.5f-bar*.5f;hud.rect(xx,yy,bar,7*s,{.08f,.12f,.16f,.9f});float u=clampf(deathRaceProgress(race.cars[t])/(deathRaceTrackLength()*race.config.laps),0,1);hud.rect(xx,yy,std::max(4*s,bar*u),7*s,deathRaceCarColor(t));
        snprintf(line,sizeof line,"%s  %02d/%02d",deathRaceCarName(t),race.cars[t].passed,race.config.laps*DEATH_RACE_GATES);hud.text(fontSmall,xx-100*s,yy-3*s,.40f*s,deathRaceCarColor(t),line);}
    const float progress=deathRaceProgress(crew),difference=progress-deathRaceProgress(rival);
    const int seconds=int(std::ceil(race.left));
    snprintf(line,sizeof line,"%02d:%02d  /  %s  %.0f M",seconds/60,seconds%60,std::fabs(difference)<1?"LEVEL":difference>0?"AHEAD":"BEHIND",std::fabs(difference));
    hud.centered(fontSmall,width*.5f,172*s,.5f*s,ink,line);
    if(race.phase==DR_RACING){
        int front=0;for(int t=1;t<race.carCount;++t)if(deathRaceProgress(race.cars[t])>deathRaceProgress(race.cars[front]))front=t;
        bool clear=true;for(int t=0;t<race.carCount;++t)clear&=t==front||deathRaceProgress(race.cars[front])-deathRaceProgress(race.cars[t])>2;
        if(clear)hud.centered(fontSmall,width*.5f,188*s,.40f*s,gold,front==own?std::string("BOUNTY ON YOU"):std::string("BOUNTY ON ")+deathRaceCarName(front)+" / HITS GIVE NITRO");
    }
    if(race.phase!=DR_RACING||wpnMenuOpen)return;
    deathRaceRushHud();

    // Shared car actions sit under the map so the sights stay clear for both seats.
    bool target=false;for(int u=0;u<race.carCount;++u)target|=u!=own&&raceArcade::pulseTarget(crew,race.cars[u]);
    auto meter=[&](int row,const std::string& label,const std::string& value,float amount,Vec4 color){
        const float xx=(row<3?18:209)*s,yy=(252+(row%3)*30)*s;
        hud.rect(xx,yy,186*s,28*s,panel);
        hud.rect(xx,yy+25*s,186*s*clampf(amount,0,1),3*s,color);
        const float scale=std::min(.44f*s,104*s/std::max(1.f,fontSmall.measure(label,1)));
        hud.text(fontSmall,xx+8*s,yy+6*s,scale,ink,label);
        hud.text(fontSmall,xx+178*s-fontSmall.measure(value,.42f*s),yy+6*s,.42f*s,color,value);
    };
    const auto& r=crew.rush;
    auto leftSecs=[](float t){return std::to_string(int(std::ceil(t)))+" S";};
    auto recharge=[&](float t){return leftSecs(t/(r.finalLap?2.f:1.f));};
    const bool usable=p->alive&&raceArcade::running(crew)&&crew.swap<=0;
    meter(0,keyName(g_set.key[ACT_GRENADE])+"  /  PULSE",!usable?"OFFLINE":a.pulseCooldown>0?recharge(a.pulseCooldown):target?"LOCK":"45 M MAX",
        1-a.pulseCooldown/raceArcade::pulseRecharge,!usable||a.pulseCooldown>0||!target?dim:orange);
    meter(1,guard+"  /  GUARD",!usable?"OFFLINE":crew.shield>0?"ACTIVE":a.guardCooldown>0?recharge(a.guardCooldown):"READY",
        1-a.guardCooldown/raceArcade::guardRecharge,usable&&(a.guardCooldown<=0||crew.shield>0)?mint:dim);
    if(a.draft>0)meter(2,"SLIPSTREAM",std::to_string(int(a.draft*100))+"%",a.draft,cyan);
    else if(a.pursuit*race.config.pursuitSpeed>=.005f)meter(2,"PURSUIT","+"+std::to_string(int(std::round(a.pursuit*race.config.pursuitSpeed*100)))+"%",a.pursuit,cyan);
    else if(car->drifting)meter(2,"DRIFT",car->driftTime>=raceArcade::driftThreshold?"RELEASE":"HOLD",car->driftTime/raceArcade::driftThreshold,gold);
    else if(a.burst>0)meter(2,"BURST",leftSecs(a.burst),a.burst/2,gold);

    const bool gunner=!driver||race.solo(own);
    const bool lock=gunner&&usable&&circuit::hookTarget(race,own);
    meter(3,keyName(g_set.key[ACT_GRIP])+"  /  HOOK",!usable?"OFFLINE":r.hook>0?"TOWING":r.hookCooldown>0?recharge(r.hookCooldown):
        !gunner?"GUNNER":lock?"LOCK":"90 M MAX",1-r.hookCooldown/circuit::hookRecharge,lock&&r.hookCooldown==0?cyan:dim);
    const bool oilReady=usable&&r.oils&&r.oilCooldown<=0&&crew.grounded&&crew.speed>=6;
    meter(4,keyName(g_set.key[ACT_VEHICLE_OIL])+"  /  OIL  x"+std::to_string(r.oils),!usable?"OFFLINE":!r.oils?"EMPTY":r.oilCooldown>0?recharge(r.oilCooldown):
        oilReady?"READY":"DRIVE",r.oils*.5f,oilReady?gold:dim);
    const auto window=circuit::window(race);
    if(window.active!=DR_NORMAL||window.seconds<=4){
        const char* names[]={"","FREE NITRO","PICKUP MAGNET","MOON GATES"};
        const bool live=window.active!=DR_NORMAL;
        const std::string label=std::string(live?"":"NEXT  /  ")+names[live?window.active:window.next]+"  "+leftSecs(window.seconds);
        hud.rect(width*.5f-125*s,83*s,250*s,28*s,panel);
        hud.rect(width*.5f-125*s,108*s,250*s*window.seconds/(live?raceArcade::eventTime:4),3*s,live?gold:cyan);
        hud.centered(fontSmall,width*.5f,89*s,.48f*s,live?gold:cyan,label);
    }
    const float toGate=(crew.passed+1)*deathRaceTrackLength()/DEATH_RACE_GATES-progress;
    if(a.warning>0){
        const bool shielded=crew.shield>=a.warning;
        const Vec4 col=shielded?mint:orange;
        const std::string defense=shielded?"GUARD ACTIVE":a.guardCooldown>0?"PULL AWAY":guard+" TO GUARD";
        const std::string alert="PULSE INCOMING  /  "+defense;
        const float scale=std::min(.50f*s,254*s/std::max(1.f,fontSmall.measure(alert,1)));
        hud.rect(mid-136*s,230*s,272*s,35*s,panel);
        hud.centered(fontSmall,mid,238*s,scale,col,alert);
        hud.rect(mid-136*s,262*s,272*s*a.warning/raceArcade::warningTime,3*s,col);
    }else if(!*status&&r.route<0&&deathRaceFork(crew.passed+1)&&toGate<85){
        hud.rect(width*.5f-138*s,196*s,276*s,24*s,panel);
        hud.centered(fontSmall,width*.5f-69*s,201*s,.47f*s,cyan,"LEFT  /  BURST");
        hud.centered(fontSmall,width*.5f+69*s,201*s,.47f*s,mint,"RIGHT  /  REPAIR");
    }else if(!*status&&raceRt.passBanner>0){
        const float u=raceRt.passBanner/1.5f;
        hud.rect(width*.5f-92*s,196*s,184*s,25*s,panel);
        hud.rect(width*.5f-92*s*u,219*s,184*s*u,2*s,gold);
        hud.centered(fontSmall,width*.5f,201*s,.49f*s,raceRt.leader==own?mint:orange,raceRt.leader==own?"OVERTAKE":"LEAD LOST");
    }
}
