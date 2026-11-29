#pragma once
// LAN lobby browser: what a host advertises ("LI" info packet), the client side list of discovered hosts and the UDP probe that fills it.
// The join menu (lobby.cpp, Game::lobbyFrame / lobbyDraw) shows the list; nothing here ever joins by itself.
//
// Wire (all single datagrams, ASCII, <= LOBBY_MAX_BYTES):
//   client -> host (broadcast / unicast):  "LQ <proto> <token>"                       (token echoed back = ping measurement)
//   host -> client:                        "LI <token> <fmt> <proto> <flags> <mode> <diff> <state> <wave> <timeLeft> <scoreA> <scoreB>
//                                           <players> <max> <mapId>|<mapName>|<lobbyName>|<player1>|<player2>..."
// A host of another build answers the old "DISC" probe with "OFFER" only: it is listed greyed out as an older build.
#include "net.h"
#include <string>
#include <vector>

static const int   LOBBY_FMT = 1;                 // info packet layout version; unknown versions are ignored
static const int   LOBBY_MAX_BYTES = 480;         // hard cap on an info packet (encode truncates names, decode rejects longer)
static const int   LOBBY_MAX_PLAYERS = 16;
static const int   LOBBY_PORT = 25900;
static const float LOBBY_REFRESH = 1.0f;          // seconds between probes
static const float LOBBY_STALE = 3.5f;            // a host silent this long drops out of the list
static const float LOBBY_LEGACY_DELAY = 1.5f;     // an OFFER-only host is shown as "older build" after this long without an info packet

enum LobbyMode  { LM_ZOMBIE = 0, LM_COOP, LM_TDM, LM_FFA, LM_DOM, LM_SND, LM_KC, LM_HP, LM_EXTRACTION, LM_EVOLUTION, LM_WW2, LM_CASTEL, LM_HUNT, LM_JUGGERNAUT, LM_ROCKET_RIOT, LM_KNOCKOUT, LM_CHRISTMAS, LM_INFECTION, LM_COUNT };
enum LobbyState { LS_LOBBY = 0, LS_PLAYING, LS_INTERMISSION, LS_OVER, LS_COUNT };
enum LobbyFlag  { LF_LOCKED = 1, LF_JIP = 2 };    // password protected / joining a running match is allowed
extern const char* const LOBBY_MODE_NAMES[LM_COUNT];
int lobbyModeForPvp(int mode);
bool lobbyUsesTeams(int mode);

struct LobbyInfo {
    int proto = NET_PROTO, flags = LF_JIP, mode = LM_ZOMBIE, diff = 0, state = LS_LOBBY, wave = 0;
    int timeLeft = -1;                 // seconds left in a timed match, -1 = none
    int scoreA = 0, scoreB = 0;        // zombie / co-op: score + kills; team modes: team 0 / team 1 score
    int players = 0, maxPlayers = 8, mapId = 0;
    std::string mapName, name;
    std::vector<std::string> names;    // connected players (host first)
};

std::string lobbyCleanText(const std::string& s, size_t maxLen);                    // printable ASCII, no '|', upper case, trimmed
std::string lobbyEncodeBody(const LobbyInfo& i);                                     // everything after "LI <token> "
std::string lobbyEncodeInfo(const LobbyInfo& i, unsigned token);                     // full "LI ..." datagram
bool lobbyDecodeInfo(const char* line, LobbyInfo& out, unsigned& token);             // false = malformed / unknown version / over the size cap
std::string lobbyEncodeQuery(unsigned token);
bool lobbyDecodeQuery(const char* line, int& proto, unsigned& token);
bool lobbyParseAddr(const std::string& text, std::string& ip, int& port);            // "a.b.c.d[:port]"
std::string lobbyDefaultName(const std::string& player);                             // "<NAME>'S GAME"

struct LobbyHost {
    std::string ip;
    int port = LOBBY_PORT;
    LobbyInfo info;
    bool haveInfo = false;             // false = only answered the old discovery probe (older build)
    int ping = -1;                     // measured round trip, ms (smoothed), -1 unknown
    double firstSeen = 0, lastSeen = 0;
    std::string key() const { return ip + ":" + std::to_string(port); }
};
bool lobbyJoinable(const LobbyHost& h, std::string* why = nullptr);                  // protocol match, not full, not locked; `why` explains a refusal

struct LobbyList {
    std::vector<LobbyHost> hosts;
    void onInfo(const std::string& ip, int port, const LobbyInfo& info, int rttMs, double now);
    void onLegacy(const std::string& ip, int port, double now);
    int expire(double now, float stale = LOBBY_STALE);                               // returns how many were dropped
    std::vector<LobbyHost> sorted(double now) const;                                 // by ping (unknown last), joinable before refused, loopback duplicates folded
    void clear() { hosts.clear(); }
};

double lobbyClock();                                                                 // monotonic seconds

// Probe socket: broadcasts "LQ" (+ the old "DISC") every LOBBY_REFRESH seconds to every adapter's broadcast address and 127.0.0.1.
class LobbyBrowser {
public:
    LobbyList list;
    bool open(int port = LOBBY_PORT);
    void close();
    bool isOpen() const { return m_sock != INVALID_SOCKET; }
    void update(double now);
    void refreshNow() { list.clear(); m_next = 0; }
    int port() const { return m_port; }
    int sent() const { return m_seq; }
private:
    SOCKET m_sock = INVALID_SOCKET;
    int m_port = LOBBY_PORT;
    double m_next = 0;
    unsigned m_seq = 0;
    unsigned m_tok[16] = {};
    double m_at[16] = {};
    std::vector<sockaddr_in> m_targets;
};

int runLobbyTests();   // headless: Breach.exe --lobbytest --mute (also a suite of --alltests); logs [lobbytest] lines, returns failures
