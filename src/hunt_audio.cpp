#include "game.h"
#include <algorithm>

void Game::huntAudioUpdate(float dt){
    if(!huntOn()||!std::isfinite(dt)||dt<=0)return;
    const int local=gunshipLocalId();const auto* me=hunt.find(local);
    const bool hunter=hunt.hunter(local);
    const int mode=hunt.phase==HUNT_EXTRACTION?MUSIC_EVACUATION:hunt.phase==HUNT_ESCALATION?MUSIC_CONTAINMENT:hunt.phase==HUNT_ACTIVE?MUSIC_THREAT:MUSIC_EXPLORATION;
    audio.setMusicMode(hunt.phase==HUNT_FINISHED?MUSIC_CALM:mode);
    // Score tension is phase/health based, never a hidden-opponent proximity radar.
    const float stress=me&&me->status==HUNT_DOWNED?1.f:clampf(1-player.health/std::max(1.f,huntMaxHealth(local)),0,1);
    audio.setMusicIntensity(clampf(.18f+(hunt.phase==HUNT_ESCALATION?.28f:0)+(hunt.phase==HUNT_EXTRACTION?.4f:0)+stress*.3f,0,1));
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
    const auto* enemy=hunt.find(hunt.hunterId);
    if(!hunter&&enemy&&hunt.live(enemy->id)&&enemy->moving&&huntWorld.footstep<=0&&length(enemy->pos-player.pos)<24&&huntCanObserve(local,enemy->id)){
        huntWorld.footstep=.62f;audio.playAt(SND_STEP_METAL,enemy->pos,cameraPos(),cameraRight(),.65f,.69f);
    }
    const int rotorBeat=(int)(hunt.clock*1.25f);
    if(huntWorld.audioEvent!=rotorBeat){
        huntWorld.audioEvent=rotorBeat;const HuntPlayer* drone=nullptr;float distance=18;
        for(const auto& p:hunt.players)if(hunt.live(p.id)&&p.reconUntil>hunt.clock&&p.empUntil<=hunt.clock&&(!hunter||huntCanObserve(local,p.id))){float d=length(p.pos-player.pos);if(d<distance){distance=d;drone=&p;}}
        if(drone)audio.playAt(SND_EX_ROTORS,drone->pos+Vec3(0,2,0),cameraPos(),cameraRight(),.075f,1.9f);
    }
}
