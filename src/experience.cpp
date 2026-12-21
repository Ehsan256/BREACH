#include "game.h"
#include "armory_game.h"
#include "models.h"
#include "mapdef.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr int dummyId=-77;
const float ranges[]={5,10,20,30,50};
float flatDistance(const Vec3& a,const Vec3& b){Vec3 d=a-b;return std::sqrt(d.x*d.x+d.z*d.z);}
}

void Game::practiceReset(bool resetStats) {
    auto& x=experience;
    if(gameMode!=MODE_PRACTICE||pvpOn()||net.active())return;
    enemies.erase(std::remove_if(enemies.begin(),enemies.end(),[](const Enemy& e){return e.targetId==dummyId;}),enemies.end());
    x.anchor=player.pos;x.forward=Vec3(-std::sin(player.yaw),0,-std::cos(player.yaw));x.right=Vec3(-x.forward.z,0,x.forward.x);
    Vec3 target=x.anchor+x.forward*ranges[x.range];
    target.y=groundHeightAt(target.x,target.z,.34f,player.pos.y,STEP_HEIGHT);
    x.rangeReady=!circleBlocked(target.x,target.z,target.y,.34f,1.82f,0)&&
        target.x>bounds.minX+1&&target.x<bounds.maxX-1&&target.z>bounds.minZ+1&&target.z<bounds.maxZ-1&&
        lineOfSight(cameraPos(),target+Vec3(0,1.4f,0));
    if(x.rangeReady) {
        Enemy e;e.pos=target;e.passive=true;e.targetId=dummyId;e.type=ET_RIFLEMAN;e.seed=.37f;
        e.faceId=0;e.yaw=player.yaw+PI;e.health=e.maxHealth=100;e.netId=99001;
        e.armorMul=x.armor?.5f:1.f;e.lastSeen=target;
        enemies.push_back(e);
    } else addFeed("RANGE BLOCKED - FACE A CLEAR LANE AND PRESS F12",{1,.8f,.35f});
    if(resetStats){x.shotsBase=hfx.stats.shotsFired;x.hitsBase=hfx.stats.shotsHit;x.killsBase=kills;x.elapsed=x.recoilPeak=0;x.practiceHits=0;x.lastHitShot=-1;}
}

void Game::experienceUpdate(float dt) {
    if(state!=ST_PLAY)return;
    auto& x=experience;
    dt=clampf(dt,0,.1f);x.elapsed+=dt;
    x.threatSound=std::max(0.f,x.threatSound-dt);x.bombSound=std::max(0.f,x.bombSound-dt);
    auto hotkey=[&](int key){for(int binding:g_set.key)if(binding==key)return false;return pressed[key];};
    if(hotkey(VK_F2))x.help=!x.help;
    const bool practice=gameMode==MODE_PRACTICE&&!pvpOn()&&!net.active()&&!demo;
    if(practice) {
        bool change=false,reset=false;
        if(hotkey(VK_F6)){x.range=(x.range+1)%5;change=true;}
        if(hotkey(VK_F7)){x.moving=!x.moving;change=true;}
        if(hotkey(VK_F10)){x.armor^=1;change=true;}
        if(hotkey(VK_F12)){change=true;reset=true;}
        if(x.map!=mapIndex){   // the guided tutorial brings its own prompts and dummies: no field guide or range target there
            const char* key=mapDef(mapIndex).key;const bool guided=key&&std::string(key)=="tutorial";
            x.map=mapIndex;x.help=!guided;for(int binding:g_set.key)if(binding==VK_F2)x.help=false;change=reset=!guided;
        }
        if(change)practiceReset(reset);
        x.recoilPeak=std::max(x.recoilPeak,std::sqrt(player.recoilPitch*player.recoilPitch+player.recoilYaw*player.recoilYaw));
        for(auto& e:enemies)if(e.targetId==dummyId) {
            if(!e.alive&&e.deathTime>.6f){e.alive=true;e.health=e.maxHealth;e.deathTime=0;e.hitFlash=0;}
            if(e.alive&&x.moving) {
                Vec3 next=e.lastSeen+x.right*(std::sin(gameTime*1.25f)*2.5f);
                Vec3 d=next-e.pos;d.y=0;float travel=length(d);
                if(travel>.01f) {
                    Vec3 before=e.pos;
                    moveCircle(e.pos,.34f,d*(std::min(travel,dt*2.5f)/travel),1.82f,STEP_HEIGHT);
                    float ground=groundHeightAt(e.pos.x,e.pos.z,.34f,before.y,STEP_HEIGHT);
                    // Keep range targets on their chosen lane/floor instead of
                    // snapping off a roof edge while strafing.
                    if(std::fabs(ground-before.y)>STEP_HEIGHT||(!trav.waters.empty()&&trav.deepAt(e.pos.x,e.pos.z,ground)))e.pos=before;
                    else e.pos.y=ground;
                }
            }
        }
    }
    // Contracts are optional: wave progression never waits for a side objective.
    if(!net.active()&&!pvpOn()&&!demo&&player.health>0&&gameMode==MODE_SURVIVAL) {
        if(x.wave!=wave) {
            x.wave=wave;x.rallyActive=x.rallyDone=false;x.rallyProgress=0;
            x.rallyStage=0;x.rallyLeft=60;x.rallyInZone=x.rallyContested=false;
            x.scavenger=(wave/3)%2!=0;
            if(wave>1&&wave%3==2&&!waveClear&&findSupplyPoint(player.pos,x.rally)) {
                x.rallyStops[0]=x.rally;
                if(x.scavenger) {
                    for(int stop=1;stop<3;stop++) {
                        bool found=false;
                        for(int attempt=0;attempt<6&&!found;attempt++) {
                            Vec3 p;if(!findSupplyPoint(x.rallyStops[stop-1],p,12))continue;
                            found=true;for(int j=0;j<stop;j++)if(flatDistance(p,x.rallyStops[j])<6)found=false;
                            if(found)x.rallyStops[stop]=p;
                        }
                        if(!found){x.scavenger=false;break;}
                    }
                }
                x.rallyActive=true;
                addFeed(x.scavenger?"OPTIONAL: SCAVENGER RUN - COLLECT 3 CACHES / 60 SEC":"OPTIONAL: HOLD SUPPLY POINT 12 SEC / +150",{.4f,.9f,1});
            }
        }
        if(x.rallyActive&&!waveClear) {
            x.rallyLeft=std::max(0.f,x.rallyLeft-dt);
            Vec3 at=x.rally+Vec3(0,1,0);
            auto connected=[&](const Vec3& feet) {
                Vec3 d=at-(feet+Vec3(0,1,0));float dist=length(d),hit=0;Vec3 normal;
                return dist<.01f||!rayWorldGrid(feet+Vec3(0,1,0),d/dist,dist,hit,normal,true,CF_NO_PLAYER);
            };
            x.rallyInZone=flatDistance(player.pos,x.rally)<(x.scavenger?1.5f:3.f)&&
                std::fabs(player.pos.y-x.rally.y)<.7f&&connected(player.pos);
            x.rallyContested=false;
            for(const auto& e:enemies)if(e.alive&&!e.passive&&flatDistance(e.pos,x.rally)<5&&
                std::fabs(e.pos.y-x.rally.y)<1.2f&&connected(e.pos)){x.rallyContested=true;break;}
            if(x.rallyLeft<=0) {
                x.rallyActive=false;addFeed("CONTRACT EXPIRED - KEEP FIGHTING",{1,.8f,.35f});
            } else {
                if(x.rallyInZone&&!x.rallyContested)x.rallyProgress+=dt;
                else if(x.scavenger)x.rallyProgress=0;
                if(x.rallyProgress>=(x.scavenger?.75f:12.f)) {
                    if(x.scavenger&&++x.rallyStage<3) {
                        x.rally=x.rallyStops[x.rallyStage];x.rallyProgress=0;x.rallyInZone=false;
                        addFeed("CACHE "+std::to_string(x.rallyStage)+"/3 RECOVERED - NEXT CACHE MARKED",{.4f,.9f,1});
                        audio.play(SND_PICKUP,.4f);
                    } else {
                        x.rallyDone=true;x.rallyActive=false;score+=x.scavenger?250:150;
                        player.health=std::min(100.f,player.health+15);
                        if(x.scavenger)player.armor=std::min(ARMOR_MAX,player.armor+25);
                        for(int w=0;w<WEAPON_COUNT;w++)weapons[w].reserve=std::min(weaponMaxReserve(weapons[w], w),weapons[w].reserve+WEAPONS[w].startReserve/4);
                        addFeed(x.scavenger?"SCAVENGER RUN COMPLETE  +250 / AMMO / ARMOR":"SUPPLY POINT SECURED  +150 / RESUPPLIED",{.45f,1,.65f});
                        audio.play(SND_PICKUP,.6f);
                    }
                }
            }
        }
        if(waveClear&&x.rallyActive){x.rallyActive=false;addFeed("WAVE CLEAR - OPTIONAL CONTRACT CLOSED",{.4f,.9f,1});}
    } else x.rallyActive=false;
    if(pvpOn()&&pvpm.mode==PVP_SND&&pvpm.ms.planted&&pvpm.ms.roundLive&&x.bombSound<=0&&pvpm.rules) {
        auto sites=modeBombSites(*pvpm.rules);
        if(pvpm.ms.site>=0&&pvpm.ms.site<(int)sites.size()) {
            Vec3 at=sites[pvpm.ms.site]+Vec3(0,.5f,0);float d=length(at-cameraPos());
            if(d<35)audio.playAt(SND_UI,at,cameraPos(),cameraRight(),lineOfSight(cameraPos(),at)?.25f:.08f,1.2f);
        }
        x.bombSound=clampf(pvpm.ms.bombLeft/35.f,.18f,1.1f);
    }
}

void Game::experienceDraw(const Mat4& vp) {
    if(state!=ST_PLAY&&state!=ST_DEAD)return;
    auto& x=experience;const float ui=hudUi((float)width,(float)height),cx=width*.5f;
    const Vec4 white(.94f,.96f,.95f,1),gold(1,.82f,.35f,1),cyan(.4f,.9f,1,1);
    auto marker=[&](const Vec3& at,const std::string& text,const Vec4& color) {
        float px,py;bool visible;projectToScreen(vp,at,px,py,visible);
        if(!visible||py<145*ui||py>height-160*ui||px<230*ui||px>width-230*ui)return;
        float w=std::min(250.f,18.f+text.size()*7.f)*ui;
        hud.rect(px-w*.5f,py-3*ui,w,20*ui,{.015f,.025f,.03f,.8f});
        hud.centered(fontSmall,px,py,.36f*ui,color,text);
    };
    // The closest actionable grenade gets a shape and a word, including off-screen directions.
    const Grenade* danger=nullptr;float nearest=1e9f;
    for(const auto& g:grenadesList)if(g.alive&&g.type==GT_FRAG&&g.fuse>0) {
        if(net.active()&&!net.blastEligible(g.throwOwner,net.myId(),g.throwTeam))continue;
        float d=length(g.pos-cameraPos());
        if(d<std::max(8.f,g.radius)&&d<nearest&&lineOfSight(cameraPos(),g.pos+Vec3(0,.12f,0))){nearest=d;danger=&g;}
    }
    if(danger) {
        Vec3 d=normalize(danger->pos-cameraPos());float a=std::atan2(dot(d,cameraRight()),dot(d,cameraForward(false)));
        float px=cx+std::sin(a)*140*ui,py=height*.48f-std::cos(a)*85*ui;
        hud.line(px,py-9*ui,px-9*ui,py+7*ui,2*ui,gold);hud.line(px-9*ui,py+7*ui,px+9*ui,py+7*ui,2*ui,gold);hud.line(px+9*ui,py+7*ui,px,py-9*ui,2*ui,gold);
        hud.centered(fontSmall,px,py+12*ui,.38f*ui,gold,"GRENADE - MOVE");
    }
    if(scopeFade>.5f)return;
    if(x.rallyActive&&!wpnMenuOpen&&state==ST_PLAY) {
        const auto area=hudLayout((float)width,(float)height)[HE_OBJECTIVE];
        Vec3 d=x.rally-player.pos;d.y=0;
        float angle=std::atan2(dot(d,cameraRight()),dot(d,Vec3(-std::sin(player.yaw),0,-std::cos(player.yaw))));
        const char* direction=std::fabs(angle)<.55f?"AHEAD":std::fabs(angle)>2.5f?"BEHIND":angle>0?"RIGHT":"LEFT";
        std::string title=x.scavenger?"CACHE "+std::to_string(x.rallyStage+1)+"/3":"HOLD SUPPLY";
        std::string action=x.rallyContested?"CONTESTED":x.rallyInZone?(x.scavenger?"RECOVERING":"SECURING"):direction;
        std::string label=title+" / "+action+" / "+std::to_string((int)flatDistance(player.pos,x.rally))+" M / "+std::to_string((int)std::ceil(x.rallyLeft))+" S";
        Vec4 color=x.rallyContested?gold:cyan;
        hud.rect(area.x,area.y,area.w,area.h,{.015f,.025f,.03f,.9f});
        float scale=hudFit(.36f*ui,fontSmall.measure(label,.36f*ui),area.w-16*ui);
        hud.centered(fontSmall,area.cx(),area.y+3*ui,scale,color,label);
        float progress=x.scavenger?(x.rallyStage+clampf(x.rallyProgress/.75f,0,1))/3.f:clampf(x.rallyProgress/12,0,1);
        hud.rect(area.x+8*ui,area.b()-6*ui,area.w-16*ui,3*ui,{.2f,.27f,.3f,1});
        hud.rect(area.x+8*ui,area.b()-6*ui,(area.w-16*ui)*progress,3*ui,color);
        hudw::Waypoint w;w.pos=x.rally+Vec3(0,1.1f,0);w.label=title;w.color=color;w.ring=progress;hudWaypoint(vp,w);
    }
    // Enemy intent labels require actual sight and a nearby threat, never reveal through walls.
    const Enemy* threat=nullptr;float threatDistance=25;
    for(const auto& e:enemies)if(e.alive&&(!e.passive||net.active())&&(e.tele>0||e.swell>.25f)&&e.creature<0&&e.operatorId<0) {
        float d=length(e.pos-player.pos);if(d<threatDistance&&lineOfSight(cameraPos(),e.pos+Vec3(0,1.4f,0))){threat=&e;threatDistance=d;}
    }
    if(threat) {
        const char* intent=threat->type==ET_SNIPER?"SNIPER - TAKE COVER":threat->type==ET_BOSS?"HEAVY ATTACK - MOVE":"GRENADE WINDUP";
        if(threat->zombie)intent=threat->zKind==ZK_SPITTER?"ACID SPIT - MOVE":threat->zKind==ZK_TANK?"CHARGE - SIDESTEP":threat->zKind==ZK_ANCHOR?"ROOT ATTACK - MOVE":threat->zKind==ZK_TELEPORTER?"TELEPORT WINDUP":"SPECIAL ATTACK - MOVE";
        if(threat->swell>.25f)intent="EXPLODING - KEEP DISTANCE";
        marker(threat->pos+Vec3(0,2.1f*threat->scale,0),intent,gold);
    }
    if(pvpOn()&&pvpm.rules&&pvpm.mode==PVP_HP) {
        auto order=modeHillOrder(*pvpm.rules);
        if(!order.empty()) {
            int i=order[pvpm.ms.hpIndex%order.size()];const auto& p=pvpm.rules->points[i];
            hudw::Waypoint w;w.pos=p.pos+Vec3(0,1.6f,0);w.icon=ICON_HARDPOINT;w.color=pvpm.ms.hpContested?gold:cyan;
            w.label=std::string(pvpm.ms.hpContested?"CONTESTED ":"HILL ")+p.name;hudWaypoint(vp,w);
            if(pvpm.ms.hpLeft<=10){int n=order[(pvpm.ms.hpIndex+1)%order.size()];const auto& next=pvpm.rules->points[n];
                w.pos=next.pos+Vec3(0,1.6f,0);w.color=uitheme::DIM;w.label=std::string("NEXT ")+next.name;hudWaypoint(vp,w);}
        }
    }
    if(pvpOn()&&pvpm.rules&&pvpm.mode==PVP_DOM) {
        const auto* me=pvpm.find(pvpLocalId());
        for(size_t i=0;i<pvpm.rules->points.size();i++) {
            const auto& p=pvpm.rules->points[i];bool contested=i<pvpm.pts.size()&&pvpm.pts[i].present[0]&&pvpm.pts[i].present[1];
            const bool held=me&&i<pvpm.pts.size()&&pvpm.pts[i].owner==me->team;
            hudw::Waypoint w;w.pos=p.pos+Vec3(0,1.7f,0);w.icon=ICON_FLAG;w.color=contested?gold:held?uitheme::GREEN:cyan;
            w.label=std::string(contested?"CONTESTED ":held?"DEFEND ":"CAPTURE ")+p.name;
            if(i<pvpm.pts.size()&&std::fabs(pvpm.pts[i].progress)>0&&std::fabs(pvpm.pts[i].progress)<1)w.ring=std::fabs(pvpm.pts[i].progress);
            hudWaypoint(vp,w);
        }
    }
    if(pvpOn()&&pvpm.mode==PVP_KC) {
        const auto* me=pvpm.find(pvpLocalId());int shown=0;
        std::vector<const ModeTag*> tags;for(const auto& tag:pvpm.ms.tags)tags.push_back(&tag);
        std::sort(tags.begin(),tags.end(),[&](const ModeTag* a,const ModeTag* b){return length2(a->pos-player.pos)<length2(b->pos-player.pos);});
        for(const auto* tag:tags)if(shown++<2) {
            const bool deny=me&&tag->team==me->team;
            hudw::Waypoint w;w.pos=tag->pos+Vec3(0,.7f,0);w.icon=ICON_DOGTAG;w.color=deny?cyan:gold;w.label=deny?"DENY TAG":"CONFIRM TAG";w.edge=false;hudWaypoint(vp,w);
        }
    }
    if(net.active()) {
        NetStats stats=net.stats();
        if(net.status()!=NET_LOST&&(stats.lossPct>=5||stats.ping>=150)) {
            std::string label=stats.lossPct>=5?"PACKET LOSS - MOVEMENT MAY STUTTER":"HIGH PING";
            hud.centered(fontSmall,cx,145*ui,.4f*ui,gold,label);
        }
    }
    const bool practice=gameMode==MODE_PRACTICE&&!pvpOn()&&!net.active()&&!demo;
    if(practice) {
        int shots=std::max(0,hfx.stats.shotsFired-x.shotsBase),hits=x.practiceHits;
        char b[180];snprintf(b,sizeof b,"PRACTICE  %d M  /  %s  /  %s  |  %d SHOTS  %d HITS  %.0f%%  |  PEAK RECOIL %.1f DEG",
            (int)ranges[x.range],x.moving?"MOVING":"STATIC",x.armor?"ARMORED":"UNARMORED",shots,hits,shots?100.f*hits/shots:0.f,rad2deg(x.recoilPeak));
        hud.centered(fontSmall,cx,height-124*ui,.38f*ui,white,b);
        hud.centered(fontSmall,cx,height-104*ui,.34f*ui,cyan,"F6 RANGE   F7 MOVEMENT   F10 ARMOR   F12 RESET TARGET / REPORT   F2 HELP");
    }
    if(!x.help)return;
    const float k=g_hudTextScale;   // larger HUD text: the panel and its rows grow with it
    float w=std::min(540*ui*k,float(width)-32*ui),h=208*ui*k,left=cx-w*.5f,top=height*.5f-h*.5f;
    hud.rect(left,top,w,h,{.015f,.025f,.03f,.94f});
    auto line=[&](int row,const std::string& text,const Vec4& color){hud.text(fontSmall,left+18*ui,top+(16+row*23)*k*ui,hudFit(.43f*ui,fontSmall.measure(text,.43f*ui),w-36*ui),color,text);};
    line(0,"FIELD GUIDE  /  F2 CLOSE",gold);
    line(1,keyName(g_set.key[ACT_FIRE])+" FIRE   "+keyName(g_set.key[ACT_AIM])+" AIM   "+keyName(g_set.key[ACT_RELOAD])+" RELOAD",white);
    line(2,keyName(g_set.key[ACT_SPRINT])+" SPRINT   "+keyName(g_set.key[ACT_CROUCH])+" CROUCH   "+keyName(g_set.key[ACT_JUMP])+" JUMP / MANTLE",white);
    line(3,keyName(g_set.key[ACT_WEAPON_MENU])+" WEAPONS   "+keyName(g_set.key[ACT_INSPECT])+" INSPECT   E INTERACT",white);
    std::string goal=gameMode==MODE_EXTRACTION?"FOLLOW OBJECTIVES / HOLD E: INTERACT OR REVIVE":gameMode==MODE_ZOMBIE?"OPTIONAL TRIALS: RELAY / SUPPLIES / RUNNER SURGE":gameMode==MODE_SURVIVAL?"OPTIONAL CONTRACTS: HOLD SUPPLY / COLLECT 3 CACHES":"SCORE THE OBJECTIVE / TAB: MATCH DETAILS";
    if(practice)goal="AIM AT THE TARGET / F12 RESETS THE SHOOTING REPORT";
    else if(pvpOn()&&pvpm.mode==PVP_INFECTION)goal="HUMANS: SURVIVE THE TIMER / INFECTED: CONVERT EVERY HUMAN";
    else if(pvpOn()&&pvpm.mode==PVP_EVOLUTION)goal="KILL WITH THE ASSIGNED GUN TO ADVANCE / FINAL KATANA KILL WINS";
    else if(pvpOn())goal=PVP_MODE_DESC[pvpm.mode];
    line(4,goal,cyan);
    line(5,keyName(g_set.key[ACT_SPRINT])+" SPRINT + "+keyName(g_set.key[ACT_JUMP])+" JUMP + "+keyName(g_set.key[ACT_KNIFE])+" DROPKICK: LAUNCHES + KNOCKS DOWN ENEMIES, COSTS HALF YOUR STAMINA (HOST CAN SET OFF/NORMAL/HEAVY)",white);
    line(6,"SETTINGS: HUD SIZE / CAMERA EFFECTS / KEY BINDINGS",white);
    line(7,practice?"FACE A CLEAR LANE / F12 TO PLACE YOUR TARGET":pvpOn()&&pvpm.mode==PVP_INFECTION?
        "INFECTED: TAP FIRE CLAW, HOLD LUNGE / G ABILITY / RIGHT-CLICK LISTEN":pvpOn()&&pvpm.mode==PVP_EVOLUTION?
        "HUD SHOWS CURRENT + NEXT GUN / DEATH KEEPS YOUR STAGE / TAB SCORES":gameMode==MODE_ZOMBIE?
        "TRIALS: TEAM AMMO + HEALTH / HOST: MATCH SETTINGS FOR ALLIES":x.rallyActive?
        (x.scavenger?"STAND WITHIN 1.5 M OF EACH CACHE / CLEAR NEARBY ENEMIES":"STAND WITHIN 3 M FOR 12 SEC / CLEAR NEARBY ENEMIES"):
        "F3 PERFORMANCE GRAPH   F4 LAN STATUS   TAB SCORES",white);
}
