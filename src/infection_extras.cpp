#include "game.h"
#include "hud_layout.h"
#include "train_layout.h"
#include <algorithm>
#include <cmath>
#include <sstream>

// Shared parts of the Swapper, Leash, Music Box, camping and last-survivor rules:
// the per-tick driver, aiming, standing room, host relocation and the G input.
namespace {
bool living(const PvpPlayer* p){return p&&p->present&&p->connected&&p->alive&&p->health>0;}
bool casts(const PvpPlayer* p){
    return living(p)&&p->team==INFECTION_INFECTED&&(p->infection.kind==INFECTION_SWAPPER||p->infection.kind==INFECTION_LEASH);
}
float paranoiaBeatAt=0; // local heartbeat pacing only
}

void Game::infectionExtrasUpdate(float dt){
    if(!infectionOn()||infectionExtrasEpoch!=pvpm.epoch){
        infectionExtrasEpoch=infectionOn()?pvpm.epoch:-1;
        infectionCast={};infectionChainOwner=infectionChainPellets=0;infectionBoxSentAt=-10;
        infectionWarpApplied.clear();infectionWarpPending.clear();infectionCampAnchor.clear();
        infectionChainTrail.clear();infectionExtrasSeen.clear();infectionHeartSeen.clear();infectionBellSendAt=0;infectionMutedAt=-10;
        infectionCampNotice=0;infectionWasParanoid=false;infectionPhantomUntil=0;paranoiaBeatAt=0;
    }
    if(!infectionOn())return;
    const bool active=pvpm.infection.phase==INFECTION_ACTIVE&&!pvpm.over;
    if(!active){infectionCampNotice=0;infectionWasParanoid=false;infectionPhantomUntil=0;}
    if(net.isHost()){
        // Acknowledgements first, so a relocated owner is released this tick.
        for(auto i=net.evModeIn.begin();i!=net.evModeIn.end();){
            if(i->line.rfind("MI IWA ",0)!=0){++i;continue;}
            std::istringstream in(i->line.substr(7));int epoch,life,serial;uint32_t sequence;std::string extra;
            if(in>>epoch>>life>>serial>>sequence&&!(in>>extra))infectionWarpAck(i->player,epoch,life,serial,sequence);
            i=net.evModeIn.erase(i);
        }
        // These check the phase themselves: a finished round must still release its chains and wind-ups.
        infectionCampUpdate();
        infectionSwapUpdate();
        infectionLeashUpdate(dt);
        infectionBoxUpdate();
        infectionSurvivalUpdate(dt);
        if(active){
            infectionBotAbilities();
            // The last survivor's flares recharge: a burnt-out one gives its charge back.
            bool changed=false;
            for(auto& p:pvpm.pl)if(pvpm.infectionBoosted(p.id)){
                auto& gear=p.infection;int kept=0;
                for(int i=0;i<gear.flaresUsed;++i)if(gear.flares[i].ends()>pvpm.t)gear.flares[kept++]=gear.flares[i];
                if(kept!=gear.flaresUsed){gear.flaresUsed=kept;changed=true;}
            }
            if(changed)infectionBroadcastState();
        }
    }
    infectionWarpUpdate();

    const auto* local=pvpm.find(pvpLocalId());
    auto& f=infectionCast;
    const int life=local?local->life:0;
    if(f.epoch!=pvpm.epoch||f.life!=life){f={};f.epoch=pvpm.epoch;f.life=life;}
    if(!active||!casts(local)){f.waiting=false;f.preview=0;return;}
    const bool swapper=local->infection.kind==INFECTION_SWAPPER;
    if(f.waiting&&((swapper?local->infection.swap.request:local->infection.leash.request)>=f.request||gameTime-f.sentAt>1.5f))f.waiting=false;
    if(gameTime>=f.scanAt){
        f.scanAt=gameTime+.08f;
        f.preview=infectionAimedHuman(local->id,player.yaw,player.pitch,swapper?INFECTION_SWAP_RANGE:INFECTION_LEASH_RANGE);
    }
}

void Game::infectionCampUpdate(){
    if(!net.isHost()||!infectionOn())return;
    const bool active=pvpm.infection.phase==INFECTION_ACTIVE&&!pvpm.over;
    for(auto it=infectionCampAnchor.begin();it!=infectionCampAnchor.end();){
        const auto* p=pvpm.find(it->first);
        if(!living(p)||p->team!=INFECTION_SURVIVOR)it=infectionCampAnchor.erase(it);else ++it;
    }
    for(auto& p:pvpm.pl){
        if(!active||!living(&p)||p.team!=INFECTION_SURVIVOR||pvpm.infectionBoosted(p.id)){
            p.infection.campSince=-1;infectionCampAnchor.erase(p.id);continue;
        }
        const Vec3 at=infectionHostBody(p.id);
        const auto anchor=infectionCampAnchor.find(p.id);
        // A respawn clears campSince, so a new life never inherits the old circle.
        bool left=anchor==infectionCampAnchor.end()||p.infection.campSince<0;
        if(!left){
            const Vec3 d=at-anchor->second;
            left=d.x*d.x+d.z*d.z>INFECTION_CAMP_RADIUS*INFECTION_CAMP_RADIUS||std::fabs(d.y)>4.f;
        }
        if(left){infectionCampAnchor[p.id]=at;p.infection.campSince=pvpm.t;}
    }
}

bool Game::infectionCampLights(int id) const {
    return infectionOn()&&(pvpm.infection.extras&IXR_CAMP_LIGHTS)&&pvpm.infectionCampTime(id)>=INFECTION_CAMP_START;
}

// Paranoia exists only on the screen of the one who has it. Nothing below reaches the match rules.
bool Game::infectionParanoia() const {
    const auto* me=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    return living(me)&&me->team==INFECTION_SURVIVOR&&!pvpm.over&&pvpm.infection.phase==INFECTION_ACTIVE&&pvpm.t<infectionPhantomUntil;
}

bool Game::infectionPhantom(int id) const {
    if(id==pvpLocalId()||!infectionParanoia())return false;
    const auto* p=pvpm.find(id);
    return p&&p->present&&(p->team==INFECTION_SURVIVOR||infectionShapeHuman(id));
}

// A teammate borrows the form of an infected who is really in this match, so an
// unfamiliar monster never gives it away. plain: forms without a pose of their own.
int Game::infectionPhantomKind(int id,bool plain) const {
    int kinds[INFECTION_CLASS_COUNT],count=0;
    for(const auto& p:pvpm.pl)if(p.present&&p.connected&&p.team==INFECTION_INFECTED&&!infectionShapeHuman(p.id)){
        const int kind=p.infection.kind;
        const bool simple=kind==INFECTION_RUNNER||kind==INFECTION_SPITTER||kind==INFECTION_BRUTE;
        if((simple||(!plain&&(kind==INFECTION_SCREAMER||kind==INFECTION_TELEPORTER||kind==INFECTION_SWAPPER||kind==INFECTION_LEASH)))&&
           std::find(kinds,kinds+count,kind)==kinds+count)kinds[count++]=kind;
    }
    if(!count)return INFECTION_RUNNER;
    std::sort(kinds,kinds+count); // the same body for the whole ten seconds
    return kinds[unsigned(id*7+pvpm.epoch)%unsigned(count)];
}

// Shooting a phantom looks and sounds like shooting an infected. No damage is ever sent.
bool Game::infectionPhantomShot(const Vec3& ro,const Vec3& dir,float reach,Vec3& end) {
    if(!infectionParanoia())return false;
    float best=reach;bool head=false,hit=false;
    for(const auto& p:net.players())if(!p.local&&p.alive&&infectionPhantom(p.id)){
        float t=0;bool h=false;
        if(rayPeer(p,{p.rx,p.ry,p.rz},p.rYaw,ro,dir,best,t,h)&&t>.05f){best=t;head=h;hit=true;}
    }
    for(const auto& e:enemies)if(e.pvpBotId&&e.alive&&infectionPhantom(e.pvpBotId)){
        const AABB body{e.pos+Vec3(-.38f,0,-.38f),e.pos+Vec3(.38f,1.55f,.38f)},crown{e.pos+Vec3(-.2f,1.55f,-.2f),e.pos+Vec3(.2f,1.94f,.2f)};
        float a=0,b=0;
        if(rayAABB(ro,dir,body,a,b)&&a>.05f&&a<best){best=a;head=false;hit=true;}
        if(rayAABB(ro,dir,crown,a,b)&&a>.05f&&a<best){best=a;head=true;hit=true;}
    }
    if(!hit)return false;
    end=ro+dir*best;
    addImpact(end,-dir,true);
    hudFxHitmarker(head,false);
    if(gameTime-hfx.lastHitSnd>.045f){hfx.lastHitSnd=gameTime;hudFxHitConfirm(head,false,false);}
    return true;
}

bool Game::infectionPhantomBot(const Enemy& e,Enemy& view) const {
    if(!e.pvpBotId||e.zombie||!infectionPhantom(e.pvpBotId))return false;
    // Drawing only, and no state of its own: the stride and speed come from the real bot.
    view=e;view.zombie=true;view.creature=infectionClassDef(infectionPhantomKind(e.pvpBotId,true)).creature;if(view.creature<0)view.creature=XC_HUNTER;view.operatorWeapon=view.operatorId=-1;view.faceId=0;view.scale=.92f;
    view.knightmareForm=view.flightForm=false;
    view.animReach=smoothstepf(.08f,2.5f,std::max(0.f,e.animSpd));view.walkPhase=e.animPhase;
    view.animHitS=clampf(e.hitFlash/.18f,0,1);view.animAim=view.animLean=view.animLeanF=0;view.animCrouch=.08f;
    view.tele=view.atkT=view.chargeT=0;view.atkKind=0;view.exRecover=view.exRecoverMax=0;
    return true;
}

Vec3 Game::infectionSeenBody(int id) const {
    if(id==pvpLocalId())return player.pos;
    if(infectionHeartActor(id)){float heading;return infectionHeartFeet(pvpm.find(id-INFECTION_HEART_ID)->infection.heart,heading);}
    if(const auto* n=net.findById(id))return {n->rx,n->ry,n->rz};
    const Enemy* body=nullptr;
    for(const auto& e:enemies)if(e.pvpBotId==id&&(!body||e.alive))body=&e;
    if(body)return body->pos;
    const auto* p=pvpm.find(id);return p?p->pos:Vec3();
}

Vec3 Game::infectionHostBody(int id) const {
    if(id==pvpLocalId())return player.pos;
    const auto* p=pvpm.find(id);return p?p->pos:Vec3();
}

int Game::infectionAimedHuman(int id,float yaw,float pitch,float range) const {
    const auto* actor=pvpm.find(id);
    if(!infectionOn()||!living(actor)||actor->team!=INFECTION_INFECTED)return 0;
    // The host judges accepted positions; a client previews what it sees.
    auto body=[&](int who){return net.isHost()?infectionHostBody(who):infectionSeenBody(who);};
    const Vec3 eye=body(id)+Vec3(0,1.5f,0);
    const Vec3 aim(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
    int best=0;float score=1e10f;
    for(const auto& p:pvpm.pl)if(living(&p)&&p.team==INFECTION_SURVIVOR){
        const Vec3 feet=body(p.id);
        const auto* owner=net.findById(p.id);
        const bool low=p.id==pvpLocalId()?player.crouched:owner&&(owner->presentation.flags&WP_CROUCH);
        const float top=low?1.15f:1.65f;
        for(float y:{.45f,(top+.45f)*.5f,top}){
            const Vec3 delta=feet+Vec3(0,y,0)-eye;
            const float distance=length(delta),along=dot(delta,aim);
            if(along<=.15f||distance<.01f||distance>range)continue;
            const float miss=length(delta-aim*along),radius=.40f+along*.004f;
            if(miss>radius)continue;
            float hit=0;Vec3 normal;
            if(rayBallistic(eye,delta/distance,std::max(0.f,distance-.12f),hit,normal))continue;
            const float candidate=miss/radius+distance*.00001f;
            if(candidate<score){score=candidate;best=p.id;}
        }
    }
    if(const int decoy=infectionAimedDecoy(eye,aim,range,score))best=decoy;
    return best;
}

bool Game::infectionStandingRoom(const Vec3& from,Vec3& at) const {
    auto fits=[&](Vec3& spot){
        const float floor=groundHeightAt(spot.x,spot.z,.34f,spot.y+.05f,.45f);
        if(spot.y-floor>.65f)return false; // a jump or a fall in progress is not a place to arrive
        spot.y=floor;
        Vec3 bounded=spot;clampToWorld(bounded);
        if(length2(bounded-spot)>.0001f||trav.deepAt(spot.x,spot.z,spot.y))return false;
        for(const auto& kill:trav.kills)if(kill.box.contains(spot+Vec3(0,.05f,0)))return false;
        if(mapIndex==trainMapId()&&(spot.y<1.1f||std::fabs(spot.x)>7.6f||spot.z<TrainLayout::front||spot.z>TrainLayout::rear))return false;
        return !circleBlocked(spot.x,spot.z,spot.y,.34f,1.8f,0)&&ceilingHeightAt(spot.x,spot.z,.34f,spot.y+.05f)-spot.y>=1.82f;
    };
    Vec3 exact=at;
    if(fits(exact)){at=exact;return true;}
    // Small nudges off a wall or ledge, trying the side towards `from` first.
    const Vec3 toward(from.x-at.x,0,from.z-at.z);
    const float base=length2(toward)>.0001f?std::atan2(toward.x,toward.z):0.f;
    for(float reach:{.3f,.6f})for(int i=0;i<8;++i){
        const float angle=base+(i&1?1.f:-1.f)*((i+1)/2)*PI*.25f;
        Vec3 spot=at+Vec3(std::sin(angle),0,std::cos(angle))*reach;
        if(!fits(spot))continue;
        const Vec3 chest=at+Vec3(0,1.f,0),delta=spot+Vec3(0,1.f,0)-chest;
        const float span=length(delta);float hit=0;Vec3 normal;
        if(span>.01f&&rayBallistic(chest,delta/span,span,hit,normal))continue; // not through a thin wall
        at=spot;return true;
    }
    return false;
}

void Game::infectionRelocateBody(int id,const Vec3& pos){
    auto* p=pvpm.find(id);
    if(!p)return;
    p->pos=pos;
    if(id==pvpLocalId()&&p->life==pvpAppliedLife)player.pos=pos;
    if(const auto* peer=net.findById(id))net.relocatePlayer(id,pos,id==pvpLocalId()?player.yaw:peer->yaw);
    for(auto& e:enemies)if(e.pvpBotId==id&&e.alive){
        e.pos=e.animPos=e.stuckRef=pos;e.vel={};e.launch=rpg::Launch();e.path.clear();e.pathIdx=0;
    }
}

void Game::infectionWarp(PvpPlayer& p,const Vec3& pos){
    if(!net.isHost()||!infectionOn())return;
    auto& w=p.infection.warp;
    ++w.serial;w.life=p.life;w.at=pvpm.t;w.pos=pos;
    infectionRelocateBody(p.id,pos);
    // A remote owner keeps reporting its old position until it has moved: hold it.
    if(p.id!=pvpLocalId()&&net.findById(p.id))infectionWarpPending[p.id]=w.serial;
    infectionWarpUpdate();
}

void Game::infectionWarpUpdate(){
    if(!infectionOn())return;
    for(auto& p:pvpm.pl){
        const auto& w=p.infection.warp;
        if(w.serial<=infectionWarpApplied[p.id]||w.life!=p.life||!p.alive)continue;
        if(p.id==pvpLocalId()){
            if(pvpAppliedLife!=p.life)continue; // never acknowledge an unapplied respawn grant
            // Same view direction, no carried momentum: arrival can never be a fall.
            player.pos=w.pos;player.vel={};player.launch={};player.onGround=true;
            player.mantleT=player.slideT=0;trav.onLadder=-1;nightCity.vaultTime=0;
            meleeTimer=infectionAttackCharge=0;infectionLunge=false;katanaDashT=0;
            actQueue=ActionQueue();lungeLeft=lungeT=0;
            p.pos=player.pos;net.relocatePlayer(p.id,player.pos,player.yaw);netPushLocal();
            if(!net.isHost())net.sendModeInput("MI IWA "+std::to_string(pvpm.epoch)+" "+std::to_string(p.life)+" "+
                std::to_string(w.serial)+" "+std::to_string(net.localMoveSequence()));
        }else if(!net.isHost()){
            const auto* peer=net.findById(p.id);
            if(peer&&pvpm.t-w.at<1.f){p.pos=w.pos;net.relocatePlayer(p.id,w.pos,peer->yaw);}
        }
        infectionWarpApplied[p.id]=w.serial;
    }
}

bool Game::infectionWarpPoseAllowed(int id) const {
    if(!infectionOn())return true;
    const auto* p=pvpm.find(id);const auto i=infectionWarpPending.find(id);
    // Death, a new life or a later warp all retire an unanswered barrier.
    return !p||!p->alive||p->infection.warp.life!=p->life||i==infectionWarpPending.end()||i->second!=p->infection.warp.serial;
}

bool Game::infectionWarpAck(int id,int epoch,int life,int serial,uint32_t sequence){
    if(!net.isHost()||!infectionOn()||epoch!=pvpm.epoch)return false;
    auto* p=pvpm.find(id);auto* peer=net.findById(id);
    if(!p||!peer||!p->connected||!p->alive||p->life!=life||p->infection.warp.life!=life||serial<=0||serial!=p->infection.warp.serial)return false;
    const auto pending=infectionWarpPending.find(id);
    if(pending==infectionWarpPending.end()||pending->second!=serial)return false;
    // All owner poses from before the move have a sequence at or below this barrier.
    if(int32_t(sequence-peer->moveSeq)<0)return false;
    peer->moveSeq=sequence;infectionWarpPending.erase(pending);return true;
}

void Game::infectionCastInput(){
    const auto* p=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!casts(p)||!infectionCanFight()||state!=ST_PLAY||wpnMenuOpen||showScores||msUi.open)return;
    auto& f=infectionCast;
    if(f.epoch!=pvpm.epoch||f.life!=p->life){f={};f.epoch=pvpm.epoch;f.life=p->life;}
    if((f.waiting&&gameTime-f.sentAt<1.2f)||gameTime-f.sentAt<.2f)return;
    const bool swapper=p->infection.kind==INFECTION_SWAPPER;
    f.request=std::max(f.request,swapper?p->infection.swap.request:p->infection.leash.request)+1;
    f.waiting=true;f.sentAt=gameTime;f.feedbackUntil=gameTime+1.8f;
    const int yaw=int(std::lround(std::remainder(player.yaw,2*PI)*1000)),pitch=int(std::lround(clampf(player.pitch,-1.52f,1.52f)*1000));
    if(net.isHost()){
        if(swapper)infectionSwapAction(p->id,pvpm.epoch,p->life,yaw,pitch,f.request);
        else infectionLeashAction(p->id,pvpm.epoch,p->life,yaw,pitch,f.request);
        f.waiting=false;
    }else net.sendModeInput("MI IF "+std::to_string(pvpm.epoch)+" "+std::to_string(p->life)+(swapper?" Y ":" c ")+
        std::to_string(yaw)+" "+std::to_string(pitch)+" "+std::to_string(f.request));
}

std::string Game::infectionCastLabel(const PvpPlayer& p) const {
    const std::string key=keyName(g_set.key[ACT_GRENADE]);
    if(p.infection.kind==INFECTION_SWAPPER){
        const auto& s=p.infection.swap;const bool current=s.life==p.life;
        const int left=INFECTION_SWAP_CHARGES-(current?s.used:0);
        if(current&&s.until>pvpm.t)return "SWAPPING...";
        if(left<=0)return "SWAPS SPENT / REFILLS NEXT LIFE";
        if(s.ready>pvpm.t)return "SWAP READY IN "+std::to_string(int(std::ceil(s.ready-pvpm.t)))+"s";
        return key+" SWAP / "+std::to_string(left)+" LEFT";
    }
    const auto& l=p.infection.leash;
    if(l.life==p.life&&l.phase==ILP_HELD)return "CHAIN HOLDING";
    if(l.life==p.life&&l.phase!=ILP_NONE)return "THROWING CHAIN...";
    if(l.ready>pvpm.t)return key+" CHAIN / "+std::to_string(int(std::ceil(l.ready-pvpm.t)))+"s";
    return key+" CHAIN / READY";
}

void Game::infectionExtrasPresent(){
    if(!infectionOn()||pvpm.over)return;
    infectionSwapPresent();
    infectionLeashPresent();
    infectionBoxPresent();
    infectionSurvivalPresent();
    const int me=pvpLocalId();
    const bool tooLong=pvpm.infectionCampTime(me)>=INFECTION_CAMP_START&&(pvpm.infection.extras&IXR_CAMP_LIGHTS);
    if(!tooLong)infectionCampNotice=0;
    else if(!infectionCampNotice){
        infectionCampNotice=1;
        addFeed("YOU HAVE BEEN HERE TOO LONG / LIGHTS ARE FAILING",{1,.72f,.3f});
        audio.play(SND_ENERGY,.4f,0,.5f);audio.play(SND_HEARTBEAT,.5f,0,.85f);
    }
    // Once it starts it runs its full ten seconds, even for a camper who walks away.
    if(pvpm.infectionParanoid(me)&&pvpm.t>=infectionPhantomUntil)
        infectionPhantomUntil=pvpm.t+INFECTION_PARANOIA_SECONDS-std::fmod(pvpm.infectionCampTime(me),infectionParanoiaPeriod(pvpm.infection.extras));
    if(const auto* self=pvpm.find(me);!living(self)||self->team!=INFECTION_SURVIVOR||pvpm.infectionBoosted(me))infectionPhantomUntil=0;
    const bool paranoid=infectionParanoia();
    if(paranoid&&!infectionWasParanoid){
        addFeed("PARANOIA / TRUST NOBODY",{.78f,.6f,1});
        audio.play(SND_ENERGY,.3f,-.6f,.35f);audio.play(SND_ENERGY,.22f,.6f,.42f); // whisper from both sides
        paranoiaBeatAt=gameTime;
    }
    if(paranoid&&gameTime>=paranoiaBeatAt){paranoiaBeatAt=gameTime+.75f;audio.play(SND_HEARTBEAT,.45f,0,1.1f);}
    infectionWasParanoid=paranoid;
}

void Game::infectionExtrasDraw(){
    if(!infectionOn())return;
    infectionLeashDraw();
    infectionBoxDraw();
    infectionSurvivalDraw();
}

void Game::infectionExtrasHud(){
    infectionSurvivalHud(); // the banners stay up while dead
    const auto* local=infectionOn()?pvpm.find(pvpLocalId()):nullptr;
    if(!local||!local->alive||pvpm.over)return;
    const float u=hud720(float(width),float(height)),x=width*.5f;
    if(infectionParanoia()){
        const float pulse=.5f+.5f*std::sin(gameTime*2.6f);
        hud.rect(0,0,float(width),float(height),{.25f,.08f,.35f,(.07f+.03f*pulse)*g_set.fxScale});
        hud.centered(fontSmall,x,std::max(height*.275f,infectionBannerY+height*.03f),.46f*u,{.8f,.62f,1,1},"PARANOIA / TRUST NOBODY");
    }
    if(infectionCampLights(local->id))
        hud.centered(fontSmall,x,std::max(height*.24f,infectionBannerY),.38f*u,{1,.74f,.34f,1},"YOU HAVE BEEN HERE TOO LONG / LIGHTS ARE FAILING");
    infectionSwapHud();
    infectionLeashHud();
    infectionBoxHud();
}
