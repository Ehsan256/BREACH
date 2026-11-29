// Opt-in graphics fixture. Records a real staged approach, commits its winning
// hit through pvpDamage, then captures the actual replay renderer at impact.
#include "game.h"
#include "models.h"
#include <cstdlib>
#include <cmath>

void evoReplayNativeProbe(Game& g,float dt) {
    if(!std::getenv("MW4_EVO_REPLAY_PROBE")||!g.demo||g.shotPath.empty()||g.net.active())return;
    static Game* owner=nullptr;static bool initialized=false,killed=false,reported=false;static float start=0;static Vec3 origin,target;static int killer=0;
    if(owner&&owner!=&g)return;owner=&g;
    if(!initialized&&g.frameNo>=2){
        bool lane=false;
        for(int z=-12;z<=20&&!lane;z+=4)for(int x=-20;x<=20&&!lane;x+=4){
            Vec3 a(float(x),0,float(z)),b=a+Vec3(0,0,-6);
            if(!g.circleBlocked(a.x,a.z,0,.4f,1.9f,0)&&!g.circleBlocked(b.x,b.z,0,.4f,1.9f,0)&&g.lineOfSight(a+Vec3(0,1.3f,0),b+Vec3(0,1.3f,0))){origin=a;target=b;lane=true;}
        }
        if(!lane){logLine("[evo-replay-probe] FAILED no real clear approach lane");return;}
        g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.demoStatic=true;g.hostilesEnabled=false;g.enemies.clear();g.pvpBotCount=0;g.clearGameplayInput();g.playerName="ALPHA";g.state=ST_PLAY;
        if(!g.pvpStart(PVP_EVOLUTION)){logLine("[evo-replay-probe] FAILED mode start");return;}
        killer=g.pvpLocalId();g.pvpm.find(killer)->evolutionStage=PVP_EVOLUTION_STAGES-1;g.pvpm.find(killer)->protectUntil=0;g.pvpEvolutionSyncLoadout();
        auto& victim=g.pvpm.addPlayer(80,0,"NIGHT RUNNER");victim.life=1;victim.health=100;victim.armor=0;victim.pos=target;victim.alive=victim.present=true;victim.protectUntil=0;
        Enemy e;e.pvpBotId=80;e.pvpBotLife=1;e.pos=target;e.operatorId=2;e.operatorWeapon=0;e.passive=true;e.yaw=PI;e.reaction=999;e.targetId=-2;e.seed=2.37f;e.netId=99080;
        g.enemies.push_back(e);g.player.pos=origin;g.player.health=100;g.player.armor=0;g.player.yaw=0;g.player.pitch=0;g.player.vel={};g.player.onGround=true;g.deployFade=0;g.thermalEnabled=false;
        g.evoReplayReset();g.evoReplay.epoch=g.pvpm.epoch;g.evoReplay.sawLive=true;start=g.gameTime;initialized=true;
        g.shotFrame=g.frameNo+650;logLine("[evo-replay-probe] initialized actual actors=%d killer=%d victim=80",(int)g.pvpm.pl.size(),killer);
    }
    if(!initialized)return;
    g.clearGameplayInput();
    if(!killed){
        const float age=g.gameTime-start;
        const float u=clampf(age/3.2f,0,1);
        g.player.pos=lerp(origin,target+Vec3(0,0,1.65f),u);g.player.yaw=0;g.player.pitch=0;g.player.vel={};g.player.onGround=true;g.player.health=100;g.player.armor=0;g.state=ST_PLAY;
        auto* me=g.pvpm.find(killer);me->pos=g.player.pos;me->health=100;me->armor=0;me->protectUntil=0;
        auto* victim=g.pvpm.find(80);victim->pos=target;victim->health=100;victim->armor=0;victim->alive=true;victim->protectUntil=0;
        for(auto& e:g.enemies)if(e.pvpBotId==80){e.pos=target;e.yaw=PI;e.vel={};e.reaction=999;e.attackT=0;e.presentation.flags=WP_AIM;e.health=100;e.alive=true;enemyAnimUpdate(e,dt,g.gameTime);}
        g.meleeDur=.5f;g.meleeTimer=age>3.0f?std::max(0.f,.5f-(age-3.0f)):0;
        g.player.damageFlash=0;g.player.shake=0;g.deployFade=0;
        if(age>=3.25f){
            const bool accepted=g.pvpDamage(killer,80,300,false,g.player.pos,4);killed=true;
            if(!accepted||!g.evoReplay.ready){logLine("[evo-replay-probe] FAILED actual fatal damage=%d recorded=%d",accepted?1:0,g.evoReplay.ready?1:0);g.shotFrame=g.frameNo+1;return;}
            g.evolutionVictoryT=0;g.evoReplayUpdate(0);
            const float impactAge=std::max(0.f,g.evoReplay.clip.impact-.45f)+std::min(g.evoReplay.clip.impact,.45f)/.28f;
            g.shotFrame=g.frameNo+(int)std::ceil((impactAge+.82f)*60.f);
            logLine("[evo-replay-probe] recorded=%d damageAccepted=1 winner=%d frames=%d impact=%.3f screenshotFrame=%d",g.evoReplay.ready?1:0,g.pvpm.winnerPlayer,(int)g.evoReplay.clip.frames.size(),g.evoReplay.clip.impact,g.shotFrame);
        }
    }else if(!reported&&g.frameNo>=g.shotFrame-1){
        reported=true;const bool valid=g.evoReplayActive()&&g.evoReplay.started&&g.evoReplay.playhead>=g.evoReplay.clip.impact&&g.evoReplay.display[0].alive&&!g.evoReplay.display[1].alive;
        logLine("[evo-replay-probe] capture=%d actualRecordedActors=%d age=%.3f playhead=%.3f impact=%.3f winner=%d victim=%d camera=%.2f,%.2f,%.2f",valid?1:0,g.evoReplay.ready?2:0,g.evoReplay.age,g.evoReplay.playhead,g.evoReplay.clip.impact,g.evoReplay.clip.killer,g.evoReplay.clip.victim,g.evoReplay.camera.x,g.evoReplay.camera.y,g.evoReplay.camera.z);
    }
}
