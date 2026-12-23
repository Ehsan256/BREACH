#include "death_race.h"
#include "death_race_arcade.h"
#include "death_race_hazards.h"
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
float widthAt(float distance,float len){const auto& d=circuit::def();const float u=distance/len;return u>d.narrow.from&&u<d.narrow.to?4.8f:u>d.wide.from&&u<d.wide.to?9.f:7.f;}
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
        {"collisionThreshold",&DeathRaceConfig::collisionThreshold,5,15},
        {"pickupSeconds",&DeathRaceConfig::pickupSeconds,12,60},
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
    static std::vector<DeathRaceTrackPoint> tracks[circuit::circuitCount];
    auto& out=tracks[circuit::active()];
    if(out.empty()){
        const auto& control=circuit::def().control;
        for(size_t i=0;i<control.size();++i){const auto a=control[(i+control.size()-1)%control.size()],b=control[i],c=control[(i+1)%control.size()],d=control[(i+2)%control.size()];
            for(int j=0;j<24;++j){float t=j/24.f,t2=t*t,t3=t2*t;
                Vec3 p=(b*2+(c-a)*t+(a*2-b*5+c*4-d)*t2+(b*3-a-c*3+d)*t3)*.5f;
                DeathRaceTrackPoint s;s.pos=p;if(!out.empty())s.distance=out.back().distance+length(p-out.back().pos);out.push_back(s);
            }
        }
        auto last=out.front();last.distance=out.back().distance+length(last.pos-out.back().pos);out.push_back(last);
        const float total=out.back().distance;
        for(size_t i=0;i<out.size();++i){out[i].tangent=normalize(out[(i+1)%(out.size()-1)].pos-out[i].pos);out[i].halfWidth=widthAt(out[i].distance,total);}
        out.back().tangent=out.front().tangent;
    }
    return out;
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
    for(float u:circuit::def().ramps){float x=d-len*u;if(x>=0&&x<24)return x*.13f;if(x>=24&&x<29)return 3.12f;if(x>=29&&x<49)return 3.12f*(49-x)/20;}
    return circuit::railHeight(d,len);
}
Vec3 deathRaceGate(int gate){return deathRaceTrackAt(deathRaceTrackLength()*((gate%DEATH_RACE_GATES+DEATH_RACE_GATES)%DEATH_RACE_GATES)/DEATH_RACE_GATES).pos;}
Vec3 deathRaceSeat(const DeathRaceCar& c,int role){
    const Vec3 seat=role==DR_DRIVER?Vec3(-.45f,1.10f,-.35f):Vec3(0,1.85f,1.45f);
    return deathRaceTransform(c).transformPoint(seat);
}
Mat4 deathRaceTransform(const DeathRaceCar& c){return Mat4::translation(c.pos)*Mat4::rotationY(c.yaw)*Mat4::rotationX(c.pitch)*Mat4::rotationZ(c.roll);}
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

void deathRaceDrive(DeathRaceCar& c,const DeathRaceInput& input,float dt,const DeathRaceConfig& config,const DeathRaceObstacle& blocked){
    if(!std::isfinite(dt)||dt<=0)return;dt=std::min(dt,.1f);c.pendingImpact=0;
    float tireLoss=0,pull=0;for(int i=0;i<4;++i){float loss=1-clampf(c.tires[i]/config.tireHealth,0,1);tireLoss+=loss;pull+=(i%2?1.f:-1.f)*loss*(i<2?1.f:.55f);}
    const float engine=1-.12f*(1-clampf(c.zones[DR_REAR]/config.zoneHealth,0,1));
    auto& r=c.rush;
    float prior=deathRaceProject(c.pos).distance;
    c.surface=r.route<0?deathRaceSurface(c.pos):r.route==circuit::lake&&circuit::spread(r.route,prior)>.45f?1:0;
    c.landing=std::max(0.f,c.landing-dt*2.5f);
    const int steps=std::max(1,int(std::ceil(dt*120)));const float h=dt/steps;
    for(int step=0;step<steps;++step){
        const Vec3 previous=c.pos;const float previousSpeed=c.speed,previousYaw=c.yaw;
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
        float side=0;auto road=deathRaceProject(c.pos,&side);float edge=road.halfWidth-1.55f;
        const int routeBefore=r.route;
        circuit::routeDrive(c,road,prior,side,edge,h);prior=road.distance;
        const float advance=dot(flat(c.pos-previous),road.tangent);
        c.slip=length2(flat(c.vel))>1?angle(yawOf(c.vel)-c.yaw):0;
        const bool controlled=c.drifting&&r.skid==0&&advance>h*8&&std::fabs(c.slip)>.08f&&std::fabs(c.slip)<.85f&&std::fabs(side)<edge-.25f;
        c.driftTime=controlled?std::min(4.f,c.driftTime+h):std::max(0.f,c.driftTime-h*3);
        if(c.driverAlive&&!c.boosting&&advance>h*4){
            const float base=controlled?config.driftCharge*(1+std::min(1.f,c.driftTime*.25f)):config.driveCharge;
            c.nitro=std::min(config.nitroCapacity,c.nitro+h*(base+pursuit*config.pursuitCharge)*(r.finalLap?1.3f:1));
        }
        if(!c.boosting&&c.nearMissCooldown==0&&advance>h*18&&std::fabs(side)>edge-.65f&&std::fabs(side)<edge-.18f&&std::fabs(c.slip)<.15f){c.nitro=std::min(config.nitroCapacity,c.nitro+config.nearMissReward);c.nearMissCooldown=5;}
        if(std::fabs(side)>edge){const Vec3 right(-road.tangent.z,0,road.tangent.x);c.pos+=right*(clampf(side,-edge,edge)-side);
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
        if(blocked){
            auto overlaps=[&](Vec3 at,float yaw){const Vec3 f=forward(yaw);
                for(float end:{-1.55f,0.f,1.55f})if(blocked(at+f*end+Vec3(0,.65f,0),1.18f))return true;
                return false;};
            if(overlaps(c.pos,c.yaw)){
                const Vec3 move=flat(c.pos-previous);const float stride=length(move);
                c.pos.x=previous.x;c.pos.z=previous.z;
                const bool stuck=overlaps(previous,previousYaw);
                // Glance off: take the smallest bend of this step's travel
                // that is clear, so a car slides past instead of sticking.
                float bend=0;
                if(!stuck&&stride>.0001f)for(float a:{.35f,-.35f,.7f,-.7f,1.05f,-1.05f,1.4f,-1.4f}){
                    const Vec3 to=forward(yawOf(move)+a)*(stride*std::cos(a));
                    const float yaw=angle(previousYaw+a*std::min(1.f,h*10));
                    if(overlaps(previous+to,yaw))continue;
                    c.pos.x+=to.x;c.pos.z+=to.z;c.yaw=yaw;c.vel.x=to.x/h;c.vel.z=to.z/h;bend=a;break;
                }
                const float severity=std::fabs(c.speed)*(bend!=0?std::max(.25f,std::fabs(std::sin(bend))):1.f);
                if(severity>c.pendingImpact){c.pendingImpact=severity;c.pendingPart=c.speed>=0?DR_FRONT:DR_REAR;}
                if(bend!=0)c.speed*=1-(1-std::cos(bend))*std::min(1.f,h*8);
                else{
                    // Dead ahead: one short recoil. Heading only reverts if
                    // the new one would put the car inside the obstacle.
                    if(overlaps(previous,c.yaw))c.yaw=previousYaw;
                    c.speed=clampf(c.speed*-.2f,-4,4);
                    const Vec3 recoil=forward(c.yaw)*c.speed;c.vel.x=recoil.x;c.vel.z=recoil.z;
                }
                if(stuck){
                    // Already inside something: ease out toward the middle of
                    // the lane, never further into the wall.
                    const float at=deathRaceProject(c.pos).distance;
                    const Vec3 centre=r.route<0?deathRaceTrackAt(at).pos:circuit::branch(r.route,at).pos;
                    const Vec3 to=flat(centre-c.pos);const float gap=length(to);
                    if(gap>.01f)c.pos+=to*(std::min(gap,5*h)/gap);
                }
            }
        }
        road=deathRaceProject(c.pos);
        auto height=[&](float d){return r.route<0?deathRaceRoadHeight(d):circuit::routeHeight(r.route,d);};
        const float ground=height(road.distance);
        const float ahead=height(road.distance+1.5f),behind=height(road.distance-1.5f);
        const float targetPitch=std::atan2(ahead-behind,3)*dot(forward(c.yaw),road.tangent);
        // Main road and side road have different heights. Changing between
        // them settles the car; it is not a slope that can throw it.
        float from=previous.y;
        if(r.route!=routeBefore&&c.grounded){from=c.pos.y=ground;c.vel.y=0;}
        if(c.grounded&&r.route!=circuit::pass&&c.vel.y>1.1f&&ground<from+c.vel.y*h-.001f)c.grounded=false;
        const float climb=std::fabs(c.speed)*.25f+1; // steepest real ramp is well under this
        if(c.grounded&&ground>=from-.13f){c.pos.y=ground;c.vel.y=clampf((ground-from)/h,-climb,climb);}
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

void DeathRaceState::reset(int ep,const DeathRaceConfig& cfg){
    *this=DeathRaceState();epoch=ep;config=cfg;
    left=cfg.seconds;countdown=cfg.countdown;
    for(int t=0;t<MAX_CARS;++t){cars[t].health=cfg.health;cars[t].nitro=cfg.nitroCapacity*.6f;cars[t].tires.fill(cfg.tireHealth);cars[t].zones.fill(cfg.zoneHealth);recover(t,false);cars[t].protect=DEATH_RACE_WEAPONS_GRACE;cars[t].launchers=DEATH_RACE_LAUNCHERS_PER_LAP;cars[t].driverDeadFor=0;}
    event=0;
}
int DeathRaceState::teamOf(int id)const{if(id>0)for(int t=0;t<carCount;++t)if(cars[t].driver==id||cars[t].gunner==id)return t;return -1;}
int DeathRaceState::roleOf(int id)const{int t=teamOf(id);return t<0?DR_NO_SEAT:cars[t].driver==id?DR_DRIVER:DR_GUNNER;}
bool DeathRaceState::solo(int t)const{return t>=0&&t<carCount&&cars[t].driver>0&&cars[t].gunner==0;}
int DeathRaceState::rivalOf(int team)const{
    const float mine=deathRaceProgress(cars[team]);
    int best=-1;float score=0;
    for(int u=0;u<carCount;++u){
        if(u==team||!cars[u].driver)continue;
        const float gap=deathRaceProgress(cars[u])-mine;
        const float value=gap>0?gap:100000-gap;
        if(best<0||value<score){best=u;score=value;}
    }
    return best>=0?best:team==0?1:0;
}
void DeathRaceState::roster(const std::vector<DeathRaceActor>& list){
    if(phase<DR_RACING){
        int people=0;for(const auto& p:list)if(p.connected)++people;
        const int wanted=people==3?3:2;
        if(wanted!=carCount){
            carCount=wanted;
            for(int t=0;t<MAX_CARS;++t){auto& c=cars[t];c.driver=c.gunner=0;c.driverAlive=c.gunnerAlive=false;
                c.arcade.launchArmed=c.arcade.throttleHeld=false;++c.revision;recover(t,false);}
            ++event;
        }
    }
    std::array<int,MAX_CARS> oldDrivers={},oldGunners={};
    for(int t=0;t<carCount;++t){oldDrivers[t]=cars[t].driver;oldGunners[t]=cars[t].gunner;}
    for(int t=0;t<carCount;++t){auto& c=cars[t];
        // Shared crews follow the lobby team. Solo cars ignore it.
        auto valid=[&](int id){const auto* p=actor(list,id);return p&&(carCount==3||p->team==t);};
        if(!valid(c.driver))c.driver=0;if(!valid(c.gunner))c.gunner=0;
        if(!c.driver&&c.gunner){c.driver=c.gunner;c.gunner=0;}
        if(carCount==3)continue;
        std::vector<int> waiting;for(const auto& p:list)if(p.connected&&p.team==t&&p.id!=c.driver&&p.id!=c.gunner)waiting.push_back(p.id);
        std::sort(waiting.begin(),waiting.end());for(int id:waiting){if(!c.driver)c.driver=id;else if(!c.gunner)c.gunner=id;}
    }
    if(carCount==3){
        std::vector<int> waiting;for(const auto& p:list)if(p.connected&&teamOf(p.id)<0)waiting.push_back(p.id);
        std::sort(waiting.begin(),waiting.end());
        for(int id:waiting){
            int seat=-1;
            for(int t=0;t<3&&seat<0;++t)if(!cars[t].driver)seat=t;
            if(seat>=0){cars[seat].driver=id;continue;}
            // A fourth arrival mid-race rides in the car that is furthest back.
            for(int t=0;t<3;++t)if(!cars[t].gunner&&(seat<0||deathRaceProgress(cars[t])<deathRaceProgress(cars[seat])))seat=t;
            if(seat>=0)cars[seat].gunner=id;
        }
    }
    for(int t=0;t<carCount;++t){auto& c=cars[t];const int oldDriver=oldDrivers[t],oldGunner=oldGunners[t];
        if(oldDriver!=c.driver||oldGunner!=c.gunner){++c.revision;++event;}
        if(oldDriver!=c.driver)c.arcade.launchArmed=c.arcade.throttleHeld=false;
        const auto* driver=actor(list,c.driver);const auto* gunner=actor(list,c.gunner);
        c.driverAlive=driver&&driver->alive;c.gunnerAlive=gunner&&gunner->alive;
    }
}
bool DeathRaceState::weaponsLive(int t)const{
    return phase==DR_RACING&&t>=0&&t<carCount&&time>=DEATH_RACE_WEAPONS_GRACE&&cars[t].passed>=DEATH_RACE_WEAPONS_GATE;
}
float DeathRaceState::weaponsLiveIn(int t)const{
    // Time left on the lock; the gate condition can extend it past zero,
    // so HUDs should pair this with weaponsLive() ("...AT GATE 2").
    if(t<0||t>=carCount||weaponsLive(t))return 0;
    return phase==DR_RACING?std::max(0.f,DEATH_RACE_WEAPONS_GRACE-time):DEATH_RACE_WEAPONS_GRACE;
}
bool DeathRaceState::consumeLauncher(int id){
    const int t=teamOf(id);
    if(t<0||!weaponsLive(t)||cars[t].launchers<=0)return false;
    --cars[t].launchers;++event;return true;
}
int DeathRaceState::launcherAmmo(int t)const{return t>=0&&t<carCount?cars[t].launchers:0;}
bool DeathRaceState::swap(int id){
    int t=teamOf(id);if(t<0||phase==DR_FINISHED)return false;auto& c=cars[t];
    if(!c.gunner||!c.gunnerAlive||c.respawn>0||c.swap>0)return false;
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
    // Hot Potato blast is capped at 18% of hull.
    if(kind==DR_DMG_POTATO)amount=std::min(amount,config.health*.18f);
    // Gap-scaled weapon damage: a trailing shooter hits harder, a leader
    // shooting back hits softer, once the cars are well separated.
    if(owner>=0&&(kind==DR_DMG_BULLET||kind==DR_DMG_BLAST)){
        const float gap=deathRaceProgress(c)-deathRaceProgress(cars[owner]);
        if(gap>80)amount*=1.15f;else if(gap<-80)amount*=.85f;
    }
    amount*=c.shield>0?1-config.shieldReduction:1.f;
    const float hullBefore=c.health;float tireDealt=0;
    // Cables aimed at this car, sampled while it is still a valid target.
    std::array<bool,MAX_CARS> towing={};
    for(int u=0;u<carCount;++u)towing[u]=u!=t&&(carCount==2||(cars[u].rush.hook>0&&circuit::hookRival(*this,u)==t));
    if(part>=DR_TIRE_FL&&part<=DR_TIRE_RR){const int wheel=part-DR_TIRE_FL;
        // tireDamageMultiplier is the total bullet-to-tire scale (0.5); the
        // bullet hull scale below must not shrink it a second time.
        float dealt=std::min(c.tires[wheel],amount*config.tireDamageMultiplier);
        if(kind==DR_DMG_BLAST)dealt=std::min(dealt,DEATH_RACE_BLAST_TIRE_CAP);
        c.tires[wheel]-=dealt;tireDealt=dealt;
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
    c.health=std::max(0.f,c.health-amount);c.lastDamager=attacker;c.lastHitPart=part;++c.hitEvent;
    if(owner>=0){auto& s=cars[owner].stats;s.damage=std::min(99999.f,s.damage+hullBefore-c.health+tireDealt);
        if(kind==DR_DMG_BULLET||kind==DR_DMG_BLAST)s.hits=std::min(4000,s.hits+1);}
    if(owner>=0&&t==leader&&!cars[owner].boosting)
        cars[owner].nitro=std::min(config.nitroCapacity,cars[owner].nitro+(hullBefore-c.health+tireDealt)*DEATH_RACE_BOUNTY);
    if(c.health==0){c.respawn=config.respawn;c.speed=0;c.vel={};c.boosting=c.drifting=false;c.roll=0;++c.destructions;++c.event;++event;
        c.rush.hook=c.rush.revenge=c.rush.skid=0;for(int u=0;u<carCount;++u)if(towing[u])cars[u].rush.hook=0;c.rush.trainStop=false;
        if(owner>=0&&!cars[owner].boosting)cars[owner].nitro=std::min(config.nitroCapacity,cars[owner].nitro+config.wreckReward);
    }return true;
}
void DeathRaceState::recover(int t,bool wreck){
    auto& c=cars[t];
    const auto p=deathRaceTrackAt(c.passed*deathRaceTrackLength()/DEATH_RACE_GATES+2);
    c.pos=p.pos+Vec3(-p.tangent.z,0,p.tangent.x)*laneOffset(t);c.yaw=yawOf(p.tangent);
    c.speed=c.steer=c.pitch=c.roll=0;c.vel={};c.grounded=true;c.recover=c.driverDeadFor=0;c.boosting=c.drifting=false;c.airTime=c.airDistance=c.landing=0;
    c.acceleratorPedal=c.brakePedal=0;c.braking=false;
    c.arcade.draft=c.arcade.burst=c.arcade.pursuit=c.driftTime=0;
    c.rush.route=-1;c.rush.hook=c.rush.skid=0;c.rush.trainStop=false;
    if(wreck)c.arcade.jam=c.arcade.warning=0;
    if(wreck){c.health=config.health;c.protect=std::max(3.f,config.protection);c.rush.revenge=circuit::revengeTime;
        c.tires.fill(config.tireHealth);c.zones.fill(config.zoneHealth);c.nitro=std::min(c.nitro,config.nitroCapacity*.6f);c.shield=0;}
    c.respawn=0;c.repairing=false;++c.event;++event;
}
void DeathRaceState::tick(float dt,const std::vector<DeathRaceActor>& list,const std::array<DeathRaceInput,MAX_CARS>& controls,const DeathRaceObstacle& blocked){
    if(!std::isfinite(dt)||dt<0)return;dt=std::min(dt,.1f);roster(list);
    for(int t=0;t<carCount;++t){auto& c=cars[t];if(phase!=DR_RACING||!c.driverAlive||c.respawn>0){c.acceleratorPedal=c.brakePedal=0;c.braking=false;}}
    if(phase==DR_FINISHED)return;
    bool both=true;for(int t=0;t<carCount;++t)both&=cars[t].driver!=0;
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
    // Fallen rock is as solid as the level.
    const DeathRaceObstacle solid=[&](const Vec3& p,float r){return (blocked&&blocked(p,r))||hazard::debrisHit(*this,p,r);};
    rushTick(dt);arcadeTick(dt,controls);hazardTick(dt);
    for(int t=0;t<carCount;++t)for(float& timer:cars[t].pickupTimers)timer=std::max(0.f,timer-dt);
    auto crash=[&](int team,float severity,int part,int owner){auto& c=cars[team];
        if(c.collisionCooldown>0||severity<=config.collisionThreshold||c.respawn>0)return;
        c.collisionCooldown=.8f;c.impact=clampf(severity/35,0,1);++c.impactEvent;
        const float amount=std::min(config.health*.4f,std::pow(severity-config.collisionThreshold,1.4f)*config.collisionDamage);
        damage(team,amount,owner,part);
        const int other=teamOf(owner);if(other>=0&&other!=team&&!cars[other].boosting)cars[other].nitro=std::min(config.nitroCapacity,cars[other].nitro+config.ramReward);
    };
    auto gates=[&](int t,const Vec3& old,bool driverless){auto& c=cars[t];
        // Gate forgiveness: a wider credit radius, credit from the main
        // road or the branch checkpoint, and crossing the following gate
        // auto-credits a missed one instead of freezing progress.
        int credit=0,creditedGate=-1;
        // Without a driver only the finish itself counts.
        const bool finishing=c.passed+2>=config.laps*DEATH_RACE_GATES;float crossedAt=time;
        if(c.respawn<=0&&(!driverless||finishing))for(int step=1;step<=2;++step){
            const int gateIndex=(c.passed+step)%DEATH_RACE_GATES;
            const auto gate=deathRaceTrackAt(gateIndex*deathRaceTrackLength()/DEATH_RACE_GATES);
            const float before=dot(flat(old-gate.pos),gate.tangent),after=dot(flat(c.pos-gate.pos),gate.tangent);
            if(driverless&&c.passed+step<config.laps*DEATH_RACE_GATES)continue;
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
            if(c.passed/DEATH_RACE_GATES>lapBefore){
                const float lap=crossedAt-c.stats.lapStart;c.stats.lapStart=crossedAt;
                if(c.stats.bestLap<=0||lap<c.stats.bestLap)c.stats.bestLap=lap;
            }
            if(c.passed/DEATH_RACE_GATES>lapBefore){
                c.launchers=DEATH_RACE_LAUNCHERS_PER_LAP;c.arcade.ringMask=0;
                if(c.passed<config.laps*DEATH_RACE_GATES){c.rush.oils=2;c.rush.planks=0;}
            }
            if(c.passed>=config.laps*DEATH_RACE_GATES)c.finishAt=c.checkpointAt;
            rushGate(t);
        }
        return creditedGate;
    };
    for(int t=0;t<carCount;++t){auto& c=cars[t];missing[t]=c.driver?0:missing[t]+dt;
        c.protect=std::max(0.f,c.protect-dt);c.swap=std::max(0.f,c.swap-dt);c.shield=std::max(0.f,c.shield-dt);
        c.driverDeadFor=c.driverAlive?0:c.driverDeadFor+dt;
        c.collisionCooldown=std::max(0.f,c.collisionCooldown-dt);c.impact=std::max(0.f,c.impact-dt*2.5f);
        if(c.respawn>0)c.repairing=false;
        if(carCount==3&&missing[t]>=15){c.respawn=config.respawn;c.speed=0;c.vel={};continue;}
        if(c.respawn>0){c.respawn=std::max(0.f,c.respawn-dt);if(c.respawn==0)recover(t,true);continue;}
        c.shout=std::max(0.f,c.shout-dt);
        c.repairing=controls[t].repair&&(c.gunner?c.gunnerAlive:c.driverAlive);
        if(c.repairing){
            auto mend=[&](std::array<float,4>& parts,float full,float rate){
                auto worst=std::min_element(parts.begin(),parts.end());
                if(*worst>=full)return false;
                *worst=std::min(full,*worst+full*rate*dt);return true;};
            if(!mend(c.tires,config.tireHealth,DEATH_RACE_REPAIR_TIRE))mend(c.zones,config.zoneHealth,DEATH_RACE_REPAIR_ZONE);
            c.health=std::min(config.health,c.health+DEATH_RACE_REPAIR_HULL*dt);
        }
        if(!c.driverAlive){c.boosting=c.drifting=false;
            // Coast on zero input: off-throttle drag, road clamp and gravity
            // still apply, so the car rolls to a stop instead of freezing.
            // No gate credit while driverless; the following gate forgives it.
            const Vec3 was=c.pos;deathRaceDrive(c,DeathRaceInput(),dt,config,solid);gates(t,was,true);continue;}
        if(controls[t].recover&&std::fabs(c.speed)<8){c.recover+=dt;if(c.recover>=circuit::resetHold){if(circuit::fairReset(*this,t))continue;}}else c.recover=0;
        const Vec3 old=c.pos;deathRaceDrive(c,controls[t],dt,config,solid);
        c.stats.topSpeed=std::max(c.stats.topSpeed,std::min(48.f,std::fabs(c.speed)));
        circuit::hazards(*this,t,old);
        crash(t,c.pendingImpact,c.pendingPart,0);
        for(int i=0;i<DEATH_RACE_PICKUPS;++i)collect(t,i);
        const int creditedGate=gates(t,old,false);
        if(creditedGate>=0||!c.grounded)arcadeCross(t,old,creditedGate);
    }
    // Capsule-to-capsule contacts permit genuine side-by-side overtaking.
    bool contact=false;contactCar=-1;
    for(int i=0;i<carCount;++i)for(int j=i+1;j<carCount;++j){
        auto& ca=cars[i];auto& cb=cars[j];
        if(ca.respawn>0||cb.respawn>0||missing[i]>=15||missing[j]>=15||std::fabs(ca.pos.y-cb.pos.y)>=2)continue;
        for(float az:{-1.4f,0.f,1.4f})for(float bz:{-1.4f,0.f,1.4f}){
            Vec3 delta=flat((ca.pos+forward(ca.yaw)*az)-(cb.pos+forward(cb.yaw)*bz));float d=length(delta);
            if(d<2.55f){
                if(carCount==2||potato.carrier<0)contact=true;
                else if(potato.carrier==i||potato.carrier==j){contact=true;contactCar=potato.carrier==i?j:i;}
                Vec3 normal=d>.01f?delta/d:Vec3(1,0,0);float push=(2.55f-d)*.5f;ca.pos+=normal*push;cb.pos-=normal*push;
                const float closing=dot(ca.vel-cb.vel,normal);if(closing<0){const Vec3 kick=normal*(closing*.6f);ca.vel-=kick;cb.vel+=kick;
                    ca.speed-=dot(kick,forward(ca.yaw));cb.speed+=dot(kick,forward(cb.yaw));
                    auto part=[](const DeathRaceCar& car,const Vec3& away){const float along=dot(away,forward(car.yaw));return std::fabs(along)>.65f?(along<0?DR_FRONT:DR_REAR):dot(away,Vec3(std::cos(car.yaw),0,-std::sin(car.yaw)))>0?DR_LEFT:DR_RIGHT;};
                    const int partI=part(ca,normal),partJ=part(cb,-normal);
                    crash(i,-closing,partI,cb.driver);crash(j,-closing,partJ,ca.driver);}}
        }
    }
    bool finished=false;for(int t=0;t<carCount;++t)finished|=cars[t].finishAt>=0;
    if(!finished){
        rushContact(dt,contact);
        // An overtake counts once the pass is two metres clear.
        int first=0,second=1;if(deathRaceProgress(cars[1])>deathRaceProgress(cars[0]))std::swap(first,second);
        for(int t=2;t<carCount;++t){const float value=deathRaceProgress(cars[t]);
            if(value>deathRaceProgress(cars[first])){second=first;first=t;}
            else if(value>deathRaceProgress(cars[second]))second=t;}
        if(deathRaceProgress(cars[first])-deathRaceProgress(cars[second])>2){
            if(leader>=0&&leader!=first)cars[first].stats.overtakes=std::min(4000,cars[first].stats.overtakes+1);
            leader=first;}
    }
    int present=0,survivor=-1;for(int t=0;t<carCount;++t)if(missing[t]<15){++present;survivor=t;}
    // Picks the lowest score; exact ties rotate with the round number.
    auto best=[&](const std::function<bool(int)>& eligible,const std::function<bool(int,int)>& better){
        std::vector<int> tied;
        for(int t=0;t<carCount;++t){
            if(!eligible(t))continue;
            if(tied.empty()||better(t,tied[0]))tied.assign(1,t);
            else if(!better(tied[0],t))tied.push_back(t);
        }
        return tied.empty()?-1:tied[epoch%int(tied.size())];
    };
    finished=false;for(int t=0;t<carCount;++t)finished|=cars[t].finishAt>=0;
    if(finished){
        winner=best([&](int t){return cars[t].finishAt>=0;},[&](int x,int y){return cars[x].finishAt<cars[y].finishAt;});
        phase=DR_FINISHED;++event;}
    // A solo car whose driver left drops out; the race goes on while two remain.
    else if(present<=1){winner=survivor;phase=DR_FINISHED;++event;}
    else if(left<=0){
        winner=best([&](int t){return carCount==2||cars[t].driver!=0;},[&](int x,int y){
            const float px=deathRaceProgress(cars[x]),py=deathRaceProgress(cars[y]);
            return std::fabs(px-py)>.05f?px>py:cars[x].checkpointAt<cars[y].checkpointAt;});
        phase=DR_FINISHED;++event;}
}
