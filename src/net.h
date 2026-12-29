#pragma once

#include <winsock2.h>
#include <string>
#include <functional>
#include <vector>
#include <map>
#include <cstdint>
#include "netx.h"
#include "net_motion.h"
#include "locomotion.h"
#include "net_pvp_snapshot.h"
#include "weapon_presentation.h"
#include "armory_net.h"
#include "match_settings.h"

// Wire protocol version. Bumped whenever a packet layout changes; the host refuses clients that do not send the same one (HELLO) and
// a client refuses a host whose WELCOME carries no / a different one.
    static const int UPG_LINE_MAX = 400;   // longest weapon-upgrade line: one level per weapon slot (128) is ~265 characters
    static const int NET_PROTO = 124;    // 123: Infection Putrid is now the Listener, its poison is halved and the Swapper takes lone humans. 122: the Evolution gun count has its own LCFG field; in 121 it overwrote other rule bits and clients never saw the match start. 121: Infection PUTRID form and its death burst. 120: Hunter's Hour removed; HELION kill shot; Evolution gun count 1..80, nine-kill momentum, more box items. 119: Infection decoy heart removed; Stalkers claw from walls and ceilings; Death Race Hot Potato can no longer be shot off; Infection Leash removed. 118: Infection Alpha removed. 117: Infection antidote gun, siren, UV lamp and corpse nest removed. 116: Death Race side roads stay open on the last lap. 115: Infection Swapper, Leash, Music Box and camping rules. 114: the guns of 113 together with the Evolution formats of 112. 113: VIPER 9, TRIAD, HELION, SKIPJACK; the host checks bursts and charges. 112: Evolution slaps, golden katana, mystery box and boosts (ladder revision in PV, EF lines, four rule bits). 111: four-gun loadouts together with the 110 Death Race formats. 109: stable rebuild; above every number the withdrawn 100-108 builds used. All players need the same build.

// Limits (J12): 8 players max (host + 7 clients, see Net::handle HELLO), after 12 s silence a client body is reserved for 15 s, the host is
// "lost" after 8 s. Vehicle payloads are bounded to 1400 bytes (2048-byte receive buffer). The reliable queue holds NET_REL_MAX unacked messages per peer.
// Bandwidth is NOT capped: the host sends one "B" line per replicated bot to every peer 10x/s (~85 bytes, ~11 lines per datagram), see netEstimateHostBytesPerSec.
static const int NET_MAX_PLAYERS = 8;
static const int NET_REL_MAX = 48;
static const float NET_MOVE_INTERVAL = 1.f / 30;   // "P" snapshots
static const float NET_BOT_TIMEOUT = 3.0f;   // client: a bot absent from the snapshots this long is a ghost and is removed
static const float NET_PLAYER_TIMEOUT = 6.0f; // client: a remote player the host stopped reporting
// A PC that builds a large map answers nothing for up to ~10 s (longer when slow), so silence alone must not end a session quickly.
static const float NET_HOST_SILENCE = 15.0f;     // client: the host said nothing for this long = reconnecting
static const float NET_PEER_SILENCE = 12.0f;     // host: this player is marked disconnected (body stays, slot reserved)
static const float NET_SLOT_GRACE = 45.0f;       // host: the reserved slot is released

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
std::string netRosterTag();
bool netRosterCompatible(const char* line); // Protocol 40 content count also separates intermediate production batches.
const char* netMapError(int map);                                     // null when this map can load on the local PC

// ---- J4: reliable channel (pure, no sockets). Wire: "R <seq> <base> <payload>" and the ack "K <cum> <mask>".
// Sender: numbered messages stay queued until acked and are resent with a growing timeout. `base` is the oldest seq still queued, so a receiver
// can skip a gap left by an overflow / give-up instead of stalling. Receiver: delivers each message exactly once, in order.
struct NetRelTx {
    struct Item { int seq = 0; std::string payload; float sentAt = -1.0f; int tries = 0; };
    std::vector<Item> q;
    int nextSeq = 1;
    int dropped = 0, resends = 0, sent = 0;
    int push(const std::string& payload);                          // returns the seq; a full queue drops the oldest (dropped++)
    void due(float now, std::vector<std::string>& wire);           // wire lines to (re)send now
    void onAck(int cum, unsigned mask);                            // cumulative ack + bit i = seq cum+2+i received
    int pending() const { return (int)q.size(); }
};
struct NetRelRx {
    int expect = 1;
    std::vector<std::pair<int, std::string>> buf;                  // out-of-order messages waiting for the gap to fill (max 32)
    int dups = 0;
    void onData(int seq, int base, const std::string& payload, std::vector<std::string>& deliver);
    void ackFields(int& cum, unsigned& mask) const;
};
std::string netEncodeR(int seq, int base, const std::string& payload);
bool netDecodeR(const char* line, int& seq, int& base, std::string& payload);
std::string netEncodeK(int cum, unsigned mask);
bool netDecodeK(const char* line, int& cum, unsigned& mask);

// ---- J9: synced armor / health / ammo pickups (host owns them, ids 1..65000)
struct NetPickup { int id = 0, type = 0; float x = 0, y = 0, z = 0; int life = 0; int armor = 0; };    // life in deciseconds, armor points
std::string netEncodeU(const NetPickup& p);
bool netDecodeU(const char* line, NetPickup& out);

// ---- J4: critical events carried on the reliable channel
// ---- host-authoritative match state (wave, zombies left, score, kills, round clock, difficulty, intermission). Wire: "M <seq> ..."
struct NetMatch {
    int seq = 0, wave = 0, toSpawn = 0, score = 0, kills = 0;
    int clear = 0, clearT = 0;            // intermission: wave cleared flag, countdown in deciseconds
    int diff = 0, mode = 0, killGoal = 0;
    int elapsed = 0;                      // round clock, deciseconds since the run started
    int alive = 0, boss = 0, over = 0;    // live enemies, boss pending, match over
    int zEvent=0,zProgress=0,zTime=0,zReward=0;
    float zx=0,zy=0,zz=0;
};
std::string netEncodeM(const NetMatch& m);
bool netDecodeM(const char* line, NetMatch& out);

enum NetEvType { NETEV_NUKE = 1, NETEV_DEATH = 2, NETEV_WAVE = 3 };
struct NetEvent { int type = 0, a = 0, b = 0; };
std::string netEncodeEV(const NetEvent& e);
bool netDecodeEV(const char* line, NetEvent& out);

// ---- J10: network statistics as plain data (an overlay can print netStatsLine)
struct NetStats {
    int ping = -1;                 // ms (client: smoothed round trip, host: 0, -1 unknown)
    int jitter = 0;                // ms, smoothed |rtt - ping|
    float lossPct = -1.0f;         // % of the last ping probes that never came back (client only, -1 unknown)
    float txBytes = 0, rxBytes = 0, txPkts = 0, rxPkts = 0;      // per second, 1 s window
    int relPending = 0, relResent = 0, relDropped = 0;           // reliable queue depth / total resends / messages given up
};
std::string netStatsLine(const NetStats& s);
void netBroadcastTargets(int port, std::vector<sockaddr_in>& out, std::vector<in_addr>& localAddresses);
void netSendDiscoveryMulticast(SOCKET socket, int port, const std::vector<in_addr>& interfaces, const std::string& query);
float netLossFromProbes(const std::vector<std::pair<float, bool>>& probes, float now);   // (sentAt, answered); probes younger than 2 s are not counted
float netEstimateHostBytesPerSec(int players, int bots);        // J12: coarse bandwidth model of the host's send load
int runNetTests();                                              // headless: Breach.exe --nettest --mute  (net_test.cpp), returns failures
int runTeamSelectionTests();                                    // real UDP regression, included in --lobbytest

enum NetRole { NET_OFF = 0, NET_HOST, NET_CLIENT };
enum NetStatus { NET_IDLE = 0, NET_SEARCHING, NET_READY, NET_FAILED, NET_LOST };

struct NetPlayer {
    bool disconnected=false; // Host keeps the vulnerable body and reserved slot during reconnect grace.
    bool huntVisible=true;        // Hidden Hunt actors retain public roster identity, never their pose.
    float huntSeen=0;
    uint32_t huntHideSeq=0;
    bool antiAirEquipped=false;   // Host-owned launcher state; ordinary firearm reports are blocked.
    bool gunshipLocked=false;      // Host owns seated position and rejects firearm reports while linked.
    WeaponPresentation presentation;
    LocoState loco; bool hasLoco=false;    // owner's movement state, presentation only
    armory::WeaponConfig armoryConfig;
    bool armoryConfigured=false;
    // Host-accepted loadout descriptor ("LD"): request it answers, the life it was made in and (host) when that life's class was issued.
    std::string loadout; unsigned loadoutReq=0; int loadoutLife=0, loadoutEpoch=0; float loadoutSpawnAt=0;
    int pvpLife=0, ownerLife=0;
    NetMotion motion;
    uint32_t moveSeq=0; double moveTime=0;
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
    int attach = 0;                                        // packAttach() of the current weapon (weapon_logic.h), 0 from older peers
    int skin = 0;                                          // operator skin (settings.h: SKIN_COUNT), shared via "SK" messages
    int level = 1, title = 0, emblem = 0, charm = -1;      // profile identity (progression.h), shared via "LV" messages
    sockaddr_in addr{};      // host side: where this remote player's packets come from
};

#include "net_handoff.h"

struct NetBot {
    int pvpId=0, pvpTeam=0, pvpWeapon=0, pvpSkin=0, pvpLife=0;
    int coopId=0;
    int creature=-1, phase=0, attack=0;
    float maxhp=0, tx=0, tz=0, recover=0, armor=0, charge=0, recoverMax=0;
    int id = 0, face = 0;
    int zkind = -1;             // -1 soldier, 0 shambler, 1 runner, 2 brute, 3 spitter, 4 tank, 5 exploder, 6 crawler, 7 host, 8 volatile, 9 anchor, 10 teleporter
    int type = 0;               // soldier type (EnemyType in game.h: 0 rifleman, 1 heavy, 2 sniper, 3 rusher, 4 medic, 5 boss); unknown -> rifleman
    float tele = 0;             // special attack telegraph progress 0..1 (sniper laser, boss wind-up, spit, charge)
    float x = 0, y = 0, z = 0, yaw = 0, hp = 100;
    bool alive = true;
    float muzzle = 0;
    // operator bots (pvpId / coopId): movement state, aim pitch and held-weapon presentation
    bool hasLoco=false; LocoState loco; float pitch=0; WeaponPresentation pose;
    float seen = 0;             // client: realNow() of the last snapshot line that mentioned this bot (ghost cleanup, NetBotRepl::prune)
};

// ---- client side replica of the host's bot list. Pure (no sockets) so the ghost-cleanup rules are unit tested.
// Snapshots are unreliable: any bot missing from them for `timeout` seconds is gone (killed + despawned on the host while the packets
// that said so were lost). Kills are also sent reliably ("BD"); a tombstone keeps a late / reordered "alive" snapshot from resurrecting it.
struct NetBotRepl {
    std::vector<NetBot> bots;
    std::vector<std::pair<int, float>> tomb;      // (bot id, time of death notice)
    bool fresh = false, haveTick = false;
    int lastTick = 0, ghostsPruned = 0, staleDropped = 0;
    bool acceptTick(int tick);                    // false = the whole datagram is older than one already applied (reordered / duplicated late)
    bool onLine(const char* line, float now);     // "B ..." line; false if malformed / tombstoned
    void markDead(int id, float now);             // "BD id"
    int prune(float now, float timeout, float tombKeep = 20.0f);   // returns the number of bots dropped
    void clear() { bots.clear(); tomb.clear(); fresh = haveTick = false; lastTick = 0; }
};
std::string netEncodeB(const NetBot& b);
float netSnapshotAge(float seen); // elapsed wall time in the replica's receive-clock domain
// Packs `lines` into datagrams of at most maxBytes, each starting with `header` (if any), lines separated by newlines.
std::vector<std::string> netPackLines(const std::vector<std::string>& lines, const std::string& header, size_t maxBytes = 1000);

extern bool g_netNeedPassword;   // net.cpp: the last join was refused with AUTH and no password was set

class Net {
    friend int runTeamSelectionTests();
    friend int runArmoryNetTests(Game&);
    friend int runReconnectTests(Game&);
    friend int runExtractionNetTests(Game&);
    friend int runBodyTests(Game&);
    friend int runLoadoutTests(Game&);
public:
    bool huntActive=false;
    std::function<bool(int,Vec3&,float&,float&,int&)> huntMoveGate;
    std::function<bool(int,int)> huntVisibility, huntVoiceGate;
    std::function<std::string(int,const std::string&)> huntFilter;
    void setAssignedTeam(int player,int team);
    void sendHunt(const std::string& line,bool reliable=true,int recipient=0);
    std::vector<std::string> evHunt;
    // Host-owned lobby configuration. Received only from the authenticated host.
    int sessionMode=0, sessionPvp=0, sessionDifficulty=1, sessionBots=0;
    bool sessionStarted=false, sessionFresh=false;
    unsigned sessionRevision=0;
    matchset::Config sessionRules;
    void configureSession(int map,bool coop,int zombie,int mode,int pvp,int difficulty,int bots,bool started,const matchset::Config& rules);
    bool host(int port, bool coop, int mapId, const std::string& name);
    void beginJoin(int port, const char* ip, const std::string& name);
    bool reconnectTransport(); // Same Game state; never sends BYE or grants a new life.
    bool reconnectPending=false;
    NetPlayer reconnectState;
    void sendSquad(const std::string& line,int team,bool reliable=true);
    void leave();                                                      // a host tells its clients first ("HBYE"), a client tells the host ("BYE")
    // client: a session we had joined is over for good (host left, link not recovered, kicked). A failed join attempt is not one.
    bool sessionEnded() const { return m_role==NET_CLIENT && m_joined && (m_status==NET_FAILED || (m_status==NET_LOST && !kickedText.empty())); }
    void update(float now);
    bool beginHandoff(int candidate,const std::string& payload);
    bool handoffBusy() const { return m_handoff.phase!=0; }
    std::string handoffStatus;
    std::function<bool()> handoffReady;
    std::function<bool(const std::string&)> handoffValidate;
    bool handoffPromoted=false,handoffRetired=false,handoffChanged=false;
    std::string handoffPayload;

    void pushLocal(float x, float y, float z, float yaw, float pitch, float hp,
                   bool alive, int weapon, int kills, int deaths);
    void setLocalStats(int headshots, int shots, int hits, int score);   // shared with the other players via "S" messages (scoreboard)
    void resetMatchStats();                                           // clear match counters without touching lifetime profile identity
    bool applyPvpRematch(int map,const std::vector<NetLobbyPlayer>& roster); // trusted Game transition; keeps sockets/identity/password
    bool applyPvpTeam(int id,int team); // trusted authoritative snapshot/action; never an owner movement preference
    bool setPreferredTeam(int team);                                  // BLUE=0 / RED=1, before joining or while hosting the lobby
    int preferredTeam() const { return m_preferredTeam; }
    void setLocalAttach(int packed) { m_localAttach = packed & 15; }    // appended to the "P" packet (B3)
    void setLocalPresentation(const WeaponPresentation& p) { m_localPresentation=validWeaponPresentation(p)?p:WeaponPresentation(); }
    void setLocalLoco(const LocoState& s) { m_localLoco=s; m_hasLocalLoco=true; }   // appended to "P"; never gameplay
    void setLocalArmory(const armory::WeaponConfig& c);
    std::function<armory::WeaponConfig(int weapon)> localArmory; // deployed state only; called at hit creation
    std::function<bool(int shooter,const armory::WeaponConfig&)> armoryGate; // host mode policy, no account ownership claims
    static float steadyNow();   // the transport clock (loadout spawn window)
    void hostSetLoadout(int id,int life,unsigned req,const std::string& token);   // host -> everyone, reliable; repeated with the roster stats
    void setLocalSkin(int skin);                                        // shared via "SK" messages (operator skins)
    void setLocalIdent(int level, int title, int emblem, int charm);    // shared via "LV" messages (level / title in lobby + scoreboard)
    void sendToPlayer(int id, const std::string& line);                 // host -> one client, reliable (killcam data)
    std::vector<std::string> evKc;                                      // client: "KC" killcam lines from the host (bounded)
    void sendBots(const std::vector<NetBot>& b);
    void sendMatch(NetMatch m, bool reliable);                         // host -> clients; stamps m.seq
    int peersJoinedCount() const { return m_joinedTotal; }              // host: grows with every new client (send the match state at once)
    void sendBotDead(int botId);                                       // host -> all clients, reliable: this bot died (snapshots are lossy)
    void setTestImpairment(float loss, float dup, unsigned seed = 1);  // tests only: drop / duplicate outgoing datagrams
    void hitBot(int botId, float dmg, bool head, bool cleave=false, int weapon=-1);
    bool katanaBotAccept(int shooter,int botId,const Vec3& position,float damage);
    NetPlayer* findById(int id) { return find(id); }
    const NetPlayer* findById(int id) const { for(const auto& p:m_players)if(p.id==id)return &p;return nullptr; }
    void hitPlayer(int targetId, float dmg, bool head, bool cleave=false, int weapon=-1);
    std::function<bool(int,Vec3&)> vehiclePose; // host-owned seats preserve owner aim, never owner position
    std::function<bool(int)> playerPoseGate; // host holds a relocated body until its owner acknowledges
    uint32_t localMoveSequence() const { return m_moveSeq; }
    void relocatePlayer(int id,const Vec3& pos,float yaw);
    std::function<bool(int shooter,int target,float yaw,float pitch)> meleeContact; // host capsule, arc, cover and bounded rewind for knife/claws
    std::function<bool(int shooter,int target)> meleeCover; // host Game checks actual solid cover before katana damage
    std::function<bool(int,float,float,float)> damageAuthority; // optional mode-owned health resolution
    void damageClient(int targetId, float dmg, float sx, float sz);
    bool blastEligible(int owner, int target,int ownerTeam=-1) const;
    void blastHit(int owner,int target,float damage,float x,float z,int ownerTeam=-1,int weapon=-1);
    struct ThrowableEvent { int sender=0; std::string line; };
    std::vector<ThrowableEvent> evThrowable;
    void sendThrowable(const std::string& line,bool reliable=true,int recipient=0);
    int reliablePendingMax() const;
    unsigned generation=0;

    // team power-ups / projectile replication (host sends, clients receive)
    void sendPowerups(const std::vector<NetPU>& v);
    void sendDrop(const NetDrop& d);
    void requestPickup(int dropId);                  // client -> host ("G")
    void sendProjs(const std::vector<NetProj>& v);

    // reliable channel (J4) / pickup sync (J9) / events
    void sendEvent(const NetEvent& e);                               // host -> all clients, reliable
    void sendPickup(const NetPickup& p, bool reliable);              // host -> all clients (spawn reliable, refresh not)
    void sendPickupGone(int id, int exceptPlayer);                   // host -> clients, reliable
    void sendPickupGrant(int playerId, int id);                      // host -> one client, reliable
    void claimPickup(int id);                                        // client -> host, reliable
    // ---- extras (netx.h): password / kick / ban / ready-up / vote / rendezvous / lag compensation / voice / map rotation
    void setPassword(const std::string& pw) { m_password = upperPw(pw); }       // host: "" = open lobby. Clients prove knowledge via sha256(nonce:pw), the password never travels in clear
    bool locked() const { return !m_password.empty(); }
    void setJoinPassword(const std::string& pw) { m_joinPw = upperPw(pw); }     // client: used when the host answers HELLO with AUTH
    void setMaxPlayers(int n) { m_maxPlayers = n < 2 ? 2 : (n > NET_MAX_PLAYERS ? NET_MAX_PLAYERS : n); }
    int maxPlayers() const { return m_maxPlayers; }
    bool kick(int playerId, bool ban, const std::string& reason);      // host: tell the client, drop it (ban = also refuse its IP). false = no such remote player
    NetBanList bans;                                                   // host: banned IPv4 addresses
    NetLobbyCtl lobbyCtl;                                              // host: ready flags, countdown, votes (synced from the roster every update)
    struct LobbyRep { int countdownDs = -1, winner = -1, ready = 0, total = 0; std::vector<int> votes; bool fresh = false; } repLobby;   // client: newest "LSTA"
    void lobbySetReady(bool r);                                        // local player: host sets it directly, client sends "LRDY"
    void lobbyVote(int mapIdx);                                        // local player votes for lobbyCtl.maps[mapIdx]
    void announceNextMap(int mapId);                                   // host -> clients (reliable "NM"): the server is switching maps, rejoin
    int evNextMap = -1;                                                // client: map id announced by the host (-1 none), consumed by game_net.cpp
    std::string kickedText;                                            // client: set when the host kicked / banned us
    std::string hostAddrText() const;                                  // client: "a.b.c.d" of the host (for the automatic rejoin)
    int hostPort() const;
    // rendezvous (tools/rendezvous.cpp): a host registers itself; a client joins through the server and both punch the NAT
    void setRendezvous(const std::string& ip, int port) { m_rdvOn = !ip.empty(); if (m_rdvOn) { m_rdvAddr = rdvAddrOf(ip, port); } m_rdvT = 0; }
    void beginJoinRdv(const std::string& rdvIp, int rdvPort, const std::string& hostAddr, const std::string& name);
    int rdvRegistrations() const { return m_rdvSent; }
    // lag compensation (host): per player position history, hitscan hits get a plausibility check against the rewound position
    void setLagComp(bool on) { m_lagComp = on; }
    bool rewindPos(int playerId, float secondsAgo, float& x, float& y, float& z) const;
    int lagCompChecked = 0, lagCompRejected = 0;
    // voice chat relay (voice.h): client -> host "VC ch seq b64", host -> clients "VC ch seq b64 src". Frames land in evVoice.
    struct EvVoice { int src = 0, ch = 0; uint32_t seq = 0; std::vector<uint8_t> frame; };
    std::vector<EvVoice> evVoice;                                      // bounded
    void sendVoice(int ch, uint32_t seq, const std::vector<uint8_t>& frame);   // local talker
    int voiceDropped = 0, voiceRelayed = 0;                            // host counters (rate limit / relay)
    static std::string upperPw(std::string s) { for (auto& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }   // passwords are case-insensitive (the menu keyboard only types capitals)
    static sockaddr_in rdvAddrOf(const std::string& ip, int port);

    NetStats stats() const;
    // lobby browser (lobby.h): the host keeps the body of its "LI" info packet here and answers "LQ <proto> <token>" with "LI <token> <body>"
    void setLobbyBody(const std::string& b) { m_lobbyBody = b; }
    std::string lanAddress() const;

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
    std::vector<NetBot>& replBots() { return m_bots.bots; }
    bool replFresh() const { return m_bots.fresh; }
    void clearReplFresh() { m_bots.fresh = false; }
    const NetBotRepl& botRepl() const { return m_bots; }
    NetMatch repMatch;                                // client: newest host match state (older / duplicate datagrams are ignored)
    bool repMatchFresh = false;

    struct EvHitBot { int bot = 0; int shooter = 0; float dmg = 0; bool head = false, cleave = false;
        int weapon=0, epoch=0, life=0; armory::WeaponConfig armoryConfig; };
    struct EvHitPlayer { int shooter = 0, target = 0; float dmg = 0; bool head = false; };
    struct EvDamage { float dmg = 0, sx = 0, sz = 0; };
    std::vector<EvHitBot> evHitBots;
    std::vector<EvHitPlayer> evHitPlayers;
    std::vector<EvDamage> evDamage;
    struct EvPickup { int player = 0, drop = 0; };
    std::vector<EvPickup> evPickups;                 // host: pickup requests from clients
    struct EvClaim { int player = 0, id = 0; };
    std::vector<EvClaim> evPickupClaims;             // host: reliable pickup claims
    std::vector<NetPickup> evPickupStates;           // client: spawn / refresh of host pickups
    std::vector<int> evPickupGone, evPickupGrants;   // client: removals / "you may take it"
    // PvP (pvp.h): the host vetoes / credits hits through these hooks; "PV" state, "PS" spawn and "PK" kill lines ride to the clients
    std::function<bool(int shooter, int target, float dmg, bool head, int weapon)> hitGate;   // host validates source weapon and resolves damage
    std::function<void(int killer, int victim, bool head)> killHook;              // host: a player died to another player's hit
    // weapon upgrades (upgrade.h): "UP ..." lines on the reliable channel. Host: requests (player = sender id). Client: host answers / level tables (player = 0)
    struct EvUpg { int player = 0; std::string line; };
    std::vector<EvUpg> evUpg;
    void sendUpg(int playerId, const std::string& line);   // host -> one client (playerId > 0) or every client (0), reliable
    void requestUpg(const std::string& line);              // client -> host, reliable
    std::vector<std::string> evPvp;                  // client: PvP lines from the host (bounded)
    // co-op revive (revive.h): host -> clients "VR ..." state lines (reliable on change, unreliable refresh); client -> host "VH <target> <0|1>" hold reports
    std::vector<std::string> evRevive;               // client: VR lines from the host (bounded)
    struct EvReviveHold { int player = 0, target = 0; bool on = false; };
    std::vector<EvReviveHold> evReviveHold;          // host: hold-F reports from clients (bounded)
    void sendRevive(const std::string& line, bool reliable);
    void sendReviveHold(int target, bool on);
    void sendPvp(const std::string& line, bool reliable);   // host -> all clients
    // extra modes (modes.h): client -> host "MI ..." input lines (hold E, streak key); host: hit on a player from a sentry
    struct EvModeIn { int player = 0; std::string line; };
    std::vector<EvModeIn> evModeIn;                  // host: MI lines from clients (bounded)
    std::vector<std::string> evExtraction; // XR campaign, XH hazards, XG/XS ammo and XC supplies; authenticated host only
    void sendExtraction(const std::string& line,bool reliable);
    void sendModeInput(const std::string& line);     // client -> host, reliable
    void hostInjectHit(int shooter, int target, float dmg);   // host: apply a server-side hit through the normal HP path
    void setFfa(bool on) { m_ffa = on; }             // free-for-all: team tags do not protect from friendly hits
    bool ffa() const { return m_ffa; }
    bool pvpHealth=false;
    int pvpEpoch=0;
    std::vector<NetEvent> evReliable;                // client: nuke / death / wave events (bounded)
    std::vector<NetDrop> evDrops;                    // client: drop spawn / refresh / remove / picked events
    std::vector<NetPU> repPU;                        // client: latest team active list
    bool repPUFresh = false;
    std::vector<NetProj> repProjs;                   // client: latest enemy projectile snapshot
    bool repProjsFresh = false;

private:
    bool requireMap(int map); // refuses unavailable maps before their IDs/events enter gameplay
    bool openSocket(int port, bool exclusive = false);
    void setBroadcastPort(int port);
    void sendDiscovery(const std::string& s);
    void sendTo(const sockaddr_in& a, const std::string& s);
    void sendHost(const std::string& s);
    void sendRel(const sockaddr_in& a, const std::string& payload);
    void sendRelAll(const std::string& payload);
    struct RelPeer { sockaddr_in addr{}; NetRelTx tx; NetRelRx rx; };
    RelPeer* relFor(const sockaddr_in& a, bool create);
    void relDrop(const sockaddr_in& a);
    void relTick(float now);
    void noteDeath(int id);
    void sendAllPeers(const std::string& s);
    void sendLinesAllPeers(const std::vector<std::string>& lines, const std::string& header = std::string());
    void sendLinesTo(const sockaddr_in& a, const std::vector<std::string>& lines, const std::string& header = std::string());
    bool isPeer(const sockaddr_in& a) const;
    NetPlayer* findByAddr(const sockaddr_in& a);
    void removePlayerByIndex(size_t i, const char* why);
    void handle(const char* line, const sockaddr_in& from, float now);
    void addPlayerLine(const std::string& line, float now, const sockaddr_in* from);
    NetPlayer* find(int id);
    void hostPlayerState();
    void joinTick();
    void sendReconnectState(const NetPlayer& player);
    bool handoffHandle(const char* line,const sockaddr_in& from,float now);
    void handoffTick(float now);
    void handoffAdopt();
    void handoffAbort();
    NetHandoffState m_handoff;

    SOCKET m_sock = INVALID_SOCKET;
    int m_role = NET_OFF;
    int m_id = 0;
    int m_team = 0;
    int m_preferredTeam = -1;                    // internal callers may leave auto assignment; player menus always choose BLUE or RED
    int m_nextId = 2;
    bool m_coop = true;
    int m_map = 0;
    int m_zombie = 0;
    bool m_ffa = false;
    int m_status = NET_IDLE;
    std::string m_statusText;
    std::string m_name = "PLAYER";
    std::string m_resumeToken;
    std::map<int,std::string> m_resumeKeys;
    float m_reconnectStarted=0,m_reconnectNext=0;
    float m_sendT = 0, m_botT = 0, m_lastHost = 0, m_lastNow = 0;
    uint32_t m_moveSeq=0;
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
    int m_ident[4] = {1, 0, 0, -1};   // level, title, emblem, charm pushed with the "LV" messages
    int m_ping = -1;                  // client: smoothed round trip to the host (ms)
    float m_statT = 0, m_pingT = 0;
    std::vector<NetPlayer> m_players;
    NetBotRepl m_bots;
    bool m_haveMatch = false;
    int m_botTick = 0, m_matchSeq = 0, m_joinedTotal = 0;
    int m_sessionJoined=-1;
    std::string m_sessionBody;
    float m_tLoss = 0, m_tDup = 0; unsigned m_tSeed = 1;
    std::vector<sockaddr_in> m_peers;
    sockaddr_in m_hostAddr{};
    bool m_haveHost = false;
    bool m_joined = false;                   // client: this session answered WELCOME
    bool m_mapSwitch = false;                // host: "NM" announced, the next leave() only rebuilds the socket
    sockaddr_in m_bcast{};
    std::vector<RelPeer> m_rel;              // host: one per peer; client: at most one (the host)
    int m_localAttach = 0;
    WeaponPresentation m_localPresentation;
    LocoState m_localLoco; bool m_hasLocalLoco=false;
    armory::WeaponConfig m_localArmory;
    armory::WeaponConfig localArmoryConfig(int weapon) const;
    bool acceptArmory(int shooter,const armory::WeaponConfig&) const;
    std::vector<std::pair<float, bool>> m_probes;   // client ping probes (sentAt, answered)
    unsigned long long m_probeTicks[24] = {};
    int m_jitter = 0;
    long long m_txB = 0, m_rxB = 0, m_txP = 0, m_rxP = 0;
    long long m_winTxB = 0, m_winRxB = 0, m_winTxP = 0, m_winRxP = 0;
    float m_winT = 0;
    NetStats m_stats;
    NetPvpAssembly m_pvpAssembly;
    std::string m_lobbyBody;
    std::vector<in_addr> m_lanAddresses;
    // extras state
    std::string m_password, m_joinPw, m_secret = "breach", m_authNonce;
    int m_maxPlayers = NET_MAX_PLAYERS;
    std::map<unsigned, std::pair<float, int>> m_pwFail;      // host: ip -> (window start, failed attempts)
    float m_lobbyT = 0;
    bool m_rdvOn = false; sockaddr_in m_rdvAddr{}; float m_rdvT = 0; int m_rdvSent = 0;
    std::string m_rdvHostTarget;                             // client phase 3: "ip:port" asked of the rendezvous server
    bool m_lagComp = true;
    std::map<int, NetLagHist> m_hist;
    struct CleaveWindow {
        int epoch=-1,life=-1;
        float started=-1000,yaw=0;
        Vec3 origin;
        std::vector<int> victims;
    };
    std::map<int,CleaveWindow> m_cleave;
    bool katanaAccept(NetPlayer* shooter,NetPlayer* target,float damage,bool head,bool cleave,float now);
    struct VoiceRate { float tokens = 8, last = -1; };
    std::map<int, VoiceRate> m_voiceRate;
    void recordHistory(float now);
    bool lagCompAccept(NetPlayer* sp, NetPlayer* tp, float now);
    void relayVoice(const std::string& line, int srcId, int ch, const sockaddr_in* except);
    std::vector<sockaddr_in> m_bcastExtra;   // per-adapter subnet broadcasts (a.b.c.255)
};
