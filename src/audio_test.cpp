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
    if (getenv("AUDIO_TEST_LOUDNESS")) {   // mean rms over the first 250 ms of every variation (used to match sampled sounds to the synthesized loudness)
        for (int id = 0; id < SND_COUNT; id++) {
            double acc = 0; int nv = a.variationCount((SoundId)id);
            for (int v = 0; v < nv; v++) {
                const std::vector<short>& r = a.variationData((SoundId)id, v);
                size_t n = std::min<size_t>(r.size(), (size_t)(0.25 * g_sr)); double e = 0;
                for (size_t i = 0; i < n; i++) e += (double)r[i] * r[i] / (32768.0 * 32768.0);
                acc += std::sqrt(e / std::max<size_t>(1, (size_t)(0.25 * g_sr)));
            }
            printf("LOUD %-18s %.4f\n", Audio::soundName((SoundId)id), acc / std::max(1, nv));
        }
    }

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

    printf("\n== procedural music: 32 s per mode (music only), step = max sample-to-sample jump (click detector) ==\n");
    {
        struct MC { const char* name; int mode; float inten; };
        MC mcs[] = {{"menu", 0, 0}, {"game i=0.0", 1, 0.0f}, {"game i=0.4", 1, 0.4f}, {"game i=0.8", 1, 0.8f}, {"game i=1.0", 1, 1.0f}, {"calm", 2, 0}, {"boss", 3, 1.0f}};
        int mi = 0;
        for (auto& mc : mcs) {
            Audio m; m.initOffline(false);
            m.setMusicMode(mc.mode); m.setMusicIntensity(mc.inten);
            int frames = 32 * g_sr;
            std::vector<short> out(frames * 2);
            LARGE_INTEGER f0, t0, t1; QueryPerformanceFrequency(&f0); QueryPerformanceCounter(&t0);
            for (int pos = 0; pos < frames; pos += 512) m.renderOffline(&out[pos * 2], std::min(512, frames - pos));
            QueryPerformanceCounter(&t1);
            double cpu = (double)(t1.QuadPart - t0.QuadPart) / f0.QuadPart / 32.0 * 100.0;
            // analyse after the fade-in (first 4 s skipped)
            float pk = 0, step = 0; double e = 0; size_t n = 0;
            for (int i = 4 * g_sr; i < frames; i++) {
                float l = out[i * 2] / 32768.0f, r = out[i * 2 + 1] / 32768.0f;
                pk = std::max(pk, std::max(std::fabs(l), std::fabs(r)));
                step = std::max(step, std::fabs(l - out[(i - 1) * 2] / 32768.0f));
                e += 0.5 * (l * l + r * r); n++;
            }
            float rms = (float)std::sqrt(e / n);
            std::string fl;
            if (pk > 0.35f) fl += "LOUD ";
            if (rms < 0.004f) fl += "SILENT ";
            if (step > 0.12f) fl += "CLICK? ";
            if (cpu > 3.0) fl += "CPU ";
            if (!fl.empty()) g_flags++;
            printf("  %-12s peak %.3f  rms %.4f  maxstep %.3f  cpu %.2f%% of a core  %s\n", mc.name, pk, rms, step, cpu, fl.c_str());
            writeWav(dir + "\\zz_music_" + std::to_string(mi++) + ".wav", out);
            m.shutdown();
        }
        // mode / intensity transitions: menu -> game (ramping) -> boss -> calm -> off, check for clicks
        Audio m; m.initOffline(false);
        int total = 80 * g_sr;
        std::vector<short> out(total * 2);
        for (int pos = 0; pos < total; pos += 512) {
            float t = (float)pos / g_sr;
            m.setMusicMode(t < 12 ? 0 : t < 40 ? 1 : t < 56 ? 3 : t < 72 ? 2 : -1);
            m.setMusicIntensity(t < 12 ? 0 : t < 40 ? (t - 12) / 28.0f : 1.0f);
            m.renderOffline(&out[pos * 2], std::min(512, total - pos));
        }
        float pk = 0, step = 0;
        for (int i = 1; i < total; i++) {
            pk = std::max(pk, std::fabs(out[i * 2] / 32768.0f));
            step = std::max(step, std::fabs((out[i * 2] - out[(i - 1) * 2]) / 32768.0f));
        }
        printf("  transitions (80 s, menu>game ramp>boss>calm>off): peak %.3f  maxstep %.3f  %s\n", pk, step, (pk > 0.35f || step > 0.12f) ? "FLAG" : "ok");
        if (pk > 0.35f || step > 0.12f) g_flags++;
        writeWav(dir + "\\zz_music_transitions.wav", out);
        m.shutdown();
    }

    printf("\n== Blackwater recorded score ==\n");
    {
        Audio score; score.initOffline(false);
        auto check=[&](bool ok,const char* name) { printf("  %s %s\n",ok?"PASS":"FAIL",name);if(!ok)++g_flags; };
        check(score.blackwaterTrackCount()==3,"three licensed score tracks loaded");
        check(score.blackwaterMemoryBytes()>0 && score.blackwaterMemoryBytes()<=3*22050*4*180,
              "score memory bounded to three stereo PCM tracks");
        auto render=[&](Audio& engine,float seconds) {
            int n=(int)(seconds*g_sr);std::vector<short> out(n*2);
            for(int p=0;p<n;p+=512)engine.renderOffline(out.data()+p*2,std::min(512,n-p));
            return out;
        };
        const int modes[]={MUSIC_EXPLORATION,MUSIC_THREAT,MUSIC_CONTAINMENT,MUSIC_EVACUATION};
        std::vector<short> preview;
        for(int mode:modes) {
            score.setMusicMode(mode);score.setMusicIntensity(mode==MUSIC_EXPLORATION?.1f:.9f);
            auto o=render(score,12);auto s=analyze(o);
            check(s.rms>.002f && s.peak<.65f,"score state is audible with combat headroom");
            preview.insert(preview.end(),o.begin(),o.end());
        }
        float maxStep=0;
        for(size_t i=2;i<preview.size();++i)maxStep=std::max(maxStep,std::fabs((preview[i]-preview[i-2])/32768.f));
        check(maxStep<.12f,"exploration / threat / boss / evacuation transitions have no abrupt steps");
        writeWav(dir+"\\zz_blackwater_transitions.wav",preview);
        score.setMusicMode(MUSIC_EXPLORATION);
        double before=score.blackwaterPlayheadSeconds(0);
        for(int i=0;i<100;++i) {
            score.setMusicMode(MUSIC_EXPLORATION); // the game calls the director repeatedly
            score.renderOffline(burst.data(),512);
        }
        double advanced=score.blackwaterPlayheadSeconds(0)-before;
        check(advanced>1.15 && advanced<1.17,"repeated director updates preserve the playhead");
        check(score.activeVoiceCount()==0,"score does not consume or steal combat sound voices");
        for(int track=0;track<3;++track) {
            score.setMusicMode(MUSIC_EXPLORATION+track);
            int n=145*g_sr;float step=0,peak=0;short prev[2]={};bool first=true;
            for(int p=0;p<n;p+=512) {
                int count=std::min(512,n-p);score.renderOffline(burst.data(),count);
                for(int f=0;f<count;++f)for(int c=0;c<2;++c) {
                    short s=burst[f*2+c];peak=std::max(peak,std::fabs(s/32768.f));
                    if(!first)step=std::max(step,std::fabs((s-prev[c])/32768.f));
                    prev[c]=s;
                    if(c==1)first=false;
                }
            }
            check(step<.12f && peak<.65f,"full recorded-track wrap is click-free and bounded");
            check(score.blackwaterPlayheadSeconds(track)<145,"loop playhead stays within the source");
        }
        score.setMusicVolume(0);render(score,1);
        check(analyze(render(score,1)).peak<.0005f,"music slider mutes the recorded score");
        score.setMusicVolume(1);score.setMasterVolume(0);render(score,1);
        check(analyze(render(score,1)).peak<.0005f,"master slider mutes the recorded score");
        score.setMasterVolume(1);score.setSfxVolume(0);render(score,1);
        check(analyze(render(score,2)).rms>.002f,"score remains on the music bus when SFX is muted");
        score.setMusicMode(MUSIC_OFF);render(score,14);
        check(analyze(render(score,1)).peak<.0005f,"leaving the score fades to silence");
        score.shutdown();
        Audio fallback;fallback.initOffline(false,false);
        check(fallback.blackwaterTrackCount()==0,"asset-free fallback can initialize without recordings");
        fallback.setMusicMode(MUSIC_CONTAINMENT);fallback.setMusicIntensity(.8f);
        check(analyze(render(fallback,8)).rms>.002f,"missing recordings retain an audible synthesized score");
        fallback.shutdown();
    }

    printf("\n== volume API, reverb, tinnitus ==\n");
    {
        auto energy = [&](Audio& x, SoundId id, float secs, float from = 0.0f) {
            x.resetVoices(); x.playVariation(id, 0, 1.0f, 0.0f, 1.0f);
            int fr = (int)(secs * g_sr); std::vector<short> o(fr * 2);
            for (int p = 0; p < fr; p += 512) x.renderOffline(&o[p * 2], std::min(512, fr - p));
            double e = 0; for (int i = (int)(from * g_sr); i < fr; i++) e += (double)o[i * 2] * o[i * 2] / (32768.0 * 32768.0);
            return std::sqrt(e / std::max(1, fr - (int)(from * g_sr)));
        };
        Audio v; v.initOffline(false);
        double base = energy(v, SND_RIFLE, 0.6f);
        v.setSfxVolume(0.0f); for (int k = 0; k < 8; k++) v.renderOffline(&burst[0], 512);
        double sfx0 = energy(v, SND_RIFLE, 0.6f), voiceStill = energy(v, SND_ENEMY_PAIN, 0.6f);
        v.setSfxVolume(1.0f); v.setVoiceVolume(0.0f);
        double voice0 = energy(v, SND_ENEMY_PAIN, 0.6f), rifleStill = energy(v, SND_RIFLE, 0.6f);
        v.setVoiceVolume(1.0f); v.setMasterVolume(0.5f);
        double half = energy(v, SND_RIFLE, 0.6f);
        printf("  rifle rms: full %.4f | sfx=0 -> %.5f | voice=0 -> rifle %.4f, enemy_pain %.5f (sfx=0 pain %.4f) | master 0.5 -> %.4f (x%.2f)\n", base, sfx0, rifleStill, voice0, voiceStill, half, half / base);
        bool okv = sfx0 < base * 0.02 && voice0 < 0.0005 && rifleStill > base * 0.8 && voiceStill > 0.005 && half > base * 0.4 && half < base * 0.6;
        if (!okv) { printf("  FAIL: volume categories\n"); g_flags++; }
        // reverb: tail energy 120..600 ms after a pistol shot
        Audio r; r.initOffline(false);
        r.setReverbAmount(0.0f); for (int k = 0; k < 400; k++) r.renderOffline(&burst[0], 512);
        double dry = energy(r, SND_HIT, 0.8f, 0.30f);
        r.setReverbAmount(0.6f); for (int k = 0; k < 400; k++) r.renderOffline(&burst[0], 512);
        double wet = energy(r, SND_HIT, 0.8f, 0.30f);
        printf("  reverb tail rms (0.3-0.8 s after a short tick): dry %.5f  wet(0.6) %.5f  (x%.1f)\n", dry, wet, wet / std::max(dry, 1e-9));
        if (wet < dry * 1.3) { printf("  FAIL: reverb has no audible effect\n"); g_flags++; }
        // tinnitus: silent engine + 2 s ringing -> quiet tone that decays; rifle during ringing is muffled
        Audio t; t.initOffline(false);
        t.playTinnitus(2.0f);
        int fr = 3 * g_sr; std::vector<short> o(fr * 2);
        for (int p = 0; p < fr; p += 512) t.renderOffline(&o[p * 2], std::min(512, fr - p));
        float pk0 = 0, pkEnd = 0; for (int i = 0; i < g_sr / 2; i++) pk0 = std::max(pk0, std::fabs(o[i * 2] / 32768.0f));
        for (int i = (int)(2.2f * g_sr); i < fr; i++) pkEnd = std::max(pkEnd, std::fabs(o[i * 2] / 32768.0f));
        Audio t2; t2.initOffline(false); t2.playTinnitus(2.0f);
        auto bright = [&](Audio& x) {   // high-frequency share of a rifle shot (first difference energy / energy)
            { std::vector<short> w(2 * 8820); for (int p = 0; p < 8820; p += 512) x.renderOffline(&w[p * 2], std::min(512, 8820 - p)); }   // let the ringing start
            x.playVariation(SND_RIFLE, 0, 1.0f, 0.0f, 1.0f);
            int n2 = g_sr / 2; std::vector<short> q(n2 * 2);
            for (int p = 0; p < n2; p += 512) x.renderOffline(&q[p * 2], std::min(512, n2 - p));
            double e = 1e-12, d = 0; for (int i = 1; i < n2; i++) { double c = q[i * 2] / 32768.0, pr = q[(i - 1) * 2] / 32768.0; e += c * c; d += (c - pr) * (c - pr); }
            return d / e;
        };
        Audio t3; t3.initOffline(false);
        t2.resetVoices(); t2.playTinnitus(2.0f);   // fresh ringing
        double brTin = bright(t2), brClean = bright(t3);
        printf("  tinnitus: tone peak first 0.5 s %.3f, after end %.4f | rifle brightness during ringing %.3f vs clean %.3f\n", pk0, pkEnd, brTin, brClean);
        if (pk0 < 0.005f || pk0 > 0.08f || pkEnd > 0.0005f || brTin > brClean * 0.8) { printf("  FAIL: tinnitus levels\n"); g_flags++; }
        t3.shutdown();
        v.shutdown(); r.shutdown(); t.shutdown(); t2.shutdown();
    }

    printf("\n== sampled sounds (assets/sfx/<name>_N.wav replace the synthesized bank) ==\n");
    {
        int n = 0; std::string list;
        for (int id = 0; id < SND_COUNT; id++) if (a.isSampled((SoundId)id)) { n++; list += std::string(Audio::soundName((SoundId)id)) + "(" + std::to_string(a.variationCount((SoundId)id)) + ") "; }
        printf("  %d sounds use recorded samples: %s\n", n, list.empty() ? "(none)" : list.c_str());
    }

    printf("\nTOTAL FLAGGED ITEMS: %d\n", g_flags);
    return g_flags ? 1 : 0;
}
#endif
