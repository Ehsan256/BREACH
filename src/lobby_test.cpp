// Headless lobby browser tests.   Breach.exe --lobbytest --mute   (also a suite of --alltests). Results as "[lobbytest] PASS/FAIL" lines in mw4.log.
#include "lobby.h"
#include "pvp.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

void logLine(const char* fmt, ...);

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[lobbytest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}
LobbyInfo sample(const char* name, const char* map, int mode, int players) {
    LobbyInfo i;
    i.name = name; i.mapName = map; i.mode = mode; i.diff = 2; i.state = LS_PLAYING; i.wave = 7; i.timeLeft = -1;
    i.scoreA = 12345; i.scoreB = 88; i.players = players; i.maxPlayers = 8; i.mapId = 3; i.flags = LF_JIP;
    for (int k = 0; k < players; k++) i.names.push_back(k == 0 ? "HOSTGUY" : "P" + std::to_string(k));
    return i;
}
}

int runLobbyTests() {
    s_pass = s_fail = 0;
    logLine("[lobbytest] ---- begin ----");
    char buf[200];

    // ---- codec
    {
        LobbyInfo a = sample("ALICE'S GAME", "DOCKYARD", LM_ZOMBIE, 3), b; unsigned tok = 0;
        std::string wire = lobbyEncodeInfo(a, 4000000000u);
        bool ok = lobbyDecodeInfo(wire.c_str(), b, tok) && tok == 4000000000u && b.name == a.name && b.mapName == a.mapName && b.mode == a.mode && b.diff == a.diff &&
                  b.state == a.state && b.wave == a.wave && b.scoreA == a.scoreA && b.scoreB == a.scoreB && b.players == 3 && b.maxPlayers == 8 && b.mapId == 3 &&
                  b.proto == NET_PROTO && b.flags == LF_JIP && b.names == a.names && b.timeLeft == -1;
        snprintf(buf, sizeof(buf), "%d bytes", (int)wire.size());
        report("info packet serializes and parses back field for field", ok, buf);
        report("info packet is small (<= LOBBY_MAX_BYTES)", wire.size() <= (size_t)LOBBY_MAX_BYTES, buf);
        LobbyInfo capped=sample(" | ", "NIGHT DEPOT", LM_INFECTION, 4);
        capped.maxPlayers=2;
        const auto cappedWire=lobbyEncodeInfo(capped,17);
        report("reducing the player cap or entering a blank name still advertises an Infection lobby",
            lobbyDecodeInfo(cappedWire.c_str(),b,tok) && b.name=="BREACH LOBBY" &&
            b.players==2 && b.names.size()==2 && b.mode==LM_INFECTION);

        LobbyInfo big = sample("X", "M", LM_TDM, 8);
        big.name = std::string(200, 'a') + "|bad|";
        big.mapName = std::string(100, 'm');
        for (auto& n : big.names) n = std::string(60, 'z') + "|\n";
        std::string w2 = lobbyEncodeInfo(big, 1);
        LobbyInfo c;
        bool ok2 = w2.size() <= (size_t)LOBBY_MAX_BYTES && lobbyDecodeInfo(w2.c_str(), c, tok) && c.name.size() <= 24 && c.name.find('|') == std::string::npos && c.players == 8;
        snprintf(buf, sizeof(buf), "%d bytes", (int)w2.size());
        report("oversized / hostile names are truncated and sanitized, packet stays under the cap", ok2, buf);

        LobbyInfo t = sample("TDM", "RAID", LM_DOM, 2); t.timeLeft = 301; t.state = LS_INTERMISSION; t.flags = LF_LOCKED;
        LobbyInfo t2;
        report("timed / locked flags round-trip", lobbyDecodeInfo(lobbyEncodeInfo(t, 9).c_str(), t2, tok) && t2.timeLeft == 301 && t2.state == LS_INTERMISSION && (t2.flags & LF_LOCKED) && t2.mode == LM_DOM);
        t.mode=LM_EVOLUTION;
        report("Evolution advertises as its own lobby mode",lobbyDecodeInfo(lobbyEncodeInfo(t,10).c_str(),t2,tok)&&t2.mode==LM_EVOLUTION&&!strcmp(LOBBY_MODE_NAMES[t2.mode],"EVOLUTION"));
        t.mode=LM_HUNT;t.mapId=22;t.mapName="BLACKWATER";
        report("Hunt advertises distinctly on its authored campaign map",lobbyDecodeInfo(lobbyEncodeInfo(t,11).c_str(),t2,tok)&&t2.mode==LM_HUNT&&t2.mapId==22&&!strcmp(LOBBY_MODE_NAMES[t2.mode],"HUNT"));
        t.mode=lobbyModeForPvp(PVP_JUGGERNAUT);t.name="RELAY";
        report("Juggernaut discovery retains its dedicated mode and readable name",lobbyDecodeInfo(lobbyEncodeInfo(t,12).c_str(),t2,tok)&&t2.mode==LM_JUGGERNAUT&&!strcmp(LOBBY_MODE_NAMES[t2.mode],"JUGGERNAUT RELAY"));
        report("relay and role-assigned lobbies suppress manual team controls",!lobbyUsesTeams(LM_JUGGERNAUT)&&!lobbyUsesTeams(LM_FFA)&&!lobbyUsesTeams(LM_EVOLUTION)&&!lobbyUsesTeams(LM_HUNT)&&lobbyUsesTeams(LM_WW2)&&lobbyUsesTeams(LM_CASTEL)&&lobbyUsesTeams(LM_TDM));
        report("appending relay preserves established lobby wire identifiers",LM_HUNT==12&&LM_JUGGERNAUT==13&&lobbyModeForPvp(PVP_EVOLUTION)==LM_EVOLUTION&&lobbyModeForPvp(PVP_HUNT)==LM_HUNT&&lobbyModeForPvp(PVP_DOM)==LM_DOM);
        t.mode=lobbyModeForPvp(PVP_ROCKET_RIOT);t.name="RIOT";t.mapId=28;t.mapName="BLAST FOUNDRY";
        report("Rocket Riot lobby round-trips its dedicated mode without manual teams",lobbyDecodeInfo(lobbyEncodeInfo(t,13).c_str(),t2,tok)&&t2.mode==LM_ROCKET_RIOT&&LM_ROCKET_RIOT==14&&!lobbyUsesTeams(t2.mode)&&!strcmp(LOBBY_MODE_NAMES[t2.mode],"ROCKET RIOT"));

        int p = 0; unsigned q = 0;
        report("query round-trips", lobbyDecodeQuery(lobbyEncodeQuery(77).c_str(), p, q) && p == NET_PROTO && q == 77);
        report("malformed queries rejected", !lobbyDecodeQuery("LQ", p, q) && !lobbyDecodeQuery("LQ x y", p, q) && !lobbyDecodeQuery("LQ 5 99999999999999", p, q) && !lobbyDecodeQuery("LX 5 1", p, q));
    }
    // ---- malformed input
    {
        LobbyInfo o; unsigned tok = 0;
        std::string good = lobbyEncodeInfo(sample("G", "M", LM_COOP, 2), 5);
        auto mk = [](int fmt, int proto, int flags, int mode, int diff, int state, int wave, int tl, int sa, int sb, int pl, int mx, int map, const char* tail) {
            char t[300];
            snprintf(t, sizeof(t), "LI 5 %d %d %d %d %d %d %d %d %d %d %d %d %d%s", fmt, proto, flags, mode, diff, state, wave, tl, sa, sb, pl, mx, map, tail);
            return std::string(t);
        };
        std::string okTail = "|M|N";
        std::vector<std::string> bad = {
            "", "LI", "LI ", "LI 5", "LI x 1 5 2 0 0 0 0 0 0 0 1 8 0|M|N", good.substr(0, 20), good.substr(0, 12),
            mk(9, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, okTail.c_str()),          // unknown format version
            mk(1, 5, 2, 99, 0, 0, 0, -1, 0, 0, 1, 8, 0, okTail.c_str()),         // mode out of range
            mk(1, 5, 2, 0, 0, 9, 0, -1, 0, 0, 1, 8, 0, okTail.c_str()),          // state out of range
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 9, 8, 0, okTail.c_str()),          // more players than slots
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, okTail.c_str()),          // zero slots
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, "|M"),                    // missing lobby name
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, "|M|"),                   // empty lobby name
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, " M N"),                  // no separators
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, "|M|N|A|B"),              // more names than players
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 3, 8, 0, "|M|N|AAAAAAAAAAAAAAAAAAAA"),   // name too long
            mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, "|M|N"),              // control char
            mk(1, 5, 2, 0, 0, 0, 0, -1, -5, 0, 1, 8, 0, okTail.c_str()),         // negative score
            mk(1, 5, 2, 0, 0, 0, 0, -9, 0, 0, 1, 8, 0, okTail.c_str()),          // time left below -1
            mk(1, 5, 2, 0, 0, 0, 10000, -1, 0, 0, 1, 8, 0, okTail.c_str()),      // absurd wave
            "LI 99999999999 1 5 2 0 0 0 0 -1 0 0 1 8 0|M|N",                    // token overflow
        };
        std::string okCase = mk(1, 5, 2, 0, 0, 0, 0, -1, 0, 0, 1, 8, 0, okTail.c_str());
        bool allRejected = true; int firstOk = -1;
        for (size_t k = 0; k < bad.size(); k++) if (lobbyDecodeInfo(bad[k].c_str(), o, tok)) { allRejected = false; firstOk = (int)k; }
        snprintf(buf, sizeof(buf), "%d cases, first accepted: %d", (int)bad.size(), firstOk);
        report("malformed / out-of-range / truncated info packets are rejected", allRejected, buf);
        std::string huge = good + std::string(600, 'A');
        report("packet over the size cap rejected", !lobbyDecodeInfo(huge.c_str(), o, tok));
        report("sanity: well-formed packets are accepted", lobbyDecodeInfo(good.c_str(), o, tok) && lobbyDecodeInfo(okCase.c_str(), o, tok));
        std::string ip; int port = 0;
        bool a = lobbyParseAddr("192.168.1.20", ip, port) && ip == "192.168.1.20" && port == 25900;
        bool b = lobbyParseAddr(" 10.0.0.5:26000 ", ip, port) && port == 26000;
        bool c = !lobbyParseAddr("", ip, port) && !lobbyParseAddr("1.2.3", ip, port) && !lobbyParseAddr("1.2.3.256", ip, port) && !lobbyParseAddr("1.2.3.4:", ip, port) &&
                 !lobbyParseAddr("1.2.3.4:99999", ip, port) && !lobbyParseAddr("a.b.c.d", ip, port) && !lobbyParseAddr("1.2.3.4.5", ip, port) && !lobbyParseAddr("1..3.4", ip, port);
        report("manual address parser: ip, ip:port, and bad input", a && b && c);
    }
    // ---- host list: two hosts, ordering, expiry, compatibility
    {
        LobbyList L;
        double t = 100;
        LobbyInfo h1 = sample("SLOW HOST", "DOCKYARD", LM_COOP, 2), h2 = sample("FAST HOST", "RAID", LM_TDM, 4);
        L.onInfo("192.168.1.10", 25900, h1, 85, t);
        L.onInfo("192.168.1.11", 25900, h2, 12, t);
        auto s = L.sorted(t);
        bool distinct = s.size() == 2 && s[0].info.name != s[1].info.name && s[0].info.mapName != s[1].info.mapName && s[0].info.mode != s[1].info.mode;
        report("two simulated hosts are both listed with distinct data", distinct);
        report("sorted by ping (lowest first)", s.size() == 2 && s[0].info.name == "FAST HOST" && s[0].ping == 12 && s[1].ping == 85);

        L.onInfo("192.168.1.12", 25900, sample("NOPING", "M", LM_COOP, 1), -1, t);
        s = L.sorted(t);
        report("unknown ping sorts last", s.size() == 3 && s[2].info.name == "NOPING");

        L.onInfo("192.168.1.10", 25900, h1, 25, t + 1);   // smoothing: (85 + 25) / 2 = 55
        s = L.sorted(t + 1);
        report("ping is smoothed across refreshes and the entry updates in place", s.size() == 3 && s[1].info.name == "SLOW HOST" && s[1].ping == 55);

        // stale expiry: hosts 11 and 12 stop answering
        L.onInfo("192.168.1.10", 25900, h1, 20, t + 3);
        int dropped = L.expire(t + 1 + LOBBY_STALE + 0.1);
        s = L.sorted(t + 5);
        snprintf(buf, sizeof(buf), "dropped %d, left %d", dropped, (int)s.size());
        report("stale hosts drop after ~3.5 s, a live one stays", dropped == 2 && s.size() == 1 && s[0].info.name == "SLOW HOST", buf);
        L.expire(t + 3 + LOBBY_STALE + 0.1);
        report("everything expires once all hosts stop answering", L.hosts.empty());

        // protocol mismatch
        LobbyList M;
        LobbyInfo old = sample("OLD PROTO", "M", LM_COOP, 1); old.proto = NET_PROTO - 1;
        M.onInfo("10.0.0.2", 25900, old, 5, 0);
        M.onInfo("10.0.0.3", 25900, sample("OK PROTO", "M", LM_COOP, 1), 90, 0);
        auto ms = M.sorted(0);
        std::string why;
        bool flagged = ms.size() == 2 && !lobbyJoinable(ms[1], &why) && why.find("PROTOCOL") != std::string::npos && why.find("UPDATE") != std::string::npos;
        report("incompatible NET_PROTO is flagged with an explanation and sorted after compatible hosts (even with a better ping)", flagged && ms[0].info.name == "OK PROTO" && lobbyJoinable(ms[0]), why.c_str());

        LobbyInfo full = sample("FULL", "M", LM_COOP, 8), lock = sample("LOCK", "M", LM_COOP, 2); lock.flags = LF_LOCKED;
        LobbyHost hf, hl; hf.haveInfo = hl.haveInfo = true; hf.info = full; hl.info = lock;
        std::string w1, w2;
        report("full lobbies are not joinable and say why; locked ones are joinable (the join asks for the password)", !lobbyJoinable(hf, &w1) && w1 == "LOBBY FULL" && lobbyJoinable(hl, &w2));

        // older build: answers only the old OFFER
        LobbyList O;
        O.onLegacy("10.0.0.9", 25900, 10.0);
        bool hidden = O.sorted(10.2).empty();
        auto os = O.sorted(10.0 + LOBBY_LEGACY_DELAY + 0.1);
        report("an OFFER-only (older build) host appears after a grace period, greyed out and not joinable",
               hidden && os.size() == 1 && !os[0].haveInfo && !lobbyJoinable(os[0], &why) && why.find("OLDER") != std::string::npos);
        O.onInfo("10.0.0.9", 25900, sample("UPGRADED", "M", LM_COOP, 1), 4, 11.0);
        report("an info packet upgrades a legacy entry in place", O.hosts.size() == 1 && O.hosts[0].haveInfo);

        // same-PC host seen on loopback and on its LAN address is shown once
        LobbyList D;
        D.onInfo("127.0.0.1", 25900, sample("MINE", "RAID", LM_COOP, 1), 0, 0);
        D.onInfo("192.168.1.5", 25900, sample("MINE", "RAID", LM_COOP, 1), 1, 0);
        D.onInfo("127.0.0.1", 26000, sample("OTHER", "RAID", LM_COOP, 1), 0, 0);
        report("a host reachable via loopback and LAN address is folded to one row (different hosts are kept)", D.sorted(0).size() == 2);
        D.onInfo("192.168.1.6",25900,sample("MINE","RAID",LM_COOP,1),1,0);
        report("different LAN hosts with identical lobby names and rosters remain visible",D.sorted(0).size()==3);
    }
    // ---- real UDP: a Net host answers the browser's broadcast / loopback probe on a non-default test port
    {
        const int PORT = 25937;
        Net host;
        if (!host.host(PORT, false, 3, "LOBBYTESTER")) {
            report("loopback discovery: host started on test port", false, "bind failed");
        } else {
            LobbyInfo hi = sample("TESTER'S GAME", "NIGHT DEPOT", LM_INFECTION, 1);
            hi.names = { "LOBBYTESTER" };
            host.setLobbyBody(lobbyEncodeBody(hi));
            LobbyBrowser br;
            report("loopback discovery: browser socket opens", br.open(PORT));
            double t0 = lobbyClock();
            bool found = false;
            while (lobbyClock() - t0 < 3.0 && !found) {
                host.update(0);
                br.update(lobbyClock());
                Sleep(5);
                for (auto& h : br.list.hosts) if (h.haveInfo && h.info.name == "TESTER'S GAME") found = true;
            }
            auto s = br.list.sorted(lobbyClock());
            bool ok = found && !s.empty() && s[0].info.mapName == "NIGHT DEPOT" && s[0].info.mode == LM_INFECTION && s[0].port == PORT && s[0].ping >= 0 && s[0].ping < 500;
            snprintf(buf, sizeof(buf), "%d row(s), ping %d ms, %d probe(s)", (int)s.size(), s.empty() ? -1 : s[0].ping, br.sent());
            report("LAN discovery: Infection host info and a measured ping arrive over UDP",ok,buf);
            br.refreshNow();
            report("refresh keeps the Infection host visible while rechecking active adapters",ok && !br.list.sorted(lobbyClock()).empty());
            if (ok) {
                Net joiner;
                joiner.beginJoin(s[0].port,s[0].ip.c_str(),"JOINER");
                const double deadline=lobbyClock()+3.0;
                while (lobbyClock()<deadline && joiner.status()==NET_SEARCHING) {
                    host.update(0);
                    joiner.update(0);
                    Sleep(5);
                }
                report("the discovered Infection row connects using its advertised address",joiner.status()==NET_READY && host.peerCount()==2);
                joiner.leave();
            }

            // host stops: the entry must expire
            host.leave();
            double t1 = lobbyClock();
            while (lobbyClock() - t1 < LOBBY_STALE + 1.5 && !br.list.hosts.empty()) { br.update(lobbyClock()); Sleep(10); }
            report("loopback discovery: a host that went away drops out of the list", br.list.hosts.empty());
            br.close();
        }
        host.leave();
    }

    s_fail+=runTeamSelectionTests();
    logLine("[lobbytest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
