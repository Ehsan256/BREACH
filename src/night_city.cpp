#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <iomanip>

namespace {
float travel(const NightLift& s){return std::max(.8f,std::fabs(s.target*NC_FLOOR_HEIGHT-s.from)/3.f);}
float ease(float x){return smoothstepf(0,1,clampf(x,0,1));}
int nextStop(const NightLift& s){
    for(int d=1;d<NC_FLOORS;++d)for(int sign:{1,-1}){const int f=s.floor+d*sign;if(f>=0&&f<NC_FLOORS&&(s.queue&(1<<f)))return f;}
    return s.floor;
}
bool doorway(Vec3 p,int l,int f){const auto c=nightCityLiftOrigin(l);return std::fabs(p.x-c.x)<1.95f&&std::fabs(p.z-(c.z-1.65f))<.7f&&p.y<f*4+2.8f&&p.y+1.8f>f*4;}
}

float nightCityLiftHeight(const NightLift& s,float t){return s.phase==NC_MOVING?lerpf(s.from,s.target*4.f,ease((t-s.began)/travel(s))):s.floor*4.f;}
float nightCityLiftDoor(const NightLift& s,float t){
    if(s.phase==NC_OPEN)return 1;
    if(s.phase==NC_MOVING)return 0;
    const float u=ease((t-s.began)/NC_DOOR_TIME);return s.phase==NC_CLOSING?1-u:u;
}
bool nightCityInCab(const Vec3& p,int l,float h,float margin){const auto c=nightCityLiftOrigin(l);return std::fabs(p.x-c.x)<1.5f+margin&&std::fabs(p.z-c.z)<1.5f+margin&&p.y>=h-.25f&&p.y<h+2.8f;}
bool nightCityRoomPowered(float started,float clock){return started<0||std::fmod(std::max(0.f,clock-started),NC_LIGHT_ON+NC_LIGHT_OFF)<NC_LIGHT_ON;}
float nightCityRoomRemaining(float started,float clock){if(started<0)return NC_LIGHT_ON;const float t=std::fmod(std::max(0.f,clock-started),NC_LIGHT_ON+NC_LIGHT_OFF);return (t<NC_LIGHT_ON?NC_LIGHT_ON:NC_LIGHT_ON+NC_LIGHT_OFF)-t;}

bool Game::nightCityOn() const{return infectionOn()&&nightCity.map==mapIndex;}

void Game::nightCityGeometry(){
    const int first=nightCity.firstCollider;if(first<0||first+NC_PARTS*NC_LIFTS>int(colliders.size()))return;
    for(int l=0;l<NC_LIFTS;++l){const auto& s=nightCity.lifts[l];const auto c=nightCityLiftOrigin(l);const float h=nightCityLiftHeight(s,nightCity.clock),door=nightCityLiftDoor(s,nightCity.clock);
        auto box=[&](int part,Vec3 at,Vec3 size,bool cage=false){auto& b=colliders[first+l*NC_PARTS+part];b={at-size*.5f,at+size*.5f};b.mat=MAT_METAL;b.flags=CF_NO_NAV|(cage?(CF_NO_VISION|CF_NO_BULLET):0);};
        box(0,c+Vec3(0,h-.10f,0),{3.3f,.2f,3.3f});box(1,c+Vec3(0,h+2.85f,0),{3.3f,.16f,3.3f});
        box(2,c+Vec3(-1.60f,h+1.38f,0),{.10f,2.76f,3.2f},true);box(3,c+Vec3(1.60f,h+1.38f,0),{.10f,2.76f,3.2f},true);
        box(4,c+Vec3(0,h+.225f,1.60f),{3.2f,.45f,.10f});
        box(15,c+Vec3(0,h+2.70f,1.60f),{3.2f,.12f,.10f});
        box(16,c+Vec3(-1.4f,h+1.545f,1.60f),{.4f,2.19f,.10f});
        box(17,c+Vec3(1.4f,h+1.545f,1.60f),{.4f,2.19f,.10f});
        for(int side=0;side<2;++side){const float sign=side?1.f:-1.f;
            box(5+side,c+Vec3(sign*(.775f+1.55f*door),h+1.37f,-1.61f),{1.55f,2.74f,.12f});
            for(int f=0;f<NC_FLOORS;++f){const float open=f==s.floor&&s.phase!=NC_MOVING?door:0;
                box(7+f*2+side,c+Vec3(sign*(.775f+1.55f*open),f*4+1.37f,-1.79f),{1.55f,2.74f,.12f});}
        }
    }
}

bool Game::nightCityRequest(int id,int epoch,int life,int serial,int lift,int floor){
    if(!nightCityOn()||(net.active()&&!net.isHost())||pvpm.over||epoch!=pvpm.epoch||life<=0||serial<=0||lift<0||lift>=NC_LIFTS||floor<0||floor>=NC_FLOORS)return false;
    const auto* p=pvpm.find(id);if(!p||!p->alive||!p->connected||p->life!=life||infectionMindControlled(id))return false;
    Vec3 at=p->pos;if(id==pvpLocalId())at=player.pos;else if(const auto* peer=net.findById(id))at={peer->rx,peer->ry,peer->rz};else return false;
    auto& s=nightCity.lifts[lift];
    // Allow the normal one-packet pose delay while stepping across the sill.
    const bool inside=nightCityInCab(at,lift,nightCityLiftHeight(s,nightCity.clock),.25f);
    if(!inside&&length2(at-nightCityLanding(lift,floor))>2.5f*2.5f)return false;
    auto& r=nightCity.requests[id];if(r.life!=life)r={life,0,-10};
    if(serial<=r.serial||nightCity.clock-r.at<.18f)return false;
    r.serial=serial;r.at=nightCity.clock;
    if(floor==s.floor&&s.phase==NC_OPEN)s.began=nightCity.clock;
    else if(floor==s.floor&&s.phase==NC_CLOSING){const float elapsed=clampf(nightCity.clock-s.began,0,NC_DOOR_TIME);s.phase=NC_OPENING;s.began=nightCity.clock-(NC_DOOR_TIME-elapsed);}
    else s.queue|=1<<floor;
    nightCity.sync=0;return true;
}

std::string Game::nightCitySnapshot() const{
    std::ostringstream out;out<<std::fixed<<std::setprecision(5)<<"NC "<<pvpm.epoch<<' '<<nightCity.sequence<<' '<<nightCity.clock;
    for(const auto& s:nightCity.lifts)out<<' '<<s.phase<<' '<<s.floor<<' '<<s.target<<' '<<s.queue<<' '<<s.trip<<' '<<s.began<<' '<<s.from;
    for(float start:nightCity.roomStarted)out<<' '<<start;
    return out.str();
}
bool Game::nightCityRead(const std::string& line){
    if(!nightCityOn()||net.isHost()||line.rfind("NC ",0)!=0)return false;
    int epoch,sequence;float clock;std::string extra;auto next=nightCity.lifts;auto rooms=nightCity.roomStarted;std::istringstream in(line.substr(3));
    if(!(in>>epoch>>sequence>>clock)||epoch!=pvpm.epoch||sequence<0||!std::isfinite(clock)||clock<0||clock>86400)return false;
    if(nightCity.epoch==epoch&&sequence<=nightCity.seen)return false;
    for(auto& s:next){
        if(!(in>>s.phase>>s.floor>>s.target>>s.queue>>s.trip>>s.began>>s.from)||s.phase<NC_OPEN||s.phase>NC_OPENING||s.floor<0||s.floor>=NC_FLOORS||s.target<0||s.target>=NC_FLOORS||s.queue<0||s.queue>=16||s.trip<0||!std::isfinite(s.began)||s.began<0||s.began>clock+.01f||!std::isfinite(s.from)||s.from<0||s.from>12)return false;
        if(s.phase==NC_MOVING&&(std::fabs(s.from-s.floor*4.f)>.01f||s.floor==s.target))return false;
    }
    for(float& start:rooms)if(!(in>>start)||!std::isfinite(start)||(start<0&&start!=-1)||start>clock+.01f)return false;
    if(in>>extra)return false;
    const bool fresh=nightCity.epoch!=epoch;nightCity.epoch=epoch;nightCity.seen=sequence;nightCity.sequence=sequence;
    // Snap the clock on first contact; thereafter correct gently, never run
    // a lift backwards for an older datagram. Phase endpoints stop prediction.
    nightCity.clock=fresh?clock:std::max(nightCity.clock,clock);
    nightCity.lifts=next;nightCity.roomStarted=rooms;
    if(fresh)for(int l=0;l<NC_LIFTS;++l)nightCity.previousHeight[l]=nightCityLiftHeight(next[l],nightCity.clock);
    return true;
}

void Game::nightCityUpdate(float dt){
    if(!nightCityOn())return;auto& n=nightCity;const bool host=!net.active()||net.isHost();
    if(n.epoch!=pvpm.epoch){const int map=n.map,first=n.firstCollider;n={};n.map=map;n.firstCollider=first;n.epoch=pvpm.epoch;}
    n.clock+=clampf(dt,0,.25f);
    if(host){
        if(!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE)for(const auto& p:pvpm.pl){
            if(!p.present||!p.connected||!p.alive||p.team!=INFECTION_SURVIVOR)continue;
            Vec3 at=p.pos;if(p.id==pvpLocalId())at=player.pos;else if(const auto* peer=net.findById(p.id))at={peer->rx,peer->ry,peer->rz};else continue;
            const int room=nightCityRoomAt(at);if(room>=0&&n.roomStarted[room]<0){n.roomStarted[room]=n.clock;n.sync=0;}
        }
        for(auto it=net.evModeIn.begin();it!=net.evModeIn.end();){if(it->line.rfind("MI NL ",0)!=0){++it;continue;}
            std::istringstream in(it->line.substr(6));int e,life,serial,l,f;std::string extra;
            if((in>>e>>life>>serial>>l>>f)&&!(in>>extra))nightCityRequest(it->player,e,life,serial,l,f);it=net.evModeIn.erase(it);
        }
        for(int l=0;l<NC_LIFTS;++l){auto& s=n.lifts[l];const int before=s.phase;
            bool blocked=false;for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive){Vec3 at=p.pos;
                if(p.id==pvpLocalId())at=player.pos;else if(const auto* peer=net.findById(p.id))at={peer->rx,peer->ry,peer->rz};
                blocked|=doorway(at,l,s.floor);}
            if(s.phase==NC_OPEN){s.queue&=~(1<<s.floor);if(s.queue&&!blocked&&n.clock-s.began>=NC_DWELL){s.target=nextStop(s);s.phase=NC_CLOSING;s.began=n.clock;}}
            else if(s.phase==NC_CLOSING){if(blocked){const float elapsed=clampf(n.clock-s.began,0,NC_DOOR_TIME);s.phase=NC_OPENING;s.began=n.clock-(NC_DOOR_TIME-elapsed);}else if(n.clock-s.began>=NC_DOOR_TIME){s.phase=NC_MOVING;s.from=s.floor*4.f;s.began=n.clock;++s.trip;}}
            else if(s.phase==NC_MOVING&&n.clock-s.began>=travel(s)){s.floor=s.target;s.phase=NC_OPENING;s.began=n.clock;s.queue&=~(1<<s.floor);}
            else if(s.phase==NC_OPENING&&n.clock-s.began>=NC_DOOR_TIME){s.phase=NC_OPEN;s.began=n.clock;}
            if(before!=s.phase)n.sync=0;
        }
        // Full replaceable snapshots must not queue behind lost combat/control
        // packets. Sequence/epoch checks reject reordering; the next 5 Hz state
        // repairs loss. Floor requests still use the reliable control channel.
        n.sync-=dt;if(n.sync<=0){++n.sequence;net.sendPvp(nightCitySnapshot(),false);n.sync=.2f;}
    }
    // Owners ride the same authoritative trajectory. Their normal pose stream
    // carries their position to the host; no competing remote teleport writer.
    const auto* local=pvpm.find(pvpLocalId());
    for(int l=0;l<NC_LIFTS;++l){const auto& s=n.lifts[l];const float h=nightCityLiftHeight(s,n.clock),delta=h-n.previousHeight[l];
        const auto origin=nightCityLiftOrigin(l);const bool roof=std::fabs(player.pos.x-origin.x)<1.6f&&std::fabs(player.pos.z-origin.z)<1.6f&&std::fabs(player.pos.y-(n.previousHeight[l]+2.93f))<.14f;
        if(local&&local->alive&&(nightCityInCab(player.pos,l,n.previousHeight[l],.03f)||roof||n.vaultLift==l)){
            player.pos.y+=delta;
            if(infectionStalkerActive(local->id)){auto* p=pvpm.find(local->id);p->infection.stalker.previous.y+=delta;}
        }
        n.previousHeight[l]=h;
        const Vec3 sound=nightCityLiftOrigin(l)+Vec3(0,h+1.2f,0);
        if(n.heardPhase[l]!=s.phase){if(s.phase==NC_OPENING)audio.playAt(SND_NIGHT_LIFT_CHIME,sound,cameraPos(),cameraRight(),.45f);else if(s.phase==NC_CLOSING)audio.playAt(SND_NIGHT_LIFT_DOOR,sound,cameraPos(),cameraRight(),.4f);n.heardPhase[l]=s.phase;}
        if(s.phase==NC_MOVING&&n.clock>=n.motorAt[l]){audio.playAt(SND_NIGHT_LIFT_MOTOR,sound,cameraPos(),cameraRight(),.28f);n.motorAt[l]=n.clock+.85f;}
    }
    nightCityGeometry();
    if(!local||!local->alive||local->life!=n.vaultLife||local->team!=INFECTION_INFECTED||pvpm.over)n.vaultLift=-1;
    for(int i=0;i<NC_ROOMS;++i){const int on=nightCityRoomPowered(n.roomStarted[i],n.clock);
        if(n.heardPower[i]>=0&&n.heardPower[i]!=on){const auto at=nightCityLightRooms()[i].center();if(length2(cameraPos()-at)<16*16&&lineOfSight(cameraPos(),at))audio.playAt(SND_ENERGY,at,cameraPos(),cameraRight(),.26f);}
        n.heardPower[i]=on;
    }
}

bool Game::nightCityVaultMove(float dt,const Vec3& wish){
    auto& n=nightCity;auto* p=pvpm.find(pvpLocalId());
    if(!nightCityOn()||!p||!p->alive||p->team!=INFECTION_INFECTED||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE){n.vaultLift=-1;return false;}
    if(n.vaultLift>=0&&n.vaultLife!=p->life)n.vaultLift=-1;
    // Reach the rear window physically. Forward plus jump/flight climbs its
    // low sill; this cannot pull a player through the side walls or across a map.
    if(n.vaultLift<0&&wish.z<-.2f&&(actDown(ACT_JUMP)||!player.onGround||infectionStalkerActive(p->id)||infectionGrappleActive(p->id))){
        for(int l=0;l<NC_LIFTS;++l){const float h=nightCityLiftHeight(n.lifts[l],n.clock);const Vec3 rel=player.pos-nightCityLiftOrigin(l)-Vec3(0,h,0);
            if(std::fabs(rel.x)>.8f||rel.z<2.04f||rel.z>2.85f||rel.y<-.85f||rel.y>1.05f)continue;
            n.vaultLift=l;n.vaultLife=p->life;n.vaultTime=0;n.vaultFrom=rel;
            if(infectionGrappleActive(p->id))infectionGrappleInput(true);
            if(infectionStalkerActive(p->id))infectionStalkerInput('D');
            player.mantleT=player.slideT=0;break;
        }
    }
    if(n.vaultLift<0)return false;
    const float h=nightCityLiftHeight(n.lifts[n.vaultLift],n.clock);const auto origin=nightCityLiftOrigin(n.vaultLift)+Vec3(0,h,0);
    n.vaultTime=std::min(.44f,n.vaultTime+clampf(dt,0,.05f));
    const Vec3 up(n.vaultFrom.x,.55f,2.2f),over(n.vaultFrom.x,.55f,.9f),land(n.vaultFrom.x,.02f,.9f);
    Vec3 target;
    if(n.vaultTime<.14f)target=lerp(n.vaultFrom,up,ease(n.vaultTime/.14f));
    else if(n.vaultTime<.32f)target=lerp(up,over,ease((n.vaultTime-.14f)/.18f));
    else target=lerp(over,land,ease((n.vaultTime-.32f)/.12f));
    target+=origin;
    const Vec3 from=player.pos;const int steps=std::max(1,int(std::ceil(length(target-from)/.07f)));
    for(int i=1;i<=steps;++i){const auto at=lerp(from,target,float(i)/steps);
        if(circleBlocked(at.x,at.z,at.y+.015f,.35f,1.77f,0)){n.vaultLift=-1;player.vel={};return true;}
        player.pos=at;
    }
    player.vel={};player.onGround=false;
    if(n.vaultTime>=.44f){n.vaultLift=-1;player.onGround=true;player.vel={0,0,-2};}
    return true;
}

void Game::nightCityLights(int budget,bool roomsOnly){
    if(!nightCityOn())return;
    auto add=[&](Vec3 p,Vec3 color,float radius){if(pointCount>=budget)return;const int i=pointCount++;pointPos[i*4]=p.x;pointPos[i*4+1]=p.y;pointPos[i*4+2]=p.z;pointPos[i*4+3]=radius;pointColor[i*3]=color.x;pointColor[i*3+1]=color.y;pointColor[i*3+2]=color.z;};
    const auto eye=cameraPos();
    if(roomsOnly){
        int nearest=-1;float distance=12*12;
        for(int i=0;i<NC_ROOMS;++i){const auto& r=nightCityLightRooms()[i];const auto at=Vec3(r.center().x,r.mx.y-1,r.center().z);const float d=length2(eye-at);
            if(nightCityRoomPowered(nightCity.roomStarted[i],nightCity.clock)&&d<distance&&lineOfSight(eye,at)){nearest=i;distance=d;}}
        if(nearest>=0){const auto& r=nightCityLightRooms()[nearest];add({r.center().x,r.mx.y-1,r.center().z},{3.1f,3.2f,2.9f},6.8f);}
    }else{
        const auto& flares=nightCityFlares();std::array<std::pair<float,int>,17> order{};
        for(int i=0;i<int(flares.size());++i)order[i]={length2(flares[i].pos-eye),i};
        std::sort(order.begin(),order.end());
        for(const auto& item:order){if(pointCount>=budget)break;const auto& f=flares[item.second];if(item.first>12*12||!lineOfSight(eye,f.pos))continue;
            const float flicker=.88f+.08f*std::sin(nightCity.clock*11+item.second)+.04f*std::sin(nightCity.clock*23+item.second*3);
            add(f.pos,f.color*flicker,f.radius);
        }
    }
}

void Game::nightCityInput(){
    if(!nightCityOn()||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open||pvpm.over)return;
    const auto* p=pvpm.find(pvpLocalId());if(!p||!p->alive)return;
    for(int l=0;l<NC_LIFTS;++l){const auto& s=nightCity.lifts[l];const bool cab=nightCityInCab(player.pos,l,nightCityLiftHeight(s,nightCity.clock));
        int floor=-1;
        if(cab){for(int f=0;f<NC_FLOORS;++f)if(pressed['1'+f]){floor=f;pressed['1'+f]=false;}if(pressed['E']){floor=(s.floor+1)%4;pressed['E']=false;}}
        else if(pressed['E'])for(int f=0;f<NC_FLOORS;++f)if(length2(player.pos-nightCityLanding(l,f))<2.5f*2.5f){floor=f;pressed['E']=false;break;}
        if(floor<0)continue;const int seq=++nightCity.localRequest;
        if(!net.active()||net.isHost())nightCityRequest(p->id,pvpm.epoch,p->life,seq,l,floor);
        else net.sendModeInput("MI NL "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+" "+std::to_string(seq)+" "+std::to_string(l)+" "+std::to_string(floor));
        break;
    }
}

void Game::nightCityDraw(){
    if(!nightCityOn()||nightCity.firstCollider<0)return;
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1f("uEmissive",0);
    auto visible=[&](Vec3 mn,Vec3 mx){
        const auto* m=sceneFrame.vp.m;
        for(int axis=0;axis<3;++axis)for(float sign:{-1.f,1.f}){
            const float x=m[3]+sign*m[axis],y=m[7]+sign*m[4+axis],z=m[11]+sign*m[8+axis],w=m[15]+sign*m[12+axis];
            if(x*(x>0?mx.x:mn.x)+y*(y>0?mx.y:mn.y)+z*(z>0?mx.z:mn.z)+w<-.01f)return false;
        }return true;
    };
    auto box=[&](Vec3 p,Vec3 s,Vec3 color){if(!visible(p-s*.5f,p+s*.5f))return;sceneShader.set3f("uBaseColor",color);sceneShader.setMat4("uModel",Mat4::translation(p)*Mat4::scaling(s));cubeMesh.draw();};
    for(int l=0;l<NC_LIFTS;++l){const auto origin=nightCityLiftOrigin(l);const auto neon=l?Vec3(.1f,.65f,1.4f):Vec3(.9f,.1f,1.4f);
        for(int part=0;part<NC_PARTS;++part){const auto& b=colliders[nightCity.firstCollider+l*NC_PARTS+part];if(length2(b.center()-cameraPos())>90*90)continue;
            if(part==2||part==3){for(int i=0;i<9;++i){const Vec3 at=b.center()+Vec3(0,0,-1.4f+i*.35f);box(at,{.045f,b.size().y,.045f},{.28f,.32f,.42f});}continue;}
            box(b.center(),b.size(),part<2?Vec3(.23f,.29f,.38f):Vec3(.22f,.29f,.36f));
            if(part>=5&&part<15){sceneShader.set1f("uEmissive",1);box(b.center()+Vec3(0,.7f,-.067f),{b.size().x*.75f,.07f,.025f},neon);sceneShader.set1f("uEmissive",0);}
        }
        const float h=nightCityLiftHeight(nightCity.lifts[l],nightCity.clock);sceneShader.set1f("uEmissive",1);
        box(origin+Vec3(0,h+2.65f,0),{2.4f,.035f,.25f},neon);
        box(origin+Vec3(0,h+.45f,1.67f),{2.4f,.04f,.04f},neon*.65f);sceneShader.set1f("uEmissive",0);
    }
    for(int i=0;i<NC_ROOMS;++i){if(!nightCityRoomPowered(nightCity.roomStarted[i],nightCity.clock))continue;
        const auto& r=nightCityLightRooms()[i];if(!visible(r.mn,r.mx))continue;const auto c=r.center();
        sceneShader.set1f("uEmissive",1);
        for(float dx:{-1.7f,0.f,1.7f})box({c.x+dx,r.mx.y-.22f,c.z},{.17f,.033f,r.size().z*.72f},{3.8f,3.6f,3.2f});
        for(float z:{r.mn.z,r.mx.z})box({c.x,r.mn.y+.025f,z},{r.size().x,.035f,.10f},{.08f,1.4f,1.1f});
    }
    sceneShader.set1f("uEmissive",1);
    for(const auto& f:nightCityFlares()){
        if(!visible(f.pos-Vec3(.3f),f.pos+Vec3(.3f))||length2(f.pos-cameraPos())>70*70)continue;
        const float flicker=.9f+.1f*std::sin(nightCity.clock*11+f.pos.x);
        box(f.pos-Vec3(0,.15f,0),{.065f,.25f,.065f},f.color*.45f);
        sceneShader.set3f("uBaseColor",f.color*flicker);sceneShader.setMat4("uModel",Mat4::translation(f.pos)*Mat4::scaling({.11f,.17f,.11f}));sphereMesh.draw();
    }
    sceneShader.set1f("uEmissive",0);
}

void Game::nightCityHud(){
    if(!nightCityOn())return;const float u=hud720(float(width),float(height));
    const int room=nightCityRoomAt(player.pos);
    if(room>=0){const bool on=nightCityRoomPowered(nightCity.roomStarted[room],nightCity.clock);
        const std::string message=nightCity.roomStarted[room]<0?"LIGHT ROOM / HUMAN ENTRY STARTS POWER CYCLE":std::string(on?"LIGHTS FAIL IN ":"POWER RETURNS IN ")+std::to_string(int(std::ceil(nightCityRoomRemaining(nightCity.roomStarted[room],nightCity.clock))))+"s";
        hud.centered(fontSmall,width*.5f,height*.62f,.34f*u,on?Vec4(.45f,1,.8f,1):Vec4(.65f,.42f,1,1),message.c_str());
    }
    if(infectionInfected(pvpLocalId()))for(int l=0;l<NC_LIFTS;++l){const auto rel=player.pos-nightCityLiftOrigin(l)-Vec3(0,nightCityLiftHeight(nightCity.lifts[l],nightCity.clock),0);
        if(std::fabs(rel.x)<1&&rel.z>2&&rel.z<3.5f&&std::fabs(rel.y)<1.5f)hud.centered(fontSmall,width*.5f,height*.66f,.3f*u,{.7f,.5f,1,1},"LIFT WINDOW / MOVE FORWARD + JUMP TO CLIMB IN");
    }
    for(int l=0;l<NC_LIFTS;++l){const auto& s=nightCity.lifts[l];const bool cab=nightCityInCab(player.pos,l,nightCityLiftHeight(s,nightCity.clock));bool nearby=cab;
        for(int f=0;f<4;++f)nearby|=length2(player.pos-nightCityLanding(l,f))<2.5f*2.5f;if(!nearby)continue;
        const char* phase=s.phase==NC_OPEN?"OPEN":s.phase==NC_CLOSING?"CLOSING":s.phase==NC_MOVING?"IN TRANSIT":"OPENING";
        const std::string title=std::string(l?"AZURE":"VIOLET")+" LIFT / "+phase+" / FLOOR "+std::to_string(s.phase==NC_MOVING?s.target:s.floor);
        hud.centered(fontSmall,width*.5f,height*.70f,.4f*u,{.55f,.8f,1,1},title.c_str());
        hud.centered(fontSmall,width*.5f,height*.74f,.30f*u,{.85f,.9f,1,1},cab?"1 GROUND  /  2 LEVEL 1  /  3 LEVEL 2  /  4 ROOF   -   E NEXT FLOOR":"E CALL LIFT  /  WAIT FOR DOORS");break;
    }
}
