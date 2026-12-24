#include "game.h"
#include "hud_layout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

bool Game::infectionNightVisionActive() const {
    if(!infectionOn() || pvpm.over || (state!=ST_PLAY && state!=ST_PAUSE))return false;
    const auto* p=pvpm.find(pvpLocalId());
    return p && p->connected && p->alive && p->team==INFECTION_SURVIVOR &&
        p->life==pvpAppliedLife && p->infection.visionUsed && p->infection.visionUntil>pvpm.t;
}

// The landing arc of anything a player throws in this mode: flares and the Music Box.
InfectionFlare Game::infectionThrowPath(const Vec3& feet,const Vec3& velocity) const {
    InfectionFlare f;f.born=pvpm.t;f.start=feet+Vec3(0,1.25f,0);
    // Trace the entire short ballistic path once on the host. Clients replay
    // the accepted arc without per-frame projectile packets or local hits.
    Vec3 previous=f.start;
    for(int n=1;n<=150;++n) {
        const float t=n*.02f;
        Vec3 next=f.start+velocity*t-Vec3(0,4.9f*t*t,0);
        const Vec3 delta=next-previous;const float span=length(delta);
        float hit=0;Vec3 normal;
        const bool wall=span>.0001f && rayBallistic(previous,delta/span,span+.07f,hit,normal);
        const float floor=groundHeightAt(next.x,next.z,.07f,previous.y,.45f)+.09f;
        const bool ground=next.y<=floor;
        if(wall || ground || n==150) {
            f.end=wall?previous+delta/span*std::max(0.f,hit-.08f):next;
            if(!wall && ground)f.end.y=floor;
            f.flight=t;f.arc=4.9f*t*t*.25f;
            break;
        }
        previous=next;
    }
    return f;
}

bool Game::infectionUseGear(int id,int life,char action,int request) {
    if(!net.isHost() || !infectionOn() || pvpm.over || pvpm.infection.phase!=INFECTION_ACTIVE ||
        request<1 || request>1000000 || (action!='F' && action!='N' && action!='h'))return false;
    auto* p=pvpm.find(id);const auto* peer=net.findById(id);
    if(!p || !peer || !p->connected || !p->alive || p->team!=INFECTION_SURVIVOR || p->life!=life)return false;
    if(infectionMindControlled(id)||infectionCarrying(id))return false;
    auto& gear=p->infection;
    if(request<=gear.gearRequest)return false;
    gear.gearRequest=request; // Consume the sequence even when a cooldown rejects the request.
    pvpSyncT=0;
    if(pvpm.t<gear.gearReady)return false;
    if(action=='N') {
        if(infectionVisionCooldown(gear,pvpm.t)>0)return false;
        gear.visionUsed=1;gear.visionUntil=pvpm.t+INFECTION_VISION_SECONDS;
    } else {
        if(action=='F'&&gear.flaresUsed>=INFECTION_FLARES)return false;
        const float yaw=id==pvpLocalId()?player.yaw:peer->yaw;
        const float pitch=id==pvpLocalId()?player.pitch:peer->pitch;
        const Vec3 feet=id==pvpLocalId()?player.pos:p->pos;
        const Vec3 forward(-std::sin(yaw)*std::cos(pitch),std::sin(pitch),-std::cos(yaw)*std::cos(pitch));
        if(action=='h') {
            if(!infectionHeartThrow(*p,feet,forward))return false;
        } else {
            InfectionFlare f=infectionThrowPath(feet,forward*10.f+Vec3(0,3.f,0));
            f.burn=infectionConfig().flareDuration*(infectionCampLights(id)?INFECTION_CAMP_FLARE:1.f);
            gear.flares[gear.flaresUsed++]=f;
        }
    }
    gear.gearReady=pvpm.t+.65f;
    // Consumable activation is an infrequent critical event. A dropped first
    // periodic snapshot must not hide a spent charge or a three-second effect.
    if(net.active()) {
        auto snapshot=pvpm.snapshot();snapshot.seq=++pvpSnapshotSeq;snapshot.map=mapIndex;
        net.sendPvp(pvpEncodeState(snapshot),true);
    }
    return true;
}

void Game::infectionGearInput() {
    if(!infectionOn())return;
    if(infectionGearEpoch!=pvpm.epoch) {
        infectionGearEpoch=pvpm.epoch;infectionGearRequest=0;infectionGear=IGEAR_FLARE;
        infectionGearPredict=infectionVisionHeard=0;
    }
    vm.handling.context.device=clampf((infectionGearPredict-gameTime)*2,0,1);
    if(!infectionCanFight() || state!=ST_PLAY || wpnMenuOpen || showScores || msUi.open || infectionInfected(pvpLocalId()))return;
    const auto* local=pvpm.find(pvpLocalId());
    if(local->infection.visionUntil>pvpm.t && local->infection.visionUntil!=infectionVisionHeard) {
        infectionVisionHeard=local->infection.visionUntil;
        audio.play(SND_ENERGY,.36f,0,.67f);
    }
    if(pressed['Y']) { // cycle: flare, Last Light, then whatever powers are on offer
        do infectionGear=(infectionGear+1)%IGEAR_COUNT;while(!infectionGearAvailable(infectionGear));
        audio.play(SND_UI_CLICK,.35f);
    }
    // The throw-knife key (L by default) throws a flare whichever gadget is selected.
    const bool quickFlare=actPressed(ACT_THROWKNIFE);
    if(!quickFlare && infectionGear>=IGEAR_UV)return; // infectionPowersInput owns those slots
    if((!quickFlare && !actPressed(ACT_GRENADE)) || gameTime<infectionGearPredict)return;
    const bool vision=!quickFlare && infectionGear==IGEAR_VISION,heart=!quickFlare && infectionGear==IGEAR_HEART;
    const auto& gear=local->infection;
    if(heart ? !infectionGearAvailable(IGEAR_HEART)||gear.heart.live(pvpm.t) : vision ? infectionVisionCooldown(gear,pvpm.t)>0 : gear.flaresUsed>=INFECTION_FLARES) {
        audio.play(SND_UI_CLICK,.23f,0,.55f);return;
    }
    infectionGearRequest=std::max(infectionGearRequest,gear.gearRequest)+1;
    infectionWorldSend(heart?'h':vision?'N':'F',infectionGearRequest);
    infectionGearPredict=gameTime+.65f;
    audio.play(SND_UI_CLICK,.35f,0,vision?.7f:1.2f);
    if(heart)audio.play(SND_HEARTBEAT,.6f,0,1.2f);
}

void Game::infectionGearHud() {
    const auto* p=pvpm.find(pvpLocalId());
    if(!p || !p->alive || p->team!=INFECTION_SURVIVOR || pvpm.over)return;
    const auto layout=hudLayout(float(width),float(height));
    const float u=layout.ui,w=(layout[HE_GRENADE].w-7*u)*.5f,h=39*u,x=layout[HE_GRENADE].x,y=layout[HE_GRENADE].y+15*u;
    const Vec4 green(.39f,.94f,.59f,1),amber(1,.61f,.26f,1),dim(.45f,.55f,.54f,1);
    for(int i=0;i<2;++i) {
        const float left=x+i*(w+7*u);const bool selected=infectionGear==i;
        const float charge=infectionVisionCooldown(p->infection,pvpm.t);
        const int count=i?(charge<=0?1:0):INFECTION_FLARES-p->infection.flaresUsed;
        const Vec4 color=count>0?(i?green:amber):dim;
        hud.rect(left,y,w,h,{.012f,.025f,.024f,.92f});
        hud.rect(left,y,w,selected?3*u:u,selected?color:dim);
        const float ix=left+19*u,iy=y+18*u;
        if(i==0) {
            hud.rect(ix-3*u,iy-3*u,6*u,20*u,color);
            hud.rect(ix-6*u,iy-9*u,12*u,5*u,color);
            for(int j=-1;j<=1;++j)hud.rect(ix+j*7*u-u,iy-18*u+std::abs(j)*3*u,2*u,5*u,color);
        } else {
            for(int j=0;j<2;++j) {
                hud.rect(ix-12*u+j*14*u,iy-2*u,12*u,10*u,color);
                hud.rect(ix-10*u+j*14*u,iy,8*u,6*u,{.015f,.06f,.025f,1});
            }
            hud.rect(ix-2*u,iy,4*u,2*u,color);
        }
        hud.text(fontSmall,left+39*u,y+7*u,.33f*u,color,i?"LAST LIGHT":"FLARE");
        const bool active=i&&infectionNightVisionActive();
        const std::string status=active?"ACTIVE / 3s":i?(count?"READY / 3s":"CHARGING / "+std::to_string(int(std::ceil(charge)))+"s"):"x"+std::to_string(count)+" / THROW";
        hud.text(fontSmall,left+39*u,y+24*u,.27f*u,active?green:dim,status);
        if(i) {
            const float progress=clampf(1-charge/INFECTION_VISION_RECHARGE,0,1);
            const float pulse=count?.72f+.28f*std::sin(gameTime*3):1.f;
            hud.rect(left+5*u,y+h+3*u,w-10*u,5*u,{.05f,.12f,.08f,1});
            hud.rect(left+5*u,y+h+3*u,(w-10*u)*progress,5*u,{green.x,green.y,green.z,pulse});
            for(int tick=1;tick<10;++tick)hud.rect(left+5*u+(w-10*u)*tick/10.f,y+h+3*u,u,5*u,{.015f,.03f,.02f,.7f});
        }
    }
    hud.text(fontSmall,x,y-15*u,.28f*u,dim,"Y / SELECT    "+keyName(g_set.key[ACT_GRENADE])+" / USE");
    if(infectionNightVisionActive()&&!infectionMindVision()) {
        const float remaining=p->infection.visionUntil-pvpm.t;
        const float flicker=.025f+.025f*hashf(unsigned(gameTime*33));
        // Fine scan bands augment post-process sensor grain; no silhouettes or
        // through-wall targets are ever drawn by this device.
        for(float sy=0;sy<height;sy+=5*u)hud.rect(0,sy,float(width),u,{0,.04f,0,flicker});
        char timer[16];std::snprintf(timer,sizeof timer,"%.1fs",remaining);
        hud.centered(fontSmall,width*.5f,height*.78f,.38f*u,green,std::string("LAST LIGHT / ")+timer+" / SIGNAL FAILING");
        hud.rect(width*.5f-85*u,height*.82f,170*u*clampf(remaining/3.f,0,1),2*u,green);
    }
}
