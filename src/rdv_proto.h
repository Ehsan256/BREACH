#pragma once
// Rendezvous server core (pure: no sockets). tools/rendezvous.cpp wraps it with a UDP socket, the tests drive it over loopback.
//   host   -> RVREG <proto> <players> <max> <locked> <map> <name>    every ~10 s from the SAME socket it plays on (the NAT mapping is what is learned)
//   client -> RVLIST <proto>                                         -> RVH lines (<= 8 per datagram) then "RVEND <n>"
//   client -> RVCON <proto> <ip:port>                                -> host gets "RVPUNCH <clientip:port>", client gets "RVPUNCH <hostip:port>" (or "RVERR nohost")
// State is a soft table with a 30 s TTL; nothing is stored on disk. Per source IP rate limit (20 packets / s) so it cannot be used as an amplifier.
#include "netx.h"
#include <string>
#include <vector>
#include <map>
#include <cstdio>
#include <cstring>
#include <cstdlib>

struct RdvReply { std::string to; std::string data; };      // to = "ip:port"
struct RdvTable {
    struct Rec { RdvEntry e; double seen = 0; };
    std::map<std::string, Rec> hosts;
    std::map<std::string, std::pair<double, int>> rate;      // ip -> (window start, count)
    int proto = 5;
    size_t maxHosts = 256;
    int dropped = 0;
    void expire(double now) {
        for (auto it = hosts.begin(); it != hosts.end();) { if (now - it->second.seen > 30.0) it = hosts.erase(it); else ++it; }
        for (auto it = rate.begin(); it != rate.end();) { if (now - it->second.first > 5.0) it = rate.erase(it); else ++it; }
    }
    bool allow(const std::string& from, double now) {
        std::string ip = from.substr(0, from.find(':'));
        auto& r = rate[ip];
        if (now - r.first >= 1.0) { r.first = now; r.second = 0; }
        if (++r.second > 20) { dropped++; return false; }
        return true;
    }
    void onPacket(const std::string& from, const char* line, double now, std::vector<RdvReply>& out) {
        expire(now);
        if (strncmp(line, "RV", 2) != 0 || !allow(from, now)) return;
        if (strncmp(line, "RVREG ", 6) == 0) {
            int p = 0; RdvEntry e;
            if (!rdvDecodeReg(line, p, e) || p != proto) return;
            if (hosts.size() >= maxHosts && !hosts.count(from)) return;
            e.addr = from;
            Rec& r = hosts[from]; r.e = e; r.seen = now;
        } else if (strncmp(line, "RVLIST ", 7) == 0) {
            int p = 0; if (sscanf(line, "RVLIST %d", &p) != 1 || p != proto) return;
            std::string batch; int n = 0, inBatch = 0;
            for (auto& kv : hosts) {
                std::string l = rdvEncodeHost(kv.second.e);
                if (!batch.empty() && (inBatch >= 8 || batch.size() + l.size() + 1 > 900)) { out.push_back({from, batch}); batch.clear(); inBatch = 0; }
                batch += (batch.empty() ? "" : "\n") + l; inBatch++; n++;
            }
            if (!batch.empty()) out.push_back({from, batch});
            out.push_back({from, "RVEND " + std::to_string(n)});
        } else if (strncmp(line, "RVCON ", 6) == 0) {
            int p = 0; char a[64] = {0};
            if (sscanf(line, "RVCON %d %63s", &p, a) != 2 || p != proto) return;
            auto it = hosts.find(a);
            if (it == hosts.end()) { out.push_back({from, "RVERR nohost"}); return; }
            out.push_back({it->first, "RVPUNCH " + from});
            out.push_back({from, "RVPUNCH " + it->first});
        }
    }
};
