// Opt-in native capture fixtures (demo + --shot only): MW4_EVO_FUN_PROBE = card:<kind>[:<text>] | box | falling | roulette | result:<item> |
// golden | bighead | tiny | normal | chicken | disco | feed | chips | swarm | victory | defeat
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#define private public
#include "game.h"
#undef private
#include "models.h"

void evolutionFunNativeProbe(Game& g,float) {
    const char* env=std::getenv("MW4_EVO_FUN_PROBE");if(!env||!*env||!g.demo||g.shotPath.empty())return;
    static bool ready=false,told=false;static Vec3 camera,front;static float start=0;
    const std::string scene=env,kind=scene.substr(0,scene.find(':'));
    const std::string rest=scene.find(':')==std::string::npos?"":scene.substr(scene.find(':')+1);const int number=std::atoi(rest.c_str());
    if(!ready){
        if(g.frameNo<2)return;
        g.pvpStop();g.net.leave();g.gameMode=MODE_PRACTICE;g.hostilesEnabled=false;g.pvpBotCount=0;g.enemies.clear();g.demoStatic=true;g.clearGameplayInput();g.playerName="ALPHA";g.state=ST_PLAY;
        g.matchApplied.setEvolutionFun(EVO_RULE_ALL);
        if(!g.pvpStart(PVP_EVOLUTION)||g.evoFun.spots.empty()){logLine("[evolution-fun-probe] FAILED no box place");return;}
        // An open lane in front of a proven box place.
        float best=-1;
        for(const auto& spot:g.evoFun.spots)for(int i=0;i<24;i++){
            const float a=i*PI/12;Vec3 at2;if(!g.evoFunWalk(spot,spot+Vec3(std::sin(a)*5.2f,0,std::cos(a)*5.2f),at2))continue;
            const Vec3 back=normalize(Vec3(spot.x-at2.x,0,spot.z-at2.z));float t;Vec3 n;const float deep=g.rayWorld(spot+Vec3(0,1.6f,0),back,40,t,n)?t:40;
            const float roof=g.ceilingHeightAt(spot.x,spot.z,.5f,spot.y+.1f)-spot.y,score=std::min(deep,22.f)+std::min(roof,20.f)*.5f;
            if(score>best){best=score;front=spot;camera=at2;}
        }
        if(best<0){front=g.evoFun.spots[0];camera=front+Vec3(0,0,5);}
        const char* names[]={"NIGHT RUNNER","Bravo","Marmot"};int id=80;
        for(const char* name:names){
            auto& p=g.pvpm.addPlayer(id,1,name);p.life=1;p.alive=p.present=p.connected=true;p.health=100;p.protectUntil=0;
            const Vec3 to=normalize(front-camera),side(-to.z,0,to.x);const int n=id-80;p.pos=front+side*(n==0?0.f:n==1?-1.9f:1.9f)+to*(n?1.6f:0.f);
            Enemy e;e.pvpBotId=id;e.pvpBotLife=1;e.pos=p.pos;e.yaw=std::atan2(to.x,to.z);e.operatorId=n%3;e.operatorWeapon=n?W_M4:W_KATANA;e.type=ET_RIFLEMAN;e.passive=true;e.targetId=-2;e.reaction=60;e.netId=99080+n;e.seed=.37f+n*.21f;
            e.health=e.maxHealth=100;enemyAnimUpdate(e,.02f,g.gameTime);g.enemies.push_back(e);id++;
        }
        g.pvpm.t=30;for(auto& p:g.pvpm.pl){p.protectUntil=0;p.evolutionStage=6;}g.pvpm.find(g.pvpLocalId())->evolutionStage=8;
        g.evoFun.nextBox=1e6f;g.evoLocal=EvoFunLocal();g.evoLocal.started=true;g.evoMsg=EvoMsgBoard();evoMsgStages(g.evoMsg.watch,g.pvpm,g.pvpLocalId());
        g.deployFade=0;g.evolutionPromoteT=0;start=g.gameTime;ready=true;
        if(kind=="golden"||kind=="swarm")g.pvpm.find(80)->evolutionStage=g.pvpm.evolutionStageCount()-1;
        if(kind=="gold-me")g.pvpm.find(g.pvpLocalId())->evolutionStage=g.pvpm.evolutionStageCount()-1;
        const bool actors=kind!="box"&&kind!="falling"&&kind!="roulette"&&kind!="result";
        if(!actors||kind=="chicken"){g.enemies.clear();for(int n:{80,81,82})g.pvpm.find(n)->pos=front+Vec3(300,0,300);}
        logLine("[evolution-fun-probe] initialized scene=%s spot=%.1f,%.1f,%.1f",scene.c_str(),front.x,front.y,front.z);
    }
    const int me=g.pvpLocalId();const float now=g.gameTime-start;g.clearGameplayInput();if(g.state!=ST_PLAY&&!g.pvpm.over)g.state=ST_PLAY;
    if(!g.pvpm.over){g.player.health=100;g.pvpm.find(me)->health=100;g.pvpm.find(me)->alive=true;}g.player.pos=camera;g.player.vel={};g.player.onGround=true;g.spawnShield=0;g.pvpm.setPos(me,camera);
    const Vec3 aim=front+Vec3(0,kind=="falling"?4.2f:kind=="box"||kind=="chicken"||kind=="roulette"?.7f:1.15f,0)-(camera+Vec3(0,1.66f,0));g.player.yaw=std::atan2(-aim.x,-aim.z);g.player.pitch=std::atan2(aim.y,std::sqrt(aim.x*aim.x+aim.z*aim.z));
    for(auto& e:g.enemies){e.vel={};e.reaction=60;e.attackT=0;}
    auto& s=g.evoFun;const float t=g.pvpm.t;auto forever=[&](int id,int fx){auto& p=s.get(id);p.life=g.pvpm.find(id)->life;p.until[fx]=t+9;if(fx==EFX_BUBBLE)p.bubble=60;};
    // Every scene is held at a good moment, so the picture does not depend on the number of frames.
    if(kind=="box")s.box=EvoBox{1,EVB_LANDED,0,0,-1,0,false,t-6,-10,front,front};
    if(kind=="falling")s.box=EvoBox{1,EVB_FALLING,0,0,-1,0,false,t-EVB_FALL*.88f,-10,front,front};
    if(kind=="roulette"){s.box=EvoBox{1,EVB_ROLL,me,1,EVI_JETPACK,0,false,t-EVB_ROLL_TIME*.72f,-10,front,front};}
    if(kind=="result"){const int item=std::max(0,std::min(number,(int)EVI_COUNT-1));s.box=EvoBox{1,EVB_RESULT,me,1,item,0,false,t-.5f,-10,front,front};}
    if(kind=="bighead"||kind=="swarm")for(int id:{81,82})forever(id,EFX_BIGHEAD);
    if(kind=="tiny")for(int id:{81,82})forever(id,EFX_TINY);
    if(kind=="bighead")forever(80,EFX_BIGHEAD);
    if(kind=="disco"){s.until[EFX_DISCO]=t+7;}
    if(kind=="bubble"){forever(me,EFX_BUBBLE);forever(80,EFX_BUBBLE);}
    if(kind=="chips"){for(int fx:{EFX_JETPACK,EFX_TINY,EFX_AMMO,EFX_SKIP})forever(me,fx);s.players[0].until[EFX_JETPACK]=t+4;}
    if(kind=="chicken"){s.chicken.serial=1;s.chicken.target=me;s.chicken.owner=80;s.chicken.until=t+9;s.chicken.at=t;s.chicken.pos=front+normalize(camera-front)*2.4f;s.chicken.yaw=g.player.yaw+PI-.5f;g.evoLocal.chicken=s.chicken.pos;}
    if(kind=="card"||kind=="swarm"){
        const int which=kind=="swarm"?EVM_GOLD_OTHER:std::max(0,std::min(number,(int)EVM_CARDS-1));const size_t more=rest.find(':');
        EvoMsgVars v;v.name="Night Runner";v.n=which==EVM_LONG_SHOT?63:which==EVM_STREAK?6:4;if(more!=std::string::npos)g.evoMsg.lastText[which]=std::atoi(rest.c_str()+more+1);
        static EvoMsg card;if(card.kind<0){card=evoMsgMake(g.evoMsg,which,v);if(which<EVM_LEAD&&which!=EVM_SLAPPED&&which!=EVM_SLAPPED_SOFT)card.tag=which>=EVM_SLAP&&which<=EVM_SLAP_BACK?"+50 HP / FULL MAGAZINE":"+25 HP";}
        g.evoMsg.queue.clear();g.evoMsg.card=card;g.evoMsg.cardAt=g.gameTime-(std::getenv("MW4_EVO_FUN_AGE")?(float)std::atof(std::getenv("MW4_EVO_FUN_AGE")):.42f);
    } else if(kind!="result"&&kind!="gold-me"){g.evoMsg.queue.clear();g.evoMsg.card=EvoMsg();}
    if(kind=="feed"||kind=="swarm"){
        static bool fed=false;if(!fed){fed=true;EvoMsgVars v;v.name="Bravo";v.gun="Marmot";v.n=3;for(int k:{EVM_F_FIRST,EVM_F_SLAP,EVM_F_BOX_DROP})evoMsgFeed(g.evoMsg,evoMsgMake(g.evoMsg,k,v),g.gameTime);}
        for(auto& f:g.evoMsg.feed)f.at=g.gameTime-1;
    }
    if((kind=="victory"||kind=="defeat")&&!g.pvpm.over&&now>.2f){
        const int winner=kind=="victory"?me:80,loser=kind=="victory"?80:me;g.pvpm.find(winner)->evolutionStage=g.pvpm.evolutionStageCount()-1;g.pvpEvolutionSyncLoadout();
        g.pvpm.find(loser)->health=30;g.pvpm.find(loser)->alive=true;g.pvpDamage(winner,loser,170,false,camera,W_KATANA);g.shotFrame=g.frameNo+60;
    }
    if((kind=="victory"||kind=="defeat")&&g.pvpm.over)g.evoReplay.ended=true;        // the result, not the replay
    if(!told&&g.frameNo>=g.shotFrame-1){told=true;logLine("[evolution-fun-probe] scene=%s capture=%d phase=%d card=%d feed=%d",scene.c_str(),g.pvpEvolutionOn()?1:0,s.box.phase,g.evoMsg.card.kind,(int)g.evoMsg.feed.size());}
}
