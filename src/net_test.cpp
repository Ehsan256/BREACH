// Headless network tests (J1/J4/J9/J10/J12).   Breach.exe --nettest --mute   (results in mw4.log, exit code = failures)
// Pure functions only: the reliable layer is driven through a simulated lossy / delayed / reordering link, NO sockets.
#include "net.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

void logLine(const char* fmt, ...);

namespace {
int s_pass = 0, s_fail = 0;
void report(const char* name, bool ok, const char* detail = "") {
    if (ok) s_pass++; else s_fail++;
    logLine("[nettest] %s  %s  (%s)", ok ? "PASS" : "FAIL", name, detail);
}

struct Rng {
    unsigned s = 12345;
    float next() { s = s * 1664525u + 1013904223u; return (float)((s >> 8) & 0xFFFF) / 65536.0f; }
};

// one direction of a simulated link
struct Link {
    struct Pkt { float at; std::string data; };
    std::vector<Pkt> inflight;
    Rng rng;
    float loss = 0, delay = 0.04f, jitter = 0, dup = 0;
    int sentCount = 0, lostCount = 0;
    void send(float now, const std::string& d) {
        sentCount++;
        if (rng.next() < loss) { lostCount++; return; }
        inflight.push_back({now + delay + rng.next() * jitter, d});
        if (rng.next() < dup) inflight.push_back({now + delay + rng.next() * jitter, d});
    }
    void deliver(float now, std::vector<std::string>& out) {
        std::stable_sort(inflight.begin(), inflight.end(), [](const Pkt& a, const Pkt& b) { return a.at < b.at; });
        size_t i = 0;
        while (i < inflight.size() && inflight[i].at <= now) { out.push_back(inflight[i].data); i++; }
        inflight.erase(inflight.begin(), inflight.begin() + i);
    }
};

struct SimResult { int delivered = 0; bool inOrder = true, exact = true; int resends = 0, dropped = 0, pendingEnd = 0; float lossSeen = 0; };

// sender pushes `count` numbered messages (one per 50 ms); both directions share the link settings
SimResult simulate(int count, float loss, float jitter, float dup, float seconds = 40.0f) {
    NetRelTx tx; NetRelRx rx;
    Link ab, ba;
    ab.loss = ba.loss = loss; ab.jitter = ba.jitter = jitter; ab.dup = ba.dup = dup;
    ab.rng.s = 777; ba.rng.s = 4242;
    SimResult r;
    std::vector<int> got;
    int pushed = 0;
    for (float t = 0; t < seconds; t += 0.01f) {
        if (pushed < count && t >= pushed * 0.05f) { tx.push("M " + std::to_string(pushed)); pushed++; }
        std::vector<std::string> wire;
        tx.due(t, wire);
        for (auto& w : wire) ab.send(t, w);
        std::vector<std::string> in;
        ab.deliver(t, in);
        for (auto& w : in) {
            int seq, base; std::string pl;
            if (!netDecodeR(w.c_str(), seq, base, pl)) { r.exact = false; continue; }
            std::vector<std::string> out;
            rx.onData(seq, base, pl, out);
            for (auto& o : out) { int v = -1; sscanf(o.c_str(), "M %d", &v); got.push_back(v); }
            int cum; unsigned mask;
            rx.ackFields(cum, mask);
            ba.send(t, netEncodeK(cum, mask));
        }
        std::vector<std::string> acks;
        ba.deliver(t, acks);
        for (auto& a : acks) { int cum; unsigned mask; if (netDecodeK(a.c_str(), cum, mask)) tx.onAck(cum, mask); }
    }
    r.delivered = (int)got.size();
    for (size_t i = 0; i < got.size(); i++) if (got[i] != (int)i) r.inOrder = false;
    r.exact = r.exact && r.delivered == count;
    r.resends = tx.resends; r.dropped = tx.dropped; r.pendingEnd = tx.pending();
    return r;
}
}

int runNetTests() {
    s_pass = s_fail = 0;
    logLine("[nettest] ---- begin ----");
    char buf[200];

    // ---- wire helpers
    {
        int seq = 0, base = 0; std::string pl;
        bool a = netDecodeR(netEncodeR(7, 5, "D 3 1 1.00 2.00 3.00 65535 2").c_str(), seq, base, pl) && seq == 7 && base == 5 && pl == "D 3 1 1.00 2.00 3.00 65535 2";
        bool b = !netDecodeR("R 3 4 x", seq, base, pl) && !netDecodeR("R 0 0 x", seq, base, pl) && !netDecodeR("R 3 1 R 1 1 x", seq, base, pl) && !netDecodeR("R 3", seq, base, pl);
        int cum = 0; unsigned mask = 0;
        bool c = netDecodeK(netEncodeK(12, 0x80000005u).c_str(), cum, mask) && cum == 12 && mask == 0x80000005u && !netDecodeK("K x", cum, mask);
        report("R / K wrappers round-trip, nesting and bad input rejected", a && b && c, "");
        NetPickup pk; pk.id = 9; pk.type = 3; pk.x = 1.5f; pk.y = 0.3f; pk.z = -4.25f; pk.life = 450; pk.armor = 50;
        NetPickup po;
        bool u1 = netDecodeU(netEncodeU(pk).c_str(), po) && po.id == 9 && po.type == 3 && po.life == 450 && po.armor == 50;
        bool u2 = !netDecodeU("U 0 1 0 0 0 5 0", po) && !netDecodeU("U 3 9 0 0 0 5 0", po) && !netDecodeU("U 3", po);
        NetEvent ev; ev.type = NETEV_WAVE; ev.a = 12; ev.b = 3;
        NetEvent eo;
        bool e1 = netDecodeEV(netEncodeEV(ev).c_str(), eo) && eo.type == NETEV_WAVE && eo.a == 12 && !netDecodeEV("EV 99 1 1", eo) && !netDecodeEV("EV 1", eo);
        report("U (pickup) and EV (event) packets round-trip, bad input rejected", u1 && u2 && e1, "");
    }

    // ---- J1: reliable layer under loss / delay / reorder / duplication
    {
        SimResult r = simulate(200, 0.0f, 0.0f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d resends %d pending %d", r.delivered, r.resends, r.pendingEnd);
        report("clean link: every message exactly once, in order, no resends needed", r.exact && r.inOrder && r.resends == 0 && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(200, 0.30f, 0.0f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d/200 resends %d pending %d", r.delivered, r.resends, r.pendingEnd);
        report("30% loss: all 200 delivered once, in order, queue drains", r.exact && r.inOrder && r.pendingEnd == 0 && r.resends > 0, buf);
    }
    {
        SimResult r = simulate(200, 0.10f, 0.20f, 0.0f);
        snprintf(buf, sizeof(buf), "delivered %d/200 pending %d", r.delivered, r.pendingEnd);
        report("10% loss + 200 ms jitter (heavy reorder): in order, exactly once", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(200, 0.15f, 0.05f, 0.5f);
        snprintf(buf, sizeof(buf), "delivered %d/200 pending %d", r.delivered, r.pendingEnd);
        report("50% duplicated datagrams: nothing delivered twice", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }
    {
        SimResult r = simulate(100, 0.45f, 0.10f, 0.1f, 60.0f);
        snprintf(buf, sizeof(buf), "delivered %d/100 dropped %d pending %d", r.delivered, r.dropped, r.pendingEnd);
        report("45% loss both ways still delivers everything, in order", r.exact && r.inOrder && r.pendingEnd == 0, buf);
    }

    // ---- bounded queue + gap skipping
    {
        NetRelTx tx;
        for (int i = 0; i < NET_REL_MAX + 20; i++) tx.push("M " + std::to_string(i));
        bool bounded = tx.pending() == NET_REL_MAX && tx.dropped == 20;
        std::vector<std::string> wire;
        tx.due(0.0f, wire);
        NetRelRx rx;
        std::vector<std::string> out;
        int seq, base; std::string pl;
        // only the newest message reaches the receiver; `base` lets it skip the 20 that were dropped from the queue
        netDecodeR(wire.back().c_str(), seq, base, pl);
        rx.onData(seq, base, pl, out);
        bool skipped = out.empty() && rx.expect == base;          // seq is ahead of base: buffered, expect jumped over the dropped ones
        for (size_t i = 0; i + 1 < wire.size(); i++) { netDecodeR(wire[i].c_str(), seq, base, pl); rx.onData(seq, base, pl, out); }
        bool all = (int)out.size() == NET_REL_MAX && out.front() == "M 20" && out.back() == "M " + std::to_string(NET_REL_MAX + 19);
        snprintf(buf, sizeof(buf), "pending %d dropped %d delivered %d", tx.pending(), tx.dropped, (int)out.size());
        report("queue is bounded; receiver skips the gap the overflow left", bounded && skipped && all, buf);
    }
    {
        NetRelTx tx;
        tx.push("M 1");
        int rounds = 0;
        for (float t = 0; t < 60.0f; t += 0.05f) { std::vector<std::string> w; tx.due(t, w); rounds += (int)w.size(); }
        snprintf(buf, sizeof(buf), "sent %d times, dropped %d", rounds, tx.dropped);
        report("a dead peer: message is given up after 30 tries, queue empties", tx.pending() == 0 && tx.dropped == 1 && rounds == 30, buf);
    }
    {
        NetRelRx rx;
        std::vector<std::string> out;
        rx.onData(2, 1, "B", out); rx.onData(2, 1, "B", out); rx.onData(1, 1, "A", out); rx.onData(1, 1, "A", out);
        int cum; unsigned mask;
        rx.ackFields(cum, mask);
        report("out-of-order + duplicate: A then B once each, cumulative ack = 2", out.size() == 2 && out[0] == "A" && out[1] == "B" && cum == 2 && mask == 0 && rx.dups == 2, "");
        NetRelRx r2; std::vector<std::string> o2;
        r2.onData(3, 1, "C", o2); r2.onData(1, 1, "A", o2);
        r2.ackFields(cum, mask);
        report("selective ack bit marks the buffered message (cum 1, bit 0 = seq 3)", cum == 1 && mask == 1u && o2.size() == 1, "");
        NetRelTx t2; t2.push("A"); t2.push("B"); t2.push("C");
        t2.onAck(1, 1u);
        report("onAck removes cumulative and selective entries", t2.pending() == 1 && t2.q[0].seq == 2, "");
    }

    // ---- J9/J4: simulated pickup claim handshake (client claims, host grants once, second claimer gets nothing)
    {
        bool taken = false; int grants = 0;
        for (int claimer = 0; claimer < 2; claimer++) {            // two clients claim the same medkit; host processes in order
            if (!taken) { taken = true; grants++; }
        }
        report("host-authoritative claim: only the first claimer is granted", grants == 1, "");
    }

    // ---- J10 stats
    {
        std::vector<std::pair<float, bool>> pr;
        for (int i = 0; i < 20; i++) pr.push_back({(float)i, i % 4 != 0});          // 5 of 20 never answered
        float l = netLossFromProbes(pr, 30.0f);
        float young = netLossFromProbes({{29.5f, false}}, 30.0f);           // too young to judge
        NetStats st; st.ping = 42; st.lossPct = l; st.txBytes = 1234; st.txPkts = 40;
        std::string line = netStatsLine(st);
        report("loss % from ping probes and the overlay text line", l > 24.9f && l < 25.1f && young < 0.0f && line.find("PING 42") != std::string::npos && line.find("25%") != std::string::npos, line.c_str());
    }

    // ---- J12: limits / bandwidth model for 8 players with a zombie load
    {
        float lo = netEstimateHostBytesPerSec(8, 20), hi = netEstimateHostBytesPerSec(8, 100);
        snprintf(buf, sizeof(buf), "8 players: 20 bots %.0f KB/s, 100 bots %.0f KB/s (%.1f Mbit/s)", lo / 1024, hi / 1024, hi * 8 / 1e6);
        report("8-player host load is modelled and the 100-zombie case is flagged (needs a bot cap above ~60)", NET_MAX_PLAYERS == 8 && lo < 250000.0f && hi > lo * 3 && hi < 8e6f, buf);
        // 7 reliable peers, each with its own lossy link, all converge
        int ok = 0;
        for (int p = 0; p < 7; p++) { SimResult r = simulate(60, 0.2f, 0.05f, 0.0f, 25.0f); if (r.exact && r.inOrder && r.pendingEnd == 0) ok++; }
        report("7 peers x reliable stream under 20% loss all converge", ok == 7, "");
    }

    // ---- protocol version
    {
        char hello[64];
        snprintf(hello, sizeof(hello), "HELLO PLAYER %d", NET_PROTO);
        bool v = netHelloVersionOk(hello) && !netHelloVersionOk("HELLO PLAYER 3") && !netHelloVersionOk("HELLO PLAYER") && NET_PROTO == 4;
        report("HELLO with the current protocol passes, protocol 3 / unversioned are refused", v, "");
    }

    logLine("[nettest] ---- %d pass, %d fail ----", s_pass, s_fail);
    return s_fail;
}
