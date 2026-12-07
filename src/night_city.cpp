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

bool Game::nightCityOn() const{return infectionOn()&&nightCity.map==mapIndex;}
bool Game::nightCityJammed(int id) const{
    if(!nightCityOn())return false;const auto* p=pvpm.find(id);
    if(!p||!p->alive||p->team!=INFECTION_SURVIVOR)return false;
    Vec3 at=p->pos;if(id==pvpLocalId())at=player.pos;else if(const auto* peer=net.findById(id))at={peer->rx,peer->ry,peer->rz};
    return nightCityLightContains(at);
}

void Game::nightCityGeometry(){
    const int first=nightCity.firstCollider;if(first<0||first+NC_PARTS*NC_LIFTS>int(colliders.size()))return;
    for(int l=0;l<NC_LIFTS;++l){const auto& s=nightCity.lifts[l];const auto c=nightCityLiftOrigin(l);const float h=nightCityLiftHeight(s,nightCity.clock),door=nightCityLiftDoor(s,nightCity.clock);
        auto box=[&](int part,Vec3 at,Vec3 size,bool cage=false){auto& b=colliders[first+l*NC_PARTS+part];b={at-size*.5f,at+size*.5f};b.mat=MAT_METAL;b.flags=CF_NO_NAV|(cage?(CF_NO_VISION|CF_NO_BULLET):0);};
        box(0,c+Vec3(0,h-.10f,0),{3.3f,.2f,3.3f});box(1,c+Vec3(0,h+2.85f,0),{3.3f,.16f,3.3f});
        box(2,c+Vec3(-1.60f,h+1.38f,0),{.10f,2.76f,3.2f},true);box(3,c+Vec3(1.60f,h+1.38f,0),{.10f,2.76f,3.2f},true);
        box(4,c+Vec3(0,h+1.38f,1.60f),{3.2f,2.76f,.10f},true);
        for(int side=0;side<2;++side){const float sign=side?1.f:-1.f;
            box(5+side,c+Vec3(sign*(.775f+1.55f*door),h+1.37f,-1.61f),{1.55f,2.74f,.12f});
            for(int f=0;f<NC_FLOORS;++f){const float open=f==s.floor&&s.phase!=NC_MOVING?door:0;
                box(7+f*2+side,c+Vec3(sign*(.775f+1.55f*open),f*4+1.37f,-1.79f),{1.55f,2.74f,.12f});}
        }
    }
}

bool Game::nightCityRequest(int id,int epoch,int life,int serial,int lift,int floor){
    if(!nightCityOn()||(net.active()&&!net.isHost())||pvpm.over||epoch!=pvpm.epoch||life<=0||serial<=0||lift<0||lift>=NC_LIFTS||floor<0||floor>=NC_FLOORS)return false;
    const auto* p=pvpm.find(id);if(!p||!p->alive||!p->connected||p->life!=life)return false;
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
    return out.str();
}
bool Game::nightCityRead(const std::string& line){
    if(!nightCityOn()||net.isHost()||line.rfind("NC ",0)!=0)return false;
    int epoch,sequence;float clock;std::string extra;auto next=nightCity.lifts;std::istringstream in(line.substr(3));
    if(!(in>>epoch>>sequence>>clock)||epoch!=pvpm.epoch||sequence<0||!std::isfinite(clock)||clock<0||clock>86400)return false;
    if(nightCity.epoch==epoch&&sequence<=nightCity.seen)return false;
    for(auto& s:next){
        if(!(in>>s.phase>>s.floor>>s.target>>s.queue>>s.trip>>s.began>>s.from)||s.phase<NC_OPEN||s.phase>NC_OPENING||s.floor<0||s.floor>=NC_FLOORS||s.target<0||s.target>=NC_FLOORS||s.queue<0||s.queue>=16||s.trip<0||!std::isfinite(s.began)||s.began<0||s.began>clock+.01f||!std::isfinite(s.from)||s.from<0||s.from>12)return false;
        if(s.phase==NC_MOVING&&(std::fabs(s.from-s.floor*4.f)>.01f||s.floor==s.target))return false;
    }
    if(in>>extra)return false;
    const bool fresh=nightCity.epoch!=epoch;nightCity.epoch=epoch;nightCity.seen=sequence;nightCity.sequence=sequence;
    // Snap the clock on first contact; thereafter correct gently, never run
    // a lift backwards for an older datagram. Phase endpoints stop prediction.
    nightCity.clock=fresh?clock:std::max(nightCity.clock,clock);
    nightCity.lifts=next;
    if(fresh)for(int l=0;l<NC_LIFTS;++l)nightCity.previousHeight[l]=nightCityLiftHeight(next[l],nightCity.clock);
    return true;
}

void Game::nightCityUpdate(float dt){
    if(!nightCityOn())return;auto& n=nightCity;const bool host=!net.active()||net.isHost();
    if(n.epoch!=pvpm.epoch){const int map=n.map,first=n.firstCollider;n={};n.map=map;n.firstCollider=first;n.epoch=pvpm.epoch;}
    n.clock+=clampf(dt,0,.25f);
    if(host){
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
        n.sync-=dt;if(n.sync<=0){++n.sequence;net.sendPvp(nightCitySnapshot(),true);n.sync=.2f;}
    }
    // Owners ride the same authoritative trajectory. Their normal pose stream
    // carries their position to the host; no competing remote teleport writer.
    const auto* local=pvpm.find(pvpLocalId());
    for(int l=0;l<NC_LIFTS;++l){const auto& s=n.lifts[l];const float h=nightCityLiftHeight(s,n.clock),delta=h-n.previousHeight[l];
        const auto origin=nightCityLiftOrigin(l);const bool roof=std::fabs(player.pos.x-origin.x)<1.6f&&std::fabs(player.pos.z-origin.z)<1.6f&&std::fabs(player.pos.y-(n.previousHeight[l]+2.93f))<.14f;
        if(local&&local->alive&&(nightCityInCab(player.pos,l,n.previousHeight[l],.03f)||roof)){
            player.pos.y+=delta;
            if(infectionStalkerActive(local->id)){auto* p=pvpm.find(local->id);p->infection.stalker.previous.y+=delta;}
        }
        n.previousHeight[l]=h;
        const Vec3 sound=nightCityLiftOrigin(l)+Vec3(0,h+1.2f,0);
        if(n.heardPhase[l]!=s.phase){if(s.phase==NC_OPENING)audio.playAt(SND_NIGHT_LIFT_CHIME,sound,cameraPos(),cameraRight(),.45f);else if(s.phase==NC_CLOSING)audio.playAt(SND_NIGHT_LIFT_DOOR,sound,cameraPos(),cameraRight(),.4f);n.heardPhase[l]=s.phase;}
        if(s.phase==NC_MOVING&&n.clock>=n.motorAt[l]){audio.playAt(SND_NIGHT_LIFT_MOTOR,sound,cameraPos(),cameraRight(),.28f);n.motorAt[l]=n.clock+.85f;}
    }
    nightCityGeometry();
    const bool jam=nightCityJammed(pvpLocalId());if(jam!=n.wasJammed){n.jamCue=.65f;audio.play(SND_RELOAD,.28f,0,jam?.65f:1.25f);n.wasJammed=jam;}
    n.jam+=(float(jam)-n.jam)*(1-std::exp(-dt*(jam?18.f:14.f)));n.jamCue=std::max(0.f,n.jamCue-dt);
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
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1f("uEmissive",.18f);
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
            if(part>=2&&part<=4){for(int i=0;i<9;++i){const bool back=part==4;const Vec3 at=b.center()+(back?Vec3(-1.4f+i*.35f,0,0):Vec3(0,0,-1.4f+i*.35f));box(at,{.045f,b.size().y,.045f},{.28f,.32f,.42f});}continue;}
            box(b.center(),b.size(),part<2?Vec3(.23f,.29f,.38f):Vec3(.22f,.29f,.36f));
            if(part>=5){sceneShader.set1f("uEmissive",1);box(b.center()+Vec3(0,.7f,-.067f),{b.size().x*.75f,.07f,.025f},neon);sceneShader.set1f("uEmissive",.18f);}
        }
        const float h=nightCityLiftHeight(nightCity.lifts[l],nightCity.clock);sceneShader.set1f("uEmissive",1);
        box(origin+Vec3(0,h+2.65f,0),{2.4f,.035f,.25f},neon);sceneShader.set1f("uEmissive",.18f);
    }
    sceneShader.set1f("uEmissive",0);
}

void Game::nightCityHud(){
    if(!nightCityOn())return;const float u=hud720(float(width),float(height));
    if(nightCity.wasJammed||nightCity.jamCue>0){hud.centered(fontSmall,width*.5f,height*.62f,.42f*u,nightCity.wasJammed?Vec4(1,.38f,.18f,1):Vec4(.25f,1,.65f,1),nightCity.wasJammed?"LIGHT INTERFERENCE / FIREARM JAMMED":"SIGNAL CLEAR / FIREARM READY");}
    for(int l=0;l<NC_LIFTS;++l){const auto& s=nightCity.lifts[l];const bool cab=nightCityInCab(player.pos,l,nightCityLiftHeight(s,nightCity.clock));bool nearby=cab;
        for(int f=0;f<4;++f)nearby|=length2(player.pos-nightCityLanding(l,f))<2.5f*2.5f;if(!nearby)continue;
        const char* phase=s.phase==NC_OPEN?"OPEN":s.phase==NC_CLOSING?"CLOSING":s.phase==NC_MOVING?"IN TRANSIT":"OPENING";
        const std::string title=std::string(l?"AZURE":"VIOLET")+" LIFT / "+phase+" / FLOOR "+std::to_string(s.phase==NC_MOVING?s.target:s.floor);
        hud.centered(fontSmall,width*.5f,height*.70f,.4f*u,{.55f,.8f,1,1},title.c_str());
        hud.centered(fontSmall,width*.5f,height*.74f,.30f*u,{.85f,.9f,1,1},cab?"1 GROUND  /  2 LEVEL 1  /  3 LEVEL 2  /  4 ROOF   -   E NEXT FLOOR":"E CALL LIFT  /  WAIT FOR DOORS");break;
    }
}
