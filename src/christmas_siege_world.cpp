#include "game.h"
#include "level_christmas.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr unsigned char noCollision=CF_NO_PLAYER|CF_NO_BULLET|CF_NO_VISION|CF_NO_NAV;
const Vec3 supplies[]={{-7,0,549},{7,0,556},{-5,0,565}};
const Vec3 barriers[]={{0,0,539.89f},{-11.45f,0,551.98f},{11.45f,0,551.98f}};
const Vec3 traps[]={{0,0,543},{0,0,560}};
struct Interaction {int kind=-1,index=-1;float distance=3.0f;};
Interaction nearby(const ChristmasPlayer& p){
    Interaction found;auto inspect=[&](Vec3 at,int kind,int index){Vec3 delta=p.pos-at;const float distance=length(delta);if(distance<found.distance){found={kind,index,distance};}};
    for(int i=0;i<3;i++)if(!(p.houseSupplyMask&(1<<i)))inspect(supplies[i],0,i);
    for(int i=0;i<3;i++)inspect(barriers[i],1,i);
    for(int i=0;i<2;i++)inspect(traps[i],2,i);
    return found;
}
bool housePlayer(const ChristmasState& state,const ChristmasPlayer* p){
    return p&&p->connected&&p->status==CHRISTMAS_ALIVE&&!state.isSanta(p->id)&&state.phase==CHRISTMAS_ACTIVE&&!state.paused&&state.stage!=CHRISTMAS_KINGDOM&&christmasHouseContains(p->pos);
}
}

void Game::christmasSiegeWorldUpdate(float dt){
    auto& s=christmasStructures;if(mapIndex!=christmasMapId()||s.items.empty()||!std::isfinite(dt)||dt<0)return;
    const bool authority=!net.active()||net.isHost();const auto& defs=christmasStructureLayout();
    if(s.appliedStage!=christmas.stage||s.stageSerial!=christmas.stageSerial){
        const bool first=s.appliedStage<0;s.appliedStage=christmas.stage;s.stageSerial=christmas.stageSerial;
        for(int index:christmasPortalColliders())if(index>=0&&index<(int)colliders.size())colliders[index].flags=christmas.stage==CHRISTMAS_KINGDOM?noCollision:0;
        if(!first){s.assembly=ChristmasStructureAssembly();s.outgoing.clear();s.outgoingAt=0;s.fullQueued=false;s.ready=authority;s.repair=0;}
        if(authority){
            for(int index:s.doors){const float hp=christmas.stage==CHRISTMAS_SIEGE?defs[index].health:0;if(std::fabs(hp-s.items[index].health)>.001f)christmasStructureApply(index,hp,s.revision+1,false);}
            if(christmas.stage==CHRISTMAS_KINGDOM)for(int index:s.portals)if(s.items[index].health>0)christmasStructureApply(index,0,s.revision+1,false);
        }
        auto deferred=std::move(s.deferred);s.deferred.clear();for(const auto& packet:deferred)christmasStructureRead(0,packet);
        if(net.active())christmasStructureSync(true,true);
    }
    if(!authority||!christmasOn()||christmas.stage!=CHRISTMAS_SIEGE||!christmas.fighting()||dt<=0)return;
    const auto* santa=christmas.find(christmas.santaId);if(!santa||!christmas.alive(santa->id))return;
    for(int i=0;i<2;i++)if((christmas.trapsMask&(1<<i))&&!(christmas.trapSpentMask&(1<<i))&&length(santa->pos-traps[i])<1.8f&&lineOfSight(santa->pos+Vec3(0,1,0),traps[i]+Vec3(0,1,0))){
        christmas.trapsMask&=~(1<<i);christmas.trapSpentMask|=1<<i;christmas.trapSlowLeft=3;christmas.santaFreeze=std::max(christmas.santaFreeze,.6f);++christmas.event;
        audio.playAt(SND_AIR_DEBRIS,traps[i],cameraPos(),cameraRight(),.6f,1.3f);
        for(int j=0;j<16&&fxRoom(1);j++){const float angle=j*2.399963f;Particle p;p.pos=traps[i]+Vec3(0,.1f,0);p.vel={std::sin(angle)*2.8f,1.5f+(j%4)*.3f,std::cos(angle)*2.8f};p.color={.55f,.9f,1};p.life=p.maxLife=.6f;p.size0=.16f;p.size1=.02f;p.alpha=.8f;p.gravity=7;p.drag=1;p.bounce=1;fx.ps.push_back(p);}
    }
}

float Game::christmasHouseIntegrity()const{
    const auto& s=christmasStructures;return s.houseMaximum>0?clampf(s.houseHealth/s.houseMaximum,0,1):1;
}
std::string Game::christmasHousePrompt(int id)const{
    const auto* p=christmas.find(id);if(!housePlayer(christmas,p))return {};
    const auto action=nearby(*p);if(action.kind<0)return {};
    char text[140];
    if(action.kind==0){std::snprintf(text,sizeof text,"F  COLLECT 3 TIMBER / MATERIALS %d / 9",p->materials);return text;}
    if(action.kind==2){if(christmas.trapSpentMask&(1<<action.index))return "TRAP SPENT / NEXT ROUND";if(christmas.trapsMask&(1<<action.index))return "FROST TRAP ARMED";return p->materials>=2?"F  ARM FROST TRAP / 2 TIMBER":"FROST TRAP NEEDS 2 TIMBER";}
    const auto& s=christmasStructures;const auto& defs=christmasStructureLayout();float health=0,maximum=0;
    for(int index:s.barriers[action.index]){health+=s.items[index].health;maximum+=defs[index].health;}
    if(maximum<=0)return {};const int percent=(int)std::round(100*health/maximum);
    if(percent>=100)return "BARRICADE REINFORCED / 100%";
    std::snprintf(text,sizeof text,p->materials>0?"F  BUILD / REPAIR / 1 TIMBER / %d%%":"NEED 1 TIMBER / BARRICADE %d%%",percent);return text;
}
bool Game::christmasHouseInteract(int id,int request){
    if(!christmasOn()||(net.active()&&!net.isHost()))return false;
    auto* p=christmas.find(id);if(!housePlayer(christmas,p)||request<=p->lastRequest||request>10000000)return false;
    auto& s=christmasStructures;auto cooldown=s.defenseCooldown.find(id);if(cooldown!=s.defenseCooldown.end()&&gameTime<cooldown->second)return false;
    const auto action=nearby(*p);if(action.kind<0)return false;bool changed=false;
    if(action.kind==0&&p->materials<9){p->materials=std::min(9,p->materials+3);p->houseSupplyMask|=1<<action.index;changed=true;}
    else if(action.kind==2&&p->materials>=2&&!(christmas.trapsMask&(1<<action.index))&&!(christmas.trapSpentMask&(1<<action.index))){p->materials-=2;christmas.trapsMask|=1<<action.index;changed=true;}
    else if(action.kind==1&&p->materials>0){
        const auto& defs=christmasStructureLayout();bool needsRepair=false,occupied=false;
        for(int index:s.barriers[action.index])if(s.items[index].health<defs[index].health-.01f){needsRepair=true;const auto& box=defs[index].bounds;
            if(s.items[index].health<=0)for(const auto& body:christmas.players)if(body.connected&&body.status==CHRISTMAS_ALIVE){
                const Vec3 q(clampf(body.pos.x,box.mn.x,box.mx.x),clampf(body.pos.y+1,box.mn.y,box.mx.y),clampf(body.pos.z,box.mn.z,box.mx.z));if(length2(q-(body.pos+Vec3(0,1,0)))<.42f*.42f)occupied=true;
            }
        }
        if(needsRepair&&!occupied){--p->materials;for(int index:s.barriers[action.index])if(s.items[index].health<defs[index].health-.001f)christmasStructureApply(index,defs[index].health,s.revision+1,false);changed=true;christmasStructureSync(true);}
    }
    if(!changed)return false;p->lastRequest=request;s.defenseCooldown[id]=gameTime+.5f;++christmas.event;
    audio.playAt(SND_AIR_DEBRIS,p->pos,cameraPos(),cameraRight(),.3f,1.2f);return true;
}
