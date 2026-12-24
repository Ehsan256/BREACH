// Audio system: layered offline synthesis (several variations per SoundId), a resampling
// mixer with per-voice lowpass, 3D positioning, voice limiting, ambient ducking and a master
// soft limiter. Recordings replace supported sounds and the Blackwater score;
// a complete synthesized fallback remains available when assets are missing.
#include "audio.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

static const float TAU = 6.2831853f;
typedef std::vector<float> Buf;

// ---------------------------------------------------------------------------------------
// per-sound parameters (order MUST match enum SoundId)
// ---------------------------------------------------------------------------------------
struct SndParam {
    const char* name;
    int vars;        // number of synthesized variations
    int maxVoices;   // max concurrent voices of this id (oldest is faded out)
    float pitchJit;  // +/- random pitch ratio
    float volJit;    // +/- random volume ratio
    float carry;     // distance rolloff multiplier (lower = carries further)
};
static const SndParam PARAMS[] = {
    {"rifle",          5, 6, 0.030f, 0.05f, 0.50f},
    {"pistol",         4, 4, 0.030f, 0.05f, 0.55f},
    {"enemy_shot",     5, 6, 0.035f, 0.06f, 0.50f},
    {"explosion",      3, 4, 0.040f, 0.04f, 0.35f},
    {"hit",            4, 4, 0.050f, 0.06f, 1.00f},
    {"headshot",       4, 3, 0.040f, 0.05f, 1.00f},
    {"reload",         3, 1, 0.015f, 0.04f, 1.20f},
    {"footstep",       5, 3, 0.070f, 0.08f, 1.60f},
    {"empty",          3, 2, 0.030f, 0.05f, 1.20f},
    {"hurt",           3, 2, 0.040f, 0.05f, 1.00f},
    {"ui",             3, 3, 0.000f, 0.00f, 1.00f},
    {"bounce",         4, 4, 0.060f, 0.08f, 1.00f},
    {"pickup",         3, 3, 0.020f, 0.04f, 1.00f},
    {"knife",          4, 3, 0.050f, 0.06f, 1.20f},
    {"mag_out",        3, 2, 0.025f, 0.05f, 1.20f},
    {"mag_in",         3, 2, 0.025f, 0.05f, 1.20f},
    {"bolt",           3, 2, 0.025f, 0.05f, 1.20f},
    {"slide",          3, 2, 0.025f, 0.05f, 1.20f},
    {"equip",          3, 2, 0.030f, 0.06f, 1.20f},
    {"rifle_tail",     3, 4, 0.020f, 0.04f, 0.40f},
    {"step_concrete",  6, 6, 0.070f, 0.08f, 1.60f},
    {"step_metal",     6, 6, 0.060f, 0.08f, 1.40f},
    {"step_sand",      6, 6, 0.070f, 0.08f, 1.80f},
    {"step_wood",      6, 6, 0.060f, 0.08f, 1.50f},
    {"step_ground",    6, 6, 0.070f, 0.08f, 1.70f},
    {"step_asphalt",   6, 6, 0.070f, 0.08f, 1.60f},
    {"enemy_step",     5, 5, 0.060f, 0.08f, 1.50f},
    {"impact_concrete",5, 6, 0.070f, 0.08f, 1.00f},
    {"impact_metal",   5, 6, 0.060f, 0.08f, 0.90f},
    {"impact_sand",    4, 6, 0.070f, 0.08f, 1.10f},
    {"impact_wood",    5, 6, 0.060f, 0.08f, 1.00f},
    {"impact_ground",  4, 6, 0.070f, 0.08f, 1.10f},
    {"jump",           3, 2, 0.050f, 0.06f, 1.50f},
    {"land",           4, 2, 0.050f, 0.06f, 1.40f},
    {"enemy_pain",     4, 4, 0.050f, 0.06f, 0.80f},
    {"enemy_death",    4, 4, 0.040f, 0.05f, 0.75f},
    {"enemy_alert",    4, 3, 0.040f, 0.05f, 0.70f},
    {"hitmarker",      3, 3, 0.000f, 0.04f, 1.00f},  // fixed pitch: a confirm tone, not a world sound
    {"hitmarker_head", 3, 3, 0.000f, 0.04f, 1.00f},
    {"kill",           3, 2, 0.020f, 0.03f, 1.00f},
    {"heartbeat",      2, 2, 0.010f, 0.02f, 1.00f},
    {"whiz",           5, 3, 0.080f, 0.10f, 1.00f},
    {"ui_click",       3, 3, 0.000f, 0.00f, 1.00f},
    {"ui_hover",       2, 2, 0.000f, 0.00f, 1.00f},
    {"pickup_health",  2, 2, 0.010f, 0.02f, 1.00f},
    {"pickup_armor",   2, 2, 0.010f, 0.02f, 1.00f},
    {"powerup",        2, 2, 0.000f, 0.00f, 1.00f},
    {"explode_tail",   3, 3, 0.030f, 0.03f, 0.30f},
    {"shell_rifle",    5, 4, 0.050f, 0.10f, 1.80f},
    {"shell_shotgun",  4, 4, 0.050f, 0.10f, 1.80f},
    {"shell_pistol",   5, 4, 0.050f, 0.10f, 1.80f},
    {"spitter",        4, 3, 0.040f, 0.05f, 0.80f},
    {"zombie_growl",   5, 4, 0.060f, 0.06f, 0.70f},
    {"boss_roar",      3, 1, 0.020f, 0.03f, 0.25f},
    {"wave_start",     2, 1, 0.000f, 0.00f, 1.00f},
    {"wave_clear",     2, 1, 0.000f, 0.00f, 1.00f},
    {"shotgun",        4, 3, 0.030f, 0.05f, 0.45f},
    {"smg",            4, 6, 0.030f, 0.05f, 0.55f},
    {"ex_stalker",     4, 4, .045f, .05f, .65f},
    {"ex_choir",       3, 2, .02f, .04f, .3f},
    {"ex_rotors",      2, 2, .005f, .02f, .15f},
    {"ex_ambience",    3, 1, .02f, .03f, .25f},
    {"ex_toxic_launch",3, 3, .045f, .04f, .85f},
    {"ex_toxic_splash",3, 3, .035f, .04f, .85f},
    {"ex_heavy_impact",3, 3, .035f, .035f, .65f},
    {"ex_slam",        3, 2, .025f, .025f, .40f},
    {"ex_attack_voice",4, 2, .045f, .04f, .70f},
    {"air_engine",     2, 4, .003f, .015f,.10f},
    {"air_release",    3, 3, .012f, .025f,.50f},
    {"air_incoming",   3, 3, .008f, .025f,.30f},
    {"air_impact",     3, 4, .018f, .025f,.16f},
    {"air_rumble",     3, 2, .015f, .025f,.12f},
    {"air_debris",     3, 2, .025f, .035f,.62f},
    {"arsenal_launcher",3, 3, .025f,.04f,.45f},
    {"arsenal_energy",  3, 5, .018f,.03f,.65f},
    {"infection_scream",4, 2, 0.030f,0.04f,.15f},
    {"stalker_inhale",3, 3, 0.040f,0.05f,.3f},
    {"stalker_scratch",4, 3, 0.050f,0.05f,.5f},
    {"stalker_heart",2, 2, 0.010f,0.03f,.1f},
    {"night_lift_motor",1, 2, 0.f,0.f,.7f},
    {"night_lift_door",1, 3, 0.f,0.f,.3f},
    {"night_lift_chime",1, 3, 0.f,0.f,.3f},
    {"body_slide",     3, 4, 0.040f, 0.05f, 1.20f},
    {"mantle",         3, 4, 0.040f, 0.05f, 1.30f},
    {"bash_swing",     3, 4, 0.050f, 0.06f, 1.30f},
    {"bash_hit",       4, 4, 0.050f, 0.06f, 1.00f},
    {"race_engine",    1, 6, 0, 0, .65f},
    {"race_nitro",     2, 3, .01f, .02f, .60f},
    {"race_wind",      1, 4, 0, 0, 1.f},
    {"race_skid",      2, 4, .015f, .03f, .75f},
    {"race_tire",      2, 3, .02f, .03f, .85f},
    {"race_beep",      1, 3, 0, 0, .55f},
    {"race_horn",      1, 2, 0, 0, .75f},
    {"race_rail",      1, 3, 0, 0, .55f},
    {"race_hook",      1, 3, 0, 0, .60f},
    {"race_wood",      2, 4, .02f, .02f, .75f},
    // audio overhaul per-class reports (order must match the appended SoundIds)
    {"br_dmr",         4, 4, 0.025f, 0.05f, 0.45f},
    {"bolt_sniper",    4, 3, 0.020f, 0.04f, 0.38f},
    {"anti_materiel",  3, 2, 0.018f, 0.04f, 0.30f},
    {"lmg",            5, 6, 0.030f, 0.05f, 0.45f},
    {"rotary",         4, 6, 0.020f, 0.04f, 0.45f},
    {"revolver",       4, 4, 0.025f, 0.05f, 0.52f},
    {"pump_sg",        4, 3, 0.025f, 0.05f, 0.45f},
    {"auto_sg",        4, 4, 0.025f, 0.05f, 0.45f},
    {"grenade_launcher",3,3, 0.025f, 0.04f, 0.42f},
    {"rpg_launch",     3, 3, 0.020f, 0.04f, 0.35f},
    {"flintlock",      4, 2, 0.030f, 0.05f, 0.45f},
    {"supp_rifle",     4, 6, 0.030f, 0.05f, 0.95f},   // suppressed: carries far less
    {"supp_smg",       4, 6, 0.030f, 0.05f, 1.00f},
    {"supp_pistol",    3, 4, 0.030f, 0.05f, 1.05f},
    {"supp_sniper",    3, 3, 0.020f, 0.04f, 0.80f},
    {"supp_shotgun",   3, 3, 0.025f, 0.05f, 0.85f},
    {"reload_belt",    3, 2, 0.025f, 0.05f, 1.15f},
    {"reload_cylinder",3, 2, 0.025f, 0.05f, 1.20f},
    {"reload_cell",    3, 2, 0.015f, 0.04f, 1.20f},
    {"reload_breech",  3, 2, 0.025f, 0.05f, 1.15f},
};
// volume category per sound: 0 = sfx, 1 = voices (enemy / zombie / boss vocalisations)
static int catOf(int id) {
    switch (id) {
    case SND_ENEMY_PAIN: case SND_ENEMY_DEATH: case SND_ENEMY_ALERT:
    case SND_STALKER_INHALE: case SND_INFECTION_SCREAM: case SND_SPITTER: case SND_ZOMBIE_GROWL: case SND_BOSS_ROAR: case SND_EX_STALKER: case SND_EX_CHOIR: case SND_EX_ATTACK_VOICE: return 1;
    default: return 0;
    }
}
static_assert(sizeof(PARAMS) / sizeof(PARAMS[0]) == SND_COUNT, "PARAMS must match SoundId");

// ---------------------------------------------------------------------------------------
// synthesis toolkit
// ---------------------------------------------------------------------------------------
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9e3779b9u) { if (!s) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xffffff) / 8388608.0f - 1.0f; }   // [-1,1)
    float u() { return (next() & 0xffffff) / 16777216.0f; }          // [0,1)
    float r(float a, float b) { return a + (b - a) * u(); }
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setBP(float fc, float Q, int sr) {
        fc = std::min(std::max(fc, 20.0f), sr * 0.45f);
        float w = TAU * fc / sr, al = std::sin(w) / (2 * Q), a0 = 1 + al;
        b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * std::cos(w) / a0; a2 = (1 - al) / a0;
    }
    void setHP(float fc, float Q, int sr) {
        fc = std::min(std::max(fc, 20.0f), sr * 0.45f);
        float w = TAU * fc / sr, c = std::cos(w), al = std::sin(w) / (2 * Q), a0 = 1 + al;
        b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = (1 + c) / 2 / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    float process(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

static inline float rcoef(float fc, int sr) { return 1.0f - std::exp(-TAU * fc / sr); }
static Buf mk(int sr, float sec) { return Buf((size_t)(sec * sr), 0.0f); }

// band-limited noise burst, exponential decay
static void noiseBand(Buf& b, int sr, Rng& R, float at, float dur, float amp, float fc, float Q, float decay, float attack = 0.0006f) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    Biquad f; f.setBP(fc, Q, sr);
    float comp = std::sqrt(clampf((sr * 0.5f) / (fc / Q), 1.0f, 60.0f)) * 0.55f;
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr;
        float env = std::exp(-t * decay) * std::min(1.0f, t / attack);
        b[s + i] += f.process(R.f()) * comp * env * amp;
    }
}
// band-limited noise whose centre sweeps fc0 -> fc1 with a bell-shaped envelope (friction, cloth, swish)
static void noiseSweep(Buf& b, int sr, Rng& R, float at, float dur, float amp, float fc0, float fc1, float Q, float bellPow = 1.0f) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    Biquad f;
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float x = (float)i / n;
        if ((i & 15) == 0) f.setBP(fc0 + (fc1 - fc0) * x, Q, sr);
        float env = std::pow(std::sin(PI * x), bellPow);
        float comp = std::sqrt(clampf((sr * 0.5f) / ((fc0 + (fc1 - fc0) * x) / Q), 1.0f, 60.0f)) * 0.55f;
        b[s + i] += f.process(R.f()) * comp * env * amp;
    }
}
static void noiseHP(Buf& b, int sr, Rng& R, float at, float dur, float amp, float fc, float decay) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    Biquad f; f.setHP(fc, 0.707f, sr);
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr;
        b[s + i] += f.process(R.f()) * std::exp(-t * decay) * amp;
    }
}
// noise through a two-stage lowpass whose cutoff decays fc0 -> fc1
static void noiseLP(Buf& b, int sr, Rng& R, float at, float dur, float amp, float fc0, float fc1, float sweep, float decay, float attack = 0.0008f) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    float y1 = 0, y2 = 0;
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr;
        float fc = fc1 + (fc0 - fc1) * std::exp(-t * sweep);
        float c = rcoef(fc, sr);
        y1 += (R.f() - y1) * c;
        y2 += (y1 - y2) * c;
        float comp = 0.9f / std::sqrt(std::max(c, 0.01f));
        b[s + i] += y2 * comp * std::exp(-t * decay) * std::min(1.0f, t / attack) * amp;
    }
}
// sine with exponential pitch sweep f0 -> f1
static void tone(Buf& b, int sr, float at, float dur, float amp, float f0, float f1, float sweep, float decay, float attack = 0.0004f) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    float ph = 0;
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr;
        float f = f1 + (f0 - f1) * std::exp(-t * sweep);
        ph += TAU * f / sr;
        b[s + i] += std::sin(ph) * std::exp(-t * decay) * std::min(1.0f, t / attack) * amp;
    }
}
// bank of decaying sinusoids (metal / wood / plastic resonances)
static void modes(Buf& b, int sr, float at, float amp, float f0, const float* ratio, const float* decay, const float* gain, int n, float decayScale = 1.0f) {
    int s = (int)(at * sr);
    for (int k = 0; k < n; k++) {
        float f = f0 * ratio[k];
        if (f > sr * 0.45f) continue;
        float d = decay[k] * decayScale;
        int len = (int)(std::min(8.0f / d, 1.5f) * sr);
        for (int i = 0; i < len && s + i < (int)b.size(); i++) {
            float t = (float)i / sr;
            b[s + i] += std::sin(TAU * f * t) * std::exp(-t * d) * gain[k] * amp;
        }
    }
}
static const float M_R[4] = {1.0f, 1.58f, 2.41f, 3.3f};
static const float M_D[4] = {110.0f, 160.0f, 240.0f, 320.0f};
static const float M_G[4] = {1.0f, 0.7f, 0.5f, 0.3f};
// small metallic/plastic tick
static void clack(Buf& b, int sr, Rng& R, float at, float amp, float f0, float decayScale = 1.0f) {
    noiseHP(b, sr, R, at, 0.012f, amp * 0.8f, f0 * 0.8f, 500.0f);
    modes(b, sr, at, amp * 0.45f, f0, M_R, M_D, M_G, 4, decayScale);
}
// scattered grains (gravel, sand, debris)
static void grains(Buf& b, int sr, Rng& R, float at, float dur, int count, float amp, float fc0, float fc1, float skew = 1.0f) {
    for (int k = 0; k < count; k++) {
        float t = at + dur * std::pow(R.u(), skew);
        noiseBand(b, sr, R, t, 0.008f, amp * R.r(0.4f, 1.0f), R.r(fc0, fc1), 0.8f, 520.0f, 0.0004f);
    }
}
// Friedlander pressure wave: sharp rise, exponential decay through zero into a
// negative undershoot. The undershoot is what noise-only blasts lack; it is the
// chest punch of a muzzle blast / explosion. td = positive-phase duration.
static void friedlander(Buf& b, int sr, float at, float amp, float td, float dur = 0.35f) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    float y = 0, c = rcoef(9000.0f, sr);   // one-pole cap: pressure, not white noise
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr, u = t / td;
        float p = (1.0f - u) * std::exp(-1.6f * u) * std::min(1.0f, t / 0.00015f);
        y += (p - y) * c;
        b[s + i] += y * amp;
    }
}
// ejected brass/hull ticking on the ground: 3 decaying modal pings, closing gaps
static void shellPing(Buf& b, int sr, Rng& R, float at, float f0, float amp) {
    float rr[4] = {1.0f, 2.32f, 3.9f, 5.7f}, dd[4] = {70, 95, 140, 200}, gg[4] = {1.0f, 0.55f, 0.35f, 0.2f};
    float t = at, a = amp;
    for (int k = 0; k < 3; k++) {
        modes(b, sr, t, a, f0 * R.r(0.97f, 1.04f), rr, dd, gg, 4);
        noiseHP(b, sr, R, t, 0.006f, a * 0.35f, 3500, 600);
        t += R.r(0.07f, 0.11f) * std::pow(0.62f, (float)k);
        a *= 0.5f;
    }
}
static void lpFilter(Buf& b, int sr, float fc, int stages = 1) {
    float c = rcoef(fc, sr);
    for (int st = 0; st < stages; st++) {
        float y = 0;
        for (float& v : b) { y += (v - y) * c; v = y; }
    }
}
static void saturate(Buf& b, float drive) {
    for (float& v : b) v = std::tanh(v * drive);
}
static void addDelayed(Buf& b, const Buf& src, int delay, float g) {
    for (size_t i = 0; i + delay < b.size() && i < src.size(); i++) b[i + delay] += src[i] * g;
}

static std::vector<short> finish(Buf& b, int sr, float peak, float fadeMs = 12.0f) {
    // DC blocker
    float x1 = 0, y1 = 0;
    for (float& v : b) { float y = v - x1 + 0.997f * y1; x1 = v; y1 = y; v = y; }
    float m = 0;
    for (float v : b) m = std::max(m, std::fabs(v));
    float g = m > 1e-6f ? peak / m : 0.0f;
    int fade = std::min((int)(fadeMs * 0.001f * sr), (int)b.size() / 2);
    std::vector<short> out(b.size());
    for (size_t i = 0; i < b.size(); i++) {
        float v = b[i] * g;
        int rem = (int)b.size() - 1 - (int)i;
        if (rem < fade) v *= 0.5f * (1.0f - std::cos(PI * (float)rem / fade));
        out[i] = (short)(clampf(v, -1.0f, 1.0f) * 32700.0f);
    }
    return out;
}

// ---------------------------------------------------------------------------------------
// formant voice (Rosenberg glottal pulse -> 3 parallel resonators)
// ---------------------------------------------------------------------------------------
struct Formants { float f1, f2, f3; };
static const Formants V_A = {730, 1090, 2440}, V_O = {570, 840, 2410}, V_E = {530, 1840, 2480},
                      V_I = {300, 2200, 2950}, V_UH = {540, 1200, 2400}, V_AE = {660, 1720, 2410};

static void voice(Buf& out, int sr, Rng& R, float at, float dur, float f0a, float f0b, Formants va, Formants vb,
                  float amp, float breath, float attack, float release, float vibDepth = 0.0f, float vibHz = 5.5f, float decay = 0.0f) {
    int n = (int)(dur * sr);
    Buf tmp(n, 0.0f);
    Biquad b1, b2, b3;
    float ph = 0, gPrev = 0, jit = 1.0f;
    const float tp = 0.4f, tn = 0.16f;
    for (int i = 0; i < n; i++) {
        float x = (float)i / n, t = (float)i / sr;
        if ((i & 31) == 0) {
            b1.setBP(va.f1 + (vb.f1 - va.f1) * x, 6.0f, sr);
            b2.setBP(va.f2 + (vb.f2 - va.f2) * x, 8.0f, sr);
            b3.setBP(va.f3 + (vb.f3 - va.f3) * x, 10.0f, sr);
        }
        float f0 = (f0a + (f0b - f0a) * x) * (1.0f + vibDepth * std::sin(TAU * vibHz * t)) * jit;
        ph += f0 / sr;
        if (ph >= 1.0f) { ph -= 1.0f; jit = 1.0f + 0.012f * R.f(); }
        float g;
        if (ph < tp) g = 0.5f * (1.0f - std::cos(PI * ph / tp));
        else if (ph < tp + tn) g = std::cos(PI * 0.5f * (ph - tp) / tn);
        else g = 0.0f;
        float d = (g - gPrev) * (sr / f0) * 0.4f;
        gPrev = g;
        float src = d + breath * R.f() * 0.5f;
        float y = b1.process(src) + 0.5f * b2.process(src) + 0.25f * b3.process(src);
        float env = std::min(1.0f, t / attack);
        env *= env;
        float rem = dur - t;
        if (rem < release) { float q = rem / release; env *= 0.5f * (1.0f - std::cos(PI * q)); }
        env *= std::exp(-t * decay);
        tmp[i] = y * env;
    }
    float m = 0;
    for (float v : tmp) m = std::max(m, std::fabs(v));
    if (m < 1e-6f) return;
    int s = (int)(at * sr);
    for (int i = 0; i < n && s + i < (int)out.size(); i++) out[s + i] += tmp[i] / m * amp;
}

// ---------------------------------------------------------------------------------------
// weapons: one parametric report recipe, per-class parameter table.
// Layers: striker click, Friedlander pressure wave, supersonic crack (HP noise,
// LP-capped; absent when suppressed/subsonic/flintlock), bang body, muzzle-gas
// jet (closing LP), chest thump + sub, diffuse tail, dark early reflections,
// then clean mechanics (action cycle) and shell ping on top. tanh glue is on
// the blast core only. Class identity is ONLY the table row.
// ---------------------------------------------------------------------------------------
enum GunMech { MECH_NONE, MECH_SLIDE, MECH_BOLT, MECH_BOLT_LOUD, MECH_BELT_CYCLE,
               MECH_PUMP_RATTLE, MECH_MANUAL, MECH_REVOLVER, MECH_ROTARY, MECH_TUBE };
struct GunParams {
    float dur, td;                                   // buffer seconds, pressure positive phase
    float crackAmp, crackFc, crackDecay;             // 0 amp = no crack
    float bangFc, bangDecay;
    float gasFc0, gasFc1, gasSweep, gasDecay;
    float thumpF0, thumpF1, thumpDecay;
    float subF, subAmp;                              // 0 amp = no sub
    float tailAmp, tailFc, tailDecay;
    float drive;
    int mech; float mechGain;
    float shellAt, shellF;                           // 0 = cases stay in the gun
    float dark;                                      // final LP cap Hz, 0 = none
};
static const GunParams GUN_AR       = {1.15f,.0014f, 1.15f,2000,330, 2900,105, 5500,450,32,12.5f, 165,58,16, 0,0,       .20f,1200,5.0f, 1.40f, MECH_BOLT,1.0f,       .32f,4200, 0};
static const GunParams GUN_PISTOL   = {0.75f,.0011f, 1.05f,2600,460, 3600,170, 6500,380,50,22,    200,85,28, 0,0,       .13f,1800,8.0f, 1.30f, MECH_SLIDE,1.0f,      .28f,5600, 0};
static const GunParams GUN_SMG      = {0.60f,.0009f, 0.95f,3000,520, 3900,210, 7000,420,60,30,    215,95,36, 0,0,       .10f,2000,10.f, 1.25f, MECH_BOLT,0.9f,       .20f,5800, 0};
static const GunParams GUN_ENEMY    = {0.95f,.0016f, 0.35f,1200,180, 1550,70,  2400,300,28,10,    120,42,12, 38,.25f,   .30f,900,4.5f,  1.20f, MECH_NONE,1.0f,       0,0,       2600};
static const GunParams GUN_BR_DMR   = {1.35f,.0017f, 1.15f,1750,280, 2500,88,  5000,400,26,10.5f, 148,52,13.5f,40,.30f,.22f,1100,4.2f, 1.42f, MECH_BOLT,1.0f,       .34f,4000, 0};
static const GunParams GUN_BOLT_SNP = {1.90f,.0024f, 1.25f,1500,220, 1900,60,  4200,300,20,7,     120,42,9,  38,.50f,   .26f,950,3.2f,  1.50f, MECH_MANUAL,0.55f,    .62f,3600, 0};
static const GunParams GUN_ANTI_MAT = {2.30f,.0030f, 1.30f,1250,180, 1550,48,  3600,240,16,5.5f, 105,36,7.5f,34,.65f,  .30f,800,2.6f,  1.55f, MECH_MANUAL,0.6f,     .70f,3200, 0};
static const GunParams GUN_LMG      = {1.25f,.0017f, 1.05f,1700,280, 2400,85,  4800,380,26,10,    140,50,13, 42,.35f,   .21f,1050,4.6f, 1.45f, MECH_BELT_CYCLE,1.15f,.30f,4000, 0};
static const GunParams GUN_ROTARY   = {0.55f,.0012f, 1.00f,2100,380, 3000,130, 5200,500,40,17,    175,70,22, 0,0,       .12f,1300,7.0f, 1.35f, MECH_ROTARY,1.0f,     .16f,4600, 0};
static const GunParams GUN_REVOLVER = {0.90f,.0013f, 1.10f,2300,400, 3200,145, 6000,360,44,18,    185,72,22, 44,.22f,   .15f,1500,6.5f, 1.38f, MECH_REVOLVER,1.0f,   0,0,       0};
static const GunParams GUN_PUMP_SG  = {1.50f,.0020f, 0.55f,1200,200, 1500,70,  3400,280,18,8.5f,  125,45,10, 40,.55f,   .24f,900,3.8f,  1.45f, MECH_PUMP_RATTLE,1.0f,0,0,       0};
static const GunParams GUN_AUTO_SG  = {1.30f,.0019f, 0.60f,1300,210, 1650,78,  3600,300,20,9.5f,  132,48,11, 41,.50f,   .22f,950,4.2f,  1.45f, MECH_BOLT,1.2f,       .38f,3000, 0};
static const GunParams GUN_SHOTGUN  = {1.45f,.0020f, 0.55f,1200,200, 1500,70,  3400,280,18,8.5f,  125,45,10, 40,.55f,   .24f,900,3.8f,  1.45f, MECH_BOLT,1.1f,       .42f,3000, 0};
static const GunParams GUN_GL       = {1.50f,.0026f, 0.18f,900,150,  1050,55,  2400,220,14,7,     100,40,9,  38,.45f,   .20f,750,3.6f,  1.30f, MECH_TUBE,1.0f,       0,0,       0};
static const GunParams GUN_RPG      = {2.20f,.0030f, 0.25f,900,150,  1100,55,  2600,220,12,6,     105,38,8,  36,.60f,   .22f,700,3.2f,  1.35f, MECH_NONE,1.0f,       0,0,       0};
static const GunParams GUN_FLINT    = {1.50f,.0018f, 0,0,0,          1700,65,  3000,320,16,9,     135,52,11, 44,.30f,   .22f,900,4.0f,  1.30f, MECH_NONE,1.0f,       0,0,       0};
// suppressed: no crack, short pressure phase, gas capped dark, mechanics forward
static const GunParams GUN_SUPP_RIFLE  = {0.80f,.0006f, 0,0,0, 950,130,  1500,300,45,20, 150,70,22, 0,0,      .05f,700,9.0f,  1.15f, MECH_BOLT_LOUD,1.0f, .30f,4200, 2600};
static const GunParams GUN_SUPP_SMG    = {0.65f,.0005f, 0,0,0, 1050,160, 1600,320,55,26, 165,80,28, 0,0,      .04f,750,11.f,  1.12f, MECH_BOLT_LOUD,0.9f, .22f,5600, 2800};
static const GunParams GUN_SUPP_PISTOL = {0.70f,.00055f,0,0,0, 1000,145, 1550,310,50,23, 160,75,25, 0,0,      .04f,720,10.f,  1.12f, MECH_SLIDE,1.9f,     .28f,5600, 2700};
static const GunParams GUN_SUPP_SNP    = {1.10f,.0009f, 0,0,0, 780,85,   1200,240,30,12, 118,48,14, 40,.25f,  .08f,600,6.0f,  1.18f, MECH_BOLT_LOUD,1.0f, .50f,3600, 2200};
static const GunParams GUN_SUPP_SG     = {1.00f,.0008f, 0,0,0, 820,95,   1300,260,34,14, 122,50,15, 41,.30f,  .07f,650,7.0f,  1.18f, MECH_BOLT_LOUD,1.1f, .42f,3000, 2300};

static void gunMechLayer(Buf& b, int sr, Rng& R, int mech, float at, float gain) {
    switch (mech) {
    case MECH_SLIDE:
        clack(b, sr, R, at + 0.045f, 0.30f * gain, R.r(2400, 3000), 1.2f);
        clack(b, sr, R, at + 0.105f, 0.42f * gain, R.r(2000, 2600), 1.3f);
        break;
    case MECH_BOLT: case MECH_BOLT_LOUD: case MECH_BELT_CYCLE: {
        float g = gain * (mech == MECH_BOLT_LOUD ? 1.9f : 1.0f);
        noiseSweep(b, sr, R, at + 0.02f, 0.05f, 0.16f * g, 900, 2600, 1.2f);   // carrier rasp
        clack(b, sr, R, at + 0.07f, 0.34f * g, R.r(1500, 2100), 1.6f);
        clack(b, sr, R, at + 0.13f, 0.40f * g, R.r(1400, 1900), 1.8f);
        if (mech == MECH_BELT_CYCLE) {                                          // belt links settling
            clack(b, sr, R, at + 0.05f, 0.14f * g, R.r(3000, 3800), 1.1f);
            clack(b, sr, R, at + 0.11f, 0.11f * g, R.r(2600, 3400), 1.2f);
        }
        break; }
    case MECH_PUMP_RATTLE:   // fore-end stir only; the rack itself is viewmodel-timed
        clack(b, sr, R, at + 0.03f, 0.20f * gain, R.r(1100, 1500), 1.5f);
        noiseSweep(b, sr, R, at + 0.05f, 0.09f, 0.13f * gain, 700, 1500, 1.1f);
        break;
    case MECH_MANUAL:        // soft bolt-lift tick; full cycle stays viewmodel-timed
        clack(b, sr, R, at + 0.50f, 0.30f * gain, R.r(1500, 1900), 1.6f);
        noiseSweep(b, sr, R, at + 0.56f, 0.12f, 0.16f * gain, 800, 2000, 1.2f);
        break;
    case MECH_REVOLVER:      // cylinder-gap side blast + ratchet as the cylinder indexes
        noiseHP(b, sr, R, at, 0.03f, 0.35f * gain, 3800, 260);
        for (int k = 0; k < 3; k++) clack(b, sr, R, at + 0.02f + 0.016f * k, 0.10f * gain, R.r(2600, 3400), 1.0f);
        break;
    case MECH_ROTARY:        // drive motor + barrel cluster spin under the report
        tone(b, sr, at, 0.30f, 0.10f * gain, 620, 940, 7, 6, 0.01f);
        tone(b, sr, at, 0.30f, 0.05f * gain, 1240, 1880, 7, 7, 0.01f);
        grains(b, sr, R, at + 0.01f, 0.22f, 10, 0.06f * gain, 2400, 4600);
        break;
    case MECH_TUBE: {        // launcher tube ring + breech tick
        float rr[3] = {1.0f, 2.4f, 4.1f}, dd[3] = {30, 55, 90}, gg[3] = {1.0f, 0.5f, 0.25f};
        modes(b, sr, at, 0.16f * gain, R.r(500, 620), rr, dd, gg, 3);
        clack(b, sr, R, at + 0.18f, 0.18f * gain, R.r(1200, 1600), 1.5f);
        break; }
    default: break;
    }
}

// The report itself. `at` lets the flintlock hang-fire offset its boom.
static void synthGunReport(Buf& b, int sr, Rng& R, const GunParams& p, float at = 0.0f) {
    Buf core = mk(sr, p.dur);
    float bright = R.r(0.88f, 1.18f);
    clack(core, sr, R, 0.0f, 0.22f, R.r(2600, 3400), 1.0f);                    // striker / hammer
    friedlander(core, sr, 0.001f, 1.15f, p.td * R.r(0.9f, 1.12f));
    if (p.crackAmp > 0) {                                                      // supersonic crack, HF-capped
        Buf crack = mk(sr, 0.04f);
        noiseHP(crack, sr, R, 0, 0.03f, p.crackAmp * 0.8f * bright, p.crackFc * R.r(0.9f, 1.12f), p.crackDecay);
        lpFilter(crack, sr, 8500, 1);
        for (size_t i = 0; i < crack.size() && i < core.size(); i++) core[i] += crack[i];
    }
    noiseBand(core, sr, R, 0, 0.08f, 0.82f, p.bangFc * R.r(0.9f, 1.1f), 0.9f, p.bangDecay);   // bang body
    noiseLP(core, sr, R, 0, 0.75f, 1.10f, p.gasFc0 * bright, p.gasFc1, p.gasSweep, p.gasDecay); // gas jet
    tone(core, sr, 0, 0.40f, 1.18f, p.thumpF0, p.thumpF1, 26, p.thumpDecay);   // chest thump
    tone(core, sr, 0, 0.18f, 0.32f, p.thumpF0 * 2.6f, p.thumpF1 * 2.2f, 26, p.thumpDecay * 2);
    if (p.subAmp > 0) tone(core, sr, 0, 0.70f, p.subAmp, p.subF * 1.6f, p.subF, 6, 5.5f);
    if (p.tailAmp > 0) noiseLP(core, sr, R, 0.012f, p.dur - 0.02f, p.tailAmp, p.tailFc * R.r(0.85f, 1.2f), 250, 4.5f, p.tailDecay, 0.014f);
    if (p.dark > 0) lpFilter(core, sr, p.dark, 2);                             // can / distance darkness
    saturate(core, p.drive);
    // dark early reflections (courtyard slap), quieter for suppressed/distant
    float refl = p.crackAmp > 0 ? 1.0f : 0.4f;
    const float delays[3] = {0.043f, 0.091f, 0.147f}, gains[3] = {0.085f, 0.048f, 0.023f};
    for (int tap = 0; tap < 3; tap++) {
        Buf slap = core; lpFilter(slap, sr, 1900.0f / (1.0f + tap * 0.45f), 2);
        int d = (int)(delays[tap] * R.r(0.92f, 1.08f) * sr);
        for (size_t i = 0; i + d < core.size(); i++)
            core[i + d] += slap[i] * gains[tap] * refl * std::exp(-(float)i / sr * 6.0f);
    }
    int s = (int)(at * sr);
    for (size_t i = 0; i < core.size() && s + (int)i < (int)b.size(); i++) b[s + i] += core[i];
    gunMechLayer(b, sr, R, p.mech, at, p.mechGain);                            // clean, unsaturate
    if (p.shellAt > 0) shellPing(b, sr, R, at + p.shellAt * R.r(0.85f, 1.2f), p.shellF, 0.085f);
}
static Buf synthGunClass(int sr, int var, const GunParams& p, uint32_t seed) {
    Rng R(seed + var * 37);
    Buf b = mk(sr, p.dur);
    synthGunReport(b, sr, R, p);
    return b;
}
static Buf synthRifle(int sr, int var)  { return synthGunClass(sr, var, GUN_AR, 1000); }
static Buf synthPistol(int sr, int var) { return synthGunClass(sr, var, GUN_PISTOL, 2000); }
static Buf synthEnemyShot(int sr, int var) {
    Rng R(3000 + var * 43);
    Buf b = mk(sr, GUN_ENEMY.dur);
    synthGunReport(b, sr, R, GUN_ENEMY);
    Buf echo = b; lpFilter(echo, sr, 1100, 2);                                 // distant double echo
    addDelayed(b, echo, (int)(R.r(0.075f, 0.1f) * sr), 0.30f);
    addDelayed(b, echo, (int)(R.r(0.17f, 0.23f) * sr), 0.17f);
    return b;
}
// Flint-Knock: cock falls, flint strikes steel, pan powder fizzes through a
// 90-140 ms hang-fire, then the black-powder boom (no crack, wide gas).
static Buf synthFlintlock(int sr, int var) {
    Rng R(14000 + var * 37);
    Buf b = mk(sr, 1.75f);
    clack(b, sr, R, 0.0f, 0.50f, R.r(1900, 2300), 1.3f);
    noiseHP(b, sr, R, 0.0f, 0.05f, 0.30f, 5200, 90);                           // sparks
    noiseSweep(b, sr, R, 0.01f, 0.13f, 0.34f, 2600, 5200, 1.0f);              // pan fizz
    grains(b, sr, R, 0.01f, 0.12f, 18, 0.12f, 3000, 7000);
    synthGunReport(b, sr, R, GUN_FLINT, R.r(0.09f, 0.14f));                    // hang-fire, then boom
    return b;
}
// RPG: backblast report + sustained rocket motor (gas jet closing as it leaves,
// crackle, low motor tone). The 40mm grenade launcher is GUN_GL alone: a thump.
static Buf synthRpgLaunch(int sr, int var) {
    Rng R(14100 + var * 37);
    Buf b = mk(sr, GUN_RPG.dur);
    synthGunReport(b, sr, R, GUN_RPG);
    noiseLP(b, sr, R, 0.02f, 1.5f, 0.50f, 2400, 500, 1.8f, 1.6f, 0.03f);       // motor jet
    noiseHP(b, sr, R, 0.02f, 0.8f, 0.12f, 4000, 3.5f);
    grains(b, sr, R, 0.05f, 0.7f, 26, 0.10f, 900, 3400, 1.4f);                 // motor crackle
    tone(b, sr, 0.02f, 1.2f, 0.18f, 90, 55, 1.5f, 1.8f, 0.04f);
    return b;
}

static Buf synthRifleTail(int sr, int var) {
    Rng R(4000 + var * 53);
    Buf b = mk(sr, 2.0f);
    float rt = R.r(2.2f, 2.9f);
    noiseLP(b, sr, R, 0.055f, 1.85f, 0.34f, 2900, 480, 2.6f, rt, 0.035f);          // restrained diffuse tail
    int taps = 7;
    float tt = 0.04f;
    for (int k = 0; k < taps; k++) {                                                 // discrete reflections
        tt += R.r(0.035f, 0.11f);
        float g = std::exp(-tt * 3.2f) * R.r(0.5f, 1.0f);
        noiseLP(b, sr, R, tt, 0.095f, 0.72f * g, 2700, 420, 20, 26.0f, 0.0015f);
    }
    return b;
}
static Buf synthExplosion(int sr, int var) {
    Rng R(5000 + var * 61);
    Buf b = mk(sr, 3.1f);
    friedlander(b, sr, 0.0f, 1.5f, 0.018f, 0.8f);                             // blast pressure wave
    noiseHP(b, sr, R, 0, 0.05f, 0.9f, 700, 90);
    noiseLP(b, sr, R, 0, 1.8f, 1.25f, 3200, 160, 2.5f, 2.7f);                 // gas / fireball roar
    tone(b, sr, 0, 2.0f, 1.1f, R.r(82, 94), R.r(24, 29), 3.0f, 1.5f);         // sub sweep
    tone(b, sr, 0, 0.5f, 0.5f, 180, 60, 14, 8);
    for (int k = 0; k < 22; k++) {                                             // debris
        float t = 0.1f + 1.7f * std::pow(R.u(), 1.4f);
        noiseBand(b, sr, R, t, 0.05f, 0.18f * std::exp(-t * 1.4f), R.r(700, 3200), 1.0f, 70);
    }
    grains(b, sr, R, 0.15f, 1.6f, 30, 0.07f, 1200, 5200, 1.5f);
    noiseLP(b, sr, R, 0.03f, 2.9f, 0.16f, 1100, 220, 2.2f, 2.8f, 0.03f);      // diffuse tail
    saturate(b, 1.25f);
    Buf echo = b; lpFilter(echo, sr, 800, 2);
    addDelayed(b, echo, (int)(R.r(0.19f, 0.25f) * sr), 0.25f);
    addDelayed(b, echo, (int)(R.r(0.42f, 0.52f) * sr), 0.12f);
    return b;
}

// ---------------------------------------------------------------------------------------
// weapon handling (mechanical)
// ---------------------------------------------------------------------------------------
static void layerMagOut(Buf& b, int sr, Rng& R, float at) {
    float f = R.r(2600, 3400);
    clack(b, sr, R, at, 0.55f, f, 1.2f);                                    // release button click
    noiseSweep(b, sr, R, at + 0.025f, R.r(0.11f, 0.16f), 0.30f, 1000, 2400, 1.3f);   // metal on metal slide
    float d = at + R.r(0.17f, 0.22f);
    tone(b, sr, d, 0.1f, 0.3f, 170, 90, 40, 42);                            // mag drops free
    noiseLP(b, sr, R, d, 0.06f, 0.3f, 1500, 400, 60, 55);
    clack(b, sr, R, d, 0.22f, R.r(1500, 2000), 1.5f);
    grains(b, sr, R, at + 0.03f, 0.12f, 5, 0.05f, 2200, 4600);              // loose rounds rattle
    { float rr[3] = {1.0f, 2.7f, 4.9f}, dd[3] = {26, 44, 70}, gg[3] = {1.0f, 0.5f, 0.25f};
      modes(b, sr, d, 0.07f, R.r(800, 980), rr, dd, gg, 3); }               // mag spring settling
}
static void layerMagIn(Buf& b, int sr, Rng& R, float at) {
    noiseSweep(b, sr, R, at, R.r(0.07f, 0.1f), 0.25f, 800, 1800, 1.2f);     // sliding in
    float s = at + 0.085f;
    tone(b, sr, s, 0.12f, 0.8f, 150, 85, 40, 38);                            // thunk
    noiseLP(b, sr, R, s, 0.08f, 0.5f, 1800, 350, 60, 40);
    clack(b, sr, R, s, 0.5f, R.r(1800, 2400), 1.3f);                         // seat
    clack(b, sr, R, s + R.r(0.09f, 0.13f), 0.4f, R.r(3000, 3800), 0.9f);    // latch click
    { float rr[3] = {1.0f, 2.7f, 4.9f}, dd[3] = {26, 44, 70}, gg[3] = {1.0f, 0.5f, 0.25f};
      modes(b, sr, s + 0.02f, 0.10f, R.r(820, 960), rr, dd, gg, 3); }       // follower spring "sproing"
    clack(b, sr, R, s + 0.035f, 0.16f, R.r(2600, 3400), 1.0f);               // top round nudged
}
static void layerBolt(Buf& b, int sr, Rng& R, float at, bool big) {
    float f = R.r(1500, 2100);
    noiseSweep(b, sr, R, at, 0.05f, 0.22f, 900, 2600, 1.2f);                 // rasp as it is pulled
    clack(b, sr, R, at + 0.045f, 0.65f, f, 1.6f);                            // clack 1: back
    float g = at + R.r(0.15f, 0.2f);
    tone(b, sr, g, 0.1f, 0.4f, 220, 120, 45, 40);
    clack(b, sr, R, g, 0.95f, f * R.r(0.85f, 1.05f), 2.0f);                  // clack 2: forward
    if (big) clack(b, sr, R, g + 0.02f, 0.4f, f * 1.7f, 2.5f);
    { float rr[3] = {1.0f, 2.7f, 4.9f}, dd[3] = {30, 50, 80}, gg[3] = {1.0f, 0.5f, 0.25f};
      modes(b, sr, at + 0.05f, 0.08f, R.r(700, 860), rr, dd, gg, 3); }       // recoil spring
    grains(b, sr, R, at + 0.02f, 0.16f, 4, 0.04f, 2000, 4200);               // action rattle
}
static void layerSlide(Buf& b, int sr, Rng& R, float at) {
    noiseSweep(b, sr, R, at, 0.06f, 0.35f, 1400, 3200, 1.0f);
    clack(b, sr, R, at + 0.055f, 0.55f, R.r(2500, 3200), 1.2f);
    float g = at + R.r(0.11f, 0.14f);
    tone(b, sr, g, 0.08f, 0.3f, 260, 140, 50, 50);
    clack(b, sr, R, g, 0.8f, R.r(2000, 2600), 1.3f);
    { float rr[3] = {1.0f, 2.7f, 4.9f}, dd[3] = {34, 56, 88}, gg[3] = {1.0f, 0.5f, 0.25f};
      modes(b, sr, at + 0.06f, 0.06f, R.r(950, 1150), rr, dd, gg, 3); }     // recoil spring
}
static Buf synthMagOut(int sr, int var) { Rng R(6000 + var * 17); Buf b = mk(sr, 0.5f); layerMagOut(b, sr, R, 0.0f); return b; }
static Buf synthMagIn(int sr, int var)  { Rng R(6100 + var * 17); Buf b = mk(sr, 0.45f); layerMagIn(b, sr, R, 0.0f); return b; }
static Buf synthBolt(int sr, int var)   { Rng R(6200 + var * 17); Buf b = mk(sr, 0.5f); layerBolt(b, sr, R, 0.0f, true); return b; }
static Buf synthSlide(int sr, int var)  { Rng R(6300 + var * 17); Buf b = mk(sr, 0.33f); layerSlide(b, sr, R, 0.0f); return b; }
// Belt/box feed (LMG, rotary): cover latch, belt slap + link rattle, feed tray,
// charging handle. Played at the reload commit/charge moment.
static Buf synthReloadBelt(int sr, int var) {
    Rng R(14200 + var * 17);
    Buf b = mk(sr, 0.85f);
    clack(b, sr, R, 0.0f, 0.55f, R.r(1500, 1900), 1.6f);                      // feed cover latch
    noiseSweep(b, sr, R, 0.03f, 0.16f, 0.28f, 700, 1800, 1.1f);               // belt dragged across tray
    for (int k = 0; k < 7; k++)                                               // links settling
        clack(b, sr, R, 0.05f + 0.028f * k + R.r(0.0f, 0.012f), R.r(0.10f, 0.22f), R.r(2800, 4200), 1.0f);
    tone(b, sr, 0.20f, 0.10f, 0.45f, 150, 85, 40, 38);                        // box seated
    clack(b, sr, R, 0.20f, 0.50f, R.r(1300, 1700), 1.7f);
    layerBolt(b, sr, R, 0.34f, true);                                         // charging handle
    return b;
}
// Revolver: cylinder swings out on its crane, ejector star punches cases free,
// speedloader seats, cylinder closes and locks.
static Buf synthReloadCylinder(int sr, int var) {
    Rng R(14300 + var * 17);
    Buf b = mk(sr, 0.80f);
    clack(b, sr, R, 0.0f, 0.45f, R.r(2200, 2800), 1.2f);                      // cylinder release
    noiseSweep(b, sr, R, 0.02f, 0.10f, 0.20f, 900, 2100, 1.2f);               // crane swing
    clack(b, sr, R, 0.13f, 0.55f, R.r(1700, 2200), 1.4f);                     // ejector star
    for (int k = 0; k < 4; k++) shellPing(b, sr, R, 0.16f + 0.05f * k, R.r(3800, 4800), 0.10f);  // cases fall
    noiseSweep(b, sr, R, 0.34f, 0.08f, 0.18f, 800, 1700, 1.1f);               // speedloader in
    tone(b, sr, 0.43f, 0.09f, 0.40f, 170, 95, 42, 42);
    clack(b, sr, R, 0.43f, 0.45f, R.r(1900, 2500), 1.3f);
    clack(b, sr, R, 0.56f, 0.65f, R.r(1500, 2000), 1.6f);                     // cylinder closes, locks
    clack(b, sr, R, 0.60f, 0.25f, R.r(3000, 3800), 0.9f);
    return b;
}
// Energy cell (SP-04): release, spent cell out, fresh cell seats, charge whine
// rising to a ready chirp.
static Buf synthReloadCell(int sr, int var) {
    Rng R(14400 + var * 17);
    Buf b = mk(sr, 0.85f);
    clack(b, sr, R, 0.0f, 0.40f, R.r(2400, 3000), 1.1f);                      // cell release
    noiseSweep(b, sr, R, 0.03f, 0.12f, 0.22f, 1400, 2600, 1.2f);              // cell slides out
    tone(b, sr, 0.16f, 0.08f, 0.25f, 320, 180, 45, 55);                       // spent cell set down
    noiseSweep(b, sr, R, 0.28f, 0.10f, 0.22f, 1100, 2200, 1.2f);              // fresh cell in
    clack(b, sr, R, 0.39f, 0.50f, R.r(2000, 2600), 1.3f);                     // seat + latch
    tone(b, sr, 0.42f, 0.34f, 0.16f, 620, 1860, 5.5f, 2.2f, 0.01f);           // charge whine
    tone(b, sr, 0.42f, 0.34f, 0.07f, 1240, 3720, 5.5f, 3.0f, 0.01f);
    tone(b, sr, 0.72f, 0.10f, 0.22f, 2340, 2340, 1, 26, 0.002f);              // ready
    return b;
}
// Break-open / single-load launcher: breech breaks, spent casing ejects, round
// slides home, breech closes with a heavy lock.
static Buf synthReloadBreech(int sr, int var) {
    Rng R(14500 + var * 17);
    Buf b = mk(sr, 0.85f);
    clack(b, sr, R, 0.0f, 0.60f, R.r(1200, 1600), 1.7f);                      // breech breaks open
    noiseSweep(b, sr, R, 0.02f, 0.12f, 0.24f, 600, 1400, 1.1f);
    shellPing(b, sr, R, 0.15f, R.r(2400, 3000), 0.14f);                       // casing out
    noiseSweep(b, sr, R, 0.30f, 0.14f, 0.26f, 500, 1100, 1.0f);               // round slides home
    tone(b, sr, 0.45f, 0.10f, 0.50f, 140, 80, 40, 40);
    clack(b, sr, R, 0.45f, 0.45f, R.r(1400, 1800), 1.6f);                     // round seated
    tone(b, sr, 0.58f, 0.12f, 0.65f, 120, 65, 38, 34);
    clack(b, sr, R, 0.58f, 0.85f, R.r(1050, 1400), 2.0f);                     // breech closes + locks
    clack(b, sr, R, 0.63f, 0.30f, R.r(2400, 3200), 1.0f);
    return b;
}
// body sliding on the ground: cloth and kit scraping, fading over the length of the slide
static Buf synthBodySlide(int sr, int var) {
    Rng R(12000 + var * 17);
    Buf b = mk(sr, 0.85f);
    tone(b, sr, 0, 0.1f, 0.5f, 105, 55, 35, 35);                              // hip touches down
    noiseLP(b, sr, R, 0, 0.8f, 0.55f, 2600, 700, 3.0f, 3.2f, 0.03f);          // body scrape
    noiseSweep(b, sr, R, 0.02f, 0.55f, 0.35f, 1800, 600, 0.6f);               // cloth
    grains(b, sr, R, 0.03f, 0.6f, 40, 0.16f, 1400, 4200, 1.6f);               // grit
    clack(b, sr, R, R.r(0.04f, 0.09f), 0.12f, R.r(1200, 1800), 1.2f);         // gear
    return b;
}
// climbing a ledge: two hand slaps, effort of cloth and kit
static Buf synthMantle(int sr, int var) {
    Rng R(12100 + var * 17);
    Buf b = mk(sr, 0.55f);
    float second = R.r(0.07f, 0.10f);
    for (int hand = 0; hand < 2; hand++) {
        float at = hand ? second : 0.0f;
        noiseBand(b, sr, R, at, 0.045f, 0.7f, R.r(1100, 1600), 0.9f, 90);
        tone(b, sr, at, 0.07f, 0.45f, 130, 75, 40, 45);
    }
    noiseSweep(b, sr, R, 0.1f, 0.35f, 0.4f, 450, 1300, 0.7f);                 // cloth dragging over the lip
    clack(b, sr, R, R.r(0.16f, 0.24f), 0.16f, R.r(1400, 2200), 1.3f);
    clack(b, sr, R, R.r(0.28f, 0.36f), 0.12f, R.r(1100, 1800), 1.3f);
    return b;
}
// gun bash: a heavy, low whoosh with the weapon rattling (no blade ring)
static Buf synthBashSwing(int sr, int var) {
    Rng R(12200 + var * 17);
    Buf b = mk(sr, 0.34f);
    noiseSweep(b, sr, R, 0.03f, 0.2f, 0.8f, 220, R.r(900, 1200), 0.8f, 1.4f);
    clack(b, sr, R, 0.0f, 0.18f, R.r(1500, 2100), 1.3f);
    clack(b, sr, R, R.r(0.08f, 0.13f), 0.12f, R.r(1800, 2500), 1.3f);
    return b;
}
// gun bash connecting: body thud, stock crack, weapon rattle
static Buf synthBashHit(int sr, int var) {
    Rng R(12300 + var * 17);
    Buf b = mk(sr, 0.3f);
    tone(b, sr, 0, 0.18f, 1.0f, R.r(150, 185), 55, 35, 24);
    noiseLP(b, sr, R, 0, 0.1f, 0.8f, 2200, 300, 45, 38);
    noiseBand(b, sr, R, 0, 0.025f, 0.6f, R.r(1900, 2600), 1.2f, 160);
    clack(b, sr, R, 0.004f, 0.5f, R.r(1100, 1500), 1.4f);
    clack(b, sr, R, R.r(0.05f, 0.08f), 0.2f, R.r(2000, 2800), 1.2f);
    return b;
}
static Buf synthReload(int sr, int var) {
    Rng R(6400 + var * 17);
    Buf b = mk(sr, 1.75f);
    layerMagOut(b, sr, R, 0.05f);
    noiseSweep(b, sr, R, 0.5f, 0.25f, 0.12f, 500, 1100, 0.7f);              // cloth / hand movement
    layerMagIn(b, sr, R, 0.78f);
    layerBolt(b, sr, R, 1.18f, false);
    return b;
}
static Buf synthEquip(int sr, int var) {
    Rng R(6500 + var * 19);
    Buf b = mk(sr, 0.42f);
    noiseSweep(b, sr, R, 0.0f, 0.2f, 0.35f, 500, 1300, 0.7f);                // cloth
    tone(b, sr, 0.0f, 0.08f, 0.35f, 130, 80, 40, 45);
    int n = 3 + (int)(R.u() * 3);
    for (int k = 0; k < n; k++) clack(b, sr, R, R.r(0.02f, 0.2f), R.r(0.1f, 0.35f), R.r(1400, 3200), 1.4f);   // gear rattle
    clack(b, sr, R, R.r(0.2f, 0.26f), 0.4f, R.r(2000, 2600), 1.6f);
    return b;
}
static Buf synthEmpty(int sr, int var) {
    Rng R(6600 + var * 23);
    Buf b = mk(sr, 0.16f);
    clack(b, sr, R, 0.0f, 0.9f, R.r(2300, 3100), 0.9f);
    tone(b, sr, 0.0f, 0.04f, 0.25f, 200, 120, 60, 80);
    clack(b, sr, R, R.r(0.05f, 0.07f), 0.25f, R.r(1600, 2000), 0.8f);
    return b;
}
static Buf synthKnife(int sr, int var) {
    Rng R(6700 + var * 29);
    Buf b = mk(sr, 0.38f);
    float f0 = R.r(500, 800), f1 = R.r(2600, 3800);
    noiseSweep(b, sr, R, 0.0f, R.r(0.16f, 0.22f), 0.8f, f0, f1, 0.9f, 1.4f);   // swish
    noiseSweep(b, sr, R, 0.02f, 0.14f, 0.25f, 300, 700, 0.8f);
    tone(b, sr, 0.0f, 0.15f, 0.12f, 140, 100, 8, 20);
    return b;
}

// ---------------------------------------------------------------------------------------
// hits / UI
// ---------------------------------------------------------------------------------------
static Buf synthHit(int sr, int var) {
    Rng R(7000 + var * 31);
    Buf b = mk(sr, 0.14f);
    float f = R.r(1450, 1950);
    tone(b, sr, 0, 0.1f, 0.5f, f * 1.05f, f, 30, 50);
    noiseBand(b, sr, R, 0, 0.03f, 0.35f, f * 1.3f, 1.5f, 110);
    tone(b, sr, 0, 0.05f, 0.35f, 130, 80, 40, 60);
    return b;
}
static Buf synthHeadshot(int sr, int var) {
    Rng R(7100 + var * 31);
    Buf b = mk(sr, 0.34f);
    float f = R.r(2050, 2600);
    tone(b, sr, 0, 0.3f, 0.5f, f * 1.5f, f, 9, 14);
    float rr[3] = {1.0f, 1.51f, 2.17f}, dd[3] = {18, 26, 38}, gg[3] = {0.5f, 0.35f, 0.2f};
    modes(b, sr, 0, 0.7f, f * 0.9f, rr, dd, gg, 3);
    noiseBand(b, sr, R, 0, 0.025f, 0.5f, 3400, 1.2f, 150);
    tone(b, sr, 0, 0.06f, 0.4f, 150, 85, 40, 50);
    return b;
}
static Buf synthUI(int sr, int var) {
    Rng R(7200 + var * 31);
    Buf b = mk(sr, 0.12f);
    float f = 840.0f * std::pow(2.0f, (var - 1) * 1.0f / 12.0f);
    tone(b, sr, 0, 0.11f, 0.5f, f, f, 1, 30);
    tone(b, sr, 0, 0.06f, 0.15f, f * 2, f * 2, 1, 45);
    return b;
}
static Buf synthBounce(int sr, int var) {
    Rng R(7300 + var * 31);
    Buf b = mk(sr, 0.3f);
    float f = R.r(900, 1500);
    clack(b, sr, R, 0, 0.7f, f, 1.8f);
    tone(b, sr, 0, 0.1f, 0.4f, 180, 100, 40, 40);
    noiseLP(b, sr, R, 0, 0.05f, 0.25f, 1500, 400, 50, 50);
    return b;
}
static Buf synthPickup(int sr, int var) {
    Rng R(7400 + var * 31);
    Buf b = mk(sr, 0.36f);
    float base = 660.0f * std::pow(2.0f, (var - 1) * 2.0f / 12.0f);
    for (int k = 0; k < 2; k++) {
        float at = k * 0.1f, f = base * (k == 0 ? 1.0f : 1.5f);
        tone(b, sr, at, 0.22f, 0.5f, f, f, 1, 16);
        tone(b, sr, at, 0.12f, 0.15f, f * 2.0f, f * 2.0f, 1, 28);
        tone(b, sr, at, 0.08f, 0.06f, f * 3.0f, f * 3.0f, 1, 40);
    }
    return b;
}

// ---------------------------------------------------------------------------------------
// footsteps by surface
// ---------------------------------------------------------------------------------------
enum Surf { S_CONCRETE, S_METAL, S_SAND, S_WOOD, S_GROUND, S_ASPHALT };

static void stepHit(Buf& b, int sr, Rng& R, int surf, float at, float amp, bool heel) {
    float lo = heel ? 1.0f : 1.35f;   // toe is higher / lighter
    switch (surf) {
    case S_CONCRETE:
        tone(b, sr, at, 0.08f, 0.55f * amp, 100 * lo, 58 * lo, 40, 38);
        noiseBand(b, sr, R, at, 0.05f, 0.75f * amp, R.r(1500, 2300), 1.0f, 90);
        noiseHP(b, sr, R, at, 0.01f, 0.45f * amp, 2600, 420);
        grains(b, sr, R, at + 0.01f, 0.05f, 3, 0.1f * amp, 2500, 5000);
        break;
    case S_METAL: {
        float f = R.r(380, 560) * (heel ? 1.0f : 1.2f);
        float rr[5] = {1.0f, 2.32f, 3.71f, 5.12f, 6.9f}, dd[5] = {22, 30, 45, 60, 85}, gg[5] = {1.0f, 0.6f, 0.45f, 0.3f, 0.2f};
        modes(b, sr, at, 0.55f * amp, f, rr, dd, gg, 5);
        tone(b, sr, at, 0.07f, 0.45f * amp, 90 * lo, 60 * lo, 40, 45);
        noiseBand(b, sr, R, at, 0.03f, 0.5f * amp, 1800, 0.9f, 140);
        noiseHP(b, sr, R, at, 0.008f, 0.4f * amp, 3000, 500);
        break; }
    case S_SAND:
        grains(b, sr, R, at, 0.15f, heel ? 26 : 14, 0.55f * amp, 1200, 3800, 1.6f);
        noiseLP(b, sr, R, at, 0.12f, 0.45f * amp, 700, 250, 30, 28);
        tone(b, sr, at, 0.08f, 0.2f * amp, 70 * lo, 48 * lo, 30, 35);
        break;
    case S_WOOD: {
        float f = R.r(165, 235) * (heel ? 1.0f : 1.12f);
        float rr[4] = {1.0f, 1.9f, 2.9f, 4.3f}, dd[4] = {32, 50, 75, 110}, gg[4] = {1.0f, 0.55f, 0.4f, 0.22f};
        modes(b, sr, at, 0.6f * amp, f, rr, dd, gg, 4);
        noiseBand(b, sr, R, at, 0.04f, 0.5f * amp, 800, 1.6f, 100);
        tone(b, sr, at, 0.07f, 0.5f * amp, 95 * lo, 60 * lo, 40, 40);
        noiseHP(b, sr, R, at, 0.006f, 0.25f * amp, 2500, 600);
        break; }
    case S_GROUND:
        noiseLP(b, sr, R, at, 0.12f, 0.9f * amp, 950, 240, 40, 36);
        tone(b, sr, at, 0.1f, 0.75f * amp, 80 * lo, 48 * lo, 32, 30);
        grains(b, sr, R, at, 0.06f, 7, 0.16f * amp, 1200, 2600);
        break;
    case S_ASPHALT:
    default:
        noiseBand(b, sr, R, at, 0.06f, 0.6f * amp, R.r(900, 1300), 0.9f, 70);
        tone(b, sr, at, 0.08f, 0.6f * amp, 85 * lo, 55 * lo, 38, 36);
        noiseHP(b, sr, R, at, 0.01f, 0.25f * amp, 2000, 380);
        grains(b, sr, R, at + 0.005f, 0.1f, 12, 0.14f * amp, 2400, 4200);   // grit
        break;
    }
}
static Buf synthStep(int sr, int surf, int var) {
    Rng R(8000 + surf * 211 + var * 13);
    Buf b = mk(sr, surf == S_METAL ? 0.55f : 0.32f);
    float toeAt = R.r(0.05f, 0.085f);
    stepHit(b, sr, R, surf, 0.0f, R.r(0.85f, 1.0f), true);                  // heel
    stepHit(b, sr, R, surf, toeAt, R.r(0.45f, 0.6f), false);                // toe
    noiseSweep(b, sr, R, 0.0f, 0.18f, 0.05f, 450, 1100, 0.7f);              // cloth / kit, ~-18 dB
    clack(b, sr, R, R.r(0.03f, 0.09f), 0.05f, R.r(1300, 2100), 1.2f);       // gear tick
    return b;
}
static Buf synthEnemyStep(int sr, int var) {
    Rng R(8500 + var * 13);
    Buf b = mk(sr, 0.36f);
    float amp = R.r(0.85f, 1.0f);
    tone(b, sr, 0, 0.12f, 1.0f * amp, 78, 44, 30, 26);                       // heavy boot
    noiseLP(b, sr, R, 0, 0.14f, 0.8f * amp, 1300, 280, 30, 30);
    grains(b, sr, R, 0.0f, 0.05f, 5, 0.15f, 1500, 3000);
    clack(b, sr, R, R.r(0.015f, 0.04f), 0.14f, R.r(1200, 2000), 1.2f);      // gear
    clack(b, sr, R, R.r(0.06f, 0.1f), 0.1f, R.r(1000, 1800), 1.2f);
    float toe = R.r(0.1f, 0.13f);
    tone(b, sr, toe, 0.08f, 0.5f * amp, 95, 55, 30, 40);
    noiseLP(b, sr, R, toe, 0.08f, 0.4f * amp, 1500, 300, 30, 40);
    return b;
}

// ---------------------------------------------------------------------------------------
// bullet impacts by surface
// ---------------------------------------------------------------------------------------
static Buf synthImpact(int sr, int surf, int var) {
    Rng R(9000 + surf * 257 + var * 19);
    Buf b = mk(sr, surf == S_METAL ? 0.7f : 0.3f);
    switch (surf) {
    case S_CONCRETE:
        noiseHP(b, sr, R, 0, 0.03f, 1.0f, R.r(1800, 2600), 300);
        noiseBand(b, sr, R, 0, 0.06f, 0.8f, R.r(3200, 4200), 2.0f, 100);
        tone(b, sr, 0, 0.08f, 0.35f, 140, 80, 40, 55);
        grains(b, sr, R, 0.02f, 0.12f, 7 + var, 0.3f, 1800, 5200, 1.3f);       // chips / dust
        break;
    case S_METAL: {
        float f = R.r(1500, 2300);
        float rr[4] = {1.0f, 1.62f, 2.45f, 3.4f}, dd[4] = {14, 20, 28, 40}, gg[4] = {1.0f, 0.7f, 0.5f, 0.3f};
        modes(b, sr, 0, 0.7f, f, rr, dd, gg, 4);
        noiseHP(b, sr, R, 0, 0.012f, 0.9f, 3000, 450);
        if (var % 2 == 0)   // ricochet whine
            tone(b, sr, 0.012f, 0.5f, 0.28f, R.r(4200, 5200), R.r(1500, 2600), 9, 7.5f, 0.002f);
        tone(b, sr, 0, 0.05f, 0.25f, 200, 110, 50, 70);
        break; }
    case S_SAND:
        noiseLP(b, sr, R, 0, 0.22f, 0.9f, 1400, 350, 18, 17, 0.004f);           // puff
        noiseBand(b, sr, R, 0, 0.03f, 0.35f, 2800, 0.8f, 120);
        grains(b, sr, R, 0.01f, 0.14f, 9, 0.18f, 1500, 4000);
        tone(b, sr, 0, 0.1f, 0.2f, 90, 55, 30, 30);
        break;
    case S_WOOD: {
        float f = R.r(230, 340);
        float rr[4] = {1.0f, 2.1f, 3.4f, 5.0f}, dd[4] = {40, 65, 95, 140}, gg[4] = {1.0f, 0.6f, 0.4f, 0.22f};
        modes(b, sr, 0, 0.7f, f, rr, dd, gg, 4);
        noiseBand(b, sr, R, 0, 0.05f, 0.7f, R.r(1100, 1700), 1.3f, 130);
        noiseHP(b, sr, R, 0, 0.008f, 0.5f, 3000, 500);
        grains(b, sr, R, 0.03f, 0.1f, 4, 0.2f, 1800, 3500);                     // splinters
        break; }
    case S_GROUND:
    default:
        tone(b, sr, 0, 0.14f, 0.9f, R.r(100, 130), 50, 30, 28);
        noiseLP(b, sr, R, 0, 0.14f, 0.85f, 1000, 250, 35, 30);
        grains(b, sr, R, 0.01f, 0.1f, 8, 0.2f, 1000, 2800);
        break;
    }
    return b;
}

// ---------------------------------------------------------------------------------------
// body / voices
// ---------------------------------------------------------------------------------------
static Buf synthJump(int sr, int var) {
    Rng R(9500 + var * 11);
    Buf b = mk(sr, 0.4f);
    noiseSweep(b, sr, R, 0, 0.2f, 0.45f, 450, 1200, 0.7f);                 // cloth
    tone(b, sr, 0, 0.08f, 0.5f, 110, 65, 40, 40);                           // push-off
    noiseLP(b, sr, R, 0, 0.06f, 0.35f, 900, 300, 40, 45);
    clack(b, sr, R, R.r(0.03f, 0.08f), 0.1f, R.r(1200, 1800), 1.2f);
    return b;
}
static Buf synthLand(int sr, int var) {
    Rng R(9600 + var * 11);
    Buf b = mk(sr, 0.5f);
    tone(b, sr, 0, 0.2f, 1.0f, R.r(100, 125), 40, 25, 22);                  // body thump
    noiseLP(b, sr, R, 0, 0.18f, 0.8f, 900, 220, 30, 24);
    noiseSweep(b, sr, R, 0.02f, 0.22f, 0.3f, 500, 1100, 0.7f);              // cloth settle
    clack(b, sr, R, R.r(0.01f, 0.03f), 0.18f, R.r(1200, 1900), 1.3f);      // gear
    clack(b, sr, R, R.r(0.06f, 0.1f), 0.12f, R.r(1000, 1700), 1.3f);
    grains(b, sr, R, 0.0f, 0.06f, 4, 0.12f, 1500, 3200);
    return b;
}
static Buf synthHurt(int sr, int var) {
    Rng R(9700 + var * 11);
    Buf b = mk(sr, 0.45f);
    tone(b, sr, 0, 0.18f, 0.9f, 105, 45, 25, 18);                           // impact on body
    noiseLP(b, sr, R, 0, 0.14f, 0.7f, 1400, 300, 35, 22);
    noiseHP(b, sr, R, 0, 0.012f, 0.25f, 2000, 400);
    float f = R.r(88, 105);
    voice(b, sr, R, 0.02f, 0.25f, f * 1.1f, f * 0.8f, V_UH, V_O, 0.45f, 0.3f, 0.012f, 0.1f);   // muffled "uhh"
    saturate(b, 1.3f);
    lpFilter(b, sr, 5500, 1);
    return b;
}
static Buf synthPain(int sr, int var) {
    Rng R(9800 + var * 11);
    Buf b = mk(sr, 0.5f);
    float base = R.r(105, 150);
    const Formants va[4] = {V_UH, V_A, V_AE, V_E}, vb[4] = {V_O, V_UH, V_UH, V_O};
    float dur = R.r(0.24f, 0.38f);
    voice(b, sr, R, 0.0f, dur, base * 1.2f, base * 0.8f, va[var & 3], vb[var & 3], 1.0f, 0.22f, 0.01f, 0.1f, 0.012f, 6.5f, 2.5f);
    tone(b, sr, 0, 0.1f, 0.12f, 90, 55, 30, 30);
    saturate(b, 1.6f);
    lpFilter(b, sr, 6000, 1);
    return b;
}
static Buf synthDeath(int sr, int var) {
    Rng R(9900 + var * 11);
    Buf b = mk(sr, 1.45f);
    float base = R.r(125, 170);
    float dur = (var & 1) ? R.r(0.5f, 0.65f) : R.r(0.75f, 0.95f);
    Formants va = (var < 2) ? V_A : V_AE;
    voice(b, sr, R, 0.0f, dur, base * 1.1f, base * 0.5f, va, V_O, 0.8f, 0.3f, 0.025f, dur * 0.5f, 0.02f, 5.0f, 1.0f);
    float fall = dur * 0.75f + R.r(0.0f, 0.1f);                              // body hits the ground
    tone(b, sr, fall, 0.25f, 0.9f, 85, 36, 18, 16);
    noiseLP(b, sr, R, fall, 0.22f, 0.7f, 900, 200, 25, 16);
    noiseSweep(b, sr, R, fall, 0.3f, 0.25f, 500, 1000, 0.7f);
    clack(b, sr, R, fall + 0.02f, 0.2f, R.r(1100, 1700), 1.5f);
    clack(b, sr, R, fall + 0.08f, 0.14f, R.r(900, 1500), 1.5f);
    saturate(b, 1.5f);
    lpFilter(b, sr, 6500, 1);
    return b;
}
static Buf synthAlert(int sr, int var) {
    Rng R(10000 + var * 11);
    Buf b = mk(sr, 0.7f);
    float base = R.r(135, 165);
    switch (var & 3) {
    case 0:   // "HEY"
        noiseBand(b, sr, R, 0.0f, 0.05f, 0.25f, 2200, 1.0f, 40, 0.01f);
        voice(b, sr, R, 0.03f, 0.34f, base, base * 1.25f, V_E, V_I, 1.0f, 0.18f, 0.012f, 0.1f, 0.01f, 6.0f, 1.2f);
        break;
    case 1:   // "HO!"
        noiseBand(b, sr, R, 0.0f, 0.05f, 0.2f, 1800, 1.0f, 40, 0.01f);
        voice(b, sr, R, 0.03f, 0.3f, base * 0.9f, base * 1.1f, V_O, V_O, 1.0f, 0.18f, 0.012f, 0.1f, 0.01f, 6.0f, 1.8f);
        break;
    case 2:   // "OI"
        voice(b, sr, R, 0.0f, 0.4f, base, base * 1.3f, V_O, V_I, 1.0f, 0.15f, 0.015f, 0.12f, 0.012f, 6.0f, 1.0f);
        break;
    default:  // "HA-HEY"
        noiseBand(b, sr, R, 0.0f, 0.04f, 0.2f, 2000, 1.0f, 40, 0.01f);
        voice(b, sr, R, 0.02f, 0.14f, base, base * 1.05f, V_A, V_A, 0.8f, 0.15f, 0.01f, 0.05f, 0.0f, 6.0f, 2.0f);
        noiseBand(b, sr, R, 0.2f, 0.04f, 0.2f, 2200, 1.0f, 40, 0.01f);
        voice(b, sr, R, 0.22f, 0.34f, base * 1.1f, base * 1.35f, V_E, V_I, 1.0f, 0.18f, 0.012f, 0.1f, 0.01f, 6.0f, 1.2f);
        break;
    }
    saturate(b, 1.8f);
    lpFilter(b, sr, 6500, 1);
    return b;
}

// ---------------------------------------------------------------------------------------
// feedback / UI / pickups / extra world sounds
// ---------------------------------------------------------------------------------------
// additive "horn / pad" note: harmonic stack with slow attack, gentle vibrato
static void hornNote(Buf& b, int sr, float at, float dur, float f, float amp, float attack, float decay, int harm, float rolloff) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float t = (float)i / sr;
        float env = std::min(1.0f, t / attack);
        env = env * env * std::exp(-t * decay);
        float rem = dur - t;
        if (rem < 0.06f) env *= rem / 0.06f;
        float vs = std::sin(TAU * 5.0f * t);
        float v = 0;
        for (int h = 1; h <= harm; h++) {
            float fh = f * h;
            if (fh > sr * 0.45f) break;
            v += std::sin(TAU * fh * t + 0.004f * fh / 5.0f * vs) / std::pow((float)h, rolloff);   // 0.4% vibrato
        }
        b[s + i] += v * env * amp;
    }
}

static Buf synthHitmarker(int sr, int var) {
    Rng R(11000 + var * 31);
    Buf b = mk(sr, 0.09f);
    float f = 3000.0f;
    noiseHP(b, sr, R, 0, 0.012f, 0.5f, 3500, 420);
    tone(b, sr, 0, 0.05f, 0.65f, f * 1.12f, f, 60, 75, 0.0003f);
    tone(b, sr, 0, 0.03f, 0.25f, 1300, 950, 50, 100, 0.0003f);
    return b;
}
static Buf synthHitmarkerHead(int sr, int var) {
    Rng R(11100 + var * 31);
    Buf b = mk(sr, 0.4f);
    float f = 3700.0f;
    float rr[3] = {1.0f, 2.01f, 3.02f}, dd[3] = {14, 26, 45}, gg[3] = {1.0f, 0.35f, 0.15f};
    modes(b, sr, 0, 0.6f, f, rr, dd, gg, 3);
    tone(b, sr, 0, 0.04f, 0.35f, f * 1.3f, f, 60, 90, 0.0003f);
    noiseHP(b, sr, R, 0, 0.01f, 0.4f, 4500, 450);
    tone(b, sr, 0, 0.06f, 0.2f, 900, 600, 40, 60);
    return b;
}
static Buf synthKill(int sr, int var) {
    Rng R(11200 + var * 31);
    Buf b = mk(sr, 0.5f);
    float base = R.r(190, 225);
    tone(b, sr, 0, 0.3f, 0.8f, base * 0.9f, base * 0.35f, 22, 12);               // low thump
    noiseLP(b, sr, R, 0, 0.1f, 0.35f, 1500, 300, 40, 30);
    tone(b, sr, 0.015f, 0.32f, 0.35f, base * 2.0f, base * 2.0f, 1, 11);          // confirm: fifth
    tone(b, sr, 0.04f, 0.28f, 0.28f, base * 3.0f, base * 3.0f, 1, 13);
    noiseHP(b, sr, R, 0, 0.01f, 0.25f, 2500, 500);
    return b;
}
static Buf synthHeartbeat(int sr, int var) {
    Rng R(11300 + var * 31);
    Buf b = mk(sr, 0.92f);
    for (int k = 0; k < 2; k++) {
        float at = k ? R.r(0.27f, 0.30f) : 0.0f, a = k ? 0.65f : 1.0f;
        float f = (k ? 52.0f : 62.0f) * R.r(0.95f, 1.05f);
        tone(b, sr, at, 0.22f, a, f * 1.7f, f * 0.62f, 28, 15, 0.006f);          // pressure pulse
        noiseLP(b, sr, R, at, 0.15f, 0.35f * a, 220, 90, 20, 22, 0.006f);       // soft chest thud
    }
    return b;
}
static Buf synthWhiz(int sr, int var) {
    Rng R(11400 + var * 31);
    Buf b = mk(sr, 0.3f);
    float f0 = R.r(3200, 4400), f1 = R.r(900, 1500);
    float dur = R.r(0.16f, 0.24f);
    noiseSweep(b, sr, R, 0.0f, dur, 0.9f, f0 * 1.2f, f1 * 1.1f, 2.2f, 0.7f);    // air crack passing
    // doppler-like swept sine, swelling in then out
    int s = 0, n = (int)(dur * sr);
    float ph = 0;
    for (int i = 0; i < n; i++) {
        float x = (float)i / n;
        float f = f1 + (f0 - f1) * std::exp(-x * 4.0f);
        ph += TAU * f / sr;
        float env = std::pow(std::sin(PI * std::pow(x, 0.6f)), 1.5f);
        b[s + i] += std::sin(ph) * env * 0.35f;
    }
    return b;
}
static Buf synthUIClick(int sr, int var) {
    Rng R(11500 + var * 31);
    Buf b = mk(sr, 0.07f);
    float f = 1350.0f * std::pow(2.0f, (var - 1) / 12.0f);                    // fixed pitch, no jitter
    tone(b, sr, 0, 0.05f, 0.6f, f * 1.3f, f, 80, 70, 0.0003f);
    noiseHP(b, sr, R, 0, 0.008f, 0.4f, 3000, 600);
    tone(b, sr, 0, 0.03f, 0.2f, f * 0.5f, f * 0.5f, 1, 90);
    return b;
}
static Buf synthUIHover(int sr, int var) {
    Rng R(11600 + var * 31);
    Buf b = mk(sr, 0.05f);
    float f = 2000.0f;
    tone(b, sr, 0, 0.04f, 0.5f, f, f, 1, 85, 0.002f);
    tone(b, sr, 0, 0.02f, 0.1f, f * 2, f * 2, 1, 120, 0.002f);
    return b;
}
static Buf synthPickupHealth(int sr, int var) {
    Rng R(11700 + var * 31);
    Buf b = mk(sr, 0.6f);
    float base = 523.25f * R.r(0.99f, 1.01f);                                    // warm rising pair, C5 -> G5
    for (int k = 0; k < 2; k++) {
        float at = k * 0.11f, f = base * (k ? 1.5f : 1.0f);
        tone(b, sr, at, 0.45f, 0.5f, f, f, 1, 7.5f, 0.004f);
        tone(b, sr, at, 0.3f, 0.12f, f * 2.0f, f * 2.0f, 1, 12, 0.004f);
        tone(b, sr, at, 0.2f, 0.05f, f * 3.01f, f * 3.01f, 1, 20, 0.004f);
    }
    tone(b, sr, 0.15f, 0.4f, 0.12f, base * 0.5f, base * 0.5f, 1, 7, 0.01f);
    return b;
}
static Buf synthPickupArmor(int sr, int var) {
    Rng R(11800 + var * 31);
    Buf b = mk(sr, 0.5f);
    clack(b, sr, R, 0, 0.7f, R.r(1100, 1500), 1.4f);                             // plates clacking
    clack(b, sr, R, 0.045f, 0.45f, R.r(1700, 2300), 1.2f);
    noiseSweep(b, sr, R, 0, 0.1f, 0.2f, 700, 1800, 1.0f);
    tone(b, sr, 0.06f, 0.35f, 0.35f, 220, 330, 6, 8, 0.01f);                     // low rising confirm
    tone(b, sr, 0.06f, 0.3f, 0.12f, 440, 660, 6, 10, 0.01f);
    return b;
}
static Buf synthPowerup(int sr, int var) {
    Rng R(11900 + var * 31);
    Buf b = mk(sr, 1.15f);
    float root = (var ? 440.0f : 392.0f) * R.r(0.995f, 1.005f);
    const float ratio[6] = {1.0f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
    for (int k = 0; k < 6; k++) {
        float at = k * 0.075f, f = root * ratio[k];
        float last = (k == 5) ? 1.0f : 0.0f;
        tone(b, sr, at, 0.4f + 0.3f * last, 0.4f, f, f, 1, 9 - 4 * last, 0.003f);
        tone(b, sr, at, 0.25f, 0.12f, f * 2.0f, f * 2.0f, 1, 14, 0.003f);
        tone(b, sr, at, 0.12f, 0.06f, f * 4.0f, f * 4.0f, 1, 30, 0.003f);
    }
    noiseHP(b, sr, R, 0, 0.3f, 0.025f, 6000, 10);                               // sparkle
    return b;
}
static Buf synthExplodeTail(int sr, int var) {
    Rng R(12000 + var * 31);
    Buf b = mk(sr, 3.0f);
    noiseLP(b, sr, R, 0.0f, 2.8f, 1.0f, 520, 80, 1.4f, 1.15f, 0.12f);           // rumble, cutoff falling
    tone(b, sr, 0, 2.2f, 0.45f, R.r(48, 58), 30, 1.2f, 1.3f, 0.08f);
    for (int k = 0; k < 14; k++) {                                              // distant debris
        float t = 0.3f + 2.0f * std::pow(R.u(), 1.3f);
        noiseBand(b, sr, R, t, 0.06f, 0.12f * std::exp(-t * 0.8f), R.r(300, 1400), 1.0f, 60, 0.004f);
    }
    lpFilter(b, sr, 1800, 2);
    return b;
}
// brass / hull landing on the ground: a few decaying bounces
static void shellBounces(Buf& b, int sr, Rng& R, float f0, float decayScale, float amp, int bounces) {
    float rr[4] = {1.0f, 2.32f, 3.9f, 5.7f}, dd[4] = {70, 95, 140, 200}, gg[4] = {1.0f, 0.55f, 0.35f, 0.2f};
    float t = R.r(0.0f, 0.01f), a = amp;
    float gap = R.r(0.09f, 0.14f);
    for (int k = 0; k < bounces; k++) {
        modes(b, sr, t, a, f0 * R.r(0.97f, 1.04f), rr, dd, gg, 4, decayScale);
        noiseHP(b, sr, R, t, 0.006f, a * 0.35f, 3500, 600);
        t += gap; gap *= R.r(0.5f, 0.7f); a *= R.r(0.45f, 0.6f);
    }
}
static Buf synthShellRifle(int sr, int var) {
    Rng R(12100 + var * 31);
    Buf b = mk(sr, 0.55f);
    shellBounces(b, sr, R, R.r(3800, 4800), 1.0f, 0.8f, 3 + (var & 1));
    return b;
}
static Buf synthShellPistol(int sr, int var) {
    Rng R(12200 + var * 31);
    Buf b = mk(sr, 0.45f);
    shellBounces(b, sr, R, R.r(5200, 6400), 1.3f, 0.7f, 3);
    return b;
}
static Buf synthShellShotgun(int sr, int var) {
    Rng R(12300 + var * 31);
    Buf b = mk(sr, 0.6f);
    float t = R.r(0.0f, 0.01f), a = 0.8f, gap = R.r(0.1f, 0.14f);
    for (int k = 0; k < 3; k++) {                                               // plastic hull: dull knock + brass-head ping
        float f = R.r(520, 760);
        float rr[3] = {1.0f, 1.9f, 3.1f}, dd[3] = {55, 80, 120}, gg[3] = {1.0f, 0.5f, 0.25f};
        modes(b, sr, t, a * 0.8f, f, rr, dd, gg, 3);
        noiseBand(b, sr, R, t, 0.02f, a * 0.5f, 1200, 1.2f, 150);
        float rr2[2] = {1.0f, 2.4f}, dd2[2] = {60, 110}, gg2[2] = {1.0f, 0.4f};
        modes(b, sr, t, a * 0.35f, R.r(2600, 3200), rr2, dd2, gg2, 2);
        t += gap; gap *= R.r(0.5f, 0.7f); a *= R.r(0.4f, 0.55f);
    }
    return b;
}
// ---------------------------------------------------------------------------------------
// infected horror-game audio (interactive, not cinematic): the sounds are
// proximity tells a player learns. Distant = dark moan/swell with no detail;
// mid = growl identity per class; close = breath, wet mouth, claws; attack =
// sudden silence gap, then shriek/claw. Spatial pan + air-LP + occlusion in
// the mixer supply direction/distance; these banks supply the identity.
// Techniques: formant voice doubled at a dissonant interval (minor 2nd /
// tritone), inharmonic partials, pitch that breaks downward, irregular wet
// gargle AM (random-walk rate, never a steady tremolo), breath/wheeze noise,
// subharmonic chest tone, reverse-ish swell into a silence gap, dark echoes.
// ---------------------------------------------------------------------------------------
static void wetClicks(Buf& b, int sr, Rng& R, float at, float dur, int count, float amp) {
    for (int k = 0; k < count; k++) {                       // saliva / throat clicks
        float t = at + dur * R.u();
        float f0 = R.r(700, 1800);
        tone(b, sr, t, 0.03f, amp * R.r(0.5f, 1.0f), f0, f0 * R.r(0.35f, 0.55f), 90, 70, 0.0005f);
        noiseBand(b, sr, R, t, 0.02f, amp * 0.5f, R.r(1800, 3400), 1.4f, 160, 0.0004f);
    }
}
static void breathLayer(Buf& b, int sr, Rng& R, float at, float dur, float amp, bool wheeze) {
    noiseSweep(b, sr, R, at, dur, amp, 500, 1500, 0.8f, 1.2f);          // inhale rasp
    noiseSweep(b, sr, R, at + dur * 0.55f, dur * 0.45f, amp * 0.7f, 1300, 420, 0.8f, 1.2f);
    if (wheeze) {                                                        // constricted airway whistle
        float f = R.r(1500, 2100);
        tone(b, sr, at + dur * 0.15f, dur * 0.6f, amp * 0.35f, f, f * R.r(0.72f, 0.85f), 1.5f, 2.2f, dur * 0.25f);
        tone(b, sr, at + dur * 0.15f, dur * 0.6f, amp * 0.16f, f * 1.51f, f * 1.2f, 1.5f, 2.6f, dur * 0.25f);
    }
    wetClicks(b, sr, R, at, dur, 5, amp * 0.35f);
}
// Inharmonic partial stack following an f0 contour: the "wrong voice" layer.
static void inharmonicVoice(Buf& b, int sr, float at, float dur, float f0a, float f0b, float amp, float attack, float release) {
    static const float ratio[6] = {1.0f, 2.02f, 2.94f, 4.16f, 5.43f, 7.1f};
    static const float gain[6]  = {1.0f, 0.55f, 0.42f, 0.28f, 0.18f, 0.10f};
    int s = (int)(at * sr), n = (int)(dur * sr);
    float ph[6] = {};
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float x = (float)i / n, t = (float)i / sr;
        float f0 = f0a + (f0b - f0a) * x;
        float env = std::min(1.0f, t / attack);
        float rem = dur - t;
        if (rem < release) { float q = rem / release; env *= 0.5f * (1.0f - std::cos(PI * q)); }
        float v = 0;
        for (int k = 0; k < 6; k++) {
            ph[k] += TAU * f0 * ratio[k] / sr;
            v += std::sin(ph[k]) * gain[k];
        }
        b[s + i] += v * env * env * amp;
    }
}
// Irregular wet gargle: AM rate/depth random-walk, so it never reads as tremolo.
static void gargleAM(Buf& b, int sr, Rng& R, float rate, float depth) {
    float ph = 0, r = rate;
    for (size_t i = 0; i < b.size(); i++) {
        if ((i & 255) == 0) r = clampf(r + R.r(-2.5f, 2.5f), rate * 0.55f, rate * 1.6f);
        ph += TAU * r / sr;
        b[i] *= (1.0f - depth) + depth * (0.5f + 0.5f * std::sin(ph));
    }
}
// Reverse-ish swell that cuts to silence: the pre-attack tell. The gap after
// it is authored by the caller (buffer stays quiet), then the attack lands.
static void reverseSwell(Buf& b, int sr, Rng& R, float at, float dur, float amp, float f0) {
    int s = (int)(at * sr), n = (int)(dur * sr);
    float ph = 0, lp = 0;
    for (int i = 0; i < n && s + i < (int)b.size(); i++) {
        float x = (float)i / n;
        float f = f0 * (0.6f + 0.9f * x * x);                            // rising, accelerating
        ph += TAU * f / sr;
        lp += (R.f() - lp) * rcoef(600 + 2400 * x, sr);
        float env = std::pow(x, 2.6f);                                   // swell, then hard cut
        b[s + i] += (std::sin(ph) * 0.6f + std::sin(ph * 1.414f) * 0.3f + lp * 0.9f) * env * amp;
    }
}
static void darkEchoes(Buf& b, int sr, float gain) {                    // space without washing the tell
    Buf dry = b;
    const float delays[3] = {0.11f, 0.23f, 0.41f};
    for (int tap = 0; tap < 3; tap++) {
        int delay = (int)(delays[tap] * sr);
        float state = 0, c = rcoef(1500.0f / (1 + tap * 0.6f), sr);
        for (size_t i = delay; i < b.size(); i++) {
            state += (dry[i - delay] - state) * c;
            b[i] += state * gain * std::pow(0.45f, (float)tap);
        }
    }
}

// Screamer scream: breath catch -> silence gap -> dissonant double-voice
// shriek that breaks downward, wet gargle, subharmonic, dark echoes.
// 4 variations = 4 contours; players learn "that sound = Screamer".
static Buf synthInfectionScream(int sr, int var) {
    Rng R(14600 + var * 131);
    Buf b = mk(sr, 2.3f);
    breathLayer(b, sr, R, 0.0f, 0.28f, 0.30f, true);                    // inhale tell
    // 0.28-0.40 s: authored silence gap (sudden quiet before the scream)
    float at = 0.40f;
    float top = 980 + var * 90 + R.r(-40, 40);
    voice(b, sr, R, at, 0.95f, top * 0.55f, top, V_A, V_I, 0.95f, 0.5f, 0.035f, 0.35f, 0.02f, 7.0f);
    voice(b, sr, R, at + 0.02f, 0.92f, top * 0.58f, top * 1.06f, V_AE, V_I, 0.55f, 0.5f, 0.04f, 0.35f, 0.03f, 8.3f); // minor-2nd double
    voice(b, sr, R, at + 0.78f, 0.95f, top * 0.92f, top * 0.34f, V_I, V_O, 0.85f, 0.55f, 0.09f, 0.30f, 0.025f, 6.2f); // pitch break down
    inharmonicVoice(b, sr, at, 1.55f, top * 0.5f, top * 0.30f, 0.30f, 0.06f, 0.45f);
    tone(b, sr, at, 1.7f, 0.26f, top * 0.27f, top * 0.17f, 1.1f, 1.0f, 0.05f);   // subharmonic chest
    noiseBand(b, sr, R, at, 1.5f, 0.20f, 2800, 0.7f, 1.8f, 0.03f);       // spit / breath blast
    wetClicks(b, sr, R, at + 1.15f, 0.7f, 9, 0.16f);                     // throat wreckage after
    breathLayer(b, sr, R, at + 1.62f, 0.5f, 0.22f, true);                // ragged recovery breath
    gargleAM(b, sr, R, 26, 0.30f);
    saturate(b, 1.9f);
    darkEchoes(b, sr, 0.16f);
    lpFilter(b, sr, 6400, 1);
    return b;
}
// Claw rake: wet flesh tear, not dry scratch. Staggered sweeps + tearing
// grains + a short pained grunt underneath; close-range attack tell.
static Buf synthClawScratch(int sr, int var) {
    Rng R(14700 + var * 131);
    Buf b = mk(sr, 0.95f);
    reverseSwell(b, sr, R, 0.0f, 0.16f, 0.35f, 300);                     // wind-up swell
    // 0.16-0.22 s silence gap, then claws land
    for (int k = 0; k < 4; k++) {
        float at = 0.22f + k * 0.055f;
        noiseSweep(b, sr, R, at, 0.40f, 0.60f, 3400 - k * 380, 520, 2.2f, 1.25f);
        noiseSweep(b, sr, R, at, 0.30f, 0.34f, 900 - k * 90, 240, 1.0f, 1.0f);   // wet body of the tear
        float rr[3] = {1.0f, 2.9f, 5.1f}, dd[3] = {40, 80, 130}, gg[3] = {1.0f, 0.5f, 0.25f};
        modes(b, sr, at + 0.02f, 0.09f, 2500 - k * 320, rr, dd, gg, 3);
    }
    grains(b, sr, R, 0.24f, 0.45f, 22, 0.09f, 500, 2600);                // tearing fibres
    wetClicks(b, sr, R, 0.30f, 0.5f, 8, 0.14f);
    voice(b, sr, R, 0.22f, 0.42f, 150, 95, V_AE, V_O, 0.40f, 0.6f, 0.02f, 0.16f, 0.05f, 11.0f);  // effort grunt
    gargleAM(b, sr, R, 19, 0.18f);
    saturate(b, 1.5f);
    lpFilter(b, sr, 7000, 1);
    return b;
}
// Spitter: acid sac pressurising (rising bubble gargle) -> wet spit burst.
static Buf synthSpitter(int sr, int var) {
    Rng R(12400 + var * 131);
    Buf b = mk(sr, 1.05f);
    float base = R.r(88, 112);
    voice(b, sr, R, 0.0f, 0.55f, base * 1.25f, base * 0.85f, V_AE, V_UH, 0.60f, 0.65f, 0.03f, 0.18f, 0.18f, R.r(22, 30), 1.6f);
    for (int k = 0; k < 11; k++) {                                       // bubbles rising in pitch
        float t = 0.03f + 0.42f * k / 11.0f + R.r(0, 0.03f), f0 = R.r(220, 380) * (1.0f + k * 0.09f);
        tone(b, sr, t, 0.045f, 0.20f, f0, f0 * 2.6f, 95, 55, 0.001f);
    }
    wetClicks(b, sr, R, 0.0f, 0.5f, 7, 0.15f);
    // 0.55-0.62 s gap, then the spit
    noiseHP(b, sr, R, 0.62f, 0.30f, 0.34f, 3200, 9);                     // hiss
    noiseSweep(b, sr, R, 0.62f, 0.38f, 0.55f, 800, 3400, 1.0f, 1.0f);    // wet spray
    noiseSweep(b, sr, R, 0.66f, 0.30f, 0.30f, 500, 1500, 0.9f, 1.1f);
    gargleAM(b, sr, R, 23, 0.22f);
    saturate(b, 1.6f);
    lpFilter(b, sr, 6200, 1);
    return b;
}
// Growl bank = per-class identity (variation index is the tell players learn):
// 0 Runner (fast, breathy, eager), 1 Spitter (wet, bubbling), 2 Brute/Ironhide
// (huge chest, slow), 3 Screamer (thin, pre-scream strain), 4 Harpy (high,
// fluttering, airborne). Call sites already pitch per class; identity is in
// the contour/formants, not just playback rate.
static Buf synthZombieGrowl(int sr, int var) {
    Rng R(12500 + var * 131);
    float dur = var == 2 ? R.r(1.5f, 1.8f) : var == 0 ? R.r(0.8f, 1.0f) : R.r(1.05f, 1.4f);
    Buf b = mk(sr, dur + 0.45f);
    float base = var == 2 ? R.r(46, 56) : var == 4 ? R.r(190, 230) : var == 3 ? R.r(150, 180)
               : var == 1 ? R.r(80, 96) : R.r(95, 118);
    Formants va = var == 3 ? V_E : var == 4 ? V_I : (var & 1) ? V_UH : V_A;
    voice(b, sr, R, 0.06f, dur, base * 1.18f, base * 0.74f, va, V_O, 1.0f, 0.6f, 0.16f, 0.28f,
          var == 4 ? 0.09f : 0.04f, var == 4 ? 13.0f : 7.0f);
    voice(b, sr, R, 0.10f, dur * 0.92f, base * 1.71f, base * 1.12f, V_O, V_UH, 0.42f, 0.55f, 0.2f, 0.28f, 0.06f, 8.1f); // dissonant double
    inharmonicVoice(b, sr, 0.06f, dur, base, base * 0.7f, var == 2 ? 0.42f : 0.26f, 0.18f, 0.3f);
    breathLayer(b, sr, R, 0.0f, dur * 0.8f, var == 0 ? 0.30f : 0.20f, var == 3 || var == 4);
    noiseBand(b, sr, R, 0.05f, dur, 0.20f, 400, 0.8f, 1.8f, 0.18f);      // throat rasp
    tone(b, sr, 0.05f, dur, var == 2 ? 0.5f : 0.24f, base * 0.58f, base * 0.40f, 1.0f, 0.8f, 0.14f);  // subharmonic
    if (var == 1) for (int k = 0; k < 8; k++) {                          // spitter bubbles inside growl
        float t = R.r(0.1f, dur * 0.85f), f0 = R.r(240, 460);
        tone(b, sr, t, 0.04f, 0.16f, f0, f0 * 2.4f, 90, 55, 0.001f);
    }
    if (var == 4) noiseSweep(b, sr, R, 0.1f, dur * 0.8f, 0.16f, 1800, 3200, 1.6f, 1.4f);  // wing flutter air
    gargleAM(b, sr, R, var == 2 ? 9 : 15, 0.34f);
    saturate(b, 2.1f);
    darkEchoes(b, sr, 0.10f);
    lpFilter(b, sr, var == 4 ? 6800 : 5200, 1);
    return b;
}
// Boss/Brute roar: reverse swell + gap, then chest-cavity roar with a
// dissonant upper voice; first-sight stinger players feel in the sub.
static Buf synthBossRoar(int sr, int var) {
    Rng R(12600 + var * 131);
    Buf b = mk(sr, 3.0f);
    reverseSwell(b, sr, R, 0.0f, 0.38f, 0.4f, 90);
    float at = 0.48f;                                                    // silence gap 0.38-0.48
    float base = R.r(42, 54), dur = 2.0f;
    voice(b, sr, R, at, dur, base * 1.45f, base * 0.76f, V_A, V_O, 1.0f, 0.5f, 0.22f, 0.55f, 0.035f, 5.5f);
    voice(b, sr, R, at + 0.04f, dur * 0.95f, base * 2.14f, base * 1.24f, V_AE, V_UH, 0.55f, 0.55f, 0.28f, 0.55f, 0.05f, 6.4f);
    inharmonicVoice(b, sr, at, dur, base * 1.1f, base * 0.72f, 0.45f, 0.2f, 0.5f);
    breathLayer(b, sr, R, at, 1.2f, 0.26f, false);
    noiseLP(b, sr, R, at, 2.3f, 0.5f, 850, 140, 1.2f, 1.1f, 0.18f);
    tone(b, sr, at, 2.0f, 0.62f, base * 1.02f, base * 0.66f, 1.0f, 1.25f, 0.14f);
    tone(b, sr, at, 1.6f, 0.34f, 34, 26, 1.0f, 1.5f, 0.1f);               // sub stinger
    wetClicks(b, sr, R, at + 1.5f, 0.9f, 10, 0.15f);
    gargleAM(b, sr, R, 8, 0.36f);
    saturate(b, 2.5f);
    darkEchoes(b, sr, 0.14f);
    lpFilter(b, sr, 4300, 1);
    return b;
}
// Stalker close tell: slow wheezing inhale + whisper formants, almost no
// voice fundamental. Heard only close (mixer air-LP kills it at range).
static Buf synthStalkerInhale(int sr, int var) {
    Rng R(16400 + var * 131);
    Buf b = mk(sr, 1.5f);
    breathLayer(b, sr, R, 0.0f, 0.85f, 0.85f, true);
    voice(b, sr, R, 0.12f, 0.8f, 210, 165, V_I, V_E, 0.30f, 1.4f, 0.3f, 0.35f, 0.03f, 4.5f);  // whisper: breath >> tone
    voice(b, sr, R, 0.95f, 0.45f, 175, 140, V_E, V_UH, 0.22f, 1.5f, 0.18f, 0.2f, 0.03f, 4.2f);
    wetClicks(b, sr, R, 0.1f, 1.2f, 12, 0.20f);
    gargleAM(b, sr, R, 11, 0.20f);
    saturate(b, 1.4f);
    lpFilter(b, sr, 5600, 1);
    return b;
}
// Stalker heartbeat + low drone: proximity dread layer, faster/harder var 1.
static Buf synthStalkerHeart(int sr, int var) {
    Rng R(16500 + var * 131);
    Buf b = mk(sr, 1.9f);
    float gap = var ? 0.62f : 0.85f;
    for (int k = 0; k < 3; k++) {
        float at = k * gap, a = 0.75f + 0.18f * k;
        tone(b, sr, at, 0.24f, a, 96, 44, 26, 15, 0.006f);               // lub
        tone(b, sr, at + 0.19f, 0.20f, a * 0.62f, 82, 40, 26, 17, 0.006f); // dub
        noiseLP(b, sr, R, at, 0.16f, 0.3f * a, 240, 90, 20, 20, 0.006f);
    }
    tone(b, sr, 0.0f, 1.85f, 0.30f, 41, 38, 0.4f, 0.55f, 0.3f);          // drone
    tone(b, sr, 0.0f, 1.85f, 0.16f, 43.5f, 40, 0.4f, 0.55f, 0.3f);       // beating dissonance
    breathLayer(b, sr, R, 0.55f, 0.7f, 0.16f, true);
    lpFilter(b, sr, 900, 1);
    return b;
}
// Distant moan (far layer): dark, detail-free, pitch wandering wrong.
// Occlusion/air-LP in the mixer place it; identity survives at range.
static Buf synthDistantMoan(int sr, int var) {
    Rng R(16600 + var * 131);
    Buf b = mk(sr, 2.8f);
    float base = R.r(85, 125);
    voice(b, sr, R, 0.15f, 2.1f, base * 1.12f, base * 0.72f, V_O, V_UH, 0.9f, 0.4f, 0.55f, 0.7f, 0.05f, 3.4f);
    voice(b, sr, R, 0.3f, 1.9f, base * 1.59f, base * 1.05f, V_UH, V_O, 0.38f, 0.45f, 0.65f, 0.7f, 0.06f, 3.9f);
    inharmonicVoice(b, sr, 0.15f, 2.1f, base, base * 0.7f, 0.22f, 0.55f, 0.7f);
    tone(b, sr, 0.15f, 2.2f, 0.20f, base * 0.55f, base * 0.42f, 0.8f, 0.7f, 0.4f);
    gargleAM(b, sr, R, 7, 0.26f);
    saturate(b, 1.7f);
    darkEchoes(b, sr, 0.22f);
    lpFilter(b, sr, 2400, 2);                                            // far = no top detail
    return b;
}
// Choir/siren stinger: stacked dissonant voices swelling, then cut.
// First-sight / conversion cue; the cut leaves the silence gap.
static Buf synthChoirHorror(int sr, int var) {
    Rng R(16700 + var * 131);
    Buf b = mk(sr, 2.6f);
    float root = R.r(220, 262);
    const float ratio[5] = {1.0f, 1.059f, 1.414f, 2.0f, 2.12f};         // minor 2nd + tritone stack
    for (int k = 0; k < 5; k++) {
        float f = root * ratio[k];
        voice(b, sr, R, k * 0.07f, 1.85f, f * 0.94f, f * 1.03f, V_O, V_AE, 0.55f - k * 0.06f, 0.35f, 0.7f, 0.25f, 0.012f, 4.6f + k * 0.7f);
    }
    inharmonicVoice(b, sr, 0.0f, 1.95f, root * 0.5f, root * 0.53f, 0.24f, 0.7f, 0.25f);
    tone(b, sr, 0.0f, 2.0f, 0.22f, root * 0.25f, root * 0.24f, 0.5f, 0.8f, 0.5f);
    breathLayer(b, sr, R, 1.95f, 0.55f, 0.20f, true);                    // after the cut: one breath
    saturate(b, 1.6f);
    darkEchoes(b, sr, 0.18f);
    lpFilter(b, sr, 5200, 1);
    return b;
}
// Attack shriek (short): silence-gap discipline is in the caller timing;
// this is the instant, close, directional lunge tell.
static Buf synthAttackShriek(int sr, int var) {
    Rng R(16800 + var * 131);
    Buf b = mk(sr, 0.85f);
    float top = R.r(760, 940);
    voice(b, sr, R, 0.0f, 0.55f, top * 0.7f, top * 0.52f, V_AE, V_O, 1.0f, 0.6f, 0.012f, 0.2f, 0.04f, 9.0f);
    voice(b, sr, R, 0.01f, 0.52f, top * 0.74f, top * 0.55f, V_A, V_UH, 0.55f, 0.6f, 0.014f, 0.2f, 0.05f, 10.2f);
    inharmonicVoice(b, sr, 0.0f, 0.6f, top * 0.45f, top * 0.3f, 0.30f, 0.02f, 0.25f);
    noiseSweep(b, sr, R, 0.0f, 0.35f, 0.45f, 3000, 700, 2.0f, 1.2f);     // claw air with the shriek
    wetClicks(b, sr, R, 0.3f, 0.45f, 7, 0.16f);
    gargleAM(b, sr, R, 29, 0.28f);
    saturate(b, 2.0f);
    lpFilter(b, sr, 6600, 1);
    return b;
}
static Buf synthShotgun(int sr, int var) { return synthGunClass(sr, var, GUN_SHOTGUN, 13000); }
static Buf synthSmg(int sr, int var)     { return synthGunClass(sr, var, GUN_SMG, 13100); }

static Buf synthWaveStart(int sr, int var) {
    Rng R(12700 + var * 31);
    Buf b = mk(sr, 2.6f);
    noiseSweep(b, sr, R, 0.0f, 0.65f, 0.4f, 200, 2800, 0.9f, 2.0f);              // riser
    float root = var ? 73.4f : 82.4f;                                           // D2 / E2: dark open fifth + minor third
    float hit = 0.62f;
    tone(b, sr, hit, 0.6f, 1.0f, 95, 32, 8, 5);
    noiseLP(b, sr, R, hit, 0.5f, 0.7f, 1800, 150, 8, 7);
    hornNote(b, sr, hit - 0.2f, 1.9f, root * 2.0f, 0.5f, 0.2f, 1.6f, 9, 1.15f);
    hornNote(b, sr, hit - 0.2f, 1.9f, root * 3.0f, 0.38f, 0.22f, 1.7f, 7, 1.2f);
    hornNote(b, sr, hit - 0.2f, 1.9f, root * 2.0f * 1.189f, 0.25f, 0.24f, 1.9f, 6, 1.3f);
    lpFilter(b, sr, 3800, 1);
    saturate(b, 1.25f);
    return b;
}
static Buf synthWaveClear(int sr, int var) {
    Rng R(12800 + var * 31);
    Buf b = mk(sr, 2.0f);
    float root = var ? 261.6f : 293.7f;                                          // C4 / D4 major arpeggio, then open chord
    const float ratio[4] = {1.0f, 1.25f, 1.5f, 2.0f};
    for (int k = 0; k < 4; k++) {
        float at = k * 0.13f, f = root * ratio[k];
        hornNote(b, sr, at, 0.9f, f, 0.35f, 0.02f, 3.5f, 4, 1.8f);
        tone(b, sr, at, 0.5f, 0.2f, f * 2.0f, f * 2.0f, 1, 6, 0.002f);
    }
    float at = 0.55f;
    hornNote(b, sr, at, 1.4f, root, 0.35f, 0.08f, 2.2f, 5, 1.6f);
    hornNote(b, sr, at, 1.4f, root * 1.5f, 0.28f, 0.1f, 2.4f, 5, 1.6f);
    hornNote(b, sr, at, 1.4f, root * 2.0f, 0.22f, 0.12f, 2.6f, 4, 1.7f);
    tone(b, sr, at, 0.8f, 0.25f, root * 4.0f, root * 4.0f, 1, 5, 0.002f);
    lpFilter(b, sr, 5500, 1);
    return b;
}

static Buf synthAmbientBuf(int sr) {
    Rng R(777);
    int loopLen = 8 * sr;
    int total = loopLen + sr / 2;
    Buf b(total, 0.0f);
    float lp = 0, lp2 = 0;
    for (int i = 0; i < total; i++) {
        float t = (float)i / sr;
        float white = R.f();
        lp += (white - lp) * 0.015f;
        lp2 += (lp - lp2) * 0.01f;
        float wind = lp2 * (0.45f + 0.55f * std::sin(TAU * 0.09f * t + 1.7f));
        float drone = std::sin(TAU * 48.0f * t) * 0.15f + std::sin(TAU * 72.0f * t + 0.6f) * 0.08f + std::sin(TAU * 96.5f * t + 2.0f) * 0.04f;
        float swell = 0.55f + 0.45f * std::sin(TAU * 0.045f * t);
        b[i] = wind * 0.8f + drone * swell * 0.5f;
    }
    Buf out(loopLen);
    int fade = sr / 2;
    for (int i = 0; i < loopLen; i++) out[i] = b[i];
    for (int i = 0; i < fade; i++) {
        float t = (float)i / fade;
        out[i] = b[i] * t + b[loopLen + i] * (1.0f - t);
    }
    float m = 0;
    for (float v : out) m = std::max(m, std::fabs(v));
    for (float& v : out) v *= 0.28f / m;
    return out;
}

// ---------------------------------------------------------------------------------------
// procedural music (runs inside the mixer, per sample, under the audio lock)
// modes: 0 menu (dark pad + slow pulse), 1 game (tension layers follow intensity),
//        2 calm (pad + sparse bells), 3 boss (low drone, driving bass + percussion)
// ---------------------------------------------------------------------------------------
static inline float fsin(float ph) {          // sine of 2*pi*ph, ph in cycles (any range), ~0.1% error
    ph -= (float)(int)ph;
    if (ph < 0) ph += 1.0f;
    float x = ph < 0.5f ? ph : ph - 1.0f;     // [-0.5, 0.5)
    float y = 8.0f * x - 16.0f * x * std::fabs(x);
    return 0.225f * (y * std::fabs(y) - y) + y;
}
static inline float sstep(float x, float a, float b) { float t = clampf((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

struct MusicGen {
    enum { L_PAD, L_BASS, L_STR, L_PERC, L_BELL, NL };
    int sr = 44100;
    // control (written under the audio lock)
    int mode = -1;               // -1 = off
    float intensity = 0.0f;
    // smoothed state
    float iSm = 0, master = 0, tempo = 60.0f, lay[NL] = {};
    double beat = 0;
    long long lastStep = -1;
    int chord = 0;
    float rootS = 73.42f, thirdS = 1.189f;
    uint32_t rs = 0x9E3779B1u;
    // pad / strings
    float ph[16] = {};
    float padLP[4] = {}, strLP[4] = {};
    float padCut = 600, strCut = 900;
    float lfo1 = 0, lfo2 = 0;
    // bass
    float bPh = 0, bEnv = 0, bFreq = 73.42f, bLP = 0, bAcc = 0;
    // percussion
    float kPh = 0, kEnv = 0, kPitch = 0;
    float hEnv = 0, hPrev = 0, hLP = 0, sEnv = 0, sLP = 0, sLP2 = 0, sPh = 0;
    // bells
    struct Bell { float f = 0, ph = 0, ph2 = 0, env = 0, pan = 0; bool on = false; } bells[4];
    // feedback delay (music space)
    std::vector<float> dlL, dlR;
    int dPosL = 0, dPosR = 0, dLenL = 0, dLenR = 0;
    float dLpL = 0, dLpR = 0;
    int ctr = 0;
    float pc = 0.05f, sc = 0.05f, bc = 0.02f;
    float kLay = 0, kMUp = 0, kMDn = 0, kIUp = 0, kIDn = 0, kTempo = 0, kChord = 0;   // per-sample smoothing coefficients

    static constexpr float ROOT[4] = {73.42f, 58.27f, 98.0f, 55.0f};      // Dm, Bb, Gm, Am
    static constexpr float THIRD[4] = {1.1892f, 1.2599f, 1.1892f, 1.1892f};

    void init(int rate) {
        sr = rate;
        dLenL = (int)(0.37f * sr); dLenR = (int)(0.51f * sr);
        dlL.assign(dLenL, 0.0f); dlR.assign(dLenR, 0.0f);
        float dt = 1.0f / sr;
        kLay = 1.0f - std::exp(-dt / 1.6f); kMUp = 1.0f - std::exp(-dt / 2.0f); kMDn = 1.0f - std::exp(-dt / 1.2f);
        kIUp = 1.0f - std::exp(-dt / 1.0f); kIDn = 1.0f - std::exp(-dt / 4.0f); kTempo = 1.0f - std::exp(-dt / 0.6f); kChord = 1.0f - std::exp(-dt / 0.7f);
    }
    float rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xffffff) / 16777216.0f; }
    float rndf() { return rnd() * 2.0f - 1.0f; }

    void reset() {
        master = 0; iSm = 0; for (int i = 0; i < NL; i++) lay[i] = 0;
        beat = 0; lastStep = -1; chord = 0;
        kEnv = bEnv = hEnv = sEnv = 0;
        for (auto& b : bells) b.on = false;
        std::fill(dlL.begin(), dlL.end(), 0.0f); std::fill(dlR.begin(), dlR.end(), 0.0f);
        for (int i = 0; i < 4; i++) padLP[i] = strLP[i] = 0;
        dLpL = dLpR = 0; dPosL = dPosR = 0;
    }
    bool silent() const { return mode < 0 && master < 0.0005f; }

    void onStep(long long n) {
        int s8 = (int)(n & 7);
        if ((n & 15) == 0) chord = (int)((n >> 4) & 3);
        float root = ROOT[chord], I = iSm;
        // ---- bass / pulse
        bool bt = false; float bdec = 5.0f, bAmp = 1.0f;
        static const float gameThr[8] = {0.02f, 9.0f, 0.30f, 9.0f, 0.12f, 0.55f, 9.0f, 0.75f};
        if (mode == 0) { bt = (s8 & 1) == 0; bdec = 2.2f; bAmp = (s8 & 3) ? 0.45f : 0.8f; }
        else if (mode == 1) { bt = I >= gameThr[s8]; bdec = 6.5f; bAmp = (s8 == 0) ? 1.0f : 0.7f; }
        else if (mode == 3) { bt = true; bdec = 8.0f; bAmp = (s8 & 1) ? 0.55f : 0.95f; }
        if (bt) {
            bFreq = root * ((mode == 3 && (s8 == 5)) ? 1.0595f : 1.0f);   // boss: a minor-second lurch
            bEnv = bAmp; bAcc = bdec;
        }
        // ---- percussion
        if (mode == 1 || mode == 3) {
            bool boss = mode == 3;
            if ((s8 == 0 || s8 == 4) && (boss || I > 0.55f)) { kEnv = 1.0f; kPitch = 1.0f; kPh = 0; }
            if (boss && (s8 == 2 || s8 == 6)) { kEnv = 0.55f; kPitch = 1.0f; kPh = 0; }
            if (I > (boss ? 0.2f : 0.7f)) hEnv = (s8 & 1) ? 0.55f : 0.3f;
            if ((s8 == 2 || s8 == 6) && I > (boss ? 0.3f : 0.82f)) { sEnv = 0.8f; sPh = 0; }
        }
        // ---- bells
        float prob = mode == 2 ? 0.30f : (mode == 0 ? 0.14f : 0.0f);
        if (prob > 0 && rnd() < prob) {
            static const float scale[7] = {587.3f, 698.5f, 784.0f, 880.0f, 1046.5f, 1174.7f, 440.0f};
            for (auto& b : bells) if (!b.on) {
                b.f = scale[(int)(rnd() * 7) % 7]; b.ph = b.ph2 = 0; b.env = 0.5f + 0.5f * rnd(); b.pan = rndf() * 0.6f; b.on = true; break;
            }
        }
    }

    void render(float& oL, float& oR) {
        const float dt = 1.0f / sr;
        // ---- targets by mode
        float tgt[NL] = {}, mTgt = 0, tmpo = 60.0f;
        if (mode >= 0) {
            mTgt = 1.0f;
            float I = iSm;
            switch (mode) {
            case 0: tmpo = 60;  tgt[L_PAD] = 1.0f;  tgt[L_BASS] = 0.55f; tgt[L_BELL] = 0.35f; break;
            case 1: tmpo = 84 + 30 * I; tgt[L_PAD] = 0.55f + 0.2f * I; tgt[L_BASS] = 0.9f * sstep(I, 0.03f, 0.35f);
                    tgt[L_STR] = 0.8f * sstep(I, 0.3f, 0.75f); tgt[L_PERC] = sstep(I, 0.5f, 0.85f); break;
            case 2: tmpo = 54;  tgt[L_PAD] = 0.9f;  tgt[L_BELL] = 0.6f; break;
            default: tmpo = 128; tgt[L_PAD] = 0.65f; tgt[L_BASS] = 1.0f; tgt[L_STR] = 0.8f; tgt[L_PERC] = 0.55f + 0.45f * sstep(I, 0.2f, 0.8f); break;
            }
        }
        for (int i = 0; i < NL; i++) lay[i] += (tgt[i] - lay[i]) * kLay;
        master += (mTgt - master) * (mTgt > master ? kMUp : kMDn);
        iSm += (intensity - iSm) * (intensity > iSm ? kIUp : kIDn);
        tempo += (tmpo - tempo) * kTempo;
        beat += tempo / 60.0 * dt;
        long long step = (long long)(beat * 2.0);
        if (step != lastStep) { lastStep = step; onStep(step); }
        rootS += (ROOT[chord] - rootS) * kChord;
        thirdS += (THIRD[chord] - thirdS) * kChord;

        // slow modulators + filter coefficients (every 32 samples)
        lfo1 += dt * 0.07f; lfo2 += dt * 0.13f;
        if ((ctr++ & 31) == 0) {
            padCut = 330.0f + 220.0f * fsin(lfo1) + 700.0f * iSm;
            strCut = 800.0f + 500.0f * fsin(lfo2 + 0.3f) + 1300.0f * iSm;
            pc = rcoef(padCut, sr); sc = rcoef(strCut, sr); bc = rcoef(mode == 0 ? 200.0f : 320.0f + 600.0f * iSm, sr);
        }

        float mL = 0, mR = 0, sendL = 0, sendR = 0;

        // ---- pad: 4 notes x 3 detuned saws
        if (lay[L_PAD] > 0.0005f) {
            float f[4] = {rootS * 2.0f, rootS * 3.0f, rootS * 4.0f * thirdS, rootS * 4.0f};
            static const float det[3] = {1.0f, 1.0035f, 0.9966f};
            float aL = 0, aR = 0;
            for (int n = 0; n < 4; n++) for (int d = 0; d < 3; d++) {
                float& p = ph[n * 3 + d];
                p += f[n] * det[d] * dt; p -= (float)(int)p;
                float saw = p * 2.0f - 1.0f;
                if (d == 0) { aL += saw; aR += saw; } else if (d == 1) { aL += saw * 1.3f; aR += saw * 0.5f; } else { aL += saw * 0.5f; aR += saw * 1.3f; }
            }
            padLP[0] += (aL - padLP[0]) * pc; padLP[1] += (padLP[0] - padLP[1]) * pc;
            padLP[2] += (aR - padLP[2]) * pc; padLP[3] += (padLP[2] - padLP[3]) * pc;
            float g = lay[L_PAD] * 0.06f * (0.8f + 0.2f * fsin(lfo2 * 0.5f));
            mL += padLP[1] * g; mR += padLP[3] * g;
            sendL += padLP[1] * g * 0.5f; sendR += padLP[3] * g * 0.5f;
        }

        // ---- bass / pulse
        if (bEnv > 0.0005f) {
            bEnv -= bEnv * bAcc * dt;
            bPh += bFreq * dt; bPh -= (float)(int)bPh;
            float o = fsin(bPh) + 0.4f * (bPh * 2.0f - 1.0f);
            bLP += (o - bLP) * bc;
            float e = bEnv * std::min(1.0f, (1.0f - bEnv) * 40.0f + 0.2f);    // soft attack
            float v = bLP * e * lay[L_BASS] * 0.22f;
            mL += v; mR += v; sendL += v * 0.25f; sendR += v * 0.25f;
        }

        // ---- strings / tension drone: minor second rub over the root
        if (lay[L_STR] > 0.0005f) {
            float f[3] = {rootS * 4.0f, rootS * 4.0f * 1.0595f, rootS * 6.0f};
            float aL = 0, aR = 0;
            for (int n = 0; n < 3; n++) {
                float& p = ph[12 + n];
                p += f[n] * (1.0f + 0.002f * fsin(lfo2 * 3.0f + n)) * dt; p -= (float)(int)p;
                float saw = p * 2.0f - 1.0f;
                aL += saw * (n == 1 ? 0.5f : 1.0f); aR += saw * (n == 1 ? 1.0f : 0.5f);
            }
            strLP[0] += (aL - strLP[0]) * sc; strLP[1] += (strLP[0] - strLP[1]) * sc;
            strLP[2] += (aR - strLP[2]) * sc; strLP[3] += (strLP[2] - strLP[3]) * sc;
            float swell = 0.55f + 0.45f * fsin(lfo1 * 1.7f + 0.2f);
            float g = lay[L_STR] * 0.05f * swell;
            mL += strLP[1] * g; mR += strLP[3] * g;
            sendL += strLP[1] * g * 0.6f; sendR += strLP[3] * g * 0.6f;
        }

        // ---- percussion
        if (lay[L_PERC] > 0.0005f) {
            float o = 0;
            if (kEnv > 0.0005f) {
                kPitch -= kPitch * 28.0f * dt; kEnv -= kEnv * 7.5f * dt;
                kPh += (46.0f + 70.0f * kPitch) * dt; kPh -= (float)(int)kPh;
                o += fsin(kPh) * kEnv * 0.30f;
            }
            if (hEnv > 0.0005f) {
                hEnv -= hEnv * 55.0f * dt;
                float n = rndf(); hLP += (n - hLP) * 0.5f; float hp = hLP - hPrev; hPrev = hLP;
                o += hp * hEnv * 0.05f;
            }
            if (sEnv > 0.0005f) {
                sEnv -= sEnv * 16.0f * dt;
                float n = rndf(); sLP += (n - sLP) * 0.2f; sLP2 += (sLP - sLP2) * 0.5f;
                sPh += 190.0f * dt; sPh -= (float)(int)sPh;
                o += ((sLP - sLP2) * 1.6f + fsin(sPh) * 0.35f) * sEnv * 0.11f;
            }
            o *= lay[L_PERC];
            mL += o; mR += o; sendL += o * 0.3f; sendR += o * 0.3f;
        }

        // ---- bells (plucks into the delay)
        if (lay[L_BELL] > 0.0005f) {
            for (auto& b : bells) {
                if (!b.on) continue;
                b.env -= b.env * 2.6f * dt;
                if (b.env < 0.0008f) { b.on = false; continue; }
                b.ph += b.f * dt; b.ph2 += b.f * 2.76f * dt;
                float v = (fsin(b.ph) + 0.25f * fsin(b.ph2) * b.env) * b.env * 0.07f * lay[L_BELL];
                mL += v * (1.0f - b.pan * 0.5f); mR += v * (1.0f + b.pan * 0.5f);
                sendL += v * 0.9f; sendR += v * 0.9f;
            }
        }

        // ---- space: cross-fed feedback delay with darkening
        if (dlL.size()) {
            float wl = dlL[dPosL], wr = dlR[dPosR];
            dLpL += (wl - dLpL) * 0.28f; dLpR += (wr - dLpR) * 0.28f;
            dlL[dPosL] = sendL + dLpR * 0.42f;
            dlR[dPosR] = sendR + dLpL * 0.42f;
            if (++dPosL >= dLenL) dPosL = 0;
            if (++dPosR >= dLenR) dPosR = 0;
            mL += wl * 0.8f; mR += wr * 0.8f;
        }
        oL = mL * master; oR = mR * master;
    }
};

// ---------------------------------------------------------------------------------------
// Blackwater's recorded score. Files are converted at packaging time to bounded
// stereo PCM; the real-time thread only interpolates samples and smooths gains.
// Separate cursors survive mode changes, so a threat flicker cannot restart a song.
// The final 1.5 seconds overlap the beginning, including when the source is not a loop.
// ---------------------------------------------------------------------------------------
struct RecordedScore {
    static constexpr int RATE = 22050, BLACKWATER_TRACKS = 3, TRACKS = 4;
    struct Track { std::vector<short> pcm; double pos = 0; float gain = 0; } tracks[TRACKS];
    int target = -1, mode = MUSIC_OFF;
    float intensity = 0, intensitySm = 0, presence = 0;
    float kUp = 0, kDown = 0, kIntensity = 0;
    double step = 0.5;

    static bool load(const std::string& path, std::vector<short>& out, int maxSeconds = 180) {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        // Bound file size before allocating or decoding PCM.
        if (len < 44 || len > RATE * 4 * maxSeconds + 4096) { fclose(f); return false; }
        std::vector<unsigned char> bytes((size_t)len);
        bool read = fread(bytes.data(), 1, bytes.size(), f) == bytes.size(); fclose(f);
        if (!read || memcmp(bytes.data(), "RIFF", 4) || memcmp(bytes.data()+8, "WAVE", 4)) return false;
        auto u16 = [&](size_t p) { return (unsigned)bytes[p] | (unsigned)bytes[p+1] << 8; };
        auto u32 = [&](size_t p) { return u16(p) | u16(p+2) << 16; };
        bool format = false;
        for (size_t p = 12; p + 8 <= bytes.size();) {
            size_t n = u32(p+4), data = p+8;
            if (n > bytes.size() - data) return false;
            if (!memcmp(bytes.data()+p, "fmt ", 4)) {
                format = n >= 16 && u16(data)==1 && u16(data+2)==2 &&
                         u32(data+4)==RATE && u16(data+12)==4 && u16(data+14)==16;
            } else if (!memcmp(bytes.data()+p, "data", 4)) {
                if (!format || n < RATE*4 || n > (size_t)RATE*4*maxSeconds || n%4) return false;
                out.resize(n/2); memcpy(out.data(), bytes.data()+data, n); return true;
            }
            p = data + n + (n & 1);
        }
        return false;
    }
    void init(int sr, bool enabled) {
        step = (double)RATE / sr;
        kUp = 1.0f-std::exp(-1.0f/(sr*1.2f)); kDown = 1.0f-std::exp(-1.0f/(sr*1.2f));
        kIntensity = 1.0f-std::exp(-1.0f/(sr*2.0f));
        if (!enabled) return;
        char exe[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string dir(exe); size_t slash = dir.find_last_of("\\/");
        dir = slash == std::string::npos ? "" : dir.substr(0, slash+1);
        const std::string roots[] = {dir+"assets/extraction/audio/", dir+"../assets/extraction/audio/",
                                     "assets/extraction/audio/", "../assets/extraction/audio/"};
        const char* names[] = {"factory.wav", "insistent.wav", "caverns.wav"};
        for (int t=0; t<BLACKWATER_TRACKS; ++t) for (const auto& root:roots)
            if (load(root+names[t], tracks[t].pcm)) break;
        const std::string infectionPath = "assets/infection/audio/post_apocalyptic_wastelands.wav";
        for (const auto& prefix : {dir, dir+"../", std::string(), std::string("../")})
            if (load(prefix+infectionPath, tracks[BLACKWATER_TRACKS].pcm, 330)) break;
    }
    bool setMode(int m) {
        if (m == MUSIC_INFECTION && mode != MUSIC_INFECTION) tracks[BLACKWATER_TRACKS].pos = 0;
        mode = m;
        int t = m == MUSIC_INFECTION ? BLACKWATER_TRACKS : m == MUSIC_EXPLORATION ? 0 : m == MUSIC_THREAT || m == MUSIC_EVACUATION ? 1 : m == MUSIC_CONTAINMENT ? 2 : -1;
        target = t >= 0 && !tracks[t].pcm.empty() ? t : -1;
        return target >= 0;
    }
    void reset() {
        for (auto& t:tracks) { t.pos=0; t.gain=0; }
        intensitySm=presence=0;
    }
    void render(float& left, float& right) {
        left=right=0;
        intensitySm += (intensity-intensitySm)*kIntensity;
        presence += ((target>=0?1.0f:0.0f)-presence)*kDown;
        float level = mode == MUSIC_INFECTION ? .025f + .385f*intensitySm : .62f + .25f*intensitySm;
        if (mode==MUSIC_EVACUATION) level=.90f;
        for (int i=0;i<TRACKS;++i) {
            Track& t=tracks[i];
            float goal=i==target?level:0;
            t.gain += (goal-t.gain)*(goal>t.gain?kUp:kDown);
            if (t.pcm.empty() || (goal==0 && t.gain<.00001f)) { t.gain=0; continue; }
            const size_t frames=t.pcm.size()/2;
            const size_t overlap=std::min<size_t>((size_t)(RATE*1.5),frames/4);
            auto sample = [&](double pos, int channel) {
                size_t p=(size_t)pos, next=std::min(p+1,frames-1);
                float fract=(float)(pos-p);
                return (t.pcm[p*2+channel]+(t.pcm[next*2+channel]-t.pcm[p*2+channel])*fract)/32768.0f;
            };
            float l=sample(t.pos,0), r=sample(t.pos,1);
            if (t.pos >= frames-overlap) {
                double head=t.pos-(frames-overlap); float blend=(float)(head/overlap);
                // Complementary gains preserve continuity without a loudness spike.
                blend=blend*blend*(3-2*blend);
                l+=(sample(head,0)-l)*blend; r+=(sample(head,1)-r)*blend;
            }
            left+=l*t.gain; right+=r*t.gain;
            t.pos+=step;
            if(t.pos>=frames)t.pos=overlap+(t.pos-frames);
        }
    }
};

// ---------------------------------------------------------------------------------------
// short stereo room reverb (4 damped combs + 2 allpasses per side), wet level = setReverbAmount
// ---------------------------------------------------------------------------------------
struct Reverb {
    static const int NC = 4, NA = 2;
    std::vector<float> comb[2][NC], ap[2][NA];
    int cp[2][NC] = {}, ap_[2][NA] = {};
    float damp[2][NC] = {};
    float amt = 0.15f, amtTarget = 0.15f;
    void init(int sr) {
        static const int cl[NC] = {1307, 1559, 1747, 1951}, al[NA] = {551, 443};
        float k = sr / 44100.0f;
        for (int c = 0; c < 2; c++) {
            for (int i = 0; i < NC; i++) comb[c][i].assign((int)((cl[i] + c * 37) * k), 0.0f);
            for (int i = 0; i < NA; i++) ap[c][i].assign((int)((al[i] + c * 11) * k), 0.0f);
        }
    }
    void reset() {
        for (int c = 0; c < 2; c++) {
            for (int i = 0; i < NC; i++) { std::fill(comb[c][i].begin(), comb[c][i].end(), 0.0f); cp[c][i] = 0; damp[c][i] = 0; }
            for (int i = 0; i < NA; i++) { std::fill(ap[c][i].begin(), ap[c][i].end(), 0.0f); ap_[c][i] = 0; }
        }
        amt = amtTarget;
    }
    // in: mono send; out: wet stereo (already scaled by the wet level)
    inline void process(float in, float smooth, float& oL, float& oR) {
        amt += (amtTarget - amt) * smooth;
        float fb = 0.70f + 0.18f * amt, wet = amt * 0.32f;
        float o[2];
        for (int c = 0; c < 2; c++) {
            float acc = 0;
            for (int i = 0; i < NC; i++) {
                std::vector<float>& b = comb[c][i];
                int& p = cp[c][i];
                float y = b[p];
                damp[c][i] += (y - damp[c][i]) * 0.62f;       // high-frequency damping
                b[p] = in + damp[c][i] * fb;
                if (++p >= (int)b.size()) p = 0;
                acc += y;
            }
            acc *= 0.25f;
            for (int i = 0; i < NA; i++) {
                std::vector<float>& b = ap[c][i];
                int& p = ap_[c][i];
                float v = b[p];
                float y = -acc + v;
                b[p] = acc + v * 0.5f;
                if (++p >= (int)b.size()) p = 0;
                acc = y;
            }
            o[c] = acc * wet;
        }
        oL = o[0]; oR = o[1];
    }
};

// returns sample data (mono s16) for one variation of one sound
// output peak (0..1) and end fade (ms) per sound; shared by the synthesized and the sampled (WAV) banks
static void soundTuning(int id, float& peak, float& fade) {
    peak = 0.6f; fade = 12.0f;
    switch (id) {
    case SND_RIFLE: peak = 0.92f; fade = 40; break;
    case SND_PISTOL: peak = 0.82f; fade = 30; break;
    case SND_ENEMY_SHOT: peak = 0.80f; fade = 40; break;
    case SND_EXPLOSION: peak = 0.98f; fade = 80; break;
    case SND_HIT: peak = 0.55f; break;
    case SND_HEADSHOT: peak = 0.6f; break;
    case SND_RELOAD: peak = 0.65f; break;
    case SND_FOOTSTEP: peak = 0.5f; break;
    case SND_EMPTY: peak = 0.5f; break;
    case SND_HURT: peak = 0.65f; break;
    case SND_UI: peak = 0.4f; break;
    case SND_BOUNCE: peak = 0.5f; break;
    case SND_PICKUP: peak = 0.4f; break;
    case SND_KNIFE: peak = 0.5f; break;
    case SND_MAG_OUT: peak = 0.5f; break;
    case SND_MAG_IN: peak = 0.55f; break;
    case SND_BOLT: peak = 0.6f; break;
    case SND_SLIDE: peak = 0.5f; break;
    case SND_BODY_SLIDE: peak = 0.55f; fade = 120; break;
    case SND_MANTLE: peak = 0.5f; fade = 50; break;
    case SND_BASH_SWING: peak = 0.5f; fade = 30; break;
    case SND_BASH_HIT: peak = 0.75f; fade = 40; break;
    case SND_EQUIP: peak = 0.4f; break;
    case SND_RIFLE_TAIL: peak = 0.5f; fade = 150; break;
    case SND_STEP_CONCRETE: peak = 0.5f; break;
    case SND_STEP_METAL: peak = 0.55f; fade = 60; break;
    case SND_STEP_SAND: peak = 0.42f; break;
    case SND_STEP_WOOD: peak = 0.5f; break;
    case SND_STEP_GROUND: peak = 0.46f; break;
    case SND_STEP_ASPHALT: peak = 0.48f; break;
    case SND_ENEMY_STEP: peak = 0.52f; break;
    case SND_IMPACT_CONCRETE: peak = 0.62f; break;
    case SND_IMPACT_METAL: peak = 0.62f; fade = 60; break;
    case SND_IMPACT_SAND: peak = 0.5f; break;
    case SND_IMPACT_WOOD: peak = 0.6f; break;
    case SND_IMPACT_GROUND: peak = 0.55f; break;
    case SND_JUMP: peak = 0.36f; break;
    case SND_LAND: peak = 0.6f; break;
    case SND_ENEMY_PAIN: peak = 0.6f; break;
    case SND_ENEMY_DEATH: peak = 0.68f; fade = 60; break;
    case SND_ENEMY_ALERT: peak = 0.66f; break;
    case SND_HITMARKER: peak = 0.50f; break;
    case SND_HITMARKER_HEAD: peak = 0.55f; fade = 40; break;
    case SND_KILL: peak = 0.60f; fade = 40; break;
    case SND_HEARTBEAT: peak = 0.60f; fade = 30; break;
    case SND_WHIZ: peak = 0.55f; fade = 30; break;
    case SND_UI_CLICK: peak = 0.40f; break;
    case SND_UI_HOVER: peak = 0.25f; break;
    case SND_PICKUP_HEALTH: peak = 0.42f; fade = 40; break;
    case SND_PICKUP_ARMOR: peak = 0.50f; fade = 40; break;
    case SND_POWERUP: peak = 0.45f; fade = 80; break;
    case SND_EXPLODE_TAIL: peak = 0.55f; fade = 200; break;
    case SND_SHELL_RIFLE: peak = 0.35f; fade = 30; break;
    case SND_SHELL_SHOTGUN: peak = 0.35f; fade = 30; break;
    case SND_SHELL_PISTOL: peak = 0.30f; fade = 30; break;
    case SND_SPITTER: peak = 0.62f; fade = 50; break;
    case SND_ZOMBIE_GROWL: peak = 0.66f; fade = 80; break;
    case SND_BOSS_ROAR: peak = 0.85f; fade = 150; break;
    case SND_WAVE_START: peak = 0.70f; fade = 200; break;
    case SND_WAVE_CLEAR: peak = 0.55f; fade = 200; break;
    case SND_SHOTGUN: peak = 0.95f; fade = 80; break;
    case SND_SMG: peak = 0.80f; fade = 40; break;
    case SND_INFECTION_SCREAM: peak=.90f; fade=160; break;
    case SND_STALKER_INHALE: peak=.55f; fade=120; break;
    case SND_STALKER_SCRATCH: peak=.72f; fade=60; break;
    case SND_STALKER_HEART: peak=.68f; fade=160; break;
    case SND_EX_STALKER: peak=.62f; fade=200; break;
    case SND_EX_CHOIR: peak=.78f; fade=200; break;
    case SND_EX_TOXIC_LAUNCH: peak=.64f; fade=45; break;
    case SND_EX_TOXIC_SPLASH: peak=.66f; fade=120; break;
    case SND_EX_HEAVY_IMPACT: peak=.78f; fade=100; break;
    case SND_EX_SLAM: peak=.84f; fade=180; break;
    case SND_EX_ATTACK_VOICE: peak=.63f; fade=80; break;
    case SND_AIR_ENGINE: peak=.50f; fade=160; break;
    case SND_AIR_RELEASE: peak=.53f; fade=40; break;
    case SND_AIR_INCOMING: peak=.57f; fade=55; break;
    case SND_AIR_IMPACT: peak=.94f; fade=180; break;
    case SND_AIR_RUMBLE: peak=.68f; fade=320; break;
    case SND_AIR_DEBRIS: peak=.43f; fade=250; break;
    case SND_LAUNCHER:peak=.88f;fade=70;break;
    case SND_ENERGY:peak=.76f;fade=60;break;
    case SND_BR_DMR:peak=.94f;fade=60;break;
    case SND_BOLT_SNIPER:peak=.97f;fade=90;break;
    case SND_ANTI_MATERIEL:peak=.98f;fade=110;break;
    case SND_LMG:peak=.94f;fade=60;break;
    case SND_ROTARY:peak=.90f;fade=40;break;
    case SND_REVOLVER:peak=.90f;fade=50;break;
    case SND_PUMP_SG:peak=.95f;fade=80;break;
    case SND_AUTO_SG:peak=.95f;fade=70;break;
    case SND_GRENADE_LAUNCHER:peak=.88f;fade=70;break;
    case SND_RPG_LAUNCH:peak=.92f;fade=90;break;
    case SND_FLINTLOCK:peak=.90f;fade=80;break;
    case SND_SUPP_RIFLE:peak=.55f;fade=40;break;
    case SND_SUPP_SMG:peak=.52f;fade=35;break;
    case SND_SUPP_PISTOL:peak=.52f;fade=35;break;
    case SND_SUPP_SNIPER:peak=.60f;fade=60;break;
    case SND_SUPP_SHOTGUN:peak=.62f;fade=60;break;
    case SND_RELOAD_BELT:peak=.62f;fade=40;break;
    case SND_RELOAD_CYLINDER:peak=.58f;fade=40;break;
    case SND_RELOAD_CELL:peak=.55f;fade=40;break;
    case SND_RELOAD_BREECH:peak=.62f;fade=40;break;
    default: break;
    }
}

// Blackwater's sound palette is synthesized independently of the zombie bank.
static Buf synthExtraction(int sr,int var,int kind) {
    Rng R(814221+var*71+kind*503);float dur=kind==2?1.1f:kind==3?2.8f:kind==1?2.7f:1.25f;
    Buf b=mk(sr,dur);float lp=0,phase=0;
    for(size_t i=0;i<b.size();i++) {
        float t=(float)i/sr,env=std::min(1.f,t/.04f)*std::min(1.f,(dur-t)/.15f);
        lp+=(R.f()-lp)*.055f;float v=0;
        if(kind==2){float blade=std::pow(.5f+.5f*std::sin(TAU*19*t),6);v=(lp*.7f+std::sin(TAU*61*t)*.23f)*(.25f+blade*1.7f);}
        else if(kind==1){phase+=TAU*(145+var*7+23*std::sin(t*3))/sr;v=(std::sin(phase)+.48f*std::sin(phase*1.498f)+.3f*std::sin(phase*2.09f))*.30f*(.6f+.4f*std::sin(t*8))+lp*.2f;}
        else if(kind==3){v=.24f*std::sin(TAU*43*t)*std::sin(t*.7f)+lp*.55f;v+=.11f*std::sin(TAU*(410*t+8*std::sin(t*2)))*std::pow(std::max(0.f,std::sin(t*1.4f)),8);}
        else {phase+=TAU*(95+60*std::sin(t*9)+var*9)/sr;v=.30f*std::sin(phase)*std::exp(-t*2)+lp*(.8f+.5f*std::sin(t*31));}
        b[i]=v*env;
    }return b;
}

// Each combat cue is pre-layered into one bounded voice. The slam's low tail is
// deliberately short; the existing room reverb supplies spatial decay at play time.
static Buf synthExtractionCombat(int sr,int var,int kind) {
    const float durations[]={.48f,1.25f,.90f,1.65f,.72f};
    const float dur=durations[kind];Buf b=mk(sr,dur);Rng rng(991783+var*73+kind*271);
    float slow=0,mid=0,phase=0,grit=0;
    const float slowCoef=rcoef(180.f,sr),midCoef=rcoef(1700.f,sr),gritCoef=rcoef(kind==3?620.f:1150.f,sr);
    for(size_t i=0;i<b.size();i++) {
        float t=float(i)/sr,n=rng.f();slow+=(n-slow)*slowCoef;mid+=(n-mid)*midCoef;
        float attack=std::min(1.f,t/.006f),v=0;
        if(kind==0) { // wet constriction, then a short pressurized release
            float f=220+var*13+620*std::exp(-t*14);phase+=TAU*f/sr;
            v=(.32f*std::sin(phase)+mid*.74f)*std::exp(-t*8);
            v+=slow*(.4f+.6f*std::pow(std::max(0.f,std::sin(t*86)),4))*std::exp(-t*5)*1.7f;
        } else if(kind==1) { // liquid slap, broken droplets and vapor hiss
            phase+=TAU*(105+170*std::exp(-t*8)+var*4)/sr;
            float bubbles=std::pow(.5f+.5f*std::sin(t*39+1.7f*std::sin(t*17)),7);
            v=(mid*.8f+.22f*std::sin(phase))*std::exp(-t*9);
            v+=slow*bubbles*2.2f*std::exp(-t*2.8f)+(n-mid)*.045f*std::exp(-t*3.4f);
        } else if(kind==2||kind==3) {
            bool slam=kind==3;phase+=TAU*((slam?47.f:69.f)+(slam?50.f:80.f)*std::exp(-t*20)+var*2)/sr;
            grit+=(n-grit)*gritCoef;
            v=.62f*std::sin(phase)*std::exp(-t*(slam?4.1f:8.f));
            v+=grit*1.6f*std::exp(-t*10)+(n-mid)*.11f*std::exp(-t*48);
            v+=slow*.55f*std::exp(-t*(slam?2.7f:5.f));
        } else { // short breath-driven attack effort, distinct from ambient groans
            phase+=TAU*(118+var*9-40*std::min(1.f,t/.5f)+14*std::sin(t*24))/sr;
            float breath=std::sin(PI*clampf(t/dur,0,1));
            v=(std::sin(phase)*.25f+std::sin(phase*2.01f)*.12f+mid*.62f)*breath*std::exp(-t*2.1f);
        }
        b[i]=v*attack*std::min(1.f,(dur-t)/.05f);
    }
    return b;
}

// Original aircraft/ordnance recordings synthesized at startup. Each cue is
// layered into one mixer voice; sample loading can still replace it later.
static Buf synthAir(int sr,int var,int kind) {
    const float duration[]={1.28f,.34f,.78f,1.75f,3.15f,2.2f};
    const float dur=duration[kind];Buf b=mk(sr,dur);Rng random(0x30ac130u+var*197+kind*877);
    if(kind==1) {
        noiseBand(b,sr,random,0,.11f,.37f,1180+var*80,1.1f,45);
        noiseBand(b,sr,random,.035f,.22f,.20f,310,.8f,17);
        noiseHP(b,sr,random,.025f,.28f,.08f,2600,13);
    } else if(kind==3) {
        noiseHP(b,sr,random,0,.12f,.20f,1800,65);
        noiseLP(b,sr,random,0,1.3f,.83f,3700,110,13,3.8f);
        noiseBand(b,sr,random,.018f,1.6f,.35f,83+var*6,.72f,3.8f);
        // Sparse, dark environmental reflections, never repeated full blasts.
        for(int echo=0;echo<3;echo++)noiseLP(b,sr,random,.13f+echo*.19f,.65f,.13f/(echo+1),570,90,7,7);
    } else if(kind==5) {
        for(int shard=0;shard<12;shard++) {
            float at=.08f+shard*.137f+random.r(0,.10f);
            noiseBand(b,sr,random,at,.15f,random.r(.05f,.17f)*(1-at/dur),random.r(340,2300),random.r(.7f,1.5f),random.r(24,43));
        }
        noiseLP(b,sr,random,.04f,2.f,.14f,700,130,4,2.5f,.08f);
    }
    float low=0,body=0,phase=0,phase2=0;
    const float lowCoef=rcoef(kind==0?190.f:kind==4?95.f:650.f,sr);
    const float bodyCoef=rcoef(kind==0?1400.f:kind==4?390.f:3700.f,sr);
    for(size_t i=0;i<b.size();i++) {
        const float t=float(i)/sr,u=t/dur,n=random.f();
        low+=(n-low)*lowCoef;
        body+=(n-body)*bodyCoef;
        float v=0;
        if(kind==0) {
            // Four engines form a broad propeller/turbine band, not helicopter chopping.
            phase+=TAU*(83.f+var*2.f)/sr;phase2+=TAU*121.f/sr;
            const float envelope=std::min(1.f,t/.15f)*std::min(1.f,(dur-t)/.19f);
            v=(low*1.3f+body*.30f+std::sin(phase)*.12f+std::sin(phase*2.013f)*.055f+
               std::sin(phase2)*.065f)*envelope*(.91f+.09f*std::sin(t*9));
        } else if(kind==2) {
            phase+=TAU*(420+var*25+1250*u*u)/sr;
            const float envelope=std::pow(std::sin(PI*clampf(u,0,1)),.55f);
            v=(std::sin(phase)*.16f+std::sin(phase*1.017f)*.08f+(n-body)*.07f+body*.22f)*envelope*(.38f+.62f*u);
        } else if(kind==3) {
            phase+=TAU*(44+64*std::exp(-t*15)+var*2)/sr;
            v=.46f*std::sin(phase)*std::exp(-t*5.2f)*std::min(1.f,t/.002f);
        } else if(kind==4) {
            phase+=TAU*(38+var*2+12*std::exp(-t*2.2f))/sr;
            phase2+=TAU*(63+var*1.5f)/sr;
            const float env=std::min(1.f,t/.045f)*std::exp(-t*1.3f);
            v=(low*2.1f+body*.40f+std::sin(phase)*.16f+std::sin(phase2)*.055f)*env;
        }
        b[i]+=v;
    }
    return b;
}

// SP-03/SP-06/M320-class launcher report is the GUN_GL thump (synthSound routes
// SND_LAUNCHER there; weaponAudioProfile sends rockets to SND_RPG_LAUNCH).
// Energy report: capacitor chirp + cell whine over a soft pressure pulse.
static Buf synthArsenalReport(int sr,int var,bool energy) {
    if (!energy) return synthGunClass(sr, var, GUN_GL, 14800);
    Buf b=mk(sr,.42f);Rng rng(730913+var*191+503);
    friedlander(b, sr, 0.0f, 0.35f, 0.0012f, 0.12f);
    float low=0,mid=0,phase=0;
    for(size_t i=0;i<b.size();i++) {
        const float t=float(i)/sr,n=rng.f(),attack=std::min(1.f,t/.0025f);
        low+=(n-low)*rcoef(160.f,sr);mid+=(n-mid)*rcoef(2400.f,sr);
        phase+=TAU*(390.f+var*17+850*std::exp(-t*32))/sr;
        const float tonev=std::sin(phase)+.25f*std::sin(phase*2.13f);
        b[i]+=attack*(.50f*tonev*std::exp(-t*17.f)+.12f*low*std::exp(-t*13.f)+mid*.16f*std::exp(-t*65.f));
    }
    tone(b, sr, 0.0f, 0.30f, 0.08f, 1560, 2340, 6, 4, 0.01f);                  // cell whine
    noiseHP(b, sr, rng, 0.0f, 0.10f, 0.10f, 5200, 42);                         // discharge crackle
    return b;
}

// Race cues are short grains overlapped at half duration; playback pitch is
// the rpm (death_race_effects). Engine grain: exhaust pulse train at the
// firing frequency (harmonic stack + pulse shape through a sweeping LP) with
// intake noise AM'd at the firing rate and a gear whine, replacing the old
// 3 fixed sines. Skid: band noise with 23 Hz stick-slip AM.
static Buf synthRace(int sr,int var,int kind){
    const float seconds=kind==1?.6f:kind==4?.42f:.36f;Buf b=mk(sr,seconds);Rng rng(89321+var*17+kind*103);
    if (kind==0) {   // engine: ~1230 rpm idle grain, pitch-scaled to redline in game
        float fire0=82.0f, fire1=96.0f;                                        // firing Hz across the grain
        float ph=0, lp1=0, lp2=0, intake=0;
        for(size_t i=0;i<b.size();++i){
            const float t=float(i)/sr,u=t/seconds;
            const float fire=fire0+(fire1-fire0)*u;
            ph+=TAU*fire/sr;
            float harm=0; for(int k=1;k<=12;k++) harm+=std::sin(ph*k+0.3f*k)/std::pow((float)k,1.35f);
            float cyc=ph/TAU; cyc-=std::floor(cyc);
            float pulse=std::exp(-2.2f*cyc)-0.35f;                             // exhaust pulse shape
            float src=harm*0.55f+pulse*0.8f;
            float c=rcoef(350.0f+900.0f*u,sr);                                 // exhaust LP opens with rpm
            lp1+=(src-lp1)*c; lp2+=(lp1-lp2)*c;
            intake+=(rng.f()-intake)*rcoef(1800,sr);
            float whine=0.03f*std::sin(ph*3.7f);                               // gear whine
            float env=std::pow(std::sin(PI*u),1.0f);
            b[i]=env*(std::tanh(lp2*2.6f)*0.62f+intake*0.22f*(0.6f+0.4f*std::sin(ph))+whine);
        }
        return b;
    }
    if (kind==3) {   // skid: stick-slip tyre squeal
        noiseBand(b,sr,rng,0,seconds,0.85f,920+var*60,2.0f,1.2f,0.05f);
        noiseBand(b,sr,rng,0,seconds,0.32f,2100,1.4f,1.4f,0.06f);
        noiseLP(b,sr,rng,0,seconds,0.18f,900,300,4,2.0f,0.04f);                // road roar under it
        for(size_t i=0;i<b.size();++i){
            const float t=float(i)/sr,u=t/seconds;
            b[i]*=std::pow(std::sin(PI*u),0.8f)*(0.75f+0.25f*std::sin(TAU*23*t));
        }
        return b;
    }
    float low=0,mid=0;
    for(size_t i=0;i<b.size();++i){const float t=float(i)/sr,u=t/seconds,n=rng.f();low+=(n-low)*rcoef(350,sr);mid+=(n-mid)*rcoef(2800,sr);
        const float envelope=std::pow(std::sin(PI*u),kind==4?.5f:1.f);
        if(kind==1)b[i]=envelope*(.4f*mid+.20f*std::sin(TAU*(130*t+400*t*t))+.22f*low);
        else if(kind==2)b[i]=envelope*(.48f*mid+.18f*low);
        else b[i]=envelope*(.7f*mid*std::exp(-t*10)+.4f*low+.15f*std::sin(TAU*(140*t-55*t*t)));
    }return b;
}
static Buf synthCircuit(int sr,int var,int id){
    const float seconds=id==SND_RACE_BEEP?.095f:id==SND_RACE_HORN?1.25f:id==SND_RACE_RAIL?.52f:.38f;
    Buf b=mk(sr,seconds);Rng rng(467+var*172);float bass=0,high=0;
    for(size_t i=0;i<b.size();++i){
        const float t=float(i)/sr,u=t/seconds,n=rng.f();
        bass+=(n-bass)*rcoef(210,sr);high+=(n-high)*rcoef(3100,sr);
        const float env=std::min(1.f,t*180)*std::min(1.f,(1-u)*6);
        if(id==SND_RACE_BEEP)b[i]=env*(.52f*std::sin(TAU*810*t)+.12f*std::sin(TAU*1620*t));
        else if(id==SND_RACE_HORN){
            const float p=TAU*t*(1+.002f*std::sin(13*t));
            b[i]=env*std::min(1.f,u*12)*(.31f*std::sin(p*219)+.24f*std::sin(p*277)+.23f*std::sin(p*331)+.08f*std::sin(p*438)+.14f*bass);
        }else if(id==SND_RACE_RAIL){
            const float wheel=std::exp(-std::fmod(t,.13f)*52);
            b[i]=env*(.95f*bass+wheel*(.62f*high+.21f*std::sin(TAU*137*t)));
        }else if(id==SND_RACE_HOOK){
            b[i]=env*(high*.75f*std::exp(-t*19)+std::sin(TAU*(180*t+1030*t*t))*.3f*(1-u)+.15f*std::sin(TAU*1430*t)*std::exp(-t*9));
        }else{
            const float splinter=std::exp(-std::fmod(t,.038f+var*.003f)*110);
            b[i]=env*std::exp(-t*6)*(1.5f*high+splinter*n+.4f*std::sin(TAU*105*t));
        }
    }
    return b;
}
static std::vector<short> synthSound(int id, int var, int sr) {
    Buf b;
    float peak, fade;
    soundTuning(id, peak, fade);
    switch (id) {
    case SND_RIFLE:      b = synthRifle(sr, var); break;
    case SND_PISTOL:     b = synthPistol(sr, var); break;
    case SND_ENEMY_SHOT: b = synthEnemyShot(sr, var); break;
    case SND_EXPLOSION:  b = synthExplosion(sr, var); break;
    case SND_HIT:        b = synthHit(sr, var); break;
    case SND_HEADSHOT:   b = synthHeadshot(sr, var); break;
    case SND_RELOAD:     b = synthReload(sr, var); break;
    case SND_FOOTSTEP:   b = synthStep(sr, S_CONCRETE, var + 20); break;
    case SND_EMPTY:      b = synthEmpty(sr, var); break;
    case SND_HURT:       b = synthHurt(sr, var); break;
    case SND_UI:         b = synthUI(sr, var); break;
    case SND_BOUNCE:     b = synthBounce(sr, var); break;
    case SND_PICKUP:     b = synthPickup(sr, var); break;
    case SND_KNIFE:      b = synthKnife(sr, var); break;
    case SND_MAG_OUT:    b = synthMagOut(sr, var); break;
    case SND_MAG_IN:     b = synthMagIn(sr, var); break;
    case SND_BOLT:       b = synthBolt(sr, var); break;
    case SND_SLIDE:      b = synthSlide(sr, var); break;
    case SND_EQUIP:      b = synthEquip(sr, var); break;
    case SND_RIFLE_TAIL: b = synthRifleTail(sr, var); break;
    case SND_STEP_CONCRETE: b = synthStep(sr, S_CONCRETE, var); break;
    case SND_STEP_METAL:    b = synthStep(sr, S_METAL, var); break;
    case SND_STEP_SAND:     b = synthStep(sr, S_SAND, var); break;
    case SND_STEP_WOOD:     b = synthStep(sr, S_WOOD, var); break;
    case SND_STEP_GROUND:   b = synthStep(sr, S_GROUND, var); break;
    case SND_STEP_ASPHALT:  b = synthStep(sr, S_ASPHALT, var); break;
    case SND_ENEMY_STEP:    b = synthEnemyStep(sr, var); break;
    case SND_IMPACT_CONCRETE: b = synthImpact(sr, S_CONCRETE, var); break;
    case SND_IMPACT_METAL:    b = synthImpact(sr, S_METAL, var); break;
    case SND_IMPACT_SAND:     b = synthImpact(sr, S_SAND, var); break;
    case SND_IMPACT_WOOD:     b = synthImpact(sr, S_WOOD, var); break;
    case SND_IMPACT_GROUND:   b = synthImpact(sr, S_GROUND, var); break;
    case SND_JUMP:       b = synthJump(sr, var); break;
    case SND_LAND:       b = synthLand(sr, var); break;
    case SND_ENEMY_PAIN: b = synthPain(sr, var); break;
    case SND_ENEMY_DEATH:b = synthDeath(sr, var); break;
    case SND_ENEMY_ALERT:b = synthAlert(sr, var); break;
    case SND_HITMARKER:      b = synthHitmarker(sr, var); break;
    case SND_HITMARKER_HEAD: b = synthHitmarkerHead(sr, var); break;
    case SND_KILL:           b = synthKill(sr, var); break;
    case SND_HEARTBEAT:      b = synthHeartbeat(sr, var); break;
    case SND_WHIZ:           b = synthWhiz(sr, var); break;
    case SND_UI_CLICK:       b = synthUIClick(sr, var); break;
    case SND_UI_HOVER:       b = synthUIHover(sr, var); break;
    case SND_PICKUP_HEALTH:  b = synthPickupHealth(sr, var); break;
    case SND_PICKUP_ARMOR:   b = synthPickupArmor(sr, var); break;
    case SND_POWERUP:        b = synthPowerup(sr, var); break;
    case SND_EXPLODE_TAIL:   b = synthExplodeTail(sr, var); break;
    case SND_SHELL_RIFLE:    b = synthShellRifle(sr, var); break;
    case SND_SHELL_SHOTGUN:  b = synthShellShotgun(sr, var); break;
    case SND_SHELL_PISTOL:   b = synthShellPistol(sr, var); break;
    case SND_SPITTER:        b = synthSpitter(sr, var); break;
    case SND_ZOMBIE_GROWL:   b = synthZombieGrowl(sr, var); break;
    case SND_BOSS_ROAR:      b = synthBossRoar(sr, var); break;
    case SND_WAVE_START:     b = synthWaveStart(sr, var); break;
    case SND_WAVE_CLEAR:     b = synthWaveClear(sr, var); break;
    case SND_SHOTGUN:        b = synthShotgun(sr, var); break;
    case SND_SMG:            b = synthSmg(sr, var); break;
    case SND_EX_STALKER: b=synthDistantMoan(sr,var);break;
    case SND_NIGHT_LIFT_MOTOR: b=synthAir(sr,var,0);break;
    case SND_NIGHT_LIFT_DOOR: b=synthExtractionCombat(sr,var,0);break;
    case SND_NIGHT_LIFT_CHIME: b=synthArsenalReport(sr,var,true);break;
    case SND_STALKER_INHALE: b=synthStalkerInhale(sr,var);break;
    case SND_STALKER_SCRATCH: b=synthClawScratch(sr,var);break;
    case SND_STALKER_HEART: b=synthStalkerHeart(sr,var);break;
    case SND_INFECTION_SCREAM: b=synthInfectionScream(sr,var);break;
    case SND_EX_CHOIR: b=synthChoirHorror(sr,var);break;
    case SND_EX_ROTORS: b=synthExtraction(sr,var,2);break;
    case SND_EX_AMBIENCE: b=synthExtraction(sr,var,3);break;
    case SND_EX_TOXIC_LAUNCH: b=synthExtractionCombat(sr,var,0);break;
    case SND_EX_TOXIC_SPLASH: b=synthExtractionCombat(sr,var,1);break;
    case SND_EX_HEAVY_IMPACT: b=synthExtractionCombat(sr,var,2);break;
    case SND_EX_SLAM: b=synthExtractionCombat(sr,var,3);break;
    case SND_EX_ATTACK_VOICE: b=synthAttackShriek(sr,var);break;
    case SND_AIR_ENGINE: b=synthAir(sr,var,0);break;
    case SND_AIR_RELEASE: b=synthAir(sr,var,1);break;
    case SND_AIR_INCOMING: b=synthAir(sr,var,2);break;
    case SND_AIR_IMPACT: b=synthAir(sr,var,3);break;
    case SND_AIR_RUMBLE: b=synthAir(sr,var,4);break;
    case SND_AIR_DEBRIS: b=synthAir(sr,var,5);break;
    case SND_LAUNCHER:b=synthArsenalReport(sr,var,false);break;
    case SND_ENERGY:b=synthArsenalReport(sr,var,true);break;
    case SND_BODY_SLIDE: b = synthBodySlide(sr, var); break;
    case SND_MANTLE:     b = synthMantle(sr, var); break;
    case SND_BASH_SWING: b = synthBashSwing(sr, var); break;
    case SND_BASH_HIT:   b = synthBashHit(sr, var); break;
    case SND_RACE_ENGINE: b=synthRace(sr,var,0);break;
    case SND_RACE_NITRO: b=synthRace(sr,var,1);break;
    case SND_RACE_WIND: b=synthRace(sr,var,2);break;
    case SND_RACE_SKID: b=synthRace(sr,var,3);break;
    case SND_RACE_TIRE: b=synthRace(sr,var,4);break;
    case SND_RACE_BEEP:case SND_RACE_HORN:case SND_RACE_RAIL:case SND_RACE_HOOK:case SND_RACE_WOOD:
        b=synthCircuit(sr,var,id);break;
    case SND_BR_DMR:        b=synthGunClass(sr,var,GUN_BR_DMR,14900);break;
    case SND_BOLT_SNIPER:   b=synthGunClass(sr,var,GUN_BOLT_SNP,15000);break;
    case SND_ANTI_MATERIEL: b=synthGunClass(sr,var,GUN_ANTI_MAT,15100);break;
    case SND_LMG:           b=synthGunClass(sr,var,GUN_LMG,15200);break;
    case SND_ROTARY:        b=synthGunClass(sr,var,GUN_ROTARY,15300);break;
    case SND_REVOLVER:      b=synthGunClass(sr,var,GUN_REVOLVER,15400);break;
    case SND_PUMP_SG:       b=synthGunClass(sr,var,GUN_PUMP_SG,15500);break;
    case SND_AUTO_SG:       b=synthGunClass(sr,var,GUN_AUTO_SG,15600);break;
    case SND_GRENADE_LAUNCHER: b=synthGunClass(sr,var,GUN_GL,14800);break;
    case SND_RPG_LAUNCH:    b=synthRpgLaunch(sr,var);break;
    case SND_FLINTLOCK:     b=synthFlintlock(sr,var);break;
    case SND_SUPP_RIFLE:    b=synthGunClass(sr,var,GUN_SUPP_RIFLE,15700);break;
    case SND_SUPP_SMG:      b=synthGunClass(sr,var,GUN_SUPP_SMG,15800);break;
    case SND_SUPP_PISTOL:   b=synthGunClass(sr,var,GUN_SUPP_PISTOL,15900);break;
    case SND_SUPP_SNIPER:   b=synthGunClass(sr,var,GUN_SUPP_SNP,16000);break;
    case SND_SUPP_SHOTGUN:  b=synthGunClass(sr,var,GUN_SUPP_SG,16100);break;
    case SND_RELOAD_BELT:   b=synthReloadBelt(sr,var);break;
    case SND_RELOAD_CYLINDER: b=synthReloadCylinder(sr,var);break;
    case SND_RELOAD_CELL:   b=synthReloadCell(sr,var);break;
    case SND_RELOAD_BREECH: b=synthReloadBreech(sr,var);break;
    default: b = mk(sr, 0.01f); break;
    }
    return finish(b, sr, peak, fade);
}

// ---------------------------------------------------------------------------------------
// Audio class
// ---------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------
// optional recorded samples: assets/sfx/<soundname>_<N>.wav (N = 0,1,2,...) replace the synthesized
// variations of that sound. PCM 8/16/24/32-bit or float32, mono or stereo (mixed down), any rate
// (linearly resampled). Missing files / bad files fall back to the synthesized bank.
// ---------------------------------------------------------------------------------------
static bool dirExists(const std::string& d) { DWORD a = GetFileAttributesA(d.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static const std::string& sfxRoot() {
    static std::string root;
    static bool done = false;
    if (done) return root;
    done = true;
    if (getenv("MW4_NOSAMPLES")) return root;     // A/B switch: force the synthesized bank
    char buf[MAX_PATH] = {0};
    std::string exeDir;
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
        exeDir = buf;
        size_t sl = exeDir.find_last_of("\\/");
        exeDir = (sl == std::string::npos) ? "" : exeDir.substr(0, sl + 1);
    }
    const std::string cands[] = { exeDir + "assets\\sfx\\", exeDir + "..\\assets\\sfx\\", "assets\\sfx\\", "..\\assets\\sfx\\" };
    for (const auto& c : cands) if (dirExists(c)) { root = c; break; }
    return root;
}
static bool loadWavFile(const std::string& path, Buf& out, int targetSr) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 44 || len > 24 * 1024 * 1024) { fclose(f); return false; }
    std::vector<unsigned char> d((size_t)len);
    size_t rd = fread(d.data(), 1, d.size(), f);
    fclose(f);
    if (rd != d.size() || memcmp(d.data(), "RIFF", 4) || memcmp(d.data() + 8, "WAVE", 4)) return false;
    auto u16 = [&](size_t o) { return (int)(d[o] | (d[o + 1] << 8)); };
    auto u32 = [&](size_t o) { return (uint32_t)(d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | ((uint32_t)d[o + 3] << 24)); };
    int fmtTag = 0, ch = 0, bits = 0, rate = 0;
    size_t dataOff = 0, dataLen = 0;
    for (size_t p = 12; p + 8 <= d.size();) {
        uint32_t cl = u32(p + 4);
        if (!memcmp(&d[p], "fmt ", 4) && p + 8 + 16 <= d.size()) {
            fmtTag = u16(p + 8); ch = u16(p + 10); rate = (int)u32(p + 12); bits = u16(p + 22);
            if (fmtTag == 0xFFFE && cl >= 26 && p + 8 + 26 <= d.size()) fmtTag = u16(p + 8 + 24);   // WAVE_FORMAT_EXTENSIBLE sub-format
        } else if (!memcmp(&d[p], "data", 4)) {
            dataOff = p + 8; dataLen = std::min<size_t>(cl, d.size() - dataOff); break;
        }
        p += 8 + (size_t)cl + (cl & 1);
    }
    if (!dataLen || ch < 1 || ch > 2 || rate < 4000 || rate > 192000) return false;
    bool isFloat = fmtTag == 3 && bits == 32;
    if (!(fmtTag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) && !isFloat) return false;
    int bps = bits / 8;
    size_t frames = dataLen / ((size_t)bps * ch);
    Buf mono(frames);
    for (size_t i = 0; i < frames; i++) {
        float acc = 0;
        for (int c = 0; c < ch; c++) {
            const unsigned char* q = &d[dataOff + (i * ch + c) * bps];
            float v;
            if (isFloat) { float fv; memcpy(&fv, q, 4); v = fv; }
            else if (bits == 8) v = ((int)q[0] - 128) / 128.0f;
            else if (bits == 16) v = (short)(q[0] | (q[1] << 8)) / 32768.0f;
            else if (bits == 24) v = (int)((q[0] << 8) | (q[1] << 16) | ((uint32_t)q[2] << 24)) / 2147483648.0f;
            else v = (int)(q[0] | (q[1] << 8) | (q[2] << 16) | ((uint32_t)q[3] << 24)) / 2147483648.0f;
            acc += v;
        }
        mono[i] = acc / ch;
    }
    if (rate == targetSr) { out.swap(mono); return !out.empty(); }
    // resample (linear; lowpass first when downsampling)
    if (rate > targetSr) lpFilter(mono, rate, targetSr * 0.42f, 2);
    size_t n = (size_t)((double)frames * targetSr / rate);
    out.assign(n, 0.0f);
    for (size_t i = 0; i < n; i++) {
        double pos = (double)i * rate / targetSr; size_t i0 = (size_t)pos; float fr = (float)(pos - i0);
        float a = mono[std::min(i0, frames - 1)], b = mono[std::min(i0 + 1, frames - 1)];
        out[i] = a + (b - a) * fr;
    }
    return !out.empty();
}
// loudness of the synthesized bank per sound (mean rms over the first 250 ms; re-measured for the
// audio overhaul with the offline synth bank, MW4_NOSAMPLES=1. Extraction/air rows keep their
// conservative authored targets; 0 = retain recorded dynamics, no loudness match).
// Recorded gunshots are very impulsive (high crest factor) and would sit 8-12 dB below the synthesized ones at the same peak,
// so a sampled variation is brought to the same short-term loudness by a soft-clipped gain (peak stays at the sound's peak target).
static const float kSynthLoud[] = {
    0.2681f, 0.1765f, 0.2309f, 0.4641f, 0.0566f, 0.0807f, // rifle..
    0.0336f, 0.0593f, 0.0288f, 0.1914f, 0.0674f, 0.0351f, // reload..
    0.1147f, 0.0904f, 0.0598f, 0.0686f, 0.0413f, 0.0346f, // pickup..
    0.0694f, 0.0973f, 0.0538f, 0.0741f, 0.0601f, 0.0650f, // equip..
    0.0837f, 0.0638f, 0.0950f, 0.0374f, 0.0769f, 0.0654f, // step_ground..
    0.0522f, 0.0860f, 0.0820f, 0.1209f, 0.2407f, 0.2277f, // impact_wood..
    0.2758f, 0.0365f, 0.0674f, 0.1525f, 0.1567f, 0.1114f, // enemy_alert..
    0.0340f, 0.0277f, 0.1447f, 0.0690f, 0.1490f, 0.1715f, // ui_click..
    0.0320f, 0.0407f, 0.0257f, 0.1964f, 0.1479f, 0.2967f, // shell_rifle..
    0.0483f, 0.1404f, 0.2832f, 0.1551f, 0.1200f, 0.2000f, // wave_start..
    0.1600f, 0.1000f, 0.1800f, 0.1700f, 0.2300f, 0.2700f, // ex_rotors..
    0.1600f, 0.1600f, 0.1000f, 0.1500f, 0.3000f, 0.2200f, // ex_attack_voice..
    0.1000f, 0.2616f, 0.1469f, 0.0000f, 0.0000f, 0.0000f, // air_debris..
    0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, // stalker_heart..
    0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, // bash_swing..
    0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, 0.0000f, // race_tire..
    0.3029f, 0.3249f, 0.4000f, 0.3235f, 0.2214f, 0.2105f, // br_dmr..
    0.2730f, 0.3209f, 0.2616f, 0.3290f, 0.2600f, 0.1321f, // pump_sg..
    0.1082f, 0.1110f, 0.1538f, 0.1539f, 0.0482f, 0.0366f, // supp_smg..
    0.0496f, 0.0312f, // reload_cell..
};
static_assert(sizeof(kSynthLoud) / sizeof(kSynthLoud[0]) == SND_COUNT, "kSynthLoud must match SoundId (re-measure with audio_test)");
static void matchLoudness(std::vector<short>& d, int sr, float peak, float target) {
    if (d.empty() || target <= 0.0f) return;
    size_t nR = std::min(d.size(), (size_t)(0.25f * sr)), nP = std::min(d.size(), (size_t)(0.6f * sr));
    auto soft = [](float x) { return x / (1.0f + std::fabs(x)); };
    auto measure = [&](float g, float& pk) {      // rms over the first 250 ms (normalised by 250 ms) after gain + soft clip, peak-normalised
        pk = 1e-6f;
        for (size_t i = 0; i < nP; i++) pk = std::max(pk, std::fabs(soft(g * d[i] / 32768.0f)));
        double e = 0;
        for (size_t i = 0; i < nR; i++) { float y = soft(g * d[i] / 32768.0f) * (peak / pk); e += (double)y * y; }
        return (float)std::sqrt(e / (0.25f * sr));
    };
    float lo = 0.3f, hi = 4.0f, pk = 0;      // gain capped at +12 dB: more would lift the room tail too much
    if (measure(lo, pk) >= target) hi = lo;
    else for (int it = 0; it < 12; it++) { float mid = std::sqrt(lo * hi); if (measure(mid, pk) < target) lo = mid; else hi = mid; }
    float g = std::sqrt(lo * hi);
    float rms = measure(g, pk);
    float norm = peak / pk;
    if (rms > target * 1.05f) norm *= target / rms;    // dense / low-crest sounds (bolt, slide...) are simply attenuated
    for (size_t i = 0; i < d.size(); i++) d[i] = (short)(clampf(soft(g * d[i] / 32768.0f) * norm, -1.0f, 1.0f) * 32700.0f);
}
// returns the number of sampled variations found for sound `id` (bank filled), 0 = use synthesis
static int loadSampledBank(int id, int sr, std::vector<std::vector<short>>& dst) {
    const std::string& root = sfxRoot();
    if (root.empty()) return 0;
    float peak, fade;
    soundTuning(id, peak, fade);
    dst.clear();
    for (int n = 0; n < 32; n++) {
        Buf b;
        if (!loadWavFile(root + PARAMS[id].name + "_" + std::to_string(n) + ".wav", b, sr)) break;
        dst.push_back(finish(b, sr, peak, fade));
        matchLoudness(dst.back(), sr, peak, kSynthLoud[id]);
    }
    return (int)dst.size();
}

struct GenJob { int id, var; std::vector<short>* dst; };
struct GenShared { std::vector<GenJob> jobs; volatile LONG next = 0; int sr = 44100; };
static DWORD WINAPI genWorker(LPVOID p) {
    GenShared* g = (GenShared*)p;
    for (;;) {
        LONG i = InterlockedIncrement(&g->next) - 1;
        if (i >= (LONG)g->jobs.size()) break;
        *g->jobs[i].dst = synthSound(g->jobs[i].id, g->jobs[i].var, g->sr);
    }
    return 0;
}

static void layerRecordedAttack(std::vector<std::vector<std::vector<short>>>& bank,
                                std::vector<char>& sampled,int sr,int dstId,int sourceId,float pitch,float gain) {
    if(!sampled[sourceId]||bank[sourceId].empty())return;
    for(size_t variation=0;variation<bank[dstId].size();variation++) {
        auto& dst=bank[dstId][variation];const auto& src=bank[sourceId][variation%bank[sourceId].size()];
        Buf b(dst.size());float lp=0,coef=rcoef(2800.f,sr);
        for(size_t i=0;i<dst.size();i++) {
            double at=double(i)*pitch;size_t j=size_t(at);float value=0;
            if(j+1<src.size())value=lerpf(float(src[j]),float(src[j+1]),float(at-j))/32768.f;
            lp+=(value-lp)*coef;b[i]=dst[i]/32768.f+lp*gain;
        }
        float peak,fade;soundTuning(dstId,peak,fade);dst=finish(b,sr,peak,fade);
    }
}

// Sampled banks (assets/sfx/<name>_N.wav) replace the synth bank wholesale, so
// the overhaul would be inaudible for exactly the guns players hear most
// (rifle/pistol/shotgun/smg/enemy_shot) if it only changed synthesis. This
// polish therefore layers what recordings tend to lack at game distance onto
// sampled gun banks: a Friedlander pressure pulse + chest thump under the
// report, the action cycle, and a quiet shell ping, plus the transient bite
// and dark early reflections. Peak ceiling is preserved (gain only ever
// attenuates). Synth banks already contain all of this by construction and
// are NOT polished (see generateSounds); calling this on them is still safe.
static void polishGunReport(std::vector<short>& pcm,int sr,int id) {
    if(pcm.empty()||sr<8000)return;
    float peak=0;for(short s:pcm)peak=std::max(peak,std::fabs(s/32768.f));
    if(peak<.0001f)return;
    size_t onset=0;while(onset<pcm.size()&&std::fabs(pcm[onset]/32768.f)<peak*.025f)onset++;
    if(onset==pcm.size())return;
    const bool light=id==SND_PISTOL||id==SND_SMG||id==SND_REVOLVER||id==SND_SUPP_PISTOL||id==SND_SUPP_SMG;
    const bool distant=id==SND_ENEMY_SHOT;
    const bool suppressed=id>=SND_SUPP_RIFLE&&id<=SND_SUPP_SHOTGUN;
    const float bite=distant?.07f:(light?.16f:.12f);
    Buf dry(pcm.size()),out(pcm.size());float low=0,coefficient=rcoef(light?2600.f:2000.f,sr);
    for(size_t i=0;i<pcm.size();i++) {
        const float input=pcm[i]/32768.f;low+=(input-low)*coefficient;
        const float t=i>=onset?float(i-onset)/sr:0;
        const float transient=std::exp(-t*(light?125.f:95.f));
        dry[i]=input*(.88f+.12f*transient)+(input-low)*bite*transient;
        out[i]=dry[i];
    }
    // pressure layer under the recording (skipped for distant/suppressed takes,
    // whose whole point is that the blast does not arrive)
    if(!distant&&!suppressed) {
        const float td=light?.0011f:(id==SND_SHOTGUN||id==SND_PUMP_SG||id==SND_AUTO_SG)?.0020f:.0014f;
        Buf layer(pcm.size(),0.0f);
        friedlander(layer,sr,float(onset)/sr,peak*.30f,td);
        tone(layer,sr,float(onset)/sr,.35f,peak*.20f,light?200.f:150.f,light?85.f:55.f,26,light?28.f:15.f);
        for(size_t i=0;i<out.size();i++)out[i]+=layer[i];
        // action cycle + shell ping the recording may not carry
        Rng R(16200+id*37+(int)pcm.size()%97);
        Buf mech(pcm.size(),0.0f);
        const float at=float(onset)/sr;
        if(id==SND_PISTOL)gunMechLayer(mech,sr,R,MECH_SLIDE,at,peak*.55f);
        else if(id==SND_SHOTGUN||id==SND_PUMP_SG)gunMechLayer(mech,sr,R,MECH_PUMP_RATTLE,at,peak*.55f);
        else if(id!=SND_LAUNCHER&&id!=SND_GRENADE_LAUNCHER&&id!=SND_RPG_LAUNCH&&id!=SND_FLINTLOCK)
            gunMechLayer(mech,sr,R,MECH_BOLT,at,peak*.5f);
        if(id==SND_RIFLE||id==SND_SMG||id==SND_PISTOL)
            shellPing(mech,sr,R,at+(id==SND_SMG?.20f:.30f),id==SND_PISTOL?5600.f:4200.f,peak*.07f);
        for(size_t i=0;i<out.size();i++)out[i]+=mech[i];
    }
    // Quiet, spectrally dark early reflections make single shots readable at
    // courtyard distances without extending the foreground muzzle blast.
    const float delays[]={.043f,.091f,.147f};
    const float gains[]={.085f,.048f,.023f};
    for(int tap=0;tap<3;tap++) {
        const size_t delay=size_t(delays[tap]*sr);float state=0;
        const float coefficient=rcoef(1900.f/(1.f+tap*.45f),sr);
        for(size_t i=delay;i<out.size();i++) {
            const float t=float(i-delay)/sr;
            state+=(dry[i-delay]-state)*coefficient;
            out[i]+=state*gains[tap]*std::exp(-t*6.f)*(light?.65f:1.f)*(suppressed?.4f:1.f);
        }
    }
    float newPeak=.0001f;for(float s:out)newPeak=std::max(newPeak,std::fabs(s));
    const float gain=std::min(1.f,peak/newPeak); // No increase in the original peak ceiling.
    for(size_t i=0;i<pcm.size();i++)pcm[i]=(short)(clampf(out[i]*gain,-.98f,.98f)*32768.f);
}

bool combatAudioRegression() {
    for(int sr:{22050,44100})for(int id:{SND_RIFLE,SND_PISTOL,SND_ENEMY_SHOT,SND_SHOTGUN,SND_SMG,SND_LAUNCHER,SND_ENERGY,
        SND_BR_DMR,SND_BOLT_SNIPER,SND_ANTI_MATERIEL,SND_LMG,SND_ROTARY,SND_REVOLVER,SND_PUMP_SG,SND_AUTO_SG,
        SND_GRENADE_LAUNCHER,SND_RPG_LAUNCH,SND_FLINTLOCK,SND_SUPP_RIFLE,SND_SUPP_SMG,SND_SUPP_PISTOL,
        SND_SUPP_SNIPER,SND_SUPP_SHOTGUN,SND_RELOAD_BELT,SND_RELOAD_CYLINDER,SND_RELOAD_CELL,SND_RELOAD_BREECH,
        SND_EXPLOSION,SND_INFECTION_SCREAM,SND_STALKER_SCRATCH,SND_ZOMBIE_GROWL,SND_RACE_ENGINE,SND_RACE_SKID}) {
        auto pcm=synthSound(id,0,sr);if(pcm.empty())return false;
        float beforePeak=0;for(short s:pcm)beforePeak=std::max(beforePeak,std::fabs(s/32768.f));
        polishGunReport(pcm,sr,id);
        float peak=0;double energy=0,dc=0;
        for(short s:pcm){const float v=s/32768.f;if(!std::isfinite(v))return false;peak=std::max(peak,std::fabs(v));energy+=v*v;dc+=v;}
        if(peak>beforePeak+.0001f||peak<.1f||std::sqrt(energy/pcm.size())<.005||std::fabs(dc/pcm.size())>.01)return false;
    }
    std::vector<short> silence(100,0);polishGunReport(silence,44100,SND_RIFLE);
    return std::all_of(silence.begin(),silence.end(),[](short s){return s==0;});
}

bool airAudioRegression() {
    for(int sr:{22050,44100})for(int id=SND_AIR_ENGINE;id<=SND_AIR_DEBRIS;id++) {
        double previousEnergy=-1;
        for(int variation=0;variation<PARAMS[id].vars;variation++) {
            const auto pcm=synthSound(id,variation,sr);
            if(pcm.size()<size_t(sr*.25f)||pcm.size()>size_t(sr*3.5f))return false;
            double energy=0,mean=0;float peak=0;
            for(short sample:pcm) {float value=sample/32768.f;energy+=value*value;mean+=value;peak=std::max(peak,std::fabs(value));}
            if(!std::isfinite(energy)||peak<.1f||peak>.95f||std::sqrt(energy/pcm.size())<.006||std::fabs(mean/pcm.size())>.012||std::abs(int(pcm.back()))>32)return false;
            if(previousEnergy>=0&&std::fabs(previousEnergy-energy)<.001)return false;
            previousEnergy=energy;
        }
    }
    return true;
}

void Audio::generateSounds() {
    bank.clear();
    bank.resize(SND_COUNT);
    lastVar.assign(SND_COUNT, -1);
    GenShared g;
    g.sr = sampleRate;
    int sampled = 0;
    sampledFlag.assign(SND_COUNT, 0);
    for (int id = 0; id < SND_COUNT; id++) {
        if (loadSampledBank(id, sampleRate, bank[id]) > 0) { sampled++; sampledFlag[id] = 1; continue; }   // recorded version found in assets/sfx
        bank[id].resize(PARAMS[id].vars);
        for (int v = 0; v < PARAMS[id].vars; v++) g.jobs.push_back({id, v, &bank[id][v]});
    }
    SYSTEM_INFO si; GetSystemInfo(&si);
    int nt = std::max(1, std::min(4, (int)si.dwNumberOfProcessors));
    HANDLE th[4] = {};
    int started = 0;
    for (int i = 1; i < nt; i++) { th[started] = CreateThread(nullptr, 0, genWorker, &g, 0, nullptr); if (th[started]) started++; }
    genWorker(&g);   // this thread works too
    if (started) WaitForMultipleObjects(started, th, TRUE, INFINITE);
    for (int i = 0; i < started; i++) CloseHandle(th[i]);
    // Sampled gun banks get the pressure/mechanics polish; synth banks already
    // contain those layers (synthGunReport) and must not be double-layered.
    for(int id:{SND_RIFLE,SND_PISTOL,SND_ENEMY_SHOT,SND_SHOTGUN,SND_SMG,SND_LAUNCHER,SND_ENERGY,
                SND_BR_DMR,SND_BOLT_SNIPER,SND_ANTI_MATERIEL,SND_LMG,SND_ROTARY,SND_REVOLVER,
                SND_PUMP_SG,SND_AUTO_SG,SND_GRENADE_LAUNCHER,SND_RPG_LAUNCH,SND_FLINTLOCK,
                SND_SUPP_RIFLE,SND_SUPP_SMG,SND_SUPP_PISTOL,SND_SUPP_SNIPER,SND_SUPP_SHOTGUN})
        if(sampledFlag[id])for(auto& variation:bank[id])polishGunReport(variation,sampleRate,id);
    // Reuse the already licensed concrete/explosion recordings as texture under
    // the new attack thuds. Custom ex_* recordings, if supplied, keep precedence.
    if(!sampledFlag[SND_EX_HEAVY_IMPACT]) {
        layerRecordedAttack(bank,sampledFlag,sampleRate,SND_EX_HEAVY_IMPACT,SND_IMPACT_CONCRETE,.72f,.48f);
        sampledFlag[SND_EX_HEAVY_IMPACT]=sampledFlag[SND_IMPACT_CONCRETE];
    }
    if(!sampledFlag[SND_EX_SLAM]) {
        layerRecordedAttack(bank,sampledFlag,sampleRate,SND_EX_SLAM,SND_IMPACT_CONCRETE,.62f,.42f);
        layerRecordedAttack(bank,sampledFlag,sampleRate,SND_EX_SLAM,SND_EXPLOSION,.78f,.30f);
        sampledFlag[SND_EX_SLAM]=sampledFlag[SND_IMPACT_CONCRETE]||sampledFlag[SND_EXPLOSION];
    }
    Buf a = synthAmbientBuf(sampleRate);
    ambient.resize(a.size());
    for (size_t i = 0; i < a.size(); i++) ambient[i] = (short)(clampf(a[i], -1, 1) * 32700.0f);
}

float Audio::rnd01() {   // call with lock held
    rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5;
    return (rngState & 0xffffff) / 16777216.0f;
}

void Audio::addVoice(const Voice& nv) {   // lock held
    int slot = -1;
    for (int i = 0; i < MAX_VOICES; i++) if (!voices[i].active) { slot = i; break; }
    if (slot < 0) {   // steal the oldest voice
        unsigned long long oldest = ~0ull;
        for (int i = 0; i < MAX_VOICES; i++) if (voices[i].order < oldest) { oldest = voices[i].order; slot = i; }
    }
    voices[slot] = nv;
}

void Audio::trigger(SoundId id, int variation, float volume, float pan, float pitch, float lpCoef) {
    if (!initialized || id < 0 || id >= SND_COUNT || volume <= 0.0f) return;
    const SndParam& P = PARAMS[id];
    EnterCriticalSection(&lock);
    int nv = (int)bank[id].size();
    if (nv == 0) { LeaveCriticalSection(&lock); return; }
    int var = variation;
    if (var < 0 || var >= nv) {
        var = (int)(rnd01() * nv); if (var >= nv) var = nv - 1;
        if (nv > 1 && var == lastVar[id]) var = (var + 1 + (int)(rnd01() * (nv - 1))) % nv;   // no immediate repeat
        lastVar[id] = var;
    }
    float pj = 1.0f + (rnd01() * 2 - 1) * P.pitchJit;
    float vj = 1.0f + (rnd01() * 2 - 1) * P.volJit;

    // enforce per-id voice limit: fade out the oldest ones
    int count = 0;
    for (int i = 0; i < MAX_VOICES; i++) if (voices[i].active && !voices[i].killing && voices[i].id == (int)id) count++;
    while (count >= P.maxVoices) {
        int oldest = -1; unsigned long long o = ~0ull;
        for (int i = 0; i < MAX_VOICES; i++)
            if (voices[i].active && !voices[i].killing && voices[i].id == (int)id && voices[i].order < o) { o = voices[i].order; oldest = i; }
        if (oldest < 0) break;
        voices[oldest].killing = true;
        count--;
    }

    float p = clampf(pan, -1.0f, 1.0f);
    Voice v;
    v.data = &bank[id][var];
    v.pos = 0;
    v.step = clampf(pitch, 0.25f, 4.0f) * pj;
    float g = volume * vj;
    v.volL = g * (p > 0 ? 1.0f - p * 0.7f : 1.0f);
    v.volR = g * (p < 0 ? 1.0f + p * 0.7f : 1.0f);
    v.lpCoef = lpCoef;
    v.id = (int)id;
    v.cat = catOf((int)id);
    v.order = ++voiceOrder;
    v.active = true;
    addVoice(v);
    LeaveCriticalSection(&lock);
}

void Audio::play(SoundId id, float volume, float pan, float pitch) {
    trigger(id, -1, volume, pan, pitch, 1.0f);
}

void Audio::playVariation(SoundId id, int variation, float volume, float pan, float pitch) {
    trigger(id, variation, volume, pan, pitch, 1.0f);
}

void Audio::playAt(SoundId id, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float volume, float pitch, float occlusion) {
    if (!initialized || id < 0 || id >= SND_COUNT) return;
    if(!std::isfinite(pos.x+pos.y+pos.z+listener.x+listener.y+listener.z+volume+pitch+occlusion))return;
    const SndParam& P = PARAMS[id];
    Vec3 d = pos - listener;
    float dist = length(d);
    // inverse-distance attenuation with reference distance and per-sound rolloff
    const float ref = 3.0f;
    float roll = 0.65f * P.carry;
    float att = dist <= ref ? 1.0f : ref / (ref + roll * (dist - ref));
    float vol = volume * att;
    if (vol < 0.004f) return;
    Vec3 dir = dist > 1e-3f ? d / dist : Vec3(0, 0, 0);
    float pan = dot(dir, listenerRight);
    pan *= 0.4f + 0.6f * std::min(1.0f, dist / 3.0f);               // very close sources are less hard-panned
    // horizontal forward from right vector (right = forward x up  =>  forward = (rz, 0, -rx))
    float fx = listenerRight.z, fz = -listenerRight.x, fl = std::sqrt(fx * fx + fz * fz);
    float behind = 0.0f;
    if (fl > 1e-4f && dist > 1e-3f) {
        float front = (dir.x * fx + dir.z * fz) / fl;
        behind = clampf(-front, 0.0f, 1.0f) * std::min(1.0f, dist / 2.0f);
    }
    float fc = 16000.0f / (1.0f + dist * 0.07f / std::max(0.5f, P.carry * 1.2f));   // air absorption
    fc = std::max(fc, 1000.0f) * (1.0f - 0.5f * behind);                            // head shadow when behind
    occlusion=clampf(occlusion,0.f,1.f);
    fc=lerpf(fc,std::min(fc,720.f),occlusion);
    vol*=lerpf(1.f,.30f,occlusion);
    float coef = fc >= 15000.0f ? 1.0f : rcoef(fc, sampleRate);
    vol *= 1.0f - 0.22f * behind;
    trigger(id, -1, vol, clampf(pan, -1.0f, 1.0f), pitch, coef);
}

static const int CLIP_VOICE_ID = -100;

void Audio::loadClips(const std::vector<const char*>& paths) {
    if (!initialized || !clips.empty()) return;
    char exe[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir(exe); const size_t slash = dir.find_last_of("\\/");
    dir = slash == std::string::npos ? "" : dir.substr(0, slash+1);
    std::vector<std::vector<short>> loaded(paths.size());   // a missing file stays empty (silent)
    for (size_t i = 0; i < paths.size(); i++)
        for (const auto& prefix : {dir, dir+"../", std::string(), std::string("../")}) {
            Buf b;
            if (!loadWavFile(prefix + paths[i], b, sampleRate)) continue;
            loaded[i].reserve(b.size());
            for (float sample : b) loaded[i].push_back((short)(clampf(sample, -1.0f, 1.0f) * 32700.0f));
            break;
        }
    EnterCriticalSection(&lock);
    clips.swap(loaded);
    LeaveCriticalSection(&lock);
}

void Audio::stopClip() {
    if (!initialized) return;
    EnterCriticalSection(&lock);
    for (int i = 0; i < MAX_VOICES; i++) if (voices[i].active && voices[i].id == CLIP_VOICE_ID) voices[i].killing = true;
    LeaveCriticalSection(&lock);
}

// Distance shapes both loudness and tone: near is loud and crisp, far is faint and muffled.
static void shapeClip(const Vec3& pos, const Vec3& listener, const Vec3& right, float range, float volume,
                      float occlusion, int sampleRate, float& volL, float& volR, float& lpCoef) {
    const Vec3 d = pos - listener;
    const float dist = length(d);
    const float nearness = clampf(1.0f - dist / range, 0.f, 1.f);
    const float blocked = clampf(occlusion, 0.f, 1.f);
    const float vol = volume * std::pow(nearness, 1.4f) * lerpf(1.0f, .45f, blocked);
    const float pan = dist > 1e-3f ? clampf(dot(d / dist, right), -1.f, 1.f) * std::min(1.f, dist / 3.f) : 0.f;
    const float open = 600.0f * std::pow(16000.0f / 600.0f, nearness);
    volL = vol * (pan > 0 ? 1.0f - pan * 0.7f : 1.0f);
    volR = vol * (pan < 0 ? 1.0f + pan * 0.7f : 1.0f);
    lpCoef = rcoef(lerpf(open, std::min(open, 700.f), blocked), sampleRate);
}

float Audio::playClip(int clip, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float range,
                      float volume, float pitch, float occlusion) {
    if (!initialized || clip < 0 || clip >= (int)clips.size() || clips[clip].empty() || range <= 0) return 0;
    if (!(length(pos - listener) < range)) return 0;
    stopClip();
    Voice v;
    v.data = &clips[clip];
    v.step = clampf(pitch, 0.5f, 2.0f);
    shapeClip(pos, listener, listenerRight, range, volume, occlusion, sampleRate, v.volL, v.volR, v.lpCoef);
    v.id = CLIP_VOICE_ID;
    v.cat = 1;                                // follows the voice volume
    v.active = true;
    EnterCriticalSection(&lock);
    clipRange = range;
    clipVolume = volume;
    v.order = ++voiceOrder;
    addVoice(v);
    LeaveCriticalSection(&lock);
    return clips[clip].size() / (float)sampleRate / v.step;
}

void Audio::moveClip(const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float occlusion) {
    if (!initialized) return;
    EnterCriticalSection(&lock);
    for (int i = 0; i < MAX_VOICES; i++) {
        Voice& v = voices[i];
        if (!v.active || v.killing || v.id != CLIP_VOICE_ID) continue;
        float volL, volR, lpCoef;
        shapeClip(pos, listener, listenerRight, clipRange, clipVolume, occlusion, sampleRate, volL, volR, lpCoef);
        // ease toward the target so a door or a network position step never clicks
        v.volL += (volL - v.volL) * .2f;
        v.volR += (volR - v.volR) * .2f;
        v.lpCoef += (lpCoef - v.lpCoef) * .2f;
    }
    LeaveCriticalSection(&lock);
}

void Audio::setAmbientVolume(float v) {
    if (!lockInit) return;
    EnterCriticalSection(&lock);
    ambientTarget = std::max(0.0f, v);
    LeaveCriticalSection(&lock);
}

void Audio::setMasterVolume(float v) { if (!lockInit) return; EnterCriticalSection(&lock); vMaster = clampf(v, 0.0f, 1.0f); LeaveCriticalSection(&lock); }
void Audio::setSfxVolume(float v)    { if (!lockInit) return; EnterCriticalSection(&lock); vSfx = clampf(v, 0.0f, 1.0f); LeaveCriticalSection(&lock); }
void Audio::setMusicVolume(float v)  { if (!lockInit) return; EnterCriticalSection(&lock); vMusic = clampf(v, 0.0f, 1.0f); LeaveCriticalSection(&lock); }
void Audio::setVoiceVolume(float v)  { if (!lockInit) return; EnterCriticalSection(&lock); vVoice = clampf(v, 0.0f, 1.0f); LeaveCriticalSection(&lock); }

void Audio::setMusicMode(int mode) {
    if (!lockInit || !mus) return;
    EnterCriticalSection(&lock);
    mode = std::max((int)MUSIC_OFF, std::min(mode, (int)MUSIC_INFECTION));
    bool scoreOn = recorded && recorded->setMode(mode);
    int fallback = mode >= MUSIC_CONTAINMENT ? MUSIC_BOSS : mode >= MUSIC_EXPLORATION ? MUSIC_COMBAT : mode;
    mus->mode = scoreOn ? MUSIC_OFF : fallback;
    LeaveCriticalSection(&lock);
}
void Audio::setMusicIntensity(float v) {  // 0..1, smoothed in the generator
    if (!lockInit || !mus) return;
    EnterCriticalSection(&lock);
    mus->intensity = clampf(v, 0.0f, 1.0f);
    if (recorded) recorded->intensity = mus->intensity;
    LeaveCriticalSection(&lock);
}

bool Audio::isSampled(SoundId id) const { return id >= 0 && id < (int)sampledFlag.size() && sampledFlag[id]; }

int Audio::blackwaterTrackCount() const {
    int n=0; if(recorded) for(int i=0; i<RecordedScore::BLACKWATER_TRACKS; ++i) if(!recorded->tracks[i].pcm.empty())++n; return n;
}
size_t Audio::blackwaterMemoryBytes() const {
    size_t n=0; if(recorded)for(int i=0; i<RecordedScore::BLACKWATER_TRACKS; ++i)n+=recorded->tracks[i].pcm.size()*sizeof(short);return n;
}
double Audio::blackwaterPlayheadSeconds(int track) const {
    return recorded && track>=0 && track<RecordedScore::TRACKS ? recorded->tracks[track].pos/RecordedScore::RATE : -1;
}

void Audio::setReverbAmount(float v) {    // 0..1 wet mix of the room reverb on effects (smoothed); 0.15 outdoor, 0.6 indoor
    if (!lockInit || !rev) return;
    EnterCriticalSection(&lock);
    rev->amtTarget = clampf(v, 0.0f, 1.0f);
    LeaveCriticalSection(&lock);
}
void Audio::playTinnitus(float seconds) { // short ear ringing after a close explosion
    if (!lockInit || !initialized) return;
    EnterCriticalSection(&lock);
    seconds = clampf(seconds, 0.2f, 6.0f);
    if (tinT <= 0.0f || seconds > tinT) { tinDur = seconds; tinT = seconds; }
    LeaveCriticalSection(&lock);
}

const char* Audio::soundName(SoundId id) { return (id >= 0 && id < SND_COUNT) ? PARAMS[id].name : "?"; }

int Audio::variationCount(SoundId id) const { return (id >= 0 && id < (int)bank.size()) ? (int)bank[id].size() : 0; }
const std::vector<short>& Audio::variationData(SoundId id, int variation) const { return bank[id][variation]; }

int Audio::activeVoiceCount() {
    EnterCriticalSection(&lock);
    int n = 0;
    for (int i = 0; i < MAX_VOICES; i++) if (voices[i].active) n++;
    LeaveCriticalSection(&lock);
    return n;
}

void Audio::resetVoices() {
    EnterCriticalSection(&lock);
    for (int i = 0; i < MAX_VOICES; i++) voices[i] = Voice();
    duckEnv = 0; limGain = 1.0f; ambientPos = 0; ambientVol = ambientTarget;
    if (mus) mus->reset();
    if (recorded) recorded->reset();
    if (rev) rev->reset();
    tinT = 0; tinLp[0] = tinLp[1] = 0;
    gCur[0] = vMaster * vSfx; gCur[1] = vMaster * vVoice; gCur[2] = vMaster * vMusic;
    for (int i = 0; i < LOOK; i++) { dlyL[i] = dlyR[i] = 0; tgtRing[i] = 1.0f; }
    dlyPos = 0;
    LeaveCriticalSection(&lock);
}

void Audio::renderOffline(short* out, int frames) {
    EnterCriticalSection(&lock);
    mix(out, frames);
    LeaveCriticalSection(&lock);
}

void Audio::pushVoiceChat(const short* pcm, int n) {
    if (!lockInit || !initialized || n <= 0) return;
    EnterCriticalSection(&lock);
    if (vcW - vcR > 6000) vcR = vcW - 2000;          // listener fell behind: drop the oldest
    for (int i = 0; i < n; i++) vcRing[vcW++ & 8191] = pcm[i];
    LeaveCriticalSection(&lock);
}

void Audio::mix(short* out, int frames) {
    const float sr = (float)sampleRate;
    const float duckAtk = 1.0f - std::exp(-1.0f / (0.004f * sr)), duckRel = 1.0f - std::exp(-1.0f / (0.45f * sr));
    const float limAtk = 1.0f - std::exp(-8.0f / LOOK), limRel = 1.0f - std::exp(-1.0f / (0.18f * sr));
    const float ambSmooth = 1.0f - std::exp(-1.0f / (0.1f * sr));
    const float thr = 0.85f, knee = 0.9f;
    const float inv = 1.0f / 32768.0f;
    const size_t ambN = ambient.size();

    const float gTgt[3] = {vMaster * vSfx, vMaster * vVoice, vMaster * vMusic};
    const float gSmooth = 1.0f - std::exp(-1.0f / (0.02f * sr));
    const float revSmooth = 1.0f - std::exp(-1.0f / (0.35f * sr));
    const float invSr = 1.0f / sr;   // 20 ms: no zipper noise on slider moves

    for (int f = 0; f < frames; f++) {
        float l = 0, r = 0;
        for (int c = 0; c < 3; c++) gCur[c] += (gTgt[c] - gCur[c]) * gSmooth;
        for (int v = 0; v < MAX_VOICES; v++) {
            Voice& vo = voices[v];
            if (!vo.active || !vo.data) continue;
            const std::vector<short>& d = *vo.data;
            size_t i0 = (size_t)vo.pos;
            if (i0 >= d.size()) { vo.active = false; continue; }
            float fr = (float)(vo.pos - (double)i0);
            float s0 = d[i0], s1 = (i0 + 1 < d.size()) ? d[i0 + 1] : 0.0f;
            float s = (s0 + (s1 - s0) * fr) * inv;
            if (vo.lpCoef < 0.999f) {
                vo.lp1 += (s - vo.lp1) * vo.lpCoef;
                vo.lp2 += (vo.lp1 - vo.lp2) * vo.lpCoef;
                s = vo.lp2;
            }
            if (vo.killing) {
                vo.fade -= 1.0f / 300.0f;
                if (vo.fade <= 0.0f) { vo.active = false; continue; }
                s *= vo.fade;
            }
            s *= gCur[vo.cat];
            l += s * vo.volL;
            r += s * vo.volR;
            vo.pos += vo.step;
        }

        if (vcW - vcR > 1) {   // voice chat (8 kHz) resampled to the output rate on the voice bus
            float s0 = vcRing[vcR & 8191], s1 = vcRing[(vcR + 1) & 8191];
            float vs = (s0 + (s1 - s0) * (float)vcFrac) * inv * gCur[1];
            l += vs; r += vs;
            vcFrac += 8000.0 / sr;
            while (vcFrac >= 1.0 && vcW - vcR > 1) { vcFrac -= 1.0; vcR++; }
        } else vcFrac = 0;

        if (rev) {     // room reverb on the effects bus (voices only: ambient / music have their own space)
            float wl, wr;
            rev->process((l + r) * 0.5f, revSmooth, wl, wr);
            l += wl; r += wr;
        }

        // ambient bed ducks while loud sounds play
        float pk = std::max(std::fabs(l), std::fabs(r));
        duckEnv += (pk - duckEnv) * (pk > duckEnv ? duckAtk : duckRel);
        float duck = 1.0f - 0.65f * clampf(duckEnv * 2.2f, 0.0f, 1.0f);
        if (ambientOn && ambN) {
            ambientVol += (ambientTarget - ambientVol) * ambSmooth;
            float scoreBed = recorded ? 1.0f-.85f*recorded->presence : 1.0f;
            float a = ambient[ambientPos] * inv * ambientVol * duck * gCur[2] * scoreBed;
            if (++ambientPos >= ambN) ambientPos = 0;
            l += a; r += a;
        }
        if (mus && gCur[2] > 0.0005f && !mus->silent()) {     // procedural music, ducked a little under loud effects
            float ml, mr;
            mus->render(ml, mr);
            float mg = gCur[2] * 0.5f * (1.0f - 0.45f * clampf(duckEnv * 2.2f, 0.0f, 1.0f));
            l += ml * mg; r += mr * mg;
        }
        if (recorded) {
            float ml,mr; recorded->render(ml,mr);
            float mg=gCur[2]*(1.0f-.55f*clampf(duckEnv*2.2f,0.0f,1.0f));
            l+=ml*mg; r+=mr*mg;
        }
        if (tinT > 0.0f) {     // ear ringing: everything else is muffled by a lowpass, a quiet high tone fades out
            float a = clampf(tinT / tinDur, 0.0f, 1.0f);
            float env = a * a * std::min(1.0f, (tinDur - tinT) / 0.04f + 0.3f);
            float fc = 18000.0f - (18000.0f - 1100.0f) * std::min(1.0f, env * 1.6f);
            float c = std::min(1.0f, TAU * fc * invSr);
            tinLp[0] += (l - tinLp[0]) * c; tinLp[1] += (r - tinLp[1]) * c;
            float mixv = std::min(1.0f, env * 1.4f);
            l += (tinLp[0] - l) * mixv; r += (tinLp[1] - r) * mixv;
            tinPh[0] += 4300.0f * invSr; tinPh[0] -= (float)(int)tinPh[0];
            tinPh[1] += 6800.0f * invSr; tinPh[1] -= (float)(int)tinPh[1];
            float tone = (fsin(tinPh[0]) + 0.5f * fsin(tinPh[1])) * 0.028f * env * gTgt[0];
            l += tone; r += tone;
            tinT -= invSr;
        }

        // master: feed-forward limiter with smooth release, then soft knee clip
        // (lookahead: gain is computed on the incoming signal and applied LOOK samples later)
        float peak = std::max(std::fabs(l), std::fabs(r));
        float target = peak > thr ? thr / peak : 1.0f;
        tgtRing[dlyPos] = target;
        float wmin = 1.0f;                                   // gain must satisfy every sample still in the delay line
        for (int k = 0; k < LOOK; k++) wmin = std::min(wmin, tgtRing[k]);
        limGain += (wmin - limGain) * (wmin < limGain ? limAtk : limRel);
        float dl = dlyL[dlyPos], dr = dlyR[dlyPos];
        dlyL[dlyPos] = l; dlyR[dlyPos] = r;
        dlyPos = (dlyPos + 1) % LOOK;
        l = dl * limGain; r = dr * limGain;
        for (int c = 0; c < 2; c++) {
            float x = c ? r : l, ax = std::fabs(x);
            if (ax > knee) x = (x < 0 ? -1.0f : 1.0f) * (knee + (1.0f - knee) * std::tanh((ax - knee) / (1.0f - knee)));
            out[f * 2 + c] = (short)(clampf(x, -1.0f, 1.0f) * 32700.0f);
        }
    }
}

DWORD WINAPI Audio::threadProc(LPVOID param) {
    Audio* a = (Audio*)param;
    while (a->running) {
        bool any = false;
        for (int i = 0; i < 4; i++) {
            if (a->headers[i].dwFlags & WHDR_DONE) {
                EnterCriticalSection(&a->lock);
                a->mix(a->buffers[i].data(), 512);
                LeaveCriticalSection(&a->lock);
                a->headers[i].dwFlags &= ~WHDR_DONE;
                waveOutWrite(a->waveOut, &a->headers[i], sizeof(WAVEHDR));
                any = true;
            }
        }
        Sleep(any ? 1 : 3);
    }
    return 0;
}

void Audio::setupCommon(bool withRecordedMusic) {
    InitializeCriticalSection(&lock);
    lockInit = true;
    for (int i = 0; i < MAX_VOICES; i++) voices[i] = Voice();
    generateSounds();
    mus = new MusicGen();
    mus->init(sampleRate);
    recorded = new RecordedScore();
    recorded->init(sampleRate, withRecordedMusic);
    rev = new Reverb();
    rev->init(sampleRate);
    duckEnv = 0; limGain = 1.0f; ambientPos = 0;
    for (int i = 0; i < LOOK; i++) { dlyL[i] = dlyR[i] = 0; tgtRing[i] = 1.0f; }
    dlyPos = 0;
    ambientTarget = ambientVol = 0.10f;
}

bool Audio::initOffline(bool withAmbient, bool withRecordedMusic) {
    setupCommon(withRecordedMusic);
    ambientOn = withAmbient;
    offline = true;
    initialized = true;
    return true;
}

bool Audio::init() {
    setupCommon();
    WAVEFORMATEX fmt = {};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = sampleRate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = fmt.nChannels * fmt.wBitsPerSample / 8;
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
    MMRESULT res = waveOutOpen(&waveOut, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL);
    if (res != MMSYSERR_NOERROR) {
        delete mus; mus = nullptr;
        delete recorded; recorded = nullptr;
        delete rev; rev = nullptr;
        DeleteCriticalSection(&lock);
        lockInit = false;
        return false;
    }
    ambientOn = true;
    for (int i = 0; i < 4; i++) {
        buffers[i].assign(512 * 2, 0);
        headers[i] = {};
        headers[i].lpData = (LPSTR)buffers[i].data();
        headers[i].dwBufferLength = (DWORD)(buffers[i].size() * sizeof(short));
        waveOutPrepareHeader(waveOut, &headers[i], sizeof(WAVEHDR));
        mix(buffers[i].data(), 512);
        waveOutWrite(waveOut, &headers[i], sizeof(WAVEHDR));
    }
    initialized = true;
    running = true;
    thread = CreateThread(nullptr, 0, threadProc, this, 0, nullptr);
    return true;
}

void Audio::shutdown() {
    if (!initialized) return;
    running = false;
    if (thread) { WaitForSingleObject(thread, 2000); CloseHandle(thread); thread = nullptr; }
    if (waveOut) {
        waveOutReset(waveOut);
        for (int i = 0; i < 4; i++) waveOutUnprepareHeader(waveOut, &headers[i], sizeof(WAVEHDR));
        waveOutClose(waveOut);
        waveOut = nullptr;
    }
    initialized = false;
    if (lockInit) { DeleteCriticalSection(&lock); lockInit = false; }
    delete mus; mus = nullptr;
    delete recorded; recorded = nullptr;
    delete rev; rev = nullptr;
}
