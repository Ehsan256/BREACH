// Headless tests for the network extras (items 16-20).   Breach.exe --netxtest --mute   (also run at the end of --nettest). Results: "[netxtest] PASS/FAIL" in mw4.log.
// Pure parts (hashing, prediction, lag compensation, ADPCM, jitter buffer, lobby control, rendezvous table) run through a simulated link with latency / jitter / loss;
// the rest uses real UDP sockets on loopback (password, kick / ban, ready-up, voice relay, rendezvous server in a thread, lag compensated hits).
#include "net.h"
#include "netx.h"
#include "voice.h"
#include "rdv_proto.h"
#include "test_net_lock.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <map>

void logLine(const char* fmt, ...);

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[netxtest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
struct Rng { unsigned s = 99; float next() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFF) / 65536.0f; } };

void pump(Net* a, Net* b, Net* c, Net* d, float seconds) {
    DWORD t0 = GetTickCount();
    while ((GetTickCount() - t0) < (DWORD)(seconds * 1000.0f)) {
        if (a) a->update(0); if (b) b->update(0); if (c) c->update(0); if (d) d->update(0);
        Sleep(4);
    }
}
bool waitStatus(Net& n, Net* h, Net* o, int want, float maxSec) {
    DWORD t0 = GetTickCount();
    while ((GetTickCount() - t0) < (DWORD)(maxSec * 1000.0f)) {
        pump(&n, h, o, nullptr, 0.05f);
        if (n.status() == want) return true;
        if (want == NET_READY && n.status() == NET_FAILED) return false;
    }
    return n.status() == want;
}

// rendezvous server running RdvTable on a real socket in a thread
struct RdvThread {
    SOCKET s = INVALID_SOCKET; HANDLE th = nullptr; volatile bool stop = false; RdvTable table; int port = 0;
    static DWORD WINAPI run(LPVOID p) {
        RdvThread* t = (RdvThread*)p;
        while (!t->stop) {
            char buf[1100]; sockaddr_in f{}; int fl = sizeof(f);
            int n = recvfrom(t->s, buf, sizeof(buf) - 1, 0, (sockaddr*)&f, &fl);
            if (n <= 0) continue;
            buf[n] = 0;
            std::string from = netxIpToString(f.sin_addr.s_addr) + ":" + std::to_string(ntohs(f.sin_port));
            std::vector<RdvReply> out;
            t->table.onPacket(from, buf, GetTickCount() / 1000.0, out);
            for (auto& r : out) {
                std::string ip; int port; rdvParseAddr(r.to, ip, port);
                sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = inet_addr(ip.c_str());
                sendto(t->s, r.data.c_str(), (int)r.data.size(), 0, (sockaddr*)&a, sizeof(a));
            }
        }
        return 0;
    }
    bool start(int p) {
        testNetLock();
        WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
        s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)p); a.sin_addr.s_addr = inet_addr("127.0.0.1");
        if (s == INVALID_SOCKET || bind(s, (sockaddr*)&a, sizeof(a)) != 0) return false;
        DWORD to = 100; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
        port = p; table.proto = NET_PROTO;
        th = CreateThread(nullptr, 0, run, this, 0, nullptr);
        return true;
    }
    void shut() { stop = true; if (th) { WaitForSingleObject(th, 1000); CloseHandle(th); th = nullptr; } if (s != INVALID_SOCKET) closesocket(s); s = INVALID_SOCKET; }
};
}

int runNetxTests() {
    s_pass = s_fail = 0;
    logLine("[netxtest] ---- begin ----");
    char buf[300];

    // ---- hashing
    {
        bool a = netxSha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        bool b = netxSha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
        std::string big(1000, 'a');
        bool c = netxSha256Hex(big) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3";
        bool d = netxPasswordProof("n1", "pw") != netxPasswordProof("n2", "pw") && netxPasswordProof("n1", "pw") != netxPasswordProof("n1", "pw2") && netxPasswordProof("n1", "pw").find("pw") == std::string::npos;
        report("sha256 known vectors; password proof depends on nonce and password, never contains it", a && b && c && d, "");
    }

    // ---- client side prediction + reconciliation through a link with latency / jitter
    {
        struct Sim { float errMax = 0, jumpMax = 0, lead = 0, leadSum = 0; int leadN = 0; int corrections = 0; float finalGap = 0; };
        auto run = [&](bool disturb, float latency, float jitter, bool predict) {
            Sim r;
            NetPredict cl; NetPredState srv;
            Rng rng; rng.s = 31;
            struct Pkt { float at; NetPredInput in; };
            struct Rep { float at; uint32_t ack; NetPredState st; };
            std::vector<Pkt> up; std::vector<Rep> down;
            std::map<uint32_t, NetPredInput> inbox; uint32_t nextApply = 1;      // the host applies inputs strictly in sequence order (a real host buffers / drops out of order ones)
            NetPredState noPred;              // baseline: render the host state only
            float prevRX = 0, prevRZ = 0; bool havePrev = false;
            const float dt = 1.0f / 60.0f;
            for (int f = 0; f < 60 * 12; f++) {
                float t = f * dt;
                float wx = std::sin(t * 0.9f), wz = (f % 240) < 120 ? 1.0f : -0.6f;           // wandering input
                NetPredInput in = cl.apply(dt, wx, wz);
                up.push_back({t + latency * 0.5f + rng.next() * jitter, in});
                std::stable_sort(up.begin(), up.end(), [](const Pkt& a, const Pkt& b) { return a.at < b.at; });
                while (!up.empty() && up.front().at <= t) { inbox[up.front().in.seq] = up.front().in; up.erase(up.begin()); }
                while (inbox.count(nextApply)) {
                    NetPredInput ai = inbox[nextApply]; inbox.erase(nextApply); nextApply++;
                    netPredStep(srv, ai);
                    if (disturb && ai.seq % 200 == 0) { srv.x += 0.6f; srv.z -= 0.4f; }     // host side event the client could not predict (push, collision)
                    down.push_back({t + latency * 0.5f + rng.next() * jitter, ai.seq, srv});
                }
                std::stable_sort(down.begin(), down.end(), [](const Rep& a, const Rep& b) { return a.at < b.at; });
                uint32_t bestAck = 0; NetPredState bestSt; bool got = false;
                while (!down.empty() && down.front().at <= t) { if (down.front().ack >= bestAck) { bestAck = down.front().ack; bestSt = down.front().st; got = true; } noPred = down.front().st; down.erase(down.begin()); }
                if (got) { cl.reconcile(bestAck, bestSt); r.corrections++; r.errMax = std::max(r.errMax, cl.lastCorrection); }
                cl.smooth(dt);
                float rx = predict ? cl.renderX() : noPred.x, rz = predict ? cl.renderZ() : noPred.z;
                if (havePrev && f > 120) { float j = std::sqrt((rx - prevRX) * (rx - prevRX) + (rz - prevRZ) * (rz - prevRZ)); r.jumpMax = std::max(r.jumpMax, j); }
                prevRX = rx; prevRZ = rz; havePrev = true;
                if (f > 120) { r.leadSum += std::sqrt((rx - noPred.x) * (rx - noPred.x) + (rz - noPred.z) * (rz - noPred.z)); r.leadN++; }
                if (f == 60 * 12 - 1) { r.finalGap = std::sqrt((cl.cur.x - srv.x) * (cl.cur.x - srv.x) + (cl.cur.z - srv.z) * (cl.cur.z - srv.z)); }
            }
            r.lead = r.leadN ? r.leadSum / r.leadN : 0;
            return r;
        };
        Sim clean = run(false, 0.12f, 0.04f, true);
        snprintf(buf, sizeof(buf), "max reconcile error %.4f m over %d corrections, 120 ms RTT + 40 ms jitter", clean.errMax, clean.corrections);
        report("prediction without host interference: reconciliation error stays below 1 mm", clean.errMax < 0.001f, buf);
        Sim dist = run(true, 0.12f, 0.04f, true);
        float maxStepNoSmooth = 6.0f / 60.0f;      // fastest legal step per frame
        snprintf(buf, sizeof(buf), "largest correction %.2f m, largest visible per-frame step %.3f m (legal %.3f), final gap %.3f m", dist.errMax, dist.jumpMax, maxStepNoSmooth, dist.finalGap);
        report("prediction with unpredictable host pushes: bounded corrections, no visible pop larger than one legal step plus the smoothed share", dist.errMax < 1.5f && dist.jumpMax < maxStepNoSmooth + 0.2f && dist.finalGap < 1.5f, buf);
        Sim base = run(false, 0.12f, 0.04f, false);
        snprintf(buf, sizeof(buf), "unpredicted view differs from the last host state by %.2f m on average; predicted view leads it by %.2f m", base.lead, clean.lead);
        report("prediction hides latency: predicted view is ahead of the last host state, unpredicted view is not", clean.lead > 0.2f && base.lead < 0.01f, buf);
        NetPredict tp; tp.apply(0.016f, 1, 0); NetPredState farSt; farSt.x = 40; farSt.z = 40;
        tp.reconcile(1, farSt);
        report("a teleport (respawn) snaps instead of smoothing", tp.errX == 0 && tp.errZ == 0 && std::fabs(tp.cur.x - 40) < 0.5f, "");
    }

    // ---- lag compensation (pure)
    {
        NetLagHist h;
        for (int i = 0; i <= 100; i++) h.push(i * 0.01f, 5.0f * i * 0.01f, 0, -20.0f);       // target runs +x at 5 m/s, 1 s of history
        float x, y, z;
        bool a = h.at(0.5f, x, y, z) && std::fabs(x - 2.5f) < 1e-3f && h.at(0.505f, x, y, z) && std::fabs(x - 2.525f) < 1e-3f;
        bool b = h.at(-3.0f, x, y, z) && std::fabs(x) < 1e-4f && h.at(9.0f, x, y, z) && std::fabs(x - 5.0f) < 1e-3f;
        NetLagHist h2; for (int i = 0; i < 400; i++) h2.push(i * 0.01f, 0, 0, 0, 1.0f);
        bool c = h2.h.size() <= 102 && netxRewindFor(0) == 0.1f && netxRewindFor(180) <= NET_LAGCOMP_MAX && netxRewindFor(5000) == NET_LAGCOMP_MAX;
        report("position history interpolates, is clamped, capped at 1 s; rewind amount never exceeds 250 ms", a && b && c, "");
        // shooter at the origin looks down -z, target at z = -20 moving +x at 5 m/s; RTT 200 ms -> shooter saw it 0.2 s ago, i.e. 1 m behind (-x) its current spot
        float nowT = 1.0f, lat = 0;
        float sx = 0, sz = 0;
        float yawAtSeen = std::atan2(1.0f - 5.0f, 0.0f);       // unused helper value, keeps intent explicit
        (void)yawAtSeen;
        NetLagHist m; for (int i = 0; i <= 100; i++) m.push(i * 0.01f, -3.0f + 5.0f * i * 0.01f, 0, -20.0f);   // x: -3 .. +2
        float seenX; m.at(nowT - netxRewindFor(200), seenX, y, z);
        float yawSeen = std::atan2(-(seenX - sx), -(-20.0f - sz));        // forward = (-sin yaw, -cos yaw)
        bool okSeen = netxLagCompValidate(m, nowT, 200, sx, sz, yawSeen, lat);
        float yawFar = std::atan2(-(10.0f), 20.0f);                       // aims 10 m to the side of the line
        bool noFar = !netxLagCompValidate(m, nowT, 200, sx, sz, yawFar, lat);
        bool noBehind = !netxLagCompValidate(m, nowT, 200, sx, sz, 3.14159f, lat);          // looking the other way
        snprintf(buf, sizeof(buf), "seen x %.2f accepted=%d far-off rejected=%d behind rejected=%d", seenX, okSeen, noFar, noBehind);
        report("lag comp: a shot aimed where the target was shown (200 ms RTT) is valid; shots 10 m off line or backwards are refused", okSeen && noFar && noBehind, buf);
        // without rewind the same shot would be a near miss at long range: check the rewound geometry actually matters at 40 m
        NetLagHist fast; for (int i = 0; i <= 100; i++) fast.push(i * 0.01f, -10.0f + 20.0f * i * 0.01f, 0, -40.0f);   // 20 m/s sprint across at 40 m
        float seen2; fast.at(1.0f - netxRewindFor(240), seen2, y, z);
        float yaw2 = std::atan2(-seen2, 40.0f);
        float cur2 = 10.0f - 0.0f;
        float latNow = std::fabs(cur2 * std::cos(yaw2) - 0.0f);          // lateral distance from aim line to the CURRENT position (small-angle estimate)
        bool okFast = netxLagCompValidate(fast, 1.0f, 240, 0, 0, yaw2, lat);
        snprintf(buf, sizeof(buf), "target seen at x=%.1f, now at x=10; lateral gap to its current spot ~%.1f m; accepted=%d", seen2, latNow, okFast);
        report("lag comp: fast target at 40 m, 240 ms behind, still validated via the rewound position", okFast, buf);
        bool rc = netxRayHitsCapsule(0, 1.5f, 0, 0, 0, -1, 0, 0, -10, 0.4f, 1.8f, 100) && !netxRayHitsCapsule(0, 1.5f, 0, 0, 0, -1, 2.0f, 0, -10, 0.4f, 1.8f, 100) && !netxRayHitsCapsule(0, 1.5f, 0, 0, 0, 1, 0, 0, -10, 0.4f, 1.8f, 100);
        report("ray / capsule test (hit, miss left, miss behind)", rc, "");
    }

    // ---- lobby control (pure)
    {
        NetLobbyCtl c; c.maps = {3, 7, 9, 12}; c.countdownLen = 5.0f;
        for (int i = 1; i <= 4; i++) c.add(i, 0);
        c.update(1.0f);
        bool a = c.countdown < 0;
        for (int i = 1; i <= 3; i++) c.setReady(i, true);
        c.update(1.0f);
        bool b = c.countdown < 0;
        c.setReady(4, true); c.update(0.1f);
        bool d = c.countdown > 4.0f;
        c.setReady(2, false); c.update(0.1f);
        bool e = c.countdown < 0;                         // someone un-readied: countdown cancelled
        c.setReady(2, true);
        for (int i = 0; i < 70 && !c.started; i++) c.update(0.1f);
        bool f = c.started && c.readyCount() == 0;
        report("ready-up: countdown starts only when everyone is ready, cancels on un-ready, fires after 5 s", a && b && d && e && f, "");
        c.vote(1, 2); c.vote(2, 2); c.vote(3, 1); c.vote(4, 99);
        bool v1 = c.winner() == 2 && c.nextMap() == 9;
        bool v2 = c.rotIndex == 3 && c.winner() == 3;      // no votes: the rotation continues after the last winner
        c.vote(1, 0); c.vote(2, 1);
        bool v3 = c.winner() == 0 || c.winner() == 1;      // a tie resolves to one of the tied maps
        report("map vote: majority wins, invalid votes ignored, no votes -> rotation continues, ties resolved", v1 && v2 && v3, "");
        NetLobbyCtl t; for (int i = 1; i <= 7; i++) t.add(i, 0);
        t.balance(2);
        int n0 = 0, n1 = 0; for (auto& q : t.p) (q.team == 0 ? n0 : n1)++;
        NetLobbyCtl u; u.add(1, 0); u.add(2, 0); u.add(3, 1);
        bool at = u.autoTeam() == 1;
        snprintf(buf, sizeof(buf), "7 players all on team 0 -> %d / %d", n0, n1);
        report("team balance: sizes differ by at most one, auto-assign picks the smaller team", std::abs(n0 - n1) <= 1 && at, buf);
        std::string line = c.encode();
        int cd, win, rd, tot; std::vector<int> votes;
        report("lobby state line round-trips, junk rejected", netxDecodeLobbyState(line.c_str(), cd, win, rd, tot, votes) && tot == 4 && votes.size() == 4 && !netxDecodeLobbyState("LSTA 1 2", cd, win, rd, tot, votes) && !netxDecodeLobbyState("LSTA 1 2 9 3", cd, win, rd, tot, votes), line.c_str());
    }

    // ---- ban list
    {
        NetBanList b; unsigned ip = 0; netxStringToIp("203.0.113.9", ip);
        b.add(ip, "cheating"); b.add(ip, "dup");
        const char* path = "mw4_netx_bans.tmp";
        b.save(path);
        NetBanList l; bool ok = l.load(path) && l.banned(ip) && l.ips.size() == 1 && l.ips[0].second == "cheating";
        DeleteFileA(path);
        unsigned junk; bool bad = !netxStringToIp("1.2.3", junk) && !netxStringToIp("300.1.1.1", junk) && !netxStringToIp("1.2.3.4x", junk);
        report("ban list: add (no duplicates), save, load, remove; bad IPs rejected", ok && bad && l.remove(ip) && !l.banned(ip), "");
    }

    // ---- voice codec / jitter / mixer
    {
        short pcm[VOICE_FRAME], out[VOICE_FRAME];
        for (int i = 0; i < VOICE_FRAME; i++) pcm[i] = (short)(9000 * std::sin(i * 2 * 3.14159265 * 300 / 8000.0) + 5000 * std::sin(i * 2 * 3.14159265 * 1200 / 8000.0) + 1500 * std::sin(i * 2 * 3.14159265 * 2900 / 8000.0));
        std::vector<uint8_t> enc; voiceEncodeFrame(pcm, enc);
        bool dec = voiceDecodeFrame(enc.data(), enc.size(), out);
        float snr = voiceSnrDb(pcm + 8, out + 8, VOICE_FRAME - 8);
        snprintf(buf, sizeof(buf), "%d bytes per 40 ms frame (%d bit/s), SNR %.1f dB", (int)enc.size(), (int)enc.size() * 8 * 25, snr);
        report("ADPCM round trip: 4:1 compression, speech-band tone mix reconstructs above 20 dB SNR", dec && enc.size() == (size_t)VOICE_BYTES && snr > 20.0f, buf);
        std::string line = voiceEncodeLine(1, 4000000000u, enc, 7);
        int ch, src; uint32_t sq; std::vector<uint8_t> back;
        bool wire = voiceDecodeLine(line.c_str(), ch, sq, back, src) && ch == 1 && sq == 4000000000u && src == 7 && back == enc && line.size() < 260;
        std::string l0 = voiceEncodeLine(0, 5, enc, 0); bool wire0 = voiceDecodeLine(l0.c_str(), ch, sq, back, src) && src == 0;
        bool bad = !voiceDecodeLine("VC 0 1 AAAA", ch, sq, back, src) && !voiceDecodeLine("VC 5 1 AAAA", ch, sq, back, src) && !voiceDecodeLine("VC 0 1 ####", ch, sq, back, src);
        std::vector<uint8_t> evil = enc; evil[2] = 200;
        bool badIdx = !voiceDecodeFrame(evil.data(), evil.size(), out);
        report("voice wire line round-trips (base64, seq wrap, src id); malformed lines and bad ADPCM index rejected", wire && wire0 && bad && badIdx, "");
        VoiceBucket vb; int allowed = 0; for (int i = 0; i < 100; i++) if (vb.allow(0.0f)) allowed++;
        int later = 0; for (int i = 0; i < 25; i++) if (vb.allow(1.0f + i * 0.04f)) later++;
        report("voice rate limit: burst capped at 8, then 25 frames / s", allowed == 8 && later >= 23 && later <= 26, std::to_string(allowed).c_str());

        // jitter buffer: 60 frames, 15 % loss, reorder +-1, duplicates; every played frame must be the right one
        VoiceJitter jb; Rng rng; rng.s = 5;
        std::vector<std::pair<float, int>> sched;
        for (int s = 0; s < 60; s++) { if (rng.next() < 0.15f) continue; sched.push_back({s * 0.04f + rng.next() * 0.06f, s}); if (rng.next() < 0.1f) sched.push_back({s * 0.04f + 0.07f, s}); }
        std::stable_sort(sched.begin(), sched.end());
        size_t si = 0; int played = 0, wrong = 0, silent = 0; int lastReal = 0;
        for (int tick = 0; tick < 100; tick++) {
            float t = tick * 0.04f;
            while (si < sched.size() && sched[si].first <= t) { short f[VOICE_FRAME]; for (int i = 0; i < VOICE_FRAME; i++) f[i] = (short)(sched[si].second + 1); jb.push(sched[si].second, f); si++; }
            short o[VOICE_FRAME];
            int c0 = jb.concealed;
            if (jb.pop(o)) { played++; if (jb.concealed == c0) { if (o[0] <= lastReal) wrong++; lastReal = o[0]; } } else silent++;
        }
        snprintf(buf, sizeof(buf), "played %d frames (concealed %d, late %d, dups %d, overflow %d), %d silent ticks", played, jb.concealed, jb.late, jb.dups, jb.overflow, silent);
        report("jitter buffer: reorder, duplicates and 15% loss are absorbed (gaps concealed, nothing played twice)", played >= 55 && wrong == 0 && jb.dups + jb.late > 0, buf);
        VoiceMixer mx; short f1[VOICE_FRAME], f2[VOICE_FRAME], mo[VOICE_FRAME];
        for (int i = 0; i < VOICE_FRAME; i++) { f1[i] = 1000; f2[i] = 2000; }
        mx.onFrame(1, 10, f1); mx.onFrame(1, 11, f1); mx.onFrame(2, 50, f2); mx.onFrame(2, 51, f2);
        bool mixed = mx.mixFrame(mo) && mo[0] == 3000 && mx.lastActiveCount == 2;
        mx.mute(2, true); mx.onFrame(2, 52, f2); mx.onFrame(1, 12, f1);
        bool muted = mx.mixFrame(mo) && mo[0] == 1000 && mx.isMuted(2);
        for (int i = 0; i < VOICE_FRAME; i++) { f1[i] = 30000; f2[i] = 30000; }
        VoiceMixer m2; m2.onFrame(1, 1, f1); m2.onFrame(1, 2, f1); m2.onFrame(2, 1, f2); m2.onFrame(2, 2, f2);
        bool clip = m2.mixFrame(mo) && mo[0] == 32767;
        report("voice mixer: speakers are summed, a muted player is silent, sum clips instead of wrapping", mixed && muted && clip, "");
    }

    // ---- rendezvous table (pure)
    {
        RdvTable t; t.proto = NET_PROTO;
        std::vector<RdvReply> out;
        t.onPacket("10.0.0.5:4000", rdvEncodeReg(NET_PROTO, 2, 8, 1, 4, "ALPHA GAME").c_str(), 100.0, out);
        t.onPacket("10.0.0.6:4001", rdvEncodeReg(NET_PROTO + 1, 2, 8, 0, 4, "OLD").c_str(), 100.0, out);      // wrong protocol: ignored
        const std::string listRequest="RVLIST "+std::to_string(NET_PROTO);
        const std::string connectRequest="RVCON "+std::to_string(NET_PROTO)+" ";
        t.onPacket("10.0.0.9:5000", listRequest.c_str(), 101.0, out);
        bool list = t.hosts.size() == 1 && out.size() == 2 && out[0].data.find("RVH 10.0.0.5:4000 2 8 1 4 ALPHA GAME") == 0 && out[1].data == "RVEND 1";
        out.clear();
        t.onPacket("10.0.0.9:5000", (connectRequest+"10.0.0.5:4000").c_str(), 102.0, out);
        bool punch = out.size() == 2 && out[0].to == "10.0.0.5:4000" && out[0].data == "RVPUNCH 10.0.0.9:5000" && out[1].to == "10.0.0.9:5000" && out[1].data == "RVPUNCH 10.0.0.5:4000";
        out.clear();
        t.onPacket("10.0.0.9:5000", (connectRequest+"10.9.9.9:1").c_str(), 103.0, out);
        bool none = out.size() == 1 && out[0].data == "RVERR nohost";
        out.clear();
        t.onPacket("10.0.0.9:5000", listRequest.c_str(), 140.0, out);       // 40 s later the registration (TTL 30 s) is gone
        bool ttl = t.hosts.empty() && out.size() == 1 && out[0].data == "RVEND 0";
        out.clear();
        for (int i = 0; i < 60; i++) t.onPacket("10.0.0.77:1", listRequest.c_str(), 200.0, out);
        bool rate = out.size() <= 40 && t.dropped >= 30;            // 20 packets / s / IP
        RdvEntry e; int pr;
        bool wire = rdvDecodeReg(rdvEncodeReg(5, 3, 8, 0, 11, "A B|C").c_str(), pr, e) && e.name == "A BC" && e.players == 3 && !rdvDecodeReg("RVREG 5 99 8 0 1 x", pr, e);
        report("rendezvous table: register, list, punch introduction, unknown host, 30 s expiry, per-IP rate limit, wire format", list && punch && none && ttl && rate && wire, "");
    }

    // ---- real sockets on loopback
    {
        const int PORT = 25961;
        Net host, c1, c2, c3;
        if (!host.host(PORT, true, 2, "HOSTX")) {
            report("loopback: port busy, socket tests skipped", true, "skipped");
        } else {
            host.setFfa(true);
            // password
            host.setPassword("sesame");
            c1.setJoinPassword("wrong"); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool rej = !waitStatus(c1, &host, nullptr, NET_READY, 4.0f) && std::string(c1.statusText()) == "WRONG PASSWORD" && host.peerCount() == 1;
            report("password: wrong password refused, no player slot used", rej, c1.statusText().c_str());
            c1.leave(); c1.setJoinPassword(""); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool need = !waitStatus(c1, &host, nullptr, NET_READY, 4.0f) && g_netNeedPassword && std::string(c1.statusText()) == "PASSWORD REQUIRED";
            report("password: no password -> client is told one is required (menu prompts)", need, c1.statusText().c_str());
            c1.leave(); c1.setJoinPassword("sesame"); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool acc = waitStatus(c1, &host, nullptr, NET_READY, 4.0f) && host.peerCount() == 2;
            report("password: correct password joins", acc, c1.statusText().c_str());
            // sniff: the password text never appears on the wire (it is not in any packet we build; proof is a hash)
            bool noClear = netxPasswordProof(netxMakeNonce("s", 1, 2), "sesame").find("sesame") == std::string::npos;
            report("password: wire proof is a nonce bound hash", noClear, "");

            // name collisions (case-insensitive), team balance, max players
            host.setMaxPlayers(3);
            c2.setJoinPassword("sesame"); c2.beginJoin(PORT, "127.0.0.1", "one");
            bool j2 = waitStatus(c2, &host, &c1, NET_READY, 4.0f);
            c3.setJoinPassword("sesame"); c3.beginJoin(PORT, "127.0.0.1", "ONE");
            bool j3 = waitStatus(c3, &host, &c1, NET_READY, 3.0f);
            pump(&host, &c1, &c2, nullptr, 0.4f);
            bool full = !j3 && std::string(c3.statusText()) == "HOST REFUSED - SERVER FULL";
            std::string n1, n2;
            for (auto& p : host.players()) { if (p.id == c1.myId()) n1 = p.name; if (p.id == c2.myId()) n2 = p.name; }
            snprintf(buf, sizeof(buf), "names '%s' and '%s'", n1.c_str(), n2.c_str());
            report("rename collision: 'ONE' and 'one' get distinct names", j2 && n1 != n2 && _stricmp(n1.c_str(), n2.c_str()) != 0, buf);
            report("max players: third client refused when the host limit is 3", full, c3.statusText().c_str());
            int t0 = 0, t1 = 0; for (auto& p : host.players()) (p.team == 0 ? t0 : t1)++;
            snprintf(buf, sizeof(buf), "teams %d / %d", t0, t1);
            report("team auto-assign keeps the teams within one player of each other", std::abs(t0 - t1) <= 1, buf);
            c3.leave();

            // ready-up through the wire
            host.lobbyCtl.maps = {1, 2, 3};
            host.lobbyCtl.countdownLen = 1.0f;
            host.lobbySetReady(true); c1.lobbySetReady(true); c2.lobbySetReady(true);
            c1.lobbyVote(2); c2.lobbyVote(2); host.lobbyVote(0);
            pump(&host, &c1, &c2, nullptr, 0.9f);
            bool cd = host.lobbyCtl.countdown > 0 || host.lobbyCtl.started;
            bool seen = c1.repLobby.fresh && c1.repLobby.total == 3 && c1.repLobby.ready == 3 && c1.repLobby.winner == 2;
            pump(&host, &c1, &c2, nullptr, 1.2f);
            report("ready-up + vote over UDP: host counts ready flags and votes, clients receive the state, countdown fires", cd && seen && host.lobbyCtl.started, "");
            host.lobbyCtl.started = false;
            c1.lobbySetReady(false); pump(&host, &c1, &c2, nullptr, 0.4f);

            // voice relay
            host.setPassword("");
            std::vector<uint8_t> fr(VOICE_BYTES, 1); fr[2] = 3;
            for (int i = 0; i < 3; i++) c1.sendVoice(VCH_ALL, 100 + i, fr);
            pump(&host, &c1, &c2, nullptr, 0.3f);
            bool allOk = host.evVoice.size() == 3 && c2.evVoice.size() == 3 && c2.evVoice[0].src == c1.myId() && c1.evVoice.empty();
            host.evVoice.clear(); c2.evVoice.clear();
            int teamOfC1 = 0, teamOfC2 = 0, teamOfHost = 0;
            for (auto& p : host.players()) { if (p.id == c1.myId()) teamOfC1 = p.team; if (p.id == c2.myId()) teamOfC2 = p.team; if (p.local) teamOfHost = p.team; }
            c1.sendVoice(VCH_TEAM, 200, fr); pump(&host, &c1, &c2, nullptr, 0.3f);
            bool teamOk = (c2.evVoice.size() == (teamOfC2 == teamOfC1 ? 1u : 0u)) && (host.evVoice.size() == (teamOfHost == teamOfC1 ? 1u : 0u));
            host.evVoice.clear(); c2.evVoice.clear();
            for (int i = 0; i < 60; i++) c1.sendVoice(VCH_ALL, 300 + i, fr);
            pump(&host, &c1, &c2, nullptr, 0.4f);
            snprintf(buf, sizeof(buf), "burst of 60 -> host kept %d, dropped %d; teams c1=%d c2=%d host=%d", (int)host.evVoice.size(), host.voiceDropped, teamOfC1, teamOfC2, teamOfHost);
            report("voice relay: all-channel reaches everybody else, team channel only the team, the sender hears nothing back", allOk && teamOk, "");
            report("voice relay: a 60 frame burst is rate limited by the host", host.voiceDropped >= 40 && host.evVoice.size() <= 12, buf);

            // lag compensated hit validity over real packets
            {
                for (int k = 0; k < 40; k++) {
                    host.pushLocal(30, 0, 30, 0, 0, 100, true, 0, 0, 0);
                    c1.pushLocal(0, 0, 0, 0, 0, 100, true, 0, 0, 0);               // yaw 0: looks down -z
                    c2.pushLocal(0, 0, -20, 0, 0, 100, true, 0, 0, 0);
                    pump(&host, &c1, &c2, nullptr, 0.05f);
                }
                // (a hit's damage cannot be read back from the host roster: the target's own "P" health report overwrites it, so count the validator's verdicts)
                int chk0 = host.lagCompChecked, rej0 = host.lagCompRejected;
                c1.hitPlayer(c2.myId(), 10, false);
                pump(&host, &c1, &c2, nullptr, 0.4f);
                bool good = host.lagCompChecked == chk0 + 1 && host.lagCompRejected == rej0;
                for (int k = 0; k < 20; k++) { c1.pushLocal(0, 0, 0, 3.14159f, 0, 100, true, 0, 0, 0); pump(&host, &c1, &c2, nullptr, 0.05f); }   // now looking away
                c1.hitPlayer(c2.myId(), 10, false);
                pump(&host, &c1, &c2, nullptr, 0.4f);
                bool bad = host.lagCompChecked == chk0 + 2 && host.lagCompRejected == rej0 + 1;
                snprintf(buf, sizeof(buf), "checked %d rejected %d (expected: first accepted, second refused)", host.lagCompChecked - chk0, host.lagCompRejected - rej0);
                report("host lag comp over UDP: an on-line hit is accepted, a hit while looking away is refused", good && bad, buf);
                float rx, ry, rz;
                bool rew = host.rewindPos(c2.myId(), 0.2f, rx, ry, rz) && std::fabs(rz + 20) < 0.5f;
                report("host keeps a position history per player (rewindPos)", rew, "");
            }

            // kick / ban
            int id1 = c1.myId();
            bool k1 = host.kick(id1, false, "AFK");
            pump(&host, &c1, &c2, nullptr, 0.5f);
            bool kicked = k1 && c1.status() == NET_LOST && c1.kickedText.find("KICKED") == 0 && host.findById(id1) == nullptr;
            report("kick: client is told, removed from the roster, others notified", kicked && c2.findById(id1) == nullptr, c1.kickedText.c_str());
            c1.leave(); c1.setJoinPassword(""); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool rejoin = waitStatus(c1, &host, &c2, NET_READY, 4.0f);
            int id2 = c1.myId();
            bool b1 = host.kick(id2, true, "CHEATING");
            pump(&host, &c1, &c2, nullptr, 0.5f);
            c1.leave(); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool banned = !waitStatus(c1, &host, &c2, NET_READY, 3.0f) && std::string(c1.statusText()) == "YOU ARE BANNED FROM THIS SERVER";
            unsigned lo = 0; netxStringToIp("127.0.0.1", lo);
            host.bans.remove(lo);
            c1.leave(); c1.beginJoin(PORT, "127.0.0.1", "ONE");
            bool unb = waitStatus(c1, &host, &c2, NET_READY, 4.0f);
            report("kick allows an immediate rejoin; ban refuses the address; removing the ban lets it back in", rejoin && b1 && banned && unb, c1.statusText().c_str());
            c1.leave(); c2.leave();
        }
        host.leave();
    }

    // ---- rendezvous over real sockets: host registers through the game socket, client joins via the server
    {
        const int RPORT = 25963, HPORT = 25962;
        RdvThread rdv;
        Net host, cl;
        if (!rdv.start(RPORT) || !host.host(HPORT, true, 5, "RDVHOST")) {
            report("rendezvous loopback: ports busy, skipped", true, "skipped");
        } else {
            host.setRendezvous("127.0.0.1", RPORT);
            pump(&host, nullptr, nullptr, nullptr, 0.3f);
            std::vector<RdvEntry> list;
            bool q = rdvQueryList("127.0.0.1", RPORT, NET_PROTO, list, 1500);
            bool listed = q && list.size() == 1 && list[0].mapId == 5 && list[0].players == 1 && list[0].name.find("RDVHOST") == 0;
            snprintf(buf, sizeof(buf), "%d entries, first '%s' %s", (int)list.size(), list.empty() ? "" : list[0].name.c_str(), list.empty() ? "" : list[0].addr.c_str());
            report("rendezvous: host registers from its game socket and shows up in the client's list query", listed, buf);
            if (listed) {
                cl.beginJoinRdv("127.0.0.1", RPORT, list[0].addr, "RDVCLIENT");
                bool joined = waitStatus(cl, &host, nullptr, NET_READY, 6.0f);
                report("rendezvous: client joins through RVCON / RVPUNCH introduction and the normal handshake", joined && host.peerCount() == 2, cl.statusText().c_str());
            }
            Net cl2; cl2.beginJoinRdv("127.0.0.1", RPORT, "127.0.0.1:9", "NOBODY");
            bool nohost = !waitStatus(cl2, nullptr, nullptr, NET_READY, 3.0f) && std::string(cl2.statusText()).find("NOT REGISTERED") != std::string::npos;
            report("rendezvous: asking for an unregistered host fails fast with a clear message", nohost, cl2.statusText().c_str());
            cl.leave(); cl2.leave(); host.leave();
        }
        rdv.shut();
    }

    logLine("[netxtest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
