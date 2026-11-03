#pragma once
#include "math.h"
#include <cstdint>
#include <map>
#include <vector>

struct Particle;
class Game;

// Local presentation only. No damage, authority or aircraft state lives here.
constexpr int AIR_EFFECT_SOUND_LIMIT=24;
constexpr int AIR_EFFECT_CLAIM_LIMIT=128;
struct AirEffectSound {
    Vec3 pos;
    float delay=0,volume=0,pitch=1,priority=0;
    int sound=0;
};
struct AirEffectClaim { unsigned mask=0;float remaining=24; };
struct AirEffectState {
    std::vector<AirEffectSound> sounds;
    std::map<int,AirEffectClaim> claims;
    float engineClock=0;
    bool claim(int strike,int bomb,int stage);
    void queue(const AirEffectSound& sound);
};

struct AirEffectRecipe {
    Vec3 pos,normal={0,1,0},dust={.34f,.29f,.23f};
    float radius=8,distance=0;
    int quality=2;
    uint32_t seed=1;
};
int airEffectParticleCap(int quality);
int airEffectLod(float distance,int quality);
// Produces the same staged recipe used by gameplay, including elapsed-age
// reconstruction. Caller owns the existing global particle budget.
void airBuildImpactParticles(const AirEffectRecipe&,float effectAge,std::vector<Particle>& out);
bool airAudioRegression();
int runAirEffectsTests(Game&);
