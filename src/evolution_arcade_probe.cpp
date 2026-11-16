#include "game.h"
#include <cstdlib>
#include <string>

void evolutionArcadeNativeProbe(Game& g,float){
    const char* env=std::getenv("MW4_EVO_ARCADE_PROBE");if(!env||!*env||!g.demo||g.shotPath.empty())return;
    static bool initialized=false,reported=false,fixtureValid=true;static Vec3 camera;const std::string scene=env;
    if(scene!="rush"&&scene!="revenge"&&scene!="domination"&&scene!="awards")return;
    if(!initialized&&g.frameNo>=2){
        g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.pvpBotCount=0;g.enemies.clear();g.demoStatic=true;g.clearGameplayInput();g.playerName="ALPHA";g.state=ST_PLAY;
        if(!g.pvpStart(PVP_EVOLUTION))return;const int me=g.pvpLocalId();g.pvpm.addPlayer(80,0,"NIGHT RUNNER");
        camera=g.player.pos;g.pvpm.t=30;
        for(auto& p:g.pvpm.pl){p.health=100;p.armor=0;p.alive=p.present=true;p.protectUntil=0;p.life=1;}
        auto kill=[&](int k,int v){auto* p=g.pvpm.find(v);p->alive=true;p->health=100;p->protectUntil=0;
            if(v==me){g.state=ST_PLAY;g.player.health=100;g.spawnShield=0;}
            const bool accepted=g.pvpDamage(k,v,1000,false,g.pvpm.find(k)->pos,g.pvpm.evolutionWeapon(g.pvpm.find(k)->evolutionStage));fixtureValid&=accepted;return accepted;};
        auto respawn=[&](){const float wait=g.pvpm.rules->respawnDelay+.1f;g.pvpm.t+=wait;g.gameTime+=wait;g.player.deathTimer=wait;g.pvpSpawnLocal();fixtureValid&=g.state==ST_PLAY&&g.pvpAppliedLife==g.pvpm.find(me)->life;};
        g.evoRivalryUpdate(0);
        if(scene=="rush")kill(me,80);
        else if(scene=="revenge"){for(int i=0;i<3;i++){kill(80,me);respawn();}kill(me,80);}
        else{for(int i=0;i<3;i++)kill(me,80);}
        g.pvpEvolutionSyncLoadout();g.deployFade=0;g.player.health=100;g.state=ST_PLAY;g.player.pos=camera;g.player.vel={};g.player.yaw=0;g.player.pitch=0;
        g.evolutionPromoteT=scene=="rush"?g.gameTime+2.3f:0;
        if(scene=="awards"){
            auto* p=g.pvpm.find(me);p->evolutionStage=2;g.pvpm.find(80)->evolutionStage=9;g.evoRivalryUpdate(0);p->evolutionStage=8;g.evoRivalryUpdate(0);
            for(int i=0;i<4;i++){kill(80,me);respawn();}p=g.pvpm.find(me);p->evolutionStage=PVP_EVOLUTION_STAGES-1;g.evoRivalryUpdate(0);g.pvpm.t+=.72f;p->alive=false;g.evoRivalryUpdate(0);
            g.pvpm.forceEnd();g.evoReplay.ended=true;g.evolutionVictorySeen=true;g.evolutionVictoryT=0;g.pvpPostUpdate(.1f);
        }
        initialized=true;logLine("[evolution-arcade-probe] initialized scene=%s combatAccepted=%d",scene.c_str(),fixtureValid?1:0);
    }
    if(initialized){
        g.clearGameplayInput();g.player.vel={};g.player.pos=camera;
        if(scene=="rush"){auto* p=g.pvpm.find(g.pvpLocalId());p->evolution.eventAt=g.pvpm.t-.6f;g.evolutionPromoteT=g.gameTime+1.7f;}
        else if(scene!="awards")g.evoRivalry.cardUntil=g.gameTime+2.0f;
        if(!reported&&g.frameNo>=g.shotFrame-1){
            reported=true;const int me=g.pvpLocalId();bool visible=fixtureValid&&g.pvpEvolutionOn();
            if(scene=="rush")visible&=g.pvpm.evolutionRushScale(me)>1&&g.evolutionPromoteT>g.gameTime;
            else if(scene=="awards"){
                const auto award=g.evoRivalry.awards.find(me);visible&=g.pvpm.over&&g.pvpPost.open&&award!=g.evoRivalry.awards.end();
                if(award!=g.evoRivalry.awards.end())visible&=award->second.comeback>=6&&award->second.struggle>=4&&award->second.shortestFinal>=.7f;
            }else visible&=g.evoRivalry.card.kind==(scene=="revenge"?2:1)&&g.evoRivalry.card.killer==me&&g.evoRivalry.cardUntil>g.gameTime;
            logLine("[evolution-arcade-probe] scene=%s capture=%d rush=%.2f rivalry=%d pairs=%d",scene.c_str(),visible?1:0,g.pvpm.evolutionRushScale(me),g.evoRivalry.card.kind,(int)g.evoRivalry.duels.size());
        }
    }
}
