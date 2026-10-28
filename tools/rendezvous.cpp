// Breach rendezvous server: a tiny UDP matchmaker that lets two PCs behind NAT find each other and punch a hole between them.
//   rendezvous.exe [--port 25901] [--proto 5]            run it on any machine with a public UDP port (a VPS, or a PC with a forwarded port)
//
// What it does (see src/rdv_proto.h for the wire format):
//   * hosts send "RVREG ..." every ~10 s from the socket they play on; the server remembers the ip:port it SEES (the NAT mapping), for 30 s
//   * clients ask "RVLIST" for the host list, or "RVCON <proto> <ip:port>" to be introduced: both sides get "RVPUNCH <other ip:port>" and fire UDP at
//     each other, which opens the NAT mappings on both ends so the normal HELLO handshake goes through
// It keeps no files, no sessions, no accounts; everything is a soft table that expires. 20 packets / s per source IP, 256 hosts max.
// LIMITS: works for "full cone" and "restricted cone" NATs and most home routers. Symmetric NATs (many mobile networks, some corporate firewalls) pick a new
// port per destination, so the port the server sees is not the port the other player can reach: those players need port forwarding or a VPN (see README).
// The game traffic itself is NOT relayed; if hole punching fails there is no fallback relay.
#include "../src/rdv_proto.h"
#include <winsock2.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>

static volatile bool g_stop = false;
static BOOL WINAPI onCtrl(DWORD) { g_stop = true; return TRUE; }

int main(int argc, char** argv) {
    int port = RDV_DEFAULT_PORT, proto = 5;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--proto") && i + 1 < argc) proto = atoi(argv[++i]);
        else { printf("usage: rendezvous.exe [--port N] [--proto N]\n"); return 1; }
    }
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = INADDR_ANY;
    if (s == INVALID_SOCKET || bind(s, (sockaddr*)&a, sizeof(a)) != 0) { printf("cannot bind udp %d (in use?)\n", port); return 2; }
    DWORD to = 500; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
    SetConsoleCtrlHandler(onCtrl, TRUE);
    RdvTable table; table.proto = proto;
    printf("rendezvous: udp %d, protocol %d. Ctrl+C to stop.\n", port, proto);
    double lastLog = 0; int packets = 0;
    while (!g_stop) {
        double now = GetTickCount64() / 1000.0;
        char buf[1100]; sockaddr_in f{}; int fl = sizeof(f);
        int n = recvfrom(s, buf, sizeof(buf) - 1, 0, (sockaddr*)&f, &fl);
        if (n > 0) {
            buf[n] = 0; packets++;
            unsigned ip = f.sin_addr.s_addr;
            std::string from = netxIpToString(ip) + ":" + std::to_string(ntohs(f.sin_port));
            std::vector<RdvReply> out;
            table.onPacket(from, buf, now, out);
            for (auto& r : out) {
                std::string rip; int rport;
                if (!rdvParseAddr(r.to, rip, rport)) continue;
                sockaddr_in t{}; t.sin_family = AF_INET; t.sin_port = htons((u_short)rport); t.sin_addr.s_addr = inet_addr(rip.c_str());
                sendto(s, r.data.c_str(), (int)r.data.size(), 0, (sockaddr*)&t, sizeof(t));
            }
        }
        if (now - lastLog > 60.0) {
            table.expire(now);
            time_t tt = time(nullptr); char ts[32]; strftime(ts, sizeof(ts), "%H:%M:%S", localtime(&tt));
            printf("[%s] %d hosts registered, %d packets in the last minute, %d dropped by the rate limit\n", ts, (int)table.hosts.size(), packets, table.dropped);
            packets = 0; lastLog = now;
        }
    }
    closesocket(s);
    printf("rendezvous: stopped\n");
    return 0;
}
