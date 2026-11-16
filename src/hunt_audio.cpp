#include "game.h"
#include <algorithm>

unsigned huntAudioAdvance(const HuntState& h,int local,float healthFraction,bool visibleHunterNear,HuntAudioState& out){
    const auto* me=h.find(local);const bool hunter=h.hunter(local);
    const float stress=me&&me->status==HUNT_DOWNED?1.f:1-clampf(healthFraction,0,1);
    int remaining=0;for(const auto& p:h.players)if(p.admitted&&p.connected&&!h.hunter(p.id)&&p.status<=HUNT_DOWNED)remaining++;
    const bool participating=me&&me->admitted&&me->connected&&me->status<=HUNT_DOWNED&&h.phase!=HUNT_FINISHED;
    out.intensity=participating?clampf(.18f+(h.phase==HUNT_ESCALATION?.28f:0)+(h.phase==HUNT_EXTRACTION?.4f:0)+stress*.3f+
        (!hunter&&h.fighting()&&remaining==1?.22f:0)+(!hunter&&h.fighting()&&visibleHunterNear?.20f:0),0,1):.12f;
    if(!me)return 0;
    const float ready[]={0,hunter?h.scanUntil:0,0,0,0,me->classReady};
    const bool active[]={hunter&&h.scanUntil>h.clock,false,
        me->scoutUntil>h.clock,me->jamUntil>h.clock,me->reconUntil>h.clock,me->empUntil>h.clock,me->disorientedUntil>h.clock};
    unsigned mask=0;for(int i=0;i<7;i++)if(active[i])mask|=1u<<i;
    const bool reset=out.epoch!=h.epoch||out.local!=local||out.klass!=me->klass;
    unsigned cues=0;
    if(!reset&&participating&&me->status==HUNT_ALIVE){
        for(int i=0;i<6;i++)if(ready[i]>h.clock&&ready[i]>out.ready[i]+.01f)cues|=1u<<i;
        if(me->healCharges<out.heals&&me->classReady>out.ready[5]){cues&=~(1u<<HA_CLASS);cues|=1u<<HA_HEAL;}
        if((mask&~out.active)&((1u<<5)|(1u<<6)))cues|=1u<<HA_INTERRUPTED;
        if(out.active&~mask)cues|=1u<<HA_EXPIRED;
        if(!hunter&&me->propChangedAt>out.propChangedAt+.01f&&h.clock-me->propChangedAt<1.f)cues|=1u<<HA_DISGUISE;
    }
    out.epoch=h.epoch;out.local=local;out.klass=me->klass;out.heals=me->healCharges;out.active=mask;
    out.propChangedAt=me->propChangedAt;
    for(int i=0;i<6;i++)out.ready[i]=ready[i];
    if(reset||!participating){out.feedback=-1;out.feedbackUntil=0;}
    // The local activation acknowledgement says nothing about hidden targets or hit counts.
    if(cues&(1u<<HA_EXPIRED)){out.feedback=HA_EXPIRED;out.feedbackUntil=h.clock+1.2f;}
    for(int i=0;i<HA_COUNT;i++)if(i!=HA_EXPIRED&&(cues&(1u<<i))){out.feedback=i;out.feedbackUntil=h.clock+1.8f;}
    return cues;
}

void huntPlayAbilityCues(Audio& audio,unsigned cues,int klass){
    static const SoundId sounds[]={SND_UI,SND_UI_CLICK,SND_EX_TOXIC_LAUNCH,SND_EX_SLAM,SND_POWERUP,SND_EQUIP,SND_PICKUP_HEALTH,SND_EX_TOXIC_SPLASH,SND_UI_HOVER,SND_EQUIP};
    static const float pitches[]={1.35f,.85f,.7f,.72f,.8f,1.f,1.f,.8f,.65f,.72f};
    for(int i=0;i<HA_COUNT;i++)if(cues&(1u<<i)){
        SoundId sound=sounds[i];float pitch=pitches[i];
        if(i==HA_CLASS){static const SoundId classSounds[]={SND_UI,SND_BOLT,SND_PICKUP_HEALTH,SND_EX_TOXIC_LAUNCH,SND_EQUIP,SND_EX_ROTORS};sound=classSounds[std::max(0,std::min(HUNT_CLASS_COUNT-1,klass))];pitch=.85f+.07f*clampf((float)klass,0,5);}
        audio.play(sound,i==HA_EXPIRED?.22f:.34f,0,pitch);
    }
}

void Game::huntAudioUpdate(float dt){
    if(!huntOn()||!std::isfinite(dt)||dt<=0)return;
    const int local=gunshipLocalId();const auto* me=hunt.find(local);
    const bool hunter=hunt.hunter(local);
    const int mode=hunt.phase==HUNT_EXTRACTION?MUSIC_EVACUATION:hunt.phase==HUNT_ESCALATION?MUSIC_CONTAINMENT:hunt.phase==HUNT_ACTIVE?MUSIC_THREAT:MUSIC_EXPLORATION;
    audio.setMusicMode(hunt.phase==HUNT_FINISHED?MUSIC_CALM:mode);
    // Client hidden poses are deliberately zeroed. Never derive proximity audio
    // from those placeholders, including on a stale visibility snapshot.
    auto observed=[&](int id){const auto* peer=net.findById(id);return (!net.active()||net.isHost()||(peer&&peer->huntVisible&&netSnapshotAge(peer->huntSeen)<=.6f))&&huntCanObserve(local,id);};
    const auto* enemy=hunt.find(hunt.hunterId);
    const bool visibleHunterNearby=!hunter&&enemy&&hunt.live(enemy->id)&&observed(enemy->id)&&length(enemy->pos-player.pos)<24;
    unsigned cues=huntAudioAdvance(hunt,local,player.health/std::max(1.f,huntMaxHealth(local)),visibleHunterNearby,huntWorld.audio);
    huntPlayAbilityCues(audio,cues,me?me->klass:0);audio.setMusicIntensity(huntWorld.audio.intensity);
    if(huntWorld.audioPhase!=hunt.phase){
        huntWorld.audioPhase=hunt.phase;
        if(hunt.phase==HUNT_ACTIVE)audio.play(SND_EX_SLAM,.45f,0,.8f);
        else if(hunt.phase==HUNT_ESCALATION)audio.play(SND_WAVE_START,.40f,0,.7f);
        else if(hunt.phase==HUNT_EXTRACTION)audio.play(SND_POWERUP,.55f,0,.7f);
        else if(hunt.phase==HUNT_FINISHED)audio.play(SND_WAVE_CLEAR,.5f,0,.9f);
    }
    huntWorld.heartbeat-=dt;
    if(me&&me->status==HUNT_DOWNED&&huntWorld.heartbeat<=0){huntWorld.heartbeat=.85f;audio.play(SND_HEARTBEAT,.45f,0,.9f);}
    huntWorld.ambient-=dt;
    if(hunt.fighting()&&huntWorld.ambient<=0){huntWorld.ambient=17.f+hashf((unsigned)hunt.epoch+(unsigned)hunt.clock)*11.f;audio.play(SND_EX_AMBIENCE,.10f,0,.82f);}
    huntWorld.footstep-=dt;
    if(visibleHunterNearby&&enemy->moving&&huntWorld.footstep<=0){
        huntWorld.footstep=.62f;audio.playAt(SND_STEP_METAL,enemy->pos,cameraPos(),cameraRight(),.65f,.69f);
    }
    const int rotorBeat=(int)(hunt.clock*1.25f);
    if(huntWorld.audioEvent!=rotorBeat){
        huntWorld.audioEvent=rotorBeat;const HuntPlayer* drone=nullptr;float distance=18;
        for(const auto& p:hunt.players)if(hunt.live(p.id)&&p.reconUntil>hunt.clock&&p.empUntil<=hunt.clock&&(!hunter||observed(p.id))){float d=length(p.pos-player.pos);if(d<distance){distance=d;drone=&p;}}
        if(drone)audio.playAt(SND_EX_ROTORS,drone->pos+Vec3(0,2,0),cameraPos(),cameraRight(),.075f,1.9f);
    }
}
