// In-game glue for the network extras: voice chat (push-to-talk, mixing, playback), map-change rejoin, map vote keys.
// Called once per frame from Game::netHandleEvents (game_net.cpp).
//   K (hold, rebindable) push-to-talk, F8 toggles the channel ALL / TEAM, F9 mutes / unmutes the player who spoke last, NumPad 1..9 vote for a map while a vote is open.
//   T belongs to the thermal toggle; voice uses its own action binding.
#include "game.h"
#include "voice.h"

void logLine(const char* fmt, ...);

namespace {
VoiceCapture s_cap;
VoiceMixer s_mix;
uint32_t s_seq = 0;
int s_ch = VCH_ALL;
float s_acc = 0;
int s_lastSpeaker = 0;
int s_rejoinPort = 0;
}

bool netxVoiceTalking() { return s_cap.active(); }
int netxVoiceChannel() { return s_ch; }

void netxGamePump(Game& g) {
    Net& net = g.net;
    serverConsolePump(g);
    if (!net.active() || net.status() != NET_READY) { if (s_cap.active()) s_cap.stop(); return; }

    // ---- map change announced by the host (dedicated server rotation): the host rebuilds its socket ~2 s after the "NM", so wait 3 s, then rejoin it
    //      (the menu loop finishes the join and deploys the new map). Rejoining at once would just reconnect to the dying session.
    static float s_rj = -1; static std::string s_rjIp; static unsigned s_rjGen = 0;
    if (s_rj >= 0 && s_rjGen != net.generation) s_rj = -1;   // that session was left: do not pull the player back out of the next one
    if (net.evNextMap >= 0 && net.role() == NET_CLIENT) {
        s_rjIp = net.hostAddrText(); s_rejoinPort = net.hostPort();
        logLine("net: host switches to map %d, rejoining %s:%d in 3 s", net.evNextMap, s_rjIp.c_str(), s_rejoinPort);
        net.evNextMap = -1; s_rj = 3.0f; s_rjGen = net.generation;
    }
    if (s_rj >= 0) {
        s_rj -= g.frameTime;
        if (s_rj <= 0) {
            s_rj = -1;
            net.leave();
            if (!s_rjIp.empty()) {
                g.joinIp = s_rjIp; g.netChoice = 2;
                net.beginJoin(s_rejoinPort, s_rjIp.c_str(), g.playerName);
                g.netAutoDeploy = true;
                g.state = ST_MENU;
                g.captureMouse(false);
            }
            return;
        }
    }

    // ---- push-to-talk
    if (g.pressed[VK_F8]) { s_ch ^= 1; logLine("voice: channel %s", s_ch == VCH_TEAM ? "TEAM" : "ALL"); }
    bool ptt = g.actDown(ACT_VOICE) && (g.state == ST_PLAY || (g.pvpOn()&&g.pvpm.over));
    if (ptt) {
        if (!s_cap.active() && !s_cap.start()) { static bool warned = false; if (!warned) { warned = true; logLine("voice: no microphone available"); } }
        short f[VOICE_FRAME]; std::vector<uint8_t> enc;
        int guard = 0;
        while (s_cap.active() && s_cap.poll(f) && guard++ < 4) { voiceEncodeFrame(f, enc); net.sendVoice(s_ch, s_seq++, enc); }
    } else if (s_cap.active()) s_cap.stop();

    // ---- receive / mute / mix / play
    for (auto& v : net.evVoice) {
        short pcm[VOICE_FRAME];
        if (!voiceDecodeFrame(v.frame.data(), v.frame.size(), pcm)) continue;
        s_lastSpeaker = v.src;
        s_mix.onFrame(v.src, v.seq, pcm);
    }
    net.evVoice.clear();
    if (g.pressed[VK_F9] && s_lastSpeaker) {
        s_mix.mute(s_lastSpeaker, !s_mix.isMuted(s_lastSpeaker));
        NetPlayer* p = net.findById(s_lastSpeaker);
        logLine("voice: %s %s", p ? p->name.c_str() : "player", s_mix.isMuted(s_lastSpeaker) ? "muted" : "unmuted");
    }
    s_acc += g.frameTime;
    if (s_acc > 0.2f) s_acc = 0.2f;
    while (s_acc >= 0.04f) {
        s_acc -= 0.04f;
        short out[VOICE_FRAME];
        if (s_mix.mixFrame(out) && !g.mute && g.audio.ready()) g.audio.pushVoiceChat(out, VOICE_FRAME);
    }

    // ---- map vote (NumPad 1..9) while the host runs a vote
    if (!(g.pvpOn()&&g.pvpm.over) && (net.repLobby.fresh || net.isHost())) {
        for (int k = 0; k < 9; k++) if (g.pressed[VK_NUMPAD1 + k]) { net.lobbyVote(k); logLine("vote: map slot %d", k + 1); }
    }
}
