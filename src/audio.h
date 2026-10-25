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
    SND_COUNT
};

class Audio {
public:
    bool init();
    void shutdown();
    void play(SoundId id, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    void playAt(SoundId id, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float volume = 1.0f, float pitch = 1.0f);
    void setAmbientVolume(float v);
    bool ready() const { return initialized; }

    // ---- offline / test API (no sound device needed; used by audio_test.cpp) ----
    bool initOffline(bool withAmbient = false);                 // synthesize bank + mixer state only
    void playVariation(SoundId id, int variation, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    void renderOffline(short* out, int frames);                 // interleaved stereo s16
    void resetVoices();                                         // silence everything, reset limiter/duck state
    int  variationCount(SoundId id) const;
    const std::vector<short>& variationData(SoundId id, int variation) const;
    int  sampleRateHz() const { return sampleRate; }
    int  activeVoiceCount();
    static const char* soundName(SoundId id);
    int  lastVariation(SoundId id) const { return lastVar[id]; }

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
    std::vector<short> ambient;
    size_t ambientPos = 0;
    bool ambientOn = false;
    float ambientTarget = 0.10f, ambientVol = 0.10f;
    float duckEnv = 0, limGain = 1.0f;
    static const int LOOK = 64;               // limiter lookahead (frames)
    float dlyL[LOOK] = {}, dlyR[LOOK] = {}, tgtRing[LOOK];
    int dlyPos = 0;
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
    void setupCommon();
    void trigger(SoundId id, int variation, float volume, float pan, float pitch, float lpCoef);
    void addVoice(const Voice& nv);
    void mix(short* out, int frames);
    static DWORD WINAPI threadProc(LPVOID param);
    void generateSounds();
};
