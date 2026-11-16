#include "game.h"
#include "hunt_props.h"
#include <cmath>

namespace {
float wrap(float angle){return std::remainder(angle,2*PI);}
}

void Game::huntRotateLocal(float deltaYaw,float dt){
    if(!huntOn())return;
    const float step=std::isfinite(dt)?clampf(dt,0,.25f):0;
    const int id=pvpLocalId();auto* self=hunt.find(id);const auto* vital=pvpm.find(id);
    auto& turn=huntNet.propTurn;
    const bool active=state==ST_PLAY&&!pvpm.over&&vital&&huntCanAct(id)&&huntPlayerDisguised(hunt,id);
    if(!active)turn=HuntPropTurn();
    else {
        if(turn.epoch!=hunt.epoch||turn.life!=vital->life||turn.kind!=self->prop||std::fabs(turn.form-self->propChangedAt)>.02f){
            turn=HuntPropTurn();turn.epoch=hunt.epoch;turn.life=vital->life;turn.kind=self->prop;
            turn.form=self->propChangedAt;turn.yaw=turn.sentYaw=self->propYaw;
        }
        turn.sendIn=std::max(0.f,turn.sendIn-step);
        if(turn.pending){
            turn.pendingFor+=step;
            if(std::fabs(wrap(self->propYaw-turn.yaw))<.0015f||turn.pendingFor>2.f)turn.pending=false;
        }
        const bool held=mouseDown[1];
        if(!turn.pending&&!turn.held)turn.yaw=self->propYaw;
        // Relative input preserves the offset between camera and object: pressing
        // RMB never snaps the disguise toward wherever free look was pointing.
        if(held&&std::isfinite(deltaYaw))turn.yaw=wrap(turn.yaw+deltaYaw);
        const bool changed=std::fabs(wrap(turn.yaw-turn.sentYaw))>.0005f;
        if(changed&&(turn.sendIn<=0||(!held&&turn.held))){
            huntSendInput(HUNT_ROTATE,(int)std::lround(turn.yaw*1000.f));
            turn.sentYaw=turn.yaw;turn.sendIn=.1f;turn.pending=true;turn.pendingFor=0;
        }
        turn.held=held;
        // Predict only the local visual angle. Authoritative hit bounds and the
        // replicated state continue to use the host-accepted propYaw.
        self->propVisualYaw=(held||turn.pending)?turn.yaw:self->propYaw;
        self->propVisualValid=true;
    }
}

// Hunt updates also run while spectating or in the LAN pause menu. Advancing
// remote angles here prevents those cameras retaining an old object heading.
void huntAdvancePropVisuals(HuntState& hunt,int localId,bool localPrediction,float dt){
    const float blend=1-std::exp(-20*(std::isfinite(dt)?clampf(dt,0,.25f):0));
    for(auto& p:hunt.players){
        if(!huntPlayerDisguised(hunt,p.id)){p.propVisualValid=false;continue;}
        if(p.id==localId&&localPrediction)continue;
        if(!p.propVisualValid)p.propVisualYaw=p.propYaw;
        else p.propVisualYaw=wrap(p.propVisualYaw+wrap(p.propYaw-p.propVisualYaw)*blend);
        p.propVisualValid=true;
    }
}
