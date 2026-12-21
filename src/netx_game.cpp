// In-game glue for the network extras: voice chat (push-to-talk, mixing, playback), map-change rejoin, map vote keys.
// Called once per frame from Game::netHandleEvents (game_net.cpp).
//   K (hold, rebindable) push-to-talk, F8 toggles the channel ALL / TEAM, F9 mutes / unmutes the player who spoke last, NumPad 1..9 vote for a map while a vote is open.
//   T belongs to the thermal toggle; voice uses its own action binding.
#include "game.h"
#include "voice.h"
#include "phase4.h"

void logLine(const char* fmt, ...);

namespace {
VoiceCapture s_cap;
VoiceMixer s_mix;
uint32_t s_seq = 0;
int s_ch = VCH_ALL;
float s_acc = 0;
int s_lastSpeaker = 0;
float s_speakerAt[64] = {};
bool s_mutesLoaded = false;
int s_rejoinPort = 0;
}

bool netxVoiceTalking() { return s_cap.active(); }
bool netxVoiceSpeaking(Game& g, int id) { return id > 0 && id < 64 && g.gameTime - s_speakerAt[id] < 0.35f; }
bool netxVoiceMuted(Game& g, const std::string& name) {
    p4::VoiceMutes m; m.decode(g_set.voiceMutes); return m.muted(name);
}
int netxVoiceChannel() { return s_ch; }

void netxGamePump(Game& g) {
    Net& net = g.net;
    serverConsolePump(g);
    if (!net.active() || net.status() != NET_READY) { if (s_cap.active()) s_cap.stop(); return; }

    // ---- map change announced by the host (dedicated server rotation): the host rebuilds its socket ~2 s after the "NM", so wait 3 s, then rejoin it
    //      (the menu loop finishes the join and deploys the new map). Rejoining at once would just reconnect to the dying session.
    static float s_rj = -1; static std::string s_rjIp;
    if (net.evNextMap >= 0 && net.role() == NET_CLIENT) {
        s_rjIp = net.hostAddrText(); s_rejoinPort = net.hostPort();
        logLine("net: host switches to map %d, rejoining %s:%d in 3 s", net.evNextMap, s_rjIp.c_str(), s_rejoinPort);
        net.evNextMap = -1; s_rj = 3.0f;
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
    if (!s_mutesLoaded) {   // Phase 4: persisted per-player mutes by name
        s_mutesLoaded = true;
        p4::VoiceMutes m; m.decode(g_set.voiceMutes);
        for (auto& p : net.players()) if (m.muted(p.name)) s_mix.mute(p.id, true);
    }
    for (auto& v : net.evVoice) {
        short pcm[VOICE_FRAME];
        if (!voiceDecodeFrame(v.frame.data(), v.frame.size(), pcm)) continue;
        s_lastSpeaker = v.src;
        if (v.src > 0 && v.src < 64) s_speakerAt[v.src] = (float)g.gameTime;
        NetPlayer* sp = net.findById(v.src);
        if (sp && netxVoiceMuted(g, sp->name)) continue;   // persisted mute
        s_mix.onFrame(v.src, v.seq, pcm);
    }
    net.evVoice.clear();
    if (g.pressed[VK_F9] && s_lastSpeaker) {
        s_mix.mute(s_lastSpeaker, !s_mix.isMuted(s_lastSpeaker));
        NetPlayer* p = net.findById(s_lastSpeaker);
        if (p) {   // Phase 4: persist by name across sessions
            p4::VoiceMutes m; m.decode(g_set.voiceMutes);
            if (m.muted(p->name) != s_mix.isMuted(s_lastSpeaker)) m.toggle(p->name);
            g_set.voiceMutes = m.encode(); g_setDirty = true;
            g.addFeed(std::string(s_mix.isMuted(s_lastSpeaker) ? "VOICE MUTED: " : "VOICE UNMUTED: ") + p->name,
                      Vec3(0.8f, 0.85f, 0.9f));
        }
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
