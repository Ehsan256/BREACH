#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace {
float flat(const Vec3& a,const Vec3& b){Vec3 d=a-b;return std::sqrt(d.x*d.x+d.z*d.z);}
const char* modifierName(int m){return m==1?"PLATED HORDE / AIM FOR HEADS":m==2?"POWER FAILURE / USE YOUR FLASHLIGHT":m==3?"ASH FRONT / KEEP THE SQUAD CLOSE":"CLEAR CONDITIONS";}
const char* supportActionName(int action){return action==WSA_DEFENSE?"DEPLOY TEAM SENTRY / 45 SEC":action==WSA_AMMO?"TEAM RESERVE AMMO": "REPAIR TEAM SENTRY";}
}

namespace {
bool readSupportSnapshot(const std::string& line,WaveSupportState& in,int& seq,int& points) {
    if(line.size()>550||line.rfind("ZW S ",0)!=0)return false;
    int pending=0;unsigned seed=0;char tail;
    const int fields=sscanf(line.c_str(),"ZW S %d %d %u %d %d %f %f %f %f %f %f %f %f %d %d %d %f %d %d %f %f %d %d %c",&in.epoch,&seq,&seed,&in.wave,&in.modifier,&in.clock,&in.station.x,&in.station.y,&in.station.z,&in.defense.hp,&in.defense.expire,&in.ready,&in.ammoReady,&in.supply,&pending,&in.eliteKind,&in.eliteAt,&in.eliteNet,&points,&in.defense.yaw,&in.defense.pitch,&in.defense.ammo,&in.defense.shots,&tail);
    if(fields!=23||in.defense.ammo<0||in.defense.ammo>PAID_SENTRY_ROUNDS||in.defense.shots<0||in.defense.shots>PAID_SENTRY_ROUNDS||!std::isfinite(in.defense.pitch)||std::fabs(in.defense.pitch)>1.5f||in.epoch<1||seq<1||in.wave<0||in.modifier<0||in.modifier>3||in.supply<0||pending<0||pending>1||in.eliteKind<-1||in.eliteKind>=ZK_COUNT||points<0)return false;
    for(float number:{in.clock,in.station.x,in.station.y,in.station.z,in.defense.hp,in.defense.expire,in.ready,in.ammoReady,in.eliteAt,in.defense.yaw})if(!std::isfinite(number)||std::fabs(number)>10000000)return false;
    if(in.defense.hp<0||in.defense.hp>150||in.clock<0)return false;
    in.seed=seed;in.elitePending=pending!=0;in.defense.id=-1;in.defense.pos=in.station;
    in.sequence=in.seen=seq;in.placed=in.received=true;return true;
}
}

bool Game::waveSupportActive() const {return gameMode==MODE_ZOMBIE&&!pvpOn()&&!demo;}

void Game::waveSupportReset() {
    waveSupport=WaveSupportState();
    if(net.active()&&!net.isHost())return;
    static unsigned serial=1;
    waveSupport.epoch=(int)((GetTickCount()&0x3fffffffu)+serial++);
    waveSupport.seed=waveEncounterHash((uint32_t)waveSupport.epoch,mapIndex+1);
    waveSupport.defense.hp=0;waveSupport.defense.expire=0;
}

void Game::waveSupportStart() {
    if(!waveSupportActive()||(net.active()&&!net.isHost()))return;
    auto& s=waveSupport;if(!s.epoch)waveSupportReset();
    if(!s.placed) {
        // The deployment floor is already player-safe; resolve its small offset
        // using the same capsule motion as players rather than guessing a wall.
        s.station=playerSpawn;moveCircle(s.station,.38f,{2,0,0},1.82f);s.placed=true;
    }
    s.wave=wave;s.eliteNet=0;s.elitePending=false;s.eliteKind=-1;
    const uint32_t roll=waveEncounterHash(s.seed,wave);
    s.modifier=wave>=3&&wave%5!=0?(int)(roll%4):0;
    // Native captures opt into a deterministic production scene without
    // affecting ordinary play or the read-only screenshot profile.
    if(!shotPath.empty())if(const char* capture=getenv("MW4_WAVE_SUPPORT_SHOT")) {
        int modifier=1,open=1;sscanf(capture,"%d,%d",&modifier,&open);
        s.modifier=clampInt(modifier,0,3);s.seed=0x5A1700u+s.modifier;s.open=open!=0;
        player.pos=s.station+Vec3(0,0,2.5f);player.vel={};player.yaw=0;player.pitch=-.15f;
        score=4000;bannerTimer=0;experience.help=false;upg.open=false;wpnMenuOpen=false;
        logLine("[wave-support-probe] modifier=%d menu=%d capture=1",s.modifier,s.open?1:0);
    }
    if(wave>=6&&wave%5!=0&&((roll>>5)%3)==0&&(shotPath.empty()||!getenv("MW4_WAVE_SUPPORT_SHOT"))) {
        s.eliteKind=(roll&128)?ZK_TANK:ZK_HOST;s.elitePending=true;s.eliteAt=s.clock+2;
        addFeed(s.eliteKind==ZK_TANK?"HEAVY BREACH INBOUND / HEADSHOTS + DODGE THE CHARGE":"BROOD CARRIER INBOUND / KILL THE SOURCE BEFORE IT SPAWNS",{1,.65f,.3f});
    }
    if(s.modifier)addFeed(modifierName(s.modifier),{.65f,.9f,1});
    waveSupportSync(true);
}

float Game::waveEncounterFog() const {return waveSupportActive()&&waveSupport.wave==wave&&waveSupport.modifier==3?std::max(fogDensity,.026f):fogDensity;}
float Game::waveEncounterLight() const {return waveSupportActive()&&waveSupport.wave==wave&&waveSupport.modifier==2?.62f:1.f;}

void Game::waveEncounterSpawn(Enemy& e) {
    auto& s=waveSupport;if(!waveSupportActive()||s.wave!=wave)return;
    // An elite consumes an ordinary spawn slot and keeps its kind's existing
    // health/damage tables. It never adds a second health scaling system.
    if(s.elitePending&&(s.clock>=s.eliteAt||toSpawn<=1)&&wave%5!=0) {
        e=makeZombie(s.eliteKind,e.pos);e.zVariant=3;s.elitePending=false;s.eliteNet=e.netId;
        addFeed(s.eliteKind==ZK_TANK?"HEAVY BREACH / EXPOSED HEAD / WATCH ITS WINDUP":"BROOD CARRIER / PRIORITIZE THE SOURCE",{1,.55f,.25f});
        waveSupportSync(true);
    } else if(s.modifier==1&&e.zKind==ZK_SHAMBLER&&e.zVariant==0&&waveEncounterHash(s.seed^e.netId,wave)%3==0) {
        e.zVariant=2;e.armorMul=.35f;
    }
}

void Game::waveSupportGrant() {
    auto& s=waveSupport;if(s.supply<=s.appliedSupply)return;
    s.appliedSupply=s.supply;
    if(player.health<=0)return;
    for(int w=0;w<WEAPON_COUNT;w++)weapons[w].reserve=std::min(weaponMaxReserve(weapons[w],w),weapons[w].reserve+WEAPONS[w].startReserve/2);
    addFeed("TEAM AMMUNITION DELIVERED",{.45f,1,.65f});
}

bool Game::waveSupportBuy(int buyer,int epoch,int life,int sequence,int action) {
    auto& s=waveSupport;
    if(!waveSupportActive()||(net.active()&&!net.isHost())||(!net.active()&&buyer!=0)||!s.placed||epoch!=s.epoch||sequence<=0||sequence>10000000||sequence<=s.requests[buyer])return false;
    if(state!=ST_PLAY&&state!=ST_DEAD&&!(state==ST_PAUSE&&net.active()))return false;
    Vec3 feet=player.pos;bool living=player.health>0&&(state==ST_PLAY||(state==ST_PAUSE&&net.active()));
    if(net.active()&&buyer!=net.myId()) {
        const auto* peer=net.findById(buyer);if(!peer||life!=peer->pvpLife)return false;
        feet={peer->x,peer->y,peer->z};living=peer->alive;
    } else if(net.active()) {const auto* me=net.findById(buyer);if(!me||life!=me->pvpLife)return false;}
    // A sequence is consumed even when the purchase is rejected. Replaying an
    // old request after funds/cooldowns change must never become a new buy.
    s.requests[buyer]=sequence;
    const int cost=waveSupportCost(action);
    const bool range=flat(feet,s.station)<=3.f&&std::fabs(feet.y-s.station.y)<.9f&&lineOfSight(feet+Vec3(0,1,0),s.station+Vec3(0,1,0));
    auto reject=[&](const char* why){if(!net.active()||buyer==net.myId()){s.message=why;s.messageTime=2.5f;}else net.sendToPlayer(buyer,"ZW D "+std::to_string(s.epoch)+" "+std::to_string(sequence));return false;};
    if(!living||!range)return reject("MOVE NEXT TO THE TEAM SUPPORT STATION");
    if(cost<=0||score<cost)return reject("NOT ENOUGH TEAM POINTS");
    if(s.clock<s.ready)return reject("SUPPORT IS RECHARGING");
    const bool defense=s.defense.hp>0&&s.defense.expire>s.clock;
    if(action==WSA_DEFENSE&&defense)return reject("SENTRY ALREADY DEPLOYED");
    if(action==WSA_AMMO&&s.clock<s.ammoReady)return reject("TEAM AMMO COOLDOWN / 45 SEC");
    if(action==WSA_REPAIR&&(!defense||s.defense.hp>=150))return reject("NO DAMAGED ACTIVE SENTRY TO REPAIR");
    score-=cost;s.ready=s.clock+2;
    if(action==WSA_DEFENSE) {
        s.defense=ModeSentry();s.defense.id=-1;s.defense.pos=s.station;s.defense.owner=buyer;s.defense.hp=SENTRY_MAX_HP;s.defense.ammo=PAID_SENTRY_ROUNDS;s.defense.expire=s.clock+45;
        addFeed("TEAM SENTRY ACTIVE / 45 SEC",{.45f,1,.65f});
    } else if(action==WSA_AMMO) {s.supply++;s.ammoReady=s.clock+45;waveSupportGrant();}
    else {s.defense.hp=150;addFeed("TEAM SENTRY REPAIRED / LIFETIME UNCHANGED",{.45f,1,.65f});}
    s.message="TEAM SUPPORT PURCHASED";s.messageTime=2.5f;waveSupportSync(true);return true;
}

std::string Game::waveSupportEncode() const {
    const auto& s=waveSupport;char line[450];
    snprintf(line,sizeof line,"ZW S %d %d %u %d %d %.3f %.2f %.2f %.2f %.2f %.3f %.3f %.3f %d %d %d %.3f %d %d %.3f %.3f %d %d",s.epoch,s.sequence+1,s.seed,s.wave,s.modifier,s.clock,s.station.x,s.station.y,s.station.z,s.defense.hp,s.defense.expire,s.ready,s.ammoReady,s.supply,s.elitePending?1:0,s.eliteKind,s.eliteAt,s.eliteNet,score,s.defense.yaw,s.defense.pitch,s.defense.ammo,s.defense.shots);
    return line;
}
void Game::waveSupportSync(bool reliable) {
    if(!waveSupportActive()||!net.isHost()||!waveSupport.placed)return;
    const std::string line=waveSupportEncode();++waveSupport.sequence;net.sendExtraction(line,reliable);
}
bool Game::waveSupportRestore(const std::string& line) {
    WaveSupportState restored;int sequence=0,points=0;
    if(!readSupportSnapshot(line,restored,sequence,points))return false;
    restored.appliedSupply=restored.supply; // Old team ammo grants are already reflected in the checkpoint.
    waveSupport=restored;score=points;return true;
}

bool Game::waveSupportLine(const std::string& line) {
    if(!waveSupportActive()||!net.active()||net.isHost()||line.rfind("ZW ",0)!=0)return false;
    auto& s=waveSupport;
    if(line.rfind("ZW D ",0)==0){int epoch,request;if(sscanf(line.c_str(),"ZW D %d %d",&epoch,&request)==2&&epoch==s.epoch){s.message="PURCHASE DENIED / CHECK RANGE, POINTS OR COOLDOWN";s.messageTime=3;}return true;}
    WaveSupportState in;int seq=0,points=0;
    if(!readSupportSnapshot(line,in,seq,points)||(s.received&&in.epoch<s.epoch)||(in.epoch==s.epoch&&seq<=s.seen))return false;
    const bool first=!s.received||in.epoch!=s.epoch;
    if(first){const bool open=s.open;s=WaveSupportState();s.open=open;s.appliedSupply=in.supply;}
    s.epoch=in.epoch;s.seen=seq;s.seed=in.seed;s.wave=in.wave;s.modifier=in.modifier;s.clock=in.clock;s.station=in.station;s.placed=s.received=true;
    s.defense.id=-1;s.defense.pos=s.station;s.defense.hp=in.defense.hp;s.defense.expire=in.defense.expire;s.defense.yaw=in.defense.yaw;s.defense.pitch=in.defense.pitch;s.defense.ammo=in.defense.ammo;s.defense.shots=in.defense.shots;s.ready=in.ready;s.ammoReady=in.ammoReady;
    s.supply=in.supply;s.elitePending=in.elitePending;s.eliteKind=in.eliteKind;s.eliteAt=in.eliteAt;s.eliteNet=in.eliteNet;score=points;
    waveSupportGrant();return true;
}

void Game::waveSupportNet() {
    if(!waveSupportActive())return;
    if(net.isHost())for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();) {
        if(it->line.rfind("MI ZS ",0)!=0){++it;continue;}
        int epoch,life,sequence,action;char tail;
        if(sscanf(it->line.c_str(),"MI ZS %d %d %d %d %c",&epoch,&life,&sequence,&action,&tail)==4)waveSupportBuy(it->player,epoch,life,sequence,action);
        it=net.evModeIn.erase(it);
    }
    else for(auto it=net.evExtraction.begin();it!=net.evExtraction.end();) {
        if(it->rfind("ZW ",0)!=0){++it;continue;}waveSupportLine(*it);it=net.evExtraction.erase(it);
    }
}

void Game::waveSupportUpdate(float dt) {
    if(!waveSupportActive())return;
    auto& s=waveSupport;dt=clampf(dt,0,.1f);s.clock+=dt;s.messageTime=std::max(0.f,s.messageTime-dt);
    waveSupportNet();
    if(net.active()&&!net.isHost())return;
    if(!s.placed)return;
    if(s.defense.hp>0&&s.defense.expire>s.clock) {
        s.defense.fireCd-=dt;Enemy* target=nullptr;float best=28;
        for(auto& e:enemies)if(e.alive&&!e.coopBotId) {
            const float distance=flat(e.pos,s.defense.pos);
            if(distance<2.3f&&std::fabs(e.pos.y-s.defense.pos.y)<1.5f&&lineOfSight(e.pos+Vec3(0,1,0),s.defense.pos+Vec3(0,.6f,0)))s.defense.hp=std::max(0.f,s.defense.hp-(e.zKind==ZK_TANK||e.zKind==ZK_BRUTE?30.f:18.f)*dt);
            if(distance<best&&lineOfSight(s.defense.pos+Vec3(0,1,0),e.pos+Vec3(0,1.1f,0))){target=&e;best=distance;}
        }
        s.defense.target=target&&s.defense.ammo>0?target->netId:-1;
        if(target&&s.defense.hp>0&&s.defense.ammo>0) {
            const Vec3 d=target->pos+Vec3(0,1.1f,0)-(s.defense.pos+Vec3(0,1.13f,0));
            const float yaw=std::atan2(d.z,d.x),pitch=std::atan2(d.y,std::sqrt(d.x*d.x+d.z*d.z));
            const float turn=std::remainder(yaw-s.defense.yaw,2*PI);
            s.defense.yaw+=clampf(turn,-dt*3.5f,dt*3.5f);s.defense.pitch=clampf(s.defense.pitch+clampf(pitch-s.defense.pitch,-dt*2.5f,dt*2.5f),-.55f,.8f);
            if(s.defense.fireCd<=0&&std::fabs(turn)<.18f&&std::fabs(pitch-s.defense.pitch)<.12f) {
                s.defense.fireCd=.20f;s.defense.ammo--;s.defense.shots++;
                const bool credited=creditKill;creditKill=false;damageEnemy(*target,18.3f*(waveScaling?zbal::gunWaveScale(wave):1.f)*pveDamageMul(),false,target->pos+Vec3(0,1.1f,0),false,0);creditKill=credited;
            }
        }else if(s.defense.ammo>0){s.defense.yaw+=dt*.35f;s.defense.pitch*=std::max(0.f,1-dt*2);}
    }
    if(s.eliteNet) {
        bool alive=false;for(const auto& e:enemies)if(e.netId==s.eliteNet&&e.alive)alive=true;
        if(!alive){s.eliteNet=0;addFeed("ELITE CLEARED / KEEP THE HORDE UNDER CONTROL",{.5f,1,.7f});waveSupportSync(true);}
    }
    s.sync-=dt;const int joined=net.active()?net.peerCount():1;
    if(s.sync<=0||s.joined!=joined){const bool reliable=s.joined!=joined;s.joined=joined;s.sync=.5f;waveSupportSync(reliable);}
}

void Game::waveSupportInput() {
    if(!waveSupportActive()||state!=ST_PLAY||player.health<=0||!waveSupport.placed)return;
    auto& s=waveSupport;
    if(upg.open||wpnMenuOpen||msUi.open||gadgetPickOpen){s.open=false;return;}
    if(cooking||throwTimer>0||meleeTimer>0)return;
    if(flat(player.pos,s.station)>3.f||std::fabs(player.pos.y-s.station.y)>.9f){s.open=false;return;}
    if(pressed['E']){s.open=!s.open;pressed['E']=false;}
    if(!s.open)return;
    if(pressed[VK_LEFT]||pressed[VK_RIGHT]){coopTactics.page=1-coopTactics.page;s.selected=0;}
    const int choices=coopTactics.page?4:3;
    if(pressed[VK_UP])s.selected=(s.selected+choices-1)%choices;
    if(pressed[VK_DOWN])s.selected=(s.selected+1)%choices;
    if(pressed[VK_RETURN]) {
        if(coopTactics.page) {
            int target=0;float nearest=3.5f;
            for(const auto& b:coopTactics.builds)if(b.kind<2&&flat(player.pos,b.pos)<nearest){target=b.id;nearest=flat(player.pos,b.pos);}
            coopTacticsSend(s.selected+4,{},target);
            pressed[VK_RETURN]=false;return;
        }
        const int action=s.selected+1,sequence=++s.request;
        const auto* me=net.active()?net.findById(net.myId()):nullptr;const int life=me?me->pvpLife:0;
        if(net.active()&&!net.isHost())net.sendModeInput("MI ZS "+std::to_string(s.epoch)+" "+std::to_string(life)+" "+std::to_string(sequence)+" "+std::to_string(action));
        else waveSupportBuy(net.active()?net.myId():0,s.epoch,life,sequence,action);
        pressed[VK_RETURN]=false;
    }
}

void Game::waveSupportDrawWorld() {
    if(!waveSupportActive()||!waveSupport.placed)return;
    const auto& s=waveSupport;sceneShader.set1i("uUseTex",0);
    auto box=[&](const Vec3& c,const Vec3& dimensions,const Vec3& color){sceneShader.setMat4("uModel",Mat4::translation(c)*Mat4::scaling(dimensions));sceneShader.set3f("uBaseColor",color);cubeMesh.draw();};
    const bool defended=s.defense.hp>0&&s.defense.expire>s.clock;
    if(defended) {
        box(s.station+Vec3(0,.015f,0),{1.45f,.03f,1.45f},{.10f,.14f,.14f});
        box(s.station+Vec3(.68f,.035f,0),{.045f,.012f,1.30f},{.2f,.9f,.65f});
        box(s.station+Vec3(-.68f,.035f,0),{.045f,.012f,1.30f},{.2f,.9f,.65f});
        sentryDraw(s.defense,s.clock);
    } else {
        box(s.station+Vec3(0,.25f,0),{.85f,.5f,.65f},{.12f,.22f,.19f});
        box(s.station+Vec3(0,.52f,0),{.9f,.05f,.7f},{.2f,.9f,.65f});
    }
}

void Game::waveSupportHud(const Mat4& vp) {
    if(!waveSupportActive()||(state!=ST_PLAY&&state!=ST_DEAD)||scopeFade>.5f)return;
    if(hfx.sum.t>0&&!waveSupport.open)return;
    const auto& s=waveSupport;const auto layout=hudLayout((float)width,(float)height);const float u=layout.ui,cx=width*.5f;
    const bool activeBoss=std::any_of(enemies.begin(),enemies.end(),[](const Enemy& enemy){return enemy.alive&&!enemy.zombie&&enemy.type==ET_BOSS;});
    if(!activeBoss&&s.wave==wave&&(s.modifier||s.elitePending||s.eliteNet)) {
        const auto& zone=layout[HE_BOSS];const bool elite=s.elitePending||s.eliteNet;
        const std::string title=s.modifier?modifierName(s.modifier):"ELITE ENCOUNTER";
        const float scale=hudFit(.34f*u,fontSmall.measure(title,.34f*u),zone.w-16*u);
        hud.rect(zone.x,zone.y,zone.w,(elite?43.f:23.f)*u,{.025f,.025f,.035f,.87f});
        hud.centered(fontSmall,cx,zone.y+4*u,scale,{1,.77f,.4f,1},title);
        if(elite) {
            const std::string counter=s.eliteKind==ZK_TANK?"HEAVY / EXPOSED HEAD / DODGE THE CHARGE":"BROOD / KILL THE SOURCE BEFORE IT SPAWNS";
            const std::string line=s.elitePending?"IN "+std::to_string(std::max(0,(int)std::ceil(s.eliteAt-s.clock)))+"s / "+counter:counter;
            const float small=hudFit(.30f*u,fontSmall.measure(line,.30f*u),zone.w-16*u);
            hud.centered(fontSmall,cx,zone.y+23*u,small,{1,.77f,.4f,1},line);
        }
    }
    if(!s.placed)return;
    for(const auto& enemy:enemies)if(enemy.alive&&enemy.zombie&&(enemy.zVariant==2||enemy.zVariant==3)&&flat(player.pos,enemy.pos)<32&&lineOfSight(cameraPos(),enemy.pos+Vec3(0,1.4f,0))) {
        float px,py;bool onScreen;projectToScreen(vp,enemy.pos+Vec3(0,2.2f*enemy.scale,0),px,py,onScreen);
        const float markerTop=(bannerTimer>0?layout[HE_BANNER].b():layout[HE_BOSS].b())+5*u;
        if(onScreen&&py>markerTop)hud.centered(fontSmall,px,py,.3f*u,{1,.75f,.35f,1},enemy.zVariant==2?"PLATED / HEAD EXPOSED":enemy.zKind==ZK_TANK?"HEAVY / DODGE CHARGE":"BROOD / KILL THE SOURCE");
    }
    float x,y;bool visible;projectToScreen(vp,s.station+Vec3(0,1.7f,0),x,y,visible);
    const float markerTop=(bannerTimer>0?layout[HE_BANNER].b():layout[HE_BOSS].b())+5*u;
    if(visible&&y>markerTop&&flat(player.pos,s.station)<35)hud.centered(fontSmall,x,y,.34f*u,{.4f,1,.75f,1},"TEAM SUPPORT / "+std::to_string((int)flat(player.pos,s.station))+"m");
    if(state!=ST_PLAY||flat(player.pos,s.station)>3||std::fabs(player.pos.y-s.station.y)>.9f)return;
    const auto area=layout[HE_PROMPT];
    if(!s.open){hud.centered(fontSmall,cx,area.y,.4f*u,{.5f,1,.75f,1},"[E] TEAM SUPPORT / SHARED POINTS "+std::to_string(score));return;}
    const bool fieldwork=coopTactics.page!=0;
    const float panelHeight=fieldwork?252.f:218.f,top=height*.5f-panelHeight*.5f*u;
    hud.rect(cx-270*u,top,540*u,panelHeight*u,{.012f,.025f,.035f,.96f});
    hud.centered(fontSmall,cx,top+16*u,.65f*u,{.5f,1,.75f,1},std::string(fieldwork?"FIELDWORK / ":"TEAM SUPPORT / ")+std::to_string(score)+" POINTS");
    const bool defense=s.defense.hp>0&&s.defense.expire>s.clock;
    std::string status=defense?"SENTRY "+std::to_string((int)s.defense.hp)+" HP / "+std::to_string(s.defense.ammo)+" RDS / "+std::to_string((int)std::ceil(s.defense.expire-s.clock))+"s":"NO ACTIVE SENTRY";
    status+=s.ammoReady>s.clock?" / AMMO "+std::to_string((int)std::ceil(s.ammoReady-s.clock))+"s":" / AMMO READY";
    if(fieldwork)status="BUILD IN FRONT / REPAIR OR CLEAR NEAREST DEFENSE";
    const float small=hudFit(.42f*u,fontSmall.measure(status,.42f*u),504*u);
    hud.centered(fontSmall,cx,top+40*u,small,{.7f,.85f,.8f,1},status);
    const char* fieldNames[]={"BUILD BARRICADE / 350","BUILD ARC TRAP / 500","REPAIR NEAREST / 150","CLEAR NEAREST / FREE"};
    for(int i=0;i<(fieldwork?4:3);i++) {
        if(i==s.selected)hud.rect(cx-258*u,top+(60+i*34)*u,516*u,31*u,{.1f,.25f,.22f,.9f});
        hud.text(fontSmall,cx-244*u,top+(65+i*34)*u,.52f*u,{.9f,.95f,.94f,1},fieldwork?fieldNames[i]:std::string(supportActionName(i+1))+" / "+std::to_string(waveSupportCost(i+1)));
    }
    hud.centered(fontSmall,cx,top+(fieldwork?213:179)*u,.38f*u,{.65f,.8f,.75f,1},"LEFT/RIGHT PAGE / UP/DOWN SELECT / ENTER BUY / E CLOSE");
    if(s.messageTime>0){const float messageScale=hudFit(.40f*u,fontSmall.measure(s.message,.40f*u),504*u);hud.centered(fontSmall,cx,top+(fieldwork?233:199)*u,messageScale,{1,.8f,.4f,1},s.message);}
}
