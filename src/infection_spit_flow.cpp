#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

float Game::infectionSpitRemaining() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;if(!p)return 0;
    const auto& f=infectionSpitControl;
    float left=(f.life==p->life&&f.request>0&&f.reply==f.request?f.readyUntil:p->infection.nextSpit)-pvpm.t;
    if(f.waiting&&f.reply<f.request)left=std::max(left,f.sentAt+INFECTION_SPIT_RECHARGE-gameTime);
    return std::max(0.f,left);
}

void Game::infectionSpitFlowUpdate() {
    auto& f=infectionSpitControl;const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(f.epoch!=pvpm.epoch||f.life!=(p?p->life:0)){
        f={};f.epoch=pvpm.epoch;f.life=p?p->life:0;
        if(p){f.request=p->infection.spitRequest;f.hitSeen=p->infection.spitHitSerial;}
    }
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SPITTER||pvpm.over){f.waiting=false;f.queuedUntil=0;f.animationAt=-10;f.hitAt=-10;f.feedbackUntil=0;return;}
    if(state!=ST_PLAY||msUi.open||wpnMenuOpen||showScores)f.queuedUntil=0;
    if(f.waiting&&gameTime-f.sentAt>5){f.waiting=false;f.queuedUntil=0;f.feedback=IP_CONNECTION_DELAY;f.feedbackUntil=gameTime+1.3f;f.cancelAt=gameTime;}
    if(p->infection.spitRequest==f.request&&p->infection.spitResult>IP_READY){
        std::ostringstream out;out<<"IX "<<pvpm.epoch<<" P "<<p->id<<' '<<p->life<<' '<<f.request<<' '<<p->infection.spitResult<<' '
            <<std::lround(p->infection.nextSpit*1000)<<' '<<std::lround(p->infection.spitAt*1000);
        infectionSpitRead(out.str());
    }
    const bool ready=infectionSpitRemaining()<=.0001f&&!f.waiting;
    if(ready&&!f.wasReady){f.readyAt=gameTime;if(state==ST_PLAY)audio.play(SND_UI_HOVER,.15f,0,1.2f);}
    f.wasReady=ready;
}

void Game::infectionClassInput() {
    infectionSpitFlowUpdate();
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;auto& f=infectionSpitControl;
    if(!p||!p->alive||p->infection.kind!=INFECTION_SPITTER||p->team!=INFECTION_INFECTED||!infectionCanFight()||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open)return;
    if(f.queuedUntil>0&&gameTime>f.queuedUntil+.0001f)f.queuedUntil=0;
    if(pvpm.infectionSilenced(p->id)){f.queuedUntil=0;return;} // infectionPowerKeyMuted answers the key
    if(f.waiting)return;
    const float left=std::max(infectionSpitRemaining(),meleeTimer);
    if(actPressed(ACT_GRENADE)){
        f.aimFrom=cameraPos();f.aimDir=cameraForward(false); // aim is fixed at the press, not at release
        if(left>0){
            if(left<=INFECTION_SPIT_BUFFER+.0001f){f.queuedUntil=gameTime+INFECTION_SPIT_BUFFER;f.feedback=IP_QUEUED;}
            else {f.queuedUntil=0;f.feedback=infectionSpitRemaining()>0?IP_RECHARGING:IP_BUSY;}
            f.feedbackUntil=gameTime+.65f;
        }else f.queuedUntil=gameTime+INFECTION_SPIT_BUFFER;
    }
    if(f.queuedUntil<=0||left>.0001f)return;
    f.queuedUntil=0;f.request=std::max(f.request,p->infection.spitRequest)+1;f.waiting=true;
    f.sentAt=f.animationAt=gameTime;f.cancelAt=-10;f.feedbackUntil=0;f.result=IP_READY;
    infectionAttackCharge=0;infectionVoiceSpit(p->id,player.pos);player.shake=std::max(player.shake,.035f);
    if(net.isHost()){const Vec3 look=f.aimFrom+f.aimDir;infectionLaunchSpit(p->id,pvpm.epoch,p->life,f.request,&look,&f.aimFrom);}
    else net.sendModeInput("MI IS "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(f.request)
        +" "+std::to_string(std::atan2(-f.aimDir.x,-f.aimDir.z))+" "+std::to_string(std::asin(clampf(f.aimDir.y,-1,1)))
        +" "+std::to_string(f.aimFrom.x)+" "+std::to_string(f.aimFrom.y)+" "+std::to_string(f.aimFrom.z));
}

void Game::infectionSpitRead(const std::string& line) {
    std::istringstream in(line);std::string tag,extra;char kind;int epoch,id,life;
    if(!(in>>tag>>epoch>>kind>>id>>life)||tag!="IX"||epoch!=pvpm.epoch||id!=pvpLocalId()||life!=pvpAppliedLife)return;
    const auto* p=infectionOn()?pvpm.find(id):nullptr;auto& f=infectionSpitControl;
    if(!p||!p->alive||p->life!=life||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SPITTER||f.epoch!=epoch||f.life!=life)return;
    if(kind=='Q'){
        int serial;if(!(in>>serial)||in>>extra||serial<=f.hitSeen||serial>10000000)return;
        f.hitSeen=serial;if(gameTime-f.hitAt>.08f)audio.play(SND_EX_TOXIC_SPLASH,.26f,0,1.2f);f.hitAt=gameTime;return;
    }
    int request,result,ready,at;
    if(kind!='P'||!(in>>request>>result>>ready>>at)||in>>extra||request!=f.request||request<=0||result<=IP_READY||result>IP_UNAVAILABLE||
       ready<0||ready>10000000||at< -10000||at>10000000||request<f.reply)return;
    if(request==f.reply&&(result==f.result||f.result!=IP_WINDUP))return;
    f.reply=request;f.result=result;f.readyUntil=ready*.001f;
    if(result==IP_WINDUP){f.waiting=true;return;}
    f.waiting=false;
    if(result!=IP_RELEASED){f.feedback=result;f.feedbackUntil=gameTime+1.2f;f.queuedUntil=0;f.cancelAt=gameTime;audio.play(SND_UI_CLICK,.18f,0,.7f);}
}

float Game::infectionSpitPoseAge() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->infection.kind!=INFECTION_SPITTER||p->team!=INFECTION_INFECTED)return -1;
    const auto& f=infectionSpitControl;
    return f.epoch==pvpm.epoch&&f.life==p->life&&f.animationAt>=0?gameTime-f.animationAt:pvpm.t-p->infection.spitAt;
}
float Game::infectionSpitPoseWeight() const {
    const auto& f=infectionSpitControl;
    const float cancel=f.cancelAt>=f.animationAt?1-smoothstepf(0,.10f,gameTime-f.cancelAt):1.f;
    const float claw=meleeTimer>0?smoothstepf(0,.10f,meleeDur-meleeTimer):0.f;
    return cancel*(1-claw);
}
bool Game::infectionSpitHandsBusy() const {
    const float age=infectionSpitPoseAge();
    return age>=0&&age<INFECTION_SPIT_WINDUP&&infectionSpitPoseWeight()>.01f;
}

Vec3 Game::infectionSpitDrawPosition(const InfectionSpit& shot) const {
    const auto it=infectionSpitVisuals.find(shot.id);
    return !net.isHost()&&shot.impact<0&&it!=infectionSpitVisuals.end()?it->second.pos:shot.pos;
}
void Game::infectionSpitVisualUpdate(float dt) {
    if(!infectionOn())return;
    if(infectionPoisonEpoch!=pvpm.epoch){infectionPoisonEpoch=pvpm.epoch;infectionSpitVisuals.clear();infectionPoisonExposure.clear();infectionPoisonClock=-1;}
    for(const auto& shot:pvpm.infection.spit){
        if(!shot.released||pvpm.t<shot.born)continue;
        auto& v=infectionSpitVisuals[shot.id];v.seenAt=gameTime;
        const float age=clampf(pvpm.t-shot.simulated,0,.10f);
        Vec3 target=shot.pos+shot.velocity*age+Vec3(0,-.5f*INFECTION_SPIT_GRAVITY*age*age,0);
        if(shot.impact>=0)target=shot.pos;
        if(!v.initialized||shot.impact>=0||length2(target-v.pos)>4.f)v.pos=target;
        else if(dt>0){
            Vec3 advance=v.pos+shot.velocity*dt+Vec3(0,-.5f*INFECTION_SPIT_GRAVITY*dt*dt,0);
            Vec3 next=lerp(advance,target,1-std::exp(-dt*24));
            const Vec3 delta=next-v.pos;const float span=length(delta);float wall;Vec3 normal;
            if(span>.00001f&&infectionSpitWorld(v.pos,delta/span,span,wall,normal))next=v.pos+delta/span*std::max(0.f,wall-.001f);
            v.pos=next;
        }
        v.initialized=true;
        if(shot.impact>=0&&!v.impactHeard){
            v.impactHeard=true;
            if(pvpm.t-shot.impact<.5f){audio.playAt(SND_EX_TOXIC_SPLASH,shot.pos,cameraPos(),cameraRight(),.45f,.92f);
                if(fxRoom(12))for(int i=0;i<12;++i){const float angle=i*2*PI/12;Particle drop;
                    drop.pos=shot.pos+Vec3(0,.12f,0);drop.vel={std::sin(angle)*1.7f,1.2f+hashf(shot.id*31+i),std::cos(angle)*1.7f};
                    drop.color={.35f,.8f,.05f};drop.life=drop.maxLife=.35f;drop.size0=.045f;drop.size1=.01f;drop.alpha=.8f;drop.drag=1;fx.ps.push_back(drop);}}
        }
    }
    for(auto it=infectionSpitVisuals.begin();it!=infectionSpitVisuals.end();)if(gameTime-it->second.seenAt>4)it=infectionSpitVisuals.erase(it);else ++it;
}

void Game::infectionSpitHud() {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_SPITTER||pvpm.over)return;
    const auto& f=infectionSpitControl;const float u=hud720((float)width,(float)height),x=width*.5f,y=height*.77f,left=infectionSpitRemaining();
    const float progress=1-clampf(left/INFECTION_SPIT_RECHARGE,0,1),pulse=1-smoothstepf(0,.65f,gameTime-f.readyAt);
    const Vec4 green(.48f+.25f*pulse,1,.22f,.95f);const float r=(15+2*pulse)*u;
    for(int i=0;i<40;++i){const float a=-PI*.5f+i*2*PI/40,b=a+2*PI/40*.8f;
        hud.line(x-92*u+std::cos(a)*r,y+std::sin(a)*r,x-92*u+std::cos(b)*r,y+std::sin(b)*r,2*u,(i+.5f)/40<=progress?green:Vec4(.12f,.22f,.08f,.8f));}
    const char* labels[]={"POISON READY","THROWING...","POISON READY","RECHARGING","THROW BLOCKED","SPAWN PROTECTED","HANDS / POISON BUSY","OUT OF RANGE","NOT READY","THROW QUEUED","CONNECTION DELAY"};
    const int status=gameTime<f.feedbackUntil?f.feedback:f.waiting?IP_WINDUP:left>0?IP_RECHARGING:IP_READY;
    std::string label=labels[clampInt(status,0,IP_CONNECTION_DELAY)];
    if(status==IP_RECHARGING){char seconds[24];snprintf(seconds,sizeof(seconds)," / %.1fs",left);label+=seconds;}
    hud.centered(fontSmall,x+9*u,y,.32f*u,gameTime<f.feedbackUntil&&status!=IP_QUEUED?Vec4(1,.6f,.35f,1):green,label);
    const float hit=1-smoothstepf(0,.28f,gameTime-f.hitAt);
    if(hit>0)for(int a:{-1,1})for(int b:{-1,1})hud.line(x+a*7*u,height*.5f+b*7*u,x+a*12*u,height*.5f+b*12*u,2*u,{.55f,1,.13f,hit});
}

void Game::infectionDrawSpit() {
    if(!infectionOn()||pvpm.over)return;
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);
    for(const auto& shot:pvpm.infection.spit){
        if(!shot.released||pvpm.t<shot.born)continue;
        const float age=shot.impact<0?0:pvpm.t-shot.impact,fade=shot.impact<0?1:infectionPoisonFade(age);if(fade<=0)continue;
        const Vec3 at=infectionSpitDrawPosition(shot);const float radius=shot.impact<0?INFECTION_SPIT_RADIUS:INFECTION_POISON_RADIUS*smoothstepf(0,.16f,age);
        sceneShader.set1f("uEmissive",(2.3f+.6f*std::sin(pvpm.t*14+shot.id))*fade);
        sceneShader.set3f("uBaseColor",Vec3(.24f,.88f,.035f)*(.12f+.88f*fade));
        sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling({radius,shot.impact<0?INFECTION_SPIT_RADIUS:.025f*fade,radius}));sphereMesh.draw();
        if(shot.impact<0){
            const Vec3 dir=normalize(shot.velocity);
            for(int i=1;i<=7;++i){const float trail=i/7.f;Vec3 p=at-dir*(i*.12f)+Vec3(std::sin(pvpm.t*25+i)*.035f,std::cos(pvpm.t*19+i)*.035f,0);
                sceneShader.set3f("uBaseColor",.12f,.58f*(1-trail*.6f),.025f);sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::scaling(Vec3(.11f*(1-trail*.85f))));sphereMesh.draw();}
            sceneShader.set3f("uBaseColor",.65f,1,.18f);sceneShader.set1f("uEmissive",4.f);sceneShader.setMat4("uModel",Mat4::translation(at)*Mat4::scaling(Vec3(.085f)));sphereMesh.draw();
        }else for(int i=0;i<10;++i){const float angle=i*PI/5+shot.id+pvpm.t*.22f,rise=std::fmod(gameTime*.7f+i*.15f,1.f);
            const Vec3 bubble=at+Vec3(std::sin(angle)*radius*.63f,rise*.55f*fade,std::cos(angle)*radius*.63f);
            sceneShader.setMat4("uModel",Mat4::translation(bubble)*Mat4::scaling(Vec3(.05f*(1-rise)*fade)));sphereMesh.draw();}
    }
    sceneShader.set1f("uEmissive",0);sceneShader.set3f("uBaseColor",1,1,1);
}
