#pragma once

#include <winsock2.h>
#include <string>
#include <vector>

// Wire protocol version. Bumped whenever a packet layout changes; the host refuses clients that do not send the same one (HELLO) and
// a client refuses a host whose WELCOME carries no / a different one.
static const int NET_PROTO = 3;

// Team power-ups (Q / D / G) and replicated enemy projectiles (E). Plain structs + pure encode/decode helpers so they can be unit tested.
struct NetPU   { int type = 0, t = 0, max = 0; };                       // t / max in deciseconds
struct NetDrop { int id = 0, type = 0; float x = 0, y = 0, z = 0; int life = 0; int picker = 0; };   // life in deciseconds; 0 = gone, NET_DROP_PICKED = picked up by `picker`
struct NetProj { int id = 0, kind = 0; float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0; };
static const int NET_DROP_PICKED = 65535;
static const int NET_MAX_PROJ = 16;
std::string netEncodeQ(const std::vector<NetPU>& v);
bool netDecodeQ(const char* line, std::vector<NetPU>& out);
std::string netEncodeD(const NetDrop& d);
bool netDecodeD(const char* line, NetDrop& out);
std::string netEncodeG(int dropId);
bool netDecodeG(const char* line, int& dropId);
std::string netEncodeE(const std::vector<NetProj>& v);
bool netDecodeE(const char* line, std::vector<NetProj>& out);
bool netHelloVersionOk(const char* helloLine);                         // "HELLO <name> <proto>" carries exactly NET_PROTO

enum NetRole { NET_OFF = 0, NET_HOST, NET_CLIENT };
enum NetStatus { NET_IDLE = 0, NET_SEARCHING, NET_READY, NET_FAILED, NET_LOST };

struct NetPlayer {
    int id = 0, team = 0;
    float x = 0, y = 0, z = 0, yaw = 0, pitch = 0;
    float health = 100;
    bool alive = true;
    int weapon = 0, kills = 0, deaths = 0;
    bool local = false;
    std::string name = "PLAYER";
    float rx = 0, ry = 0, rz = 0, rYaw = 0;
    float anim = 0;
    float lastHeard = 0;
    int headshots = 0, shots = 0, hits = 0, score = 0;   // scoreboard stats ("S" messages)
    int ping = -1;                                         // round trip to the host in ms (0 for the host itself, -1 unknown)
    int skin = 0;                                          // operator skin (settings.h: SKIN_COUNT), shared via "SK" messages
    sockaddr_in addr{};      // host side: where this remote player's packets come from
};

struct NetBot {
    int id = 0, face = 0;
    int zkind = -1;             // -1 soldier, 0 shambler, 1 runner, 2 brute, 3 spitter, 4 tank, 5 exploder, 6 crawler, 7 host, 8 volatile, 9 anchor, 10 teleporter
    int type = 0;               // soldier type (EnemyType in game.h: 0 rifleman, 1 heavy, 2 sniper, 3 rusher, 4 medic, 5 boss); unknown -> rifleman
    float tele = 0;             // special attack telegraph progress 0..1 (sniper laser, boss wind-up, spit, charge)
    float x = 0, y = 0, z = 0, yaw = 0, hp = 100;
    bool alive = true;
    float muzzle = 0;
};

class Net {
public:
    bool host(int port, bool coop, int mapId, const std::string& name);
    void beginJoin(int port, const char* ip, const std::string& name);
    void leave();
    void update(float now);

    void pushLocal(float x, float y, float z, float yaw, float pitch, float hp,
                   bool alive, int weapon, int kills, int deaths);
    void setLocalStats(int headshots, int shots, int hits, int score);   // shared with the other players via "S" messages (scoreboard)
    void setLocalSkin(int skin);                                        // shared via "SK" messages (operator skins)
    void sendBots(const std::vector<NetBot>& b);
    void hitBot(int botId, float dmg, bool head);
    NetPlayer* findById(int id) { return find(id); }
    void hitPlayer(int targetId, float dmg, bool head);
    void damageClient(int targetId, float dmg, float sx, float sz);

    // team power-ups / projectile replication (host sends, clients receive)
    void sendPowerups(const std::vector<NetPU>& v);
    void sendDrop(const NetDrop& d);
    void requestPickup(int dropId);                  // client -> host ("G")
    void sendProjs(const std::vector<NetProj>& v);

    int role() const { return m_role; }
    bool active() const { return m_role != NET_OFF; }
    bool isHost() const { return m_role == NET_HOST; }
    bool coop() const { return m_coop; }
    int myId() const { return m_id; }
    int myTeam() const { return m_team; }
    int netMap() const { return m_map; }
    void setZombieMode(int on) { m_zombie = on; }
    int zombieMode() const { return m_zombie; }
    int status() const { return m_status; }
    int peerCount() const { return (int)m_players.size(); }
    const std::string& statusText() const { return m_statusText; }
    std::vector<NetPlayer>& players() { return m_players; }
    std::vector<NetBot>& replBots() { return m_repBots; }
    bool replFresh() const { return m_repFresh; }
    void clearReplFresh() { m_repFresh = false; }

    struct EvHitBot { int bot = 0; int shooter = 0; float dmg = 0; bool head = false; };
    struct EvHitPlayer { int shooter = 0, target = 0; float dmg = 0; bool head = false; };
    struct EvDamage { float dmg = 0, sx = 0, sz = 0; };
    std::vector<EvHitBot> evHitBots;
    std::vector<EvHitPlayer> evHitPlayers;
    std::vector<EvDamage> evDamage;
    struct EvPickup { int player = 0, drop = 0; };
    std::vector<EvPickup> evPickups;                 // host: pickup requests from clients
    std::vector<NetDrop> evDrops;                    // client: drop spawn / refresh / remove / picked events
    std::vector<NetPU> repPU;                        // client: latest team active list
    bool repPUFresh = false;
    std::vector<NetProj> repProjs;                   // client: latest enemy projectile snapshot
    bool repProjsFresh = false;

private:
    bool openSocket(int port, bool exclusive = false);
    void setBroadcastPort(int port);
    void sendDiscovery(const std::string& s);
    void sendTo(const sockaddr_in& a, const std::string& s);
    void sendHost(const std::string& s);
    void sendAllPeers(const std::string& s);
    void handle(const char* line, const sockaddr_in& from, float now);
    void addPlayerLine(const std::string& line, float now);
    NetPlayer* find(int id);
    void hostPlayerState();
    void joinTick();

    SOCKET m_sock = INVALID_SOCKET;
    int m_role = NET_OFF;
    int m_id = 0;
    int m_team = 0;
    int m_nextId = 2;
    bool m_coop = true;
    int m_map = 0;
    int m_zombie = 0;
    int m_status = NET_IDLE;
    std::string m_statusText;
    std::string m_name = "PLAYER";
    float m_sendT = 0, m_botT = 0, m_lastHost = 0, m_lastNow = 0;
    int m_joinPhase = 0;
    float m_joinStart = 0, m_joinNext = 0;
    int m_joinPort = 25900;
    bool m_joinDirect = false;
    std::string m_joinIp;
    sockaddr_in m_joinTarget{};
    float m_local[6] = {0, 0, 0, 0, 0, 0};
    float m_localHp = 100;
    bool m_localAlive = true;
    int m_localWeapon = 0, m_localKills = 0, m_localDeaths = 0;
    int m_localStats[4] = {0, 0, 0, 0};
    int m_skin = 0;                   // operator skin pushed with the "SK" messages (settings.h: SKIN_COUNT)
    int m_ping = -1;                  // client: smoothed round trip to the host (ms)
    float m_statT = 0, m_pingT = 0;
    std::vector<NetPlayer> m_players;
    std::vector<NetBot> m_repBots;
    bool m_repFresh = false;
    std::vector<sockaddr_in> m_peers;
    sockaddr_in m_hostAddr{};
    bool m_haveHost = false;
    sockaddr_in m_bcast{};
    std::vector<sockaddr_in> m_bcastExtra;   // per-adapter subnet broadcasts (a.b.c.255)
};
