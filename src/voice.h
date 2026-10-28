#pragma once
// Voice chat (item 19): push-to-talk, 8 kHz mono 16 bit, IMA ADPCM (4 bits / sample, 4:1) in 40 ms frames.
//   Frame: 320 samples -> 163 bytes (int16 predictor, step index, 160 nibble bytes) -> 220 base64 chars. ~4.1 kB/s per talker.
//   Wire (one frame per line, ASCII so it rides in the existing line based datagrams):
//     client -> host:  "VC <ch> <seq> <base64>"           ch 0 = all, 1 = team
//     host -> clients: "VC <ch> <seq> <base64> <srcId>"   relayed (team channel only to the speaker's team); sender gets nothing back
//   Every frame is self contained (its own predictor/index) so a lost datagram never corrupts the next frame.
//   Receive: VoiceJitter (per speaker, 2 frame prefill, reorder, duplicate drop, repeat-and-fade concealment) -> VoiceMixer (sum, mute list) -> Audio::pushVoiceChat.
//   The host rate limits every speaker with VoiceBucket (25 frames/s, burst 8) and ignores frames from muted/dead channels.
#include <string>
#include <vector>
#include <map>
#include <set>
#include <cstdint>

static const int VOICE_RATE = 8000;
static const int VOICE_FRAME = 320;                  // samples per frame (40 ms)
static const int VOICE_BYTES = 3 + VOICE_FRAME / 2;  // 163
enum VoiceChannel { VCH_ALL = 0, VCH_TEAM = 1 };

struct AdpcmState { int pred = 0; int index = 0; };
void voiceEncodeFrame(const short* pcm, std::vector<uint8_t>& out);              // VOICE_FRAME samples -> VOICE_BYTES (resets state each frame)
bool voiceDecodeFrame(const uint8_t* data, size_t n, short* pcm);                // false if n != VOICE_BYTES or index invalid
std::string voiceB64(const std::vector<uint8_t>& b);
bool voiceUnB64(const char* s, size_t n, std::vector<uint8_t>& out);
std::string voiceEncodeLine(int ch, uint32_t seq, const std::vector<uint8_t>& frame, int src = 0);   // src 0 = client->host form
bool voiceDecodeLine(const char* line, int& ch, uint32_t& seq, std::vector<uint8_t>& frame, int& src);
float voiceSnrDb(const short* ref, const short* test, int n);

struct VoiceBucket {                                  // token bucket
    float tokens = 8, rate = 25, burst = 8, last = -1;
    bool allow(float now);
};

struct VoiceJitter {
    std::map<uint32_t, std::vector<short>> q;         // seq -> pcm
    bool primed = false; bool haveNext = false; uint32_t next = 0;
    int prefill = 2, maxDepth = 6;
    int played = 0, concealed = 0, late = 0, dups = 0, overflow = 0;
    std::vector<short> lastPcm;
    void push(uint32_t seq, const short* pcm);
    bool pop(short* out);                              // call every 40 ms; false = nothing to play (silence)
    int depth() const { return (int)q.size(); }
};

struct VoiceMixer {
    std::map<int, VoiceJitter> src;
    std::set<int> muted;
    int lastActiveCount = 0;
    void onFrame(int srcId, uint32_t seq, const short* pcm) { if (!muted.count(srcId)) src[srcId].push(seq, pcm); }
    void mute(int id, bool on) { if (on) { muted.insert(id); src.erase(id); } else muted.erase(id); }
    bool isMuted(int id) const { return muted.count(id) != 0; }
    bool mixFrame(short* out);                         // sums every speaker's next frame; false if everyone is silent
    void drop(int id) { src.erase(id); }
};

// Microphone capture through waveIn (8 kHz mono s16). poll() returns completed 40 ms frames. Not used by the headless tests.
class VoiceCapture {
public:
    bool start();
    void stop();
    bool active() const { return m_h != nullptr; }
    bool poll(short* frame);                            // one VOICE_FRAME block if ready
    float level() const { return m_level; }
    ~VoiceCapture() { stop(); }
private:
    void* m_h = nullptr;
    struct Buf; Buf* m_b = nullptr;
    float m_level = 0;
};
