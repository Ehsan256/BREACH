#include "game.h"
#include <algorithm>
#include <cmath>
#include <sstream>

void Game::christmasGroundBots(float dt){
    const auto bot=[&](int id){return std::any_of(botRoster.begin(),botRoster.end(),[&](const auto& b){return b.id==id;});};
    auto walk=[&](ChristmasPlayer& cp,const Vec3& destination,float speed){
        Vec3 delta=destination-cp.pos;delta.y=0;const float distance=length(delta);if(distance<.25f)return;
        const Vec3 direction=delta/distance;Vec3 pos=cp.pos;
        moveCircle(pos,.36f,direction*std::min(distance,speed*dt),1.8f);
        if(length2(pos-cp.pos)<.001f*dt*dt){const Vec3 side(-direction.z,0,direction.x);moveCircle(pos,.36f,side*((cp.id%2?1:-1)*speed*dt),1.8f);}
        pos.y=groundHeightAt(pos.x,pos.z,.36f,pos.y,.5f);christmas.pose(cp.id,pos);
        for(auto& e:enemies)if(e.pvpBotId==cp.id){e.yaw=std::atan2(-direction.x,-direction.z);break;}
    };
    for(auto& cp:christmas.players){
        if(!cp.connected||cp.status!=CHRISTMAS_ALIVE||!bot(cp.id)||christmas.isSanta(cp.id))continue;
        auto request=[&](int kind,int index,const Vec3& direction){std::ostringstream line;line<<"MI CG "<<christmas.epoch<<' '<<cp.life<<' '<<christmas.stageSerial<<' '<<cp.lastRequest+1<<' '<<kind<<' '<<index<<' '<<direction.x<<' '<<direction.y<<' '<<direction.z;christmasCombatRequest(cp.id,line.str());};
        if(christmas.stage==CHRISTMAS_SIEGE){
            const bool empty=cp.cookieGun==0||(cp.cookieMag[cp.cookieGun-1]==0&&cp.cookieReserve[cp.cookieGun-1]==0);
            if(empty){
                int index=-1;float best=1e9f;for(size_t i=0;i<christmasGunPickups().size();++i)if(!(cp.lootMask&(1<<i))){const float distance=length2(christmasGunPickups()[i].pos-cp.pos);if(distance<best){index=int(i);best=distance;}}
                if(index>=0){walk(cp,christmasGunPickups()[index].pos,6);if(best<5)request(2,index,{0,0,-1});}
            }else if(christmas.fighting()){
                if(cp.cookieMag[cp.cookieGun-1]==0&&cp.gunReload<=0)request(1,0,{0,0,-1});
                const auto* santa=christmas.find(christmas.santaId);if(!santa)continue;
                const Vec3 aim=santa->pos+Vec3(0,1.2f,0)-(cp.pos+Vec3(0,1.4f,0));
                auto& pause=christmasRt.botWait[cp.id];pause=std::max(0.f,pause-dt);
                if(pause<=0&&cp.gunCooldown<=0&&cp.gunReload<=0&&lineOfSight(cp.pos+Vec3(0,1.4f,0),santa->pos+Vec3(0,1.2f,0))) {
                    const auto& s=botSkillDef(pvpBotSkill(cp.id));const float wide=length(aim)*s.aimFloor*3;auto dice=[&]{return hashf(++christmasRt.botDice*7919u+cp.id)*2-1;};
                    request(0,0,normalize(aim+Vec3(dice()*wide,dice()*wide*.5f,dice()*wide)));
                    if(dice()>.6f)pause=s.pauseMin+(s.pauseMax-s.pauseMin)*std::fabs(dice());   // about five rounds a burst
                }
                if(length(aim)<9)walk(cp,christmasHouseSpawn(cp.id)+Vec3(cp.id%2?3.f:-3.f,0,7),5);
                if(cp.guardCooldown<=0&&length(aim)<16)christmas.useAbility(cp.id,cp.lastRequest+1,3);
            }
            christmasHouseInteract(cp.id,cp.lastRequest+1);
        }else{
            const auto& route=christmasKingdomRoute();auto& at=christmasRt.botWaypoint[cp.id];
            if(route.empty())continue;at=clampInt(at,0,int(route.size())-1);
            if(length(cp.pos-route[at])<2&&at+1<int(route.size()))++at;
            walk(cp,route[at],7.8f*christmas.moveScale(cp.id));
            const auto* santa=christmas.find(christmas.santaId);
            if(santa&&cp.snowballs>0&&cp.throwReady<=0&&length(cp.pos-santa->pos)<24&&christmas.santaFreeze<=0){
                const Vec3 eye=cp.pos+Vec3(0,1.4f,0);Vec3 aim=santa->pos+Vec3(0,1,0)-eye;aim.y+=.12f*length(aim);
                christmas.throwSnow(cp.id,cp.lastRequest+1,eye,normalize(aim),[this](const Vec3& a,const Vec3& b){return lineOfSight(a,b);});
            }
        }
    }
    auto* santa=christmas.find(christmas.santaId);if(!santa||!bot(santa->id)||!christmas.fighting())return;
    const ChristmasPlayer* target=nullptr;float best=1e9f;
    for(const auto& cp:christmas.players)if(cp.connected&&cp.id!=santa->id&&cp.status==CHRISTMAS_ALIVE){const float d=length2(cp.pos-santa->pos);if(d<best){best=d;target=&cp;}}
    if(!target)return;
    // Targeting an off-centre defender from the courtyard drills a low hole
    // in the wall beside the door. Breach and traverse the full-height entry
    // first, then pursue that defender inside the room.
    const bool entering=christmas.stage==CHRISTMAS_SIEGE&&santa->pos.z<542&&target->pos.z>=539.9f;
    // Aim through the middle of a panel so the opening fits a moving capsule.
    Vec3 destination=entering?Vec3(.55f,0,543):target->pos;
    if(christmas.stage==CHRISTMAS_KINGDOM&&santa->pos.z<CHRISTMAS_HOUSE_BACK_Z+4)destination={0,0,CHRISTMAS_HOUSE_BACK_Z+5};
    walk(*santa,destination,christmas.moveScale(santa->id)*(christmas.santaFreeze>0?2.5f:7.4f));
    christmasRt.botShot-=dt;if(christmasRt.botShot>0||christmas.santaFreeze>0)return;
    const float interval=christmas.stage==CHRISTMAS_SIEGE?.55f:.65f;christmasRt.botShot=interval;
    const Vec3 eye=santa->pos+Vec3(0,1.4f,0),aim=(entering?destination+Vec3(0,1.4f,0):target->pos+Vec3(0,1.05f,0))-eye;const float range=length(aim);if(range>80||range<.01f)return;
    const Vec3 direction=aim/range;float wall=range,structureDistance=range;Vec3 normal;rayBallistic(eye,direction,range,wall,normal);
    const int piece=structureRay(eye,direction,std::min(range,wall+.003f),structureDistance);
    if(piece>=0){structureDamage(piece,35,eye);structureSync(true);addTracer(eye,eye+direction*structureDistance);}
    else if(entering)return;
    else if(lineOfSight(eye,target->pos+Vec3(0,1.05f,0))){
        const bool lands=christmasRt.botShotLands(target->id,pvpBotSkill(santa->id),range,interval);
        if(lands)pvpDamage(santa->id,target->id,christmas.stage==CHRISTMAS_SIEGE?CHRISTMAS_SIEGE_RIFLE_DAMAGE:12.f,false,eye,christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE);
        addTracer(eye,target->pos+Vec3(0,1.05f,0)+(lands?Vec3():Vec3(-direction.z,0,direction.x)*(christmasRt.botDice&1?1.1f:-1.1f)));
    }
    audio.playAt(christmas.stage==CHRISTMAS_SIEGE?SND_RIFLE:SND_PISTOL,eye,cameraPos(),cameraRight(),.6f);
    for(auto& e:enemies)if(e.pvpBotId==santa->id){e.yaw=std::atan2(-direction.x,-direction.z);e.operatorPitch=std::asin(clampf(direction.y,-1,1));e.operatorWeapon=christmas.stage==CHRISTMAS_SIEGE?W_M4:W_DEAGLE;break;}
}
