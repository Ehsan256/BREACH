// Audio system: layered offline synthesis (several variations per SoundId), a resampling
// mixer with per-voice lowpass, 3D positioning, voice limiting, ambient ducking and a master
// soft limiter. Everything is synthesized at startup; no sample files are required.
#include "audio.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdint>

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
    {"step_concrete",  6, 3, 0.070f, 0.08f, 1.60f},
    {"step_metal",     6, 3, 0.060f, 0.08f, 1.40f},
    {"step_sand",      6, 3, 0.070f, 0.08f, 1.80f},
    {"step_wood",      6, 3, 0.060f, 0.08f, 1.50f},
    {"step_ground",    6, 3, 0.070f, 0.08f, 1.70f},
    {"step_asphalt",   6, 3, 0.070f, 0.08f, 1.60f},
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
};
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
// weapons
// ---------------------------------------------------------------------------------------
static Buf synthRifle(int sr, int var) {
    Rng R(1000 + var * 37);
    Buf b = mk(sr, 1.1f);
    float body = R.r(58, 84), bright = R.r(0.85f, 1.2f), tailLP = R.r(0.8f, 1.25f);
    noiseHP(b, sr, R, 0, 0.03f, 1.15f * bright, R.r(1600, 2300), 330);                  // sharp crack transient
    noiseBand(b, sr, R, 0, 0.08f, 0.95f, R.r(2500, 3400), 0.9f, 105);                     // mid "bang"
    noiseLP(b, sr, R, 0, 0.75f, 0.95f, 5500 * bright, 450, 32, 12.5f);                    // body noise, lowpass closing
    tone(b, sr, 0, 0.36f, 1.0f, body * 2.3f, body * 0.8f, 26, 16);                        // thump
    tone(b, sr, 0, 0.18f, 0.35f, body * 4.6f, body * 1.9f, 26, 32);
    noiseLP(b, sr, R, 0.012f, 1.05f, 0.22f, 1200 * tailLP, 260, 5, 5.0f, 0.012f);         // decaying tail
    Buf slap = b; lpFilter(slap, sr, 1400, 2);
    addDelayed(b, slap, (int)(R.r(0.055f, 0.095f) * sr), 0.15f);
    saturate(b, 1.4f);
    return b;
}
static Buf synthPistol(int sr, int var) {
    Rng R(2000 + var * 41);
    Buf b = mk(sr, 0.65f);
    float body = R.r(80, 105), bright = R.r(0.9f, 1.2f);
    noiseHP(b, sr, R, 0, 0.025f, 1.1f * bright, R.r(2200, 3000), 460);
    noiseBand(b, sr, R, 0, 0.06f, 0.85f, R.r(3200, 4200), 0.9f, 170);
    noiseLP(b, sr, R, 0, 0.4f, 0.8f, 6500 * bright, 380, 50, 22);
    tone(b, sr, 0, 0.22f, 0.7f, body * 2.2f, body * 0.85f, 35, 28);
    noiseLP(b, sr, R, 0.008f, 0.6f, 0.14f, 1800, 400, 6, 8.0f, 0.01f);
    Buf slap = b; lpFilter(slap, sr, 2200, 2);
    addDelayed(b, slap, (int)(R.r(0.04f, 0.065f) * sr), 0.1f);
    saturate(b, 1.3f);
    return b;
}
static Buf synthEnemyShot(int sr, int var) {
    Rng R(3000 + var * 43);
    Buf b = mk(sr, 0.95f);
    float body = R.r(48, 66);
    noiseHP(b, sr, R, 0, 0.03f, 0.35f, R.r(1000, 1400), 180);
    noiseBand(b, sr, R, 0, 0.09f, 0.6f, R.r(1300, 1800), 0.8f, 70);
    noiseLP(b, sr, R, 0, 0.7f, 0.9f, 2400, 300, 28, 10.0f);
    tone(b, sr, 0, 0.4f, 0.95f, body * 2.2f, body * 0.8f, 20, 12);
    noiseLP(b, sr, R, 0.02f, 0.9f, 0.3f, 900, 220, 4, 4.5f, 0.015f);
    Buf echo = b;
    lpFilter(echo, sr, 1100, 2);
    addDelayed(b, echo, (int)(R.r(0.075f, 0.1f) * sr), 0.3f);
    addDelayed(b, echo, (int)(R.r(0.17f, 0.23f) * sr), 0.17f);
    lpFilter(b, sr, 2600, 2);   // darker, "distant"
    saturate(b, 1.2f);
    return b;
}
static Buf synthRifleTail(int sr, int var) {
    Rng R(4000 + var * 53);
    Buf b = mk(sr, 2.0f);
    float rt = R.r(2.2f, 2.9f);
    noiseLP(b, sr, R, 0.03f, 1.9f, 0.55f, 3500, 600, 2.2f, rt, 0.03f);              // diffuse wash
    int taps = 7;
    float tt = 0.04f;
    for (int k = 0; k < taps; k++) {                                                 // discrete reflections
        tt += R.r(0.035f, 0.11f);
        float g = std::exp(-tt * 1.8f) * R.r(0.5f, 1.0f);
        noiseLP(b, sr, R, tt, 0.14f, 0.9f * g, 2600, 500, 14, 18.0f, 0.004f);
    }
    return b;
}
static Buf synthExplosion(int sr, int var) {
    Rng R(5000 + var * 61);
    Buf b = mk(sr, 2.4f);
    noiseHP(b, sr, R, 0, 0.05f, 1.0f, 700, 90);
    noiseLP(b, sr, R, 0, 1.6f, 1.2f, 3200, 180, 2.5f, 2.9f);
    tone(b, sr, 0, 1.8f, 1.1f, R.r(78, 95), R.r(24, 30), 3.0f, 1.6f);
    tone(b, sr, 0, 0.5f, 0.5f, 180, 60, 14, 8);
    for (int k = 0; k < 18; k++) {                                                   // debris
        float t = 0.1f + 1.4f * std::pow(R.u(), 1.4f);
        noiseBand(b, sr, R, t, 0.05f, 0.18f * std::exp(-t * 1.4f), R.r(700, 3200), 1.0f, 70);
    }
    Buf echo = b; lpFilter(echo, sr, 900, 2);
    addDelayed(b, echo, (int)(R.r(0.18f, 0.26f) * sr), 0.25f);
    addDelayed(b, echo, (int)(R.r(0.4f, 0.5f) * sr), 0.12f);
    saturate(b, 1.2f);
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
}
static void layerMagIn(Buf& b, int sr, Rng& R, float at) {
    noiseSweep(b, sr, R, at, R.r(0.07f, 0.1f), 0.25f, 800, 1800, 1.2f);     // sliding in
    float s = at + 0.085f;
    tone(b, sr, s, 0.12f, 0.8f, 150, 85, 40, 38);                            // thunk
    noiseLP(b, sr, R, s, 0.08f, 0.5f, 1800, 350, 60, 40);
    clack(b, sr, R, s, 0.5f, R.r(1800, 2400), 1.3f);                         // seat
    clack(b, sr, R, s + R.r(0.09f, 0.13f), 0.4f, R.r(3000, 3800), 0.9f);    // latch click
}
static void layerBolt(Buf& b, int sr, Rng& R, float at, bool big) {
    float f = R.r(1500, 2100);
    noiseSweep(b, sr, R, at, 0.05f, 0.22f, 900, 2600, 1.2f);                 // rasp as it is pulled
    clack(b, sr, R, at + 0.045f, 0.65f, f, 1.6f);                            // clack 1: back
    float g = at + R.r(0.15f, 0.2f);
    tone(b, sr, g, 0.1f, 0.4f, 220, 120, 45, 40);
    clack(b, sr, R, g, 0.95f, f * R.r(0.85f, 1.05f), 2.0f);                  // clack 2: forward
    if (big) clack(b, sr, R, g + 0.02f, 0.4f, f * 1.7f, 2.5f);
}
static void layerSlide(Buf& b, int sr, Rng& R, float at) {
    noiseSweep(b, sr, R, at, 0.06f, 0.35f, 1400, 3200, 1.0f);
    clack(b, sr, R, at + 0.055f, 0.55f, R.r(2500, 3200), 1.2f);
    float g = at + R.r(0.11f, 0.14f);
    tone(b, sr, g, 0.08f, 0.3f, 260, 140, 50, 50);
    clack(b, sr, R, g, 0.8f, R.r(2000, 2600), 1.3f);
}
static Buf synthMagOut(int sr, int var) { Rng R(6000 + var * 17); Buf b = mk(sr, 0.5f); layerMagOut(b, sr, R, 0.0f); return b; }
static Buf synthMagIn(int sr, int var)  { Rng R(6100 + var * 17); Buf b = mk(sr, 0.45f); layerMagIn(b, sr, R, 0.0f); return b; }
static Buf synthBolt(int sr, int var)   { Rng R(6200 + var * 17); Buf b = mk(sr, 0.5f); layerBolt(b, sr, R, 0.0f, true); return b; }
static Buf synthSlide(int sr, int var)  { Rng R(6300 + var * 17); Buf b = mk(sr, 0.33f); layerSlide(b, sr, R, 0.0f); return b; }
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
    stepHit(b, sr, R, surf, 0.0f, R.r(0.85f, 1.0f), true);
    stepHit(b, sr, R, surf, toeAt, R.r(0.45f, 0.6f), false);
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

// returns sample data (mono s16) for one variation of one sound
static std::vector<short> synthSound(int id, int var, int sr) {
    Buf b;
    float peak = 0.6f;
    float fade = 12.0f;
    switch (id) {
    case SND_RIFLE:      b = synthRifle(sr, var); peak = 0.92f; fade = 40; break;
    case SND_PISTOL:     b = synthPistol(sr, var); peak = 0.82f; fade = 30; break;
    case SND_ENEMY_SHOT: b = synthEnemyShot(sr, var); peak = 0.80f; fade = 40; break;
    case SND_EXPLOSION:  b = synthExplosion(sr, var); peak = 0.98f; fade = 80; break;
    case SND_HIT:        b = synthHit(sr, var); peak = 0.55f; break;
    case SND_HEADSHOT:   b = synthHeadshot(sr, var); peak = 0.6f; break;
    case SND_RELOAD:     b = synthReload(sr, var); peak = 0.65f; break;
    case SND_FOOTSTEP:   b = synthStep(sr, S_CONCRETE, var + 20); peak = 0.5f; break;
    case SND_EMPTY:      b = synthEmpty(sr, var); peak = 0.5f; break;
    case SND_HURT:       b = synthHurt(sr, var); peak = 0.65f; break;
    case SND_UI:         b = synthUI(sr, var); peak = 0.4f; break;
    case SND_BOUNCE:     b = synthBounce(sr, var); peak = 0.5f; break;
    case SND_PICKUP:     b = synthPickup(sr, var); peak = 0.4f; break;
    case SND_KNIFE:      b = synthKnife(sr, var); peak = 0.5f; break;
    case SND_MAG_OUT:    b = synthMagOut(sr, var); peak = 0.5f; break;
    case SND_MAG_IN:     b = synthMagIn(sr, var); peak = 0.55f; break;
    case SND_BOLT:       b = synthBolt(sr, var); peak = 0.6f; break;
    case SND_SLIDE:      b = synthSlide(sr, var); peak = 0.5f; break;
    case SND_EQUIP:      b = synthEquip(sr, var); peak = 0.4f; break;
    case SND_RIFLE_TAIL: b = synthRifleTail(sr, var); peak = 0.5f; fade = 150; break;
    case SND_STEP_CONCRETE: b = synthStep(sr, S_CONCRETE, var); peak = 0.5f; break;
    case SND_STEP_METAL:    b = synthStep(sr, S_METAL, var); peak = 0.55f; fade = 60; break;
    case SND_STEP_SAND:     b = synthStep(sr, S_SAND, var); peak = 0.42f; break;
    case SND_STEP_WOOD:     b = synthStep(sr, S_WOOD, var); peak = 0.5f; break;
    case SND_STEP_GROUND:   b = synthStep(sr, S_GROUND, var); peak = 0.46f; break;
    case SND_STEP_ASPHALT:  b = synthStep(sr, S_ASPHALT, var); peak = 0.48f; break;
    case SND_ENEMY_STEP:    b = synthEnemyStep(sr, var); peak = 0.52f; break;
    case SND_IMPACT_CONCRETE: b = synthImpact(sr, S_CONCRETE, var); peak = 0.62f; break;
    case SND_IMPACT_METAL:    b = synthImpact(sr, S_METAL, var); peak = 0.62f; fade = 60; break;
    case SND_IMPACT_SAND:     b = synthImpact(sr, S_SAND, var); peak = 0.5f; break;
    case SND_IMPACT_WOOD:     b = synthImpact(sr, S_WOOD, var); peak = 0.6f; break;
    case SND_IMPACT_GROUND:   b = synthImpact(sr, S_GROUND, var); peak = 0.55f; break;
    case SND_JUMP:       b = synthJump(sr, var); peak = 0.36f; break;
    case SND_LAND:       b = synthLand(sr, var); peak = 0.6f; break;
    case SND_ENEMY_PAIN: b = synthPain(sr, var); peak = 0.6f; break;
    case SND_ENEMY_DEATH:b = synthDeath(sr, var); peak = 0.68f; fade = 60; break;
    case SND_ENEMY_ALERT:b = synthAlert(sr, var); peak = 0.66f; break;
    default: b = mk(sr, 0.01f); break;
    }
    return finish(b, sr, peak, fade);
}

// ---------------------------------------------------------------------------------------
// Audio class
// ---------------------------------------------------------------------------------------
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

void Audio::generateSounds() {
    bank.clear();
    bank.resize(SND_COUNT);
    lastVar.assign(SND_COUNT, -1);
    GenShared g;
    g.sr = sampleRate;
    for (int id = 0; id < SND_COUNT; id++) {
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

void Audio::playAt(SoundId id, const Vec3& pos, const Vec3& listener, const Vec3& listenerRight, float volume, float pitch) {
    if (!initialized || id < 0 || id >= SND_COUNT) return;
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
    float coef = fc >= 15000.0f ? 1.0f : rcoef(fc, sampleRate);
    vol *= 1.0f - 0.22f * behind;
    trigger(id, -1, vol, clampf(pan, -1.0f, 1.0f), pitch, coef);
}

void Audio::setAmbientVolume(float v) {
    if (!lockInit) return;
    EnterCriticalSection(&lock);
    ambientTarget = std::max(0.0f, v);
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
    for (int i = 0; i < LOOK; i++) { dlyL[i] = dlyR[i] = 0; tgtRing[i] = 1.0f; }
    dlyPos = 0;
    LeaveCriticalSection(&lock);
}

void Audio::renderOffline(short* out, int frames) {
    EnterCriticalSection(&lock);
    mix(out, frames);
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

    for (int f = 0; f < frames; f++) {
        float l = 0, r = 0;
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
            l += s * vo.volL;
            r += s * vo.volR;
            vo.pos += vo.step;
        }

        // ambient bed ducks while loud sounds play
        float pk = std::max(std::fabs(l), std::fabs(r));
        duckEnv += (pk - duckEnv) * (pk > duckEnv ? duckAtk : duckRel);
        float duck = 1.0f - 0.65f * clampf(duckEnv * 2.2f, 0.0f, 1.0f);
        if (ambientOn && ambN) {
            ambientVol += (ambientTarget - ambientVol) * ambSmooth;
            float a = ambient[ambientPos] * inv * ambientVol * duck;
            if (++ambientPos >= ambN) ambientPos = 0;
            l += a; r += a;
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

void Audio::setupCommon() {
    InitializeCriticalSection(&lock);
    lockInit = true;
    for (int i = 0; i < MAX_VOICES; i++) voices[i] = Voice();
    generateSounds();
    duckEnv = 0; limGain = 1.0f; ambientPos = 0;
    for (int i = 0; i < LOOK; i++) { dlyL[i] = dlyR[i] = 0; tgtRing[i] = 1.0f; }
    dlyPos = 0;
    ambientTarget = ambientVol = 0.10f;
}

bool Audio::initOffline(bool withAmbient) {
    setupCommon();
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
}
