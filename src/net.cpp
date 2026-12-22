#include "weapon_roster.h"
#define WIN32_LEAN_AND_MEAN
#include "net.h"
#include "test_net_lock.h"
#include "settings.h"
#include "voice.h"
#include "throwing_knife.h"
#include "dropkick.h"
#include "host_config.h"
#include "mutators.h"
#include "pvp.h"

#include <iphlpapi.h>
#include <ws2tcpip.h>

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cctype>
#include <sstream>

void logLine(const char* fmt, ...);

static bool g_wsa = false;
bool g_netNeedPassword = false;   // set when a host answered with AUTH and no join password was set (the lobby menu then prompts)
static std::string resumeSecret() {
    // SystemFunction036 (RtlGenRandom) avoids predictable names/time-based reclaim credentials.
    using RandomFn=BOOLEAN (WINAPI*)(void*,ULONG);
    HMODULE library=LoadLibraryA("advapi32.dll");if(!library)return {};
    auto random=reinterpret_cast<RandomFn>(GetProcAddress(library,"SystemFunction036"));
    unsigned char bytes[24];bool ok=random&&random(bytes,sizeof(bytes));FreeLibrary(library);
    if(!ok)return {};
    std::string key;char pair[3];for(unsigned char byte:bytes){snprintf(pair,sizeof(pair),"%02x",byte);key+=pair;}return key;
}

// real wall-clock seconds: net timers must not depend on game time (frozen in pause) or on the frame rate
static float realNow() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    static LARGE_INTEGER origin = [] { LARGE_INTEGER x; QueryPerformanceCounter(&x); return x; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return 1.0f+(float)((double)(c.QuadPart-origin.QuadPart) / (double)f.QuadPart);
}
float Net::steadyNow() { return realNow(); }

float netSnapshotAge(float seen) {
    return std::isfinite(seen)?std::max(0.f,realNow()-seen):0.f;
}

static void ensureWsa() {
    if (g_wsa) return;
    WSADATA d;
    testNetLock();
    if (WSAStartup(MAKEWORD(2, 2), &d) == 0) g_wsa = true;
}

static sockaddr_in mkAddr(const char* ip, int port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)port);
    a.sin_addr.s_addr = ip ? inet_addr(ip) : INADDR_ANY;
    return a;
}

static std::string cleanName(const std::string& n) {
    std::string out;
    for (char c : n) {
        if (out.size() >= 15) break;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
            out += (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    if (out.empty()) out = "PLAYER";
    return out;
}

// ---- wire helpers (pure, unit tested) ----
std::string netEncodeQ(const std::vector<NetPU>& v) {
    std::string s = "Q " + std::to_string(std::min<int>((int)v.size(), 8));
    for (size_t i = 0; i < v.size() && i < 8; i++) {
        char b[48];
        snprintf(b, sizeof(b), " %d %d %d", v[i].type, std::max(0, std::min(65535, v[i].t)), std::max(0, std::min(65535, v[i].max)));
        s += b;
    }
    return s;
}
bool netDecodeQ(const char* line, std::vector<NetPU>& out) {
    out.clear();
    int n = 0, off = 0;
    if (sscanf(line, "Q %d%n", &n, &off) < 1 || n < 0 || n > 8) return false;
    const char* p = line + off;
    for (int i = 0; i < n; i++) {
        NetPU u; int used = 0;
        if (sscanf(p, " %d %d %d%n", &u.type, &u.t, &u.max, &used) < 3) { out.clear(); return false; }
        p += used;
        out.push_back(u);
    }
    return true;
}
std::string netEncodeD(const NetDrop& d) {
    char b[128];
    snprintf(b, sizeof(b), "D %d %d %.2f %.2f %.2f %d %d", d.id, d.type, d.x, d.y, d.z, std::max(0, std::min(65535, d.life)), d.picker);
    return b;
}
bool netDecodeD(const char* line, NetDrop& o) {
    NetDrop d;
    if (sscanf(line, "D %d %d %f %f %f %d %d", &d.id, &d.type, &d.x, &d.y, &d.z, &d.life, &d.picker) < 6) return false;
    if (d.id <= 0 || d.id > 255 || d.type < 0 || d.type > 15) return false;
    o = d;
    return true;
}
std::string netEncodeG(int dropId) { return "G " + std::to_string(dropId); }
bool netDecodeG(const char* line, int& dropId) { return sscanf(line, "G %d", &dropId) == 1 && dropId > 0 && dropId <= 255; }
std::string netEncodeE(const std::vector<NetProj>& v) {
    int n = std::min<int>((int)v.size(), NET_MAX_PROJ);
    std::string s = "E " + std::to_string(n);
    for (int i = 0; i < n; i++) {
        char b[128];
        snprintf(b, sizeof(b), " %d %d %.1f %.1f %.1f %.1f %.1f %.1f", v[i].id, v[i].kind, v[i].x, v[i].y, v[i].z, v[i].vx, v[i].vy, v[i].vz);
        s += b;
    }
    return s;
}
bool netDecodeE(const char* line, std::vector<NetProj>& out) {
    out.clear();
    int n = 0, off = 0;
    if (sscanf(line, "E %d%n", &n, &off) < 1 || n < 0 || n > NET_MAX_PROJ) return false;
    const char* p = line + off;
    for (int i = 0; i < n; i++) {
        NetProj q; int used = 0;
        if (sscanf(p, " %d %d %f %f %f %f %f %f%n", &q.id, &q.kind, &q.x, &q.y, &q.z, &q.vx, &q.vy, &q.vz, &used) < 8) { out.clear(); return false; }
        p += used;
        out.push_back(q);
    }
    return true;
}
bool netHelloVersionOk(const char* line) {
    char nm[24] = {0};
    int ver = -1;
    return sscanf(line, "HELLO %23s %d", nm, &ver) == 2 && ver == NET_PROTO;
}
std::string netRosterTag(){return " ARSENAL="+std::to_string(WEAPON_COUNT);}
bool netRosterCompatible(const char* line) {
    if(!line)return false;const char* marker=strstr(line," ARSENAL=");if(!marker)return false;
    char* end=nullptr;long count=strtol(marker+9,&end,10);
    return end!=marker+9&&count==WEAPON_COUNT&&(!*end||std::isspace(static_cast<unsigned char>(*end)))&&!strstr(end," ARSENAL=");
}

const char* netMapError(int map) {
    extern int mapDefCount();extern int poolMapId();extern bool poolAssetsAvailable();
    if(map<0||map>=mapDefCount())return "MAP NOT SUPPORTED - UPDATE BREACH ON BOTH PCS";
    if(map==poolMapId()&&!poolAssetsAvailable())return "POOL DAY IS MISSING. RUN INSTALL-POOL-MAP.BAT IN THE GAME FOLDER, THEN RESTART.";
    return nullptr;
}

bool Net::requireMap(int map) {
    const char* error=netMapError(map);
    if(!error)return true;
    // Stop transport and clear queued launch events before gameplay can build
    // an unavailable map. Keep the actionable reason visible to the lobby UI.
    leave();m_status=NET_FAILED;m_statusText=error;m_joinPhase=0;
    logLine("net: map %d refused: %s",map,error);return false;
}

std::string netEncodeM(const NetMatch& m) {
    char b[320];
    snprintf(b, sizeof(b), "M %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %.2f %.2f %.2f", m.seq, m.wave, m.toSpawn, m.score, m.kills, m.clear, m.clearT,
             m.diff, m.mode, m.killGoal, m.elapsed, m.alive, m.boss, m.over,m.zEvent,m.zProgress,m.zTime,m.zReward,m.zx,m.zy,m.zz);
    return b;
}
bool netDecodeM(const char* line, NetMatch& o) {
    NetMatch m;
    if (sscanf(line, "M %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %f %f %f", &m.seq, &m.wave, &m.toSpawn, &m.score, &m.kills, &m.clear, &m.clearT,
               &m.diff, &m.mode, &m.killGoal, &m.elapsed, &m.alive, &m.boss, &m.over,&m.zEvent,&m.zProgress,&m.zTime,&m.zReward,&m.zx,&m.zy,&m.zz) < 14) return false;
    if(m.zEvent<0||m.zEvent>3||m.zProgress<0||m.zProgress>1000||m.zTime<0||m.zTime>6000||m.zReward<0||!std::isfinite(m.zx)||!std::isfinite(m.zy)||!std::isfinite(m.zz))return false;
    if (m.wave < 0 || m.wave > 100000 || m.toSpawn < 0 || m.diff < 0 || m.diff > 16 || m.mode < 0 || m.mode > 16) return false;
    o = m;
    return true;
}
// Trailing " L pitch flags actionU phase phaseU shells shot <loco>" of an operator bot.
static std::string netBotTail(const NetBot& bot) {
    if(!bot.hasLoco)return std::string();
    std::ostringstream out;
    out<<" L "<<std::lround(clampf(bot.pitch,-1.5f,1.5f)*1000)<<' '<<bot.pose.flags<<' '<<bot.pose.actionU<<' '<<bot.pose.phase<<' '<<bot.pose.phaseU<<' '<<bot.pose.shellCount<<' '<<bot.pose.shot<<' ';
    locoWrite(out,bot.loco);
    return out.str();
}
static bool netReadBotTail(const char* line, NetBot& bot) {
    bot.hasLoco=false;bot.pitch=0;bot.pose=WeaponPresentation();
    const char* tail=strstr(line," L ");
    if(!tail)return true;
    std::istringstream in(tail+3);long pitch=0;WeaponPresentation pose;LocoState loco;std::string extra;
    if(!(in>>pitch>>pose.flags>>pose.actionU>>pose.phase>>pose.phaseU>>pose.shellCount>>pose.shot)||pitch<-1500||pitch>1500||
       !validWeaponPresentation(pose)||!locoRead(in,loco)||(in>>extra))return false;
    bot.hasLoco=true;bot.pitch=pitch*.001f;bot.pose=pose;bot.loco=loco;
    return true;
}
std::string netEncodeB(const NetBot& bot) {
    char msg[320];
    if(bot.coopId>0) {
        snprintf(msg,sizeof(msg),"B %d %d %.2f %.2f %.2f %.3f %.1f %d %.2f -1 0 0 -1 0 0 100 0 0 0 0 0 0 0 0 %d %d 0 %d",bot.id,bot.face,bot.x,bot.y,bot.z,bot.yaw,bot.hp,bot.alive?1:0,bot.muzzle,bot.pvpWeapon,bot.pvpSkin,bot.coopId);
        return msg+netBotTail(bot);
    }
    if(bot.pvpId>0) {
        snprintf(msg,sizeof(msg),"B %d %d %.2f %.2f %.2f %.3f %.1f %d %.2f %d %d %.2f -1 0 0 100 0 0 0 0 0 0 %d %d %d %d %d",bot.id,bot.face,bot.x,bot.y,bot.z,bot.yaw,bot.hp,bot.alive?1:0,bot.muzzle,bot.zkind,bot.type,bot.tele,bot.pvpId,bot.pvpTeam,bot.pvpWeapon,bot.pvpSkin,bot.pvpLife);
        return msg+netBotTail(bot);
    }
    if(bot.creature<0) {
        snprintf(msg,sizeof(msg),"B %d %d %.2f %.2f %.2f %.3f %.1f %d %.2f %d %d %.2f",bot.id,bot.face,bot.x,bot.y,bot.z,bot.yaw,bot.hp,bot.alive?1:0,bot.muzzle,bot.zkind,bot.type,bot.tele);
        return msg;
    }
    snprintf(msg, sizeof(msg), "B %d %d %.2f %.2f %.2f %.3f %.1f %d %.2f %d %d %.2f %d %d %d %.1f %.2f %.2f %.2f %.1f %.2f %.2f",
             bot.id, bot.face, bot.x, bot.y, bot.z, bot.yaw, bot.hp, bot.alive ? 1 : 0, bot.muzzle, bot.zkind, bot.type, bot.tele, bot.creature,bot.phase,bot.attack,bot.maxhp,bot.tx,bot.tz,bot.recover,bot.armor,bot.charge,bot.recoverMax);
    return msg;
}
std::vector<std::string> netPackLines(const std::vector<std::string>& lines, const std::string& header, size_t maxBytes) {
    std::vector<std::string> out;
    std::string cur;
    for (auto& l : lines) {
        if (l.empty()) continue;
        size_t add = l.size() + 1;
        if (!cur.empty() && cur.size() + add > maxBytes) { out.push_back(cur); cur.clear(); }
        if (cur.empty() && !header.empty()) cur = header;
        if (!cur.empty()) cur += '\n';
        cur += l;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// ---- client bot replica (pure) ----
bool NetBotRepl::acceptTick(int tick) {
    if (haveTick && (int)((unsigned)tick - (unsigned)lastTick) < 0) { staleDropped++; return false; }   // wrap-safe "older than"
    haveTick = true; lastTick = tick;
    return true;
}
bool NetBotRepl::onLine(const char* line, float now) {
    int id = 0, face = 0, alive = 1;
    float x = 0, y = 0, z = 0, yaw = 0, hp = 100, muz = 0;
    int zkind = -1, btype = 0;
    float btele = 0; int creature=-1,phase=0,attack=0;float maxhp=0,tx=0,tz=0,recover=0,armor=0,charge=0,recoverMax=0;
    int pvpId=0,pvpTeam=0,pvpWeapon=0,pvpSkin=0,pvpLife=0,coopId=0;
    // fields after `muz` (zkind, type, tele) are optional: an older host sends fewer
    if (sscanf(line, "B %d %d %f %f %f %f %f %d %f %d %d %f %d %d %d %f %f %f %f %f %f %f %d %d %d %d %d %d", &id, &face, &x, &y, &z, &yaw, &hp, &alive, &muz, &zkind, &btype, &btele,&creature,&phase,&attack,&maxhp,&tx,&tz,&recover,&armor,&charge,&recoverMax,&pvpId,&pvpTeam,&pvpWeapon,&pvpSkin,&pvpLife,&coopId) < 9) return false;
    if(coopId!=0&&(coopId<20||coopId>=36||pvpId!=0||pvpWeapon<0||pvpWeapon>=WEAPON_COUNT||pvpSkin<0||pvpSkin>=4))return false;
    for(float value:{x,y,z,yaw,hp,muz,btele,maxhp,tx,tz,recover,armor,charge,recoverMax})if(!std::isfinite(value))return false;
    if(std::fabs(x)>1000000||std::fabs(y)>1000000||std::fabs(z)>1000000||maxhp<0||recover<0||armor<0||charge<0||recoverMax<0||recoverMax>10)return false;
    NetBot tail;
    if(!netReadBotTail(line,tail))return false;
    if (alive) for (auto& t : tomb) if (t.first == id) return false;           // already announced dead: a late "alive" snapshot must not resurrect it
    NetBot* found = nullptr;
    for (auto& b : bots) if (b.id == id) { found = &b; break; }
    if (!found) {
        NetBot nb;
        nb.id = id;
        bots.push_back(nb);
        found = &bots.back();
    }
    found->x = x; found->y = y; found->z = z;      // raw target: the game interpolates (a second filter here only added lag)
    found->yaw = yaw;
    found->face = face;
    found->hp = hp;
    found->alive = alive != 0;
    found->muzzle = muz;
    found->zkind = zkind;
    found->type = (btype >= 0 && btype < 6) ? btype : 0;       // unknown type -> rifleman
    found->tele = btele;
    found->creature=creature>=0&&creature<9?creature:-1;found->phase=phase>=0&&phase<=2?phase:0;found->attack=attack>=0&&attack<=6?attack:0;
    found->maxhp=maxhp;found->tx=tx;found->tz=tz;found->recover=recover;found->armor=armor;found->charge=charge;found->recoverMax=recoverMax;
    if(pvpId!=0 && (pvpId<20||pvpId>=36||pvpTeam<0||pvpTeam>1||pvpWeapon<0||pvpWeapon>=WEAPON_COUNT||pvpSkin<0||pvpSkin>=4||pvpLife<1||pvpLife>10000000))return false;
    found->pvpId=pvpId;found->pvpTeam=pvpTeam;found->pvpWeapon=pvpWeapon;found->pvpSkin=pvpSkin;found->pvpLife=pvpLife;
    found->coopId=coopId;
    found->hasLoco=tail.hasLoco;found->loco=tail.loco;found->pitch=tail.pitch;found->pose=tail.pose;
    found->seen = now;
    fresh = true;
    return true;
}
void NetBotRepl::markDead(int id, float now) {
    bool have = false;
    for (auto& t : tomb) if (t.first == id) { t.second = now; have = true; }
    if (!have) { tomb.emplace_back(id, now); if (tomb.size() > 256) tomb.erase(tomb.begin()); }
    for (auto& b : bots) if (b.id == id) { b.alive = false; b.hp = 0; b.seen = now; }
    fresh = true;
}
int NetBotRepl::prune(float now, float timeout, float tombKeep) {
    int n = 0;
    for (size_t i = 0; i < bots.size();) {
        if (now - bots[i].seen > timeout) { bots.erase(bots.begin() + i); n++; }
        else i++;
    }
    for (size_t i = 0; i < tomb.size();) {
        if (now - tomb[i].second > tombKeep) tomb.erase(tomb.begin() + i); else i++;
    }
    ghostsPruned += n;
    if (n) fresh = true;
    return n;
}

// ---- J4 reliable layer (pure) ----
int NetRelTx::push(const std::string& payload) {
    if ((int)q.size() >= NET_REL_MAX) { q.erase(q.begin()); dropped++; }
    Item it; it.seq = nextSeq++; it.payload = payload;
    q.push_back(it);
    return it.seq;
}
void NetRelTx::due(float now, std::vector<std::string>& wire) {
    for (size_t i = 0; i < q.size();) {
        Item& it = q[i];
        if (it.tries >= 30) { q.erase(q.begin() + i); dropped++; continue; }      // peer is gone: give up, receiver skips via `base`
        float rto = std::min(0.8f, 0.15f * (1.0f + 0.5f * it.tries));
        if (it.sentAt < 0.0f || now - it.sentAt >= rto) {
            if (it.sentAt < 0.0f) sent++; else resends++;
            it.sentAt = now; it.tries++;
            wire.push_back(netEncodeR(it.seq, q.front().seq, it.payload));
        }
        i++;
    }
}
void NetRelTx::onAck(int cum, unsigned mask) {
    for (size_t i = 0; i < q.size();) {
        int d = q[i].seq - (cum + 2);
        bool acked = q[i].seq <= cum || (d >= 0 && d < 32 && ((mask >> d) & 1u));
        if (acked) q.erase(q.begin() + i); else i++;
    }
}
void NetRelRx::onData(int seq, int base, const std::string& payload, std::vector<std::string>& deliver) {
    if (base > expect) {                                   // sender gave up on [expect, base): deliver what we already buffered below base, skip the gap
        std::sort(buf.begin(), buf.end(), [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) { return a.first < b.first; });
        std::vector<std::pair<int, std::string>> keep;
        for (auto& b : buf) { if (b.first < base) deliver.push_back(b.second); else keep.push_back(b); }
        buf.swap(keep);
        expect = base;
    }
    if (seq < expect) { dups++; return; }
    if (seq - expect >= 64) return;                        // too far ahead: the sender resends it later
    if (seq == expect) {
        deliver.push_back(payload);
        expect++;
    } else {
        for (auto& b : buf) if (b.first == seq) { dups++; return; }
        buf.emplace_back(seq, payload);
        return;
    }
    for (bool again = true; again;) {
        again = false;
        for (size_t i = 0; i < buf.size(); i++) {
            if (buf[i].first < expect) { buf.erase(buf.begin() + i); again = true; break; }
            if (buf[i].first == expect) { deliver.push_back(buf[i].second); expect++; buf.erase(buf.begin() + i); again = true; break; }
        }
    }
}
void NetRelRx::ackFields(int& cum, unsigned& mask) const {
    cum = expect - 1; mask = 0;
    for (auto& b : buf) { int d = b.first - (cum + 2); if (d >= 0 && d < 32) mask |= 1u << d; }
}
std::string netEncodeR(int seq, int base, const std::string& payload) { return "R " + std::to_string(seq) + " " + std::to_string(base) + " " + payload; }
static std::string netEncodeLD(const NetPlayer& p,int epoch) {
    return "LD "+std::to_string(p.id)+" "+std::to_string(epoch)+" "+std::to_string(p.loadoutLife)+" "+std::to_string(p.loadoutReq)+" "+p.loadout;
}
bool netDecodeR(const char* line, int& seq, int& base, std::string& payload) {
    int off = 0;
    if (sscanf(line, "R %d %d %n", &seq, &base, &off) < 2 || off <= 0 || seq <= 0 || base <= 0 || base > seq) return false;
    payload = line + off;
    if(payload.empty())return false;
    // Forbid nested reliable/ACK envelopes, not named controls such as RCN,
    // RCA, RCS, RK or KICK. Those are ordinary authenticated game messages.
    const bool envelope=(payload[0]=='R'||payload[0]=='K')&&
        (payload.size()==1||std::isspace(static_cast<unsigned char>(payload[1])));
    return !envelope;
}
std::string netEncodeK(int cum, unsigned mask) { return "K " + std::to_string(cum) + " " + std::to_string(mask); }
bool netDecodeK(const char* line, int& cum, unsigned& mask) {
    unsigned m = 0;
    if (sscanf(line, "K %d %u", &cum, &m) != 2 || cum < 0) return false;
    mask = m;
    return true;
}
std::string netEncodeU(const NetPickup& p) {
    char b[128];
    snprintf(b, sizeof(b), "U %d %d %.2f %.2f %.2f %d %d", p.id, p.type, p.x, p.y, p.z, std::max(0, std::min(65535, p.life)), p.armor);
    return b;
}
bool netDecodeU(const char* line, NetPickup& o) {
    NetPickup p;
    if (sscanf(line, "U %d %d %f %f %f %d %d", &p.id, &p.type, &p.x, &p.y, &p.z, &p.life, &p.armor) < 7) return false;
    if (p.id <= 0 || p.id > 65000 || p.type < 0 || p.type > 3 || p.life < 0) return false;
    o = p;
    return true;
}
std::string netEncodeEV(const NetEvent& e) { return "EV " + std::to_string(e.type) + " " + std::to_string(e.a) + " " + std::to_string(e.b); }
bool netDecodeEV(const char* line, NetEvent& o) {
    NetEvent e;
    if (sscanf(line, "EV %d %d %d", &e.type, &e.a, &e.b) != 3 || e.type < NETEV_NUKE || e.type > NETEV_WAVE) return false;
    o = e;
    return true;
}
float netLossFromProbes(const std::vector<std::pair<float, bool>>& probes, float now) {
    int n = 0, lost = 0;
    for (auto& p : probes) { if (now - p.first < 2.0f) continue; n++; if (!p.second) lost++; }
    return n > 0 ? 100.0f * lost / n : -1.0f;
}
float netEstimateHostBytesPerSec(int players, int bots) {
    int peers = std::max(0, players - 1);
    float perPeer = bots * 85.0f * 10.0f                      // B lines, 10 Hz
                  + players * 180.0f * 30.0f                  // P lines with locomotion, 30 Hz
                  + players * (30.0f + 14.0f) * 2.0f          // S + SK, 2 Hz
                  + 60.0f;                                    // Q/E/U refreshes
    return perPeer * peers;
}
std::string netStatsLine(const NetStats& s) {
    char b[200];
    std::string loss = s.lossPct < 0 ? std::string("-") : (std::to_string((int)(s.lossPct + 0.5f)) + "%");
    snprintf(b, sizeof(b), "PING %d MS  JIT %d  LOSS %s  TX %.0f B/S %.0f P/S  RX %.0f B/S  REL %d (RESENT %d, LOST %d)",
             s.ping, s.jitter, loss.c_str(), s.txBytes, s.txPkts, s.rxBytes, s.relPending, s.relResent, s.relDropped);
    return b;
}

bool Net::openSocket(int port, bool exclusive) {
    ensureWsa();
    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET) return false;
    BOOL yes = TRUE;
    if (exclusive) setsockopt(m_sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&yes, sizeof(yes));
    setsockopt(m_sock, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof(yes));
    // Windows reports ICMP "port unreachable" from a vanished peer as a recv error that eats packets: turn that off
    DWORD ret = 0;
    BOOL no = FALSE;
    WSAIoctl(m_sock, _WSAIOW(IOC_VENDOR, 12), &no, sizeof(no), nullptr, 0, &ret, nullptr, nullptr);
    sockaddr_in a = mkAddr(nullptr, port);
    if (bind(m_sock, (sockaddr*)&a, sizeof(a)) != 0) {
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
        return false;
    }
    u_long nb = 1;
    ioctlsocket(m_sock, FIONBIO, &nb);
    int big = 256 * 1024;
    setsockopt(m_sock, SOL_SOCKET, SO_RCVBUF, (const char*)&big, sizeof(big));
    if (port != 0) setBroadcastPort(port);
    return true;
}

static const char* const discoveryGroup = "239.255.77.4";

void netBroadcastTargets(int port, std::vector<sockaddr_in>& out, std::vector<in_addr>& localAddresses) {

    // 255.255.255.255 often leaves through the wrong adapter (VPN, Hyper-V, WSL, Tailscale): also broadcast on the
    // directed broadcast address of every real IPv4 interface, computed from the adapter's own prefix length.
    out.clear();
    localAddresses.clear();
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf(size);
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
    ULONG rc = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        rc = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
    }
    if (rc != NO_ERROR) return;

    const auto addLocal = [&](in_addr addr, bool preferred) {
        const bool duplicate=std::any_of(localAddresses.begin(),localAddresses.end(),[&](in_addr existing){
            return addr.s_addr==existing.s_addr;
        });
        if (duplicate) return;
        if (preferred) localAddresses.insert(localAddresses.begin(),addr);
        else localAddresses.push_back(addr);
    };
    for (IP_ADAPTER_ADDRESSES* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        for (IP_ADAPTER_UNICAST_ADDRESS* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
            unsigned int prefix = u->OnLinkPrefixLength;
            if (prefix < 8 || prefix > 30) continue;   // /32 point-to-point links (VPN, Tailscale) cannot broadcast
            const in_addr local=((sockaddr_in*)u->Address.lpSockaddr)->sin_addr;
            unsigned int ip = ntohl(local.s_addr);
            unsigned int mask = 0xFFFFFFFFu << (32 - prefix);
            unsigned int bcast = (ip & mask) | ~mask;
            if ((ip >> 24) == 127 || !ip) continue;
            addLocal(local,a->FirstGatewayAddress && (ip>>16)!=0xA9FE);
            char txt[32];
            snprintf(txt, sizeof(txt), "%u.%u.%u.%u", (bcast >> 24) & 255, (bcast >> 16) & 255, (bcast >> 8) & 255, bcast & 255);
            sockaddr_in addr = mkAddr(txt, port);
            bool dup = false;
            for (auto& e : out) if (e.sin_addr.s_addr == addr.sin_addr.s_addr) dup = true;
            if (!dup) out.push_back(addr);
        }
    }
    if (out.empty()) {   // no usable adapter info: fall back to the /24 of the primary host address
        char host[256];
        if (gethostname(host, sizeof(host)) == 0) {
            hostent* he = gethostbyname(host);
            if (he && he->h_addrtype == AF_INET) {
                for (char** p = he->h_addr_list; p && *p; p++) {
                    unsigned char* b = (unsigned char*)*p;
                    if (b[0] == 127 || (b[0] == 169 && b[1] == 254)) continue;
                    in_addr local{};
                    std::memcpy(&local,*p,sizeof(local));
                    addLocal(local,false);
                    char ip[32];
                    snprintf(ip, sizeof(ip), "%d.%d.%d.255", b[0], b[1], b[2]);
                    out.push_back(mkAddr(ip, port));
                }
            }
        }
    }
}

void netSendDiscoveryMulticast(SOCKET socket, int port, const std::vector<in_addr>& interfaces, const std::string& query) {
    const auto destination=mkAddr(discoveryGroup,port);
    const DWORD ttl=1;
    if (setsockopt(socket,IPPROTO_IP,IP_MULTICAST_TTL,(const char*)&ttl,sizeof(ttl))!=0) return;
    for (const auto& local : interfaces) {
        if (setsockopt(socket,IPPROTO_IP,IP_MULTICAST_IF,(const char*)&local,sizeof(local))!=0) continue;
        sendto(socket,query.data(),(int)query.size(),0,(const sockaddr*)&destination,sizeof(destination));
    }
}

std::string Net::lanAddress() const {
    if (!isHost() || m_lanAddresses.empty()) return {};
    const char* address=inet_ntoa(m_lanAddresses.front());
    return address?address:"";
}

void Net::setBroadcastPort(int port) {
    m_bcast = mkAddr("255.255.255.255", port);
    netBroadcastTargets(port, m_bcastExtra,m_lanAddresses);
    logLine("net: discovery on %d subnet broadcast(s) + 255.255.255.255 (udp %d)", (int)m_bcastExtra.size(), port);
}

void Net::sendDiscovery(const std::string& s) {
    sendTo(m_bcast, s);
    for (auto& a : m_bcastExtra) sendTo(a, s);
    netSendDiscoveryMulticast(m_sock,ntohs(m_bcast.sin_port),m_lanAddresses,s);
}

bool Net::host(int port, bool coop, int mapId, const std::string& name) {
    leave();
    if(!requireMap(mapId))return false;
    if (!openSocket(port, true)) {
        m_status = NET_FAILED;
        m_statusText = "CANNOT HOST - PORT 25900 IN USE (ANOTHER HOST RUNNING?)";
        return false;
    }
    const auto group=mkAddr(discoveryGroup,port).sin_addr;
    for (const auto& local : m_lanAddresses) {
        ip_mreq membership{group,local};
        setsockopt(m_sock,IPPROTO_IP,IP_ADD_MEMBERSHIP,(const char*)&membership,sizeof(membership));
    }
    m_role = NET_HOST;
    m_coop = coop;
    m_map = mapId;
    m_name = cleanName(name);
    m_id = 1;
    m_team = !coop && m_preferredTeam >= 0 ? m_preferredTeam : 0;
    m_nextId = 2;
    m_status = NET_READY;
    m_statusText = "HOSTING - WAITING FOR PLAYERS";
    NetPlayer me;
    me.id = 1;
    me.team = m_team;
    me.local = true;
    me.name = m_name;
    me.health = 100;
    me.skin = m_skin;
    me.level = m_ident[0]; me.title = m_ident[1]; me.emblem = m_ident[2]; me.charm = m_ident[3];
    m_players.clear();
    m_players.push_back(me);
    m_peers.clear();
    m_hist.clear(); m_voiceRate.clear(); m_pwFail.clear(); lobbyCtl.p.clear(); lobbyCtl.countdown = -1; lobbyCtl.started = false; lobbyCtl.add(1, m_team);
    m_secret = "breach" + std::to_string(GetTickCount()) + std::to_string((unsigned)(size_t)this);
    m_rdvT = 0; m_lobbyT = 0;
    logLine("net: hosting on udp %d (coop=%d)", port, coop ? 1 : 0);
    return true;
}

void Net::beginJoin(int port, const char* ip, const std::string& name) {
    std::string explicitAddress=ip?ip:"";const size_t colon=explicitAddress.find(':');
    if(colon!=std::string::npos){const std::string suffix=explicitAddress.substr(colon+1);char* end=nullptr;const long specified=strtol(suffix.c_str(),&end,10);if(end&&!*end&&specified>0&&specified<65536){port=(int)specified;explicitAddress.resize(colon);ip=explicitAddress.c_str();}}
    leave();
    if (!openSocket(0)) {
        m_status = NET_FAILED;
        m_statusText = "UDP SOCKET FAILED";
        return;
    }
    m_role = NET_CLIENT;
    m_name = cleanName(name);
    m_status = NET_SEARCHING;
    m_statusText = "SEARCHING FOR HOST...";
    m_joinPort = port;
    setBroadcastPort(port);
    m_joinIp = ip ? ip : "";
    m_joinDirect = !m_joinIp.empty() && m_joinIp != "auto";
    if (m_joinDirect) m_joinTarget = mkAddr(m_joinIp.c_str(), port);
    m_joinPhase = 1;
    m_joinStart = 0;
    m_joinNext = 0;
    m_haveHost = false;
    m_authNonce.clear(); kickedText.clear(); g_netNeedPassword = false;
    logLine("net: searching for host on udp %d (%s)", port, m_joinDirect ? m_joinIp.c_str() : "LAN broadcast");
}

bool Net::reconnectTransport() {
    if(m_role!=NET_CLIENT||!m_haveHost||m_resumeToken.empty()||!kickedText.empty())return false;
    if(m_sock!=INVALID_SOCKET)closesocket(m_sock);
    m_sock=INVALID_SOCKET;
    if(!openSocket(0)){m_status=NET_FAILED;m_statusText="RECONNECT SOCKET FAILED";return false;}
    m_status=NET_LOST;m_reconnectStarted=realNow();m_reconnectNext=m_reconnectStarted+2.05f;
    m_statusText="RECONNECTING - YOUR BODY REMAINS VULNERABLE";
    return true;
}
void Net::sendReconnectState(const NetPlayer& body) {
    const auto key=m_resumeKeys.find(body.id);if(key==m_resumeKeys.end()||key->second.empty())return;
    char message[384];
    snprintf(message,sizeof(message),"RCN %d %d %d %.3f %.3f %.3f %.4f %.2f %d %s",body.id,pvpEpoch,body.pvpLife,body.x,body.y,body.z,body.yaw,body.health,body.alive?1:0,key->second.c_str());
    sendRel(body.addr,message);
}

void Net::joinTick() {
    if (m_role != NET_CLIENT || m_status != NET_SEARCHING || m_joinPhase == 0) return;
    float now = realNow();
    if (m_joinStart == 0) m_joinStart = now;
    float elapsed = now - m_joinStart;
    if (m_joinNext == 0) m_joinNext = now;
    if (now < m_joinNext) return;

    char msg[96];
    if (m_joinPhase == 1) {
        if (elapsed > 15.0f) {
            m_status = NET_FAILED;
            m_statusText = "NO LAN HOST FOUND - TYPE THE HOST IP OR ALLOW BREACH IN THE FIREWALL";
            m_joinPhase = 0;
            logLine("net: discovery timed out");
            return;
        }
        m_joinNext = now + 0.4f;
        snprintf(msg, sizeof(msg), "DISC %d", m_joinPort);
        if (m_joinDirect) sendTo(m_joinTarget, msg);
        else { sendDiscovery(msg); sendTo(mkAddr("127.0.0.1", m_joinPort), msg); }
    } else if (m_joinPhase == 2) {
        if (elapsed > 20.0f) {
            m_status = NET_FAILED;
            m_statusText = "HANDSHAKE TIMED OUT - ALLOW BREACH IN THE FIREWALL";
            m_joinPhase = 0;
            logLine("net: handshake timed out");
            return;
        }
        m_joinNext = now + 0.35f;
        snprintf(msg, sizeof(msg), "HELLO %s %d %d", m_name.c_str(), NET_PROTO, m_preferredTeam);
        std::string hello=std::string(msg)+" "+(m_authNonce.empty()?"-":netxPasswordProof(m_authNonce,m_joinPw))+" -"+netRosterTag();
        sendTo(m_hostAddr, hello);
    } else if (m_joinPhase == 3) {          // asking the rendezvous server to introduce us to the host
        if (elapsed > 12.0f) {
            m_status = NET_FAILED;
            m_statusText = "RENDEZVOUS SERVER GAVE NO ANSWER (OFFLINE, OR HOST NOT REGISTERED)";
            m_joinPhase = 0;
            return;
        }
        m_joinNext = now + 0.5f;
        snprintf(msg, sizeof(msg), "RVCON %d %s", NET_PROTO, m_rdvHostTarget.c_str());
        sendTo(m_rdvAddr, msg);
    }
}

sockaddr_in Net::rdvAddrOf(const std::string& ip, int port) { return mkAddr(ip.c_str(), port); }

void Net::beginJoinRdv(const std::string& rdvIp, int rdvPort, const std::string& hostAddr, const std::string& name) {
    beginJoin(0, "", name);                 // opens the socket, role client (no direct target yet)
    if (m_role != NET_CLIENT) return;
    m_joinDirect = true;
    m_rdvAddr = mkAddr(rdvIp.c_str(), rdvPort);
    m_rdvOn = true;
    m_rdvHostTarget = hostAddr;
    m_joinPhase = 3;
    m_statusText = "CONTACTING RENDEZVOUS SERVER...";
    logLine("net: joining %s through rendezvous %s:%d", hostAddr.c_str(), rdvIp.c_str(), rdvPort);
}

std::string Net::hostAddrText() const { return m_haveHost ? netxIpToString(m_hostAddr.sin_addr.s_addr) : std::string(); }
int Net::hostPort() const { if(m_haveHost)return (int)ntohs(m_hostAddr.sin_port);if(isHost()&&m_sock!=INVALID_SOCKET){sockaddr_in local{};int size=sizeof local;if(getsockname(m_sock,(sockaddr*)&local,&size)==0)return ntohs(local.sin_port);}return 0; }

bool Net::rewindPos(int id, float ago, float& x, float& y, float& z) const {
    auto it = m_hist.find(id);
    if (it == m_hist.end() || it->second.h.empty()) return false;
    return it->second.at(it->second.h.back().t - ago, x, y, z);
}

void Net::recordHistory(float now) {
    for (auto& p : m_players) m_hist[p.id].push(now, p.x, p.y, p.z, 1.0f);
    if (m_hist.size() > m_players.size() + 4)
        for (auto it = m_hist.begin(); it != m_hist.end();) { if (!find(it->first)) it = m_hist.erase(it); else ++it; }
}

// Plausibility check for a client reported player hit: the shooter's aim line (from the host's newest report) must pass near where the target WAS
// when the shooter fired (rewound by half the shooter's RTT + interpolation delay, <= 250 ms) or near where it is now. Only blatant misses are refused.
bool Net::lagCompAccept(NetPlayer* sp, NetPlayer* tp, float now) {
    if (!m_lagComp || !sp || !tp || sp->local) return true;
    lagCompChecked++;
    auto it = m_hist.find(tp->id);
    if (it == m_hist.end() || it->second.h.empty()) return true;
    float err = 0;
    bool ok = netxLagCompValidate(it->second, it->second.h.back().t, (float)std::max(0, sp->ping), sp->x, sp->z, sp->yaw, err);
    if (!ok) lagCompRejected++;
    return ok;
}

bool Net::katanaAccept(NetPlayer* shooter,NetPlayer* target,float damage,bool head,bool cleave,float now) {
    if(!shooter||!target||!shooter->alive||!target->alive||shooter->weapon!=W_KATANA||head||
       damage>(cleave?220.1f:170.1f))return false;
    if(!shooter->local&&!meleeCover)return false; // Remote melee must have a Game-owned cover check.
    if(meleeCover&&!meleeCover(shooter->id,target->id))return false;
    Vec3 origin(shooter->x,shooter->y,shooter->z);
    const Vec3 victim(target->x,target->y,target->z);
    float yaw=shooter->yaw;
    CleaveWindow* window=nullptr;bool fresh=false;
    if(cleave) {
        window=&m_cleave[shooter->id];
        if(window->epoch!=pvpEpoch||window->life!=shooter->pvpLife){*window=CleaveWindow();window->epoch=pvpEpoch;window->life=shooter->pvpLife;}
        float age=now-window->started;
        if(age>=0&&age<=.3f) {
            if(std::find(window->victims.begin(),window->victims.end(),target->id)!=window->victims.end())return false;
            origin=window->origin;yaw=window->yaw;
        } else {if(age<5.f)return false;fresh=true;}
    }
    auto within=[&](const Vec3& start) {
        Vec3 d=victim-start;float horizontal=std::sqrt(d.x*d.x+d.z*d.z);
        if(std::fabs(d.y)>1.8f||horizontal>(cleave?6.5f:4.5f))return false;
        if(horizontal<.05f)return true;
        float facing=(-std::sin(yaw)*d.x-std::cos(yaw)*d.z)/horizontal;
        return facing>=std::cos(deg2rad(cleave?75.f:70.f));
    };
    bool plausible=within(origin);
    // A reliable strike may arrive after the following movement snapshot. Permit
    // the first contact from a recent host-recorded position, never a client origin.
    if(!plausible&&(!cleave||fresh)) {
        auto history=m_hist.find(shooter->id);
        if(history!=m_hist.end())for(auto it=history->second.h.rbegin();it!=history->second.h.rend();++it) {
            if(now-it->t>.25f)break;
            Vec3 previous(it->x,it->y,it->z);
            if(within(previous)){origin=previous;plausible=true;break;}
        }
    }
    if(!plausible)return false;
    if(window) {
        if(fresh){window->started=now;window->origin=origin;window->yaw=yaw;window->victims.clear();}
        window->victims.push_back(target->id);
    }
    return true;
}

bool Net::katanaBotAccept(int shooter,int botId,const Vec3& position,float damage) {
    if(m_role!=NET_HOST||botId<=0||!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(position.z)||
       !std::isfinite(damage)||damage<=0||damage>220.1f)return false;
    NetPlayer target;target.id=-botId;target.x=position.x;target.y=position.y;target.z=position.z;target.alive=true;
    return katanaAccept(find(shooter),&target,damage,false,true,realNow());
}

bool Net::kick(int id, bool ban, const std::string& reason) {
    if (m_role != NET_HOST) return false;
    for (size_t i = 0; i < m_players.size(); i++) {
        if (m_players[i].id != id || m_players[i].local) continue;
        sockaddr_in a = m_players[i].addr;
        std::string r = reason.empty() ? (ban ? "BANNED" : "KICKED") : reason;
        for (char& c : r) if (c == '\n') c = ' ';
        std::string msg = std::string(ban ? "KICK B " : "KICK K ") + r.substr(0, 60);
        if (ban) bans.add(a.sin_addr.s_addr, r);
        for (int k = 0; k < 4; k++) sendTo(a, msg);
        removePlayerByIndex(i, ban ? "was banned" : "was kicked");
        return true;
    }
    return false;
}

void Net::configureSession(int map,bool coop,int zombie,int mode,int pvp,int difficulty,int bots,bool started,const matchset::Config& rules) {
    if(!isHost())return;
    pvp=pvpSanitizeMode(pvp);   // removed modes (S&D/Castel/Train) can never be hosted again
    if((map!=m_map||(started&&!sessionStarted))&&!requireMap(map))return;
    const bool raceSession=!coop&&zombie==0&&pvp==PVP_DEATH_RACE;
    const int capacity=raceSession?4:rules.maxPlayers;
    if(raceSession)bots=0;
    setMaxPlayers(capacity);
    const int evolutionGunIndex=pvpEvolutionGunCount(rules.evolutionGunsPerRotation)==10?3:(pvpEvolutionGunCount(rules.evolutionGunsPerRotation)-20)/10;
    int flags=(rules.friendlyFire?1:0)|(rules.infiniteAmmo?2:0)|(rules.infiniteWarmup?4:0)|(rules.autoBalance?8:0)|(rules.allowTeamSwitch?16:0)|(rules.evolutionChaos?32:0)|(rules.evolutionDogs?256:0)|(evolutionGunIndex<<6);
    flags|=(std::clamp(rules.christmasStageSelection,-1,2)+1)<<9;
    flags|=(std::clamp(rules.infectionPreset,0,2)<<11)|(rules.infectionRescue?0x2000:0)|(std::clamp(rules.infectionRespawns,0,20)<<14);
    flags|=std::clamp(rules.dropkick,matchset::DROPKICK_OFF,matchset::DROPKICK_HEAVY)<<19;   // host dropkick rule: OFF/NORMAL/HEAVY
    // Host-config toggles ride as one extensible HC1 token (host_config.h); the legacy flag
    // bits above stay for log readability but the token is authoritative on clients.
    std::string body=std::to_string(map)+" "+std::to_string(coop)+" "+std::to_string(zombie)+" "+std::to_string(mode)+" "+std::to_string(pvp)+" "+std::to_string(difficulty)+" "+std::to_string(bots)+" "+std::to_string(started)+" "+std::to_string(capacity)+" "+std::to_string(rules.roundSeconds)+" "+std::to_string(rules.freezeSeconds)+" "+std::to_string(flags)+" "+std::to_string(std::max(matchset::STAMINA_NONE,std::min(matchset::STAMINA_INFINITE,rules.stamina)))+" "+hostcfg::encode(rules);
    if(body!=m_sessionBody){m_sessionBody=body;++sessionRevision;m_map=map;m_coop=coop;m_zombie=zombie;sessionStarted=started;sessionRules=rules;sessionRules.maxPlayers=capacity;sessionMode=mode;sessionPvp=pvp;sessionDifficulty=difficulty;sessionBots=bots;sendRelAll("LCFG "+std::to_string(sessionRevision)+" "+body);}
    if(m_sessionJoined!=m_joinedTotal){m_sessionJoined=m_joinedTotal;sendRelAll("LCFG "+std::to_string(sessionRevision)+" "+body);}
}

void Net::lobbySetReady(bool r) {
    if (m_role == NET_HOST) lobbyCtl.setReady(m_id, r);
    else if (m_role == NET_CLIENT && m_status == NET_READY) sendRel(m_hostAddr, std::string("LRDY ") + (r ? "1" : "0"));
}
void Net::lobbyVote(int idx) {
    if (m_role == NET_HOST) lobbyCtl.vote(m_id, idx);
    else if (m_role == NET_CLIENT && m_status == NET_READY) sendRel(m_hostAddr, "LVOT " + std::to_string(idx));
}
void Net::announceNextMap(int mapId) { if (m_role == NET_HOST&&requireMap(mapId)) sendRelAll("NM " + std::to_string(mapId)); }

void Net::relayVoice(const std::string& line, int srcId, int ch, const sockaddr_in* except) {
    NetPlayer* sp = find(srcId);
    for (auto& p : m_players) {
        if (p.local || p.id == srcId) continue;
        if (except && p.addr.sin_addr.s_addr == except->sin_addr.s_addr && p.addr.sin_port == except->sin_port) continue;
        if (ch == VCH_TEAM && sp && p.team != sp->team) continue;
        if(huntActive&&huntVoiceGate&&!huntVoiceGate(srcId,p.id))continue;
        sendTo(p.addr, line);
        voiceRelayed++;
    }
}

void Net::sendVoice(int ch, uint32_t seq, const std::vector<uint8_t>& frame) {
    if (m_status != NET_READY) return;
    if (m_role == NET_CLIENT) sendTo(m_hostAddr, voiceEncodeLine(ch, seq, frame, 0));
    else if (m_role == NET_HOST) relayVoice(voiceEncodeLine(ch, seq, frame, m_id), m_id, ch, nullptr);
}
void Net::leave() {
    m_handoff=NetHandoffState();handoffPromoted=handoffRetired=handoffChanged=false;handoffPayload.clear();handoffStatus.clear();
    m_resumeToken.clear();m_resumeKeys.clear();reconnectPending=false;m_reconnectStarted=m_reconnectNext=0;
    sessionStarted=sessionFresh=false;sessionRevision=0;m_sessionBody.clear();m_sessionJoined=-1;
    m_lobbyBody.clear();
    m_lanAddresses.clear();
    huntActive=false;huntMoveGate=nullptr;huntVisibility=nullptr;huntVoiceGate=nullptr;huntFilter=nullptr;evHunt.clear();
    m_localPresentation=WeaponPresentation();
    m_localArmory=armory::WeaponConfig();localArmory=nullptr;armoryGate=nullptr;
    m_cleave.clear();meleeCover=nullptr;meleeContact=nullptr;dropkickGate=nullptr;playerPoseGate=nullptr;vehiclePose=nullptr;
    generation++; evThrowable.clear(); m_moveSeq=0; m_sendT=m_lastNow=0;
    m_ffa=false;
    pvpHealth=false;pvpEpoch=0;
    evPvp.clear();hitGate=nullptr;killHook=nullptr;damageAuthority=nullptr;
    m_stats=NetStats();m_ping=-1;m_jitter=0;m_statT=m_pingT=m_winT=0;
    m_winTxB=m_winRxB=m_winTxP=m_winRxP=0;
    evModeIn.clear();
    evExtraction.clear();
    if (m_sock != INVALID_SOCKET) {
        if (m_role == NET_CLIENT && m_haveHost) {
            char msg[64];
            snprintf(msg, sizeof(msg), "BYE %d", m_id);
            for (int i = 0; i < 3; i++) sendTo(m_hostAddr, msg);      // fire and forget: a few copies, a lost BYE would leave a ghost player until the 12 s timeout
        }
        closesocket(m_sock);
    }
    m_sock = INVALID_SOCKET;
    m_role = NET_OFF;
    m_status = NET_IDLE;
    m_statusText.clear();
    m_players.clear();
    m_bots.clear();
    m_peers.clear();
    m_haveHost = false;
    evHitBots.clear();
    evHitPlayers.clear();
    evDamage.clear();
    evPickups.clear();
    evDrops.clear();
    evPickupClaims.clear(); evPickupStates.clear(); evPickupGone.clear(); evPickupGrants.clear(); evReliable.clear(); evUpg.clear(); evRevive.clear(); evReviveHold.clear();
    m_rel.clear(); m_probes.clear();m_pvpAssembly={};
    m_hist.clear(); m_voiceRate.clear(); evVoice.clear(); evNextMap = -1; repLobby = LobbyRep(); lobbyCtl.p.clear(); lobbyCtl.countdown = -1; m_rdvOn = false; m_authNonce.clear();
    repPU.clear();
    repProjs.clear();
    repPUFresh = repProjsFresh = false;
}

void Net::sendTo(const sockaddr_in& a, const std::string& s) {
    if (m_sock == INVALID_SOCKET) return;
    int copies = 1;
    if (m_tLoss > 0.0f || m_tDup > 0.0f) {          // test hook (setTestImpairment)
        m_tSeed = m_tSeed * 1664525u + 1013904223u; float r1 = (float)((m_tSeed >> 8) & 0xFFFF) / 65536.0f;
        m_tSeed = m_tSeed * 1664525u + 1013904223u; float r2 = (float)((m_tSeed >> 8) & 0xFFFF) / 65536.0f;
        if (r1 < m_tLoss) return;
        if (r2 < m_tDup) copies = 2;
    }
    for (int c = 0; c < copies; c++) sendto(m_sock, s.c_str(), (int)s.size(), 0, (const sockaddr*)&a, sizeof(a));
    m_winTxB += (long long)(s.size() + 28) * copies; m_winTxP += copies;
}
void Net::setTestImpairment(float loss, float dup, unsigned seed) { m_tLoss = loss; m_tDup = dup; m_tSeed = seed; }
bool Net::isPeer(const sockaddr_in& a) const {
    for (auto& p : m_peers) if (p.sin_addr.s_addr == a.sin_addr.s_addr && p.sin_port == a.sin_port) return true;
    return false;
}
NetPlayer* Net::findByAddr(const sockaddr_in& a) {
    for (auto& p : m_players) if (!p.local && p.addr.sin_addr.s_addr == a.sin_addr.s_addr && p.addr.sin_port == a.sin_port) return &p;
    return nullptr;
}
void Net::sendLinesTo(const sockaddr_in& a, const std::vector<std::string>& lines, const std::string& header) {
    for (auto& d : netPackLines(lines, header)) sendTo(a, d);
}
void Net::sendLinesAllPeers(const std::vector<std::string>& lines, const std::string& header) {
    std::vector<std::string> dg = netPackLines(lines, header);
    for (auto& p : m_peers) for (auto& d : dg) sendTo(p, d);
}
void Net::removePlayerByIndex(size_t i, const char* why) {
    if (i >= m_players.size() || m_players[i].local) return;
    NetPlayer p = m_players[i];
    m_resumeKeys.erase(p.id);
    for (size_t k = 0; k < m_peers.size(); k++)
        if (m_peers[k].sin_addr.s_addr == p.addr.sin_addr.s_addr && m_peers[k].sin_port == p.addr.sin_port) { m_peers.erase(m_peers.begin() + k); break; }
    relDrop(p.addr);
    logLine("net: player %d (%s) %s", p.id, p.name.c_str(), why);
    m_players.erase(m_players.begin() + i);
    lobbyCtl.remove(p.id); m_hist.erase(p.id); m_voiceRate.erase(p.id);m_cleave.erase(p.id);
    if (m_role == NET_HOST) sendRelAll("PX " + std::to_string(p.id));     // tell the other clients now instead of letting them time it out
}

Net::RelPeer* Net::relFor(const sockaddr_in& a, bool create) {
    for (auto& r : m_rel) if (r.addr.sin_addr.s_addr == a.sin_addr.s_addr && r.addr.sin_port == a.sin_port) return &r;
    if (!create || m_rel.size() >= 8) return nullptr;
    m_rel.push_back(RelPeer());
    m_rel.back().addr = a;
    return &m_rel.back();
}
void Net::relDrop(const sockaddr_in& a) {
    for (size_t i = 0; i < m_rel.size(); i++)
        if (m_rel[i].addr.sin_addr.s_addr == a.sin_addr.s_addr && m_rel[i].addr.sin_port == a.sin_port) { m_rel.erase(m_rel.begin() + i); return; }
}
void Net::sendRel(const sockaddr_in& a, const std::string& payload) {
    RelPeer* r = relFor(a, true);
    if (!r) return;
    r->tx.push(payload);
    std::vector<std::string> wire;
    r->tx.due(realNow(), wire);
    for (auto& w : wire) sendTo(a, w);
}
void Net::sendRelAll(const std::string& payload) {
    for (auto& p : m_peers) sendRel(p, payload);
}
void Net::relTick(float now) {
    for (auto& r : m_rel) {
        std::vector<std::string> wire;
        r.tx.due(now, wire);
        for (auto& w : wire) sendTo(r.addr, w);
    }
}
void Net::noteDeath(int id) {
    if (m_role != NET_HOST) return;
    NetEvent e; e.type = NETEV_DEATH; e.a = id;
    sendRelAll(netEncodeEV(e));
}
NetStats Net::stats() const { return m_stats; }
void Net::sendPvp(const std::string& line, bool reliable) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    if(huntActive&&huntFilter) {
        for(const auto& p:m_players)if(!p.local) {
            const auto filtered=huntFilter(p.id,line);if(filtered.empty())continue;
            if(reliable)sendRel(p.addr,filtered);else sendTo(p.addr,filtered);
        }
    }else for(const auto& packet:netPvpPackets(line)){if(reliable)sendRelAll(packet);else sendAllPeers(packet);}
}
void Net::sendSquad(const std::string& line,int team,bool reliable) {
    if(m_role!=NET_HOST||line.empty()||line.size()>1000)return;
    for(const auto& p:m_players)if(!p.local&&(m_coop||p.team==team)) {
        if(reliable)sendRel(p.addr,line);else sendTo(p.addr,line);
    }
}
void Net::setAssignedTeam(int id,int team) {
    if(team<0||team>1)return;
    if(auto* p=find(id))p->team=team;
    if(id==m_id)m_team=team;
}
void Net::sendHunt(const std::string& line,bool reliable,int recipient) {
    if(m_role!=NET_HOST||line.empty()||line.size()>1000)return;
    for(const auto& p:m_players)if(!p.local&&(!recipient||recipient==p.id)) {
        if(reliable)sendRel(p.addr,line);else sendTo(p.addr,line);
    }
}
void Net::sendExtraction(const std::string& line,bool reliable) {
    if(m_role!=NET_HOST || line.size()>1000) return;
    if(reliable)sendRelAll(line);else sendAllPeers(line);
}
void Net::sendModeInput(const std::string& line) {
    if (m_role == NET_CLIENT && m_haveHost) {
        if(line.compare(0,5,"MI X ")==0||line.compare(0,5,"MI A ")==0||line.compare(0,5,"MI V ")==0)sendTo(m_hostAddr,line); // repeating short leases; stale input must not block combat events
        else sendRel(m_hostAddr, line);
    }
}
void Net::hostInjectHit(int shooter, int target, float dmg) {
    if (m_role != NET_HOST) return;
    char b[128];
    const auto token=netArmoryEncode(armory::WeaponConfig());
    snprintf(b, sizeof b, "HP %d %d %.1f 0 %d %d %d 0 -1 %s", shooter, target, dmg,pvpEpoch,find(shooter)?find(shooter)->pvpLife:0,find(target)?find(target)->pvpLife:0,token.c_str());
    sockaddr_in a{};
    handle(b, a, 0.0f);
}
void Net::sendRevive(const std::string& line, bool reliable) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    if (reliable) sendRelAll(line); else sendAllPeers(line);
}
void Net::sendReviveHold(int target, bool on) {
    if (m_role == NET_CLIENT && m_haveHost) sendTo(m_hostAddr, "VH " + std::to_string(target) + (on ? " 1" : " 0"));
}
void Net::sendMatch(NetMatch m, bool reliable) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    m.seq = ++m_matchSeq;
    if (reliable) sendRelAll(netEncodeM(m)); else sendAllPeers(netEncodeM(m));
}
void Net::sendBotDead(int botId) { if (m_role == NET_HOST && !m_peers.empty()) sendRelAll("BD " + std::to_string(botId)); }
void Net::sendEvent(const NetEvent& e) { if (m_role == NET_HOST) sendRelAll(netEncodeEV(e)); }
void Net::sendPickup(const NetPickup& p, bool reliable) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    if (reliable) sendRelAll(netEncodeU(p)); else sendAllPeers(netEncodeU(p));
}
void Net::sendPickupGone(int id, int exceptPlayer) {
    if (m_role != NET_HOST) return;
    for (auto& p : m_players) {
        if (p.local || p.id == exceptPlayer) continue;
        sendRel(p.addr, "UX " + std::to_string(id));
    }
}
void Net::sendPickupGrant(int playerId, int id) {
    if (m_role != NET_HOST) return;
    NetPlayer* p = find(playerId);
    if (p && !p->local) sendRel(p->addr, "UG " + std::to_string(id));
}
// A level table holds one number per weapon slot (WEAPON_STORAGE_CAP), so it is well over 200 characters.
void Net::sendUpg(int playerId, const std::string& line) {
    if (m_role != NET_HOST || line.size() > UPG_LINE_MAX) return;
    if (playerId == 0) { sendRelAll(line); return; }
    NetPlayer* p = find(playerId);
    if (p && !p->local) sendRel(p->addr, line);
}
void Net::requestUpg(const std::string& line) {
    if (m_role == NET_CLIENT && m_haveHost && line.size() <= UPG_LINE_MAX) sendRel(m_hostAddr, line);
}
void Net::claimPickup(int id) {
    if (m_role == NET_CLIENT && m_haveHost) sendRel(m_hostAddr, "UC " + std::to_string(id));
}

void Net::sendAllPeers(const std::string& s) {
    for (auto& p : m_peers) sendTo(p, s);
}

NetPlayer* Net::find(int id) {
    for (auto& p : m_players) if (p.id == id) return &p;
    return nullptr;
}

void Net::addPlayerLine(const std::string& line, float now, const sockaddr_in* from) {
    int id = 0, team = 0, alive = 1, wpn = 0, k = 0, d = 0;
    float x = 0, y = 0, z = 0, yaw = 0, pitch = 0, hp = 100;
    char nm[24] = {0};
    int att = 0,ep=0,life=0; unsigned seq=0; double stamp=0;
    WeaponPresentation pose;armory::WeaponConfig config;char token[29]={};int consumed=0;
    int n = sscanf(line.c_str(), "P %d %d %f %f %f %f %f %f %d %d %d %d %23s %d %u %lf %d %d %d %d %d %d %d %d %d %28s%n",
                   &id, &team, &x, &y, &z, &yaw, &pitch, &hp, &alive, &wpn, &k, &d, nm, &att,&seq,&stamp,&ep,&life,
                   &pose.flags,&pose.camo,&pose.phase,&pose.phaseU,&pose.shellCount,&pose.actionU,&pose.shot,token,&consumed);
    if(n!=26 || !validWeaponPresentation(pose) || !netArmoryDecode(token,config) || config.weapon!=wpn)return;
    // Optional locomotion block: all of it or nothing, with no trailing data.
    LocoState loco;bool hasLoco=false;
    {
        std::istringstream tail(line.substr((size_t)consumed));std::string extra;
        if((tail>>std::ws).peek()!=std::char_traits<char>::eof()) {
            if(!locoRead(tail,loco)||(tail>>extra))return;
            hasLoco=true;
        }
    }
    if (id <= 0 || life<0 || ep<0 || !std::isfinite(hp) || hp<0 || hp>10000 || !std::isfinite(x+y+z+yaw+pitch) || std::fabs(x)+std::fabs(y)+std::fabs(z)>100000 || !std::isfinite(stamp)) return;
    NetPlayer* p = find(id);
    if (m_role == NET_HOST) {                               // clients may only report themselves, and never create players (a late "P" after BYE made ghosts)
        if (!from) return;
        NetPlayer* own = findByAddr(*from);
        if (!own || own->id != id) return;
        p = own;
        if(p->disconnected)return; // A stale owner pose cannot heal/teleport a reserved body; token reclaim comes first.
        p->lastHeard=now; // Authenticated spectators/dead peers still send keepalives even when pose policy rejects them.
        p->disconnected=false;
        team = p->team;                                     // host is the authority on teams
        // The host owns life and death in PvP. A dead body stays where it
        // fell: accepting later poses would let an owner that missed its death
        // message walk the authoritative corpse across the map.
        if(pvpHealth && !p->alive)return;
        if(pvpHealth && (ep!=pvpEpoch || life!=p->pvpLife))return;
        if(!pvpHealth && (ep!=pvpEpoch || life<p->pvpLife))return;
        // Reject stale ownership samples before a mode gate changes its
        // authoritative position, movement budget or hit-test state. The
        // interpolation queue also checks ordering, but it runs too late to
        // undo side effects in Hunt's movement validator.
        if(p->ownerLife==life&&p->moveSeq&&
           ((int32_t)(seq-p->moveSeq)<=0||stamp<p->moveTime))return;
        if(playerPoseGate&&!playerPoseGate(id))return;
        if(!acceptArmory(id,config))return;
        if(huntActive&&huntMoveGate) {
            Vec3 proposed(x,y,z);
            if(!huntMoveGate(id,proposed,yaw,pitch,pose.flags))return;
            x=proposed.x;y=proposed.y;z=proposed.z;
        }
        if(m_role==NET_HOST&&vehiclePose){Vec3 seat(x,y,z);if(!vehiclePose(id,seat))return;x=seat.x;y=seat.y;z=seat.z;}
        if(p->gunshipLocked){x=p->x;y=p->y;z=p->z;yaw=p->yaw;pitch=-.55f;pose.flags=WP_CROUCH;hasLoco=false;}
    }
    if(p && p->local)return;
    // Late roster packets from the previous round must not restore its counters.
    if(m_role==NET_CLIENT && (ep!=pvpEpoch || (p && life<p->pvpLife)))return;
    if (!p) {
        if(m_players.size()>=NET_MAX_PLAYERS)return;
        NetPlayer np;
        np.id = id;
        np.team = team;
        np.name = nm[0] ? std::string(nm) : std::string("PLAYER");
        np.rx = x; np.ry = y; np.rz = z; np.rYaw = yaw;
        m_players.push_back(np);
        p = &m_players.back();
    }
    if(m_role==NET_CLIENT&&huntActive&&p->huntHideSeq&&seq<=p->huntHideSeq)return;
    // A new authoritative life is a discontinuity, even if its first roster
    // relay carries the previous owner's movement sequence. Never blend its
    // spawn with a corpse or reject that first position as an old pose.
    if(pvpHealth&&life!=p->ownerLife)p->motion=NetMotion();
    NetMotion::Sample sample; sample.seq=seq;sample.time=stamp;sample.arrival=now;sample.pos=Vec3(x,y,z);sample.yaw=yaw;sample.pitch=pitch;sample.alive=alive!=0;
    p->lastHeard=now; // relays can repeat an owner's last sample while it is in flight
    if(!p->motion.push(sample))return;
    p->huntVisible=true;p->huntSeen=now;
    p->moveSeq=seq;p->moveTime=stamp;
    p->ownerLife=life;p->armoryConfig=config;p->armoryConfigured=true;
    pose.camo=config.skin;
    pose.configuration=config;pose.armoryConfigured=true;
    p->presentation=pose;
    p->hasLoco=hasLoco;p->loco=loco;
    bool wasAlive = p->alive;
    p->attach = netArmoryAttach(config); // legacy appearance cache is derived, never a second source of stats
    p->team = team;
    p->x = x; p->y = y; p->z = z;
    p->yaw = yaw; p->pitch = pitch;
    if(!pvpHealth || m_role!=NET_HOST) {
        if(!pvpHealth || (ep==pvpEpoch && life>=p->pvpLife)) {
            bool live=alive!=0&&(!pvpHealth||life>p->pvpLife||p->alive);
            p->health=live?hp:0;p->alive=live;p->pvpLife=life;
        }
    }
    p->weapon = wpn >= 0 && wpn < WEAPON_COUNT ? wpn : W_M4;
    if(!pvpHealth || m_role!=NET_HOST){p->kills=k;p->deaths=d;}
    if (nm[0] && m_role != NET_HOST) p->name = nm;   // host is the authority on (unique) names
    p->lastHeard = now;
    if (m_role == NET_HOST && wasAlive && !p->alive && !p->local) noteDeath(p->id);
}

void Net::handle(const char* line, const sockaddr_in& from, float now) {
    if(handoffHandle(line,from,now))return;
    // During transfer only authenticated control and reliable acknowledgements
    // may advance. Dropped gameplay intents must never spend after promotion.
    if(handoffBusy()&&strncmp(line,"R ",2)&&strncmp(line,"K ",2))return;
    if (strncmp(line, "DISC", 4) == 0 && m_role == NET_HOST) {
        logLine("net: discovery ping from %d.%d.%d.%d:%d", (from.sin_addr.s_addr & 255), (from.sin_addr.s_addr >> 8) & 255,
                (from.sin_addr.s_addr >> 16) & 255, (from.sin_addr.s_addr >> 24) & 255, (int)ntohs(from.sin_port));
        char msg[64];
        snprintf(msg, sizeof(msg), "OFFER %d", ntohs(m_bcast.sin_port));
        sendTo(from, msg);
        return;
    }
    if (strncmp(line, "LQ ", 3) == 0 && m_role == NET_HOST) {       // lobby browser query: answer with the host info packet (lobby.cpp)
        int qp = 0; unsigned tok = 0;
        if (sscanf(line, "LQ %d %u", &qp, &tok) == 2 && !m_lobbyBody.empty()) {
            std::string r = "LI " + std::to_string(tok) + " " + m_lobbyBody;
            if (r.size() <= 600) sendTo(from, r);
        }
        return;
    }
    if (strncmp(line, "RVPUNCH ", 8) == 0 && m_rdvOn && from.sin_addr.s_addr == m_rdvAddr.sin_addr.s_addr && from.sin_port == m_rdvAddr.sin_port) {
        std::string ip; int port = 0;
        if (!rdvParseAddr(line + 8, ip, port)) return;
        sockaddr_in peer = mkAddr(ip.c_str(), port);
        for (int k = 0; k < 3; k++) sendTo(peer, "PUNCH");          // opens our NAT for the other side's packets
        if (m_role == NET_CLIENT && m_joinPhase == 3) {
            m_joinTarget = peer; m_joinDirect = true; m_joinPhase = 1; m_joinStart = 0; m_joinNext = 0;
            m_statusText = "SEARCHING FOR HOST...";
            logLine("net: rendezvous introduced host %s", ip.c_str());
        }
        return;
    }
    if (strncmp(line, "RVERR", 5) == 0 && m_role == NET_CLIENT && m_joinPhase == 3) {
        m_status = NET_FAILED; m_statusText = "HOST NOT REGISTERED AT THE RENDEZVOUS SERVER"; m_joinPhase = 0;
        return;
    }
    if (strncmp(line, "PUNCH", 5) == 0) return;
    if (strncmp(line, "AUTH ", 5) == 0 && m_role == NET_CLIENT && m_haveHost && from.sin_addr.s_addr == m_hostAddr.sin_addr.s_addr && from.sin_port == m_hostAddr.sin_port) {
        if (m_joinPw.empty()) {
            m_status = NET_FAILED; m_statusText = "PASSWORD REQUIRED"; m_joinPhase = 0; g_netNeedPassword = true;
            return;
        }
        m_authNonce = line + 5; m_joinNext = 0;                      // HELLO again at once, now with the proof
        return;
    }
    if (strncmp(line, "OFFER", 5) == 0 && m_role == NET_CLIENT) {
        if(m_status==NET_READY || (m_joinDirect && (from.sin_addr.s_addr!=m_joinTarget.sin_addr.s_addr || from.sin_port!=m_joinTarget.sin_port)))return;
        if (!m_haveHost) logLine("net: host found, handshaking");
        m_hostAddr = from;
        m_haveHost = true;
        m_joinPhase = 2;
        m_joinNext = 0;
        return;
    }
    if (strncmp(line, "WELCOME", 7) == 0 && m_role == NET_CLIENT) {
        if(m_status==NET_READY || !m_haveHost || from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr || from.sin_port!=m_hostAddr.sin_port)return;
        int id = 0, team = 0, coop = 1, mapId = 0, zomb = 0, ver = -1;
        char resume[49]={};int resumed=0;
        int got = sscanf(line, "WELCOME %d %d %d %d %d %d %48s %d", &id, &team, &coop, &mapId, &zomb, &ver,resume,&resumed);
        if (got < 4) return;
        if (got < 6 || ver != NET_PROTO || !netRosterCompatible(line)) {            // host without / with another protocol/content version
            m_status = NET_FAILED;
            m_statusText = ver==NET_PROTO?"ARSENAL MISMATCH - USE THE SAME BUILD":"VERSION MISMATCH - UPDATE BREACH ON BOTH PCS";
            m_joinPhase = 0;
            logLine("net: host protocol %d != %d, refusing", got >= 6 ? ver : 0, NET_PROTO);
            return;
        }
        if(netMapError(mapId)) {
            if(id>0)sendTo(from,"BYE "+std::to_string(id));
            requireMap(mapId);return;
        }
        if(resumed) {
            if(id!=m_id||m_resumeToken.empty()||m_resumeToken!=resume)return;
            // RCN carries the authoritative body state on the existing reliable channel.
            return;
        }
        m_resumeToken=got>=7&&strcmp(resume,"-")?resume:"";
        m_zombie = zomb>=0 && zomb<=3 ? zomb : 0;
        m_bots.clear();
        m_haveMatch = false; repMatchFresh = false;
        m_id = id;
        m_team = team;
        m_coop = coop != 0;
        m_map = mapId;
        m_players.clear();
        NetPlayer me;
        me.id = id;
        me.team = team;
        me.local = true;
        me.name = m_name;
        me.health = 100;
        me.skin = m_skin;
        me.level = m_ident[0]; me.title = m_ident[1]; me.emblem = m_ident[2]; me.charm = m_ident[3];
        me.rx = 0; me.ry = 0; me.rz = 25;
        m_players.push_back(me);
        m_status = NET_READY;
        m_statusText = "CONNECTED";
        m_joinPhase = 0;
        m_lastHost = realNow();
        m_lastNow = 0;
        logLine("net: joined as id %d team %d", id, team);
        return;
    }
    if (strncmp(line, "DENY", 4) == 0 && m_role == NET_CLIENT) {
        if(m_status==NET_READY || !m_haveHost || from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr || from.sin_port!=m_hostAddr.sin_port)return;
        m_status = NET_FAILED;
        m_statusText = strstr(line,"resume") ? "RECONNECT GRACE EXPIRED" : (strstr(line, "version") ? "VERSION MISMATCH - UPDATE BREACH ON BOTH PCS" : (strstr(line, "password") ? "WRONG PASSWORD" : (strstr(line, "banned") ? "YOU ARE BANNED FROM THIS SERVER" : "HOST REFUSED - SERVER FULL")));
        if(strstr(line,"roster"))m_statusText="ARSENAL MISMATCH - USE THE SAME BUILD";
        m_joinPhase = 0;
        return;
    }
    if (strncmp(line, "HELLO", 5) == 0 && m_role == NET_HOST) {
        if(handoffBusy()){sendTo(from,"DENY transfer");return;}
        if (!netHelloVersionOk(line)) {               // old / unknown client: refuse before it joins the peer list
            sendTo(from, "DENY version");
            logLine("net: refused a client with a different protocol version (host is %d)", NET_PROTO);
            return;
        }
        if(!netRosterCompatible(line)){sendTo(from,"DENY roster");return;}
        bool known = false;
        for (auto& p : m_peers) if (p.sin_addr.s_addr == from.sin_addr.s_addr && p.sin_port == from.sin_port) known = true;
        if (!known && bans.banned(from.sin_addr.s_addr)) { sendTo(from, "DENY banned"); return; }
        char helloName[24] = {0}, proof[80] = {0},resume[49]={}; int helloVersion = 0, preferred = -1;
        int helloFields = sscanf(line, "HELLO %23s %d %d %79s %48s", helloName, &helloVersion, &preferred, proof,resume);
        if (helloFields < 3 || preferred < -1 || preferred > 1) { sendTo(from, "DENY team"); return; }
        NetPlayer* reclaim=nullptr;
        if(helloFields>=5&&strcmp(resume,"-")) {
            for(const auto& key:m_resumeKeys)if(key.second==resume){reclaim=find(key.first);break;}
            if(!reclaim||now-reclaim->lastHeard>27.f){sendTo(from,"DENY resume");return;}
            // A bearer credential may reclaim a stale body, never replace a healthy live connection.
            if(!known&&!reclaim->disconnected&&now-reclaim->lastHeard<2.f){sendTo(from,"DENY resume");return;}
        }
        if (!known && !reclaim && (int)m_peers.size() >= m_maxPlayers - 1) {sendTo(from,"DENY full");return;}
        if (!known && !reclaim && !m_password.empty()) {     // A resume credential was issued only after the original password check.
            std::pair<float, int>& pf = m_pwFail[from.sin_addr.s_addr];
            if (now - pf.first > 60.0f) { pf.first = now; pf.second = 0; }
            if (pf.second >= 8) return;                       // brute force guard: 8 wrong proofs per minute per IP, then silence
            std::string nonce = netxMakeNonce(m_secret, from.sin_addr.s_addr, from.sin_port);
            if (helloFields < 4 || !strcmp(proof,"-")) { sendTo(from, "AUTH " + nonce); return; }
            if (netxPasswordProof(nonce, m_password) != proof) { pf.second++; sendTo(from, "DENY password"); logLine("net: wrong password from %s", netxIpToString(from.sin_addr.s_addr).c_str()); return; }
        }
        if(reclaim) {
            const sockaddr_in previous=reclaim->addr;
            const bool changed=previous.sin_addr.s_addr!=from.sin_addr.s_addr||previous.sin_port!=from.sin_port;
            for(auto& address:m_peers)if(address.sin_addr.s_addr==previous.sin_addr.s_addr&&address.sin_port==previous.sin_port)address=from;
            for(auto& channel:m_rel)if(channel.addr.sin_addr.s_addr==previous.sin_addr.s_addr&&channel.addr.sin_port==previous.sin_port)channel.addr=from;
            // A duplicated HELLO may follow RCA. Only a replacement endpoint
            // starts another recovery; a healthy same-endpoint retry is inert.
            reclaim->addr=from;reclaim->lastHeard=now;
            reclaim->disconnected=reclaim->disconnected||changed;
            if(changed)m_joinedTotal++;
            known=true;
        }
        if (!known) { m_peers.push_back(from); m_joinedTotal++; }
        int id = 0, team = 0;
        char nm[24] = {0};
        sscanf(line, "HELLO %23s", nm);
        // a client is identified by where it sends from (ip:port), NOT by name: every client defaults to the same name
        for (auto& p : m_players) {
            if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                id = p.id; team = p.team; p.lastHeard = now;   // HELLO retry from an already-welcomed client
            }
        }
        if (id == 0) {
            // Reserve the entire bot identity range even after many humans
            // have joined/left the same session. IDs are never reused here.
            if(m_nextId>=matchset::BOT_ID_BASE&&m_nextId<matchset::BOT_ID_BASE+matchset::PLAYERS_MAX)
                m_nextId=matchset::BOT_ID_BASE+matchset::PLAYERS_MAX;
            id = m_nextId++;
            m_players.push_back(NetPlayer{});
            NetPlayer& np = m_players.back();
            np.id = id;
            if (!m_coop && preferred >= 0) np.team = preferred;
            else { int c0 = 0, c1 = 0; for (auto& q : m_players) if (q.id != id) (q.team == 0 ? c0 : c1)++; np.team = c0 < c1 ? 0 : (c1 < c0 ? 1 : id % 2); }
            lobbyCtl.add(id, np.team);
            std::string base = nm[0] ? std::string(nm) : std::string("PLAYER");
            std::string uniq = base;
            for (int n = 2; n < 100; n++) {   // keep names unique so the scoreboard is readable
                bool used = false;
                for (auto& q : m_players) if (_stricmp(q.name.c_str(), uniq.c_str()) == 0) used = true;
                if (!used) break;
                char suffix[8];
                snprintf(suffix, sizeof(suffix), "%d", n);
                uniq = base.substr(0, 15 - strlen(suffix)) + suffix;
            }
            np.name = uniq;
            np.rx = 0; np.ry = 0; np.rz = 25;
            np.lastHeard = now;
            np.addr = from;
            team = np.team;
            m_resumeKeys[id]=resumeSecret();
        }
        char msg[384];
        const auto key=m_resumeKeys.find(id);const std::string credential=key!=m_resumeKeys.end()&&!key->second.empty()?key->second:"-";
        snprintf(msg, sizeof(msg), "WELCOME %d %d %d %d %d %d %s %d", id, team, m_coop ? 1 : 0, m_map, m_zombie, NET_PROTO,credential.c_str(),reclaim?1:0);
        sendTo(from, std::string(msg)+netRosterTag());
        if(reclaim) {
            sendReconnectState(*reclaim);
            logLine("net: resumed existing vulnerable slot %d",id);
        }
        logLine("net: player %d (%s) joined team %d from port %d", id, find(id) ? find(id)->name.c_str() : nm, team, (int)ntohs(from.sin_port));
        return;
    }
    if(strncmp(line,"RCN ",4)==0&&m_role==NET_CLIENT) {
        if(!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port||(m_status!=NET_LOST&&m_status!=NET_READY))return;
        int id=0,epoch=0,life=0,alive=0;float x=0,y=0,z=0,yaw=0,hp=0;char credential[49]={},extra=0;
        if(sscanf(line,"RCN %d %d %d %f %f %f %f %f %d %48s %c",&id,&epoch,&life,&x,&y,&z,&yaw,&hp,&alive,credential,&extra)!=10||
           id!=m_id||m_resumeToken.empty()||m_resumeToken!=credential||epoch<0||life<0||alive<0||alive>1||!std::isfinite(x+y+z+yaw+hp)||hp<0||hp>10000)return;
        NetPlayer* own=find(m_id);
        if(pvpHealth&&(epoch<pvpEpoch||(epoch==pvpEpoch&&own&&life<own->pvpLife)))return;
        // Reclaim authenticates the transport, not a new PvP spawn. Its body
        // correction is valid only for the life the owner already applied.
        // A future life/match still completes RCA so the host can resume PS/PV
        // delivery; it must not make our next pose falsely acknowledge PS.
        const bool restoreBody=!pvpHealth||(epoch==pvpEpoch&&own&&life==own->pvpLife&&(own->alive||!alive));
        if(restoreBody) {
            reconnectState=NetPlayer();reconnectState.id=id;reconnectState.pvpLife=life;reconnectState.x=x;reconnectState.y=y;reconnectState.z=z;reconnectState.yaw=yaw;reconnectState.health=hp;reconnectState.alive=alive;
            m_local[0]=x;m_local[1]=y;m_local[2]=z;m_local[3]=yaw;m_localHp=hp;m_localAlive=alive!=0;
            if(own){own->health=hp;own->alive=alive;own->pvpLife=life;own->x=own->rx=x;own->y=own->ry=y;own->z=own->rz=z;}
        }
        if(m_status==NET_LOST)logLine("net: recovered existing slot %d life %d health %.1f",id,life,hp);
        reconnectPending=restoreBody;
        m_status=NET_READY;m_statusText=restoreBody?"RECONNECTED - EXISTING LIFE RESTORED":"RECONNECTED - WAITING FOR SPAWN ASSIGNMENT";m_lastHost=now;m_reconnectStarted=m_reconnectNext=0;
        sendRel(m_hostAddr,"RCA "+std::to_string(m_id)+" "+m_resumeToken);
        return;
    }
    if (from.sin_family != 0) {                                  // source gate (family 0 = internal call): only the host / known peers may talk to us
        if (m_role == NET_HOST && !isPeer(from)) return;
        if (m_role == NET_CLIENT && !(m_haveHost && m_hostAddr.sin_addr.s_addr == from.sin_addr.s_addr && m_hostAddr.sin_port == from.sin_port)) return;
    }
    if(strncmp(line,"RCA ",4)==0&&m_role==NET_HOST) {
        int id=0;char key[49]={},extra=0;
        if(sscanf(line,"RCA %d %48s %c",&id,key,&extra)!=2)return;
        auto* body=findByAddr(from);auto credential=m_resumeKeys.find(id);
        if(!body||body->id!=id||credential==m_resumeKeys.end()||credential->second!=key)return;
        const bool awaiting=body->disconnected;body->disconnected=false;body->lastHeard=now;
        if(awaiting)sendReconnectState(*body); // Includes damage received while the client awaited its first correction.
        return;
    }
    if(m_role==NET_HOST&&from.sin_family) {
        const auto* owner=findByAddr(from);
        if(owner&&owner->disconnected&&strncmp(line,"R ",2)!=0&&strncmp(line,"K ",2)!=0&&strncmp(line,"BYE",3)!=0)
            return; // Wrapper/ACK/leave remain live; gameplay waits for authenticated body recovery.
    }
    if(strcmp(line,"RCS")==0&&m_role==NET_CLIENT&&!m_resumeToken.empty()&&kickedText.empty()) {
        m_status=NET_LOST;m_statusText="RECONNECTING - YOUR BODY REMAINS VULNERABLE";
        if(!m_reconnectStarted)m_reconnectStarted=now;
        m_reconnectNext=0;return;
    }
    if (strncmp(line, "KICK ", 5) == 0 && m_role == NET_CLIENT) {
        kickedText = line[5] == 'B' ? "BANNED: " : "KICKED: ";
        kickedText += strlen(line) > 7 ? line + 7 : "";
        m_status = NET_LOST; m_statusText = kickedText;
        logLine("net: %s", kickedText.c_str());
        return;
    }
    if(!strncmp(line,"DRI ",4)||!strncmp(line,"DRA ",4)||!strncmp(line,"DRH ",4)||!strncmp(line,"DRS ",4)) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        const bool snapshot=line[2]=='S';
        if(strlen(line)<=2600&&evThrowable.size()<256&&((m_role==NET_HOST&&sender&&!snapshot)||(m_role==NET_CLIENT&&hostSource&&snapshot)))evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='C' && line[1] && line[2]==' ' && strchr("RDBQ",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        const bool request=line[1]=='R'||line[1]=='Q';
        if(strlen(line)<=700&&evThrowable.size()<256&&((m_role==NET_HOST&&sender&&request)||(m_role==NET_CLIENT&&hostSource&&!request)))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='Q' && line[1] && line[2]==' ' && strchr("RS",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(strlen(line)<=700&&evThrowable.size()<256&&((m_role==NET_HOST&&sender&&line[1]=='R')||(m_role==NET_CLIENT&&hostSource&&line[1]=='S')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='D' && line[1] && line[2]==' ' && strchr("RS",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(evThrowable.size()<256&&((m_role==NET_HOST&&sender&&line[1]=='R')||(m_role==NET_CLIENT&&hostSource&&line[1]=='S')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='W' && line[1] && line[2]==' ' && strchr("RSX",line[1])) {
        auto* sender=findByAddr(from);
        bool hostSource=from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(evThrowable.size()<256&&((m_role==NET_HOST&&sender&&line[1]=='R')||(m_role==NET_CLIENT&&hostSource&&line[1]!='R')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='A' && line[1] && line[2]==' ' && strchr("RSM",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(evThrowable.size()<256&&((m_role==NET_HOST&&sender&&line[1]=='R')||(m_role==NET_CLIENT&&hostSource&&line[1]!='R')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(line[0]=='G' && line[1] && line[2]==' ' && strchr("RSA",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(evThrowable.size()<256&&((m_role==NET_HOST&&sender&&line[1]=='R')||(m_role==NET_CLIENT&&hostSource&&line[1]!='R')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if(strncmp(line,"RCV ",4)==0) {
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(m_role==NET_CLIENT&&hostSource&&strlen(line)<=700&&evThrowable.size()<256)evThrowable.push_back({0,line});
        return;
    }
    if(strncmp(line,"DK ",3)==0) {   // Host dropkick knockdown arm for the victim (dropkick.cpp).
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(m_role==NET_CLIENT&&hostSource&&strlen(line)<=200&&evThrowable.size()<256)evThrowable.push_back({0,line});
        return;
    }
    if(line[0]=='R' && (line[1]=='K'||line[1]=='I') && line[2]==' ') {   // Authoritative RPG / Rocket Riot impulses.
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(m_role==NET_CLIENT&&hostSource&&strlen(line)<=200&&evThrowable.size()<256)evThrowable.push_back({0,line});
        return;
    }
    if(line[0]=='T' && line[1] && line[2]==' ' && strchr("YRSDFOJBXKPQU",line[1])) {
        NetPlayer* sender=m_role==NET_HOST?findByAddr(from):nullptr;
        const bool hostSource=m_haveHost&&from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr&&from.sin_port==m_hostAddr.sin_port;
        if(evThrowable.size()<256 && ((m_role==NET_HOST && sender && line[1]=='R') || (m_role==NET_CLIENT && hostSource && line[1]!='R')))
            evThrowable.push_back({sender?sender->id:0,line});
        return;
    }
    if (strncmp(line, "VC ", 3) == 0) {
        if(huntActive&&m_role==NET_CLIENT&&(!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port))return;
        int ch = 0, src = 0; uint32_t sq = 0; std::vector<uint8_t> fr;
        if (!voiceDecodeLine(line, ch, sq, fr, src)) return;
        if (m_role == NET_HOST) {
            NetPlayer* sp = findByAddr(from);
            if (!sp) return;
            VoiceRate& vr = m_voiceRate[sp->id];             // 25 frames/s, burst 8: more than a talker can legitimately send
            if (vr.last < 0) vr.last = now;
            vr.tokens = std::min(8.0f, vr.tokens + (now - vr.last) * 25.0f); vr.last = now;
            if (vr.tokens < 1.0f) { voiceDropped++; return; }
            vr.tokens -= 1.0f;
            relayVoice(voiceEncodeLine(ch, sq, fr, sp->id), sp->id, ch, &from);
            if (sp->id != m_id && (ch == VCH_ALL || sp->team == m_team) && (!huntActive||!huntVoiceGate||huntVoiceGate(sp->id,m_id))) { if (evVoice.size() < 64) { EvVoice e; e.src = sp->id; e.ch = ch; e.seq = sq; e.frame = fr; evVoice.push_back(e); } }
        } else if (src > 0 && src != m_id) {
            if (evVoice.size() < 64) { EvVoice e; e.src = src; e.ch = ch; e.seq = sq; e.frame = fr; evVoice.push_back(e); }
        }
        return;
    }
    if(line[0]=='H'&&line[1]&&line[2]==' '&&strchr("UATCWEZRKJ",line[1])&&m_role==NET_CLIENT) {
        if(!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port||strlen(line)>1000)return;
        if(line[1]=='Z') {
            int epoch,id,life,team;unsigned move=0;char name[24]={};
            if(sscanf(line,"HZ %d %d %d %d %u %23s",&epoch,&id,&life,&team,&move,name)!=6||epoch!=pvpEpoch||id==m_id||id<=0||team<0||team>1)return;
            NetPlayer* p=find(id);
            if(!p&&m_players.size()<NET_MAX_PLAYERS){NetPlayer n;n.id=id;m_players.push_back(n);p=&m_players.back();}
            if(p&&life>=p->pvpLife){
                // A delayed visibility-loss packet must not erase a newer
                // visible pose, nor carry its sequence barrier into a new life.
                if(life==p->pvpLife&&p->moveSeq&&(int32_t)(move-p->moveSeq)<0)return;
                if(life>p->pvpLife)p->huntHideSeq=0;
                p->huntHideSeq=std::max(p->huntHideSeq,move);p->huntVisible=false;p->huntSeen=now;p->lastHeard=now;p->pvpLife=life;p->team=team;p->name=name;p->x=p->y=p->z=p->rx=p->ry=p->rz=0;p->motion=NetMotion();
            }
        }else {if(evHunt.size()>=128)evHunt.erase(evHunt.begin());evHunt.push_back(line);}
        return;
    }
    if(strncmp(line,"LCFG ",5)==0) {
        if(m_role!=NET_CLIENT||!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port)return;
        unsigned rev=0;int map,coop,zombie,mode,pvp,diff,bots,started,maxp,round,freeze,flags,stamina;char hcToken[hostcfg::WIRE_TOKEN_MAX]={};char hcExtra=0;
        // The HC1 token grows with the toggle registry (~500 chars today): never use a 255-byte
        // field here or decode() rejects the truncated token and the client never gets LCFG.
        // Derive the sscanf width from the shared buffer size so the two cannot drift apart.
        char lcfgFmt[160];
        snprintf(lcfgFmt,sizeof lcfgFmt,"LCFG %%u %%d %%d %%d %%d %%d %%d %%d %%d %%d %%d %%d %%d %%d %%%ds %%c",hostcfg::WIRE_TOKEN_MAX-1);
        const int lcfgFields=sscanf(line,lcfgFmt,&rev,&map,&coop,&zombie,&mode,&pvp,&diff,&bots,&started,&maxp,&round,&freeze,&flags,&stamina,hcToken,&hcExtra);
        if((lcfgFields!=14&&lcfgFields!=15)||stamina<matchset::STAMINA_NONE||stamina>matchset::STAMINA_INFINITE||rev<=sessionRevision||map<0||map>255||coop<0||coop>1||zombie<0||zombie>3||mode<0||mode>5||pvp<0||pvp>=PVP_COUNT||diff<0||diff>3||bots<0||bots>15||started<0||started>1||maxp<2||maxp>16||round<0||round>1800||freeze< -1||freeze>30||flags<0||flags>0x1fffff||((flags>>14)&31)>20||((flags>>11)&3)==3||((flags>>19)&3)==3)return; // gun-index 3 is the 10-gun short race
        if(!requireMap(map))return;
        // Validate the host-config token before mutating any session state: host and client
        // must agree on the rules, never half-apply them.
        matchset::Config hcRules;
        if(lcfgFields==15&&!hostcfg::decode(hcToken,hcRules))return;
        sessionRevision=rev;m_map=map;m_coop=coop;m_zombie=zombie;sessionMode=mode;sessionPvp=pvp;sessionDifficulty=diff;sessionBots=bots;sessionStarted=started;
        sessionRules.maxPlayers=maxp;sessionRules.roundSeconds=round;sessionRules.freezeSeconds=freeze;sessionRules.friendlyFire=flags&1;sessionRules.infiniteAmmo=flags&2;sessionRules.infiniteWarmup=flags&4;sessionRules.autoBalance=flags&8;sessionRules.allowTeamSwitch=flags&16;sessionRules.evolutionChaos=flags&32;sessionRules.evolutionDogs=flags&256;sessionRules.evolutionGunsPerRotation=((flags>>6)&3)==3?10:20+10*((flags>>6)&3);
        sessionRules.christmasStageSelection=((flags>>9)&3)-1;
        sessionRules.infectionPreset=(flags>>11)&3;
        sessionRules.infectionRescue=(flags&0x2000)!=0;
        sessionRules.infectionRespawns=(flags>>14)&31;
        sessionRules.dropkick=(flags>>19)&3;
        // Host-config token wins over the legacy bits (validated above into hcRules).
        if(lcfgFields==15)hostcfg::decode(hcToken,sessionRules);
        sessionPvp=pvpSanitizeMode(sessionPvp);   // a removed mode from any host migrates to TDM
        sessionRules.stamina=stamina;sessionRules.cheats=sessionRules.godMode=false;sessionRules.clamp();sessionFresh=true;return;
    }
    if (strncmp(line, "LSTA ", 5) == 0 && m_role == NET_CLIENT) {
        LobbyRep r;
        if (netxDecodeLobbyState(line, r.countdownDs, r.winner, r.ready, r.total, r.votes)) { r.fresh = true; repLobby = r; }
        return;
    }
    if (strncmp(line, "R ", 2) == 0) {                          // reliable wrapper: dedupe + in-order, always acked
        bool fromHost = m_role == NET_CLIENT && m_hostAddr.sin_addr.s_addr == from.sin_addr.s_addr && m_hostAddr.sin_port == from.sin_port;
        bool fromPeer = false;
        if (m_role == NET_HOST) for (auto& p : m_peers) if (p.sin_addr.s_addr == from.sin_addr.s_addr && p.sin_port == from.sin_port) fromPeer = true;
        if (!fromHost && !fromPeer) return;
        int seq = 0, base = 0; std::string payload;
        if (!netDecodeR(line, seq, base, payload)) return;
        RelPeer* r = relFor(from, true);
        if (!r) return;
        std::vector<std::string> out;
        r->rx.onData(seq, base, payload, out);
        int cum; unsigned mask;
        r->rx.ackFields(cum, mask);
        sendTo(from, netEncodeK(cum, mask));
        for (auto& pl : out) handle(pl.c_str(), from, now);
        return;
    }
    if (strncmp(line, "K ", 2) == 0) {
        int cum; unsigned mask;
        RelPeer* r = relFor(from, false);
        if (r && netDecodeK(line, cum, mask)) r->tx.onAck(cum, mask);
        return;
    }
    if (strncmp(line, "LRDY ", 5) == 0 && m_role == NET_HOST) {
        NetPlayer* sp = findByAddr(from);
        if (sp) lobbyCtl.setReady(sp->id, atoi(line + 5) != 0);
        return;
    }
    if (strncmp(line, "LVOT ", 5) == 0 && m_role == NET_HOST) {
        NetPlayer* sp = findByAddr(from);
        if (sp) lobbyCtl.vote(sp->id, atoi(line + 5));
        return;
    }
    if (strncmp(line, "NM ", 3) == 0 && m_role == NET_CLIENT) {
        if(!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port)return;
        int map=-1;char extra=0;
        if(sscanf(line,"NM %d %c",&map,&extra)!=1)return;
        if(requireMap(map))evNextMap=map;return;
    }
    if(((line[0]=='X'&&line[1]>='A'&&line[1]<='Z'&&(line[2]==' '||(line[2]>='A'&&line[2]<='Z'&&line[3]==' ')))||strncmp(line,"ZW ",3)==0) && m_role==NET_CLIENT) {
        if(m_haveHost && from.sin_addr.s_addr==m_hostAddr.sin_addr.s_addr && from.sin_port==m_hostAddr.sin_port && strlen(line)<=1000) {
            if(evExtraction.size()>=128)evExtraction.erase(evExtraction.begin());evExtraction.push_back(line);
        }
        return;
    }
    if(strncmp(line,"PX ",3)==0&&m_role==NET_CLIENT) {
        int id=0;char extra=0;
        // PX <id> is transport roster removal; multipart PX is a thrown-knife
        // event. Handle removals here even when no Game/PvP consumer runs.
        if(sscanf(line,"PX %d %c",&id,&extra)==1) {
            if(id>0&&id!=m_id)for(size_t i=0;i<m_players.size();i++)if(m_players[i].id==id&&!m_players[i].local){m_players.erase(m_players.begin()+i);break;}
            return;
        }
    }
    if(std::strncmp(line,"PVF ",4)==0){
        if(m_role!=NET_CLIENT||!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port)return;
        std::string complete;
        if(m_pvpAssembly.push(line,now,complete)){
            PvpSnapshot snapshot;
            if(pvpDecodeState(complete.c_str(),snapshot)&&snapshot.epoch>=pvpEpoch&&
               (snapshot.map==m_map||snapshot.map<0||requireMap(snapshot.map))){
                if(evPvp.size()<256)evPvp.push_back(std::move(complete));
            }
        }
        return;
    }
    if ((strncmp(line,"PCG ",4)==0 || strncmp(line,"ER ",3)==0 || strncmp(line,"KD ",3)==0 || strncmp(line,"ED ",3)==0 || strncmp(line,"EC ",3)==0 || strncmp(line,"REVT ",5)==0 || strncmp(line,"CX ",3)==0 || strncmp(line,"NC ",3)==0 || strncmp(line,"IX ",3)==0 || strncmp(line,"KO ",3)==0 || strncmp(line,"EVR ",4)==0 || strncmp(line,"SQP ",4)==0 || strncmp(line, "PL ", 3) == 0 || strncmp(line, "PN ", 3) == 0 || strncmp(line, "PT ", 3) == 0 || strncmp(line, "PTM ", 4) == 0 || strncmp(line, "PV ", 3) == 0 || strncmp(line, "PS ", 3) == 0 || strncmp(line, "PK ", 3) == 0 || strncmp(line,"PH ",3)==0 || strncmp(line,"PF ",3)==0 || strncmp(line,"PG ",3)==0 || strncmp(line,"PA ",3)==0 || strncmp(line,"PR ",3)==0 || strncmp(line, "PM ", 3) == 0 || strncmp(line, "PE ", 3) == 0 || strncmp(line, "PX ", 3) == 0 || strncmp(line, "LAY ", 4) == 0) && m_role == NET_CLIENT) {
        if(!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port||strlen(line)>1000)return;
        // Both the reliable rematch command and its repeated state snapshot
        // can cause a map build. Refuse missing assets before queuing either.
        if(strncmp(line,"PN ",3)==0) {
            int epoch=0,map=-1,mode=0,count=0;
            if(sscanf(line,"PN %d %d %d %d",&epoch,&map,&mode,&count)==4&&epoch>pvpEpoch&&mode>=0&&mode<PVP_COUNT&&count>0&&count<=PVP_MAX_PLAYERS)
                if(!requireMap(map))return;
        } else if(strncmp(line,"PV ",3)==0) {
            PvpSnapshot snapshot;
            if(pvpDecodeState(line,snapshot)&&snapshot.epoch>=pvpEpoch&&snapshot.map>=0&&snapshot.map!=m_map&&!requireMap(snapshot.map))return;
        }
        if (evPvp.size() >= 128) evPvp.erase(evPvp.begin());
        evPvp.push_back(line);
        return;
    }
    if (strncmp(line, "VR ", 3) == 0 && m_role == NET_CLIENT && strlen(line) <= 200) {        // revive state from the host
        if (m_haveHost && from.sin_addr.s_addr == m_hostAddr.sin_addr.s_addr && from.sin_port == m_hostAddr.sin_port) {
            if (evRevive.size() >= 48) evRevive.erase(evRevive.begin());
            evRevive.push_back(line);
        }
        return;
    }
    if (strncmp(line, "MI ", 3) == 0 && m_role == NET_HOST && strlen(line) <= 400) {          // a client's mode input (modes.h)
        for (auto& p : m_players)
            if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                if (evModeIn.size() < 32) { EvModeIn e; e.player = p.id; e.line = line; evModeIn.push_back(e); }
                break;
            }
        return;
    }
    if (strncmp(line, "VH ", 3) == 0 && m_role == NET_HOST) {                                  // a client holds / releases F on a downed player
        int tgt = 0, on = 0;
        if (sscanf(line, "VH %d %d", &tgt, &on) != 2) return;
        for (auto& p : m_players)
            if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                if (evReviveHold.size() < 32) { EvReviveHold h; h.player = p.id; h.target = tgt; h.on = on != 0; evReviveHold.push_back(h); }
                break;
            }
        return;
    }
    if (strncmp(line, "EV ", 3) == 0 && m_role == NET_CLIENT) {
        NetEvent e;
        if (netDecodeEV(line, e)) { if (evReliable.size() >= 32) evReliable.erase(evReliable.begin()); evReliable.push_back(e); }
        return;
    }
    if (strncmp(line, "UX ", 3) == 0 && m_role == NET_CLIENT) {
        int id = 0;
        if (sscanf(line, "UX %d", &id) == 1 && evPickupGone.size() < 64) evPickupGone.push_back(id);
        return;
    }
    if (strncmp(line, "UG ", 3) == 0 && m_role == NET_CLIENT) {
        int id = 0;
        if (sscanf(line, "UG %d", &id) == 1 && evPickupGrants.size() < 64) evPickupGrants.push_back(id);
        return;
    }
    if (strncmp(line, "UP ", 3) == 0 && strlen(line) <= UPG_LINE_MAX) {      // weapon upgrades (upgrade.cpp)
        if (m_role == NET_CLIENT) {
            if (m_haveHost && from.sin_addr.s_addr == m_hostAddr.sin_addr.s_addr && from.sin_port == m_hostAddr.sin_port && evUpg.size() < 64)
                evUpg.push_back({0, line});
        } else if (m_role == NET_HOST) {
            for (auto& p : m_players)
                if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                    if (evUpg.size() < 64) evUpg.push_back({p.id, line});
                    break;
                }
        }
        return;
    }
    if (strncmp(line, "UC ", 3) == 0 && m_role == NET_HOST) {
        int id = 0;
        if (sscanf(line, "UC %d", &id) != 1 || id <= 0) return;
        for (auto& p : m_players)
            if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                if (evPickupClaims.size() < 32) { EvClaim c; c.player = p.id; c.id = id; evPickupClaims.push_back(c); }
                break;
            }
        return;
    }
    if (strncmp(line, "U ", 2) == 0 && m_role == NET_CLIENT) {
        NetPickup pk;
        if (netDecodeU(line, pk) && evPickupStates.size() < 128) evPickupStates.push_back(pk);
        return;
    }
    if (strncmp(line, "P ", 2) == 0) {
        addPlayerLine(line, now, &from);
        return;
    }
    if (strncmp(line, "PI ", 3) == 0 && m_role == NET_HOST) {      // ping probe from a client: bounce it straight back
        char msg[48];
        snprintf(msg, sizeof(msg), "PO %s", line + 3);
        sendTo(from, msg);
        return;
    }
    if (strncmp(line, "PO ", 3) == 0 && m_role == NET_CLIENT) {
        unsigned long long t0 = 0;
        if (sscanf(line, "PO %llu", &t0) == 1) {
            int rtt = (int)(GetTickCount64() - t0);
            if (rtt < 0) rtt = 0;
            if (m_ping >= 0) m_jitter = (int)(m_jitter * 0.7f + std::abs(rtt - m_ping) * 0.3f + 0.5f);
            for (size_t i = 0; i < m_probes.size() && i < 24; i++) if (m_probeTicks[i] == t0) m_probes[i].second = true;
            m_ping = m_ping < 0 ? rtt : (int)(m_ping * 0.6f + rtt * 0.4f + 0.5f);
        }
        return;
    }
    if (strncmp(line, "SK ", 3) == 0) {                          // operator skin: SK id skin (settings.h: SKIN_COUNT)
        int id = 0, sk = 0;
        if (sscanf(line, "SK %d %d", &id, &sk) != 2) return;
        if (sk < 0 || sk >= SKIN_COUNT) return;
        NetPlayer* p = find(id);
        if (!p || p->local) return;
        // A peer may only change its own operator. Clients accept the host's roster.
        if (m_role == NET_HOST && (p->addr.sin_addr.s_addr != from.sin_addr.s_addr || p->addr.sin_port != from.sin_port)) return;
        if (m_role == NET_CLIENT && (m_hostAddr.sin_addr.s_addr != from.sin_addr.s_addr || m_hostAddr.sin_port != from.sin_port)) return;
        p->skin = sk;
        if (m_role == NET_HOST) {                                // rebroadcast so every peer learns the skin
            char msg[32];
            snprintf(msg, sizeof(msg), "SK %d %d", id, sk);
            sendAllPeers(msg);
        }
        return;
    }
    if (strncmp(line, "LD ", 3) == 0) {                          // accepted loadout, host only: LD id epoch life req token
        if(m_role!=NET_CLIENT||!m_haveHost||from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr||from.sin_port!=m_hostAddr.sin_port)return;
        int id=0,ep=0,life=0,consumed=0;unsigned req=0;char token[LOADOUT_NET_TOKEN_SIZE+1]={};armory::Loadout decoded;
        if(sscanf(line,"LD %d %d %d %u %96s%n",&id,&ep,&life,&req,token,&consumed)!=5||line[consumed]||ep!=pvpEpoch||life<0||!req||!netLoadoutDecode(token,decoded))return;
        NetPlayer* p=find(id);
        if(!p||req<p->loadoutReq)return;                          // reordered or stale
        p->loadout=token;p->loadoutReq=req;p->loadoutLife=life;p->loadoutEpoch=ep;
        return;
    }
    if (strncmp(line, "LV ", 3) == 0) {                          // profile identity: LV id level title emblem charm
        int id = 0, lv = 1, ti = 0, em = 0, ch = -1;
        if (sscanf(line, "LV %d %d %d %d %d", &id, &lv, &ti, &em, &ch) != 5) return;
        if (lv < 1 || lv > 99 || ti < 0 || ti > 31 || em < 0 || em > 31 || ch < -1 || ch > 31) return;
        NetPlayer* p = find(id);
        if (!p || p->local) return;
        if (m_role == NET_HOST && (p->addr.sin_addr.s_addr != from.sin_addr.s_addr || p->addr.sin_port != from.sin_port)) return;
        if (m_role == NET_CLIENT && (m_hostAddr.sin_addr.s_addr != from.sin_addr.s_addr || m_hostAddr.sin_port != from.sin_port)) return;
        p->level = lv; p->title = ti; p->emblem = em; p->charm = ch;
        if (m_role == NET_HOST) {
            char msg[64];
            snprintf(msg, sizeof(msg), "LV %d %d %d %d %d", id, lv, ti, em, ch);
            sendAllPeers(msg);
        }
        return;
    }
    if (strncmp(line, "CAM ", 4) == 0 && m_role == NET_CLIENT) {      // killcam data for this client (reliable, from the host only)
        if (m_status == NET_READY && from.sin_addr.s_addr == m_hostAddr.sin_addr.s_addr && from.sin_port == m_hostAddr.sin_port && strlen(line) < 1400) {
            if (evKc.size() >= 4) evKc.erase(evKc.begin());
            evKc.push_back(line);
        }
        return;
    }
    if (strncmp(line, "S ", 2) == 0) {                           // scoreboard stats: S id headshots shots hits score ping epoch life
        int id = 0, hs = 0, sh = 0, hi = 0, sc = 0, pg = -1, ep = 0, life = 0;
        int fields=sscanf(line, "S %d %d %d %d %d %d %d %d", &id, &hs, &sh, &hi, &sc, &pg, &ep, &life);
        if (fields < 6 || hs<0 || sh<0 || hi<0 || sc<0) return;
        NetPlayer* p = find(id);
        if (!p || p->local) return;
        if (m_role==NET_HOST) { NetPlayer* sender=findByAddr(from); if(!sender||sender->id!=id)return; }
        if (pvpHealth && (fields!=8 || ep!=pvpEpoch || life!=p->pvpLife))return;
        p->headshots = hs; p->shots = sh; p->hits = hi; p->score = sc;
        p->ping = pg;
        return;
    }
    if (strncmp(line, "B ", 2) == 0 && m_role == NET_CLIENT) {
        m_bots.onLine(line, now);
        return;
    }
    if (strncmp(line, "M ", 2) == 0 && m_role == NET_CLIENT) {          // match state; a reordered older one must not roll the wave back
        NetMatch m;
        if (netDecodeM(line, m) && (!m_haveMatch || (int)((unsigned)m.seq - (unsigned)repMatch.seq) > 0)) { repMatch = m; repMatchFresh = true; m_haveMatch = true; }
        return;
    }
    if (strncmp(line, "BD ", 3) == 0 && m_role == NET_CLIENT) {      // reliable kill notice: the lossy snapshots may never say "dead"
        int id = 0;
        if (sscanf(line, "BD %d", &id) == 1) m_bots.markDead(id, now);
        return;
    }
    if (strncmp(line, "Q ", 2) == 0 && m_role == NET_CLIENT) {
        std::vector<NetPU> v;
        if (netDecodeQ(line, v)) { repPU = v; repPUFresh = true; }
        return;
    }
    if (strncmp(line, "D ", 2) == 0 && m_role == NET_CLIENT) {
        NetDrop d;
        if (netDecodeD(line, d) && evDrops.size() < 64) evDrops.push_back(d);
        return;
    }
    if (strncmp(line, "G ", 2) == 0 && m_role == NET_HOST) {
        int did = 0;
        if (!netDecodeG(line, did)) return;
        for (auto& p : m_players) {
            if (!p.local && p.addr.sin_addr.s_addr == from.sin_addr.s_addr && p.addr.sin_port == from.sin_port) {
                if (evPickups.size() < 32) { EvPickup e; e.player = p.id; e.drop = did; evPickups.push_back(e); }
                break;
            }
        }
        return;
    }
    if (strncmp(line, "E ", 2) == 0 && m_role == NET_CLIENT) {
        std::vector<NetProj> v;
        if (netDecodeE(line, v)) { repProjs = v; repProjsFresh = true; }
        return;
    }
    if (strncmp(line, "HB ", 3) == 0 && m_role == NET_HOST) {
        if(huntActive)return;
        int bot = 0, head = 0, shooter = 0,cleave=0,weapon=0,ep=0,life=0;char token[29]={},trailing=0;
        float dmg = 0;
        armory::WeaponConfig config;
        int fields=sscanf(line,"HB %d %d %f %d %d %d %d %d %28s %c",&shooter,&bot,&dmg,&head,&cleave,&weapon,&ep,&life,token,&trailing);
        if (fields==9&&bot>0&&head>=0&&head<=1&&cleave>=0&&cleave<=1&&(!cleave||(!head&&weapon==W_KATANA&&dmg<=220.1f))) {
            EvHitBot e;
            NetPlayer* sender=findByAddr(from);if(!sender||sender->id!=shooter||!sender->alive||sender->gunshipLocked||sender->antiAirEquipped||!std::isfinite(dmg)||dmg<=0||dmg>(m_zombie==2?50000.f:1.e10f)||evHitBots.size()>=256)return;
            if(ep!=pvpEpoch||life!=sender->pvpLife||(weapon < -2&&weapon!=KNIFE_WEAPON&&weapon!=dropkick::WEAPON)||weapon==-1||weapon>=WEAPON_COUNT||!netArmoryDecode(token,config)||
               (weapon>=0&&config.weapon!=weapon)||!acceptArmory(shooter,config))return;
            if(weapon==dropkick::WEAPON&&(head||cleave||dmg>500.f))return;   // host caps exactly in game_net.cpp
            e.bot = bot;
            e.shooter = shooter;
            e.dmg = dmg;
            e.head = head != 0;
            e.cleave = cleave!=0;
            e.weapon=weapon;e.epoch=ep;e.life=life;e.armoryConfig=config;
            evHitBots.push_back(e);
        }
        return;
    }
    if (strncmp(line, "HP ", 3) == 0 && m_role == NET_HOST) {
        if(huntActive)return; // Hunt resolves authenticated shot intents against host collision and ammo.
        int shooter = 0, target = 0, head = 0,ep=0,sl=0,tl=0,cleave=0,weapon=-1,consumed=0;char token[29]={};
        float dmg = 0;
        armory::WeaponConfig config;
        int fields=sscanf(line, "HP %d %d %f %d %d %d %d %d %d %28s%n", &shooter, &target, &dmg, &head,&ep,&sl,&tl,&cleave,&weapon,token,&consumed);
        if(fields!=10 || cleave<0 || cleave>1 || (weapon < -2 && weapon != KNIFE_WEAPON && weapon != dropkick::WEAPON) || weapon >= WEAPON_COUNT || head<0 || head>1 || (cleave&&weapon!=W_KATANA)||
           !netArmoryDecode(token,config)||(weapon>=0&&config.weapon!=weapon))return;
        if(!std::isfinite(dmg)||dmg<=0||dmg>50000)return;
        // The reliable hit can precede the next 20 Hz movement report. Carry
        // aim at fire while retaining host-owned position, identity and life.
        // Legacy reports omit both angles; partial or extra fields are invalid.
        float shotYaw=0,shotPitch=0;bool hasShotAim=false;std::istringstream aim(line+consumed);aim>>std::ws;
        if(!aim.eof()){
            std::string extra;hasShotAim=true;
            if(!(aim>>shotYaw>>shotPitch)||(aim>>extra)||!std::isfinite(shotYaw)||!std::isfinite(shotPitch)||
               std::fabs(shotYaw)>3.141603f||std::fabs(shotPitch)>1.570807f)return;
        }
        auto acceptsShotAim=[&](NetPlayer* sp,NetPlayer* tp){
            if(!hasShotAim||!sp)return lagCompAccept(sp,tp,now);
            NetPlayer fired=*sp;fired.yaw=shotYaw;fired.pitch=shotPitch;
            return lagCompAccept(&fired,tp,now);
        };
        if(from.sin_family){
            NetPlayer* sender=findByAddr(from);auto* victim=find(target);
            if(!sender||sender->id!=shooter||!sender->alive||!victim||ep!=pvpEpoch||sl!=sender->pvpLife||tl!=victim->pvpLife||
               weapon==-1||!acceptArmory(shooter,config))return;
            // HP is a human firearm/knife report. Explosives and air support use host simulation.
            float ceiling=weapon==-2?(head?0.f:mutators::meleeCeiling(sessionRules,sessionPvp)):weapon==dropkick::WEAPON?(head?0.f:dropkick::pvpDamage(sessionRules.dropkick==dropkick::SETTING_HEAVY?dropkick::SETTING_HEAVY:dropkick::SETTING_NORMAL)):weapon==KNIFE_WEAPON?KNIFE_DAMAGE:netArmoryDamageCeiling(config,head!=0,cleave!=0);   // KNIFE_WEAPON = thrown knife (throwing_knife.h)
            if(dmg>ceiling+.11f)return; // one-decimal wire rounding
            if(weapon==KNIFE_WEAPON){const float dx=sender->rx-victim->rx,dz=sender->rz-victim->rz,reach=KNIFE_RANGE+8.f;if(dx*dx+dz*dz>reach*reach)return;}   // a blade cannot cross the map
        }
        if(!blastEligible(shooter,target) || shooter==target || (find(shooter)&&(find(shooter)->gunshipLocked||find(shooter)->antiAirEquipped)))return;
        if(weapon==-2) {
            const auto* sp=find(shooter);const auto* tp=find(target);
            if(head || !sp || !tp || !sp->alive || !tp->alive ||
               ep!=pvpEpoch || sl!=sp->pvpLife || tl!=tp->pvpLife || !meleeContact ||
               !meleeContact(shooter,target,hasShotAim?shotYaw:sp->yaw,hasShotAim?shotPitch:sp->pitch))return;
        }
        if(weapon==dropkick::WEAPON) {
            // Host-authoritative kick: pose + airborne momentum + cooldown +
            // cone/cover, all in the Game gate. No gate, no kick.
            const auto* sp=find(shooter);const auto* tp=find(target);
            if(head || cleave || !sp || !tp || !sp->alive || !tp->alive ||
               ep!=pvpEpoch || sl!=sp->pvpLife || tl!=tp->pvpLife || !dropkickGate ||
               !dropkickGate(shooter,target,hasShotAim?shotYaw:sp->yaw,hasShotAim?shotPitch:sp->pitch))return;
        }
        if(pvpHealth) {
            auto* sp=find(shooter);auto* tp=find(target);
            if(ep!=pvpEpoch||!sp||!tp||sl!=sp->pvpLife||tl!=tp->pvpLife||!sp->alive||!tp->alive)return;
            if(cleave || weapon==W_KATANA) {
                if(!katanaAccept(sp,tp,dmg,head!=0,cleave!=0,now))return;
            } else if(from.sin_family && weapon!=-2 && weapon!=dropkick::WEAPON && weapon!=KNIFE_WEAPON && !acceptsShotAim(sp,tp))return;
        } else if(cleave||weapon==W_KATANA) {
            if(!katanaAccept(find(shooter),find(target),dmg,head!=0,cleave!=0,now))return;
        }
        if (hitGate && !hitGate(shooter, target, dmg, head != 0, weapon)) return;
        if (target == m_id) {
            EvDamage ed;
            ed.dmg = dmg;
            ed.sx = 0; ed.sz = 0;
            evDamage.push_back(ed);
            NetPlayer* me = find(m_id);
            if (me) {
                me->health = std::max(0.0f, me->health - dmg);
                if (me->health <= 0.0f) {
                    if (me->alive) { noteDeath(me->id); if (killHook) killHook(shooter, me->id, head != 0); }
                    me->health = 0;
                    me->alive = false;
                }
            }
            return;
        }
        NetPlayer* tp = find(target);
        NetPlayer* sp = find(shooter);
        if (!tp || !tp->alive) return;
        if (!cleave&&weapon!=-2&&weapon!=dropkick::WEAPON&&weapon!=W_KATANA&&weapon!=KNIFE_WEAPON&&!acceptsShotAim(sp,tp)) return;      // firearm aim plausibility; katana uses its area cone above
        if (sp && sp->team == tp->team && !m_ffa) return;
        tp->health -= dmg;
        if (tp->health <= 0.0f) {
            tp->health = 0;
            tp->alive = false;
            tp->deaths++;
            if (sp) sp->kills++;
            noteDeath(tp->id);
            if (killHook) killHook(shooter, tp->id, head != 0);
        }
        char msg[64];
        snprintf(msg, sizeof(msg), "DMG %d %.1f", target, dmg);
        if (!tp->local) sendRel(tp->addr, msg);
        return;
    }
    if (strncmp(line, "DMG ", 4) == 0 && m_role == NET_CLIENT) {
        int target = 0;
        float dmg = 0,sx=0,sz=0;
        if (sscanf(line, "DMG %d %f %f %f", &target, &dmg,&sx,&sz) >= 2 && target == m_id && std::isfinite(dmg+sx+sz) && dmg>0 && dmg<=50000 && evDamage.size()<256) {
            EvDamage ed;
            ed.dmg = dmg;
            ed.sx=sx;ed.sz=sz;
            evDamage.push_back(ed);
        }
        return;
    }
    if (strncmp(line, "BYE", 3) == 0 && m_role == NET_HOST) {
        for (size_t i = 0; i < m_players.size(); i++) {       // a client can only remove itself (the sender's address owns the id)
            if (!m_players[i].local && m_players[i].addr.sin_addr.s_addr == from.sin_addr.s_addr && m_players[i].addr.sin_port == from.sin_port) { removePlayerByIndex(i, "left"); break; }
        }
        return;
    }
}

static std::string netLocoTail(bool has,const LocoState& s) {
    if(!has)return std::string();
    std::ostringstream out;out<<' ';locoWrite(out,s);return out.str();
}

void Net::hostSetLoadout(int id,int life,unsigned req,const std::string& token) {
    NetPlayer* p=find(id);
    if(m_role!=NET_HOST||!p||token.size()!=LOADOUT_NET_TOKEN_SIZE)return;
    p->loadout=token;p->loadoutReq=req;p->loadoutLife=life;p->loadoutEpoch=pvpEpoch;
    sendRelAll(netEncodeLD(*p,pvpEpoch));
}

void Net::hostPlayerState() {
    NetPlayer* me = find(m_id);
    if (me) {
        me->x = m_local[0]; me->y = m_local[1]; me->z = m_local[2];
        me->yaw = m_local[3]; me->pitch = m_local[4];
        if(!pvpHealth){me->health = m_localHp;me->alive = m_localAlive;}
        me->weapon = m_localWeapon;
        me->kills = m_localKills;
        me->deaths = m_localDeaths;
        me->attach = m_localAttach;
        me->presentation = m_localPresentation;
        me->armoryConfig=localArmoryConfig(m_localWeapon);me->armoryConfigured=true;
        me->attach=netArmoryAttach(me->armoryConfig);me->presentation.camo=me->armoryConfig.skin;
        me->presentation.configuration=me->armoryConfig;me->presentation.armoryConfigured=true;
        me->loco=m_localLoco;me->hasLoco=m_hasLocalLoco;
        me->moveSeq=++m_moveSeq;me->moveTime=realNow();
    }
    char pl[384];
    std::vector<std::string> lines;
    for (auto& p : m_players) {
        const auto& pose=p.presentation;
        armory::WeaponConfig config=p.armoryConfig;
        if(!p.armoryConfigured){config=armory::WeaponConfig();config.weapon=p.weapon;}
        const auto token=netArmoryEncode(config);
        snprintf(pl, sizeof(pl), "P %d %d %.3f %.3f %.3f %.4f %.4f %.1f %d %d %d %d %s %d %u %.6f %d %d %d %d %d %d %d %d %d %s",
                 p.id, p.team, p.x, p.y, p.z, p.yaw, p.pitch, p.health,
                 p.alive ? 1 : 0, p.weapon, p.kills, p.deaths, p.name.c_str(), p.attach,p.moveSeq,p.moveTime,pvpEpoch,p.pvpLife,
                 pose.flags,config.skin,pose.phase,pose.phaseU,pose.shellCount,pose.actionU,pose.shot,token.c_str());
        lines.push_back(pl+netLocoTail(p.hasLoco,p.loco));
    }
    if(huntActive&&huntVisibility) {
        for(const auto& viewer:m_players)if(!viewer.local) {
            std::vector<std::string> visible;
            for(size_t i=0;i<m_players.size();++i) {
                const auto& actor=m_players[i];
                if(huntVisibility(viewer.id,actor.id))visible.push_back(lines[i]);
                else visible.push_back("HZ "+std::to_string(pvpEpoch)+" "+std::to_string(actor.id)+" "+std::to_string(actor.pvpLife)+" "+std::to_string(actor.team)+" "+std::to_string(actor.moveSeq)+" "+actor.name);
            }
            sendLinesTo(viewer.addr,visible);
        }
    }else sendLinesAllPeers(lines);          // public modes use one batched roster
}

void Net::pushLocal(float x, float y, float z, float yaw, float pitch, float hp,
                    bool alive, int weapon, int kills, int deaths) {
    const bool respawn=!m_localAlive&&alive;
    m_local[0] = x; m_local[1] = y; m_local[2] = z;
    m_local[3] = yaw; m_local[4] = pitch;
    m_localHp = hp;
    m_localAlive = alive;
    m_localWeapon = weapon;
    m_localKills = kills;
    m_localDeaths = deaths;
    NetPlayer* me = find(m_id);
    if (me && m_role == NET_HOST && me->alive && !alive && !pvpHealth) noteDeath(me->id);
    if (me) {
        if(respawn&&!pvpHealth)++me->pvpLife;
        me->attach = m_localAttach;
        me->presentation = m_localPresentation;
        me->armoryConfig=localArmoryConfig(weapon);me->armoryConfigured=true;
        me->attach=netArmoryAttach(me->armoryConfig);me->presentation.camo=me->armoryConfig.skin;
        me->presentation.configuration=me->armoryConfig;me->presentation.armoryConfigured=true;
        me->x = x; me->y = y; me->z = z;
        me->yaw = yaw; me->pitch = pitch;
        if(!pvpHealth || m_role!=NET_HOST){me->health = hp;me->alive = alive;}
        me->weapon = weapon;
        me->kills = kills;
        me->deaths = deaths;
    }
}

void Net::setLocalArmory(const armory::WeaponConfig& input) {
    auto c=input;armory::normalize(c);m_localArmory=c;
    m_localAttach=netArmoryAttach(c);m_localPresentation.camo=c.skin;
}

armory::WeaponConfig Net::localArmoryConfig(int weapon) const {
    auto c=localArmory?localArmory(weapon):m_localArmory;
    if(!localArmory&&weapon<0)weapon=m_localWeapon;
    if(weapon>=0&&c.weapon!=weapon){c=armory::WeaponConfig();c.weapon=weapon;}
    armory::normalize(c);return c;
}

bool Net::acceptArmory(int shooter,const armory::WeaponConfig& input) const {
    auto c=input;
    // Offline XP/ownership cannot be authenticated by a peer host; only compatibility and match policy are authoritative here.
    return armory::normalize(c)==0&&(!armoryGate||armoryGate(shooter,c));
}

void Net::setLocalStats(int headshots, int shots, int hits, int score) {
    m_localStats[0] = headshots; m_localStats[1] = shots; m_localStats[2] = hits; m_localStats[3] = score;
    NetPlayer* me = find(m_id);
    if (me) {
        me->headshots = headshots; me->shots = shots; me->hits = hits; me->score = score;
        me->ping = m_role == NET_HOST ? 0 : m_ping;
    }
}

void Net::resetMatchStats() {
    m_localKills=m_localDeaths=0;
    for(int& v:m_localStats)v=0;
    for(auto& p:m_players) {
        p.kills=p.deaths=p.headshots=p.shots=p.hits=p.score=0;
    }
    m_statT=0;
}

bool Net::applyPvpRematch(int map,const std::vector<NetLobbyPlayer>& roster) {
    if(!requireMap(map))return false;
    m_map=map;m_hist.clear();m_cleave.clear();
    for(auto& player:m_players)player.motion=NetMotion();
    for(const auto& q:roster) {
        if(auto* p=find(q.id))p->team=q.team;
        if(q.id==m_id){m_team=q.team;m_preferredTeam=q.team;}
        for(auto& p:lobbyCtl.p)if(p.id==q.id)p.team=q.team;
    }
    return true;
}

bool Net::setPreferredTeam(int team) {
    if(team<0||team>1)return false;
    // A running match owns teams. Rejoining or returning to the lobby is required
    // to change sides; the choice never resets a life, health or score.
    if(pvpHealth || (m_role==NET_CLIENT && m_status==NET_READY))return false;
    m_preferredTeam=team;
    if(m_role==NET_HOST && !m_coop) {
        m_team=team;
        if(auto* p=find(m_id))p->team=team;
        for(auto& p:lobbyCtl.p)if(p.id==m_id)p.team=team;
    }
    return true;
}

bool Net::applyPvpTeam(int id,int team) {
    if(team<0||team>1)return false;
    auto* player=find(id);if(!player)return false;
    if(player->team!=team){player->team=team;player->motion=NetMotion();m_hist.erase(id);}
    if(id==m_id){m_team=team;m_preferredTeam=team;}
    for(auto& row:lobbyCtl.p)if(row.id==id)row.team=team;
    return true;
}

void Net::setLocalSkin(int skin) {
    m_skin = skin >= 0 && skin < SKIN_COUNT ? skin : 0;
    if (active()) {
        NetPlayer* me = find(m_id);
        if (me) me->skin = m_skin;      // the host broadcasts its own skin with the SK messages below
    }
}

void Net::setLocalIdent(int level, int title, int emblem, int charm) {
    m_ident[0] = level < 1 ? 1 : (level > 99 ? 99 : level); m_ident[1] = title; m_ident[2] = emblem; m_ident[3] = charm;
    if (active()) {
        NetPlayer* me = find(m_id);
        if (me) { me->level = m_ident[0]; me->title = title; me->emblem = emblem; me->charm = charm; }
    }
}
void Net::sendToPlayer(int id, const std::string& line) {
    if(huntActive&&line.rfind("CAM ",0)==0)return;
    if (m_role != NET_HOST) return;
    NetPlayer* p = find(id);
    if (!p || p->local) return;
    sendRel(p->addr, line);
}

void Net::sendBots(const std::vector<NetBot>& b) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    std::vector<std::string> lines;
    lines.reserve(b.size());
    for (auto& bot : b) lines.push_back(netEncodeB(bot));
    // ~11 bots per datagram (was one datagram per bot), each stamped with the snapshot number so a reordered old datagram is dropped
    sendLinesAllPeers(lines, "T " + std::to_string(++m_botTick));
}

void Net::sendPowerups(const std::vector<NetPU>& v) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    sendAllPeers(netEncodeQ(v));
}

void Net::sendDrop(const NetDrop& d) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    if (d.life == NET_DROP_PICKED || d.life <= 0) sendRelAll(netEncodeD(d));      // pickup / activation / removal must arrive (nuke rides here)
    else sendAllPeers(netEncodeD(d));
}

void Net::requestPickup(int dropId) {
    if (m_role != NET_CLIENT) return;
    sendRel(m_hostAddr, netEncodeG(dropId));
}

void Net::sendProjs(const std::vector<NetProj>& v) {
    if (m_role != NET_HOST || m_peers.empty()) return;
    sendAllPeers(netEncodeE(v));
}

void Net::hitBot(int botId, float dmg, bool head, bool cleave, int weapon) {
    if (m_role != NET_CLIENT) return;
    const auto config=localArmoryConfig(cleave?W_KATANA:weapon);
    if(weapon==-1)weapon=config.weapon;
    const auto token=netArmoryEncode(config);
    char msg[160];
    snprintf(msg, sizeof(msg), "HB %d %d %.1f %d %d %d %d %d %s", m_id, botId, dmg, head ? 1 : 0,cleave?1:0,weapon,pvpEpoch,find(m_id)?find(m_id)->pvpLife:0,token.c_str());
    sendRel(m_hostAddr, msg);          // reliable: a lost hit loses the kill, a duplicated one double-damages
}

void Net::relocatePlayer(int id,const Vec3& pos,float yaw) {
    auto* p=find(id);if(!p)return;
    p->x=p->rx=pos.x;p->y=p->ry=pos.y;p->z=p->rz=pos.z;p->yaw=p->rYaw=yaw;
    m_hist.erase(id);p->motion=NetMotion();
    // Seed the discontinuity with the last accepted sequence. A duplicate old
    // roster packet must not put the visible body back at its departure point.
    NetMotion::Sample sample;sample.seq=p->moveSeq;sample.time=p->moveTime;sample.arrival=realNow();sample.pos=pos;sample.yaw=yaw;sample.pitch=p->pitch;sample.alive=p->alive;
    p->motion.push(sample);
    if(p->local){m_local[0]=pos.x;m_local[1]=pos.y;m_local[2]=pos.z;m_local[3]=yaw;}
}

void Net::hitPlayer(int targetId, float dmg, bool head, bool cleave, int weapon) {
    const auto config=localArmoryConfig(cleave?W_KATANA:weapon);
    if(weapon==-1)weapon=config.weapon;
    const auto token=netArmoryEncode(config);
    if(!std::isfinite(m_local[3])||!std::isfinite(m_local[4])||std::fabs(m_local[4])>1.570807f)return;
    const float shotYaw=std::remainder(m_local[3],6.28318530718f);
    char msg[192];
    snprintf(msg, sizeof(msg), "HP %d %d %.1f %d %d %d %d %d %d %s %.6f %.6f", m_id, targetId, dmg, head ? 1 : 0,pvpEpoch,find(m_id)?find(m_id)->pvpLife:0,find(targetId)?find(targetId)->pvpLife:0,cleave?1:0,weapon,token.c_str(),shotYaw,m_local[4]);
    if (m_role == NET_CLIENT) {
        if(weapon==-2||weapon==dropkick::WEAPON||weapon==W_KATANA) {
            // A lunge or descending claw can contact between the 20 Hz movement
            // ticks. Order its current body before HP on the same reliable
            // channel, so loss/reordering cannot validate against the old body.
            char poseLine[384];const auto& pose=m_localPresentation;
            const auto held=localArmoryConfig(m_localWeapon);const auto heldToken=netArmoryEncode(held);
            snprintf(poseLine,sizeof poseLine,"P %d %d %.3f %.3f %.3f %.4f %.4f %.1f %d %d %d %d %s %d %u %.6f %d %d %d %d %d %d %d %d %d %s",
                m_id,m_team,m_local[0],m_local[1],m_local[2],m_local[3],m_local[4],m_localHp,m_localAlive?1:0,
                m_localWeapon,m_localKills,m_localDeaths,m_name.c_str(),m_localAttach,++m_moveSeq,double(realNow()),
                pvpEpoch,find(m_id)?find(m_id)->pvpLife:0,pose.flags,held.skin,pose.phase,pose.phaseU,pose.shellCount,pose.actionU,pose.shot,heldToken.c_str());
            sendRel(m_hostAddr,poseLine+netLocoTail(m_hasLocalLoco,m_localLoco));
        }
        sendRel(m_hostAddr, msg);
    } else if (m_role == NET_HOST) {
        sockaddr_in none{};
        handle(msg, none, realNow());
    }
}

void Net::damageClient(int targetId, float dmg, float sx, float sz) {
    if (m_role != NET_HOST) return;
    if(damageAuthority && damageAuthority(targetId,dmg,sx,sz))return;
    if (targetId == m_id) {
        EvDamage ed;
        ed.dmg = dmg;
        ed.sx = sx; ed.sz = sz;
        evDamage.push_back(ed);
        return;
    }
    NetPlayer* tp = find(targetId);
    if (!tp || tp->local) return;
    if(tp->disconnected) {
        // A disconnected co-op body is still a target. Commit its damage on
        // the host; replaying queued DMG after RCN would apply that hit twice.
        const bool wasAlive=tp->alive;
        tp->health=std::max(0.f,tp->health-dmg);tp->alive=tp->health>0;
        if(wasAlive&&!tp->alive)noteDeath(tp->id);
        return;
    }
    char msg[64];
    snprintf(msg, sizeof(msg), "DMG %d %.1f %.2f %.2f", targetId, dmg,sx,sz);
    sendRel(tp->addr, msg);
}

void Net::update(float) {
    if (m_sock == INVALID_SOCKET) return;
    float now = realNow();
    float dt = m_lastNow > 0.0f ? std::min(0.25f, std::max(0.0f, now - m_lastNow)) : 0.016f;
    m_lastNow = now;
    joinTick();
    if(m_role==NET_CLIENT&&m_status==NET_LOST&&!m_resumeToken.empty()&&kickedText.empty()) {
        if(!m_reconnectStarted)m_reconnectStarted=now;
        if(now-m_reconnectStarted>20.f){m_status=NET_FAILED;m_statusText="RECONNECT GRACE EXPIRED";m_resumeToken.clear();}
        else if(now>=m_reconnectNext) {
            m_reconnectNext=now+.35f;
            std::string proof=m_authNonce.empty()?"-":netxPasswordProof(m_authNonce,m_joinPw);
            sendTo(m_hostAddr,"HELLO "+m_name+" "+std::to_string(NET_PROTO)+" "+std::to_string(m_preferredTeam)+" "+proof+" "+(m_resumeToken.empty()?"-":m_resumeToken)+netRosterTag());
        }
    }

    for (int guard = 0; guard < 1024; guard++) {
        char buf[4096]; // Phase 5: N-car derby DRS snapshots run to ~2.6 KB (LAN fragmentation accepted).
        sockaddr_in from{};
        int fl = sizeof(from);
        int n = recvfrom(m_sock, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fl);
        if(n<0&&WSAGetLastError()==WSAEMSGSIZE)continue; // Discard only the oversized datagram, then drain queued movement.
        if (n <= 0) break;
        buf[n] = 0;
        m_winRxB += n + 28; m_winRxP++;
        if (m_role == NET_CLIENT && (!m_haveHost || (from.sin_addr.s_addr == m_hostAddr.sin_addr.s_addr && from.sin_port == m_hostAddr.sin_port))) m_lastHost = now;
        // a datagram may carry several '\n' separated lines (batched snapshots); "T <tick>" heads a bot snapshot datagram
        for (char* ln = buf; ln && *ln;) {
            char* nl = strchr(ln, '\n');
            if (nl) *nl = 0;
            if (*ln) {
                if (ln[0] == 'T' && ln[1] == ' ') {
                    if(!m_haveHost || from.sin_addr.s_addr!=m_hostAddr.sin_addr.s_addr || from.sin_port!=m_hostAddr.sin_port)break;
                    if (m_role != NET_CLIENT || !m_bots.acceptTick(atoi(ln + 2))) break;      // stale / duplicate-late snapshot: ignore the rest of it
                } else handle(ln, from, now);
            }
            ln = nl ? nl + 1 : nullptr;
        }
    }

    handoffTick(now);
    if (m_status != NET_READY) return;

    for(auto& p:m_players)if(!p.local){
        // Death also stops interpolation/extrapolation of the last live pose.
        if(pvpHealth&&!p.alive){p.rx=p.x;p.ry=p.y;p.rz=p.z;p.rYaw=p.yaw;continue;}
        Vec3 prev(p.rx,p.ry,p.rz);p.motion.render(now);
        if(!p.motion.samples.empty()){p.rx=p.motion.pos.x;p.ry=p.motion.pos.y;p.rz=p.motion.pos.z;p.rYaw=p.motion.yaw;p.anim+=std::min(1.0f,length(p.motion.pos-prev))*3;}
    }

    relTick(now);
    if(handoffBusy())return;
    if (m_role == NET_HOST) {
        recordHistory(now);
        for (auto& p : m_players) lobbyCtl.add(p.id, p.team);
        m_lobbyT += dt;
        if (m_lobbyT >= 0.25f) {
            m_lobbyT = 0;
            lobbyCtl.update(0.25f);
            sendAllPeers(lobbyCtl.encode());
        }
        if (m_rdvOn && now - m_rdvT >= 10.0f) {
            m_rdvT = now; m_rdvSent++;
            int players = (int)m_players.size();
            sendTo(m_rdvAddr, rdvEncodeReg(NET_PROTO, players, m_maxPlayers, locked() ? 1 : 0, m_map, m_name + "'S GAME"));
        }
    }
    m_winT += dt;
    if (m_winT >= 1.0f) {
        float k = 1.0f / m_winT;
        m_stats.txBytes = m_winTxB * k; m_stats.rxBytes = m_winRxB * k; m_stats.txPkts = m_winTxP * k; m_stats.rxPkts = m_winRxP * k;
        m_winTxB = m_winRxB = m_winTxP = m_winRxP = 0; m_winT = 0;
        m_stats.ping = m_role == NET_HOST ? 0 : m_ping;
        m_stats.jitter = m_jitter;
        m_stats.lossPct = m_role == NET_CLIENT ? netLossFromProbes(m_probes, now) : -1.0f;
        m_stats.relPending = m_stats.relResent = m_stats.relDropped = 0;
        for (auto& r : m_rel) { m_stats.relPending += r.tx.pending(); m_stats.relResent += r.tx.resends; m_stats.relDropped += r.tx.dropped; }
    }

    m_sendT += dt;
    if (m_sendT >= NET_MOVE_INTERVAL) {
        m_sendT = std::fmod(m_sendT,NET_MOVE_INTERVAL);
        if (m_role == NET_HOST) {
            hostPlayerState();
        } else {
            char pl[384];
            const auto& pose=m_localPresentation;
            const auto config=localArmoryConfig(m_localWeapon);const auto token=netArmoryEncode(config);
            snprintf(pl, sizeof(pl), "P %d %d %.3f %.3f %.3f %.4f %.4f %.1f %d %d %d %d %s %d %u %.6f %d %d %d %d %d %d %d %d %d %s",
                     m_id, m_team, m_local[0], m_local[1], m_local[2], m_local[3], m_local[4],
                     m_localHp, m_localAlive ? 1 : 0, m_localWeapon, m_localKills, m_localDeaths,
                     m_name.c_str(), m_localAttach,++m_moveSeq,(double)now,pvpEpoch,find(m_id)?find(m_id)->pvpLife:0,
                     pose.flags,config.skin,pose.phase,pose.phaseU,pose.shellCount,pose.actionU,pose.shot,token.c_str());
            sendTo(m_hostAddr, pl+netLocoTail(m_hasLocalLoco,m_localLoco));
        }
    }

    // scoreboard stats + ping (separate messages so the P format stays untouched; older peers just ignore them)
    m_statT += dt;
    m_pingT += dt;
    if (m_statT >= 0.5f) {
        m_statT = 0;
        char sl[96];
        if (m_role == NET_HOST) {
            std::vector<std::string> lines;
            for (auto& p : m_players) {
                snprintf(sl, sizeof(sl), "S %d %d %d %d %d %d %d %d", p.id, p.headshots, p.shots, p.hits, p.score, p.local ? 0 : p.ping,pvpEpoch,p.pvpLife);
                lines.push_back(sl);
                snprintf(sl, sizeof(sl), "SK %d %d", p.id, p.skin);   // operator skins ride along with the stats
                lines.push_back(sl);
                snprintf(sl, sizeof(sl), "LV %d %d %d %d %d", p.id, p.level, p.title, p.emblem, p.charm);   // profile level / title
                lines.push_back(sl);
                if(!p.loadout.empty())lines.push_back(netEncodeLD(p,pvpEpoch));
            }
            sendLinesAllPeers(lines);
        } else {
            snprintf(sl, sizeof(sl), "S %d %d %d %d %d %d %d %d", m_id, m_localStats[0], m_localStats[1], m_localStats[2], m_localStats[3], m_ping,pvpEpoch,find(m_id)?find(m_id)->pvpLife:0);
            sendTo(m_hostAddr, sl);
            snprintf(sl, sizeof(sl), "SK %d %d", m_id, m_skin);
            sendTo(m_hostAddr, sl);
            snprintf(sl, sizeof(sl), "LV %d %d %d %d %d", m_id, m_ident[0], m_ident[1], m_ident[2], m_ident[3]);
            sendTo(m_hostAddr, sl);
        }
    }
    if (m_role == NET_CLIENT && m_pingT >= 1.0f) {
        m_pingT = 0;
        char pi[48];
        unsigned long long tk = (unsigned long long)GetTickCount64();
        snprintf(pi, sizeof(pi), "PI %llu", tk);
        sendTo(m_hostAddr, pi);
        if (m_probes.size() >= 20) { m_probes.erase(m_probes.begin()); for (int i = 0; i < 23; i++) m_probeTicks[i] = m_probeTicks[i + 1]; }
        m_probes.emplace_back(now, false);
        m_probeTicks[m_probes.size() - 1] = tk;
    }

    if (m_role == NET_HOST) {
        // drop clients that stopped talking (crashed / unplugged) so they don't linger and soak up bandwidth
        for (size_t i = 0; i < m_players.size();) {
            NetPlayer& p = m_players[i];
            if (!p.local && now - p.lastHeard > 27.0f) removePlayerByIndex(i, "reconnect grace expired");
            else if(!p.local&&now-p.lastHeard>12.f){if(!p.disconnected){p.disconnected=true;sendRel(p.addr,"RCS");}i++;}
            else i++;
        }
    } else {
        if (now - m_lastHost > 8.0f) {
            m_status = NET_LOST;
            m_statusText = "RECONNECTING - YOUR BODY REMAINS VULNERABLE";
            if(!m_reconnectStarted)m_reconnectStarted=now;
        }
        m_bots.prune(now, NET_BOT_TIMEOUT);                         // ghost bots: killed / despawned on the host, the packets that said so were lost
        for (size_t i = 0; i < m_players.size();) {                 // ghost players: the host stopped listing them
            if (!m_players[i].local && now - m_players[i].lastHeard > NET_PLAYER_TIMEOUT) { logLine("net: player %d dropped (not reported by the host)", m_players[i].id); m_players.erase(m_players.begin() + i); }
            else i++;
        }
    }
}
