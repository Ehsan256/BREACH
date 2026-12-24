#include "game.h"
#include "hud_layout.h"
#include "train_layout.h"
#include "extraction_assets.h"
#include <algorithm>
#include <cmath>

namespace {
// Match the human's standing/crouching capsule, including its rounded ends.
bool hookCapsule(const Vec3& eye,const Vec3& dir,const Vec3& feet,float height,float& hit) {
    constexpr float radius=.36f;
    const Vec3 q=eye-feet;const float low=radius,high=height-radius;
    const float a=dir.x*dir.x+dir.z*dir.z,b=q.x*dir.x+q.z*dir.z,c=q.x*q.x+q.z*q.z-radius*radius;
    float best=INFECTION_GRAPPLE_RANGE+1;
    if(a>.00001f&&b*b-a*c>=0)for(float t:{(-b-std::sqrt(b*b-a*c))/a,(-b+std::sqrt(b*b-a*c))/a})
        if(t>=0&&q.y+dir.y*t>=low&&q.y+dir.y*t<=high)best=std::min(best,t);
    for(float y:{low,high}){float t;if(raySphere(eye,dir,feet+Vec3(0,y,0),radius,t)&&t>=0)best=std::min(best,t);}
    hit=best;return best<=INFECTION_GRAPPLE_RANGE;
}
}

bool Game::infectionGrappleAnchor(const InfectionGrapple& g,Vec3& anchor,bool rendered) const {
    anchor=g.anchor;if(!g.target)return true;
    const auto* p=pvpm.find(g.target);const auto* peer=net.findById(g.target);
    if(p&&!peer&&g.target>=matchset::BOT_ID_BASE) {   // a bot's hook in a survivor bot
        if(!p->alive||p->team!=INFECTION_SURVIVOR||p->life!=g.targetLife)return false;
        anchor=infectionSeenBody(g.target)+Vec3(0,std::min(g.targetHeight,1.44f),0);return true;
    }
    if(!p||!peer||!p->connected||!p->alive||p->team!=INFECTION_SURVIVOR||p->life!=g.targetLife||peer->ownerLife!=p->life)return false;
    const Vec3 feet=g.target==pvpLocalId()?player.pos:rendered?Vec3(peer->rx,peer->ry,peer->rz):Vec3(peer->x,peer->y,peer->z);
    const float height=(peer->presentation.flags&WP_CROUCH)?1.25f:1.8f;
    anchor=feet+Vec3(0,std::min(g.targetHeight,height-.36f),0);return true;
}

bool Game::infectionGrappleActive(int id) const {
    const auto* p=infectionOn()?pvpm.find(id):nullptr;
    return p&&p->connected&&p->alive&&p->team==INFECTION_INFECTED&&p->infection.kind==INFECTION_KNIGHTMARE&&
        pvpm.infection.phase==INFECTION_ACTIVE&&!pvpm.over&&p->infection.grapple.serial>0&&
        p->infection.grapple.life==p->life&&pvpm.t<p->infection.grapple.until;
}

Vec3 Game::infectionGrappleEye(int id,const Vec3& feet) const {
    if(id>=matchset::BOT_ID_BASE)return feet+Vec3(0,1.5f,0);
    const auto* peer=net.findById(id);
    const bool crouched=id==pvpLocalId()?player.crouched:peer&&(peer->presentation.flags&WP_CROUCH);
    return feet+Vec3(0,crouched?1.12f:1.7f,0);
}

// Everything a hook fired from here would attach to. The host decides with it and the owner's marker shows it.
bool Game::infectionGrapplePlan(int id,const Vec3& feet,const Vec3& dir,bool frame,InfectionGrapple& next) const {
    const bool bot=id>=matchset::BOT_ID_BASE;const Vec3 eye=infectionGrappleEye(id,feet);
    float hit=INFECTION_GRAPPLE_RANGE+1;Vec3 normal;
    const bool world=rayBallistic(eye,dir,INFECTION_GRAPPLE_RANGE,hit,normal);
    if(!world)hit=INFECTION_GRAPPLE_RANGE+1;
    int target=0,targetLife=0;float targetHeight=0;Vec3 human;
    for(const auto& victim:pvpm.pl)if(victim.present&&victim.connected&&victim.alive&&victim.team==INFECTION_SURVIVOR) {
        const auto* n=net.findById(victim.id);if(n?n->ownerLife!=victim.life:victim.id<matchset::BOT_ID_BASE)continue;
        const Vec3 at=victim.id==pvpLocalId()?player.pos:n?Vec3(n->x,n->y,n->z):victim.pos;
        const float height=(n&&n->presentation.flags&WP_CROUCH)?1.25f:1.8f;float contact;
        if(hookCapsule(eye,dir,at,height,contact)&&contact<hit-.02f) {
            hit=contact;target=victim.id;targetLife=victim.life;human=at;
            targetHeight=clampf(eye.y+dir.y*hit-at.y,.36f,height-.36f);
        }
    }
    int decoy=0;
    for(const auto& owner:pvpm.pl)if(owner.infection.heart.human(pvpm.t)) {
        float heading,contact;const Vec3 at=infectionHeartFeet(owner.infection.heart,heading);
        if(hookCapsule(eye,dir,at,1.8f,contact)&&contact<hit-.02f) {
            hit=contact;target=targetLife=0;decoy=owner.id;human=at;targetHeight=clampf(eye.y+dir.y*hit-at.y,.36f,1.44f);
        }
    }
    if(bot&&!target&&!decoy)return false;       // bots hook people, never walls or windows
    InfectionGrapple windowRoute;
    const bool window=bot?false:frame?infectionFrameRoute(eye,dir,windowRoute):infectionGrappleWindow(eye,dir,std::min(hit+.1f,INFECTION_GRAPPLE_RANGE),windowRoute);
    if(frame&&!window)return false;
    if(!window&&(hit<1.f||hit>INFECTION_GRAPPLE_RANGE))return false;
    const Vec3 contact=eye+dir*hit;
    next={};next.anchor=contact+normal*.10f;next.normal=normal;
    if(target||decoy) {
        next.target=target;next.targetLife=targetLife;next.targetHeight=target?targetHeight:0;next.decoy=decoy;
        next.anchor=human+Vec3(0,targetHeight,0);next.normal=dir*-1.f;
    }
    // A nearby clear roof edge can finish the winch climb. It is approached
    // from outside the wall, then crossed only after the full hull is above it.
    if(!window&&!target&&!decoy&&std::fabs(normal.y)<.35f) {
        Vec3 roof=contact-normal*.85f;
        roof.y=groundHeightAt(roof.x,roof.z,.37f,contact.y+8.f,.10f);
        Vec3 bounded=roof;clampToWorld(bounded);
        const Vec3 ledge(contact.x,roof.y+.18f,contact.z);
        const Vec3 anchor=ledge+normal*.12f;
        const Vec3 ray=anchor-eye;float wall;Vec3 n;
        bool unsafe=false;for(const auto& kill:trav.kills)unsafe|=kill.box.contains(roof+Vec3(0,.06f,0));
        if(mapIndex==trainMapId())unsafe|=roof.y<1.1f||std::fabs(roof.x)>7.6f||roof.z<TrainLayout::front||roof.z>TrainLayout::rear;
        if(!unsafe&&roof.y>=contact.y-.35f&&roof.y<=contact.y+8.f&&length(anchor-eye)<=INFECTION_GRAPPLE_RANGE&&length2(bounded-roof)<.0001f&&
           !circleBlocked(roof.x,roof.z,roof.y+.04f,.37f,1.8f,0)&&ceilingHeightAt(roof.x,roof.z,.37f,roof.y+.06f)-roof.y>1.83f&&
           !trav.deepAt(roof.x,roof.z,roof.y)&&!rayBallistic(eye,normalize(ray),std::max(0.f,length(ray)-.15f),wall,n)) {
            next.anchor=anchor;next.landing=roof+Vec3(0,.04f,0);next.ledge=true;
        }
    }
    if(window)next=windowRoute;
    return true;
}

bool Game::infectionGrappleAction(int id,int epoch,int life,int yaw,int pitch,bool release,bool frame) {
    if(!net.isHost()||!infectionOn()||pvpm.over||pvpm.infection.phase!=INFECTION_ACTIVE||epoch!=pvpm.epoch)return false;
    auto* p=pvpm.find(id);const auto* peer=net.findById(id);const bool bot=infectionBotActor(id);
    if(!p||(!peer&&!bot)||!p->connected||!p->alive||p->life!=life||(peer&&peer->ownerLife!=life)||p->team!=INFECTION_INFECTED||p->infection.kind!=INFECTION_KNIGHTMARE)return false;
    auto& g=p->infection.grapple;
    // Zero is an explicit terminal state. Quantizing the current clock in a
    // snapshot can otherwise round a released rope back into the future.
    if(release){if(!infectionGrappleActive(id))return false;infectionGrappleEnd(*p);infectionBroadcastState();return true;}
    if(pvpm.infectionSilenced(id)||pvpm.isProtected(id)||pvpm.t<g.ready||yaw< -3142||yaw>3142||pitch< -1521||pitch>1521)return false;
    const Vec3 feet=bot?p->pos:id==pvpLocalId()?player.pos:Vec3(peer->x,peer->y,peer->z);
    const float y=yaw*.001f,a=pitch*.001f;
    const Vec3 dir(-std::sin(y)*std::cos(a),std::sin(a),-std::cos(y)*std::cos(a));
    InfectionGrapple next;
    if(!infectionGrapplePlan(id,feet,dir,frame,next))return false;
    if(next.decoy) { // it bites into a fake human: the hook is spent and the trap springs
        g.ready=pvpm.t+INFECTION_GRAPPLE_RECHARGE;p->infection.ambushUntil=0;pvpm.noteFire(id,false,false);
        infectionHeartStruck(next.decoy,id,false);infectionBroadcastState();return true;
    }
    next.serial=g.serial+1;next.life=life;next.at=pvpm.t;
    next.until=pvpm.t+INFECTION_GRAPPLE_DURATION;next.ready=pvpm.t+INFECTION_GRAPPLE_RECHARGE;
    next.previousPos=feet;next.previousAt=pvpm.t;
    g=next;p->infection.ambushUntil=0;pvpm.noteFire(id,false,false);infectionBroadcastState();return true;
}

void Game::infectionGrappleInput(bool release) {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||p->infection.kind!=INFECTION_KNIGHTMARE||state!=ST_PLAY)return;
    if(!release&&gameTime<infectionGrapplePredict)return;
    const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(player.pitch*1000));
    if(release)infectionGrappleReleased=p->infection.grapple.serial;
    if(net.isHost()) {
        if(!infectionGrappleAction(p->id,pvpm.epoch,p->life,yaw,pitch,release)&&!release) {
            audio.play(SND_UI_CLICK,.22f,0,.65f);
            addFeed(pvpm.t<p->infection.grapple.ready?"GRAPPLE RECHARGING":"AIM AT A HUMAN OR SOLID OBJECT / 96m",Vec3(.8f,.35f,.3f));
        }
    } else {
        netPushLocal();
        net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+(release?" U ":" K ")+std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(p->infection.grapple.serial));
    }
    if(!release)infectionGrapplePredict=gameTime+.3f;
}

void Game::infectionGrappleUpdate() {
    if(!infectionOn())return;
    if(infectionGrappleEpoch!=pvpm.epoch){
        infectionGrappleEpoch=pvpm.epoch;infectionGrappleApplied=infectionGrappleReleased=0;infectionGrappleStall=infectionGrapplePredict=0;infectionGrappleHeard.clear();
        infectionGrappleHoldSerial=infectionGrappleHoldRequest=infectionGrappleClingPreview=0;infectionGrappleHeld=false;infectionGrappleHoldSend=0;
    }
    infectionFrameUpdate();
    infectionHookPreviewUpdate();
    infectionGrappleControls();
    for(auto& p:pvpm.pl) {
        auto& g=p.infection.grapple;
        if(g.serial>0&&g.serial>infectionGrappleHeard[p.id]) {
            infectionGrappleHeard[p.id]=g.serial;
            if(g.life==p.life&&pvpm.t-g.at<1.f&&length2(p.pos-cameraPos())<28.f*28.f) {
                audio.playAt(SND_KNIFE,p.pos+Vec3(0,1.5f,0),cameraPos(),cameraRight(),.55f,.7f);
                audio.playAt(SND_IMPACT_METAL,g.anchor,cameraPos(),cameraRight(),.4f,1.15f);
            }
        }
        if(net.isHost()&&p.infection.ambushUntil>0&&(!p.alive||pvpm.t>=p.infection.ambushUntil)){p.infection.ambushUntil=0;pvpSyncT=0;}
        if(net.isHost()&&g.until>0) {
            bool release=!infectionGrappleActive(p.id);
            if(!release) {
                const auto* peer=net.findById(p.id);
                if(!peer&&!infectionBotActor(p.id)){infectionGrappleEnd(p,false);continue;}
                Vec3 anchor;const bool livingAnchor=infectionGrappleAnchor(g,anchor);
                if(g.target&&livingAnchor)g.anchor=anchor;
                const Vec3 at=p.id==pvpLocalId()?player.pos:peer?Vec3(peer->x,peer->y,peer->z):p.pos;
                if(g.previousAt==0){g.previousPos=at;g.previousAt=pvpm.t;}
                if(pvpm.t>g.previousAt){
                    const float step=length(at-g.previousPos);
                    // Movement arrives at 20 Hz, independently of host frames.
                    // Retain the timestamp of the last changed position so a
                    // perfectly valid packet is not measured as a one-frame leap.
                    if(step>.001f){
                        if(step<=(infectionRopeSpeedLimit(g)+3.f)*(pvpm.t-g.previousAt)+.5f&&!g.clinging)g.travel+=step;
                        g.previousPos=at;g.previousAt=pvpm.t;
                    }
                }
                Vec3 grip;
                if(g.clinging){
                    if(pvpm.t>=g.holdUntil||length2(at-g.clingPos)>1.2f*1.2f||!infectionGrappleClingPoint(g,g.clingPos,grip))infectionGrappleEnd(p);
                    continue;
                }
                if(g.clingAt==0&&pvpm.t<g.holdUntil&&infectionGrappleClingPoint(g,at,grip)){
                    g.clinging=true;g.armored=false;g.ledge=false;g.clingAt=pvpm.t;g.until=pvpm.t+INFECTION_CLING_SECONDS;
                    g.clingPos=at;g.anchor=grip;infectionBroadcastState();continue;
                }
                const bool armor=infectionGrappleArmor(p.id);if(armor!=g.armored){g.armored=armor;pvpSyncT=0;}
                release=infectionGrappleCut(g,at);
            }
            if(release)infectionGrappleEnd(p);
        }
    }
}

bool Game::infectionNoFallDamage() const {
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    return p&&p->team==INFECTION_INFECTED&&(p->infection.kind==INFECTION_KNIGHTMARE||p->infection.kind==INFECTION_HARPY||p->infection.kind==INFECTION_STALKER);
}

// The host lets a rope go when its hold is lost or something solid gets in between.
bool Game::infectionGrappleCut(const InfectionGrapple& g,const Vec3& at) const {
    Vec3 anchor;const bool held=infectionGrappleAnchor(g,anchor);
    // Ledge finish takes the rope briefly across its lip; the owner
    // still moves through the full capsule collision solver.
    float hit;Vec3 n;
    const bool attached=g.window?infectionGrappleWindowClear(g):g.target?held:g.ledge?std::fabs(groundHeightAt(g.landing.x,g.landing.z,.35f,g.landing.y+.1f,.05f)-g.landing.y)<.25f:
        rayBallistic(g.anchor+g.normal*.08f,g.normal*-1.f,.4f,hit,n);
    if(!attached||length(anchor-(at+Vec3(0,1.25f,0)))>INFECTION_GRAPPLE_RANGE+5)return true;
    // The authored approach point sits outside the wall. Tracing
    // straight to a window header/roof lip cuts through that wall
    // and used to cancel valid climbs halfway through.
    if(g.window||(g.ledge&&at.y>=g.landing.y-.1f))return false;
    const Vec3 sight=g.ledge?g.anchor+g.normal*.62f+Vec3(0,1.73f,0):anchor;
    const Vec3 line=sight-(at+Vec3(0,1.25f,0));const float distance=length(line);
    return distance>.3f&&rayBallistic(at+Vec3(0,1.25f,0),line/distance,std::max(0.f,distance-.25f),hit,n);
}

// Where the rope is taking this body at the moment.
Vec3 Game::infectionGrappleGoal(const InfectionGrapple& g,const Vec3& anchor,const InfectionRopeBody& b) const {
    if(g.window)return b.phase==0?g.entry:b.phase==1?g.exit:g.landing;
    if(g.ledge)return b.phase>0?g.landing+Vec3(0,.18f,0):g.anchor+g.normal*.62f+Vec3(0,.48f,0);
    if(g.target) {
        const auto* human=net.findById(g.target);
        const float height=(human&&human->presentation.flags&WP_CROUCH)?1.25f:1.8f;
        const Vec3 feet=anchor-Vec3(0,std::min(g.targetHeight,height-.36f),0);
        Vec3 away=b.pos-feet;away.y=0;
        if(length2(away)<.0001f)away=g.normal;
        return feet+normalize(away)*1.05f+Vec3(0,.03f,0);
    }
    if(g.normal.y>.65f)return anchor+Vec3(0,.15f,0);
    return anchor+g.normal*.5f-Vec3(0,1.25f,0);
}

int Game::infectionGrappleStep(const InfectionGrapple& g,const Vec3& anchor,int pane,const Vec3& wish,float dt,InfectionRopeBody& b) const {
    if(g.ledge&&b.phase==0&&b.pos.y>=g.landing.y+.16f&&length2(b.pos-infectionGrappleGoal(g,anchor,b))<.5f*.5f)b.phase=1;
    if(g.window) {
        if(b.phase==0&&length2(b.pos-g.entry)<.45f*.45f&&b.pos.y>=g.entry.y-.04f)b.phase=1;
        if(b.phase==1&&length2(b.pos-g.exit)<.28f*.28f)b.phase=2;
        if(g.frame||b.phase>0||length2(b.pos-g.entry)<4.f)b.crouched=true;
    }
    const bool crest=g.ledge&&b.phase>0;
    const Vec3 target=infectionGrappleGoal(g,anchor,b);
    const bool tucked=g.window&&b.crouched;
    const float hull=tucked?1.15f:1.8f,radius=tucked?.30f:.36f;
    const Vec3 delta=target-b.pos;const float distance=length(delta);
    if(distance<(g.window?.16f:.25f)&&(!g.window||b.phase==2)&&(!g.ledge||crest))return IRS_ARRIVED;
    const Vec3 direction=delta/std::max(.001f,distance);
    const Vec3 tangent=wish-direction*dot(wish,direction);
    const float boost=(g.frame?INFECTION_FRAME_SPEED:1.f)*(pvpm.infectionHourOn()?INFECTION_HOUR_SPEED:1.f);
    const float cruise=(g.frame?14.f:g.window?10.f:g.target?20.f:14.f)*INFECTION_GRAPPLE_SPEED*boost;
    // Damped pursuit removes inherited sideways orbiting. Steering tapers
    // near the destination so roofs, windows and moving prey converge.
    const float speed=std::min(cruise,distance*14.f*boost);
    const float steering=(g.window||crest?0.f:9.f)*smoothstepf(1.f,4.f,distance);
    const Vec3 desired=direction*speed+tangent*steering;
    b.vel=lerp(b.vel,desired,1-std::exp(-dt*30.f*boost));
    const float speed3=length(b.vel),limit=(g.target?22.f:18.f)*INFECTION_GRAPPLE_SPEED*boost;
    if(speed3>limit)b.vel*=limit/speed3;
    // Never leap past a waypoint in a slow frame and then orbit back.
    const float closing=dot(b.vel,direction)*dt;
    if(closing>distance)b.vel-=direction*((closing-distance)/std::max(.00001f,dt));
    const Vec3 before=b.pos;
    Vec3 horizontal(b.vel.x*dt,0,b.vel.z*dt);
    moveCircle(b.pos,radius,horizontal,hull,.03f,pane);clampToWorld(b.pos);
    if(dt>0){if(std::fabs(b.pos.x-before.x)<std::fabs(horizontal.x)-.00001f)b.vel.x=0;if(std::fabs(b.pos.z-before.z)<std::fabs(horizontal.z)-.00001f)b.vel.z=0;}
    float y=b.pos.y+b.vel.y*dt;
    if(b.vel.y>0){const float ceiling=ceilingHeightAt(b.pos.x,b.pos.z,radius,b.pos.y+.02f,pane);if(y+hull>ceiling){y=std::max(b.pos.y,ceiling-hull);b.vel.y=0;}}
    const float floor=groundHeightAt(b.pos.x,b.pos.z,radius,b.pos.y,.03f,pane);
    if(y<=floor&&b.vel.y<=0){y=floor;b.vel.y=0;b.ground=true;}else b.ground=false;
    b.pos.y=y;
    b.stall=length2(b.pos-before)<dt*dt*.04f?b.stall+dt:0;
    if(b.stall>.55f)return IRS_STALLED;
    return crest&&length2(b.pos-g.landing)<.30f*.30f?IRS_CRESTED:IRS_FLYING;
}

bool Game::infectionGrappleMove(float elapsed,const Vec3& wish) {
    const int id=pvpLocalId();
    if(!infectionGrappleActive(id)) {
        // Cut by the host in mid-flight: stop as on arrival instead of being flung on at rope speed.
        const auto* cut=pvpm.find(id);
        if(cut&&cut->alive&&cut->infection.kind==INFECTION_KNIGHTMARE&&cut->infection.grapple.life==cut->life&&
           infectionGrappleApplied>0&&infectionGrappleApplied==cut->infection.grapple.serial&&infectionGrappleReleased!=infectionGrappleApplied) {
            infectionGrappleReleased=infectionGrappleApplied;infectionGrappleArrive(wish);
        }
        return false;
    }
    const auto* p=pvpm.find(id);const auto& g=p->infection.grapple;
    if(infectionGrappleReleased==g.serial)return false;
    // Pull toward the latest owner position. The interpolated render position
    // intentionally trails movement and can release a chasing rope too early.
    Vec3 anchor;if(!infectionGrappleAnchor(g,anchor)){infectionGrappleInput(true);return false;}
    if(actPressed(ACT_JUMP)||player.rootT>0||trav.onLadder>=0){infectionGrappleInput(true);return false;}
    Vec3 grip;
    if(g.clinging){
        if(length2(player.pos-g.clingPos)>1.2f*1.2f||!infectionGrappleClingPoint(g,g.clingPos,grip)){infectionGrappleInput(true);return false;}
        player.pos=g.clingPos;player.vel={};player.onGround=false;player.walking=player.sprinting=false;
        player.camBob*=std::exp(-elapsed*10);player.camStep*=std::exp(-elapsed*14);return true;
    }
    if(infectionGrappleApplied!=g.serial) {
        infectionGrappleApplied=g.serial;infectionGrappleStall=0;infectionGrappleWindowPhase=0;
        if(!g.target&&anchor.y>player.pos.y+2.f)player.vel.y=std::max(player.vel.y,7.f);
        player.onGround=false;player.mantleT=player.slideT=0;
        player.crouched=false;player.shake=std::max(player.shake,.07f);
    }
    if(pvpm.t<g.at+INFECTION_GRAPPLE_LAUNCH)return true;
    const int steps=clampInt(int(std::ceil(std::max(0.f,elapsed)*(g.frame?960:120))),1,g.frame?192:24);const float dt=std::min(elapsed,.2f)/steps;
    const int pane=g.window?infectionGrappleWindowPane(g):-1;
    InfectionRopeBody body{player.pos,player.vel,player.onGround,player.crouched,infectionGrappleWindowPhase,infectionGrappleStall};
    for(int i=0;i<steps;++i) {
        // Stop at the real wall locally while its host acknowledgement arrives.
        // The server checks the same capsule and surface before accepting it.
        if(g.clingAt==0&&actDown(ACT_GRENADE)&&infectionGrappleClingPoint(g,player.pos,grip)){
            infectionGrappleClingPreview=g.serial;player.vel={};player.onGround=false;break;
        }
        const int result=infectionGrappleStep(g,anchor,pane,wish,dt,body);
        player.pos=body.pos;player.vel=body.vel;player.onGround=body.ground;player.crouched=body.crouched;
        infectionGrappleWindowPhase=body.phase;infectionGrappleStall=body.stall;
        if(result==IRS_FLYING)continue;
        infectionGrappleInput(true);if(result!=IRS_STALLED)infectionGrappleArrive(wish);
        break;
    }
    player.sprinting=player.walking=false;player.camBob*=std::exp(-elapsed*10);player.camStep*=std::exp(-elapsed*14);
    return true;
}

void Game::infectionGrappleDraw() {
    if(!infectionOn()||pvpm.over)return;
    MeshBuilder cable;
    for(const auto& p:pvpm.pl)if(infectionGrappleActive(p.id)) {
        if(!net.findById(p.id)&&p.id<matchset::BOT_ID_BASE)continue;
        Vec3 start=p.id==pvpLocalId()?cameraPos()+cameraRight()*.18f-cameraUp()*.24f:infectionSeenBody(p.id)+Vec3(0,1.5f,0);
        if(p.id!=pvpLocalId()){
            const auto actor=remoteAnimations.find(p.id);
            if(actor!=remoteAnimations.end())extractionGrappleHand(actor->second,gameTime,start);
        }
        const auto& g=p.infection.grapple;const float age=pvpm.t-g.at;
        Vec3 anchor;if(!infectionGrappleAnchor(g,anchor,true))continue;
        Vec3 end=lerp(start,anchor,clampf(age/INFECTION_GRAPPLE_LAUNCH,0,1));
        if(length2(start-cameraPos())>infectionDrawDistance()*infectionDrawDistance()&&p.id!=pvpLocalId())continue;
        const float slack=.12f*(1-clampf(age/.2f,0,1));
        for(int i=0;i<16;++i){float a=i/16.f,b=(i+1)/16.f;Vec3 from=lerp(start,end,a)-Vec3(0,std::sin(a*PI)*slack,0),to=lerp(start,end,b)-Vec3(0,std::sin(b*PI)*slack,0);Vec3 side=normalize(cross(to-from,cameraPos()-from))*.014f;
            cable.addQuad(from-side,from+side,to+side,to-side,{0,1,0},{0,0},{1,0},{1,1},{0,1},{.24f,.22f,.22f});}
        cable.addSphere(end,Vec3(.045f),{.40f,.11f,.08f},8,6);
    }
    if(cable.vertices.empty())return;
    static Mesh mesh;mesh.upload(cable.vertices,cable.indices);
    sceneShader.set1i("uUseTex",0);sceneShader.set1i("uUseNormal",0);sceneShader.set1i("uUseRough",0);sceneShader.set1f("uEmissive",.12f);sceneShader.set3f("uBaseColor",1,1,1);sceneShader.setMat4("uModel",Mat4::identity());mesh.draw();sceneShader.set1f("uEmissive",0);
}

void Game::infectionGrappleHud() {
    infectionHookPreviewHud();
    infectionFrameHud();
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!p||!p->alive||pvpm.over)return;
    if(p->team==INFECTION_SURVIVOR) {
        for(const auto& enemy:pvpm.pl)if(infectionGrappleActive(enemy.id)&&enemy.infection.grapple.target==p->id) {
            const float u=hud720((float)width,(float)height);
            hud.centered(fontSmall,width*.5f,height*.68f,.46f*u,{1,.15f,.1f,1},"KNIGHTMARE TETHERED TO YOU");
            hud.centered(fontSmall,width*.5f,height*.725f,.3f*u,{1,.65f,.6f,1},"BREAK LINE OF SIGHT / KEEP MOVING");break;
        }
        return;
    }
    if(p->infection.kind!=INFECTION_KNIGHTMARE)return;
    const float u=hud720((float)width,(float)height),remaining=std::max(0.f,p->infection.grapple.ready-pvpm.t);
    const float x=width*.5f-80*u,y=height*.77f;
    hud.rect(x,y,160*u,4*u,{.13f,.025f,.025f,.9f});hud.rect(x,y,160*u*(1-clampf(remaining/INFECTION_GRAPPLE_RECHARGE,0,1)),4*u,{.9f,.12f,.08f,1});
    const auto& g=p->infection.grapple;
    const std::string key=keyName(g_set.key[ACT_GRENADE]),jump=keyName(g_set.key[ACT_JUMP]);
    if(infectionGrappleActive(p->id)){
        std::string status=g.frame?"FRAME BREACH / 4X SPEED":g.window?"WINDOW VAULT":g.target?"PREY TETHER":"SWING / HOLD "+key+" AT WALL TO CLING";
        if(g.clinging){
            const float left=std::max(0.f,g.until-pvpm.t);
            status="WALL CLING / "+std::to_string(int(std::ceil(left)))+"s / RELEASE "+key+" TO GRAPPLE / "+jump+" DROP";
            hud.rect(x,y-8*u,160*u*clampf(left/INFECTION_CLING_SECONDS,0,1),4*u,{.8f,.55f,.9f,1});
        }
        hud.centered(fontSmall,width*.5f,y+10*u,.30f*u,{1,.5f,.4f,1},status);
        if(g.armored&&!g.clinging)hud.centered(fontSmall,width*.5f,y-25*u,.31f*u,{.65f,.8f,1,1},"SWING ARMOR / 30% LESS BULLET DAMAGE");
    }
    if(p->infection.ambushUntil>pvpm.t){
        const float left=p->infection.ambushUntil-pvpm.t;
        hud.rect(x,y-8*u,160*u*clampf(left/INFECTION_AMBUSH_SECONDS,0,1),4*u,{1,.16f,.1f,1});
        hud.centered(fontSmall,width*.5f,y-25*u,.32f*u,{1,.35f,.2f,1},"AMBUSH / NEXT CLAW 60 / RECHARGE -1s");
    }
    if(infectionFrameControl.queuedUntil>gameTime)
        hud.centered(fontSmall,width*.5f,y+27*u,.30f*u,{1,.6f,.4f,1},infectionFrameControl.queuedFrame?"FRAME BREACH QUEUED":"GRAPPLE QUEUED");
}
