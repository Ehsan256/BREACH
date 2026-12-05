// Network extras: see netx.h. No dependency on Game / GL so tools/rendezvous.cpp can link this file on its own.
#include "netx.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include "test_net_lock.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>

// ---------------------------------------------------------------- SHA-256
namespace {
struct Sha256 {
    uint32_t h[8]; uint64_t len = 0; uint8_t buf[64]; size_t n = 0;
    static uint32_t rotr(uint32_t x, int k) { return (x >> k) | (x << (32 - k)); }
    Sha256() { static const uint32_t i[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; memcpy(h, i, sizeof(h)); }
    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void add(const uint8_t* p, size_t k) {
        len += k;
        while (k) { size_t c = std::min(k, 64 - n); memcpy(buf + n, p, c); n += c; p += c; k -= c; if (n == 64) { block(buf); n = 0; } }
    }
    std::string finish() {
        uint64_t bits = len * 8; uint8_t pad = 0x80; add(&pad, 1); pad = 0;
        while (n != 56) add(&pad, 1);
        uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
        add(l, 8);
        char out[65];
        for (int i = 0; i < 8; i++) snprintf(out + i * 8, 9, "%08x", h[i]);
        return out;
    }
};
}

std::string netxSha256Hex(const std::string& data) { Sha256 s; s.add((const uint8_t*)data.data(), data.size()); return s.finish(); }
std::string netxPasswordProof(const std::string& nonce, const std::string& password) { return netxSha256Hex(nonce + ":" + password).substr(0, 32); }
std::string netxMakeNonce(const std::string& secret, unsigned ip, unsigned short port) {
    char b[64]; snprintf(b, sizeof(b), "%s/%u/%u", secret.c_str(), ip, (unsigned)port);
    return netxSha256Hex(b).substr(0, 16);
}

// ---------------------------------------------------------------- prediction
void netPredStep(NetPredState& s, const NetPredInput& in, float maxSpeed, float accel) {
    float wx = std::max(-1.0f, std::min(1.0f, in.wishX)), wz = std::max(-1.0f, std::min(1.0f, in.wishZ));
    float l = std::sqrt(wx * wx + wz * wz);
    if (l > 1.0f) { wx /= l; wz /= l; }
    float tx = wx * maxSpeed, tz = wz * maxSpeed;
    float dx = tx - s.vx, dz = tz - s.vz, dl = std::sqrt(dx * dx + dz * dz), step = accel * in.dt;
    if (dl <= step || dl < 1e-6f) { s.vx = tx; s.vz = tz; } else { s.vx += dx / dl * step; s.vz += dz / dl * step; }
    s.x += s.vx * in.dt; s.z += s.vz * in.dt;
}
NetPredInput NetPredict::apply(float dt, float wishX, float wishZ) {
    NetPredInput in; in.seq = nextSeq++; in.dt = dt; in.wishX = wishX; in.wishZ = wishZ;
    netPredStep(cur, in, maxSpeed, accel);
    pending.push_back(in);
    if (pending.size() > 128) pending.pop_front();
    return in;
}
void NetPredict::reconcile(uint32_t ackSeq, const NetPredState& server) {
    if (ackSeq <= lastAck) return;                                      // reordered / duplicate host state: replaying from it would drop already confirmed inputs
    lastAck = ackSeq;
    float ox = cur.x, oz = cur.z;
    while (!pending.empty() && pending.front().seq <= ackSeq) pending.pop_front();
    NetPredState s = server;
    for (auto& in : pending) netPredStep(s, in, maxSpeed, accel);       // replay what the host has not seen yet
    float ex = ox - s.x, ez = oz - s.z, e = std::sqrt(ex * ex + ez * ez);
    lastCorrection = e;
    cur = s;
    if (e > snapDist) { errX = errZ = 0; }                             // teleport / respawn: no smoothing
    else { errX += ex; errZ += ez; }                                    // keep what the player saw, fade it out in smooth()
}
void NetPredict::smooth(float dt, float rate) {
    float k = 1.0f - std::exp(-rate * dt);
    errX -= errX * k; errZ -= errZ * k;
    if (std::fabs(errX) < 1e-4f) errX = 0;
    if (std::fabs(errZ) < 1e-4f) errZ = 0;
}

// ---------------------------------------------------------------- lag compensation
void NetLagHist::push(float t, float x, float y, float z, float keep) {
    if (!h.empty() && t <= h.back().t) { h.back() = {h.back().t, x, y, z}; return; }
    h.push_back({t, x, y, z});
    while (h.size() > 2 && t - h.front().t > keep) h.pop_front();
}
bool NetLagHist::at(float t, float& x, float& y, float& z) const {
    if (h.empty()) return false;
    if (t <= h.front().t) { x = h.front().x; y = h.front().y; z = h.front().z; return true; }
    if (t >= h.back().t) { x = h.back().x; y = h.back().y; z = h.back().z; return true; }
    size_t lo = 0, hi = h.size() - 1;
    while (hi - lo > 1) { size_t m = (lo + hi) / 2; if (h[m].t <= t) lo = m; else hi = m; }
    const NetLagSample &a = h[lo], &b = h[hi];
    float k = (t - a.t) / std::max(1e-6f, b.t - a.t);
    x = a.x + (b.x - a.x) * k; y = a.y + (b.y - a.y) * k; z = a.z + (b.z - a.z) * k;
    return true;
}
float netxRewindFor(float rttMs, float interpDelay) {
    float r = std::max(0.0f, rttMs) * 0.0005f + interpDelay;
    return std::min(NET_LAGCOMP_MAX, r);
}
bool netxRayHitsCapsule(float ox, float oy, float oz, float dx, float dy, float dz, float px, float py, float pz, float r, float h, float maxDist) {
    float dl = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dl < 1e-6f) return false;
    dx /= dl; dy /= dl; dz /= dl;
    // sample the capsule axis (feet+r .. feet+h-r) and take the closest approach of the ray to the segment
    float a0 = py + r, a1 = std::max(a0, py + h - r), best = 1e9f;
    for (int i = 0; i <= 8; i++) {
        float cy = a0 + (a1 - a0) * i / 8.0f;
        float vx = px - ox, vy = cy - oy, vz = pz - oz;
        float t = vx * dx + vy * dy + vz * dz;
        if (t < 0 || t > maxDist) continue;
        float qx = vx - dx * t, qy = vy - dy * t, qz = vz - dz * t;
        best = std::min(best, std::sqrt(qx * qx + qy * qy + qz * qz));
    }
    return best <= r;
}

bool netxLagCompValidate(const NetLagHist& target, float nowT, float rttMs, float sx, float sz, float yaw, float& latErr) {
    float fx = -std::sin(yaw), fz = -std::cos(yaw);
    float best = 1e9f; bool ok = false;
    float ago[2] = {netxRewindFor(rttMs), 0.0f};
    for (int k = 0; k < 2; k++) {
        float x, y, z;
        if (!target.at(nowT - ago[k], x, y, z)) continue;
        float vx = x - sx, vz = z - sz, along = vx * fx + vz * fz;
        float dist = std::sqrt(vx * vx + vz * vz);
        if (dist < 1.2f) { best = 0; ok = true; continue; }           // point blank: any aim is fine
        if (along <= 0) continue;
        float lat = std::fabs(vx * fz - vz * fx);
        best = std::min(best, lat);
        if (lat <= 0.9f + 0.12f * dist) ok = true;
    }
    latErr = best;
    return ok;
}

// ---------------------------------------------------------------- ban list
bool NetBanList::banned(unsigned ip) const { for (auto& b : ips) if (b.first == ip) return true; return false; }
void NetBanList::add(unsigned ip, const std::string& why) { if (!banned(ip)) ips.push_back({ip, why}); }
bool NetBanList::remove(unsigned ip) {
    for (size_t i = 0; i < ips.size(); i++) if (ips[i].first == ip) { ips.erase(ips.begin() + i); return true; }
    return false;
}
std::string netxIpToString(unsigned ip) { char b[32]; snprintf(b, sizeof(b), "%u.%u.%u.%u", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, (ip >> 24) & 255); return b; }
bool netxStringToIp(const std::string& s, unsigned& ip) {
    unsigned a, b, c, d; char tail;
    if (sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false;
    ip = a | (b << 8) | (c << 16) | (d << 24);
    return true;
}
bool NetBanList::save(const char* path) const {
    FILE* f = fopen(path, "wb"); if (!f) return false;
    for (auto& b : ips) fprintf(f, "%s %s\n", netxIpToString(b.first).c_str(), b.second.c_str());
    fclose(f); return true;
}
bool NetBanList::load(const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) return false;
    char l[256];
    while (fgets(l, sizeof(l), f)) {
        char ip[64] = {0}, why[160] = {0}; unsigned v;
        if (sscanf(l, "%63s %159[^\r\n]", ip, why) >= 1 && netxStringToIp(ip, v)) add(v, why);
    }
    fclose(f); return true;
}

// ---------------------------------------------------------------- lobby control
void NetLobbyCtl::add(int id, int team) { for (auto& q : p) if (q.id == id) return; NetLobbyPlayer n; n.id = id; n.team = team; p.push_back(n); }
void NetLobbyCtl::remove(int id) { for (size_t i = 0; i < p.size(); i++) if (p[i].id == id) { p.erase(p.begin() + i); return; } }
void NetLobbyCtl::setReady(int id, bool r) { for (auto& q : p) if (q.id == id) q.ready = r; }
bool NetLobbyCtl::vote(int id, int mapIdx) {
    if (mapIdx < 0 || mapIdx >= (int)maps.size()) return false;
    for (auto& q : p) if (q.id == id) { q.vote = mapIdx; return true; }
    return false;
}
int NetLobbyCtl::winner() const {
    if (maps.empty()) return -1;
    std::vector<int> n(maps.size(), 0);
    for (auto& q : p) if (q.vote >= 0 && q.vote < (int)maps.size()) n[q.vote]++;
    int best = 0, bi = -1;
    for (size_t i = 0; i < n.size(); i++) if (n[i] > best) { best = n[i]; bi = (int)i; }
    if (bi < 0) return rotIndex % (int)maps.size();
    // tie: the tied entry that comes first after the rotation pointer wins
    for (size_t k = 0; k < maps.size(); k++) { int i = (rotIndex + (int)k) % (int)maps.size(); if (n[i] == best) return i; }
    return bi;
}
int NetLobbyCtl::nextMap() {
    int w = winner();
    if (w < 0) return -1;
    rotIndex = (w + 1) % (int)maps.size();
    clearVotes();
    return maps[w];
}
void NetLobbyCtl::clearVotes() { for (auto& q : p) q.vote = -1; }
int NetLobbyCtl::readyCount() const { int n = 0; for (auto& q : p) if (q.ready) n++; return n; }
void NetLobbyCtl::update(float dt) {
    bool all = (int)p.size() >= minPlayers && !p.empty() && readyCount() == (int)p.size();
    if (!all) { countdown = -1; return; }
    if (countdown < 0) countdown = countdownLen;
    else {
        countdown -= dt;
        if (countdown <= 0) { countdown = -1; started = true; for (auto& q : p) q.ready = false; }
    }
}
int NetLobbyCtl::autoTeam(int teams) const {
    std::vector<int> c(teams, 0);
    for (auto& q : p) if (q.team >= 0 && q.team < teams) c[q.team]++;
    int b = 0; for (int i = 1; i < teams; i++) if (c[i] < c[b]) b = i;
    return b;
}
void NetLobbyCtl::balance(int teams) {
    for (int guard = 0; guard < 64; guard++) {
        std::vector<int> c(teams, 0);
        for (auto& q : p) if (q.team >= 0 && q.team < teams) c[q.team]++;
        int big = 0, small = 0;
        for (int i = 1; i < teams; i++) { if (c[i] > c[big]) big = i; if (c[i] < c[small]) small = i; }
        if (c[big] - c[small] <= 1) return;
        for (int i = (int)p.size() - 1; i >= 0; i--) if (p[i].team == big) { p[i].team = small; break; }    // the newest joiner moves
    }
}
std::string NetLobbyCtl::encode() const {
    std::string s = "LSTA " + std::to_string(countdown < 0 ? -1 : (int)std::ceil(countdown * 10.0f)) + " " + std::to_string(winner()) + " " + std::to_string(readyCount()) + " " + std::to_string(p.size());
    std::vector<int> n(maps.size(), 0);
    for (auto& q : p) if (q.vote >= 0 && q.vote < (int)maps.size()) n[q.vote]++;
    for (int v : n) s += " " + std::to_string(v);
    return s;
}
bool netxDecodeLobbyState(const char* line, int& cd, int& win, int& ready, int& total, std::vector<int>& votes) {
    if (strncmp(line, "LSTA ", 5) != 0) return false;
    const char* c = line + 5; char* e;
    long v[4];
    for (int i = 0; i < 4; i++) { v[i] = strtol(c, &e, 10); if (e == c) return false; c = e; }
    cd = (int)v[0]; win = (int)v[1]; ready = (int)v[2]; total = (int)v[3];
    if (total < 0 || total > 64 || ready < 0 || ready > total) return false;
    votes.clear();
    for (int i = 0; i < 64; i++) { long x = strtol(c, &e, 10); if (e == c) break; votes.push_back((int)x); c = e; }
    return true;
}

// ---------------------------------------------------------------- rendezvous wire
static std::string cleanName(const std::string& s) {
    std::string o;
    for (char c : s) if (c >= 32 && c < 127 && c != '|' && c != '\n') o += c;
    if (o.size() > 24) o.resize(24);
    return o.empty() ? "GAME" : o;
}
std::string rdvEncodeReg(int proto, int players, int maxPlayers, int locked, int mapId, const std::string& name) {
    char b[160]; snprintf(b, sizeof(b), "RVREG %d %d %d %d %d %s", proto, players, maxPlayers, locked ? 1 : 0, mapId, cleanName(name).c_str());
    return b;
}
bool rdvDecodeReg(const char* line, int& proto, RdvEntry& e) {
    int off = 0, pl, mx, lk, mp;
    if (sscanf(line, "RVREG %d %d %d %d %d %n", &proto, &pl, &mx, &lk, &mp, &off) < 5 || off <= 0) return false;
    if (pl < 0 || pl > 64 || mx < 1 || mx > 64 || mp < 0 || mp > 999) return false;
    e.players = pl; e.maxPlayers = mx; e.locked = lk ? 1 : 0; e.mapId = mp; e.name = cleanName(line + off);
    return true;
}
std::string rdvEncodeHost(const RdvEntry& e) {
    char b[200]; snprintf(b, sizeof(b), "RVH %s %d %d %d %d %s", e.addr.c_str(), e.players, e.maxPlayers, e.locked, e.mapId, cleanName(e.name).c_str());
    return b;
}
bool rdvDecodeHost(const char* line, RdvEntry& e) {
    char a[64] = {0}; int off = 0, pl, mx, lk, mp;
    if (sscanf(line, "RVH %63s %d %d %d %d %n", a, &pl, &mx, &lk, &mp, &off) < 5 || off <= 0) return false;
    std::string ip; int port;
    if (!rdvParseAddr(a, ip, port)) return false;
    e.addr = a; e.players = pl; e.maxPlayers = mx; e.locked = lk; e.mapId = mp; e.name = cleanName(line + off);
    return true;
}
bool rdvParseAddr(const std::string& s, std::string& ip, int& port) {
    size_t c = s.rfind(':');
    if (c == std::string::npos) return false;
    unsigned v; if (!netxStringToIp(s.substr(0, c), v)) return false;
    int p = atoi(s.c_str() + c + 1);
    if (p <= 0 || p > 65535) return false;
    ip = s.substr(0, c); port = p; return true;
}
bool rdvQueryList(const std::string& rdvIp, int rdvPort, int proto, std::vector<RdvEntry>& out, int timeoutMs) {
    out.clear();
    testNetLock();
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    DWORD to = 100; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)rdvPort); a.sin_addr.s_addr = inet_addr(rdvIp.c_str());
    char q[32]; snprintf(q, sizeof(q), "RVLIST %d", proto);
    DWORD t0 = GetTickCount(), lastSend = 0; bool done = false, sent = false;
    while (!done && (int)(GetTickCount() - t0) < timeoutMs) {
        if (!sent || GetTickCount() - lastSend > 400) { sendto(s, q, (int)strlen(q), 0, (sockaddr*)&a, sizeof(a)); lastSend = GetTickCount(); sent = true; }
        char buf[1100]; sockaddr_in f{}; int fl = sizeof(f);
        int n = recvfrom(s, buf, sizeof(buf) - 1, 0, (sockaddr*)&f, &fl);
        if (n <= 0 || f.sin_addr.s_addr != a.sin_addr.s_addr || f.sin_port != a.sin_port) continue;
        buf[n] = 0;
        for (char* ln = buf; ln && *ln;) {
            char* nl = strchr(ln, '\n'); if (nl) *nl = 0;
            RdvEntry e;
            if (strncmp(ln, "RVEND", 5) == 0) done = true;
            else if (rdvDecodeHost(ln, e)) { bool dup = false; for (auto& x : out) if (x.addr == e.addr) dup = true; if (!dup) out.push_back(e); }
            ln = nl ? nl + 1 : nullptr;
        }
    }
    closesocket(s);
    return done;
}
