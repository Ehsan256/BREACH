// LAN lobby browser: info packet codec, host list, probe socket and the JOIN menu page. See lobby.h.
#include "game.h"
#include "lobby.h"
#include "menu_layout.h"
#include "test_net_lock.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

const char* const LOBBY_MODE_NAMES[LM_COUNT] = { "ZOMBIE CO-OP", "CO-OP", "TEAM DEATHMATCH", "FREE FOR ALL", "DOMINATION", "SEARCH & DESTROY", "KILL CONFIRMED", "HARDPOINT", "EXTRACTION", "EVOLUTION", "WORLD WAR 2", "CASTEL", "HUNT", "JUGGERNAUT RELAY", "ROCKET RIOT", "SHOTGUN KNOCKOUT", "CHRISTMAS NIGHTMARE", "INFECTION", "DEATH RACE" };

int lobbyModeForPvp(int mode) {
    // Removed modes (S&D/Castel/Train) have no lobby listing; LM_SND/LM_CASTEL stay as
    // tombstone wire ids so an old host's listing still decodes (proto mismatch blocks join).
    switch(mode) {
        case PVP_HVT:return LM_TDM;
        case PVP_DEATH_RACE:return LM_DEATH_RACE;
        case PVP_CHRISTMAS:return LM_CHRISTMAS;
        case PVP_INFECTION:return LM_INFECTION;
        case PVP_KNOCKOUT:return LM_KNOCKOUT;
        case PVP_ROCKET_RIOT:return LM_ROCKET_RIOT;
        case PVP_JUGGERNAUT:return LM_JUGGERNAUT;
        case PVP_HUNT:return LM_HUNT;
        case PVP_WW2:return LM_WW2;
        case PVP_EVOLUTION:return LM_EVOLUTION;
        case PVP_FFA:case PVP_KNIVES:return LM_FFA;
        case PVP_DOM:return LM_DOM;
        case PVP_KC:return LM_KC;
        case PVP_HP:return LM_HP;
        default:return LM_TDM;
    }
}
bool lobbyUsesTeams(int mode) {
    return mode==LM_DEATH_RACE||mode==LM_TDM||mode==LM_DOM||mode==LM_SND||mode==LM_KC||mode==LM_HP||mode==LM_WW2||mode==LM_CASTEL||mode==LM_KNOCKOUT;
}

double lobbyClock() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

// ------------------------------------------------------------------ codec
std::string lobbyCleanText(const std::string& s, size_t maxLen) {
    std::string out;
    for (char c : s) {
        if (out.size() >= maxLen) break;
        unsigned char u = (unsigned char)c;
        if (u < 32 || u > 126 || c == '|') continue;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string lobbyDefaultName(const std::string& player) {
    std::string p = lobbyCleanText(player, 15);
    if (p.empty()) p = "PLAYER";
    return p + "'S GAME";
}

static int clampI(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

std::string lobbyEncodeBody(const LobbyInfo& i) {
    char head[200];
    const int maxPlayers=clampI(i.maxPlayers,1,LOBBY_MAX_PLAYERS);
    const int players=clampI(i.players,0,maxPlayers);
    snprintf(head, sizeof(head), "%d %d %d %d %d %d %d %d %d %d %d %d %d", LOBBY_FMT, i.proto, clampI(i.flags, 0, 7), clampI(i.mode, 0, LM_COUNT - 1),
             clampI(i.diff, 0, 9), clampI(i.state, 0, LS_COUNT - 1), clampI(i.wave, 0, 9999), clampI(i.timeLeft, -1, 86400),
             clampI(i.scoreA, 0, 99999999), clampI(i.scoreB, 0, 99999999), players,maxPlayers,clampI(i.mapId, 0, 999));
    std::string s = head;
    const std::string name=lobbyCleanText(i.name,24);
    s += "|" + lobbyCleanText(i.mapName, 31) + "|" + (name.empty()?"BREACH LOBBY":name);
    int room = LOBBY_MAX_BYTES - 16 - (int)s.size();   // "LI <10 digit token> " precedes the body
    for (size_t k = 0; k < i.names.size() && k < (size_t)players; k++) {
        std::string n = lobbyCleanText(i.names[k], 15);
        if ((int)n.size() + 1 > room) break;           // size cap: drop the names that no longer fit (the count stays correct)
        s += "|" + n;
        room -= (int)n.size() + 1;
    }
    return s;
}

std::string lobbyEncodeInfo(const LobbyInfo& i, unsigned token) { return "LI " + std::to_string(token) + " " + lobbyEncodeBody(i); }

bool lobbyDecodeInfo(const char* line, LobbyInfo& out, unsigned& token) {
    if (!line || strncmp(line, "LI ", 3) != 0) return false;
    size_t len = strlen(line);
    if (len > (size_t)LOBBY_MAX_BYTES) return false;
    for (size_t k = 0; k < len; k++) if ((unsigned char)line[k] < 32 || (unsigned char)line[k] > 126) return false;
    unsigned long long tok = 0; int off = 0;
    if (sscanf(line, "LI %llu %n", &tok, &off) != 1 || off <= 3 || tok > 0xFFFFFFFFull) return false;
    int fmt, proto, flags, mode, diff, state, wave, tl, sa, sb, pl, mx, map, used = 0;
    if (sscanf(line + off, "%d %d %d %d %d %d %d %d %d %d %d %d %d%n", &fmt, &proto, &flags, &mode, &diff, &state, &wave, &tl, &sa, &sb, &pl, &mx, &map, &used) != 13) return false;
    if (fmt != LOBBY_FMT) return false;
    if (proto < 0 || proto > 100000 || flags < 0 || flags > 7 || mode < 0 || mode >= LM_COUNT || diff < 0 || diff > 9 || state < 0 || state >= LS_COUNT) return false;
    if (wave < 0 || wave > 9999 || tl < -1 || tl > 86400 || sa < 0 || sa > 99999999 || sb < 0 || sb > 99999999) return false;
    if (mx < 1 || mx > LOBBY_MAX_PLAYERS || pl < 0 || pl > mx || map < 0 || map > 999) return false;
    const char* p = line + off + used;
    if (*p != '|') return false;
    std::vector<std::string> f;
    std::string cur;
    for (++p; ; ++p) {
        if (*p == '|' || *p == 0) { f.push_back(cur); cur.clear(); if (!*p) break; }
        else cur += *p;
    }
    if (f.size() < 2 || f.size() > 2 + (size_t)LOBBY_MAX_PLAYERS) return false;
    if (f[0].size() > 31 || f[1].size() > 24 || f[1].empty()) return false;
    LobbyInfo r;
    r.proto = proto; r.flags = flags; r.mode = mode; r.diff = diff; r.state = state; r.wave = wave; r.timeLeft = tl;
    r.scoreA = sa; r.scoreB = sb; r.players = pl; r.maxPlayers = mx; r.mapId = map;
    r.mapName = f[0]; r.name = f[1];
    for (size_t k = 2; k < f.size(); k++) {
        if (f[k].size() > 15) return false;
        r.names.push_back(f[k]);
    }
    if ((int)r.names.size() > pl) return false;
    out = r; token = (unsigned)tok;
    return true;
}

std::string lobbyEncodeQuery(unsigned token) { return "LQ " + std::to_string(NET_PROTO) + " " + std::to_string(token); }

bool lobbyDecodeQuery(const char* line, int& proto, unsigned& token) {
    if (!line || strncmp(line, "LQ ", 3) != 0 || strlen(line) > 40) return false;
    unsigned long long t = 0; int p = 0;
    if (sscanf(line, "LQ %d %llu", &p, &t) != 2 || p < 0 || t > 0xFFFFFFFFull) return false;
    proto = p; token = (unsigned)t;
    return true;
}

bool lobbyParseAddr(const std::string& text, std::string& ip, int& port) {
    std::string t;
    for (char c : text) if (c != ' ') t += c;
    size_t colon = t.find(':');
    std::string host = colon == std::string::npos ? t : t.substr(0, colon);
    int prt = LOBBY_PORT;
    if (colon != std::string::npos) {
        std::string ps = t.substr(colon + 1);
        if (ps.empty() || ps.size() > 5) return false;
        for (char c : ps) if (c < '0' || c > '9') return false;
        prt = atoi(ps.c_str());
        if (prt < 1 || prt > 65535) return false;
    }
    int parts = 0, val = -1, digits = 0;
    for (size_t k = 0; k <= host.size(); k++) {
        char c = k < host.size() ? host[k] : '.';
        if (c == '.') {
            if (digits == 0 || val > 255) return false;
            parts++; val = -1; digits = 0;
        } else if (c >= '0' && c <= '9') {
            val = (val < 0 ? 0 : val) * 10 + (c - '0'); digits++;
            if (digits > 3) return false;
        } else return false;
    }
    if (parts != 4) return false;
    ip = host; port = prt;
    return true;
}

// ------------------------------------------------------------------ host list
bool lobbyJoinable(const LobbyHost& h, std::string* why) {
    auto no = [&](const std::string& s) { if (why) *why = s; return false; };
    if (!h.haveInfo) return no("OLDER BREACH BUILD (NO LOBBY INFO) - UPDATE BREACH ON BOTH PCS");
    if (h.info.proto != NET_PROTO) return no("PROTOCOL " + std::to_string(h.info.proto) + " VS YOURS " + std::to_string(NET_PROTO) + " - UPDATE BREACH ON BOTH PCS");
    if (h.info.players >= h.info.maxPlayers) return no("LOBBY FULL");
    return true;
}

void LobbyList::onInfo(const std::string& ip, int port, const LobbyInfo& info, int rttMs, double now) {
    for (auto& h : hosts) if (h.ip == ip && h.port == port) {
        h.info = info; h.haveInfo = true; h.lastSeen = now;
        if (rttMs >= 0) h.ping = h.ping < 0 ? rttMs : (h.ping + rttMs + 1) / 2;
        return;
    }
    if (hosts.size() >= 64) return;
    LobbyHost h;
    h.ip = ip; h.port = port; h.info = info; h.haveInfo = true; h.ping = rttMs; h.firstSeen = h.lastSeen = now;
    hosts.push_back(h);
}

void LobbyList::onLegacy(const std::string& ip, int port, double now) {
    for (auto& h : hosts) if (h.ip == ip && h.port == port) { if (!h.haveInfo) h.lastSeen = now; return; }
    if (hosts.size() >= 64) return;
    LobbyHost h;
    h.ip = ip; h.port = port; h.firstSeen = h.lastSeen = now;
    hosts.push_back(h);
}

int LobbyList::expire(double now, float stale) {
    size_t before = hosts.size();
    hosts.erase(std::remove_if(hosts.begin(), hosts.end(), [&](const LobbyHost& h) { return now - h.lastSeen > stale; }), hosts.end());
    return (int)(before - hosts.size());
}

std::vector<LobbyHost> LobbyList::sorted(double now) const {
    std::vector<LobbyHost> v;
    for (auto& h : hosts) {
        if (!h.haveInfo && now - h.firstSeen < LOBBY_LEGACY_DELAY) continue;   // an info packet is probably on its way
        // Two different PCs can advertise the same default name and roster.
        // Only fold the local loopback copy.
        const bool dup=h.haveInfo && h.ip=="127.0.0.1" && std::any_of(hosts.begin(),hosts.end(),[&](const LobbyHost& other){
            return other.ip!="127.0.0.1" && other.haveInfo && other.port==h.port && other.info.proto==h.info.proto &&
                other.info.mode==h.info.mode && other.info.name==h.info.name && other.info.mapId==h.info.mapId &&
                other.info.names==h.info.names;
        });
        if (!dup) v.push_back(h);
    }
    std::stable_sort(v.begin(), v.end(), [](const LobbyHost& a, const LobbyHost& b) {
        bool ja = lobbyJoinable(a), jb = lobbyJoinable(b);
        bool ca = a.haveInfo && a.info.proto == NET_PROTO, cb = b.haveInfo && b.info.proto == NET_PROTO;
        if (ca != cb) return ca;                                                // compatible builds first (a full lobby is still listed among them)
        (void)ja; (void)jb;
        int pa = a.ping < 0 ? 1 << 30 : a.ping, pb = b.ping < 0 ? 1 << 30 : b.ping;
        if (pa != pb) return pa < pb;
        return a.key() < b.key();
    });
    return v;
}

// ------------------------------------------------------------------ probe socket
bool LobbyBrowser::open(int port) {
    close();
    static bool wsa = false;
    testNetLock();
    if (!wsa) { WSADATA d; if (WSAStartup(MAKEWORD(2, 2), &d) != 0) return false; wsa = true; }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    BOOL yes = TRUE;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof(yes));
    DWORD ret = 0; BOOL no = FALSE;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &no, sizeof(no), nullptr, 0, &ret, nullptr, nullptr);   // no ICMP "port unreachable" recv errors
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = INADDR_ANY; a.sin_port = 0;
    if (bind(s, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(s); return false; }
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
    m_sock = s; m_port = port; m_next = 0; m_seq = 0;
    memset(m_tok, 0, sizeof(m_tok)); memset(m_at, 0, sizeof(m_at));
    list.clear();
    refreshNow();
    return true;
}

void LobbyBrowser::refreshNow() {
    m_next=0;
    netBroadcastTargets(m_port,m_targets,m_lanAddresses);
    sockaddr_in b{}; b.sin_family = AF_INET; b.sin_port = htons((u_short)m_port);
    b.sin_addr.s_addr = inet_addr("255.255.255.255"); m_targets.push_back(b);
    b.sin_addr.s_addr = inet_addr("127.0.0.1"); m_targets.push_back(b);
}

void LobbyBrowser::close() {
    if (m_sock != INVALID_SOCKET) closesocket(m_sock);
    m_sock = INVALID_SOCKET;
}

void LobbyBrowser::update(double now) {
    if (m_sock == INVALID_SOCKET) return;
    if (now >= m_next) {
        m_next = now + LOBBY_REFRESH;
        unsigned tok = ++m_seq;
        m_tok[tok & 15] = tok; m_at[tok & 15] = now;
        std::string q = lobbyEncodeQuery(tok), d = "DISC " + std::to_string(m_port);
        for (auto& t : m_targets) {
            sendto(m_sock, q.c_str(), (int)q.size(), 0, (const sockaddr*)&t, sizeof(t));
            sendto(m_sock, d.c_str(), (int)d.size(), 0, (const sockaddr*)&t, sizeof(t));
        }
        netSendDiscoveryMulticast(m_sock,m_port,m_lanAddresses,q);
    }
    for (int guard = 0; guard < 256; guard++) {
        char buf[1024]; sockaddr_in from{}; int fl = sizeof(from);
        int n = recvfrom(m_sock, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fl);
        if (n<0 && WSAGetLastError()==WSAEMSGSIZE) continue;
        if (n <= 0) break;
        buf[n] = 0;
        char ipb[32];
        unsigned ip = ntohl(from.sin_addr.s_addr);
        snprintf(ipb, sizeof(ipb), "%u.%u.%u.%u", (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
        int port = (int)ntohs(from.sin_port);
        if (strncmp(buf, "LI ", 3) == 0) {
            LobbyInfo info; unsigned tok = 0;
            if (!lobbyDecodeInfo(buf, info, tok)) continue;                     // malformed: ignored
            int rtt = -1;
            if (tok && m_tok[tok & 15] == tok && now - m_at[tok & 15] < 5.0) rtt = (int)((now - m_at[tok & 15]) * 1000.0 + 0.5);
            list.onInfo(ipb, port, info, rtt, now);
        } else if (strncmp(buf, "OFFER", 5) == 0) {
            list.onLegacy(ipb, port, now);
        }
    }
    list.expire(now);
}

// ------------------------------------------------------------------ host side: keep the advertised info current
void Game::lobbyHostSync(bool force) {
    if (!net.isHost()) return;
    if(state==ST_MENU)pvpBotCount=std::min(pvpBotCount,matchset::botCap(matchApplied.maxPlayers,msHumanCount()));
    double now = lobbyClock();
    if (!force && now<lobbyNextAdvertise) return;
    lobbyNextAdvertise=now+.4;
    LobbyInfo i;
    const bool pvpOn = pvpm.active;
    const bool zombie = gameMode == MODE_ZOMBIE;
    if (zombie) i.mode = LM_ZOMBIE;
    else if (gameMode==MODE_EXTRACTION) i.mode=LM_EXTRACTION;
    else if (net.coop()) i.mode = LM_COOP;
    else {
        int pm = pvpOn ? pvpm.mode : clampInt(pvpSel, 0, PVP_COUNT - 1);
        i.mode = lobbyModeForPvp(pm);
    }
    i.diff = (int)difficulty;
    i.mapId = (int)mapIndex;
    i.mapName = mapDisplayName((int)mapIndex);
    i.name = lobbyName.empty() ? lobbyDefaultName(playerName) : lobbyName;
    i.flags = LF_JIP | (net.locked() ? LF_LOCKED : 0);
    i.maxPlayers = net.maxPlayers();
    const bool teamMode=!net.coop()&&lobbyUsesTeams(i.mode);
    for (auto& p : net.players()) i.names.push_back((i.mode==LM_HUNT?std::string(p.team==0?"S ":"H "):teamMode?std::string(p.team==0?"B ":"R "):"L"+std::to_string(p.level)+" ")+p.name);
    i.players = std::min((int)i.names.size(), i.maxPlayers);
    if (state == ST_MENU) i.state = LS_LOBBY;
    else if (matchOver || (pvpOn && pvpm.over)) i.state = LS_OVER;
    else if (waveClear && (zombie || net.coop())) i.state = LS_INTERMISSION;
    else i.state = LS_PLAYING;
    if (state != ST_MENU) {
        if (pvpOn) {
            i.timeLeft = (int)std::max(0.0f, pvpm.timeLeft); i.scoreA = std::max(0, pvpm.teamScore[0]); i.scoreB = std::max(0, pvpm.teamScore[1]);
            if(i.mode==LM_JUGGERNAUT||i.mode==LM_ROCKET_RIOT){i.scoreA=0;i.scoreB=0;for(const auto& p:pvpm.pl)if(p.present)i.scoreA=std::max(i.scoreA,p.score);}
        }
        else { i.wave = wave; i.scoreA = std::max(0, score); i.scoreB = std::max(0, kills); }
    }
    net.setLobbyBody(lobbyEncodeBody(i));
    net.configureSession(mapIndex,net.coop(),gameMode==MODE_EXTRACTION?2:gameMode==MODE_ZOMBIE?1:0,gameMode,pvpSel,difficulty,pvpBotCount,state!=ST_MENU,matchApplied);
}

// ------------------------------------------------------------------ JOIN page (drawn by menu_screens.cpp)
void Game::lobbyOpen() {
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    menuGo(PG_LOBBY);
    lobby.open(LOBBY_PORT);
    lobbySel.clear(); lobbyAddr.clear(); lobbyPwOpen = false; lobbyPwText.clear();
    menuNotice.clear(); menuNoticeT = 0;
}

void Game::lobbyJoin(const std::string& ip, int port) {
    net.leave();
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    if (!lobbyPwText.empty()) net.setJoinPassword(lobbyPwText);   // from the prompt (a --pw value stays when the prompt was not used)
    lobbyPwIp = ip; lobbyPwPort = port;
    net.setLocalSkin(g_set.skin);
    netChoice = 2; joinIp = ip;
    net.beginJoin(port, ip.c_str(), playerName);
    netAutoDeploy = true;
    menuNotice = "CONNECTING TO " + ip + (port != LOBBY_PORT ? ":" + std::to_string(port) : std::string()) + "...";
    menuNoticeT = 8.0f;
    if (!mute) audio.play(SND_UI_CLICK, 0.6f);
}
