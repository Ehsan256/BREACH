#pragma once
#include "math.h"
#include <vector>
#include <windows.h>
#include <mmsystem.h>

enum SoundId {
    SND_RIFLE = 0,
    SND_PISTOL,
    SND_ENEMY_SHOT,
    SND_EXPLOSION,
    SND_HIT,
    SND_HEADSHOT,
    SND_RELOAD,
    SND_FOOTSTEP,
    SND_EMPTY,
    SND_HURT,
    SND_UI,
    SND_BOUNCE,
    SND_PICKUP,
    SND_KNIFE,
    // ---- added: weapon handling
    SND_MAG_OUT, SND_MAG_IN, SND_BOLT, SND_SLIDE, SND_EQUIP, SND_RIFLE_TAIL,
    // ---- surface footsteps (player) and enemy footsteps
    SND_STEP_CONCRETE, SND_STEP_METAL, SND_STEP_SAND, SND_STEP_WOOD, SND_STEP_GROUND, SND_STEP_ASPHALT,
    SND_ENEMY_STEP,
    // ---- bullet impacts by surface
    SND_IMPACT_CONCRETE, SND_IMPACT_METAL, SND_IMPACT_SAND, SND_IMPACT_WOOD, SND_IMPACT_GROUND,
    // ---- body / voices
    SND_JUMP, SND_LAND, SND_ENEMY_PAIN, SND_ENEMY_DEATH, SND_ENEMY_ALERT,
    // ---- feedback / UI / pickups / extra world sounds
    SND_HITMARKER, SND_HITMARKER_HEAD, SND_KILL, SND_HEARTBEAT, SND_WHIZ,
    SND_UI_CLICK, SND_UI_HOVER, SND_PICKUP_HEALTH, SND_PICKUP_ARMOR, SND_POWERUP,
    SND_EXPLODE_TAIL, SND_SHELL_RIFLE, SND_SHELL_SHOTGUN, SND_SHELL_PISTOL,
    SND_SPITTER, SND_ZOMBIE_GROWL, SND_BOSS_ROAR, SND_WAVE_START, SND_WAVE_CLEAR,
    // ---- dedicated gun sounds (sampled when assets/sfx has them, synthesized otherwise)
    SND_SHOTGUN, SND_SMG,
    SND_EX_STALKER, SND_EX_CHOIR, SND_EX_ROTORS, SND_EX_AMBIENCE,
    SND_EX_TOXIC_LAUNCH, SND_EX_TOXIC_SPLASH, SND_EX_HEAVY_IMPACT, SND_EX_SLAM, SND_EX_ATTACK_VOICE,
    // Original layered AC130 cues; append to preserve all existing sound IDs.
    SND_AIR_ENGINE, SND_AIR_RELEASE, SND_AIR_INCOMING, SND_AIR_IMPACT, SND_AIR_RUMBLE, SND_AIR_DEBRIS,
    SND_LAUNCHER, SND_ENERGY,
    SND_INFECTION_SCREAM, SND_STALKER_INHALE, SND_STALKER_SCRATCH, SND_STALKER_HEART, SND_NIGHT_LIFT_MOTOR, SND_NIGHT_LIFT_DOOR, SND_NIGHT_LIFT_CHIME,
    SND_BODY_SLIDE, SND_MANTLE, SND_BASH_SWING, SND_BASH_HIT,     // movement and gun bash (synthesized)
    SND_RACE_ENGINE, SND_RACE_NITRO, SND_RACE_WIND, SND_RACE_SKID, SND_RACE_TIRE,
    SND_RACE_BEEP, SND_RACE_HORN, SND_RACE_RAIL, SND_RACE_HOOK, SND_RACE_WOOD,
    SND_MUSIC_BOX,      // one plucked tine; the Music Box pitches it into a tune
    SND_CHURCH_BELL,    // the infection map's bell: a low bronze strike with a long hum
    SND_GLASS_BREAK, SND_GLASS_CRACK, SND_DOOR_OPEN, SND_DOOR_CLOSE,   // interactive windows/doors
    SND_COUNT
};
SoundId weaponFireSound(int weapon);

// Existing mode values stay stable; the Blackwater score uses its own recordings.
enum AudioMusicMode {
    MUSIC_OFF = -1, MUSIC_MENU = 0, MUSIC_COMBAT = 1, MUSIC_CALM = 2, MUSIC_BOSS = 3,
    MUSIC_EXPLORATION = 4, MUSIC_THREAT = 5, MUSIC_CONTAINMENT = 6, MUSIC_EVACUATION = 7, MUSIC_INFECTION = 8
};
struct MusicGen;
struct RecordedScore;
struct Reverb;

class Audio {
public:
    bool init();
    void shutdown();
    void play(SoundId id, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    void playAt(SoundId id, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float volume = 1.0f, float pitch = 1.0f, float occlusion = 0.0f);
    void setAmbientVolume(float v);
    // ---- recorded one-at-a-time clips (zombie vocals): at most one of them is ever audible
    void loadClips(const std::vector<const char*>& paths);   // once; paths are relative to the game folder
    bool clipsLoaded() const { return !clips.empty(); }
    float playClip(int clip, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float range,
                   float volume, float pitch, float occlusion);   // returns seconds, 0 = not audible / not played
    void moveClip(const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float occlusion);   // call every frame
    void stopClip();
    // ---- volume API (0..1, thread-safe). Ambient + music follow the music volume; enemy/zombie/boss voices follow the voice volume.
    void setMasterVolume(float v);
    void setSfxVolume(float v);
    void setMusicVolume(float v);
    void setVoiceVolume(float v);
    // ---- 3D extras
    void setReverbAmount(float v);        // 0..1 wet mix of a short room reverb on all effects (game: 0.15 outdoor, 0.6 indoor)
    void playTinnitus(float seconds);     // ear ringing: quiet high tone + muffled lowpass on everything else, fades out
    // Music cross-fades without restarting on repeated calls. Missing recordings use the synth.
    void setMusicMode(int mode);          // AudioMusicMode; default off until a mode is set
    void setMusicIntensity(float v);      // 0..1: how many tension layers play in game/boss mode (wave number / combat)
    bool ready() const { return initialized; }
    void pushVoiceChat(const short* pcm8k, int n);   // voice chat (voice.h): mono 8 kHz s16, queued (max ~1 s) and mixed on the voice bus; thread-safe

    // ---- offline / test API (no sound device needed; used by audio_test.cpp) ----
    bool initOffline(bool withAmbient = false, bool withRecordedMusic = true); // no sound device
    void playVariation(SoundId id, int variation, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    void renderOffline(short* out, int frames);                 // interleaved stereo s16
    void playModeSample(const std::vector<short>& pcm,int sourceRate,int cue,float volume=1,float pan=0,int bus=1);
    void stopModeSamples();
    void resetVoices();                                         // silence everything, reset limiter/duck state
    int  variationCount(SoundId id) const;
    const std::vector<short>& variationData(SoundId id, int variation) const;
    int  sampleRateHz() const { return sampleRate; }
    int  activeVoiceCount();
    static const char* soundName(SoundId id);
    int  lastVariation(SoundId id) const { return lastVar[id]; }
    bool isSampled(SoundId id) const;                           // true if assets/sfx/<name>_N.wav replaced the synthesized bank
    int blackwaterTrackCount() const;
    size_t blackwaterMemoryBytes() const;
    double blackwaterPlayheadSeconds(int track) const;          // offline regression diagnostics

private:
    struct Voice {
        const std::vector<short>* data = nullptr;
        double pos = 0;            // fractional read position (linear interpolation)
        float step = 1.0f;         // pitch ratio
        float volL = 0, volR = 0;
        float lpCoef = 1.0f;       // distance/occlusion lowpass (1 = bypass)
        float lp1 = 0, lp2 = 0;    // two cascaded one-pole states
        float fade = 1.0f;         // used while being stolen
        int id = -1;
        int cat = 0;               // 0 sfx, 1 voice (see catOf in audio.cpp)
        unsigned long long order = 0;
        bool killing = false;
        bool active = false;
    };
    static const int MAX_VOICES = 64;
    Voice voices[MAX_VOICES];
    CRITICAL_SECTION lock;
    bool lockInit = false;
    std::vector<std::vector<std::vector<short>>> bank;   // bank[id][variation] (mono)
    std::vector<int> lastVar;
    std::vector<char> sampledFlag;
    std::vector<std::vector<short>> clips;
    float clipRange = 0, clipVolume = 0;
    std::vector<short> ambient;
    size_t ambientPos = 0;
    bool ambientOn = false;
    float ambientTarget = 0.10f, ambientVol = 0.10f;
    float duckEnv = 0, limGain = 1.0f;
    static const int LOOK = 64;               // limiter lookahead (frames)
    float dlyL[LOOK] = {}, dlyR[LOOK] = {}, tgtRing[LOOK];
    int dlyPos = 0;
    std::vector<short> vcRing = std::vector<short>(8192);   // voice chat ring (8 kHz mono), under lock
    unsigned vcR = 0, vcW = 0; double vcFrac = 0;
    float vMaster = 1.0f, vSfx = 1.0f, vMusic = 1.0f, vVoice = 1.0f;   // user volumes (under lock)
    float gCur[3] = {1.0f, 1.0f, 1.0f};                                  // smoothed category gains: sfx, voice, music
    MusicGen* mus = nullptr;
    RecordedScore* recorded = nullptr;
    Reverb* rev = nullptr;
    float tinT = 0, tinDur = 1, tinPh[2] = {0, 0}, tinLp[2] = {0, 0};
    unsigned long long voiceOrder = 0;
    unsigned int rngState = 0xC0FFEE11u;
    HWAVEOUT waveOut = nullptr;
    WAVEHDR headers[4];
    std::vector<short> buffers[4];
    HANDLE thread = nullptr;
    volatile bool running = false;
    bool initialized = false;
    bool offline = false;
    int sampleRate = 44100;

    float rnd01();
    void setupCommon(bool withRecordedMusic = true);
    void trigger(SoundId id, int variation, float volume, float pan, float pitch, float lpCoef);
    void addVoice(const Voice& nv);
    void mix(short* out, int frames);
    static DWORD WINAPI threadProc(LPVOID param);
    void generateSounds();
};
