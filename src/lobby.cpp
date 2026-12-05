// LAN lobby browser: info packet codec, host list, probe socket and the JOIN menu page. See lobby.h.
#include "game.h"
#include "lobby.h"
#include "test_net_lock.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

const char* const LOBBY_MODE_NAMES[LM_COUNT] = { "ZOMBIE CO-OP", "CO-OP", "TEAM DEATHMATCH", "FREE FOR ALL", "DOMINATION", "SEARCH & DESTROY", "KILL CONFIRMED", "HARDPOINT", "EXTRACTION", "EVOLUTION", "WORLD WAR 2", "CASTEL", "HUNT", "JUGGERNAUT RELAY", "ROCKET RIOT", "SHOTGUN KNOCKOUT", "CHRISTMAS NIGHTMARE", "INFECTION" };

int lobbyModeForPvp(int mode) {
    switch(mode) {
        case PVP_CHRISTMAS:return LM_CHRISTMAS;
        case PVP_INFECTION:return LM_INFECTION;
        case PVP_KNOCKOUT:return LM_KNOCKOUT;
        case PVP_ROCKET_RIOT:return LM_ROCKET_RIOT;
        case PVP_JUGGERNAUT:return LM_JUGGERNAUT;
        case PVP_HUNT:return LM_HUNT;
        case PVP_CASTEL:return LM_CASTEL;
        case PVP_WW2:return LM_WW2;
        case PVP_EVOLUTION:return LM_EVOLUTION;
        case PVP_FFA:case PVP_KNIVES:return LM_FFA;
        case PVP_DOM:return LM_DOM;
        case PVP_SND:return LM_SND;
        case PVP_KC:return LM_KC;
        case PVP_HP:return LM_HP;
        default:return LM_TDM;
    }
}
bool lobbyUsesTeams(int mode) {
    return mode==LM_TDM||mode==LM_DOM||mode==LM_SND||mode==LM_KC||mode==LM_HP||mode==LM_WW2||mode==LM_CASTEL||mode==LM_KNOCKOUT;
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

// ------------------------------------------------------------------ JOIN page
static const int LOBBY_PAGE = 5, MULTI_PAGE = 8;   // menu_layout.h PG_LOBBY / PG_NETWORK

void Game::lobbyOpen() {
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    menuGo(LOBBY_PAGE);
    lobby.open(LOBBY_PORT);
    lobbySel.clear(); lobbyAddr.clear(); lobbyAddrFocus = false; lobbyScroll = 0; lobbyClickT = -10;
    menuNotice.clear(); menuNoticeT = 0;
}

static std::string fitText(const Font& f, const std::string& s, float scale, float maxW) {
    if (f.measure(s, scale) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && f.measure(t + "..", scale) > maxW) t.pop_back();
    return t + "..";
}

static std::string statusText(const LobbyHost& h) {
    const LobbyInfo& i = h.info;
    char b[96];
    bool pvp = i.mode >= LM_TDM && i.mode != LM_EXTRACTION;
    switch (i.state) {
        case LS_LOBBY: return "IN LOBBY";
        case LS_OVER: return "MATCH OVER";
        case LS_INTERMISSION: snprintf(b, sizeof(b), "WAVE %d CLEARED  SCORE %d", i.wave, i.scoreA); return b;
        default:
            if (pvp) { int t = std::max(0, i.timeLeft); if(i.mode==LM_JUGGERNAUT||i.mode==LM_ROCKET_RIOT)snprintf(b,sizeof(b),"%d:%02d LEFT / BEST %d",t/60,t%60,i.scoreA);else if(i.mode==LM_FFA||i.mode==LM_EVOLUTION)snprintf(b,sizeof(b),"%d:%02d LEFT",t/60,t%60); else snprintf(b, sizeof(b), "%d:%02d LEFT  %d - %d", t / 60, t % 60, i.scoreA, i.scoreB); }
            else snprintf(b, sizeof(b), "WAVE %d  SCORE %d  KILLS %d", i.wave, i.scoreA, i.scoreB);
            return b;
    }
}

static bool s_pwOpen = false;                 // password prompt for locked hosts (typed with the keyboard, shown in the notice line)
static std::string s_pwText, s_pwIp;
static int s_pwPort = LOBBY_PORT;

void Game::lobbyJoin(const std::string& ip, int port) {
    net.leave();
    if(net.preferredTeam()<0)net.setPreferredTeam(0);
    if (!s_pwText.empty()) net.setJoinPassword(s_pwText);   // from the prompt (a --pw value stays when the prompt was not used)
    s_pwIp = ip; s_pwPort = port;
    net.setLocalSkin(g_set.skin);
    netChoice = 2; joinIp = ip;
    net.beginJoin(port, ip.c_str(), playerName);
    netAutoDeploy = true;
    menuNotice = "CONNECTING TO " + ip + (port != LOBBY_PORT ? ":" + std::to_string(port) : std::string()) + "...";
    menuNoticeT = 8.0f;
    if (!mute) audio.play(SND_UI_CLICK, 0.6f);
}

void Game::lobbyFrame(float dt) {
    POINT pt;
    if (hwnd && GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) { mu.mx = (float)pt.x; mu.my = (float)pt.y; }
    mu.pageT += dt;
    if (menuNoticeT > 0) menuNoticeT -= dt;
    const float W = (float)width, H = (float)height;
    const float us = std::max(.35f,std::min(W/1280.f,H/720.f));
    auto snd = [&](SoundId s, float v) { if (!mute) audio.play(s, v); };
    double now = lobbyClock();
    if (!lobby.isOpen()) lobby.open(LOBBY_PORT);
    lobby.update(now);
    const bool connecting = net.role() == NET_CLIENT && net.status() == NET_SEARCHING;
    std::vector<LobbyHost> rows = lobby.list.sorted(now);
    int sel = -1;
    for (size_t k = 0; k < rows.size(); k++) if (rows[k].key() == lobbySel) sel = (int)k;
    if (sel < 0) lobbySel.clear();

    float pw = std::min(W * 0.90f, 1280.0f * us), px = (W - pw) * 0.5f, py = 208.f * us;
    float rh = 52.0f * us, hdrH = 26.0f * us;
    float listTop = py + hdrH, listBot = H * 0.745f;
    int vis = std::max(1, (int)((listBot - listTop) / rh));
    float by = H * 0.775f, bh = 40.0f * us;
    float bw = 150.0f * us, gap = 14.0f * us;
    float addrW = std::min(pw * 0.40f, 360.0f * us);
    float refX = px + pw - 3 * bw - 2 * gap, joinX = px + pw - 2 * bw - gap, backX = px + pw - bw;
    auto inRect = [&](float x, float y, float w, float h) { return mu.mx >= x && mu.mx < x + w && mu.my >= y && mu.my < y + h; };

    if (g_netNeedPassword && !s_pwOpen && !connecting) { g_netNeedPassword = false; s_pwOpen = true; s_pwText.clear(); }   // the host answered AUTH and we had no password
    if (s_pwOpen) {
        for (int vk = 'A'; vk <= 'Z'; vk++) if (pressed[vk] && s_pwText.size() < 24) s_pwText += (char)vk;
        for (int vk = '0'; vk <= '9'; vk++) if (pressed[vk] && s_pwText.size() < 24) s_pwText += (char)vk;
        if (pressed[VK_BACK] && !s_pwText.empty()) s_pwText.pop_back();
        menuNotice = "PASSWORD: " + std::string(s_pwText.size(), '*') + "_    ENTER = JOIN   ESC = CANCEL"; menuNoticeT = 0.5f;
        if (pressed[VK_ESCAPE]) { s_pwOpen = false; s_pwText.clear(); menuNotice.clear(); }
        else if (pressed[VK_RETURN] && !s_pwText.empty()) { s_pwOpen = false; lobbyJoin(s_pwIp, s_pwPort); s_pwText.clear(); }
        return;
    }
    if (pressed[VK_ESCAPE]) {
        if (lobbyAddrFocus) lobbyAddrFocus = false;
        else if (connecting) { net.leave(); netAutoDeploy = false; menuNotice = "JOIN CANCELLED"; menuNoticeT = 3.0f; }
        else { lobby.close(); net.leave(); netChoice=0; netAutoDeploy=false; menuGo(MULTI_PAGE); snd(SND_UI_CLICK, 0.5f); }
        return;
    }
    if (connecting) return;   // waiting for the handshake: only ESC does anything

    const float teamY=156.f*us, teamW=150.f*us, teamH=30.f*us;
    const bool chooseTeam=sel<0||!rows[sel].haveInfo||lobbyUsesTeams(rows[sel].info.mode);
    if(chooseTeam&&((!lobbyAddrFocus&&pressed['T']) || (clicked&&inRect(px+pw-2*teamW-8*us,teamY,2*teamW+8*us,teamH)))) {
        int team=!lobbyAddrFocus&&pressed['T'] ? (net.preferredTeam()==1?0:1) : (mu.mx>=px+pw-teamW?1:0);
        net.setPreferredTeam(team); snd(SND_UI_CLICK,.5f);
    }

    bool joinSel = false, joinAddr = false;
    if (pressed[VK_TAB]) { lobbyAddrFocus = !lobbyAddrFocus; snd(SND_UI_HOVER, 0.5f); }
    if (lobbyAddrFocus) {
        for (int vk = '0'; vk <= '9'; vk++) if (pressed[vk] && lobbyAddr.size() < 21) lobbyAddr += (char)vk;
        for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; vk++) if (pressed[vk] && lobbyAddr.size() < 21) lobbyAddr += (char)('0' + (vk - VK_NUMPAD0));
        if ((pressed[VK_OEM_PERIOD] || pressed[VK_DECIMAL]) && lobbyAddr.size() < 21) lobbyAddr += '.';
        if (pressed[VK_OEM_1] && lobbyAddr.size() < 21) lobbyAddr += ':';
        if (pressed[VK_BACK] && !lobbyAddr.empty()) lobbyAddr.pop_back();
        if (pressed[VK_RETURN]) joinAddr = true;
    } else {
        int d = 0;
        if (pressed[VK_DOWN] || pressed['S']) d = 1;
        if (pressed[VK_UP] || pressed['W']) d = -1;
        if (d && !rows.empty()) {
            sel = sel < 0 ? (d > 0 ? 0 : (int)rows.size() - 1) : clampInt(sel + d, 0, (int)rows.size() - 1);
            lobbySel = rows[sel].key(); snd(SND_UI_HOVER, 0.5f);
        }
        if (pressed[VK_RETURN] || pressed[VK_SPACE]) joinSel = true;
        if (pressed[VK_F5] || pressed['R']) { lobby.refreshNow(); snd(SND_UI_CLICK, 0.4f); }
    }
    if (sel >= 0) { if (sel < lobbyScroll) lobbyScroll = sel; if (sel >= lobbyScroll + vis) lobbyScroll = sel - vis + 1; }
    if(mu.wheel) {
        lobbyScroll=clampInt(lobbyScroll-mu.wheel*3,0,std::max(0,(int)rows.size()-vis)); mu.wheel=0;
        if(!rows.empty()) { sel=clampInt(sel,lobbyScroll,std::min((int)rows.size()-1,lobbyScroll+vis-1)); lobbySel=rows[sel].key(); }
    }
    lobbyScroll = clampInt(lobbyScroll, 0, std::max(0, (int)rows.size() - vis));

    if (clicked) {
        bool onRow = false;
        for (int k = 0; k < vis && lobbyScroll + k < (int)rows.size(); k++) {
            if (inRect(px, listTop + k * rh, pw, rh)) {
                int idx = lobbyScroll + k; onRow = true; lobbyAddrFocus = false;
                bool dbl = lobbySel == rows[idx].key() && now - lobbyClickT < 0.5;
                lobbySel = rows[idx].key(); lobbyClickT = now; sel = idx;
                if (dbl) joinSel = true; else snd(SND_UI_CLICK, 0.4f);
            }
        }
        if (inRect(refX, by, bw, bh)) { lobby.refreshNow(); snd(SND_UI_CLICK, 0.5f); }
        else if (inRect(joinX, by, bw, bh)) { if (lobbyAddrFocus && !lobbyAddr.empty()) joinAddr = true; else joinSel = true; }
        else if (inRect(backX, by, bw, bh)) { lobby.close(); net.leave(); netChoice=0; netAutoDeploy=false; menuGo(MULTI_PAGE); snd(SND_UI_CLICK, 0.5f); return; }
        else if (inRect(px, by, addrW, bh)) { lobbyAddrFocus = true; snd(SND_UI_HOVER, 0.5f); }
        else if (!onRow) lobbyAddrFocus = false;
    }
    if (joinAddr) {
        std::string ip; int port = LOBBY_PORT;
        if (lobbyParseAddr(lobbyAddr, ip, port)) lobbyJoin(ip, port);
        else { menuNotice = "ENTER THE HOST ADDRESS AS A.B.C.D OR A.B.C.D:PORT"; menuNoticeT = 4.0f; snd(SND_UI, 0.3f); }
    } else if (joinSel) {
        if (sel < 0) { menuNotice = "SELECT A HOST FIRST"; menuNoticeT = 3.0f; }
        else {
            std::string why;
            if (lobbyJoinable(rows[sel], &why)) {
                if (rows[sel].info.flags & LF_LOCKED) { s_pwOpen = true; s_pwText.clear(); s_pwIp = rows[sel].ip; s_pwPort = rows[sel].port; snd(SND_UI_CLICK, 0.5f); }
                else lobbyJoin(rows[sel].ip, rows[sel].port);
            }
            else { menuNotice = "CANNOT JOIN: " + why; menuNoticeT = 6.0f; snd(SND_UI, 0.3f); }
        }
    }
}

void Game::lobbyDraw() {
    const float W = (float)width, H = (float)height, cx = W * 0.5f;
    const float us = std::max(.35f,std::min(W/1280.f,H/720.f));
    float fade = clampf(mu.pageT / 0.22f, 0.0f, 1.0f);
    fade = fade * fade * (3.0f - 2.0f * fade);
    double now = lobbyClock();
    const Vec4 dim(0.62f, 0.68f, 0.66f, 0.9f), white(0.95f, 0.96f, 0.94f, 1), amber(1.0f, 0.82f, 0.42f, 1), red(1.0f, 0.45f, 0.32f, 1), cyan(0.52f, 0.84f, 1.0f, 1);
    hud.rect(0, 0, W, H, Vec4(0.019f, 0.028f, 0.026f, 0.94f));
    hud.text(fontBig,W*.05f,82*us,.62f*us,white,"JOIN A MATCH");

    std::vector<LobbyHost> rows = lobby.list.sorted(now);
    float pw = std::min(W * 0.90f, 1280.0f * us), px = (W - pw) * 0.5f, py = 208.f * us;
    float rh = 52.0f * us, hdrH = 26.0f * us, listTop = py + hdrH, listBot = H * 0.745f;
    const float teamY=156.f*us, teamW=150.f*us, teamH=30.f*us;
    const LobbyHost* selectedHost=nullptr;for(const auto& row:rows)if(row.key()==lobbySel)selectedHost=&row;
    const bool chooseTeam=!selectedHost||!selectedHost->haveInfo||lobbyUsesTeams(selectedHost->info.mode);
    hud.text(fontSmall,px,teamY+7*us,.40f*us,dim,chooseTeam?"YOUR TEAM  /  T TO SWITCH   (TEAM MODES ONLY)":selectedHost->info.mode==LM_JUGGERNAUT?"JUGGERNAUT RELAY / INDIVIDUAL POINTS / ROLES CHANGE DURING THE MATCH":selectedHost->info.mode==LM_HUNT?"HUNT / HUNTER AND ESCAPER ROLES ARE ASSIGNED BY THE MATCH":"THIS MODE DOES NOT USE MANUAL TEAMS");
    for(int side=0;chooseTeam&&side<2;side++) {
        float x=px+pw-(2-side)*teamW-(side==0?8*us:0);
        bool selected=(net.preferredTeam()==1?1:0)==side;
        Vec4 col=side==0?Vec4(.23f,.62f,1,1):Vec4(1,.26f,.23f,1);
        hud.rect(x,teamY,teamW,teamH,Vec4(col.x,col.y,col.z,selected?.34f:.10f));
        if(selected)hud.rect(x,teamY+teamH-2,teamW,2,col);
        hud.centered(fontSmall,x+teamW*.5f,teamY+5*us,.48f*us,selected?white:dim,pvpTeamName(side,std::any_of(rows.begin(),rows.end(),[&](const LobbyHost& h){return h.key()==lobbySel&&h.info.mode==LM_WW2;})?PVP_WW2:PVP_TDM));
    }
    int vis = std::max(1, (int)((listBot - listTop) / rh));
    const float colX[7] = { 0.0f, 0.255f, 0.395f, 0.545f, 0.640f, 0.815f, 0.905f };
    const char* heads[7] = { "LOBBY", "MODE", "MAP", "DIFFICULTY", "STATE", "PLAYERS", "PING" };
    float hs = 0.38f * us;
    for (int c = 0; c < 7; c++) hud.text(fontSmall, px + 12 + pw * colX[c], py + 4 * us, hs, dim, heads[c]);
    hud.rect(px, py + hdrH - 2, pw, 1, Vec4(0.6f, 0.65f, 0.65f, 0.35f));

    const bool connecting = net.role() == NET_CLIENT && net.status() == NET_SEARCHING;
    if (rows.empty()) {
        float y = listTop + 30 * us;
        hud.centered(fontSmall, cx, y+24*us, .72f*us, white, "NO MATCHES FOUND YET");
        hud.centered(fontSmall, cx, y+72*us, .52f*us, dim, "Ask a friend to choose Multiplayer > Host match on the same network.");
        hud.centered(fontSmall, cx, y+104*us, .52f*us, dim, "For direct join, enter the LAN address shown next to Deploy on the host's screen.");
        hud.centered(fontSmall, cx, y+158*us, .46f*us, amber, "Still empty? Check that BREACH is allowed through the host's firewall (UDP 25900).");
    }
    for (int k = 0; k < vis && lobbyScroll + k < (int)rows.size(); k++) {
        const LobbyHost& h = rows[lobbyScroll + k];
        float ry = listTop + k * rh;
        std::string why;
        bool ok = lobbyJoinable(h, &why);
        bool compat = h.haveInfo && h.info.proto == NET_PROTO;
        bool sel = h.key() == lobbySel, hover = mu.mx >= px && mu.mx < px + pw && mu.my >= ry && mu.my < ry + rh;
        float a = ok ? 1.0f : 0.5f;
        if (sel) { hud.rect(px, ry, pw, rh - 3, Vec4(0.95f, 0.62f, 0.24f, 0.20f)); hud.rect(px, ry, 3, rh - 3, Vec4(1.0f, 0.75f, 0.30f, 0.95f)); }
        else if (hover) hud.rect(px, ry, pw, rh - 3, Vec4(1, 1, 1, 0.06f));
        else hud.rect(px, ry, pw, rh - 3, Vec4(0, 0, 0, 0.22f));
        Vec4 tc = sel ? Vec4(0.98f, 0.94f, 0.86f, a) : Vec4(0.86f, 0.90f, 0.88f, a);
        float s1 = 0.46f * us, s2 = 0.36f * us, y1 = ry + 5 * us, y2 = ry + 29 * us;
        auto colW = [&](int c) { return pw * ((c < 6 ? colX[c + 1] : 1.0f) - colX[c]) - 14; };
        auto put = [&](int c, const std::string& s, float scale, const Vec4& col, float y) { hud.text(fontSmall, px + 12 + pw * colX[c], y, scale, col, fitText(fontSmall, s, scale, colW(c))); };
        if (!h.haveInfo) {
            put(0, h.ip + (h.port != LOBBY_PORT ? ":" + std::to_string(h.port) : std::string()), s1, tc, y1);
            put(1, "UNKNOWN BUILD", s1, red, y1);
            hud.text(fontSmall, px + 12, y2, s2, red, fitText(fontSmall, why, s2, pw - 24));
        } else {
            const LobbyInfo& i = h.info;
            std::string nm = i.name + ((i.flags & LF_LOCKED) ? "  [LOCKED]" : "");
            put(0, nm, s1, tc, y1);
            put(1, compat ? LOBBY_MODE_NAMES[clampInt(i.mode, 0, LM_COUNT - 1)] : "-", s1, tc, y1);
            put(2, i.mapName, s1, tc, y1);
            put(3, compat ? DIFF_NAMES[clampInt(i.diff, 0, DIFF_COUNT - 1)] : "-", s1, tc, y1);
            put(4, compat ? statusText(h) : "-", s1, tc, y1);
            put(5, std::to_string(i.players) + "/" + std::to_string(i.maxPlayers), s1, i.players >= i.maxPlayers ? red : tc, y1);
            Vec4 pc = h.ping < 0 ? dim : (h.ping < 60 ? Vec4(0.5f, 0.95f, 0.5f, a) : (h.ping < 130 ? Vec4(1.0f, 0.85f, 0.4f, a) : Vec4(1.0f, 0.5f, 0.4f, a)));
            put(6, h.ping < 0 ? std::string("-") : std::to_string(h.ping) + " MS", s1, pc, y1);
            if (!compat || !ok) hud.text(fontSmall, px + 12, y2, s2, red, fitText(fontSmall, why, s2, pw - 24));
            else {
                std::string pl;
                for (size_t n = 0; n < i.names.size(); n++) pl += (n ? ", " : "") + i.names[n];
                hud.text(fontSmall, px + 12, y2, s2, Vec4(0.62f, 0.70f, 0.68f, a), fitText(fontSmall, pl, s2, pw * colX[4] - 24));
                put(4, (i.flags & LF_JIP) ? "JOIN IN PROGRESS: YES" : "JOIN IN PROGRESS: NO", s2, Vec4(0.62f, 0.70f, 0.68f, a), y2);
                put(0 + 5, h.ip, s2, Vec4(0.5f, 0.55f, 0.55f, a), y2);
            }
        }
    }
    if ((int)rows.size() > vis) hud.text(fontSmall, px + pw - 120 * us, listBot + 2, 0.34f * us, dim, std::to_string(lobbyScroll + 1) + "-" + std::to_string(std::min((int)rows.size(), lobbyScroll + vis)) + " OF " + std::to_string((int)rows.size()));

    // ---- manual address + buttons
    float by = H * 0.775f, bh = 40.0f * us, bw = 150.0f * us, gap = 14.0f * us;
    float addrW = std::min(pw * 0.40f, 360.0f * us);
    hud.text(fontSmall, px, by - 20 * us, 0.36f * us, dim, "DIRECT JOIN - HOST IP[:PORT]   (TAB OR CLICK TO TYPE, ENTER TO JOIN)");
    hud.rect(px, by, addrW, bh, Vec4(0, 0, 0, 0.45f));
    hud.rect(px, by + bh - 2, addrW, 2, lobbyAddrFocus ? Vec4(1.0f, 0.75f, 0.30f, 0.95f) : Vec4(0.5f, 0.55f, 0.55f, 0.5f));
    std::string at = lobbyAddr + ((lobbyAddrFocus && ((int)(gameTime * 2.0f) % 2)) ? "_" : "");
    hud.text(fontSmall, px + 10, by + 8 * us, 0.5f * us, lobbyAddr.empty() && !lobbyAddrFocus ? Vec4(0.5f, 0.55f, 0.55f, 0.8f) : white, lobbyAddr.empty() && !lobbyAddrFocus ? std::string("192.168.1.20:25900") : at);
    float refX = px + pw - 3 * bw - 2 * gap, joinX = px + pw - 2 * bw - gap, backX = px + pw - bw;
    auto button = [&](float x, const char* label, bool enabled, bool primary) {
        bool hv = mu.mx >= x && mu.mx < x + bw && mu.my >= by && mu.my < by + bh;
        hud.rect(x, by, bw, bh, primary ? Vec4(0.95f, 0.55f, 0.18f, enabled ? (hv ? 0.55f : 0.38f) : 0.15f) : Vec4(1, 1, 1, hv ? 0.16f : 0.08f));
        hud.centered(fontSmall, x + bw * 0.5f, by + 8 * us, 0.5f * us, enabled ? white : Vec4(0.6f, 0.6f, 0.6f, 0.6f), label);
    };
    bool selOk = false;
    for (auto& h : rows) if (h.key() == lobbySel) selOk = true;
    button(refX, "REFRESH", true, false);
    button(joinX, "JOIN", selOk || (lobbyAddrFocus && !lobbyAddr.empty()), true);
    button(backX, "BACK", true, false);

    if (connecting) {
        hud.rect(0, H * 0.43f, W, H * 0.14f, Vec4(0, 0, 0, 0.78f));
        hud.centered(fontBig, cx, H * 0.455f, 0.55f, amber, "CONNECTING...");
        hud.centered(fontSmall, cx, H * 0.52f, 0.42f * us, white, "ESC CANCELS");
    }
    if (menuNoticeT > 0 && !menuNotice.empty()) hud.centered(fontSmall, cx, H * 0.845f, 0.46f * us, red, menuNotice);
    char st[96];
    snprintf(st, sizeof(st), "%d HOST%s FOUND  -  REFRESHING EVERY SECOND  -  UDP %d", (int)rows.size(), rows.size() == 1 ? "" : "S", LOBBY_PORT);
    hud.centered(fontSmall, cx, H * 0.875f, 0.38f * us, cyan, st);
    hud.centered(fontSmall, cx, H * 0.915f, 0.40f * us, dim, "UP/DOWN OR CLICK SELECT     ENTER OR DOUBLE-CLICK JOIN     R REFRESH     TAB TYPE AN IP     ESC BACK");
}
