#include "death_race.h"
#include "new_modes.h"
#include "phase5.h"
#include "death_race_arcade.h"
#include "death_race_rush.h"
#include "locomotion.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace {
float angle(float a){while(a>PI)a-=2*PI;while(a< -PI)a+=2*PI;return a;}
Vec3 flat(Vec3 p){p.y=0;return p;}
float wrap(float d,float len){d=std::fmod(d,len);return d<0?d+len:d;}
Vec3 forward(float yaw){return {-std::sin(yaw),0,-std::cos(yaw)};}
float yawOf(Vec3 d){return std::atan2(-d.x,-d.z);}
const DeathRaceActor* actor(const std::vector<DeathRaceActor>& a,int id){for(const auto& p:a)if(p.id==id&&p.connected)return &p;return nullptr;}
float widthAt(float distance,float len){const float u=distance/len;return u>.19f&&u<.24f?4.8f:u>.57f&&u<.68f?9.f:7.f;}
}

const std::vector<DeathRaceTuning>& deathRaceTuning(){
    static const std::vector<DeathRaceTuning> params={
        {"nitroCapacity",&DeathRaceConfig::nitroCapacity,40,150},{"nitroDrain",&DeathRaceConfig::nitroDrain,15,50},
        {"driveCharge",&DeathRaceConfig::driveCharge,0,3},{"driftCharge",&DeathRaceConfig::driftCharge,1,15},
        {"nitroCooldown",&DeathRaceConfig::nitroCooldown,.5f,5},{"nitroSpeed",&DeathRaceConfig::nitroSpeed,1.1f,1.5f},
        {"nitroAcceleration",&DeathRaceConfig::nitroAcceleration,1.2f,2.5f},{"driftGrip",&DeathRaceConfig::driftGrip,1.8f,5},
        {"driftMinimumSpeed",&DeathRaceConfig::driftMinimumSpeed,8,18},{"jumpReward",&DeathRaceConfig::jumpReward,0,12},
        {"nearMissReward",&DeathRaceConfig::nearMissReward,0,6},{"ramReward",&DeathRaceConfig::ramReward,0,15},
        {"tireReward",&DeathRaceConfig::tireReward,0,12},{"wreckReward",&DeathRaceConfig::wreckReward,0,35},
        {"tireHealth",&DeathRaceConfig::tireHealth,60,400},{"tireDamageMultiplier",&DeathRaceConfig::tireDamageMultiplier,.25f,1.5f},
        {"zoneHealth",&DeathRaceConfig::zoneHealth,150,1000},{"collisionDamage",&DeathRaceConfig::collisionDamage,.2f,3},
        {"collisionThreshold",&DeathRaceConfig::collisionThreshold,5,15},{"rollThreshold",&DeathRaceConfig::rollThreshold,18,40},
        {"rollRecovery",&DeathRaceConfig::rollRecovery,1.5f,5},{"pickupSeconds",&DeathRaceConfig::pickupSeconds,12,60},
        {"pickupNitro",&DeathRaceConfig::pickupNitro,15,70},{"repairHealth",&DeathRaceConfig::repairHealth,100,600},
        {"shieldSeconds",&DeathRaceConfig::shieldSeconds,2,8},{"shieldReduction",&DeathRaceConfig::shieldReduction,.25f,.8f},
        {"airControl",&DeathRaceConfig::airControl,.2f,.75f},{"landingDamage",&DeathRaceConfig::landingDamage,0,5},
        {"pursuitSpeed",&DeathRaceConfig::pursuitSpeed,0,.3f},{"pursuitCharge",&DeathRaceConfig::pursuitCharge,0,9},
        {"draftSeconds",&DeathRaceConfig::draftSeconds,.5f,2}
    };return params;
}
bool deathRaceParseConfig(const std::string& text,DeathRaceConfig& result,std::string* error){
    std::vector<std::pair<std::string,std::string>> pairs;
    if(!tuningReadJson(text,pairs,error))return false;
    DeathRaceConfig c;
    for(const auto& p:pairs){char* end=nullptr;const float f=std::strtof(p.second.c_str(),&end);
        if(!end||*end||!std::isfinite(f)){if(error)*error="non-numeric race setting";return false;}
        const auto& k=p.first;
        if(k=="laps")c.laps=int(clampf(f,1,5));
        else if(k=="countdown")c.countdown=clampf(f,2,15);
        else if(k=="matchSeconds")c.seconds=clampf(f,60,1200);
        else if(k=="vehicleHealth")c.health=clampf(f,100,20000);
        else if(k=="vehicleRespawnSeconds")c.respawn=clampf(f,2,20);
        else if(k=="spawnProtectionSeconds")c.protection=clampf(f,.5f,4);
        else if(k=="topSpeed")c.topSpeed=clampf(f,12,40);
        else if(k=="reverseSpeed")c.reverseSpeed=clampf(f,3,12);
        else if(k=="acceleration")c.acceleration=clampf(f,4,25);
        else if(k=="braking")c.braking=clampf(f,10,40);
        else if(k=="grip")c.grip=clampf(f,3,18);
        else if(k=="gravity")c.gravity=clampf(f,10,30);
        else if(k=="recoveryHoldSeconds")c.recoveryHold=clampf(f,1,5);
        else {bool found=false;for(const auto& setting:deathRaceTuning())if(k==setting.name){c.*setting.value=clampf(f,setting.minimum,setting.maximum);found=true;break;}
            if(!found){if(error)*error="unknown race setting: "+k;return false;}}
    }
    result=c;return true;
}
DeathRaceConfig deathRaceLoadConfig(){
    DeathRaceConfig c;std::ifstream f("assets/tuning/death_race.json");
    if(f){std::string text((std::istreambuf_iterator<char>(f)),{});deathRaceParseConfig(text,c);}
    return c;
}

const std::vector<DeathRaceTrackPoint>& deathRaceTrack(){
    static const auto track=[](){
        // A return circuit through the same Frostlight valley, outside the
        // original shelters. All coordinates already use the stretched map.
        const std::vector<Vec3> control={{0,0,-510},{70,0,-490},{113,0,-420},{113,0,-265},{110,0,-90},
            {111,0,115},{113,0,300},{105,0,455},{61,0,507},{0,0,516},{-63,0,496},
            {-113,0,427},{-113,0,265},{-110,0,65},{-112,0,-140},{-114,0,-340},{-88,0,-464},{-40,0,-505}};
        std::vector<DeathRaceTrackPoint> out;
        for(size_t i=0;i<control.size();++i){const auto a=control[(i+control.size()-1)%control.size()],b=control[i],c=control[(i+1)%control.size()],d=control[(i+2)%control.size()];
            for(int j=0;j<24;++j){float t=j/24.f,t2=t*t,t3=t2*t;
                Vec3 p=(b*2+(c-a)*t+(a*2-b*5+c*4-d)*t2+(b*3-a-c*3+d)*t3)*.5f;
                DeathRaceTrackPoint s;s.pos=p;if(!out.empty())s.distance=out.back().distance+length(p-out.back().pos);out.push_back(s);
            }
        }
        auto last=out.front();last.distance=out.back().distance+length(last.pos-out.back().pos);out.push_back(last);
        for(size_t i=0;i<out.size();++i){out[i].tangent=normalize(out[(i+1)%(out.size()-1)].pos-out[i].pos);out[i].halfWidth=widthAt(out[i].distance,out.back().distance);}
        out.back().tangent=out.front().tangent;return out;
    }();return track;
}
float deathRaceTrackLength(){return deathRaceTrack().back().distance;}
DeathRaceTrackPoint deathRaceTrackAt(float distance){
    const auto& track=deathRaceTrack();distance=wrap(distance,track.back().distance);
    auto it=std::upper_bound(track.begin(),track.end(),distance,[](float d,const DeathRaceTrackPoint& s){return d<s.distance;});
    size_t b=std::min(track.size()-1,size_t(it-track.begin())),a=b?b-1:0;
    auto p=track[a];const float u=(distance-p.distance)/std::max(.001f,track[b].distance-p.distance);
    p.pos=lerp(p.pos,track[b].pos,u);p.distance=distance;p.halfWidth=widthAt(distance,track.back().distance);p.pos.y=deathRaceRoadHeight(distance);return p;
}
DeathRaceTrackPoint deathRaceProject(const Vec3& position,float* lateral){
    const auto& track=deathRaceTrack();float best=1e30f,bestU=0;size_t segment=0;
    for(size_t i=0;i+1<track.size();++i){const Vec3 d=flat(track[i+1].pos-track[i].pos),v=flat(position-track[i].pos);float u=clampf(dot(v,d)/std::max(.001f,length2(d)),0,1);
        const float error=length2(v-d*u);if(error<best){best=error;segment=i;bestU=u;}}
    auto s=deathRaceTrackAt(lerpf(track[segment].distance,track[segment+1].distance,bestU));
    if(lateral)*lateral=dot(flat(position-s.pos),Vec3(-s.tangent.z,0,s.tangent.x));return s;
}
bool deathRaceNearTrack(const Vec3& pos,float margin){float side;auto s=deathRaceProject(pos,&side);return std::fabs(side)<s.halfWidth+margin;}
float deathRaceRoadHeight(float distance){
    // Gentle take-off ramps, open landing straights. Shared by the mesh and
    // suspension queries, so wheels never drive over an invisible ramp.
    const float len=deathRaceTrack().back().distance;float d=wrap(distance,len);
    for(float at:{len*.18f,len*.71f}){float x=d-at;if(x>=0&&x<24)return x*.13f;if(x>=24&&x<29)return 3.12f;if(x>=29&&x<49)return 3.12f*(49-x)/20;}
    return circuit::railHeight(d,len);
}
Vec3 deathRaceGate(int gate){return deathRaceTrackAt(deathRaceTrackLength()*((gate%DEATH_RACE_GATES+DEATH_RACE_GATES)%DEATH_RACE_GATES)/DEATH_RACE_GATES).pos;}
Vec3 deathRaceSeat(const DeathRaceCar& c,int role){
    const Vec3 seat=role==DR_DRIVER?Vec3(-.45f,1.10f,-.35f):Vec3(0,1.85f,1.45f);
    return deathRaceTransform(c).transformPoint(seat);
}
Mat4 deathRaceTransform(const DeathRaceCar& c){const float lift=c.rollover>0?1.65f*(1-std::cos(c.roll))+.4f*std::fabs(std::sin(c.roll)):0;return Mat4::translation(c.pos+Vec3(0,lift,0))*Mat4::rotationY(c.yaw)*Mat4::rotationX(c.pitch)*Mat4::rotationZ(c.roll);}
Vec3 deathRaceWheel(int index){return {index%2?1.10f:-1.10f,.64f,index<2?-1.65f:1.65f};}
Mat4 deathRaceSeatRotation(float carYaw,float pitch,float roll,float aimYaw){
    // Aim swivels around the vehicle's local up vector, just like the rear chair.
    return Mat4::rotationY(carYaw)*Mat4::rotationX(pitch)*Mat4::rotationZ(roll)*Mat4::rotationY(aimYaw-carYaw);
}
float deathRaceProgress(const DeathRaceCar& c){
    const float length=deathRaceTrackLength(),leg=length/DEATH_RACE_GATES;
    float delta=deathRaceProject(c.pos).distance-wrap(c.passed*leg,length);if(delta< -length*.5f)delta+=length;if(delta>length*.5f)delta-=length;
    return c.passed*leg+clampf(delta,0,leg);
}

void deathRaceDrive(DeathRaceCar& c,const DeathRaceInput& input,float dt,const DeathRaceConfig& config,const DeathRaceObstacle& blocked,bool arena){
    if(!std::isfinite(dt)||dt<=0||c.rollover>0)return;dt=std::min(dt,.1f);c.pendingImpact=0;
    float tireLoss=0,pull=0;for(int i=0;i<4;++i){float loss=1-clampf(c.tires[i]/config.tireHealth,0,1);tireLoss+=loss;pull+=(i%2?1.f:-1.f)*loss*(i<2?1.f:.55f);}
    const float engine=1-.12f*(1-clampf(c.zones[DR_REAR]/config.zoneHealth,0,1));
    auto& r=c.rush;
    float prior=arena?0:deathRaceProject(c.pos).distance;
    c.surface=arena?0:r.route<0?deathRaceSurface(c.pos):r.route==circuit::lake&&circuit::spread(r.route,prior)>.45f?1:0;
    c.landing=std::max(0.f,c.landing-dt*2.5f);
    const int steps=std::max(1,int(std::ceil(dt*120)));const float h=dt/steps;
    for(int step=0;step<steps;++step){
        const Vec3 previous=c.pos;const float previousSpeed=c.speed;
        const float steer=clampf(input.steer,-1,1),throttle=clampf(input.throttle,-1,1);
        c.boostCooldown=std::max(0.f,c.boostCooldown-h*(r.finalLap?2:1));c.nearMissCooldown=std::max(0.f,c.nearMissCooldown-h);
        c.drifting=input.brake&&std::fabs(steer)>.18f&&c.speed>config.driftMinimumSpeed&&c.grounded;
        c.braking=(input.brake&&!c.drifting)||throttle*c.speed<-.1f;
        const float pedalBlend=1-std::exp(-h*18);
        c.acceleratorPedal=lerpf(c.acceleratorPedal,c.braking?0.f:std::fabs(throttle),pedalBlend);
        c.brakePedal=lerpf(c.brakePedal,input.brake||c.braking?1.f:0.f,pedalBlend);
        const bool freeNitro=c.arcade.trackEvent==DR_FRENZY||r.revenge>0;
        const bool powering=throttle>.1f&&!input.brake&&c.arcade.jam<=0&&!r.trainStop;
        const bool towing=r.hook>0&&!input.brake&&throttle>=0;
        const bool fastLane=r.route>=0&&!input.brake&&throttle>.1f;
        const bool canBoost=input.nitro&&powering&&(freeNitro||(c.boostCooldown==0&&c.nitro>=(c.boosting?.01f:15.f)));
        const bool burst=powering&&c.arcade.burst>0;
        const float pursuit=throttle>.1f&&!input.brake?c.arcade.pursuit:0;
        if(c.boosting&&!canBoost)c.boostCooldown=config.nitroCooldown;
        c.boosting=canBoost;
        if(c.boosting&&!freeNitro){c.nitro=std::max(0.f,c.nitro-config.nitroDrain*h);if(c.nitro==0){c.boosting=false;c.boostCooldown=config.nitroCooldown;}}
        c.steer=lerpf(c.steer,steer,1-std::exp(-h*12));
        if(input.brake&&!c.drifting)c.speed*=std::max(0.f,1-config.braking*h/std::max(1.f,std::fabs(c.speed)));
        else if(throttle*c.speed<-.1f)c.speed+=throttle*config.braking*h;
        else c.speed+=throttle*config.acceleration*engine*((c.boosting?config.nitroAcceleration:1.f)+.25f*pursuit+(burst?.75f:0))*h;
        if(towing)c.speed+=21*h;
        c.speed*=std::exp(-h*((std::fabs(throttle)<.02f&&!towing&&c.swap<=0?1.2f:.11f)+(c.surface==2?.6f:0)));
        const float laneBoost=.12f; // shortcut is a small edge, not mandatory
        const float cap=std::min(48.f,config.topSpeed*(1-tireLoss*.065f)*
            ((c.boosting?config.nitroSpeed:1.f)+pursuit*config.pursuitSpeed+(burst?.30f:0)+(towing?.56f:fastLane?laneBoost:0)));
        if(c.speed>cap)c.speed=std::max(cap,std::min(previousSpeed,c.speed)-12*h);
        c.speed=clampf(c.speed,-config.reverseSpeed,48.f);
        const float turn=c.steer*clampf(std::fabs(c.speed)/5,0,1)*(c.drifting?1.25f:1.05f)*(c.speed<0?-1:1)*(c.grounded?1:config.airControl);
        const float slide=r.skid/1.45f;
        r.skid=std::copysign(std::max(0.f,std::fabs(r.skid)-h),r.skid);
        c.yaw=angle(c.yaw-turn*h-(pull*.045f+slide*.72f)*clampf(c.speed/15,0,1)*h);
        if(fastLane&&c.speed>15&&std::fabs(steer)<.8f){
            // Slight lane assist during the high-speed merge. Steering hard
            // disengages it, so a driver can still correct a slide.
            const auto goal=circuit::branch(r.route,prior+14);
            const float error=angle(yawOf(goal.pos-c.pos)-c.yaw);
            c.yaw=angle(c.yaw+clampf(error,-.3f,.3f)*h*1.55f);
        }
        const Vec3 wanted=forward(c.yaw)*c.speed;
        const float grip=1-std::exp(-h*(c.grounded?(c.drifting?config.driftGrip:config.grip)*(1-tireLoss*.12f)*(c.surface==1?.48f:1.f)*(1-.85f*std::fabs(slide)):1.5f));
        c.vel.x=lerpf(c.vel.x,wanted.x,grip);c.vel.z=lerpf(c.vel.z,wanted.z,grip);
        c.pos.x+=c.vel.x*h;c.pos.z+=c.vel.z*h;
        float side=0;auto road=arena?DeathRaceTrackPoint():deathRaceProject(c.pos,&side);float edge=arena?1e9f:road.halfWidth-1.55f;
        if(!arena){circuit::routeDrive(c,road,prior,side,edge,h);prior=road.distance;}
        const float advance=arena?c.speed*h:dot(flat(c.pos-previous),road.tangent);
        c.slip=length2(flat(c.vel))>1?angle(yawOf(c.vel)-c.yaw):0;
        const bool controlled=c.drifting&&r.skid==0&&advance>h*8&&std::fabs(c.slip)>.08f&&std::fabs(c.slip)<.85f&&std::fabs(side)<edge-.25f;
        c.driftTime=controlled?std::min(4.f,c.driftTime+h):std::max(0.f,c.driftTime-h*3);
        if(c.driverAlive&&!c.boosting&&advance>h*4){
            const float base=controlled?config.driftCharge*(1+std::min(1.f,c.driftTime*.25f)):config.driveCharge;
            c.nitro=std::min(config.nitroCapacity,c.nitro+h*(base+pursuit*config.pursuitCharge)*(r.finalLap?1.3f:1));
        }
        if(!arena&&!c.boosting&&c.nearMissCooldown==0&&advance>h*18&&std::fabs(side)>edge-.65f&&std::fabs(side)<edge-.18f&&std::fabs(c.slip)<.15f){c.nitro=std::min(config.nitroCapacity,c.nitro+config.nearMissReward);c.nearMissCooldown=5;}
        if(arena){const float rr=std::sqrt(c.pos.x*c.pos.x+c.pos.z*c.pos.z);if(rr>newmodes::DERBY_ARENA_R){const Vec3 n(c.pos.x/rr,0,c.pos.z/rr);c.pos.x=n.x*newmodes::DERBY_ARENA_R;c.pos.z=n.z*newmodes::DERBY_ARENA_R;const float out=dot(flat(c.vel),n);if(out>0){if(out>c.pendingImpact){c.pendingImpact=out;c.pendingPart=DR_FRONT;}c.vel-=n*out*1.12f;c.speed*=std::exp(-h*2.8f);}}}
        if(!arena&&std::fabs(side)>edge){const Vec3 right(-road.tangent.z,0,road.tangent.x);c.pos+=right*(clampf(side,-edge,edge)-side);
            Vec3 normal=right;
            if(r.route>=0){
                const Vec3 path=circuit::branch(r.route,road.distance+3).pos-circuit::branch(r.route,road.distance-3).pos;
                normal=normalize(Vec3(-path.z,0,path.x));
            }
            const float lateral=dot(flat(c.vel),normal);
            if(side*lateral>0){
                if(std::fabs(lateral)>c.pendingImpact){c.pendingImpact=std::fabs(lateral);c.pendingPart=side<0?DR_LEFT:DR_RIGHT;}
                c.vel-=normal*lateral*1.12f;c.speed*=std::exp(-h*(r.route>=0?.55f:2.8f));
            }
        }
        if(blocked){bool collision=false;const Vec3 f=forward(c.yaw);
            for(float end:{-1.55f,0.f,1.55f})collision|=blocked(c.pos+f*end+Vec3(0,.65f,0),1.18f);
            if(collision){if(std::fabs(c.speed)>c.pendingImpact){c.pendingImpact=std::fabs(c.speed);c.pendingPart=c.speed>=0?DR_FRONT:DR_REAR;}c.pos.x=previous.x;c.pos.z=previous.z;c.speed*=-.18f;c.vel.x*=-.18f;c.vel.z*=-.18f;}}
        if(!arena)road=deathRaceProject(c.pos);
        auto height=[&](float d){return arena?0.f:r.route<0?deathRaceRoadHeight(d):circuit::routeHeight(r.route,d);};
        const float ground=height(road.distance);
        const float ahead=height(road.distance+1.5f),behind=height(road.distance-1.5f);
        const float targetPitch=arena?0:std::atan2(ahead-behind,3)*dot(forward(c.yaw),road.tangent);
        if(c.grounded&&r.route!=circuit::pass&&c.vel.y>1.1f&&ground<previous.y+c.vel.y*h-.001f)c.grounded=false;
        if(c.grounded&&ground>=previous.y-.13f){c.pos.y=ground;c.vel.y=(ground-previous.y)/h;}
        else{c.grounded=false;c.vel.y-=config.gravity*h;c.pos.y+=c.vel.y*h;c.airTime+=h;c.airDistance+=length(flat(c.pos-previous));
            if(c.pos.y<=ground){const float impact=std::max(0.f,-c.vel.y);c.pos.y=ground;c.vel.y=0;c.grounded=true;
                if(c.airTime>.12f){c.landing=clampf(impact/14,0,1);++c.landingEvent;
                    if(c.airTime>.16f&&c.airDistance>6&&advance>0&&c.passed!=c.jumpRewardGate){c.jumpRewardGate=c.passed;if(!c.boosting)c.nitro=std::min(config.nitroCapacity,c.nitro+config.jumpReward*clampf(c.airTime,.6f,1.5f));}
                    if(impact>12&&config.landingDamage>0){const float severity=config.collisionThreshold+(impact-12)*config.landingDamage;if(severity>c.pendingImpact){c.pendingImpact=severity;c.pendingPart=DR_FRONT;}}
                }c.airTime=c.airDistance=0;
            }}
        c.acceleration=lerpf(c.acceleration,clampf((c.speed-previousSpeed)/h,-30,30),1-std::exp(-h*6));
        c.pitch=lerpf(c.pitch,-targetPitch+c.acceleration*.0018f,1-std::exp(-h*9));
        c.roll=lerpf(c.roll,-c.steer*std::min(.10f,std::fabs(c.speed)*.004f),1-std::exp(-h*8));
        c.wheels+=c.speed*h/.62f;
    }
}

void DeathRaceState::reset(int ep,const DeathRaceConfig& cfg,bool derbyMode,bool ffa,int ffaCars){
    *this=DeathRaceState();epoch=ep;config=cfg;derby=derbyMode;derbyFfa=derbyMode&&ffa;
    carCount=derbyFfa?std::max(p5::DERBY_FFA_MIN_CARS,std::min(p5::DERBY_FFA_MAX_CARS,ffaCars)):2;
    left=cfg.seconds;countdown=cfg.countdown;
    for(int t=0;t<carCount;++t){cars[t].health=cfg.health;cars[t].nitro=cfg.nitroCapacity*.6f;cars[t].tires.fill(cfg.tireHealth);cars[t].zones.fill(cfg.zoneHealth);recover(t,false);cars[t].protect=derby?newmodes::DERBY_WEAPONS_GRACE:DEATH_RACE_WEAPONS_GRACE;cars[t].launchers=derby?newmodes::DERBY_LAUNCHERS:DEATH_RACE_LAUNCHERS_PER_LAP;cars[t].driverDeadFor=0;}
    event=0;
}
int DeathRaceState::teamOf(int id)const{if(id>0)for(int t=0;t<carCount;++t)if(cars[t].driver==id||cars[t].gunner==id)return t;return -1;}
int DeathRaceState::roleOf(int id)const{int t=teamOf(id);return t<0?DR_NO_SEAT:cars[t].driver==id?DR_DRIVER:DR_GUNNER;}
bool DeathRaceState::solo(int t)const{return t>=0&&t<carCount&&cars[t].driver>0&&cars[t].gunner==0;}
void DeathRaceState::roster(const std::vector<DeathRaceActor>& list){
    if(derbyFfa){
        // Each driver owns a car; slots are sticky so a rejoining driver
        // keeps their car, newcomers/bots fill empty slots in id order.
        for(int t=0;t<carCount;++t){auto& c=cars[t];c.gunner=0;c.gunnerAlive=false;
            if(c.driver&&!actor(list,c.driver)){c.driver=0;++c.revision;++event;}}
        std::vector<int> waiting;
        for(const auto& a:list)if(a.connected&&teamOf(a.id)<0)waiting.push_back(a.id);
        std::sort(waiting.begin(),waiting.end());
        for(int id:waiting)for(int t=0;t<carCount;++t)if(!cars[t].driver){
            cars[t].driver=id;++cars[t].revision;++event;break;}
        for(int t=0;t<carCount;++t){const auto* d=actor(list,cars[t].driver);
            cars[t].driverAlive=d&&d->alive;}
        return;
    }
    for(int t=0;t<2;++t){auto& c=cars[t];const int oldDriver=c.driver,oldGunner=c.gunner;
        auto valid=[&](int id){const auto* p=actor(list,id);return p&&p->team==t;};
        if(!valid(c.driver))c.driver=0;if(!valid(c.gunner))c.gunner=0;
        if(!c.driver&&c.gunner){c.driver=c.gunner;c.gunner=0;}
        std::vector<int> waiting;for(const auto& p:list)if(p.connected&&p.team==t&&p.id!=c.driver&&p.id!=c.gunner)waiting.push_back(p.id);
        std::sort(waiting.begin(),waiting.end());for(int id:waiting){if(!c.driver)c.driver=id;else if(!c.gunner)c.gunner=id;}
        if(oldDriver!=c.driver||oldGunner!=c.gunner){++c.revision;++event;}
        if(oldDriver!=c.driver)c.arcade.launchArmed=c.arcade.throttleHeld=false;
        const auto* driver=actor(list,c.driver);const auto* gunner=actor(list,c.gunner);
        c.driverAlive=driver&&driver->alive;c.gunnerAlive=gunner&&gunner->alive;
    }
}
bool DeathRaceState::weaponsLive(int t)const{
    if(derby)return phase==DR_RACING&&t>=0&&t<carCount&&time>=newmodes::DERBY_WEAPONS_GRACE;   // no gates in the arena
    return phase==DR_RACING&&t>=0&&t<carCount&&time>=DEATH_RACE_WEAPONS_GRACE&&cars[t].passed>=DEATH_RACE_WEAPONS_GATE;
}
float DeathRaceState::weaponsLiveIn(int t)const{
    // Time left on the lock; the gate condition can extend it past zero,
    // so HUDs should pair this with weaponsLive() ("...AT GATE 2").
    if(t<0||t>=carCount||weaponsLive(t))return 0;
    const float grace=derby?newmodes::DERBY_WEAPONS_GRACE:DEATH_RACE_WEAPONS_GRACE;
    return phase==DR_RACING?std::max(0.f,grace-time):grace;
}
bool DeathRaceState::consumeLauncher(int id){
    const int t=teamOf(id);
    if(t<0||!weaponsLive(t)||cars[t].launchers<=0)return false;
    --cars[t].launchers;++event;return true;
}
int DeathRaceState::launcherAmmo(int t)const{return t>=0&&t<carCount?cars[t].launchers:0;}
bool DeathRaceState::swap(int id){
    int t=teamOf(id);if(t<0||phase==DR_FINISHED)return false;auto& c=cars[t];
    if(!c.gunner||!c.gunnerAlive||c.respawn>0||c.swap>0||c.rollover>0)return false;
    if(!c.driverAlive&&c.driverDeadFor<1)return false;
    std::swap(c.driver,c.gunner);std::swap(c.driverAlive,c.gunnerAlive);c.driverDeadFor=0;c.arcade.launchArmed=c.arcade.throttleHeld=false;
    ++c.revision;c.swap=config.swapSeconds;++event;return true;
}
bool DeathRaceState::damage(int t,float amount,int attacker,int part,int kind){
    if(t<0||t>=carCount||phase!=DR_RACING||!std::isfinite(amount)||amount<=0||part<0||part>DR_BODY||kind<DR_DMG_GENERIC||kind>DR_DMG_POTATO)return false;auto& c=cars[t];
    if(c.respawn>0||c.protect>0||c.health<=0)return false;
    const int owner=teamOf(attacker);if(owner==t)return false;
    // Fair start is enforced here too, so a shot that slips past the fire
    // gate still cannot hurt a car whose weapons are not live yet.
    if(owner>=0&&(!weaponsLive(owner)||!weaponsLive(t)))return false;
    // Hot Potato blast is 18% of hull. The rush caller still passes the old
    // 36% figure generically; recognise that exact amount until it tags
    // DR_DMG_POTATO (or passes 18% itself, which needs no scaling).
    if(kind==DR_DMG_POTATO)amount=std::min(amount,config.health*.18f);
    else if(kind==DR_DMG_GENERIC&&attacker==0&&std::fabs(amount-config.health*.36f)<.01f)amount=config.health*.18f;
    // Gap-scaled weapon damage: a trailing shooter hits harder, a leader
    // shooting back hits softer, once the cars are well separated.
    if(!derby&&owner>=0&&(kind==DR_DMG_BULLET||kind==DR_DMG_BLAST)){   // no progress gap in the arena
        const float gap=deathRaceProgress(c)-deathRaceProgress(cars[owner]);
        if(gap>80)amount*=1.15f;else if(gap<-80)amount*=.85f;
    }
    amount*=c.shield>0?1-config.shieldReduction:1.f;
    if(part>=DR_TIRE_FL&&part<=DR_TIRE_RR){const int wheel=part-DR_TIRE_FL;
        // tireDamageMultiplier is the total bullet-to-tire scale (0.5); the
        // bullet hull scale below must not shrink it a second time.
        float dealt=std::min(c.tires[wheel],amount*config.tireDamageMultiplier);
        if(kind==DR_DMG_BLAST)dealt=std::min(dealt,DEATH_RACE_BLAST_TIRE_CAP);
        c.tires[wheel]-=dealt;
        if(owner>=0&&!cars[owner].boosting)cars[owner].nitro=std::min(config.nitroCapacity,cars[owner].nitro+dealt/config.tireHealth*config.tireReward);
        // Blast hull damage is already capped on the body hit; tire hits
        // from the same blast add no extra hull spill.
        amount=kind==DR_DMG_BLAST?0:amount*.18f*(kind==DR_DMG_BULLET?DEATH_RACE_BULLET_HULL:1.f);
    }else if(part<4){if(kind==DR_DMG_BULLET)amount*=DEATH_RACE_BULLET_HULL;
        if(kind==DR_DMG_BLAST)amount=std::min(amount,DEATH_RACE_BLAST_HULL_CAP);
        const float weak=1-clampf(c.zones[part]/config.zoneHealth,0,1);c.zones[part]=std::max(0.f,c.zones[part]-amount);amount*=1+weak*(part==DR_FRONT?.25f:.12f);
        if(kind==DR_DMG_BLAST)amount=std::min(amount,DEATH_RACE_BLAST_HULL_CAP);
    }else if(kind==DR_DMG_BULLET)amount*=DEATH_RACE_BULLET_HULL;
    else if(kind==DR_DMG_BLAST)amount=std::min(amount,DEATH_RACE_BLAST_HULL_CAP);
    if(derby&&owner>=0&&owner!=t)c.ledger[owner]+=std::min(amount,c.health);
    c.health=std::max(0.f,c.health-amount);c.lastDamager=attacker;c.lastHitPart=part;++c.hitEvent;
    if(c.health==0){c.respawn=config.respawn;c.speed=0;c.vel={};c.boosting=c.drifting=false;c.rollover=c.roll=0;++c.destructions;++c.event;++event;
        c.rush.hook=c.rush.revenge=c.rush.skid=0;if(carCount==2)cars[1-t].rush.hook=0;c.rush.trainStop=false;
        // Derby wreck credit: whoever did the most damage this life, so a
        // last-tap steal cannot erase a whole fight (ties keep the finisher).
        int credit=owner;
        if(derby){float best=owner>=0?c.ledger[owner]:0;
            for(int u=0;u<carCount;++u)if(u!=t&&c.ledger[u]>best){best=c.ledger[u];credit=u;}
            if(best<=0)credit=owner;}
        if(credit>=0&&credit!=t)++cars[credit].score;   // credited destruction (derby FFA scoring)
        if(credit>=0&&!cars[credit].boosting)cars[credit].nitro=std::min(config.nitroCapacity,cars[credit].nitro+config.wreckReward);
    }return true;
}
void DeathRaceState::recover(int t,bool wreck){
    auto& c=cars[t];
    if(derby&&derbyFfa){c.pos=p5::derbyFfaSpawn(t,carCount);c.yaw=p5::derbyFfaYaw(t,carCount);}
    else if(derby){c.pos=newmodes::derbySpawn(t);c.yaw=newmodes::derbyYaw(t);}
    else{auto p=deathRaceTrackAt(c.passed*deathRaceTrackLength()/DEATH_RACE_GATES+2);
    c.pos=p.pos+Vec3(-p.tangent.z,0,p.tangent.x)*(t?2.6f:-2.6f);c.yaw=yawOf(p.tangent);}
    c.speed=c.steer=c.pitch=c.roll=0;c.vel={};c.grounded=true;c.recover=c.rollover=c.driverDeadFor=0;c.boosting=c.drifting=false;c.airTime=c.airDistance=c.landing=0;
    c.acceleratorPedal=c.brakePedal=0;c.braking=false;
    c.arcade.draft=c.arcade.burst=c.arcade.pursuit=c.driftTime=0;
    c.rush.route=-1;c.rush.hook=c.rush.skid=0;c.rush.trainStop=false;
    if(wreck)c.arcade.jam=c.arcade.warning=0;
    if(wreck){c.health=config.health;c.ledger.fill(0);c.protect=std::max(3.f,config.protection);c.rush.revenge=circuit::revengeTime;
        c.tires.fill(config.tireHealth);c.zones.fill(config.zoneHealth);c.nitro=std::min(c.nitro,config.nitroCapacity*.6f);c.shield=0;if(derby)c.launchers=newmodes::DERBY_LAUNCHERS;}   // launcher cap refills on wreck respawn
    c.respawn=0;++c.event;++event;
}
void DeathRaceState::tick(float dt,const std::vector<DeathRaceActor>& list,const std::array<DeathRaceInput,MAX_CARS>& controls,const DeathRaceObstacle& blocked){
    if(!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.1f);roster(list);
    for(int t=0;t<carCount;++t){auto& c=cars[t];if(phase!=DR_RACING||!c.driverAlive||c.respawn>0||c.rollover>0){c.acceleratorPedal=c.brakePedal=0;c.braking=false;}}
    if(phase==DR_FINISHED)return;
    int drivers=0;for(int t=0;t<carCount;++t)if(cars[t].driver)++drivers;
    const bool both=derbyFfa?drivers>=2:(cars[0].driver&&cars[1].driver);
    if(phase==DR_WAITING){if(both){phase=DR_COUNTDOWN;countdown=config.countdown;++event;}return;}
    if(phase==DR_COUNTDOWN){
        if(!both){phase=DR_WAITING;for(auto& c:cars)c.arcade={};return;}
        countdown=std::max(0.f,countdown-dt);
        for(int t=0;t<carCount;++t){
            auto& a=cars[t].arcade;
            const bool gas=controls[t].throttle>.5f&&!controls[t].brake&&cars[t].driverAlive;
            if(!gas)a.launchArmed=false;
            else if(!a.throttleHeld)a.launchArmed=countdown<=raceArcade::launchWindow;
            a.throttleHeld=gas;
            if(countdown==0&&a.launchArmed){
                a.burst=1.45f;a.cue=DR_LAUNCH;++a.serial;a.launchArmed=false;
            }
        }
        if(countdown==0){phase=DR_RACING;++event;}
        return;
    }
    time+=dt;left=std::max(0.f,config.seconds-time);
    if(!derby){rushTick(dt);std::array<DeathRaceInput,2> two{controls[0],controls[1]};arcadeTick(dt,two);}   // no potato/arcade windows in the arena
    for(int t=0;t<carCount;++t)for(float& timer:cars[t].pickupTimers)timer=std::max(0.f,timer-dt);
    auto crash=[&](int team,float severity,int part,int owner){auto& c=cars[team];
        if(c.collisionCooldown>0||severity<=config.collisionThreshold||c.respawn>0)return;
        c.collisionCooldown=.8f;c.impact=clampf(severity/35,0,1);++c.impactEvent;
        const float amount=std::min(config.health*.4f,std::pow(severity-config.collisionThreshold,1.4f)*config.collisionDamage);
        damage(team,amount,owner,part);
        if(severity>=config.rollThreshold&&c.respawn==0&&c.rollover<=0){c.rollover=config.rollRecovery;c.rollDirection=part==DR_LEFT?-1.f:1.f;c.speed=0;c.vel={};c.boosting=c.drifting=false;++event;}
        const int other=teamOf(owner);if(other>=0&&other!=team&&!cars[other].boosting)cars[other].nitro=std::min(config.nitroCapacity,cars[other].nitro+config.ramReward);
    };
    for(int t=0;t<carCount;++t){auto& c=cars[t];missing[t]=c.driver?0:missing[t]+dt;
        c.protect=std::max(0.f,c.protect-dt);c.swap=std::max(0.f,c.swap-dt);c.shield=std::max(0.f,c.shield-dt);
        c.driverDeadFor=c.driverAlive?0:c.driverDeadFor+dt;
        c.collisionCooldown=std::max(0.f,c.collisionCooldown-dt);c.impact=std::max(0.f,c.impact-dt*2.5f);
        if(c.respawn>0){c.respawn=std::max(0.f,c.respawn-dt);if(c.respawn==0)recover(t,true);continue;}
        if(c.rollover>0){c.rollover=std::max(0.f,c.rollover-dt*(controls[t].recover?2.f:1.f));
            // A heavy crash rocks onto the suspension, never onto the roof.
            const float u=1-c.rollover/config.rollRecovery;c.roll=c.rollover>0?c.rollDirection*.48f*std::sin(PI*u)*std::sin(2*PI*u):0;
            c.speed=0;c.vel={};c.boosting=c.drifting=false;
            if(controls[t].recover){c.recover+=dt;if(c.recover>=circuit::resetHold&&(derby?(recover(t,false),true):circuit::fairReset(*this,t)))continue;}else c.recover=0;
            continue;}
        if(!c.driverAlive){c.boosting=c.drifting=false;
            // Coast on zero input: off-throttle drag, road clamp and gravity
            // still apply, so the car rolls to a stop instead of freezing.
            // No gate credit while driverless; the following gate forgives it.
            deathRaceDrive(c,DeathRaceInput(),dt,config,blocked,derby);continue;}
        if(controls[t].recover&&(std::fabs(c.speed)<8||c.rollover>0)){c.recover+=dt;if(c.recover>=circuit::resetHold){if(derby)recover(t,false);else circuit::fairReset(*this,t);continue;}}else c.recover=0;
        const Vec3 old=c.pos;deathRaceDrive(c,controls[t],dt,config,blocked,derby);
        if(!derby)circuit::hazards(*this,t,old);
        crash(t,c.pendingImpact,c.pendingPart,0);
        for(int i=0;i<DEATH_RACE_PICKUPS;++i)collect(t,i);
        // Gate forgiveness: a wider credit radius, credit from the main
        // road or the branch checkpoint, and crossing the following gate
        // auto-credits a missed one instead of freezing progress.
        int credit=0,creditedGate=-1;float crossedAt=time;
        if(!derby&&c.respawn<=0&&c.rollover<=0)for(int step=1;step<=2;++step){   // no gates/laps in the arena
            const int gateIndex=(c.passed+step)%DEATH_RACE_GATES;
            const auto gate=deathRaceTrackAt(gateIndex*deathRaceTrackLength()/DEATH_RACE_GATES);
            const float before=dot(flat(old-gate.pos),gate.tangent),after=dot(flat(c.pos-gate.pos),gate.tangent);
            if(before>0||after<=0||dot(flat(c.vel),gate.tangent)<=0)continue;
            bool nearGate=length(flat(c.pos-gate.pos))<gate.halfWidth+9;
            if(!nearGate&&c.rush.route>=0){const auto branch=circuit::branch(c.rush.route,gate.distance);
                nearGate=length(flat(c.pos-branch.pos))<branch.halfWidth+9;}
            if(nearGate){credit=step;creditedGate=gateIndex;
                crossedAt=time-dt+dt*(-before/std::max(.001f,after-before));break;}
        }
        if(credit){
            const int lapBefore=c.passed/DEATH_RACE_GATES;
            c.passed=std::min(config.laps*DEATH_RACE_GATES,c.passed+credit);
            c.checkpointAt=crossedAt;++c.event;++event;
            if(c.passed/DEATH_RACE_GATES>lapBefore)c.launchers=DEATH_RACE_LAUNCHERS_PER_LAP;
            if(c.passed>=config.laps*DEATH_RACE_GATES)c.finishAt=c.checkpointAt;
            rushGate(t);
        }
        if(!derby&&(credit||!c.grounded))arcadeCross(t,old,credit?creditedGate:-1);
    }
    // Capsule-to-capsule contacts permit genuine side-by-side overtaking.
    auto& a=cars[0];auto& b=cars[1];bool contact=false;
    // Capsule contacts for every pair (2 cars in Death Race, up to 8 in derby FFA).
    for(int i=0;i<carCount;++i)for(int j=i+1;j<carCount;++j){
        auto& ca=cars[i];auto& cb=cars[j];
        if(ca.respawn>0||cb.respawn>0||std::fabs(ca.pos.y-cb.pos.y)>=2)continue;
        for(float az:{-1.4f,0.f,1.4f})for(float bz:{-1.4f,0.f,1.4f}){
            Vec3 delta=flat((ca.pos+forward(ca.yaw)*az)-(cb.pos+forward(cb.yaw)*bz));float d=length(delta);
            if(d<2.55f){contact=true;Vec3 normal=d>.01f?delta/d:Vec3(1,0,0);float push=(2.55f-d)*.5f;ca.pos+=normal*push;cb.pos-=normal*push;
                const float closing=dot(ca.vel-cb.vel,normal);if(closing<0){ca.vel-=normal*closing*.6f;cb.vel+=normal*closing*.6f;ca.speed*=.96f;cb.speed*=.96f;
                    auto part=[](const DeathRaceCar& car,const Vec3& away){const float along=dot(away,forward(car.yaw));return std::fabs(along)>.65f?(along<0?DR_FRONT:DR_REAR):dot(away,Vec3(std::cos(car.yaw),0,-std::sin(car.yaw)))>0?DR_LEFT:DR_RIGHT;};
                    const int partI=part(ca,normal),partJ=part(cb,-normal);
                    float sevI=-closing,sevJ=-closing;
                    if(derby){
                        // Ram asymmetry: the car driving its nose into the
                        // other takes a crumple fraction; the victim takes
                        // the full hit. Symmetric damage made ramming a
                        // suicide trade and the target unreachable.
                        const float aToward=dot(ca.vel,-normal),bToward=dot(cb.vel,normal);
                        const float thr=config.collisionThreshold;
                        auto crumple=[&](float sev){return thr+(sev-thr)*.35f;};
                        if(partI==DR_FRONT&&aToward>bToward+2)sevI=crumple(sevI);
                        else if(partJ==DR_FRONT&&bToward>aToward+2)sevJ=crumple(sevJ);
                    }
                    crash(i,sevI,partI,cb.driver);crash(j,sevJ,partJ,ca.driver);}}
        }
    }
    if(!derby&&a.finishAt<0&&b.finishAt<0)rushContact(dt,contact);
    if(derby&&derbyFfa){
        // First driver to the credited-destruction target; timeout: most, tie = draw.
        std::vector<int> scores;for(int t=0;t<carCount;++t)scores.push_back(cars[t].score);
        const int w=p5::derbyFfaWinner(scores,newmodes::DERBY_TARGET);
        int present=0;for(int t=0;t<carCount;++t)if(cars[t].driver)++present;
        if(w>=0&&scores[w]>=newmodes::DERBY_TARGET){winner=w;phase=DR_FINISHED;++event;}
        else if(left<=0||present<2){winner=w;phase=DR_FINISHED;++event;}
        return;
    }
    if(derby){
        // First to the destruction target; timeout goes to most destructions.
        const int score0=b.destructions,score1=a.destructions;
        if(score0>=newmodes::DERBY_TARGET||score1>=newmodes::DERBY_TARGET){winner=score0>=newmodes::DERBY_TARGET?0:1;phase=DR_FINISHED;++event;}
        else if(missing[0]>=15||missing[1]>=15){winner=missing[0]>=15?1:0;if(missing[0]>=15&&missing[1]>=15)winner=-1;phase=DR_FINISHED;++event;}
        else if(left<=0){winner=score0==score1?-1:score0>score1?0:1;phase=DR_FINISHED;++event;}
        return;
    }
    if(a.finishAt>=0||b.finishAt>=0){winner=a.finishAt<0?1:b.finishAt<0?0:a.finishAt<b.finishAt?0:b.finishAt<a.finishAt?1:epoch%2;phase=DR_FINISHED;++event;}
    else if(missing[0]>=15||missing[1]>=15){winner=missing[0]>=15?1:0;if(missing[0]>=15&&missing[1]>=15)winner=-1;phase=DR_FINISHED;++event;}
    else if(left<=0){float pa=deathRaceProgress(a),pb=deathRaceProgress(b);winner=std::fabs(pa-pb)>.05f?(pa>pb?0:1):a.checkpointAt!=b.checkpointAt?(a.checkpointAt<b.checkpointAt?0:1):epoch%2;phase=DR_FINISHED;++event;}
}

std::string deathRaceEncode(const DeathRaceState& s){
    std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<"DRS "<<s.epoch<<' '<<s.sequence<<' '<<s.phase<<' '<<s.winner<<' '<<s.event<<' '<<s.time<<' '<<s.left<<' '<<s.countdown<<' '<<s.config.laps<<' '<<s.config.health<<' '<<s.config.seconds<<' '<<s.config.respawn<<' '<<s.config.topSpeed<<' '<<s.config.reverseSpeed<<' '<<s.config.acceleration<<' '<<s.config.braking<<' '<<s.config.grip<<' '<<s.config.gravity<<' '<<s.config.protection<<' '<<s.config.inputLease<<' '<<s.config.swapSeconds<<' '<<s.config.recoveryHold;
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.vel.x<<' '<<c.vel.y<<' '<<c.vel.z<<' '<<c.yaw<<' '<<c.pitch<<' '<<c.roll<<' '<<c.speed<<' '<<c.steer<<' '<<c.wheels<<' '<<c.health<<' '<<c.respawn<<' '<<c.protect<<' '<<c.swap<<' '<<c.driver<<' '<<c.gunner<<' '<<c.revision<<' '<<c.passed<<' '<<c.destructions<<' '<<c.event<<' '<<int(c.driverAlive)<<' '<<int(c.gunnerAlive)<<' '<<int(c.grounded)<<' '<<c.lastDamager;}
    o<<std::setprecision(2);
    for(const auto& setting:deathRaceTuning())o<<' '<<s.config.*setting.value;
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.nitro<<' '<<c.boostCooldown<<' '<<c.driftTime<<' '<<c.slip<<' '<<c.acceleration<<' '<<int(c.boosting)<<' '<<int(c.drifting)<<' '<<int(c.braking);}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];{for(float health:c.tires)o<<' '<<health;for(float health:c.zones)o<<' '<<health;}
        o<<' '<<c.shield<<' '<<c.collisionCooldown<<' '<<c.impact<<' '<<c.rollover<<' '<<c.rollDirection<<' '<<c.hitEvent<<' '<<c.lastHitPart<<' '<<c.impactEvent;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];for(float timer:c.pickupTimers)o<<' '<<timer;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.pickupEvent<<' '<<c.lastPickup<<' '<<c.landingEvent<<' '<<c.landing<<' '<<c.surface;}
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];o<<' '<<c.acceleratorPedal<<' '<<c.brakePedal;}
    // Keep each snapshot in one datagram. Host-only input edges and lap
    // rewards stay local. Clients derive the current event from race time.
    for(int ci=0;ci<2;++ci){const auto& c=s.cars[ci];{
        const auto& a=c.arcade;
        for(float v:{a.pursuit,a.draft,a.burst,a.pulseCooldown,a.guardCooldown,a.warning,a.jam})
            o<<' '<<std::lround(v*1000);
        o<<' '<<a.cue<<' '<<a.serial<<' '<<a.launchArmed;
    }}
    circuit::encode(s,o);
    // Phase 5 DB2: derby flag, car count, FFA flag, credited scores, and
    // compact state for cars past the legacy two (pos/vel/yaw/health/...).
    o<<" DB 2 "<<(s.derby?1:0)<<' '<<s.carCount<<' '<<(s.derbyFfa?1:0);
    for(int ci=0;ci<s.carCount;++ci)o<<' '<<s.cars[ci].score;
    for(int ci=2;ci<s.carCount;++ci){const auto& c=s.cars[ci];
        o<<' '<<c.pos.x<<' '<<c.pos.y<<' '<<c.pos.z<<' '<<c.vel.x<<' '<<c.vel.y<<' '<<c.vel.z
         <<' '<<c.yaw<<' '<<c.speed<<' '<<c.steer<<' '<<c.wheels<<' '<<c.health<<' '<<c.respawn
         <<' '<<c.protect<<' '<<c.driver<<' '<<c.revision<<' '<<c.destructions<<' '<<c.event
         <<' '<<int(c.driverAlive)<<' '<<c.lastDamager<<' '<<c.nitro<<' '<<c.launchers
         <<' '<<c.hitEvent<<' '<<c.lastHitPart<<' '<<c.rollover<<' '<<c.rollDirection;}
    return o.str();
}
bool deathRaceDecode(const std::string& wire,DeathRaceState& out){
    if(wire.size()>2600)return false;DeathRaceState s;   // Phase 5: N-car derby snapshots are larger
    std::istringstream in(wire);std::string tag,extra;
    if(!(in>>tag>>s.epoch>>s.sequence>>s.phase>>s.winner>>s.event>>s.time>>s.left>>s.countdown>>s.config.laps>>s.config.health>>s.config.seconds>>s.config.respawn>>s.config.topSpeed>>s.config.reverseSpeed>>s.config.acceleration>>s.config.braking>>s.config.grip>>s.config.gravity>>s.config.protection>>s.config.inputLease>>s.config.swapSeconds>>s.config.recoveryHold)||tag!="DRS")return false;
    auto finite=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
    if(s.epoch<1||s.sequence<0||s.phase<DR_WAITING||s.phase>DR_FINISHED||s.winner< -1||s.winner>7||s.event<0||!finite(s.time,0,1201)||!finite(s.left,0,1200)||!finite(s.countdown,0,15)||s.config.laps<1||s.config.laps>5||!finite(s.config.health,100,20000)||!finite(s.config.seconds,60,1200)||!finite(s.config.respawn,2,20)||!finite(s.config.topSpeed,12,40)||(s.phase!=DR_FINISHED&&s.winner!=-1))return false;
    if(!finite(s.config.reverseSpeed,3,12)||!finite(s.config.acceleration,4,25)||!finite(s.config.braking,10,40)||!finite(s.config.grip,3,18)||!finite(s.config.gravity,10,30)||!finite(s.config.protection,.5f,4)||!finite(s.config.inputLease,.1f,.6f)||!finite(s.config.swapSeconds,.2f,1)||!finite(s.config.recoveryHold,1,5))return false;
    std::vector<int> seats;
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];int driverAlive,gunnerAlive,grounded;
        if(!(in>>c.pos.x>>c.pos.y>>c.pos.z>>c.vel.x>>c.vel.y>>c.vel.z>>c.yaw>>c.pitch>>c.roll>>c.speed>>c.steer>>c.wheels>>c.health>>c.respawn>>c.protect>>c.swap>>c.driver>>c.gunner>>c.revision>>c.passed>>c.destructions>>c.event>>driverAlive>>gunnerAlive>>grounded>>c.lastDamager))return false;
        if(!finite(c.pos.x,-170,170)||!finite(c.pos.y,-5,50)||!finite(c.pos.z,-600,600)||!finite(c.vel.x,-60,60)||!finite(c.vel.y,-60,60)||!finite(c.vel.z,-60,60)||!finite(c.yaw,-PI-.01f,PI+.01f)||!finite(c.pitch,-.65f,.65f)||!finite(c.roll,-.5f,.5f)||!finite(c.speed,-20,48.01f)||!finite(c.steer,-1,1)||!finite(c.wheels,-100000,100000)||!finite(c.health,0,s.config.health)||!finite(c.respawn,0,20)||!finite(c.protect,0,10)||!finite(c.swap,0,1)||c.driver<0||c.driver>1000000||c.gunner<0||c.gunner>1000000||c.revision<1||c.passed<0||c.passed>s.config.laps*DEATH_RACE_GATES||c.event<0||c.destructions<0||driverAlive<0||driverAlive>1||gunnerAlive<0||gunnerAlive>1||grounded<0||grounded>1||c.lastDamager<0||c.lastDamager>1000000)return false;
        for(int id:{c.driver,c.gunner})if(id){if(std::find(seats.begin(),seats.end(),id)!=seats.end())return false;seats.push_back(id);}
        if((driverAlive&&!c.driver)||(gunnerAlive&&!c.gunner)||(c.gunner&&!c.driver))return false;
        c.driverAlive=driverAlive;c.gunnerAlive=gunnerAlive;c.grounded=grounded;
    }
    for(const auto& setting:deathRaceTuning()){float value;if(!(in>>value)||!finite(value,setting.minimum,setting.maximum))return false;s.config.*setting.value=value;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];int boost,drift,brake;
        if(!(in>>c.nitro>>c.boostCooldown>>c.driftTime>>c.slip>>c.acceleration>>boost>>drift>>brake)||!finite(c.nitro,0,s.config.nitroCapacity)||!finite(c.boostCooldown,0,5)||!finite(c.driftTime,0,4)||!finite(c.slip,-3.15f,3.15f)||!finite(c.acceleration,-30,30)||boost<0||boost>1||drift<0||drift>1||brake<0||brake>1)return false;
        c.boosting=boost;c.drifting=drift;c.braking=brake;
    }
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];for(float& health:c.tires)if(!(in>>health)||!finite(health,0,s.config.tireHealth))return false;
        for(float& health:c.zones)if(!(in>>health)||!finite(health,0,s.config.zoneHealth))return false;
        if(!(in>>c.shield>>c.collisionCooldown>>c.impact>>c.rollover>>c.rollDirection>>c.hitEvent>>c.lastHitPart>>c.impactEvent)||!finite(c.shield,0,8)||!finite(c.collisionCooldown,0,1)||!finite(c.impact,0,1)||!finite(c.rollover,0,5)||!finite(c.rollDirection,-1,1)||c.hitEvent<0||c.lastHitPart< -1||c.lastHitPart>DR_BODY||c.impactEvent<0)return false;
    }
    for(int ci=0;ci<2;++ci)for(float& timer:s.cars[ci].pickupTimers)if(!(in>>timer)||!finite(timer,0,s.config.pickupSeconds))return false;
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];if(!(in>>c.pickupEvent>>c.lastPickup>>c.landingEvent>>c.landing>>c.surface)||c.pickupEvent<0||c.lastPickup< -1||c.lastPickup>DR_SHIELD||c.landingEvent<0||!finite(c.landing,0,1)||c.surface<0||c.surface>2)return false;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];if(!(in>>c.acceleratorPedal>>c.brakePedal)||!finite(c.acceleratorPedal,0,1)||!finite(c.brakePedal,0,1))return false;}
    for(int ci=0;ci<2;++ci){auto& c=s.cars[ci];
        auto& a=c.arcade;
        auto readTimer=[&](float& value,float maximum){
            int n;if(!(in>>n)||n<0||n>std::lround(maximum*1000))return false;
            value=n*.001f;return true;
        };
        int armed;
        if(!readTimer(a.pursuit,1)||!readTimer(a.draft,1)||!readTimer(a.burst,raceArcade::maxBurst)||
           !readTimer(a.pulseCooldown,raceArcade::pulseRecharge)||!readTimer(a.guardCooldown,raceArcade::guardRecharge)||
           !readTimer(a.warning,raceArcade::warningTime)||!readTimer(a.jam,raceArcade::jamTime)||
           !(in>>a.cue>>a.serial>>armed)||a.cue<DR_QUIET||a.cue>DR_GUARDED||
           a.serial<0||armed<0||armed>1)return false;
        a.launchArmed=armed!=0;
    }
    if(!circuit::decode(s,in))return false;
    std::string dbTag;int dbVersion=0,dbFlag=-1;
    if(!(in>>dbTag>>dbVersion>>dbFlag)||dbTag!="DB"||dbVersion!=2||dbFlag<0||dbFlag>1)return false;
    s.derby=dbFlag!=0;
    int ffaFlag=0;
    if(!(in>>s.carCount>>ffaFlag)||s.carCount<2||s.carCount>DeathRaceState::MAX_CARS||ffaFlag<0||ffaFlag>1)return false;
    s.derbyFfa=ffaFlag!=0;
    if(s.derbyFfa&&(!s.derby||s.carCount<p5::DERBY_FFA_MIN_CARS))return false;
    if(!s.derbyFfa&&s.carCount!=2)return false;
    if(s.winner>=s.carCount)return false;
    for(int ci=0;ci<s.carCount;++ci){if(!(in>>s.cars[ci].score)||s.cars[ci].score<0||s.cars[ci].score>1000)return false;}
    for(int ci=2;ci<s.carCount;++ci){auto& c=s.cars[ci];int driverAlive=0;
        if(!(in>>c.pos.x>>c.pos.y>>c.pos.z>>c.vel.x>>c.vel.y>>c.vel.z>>c.yaw>>c.speed>>c.steer>>c.wheels
             >>c.health>>c.respawn>>c.protect>>c.driver>>c.revision>>c.destructions>>c.event
             >>driverAlive>>c.lastDamager>>c.nitro>>c.launchers>>c.hitEvent>>c.lastHitPart
             >>c.rollover>>c.rollDirection))return false;
        if(!finite(c.pos.x,-170,170)||!finite(c.pos.y,-5,50)||!finite(c.pos.z,-170,170)
           ||!finite(c.vel.x,-60,60)||!finite(c.vel.y,-60,60)||!finite(c.vel.z,-60,60)
           ||!finite(c.yaw,-PI-.01f,PI+.01f)||!finite(c.speed,-20,48.01f)||!finite(c.steer,-1,1)
           ||!finite(c.wheels,-100000,100000)||!finite(c.health,0,s.config.health)
           ||!finite(c.respawn,0,20)||!finite(c.protect,0,10)||c.driver<0||c.driver>1000000
           ||c.revision<1||c.destructions<0||c.event<0||driverAlive<0||driverAlive>1
           ||(driverAlive&&!c.driver)||c.lastDamager<0||c.lastDamager>1000000
           ||!finite(c.nitro,0,s.config.nitroCapacity)||c.launchers<0||c.launchers>16
           ||c.hitEvent<0||c.lastHitPart< -1||c.lastHitPart>DR_BODY
           ||!finite(c.rollover,0,5)||!finite(c.rollDirection,-1,1))return false;
        if(c.driver){if(std::find(seats.begin(),seats.end(),c.driver)!=seats.end())return false;seats.push_back(c.driver);}
        c.driverAlive=driverAlive!=0;c.grounded=true;
        c.tires.fill(s.config.tireHealth);c.zones.fill(s.config.zoneHealth);
    }
    if(in>>extra)return false;out=s;return true;
}
