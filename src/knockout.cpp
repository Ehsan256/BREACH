#include "game.h"
#include "knockout.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {
bool finite(const Vec3& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
bool ballBounds(const Vec3& p){return finite(p)&&p.x*p.x+p.z*p.z<=KNOCKOUT_ARENA_RADIUS*KNOCKOUT_ARENA_RADIUS+.1f&&p.y>=KNOCKOUT_BALL_RADIUS-.1f&&p.y<=KNOCKOUT_BALL_CEILING+.1f;}
void capVelocity(Vec3& v){const float speed=length(v);if(speed>KNOCKOUT_BALL_MAX_SPEED)v=v*(KNOCKOUT_BALL_MAX_SPEED/speed);}
void rebound(KnockoutState& s,const Vec3& normal,float restitution,float& impact){
    const float speed=dot(s.vel,normal);
    if(speed<0){impact=std::max(impact,-speed);s.vel=s.vel-normal*((1+restitution)*speed);}
}
bool collideBox(KnockoutState& s,const AABB& box,float& impact){
    if(box.flags&CF_NO_PLAYER)return false;
    const float r=KNOCKOUT_BALL_RADIUS;
    if(s.pos.x<box.mn.x-r||s.pos.x>box.mx.x+r||s.pos.y<box.mn.y-r||s.pos.y>box.mx.y+r||s.pos.z<box.mn.z-r||s.pos.z>box.mx.z+r)return false;
    const Vec3 nearest{clampf(s.pos.x,box.mn.x,box.mx.x),clampf(s.pos.y,box.mn.y,box.mx.y),clampf(s.pos.z,box.mn.z,box.mx.z)};
    Vec3 delta=s.pos-nearest;const float d2=length2(delta);
    if(d2>=r*r)return false;
    Vec3 n;float penetration=0;
    if(d2>.000001f){const float distance=std::sqrt(d2);n=delta/distance;penetration=r-distance;}
    else {
        // A center that was embedded by map geometry is projected through its
        // nearest face; it can never remain trapped inside a thin goal post.
        const float distances[]={s.pos.x-box.mn.x+r,box.mx.x-s.pos.x+r,s.pos.y-box.mn.y+r,box.mx.y-s.pos.y+r,s.pos.z-box.mn.z+r,box.mx.z-s.pos.z+r};
        const Vec3 normals[]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
        int best=0;for(int i=1;i<6;i++)if(distances[i]<distances[best])best=i;
        n=normals[best];penetration=distances[best];
    }
    s.pos+=n*(penetration+.0005f);
    const float restitution=n.y>.7f?(std::fabs(s.vel.y)<1.2f?0.f:.43f):.70f;
    rebound(s,n,restitution,impact);return true;
}
bool collideRamp(KnockoutState& s,const Ramp& ramp,float& impact){
    if(ramp.rise<=0||ramp.length()<=0)return false;
    const float radius=KNOCKOUT_BALL_RADIUS;const auto box=ramp.bounds();
    if(s.pos.x<box.mn.x-radius||s.pos.x>box.mx.x+radius||s.pos.y<box.mn.y-radius||s.pos.y>box.mx.y+radius||s.pos.z<box.mn.z-radius||s.pos.z>box.mx.z+radius)return false;
    float ax,az;ramp.ascent(ax,az);const Vec3 ascent{ax,0,az},across{-az,0,ax};
    const Vec3 relative=s.pos-ramp.pos;const float u=ramp.along(s.pos.x,s.pos.z),v=dot(relative,across);
    const float width=ramp.dir<2?ramp.size.z:ramp.size.x,slope=ramp.rise/ramp.length(),normalizer=std::sqrt(1+slope*slope);
    const float distances[]={u-ramp.length(),-u,v-width*.5f,-v-width*.5f,-relative.y,(relative.y-slope*u)/normalizer};
    const Vec3 normals[]={ascent,ascent*-1,across,across*-1,{0,-1,0},(Vec3(0,1,0)-ascent*slope)/normalizer};
    int face=0;for(int i=0;i<6;i++){if(distances[i]>=radius)return false;if(distances[i]>distances[face])face=i;}
    s.pos+=normals[face]*(radius-distances[face]+.0005f);rebound(s,normals[face],face==5?.30f:.70f,impact);return true;
}
void contain(KnockoutState& s,float& impact){
    const float edge=KNOCKOUT_ARENA_RADIUS-KNOCKOUT_BALL_RADIUS;
    const float radius=std::sqrt(s.pos.x*s.pos.x+s.pos.z*s.pos.z);
    if(radius>edge){const Vec3 n{-s.pos.x/radius,0,-s.pos.z/radius};s.pos.x*=edge/radius;s.pos.z*=edge/radius;rebound(s,n,.76f,impact);}
    if(s.pos.y<KNOCKOUT_BALL_RADIUS){s.pos.y=KNOCKOUT_BALL_RADIUS;rebound(s,{0,1,0},std::fabs(s.vel.y)<1.2f?0.f:.43f,impact);}
    if(s.pos.y>KNOCKOUT_BALL_CEILING-KNOCKOUT_BALL_RADIUS){s.pos.y=KNOCKOUT_BALL_CEILING-KNOCKOUT_BALL_RADIUS;rebound(s,{0,-1,0},.65f,impact);}
    capVelocity(s.vel);
}
void resetBall(KnockoutState& s){
    s.pos=s.renderPos=s.receivedPos={0,KNOCKOUT_BALL_RADIUS,0};s.vel=s.receivedVel=s.spin={};
    s.kickoff=KNOCKOUT_KICKOFF_TIME;s.lastTouch=s.lastTouchTeam=-1;s.touchAge=999;s.unstickTime=0;++s.resetSerial;
}
}

std::string knockoutEncode(const KnockoutState& s){
    std::ostringstream out;out<<std::fixed<<std::setprecision(4)<<"KO "<<s.epoch<<" 1 "<<s.seq<<' '<<s.resetSerial<<' '<<s.goalSerial<<' '<<int(s.waiting)<<' '
        <<s.clock<<' '<<s.kickoff<<' '<<s.goals[0]<<' '<<s.goals[1]<<' '<<s.teamScore[0]<<' '<<s.teamScore[1]<<' '
        <<s.lastGoalTeam<<' '<<s.lastScorer<<' '<<s.lastTouch<<' '<<s.lastTouchTeam<<' '
        <<s.pos.x<<' '<<s.pos.y<<' '<<s.pos.z<<' '<<s.vel.x<<' '<<s.vel.y<<' '<<s.vel.z<<' '<<s.spin.x<<' '<<s.spin.y<<' '<<s.spin.z;
    return out.str();
}
bool knockoutDecode(const std::string& line,int epoch,KnockoutState& s){
    if(epoch<=0||line.size()>600)return false;
    KnockoutState d;std::string tag,extra;int version=0,waiting=0;
    std::istringstream in(line);
    if(!(in>>tag>>d.epoch>>version>>d.seq>>d.resetSerial>>d.goalSerial>>waiting>>d.clock>>d.kickoff>>d.goals[0]>>d.goals[1]>>d.teamScore[0]>>d.teamScore[1]
        >>d.lastGoalTeam>>d.lastScorer>>d.lastTouch>>d.lastTouchTeam>>d.pos.x>>d.pos.y>>d.pos.z>>d.vel.x>>d.vel.y>>d.vel.z>>d.spin.x>>d.spin.y>>d.spin.z)||in>>extra)return false;
    if(tag!="KO"||d.epoch!=epoch||version!=1||d.seq<=0||d.seq>10000000||d.resetSerial<0||d.resetSerial>100000||d.goalSerial<0||d.goalSerial>100000||waiting<0||waiting>1)return false;
    if(!std::isfinite(d.clock)||d.clock<0||d.clock>36000||!std::isfinite(d.kickoff)||d.kickoff<0||d.kickoff>KNOCKOUT_KICKOFF_TIME+.001f||!ballBounds(d.pos)||!finite(d.vel)||length(d.vel)>KNOCKOUT_BALL_MAX_SPEED+.01f||!finite(d.spin)||length(d.spin)>20)return false;
    if(d.lastGoalTeam< -1||d.lastGoalTeam>1||d.lastTouchTeam< -1||d.lastTouchTeam>1||d.lastScorer< -1||d.lastScorer>1000000||d.lastTouch< -1||d.lastTouch>1000000)return false;
    for(int team=0;team<2;team++)if(d.goals[team]<0||d.goals[team]>100000||d.teamScore[team]<d.goals[team]*KNOCKOUT_GOAL_POINTS||d.teamScore[team]>1000000)return false;
    if(d.goalSerial!=d.goals[0]+d.goals[1]||d.resetSerial<d.goalSerial)return false;
    const bool same=s.epoch==epoch;
    if(same&&(d.seq<=s.seq||d.clock<s.clock-.05f||d.goalSerial<s.goalSerial||d.resetSerial<s.resetSerial))return false;
    if(same)for(int team=0;team<2;team++)if(d.goals[team]<s.goals[team]||d.teamScore[team]<s.teamScore[team])return false;
    const bool snap=!same||d.resetSerial!=s.resetSerial||length2(d.pos-s.renderPos)>100;
    d.waiting=waiting!=0;d.receivedPos=d.pos;d.receivedVel=d.vel;
    d.renderPos=snap?d.pos:s.renderPos;
    d.goalPulse=same&&d.goalSerial>s.goalSerial?KNOCKOUT_KICKOFF_TIME:same?s.goalPulse:0;
    if(!snap)d.spin=s.spin;
    s=std::move(d);return true;
}

bool Game::knockoutOn()const{return pvpOn()&&pvpm.mode==PVP_KNOCKOUT;}
bool Game::knockoutWaiting()const{return !knockoutOn()||pvpm.over||pvpm.riotWaiting||knockout.epoch!=pvpm.epoch||knockout.waiting||knockout.kickoff>0;}
void Game::knockoutReset(){knockout=KnockoutState();}
std::string Game::knockoutSnapshot()const{return knockoutEncode(knockout);}
bool Game::knockoutRead(int sender,const std::string& line){
    if(line.rfind("KO ",0)!=0)return false;
    if(!knockoutOn()||!net.active()||net.isHost()||sender!=0)return true;
    const int goal=knockout.goalSerial;const bool current=knockout.epoch==pvpm.epoch&&knockout.seq>0;
    if(knockoutDecode(line,pvpm.epoch,knockout)&&current&&knockout.goalSerial>goal)audio.play(SND_WAVE_CLEAR,.65f,0,1.16f);
    return true;
}
bool Game::knockoutBallHit(const Vec3& from,const Vec3& to,Vec3& hit)const{
    if(knockoutWaiting()||!finite(from)||!finite(to))return false;
    const Vec3 delta=to-from,offset=from-knockout.pos;
    const float a=length2(delta),r=KNOCKOUT_BALL_RADIUS+.08f,c=length2(offset)-r*r;
    if(c<=0){hit=from;return true;}
    if(a<.000001f)return false;
    const float b=dot(offset,delta),disc=b*b-a*c;
    if(disc<0)return false;
    const float t=(-b-std::sqrt(disc))/a;
    if(t<0||t>1)return false;
    hit=from+delta*t;return true;
}
void Game::knockoutBlast(const Vec3& at,float radius,int owner,int projectile){
    if(knockoutWaiting()||(net.active()&&!net.isHost())||!finite(at)||!std::isfinite(radius)||radius<=0||radius>18||projectile<knockout.projectileFloor)return;
    auto seen=knockout.blasts.find(projectile);if(seen!=knockout.blasts.end()&&seen->second==throwEpoch)return;
    knockout.blasts[projectile]=throwEpoch;while(knockout.blasts.size()>512)knockout.blasts.erase(knockout.blasts.begin());
    Vec3 delta=knockout.pos-at;const float distance=length(delta),reach=std::max(7.f,radius*1.35f);
    if(distance>reach+KNOCKOUT_BALL_RADIUS)return;
    if(distance>.06f&&!lineOfSight(at,knockout.pos))return;
    const PvpPlayer* shooter=owner>=0?pvpm.find(owner):nullptr;
    if(owner>=0&&(!shooter||!shooter->present||!shooter->connected||shooter->life<=0))return;
    if(distance>.02f)delta=delta/distance;
    else if(shooter){delta=normalize(knockout.pos-(shooter->pos+Vec3(0,.6f,0)));}
    else delta={0,1,0};
    const float strength=10.f+18.f*clampf(1-distance/reach,0,1);
    knockout.vel+=delta*strength+Vec3(0,clampf(2.5f*(1-distance/reach),0,2.5f),0);capVelocity(knockout.vel);
    if(shooter){knockout.lastTouch=owner;knockout.lastTouchTeam=shooter->team;knockout.touchAge=0;}
    knockout.sendTimer=0;
}
void Game::knockoutScoreGoal(int team){
    if(knockoutWaiting()||team<0||team>1||(net.active()&&!net.isHost()))return;
    const auto* scorer=pvpm.find(knockout.lastTouch);
    const int credit=scorer&&scorer->connected&&scorer->team==team&&knockout.touchAge<12?scorer->id:-1;
    if(!pvpm.knockoutGoal(team,credit))return;
    ++knockout.goals[team];++knockout.goalSerial;knockout.lastGoalTeam=team;knockout.lastScorer=credit;knockout.goalPulse=KNOCKOUT_KICKOFF_TIME;
    knockout.teamScore[0]=pvpm.teamScore[0];knockout.teamScore[1]=pvpm.teamScore[1];resetBall(knockout);knockout.projectileFloor=throwNext;knockout.sendTimer=0;
    pvpSyncT=0;audio.play(SND_WAVE_CLEAR,.65f,0,1.16f);
    if(net.isHost()){++knockout.seq;net.sendPvp(knockoutSnapshot(),true);}
}
void Game::knockoutUpdate(float dt){
    if(!knockoutOn())return;
    if(!std::isfinite(dt)||dt<0)return;
    dt=std::min(dt,.25f);auto& s=knockout;
    const bool authority=!net.active()||net.isHost();
    if(authority&&s.epoch!=pvpm.epoch){knockoutReset();s.epoch=pvpm.epoch;s.seq=1;resetBall(s);}
    s.goalPulse=std::max(0.f,s.goalPulse-dt);s.bounceSound=std::max(0.f,s.bounceSound-dt);
    if(!authority){
        s.receiveAge+=dt;
        if(s.epoch!=pvpm.epoch)return;
        const Vec3 previous=s.renderPos;
        const bool frozen=s.waiting||s.kickoff>0||pvpm.over||s.receiveAge>.35f;
        Vec3 target=s.receivedPos+(frozen?Vec3():s.receivedVel*std::min(.075f,s.receiveAge));
        float unused=0;KnockoutState bounded;bounded.pos=target;contain(bounded,unused);target=bounded.pos;
        s.renderPos=lerp(s.renderPos,target,1-std::exp(-dt*20));
        const Vec3 travel=s.renderPos-previous;s.spin.x=std::fmod(s.spin.x+travel.z/KNOCKOUT_BALL_RADIUS,2*PI);s.spin.z=std::fmod(s.spin.z-travel.x/KNOCKOUT_BALL_RADIUS,2*PI);
        if(!s.waiting&&!pvpm.over)s.kickoff=std::max(0.f,s.kickoff-dt);
        return;
    }
    const bool wasWaiting=s.waiting;s.waiting=pvpm.riotWaiting||pvpm.over;
    if(!s.waiting){s.clock+=dt;s.touchAge+=dt;}
    const bool kickoff=s.kickoff>0;
    if(!s.waiting&&kickoff)s.kickoff=std::max(0.f,s.kickoff-dt);
    float impact=0;
    if(!s.waiting&&!kickoff){
        if(!ballBounds(s.pos)||!finite(s.vel)){resetBall(s);s.projectileFloor=throwNext;}
        else {
            const int steps=std::max(1,(int)std::ceil(dt*120));const float h=dt/steps;
            for(int step=0;step<steps;step++){
                const Vec3 previous=s.pos;
                s.vel.y-=20.f*rocketRiotGravityScale()*h;
                const bool floor=s.pos.y<=KNOCKOUT_BALL_RADIUS+.025f&&std::fabs(s.vel.y)<1.2f;
                const float damping=std::exp(-h*(floor?.42f:.035f));s.vel.x*=damping;s.vel.z*=damping;
                if(floor&&rocketRiotEventActive(RIOT_EVENT_EARTHQUAKE))s.vel+=rocketRiotQuakeVelocity()*(h*3.f);
                capVelocity(s.vel);s.pos+=s.vel*h;
                // With speed <=30 and steps <=1/120, travel is <=0.25m,
                // less than a third of ball radius: thin goal posts cannot be skipped.
                for(int pass=0;pass<3;pass++){bool overlap=false;for(const auto& box:colliders)overlap|=collideBox(s,box,impact);for(const auto& ramp:ramps)overlap|=collideRamp(s,ramp,impact);if(!overlap)break;}
                contain(s,impact);
                // Player capsules give a soft physical nudge. They never pin
                // the ball, damage players or impersonate a shot from a client.
                for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.alive&&p.health>0){
                    Vec3 base=p.pos;if(p.id==pvpLocalId())base=player.pos;
                    // p.pos is the life-validated host body maintained by
                    // pvpUpdate; raw owner packets can still describe an old
                    // respawn and must not create a phantom collision here.
                    Vec3 nearestCapsule{base.x,clampf(s.pos.y,base.y+.35f,base.y+1.45f),base.z};
                    Vec3 away=s.pos-nearestCapsule;float d=length(away);const float r=KNOCKOUT_BALL_RADIUS+.34f;
                    if(d>=r||d<.001f)continue;
                    away=away/d;s.pos+=away*((r-d)*.45f);
                    const float approach=dot(s.vel,away);if(approach<1.8f)s.vel+=away*(1.8f-approach);
                    if(!pvpm.isProtected(p.id)&&d<r-.06f){s.lastTouch=p.id;s.lastTouchTeam=p.team;s.touchAge=0;}
                }
                contain(s,impact);
                const float line=KNOCKOUT_GOAL_Z+KNOCKOUT_BALL_RADIUS;
                const bool inside=std::fabs(s.pos.x)<KNOCKOUT_GOAL_HALF_WIDTH-KNOCKOUT_BALL_RADIUS&&s.pos.y+KNOCKOUT_BALL_RADIUS<KNOCKOUT_GOAL_HEIGHT;
                if(inside&&previous.z<line&&s.pos.z>=line){knockoutScoreGoal(0);break;}
                if(inside&&previous.z> -line&&s.pos.z<= -line){knockoutScoreGoal(1);break;}
                const Vec3 travel=s.pos-previous;s.spin.x=std::fmod(s.spin.x+travel.z/KNOCKOUT_BALL_RADIUS,2*PI);s.spin.z=std::fmod(s.spin.z-travel.x/KNOCKOUT_BALL_RADIUS,2*PI);
                if(length2(travel)<.0000001f&&length2(s.vel)>9)s.unstickTime+=h;else s.unstickTime=0;
                if(s.unstickTime>2){resetBall(s);s.projectileFloor=throwNext;break;}
            }
        }
    }
    s.renderPos=s.pos;s.teamScore[0]=pvpm.teamScore[0];s.teamScore[1]=pvpm.teamScore[1];
    if(impact>2&&s.bounceSound<=0){audio.playAt(SND_BOUNCE,s.pos,cameraPos(),cameraRight(),std::min(.6f,impact*.025f),.75f);s.bounceSound=.12f;}
    s.sendTimer-=dt;
    if(net.isHost()&&(s.sendTimer<=0||wasWaiting!=s.waiting||kickoff!=(s.kickoff>0))){++s.seq;net.sendPvp(knockoutSnapshot(),wasWaiting!=s.waiting||kickoff!=(s.kickoff>0));s.sendTimer=.05f;}
}
