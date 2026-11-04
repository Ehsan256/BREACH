#include "game.h"
#include "train_environment.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

bool Game::trainOn()const{return pvpm.active&&pvpm.mode==PVP_TRAIN;}
void Game::trainReset(){train.reset(0);trainRt=TrainRuntime();}
bool Game::trainCanUseControl(int id)const{
    if(!trainOn()||train.finished()||pvpm.over)return false;
    const auto* p=pvpm.find(id);if(!p||!p->present||!p->alive||pvpm.isProtected(id)||gunshipOperator(id))return false;
    Vec3 d=p->pos-trainControlPosition();
    return d.x*d.x+d.z*d.z<=TRAIN_CONTROL_RADIUS*TRAIN_CONTROL_RADIUS&&std::fabs(d.y)<=.8f&&
        lineOfSight(p->pos+Vec3(0,1.4f,0),trainControlPosition()+Vec3(0,1.4f,0));
}
Vec3 Game::trainBotGoal(int id,const Vec3& from)const{
    const auto* p=pvpm.find(id);if(!p)return from;
    Vec3 goal=trainControlPosition();
    if(p->team==1&&train.routeArmed&&train.brake<=train.latched+.001f){
        // Red must leave the safe compartment to intercept the push. Keep one
        // defender near the controls, with the rest screening different cars.
        goal={id%2?.8f:-.8f,TrainLayout::deckY,-103.f+(id%3)*20.f};
        for(const auto& b:pvpm.pl)if(b.present&&b.alive&&b.team==0&&b.pos.z<goal.z+14)goal=b.pos;
    }
    // Short architectural legs keep A* inside its expansion budget.
    if(std::fabs(from.z-goal.z)>24)goal={0,TrainLayout::deckY,goal.z<from.z?std::floor(from.z/20.f)*20.f-10.f:std::ceil(from.z/20.f)*20.f+10.f};
    return goal;
}
std::string Game::trainSnapshot()const{
    std::ostringstream o;o<<std::setprecision(9)<<"QS "<<pvpm.epoch<<' '<<trainRt.sequence<<' '<<train.clock<<' '
        <<train.brake<<' '<<train.latched<<' '<<train.routeProgress<<' '<<train.resetProgress<<' '
        <<train.started<<' '<<train.routeArmed<<' '<<train.contested<<' '<<train.operatorId<<' '<<train.winner<<' '<<train.outcome;
    return o.str();
}
bool Game::trainRead(int sender,const std::string& line){
    if(line.size()>700)return false;
    std::istringstream in(line);std::string tag,extra;int epoch=0,seq=0;
    if(!(in>>tag>>epoch>>seq)||epoch<=0||seq<0)return false;
    if(tag=="QR"){
        int life=0,held=0;if(!(in>>life>>held)||in>>extra||life<1||(held!=0&&held!=1))return false;
        if(!net.isHost()||!trainOn()||epoch!=pvpm.epoch||train.finished())return false;
        const auto* p=pvpm.find(sender);const auto* peer=net.findById(sender);
        if(!p||!peer||!p->present||!p->alive||life!=p->life||peer->ownerLife!=life)return false;
        auto& l=trainRt.leases[sender];if(seq<=l.request)return false;
        l.request=seq;l.life=life;l.held=held&&trainCanUseControl(sender);l.until=float(train.clock)+TRAIN_INPUT_LEASE;
        return true;
    }
    if(tag!="QS"||!net.active()||net.isHost()||sender!=0)return false;
    TrainMatch s;int started,armed,contested;
    if(!(in>>s.clock>>s.brake>>s.latched>>s.routeProgress>>s.resetProgress>>started>>armed>>contested>>s.operatorId>>s.winner>>s.outcome)||in>>extra)return false;
    auto unit=[](float x){return std::isfinite(x)&&x>=0&&x<=1;};
    if(!std::isfinite(s.clock)||s.clock<0||s.clock>600||!unit(s.brake)||!unit(s.latched)||!unit(s.routeProgress)||!unit(s.resetProgress)||s.latched>s.brake+.0001f||
        std::fabs(s.latched*4-std::round(s.latched*4))>.001f||started<0||started>1||armed<0||armed>1||contested<0||contested>1||s.operatorId< -1||s.operatorId>1000000||
        s.winner< -1||s.winner>1||s.outcome<TRAIN_NO_RESULT||s.outcome>TRAIN_ABORTED)return false;
    if((!started&&(s.clock>0||s.brake>0||armed||s.outcome!=TRAIN_NO_RESULT))||
        (s.outcome==TRAIN_NO_RESULT&&s.winner!=-1)||
        (s.outcome==TRAIN_BRAKED&&(s.winner!=0||s.brake!=1||s.latched!=1))||
        (s.outcome==TRAIN_CRASHED&&(s.winner!=1||!armed||s.clock!=600))||
        (s.outcome==TRAIN_DIVERTED&&(s.winner!=0||armed||s.clock!=600))||
        (s.outcome==TRAIN_FORFEIT&&s.winner<0)||
        (s.outcome==TRAIN_ABORTED&&s.winner!=-1)||
        (armed&&s.routeProgress!=1))return false;
    if(epoch>pvpm.epoch){
        int oldEpoch=-1,oldSequence=-1;std::string oldTag;std::istringstream old(trainRt.pending);old>>oldTag>>oldEpoch>>oldSequence;
        if(epoch>oldEpoch||(epoch==oldEpoch&&seq>oldSequence))trainRt.pending=line;
        return false;
    }
    if(!trainOn()||epoch!=pvpm.epoch||seq<=trainRt.seen)return false;
    s.epoch=epoch;s.started=started;s.routeArmed=armed;s.contested=contested;
    if(train.epoch==epoch&&(s.clock+1e-5<train.clock||s.latched<train.latched||
        (train.routeArmed&&!s.routeArmed)||(train.finished()&&(s.outcome!=train.outcome||s.winner!=train.winner))))return false;
    train=s;trainRt.seen=seq;
    pvpm.timeLeft=train.remaining();
    if(train.finished()){pvpm.over=true;pvpm.winnerTeam=train.winner;pvpm.winnerPlayer=-1;pvpm.timeLeft=train.remaining();pvpm.teamScore[0]=train.winner==0?1:0;pvpm.teamScore[1]=train.winner==1?1:0;}
    return true;
}
void Game::trainUpdate(float dt){
    if(!trainOn()||!std::isfinite(dt)||dt<0)return;
    if(train.epoch!=pvpm.epoch){auto pending=trainRt.pending;train.reset(pvpm.epoch);trainRt=TrainRuntime();trainRt.pending=std::move(pending);}
    if(!trainRt.pending.empty()){auto pending=std::move(trainRt.pending);trainRt.pending.clear();trainRead(0,pending);}
    const bool authority=!net.active()||net.isHost();
    const int me=pvpLocalId();auto* local=pvpm.find(me);
    const bool held=local&&state==ST_PLAY&&!freecam&&!wpnMenuOpen&&!armoryVisible()&&keys['F']&&!keys[VK_LBUTTON]&&trainCanUseControl(me);
    if(!authority){
        // QS and PV have independent sequence spaces. A delayed pre-result PV
        // cannot reopen the Train result already accepted from the host.
        if(train.finished()){
            pvpm.over=true;pvpm.winnerTeam=train.winner;pvpm.winnerPlayer=-1;pvpm.timeLeft=train.remaining();
            pvpm.teamScore[0]=train.winner==0?1:0;pvpm.teamScore[1]=train.winner==1?1:0;
            return;
        }
        trainRt.sendT-=dt;
        if(trainRt.sendT<=0&&local&&pvpm.epoch>0&&!pvpm.over){
            trainRt.sendT=.1f;std::ostringstream o;o<<"QR "<<pvpm.epoch<<' '<<++trainRt.request<<' '<<local->life<<' '<<held;
            net.sendThrowable(o.str(),false);
        }
        return;
    }
    if(train.finished()){trainRt.syncT-=dt;if(net.isHost()&&trainRt.syncT<=0){trainRt.syncT=1;++trainRt.sequence;net.sendThrowable(trainSnapshot(),false);}return;}
    std::vector<int> falls;
    for(const auto& p:pvpm.pl)if(p.present&&p.alive&&(p.pos.y<1.1f||std::fabs(p.pos.x)>8.f||p.pos.z<TrainLayout::front-2||p.pos.z>TrainLayout::rear+2))falls.push_back(p.id);
    for(int id:falls){pvpHandleKill(-1,id,false);if(id==me){pvpApplyingVitals=true;killPlayer();pvpApplyingVitals=false;}else pvpSyncVitals(id);}
    std::vector<TrainActor> actors;
    for(const auto& p:pvpm.pl){
        TrainActor a;a.id=p.id;a.team=p.team;a.life=p.life;a.pos=p.pos;a.alive=p.alive;a.present=p.present;a.protectedSpawn=pvpm.isProtected(p.id);
        a.clearControlSight=!gunshipOperator(p.id)&&lineOfSight(p.pos+Vec3(0,1.4f,0),trainControlPosition()+Vec3(0,1.4f,0));
        auto& lease=trainRt.leases[p.id];
        if(p.id==me){lease.life=p.life;lease.held=held;lease.until=float(train.clock)+TRAIN_INPUT_LEASE;}
        else if(!net.active()){lease.life=p.life;lease.held=trainCanUseControl(p.id);lease.until=float(train.clock)+TRAIN_INPUT_LEASE;}
        a.holding=lease.held;a.holdLife=lease.life;a.holdUntil=lease.until;actors.push_back(a);
    }
    const bool wasArmed=train.routeArmed;const float priorLatch=train.latched;const bool wasStarted=train.started;
    train.tick(dt,actors);pvpm.timeLeft=train.remaining();
    if(!wasStarted&&train.started)addFeed("THE TRAIN IS LIVE - TEN MINUTES TO THE DEAD END",{1,.75f,.3f});
    if(!wasArmed&&train.routeArmed)addFeed("DEAD-END ROUTE ARMED - BLUE MUST REACH THE BRAKES",{1,.35f,.25f});
    if(train.latched>priorLatch){addFeed("BRAKE STAGE LOCKED IN",{.35f,.8f,1});if(auto* p=pvpm.find(train.operatorId))p->objective++;}
    if(train.finished()){
        pvpm.over=true;pvpm.winnerTeam=train.winner;pvpm.winnerPlayer=-1;pvpm.timeLeft=train.remaining();
        pvpm.teamScore[0]=train.winner==0?1:0;pvpm.teamScore[1]=train.winner==1?1:0;
        gunshipExit();addFeed(trainOutcomeName(train.outcome),{1,.75f,.35f});
    }
    trainRt.syncT-=dt;
    const bool important=wasArmed!=train.routeArmed||priorLatch!=train.latched||wasStarted!=train.started||train.finished();
    if(net.isHost()&&(trainRt.syncT<=0||important)){trainRt.syncT=.2f;++trainRt.sequence;net.sendThrowable(trainSnapshot(),important);}
}
bool Game::trainEnvironmentRay(const Vec3& ro,const Vec3& rd,float maxT,float& hit,Vec3& normal)const{
    if(mapIndex!=trainMapId())return false;
    std::array<AABB,5> boxes;trainEnvironmentSolids(trainEnvironmentClock(),boxes);
    bool found=false;float best=maxT;
    for(const auto& b:boxes){float enter,leave;if(!rayAABB(ro,rd,b,enter,leave)||enter<=.001f||enter>=best)continue;
        best=enter;found=true;Vec3 point=ro+rd*enter;float nearestFace=1e9f;
        const float distances[]={std::fabs(point.x-b.mn.x),std::fabs(point.x-b.mx.x),std::fabs(point.y-b.mn.y),std::fabs(point.y-b.mx.y),std::fabs(point.z-b.mn.z),std::fabs(point.z-b.mx.z)};
        const Vec3 normals[]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
        for(int k=0;k<6;k++)if(distances[k]<nearestFace){nearestFace=distances[k];normal=normals[k];}
    }
    if(found)hit=best;return found;
}
