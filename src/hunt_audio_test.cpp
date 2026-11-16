#include "hunt_world.h"
#include "audio.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

void logLine(const char* fmt,...);

int runHuntAudioTests(){
    int passed=0,failed=0;
    auto check=[&](const char* label,bool ok){(ok?passed:failed)++;logLine("[hunt-audio-test] %s %s",ok?"PASS":"FAIL",label);};
    auto state=[](){
        HuntState h;h.epoch=91;h.phase=HUNT_ACTIVE;h.started=h.released=true;h.clock=70;h.hunterId=1;
        for(int id:{1,2,3}){HuntPlayer p;p.id=id;p.status=HUNT_ALIVE;p.admitted=true;p.pos={float(id*3),0,0};h.players.push_back(p);}
        return h;
    };
    auto bit=[](int cue){return 1u<<cue;};
    {
        auto h=state();HuntAudioState a;
        check("scanner observation begins silently",huntAudioAdvance(h,1,1,false,a)==0);
        h.scanUntil=h.clock+HUNT_SCAN_SECONDS;
        check("accepted area scan produces one activation acknowledgement",huntAudioAdvance(h,1,1,false,a)==bit(HA_SCAN)&&a.feedback==HA_SCAN);
        check("repeated scan snapshot does not replay sound",huntAudioAdvance(h,1,1,false,a)==0);
        h.clock+=HUNT_SCAN_SECONDS;
        check("area scan expiration plays once",huntAudioAdvance(h,1,1,false,a)==bit(HA_EXPIRED)&&huntAudioAdvance(h,1,1,false,a)==0);
        h.thermalReady=h.scannerReady=h.empReady=h.shockReady=h.overdriveReady=h.clock+25;
        h.thermalUntil=h.overdriveUntil=h.clock+6;
        check("removed hunter abilities are acoustically inert",huntAudioAdvance(h,1,1,false,a)==0);
    }
    {
        auto h=state();HuntAudioState a;huntAudioAdvance(h,2,1,false,a);
        h.find(2)->propChangedAt=h.clock;
        check("accepted disguise emits one subtle local cue",huntAudioAdvance(h,2,1,false,a)==bit(HA_DISGUISE)&&a.feedback==HA_DISGUISE);
        check("repeated form snapshot does not replay sound",huntAudioAdvance(h,2,1,false,a)==0);
        h.clock+=1;h.find(2)->propChangedAt=h.clock;
        check("returning human acknowledges its own accepted transition",huntAudioAdvance(h,2,1,false,a)==bit(HA_DISGUISE));
    }
    {
        auto h=state();HuntAudioState a;huntAudioAdvance(h,1,1,false,a);
        h.thermalReady=h.clock-1;h.scannerReady=h.clock-2;
        check("expired timer values cannot fabricate an activation",huntAudioAdvance(h,1,1,false,a)==0);
        h.thermalReady=h.clock+25;h.thermalUntil=h.clock+6;h.epoch++;
        check("a new match silently establishes its own ability baseline",huntAudioAdvance(h,1,1,false,a)==0&&a.feedback==-1);
        h.find(2)->classReady=h.clock+20;
        check("changing recipient does not replay the new player's active equipment",huntAudioAdvance(h,2,1,false,a)==0);
        h.find(2)->klass=HUNT_RECON;h.find(2)->classReady+=10;h.find(2)->reconUntil=h.clock+7;
        check("class selection silently resets presentation instead of simulating deployment",huntAudioAdvance(h,2,1,false,a)==0);
    }
    {
        auto h=state();HuntAudioState a;huntAudioAdvance(h,2,1,false,a);
        h.thermalReady=h.scannerReady=h.empReady=h.shockReady=h.overdriveReady=h.clock+100;
        h.find(3)->classReady=h.clock+30;h.find(3)->reconUntil=h.clock+7;
        check("other players' Hunter and class timers cannot emit local ability sounds",huntAudioAdvance(h,2,1,false,a)==0);
        h.find(2)->classReady=h.clock+30;h.find(2)->scoutUntil=h.clock+5;
        check("local Survivor equipment gets one class cue",huntAudioAdvance(h,2,1,false,a)==bit(HA_CLASS));
        h.clock+=5;
        check("Scout focus expiration is acknowledged once",huntAudioAdvance(h,2,1,false,a)==bit(HA_EXPIRED)&&huntAudioAdvance(h,2,1,false,a)==0);
    }
    {
        auto h=state();h.find(2)->klass=HUNT_MEDIC;h.find(2)->healCharges=2;HuntAudioState a;huntAudioAdvance(h,2,1,false,a);
        h.find(2)->healCharges--;h.find(2)->classReady=h.clock+4;
        check("a consumed medical charge produces heal instead of duplicate class cue",huntAudioAdvance(h,2,1,false,a)==bit(HA_HEAL)&&huntAudioAdvance(h,2,1,false,a)==0);
    }
    for(int effect=0;effect<4;effect++){
        auto h=state();HuntAudioState a;auto* p=h.find(2);huntAudioAdvance(h,2,1,false,a);
        float* timers[]={&p->empUntil,&p->disorientedUntil,&p->jamUntil,&p->reconUntil};*timers[effect]=h.clock+3;
        const unsigned expected=effect<2?bit(HA_INTERRUPTED):0;
        check("only received EMP or shock produces interruption feedback",huntAudioAdvance(h,2,1,false,a)==expected);
        h.clock+=3;
        check("received disruption and temporary class systems expire once",huntAudioAdvance(h,2,1,false,a)==bit(HA_EXPIRED)&&huntAudioAdvance(h,2,1,false,a)==0);
    }
    for(int status:{HUNT_DOWNED,HUNT_ELIMINATED,HUNT_SPECTATOR}){
        auto h=state();HuntAudioState a;huntAudioAdvance(h,1,1,false,a);h.find(1)->status=status;h.thermalReady=h.clock+25;h.thermalUntil=h.clock+6;
        check("incapacitated or spectator actors cannot emit activation feedback",huntAudioAdvance(h,1,1,false,a)==0);
        h.find(1)->status=HUNT_ALIVE;
        check("returning to an existing life does not replay suppressed old activation",huntAudioAdvance(h,1,1,false,a)==0);
    }
    {
        auto h=state();HuntAudioState a;huntAudioAdvance(h,1,1,false,a);h.phase=HUNT_FINISHED;h.thermalReady=h.clock+25;h.thermalUntil=h.clock+6;
        check("finished rounds suppress ability feedback",huntAudioAdvance(h,1,1,false,a)==0&&a.feedback==-1);
        h.find(1)->connected=false;h.phase=HUNT_ACTIVE;h.scannerReady=h.clock+25;
        check("disconnected actors cannot replay queued acknowledgements",huntAudioAdvance(h,1,1,false,a)==0);
    }
    {
        auto h=state();HuntAudioState a;huntAudioAdvance(h,2,1,false,a);const float ordinary=a.intensity;
        h.find(1)->pos=h.find(2)->pos;huntAudioAdvance(h,2,1,false,a);
        check("hidden proximity does not change music intensity",std::fabs(a.intensity-ordinary)<.0001f);
        huntAudioAdvance(h,2,1,true,a);const float observed=a.intensity;
        check("authorized nearby Hunter visibility increases tension",observed>ordinary);
        huntAudioAdvance(h,2,1,false,a);
        check("losing authorized proximity returns to ordinary intensity",std::fabs(a.intensity-ordinary)<.0001f);
        h.find(3)->status=HUNT_ELIMINATED;huntAudioAdvance(h,2,1,false,a);
        check("the final surviving player receives a higher tension tier",a.intensity>ordinary);
        h=state();huntAudioAdvance(h,2,.2f,false,a);check("low health raises tension independently of opponent information",a.intensity>ordinary);
        h.phase=HUNT_ESCALATION;huntAudioAdvance(h,2,1,false,a);const float escalation=a.intensity;
        h.phase=HUNT_EXTRACTION;huntAudioAdvance(h,2,1,false,a);
        check("escalation and extraction increase tension in sequence",escalation>ordinary&&a.intensity>escalation);
        huntAudioAdvance(h,2,0,true,a);check("combined tension inputs remain bounded",std::isfinite(a.intensity)&&a.intensity>=0&&a.intensity<=1);
        h.phase=HUNT_FINISHED;huntAudioAdvance(h,2,1,true,a);check("the result restores a quiet intensity tier",a.intensity<ordinary);
    }
    Audio audio;const bool initialized=audio.initOffline(false,false);check("ability sounds initialize without a playback device or recorded music",initialized);
    if(initialized){
        audio.setMusicMode(MUSIC_OFF);const int frames=audio.sampleRateHz()/4;std::vector<short> pcm(frames*2);
        auto render=[&](unsigned cues,int klass){audio.resetVoices();std::fill(pcm.begin(),pcm.end(),0);huntPlayAbilityCues(audio,cues,klass);for(int offset=0;offset<frames;offset+=512)audio.renderOffline(pcm.data()+offset*2,std::min(512,frames-offset));return std::any_of(pcm.begin(),pcm.end(),[](short sample){return sample>15||sample< -15;});};
        check("an empty acknowledgement mask renders silence",!render(0,HUNT_SCOUT));
        for(int cue=0;cue<HA_COUNT;cue++)check(("cue "+std::to_string(cue)+" renders nonzero offline PCM").c_str(),render(bit(cue),HUNT_SCOUT));
        for(int klass=1;klass<HUNT_CLASS_COUNT;klass++)check((std::string(huntClassName(klass))+" class acknowledgement renders audible PCM").c_str(),render(bit(HA_CLASS),klass));
        audio.shutdown();
    }
    logLine("[hunt-audio-test] RESULT %d passed, %d failed",passed,failed);return failed?1:0;
}
