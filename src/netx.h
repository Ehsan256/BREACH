#pragma once
// Network extras (items 16-20): pure, socket-free building blocks that Net / the dedicated server / the tests share.
//   * SHA-256 + password challenge hashing (lobby password never travels in clear)
//   * NetPredict: client side prediction + server reconciliation with error smoothing
//   * NetLagHist: per-player position history for host side lag compensation (rewind <= 250 ms)
//   * NetBanList, NetLobbyCtl: ready-up / countdown / map vote / rotation / team balance state machine
//   * RdvEntry + wire helpers for the rendezvous (hole punching) server, see tools/rendezvous.cpp and rdv_proto.h
// Message names used on the wire here: AUTH, DENY password/banned, KICK, LRDY, LVOT, LSTA, NM, RV*, PUNCH, VC (voice, voice.h).
#include <string>
#include <vector>
#include <deque>
#include <cstdint>

// ---------------------------------------------------------------- hashing
std::string netxSha256Hex(const std::string& data);                              // 64 hex chars
std::string netxPasswordProof(const std::string& nonce, const std::string& password);   // first 32 hex chars of sha256(nonce ":" password)
std::string netxMakeNonce(const std::string& secret, unsigned ip, unsigned short port);  // deterministic per client address, 16 hex chars

// ---------------------------------------------------------------- prediction / reconciliation
// A tiny deterministic movement model (planar, acceleration limited). The client applies every input at once (prediction) and keeps it until the
// host's state for that input comes back; then it re-simulates the unacknowledged inputs from the host state (reconciliation). The leftover
// difference between the old and the new predicted position is kept as a decaying visual offset, so a correction never pops.
struct NetPredInput { uint32_t seq = 0; float dt = 0.016f; float wishX = 0, wishZ = 0; };    // wish = desired velocity direction (-1..1)
struct NetPredState { float x = 0, z = 0, vx = 0, vz = 0; };
void netPredStep(NetPredState& s, const NetPredInput& in, float maxSpeed = 6.0f, float accel = 40.0f);

struct NetPredict {
    NetPredState cur;                         // predicted state
    float errX = 0, errZ = 0;                 // visual offset still to be faded out (render at cur + err)
    std::deque<NetPredInput> pending;         // inputs the host has not confirmed yet
    uint32_t nextSeq = 1;
    float maxSpeed = 6.0f, accel = 40.0f;
    float snapDist = 3.0f;                    // a larger error is a teleport / respawn: snap, do not smooth
    uint32_t lastAck = 0;                     // newest host acknowledgement applied; older / duplicate (reordered) host states are ignored
    float lastCorrection = 0;                 // size of the last reconciliation error (metres)
    NetPredInput apply(float dt, float wishX, float wishZ);    // predict one input; returns it (send it to the host)
    void reconcile(uint32_t ackSeq, const NetPredState& server);   // host state AFTER input ackSeq
    void smooth(float dt, float rate = 10.0f);                 // fade the visual offset
    float renderX() const { return cur.x + errX; }
    float renderZ() const { return cur.z + errZ; }
};

// ---------------------------------------------------------------- lag compensation
struct NetLagSample { float t, x, y, z; };
struct NetLagHist {
    std::deque<NetLagSample> h;
    void push(float t, float x, float y, float z, float keep = 1.0f);   // times must grow; samples older than `keep` seconds are dropped
    bool at(float t, float& x, float& y, float& z) const;               // linear interpolation, clamped to the oldest / newest sample
    void clear() { h.clear(); }
};
static const float NET_LAGCOMP_MAX = 0.25f;
// Rewind amount for a shooter with `rttMs` round trip: half the RTT plus the client's interpolation delay, never more than NET_LAGCOMP_MAX.
float netxRewindFor(float rttMs, float interpDelay = 0.1f);
// Ray (origin, dir) vs a vertical capsule standing at (px,py,pz) (feet), radius r, height h. Distance limited to maxDist.
bool netxRayHitsCapsule(float ox, float oy, float oz, float dx, float dy, float dz, float px, float py, float pz, float r, float h, float maxDist);

// Hit plausibility for a hitscan report. `target` is the target's position history (host clock), `nowT` the newest host time, `rttMs` the shooter's
// round trip. The shooter's aim line (position sx,sz + yaw, forward = (-sin yaw, -cos yaw)) must pass within 0.9 m + 12 % of the distance of the target as
// it was `netxRewindFor(rtt)` ago, or of where it is now. `latErr` returns the smaller lateral miss. Only blatant misses (wrong direction) fail.
bool netxLagCompValidate(const NetLagHist& target, float nowT, float rttMs, float sx, float sz, float yaw, float& latErr);

// ---------------------------------------------------------------- ban list (by IPv4 as stored in sockaddr_in.sin_addr.s_addr)
struct NetBanList {
    std::vector<std::pair<unsigned, std::string>> ips;      // (ip, reason)
    bool banned(unsigned ip) const;
    void add(unsigned ip, const std::string& why);
    bool remove(unsigned ip);
    bool load(const char* path);
    bool save(const char* path) const;
};
std::string netxIpToString(unsigned ip);
bool netxStringToIp(const std::string& s, unsigned& ip);

// ---------------------------------------------------------------- lobby control: ready-up, countdown, map vote, rotation, teams
struct NetLobbyPlayer { int id = 0; bool ready = false; int vote = -1; int team = 0; };
struct NetLobbyCtl {
    std::vector<NetLobbyPlayer> p;
    std::vector<int> maps;                    // vote / rotation list (map ids)
    int minPlayers = 1;                       // players needed before a countdown may start
    float countdown = -1;                     // seconds left, -1 = not counting
    float countdownLen = 5.0f;
    bool started = false;                     // set when the countdown reached zero (the caller clears it)
    int rotIndex = 0;
    void add(int id, int team);
    void remove(int id);
    void setReady(int id, bool r);
    bool vote(int id, int mapIdx);            // index into `maps`
    int  winner() const;                      // index into maps: most votes; ties and no votes -> the rotation's next entry
    int  nextMap();                           // winner() map id, advances the rotation, clears the votes
    void clearVotes();
    void update(float dt);                    // start / cancel / run the countdown
    int  readyCount() const;
    int  autoTeam(int teams = 2) const;       // team with the fewest players
    void balance(int teams = 2);              // moves players from the larger team to the smaller until sizes differ by <= 1
    std::string encode() const;               // "LSTA <countdownDs> <winnerIdx> <ready> <total> <votes per map...>"
};
bool netxDecodeLobbyState(const char* line, int& countdownDs, int& winnerIdx, int& ready, int& total, std::vector<int>& votes);

// ---------------------------------------------------------------- rendezvous wire helpers (shared by tools/rendezvous.cpp, Net and the tests)
static const int RDV_DEFAULT_PORT = 25901;
struct RdvEntry { std::string addr; int players = 0, maxPlayers = 8, locked = 0, mapId = 0; std::string name; };   // addr = "ip:port"
std::string rdvEncodeReg(int proto, int players, int maxPlayers, int locked, int mapId, const std::string& name);
bool rdvDecodeReg(const char* line, int& proto, RdvEntry& e);
std::string rdvEncodeHost(const RdvEntry& e);        // "RVH ip:port players max locked map name"
bool rdvDecodeHost(const char* line, RdvEntry& e);
bool rdvParseAddr(const std::string& s, std::string& ip, int& port);     // "a.b.c.d:port"
// Blocking helper used by the join menu: asks the rendezvous server for the host list (timeout in ms). Returns false on socket failure / timeout.
bool rdvQueryList(const std::string& rdvIp, int rdvPort, int proto, std::vector<RdvEntry>& out, int timeoutMs = 1500);

int runNetxTests();   // netx_test.cpp (called from runNetTests and --netxtest), returns failures
