#include "game.h"
#include "christmas_audio.h"
#include "christmas_presentation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <deque>

// The caller owns immutable PCM for the lifetime of the voice. Christmas uses
// process-lifetime static banks; no stream thread or parallel audio device.
void Audio::playModeSample(const std::vector<short>& pcm,int sourceRate,int cue,float volume,float pan,int bus){
    if(!initialized||pcm.empty()||sourceRate<8000||sourceRate>192000||cue<0||cue>255||bus<0||bus>2||!std::isfinite(volume+pan)||volume<=0)return;
    EnterCriticalSection(&lock);
    const int id=10000+cue;
    for(auto& v:voices)if(v.active&&(v.id==id||(v.id>=10000&&v.id<=10255&&v.cat==bus&&bus>0)))v.killing=true;
    Voice v;v.data=&pcm;v.step=double(sourceRate)/sampleRate;v.id=id;v.cat=bus;v.active=true;v.order=++voiceOrder;
    pan=clampf(pan,-1,1);volume=clampf(volume,0,1);
    v.volL=volume*(pan>0?1-pan*.7f:1);v.volR=volume*(pan<0?1+pan*.7f:1);v.lpCoef=1;addVoice(v);
    LeaveCriticalSection(&lock);
}
void Audio::stopModeSamples(){if(!lockInit)return;EnterCriticalSection(&lock);for(auto& v:voices)if(v.active&&v.id>=10000&&v.id<=10255)v.killing=true;LeaveCriticalSection(&lock);}

namespace {
struct Clip{std::vector<short> pcm;int rate=22050;bool tried=false;};
std::array<Clip,20> clips;
const char* names[20]={"laugh","taunt","snowhit","intro","crunch","home","winter-score","home-score","arrival","siege","kingdom","cookie-win","santa-win","kingdom-taunt","kingdom-score","kingdom-urgent","portal","honey-splash","wood-crack","santa-step"};
bool load(Clip& c,const char* name){
    if(c.tried)return !c.pcm.empty();c.tried=true;
    for(const char* root:{"assets/christmas/audio/","../assets/christmas/audio/"}){
        std::string path=std::string(root)+name+".wav";FILE* f=std::fopen(path.c_str(),"rb");if(!f)continue;
        std::fseek(f,0,SEEK_END);long size=std::ftell(f);std::rewind(f);if(size<44||size>4000000){std::fclose(f);continue;}
        std::vector<unsigned char> data(size);size_t n=std::fread(data.data(),1,size,f);std::fclose(f);if(n!=(size_t)size||std::memcmp(data.data(),"RIFF",4)||std::memcmp(data.data()+8,"WAVE",4))continue;
        auto u16=[&](size_t p){return unsigned(data[p])|(unsigned(data[p+1])<<8);};
        auto u32=[&](size_t p){return unsigned(data[p])|(unsigned(data[p+1])<<8)|(unsigned(data[p+2])<<16)|(unsigned(data[p+3])<<24);};
        bool fmt=false;size_t start=0,count=0;
        for(size_t p=12;p+8<=data.size();){unsigned bytes=u32(p+4);if(bytes>data.size()-p-8)break;
            if(!std::memcmp(data.data()+p,"fmt ",4)&&bytes>=16){fmt=u16(p+8)==1&&u16(p+10)==1&&u16(p+22)==16;c.rate=(int)u32(p+12);}
            if(!std::memcmp(data.data()+p,"data",4)){start=p+8;count=bytes/2;}
            p+=8+bytes+(bytes&1);
        }
        if(!fmt||!count||c.rate<8000||c.rate>48000)continue;
        c.pcm.resize(count);for(size_t i=0;i<count;i++)c.pcm[i]=(short)u16(start+i*2);
        logLine("[christmas-audio] loaded %s %.2fs",name,count/double(c.rate));return true;
    }
    logLine("[christmas-audio] missing %s",name);return false;
}
struct Heard{
    int epoch=-1,turn=-1,status=-1,stage=-1,result=-1,musicCue=-1;
    float music=0,voice=0,snowPulse=0,step=0,wood=0;
    unsigned revision=0,generation=0;int structureStage=-1,coverHealth=0;Vec3 santaPos;bool havePosition=false,haveCover=false;
    ChristmasPresentationEvents events;std::deque<int> arrivalQueue;
};
std::map<Game*,Heard> heard;
}

void christmasReleaseAudio(Game* owner){heard.erase(owner);}

void Game::christmasAudioUpdate(float dt){
    if(!christmasOn()||mute||state==ST_MENU){auto it=heard.find(this);if(it!=heard.end()){audio.stopModeSamples();heard.erase(it);}return;}
    if(!audio.ready())return;audio.setMusicMode(MUSIC_OFF);
    auto& h=heard[this];const auto* me=christmas.find(pvpLocalId());const bool inside=christmasHouseContains(player.pos);
    if(h.epoch!=christmas.epoch||h.turn!=christmas.turn){audio.stopModeSamples();h=Heard();h.epoch=christmas.epoch;h.turn=christmas.turn;}
    h.music-=dt;h.voice-=dt;h.step-=dt;h.wood-=dt;
    auto play=[&](int index,float volume,float pan=0){auto& c=clips[index];if(!load(c,names[index]))return false;const int bus=index==6||index==7||index==14||index==15?2:index>=16?0:1;audio.playModeSample(c.pcm,c.rate,index,volume,pan,bus);return true;};
    const int score=christmas.stage==CHRISTMAS_KINGDOM?(christmas.phaseLeft<=30?15:14):inside?7:6;
    if(h.music<=0||score!=h.musicCue){play(score,score>=14?.27f:inside?.38f:.24f);h.music=11.8f;h.musicCue=score;}
    const auto* sp=christmas.find(christmas.santaId);const Vec3 at=christmas.stage==CHRISTMAS_HUNT||!sp?christmas.renderSleigh:sp->pos;
    const Vec3 offset=at-cameraPos();const float distance=length(offset),pan=distance>.1f?dot(offset/distance,cameraRight()):0;
    const float carry=christmas.isSanta(pvpLocalId())?.65f:clampf(1-distance/(christmas.stage==CHRISTMAS_HUNT?250.f:65.f),.05f,.8f);
    h.events.observe(christmas);
    for(int id:h.events.arrivals)h.arrivalQueue.push_back(id);
    for(int id:h.events.escapes)if(const auto* cp=christmas.find(id)){float d=length(cp->pos-cameraPos());play(17,clampf(1-d/90.f,.12f,.75f));}
    if(christmas.roundWinner>=0)h.arrivalQueue.clear();
    if(h.stage!=christmas.stage&&christmas.started){
        h.stage=christmas.stage;play(christmas.stage==CHRISTMAS_HUNT?3:christmas.stage==CHRISTMAS_SIEGE?9:10,.74f);h.voice=christmas.stage==CHRISTMAS_SIEGE?8.f:christmas.stage==CHRISTMAS_HUNT?6.f:3.f;
        if(christmas.stage==CHRISTMAS_KINGDOM)play(16,.65f);
    }else if(christmas.roundWinner>=0&&h.result!=christmas.roundWinner){h.result=christmas.roundWinner;play(christmas.roundWinner==0?11:12,.78f);h.voice=8;}
    else if(!h.arrivalQueue.empty()&&h.voice<=0){play(8,.8f);h.arrivalQueue.pop_front();h.voice=2.8f;}
    else if(christmas.snowHitPulse>h.snowPulse+.035f&&h.voice<1){play(2,carry,pan);h.voice=3.5f;}
    else if(me&&me->status==CHRISTMAS_ESCAPED&&h.status!=CHRISTMAS_ESCAPED&&h.voice<=0){play(5,.78f);h.voice=6;}
    else if(h.voice<=0&&christmas.fighting()){
        const bool laugh=((int)(christmas.clock/24)+christmas.turn)%3!=1;const int cue=christmas.stage==CHRISTMAS_KINGDOM?13:laugh?0:1;
        if(distance<80||christmas.stage==CHRISTMAS_HUNT||christmas.isSanta(pvpLocalId()))play(cue,carry,pan);
        h.voice=christmas.stage==CHRISTMAS_KINGDOM?12.f:laugh?26.f:17.f;
    }
    if(christmasActorVisible(christmas,sp)&&christmas.stage!=CHRISTMAS_HUNT&&christmas.fighting()&&h.havePosition&&length2(at-h.santaPos)>.0003f&&h.step<=0&&distance<38){play(19,clampf(1-distance/38.f,0,.65f),pan);h.step=.46f;}
    if(!h.haveCover||h.revision!=christmasStructures.visualRevision||h.generation!=christmasStructures.generation||h.structureStage!=christmas.stageSerial){
        int health=0;for(const auto& piece:christmasStructures.items)health+=piece.health;
        // A baseline, repaired wall or new stage is silent. Only actual lost
        // cover health produces breaking wood; this avoids a crack on entry.
        if(h.haveCover&&h.generation==christmasStructures.generation&&h.structureStage==christmas.stageSerial&&health<h.coverHealth&&h.wood<=0&&inside){play(18,.38f);h.wood=.5f;}
        h.haveCover=true;h.coverHealth=health;h.generation=christmasStructures.generation;h.structureStage=christmas.stageSerial;
    }
    h.revision=christmasStructures.visualRevision;h.santaPos=at;h.havePosition=true;
    h.status=me?me->status:-1;h.snowPulse=christmas.snowHitPulse;
}

int runChristmasAudioTests(){
    int passed=0,failed=0;auto check=[&](const char* name,bool ok){(ok?passed:failed)++;logLine("[christmasaudio] %s %s",ok?"PASS":"FAIL",name);};
    for(int i=0;i<(int)clips.size();i++){
        const bool exists=load(clips[i],names[i]);int peak=0;double energy=0;for(short x:clips[i].pcm){peak=std::max(peak,std::abs(int(x)));energy+=double(x)*x;}
        const double seconds=clips[i].pcm.size()/double(clips[i].rate);
        check(names[i],exists&&seconds>1&&seconds<16&&peak>500&&peak<30000&&energy>1e8);
    }
    Audio mixer;check("offline mixer initializes",mixer.initOffline(false,false));
    if(!mixer.ready())return failed;
    mixer.setMusicMode(MUSIC_OFF);mixer.setAmbientVolume(0);mixer.setReverbAmount(0);
    std::vector<short> out(mixer.sampleRateHz()*2*3);
    auto rms=[&](){mixer.renderOffline(out.data(),(int)out.size()/2);double total=0;for(short x:out)total+=double(x)*x;return std::sqrt(total/std::max(size_t(1),out.size()));};
    auto play=[&](int i,int bus){mixer.playModeSample(clips[i].pcm,clips[i].rate,i,.7f,0,bus);};
    mixer.setMasterVolume(1);mixer.setSfxVolume(1);mixer.setVoiceVolume(1);mixer.setMusicVolume(1);mixer.resetVoices();play(0,1);check("Santa speech renders nonzero through the voice bus",rms()>50);
    mixer.setVoiceVolume(0);mixer.resetVoices();play(0,1);check("voice slider mutes Santa speech",rms()<2);
    mixer.setMusicVolume(1);mixer.resetVoices();play(6,2);check("original bell score uses music bus independently of voice volume",rms()>25);
    mixer.setMusicVolume(0);mixer.resetVoices();play(6,2);check("music slider mutes Christmas score",rms()<2);
    mixer.setVoiceVolume(1);mixer.setMasterVolume(0);mixer.resetVoices();play(0,1);check("master slider mutes custom cues",rms()<2);
    mixer.setMasterVolume(1);mixer.setSfxVolume(0);mixer.resetVoices();play(4,0);check("custom effect bus respects SFX volume",rms()<2);
    mixer.setSfxVolume(1);mixer.resetVoices();play(0,1);play(6,2);mixer.stopModeSamples();rms();check("leaving mode fades and releases its audio voices",mixer.activeVoiceCount()==0);
    mixer.resetVoices();mixer.playModeSample({},22050,1,1,0,1);mixer.playModeSample(clips[0].pcm,0,1,1,0,1);mixer.playModeSample(clips[0].pcm,22050,1,1,0,3);check("invalid PCM requests never enter mixer",mixer.activeVoiceCount()==0);
    mixer.shutdown();logLine("[christmasaudio] %d pass, %d fail",passed,failed);return failed;
}
