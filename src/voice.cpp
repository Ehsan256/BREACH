#include "voice.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

static const int kStep[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int kIdx[16] = {-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8};

static int encNibble(AdpcmState& s, int sample) {
    int step = kStep[s.index], diff = sample - s.pred, code = 0;
    if (diff < 0) { code = 8; diff = -diff; }
    int d = step >> 3;
    if (diff >= step) { code |= 4; diff -= step; d += step; }
    step >>= 1; if (diff >= step) { code |= 2; diff -= step; d += step; }
    step >>= 1; if (diff >= step) { code |= 1; d += step; }
    s.pred += (code & 8) ? -d : d;
    s.pred = std::max(-32768, std::min(32767, s.pred));
    s.index = std::max(0, std::min(88, s.index + kIdx[code]));
    return code;
}
static int decNibble(AdpcmState& s, int code) {
    int step = kStep[s.index], d = step >> 3;
    if (code & 4) d += step;
    if (code & 2) d += step >> 1;
    if (code & 1) d += step >> 2;
    s.pred += (code & 8) ? -d : d;
    s.pred = std::max(-32768, std::min(32767, s.pred));
    s.index = std::max(0, std::min(88, s.index + kIdx[code]));
    return s.pred;
}

void voiceEncodeFrame(const short* pcm, std::vector<uint8_t>& out) {
    out.assign(VOICE_BYTES, 0);
    AdpcmState s; s.pred = pcm[0]; s.index = 0;
    { int d = std::abs((int)pcm[1] - (int)pcm[0]); while (s.index < 60 && kStep[s.index] * 2 < d) s.index++; }   // start the step size near the first delta so the frame head is not a smear
    out[0] = (uint8_t)(s.pred & 255); out[1] = (uint8_t)((s.pred >> 8) & 255); out[2] = (uint8_t)s.index;
    for (int i = 1; i < VOICE_FRAME; i++) {                         // sample 0 is the predictor itself
        int c = encNibble(s, pcm[i]);
        int k = i - 1;
        if (k & 1) out[3 + k / 2] |= (uint8_t)(c << 4); else out[3 + k / 2] = (uint8_t)c;
    }
}
bool voiceDecodeFrame(const uint8_t* d, size_t n, short* pcm) {
    if (n != (size_t)VOICE_BYTES || d[2] > 88) return false;
    AdpcmState s; s.pred = (short)(d[0] | (d[1] << 8)); s.index = d[2];
    pcm[0] = (short)s.pred;
    for (int i = 1; i < VOICE_FRAME; i++) {
        int k = i - 1, c = (k & 1) ? (d[3 + k / 2] >> 4) : (d[3 + k / 2] & 15);
        pcm[i] = (short)decNibble(s, c);
    }
    return true;
}

static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string voiceB64(const std::vector<uint8_t>& b) {
    std::string o; o.reserve((b.size() + 2) / 3 * 4);
    for (size_t i = 0; i < b.size(); i += 3) {
        uint32_t v = b[i] << 16 | (i + 1 < b.size() ? b[i + 1] << 8 : 0) | (i + 2 < b.size() ? b[i + 2] : 0);
        o += kB64[v >> 18 & 63]; o += kB64[v >> 12 & 63];
        o += i + 1 < b.size() ? kB64[v >> 6 & 63] : '='; o += i + 2 < b.size() ? kB64[v & 63] : '=';
    }
    return o;
}
bool voiceUnB64(const char* s, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    if (n % 4) return false;
    int val[256]; for (int i = 0; i < 256; i++) val[i] = -1;
    for (int i = 0; i < 64; i++) val[(unsigned char)kB64[i]] = i;
    for (size_t i = 0; i < n; i += 4) {
        int a = val[(unsigned char)s[i]], b = val[(unsigned char)s[i + 1]];
        if (a < 0 || b < 0) return false;
        int c = s[i + 2] == '=' ? -2 : val[(unsigned char)s[i + 2]], d = s[i + 3] == '=' ? -2 : val[(unsigned char)s[i + 3]];
        if (c == -1 || d == -1 || (c == -2 && d != -2) || (c == -2 && i + 4 != n) || (d == -2 && i + 4 != n)) return false;
        uint32_t v = a << 18 | b << 12 | (c > 0 ? c << 6 : 0) | (d > 0 ? d : 0);
        out.push_back(v >> 16 & 255);
        if (c != -2) out.push_back(v >> 8 & 255);
        if (d != -2) out.push_back(v & 255);
    }
    return true;
}
std::string voiceEncodeLine(int ch, uint32_t seq, const std::vector<uint8_t>& frame, int src) {
    std::string l = "VC " + std::to_string(ch) + " " + std::to_string(seq) + " " + voiceB64(frame);
    if (src > 0) l += " " + std::to_string(src);
    return l;
}
bool voiceDecodeLine(const char* line, int& ch, uint32_t& seq, std::vector<uint8_t>& frame, int& src) {
    if (strncmp(line, "VC ", 3) != 0 || strlen(line) > 400) return false;
    unsigned long long sq; char b64[300] = {0}; int srcv = 0;
    int got = sscanf(line, "VC %d %llu %299s %d", &ch, &sq, b64, &srcv);
    if (got < 3 || ch < 0 || ch > 1 || sq > 0xFFFFFFFFull) return false;
    seq = (uint32_t)sq; src = got >= 4 ? srcv : 0;
    if (!voiceUnB64(b64, strlen(b64), frame) || frame.size() != (size_t)VOICE_BYTES) return false;
    return true;
}
float voiceSnrDb(const short* ref, const short* test, int n) {
    double s = 0, e = 0;
    for (int i = 0; i < n; i++) { double r = ref[i], d = r - test[i]; s += r * r; e += d * d; }
    if (e < 1e-9) return 99.0f;
    return (float)(10.0 * std::log10(std::max(1e-9, s) / e));
}

bool VoiceBucket::allow(float now) {
    if (last < 0) last = now;
    tokens = std::min(burst, tokens + (now - last) * rate); last = now;
    if (tokens < 1.0f) return false;
    tokens -= 1.0f; return true;
}

void VoiceJitter::push(uint32_t seq, const short* pcm) {
    if (haveNext && (int32_t)(seq - next) < 0) { late++; return; }
    if (q.count(seq)) { dups++; return; }
    q[seq] = std::vector<short>(pcm, pcm + VOICE_FRAME);
    if (!haveNext) { next = seq; haveNext = true; }
    while ((int)q.size() > maxDepth) {                  // talker is ahead of us: skip the oldest to keep latency bounded
        q.erase(q.begin()); overflow++;
        next = q.begin()->first;
    }
}
bool VoiceJitter::pop(short* out) {
    if (!haveNext) return false;
    if (!primed) { if ((int)q.size() < prefill) return false; primed = true; }
    auto it = q.find(next);
    if (it != q.end()) {
        memcpy(out, it->second.data(), VOICE_FRAME * sizeof(short));
        lastPcm = it->second; q.erase(it); next++; played++; return true;
    }
    if (q.empty()) { primed = false; haveNext = false; lastPcm.clear(); return false; }       // talker stopped: re-prime on the next burst
    // gap: conceal one frame (previous frame faded to 40 %), the missing one is skipped
    concealed++; next++;
    if (lastPcm.empty()) { memset(out, 0, VOICE_FRAME * sizeof(short)); return true; }
    for (int i = 0; i < VOICE_FRAME; i++) { lastPcm[i] = (short)(lastPcm[i] * 0.4f); out[i] = lastPcm[i]; }
    return true;
}

bool VoiceMixer::mixFrame(short* out) {
    int acc[VOICE_FRAME] = {0};
    short f[VOICE_FRAME];
    int active = 0;
    for (auto it = src.begin(); it != src.end();) {
        if (it->second.pop(f)) { for (int i = 0; i < VOICE_FRAME; i++) acc[i] += f[i]; active++; }
        if (!it->second.haveNext && it->second.q.empty() && !it->second.primed && active == 0 && it->second.played > 0) { it = src.erase(it); continue; }
        ++it;
    }
    lastActiveCount = active;
    if (!active) { memset(out, 0, VOICE_FRAME * sizeof(short)); return false; }
    for (int i = 0; i < VOICE_FRAME; i++) out[i] = (short)std::max(-32768, std::min(32767, acc[i]));
    return true;
}

// ---- waveIn capture
struct VoiceCapture::Buf { WAVEHDR hdr[4]; short data[4][VOICE_FRAME]; int next = 0; };
bool VoiceCapture::start() {
    if (m_h) return true;
    WAVEFORMATEX fmt = {};
    fmt.wFormatTag = WAVE_FORMAT_PCM; fmt.nChannels = 1; fmt.nSamplesPerSec = VOICE_RATE; fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 2; fmt.nAvgBytesPerSec = VOICE_RATE * 2;
    HWAVEIN h = nullptr;
    if (waveInOpen(&h, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return false;
    m_b = new Buf(); memset(m_b->hdr, 0, sizeof(m_b->hdr));
    for (int i = 0; i < 4; i++) {
        m_b->hdr[i].lpData = (LPSTR)m_b->data[i]; m_b->hdr[i].dwBufferLength = VOICE_FRAME * 2;
        waveInPrepareHeader(h, &m_b->hdr[i], sizeof(WAVEHDR)); waveInAddBuffer(h, &m_b->hdr[i], sizeof(WAVEHDR));
    }
    m_b->next = 0;
    waveInStart(h);
    m_h = h;
    return true;
}
void VoiceCapture::stop() {
    if (!m_h) return;
    HWAVEIN h = (HWAVEIN)m_h;
    waveInReset(h);
    for (int i = 0; i < 4; i++) waveInUnprepareHeader(h, &m_b->hdr[i], sizeof(WAVEHDR));
    waveInClose(h);
    delete m_b; m_b = nullptr; m_h = nullptr;
}
bool VoiceCapture::poll(short* frame) {
    if (!m_h) return false;
    WAVEHDR& hd = m_b->hdr[m_b->next];
    if (!(hd.dwFlags & WHDR_DONE)) return false;
    memcpy(frame, m_b->data[m_b->next], VOICE_FRAME * 2);
    double e = 0; for (int i = 0; i < VOICE_FRAME; i++) e += (double)frame[i] * frame[i];
    m_level = (float)std::min(1.0, std::sqrt(e / VOICE_FRAME) / 8000.0);
    hd.dwFlags &= ~WHDR_DONE;
    waveInAddBuffer((HWAVEIN)m_h, &hd, sizeof(WAVEHDR));
    m_b->next = (m_b->next + 1) & 3;
    return true;
}
