// Dedicated server mode (item 16).
//   Breach.exe --server [--port N] [--map K] [--mode M] [--name X] [--maxplayers N] [--password P] [--rotation 0,3,5] [--matchtime S] [--votetime S]
//                       [--rdv ip:port] [--config file] [--pvp]
// It runs the REAL game simulation (zombie AI, bots, pickups, PvP rules: nothing is re-implemented) but never shows or draws anything: the window is created
// minimised, render() / SwapBuffers are skipped, and the loop sleeps. A GL context is still created because the level builder and the simulation share the
// Game object with the renderer, so this needs a PC with a working OpenGL driver; it does not need a monitor. The host seat (player id 1) is an idle player
// that respawns automatically. Console: status log every 30 s, commands on stdin (type "help"). Ctrl+C / "quit" saves bans and exits cleanly.
// Config file (default server.cfg, key=value, written with defaults on the first run; command line options override it).
#include "game.h"
#include "netx.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <deque>
#include <ctime>
#include <cstdarg>

void logLine(const char* fmt, ...);

namespace {
struct ServerCfg {
    int port = 25900, map = 0, mode = 3, maxPlayers = 8, matchTime = 900, voteTime = 20, pvp = 0;
    std::string name = "BREACH SERVER", password, rdv, config = "server.cfg", bansFile = "bans.txt";
    std::vector<int> rotation;
};
ServerCfg C;
bool s_on = false, s_quit = false, s_con = false;   // s_con: --console (normal game with the admin console, no dedicated loop)
CRITICAL_SECTION s_cs;
std::deque<std::string> s_cmds;
enum Phase { PH_PLAY = 0, PH_VOTE, PH_SWITCH };
int s_phase = PH_PLAY;
float s_phaseT = 0, s_logT = 0, s_switchT = 0;
int s_pendingMap = -1;
std::string s_pwShown;

void sayf(const char* fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    time_t t = time(nullptr); char ts[16]; strftime(ts, sizeof(ts), "%H:%M:%S", localtime(&t));
    printf("[%s] %s\n", ts, b); fflush(stdout);
    logLine("[server] %s", b);
}

BOOL WINAPI onCtrl(DWORD) { s_quit = true; return TRUE; }

DWORD WINAPI stdinThread(LPVOID) {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    std::string cur; char c; DWORD n;
    while (ReadFile(in, &c, 1, &n, nullptr) && n == 1) {
        if (c == '\n') { EnterCriticalSection(&s_cs); s_cmds.push_back(cur); LeaveCriticalSection(&s_cs); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    return 0;
}

std::vector<int> parseList(const std::string& s) {
    std::vector<int> v; const char* p = s.c_str();
    while (*p) { while (*p && (*p < '0' || *p > '9')) p++; if (!*p) break; v.push_back(atoi(p)); while (*p >= '0' && *p <= '9') p++; }
    return v;
}
void setKey(const std::string& k, const std::string& v) {
    if (k == "port") C.port = atoi(v.c_str()); else if (k == "map") C.map = atoi(v.c_str()); else if (k == "mode") C.mode = atoi(v.c_str());
    else if (k == "name") C.name = v; else if (k == "maxplayers") C.maxPlayers = atoi(v.c_str()); else if (k == "password") C.password = v;
    else if (k == "rotation") C.rotation = parseList(v); else if (k == "matchtime") C.matchTime = atoi(v.c_str()); else if (k == "votetime") C.voteTime = atoi(v.c_str());
    else if (k == "rdv") C.rdv = v; else if (k == "pvp") C.pvp = atoi(v.c_str()); else if (k == "bans") C.bansFile = v;
}
void loadConfig(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {   // first run: write a commented default so the admin can edit it
        f = fopen(path.c_str(), "wb");
        if (f) {
            fprintf(f, "# Breach dedicated server. Edit and restart. Command line options override these.\nport=25900\nname=BREACH SERVER\nmap=0\nmode=3\n"
                       "# mode: 0 survival, 1 deathmatch, 2 practice, 3 zombie. pvp=1 makes it a team match instead of co-op\npvp=0\nmaxplayers=8\npassword=\n"
                       "# rotation: map ids the players vote on between matches (the winner is played, no votes = next in the list)\nrotation=0\n"
                       "matchtime=900\nvotetime=20\n# rendezvous server for internet play, e.g. rdv=203.0.113.5:25901 (see README)\nrdv=\nbans=bans.txt\n");
            fclose(f); printf("wrote default %s\n", path.c_str());
        }
        return;
    }
    char l[400];
    while (fgets(l, sizeof(l), f)) {
        std::string s = l; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.empty() || s[0] == '#') continue;
        size_t eq = s.find('='); if (eq == std::string::npos) continue;
        setKey(s.substr(0, eq), s.substr(eq + 1));
    }
    fclose(f);
}
}

bool serverEnabled() { return s_on; }
struct ServerImpl {      // friend of Game (game.h): the helpers below touch Game's private state
    static void hostOnMap(Game& G, int map);
        static void runCommand(Game& G, const std::string& line);
    static NetPlayer* findTarget(Game& G, const std::string& t);
};

static void startConsole() {
    InitializeCriticalSection(&s_cs);
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN) freopen("CONOUT$", "w", stdout);   // keep a redirect (> file) if there is one
    if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_UNKNOWN) freopen("CONIN$", "r", stdin);
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleTitleA("Breach server console");
    SetConsoleCtrlHandler(onCtrl, TRUE);
    CreateThread(nullptr, 0, stdinThread, nullptr, 0, nullptr);
}

void serverSetup(const char* cmdline) {
    if (!cmdline) return;
    if (!strstr(cmdline, "--server")) {
        if (strstr(cmdline, "--console")) {   // listen server with an admin console: kick / ban / password / status from the terminal that started the game
            s_con = true; startConsole();
            const char* pw = strstr(cmdline, "--password ");
            if (pw) { C.password = std::string(pw + 11).substr(0, std::string(pw + 11).find(' ')); }
        }
        return;
    }
    s_on = true;
    startConsole();
    std::string cmd = cmdline;
    size_t cp = cmd.find("--config ");
    if (cp != std::string::npos) { size_t e = cmd.find(' ', cp + 9); C.config = cmd.substr(cp + 9, e == std::string::npos ? std::string::npos : e - cp - 9); }
    loadConfig(C.config);
    auto arg = [&](const char* key, const char* name, bool quoted = false) {
        size_t p = cmd.find(key); if (p == std::string::npos) return;
        size_t s = p + strlen(key); while (s < cmd.size() && cmd[s] == ' ') s++;
        size_t e;
        if (quoted && s < cmd.size() && cmd[s] == '"') { s++; e = cmd.find('"', s); } else e = cmd.find(' ', s);
        setKey(name, cmd.substr(s, e == std::string::npos ? std::string::npos : e - s));
    };
    arg("--port ", "port"); arg("--map ", "map"); arg("--mode ", "mode"); arg("--name ", "name", true); arg("--maxplayers ", "maxplayers");
    arg("--password ", "password", true); arg("--rotation ", "rotation"); arg("--matchtime ", "matchtime"); arg("--votetime ", "votetime"); arg("--rdv ", "rdv");
    if (cmd.find("--pvp") != std::string::npos) C.pvp = 1;
    if (C.rotation.empty()) C.rotation.push_back(C.map);
    C.maxPlayers = C.maxPlayers < 2 ? 2 : (C.maxPlayers > NET_MAX_PLAYERS ? NET_MAX_PLAYERS : C.maxPlayers);
}

// --console: called every frame by the game; the server loop (serverTick) does the same work itself
void serverConsolePump(Game& G) {
    if (!s_con || s_on) return;
    if (s_quit) { G.running = false; return; }
    if (!G.net.isHost()) return;
    if (!C.password.empty() && !G.net.locked()) G.net.setPassword(C.password);
    for (;;) {
        std::string l;
        EnterCriticalSection(&s_cs);
        if (!s_cmds.empty()) { l = s_cmds.front(); s_cmds.pop_front(); }
        else { LeaveCriticalSection(&s_cs); break; }
        LeaveCriticalSection(&s_cs);
        if (l.compare(0, 3, "map") == 0) { printf("'map' is only available on --server"); puts(""); continue; }
        ServerImpl::runCommand(G, l);
    }
}


void serverInit(Game& G) {
    if (!s_on) return;
    NetBanList b; if (b.load(C.bansFile.c_str())) G.net.bans = b;
    G.playerName = "SERVER";
    G.gameMode = (GameMode)clampInt(C.mode, 0, MODE_COUNT - 1);
    G.netMode = C.pvp ? 1 : 0;
    ServerImpl::hostOnMap(G, C.map);
    sayf("dedicated server up: udp %d, map %d, mode %s%s, max %d players, %s%s", C.port, C.map, MODE_NAMES[G.gameMode], C.pvp ? " (team match)" : "", C.maxPlayers,
         C.password.empty() ? "no password" : "password protected", C.rdv.empty() ? "" : ", registering at the rendezvous server");
    sayf("type 'help' for commands. Ctrl+C stops the server.");
}

void ServerImpl::hostOnMap(Game& G, int map) {
    if(G.gameMode==MODE_EXTRACTION){extern int extractionMapId();map=extractionMapId();}
    G.mapIndex = (MapId)clampInt(map, 0, mapDefCount() - 1);
    G.netChoice = 1;
    G.net.leave();
    bool coop = (G.gameMode == MODE_ZOMBIE || G.gameMode == MODE_EXTRACTION) || G.netMode == 0;
    if (!G.net.host(C.port, coop, G.mapIndex, G.playerName)) { sayf("CANNOT HOST on udp %d: %s", C.port, G.net.statusText().c_str()); s_quit = true; return; }
    G.net.setZombieMode(G.gameMode == MODE_EXTRACTION ? 2 : G.gameMode == MODE_ZOMBIE ? 1 : 0);
    G.net.setPassword(C.password);
    G.net.setMaxPlayers(C.maxPlayers);
    G.net.lobbyCtl.maps = C.rotation;
    if (!C.rdv.empty()) { std::string ip; int port; if (rdvParseAddr(C.rdv, ip, port)) G.net.setRendezvous(ip, port); else sayf("bad rdv address '%s' (expected a.b.c.d:port)", C.rdv.c_str()); }
    G.deploy();
    G.captureMouse(false);
    s_phase = PH_PLAY; s_phaseT = 0; s_pendingMap = -1;
}

NetPlayer* ServerImpl::findTarget(Game& G, const std::string& t) {
    int id = atoi(t.c_str());
    for (auto& p : G.net.players()) {
        if (p.local) continue;
        if ((id > 0 && p.id == id) || _stricmp(p.name.c_str(), t.c_str()) == 0) return &p;
    }
    return nullptr;
}

void ServerImpl::runCommand(Game& G, const std::string& line) {
    char c[32] = {0}; char rest[300] = {0};
    sscanf(line.c_str(), "%31s %299[^\n]", c, rest);
    std::string cmd = c, arg = rest;
    if (cmd.empty()) return;
    if (cmd == "help") {
        printf("status | players | kick <id|name> [reason] | ban <id|name> [reason] | unban <ip> | bans | map <id> | password <pw|none> | maxplayers <n> | say (not supported) | quit\n");
    } else if (cmd == "status") {
        int n = 0; for (auto& p : G.net.players()) if (!p.local) n++;
        sayf("map %d phase %s t=%.0fs players %d/%d  tx %.0f B/s rx %.0f B/s  lagcomp %d/%d rejected  voice relayed %d dropped %d", (int)G.mapIndex,
             s_phase == PH_PLAY ? "play" : (s_phase == PH_VOTE ? "vote" : "switch"), s_phaseT, n, C.maxPlayers - 1, G.net.stats().txBytes, G.net.stats().rxBytes,
             G.net.lagCompRejected, G.net.lagCompChecked, G.net.voiceRelayed, G.net.voiceDropped);
    } else if (cmd == "players") {
        for (auto& p : G.net.players()) printf("  id %d  %-16s team %d  ping %d  kills %d  deaths %d  %s\n", p.id, p.name.c_str(), p.team, p.ping, p.kills, p.deaths, p.local ? "(host seat)" : netxIpToString(p.addr.sin_addr.s_addr).c_str());
    } else if (cmd == "kick" || cmd == "ban") {
        char tgt[64] = {0}, why[200] = {0}; sscanf(arg.c_str(), "%63s %199[^\n]", tgt, why);
        NetPlayer* p = findTarget(G, tgt);
        if (!p) { printf("no such player\n"); return; }
        std::string nm = p->name; int id = p->id;
        if (G.net.kick(id, cmd == "ban", why)) { sayf("%s %s (id %d)", cmd == "ban" ? "banned" : "kicked", nm.c_str(), id); if (cmd == "ban") G.net.bans.save(C.bansFile.c_str()); }
    } else if (cmd == "unban") {
        unsigned ip; if (netxStringToIp(arg, ip) && G.net.bans.remove(ip)) { G.net.bans.save(C.bansFile.c_str()); sayf("unbanned %s", arg.c_str()); } else printf("not banned\n");
    } else if (cmd == "bans") {
        for (auto& b : G.net.bans.ips) printf("  %s  %s\n", netxIpToString(b.first).c_str(), b.second.c_str());
    } else if (cmd == "map") {
        s_pendingMap = clampInt(atoi(arg.c_str()), 0, mapDefCount() - 1); s_phase = PH_SWITCH; s_switchT = 0; G.net.announceNextMap(s_pendingMap); sayf("switching to map %d", s_pendingMap);
    } else if (cmd == "password") {
        C.password = (arg == "none") ? std::string() : arg; G.net.setPassword(C.password); sayf("password %s", C.password.empty() ? "removed" : "set");
    } else if (cmd == "maxplayers") {
        C.maxPlayers = clampInt(atoi(arg.c_str()), 2, NET_MAX_PLAYERS); G.net.setMaxPlayers(C.maxPlayers); sayf("max players %d", C.maxPlayers);
    } else if (cmd == "quit" || cmd == "stop" || cmd == "exit") {
        s_quit = true;
    } else printf("unknown command '%s' (try help)\n", cmd.c_str());
}

void serverTick(Game& G, float dt) {
    if (!s_on) return;
    if (s_quit) {
        sayf("shutting down: saving bans, closing the socket");
        G.net.bans.save(C.bansFile.c_str());
        G.net.leave();
        G.running = false;
        return;
    }
    for (;;) {
        std::string l;
        EnterCriticalSection(&s_cs);
        if (!s_cmds.empty()) { l = s_cmds.front(); s_cmds.pop_front(); }
        else { LeaveCriticalSection(&s_cs); break; }
        LeaveCriticalSection(&s_cs);
        ServerImpl::runCommand(G, l);
    }
    if(G.gameMode==MODE_EXTRACTION) return; // campaign owns its end state; never rotate arenas mid-mission
    static int pvpRotationEpoch=0;
    if(G.pvpOn()&&G.pvpm.epoch!=pvpRotationEpoch){pvpRotationEpoch=G.pvpm.epoch;s_phase=PH_PLAY;s_phaseT=0;}
    if(G.pvpOn()&&G.pvpm.over)return; // completed PvP uses the shared ready/rematch screen
    if (G.state == ST_DEAD && G.player.deathTimer > RESPAWN_WAIT) G.respawnPlayer();     // the host seat is idle: never block the match on it
    G.net.lobbyCtl.setReady(1, true);
    s_phaseT += dt;
    if (s_phase == PH_PLAY && C.matchTime > 0 && s_phaseT >= (float)C.matchTime) {
        s_phase = PH_VOTE; s_phaseT = 0; G.net.lobbyCtl.clearVotes();
        sayf("match time is up: vote for the next map (%ds)", C.voteTime);
    } else if (s_phase == PH_VOTE && s_phaseT >= (float)C.voteTime) {
        s_pendingMap = G.net.lobbyCtl.nextMap();
        if (s_pendingMap < 0) s_pendingMap = (int)G.mapIndex;
        s_phase = PH_SWITCH; s_switchT = 0;
        G.net.announceNextMap(s_pendingMap);
        sayf("vote closed: next map %d", s_pendingMap);
    } else if (s_phase == PH_SWITCH) {
        s_switchT += dt;                                    // keep ticking so the reliable "NM" reaches everybody before the socket is rebuilt
        if (s_switchT >= 1.8f) { sayf("loading map %d", s_pendingMap); ServerImpl::hostOnMap(G, s_pendingMap); }
    }
    s_logT += dt;
    if (s_logT >= 30.0f) { s_logT = 0; ServerImpl::runCommand(G, "status"); }
}
