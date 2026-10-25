// Offline audio self-test. Not part of the game: compile with -DAUDIO_TEST_MAIN, e.g.
//   g++ -std=c++17 -O2 -w -static -DAUDIO_TEST_MAIN src/audio_test.cpp src/audio.cpp -lwinmm -o build_audio/audio_test.exe
//   build_audio/audio_test.exe [out_dir]
// Renders every variation of every sound through the real mixer to WAV files and prints
// peak / RMS / duration, flagging clipping and silence. Also checks 3D, voice limiting,
// variation repeat avoidance, pitch and a combat stress mix.
#ifdef AUDIO_TEST_MAIN
#include "audio.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int g_sr = 44100;
static int g_flags = 0;

static void writeWav(const std::string& path, const std::vector<short>& st) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    unsigned dataBytes = (unsigned)(st.size() * 2), sr = g_sr, br = sr * 4, riff = 36 + dataBytes;
    unsigned short fmt = 1, ch = 2, ba = 4, bits = 16;
    unsigned fmtLen = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtLen, 4, 1, f);
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
    fwrite(st.data(), 2, st.size(), f);
    fclose(f);
}

struct Stats { float peak = 0, rms = 0, dur = 0, dc = 0, hf = 0, pl = 0, pr = 0; };

// stats over interleaved stereo buffer
static Stats analyze(const std::vector<short>& st) {
    Stats s;
    size_t n = st.size() / 2, last = 0;
    double e = 0, dsum = 0, ediff = 0, mean = 0;
    float prev = 0;
    for (size_t i = 0; i < n; i++) {
        float l = st[i * 2] / 32768.0f, r = st[i * 2 + 1] / 32768.0f;
        float m = 0.5f * (l + r);
        s.pl = std::max(s.pl, std::fabs(l)); s.pr = std::max(s.pr, std::fabs(r));
        s.peak = std::max(s.peak, std::max(std::fabs(l), std::fabs(r)));
        if (std::fabs(l) > 0.001f || std::fabs(r) > 0.001f) last = i;
        e += m * m; mean += m; dsum += m; ediff += (m - prev) * (m - prev); prev = m;
    }
    size_t act = last + 1;
    // rms over the audible span only
    double e2 = 0;
    for (size_t i = 0; i < act && i < n; i++) { float m = 0.5f * (st[i * 2] + st[i * 2 + 1]) / 32768.0f; e2 += m * m; }
    s.rms = act ? (float)std::sqrt(e2 / act) : 0;
    s.dur = (float)act / g_sr;
    s.dc = n ? (float)(mean / n) : 0;
    s.hf = e > 1e-12 ? (float)(ediff / e) : 0;   // 0 = pure low freq ... 4 = nyquist-ish; ~brightness
    return s;
}

static std::vector<short> renderOne(Audio& a, SoundId id, int var, float vol, float pan, float pitch, float secs) {
    a.resetVoices();
    a.playVariation(id, var, vol, pan, pitch);
    int frames = (int)(secs * g_sr);
    std::vector<short> out(frames * 2);
    for (int pos = 0; pos < frames; pos += 512) a.renderOffline(&out[pos * 2], std::min(512, frames - pos));
    return out;
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : "audio_out";
    CreateDirectoryA(dir.c_str(), nullptr);
    Audio a;
    DWORD t0 = GetTickCount();
    a.initOffline(false);
    printf("synth bank built in %lu ms, sampleRate %d\n", (unsigned long)(GetTickCount() - t0), a.sampleRateHz());
    size_t totalSamples = 0;

    printf("\n== per-variation render (vol 1.0, centered) ==\n");
    printf("%-18s %3s %7s %7s %7s %6s  %s\n", "sound", "var", "peak", "rms", "dur(s)", "dc", "flags");
    for (int id = 0; id < SND_COUNT; id++) {
        int nv = a.variationCount((SoundId)id);
        std::vector<std::vector<short>> firsts;
        for (int v = 0; v < nv; v++) {
            const std::vector<short>& raw = a.variationData((SoundId)id, v);
            totalSamples += raw.size();
            float rawPeak = 0;
            for (short s : raw) rawPeak = std::max(rawPeak, std::fabs(s / 32768.0f));
            std::vector<short> out = renderOne(a, (SoundId)id, v, 1.0f, 0.0f, 1.0f, std::min(3.5f, raw.size() / (float)g_sr + 0.25f));
            Stats st = analyze(out);
            std::string flags;
            if (rawPeak >= 0.985f || st.peak >= 0.985f) flags += "CLIP ";
            if (st.peak < 0.05f || st.rms < 0.004f) flags += "SILENT ";
            if (std::fabs(st.dc) > 0.01f) flags += "DC ";
            if (st.dur > 3.2f) flags += "LONG ";
            // identical-variation check
            for (auto& o : firsts) if (o.size() == raw.size() && memcmp(o.data(), raw.data(), raw.size() * 2) == 0) flags += "DUPLICATE ";
            firsts.push_back(raw);
            if (!flags.empty()) g_flags++;
            printf("%-18s %3d %7.3f %7.4f %7.3f %6.4f  %s\n", Audio::soundName((SoundId)id), v, st.peak, st.rms, st.dur, st.dc, flags.c_str());
            char fn[256];
            snprintf(fn, sizeof fn, "%s\\%02d_%s_%d.wav", dir.c_str(), id, Audio::soundName((SoundId)id), v);
            writeWav(fn, out);
        }
    }
    printf("bank size: %.1f MB (mono s16)\n", totalSamples * 2 / 1048576.0);

    printf("\n== variation selection: 600 plays per sound, immediate repeats (must be 0) ==\n");
    int repeatFail = 0;
    for (int id = 0; id < SND_COUNT; id++) {
        int nv = a.variationCount((SoundId)id), prev = -1, repeats = 0;
        std::vector<int> hist(nv, 0);
        a.resetVoices();
        for (int k = 0; k < 600; k++) {
            a.play((SoundId)id, 0.01f);
            int v = a.lastVariation((SoundId)id);
            if (v == prev) repeats++;
            if (v >= 0 && v < nv) hist[v]++;
            prev = v;
        }
        if (repeats) { repeatFail++; printf("  REPEAT FAIL %s: %d repeats\n", Audio::soundName((SoundId)id), repeats); g_flags++; }
        bool all = true; for (int h : hist) if (h == 0) all = false;
        if (!all) { printf("  UNUSED VARIATION %s\n", Audio::soundName((SoundId)id)); g_flags++; }
    }
    printf("repeat failures: %d\n", repeatFail);

    printf("\n== pitch (pistol var0): duration should scale 1/pitch ==\n");
    for (float p : {0.5f, 1.0f, 1.5f, 2.0f}) {
        auto out = renderOne(a, SND_PISTOL, 0, 1.0f, 0.0f, p, 2.0f);
        Stats s = analyze(out);
        printf("  pitch %.1f: dur %.3f s  peak %.3f  brightness %.3f\n", p, s.dur, s.peak, s.hf);
    }

    printf("\n== 3D positioning: rifle var0 (listener at origin, facing -Z, right = +X) ==\n");
    printf("%-28s %7s %7s %7s %9s\n", "case", "peakL", "peakR", "bright", "level(rms)");
    struct Case { const char* name; Vec3 pos; };
    Case cases[] = {
        {"front 1m", {0, 0, -1}}, {"front 5m", {0, 0, -5}}, {"front 15m", {0, 0, -15}}, {"front 40m", {0, 0, -40}}, {"front 100m", {0, 0, -100}},
        {"behind 15m", {0, 0, 15}}, {"right 15m", {15, 0, 0}}, {"left 15m", {-15, 0, 0}}, {"right 2m", {2, 0, 0}},
    };
    Vec3 L(0, 0, 0), Rt(1, 0, 0);
    for (auto& c : cases) {
        a.resetVoices();
        // force variation 0 deterministically by playing via playAt a few times and looking at stats of whichever is chosen: use mean of 1 render
        a.playAt(SND_RIFLE, c.pos, L, Rt, 1.0f);
        std::vector<short> out(2 * g_sr);
        for (int pos = 0; pos < g_sr; pos += 512) a.renderOffline(&out[pos * 2], std::min(512, g_sr - pos));
        Stats s = analyze(out);
        printf("%-28s %7.3f %7.3f %7.3f %9.4f\n", c.name, s.pl, s.pr, s.hf, s.rms);
    }

    printf("\n== voice limiting: 30 rifle shots in one instant ==\n");
    a.resetVoices();
    for (int k = 0; k < 30; k++) a.play(SND_RIFLE, 1.0f);
    std::vector<short> burst(g_sr * 2);
    a.renderOffline(&burst[0], 64);   // let steal-fades start
    int live = 0;
    // count voices still audible after fades complete (300 samples)
    a.renderOffline(&burst[128], 512);
    live = a.activeVoiceCount();
    printf("  active voices after cap settle: %d (cap for rifle = 6)\n", live);
    if (live > 6) { printf("  FAIL: voice cap exceeded\n"); g_flags++; }

    printf("\n== combat stress: ~4 s, ~220 random events, ambient on ==\n");
    {
        Audio b;
        b.initOffline(true);
        int frames = 4 * g_sr;
        std::vector<short> out(frames * 2);
        unsigned seed = 12345;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
        int ev = 0;
        for (int pos = 0; pos < frames; pos += 512) {
            int n = (int)(rnd() * 3.2f);
            for (int k = 0; k < n; k++) {
                SoundId id = (SoundId)(int)(rnd() * SND_COUNT);
                if (id >= SND_COUNT) id = (SoundId)(SND_COUNT - 1);
                Vec3 p((rnd() - 0.5f) * 60, 0, (rnd() - 0.5f) * 60);
                if (rnd() < 0.5f) b.playAt(id, p, L, Rt, 0.5f + rnd() * 0.5f); else b.play(id, 0.4f + rnd() * 0.6f, rnd() * 2 - 1);
                ev++;
            }
            b.renderOffline(&out[pos * 2], std::min(512, frames - pos));
        }
        Stats s = analyze(out);
        printf("  events %d  peak %.3f  rms %.4f  %s\n", ev, s.peak, s.rms, s.peak >= 0.99f ? "CLIPPING" : "ok (limited)");
        if (s.peak >= 0.99f) g_flags++;
        // saturated worst case: everything at once, full volume
        Audio c; c.initOffline(true);
        for (int k = 0; k < 120; k++) c.play((SoundId)(k % SND_COUNT), 1.0f, (k % 7) / 3.5f - 1.0f);
        std::vector<short> o2(g_sr * 2);
        for (int pos = 0; pos < g_sr; pos += 512) c.renderOffline(&o2[pos * 2], std::min(512, g_sr - pos));
        Stats s2 = analyze(o2);
        printf("  worst case (120 simultaneous, vol 1.0): peak %.3f  %s\n", s2.peak, s2.peak >= 0.99f ? "CLIPPING" : "ok");
        if (s2.peak >= 0.99f) g_flags++;
        writeWav(dir + "\\zz_stress_combat.wav", out);
        // ducking check: ambient level with and without a gunshot
        Audio d; d.initOffline(true);
        // ducking: (ambient+shot) - (shot alone) = ducked ambient; compare against ambient alone
        Audio e1, e2, e3; e1.initOffline(true); e2.initOffline(false); e3.initOffline(true);
        int N = g_sr / 4;
        std::vector<short> withAmb(N * 2), shotOnly(N * 2), ambOnly(N * 2);
        e1.playVariation(SND_RIFLE, 0, 0.7f, 0, 1); e2.playVariation(SND_RIFLE, 0, 0.7f, 0, 1);
        e1.renderOffline(&withAmb[0], N); e2.renderOffline(&shotOnly[0], N); e3.renderOffline(&ambOnly[0], N);
        double ea = 0, eb = 0;
        for (int i = N / 2; i < N; i++) {   // 125..250 ms after the shot
            float dd = (withAmb[i * 2] - shotOnly[i * 2]) / 32768.0f, aa = ambOnly[i * 2] / 32768.0f;
            ea += dd * dd; eb += aa * aa;
        }
        printf("  ambient level during/after a rifle shot: %.0f%% of un-ducked\n", 100.0 * std::sqrt(ea / std::max(eb, 1e-12)));
        a.shutdown(); b.shutdown(); c.shutdown(); d.shutdown(); e1.shutdown(); e2.shutdown(); e3.shutdown();
    }

    printf("\nTOTAL FLAGGED ITEMS: %d\n", g_flags);
    return g_flags ? 1 : 0;
}
#endif
